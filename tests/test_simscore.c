/*
 * test_simscore.c - 点数シミュレーション core (core/simscore.c) の単体テスト
 * 牌表記: 数字+色 (m萬 p筒 s索 z字1-7=東南西北白發中)、0=赤5。
 */
#include <stdio.h>
#include <string.h>
#include "simscore.h"

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

static int tile_of(int digit, char suit)
{
    if (suit == 'z') return 26 + digit;         /* 1z=東(27) */
    if (digit == 0) digit = 5;                  /* 赤5 */
    return (suit == 'm' ? 0 : suit == 'p' ? 9 : 18) + digit - 1;
}

/* "234m55p" 形式を counts へ。赤5の枚数を返す */
static int parse_tiles(const char *s, int counts[SIM_TILE_TYPES])
{
    int aka = 0, digits[16], nd = 0, i;
    for (; *s; s++) {
        if (*s >= '0' && *s <= '9') {
            digits[nd++] = *s - '0';
        } else {
            for (i = 0; i < nd; i++) {
                counts[tile_of(digits[i], *s)]++;
                if (digits[i] == 0) aka++;
            }
            nd = 0;
        }
    }
    return aka;
}

static SimInput base_input(void)
{
    SimInput in;
    memset(&in, 0, sizeof(in));
    in.win_tile = -1;
    in.round_wind = 0;   /* 場風 東 */
    in.seat_wind = 1;    /* 自風 南 */
    return in;
}

static void set_hand(SimInput *in, const char *s)
{
    in->aka_count += parse_tiles(s, in->concealed);
}

static void set_win(SimInput *in, const char *s)
{
    int counts[SIM_TILE_TYPES];
    int t;
    memset(counts, 0, sizeof(counts));
    in->aka_count += parse_tiles(s, counts);
    for (t = 0; t < SIM_TILE_TYPES; t++)
        if (counts[t]) in->win_tile = t;
}

static void add_meld(SimInput *in, SimMeldKind kind, const char *s)
{
    int counts[SIM_TILE_TYPES];
    int t, first = -1;
    memset(counts, 0, sizeof(counts));
    in->aka_count += parse_tiles(s, counts);
    for (t = 0; t < SIM_TILE_TYPES; t++)
        if (counts[t] && first < 0) first = t;
    in->melds[in->meld_count].kind = kind;
    in->melds[in->meld_count].tile = first;
    in->meld_count++;
}

static void add_dora(SimInput *in, const char *s)
{
    int counts[SIM_TILE_TYPES];
    int t;
    memset(counts, 0, sizeof(counts));
    parse_tiles(s, counts);
    for (t = 0; t < SIM_TILE_TYPES; t++)
        while (counts[t]-- > 0)
            in->dora_ind[in->dora_ind_count++] = t;
}

static void add_ura(SimInput *in, const char *s)
{
    int counts[SIM_TILE_TYPES];
    int t;
    memset(counts, 0, sizeof(counts));
    parse_tiles(s, counts);
    for (t = 0; t < SIM_TILE_TYPES; t++)
        while (counts[t]-- > 0)
            in->ura_ind[in->ura_ind_count++] = t;
}

static int has_yaku(const SimResult *r, const char *name)
{
    int i;
    for (i = 0; i < r->yaku_count; i++)
        if (strcmp(r->yaku[i].name, name) == 0) return 1;
    return 0;
}

static int total_eq(MjPoints p, long long v)
{
    return mj_points_eq_ll(p, v);
}

/* ローカル役テスト用: マスク指定で門前ロン手牌を評価する */
static SimResult eval_mask(MjLocalMask mask, const char *hand,
                           const char *win, SimStatus *st)
{
    SimInput in = base_input();
    SimResult r;
    in.local_yaku_mask = mask;
    set_hand(&in, hand);
    set_win(&in, win);
    *st = sim_evaluate(&in, &r);
    return r;
}

static int yaku_han_of(const SimResult *r, const char *name)
{
    int i;
    for (i = 0; i < r->yaku_count; i++)
        if (strcmp(r->yaku[i].name, name) == 0) return r->yaku[i].han;
    return -999;
}

/* 青天井: 役一覧の合計+ドラ類 = aotenjou_han */
static int aotenjou_consistent(const SimResult *r)
{
    int i, sum = r->dora_count + r->ura_count + r->aka_count;
    for (i = 0; i < r->yaku_count; i++) sum += r->yaku[i].han;
    return sum == r->aotenjou_han;
}

int main(void)
{
    SimInput in;
    SimResult r;
    char buf[96];

    /* ドラ表示牌の循環 */
    CHECK(sim_dora_from_indicator(8) == 0);    /* 9萬 -> 1萬 */
    CHECK(sim_dora_from_indicator(30) == 27);  /* 北 -> 東 */
    CHECK(sim_dora_from_indicator(33) == 31);  /* 中 -> 白 */

    /* モック例: リーチ断ヤオ平和一盃口 ドラ3赤1 = 8翻30符 子ロン16000 */
    in = base_input();
    set_hand(&in, "234m234m340p55p67s");
    set_win(&in, "8s");
    in.riichi = 1;
    add_dora(&in, "4p");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(r.han == 8 && r.fu == 30);
    CHECK(has_yaku(&r, "平和") && has_yaku(&r, "一盃口"));
    CHECK(r.dora_count == 3 && r.aka_count == 1);
    CHECK(total_eq(r.normal.total, 16000));
    CHECK(strcmp(r.limit_name, "倍満") == 0);
    CHECK(r.aotenjou_han == 8);
    CHECK(total_eq(r.aotenjou.total, 122900)); /* 100点未満切り上げ */

    /* 本場・供託 */
    in.honba = 2;
    in.kyotaku = 1;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(total_eq(r.normal.ron, 16600));
    CHECK(total_eq(r.normal.total, 17600));

    /* 平和ツモ20符: 4翻20符 子ツモ 1300/2600 */
    in = base_input();
    set_hand(&in, "234m234m345p55p67s");
    set_win(&in, "8s");
    in.is_tsumo = 1;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(r.han == 4 && r.fu == 20);
    CHECK(total_eq(r.normal.tsumo_child, 1300));
    CHECK(total_eq(r.normal.tsumo_dealer, 2600));
    CHECK(total_eq(r.normal.total, 5200));

    /* 七対子25符 */
    in = base_input();
    set_hand(&in, "1122m3344p5566s7s");
    set_win(&in, "7s");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(r.han == 2 && r.fu == 25);
    CHECK(total_eq(r.normal.total, 1600));

    /* 七対子+断ヤオ 3翻25符 */
    in = base_input();
    set_hand(&in, "2233m4455p6677s8s");
    set_win(&in, "8s");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(r.han == 3 && r.fu == 25);
    CHECK(total_eq(r.normal.total, 3200));

    /* 二盃口は七対子より優先 (高点法) */
    in = base_input();
    set_hand(&in, "234234m567567p8p");
    set_win(&in, "8p");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "二盃口") && has_yaku(&r, "平和"));
    CHECK(r.han == 5 && r.fu == 30);   /* 678p678p+55p 解釈が高点 */
    CHECK(total_eq(r.normal.total, 8000));

    /* 役牌+混一色 (副露) */
    in = base_input();
    add_meld(&in, SIM_MELD_PON, "555z");
    set_hand(&in, "234m345m678m9m");
    set_win(&in, "9m");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "役牌・白") && has_yaku(&r, "混一色"));
    CHECK(r.han == 3 && r.fu == 30);
    CHECK(total_eq(r.normal.total, 3900));

    /* 三色同順 (副露) */
    in = base_input();
    add_meld(&in, SIM_MELD_CHI, "234m");
    set_hand(&in, "234p234s678s5s");
    set_win(&in, "5s");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "三色同順"));
    CHECK(r.han == 2 && r.fu == 30);
    CHECK(total_eq(r.normal.total, 2000));

    /* 三色同刻+三暗刻+断ヤオ */
    in = base_input();
    set_hand(&in, "222m222p222s345s5m");
    set_win(&in, "5m");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "三色同刻") && has_yaku(&r, "三暗刻"));
    CHECK(r.han == 5 && r.fu == 50);
    CHECK(total_eq(r.normal.total, 8000));

    /* 一気通貫 */
    in = base_input();
    set_hand(&in, "123456789m234p5p");
    set_win(&in, "5p");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "一気通貫"));
    CHECK(r.han == 2 && r.fu == 40);
    CHECK(total_eq(r.normal.total, 2600));

    /* 混全帯ヤオ (副露) + 場風 */
    in = base_input();
    add_meld(&in, SIM_MELD_CHI, "123m");
    set_hand(&in, "789p111z999s5z");
    set_win(&in, "5z");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "混全帯ヤオ") && has_yaku(&r, "場風・東"));
    CHECK(r.han == 2 && r.fu == 40);
    CHECK(total_eq(r.normal.total, 2600));

    /* 純全帯ヤオ (門前・多色でも成立) */
    in = base_input();
    set_hand(&in, "123m789m123p789p1s");
    set_win(&in, "1s");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "純全帯ヤオ"));
    CHECK(r.han == 3 && r.fu == 40);
    CHECK(total_eq(r.normal.total, 5200));

    /* 混老頭+七対子 */
    in = base_input();
    set_hand(&in, "11m99m11p99p11s99s1z");
    set_win(&in, "1z");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "混老頭") && has_yaku(&r, "七対子"));
    CHECK(r.han == 4 && r.fu == 25);
    CHECK(total_eq(r.normal.total, 6400));

    /* 小三元 */
    in = base_input();
    set_hand(&in, "555z666z7z234m345p");
    set_win(&in, "7z");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "小三元"));
    CHECK(r.han == 4 && r.fu == 50);
    CHECK(total_eq(r.normal.total, 8000));

    /* 連風牌 (場風=自風=東) */
    in = base_input();
    in.seat_wind = 0;
    set_hand(&in, "111z234m345p678s9s");
    set_win(&in, "9s");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "連風牌・東"));
    CHECK(r.han == 2 && r.fu == 40);
    CHECK(total_eq(r.normal.total, 2600));

    /* 三槓子 */
    in = base_input();
    add_meld(&in, SIM_MELD_KAN_CLOSED, "2222m");
    add_meld(&in, SIM_MELD_KAN_CLOSED, "3333p");
    add_meld(&in, SIM_MELD_KAN_CLOSED, "6666s");
    set_hand(&in, "345s5s");
    set_win(&in, "5s");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "三槓子"));
    CHECK(r.han == 5 && r.fu == 80); /* 三槓子2+三暗刻2+断ヤオ1 */
    CHECK(total_eq(r.normal.total, 8000));

    /* 国士無双 (単騎) */
    in = base_input();
    set_hand(&in, "11m9m19p19s123456z");
    set_win(&in, "7z");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(r.yakuman_count == 1);
    CHECK(total_eq(r.normal.total, 32000));

    /* 国士無双十三面待ち (ダブル) */
    in = base_input();
    set_hand(&in, "19m19p19s1234567z");
    set_win(&in, "1m");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "国士無双十三面待ち"));
    CHECK(r.yakuman_count == 2);
    CHECK(total_eq(r.normal.total, 64000));

    /* 大三元 (青天井では役牌も複合) */
    in = base_input();
    set_hand(&in, "555z666z777z234m5p");
    set_win(&in, "5p");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(r.yakuman_count == 1);
    CHECK(r.aotenjou_han == 18);   /* 13 + 役牌3 + 三暗刻2 */
    CHECK(r.fu == 60);

    /* 小四喜 */
    in = base_input();
    set_hand(&in, "111z222z333z4z234m");
    set_win(&in, "4z");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "小四喜") && r.yakuman_count == 1);

    /* 大四喜+字一色+四暗刻単騎 (5倍役満) */
    in = base_input();
    set_hand(&in, "111z222z333z444z5z");
    set_win(&in, "5z");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "大四喜") && has_yaku(&r, "字一色"));
    CHECK(r.yakuman_count == 5);
    CHECK(r.aotenjou_han == 71);   /* 65 + 対々和2 + 混老頭2 + 役牌2 */

    /* 四暗刻: シャンポンロンは三暗刻止まり、ツモは役満 */
    in = base_input();
    set_hand(&in, "222m333p444s55s88m");
    set_win(&in, "5s");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(r.yakuman_count == 0 && has_yaku(&r, "三暗刻"));
    CHECK(r.han == 5);
    in.is_tsumo = 1;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "四暗刻") && r.yakuman_count == 1);

    /* 純正九蓮宝燈 */
    in = base_input();
    set_hand(&in, "1112345678999m");
    set_win(&in, "5m");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "純正九蓮宝燈") && r.yakuman_count == 2);

    /* 九蓮宝燈 */
    in = base_input();
    set_hand(&in, "1111234567899m");
    set_win(&in, "9m");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "九蓮宝燈") && r.yakuman_count == 1);

    /* 大車輪 (ローカル役ONの時だけ付く) */
    in = base_input();
    set_hand(&in, "2233445566778p");
    set_win(&in, "8p");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(!has_yaku(&r, "大車輪") && r.yakuman_count == 0);
    in.local_yaku_mask = MJ_LOCAL_DAISHARIN;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "大車輪") && r.yakuman_count == 1);
    CHECK(r.aotenjou_han == 22);   /* 13 + 七対子2 + 断ヤオ1 + 清一色6 */

    /* 緑一色+四槓子+四暗刻単騎 青天井祭り例 (モック③) */
    in = base_input();
    add_meld(&in, SIM_MELD_KAN_CLOSED, "2222s");
    add_meld(&in, SIM_MELD_KAN_CLOSED, "3333s");
    add_meld(&in, SIM_MELD_KAN_CLOSED, "4444s");
    add_meld(&in, SIM_MELD_KAN_CLOSED, "6666s");
    set_hand(&in, "8s");
    set_win(&in, "8s");
    in.is_dealer = 1;
    in.is_tsumo = 1;
    in.riichi = 1;
    in.ippatsu = 1;
    in.rinshan = 1;
    add_dora(&in, "11557s");
    add_ura(&in, "11557s");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(r.yakuman_count == 4);
    CHECK(total_eq(r.normal.total, 192000));
    CHECK(r.dora_count == 18 && r.ura_count == 18);
    CHECK(r.aotenjou_han == 101 && r.fu == 90);
    mj_format_points(buf, sizeof(buf), r.aotenjou.total);
    CHECK(strcmp(buf, "5.48×10^33") == 0);

    /* 数え役満 (ドラ祭り) */
    in = base_input();
    set_hand(&in, "234m234m340p55p67s");
    set_win(&in, "8s");
    in.riichi = 1;
    add_dora(&in, "123m");
    add_ura(&in, "123m");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(r.kazoe == 1 && r.yakuman_count == 1);
    CHECK(total_eq(r.normal.total, 32000));
    CHECK(r.aotenjou_han == 17);

    /* 天和/地和 */
    in = base_input();
    set_hand(&in, "234m345p678s234s5s");
    set_win(&in, "5s");
    in.is_dealer = 1;
    in.is_tsumo = 1;
    in.tenhou = 1;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "天和") && r.yakuman_count == 1);
    in.is_dealer = 0;
    in.tenhou = 0;
    in.chiihou = 1;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "地和") && r.yakuman_count == 1);

    /* 状況役: ダブルリーチ+一発+海底 */
    in = base_input();
    set_hand(&in, "234m345p678s234s5s");
    set_win(&in, "5s");
    in.is_tsumo = 1;
    in.riichi = 2;
    in.ippatsu = 1;
    in.haitei = 1;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "ダブルリーチ") && has_yaku(&r, "一発") &&
          has_yaku(&r, "海底摸月"));
    CHECK(r.han == 6);   /* ダブル2+一発1+海底1+ツモ1+断ヤオ1 */

    /* 役なし */
    in = base_input();
    add_meld(&in, SIM_MELD_CHI, "234m");
    set_hand(&in, "345p678s999s5p");
    set_win(&in, "5p");
    CHECK(sim_evaluate(&in, &r) == SIM_NO_YAKU);

    /* 和了形でない / 枚数不足 */
    in = base_input();
    set_hand(&in, "123m456p789s1234z");
    set_win(&in, "5z");
    CHECK(sim_evaluate(&in, &r) == SIM_NOT_WIN);
    in = base_input();
    set_hand(&in, "234m345p");
    set_win(&in, "8s");
    CHECK(sim_evaluate(&in, &r) == SIM_NOT_WIN);

    /*
     * 回帰 (2026-12-23 本人報告): 字牌14枚
     * 「東東東南南南西西西北北北白白」を手牌へ全部入れようとすると
     * 手牌が「赤5萬 1萬1萬…」に壊れた。真因は和了牌未選択のまま
     * 手牌13枚へ14枚目を足せたこと (形の枚数だけ見ていた) で、
     * UI の手牌配列13枚分をあふれて隣の状態を書き潰していた。
     * 14枚目は和了牌として入れる形だけが正しい。
     */
    CHECK(sim_can_add_to_hand(12, 0, 0) == 1);
    CHECK(sim_can_add_to_hand(13, 0, 0) == 0);  /* 14枚目は手牌不可 */
    CHECK(sim_can_add_to_hand(13, 0, 1) == 0);
    CHECK(sim_can_add_to_hand(9, 1, 0) == 1);
    CHECK(sim_can_add_to_hand(10, 1, 0) == 0);  /* 副露1組なら手牌10まで */
    CHECK(sim_can_add_to_hand(0, 4, 0) == 1);
    CHECK(sim_can_add_to_hand(1, 4, 0) == 0);
    /* 回帰 (2026-12-23 本人報告): 14枚目が選択不可だった。
       手牌上限到達+和了牌未選択では次の1枚が和了牌になる */
    CHECK(sim_fourteenth_is_win(13, 0, 0) == 1);
    CHECK(sim_fourteenth_is_win(12, 0, 0) == 0);
    CHECK(sim_fourteenth_is_win(13, 0, 1) == 0);
    CHECK(sim_fourteenth_is_win(10, 1, 0) == 1);
    CHECK(sim_fourteenth_is_win(9, 1, 0) == 0);
    CHECK(sim_fourteenth_is_win(1, 4, 0) == 1);
    CHECK(sim_fourteenth_is_win(0, 4, 0) == 0);
    CHECK(sim_fourteenth_is_win(-1, 0, 0) == 0);
    /* 字牌手牌そのもの (手牌13枚+和了牌 白) は正しく評価できる */
    in = base_input();
    set_hand(&in, "1112223334445z");   /* 東東東南南南西西西北北北白 */
    set_win(&in, "5z");                /* 白 */
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "大四喜") && has_yaku(&r, "字一色"));
    CHECK(r.yakuman_count == 5);
    CHECK(strcmp(sim_tile_name(27), "東") == 0);
    CHECK(strcmp(sim_tile_name(31), "白") == 0);

    /* 回帰2 (2026-12-23 本人報告): 11122233344455m も同じ14枚目問題。
     * 手牌13枚 (1112223334445m) + 和了牌5m が正しい形で、
     * 四暗刻単騎+清一色 (対々和は青天井で複合)。 */
    in = base_input();
    set_hand(&in, "1112223334445m");
    set_win(&in, "5m");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "四暗刻単騎") && has_yaku(&r, "清一色"));
    CHECK(r.yakuman_count == 2);
    CHECK(total_eq(r.normal.total, 64000));   /* 子ダブル役満ロン */

    /* --- 総点検: パレット対応 (描画とタッチ判定の共用表) --- */
    {
        int tile, red, row, col;
        /* 萬筒索: 1-5,赤5,6-9 */
        for (row = 0; row < 3; row++) {
            static const int expect_tile[10] = {0,1,2,3,4,4,5,6,7,8};
            for (col = 0; col < 10; col++) {
                CHECK(sim_palette_tile(row, col, &tile, &red) == 1);
                CHECK(tile == row * 9 + expect_tile[col]);
                CHECK(red == (col == 5));
            }
        }
        /* 字牌: 東南西北白發中 の7列だけ */
        for (col = 0; col < 7; col++) {
            CHECK(sim_palette_tile(3, col, &tile, &red) == 1);
            CHECK(tile == 27 + col && red == 0);
        }
        CHECK(sim_palette_tile(3, 7, &tile, &red) == 0);
        CHECK(sim_palette_tile(4, 0, &tile, &red) == 0);
        CHECK(sim_palette_tile(0, 10, &tile, &red) == 0);
    }

    /* --- 総点検: スプライト番号 (tiles.t3x の並びと一致) --- */
    {
        int t;
        for (t = 0; t < 27; t++)
            CHECK(sim_tile_sprite_index(t, 0, 1) ==
                  (t / 9) * 10 + (t % 9) + 1);
        CHECK(sim_tile_sprite_index(4, 1, 1) == 0);    /* 赤5萬 m0 */
        CHECK(sim_tile_sprite_index(13, 1, 1) == 10);  /* 赤5筒 p0 */
        CHECK(sim_tile_sprite_index(22, 1, 1) == 20);  /* 赤5索 s0 */
        CHECK(sim_tile_sprite_index(0, 0, 0) == 30);   /* 裏 */
        for (t = 27; t < 34; t++)
            CHECK(sim_tile_sprite_index(t, 0, 1) == 31 + (t - 27));
    }

    /* --- 総点検: 理牌 (字牌・赤5) --- */
    {
        SimTile hand[13] = {
            {31,0},{27,0},{27,0},{30,0},{4,0},{4,1},{28,0},
            {29,0},{27,0},{31,0},{8,0},{0,0},{33,0}
        };
        static const int expect[13] =
            {0,4,4,8,27,27,27,28,29,30,31,31,33};
        int i;
        sim_sort_tiles(hand, 13);
        for (i = 0; i < 13; i++) CHECK(hand[i].tile == expect[i]);
        CHECK(hand[1].red == 1 && hand[2].red == 0);  /* 赤5が先 */
    }

    /* --- 総点検: 役・符・点数の代表例 --- */
    /* 平和ツモ 20符 / 平和ロン 30符 */
    in = base_input();
    set_hand(&in, "234m345p678s23s55s");
    set_win(&in, "4s");
    in.is_tsumo = 1;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "平和") && r.fu == 20 && r.han == 3);
    CHECK(total_eq(r.normal.total, 2700));  /* 子20符3翻ツモ 700/1300 */
    in.is_tsumo = 0;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(r.fu == 30 && r.han == 2);
    CHECK(total_eq(r.normal.total, 2000));  /* 子30符2翻ロン */
    /* 親ロン・本場・供託 */
    in.is_dealer = 1; in.honba = 2; in.kyotaku = 1;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(total_eq(r.normal.total, 2900 + 600 + 1000));
    /* 七対子 */
    in = base_input();
    set_hand(&in, "1122m3344p5566s7z");
    set_win(&in, "7z");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "七対子") && r.fu == 25 && r.han == 2);
    /* 国士無双十三面待ち */
    in = base_input();
    set_hand(&in, "19m19p19s1234567z");
    set_win(&in, "1z");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "国士無双十三面待ち") && r.yakuman_count == 2);
    /* 混一色 (副露で食い下がり) + 役牌 */
    in = base_input();
    add_meld(&in, SIM_MELD_PON, "555z");
    set_hand(&in, "234m345m678m9m");
    set_win(&in, "9m");
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "混一色") && has_yaku(&r, "役牌・白"));
    CHECK(r.han == 3);
    /* ドラ表示の循環: 北->東、中->白 */
    CHECK(sim_dora_from_indicator(30) == 27);
    CHECK(sim_dora_from_indicator(33) == 31);
    CHECK(sim_dora_from_indicator(8) == 0);
    /* 表示牌が手牌と通算5枚になる入力は不正 */
    in = base_input();
    set_hand(&in, "1111m234p345s67s");
    set_win(&in, "8s");
    add_dora(&in, "1m");
    CHECK(sim_evaluate(&in, &r) == SIM_INVALID);
    /* 天和とリーチ・海底は両立しない */
    in = base_input();
    set_hand(&in, "234m345p678s234s5s");
    set_win(&in, "5s");
    in.is_dealer = 1; in.is_tsumo = 1; in.tenhou = 1;
    in.riichi = 1; in.ippatsu = 1; in.haitei = 1;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "天和") && !has_yaku(&r, "リーチ") &&
          !has_yaku(&r, "海底摸月"));

    /* 同種5枚は不正 */
    in = base_input();
    set_hand(&in, "11111m234p345s67s");
    set_win(&in, "8s");
    CHECK(sim_evaluate(&in, &r) == SIM_INVALID);


    /* ---------- 境界漏れ硬化 (v1.18.2) ---------- */
    CHECK(sim_tile_sprite_index(-1, 0, 1) == 30);
    CHECK(sim_tile_sprite_index(34, 0, 1) == 30);
    CHECK(sim_tile_sprite_index(1000000, 1, 1) == 30);
    CHECK(sim_tile_sprite_index(0, 1, 1) != 0);  /* 1mに赤フラグは無効 */
    CHECK(sim_tile_sprite_index(4, 1, 1) == 0);  /* 赤5m */
    CHECK(sim_tile_sprite_index(27, 0, 0) == 30);
    in = base_input();
    set_hand(&in, "234m345p678s234s5s");
    set_win(&in, "5s");
    CHECK(sim_evaluate(&in, NULL) == SIM_INVALID);
    CHECK(sim_evaluate(NULL, &r) == SIM_INVALID);
    in.concealed[0] = 1000000;
    CHECK(sim_evaluate(&in, &r) == SIM_INVALID);
    in = base_input();
    set_hand(&in, "234m345p678s234s5s");
    set_win(&in, "5s");
    in.meld_count = 99;
    CHECK(sim_evaluate(&in, &r) == SIM_INVALID);
    in.meld_count = 0;
    in.dora_ind_count = 99;
    CHECK(sim_evaluate(&in, &r) == SIM_INVALID);

    /* ---------- Neonレビュー指摘の回帰 (v1.18.4) ---------- */
    /* 副露・暗槓の追加で手牌上限13-3*副露を破らない */
    CHECK(sim_can_add_meld(10, 0) == 1);
    CHECK(sim_can_add_meld(11, 0) == 0);  /* 手牌11+副露1組は和了牌が入らない */
    CHECK(sim_can_add_meld(7, 1) == 1);
    CHECK(sim_can_add_meld(8, 1) == 0);
    CHECK(sim_can_add_meld(1, 3) == 1);
    CHECK(sim_can_add_meld(0, 4) == 0);
    CHECK(sim_can_add_meld(-1, 0) == 0);
    CHECK(sim_can_add_meld(14, 0) == 0);

    /* 暗槓ありでは天和・地和は成立しない */
    in = base_input();
    add_meld(&in, SIM_MELD_KAN_CLOSED, "2222m");
    set_hand(&in, "345p678s234s5s");
    set_win(&in, "5s");
    in.is_dealer = 1; in.is_tsumo = 1; in.tenhou = 1;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(!has_yaku(&r, "天和") && r.yakuman_count == 0);
    in.is_dealer = 0; in.tenhou = 0; in.chiihou = 1;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(!has_yaku(&r, "地和") && r.yakuman_count == 0);

    /* 天和では裏ドラを数えない */
    in = base_input();
    set_hand(&in, "234m345p678s234s5s");
    set_win(&in, "5s");
    in.is_dealer = 1; in.is_tsumo = 1; in.tenhou = 1; in.riichi = 1;
    add_ura(&in, "1m");   /* 裏ドラは2萬 (手牌に1枚) */
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "天和") && r.ura_count == 0);

    /* カンなしでは嶺上開花は成立しない (平和ツモでも) */
    in = base_input();
    set_hand(&in, "234m345p678s234s5s");
    set_win(&in, "5s");
    in.is_tsumo = 1; in.rinshan = 1;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(!has_yaku(&r, "嶺上開花"));
    /* カンありなら嶺上開花。一発とは複合する (SPEC祭り例) */
    in = base_input();
    add_meld(&in, SIM_MELD_KAN_CLOSED, "2222m");
    set_hand(&in, "345p678s234s5s");
    set_win(&in, "5s");
    in.is_tsumo = 1; in.rinshan = 1; in.riichi = 1; in.ippatsu = 1;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "嶺上開花") && has_yaku(&r, "一発"));

    /* 河底撈魚と槍槓は両立しない */
    in = base_input();
    set_hand(&in, "234m345p678s234s5s");
    set_win(&in, "5s");
    in.houtei = 1; in.chankan = 1;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(has_yaku(&r, "槍槓") && !has_yaku(&r, "河底撈魚"));

    /* 暗槓ありのダブルリーチは通常のリーチに落ちる */
    in = base_input();
    add_meld(&in, SIM_MELD_KAN_CLOSED, "2222m");
    set_hand(&in, "345p678s234s5s");
    set_win(&in, "5s");
    in.riichi = 2;
    CHECK(sim_evaluate(&in, &r) == SIM_OK);
    CHECK(!has_yaku(&r, "ダブルリーチ") && has_yaku(&r, "リーチ"));

    /* ---------- 追加ローカル役 (LOCAL-YAKU-CANDIDATES.md) ---------- */
    {
        SimStatus st;
        /* オープンリーチ2翻/オープンダブル3翻 (リーチ置換) */
        in = base_input();
        set_hand(&in, "234m345p678s234s5s"); set_win(&in, "5s");
        in.riichi = 1; in.open_riichi = 1;
        in.local_yaku_mask = MJ_LOCAL_OPEN_RIICHI;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(has_yaku(&r, "オープンリーチ") && !has_yaku(&r, "リーチ"));
        CHECK(r.han == 3);   /* オープン2+断ヤオ1 */
        in.riichi = 2;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(has_yaku(&r, "オープンダブルリーチ") && r.han == 4);

        /* 連開花2翻 (嶺上置換) / 頭槓和役満 */
        in = base_input();
        add_meld(&in, SIM_MELD_KAN_CLOSED, "2222m");
        set_hand(&in, "345p678s234s5s"); set_win(&in, "5s");
        in.is_tsumo = 1; in.rinshan = 1; in.consecutive_kan = 2;
        in.local_yaku_mask = MJ_LOCAL_RENKAIHOU;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(has_yaku(&r, "連開花") && !has_yaku(&r, "嶺上開花"));
        in.consecutive_kan = 1; in.first_turn_kan = 1;
        in.local_yaku_mask = MJ_LOCAL_TOUKANHOU;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(has_yaku(&r, "頭槓和") && r.yakuman_count == 1);

        /* 八連荘: win_streak>=8 で役満 */
        in = base_input();
        set_hand(&in, "234m345p678s234s5s"); set_win(&in, "5s");
        in.win_streak = 8;
        in.local_yaku_mask = MJ_LOCAL_HACHIRENCHAN;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(has_yaku(&r, "八連荘") && r.yakuman_count == 1);
        in.win_streak = 7;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(!has_yaku(&r, "八連荘") && r.yakuman_count == 0);

        /* 欠牌和: 辺張待ち+見え3枚で1翻、2枚では付かない */
        in = base_input();
        set_hand(&in, "12m345p678s234s55s"); set_win(&in, "3m");
        in.keppai_visible = 3;
        in.local_yaku_mask = MJ_LOCAL_KEPPAIHOU;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(has_yaku(&r, "欠牌和") && r.han == 1);
        in.keppai_visible = 2;
        CHECK(sim_evaluate(&in, &r) == SIM_NO_YAKU);
        /* 七対子でも欠牌和 (単騎扱い) */
        in = base_input();
        set_hand(&in, "1122m3344p5566s7s"); set_win(&in, "7s");
        in.keppai_visible = 3;
        in.local_yaku_mask = MJ_LOCAL_KEPPAIHOU;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(has_yaku(&r, "欠牌和"));

        /* 五心通貫: 一気通貫+5嵌張 */
        r = eval_mask(MJ_LOCAL_GOUSHIN, "123m46m789m234p55p", "5m", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "五心通貫") &&
              has_yaku(&r, "一気通貫") && r.han == 3);

        /* 推不倒 (通常形・七対子) */
        r = eval_mask(MJ_LOCAL_TOIPUTAO, "234p345p888p999p5p", "5p", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "推不倒") && r.han == 7);
        r = eval_mask(MJ_LOCAL_TOIPUTAO, "1122334455889p", "9p", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "推不倒") &&
              has_yaku(&r, "七対子"));

        /* 跳牌刻・筋牌刻・頂三刻 */
        r = eval_mask(MJ_LOCAL_CHOUPAIKOU, "333555777m234p5p", "5p", &st);
        CHECK(st == SIM_OK && yaku_han_of(&r, "跳牌刻") == 2);
        r = eval_mask(MJ_LOCAL_SUJIPAIKOU, "111444777m234p5p", "5p", &st);
        CHECK(st == SIM_OK && yaku_han_of(&r, "筋牌刻") == 2);
        r = eval_mask(MJ_LOCAL_CHOUSANKOU, "111555999m234p5p", "5p", &st);
        CHECK(st == SIM_OK && yaku_han_of(&r, "頂三刻") == 2);

        /* 四連刻役満 (三連刻と二重なし) */
        r = eval_mask(MJ_LOCAL_SUURENKOU | MJ_LOCAL_SANRENKOU,
                      "1112223334445m", "5m", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "四連刻") &&
              !has_yaku(&r, "三連刻") && r.yakuman_count >= 1);

        /* 一色四順役満・門前 (一色三順/二盃口と二重なし) */
        r = eval_mask(MJ_LOCAL_ISSOKU_YONJUN | MJ_LOCAL_ISSOKU,
                      "2342342342345m", "5m", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "一色四順") &&
              !has_yaku(&r, "一色三順") && !has_yaku(&r, "二盃口") &&
              r.yakuman_count == 1);

        /* 金門橋役満 */
        r = eval_mask(MJ_LOCAL_KINMONKYOU, "1233455677895m", "5m", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "金門橋") &&
              r.yakuman_count == 1);

        /* 百万石役満 (萬清一色・合計100) */
        r = eval_mask(MJ_LOCAL_HYAKUMANGOKU, "6667778889995m", "5m", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "百万石") &&
              r.yakuman_count >= 1);

        /* 緑一色輪役満 (五索雀頭+緑牌、通常形・七対子) */
        r = eval_mask(MJ_LOCAL_RYUUIISOURIN, "2223334446665s", "5s", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "緑一色輪"));
        r = eval_mask(MJ_LOCAL_RYUUIISOURIN, "22334466885s66z", "5s", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "緑一色輪") &&
              has_yaku(&r, "七対子"));

        /* 純正緑一色ダブル (發なし、通常緑一色と二重なし) */
        r = eval_mask(MJ_LOCAL_JUNSEI_RYUU, "2223334446668s", "8s", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "純正緑一色") &&
              !has_yaku(&r, "緑一色"));
        r = eval_mask(0, "2223334446668s", "8s", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "緑一色"));

        /* 断紅和 門前3翻/鳴き2翻 (七対子でも成立) */
        r = eval_mask(MJ_LOCAL_TANFONHOU, "234s222444888p5z", "5z", &st);
        CHECK(st == SIM_OK && yaku_han_of(&r, "断紅和") == 3);
        in = base_input();
        add_meld(&in, SIM_MELD_PON, "222p");
        set_hand(&in, "444888p111z5z"); set_win(&in, "5z");
        in.local_yaku_mask = MJ_LOCAL_TANFONHOU;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(yaku_han_of(&r, "断紅和") == 2);
        r = eval_mask(MJ_LOCAL_TANFONHOU, "224488p1122334z", "4z", &st);
        CHECK(st == SIM_OK && yaku_han_of(&r, "断紅和") == 3 &&
              r.han == 8);   /* 七対子2+断紅和3+混一色3 */
        /* 断紅和+黒一色七対子: 役満優先、青天井は一覧合計と一致 */
        r = eval_mask(MJ_LOCAL_TANFONHOU | MJ_LOCAL_KUROISSHOKU,
                      "224488p1122334z", "4z", &st);
        CHECK(st == SIM_OK && r.yakuman_count == 1 &&
              aotenjou_consistent(&r));

        /* 五筒開花5翻 (嶺上置換) */
        in = base_input();
        add_meld(&in, SIM_MELD_KAN_CLOSED, "2222m");
        set_hand(&in, "34p678s234s55s"); set_win(&in, "5p");
        in.is_tsumo = 1; in.rinshan = 1;
        in.local_yaku_mask = MJ_LOCAL_GOUPIN_KAIHOU;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(yaku_han_of(&r, "五筒開花") == 5 &&
              !has_yaku(&r, "嶺上開花"));

        /* 二索槍槓5翻 (槍槓置換) */
        in = base_input();
        set_hand(&in, "234m345p678p34s55s"); set_win(&in, "2s");
        in.chankan = 1;
        in.local_yaku_mask = MJ_LOCAL_RYANSOU_CHANKAN;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(yaku_han_of(&r, "二索槍槓") == 5 && !has_yaku(&r, "槍槓"));

        /* 金鶏独立5翻 (一索裸単騎、十二落抬と二重なし) */
        in = base_input();
        add_meld(&in, SIM_MELD_CHI, "234m");
        add_meld(&in, SIM_MELD_CHI, "345p");
        add_meld(&in, SIM_MELD_CHI, "678s");
        add_meld(&in, SIM_MELD_PON, "999m");
        set_hand(&in, "1s"); set_win(&in, "1s");
        in.local_yaku_mask = MJ_LOCAL_KINKEI | MJ_LOCAL_SHIIN;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(yaku_han_of(&r, "金鶏独立") == 5 &&
              !has_yaku(&r, "十二落抬"));

        /* --- simのみ役 --- */
        /* 独釣寒江雪5翻 (白裸単騎) */
        in = base_input();
        add_meld(&in, SIM_MELD_CHI, "234m");
        add_meld(&in, SIM_MELD_CHI, "345p");
        add_meld(&in, SIM_MELD_CHI, "678s");
        add_meld(&in, SIM_MELD_PON, "999m");
        set_hand(&in, "5z"); set_win(&in, "5z");
        in.local_yaku_mask = MJ_LOCAL_DOKUCHOU | MJ_LOCAL_SHIIN;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(yaku_han_of(&r, "独釣寒江雪") == 5 &&
              !has_yaku(&r, "十二落抬"));

        /* 三色通貫 門前2翻/鳴き1翻 */
        r = eval_mask(MJ_LOCAL_SANSHOKU_TSUUKAN,
                      "123m456p789s234s5s", "5s", &st);
        CHECK(st == SIM_OK && yaku_han_of(&r, "三色通貫") == 2);
        in = base_input();
        add_meld(&in, SIM_MELD_CHI, "123m");
        set_hand(&in, "456p789s234s5s"); set_win(&in, "5s");
        in.local_yaku_mask = MJ_LOCAL_SANSHOKU_TSUUKAN;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(yaku_han_of(&r, "三色通貫") == 1);

        /* 三色連刻2翻 */
        r = eval_mask(MJ_LOCAL_SANSHOKU_RENKOU,
                      "111m222p333s234s5s", "5s", &st);
        CHECK(st == SIM_OK && yaku_han_of(&r, "三色連刻") == 2);

        /* 鏡同和2翻 */
        r = eval_mask(MJ_LOCAL_KYOUDONHOU, "234789p234789s5m", "5m", &st);
        CHECK(st == SIM_OK && yaku_han_of(&r, "鏡同和") == 2);

        /* 二同刻2翻 */
        in = base_input();
        add_meld(&in, SIM_MELD_PON, "222p");
        set_hand(&in, "555p222555s6m"); set_win(&in, "6m");
        in.local_yaku_mask = MJ_LOCAL_RYAN_DOUKOU;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(yaku_han_of(&r, "二同刻") == 2);

        /* 清盃口4翻 (二盃口置換) */
        r = eval_mask(MJ_LOCAL_CHINPEIKOU, "345345m345345p5s", "5s", &st);
        CHECK(st == SIM_OK && yaku_han_of(&r, "清盃口") == 4 &&
              !has_yaku(&r, "二盃口") && r.han == 5);
        r = eval_mask(0, "345345m345345p5s", "5s", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "二盃口") && r.han == 4);

        /* 赤ドラ三色2翻 (通常形・七対子) */
        in = base_input();
        set_hand(&in, "340m340p340s234s5p"); set_win(&in, "5p");
        in.aka_suits_mask = 7;
        in.local_yaku_mask = MJ_LOCAL_AKA_SANSHOKU;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(yaku_han_of(&r, "赤ドラ三色") == 2 && r.aka_count == 3);
        in = base_input();
        set_hand(&in, "5511m5522p5533s4m"); set_win(&in, "4m");
        in.aka_count = 3; in.aka_suits_mask = 7;
        in.local_yaku_mask = MJ_LOCAL_AKA_SANSHOKU;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(has_yaku(&r, "赤ドラ三色") && has_yaku(&r, "七対子"));

        /* 三元七対子+1 / 四喜七対子+1 */
        r = eval_mask(MJ_LOCAL_SANGEN_CHIITOI,
                      "1122m334p556677z", "4p", &st);
        CHECK(st == SIM_OK && yaku_han_of(&r, "三元七対子") == 1 &&
              r.han == 3);
        r = eval_mask(MJ_LOCAL_SUUSHI_CHIITOI,
                      "2233m44p1122334z", "4z", &st);
        CHECK(st == SIM_OK && yaku_han_of(&r, "四喜七対子") == 1 &&
              r.han == 3);

        /* 紅孔雀役満 */
        in = base_input();
        add_meld(&in, SIM_MELD_PON, "111s");
        set_hand(&in, "555777999s7z"); set_win(&in, "7z");
        in.local_yaku_mask = MJ_LOCAL_BENIKUJAKU;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(has_yaku(&r, "紅孔雀") && r.yakuman_count == 1);

        /* 紅一点役満 (通常形・七対子) */
        r = eval_mask(MJ_LOCAL_KOUITTEN, "222333444666s7z", "7z", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "紅一点"));
        r = eval_mask(MJ_LOCAL_KOUITTEN, "2233446688s667z", "7z", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "紅一点") &&
              has_yaku(&r, "七対子"));

        /* 黒一色役満 (通常形・七対子) */
        r = eval_mask(MJ_LOCAL_KUROISSHOKU, "222444888p1112z", "2z", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "黒一色"));
        r = eval_mask(MJ_LOCAL_KUROISSHOKU, "224488p1122334z", "4z", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "黒一色") &&
              r.yakuman_count == 1);

        /* 東北新幹線役満・門前のみ */
        r = eval_mask(MJ_LOCAL_TOUHOKU_SHINKANSEN,
                      "123456789s1114z", "4z", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "東北新幹線") &&
              r.yakuman_count == 1);
        in = base_input();
        add_meld(&in, SIM_MELD_CHI, "123s");
        set_hand(&in, "456789s1114z"); set_win(&in, "4z");
        in.local_yaku_mask = MJ_LOCAL_TOUHOKU_SHINKANSEN;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(!has_yaku(&r, "東北新幹線"));

        /* 東北自動車道役満 */
        r = eval_mask(MJ_LOCAL_TOUHOKU_JIDOUSHADOU,
                      "222444666p1114z", "4z", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "東北自動車道") &&
              r.yakuman_count >= 1);

        /* 花鳥風月役満 / 風花雪月役満 */
        r = eval_mask(MJ_LOCAL_KACHOU_FUUGETSU,
                      "555p111s111z111p5m", "5m", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "花鳥風月") &&
              r.yakuman_count >= 1);
        r = eval_mask(MJ_LOCAL_FUUKA_SETSUGETSU,
                      "111z555p555z111p5m", "5m", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "風花雪月") &&
              r.yakuman_count >= 1);

        /* 青ノ洞門役満 */
        r = eval_mask(MJ_LOCAL_AONODOMON, "222444888p6661z", "1z", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "青ノ洞門") &&
              r.yakuman_count >= 1);

        /* 南北戦争役満 (特殊形) */
        r = eval_mask(MJ_LOCAL_NANBOKU_SENSOU,
                      "222444z1115668m", "8m", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "南北戦争") &&
              r.yakuman_count == 1);
        r = eval_mask(0, "222444z1115668m", "8m", &st);
        CHECK(st == SIM_NOT_WIN);

        /* 十三不塔役満 (特殊形) */
        r = eval_mask(MJ_LOCAL_SHISANPUTA, "159m159p15s12345z", "1z", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "十三不塔") &&
              r.yakuman_count == 1);
        r = eval_mask(0, "159m159p15s12345z", "1z", &st);
        CHECK(st == SIM_NOT_WIN);

        /* 十三無靠役満 (特殊形) */
        r = eval_mask(MJ_LOCAL_SHISANWUKAO, "159m159p15s12345z", "6z", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "十三無靠") &&
              r.yakuman_count == 1);

        /* 七星無靠5翻 (特殊形)。十三無靠と両方有効なら役満優先 */
        r = eval_mask(MJ_LOCAL_SHICHISEI_WUKAO,
                      "159m159p1s123456z", "7z", &st);
        CHECK(st == SIM_OK && yaku_han_of(&r, "七星無靠") == 5 &&
              r.han == 5 && total_eq(r.normal.total, 8000));
        r = eval_mask(MJ_LOCAL_SHICHISEI_WUKAO | MJ_LOCAL_SHISANWUKAO,
                      "159m159p1s123456z", "7z", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "十三無靠") &&
              r.yakuman_count == 1);

        /* 双竜争珠5翻 (鏡同和と二重なし) */
        r = eval_mask(MJ_LOCAL_SOURYUU | MJ_LOCAL_KYOUDONHOU,
                      "234678m234678s5p", "5p", &st);
        CHECK(st == SIM_OK && yaku_han_of(&r, "双竜争珠") == 5 &&
              !has_yaku(&r, "鏡同和"));

        /* --- 減点役 M1-M8 --- */
        /* M1 中張偏重: 清一色+断ヤオで-1 */
        r = eval_mask(MJ_LOCAL_MINUS_CHUCHOU,
                      "2342343453456m", "6m", &st);
        CHECK(st == SIM_OK && yaku_han_of(&r, "中張偏重") == -1 &&
              r.han == 10 && aotenjou_consistent(&r));
        r = eval_mask(0, "2342343453456m", "6m", &st);
        CHECK(st == SIM_OK && r.han == 11);

        /* M2 三副露: 副露3面子で-1、十二落抬では無効 */
        in = base_input();
        add_meld(&in, SIM_MELD_CHI, "234m");
        add_meld(&in, SIM_MELD_CHI, "345p");
        add_meld(&in, SIM_MELD_PON, "555z");
        set_hand(&in, "234s5s"); set_win(&in, "5s");
        add_dora(&in, "4s");
        in.local_yaku_mask = MJ_LOCAL_MINUS_SANFURO;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(yaku_han_of(&r, "三副露") == -1 && r.han == 2);
        in = base_input();
        add_meld(&in, SIM_MELD_CHI, "234m");
        add_meld(&in, SIM_MELD_CHI, "345p");
        add_meld(&in, SIM_MELD_PON, "555z");
        add_meld(&in, SIM_MELD_CHI, "678s");
        set_hand(&in, "5s"); set_win(&in, "5s");
        in.local_yaku_mask = MJ_LOCAL_SHIIN | MJ_LOCAL_MINUS_SANFURO;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(has_yaku(&r, "十二落抬") && !has_yaku(&r, "三副露"));

        /* M3 単騎地獄: 見え2枚で-1、3枚では欠牌和が優先 */
        in = base_input();
        set_hand(&in, "234m345p678s234s5s"); set_win(&in, "5s");
        in.keppai_visible = 2;
        in.local_yaku_mask = MJ_LOCAL_MINUS_TANKI_JIGOKU |
                             MJ_LOCAL_KEPPAIHOU;
        CHECK(sim_evaluate(&in, &r) == SIM_NO_YAKU);
        CHECK(has_yaku(&r, "単騎地獄") && !has_yaku(&r, "欠牌和"));
        in.keppai_visible = 3;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(has_yaku(&r, "欠牌和") && !has_yaku(&r, "単騎地獄") &&
              r.han == 2);
        /* 七対子でも単騎地獄 */
        in = base_input();
        set_hand(&in, "1122m3344p5566s7s"); set_win(&in, "7s");
        in.keppai_visible = 2;
        in.local_yaku_mask = MJ_LOCAL_MINUS_TANKI_JIGOKU;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(has_yaku(&r, "単騎地獄") && r.han == 1);

        /* M4 平和崩れ: 全順子で平和でないと-1、平和なら付かない */
        in = base_input();
        set_hand(&in, "234m345p678s24s55s"); set_win(&in, "3s");
        add_dora(&in, "2s");
        in.local_yaku_mask = MJ_LOCAL_MINUS_PINFU_KUZURE;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(yaku_han_of(&r, "平和崩れ") == -1 && r.han == 1);
        r = eval_mask(MJ_LOCAL_MINUS_PINFU_KUZURE,
                      "234m345p678s23s55s", "4s", &st);
        CHECK(st == SIM_OK && has_yaku(&r, "平和") &&
              !has_yaku(&r, "平和崩れ"));

        /* M5 闇聴: 門前非リーチロンで-1、ツモでは付かない */
        in = base_input();
        set_hand(&in, "234m345p678s234s5s"); set_win(&in, "5s");
        add_dora(&in, "4s");
        in.local_yaku_mask = MJ_LOCAL_MINUS_ANCHAN;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(yaku_han_of(&r, "闇聴") == -1 && r.han == 2);
        in.is_tsumo = 1;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(!has_yaku(&r, "闇聴"));

        /* M6 小石高: 清一色で数字合計35以下 (この手は合計35) */
        r = eval_mask(MJ_LOCAL_MINUS_KOISHI,
                      "1112223332344m", "4m", &st);
        CHECK(st == SIM_OK && yaku_han_of(&r, "小石高") == -1 &&
              r.han == 7);   /* 清一色6+三暗刻2-1 */

        /* M7 素手: ドラなしで-1、合計0翻は役なし */
        r = eval_mask(MJ_LOCAL_MINUS_SUDE,
                      "234m345p678s234s5s", "5s", &st);
        CHECK(st == SIM_NO_YAKU && has_yaku(&r, "素手") &&
              r.aotenjou_han == 0);
        in = base_input();
        set_hand(&in, "234m345p678s234s5s"); set_win(&in, "5s");
        add_dora(&in, "4s");
        in.local_yaku_mask = MJ_LOCAL_MINUS_SUDE;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(!has_yaku(&r, "素手") && r.han == 3);

        /* M8 鳴き一盃口: 鳴きで同順子2組-1、一色三順では無効 */
        in = base_input();
        add_meld(&in, SIM_MELD_CHI, "234m");
        set_hand(&in, "234m345p678s5s"); set_win(&in, "5s");
        add_dora(&in, "4s");
        in.local_yaku_mask = MJ_LOCAL_MINUS_NAKI_IIPEIKOU;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(yaku_han_of(&r, "鳴き一盃口") == -1 && r.han == 2);
        in = base_input();
        add_meld(&in, SIM_MELD_CHI, "234m");
        set_hand(&in, "234234m345p5p"); set_win(&in, "5p");
        in.local_yaku_mask = MJ_LOCAL_ISSOKU |
                             MJ_LOCAL_MINUS_NAKI_IIPEIKOU;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(has_yaku(&r, "一色三順") && !has_yaku(&r, "鳴き一盃口"));

        /* 減点は役満では無効 */
        r = eval_mask(MJ_LOCAL_MINUS_CHUCHOU | MJ_LOCAL_MINUS_SANFURO |
                      MJ_LOCAL_MINUS_TANKI_JIGOKU |
                      MJ_LOCAL_MINUS_PINFU_KUZURE | MJ_LOCAL_MINUS_ANCHAN |
                      MJ_LOCAL_MINUS_KOISHI | MJ_LOCAL_MINUS_SUDE |
                      MJ_LOCAL_MINUS_NAKI_IIPEIKOU,
                      "1112223334445m", "5m", &st);
        CHECK(st == SIM_OK && r.yakuman_count >= 1 &&
              !has_yaku(&r, "素手") && !has_yaku(&r, "闇聴") &&
              aotenjou_consistent(&r));

        /* 減点で数え役満が三倍満へ格下げ */
        in = base_input();
        set_hand(&in, "2342343453456m"); set_win(&in, "6m");
        add_dora(&in, "5m");   /* ドラ6萬x2、一般役11翻と合わせて13翻 */
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(r.han == 13 && r.kazoe == 1);
        in.local_yaku_mask = MJ_LOCAL_MINUS_ANCHAN;
        CHECK(sim_evaluate(&in, &r) == SIM_OK);
        CHECK(r.han == 12 && r.kazoe == 0 &&
              strcmp(r.limit_name, "三倍満") == 0 &&
              aotenjou_consistent(&r));

        /* 新入力の範囲検証 */
        in = base_input();
        set_hand(&in, "234m345p678s234s5s"); set_win(&in, "5s");
        in.aka_suits_mask = 8;
        CHECK(sim_evaluate(&in, &r) == SIM_INVALID);
        in.aka_suits_mask = 0; in.keppai_visible = 5;
        CHECK(sim_evaluate(&in, &r) == SIM_INVALID);
    }

    printf("simscore: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
