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
 * MIDI Player との違い: あちらは libcurl + ワーカースレッドだが、本アプリの
 * ビルド環境 (devkitPro portlibs) には curl が無いため、転送には libctru 標準の
 * httpc を使い、処理は updaterStep() を毎フレーム呼ぶ協調型で少しずつ進める。
 * TLS の証明書検証は MIDI Player と同様に無効化し、改ざん・破損の検出は
 * マニフェストの SHA-256 照合で行う。
 */
#include "updater.h"
#include <3ds.h>
#include <3ds/services/am.h>
#include <3ds/services/httpc.h>
#include <3ds/services/sslc.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define MANIFEST_CAP 16384
#define IO_CHUNK 32768
#define MAX_REDIRECTS 8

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
static bool json_string(const char*j,const char*k,char*out,size_t cap){char pat[64];snprintf(pat,sizeof(pat),"\"%s\"",k);const char*p=strstr(j,pat);if(!p)return false;p=strchr(p+strlen(pat),':');if(!p)return false;p++;while(*p==' '||*p=='\t'||*p=='\r'||*p=='\n')p++;if(*p!='\"')return false;p++;size_t n=0;while(*p&&*p!='\"'&&n+1<cap){if(*p=='\\'&&p[1])p++;out[n++]=*p++;}out[n]=0;return *p=='\"';}
static bool json_u64(const char*j,const char*k,u64*out){char pat[64];snprintf(pat,sizeof(pat),"\"%s\"",k);const char*p=strstr(j,pat);if(!p)return false;p=strchr(p+strlen(pat),':');if(!p)return false;p++;while(*p==' '||*p=='\t')p++;char*e;unsigned long long v=strtoull(p,&e,10);if(e==p)return false;*out=v;return true;}

/* ---------- 状態 ---------- */
static UpdaterState g_state = UPDATER_IDLE;
static char g_message[160] = "";
static char g_remote_version[24] = "-";
static int g_progress = 0;
static volatile bool g_cancel = false;

/* 確認フェーズから適用フェーズへ引き継ぐマニフェスト情報 */
static char g_dl_url[1024] = "";
static char g_dl_hash[80] = "";
static u64 g_dl_size = 0;
static char g_new_version[24] = "-";

/* 協調型ステップの内部フェーズ */
enum {
    PH_NONE = 0,
    PH_MANIFEST_OPEN, PH_MANIFEST_READ,
    PH_DL_OPEN, PH_DL_READ, PH_DL_VERIFY,
    PH_INST_OPEN, PH_INST_WRITE
};
static int g_phase = PH_NONE;
static bool g_httpc_ready = false;
static httpcContext g_ctx;
static bool g_ctx_open = false;
static u32 g_http_status = 0;
static u32 g_content_total = 0;
static char g_manifest[MANIFEST_CAP];
static size_t g_manifest_used = 0;
static FILE *g_file = NULL;
static Sha256 g_sha;
static u64 g_written = 0;
static u8 g_io[IO_CHUNK];
static Handle g_cia_handle = 0;
static bool g_am_ready = false;
static u64 g_inst_offset = 0;

static void set_message(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_message, sizeof(g_message), fmt, ap);
    va_end(ap);
}

static void httpc_cleanup(void)
{
    if (g_ctx_open) {
        httpcCloseContext(&g_ctx);
        g_ctx_open = false;
    }
    if (g_httpc_ready) {
        httpcExit();
        g_httpc_ready = false;
    }
}

static bool httpc_begin(void)
{
    if (g_httpc_ready) return true;
    Result res = httpcInit(0x100000);
    if (R_FAILED(res)) res = httpcInit(0);
    if (R_FAILED(res)) {
        set_message("通信の初期化に失敗しました (%08lX)", (unsigned long)res);
        return false;
    }
    g_httpc_ready = true;
    return true;
}

/* URL を開いてリダイレクトを追い、最終応答 (200) の読み取り準備をする。
 * 成功で true。g_http_status に最終ステータスが入る。 */
static bool http_open_follow(const char *url)
{
    char cur[1024];
    snprintf(cur, sizeof(cur), "%s", url);
    for (int redir = 0; redir <= MAX_REDIRECTS; redir++) {
        Result res = httpcOpenContext(&g_ctx, HTTPC_METHOD_GET, cur, 0);
        if (R_FAILED(res)) {
            set_message("接続に失敗しました (%08lX)", (unsigned long)res);
            return false;
        }
        g_ctx_open = true;
        httpcSetSSLOpt(&g_ctx, SSLCOPT_DisableVerify);
        httpcAddRequestHeaderField(&g_ctx, "User-Agent", "3DS-Mahjong-Updater/" APP_VERSION);
        httpcAddRequestHeaderField(&g_ctx, "Accept", "*/*");
        res = httpcBeginRequest(&g_ctx);
        if (R_FAILED(res)) {
            set_message("要求に失敗しました (%08lX)", (unsigned long)res);
            httpc_cleanup();
            return false;
        }
        u32 status = 0;
        httpcGetResponseStatusCode(&g_ctx, &status);
        if (status >= 300 && status < 400) {
            char loc[1024];
            loc[0] = 0;
            httpcGetResponseHeader(&g_ctx, "Location", loc, sizeof(loc));
            httpcCloseContext(&g_ctx);
            g_ctx_open = false;
            if (!loc[0]) {
                g_http_status = status;
                set_message("転送先が分かりません (HTTP %lu)", (unsigned long)status);
                httpc_cleanup();
                return false;
            }
            snprintf(cur, sizeof(cur), "%s", loc);
            continue;
        }
        g_http_status = status;
        u32 dl = 0, total = 0;
        httpcGetDownloadSizeState(&g_ctx, &dl, &total);
        g_content_total = total;
        return true;
    }
    set_message("転送が多すぎます");
    httpc_cleanup();
    return false;
}

/* 1ステップ分の受信。戻り値: 1=データが来た / 0=完了 / -1=エラー。
 * 受信したバイトは g_io に入り、長さは *out_len。 */
static int http_read_chunk(u32 *out_len)
{
    u32 before = 0, after = 0, total = 0;
    httpcGetDownloadSizeState(&g_ctx, &before, &total);
    Result res = httpcReceiveData(&g_ctx, g_io, IO_CHUNK);
    httpcGetDownloadSizeState(&g_ctx, &after, &total);
    if (total) g_content_total = total;
    *out_len = (after >= before) ? (after - before) : 0;
    if (res == (Result)HTTPC_RESULTCODE_DOWNLOADPENDING) return 1;
    if (R_FAILED(res)) {
        set_message("受信に失敗しました (%08lX)", (unsigned long)res);
        return -1;
    }
    return 0; /* 完了 (最後のチャンクを含む) */
}

static void fail_with_message(void)
{
    httpc_cleanup();
    if (g_file) { fclose(g_file); g_file = NULL; }
    if (g_phase == PH_DL_OPEN || g_phase == PH_DL_READ || g_phase == PH_DL_VERIFY)
        remove(APP_UPDATE_PART_PATH);
    g_phase = PH_NONE;
    g_state = UPDATER_ERROR;
}

static void do_cancel(void)
{
    httpc_cleanup();
    if (g_file) { fclose(g_file); g_file = NULL; }
    remove(APP_UPDATE_PART_PATH);
    if (g_am_ready) {
        if (g_cia_handle) AM_CancelCIAInstall(g_cia_handle);
        amExit();
        g_am_ready = false;
        g_cia_handle = 0;
    }
    g_phase = PH_NONE;
    g_state = UPDATER_CANCELLED;
    set_message("キャンセルしました。今の版は無事です");
}

/* ---------- 確認フェーズ ---------- */
static void step_check(void)
{
    if (g_cancel) { do_cancel(); return; }
    if (g_phase == PH_MANIFEST_OPEN) {
        if (!http_open_follow(APP_UPDATE_MANIFEST_URL)) { fail_with_message(); return; }
        if (g_http_status != 200) {
            set_message("更新情報が取得できません (HTTP %lu)", (unsigned long)g_http_status);
            fail_with_message();
            return;
        }
        g_manifest_used = 0;
        g_manifest[0] = 0;
        g_phase = PH_MANIFEST_READ;
        return;
    }
    if (g_phase == PH_MANIFEST_READ) {
        u32 len = 0;
        int r = http_read_chunk(&len);
        if (r < 0) { fail_with_message(); return; }
        if (len > 0) {
            if (g_manifest_used + len >= MANIFEST_CAP) {
                set_message("更新情報が大きすぎます");
                fail_with_message();
                return;
            }
            memcpy(g_manifest + g_manifest_used, g_io, len);
            g_manifest_used += len;
            g_manifest[g_manifest_used] = 0;
        }
        if (r == 1) return; /* 継続 */
        /* 完了: パースして比較 */
        httpc_cleanup();
        g_phase = PH_NONE;
        char version[24], url[1024], hash[80];
        u64 code = 0, size = 0;
        bool ok = json_string(g_manifest, "version", version, sizeof(version)) &&
                  json_u64(g_manifest, "version_code", &code) &&
                  json_string(g_manifest, "cia_url", url, sizeof(url)) &&
                  json_u64(g_manifest, "cia_size", &size) &&
                  json_string(g_manifest, "cia_sha256", hash, sizeof(hash));
        if (!ok || size == 0 || size > 256ULL * 1024 * 1024) {
            g_state = UPDATER_ERROR;
            set_message("更新情報の形式が不正です");
            return;
        }
        snprintf(g_remote_version, sizeof(g_remote_version), "%s", version);
        if (code <= (u64)APP_VERSION_CODE) {
            g_state = UPDATER_CURRENT;
            set_message("最新です (v%s)", APP_VERSION);
            return;
        }
        snprintf(g_dl_url, sizeof(g_dl_url), "%s", url);
        snprintf(g_dl_hash, sizeof(g_dl_hash), "%s", hash);
        g_dl_size = size;
        snprintf(g_new_version, sizeof(g_new_version), "%s", version);
        g_state = UPDATER_AVAILABLE;
        set_message("新しい版 v%s があります (%llu KB)",
                    version, (unsigned long long)(size / 1024ULL));
        return;
    }
}

/* ---------- 適用フェーズ (ダウンロード→検証→インストール) ---------- */
static void step_apply(void)
{
    if (g_cancel && g_phase != PH_INST_WRITE) { do_cancel(); return; }
    switch (g_phase) {
    case PH_DL_OPEN: {
        mkdir("sdmc:/cias", 0777);
        g_file = fopen(APP_UPDATE_PART_PATH, "wb");
        if (!g_file) {
            set_message("SDカードに書けません");
            fail_with_message();
            return;
        }
        sha_init(&g_sha);
        g_written = 0;
        g_progress = 0;
        if (!http_open_follow(g_dl_url)) { fail_with_message(); return; }
        if (g_http_status != 200) {
            set_message("本体が取得できません (HTTP %lu)", (unsigned long)g_http_status);
            fail_with_message();
            return;
        }
        g_phase = PH_DL_READ;
        set_message("v%s をダウンロード中... B: キャンセル", g_new_version);
        return;
    }
    case PH_DL_READ: {
        u32 len = 0;
        int r = http_read_chunk(&len);
        if (r < 0) { fail_with_message(); return; }
        if (len > 0) {
            if (fwrite(g_io, 1, len, g_file) != len) {
                set_message("SDカードへの書き込みに失敗しました");
                fail_with_message();
                return;
            }
            sha_update(&g_sha, g_io, len);
            g_written += len;
            if (g_dl_size)
                g_progress = (int)((g_written * 100ULL) / g_dl_size);
        }
        if (r == 1) return;
        fclose(g_file);
        g_file = NULL;
        httpc_cleanup();
        g_phase = PH_DL_VERIFY;
        return;
    }
    case PH_DL_VERIFY: {
        u8 digest[32];
        char actual[65];
        sha_final(&g_sha, digest);
        hex32(digest, actual);
        if (g_written != g_dl_size) {
            remove(APP_UPDATE_PART_PATH);
            g_phase = PH_NONE;
            g_state = UPDATER_ERROR;
            set_message("サイズが一致しません");
            return;
        }
        if (strlen(g_dl_hash) != 64 || strcasecmp(actual, g_dl_hash) != 0) {
            remove(APP_UPDATE_PART_PATH);
            g_phase = PH_NONE;
            g_state = UPDATER_ERROR;
            set_message("検証 (SHA-256) に失敗しました");
            return;
        }
        remove(APP_UPDATE_CIA_PATH);
        if (rename(APP_UPDATE_PART_PATH, APP_UPDATE_CIA_PATH) != 0) {
            remove(APP_UPDATE_PART_PATH);
            g_phase = PH_NONE;
            g_state = UPDATER_ERROR;
            set_message("ファイルの確定に失敗しました");
            return;
        }
        /* インストールへ */
        g_state = UPDATER_INSTALLING;
        g_phase = PH_INST_OPEN;
        g_progress = 0;
        set_message("v%s をインストール中...", g_new_version);
        return;
    }
    case PH_INST_OPEN: {
        g_file = fopen(APP_UPDATE_CIA_PATH, "rb");
        if (!g_file) {
            g_phase = PH_NONE;
            g_state = UPDATER_ERROR;
            set_message("本体ファイルが開けません");
            return;
        }
        Result res = amInit();
        if (R_FAILED(res)) {
            fclose(g_file);
            g_file = NULL;
            g_phase = PH_NONE;
            g_state = UPDATER_ERROR;
            set_message("AM の初期化に失敗しました (%08lX)", (unsigned long)res);
            return;
        }
        g_am_ready = true;
        res = AM_StartCiaInstall(MEDIATYPE_SD, &g_cia_handle);
        if (R_FAILED(res)) {
            amExit();
            g_am_ready = false;
            fclose(g_file);
            g_file = NULL;
            g_phase = PH_NONE;
            g_state = UPDATER_ERROR;
            set_message("インストール開始に失敗しました (%08lX)", (unsigned long)res);
            return;
        }
        g_inst_offset = 0;
        g_phase = PH_INST_WRITE;
        return;
    }
    case PH_INST_WRITE: {
        if (g_cancel) { do_cancel(); return; }
        size_t n = fread(g_io, 1, IO_CHUNK, g_file);
        if (n == 0) {
            Result res = AM_FinishCiaInstall(g_cia_handle);
            g_cia_handle = 0;
            amExit();
            g_am_ready = false;
            fclose(g_file);
            g_file = NULL;
            remove(APP_UPDATE_CIA_PATH);
            g_phase = PH_NONE;
            if (R_FAILED(res)) {
                g_state = UPDATER_ERROR;
                set_message("インストールの確定に失敗しました (%08lX)", (unsigned long)res);
                return;
            }
            g_progress = 100;
            g_state = UPDATER_DONE;
            set_message("v%s に更新しました。再起動してください", g_new_version);
            return;
        }
        u32 written = 0;
        Result res = FSFILE_Write(g_cia_handle, &written, g_inst_offset, g_io, (u32)n, FS_WRITE_FLUSH);
        if (R_FAILED(res) || written != n) {
            AM_CancelCIAInstall(g_cia_handle);
            g_cia_handle = 0;
            amExit();
            g_am_ready = false;
            fclose(g_file);
            g_file = NULL;
            g_phase = PH_NONE;
            g_state = UPDATER_ERROR;
            set_message("インストール書き込みに失敗しました (%08lX)", (unsigned long)res);
            return;
        }
        g_inst_offset += written;
        if (g_dl_size)
            g_progress = (int)((g_inst_offset * 100ULL) / g_dl_size);
        return;
    }
    default:
        return;
    }
}

/* ---------- 公開 API ---------- */
void updaterStartCheck(void)
{
    if (updaterIsBusy()) return;
    g_cancel = false;
    g_progress = 0;
    snprintf(g_remote_version, sizeof(g_remote_version), "-");
    g_state = UPDATER_CHECKING;
    set_message("更新を確認しています...");
    if (!httpc_begin()) {
        g_state = UPDATER_ERROR;
        return;
    }
    g_phase = PH_MANIFEST_OPEN;
}

void updaterStartApply(void)
{
    if (updaterIsBusy() || g_state != UPDATER_AVAILABLE) return;
    g_cancel = false;
    g_progress = 0;
    g_state = UPDATER_DOWNLOADING;
    set_message("ダウンロードの準備中...");
    if (!httpc_begin()) {
        g_state = UPDATER_ERROR;
        return;
    }
    g_phase = PH_DL_OPEN;
}

void updaterStep(void)
{
    if (g_state == UPDATER_CHECKING) step_check();
    else if (g_state == UPDATER_DOWNLOADING || g_state == UPDATER_INSTALLING) step_apply();
}

void updaterRequestCancel(void)
{
    g_cancel = true;
}

void updaterReset(void)
{
    if (updaterIsBusy()) return;
    httpc_cleanup();
    g_phase = PH_NONE;
    g_state = UPDATER_IDLE;
    g_progress = 0;
    snprintf(g_remote_version, sizeof(g_remote_version), "-");
    set_message("");
}

bool updaterIsBusy(void)
{
    return g_state == UPDATER_CHECKING || g_state == UPDATER_DOWNLOADING ||
           g_state == UPDATER_INSTALLING;
}
UpdaterState updaterGetState(void) { return g_state; }
const char* updaterGetMessage(void) { return g_message; }
const char* updaterGetRemoteVersion(void) { return g_remote_version; }
int updaterGetProgressPercent(void) { return g_progress; }
