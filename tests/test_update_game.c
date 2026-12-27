/* test_update_game.c - 自己更新中「同じ牌さがし」の回帰テスト */
#include <stdio.h>
#include "update_game.h"

static int checks, failures;
#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { \
        failures++; \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

/* 盤面の整合性: 各種類ちょうど2枚、cols*rows == 2*pairs */
static void check_board(const UpdGame *g)
{
    int counts[UPD_GAME_KINDS] = { 0 };
    int i, kinds = 0;
    CHECK(g->cols * g->rows == g->pairs * 2);
    for (i = 0; i < g->pairs * 2; i++) {
        CHECK(g->tiles[i] >= 0 && g->tiles[i] < UPD_GAME_KINDS);
        counts[g->tiles[i]]++;
    }
    for (i = 0; i < UPD_GAME_KINDS; i++) {
        CHECK(counts[i] == 0 || counts[i] == 2);
        if (counts[i] == 2) kinds++;
    }
    CHECK(kinds == g->pairs);
}

/* 全部の組を正しくめくってクリアする */
static void clear_board(UpdGame *g)
{
    int i, j, n = g->pairs * 2;
    for (i = 0; i < n; i++) {
        if (g->state[i] == 2) continue;
        for (j = i + 1; j < n; j++)
            if (g->tiles[j] == g->tiles[i]) break;
        CHECK(j < n);
        CHECK(upd_game_pick(g, i) == 1);
        {
            int expect = (g->matched + 1 >= g->pairs) ? 4 : 2;
            CHECK(upd_game_pick(g, j) == expect);
        }
    }
    CHECK(g->cleared == 1);
    CHECK(g->matched == g->pairs);
}

int main(void)
{
    UpdGame g;
    int i, a, b;

    upd_game_init(&g, 12345u);
    /* 最初は4組 (4x2) */
    CHECK(g.level == 0 && g.pairs == 4 && g.cols == 4 && g.rows == 2);
    check_board(&g);

    /* 1枚目・同じ牌の再タップ・範囲外 */
    CHECK(upd_game_pick(&g, 0) == 1);
    CHECK(upd_game_pick(&g, 0) == 0);
    CHECK(upd_game_pick(&g, -1) == 0);
    CHECK(upd_game_pick(&g, 99) == 0);
    /* 外れる相手を探してめくる */
    b = -1;
    for (i = 1; i < g.pairs * 2; i++)
        if (g.tiles[i] != g.tiles[0]) { b = i; break; }
    CHECK(b > 0);
    CHECK(upd_game_pick(&g, b) == 3);
    CHECK(g.moves == 1);
    /* pending 中は他の牌をめくれない */
    a = (b == 1) ? 2 : 1;
    CHECK(upd_game_pick(&g, a) == 0);
    upd_game_hide_pending(&g);
    CHECK(g.state[0] == 0 && g.state[b] == 0);

    /* クリアするほどでっかくなる: 4->6->8->10->12組 */
    {
        static const int expect_pairs[] = { 4, 6, 8, 10, 12, 12, 12 };
        static const int expect_cols[] = { 4, 4, 4, 5, 6, 6, 6 };
        for (i = 0; i < 7; i++) {
            CHECK(g.pairs == expect_pairs[i]);
            CHECK(g.cols == expect_cols[i]);
            check_board(&g);
            clear_board(&g);
            /* クリア後はめくれない */
            CHECK(upd_game_pick(&g, 0) == 0);
            upd_game_next(&g);
            CHECK(g.moves == 0 && g.matched == 0 && !g.cleared);
        }
        CHECK(g.level == 7);
    }

    /* 種が違えば盤面も変わる (シャッフルが効いている) */
    {
        UpdGame g2;
        int same = 1;
        upd_game_init(&g, 111u);
        upd_game_init(&g2, 222u);
        for (i = 0; i < g.pairs * 2; i++)
            if (g.tiles[i] != g2.tiles[i]) same = 0;
        CHECK(!same);
    }

    printf("test_update_game: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
