/*
 * game.c - 対局進行モジュール 実装
 */
#include <string.h>
#include "game.h"

/* 決定的LCG (sim.c と同じ系列) */
static unsigned long rng_state;
static unsigned rng_next(void)
{
    rng_state = rng_state * 1103515245UL + 12345UL;
    return (unsigned)((rng_state >> 16) & 0x7fff);
}

int mjg_wall_remaining(const MjGame *g)
{
    return MJ_WALL_TILES - g->wall_pos;
}

static int eval_counts(const MjGame *g, const int counts[MJ_RANKS], int player,
                       int win_tile, int is_tsumo, MjEvalResult *out)
{
    MjHand h;
    MjEvalContext ctx;
    memset(&h, 0, sizeof(h));
    memcpy(h.counts, counts, sizeof(h.counts));
    ctx.suit = g->suit;
    ctx.win_tile = win_tile;
    ctx.is_tsumo = is_tsumo;
    ctx.is_dealer = (player == g->dealer);
    ctx.riichi = g->riichi[player];
    return mj_evaluate(&h, &ctx, out) && out->yaku_mask != 0;
}

static void finish_ryuukyoku(MjGame *g)
{
    int p;
    g->phase = MJG_PHASE_OVER;
    g->winner = -1;
    g->win_by_tsumo = 0;
    g->win_points = 0;
    g->kyoutaku_gained = 0;
    for (p = 0; p < MJG_PLAYERS; p++)
        g->tenpai[p] = (mj_shanten(g->hands[p], 0) == 0);
}

/* 手番の人のツモを開始する。山が尽きていれば流局にする */
static void begin_turn(MjGame *g)
{
    int drawn;
    if (g->wall_pos >= MJ_WALL_TILES) {
        finish_ryuukyoku(g);
        return;
    }
    drawn = g->wall[g->wall_pos++];
    g->hands[g->turn][drawn]++;
    g->drawn_tile = drawn;
    g->phase = MJG_PHASE_DISCARD;
}

static void start_round(MjGame *g, int dealer, unsigned seed)
{
    int wall[MJ_WALL_TILES];
    int i, n = 0;

    g->dealer = dealer;
    g->turn = dealer;
    rng_state = seed ? seed : 1;
    for (i = 0; i < MJ_RANKS; i++) {
        int k;
        for (k = 0; k < MJ_MAX_COPIES; k++) wall[n++] = i;
    }
    for (i = n - 1; i > 0; i--) {
        int j = (int)(rng_next() % (unsigned)(i + 1));
        int tmp = wall[i]; wall[i] = wall[j]; wall[j] = tmp;
    }
    memcpy(g->wall, wall, sizeof(wall));
    memset(g->hands, 0, sizeof(g->hands));
    memset(g->discards, 0, sizeof(g->discards));
    g->discard_count[0] = g->discard_count[1] = 0;
    g->riichi[0] = g->riichi[1] = 0;
    g->drawn_tile = -1;
    g->last_discard = -1;
    g->last_discarder = -1;
    g->ron_candidate = -1;
    g->winner = -1;
    g->win_by_tsumo = 0;
    g->win_tile = -1;
    g->win_points = 0;
    g->kyoutaku_gained = 0;
    memset(&g->win_result, 0, sizeof(g->win_result));
    g->tenpai[0] = g->tenpai[1] = 0;
    g->wall_pos = 0;
    for (i = 0; i < 13; i++) {
        g->hands[0][g->wall[g->wall_pos++]]++;
        g->hands[1][g->wall[g->wall_pos++]]++;
    }
    begin_turn(g);
}

void mjg_setup(MjGame *g, MjSuit suit, int dealer, unsigned seed)
{
    memset(g, 0, sizeof(*g));
    g->suit = suit;
    g->scores[0] = MJG_START_SCORE;
    g->scores[1] = MJG_START_SCORE;
    g->kyoutaku = 0;
    start_round(g, dealer, seed);
}

void mjg_next_round(MjGame *g, int dealer, unsigned seed)
{
    /* 点数と供託は保持したまま新しい局を始める */
    start_round(g, dealer, seed);
}

int mjg_can_tsumo(const MjGame *g, MjEvalResult *out)
{
    MjEvalResult tmp;
    if (g->phase != MJG_PHASE_DISCARD) return 0;
    if (!eval_counts(g, g->hands[g->turn], g->turn, g->drawn_tile, 1, &tmp))
        return 0;
    if (out) *out = tmp;
    return 1;
}

int mjg_can_ron(const MjGame *g, MjEvalResult *out)
{
    MjEvalResult tmp;
    int counts[MJ_RANKS];
    if (g->phase != MJG_PHASE_RON_CHECK) return 0;
    memcpy(counts, g->hands[g->ron_candidate], sizeof(counts));
    counts[g->last_discard]++;
    if (!eval_counts(g, counts, g->ron_candidate, g->last_discard, 0, &tmp))
        return 0;
    if (out) *out = tmp;
    return 1;
}

int mjg_can_riichi(const MjGame *g)
{
    int r;
    if (g->phase != MJG_PHASE_DISCARD) return 0;
    if (g->riichi[g->turn]) return 0;
    if (g->scores[g->turn] < 1000) return 0;
    if (mjg_wall_remaining(g) < 1) return 0;
    for (r = 0; r < MJ_RANKS; r++) {
        int counts[MJ_RANKS];
        if (g->hands[g->turn][r] == 0) continue;
        memcpy(counts, g->hands[g->turn], sizeof(counts));
        counts[r]--;
        if (mj_shanten(counts, 0) == 0) return 1;
    }
    return 0;
}

/* 捨て牌の実処理。is_riichi_declaration の時はツモ切り制限を適用しない */
static int do_discard(MjGame *g, int rank, int is_riichi_declaration)
{
    int me = g->turn, opp = 1 - me;
    MjEvalResult r;

    if (g->phase != MJG_PHASE_DISCARD) return 0;
    if (rank < 0 || rank >= MJ_RANKS) return 0;
    if (g->hands[me][rank] == 0) return 0;
    if (g->riichi[me] && !is_riichi_declaration && rank != g->drawn_tile)
        return 0;   /* リーチ後はツモ切り固定 */

    g->hands[me][rank]--;
    g->discards[me][g->discard_count[me]++] = rank;
    g->last_discard = rank;
    g->last_discarder = me;
    g->drawn_tile = -1;

    /* 相手のロン確認 */
    {
        int counts[MJ_RANKS];
        memcpy(counts, g->hands[opp], sizeof(counts));
        counts[rank]++;
        if (eval_counts(g, counts, opp, rank, 0, &r)) {
            g->ron_candidate = opp;
            g->phase = MJG_PHASE_RON_CHECK;
            return 1;
        }
    }
    g->turn = opp;
    begin_turn(g);
    return 1;
}

int mjg_discard(MjGame *g, int rank)
{
    return do_discard(g, rank, 0);
}

int mjg_declare_riichi(MjGame *g, int *out_rank)
{
    int discard, sh, uk, me = g->turn;
    if (!mjg_can_riichi(g)) return 0;
    if (!mj_best_discard(g->hands[me], 0, &discard, &sh, &uk)) return 0;
    if (sh != 0) return 0;  /* 最善手でもテンパイにならない場合は宣言不可 */
    g->scores[me] -= 1000;
    g->kyoutaku++;
    g->riichi[me] = 1;
    if (out_rank) *out_rank = discard;
    return do_discard(g, discard, 1);
}

static void apply_win(MjGame *g, int winner, int is_tsumo, int win_tile,
                      const MjEvalResult *r)
{
    int loser = 1 - winner;
    int pay;
    if (is_tsumo) {
        /* 二人打ち: 支払うのは相手1人だけ (core は4人前提の値を返す) */
        pay = (winner == g->dealer) ? r->tsumo_all : r->tsumo_dealer_pay;
        g->scores[winner] += pay;
        g->scores[loser] -= pay;
    } else {
        pay = r->ron_points;
        g->scores[winner] += pay;
        g->scores[loser] -= pay;
    }
    g->win_points = pay;
    g->kyoutaku_gained = g->kyoutaku * 1000;
    g->scores[winner] += g->kyoutaku_gained;
    g->kyoutaku = 0;
    g->winner = winner;
    g->win_by_tsumo = is_tsumo;
    g->win_tile = win_tile;
    g->win_result = *r;
    g->phase = MJG_PHASE_OVER;
}

int mjg_do_tsumo(MjGame *g)
{
    MjEvalResult r;
    if (!mjg_can_tsumo(g, &r)) return 0;
    apply_win(g, g->turn, 1, g->drawn_tile, &r);
    return 1;
}

int mjg_do_ron(MjGame *g)
{
    MjEvalResult r;
    if (!mjg_can_ron(g, &r)) return 0;
    apply_win(g, g->ron_candidate, 0, g->last_discard, &r);
    return 1;
}

int mjg_decline_ron(MjGame *g)
{
    if (g->phase != MJG_PHASE_RON_CHECK) return 0;
    g->turn = g->ron_candidate;
    g->ron_candidate = -1;
    begin_turn(g);
    return 1;
}
