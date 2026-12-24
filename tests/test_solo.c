/* test_solo.c - 1人モード新練習 (点数申告/危険牌あて/役あて) のテスト */
#include <stdio.h>
#include <string.h>
#include "solo.h"

static int checks = 0, failures = 0;
#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

int main(void)
{
    MjSoloRng rng;
    int diff, i, j;
    mj_solo_rng_seed(&rng, 20261225u);

    for (diff = 0; diff < 3; diff++) {
        for (i = 0; i < 300; i++) {
            MjSoloScoreQuestion q;
            MjSoloGrade grade;
            int points;
            CHECK(mj_solo_score_generate(&rng, diff, &q));
            CHECK(q.win.result.status == SIM_OK);
            CHECK(q.win.result.yakuman_count == 0);
            CHECK(q.correct_choice >= 0 &&
                  q.correct_choice < MJ_SOLO_CHOICES);
            for (j = 0; j < MJ_SOLO_CHOICES; j++) {
                int k;
                for (k = j + 1; k < MJ_SOLO_CHOICES; k++)
                    CHECK(q.choices[j] != q.choices[k]);
            }
            if (diff == MJ_SOLO_EASY) {
                CHECK(q.choices[q.correct_choice] == q.win.result.han);
                CHECK(q.win.result.han <= 3);
            } else if (diff == MJ_SOLO_HARD) {
                CHECK(q.choices[q.correct_choice] ==
                      q.win.result.fu * 100 + q.win.result.han);
            }
            mj_solo_score_judge(&q, q.correct_choice, 0, &grade, &points);
            CHECK(grade == MJ_SOLO_CORRECT && points == 100);
            mj_solo_score_judge(&q, q.correct_choice, 1, &grade, &points);
            CHECK(points == (diff == MJ_SOLO_EASY ? 100 : 50));
        }
        for (i = 0; i < 300; i++) {
            MjSoloYakuQuestion q;
            MjSoloGrade grade;
            int points, bits = 0;
            uint32_t m;
            CHECK(mj_solo_yaku_generate(&rng, diff, &q));
            CHECK(q.correct_count == q.win.result.yaku_count);
            m = q.correct_mask;
            while (m) { bits += (int)(m & 1u); m >>= 1; }
            CHECK(bits == q.correct_count);
            for (j = 0; j < MJ_SOLO_YAKU_CHIPS; j++) {
                int k;
                CHECK(q.chips[j] != NULL && q.chips[j][0] != '\0');
                for (k = j + 1; k < MJ_SOLO_YAKU_CHIPS; k++)
                    CHECK(strcmp(q.chips[j], q.chips[k]) != 0);
                if (q.correct_mask & (1u << j)) {
                    int found = 0, t;
                    for (t = 0; t < q.win.result.yaku_count; t++)
                        if (strcmp(q.chips[j],
                                   q.win.result.yaku[t].name) == 0)
                            found = 1;
                    CHECK(found);
                }
            }
            mj_solo_yaku_judge(&q, q.correct_mask, 0, &grade, &points);
            CHECK(grade == MJ_SOLO_CORRECT && points == 100);
            /* 1つだけ違うと惜しい */
            mj_solo_yaku_judge(&q, q.correct_mask ^ 1u, 0,
                               &grade, &points);
            CHECK(grade == MJ_SOLO_CLOSE && points == 50);
            mj_solo_yaku_judge(&q, 0, 0, &grade, &points);
            if (q.correct_count > 1) CHECK(points == 0);
        }
        for (i = 0; i < 300; i++) {
            MjSoloDangerQuestion q;
            MjSoloGrade grade;
            int points;
            CHECK(mj_solo_danger_generate(&rng, diff, &q));
            CHECK(q.river_count >= 7 && q.river_count <= 12);
            CHECK(q.riichi_index >= 3 &&
                  q.riichi_index < q.river_count);
            for (j = 0; j < MJ_SOLO_CHOICES; j++) {
                int k, in_hand = 0;
                for (k = 0; k < MJ_SOLO_MAX_HAND; k++)
                    if (q.hand[k] == q.choices[j]) in_hand = 1;
                CHECK(in_hand);
                for (k = j + 1; k < MJ_SOLO_CHOICES; k++) {
                    CHECK(q.choices[j] != q.choices[k]);
                    CHECK(q.danger[j] != q.danger[k]);
                }
                if (j != q.correct_choice)
                    CHECK(q.danger[q.correct_choice] < q.danger[j]);
            }
            if (diff == MJ_SOLO_EASY)
                CHECK(q.reason[q.correct_choice] ==
                      MJ_SOLO_SAFE_GENBUTSU);
            else
                CHECK(q.reason[q.correct_choice] !=
                      MJ_SOLO_SAFE_GENBUTSU);
            mj_solo_danger_judge(&q, q.correct_choice, 0,
                                 &grade, &points);
            CHECK(grade == MJ_SOLO_CORRECT && points == 100);
        }
    }

    /* 危険度の基本: 現物 < 字牌(3枚見え) < 筋 < 無筋中張 */
    {
        int river[3] = { 13, 4, 22 }; /* 5筒 5萬 5索 */
        int visible[SIM_TILE_TYPES];
        int reason = -1;
        memset(visible, 0, sizeof(visible));
        visible[13] = visible[4] = visible[22] = 1;
        visible[31] = 3;
        CHECK(mj_solo_danger_score(13, river, 3, visible, &reason) == 0);
        CHECK(reason == MJ_SOLO_SAFE_GENBUTSU);
        /* 2筒は5筒が河にあるので筋 */
        CHECK(mj_solo_danger_score(10, river, 3, visible, &reason) <
              mj_solo_danger_score(15, river, 3, visible, NULL));
        CHECK(reason == MJ_SOLO_SAFE_SUJI);
        /* 白3枚見えはかなり安全 */
        CHECK(mj_solo_danger_score(31, river, 3, visible, &reason) < 30);
        CHECK(reason == MJ_SOLO_SAFE_HONOR);
    }

    printf("test_solo: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
