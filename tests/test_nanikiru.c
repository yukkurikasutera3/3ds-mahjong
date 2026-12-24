/*
 * test_nanikiru.c - 何切る (core/nanikiru.c) のテスト
 *
 * 問題候補は生成方式で大量に作るため、難易度・牌集合ごとに
 * 数百問生成して条件を満たすこと・重複が少ないことを確認する。
 * 初級=通常34種、中級・上級=清一色、三麻=萬子1・9のみ+抜き北。
 */
#include <stdio.h>
#include <string.h>
#include "nanikiru.h"

static int g_checks = 0, g_failures = 0;

#define CHECK(cond) do { \
    g_checks++; \
    if (!(cond)) { \
        g_failures++; \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

static unsigned question_hash(const MjNanikiruQuestion *q)
{
    unsigned h = 2166136261u;
    int t;
    for (t = 0; t < MJ_NANIKIRU_TILES; t++) {
        h ^= (unsigned)(q->counts[t] + t * 7);
        h *= 16777619u;
    }
    h ^= (unsigned)(q->dora_indicator * 131 + q->aka_tile * 17 +
                    q->mode * 31 + q->kita_count * 7);
    return h;
}

static void set_counts(int counts[MJ_NANIKIRU_TILES], const char *s)
{
    int buf[32], nb = 0, i;
    const char *p;
    memset(counts, 0, sizeof(int) * MJ_NANIKIRU_TILES);
    for (p = s; *p; p++) {
        if (*p >= '1' && *p <= '9') {
            buf[nb++] = *p - '1';
        } else {
            int suit = (*p == 'm' ? 0 : *p == 'p' ? 1 :
                        *p == 's' ? 2 : 3);
            for (i = 0; i < nb; i++) {
                int t = suit < 3 ? suit * 9 + buf[i] : 27 + buf[i];
                counts[t]++;
            }
            nb = 0;
        }
    }
}

static void test_shanten34(void)
{
    int c[MJ_NANIKIRU_TILES];
    set_counts(c, "123456789m123p44p");
    CHECK(mj_shanten34(c, 0) == -1);
    set_counts(c, "123456789m123p4p");
    CHECK(mj_shanten34(c, 0) == 0);
    set_counts(c, "1199m1199p1199s1z");
    CHECK(mj_shanten34(c, 0) == 0);          /* 七対子聴牌 */
    CHECK(mj_shanten34_chiitoi(c) == 0);
    set_counts(c, "19m19p19s1234567z");
    CHECK(mj_shanten34(c, 0) == 0);          /* 国士13面聴牌 */
    CHECK(mj_shanten34_kokushi(c) == 0);
    set_counts(c, "19m19p19s123456z11m");
    CHECK(mj_shanten34(c, 0) == 0);          /* 国士聴牌 (7z待ち) */
    set_counts(c, "1112345678999m1m");
    CHECK(mj_shanten34(c, 0) == -1);         /* 九蓮 */
    set_counts(c, "123m456p789s123z4z");
    CHECK(mj_shanten34(c, 0) == 2);
    /* 字牌に順子は無い: 東南西は面子にならない */
    set_counts(c, "123m456p789s11z23z");
    CHECK(mj_shanten34(c, 0) == 1);
    /* 副露あり */
    set_counts(c, "123m456p78s");
    CHECK(mj_shanten34(c, 2) == 0);
    /* 範囲外 */
    c[0] = 5;
    CHECK(mj_shanten34(c, 0) == 8);
}

static void test_sanma_tiles(void)
{
    int t;
    for (t = 1; t <= 7; t++)
        CHECK(mj_nanikiru_tile_allowed(MJ_NANIKIRU_MODE_SANMA, t) == 0);
    CHECK(mj_nanikiru_tile_allowed(MJ_NANIKIRU_MODE_SANMA, 0) == 1);
    CHECK(mj_nanikiru_tile_allowed(MJ_NANIKIRU_MODE_SANMA, 8) == 1);
    CHECK(mj_nanikiru_tile_allowed(MJ_NANIKIRU_MODE_NORMAL, 4) == 1);
    /* 三麻のドラ循環: 1萬<->9萬、筒索は通常、字牌は風/三元で循環 */
    CHECK(mj_nanikiru_dora_from_indicator(MJ_NANIKIRU_MODE_SANMA, 0) == 8);
    CHECK(mj_nanikiru_dora_from_indicator(MJ_NANIKIRU_MODE_SANMA, 8) == 0);
    CHECK(mj_nanikiru_dora_from_indicator(MJ_NANIKIRU_MODE_SANMA, 17) == 9);
    CHECK(mj_nanikiru_dora_from_indicator(MJ_NANIKIRU_MODE_NORMAL, 8) == 0);
    CHECK(mj_nanikiru_dora_from_indicator(MJ_NANIKIRU_MODE_NORMAL, 30) == 27);
    CHECK(mj_nanikiru_dora_from_indicator(MJ_NANIKIRU_MODE_NORMAL, 33) == 31);
    CHECK(mj_nanikiru_mode_for(MJ_NANIKIRU_EASY, 0) ==
          MJ_NANIKIRU_MODE_NORMAL);
    CHECK(mj_nanikiru_mode_for(MJ_NANIKIRU_NORMAL, 0) ==
          MJ_NANIKIRU_MODE_CHINITSU);
    CHECK(mj_nanikiru_mode_for(MJ_NANIKIRU_EASY, 1) ==
          MJ_NANIKIRU_MODE_SANMA);
}

/* 設計書の例題: 2344566778899筒 + ツモ9筒、ドラ表示3筒。
 * 正解は4筒切りで聴牌・待ち6種16枚 (独立計算で検証済み)。 */
static void test_example(void)
{
    int counts[MJ_RANKS] = {0,1,1,2,1,2,2,2,3};
    MjNanikiruQuestion q;
    MjNanikiruGrade grade;
    int points, order[MJ_NANIKIRU_TILES], n;
    CHECK(mj_nanikiru_evaluate(counts, 8, 2, 0, MJ_SUIT_PIN,
                               MJ_NANIKIRU_NORMAL, &q) == 1);
    CHECK(q.mode == MJ_NANIKIRU_MODE_CHINITSU);
    CHECK(q.best_shanten == 0);
    CHECK(q.correct_rank == 9 + 3);        /* 4筒 */
    CHECK(q.ukeire_kinds[9 + 3] == 6);
    CHECK(q.ukeire_tiles[9 + 3] == 16);
    CHECK(q.gap == 3);
    n = mj_nanikiru_ranking(&q, order);
    CHECK(n == 8);
    CHECK(order[0] == 9 + 3 && order[1] == 9 + 7);
    mj_nanikiru_judge(&q, 9 + 3, 0, &grade, &points);
    CHECK(grade == MJ_NANIKIRU_CORRECT && points == 100);
    mj_nanikiru_judge(&q, 9 + 7, 0, &grade, &points);
    CHECK(grade == MJ_NANIKIRU_CLOSE && points == 50);
    mj_nanikiru_judge(&q, 9 + 2, 0, &grade, &points);
    CHECK(grade == MJ_NANIKIRU_WRONG && points == 0);
    mj_nanikiru_judge(&q, 9 + 3, 1, &grade, &points);
    CHECK(points == 50);
    q.difficulty = MJ_NANIKIRU_EASY;
    mj_nanikiru_judge(&q, 9 + 3, 1, &grade, &points);
    CHECK(points == 100);
    CHECK(mj_nanikiru_remaining(&q, 9 + 8) == 1);
    CHECK(mj_nanikiru_remaining(&q, 9 + 2) == 2);
    CHECK(mj_nanikiru_remaining(&q, 9 + 0) == 4);
}

/* 通常34種の例: 孤立した字牌を切るのが正解になる形 */
static void test_normal34_example(void)
{
    int counts[MJ_NANIKIRU_TILES];
    MjNanikiruQuestion q;
    /* 234m 345p 678s 99s 12p + ツモ東: 東切りで聴牌 (3p/6p? 12p) */
    set_counts(counts, "234m345p678s99s12p1z");
    CHECK(mj_nanikiru_evaluate_ex(counts, 27, 0, -1,
                                  MJ_NANIKIRU_MODE_NORMAL, MJ_SUIT_PIN,
                                  MJ_NANIKIRU_EASY, 0, 0, 0, &q) == 1);
    CHECK(q.best_shanten == 0);
    CHECK(q.correct_mask & (1ULL << 27));
    CHECK(q.ukeire_tiles[27] >= 6);
}

/* 三麻の例: 萬子2-8を含む手は不正、抜き北は残り枚数から引く */
static void test_sanma_example(void)
{
    int counts[MJ_NANIKIRU_TILES];
    MjNanikiruQuestion q;
    set_counts(counts, "234p345p678s99s1s19m");
    CHECK(mj_nanikiru_evaluate_ex(counts, 0, 9, -1,
                                  MJ_NANIKIRU_MODE_SANMA, MJ_SUIT_PIN,
                                  MJ_NANIKIRU_EASY, 2, 0, 1, &q) == 1);
    CHECK(q.kita_count == 2);
    CHECK(mj_nanikiru_remaining(&q, 30) == 2);  /* 北は抜いた2枚分減る */
    /* 萬子5を含む手は三麻では不正 */
    set_counts(counts, "234p345p678s99s1s15m");
    CHECK(mj_nanikiru_evaluate_ex(counts, 0, 9, -1,
                                  MJ_NANIKIRU_MODE_SANMA, MJ_SUIT_PIN,
                                  MJ_NANIKIRU_EASY, 0, 0, 0, &q) == 0);
    /* ドラ表示1萬ならドラは9萬 */
    set_counts(counts, "234p345p678s99s1s19m");
    CHECK(mj_nanikiru_evaluate_ex(counts, 0, 0, -1,
                                  MJ_NANIKIRU_MODE_SANMA, MJ_SUIT_PIN,
                                  MJ_NANIKIRU_EASY, 0, 0, 0, &q) == 1);
    CHECK(q.dora_tile == 8);
    CHECK(q.dora_held[q.correct_rank] >= 0);
}

static void test_invalid(void)
{
    int counts[MJ_RANKS] = {0,1,1,2,1,2,2,2,3};
    MjNanikiruQuestion q;
    CHECK(mj_nanikiru_evaluate(counts, 0, 2, 0, MJ_SUIT_PIN,
                               MJ_NANIKIRU_NORMAL, &q) == 0);
    counts[0] = 5; counts[8] = 0;
    CHECK(mj_nanikiru_evaluate(counts, 1, 2, 0, MJ_SUIT_PIN,
                               MJ_NANIKIRU_NORMAL, &q) == 0);
    CHECK(mj_nanikiru_generate(NULL, 0, MJ_SUIT_PIN, &q) == 0);
    CHECK(mj_nanikiru_generate_ex(NULL, 0, MJ_NANIKIRU_MODE_SANMA,
                                  MJ_SUIT_PIN, &q) == 0);
}

/* 難易度×牌集合ごとに大量生成して候補の多さと条件を確認する */
static void test_generate_many(void)
{
    static const struct { int diff, mode; const char *name; } combos[] = {
        { MJ_NANIKIRU_EASY,   MJ_NANIKIRU_MODE_NORMAL,   "easy34" },
        { MJ_NANIKIRU_NORMAL, MJ_NANIKIRU_MODE_CHINITSU, "normal-chin" },
        { MJ_NANIKIRU_HARD,   MJ_NANIKIRU_MODE_CHINITSU, "hard-chin" },
        { MJ_NANIKIRU_EASY,   MJ_NANIKIRU_MODE_SANMA,    "sanma-easy" },
        { MJ_NANIKIRU_NORMAL, MJ_NANIKIRU_MODE_SANMA,    "sanma-normal" },
        { MJ_NANIKIRU_HARD,   MJ_NANIKIRU_MODE_SANMA,    "sanma-hard" },
    };
    int ci;
    for (ci = 0; ci < 6; ci++) {
        int diff = combos[ci].diff, mode = combos[ci].mode;
        MjNanikiruRng rng;
        int i, fits = 0, strategies = 0, unique = 0;
        int strat_seen[MJ_NANIKIRU_STRATEGIES] = {0};
        static unsigned table[8192];
        const int N = 400;
        mj_nanikiru_rng_seed(&rng, 12345u + (uint32_t)ci * 777u);
        memset(table, 0, sizeof(table));
        for (i = 0; i < N; i++) {
            MjNanikiruQuestion q;
            MjNanikiruGrade grade;
            int points, t, total = 0;
            unsigned h;
            CHECK(mj_nanikiru_generate_ex(&rng, diff, mode,
                                          (MjSuit)(i % 3), &q) == 1);
            CHECK(q.mode == mode);
            if (mj_nanikiru_fits(&q)) fits++;
            for (t = 0; t < MJ_NANIKIRU_TILES; t++) {
                CHECK(q.counts[t] >= 0 && q.counts[t] <= 4);
                if (q.counts[t] > 0)
                    CHECK(mj_nanikiru_tile_allowed(mode, t));
                total += q.counts[t];
            }
            CHECK(total == 14);
            CHECK(q.counts[q.drawn] > 0);
            CHECK(q.correct_rank >= 0 && q.valid[q.correct_rank]);
            CHECK(q.correct_mask & (1ULL << q.correct_rank));
            CHECK(mj_shanten34(q.counts, 0) >= 0);
            if (mode == MJ_NANIKIRU_MODE_SANMA) {
                int t2;
                for (t2 = 1; t2 <= 7; t2++) CHECK(q.counts[t2] == 0);
                CHECK(q.counts[30] == 0);      /* 北は抜きドラ側 */
                CHECK(q.kita_count >= 0 && q.kita_count <= 4);
                CHECK(q.aka_tile != 4);        /* 赤5萬は無い */
                CHECK(mj_nanikiru_remaining(&q, 30) ==
                      4 - q.kita_count -
                      (q.dora_indicator == 30 ? 1 : 0));
            }
            if (mode == MJ_NANIKIRU_MODE_NORMAL) {
                /* 初級は清一色にならない (複数色か字牌を含む) */
                int suits = 0, s;
                for (s = 0; s < 3; s++) {
                    int t2, has = 0;
                    for (t2 = s * 9; t2 < s * 9 + 9; t2++)
                        if (q.counts[t2] > 0) has = 1;
                    suits += has;
                }
                CHECK(suits >= 2);
            }
            if (diff == MJ_NANIKIRU_HARD && mj_nanikiru_fits(&q)) {
                CHECK(q.correct_rank != q.ukeire_best_rank);
                CHECK((q.correct_mask & q.ukeire_best_mask) == 0);
            }
            mj_nanikiru_judge(&q, q.correct_rank, 0, &grade, &points);
            CHECK(grade == MJ_NANIKIRU_CORRECT && points == 100);
            if (q.strategy >= 0 && q.strategy < MJ_NANIKIRU_STRATEGIES)
                strat_seen[q.strategy] = 1;
            h = question_hash(&q);
            {
                unsigned slot = h & 8191u;
                while (table[slot] != 0 && table[slot] != h + 1)
                    slot = (slot + 1) & 8191u;
                if (table[slot] == 0) {
                    table[slot] = h + 1;
                    unique++;
                }
            }
        }
        for (i = 0; i < MJ_NANIKIRU_STRATEGIES; i++)
            strategies += strat_seen[i];
        printf("nanikiru %s: fits %d/%d unique %d strategies %d\n",
               combos[ci].name, fits, N, unique, strategies);
        CHECK(fits >= N * 98 / 100);
        CHECK(unique >= N * 90 / 100);
        CHECK(strategies >= 5);
    }
}

int main(void)
{
    test_shanten34();
    test_sanma_tiles();
    test_example();
    test_normal34_example();
    test_sanma_example();
    test_invalid();
    test_generate_many();
    printf("test_nanikiru: %d checks, %d failures\n",
           g_checks, g_failures);
    return g_failures ? 1 : 0;
}
