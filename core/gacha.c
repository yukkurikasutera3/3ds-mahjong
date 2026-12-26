/*
 * gacha.c - 雀玉ガチャの抽選・所持・保存 (core/gacha.h 参照)
 * 乱数はガチャ専用の xorshift32 を状態に持ち、引くたびに進める。
 * 消費・結果・所持・天井カウンタ・種は gacha_pull の中で確定し、
 * UI側は演出を始める前に保存する (電源断で結果が変わらない)。
 */
#include "gacha.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define V GACHA_KIND_VOICE
#define T GACHA_KIND_TILE
#define B GACHA_KIND_BUTTON
#define Ti GACHA_KIND_TITLE
#define C GACHA_KIND_CPU
#define F GACHA_KIND_FELT
#define UR GACHA_RARITY_UR
#define SSR GACHA_RARITY_SSR
#define SR GACHA_RARITY_SR
#define R GACHA_RARITY_R
#define N GACHA_RARITY_N

/* 景品44個。並びはモックv2の景品一覧どおり (UR→N)。
 * IDは所持ビット互換のため固定。追加は末尾へ足すこと。 */
const GachaPrize g_gacha_prizes[GACHA_PRIZE_COUNT] = {
    /* UR 6個 */
    { V, UR, "ずんだもん", "VOICEVOXの声で役を読み上げ", 6, 0x7AC74F,
      50, 50, 50, 50, "" },
    { T, UR, "白磁・虹箔", "虹色に光る牌", -1, 0xF0E6FF,
      50, 50, 50, 50, "" },
    { B, UR, "虹彩", "虹色のボタン", -1, 0xFF9AD5,
      50, 50, 50, 50, "" },
    { Ti, UR, "雀神", "称号", -1, 0xFFD75E, 50, 50, 50, 50, "" },
    { C, UR, "黒猫の化身", "何を考えているか分からない", -1, 0x2A2438,
      85, 60, 95, 55, "にゃあ (それが答えです)" },
    { F, UR, "星空", "星の見える卓", -1, 0x141C3A,
      50, 50, 50, 50, "" },
    /* SSR 8個 */
    { V, SSR, "はやくち", "速い読み上げ", 5, 0xE8C87A,
      50, 50, 50, 50, "" },
    { V, SSR, "四国めたん", "VOICEVOXの声で役を読み上げ", 7, 0xE88BB0,
      50, 50, 50, 50, "" },
    { V, SSR, "春日部つむぎ", "VOICEVOXの声で役を読み上げ", 8, 0xF0A860,
      50, 50, 50, 50, "" },
    { T, SSR, "漆黒・金箔", "黒地に金の牌", -1, 0x3A3226,
      50, 50, 50, 50, "" },
    { B, SSR, "紫電", "紫に光るボタン", -1, 0x9A5CFF,
      50, 50, 50, 50, "" },
    { Ti, SSR, "天和の申し子", "称号", -1, 0xFFD75E, 50, 50, 50, 50, "" },
    { C, SSR, "攻め姫・朱音", "とにかく押す", -1, 0xC03028,
      95, 20, 55, 70, "降りるという選択肢はありません" },
    { F, SSR, "黒曜", "黒い卓", -1, 0x181820, 50, 50, 50, 50, "" },
    /* SR 9個 */
    { V, SR, "あまい", "さらに高い声", 2, 0xF2B8C6,
      50, 50, 50, 50, "" },
    { V, SR, "ひくい", "低い声", 4, 0x8AA0C0, 50, 50, 50, 50, "" },
    { T, SR, "朱塗り", "朱色の牌", -1, 0xE8A090, 50, 50, 50, 50, "" },
    { T, SR, "蒼氷", "氷のような青い牌", -1, 0xB8D8F0,
      50, 50, 50, 50, "" },
    { B, SR, "朱雀", "赤いボタン", -1, 0xE04030, 50, 50, 50, 50, "" },
    { Ti, SR, "読みの鬼", "称号", -1, 0xC0D8FF, 50, 50, 50, 50, "" },
    { C, SR, "守り屋・亀田", "降り上手", -1, 0x4A7A5A,
      25, 90, 70, 30, "ここは降りるのが勝ち筋です" },
    { C, SR, "読み師・梟", "待ちをよく読む", -1, 0x6A5A8A,
      45, 65, 90, 40, "その牌、見えていますよ" },
    { F, SR, "深紫", "紫の卓", -1, 0x2E1F4A, 50, 50, 50, 50, "" },
    /* R 12個 */
    { V, R, "ふつう", "高さを変えない素の声", 1, 0xD8D0C0,
      50, 50, 50, 50, "" },
    { V, R, "おちつき", "少し低くゆっくり", 3, 0xA8B8A8,
      50, 50, 50, 50, "" },
    { T, R, "桜吹雪", "桜色の牌", -1, 0xF6CBD8, 50, 50, 50, 50, "" },
    { T, R, "藍鉄", "藍色の牌", -1, 0x9AB4D8, 50, 50, 50, 50, "" },
    { B, R, "瑠璃青", "青いボタン", -1, 0x3050C8, 50, 50, 50, 50, "" },
    { B, R, "若葉", "緑のボタン", -1, 0x58B058, 50, 50, 50, 50, "" },
    { Ti, R, "ドラ職人", "称号", -1, 0xFFE8A0, 50, 50, 50, 50, "" },
    { Ti, R, "鳴き上手", "称号", -1, 0xFFE8A0, 50, 50, 50, 50, "" },
    { C, R, "鳴き屋・カラス", "よく鳴く", -1, 0x303038,
      60, 35, 40, 95, "鳴ける牌は鳴く、それだけです" },
    { C, R, "速攻・疾風", "早い和了を狙う", -1, 0x58A8C8,
      80, 30, 35, 75, "速さこそ正義です" },
    { F, R, "藍染め", "藍色の卓", -1, 0x1E3458, 50, 50, 50, 50, "" },
    { F, R, "酒蔵", "茶色の卓", -1, 0x4A3420, 50, 50, 50, 50, "" },
    /* N 9個 */
    { T, N, "若竹", "竹色の牌", -1, 0xC8E0B8, 50, 50, 50, 50, "" },
    { B, N, "灰銀", "銀色のボタン", -1, 0xB8BCC4, 50, 50, 50, 50, "" },
    { Ti, N, "流局の達人", "称号", -1, 0xD8D8D8, 50, 50, 50, 50, "" },
    { Ti, N, "一発屋", "称号", -1, 0xD8D8D8, 50, 50, 50, 50, "" },
    { Ti, N, "安全第一", "称号", -1, 0xD8D8D8, 50, 50, 50, 50, "" },
    { C, N, "新人・ぴよ", "よく振る", -1, 0xF0D060,
      55, 15, 15, 60, "えっと、これ切って大丈夫ですか" },
    { C, N, "おっとり・ぽん太", "のんびり打つ", -1, 0xC8A878,
      30, 55, 30, 45, "まあまあ、ゆっくりいきましょう" },
    { F, N, "浅葱", "淡い青緑の卓", -1, 0x2A5A58, 50, 50, 50, 50, "" },
    { F, N, "灰桜", "灰がかった桜色の卓", -1, 0x5A4A52,
      50, 50, 50, 50, "" },
};

const char *gacha_kind_name(int kind)
{
    static const char *const names[GACHA_KIND_COUNT] = {
        "ボイス", "牌デザイン", "ボタン色", "称号", "CPUキャラ", "卓背景"
    };
    if (kind < 0 || kind >= GACHA_KIND_COUNT) return "?";
    return names[kind];
}

const char *gacha_rarity_name(int rarity)
{
    static const char *const names[GACHA_RARITY_COUNT] = {
        "N", "R", "SR", "SSR", "UR"
    };
    if (rarity < 0 || rarity >= GACHA_RARITY_COUNT) return "?";
    return names[rarity];
}

int gacha_rarity_rate10(int rarity)
{
    /* パーセント×10: N50.0 R34.5 SR12.0 SSR3.0 UR0.5 */
    static const int rates[GACHA_RARITY_COUNT] = { 500, 345, 120, 30, 5 };
    if (rarity < 0 || rarity >= GACHA_RARITY_COUNT) return 0;
    return rates[rarity];
}

int gacha_refund(int rarity)
{
    static const int refunds[GACHA_RARITY_COUNT] = {
        10, 30, 100, 300, 1000
    };
    if (rarity < 0 || rarity >= GACHA_RARITY_COUNT) return 0;
    return refunds[rarity];
}

int gacha_rarity_count(int rarity)
{
    int i, n = 0;
    for (i = 0; i < GACHA_PRIZE_COUNT; i++)
        if (g_gacha_prizes[i].rarity == rarity) n++;
    return n;
}

static uint32_t rng_next(GachaState *s)
{
    uint32_t x = s->seed ? s->seed : 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s->seed = x ? x : 0x9E3779B9u;
    return s->seed;
}

/* 0..n-1 (n>0)。偏りはガチャ用途では問題にならない範囲 */
static int rng_below(GachaState *s, int n)
{
    if (n <= 1) return 0;
    return (int)(rng_next(s) % (uint32_t)n);
}

void gacha_init(GachaState *s, uint32_t seed)
{
    int i;
    memset(s, 0, sizeof(*s));
    s->pickup_id = 0; /* ずんだもん */
    s->voice_owned = 1;
    for (i = 0; i < GACHA_KIND_COUNT; i++) s->equip[i] = -1;
    for (i = 0; i < 3; i++) s->cpu_seat[i] = -1;
    s->seed = seed ? seed : 0x9E3779B9u;
}

int gacha_add(GachaState *s, int amount)
{
    int before;
    if (!s || amount <= 0) return 0;
    before = s->jantama;
    s->jantama += amount;
    if (s->jantama > GACHA_JANTAMA_MAX) s->jantama = GACHA_JANTAMA_MAX;
    if (s->jantama < 0) s->jantama = 0;
    return s->jantama - before;
}

int gacha_is_owned(const GachaState *s, int prize_id)
{
    const GachaPrize *p;
    if (!s || prize_id < 0 || prize_id >= GACHA_PRIZE_COUNT) return 0;
    p = &g_gacha_prizes[prize_id];
    if (p->kind == GACHA_KIND_VOICE)
        return p->voice_id >= 0 && (s->voice_owned & (1 << p->voice_id));
    return (s->owned & (1ULL << prize_id)) != 0;
}

int gacha_owned_count(const GachaState *s)
{
    int i, n = 0;
    for (i = 0; i < GACHA_PRIZE_COUNT; i++)
        if (gacha_is_owned(s, i)) n++;
    return n;
}

/* レアリティ抽選。sr_floor=1 ならSR以上確定枠 (10連の10枠目)、
 * ssr_floor=1 ならSSR以上確定枠 (天井)。比率は通常率で正規化する */
static int roll_rarity(GachaState *s, int sr_floor, int ssr_floor)
{
    int lo = ssr_floor ? GACHA_RARITY_SSR
           : sr_floor ? GACHA_RARITY_SR : GACHA_RARITY_N;
    int total = 0, r, acc = 0, i;
    for (i = lo; i < GACHA_RARITY_COUNT; i++)
        total += gacha_rarity_rate10(i);
    r = rng_below(s, total);
    for (i = lo; i < GACHA_RARITY_COUNT; i++) {
        acc += gacha_rarity_rate10(i);
        if (r < acc) return i;
    }
    return GACHA_RARITY_UR;
}

static int roll_prize(GachaState *s, int rarity)
{
    int ids[GACHA_PRIZE_COUNT], n = 0, i;
    /* UR枠の50%はピックアップ */
    if (rarity == GACHA_RARITY_UR && s->pickup_id >= 0 &&
        s->pickup_id < GACHA_PRIZE_COUNT &&
        g_gacha_prizes[s->pickup_id].rarity == GACHA_RARITY_UR &&
        rng_below(s, 2) == 0)
        return s->pickup_id;
    for (i = 0; i < GACHA_PRIZE_COUNT; i++)
        if (g_gacha_prizes[i].rarity == rarity) ids[n++] = i;
    return ids[rng_below(s, n)];
}

static void grant(GachaState *s, int prize_id, GachaResult *out)
{
    const GachaPrize *p = &g_gacha_prizes[prize_id];
    out->prize_id = prize_id;
    if (gacha_is_owned(s, prize_id)) {
        out->is_new = 0;
        out->refund = gacha_refund(p->rarity);
        gacha_add(s, out->refund);
    } else {
        out->is_new = 1;
        out->refund = 0;
        if (p->kind == GACHA_KIND_VOICE) {
            if (p->voice_id >= 0) s->voice_owned |= 1 << p->voice_id;
        } else {
            s->owned |= 1ULL << prize_id;
        }
    }
}

int gacha_pull(GachaState *s, int count, GachaResult *out)
{
    int cost, i;
    if (!s || !out || (count != 1 && count != 10)) return 0;
    cost = count == 10 ? GACHA_TEN_COST : GACHA_SINGLE_COST;
    if (s->jantama < cost) return 0;
    s->jantama -= cost;
    for (i = 0; i < count; i++) {
        int ssr_floor = s->pity >= GACHA_PITY_LIMIT - 1;
        int sr_floor = count == 10 && i == 9;
        int rarity = roll_rarity(s, sr_floor, ssr_floor);
        int prize = roll_prize(s, rarity);
        grant(s, prize, &out[i]);
        s->total_pulls++;
        s->exchange_pulls++;
        if (rarity >= GACHA_RARITY_SSR) s->pity = 0;
        else s->pity++;
    }
    return 1;
}

int gacha_exchange_ur(GachaState *s, int prize_id, GachaResult *out)
{
    if (!s || !out || prize_id < 0 || prize_id >= GACHA_PRIZE_COUNT)
        return 0;
    if (g_gacha_prizes[prize_id].rarity != GACHA_RARITY_UR) return 0;
    if (s->exchange_pulls < GACHA_EXCHANGE_PULLS) return 0;
    s->exchange_pulls -= GACHA_EXCHANGE_PULLS;
    grant(s, prize_id, out);
    return 1;
}

int gacha_toggle_equip(GachaState *s, int prize_id)
{
    int kind;
    if (!s || prize_id < 0 || prize_id >= GACHA_PRIZE_COUNT) return -2;
    if (!gacha_is_owned(s, prize_id)) return -2;
    kind = g_gacha_prizes[prize_id].kind;
    s->equip[kind] = s->equip[kind] == prize_id ? -1 : prize_id;
    return s->equip[kind];
}

int gacha_daily_bonus(GachaState *s, int today)
{
    if (!s || today <= s->daily) return 0;
    s->daily = today;
    gacha_add(s, 200);
    return 1;
}

/* ---------- 保存形式 ---------- */

int gacha_serialize(const GachaState *s, char *buf, size_t cap)
{
    int n;
    if (!s || !buf || cap == 0) return 0;
    n = snprintf(buf, cap,
        "jantama=%d\npity=%d\nexchange=%d\ntotal=%d\npickup=%d\n"
        "owned=%llx\nvoice_owned=%d\n"
        "equip=%d,%d,%d,%d,%d,%d\ncpu_per_seat=%d\ncpu_seat=%d,%d,%d\n"
        "seed=%u\ndaily=%d\n",
        s->jantama, s->pity, s->exchange_pulls, s->total_pulls,
        s->pickup_id, (unsigned long long)s->owned, s->voice_owned,
        s->equip[0], s->equip[1], s->equip[2], s->equip[3],
        s->equip[4], s->equip[5], s->cpu_per_seat,
        s->cpu_seat[0], s->cpu_seat[1], s->cpu_seat[2],
        (unsigned)s->seed, s->daily);
    if (n < 0) return 0;
    if ((size_t)n >= cap) return (int)cap - 1;
    return n;
}

static int parse_ints(const char *p, int *out, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        char *end;
        long v = strtol(p, &end, 10);
        if (end == p) return 0;
        out[i] = (int)v;
        p = end;
        if (*p == ',') p++;
    }
    return 1;
}

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

void gacha_parse(GachaState *s, const char *text)
{
    const char *p;
    if (!s) return;
    gacha_init(s, 0x9E3779B9u);
    if (!text) return;
    p = text;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        char line[160];
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = '\0';
        if (!strncmp(line, "jantama=", 8))
            s->jantama = clampi(atoi(line + 8), 0, GACHA_JANTAMA_MAX);
        else if (!strncmp(line, "pity=", 5))
            s->pity = clampi(atoi(line + 5), 0, GACHA_PITY_LIMIT - 1);
        else if (!strncmp(line, "exchange=", 9))
            s->exchange_pulls = clampi(atoi(line + 9), 0, 1000000);
        else if (!strncmp(line, "total=", 6))
            s->total_pulls = clampi(atoi(line + 6), 0, 1000000);
        else if (!strncmp(line, "pickup=", 7)) {
            int v = atoi(line + 7);
            if (v >= 0 && v < GACHA_PRIZE_COUNT &&
                g_gacha_prizes[v].rarity == GACHA_RARITY_UR)
                s->pickup_id = v;
        } else if (!strncmp(line, "owned=", 6)) {
            s->owned = strtoull(line + 6, NULL, 16) &
                       ((GACHA_PRIZE_COUNT >= 64) ? ~0ULL
                        : ((1ULL << GACHA_PRIZE_COUNT) - 1ULL));
        } else if (!strncmp(line, "voice_owned=", 12))
            s->voice_owned = (atoi(line + 12) & 0x1FF) | 1;
        else if (!strncmp(line, "equip=", 6)) {
            int v[GACHA_KIND_COUNT], i;
            if (parse_ints(line + 6, v, GACHA_KIND_COUNT))
                for (i = 0; i < GACHA_KIND_COUNT; i++)
                    s->equip[i] = v[i] >= 0 && v[i] < GACHA_PRIZE_COUNT &&
                                  g_gacha_prizes[v[i]].kind == i
                                  ? v[i] : -1;
        } else if (!strncmp(line, "cpu_per_seat=", 13))
            s->cpu_per_seat = !!atoi(line + 13);
        else if (!strncmp(line, "cpu_seat=", 9)) {
            int v[3], i;
            if (parse_ints(line + 9, v, 3))
                for (i = 0; i < 3; i++)
                    s->cpu_seat[i] =
                        v[i] >= 0 && v[i] < GACHA_PRIZE_COUNT &&
                        g_gacha_prizes[v[i]].kind == GACHA_KIND_CPU
                        ? v[i] : -1;
        } else if (!strncmp(line, "seed=", 5)) {
            uint32_t v = (uint32_t)strtoul(line + 5, NULL, 10);
            if (v) s->seed = v;
        } else if (!strncmp(line, "daily=", 6))
            s->daily = clampi(atoi(line + 6), 0, 99999999);
        if (!eol) break;
        p = eol + 1;
    }
    /* 未所持の装備は既定へ戻す (壊れた保存への防御) */
    {
        int i;
        for (i = 0; i < GACHA_KIND_COUNT; i++)
            if (s->equip[i] >= 0 && !gacha_is_owned(s, s->equip[i]))
                s->equip[i] = -1;
        for (i = 0; i < 3; i++)
            if (s->cpu_seat[i] >= 0 &&
                !gacha_is_owned(s, s->cpu_seat[i]))
                s->cpu_seat[i] = -1;
    }
}

/* ---------- CPU性格 ---------- */

static int g_persona_ids[4] = { -1, -1, -1, -1 };

void gacha_set_cpu_personas(const int prize_ids[4])
{
    int i;
    for (i = 0; i < 4; i++) {
        int id = prize_ids ? prize_ids[i] : -1;
        g_persona_ids[i] =
            id >= 0 && id < GACHA_PRIZE_COUNT &&
            g_gacha_prizes[id].kind == GACHA_KIND_CPU ? id : -1;
    }
}

void gacha_cpu_persona(int player, int *attack, int *defense,
                       int *read, int *naki)
{
    const GachaPrize *p = NULL;
    if (player >= 0 && player < 4 && g_persona_ids[player] >= 0)
        p = &g_gacha_prizes[g_persona_ids[player]];
    if (attack) *attack = p ? p->attack : 50;
    if (defense) *defense = p ? p->defense : 50;
    if (read) *read = p ? p->read : 50;
    if (naki) *naki = p ? p->naki : 50;
}
