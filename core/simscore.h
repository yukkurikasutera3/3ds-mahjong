/*
 * simscore.h - 点数シミュレーション専用モジュール (C99, 3DS非依存)
 *
 * 既存 core (1色36枚対局, mahjong.h) とは分離し、通常麻雀の全34種
 * (萬筒索1-9 + 字牌 東南西北白發中) で役・翻・符・点数を計算する。
 * 通常計算と青天井計算 (満貫打ち切りなし、役満は13翻x倍数として
 * 一般役・ドラと複合加算) を並べて返す。
 *
 * 牌の番号: 0-8 萬子1-9 / 9-17 筒子1-9 / 18-26 索子1-9 /
 *           27 東 28 南 29 西 30 北 31 白 32 發 33 中
 * 赤5は通常の5として数え、赤ドラ枚数は aka_count で別に渡す。
 */
#ifndef SIMSCORE_H
#define SIMSCORE_H

#include "mahjong.h"   /* MjPoints, mj_format_points, MJ_AOTENJOU_CAP */

#ifdef __cplusplus
extern "C" {
#endif

#define SIM_TILE_TYPES 34
#define SIM_MAX_MELDS 4
#define SIM_MAX_DORA_IND 5
#define SIM_MAX_YAKU 28

/* 副露の種類。暗槓だけ門前を保つ。 */
typedef enum {
    SIM_MELD_CHI = 0,        /* 順子 (tile は最小牌) */
    SIM_MELD_PON = 1,        /* 明刻 */
    SIM_MELD_KAN_OPEN = 2,   /* 明槓 (大明槓・加槓) */
    SIM_MELD_KAN_CLOSED = 3  /* 暗槓 */
} SimMeldKind;

typedef struct {
    SimMeldKind kind;
    int tile;   /* 順子なら先頭、刻子/槓子ならその牌 (0..33) */
} SimMeld;

typedef struct {
    int concealed[SIM_TILE_TYPES]; /* 手牌 (和了牌を含まない) の枚数 */
    SimMeld melds[SIM_MAX_MELDS];
    int meld_count;
    int win_tile;        /* 和了牌 0..33。-1 なら未指定 */
    int aka_count;       /* 手牌・副露・和了牌に含まれる赤ドラ枚数 */
    int dora_ind[SIM_MAX_DORA_IND];  /* ドラ表示牌 */
    int dora_ind_count;
    int ura_ind[SIM_MAX_DORA_IND];   /* 裏ドラ表示牌 (リーチ時のみ有効) */
    int ura_ind_count;

    int is_dealer;       /* 1=親 0=子 */
    int is_tsumo;        /* 1=ツモ 0=ロン */
    int round_wind;      /* 場風 0=東 1=南 2=西 3=北 */
    int seat_wind;       /* 自風 0=東 1=南 2=西 3=北 */
    int riichi;          /* 0=なし 1=リーチ 2=ダブルリーチ */
    int ippatsu;         /* 一発 (リーチ前提) */
    int haitei;          /* 海底摸月 (ツモ前提) */
    int houtei;          /* 河底撈魚 (ロン前提) */
    int rinshan;         /* 嶺上開花 (ツモ前提) */
    int chankan;         /* 槍槓 (ロン前提) */
    int tenhou;          /* 天和 (親・ツモ・門前前提) */
    int chiihou;         /* 地和 (子・ツモ・門前前提) */
    int honba;           /* 本場数 */
    int kyotaku;         /* 供託 (リーチ棒) の本数 */
} SimInput;

/* 役1件。han は通常計算での翻 (役満は 13x倍数)。
 * aotenjou_han は青天井で加算する翻 (役満も一般役もそのまま)。 */
typedef struct {
    const char *name;
    int han;
} SimYaku;

typedef enum {
    SIM_OK = 0,        /* 和了 (役あり) */
    SIM_NOT_WIN,       /* 和了形ではない (枚数不足含む) */
    SIM_NO_YAKU,       /* 和了形だが役なし */
    SIM_INVALID        /* 入力不正 (同種5枚以上など) */
} SimStatus;

/* 点数の内訳 (本場・供託込み)。ツモは支払い内訳を持つ。 */
typedef struct {
    MjPoints total;          /* 得点総額 (供託・本場込み) */
    MjPoints ron;            /* ロン時の支払い (本場込み、供託は別) */
    MjPoints tsumo_all;      /* 親ツモ: 各自の支払い (本場込み) */
    MjPoints tsumo_dealer;   /* 子ツモ: 親の支払い (本場込み) */
    MjPoints tsumo_child;    /* 子ツモ: 子の支払い (本場込み) */
} SimPoints;

typedef struct {
    SimStatus status;
    int is_menzen;
    int fu;                  /* 符 (七対子25、国士無双は青天井用に40) */
    int han;                 /* 通常計算の翻 (役満は13x倍数、ドラ込み。
                                役満時はドラを加えない) */
    int yakuman_count;       /* 役満の倍数 (数え役満は1)。0なら通常役 */
    int kazoe;               /* 数え役満なら1 */
    const char *limit_name;  /* 満貫/跳満/倍満/三倍満/役満など。なければ "" */
    int dora_count;
    int ura_count;           /* リーチ時のみ数える */
    int aka_count;
    SimYaku yaku[SIM_MAX_YAKU]; /* 役一覧 (ドラ類は含まない) */
    int yaku_count;
    SimPoints normal;        /* 通常計算 */
    int aotenjou_han;        /* 青天井の合計翻 (役満13x倍数+一般役+ドラ) */
    SimPoints aotenjou;      /* 青天井計算 */
} SimResult;

/*
 * 評価する。手牌+副露(3枚換算)+和了牌 = 14枚でなければ SIM_NOT_WIN。
 * 解釈が複数ある場合は通常点数が最も高い解釈 (高点法) を選び、
 * 同点なら青天井の翻・符が高い方を選ぶ。
 */
SimStatus sim_evaluate(const SimInput *in, SimResult *out);

/* ドラ表示牌 -> ドラ牌 */
int sim_dora_from_indicator(int ind);

/* 牌名 (表示用): "1萬".."9索" / "東".."中" */
const char *sim_tile_name(int tile);

#ifdef __cplusplus
}
#endif

#endif /* SIMSCORE_H */
