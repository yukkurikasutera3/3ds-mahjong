/*
 * test_nanikiru.c - 何切る (core/nanikiru.c) のテスト
 *
 * 問題候補は生成方式で大量に作るため、難易度ごとに数百問生成して
 * 条件を満たすこと・重複が少ないこと・生成戦略に偏りすぎないことを
 * 確認する。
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
    int r;
    for (r = 0; r < MJ_RANKS; r++) {
        h ^= (unsigned)(q->counts[r] + r * 7);
        h *= 16777619u;
    }
    h ^= (unsigned)(q->dora_indicator * 131 + q->aka * 17 + q->suit * 31);
    return h;
}

/* 設計書の例題: 2344566778899筒 + ツモ9筒、ドラ表示3筒。
 * 正解は4筒切りで聴牌・待ち6種16枚 (独立計算で検証済み)。 */
static void test_example(void)
{
    int counts[MJ_RANKS] = {0,1,1,2,1,2,2,2,3};
    MjNanikiruQuestion q;
    MjNanikiruGrade grade;
    int points, order[MJ_RANKS], n;
    CHECK(mj_nanikiru_evaluate(counts, 8, 2, 0, MJ_SUIT_PIN,
                               MJ_NANIKIRU_NORMAL, &q) == 1);
    CHECK(q.best_shanten == 0);
    CHECK(q.correct_rank == 3);            /* 4筒 */
    CHECK(q.ukeire_kinds[3] == 6);
    CHECK(q.ukeire_tiles[3] == 16);
    CHECK(q.gap == 3);                     /* 2位は8筒切り13枚 */
    n = mj_nanikiru_ranking(&q, order);
    CHECK(n == 8);
    CHECK(order[0] == 3 && order[1] == 7); /* 4筒、次いで8筒 */
    /* 判定: 正解 / 惜しい (8筒は受け入れ13枚で半分以上) / 不正解 */
    mj_nanikiru_judge(&q, 3, 0, &grade, &points);
    CHECK(grade == MJ_NANIKIRU_CORRECT && points == 100);
    mj_nanikiru_judge(&q, 7, 0, &grade, &points);
    CHECK(grade == MJ_NANIKIRU_CLOSE && points == 50);
    mj_nanikiru_judge(&q, 2, 0, &grade, &points);
    CHECK(grade == MJ_NANIKIRU_WRONG && points == 0);
    /* ヒント: 中級は半分、初級は減点なし */
    mj_nanikiru_judge(&q, 3, 1, &grade, &points);
    CHECK(points == 50);
    q.difficulty = MJ_NANIKIRU_EASY;
    mj_nanikiru_judge(&q, 3, 1, &grade, &points);
    CHECK(points == 100);
    /* 残り枚数: 9筒は手牌3枚で残り1枚、ドラ表示3筒は
     * 手牌1枚+表示1枚で残り2枚 */
    CHECK(mj_nanikiru_remaining(&q, 8) == 1);
    CHECK(mj_nanikiru_remaining(&q, 2) == 2);
    CHECK(mj_nanikiru_remaining(&q, 0) == 4);
}

static void test_invalid(void)
{
    int counts[MJ_RANKS] = {0,1,1,2,1,2,2,2,3};
    MjNanikiruQuestion q;
    CHECK(mj_nanikiru_evaluate(counts, 0, 2, 0, MJ_SUIT_PIN,
                               MJ_NANIKIRU_NORMAL, &q) == 0); /* ツモ不在 */
    counts[0] = 5; counts[8] = 0;  /* 5枚持ち */
    CHECK(mj_nanikiru_evaluate(counts, 1, 2, 0, MJ_SUIT_PIN,
                               MJ_NANIKIRU_NORMAL, &q) == 0);
    CHECK(mj_nanikiru_generate(NULL, 0, MJ_SUIT_PIN, &q) == 0);
}

/* 難易度ごとに大量生成して候補の多さと条件を確認する */
static void test_generate_many(void)
{
    int diff;
    for (diff = 0; diff < 3; diff++) {
        MjNanikiruRng rng;
        int i, fits = 0, strategies = 0, unique = 0;
        int strat_seen[MJ_NANIKIRU_STRATEGIES] = {0};
        /* 重複確認用の簡易ハッシュ集合 */
        static unsigned table[8192];
        const int N = 600;
        mj_nanikiru_rng_seed(&rng, 12345u + (uint32_t)diff * 777u);
        memset(table, 0, sizeof(table));
        for (i = 0; i < N; i++) {
            MjNanikiruQuestion q;
            MjNanikiruGrade grade;
            int points, r, total = 0;
            unsigned h;
            CHECK(mj_nanikiru_generate(&rng, diff,
                                       (MjSuit)(i % 3), &q) == 1);
            if (mj_nanikiru_fits(&q)) fits++;
            for (r = 0; r < MJ_RANKS; r++) {
                CHECK(q.counts[r] >= 0 && q.counts[r] <= 4);
                total += q.counts[r];
            }
            CHECK(total == 14);
            CHECK(q.counts[q.drawn] > 0);
            CHECK(q.correct_rank >= 0 && q.valid[q.correct_rank]);
            CHECK(q.correct_mask & (1 << q.correct_rank));
            CHECK(mj_shanten(q.counts, 0) >= 0); /* 和了形でない */
            if (diff == MJ_NANIKIRU_HARD && mj_nanikiru_fits(&q)) {
                /* 上級は受け入れ最大と正解が食い違う */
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
        printf("nanikiru diff%d: fits %d/%d unique %d strategies %d\n",
               diff, fits, N, unique, strategies);
        /* 緩和条件に落ちるのはごく一部だけ */
        CHECK(fits >= N * 98 / 100);
        /* 候補は大量にある: 600問で重複は1割未満 */
        CHECK(unique >= N * 90 / 100);
        /* 生成戦略は複数系統から出る */
        CHECK(strategies >= 6);
    }
}

int main(void)
{
    test_example();
    test_invalid();
    test_generate_many();
    printf("test_nanikiru: %d checks, %d failures\n",
           g_checks, g_failures);
    return g_failures ? 1 : 0;
}
