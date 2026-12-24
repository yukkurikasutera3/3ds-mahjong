#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include "bgm.h"

#define BGM_RATE 22050
#define BGM_BUF_SAMPLES 11025   /* 0.5秒 x2バッファ x2曲 */
#define BGM_TRACKS 3
/* メニューは通常音量、対局は控えめ (本人指示) */
static const float g_bgm_target_volume[BGM_TRACKS] = { 0.75f, 0.30f, 0.65f };
static const char *const g_bgm_path[BGM_TRACKS] = {
    "romfs:/bgm_menu.pcm",
    "romfs:/bgm_game.pcm",
    "romfs:/bgm_riichi.pcm"
};
/* フェード速度 (1フレームあたり)。イン約1.5秒、アウト約0.75秒 */
#define BGM_FADE_IN_STEP 0.0085f
#define BGM_FADE_OUT_STEP 0.017f

typedef struct {
    FILE *file;
    s16 *buf[2];
    ndspWaveBuf wave[2];
    float volume;
    bool ready;
} BgmTrack;

static BgmTrack g_tracks[BGM_TRACKS];
static bool g_bgm_ready = false;
static bool g_ndsp_inited = false;
static aptHookCookie g_bgm_hook;

/* ファイル末尾に達したら先頭へ戻って読み続ける (サンプル単位で
 * 継ぎ目なくループする。境界の音自体はクロスフェード済み)。 */
static void bgm_fill(BgmTrack *t, s16 *dst, int samples)
{
    size_t want = (size_t)samples * 2; /* ステレオ分 */
    size_t got = 0;
    while (got < want) {
        size_t n = fread(dst + got, sizeof(s16), want - got, t->file);
        if (n == 0) {
            if (fseek(t->file, 0, SEEK_SET) != 0) break;
            n = fread(dst + got, sizeof(s16), want - got, t->file);
            if (n == 0) break;
        }
        got += n;
    }
    if (got < want)
        memset(dst + got, 0, (want - got) * sizeof(s16));
    DSP_FlushDataCache(dst, want * sizeof(s16));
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
        else if (hook == APTHOOK_ONRESTORE || hook == APTHOOK_ONWAKEUP)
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
        for (j = 0; j < 2; j++) {
            t->buf[j] = (s16 *)linearAlloc(BGM_BUF_SAMPLES * 2 *
                                           sizeof(s16));
            if (!t->buf[j]) break;
        }
        if (j < 2) continue;   /* 片方だけでも鳴らす */
        ndspChnReset(i);
        ndspChnSetInterp(i, NDSP_INTERP_LINEAR);
        ndspChnSetRate(i, BGM_RATE);
        ndspChnSetFormat(i, NDSP_FORMAT_STEREO_PCM16);
        t->volume = 0.0f;
        bgm_set_volume(i, 0.0f);
        for (j = 0; j < 2; j++) {
            bgm_fill(t, t->buf[j], BGM_BUF_SAMPLES);
            t->wave[j].data_pcm16 = t->buf[j];
            t->wave[j].nsamples = BGM_BUF_SAMPLES;
            ndspChnWaveBufAdd(i, &t->wave[j]);
        }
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
        if (!t->ready) continue;
        for (j = 0; j < 2; j++) {
            if (t->wave[j].status == NDSP_WBUF_DONE) {
                bgm_fill(t, t->buf[j], BGM_BUF_SAMPLES);
                ndspChnWaveBufAdd(i, &t->wave[j]);
            }
        }
        /* mode: 1=メニュー / 2=対局 / 3=リーチ (track0..2) / 0=無音 */
        target = (mode == i + 1) ? g_bgm_target_volume[i] : 0.0f;
        if (t->volume < target) {
            t->volume += BGM_FADE_IN_STEP;
            if (t->volume > target) t->volume = target;
            bgm_set_volume(i, t->volume);
        } else if (t->volume > target) {
            t->volume -= BGM_FADE_OUT_STEP;
            if (t->volume < target) t->volume = target;
            bgm_set_volume(i, t->volume);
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
        for (j = 0; j < 2; j++) {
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

bool bgm_is_ready(void)
{
    return g_bgm_ready;
}
