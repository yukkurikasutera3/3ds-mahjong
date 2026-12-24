/*
 * replay.c - 対局リプレイ (牌譜) の記録・保存・読み込み
 * 形式は行指向テキスト (key=value と step 行)。壊れた行は読み飛ばす。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "replay.h"

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

void mj_replay_begin(MjReplay *r, const MjGame *g, long long timestamp)
{
    if (!r) return;
    memset(r, 0, sizeof(*r));
    r->timestamp = timestamp;
    if (g) {
        r->suit = (int)g->suit;
        r->honors = !!g->honors;
        r->copies = mjg_max_copies(g);
        r->cpu_level = g->cpu_level;
        r->match_length = g->match_length;
        r->aotenjou = !!g->aotenjou;
        r->final_scores[0] = g->scores[0];
        r->final_scores[1] = g->scores[1];
    }
}

static void fill_step(MjReplayStep *st, const MjGame *g,
                      const char *label)
{
    int p, i;
    memset(st, 0, sizeof(*st));
    for (p = 0; p < 2; p++) {
        for (i = 0; i < MJ_RANKS; i++)
            st->hands[p][i] = (unsigned char)clampi(g->hands[p][i], 0, 255);
        st->meld_count[p] = (unsigned char)clampi(g->meld_count[p], 0, 4);
        for (i = 0; i < 4; i++)
            st->meld_added[p][i] = !!g->meld_added_kan[p][i];
        for (i = 0; i < st->meld_count[p]; i++) {
            st->meld_kind[p][i] = (unsigned char)g->melds[p][i].kind;
            st->meld_rank[p][i] = (signed char)g->melds[p][i].rank;
        }
        st->discard_count[p] =
            (unsigned char)clampi(g->discard_count[p], 0,
                                  MJ_REPLAY_MAX_DISCARDS);
        for (i = 0; i < st->discard_count[p]; i++)
            st->discards[p][i] = (signed char)g->discards[p][i];
        st->scores[p] = g->scores[p];
        st->riichi[p] = !!g->riichi[p];
        st->open_riichi[p] = !!g->open_riichi[p];
    }
    st->dora_indicator_count =
        (unsigned char)clampi(g->dora_indicator_count, 0,
                              MJG_MAX_DORA_INDICATORS);
    for (i = 0; i < st->dora_indicator_count; i++)
        st->dora_indicators[i] = (signed char)g->dora_indicators[i];
    st->dealer = (signed char)g->dealer;
    st->round_index = (short)g->round_index;
    st->honba = (short)g->honba;
    st->kyoutaku = (short)g->kyoutaku;
    st->wall_remaining = (short)mjg_wall_remaining(g);
    st->turn = (signed char)g->turn;
    st->phase = (signed char)g->phase;
    st->drawn_tile = (signed char)g->drawn_tile;
    st->last_discard = (signed char)g->last_discard;
    st->last_discarder = (signed char)g->last_discarder;
    st->winner = (signed char)g->winner;
    st->win_tile = (signed char)g->win_tile;
    st->win_by_tsumo = !!g->win_by_tsumo;
    st->eval_match = -1;
    st->eval_recommended = -1;
    st->eval_actual = -1;
    if (label) {
        strncpy(st->label, label, sizeof(st->label) - 1);
        st->label[sizeof(st->label) - 1] = '\0';
        /* 改行は保存形式を壊すので空白へ */
        for (i = 0; st->label[i]; i++)
            if (st->label[i] == '\n' || st->label[i] == '\r')
                st->label[i] = ' ';
    }
}

/* 盤面部分だけの比較 (label/eval は除く) */
static int same_board(const MjReplayStep *a, const MjReplayStep *b)
{
    return memcmp(a->hands, b->hands, sizeof(a->hands)) == 0 &&
           memcmp(a->meld_kind, b->meld_kind, sizeof(a->meld_kind)) == 0 &&
           memcmp(a->meld_rank, b->meld_rank, sizeof(a->meld_rank)) == 0 &&
           memcmp(a->meld_count, b->meld_count,
                  sizeof(a->meld_count)) == 0 &&
           memcmp(a->meld_added, b->meld_added,
                  sizeof(a->meld_added)) == 0 &&
           memcmp(a->discards, b->discards, sizeof(a->discards)) == 0 &&
           memcmp(a->discard_count, b->discard_count,
                  sizeof(a->discard_count)) == 0 &&
           memcmp(a->dora_indicators, b->dora_indicators,
                  sizeof(a->dora_indicators)) == 0 &&
           a->dora_indicator_count == b->dora_indicator_count &&
           mj_points_cmp(a->scores[0], b->scores[0]) == 0 &&
           mj_points_cmp(a->scores[1], b->scores[1]) == 0 &&
           memcmp(a->riichi, b->riichi, sizeof(a->riichi)) == 0 &&
           a->dealer == b->dealer &&
           a->round_index == b->round_index &&
           a->honba == b->honba && a->kyoutaku == b->kyoutaku &&
           a->wall_remaining == b->wall_remaining &&
           a->turn == b->turn && a->phase == b->phase &&
           a->drawn_tile == b->drawn_tile &&
           a->winner == b->winner;
}

int mj_replay_snapshot(MjReplay *r, const MjGame *g, const char *label)
{
    MjReplayStep st;
    if (!r || !g) return 0;
    fill_step(&st, g, label);
    if (r->step_count > 0 &&
        same_board(&r->steps[r->step_count - 1], &st))
        return 0;
    if (r->step_count >= MJ_REPLAY_MAX_STEPS) {
        r->truncated = 1;
        return 0;
    }
    r->steps[r->step_count++] = st;
    return 1;
}

void mj_replay_finish(MjReplay *r, const MjGame *g, int rounds,
                      int wins0, int wins1, int ron_dealt)
{
    if (!r) return;
    if (g) {
        r->final_scores[0] = g->scores[0];
        r->final_scores[1] = g->scores[1];
        r->cpu_level = g->cpu_level;
        r->match_length = g->match_length;
    }
    r->rounds = rounds;
    r->wins[0] = wins0;
    r->wins[1] = wins1;
    r->ron_dealt = ron_dealt;
}

int mj_replay_match_rate(const MjReplay *r, int *out_matched,
                         int *out_total)
{
    int i, matched = 0, total = 0;
    if (r) {
        for (i = 0; i < r->step_count; i++) {
            if (r->steps[i].eval_match < 0) continue;
            total++;
            if (r->steps[i].eval_match > 0) matched++;
        }
    }
    if (out_matched) *out_matched = matched;
    if (out_total) *out_total = total;
    if (total == 0) return -1;
    return matched * 100 / total;
}

/* ---- 保存 ---- */

static void write_points(FILE *f, const char *key, MjPoints v)
{
    fprintf(f, "%s=%lld,%llu\n", key, (long long)v.hi,
            (unsigned long long)v.lo);
}

int mj_replay_save(const MjReplay *r, const char *path)
{
    FILE *f;
    int i, p, k;
    if (!r || !path) return 0;
    f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "mahjong3ds-replay 1\n");
    fprintf(f, "timestamp=%lld\n", r->timestamp);
    fprintf(f, "suit=%d\n", r->suit);
    fprintf(f, "honors=%d\n", r->honors);
    fprintf(f, "copies=%d\n", r->copies);
    fprintf(f, "cpu_level=%d\n", r->cpu_level);
    fprintf(f, "match_length=%d\n", r->match_length);
    fprintf(f, "aotenjou=%d\n", r->aotenjou);
    fprintf(f, "rounds=%d\n", r->rounds);
    fprintf(f, "wins=%d,%d\n", r->wins[0], r->wins[1]);
    fprintf(f, "ron_dealt=%d\n", r->ron_dealt);
    fprintf(f, "truncated=%d\n", r->truncated);
    write_points(f, "final0", r->final_scores[0]);
    write_points(f, "final1", r->final_scores[1]);
    fprintf(f, "steps=%d\n", r->step_count);
    for (i = 0; i < r->step_count; i++) {
        const MjReplayStep *st = &r->steps[i];
        fprintf(f, "s %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d",
                st->dealer, st->round_index, st->honba, st->kyoutaku,
                st->wall_remaining, st->turn, st->phase, st->drawn_tile,
                st->last_discard, st->last_discarder, st->winner,
                st->win_tile, st->win_by_tsumo, st->eval_match,
                st->eval_recommended);
        fprintf(f, " %d %lld,%llu %lld,%llu", st->eval_actual,
                (long long)st->scores[0].hi,
                (unsigned long long)st->scores[0].lo,
                (long long)st->scores[1].hi,
                (unsigned long long)st->scores[1].lo);
        for (p = 0; p < 2; p++) {
            fprintf(f, " %d %d %d", st->riichi[p], st->open_riichi[p],
                    st->meld_count[p]);
            for (k = 0; k < 4; k++)
                fprintf(f, " %d,%d", st->meld_kind[p][k],
                        st->meld_rank[p][k]);
            fprintf(f, " %d", st->discard_count[p]);
            for (k = 0; k < MJ_RANKS; k++)
                fprintf(f, " %d", st->hands[p][k]);
            for (k = 0; k < st->discard_count[p]; k++)
                fprintf(f, " %d", st->discards[p][k]);
        }
        fprintf(f, " %d", st->dora_indicator_count);
        for (k = 0; k < st->dora_indicator_count; k++)
            fprintf(f, " %d", st->dora_indicators[k]);
        for (p = 0; p < 2; p++)
            for (k = 0; k < 4; k++)
                fprintf(f, " %d", st->meld_added[p][k]);
        fprintf(f, " |%s\n", st->label);
    }
    if (fclose(f) != 0) return 0;
    return 1;
}

/* ---- 読み込み ---- */

static int parse_kv_int(const char *line, const char *key, int *out)
{
    size_t n = strlen(key);
    char *end;
    long v;
    if (strncmp(line, key, n) != 0 || line[n] != '=') return 0;
    v = strtol(line + n + 1, &end, 10);
    if (end == line + n + 1) return 0;
    *out = (int)v;
    return 1;
}

static int parse_kv_points(const char *line, const char *key,
                           MjPoints *out)
{
    size_t n = strlen(key);
    long long hi;
    unsigned long long lo;
    if (strncmp(line, key, n) != 0 || line[n] != '=') return 0;
    if (sscanf(line + n + 1, "%lld,%llu", &hi, &lo) != 2) return 0;
    out->hi = (int64_t)hi;
    out->lo = (uint64_t)lo;
    return 1;
}

static int parse_step_line(char *line, MjReplayStep *st)
{
    /* "s ..." の数値を順に読む。label は '|' の後ろ */
    char *bar = strchr(line, '|');
    char *p = line + 1;
    long vals[512];
    int n = 0, idx = 0, pl, k;
    long long hi[2];
    unsigned long long lo[2];
    if (bar) *bar = '\0';
    while (*p && n < 512) {
        char *end;
        long v;
        while (*p == ' ' || *p == '\t') p++;
        if (!*p || *p == '\n' || *p == '\r') break;
        /* 点数の hi,lo はカンマ区切りで1トークン */
        if (strchr(p, ',') && n >= 16 && n <= 17) {
            if (sscanf(p, "%lld,%llu", &hi[n - 16], &lo[n - 16]) != 2)
                return 0;
            vals[n++] = 0;
            p = strchr(p, ',') + 1;
            while (*p >= '0' && *p <= '9') p++;
            continue;
        }
        v = strtol(p, &end, 10);
        if (end == p) return 0;
        vals[n++] = v;
        p = end;
        if (*p == ',') {   /* 副露 kind,rank */
            v = strtol(p + 1, &end, 10);
            if (end == p + 1) return 0;
            if (n < 512) vals[n++] = v;
            p = end;
        }
    }
    if (n < 18) return 0;
    memset(st, 0, sizeof(*st));
    st->dealer = (signed char)vals[idx++];
    st->round_index = (short)vals[idx++];
    st->honba = (short)vals[idx++];
    st->kyoutaku = (short)vals[idx++];
    st->wall_remaining = (short)vals[idx++];
    st->turn = (signed char)vals[idx++];
    st->phase = (signed char)vals[idx++];
    st->drawn_tile = (signed char)vals[idx++];
    st->last_discard = (signed char)vals[idx++];
    st->last_discarder = (signed char)vals[idx++];
    st->winner = (signed char)vals[idx++];
    st->win_tile = (signed char)vals[idx++];
    st->win_by_tsumo = (unsigned char)!!vals[idx++];
    st->eval_match = (signed char)vals[idx++];
    st->eval_recommended = (signed char)vals[idx++];
    st->eval_actual = (signed char)vals[idx++];
    idx += 2;   /* 点数2件 (hi/lo は別に読んだ) */
    st->scores[0].hi = (int64_t)hi[0];
    st->scores[0].lo = (uint64_t)lo[0];
    st->scores[1].hi = (int64_t)hi[1];
    st->scores[1].lo = (uint64_t)lo[1];
    for (pl = 0; pl < 2; pl++) {
        if (idx + 3 + 8 + 1 + MJ_RANKS > n) return 0;
        st->riichi[pl] = (unsigned char)!!vals[idx++];
        st->open_riichi[pl] = (unsigned char)!!vals[idx++];
        st->meld_count[pl] =
            (unsigned char)clampi((int)vals[idx++], 0, 4);
        for (k = 0; k < 4; k++) {
            st->meld_kind[pl][k] = (unsigned char)vals[idx++];
            st->meld_rank[pl][k] = (signed char)vals[idx++];
        }
        st->discard_count[pl] =
            (unsigned char)clampi((int)vals[idx++], 0,
                                  MJ_REPLAY_MAX_DISCARDS);
        for (k = 0; k < MJ_RANKS; k++)
            st->hands[pl][k] =
                (unsigned char)clampi((int)vals[idx++], 0, 255);
        if (idx + st->discard_count[pl] > n) return 0;
        for (k = 0; k < st->discard_count[pl]; k++)
            st->discards[pl][k] = (signed char)vals[idx++];
    }
    if (idx >= n) return 0;
    st->dora_indicator_count =
        (unsigned char)clampi((int)vals[idx++], 0,
                              MJG_MAX_DORA_INDICATORS);
    if (idx + st->dora_indicator_count > n) return 0;
    for (k = 0; k < st->dora_indicator_count; k++)
        st->dora_indicators[k] = (signed char)vals[idx++];
    if (idx + 8 <= n) {   /* 加槓フラグ (旧ファイルには無い) */
        for (pl = 0; pl < 2; pl++)
            for (k = 0; k < 4; k++)
                st->meld_added[pl][k] = (unsigned char)!!vals[idx++];
    }
    if (bar) {
        const char *label = bar + 1;
        size_t len = strlen(label);
        while (len > 0 && (label[len - 1] == '\n' ||
                           label[len - 1] == '\r'))
            len--;
        if (len >= sizeof(st->label)) len = sizeof(st->label) - 1;
        memcpy(st->label, label, len);
        st->label[len] = '\0';
    }
    return 1;
}

static int load_common(MjReplay *r, const char *path, int summary_only)
{
    FILE *f;
    char line[4096];
    int seen_header = 0;
    if (!r || !path) return 0;
    memset(r, 0, sizeof(*r));
    f = fopen(path, "r");
    if (!f) return 0;
    while (fgets(line, sizeof(line), f)) {
        int v;
        long long ts;
        if (strncmp(line, "mahjong3ds-replay", 17) == 0) {
            seen_header = 1;
        } else if (sscanf(line, "timestamp=%lld", &ts) == 1) {
            r->timestamp = ts;
        } else if (parse_kv_int(line, "suit", &v)) r->suit = v;
        else if (parse_kv_int(line, "honors", &v)) r->honors = !!v;
        else if (parse_kv_int(line, "copies", &v)) r->copies = v;
        else if (parse_kv_int(line, "cpu_level", &v)) r->cpu_level = v;
        else if (parse_kv_int(line, "match_length", &v))
            r->match_length = v;
        else if (parse_kv_int(line, "aotenjou", &v)) r->aotenjou = !!v;
        else if (parse_kv_int(line, "rounds", &v)) r->rounds = v;
        else if (sscanf(line, "wins=%d,%d", &r->wins[0],
                        &r->wins[1]) == 2) {
        } else if (parse_kv_int(line, "ron_dealt", &v))
            r->ron_dealt = v;
        else if (parse_kv_int(line, "truncated", &v))
            r->truncated = !!v;
        else if (parse_kv_points(line, "final0", &r->final_scores[0])) {
        } else if (parse_kv_points(line, "final1", &r->final_scores[1])) {
        } else if (parse_kv_int(line, "steps", &v)) {
            if (summary_only) {
                r->step_count = clampi(v, 0, MJ_REPLAY_MAX_STEPS);
                break;
            }
        } else if (line[0] == 's' && line[1] == ' ') {
            if (summary_only) break;
            if (r->step_count < MJ_REPLAY_MAX_STEPS &&
                parse_step_line(line, &r->steps[r->step_count]))
                r->step_count++;
        }
    }
    fclose(f);
    return seen_header;
}

int mj_replay_load(MjReplay *r, const char *path)
{
    return load_common(r, path, 0);
}

int mj_replay_load_summary(MjReplay *out, const char *path)
{
    return load_common(out, path, 1);
}
