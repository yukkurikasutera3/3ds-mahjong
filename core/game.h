/*
 * game.h - 3DS麻雀 対局進行モジュール (C99, 3DS非依存 / portable)
 *
 * 二人打ち・清一色のみ (36枚) の1局の状態遷移を司る。
 * 描画・入力は持たず、3DS側 (app-3ds) とホスト側テストの両方から使う。
 *
 * v1 の範囲:
 *   - 配牌13枚x2、ツモ→捨て牌の交互進行、山が尽きたら流局
 *   - ツモ / ロン (相手の捨て牌) の判定と点数移動 (二人打ちの支払い)
 *   - リーチ宣言 (宣言時の捨て牌は最善手を自動選択。リーチ後はツモ切り固定)
 *   - 供託 (リーチ棒) は和了者が回収。流局時は次局へ持ち越し
 *   - 副露 (ポン/チー/カン) は対象外。フリテンも見ない (v1 の割り切り)
 *
 * 点数について: core/mahjong.c の MjEvalResult はツモ支払いが4人前提
 * (親ツモ total = all x 3 等) なので、本モジュールでは二人打ち用に
 * 「相手1人分だけ」の支払いへ直して適用する。ロンは ron_points をそのまま使う。
 */
#ifndef MJ_GAME_H
#define MJ_GAME_H

#include "mahjong.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MJG_PLAYERS 2
#define MJG_START_SCORE 25000
#define MJG_MAX_DISCARDS MJ_WALL_TILES

typedef enum {
    MJG_PHASE_DISCARD = 0,  /* turn の人が14枚を持ち、捨て牌待ち (ツモ/リーチ可) */
    MJG_PHASE_RON_CHECK,    /* 捨て牌が出て、ron_candidate がロンできる状態 */
    MJG_PHASE_OVER          /* 和了または流局で終了 */
} MjgPhase;

typedef struct {
    MjSuit suit;
    int dealer;                 /* 親 (0/1) */
    int turn;                   /* 手番 (0/1)。OVER 時は意味なし */
    int wall[MJ_WALL_TILES];
    int wall_pos;               /* 次にツモる位置 */
    int hands[MJG_PLAYERS][MJ_RANKS];
    int discards[MJG_PLAYERS][MJG_MAX_DISCARDS];
    int discard_count[MJG_PLAYERS];
    int drawn_tile;             /* 手番の人が今ツモった牌 (0..8)。無い時は -1 */
    int last_discard;           /* 直近の捨て牌 (0..8)。無い時は -1 */
    int last_discarder;         /* 直近の捨て牌を切った人 */
    int scores[MJG_PLAYERS];
    int riichi[MJG_PLAYERS];
    int kyoutaku;               /* 場に出ているリーチ棒の本数 (1本=1000点) */
    MjgPhase phase;
    int ron_candidate;          /* RON_CHECK 中にロンできる人 */
    /* 終了情報 (phase == OVER) */
    int winner;                 /* 和了者 (0/1)。流局は -1 */
    int win_by_tsumo;           /* 1=ツモ, 0=ロン */
    int win_tile;               /* 和了牌 */
    MjEvalResult win_result;    /* 和了評価 (winner >= 0 の時) */
    int win_points;             /* 和了者が点棒で得た点数 (供託分は含まない) */
    int kyoutaku_gained;        /* 和了者が回収した供託 (点数) */
    int tenpai[MJG_PLAYERS];    /* 流局時のテンパイか (shanten==0 なら 1) */
} MjGame;

/* 山の残り枚数 */
int mjg_wall_remaining(const MjGame *g);

/*
 * 対局開始 (点数は MJG_START_SCORE から)。
 * seed は乱数シード (決定的LCG)。dealer は 0/1。
 */
void mjg_setup(MjGame *g, MjSuit suit, int dealer, unsigned seed);

/*
 * 次局開始 (点数と供託を持ち越す)。dealer と seed を新しく指定する。
 */
void mjg_next_round(MjGame *g, int dealer, unsigned seed);

/* 現在の手番の人がツモ和了できるか。できる場合は out に評価を書く */
int mjg_can_tsumo(const MjGame *g, MjEvalResult *out);

/* RON_CHECK 中、ron_candidate がロンできるか。できる場合は out に評価を書く */
int mjg_can_ron(const MjGame *g, MjEvalResult *out);

/*
 * 現在の手番の人がリーチ宣言できるか。
 * 条件: 未リーチ、1000点以上、切るとテンパイになる牌がある、山が1枚以上残る。
 */
int mjg_can_riichi(const MjGame *g);

/*
 * リーチ宣言する。捨て牌は mj_best_discard の最善手 (テンパイになる牌) を
 * 自動で切る。1000点を供託に出す。成功で 1、宣言中の捨て牌を out_rank に返す。
 * 宣言後は通常の捨て牌と同じく、相手のロン確認へ進む。
 */
int mjg_declare_riichi(MjGame *g, int *out_rank);

/*
 * 牌を切る。成功で 1。
 * リーチ後はツモ切り (drawn_tile と同じ牌) しか切れない。
 * 切った後、相手がロンできれば RON_CHECK、できなければ相手の手番になる。
 */
int mjg_discard(MjGame *g, int rank);

/* ツモ和了を確定し、点数を移動する。成功で 1 */
int mjg_do_tsumo(MjGame *g);

/* ロンを確定し、点数を移動する (RON_CHECK 中のみ)。成功で 1 */
int mjg_do_ron(MjGame *g);

/* ロンを見逃し、次の手番へ進める (RON_CHECK 中のみ)。成功で 1 */
int mjg_decline_ron(MjGame *g);

#ifdef __cplusplus
}
#endif

#endif /* MJ_GAME_H */
