/*
 * test_custom_yaku.c - 自作ローカル役 (core/custom_yaku.c) の単体テスト
 * 条件ブロック単体、説明文、保存形式、成立例探索に加え、
 * 対局 core (mahjong.c / game.c) と点数シミュレーション (simscore.c)
 * への組み込み、特にマイナス翻の相互作用 (DESIGN §4) を検証する。
 * 牌表記は test_simscore.c と同じ (数字+色、m萬 p筒 s索 z字)。
 */
#include <stdio.h>
#include <string.h>
#include "mahjong.h"
#include "game.h"
#include "simscore.h"
#include "custom_yaku.h"

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

/* ---------- 自作役の組み立て ---------- */

static CustomYaku cy_make(const char *name, int han, int yakuman_mult)
{
    CustomYaku y;
    int i;
    memset(&y, 0, sizeof(y));
    if (name) strncpy(y.name, name, sizeof(y.name) - 1);
    y.han = han;
    y.yakuman_mult = yakuman_mult;
    y.enabled = 1;
    for (i = 0; i < 14; i++) y.example[i] = -1;
    y.example_win = -1;
    return y;
}

static void cy_cond(CustomYaku *y, int type, int p1, int p2)
{
    y->conds[y->cond_count].type = type;
    y->conds[y->cond_count].p1 = p1;
    y->conds[y->cond_count].p2 = p2;
    y->cond_count++;
}

/* 条件1つだけの役 */
static CustomYaku cy1(const char *name, int han, int type, int p1, int p2)
{
    CustomYaku y = cy_make(name, han, 0);
    cy_cond(&y, type, p1, p2);
    return y;
}

/* ---------- simscore 用ヘルパ (test_simscore.c と同じ表記) ---------- */

static int tile_of(int digit, char suit)
{
    if (suit == 'z') return 26 + digit;
    if (digit == 0) digit = 5;
    return (suit == 'm' ? 0 : suit == 'p' ? 9 : 18) + digit - 1;
}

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

static SimInput sim_base(void)
{
    SimInput in;
    memset(&in, 0, sizeof(in));
    in.win_tile = -1;
    in.round_wind = 0;
    in.seat_wind = 1;
    return in;
}

static void sim_hand(SimInput *in, const char *s)
{
    in->aka_count += parse_tiles(s, in->concealed);
}

static void sim_win(SimInput *in, const char *s)
{
    int counts[SIM_TILE_TYPES];
    int t;
    memset(counts, 0, sizeof(counts));
    in->aka_count += parse_tiles(s, counts);
    for (t = 0; t < SIM_TILE_TYPES; t++)
        if (counts[t]) in->win_tile = t;
}

static void sim_meld(SimInput *in, SimMeldKind kind, const char *s)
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

static int sim_yaku_han(const SimResult *r, const char *name)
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

/* ---------- 対局 core 用ヘルパ ---------- */

static void parse_ranks(const char *s, int counts[MJ_RANKS])
{
    int i;
    for (i = 0; i < MJ_RANKS; i++) counts[i] = 0;
    for (; *s; s++) counts[*s - '1']++;
}

/* 12312345678999: 清一色6+一気通貫2+一盃口1+平和1 = 10翻 (ロン9) */
static MjEvalResult eval_mj(const CustomYaku *custom, int custom_count,
                            int aotenjou, int dora)
{
    MjHand hand;
    MjEvalContext ctx;
    MjEvalResult r;
    memset(&hand, 0, sizeof(hand));
    memset(&ctx, 0, sizeof(ctx));
    parse_ranks("12312345678999", hand.counts);
    ctx.suit = MJ_SUIT_PIN;
    ctx.win_tile = 8;
    ctx.dora_count = dora;
    ctx.aotenjou = aotenjou;
    ctx.custom = custom;
    ctx.custom_count = custom_count;
    ctx.keppai_visible = -1;
    mj_evaluate(&hand, &ctx, &r);
    return r;
}

int main(void)
{
    CustomYaku y, y2, arr[4];
    CustomFeatures f;
    MjEvalResult r;
    SimInput in;
    SimResult sr;
    char buf[512];

    /* ---------- 条件ブロック単体 (特徴量に対する述語) ---------- */
    memset(&f, 0, sizeof(f));
    f.form = CUSTOM_FORM_NORMAL;
    f.group_count = 4;
    /* 123m 123m 555p(暗刻) 555s(明槓) + 東東 */
    f.groups[0].kind = 0; f.groups[0].tile = 0;  f.groups[0].closed = 1;
    f.groups[1].kind = 0; f.groups[1].tile = 0;  f.groups[1].closed = 1;
    f.groups[2].kind = 1; f.groups[2].tile = 13; f.groups[2].closed = 1;
    f.groups[3].kind = 1; f.groups[3].tile = 22; f.groups[3].closed = 0;
    f.groups[3].kan = 1;  f.groups[3].meld = 1;
    f.pair_tile = 27;
    f.counts[0] = 2; f.counts[1] = 2; f.counts[2] = 2;
    f.counts[13] = 3; f.counts[22] = 4; f.counts[27] = 2;
    f.wait = CUSTOM_WAIT_RYANMEN;
    f.menzen = 0; f.is_tsumo = 0; f.riichi = 0;
    f.meld_count = 1; f.open_meld_count = 1;
    f.situation_flags = CUSTOM_SIT_HAITEI | CUSTOM_SIT_IPPATSU;
    f.yaku_mask = MJ_YAKU_CHINITSU;
    f.local_mask = MJ_LOCAL_UUMENCHII;

    y = cy1("t", 1, CUSTOM_COND_FORM, 0, 0);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_FORM, 1, 0);
    CHECK(custom_yaku_match(&y, &f) == 0);
    y = cy1("t", 1, CUSTOM_COND_SHUNTSU_COUNT, 2, 0);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_SHUNTSU_COUNT, 2, 1);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_SHUNTSU_COUNT, 3, 0);
    CHECK(custom_yaku_match(&y, &f) == 0);
    y = cy1("t", 1, CUSTOM_COND_PON_COUNT, 2, 1);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_ANKOU_COUNT, 1, 1);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_KAN_COUNT, 1, 1);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_SAME_SHUNTSU, 2, 0);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_SAME_SHUNTSU, 3, 0);
    CHECK(custom_yaku_match(&y, &f) == 0);
    y = cy1("t", 1, CUSTOM_COND_CONSEC_PON, 2, 0);
    CHECK(custom_yaku_match(&y, &f) == 0);   /* 5筒と5索は連刻でない */
    y = cy1("t", 1, CUSTOM_COND_NUMBER_RANGE, 0, 0);
    CHECK(custom_yaku_match(&y, &f) == 0);   /* 字牌・奇数が混ざる */
    y = cy1("t", 1, CUSTOM_COND_NUMBER_TOTAL, 5, 7);
    CHECK(custom_yaku_match(&y, &f) == 1);   /* 5が3+4=7枚 */
    y = cy1("t", 1, CUSTOM_COND_NUMBER_TOTAL, 5, -6);
    CHECK(custom_yaku_match(&y, &f) == 0);
    y = cy1("t", 1, CUSTOM_COND_NUMBER_TOTAL, 10, 2);
    CHECK(custom_yaku_match(&y, &f) == 1);   /* 1が2枚 */
    y = cy1("t", 1, CUSTOM_COND_TILE_INCLUDE, 13, 1);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_TILE_INCLUDE, 14, 0);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_HONORS, 1, 0);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_SUIT_COUNT, 3, 1);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_SUIT_COUNT, 2, 1);
    CHECK(custom_yaku_match(&y, &f) == 0);
    y = cy1("t", 1, CUSTOM_COND_TSUMO_RON, 0, 0);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_TSUMO_RON, 1, 0);
    CHECK(custom_yaku_match(&y, &f) == 0);
    y = cy1("t", 1, CUSTOM_COND_MENZEN, 0, 0);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_MELD_COUNT, 1, 1);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_RIICHI, 0, 0);
    CHECK(custom_yaku_match(&y, &f) == 0);
    f.riichi = 1;
    CHECK(custom_yaku_match(&y, &f) == 1);
    f.riichi = 0;
    y = cy1("t", 1, CUSTOM_COND_WAIT, CUSTOM_WAIT_RYANMEN, 0);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_SITUATION, 0, 0);
    CHECK(custom_yaku_match(&y, &f) == 1);   /* 海底 */
    y = cy1("t", 1, CUSTOM_COND_SITUATION, 1, 0);
    CHECK(custom_yaku_match(&y, &f) == 0);   /* 河底 */
    y = cy1("t", 1, CUSTOM_COND_EXISTING_YAKU, 11, 0);
    CHECK(custom_yaku_match(&y, &f) == 1);   /* 清一色 */
    y = cy1("t", 1, CUSTOM_COND_EXISTING_YAKU, 104, 0);
    CHECK(custom_yaku_match(&y, &f) == 1);   /* 五門斉 */
    y = cy1("t", 1, CUSTOM_COND_EXISTING_YAKU, 2, 0);
    CHECK(custom_yaku_match(&y, &f) == 0);   /* 平和なし */

    /* 連刻: 222p333p444p */
    f.groups[0].kind = 1; f.groups[0].tile = 10;
    f.groups[1].kind = 1; f.groups[1].tile = 11;
    f.groups[2].kind = 1; f.groups[2].tile = 12;
    y = cy1("t", 1, CUSTOM_COND_CONSEC_PON, 3, 0);
    CHECK(custom_yaku_match(&y, &f) == 1);

    /* 数字範囲: 偶数だけ */
    memset(f.counts, 0, sizeof(f.counts));
    f.counts[1] = 3; f.counts[3] = 3; f.counts[5] = 3;
    f.counts[7] = 3; f.counts[10] = 2;
    y = cy1("t", 1, CUSTOM_COND_NUMBER_RANGE, 0, 0);
    CHECK(custom_yaku_match(&y, &f) == 1);
    y = cy1("t", 1, CUSTOM_COND_NUMBER_RANGE, 1, 0);
    CHECK(custom_yaku_match(&y, &f) == 0);
    y = cy1("t", 1, CUSTOM_COND_NUMBER_RANGE, 2, 0);
    CHECK(custom_yaku_match(&y, &f) == 1);   /* 2-8のみ */

    /* AND: 4条件すべて必要 */
    y = cy_make("t", 1, 0);
    cy_cond(&y, CUSTOM_COND_NUMBER_RANGE, 0, 0);
    cy_cond(&y, CUSTOM_COND_SUIT_COUNT, 2, 1);
    cy_cond(&y, CUSTOM_COND_HONORS, 0, 0);
    cy_cond(&y, CUSTOM_COND_TSUMO_RON, 0, 0);
    CHECK(custom_yaku_match(&y, &f) == 1);
    f.is_tsumo = 1;
    CHECK(custom_yaku_match(&y, &f) == 0);
    f.is_tsumo = 0;

    /* ---------- custom_yaku_valid ---------- */
    y = cy1("", 1, CUSTOM_COND_FORM, 0, 0);
    CHECK(custom_yaku_valid(&y) == 1);       /* 名前空可 */
    y = cy1("t", 0, CUSTOM_COND_FORM, 0, 0);
    CHECK(custom_yaku_valid(&y) == 0);       /* 0翻不可 */
    y = cy1("t", 13, CUSTOM_COND_FORM, 0, 0);
    CHECK(custom_yaku_valid(&y) == 0);
    y = cy1("t", -12, CUSTOM_COND_FORM, 0, 0);
    CHECK(custom_yaku_valid(&y) == 1);
    y = cy1("t", -13, CUSTOM_COND_FORM, 0, 0);
    CHECK(custom_yaku_valid(&y) == 0);
    y = cy_make("t", 0, 4);
    cy_cond(&y, CUSTOM_COND_FORM, 0, 0);
    CHECK(custom_yaku_valid(&y) == 1);
    y.yakuman_mult = 5;
    CHECK(custom_yaku_valid(&y) == 0);
    y.yakuman_mult = 1; y.han = 1;
    CHECK(custom_yaku_valid(&y) == 0);       /* 排他 */
    y = cy_make("t", 1, 0);
    CHECK(custom_yaku_valid(&y) == 0);       /* 条件0個不可 */
    y = cy1("t", 1, CUSTOM_COND_FORM, 3, 0);
    CHECK(custom_yaku_valid(&y) == 0);
    y = cy1("t", 1, CUSTOM_COND_SHUNTSU_COUNT, 5, 0);
    CHECK(custom_yaku_valid(&y) == 0);
    y = cy1("t", 1, CUSTOM_COND_SHUNTSU_COUNT, 2, 2);
    CHECK(custom_yaku_valid(&y) == 0);
    y = cy1("t", 1, CUSTOM_COND_SAME_SHUNTSU, 1, 0);
    CHECK(custom_yaku_valid(&y) == 0);
    y = cy1("t", 1, CUSTOM_COND_NUMBER_TOTAL, 5, 0);
    CHECK(custom_yaku_valid(&y) == 0);       /* 閾値0不可 */
    y = cy1("t", 1, CUSTOM_COND_TILE_INCLUDE, 34, 1);
    CHECK(custom_yaku_valid(&y) == 0);
    y = cy1("t", 1, CUSTOM_COND_EXISTING_YAKU, 30, 0);
    CHECK(custom_yaku_valid(&y) == 0);
    y = cy1("t", 1, CUSTOM_COND_EXISTING_YAKU, 155, 0);
    CHECK(custom_yaku_valid(&y) == 1);
    y = cy1("t", 1, CUSTOM_COND_EXISTING_YAKU, 156, 0);
    CHECK(custom_yaku_valid(&y) == 0);
    y = cy1("t", 1, 99, 0, 0);
    CHECK(custom_yaku_valid(&y) == 0);       /* 未知の種類 */
    y = cy1("t", 1, CUSTOM_COND_FORM, 0, 0);
    y.example[0] = 34;
    CHECK(custom_yaku_valid(&y) == 0);

    /* ---------- 説明文・条件名 ---------- */
    y = cy_make("偶数だけ", 3, 0);
    cy_cond(&y, CUSTOM_COND_NUMBER_RANGE, 0, 0);
    cy_cond(&y, CUSTOM_COND_MENZEN, 1, 0);
    custom_yaku_describe(&y, buf, sizeof(buf));
    CHECK(strstr(buf, "偶数の牌だけ") != NULL);
    CHECK(strstr(buf, "門前のみ") != NULL);
    CHECK(strstr(buf, "3翻") != NULL);
    y = cy1("端っこ偏り", -1, CUSTOM_COND_NUMBER_TOTAL, 10, 6);
    custom_yaku_describe(&y, buf, sizeof(buf));
    CHECK(strstr(buf, "1と9の牌が合計6枚以上") != NULL);
    CHECK(strstr(buf, "-1翻") != NULL);
    y = cy_make("t", 0, 2);
    cy_cond(&y, CUSTOM_COND_EXISTING_YAKU, 11, 0);
    custom_yaku_describe(&y, buf, sizeof(buf));
    CHECK(strstr(buf, "清一色") != NULL);
    CHECK(strstr(buf, "ダブル役満") != NULL);
    y = cy1("t", 1, CUSTOM_COND_TILE_INCLUDE, 33, 1);
    custom_yaku_describe(&y, buf, sizeof(buf));
    CHECK(strstr(buf, "中を含む") != NULL);
    CHECK(strcmp(custom_cond_type_name(CUSTOM_COND_FORM), "形") == 0);
    CHECK(strcmp(custom_cond_type_name(99), "不明") == 0);
    /* 小さいバッファでも壊れない */
    {
        char small[8];
        custom_yaku_describe(&y, small, sizeof(small));
        CHECK(small[sizeof(small) - 1] == '\0');
    }

    /* ---------- 保存形式の往復・破損読み飛ばし ---------- */
    arr[0] = cy_make("偶数だけ", 3, 0);
    cy_cond(&arr[0], CUSTOM_COND_NUMBER_RANGE, 0, 0);
    cy_cond(&arr[0], CUSTOM_COND_MENZEN, 1, 0);
    arr[0].example[0] = 1; arr[0].example[1] = 1;
    arr[0].example_win = 0;
    arr[1] = cy_make("減点", -2, 0);
    arr[1].enabled = 0;
    cy_cond(&arr[1], CUSTOM_COND_NUMBER_TOTAL, 10, 6);
    {
        int len = custom_yaku_serialize(arr, 2, buf, sizeof(buf));
        CustomYaku out[4];
        int n;
        CHECK(len > 0 && (int)strlen(buf) == len);
        CHECK(strstr(buf, "version=1") != NULL);
        CHECK(strstr(buf, "count=2") != NULL);
        n = custom_yaku_parse(buf, out, 4);
        CHECK(n == 2);
        CHECK(strcmp(out[0].name, "偶数だけ") == 0);
        CHECK(out[0].han == 3 && out[0].cond_count == 2);
        CHECK(out[0].conds[0].type == CUSTOM_COND_NUMBER_RANGE);
        CHECK(out[0].example[0] == 1 && out[0].example_win == 0);
        CHECK(out[0].example[2] == -1);
        CHECK(strcmp(out[1].name, "減点") == 0);
        CHECK(out[1].han == -2 && out[1].enabled == 0);
        CHECK(out[1].conds[0].p1 == 10 && out[1].conds[0].p2 == 6);
        /* バッファ不足 */
        CHECK(custom_yaku_serialize(arr, 2, buf, 16) == -1);
        CHECK(buf[0] == '\0');
    }
    {
        /* 壊れた役 (han範囲外・条件形式不正) は読み飛ばし、
           未知の条件種類は enabled=0 で保持する */
        const char *text =
            "version=1\n"
            "count=4\n"
            "yaku_begin\n"
            "name=正常\n"
            "han=2\n"
            "yakuman=0\n"
            "enabled=1\n"
            "cond=0,0,0\n"
            "yaku_end\n"
            "yaku_begin\n"
            "name=壊れ1\n"
            "han=99\n"
            "cond=0,0,0\n"
            "yaku_end\n"
            "yaku_begin\n"
            "name=壊れ2\n"
            "han=1\n"
            "cond=abc\n"
            "yaku_end\n"
            "yaku_begin\n"
            "name=未来の役\n"
            "han=1\n"
            "enabled=1\n"
            "cond=99,0,0\n"
            "yaku_end\n";
        CustomYaku out[4];
        int n = custom_yaku_parse(text, out, 4);
        CHECK(n == 2);
        CHECK(strcmp(out[0].name, "正常") == 0);
        CHECK(strcmp(out[1].name, "未来の役") == 0);
        CHECK(out[1].enabled == 0);
        CHECK(custom_yaku_valid(&out[1]) == 0);
        /* 保持分も書き戻せる */
        CHECK(custom_yaku_serialize(out, n, buf, sizeof(buf)) > 0);
        CHECK(strstr(buf, "cond=99,0,0") != NULL);
    }

    /* ---------- 成立例探索 ---------- */
    y = cy1("偶数だけ", 3, CUSTOM_COND_NUMBER_RANGE, 0, 0);
    CHECK(custom_yaku_find_example(&y, -1, &y2) == 1);
    {
        int i, ok = 1;
        for (i = 0; i < 14; i++) {
            int t = y2.example[i];
            if (t < 0 || t >= 27 || (t % 9 + 1) % 2 != 0) ok = 0;
        }
        CHECK(ok);
        CHECK(y2.example_win >= 0 && y2.example_win < 14);
    }
    y = cy_make("奇数門前", 2, 0);
    cy_cond(&y, CUSTOM_COND_NUMBER_RANGE, 1, 0);
    cy_cond(&y, CUSTOM_COND_MENZEN, 1, 0);
    CHECK(custom_yaku_find_example(&y, 2, &y2) == 1);
    {
        int i, ok = 1;
        for (i = 0; i < 14; i++)
            if (y2.example[i] < 18 || y2.example[i] > 26) ok = 0;
        CHECK(ok);   /* 索子で見つかる */
    }
    y = cy1("t", 1, CUSTOM_COND_NUMBER_TOTAL, 10, 6);
    CHECK(custom_yaku_find_example(&y, 1, &y2) == 1);
    y = cy1("t", 1, CUSTOM_COND_EXISTING_YAKU, 11, 0);
    CHECK(custom_yaku_find_example(&y, -1, &y2) == 1);  /* 清一色 */
    y = cy1("t", 1, CUSTOM_COND_FORM, 1, 0);
    CHECK(custom_yaku_find_example(&y, -1, &y2) == 1);  /* 七対子 */
    y = cy1("t", 1, CUSTOM_COND_FORM, 2, 0);
    CHECK(custom_yaku_find_example(&y, -1, &y2) == 1);  /* 国士 */
    y = cy_make("t", 1, 0);
    cy_cond(&y, CUSTOM_COND_SAME_SHUNTSU, 3, 0);
    cy_cond(&y, CUSTOM_COND_MENZEN, 1, 0);
    CHECK(custom_yaku_find_example(&y, -1, &y2) == 1);
    y = cy1("t", 1, CUSTOM_COND_KAN_COUNT, 2, 0);
    CHECK(custom_yaku_find_example(&y, -1, &y2) == 1);
    y = cy_make("t", 1, 0);
    cy_cond(&y, CUSTOM_COND_MELD_COUNT, 4, 1);
    cy_cond(&y, CUSTOM_COND_MENZEN, 0, 0);
    CHECK(custom_yaku_find_example(&y, -1, &y2) == 1);
    y = cy_make("t", 1, 0);
    cy_cond(&y, CUSTOM_COND_SITUATION, 3, 0);
    cy_cond(&y, CUSTOM_COND_RIICHI, 0, 0);
    CHECK(custom_yaku_find_example(&y, -1, &y2) == 1);  /* 一発 */
    y = cy_make("不可能", 1, 0);
    cy_cond(&y, CUSTOM_COND_NUMBER_RANGE, 0, 0);
    cy_cond(&y, CUSTOM_COND_SUIT_COUNT, 1, 1);
    CHECK(custom_yaku_find_example(&y, -1, &y2) == 0);
    CHECK(y2.example[0] == -1 && y2.example_win == -1);
    /* 同じポインタへの上書き */
    y = cy1("偶数だけ", 3, CUSTOM_COND_NUMBER_RANGE, 0, 0);
    CHECK(custom_yaku_find_example(&y, -1, &y) == 1);
    CHECK(y.example[0] >= 0);

    /* ---------- 対局 core: マイナス翻 ---------- */
    r = eval_mj(NULL, 0, 0, 0);
    CHECK(r.is_win && r.han == 10);
    arr[0] = cy1("減点", -1, CUSTOM_COND_NUMBER_TOTAL, 9, 3);
    r = eval_mj(arr, 1, 0, 0);
    CHECK(r.han == 9 && r.custom_mask == 1 && r.custom_han == -1);
    arr[0].han = -9;
    r = eval_mj(arr, 1, 0, 0);
    CHECK(r.han == 1);                       /* 合計1翻は和了可 */
    arr[0].han = -10;
    r = eval_mj(arr, 1, 0, 0);
    CHECK(r.is_win == 1 && r.han == 0);      /* 合計0翻は和了不可 */
    CHECK(r.yaku_mask == 0 && r.local_yaku_mask == 0);
    CHECK(r.custom_mask == 1 && r.custom_han == -10);
    /* ドラ込みで合計1翻なら可、0翻なら不可 */
    r = eval_mj(arr, 1, 0, 1);
    CHECK(r.han == 1);
    arr[0].han = -11;
    r = eval_mj(arr, 1, 0, 1);
    CHECK(r.han == 0);
    /* 使用しない・無効な自作役は判定しない */
    arr[0].han = -10;
    arr[0].enabled = 0;
    r = eval_mj(arr, 1, 0, 0);
    CHECK(r.han == 10 && r.custom_mask == 0);
    arr[0].enabled = 1;
    arr[0].conds[0].p1 = 99;
    r = eval_mj(arr, 1, 0, 0);
    CHECK(r.han == 10 && r.custom_mask == 0);

    /* 数え役満とマイナス: 10+3=13で数え、-1で12に崩れる */
    arr[0] = cy1("加点", 3, CUSTOM_COND_SHUNTSU_COUNT, 4, 0);
    r = eval_mj(arr, 1, 0, 0);
    CHECK(r.han == 13 && r.is_yakuman && (r.yaku_mask & MJ_YAKU_KAZOE));
    arr[1] = cy1("減点", -1, CUSTOM_COND_NUMBER_TOTAL, 9, 3);
    r = eval_mj(arr, 2, 0, 0);
    CHECK(r.han == 12 && !r.is_yakuman);
    CHECK(r.custom_mask == 3 && r.custom_han == 2);

    /* 通常役満はマイナスで崩れない (custom_mask には残る) */
    {
        MjHand hand;
        MjEvalContext ctx;
        memset(&hand, 0, sizeof(hand));
        memset(&ctx, 0, sizeof(ctx));
        parse_ranks("11123455678999", hand.counts);
        ctx.suit = MJ_SUIT_PIN;
        ctx.win_tile = 4;
        ctx.keppai_visible = -1;
        arr[0] = cy1("減点", -5, CUSTOM_COND_NUMBER_TOTAL, 5, 1);
        ctx.custom = arr;
        ctx.custom_count = 1;
        mj_evaluate(&hand, &ctx, &r);
        CHECK(r.han == 26 && r.yakuman_count == 2);  /* 純正九蓮 */
        CHECK(r.custom_mask == 1 && r.custom_han == -5);
        /* 青天井ではマイナスも引く */
        ctx.aotenjou = 1;
        mj_evaluate(&hand, &ctx, &r);
        {
            MjEvalResult r0;
            ctx.custom = NULL;
            ctx.custom_count = 0;
            mj_evaluate(&hand, &ctx, &r0);
            CHECK(r.han == r0.han - 5 && r.is_yakuman);
        }
    }

    /* 青天井: 役満成立時は合計13翻未満でも役満扱い、0以下は不可 */
    arr[0] = cy_make("自作役満", 0, 1);
    cy_cond(&arr[0], CUSTOM_COND_SHUNTSU_COUNT, 4, 0);
    arr[1] = cy1("減点", -12, CUSTOM_COND_NUMBER_TOTAL, 9, 3);
    r = eval_mj(arr, 2, 1, 0);
    CHECK(r.han == 11 && r.is_yakuman && r.yakuman_count == 1);
    CHECK(r.custom_han == -12);
    r = eval_mj(arr, 2, 0, 0);
    CHECK(r.han == 13 && r.yakuman_count == 1);  /* 通常は役満優先 */
    arr[2] = cy1("減点2", -12, CUSTOM_COND_MENZEN, 1, 0);
    r = eval_mj(arr, 3, 1, 0);
    CHECK(r.han == 0 && !r.is_yakuman);          /* 青天井でも0以下不可 */
    CHECK(r.custom_mask == 7);
    r = eval_mj(arr, 3, 0, 0);
    CHECK(r.han == 13 && r.is_yakuman);          /* 通常役満は崩れない */

    /* 七対子形でも判定する */
    {
        MjHand hand;
        MjEvalContext ctx;
        memset(&hand, 0, sizeof(hand));
        memset(&ctx, 0, sizeof(ctx));
        parse_ranks("11224455778899", hand.counts);
        ctx.suit = MJ_SUIT_PIN;
        ctx.win_tile = 8;
        ctx.keppai_visible = -1;
        arr[0] = cy1("七対子加点", 2, CUSTOM_COND_FORM, 1, 0);
        arr[1] = cy1("通常形加点", 5, CUSTOM_COND_FORM, 0, 0);
        ctx.custom = arr;
        ctx.custom_count = 2;
        mj_evaluate(&hand, &ctx, &r);
        CHECK(r.custom_mask == 1);
        CHECK(r.han == 10);   /* 七対子2+清一色6+自作2 */
    }

    /* 既存ローカル役との同時成立 (三連刻) */
    {
        MjHand hand;
        MjEvalContext ctx;
        memset(&hand, 0, sizeof(hand));
        memset(&ctx, 0, sizeof(ctx));
        parse_ranks("33344455566", hand.counts);
        hand.melds[0].kind = MJ_MELD_PON;
        hand.melds[0].rank = 1;
        hand.meld_count = 1;
        ctx.suit = MJ_SUIT_PIN;
        ctx.win_tile = 5;
        ctx.keppai_visible = -1;
        arr[0] = cy1("連刻加点", 1, CUSTOM_COND_EXISTING_YAKU, 103, 0);
        ctx.custom = arr;
        ctx.custom_count = 1;
        ctx.local_yaku_mask = MJ_LOCAL_SANRENKOU;
        mj_evaluate(&hand, &ctx, &r);
        CHECK(r.custom_mask == 1);
        ctx.local_yaku_mask = 0;
        mj_evaluate(&hand, &ctx, &r);
        CHECK(r.custom_mask == 0);
    }

    /* 解釈でマイナスを回避できる場合は高点法で回避する (対局core) */
    {
        MjHand hand;
        MjEvalContext ctx;
        memset(&hand, 0, sizeof(hand));
        memset(&ctx, 0, sizeof(ctx));
        parse_ranks("33344455566", hand.counts);
        hand.melds[0].kind = MJ_MELD_PON;
        hand.melds[0].rank = 1;
        hand.meld_count = 1;
        ctx.suit = MJ_SUIT_PIN;
        ctx.win_tile = 5;
        ctx.keppai_visible = -1;
        mj_evaluate(&hand, &ctx, &r);
        CHECK(r.han == 10);   /* 対々和+三暗刻+清一色+断ヤオ */
        arr[0] = cy1("刻子減点", -5, CUSTOM_COND_PON_COUNT, 4, 0);
        ctx.custom = arr;
        ctx.custom_count = 1;
        mj_evaluate(&hand, &ctx, &r);
        CHECK(r.han == 7 && r.custom_mask == 0);  /* 順子解釈へ逃げる */
    }

    /* ---------- simscore: マイナス翻・正の役必須 ---------- */
    /* リーチ+断ヤオ=2翻。-1で1翻可、-2で0翻不可 */
    in = sim_base();
    sim_hand(&in, "234m345p678s234p5s");
    sim_win(&in, "5s");
    in.riichi = 1;
    arr[0] = cy1("減点", -1, CUSTOM_COND_SHUNTSU_COUNT, 4, 0);
    in.custom = arr;
    in.custom_count = 1;
    CHECK(sim_evaluate(&in, &sr) == SIM_OK);
    CHECK(sr.han == 1 && sr.custom_mask == 1 && sr.custom_han == -1);
    CHECK(sim_yaku_han(&sr, "減点") == -1);
    CHECK(sr.aotenjou_han == 1 && aotenjou_consistent(&sr));
    arr[0].han = -2;
    CHECK(sim_evaluate(&in, &sr) == SIM_NO_YAKU);
    CHECK(sr.han == 0 && sr.custom_mask == 1);
    CHECK(sim_yaku_han(&sr, "減点") == -2);
    CHECK(sr.aotenjou_han == 0 && aotenjou_consistent(&sr));

    /* 役なし手: 正の自作役だけでも和了でき、マイナスだけではできない */
    in = sim_base();
    sim_hand(&in, "123m456p789s111p9s");
    sim_win(&in, "9s");
    CHECK(sim_evaluate(&in, &sr) == SIM_NO_YAKU);
    arr[0] = cy1("順子加点", 2, CUSTOM_COND_FORM, 0, 0);
    in.custom = arr;
    in.custom_count = 1;
    CHECK(sim_evaluate(&in, &sr) == SIM_OK);
    CHECK(sr.han == 2 && sim_yaku_han(&sr, "順子加点") == 2);
    CHECK(sr.aotenjou_han == 2 && aotenjou_consistent(&sr));
    arr[0] = cy1("減点", -1, CUSTOM_COND_FORM, 0, 0);
    CHECK(sim_evaluate(&in, &sr) == SIM_NO_YAKU);
    /* ドラ+マイナスだけでも和了できない */
    in.dora_ind[0] = 25;   /* 8索表示 -> ドラ9索x2 */
    in.dora_ind_count = 1;
    CHECK(sim_evaluate(&in, &sr) == SIM_NO_YAKU);
    CHECK(sr.dora_count == 3);   /* 9索3枚 */

    /* 通常役満はマイナスで崩れない。青天井では引く */
    in = sim_base();
    sim_hand(&in, "119m19p19s123456z");
    sim_win(&in, "7z");
    arr[0] = cy1("減点", -5, CUSTOM_COND_HONORS, 1, 0);
    in.custom = arr;
    in.custom_count = 1;
    CHECK(sim_evaluate(&in, &sr) == SIM_OK);
    CHECK(sr.han == 13 && sr.yakuman_count == 1);
    CHECK(sr.custom_mask == 1 && sr.custom_han == -5);
    CHECK(sr.aotenjou_han == 8 && aotenjou_consistent(&sr));

    /* 数え役満はマイナスで崩れる */
    in = sim_base();
    sim_hand(&in, "2342343453456m");
    sim_win(&in, "6m");
    in.dora_ind[0] = 4;    /* 5萬表示 -> ドラ6萬x2 */
    in.dora_ind_count = 1;
    CHECK(sim_evaluate(&in, &sr) == SIM_OK);
    CHECK(sr.han == 13 && sr.kazoe == 1);
    arr[0] = cy1("減点", -1, CUSTOM_COND_SHUNTSU_COUNT, 4, 0);
    in.custom = arr;
    in.custom_count = 1;
    CHECK(sim_evaluate(&in, &sr) == SIM_OK);
    CHECK(sr.han == 12 && sr.kazoe == 0 && sr.yakuman_count == 0);
    CHECK(sr.aotenjou_han == 12 && aotenjou_consistent(&sr));

    /* 自作役満 + マイナス: 通常は役満、青天井は全加算 */
    in = sim_base();
    sim_hand(&in, "123m456p789s111p9s");
    sim_win(&in, "9s");
    arr[0] = cy_make("自作役満", 0, 1);
    cy_cond(&arr[0], CUSTOM_COND_FORM, 0, 0);
    arr[1] = cy1("減点", -12, CUSTOM_COND_MENZEN, 1, 0);
    in.custom = arr;
    in.custom_count = 2;
    CHECK(sim_evaluate(&in, &sr) == SIM_OK);
    CHECK(sr.han == 13 && sr.yakuman_count == 1);
    CHECK(sim_yaku_han(&sr, "自作役満") == 13);
    CHECK(sr.aotenjou_han == 1 && aotenjou_consistent(&sr));

    /* 七対子・国士の形条件 */
    in = sim_base();
    sim_hand(&in, "1122m3344p5566s7z");
    sim_win(&in, "7z");
    arr[0] = cy1("七対子加点", 2, CUSTOM_COND_FORM, 1, 0);
    in.custom = arr;
    in.custom_count = 1;
    CHECK(sim_evaluate(&in, &sr) == SIM_OK);
    CHECK(sr.custom_mask == 1);
    in = sim_base();
    sim_hand(&in, "119m19p19s123456z");
    sim_win(&in, "7z");
    arr[0] = cy1("国士加点", 0, CUSTOM_COND_FORM, 2, 0);
    arr[0].han = 1;
    in.custom = arr;
    in.custom_count = 1;
    CHECK(sim_evaluate(&in, &sr) == SIM_OK);
    CHECK(sr.custom_mask == 1 && sr.han == 13);

    /* 既存役との同時成立 (一般役・ローカル役) */
    in = sim_base();
    sim_hand(&in, "2342343453456m");
    sim_win(&in, "6m");
    arr[0] = cy1("清一色加点", 1, CUSTOM_COND_EXISTING_YAKU, 11, 0);
    arr[1] = cy1("ツモ加点", 1, CUSTOM_COND_EXISTING_YAKU, 1, 0);
    in.custom = arr;
    in.custom_count = 2;
    CHECK(sim_evaluate(&in, &sr) == SIM_OK);
    CHECK(sr.custom_mask == 1);   /* 清一色は成立、ツモ役は不成立 */
    in = sim_base();
    sim_hand(&in, "333444p555s6s");
    sim_win(&in, "6s");
    sim_meld(&in, SIM_MELD_PON, "222p");
    in.local_yaku_mask = MJ_LOCAL_SANRENKOU;
    arr[0] = cy1("連刻加点", 1, CUSTOM_COND_EXISTING_YAKU, 103, 0);
    in.custom = arr;
    in.custom_count = 1;
    CHECK(sim_evaluate(&in, &sr) == SIM_OK);
    CHECK(sr.custom_mask == 1);

    /* 解釈でマイナスを回避する (sim) */
    in = sim_base();
    sim_hand(&in, "3334445556p");
    sim_win(&in, "6p");
    sim_meld(&in, SIM_MELD_PON, "222p");
    CHECK(sim_evaluate(&in, &sr) == SIM_OK);
    CHECK(sr.han == 10);
    arr[0] = cy1("刻子減点", -5, CUSTOM_COND_PON_COUNT, 4, 0);
    in.custom = arr;
    in.custom_count = 1;
    CHECK(sim_evaluate(&in, &sr) == SIM_OK);
    CHECK(sr.han == 6 && sr.custom_mask == 0);  /* 順子解釈へ逃げる */

    /* リーチ1翻だけの手に-1翻が付くと0翻で和了不可 */
    in = sim_base();
    sim_hand(&in, "123m456p789s111p9s");
    sim_win(&in, "9s");
    in.riichi = 1;
    CHECK(sim_evaluate(&in, &sr) == SIM_OK && sr.han == 1);
    arr[0] = cy1("減点", -1, CUSTOM_COND_FORM, 0, 0);
    in.custom = arr;
    in.custom_count = 1;
    CHECK(sim_evaluate(&in, &sr) == SIM_NO_YAKU);
    CHECK(sr.custom_mask == 1 && sr.aotenjou_han == 0);

    /* ---------- game: 保持・縛り・フリテン例外 ---------- */
    {
        MjGame g;
        MjgRules rules;
        static CustomYaku customs[1];
        memset(&rules, 0, sizeof(rules));
        rules.naki = MJG_NAKI_ARI;
        rules.dora_display = 0;
        rules.aka_total = 0;
        rules.shibari = MJG_SHIBARI_NONE;
        customs[0] = cy1("減点", -10, CUSTOM_COND_NUMBER_TOTAL, 9, 3);
        rules.custom = customs;
        rules.custom_count = 1;

        /* 合計0翻のロンは選択肢に出ず、見逃しフリテンにもならない */
        mjg_setup_rules(&g, MJ_SUIT_PIN, 0, 777u, &rules);
        CHECK(g.custom == customs && g.custom_count == 1);
        memset(g.hands, 0, sizeof(g.hands));
        parse_ranks("1231234567899", g.hands[1]);
        g.riichi[1] = 0;
        g.hands[0][8] = 1;   /* 9筒 */
        g.hands[0][0] = 4; g.hands[0][1] = 4; g.hands[0][2] = 4;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 8;
        CHECK(mjg_discard(&g, 8));
        CHECK(!(g.call_options & MJG_CALL_RON));
        CHECK(mjg_is_furiten(&g, 1) == 0);

        /* 捨て牌フリテン: 河の待ち牌で和了できないならフリテンでない */
        mjg_setup_rules(&g, MJ_SUIT_PIN, 0, 778u, &rules);
        memset(g.hands, 0, sizeof(g.hands));
        parse_ranks("1231234567899", g.hands[1]);
        g.discards[1][0] = 8;
        g.discard_count[1] = 1;
        CHECK(mjg_is_furiten(&g, 1) == 0);
        g.custom_count = 0;
        CHECK(mjg_is_furiten(&g, 1) == 1);

        /* 縛り判定はマイナス込み: 10翻-9=1翻は2翻縛り不可、-8なら可 */
        rules.shibari = MJG_SHIBARI_2HAN;
        customs[0].han = -9;
        mjg_setup_rules(&g, MJ_SUIT_PIN, 0, 779u, &rules);
        memset(g.hands, 0, sizeof(g.hands));
        parse_ranks("1231234567899", g.hands[1]);
        g.hands[0][8] = 1;
        g.hands[0][0] = 4; g.hands[0][1] = 4; g.hands[0][2] = 4;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 8;
        CHECK(mjg_discard(&g, 8));
        CHECK(!(g.call_options & MJG_CALL_RON));
        customs[0].han = -8;
        mjg_setup_rules(&g, MJ_SUIT_PIN, 0, 780u, &rules);
        memset(g.hands, 0, sizeof(g.hands));
        parse_ranks("1231234567899", g.hands[1]);
        g.hands[0][8] = 1;
        g.hands[0][0] = 4; g.hands[0][1] = 4; g.hands[0][2] = 4;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 8;
        CHECK(mjg_discard(&g, 8));
        CHECK(g.call_options & MJG_CALL_RON);
        CHECK(mjg_can_ron(&g, &r));
        CHECK(r.han == 2 && r.custom_han == -8);

        /* 次局でも自作役を保持する */
        mjg_next_round(&g, 1, 781u);
        CHECK(g.custom == customs && g.custom_count == 1);

        /* ツモも合計0翻では不可 */
        rules.shibari = MJG_SHIBARI_NONE;
        customs[0].han = -11;   /* ツモ1翻込みで11-11=0 */
        mjg_setup_rules(&g, MJ_SUIT_PIN, 0, 782u, &rules);
        memset(g.hands, 0, sizeof(g.hands));
        parse_ranks("12312345678999", g.hands[0]);
        g.discard_count[1] = 1;   /* 天和にしない */
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 8;
        CHECK(mjg_can_tsumo(&g, NULL) == 0);
        customs[0].han = -10;
        CHECK(mjg_can_tsumo(&g, &r) == 1);
        CHECK(r.han == 1);
    }

    printf("custom_yaku: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
