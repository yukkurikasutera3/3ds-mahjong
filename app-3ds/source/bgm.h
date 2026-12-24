#pragma once
#include <stdbool.h>

/* BGM (v1.24.0、圧縮はv1.24.1): 本人提供の音源3曲を継ぎ目なし
 * ループ化した romfs:/bgm_menu.mp3 (メニュー画面)、
 * romfs:/bgm_game.mp3 (対局中・リーチされていないとき、音量
 * 控えめ)、romfs:/bgm_riichi.mp3 (リーチ時) を minimp3 で
 * デコードしながら ndsp でストリーミング再生する。
 * MP3 CBR 160kbps、ステレオ32000Hz。ループ境界はクロスフェード
 * 済みで、MP3化も周期抽出 (bgm/make_bgm_mp3.py) によりファイル
 * 末尾から先頭へ戻る継ぎ目が分からないようにしてある。
 * 場面が変わるとクロスフェードで切り替わり、結果画面では
 * フェードアウトする。無音の曲はデコードを止める。
 * 設定で音量調整できる (settings.txt の bgm_volume、0でOFF)。 */
typedef enum {
    BGM_OFF = 0,    /* 無音 (結果・設定OFF) */
    BGM_MENU,       /* メニュー系画面 */
    BGM_GAME,       /* 対局中・リーチなし (控えめ音量) */
    BGM_RIICHI      /* リーチ時 (自分・CPUどちらでも) */
} BgmMode;

void bgm_init(void);
void bgm_update(BgmMode mode);
/* 全体音量倍率 0..1 (曲ごとの音量比に掛ける。設定の音量調整用) */
void bgm_set_master_volume(float v);
void bgm_exit(void);
bool bgm_is_ready(void);
