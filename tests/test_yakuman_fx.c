/* test_yakuman_fx.c - 役満チャンス/確定演出ラッチの回帰テスト */
#include <stdio.h>
#include "yakuman_fx.h"

static int checks, failures;
#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { \
        failures++; \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

int main(void)
{
    YakumanFxLatch l = { 0 };

    /* 通常聴牌では出ない。聴牌継続中にチャンスになったら1回出す */
    CHECK(yakuman_fx_update(&l, 1, 0) == 0);
    CHECK(yakuman_fx_update(&l, 1, 1) == 1);
    /* ツモ (14枚相当=保留) を挟んでチャンスのまま捨てても出さない */
    CHECK(yakuman_fx_update(&l, -1, 0) == 0);
    CHECK(yakuman_fx_update(&l, 1, 1) == 0);
    CHECK(yakuman_fx_update(&l, -1, 0) == 0);
    CHECK(yakuman_fx_update(&l, 1, 1) == 0);
    /* チャンス→確定の格上げ時は聴牌継続中でも1回出す */
    CHECK(yakuman_fx_update(&l, 1, 2) == 2);
    /* 確定のまま繰り返さない */
    CHECK(yakuman_fx_update(&l, -1, 0) == 0);
    CHECK(yakuman_fx_update(&l, 1, 2) == 0);
    /* 確定→チャンスへ下がっても、再び確定へ上がっても出さない */
    CHECK(yakuman_fx_update(&l, 1, 1) == 0);
    CHECK(yakuman_fx_update(&l, 1, 2) == 0);
    /* チャンスが消えて通常聴牌になっても、同じ聴牌では出さない */
    CHECK(yakuman_fx_update(&l, 1, 0) == 0);
    CHECK(yakuman_fx_update(&l, 1, 1) == 0);
    CHECK(yakuman_fx_update(&l, 1, 2) == 0);
    /* 聴牌を外したら戻り、入り直したらまた出す (格上げも再度) */
    CHECK(yakuman_fx_update(&l, 0, 0) == 0);
    CHECK(yakuman_fx_update(&l, 1, 1) == 1);
    CHECK(yakuman_fx_update(&l, 1, 1) == 0);
    CHECK(yakuman_fx_update(&l, 1, 2) == 2);
    CHECK(yakuman_fx_update(&l, 1, 2) == 0);

    /* いきなり確定で入ったら確定を1回だけ出す */
    yakuman_fx_reset(&l);
    CHECK(yakuman_fx_update(&l, 1, 2) == 2);
    CHECK(yakuman_fx_update(&l, 1, 1) == 0);
    CHECK(yakuman_fx_update(&l, 1, 2) == 0);
    CHECK(yakuman_fx_update(&l, 0, 0) == 0);
    CHECK(yakuman_fx_update(&l, 1, 2) == 2);

    printf("test_yakuman_fx: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
