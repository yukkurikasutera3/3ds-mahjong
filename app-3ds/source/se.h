#pragma once
#include <stdbool.h>

/* 効果音 (OpenTracks / 旧DOVA-SYNDROME の生録音素材)。
 * 素材MP3そのものはライセンス上再配布できないため公開リポジトリには
 * 入れない。RomFS には変換済み (PCM16ステレオ22050Hzを簡易XORした
 * se_*.bin) だけを置き、.gitignore で git 管理外にする。ファイルが
 * 無いビルドでは無音で動く (se_init が失敗しても対局は止まらない)。
 * 抽出して別用途に使うことは禁止 (README/SPEC に明記)。
 * 効果音: 稿屋 隆 (打牌/点棒/洗牌/呑太鼓)・MATSU (拍子木) / OpenTracks
 * 判定音 (ピンポン/ブブー): OtoLogic (CC BY 4.0、クレジット明記) */
typedef enum {
    SE_DAHAI = 0,   /* 牌同士が当たる音: ツモ・捨て牌・鳴き */
    SE_DAHAI_STRONG,/* 強い打牌: ロン・カン等のここぞ */
    SE_OPEN,        /* 手牌オープン: 和了・流局 */
    SE_RIICHI,      /* 点棒一本: リーチ宣言 */
    SE_PAY,         /* 点棒複数: 点数移動 */
    SE_WASH,        /* 洗牌: 局開始 */
    SE_TAIKO,       /* 呑太鼓: 和了の締め */
    SE_HYOSHIGI,    /* 拍子木: 決定 */
    SE_QUIZ_CORRECT,/* ピンポン: 練習の正解 (OtoLogic) */
    SE_QUIZ_CLOSE,  /* ピンポン1回: 練習の惜しい (OtoLogic) */
    SE_QUIZ_WRONG,  /* ブブー: 練習の不正解 (OtoLogic) */
    SE_COUNT
} SeId;

void se_init(void);
void se_play(SeId id);
void se_play_delayed(SeId id, int frames);
void se_update(void);
/* 全体音量倍率 0..1 (音ごとの音量に掛ける。設定の音量調整用) */
void se_set_master_volume(float v);
void se_exit(void);
bool se_is_ready(void);
