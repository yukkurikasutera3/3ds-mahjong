#include "multi.h"
#include "gacha.h"
#include <string.h>

/* MJG_* 定数は game.h と同じ値を使う (循環参照を避けて数値で持つ) */
enum { NAKI_ARI = 0, NAKI_ANKAN_ONLY = 1, NAKI_NASHI = 2 };
enum { LEN_ONE = 0, LEN_TONPU = 1, LEN_HANCHAN = 2, LEN_ENDLESS = 3 };
enum { CPU_NORMAL = 0, CPU_BEGINNER = 1, CPU_ADVANCED = 2, CPU_ONI = 3,
       CPU_NO_TSUMO = 4 };

static unsigned rnd(MjmGame *g)
{
    unsigned x = g->rng ? g->rng : 0x9e3779b9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    g->rng = x;
    return x;
}
static int clampi(int v, int lo, int hi)
{ return v < lo ? lo : v > hi ? hi : v; }
static int is_suited(int t) { return t >= 0 && t < 27; }
static int is_terminal_honor(int t)
{ return t >= 27 || (is_suited(t) && (t % 9 == 0 || t % 9 == 8)); }
static int next_p(const MjmGame *g, int p) { return (p + 1) % g->players; }

int mjm_wall_remaining(const MjmGame *g)
{
    int r = g->live_end - g->wall_pos;
    return r < 0 ? 0 : r;
}
int mjm_seat_wind(const MjmGame *g, int p)
{ return (p - g->dealer + g->players) % g->players; }
int mjm_round_wind(const MjmGame *g)
{
    int w = g->players > 0 ? g->round_index / g->players : 0;
    return w > 3 ? 3 : w;
}
int mjm_hand_total(const MjmGame *g, int p)
{
    int i, n = 0;
    for (i = 0; i < 34; i++) n += g->hand[p][i];
    return n;
}
int mjm_is_menzen(const MjmGame *g, int p)
{
    int i;
    for (i = 0; i < g->meld_count[p]; i++)
        if (g->melds[p][i].kind != SIM_MELD_KAN_CLOSED) return 0;
    return 1;
}
static void set_action(MjmGame *g, int act, int actor, int tile, int red)
{
    g->last_action = act; g->last_actor = actor;
    g->last_tile = tile; g->last_red = red;
}
static int aka_in_melds(const MjmGame *g, int p)
{
    int i, n = 0;
    for (i = 0; i < g->meld_count[p]; i++) n += g->melds[p][i].red_count;
    return n;
}
int mjm_aka_count(const MjmGame *g, int p)
{ return g->hand_red[p] + aka_in_melds(g, p); }
int mjm_dora_count(const MjmGame *g, int p)
{
    int i, j, n = g->kita_count[p];
    for (i = 0; i < g->dora_count; i++) {
        int d = sim_dora_from_indicator(g->dora_ind[i]);
        n += g->hand[p][d];
        for (j = 0; j < g->meld_count[p]; j++) {
            const MjmMeld *m = &g->melds[p][j];
            if (m->kind == SIM_MELD_CHI) {
                if (d >= m->tile && d <= m->tile + 2) n++;
            } else {
                n += (m->kind == SIM_MELD_PON ? 3 : 4) * (m->tile == d);
            }
        }
    }
    return n;
}
int mjm_visible_count(const MjmGame *g, int viewer, int tile)
{
    int p, i, n = g->hand[viewer][tile];
    for (p = 0; p < g->players; p++) {
        for (i = 0; i < g->discard_count[p]; i++)
            if (g->discards[p][i].tile == tile) n++;
        for (i = 0; i < g->meld_count[p]; i++) {
            const MjmMeld *m = &g->melds[p][i];
            if (m->kind == SIM_MELD_CHI) {
                if (tile >= m->tile && tile <= m->tile + 2) n++;
            } else if (m->tile == tile) {
                n += m->kind == SIM_MELD_PON ? 3 : 4;
            }
        }
        if (tile == 30) n += g->kita_count[p];
    }
    for (i = 0; i < g->dora_count; i++)
        if (g->dora_ind[i] == tile) n++;
    return n;
}

/* ---------- 和了評価 ---------- */
/* hypo=1 は役満チャンス/確定判定用の仮和了: 和了牌は手牌に無く、
 * 裏ドラ・一発・状況役は付けない (裏ドラ実値で判定すると漏れる) */
static int eval_win_ex(const MjmGame *g, int p, int win_tile, int win_red,
                       int is_tsumo, int from, SimResult *out, int hypo)
{
    SimInput in;
    int i, aka_suits = 0;
    memset(&in, 0, sizeof(in));
    in.win_tile = win_tile;
    in.keppai_visible = -1;
    for (i = 0; i < 34; i++) in.concealed[i] = g->hand[p][i];
    if (is_tsumo && !hypo) {
        if (in.concealed[win_tile] <= 0) return 0;
        in.concealed[win_tile]--;
    }
    in.meld_count = g->meld_count[p];
    for (i = 0; i < in.meld_count; i++) {
        in.melds[i].kind = g->melds[p][i].kind;
        in.melds[i].tile = g->melds[p][i].tile;
    }
    in.aka_count = mjm_aka_count(g, p) + (is_tsumo ? 0 : win_red);
    if (in.aka_count > 6) in.aka_count = 6;
    for (i = 0; i < 3; i++) {
        int five = i * 9 + 4, j, has = 0;
        if (g->hand_red[p] > 0 && g->hand[p][five] > 0) has = 1;
        for (j = 0; j < g->meld_count[p]; j++)
            if (g->melds[p][j].red_count > 0 &&
                g->melds[p][j].tile / 9 == i) has = 1;
        if (win_red && win_tile == five) has = 1;
        if (has) aka_suits |= 1 << i;
    }
    in.aka_suits_mask = aka_suits;
    in.dora_ind_count = g->dora_count;
    for (i = 0; i < g->dora_count; i++) in.dora_ind[i] = g->dora_ind[i];
    if (g->riichi[p] && !hypo) {
        in.ura_ind_count = g->dora_count;
        for (i = 0; i < g->dora_count; i++) in.ura_ind[i] = g->ura_ind[i];
    }
    in.extra_dora_count = g->kita_count[p];
    in.is_dealer = p == g->dealer;
    in.is_tsumo = is_tsumo;
    in.round_wind = mjm_round_wind(g);
    in.seat_wind = mjm_seat_wind(g, p);
    in.riichi = g->double_riichi[p] ? 2 : g->riichi[p] ? 1 : 0;
    in.ippatsu = g->ippatsu[p];
    in.rinshan = is_tsumo && g->drawn_rinshan && g->turn == p;
    in.haitei = is_tsumo && mjm_wall_remaining(g) == 0 && !in.rinshan;
    in.houtei = !is_tsumo && (g->pending_kind & 15) == 0 &&
                mjm_wall_remaining(g) == 0;
    in.chankan = !is_tsumo && (g->pending_kind & 15) != 0;
    in.tenhou = is_tsumo && p == g->dealer && g->discard_count[p] == 0 &&
                !g->any_call;
    in.chiihou = is_tsumo && p != g->dealer && g->discard_count[p] == 0 &&
                 !g->any_call;
    if (hypo) {
        in.ippatsu = in.rinshan = in.haitei = in.houtei = 0;
        in.chankan = in.tenhou = in.chiihou = in.first_turn_kan = 0;
    }
    in.local_yaku_mask = g->rules.local_yaku_mask;
    in.open_riichi = g->open_riichi[p];
    in.consecutive_kan = g->consecutive_kan[p];
    in.first_turn_kan = in.rinshan && g->first_turn_kan_player == p;
    in.win_streak = g->win_streak[p] + 1;
    if (!is_tsumo && from >= 0) {
        in.tsubame_gaeshi = (g->pending_kind & 15) == 0 &&
            g->riichi[from] && g->riichi_index[from] ==
            g->discard_count[from] - 1;
        in.kanburi = (g->pending_kind & 15) == 0 && g->discard_after_kan;
        in.renhou = p != g->dealer && g->discard_count[p] == 0 &&
                    !g->any_call && (g->pending_kind & 15) == 0;
    }
    in.custom = g->rules.custom;
    in.custom_count = g->rules.custom_count;
    if (sim_evaluate(&in, out) != SIM_OK) return 0;
    /* オープンリーチへの非リーチ振り込みは役満払い (2人と同仕様) */
    if (!is_tsumo && (g->pending_kind & 15) == 0 && g->open_riichi[p] &&
        from >= 0 && !g->riichi[from] &&
        (g->rules.local_yaku_mask & MJ_LOCAL_OPEN_RIICHI))
        out->open_riichi_yakuman = 1;
    if (out->open_riichi_yakuman && out->yakuman_count < 1) {
        out->yakuman_count = 1;
        if (out->han < 13) out->han = 13;
        if (out->aotenjou_han < 13 + out->dora_count + out->ura_count +
                                   out->aka_count)
            out->aotenjou_han = 13 + out->dora_count + out->ura_count +
                                out->aka_count;
        out->limit_name = "役満";
        out->normal.ron = mj_total_points(13, out->fu, 1,
                                          in.is_dealer, 0);
        out->normal.total = out->normal.ron;
        out->aotenjou.ron = mj_total_points_ex(out->aotenjou_han, out->fu,
                                               0, in.is_dealer, 0, 1);
        out->aotenjou.total = out->aotenjou.ron;
    }
    /* 和了縛り */
    switch (g->rules.shibari) {
    case 1: case 2: {
        int yaku_han;
        if (out->yakuman_count > 0) return 1;
        yaku_han = out->han - out->dora_count - out->ura_count -
                   out->aka_count;
        return yaku_han >= g->rules.shibari;
    }
    case 3: {
        MjPoints total = g->rules.aotenjou ? out->aotenjou.total
                                           : out->normal.total;
        return mj_points_cmp(total, mj_points_from_ll(
                                 in.is_dealer ? 12000 : 8000)) >= 0;
    }
    case 4:
        return out->yakuman_count > 0;
    default:
        return 1;
    }
}
static int waits_of(const MjmGame *g, int p, int out[34]);
static int eval_win(const MjmGame *g, int p, int win_tile, int win_red,
                    int is_tsumo, int from, SimResult *out)
{
    return eval_win_ex(g, p, win_tile, win_red, is_tsumo, from, out, 0);
}

/* 役満チャンス/確定判定。0=なし 1=チャンス 2=確定。
 * 聴牌 (13枚相当) の全待ち x ロン/ツモを仮和了評価し、
 * どの上がり方でも役満 (数え含む) なら確定、一部だけ、または
 * 一発・裏ドラ次第で数え役満に届くならチャンス。
 * 裏ドラは実値を使わず上限推定で見る (情報漏れ防止)。 */
int mjm_yakuman_state(const MjmGame *g, int p)
{
    int waits[34], i, any_win = 0, all_yakuman = 1, any_chance = 0;
    int furiten, ura_max = 0, max_count = 0;
    if (!g || p < 0 || p >= g->players) return 0;
    if (mjm_hand_total(g, p) != 13 - 3 * g->meld_count[p]) return 0;
    if (!waits_of(g, p, waits)) return 0;
    furiten = mjm_is_furiten(g, p);
    if (g->riichi[p]) {
        for (i = 0; i < 34; i++)
            if (g->hand[p][i] > max_count) max_count = g->hand[p][i];
        ura_max = g->dora_count * (max_count > 4 ? 4 : max_count);
    }
    for (i = 0; i < 34; i++) {
        int method;
        if (!waits[i]) continue;
        for (method = 0; method < 2; method++) {
            SimResult r;
            int han, yakuman;
            if (method == 0 && furiten) continue; /* ロン不可 */
            if (!eval_win_ex(g, p, i, 0, method, -1, &r, 1)) continue;
            any_win = 1;
            han = g->rules.aotenjou ? r.aotenjou_han : r.han;
            yakuman = r.yakuman_count > 0 || han >= 13;
            if (!yakuman) {
                all_yakuman = 0;
                if (han + (g->ippatsu[p] ? 1 : 0) + ura_max >= 13)
                    any_chance = 1;
            } else {
                any_chance = 1;
            }
        }
    }
    if (!any_win) return 0;
    if (all_yakuman) return 2;
    return any_chance ? 1 : 0;
}

static int waits_of(const MjmGame *g, int p, int out[34])
{
    int counts[34], i, n = 0;
    memcpy(counts, g->hand[p], sizeof(counts));
    for (i = 0; i < 34; i++) {
        out[i] = 0;
        if (counts[i] >= 4) continue;
        counts[i]++;
        if (mj_shanten34(counts, g->meld_count[p]) == -1) {
            out[i] = 1; n++;
        }
        counts[i]--;
    }
    return n;
}
int mjm_is_furiten(const MjmGame *g, int p)
{
    int waits[34], i;
    if (g->furiten_riichi[p] || g->furiten_same[p]) return 1;
    if (mjm_hand_total(g, p) != 13 - 3 * g->meld_count[p]) return 0;
    if (!waits_of(g, p, waits)) return 0;
    for (i = 0; i < 34; i++)
        if (waits[i] && (g->discarded_mask[p] & (1ULL << i))) {
            SimResult r;
            if (eval_win(g, p, i, 0, 0, -1, &r)) return 1;
        }
    return 0;
}
/* オープンリーチ中の相手がいるか (自分は除く) */
static int any_open_riichi_opp(const MjmGame *g, int p)
{
    int q;
    for (q = 0; q < g->players; q++)
        if (q != p && g->open_riichi[q]) return 1;
    return 0;
}
/* tile がオープンリーチ相手の実際の待ちで、ロンされ得るか。
   オープンリーチは手牌公開なので待ちは確定情報。現物 (フリテン)
   とフリテン中はロンできないので安全扱い。 */
static int open_riichi_wait(const MjmGame *g, int p, int tile)
{
    int q;
    if (tile < 0 || tile >= 34) return 0;
    for (q = 0; q < g->players; q++) {
        int waits[34];
        if (q == p || !g->open_riichi[q]) continue;
        if (g->discarded_mask[q] & (1ULL << tile)) continue;
        if (mjm_is_furiten(g, q)) continue;
        if (mjm_hand_total(g, q) != 13 - 3 * g->meld_count[q])
            continue;
        waits_of(g, q, waits);
        if (waits[tile]) return 1;
    }
    return 0;
}
int mjm_can_tsumo(const MjmGame *g, SimResult *out)
{
    SimResult r;
    if (g->phase != MJM_PHASE_DISCARD || g->drawn_tile < 0) return 0;
    if (!eval_win(g, g->turn, g->drawn_tile, g->drawn_red, 1, -1, &r))
        return 0;
    if (out) *out = r;
    return 1;
}

/* ---------- 局の開始 ---------- */
static void reveal_dora(MjmGame *g, int count)
{
    int i;
    if (g->rules.dora_display == 0) { g->dora_count = 0; return; }
    if (count > 5) count = 5;
    for (i = g->dora_count; i < count; i++) {
        int base = g->wall_total - 14;
        g->dora_ind[i] = g->wall[base + 4 + 2 * i].tile;
        g->ura_ind[i] = g->wall[base + 5 + 2 * i].tile;
    }
    if (count > g->dora_count) g->dora_count = count;
}
static void draw_tile(MjmGame *g, int p, int rinshan)
{
    MjmTile t;
    if (rinshan) {
        if (g->rinshan_pos < g->wall_total - 10) {
            t = g->wall[g->rinshan_pos++];
            g->live_end--;
        } else if (g->live_end > g->wall_pos) {
            /* 嶺上牌は王牌先頭4枚だけ。その先はドラ表示・裏ドラ表示の
             * 領域なので引いてはいけない (3人は北抜き+カンで嶺上
             * 5回以上があり得て、表示牌そのものを引くと手牌+副露+
             * 表示で同種5枚になり評価が落ちて和了できなくなった)。
             * 5回目以降は生牌末尾から取る (2人対局の kan_rinshan と
             * 同じ方式)。2026-12-26 本人報告の調査で再現。 */
            t = g->wall[--g->live_end];
        } else {
            t = g->wall[g->rinshan_pos++];
            g->live_end--;
        }
    } else {
        t = g->wall[g->wall_pos++];
    }
    g->hand[p][t.tile]++;
    if (t.red) g->hand_red[p]++;
    g->turn = p;
    g->drawn_tile = t.tile;
    g->drawn_red = t.red;
    g->drawn_rinshan = rinshan;
    g->forbidden_mask = 0;
    g->phase = MJM_PHASE_DISCARD;
    /* ツモで last_action を上書きしない。捨て牌・リーチ・カン・
     * 北抜きの直後に次家のツモが来るため、上書きすると UI の
     * 効果音・読み上げ・直近捨て牌マーカーが全部消える
     * (2026-12-27 本人報告: 3/4人で効果音が死ぬ)。 */
}
/* 配牌の偏り (-4..4 の9段階、隠しメニュー)。2人対局
 * (core/game.c) と同じ考え方で、候補の山から良さに応じた重みで
 * 1つ選ぶ。±3, ±4 は係数を倍々 (4, 8) にし候補も増やす。
 * 以前は3人・4人対局にこの処理自体が無く、設定が効いていなかった。 */
static int g_mbias[5] = { 0, 0, 0, 0, 0 }; /* 自分・CPU・ドラ・赤・ツモ */

void mjm_set_deal_bias(int self, int cpu, int dora, int aka, int tsumo)
{
    g_mbias[0] = clampi(self, -4, 4);
    g_mbias[1] = clampi(cpu, -4, 4);
    g_mbias[2] = clampi(dora, -4, 4);
    g_mbias[3] = clampi(aka, -4, 4);
    g_mbias[4] = clampi(tsumo, -4, 4);
}

static int mbias_eff(int v)
{
    static const int eff[9] = { -8, -4, -2, -1, 0, 1, 2, 4, 8 };
    return eff[clampi(v, -4, 4) + 4];
}

static int mbias_attempts(void)
{
    int m = 0, i;
    for (i = 0; i < 5; i++) {
        int a = g_mbias[i] < 0 ? -g_mbias[i] : g_mbias[i];
        if (a > m) m = a;
    }
    return m >= 4 ? 384 : m == 3 ? 128 : 48;
}

/* 手の形の良さ (対子・搭子の数)。極端な段階で同じシャンテン
 * 同士の優劣を付けるための安い近似。 */
static int mbias_shape(const int *hand)
{
    int k, n = 0;
    for (k = 0; k < 34; k++) {
        if (hand[k] >= 2) n += 2;
        if (hand[k] >= 3) n += 1;
        if (k < 27) {
            int r = k % 9;
            if (r < 8 && hand[k] && hand[k + 1]) n += 2;
            if (r < 7 && hand[k] && hand[k + 2]) n += 1;
        }
    }
    return n;
}

static double mbias_weight(int score)
{
    double w = 1.0;
    int i;
    if (score > 200) score = 200;
    if (score < -200) score = -200;
    for (i = 0; i < score; i++) w *= 1.35;
    for (i = 0; i < -score; i++) w /= 1.35;
    return w;
}

/* 候補の山に対する良さ (0.25単位)。配牌位置は start_round の
 * 配り方 (13巡 x 人数、親から順) と同じ対応で読む。 */
static int mbias_score(const MjmGame *g, const MjmTile *wall)
{
    int hand[MJM_MAX_PLAYERS][34];
    int shanten[MJM_MAX_PLAYERS] = { 0, 0, 0, 0 };
    int i, p, score = 0;
    memset(hand, 0, sizeof(hand));
    for (i = 0; i < 13; i++)
        for (p = 0; p < g->players; p++) {
            int pp = (g->dealer + p) % g->players;
            hand[pp][wall[i * g->players + p].tile]++;
        }
    for (p = 0; p < g->players; p++)
        shanten[p] = mj_shanten34(hand[p], 0);
    score += mbias_eff(g_mbias[0]) * (-shanten[0] * 2);
    if (g_mbias[0] >= 3 || g_mbias[0] <= -3)
        score += (g_mbias[0] > 0 ? 1 : -1) *
                 (mbias_shape(hand[0]) / 4);
    if (g_mbias[1]) {
        int sum = 0;
        for (p = 1; p < g->players; p++) sum += shanten[p];
        score += mbias_eff(g_mbias[1]) *
                 (-sum * 2 / (g->players - 1));
        if (g_mbias[1] >= 3 || g_mbias[1] <= -3) {
            int uk = 0;
            for (p = 1; p < g->players; p++)
                uk += mbias_shape(hand[p]);
            score += (g_mbias[1] > 0 ? 1 : -1) *
                     (uk / (g->players - 1) / 4);
        }
    }
    if (g_mbias[2]) {
        int dora_n = 0;
        for (i = 0; i < g->dora_count && i < 5; i++)
            dora_n += hand[0][sim_dora_from_indicator(g->dora_ind[i])];
        score += mbias_eff(g_mbias[2]) * (dora_n * 2);
    }
    if (g_mbias[3]) {
        int aka_n = 0, p0 = (g->players - g->dealer) % g->players;
        for (i = 0; i < 13; i++)
            if (wall[i * g->players + p0].red) aka_n++;
        score += mbias_eff(g_mbias[3]) * (aka_n * 3);
    }
    if (g_mbias[4]) {
        int useful = 0;
        int draws = (g_mbias[4] >= 3 || g_mbias[4] <= -3) ? 6 : 3;
        int first = 13 * g->players +
                    (g->players - g->dealer) % g->players;
        for (i = 0; i < draws; i++) {
            int pos = first + i * g->players;
            int c[34];
            if (pos >= g->live_end) break;
            memcpy(c, hand[0], sizeof(c));
            c[wall[pos].tile]++;
            if (mj_shanten34(c, 0) < shanten[0]) useful++;
        }
        /* 有効牌だけ見ると悪い手が選ばれるため手の良さも含める */
        if (draws > 3)
            score += mbias_eff(g_mbias[4]) *
                     (useful * 12 - shanten[0] * draws) / (2 * draws);
        else
            score += mbias_eff(g_mbias[4]) *
                     (useful * 2 - shanten[0] * 2);
    }
    return score;
}

static void apply_mdeal_bias(MjmGame *g)
{
    MjmTile best[MJM_WALL_MAX];
    int attempt, i;
    double cum = 0;
    if (!g_mbias[0] && !g_mbias[1] && !g_mbias[2] &&
        !g_mbias[3] && !g_mbias[4])
        return;
    memcpy(best, g->wall, sizeof(best));
    for (attempt = 0; attempt < mbias_attempts(); attempt++) {
        MjmTile wall[MJM_WALL_MAX];
        double w;
        memcpy(wall, g->wall, sizeof(wall));
        if (attempt > 0) {
            for (i = g->live_end - 1; i > 0; i--) {
                int j = (int)(rnd(g) % (unsigned)(i + 1));
                MjmTile t = wall[i]; wall[i] = wall[j]; wall[j] = t;
            }
        }
        w = mbias_weight(mbias_score(g, wall));
        cum += w;
        if (attempt == 0 ||
            ((rnd(g) >> 8) / 16777216.0) * cum < w)
            memcpy(best, wall, sizeof(best));
    }
    memcpy(g->wall, best, sizeof(best));
}

static void start_round(MjmGame *g, unsigned seed)
{
    int p, i, n = 0, initial_dora;
    MjmRules rules = g->rules;
    MjPoints scores[4];
    int chips[4], streak[4], dealer = g->dealer;
    int round_index = g->round_index, honba = g->honba;
    int kyoutaku = g->kyoutaku;
    for (p = 0; p < 4; p++) {
        scores[p] = g->scores[p]; chips[p] = g->shugi_chips[p];
        streak[p] = g->win_streak[p];
    }
    memset(g, 0, sizeof(*g));
    g->rules = rules;
    g->players = rules.players;
    g->dealer = dealer;
    g->round_index = round_index;
    g->honba = honba;
    g->kyoutaku = kyoutaku;
    g->rng = seed ? seed : 1;
    for (p = 0; p < 4; p++) {
        g->scores[p] = scores[p]; g->shugi_chips[p] = chips[p];
        g->win_streak[p] = streak[p]; g->riichi_index[p] = -1;
    }
    g->first_turn_kan_player = -1;
    g->drawn_tile = -1;
    g->loser = -1;
    /* 山を作る */
    for (i = 0; i < 34; i++) {
        int c;
        if (g->players == 3 && i >= 1 && i <= 7) continue; /* 萬2..8なし */
        for (c = 0; c < 4; c++) {
            g->wall[n].tile = i;
            g->wall[n].red = (i % 9 == 4 && i < 27 &&
                              c < rules.aka_per_suit &&
                              !(g->players == 3 && i < 9)) ? 1 : 0;
            n++;
        }
    }
    g->wall_total = n;
    for (i = n - 1; i > 0; i--) {
        int j = (int)(rnd(g) % (unsigned)(i + 1));
        MjmTile t = g->wall[i]; g->wall[i] = g->wall[j]; g->wall[j] = t;
    }
    g->live_end = n - 14;
    g->rinshan_pos = g->live_end;
    g->wall_pos = 0;
    initial_dora = rules.dora_display;
    if (rules.dora_growth && initial_dora > 0) {
        initial_dora += round_index;
        if (initial_dora > 4) initial_dora = 4;
    }
    reveal_dora(g, initial_dora);
    apply_mdeal_bias(g);
    for (i = 0; i < 13; i++)
        for (p = 0; p < g->players; p++) {
            MjmTile t = g->wall[g->wall_pos++];
            int pp = (dealer + p) % g->players;
            g->hand[pp][t.tile]++;
            if (t.red) g->hand_red[pp]++;
        }
    draw_tile(g, dealer, 0);
}
void mjm_setup(MjmGame *g, const MjmRules *rules, unsigned seed)
{
    int p;
    memset(g, 0, sizeof(*g));
    g->rules = *rules;
    g->rules.players = rules->players == 3 ? 3 : 4;
    g->rules.naki = clampi(rules->naki, 0, 2);
    g->rules.dora_display = clampi(rules->dora_display, 0, 2);
    g->rules.aka_per_suit = clampi(rules->aka_per_suit, 0, 2);
    g->rules.shibari = clampi(rules->shibari, 0, 4);
    g->rules.match_length = clampi(rules->match_length, 0, 3);
    g->rules.cpu_level = clampi(rules->cpu_level, 0, 4);
    g->players = g->rules.players;
    g->dealer = 0;
    for (p = 0; p < 4; p++)
        g->scores[p] = mj_points_from_ll(
            g->rules.aotenjou ? 1000000 :
            g->players == 3 ? 35000 : 25000);
    start_round(g, seed);
}
void mjm_next_round(MjmGame *g, unsigned seed)
{
    int dealer_won = (g->winner_mask & (1 << g->dealer)) != 0;
    int repeat = dealer_won ||
        (g->winner_mask == 0 && g->tenpai[g->dealer] && !g->abortive);
    if (g->winner_mask != 0)
        g->honba = dealer_won ? g->honba + 1 : 0;
    else
        g->honba++;
    if (!repeat) {
        g->dealer = next_p(g, g->dealer);
        g->round_index++;
    }
    start_round(g, seed);
}
int mjm_match_is_over(const MjmGame *g)
{
    int p, final_round, dealer_repeat;
    if (g->phase != MJM_PHASE_OVER) return 0;
    if (g->rules.match_length != LEN_ENDLESS && !g->rules.tobi_nashi)
        for (p = 0; p < g->players; p++)
            if (mj_points_cmp(g->scores[p], mj_points_from_ll(0)) < 0)
                return 1;
    if (g->rules.match_length == LEN_ONE) return 1;
    if (g->rules.match_length == LEN_ENDLESS) return 0;
    final_round = g->rules.match_length == LEN_TONPU
                      ? g->players - 1 : g->players * 2 - 1;
    if (g->round_index < final_round) return 0;
    if (g->round_index > final_round) return 1;
    dealer_repeat = (g->winner_mask & (1 << g->dealer)) != 0 ||
        (g->winner_mask == 0 && g->tenpai[g->dealer] && !g->abortive);
    if (!dealer_repeat) return 1;
    /* オーラス親連荘: 親が単独トップならあがりやめ/聴牌やめ */
    for (p = 0; p < g->players; p++)
        if (p != g->dealer &&
            mj_points_cmp(g->scores[p], g->scores[g->dealer]) >= 0)
            return 0;
    return 1;
}

/* ---------- 精算 ---------- */
static void finish_scores(MjmGame *g)
{
    int p;
    for (p = 0; p < 4; p++)
        g->score_delta[p] = mj_points_sub(g->scores[p],
                                          g->scores_before[p]);
    g->phase = MJM_PHASE_OVER;
}
static void add_score(MjmGame *g, int p, MjPoints v)
{ g->scores[p] = mj_points_add(g->scores[p], v); }
static void sub_score(MjmGame *g, int p, MjPoints v)
{ g->scores[p] = mj_points_sub(g->scores[p], v); }

static void finish_win(MjmGame *g, int is_tsumo, int from)
{
    int p, q, kyoutaku_winner = -1;
    for (p = 0; p < 4; p++) {
        g->scores_before[p] = g->scores[p];
        g->win_points[p] = mj_points_from_ll(0);
        g->kyoutaku_gained[p] = 0;
        g->shugi_gained[p] = 0;
    }
    g->honba_at_result = g->honba;
    g->kyoutaku_before = g->kyoutaku;
    g->win_by_tsumo = is_tsumo;
    g->loser = is_tsumo ? -1 : from;
    if (!is_tsumo) {
        for (q = 1; q <= g->players; q++) {
            p = (from + q) % g->players;
            if (g->winner_mask & (1 << p)) { kyoutaku_winner = p; break; }
        }
    } else {
        for (p = 0; p < g->players; p++)
            if (g->winner_mask & (1 << p)) kyoutaku_winner = p;
    }
    for (p = 0; p < g->players; p++) {
        SimResult *r;
        SimPoints *pts;
        MjPoints pay;
        int ippatsu = 0, ura = 0, aka = 0, yaku = 0;
        if (!(g->winner_mask & (1 << p))) continue;
        r = &g->results[p];
        pts = g->rules.aotenjou ? &r->aotenjou : &r->normal;
        if (is_tsumo) {
            pay = mj_points_from_ll(0);
            for (q = 0; q < g->players; q++) {
                MjPoints share;
                if (q == p) continue;
                if (p == g->dealer) share = pts->tsumo_all;
                else share = q == g->dealer ? pts->tsumo_dealer
                                            : pts->tsumo_child;
                share = mj_points_add_ll(share, 100LL * g->honba);
                sub_score(g, q, share);
                pay = mj_points_add(pay, share);
            }
        } else {
            pay = mj_points_add_ll(pts->ron, 300LL * g->honba);
            sub_score(g, from, pay);
        }
        /* 祝儀: 一発・裏ドラ・赤ドラ各1枚、役満10枚/倍 */
        {
            int i;
            for (i = 0; i < r->yaku_count; i++)
                if (strcmp(r->yaku[i].name, "一発") == 0) ippatsu = 1;
        }
        ura = r->ura_count;
        aka = r->aka_count;
        yaku = r->yakuman_count > 0 ? 10 * r->yakuman_count : 0;
        if (g->rules.shugi) {
            int chips = ippatsu + ura + aka + yaku;
            MjPoints sp = mj_points_from_ll(2000LL * chips);
            g->shugi_gained[p] = chips;
            g->shugi_chips[p] += chips;
            if (is_tsumo) {
                int payers = g->players - 1;
                MjPoints each = mj_points_from_ll(
                    payers > 0 ? 2000LL * chips / payers : 0);
                /* 割り切れない分は親 (親が和了者なら下家) が負担 */
                MjPoints paid = mj_points_from_ll(0);
                for (q = 0; q < g->players; q++) {
                    if (q == p) continue;
                    sub_score(g, q, each);
                    paid = mj_points_add(paid, each);
                }
                sub_score(g, p == g->dealer ? next_p(g, p) : g->dealer,
                          mj_points_sub(sp, paid));
            } else {
                sub_score(g, from, sp);
            }
            pay = mj_points_add(pay, sp);
        }
        add_score(g, p, pay);
        g->win_points[p] = pay;
        g->win_streak[p]++;
    }
    for (p = 0; p < g->players; p++)
        if (!(g->winner_mask & (1 << p))) g->win_streak[p] = 0;
    if (kyoutaku_winner >= 0 && g->kyoutaku > 0) {
        g->kyoutaku_gained[kyoutaku_winner] = g->kyoutaku * 1000;
        add_score(g, kyoutaku_winner,
                  mj_points_from_ll(g->kyoutaku * 1000LL));
        g->kyoutaku = 0;
    }
    set_action(g, is_tsumo ? MJM_ACT_TSUMO : MJM_ACT_RON,
               kyoutaku_winner, g->win_tile, g->win_red);
    finish_scores(g);
}
static void finish_draw(MjmGame *g, int abortive)
{
    int p, i, tenpai_n = 0, nagashi_n = 0;
    for (p = 0; p < 4; p++) {
        g->scores_before[p] = g->scores[p];
        g->win_points[p] = mj_points_from_ll(0);
        g->tenpai[p] = p < g->players &&
            mj_shanten34(g->hand[p], g->meld_count[p]) == 0;
        g->nagashi[p] = 0;
        if (g->tenpai[p]) tenpai_n++;
    }
    g->honba_at_result = g->honba;
    g->kyoutaku_before = g->kyoutaku;
    g->winner_mask = 0;
    g->win_by_tsumo = 0;
    g->loser = -1;
    g->abortive = abortive;
    if (!abortive) {
        for (p = 0; p < g->players; p++) {
            int ok = g->discard_count[p] > 0 && !g->called_from[p] &&
                     g->rules.shibari != 4 &&
                     !(p != 0 && g->rules.cpu_level == CPU_NO_TSUMO);
            for (i = 0; i < g->discard_count[p]; i++)
                if (!is_terminal_honor(g->discards[p][i].tile)) ok = 0;
            g->nagashi[p] = ok;
            if (ok) nagashi_n++;
        }
        if (nagashi_n > 0) {
            for (p = 0; p < g->players; p++) if (g->nagashi[p]) {
                /* 満貫ツモ扱い (3人はツモ損) */
                for (i = 0; i < g->players; i++) {
                    MjPoints share;
                    if (i == p) continue;
                    share = mj_points_from_ll(
                        p == g->dealer ? 4000 : i == g->dealer ? 4000 : 2000);
                    sub_score(g, i, share);
                    add_score(g, p, share);
                    g->win_points[p] = mj_points_add(g->win_points[p],
                                                     share);
                }
            }
        } else if (tenpai_n > 0 && tenpai_n < g->players) {
            int total = g->players == 3 ? 2000 : 3000;
            int each_get = total / tenpai_n;
            int each_pay = total / (g->players - tenpai_n);
            for (p = 0; p < g->players; p++) {
                if (g->tenpai[p]) add_score(g, p,
                                            mj_points_from_ll(each_get));
                else sub_score(g, p, mj_points_from_ll(each_pay));
            }
        }
    }
    set_action(g, MJM_ACT_RYUUKYOKU, -1, -1, 0);
    finish_scores(g);
}

/* ---------- 捨て牌・鳴き判断 ---------- */
static int call_options_for(const MjmGame *g, int p, int tile,
                            int chi_starts[3], int *chi_count)
{
    int opts = 0, i;
    *chi_count = 0;
    if (p == g->pending_from) return 0;
    if ((g->pending_kind & 15) == 0) {
        if (g->rules.naki == NAKI_ARI) {
            if (g->hand[p][tile] >= 2 && g->meld_count[p] < 4 &&
                !g->riichi[p]) opts |= MJM_CALL_PON;
            if (g->hand[p][tile] >= 3 && g->meld_count[p] < 4 &&
                !g->riichi[p] && mjm_wall_remaining(g) > 0)
                opts |= MJM_CALL_KAN;
            if (g->players == 4 && p == next_p(g, g->pending_from) &&
                !g->riichi[p] && g->meld_count[p] < 4 &&
                is_suited(tile)) {
                int base = tile - tile % 9, r = tile % 9;
                for (i = r - 2; i <= r; i++) {
                    if (i < 0 || i > 6) continue;
                    if ((i == r || g->hand[p][base + i] > 0) &&
                        (i + 1 == r || g->hand[p][base + i + 1] > 0) &&
                        (i + 2 == r || g->hand[p][base + i + 2] > 0)) {
                        chi_starts[(*chi_count)++] = base + i;
                        opts |= MJM_CALL_CHI;
                    }
                }
            }
        }
    }
    if (!mjm_is_furiten(g, p)) {
        SimResult r;
        if (eval_win(g, p, tile, g->pending_red, 0, g->pending_from, &r))
            opts |= MJM_CALL_RON;
    }
    return opts;
}
static void remove_called_discard(MjmGame *g)
{
    int from = g->pending_from, i;
    if ((g->pending_kind & 15) != 0 || g->discard_count[from] <= 0) return;
    g->discard_count[from]--;
    if (g->riichi_index[from] >= g->discard_count[from])
        g->riichi_index[from] = -1;
    (void)i;
    g->called_from[from] = 1;
}
static void after_call_discard_turn(MjmGame *g, int p)
{
    g->turn = p;
    g->drawn_tile = -1;
    g->drawn_rinshan = 0;
    g->phase = MJM_PHASE_DISCARD;
}
static void execute_pon_chi(MjmGame *g, int p, int action, int chi_start)
{
    MjmMeld *m = &g->melds[p][g->meld_count[p]];
    int tile = g->pending_tile;
    memset(m, 0, sizeof(*m));
    m->from = g->pending_from;
    m->called_tile = tile;
    m->called_red = g->pending_red;
    if (action == MJM_CALL_PON) {
        int use_red = 0;
        m->kind = SIM_MELD_PON; m->tile = tile;
        /* 赤5は手牌に残す方を優先し、必要な時だけ使う */
        if (tile % 9 == 4 && tile < 27 && g->hand_red[p] > 0 &&
            g->hand[p][tile] == 2)
            use_red = g->hand_red[p] > 2 ? 2 : g->hand_red[p];
        g->hand[p][tile] -= 2;
        g->hand_red[p] -= use_red;
        m->red_count = use_red + g->pending_red;
        g->forbidden_mask = 1ULL << tile;
        set_action(g, MJM_ACT_PON, p, tile, g->pending_red);
    } else {
        int i, use_red = 0;
        m->kind = SIM_MELD_CHI; m->tile = chi_start;
        for (i = 0; i < 3; i++) {
            int t = chi_start + i;
            if (t == tile) continue;
            g->hand[p][t]--;
            if (t % 9 == 4 && t < 27 && g->hand_red[p] > 0 &&
                g->hand[p][t] == 0) {
                use_red++; g->hand_red[p]--;
            }
        }
        m->red_count = use_red + g->pending_red;
        g->forbidden_mask = 1ULL << tile;
        if (tile == chi_start && tile % 9 <= 5)
            g->forbidden_mask |= 1ULL << (tile + 3);
        if (tile == chi_start + 2 && tile % 9 >= 3)
            g->forbidden_mask |= 1ULL << (tile - 3);
        set_action(g, MJM_ACT_CHI, p, tile, g->pending_red);
    }
    g->meld_count[p]++;
    g->any_call = 1;
    for (tile = 0; tile < 4; tile++) g->ippatsu[tile] = 0;
    remove_called_discard(g);
    after_call_discard_turn(g, p);
}
static void execute_open_kan(MjmGame *g, int p)
{
    MjmMeld *m = &g->melds[p][g->meld_count[p]];
    int tile = g->pending_tile, use_red = 0;
    memset(m, 0, sizeof(*m));
    m->kind = SIM_MELD_KAN_OPEN; m->tile = tile;
    m->from = g->pending_from; m->called_tile = tile;
    m->called_red = g->pending_red;
    if (tile % 9 == 4 && tile < 27) {
        use_red = g->hand_red[p];
        if (use_red > 3) use_red = 3;
        g->hand_red[p] -= use_red;
    }
    g->hand[p][tile] -= 3;
    m->red_count = use_red + g->pending_red;
    g->meld_count[p]++;
    g->any_call = 1;
    g->kan_total++;
    g->consecutive_kan[p]++;
    if (g->discard_count[p] == 0 && g->first_turn_kan_player < 0)
        g->first_turn_kan_player = p;
    for (tile = 0; tile < 4; tile++) g->ippatsu[tile] = 0;
    remove_called_discard(g);
    g->pending_kan_dora++;   /* 大明槓は後乗り */
    set_action(g, MJM_ACT_KAN, p, g->pending_tile, g->pending_red);
    draw_tile(g, p, 1);
}
static int cpu_wants_call(const MjmGame *g, int p, int action,
                          int chi_start)
{
    int counts[34], before, after, tile = g->pending_tile;
    if (action == MJM_CALL_RON)
        return g->rules.cpu_level != CPU_NO_TSUMO;
    if (g->rules.cpu_level == CPU_BEGINNER) return action != MJM_CALL_KAN;
    /* オープンリーチ相手には鳴かない (鳴いた後の捨て牌で
       役満払いの放銃になり得るため、普通以上は降りる) */
    if (!g->riichi[p] && any_open_riichi_opp(g, p)) return 0;
    memcpy(counts, g->hand[p], sizeof(counts));
    before = mj_shanten34(counts, g->meld_count[p]);
    if (action == MJM_CALL_PON) {
        counts[tile] -= 2;
        /* 役牌ポンは積極的に */
        if (tile >= 31 || tile == 27 + mjm_round_wind(g) ||
            tile == 27 + mjm_seat_wind(g, p)) return 1;
    } else if (action == MJM_CALL_CHI) {
        int i;
        for (i = 0; i < 3; i++)
            if (chi_start + i != tile) counts[chi_start + i]--;
    } else if (action == MJM_CALL_KAN) {
        return before <= 1;
    } else return 0;
    after = mj_shanten34(counts, g->meld_count[p] + 1);
    {
        int atk, def, rd, nk;
        gacha_cpu_persona(p, &atk, &def, &rd, &nk);
        /* 鳴きが低いキャラは遠い手では鳴かず、高いキャラは
           シャンテン維持でも鳴く */
        if (after < before) return !(nk < 35 && after > 0 && before > 1);
        if (after == before && nk >= 80 && before <= 1) return 1;
    }
    return after == before && before == 0 &&
           (g->rules.cpu_level >= CPU_ADVANCED &&
             g->rules.cpu_level != CPU_NO_TSUMO);
}
/* 判断待ちの内部状態は pending_* と静的でなく game 内の
 * call_* を使う。stage は pending_kind の上位ビットに持つ。 */
#define STAGE(g) ((g)->pending_kind >> 4)
#define PKIND(g) ((g)->pending_kind & 15)
static void resolve_calls(MjmGame *g);
static void advance_after_discard(MjmGame *g)
{
    int from = g->pending_from, p, riichi_n = 0;
    /* 四家リーチ・四風連打・四槓流局 */
    for (p = 0; p < g->players; p++) if (g->riichi[p]) riichi_n++;
    if (g->players == 4 && riichi_n == 4) { finish_draw(g, 1); return; }
    if (g->players == 4 && g->discard_count[0] == 1 &&
        g->discard_count[1] == 1 && g->discard_count[2] == 1 &&
        g->discard_count[3] == 1 && !g->any_call) {
        int t = g->discards[0][0].tile;
        if (t >= 27 && t <= 30 &&
            g->discards[1][0].tile == t && g->discards[2][0].tile == t &&
            g->discards[3][0].tile == t) { finish_draw(g, 1); return; }
    }
    if (g->kan_total >= 4) {
        int owners = 0;
        for (p = 0; p < g->players; p++) {
            int i, has = 0;
            for (i = 0; i < g->meld_count[p]; i++)
                if (g->melds[p][i].kind == SIM_MELD_KAN_OPEN ||
                    g->melds[p][i].kind == SIM_MELD_KAN_CLOSED) has = 1;
            owners += has;
        }
        if (owners >= 2) { finish_draw(g, 1); return; }
    }
    if (mjm_wall_remaining(g) <= 0) { finish_draw(g, 0); return; }
    p = next_p(g, from);
    g->furiten_same[p] = 0;
    draw_tile(g, p, 0);
}
static void resolve_calls(MjmGame *g)
{
    int stage = STAGE(g), kind = PKIND(g);
    int order[4], i, p;
    for (i = 0; i < g->players; i++)
        order[i] = (g->pending_from + 1 + i) % g->players;
    if (stage == 0) {   /* ロン (複数可) */
        int winners = 0;
        for (i = 0; i < g->players; i++) {
            int chi[3], cc, opts;
            p = order[i];
            if (p == g->pending_from) continue;
            if (g->winner_mask & (1 << p)) { winners++; continue; }
            opts = call_options_for(g, p, g->pending_tile, chi, &cc);
            if (!(opts & MJM_CALL_RON)) continue;
            if (p == 0) {
                g->phase = MJM_PHASE_CALL;
                g->call_candidate = 0;
                g->call_options = MJM_CALL_RON;
                g->chi_count = 0;
                return;
            }
            if (g->rules.cpu_level == CPU_NO_TSUMO) continue;
            if (eval_win(g, p, g->pending_tile, g->pending_red, 0,
                         g->pending_from, &g->results[p])) {
                g->winner_mask |= 1 << p;
                winners++;
            }
        }
        if (winners > 0) {
            g->win_tile = g->pending_tile;
            g->win_red = g->pending_red;
            finish_win(g, 0, g->pending_from);
            return;
        }
        if (kind == 1) {   /* 加槓成立: 嶺上ツモ */
            g->pending_kan_dora++;
            draw_tile(g, g->pending_from, 1);
            return;
        }
        if (kind == 2) {   /* 北抜き成立: 嶺上ツモ */
            draw_tile(g, g->pending_from, 1);
            return;
        }
        g->pending_kind = 1 << 4;
        stage = 1;
    }
    if (stage == 1) {   /* ポン・大明槓 */
        for (i = 0; i < g->players; i++) {
            int chi[3], cc, opts;
            p = order[i];
            if (p == g->pending_from) continue;
            opts = call_options_for(g, p, g->pending_tile, chi, &cc) &
                   (MJM_CALL_PON | MJM_CALL_KAN);
            if (!opts) continue;
            if (p == 0) {
                g->phase = MJM_PHASE_CALL;
                g->call_candidate = 0;
                g->call_options = opts;
                g->chi_count = 0;
                return;
            }
            if ((opts & MJM_CALL_KAN) &&
                cpu_wants_call(g, p, MJM_CALL_KAN, -1)) {
                execute_open_kan(g, p); return;
            }
            if ((opts & MJM_CALL_PON) &&
                cpu_wants_call(g, p, MJM_CALL_PON, -1)) {
                execute_pon_chi(g, p, MJM_CALL_PON, -1); return;
            }
        }
        g->pending_kind = 2 << 4;
        stage = 2;
    }
    if (stage == 2) {   /* チー (下家のみ) */
        int chi[3], cc, opts;
        p = next_p(g, g->pending_from);
        opts = call_options_for(g, p, g->pending_tile, chi, &cc);
        if (opts & MJM_CALL_CHI) {
            if (p == 0) {
                g->phase = MJM_PHASE_CALL;
                g->call_candidate = 0;
                g->call_options = MJM_CALL_CHI;
                g->chi_count = cc;
                for (i = 0; i < cc; i++) g->chi_starts[i] = chi[i];
                return;
            }
            for (i = 0; i < cc; i++)
                if (cpu_wants_call(g, p, MJM_CALL_CHI, chi[i])) {
                    execute_pon_chi(g, p, MJM_CALL_CHI, chi[i]);
                    return;
                }
        }
    }
    advance_after_discard(g);
}
int mjm_do_call(MjmGame *g, int action, int chi_start)
{
    int stage;
    if (g->phase != MJM_PHASE_CALL || g->call_candidate != 0) return 0;
    stage = STAGE(g);
    if (action == MJM_CALL_RON && stage == 0) {
        if (!eval_win(g, 0, g->pending_tile, g->pending_red, 0,
                      g->pending_from, &g->results[0])) return 0;
        g->winner_mask |= 1;
        /* 他のCPUロンも集めるため、本人を済みにして再開する。
         * winner_mask に入っているので resolve は素通りする。 */
        resolve_calls(g);
        return 1;
    }
    if (action == 0) {
        if (stage == 0) {
            /* ロン見逃し */
            if (g->riichi[0]) g->furiten_riichi[0] = 1;
            else g->furiten_same[0] = 1;
            /* 本人を候補から外す印として winner_mask の上位を使う */
            g->winner_mask |= 1 << 8;
            /* resolve が本人で止まらないよう一時的に候補判定を
             * 避ける: call_options を消し、stageを進める前に
             * CPUロンを集める。 */
            {
                int order[4], i, winners = 0;
                for (i = 0; i < g->players; i++)
                    order[i] = (g->pending_from + 1 + i) % g->players;
                for (i = 0; i < g->players; i++) {
                    int pp = order[i], chi[3], cc, opts;
                    if (pp == 0 || pp == g->pending_from) continue;
                    opts = call_options_for(g, pp, g->pending_tile,
                                            chi, &cc);
                    if ((opts & MJM_CALL_RON) &&
                        g->rules.cpu_level != CPU_NO_TSUMO &&
                        eval_win(g, pp, g->pending_tile, g->pending_red,
                                 0, g->pending_from, &g->results[pp])) {
                        g->winner_mask |= 1 << pp;
                        winners++;
                    }
                }
                g->winner_mask &= ~(1 << 8);
                if (winners > 0) {
                    g->win_tile = g->pending_tile;
                    g->win_red = g->pending_red;
                    finish_win(g, 0, g->pending_from);
                    return 1;
                }
            }
            if (PKIND(g) == 1) {
                g->pending_kan_dora++;
                draw_tile(g, g->pending_from, 1);
                return 1;
            }
            if (PKIND(g) == 2) {
                draw_tile(g, g->pending_from, 1);
                return 1;
            }
            g->pending_kind = 1 << 4;
            resolve_calls(g);
            return 1;
        }
        g->pending_kind = (stage + 1) << 4;
        resolve_calls(g);
        return 1;
    }
    if (action == MJM_CALL_PON && stage == 1) {
        execute_pon_chi(g, 0, MJM_CALL_PON, -1); return 1;
    }
    if (action == MJM_CALL_KAN && stage == 1) {
        execute_open_kan(g, 0); return 1;
    }
    if (action == MJM_CALL_CHI && stage == 2) {
        execute_pon_chi(g, 0, MJM_CALL_CHI, chi_start); return 1;
    }
    return 0;
}

/* ---------- 自分の手番 ---------- */
static int remove_from_hand(MjmGame *g, int p, int tile, int *red_out)
{
    int red = 0;
    if (g->hand[p][tile] <= 0) return 0;
    /* 赤5は温存し、最後の1枚の時だけ赤を切る */
    if (tile % 9 == 4 && tile < 27 && g->hand_red[p] > 0 &&
        g->hand[p][tile] <= g->hand_red[p]) {
        red = 1;
        g->hand_red[p]--;
    }
    g->hand[p][tile]--;
    if (red_out) *red_out = red;
    return 1;
}
static int do_discard_internal(MjmGame *g, int p, int tile, int riichi_decl)
{
    int red = 0;
    if (g->phase != MJM_PHASE_DISCARD || g->turn != p) return 0;
    if (g->hand[p][tile] <= 0) return 0;
    if (g->forbidden_mask & (1ULL << tile)) return 0;
    if (g->riichi[p] && !riichi_decl && tile != g->drawn_tile) return 0;
    if (!remove_from_hand(g, p, tile, &red)) return 0;
    if (g->discard_count[p] < MJM_MAX_DISCARDS) {
        g->discards[p][g->discard_count[p]].tile = tile;
        g->discards[p][g->discard_count[p]].red = red;
        if (riichi_decl) g->riichi_index[p] = g->discard_count[p];
        g->discard_count[p]++;
    }
    g->discarded_mask[p] |= 1ULL << tile;
    g->discard_after_kan = g->drawn_rinshan;
    g->drawn_tile = -1;
    g->drawn_rinshan = 0;
    g->forbidden_mask = 0;
    if (!riichi_decl) g->ippatsu[p] = 0;
    /* 後乗りカンドラをめくる */
    while (g->pending_kan_dora > 0 && g->dora_count < 5) {
        reveal_dora(g, g->dora_count + 1);
        g->pending_kan_dora--;
    }
    g->pending_kan_dora = 0;
    g->pending_tile = tile;
    g->pending_red = red;
    g->pending_from = p;
    g->pending_kind = 0;
    g->winner_mask = 0;
    set_action(g, riichi_decl ? MJM_ACT_RIICHI : MJM_ACT_DISCARD,
               p, tile, red);
    resolve_calls(g);
    return 1;
}
int mjm_discard(MjmGame *g, int tile)
{ return do_discard_internal(g, g->turn, tile, 0); }

int mjm_riichi_discards(const MjmGame *g, int out[34])
{
    int p = g->turn, i, n = 0;
    for (i = 0; i < 34; i++) out[i] = 0;
    if (g->phase != MJM_PHASE_DISCARD || g->riichi[p] ||
        !mjm_is_menzen(g, p) || g->drawn_tile < 0) return 0;
    if (mj_points_cmp(g->scores[p], mj_points_from_ll(1000)) < 0 &&
        !g->rules.aotenjou) return 0;
    if (mjm_wall_remaining(g) < g->players) return 0;
    for (i = 0; i < 34; i++) {
        int counts[34];
        if (g->hand[p][i] <= 0) continue;
        memcpy(counts, g->hand[p], sizeof(counts));
        counts[i]--;
        if (mj_shanten34(counts, g->meld_count[p]) == 0) {
            out[i] = 1; n++;
        }
    }
    return n;
}
int mjm_can_riichi(const MjmGame *g)
{
    int out[34];
    return mjm_riichi_discards(g, out) > 0;
}
int mjm_declare_riichi(MjmGame *g, int tile, int open_riichi)
{
    int out[34], p = g->turn;
    if (!mjm_riichi_discards(g, out) || !out[tile]) return 0;
    g->scores[p] = mj_points_add_ll(g->scores[p], -1000);
    g->kyoutaku++;
    g->riichi[p] = 1;
    g->open_riichi[p] = open_riichi &&
        (g->rules.local_yaku_mask & MJ_LOCAL_OPEN_RIICHI);
    g->double_riichi[p] = g->discard_count[p] == 0 && !g->any_call;
    g->ippatsu[p] = 1;
    return do_discard_internal(g, p, tile, 1);
}
int mjm_do_tsumo(MjmGame *g)
{
    if (!mjm_can_tsumo(g, &g->results[g->turn])) return 0;
    g->winner_mask = 1 << g->turn;
    g->win_tile = g->drawn_tile;
    g->win_red = g->drawn_red;
    finish_win(g, 1, -1);
    return 1;
}
int mjm_kan_options(const MjmGame *g, int out[34])
{
    int p = g->turn, i, n = 0;
    for (i = 0; i < 34; i++) out[i] = 0;
    if (g->phase != MJM_PHASE_DISCARD || g->drawn_tile < 0) return 0;
    if (g->rules.naki == NAKI_NASHI) return 0;
    if (mjm_wall_remaining(g) <= 0 || g->kan_total >= 4) return 0;
    for (i = 0; i < 34; i++) {
        int j, added = 0;
        if (g->hand[p][i] >= 4) {
            if (g->riichi[p]) {
                /* リーチ後の暗槓は待ちが変わらない場合のみ */
                int waits_before[34], counts[34], waits_after[34];
                int ok = 1;
                if (mjm_hand_total(g, p) != 14 - 3 * g->meld_count[p])
                    continue;
                {
                    int c2[34];
                    memcpy(c2, g->hand[p], sizeof(c2));
                    c2[g->drawn_tile]--;
                    waits_of(g, p, waits_before);
                    /* waits_of は13枚前提でないため、直接比較する */
                    (void)c2;
                }
                memcpy(counts, g->hand[p], sizeof(counts));
                counts[i] -= 4;
                for (j = 0; j < 34; j++) {
                    int c3[34];
                    memcpy(c3, counts, sizeof(c3));
                    if (c3[j] < 4) {
                        c3[j]++;
                        waits_after[j] =
                            mj_shanten34(c3, g->meld_count[p] + 1) == -1;
                    } else waits_after[j] = 0;
                }
                /* 待ち集合が同じか (ツモ牌を除いた形で比較) */
                {
                    int base[34];
                    memcpy(base, g->hand[p], sizeof(base));
                    base[g->drawn_tile]--;
                    for (j = 0; j < 34; j++) {
                        int c3[34], w;
                        memcpy(c3, base, sizeof(c3));
                        if (c3[j] >= 4) { w = 0; }
                        else {
                            c3[j]++;
                            w = mj_shanten34(c3, g->meld_count[p]) == -1;
                        }
                        if (w != waits_after[j]) ok = 0;
                    }
                }
                if (!ok) continue;
            }
            out[i] = 1; n++;
            continue;
        }
        if (g->rules.naki != NAKI_ARI || g->riichi[p]) continue;
        for (j = 0; j < g->meld_count[p]; j++)
            if (g->melds[p][j].kind == SIM_MELD_PON &&
                g->melds[p][j].tile == i && g->hand[p][i] >= 1)
                added = 1;
        if (added) { out[i] = 1; n++; }
    }
    return n;
}
int mjm_do_kan(MjmGame *g, int tile)
{
    int opts[34], p = g->turn, i;
    if (!mjm_kan_options(g, opts) || !opts[tile]) return 0;
    if (g->hand[p][tile] >= 4) {
        MjmMeld *m = &g->melds[p][g->meld_count[p]];
        int use_red = 0;
        memset(m, 0, sizeof(*m));
        m->kind = SIM_MELD_KAN_CLOSED; m->tile = tile; m->from = -1;
        m->called_tile = tile;
        if (tile % 9 == 4 && tile < 27) {
            use_red = g->hand_red[p];
            if (use_red > 4) use_red = 4;
            g->hand_red[p] -= use_red;
        }
        m->red_count = use_red;
        g->hand[p][tile] -= 4;
        g->meld_count[p]++;
        g->any_call = 1;
        g->kan_total++;
        g->consecutive_kan[p]++;
        if (g->discard_count[p] == 0 && g->first_turn_kan_player < 0)
            g->first_turn_kan_player = p;
        for (i = 0; i < 4; i++) g->ippatsu[i] = 0;
        if (g->rules.dora_display > 0 && g->dora_count < 5)
            reveal_dora(g, g->dora_count + 1);   /* 暗槓は即乗り */
        set_action(g, MJM_ACT_KAN, p, tile, 0);
        draw_tile(g, p, 1);
        return 1;
    }
    /* 加槓: 槍槓ロン判断を挟む */
    for (i = 0; i < g->meld_count[p]; i++) {
        MjmMeld *m = &g->melds[p][i];
        int red = 0;
        if (m->kind != SIM_MELD_PON || m->tile != tile) continue;
        remove_from_hand(g, p, tile, &red);
        m->kind = SIM_MELD_KAN_OPEN;
        m->added_kan = 1;
        m->red_count += red;
        g->any_call = 1;
        g->kan_total++;
        g->consecutive_kan[p]++;
        if (g->discard_count[p] == 0 && g->first_turn_kan_player < 0)
            g->first_turn_kan_player = p;
        for (i = 0; i < 4; i++) g->ippatsu[i] = 0;
        g->pending_tile = tile;
        g->pending_red = red;
        g->pending_from = p;
        g->pending_kind = 1;
        g->winner_mask = 0;
        set_action(g, MJM_ACT_KAN, p, tile, red);
        resolve_calls(g);
        return 1;
    }
    return 0;
}
int mjm_can_kita(const MjmGame *g)
{
    int p = g->turn;
    if (g->players != 3 || !g->rules.kita ||
        g->phase != MJM_PHASE_DISCARD ||
        g->hand[p][30] <= 0 || mjm_wall_remaining(g) <= 0)
        return 0;
    /* ツモ後だけでなく、ポン等の鳴き直後 (drawn_tile なし) でも
     * 自分の捨て牌番なら抜ける。手牌枚数が捨て牌番の形であること。 */
    if (mjm_hand_total(g, p) != 14 - 3 * g->meld_count[p])
        return 0;
    /* リーチ後はツモった北だけ抜ける (手牌の北は抜けない) */
    if (g->riichi[p] && g->drawn_tile != 30)
        return 0;
    return 1;
}
int mjm_do_kita(MjmGame *g)
{
    int p = g->turn, i;
    if (!mjm_can_kita(g)) return 0;
    g->hand[p][30]--;
    g->kita_count[p]++;
    g->any_call = 1;
    for (i = 0; i < 4; i++) g->ippatsu[i] = 0;
    g->pending_tile = 30;
    g->pending_red = 0;
    g->pending_from = p;
    g->pending_kind = 2;
    g->winner_mask = 0;
    set_action(g, MJM_ACT_KITA, p, 30, 0);
    resolve_calls(g);
    return 1;
}

/* ---------- CPU / アシスト ---------- */
static int danger_of(const MjmGame *g, int p, int tile)
{
    int q, danger = 0;
    for (q = 0; q < g->players; q++) {
        int i, genbutsu = 0;
        if (q == p || !g->riichi[q]) continue;
        if (g->discarded_mask[q] & (1ULL << tile)) genbutsu = 1;
        if (genbutsu) continue;
        /* オープンリーチは手牌公開で待ちが確定している。
           待ち牌だけが危険で、待ちでない牌は安全 (推測しない) */
        if (g->open_riichi[q]) {
            if (open_riichi_wait(g, p, tile)) danger += 100;
            continue;
        }
        if (tile >= 27) {
            int seen = mjm_visible_count(g, p, tile);
            danger += seen >= 3 ? 2 : seen == 2 ? 8 : 20;
        } else {
            int r = tile % 9, suji = 0;
            int base = tile - r;
            if (r <= 5 && (g->discarded_mask[q] & (1ULL << (tile + 3))))
                suji = 1;
            if (r >= 3 && (g->discarded_mask[q] & (1ULL << (tile - 3))))
                suji = 1;
            (void)base;
            danger += suji ? 10 : (r == 0 || r == 8) ? 18 : 30;
        }
        for (i = 0; i < g->discard_count[q]; i++) (void)i;
    }
    return danger;
}
static int ukeire_of(const MjmGame *g, int p, const int counts[34],
                     int meld_count)
{
    int i, sh = mj_shanten34(counts, meld_count), total = 0;
    int c[34];
    memcpy(c, counts, sizeof(c));
    for (i = 0; i < 34; i++) {
        if (c[i] >= 4) continue;
        if (g->players == 3 && i >= 1 && i <= 7) continue;
        c[i]++;
        if (mj_shanten34(c, meld_count) < sh) {
            int rem = 4 - mjm_visible_count(g, p, i);
            if (rem > 0) total += rem;
        }
        c[i]--;
    }
    return total;
}
int mjm_cpu_discard_choice(const MjmGame *g, int p)
{
    int i, best = -1;
    long best_score = -100000000L;
    int any_riichi = 0, q;
    /* 普通以上・自分がリーチしていない時は、オープンリーチの
       待ち牌を絶対に切らない (安全牌が1枚でもあれば)。
       入門は降りないので従来どおり振り込むことがある。 */
    int avoid_open_wait = g->rules.cpu_level != CPU_BEGINNER &&
                          !g->riichi[p] && any_open_riichi_opp(g, p);
    int has_safe = 0;
    for (q = 0; q < g->players; q++)
        if (q != p && g->riichi[q]) any_riichi = 1;
    if (avoid_open_wait)
        for (i = 0; i < 34; i++) {
            if (g->hand[p][i] <= 0) continue;
            if (g->forbidden_mask & (1ULL << i)) continue;
            if (!open_riichi_wait(g, p, i)) has_safe = 1;
        }
    for (i = 0; i < 34; i++) {
        int counts[34], sh, uk, danger, dora_keep;
        long score;
        if (g->hand[p][i] <= 0) continue;
        if (g->forbidden_mask & (1ULL << i)) continue;
        if (g->riichi[p] && i != g->drawn_tile) continue;
        if (avoid_open_wait && has_safe && open_riichi_wait(g, p, i))
            continue;
        memcpy(counts, g->hand[p], sizeof(counts));
        counts[i]--;
        sh = mj_shanten34(counts, g->meld_count[p]);
        uk = g->rules.cpu_level == CPU_BEGINNER ? 0
             : ukeire_of(g, p, counts, g->meld_count[p]);
        danger = danger_of(g, p, i);
        dora_keep = 0;
        {
            int d;
            for (d = 0; d < g->dora_count; d++)
                if (sim_dora_from_indicator(g->dora_ind[d]) == i)
                    dora_keep++;
            if (i == 30) dora_keep += g->players == 3 && g->rules.kita;
        }
        score = -10000L * sh + 10L * uk;
        if ((g->rules.cpu_level >= CPU_ADVANCED &&
             g->rules.cpu_level != CPU_NO_TSUMO))
            score -= 25L * dora_keep;
        if (any_riichi && g->rules.cpu_level != CPU_BEGINNER) {
            int weight = sh >= 2 ? 60 : sh == 1 ? 25 : 8;
            int atk, def, rd, nk, pct;
            if (g->rules.cpu_level == CPU_ONI) weight *= 2;
            /* CPUキャラの性格: 守り・読みが高いほど危険牌を避け、
               攻めが高いほど押す (既定50で従来どおり) */
            gacha_cpu_persona(p, &atk, &def, &rd, &nk);
            pct = 75 + def / 2 + rd / 2 - atk / 2;
            if (pct < 20) pct = 20;
            score -= (long)danger * weight * pct / 100;
        }
        /* 端牌・字牌の孤立を少し優先して切る */
        if (g->hand[p][i] == 1 && is_terminal_honor(i)) score += 3;
        if (score > best_score) { best_score = score; best = i; }
    }
    return best;
}
int mjm_assist_discard(const MjmGame *g, int *shanten, int *ukeire,
                       int *danger)
{
    int p = 0, tile = mjm_cpu_discard_choice(g, p), counts[34];
    if (tile < 0) return -1;
    memcpy(counts, g->hand[p], sizeof(counts));
    counts[tile]--;
    if (shanten) *shanten = mj_shanten34(counts, g->meld_count[p]);
    if (ukeire) *ukeire = ukeire_of(g, p, counts, g->meld_count[p]);
    if (danger) *danger = danger_of(g, p, tile);
    return tile;
}
int mjm_cpu_step(MjmGame *g)
{
    int p = g->turn, tile;
    if (g->phase != MJM_PHASE_DISCARD || p == 0) return MJM_ACT_NONE;
    if (g->rules.cpu_level != CPU_NO_TSUMO &&
        mjm_can_tsumo(g, NULL)) {
        mjm_do_tsumo(g);
        return MJM_ACT_TSUMO;
    }
    /* 普通以上はオープンリーチ相手に北抜き・カン・リーチ宣言を
       しない (北が待ちなら北抜き自体が放銃、カンは槍槓と
       嶺上ツモ後の放銃、宣言牌の放銃を避ける) */
    {
        int vs_open = g->rules.cpu_level != CPU_BEGINNER &&
                      !g->riichi[p] && any_open_riichi_opp(g, p);
        if (mjm_can_kita(g) &&
            !(vs_open && open_riichi_wait(g, p, 30))) {
            mjm_do_kita(g);
            return MJM_ACT_KITA;
        }
        if (vs_open) {
            tile = mjm_cpu_discard_choice(g, p);
            if (tile < 0) tile = g->drawn_tile;
            if (tile >= 0) mjm_discard(g, tile);
            return MJM_ACT_DISCARD;
        }
    }
    {
        int opts[34];
        if (mjm_kan_options(g, opts)) {
            int i;
            for (i = 0; i < 34; i++) if (opts[i]) {
                if (g->rules.cpu_level == CPU_BEGINNER ||
                    mj_shanten34(g->hand[p], g->meld_count[p]) <= 1) {
                    mjm_do_kan(g, i);
                    return MJM_ACT_KAN;
                }
            }
        }
    }
    if (!g->riichi[p] && mjm_can_riichi(g)) {
        int out[34], best = -1, best_uk = -1, i;
        mjm_riichi_discards(g, out);
        for (i = 0; i < 34; i++) if (out[i]) {
            int counts[34], uk;
            memcpy(counts, g->hand[p], sizeof(counts));
            counts[i]--;
            uk = ukeire_of(g, p, counts, g->meld_count[p]);
            if (uk > best_uk) { best_uk = uk; best = i; }
        }
        if (best >= 0 &&
            !(g->rules.cpu_level == CPU_BEGINNER && best_uk <= 2)) {
            mjm_declare_riichi(g, best, 0);
            return MJM_ACT_RIICHI;
        }
    }
    tile = mjm_cpu_discard_choice(g, p);
    if (tile < 0) tile = g->drawn_tile;
    if (tile >= 0) mjm_discard(g, tile);
    return MJM_ACT_DISCARD;
}
