#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include "se.h"

/* BGM は ndsp チャンネル0..2 を使うので、SE は3..10を巡回する。
 * 同じ音が重なっても前の再生を止めずに済むよう複数チャンネル持つ。 */
#define SE_RATE 22050
#define SE_CH_FIRST 3
#define SE_CH_COUNT 8
#define SE_XOR_KEY 0xA5
/* 洗牌・太鼓でも数秒。異常に大きいファイルは読まない */
#define SE_MAX_BYTES (22050 * 2 * 2 * 6)

static const char *const g_se_path[SE_COUNT] = {
    "romfs:/se_dahai.bin",
    "romfs:/se_dahai_strong.bin",
    "romfs:/se_open.bin",
    "romfs:/se_riichi.bin",
    "romfs:/se_pay.bin",
    "romfs:/se_wash.bin",
    "romfs:/se_taiko.bin",
    "romfs:/se_hyoshigi.bin",
    "romfs:/se_quiz_correct.bin",
    "romfs:/se_quiz_close.bin",
    "romfs:/se_quiz_wrong.bin"
};
/* 場面ごとの音量。打牌は頻繁なので控えめ、和了系は少し大きく */
static const float g_se_volume[SE_COUNT] = {
    0.55f, 0.80f, 0.70f, 0.75f, 0.60f, 0.50f, 0.85f, 0.55f,
    0.60f, 0.75f, 0.90f
};

typedef struct {
    s16 *data;      /* linearAlloc 済み PCM16 ステレオ */
    int samples;    /* ステレオ1組を1サンプルとして数える */
} SeClip;

static SeClip g_clips[SE_COUNT];
static ndspWaveBuf g_wave[SE_CH_COUNT];
static int g_next_ch = 0;
#define SE_DELAY_MAX 4
static struct { SeId id; int frames; } g_delayed[SE_DELAY_MAX];
static bool g_se_ready = false;
static float g_se_master = 1.0f;
static aptHookCookie g_se_hook;

static void se_apt_hook(APT_HookType hook, void *param)
{
    int i;
    (void)param;
    if (!g_se_ready) return;
    for (i = 0; i < SE_CH_COUNT; i++) {
        if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP)
            ndspChnSetPaused(SE_CH_FIRST + i, true);
        else if (hook == APTHOOK_ONRESTORE || hook == APTHOOK_ONWAKEUP)
            ndspChnSetPaused(SE_CH_FIRST + i, false);
    }
}

static bool se_load_clip(int id)
{
    FILE *f = fopen(g_se_path[id], "rb");
    long size;
    unsigned char *raw;
    size_t i;
    if (!f) return false;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return false; }
    size = ftell(f);
    if (size < 4 || size > SE_MAX_BYTES || (size & 3) != 0) {
        fclose(f);
        return false;
    }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return false; }
    raw = (unsigned char *)linearAlloc((size_t)size);
    if (!raw) { fclose(f); return false; }
    if (fread(raw, 1, (size_t)size, f) != (size_t)size) {
        linearFree(raw);
        fclose(f);
        return false;
    }
    fclose(f);
    /* 素材をそのまま取り出せないよう変換して置いてある分を戻す */
    for (i = 0; i < (size_t)size; i++)
        raw[i] ^= SE_XOR_KEY;
    DSP_FlushDataCache(raw, (size_t)size);
    g_clips[id].data = (s16 *)raw;
    g_clips[id].samples = (int)(size / 4); /* L/R 2ch x 2byte */
    return true;
}

void se_init(void)
{
    int i, loaded = 0;
    if (g_se_ready) return;
    memset(g_clips, 0, sizeof(g_clips));
    memset(g_wave, 0, sizeof(g_wave));
    memset(g_delayed, 0, sizeof(g_delayed));
    /* ndspInit は bgm_init が済ませている前提。BGM側が失敗して
     * いても SE だけ鳴らせるよう、ここでも呼んでよい
     * (初期化済みなら何もしない)。 */
    ndspInit();
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    for (i = 0; i < SE_COUNT; i++)
        if (se_load_clip(i)) loaded++;
    if (loaded == 0) return;
    for (i = 0; i < SE_CH_COUNT; i++) {
        ndspChnReset(SE_CH_FIRST + i);
        ndspChnSetInterp(SE_CH_FIRST + i, NDSP_INTERP_LINEAR);
        ndspChnSetRate(SE_CH_FIRST + i, SE_RATE);
        ndspChnSetFormat(SE_CH_FIRST + i, NDSP_FORMAT_STEREO_PCM16);
    }
    aptHook(&g_se_hook, se_apt_hook, NULL);
    g_se_ready = true;
}

void se_play(SeId id)
{
    int ch, slot;
    float mix[12];
    if (!g_se_ready || id < 0 || id >= SE_COUNT) return;
    if (!g_clips[id].data || g_clips[id].samples <= 0) return;
    slot = g_next_ch;
    g_next_ch = (g_next_ch + 1) % SE_CH_COUNT;
    ch = SE_CH_FIRST + slot;
    ndspChnWaveBufClear(ch);
    memset(mix, 0, sizeof(mix));
    mix[0] = g_se_volume[id] * g_se_master;
    mix[1] = g_se_volume[id] * g_se_master;
    ndspChnSetMix(ch, mix);
    memset(&g_wave[slot], 0, sizeof(g_wave[slot]));
    g_wave[slot].data_pcm16 = g_clips[id].data;
    g_wave[slot].nsamples = (u32)g_clips[id].samples;
    ndspChnWaveBufAdd(ch, &g_wave[slot]);
}

void se_exit(void)
{
    int i;
    if (g_se_ready) {
        aptUnhook(&g_se_hook);
        g_se_ready = false;
    }
    for (i = 0; i < SE_CH_COUNT; i++)
        ndspChnWaveBufClear(SE_CH_FIRST + i);
    for (i = 0; i < SE_COUNT; i++) {
        if (g_clips[i].data) {
            linearFree(g_clips[i].data);
            g_clips[i].data = NULL;
            g_clips[i].samples = 0;
        }
    }
    /* ndspExit は bgm_exit 側に任せる (二重終了を避ける) */
}

void se_set_master_volume(float v)
{
    if (v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;
    g_se_master = v;
}

bool se_is_ready(void)
{
    return g_se_ready;
}

void se_play_delayed(SeId id, int frames)
{
    int i;
    if (!g_se_ready) return;
    if (frames <= 0) { se_play(id); return; }
    for (i = 0; i < SE_DELAY_MAX; i++) {
        if (g_delayed[i].frames <= 0) {
            g_delayed[i].id = id;
            g_delayed[i].frames = frames;
            return;
        }
    }
    se_play(id);
}

void se_update(void)
{
    int i;
    if (!g_se_ready) return;
    for (i = 0; i < SE_DELAY_MAX; i++) {
        if (g_delayed[i].frames > 0 &&
            --g_delayed[i].frames == 0)
            se_play(g_delayed[i].id);
    }
}
