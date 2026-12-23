/*
 * custom_yaku.c - 自作ローカル役 (条件ブロック型) 判定エンジン実装
 * 設計は CUSTOM-YAKU-DESIGN.md。マイナス翻の相互作用 (§4) は
 * 呼び出し側 (mahjong.c / simscore.c) の最終化で扱い、ここは
 * 条件の述語・検証・説明文・保存形式・成立例探索だけを持つ。
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "custom_yaku.h"

/* ------------------------------------------------------------------ */
/* 条件の検証                                                          */
/* ------------------------------------------------------------------ */

static int cond_valid(const CustomCond *c)
{
    switch (c->type) {
    case CUSTOM_COND_FORM:
        return c->p1 >= 0 && c->p1 <= 2;
    case CUSTOM_COND_SHUNTSU_COUNT:
    case CUSTOM_COND_PON_COUNT:
    case CUSTOM_COND_ANKOU_COUNT:
    case CUSTOM_COND_KAN_COUNT:
    case CUSTOM_COND_MELD_COUNT:
        return c->p1 >= 0 && c->p1 <= 4 && (c->p2 == 0 || c->p2 == 1);
    case CUSTOM_COND_SUIT_COUNT:
        return c->p1 >= 0 && c->p1 <= 3 && (c->p2 == 0 || c->p2 == 1);
    case CUSTOM_COND_SAME_SHUNTSU:
    case CUSTOM_COND_CONSEC_PON:
        return c->p1 >= 2 && c->p1 <= 4;
    case CUSTOM_COND_NUMBER_RANGE:
        return c->p1 >= 0 && c->p1 <= 6;
    case CUSTOM_COND_NUMBER_TOTAL:
        return c->p1 >= 1 && c->p1 <= 10 &&
               c->p2 != 0 && c->p2 >= -24 && c->p2 <= 24;
    case CUSTOM_COND_TILE_INCLUDE:
        return c->p1 >= 0 && c->p1 <= 33 && (c->p2 == 0 || c->p2 == 1);
    case CUSTOM_COND_HONORS:
    case CUSTOM_COND_TSUMO_RON:
    case CUSTOM_COND_MENZEN:
        return c->p1 == 0 || c->p1 == 1;
    case CUSTOM_COND_RIICHI:
        return 1;   /* パラメータなし */
    case CUSTOM_COND_WAIT:
        return c->p1 >= 0 && c->p1 <= 4;
    case CUSTOM_COND_SITUATION:
        return c->p1 >= 0 && c->p1 <= 3;
    case CUSTOM_COND_EXISTING_YAKU:
        return (c->p1 >= 0 && c->p1 <= 29) ||
               (c->p1 >= 100 && c->p1 <= 155);
    default:
        return 0;
    }
}

int custom_yaku_valid(const CustomYaku *y)
{
    int i;
    if (!y) return 0;
    /* 名前: 空可。64byte 以内に終端があり、改行を含まないこと */
    for (i = 0; i < 64; i++) {
        if (y->name[i] == '\0') break;
        if (y->name[i] == '\n' || y->name[i] == '\r') return 0;
    }
    if (i == 64) return 0;
    if (y->enabled != 0 && y->enabled != 1) return 0;
    /* 翻数と役満倍数は排他。0翻は選べない */
    if (y->yakuman_mult != 0) {
        if (y->yakuman_mult < 1 || y->yakuman_mult > 4) return 0;
        if (y->han != 0) return 0;
    } else {
        if (!((y->han >= -12 && y->han <= -1) ||
              (y->han >= 1 && y->han <= 12))) return 0;
    }
    if (y->cond_count < 1 || y->cond_count > CUSTOM_YAKU_MAX_CONDS)
        return 0;
    for (i = 0; i < y->cond_count; i++)
        if (!cond_valid(&y->conds[i])) return 0;
    for (i = 0; i < 14; i++)
        if (y->example[i] < -1 || y->example[i] > 33) return 0;
    if (y->example_win < -1 || y->example_win > 13) return 0;
    return 1;
}

/* ------------------------------------------------------------------ */
/* 条件の判定                                                          */
/* ------------------------------------------------------------------ */

static int count_match(int actual, const CustomCond *c)
{
    return c->p2 == 1 ? actual == c->p1 : actual >= c->p1;
}

/* 数字範囲 p1 に対する rank (0..8) の可否 */
static int rank_in_range(int range, int rank)
{
    int n = rank + 1;
    switch (range) {
    case 0: return n % 2 == 0;          /* 偶数のみ */
    case 1: return n % 2 == 1;          /* 奇数のみ */
    case 2: return n >= 2 && n <= 8;
    case 3: return n == 1 || n == 9;
    case 4: return n >= 3 && n <= 7;
    case 5: return n >= 1 && n <= 5;
    case 6: return n >= 5 && n <= 9;
    default: return 0;
    }
}

static int cond_match(const CustomCond *c, const CustomFeatures *f)
{
    int i, n;
    switch (c->type) {
    case CUSTOM_COND_FORM:
        return f->form == c->p1;
    case CUSTOM_COND_SHUNTSU_COUNT:
    case CUSTOM_COND_PON_COUNT:
    case CUSTOM_COND_ANKOU_COUNT:
    case CUSTOM_COND_KAN_COUNT:
        n = 0;
        for (i = 0; i < f->group_count && i < 4; i++) {
            const int kind = f->groups[i].kind;
            if (c->type == CUSTOM_COND_SHUNTSU_COUNT && kind == 0) n++;
            if (c->type == CUSTOM_COND_PON_COUNT && kind == 1) n++;
            if (c->type == CUSTOM_COND_ANKOU_COUNT &&
                kind == 1 && f->groups[i].closed) n++;
            if (c->type == CUSTOM_COND_KAN_COUNT && f->groups[i].kan) n++;
        }
        return count_match(n, c);
    case CUSTOM_COND_SAME_SHUNTSU: {
        int best = 0, j;
        for (i = 0; i < f->group_count && i < 4; i++) {
            int same = 0;
            if (f->groups[i].kind != 0) continue;
            for (j = 0; j < f->group_count && j < 4; j++)
                if (f->groups[j].kind == 0 &&
                    f->groups[j].tile == f->groups[i].tile) same++;
            if (same > best) best = same;
        }
        return best >= c->p1;
    }
    case CUSTOM_COND_CONSEC_PON: {
        /* 同色で連続する刻子の最長ラン (字牌は数えない) */
        int present[3][9];
        int best = 0, s, r;
        memset(present, 0, sizeof(present));
        for (i = 0; i < f->group_count && i < 4; i++) {
            int t = f->groups[i].tile;
            if (f->groups[i].kind == 1 && t >= 0 && t < 27)
                present[t / 9][t % 9] = 1;
        }
        for (s = 0; s < 3; s++) {
            int run = 0;
            for (r = 0; r < 9; r++) {
                run = present[s][r] ? run + 1 : 0;
                if (run > best) best = run;
            }
        }
        return best >= c->p1;
    }
    case CUSTOM_COND_NUMBER_RANGE:
        n = 0;
        for (i = 0; i < 34; i++) {
            if (f->counts[i] <= 0) continue;
            if (i >= 27) return 0;      /* 字牌は対象外=含むと不成立 */
            if (!rank_in_range(c->p1, i % 9)) return 0;
            n += f->counts[i];
        }
        return n > 0;
    case CUSTOM_COND_NUMBER_TOTAL:
        n = 0;
        for (i = 0; i < 27; i++) {
            int rank = i % 9 + 1;
            if (c->p1 == 10) {
                if (rank == 1 || rank == 9) n += f->counts[i];
            } else if (rank == c->p1) {
                n += f->counts[i];
            }
        }
        return c->p2 > 0 ? n >= c->p2 : n <= -c->p2;
    case CUSTOM_COND_TILE_INCLUDE:
        if (c->p1 < 0 || c->p1 > 33) return 0;
        return c->p2 ? f->counts[c->p1] > 0 : f->counts[c->p1] == 0;
    case CUSTOM_COND_HONORS:
        n = 0;
        for (i = 27; i < 34; i++) if (f->counts[i] > 0) n = 1;
        return c->p1 ? n : !n;
    case CUSTOM_COND_SUIT_COUNT: {
        int suits = 0, s, t;
        for (s = 0; s < 3; s++) {
            for (t = s * 9; t < s * 9 + 9; t++)
                if (f->counts[t] > 0) { suits++; break; }
        }
        return count_match(suits, c);
    }
    case CUSTOM_COND_TSUMO_RON:
        return c->p1 ? f->is_tsumo : !f->is_tsumo;
    case CUSTOM_COND_MENZEN:
        return c->p1 ? f->menzen : !f->menzen;
    case CUSTOM_COND_MELD_COUNT:
        return count_match(f->meld_count, c);
    case CUSTOM_COND_RIICHI:
        return f->riichi != 0;
    case CUSTOM_COND_WAIT:
        return f->wait == c->p1;
    case CUSTOM_COND_SITUATION:
        if (c->p1 < 0 || c->p1 > 3) return 0;
        return (f->situation_flags & (1 << c->p1)) != 0;
    case CUSTOM_COND_EXISTING_YAKU:
        if (c->p1 >= 0 && c->p1 <= 29)
            return (f->yaku_mask & (1u << c->p1)) != 0;
        if (c->p1 >= 100 && c->p1 <= 155)
            return (f->local_mask & (1ULL << (c->p1 - 100))) != 0;
        return 0;
    default:
        return 0;   /* 未知の条件種類は成立しない */
    }
}

int custom_yaku_match(const CustomYaku *y, const CustomFeatures *f)
{
    int i;
    if (!y || !f) return 0;
    if (y->cond_count < 1 || y->cond_count > CUSTOM_YAKU_MAX_CONDS)
        return 0;
    for (i = 0; i < y->cond_count; i++)
        if (!cond_match(&y->conds[i], f)) return 0;
    return 1;
}

/* ------------------------------------------------------------------ */
/* 名前・説明文                                                        */
/* ------------------------------------------------------------------ */

const char *custom_cond_type_name(int type)
{
    switch (type) {
    case CUSTOM_COND_FORM:          return "形";
    case CUSTOM_COND_SHUNTSU_COUNT: return "順子の数";
    case CUSTOM_COND_PON_COUNT:     return "刻子・槓子の数";
    case CUSTOM_COND_ANKOU_COUNT:   return "暗刻の数";
    case CUSTOM_COND_KAN_COUNT:     return "槓子の数";
    case CUSTOM_COND_SAME_SHUNTSU:  return "同じ順子";
    case CUSTOM_COND_CONSEC_PON:    return "連続する刻子";
    case CUSTOM_COND_NUMBER_RANGE:  return "使う数字の範囲";
    case CUSTOM_COND_NUMBER_TOTAL:  return "特定の数字の枚数";
    case CUSTOM_COND_TILE_INCLUDE:  return "特定の牌";
    case CUSTOM_COND_HONORS:        return "字牌";
    case CUSTOM_COND_SUIT_COUNT:    return "色の数";
    case CUSTOM_COND_TSUMO_RON:     return "ツモ・ロン";
    case CUSTOM_COND_MENZEN:        return "門前・鳴き";
    case CUSTOM_COND_MELD_COUNT:    return "副露の数";
    case CUSTOM_COND_RIICHI:        return "リーチ";
    case CUSTOM_COND_WAIT:          return "待ちの形";
    case CUSTOM_COND_SITUATION:     return "状況";
    case CUSTOM_COND_EXISTING_YAKU: return "既存役と同時成立";
    default:                        return "不明";
    }
}

/* 既存役の名前 (MJ_YAKU_* ビット位置 0..29) */
static const char *const general_yaku_names[30] = {
    "リーチ", "門前清自摸和", "平和", "断ヤオ", "一盃口",
    "二盃口", "七対子", "対々和", "三暗刻", "混全帯ヤオ",
    "純全帯ヤオ", "清一色", "四暗刻", "九蓮宝燈", "緑一色",
    "数え役満", "嶺上開花", "ダブルリーチ", "一発", "槍槓",
    "海底摸月", "河底撈魚", "一気通貫", "三槓子", "混老頭",
    "天和", "地和", "四槓子", "四暗刻単騎", "純正九蓮宝燈"
};

/* ローカル役の名前 (MJ_LOCAL_* ビット位置 0..55) */
static const char *const local_yaku_names[56] = {
    "燕返し", "槓振り", "十二落抬", "三連刻", "五門斉",
    "一色三順", "一筒摸月", "九筒撈魚", "人和", "大車輪",
    "大竹林", "大数隣", "石の上にも三年", "大七星", "オープンリーチ",
    "連開花", "頭槓和", "八連荘", "欠牌和", "五心通貫",
    "推不倒", "跳牌刻", "筋牌刻", "頂三刻", "四連刻",
    "一色四順", "金門橋", "百万石", "緑一色輪", "純正緑一色",
    "断紅和", "十三不塔", "十三無靠", "五筒開花", "二索槍槓",
    "金鶏独立", "独釣寒江雪", "三色通貫", "三色連刻", "鏡同和",
    "二同刻", "清盃口", "赤ドラ三色", "三元七対子", "四喜七対子",
    "紅孔雀", "紅一点", "黒一色", "東北新幹線", "東北自動車道",
    "花鳥風月", "風花雪月", "青ノ洞門", "南北戦争", "七星無靠",
    "双竜争珠"
};

static const char *existing_yaku_name(int p1)
{
    if (p1 >= 0 && p1 <= 29) return general_yaku_names[p1];
    if (p1 >= 100 && p1 <= 155) return local_yaku_names[p1 - 100];
    return "不明な役";
}

/* 牌名 (simscore の sim_tile_name と同じ表記) */
static void tile_name(int tile, char *buf, size_t size)
{
    static const char *const honors[7] = {
        "東", "南", "西", "北", "白", "發", "中"
    };
    static const char *const suits[3] = { "萬", "筒", "索" };
    if (tile >= 0 && tile < 27)
        snprintf(buf, size, "%d%s", tile % 9 + 1, suits[tile / 9]);
    else if (tile >= 27 && tile < 34)
        snprintf(buf, size, "%s", honors[tile - 27]);
    else
        snprintf(buf, size, "?");
}

typedef struct {
    char *buf;
    size_t size;
    size_t len;
} DescBuf;

static void desc_append(DescBuf *d, const char *fmt, ...)
{
    va_list ap;
    int wrote;
    if (!d->buf || d->size == 0 || d->len >= d->size - 1) return;
    va_start(ap, fmt);
    wrote = vsnprintf(d->buf + d->len, d->size - d->len, fmt, ap);
    va_end(ap);
    if (wrote < 0) return;
    if ((size_t)wrote >= d->size - d->len) d->len = d->size - 1;
    else d->len += (size_t)wrote;
}

/* count系の言い回し: 「順子が2つ以上」「順子がちょうど2つ」「順子なし」 */
static void desc_count(DescBuf *d, const char *what, const char *unit,
                       const CustomCond *c)
{
    if (c->p2 == 1 && c->p1 == 0)
        desc_append(d, "%sなし", what);
    else if (c->p2 == 1)
        desc_append(d, "%sがちょうど%d%s", what, c->p1, unit);
    else
        desc_append(d, "%sが%d%s以上", what, c->p1, unit);
}

static void desc_cond(DescBuf *d, const CustomCond *c)
{
    char tile[16];
    switch (c->type) {
    case CUSTOM_COND_FORM:
        desc_append(d, "%s",
                    c->p1 == 1 ? "七対子のみ" :
                    c->p1 == 2 ? "国士無双のみ" : "通常形のみ");
        break;
    case CUSTOM_COND_SHUNTSU_COUNT:
        desc_count(d, "順子", "つ", c);
        break;
    case CUSTOM_COND_PON_COUNT:
        desc_count(d, "刻子と槓子", "つ", c);
        break;
    case CUSTOM_COND_ANKOU_COUNT:
        desc_count(d, "暗刻", "つ", c);
        break;
    case CUSTOM_COND_KAN_COUNT:
        desc_count(d, "槓子", "つ", c);
        break;
    case CUSTOM_COND_SAME_SHUNTSU:
        desc_append(d, "同じ順子が%d組以上", c->p1);
        break;
    case CUSTOM_COND_CONSEC_PON:
        desc_append(d, "連続する刻子が%d組以上", c->p1);
        break;
    case CUSTOM_COND_NUMBER_RANGE: {
        static const char *const ranges[7] = {
            "偶数の牌だけ", "奇数の牌だけ", "2から8の牌だけ",
            "1と9の牌だけ", "3から7の牌だけ", "1から5の牌だけ",
            "5から9の牌だけ"
        };
        desc_append(d, "%s",
                    c->p1 >= 0 && c->p1 <= 6 ? ranges[c->p1] : "数字の範囲");
        break;
    }
    case CUSTOM_COND_NUMBER_TOTAL:
        if (c->p1 == 10)
            desc_append(d, "1と9の牌が合計%d枚%s",
                        c->p2 > 0 ? c->p2 : -c->p2,
                        c->p2 > 0 ? "以上" : "以下");
        else
            desc_append(d, "数字が%dの牌が合計%d枚%s", c->p1,
                        c->p2 > 0 ? c->p2 : -c->p2,
                        c->p2 > 0 ? "以上" : "以下");
        break;
    case CUSTOM_COND_TILE_INCLUDE:
        tile_name(c->p1, tile, sizeof(tile));
        desc_append(d, "%sを%s", tile, c->p2 ? "含む" : "含まない");
        break;
    case CUSTOM_COND_HONORS:
        desc_append(d, "字牌を%s", c->p1 ? "含む" : "含まない");
        break;
    case CUSTOM_COND_SUIT_COUNT:
        if (c->p2 == 1 && c->p1 == 0)
            desc_append(d, "字牌だけ");
        else if (c->p2 == 1 && c->p1 == 1)
            desc_append(d, "1色だけ");
        else if (c->p2 == 1)
            desc_append(d, "ちょうど%d色", c->p1);
        else
            desc_append(d, "%d色以上", c->p1);
        break;
    case CUSTOM_COND_TSUMO_RON:
        desc_append(d, "%s", c->p1 ? "ツモのみ" : "ロンのみ");
        break;
    case CUSTOM_COND_MENZEN:
        desc_append(d, "%s", c->p1 ? "門前のみ" : "鳴き必須");
        break;
    case CUSTOM_COND_MELD_COUNT:
        desc_count(d, "副露", "面子", c);
        break;
    case CUSTOM_COND_RIICHI:
        desc_append(d, "リーチ中のみ");
        break;
    case CUSTOM_COND_WAIT: {
        static const char *const waits[5] = {
            "単騎待ち", "双碰待ち", "両面待ち", "辺張待ち", "嵌張待ち"
        };
        desc_append(d, "%s",
                    c->p1 >= 0 && c->p1 <= 4 ? waits[c->p1] : "待ちの形");
        break;
    }
    case CUSTOM_COND_SITUATION: {
        static const char *const sits[4] = {
            "海底摸月", "河底撈魚", "嶺上開花", "一発"
        };
        desc_append(d, "%s",
                    c->p1 >= 0 && c->p1 <= 3 ? sits[c->p1] : "状況");
        break;
    }
    case CUSTOM_COND_EXISTING_YAKU:
        desc_append(d, "「%s」と同時成立", existing_yaku_name(c->p1));
        break;
    default:
        desc_append(d, "不明な条件");
        break;
    }
}

void custom_yaku_describe(const CustomYaku *y, char *buf, size_t buf_size)
{
    DescBuf d;
    int i;
    if (!buf || buf_size == 0) return;
    buf[0] = '\0';
    if (!y) return;
    d.buf = buf; d.size = buf_size; d.len = 0;
    if (y->cond_count < 1 || y->cond_count > CUSTOM_YAKU_MAX_CONDS) {
        desc_append(&d, "条件がありません。");
        return;
    }
    for (i = 0; i < y->cond_count; i++) {
        if (i > 0) desc_append(&d, "・");
        desc_cond(&d, &y->conds[i]);
    }
    desc_append(&d, "で和了すると成立します");
    if (y->yakuman_mult >= 1 && y->yakuman_mult <= 4) {
        static const char *const names[4] = {
            "役満", "ダブル役満", "トリプル役満", "クアドラプル役満"
        };
        desc_append(&d, "（%s）。", names[y->yakuman_mult - 1]);
    } else if (y->han != 0) {
        desc_append(&d, "（%d翻）。", y->han);
    } else {
        desc_append(&d, "。");
    }
}

/* ------------------------------------------------------------------ */
/* 保存形式 (DESIGN §7)                                                */
/* ------------------------------------------------------------------ */

/* 厳密な整数解析: 前後の空白は許すが、余分な文字があれば失敗 */
static int parse_int_strict(const char *s, int *out)
{
    char *end;
    long v;
    if (!s || !*s) return 0;
    v = strtol(s, &end, 10);
    if (end == s) return 0;
    while (*end == ' ' || *end == '\t') end++;
    if (*end != '\0') return 0;
    if (v < -1000000L || v > 1000000L) return 0;
    *out = (int)v;
    return 1;
}

/* "a,b,c" 形式の整数列。ちょうど n 個でなければ失敗 */
static int parse_int_list(const char *s, int *out, int n)
{
    int i;
    const char *p = s;
    for (i = 0; i < n; i++) {
        char *end;
        long v = strtol(p, &end, 10);
        if (end == p) return 0;
        if (v < -1000000L || v > 1000000L) return 0;
        out[i] = (int)v;
        p = end;
        while (*p == ' ' || *p == '\t') p++;
        if (i < n - 1) {
            if (*p != ',') return 0;
            p++;
        } else if (*p != '\0') {
            return 0;
        }
    }
    return 1;
}

static void yaku_init_empty(CustomYaku *y)
{
    int i;
    memset(y, 0, sizeof(*y));
    y->enabled = 1;
    for (i = 0; i < 14; i++) y->example[i] = -1;
    y->example_win = -1;
}

int custom_yaku_parse(const char *text, CustomYaku *out, int max)
{
    int count = 0;
    int in_yaku = 0;
    int broken = 0;         /* 現在の役が壊れている */
    int unknown_cond = 0;   /* 未知の条件種類を含む (保持して無効化) */
    CustomYaku cur;
    const char *p;

    if (!text || !out || max <= 0) return 0;
    if (max > CUSTOM_YAKU_MAX) max = CUSTOM_YAKU_MAX;
    yaku_init_empty(&cur);
    p = text;
    while (*p) {
        char line[512];
        size_t len = 0;
        size_t raw_len;
        const char *eq;
        /* 1行取り出す (長すぎる行は壊れた行として読み飛ばす) */
        while (p[len] && p[len] != '\n') len++;
        raw_len = len;
        if (len >= sizeof(line)) {
            if (in_yaku) broken = 1;
        } else {
            memcpy(line, p, len);
            line[len] = '\0';
            while (len > 0 && (line[len - 1] == '\r' ||
                               line[len - 1] == ' ' ||
                               line[len - 1] == '\t'))
                line[--len] = '\0';
            if (strcmp(line, "yaku_begin") == 0) {
                /* 前の役が閉じていなければ捨てる */
                in_yaku = 1;
                broken = 0;
                unknown_cond = 0;
                yaku_init_empty(&cur);
            } else if (strcmp(line, "yaku_end") == 0) {
                if (in_yaku && !broken) {
                    if (unknown_cond) {
                        /* 未知の条件種類: 削除せず使用しない状態で保持。
                           翻数等の基本項目は妥当な場合だけ残す */
                        int saved_enabled = cur.enabled;
                        cur.enabled = 0;
                        if (count < max &&
                            cur.cond_count >= 1 &&
                            cur.cond_count <= CUSTOM_YAKU_MAX_CONDS &&
                            ((cur.yakuman_mult >= 1 &&
                              cur.yakuman_mult <= 4 && cur.han == 0) ||
                             (cur.yakuman_mult == 0 &&
                              ((cur.han >= -12 && cur.han <= -1) ||
                               (cur.han >= 1 && cur.han <= 12))))) {
                            out[count++] = cur;
                        }
                        cur.enabled = saved_enabled;
                    } else if (custom_yaku_valid(&cur)) {
                        if (count < max) out[count++] = cur;
                    }
                    /* 壊れた役は読み飛ばす */
                }
                in_yaku = 0;
            } else if (in_yaku && line[0] != '\0') {
                eq = strchr(line, '=');
                if (!eq) {
                    broken = 1;
                } else {
                    char key[32];
                    size_t klen = (size_t)(eq - line);
                    const char *val = eq + 1;
                    if (klen >= sizeof(key)) {
                        broken = 1;
                    } else {
                        memcpy(key, line, klen);
                        key[klen] = '\0';
                        if (strcmp(key, "name") == 0) {
                            if (strlen(val) >= sizeof(cur.name))
                                broken = 1;
                            else
                                strcpy(cur.name, val);
                        } else if (strcmp(key, "han") == 0) {
                            if (!parse_int_strict(val, &cur.han))
                                broken = 1;
                        } else if (strcmp(key, "yakuman") == 0) {
                            if (!parse_int_strict(val, &cur.yakuman_mult))
                                broken = 1;
                        } else if (strcmp(key, "enabled") == 0) {
                            if (!parse_int_strict(val, &cur.enabled))
                                broken = 1;
                        } else if (strcmp(key, "cond") == 0) {
                            int v[3];
                            if (!parse_int_list(val, v, 3) ||
                                cur.cond_count >= CUSTOM_YAKU_MAX_CONDS) {
                                broken = 1;
                            } else {
                                CustomCond *c =
                                    &cur.conds[cur.cond_count++];
                                c->type = v[0]; c->p1 = v[1]; c->p2 = v[2];
                                if (v[0] < 0 || v[0] >= CUSTOM_COND_COUNT)
                                    unknown_cond = 1;
                            }
                        } else if (strcmp(key, "example") == 0) {
                            if (!parse_int_list(val, cur.example, 14))
                                broken = 1;
                        } else if (strcmp(key, "example_win") == 0) {
                            if (!parse_int_strict(val, &cur.example_win))
                                broken = 1;
                        }
                        /* 未知のキーは将来拡張のため無視する */
                    }
                }
            }
            /* yaku ブロック外の行 (version / count 等) は無視する。
               count は参考値で、実際のブロック数を数える */
        }
        p += raw_len;
        if (*p == '\n') p++;
    }
    return count;
}

typedef struct {
    char *buf;
    size_t size;
    size_t len;     /* 必要な長さ (終端 NUL を含まない) */
} SerBuf;

static void ser_append(SerBuf *s, const char *fmt, ...)
{
    va_list ap;
    int wrote;
    va_start(ap, fmt);
    if (s->buf && s->len < s->size) {
        wrote = vsnprintf(s->buf + s->len, s->size - s->len, fmt, ap);
    } else {
        wrote = vsnprintf(NULL, 0, fmt, ap);
    }
    va_end(ap);
    if (wrote > 0) s->len += (size_t)wrote;
}

int custom_yaku_serialize(const CustomYaku *yaku, int count,
                          char *buf, size_t buf_size)
{
    SerBuf s;
    int i, j;
    if (buf && buf_size > 0) buf[0] = '\0';
    if (count < 0 || count > CUSTOM_YAKU_MAX) return -1;
    if (count > 0 && !yaku) return -1;
    for (i = 0; i < count; i++) {
        const CustomYaku *y = &yaku[i];
        /* 名前が終端していない / 改行入り、条件数が範囲外なら書けない。
           未知の条件種類を含む役 (保持分) はそのまま書き戻す */
        for (j = 0; j < 64; j++) {
            if (y->name[j] == '\0') break;
            if (y->name[j] == '\n' || y->name[j] == '\r') return -1;
        }
        if (j == 64) return -1;
        if (y->cond_count < 0 || y->cond_count > CUSTOM_YAKU_MAX_CONDS)
            return -1;
    }
    s.buf = buf; s.size = buf_size; s.len = 0;
    ser_append(&s, "version=1\n");
    ser_append(&s, "count=%d\n", count);
    for (i = 0; i < count; i++) {
        const CustomYaku *y = &yaku[i];
        ser_append(&s, "yaku_begin\n");
        ser_append(&s, "name=%s\n", y->name);
        ser_append(&s, "han=%d\n", y->han);
        ser_append(&s, "yakuman=%d\n", y->yakuman_mult);
        ser_append(&s, "enabled=%d\n", y->enabled ? 1 : 0);
        for (j = 0; j < y->cond_count; j++)
            ser_append(&s, "cond=%d,%d,%d\n", y->conds[j].type,
                       y->conds[j].p1, y->conds[j].p2);
        ser_append(&s, "example=");
        for (j = 0; j < 14; j++)
            ser_append(&s, j == 0 ? "%d" : ",%d", y->example[j]);
        ser_append(&s, "\n");
        ser_append(&s, "example_win=%d\n", y->example_win);
        ser_append(&s, "yaku_end\n");
    }
    if (!buf || s.len + 1 > buf_size) {
        if (buf && buf_size > 0) buf[0] = '\0';
        return -1;
    }
    return (int)s.len;
}

/* ------------------------------------------------------------------ */
/* 成立例の探索                                                        */
/*                                                                     */
/* 条件から文脈 (ツモ/ロン・リーチ・門前・副露数・状況) の候補を決め、 */
/* 形ごとに面子/対子を列挙して、特徴量が全条件を満たす手牌を探す。     */
/* 既存役は基本役を自前判定する (状況だけの役は条件にあれば成立扱い)。 */
/* 探索には上限 (ノード数) があり、超えたら見つからない扱いにする。   */
/* ------------------------------------------------------------------ */

#define EXAMPLE_BUDGET 600000L

typedef struct {
    int is_tsumo;
    int riichi;
    int menzen;
    int meld_count;
    int situation_flags;
} ExampleCtx;

typedef struct {
    const CustomYaku *y;
    long budget;
    int found;
    int example[14];
    int example_win;
    ExampleCtx ctx;
    int allowed[34];
    /* 通常形の列挙状態 */
    int type_kind[64];      /* 面子候補: 0=順子 1=刻子 */
    int type_tile[64];
    int type_count;
    int groups_kind[4];
    int groups_tile[4];
    int counts[34];
    int form;
    int pair_tile;
} ExampleSearch;

static int popcount4(int v)
{
    int n = 0;
    while (v) { n += v & 1; v >>= 1; }
    return n;
}

/* 条件から数値範囲 [lo,hi] を取り出す (count系) */
static int has_cond(const CustomYaku *y, int type, int p1);
static int wants_existing(const CustomYaku *y, int p1);

static void cond_range(const CustomYaku *y, int type, int def_hi,
                       int *lo, int *hi)
{
    int i;
    *lo = 0;
    *hi = def_hi;
    /* 既存役条件からの含意 (探索の枝刈りと副露数の決定に使う) */
    if (type == CUSTOM_COND_SHUNTSU_COUNT) {
        if (wants_existing(y, 2) || wants_existing(y, 5) ||
            wants_existing(y, 125) || wants_existing(y, 126) ||
            wants_existing(y, 141))
            *lo = 4;
        else if (wants_existing(y, 22) || wants_existing(y, 105) ||
                 wants_existing(y, 119))
            *lo = 3;
        else if (wants_existing(y, 4))
            *lo = 2;
    } else if (type == CUSTOM_COND_PON_COUNT) {
        if (wants_existing(y, 7) || wants_existing(y, 24))
            *lo = 4;
    } else if (type == CUSTOM_COND_ANKOU_COUNT) {
        if (wants_existing(y, 12) || wants_existing(y, 28))
            *lo = 4;
        else if (wants_existing(y, 8)) {
            *lo = 3;
            *hi = 3;
        }
    } else if (type == CUSTOM_COND_KAN_COUNT) {
        if (wants_existing(y, 27))
            *lo = 4;
        else if (wants_existing(y, 23)) {
            *lo = 3;
            *hi = 3;
        }
    }
    for (i = 0; i < y->cond_count; i++) {
        const CustomCond *c = &y->conds[i];
        if (c->type != type) continue;
        if (c->p2 == 1) {
            if (c->p1 > *lo) *lo = c->p1;
            if (c->p1 < *hi) *hi = c->p1;
        } else if (c->p1 > *lo) {
            *lo = c->p1;
        }
    }
}

static int has_cond(const CustomYaku *y, int type, int p1)
{
    int i;
    for (i = 0; i < y->cond_count; i++)
        if (y->conds[i].type == type && y->conds[i].p1 == p1) return 1;
    return 0;
}

static int wants_existing(const CustomYaku *y, int p1)
{
    return has_cond(y, CUSTOM_COND_EXISTING_YAKU, p1);
}

/* 基本役の判定 (成立例探索用)。features の groups/counts/文脈から
   yaku_mask / local_mask を埋める。置換系ローカル役 (オープンリーチ等)
   は条件に指定されたときだけ立て、一般役のビットは落とさない。 */
static void basic_yaku_masks(ExampleSearch *s, CustomFeatures *f,
                             int win_tile)
{
    const CustomYaku *y = s->y;
    unsigned mask = 0;
    uint64_t local = 0;
    int i, t;
    int shuntsu_n = 0, pon_n = 0, ankou_n = 0, kan_n = 0;
    int shuntsu_cnt[3][7];
    int pon_cnt[3][9];
    int suits = 0, honors = 0, all_simple = 1, all_yaochu = 1;
    int digit_sum = 0;

    memset(shuntsu_cnt, 0, sizeof(shuntsu_cnt));
    memset(pon_cnt, 0, sizeof(pon_cnt));
    for (i = 0; i < f->group_count; i++) {
        int tile = f->groups[i].tile;
        if (f->groups[i].kind == 0) {
            shuntsu_n++;
            if (tile >= 0 && tile < 27)
                shuntsu_cnt[tile / 9][tile % 9]++;
        } else {
            pon_n++;
            if (f->groups[i].closed) ankou_n++;
            if (tile >= 0 && tile < 27)
                pon_cnt[tile / 9][tile % 9]++;
        }
        if (f->groups[i].kan) kan_n++;
    }
    for (t = 0; t < 34; t++) {
        if (f->counts[t] <= 0) continue;
        if (t >= 27) {
            honors = 1;
            all_simple = 0;
        } else {
            int rank = t % 9;
            digit_sum += f->counts[t] * (rank + 1);
            if (rank == 0 || rank == 8) all_simple = 0;
            else all_yaochu = 0;
        }
    }
    for (i = 0; i < 3; i++) {
        int found = 0;
        for (t = i * 9; t < i * 9 + 9; t++)
            if (f->counts[t] > 0) found = 1;
        suits += found;
    }

    if (f->riichi) {
        mask |= 1u << 0;                            /* リーチ */
        if (wants_existing(y, 17)) mask |= 1u << 17; /* ダブルリーチ */
        if (wants_existing(y, 114)) local |= 1ULL << 14; /* オープン */
    }
    if (f->menzen && f->is_tsumo) mask |= 1u << 1;  /* 門前清自摸和 */
    if (f->form == CUSTOM_FORM_NORMAL && f->menzen && shuntsu_n == 4 &&
        f->wait == CUSTOM_WAIT_RYANMEN && f->pair_tile < 27)
        mask |= 1u << 2;                            /* 平和 */
    if (all_simple) mask |= 1u << 3;                /* 断ヤオ */
    if (f->form == CUSTOM_FORM_NORMAL && f->menzen) {
        int dup = 0, a, b;
        for (a = 0; a < 3; a++)
            for (b = 0; b < 7; b++) dup += shuntsu_cnt[a][b] / 2;
        if (dup == 1) mask |= 1u << 4;              /* 一盃口 */
        if (dup >= 2) mask |= 1u << 5;              /* 二盃口 */
    }
    if (f->form == CUSTOM_FORM_CHIITOI) mask |= 1u << 6; /* 七対子 */
    if (f->form == CUSTOM_FORM_NORMAL && pon_n == 4)
        mask |= 1u << 7;                            /* 対々和 */
    if (ankou_n == 3) mask |= 1u << 8;              /* 三暗刻 */
    if (f->form == CUSTOM_FORM_NORMAL && shuntsu_n > 0) {
        int all_term = 1;
        for (i = 0; i < f->group_count; i++) {
            int tile = f->groups[i].tile;
            if (f->groups[i].kind == 0) {
                if (tile % 9 != 0 && tile % 9 != 6) all_term = 0;
            } else if (tile < 27 && tile % 9 != 0 && tile % 9 != 8) {
                all_term = 0;
            }
        }
        if (f->pair_tile < 27 && f->pair_tile % 9 != 0 &&
            f->pair_tile % 9 != 8)
            all_term = 0;
        if (all_term) mask |= honors ? (1u << 9) : (1u << 10);
    }
    if (suits == 1 && !honors && f->form != CUSTOM_FORM_KOKUSHI)
        mask |= 1u << 11;                           /* 清一色 */
    if (ankou_n == 4)
        mask |= f->wait == CUSTOM_WAIT_TANKI ? (1u << 28) : (1u << 12);
    if (f->menzen && suits == 1 && !honors &&
        f->form == CUSTOM_FORM_NORMAL) {
        /* 九蓮宝燈 / 純正九蓮宝燈 */
        static const int pat[9] = { 3, 1, 1, 1, 1, 1, 1, 1, 3 };
        int base = -1, ok = 1, extra = -1, r;
        for (i = 0; i < 3; i++)
            if (f->counts[i * 9] > 0) base = i * 9;
        if (base >= 0) {
            for (r = 0; r < 9; r++) {
                int d = f->counts[base + r] - pat[r];
                if (d == 1 && extra < 0) extra = r;
                else if (d != 0) ok = 0;
            }
            if (ok && extra >= 0)
                mask |= (base + extra == win_tile) ? (1u << 29)
                                                   : (1u << 13);
        }
    }
    {
        /* 緑一色 / 純正緑一色 */
        static const int green[6] = { 19, 20, 21, 23, 25, 32 };
        int ok = 1;
        for (t = 0; t < 34; t++) {
            int in = 0;
            if (f->counts[t] <= 0) continue;
            for (i = 0; i < 6; i++) if (green[i] == t) in = 1;
            if (!in) ok = 0;
        }
        if (ok) {
            mask |= 1u << 14;
            if (f->counts[32] == 0) local |= 1ULL << 29;
        }
    }
    if (f->situation_flags & CUSTOM_SIT_RINSHAN) mask |= 1u << 16;
    if (f->situation_flags & CUSTOM_SIT_IPPATSU) mask |= 1u << 18;
    if (wants_existing(y, 19) && !f->is_tsumo) mask |= 1u << 19; /* 槍槓 */
    if (f->situation_flags & CUSTOM_SIT_HAITEI) mask |= 1u << 20;
    if (f->situation_flags & CUSTOM_SIT_HOUTEI) mask |= 1u << 21;
    for (i = 0; i < 3; i++)
        if (shuntsu_cnt[i][0] && shuntsu_cnt[i][3] && shuntsu_cnt[i][6])
            mask |= 1u << 22;                       /* 一気通貫 */
    if (kan_n == 3) mask |= 1u << 23;               /* 三槓子 */
    if (all_yaochu && (pon_n == 4 || f->form == CUSTOM_FORM_CHIITOI))
        mask |= 1u << 24;                           /* 混老頭 */
    if (wants_existing(y, 25) && f->is_tsumo && f->menzen)
        mask |= 1u << 25;                           /* 天和 */
    if (wants_existing(y, 26) && f->is_tsumo && f->menzen)
        mask |= 1u << 26;                           /* 地和 */
    if (kan_n == 4) mask |= 1u << 27;               /* 四槓子 */

    /* ローカル役 (基本判定できる範囲) */
    if (wants_existing(y, 100) && !f->is_tsumo) local |= 1ULL << 0;
    if (wants_existing(y, 101) && !f->is_tsumo) local |= 1ULL << 1;
    if (f->open_meld_count == 4 && f->wait == CUSTOM_WAIT_TANKI) {
        local |= 1ULL << 2;                         /* 十二落抬 */
        if (f->pair_tile == 18) local |= 1ULL << 35; /* 金鶏独立 */
        if (f->pair_tile == 31) local |= 1ULL << 36; /* 独釣寒江雪 */
    }
    {
        int best_run = 0, a, b;
        for (a = 0; a < 3; a++) {
            int run = 0;
            for (b = 0; b < 9; b++) {
                run = pon_cnt[a][b] ? run + 1 : 0;
                if (run > best_run) best_run = run;
            }
        }
        if (best_run >= 3) local |= 1ULL << 3;      /* 三連刻 */
        if (best_run >= 4) local |= 1ULL << 24;     /* 四連刻 */
        for (a = 0; a < 3; a++) {
            for (b = 0; b + 4 < 9; b++)
                if (pon_cnt[a][b] && pon_cnt[a][b + 2] &&
                    pon_cnt[a][b + 4])
                    local |= 1ULL << 21;            /* 跳牌刻 */
            for (b = 0; b + 6 < 9; b++)
                if (pon_cnt[a][b] && pon_cnt[a][b + 3] &&
                    pon_cnt[a][b + 6])
                    local |= 1ULL << 22;            /* 筋牌刻 */
            if (pon_cnt[a][0] && pon_cnt[a][4] && pon_cnt[a][8])
                local |= 1ULL << 23;                /* 頂三刻 */
        }
    }
    if (suits == 3 && honors) {
        int wind = 0, dragon = 0;
        for (t = 27; t <= 30; t++) if (f->counts[t] > 0) wind = 1;
        for (t = 31; t <= 33; t++) if (f->counts[t] > 0) dragon = 1;
        if (wind && dragon) local |= 1ULL << 4;     /* 五門斉 */
    }
    {
        int a, b;
        for (a = 0; a < 3; a++)
            for (b = 0; b < 7; b++) {
                if (shuntsu_cnt[a][b] >= 3) local |= 1ULL << 5;
                if (shuntsu_cnt[a][b] >= 4 && f->menzen)
                    local |= 1ULL << 25;            /* 一色四順 */
            }
        for (a = 0; a < 3; a++)
            if (shuntsu_cnt[a][0] && shuntsu_cnt[a][2] &&
                shuntsu_cnt[a][4] && shuntsu_cnt[a][6])
                local |= 1ULL << 26;                /* 金門橋 */
    }
    if ((f->situation_flags & CUSTOM_SIT_HAITEI) && win_tile == 9)
        local |= 1ULL << 6;                         /* 一筒摸月 */
    if ((f->situation_flags & CUSTOM_SIT_HOUTEI) && win_tile == 17)
        local |= 1ULL << 7;                         /* 九筒撈魚 */
    if (wants_existing(y, 108) && !f->is_tsumo && f->menzen)
        local |= 1ULL << 8;                         /* 人和 */
    if (f->form == CUSTOM_FORM_CHIITOI && suits == 1 && !honors) {
        int base = -1, ok = 1, r;
        for (i = 0; i < 3; i++)
            if (f->counts[i * 9 + 1] > 0) base = i * 9;
        if (base >= 0) {
            for (r = 1; r <= 7; r++)
                if (f->counts[base + r] != 2) ok = 0;
            if (ok)
                local |= 1ULL << (base == 0 ? 11 : base == 9 ? 9 : 10);
        }
    }
    if (wants_existing(y, 112) && f->riichi &&
        (f->situation_flags &
         (CUSTOM_SIT_HAITEI | CUSTOM_SIT_HOUTEI)))
        local |= 1ULL << 12;                        /* 石の上にも三年 */
    if (f->form == CUSTOM_FORM_CHIITOI) {
        int ok = 1;
        for (t = 27; t < 34; t++)
            if (f->counts[t] != 2) ok = 0;
        if (ok) local |= 1ULL << 13;                /* 大七星 */
        if (f->counts[31] == 2 && f->counts[32] == 2 &&
            f->counts[33] == 2)
            local |= 1ULL << 43;                    /* 三元七対子 */
        if (f->counts[27] == 2 && f->counts[28] == 2 &&
            f->counts[29] == 2 && f->counts[30] == 2)
            local |= 1ULL << 44;                    /* 四喜七対子 */
    }
    if (wants_existing(y, 115) &&
        (f->situation_flags & CUSTOM_SIT_RINSHAN))
        local |= 1ULL << 15;                        /* 連開花 */
    if (wants_existing(y, 116) &&
        (f->situation_flags & CUSTOM_SIT_RINSHAN))
        local |= 1ULL << 16;                        /* 頭槓和 */
    if (wants_existing(y, 117)) local |= 1ULL << 17; /* 八連荘 */
    if (wants_existing(y, 118) &&
        (f->wait == CUSTOM_WAIT_PENCHAN ||
         f->wait == CUSTOM_WAIT_KANCHAN ||
         f->wait == CUSTOM_WAIT_TANKI))
        local |= 1ULL << 18;                        /* 欠牌和 */
    if ((mask & (1u << 22)) && f->wait == CUSTOM_WAIT_KANCHAN &&
        win_tile % 9 == 4 && win_tile < 27)
        local |= 1ULL << 19;                        /* 五心通貫 */
    {
        static const int toiputao[] = {
            9, 10, 11, 12, 13, 16, 17, 19, 21, 22, 23, 25, 26, 31
        };
        static const int tanfon[] = {
            10, 12, 16, 19, 20, 21, 23, 25, 27, 28, 29, 30, 31, 32
        };
        static const int benikujaku[] = { 18, 22, 24, 26, 33 };
        static const int kouitten[] = { 19, 20, 21, 23, 25, 32, 33 };
        static const int kuro[] = { 10, 12, 16, 27, 28, 29, 30 };
        static const int touhoku[] = { 10, 12, 14, 27, 30 };
        struct { const int *tiles; int n; int bit; int need; } sets[6];
        int k;
        sets[0].tiles = toiputao; sets[0].n = 14; sets[0].bit = 20;
        sets[0].need = -1;
        sets[1].tiles = tanfon; sets[1].n = 14; sets[1].bit = 30;
        sets[1].need = -1;
        sets[2].tiles = benikujaku; sets[2].n = 5; sets[2].bit = 45;
        sets[2].need = -1;
        sets[3].tiles = kouitten; sets[3].n = 7; sets[3].bit = 46;
        sets[3].need = 33;
        sets[4].tiles = kuro; sets[4].n = 7; sets[4].bit = 47;
        sets[4].need = -1;
        sets[5].tiles = touhoku; sets[5].n = 5; sets[5].bit = 49;
        sets[5].need = -1;
        for (k = 0; k < 6; k++) {
            int ok = 1;
            if (sets[k].need >= 0 && f->counts[sets[k].need] <= 0)
                ok = 0;
            for (t = 0; t < 34 && ok; t++) {
                int in = 0;
                if (f->counts[t] <= 0) continue;
                for (i = 0; i < sets[k].n; i++)
                    if (sets[k].tiles[i] == t) in = 1;
                if (!in) ok = 0;
            }
            if (ok) local |= 1ULL << sets[k].bit;
        }
    }
    if (suits == 1 && !honors && f->counts[0] > 0 && digit_sum >= 100)
        local |= 1ULL << 27;                        /* 百万石 */
    if (f->pair_tile == 22 && f->counts[22] == 2) {
        static const int green5[7] = { 19, 20, 21, 22, 23, 25, 32 };
        int ok = 1;
        for (t = 0; t < 34; t++) {
            int in = 0;
            if (f->counts[t] <= 0) continue;
            for (i = 0; i < 7; i++) if (green5[i] == t) in = 1;
            if (!in) ok = 0;
        }
        if (ok) local |= 1ULL << 28;                /* 緑一色輪 */
    }
    if ((f->situation_flags & CUSTOM_SIT_RINSHAN) && win_tile == 13)
        local |= 1ULL << 33;                        /* 五筒開花 */
    if (wants_existing(y, 134) && !f->is_tsumo && win_tile == 19)
        local |= 1ULL << 34;                        /* 二索槍槓 */
    {
        /* 三色通貫 / 三色連刻 / 鏡同和 / 二同刻 / 清盃口 / 双竜争珠 */
        int a, b, c, r, r1, r2;
        for (a = 0; a < 3; a++)
            for (b = 0; b < 3; b++)
                for (c = 0; c < 3; c++) {
                    if (a == b || b == c || a == c) continue;
                    if (shuntsu_cnt[a][0] && shuntsu_cnt[b][3] &&
                        shuntsu_cnt[c][6])
                        local |= 1ULL << 37;
                    for (r = 0; r + 2 < 9; r++)
                        if (pon_cnt[a][r] && pon_cnt[b][r + 1] &&
                            pon_cnt[c][r + 2])
                            local |= 1ULL << 38;
                }
        for (a = 0; a < 3; a++)
            for (b = a + 1; b < 3; b++) {
                for (r = 0; r < 7; r++)
                    if (shuntsu_cnt[a][r] == 2 && shuntsu_cnt[b][r] == 2)
                        local |= 1ULL << 41;        /* 清盃口 */
                for (r1 = 0; r1 < 7; r1++)
                    for (r2 = r1 + 1; r2 < 7; r2++)
                        if (shuntsu_cnt[a][r1] && shuntsu_cnt[a][r2] &&
                            shuntsu_cnt[b][r1] && shuntsu_cnt[b][r2])
                            local |= 1ULL << 39;    /* 鏡同和 */
                for (r1 = 0; r1 < 9; r1++)
                    for (r2 = r1 + 1; r2 < 9; r2++)
                        if (pon_cnt[a][r1] && pon_cnt[a][r2] &&
                            pon_cnt[b][r1] && pon_cnt[b][r2])
                            local |= 1ULL << 40;    /* 二同刻 */
            }
        if (f->pair_tile >= 9 && f->pair_tile <= 17)
            for (r1 = 0; r1 < 7; r1++)
                for (r2 = r1 + 3; r2 < 7; r2++)
                    if (shuntsu_cnt[0][r1] && shuntsu_cnt[0][r2] &&
                        shuntsu_cnt[2][r1] && shuntsu_cnt[2][r2])
                        local |= 1ULL << 55;        /* 双竜争珠 */
    }
    if (wants_existing(y, 142) && f->counts[4] > 0 &&
        f->counts[13] > 0 && f->counts[22] > 0)
        local |= 1ULL << 42;                        /* 赤ドラ三色 */

    f->yaku_mask = mask;
    f->local_mask = local;
}

/* 完成形1件を、和了牌の位置と副露/槓の割り当てを変えながら検証する。
   s->counts / s->groups_* / s->pair_tile / s->form が完成形を表す。 */
/* 牌集合・面子構成だけで決まる既存役か (葉の事前判定に使う) */
static int existing_count_determined(int p1)
{
    switch (p1) {
    case 3: case 4: case 5: case 6: case 7: case 9: case 10:
    case 11: case 14: case 22: case 24:
    case 103: case 104: case 105: case 109: case 110: case 111:
    case 113: case 120: case 121: case 122: case 123: case 124:
    case 125: case 126: case 127: case 128: case 129: case 130:
    case 137: case 138: case 139: case 140: case 141: case 142:
    case 143: case 144: case 145: case 146: case 147: case 149:
    case 155:
        return 1;
    default:
        return 0;
    }
}

static int example_check_leaf(ExampleSearch *s)
{
    int win_opts[16][3];    /* win_tile, wait, win_group (-1=雀頭) */
    int win_n = 0;
    int i, w;
    int has_existing = 0;

    if (--s->budget < 0) return 0;
    /* 事前判定: 和了牌位置・副露割り当てによらない条件を先に見る */
    {
        CustomFeatures f;
        memset(&f, 0, sizeof(f));
        f.form = s->form;
        f.group_count = s->form == CUSTOM_FORM_NORMAL ? 4 : 0;
        for (i = 0; i < f.group_count; i++) {
            f.groups[i].kind = s->groups_kind[i];
            f.groups[i].tile = s->groups_tile[i];
            f.groups[i].closed = 1;
        }
        f.pair_tile = s->pair_tile;
        memcpy(f.counts, s->counts, sizeof(f.counts));
        f.wait = CUSTOM_WAIT_TANKI;
        f.menzen = s->ctx.menzen;
        f.is_tsumo = s->ctx.is_tsumo;
        f.riichi = s->ctx.riichi;
        f.meld_count = s->ctx.meld_count;
        f.situation_flags = s->ctx.situation_flags;
        for (i = 0; i < s->y->cond_count; i++) {
            const CustomCond *c = &s->y->conds[i];
            if (c->type == CUSTOM_COND_EXISTING_YAKU) {
                has_existing = 1;
                continue;
            }
            if (c->type == CUSTOM_COND_WAIT ||
                c->type == CUSTOM_COND_ANKOU_COUNT ||
                c->type == CUSTOM_COND_KAN_COUNT)
                continue;
            if (!cond_match(c, &f)) return 0;
        }
        if (has_existing) {
            int need_masks = 0;
            for (i = 0; i < s->y->cond_count; i++)
                if (s->y->conds[i].type == CUSTOM_COND_EXISTING_YAKU &&
                    existing_count_determined(s->y->conds[i].p1))
                    need_masks = 1;
            if (need_masks) {
                int win_tile = s->pair_tile >= 0 ? s->pair_tile : 0;
                if (s->pair_tile < 0) {
                    int t;
                    for (t = 0; t < 34; t++)
                        if (s->counts[t] > 0) { win_tile = t; break; }
                }
                basic_yaku_masks(s, &f, win_tile);
                for (i = 0; i < s->y->cond_count; i++) {
                    const CustomCond *c = &s->y->conds[i];
                    if (c->type == CUSTOM_COND_EXISTING_YAKU &&
                        existing_count_determined(c->p1) &&
                        !cond_match(c, &f))
                        return 0;
                }
            }
        }
    }

    if (s->form == CUSTOM_FORM_NORMAL) {
        win_opts[win_n][0] = s->pair_tile;
        win_opts[win_n][1] = CUSTOM_WAIT_TANKI;
        win_opts[win_n][2] = -1;
        win_n++;
        for (i = 0; i < 4; i++) {
            if (s->groups_kind[i] == 1) {
                win_opts[win_n][0] = s->groups_tile[i];
                win_opts[win_n][1] = CUSTOM_WAIT_SHANPON;
                win_opts[win_n][2] = i;
                win_n++;
            } else {
                int pos;
                for (pos = 0; pos < 3; pos++) {
                    int wait;
                    if (pos == 1) wait = CUSTOM_WAIT_KANCHAN;
                    else if (pos == 0)
                        wait = s->groups_tile[i] % 9 == 6
                             ? CUSTOM_WAIT_PENCHAN : CUSTOM_WAIT_RYANMEN;
                    else
                        wait = s->groups_tile[i] % 9 == 0
                             ? CUSTOM_WAIT_PENCHAN : CUSTOM_WAIT_RYANMEN;
                    win_opts[win_n][0] = s->groups_tile[i] + pos;
                    win_opts[win_n][1] = wait;
                    win_opts[win_n][2] = i;
                    win_n++;
                }
            }
        }
    } else {
        /* 七対子・国士: 含まれる牌種それぞれが単騎待ちの和了牌候補 */
        int t;
        for (t = 0; t < 34; t++) {
            if (s->counts[t] <= 0) continue;
            win_opts[win_n][0] = t;
            win_opts[win_n][1] = CUSTOM_WAIT_TANKI;
            win_opts[win_n][2] = -1;
            win_n++;
        }
    }

    for (w = 0; w < win_n; w++) {
        int win_tile = win_opts[w][0];
        int wait = win_opts[w][1];
        int win_group = win_opts[w][2];
        int meld_mask, open_mask, kan_mask;
        int kan_lo, kan_hi;
        /* 同じ面子の重複による同じ和了解釈は飛ばす */
        int dup = 0, u;
        for (u = 0; u < w; u++) {
            if (win_opts[u][0] != win_tile || win_opts[u][1] != wait)
                continue;
            if (win_group < 0 && win_opts[u][2] < 0) dup = 1;
            if (win_group >= 0 && win_opts[u][2] >= 0 &&
                s->groups_kind[win_opts[u][2]] ==
                    s->groups_kind[win_group] &&
                s->groups_tile[win_opts[u][2]] ==
                    s->groups_tile[win_group])
                dup = 1;
        }
        if (dup) continue;
        if (has_cond(s->y, CUSTOM_COND_WAIT, 0) ||
            has_cond(s->y, CUSTOM_COND_WAIT, 1) ||
            has_cond(s->y, CUSTOM_COND_WAIT, 2) ||
            has_cond(s->y, CUSTOM_COND_WAIT, 3) ||
            has_cond(s->y, CUSTOM_COND_WAIT, 4)) {
            int wait_ok = 1, k;
            for (k = 0; k < s->y->cond_count; k++)
                if (s->y->conds[k].type == CUSTOM_COND_WAIT &&
                    s->y->conds[k].p1 != wait)
                    wait_ok = 0;
            if (!wait_ok) continue;
        }
        if (--s->budget < 0) return 0;

        cond_range(s->y, CUSTOM_COND_KAN_COUNT, 4, &kan_lo, &kan_hi);
        if (s->ctx.situation_flags & CUSTOM_SIT_RINSHAN)
            if (kan_lo < 1) kan_lo = 1;

        for (meld_mask = 0; meld_mask < 16; meld_mask++) {
            if (s->form != CUSTOM_FORM_NORMAL && meld_mask != 0) continue;
            if (popcount4(meld_mask) != s->ctx.meld_count) continue;
            for (open_mask = meld_mask; ; open_mask =
                     (open_mask - 1) & meld_mask) {
                int ok = 1;
                if (s->ctx.menzen && open_mask != 0) ok = 0;
                if (!s->ctx.menzen && open_mask == 0) ok = 0;
                /* 明かでない副露は暗槓だけ (順子は不可) */
                for (i = 0; i < 4 && ok; i++) {
                    if ((meld_mask & (1 << i)) &&
                        !(open_mask & (1 << i)) &&
                        s->groups_kind[i] == 0)
                        ok = 0;
                }
                if (ok) {
                    for (kan_mask = 0; kan_mask < 16; kan_mask++) {
                        CustomFeatures f;
                        int kan_n = popcount4(kan_mask);
                        if (kan_n < kan_lo || kan_n > kan_hi) continue;
                        /* 槓子は副露 (暗槓含む) として数える。
                           明かでない副露は必ず槓子 */
                        if (kan_mask & ~meld_mask) continue;
                        if ((meld_mask & ~open_mask) & ~kan_mask)
                            continue;
                        ok = 1;
                        for (i = 0; i < 4; i++)
                            if ((kan_mask & (1 << i)) &&
                                s->groups_kind[i] != 1)
                                ok = 0;
                        if (!ok) continue;

                        memset(&f, 0, sizeof(f));
                        f.form = s->form;
                        f.group_count =
                            s->form == CUSTOM_FORM_NORMAL ? 4 : 0;
                        for (i = 0; i < f.group_count; i++) {
                            f.groups[i].kind = s->groups_kind[i];
                            f.groups[i].tile = s->groups_tile[i];
                            f.groups[i].meld =
                                (meld_mask & (1 << i)) != 0;
                            f.groups[i].kan =
                                (kan_mask & (1 << i)) != 0;
                            if (s->groups_kind[i] == 1) {
                                f.groups[i].closed =
                                    !(open_mask & (1 << i)) &&
                                    (s->ctx.is_tsumo || i != win_group);
                            } else {
                                f.groups[i].closed =
                                    !(open_mask & (1 << i));
                            }
                        }
                        f.pair_tile = s->pair_tile;
                        memcpy(f.counts, s->counts, sizeof(f.counts));
                        f.wait = wait;
                        f.menzen = s->ctx.menzen;
                        f.is_tsumo = s->ctx.is_tsumo;
                        f.riichi = s->ctx.riichi;
                        f.meld_count = s->ctx.meld_count;
                        f.open_meld_count = popcount4(open_mask);
                        f.situation_flags = s->ctx.situation_flags;
                        if (has_existing)
                            basic_yaku_masks(s, &f, win_tile);
                        if (custom_yaku_match(s->y, &f)) {
                            int t, pos = 0;
                            for (t = 0; t < 34; t++) {
                                int k;
                                for (k = 0; k < s->counts[t]; k++)
                                    s->example[pos++] = t;
                            }
                            s->example_win = -1;
                            for (i = 0; i < 14; i++)
                                if (s->example[i] == win_tile) {
                                    s->example_win = i;
                                    break;
                                }
                            s->found = 1;
                            return 1;
                        }
                    }
                }
                if (open_mask == 0) break;
            }
        }
    }
    return 0;
}

/* 通常形: 面子4つを非減少順に選ぶ DFS */
static int example_dfs_normal(ExampleSearch *s, int depth, int start)
{
    int i;
    if (s->found || s->budget < 0) return s->found;
    if (depth == 4) {
        int pair;
        for (pair = 0; pair < 34; pair++) {
            if (!s->allowed[pair]) continue;
            if (s->counts[pair] + 2 > 4) continue;
            s->counts[pair] += 2;
            s->pair_tile = pair;
            if (example_check_leaf(s)) return 1;
            s->counts[pair] -= 2;
            if (s->budget < 0) return 0;
        }
        return 0;
    }
    for (i = start; i < s->type_count; i++) {
        int kind = s->type_kind[i];
        int tile = s->type_tile[i];
        int shuntsu_n = 0, pon_n = 0, d;
        int lo, hi;
        if (--s->budget < 0) return 0;
        if (kind == 0) {
            if (s->counts[tile] >= 4 || s->counts[tile + 1] >= 4 ||
                s->counts[tile + 2] >= 4)
                continue;
        } else if (s->counts[tile] + 3 > 4) {
            continue;
        }
        /* 面子数の範囲で枝刈り */
        for (d = 0; d < depth; d++)
            if (s->groups_kind[d] == 0) shuntsu_n++; else pon_n++;
        if (kind == 0) shuntsu_n++; else pon_n++;
        cond_range(s->y, CUSTOM_COND_SHUNTSU_COUNT, 4, &lo, &hi);
        if (shuntsu_n > hi || shuntsu_n + (3 - depth) < lo) continue;
        cond_range(s->y, CUSTOM_COND_PON_COUNT, 4, &lo, &hi);
        if (pon_n > hi || pon_n + (3 - depth) < lo) continue;

        s->groups_kind[depth] = kind;
        s->groups_tile[depth] = tile;
        if (kind == 0) {
            s->counts[tile]++; s->counts[tile + 1]++;
            s->counts[tile + 2]++;
        } else {
            s->counts[tile] += 3;
        }
        if (example_dfs_normal(s, depth + 1, i)) return 1;
        if (kind == 0) {
            s->counts[tile]--; s->counts[tile + 1]--;
            s->counts[tile + 2]--;
        } else {
            s->counts[tile] -= 3;
        }
        if (s->budget < 0) return 0;
    }
    return 0;
}

/* 七対子: 対子7種を選ぶ DFS */
static int example_dfs_chiitoi(ExampleSearch *s, int depth, int start)
{
    int t;
    if (s->found || s->budget < 0) return s->found;
    if (depth == 7) {
        s->pair_tile = -1;
        return example_check_leaf(s);
    }
    for (t = start; t < 34; t++) {
        if (!s->allowed[t]) continue;
        if (--s->budget < 0) return 0;
        s->counts[t] += 2;
        if (example_dfs_chiitoi(s, depth + 1, t + 1)) return 1;
        s->counts[t] -= 2;
        if (s->budget < 0) return 0;
    }
    return 0;
}

static int example_search_form(ExampleSearch *s, int form, int suit_hint)
{
    int t;
    s->form = form;
    memset(s->counts, 0, sizeof(s->counts));
    if (form == CUSTOM_FORM_NORMAL) {
        /* 面子候補を作る。刻子を優先すべき条件では刻子を先に並べる */
        int pon_first = 0;
        int lo, hi, pass;
        cond_range(s->y, CUSTOM_COND_PON_COUNT, 4, &lo, &hi);
        if (lo >= 3) pon_first = 1;
        cond_range(s->y, CUSTOM_COND_ANKOU_COUNT, 4, &lo, &hi);
        if (lo >= 3) pon_first = 1;
        cond_range(s->y, CUSTOM_COND_KAN_COUNT, 4, &lo, &hi);
        if (lo >= 2) pon_first = 1;
        if (wants_existing(s->y, 7) || wants_existing(s->y, 8) ||
            wants_existing(s->y, 12) || wants_existing(s->y, 24) ||
            wants_existing(s->y, 28))
            pon_first = 1;
        s->type_count = 0;
        for (pass = 0; pass < 2; pass++) {
            int kind = (pass == 0) == pon_first ? 1 : 0;
            int suit_order[4];
            int so, rank;
            /* 数字を外側・色を内側に並べる (多色の形が早く出る)。
               色は使用色を優先し、字牌は最後 */
            suit_order[0] = suit_hint >= 0 ? suit_hint : 0;
            suit_order[1] = (suit_order[0] + 1) % 3;
            suit_order[2] = (suit_order[0] + 2) % 3;
            suit_order[3] = 3;
            for (rank = 0; rank < 9; rank++) {
                for (so = 0; so < 4; so++) {
                    int suit = suit_order[so];
                    if (suit == 3) {
                        if (kind == 0 || rank > 6) continue;
                        t = 27 + rank;
                    } else {
                        t = suit * 9 + rank;
                    }
                    if (kind == 0) {
                        if (rank > 6) continue;
                        if (!s->allowed[t] || !s->allowed[t + 1] ||
                            !s->allowed[t + 2])
                            continue;
                    } else if (!s->allowed[t]) {
                        continue;
                    }
                    s->type_kind[s->type_count] = kind;
                    s->type_tile[s->type_count] = t;
                    s->type_count++;
                }
            }
        }
        return example_dfs_normal(s, 0, 0);
    }
    if (form == CUSTOM_FORM_CHIITOI)
        return example_dfs_chiitoi(s, 0, 0);
    /* 国士無双: 13種 + 雀頭1種 */
    {
        static const int yaochu[13] = {
            0, 8, 9, 17, 18, 26, 27, 28, 29, 30, 31, 32, 33
        };
        int i;
        for (i = 0; i < 13; i++) {
            if (!s->allowed[yaochu[i]]) return 0;
            s->counts[yaochu[i]] = 1;
        }
        for (i = 0; i < 13; i++) {
            s->counts[yaochu[i]]++;
            s->pair_tile = yaochu[i];
            if (example_check_leaf(s)) return 1;
            s->counts[yaochu[i]]--;
            if (s->budget < 0) return 0;
        }
        return 0;
    }
}

int custom_yaku_find_example(const CustomYaku *y, int suit_hint,
                             CustomYaku *out_or_same)
{
    ExampleSearch s;
    int i, t;
    int fixed_tsumo = -1, fixed_menzen = -1, riichi_fixed = 0;
    int situation = 0;
    int form_fixed = -1;
    int meld_lo, meld_hi, kan_lo, kan_hi;
    int suit_lo, suit_hi;
    int honors_include = 0, honors_exclude = 0;
    int has_number_range = 0;
    int base_allowed[34];
    ExampleCtx variants[6];
    int variant_n = 0;
    struct { int suit; int honors; int multi; } phases[8];
    int phase_n = 0;
    int forms[3], form_n = 0;
    int vi, pi, fi;

    if (!y || !out_or_same) return 0;
    if (out_or_same != y) *out_or_same = *y;
    for (i = 0; i < 14; i++) out_or_same->example[i] = -1;
    out_or_same->example_win = -1;
    if (!custom_yaku_valid(y)) return 0;
    if (suit_hint < 0 || suit_hint > 2) suit_hint = -1;

    /* 条件から文脈の固定値を集める */
    for (i = 0; i < y->cond_count; i++) {
        const CustomCond *c = &y->conds[i];
        switch (c->type) {
        case CUSTOM_COND_FORM:
            if (form_fixed >= 0 && form_fixed != c->p1) return 0;
            form_fixed = c->p1;
            break;
        case CUSTOM_COND_TSUMO_RON:
            if (fixed_tsumo >= 0 && fixed_tsumo != c->p1) return 0;
            fixed_tsumo = c->p1;
            break;
        case CUSTOM_COND_MENZEN:
            if (fixed_menzen >= 0 && fixed_menzen != c->p1) return 0;
            fixed_menzen = c->p1;
            break;
        case CUSTOM_COND_RIICHI:
            riichi_fixed = 1;
            break;
        case CUSTOM_COND_SITUATION:
            situation |= 1 << c->p1;
            break;
        case CUSTOM_COND_HONORS:
            if (c->p1) honors_include = 1; else honors_exclude = 1;
            break;
        case CUSTOM_COND_NUMBER_RANGE:
            has_number_range = 1;
            break;
        default:
            break;
        }
    }
    if (honors_include && honors_exclude) return 0;

    /* 既存役条件からの含意 */
    if (wants_existing(y, 1) || wants_existing(y, 16) ||
        wants_existing(y, 20) || wants_existing(y, 25) ||
        wants_existing(y, 26) || wants_existing(y, 106) ||
        wants_existing(y, 115) || wants_existing(y, 116) ||
        wants_existing(y, 133)) {
        if (fixed_tsumo == 0) return 0;
        fixed_tsumo = 1;
    }
    if (wants_existing(y, 19) || wants_existing(y, 21) ||
        wants_existing(y, 100) || wants_existing(y, 101) ||
        wants_existing(y, 107) || wants_existing(y, 108) ||
        wants_existing(y, 134)) {
        if (fixed_tsumo == 1) return 0;
        fixed_tsumo = 0;
    }
    if (wants_existing(y, 0) || wants_existing(y, 17) ||
        wants_existing(y, 18) || wants_existing(y, 112) ||
        wants_existing(y, 114))
        riichi_fixed = 1;
    if (wants_existing(y, 0) || wants_existing(y, 1) ||
        wants_existing(y, 2) || wants_existing(y, 4) ||
        wants_existing(y, 5) || wants_existing(y, 6) ||
        wants_existing(y, 17) || wants_existing(y, 18) ||
        wants_existing(y, 25) || wants_existing(y, 26) ||
        wants_existing(y, 108) || wants_existing(y, 109) ||
        wants_existing(y, 110) || wants_existing(y, 111) ||
        wants_existing(y, 113) || wants_existing(y, 114) ||
        wants_existing(y, 125) || wants_existing(y, 143) ||
        wants_existing(y, 144)) {
        if (fixed_menzen == 0) return 0;
        fixed_menzen = 1;
    }
    if (wants_existing(y, 20) || wants_existing(y, 106))
        situation |= CUSTOM_SIT_HAITEI;
    if (wants_existing(y, 21) || wants_existing(y, 107))
        situation |= CUSTOM_SIT_HOUTEI;
    if (wants_existing(y, 16) || wants_existing(y, 115) ||
        wants_existing(y, 116) || wants_existing(y, 133))
        situation |= CUSTOM_SIT_RINSHAN;
    if (wants_existing(y, 18)) situation |= CUSTOM_SIT_IPPATSU;
    if (wants_existing(y, 6) || wants_existing(y, 109) ||
        wants_existing(y, 110) || wants_existing(y, 111) ||
        wants_existing(y, 113) || wants_existing(y, 143) ||
        wants_existing(y, 144)) {
        if (form_fixed >= 0 && form_fixed != CUSTOM_FORM_CHIITOI)
            return 0;
        form_fixed = CUSTOM_FORM_CHIITOI;
    }
    if (situation & CUSTOM_SIT_HAITEI) {
        if (fixed_tsumo == 0) return 0;
        fixed_tsumo = 1;
    }
    if (situation & CUSTOM_SIT_RINSHAN) {
        if (fixed_tsumo == 0) return 0;
        fixed_tsumo = 1;
    }
    if (situation & CUSTOM_SIT_HOUTEI) {
        if (fixed_tsumo == 1) return 0;
        fixed_tsumo = 0;
    }
    if (situation & CUSTOM_SIT_IPPATSU) riichi_fixed = 1;
    if (wants_existing(y, 112) &&
        !(situation & (CUSTOM_SIT_HAITEI | CUSTOM_SIT_HOUTEI))) {
        /* 石の上にも三年: 海底/河底のどちらか。ツモ固定なら海底 */
        if (fixed_tsumo == 0) situation |= CUSTOM_SIT_HOUTEI;
        else {
            situation |= CUSTOM_SIT_HAITEI;
            fixed_tsumo = 1;
        }
    }
    if ((situation & CUSTOM_SIT_HAITEI) &&
        (situation & (CUSTOM_SIT_HOUTEI | CUSTOM_SIT_RINSHAN)))
        return 0;
    if (riichi_fixed) {
        if (fixed_menzen == 0) return 0;
        fixed_menzen = 1;
    }

    cond_range(y, CUSTOM_COND_MELD_COUNT, 4, &meld_lo, &meld_hi);
    cond_range(y, CUSTOM_COND_KAN_COUNT, 4, &kan_lo, &kan_hi);
    cond_range(y, CUSTOM_COND_SUIT_COUNT, 3, &suit_lo, &suit_hi);
    if (meld_lo > meld_hi || kan_lo > kan_hi || suit_lo > suit_hi)
        return 0;
    if (wants_existing(y, 102) || wants_existing(y, 135) ||
        wants_existing(y, 136)) {
        /* 十二落抬系: 4副露すべて明か */
        if (fixed_menzen == 1 || meld_hi < 4) return 0;
        fixed_menzen = 0;
        meld_lo = meld_hi = 4;
    }
    if (form_fixed == CUSTOM_FORM_CHIITOI ||
        form_fixed == CUSTOM_FORM_KOKUSHI) {
        int lo, hi;
        if (fixed_menzen == 0 || meld_lo > 0) return 0;
        fixed_menzen = 1;
        meld_hi = 0;
        cond_range(y, CUSTOM_COND_SHUNTSU_COUNT, 4, &lo, &hi);
        if (lo > 0) return 0;
        cond_range(y, CUSTOM_COND_PON_COUNT, 4, &lo, &hi);
        if (lo > 0) return 0;
        cond_range(y, CUSTOM_COND_ANKOU_COUNT, 4, &lo, &hi);
        if (lo > 0) return 0;
        if (kan_lo > 0) return 0;
        for (i = 0; i < y->cond_count; i++) {
            const CustomCond *c = &y->conds[i];
            if (c->type == CUSTOM_COND_SAME_SHUNTSU ||
                c->type == CUSTOM_COND_CONSEC_PON)
                return 0;
            if (c->type == CUSTOM_COND_WAIT &&
                c->p1 != CUSTOM_WAIT_TANKI)
                return 0;
        }
        if (form_fixed == CUSTOM_FORM_KOKUSHI &&
            (suit_hi < 3 || honors_exclude || has_number_range))
            return 0;
    } else {
        int s_lo, s_hi, p_lo, p_hi, a_lo, a_hi;
        cond_range(y, CUSTOM_COND_SHUNTSU_COUNT, 4, &s_lo, &s_hi);
        cond_range(y, CUSTOM_COND_PON_COUNT, 4, &p_lo, &p_hi);
        cond_range(y, CUSTOM_COND_ANKOU_COUNT, 4, &a_lo, &a_hi);
        if (s_lo + p_lo > 4 || s_hi + p_hi < 4) return 0;
        if (a_lo > p_hi || kan_lo > p_hi) return 0;
    }

    /* 文脈候補: 基本形 + 固定されていない次元の代替 */
    {
        ExampleCtx base;
        int cand;
        base.is_tsumo = fixed_tsumo >= 0 ? fixed_tsumo : 1;
        base.riichi = riichi_fixed;
        base.menzen = fixed_menzen >= 0 ? fixed_menzen
                      : (riichi_fixed || form_fixed > 0 ? 1
                         : meld_lo >= 1 ? 0 : 1);
        base.meld_count = meld_lo;
        if (!base.menzen && base.meld_count == 0) base.meld_count = 1;
        if (kan_lo > base.meld_count) base.meld_count = kan_lo;
        if (situation & CUSTOM_SIT_RINSHAN)
            if (base.meld_count < 1) base.meld_count = 1;
        base.situation_flags = situation;
        for (cand = 0; cand < 5; cand++) {
            ExampleCtx v = base;
            int dup = 0, k;
            if (cand == 1) {
                if (fixed_tsumo >= 0) continue;
                v.is_tsumo = !v.is_tsumo;
            } else if (cand == 2) {
                if (riichi_fixed || !v.menzen) continue;
                v.riichi = 1;
            } else if (cand == 3) {
                if (fixed_menzen >= 0 || riichi_fixed ||
                    form_fixed > 0)
                    continue;
                v.menzen = 0;
                if (v.meld_count == 0) v.meld_count = 1;
            } else if (cand == 4) {
                if (!v.menzen || form_fixed > 0 ||
                    v.meld_count >= meld_hi)
                    continue;
                v.meld_count++;
            }
            /* 文脈の整合性 */
            if (v.riichi && !v.menzen) continue;
            if (v.meld_count > meld_hi || v.meld_count > 4) continue;
            if (!v.menzen && v.meld_count == 0) continue;
            if (v.menzen && v.meld_count > kan_hi) continue;
            if ((v.situation_flags & CUSTOM_SIT_HAITEI) && !v.is_tsumo)
                continue;
            if ((v.situation_flags & CUSTOM_SIT_HOUTEI) && v.is_tsumo)
                continue;
            if ((v.situation_flags & CUSTOM_SIT_RINSHAN) &&
                (!v.is_tsumo || v.meld_count < 1))
                continue;
            if ((v.situation_flags & CUSTOM_SIT_IPPATSU) && !v.riichi)
                continue;
            for (k = 0; k < variant_n; k++)
                if (memcmp(&variants[k], &v, sizeof(v)) == 0) dup = 1;
            if (!dup && variant_n < 6) variants[variant_n++] = v;
        }
        if (variant_n == 0) return 0;
    }

    /* 使える牌の基本マスク */
    for (t = 0; t < 34; t++) base_allowed[t] = 1;
    for (i = 0; i < y->cond_count; i++) {
        const CustomCond *c = &y->conds[i];
        if (c->type == CUSTOM_COND_NUMBER_RANGE) {
            for (t = 0; t < 34; t++)
                if (t >= 27 || !rank_in_range(c->p1, t % 9))
                    base_allowed[t] = 0;
        } else if (c->type == CUSTOM_COND_TILE_INCLUDE && !c->p2) {
            base_allowed[c->p1] = 0;
        } else if (c->type == CUSTOM_COND_HONORS && !c->p1) {
            for (t = 27; t < 34; t++) base_allowed[t] = 0;
        }
    }
    if (suit_hi == 0)
        for (t = 0; t < 27; t++) base_allowed[t] = 0;

    /* 探索フェーズ: 1色 → 1色+字牌 → 多色 → 多色+字牌 */
    if (suit_hint >= 0) {
        phases[phase_n].suit = suit_hint;
        phases[phase_n].honors = 0; phases[phase_n].multi = 0; phase_n++;
        phases[phase_n].suit = suit_hint;
        phases[phase_n].honors = 1; phases[phase_n].multi = 0; phase_n++;
        phases[phase_n].suit = -1;
        phases[phase_n].honors = 0; phases[phase_n].multi = 1; phase_n++;
        phases[phase_n].suit = -1;
        phases[phase_n].honors = 1; phases[phase_n].multi = 1; phase_n++;
    } else {
        int suit;
        for (suit = 0; suit < 3; suit++) {
            phases[phase_n].suit = suit;
            phases[phase_n].honors = 0;
            phases[phase_n].multi = 0; phase_n++;
        }
        for (suit = 0; suit < 3; suit++) {
            /* phase_n は最大8: 1色+字牌は萬だけ先に試し、残りは多色で */
            if (suit > 0) break;
            phases[phase_n].suit = suit;
            phases[phase_n].honors = 1;
            phases[phase_n].multi = 0; phase_n++;
        }
        phases[phase_n].suit = -1;
        phases[phase_n].honors = 0; phases[phase_n].multi = 1; phase_n++;
        phases[phase_n].suit = -1;
        phases[phase_n].honors = 1; phases[phase_n].multi = 1; phase_n++;
    }

    if (form_fixed >= 0) {
        forms[form_n++] = form_fixed;
    } else {
        forms[form_n++] = CUSTOM_FORM_NORMAL;
        forms[form_n++] = CUSTOM_FORM_CHIITOI;
        forms[form_n++] = CUSTOM_FORM_KOKUSHI;
    }

    memset(&s, 0, sizeof(s));
    s.y = y;
    s.budget = EXAMPLE_BUDGET;

    /* 探索で届きにくい既存役は種手牌から試す (他の条件も葉で検証する) */
    {
        static const struct {
            int p1;
            int kind[4];
            int tile[4];
            int pair;
        } seeds[] = {
            { 104, {0,0,0,1}, {0,9,18,27}, 31 },      /* 五門斉 */
            { 13,  {1,0,0,1}, {0,1,4,8}, 4 },         /* 九蓮宝燈 */
            { 29,  {1,0,0,1}, {0,1,4,8}, 4 },         /* 純正九蓮宝燈 */
            { 14,  {0,1,1,1}, {19,23,25,32}, 21 },    /* 緑一色 */
            { 129, {0,1,1,1}, {19,23,25,21}, 19 },    /* 純正緑一色 */
            { 145, {1,1,1,1}, {18,22,24,26}, 33 },    /* 紅孔雀 */
            { 146, {0,1,1,1}, {19,23,25,32}, 33 },    /* 紅一点 */
            { 147, {1,1,1,1}, {10,12,16,27}, 28 },    /* 黒一色 */
            { 148, {0,0,0,1}, {0,3,6,27}, 30 },       /* 東北新幹線 */
            { 149, {1,1,1,1}, {10,12,14,27}, 30 },    /* 東北自動車道 */
            { 150, {1,1,1,1}, {13,18,9,27}, 31 },     /* 花鳥風月 */
            { 151, {1,1,1,1}, {27,13,31,9}, 33 },     /* 風花雪月 */
            { 152, {1,1,1,1}, {10,12,16,32}, 27 }     /* 青ノ洞門 */
        };
        int si;
        for (si = 0; si < (int)(sizeof(seeds) / sizeof(seeds[0])) &&
             !s.found; si++) {
            if (!wants_existing(y, seeds[si].p1)) continue;
            if (form_fixed >= 0 && form_fixed != CUSTOM_FORM_NORMAL)
                continue;
            for (vi = 0; vi < variant_n && !s.found; vi++) {
                int g;
                s.ctx = variants[vi];
                s.form = CUSTOM_FORM_NORMAL;
                memset(s.counts, 0, sizeof(s.counts));
                for (g = 0; g < 4; g++) {
                    s.groups_kind[g] = seeds[si].kind[g];
                    s.groups_tile[g] = seeds[si].tile[g];
                    if (seeds[si].kind[g] == 0) {
                        s.counts[seeds[si].tile[g]]++;
                        s.counts[seeds[si].tile[g] + 1]++;
                        s.counts[seeds[si].tile[g] + 2]++;
                    } else {
                        s.counts[seeds[si].tile[g]] += 3;
                    }
                }
                s.pair_tile = seeds[si].pair;
                s.counts[seeds[si].pair] += 2;
                example_check_leaf(&s);
            }
        }
    }
    for (vi = 0; vi < variant_n && !s.found; vi++) {
        s.ctx = variants[vi];
        for (pi = 0; pi < phase_n && !s.found; pi++) {
            int ok = 1;
            if (honors_include && !phases[pi].honors) continue;
            if (suit_lo >= 2 && !phases[pi].multi) continue;
            if (suit_hi <= 1 && phases[pi].multi) continue;
            if (has_number_range && phases[pi].honors) continue;
            for (t = 0; t < 34; t++) {
                s.allowed[t] = base_allowed[t];
                if (!phases[pi].multi && t < 27 &&
                    t / 9 != phases[pi].suit)
                    s.allowed[t] = 0;
                if (t >= 27 && !phases[pi].honors)
                    s.allowed[t] = 0;
            }
            /* 含む指定の牌がこのフェーズで使えるか */
            for (i = 0; i < y->cond_count && ok; i++) {
                const CustomCond *c = &y->conds[i];
                if (c->type == CUSTOM_COND_TILE_INCLUDE && c->p2 &&
                    !s.allowed[c->p1])
                    ok = 0;
                if (c->type == CUSTOM_COND_HONORS && c->p1) {
                    int any = 0;
                    for (t = 27; t < 34; t++)
                        if (s.allowed[t]) any = 1;
                    if (!any) ok = 0;
                }
            }
            if (!ok) continue;
            for (fi = 0; fi < form_n && !s.found; fi++) {
                if (example_search_form(&s, forms[fi], suit_hint))
                    break;
                if (s.budget < 0) break;
            }
            if (s.budget < 0) break;
        }
        if (s.budget < 0) break;
    }
    if (!s.found) return 0;
    for (i = 0; i < 14; i++) out_or_same->example[i] = s.example[i];
    out_or_same->example_win = s.example_win;
    return 1;
}
