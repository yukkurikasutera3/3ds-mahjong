/*
 * solo.c - 1人モード新練習 (点数申告 / 危険牌あて / 役あて)
 */
#include <string.h>
#include "solo.h"

void mj_solo_rng_seed(MjSoloRng *rng, uint32_t seed)
{
    if (!rng) return;
    rng->state = seed ? seed : 0x9E3779B9u;
}

uint32_t mj_solo_rng_next(MjSoloRng *rng)
{
    uint32_t x;
    if (!rng) return 0;
    x = rng->state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng->state = x ? x : 0x9E3779B9u;
    return rng->state;
}

static int rnd(MjSoloRng *rng, int n)
{
    if (n <= 0) return 0;
    return (int)(mj_solo_rng_next(rng) % (uint32_t)n);
}

static void shuffle_ints(MjSoloRng *rng, int *a, int n)
{
    int i;
    for (i = n - 1; i > 0; i--) {
        int j = rnd(rng, i + 1);
        int t = a[i]; a[i] = a[j]; a[j] = t;
    }
}

static int points_to_int(MjPoints p)
{
    /* 通常計算の点数は int に収まる */
    if (p.hi > 0) return 100000000;
    if (p.hi < 0) return 0;
    return p.lo > 100000000ULL ? 100000000 : (int)p.lo;
}

static int hint_points(int points, int difficulty, int hint_used)
{
    if (hint_used && difficulty != MJ_SOLO_EASY) return points / 2;
    return points;
}

/* ---------- 和了形の生成 (点数申告・役あて共通) ---------- */

static int generate_win(MjSoloRng *rng, int difficulty, int for_yaku,
                        MjSoloWinQuestion *out)
{
    int attempt;
    for (attempt = 0; attempt < 4000; attempt++) {
        MjSoloWinQuestion q;
        SimInput in;
        int total[SIM_TILE_TYPES];
        int i, meld_total = 4;
        int ok = 1;
        memset(&q, 0, sizeof(q));
        memset(total, 0, sizeof(total));
        q.difficulty = difficulty;
        if (difficulty == MJ_SOLO_EASY) q.meld_count = 0;
        else if (difficulty == MJ_SOLO_NORMAL) q.meld_count = rnd(rng, 3);
        else q.meld_count = rnd(rng, 4);
        for (i = 0; i < meld_total; i++) {
            int is_seq = rnd(rng, 100) < 62;
            if (is_seq) {
                int base = rnd(rng, 3) * 9 + rnd(rng, 7);
                if (i < q.meld_count) {
                    q.melds[i].kind = SIM_MELD_CHI;
                    q.melds[i].tile = base;
                } else {
                    q.counts[base]++; q.counts[base + 1]++;
                    q.counts[base + 2]++;
                }
                total[base]++; total[base + 1]++; total[base + 2]++;
            } else {
                int t = rnd(rng, SIM_TILE_TYPES);
                if (i < q.meld_count) {
                    q.melds[i].kind = SIM_MELD_PON;
                    q.melds[i].tile = t;
                } else {
                    q.counts[t] += 3;
                }
                total[t] += 3;
            }
        }
        {
            int pair = rnd(rng, SIM_TILE_TYPES);
            q.counts[pair] += 2;
            total[pair] += 2;
        }
        for (i = 0; i < SIM_TILE_TYPES; i++)
            if (total[i] > 4) ok = 0;
        if (!ok) continue;
        /* 和了牌は門前部分から1枚抜く */
        {
            int cand[SIM_TILE_TYPES], nc = 0;
            for (i = 0; i < SIM_TILE_TYPES; i++)
                if (q.counts[i] > 0) cand[nc++] = i;
            if (nc == 0) continue;
            q.win_tile = cand[rnd(rng, nc)];
            q.counts[q.win_tile]--;
        }
        q.is_dealer = rnd(rng, 2);
        q.is_tsumo = rnd(rng, 2);
        q.round_wind = rnd(rng, 2);
        q.seat_wind = q.is_dealer ? 0 : 1 + rnd(rng, 3);
        q.riichi = (q.meld_count == 0 && rnd(rng, 100) < 60) ? 1 : 0;
        q.ippatsu = (q.riichi && rnd(rng, 100) < 25) ? 1 : 0;
        q.dora_ind_count = (difficulty == MJ_SOLO_HARD &&
                            rnd(rng, 100) < 30) ? 2 : 1;
        for (i = 0; i < q.dora_ind_count; i++)
            q.dora_ind[i] = rnd(rng, SIM_TILE_TYPES);
        if (q.riichi) {
            q.ura_ind_count = 1;
            q.ura_ind[0] = rnd(rng, SIM_TILE_TYPES);
        }
        /* 赤5: 手の中に5があれば時々1枚を赤にする */
        q.aka_count = 0;
        if (rnd(rng, 100) < 40) {
            static const int fives[3] = { 4, 13, 22 };
            for (i = 0; i < 3; i++)
                if (total[fives[i]] > 0) { q.aka_count = 1; break; }
        }
        memset(&in, 0, sizeof(in));
        memcpy(in.concealed, q.counts, sizeof(in.concealed));
        memcpy(in.melds, q.melds, sizeof(in.melds));
        in.meld_count = q.meld_count;
        in.win_tile = q.win_tile;
        in.aka_count = q.aka_count;
        memcpy(in.dora_ind, q.dora_ind, sizeof(in.dora_ind));
        in.dora_ind_count = q.dora_ind_count;
        memcpy(in.ura_ind, q.ura_ind, sizeof(in.ura_ind));
        in.ura_ind_count = q.ura_ind_count;
        in.is_dealer = q.is_dealer;
        in.is_tsumo = q.is_tsumo;
        in.round_wind = q.round_wind;
        in.seat_wind = q.seat_wind;
        in.riichi = q.riichi;
        in.ippatsu = q.ippatsu;
        in.keppai_visible = -1;
        in.local_yaku_mask = (for_yaku && difficulty == MJ_SOLO_HARD)
                           ? MJ_LOCAL_ALL : 0;
        if (sim_evaluate(&in, &q.result) != SIM_OK) continue;
        if (q.result.yakuman_count > 0) continue;
        if (q.result.han < 1) continue;
        if (for_yaku) {
            int yc = q.result.yaku_count;
            if (difficulty == MJ_SOLO_EASY &&
                (yc < 1 || yc > 3 || q.result.han > 4)) continue;
            if (difficulty == MJ_SOLO_NORMAL && (yc < 2 || yc > 5))
                continue;
            if (difficulty == MJ_SOLO_HARD && (yc < 3 || yc > 6))
                continue;
        } else {
            if (difficulty == MJ_SOLO_EASY && q.result.han > 3) continue;
            if (difficulty == MJ_SOLO_NORMAL &&
                (q.result.han < 2 || q.result.han > 8)) continue;
            if (difficulty == MJ_SOLO_HARD &&
                q.result.fu == 30 && q.result.han < 5) continue;
            if (difficulty == MJ_SOLO_HARD && q.result.han > 10) continue;
        }
        *out = q;
        return 1;
    }
    return 0;
}

/* ---------- 点数申告 ---------- */

int mj_solo_score_generate(MjSoloRng *rng, int difficulty,
                           MjSoloScoreQuestion *out)
{
    int vals[MJ_SOLO_CHOICES];
    int correct, i, n = 0;
    if (!rng || !out) return 0;
    if (difficulty < 0) difficulty = 0;
    if (difficulty > 2) difficulty = 2;
    memset(out, 0, sizeof(*out));
    if (!generate_win(rng, difficulty, 0, &out->win)) return 0;
    if (difficulty == MJ_SOLO_EASY) {
        correct = out->win.result.han;
        vals[n++] = correct;
        {
            static const int offs[6] = { -2, -1, 1, 2, 3, 4 };
            int order[6] = { 0, 1, 2, 3, 4, 5 };
            shuffle_ints(rng, order, 6);
            for (i = 0; i < 6 && n < MJ_SOLO_CHOICES; i++) {
                int v = correct + offs[order[i]];
                int j, dup = 0;
                if (v < 1) continue;
                for (j = 0; j < n; j++) if (vals[j] == v) dup = 1;
                if (!dup) vals[n++] = v;
            }
        }
    } else if (difficulty == MJ_SOLO_NORMAL) {
        static const int table[] = {
            1000, 1300, 1600, 2000, 2300, 2600, 2900, 3200, 3600,
            3900, 4500, 5200, 5800, 6400, 7100, 7700, 8000, 8700,
            9600, 10600, 11600, 12000, 16000, 18000, 24000, 32000,
            36000, 48000
        };
        int nt = (int)(sizeof(table) / sizeof(table[0]));
        int idx = -1;
        correct = points_to_int(out->win.result.normal.total);
        for (i = 0; i < nt; i++) if (table[i] == correct) idx = i;
        vals[n++] = correct;
        if (idx >= 0) {
            static const int offs[6] = { -2, -1, 1, 2, 3, -3 };
            int order[6] = { 0, 1, 2, 3, 4, 5 };
            shuffle_ints(rng, order, 6);
            for (i = 0; i < 6 && n < MJ_SOLO_CHOICES; i++) {
                int k = idx + offs[order[i]];
                if (k >= 0 && k < nt) vals[n++] = table[k];
            }
        }
        while (n < MJ_SOLO_CHOICES) {
            int v = table[rnd(rng, nt)], j, dup = 0;
            for (j = 0; j < n; j++) if (vals[j] == v) dup = 1;
            if (!dup) vals[n++] = v;
        }
    } else {
        int fu = out->win.result.fu;
        int han = out->win.result.han;
        static const int fus[7] = { 20, 25, 30, 40, 50, 60, 70 };
        correct = fu * 100 + han;
        vals[n++] = correct;
        {
            int tries;
            for (tries = 0; tries < 100 && n < MJ_SOLO_CHOICES; tries++) {
                int f = fus[rnd(rng, 7)];
                int h = han + rnd(rng, 5) - 2;
                int v, j, dup = 0;
                if (h < 1) h = 1;
                v = f * 100 + h;
                for (j = 0; j < n; j++) if (vals[j] == v) dup = 1;
                if (!dup) vals[n++] = v;
            }
        }
    }
    while (n < MJ_SOLO_CHOICES) { vals[n] = correct + n + 1; n++; }
    shuffle_ints(rng, vals, MJ_SOLO_CHOICES);
    for (i = 0; i < MJ_SOLO_CHOICES; i++) {
        out->choices[i] = vals[i];
        if (vals[i] == correct) out->correct_choice = i;
    }
    return 1;
}

void mj_solo_score_judge(const MjSoloScoreQuestion *q, int choice,
                         int hint_used,
                         MjSoloGrade *grade_out, int *points_out)
{
    MjSoloGrade grade = MJ_SOLO_WRONG;
    int points = 0;
    if (q && choice == q->correct_choice) {
        grade = MJ_SOLO_CORRECT;
        points = 100;
    } else if (q && choice >= 0 && choice < MJ_SOLO_CHOICES) {
        /* 惜しい: 正解と1段違い (翻1差 / 点数の隣 / 符か翻の片方一致) */
        int a = q->choices[choice];
        int b = q->choices[q->correct_choice];
        int d = q->win.difficulty;
        if (d == MJ_SOLO_EASY && (a - b == 1 || b - a == 1))
            grade = MJ_SOLO_CLOSE;
        else if (d == MJ_SOLO_HARD &&
                 (a / 100 == b / 100 || a % 100 == b % 100))
            grade = MJ_SOLO_CLOSE;
        else if (d == MJ_SOLO_NORMAL) {
            int hi = a > b ? a : b, lo = a > b ? b : a;
            if (lo > 0 && hi * 2 <= lo * 3) grade = MJ_SOLO_CLOSE;
        }
        if (grade == MJ_SOLO_CLOSE) points = 50;
    }
    if (grade_out) *grade_out = grade;
    if (points_out)
        *points_out = hint_points(points, q ? q->win.difficulty : 0,
                                  hint_used);
}

/* ---------- 役あて ---------- */

static const char *const g_yaku_pool[] = {
    "リーチ", "一発", "門前清自摸和", "平和", "断么九", "一盃口",
    "役牌", "槍槓", "嶺上開花", "海底摸月", "河底撈魚", "ダブルリーチ",
    "三色同順", "一気通貫", "混全帯么九", "七対子", "対々和", "三暗刻",
    "混老頭", "三色同刻", "三槓子", "小三元", "混一色", "純全帯么九",
    "二盃口", "清一色", "オープンリーチ", "三連刻", "一色三順",
    "五門斉", "十二落抬", "燕返し", "槓振り", "欠牌和", "推不倒",
    "跳牌刻", "筋牌刻", "頂三刻"
};
#define YAKU_POOL_N ((int)(sizeof(g_yaku_pool) / sizeof(g_yaku_pool[0])))

int mj_solo_yaku_generate(MjSoloRng *rng, int difficulty,
                          MjSoloYakuQuestion *out)
{
    int i, n = 0;
    const char *names[MJ_SOLO_YAKU_CHIPS];
    int is_correct[MJ_SOLO_YAKU_CHIPS];
    if (!rng || !out) return 0;
    if (difficulty < 0) difficulty = 0;
    if (difficulty > 2) difficulty = 2;
    memset(out, 0, sizeof(*out));
    if (!generate_win(rng, difficulty, 1, &out->win)) return 0;
    for (i = 0; i < out->win.result.yaku_count &&
                n < MJ_SOLO_YAKU_CHIPS; i++) {
        names[n] = out->win.result.yaku[i].name;
        is_correct[n] = 1;
        n++;
    }
    out->correct_count = n;
    {
        int order[YAKU_POOL_N];
        for (i = 0; i < YAKU_POOL_N; i++) order[i] = i;
        shuffle_ints(rng, order, YAKU_POOL_N);
        for (i = 0; i < YAKU_POOL_N && n < MJ_SOLO_YAKU_CHIPS; i++) {
            const char *name = g_yaku_pool[order[i]];
            int j, dup = 0;
            for (j = 0; j < n; j++)
                if (strcmp(names[j], name) == 0) dup = 1;
            if (dup) continue;
            names[n] = name;
            is_correct[n] = 0;
            n++;
        }
    }
    if (n < MJ_SOLO_YAKU_CHIPS) return 0;
    {
        int order[MJ_SOLO_YAKU_CHIPS];
        for (i = 0; i < MJ_SOLO_YAKU_CHIPS; i++) order[i] = i;
        shuffle_ints(rng, order, MJ_SOLO_YAKU_CHIPS);
        out->correct_mask = 0;
        for (i = 0; i < MJ_SOLO_YAKU_CHIPS; i++) {
            out->chips[i] = names[order[i]];
            if (is_correct[order[i]])
                out->correct_mask |= 1u << i;
        }
    }
    return 1;
}

void mj_solo_yaku_judge(const MjSoloYakuQuestion *q, uint32_t answer_mask,
                        int hint_used,
                        MjSoloGrade *grade_out, int *points_out)
{
    MjSoloGrade grade = MJ_SOLO_WRONG;
    int points = 0;
    if (q) {
        uint32_t diff = (answer_mask ^ q->correct_mask) &
                        ((1u << MJ_SOLO_YAKU_CHIPS) - 1u);
        int bits = 0;
        while (diff) { bits += (int)(diff & 1u); diff >>= 1; }
        if (bits == 0) { grade = MJ_SOLO_CORRECT; points = 100; }
        else if (bits == 1) { grade = MJ_SOLO_CLOSE; points = 50; }
    }
    if (grade_out) *grade_out = grade;
    if (points_out)
        *points_out = hint_points(points, q ? q->win.difficulty : 0,
                                  hint_used);
}

/* ---------- 危険牌あて ---------- */

int mj_solo_danger_score(int tile, const int *river, int river_count,
                         const int visible[SIM_TILE_TYPES],
                         int *reason_out)
{
    int i, score, reason = MJ_SOLO_SAFE_NONE;
    if (tile < 0 || tile >= SIM_TILE_TYPES) {
        if (reason_out) *reason_out = MJ_SOLO_SAFE_NONE;
        return 999;
    }
    for (i = 0; i < river_count; i++) {
        if (river[i] == tile) {
            if (reason_out) *reason_out = MJ_SOLO_SAFE_GENBUTSU;
            return 0;
        }
    }
    if (tile >= 27) {
        int seen = visible ? visible[tile] : 0;
        if (seen < 0) seen = 0;
        if (seen > 4) seen = 4;
        score = 10 + (4 - seen) * 8;
        reason = MJ_SOLO_SAFE_HONOR;
    } else {
        int suit = tile / 9, rank = tile % 9 + 1;
        int suji = 0, kabe = 0;
        /* 筋: 両側の筋牌が河にある (端は片側) */
        if (rank <= 3) {
            int partner = suit * 9 + (rank + 2);
            for (i = 0; i < river_count; i++)
                if (river[i] == partner) suji = 1;
        } else if (rank >= 7) {
            int partner = suit * 9 + (rank - 4);
            for (i = 0; i < river_count; i++)
                if (river[i] == partner) suji = 1;
        } else {
            int lo = suit * 9 + (rank - 4);
            int hi = suit * 9 + (rank + 2);
            int has_lo = 0, has_hi = 0;
            for (i = 0; i < river_count; i++) {
                if (river[i] == lo) has_lo = 1;
                if (river[i] == hi) has_hi = 1;
            }
            suji = has_lo && has_hi;
        }
        /* 壁: 隣の牌が4枚見えている */
        if (visible) {
            if (rank > 1 && visible[tile - 1] >= 4) kabe = 1;
            if (rank < 9 && visible[tile + 1] >= 4) kabe = 1;
        }
        if (rank == 1 || rank == 9) score = 45;
        else if (rank == 2 || rank == 8) score = 60;
        else score = 80;
        if (suji) { score -= 30; reason = MJ_SOLO_SAFE_SUJI; }
        if (kabe) {
            score -= 25;
            if (reason == MJ_SOLO_SAFE_NONE) reason = MJ_SOLO_SAFE_KABE;
        }
        if (reason == MJ_SOLO_SAFE_NONE &&
            (rank == 1 || rank == 9))
            reason = MJ_SOLO_SAFE_TERMINAL;
    }
    if (score < 1) score = 1;
    if (reason_out) *reason_out = reason;
    return score;
}

int mj_solo_danger_generate(MjSoloRng *rng, int difficulty,
                            MjSoloDangerQuestion *out)
{
    int attempt;
    if (!rng || !out) return 0;
    if (difficulty < 0) difficulty = 0;
    if (difficulty > 2) difficulty = 2;
    for (attempt = 0; attempt < 4000; attempt++) {
        MjSoloDangerQuestion q;
        int wall[SIM_TILE_TYPES * 4];
        int i, n = 0;
        int visible[SIM_TILE_TYPES];
        int hand_kinds[SIM_TILE_TYPES], hk = 0;
        int scores[SIM_TILE_TYPES], reasons[SIM_TILE_TYPES];
        int picked[MJ_SOLO_CHOICES], np = 0;
        memset(&q, 0, sizeof(q));
        memset(visible, 0, sizeof(visible));
        q.difficulty = difficulty;
        for (i = 0; i < SIM_TILE_TYPES; i++) {
            int k;
            for (k = 0; k < 4; k++) wall[n++] = i;
        }
        shuffle_ints(rng, wall, n);
        q.river_count = 7 + rnd(rng, 6);      /* 7..12枚 */
        q.riichi_index = 3 + rnd(rng, q.river_count - 3);
        for (i = 0; i < q.river_count; i++) {
            q.river[i] = wall[i];
            visible[wall[i]]++;
        }
        for (i = 0; i < MJ_SOLO_MAX_HAND; i++) {
            q.hand[i] = wall[q.river_count + i];
            visible[q.hand[i]]++;
        }
        /* 手牌を理牌 */
        {
            int a, b;
            for (a = 0; a < MJ_SOLO_MAX_HAND; a++)
                for (b = a + 1; b < MJ_SOLO_MAX_HAND; b++)
                    if (q.hand[b] < q.hand[a]) {
                        int t = q.hand[a];
                        q.hand[a] = q.hand[b];
                        q.hand[b] = t;
                    }
        }
        for (i = 0; i < MJ_SOLO_MAX_HAND; i++) {
            if (i == 0 || q.hand[i] != q.hand[i - 1])
                hand_kinds[hk++] = q.hand[i];
        }
        for (i = 0; i < hk; i++)
            scores[hand_kinds[i]] = mj_solo_danger_score(
                hand_kinds[i], q.river, q.river_count, visible,
                &reasons[hand_kinds[i]]);
        shuffle_ints(rng, hand_kinds, hk);
        /* 難易度条件を満たす候補4種を選ぶ (危険度は全て異なる) */
        for (i = 0; i < hk && np < MJ_SOLO_CHOICES; i++) {
            int t = hand_kinds[i];
            int j, dup = 0;
            for (j = 0; j < np; j++)
                if (scores[picked[j]] == scores[t]) dup = 1;
            if (dup) continue;
            picked[np++] = t;
        }
        if (np < MJ_SOLO_CHOICES) continue;
        {
            int has_genbutsu = 0, has_suji_kabe = 0, min_score = 999;
            for (i = 0; i < MJ_SOLO_CHOICES; i++) {
                if (reasons[picked[i]] == MJ_SOLO_SAFE_GENBUTSU)
                    has_genbutsu = 1;
                if (reasons[picked[i]] == MJ_SOLO_SAFE_SUJI ||
                    reasons[picked[i]] == MJ_SOLO_SAFE_KABE)
                    has_suji_kabe = 1;
                if (scores[picked[i]] < min_score)
                    min_score = scores[picked[i]];
            }
            if (difficulty == MJ_SOLO_EASY && !has_genbutsu) continue;
            if (difficulty == MJ_SOLO_NORMAL &&
                (has_genbutsu || !has_suji_kabe)) continue;
            if (difficulty == MJ_SOLO_HARD &&
                (has_genbutsu || min_score < 20)) continue;
        }
        for (i = 0; i < MJ_SOLO_CHOICES; i++) {
            q.choices[i] = picked[i];
            q.danger[i] = scores[picked[i]];
            q.reason[i] = reasons[picked[i]];
        }
        q.correct_choice = 0;
        for (i = 1; i < MJ_SOLO_CHOICES; i++)
            if (q.danger[i] < q.danger[q.correct_choice])
                q.correct_choice = i;
        *out = q;
        return 1;
    }
    return 0;
}

void mj_solo_danger_judge(const MjSoloDangerQuestion *q, int choice,
                          int hint_used,
                          MjSoloGrade *grade_out, int *points_out)
{
    MjSoloGrade grade = MJ_SOLO_WRONG;
    int points = 0;
    if (q && choice >= 0 && choice < MJ_SOLO_CHOICES) {
        int rank = 0, i;
        for (i = 0; i < MJ_SOLO_CHOICES; i++)
            if (q->danger[i] < q->danger[choice]) rank++;
        if (rank == 0) { grade = MJ_SOLO_CORRECT; points = 100; }
        else if (rank == 1) { grade = MJ_SOLO_CLOSE; points = 50; }
    }
    if (grade_out) *grade_out = grade;
    if (points_out)
        *points_out = hint_points(points, q ? q->difficulty : 0,
                                  hint_used);
}
