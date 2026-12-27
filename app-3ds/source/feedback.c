/* feedback.c - お問い合わせ送信 (ワーカースレッド + libcurl)
 *
 * 3DS単体で完結させるため、本文入りの GitHub Issue 作成URLを
 * is.gd のカスタム名 (mj3dsfb + 連番) で短縮登録する。連番は
 * SDに保存し、既に使われていたら次の番号で再試行する。
 * 受付側は連番を順に辿ってリダイレクト先から本文を回収する
 * (定期チェック)。認証情報は埋め込まない。 */
#include <3ds.h>
#include <curl/curl.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "feedback.h"
#include "updater.h"   /* APP_VERSION / APP_UPDATE_REPOSITORY */

#define FEEDBACK_COUNTER_PATH "sdmc:/3ds/mahjong-3ds/feedback_counter.txt"
#define FEEDBACK_MAX_TRIES 50

static volatile FeedbackState g_state = FEEDBACK_IDLE;
static char g_url[128] = "";
static char g_message[160] = "";
static char g_kind[32] = "";
static char g_text[1024] = "";
static Thread g_thread = NULL;
static u32 *g_soc_buffer = NULL;

static void set_message(const char *msg)
{
    snprintf(g_message, sizeof(g_message), "%s", msg);
}

/* URLエンコードして out へ追記。収まらなければ 0 */
static int append_encoded(char *out, size_t cap, const char *src)
{
    static const char hex[] = "0123456789ABCDEF";
    size_t len = strlen(out);
    const unsigned char *p = (const unsigned char *)src;
    for (; *p; p++) {
        unsigned char c = *p;
        int plain = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                    (c >= '0' && c <= '9') ||
                    c == '-' || c == '_' || c == '.' || c == '~';
        if (plain) {
            if (len + 1 >= cap) return 0;
            out[len++] = (char)c;
            out[len] = '\0';
        } else {
            if (len + 3 >= cap) return 0;
            out[len++] = '%';
            out[len++] = hex[c >> 4];
            out[len++] = hex[c & 15];
            out[len] = '\0';
        }
    }
    return 1;
}

static size_t write_cb(void *ptr, size_t size, size_t nmemb, void *userdata)
{
    char *buf = (char *)userdata;
    size_t n = size * nmemb;
    size_t len = strlen(buf);
    if (len + n >= 256) n = 255 - len;
    memcpy(buf + len, ptr, n);
    buf[len + n] = '\0';
    return size * nmemb;
}

static long counter_load(void)
{
    FILE *f = fopen(FEEDBACK_COUNTER_PATH, "r");
    long v = 1;
    if (f) {
        if (fscanf(f, "%ld", &v) != 1 || v < 1) v = 1;
        fclose(f);
    }
    return v;
}

static void counter_save(long v)
{
    FILE *f;
    mkdir("sdmc:/3ds", 0777);
    mkdir("sdmc:/3ds/mahjong-3ds", 0777);
    f = fopen(FEEDBACK_COUNTER_PATH, "w");
    if (!f) return;
    fprintf(f, "%ld\n", v);
    fclose(f);
}

static void feedback_thread(void *arg)
{
    char issue_url[4096];
    char title[128];
    char body[1200];
    CURL *curl;
    long counter;
    int attempt;
    (void)arg;

    snprintf(title, sizeof(title), "[%s] v%s", g_kind, APP_VERSION);
    snprintf(body, sizeof(body), "%s\n\n---\n3DS麻雀 v%s / お問い合わせフォーム",
             g_text, APP_VERSION);
    snprintf(issue_url, sizeof(issue_url),
             "https://github.com/%s/issues/new?title=",
             APP_UPDATE_REPOSITORY);
    if (!append_encoded(issue_url, sizeof(issue_url), title)) {
        set_message("本文が長すぎます");
        g_state = FEEDBACK_ERROR;
        return;
    }
    strncat(issue_url, "&body=", sizeof(issue_url) - strlen(issue_url) - 1);
    if (!append_encoded(issue_url, sizeof(issue_url), body)) {
        set_message("本文が長すぎます");
        g_state = FEEDBACK_ERROR;
        return;
    }

    g_soc_buffer = (u32 *)memalign(0x1000, 1024 * 1024);
    if (!g_soc_buffer ||
        R_FAILED(socInit(g_soc_buffer, 1024 * 1024))) {
        set_message("通信の初期化に失敗しました");
        g_state = FEEDBACK_ERROR;
        free(g_soc_buffer);
        g_soc_buffer = NULL;
        return;
    }
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
        set_message("通信の初期化に失敗しました");
        g_state = FEEDBACK_ERROR;
        socExit();
        free(g_soc_buffer);
        g_soc_buffer = NULL;
        return;
    }
    curl = curl_easy_init();
    if (!curl) {
        set_message("通信の初期化に失敗しました");
        g_state = FEEDBACK_ERROR;
        curl_global_cleanup();
        socExit();
        free(g_soc_buffer);
        g_soc_buffer = NULL;
        return;
    }

    counter = counter_load();
    for (attempt = 0; attempt < FEEDBACK_MAX_TRIES; attempt++) {
        char api_url[8192];
        char response[256] = "";
        char expect[128];
        CURLcode code;
        long status = 0;

        snprintf(expect, sizeof(expect), "https://is.gd/mj3dsfb%06ld",
                 counter);
        snprintf(api_url, sizeof(api_url),
                 "https://is.gd/create.php?format=simple"
                 "&shorturl=mj3dsfb%06ld&url=", counter);
        if (!append_encoded(api_url, sizeof(api_url), issue_url)) {
            set_message("本文が長すぎます");
            g_state = FEEDBACK_ERROR;
            break;
        }
        curl_easy_reset(curl);
        curl_easy_setopt(curl, CURLOPT_URL, api_url);
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_USERAGENT,
                         "Mozilla/5.0 (Nintendo 3DS) 3DS-Mahjong/" APP_VERSION);
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 20L);
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 40L);
        curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_cb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, response);
        code = curl_easy_perform(curl);
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
        if (strncmp(response, "https://", 8) == 0) {
            char *nl = strpbrk(response, "\r\n \t");
            if (nl) *nl = '\0';
        }
        if (code == CURLE_OK && status == 200 &&
            strcmp(response, expect) == 0) {
            char buf[160];
            counter_save(counter + 1);
            snprintf(g_url, sizeof(g_url), "%s", response);
            snprintf(buf, sizeof(buf), "送信しました (受付番号 %ld)",
                     counter);
            set_message(buf);
            g_state = FEEDBACK_DONE;
            break;
        }
        if (code == CURLE_OK && strstr(response, "already exists")) {
            counter++;   /* 使用済み番号は飛ばす */
            continue;
        }
        {
            char buf[160];
            snprintf(buf, sizeof(buf),
                     "送信に失敗しました (curl %d / HTTP %ld)",
                     (int)code, status);
            set_message(buf);
            g_state = FEEDBACK_ERROR;
            break;
        }
    }
    if (attempt >= FEEDBACK_MAX_TRIES) {
        set_message("送信に失敗しました (番号が埋まっています)");
        g_state = FEEDBACK_ERROR;
    }
    curl_easy_cleanup(curl);
    curl_global_cleanup();
    socExit();
    free(g_soc_buffer);
    g_soc_buffer = NULL;
}

bool feedback_start(const char *kind_label, const char *text)
{
    if (g_state == FEEDBACK_SENDING) return false;
    if (g_thread) {
        threadJoin(g_thread, U64_MAX);
        threadFree(g_thread);
        g_thread = NULL;
    }
    snprintf(g_kind, sizeof(g_kind), "%s", kind_label ? kind_label : "その他");
    snprintf(g_text, sizeof(g_text), "%s", text ? text : "");
    g_url[0] = '\0';
    set_message("送信しています...");
    g_state = FEEDBACK_SENDING;
    g_thread = threadCreate(feedback_thread, NULL, 64 * 1024, 0x30, -2,
                            false);
    if (!g_thread) {
        set_message("送信スレッドを作れませんでした");
        g_state = FEEDBACK_ERROR;
        return false;
    }
    return true;
}

FeedbackState feedback_state(void) { return g_state; }
const char *feedback_url(void) { return g_url; }
const char *feedback_message(void) { return g_message; }
