/*
 * shanten34.c - 通常麻雀34種のシャンテン計算 (shanten34.h 参照)
 *
 * 通常形は core/mahjong.c の1色版と同じDFS (最初の牌について
 * 刻子・順子・雀頭・搭子・孤立牌を試す) を34種へ広げたもの。
 * 順子・搭子の隣接は同じ色の中だけで、字牌には無い。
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

static int tile_total(const int counts[MJ_TILES34])
{
    int i, s = 0;
    for (i = 0; i < MJ_TILES34; i++) s += counts[i];
    return s;
}

/* 数牌で rank (0-based) が start..start+2 の順子を作れる位置か */
static int seq_start_ok(int tile)
{
    return tile < 27 && (tile % 9) <= 6;
}
static int pair_taatsu_ok(int tile)  /* 両面・辺張搭子 (tile, tile+1) */
{
    return tile < 27 && (tile % 9) <= 7;
}
static int kanchan_ok(int tile)      /* 嵌張搭子 (tile, tile+2) */
{
    return tile < 27 && (tile % 9) <= 6;
}

static int st_max_groups;
static int st_best;

static void shanten_dfs(int counts[MJ_TILES34], int mentsu, int taatsu,
                        int pair, int tiles_left)
{
    int i;
    {
        int bound = (tiles_left / 3) * 2 + ((tiles_left % 3) == 2 ? 1 : 0);
        if (2 * mentsu + taatsu + pair + bound <= st_best) return;
    }
    for (i = 0; i < MJ_TILES34; i++)
        if (counts[i] > 0) break;
    if (i == MJ_TILES34) {
        int t = taatsu, v;
        if (mentsu + t > st_max_groups) t = st_max_groups - mentsu;
        if (t < 0) t = 0;
        v = 2 * mentsu + t + pair;
        if (v > st_best) st_best = v;
        return;
    }
    if (mentsu < st_max_groups && counts[i] >= 3) {
        counts[i] -= 3;
        shanten_dfs(counts, mentsu + 1, taatsu, pair, tiles_left - 3);
        counts[i] += 3;
    }
    if (mentsu < st_max_groups && seq_start_ok(i) &&
        counts[i + 1] > 0 && counts[i + 2] > 0) {
        counts[i]--; counts[i + 1]--; counts[i + 2]--;
        shanten_dfs(counts, mentsu + 1, taatsu, pair, tiles_left - 3);
        counts[i]++; counts[i + 1]++; counts[i + 2]++;
    }
    if (!pair && counts[i] >= 2) {
        counts[i] -= 2;
        shanten_dfs(counts, mentsu, taatsu, 1, tiles_left - 2);
        counts[i] += 2;
    }
    if (mentsu + taatsu < st_max_groups) {
        if (counts[i] >= 2) {
            counts[i] -= 2;
            shanten_dfs(counts, mentsu, taatsu + 1, pair, tiles_left - 2);
            counts[i] += 2;
        }
        if (pair_taatsu_ok(i) && counts[i + 1] > 0) {
            counts[i]--; counts[i + 1]--;
            shanten_dfs(counts, mentsu, taatsu + 1, pair, tiles_left - 2);
            counts[i]++; counts[i + 1]++;
        }
        if (kanchan_ok(i) && counts[i + 2] > 0) {
            counts[i]--; counts[i + 2]--;
            shanten_dfs(counts, mentsu, taatsu + 1, pair, tiles_left - 2);
            counts[i]++; counts[i + 2]++;
        }
    }
    counts[i]--;
    shanten_dfs(counts, mentsu, taatsu, pair, tiles_left - 1);
    counts[i]++;
}

int mj_shanten34_normal(const int counts_in[MJ_TILES34], int meld_count)
{
    int counts[MJ_TILES34];
    if (!counts_valid(counts_in) || meld_count < 0 || meld_count > 4)
        return 8;
    memcpy(counts, counts_in, sizeof(counts));
    st_max_groups = 4 - meld_count;
    st_best = 0;
    shanten_dfs(counts, 0, 0, 0, tile_total(counts));
    return 8 - (2 * meld_count + st_best);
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
