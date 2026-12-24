/*
 * test_mahjong.c - ロジック核の単体テスト
 * 手牌表記: 数字文字列 (例 "112233...") はその色の数字牌を表す。
 * シャンテンの期待値 0/1/2 のケースは、和了判定だけを使う
 * 「交換距離 (テンパイまで何枚入れ替えれば届くか)」の独立検証で確認済み。
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "mahjong.h"
#include "assist.h"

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


/* ローカル役テスト用: th/tc を組み立ててから必要に応じて書き換える */
static MjHand th;
static MjEvalContext tc;
static void t_reset(const char *tiles, MjSuit suit, int win_1based,
                    MjLocalMask local)
{
    memset(&th, 0, sizeof(th));
    memset(&tc, 0, sizeof(tc));
    parse(tiles, th.counts);
    tc.suit = suit;
    tc.win_tile = win_1based - 1;
    tc.local_yaku_mask = local;
    tc.keppai_visible = -1;
}
static void t_meld(int idx, MjMeldKind kind, int rank_1based)
{
    th.melds[idx].kind = kind;
    th.melds[idx].rank = rank_1based - 1;
    th.melds[idx].closed = (kind == MJ_MELD_KAN_CLOSED);
    if (idx + 1 > th.meld_count) th.meld_count = idx + 1;
}
static void t_eval(MjEvalResult *r) { mj_evaluate(&th, &tc, r); }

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
    check("chuuren: child ron 64000", mj_points_eq_ll(r.total_points, 64000));
    /* 純正九蓮宝燈: 親ロン -> 96000 */
    eval_str("11123455678999", MJ_SUIT_MAN, 5, 0, 1, 0, &r);
    check("chuuren: dealer ron 96000", mj_points_eq_ll(r.total_points, 96000));

    /* 緑一色: 索子 22333344666888 (234x2 + 666 + 888 + 33), 子ツモ -> 役満 32000 */
    eval_str("22333344666888", MJ_SUIT_SOU, 3, 1, 0, 0, &r);
    check("ryuuiisou: win", r.is_win == 1);
    check("ryuuiisou: yakuman flag", (r.yaku_mask & MJ_YAKU_RYUU) != 0 && r.is_yakuman == 1);
    check("ryuuiisou: child tsumo total 32000", mj_points_eq_ll(r.total_points, 32000));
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
    check("chiitoi: child ron 16000", mj_points_eq_ll(r.total_points, 16000));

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
          mj_points_eq_ll(r.tsumo_dealer_pay, 12000) && mj_points_eq_ll(r.tsumo_child_pay, 6000) && mj_points_eq_ll(r.total_points, 24000));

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
    check("sanankou ron: child ron 16000", mj_points_eq_ll(r.total_points, 16000));

    /* 四暗刻単騎: 11122233355577, 子ロン, 和了牌7 (雀頭単騎) -> ダブル役満 64000 */
    eval_str("11122233355577", MJ_SUIT_MAN, 7, 0, 0, 0, &r);
    check("suuankou tanki: double yakuman",
          (r.yaku_mask & MJ_YAKU_SUUANKOU_TANKI) != 0 && r.yakuman_count == 2);
    check("suuankou tanki: child ron 64000", mj_points_eq_ll(r.total_points, 64000));

    /* 純正九蓮宝燈: 1112345678999+5, 子ロン -> ダブル役満 64000 */
    eval_str("11123455678999", MJ_SUIT_MAN, 5, 0, 0, 0, &r);
    check("junsei chuuren: double yakuman",
          (r.yaku_mask & MJ_YAKU_JUNSEI_CHUUREN) != 0 && r.yakuman_count == 2);
    check("junsei chuuren: child ron 64000", mj_points_eq_ll(r.total_points, 64000));

    /* 通常九蓮宝燈: 11112345678999 (待ちが純正でない) -> 単独役満 32000 */
    eval_str("11112345678999", MJ_SUIT_MAN, 9, 0, 0, 0, &r);
    check("chuuren: single yakuman",
          (r.yaku_mask & MJ_YAKU_CHUUREN) != 0 && r.yakuman_count == 1);
    check("chuuren: child ron 32000", mj_points_eq_ll(r.total_points, 32000));

    /* 純チャン+一盃口: 11112233789999 (123,123,789,999 + 11雀頭), 子ロン, 和了牌1 (単騎)
       純チャン3 + 一盃口1 + 清一色6 = 10翻 倍満 16000 */
    eval_str("11112233789999", MJ_SUIT_PIN, 1, 0, 0, 0, &r);
    check("junchan: win", r.is_win == 1);
    check("junchan: flag", (r.yaku_mask & MJ_YAKU_JUNCHAN) != 0);
    check("junchan: honchan does not occur (no honors)",
          (r.yaku_mask & MJ_YAKU_HONCHAN) == 0);
    check("junchan: iipeikou flag", (r.yaku_mask & MJ_YAKU_IIPEIKOU) != 0);
    check("junchan: han 10", r.han == 10);
    check("junchan: child ron 16000", mj_points_eq_ll(r.total_points, 16000));

    /* 清一色+一気通貫: 順子手 子ロン 8翻 倍満 16000 / 親ロン 24000 */
    eval_str("12345678912333", MJ_SUIT_MAN, 3, 0, 0, 0, &r);
    check("chinitsu: flag", (r.yaku_mask & MJ_YAKU_CHINITSU) != 0);
    check("chinitsu+ikki child ron 16000 (baiman)", mj_points_eq_ll(r.total_points, 16000) && (r.yaku_mask & MJ_YAKU_IKKI) != 0);
    eval_str("12345678912333", MJ_SUIT_MAN, 3, 0, 1, 0, &r);
    check("chinitsu+ikki dealer ron 24000 (baiman)", mj_points_eq_ll(r.total_points, 24000));

    /* 非和了手の評価 */
    eval_str("12345678912457", MJ_SUIT_MAN, 7, 0, 0, 0, &r);
    check("evaluate: non-win returns 0/is_win 0", r.is_win == 0);

    /* ---------- 二人打ちの総点数 (相手が全額支払う) ---------- */
    /* 通常: 3翻25符 親ツモ 1600オール -> 総額4800 / 1翻30符 子ツモ 400・700 -> 1100 */
    check("pay normal: dealer tsumo 3han25fu total 4800",
          mj_points_eq_ll(mj_total_points(3, 25, 0, 1, 1), 4800));
    check("pay normal: child tsumo 1han30fu total 1100",
          mj_points_eq_ll(mj_total_points(1, 30, 0, 0, 1), 1100));
    check("pay normal: dealer ron 1han30fu 1500",
          mj_points_eq_ll(mj_total_points(1, 30, 0, 1, 0), 1500));
    check("pay normal: child ron 1han30fu 1000",
          mj_points_eq_ll(mj_total_points(1, 30, 0, 0, 0), 1000));
    /* 満貫: 親12000 / 子8000 (ロン・ツモ共通) */
    check("pay mangan: dealer tsumo 12000", mj_points_eq_ll(mj_total_points(5, 30, 0, 1, 1), 12000));
    check("pay mangan: child tsumo 8000", mj_points_eq_ll(mj_total_points(5, 30, 0, 0, 1), 8000));
    check("pay mangan: dealer ron 12000", mj_points_eq_ll(mj_total_points(5, 30, 0, 1, 0), 12000));
    check("pay mangan: child ron 8000", mj_points_eq_ll(mj_total_points(5, 30, 0, 0, 0), 8000));
    /* 役満: 親48000 / 子32000 (ロン・ツモ共通) */
    check("pay yakuman: dealer tsumo 48000", mj_points_eq_ll(mj_total_points(13, 30, 1, 1, 1), 48000));
    check("pay yakuman: child tsumo 32000", mj_points_eq_ll(mj_total_points(13, 30, 1, 0, 1), 32000));
    check("pay yakuman: dealer ron 48000", mj_points_eq_ll(mj_total_points(13, 30, 1, 1, 0), 48000));
    check("pay yakuman: child ron 32000", mj_points_eq_ll(mj_total_points(13, 30, 1, 0, 0), 32000));

    /* ---------- 青天井 ---------- */
    /* OFF は従来どおり満貫打ち切り */
    check("aotenjou off: 5han30fu child ron mangan 8000",
          mj_points_eq_ll(mj_total_points_ex(5, 30, 0, 0, 0, 0), 8000));
    /* ON: 符×2^(翻+2) を伸ばす。5翻30符 子ロン 30*128*4=15360->15400 */
    check("aotenjou: 5han30fu child ron 15400",
          mj_points_eq_ll(mj_total_points_ex(5, 30, 0, 0, 0, 1), 15400));
    check("aotenjou: 6han30fu child ron 30800",
          mj_points_eq_ll(mj_total_points_ex(6, 30, 0, 0, 0, 1), 30800));
    /* 符が最後まで効く: 8翻20符 親ツモ 41000オール相当の総額123000 */
    check("aotenjou: 8han20fu dealer tsumo total 123000",
          mj_points_eq_ll(mj_total_points_ex(8, 20, 0, 1, 1, 1), 123000));
    check("aotenjou: 8han40fu is double of 20fu (fu matters)",
          mj_points_eq_ll(mj_total_points_ex(8, 40, 0, 1, 1, 1), 246000));
    /* 役満は13翻役: 30符 子ロン 30*2^15*4=3932160->3932200 */
    check("aotenjou: yakuman 13han30fu child ron 3932200",
          mj_points_eq_ll(mj_total_points_ex(13, 30, 1, 0, 0, 1), 3932200));
    check("aotenjou: yakuman dealer ron 5898300",
          mj_points_eq_ll(mj_total_points_ex(13, 30, 1, 1, 0, 1), 5898300));
    /* ダブル役満は26翻: 64bitで桁あふれしない */
    check("aotenjou: double yakuman 26han30fu child ron",
          mj_points_eq_ll(mj_total_points_ex(26, 30, 2, 0, 0, 1), 32212254800LL));
    /* 60翻は京を大きく超えるがキャップ (1澗) には届かない */
    check("aotenjou: 60han110fu exceeds 9e18",
          mj_points_cmp(mj_total_points_ex(60, 110, 0, 1, 0, 1),
                        mj_points_from_ll(9000000000000000000LL)) > 0);
    /* 本作の理論値: 71翻90符 親ツモ総額 (緑一色+四槓子+四暗刻単騎
       +清一色+対々和+断ヤオ+ツモ+嶺上+ドラ8) */
    {
        char buf[96];
        mj_format_points(buf, sizeof(buf),
                         mj_total_points_ex(71, 90, 4, 1, 1, 1));
        check("aotenjou theory: 71han90fu dealer tsumo total",
              strcmp(buf, "5.10×10^24") == 0);
    }
    /* キャップ: 200翻でも MJ_AOTENJOU_CAP (1澗) で頭打ち、飽和して壊れない */
    check("aotenjou: cap at MJ_AOTENJOU_CAP (1kan)",
          mj_points_cmp(mj_total_points_ex(200, 110, 0, 1, 0, 1),
                        MJ_AOTENJOU_CAP) == 0);
    /* 評価経由: ドラ大量で13翻超えても数え役満に丸めず実翻数で伸ばす */
    {
        MjHand hand; MjEvalContext ctx;
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        parse("12345678912333", hand.counts);
        ctx.suit = MJ_SUIT_MAN; ctx.win_tile = 2; ctx.is_tsumo = 0;
        ctx.is_dealer = 0; ctx.riichi = 1; ctx.dora_count = 8;
        ctx.aotenjou = 1;
        mj_evaluate(&hand, &ctx, &r);
        check("aotenjou eval: han exceeds 13, no kazoe cap",
              r.han > 13 && r.aotenjou == 1 &&
              mj_points_cmp(r.total_points, mj_points_from_ll(32000)) > 0);
        /* 回帰 (2026-12-23 本人報告): 青天井でも13翻以上は
           数え役満として is_yakuman が立つ (役満縛りで和了不可だった) */
        check("aotenjou eval: kazoe is yakuman",
              r.is_yakuman && r.yakuman_count == 1 &&
              (r.yaku_mask & MJ_YAKU_KAZOE));
        ctx.aotenjou = 0;
        mj_evaluate(&hand, &ctx, &r);
        check("aotenjou off eval: kazoe yakuman 32000",
              r.is_yakuman && mj_points_eq_ll(r.total_points, 32000));
    }
    /* 青天井: 役満でも一般役が複合加算される (2026-12-23 本人指示)。
       四暗刻単騎ツモ: ダブル役満26 + ツモ1 + 対々和2 + 清一色6 = 35翻 */
    {
        MjHand hand; MjEvalContext ctx;
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        parse("11122233344455", hand.counts);
        ctx.suit = MJ_SUIT_MAN; ctx.win_tile = 4; ctx.is_tsumo = 1;
        ctx.is_dealer = 0; ctx.aotenjou = 1;
        mj_evaluate(&hand, &ctx, &r);
        check("aotenjou yakuman+general: suuankou tanki han 35",
              r.han == 35 && r.yakuman_count == 2 &&
              (r.yaku_mask & MJ_YAKU_SUUANKOU_TANKI) &&
              (r.yaku_mask & MJ_YAKU_CHINITSU) &&
              (r.yaku_mask & MJ_YAKU_TOITOI) &&
              (r.yaku_mask & MJ_YAKU_TSUMO));
        check("aotenjou yakuman+general: points exceed double yakuman alone",
              mj_points_cmp(r.total_points,
                            mj_total_points_ex(26, r.fu, 2, 0, 1, 1)) > 0);
        /* OFF は従来どおり一般役を数えずダブル役満 64000 */
        ctx.aotenjou = 0;
        mj_evaluate(&hand, &ctx, &r);
        check("aotenjou off: suuankou tanki stays 64000",
              r.han == 26 && mj_points_eq_ll(r.total_points, 64000));
        /* ドラも一般役と一緒に乗る */
        ctx.aotenjou = 1; ctx.dora_count = 3;
        mj_evaluate(&hand, &ctx, &r);
        check("aotenjou yakuman+general+dora: han 38", r.han == 38);
    }
    /* 純正九蓮宝燈ロン: ダブル役満26 + 清一色6 以上 */
    {
        MjHand hand; MjEvalContext ctx;
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        parse("11123456789995", hand.counts);
        ctx.suit = MJ_SUIT_PIN; ctx.win_tile = 4; ctx.is_tsumo = 0;
        ctx.is_dealer = 0; ctx.aotenjou = 1;
        mj_evaluate(&hand, &ctx, &r);
        check("aotenjou junsei chuuren + chinitsu han >= 32",
              r.han >= 32 && (r.yaku_mask & MJ_YAKU_JUNSEI_CHUUREN) &&
              (r.yaku_mask & MJ_YAKU_CHINITSU));
    }
    /* 七対子形の天和: 天和13 + 七対子2 + 清一色6 + ツモ1 = 22翻 */
    {
        MjHand hand; MjEvalContext ctx;
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        parse("11224455778899", hand.counts);
        ctx.suit = MJ_SUIT_SOU; ctx.win_tile = 8; ctx.is_tsumo = 1;
        ctx.is_dealer = 1; ctx.tenhou = 1; ctx.aotenjou = 1;
        mj_evaluate(&hand, &ctx, &r);
        check("aotenjou tenhou chiitoi + general han 22",
              r.han == 22 && (r.yaku_mask & MJ_YAKU_TENHOU) &&
              (r.yaku_mask & MJ_YAKU_CHIITOI));
        /* 七対子形でも青天井の数え役満は is_yakuman が立つ */
        ctx.tenhou = 0; ctx.is_dealer = 0; ctx.riichi = 1;
        ctx.dora_count = 4;
        mj_evaluate(&hand, &ctx, &r);
        check("aotenjou chiitoi kazoe is yakuman",
              r.han >= 13 && r.is_yakuman &&
              (r.yaku_mask & MJ_YAKU_KAZOE) &&
              (r.yaku_mask & MJ_YAKU_CHIITOI));
    }

    /* ---------- 点数表示 (万・億・兆の単位表記) ---------- */
    {
        char buf[64];
        struct { long long v; const char *want; } cases[] = {
            { 0, "0" },
            { 8000, "8,000" },
            { 25000, "25,000" },
            { 999900, "999,900" },          /* 100万未満は3桁区切り */
            { 1000000, "100万" },           /* 青天井の初期点 */
            { 15728700, "1572万8700" },
            { 100010000, "1億0001万" },     /* 下位桁群は4桁ゼロ埋め */
            { 32212254800LL, "322億1225万4800" },
            { 999999999900LL, "9999億9999万9900" },
            { 1000000999900LL, "1兆0099万9900" },     /* 0の億群は省略 */
            { -14728700, "-1472万8700" },
            { -1000000, "-100万" },
            { 9999999999999900LL, "9999兆9999億9999万9900" }, /* 1京未満は単位表記 */
            { 10000000000000000LL, "1.00×10^16" },  /* 1京以上は指数表記 */
            { 12345678901234567LL, "1.23×10^16" },
            { 19500000000000000LL, "1.95×10^16" },
            { 99950000000000000LL, "1.00×10^17" }, /* 四捨五入で桁上がり */
            { -12345678901234567LL, "-1.23×10^16" },
        };
        size_t i;
        for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
            mj_format_points(buf, sizeof(buf), mj_points_from_ll(cases[i].v));
            if (strcmp(buf, cases[i].want) != 0)
                printf("format %lld -> %s (want %s)\n",
                       cases[i].v, buf, cases[i].want);
            check("format points", strcmp(buf, cases[i].want) == 0);
        }
    }

    /* 1京以上は指数表記 (128bit) */
    {
        char buf[96];
        mj_format_points(buf, sizeof(buf), MJ_AOTENJOU_CAP);
        check("format cap: exponential", strcmp(buf, "1.00×10^36") == 0);
        mj_format_points(buf, sizeof(buf),
                         mj_total_points_ex(71, 90, 4, 1, 1, 1));
        check("format theory value exponential",
              strcmp(buf, "5.10×10^24") == 0);
        /* 負の京級 (持ち点が沈んだ場合) */
        mj_format_points(buf, sizeof(buf),
            mj_points_sub(mj_points_from_ll(0),
                          mj_total_points_ex(45, 30, 0, 0, 0, 1)));
        check("format negative kei-level", buf[0] == '-' &&
              strstr(buf, "×10^") != NULL);
    }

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

    /* ---------- アシスト設定 (標準 / 高打点) ---------- */
    {
        MjAssistEval ev;
        int dora9[1] = {8};
        int dora5[1] = {4};
        int r_std, r_high;

        /* ドラ保持: 標準は受け入れ最大の1切り、高打点はドラ3枚を
         * 残す3切り (受け入れは少ないが枚数は関係なし) */
        parse("12345678912399", c);
        mj_assist_best_discard(c, NULL, 0, MJ_SUIT_MAN, dora9, 1,
                               0, 0, -1, NULL, MJ_ASSIST_STANDARD,
                               NULL, &r_std, &ev);
        check("assist std cuts 1 (ukeire max)", r_std == 0);
        mj_assist_best_discard(c, NULL, 0, MJ_SUIT_MAN, dora9, 1,
                               0, 0, -1, NULL, MJ_ASSIST_HIGH,
                               NULL, &r_high, &ev);
        check("assist high keeps dora x3", r_high == 2 && ev.dora_held == 3);

        /* 赤ドラ保持: 高打点は赤5を切らない */
        parse("12345678912355", c);
        mj_assist_best_discard(c, NULL, 0, MJ_SUIT_MAN, dora9, 1,
                               1, 0, -1, NULL, MJ_ASSIST_HIGH,
                               NULL, &r_high, &ev);
        check("assist high keeps aka", r_high != 4 && ev.aka_held == 1);

        /* 確定役: 清一色は常に★、断ヤオは端牌なしで★。確定が先頭 */
        parse("2345678234567", c);
        mj_assist_evaluate(c, NULL, 0, MJ_SUIT_MAN, dora5, 1, 0, NULL, &ev);
        check("assist confirmed chinitsu first",
              ev.yaku_count >= 2 &&
              ev.yaku[0].yaku_bit == MJ_YAKU_CHINITSU &&
              ev.yaku[0].confirmed == 1);
        check("assist confirmed tanyao",
              ev.yaku[1].yaku_bit == MJ_YAKU_TANYAO &&
              ev.yaku[1].confirmed == 1);

        /* 狙いやすい役にリーチ系は出さない (本人指示) */
        {
            int i, has_riichi = 0;
            for (i = 0; i < ev.yaku_count; i++)
                if (ev.yaku[i].yaku_bit == MJ_YAKU_RIICHI ||
                    ev.yaku[i].yaku_bit == MJ_YAKU_DOUBLE_RIICHI)
                    has_riichi = 1;
            check("assist yaku excludes riichi", !has_riichi);
        }

        /* 高打点でもシャンテンが2以上悪化する切りは選ばない */
        parse("12345678912399", c);
        mj_assist_best_discard(c, NULL, 0, MJ_SUIT_MAN, dora9, 1,
                               0, 0, -1, NULL, MJ_ASSIST_HIGH,
                               NULL, &r_high, &ev);
        check("assist high shanten within +1", ev.shanten <= 1);

        /* 字牌だけ: 字一色が確定役として先頭に来る */
        {
            int i;
            memset(c, 0, sizeof(c));
            for (i = 9; i < MJ_RANKS; i++) c[i] = 2;
            c[15] = 1;   /* 東東南南西西北北白白發發中 13枚 */
            mj_assist_evaluate(c, NULL, 0, MJ_SUIT_SOU, dora5, 1,
                               0, NULL, &ev);
            check("assist honors-only tsuuiisou confirmed",
                  ev.yaku_count >= 1 &&
                  ev.yaku[0].yaku_bit == MJ_YAKU_HONITSU &&
                  ev.yaku[0].han == 13 && ev.yaku[0].confirmed == 1);
        }

        /* 食い替え禁止・リーチ可否の候補制限 */
        parse("12345678912399", c);
        mj_assist_best_discard(c, NULL, 0, MJ_SUIT_MAN, dora9, 1,
                               0, 0, 2, NULL, MJ_ASSIST_HIGH,
                               NULL, &r_high, &ev);
        check("assist respects forbidden discard", r_high != 2);
        {
            int ok[MJ_RANKS] = {0};
            ok[0] = 1;
            mj_assist_best_discard(c, NULL, 0, MJ_SUIT_MAN, dora9, 1,
                                   0, 0, -1, ok, MJ_ASSIST_HIGH,
                                   NULL, &r_high, &ev);
            check("assist respects riichi_ok", r_high == 0);
        }
    }


    /* ---------- 役ごとの翻数 (v1.16 結果画面の役一覧) ---------- */
    {
        unsigned bit;
        int sum;
        check("yaku han: chinitsu menzen 6 / open 5",
              mj_yaku_han(MJ_YAKU_CHINITSU, 1) == 6 &&
              mj_yaku_han(MJ_YAKU_CHINITSU, 0) == 5);
        check("yaku han: ikki menzen 2 / open 1, junchan 3/2",
              mj_yaku_han(MJ_YAKU_IKKI, 1) == 2 &&
              mj_yaku_han(MJ_YAKU_IKKI, 0) == 1 &&
              mj_yaku_han(MJ_YAKU_JUNCHAN, 1) == 3 &&
              mj_yaku_han(MJ_YAKU_JUNCHAN, 0) == 2);
        check("yaku han: yakuman 13 / double 26 / kazoe 0",
              mj_yaku_han(MJ_YAKU_SUUANKOU, 1) == 13 &&
              mj_yaku_han(MJ_YAKU_SUUANKOU_TANKI, 1) == 26 &&
              mj_yaku_han(MJ_YAKU_JUNSEI_CHUUREN, 1) == 26 &&
              mj_yaku_han(MJ_YAKU_KAZOE, 1) == 0);
        check("yaku is_yakuman: general 0 / yakuman 1",
              !mj_yaku_is_yakuman(MJ_YAKU_CHINITSU) &&
              !mj_yaku_is_yakuman(MJ_YAKU_RIICHI) &&
              mj_yaku_is_yakuman(MJ_YAKU_RYUU) &&
              mj_yaku_is_yakuman(MJ_YAKU_KAZOE) &&
              mj_yaku_is_yakuman(MJ_YAKU_TENHOU));

        /* 回帰 (2026-12-24 本人指示): 数え役満は通常計算でも結果画面に
           構成役 (一般役・ドラ) を出す。真の役満は通常時に出さない。
           青天井はどちらも全部出す。 */
        {
            MjHand hand; MjEvalContext ctx; MjEvalResult kr;
            memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
            parse("12345678912333", hand.counts);
            ctx.suit = MJ_SUIT_MAN; ctx.win_tile = 2; ctx.is_tsumo = 0;
            ctx.riichi = 1; ctx.dora_count = 8;
            ctx.aotenjou = 0;
            mj_evaluate(&hand, &ctx, &kr);
            check("result rows: normal kazoe shows constituents",
                  kr.is_yakuman && (kr.yaku_mask & MJ_YAKU_KAZOE) &&
                  (kr.yaku_mask & MJ_YAKU_CHINITSU) &&
                  (kr.yaku_mask & MJ_YAKU_RIICHI) &&
                  kr.dora_count == 8 &&
                  mj_result_show_general_yaku(&kr) == 1 &&
                  mj_result_show_kazoe_row(&kr) == 1);
            ctx.aotenjou = 1;
            mj_evaluate(&hand, &ctx, &kr);
            /* 回帰 (2026-12-25 本人指摘): 青天井の数え役満で
               「数え役満 役満」の行が1マス占領していた。構成役と
               合計・ラベルで足りるため行は出さない。 */
            check("result rows: aotenjou kazoe shows constituents",
                  kr.is_yakuman && (kr.yaku_mask & MJ_YAKU_KAZOE) &&
                  mj_result_show_general_yaku(&kr) == 1 &&
                  mj_result_show_kazoe_row(&kr) == 0);
            /* 真の役満 (四暗刻単騎): 通常時は一般役を出さない */
            memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
            parse("11122233344455", hand.counts);
            ctx.suit = MJ_SUIT_MAN; ctx.win_tile = 4; ctx.is_tsumo = 1;
            ctx.aotenjou = 0;
            mj_evaluate(&hand, &ctx, &kr);
            check("result rows: normal true yakuman hides general",
                  kr.is_yakuman &&
                  (kr.yaku_mask & MJ_YAKU_SUUANKOU_TANKI) &&
                  mj_result_show_general_yaku(&kr) == 0);
            ctx.aotenjou = 1;
            mj_evaluate(&hand, &ctx, &kr);
            check("result rows: aotenjou true yakuman shows general",
                  kr.is_yakuman &&
                  mj_result_show_general_yaku(&kr) == 1);
            /* 数え役満ビットに真の役満役が混ざる異常系は真の役満扱い */
            memset(&kr, 0, sizeof(kr));
            kr.is_yakuman = 1;
            kr.yaku_mask = MJ_YAKU_KAZOE | MJ_YAKU_SUUANKOU |
                           MJ_YAKU_CHINITSU;
            check("result rows: kazoe+true yakuman hides general",
                  mj_result_show_general_yaku(&kr) == 0);
            check("result rows: NULL hides general",
                  mj_result_show_general_yaku(NULL) == 0 &&
                  mj_result_show_kazoe_row(NULL) == 0);
        }

        /* 青天井ラベル (2026-12-25 本人仕様): 26翻=ダブル役満、
           役満+一般役は○○役満、役満未満は満貫〜三倍満で
           「青天井」とは出さない。合計は26翻40符のように実翻数。 */
        {
            MjEvalResult lr; char lb[32];
            memset(&lr, 0, sizeof(lr));
            lr.aotenjou = 1; lr.is_yakuman = 1; lr.yakuman_count = 1;
            lr.yaku_mask = MJ_YAKU_KAZOE; lr.han = 26; lr.fu = 40;
            check("limit label: aotenjou kazoe 26han double yakuman",
                  mj_result_yakuman_mult(&lr) == 2 &&
                  strcmp(mj_result_limit_name(&lr, lb, sizeof(lb)),
                         "ダブル役満") == 0);
            lr.han = 25;
            check("limit label: aotenjou kazoe 25han kazoe",
                  mj_result_yakuman_mult(&lr) == 1 &&
                  strcmp(mj_result_limit_name(&lr, lb, sizeof(lb)),
                         "数え役満") == 0);
            lr.yaku_mask = MJ_YAKU_SUUANKOU; lr.han = 39;
            check("limit label: aotenjou yakuman+general 39han triple",
                  strcmp(mj_result_limit_name(&lr, lb, sizeof(lb)),
                         "トリプル役満") == 0);
            lr.han = 20;
            check("limit label: aotenjou yakuman+general 20han yakuman",
                  strcmp(mj_result_limit_name(&lr, lb, sizeof(lb)),
                         "役満") == 0);
            lr.is_yakuman = 0; lr.yaku_mask = 0; lr.han = 8; lr.fu = 30;
            check("limit label: aotenjou 8han baiman not aotenjou",
                  strcmp(mj_result_limit_name(&lr, lb, sizeof(lb)),
                         "倍満") == 0);
            lr.han = 6;
            check("limit label: aotenjou 6han haneman",
                  strcmp(mj_result_limit_name(&lr, lb, sizeof(lb)),
                         "跳満") == 0);
            lr.han = 11;
            check("limit label: aotenjou 11han sanbaiman",
                  strcmp(mj_result_limit_name(&lr, lb, sizeof(lb)),
                         "三倍満") == 0);
            lr.han = 4; lr.fu = 40;
            check("limit label: aotenjou 4han40fu mangan",
                  strcmp(mj_result_limit_name(&lr, lb, sizeof(lb)),
                         "満貫") == 0);
            lr.han = 3; lr.fu = 30;
            check("limit label: aotenjou below mangan empty",
                  mj_result_limit_name(&lr, lb, sizeof(lb))[0] == '\0');
            lr.aotenjou = 0; lr.is_yakuman = 1; lr.yakuman_count = 2;
            lr.han = 26;
            check("limit label: normal double yakuman unchanged",
                  mj_result_yakuman_mult(&lr) == 2 &&
                  strcmp(mj_result_limit_name(&lr, lb, sizeof(lb)),
                         "ダブル役満") == 0);
        }

        /* 青天井・四暗刻単騎ツモ+ドラ3: 役一覧の合計+ドラ = han */
        {
            MjHand hand; MjEvalContext ctx;
            memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
            parse("11122233344455", hand.counts);
            ctx.suit = MJ_SUIT_MAN; ctx.win_tile = 4; ctx.is_tsumo = 1;
            ctx.aotenjou = 1; ctx.dora_count = 3;
            mj_evaluate(&hand, &ctx, &r);
            sum = r.dora_count + r.uradora_count + r.aka_count;
            for (bit = 1; bit <= MJ_YAKU_JUNSEI_CHUUREN; bit <<= 1)
                if (r.yaku_mask & bit) sum += mj_yaku_han(bit, 1);
            check("yaku han sum == han (aotenjou yakuman+general+dora)",
                  sum == r.han && r.han == 38);
            /* 通常時は役満役だけの合計が han と一致する */
            ctx.aotenjou = 0; ctx.dora_count = 0;
            mj_evaluate(&hand, &ctx, &r);
            sum = 0;
            for (bit = 1; bit <= MJ_YAKU_JUNSEI_CHUUREN; bit <<= 1)
                if ((r.yaku_mask & bit) && mj_yaku_is_yakuman(bit))
                    sum += mj_yaku_han(bit, 1);
            check("yaku han sum == han (normal double yakuman only)",
                  sum == r.han && r.han == 26);
        }
        /* 副露あり清一色+一気通貫ロン: 食い下がり込みで合計が合う */
        {
            MjHand hand; MjEvalContext ctx;
            memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
            parse("12345678999", hand.counts);
            hand.melds[0].kind = MJ_MELD_PON;
            hand.melds[0].rank = 8;
            hand.meld_count = 1;
            ctx.suit = MJ_SUIT_SOU; ctx.win_tile = 8; ctx.is_tsumo = 0;
            ctx.dora_count = 1; ctx.aka_count = 1;
            mj_evaluate(&hand, &ctx, &r);
            sum = r.dora_count + r.uradora_count + r.aka_count;
            for (bit = 1; bit <= MJ_YAKU_JUNSEI_CHUUREN; bit <<= 1)
                if (r.yaku_mask & bit) sum += mj_yaku_han(bit, 0);
            check("yaku han sum == han (open chinitsu+ikki+dora+aka)",
                  (r.yaku_mask & MJ_YAKU_CHINITSU) &&
                  (r.yaku_mask & MJ_YAKU_IKKI) && sum == r.han);
        }
        /* 緑一色 (索子) 青天井: 13 + 清一色6 + 断ヤオ1 の複合 */
        {
            MjHand hand; MjEvalContext ctx;
            memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
            parse("22233344466688", hand.counts);
            ctx.suit = MJ_SUIT_SOU; ctx.win_tile = 7; ctx.is_tsumo = 0;
            ctx.riichi = 1; ctx.aotenjou = 1;
            ctx.dora_count = 2; ctx.uradora_count = 3;
            mj_evaluate(&hand, &ctx, &r);
            sum = r.dora_count + r.uradora_count + r.aka_count;
            for (bit = 1; bit <= MJ_YAKU_JUNSEI_CHUUREN; bit <<= 1)
                if (r.yaku_mask & bit) sum += mj_yaku_han(bit, 1);
            check("yaku han sum == han (aotenjou ryuuiisou composite)",
                  (r.yaku_mask & MJ_YAKU_RYUU) && sum == r.han);
        }
    }


    /* ---------- 境界漏れ硬化 (v1.18.2) ---------- */
    {
        MjHand hand; MjEvalContext ctx;
        int waits[MJ_RANKS], i;
        /* 副露 rank/kind が範囲外なら評価しない */
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        parse("1234567899", hand.counts);
        hand.melds[0].kind = MJ_MELD_PON;
        hand.melds[0].rank = 99;
        hand.meld_count = 1;
        ctx.suit = MJ_SUIT_SOU; ctx.win_tile = 8;
        check("evaluate rejects meld rank 99",
              mj_evaluate(&hand, &ctx, &r) == 0);
        hand.melds[0].rank = 8;
        hand.melds[0].kind = (MjMeldKind)99;
        check("evaluate rejects meld kind 99",
              mj_evaluate(&hand, &ctx, &r) == 0);
        hand.melds[0].kind = MJ_MELD_CHI;
        hand.melds[0].rank = 7;   /* チーの先頭は 0..6 のみ */
        check("evaluate rejects chi rank 7",
              mj_evaluate(&hand, &ctx, &r) == 0);
        check("evaluate NULL result",
              mj_evaluate(&hand, &ctx, NULL) == 0);
        check("evaluate NULL hand",
              mj_evaluate(NULL, &ctx, &r) == 0);
        /* counts / meld_count 前提チェック */
        parse("1234567891233", c);
        check("shanten meld_count 99 -> 8", mj_shanten(c, 99) == 8);
        check("shanten meld_count -1 -> 8", mj_shanten(c, -1) == 8);
        c[0] = 17;
        check("shanten count 17 -> 8", mj_shanten(c, 0) == 8);
        c[0] = -1;
        check("shanten count -1 -> 8", mj_shanten(c, 0) == 8);
        check("shanten NULL -> 8", mj_shanten(NULL, 0) == 8);
        parse("1234567891233", c);
        for (i = 0; i < MJ_RANKS; i++) waits[i] = 7;
        check("waits meld_count 99 -> 0",
              mj_waits(c, 99, waits) == 0 && waits[0] == 0);
        check("waits NULL out -> 0", mj_waits(c, 0, NULL) == 0);
        /* remaining_count rank 検証 */
        check("remaining rank -1 -> 0",
              mj_remaining_count(c, -1) == 0);
        check("remaining rank 16 -> 0", mj_remaining_count(c, 16) == 0);
        check("remaining NULL -> 0", mj_remaining_count(NULL, 0) == 0);
        c[0] = -3;
        check("remaining negative visible -> 4",
              mj_remaining_count(c, 0) == 4);
        /* points_add 飽和 (溢れる前に判定) */
        {
            MjPoints mx, mn, one, neg1, sum;
            mx.hi = INT64_MAX; mx.lo = UINT64_MAX;
            mn.hi = INT64_MIN; mn.lo = 0;
            one = mj_points_from_ll(1);
            neg1 = mj_points_from_ll(-1);
            sum = mj_points_add(mx, one);
            check("points_add saturates at max",
                  sum.hi == INT64_MAX && sum.lo == UINT64_MAX);
            sum = mj_points_add(mn, neg1);
            check("points_add saturates at min",
                  sum.hi == INT64_MIN && sum.lo == 0);
            sum = mj_points_add(mx, neg1);
            check("points_add max-1 does not saturate",
                  sum.hi == INT64_MAX && sum.lo == UINT64_MAX - 1);
        }
        /* assist: 不正な副露・NULL dora_ranks で落ちない */
        {
            MjMeld melds[4];
            memset(melds, 0, sizeof(melds));
            MjAssistEval ae;
            int counts13[MJ_RANKS];
            melds[0].kind = MJ_MELD_PON;
            melds[0].rank = 99;
            melds[0].closed = 0;
            parse("1234567891233", counts13);
            mj_assist_evaluate(counts13, melds, 1, MJ_SUIT_SOU,
                               NULL, 99, 0, NULL, &ae);
            check("assist invalid meld + NULL dora survives",
                  ae.shanten >= -1 && ae.shanten <= 8);
            mj_assist_evaluate(NULL, NULL, 99, MJ_SUIT_SOU,
                               NULL, -1, 0, NULL, &ae);
            check("assist NULL counts -> shanten 8", ae.shanten == 8);
        }
    }

    /* ---------- ローカル役 (役ごとにON/OFF) ---------- */
    {
        MjHand hand; MjEvalContext ctx;
        /* 燕返し・槓振りは有効にした役だけ付く */
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        parse("12345678912333", hand.counts);
        ctx.suit = MJ_SUIT_MAN; ctx.win_tile = 2;
        ctx.tsubame_gaeshi = 1; ctx.kanburi = 1;
        ctx.local_yaku_mask = MJ_LOCAL_TSUBAME;
        mj_evaluate(&hand, &ctx, &r);
        check("local tsubame only", (r.local_yaku_mask & MJ_LOCAL_TSUBAME) &&
              !(r.local_yaku_mask & MJ_LOCAL_KANBURI));
        ctx.local_yaku_mask = MJ_LOCAL_KANBURI;
        mj_evaluate(&hand, &ctx, &r);
        check("local kanburi only", (r.local_yaku_mask & MJ_LOCAL_KANBURI) &&
              !(r.local_yaku_mask & MJ_LOCAL_TSUBAME));
        ctx.local_yaku_mask = 0;
        mj_evaluate(&hand, &ctx, &r);
        check("local situational off", r.local_yaku_mask == 0);

        /* 十二落抬: 4面子全副露の単騎。暗槓が混ざると不成立 */
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        parse("99", hand.counts);
        hand.melds[0].kind = MJ_MELD_CHI; hand.melds[0].rank = 0;
        hand.melds[1].kind = MJ_MELD_CHI; hand.melds[1].rank = 3;
        hand.melds[2].kind = MJ_MELD_PON; hand.melds[2].rank = 6;
        hand.melds[3].kind = MJ_MELD_PON; hand.melds[3].rank = 7;
        hand.meld_count = 4;
        ctx.suit = MJ_SUIT_MAN; ctx.win_tile = 8;
        ctx.local_yaku_mask = MJ_LOCAL_SHIIN;
        mj_evaluate(&hand, &ctx, &r);
        check("local shiin", (r.local_yaku_mask & MJ_LOCAL_SHIIN) != 0);
        hand.melds[3].kind = MJ_MELD_KAN_CLOSED;
        hand.melds[3].closed = 1;
        mj_evaluate(&hand, &ctx, &r);
        check("local shiin rejects ankan",
              !(r.local_yaku_mask & MJ_LOCAL_SHIIN));

        /* 三連刻 */
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        parse("22233344478955", hand.counts);
        ctx.suit = MJ_SUIT_MAN; ctx.win_tile = 4;
        ctx.local_yaku_mask = MJ_LOCAL_SANRENKOU;
        mj_evaluate(&hand, &ctx, &r);
        check("local sanrenkou", (r.local_yaku_mask & MJ_LOCAL_SANRENKOU) &&
              r.han == 10);
        ctx.local_yaku_mask = MJ_LOCAL_ISSOKU;
        mj_evaluate(&hand, &ctx, &r);
        check("local sanrenkou off independently",
              !(r.local_yaku_mask & MJ_LOCAL_SANRENKOU) &&
              (r.local_yaku_mask & MJ_LOCAL_ISSOKU) && r.han == 9);

        /* 一色三順は一盃口と複合せず、OFFなら一盃口に戻る */
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        parse("23423423467855", hand.counts);
        ctx.suit = MJ_SUIT_MAN; ctx.win_tile = 4;
        ctx.local_yaku_mask = MJ_LOCAL_ISSOKU;
        mj_evaluate(&hand, &ctx, &r);
        check("local issoku replaces iipeikou",
              (r.local_yaku_mask & MJ_LOCAL_ISSOKU) &&
              !(r.yaku_mask & MJ_YAKU_IIPEIKOU) && r.han == 10);
        ctx.local_yaku_mask = 0;
        mj_evaluate(&hand, &ctx, &r);
        /* OFF時は222/333/444+678+55の三暗刻分解が最大で9翻 */
        check("local issoku off sanankou 9han",
              r.local_yaku_mask == 0 && r.han == 9 &&
              (r.yaku_mask & MJ_YAKU_SANANKOU));
        /* 食い下がり2翻 */
        memset(&hand, 0, sizeof(hand));
        parse("23423467855", hand.counts);
        hand.melds[0].kind = MJ_MELD_CHI; hand.melds[0].rank = 1;
        hand.meld_count = 1;
        ctx.local_yaku_mask = MJ_LOCAL_ISSOKU;
        mj_evaluate(&hand, &ctx, &r);
        check("local issoku open 2han",
              (r.local_yaku_mask & MJ_LOCAL_ISSOKU) && r.han == 8);

        /* 一筒摸月・九筒撈魚は海底/河底と置き換わる */
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        parse("12345678912311", hand.counts);
        ctx.suit = MJ_SUIT_PIN; ctx.win_tile = 0;
        ctx.is_tsumo = 1; ctx.haitei = 1;
        ctx.local_yaku_mask = MJ_LOCAL_IPPIN;
        mj_evaluate(&hand, &ctx, &r);
        check("local ippin replaces haitei",
              (r.local_yaku_mask & MJ_LOCAL_IPPIN) &&
              !(r.yaku_mask & MJ_YAKU_HAITEI));
        ctx.local_yaku_mask = 0;
        mj_evaluate(&hand, &ctx, &r);
        check("local ippin off gives haitei",
              (r.yaku_mask & MJ_YAKU_HAITEI) != 0);
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        parse("12345678912399", hand.counts);
        ctx.suit = MJ_SUIT_PIN; ctx.win_tile = 8; ctx.houtei = 1;
        ctx.local_yaku_mask = MJ_LOCAL_KYUUPIN;
        mj_evaluate(&hand, &ctx, &r);
        check("local kyuupin replaces houtei",
              (r.local_yaku_mask & MJ_LOCAL_KYUUPIN) &&
              !(r.yaku_mask & MJ_YAKU_HOUTEI));

        /* 人和・石の上にも三年 */
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        parse("12345678912333", hand.counts);
        ctx.suit = MJ_SUIT_MAN; ctx.win_tile = 2; ctx.renhou = 1;
        ctx.local_yaku_mask = MJ_LOCAL_RENHOU;
        mj_evaluate(&hand, &ctx, &r);
        check("local renhou yakuman",
              (r.local_yaku_mask & MJ_LOCAL_RENHOU) && r.yakuman_count == 1);
        ctx.is_dealer = 1;
        mj_evaluate(&hand, &ctx, &r);
        check("local renhou dealer no",
              !(r.local_yaku_mask & MJ_LOCAL_RENHOU));
        memset(&ctx, 0, sizeof(ctx));
        ctx.suit = MJ_SUIT_MAN; ctx.win_tile = 2; ctx.is_tsumo = 1;
        ctx.riichi = 1; ctx.double_riichi = 1; ctx.haitei = 1;
        ctx.local_yaku_mask = MJ_LOCAL_ISHINOU;
        mj_evaluate(&hand, &ctx, &r);
        check("local ishinou yakuman",
              (r.local_yaku_mask & MJ_LOCAL_ISHINOU) && r.yakuman_count == 1);

        /* 大車輪系は色ごとの役だけが有効になる */
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        parse("22334455667788", hand.counts);
        ctx.win_tile = 7;
        ctx.suit = MJ_SUIT_PIN; ctx.local_yaku_mask = MJ_LOCAL_DAISHARIN;
        mj_evaluate(&hand, &ctx, &r);
        check("local daisharin", (r.local_yaku_mask & MJ_LOCAL_DAISHARIN) &&
              r.yakuman_count == 1);
        ctx.local_yaku_mask = MJ_LOCAL_DAICHIKURIN;
        mj_evaluate(&hand, &ctx, &r);
        check("local daisharin off independently", r.local_yaku_mask == 0 &&
              r.yakuman_count == 0);
        ctx.suit = MJ_SUIT_SOU;
        mj_evaluate(&hand, &ctx, &r);
        check("local daichikurin",
              (r.local_yaku_mask & MJ_LOCAL_DAICHIKURIN) != 0);
        ctx.suit = MJ_SUIT_MAN; ctx.local_yaku_mask = MJ_LOCAL_DAISUURIN;
        mj_evaluate(&hand, &ctx, &r);
        check("local daisuurin",
              (r.local_yaku_mask & MJ_LOCAL_DAISUURIN) != 0);
        /* 青天井では一般役も複合加算 */
        ctx.aotenjou = 1;
        mj_evaluate(&hand, &ctx, &r);
        check("local daisuurin aotenjou han 22", r.han == 22);
        check("local yaku han table",
              mj_local_yaku_han(MJ_LOCAL_ISSOKU, 1) == 3 &&
              mj_local_yaku_han(MJ_LOCAL_ISSOKU, 0) == 2 &&
              mj_local_yaku_han(MJ_LOCAL_DAISHICHISEI, 1) == 26 &&
              mj_local_yaku_is_yakuman(MJ_LOCAL_RENHOU) == 1 &&
              mj_local_yaku_is_yakuman(MJ_LOCAL_TSUBAME) == 0);
    }


    /* ---------- ローカル役追加分 (LOCAL-YAKU-CANDIDATES) ---------- */
    {
        /* オープンリーチ: 通常2翻/ダブル3翻、リーチ翻と二重にしない */
        t_reset("12345678912333", MJ_SUIT_MAN, 3, MJ_LOCAL_OPEN_RIICHI);
        tc.riichi = 1; tc.open_riichi = 1;
        t_eval(&r);
        check("local open riichi 2han replaces riichi",
              (r.local_yaku_mask & MJ_LOCAL_OPEN_RIICHI) &&
              !(r.yaku_mask & MJ_YAKU_RIICHI) && r.han == 11);
        tc.double_riichi = 1;
        t_eval(&r);
        check("local open double riichi 3han",
              (r.local_yaku_mask & MJ_LOCAL_OPEN_RIICHI) &&
              !(r.yaku_mask & MJ_YAKU_DOUBLE_RIICHI) && r.han == 12);
        tc.local_yaku_mask = 0;
        t_eval(&r);
        check("local open riichi off falls back to double riichi",
              r.local_yaku_mask == 0 &&
              (r.yaku_mask & MJ_YAKU_DOUBLE_RIICHI) && r.han == 11);

        /* 連開花: 連続槓2回以上の嶺上は2翻で嶺上置換 */
        t_reset("12345678912333", MJ_SUIT_MAN, 3, MJ_LOCAL_RENKAIHOU);
        tc.is_tsumo = 1; tc.rinshan = 1; tc.consecutive_kan = 2;
        t_eval(&r);
        check("local renkaihou replaces rinshan",
              (r.local_yaku_mask & MJ_LOCAL_RENKAIHOU) &&
              !(r.yaku_mask & MJ_YAKU_RINSHAN) && r.han == 12);
        tc.consecutive_kan = 1;
        t_eval(&r);
        check("local renkaihou needs 2 kan",
              !(r.local_yaku_mask & MJ_LOCAL_RENKAIHOU) &&
              (r.yaku_mask & MJ_YAKU_RINSHAN) && r.han == 11);

        /* 頭槓和・八連荘 */
        t_reset("12345678912333", MJ_SUIT_MAN, 3, MJ_LOCAL_TOUKANHOU);
        tc.is_tsumo = 1; tc.rinshan = 1; tc.first_turn_kan = 1;
        t_eval(&r);
        check("local toukanhou yakuman",
              (r.local_yaku_mask & MJ_LOCAL_TOUKANHOU) &&
              r.yakuman_count == 1);
        tc.tenhou = 1;
        t_eval(&r);
        check("local toukanhou does not combine with tenhou",
              !(r.local_yaku_mask & MJ_LOCAL_TOUKANHOU) &&
              (r.yaku_mask & MJ_YAKU_TENHOU) && r.yakuman_count == 1);
        t_reset("12345678912333", MJ_SUIT_MAN, 3, MJ_LOCAL_HACHIRENCHAN);
        tc.win_streak = 8;
        t_eval(&r);
        check("local hachirenchan at 8",
              (r.local_yaku_mask & MJ_LOCAL_HACHIRENCHAN) &&
              r.yakuman_count == 1);
        tc.win_streak = 7;
        t_eval(&r);
        check("local hachirenchan not at 7",
              !(r.local_yaku_mask & MJ_LOCAL_HACHIRENCHAN) &&
              r.yakuman_count == 0);

        /* 欠牌和: 辺張待ちで待ち牌3枚見え */
        t_reset("12345678912333", MJ_SUIT_MAN, 3, MJ_LOCAL_KEPPAIHOU);
        tc.keppai_visible = 3;
        t_eval(&r);
        check("local keppaihou penchan",
              (r.local_yaku_mask & MJ_LOCAL_KEPPAIHOU) && r.han == 10);
        tc.keppai_visible = 2;
        t_eval(&r);
        check("local keppaihou needs 3 visible",
              !(r.local_yaku_mask & MJ_LOCAL_KEPPAIHOU) && r.han == 9);

        /* 五心通貫: 123・46・789 の5嵌張 */
        t_reset("12233445556789", MJ_SUIT_MAN, 5, MJ_LOCAL_GOUSHIN);
        t_eval(&r);
        check("local goushin tsuukan",
              (r.local_yaku_mask & MJ_LOCAL_GOUSHIN) &&
              (r.yaku_mask & MJ_YAKU_IKKI) && r.han == 9);

        /* 推不倒: 筒七対子形でも成立、索では不成立 */
        t_reset("11223344558899", MJ_SUIT_PIN, 9, MJ_LOCAL_TOIPUTAO);
        t_eval(&r);
        check("local toiputao pin chiitoi",
              (r.local_yaku_mask & MJ_LOCAL_TOIPUTAO) && r.han == 9);
        tc.suit = MJ_SUIT_SOU;
        t_eval(&r);
        check("local toiputao sou rejects 1/7",
              !(r.local_yaku_mask & MJ_LOCAL_TOIPUTAO));

        /* 跳牌刻・筋牌刻・頂三刻 */
        t_reset("44466678955", MJ_SUIT_MAN, 5, MJ_LOCAL_CHOUPAIKOU);
        t_meld(0, MJ_MELD_PON, 2);
        t_eval(&r);
        check("local choupaikou",
              (r.local_yaku_mask & MJ_LOCAL_CHOUPAIKOU) && r.han == 7);
        t_reset("44477723455", MJ_SUIT_MAN, 5, MJ_LOCAL_SUJIPAIKOU);
        t_meld(0, MJ_MELD_PON, 1);
        t_eval(&r);
        check("local sujipaikou",
              (r.local_yaku_mask & MJ_LOCAL_SUJIPAIKOU) && r.han == 7);
        t_reset("55599923466", MJ_SUIT_MAN, 6, MJ_LOCAL_CHOUSANKOU);
        t_meld(0, MJ_MELD_PON, 1);
        t_eval(&r);
        check("local chousankou",
              (r.local_yaku_mask & MJ_LOCAL_CHOUSANKOU) && r.han == 7);

        /* 四連刻は三連刻と二重にしない */
        t_reset("22233344455566", MJ_SUIT_MAN, 6,
                MJ_LOCAL_SUURENKOU | MJ_LOCAL_SANRENKOU);
        t_eval(&r);
        check("local suurenko replaces sanrenkou",
              (r.local_yaku_mask & MJ_LOCAL_SUURENKOU) &&
              !(r.local_yaku_mask & MJ_LOCAL_SANRENKOU) &&
              r.yakuman_count >= 1);

        /* 一色四順は一色三順/二盃口と二重にしない */
        t_reset("23423423423455", MJ_SUIT_MAN, 5,
                MJ_LOCAL_ISSOKU_YONJUN | MJ_LOCAL_ISSOKU);
        t_eval(&r);
        check("local issoku yonjun yakuman",
              (r.local_yaku_mask & MJ_LOCAL_ISSOKU_YONJUN) &&
              !(r.local_yaku_mask & MJ_LOCAL_ISSOKU) &&
              !(r.yaku_mask & MJ_YAKU_RYANPEIKOU) &&
              r.yakuman_count == 1);

        /* 金門橋 */
        t_reset("12334556778955", MJ_SUIT_MAN, 5, MJ_LOCAL_KINMONKYOU);
        t_eval(&r);
        check("local kinmonkyou yakuman",
              (r.local_yaku_mask & MJ_LOCAL_KINMONKYOU) &&
              r.yakuman_count == 1);

        /* 百万石: ちょうど100も役満、槓子は4枚分で数える */
        t_reset("99988877766655", MJ_SUIT_MAN, 5, MJ_LOCAL_HYAKUMANGOKU);
        t_eval(&r);
        check("local hyakumangoku exactly 100",
              (r.local_yaku_mask & MJ_LOCAL_HYAKUMANGOKU) &&
              r.yakuman_count >= 1);
        /* 暗槓9999(36)+88877755566(72)=108。槓子を3枚で数えると99 */
        t_reset("88877755566", MJ_SUIT_MAN, 6, MJ_LOCAL_HYAKUMANGOKU);
        t_meld(0, MJ_MELD_KAN_CLOSED, 9);
        t_eval(&r);
        check("local hyakumangoku counts kan as 4 tiles",
              (r.local_yaku_mask & MJ_LOCAL_HYAKUMANGOKU) != 0);
        tc.suit = MJ_SUIT_PIN;
        t_eval(&r);
        check("local hyakumangoku man only",
              !(r.local_yaku_mask & MJ_LOCAL_HYAKUMANGOKU));

        /* 緑一色輪・純正緑一色・断紅和 (索は緑一色優先) */
        t_reset("22233366688855", MJ_SUIT_SOU, 5, MJ_LOCAL_RYUUIISOURIN);
        t_eval(&r);
        check("local ryuuiisourin yakuman",
              (r.local_yaku_mask & MJ_LOCAL_RYUUIISOURIN) &&
              !(r.yaku_mask & MJ_YAKU_RYUU) && r.yakuman_count >= 1);
        t_reset("22233344466688", MJ_SUIT_SOU, 8,
                MJ_LOCAL_JUNSEI_RYUU | MJ_LOCAL_TANFONHOU);
        t_eval(&r);
        check("local junsei ryuu double, no ryuu/tanfon double-count",
              (r.local_yaku_mask & MJ_LOCAL_JUNSEI_RYUU) &&
              !(r.yaku_mask & MJ_YAKU_RYUU) &&
              !(r.local_yaku_mask & MJ_LOCAL_TANFONHOU));
        tc.local_yaku_mask = MJ_LOCAL_TANFONHOU;
        t_eval(&r);
        check("local tanfonhou sou yields to ryuuisou",
              !(r.local_yaku_mask & MJ_LOCAL_TANFONHOU) &&
              (r.yaku_mask & MJ_YAKU_RYUU));

        /* 五筒開花・二索槍槓は嶺上/槍槓を置換 */
        t_reset("12345678912333", MJ_SUIT_PIN, 5, MJ_LOCAL_GOUPIN_KAIHOU);
        tc.is_tsumo = 1; tc.rinshan = 1;
        t_eval(&r);
        check("local goupin kaihou replaces rinshan",
              (r.local_yaku_mask & MJ_LOCAL_GOUPIN_KAIHOU) &&
              !(r.yaku_mask & MJ_YAKU_RINSHAN));
        t_reset("12345678912333", MJ_SUIT_SOU, 2, MJ_LOCAL_RYANSOU_CHANKAN);
        tc.chankan = 1;
        t_eval(&r);
        check("local ryansou chankan replaces chankan",
              (r.local_yaku_mask & MJ_LOCAL_RYANSOU_CHANKAN) &&
              !(r.yaku_mask & MJ_YAKU_CHANKAN));

        /* 金鶏独立は十二落抬と二重にしない */
        t_reset("11", MJ_SUIT_SOU, 1, MJ_LOCAL_KINKEI | MJ_LOCAL_SHIIN);
        t_meld(0, MJ_MELD_CHI, 1);
        t_meld(1, MJ_MELD_CHI, 4);
        t_meld(2, MJ_MELD_PON, 7);
        t_meld(3, MJ_MELD_PON, 8);
        t_eval(&r);
        check("local kinkei replaces shiin",
              (r.local_yaku_mask & MJ_LOCAL_KINKEI) &&
              !(r.local_yaku_mask & MJ_LOCAL_SHIIN) && r.han == 10);

        /* 数え役満 (13翻) */
        t_reset("12345678912333", MJ_SUIT_MAN, 3, MJ_LOCAL_TSUBAME);
        tc.riichi = 1; tc.double_riichi = 1; tc.ippatsu = 1;
        tc.tsubame_gaeshi = 1;
        t_eval(&r);
        check("kazoe yakuman 13 han",
              r.han == 13 && r.is_yakuman &&
              (r.yaku_mask & MJ_YAKU_KAZOE));

        /* 旧設定の削除済み減点役ビット (56..63) は無効 */
        check("removed minus bits masked out",
              MJ_LOCAL_COUNT == 56 &&
              (MJ_LOCAL_ALL & (0xFFULL << 56)) == 0 &&
              ((~0ULL & MJ_LOCAL_ALL) == MJ_LOCAL_ALL));

        /* ローカル役翻数表 (全56種の代表値) */
        check("local yaku han table additions",
              mj_local_yaku_han(MJ_LOCAL_OPEN_RIICHI, 1) == 2 &&
              mj_local_yaku_han(MJ_LOCAL_RENKAIHOU, 1) == 2 &&
              mj_local_yaku_han(MJ_LOCAL_KEPPAIHOU, 1) == 1 &&
              mj_local_yaku_han(MJ_LOCAL_TANFONHOU, 1) == 3 &&
              mj_local_yaku_han(MJ_LOCAL_TANFONHOU, 0) == 2 &&
              mj_local_yaku_han(MJ_LOCAL_SANSHOKU_TSUUKAN, 1) == 2 &&
              mj_local_yaku_han(MJ_LOCAL_SANSHOKU_TSUUKAN, 0) == 1 &&
              mj_local_yaku_han(MJ_LOCAL_CHINPEIKOU, 1) == 4 &&
              mj_local_yaku_han(MJ_LOCAL_KINKEI, 0) == 5 &&
              mj_local_yaku_han(MJ_LOCAL_SUURENKOU, 0) == 13 &&
              mj_local_yaku_han(MJ_LOCAL_JUNSEI_RYUU, 0) == 26 &&
              mj_local_yaku_han(MJ_LOCAL_SHICHISEI_WUKAO, 1) == 5 &&
              mj_local_yaku_is_yakuman(MJ_LOCAL_SUURENKOU) == 1 &&
              mj_local_yaku_is_yakuman(MJ_LOCAL_JUNSEI_RYUU) == 1 &&
              mj_local_yaku_is_yakuman(MJ_LOCAL_SHICHISEI_WUKAO) == 0);
    }

    /* ---------- 結果画面のはみ出し (役数最大級) ----------
     * 実対局で起こり得る状況に絞った総当たり (副露・暗槓込み、
     * 青天井+ローカル全ON) で役行数が最大だった和了:
     * 暗槓2222/3333/4444 + 77 + 888 (ロン8)、リーチ・一発・河底・
     * 燕返し・槓振り。役12種+ドラ行=13行。 */
    {
        MjHand hand;
        MjEvalContext ctx;
        MjResultPlateLayout lay;
        unsigned m;
        MjLocalMask lm;
        int rows = 0, n, ok;
        memset(&hand, 0, sizeof(hand));
        memset(&ctx, 0, sizeof(ctx));
        parse("77888", hand.counts);
        hand.meld_count = 3;
        hand.melds[0].kind = MJ_MELD_KAN_CLOSED; hand.melds[0].rank = 1;
        hand.melds[0].closed = 1;
        hand.melds[1].kind = MJ_MELD_KAN_CLOSED; hand.melds[1].rank = 2;
        hand.melds[1].closed = 1;
        hand.melds[2].kind = MJ_MELD_KAN_CLOSED; hand.melds[2].rank = 3;
        hand.melds[2].closed = 1;
        ctx.suit = MJ_SUIT_MAN; ctx.win_tile = 7;
        ctx.riichi = 1; ctx.ippatsu = 1; ctx.houtei = 1;
        ctx.tsubame_gaeshi = 1; ctx.kanburi = 1;
        ctx.aotenjou = 1; ctx.local_yaku_mask = MJ_LOCAL_ALL;
        ctx.dora_count = 3; ctx.uradora_count = 3; ctx.aka_count = 1;
        mj_evaluate(&hand, &ctx, &r);
        for (m = r.yaku_mask; m; m &= m - 1) rows++;
        for (lm = r.local_yaku_mask; lm; lm &= lm - 1) rows++;
        if (r.dora_count || r.uradora_count || r.aka_count) rows++;
        check("result max yaku rows == 13", r.is_win && rows == 13);
        check("result plate layout 13 rows fits",
              mj_result_plate_layout(rows, &lay) && lay.cols == 2 &&
              lay.rows_per_col == 7 &&
              lay.rows_per_col * lay.pitch <= 84.0f + 0.01f &&
              lay.scale * 31.0f <= lay.pitch &&
              lay.col_x[1] + lay.col_w <= 366.0f + 0.01f);
        /* 0〜32行 (将来の自作役追加含む) でも常に収まる */
        ok = 1;
        for (n = 0; n <= 32; n++) {
            if (!mj_result_plate_layout(n, &lay)) ok = 0;
            else if (lay.rows_per_col * lay.pitch > 84.01f) ok = 0;
            else if (lay.scale * 31.0f > lay.pitch + 0.01f) ok = 0;
            else if (lay.col_x[lay.cols - 1] + lay.col_w > 366.01f) ok = 0;
            else if (lay.cols == 2 && lay.rows_per_col * 2 < n) ok = 0;
        }
        check("result plate layout 0..32 rows always fits", ok);
        check("result plate layout rejects negative",
              mj_result_plate_layout(-1, &lay) == 0);
    }

    /* 副露の横向き牌: 中心回転後の占有矩形 (h x w) の左端が
     * スロット左端、底辺が縦向き牌の底辺 (y+h) に一致すること。
     * 対局 (w=13/15) と結果・流局 (w<=20、縮小あり) の全幅で確認 */
    {
        static const float widths[] = { 4.0f, 9.5f, 13.0f, 15.0f, 20.0f };
        int ok = 1;
        size_t wi;
        for (wi = 0; wi < sizeof(widths) / sizeof(widths[0]); wi++) {
            float w = widths[wi], h = w * 56.0f / 42.0f;
            float slot_x = 100.0f, y = 50.0f, ox, oy;
            float occ_left, occ_bottom;
            mj_sideways_tile_origin(slot_x, y, w, &ox, &oy);
            /* draw_tile_tex は (ox,oy,w,h) の中心で回転する */
            occ_left = ox + w / 2.0f - h / 2.0f;
            occ_bottom = oy + h / 2.0f + w / 2.0f;
            if (occ_left < slot_x - 0.01f || occ_left > slot_x + 0.01f)
                ok = 0;
            if (occ_bottom < y + h - 0.01f || occ_bottom > y + h + 0.01f)
                ok = 0;
        }
        check("sideways meld tile origin aligns left and bottom", ok);
    }

    /* 字牌: rank 9=東..15=中。字一色・役牌は simscore 委譲で判定する */
    {
        MjHand hand; MjEvalContext ctx;
        int waits[MJ_RANKS];
        /* 234 234 567 + 東東東 + 白白 (索子、ロン白):
           一盃口1+場風・東1+混一色3=5翻 */
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        parse("223344567", hand.counts);   /* 234 234 567 */
        hand.counts[9] = 3;    /* 東 */
        hand.counts[13] = 2;   /* 白 */
        ctx.suit = MJ_SUIT_SOU; ctx.win_tile = 13;
        ctx.is_dealer = 0; ctx.round_wind = 0; ctx.seat_wind = 1;
        check("honors honitsu+yakuhai 5han",
              mj_evaluate(&hand, &ctx, &r) && r.han == 5 &&
              r.yaku_name_count >= 2);
        /* 字牌だけの七対子は字一色 (役満) */
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        {
            int i;
            for (i = 9; i < MJ_RANKS; i++) hand.counts[i] = 2;
        }
        ctx.suit = MJ_SUIT_SOU; ctx.win_tile = 15;
        check("honors tsuuiisou chiitoi yakuman",
              mj_evaluate(&hand, &ctx, &r) && r.is_yakuman &&
              r.yakuman_count >= 1);
        /* シャンテン・待ち: 2345678 東東東 白 + 白待ち */
        memset(c, 0, sizeof(c));
        parse("234234567", c);
        c[9] = 3; c[13] = 1;
        check("honors shanten tenpai", mj_shanten(c, 0) == 0);
        check("honors waits haku",
              mj_waits(c, 0, waits) >= 1 && waits[13] == 1);
        /* 各種8枚: 同種6枚を含む字一色も和了判定できる
           (東x6 南x3 西x3 北x2、ロン北) */
        memset(&hand, 0, sizeof(hand)); memset(&ctx, 0, sizeof(ctx));
        hand.counts[9] = 6; hand.counts[10] = 3;
        hand.counts[11] = 3; hand.counts[12] = 2;
        ctx.suit = MJ_SUIT_SOU; ctx.win_tile = 12;
        ctx.max_copies = 8;
        check("honors x8 tsuuiisou with 6 same",
              mj_evaluate(&hand, &ctx, &r) && r.is_yakuman);
        /* 4枚上限では同種6枚は入力不正で和了にならない */
        ctx.max_copies = 4;
        check("honors x4 rejects 6 same",
              !mj_evaluate(&hand, &ctx, &r));
        /* 待ち: 東を4枚持つ単騎は4枚上限では待ちなし、8枚では待ち */
        memset(c, 0, sizeof(c));
        c[9] = 4; c[10] = 3; c[11] = 3; c[13] = 3;
        check("waits x4 excludes 4-held tanki",
              mj_waits(c, 0, waits) == 0);
        check("waits x8 includes 4-held tanki",
              mj_waits_ex(c, 0, 8, waits) == 1 && waits[9] == 1);
        check("remaining x8", mj_remaining_count_ex(c, 9, 8) == 4);
        /* 字牌は順子にならない: 東南西 + ... は面子にならない */
        memset(c, 0, sizeof(c));
        parse("234234567", c);
        c[9] = 1; c[10] = 1; c[11] = 1; c[13] = 1;
        check("honors no sequence", mj_shanten(c, 0) > 0);
    }

    printf("\n%d/%d passed\n", g_pass, g_run);
    return (g_pass == g_run) ? 0 : 1;
}
