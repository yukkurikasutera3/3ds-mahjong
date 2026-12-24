/*
 * sim.c - CPU対CPU 簡易対局シミュレーション (CLI)
 *
 * ルール (v0):
 *   - 36枚 (1色 9種 x 4枚) の山、2人、各13枚配牌、残り10枚がツモ山
 *   - 鳴きなし。ツモ/ロンのみで判定する
 *   - リーチ宣言はしない (評価はリーチなしで行う)
 *   - 捨て牌は mj_best_discard (シャンテン最小 -> 受け入れ最大)
 *   - 山が尽きたら流局
 * 決定的な乱数 (LCG) を使うので、同じ seed では同じ結果になる。
 *
 * usage: ./sim [局数] [seed] [suit: man|pin|sou]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mahjong.h"

/* LCG (数値レシピ) */
static unsigned long rng_state;
static unsigned rng_next(void)
{
    rng_state = rng_state * 1103515245UL + 12345UL;
    return (unsigned)((rng_state >> 16) & 0x7fff);
}

static void hand_init(MjHand *h, const int counts[MJ_RANKS])
{
    int i;
    memset(h, 0, sizeof(*h));
    for (i = 0; i < MJ_RANKS; i++) h->counts[i] = counts[i];
}

static int eval_hand(const int counts[MJ_RANKS], MjSuit suit, int win_tile,
                     int is_tsumo, int is_dealer, MjEvalResult *r)
{
    MjHand h;
    MjEvalContext ctx;
    hand_init(&h, counts);
    memset(&ctx, 0, sizeof(ctx));   /* 未初期化フィールドを評価へ渡さない */
    ctx.suit = suit;
    ctx.win_tile = win_tile;
    ctx.is_tsumo = is_tsumo;
    ctx.is_dealer = is_dealer;
    ctx.riichi = 0;
    return mj_evaluate(&h, &ctx, r) && r->yaku_mask != 0;
}

/* 1局プレイ。戻り値: 0/1 = 勝者, -1 = 流局。*how_out に 1=ツモ, 0=ロン */
static int play_one(MjSuit suit, int dealer, long *turns_out, int *how_out)
{
    int wall[MJ_WALL_TILES];
    int i, n = 0, wall_pos;
    int hands[2][MJ_RANKS];
    int turn = dealer;
    long turns = 0;

    for (i = 0; i < MJ_SUIT_RANKS; i++) {
        int k;
        for (k = 0; k < MJ_MAX_COPIES; k++) wall[n++] = i;
    }
    for (i = n - 1; i > 0; i--) {           /* Fisher-Yates */
        int j = (int)(rng_next() % (unsigned)(i + 1));
        int tmp = wall[i]; wall[i] = wall[j]; wall[j] = tmp;
    }
    memset(hands, 0, sizeof(hands));
    wall_pos = 0;
    for (i = 0; i < 13; i++) {
        hands[0][wall[wall_pos++]]++;
        hands[1][wall[wall_pos++]]++;
    }

    for (;;) {
        int me = turn, opp = 1 - turn;
        int drawn, discard, sh, uk;
        MjEvalResult r;
        if (wall_pos >= n) break;  /* 流局 (山36枚) */
        drawn = wall[wall_pos++];
        hands[me][drawn]++;
        turns++;
        if (eval_hand(hands[me], suit, drawn, 1, me == dealer, &r)) {
            *turns_out = turns;
            *how_out = 1;
            return me;                          /* ツモ */
        }
        if (!mj_best_discard(hands[me], 0, &discard, &sh, &uk)) break;
        hands[me][discard]--;
        /* 相手のロン判定 */
        hands[opp][discard]++;
        if (eval_hand(hands[opp], suit, discard, 0, opp == dealer, &r)) {
            *turns_out = turns;
            *how_out = 0;
            return opp;                         /* ロン */
        }
        hands[opp][discard]--;
        turn = opp;
    }
    *turns_out = turns;
    return -1;
}

int main(int argc, char **argv)
{
    int games = 200, i;
    unsigned long seed = 20261221UL;
    MjSuit suit = MJ_SUIT_SOU;
    int wins[2] = {0, 0}, draws = 0, tsumo_wins = 0, ron_wins = 0;
    long total_turns = 0;

    if (argc > 1) games = atoi(argv[1]);
    if (argc > 2) seed = strtoul(argv[2], NULL, 10);
    if (argc > 3) {
        if (strcmp(argv[3], "man") == 0) suit = MJ_SUIT_MAN;
        else if (strcmp(argv[3], "pin") == 0) suit = MJ_SUIT_PIN;
        else if (strcmp(argv[3], "sou") == 0) suit = MJ_SUIT_SOU;
    }
    rng_state = seed ? seed : 1;

    for (i = 0; i < games; i++) {
        long turns = 0;
        int how = -1;
        int dealer = i % 2;
        int winner = play_one(suit, dealer, &turns, &how);
        total_turns += turns;
        if (winner < 0) draws++;
        else {
            wins[winner]++;
            if (how == 1) tsumo_wins++;
            else ron_wins++;
        }
    }

    printf("suit=%s games=%d seed=%lu\n", mj_suit_name(suit), games, seed);
    printf("win: player0=%d player1=%d total=%d (%.1f%%) tsumo=%d ron=%d\n",
           wins[0], wins[1], wins[0] + wins[1],
           games ? 100.0 * (wins[0] + wins[1]) / games : 0.0,
           tsumo_wins, ron_wins);
    printf("ryuukyoku: %d (%.1f%%)\n", draws, games ? 100.0 * draws / games : 0.0);
    printf("avg draws per game: %.1f\n", games ? (double)total_turns / games : 0.0);
    /* 全局が必ず終わる (和了か流局) ことがシミュレーションの合格条件 */
    return (wins[0] + wins[1] + draws == games) ? 0 : 1;
}
