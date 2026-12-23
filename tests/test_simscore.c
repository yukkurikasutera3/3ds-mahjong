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

    printf("simscore: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
