/* test_ho17.c - 17歩コアのテスト */
#include "ho17.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

static int checks = 0, fails = 0;
#define CHECK(cond, msg) do { \
    checks++; \
    if (!(cond)) { fails++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, msg); } \
} while (0)

/* "234m234p55p234s67s" 形式を手牌13枚に */
static int parse_hand(const char *s, Ho17Tile hand[13])
{
    int n = 0, digits[13], dn = 0;
    const char *p;
    for (p = s; *p; p++) {
        if (*p >= '1' && *p <= '9') digits[dn++] = *p - '1';
        else if (*p == 'm' || *p == 'p' || *p == 's') {
            int suit = (*p == 'm') ? 0 : (*p == 'p') ? 1 : 2;
            int i;
            for (i = 0; i < dn; i++) {
                hand[n].tile = suit * 9 + digits[i];
                hand[n].red = 0;
                n++;
            }
            dn = 0;
        }
    }
    return n;
}

int main(void)
{
    /* 例題: 234m 234p 55p 234s 67s、ドラ表示1p (ドラ2p)
     * 待ち5s・8s、リーチ断ヤオ平和三色ドラ1=6翻、8sロン跳満12000 */
    {
        Ho17Tile hand[13];
        Ho17Wait waits[34];
        int n, i, found5 = 0, found8 = 0;
        CHECK(parse_hand("234m234p55p234s67s", hand) == 13, "parse");
        CHECK(ho17_shanten(hand) == 0, "example tenpai");
        n = ho17_waits(hand, 9, waits);   /* ドラ表示1p=9 */
        CHECK(n == 2, "example waits 2 kinds");
        for (i = 0; i < n; i++) {
            if (waits[i].tile == 22) {   /* 5s */
                found5 = 1;
                CHECK(waits[i].mangan, "5s mangan");
            }
            if (waits[i].tile == 25) {   /* 8s */
                found8 = 1;
                CHECK(waits[i].han == 6, "8s 6 han");
                CHECK(waits[i].points == 12000, "8s 12000");
                CHECK(waits[i].mangan, "8s mangan");
            }
        }
        CHECK(found5 && found8, "example wait tiles");
    }

    /* 満貫未満の待ちはロン不可 */
    {
        Ho17 g;
        Ho17Tile hand[13];
        int i;
        memset(&g, 0, sizeof(g));
        /* 234m345p678p234s5s 待ち5s単騎 リーチのみ1翻 */
        parse_hand("234m345p678p234s5s", hand);
        for (i = 0; i < 13; i++) g.hand[0][i] = hand[i];
        g.dora_ind = 27;   /* ドラ南 (手に無い) */
        g.ura_ind = 28;
        g.river_n[1] = 3;
        {
            Ho17Tile win; win.tile = 22; win.red = 0;
            CHECK(!ho17_can_ron(&g, 0, win, NULL, NULL),
                  "non-mangan ron rejected");
        }
        /* フリテンなら満貫でも不可 */
        parse_hand("234m234p55p234s67s", hand);
        for (i = 0; i < 13; i++) g.hand[0][i] = hand[i];
        g.dora_ind = 9;
        {
            Ho17Tile win; win.tile = 25; win.red = 0;
            int points = 0;
            CHECK(ho17_can_ron(&g, 0, win, NULL, &points),
                  "mangan ron ok");
            CHECK(points >= 12000, "ron points with ura");
            g.furiten[0] = 1;
            CHECK(!ho17_can_ron(&g, 0, win, NULL, NULL),
                  "furiten ron rejected");
        }
    }

    /* 配牌・構築・対局シミュレーション */
    {
        int game, ron0 = 0, ron1 = 0, draw = 0;
        int tenpai_mangan = 0, builds = 0;
        clock_t t0 = clock();
        for (game = 0; game < 40; game++) {
            Ho17 g;
            int counts[34], i, p, guard = 0;
            ho17_init(&g, 12345u + (unsigned)game * 7919u, game & 1);
            /* 両者の34枚+ドラ表示で同種5枚以上にならない */
            memset(counts, 0, sizeof(counts));
            for (p = 0; p < 2; p++)
                for (i = 0; i < HO17_POOL; i++)
                    counts[g.pool[p][i].tile]++;
            for (i = 0; i < 34; i++)
                CHECK(counts[i] <= 4, "pool copies <=4");
            CHECK(ho17_selected_count(&g, 0) == 13,
                  "recommend selects 13");
            CHECK(ho17_start(&g), "start ok");
            for (p = 0; p < 2; p++) {
                Ho17Wait waits[34];
                int n = ho17_waits(g.hand[p], g.dora_ind, waits);
                int mg = 0, k;
                for (k = 0; k < n; k++)
                    if (waits[k].mangan) mg = 1;
                builds++;
                if (mg) tenpai_mangan++;
            }
            while (g.phase != HO17_DONE && guard++ < 100) {
                if (g.phase == HO17_RON_PROMPT) {
                    ho17_player_ron(&g);
                } else if (g.turn == 1) {
                    int idx = ho17_cpu_choose(&g);
                    CHECK(idx >= 0, "cpu choose");
                    ho17_discard(&g, idx);
                } else {
                    /* プレイヤー役もCPUの判断を使う */
                    Ho17 tmp = g;
                    int idx;
                    /* danger はCPU視点なので簡易: 安全そうな候補を
                     * 先頭から探す代わりに未使用の最初の候補 */
                    (void)tmp;
                    idx = -1;
                    for (i = 0; i < HO17_CAND; i++)
                        if (!g.cand_used[0][i]) { idx = i; break; }
                    CHECK(idx >= 0, "player cand");
                    ho17_discard(&g, idx);
                }
            }
            CHECK(g.phase == HO17_DONE, "game finishes");
            CHECK(g.river_n[0] <= 17 && g.river_n[1] <= 17,
                  "river <=17");
            if (g.winner == 0) ron0++;
            else if (g.winner == 1) ron1++;
            else draw++;
            if (g.winner == 0 || g.winner == 1)
                CHECK(g.win_points >= 8000, "win points mangan+");
        }
        printf("ho17 sim: ron0=%d ron1=%d draw=%d "
               "mangan-tenpai builds %d/%d, %.2fs\n",
               ron0, ron1, draw, tenpai_mangan, builds,
               (double)(clock() - t0) / CLOCKS_PER_SEC);
        CHECK(tenpai_mangan > builds / 2,
              "solver usually builds mangan tenpai");
    }

    printf("test_ho17: %d checks, %d fails\n", checks, fails);
    return fails ? 1 : 0;
}
