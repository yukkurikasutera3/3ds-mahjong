/*
 * update_game.h - 自己更新中の下画面あそび「同じ牌さがし」(C99, 3DS非依存)
 *
 * 裏向きの牌をタップでめくって同じ牌をそろえる神経衰弱。
 * クリアするほど盤面がでっかくなる (組数が増える):
 *   4組 (4x2) -> 6組 (4x3) -> 8組 (4x4) -> 10組 (5x4) -> 12組 (6x4)
 * 最大まで行ったらその大きさのまま新しい盤になる。
 * スコアや手数は保存しない (待ち時間だけの遊び)。
 */
#ifndef UPDATE_GAME_H
#define UPDATE_GAME_H

#include <stdint.h>
#include <string.h>

#define UPD_GAME_MAX_PAIRS 12
#define UPD_GAME_MAX_TILES (UPD_GAME_MAX_PAIRS * 2)
#define UPD_GAME_KINDS 34 /* 萬筒索1-9 + 字牌7種 */

typedef struct {
    int level;        /* 0始まり。クリアごとに+1 */
    int pairs;        /* この盤の組数 */
    int cols, rows;
    int tiles[UPD_GAME_MAX_TILES];  /* 牌の種類 0..33 */
    int state[UPD_GAME_MAX_TILES];  /* 0=裏 1=めくり中 2=そろった */
    int first;        /* 1枚目にめくった位置 (-1=なし) */
    int pending_a, pending_b; /* 外れて裏に戻す待ちの2枚 (-1=なし) */
    int moves;        /* 手数 (2枚めくって1手) */
    int matched;      /* そろった組数 */
    int cleared;      /* 全組そろった */
    uint32_t rng;
} UpdGame;

static inline uint32_t upd_game_rand(UpdGame *g)
{
    uint32_t x = g->rng ? g->rng : 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g->rng = x;
    return x;
}

/* level に対応する組数と盤面の列数 */
static inline void upd_game_shape(int level, int *pairs, int *cols)
{
    static const int pair_table[] = { 4, 6, 8, 10, 12 };
    static const int col_table[] = { 4, 4, 4, 5, 6 };
    int idx = level;
    if (idx < 0) idx = 0;
    if (idx > 4) idx = 4;
    *pairs = pair_table[idx];
    *cols = col_table[idx];
}

/* 現在の level で新しい盤を作る */
static inline void upd_game_deal(UpdGame *g)
{
    int kinds[UPD_GAME_KINDS];
    int i, n;
    upd_game_shape(g->level, &g->pairs, &g->cols);
    g->rows = (g->pairs * 2) / g->cols;
    n = g->pairs * 2;
    for (i = 0; i < UPD_GAME_KINDS; i++) kinds[i] = i;
    /* 種類をシャッフルして先頭 pairs 種を使う (同じ種類は2枚だけ) */
    for (i = UPD_GAME_KINDS - 1; i > 0; i--) {
        int j = (int)(upd_game_rand(g) % (uint32_t)(i + 1));
        int t = kinds[i]; kinds[i] = kinds[j]; kinds[j] = t;
    }
    for (i = 0; i < g->pairs; i++) {
        g->tiles[i * 2] = kinds[i];
        g->tiles[i * 2 + 1] = kinds[i];
    }
    for (i = n - 1; i > 0; i--) {
        int j = (int)(upd_game_rand(g) % (uint32_t)(i + 1));
        int t = g->tiles[i]; g->tiles[i] = g->tiles[j]; g->tiles[j] = t;
    }
    memset(g->state, 0, sizeof(g->state));
    g->first = -1;
    g->pending_a = -1;
    g->pending_b = -1;
    g->moves = 0;
    g->matched = 0;
    g->cleared = 0;
}

static inline void upd_game_init(UpdGame *g, uint32_t seed)
{
    memset(g, 0, sizeof(*g));
    g->rng = seed ? seed : 0x1234567u;
    g->level = 0;
    upd_game_deal(g);
}

/* クリア後の次の盤。level が上がって盤面がでっかくなる。 */
static inline void upd_game_next(UpdGame *g)
{
    g->level++;
    upd_game_deal(g);
}

/* 外れた2枚を裏に戻す (表示側が少し待ってから呼ぶ) */
static inline void upd_game_hide_pending(UpdGame *g)
{
    if (g->pending_a >= 0) g->state[g->pending_a] = 0;
    if (g->pending_b >= 0) g->state[g->pending_b] = 0;
    g->pending_a = -1;
    g->pending_b = -1;
}

/*
 * 位置 idx の牌をめくる。
 * 戻り値: 0=何も起きない / 1=1枚目 / 2=そろった / 3=外れた (pending) /
 *         4=そろってクリア
 */
static inline int upd_game_pick(UpdGame *g, int idx)
{
    int n = g->pairs * 2;
    if (g->cleared || g->pending_a >= 0) return 0;
    if (idx < 0 || idx >= n) return 0;
    if (g->state[idx] != 0) return 0;
    g->state[idx] = 1;
    if (g->first < 0) {
        g->first = idx;
        return 1;
    }
    g->moves++;
    if (g->tiles[g->first] == g->tiles[idx]) {
        g->state[g->first] = 2;
        g->state[idx] = 2;
        g->first = -1;
        g->matched++;
        if (g->matched >= g->pairs) {
            g->cleared = 1;
            return 4;
        }
        return 2;
    }
    g->pending_a = g->first;
    g->pending_b = idx;
    g->first = -1;
    return 3;
}

#endif /* UPDATE_GAME_H */
