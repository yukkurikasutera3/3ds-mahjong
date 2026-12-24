/*
 * test_machiate.c - 待ち牌あて (core/machiate.c) のテスト
 *
 * 手牌タイプ (四麻/三麻) × 難易度 (初級/中級/上級) の6通りで
 * 数百問生成し、難易度条件・三麻制約 (萬子2-8なし、北なし、
 * 抜き北の残り枚数)・重複率を確認する。判定3段階と設計書の
 * 例題2件 (独立計算で検証済み) の一致も確認する。
 */
#include <stdio.h>
#include <string.h>
#include "machiate.h"

static int g_checks = 0, g_failures = 0;

#define CHECK(cond) do { \
    g_checks++; \
    if (!(cond)) { \
        g_failures++; \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

static void set_counts(int counts[MJ_TILES34], const char *s)
{
    int buf[32], nb = 0, i;
    const char *p;
    memset(counts, 0, sizeof(int) * MJ_TILES34);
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

/* 例題1 (四麻・中級): 345m678p2345567s、待ち2s残3・5s残2・8s残4 */
static void test_example_yonma(void)
{
    int counts[MJ_TILES34];
    MjMachiateQuestion q;
    MjMachiateGrade grade;
    int points, miss, extra;
    uint64_t correct = (1ULL << (18 + 1)) | (1ULL << (18 + 4)) |
                       (1ULL << (18 + 7));   /* 2s 5s 8s */
    set_counts(counts, "345m678p2345567s");
    CHECK(mj_machiate_evaluate(counts, NULL, 0, MJ_MACHIATE_YONMA,
                               MJ_MACHIATE_NORMAL, 0, &q) == 1);
    CHECK(q.wait_mask == correct);
    CHECK(q.wait_kinds == 3);
    CHECK(q.wait_tiles == 9);
    CHECK(q.remaining[18 + 1] == 3);
    CHECK(q.remaining[18 + 4] == 2);
    CHECK(q.remaining[18 + 7] == 4);
    CHECK(mj_machiate_fits(&q) == 1);
    /* 完全一致100点、ヒントで半分 */
    mj_machiate_judge(&q, correct, 0, &grade, &points, &miss, &extra);
    CHECK(grade == MJ_MACHIATE_CORRECT && points == 100);
    CHECK(miss == 0 && extra == 0);
    mj_machiate_judge(&q, correct, 1, &grade, &points, NULL, NULL);
    CHECK(points == 50);
    /* 見落とし1種 (5s) は惜しい50点 */
    mj_machiate_judge(&q, correct & ~(1ULL << (18 + 4)), 0,
                      &grade, &points, &miss, &extra);
    CHECK(grade == MJ_MACHIATE_CLOSE && points == 50);
    CHECK(miss == 1 && extra == 0);
    /* 余分1種 (1s) も惜しい50点 */
    mj_machiate_judge(&q, correct | (1ULL << 18), 0,
                      &grade, &points, &miss, &extra);
    CHECK(grade == MJ_MACHIATE_CLOSE && points == 50);
    CHECK(miss == 0 && extra == 1);
    /* 見落とし+余分、見落とし2種、無回答は不正解0点 */
    mj_machiate_judge(&q, (correct & ~(1ULL << (18 + 4))) | (1ULL << 18),
                      0, &grade, &points, NULL, NULL);
    CHECK(grade == MJ_MACHIATE_WRONG && points == 0);
    mj_machiate_judge(&q, 1ULL << (18 + 1), 0,
                      &grade, &points, NULL, NULL);
    CHECK(grade == MJ_MACHIATE_WRONG && points == 0);
    mj_machiate_judge(&q, 0, 0, &grade, &points, NULL, NULL);
    CHECK(grade == MJ_MACHIATE_WRONG && points == 0);
    /* 初級はヒント減点なし */
    q.difficulty = MJ_MACHIATE_EASY;
    mj_machiate_judge(&q, correct, 1, &grade, &points, NULL, NULL);
    CHECK(points == 100);
}

/* 例題2 (三麻・中級): 111m234p3455567s 抜き北2、
 * 待ち2s残4・5s残1・8s残4 */
static void test_example_sanma(void)
{
    int counts[MJ_TILES34];
    MjMachiateQuestion q;
    uint64_t correct = (1ULL << (18 + 1)) | (1ULL << (18 + 4)) |
                       (1ULL << (18 + 7));
    set_counts(counts, "111m234p3455567s");
    CHECK(mj_machiate_evaluate(counts, NULL, 0, MJ_MACHIATE_SANMA,
                               MJ_MACHIATE_NORMAL, 2, &q) == 1);
    CHECK(q.wait_mask == correct);
    CHECK(q.wait_kinds == 3);
    CHECK(q.wait_tiles == 9);
    CHECK(q.remaining[18 + 1] == 4);
    CHECK(q.remaining[18 + 4] == 1);
    CHECK(q.remaining[18 + 7] == 4);
    CHECK(q.kita_count == 2);
    CHECK(q.remaining[30] == 2);    /* 北は抜いた2枚分減る */
    CHECK(mj_machiate_fits(&q) == 1);
    /* 三麻で萬子5を含む手、北を含む手は不正 */
    set_counts(counts, "115m234p3455567s");
    CHECK(mj_machiate_evaluate(counts, NULL, 0, MJ_MACHIATE_SANMA,
                               MJ_MACHIATE_NORMAL, 0, &q) == 0);
    set_counts(counts, "111m234p3455567s");
    counts[0]--; counts[30]++;
    CHECK(mj_machiate_evaluate(counts, NULL, 0, MJ_MACHIATE_SANMA,
                               MJ_MACHIATE_NORMAL, 0, &q) == 0);
}

/* 副露ありの例 (モックv2): 手牌2345567s + ポン9m + チー345p、
 * 待ち2s・5s・8s。横向き位置はポン真ん中・チー左端。 */
static void test_example_open(void)
{
    int counts[MJ_TILES34];
    MjMachiateMeld melds[2] = {
        { MJ_MACHIATE_MELD_PON, 8, 1 },        /* ポン9萬 */
        { MJ_MACHIATE_MELD_CHI, 9 + 2, 0 }     /* チー345筒 */
    };
    MjMachiateQuestion q;
    uint64_t correct = (1ULL << (18 + 1)) | (1ULL << (18 + 4)) |
                       (1ULL << (18 + 7));
    set_counts(counts, "2345567s");
    CHECK(mj_machiate_evaluate(counts, melds, 2, MJ_MACHIATE_YONMA,
                               MJ_MACHIATE_HARD, 0, &q) == 1);
    CHECK(q.wait_mask == correct);
    CHECK(q.meld_count == 2);
    CHECK(q.melds[0].sideways_pos == 1);
    CHECK(q.melds[1].sideways_pos == 0);
    CHECK(q.remaining[8] == 1);     /* 9萬はポンで3枚見えている */
    /* 待ち3種・特殊形でない副露ありは上級条件には合わない
     * (上級は待ち5種以上か特殊形。副露だけでは上級にならない) */
    CHECK(mj_machiate_fits(&q) == 0);
    /* 手牌に4枚ある牌は待ちにならない */
    set_counts(counts, "1111234567899m");
    CHECK(mj_machiate_evaluate(counts, NULL, 0, MJ_MACHIATE_YONMA,
                               MJ_MACHIATE_HARD, 0, &q) == 1);
    CHECK(!(q.wait_mask & (1ULL << 0)));   /* 1萬は4枚ある */
    CHECK(q.is_chinitsu == 1);
    CHECK(mj_machiate_fits(&q) == 1);
    /* 聴牌していない手、不正な入力 */
    set_counts(counts, "123m456p789s123z4z");
    CHECK(mj_machiate_evaluate(counts, NULL, 0, MJ_MACHIATE_YONMA,
                               MJ_MACHIATE_EASY, 0, &q) == 0);
    CHECK(mj_machiate_generate(NULL, 0, 0, &q) == 0);
    CHECK(mj_machiate_tile_allowed(MJ_MACHIATE_SANMA, 4) == 0);
    CHECK(mj_machiate_tile_allowed(MJ_MACHIATE_SANMA, 30) == 0);
    CHECK(mj_machiate_tile_allowed(MJ_MACHIATE_SANMA, 0) == 1);
    CHECK(mj_machiate_tile_allowed(MJ_MACHIATE_SANMA, 8) == 1);
    CHECK(mj_machiate_tile_allowed(MJ_MACHIATE_YONMA, 30) == 1);
}

static unsigned question_hash(const MjMachiateQuestion *q)
{
    unsigned h = 2166136261u;
    int t, i;
    for (t = 0; t < MJ_TILES34; t++) {
        h ^= (unsigned)(q->counts[t] + t * 7);
        h *= 16777619u;
    }
    for (i = 0; i < q->meld_count; i++) {
        h ^= (unsigned)(q->melds[i].kind * 131 + q->melds[i].tile * 17);
        h *= 16777619u;
    }
    h ^= (unsigned)(q->type * 31 + q->kita_count * 7);
    return h;
}

/* 生成した問題が全条件を満たすか独立に検算する */
static void check_question(const MjMachiateQuestion *q, int type, int diff)
{
    int visible[MJ_TILES34];
    int t, i, total = 0;
    memset(visible, 0, sizeof(visible));
    CHECK(q->type == type && q->difficulty == diff);
    CHECK(mj_machiate_fits(q) == 1);
    for (t = 0; t < MJ_TILES34; t++) {
        CHECK(q->counts[t] >= 0 && q->counts[t] <= 4);
        if (q->counts[t] > 0)
            CHECK(mj_machiate_tile_allowed(type, t) == 1);
        total += q->counts[t];
        visible[t] = q->counts[t];
    }
    CHECK(total == 13 - 3 * q->meld_count);
    for (i = 0; i < q->meld_count; i++) {
        int tiles[4], n = mj_machiate_meld_tiles(&q->melds[i], tiles);
        int j;
        CHECK(n == 3 || n == 4);
        if (q->melds[i].kind == MJ_MACHIATE_MELD_CHI)
            CHECK(q->melds[i].sideways_pos == 0);
        if (q->melds[i].kind == MJ_MACHIATE_MELD_PON ||
            q->melds[i].kind == MJ_MACHIATE_MELD_KAN_OPEN)
            CHECK(q->melds[i].sideways_pos == 1);
        if (q->melds[i].kind == MJ_MACHIATE_MELD_KAN_CLOSED)
            CHECK(q->melds[i].sideways_pos == -1);
        for (j = 0; j < n; j++) {
            CHECK(mj_machiate_tile_allowed(type, tiles[j]) == 1);
            visible[tiles[j]]++;
        }
    }
    if (type == MJ_MACHIATE_SANMA) {
        CHECK(q->kita_count >= 0 && q->kita_count <= 4);
        visible[30] += q->kita_count;
        /* 萬子2-8と北は手牌・副露・待ちのどこにも無い */
        for (t = 1; t <= 7; t++) {
            CHECK(visible[t] == 0);
            CHECK(!(q->wait_mask & (1ULL << t)));
        }
        CHECK(q->counts[30] == 0);
        CHECK(!(q->wait_mask & (1ULL << 30)));
    } else {
        CHECK(q->kita_count == 0);
    }
    for (t = 0; t < MJ_TILES34; t++) {
        CHECK(visible[t] <= 4);
        CHECK(q->remaining[t] == 4 - visible[t]);
    }
    /* 待ちの独立検算: 全34種を加えて和了形になるか */
    {
        uint64_t mask = 0;
        int kinds = 0, tiles = 0;
        for (t = 0; t < MJ_TILES34; t++) {
            int c2[MJ_TILES34];
            if (!mj_machiate_tile_allowed(type, t)) continue;
            if (visible[t] >= 4) continue;
            memcpy(c2, q->counts, sizeof(c2));
            c2[t]++;
            if (mj_shanten34(c2, q->meld_count) == -1) {
                mask |= 1ULL << t;
                kinds++;
                tiles += q->remaining[t];
            }
        }
        CHECK(mask == q->wait_mask);
        CHECK(kinds == q->wait_kinds);
        CHECK(tiles == q->wait_tiles);
        CHECK(kinds >= 1);
    }
    /* 難易度条件 */
    if (diff == MJ_MACHIATE_EASY) {
        CHECK(q->meld_count == 0 && !q->is_special);
        CHECK(q->wait_kinds >= 1 && q->wait_kinds <= 2);
    } else if (diff == MJ_MACHIATE_NORMAL) {
        CHECK(q->meld_count == 0 && !q->is_special);
        CHECK(q->wait_kinds >= 3 && q->wait_kinds <= 4);
    } else {
        CHECK(q->wait_kinds >= 5 || q->is_special);
    }
}

static void test_generate_many(void)
{
    static const char *const type_names[2] = { "四麻", "三麻" };
    static const char *const diff_names[3] = { "初級", "中級", "上級" };
    int type, diff;
    for (type = 0; type < 2; type++) {
        for (diff = 0; diff < 3; diff++) {
            MjMachiateRng rng;
            unsigned hashes[300];
            int i, dup = 0, open_n = 0, special_n = 0, multi_n = 0;
            mj_machiate_rng_seed(&rng,
                                 20261224u + (uint32_t)(type * 100 + diff));
            for (i = 0; i < 300; i++) {
                MjMachiateQuestion q;
                int j;
                CHECK(mj_machiate_generate(&rng, diff, type, &q) == 1);
                check_question(&q, type, diff);
                hashes[i] = question_hash(&q);
                for (j = 0; j < i; j++)
                    if (hashes[j] == hashes[i]) dup++;
                if (q.meld_count > 0) open_n++;
                if (q.is_special) special_n++;
                if (q.wait_kinds >= 5) multi_n++;
            }
            printf("%s・%s: 300問 重複%d 副露あり%d 特殊形%d "
                   "待ち5種以上%d\n",
                   type_names[type], diff_names[diff], dup,
                   open_n, special_n, multi_n);
            CHECK(dup < 3);    /* 重複1%未満 */
            if (diff == MJ_MACHIATE_HARD) {
                CHECK(open_n > 0);      /* 副露ありが出る */
                CHECK(special_n > 0);   /* 特殊形が出る */
                CHECK(multi_n > 0);     /* 多面待ちが出る */
            } else {
                CHECK(open_n == 0);
            }
        }
    }
}

int main(void)
{
    test_example_yonma();
    test_example_sanma();
    test_example_open();
    test_generate_many();
    printf("machiate: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
