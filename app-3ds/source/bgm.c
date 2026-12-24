#include <3ds.h>
#include <stdio.h>
#include <string.h>
#define MINIMP3_IMPLEMENTATION
#include "minimp3.h"
#include "bgm.h"

/* v1.24.1: BGMはMP3 (CBR 160kbps、ステレオ32000Hz) をminimp3で
 * デコードしながらndspへ流す。PCM16直置き (v1.24.0、3曲約18MB)
 * から3曲合計約4.3MBになり、CIAが約21MBから約1/3になる。
 * ループは「ループx3をエンコードして真ん中の1ループ分の
 * フレームだけ切り出した」ものなので、ファイル末尾から先頭へ
 * 戻ってもデコーダ状態まで周期的に一致し、継ぎ目が出ない
 * (bgm/make_bgm_mp3.py)。デコーダはループで初期化しないこと。 */
#define BGM_RATE 32000
#define BGM_FRAME_SAMPLES 1152
#define BGM_BUF_FRAMES 2                 /* 1バッファ=2フレーム=72ms */
#define BGM_BUF_SAMPLES (BGM_FRAME_SAMPLES * BGM_BUF_FRAMES)
#define BGM_BUFS 4                       /* 合計288ms分を先行キュー */
#define BGM_TRACKS 3
#define BGM_INBUF_BYTES 8192
/* メニューは通常音量、対局は控えめ (本人指示) */
static const float g_bgm_target_volume[BGM_TRACKS] = { 0.75f, 0.30f, 0.65f };
static const char *const g_bgm_path[BGM_TRACKS] = {
    "romfs:/bgm_menu.mp3",
    "romfs:/bgm_game.mp3",
    "romfs:/bgm_riichi.mp3"
};
/* フェード速度 (1フレームあたり)。イン約1.5秒、アウト約0.75秒 */
#define BGM_FADE_IN_STEP 0.0085f
#define BGM_FADE_OUT_STEP 0.017f

typedef struct {
    FILE *file;
    mp3dec_t dec;
    unsigned char inbuf[BGM_INBUF_BYTES];
    int inbuf_len;
    int inbuf_pos;
    s16 *buf[BGM_BUFS];
    ndspWaveBuf wave[BGM_BUFS];
    float volume;
    bool ready;
    bool active;    /* 鳴らす対象 (音量>0かフェードイン中)。無音の間は
                       デコードも再生も止めてCPUを使わない */
} BgmTrack;

static BgmTrack g_tracks[BGM_TRACKS];
static bool g_bgm_ready = false;
static float g_bgm_master = 1.0f;
static bool g_ndsp_inited = false;
static aptHookCookie g_bgm_hook;

/* 入力バッファへファイルから補充する。末尾に達したら先頭へ戻る
 * (ループ。デコーダ状態は初期化しない)。 */
static bool bgm_refill(BgmTrack *t)
{
    size_t want, got;
    if (t->inbuf_pos > 0) {
        memmove(t->inbuf, t->inbuf + t->inbuf_pos,
                (size_t)(t->inbuf_len - t->inbuf_pos));
        t->inbuf_len -= t->inbuf_pos;
        t->inbuf_pos = 0;
    }
    if (t->inbuf_len >= BGM_INBUF_BYTES) return true;
    want = (size_t)(BGM_INBUF_BYTES - t->inbuf_len);
    got = fread(t->inbuf + t->inbuf_len, 1, want, t->file);
    t->inbuf_len += (int)got;
    if (got < want) {
        /* ファイル末尾。先頭へ戻って続きを読む */
        if (fseek(t->file, 0, SEEK_SET) != 0)
            return t->inbuf_len > 0;
        clearerr(t->file);
        want -= got;
        got = fread(t->inbuf + t->inbuf_len, 1, want, t->file);
        t->inbuf_len += (int)got;
    }
    return t->inbuf_len > 0;
}

/* MP3をBGM_BUF_FRAMESフレーム分デコードしてdstへ書く。
 * 失敗した分は無音で埋める (再生自体は止めない)。 */
static void bgm_fill(BgmTrack *t, s16 *dst)
{
    int done = 0;
    while (done < BGM_BUF_FRAMES) {
        int remaining = t->inbuf_len - t->inbuf_pos;
        mp3dec_frame_info_t info;
        int samples;
        if (remaining < 1024) {
            if (!bgm_refill(t)) break;
            remaining = t->inbuf_len - t->inbuf_pos;
            if (remaining <= 0) break;
        }
        samples = mp3dec_decode_frame(
            &t->dec, t->inbuf + t->inbuf_pos, remaining,
            dst + done * BGM_FRAME_SAMPLES * 2, &info);
        if (info.frame_bytes <= 0) {
            if (!bgm_refill(t)) break;
            continue;
        }
        t->inbuf_pos += info.frame_bytes;
        if (samples == BGM_FRAME_SAMPLES && info.channels == 2)
            done++;
        /* 想定外のフレームは読み飛ばす (同梱ファイルは全て
         * 32000Hzステレオ1152サンプル/フレーム) */
    }
    if (done < BGM_BUF_FRAMES)
        memset(dst + done * BGM_FRAME_SAMPLES * 2, 0,
               (size_t)(BGM_BUF_FRAMES - done) *
                   BGM_FRAME_SAMPLES * 2 * sizeof(s16));
    DSP_FlushDataCache(dst, BGM_BUF_SAMPLES * 2 * sizeof(s16));
}

static void bgm_set_volume(int ch, float v)
{
    float mix[12];
    memset(mix, 0, sizeof(mix));
    mix[0] = v;
    mix[1] = v;
    ndspChnSetMix(ch, mix);
}

static void bgm_apt_hook(APT_HookType hook, void *param)
{
    int i;
    (void)param;
    if (!g_bgm_ready) return;
    for (i = 0; i < BGM_TRACKS; i++) {
        if (!g_tracks[i].ready) continue;
        if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP)
            ndspChnSetPaused(i, true);
        else if ((hook == APTHOOK_ONRESTORE ||
                  hook == APTHOOK_ONWAKEUP) && g_tracks[i].active)
            ndspChnSetPaused(i, false);
    }
}

void bgm_init(void)
{
    int i, j;
    if (g_bgm_ready) return;
    memset(g_tracks, 0, sizeof(g_tracks));
    if (ndspInit() != 0) return;
    g_ndsp_inited = true;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    for (i = 0; i < BGM_TRACKS; i++) {
        BgmTrack *t = &g_tracks[i];
        t->file = fopen(g_bgm_path[i], "rb");
        if (!t->file) continue;
        for (j = 0; j < BGM_BUFS; j++) {
            t->buf[j] = (s16 *)linearAlloc(BGM_BUF_SAMPLES * 2 *
                                           sizeof(s16));
            if (!t->buf[j]) break;
        }
        if (j < BGM_BUFS) continue;
        mp3dec_init(&t->dec);
        ndspChnReset(i);
        ndspChnSetInterp(i, NDSP_INTERP_LINEAR);
        ndspChnSetRate(i, BGM_RATE);
        ndspChnSetFormat(i, NDSP_FORMAT_STEREO_PCM16);
        t->volume = 0.0f;
        t->active = false;
        bgm_set_volume(i, 0.0f);
        for (j = 0; j < BGM_BUFS; j++) {
            bgm_fill(t, t->buf[j]);
            t->wave[j].data_pcm16 = t->buf[j];
            t->wave[j].nsamples = BGM_BUF_SAMPLES;
            ndspChnWaveBufAdd(i, &t->wave[j]);
        }
        /* 最初のbgm_updateで対象になった曲だけ再生を始める */
        ndspChnSetPaused(i, true);
        t->ready = true;
    }
    if (!g_tracks[0].ready && !g_tracks[1].ready &&
        !g_tracks[2].ready) {
        bgm_exit();
        return;
    }
    aptHook(&g_bgm_hook, bgm_apt_hook, NULL);
    g_bgm_ready = true;
}

void bgm_update(BgmMode mode)
{
    int i, j;
    if (!g_bgm_ready) return;
    for (i = 0; i < BGM_TRACKS; i++) {
        BgmTrack *t = &g_tracks[i];
        float target;
        bool want_active;
        if (!t->ready) continue;
        /* mode: 1=メニュー / 2=対局 / 3=リーチ (track0..2) / 0=無音 */
        target = (mode == i + 1) ? g_bgm_target_volume[i] * g_bgm_master : 0.0f;
        want_active = target > 0.0f || t->volume > 0.0f;
        if (want_active && !t->active) {
            t->active = true;
            ndspChnSetPaused(i, false);
        }
        if (t->active) {
            for (j = 0; j < BGM_BUFS; j++) {
                if (t->wave[j].status == NDSP_WBUF_DONE) {
                    bgm_fill(t, t->buf[j]);
                    ndspChnWaveBufAdd(i, &t->wave[j]);
                }
            }
        }
        if (t->volume < target) {
            float step = (target - t->volume) * 0.25f;
            t->volume += step > BGM_FADE_IN_STEP ? step : BGM_FADE_IN_STEP;
            if (t->volume > target) t->volume = target;
            bgm_set_volume(i, t->volume);
        } else if (t->volume > target) {
            float step = (t->volume - target) * 0.25f;
            t->volume -= step > BGM_FADE_OUT_STEP ? step : BGM_FADE_OUT_STEP;
            if (t->volume < target) t->volume = target;
            bgm_set_volume(i, t->volume);
        }
        if (!want_active && t->active) {
            /* フェードアウト完了。止めてデコード負荷をなくす */
            t->active = false;
            ndspChnSetPaused(i, true);
        }
    }
}

void bgm_exit(void)
{
    int i, j;
    if (g_bgm_ready) {
        aptUnhook(&g_bgm_hook);
        g_bgm_ready = false;
    }
    for (i = 0; i < BGM_TRACKS; i++) {
        BgmTrack *t = &g_tracks[i];
        if (t->ready) {
            ndspChnWaveBufClear(i);
            t->ready = false;
        }
        for (j = 0; j < BGM_BUFS; j++) {
            if (t->buf[j]) {
                linearFree(t->buf[j]);
                t->buf[j] = NULL;
            }
        }
        if (t->file) {
            fclose(t->file);
            t->file = NULL;
        }
    }
    if (g_ndsp_inited) {
        ndspExit();
        g_ndsp_inited = false;
    }
}

void bgm_set_master_volume(float v)
{
    if (v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;
    g_bgm_master = v;
}

bool bgm_is_ready(void)
{
    return g_bgm_ready;
}
