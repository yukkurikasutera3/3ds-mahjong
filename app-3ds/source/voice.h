#pragma once
#include <stdbool.h>

/* 役読み上げボイス (Open JTalk + HTS Voice "Mei", CC BY 3.0)。
 * 全役名クリップを MP3 32kbps モノラル 22050Hz で1ファイル
 * (romfs:/voice.bin) にパックしてある。生成は voice/make_voices.py。
 * ボイスはガチャ景品として出す前提で、名前・レアリティ・所持
 * ビットマスク (設定 voice_owned) の土台を持つ。所持はデフォルト
 * のみで、他はガチャで出るまで選択できない。
 * VOICEVOXボイス (ずんだもん/四国めたん/春日部つむぎ) は各規約に
 * 従いクレジット「VOICEVOX:キャラクター名」を明記する。
 * つくよみちゃん (COEIROINK、れいせいのみ) は
 * クレジット「COEIROINK:つくよみちゃん」必須 (商用可)。
 * クレジット: HTS Voice "Mei" (c) Nagoya Institute of Technology /
 * MMDAgent Project Team, CC BY 3.0 / Open JTalk (修正BSD)。 */
#define VOICE_COUNT 10

typedef struct {
    const char *name;    /* 表示名 */
    const char *rarity;  /* ガチャ用レアリティ表記 */
    const char *desc;    /* 設定画面の説明 */
} VoiceDef;

extern const VoiceDef g_voice_defs[VOICE_COUNT];

void voice_init(void);
void voice_exit(void);
bool voice_is_ready(void);
/* 再生中またはキューに残りがあるか (役表示の順序制御用) */
bool voice_is_busy(void);
/* 全体音量倍率 0..1 (効果音音量に連動) */
void voice_set_master_volume(float v);
/* 役名で読み上げをキューに入れる。対応クリップが無ければ無音。
 * 連続で呼ぶと順番に再生する (役一覧の順次表示用)。 */
void voice_play_name(int voice, const char *name);
/* 試聴 (そのボイスで「リーチ」)。キューを空にして即再生する。 */
void voice_preview(int voice);
/* キューを空にして再生を止める (演出スキップ時) */
void voice_stop(void);
/* 毎フレーム呼ぶ (キューの送り) */
void voice_update(void);
