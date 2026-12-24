/*
 * shanten34.c - 通常麻雀34種のシャンテン計算 (shanten34.h 参照)
 *
 * 通常形は色別分解: 各色について (面子数, 雀頭) ごとの搭子数
 * 最大値を求めて合成する。色パターンはメモ化するので、17歩の
 * 構築探索のように同じ色を何万回も評価する場面でも速い
 * (2026-12-25 高速化。旧DFSとランダム20万手で一致確認)。
 */
#include <stdint.h>
#include <string.h>
#include "shanten34.h"

static int counts_valid(const int counts[MJ_TILES34])
{
    int i;
    if (!counts) return 0;
    for (i = 0; i < MJ_TILES34; i++)
        if (counts[i] < 0 || counts[i] > 4) return 0;
    return 1;
}

/* ---- 色別分解+メモ化版 (高速化) ----
 * 各色について (面子数m, 雀頭p) ごとの搭子数tの最大値を
 * 4bit×10 のパックで表す。同じ色パターンは何度も出るので
 * メモ化が効く。 */
#define SUIT_MEMO_SIZE 16384
static uint32_t suit_memo_key[SUIT_MEMO_SIZE];
static uint64_t suit_memo_val[SUIT_MEMO_SIZE];
static uint8_t suit_memo_valid[SUIT_MEMO_SIZE];

static uint64_t pack_merge(uint64_t a, uint64_t b)
{
    int i;
    for (i = 0; i < 10; i++) {
        int av = (int)((a >> (i * 4)) & 0xF);
        int bv = (int)((b >> (i * 4)) & 0xF);
        if (bv > av) {
            a &= ~(0xFULL << (i * 4));
            a |= (uint64_t)bv << (i * 4);
        }
    }
    return a;
}
/* dm面子・dt搭子・dp雀頭を足す (上限超過は捨てる) */
static uint64_t pack_shift(uint64_t a, int dm, int dt, int dp)
{
    uint64_t r = 0;
    int m, p;
    for (m = 0; m <= 4; m++)
        for (p = 0; p <= 1; p++) {
            int v = (int)((a >> ((m * 2 + p) * 4)) & 0xF);
            int nm = m + dm, np = p + dp, nt;
            if (!v || nm > 4 || np > 1) continue;
            nt = v - 1 + dt;
            if (nt > 4) nt = 4;
            r = pack_merge(r, (uint64_t)(nt + 1) << ((nm * 2 + np) * 4));
        }
    return r;
}
static uint64_t suit_dfs(int c[9], int i)
{
    uint32_t key = 0;
    uint32_t h;
    uint64_t r = 0;
    int k, saved;
    if (i >= 9) return 1; /* (m0,p0): t=0 -> 1 */
    if (c[i] == 0) return suit_dfs(c, i + 1);
    for (k = 0; k < 9; k++) key |= (uint32_t)(c[k] & 7) << (k * 3);
    key |= (uint32_t)i << 27;
    h = (key * 2654435761u >> 17) & (SUIT_MEMO_SIZE - 1);
    if (suit_memo_valid[h] && suit_memo_key[h] == key)
        return suit_memo_val[h];
    saved = c[i];
    c[i] = 0;
    r = pack_merge(r, suit_dfs(c, i + 1));       /* 孤立牌として捨てる */
    c[i] = saved;
    if (c[i] >= 3) {
        c[i] -= 3;
        r = pack_merge(r, pack_shift(suit_dfs(c, i), 1, 0, 0));
        c[i] += 3;
    }
    if (i <= 6 && c[i + 1] > 0 && c[i + 2] > 0) {
        c[i]--; c[i + 1]--; c[i + 2]--;
        r = pack_merge(r, pack_shift(suit_dfs(c, i), 1, 0, 0));
        c[i]++; c[i + 1]++; c[i + 2]++;
    }
    if (c[i] >= 2) {
        c[i] -= 2;
        r = pack_merge(r, pack_shift(suit_dfs(c, i), 0, 0, 1));
        r = pack_merge(r, pack_shift(suit_dfs(c, i), 0, 1, 0));
        c[i] += 2;
    }
    if (i <= 7 && c[i + 1] > 0) {
        c[i]--; c[i + 1]--;
        r = pack_merge(r, pack_shift(suit_dfs(c, i), 0, 1, 0));
        c[i]++; c[i + 1]++;
    }
    if (i <= 6 && c[i + 2] > 0) {
        c[i]--; c[i + 2]--;
        r = pack_merge(r, pack_shift(suit_dfs(c, i), 0, 1, 0));
        c[i]++; c[i + 2]++;
    }
    suit_memo_valid[h] = 1;
    suit_memo_key[h] = key;
    suit_memo_val[h] = r;
    return r;
}
static uint64_t pack_combine(uint64_t a, uint64_t b)
{
    uint64_t r = 0;
    int m1, p1, m2, p2;
    for (m1 = 0; m1 <= 4; m1++)
    for (p1 = 0; p1 <= 1; p1++) {
        int v1 = (int)((a >> ((m1 * 2 + p1) * 4)) & 0xF);
        if (!v1) continue;
        for (m2 = 0; m2 <= 4 - m1; m2++)
        for (p2 = 0; p2 <= 1 - p1; p2++) {
            int v2 = (int)((b >> ((m2 * 2 + p2) * 4)) & 0xF);
            int t;
            if (!v2) continue;
            t = v1 - 1 + v2 - 1;
            if (t > 4) t = 4;
            r = pack_merge(r, (uint64_t)(t + 1) <<
                           (((m1 + m2) * 2 + (p1 + p2)) * 4));
        }
    }
    return r;
}
int mj_shanten34_normal(const int counts_in[MJ_TILES34], int meld_count)
{
    uint64_t acc = 1;
    int suit, i, max_groups, best = 0, m, p;
    if (!counts_valid(counts_in) || meld_count < 0 || meld_count > 4)
        return 8;
    for (suit = 0; suit < 3; suit++) {
        int c[9];
        for (i = 0; i < 9; i++) c[i] = counts_in[suit * 9 + i];
        acc = pack_combine(acc, suit_dfs(c, 0));
    }
    {
        uint64_t hon = 1;
        for (i = 27; i < 34; i++) {
            uint64_t opt = 1; /* 使わない */
            if (counts_in[i] >= 3)
                opt = pack_merge(opt, pack_shift(1, 1, 0, 0));
            if (counts_in[i] >= 2) {
                opt = pack_merge(opt, pack_shift(1, 0, 0, 1));
                opt = pack_merge(opt, pack_shift(1, 0, 1, 0));
            }
            hon = pack_combine(hon, opt);
        }
        acc = pack_combine(acc, hon);
    }
    max_groups = 4 - meld_count;
    for (m = 0; m <= max_groups; m++)
        for (p = 0; p <= 1; p++) {
            int v = (int)((acc >> ((m * 2 + p) * 4)) & 0xF);
            int t, val;
            if (!v) continue;
            t = v - 1;
            if (m + t > max_groups) t = max_groups - m;
            val = 2 * m + t + p;
            if (val > best) best = val;
        }
    return 8 - (2 * meld_count + best);
}

int mj_shanten34_chiitoi(const int counts[MJ_TILES34])
{
    int i, pairs = 0, types = 0, shanten;
    if (!counts_valid(counts)) return 8;
    for (i = 0; i < MJ_TILES34; i++) {
        if (counts[i] > 0) types++;
        if (counts[i] >= 2) pairs++;
    }
    shanten = 6 - pairs;
    if (types < 7) shanten += 7 - types;
    return shanten;
}

int mj_shanten34_kokushi(const int counts[MJ_TILES34])
{
    static const int yaochu[13] = {
        0, 8, 9, 17, 18, 26, 27, 28, 29, 30, 31, 32, 33
    };
    int i, types = 0, pair = 0;
    if (!counts_valid(counts)) return 8;
    for (i = 0; i < 13; i++) {
        if (counts[yaochu[i]] > 0) types++;
        if (counts[yaochu[i]] >= 2) pair = 1;
    }
    return 13 - types - pair;
}

/* 結果キャッシュ。counts 34種×3bit + meld_count 3bit = 105bit を
 * 2つの64bitに詰め、値と有効フラグは上位の空きbitへ入れる。
 * 衝突したら上書きするだけなので間違った値は返さない。
 * 何切るの生成では同じ手牌を何百回も評価するため必須。 */
#define SH34_CACHE_SIZE 8192
static uint64_t sh34_cache_lo[SH34_CACHE_SIZE];
static uint64_t sh34_cache_hi[SH34_CACHE_SIZE]; /* bit63=valid,
                                                   bit62..59=値+8 */

int mj_shanten34(const int counts[MJ_TILES34], int meld_count)
{
    uint64_t lo = 0, hi = 0, h;
    int i, s;
    if (!counts_valid(counts) || meld_count < 0 || meld_count > 4)
        return 8;
    for (i = 0; i < 21; i++)
        lo |= (uint64_t)(counts[i] & 7) << (i * 3);
    for (i = 21; i < MJ_TILES34; i++)
        hi |= (uint64_t)(counts[i] & 7) << ((i - 21) * 3);
    hi |= (uint64_t)(meld_count & 7) << 39;
    h = (lo * 0x9E3779B97F4A7C15ULL) ^ (hi * 0xC2B2AE3D27D4EB4FULL);
    h = (h >> 51) & (SH34_CACHE_SIZE - 1);
    if ((sh34_cache_hi[h] >> 63) &&
        sh34_cache_lo[h] == lo &&
        (sh34_cache_hi[h] & 0x000FFFFFFFFFFFULL) == hi)
        return (int)((sh34_cache_hi[h] >> 59) & 0xF) - 8;
    s = mj_shanten34_normal(counts, meld_count);
    if (meld_count == 0) {
        int c = mj_shanten34_chiitoi(counts);
        int k = mj_shanten34_kokushi(counts);
        if (c < s) s = c;
        if (k < s) s = k;
    }
    sh34_cache_lo[h] = lo;
    sh34_cache_hi[h] = hi | (1ULL << 63) |
                       ((uint64_t)(s + 8) << 59);
    return s;
}
