/*
 * test_mahjong.c - ロジック核の単体テスト
 * 手牌表記: 数字文字列 (例 "112233...") はその色の数字牌を表す。
 * シャンテンの期待値 0/1/2 のケースは、和了判定だけを使う
 * 「交換距離 (テンパイまで何枚入れ替えれば届くか)」の独立検証で確認済み。
 */
#include <stdio.h>
#include <string.h>
#include "mahjong.h"

static int g_run = 0, g_pass = 0;

static void check(const char *name, int cond)
{
    g_run++;
    if (cond) {
        g_pass++;
        printf("ok   %s\n", name);
    } else {
        printf("FAIL %s\n", name);
    }
}

static void parse(const char *s, int counts[MJ_RANKS])
{
    int i;
    for (i = 0; i < MJ_RANKS; i++) counts[i] = 0;
    for (; *s; s++) counts[*s - '1']++;
}

static void eval_str(const char *s, MjSuit suit, int win_tile_1based,
                     int is_tsumo, int is_dealer, int riichi,
                     MjEvalResult *r)
{
    MjHand hand;
    MjEvalContext ctx;
    memset(&hand, 0, sizeof(hand));
    memset(&ctx, 0, sizeof(ctx));
    parse(s, hand.counts);
    ctx.suit = suit;
    ctx.win_tile = win_tile_1based - 1;
    ctx.is_tsumo = is_tsumo;
    ctx.is_dealer = is_dealer;
    ctx.riichi = riichi;
    mj_evaluate(&hand, &ctx, r);
}

int main(void)
{
    int c[MJ_RANKS];
    MjEvalResult r;
    int rank, sh, uk;

    /* ---------- シャンテン ---------- */
    parse("1234567891233", c);
    check("shanten tenpai (順子x4+単騎) == 0", mj_shanten(c, 0) == 0);
    parse("1122334455667", c);
    check("shanten chiitoi tenpai == 0", mj_shanten(c, 0) == 0);
    parse("1123455567899", c);
    check("shanten tenpai (111刻子待ち) == 0", mj_shanten(c, 0) == 0);
    parse("2334466778889", c);
    check("shanten == 1 (交換距離で検証済み)", mj_shanten(c, 0) == 1);
    parse("1111224556889", c);
    check("shanten == 2 (公式・交換距離の両方式で検証済み)", mj_shanten(c, 0) == 2);
    /* 1111 5555 9999 2: パターン計算では1シャンテン。
       実際は1と5を4枚ずつ抱えていて山には残っていないが、
       シャンテンは手牌パターンの性質として数える (標準の定義)。 */
    parse("1111555599992", c);
    check("shanten == 1 (pattern, exhausted copies ignored)", mj_shanten(c, 0) == 1);
    parse("12345678912333", c);
    check("shanten win == -1", mj_shanten(c, 0) == -1);
    parse("11223344556677", c);
    check("shanten chiitoi win == -1", mj_shanten(c, 0) == -1);
    parse("11224455778899", c);
    check("shanten chiitoi-only win == -1", mj_shanten(c, 0) == -1);

    /* ---------- 和了判定 ---------- */
    parse("12345678912333", c);
    check("win: normal form", mj_is_win(c, 0) == 1);
    parse("12345678912457", c);
    check("win: scattered 14 is not win", mj_is_win(c, 0) == 0);
    parse("11123455678999", c);
    check("win: chuuren form is win", mj_is_win(c, 0) == 1);
    check("chuuren form detected", mj_is_chuuren_form(c) == 1);
    parse("22333344666888", c);
    check("win: ryuuiisou hand is win", mj_is_win(c, 0) == 1);
    check("all green detected (sou ranks)", mj_is_all_green(c) == 1);
    parse("11224455778899", c);
    check("win: chiitoi-only form", mj_is_win(c, 0) == 1);

    /* ---------- 役・点数 ---------- */
    /* 純正九蓮宝燈: 11123455678999, 子ロン -> ダブル役満 64000 */
    eval_str("11123455678999", MJ_SUIT_PIN, 5, 0, 0, 0, &r);
    check("chuuren: win", r.is_win == 1);
    check("chuuren: junsei flag", (r.yaku_mask & MJ_YAKU_JUNSEI_CHUUREN) != 0 && r.yakuman_count == 2);
    check("chuuren: child ron 64000", r.total_points == 64000);
    /* 純正九蓮宝燈: 親ロン -> 96000 */
    eval_str("11123455678999", MJ_SUIT_MAN, 5, 0, 1, 0, &r);
    check("chuuren: dealer ron 96000", r.total_points == 96000);

    /* 緑一色: 索子 22333344666888 (234x2 + 666 + 888 + 33), 子ツモ -> 役満 32000 */
    eval_str("22333344666888", MJ_SUIT_SOU, 3, 1, 0, 0, &r);
    check("ryuuiisou: win", r.is_win == 1);
    check("ryuuiisou: yakuman flag", (r.yaku_mask & MJ_YAKU_RYUU) != 0 && r.is_yakuman == 1);
    check("ryuuiisou: child tsumo total 32000", r.total_points == 32000);
    /* 同じ手を筒子で評価すると緑一色にはならない */
    eval_str("22333344666888", MJ_SUIT_PIN, 3, 1, 0, 0, &r);
    check("ryuuiisou: not green in pin", (r.yaku_mask & MJ_YAKU_RYUU) == 0);

    /* 七対子: 11224455778899 (順子分解できない形), 子ロン
       七対子2 + 清一色6 = 8翻 倍満 16000, 25符 */
    eval_str("11224455778899", MJ_SUIT_MAN, 9, 0, 0, 0, &r);
    check("chiitoi: win", r.is_win == 1);
    check("chiitoi: flag", (r.yaku_mask & MJ_YAKU_CHIITOI) != 0);
    check("chiitoi: han 8", r.han == 8);
    check("chiitoi: fu 25", r.fu == 25);
    check("chiitoi: child ron 16000", r.total_points == 16000);

    /* 平和ツモ + リーチ: 12233445556789 (123,234,456,789 + 55雀頭, 和了牌2=両面)
       リーチ1 + ツモ1 + 平和1 + 一気通貫2 + 清一色6 = 11翻 三倍満, 子ツモ 12000/6000 */
    eval_str("12233445556789", MJ_SUIT_PIN, 2, 1, 0, 1, &r);
    check("pinfu tsumo: win", r.is_win == 1);
    check("pinfu: flag", (r.yaku_mask & MJ_YAKU_PINFU) != 0);
    check("pinfu tsumo: riichi+tsumo flags",
          (r.yaku_mask & MJ_YAKU_RIICHI) != 0 && (r.yaku_mask & MJ_YAKU_TSUMO) != 0);
    check("pinfu tsumo: han 11 (ikki)", r.han == 11 && (r.yaku_mask & MJ_YAKU_IKKI) != 0);
    check("pinfu tsumo: fu 20", r.fu == 20);
    check("pinfu tsumo: child tsumo 12000/6000 total 24000",
          r.tsumo_dealer_pay == 12000 && r.tsumo_child_pay == 6000 && r.total_points == 24000);

    /* 三暗刻+対々和: 11122233377755, 子ロン, 和了牌7 (刻子待ち -> その刻子は明刻)
       三暗刻2 + 対々和2 + 清一色6 = 10翻 倍満 16000
       符: 20 + 111(端・暗8) + 222(暗4) + 333(暗4) + 777(明2) + 門前加符10 = 48 -> 50符 */
    eval_str("11122233377755", MJ_SUIT_SOU, 7, 0, 0, 0, &r);
    check("sanankou ron: win", r.is_win == 1);
    check("sanankou: flag", (r.yaku_mask & MJ_YAKU_SANANKOU) != 0);
    check("toitoi: flag", (r.yaku_mask & MJ_YAKU_TOITOI) != 0);
    check("sanankou ron: not suuankou", (r.yaku_mask & MJ_YAKU_SUUANKOU) == 0);
    check("sanankou ron: han 10", r.han == 10);
    check("sanankou ron: fu 50", r.fu == 50);
    check("sanankou ron: child ron 16000", r.total_points == 16000);

    /* 四暗刻単騎: 11122233355577, 子ロン, 和了牌7 (雀頭単騎) -> ダブル役満 64000 */
    eval_str("11122233355577", MJ_SUIT_MAN, 7, 0, 0, 0, &r);
    check("suuankou tanki: double yakuman",
          (r.yaku_mask & MJ_YAKU_SUUANKOU_TANKI) != 0 && r.yakuman_count == 2);
    check("suuankou tanki: child ron 64000", r.total_points == 64000);

    /* 純正九蓮宝燈: 1112345678999+5, 子ロン -> ダブル役満 64000 */
    eval_str("11123455678999", MJ_SUIT_MAN, 5, 0, 0, 0, &r);
    check("junsei chuuren: double yakuman",
          (r.yaku_mask & MJ_YAKU_JUNSEI_CHUUREN) != 0 && r.yakuman_count == 2);
    check("junsei chuuren: child ron 64000", r.total_points == 64000);

    /* 通常九蓮宝燈: 11112345678999 (待ちが純正でない) -> 単独役満 32000 */
    eval_str("11112345678999", MJ_SUIT_MAN, 9, 0, 0, 0, &r);
    check("chuuren: single yakuman",
          (r.yaku_mask & MJ_YAKU_CHUUREN) != 0 && r.yakuman_count == 1);
    check("chuuren: child ron 32000", r.total_points == 32000);

    /* 純チャン+一盃口: 11112233789999 (123,123,789,999 + 11雀頭), 子ロン, 和了牌1 (単騎)
       純チャン3 + 一盃口1 + 清一色6 = 10翻 倍満 16000 */
    eval_str("11112233789999", MJ_SUIT_PIN, 1, 0, 0, 0, &r);
    check("junchan: win", r.is_win == 1);
    check("junchan: flag", (r.yaku_mask & MJ_YAKU_JUNCHAN) != 0);
    check("junchan: honchan does not occur (no honors)",
          (r.yaku_mask & MJ_YAKU_HONCHAN) == 0);
    check("junchan: iipeikou flag", (r.yaku_mask & MJ_YAKU_IIPEIKOU) != 0);
    check("junchan: han 10", r.han == 10);
    check("junchan: child ron 16000", r.total_points == 16000);

    /* 清一色+一気通貫: 順子手 子ロン 8翻 倍満 16000 / 親ロン 24000 */
    eval_str("12345678912333", MJ_SUIT_MAN, 3, 0, 0, 0, &r);
    check("chinitsu: flag", (r.yaku_mask & MJ_YAKU_CHINITSU) != 0);
    check("chinitsu+ikki child ron 16000 (baiman)", r.total_points == 16000 && (r.yaku_mask & MJ_YAKU_IKKI) != 0);
    eval_str("12345678912333", MJ_SUIT_MAN, 3, 0, 1, 0, &r);
    check("chinitsu+ikki dealer ron 24000 (baiman)", r.total_points == 24000);

    /* 非和了手の評価 */
    eval_str("12345678912457", MJ_SUIT_MAN, 7, 0, 0, 0, &r);
    check("evaluate: non-win returns 0/is_win 0", r.is_win == 0);

    /* ---------- 二人打ちの総点数 (相手が全額支払う) ---------- */
    /* 通常: 3翻25符 親ツモ 1600オール -> 総額4800 / 1翻30符 子ツモ 400・700 -> 1100 */
    check("pay normal: dealer tsumo 3han25fu total 4800",
          mj_total_points(3, 25, 0, 1, 1) == 4800);
    check("pay normal: child tsumo 1han30fu total 1100",
          mj_total_points(1, 30, 0, 0, 1) == 1100);
    check("pay normal: dealer ron 1han30fu 1500",
          mj_total_points(1, 30, 0, 1, 0) == 1500);
    check("pay normal: child ron 1han30fu 1000",
          mj_total_points(1, 30, 0, 0, 0) == 1000);
    /* 満貫: 親12000 / 子8000 (ロン・ツモ共通) */
    check("pay mangan: dealer tsumo 12000", mj_total_points(5, 30, 0, 1, 1) == 12000);
    check("pay mangan: child tsumo 8000", mj_total_points(5, 30, 0, 0, 1) == 8000);
    check("pay mangan: dealer ron 12000", mj_total_points(5, 30, 0, 1, 0) == 12000);
    check("pay mangan: child ron 8000", mj_total_points(5, 30, 0, 0, 0) == 8000);
    /* 役満: 親48000 / 子32000 (ロン・ツモ共通) */
    check("pay yakuman: dealer tsumo 48000", mj_total_points(13, 30, 1, 1, 1) == 48000);
    check("pay yakuman: child tsumo 32000", mj_total_points(13, 30, 1, 0, 1) == 32000);
    check("pay yakuman: dealer ron 48000", mj_total_points(13, 30, 1, 1, 0) == 48000);
    check("pay yakuman: child ron 32000", mj_total_points(13, 30, 1, 0, 0) == 32000);

    /* ---------- 捨て牌選択 ---------- */
    /* 12345678912339: どの牌を切ってもテンパイになるが、9切りが受け入れ最大。
       (和了判定だけを使う独立計算で全切り候補を検証済み:
        9切り -> 待ち 1,2,3,6,9 の合計11枚が最大で一意) */
    parse("12345678912339", c);
    rank = -1; sh = 99; uk = -1;
    check("best discard: found", mj_best_discard(c, 0, &rank, &sh, &uk) == 1);
    check("best discard: cuts 9 (max ukeire)", rank == 8);
    check("best discard: shanten after == 0", sh == 0);
    check("best discard: ukeire == 11", uk == 11);


    /* ---------- 待ち表示 (v1.12) ---------- */
    {
        int w[MJ_RANKS], vis[MJ_RANKS], i;
        /* 1112223334445 は 23456 の5面待ち (刻子/順子の組み替え) */
        parse("1112223334445", c);
        check("waits 1112223334445 == {2,3,4,5,6}",
              mj_waits(c, 0, w) == 5 && w[1] && w[2] && w[3] && w[4] && w[5]);
        /* 1234567891233 は 12369 の5面待ち */
        parse("1234567891233", c);
        check("waits 1234567891233 == {1,2,3,6,9}",
              mj_waits(c, 0, w) == 5 && w[0] && w[1] && w[2] && w[5] && w[8]);
        /* 九蓮13面待ち: 1112345678999 は 1-9 全部 */
        parse("1112345678999", c);
        check("waits chuuren 13-wait == 9 kinds", mj_waits(c, 0, w) == 9);
        /* 七対子テンパイ 1122334455667 は通常形でも 147 待ち */
        parse("1122334455667", c);
        check("waits chiitoi == {1,4,7}",
              mj_waits(c, 0, w) == 3 && w[0] && w[3] && w[6]);
        /* ノーテン: 待ちなし */
        parse("2334466778889", c);
        check("waits noten == 0", mj_waits(c, 0, w) == 0);
        /* 4枚持ちは待ちにしない: 1111... の 1 は出ない */
        parse("1111222333444", c);
        mj_waits(c, 0, w);
        check("waits excludes 4-held rank", w[0] == 0);
        /* 残り枚数: 見えている分だけ引く */
        for (i = 0; i < MJ_RANKS; i++) vis[i] = 0;
        vis[4] = 1; /* 自分の手牌に5が1枚 */
        check("remaining 4-1 == 3", mj_remaining_count(vis, 4) == 3);
        vis[4] = 3; /* 河に2枚追加で見えた */
        check("remaining 4-3 == 1", mj_remaining_count(vis, 4) == 1);
        vis[4] = 4;
        check("remaining 4-4 == 0", mj_remaining_count(vis, 4) == 0);
    }

    printf("\n%d/%d passed\n", g_pass, g_run);
    return (g_pass == g_run) ? 0 : 1;
}
