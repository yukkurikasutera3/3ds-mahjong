/*
 * test_game.c - 対局進行モジュール (core/game.c) のホスト側テスト
 *
 * 両者を自動プレイ (ツモ/ロンは常時選択、リーチ可能なら常時宣言、
 * 捨て牌は mj_best_discard) させて多数のシードで対局し、
 *   - 全局が必ず終了する (無限ループしない)
 *   - 点数の保存 (2人の合計 + 供託 = 50000)
 *   - 牌の保存 (手牌+捨て牌+山 = 36)
 *   - ツモ/ロン/リーチ/流局がそれぞれ実際に発生する
 * ことを検証する。
 */
#include <stdio.h>
#include <string.h>
#include "game.h"

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

static int tile_conservation(const MjGame *g)
{
    int total = mjg_wall_remaining(g);
    int p, r;
    for (p = 0; p < MJG_PLAYERS; p++) {
        for (r = 0; r < MJ_RANKS; r++) total += g->hands[p][r];
        total += g->discard_count[p];
    }
    return total == MJ_WALL_TILES;
}

static int score_conservation(const MjGame *g)
{
    return g->scores[0] + g->scores[1] + g->kyoutaku * 1000
           == MJG_START_SCORE * 2;
}

/* 自動プレイで1局進める。正常に進めば 1 */
static int autoplay(MjGame *g, int *riichi_seen)
{
    int guard = 0;
    while (g->phase != MJG_PHASE_OVER) {
        if (++guard > 1000) return 0;
        if (!tile_conservation(g)) return 0;
        if (!score_conservation(g)) return 0;
        if (g->phase == MJG_PHASE_DISCARD) {
            int me = g->turn;
            MjEvalResult r;
            if (mjg_can_tsumo(g, &r)) {
                if (!mjg_do_tsumo(g)) return 0;
            } else if (mjg_can_riichi(g)) {
                int d = -1;
                if (!mjg_declare_riichi(g, &d)) return 0;
                *riichi_seen = 1;
                (void)me;
            } else if (g->riichi[me]) {
                if (!mjg_discard(g, g->drawn_tile)) return 0;
            } else {
                int d, sh, uk;
                if (!mj_best_discard(g->hands[me], 0, &d, &sh, &uk)) return 0;
                if (!mjg_discard(g, d)) return 0;
            }
        } else if (g->phase == MJG_PHASE_RON_CHECK) {
            if (!mjg_do_ron(g)) return 0;
        }
    }
    return tile_conservation(g) && score_conservation(g);
}

int main(void)
{
    int games = 0, wins = 0, ryuukyoku = 0, tsumo = 0, ron = 0;
    int riichi_games = 0;
    unsigned seed;
    int suit_i;

    for (suit_i = 0; suit_i < 3; suit_i++) {
        for (seed = 1; seed <= 300; seed++) {
            MjGame g;
            int riichi_seen = 0;
            mjg_setup(&g, (MjSuit)suit_i, (int)(seed % 2), seed * 7919u + (unsigned)suit_i);
            CHECK(g.phase == MJG_PHASE_DISCARD);
            CHECK(mjg_wall_remaining(&g) == MJ_WALL_TILES - 26 - 1);
            if (!autoplay(&g, &riichi_seen)) {
                checks++;
                failures++;
                printf("FAIL autoplay suit=%d seed=%u phase=%d\n",
                       suit_i, seed, (int)g.phase);
                continue;
            }
            games++;
            if (riichi_seen) riichi_games++;
            if (g.winner < 0) {
                ryuukyoku++;
            } else {
                wins++;
                if (g.win_by_tsumo) tsumo++; else ron++;
                CHECK(g.win_points > 0);
                CHECK(g.win_result.yaku_mask != 0);
            }
        }
    }

    printf("games=%d wins=%d (tsumo=%d ron=%d) ryuukyoku=%d riichi_games=%d\n",
           games, wins, tsumo, ron, ryuukyoku, riichi_games);
    CHECK(games == 900);
    CHECK(tsumo > 0);
    CHECK(ron > 0);
    CHECK(riichi_games > 0);

    /* 再戦 (点数持ち越し) の確認 */
    {
        MjGame g;
        int riichi_seen = 0;
        int s0, s1;
        mjg_setup(&g, MJ_SUIT_SOU, 0, 424242u);
        CHECK(autoplay(&g, &riichi_seen));
        s0 = g.scores[0];
        s1 = g.scores[1];
        mjg_next_round(&g, 1, 999u);
        CHECK(g.scores[0] == s0 && g.scores[1] == s1);
        CHECK(g.phase == MJG_PHASE_DISCARD);
        riichi_seen = 0;
        CHECK(autoplay(&g, &riichi_seen));
    }

    /* リーチ後のツモ切り制限の確認: リーチ中の手番で、ツモ牌以外の
       牌を切ろうとすると失敗し、手牌が変わらないことを実局面で確かめる */
    {
        int found = 0;
        for (seed = 1; seed <= 300 && !found; seed++) {
            MjGame g;
            int guard = 0;
            mjg_setup(&g, MJ_SUIT_PIN, 1, seed * 31u + 7u);
            while (g.phase != MJG_PHASE_OVER && ++guard <= 1000) {
                if (g.phase == MJG_PHASE_DISCARD) {
                    int me = g.turn;
                    MjEvalResult r;
                    if (mjg_can_tsumo(&g, &r)) { mjg_do_tsumo(&g); break; }
                    if (g.riichi[me]) {
                        int r2;
                        for (r2 = 0; r2 < MJ_RANKS; r2++) {
                            if (r2 != g.drawn_tile && g.hands[me][r2] > 0) {
                                int before = mj_tile_total(g.hands[me]);
                                CHECK(mjg_discard(&g, r2) == 0);
                                CHECK(mj_tile_total(g.hands[me]) == before);
                                found = 1;
                                break;
                            }
                        }
                        if (!mjg_discard(&g, g.drawn_tile)) break;
                    } else if (mjg_can_riichi(&g)) {
                        int d;
                        CHECK(mjg_declare_riichi(&g, &d));
                    } else {
                        int dd, sh, uk;
                        if (!mj_best_discard(g.hands[me], 0, &dd, &sh, &uk)) break;
                        if (!mjg_discard(&g, dd)) break;
                    }
                } else if (g.phase == MJG_PHASE_RON_CHECK) {
                    mjg_decline_ron(&g);
                }
            }
        }
        CHECK(found);   /* ツモ切り制限を実際に試せる局面に到達すること */
    }

    printf("test_game: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
