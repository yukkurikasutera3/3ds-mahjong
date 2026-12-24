/*
 * nanikiru.c - 何切る (1人モード) の問題生成・判定 (nanikiru.h 参照)
 *
 * 問題候補は固定リストではなく生成方式。複数の生成戦略を乱数で
 * 切り替えて候補を大量に作り、全ての切りを評価して難易度条件に
 * 合うものだけを出題する。
 *
 * 牌集合は3種: 清一色 (1色9種) / 通常34種 / 三麻 (萬子1・9のみ)。
 * 内部は全て34種の牌番号で扱い、清一色は suit の色だけを使う。
 */
#include <stdio.h>
#include <string.h>
#include "nanikiru.h"

/* ---------- 乱数 (xorshift32) ---------- */

void mj_nanikiru_rng_seed(MjNanikiruRng *rng, uint32_t seed)
{
    if (!rng) return;
    rng->state = seed ? seed : 0x9E3779B9u;
    mj_nanikiru_rng_next(rng);
    mj_nanikiru_rng_next(rng);
}

uint32_t mj_nanikiru_rng_next(MjNanikiruRng *rng)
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

static int rng_below(MjNanikiruRng *rng, int n)
{
    if (n <= 1) return 0;
    return (int)(mj_nanikiru_rng_next(rng) % (uint32_t)n);
}

static int rng_chance(MjNanikiruRng *rng, int percent)
{
    return rng_below(rng, 100) < percent;
}

/* ---------- 牌集合 ---------- */

int mj_nanikiru_tile_allowed(int mode, int tile)
{
    if (tile < 0 || tile >= MJ_NANIKIRU_TILES) return 0;
    if (mode == MJ_NANIKIRU_MODE_SANMA && tile >= 1 && tile <= 7)
        return 0;   /* 三麻は萬子2-8が無い */
    return 1;
}

int mj_nanikiru_dora_from_indicator(int mode, int indicator)
{
    if (indicator < 0 || indicator >= MJ_NANIKIRU_TILES) return 0;
    if (mode == MJ_NANIKIRU_MODE_SANMA && indicator == 0) return 8;
    if (mode == MJ_NANIKIRU_MODE_SANMA && indicator == 8) return 0;
    if (indicator < 27) {
        int suit = indicator / 9, rank = indicator % 9;
        return suit * 9 + (rank + 1) % 9;
    }
    if (indicator < 31) return 27 + (indicator - 27 + 1) % 4;
    return 31 + (indicator - 31 + 1) % 3;
}

int mj_nanikiru_mode_for(int difficulty, int sanma)
{
    if (sanma) return MJ_NANIKIRU_MODE_SANMA;
    return difficulty == MJ_NANIKIRU_EASY ? MJ_NANIKIRU_MODE_NORMAL
                                          : MJ_NANIKIRU_MODE_CHINITSU;
}

static int counts_total(const int counts[MJ_NANIKIRU_TILES])
{
    int t, n = 0;
    for (t = 0; t < MJ_NANIKIRU_TILES; t++) n += counts[t];
    return n;
}

/* mode で使える牌の一覧を作る。chinitsu_suit は清一色の色。
 * 三麻では北 (30) を手牌に入れない (抜きドラとして別に数える)。 */
static int allowed_tiles(int mode, MjSuit suit, int out[MJ_NANIKIRU_TILES])
{
    int t, n = 0;
    for (t = 0; t < MJ_NANIKIRU_TILES; t++) {
        if (mode == MJ_NANIKIRU_MODE_CHINITSU) {
            if (t / 9 != (int)suit || t >= 27) continue;
        } else if (!mj_nanikiru_tile_allowed(mode, t)) {
            continue;
        }
        if (mode == MJ_NANIKIRU_MODE_SANMA && t == 30) continue;
        out[n++] = t;
    }
    return n;
}

static int try_add(int counts[MJ_NANIKIRU_TILES], int tile)
{
    if (tile < 0 || tile >= MJ_NANIKIRU_TILES) return 0;
    if (counts[tile] >= MJ_MAX_COPIES) return 0;
    counts[tile]++;
    return 1;
}

static int seq_ok(int tile)
{
    return tile < 27 && (tile % 9) <= 6;
}

static int try_add_seq(int counts[MJ_NANIKIRU_TILES], int start,
                       const int *allowed_set)
{
    if (!seq_ok(start)) return 0;
    if (allowed_set && (!allowed_set[start] || !allowed_set[start + 1] ||
                        !allowed_set[start + 2]))
        return 0;
    if (counts[start] >= 4 || counts[start + 1] >= 4 ||
        counts[start + 2] >= 4)
        return 0;
    counts[start]++; counts[start + 1]++; counts[start + 2]++;
    return 1;
}

static int try_add_triplet(int counts[MJ_NANIKIRU_TILES], int tile)
{
    if (tile < 0 || tile >= MJ_NANIKIRU_TILES) return 0;
    if (counts[tile] > 1) return 0;
    counts[tile] += 3;
    return 1;
}

static int try_add_pair(int counts[MJ_NANIKIRU_TILES], int tile)
{
    if (tile < 0 || tile >= MJ_NANIKIRU_TILES) return 0;
    if (counts[tile] > 2) return 0;
    counts[tile] += 2;
    return 1;
}

/* 残り枚数に比例してランダムな牌を選ぶ。tiles は候補一覧。
 * 選べなければ -1。 */
static int pick_remaining(MjNanikiruRng *rng,
                          const int counts[MJ_NANIKIRU_TILES],
                          const int *tiles, int n_tiles)
{
    int i, total = 0, pick;
    for (i = 0; i < n_tiles; i++)
        if (counts[tiles[i]] < MJ_MAX_COPIES)
            total += MJ_MAX_COPIES - counts[tiles[i]];
    if (total <= 0) return -1;
    pick = rng_below(rng, total);
    for (i = 0; i < n_tiles; i++) {
        int rem = MJ_MAX_COPIES - counts[tiles[i]];
        if (rem <= 0) continue;
        if (pick < rem) return tiles[i];
        pick -= rem;
    }
    return -1;
}

static int pick_present(MjNanikiruRng *rng,
                        const int counts[MJ_NANIKIRU_TILES])
{
    int t, total = counts_total(counts), pick;
    if (total <= 0) return -1;
    pick = rng_below(rng, total);
    for (t = 0; t < MJ_NANIKIRU_TILES; t++) {
        if (pick < counts[t]) return t;
        pick -= counts[t];
    }
    return -1;
}

static void fill_to(MjNanikiruRng *rng, int counts[MJ_NANIKIRU_TILES],
                    int target, const int *tiles, int n_tiles)
{
    int guard = 0;
    while (counts_total(counts) < target && guard++ < 300) {
        int t = pick_remaining(rng, counts, tiles, n_tiles);
        if (t < 0) break;
        counts[t]++;
    }
}

static void mutate(MjNanikiruRng *rng, int counts[MJ_NANIKIRU_TILES],
                   int k, const int *tiles, int n_tiles)
{
    int i;
    for (i = 0; i < k; i++) {
        int from = pick_present(rng, counts);
        int to;
        if (from < 0) return;
        counts[from]--;
        to = pick_remaining(rng, counts, tiles, n_tiles);
        if (to < 0) { counts[from]++; return; }
        counts[to]++;
    }
}

/* 和了形14枚を作る。tiles が候補牌の一覧。 */
static int make_winning(MjNanikiruRng *rng, int counts[MJ_NANIKIRU_TILES],
                        int seq_percent, const int *tiles, int n_tiles)
{
    int attempt;
    int allowed_set[MJ_NANIKIRU_TILES];
    int i;
    memset(allowed_set, 0, sizeof(allowed_set));
    for (i = 0; i < n_tiles; i++) allowed_set[tiles[i]] = 1;
    for (attempt = 0; attempt < 200; attempt++) {
        int g, ok = 1;
        memset(counts, 0, sizeof(int) * MJ_NANIKIRU_TILES);
        if (!try_add_pair(counts, tiles[rng_below(rng, n_tiles)]))
            continue;
        for (g = 0; g < 4 && ok; g++) {
            int tries;
            ok = 0;
            for (tries = 0; tries < 40 && !ok; tries++) {
                if (rng_chance(rng, seq_percent)) {
                    int start = tiles[rng_below(rng, n_tiles)];
                    ok = try_add_seq(counts, start, allowed_set);
                } else {
                    ok = try_add_triplet(
                        counts, tiles[rng_below(rng, n_tiles)]);
                }
            }
        }
        if (ok && counts_total(counts) == 14) return 1;
    }
    return 0;
}

/* 断片 (面子・搭子・対子・孤立牌) を組み立てる */
static void make_fragments(MjNanikiruRng *rng,
                           int counts[MJ_NANIKIRU_TILES],
                           const int *tiles, int n_tiles)
{
    int guard = 0;
    int allowed_set[MJ_NANIKIRU_TILES];
    int i;
    memset(allowed_set, 0, sizeof(allowed_set));
    for (i = 0; i < n_tiles; i++) allowed_set[tiles[i]] = 1;
    memset(counts, 0, sizeof(int) * MJ_NANIKIRU_TILES);
    while (counts_total(counts) < 11 && guard++ < 80) {
        int kind = rng_below(rng, 100);
        int t = tiles[rng_below(rng, n_tiles)];
        if (kind < 34) {
            try_add_seq(counts, t, allowed_set);
        } else if (kind < 48) {
            try_add_triplet(counts, t);
        } else if (kind < 66) {
            try_add_pair(counts, t);
        } else if (kind < 88) {
            int d = rng_chance(rng, 70) ? 1 : 2;
            if (t < 27 && (t % 9) + d <= 8 && allowed_set[t + d] &&
                counts[t] < 4 && counts[t + d] < 4) {
                counts[t]++; counts[t + d]++;
            }
        } else {
            try_add(counts, t);
        }
    }
    fill_to(rng, counts, 14, tiles, n_tiles);
}

/* ---------- 生成戦略 ----------
 * 戻り値はツモ牌 (指定なしは -1 で後からランダムに選ぶ)。
 * どの戦略も counts を14枚・各種4枚以下にする。 */

static int is_terminal_or_honor(int tile)
{
    return tile >= 27 || (tile % 9) == 0 || (tile % 9) == 8;
}

/* 候補牌を条件で絞った一覧を作る。kind:
 * 0=そのまま 1=断ヤオ (2-8のみ) 2=緑牌 (索2,3,4,6,8+發) */
static int filter_tiles(const int *tiles, int n_tiles, int kind,
                        int out[MJ_NANIKIRU_TILES])
{
    int i, n = 0;
    for (i = 0; i < n_tiles; i++) {
        int t = tiles[i];
        if (kind == 1 && is_terminal_or_honor(t)) continue;
        if (kind == 2) {
            int green = (t >= 18 && t <= 26 &&
                         (t % 9 == 1 || t % 9 == 2 || t % 9 == 3 ||
                          t % 9 == 5 || t % 9 == 7)) || t == 32;
            if (!green) continue;
        }
        out[n++] = t;
    }
    return n;
}

static int build_candidate(MjNanikiruRng *rng, int strategy,
                           int difficulty, int mode, MjSuit suit,
                           int counts[MJ_NANIKIRU_TILES])
{
    int tiles[MJ_NANIKIRU_TILES], n_tiles;
    int drawn = -1;
    n_tiles = allowed_tiles(mode, suit, tiles);
    memset(counts, 0, sizeof(int) * MJ_NANIKIRU_TILES);
    switch (strategy) {
    case 0: /* 完全ランダム */
        fill_to(rng, counts, 14, tiles, n_tiles);
        break;
    case 1: { /* 和了形から数枚崩す */
        int k = difficulty == MJ_NANIKIRU_EASY ? 1 + rng_below(rng, 2)
              : difficulty == MJ_NANIKIRU_NORMAL ? 2 + rng_below(rng, 2)
              : 2 + rng_below(rng, 3);
        if (!make_winning(rng, counts, 55 + rng_below(rng, 40),
                          tiles, n_tiles))
            fill_to(rng, counts, 14, tiles, n_tiles);
        else
            mutate(rng, counts, k, tiles, n_tiles);
        break;
    }
    case 2: { /* 聴牌形13枚 + ツモ1枚 */
        if (make_winning(rng, counts, 55 + rng_below(rng, 40),
                         tiles, n_tiles)) {
            int from = pick_present(rng, counts);
            if (from >= 0) counts[from]--;
            if (rng_chance(rng, 70)) {
                /* 孤立した牌をツモると「それを切る」が明確になる */
                int best = 99, cands[MJ_NANIKIRU_TILES], nc = 0, i;
                for (i = 0; i < n_tiles; i++) {
                    int t = tiles[i], iso;
                    if (counts[t] >= MJ_MAX_COPIES) continue;
                    iso = counts[t] * 3;
                    if (t < 27) {
                        int r = t % 9;
                        if (r > 0) iso += counts[t - 1];
                        if (r < 8) iso += counts[t + 1];
                        if (r > 1) iso += counts[t - 2];
                        if (r < 7) iso += counts[t + 2];
                        if (r == 0 || r == 8) iso -= 1;
                    }
                    if (iso < best) { best = iso; nc = 0; cands[nc++] = t; }
                    else if (iso == best) cands[nc++] = t;
                }
                drawn = nc > 0 ? cands[rng_below(rng, nc)] : -1;
            } else {
                drawn = pick_remaining(rng, counts, tiles, n_tiles);
            }
            if (drawn >= 0) counts[drawn]++;
            else fill_to(rng, counts, 14, tiles, n_tiles);
        } else {
            fill_to(rng, counts, 14, tiles, n_tiles);
        }
        break;
    }
    case 3: /* 断片組み立て */
        make_fragments(rng, counts, tiles, n_tiles);
        break;
    case 4: { /* 対子寄り (七対子狙い) */
        int pairs = 4 + rng_below(rng, 4), i;
        for (i = 0; i < pairs; i++)
            try_add_pair(counts, tiles[rng_below(rng, n_tiles)]);
        fill_to(rng, counts, 14, tiles, n_tiles);
        if (rng_chance(rng, 50)) mutate(rng, counts, 1, tiles, n_tiles);
        break;
    }
    case 5: { /* 断ヤオ寄り */
        int sub[MJ_NANIKIRU_TILES], n_sub =
            filter_tiles(tiles, n_tiles, 1, sub);
        if (n_sub >= 7 && rng_chance(rng, 60) &&
            make_winning(rng, counts, 70, sub, n_sub))
            mutate(rng, counts, 1 + rng_below(rng, 3), sub, n_sub);
        else if (n_sub >= 7)
            make_fragments(rng, counts, sub, n_sub);
        else
            make_fragments(rng, counts, tiles, n_tiles);
        break;
    }
    case 6: { /* 一気通貫・九蓮・緑一色・混一色寄りの特殊形 */
        int kind = rng_below(rng, 4);
        if (kind == 0) {        /* 123・456・789 の断片 (1色) */
            int base_suit = mode == MJ_NANIKIRU_MODE_CHINITSU
                          ? (int)suit
                          : (mode == MJ_NANIKIRU_MODE_SANMA
                                 ? 1 + rng_below(rng, 2)
                                 : rng_below(rng, 3));
            int s;
            for (s = 0; s < 3; s++) {
                int start = base_suit * 9 + s * 3;
                if (rng_chance(rng, 80)) try_add_seq(counts, start, NULL);
                else {
                    try_add(counts, start);
                    try_add(counts, start + 1);
                }
            }
            try_add_pair(counts, tiles[rng_below(rng, n_tiles)]);
            fill_to(rng, counts, 14, tiles, n_tiles);
        } else if (kind == 1 && mode == MJ_NANIKIRU_MODE_CHINITSU) {
            /* 九蓮寄り 1112345678999+1 */
            int base = (int)suit * 9, r;
            static const int shape[9] = {3,1,1,1,1,1,1,1,3};
            for (r = 0; r < 9; r++) counts[base + r] = shape[r];
            fill_to(rng, counts, 14, tiles, n_tiles);
            mutate(rng, counts, 1 + rng_below(rng, 3), tiles, n_tiles);
        } else if (kind == 2) { /* 緑一色寄り */
            int sub[MJ_NANIKIRU_TILES], n_sub =
                filter_tiles(tiles, n_tiles, 2, sub);
            if (n_sub >= 5 && make_winning(rng, counts, 40, sub, n_sub))
                mutate(rng, counts, 1 + rng_below(rng, 3), tiles, n_tiles);
            else if (n_sub >= 5)
                fill_to(rng, counts, 14, sub, n_sub);
            else
                fill_to(rng, counts, 14, tiles, n_tiles);
        } else {                /* 混一色・清一色寄り (1色+字牌) */
            int main_suit = mode == MJ_NANIKIRU_MODE_CHINITSU
                          ? (int)suit
                          : (mode == MJ_NANIKIRU_MODE_SANMA
                                 ? 1 + rng_below(rng, 2)
                                 : rng_below(rng, 3));
            int sub[MJ_NANIKIRU_TILES], n_sub = 0, i;
            for (i = 0; i < n_tiles; i++) {
                int t = tiles[i];
                if (t >= 27 || t / 9 == main_suit) sub[n_sub++] = t;
            }
            if (make_winning(rng, counts, 60, sub, n_sub))
                mutate(rng, counts, 1 + rng_below(rng, 3), tiles, n_tiles);
            else
                make_fragments(rng, counts, sub, n_sub);
        }
        break;
    }
    case 7: { /* 刻子寄り (対々和・三暗刻狙い) */
        int trips = 2 + rng_below(rng, 3), i;
        for (i = 0; i < trips; i++)
            try_add_triplet(counts, tiles[rng_below(rng, n_tiles)]);
        try_add_pair(counts, tiles[rng_below(rng, n_tiles)]);
        if (rng_chance(rng, 60))
            try_add_seq(counts, tiles[rng_below(rng, n_tiles)], NULL);
        fill_to(rng, counts, 14, tiles, n_tiles);
        break;
    }
    case 8: { /* 同順子・順子多め (一盃口・平和・三色狙い) */
        int start = tiles[rng_below(rng, n_tiles)];
        int guard = 0;
        while (!seq_ok(start) && guard++ < 20)
            start = tiles[rng_below(rng, n_tiles)];
        try_add_seq(counts, start, NULL);
        try_add_seq(counts, start, NULL);
        if (rng_chance(rng, 40)) try_add_seq(counts, start, NULL);
        /* 三色同順の材料: 他の色の同じ順子 */
        if (mode != MJ_NANIKIRU_MODE_CHINITSU && rng_chance(rng, 50)) {
            int other = (start / 9 + 1 + rng_below(rng, 2)) % 3;
            int ostart = other * 9 + (start % 9);
            if (mj_nanikiru_tile_allowed(mode, ostart) &&
                mj_nanikiru_tile_allowed(mode, ostart + 1) &&
                mj_nanikiru_tile_allowed(mode, ostart + 2))
                try_add_seq(counts, ostart, NULL);
        }
        try_add_seq(counts, tiles[rng_below(rng, n_tiles)], NULL);
        try_add_pair(counts, tiles[rng_below(rng, n_tiles)]);
        fill_to(rng, counts, 14, tiles, n_tiles);
        if (rng_chance(rng, 50)) mutate(rng, counts, 1, tiles, n_tiles);
        break;
    }
    default: { /* 9: ドラ・赤ドラ・役牌絡み */
        if (rng_chance(rng, 55) &&
            make_winning(rng, counts, 65, tiles, n_tiles))
            mutate(rng, counts, 2 + rng_below(rng, 2), tiles, n_tiles);
        else
            make_fragments(rng, counts, tiles, n_tiles);
        /* 赤5の材料として5を最低1枚仕込む (三麻は筒・索) */
        {
            static const int fives[3] = {4, 13, 22};
            int cand[3], nc = 0, i, five;
            for (i = 0; i < 3; i++)
                if (mj_nanikiru_tile_allowed(mode, fives[i]) &&
                    (mode != MJ_NANIKIRU_MODE_CHINITSU ||
                     fives[i] / 9 == (int)suit))
                    cand[nc++] = fives[i];
            five = nc > 0 ? cand[rng_below(rng, nc)] : -1;
            if (five >= 0 && counts[five] == 0) {
                int from = pick_present(rng, counts);
                if (from >= 0 && from != five) {
                    counts[from]--; counts[five]++;
                }
            }
        }
        /* 役牌 (三元牌) の対子を仕込む */
        if (mode != MJ_NANIKIRU_MODE_CHINITSU && rng_chance(rng, 60)) {
            int dragon = 31 + rng_below(rng, 3);
            int guard = 0;
            while (counts[dragon] < 2 && guard++ < 4) {
                int from = pick_present(rng, counts);
                if (from < 0 || from == dragon) break;
                counts[from]--; counts[dragon]++;
            }
        } else if (rng_chance(rng, 70)) {
            int t = tiles[rng_below(rng, n_tiles)];
            int guard = 0;
            while (counts[t] < 2 && guard++ < 4) {
                int from = pick_present(rng, counts);
                if (from < 0 || from == t) break;
                counts[from]--; counts[t]++;
            }
        }
        break;
    }
    }
    if (counts_total(counts) != 14) {
        while (counts_total(counts) > 14) {
            int from = pick_present(rng, counts);
            if (from < 0) break;
            counts[from]--;
        }
        fill_to(rng, counts, 14, tiles, n_tiles);
        drawn = -1;
    }
    return drawn;
}

/* ドラ表示牌・赤5・抜き北・風を決める */
static void choose_situation(MjNanikiruRng *rng, int strategy,
                             int difficulty, int mode, MjSuit suit,
                             const int counts[MJ_NANIKIRU_TILES],
                             int *indicator_out, int *aka_tile_out,
                             int *kita_out, int *round_wind_out,
                             int *seat_wind_out)
{
    int tiles[MJ_NANIKIRU_TILES], n_tiles;
    int want_dora_held = difficulty == MJ_NANIKIRU_HARD || strategy == 9;
    int indicator;
    n_tiles = allowed_tiles(mode, suit, tiles);
    if (want_dora_held || rng_chance(rng, 35)) {
        /* 手牌にある牌をドラにする (表示牌はその1つ前) */
        int cands[MJ_NANIKIRU_TILES], nc = 0, i;
        for (i = 0; i < n_tiles; i++) {
            int t = tiles[i];
            if (counts[t] >= 1 && counts[t] <= 3) cands[nc++] = t;
        }
        if (nc > 0) {
            int dora = cands[rng_below(rng, nc)];
            /* indicator -> dora の逆引き */
            indicator = dora;
            for (i = 0; i < MJ_NANIKIRU_TILES; i++) {
                if (mj_nanikiru_tile_allowed(mode, i) &&
                    mj_nanikiru_dora_from_indicator(mode, i) == dora) {
                    indicator = i;
                    break;
                }
            }
        } else {
            indicator = tiles[rng_below(rng, n_tiles)];
        }
    } else {
        indicator = tiles[rng_below(rng, n_tiles)];
    }
    *indicator_out = indicator;
    /* 赤5: 手牌にある5のうち1枚 (三麻は筒・索のみ) */
    *aka_tile_out = -1;
    {
        static const int fives[3] = {4, 13, 22};
        int cand[3], nc = 0, i;
        for (i = 0; i < 3; i++)
            if (counts[fives[i]] > 0 &&
                mj_nanikiru_tile_allowed(mode, fives[i]) &&
                (mode != MJ_NANIKIRU_MODE_CHINITSU ||
                 fives[i] / 9 == (int)suit))
                cand[nc++] = fives[i];
        if (nc > 0 && rng_chance(rng, want_dora_held ? 80 : 40))
            *aka_tile_out = cand[rng_below(rng, nc)];
    }
    /* 三麻の抜き北: 0枚が多め、最大4枚。表示牌が北なら残りは3枚まで */
    *kita_out = 0;
    if (mode == MJ_NANIKIRU_MODE_SANMA) {
        int roll = rng_below(rng, 100);
        int kita = roll < 40 ? 0 : roll < 70 ? 1 : roll < 90 ? 2
                 : roll < 97 ? 3 : 4;
        if (indicator == 30 && kita > 3) kita = 3;
        *kita_out = kita;
    }
    *round_wind_out = rng_chance(rng, 70) ? 0 : 1;   /* 東場多め */
    *seat_wind_out = mode == MJ_NANIKIRU_MODE_SANMA
                   ? rng_below(rng, 3)               /* 東・南・西 */
                   : rng_below(rng, 4);
}

/* ---------- 高打点評価 (通常34種・三麻) ----------
 * 清一色はアシスト評価を共用し、こちらは34種用のヒューリスティック。
 * ドラ・赤ドラ保持、役牌、断ヤオ、混一色/清一色、七対子、
 * 三色同順、一気通貫、対々和、国士無双の可能性を足す。 */

static int is_yakuhai_tile(int tile, int round_wind, int seat_wind)
{
    if (tile >= 31) return 1;                 /* 三元牌 */
    if (tile == 27 + round_wind) return 1;    /* 場風 */
    if (tile == 27 + seat_wind) return 1;     /* 自風 */
    return 0;
}

static int score34(const int c13[MJ_NANIKIRU_TILES], int dora_tile,
                   int dora_held, int aka_held, int kita_count,
                   int round_wind, int seat_wind)
{
    int score = 0, t, s;
    int suit_tiles[3] = {0, 0, 0};
    int honor_tiles = 0, terminal_honor = 0, pairs = 0, triplets = 0;
    int yaochu_types = 0;
    score += dora_held * 18 + aka_held * 18 + kita_count * 10;
    for (t = 0; t < MJ_NANIKIRU_TILES; t++) {
        if (c13[t] == 0) continue;
        if (t < 27) suit_tiles[t / 9] += c13[t];
        else honor_tiles += c13[t];
        if (is_terminal_or_honor(t)) {
            terminal_honor += c13[t];
            yaochu_types++;
        }
        if (c13[t] >= 2) pairs++;
        if (c13[t] >= 3) triplets++;
        if (is_yakuhai_tile(t, round_wind, seat_wind)) {
            int w = (t < 31 && round_wind == seat_wind &&
                     t == 27 + round_wind) ? 2 : 1;  /* 連風牌 */
            if (c13[t] >= 3) score += 34 * w;
            else if (c13[t] == 2) score += 18 * w;
            else score += 6 * w;
        }
        (void)dora_tile;
    }
    /* 断ヤオ */
    if (terminal_honor == 0) score += 30;
    else if (terminal_honor <= 2) score += 10;
    /* 混一色・清一色 */
    {
        int suited = suit_tiles[0] + suit_tiles[1] + suit_tiles[2];
        int best = suit_tiles[0];
        if (suit_tiles[1] > best) best = suit_tiles[1];
        if (suit_tiles[2] > best) best = suit_tiles[2];
        if (suited > 0 && best == suited) {
            if (honor_tiles == 0) score += 48;       /* 清一色 */
            else if (best >= 8) score += 34;         /* 混一色 */
            else if (best >= 6) score += 16;
        } else if (best >= 9) {
            score += 14;
        }
    }
    /* 七対子・対々和 */
    if (pairs >= 4) score += (pairs - 3) * 11;
    if (triplets >= 2) score += triplets * 8;
    /* 国士無双 */
    if (yaochu_types >= 9) score += (yaochu_types - 8) * 12;
    /* 三色同順・一気通貫の材料 */
    for (s = 0; s < 7; s++) {
        int suits_with = 0, suit_i;
        for (suit_i = 0; suit_i < 3; suit_i++) {
            int base = suit_i * 9 + s;
            if (c13[base] > 0 && c13[base + 1] > 0 && c13[base + 2] > 0)
                suits_with++;
        }
        if (suits_with >= 3) score += 26;
        else if (suits_with == 2) score += 9;
    }
    for (s = 0; s < 3; s++) {
        int parts = 0, part;
        for (part = 0; part < 3; part++) {
            int base = s * 9 + part * 3;
            if (c13[base] > 0 && c13[base + 1] > 0 && c13[base + 2] > 0)
                parts++;
        }
        if (parts >= 3) score += 22;
        else if (parts == 2) score += 7;
    }
    /* 順子の材料 (平和・一盃口寄り) */
    {
        int seq_frag = 0;
        for (t = 0; t < 27; t++) {
            if ((t % 9) <= 6 && c13[t] > 0 && c13[t + 1] > 0 &&
                c13[t + 2] > 0)
                seq_frag++;
        }
        score += seq_frag * 3;
    }
    return score;
}

/* 上級解説の狙える役 (通常/三麻)。正解の切りで残る形から作る。 */
static void build_aim34(MjNanikiruQuestion *q)
{
    int c13[MJ_NANIKIRU_TILES], t, s;
    int suit_tiles[3] = {0, 0, 0};
    int honor_tiles = 0, terminal_honor = 0, pairs = 0, triplets = 0;
    int yaochu_types = 0;
    const char *names[6];
    int n_names = 0, i;
    size_t used = 0;
    q->aim[0] = '\0';
    if (q->mode == MJ_NANIKIRU_MODE_CHINITSU || q->correct_rank < 0)
        return;
    memcpy(c13, q->counts, sizeof(c13));
    c13[q->correct_rank]--;
    for (t = 0; t < MJ_NANIKIRU_TILES; t++) {
        if (c13[t] == 0) continue;
        if (t < 27) suit_tiles[t / 9] += c13[t];
        else honor_tiles += c13[t];
        if (is_terminal_or_honor(t)) {
            terminal_honor += c13[t];
            yaochu_types++;
        }
        if (c13[t] >= 2) pairs++;
        if (c13[t] >= 3) triplets++;
    }
    {
        int suited = suit_tiles[0] + suit_tiles[1] + suit_tiles[2];
        int best = suit_tiles[0];
        if (suit_tiles[1] > best) best = suit_tiles[1];
        if (suit_tiles[2] > best) best = suit_tiles[2];
        if (suited > 0 && best == suited && honor_tiles == 0 &&
            n_names < 6)
            names[n_names++] = "★清一色";
        else if (suited > 0 && best == suited && best >= 8 &&
                 n_names < 6)
            names[n_names++] = "混一色";
    }
    if (terminal_honor == 0 && n_names < 6) names[n_names++] = "★断ヤオ";
    for (t = 27; t < MJ_NANIKIRU_TILES && n_names < 6; t++) {
        if (c13[t] >= 2 &&
            is_yakuhai_tile(t, q->round_wind, q->seat_wind)) {
            names[n_names++] = "役牌";
            break;
        }
    }
    if (pairs >= 5 && n_names < 6) names[n_names++] = "七対子";
    if (triplets >= 3 && n_names < 6) names[n_names++] = "対々和";
    if (yaochu_types >= 10 && n_names < 6) names[n_names++] = "国士無双";
    for (s = 0; s < 7 && n_names < 6; s++) {
        int suits_with = 0, suit_i;
        for (suit_i = 0; suit_i < 3; suit_i++) {
            int base = suit_i * 9 + s;
            if (c13[base] > 0 && c13[base + 1] > 0 && c13[base + 2] > 0)
                suits_with++;
        }
        if (suits_with >= 2) {
            names[n_names++] = "三色同順";
            break;
        }
    }
    for (i = 0; i < n_names; i++) {
        int w = snprintf(q->aim + used, sizeof(q->aim) - used, "%s%s",
                         i ? " ＞ " : "狙い: ", names[i]);
        if (w < 0 || (size_t)w >= sizeof(q->aim) - used) break;
        used += (size_t)w;
    }
}

/* ---------- 評価 ---------- */

/* score_mode: 0=高打点評価なし (生成の高速判定用)
 *             1=高打点候補 (最小シャンテン+1以内) だけ評価
 *             2=全ての切りを評価 */
static int evaluate_internal(const int counts[MJ_NANIKIRU_TILES],
                             int drawn, int dora_indicator, int aka_tile,
                             int mode, MjSuit suit, int difficulty,
                             int kita_count, int round_wind, int seat_wind,
                             int score_mode, MjNanikiruQuestion *out)
{
    int t, u;
    int visible[MJ_NANIKIRU_TILES];
    int dora_tile;
    if (!counts || !out) return 0;
    if (mode < 0 || mode > 2) return 0;
    if (difficulty < 0 || difficulty > 2) return 0;
    if (!mj_nanikiru_tile_allowed(mode, drawn)) return 0;
    if (!mj_nanikiru_tile_allowed(mode, dora_indicator)) return 0;
    if (counts_total(counts) != 14) return 0;
    for (t = 0; t < MJ_NANIKIRU_TILES; t++) {
        if (counts[t] < 0 || counts[t] > MJ_MAX_COPIES) return 0;
        if (counts[t] > 0 && !mj_nanikiru_tile_allowed(mode, t))
            return 0;
        if (mode == MJ_NANIKIRU_MODE_CHINITSU && counts[t] > 0 &&
            (t >= 27 || t / 9 != (int)suit))
            return 0;
    }
    if (counts[drawn] == 0) return 0;
    if (aka_tile >= 0) {
        if (aka_tile >= MJ_NANIKIRU_TILES || counts[aka_tile] == 0)
            return 0;
        if (aka_tile != 4 && aka_tile != 13 && aka_tile != 22) return 0;
        if (!mj_nanikiru_tile_allowed(mode, aka_tile)) return 0;
    }
    if (kita_count < 0 || kita_count > 4) return 0;
    if (mode != MJ_NANIKIRU_MODE_SANMA) kita_count = 0;
    if (round_wind < 0 || round_wind > 3) round_wind = 0;
    if (seat_wind < 0 || seat_wind > 3) seat_wind = 0;

    memset(out, 0, sizeof(*out));
    out->difficulty = difficulty;
    out->mode = mode;
    out->suit = (int)suit;
    memcpy(out->counts, counts, sizeof(out->counts));
    out->drawn = drawn;
    out->dora_indicator = dora_indicator;
    dora_tile = mj_nanikiru_dora_from_indicator(mode, dora_indicator);
    out->dora_tile = dora_tile;
    out->aka_tile = aka_tile;
    out->aka = aka_tile >= 0 ? 1 : 0;
    out->kita_count = kita_count;
    out->round_wind = round_wind;
    out->seat_wind = seat_wind;
    out->strategy = -1;
    out->ukeire_best_rank = -1;
    out->high_best_rank = -1;
    out->correct_rank = -1;

    for (t = 0; t < MJ_NANIKIRU_TILES; t++) {
        visible[t] = counts[t] + (t == dora_indicator ? 1 : 0);
        if (t == 30) visible[t] += kita_count;
    }

    out->best_shanten = 99;
    for (t = 0; t < MJ_NANIKIRU_TILES; t++) {
        int c13[MJ_NANIKIRU_TILES];
        if (counts[t] == 0) continue;
        memcpy(c13, counts, sizeof(c13));
        c13[t]--;
        out->valid[t] = 1;
        out->shanten[t] = mj_shanten34(c13, 0);
        out->dora_held[t] = c13[dora_tile];
        out->aka_held[t] = out->aka - (t == aka_tile && out->aka ? 1 : 0);
        out->ukeire_mask[t] = 0;
        out->ukeire_kinds[t] = 0;
        out->ukeire_tiles[t] = 0;
        for (u = 0; u < MJ_NANIKIRU_TILES; u++) {
            int rem;
            if (!mj_nanikiru_tile_allowed(mode, u)) continue;
            if (c13[u] >= MJ_MAX_COPIES) continue;
            c13[u]++;
            if (mj_shanten34(c13, 0) < out->shanten[t]) {
                rem = MJ_MAX_COPIES - visible[u];
                if (rem < 0) rem = 0;
                out->ukeire_mask[t] |= 1ULL << u;
                out->ukeire_kinds[t]++;
                out->ukeire_tiles[t] += rem;
            }
            c13[u]--;
        }
        if (out->shanten[t] < out->best_shanten)
            out->best_shanten = out->shanten[t];
    }
    if (out->best_shanten == 99) return 0;

    if (score_mode > 0) {
        for (t = 0; t < MJ_NANIKIRU_TILES; t++) {
            int c13[MJ_NANIKIRU_TILES];
            if (!out->valid[t]) continue;
            if (score_mode == 1 &&
                out->shanten[t] > out->best_shanten + 1)
                continue;
            memcpy(c13, counts, sizeof(c13));
            c13[t]--;
            if (mode == MJ_NANIKIRU_MODE_CHINITSU) {
                /* アシスト評価を共用 (1色9種へ落とす) */
                int c9[MJ_RANKS], vis9[MJ_RANKS], r;
                int dora_rank = dora_tile % 9;
                MjAssistEval ev;
                for (r = 0; r < MJ_RANKS; r++) {
                    c9[r] = c13[(int)suit * 9 + r];
                    vis9[r] = visible[(int)suit * 9 + r];
                }
                mj_assist_evaluate(c9, NULL, 0, suit, &dora_rank, 1,
                                   out->aka_held[t], vis9, &ev);
                out->score[t] = ev.score;
            } else {
                out->score[t] = score34(c13, dora_tile,
                                        out->dora_held[t],
                                        out->aka_held[t], kita_count,
                                        round_wind, seat_wind);
            }
        }
    }

    /* 受け入れ最大 (最小シャンテンの中で) */
    {
        int best_uke = -1, second = 0;
        for (t = 0; t < MJ_NANIKIRU_TILES; t++) {
            if (!out->valid[t] || out->shanten[t] != out->best_shanten)
                continue;
            if (out->ukeire_tiles[t] > best_uke) {
                best_uke = out->ukeire_tiles[t];
                out->ukeire_best_mask = 1ULL << t;
                out->ukeire_best_rank = t;
            } else if (out->ukeire_tiles[t] == best_uke) {
                out->ukeire_best_mask |= 1ULL << t;
            }
        }
        for (t = 0; t < MJ_NANIKIRU_TILES; t++) {
            int v;
            if (!out->valid[t]) continue;
            if (out->ukeire_best_mask & (1ULL << t)) continue;
            v = out->shanten[t] == out->best_shanten
              ? out->ukeire_tiles[t] : 0;
            if (v > second) second = v;
        }
        out->gap = best_uke - second;
    }

    /* 高打点1位 (シャンテン1悪化は-20、2以上悪化は候補外。
     * 同率は受け入れの多い方だけを正解にする) */
    {
        int best_adj = -1000000, best_uke = -1;
        for (t = 0; t < MJ_NANIKIRU_TILES; t++) {
            int adj;
            if (!out->valid[t]) continue;
            if (out->shanten[t] > out->best_shanten + 1) continue;
            adj = out->score[t] -
                  (out->shanten[t] - out->best_shanten) * 20;
            if (adj > best_adj ||
                (adj == best_adj && out->ukeire_tiles[t] > best_uke)) {
                best_adj = adj;
                best_uke = out->ukeire_tiles[t];
                out->high_best_mask = 1ULL << t;
                out->high_best_rank = t;
            } else if (adj == best_adj &&
                       out->ukeire_tiles[t] == best_uke) {
                out->high_best_mask |= 1ULL << t;
            }
        }
    }

    if (difficulty == MJ_NANIKIRU_HARD) {
        out->correct_mask = out->high_best_mask;
        out->correct_rank = out->high_best_rank;
    } else {
        out->correct_mask = out->ukeire_best_mask;
        out->correct_rank = out->ukeire_best_rank;
    }
    build_aim34(out);
    return 1;
}

int mj_nanikiru_evaluate_ex(const int counts[MJ_NANIKIRU_TILES],
                            int drawn, int dora_indicator, int aka_tile,
                            int mode, MjSuit suit, int difficulty,
                            int kita_count, int round_wind, int seat_wind,
                            MjNanikiruQuestion *out)
{
    return evaluate_internal(counts, drawn, dora_indicator, aka_tile,
                             mode, suit, difficulty, kita_count,
                             round_wind, seat_wind, 2, out);
}

int mj_nanikiru_evaluate(const int counts[MJ_RANKS], int drawn,
                         int dora_indicator, int aka,
                         MjSuit suit, int difficulty,
                         MjNanikiruQuestion *out)
{
    int counts34[MJ_NANIKIRU_TILES];
    int r, base;
    if (!counts || !out) return 0;
    if (drawn < 0 || drawn >= MJ_RANKS) return 0;
    if (dora_indicator < 0 || dora_indicator >= MJ_RANKS) return 0;
    memset(counts34, 0, sizeof(counts34));
    base = (int)suit * 9;
    if (base < 0 || base > 18) return 0;
    for (r = 0; r < MJ_RANKS; r++) counts34[base + r] = counts[r];
    return evaluate_internal(counts34, base + drawn,
                             base + dora_indicator,
                             aka ? base + 4 : -1,
                             MJ_NANIKIRU_MODE_CHINITSU, suit, difficulty,
                             0, 0, 0, 2, out);
}

static int mask_bits64(uint64_t mask)
{
    int n = 0;
    while (mask) { n += (int)(mask & 1ULL); mask >>= 1; }
    return n;
}

/*
 * 自明な浮き牌か (2026-12-24 本人報告「中級でも1mが浮いてるので
 * バカ簡単」への対応)。1枚だけあって面子・搭子に絡んでいない牌、
 * および端の余り牌 (122…の1、…889の9、112…の2、…899の8) を指す。
 * これを切るだけの問題は中級・上級では出さない。
 */
static int obvious_floating(const MjNanikiruQuestion *q, int t)
{
    int r, left, right;
    if (q->counts[t] != 1) return 0;
    if (t >= 27) return 1;              /* 字牌の単騎 */
    r = t % 9;
    left = r > 0 ? q->counts[t - 1] : 0;
    right = r < 8 ? q->counts[t + 1] : 0;
    if (left == 0 && right == 0) return 1;  /* 両隣なし (嵌張のみ含む) */
    /* 端の余り: 122 / 889 (端牌が対子の隣で余っている) */
    if (r == 0 && right >= 2 && q->counts[t + 2] == 0) return 1;
    if (r == 8 && left >= 2 && q->counts[t - 2] == 0) return 1;
    /* 端の対子の余り: 112 / 899 (2・8が端の対子に付いて余っている) */
    if (r == 1 && left >= 2 && right == 0 && q->counts[t + 2] == 0)
        return 1;
    if (r == 7 && right >= 2 && left == 0 && q->counts[t - 2] == 0)
        return 1;
    return 0;
}

/*
 * 中級・上級として自明すぎないか。
 * 清一色 (現行の中級・上級) は浮き牌のある手自体を出さない。
 * 通常34種・三麻は字牌単騎などが普通に混ざるため、
 * 「浮き牌が1種だけで、それを切るのが正解」の形だけを外す。
 */
static int not_trivial(const MjNanikiruQuestion *q)
{
    int t, floating = 0, floating_correct = 0;
    for (t = 0; t < MJ_NANIKIRU_TILES; t++) {
        if (!q->valid[t] || !obvious_floating(q, t)) continue;
        floating++;
        if (q->correct_mask & (1ULL << t)) floating_correct = 1;
    }
    if (q->mode == MJ_NANIKIRU_MODE_CHINITSU) return floating == 0;
    return !(floating == 1 && floating_correct);
}

int mj_nanikiru_fits(const MjNanikiruQuestion *q)
{
    int t, distinct = 0;
    if (!q) return 0;
    if (counts_total(q->counts) != 14) return 0;
    if (mj_shanten34(q->counts, 0) < 0) return 0;  /* 和了形は出さない */
    if (q->best_shanten < 0 || q->ukeire_best_rank < 0) return 0;
    for (t = 0; t < MJ_NANIKIRU_TILES; t++) if (q->valid[t]) distinct++;
    if (distinct < 4) return 0;
    if (q->ukeire_tiles[q->ukeire_best_rank] < 4) return 0;
    if (q->mode == MJ_NANIKIRU_MODE_NORMAL) {
        /* 初級は通常34種。単色 (清一色・混一色) の手は出さない */
        int suits = 0, si;
        for (si = 0; si < 3; si++) {
            int t2, has = 0;
            for (t2 = si * 9; t2 < si * 9 + 9; t2++)
                if (q->counts[t2] > 0) has = 1;
            suits += has;
        }
        if (suits < 2) return 0;
    }

    switch (q->difficulty) {
    case MJ_NANIKIRU_EASY: {
        /* 聴牌〜1シャンテンで、正解がはっきりしている。
         * 通常34種・三麻は受け入れ枚数自体が小さいので差の基準を下げる */
        int need_gap = q->mode == MJ_NANIKIRU_MODE_CHINITSU ? 8 : 6;
        if (q->best_shanten > 1) return 0;
        if (q->gap < need_gap) return 0;
        if (mask_bits64(q->correct_mask) > 3) return 0;
        return 1;
    }
    case MJ_NANIKIRU_NORMAL:
        if (q->best_shanten < 1 || q->best_shanten > 2) return 0;
        /* 受け入れ差1枚は残り枚数の噪声で、正解の根拠にならない */
        if (q->gap < 2 || q->gap > 7) return 0;
        if (q->ukeire_tiles[q->ukeire_best_rank] < 6) return 0;
        if (!not_trivial(q)) return 0;
        return 1;
    default: { /* 上級: 受け入れ最大と高打点が食い違う */
        int u = q->ukeire_best_rank, h = q->high_best_rank;
        if (u < 0 || h < 0 || u == h) return 0;
        if (!not_trivial(q)) return 0;
        if (q->ukeire_best_mask & q->high_best_mask) return 0;
        if (q->best_shanten > 2) return 0;
        if (q->shanten[h] > q->best_shanten + 1) return 0;
        if (q->ukeire_tiles[h] * 2 < q->ukeire_tiles[u]) return 0;
        if (q->ukeire_tiles[u] - q->ukeire_tiles[h] > 12) return 0;
        if (q->score[h] - q->score[u] < 10) return 0;
        return 1;
    }
    }
}

/* 難易度ごとの戦略の重み (合計100) */
static const int strategy_weights[3][MJ_NANIKIRU_STRATEGIES] = {
    { 2, 26, 30, 10, 4, 4, 4, 4, 10, 6 },
    { 34, 12, 0, 22, 12, 2, 4, 6, 4, 4 },
    { 8, 16, 6, 14, 6, 8, 10, 8, 8, 16 }
};

static int pick_strategy(MjNanikiruRng *rng, int difficulty)
{
    int pick = rng_below(rng, 100), s;
    for (s = 0; s < MJ_NANIKIRU_STRATEGIES; s++) {
        pick -= strategy_weights[difficulty][s];
        if (pick < 0) return s;
    }
    return 0;
}

static int fits_relaxed(const MjNanikiruQuestion *q)
{
    if (q->best_shanten < 0 || q->correct_rank < 0) return 0;
    if (mj_shanten34(q->counts, 0) < 0) return 0;
    switch (q->difficulty) {
    case MJ_NANIKIRU_EASY:
        return q->best_shanten <= 1 && q->gap >= 4;
    case MJ_NANIKIRU_NORMAL:
        /* 緩めても浮き牌切りだけの自明問題は戻さない */
        return q->best_shanten >= 1 && q->best_shanten <= 2 &&
               q->gap >= 1 && q->gap <= 10 && not_trivial(q);
    default:
        return q->ukeire_best_rank != q->high_best_rank &&
               q->best_shanten <= 2 && not_trivial(q);
    }
}

int mj_nanikiru_generate_ex(MjNanikiruRng *rng, int difficulty,
                            int mode, MjSuit suit,
                            MjNanikiruQuestion *out)
{
    int attempt;
    MjNanikiruQuestion fallback;
    int have_fallback = 0;
    if (!rng || !out) return 0;
    if (difficulty < 0 || difficulty > 2) difficulty = 0;
    if (mode < 0 || mode > 2) mode = MJ_NANIKIRU_MODE_CHINITSU;
    memset(&fallback, 0, sizeof(fallback));

    for (attempt = 0; attempt < 6000; attempt++) {
        int counts[MJ_NANIKIRU_TILES];
        int strategy = pick_strategy(rng, difficulty);
        int drawn = build_candidate(rng, strategy, difficulty, mode,
                                    suit, counts);
        int indicator, aka_tile, kita, round_wind, seat_wind;
        MjNanikiruQuestion q;
        if (drawn < 0) drawn = pick_present(rng, counts);
        if (drawn < 0) continue;
        {
            int sh14 = mj_shanten34(counts, 0);
            if (sh14 < 0) continue;
            if (difficulty == MJ_NANIKIRU_EASY && sh14 > 1) continue;
            if (difficulty == MJ_NANIKIRU_NORMAL &&
                (sh14 < 1 || sh14 > 2)) continue;
            if (difficulty == MJ_NANIKIRU_HARD && sh14 > 2) continue;
        }
        choose_situation(rng, strategy, difficulty, mode, suit, counts,
                         &indicator, &aka_tile, &kita,
                         &round_wind, &seat_wind);
        if (!evaluate_internal(counts, drawn, indicator, aka_tile,
                               mode, suit, difficulty, kita,
                               round_wind, seat_wind,
                               difficulty == MJ_NANIKIRU_HARD ? 1 : 0,
                               &q))
            continue;
        q.strategy = strategy;
        if (mj_nanikiru_fits(&q) ||
            (attempt >= 1200 && fits_relaxed(&q))) {
            if (!evaluate_internal(counts, drawn, indicator, aka_tile,
                                   mode, suit, difficulty, kita,
                                   round_wind, seat_wind, 2, &q))
                continue;
            q.strategy = strategy;
            *out = q;
            return 1;
        }
        if (!have_fallback && q.best_shanten >= 0 &&
            q.best_shanten <= 2 && q.correct_rank >= 0 &&
            (difficulty == MJ_NANIKIRU_EASY || not_trivial(&q)) &&
            mj_shanten34(q.counts, 0) >= 0) {
            fallback = q;
            have_fallback = 1;
        }
    }
    if (have_fallback) {
        *out = fallback;
        return 1;
    }
    return 0;
}

int mj_nanikiru_generate(MjNanikiruRng *rng, int difficulty,
                         MjSuit suit, MjNanikiruQuestion *out)
{
    return mj_nanikiru_generate_ex(rng, difficulty,
                                   MJ_NANIKIRU_MODE_CHINITSU, suit, out);
}

void mj_nanikiru_judge(const MjNanikiruQuestion *q, int tile,
                       int hint_used,
                       MjNanikiruGrade *grade_out, int *points_out)
{
    MjNanikiruGrade grade = MJ_NANIKIRU_WRONG;
    int points = 0;
    if (q && tile >= 0 && tile < MJ_NANIKIRU_TILES && q->valid[tile]) {
        if (q->correct_mask & (1ULL << tile)) {
            grade = MJ_NANIKIRU_CORRECT;
            points = 100;
        } else if (q->difficulty == MJ_NANIKIRU_HARD &&
                   (q->ukeire_best_mask & (1ULL << tile))) {
            grade = MJ_NANIKIRU_CLOSE;
            points = 50;
        } else if (q->shanten[tile] == q->best_shanten &&
                   q->ukeire_best_rank >= 0 &&
                   q->ukeire_tiles[tile] * 2 >=
                       q->ukeire_tiles[q->ukeire_best_rank]) {
            grade = MJ_NANIKIRU_CLOSE;
            points = 50;
        }
    }
    if (hint_used && q && q->difficulty != MJ_NANIKIRU_EASY)
        points /= 2;
    if (grade_out) *grade_out = grade;
    if (points_out) *points_out = points;
}

int mj_nanikiru_remaining(const MjNanikiruQuestion *q, int tile)
{
    int visible;
    if (!q || tile < 0 || tile >= MJ_NANIKIRU_TILES) return 0;
    visible = q->counts[tile] + (tile == q->dora_indicator ? 1 : 0);
    if (tile == 30) visible += q->kita_count;
    return visible >= MJ_MAX_COPIES ? 0 : MJ_MAX_COPIES - visible;
}

int mj_nanikiru_ranking(const MjNanikiruQuestion *q,
                        int order[MJ_NANIKIRU_TILES])
{
    int n = 0, t, i, j;
    if (!q || !order) return 0;
    for (t = 0; t < MJ_NANIKIRU_TILES; t++)
        if (q->valid[t]) order[n++] = t;
    for (i = 0; i < n; i++) {
        for (j = i + 1; j < n; j++) {
            int a = order[i], b = order[j], swap = 0;
            if (q->difficulty == MJ_NANIKIRU_HARD) {
                int adj_a = q->score[a] -
                            (q->shanten[a] - q->best_shanten) * 20;
                int adj_b = q->score[b] -
                            (q->shanten[b] - q->best_shanten) * 20;
                if (q->shanten[a] > q->best_shanten + 1) adj_a = -100000;
                if (q->shanten[b] > q->best_shanten + 1) adj_b = -100000;
                if (adj_a != adj_b) swap = adj_b > adj_a;
                else if (q->ukeire_tiles[a] != q->ukeire_tiles[b])
                    swap = q->ukeire_tiles[b] > q->ukeire_tiles[a];
                else swap = q->shanten[b] < q->shanten[a];
            } else {
                if (q->shanten[a] != q->shanten[b])
                    swap = q->shanten[b] < q->shanten[a];
                else if (q->ukeire_tiles[a] != q->ukeire_tiles[b])
                    swap = q->ukeire_tiles[b] > q->ukeire_tiles[a];
                else if (q->ukeire_kinds[a] != q->ukeire_kinds[b])
                    swap = q->ukeire_kinds[b] > q->ukeire_kinds[a];
                else swap = q->score[b] > q->score[a];
            }
            if (swap) { order[i] = b; order[j] = a; }
        }
    }
    return n;
}
