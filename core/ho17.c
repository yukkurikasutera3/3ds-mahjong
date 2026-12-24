/*
 * ho17.c - 17歩のコア。役・点数は simscore、シャンテンは
 * shanten34 を流用する。
 */
#include "ho17.h"
#include "shanten34.h"
#include <string.h>

static unsigned rng_next(unsigned *s)
{
    unsigned x = *s;
    if (x == 0) x = 2463534242u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

static int tile_cmp(const void *a, const void *b)
{
    const Ho17Tile *ta = (const Ho17Tile *)a;
    const Ho17Tile *tb = (const Ho17Tile *)b;
    if (ta->tile != tb->tile) return ta->tile - tb->tile;
    return tb->red - ta->red;   /* 赤5を先に */
}

/* qsort の代わり (小さい配列用・依存を増やさない) */
static void sort_tiles(Ho17Tile *t, int n)
{
    int i, j;
    for (i = 1; i < n; i++) {
        Ho17Tile v = t[i];
        for (j = i - 1; j >= 0 && tile_cmp(&t[j], &v) > 0; j--)
            t[j + 1] = t[j];
        t[j + 1] = v;
    }
}

static void hand_counts(const Ho17Tile hand[HO17_HAND], int counts[34],
                        int *aka)
{
    int i;
    memset(counts, 0, sizeof(int) * 34);
    *aka = 0;
    for (i = 0; i < HO17_HAND; i++) {
        if (hand[i].tile >= 0 && hand[i].tile < 34)
            counts[hand[i].tile]++;
        if (hand[i].red) (*aka)++;
    }
}

int ho17_shanten(const Ho17Tile hand[HO17_HAND])
{
    int counts[34], aka;
    hand_counts(hand, counts, &aka);
    return mj_shanten34(counts, 0);
}

/* ロン評価。ura=1 なら裏ドラ込み。ippatsu/houtei は状況で渡す。 */
static int eval_ron(const Ho17Tile hand[HO17_HAND], Ho17Tile win,
                    int dora_ind, int ura_ind, int use_ura,
                    int ippatsu, int houtei,
                    SimResult *out, int *points, int *mangan)
{
    SimInput in;
    SimResult r;
    int counts[34], aka, i;
    memset(&in, 0, sizeof(in));
    hand_counts(hand, counts, &aka);
    for (i = 0; i < 34; i++) in.concealed[i] = counts[i];
    in.win_tile = win.tile;
    in.aka_count = aka + (win.red ? 1 : 0);
    in.dora_ind[0] = dora_ind;
    in.dora_ind_count = 1;
    if (use_ura) {
        in.ura_ind[0] = ura_ind;
        in.ura_ind_count = 1;
    }
    in.is_dealer = 0;
    in.is_tsumo = 0;
    in.round_wind = 0;   /* 場風東 */
    in.seat_wind = 2;    /* 両者西 */
    in.riichi = 1;
    in.ippatsu = ippatsu;
    in.houtei = houtei;
    if (sim_evaluate(&in, &r) != SIM_OK) return 0;
    if (out) *out = r;
    if (points) {
        /* 子ロン総額 (供託・本場なし)。通常計算なので小さい値 */
        *points = (r.normal.ron.hi == 0 && r.normal.ron.lo <= 1000000)
                ? (int)r.normal.ron.lo : 0;
    }
    if (mangan) {
        /* 切り上げ満貫: 4翻30符・3翻60符も満貫扱い。
         * 子ロン8000点以上で判定する (役満含む)。 */
        *mangan = mj_points_cmp(r.normal.ron,
                                mj_points_from_ll(8000)) >= 0;
    }
    return 1;
}

int ho17_waits(const Ho17Tile hand[HO17_HAND], int dora_ind,
               Ho17Wait out[34])
{
    int counts[34], aka, t, n = 0;
    hand_counts(hand, counts, &aka);
    if (mj_shanten34(counts, 0) != 0) return 0;
    for (t = 0; t < 34; t++) {
        Ho17Tile win;
        SimResult r;
        int points = 0, mangan = 0;
        if (counts[t] >= 4) continue;
        counts[t]++;
        if (mj_shanten34(counts, 0) != -1) { counts[t]--; continue; }
        counts[t]--;
        win.tile = t;
        win.red = 0;
        out[n].tile = t;
        out[n].remaining = 4 - counts[t];
        if (eval_ron(hand, win, dora_ind, 0, 0, 0, 0, &r, &points,
                     &mangan)) {
            out[n].han = r.han;
            out[n].fu = r.fu;
            out[n].points = points;
            out[n].mangan = mangan;
        } else {
            /* 和了形だが役なし (リーチがあるので通常は起きない) */
            out[n].han = 0;
            out[n].fu = 0;
            out[n].points = 0;
            out[n].mangan = 0;
        }
        n++;
    }
    return n;
}

/* ---------- 構築ソルバー (おすすめ/CPU 共用) ---------- */

/* 手牌13枚の評価値 (山登り用・高速版)。大きいほど良い。
 * テンパイ時の翻数は概算し、最終候補だけ solve_score_full で
 * 正確に評価する (sim_evaluate は重いため)。 */
static long solve_score(const Ho17Tile hand[HO17_HAND],
                        const int pool_counts[34], int dora_ind)
{
    int counts[34], aka, s, t;
    long score = 0;
    hand_counts(hand, counts, &aka);
    s = mj_shanten34(counts, 0);
    if (s > 0) {
        /* 断片評価 (対子・搭子・刻子) で勾配を作る。
         * 受け入れ全列挙は重いので1シャンテン時だけ行う。 */
        long frag = 0;
        for (t = 0; t < 34; t++) {
            if (counts[t] >= 3) frag += 300;
            else if (counts[t] == 2) frag += 200;
            if (t < 27) {
                if (t % 9 <= 7 && counts[t] && counts[t + 1])
                    frag += 120;
                if (t % 9 <= 6 && counts[t] && counts[t + 2])
                    frag += 60;
            }
        }
        score = -(long)s * 100000L + frag;
        if (s == 1) {
            int ukeire = 0;
            for (t = 0; t < 34; t++) {
                if (counts[t] >= 4) continue;
                counts[t]++;
                if (mj_shanten34(counts, 0) < s)
                    ukeire += 4 - pool_counts[t];
                counts[t]--;
            }
            score += ukeire * 100L;
        }
        score += counts[sim_dora_from_indicator(dora_ind)] * 50L;
        score += aka * 50L;
        return score;
    }
    {
        int dora = sim_dora_from_indicator(dora_ind);
        int suits = 0, honors = 0, tanyao = 1, pairs = 0;
        int est_base = 1;   /* リーチ */
        for (t = 0; t < 27; t++)
            if (counts[t]) suits |= 1 << (t / 9);
        for (t = 27; t < 34; t++)
            if (counts[t]) honors++;
        for (t = 0; t < 34; t++) {
            if (counts[t] >= 2) pairs++;
            if (counts[t] && (t >= 27 || t % 9 == 0 || t % 9 == 8))
                tanyao = 0;
        }
        if (tanyao) est_base += 1;
        if (pairs >= 6) est_base += 2;              /* 七対子 */
        if (suits && !(suits & (suits - 1)))
            est_base += honors ? 3 : 6;             /* 混一色/清一色 */
        est_base += counts[dora] + aka;
        if (counts[29] >= 3) est_base += 1;         /* 自風西 */
        for (t = 31; t < 34; t++)
            if (counts[t] >= 3) est_base += 1;      /* 三元牌 */
        for (t = 0; t < 34; t++) {
            int rem, est;
            if (counts[t] >= 4) continue;
            counts[t]++;
            if (mj_shanten34(counts, 0) != -1) { counts[t]--; continue; }
            counts[t]--;
            rem = 4 - pool_counts[t];
            if (rem < 0) rem = 0;
            est = est_base + (t == dora ? 1 : 0);
            if (est >= 4)
                score += 100000L + rem * 3000L + est * 200L;
            else
                score += rem * 100L;
        }
        score += aka * 100L;
    }
    return score;
}

/* 最終候補の正確な評価 (満貫待ちの残り枚数を主軸に) */
static long solve_score_full(const Ho17Tile hand[HO17_HAND],
                             const int pool_counts[34], int dora_ind)
{
    Ho17Wait waits[34];
    int n, i, mangan_tiles = 0;
    long score = 0;
    if (ho17_shanten(hand) != 0)
        return solve_score(hand, pool_counts, dora_ind) - 1000000L;
    n = ho17_waits(hand, dora_ind, waits);
    for (i = 0; i < n; i++) {
        int rem = 4 - pool_counts[waits[i].tile];
        if (rem < 0) rem = 0;
        if (waits[i].mangan) {
            mangan_tiles += rem;
            score += 100000L + rem * 3000L + (long)waits[i].han * 200L;
        } else {
            score += rem * 100L;
        }
    }
    if (mangan_tiles == 0) score -= 50000L;
    return score;
}

/* pool34 から13枚選ぶ。山登り法 (最初に改善した入れ替えを採用)
 * を複数回試し、正確な評価で最良を選ぶ。 */
static void solve_build(const Ho17Tile pool[HO17_POOL], int dora_ind,
                        unsigned *rng, int selected[HO17_POOL])
{
    int pool_counts[34];
    int best_sel[HO17_POOL];
    long best_score = -2000000000L;
    int cand_sel[16][HO17_POOL];
    long cand_score[16];
    int cand_n = 0;
    int restart, i;
    memset(pool_counts, 0, sizeof(pool_counts));
    memset(best_sel, 0, sizeof(best_sel));
    for (i = 0; i < HO17_POOL; i++) pool_counts[pool[i].tile]++;

    for (restart = 0; restart < 16; restart++) {
        int sel[HO17_POOL];
        int idx[HO17_POOL];
        int iter;
        for (i = 0; i < HO17_POOL; i++) { idx[i] = i; sel[i] = 0; }
        if (restart > 0) {
            for (i = HO17_POOL - 1; i > 0; i--) {
                int j = (int)(rng_next(rng) % (unsigned)(i + 1));
                int tmp = idx[i]; idx[i] = idx[j]; idx[j] = tmp;
            }
        }
        for (i = 0; i < HO17_HAND; i++) sel[idx[i]] = 1;

        for (iter = 0; iter < 60; iter++) {
            Ho17Tile hand[HO17_HAND];
            long cur;
            int improved = 0, a, b, hn = 0;
            for (i = 0; i < HO17_POOL; i++)
                if (sel[i]) hand[hn++] = pool[i];
            cur = solve_score(hand, pool_counts, dora_ind);
            for (a = 0; a < HO17_POOL && !improved; a++) {
                if (!sel[a]) continue;
                for (b = 0; b < HO17_POOL; b++) {
                    Ho17Tile h2[HO17_HAND];
                    long sc;
                    if (sel[b]) continue;
                    if (pool[a].tile == pool[b].tile &&
                        pool[a].red == pool[b].red) continue;
                    sel[a] = 0; sel[b] = 1;
                    hn = 0;
                    for (i = 0; i < HO17_POOL; i++)
                        if (sel[i]) h2[hn++] = pool[i];
                    sc = solve_score(h2, pool_counts, dora_ind);
                    if (sc > cur) { improved = 1; break; }
                    sel[a] = 1; sel[b] = 0;
                }
            }
            if (!improved) break;
        }
        {
            Ho17Tile hand[HO17_HAND];
            int hn = 0;
            for (i = 0; i < HO17_POOL; i++)
                if (sel[i]) hand[hn++] = pool[i];
            memcpy(cand_sel[cand_n], sel, sizeof(sel));
            cand_score[cand_n] =
                solve_score(hand, pool_counts, dora_ind);
            cand_n++;
        }
    }
    /* 概算上位6件だけ正確に評価する (sim_evaluate は重い) */
    {
        int k, j;
        for (k = 0; k < cand_n && k < 6; k++) {
            int bi = -1;
            Ho17Tile hand[HO17_HAND];
            long sc;
            int hn = 0;
            for (j = 0; j < cand_n; j++)
                if (cand_score[j] > -1000000000L &&
                    (bi < 0 || cand_score[j] > cand_score[bi]))
                    bi = j;
            if (bi < 0) break;
            cand_score[bi] = -2000000000L;
            for (i = 0; i < HO17_POOL; i++)
                if (cand_sel[bi][i]) hand[hn++] = pool[i];
            sc = solve_score_full(hand, pool_counts, dora_ind);
            if (sc > best_score) {
                best_score = sc;
                memcpy(best_sel, cand_sel[bi], sizeof(best_sel));
            }
        }
    }
    memcpy(selected, best_sel, sizeof(best_sel));
}

/* ---------- 進行 ---------- */

void ho17_init(Ho17 *g, unsigned seed, int first)
{
    Ho17Tile deck[136];
    int i, n = 0;
    memset(g, 0, sizeof(*g));
    g->rng = seed ? seed : 1;
    g->first = first ? 1 : 0;
    g->turn = g->first;
    g->winner = -1;
    g->phase = HO17_BUILD;
    for (i = 0; i < 34; i++) {
        int k;
        for (k = 0; k < 4; k++) {
            deck[n].tile = i;
            deck[n].red = (k == 0 && (i == 4 || i == 13 || i == 22));
            n++;
        }
    }
    for (i = n - 1; i > 0; i--) {
        int j = (int)(rng_next(&g->rng) % (unsigned)(i + 1));
        Ho17Tile tmp = deck[i]; deck[i] = deck[j]; deck[j] = tmp;
    }
    memcpy(g->pool[0], deck, sizeof(Ho17Tile) * HO17_POOL);
    memcpy(g->pool[1], deck + HO17_POOL, sizeof(Ho17Tile) * HO17_POOL);
    g->dora_ind = deck[68].tile;
    g->ura_ind = deck[69].tile;
    sort_tiles(g->pool[0], HO17_POOL);
    sort_tiles(g->pool[1], HO17_POOL);
    ho17_recommend(g);
}

int ho17_selected_count(const Ho17 *g, int player)
{
    int i, n = 0;
    for (i = 0; i < HO17_POOL; i++)
        if (g->selected[player][i]) n++;
    return n;
}

int ho17_toggle(Ho17 *g, int idx)
{
    if (idx < 0 || idx >= HO17_POOL) return ho17_selected_count(g, 0);
    if (g->selected[0][idx]) g->selected[0][idx] = 0;
    else if (ho17_selected_count(g, 0) < HO17_HAND)
        g->selected[0][idx] = 1;
    return ho17_selected_count(g, 0);
}

void ho17_recommend(Ho17 *g)
{
    solve_build(g->pool[0], g->dora_ind, &g->rng, g->selected[0]);
}

int ho17_start(Ho17 *g)
{
    int p, i, hn, cn;
    if (ho17_selected_count(g, 0) != HO17_HAND) return 0;
    solve_build(g->pool[1], g->dora_ind, &g->rng, g->selected[1]);
    for (p = 0; p < 2; p++) {
        hn = cn = 0;
        for (i = 0; i < HO17_POOL; i++) {
            if (g->selected[p][i]) g->hand[p][hn++] = g->pool[p][i];
            else g->cand[p][cn++] = g->pool[p][i];
        }
        sort_tiles(g->hand[p], HO17_HAND);
        sort_tiles(g->cand[p], HO17_CAND);
        memset(g->cand_used[p], 0, sizeof(g->cand_used[p]));
        g->river_n[p] = 0;
        g->furiten[p] = 0;
    }
    g->turn = g->first;
    g->winner = -1;
    g->phase = HO17_DISCARD;
    return 1;
}

int ho17_can_ron(const Ho17 *g, int player, Ho17Tile tile,
                 SimResult *out, int *points)
{
    int opp = 1 - player;
    int ippatsu, houtei, mangan = 0;
    if (g->furiten[player]) return 0;
    /* 一発: 相手の1巡目の捨て牌。河底: 相手の17巡目の捨て牌 */
    ippatsu = (g->river_n[opp] == 1);
    houtei = (g->river_n[opp] == HO17_STEPS);
    /* 満貫判定は裏ドラなし */
    if (!eval_ron(g->hand[player], tile, g->dora_ind, g->ura_ind, 0,
                  ippatsu, houtei, NULL, NULL, &mangan))
        return 0;
    if (!mangan) return 0;
    /* 点数は裏ドラ込み */
    return eval_ron(g->hand[player], tile, g->dora_ind, g->ura_ind, 1,
                    ippatsu, houtei, out, points, NULL);
}

static void finish_ron(Ho17 *g, int player, Ho17Tile tile)
{
    SimResult r;
    int points = 0;
    if (!ho17_can_ron(g, player, tile, &r, &points)) return;
    g->win_result = r;
    g->win_points = points;
    g->win_tile = tile;
    g->winner = player;
    g->phase = HO17_DONE;
}

/* 自分の待ち牌を切ったらフリテン */
static void check_self_furiten(Ho17 *g, int player, int tile)
{
    Ho17Wait waits[34];
    int n, i;
    if (g->furiten[player]) return;
    n = ho17_waits(g->hand[player], g->dora_ind, waits);
    for (i = 0; i < n; i++)
        if (waits[i].tile == tile) { g->furiten[player] = 1; return; }
}

static int advance(Ho17 *g)
{
    if (g->river_n[0] >= HO17_STEPS && g->river_n[1] >= HO17_STEPS) {
        g->winner = 2;
        g->phase = HO17_DONE;
        return 2;
    }
    g->turn = 1 - g->turn;
    g->phase = HO17_DISCARD;
    return 0;
}

int ho17_discard(Ho17 *g, int cand_idx)
{
    int p = g->turn, opp = 1 - p;
    Ho17Tile tile;
    if (g->phase != HO17_DISCARD) return 0;
    if (cand_idx < 0 || cand_idx >= HO17_CAND) return 0;
    if (g->cand_used[p][cand_idx]) return 0;
    tile = g->cand[p][cand_idx];
    g->cand_used[p][cand_idx] = 1;
    g->river[p][g->river_n[p]++] = tile;
    g->last_discard = tile;
    g->last_discard_by = p;
    check_self_furiten(g, p, tile.tile);
    if (ho17_can_ron(g, opp, tile, NULL, NULL)) {
        if (opp == 1) {
            finish_ron(g, opp, tile);
            return 2;
        }
        g->phase = HO17_RON_PROMPT;
        return 1;
    }
    return advance(g);
}

void ho17_player_ron(Ho17 *g)
{
    if (g->phase != HO17_RON_PROMPT) return;
    finish_ron(g, 0, g->last_discard);
}

void ho17_player_pass(Ho17 *g)
{
    if (g->phase != HO17_RON_PROMPT) return;
    g->furiten[0] = 1;
    advance(g);
}

/* ---------- CPU の捨て牌 ---------- */

/* tile の危険度 (小さいほど安全)。相手の河・自分の見えている牌から推定 */
static int danger(const Ho17 *g, int tile)
{
    int i, visible = 0, d = 100;
    /* 現物: 相手の河にある牌は安全 */
    for (i = 0; i < g->river_n[0]; i++)
        if (g->river[0][i].tile == tile) return 0;
    /* 見えている枚数 (両者の河+ドラ表示+自分の手牌/候補) */
    for (i = 0; i < g->river_n[0]; i++)
        if (g->river[0][i].tile == tile) visible++;
    for (i = 0; i < g->river_n[1]; i++)
        if (g->river[1][i].tile == tile) visible++;
    for (i = 0; i < HO17_HAND; i++)
        if (g->hand[1][i].tile == tile) visible++;
    for (i = 0; i < HO17_CAND; i++)
        if (g->cand[1][i].tile == tile) visible++;
    if (g->dora_ind == tile) visible++;
    if (visible >= 4) return 0;
    d -= visible * 25;
    if (tile >= 27) {
        d -= 30;                    /* 字牌は比較的安全 */
        if (tile == 29) d += 15;    /* 西は両者の自風 */
        if (tile >= 31) d += 15;    /* 三元牌 */
    } else {
        int rank = tile % 9 + 1;
        if (rank == 1 || rank == 9) d -= 25;
        else if (rank == 2 || rank == 8) d -= 10;
        else if (rank >= 3 && rank <= 7) d += 10;
        /* 筋: 相手の河に筋の牌があれば両面待ちを否定できる */
        {
            int suit = tile / 9, r = tile % 9;
            int suji[2], k;
            suji[0] = (r >= 3) ? suit * 9 + r - 3 : -1;
            suji[1] = (r <= 5) ? suit * 9 + r + 3 : -1;
            for (k = 0; k < 2; k++) {
                if (suji[k] < 0) continue;
                for (i = 0; i < g->river_n[0]; i++)
                    if (g->river[0][i].tile == suji[k]) d -= 15;
            }
        }
        /* ドラは切りたくない (相手の打点が上がる) */
        if (tile == sim_dora_from_indicator(g->dora_ind)) d += 40;
    }
    if (d < 1) d = 1;
    return d;
}

int ho17_cpu_choose(const Ho17 *g)
{
    int i, best = -1, best_d = 1 << 30;
    Ho17Wait waits[34];
    int wait_n = 0;
    /* 自分の待ち牌は切らない (フリテン回避)。他に無ければ仕方ない */
    if (!g->furiten[1])
        wait_n = ho17_waits(g->hand[1], g->dora_ind, waits);
    for (i = 0; i < HO17_CAND; i++) {
        int d, j, is_wait = 0;
        if (g->cand_used[1][i]) continue;
        for (j = 0; j < wait_n; j++)
            if (waits[j].tile == g->cand[1][i].tile) is_wait = 1;
        d = danger(g, g->cand[1][i].tile);
        if (g->cand[1][i].red) d += 35;
        if (is_wait) d += 10000;
        if (d < best_d) { best_d = d; best = i; }
    }
    return best;
}
