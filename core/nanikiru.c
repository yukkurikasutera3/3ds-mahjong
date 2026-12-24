/*
 * nanikiru.c - 何切る (1人モード) の問題生成・判定 (nanikiru.h 参照)
 *
 * 問題候補は固定リストではなく生成方式。複数の生成戦略を乱数で
 * 切り替えて候補を大量に作り、全ての切りを評価して難易度条件に
 * 合うものだけを出題する。
 */
#include <string.h>
#include "nanikiru.h"

/* ---------- 乱数 (xorshift32) ---------- */

void mj_nanikiru_rng_seed(MjNanikiruRng *rng, uint32_t seed)
{
    if (!rng) return;
    rng->state = seed ? seed : 0x9E3779B9u;
    /* 初期状態の偏りをほぐす */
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

/* 0..n-1 */
static int rng_below(MjNanikiruRng *rng, int n)
{
    if (n <= 1) return 0;
    return (int)(mj_nanikiru_rng_next(rng) % (uint32_t)n);
}

/* percent % で 1 */
static int rng_chance(MjNanikiruRng *rng, int percent)
{
    return rng_below(rng, 100) < percent;
}

/* ---------- 手牌構築ヘルパ ---------- */

static int counts_total(const int counts[MJ_RANKS])
{
    int r, n = 0;
    for (r = 0; r < MJ_RANKS; r++) n += counts[r];
    return n;
}

static int try_add(int counts[MJ_RANKS], int rank)
{
    if (rank < 0 || rank >= MJ_RANKS) return 0;
    if (counts[rank] >= MJ_MAX_COPIES) return 0;
    counts[rank]++;
    return 1;
}

/* 順子 (start..start+2) を足せるなら足して 1 */
static int try_add_seq(int counts[MJ_RANKS], int start)
{
    if (start < 0 || start > 6) return 0;
    if (counts[start] >= 4 || counts[start + 1] >= 4 ||
        counts[start + 2] >= 4)
        return 0;
    counts[start]++; counts[start + 1]++; counts[start + 2]++;
    return 1;
}

static int try_add_triplet(int counts[MJ_RANKS], int rank)
{
    if (rank < 0 || rank >= MJ_RANKS) return 0;
    if (counts[rank] > 1) return 0;
    counts[rank] += 3;
    return 1;
}

static int try_add_pair(int counts[MJ_RANKS], int rank)
{
    if (rank < 0 || rank >= MJ_RANKS) return 0;
    if (counts[rank] > 2) return 0;
    counts[rank] += 2;
    return 1;
}

/* 残り枚数に比例してランダムな rank を選ぶ。allowed は rank ビット
 * (0 なら全 rank)。選べなければ -1。 */
static int pick_remaining(MjNanikiruRng *rng, const int counts[MJ_RANKS],
                          int allowed_mask)
{
    int r, total = 0, pick;
    for (r = 0; r < MJ_RANKS; r++) {
        if (allowed_mask && !(allowed_mask & (1 << r))) continue;
        if (counts[r] < MJ_MAX_COPIES) total += MJ_MAX_COPIES - counts[r];
    }
    if (total <= 0) return -1;
    pick = rng_below(rng, total);
    for (r = 0; r < MJ_RANKS; r++) {
        int rem;
        if (allowed_mask && !(allowed_mask & (1 << r))) continue;
        rem = MJ_MAX_COPIES - counts[r];
        if (rem <= 0) continue;
        if (pick < rem) return r;
        pick -= rem;
    }
    return -1;
}

/* 手牌にある牌を枚数比例で選ぶ */
static int pick_present(MjNanikiruRng *rng, const int counts[MJ_RANKS])
{
    int r, total = counts_total(counts), pick;
    if (total <= 0) return -1;
    pick = rng_below(rng, total);
    for (r = 0; r < MJ_RANKS; r++) {
        if (pick < counts[r]) return r;
        pick -= counts[r];
    }
    return -1;
}

/* target 枚までランダムに埋める */
static void fill_to(MjNanikiruRng *rng, int counts[MJ_RANKS], int target,
                    int allowed_mask)
{
    int guard = 0;
    while (counts_total(counts) < target && guard++ < 200) {
        int r = pick_remaining(rng, counts, allowed_mask);
        if (r < 0) {
            if (allowed_mask) { allowed_mask = 0; continue; }
            break;
        }
        counts[r]++;
    }
}

/* k 枚をランダムな牌へ差し替える (形を崩す) */
static void mutate(MjNanikiruRng *rng, int counts[MJ_RANKS], int k,
                   int allowed_mask)
{
    int i;
    for (i = 0; i < k; i++) {
        int from = pick_present(rng, counts);
        int to;
        if (from < 0) return;
        counts[from]--;
        to = pick_remaining(rng, counts, allowed_mask);
        if (to < 0) to = pick_remaining(rng, counts, 0);
        if (to < 0) { counts[from]++; return; }
        counts[to]++;
    }
}

/* 和了形14枚を作る。seq_percent は面子が順子になる割合。
 * allowed_mask があればその rank だけで作る (断ヤオ等)。 */
static int make_winning(MjNanikiruRng *rng, int counts[MJ_RANKS],
                        int seq_percent, int allowed_mask)
{
    int attempt;
    for (attempt = 0; attempt < 200; attempt++) {
        int g, ok = 1;
        int ranks[MJ_RANKS], nr = 0, r;
        memset(counts, 0, sizeof(int) * MJ_RANKS);
        for (r = 0; r < MJ_RANKS; r++)
            if (!allowed_mask || (allowed_mask & (1 << r))) ranks[nr++] = r;
        if (nr == 0) return 0;
        if (!try_add_pair(counts, ranks[rng_below(rng, nr)])) continue;
        for (g = 0; g < 4 && ok; g++) {
            int tries;
            ok = 0;
            for (tries = 0; tries < 40 && !ok; tries++) {
                if (rng_chance(rng, seq_percent)) {
                    int start = rng_below(rng, 7);
                    if (allowed_mask &&
                        ((allowed_mask & (1 << start)) == 0 ||
                         (allowed_mask & (1 << (start + 1))) == 0 ||
                         (allowed_mask & (1 << (start + 2))) == 0))
                        continue;
                    ok = try_add_seq(counts, start);
                } else {
                    ok = try_add_triplet(counts,
                                         ranks[rng_below(rng, nr)]);
                }
            }
        }
        if (ok && counts_total(counts) == 14) return 1;
    }
    return 0;
}

/* 断片 (面子・搭子・対子・孤立牌) を組み立てる */
static void make_fragments(MjNanikiruRng *rng, int counts[MJ_RANKS],
                           int allowed_mask)
{
    int guard = 0;
    memset(counts, 0, sizeof(int) * MJ_RANKS);
    while (counts_total(counts) < 11 && guard++ < 60) {
        int kind = rng_below(rng, 100);
        if (kind < 34) {            /* 順子 */
            try_add_seq(counts, rng_below(rng, 7));
        } else if (kind < 48) {     /* 刻子 */
            try_add_triplet(counts, rng_below(rng, MJ_RANKS));
        } else if (kind < 66) {     /* 対子 */
            try_add_pair(counts, rng_below(rng, MJ_RANKS));
        } else if (kind < 88) {     /* 搭子 (両面・辺張・嵌張) */
            int r = rng_below(rng, MJ_RANKS);
            int d = rng_chance(rng, 70) ? 1 : 2;
            if (r + d < MJ_RANKS && counts[r] < 4 && counts[r + d] < 4) {
                counts[r]++; counts[r + d]++;
            }
        } else {                    /* 孤立牌 */
            try_add(counts, rng_below(rng, MJ_RANKS));
        }
    }
    fill_to(rng, counts, 14, allowed_mask);
}

/* ---------- 生成戦略 ----------
 * 戻り値はツモ牌 rank (指定なしは -1 で後からランダムに選ぶ)。
 * どの戦略も counts を14枚・各種4枚以下にする。 */

#define MASK_TANYAO 0x0FE  /* rank1..7 (2〜8) */
#define MASK_GREEN  0x0AE  /* rank1,2,3,5,7 (索子2,3,4,6,8) */

static int build_candidate(MjNanikiruRng *rng, int strategy,
                           int difficulty, MjSuit suit,
                           int counts[MJ_RANKS])
{
    int drawn = -1;
    memset(counts, 0, sizeof(int) * MJ_RANKS);
    switch (strategy) {
    case 0: /* 完全ランダム */
        fill_to(rng, counts, 14, 0);
        break;
    case 1: { /* 和了形から数枚崩す */
        int k = difficulty == MJ_NANIKIRU_EASY ? 1 + rng_below(rng, 2)
              : difficulty == MJ_NANIKIRU_NORMAL ? 2 + rng_below(rng, 2)
              : 2 + rng_below(rng, 3);
        if (!make_winning(rng, counts, 55 + rng_below(rng, 40), 0))
            fill_to(rng, counts, 14, 0);
        else
            mutate(rng, counts, k, 0);
        break;
    }
    case 2: { /* 聴牌形13枚 + ツモ1枚 */
        if (make_winning(rng, counts, 55 + rng_below(rng, 40), 0)) {
            int from = pick_present(rng, counts);
            if (from >= 0) counts[from]--;
            if (rng_chance(rng, 70)) {
                /* 孤立した牌をツモると「それを切る」が明確になる */
                int best = 99, cands[MJ_RANKS], nc = 0, r;
                for (r = 0; r < MJ_RANKS; r++) {
                    int iso;
                    if (counts[r] >= MJ_MAX_COPIES) continue;
                    iso = counts[r] * 3 +
                          (r > 0 ? counts[r - 1] : 0) +
                          (r < 8 ? counts[r + 1] : 0) +
                          (r > 1 ? counts[r - 2] : 0) +
                          (r < 7 ? counts[r + 2] : 0);
                    if (r == 0 || r == 8) iso -= 1;
                    if (iso < best) { best = iso; nc = 0; cands[nc++] = r; }
                    else if (iso == best) cands[nc++] = r;
                }
                drawn = nc > 0 ? cands[rng_below(rng, nc)] : -1;
            } else {
                drawn = pick_remaining(rng, counts, 0);
            }
            if (drawn >= 0) counts[drawn]++;
            else fill_to(rng, counts, 14, 0);
        } else {
            fill_to(rng, counts, 14, 0);
        }
        break;
    }
    case 3: /* 断片組み立て */
        make_fragments(rng, counts, 0);
        break;
    case 4: { /* 対子寄り (七対子狙い) */
        int pairs = 4 + rng_below(rng, 4), i;
        for (i = 0; i < pairs; i++)
            try_add_pair(counts, rng_below(rng, MJ_RANKS));
        fill_to(rng, counts, 14, 0);
        if (rng_chance(rng, 50)) mutate(rng, counts, 1, 0);
        break;
    }
    case 5: /* 断ヤオ寄り (2〜8だけ) */
        if (rng_chance(rng, 60) &&
            make_winning(rng, counts, 70, MASK_TANYAO))
            mutate(rng, counts, 1 + rng_below(rng, 3), MASK_TANYAO);
        else {
            make_fragments(rng, counts, MASK_TANYAO);
            /* 断片は全 rank で作るため端牌を中張へ寄せ直す */
            {
                int guard = 0;
                while ((counts[0] > 0 || counts[8] > 0) && guard++ < 20) {
                    int from = counts[0] > 0 ? 0 : 8;
                    int to = pick_remaining(rng, counts, MASK_TANYAO);
                    if (to < 0) break;
                    counts[from]--; counts[to]++;
                }
            }
        }
        break;
    case 6: { /* 一気通貫・九蓮・緑一色寄りの特殊形 */
        int kind = rng_below(rng, 3);
        if (kind == 0) {        /* 123・456・789 の断片 */
            int s;
            for (s = 0; s < 3; s++) {
                if (rng_chance(rng, 80)) try_add_seq(counts, s * 3);
                else {
                    try_add(counts, s * 3);
                    try_add(counts, s * 3 + 1);
                }
            }
            try_add_pair(counts, rng_below(rng, MJ_RANKS));
            fill_to(rng, counts, 14, 0);
        } else if (kind == 1) { /* 九蓮寄り 1112345678999+1 */
            static const int base[MJ_RANKS] = {3,1,1,1,1,1,1,1,3};
            int r;
            for (r = 0; r < MJ_RANKS; r++) counts[r] = base[r];
            fill_to(rng, counts, 14, 0);
            mutate(rng, counts, 1 + rng_below(rng, 3), 0);
        } else if (suit == MJ_SUIT_SOU) { /* 緑一色寄り */
            if (make_winning(rng, counts, 40, MASK_GREEN))
                mutate(rng, counts, 1 + rng_below(rng, 3), 0);
            else
                fill_to(rng, counts, 14, MASK_GREEN);
        } else {                /* 萬・筒では順子多めの和了形崩し */
            if (make_winning(rng, counts, 90, 0))
                mutate(rng, counts, 1 + rng_below(rng, 3), 0);
            else
                fill_to(rng, counts, 14, 0);
        }
        break;
    }
    case 7: { /* 刻子寄り (対々和・三暗刻狙い) */
        int trips = 2 + rng_below(rng, 3), i;
        for (i = 0; i < trips; i++)
            try_add_triplet(counts, rng_below(rng, MJ_RANKS));
        try_add_pair(counts, rng_below(rng, MJ_RANKS));
        if (rng_chance(rng, 60)) try_add_seq(counts, rng_below(rng, 7));
        fill_to(rng, counts, 14, 0);
        break;
    }
    case 8: { /* 同順子・順子多め (一盃口・平和狙い) */
        int start = rng_below(rng, 7);
        try_add_seq(counts, start);
        try_add_seq(counts, start);
        if (rng_chance(rng, 40)) try_add_seq(counts, start);
        try_add_seq(counts, rng_below(rng, 7));
        try_add_pair(counts, rng_below(rng, MJ_RANKS));
        fill_to(rng, counts, 14, 0);
        if (rng_chance(rng, 50)) mutate(rng, counts, 1, 0);
        break;
    }
    default: { /* 9: ドラ・赤ドラ絡み (5や対子・刻子を仕込む) */
        if (rng_chance(rng, 55) && make_winning(rng, counts, 65, 0))
            mutate(rng, counts, 2 + rng_below(rng, 2), 0);
        else
            make_fragments(rng, counts, 0);
        /* 赤5の材料として5を最低1枚、ドラ候補の対子を仕込む */
        if (counts[4] == 0) {
            int from = pick_present(rng, counts);
            if (from >= 0 && from != 4) {
                counts[from]--; counts[4]++;
            }
        }
        if (rng_chance(rng, 70)) {
            int r = rng_below(rng, MJ_RANKS);
            int guard = 0;
            while (counts[r] < 2 && guard++ < 4) {
                int from = pick_present(rng, counts);
                if (from < 0 || from == r) break;
                counts[from]--; counts[r]++;
            }
        }
        break;
    }
    }
    if (counts_total(counts) != 14) {
        /* 念のため枚数を合わせる (通常は到達しない) */
        while (counts_total(counts) > 14) {
            int from = pick_present(rng, counts);
            if (from < 0) break;
            counts[from]--;
        }
        fill_to(rng, counts, 14, 0);
        drawn = -1;
    }
    return drawn;
}

/* ドラ表示牌と赤ドラの有無を決める */
static void choose_dora_aka(MjNanikiruRng *rng, int strategy,
                            int difficulty, const int counts[MJ_RANKS],
                            int *indicator_out, int *aka_out)
{
    int want_dora_held = difficulty == MJ_NANIKIRU_HARD || strategy == 9;
    int indicator;
    if (want_dora_held || rng_chance(rng, 35)) {
        /* 手牌にある rank をドラにする (表示牌はその1つ前) */
        int cands[MJ_RANKS], nc = 0, r;
        for (r = 0; r < MJ_RANKS; r++)
            if (counts[r] >= 1 && counts[r] <= 3) cands[nc++] = r;
        if (nc > 0) {
            int dora = cands[rng_below(rng, nc)];
            indicator = (dora + MJ_RANKS - 1) % MJ_RANKS;
        } else {
            indicator = rng_below(rng, MJ_RANKS);
        }
    } else {
        indicator = rng_below(rng, MJ_RANKS);
    }
    *indicator_out = indicator;
    *aka_out = counts[4] > 0 &&
               rng_chance(rng, want_dora_held ? 80 : 40) ? 1 : 0;
}

/* ---------- 評価 ---------- */

/* score_mode: 0=高打点評価なし (生成の高速判定用)
 *             1=高打点候補 (最小シャンテン+1以内) だけ評価
 *             2=全ての切りを評価 */
static int evaluate_internal(const int counts[MJ_RANKS], int drawn,
                             int dora_indicator, int aka,
                             MjSuit suit, int difficulty,
                             int score_mode,
                             MjNanikiruQuestion *out)
{
    int r, t;
    int visible[MJ_RANKS];
    int dora_rank;
    if (!counts || !out) return 0;
    if (drawn < 0 || drawn >= MJ_RANKS) return 0;
    if (dora_indicator < 0 || dora_indicator >= MJ_RANKS) return 0;
    if (difficulty < 0 || difficulty > 2) return 0;
    if (counts_total(counts) != 14) return 0;
    for (r = 0; r < MJ_RANKS; r++)
        if (counts[r] < 0 || counts[r] > MJ_MAX_COPIES) return 0;
    if (counts[drawn] == 0) return 0;

    memset(out, 0, sizeof(*out));
    out->difficulty = difficulty;
    out->suit = (int)suit;
    memcpy(out->counts, counts, sizeof(out->counts));
    out->drawn = drawn;
    out->dora_indicator = dora_indicator;
    dora_rank = (dora_indicator + 1) % MJ_RANKS;
    out->dora_rank = dora_rank;
    out->aka = (aka && counts[4] > 0) ? 1 : 0;
    out->strategy = -1;
    out->ukeire_best_rank = -1;
    out->high_best_rank = -1;
    out->correct_rank = -1;

    for (r = 0; r < MJ_RANKS; r++)
        visible[r] = counts[r] + (r == dora_indicator ? 1 : 0);

    out->best_shanten = 99;
    for (r = 0; r < MJ_RANKS; r++) {
        int c13[MJ_RANKS];
        if (counts[r] == 0) continue;
        memcpy(c13, counts, sizeof(c13));
        c13[r]--;
        out->valid[r] = 1;
        out->shanten[r] = mj_shanten(c13, 0);
        out->dora_held[r] = c13[dora_rank];
        out->aka_held[r] = out->aka - (r == 4 && out->aka ? 1 : 0);
        /* 受け入れ (シャンテンが下がる牌) とその内訳 */
        out->ukeire_mask[r] = 0;
        out->ukeire_kinds[r] = 0;
        out->ukeire_tiles[r] = 0;
        for (t = 0; t < MJ_RANKS; t++) {
            if (c13[t] >= MJ_MAX_COPIES) continue;
            c13[t]++;
            if (mj_shanten(c13, 0) < out->shanten[r]) {
                out->ukeire_mask[r] |= 1 << t;
                out->ukeire_kinds[r]++;
                out->ukeire_tiles[r] += mj_remaining_count(visible, t);
            }
            c13[t]--;
        }
        if (out->shanten[r] < out->best_shanten)
            out->best_shanten = out->shanten[r];
    }
    /* 高打点評価 (アシスト共用)。生成の高速判定では省く */
    if (score_mode > 0) {
        for (r = 0; r < MJ_RANKS; r++) {
            int c13[MJ_RANKS];
            MjAssistEval ev;
            if (!out->valid[r]) continue;
            if (score_mode == 1 &&
                out->shanten[r] > out->best_shanten + 1)
                continue;
            memcpy(c13, counts, sizeof(c13));
            c13[r]--;
            mj_assist_evaluate(c13, NULL, 0, suit, &dora_rank, 1,
                               out->aka_held[r], visible, &ev);
            out->score[r] = ev.score;
        }
    }
    if (out->best_shanten == 99) return 0;

    /* 受け入れ最大 (最小シャンテンの中で) */
    {
        int best_uke = -1;
        for (r = 0; r < MJ_RANKS; r++) {
            if (!out->valid[r] || out->shanten[r] != out->best_shanten)
                continue;
            if (out->ukeire_tiles[r] > best_uke) {
                best_uke = out->ukeire_tiles[r];
                out->ukeire_best_mask = 1 << r;
                out->ukeire_best_rank = r;
            } else if (out->ukeire_tiles[r] == best_uke) {
                out->ukeire_best_mask |= 1 << r;
            }
        }
        /* 2位との差。シャンテンで劣る切りは受け入れ0として数える */
        {
            int second = 0;
            for (r = 0; r < MJ_RANKS; r++) {
                int v;
                if (!out->valid[r]) continue;
                if (out->ukeire_best_mask & (1 << r)) continue;
                v = out->shanten[r] == out->best_shanten
                  ? out->ukeire_tiles[r] : 0;
                if (v > second) second = v;
            }
            out->gap = best_uke - second;
        }
    }

    /* 高打点1位 (アシスト高打点と同じ軸: シャンテン1悪化は-20、
     * 2以上悪化は候補外。同率は受け入れの多い方だけを正解にする) */
    {
        int best_adj = -1000000, best_uke = -1;
        for (r = 0; r < MJ_RANKS; r++) {
            int adj;
            if (!out->valid[r]) continue;
            if (out->shanten[r] > out->best_shanten + 1) continue;
            adj = out->score[r] - (out->shanten[r] - out->best_shanten) * 20;
            if (adj > best_adj ||
                (adj == best_adj && out->ukeire_tiles[r] > best_uke)) {
                best_adj = adj;
                best_uke = out->ukeire_tiles[r];
                out->high_best_mask = 1 << r;
                out->high_best_rank = r;
            } else if (adj == best_adj &&
                       out->ukeire_tiles[r] == best_uke) {
                out->high_best_mask |= 1 << r;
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
    return 1;
}

int mj_nanikiru_evaluate(const int counts[MJ_RANKS], int drawn,
                         int dora_indicator, int aka,
                         MjSuit suit, int difficulty,
                         MjNanikiruQuestion *out)
{
    return evaluate_internal(counts, drawn, dora_indicator, aka,
                             suit, difficulty, 2, out);
}

static int mask_bits(int mask)
{
    int n = 0;
    while (mask) { n += mask & 1; mask >>= 1; }
    return n;
}

int mj_nanikiru_fits(const MjNanikiruQuestion *q)
{
    int r, distinct = 0;
    if (!q) return 0;
    if (counts_total(q->counts) != 14) return 0;
    /* 既に和了形の手は出題しない */
    if (mj_shanten(q->counts, 0) < 0) return 0;
    if (q->best_shanten < 0 || q->ukeire_best_rank < 0) return 0;
    for (r = 0; r < MJ_RANKS; r++) if (q->valid[r]) distinct++;
    if (distinct < 4) return 0;
    if (q->ukeire_tiles[q->ukeire_best_rank] < 4) return 0;

    switch (q->difficulty) {
    case MJ_NANIKIRU_EASY:
        /* 聴牌〜1シャンテンで、正解がはっきりしている */
        if (q->best_shanten > 1) return 0;
        if (q->gap < 8) return 0;
        if (mask_bits(q->correct_mask) > 3) return 0;
        return 1;
    case MJ_NANIKIRU_NORMAL:
        /* 1〜2シャンテンで、正解と2位が近い */
        if (q->best_shanten < 1 || q->best_shanten > 2) return 0;
        if (q->gap < 1 || q->gap > 7) return 0;
        if (q->ukeire_tiles[q->ukeire_best_rank] < 6) return 0;
        return 1;
    default: { /* 上級: 受け入れ最大と高打点が食い違う */
        int u = q->ukeire_best_rank, h = q->high_best_rank;
        if (u < 0 || h < 0 || u == h) return 0;
        if (q->ukeire_best_mask & q->high_best_mask) return 0;
        if (q->best_shanten > 2) return 0;
        if (q->shanten[h] > q->best_shanten + 1) return 0;
        /* 高打点側も受け入れが半分以上ある (無謀な切りでない) */
        if (q->ukeire_tiles[h] * 2 < q->ukeire_tiles[u]) return 0;
        /* 受け入れを捨てすぎていない */
        if (q->ukeire_tiles[u] - q->ukeire_tiles[h] > 12) return 0;
        /* 高打点側が明確に上 (ドラ・赤の保持差か評価差) */
        if (q->score[h] - q->score[u] < 10) return 0;
        return 1;
    }
    }
}

/* 難易度ごとの戦略の重み (合計100) */
static const int strategy_weights[3][MJ_NANIKIRU_STRATEGIES] = {
    /* 初級: 聴牌・1シャンテンで差の大きい形が出やすい系統を厚く */
    { 2, 26, 30, 10, 4, 4, 4, 4, 10, 6 },
    /* 中級: 差の小さい形はランダムと断片から出やすい */
    { 34, 12, 0, 22, 12, 2, 4, 6, 4, 4 },
    /* 上級: ドラ・赤絡みと役狙いの形を厚く */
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

/* 試行が長引いた時の緩和条件 (待ち時間の上限を抑える保険。
 * 通常は厳密条件で先に見つかる) */
static int fits_relaxed(const MjNanikiruQuestion *q)
{
    if (q->best_shanten < 0 || q->correct_rank < 0) return 0;
    if (mj_shanten(q->counts, 0) < 0) return 0;
    switch (q->difficulty) {
    case MJ_NANIKIRU_EASY:
        return q->best_shanten <= 1 && q->gap >= 5;
    case MJ_NANIKIRU_NORMAL:
        return q->best_shanten >= 1 && q->best_shanten <= 2 &&
               q->gap >= 1 && q->gap <= 10;
    default:
        return q->ukeire_best_rank != q->high_best_rank &&
               q->best_shanten <= 2;
    }
}

int mj_nanikiru_generate(MjNanikiruRng *rng, int difficulty,
                         MjSuit suit, MjNanikiruQuestion *out)
{
    int attempt;
    MjNanikiruQuestion fallback;
    int have_fallback = 0;
    if (!rng || !out) return 0;
    if (difficulty < 0 || difficulty > 2) difficulty = 0;
    memset(&fallback, 0, sizeof(fallback));

    for (attempt = 0; attempt < 4000; attempt++) {
        int counts[MJ_RANKS];
        int strategy = pick_strategy(rng, difficulty);
        int drawn = build_candidate(rng, strategy, difficulty, suit, counts);
        int indicator, aka;
        MjNanikiruQuestion q;
        if (drawn < 0) drawn = pick_present(rng, counts);
        if (drawn < 0) continue;
        /* 安い事前判定: 14枚のシャンテンで難易度範囲外を弾く */
        {
            int sh14 = mj_shanten(counts, 0);
            if (sh14 < 0) continue;   /* 和了形は出題しない */
            if (difficulty == MJ_NANIKIRU_EASY && sh14 > 1) continue;
            if (difficulty == MJ_NANIKIRU_NORMAL &&
                (sh14 < 1 || sh14 > 2)) continue;
            if (difficulty == MJ_NANIKIRU_HARD && sh14 > 2) continue;
        }
        choose_dora_aka(rng, strategy, difficulty, counts,
                        &indicator, &aka);
        if (!evaluate_internal(counts, drawn, indicator, aka,
                               suit, difficulty,
                               difficulty == MJ_NANIKIRU_HARD ? 1 : 0,
                               &q))
            continue;
        q.strategy = strategy;
        if (mj_nanikiru_fits(&q) ||
            (attempt >= 800 && fits_relaxed(&q))) {
            /* 解説・順位付け用に高打点評価を全切り分そろえる */
            if (!evaluate_internal(counts, drawn, indicator, aka,
                                   suit, difficulty, 2, &q))
                continue;
            q.strategy = strategy;
            *out = q;
            return 1;
        }
        /* 条件外でも「出題はできる」候補を控えておく (保険) */
        if (!have_fallback && q.best_shanten >= 0 &&
            q.best_shanten <= 2 && q.correct_rank >= 0 &&
            mj_shanten(q.counts, 0) >= 0) {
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

void mj_nanikiru_judge(const MjNanikiruQuestion *q, int rank,
                       int hint_used,
                       MjNanikiruGrade *grade_out, int *points_out)
{
    MjNanikiruGrade grade = MJ_NANIKIRU_WRONG;
    int points = 0;
    if (q && rank >= 0 && rank < MJ_RANKS && q->valid[rank]) {
        if (q->correct_mask & (1 << rank)) {
            grade = MJ_NANIKIRU_CORRECT;
            points = 100;
        } else if (q->difficulty == MJ_NANIKIRU_HARD &&
                   (q->ukeire_best_mask & (1 << rank))) {
            /* 上級で受け入れ最大を選んだら惜しい */
            grade = MJ_NANIKIRU_CLOSE;
            points = 50;
        } else if (q->shanten[rank] == q->best_shanten &&
                   q->ukeire_best_rank >= 0 &&
                   q->ukeire_tiles[rank] * 2 >=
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

int mj_nanikiru_remaining(const MjNanikiruQuestion *q, int rank)
{
    int visible;
    if (!q || rank < 0 || rank >= MJ_RANKS) return 0;
    visible = q->counts[rank] + (rank == q->dora_indicator ? 1 : 0);
    return visible >= MJ_MAX_COPIES ? 0 : MJ_MAX_COPIES - visible;
}

int mj_nanikiru_ranking(const MjNanikiruQuestion *q, int order[MJ_RANKS])
{
    int n = 0, r, i, j;
    if (!q || !order) return 0;
    for (r = 0; r < MJ_RANKS; r++)
        if (q->valid[r]) order[n++] = r;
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
