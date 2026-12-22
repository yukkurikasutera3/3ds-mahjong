/*
 * game.h - 3DS麻雀 対局進行モジュール (C99, 3DS非依存 / portable)
 *
 * 二人打ち・清一色のみ (36枚) の1局の状態遷移を司る。
 * v1.12: 鳴き (ポン/チー/カン)、ドラ (王牌4枚・カンドラ)、
 * フリテン (捨て牌/同巡/リーチ後)、役なしロン不可、リーチ後自動ツモ切り
 * (自動化自体は UI 側。core はツモ切り制限を維持)。
 *
 * 王牌: 山の末尾4枚。ドラ表示は王牌先頭から、カンごとに次の表示をめくる
 * (カンドラ)。嶺上牌は王牌末尾から取り、3回目以降のカンは生牌末尾から
 * 嶺上を取る (カンドラは増えない)。生牌は 36-26-4=6枚。
 * 裏ドラ・赤牌なし。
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
#define MJG_DEAD_WALL 4
#define MJG_MAX_DORA_INDICATORS 3

typedef enum {
    MJG_PHASE_DISCARD = 0,  /* turn の人が捨て牌待ち (ツモ/リーチ/暗槓可) */
    MJG_PHASE_RON_CHECK,    /* 捨て牌が出て、call_candidate がロン/鳴き判断中 */
    MJG_PHASE_OVER          /* 和了または流局で終了 */
} MjgPhase;

/* 鳴き判断の選択肢ビット */
enum {
    MJG_CALL_RON  = 1 << 0,
    MJG_CALL_PON  = 1 << 1,
    MJG_CALL_CHI  = 1 << 2,
    MJG_CALL_KAN  = 1 << 3    /* 大明槓 */
};

/* CPU の鳴き判断結果 */
typedef enum {
    MJG_ACT_PASS = 0,
    MJG_ACT_RON,
    MJG_ACT_PON,
    MJG_ACT_CHI,
    MJG_ACT_KAN
} MjgCallAction;

typedef struct {
    MjSuit suit;
    int dealer;
    int turn;
    int wall[MJ_WALL_TILES];
    int wall_pos;               /* 次にツモる位置 (生牌) */
    int live_end;               /* 生牌の終端 (王牌の先頭)。通常 32 */
    int dead_pos;               /* 嶺上を取る位置 (末尾から戻る) */
    int dora_indicators[MJG_MAX_DORA_INDICATORS];
    int dora_indicator_count;   /* めくれているドラ表示牌の数 */
    int hands[MJG_PLAYERS][MJ_RANKS];
    MjMeld melds[MJG_PLAYERS][4];
    int meld_count[MJG_PLAYERS];
    int discards[MJG_PLAYERS][MJG_MAX_DISCARDS];
    int discard_count[MJG_PLAYERS];
    int drawn_tile;             /* 手番の人が今ツモった牌。無い時は -1 (鳴き直後) */
    int drawn_rinshan;          /* drawn_tile が嶺上牌なら 1 */
    int last_discard;
    int last_discarder;
    int scores[MJG_PLAYERS];
    int riichi[MJG_PLAYERS];
    int double_riichi[MJG_PLAYERS]; /* 第一打・鳴きなしで宣言したら 1 */
    int any_call_made;              /* 鳴き (カン含む) が一度でもあれば 1 */
    int kyoutaku;
    MjgPhase phase;
    int ron_candidate;          /* 互換名。鳴き判断中の人 (= call_candidate) */
    int call_candidate;
    int call_options;           /* MJG_CALL_* の OR */
    int chi_starts[3];          /* チー可能な順子の先頭 (0-based) */
    int chi_count;
    int call_enabled[MJG_PLAYERS];  /* 0 ならポン/チー/カン不可 (鳴きなし) */
    int furiten_same_turn[MJG_PLAYERS];
    int furiten_riichi[MJG_PLAYERS];
    int forbidden_discard;      /* 鳴き直後の食い替え禁止牌。無ければ -1 */
    int pending_chankan;        /* 加槓へのロン判断中なら 1 */
    int winner;
    int win_by_tsumo;
    int win_tile;
    MjEvalResult win_result;
    int win_points;
    int kyoutaku_gained;
    int tenpai[MJG_PLAYERS];
} MjGame;

/* 生牌の残り枚数 (王牌は含まない) */
int mjg_wall_remaining(const MjGame *g);

/* ドラ表示牌 rank からドラ rank */
int mjg_dora_rank(int indicator_rank);

/* player の手牌+副露に含まれるドラ枚数 */
int mjg_dora_count(const MjGame *g, int player);

/* 門前か (副露なし、または暗槓のみ) */
int mjg_is_menzen(const MjGame *g, int player);

/* フリテンか (捨て牌フリテン/同巡/リーチ後) */
int mjg_is_furiten(const MjGame *g, int player);

void mjg_setup(MjGame *g, MjSuit suit, int dealer, unsigned seed);
void mjg_next_round(MjGame *g, int dealer, unsigned seed);

int mjg_can_tsumo(const MjGame *g, MjEvalResult *out);
int mjg_can_ron(const MjGame *g, MjEvalResult *out);
int mjg_can_riichi(const MjGame *g);
int mjg_declare_riichi(MjGame *g, int *out_rank);
/* リーチ宣言で切れる牌を out[rank]=1 で返す。戻り値は種類数 */
int mjg_riichi_discards(const MjGame *g, int out[MJ_RANKS]);
/* 指定牌を切ってリーチ宣言 (切れない牌なら 0) */
int mjg_declare_riichi_with(MjGame *g, int rank);
int mjg_discard(MjGame *g, int rank);
int mjg_do_tsumo(MjGame *g);
int mjg_do_ron(MjGame *g);

/* 鳴き判断 (RON_CHECK 中) */
int mjg_do_pon(MjGame *g);
int mjg_do_chi(MjGame *g, int start_rank);
int mjg_do_kan_open(MjGame *g);          /* 大明槓 */
int mjg_decline_call(MjGame *g);         /* 見送り (ロン見逃し含む) */
int mjg_decline_ron(MjGame *g);          /* 互換名 */

/* 自分の捨て牌フェーズでのカン。可能な rank を out_ranks に書き個数を返す */
int mjg_kan_options(const MjGame *g, int out_ranks[MJ_RANKS]);
int mjg_do_kan_closed(MjGame *g, int rank);  /* 暗槓 */
int mjg_do_kan_added(MjGame *g, int rank);   /* 加槓 (槍槓ロン判断あり) */

/* CPU の鳴き判断。CHI の時は *out_chi_start に順子の先頭を返す */
MjgCallAction mjg_cpu_call_decision(const MjGame *g, int *out_chi_start);

/* CPU が暗槓/加槓すべき rank。無ければ -1 */
int mjg_cpu_kan_decision(const MjGame *g);

#ifdef __cplusplus
}
#endif

#endif /* MJ_GAME_H */
