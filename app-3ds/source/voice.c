#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "minimp3.h"
#include "voice.h"
#include "voice_clips.h"

/* BGM は ndsp チャンネル0..2、SE は3..10 を使うので、ボイスは11。
 * クリップは再生時に minimp3 で一括デコードして PCM16 モノラルで
 * 流す (1クリップ1秒未満)。役一覧の順次表示に合わせてキューで
 * 順番に鳴らし、重ならないようにする。 */
#define VOICE_CH 11
#define VOICE_RATE 22050
#define VOICE_MAX_BYTES (16 * 1024 * 1024)
#define VOICE_QUEUE_MAX 40
/* デコード先の上限 (22050Hz で約4秒。最長クリップでも1秒台) */
#define VOICE_PCM_MAX (VOICE_RATE * 4)

const VoiceDef g_voice_defs[VOICE_COUNT] = {
    { "デフォルト", "N",   "いつもの声 (高さ+5)" },
    { "ふつう",     "R",   "高さを変えない素の声" },
    { "あまい",     "SR",  "さらに高い声 (高さ+8)" },
    { "おちつき",   "R",   "少し低くゆっくり" },
    { "ひくい",     "SR",  "低い声 (高さ-5)" },
    { "はやくち",   "SSR", "速い読み上げ" },
    { "ずんだもん", "UR",  "VOICEVOX:ずんだもん" },
    { "四国めたん", "SSR", "VOICEVOX:四国めたん" },
    { "春日部つむぎ", "SSR", "VOICEVOX:春日部つむぎ" },
    { "つくよみちゃん", "UR", "COEIROINK:つくよみちゃん" },
};

static unsigned char *g_pack = NULL;   /* voice.bin 全体 */
static long g_pack_size = 0;
static int g_pack_voices = 0;
static int g_pack_clips = 0;
static bool g_voice_ready = false;
static float g_voice_master = 1.0f;
static aptHookCookie g_voice_hook;

static s16 *g_pcm = NULL;              /* linearAlloc 済みデコード先 */
static ndspWaveBuf g_wave;
static bool g_playing = false;

typedef struct { int voice; int clip; } VoiceQueueItem;
static VoiceQueueItem g_queue[VOICE_QUEUE_MAX];
static int g_queue_head = 0;
static int g_queue_len = 0;

static u32 read_u32le(const unsigned char *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) |
           ((u32)p[3] << 24);
}

static void voice_apt_hook(APT_HookType hook, void *param)
{
    (void)param;
    if (!g_voice_ready) return;
    if (hook == APTHOOK_ONSUSPEND || hook == APTHOOK_ONSLEEP)
        ndspChnSetPaused(VOICE_CH, true);
    else if (hook == APTHOOK_ONRESTORE || hook == APTHOOK_ONWAKEUP)
        ndspChnSetPaused(VOICE_CH, false);
}

void voice_init(void)
{
    FILE *f;
    long size;
    if (g_voice_ready) return;
    f = fopen("romfs:/voice.bin", "rb");
    if (!f) return;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return; }
    size = ftell(f);
    if (size < 16 || size > VOICE_MAX_BYTES) { fclose(f); return; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return; }
    g_pack = (unsigned char *)malloc((size_t)size);
    if (!g_pack) { fclose(f); return; }
    if (fread(g_pack, 1, (size_t)size, f) != (size_t)size) {
        free(g_pack);
        g_pack = NULL;
        fclose(f);
        return;
    }
    fclose(f);
    g_pack_size = size;
    if (memcmp(g_pack, "MJVC", 4) != 0) goto fail;
    g_pack_voices = (int)read_u32le(g_pack + 4);
    g_pack_clips = (int)read_u32le(g_pack + 8);
    if ((int)read_u32le(g_pack + 12) != VOICE_RATE) goto fail;
    if (g_pack_voices <= 0 || g_pack_voices > VOICE_COUNT) goto fail;
    if (g_pack_clips <= 0 || g_pack_clips > VOICE_CLIP_COUNT) goto fail;
    if (16L + (long)g_pack_voices * g_pack_clips * 8 > size) goto fail;
    g_pcm = (s16 *)linearAlloc(VOICE_PCM_MAX * sizeof(s16));
    if (!g_pcm) goto fail;
    ndspInit();
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnReset(VOICE_CH);
    ndspChnSetInterp(VOICE_CH, NDSP_INTERP_LINEAR);
    ndspChnSetRate(VOICE_CH, VOICE_RATE);
    ndspChnSetFormat(VOICE_CH, NDSP_FORMAT_MONO_PCM16);
    aptHook(&g_voice_hook, voice_apt_hook, NULL);
    g_voice_ready = true;
    return;
fail:
    free(g_pack);
    g_pack = NULL;
    g_pack_size = 0;
    if (g_pcm) {
        linearFree(g_pcm);
        g_pcm = NULL;
    }
}

void voice_exit(void)
{
    if (g_voice_ready) {
        aptUnhook(&g_voice_hook);
        ndspChnWaveBufClear(VOICE_CH);
        g_voice_ready = false;
    }
    g_playing = false;
    g_queue_len = 0;
    g_queue_head = 0;
    if (g_pcm) {
        linearFree(g_pcm);
        g_pcm = NULL;
    }
    if (g_pack) {
        free(g_pack);
        g_pack = NULL;
        g_pack_size = 0;
    }
}

bool voice_is_ready(void)
{
    return g_voice_ready;
}

bool voice_is_busy(void)
{
    return g_voice_ready && (g_playing || g_queue_len > 0);
}

void voice_set_master_volume(float v)
{
    if (v < 0.0f) v = 0.0f;
    if (v > 1.0f) v = 1.0f;
    g_voice_master = v;
}

static int voice_clip_index(const char *name)
{
    int i;
    if (!name || !name[0]) return -1;
    for (i = 0; i < VOICE_CLIP_COUNT && i < g_pack_clips; i++)
        if (strcmp(g_voice_clip_names[i], name) == 0) return i;
    return -1;
}

static void voice_enqueue(int voice, int clip)
{
    int pos;
    if (!g_voice_ready || clip < 0) return;
    if (voice < 0) voice = 0;
    if (voice >= g_pack_voices) voice = g_pack_voices - 1;
    if (g_queue_len >= VOICE_QUEUE_MAX) return;
    pos = (g_queue_head + g_queue_len) % VOICE_QUEUE_MAX;
    g_queue[pos].voice = voice;
    g_queue[pos].clip = clip;
    g_queue_len++;
}

void voice_play_name(int voice, const char *name)
{
    voice_enqueue(voice, voice_clip_index(name));
}

void voice_stop(void)
{
    g_queue_len = 0;
    g_queue_head = 0;
    if (g_voice_ready && g_playing) {
        ndspChnWaveBufClear(VOICE_CH);
        g_playing = false;
    }
}

void voice_preview(int voice)
{
    voice_stop();
    voice_enqueue(voice, voice_clip_index("リーチ"));
    voice_update();
}

/* キューの先頭クリップをデコードして再生する */
static void voice_start_next(void)
{
    VoiceQueueItem item;
    const unsigned char *idx;
    u32 offset, length;
    mp3dec_t dec;
    int pos = 0, samples_total = 0;
    float mix[12];

    if (g_queue_len <= 0) return;
    item = g_queue[g_queue_head];
    g_queue_head = (g_queue_head + 1) % VOICE_QUEUE_MAX;
    g_queue_len--;

    idx = g_pack + 16 + (item.voice * g_pack_clips + item.clip) * 8;
    offset = read_u32le(idx);
    length = read_u32le(idx + 4);
    if (length == 0 || offset >= (u32)g_pack_size ||
        length > (u32)g_pack_size - offset)
        return;

    mp3dec_init(&dec);
    while (pos < (int)length && samples_total < VOICE_PCM_MAX) {
        mp3dec_frame_info_t info;
        int room = VOICE_PCM_MAX - samples_total;
        int samples;
        if (room < 1152) break;
        samples = mp3dec_decode_frame(
            &dec, g_pack + offset + pos, (int)length - pos,
            g_pcm + samples_total, &info);
        if (info.frame_bytes <= 0) break;
        pos += info.frame_bytes;
        if (samples > 0 && info.channels == 1 && info.hz == VOICE_RATE)
            samples_total += samples;
    }
    if (samples_total <= 0) return;
    DSP_FlushDataCache(g_pcm, (size_t)samples_total * sizeof(s16));

    ndspChnWaveBufClear(VOICE_CH);
    memset(mix, 0, sizeof(mix));
    mix[0] = 0.9f * g_voice_master;
    mix[1] = 0.9f * g_voice_master;
    ndspChnSetMix(VOICE_CH, mix);
    memset(&g_wave, 0, sizeof(g_wave));
    g_wave.data_pcm16 = g_pcm;
    g_wave.nsamples = (u32)samples_total;
    ndspChnWaveBufAdd(VOICE_CH, &g_wave);
    g_playing = true;
}

void voice_update(void)
{
    if (!g_voice_ready) return;
    if (g_playing) {
        if (g_wave.status == NDSP_WBUF_DONE ||
            g_wave.status == NDSP_WBUF_FREE)
            g_playing = false;
        else
            return;
    }
    if (g_queue_len > 0)
        voice_start_next();
}
