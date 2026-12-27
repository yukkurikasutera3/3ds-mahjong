/*
 * updater.c - GitHub 自己更新 (3DS MIDI Player の updater を踏襲)
 *
 * 方式 (MIDI Player と同じ):
 *   1. update-channel ブランチの version.json を取得する
 *   2. version_code を自分の APP_VERSION_CODE と比較する
 *   3. 新しい版があれば cia_url (GitHub Releases の資産) から CIA を
 *      sdmc:/cias/ へ .part としてダウンロードし、サイズと SHA-256 を検証する
 *   4. AM サービス経由でそのままインストールする (FBI 不要)
 *
 * 転送は MIDI Player と同じ libcurl + mbedtls + ワーカースレッド方式。
 * v1.3 までは libctru 標準の httpc を協調型で使っていたが、実機で
 * 更新確認が「更新情報が取得できません (HTTP 2115098112)」と
 * あり得ないステータス値で失敗したため、実機実績のある方式へ置換した (v1.4)。
 * TLS の証明書検証は MIDI Player と同様に無効化し (portlibs に現行の
 * CA バンドルが無いため)、改ざん・破損の検出はマニフェストの
 * SHA-256 照合で行う。
 */
#include "updater.h"
#include <3ds.h>
#include <3ds/services/ac.h>
#include <3ds/services/am.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <malloc.h>
#include <curl/curl.h>

#define MAX_REDIRECTS 8
#define MANIFEST_CAP 16384
#define IO_CHUNK 32768

/* ---------- SHA-256 (MIDI Player の updater.c から流用) ---------- */
typedef struct { u32 h[8]; u64 bits; u8 buf[64]; u32 used; } Sha256;
static const u32 K[64] = {
0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
static u32 rr(u32 x,u32 n){return (x>>n)|(x<<(32-n));}
static void sha_block(Sha256*s,const u8*b){u32 w[64],a,c,d,e,f,g,h,i,j,t1,t2,bb;for(i=0;i<16;i++)w[i]=((u32)b[i*4]<<24)|((u32)b[i*4+1]<<16)|((u32)b[i*4+2]<<8)|b[i*4+3];for(;i<64;i++){u32 x=w[i-15],y=w[i-2];w[i]=(rr(y,17)^rr(y,19)^(y>>10))+w[i-7]+(rr(x,7)^rr(x,18)^(x>>3))+w[i-16];}a=s->h[0];bb=s->h[1];c=s->h[2];d=s->h[3];e=s->h[4];f=s->h[5];g=s->h[6];h=s->h[7];for(j=0;j<64;j++){t1=h+(rr(e,6)^rr(e,11)^rr(e,25))+((e&f)^((~e)&g))+K[j]+w[j];t2=(rr(a,2)^rr(a,13)^rr(a,22))+((a&bb)^(a&c)^(bb&c));h=g;g=f;f=e;e=d+t1;d=c;c=bb;bb=a;a=t1+t2;}s->h[0]+=a;s->h[1]+=bb;s->h[2]+=c;s->h[3]+=d;s->h[4]+=e;s->h[5]+=f;s->h[6]+=g;s->h[7]+=h;}
static void sha_init(Sha256*s){static const u32 v[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};memcpy(s->h,v,sizeof(v));s->bits=0;s->used=0;}
static void sha_update(Sha256*s,const u8*p,size_t n){s->bits+=(u64)n*8;while(n){u32 take=64-s->used;if(take>n)take=n;memcpy(s->buf+s->used,p,take);s->used+=take;p+=take;n-=take;if(s->used==64){sha_block(s,s->buf);s->used=0;}}}
static void sha_final(Sha256*s,u8 out[32]){u64 bits=s->bits;s->buf[s->used++]=0x80;if(s->used>56){while(s->used<64)s->buf[s->used++]=0;sha_block(s,s->buf);s->used=0;}while(s->used<56)s->buf[s->used++]=0;for(int i=7;i>=0;i--)s->buf[s->used++]=(u8)(bits>>(i*8));sha_block(s,s->buf);for(int i=0;i<8;i++){out[i*4]=s->h[i]>>24;out[i*4+1]=s->h[i]>>16;out[i*4+2]=s->h[i]>>8;out[i*4+3]=s->h[i];}}
static void hex32(const u8*d,char*out){static const char*x="0123456789abcdef";for(int i=0;i<32;i++){out[i*2]=x[d[i]>>4];out[i*2+1]=x[d[i]&15];}out[64]=0;}

/* ---------- JSON 簡易パース (MIDI Player と同じ) ---------- */
/* 切り詰めで UTF-8 の途中を切らないよう、不完全な末尾シーケンスを落とす
 * (note/reason の日本語が化けたまま表示されるのを防ぐ)。 */
static void utf8_trim_incomplete(char *out, size_t *np)
{
    size_t n = *np, i = 0, last = 0;
    while (i < n) {
        unsigned char c = (unsigned char)out[i];
        size_t len = c < 0x80 ? 1 : c < 0xC0 ? 0 :
                     c < 0xE0 ? 2 : c < 0xF0 ? 3 : c < 0xF8 ? 4 : 0;
        size_t j;
        if (len == 0 || i + len > n) break;
        for (j = 1; j < len; j++)
            if (((unsigned char)out[i + j] & 0xC0) != 0x80) break;
        if (j < len) break;
        i += len;
        last = i;
    }
    *np = last;
    out[last] = 0;
}
/* 文字列リテラルの中をキーと誤認しない簡易JSON走査。
 * note/reason の中に "version": 等があっても誤分割・誤判定しない。
 * コロンの前後の空白・改行やキー順の変化にも耐える。 */
static const char *json_skip_ws(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}
static const char *json_string_end(const char *p)
{
    p++;  /* 開き引用符 */
    while (*p) {
        if (*p == '\\') {
            if (!p[1]) return NULL;
            p += 2;
            continue;
        }
        if (*p == '"') return p + 1;
        p++;
    }
    return NULL;
}
/* キー k の値の先頭 (コロンの後) を返す。無ければ NULL。 */
static const char *json_find_key(const char *j, const char *k)
{
    size_t klen = strlen(k);
    const char *p = j;
    while (*p) {
        if (*p == '"') {
            const char *end = json_string_end(p);
            if (!end) return NULL;
            if ((size_t)(end - p - 2) == klen &&
                strncmp(p + 1, k, klen) == 0) {
                const char *q = json_skip_ws(end);
                if (*q == ':') return json_skip_ws(q + 1);
            }
            p = end;
        } else {
            p++;
        }
    }
    return NULL;
}
static bool json_string(const char *j, const char *k, char *out, size_t cap)
{
    const char *p = json_find_key(j, k);
    size_t n = 0;
    if (!p || *p != '"') return false;
    p++;
    while (*p && *p != '"' && n + 1 < cap) {
        if (*p == '\\' && p[1]) p++;
        out[n++] = *p++;
    }
    out[n] = 0;
    utf8_trim_incomplete(out, &n);
    return *p == '"';
}
static bool json_u64(const char *j, const char *k, u64 *out)
{
    const char *p = json_find_key(j, k);
    char *e;
    unsigned long long v;
    if (!p || *p == '-' || *p == '+') return false;
    errno = 0;
    v = strtoull(p, &e, 10);
    if (e == p || errno == ERANGE) return false;
    *out = v;
    return true;
}

/* ---------- 状態 ---------- */
static UpdaterState g_state = UPDATER_IDLE;
static char g_message[160] = "";
static char g_remote_version[24] = "-";
static volatile int g_progress = 0;
static volatile u64 g_prog_done = 0;
static volatile u64 g_prog_total = 0;
static volatile u64 g_prog_speed = 0; /* bytes/秒 (平滑化済み) */
/* 速度推定のサンプル (ワーカースレッドだけが触る) */
static u64 g_sample_done = 0;
static u64 g_sample_ms = 0;
static double g_speed_smooth = 0.0;

static void progress_reset(u64 total)
{
    progress_reset(0);
    g_prog_done = 0;
    g_prog_total = total;
    g_prog_speed = 0;
    g_sample_done = 0;
    g_sample_ms = 0;
    g_speed_smooth = 0.0;
}
/* 進捗を実数で記録し、直近の速度から推定残り時間を出せるようにする。
 * 途中再開 (.part) では再開位置を最初のサンプルにするので、
 * 既に持っている分は速度に数えない。 */
static void progress_set(u64 done, u64 total)
{
    u64 now = osGetTime();
    if (total) g_prog_total = total;
    if (g_sample_ms == 0 || done < g_sample_done) {
        g_sample_done = done;
        g_sample_ms = now;
    } else if (now - g_sample_ms >= 500) {
        double inst = (double)(done - g_sample_done) * 1000.0 /
                      (double)(now - g_sample_ms);
        g_speed_smooth = g_speed_smooth > 0.0
                       ? g_speed_smooth * 0.6 + inst * 0.4 : inst;
        g_prog_speed = (u64)g_speed_smooth;
        g_sample_done = done;
        g_sample_ms = now;
    }
    g_prog_done = done;
    if (g_prog_total) {
        g_progress = (int)((done * 100ULL) / g_prog_total);
        if (g_progress > 100) g_progress = 100;
    }
}
static volatile bool g_busy = false;
static volatile bool g_cancel_requested = false;
/* ワーカーとメインで共有する状態 (メッセージ・一覧など) の保護。
 * LightLock は静的ゼロ初期化が初期状態 (libctru)。 */
static LightLock g_lock;
static void state_lock(void) { LightLock_Lock(&g_lock); }
static void state_unlock(void) { LightLock_Unlock(&g_lock); }
static void set_state(UpdaterState st)
{
    state_lock();
    g_state = st;
    state_unlock();
}

/* 確認フェーズから適用フェーズへ引き継ぐマニフェスト情報 */
static char g_dl_url[1024] = "";
static char g_dl_hash[80] = "";
static u64 g_dl_size = 0;
static char g_new_version[24] = "-";
static bool g_downgrade = false; /* 現在以下の版を入れる (要タイトル削除) */
static volatile bool g_title_deleted = false;
/* タイトル削除後の失敗で検証済みCIAから入れ直せる状態か */
static volatile bool g_can_retry = false;
static bool g_retry_install_only = false; /* 再試行時はダウンロードを省く */

static void set_message(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    state_lock();
    vsnprintf(g_message, sizeof(g_message), fmt, ap);
    state_unlock();
    va_end(ap);
}
static void set_remote_version(const char *v)
{
    state_lock();
    snprintf(g_remote_version, sizeof(g_remote_version), "%s", v);
    state_unlock();
}

/* ---------- libcurl 転送 (MIDI Player の updater.c を踏襲) ---------- */
typedef struct {
    bool is_file;          /* transfer_progress の判別用 (先頭に置く) */
    char *data;
    size_t cap;
    size_t used;
    bool overflow;
} MemorySink;

typedef struct {
    bool is_file;          /* transfer_progress の判別用 (先頭に置く) */
    FILE *file;
    Sha256 sha;
    u64 written;
    u64 expected;
    bool write_failed;
    bool range_rejected;   /* 再開要求に 200 が返った (最初から取り直す) */
    long response_status;  /* ヘッダで見た最終ステータス */
    u64 resume_offset;     /* この転送の再開位置 (0=最初から) */
} FileSink;

static u32 *g_soc_buffer = NULL;

static size_t memory_write(void *ptr, size_t size, size_t count, void *userdata)
{
    MemorySink *sink = (MemorySink *)userdata;
    size_t bytes;
    if (count && size > (size_t)-1 / count) return 0;
    bytes = size * count;
    if (!bytes) return 0;
    if (bytes >= sink->cap || sink->used >= sink->cap - bytes) {
        sink->overflow = true;
        return 0;
    }
    memcpy(sink->data + sink->used, ptr, bytes);
    sink->used += bytes;
    sink->data[sink->used] = 0;
    return bytes;
}

static size_t file_write(void *ptr, size_t size, size_t count, void *userdata)
{
    FileSink *sink = (FileSink *)userdata;
    size_t bytes;
    if (count && size > (size_t)-1 / count) {
        sink->write_failed = true;
        return 0;
    }
    bytes = size * count;
    if (!bytes) return 0;
    if (sink->range_rejected) return 0;
    /* 期待サイズを超えたら、その場で中断する (SD を埋めさせない) */
    if (sink->expected &&
        (u64)bytes > sink->expected - (sink->written < sink->expected
                                       ? sink->written : sink->expected)) {
        sink->write_failed = true;
        return 0;
    }
    if (fwrite(ptr, 1, bytes, sink->file) != bytes) {
        sink->write_failed = true;
        return 0;
    }
    sha_update(&sink->sha, (const u8 *)ptr, bytes);
    sink->written += bytes;
    if (sink->expected)
        progress_set(sink->written, sink->expected);
    return bytes;
}

/* キャンセル判定はメインスレッドが立てるフラグだけを見る
 * (入力はメイン側が一元管理する。MIDI Player と同じ)。 */
static int transfer_progress(void *userdata, curl_off_t total, curl_off_t now,
                             curl_off_t upload_total, curl_off_t upload_now)
{
    (void)upload_total;
    (void)upload_now;
    if (g_cancel_requested) return 1;
    /* ファイル転送の進捗は file_write 側で再開位置込みに計算する。
     * ここで now/total (残り分) を使うと再開時に % が巻き戻る。 */
    if (userdata && *(const bool *)userdata) return 0;
    if (total > 0 && now >= 0)
        progress_set((u64)now, (u64)total);
    return 0;
}

static void configure_curl(CURL *curl, const char *url, bool large)
{
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, (long)MAX_REDIRECTS);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "3DS-Mahjong-Updater/" APP_VERSION);
    curl_easy_setopt(curl, CURLOPT_HTTP_VERSION, (long)CURL_HTTP_VERSION_1_1);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "identity");
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 30L);
    if (large) {
        /* CIA 本体には全体タイムアウトを付けない。v1.26.14 は 8.4MB あり、
         * 180秒制限だと遅い回線で 90% 付近 (curl 28) で落ちた
         * (2026-12-25 本人報告)。進んでいる転送は最後まで待たせ、
         * 止まった転送だけ低速検知で切って再開リトライへ回す。 */
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 0L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 512L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 90L);
        curl_easy_setopt(curl, CURLOPT_BUFFERSIZE, 65536L);
        curl_easy_setopt(curl, CURLOPT_TCP_KEEPALIVE, 1L);
    } else {
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 60L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 256L);
        curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 30L);
    }
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    /* 3DS portlibs には現行の CA バンドルが無いため証明書検証は無効化する
     * (MIDI Player と同じ。TLS 自体は暗号化される。改ざん・破損の検出は
     * マニフェストの SHA-256 照合で行う)。 */
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 0L);
}

/* マニフェスト (version.json / versions.json) 取得専用。
 * raw.githubusercontent.com は CDN キャッシュが約5分残るため、
 * クエリのキャッシュバスターと no-cache ヘッダで古い版を掴まない
 * ようにする (v1.20.0)。CIA 本体のダウンロードには付けない。 */
static CURLcode fetch_url(const char *url, char *out, size_t cap, size_t *got,
                           long *status, bool *overflow)
{
    CURL *curl = curl_easy_init();
    if (!curl) return CURLE_FAILED_INIT;
    MemorySink sink = { false, out, cap, 0, false };
    char busted[512];
    struct curl_slist *headers = NULL;
    out[0] = 0;
    snprintf(busted, sizeof(busted), "%s%st=%lld", url,
             strchr(url, '?') ? "&" : "?", (long long)time(NULL));
    configure_curl(curl, busted, false);
    headers = curl_slist_append(headers, "Cache-Control: no-cache");
    headers = curl_slist_append(headers, "Pragma: no-cache");
    if (headers) curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, memory_write);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &sink);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, transfer_progress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, &sink);
    CURLcode code = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, status);
    curl_easy_cleanup(curl);
    if (headers) curl_slist_free_all(headers);
    *got = sink.used;
    *overflow = sink.overflow;
    return code;
}

/* レスポンスヘッダで最終ステータスを見る。再開 (Range) 要求に対して
 * 200 が返ったらサーバーが Range を無視しているので、本文を受けずに
 * 最初から取り直す (追記すると壊れるため)。 */
static size_t header_cb(char *ptr, size_t size, size_t count, void *userdata)
{
    FileSink *sink = (FileSink *)userdata;
    size_t bytes = size * count;
    if (bytes > 5 && strncasecmp(ptr, "HTTP/", 5) == 0) {
        const char *sp = memchr(ptr, ' ', bytes);
        if (sp) {
            sink->response_status = strtol(sp + 1, NULL, 10);
            if (sink->resume_offset > 0 && sink->response_status == 200)
                sink->range_rejected = true;
        }
    }
    return bytes;
}

static bool retryable_curl(CURLcode code)
{
    switch (code) {
    case CURLE_COULDNT_RESOLVE_HOST:
    case CURLE_COULDNT_CONNECT:
    case CURLE_PARTIAL_FILE:
    case CURLE_OPERATION_TIMEDOUT:   /* curl 28 */
    case CURLE_SSL_CONNECT_ERROR:
    case CURLE_GOT_NOTHING:
    case CURLE_SEND_ERROR:
    case CURLE_RECV_ERROR:
        return true;
    default:
        return false;
    }
}

static bool retryable_http(long status)
{
    return status == 408 || status == 429 ||
           (status >= 500 && status <= 599);
}

/* キャンセルを見ながら待つ。キャンセルされたら true。 */
static bool sleep_cancellable(int seconds)
{
    int i;
    for (i = 0; i < seconds * 10; i++) {
        if (g_cancel_requested) return true;
        svcSleepThread(100 * 1000 * 1000LL);
    }
    return g_cancel_requested;
}

/* 既存 .part の中身を SHA-256 へ流し込み、再開位置として使えるか返す。
 * 別版の残骸だった場合は最終照合で弾かれ、最初から取り直しになる。 */
static bool hash_existing_part(FileSink *sink)
{
    FILE *f = fopen(APP_UPDATE_PART_PATH, "rb");
    u8 buf[IO_CHUNK];
    size_t n;
    if (!f) return false;
    sha_init(&sink->sha);
    sink->written = 0;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        sha_update(&sink->sha, buf, n);
        sink->written += n;
        if (sink->expected && sink->written > sink->expected) break;
    }
    fclose(f);
    if (sink->expected && sink->written > sink->expected) {
        sink->written = 0;
        sha_init(&sink->sha);
        return false;
    }
    return sink->written > 0;
}

/* 1回分の転送。戻り値: 0=完了 / 1=再試行可 / 負値=失敗種別 */
static int download_attempt(const char *url, FileSink *sink,
                            CURLcode *curl_error, long *http_status)
{
    bool resuming = sink->written > 0;
    CURL *curl;
    sink->file = fopen(APP_UPDATE_PART_PATH, resuming ? "ab" : "wb");
    if (!sink->file) return -21;
    sink->write_failed = false;
    sink->range_rejected = false;
    sink->response_status = 0;
    sink->resume_offset = sink->written;

    curl = curl_easy_init();
    if (!curl) {
        fclose(sink->file);
        sink->file = NULL;
        *curl_error = CURLE_FAILED_INIT;
        return -22;
    }
    configure_curl(curl, url, true);
    if (resuming)
        curl_easy_setopt(curl, CURLOPT_RESUME_FROM_LARGE,
                         (curl_off_t)sink->written);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, header_cb);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, sink);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, file_write);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, sink);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, transfer_progress);
    curl_easy_setopt(curl, CURLOPT_XFERINFODATA, sink);

    *curl_error = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, http_status);
    curl_easy_cleanup(curl);
    fclose(sink->file);
    sink->file = NULL;

    if (g_cancel_requested) return -23;
    if (sink->write_failed) return -24;
    if (sink->range_rejected) {
        /* Range 無視。追記分は書いていないので最初から取り直す */
        sink->written = 0;
        sha_init(&sink->sha);
        progress_reset(sink->expected);
        return 1;
    }
    if (*curl_error == CURLE_OK &&
        (*http_status == 200 || *http_status == 206 ||
         (*http_status == 416 && sink->expected &&
          sink->written == sink->expected)))
        return 0;
    if (*curl_error == CURLE_OK)
        return retryable_http(*http_status) ? 1 : -20;
    return retryable_curl(*curl_error) ? 1 : -24;
}

/* CIA を .part へダウンロードして検証し、確定名へ rename する。
 * 途中で切れたら Range で続きから再試行し (最大8回)、失敗しても
 * .part は残して次回の更新で続きから再開できるようにする。
 * 戻り値: 0=成功 / 負値=失敗種別 (MIDI Player と同じ割り当て)。
 *   -20 HTTPステータス異常 / -21 ファイルopen失敗 / -22 curl初期化失敗
 *   -23 キャンセル / -24 転送・書き込み失敗 / -25 サイズ不一致
 *   -26 SHA-256不一致 / -27 rename失敗 */
#define DOWNLOAD_MAX_ATTEMPTS 8
static int download_cia(const char *url, u64 expected, const char *hash,
                        CURLcode *curl_error, long *http_status, bool *write_failed)
{
    FileSink sink;
    int pass;
    memset(&sink, 0, sizeof(sink));
    sink.is_file = true;
    sink.expected = expected;
    sha_init(&sink.sha);
    *curl_error = CURLE_OK;
    *http_status = 0;
    *write_failed = false;

    /* 前回の失敗で残った .part があれば続きから再開する */
    if (!hash_existing_part(&sink))
        remove(APP_UPDATE_PART_PATH);
    progress_reset(expected);
    if (sink.written > 0 && expected)
        progress_set(sink.written, expected);

    /* pass 0: 通常 (再開あり)。SHA 不一致なら別版の残骸を疑い、
     * pass 1 で捨てて最初から取り直す。 */
    for (pass = 0; pass < 2; pass++) {
        int attempt, result = 1;
        if (!(expected && sink.written == expected)) {
            for (attempt = 0; attempt < DOWNLOAD_MAX_ATTEMPTS; attempt++) {
                if (attempt > 0) {
                    set_message("ダウンロードを再開しています (%d回目)... "
                                "B: キャンセル", attempt + 1);
                    if (sleep_cancellable(attempt < 4 ? attempt * 2 : 8))
                        return -23;   /* .part は次回再開用に残す */
                }
                result = download_attempt(url, &sink, curl_error,
                                          http_status);
                *write_failed = sink.write_failed;
                if (result <= 0) break;
            }
            if (result > 0)
                return (*curl_error == CURLE_OK) ? -20 : -24;
            if (result < 0)
                return result;   /* .part は次回再開用に残す */
        }
        {
            u8 digest[32];
            char actual[65];
            Sha256 check = sink.sha;
            sha_final(&check, digest);
            hex32(digest, actual);
            if (expected && sink.written != expected) {
                if (sink.written > expected)
                    remove(APP_UPDATE_PART_PATH);
                return -25;
            }
            if (strlen(hash) == 64 && strcasecmp(actual, hash) == 0)
                break;   /* 検証OK */
            if (pass == 1) {
                remove(APP_UPDATE_PART_PATH);
                return -26;
            }
            remove(APP_UPDATE_PART_PATH);
            sink.written = 0;
            sha_init(&sink.sha);
            progress_reset(expected);
        }
    }
    remove(APP_UPDATE_CIA_PATH);
    if (rename(APP_UPDATE_PART_PATH, APP_UPDATE_CIA_PATH) != 0)
        return -27;
    progress_set(expected, expected);
    return 0;
}

static bool network_start(Result *soc_result, CURLcode *curl_result)
{
    g_soc_buffer = (u32 *)memalign(0x1000, 1024 * 1024);
    if (!g_soc_buffer) {
        *soc_result = -1;
        return false;
    }
    *soc_result = socInit(g_soc_buffer, 1024 * 1024);
    if (R_FAILED(*soc_result)) {
        free(g_soc_buffer);
        g_soc_buffer = NULL;
        return false;
    }
    *curl_result = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (*curl_result != CURLE_OK) {
        socExit();
        free(g_soc_buffer);
        g_soc_buffer = NULL;
        return false;
    }
    return true;
}

static void network_stop(void)
{
    curl_global_cleanup();
    socExit();
    free(g_soc_buffer);
    g_soc_buffer = NULL;
}

/* ---------- CIAの自動インストール（AMサービス経由） ---------- */
/* ダウンロード＋検証が済んだCIAをそのまま自力でインストールする（FBI不要）。
 * 戻り値: 0=成功 / -31 ファイルopen失敗 / -32 amInit失敗 / -33 開始失敗 /
 *         -34 メモリ不足 / -35 キャンセル / -36 書込失敗 / -37 確定失敗 */
static Result g_install_result = 0;

static int install_cia(const char *path, u64 total_size)
{
    FILE *file = fopen(path, "rb");
    if (!file) return -31;
    g_install_result = amInit();
    if (R_FAILED(g_install_result)) {
        fclose(file);
        return -32;
    }
    int ret = 0;
    g_install_result = 0;
    Handle ciaHandle = 0;
    g_install_result = AM_StartCiaInstall(MEDIATYPE_SD, &ciaHandle);
    if (R_FAILED(g_install_result)) {
        ret = -33;
    } else {
        u8 *buf = (u8 *)malloc(IO_CHUNK);
        if (!buf) {
            AM_CancelCIAInstall(ciaHandle);
            ret = -34;
        } else {
            u64 offset = 0;
            bool failed = false;
            bool cancelled = false;
            for (;;) {
                if (g_cancel_requested && !g_title_deleted) {
                    cancelled = true;
                    failed = true;
                    break;
                }
                size_t n = fread(buf, 1, IO_CHUNK, file);
                if (n == 0) break;
                u32 written = 0;
                g_install_result = FSFILE_Write(ciaHandle, &written, offset, buf,
                                                (u32)n, FS_WRITE_FLUSH);
                if (R_FAILED(g_install_result) || written != n) {
                    failed = true;
                    break;
                }
                offset += written;
                if (total_size)
                    progress_set(offset, total_size);
            }
            free(buf);
            if (!failed && ferror(file)) failed = true;
            if (failed) {
                AM_CancelCIAInstall(ciaHandle);
                /* 実際にキャンセルで抜けた場合だけ -35。タイトル削除後に
                 * キャンセルが押されていても書き込み失敗は失敗として返す
                 * (「今の版は無事です」と誤報しないため) */
                ret = cancelled ? -35 : -36;
            } else {
                g_install_result = AM_FinishCiaInstall(ciaHandle);
                if (R_FAILED(g_install_result)) ret = -37;
            }
        }
    }
    amExit();
    fclose(file);
    return ret;
}

/* ---------- ワーカースレッド ---------- */
static void check_worker(void *arg)
{
    (void)arg;
    progress_reset(0);
    set_remote_version("-");
    set_message("更新を確認しています...");

    Result soc_result = 0;
    CURLcode curl_result = CURLE_OK;
    if (!network_start(&soc_result, &curl_result)) {
        set_state(UPDATER_ERROR);
        if (R_FAILED(soc_result))
            set_message("通信の初期化に失敗しました (%08lX)", (unsigned long)soc_result);
        else
            set_message("通信の初期化に失敗しました (curl %d)", (int)curl_result);
        g_busy = false;
        return;
    }

    char *json = malloc(MANIFEST_CAP);
    if (!json) {
        network_stop();
        set_message("メモリ不足で更新を確認できません");
        set_state(UPDATER_ERROR);
        g_busy = false;
        return;
    }

    size_t got = 0;
    long status = 0;
    bool overflow = false;
    curl_result = fetch_url(APP_UPDATE_MANIFEST_URL, json, MANIFEST_CAP, &got, &status, &overflow);
    if (g_cancel_requested) {
        free(json);
        network_stop();
        set_message("キャンセルしました。今の版は無事です");
        set_state(UPDATER_CANCELLED);
        g_busy = false;
        return;
    }
    if (overflow) {
        free(json);
        network_stop();
        set_message("更新情報が大きすぎます");
        set_state(UPDATER_ERROR);
        g_busy = false;
        return;
    }
    if (curl_result != CURLE_OK) {
        free(json);
        network_stop();
        set_message("更新情報が取得できません (curl %d)", (int)curl_result);
        set_state(UPDATER_ERROR);
        g_busy = false;
        return;
    }
    if (status != 200) {
        free(json);
        network_stop();
        set_message("更新情報が取得できません (HTTP %ld)", status);
        set_state(UPDATER_ERROR);
        g_busy = false;
        return;
    }

    char version[24], url[1024], hash[80];
    u64 code = 0, size = 0;
    bool ok = json_string(json, "version", version, sizeof(version)) &&
              json_u64(json, "version_code", &code) &&
              json_string(json, "cia_url", url, sizeof(url)) &&
              json_u64(json, "cia_size", &size) &&
              json_string(json, "cia_sha256", hash, sizeof(hash));
    free(json);
    network_stop();

    if (!ok || code > (u64)INT_MAX ||
        size == 0 || size > 256ULL * 1024 * 1024) {
        set_message("更新情報の形式が不正です (%u bytes)", (unsigned)got);
        set_state(UPDATER_ERROR);
        g_busy = false;
        return;
    }

    set_remote_version(version);
    if (code <= (u64)APP_VERSION_CODE) {
        set_message("最新です (v%s)", APP_VERSION);
        set_state(UPDATER_CURRENT);
        g_busy = false;
        return;
    }

    /* 適用フェーズ用に保持し、ユーザーの了承を待つ */
    snprintf(g_dl_url, sizeof(g_dl_url), "%s", url);
    snprintf(g_dl_hash, sizeof(g_dl_hash), "%s", hash);
    g_dl_size = size;
    snprintf(g_new_version, sizeof(g_new_version), "%s", version);
    set_message("新しい版 v%s があります (%llu KB)",
                version, (unsigned long long)(size / 1024ULL));
    set_state(UPDATER_AVAILABLE);
    g_busy = false;
}

static void apply_worker(void *arg)
{
    (void)arg;
    bool retry_only = g_retry_install_only;
    g_retry_install_only = false;
    progress_reset(0);
    if (retry_only) {
        set_state(UPDATER_INSTALLING);
        set_message("v%s をインストール中...", g_new_version);
    } else {
        set_state(UPDATER_DOWNLOADING);
        set_message("v%s をダウンロード中... B: キャンセル", g_new_version);
    }

    if (!retry_only) {
        Result soc_result = 0;
        CURLcode curl_result = CURLE_OK;
        if (!network_start(&soc_result, &curl_result)) {
            set_state(UPDATER_ERROR);
            if (R_FAILED(soc_result))
                set_message("通信の初期化に失敗しました (%08lX)",
                            (unsigned long)soc_result);
            else
                set_message("通信の初期化に失敗しました (curl %d)",
                            (int)curl_result);
            g_busy = false;
            return;
        }

        mkdir("sdmc:/cias", 0777);
        long download_status = 0;
        bool write_failed = false;
        int result = download_cia(g_dl_url, g_dl_size, g_dl_hash,
                                  &curl_result, &download_status,
                                  &write_failed);
        network_stop();

        if (result != 0) {
            g_can_retry = false;
            if (result == -23) {
                set_message("キャンセルしました。今の版は無事です");
                set_state(UPDATER_CANCELLED);
            } else {
                set_state(UPDATER_ERROR);
                switch (result) {
                case -20:
                    set_message("本体が取得できません (HTTP %ld)",
                                download_status);
                    break;
                case -21:
                    set_message("SDカードに書けません");
                    break;
                case -22:
                    set_message("通信の初期化に失敗しました (curl %d)",
                                (int)curl_result);
                    break;
                case -24:
                    if (write_failed)
                        set_message("SDカードへの書き込みに失敗しました");
                    else
                        set_message("本体が取得できません (curl %d)",
                                    (int)curl_result);
                    break;
                case -25:
                    set_message("サイズが一致しません");
                    break;
                case -26:
                    set_message("検証 (SHA-256) に失敗しました");
                    break;
                case -27:
                    set_message("ファイルの確定に失敗しました");
                    break;
                default:
                    set_message("更新に失敗しました (%d)", result);
                    break;
                }
            }
            g_busy = false;
            return;
        }
    }

    /* ダウンロードできたら自動でインストールまで行う (適用は了承済み) */
    set_state(UPDATER_INSTALLING);
    set_message("v%s をインストール中...", g_new_version);
    progress_reset(g_dl_size);
    if (!retry_only) g_title_deleted = false;
    if (g_downgrade && !g_title_deleted) {
        /* 現在以下の版は TitleVersion が下がるため、そのままでは AM が
         * 上書きを拒否する。FBI と同じく既存タイトルを消してから入れる。
         * CIA は検証済みで SD に残るので、失敗しても FBI で復旧できる。 */
        if (g_cancel_requested) {
            /* 削除の直前でキャンセルを確認する (消してから気づかない) */
            set_message("キャンセルしました。今の版は無事です");
            set_state(UPDATER_CANCELLED);
            g_busy = false;
            return;
        }
        g_install_result = amInit();
        if (R_FAILED(g_install_result)) {
            set_message("AM の初期化に失敗しました (%08lX)。今の版は無事です",
                        (unsigned long)g_install_result);
            set_state(UPDATER_ERROR);
            g_busy = false;
            return;
        }
        {
            Result del = AM_DeleteTitle(MEDIATYPE_SD,
                                        0x000400000FF00200ULL);
            amExit();
            if (R_FAILED(del)) {
                /* 消せないままインストールへ進まない (原因が埋もれる) */
                g_install_result = del;
                set_message("既存の版を消せませんでした (%08lX)。"
                            "今の版は無事です",
                            (unsigned long)del);
                set_state(UPDATER_ERROR);
                g_busy = false;
                return;
            }
            g_title_deleted = true;
            set_message("入れ直し中です。電源を切らないでください");
        }
    }
    int install_result = install_cia(APP_UPDATE_CIA_PATH, g_dl_size);
    if (install_result != 0) {
        if (g_title_deleted) {
            /* 既存タイトルは消えている。キャンセル扱いにせず、
             * 検証済みCIAからの再試行を出せる状態にする */
            g_can_retry = true;
            set_message("入れ直しに失敗しました。FBIで %s を入れてください",
                        APP_UPDATE_CIA_PATH);
            set_state(UPDATER_ERROR);
        } else if (install_result == -35) {
            set_message("キャンセルしました。今の版は無事です");
            set_state(UPDATER_CANCELLED);
        } else {
            set_state(UPDATER_ERROR);
            switch (install_result) {
            case -31:
                set_message("本体ファイルが開けません");
                break;
            case -32:
                set_message("AM の初期化に失敗しました (%08lX)",
                            (unsigned long)g_install_result);
                break;
            case -33:
                set_message("インストール開始に失敗しました (%08lX)",
                            (unsigned long)g_install_result);
                break;
            case -34:
                set_message("メモリ不足でインストールできません");
                break;
            case -36:
                set_message("インストール書き込みに失敗しました (%08lX)",
                            (unsigned long)g_install_result);
                break;
            case -37:
                set_message("インストールの確定に失敗しました (%08lX)",
                            (unsigned long)g_install_result);
                break;
            default:
                set_message("インストールに失敗しました (%d)",
                            install_result);
                break;
            }
        }
        g_busy = false;
        return;
    }
    remove(APP_UPDATE_CIA_PATH);
    progress_set(g_dl_size, g_dl_size);
    g_can_retry = false;
    g_title_deleted = false;
    set_state(UPDATER_DONE);
    if (g_downgrade)
        set_message("v%s を入れました。何かボタンを押すと再起動します",
                    g_new_version);
    else
        set_message("v%s に更新しました。何かボタンを押すと再起動します",
                    g_new_version);
    g_busy = false;
}

/* ---------- 公開 API ---------- */
/* Wi-Fi 未接続なら true。判定できない場合は false (通信を試みる)。
 * ACU_GetStatus: 1 = 未接続、3 = 接続済み (libctru ac.h)。 */
static bool wifi_not_connected(void)
{
    if (R_FAILED(acInit())) return false;
    u32 status = 0;
    Result res = ACU_GetStatus(&status);
    acExit();
    return R_SUCCEEDED(res) && status == 1;
}

void updaterStartCheck(void)
{
    if (g_busy) return;
    g_cancel_requested = false;
    progress_reset(0);
    set_remote_version("-");
    if (wifi_not_connected()) {
        set_message("Wi-Fiに接続されていません");
        set_state(UPDATER_ERROR);
        return;
    }
    set_state(UPDATER_CHECKING);
    set_message("更新を確認しています...");
    g_busy = true;
    Thread th = threadCreate(check_worker, NULL, 256 * 1024, 0x32, -2, true);
    if (!th) {
        g_busy = false;
        set_state(UPDATER_ERROR);
        set_message("更新確認を開始できません");
    }
}

void updaterStartApply(void)
{
    if (g_busy || updaterGetState() != UPDATER_AVAILABLE) return;
    g_downgrade = false;
    g_can_retry = false;
    g_title_deleted = false;
    g_cancel_requested = false;
    progress_reset(0);
    set_state(UPDATER_DOWNLOADING);
    set_message("ダウンロードの準備中...");
    g_busy = true;
    Thread th = threadCreate(apply_worker, NULL, 256 * 1024, 0x32, -2, true);
    if (!th) {
        g_busy = false;
        set_state(UPDATER_ERROR);
        set_message("ダウンロードを開始できません");
    }
}

/* v1.4 でワーカースレッド方式になったため、毎フレームのステップ処理は不要。
 * main.c 側の呼び出しを残すため互換用に置く。 */
void updaterStep(void)
{
}

void updaterRequestCancel(void)
{
    /* タイトル削除後はキャンセルを受け付けない */
    if (!g_title_deleted) g_cancel_requested = true;
}

bool updaterCanCancel(void)
{
    return g_busy && !g_title_deleted;
}

bool updaterCanRetryInstall(void)
{
    return !g_busy && g_can_retry && updaterGetState() == UPDATER_ERROR;
}

bool updaterRetryInstall(void)
{
    if (!updaterCanRetryInstall()) return false;
    g_can_retry = false;
    g_retry_install_only = true;
    g_cancel_requested = false;
    progress_reset(0);
    set_state(UPDATER_INSTALLING);
    set_message("インストールの準備中...");
    g_busy = true;
    Thread th = threadCreate(apply_worker, NULL, 256 * 1024, 0x32, -2, true);
    if (!th) {
        g_busy = false;
        g_retry_install_only = false;
        g_can_retry = true;   /* もう一度試せる状態に戻す */
        set_message("入れ直しを開始できません");
        set_state(UPDATER_ERROR);
        return false;
    }
    return true;
}

void updaterReset(void)
{
    if (g_busy) return;
    set_state(UPDATER_IDLE);
    progress_reset(0);
    g_can_retry = false;
    g_title_deleted = false;
    g_retry_install_only = false;
    set_remote_version("-");
    set_message("");
}

bool updaterIsBusy(void)
{
    return g_busy;
}
UpdaterState updaterGetState(void)
{
    UpdaterState st;
    state_lock();
    st = g_state;
    state_unlock();
    return st;
}
/* 書き換え途中の文字列を読まないよう、ロック下でコピーして返す */
const char* updaterGetMessage(void)
{
    static char buf[sizeof(g_message)];
    state_lock();
    snprintf(buf, sizeof(buf), "%s", g_message);
    state_unlock();
    return buf;
}
const char* updaterGetRemoteVersion(void)
{
    static char buf[sizeof(g_remote_version)];
    state_lock();
    snprintf(buf, sizeof(buf), "%s", g_remote_version);
    state_unlock();
    return buf;
}
int updaterGetProgressPercent(void) { return g_progress; }
unsigned long long updaterGetProgressDone(void) { return g_prog_done; }
unsigned long long updaterGetProgressTotal(void) { return g_prog_total; }
unsigned long long updaterGetProgressSpeed(void) { return g_prog_speed; }
int updaterGetEtaSeconds(void)
{
    u64 total = g_prog_total, done = g_prog_done, speed = g_prog_speed;
    if (!total) return -1;
    if (done >= total) return 0;
    if (speed < 1024) return -1; /* 速度が安定するまでは出さない */
    return (int)((total - done + speed - 1) / speed);
}

/* ---------- 好きなバージョン取得 (v1.18) ---------- */
#define VERSIONS_CAP (128 * 1024)
static UpdaterVersionEntry g_versions[UPDATER_MAX_VERSIONS];
static int g_version_count = 0;

static bool json_bool_true(const char *j, const char *k)
{
    const char *p = json_find_key(j, k);
    return p && strncmp(p, "true", 4) == 0;
}

/* 文字列リテラル外の '{' に対応する '}' の位置を返す (無ければ NULL)。
 * 入れ子オブジェクトがある場合は nested に 1 を立てる。 */
static char *json_object_end(char *obj, int *nested)
{
    int depth = 0;
    char *p = obj;
    *nested = 0;
    while (*p) {
        if (*p == '"') {
            const char *end = json_string_end(p);
            if (!end) return NULL;
            p = (char *)end;
            continue;
        }
        if (*p == '{') {
            depth++;
            if (depth > 1) *nested = 1;
        } else if (*p == '}') {
            depth--;
            if (depth == 0) return p;
        }
        p++;
    }
    return NULL;
}

/* versions.json の各オブジェクトを切り出して読む (新しい順に並んでいる前提)。
 * 致命的な不具合のあった版は blocked=true + reason 付きで載せ、選べなくする。
 * オブジェクト境界は文字列リテラル外の { } 対応で決めるので、
 * note/reason の中身やキー順・空白の変化で誤分割しない。 */
static int parse_versions(char *json)
{
    int count = 0;
    char *p = json;
    while (count < UPDATER_MAX_VERSIONS && *p) {
        char *obj, *end;
        int nested = 0;
        /* 文字列リテラル外の '{' を探す */
        obj = NULL;
        while (*p) {
            if (*p == '"') {
                const char *e = json_string_end(p);
                if (!e) return count;
                p = (char *)e;
                continue;
            }
            if (*p == '{') { obj = p; break; }
            p++;
        }
        if (!obj) break;
        end = json_object_end(obj, &nested);
        if (!end) break;
        if (nested) {   /* 外側オブジェクト。中身を走査する */
            p = obj + 1;
            continue;
        }
        {
            char saved = end[1];
            UpdaterVersionEntry *e = &g_versions[count];
            u64 code = 0, size = 0;
            bool ok;
            end[1] = 0;
            memset(e, 0, sizeof(*e));
            ok = json_string(obj, "version", e->version,
                             sizeof(e->version)) &&
                 json_u64(obj, "version_code", &code) &&
                 json_string(obj, "cia_url", e->cia_url,
                             sizeof(e->cia_url)) &&
                 json_u64(obj, "cia_size", &size) &&
                 json_string(obj, "cia_sha256", e->cia_sha256,
                             sizeof(e->cia_sha256));
            if (ok && code <= (u64)INT_MAX &&
                size > 0 && size <= 256ULL * 1024 * 1024 &&
                strlen(e->cia_sha256) == 64) {
                e->version_code = (int)code;
                e->cia_size = size;
                e->blocked = json_bool_true(obj, "blocked");
                json_string(obj, "reason", e->reason, sizeof(e->reason));
                json_string(obj, "note", e->note, sizeof(e->note));
                count++;
            }
            end[1] = saved;
        }
        p = end + 1;
    }
    return count;
}

static void version_list_worker(void *arg)
{
    (void)arg;
    progress_reset(0);
    set_message("バージョン一覧を取得しています...");
    Result soc_result = 0;
    CURLcode curl_result = CURLE_OK;
    if (!network_start(&soc_result, &curl_result)) {
        set_message("通信の初期化に失敗しました");
        set_state(UPDATER_ERROR);
        g_busy = false;
        return;
    }
    char *json = malloc(VERSIONS_CAP);
    if (!json) {
        network_stop();
        set_message("メモリ不足で一覧を取得できません");
        set_state(UPDATER_ERROR);
        g_busy = false;
        return;
    }
    size_t got = 0;
    long status = 0;
    bool overflow = false;
    curl_result = fetch_url(APP_VERSIONS_MANIFEST_URL, json, VERSIONS_CAP,
                            &got, &status, &overflow);
    network_stop();
    if (g_cancel_requested) {
        free(json);
        set_message("キャンセルしました。今の版は無事です");
        set_state(UPDATER_CANCELLED);
        g_busy = false;
        return;
    }
    if (overflow || curl_result != CURLE_OK || status != 200) {
        free(json);
        set_state(UPDATER_ERROR);
        if (status != 200 && curl_result == CURLE_OK)
            set_message("一覧が取得できません (HTTP %ld)", status);
        else
            set_message("一覧が取得できません (curl %d)", (int)curl_result);
        g_busy = false;
        return;
    }
    {
        int parsed = parse_versions(json);
        state_lock();
        g_version_count = parsed;
        state_unlock();
    }
    free(json);
    if (updaterVersionCount() <= 0) {
        set_message("一覧の形式が不正です");
        set_state(UPDATER_ERROR);
        g_busy = false;
        return;
    }
    set_remote_version(g_versions[0].version);
    set_message("入れたいバージョンを選んでください");
    set_state(UPDATER_LIST_READY);
    g_busy = false;
}

void updaterStartVersionList(void)
{
    if (g_busy) return;
    g_cancel_requested = false;
    progress_reset(0);
    state_lock();
    g_version_count = 0;
    state_unlock();
    if (wifi_not_connected()) {
        set_state(UPDATER_ERROR);
        set_message("Wi-Fiに接続されていません");
        return;
    }
    set_state(UPDATER_CHECKING);
    set_message("バージョン一覧を取得しています...");
    g_busy = true;
    Thread th = threadCreate(version_list_worker, NULL, 256 * 1024, 0x32, -2, true);
    if (!th) {
        g_busy = false;
        set_state(UPDATER_ERROR);
        set_message("一覧取得を開始できません");
    }
}

int updaterVersionCount(void)
{
    int n;
    state_lock();
    n = g_version_count;
    state_unlock();
    return n;
}

/* 一覧は取得完了後 (busy でない時) にだけ読む前提。
 * 件数チェックだけロック下で行う。 */
const UpdaterVersionEntry *updaterVersionAt(int index)
{
    if (index < 0 || index >= updaterVersionCount()) return NULL;
    return &g_versions[index];
}

bool updaterStartInstallVersion(int index)
{
    if (g_busy || index < 0 || index >= updaterVersionCount())
        return false;
    const UpdaterVersionEntry *e = &g_versions[index];
    if (e->blocked) return false;
    snprintf(g_dl_url, sizeof(g_dl_url), "%s", e->cia_url);
    snprintf(g_dl_hash, sizeof(g_dl_hash), "%s", e->cia_sha256);
    g_dl_size = e->cia_size;
    snprintf(g_new_version, sizeof(g_new_version), "%s", e->version);
    g_downgrade = e->version_code <= APP_VERSION_CODE;
    g_can_retry = false;
    g_title_deleted = false;
    g_cancel_requested = false;
    progress_reset(0);
    set_state(UPDATER_DOWNLOADING);
    set_message("ダウンロードの準備中...");
    g_busy = true;
    Thread th = threadCreate(apply_worker, NULL, 256 * 1024, 0x32, -2, true);
    if (!th) {
        g_busy = false;
        set_state(UPDATER_ERROR);
        set_message("ダウンロードを開始できません");
        return false;
    }
    return true;
}
