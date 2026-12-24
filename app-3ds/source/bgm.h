#pragma once
#include <stdbool.h>

/* BGM (v1.24.0): 本人提供の音源3曲を継ぎ目なしループ化した
 * romfs:/bgm_menu.pcm (メニュー画面)、romfs:/bgm_game.pcm
 * (対局中・リーチされていないとき、音量控えめ)、
 * romfs:/bgm_riichi.pcm (リーチ時) を ndsp で
 * ストリーミング再生する。どちらも PCM16 LE ステレオ 22050Hz。
 * ループ境界はクロスフェード済みで、ファイル末尾から先頭へ
 * 戻る継ぎ目が分からないようにしてある。
 * 場面が変わるとクロスフェードで切り替わり、結果画面では
 * フェードアウトする。設定でOFFにできる
 * (settings.txt の bgm_on)。 */
typedef enum {
    BGM_OFF = 0,    /* 無音 (結果・設定OFF) */
    BGM_MENU,       /* メニュー系画面 */
    BGM_GAME,       /* 対局中・リーチなし (控えめ音量) */
    BGM_RIICHI      /* リーチ時 (自分・CPUどちらでも) */
} BgmMode;

void bgm_init(void);
void bgm_update(BgmMode mode);
void bgm_exit(void);
bool bgm_is_ready(void);
