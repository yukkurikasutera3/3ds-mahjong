/*
 * machiate.c - 待ち牌あて (1人モード) の問題生成・判定
 * (machiate.h 参照)
 *
 * 問題候補は固定リストではなく生成方式。和了形からの変形
 * (1枚抜いて聴牌にする)、清一色寄り、七対子・国士寄り、
 * 副露あり等の複数系統を乱数で切り替え、全ての待ちを計算して
 * 難易度条件に合うものだけを出題する。
 */
#include <string.h>
#include "machiate.h"

/* ---------- 乱数 (xorshift32、何切ると同じ方式) ---------- */

void mj_machiate_rng_seed(MjMachiateRng *rng, uint32_t seed)
{
    if (!rng) return;
    rng->state = seed ? seed : 0x9E3779B9u;
    mj_machiate_rng_next(rng);
    mj_machiate_rng_next(rng);
}

uint32_t mj_machiate_rng_next(MjMachiateRng *rng)
{
    uint32_t x;
    if (!rng) return 0;
    x = rng->state ? rng->state : 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng->state = x;
    return x;
}

static int rng_below(MjMachiateRng *rng, int n)
{
    if (n <= 1) return 0;
    return (int)(mj_machiate_rng_next(rng) % (uint32_t)n);
}

static int rng_chance(MjMachiateRng *rng, int percent)
{
    return rng_below(rng, 100) < percent;
}

/* ---------- 牌集合 ---------- */

int mj_machiate_tile_allowed(int type, int tile)
{
    if (tile < 0 || tile >= MJ_TILES34) return 0;
    if (type == MJ_MACHIATE_SANMA) {
        if (tile >= 1 && tile <= 7) return 0;  /* 萬子2-8は無い */
        if (tile == 30) return 0;              /* 北は抜きドラ */
    }
    return 1;
}

static int allowed_tiles(int type, int out[MJ_TILES34])
{
    int t, n = 0;
    for (t = 0; t < MJ_TILES34; t++)
        if (mj_machiate_tile_allowed(type, t)) out[n++] = t;
    return n;
}

int mj_machiate_meld_tiles(const MjMachiateMeld *meld, int out[4])
{
    int i, n;
    if (!meld || !out) return 0;
    if (meld->kind == MJ_MACHIATE_MELD_CHI) {
        for (i = 0; i < 3; i++) out[i] = meld->tile + i;
        return 3;
    }
    n = (meld->kind == MJ_MACHIATE_MELD_PON) ? 3 : 4;
    for (i = 0; i < n; i++) out[i] = meld->tile;
    return n;
}

/* ---------- 評価 ---------- */

static int popcount64(uint64_t v)
{
    int n = 0;
    while (v) { n += (int)(v & 1ULL); v >>= 1; }
    return n;
}

int mj_machiate_evaluate(const int counts[MJ_TILES34],
                         const MjMachiateMeld *melds, int meld_count,
                         int type, int difficulty, int kita_count,
                         MjMachiateQuestion *out)
{
    int visible[MJ_TILES34];
    int t, i, total = 0;
    if (!counts || !out) return 0;
    if (type != MJ_MACHIATE_YONMA && type != MJ_MACHIATE_SANMA) return 0;
    if (difficulty < 0 || difficulty > 2) return 0;
    if (meld_count < 0 || meld_count > MJ_MACHIATE_MAX_MELDS) return 0;
    if (meld_count > 0 && !melds) return 0;
    if (kita_count < 0 || kita_count > 4) return 0;
    if (type == MJ_MACHIATE_YONMA && kita_count != 0) return 0;

    memset(out, 0, sizeof(*out));
    memset(visible, 0, sizeof(visible));
    for (t = 0; t < MJ_TILES34; t++) {
        if (counts[t] < 0 || counts[t] > 4) return 0;
        if (counts[t] > 0 && !mj_machiate_tile_allowed(type, t)) return 0;
        total += counts[t];
        visible[t] = counts[t];
    }
    if (total != 13 - 3 * meld_count) return 0;

    for (i = 0; i < meld_count; i++) {
        int tiles[4], n, j;
        const MjMachiateMeld *m = &melds[i];
        if (m->kind < MJ_MACHIATE_MELD_CHI ||
            m->kind > MJ_MACHIATE_MELD_KAN_CLOSED) return 0;
        if (m->kind == MJ_MACHIATE_MELD_CHI &&
            (m->tile < 0 || m->tile >= 27 || (m->tile % 9) > 6))
            return 0;
        n = mj_machiate_meld_tiles(m, tiles);
        for (j = 0; j < n; j++) {
            if (!mj_machiate_tile_allowed(type, tiles[j])) return 0;
            visible[tiles[j]]++;
            if (visible[tiles[j]] > 4) return 0;
        }
        out->melds[i] = *m;
    }
    if (type == MJ_MACHIATE_SANMA) {
        visible[30] += kita_count;
        if (visible[30] > 4) return 0;
    }

    out->difficulty = difficulty;
    out->type = type;
    out->meld_count = meld_count;
    out->kita_count = kita_count;
    memcpy(out->counts, counts, sizeof(out->counts));
    for (t = 0; t < MJ_TILES34; t++)
        out->remaining[t] = 4 - visible[t];

    /* 待ちの全列挙: 加えると和了形になる牌。見えている4枚の牌は
     * 残り0枚なので待ちにならない。 */
    out->wait_mask = 0;
    out->wait_kinds = 0;
    out->wait_tiles = 0;
    for (t = 0; t < MJ_TILES34; t++) {
        int c2[MJ_TILES34];
        if (!mj_machiate_tile_allowed(type, t)) continue;
        if (visible[t] >= 4) continue;
        memcpy(c2, counts, sizeof(c2));
        c2[t]++;
        if (mj_shanten34(c2, meld_count) == -1) {
            out->wait_mask |= 1ULL << t;
            out->wait_kinds++;
            out->wait_tiles += out->remaining[t];
        }
    }
    if (out->wait_kinds == 0) return 0;   /* 聴牌していない */

    /* 特殊形の判定 */
    {
        int suit = -1, chinitsu = 1;
        for (t = 0; t < MJ_TILES34; t++) {
            if (visible[t] == 0) continue;
            if (t == 30 && type == MJ_MACHIATE_SANMA) continue;
            if (t >= 27) { chinitsu = 0; break; }
            if (suit < 0) suit = t / 9;
            else if (suit != t / 9) { chinitsu = 0; break; }
        }
        out->is_chinitsu = chinitsu;
    }
    out->is_chiitoi = meld_count == 0 &&
                      mj_shanten34_chiitoi(counts) == 0;
    out->is_kokushi = meld_count == 0 &&
                      mj_shanten34_kokushi(counts) == 0;
    out->is_special = out->is_chinitsu || out->is_chiitoi ||
                      out->is_kokushi;
    return 1;
}

int mj_machiate_fits(const MjMachiateQuestion *q)
{
    if (!q || q->wait_kinds <= 0) return 0;
    switch (q->difficulty) {
        case MJ_MACHIATE_EASY:
            return q->meld_count == 0 && !q->is_special &&
                   q->wait_kinds >= 1 && q->wait_kinds <= 2;
        case MJ_MACHIATE_NORMAL:
            return q->meld_count == 0 && !q->is_special &&
                   q->wait_kinds >= 3 && q->wait_kinds <= 4;
        default:    /* 上級 */
            return q->wait_kinds >= 5 || q->is_special;
    }
}

void mj_machiate_judge(const MjMachiateQuestion *q, uint64_t answer_mask,
                       int hint_used,
                       MjMachiateGrade *grade_out, int *points_out,
                       int *miss_out, int *extra_out)
{
    int miss = 0, extra = 0, points = 0;
    MjMachiateGrade grade = MJ_MACHIATE_WRONG;
    if (q) {
        miss = popcount64(q->wait_mask & ~answer_mask);
        extra = popcount64(answer_mask & ~q->wait_mask);
        if (miss == 0 && extra == 0) {
            grade = MJ_MACHIATE_CORRECT;
            points = 100;
        } else if (miss + extra == 1) {
            grade = MJ_MACHIATE_CLOSE;
            points = 50;
        }
        if (hint_used && q->difficulty != MJ_MACHIATE_EASY)
            points /= 2;
    }
    if (grade_out) *grade_out = grade;
    if (points_out) *points_out = points;
    if (miss_out) *miss_out = miss;
    if (extra_out) *extra_out = extra;
}

/* ---------- 生成 ---------- */

/* 和了形の構成: 雀頭1組 + 面子4組 */
typedef struct {
    int is_seq;     /* 1=順子 (tileは先頭) 0=刻子 */
    int tile;
} Group;

static int counts_total(const int counts[MJ_TILES34])
{
    int t, n = 0;
    for (t = 0; t < MJ_TILES34; t++) n += counts[t];
    return n;
}

static int seq_tiles_ok(const int allowed_set[MJ_TILES34], int start)
{
    return start >= 0 && start < 27 && (start % 9) <= 6 &&
           allowed_set[start] && allowed_set[start + 1] &&
           allowed_set[start + 2];
}

/* tiles 候補から和了形14枚を作る。suit >= 0 ならその色の清一色。
 * 成功したら counts と groups[4]・pair_tile を埋めて 1。 */
static int make_winning(MjMachiateRng *rng, int type, int suit,
                        int seq_percent,
                        int counts[MJ_TILES34], Group groups[4],
                        int *pair_tile)
{
    int tiles[MJ_TILES34], n_tiles = 0;
    int allowed_set[MJ_TILES34];
    int t, attempt;
    memset(allowed_set, 0, sizeof(allowed_set));
    for (t = 0; t < MJ_TILES34; t++) {
        if (!mj_machiate_tile_allowed(type, t)) continue;
        if (suit >= 0 && (t >= 27 || t / 9 != suit)) continue;
        allowed_set[t] = 1;
        tiles[n_tiles++] = t;
    }
    if (n_tiles == 0) return 0;
    for (attempt = 0; attempt < 200; attempt++) {
        int g, ok = 1;
        memset(counts, 0, sizeof(int) * MJ_TILES34);
        *pair_tile = tiles[rng_below(rng, n_tiles)];
        counts[*pair_tile] += 2;
        for (g = 0; g < 4 && ok; g++) {
            int tries;
            ok = 0;
            for (tries = 0; tries < 60 && !ok; tries++) {
                int tile = tiles[rng_below(rng, n_tiles)];
                if (rng_chance(rng, seq_percent)) {
                    if (seq_tiles_ok(allowed_set, tile) &&
                        counts[tile] < 4 && counts[tile + 1] < 4 &&
                        counts[tile + 2] < 4) {
                        counts[tile]++; counts[tile + 1]++;
                        counts[tile + 2]++;
                        groups[g].is_seq = 1;
                        groups[g].tile = tile;
                        ok = 1;
                    }
                } else if (counts[tile] <= 1) {
                    counts[tile] += 3;
                    groups[g].is_seq = 0;
                    groups[g].tile = tile;
                    ok = 1;
                }
            }
        }
        if (ok && counts_total(counts) == 14) return 1;
    }
    return 0;
}

static int pick_present(MjMachiateRng *rng, const int counts[MJ_TILES34])
{
    int t, total = counts_total(counts), pick;
    if (total <= 0) return -1;
    pick = rng_below(rng, total);
    for (t = 0; t < MJ_TILES34; t++) {
        if (pick < counts[t]) return t;
        pick -= counts[t];
    }
    return -1;
}

static int random_kita(MjMachiateRng *rng, int type)
{
    int r;
    if (type != MJ_MACHIATE_SANMA) return 0;
    r = rng_below(rng, 100);
    if (r < 25) return 0;
    if (r < 55) return 1;
    if (r < 80) return 2;
    if (r < 95) return 3;
    return 4;
}

/* 清一色にできる色 (三麻は筒・索のみ) */
static int random_chinitsu_suit(MjMachiateRng *rng, int type)
{
    if (type == MJ_MACHIATE_SANMA) return 1 + rng_below(rng, 2);
    return rng_below(rng, 3);
}

/* 候補を1つ作って評価する。strategy は系統番号。 */
static int make_candidate(MjMachiateRng *rng, int difficulty, int type,
                          int strategy, MjMachiateQuestion *out)
{
    int counts[MJ_TILES34];
    MjMachiateMeld melds[MJ_MACHIATE_MAX_MELDS];
    int meld_count = 0;
    int kita = random_kita(rng, type);
    int i;

    memset(counts, 0, sizeof(counts));
    memset(melds, 0, sizeof(melds));

    if (strategy == 3) {
        /* 七対子: 7種の対子から1枚抜く (待ち1種・特殊形) */
        int tiles[MJ_TILES34], n = allowed_tiles(type, tiles);
        int chosen[7], got = 0, guard = 0;
        while (got < 7 && guard++ < 200) {
            int tile = tiles[rng_below(rng, n)], dup = 0;
            for (i = 0; i < got; i++)
                if (chosen[i] == tile) dup = 1;
            if (!dup) chosen[got++] = tile;
        }
        if (got < 7) return 0;
        for (i = 0; i < 7; i++) counts[chosen[i]] += 2;
        counts[chosen[rng_below(rng, 7)]]--;
    } else if (strategy == 4) {
        /* 国士無双: 13種の么九牌+対子から1枚抜く (四麻のみ) */
        static const int yaochu[13] = {
            0, 8, 9, 17, 18, 26, 27, 28, 29, 30, 31, 32, 33
        };
        if (type == MJ_MACHIATE_SANMA) return 0;
        for (i = 0; i < 13; i++) counts[yaochu[i]]++;
        counts[yaochu[rng_below(rng, 13)]]++;
        counts[pick_present(rng, counts)]--;
    } else {
        /* 和了形から1枚抜く系。系統で色・順子率・副露を変える */
        Group groups[4];
        int pair_tile = -1, suit = -1, seq_percent = 60;
        int open = 0;
        switch (strategy) {
            case 0: seq_percent = 55; break;              /* 混合 */
            case 1: seq_percent = 90; break;              /* 順子寄り */
            case 2:                                       /* 清一色 */
                suit = random_chinitsu_suit(rng, type);
                seq_percent = 85;
                break;
            case 5: seq_percent = 15; break;              /* 刻子寄り */
            case 6:                                       /* 副露あり */
                seq_percent = 80;
                open = 1;
                break;
            case 7:                                       /* 副露+清一色 */
                suit = random_chinitsu_suit(rng, type);
                seq_percent = 85;
                open = 1;
                break;
            case 8:                                       /* 混一色・多面待ち */
                suit = random_chinitsu_suit(rng, type);
                seq_percent = 90;
                break;
            default: seq_percent = 70; break;
        }
        if (!make_winning(rng, type, suit, seq_percent,
                          counts, groups, &pair_tile))
            return 0;
        if (strategy == 8) {
            /* 清一色の1面子を他色・字牌の刻子に替えて混一色にし、
             * 多面待ちのまま特殊形でなくす。その刻子をポンに
             * することもある (副露ありの多面待ち)。 */
            int gi = rng_below(rng, 4);
            int outside[MJ_TILES34], n_out = 0, t, ot;
            Group *g = &groups[gi];
            if (g->is_seq) {
                counts[g->tile]--; counts[g->tile + 1]--;
                counts[g->tile + 2]--;
            } else {
                counts[g->tile] -= 3;
            }
            for (t = 0; t < MJ_TILES34; t++) {
                if (!mj_machiate_tile_allowed(type, t)) continue;
                if (t < 27 && t / 9 == suit) continue;
                outside[n_out++] = t;
            }
            ot = outside[rng_below(rng, n_out)];
            counts[ot] += 3;
            g->is_seq = 0;
            g->tile = ot;
            if (rng_chance(rng, 55)) open = 1;
            /* 副露にする場合は替えた刻子を必ず含める */
            if (open) {
                int order[4], oi = 0, j;
                order[oi++] = gi;
                for (j = 0; j < 4; j++)
                    if (j != gi) order[oi++] = j;
                meld_count = 1 + (rng_chance(rng, 40) ? 1 : 0);
                for (i = 0; i < meld_count; i++) {
                    Group *mg = &groups[order[i]];
                    MjMachiateMeld *m = &melds[i];
                    m->tile = mg->tile;
                    if (mg->is_seq) {
                        m->kind = MJ_MACHIATE_MELD_CHI;
                        m->sideways_pos = 0;
                        counts[mg->tile]--; counts[mg->tile + 1]--;
                        counts[mg->tile + 2]--;
                    } else {
                        m->kind = MJ_MACHIATE_MELD_PON;
                        m->sideways_pos = 1;
                        counts[mg->tile] -= 3;
                    }
                }
            }
            /* 抜く1枚は清一色部分から (待ちを多く残す) */
            {
                int suit_counts[MJ_TILES34], tile;
                memset(suit_counts, 0, sizeof(suit_counts));
                for (i = 0; i < 9; i++)
                    suit_counts[suit * 9 + i] = counts[suit * 9 + i];
                tile = pick_present(rng, suit_counts);
                if (tile < 0) return 0;
                counts[tile]--;
            }
            if (!mj_machiate_evaluate(counts, melds, meld_count,
                                      type, difficulty, kita, out))
                return 0;
            out->strategy = strategy;
            return 1;
        }
        if (open) {
            /* 面子の一部を副露にする (1〜3組) */
            int order[4] = {0, 1, 2, 3};
            meld_count = 1 + rng_below(rng, 3);
            for (i = 0; i < 4; i++) {   /* シャッフル */
                int j = rng_below(rng, 4), tmp = order[i];
                order[i] = order[j]; order[j] = tmp;
            }
            for (i = 0; i < meld_count; i++) {
                Group *g = &groups[order[i]];
                MjMachiateMeld *m = &melds[i];
                m->tile = g->tile;
                if (g->is_seq) {
                    m->kind = MJ_MACHIATE_MELD_CHI;
                    m->sideways_pos = 0;    /* チーは左端横向き */
                    counts[g->tile]--;
                    counts[g->tile + 1]--;
                    counts[g->tile + 2]--;
                } else {
                    int r = rng_below(rng, 100);
                    counts[g->tile] -= 3;
                    if (r < 55) {
                        m->kind = MJ_MACHIATE_MELD_PON;
                        m->sideways_pos = 1;    /* ポンは真ん中 */
                    } else if (counts[g->tile] >= 1) {
                        /* 4枚目が手牌にある刻子はカンにできない */
                        m->kind = MJ_MACHIATE_MELD_PON;
                        m->sideways_pos = 1;
                    } else if (r < 80) {
                        m->kind = MJ_MACHIATE_MELD_KAN_OPEN;
                        m->sideways_pos = 1;
                    } else {
                        m->kind = MJ_MACHIATE_MELD_KAN_CLOSED;
                        m->sideways_pos = -1;
                    }
                }
            }
        }
        /* 門前部分から1枚抜いて聴牌にする */
        {
            int tile = pick_present(rng, counts);
            if (tile < 0) return 0;
            counts[tile]--;
        }
    }

    if (!mj_machiate_evaluate(counts, melds, meld_count,
                              type, difficulty, kita, out))
        return 0;
    out->strategy = strategy;
    return 1;
}

/* 難易度ごとの系統の重み (系統0..8) */
static int pick_strategy(MjMachiateRng *rng, int difficulty, int type)
{
    /* 0混合 1順子寄り 2清一色 3七対子 4国士 5刻子寄り
     * 6副露 7副露+清一色 */
    static const int weights[3][9] = {
        { 45, 20, 0, 0, 0, 35, 0, 0, 0 },      /* 初級 */
        { 35, 65, 0, 0, 0, 0, 0, 0, 0 },       /* 中級 */
        { 8, 15, 24, 3, 2, 0, 10, 16, 22 }    /* 上級 */
    };
    int r = rng_below(rng, 100), s;
    for (s = 0; s < 9; s++) {
        if (r < weights[difficulty][s]) break;
        r -= weights[difficulty][s];
    }
    if (s >= 9) s = 1;
    if (s == 4 && type == MJ_MACHIATE_SANMA) s = 2;  /* 国士は四麻のみ */
    return s;
}

int mj_machiate_generate(MjMachiateRng *rng, int difficulty, int type,
                         MjMachiateQuestion *out)
{
    int attempt;
    MjMachiateQuestion best;
    int have_best = 0, best_dist = 100;
    if (!rng || !out) return 0;
    if (difficulty < 0 || difficulty > 2) return 0;
    if (type != MJ_MACHIATE_YONMA && type != MJ_MACHIATE_SANMA) return 0;
    memset(&best, 0, sizeof(best));
    for (attempt = 0; attempt < 4000; attempt++) {
        MjMachiateQuestion q;
        int strategy = pick_strategy(rng, difficulty, type);
        if (!make_candidate(rng, difficulty, type, strategy, &q))
            continue;
        if (mj_machiate_fits(&q)) {
            *out = q;
            return 1;
        }
        /* 条件外でも近い候補を保険として保持する */
        {
            int dist;
            if (difficulty == MJ_MACHIATE_EASY)
                dist = q.wait_kinds > 2 ? q.wait_kinds - 2 : 0;
            else if (difficulty == MJ_MACHIATE_NORMAL)
                dist = q.wait_kinds < 3 ? 3 - q.wait_kinds
                                        : q.wait_kinds - 4;
            else
                dist = q.wait_kinds < 5 ? 5 - q.wait_kinds : 0;
            if (q.is_special && difficulty != MJ_MACHIATE_HARD)
                dist += 10;
            if (dist < best_dist) {
                best_dist = dist;
                best = q;
                have_best = 1;
            }
        }
    }
    if (have_best) {
        *out = best;
        return 1;
    }
    return 0;
}
