/*
 * mahjong.c - 3DS麻雀 ロジック核 v0 実装 (C99)
 * 仕様は mahjong.h と SPEC.md を参照。
 */
#include "mahjong.h"

int mj_tile_total(const int counts[MJ_RANKS])
{
    int i, s = 0;
    for (i = 0; i < MJ_RANKS; i++) s += counts[i];
    return s;
}

const char *mj_suit_name(MjSuit suit)
{
    switch (suit) {
    case MJ_SUIT_MAN: return "man";
    case MJ_SUIT_PIN: return "pin";
    case MJ_SUIT_SOU: return "sou";
    }
    return "?";
}

/* ------------------------------------------------------------------ */
/* シャンテン計算                                                      */
/* ------------------------------------------------------------------ */

static int st_max_groups;   /* 完成させたい面子の数 = 4 - meld_count */
static int st_best;         /* 2*mentsu + taatsu + pair の最大値 */

static void shanten_dfs(int counts[MJ_RANKS], int mentsu, int taatsu, int pair,
                        int tiles_left)
{
    int i;
    /* 枝刈り: 残り牌が全部理想的に化けても現在の最良を超えられない枝は切る。
       残り牌の価値の上限は 面子(3枚で2) + 端数の搭子/雀頭(2枚で1)。 */
    {
        int bound = (tiles_left / 3) * 2 + ((tiles_left % 3) == 2 ? 1 : 0);
        if (2 * mentsu + taatsu + pair + bound <= st_best) return;
    }
    for (i = 0; i < MJ_RANKS; i++) {
        if (counts[i] > 0) break;
    }
    if (i == MJ_RANKS) {
        int t = taatsu;
        int v;
        if (mentsu + t > st_max_groups) t = st_max_groups - mentsu;
        if (t < 0) t = 0;
        v = 2 * mentsu + t + pair;
        if (v > st_best) st_best = v;
        return;
    }
    /* 刻子 */
    if (mentsu < st_max_groups && counts[i] >= 3) {
        counts[i] -= 3;
        shanten_dfs(counts, mentsu + 1, taatsu, pair, tiles_left - 3);
        counts[i] += 3;
    }
    /* 順子 */
    if (mentsu < st_max_groups && i <= 6 && counts[i + 1] > 0 && counts[i + 2] > 0) {
        counts[i]--; counts[i + 1]--; counts[i + 2]--;
        shanten_dfs(counts, mentsu + 1, taatsu, pair, tiles_left - 3);
        counts[i]++; counts[i + 1]++; counts[i + 2]++;
    }
    /* 雀頭 */
    if (!pair && counts[i] >= 2) {
        counts[i] -= 2;
        shanten_dfs(counts, mentsu, taatsu, 1, tiles_left - 2);
        counts[i] += 2;
    }
    /* 搭子 (面子+搭子が上限未満のときだけ意味がある) */
    if (mentsu + taatsu < st_max_groups) {
        if (counts[i] >= 2) {           /* 対子搭子 */
            counts[i] -= 2;
            shanten_dfs(counts, mentsu, taatsu + 1, pair, tiles_left - 2);
            counts[i] += 2;
        }
        if (i <= 7 && counts[i + 1] > 0) {  /* 両面/辺張搭子 */
            counts[i]--; counts[i + 1]--;
            shanten_dfs(counts, mentsu, taatsu + 1, pair, tiles_left - 2);
            counts[i]++; counts[i + 1]++;
        }
        if (i <= 6 && counts[i + 2] > 0) {  /* 嵌張搭子 */
            counts[i]--; counts[i + 2]--;
            shanten_dfs(counts, mentsu, taatsu + 1, pair, tiles_left - 2);
            counts[i]++; counts[i + 2]++;
        }
    }
    /* 孤立牌として捨てる */
    counts[i]--;
    shanten_dfs(counts, mentsu, taatsu, pair, tiles_left - 1);
    counts[i]++;
}

int mj_shanten_normal(const int counts_in[MJ_RANKS], int meld_count)
{
    int counts[MJ_RANKS];
    int i;
    for (i = 0; i < MJ_RANKS; i++) counts[i] = counts_in[i];
    st_max_groups = 4 - meld_count;
    st_best = 0;
    shanten_dfs(counts, 0, 0, 0, mj_tile_total(counts));
    /* 完成形: 2*(4-meld) + meld由来の分を合わせて 8 - best - 2*meld_count ではなく、
       meld 面子は既に 2*meld_count 分の価値を持つので:
       shanten = 8 - (2*meld_count + st_best) */
    return 8 - (2 * meld_count + st_best);
}

int mj_shanten_chiitoi(const int counts[MJ_RANKS])
{
    int i, pairs = 0, types = 0, shanten;
    for (i = 0; i < MJ_RANKS; i++) {
        if (counts[i] > 0) types++;
        if (counts[i] >= 2) pairs++;
    }
    shanten = 6 - pairs;
    if (types < 7) shanten += 7 - types;
    return shanten;
}

int mj_shanten(const int counts[MJ_RANKS], int meld_count)
{
    int s = mj_shanten_normal(counts, meld_count);
    if (meld_count == 0) {
        int c = mj_shanten_chiitoi(counts);
        if (c < s) s = c;
    }
    return s;
}

/* ------------------------------------------------------------------ */
/* 和了判定                                                            */
/* ------------------------------------------------------------------ */

/* counts の残りを面子だけで分解できるか (枚数チェックは呼び出し側) */
static int decompose_all(int counts[MJ_RANKS])
{
    int i;
    for (i = 0; i < MJ_RANKS; i++) {
        if (counts[i] > 0) break;
    }
    if (i == MJ_RANKS) return 1;
    if (counts[i] >= 3) {
        counts[i] -= 3;
        if (decompose_all(counts)) { counts[i] += 3; return 1; }
        counts[i] += 3;
    }
    if (i <= 6 && counts[i + 1] > 0 && counts[i + 2] > 0) {
        counts[i]--; counts[i + 1]--; counts[i + 2]--;
        if (decompose_all(counts)) { counts[i]++; counts[i + 1]++; counts[i + 2]++; return 1; }
        counts[i]++; counts[i + 1]++; counts[i + 2]++;
    }
    return 0;
}

static int is_chiitoi_form(const int counts[MJ_RANKS])
{
    int i, pairs = 0;
    for (i = 0; i < MJ_RANKS; i++) {
        if (counts[i] == 2) pairs++;
        else if (counts[i] != 0) return 0;
    }
    return pairs == 7;
}

int mj_waits(const int counts[MJ_RANKS], int meld_count,
             int out_waits[MJ_RANKS])
{
    int c[MJ_RANKS];
    int r, n = 0;
    for (r = 0; r < MJ_RANKS; r++) {
        c[r] = counts[r];
        out_waits[r] = 0;
    }
    if (mj_tile_total(counts) != 13 - 3 * meld_count) return 0;
    for (r = 0; r < MJ_RANKS; r++) {
        if (c[r] >= 4) continue;
        c[r]++;
        if (mj_is_win(c, meld_count)) {
            out_waits[r] = 1;
            n++;
        }
        c[r]--;
    }
    return n;
}

int mj_remaining_count(const int visible[MJ_RANKS], int rank)
{
    int left = 4 - visible[rank];
    return left < 0 ? 0 : left;
}

int mj_is_chuuren_form(const int counts[MJ_RANKS])
{
    static const int base[MJ_RANKS] = {3, 1, 1, 1, 1, 1, 1, 1, 3};
    int i;
    if (mj_tile_total(counts) != 14) return 0;
    for (i = 0; i < MJ_RANKS; i++) {
        if (counts[i] < base[i]) return 0;
    }
    return 1;
}

int mj_is_all_green(const int counts[MJ_RANKS])
{
    /* 緑牌は索子の 2,3,4,6,8 = 0-based で 1,2,3,5,7 */
    int i;
    if (mj_tile_total(counts) == 0) return 0;
    for (i = 0; i < MJ_RANKS; i++) {
        if (counts[i] > 0 && !(i == 1 || i == 2 || i == 3 || i == 5 || i == 7))
            return 0;
    }
    return 1;
}

int mj_is_win(const int counts_in[MJ_RANKS], int meld_count)
{
    int counts[MJ_RANKS];
    int i, p;
    if (mj_tile_total(counts_in) != 14 - 3 * meld_count) return 0;
    if (meld_count == 0 && is_chiitoi_form(counts_in)) return 1;
    for (i = 0; i < MJ_RANKS; i++) counts[i] = counts_in[i];
    for (p = 0; p < MJ_RANKS; p++) {
        if (counts[p] >= 2) {
            int work[MJ_RANKS];
            for (i = 0; i < MJ_RANKS; i++) work[i] = counts[i];
            work[p] -= 2;
            if (decompose_all(work)) return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* 点数計算                                                            */
/* ------------------------------------------------------------------ */

static int ceil100(int v)
{
    return (v + 99) / 100 * 100;
}

static void compute_score(int han, int fu, int yakuman_count,
                          int is_dealer, int is_tsumo, MjEvalResult *r)
{
    int base;
    r->han = han;
    r->fu = fu;
    r->is_yakuman = yakuman_count > 0;
    r->yakuman_count = yakuman_count;
    r->ron_points = 0;
    r->tsumo_all = 0;
    r->tsumo_dealer_pay = 0;
    r->tsumo_child_pay = 0;
    r->total_points = 0;
    if (han <= 0) return;
    if (yakuman_count > 0) base = 8000 * yakuman_count;
    else if (han >= 11) base = 6000;    /* 三倍満 */
    else if (han >= 8)  base = 4000;    /* 倍満 */
    else if (han >= 6)  base = 3000;    /* 跳満 */
    else if (han >= 5)  base = 2000;    /* 満貫 */
    else {
        base = fu << (2 + han);
        if (base > 2000) base = 2000;   /* 満貫 (4翻40符, 3翻70符など) */
    }
    if (is_tsumo) {
        if (is_dealer) {
            r->tsumo_all = ceil100(base * 2);
            r->tsumo_dealer_pay = r->tsumo_all;
            r->tsumo_child_pay = r->tsumo_all;
            r->total_points = r->tsumo_all * 3;
        } else {
            r->tsumo_dealer_pay = ceil100(base * 2);
            r->tsumo_child_pay = ceil100(base);
            r->total_points = r->tsumo_dealer_pay + 2 * r->tsumo_child_pay;
        }
    } else {
        r->ron_points = ceil100(base * (is_dealer ? 6 : 4));
        r->total_points = r->ron_points;
    }
}

int mj_total_points(int han, int fu, int yakuman_count,
                    int is_dealer, int is_tsumo)
{
    MjEvalResult r = { 0 };
    compute_score(han, fu, yakuman_count, is_dealer, is_tsumo, &r);
    return r.total_points;
}

/* ------------------------------------------------------------------ */
/* 和了評価                                                            */
/* ------------------------------------------------------------------ */

/* 評価用の面子 (副露由来も含む) */
typedef struct {
    int kind;         /* MjGroupKind */
    int rank;
    int from_meld;    /* 副露由来なら 1 */
    int meld_closed;  /* 副露由来で暗刻扱い (暗槓) なら 1 */
    int is_kan;       /* 槓子なら 1 (符計算用) */
} EvalGroup;

enum { WAIT_TANKI, WAIT_SHANPON, WAIT_RYANMEN, WAIT_PENCHAN, WAIT_KANCHAN };

static const MjEvalContext *ev_ctx;
static int ev_is_menzen;
static int ev_all_green;    /* 緑一色構成か (副露含む) */
static int ev_chuuren;      /* 九蓮宝燈形か */
static int ev_junsei_chuuren; /* 純正九蓮宝燈 (13面待ち) か */
static MjEvalResult ev_best;
static int ev_found;        /* 役あり候補が見つかったか */

/* 候補1件を評価し、最良なら ev_best に残す */
static void eval_candidate(const EvalGroup *groups, int ngroups, int pair_rank,
                           int win_slot /* 0..ngroups-1: 面子, ngroups: 雀頭 */)
{
    int i;
    int wait;
    int ankou = 0;
    int all_shuntsu = 1, all_pon = 1, has_shuntsu = 0;
    int all_groups_terminal = 1;
    int is_tanyao = 1;
    int shuntsu_count_by_rank[MJ_RANKS];
    int dup_pairs = 0;
    unsigned mask = 0;
    int han = 0;
    int fu;
    int yakuman_count = 0;
    MjEvalResult r;

    for (i = 0; i < MJ_RANKS; i++) shuntsu_count_by_rank[i] = 0;

    /* 待ちの形 */
    if (win_slot == ngroups) {
        wait = WAIT_TANKI;
    } else if (groups[win_slot].kind == MJ_GROUP_PON) {
        wait = WAIT_SHANPON;
    } else {
        int pos = ev_ctx->win_tile - groups[win_slot].rank;
        if (pos == 1) wait = WAIT_KANCHAN;
        else if (pos == 0) wait = (groups[win_slot].rank == 6) ? WAIT_PENCHAN : WAIT_RYANMEN;
        else wait = (groups[win_slot].rank == 0) ? WAIT_PENCHAN : WAIT_RYANMEN;
    }

    /* 面子の集計 */
    for (i = 0; i < ngroups; i++) {
        const EvalGroup *g = &groups[i];
        int contains_terminal;
        if (g->kind == MJ_GROUP_SHUNTSU) {
            all_pon = 0;
            has_shuntsu = 1;
            shuntsu_count_by_rank[g->rank]++;
            contains_terminal = (g->rank == 0 || g->rank == 6);
            if (contains_terminal) is_tanyao = 0;
        } else {
            int is_ankou;
            all_shuntsu = 0;
            contains_terminal = (g->rank == 0 || g->rank == 8);
            if (contains_terminal) is_tanyao = 0;
            if (g->from_meld) {
                is_ankou = g->meld_closed;
            } else {
                /* ロンで刻子待ちの和了牌の刻子は明刻扱い (v0 の簡略化: mahjong.h 参照) */
                is_ankou = (ev_ctx->is_tsumo || i != win_slot);
            }
            if (is_ankou) ankou++;
            (void)ankou;
        }
        if (!contains_terminal) all_groups_terminal = 0;
    }
    if (!(pair_rank == 0 || pair_rank == 8)) all_groups_terminal = 0;
    if (pair_rank == 0 || pair_rank == 8) is_tanyao = 0;

    for (i = 0; i < MJ_RANKS; i++) dup_pairs += shuntsu_count_by_rank[i] / 2;

    /* ---- 役 ---- */
    if (ev_ctx->riichi && ev_is_menzen) {
        if (ev_ctx->double_riichi) { mask |= MJ_YAKU_DOUBLE_RIICHI; han += 2; }
        else { mask |= MJ_YAKU_RIICHI; han += 1; }
    }
    if (ev_ctx->is_tsumo && ev_is_menzen) { mask |= MJ_YAKU_TSUMO; han += 1; }
    if (ev_ctx->is_tsumo && ev_ctx->rinshan) { mask |= MJ_YAKU_RINSHAN; han += 1; }
    if (ev_ctx->ippatsu && ev_ctx->riichi && ev_is_menzen) { mask |= MJ_YAKU_IPPATSU; han += 1; }
    if (ev_ctx->chankan && !ev_ctx->is_tsumo) { mask |= MJ_YAKU_CHANKAN; han += 1; }
    if (ev_ctx->haitei && ev_ctx->is_tsumo && !ev_ctx->rinshan) { mask |= MJ_YAKU_HAITEI; han += 1; }
    if (ev_ctx->houtei && !ev_ctx->is_tsumo) { mask |= MJ_YAKU_HOUTEI; han += 1; }
    if (ev_ctx->tenhou) { mask |= MJ_YAKU_TENHOU; yakuman_count += 1; }
    if (ev_ctx->chiihou) { mask |= MJ_YAKU_CHIIHOU; yakuman_count += 1; }

    /* 平和: 門前・全順子・両面待ち (役牌雀頭は字牌なしの本変種では不問) */
    if (ev_is_menzen && all_shuntsu && wait == WAIT_RYANMEN) {
        mask |= MJ_YAKU_PINFU; han += 1;
    }
    if (is_tanyao) { mask |= MJ_YAKU_TANYAO; han += 1; }
    if (dup_pairs == 1) { mask |= MJ_YAKU_IIPEIKOU; han += 1; }
    if (dup_pairs >= 2 && ev_is_menzen) { mask |= MJ_YAKU_RYANPEIKOU; han += 3; }
    else if (dup_pairs >= 2) { mask |= MJ_YAKU_IIPEIKOU; han += 1; }
    if (all_pon) { mask |= MJ_YAKU_TOITOI; han += 2; }
    /* 一気通貫: 123・456・789 の順子が揃う */
    if (shuntsu_count_by_rank[0] > 0 && shuntsu_count_by_rank[3] > 0 &&
        shuntsu_count_by_rank[6] > 0) {
        mask |= MJ_YAKU_IKKI; han += ev_is_menzen ? 2 : 1;
    }
    /* 三槓子 */
    {
        int kan_count = 0;
        for (i = 0; i < ngroups; i++) if (groups[i].is_kan) kan_count++;
        if (kan_count == 3) { mask |= MJ_YAKU_SANKANTSU; han += 2; }
        if (kan_count == 4) { mask |= MJ_YAKU_SUUKANTSU; yakuman_count += 1; }
    }
    /* 混老頭: 全牌ヤオ九 (字牌なし本変種では対々形のみ) */
    if (all_pon && all_groups_terminal) { mask |= MJ_YAKU_HONROUTOU; han += 2; }
    if (ankou == 3) { mask |= MJ_YAKU_SANANKOU; han += 2; }
    if (ankou == 4) {
        /* 四暗刻単騎はダブル役満 (雀魂ルール) */
        if (wait == WAIT_TANKI) { mask |= MJ_YAKU_SUUANKOU_TANKI; yakuman_count += 2; }
        else { mask |= MJ_YAKU_SUUANKOU; yakuman_count += 1; }
    }
    if (all_groups_terminal && has_shuntsu) {
        /* 字牌のない本変種では混全帯は発生せず、常に純全帯になる。
           将来字牌を入れたら honors_present で分岐する。 */
        int honors_present = 0;
        if (honors_present) { mask |= MJ_YAKU_HONCHAN; han += ev_is_menzen ? 2 : 1; }
        else { mask |= MJ_YAKU_JUNCHAN; han += ev_is_menzen ? 3 : 2; }
    }
    /* 清一色: 本変種の手は構成上つねに1色 */
    mask |= MJ_YAKU_CHINITSU; han += ev_is_menzen ? 6 : 5;
    if (ev_chuuren) {
        /* 純正九蓮宝燈はダブル役満 (雀魂ルール) */
        if (ev_junsei_chuuren) { mask |= MJ_YAKU_JUNSEI_CHUUREN; yakuman_count += 2; }
        else { mask |= MJ_YAKU_CHUUREN; yakuman_count += 1; }
    }
    if (ev_all_green) { mask |= MJ_YAKU_RYUU; yakuman_count += 1; }

    /* ---- 符 ---- */
    if (mask & MJ_YAKU_PINFU) {
        fu = ev_ctx->is_tsumo ? 20 : 30;
    } else {
        fu = 20;
        for (i = 0; i < ngroups; i++) {
            const EvalGroup *g = &groups[i];
            if (g->kind == MJ_GROUP_PON) {
                int is_ankou, base = (g->rank == 0 || g->rank == 8) ? 4 : 2;
                if (g->from_meld) is_ankou = g->meld_closed;
                else is_ankou = (ev_ctx->is_tsumo || i != win_slot);
                if (is_ankou) base *= 2;
                if (g->is_kan) base *= 4;
                fu += base;
            }
        }
        if (wait == WAIT_TANKI || wait == WAIT_KANCHAN || wait == WAIT_PENCHAN) fu += 2;
        if (ev_ctx->is_tsumo) fu += 2;
        else if (ev_is_menzen) fu += 10;    /* 門前加符 */
        fu = (fu + 9) / 10 * 10;
        if (!ev_ctx->is_tsumo && fu == 20) fu = 30;  /* 20符ロンは30符扱い */
    }

    if (yakuman_count == 0 && mask != 0)
        han += ev_ctx->dora_count + ev_ctx->uradora_count + ev_ctx->aka_count;
    /* 数え役満は役満と複合しない */
    if (yakuman_count == 0 && han >= 13) { mask |= MJ_YAKU_KAZOE; yakuman_count = 1; }
    if (yakuman_count > 0) han = 13 * yakuman_count;
    compute_score(han, fu, yakuman_count, ev_ctx->is_dealer, ev_ctx->is_tsumo, &r);
    r.is_win = 1;
    r.yaku_mask = mask;
    r.dora_count = yakuman_count ? 0 : ev_ctx->dora_count;
    r.uradora_count = yakuman_count ? 0 : ev_ctx->uradora_count;
    r.aka_count = yakuman_count ? 0 : ev_ctx->aka_count;

    if (!ev_found ||
        r.total_points > ev_best.total_points ||
        (r.total_points == ev_best.total_points &&
         (r.han > ev_best.han ||
          (r.han == ev_best.han && r.fu > ev_best.fu)))) {
        ev_best = r;
        ev_found = 1;
    }
}

/* 分解の列挙 */
static EvalGroup ev_groups[4];
static int ev_pair_rank;

static void decompose_enum(int counts[MJ_RANKS], int depth)
{
    int i, s;
    for (i = 0; i < MJ_RANKS; i++) {
        if (counts[i] > 0) break;
    }
    if (i == MJ_RANKS) {
        /* 完成: 和了牌を含む面子/雀頭の解釈ごとに評価する */
        int ngroups = depth;
        for (s = 0; s <= ngroups; s++) {
            if (s == ngroups) {
                if (ev_pair_rank != ev_ctx->win_tile) continue;
            } else if (ev_groups[s].kind == MJ_GROUP_PON) {
                if (ev_groups[s].rank != ev_ctx->win_tile) continue;
            } else {
                if (ev_ctx->win_tile < ev_groups[s].rank ||
                    ev_ctx->win_tile > ev_groups[s].rank + 2) continue;
            }
            eval_candidate(ev_groups, ngroups, ev_pair_rank, s);
        }
        return;
    }
    if (depth >= 4) return;
    if (counts[i] >= 3) {
        counts[i] -= 3;
        ev_groups[depth].kind = MJ_GROUP_PON;
        ev_groups[depth].rank = i;
        ev_groups[depth].from_meld = 0;
        ev_groups[depth].meld_closed = 0;
        ev_groups[depth].is_kan = 0;
        decompose_enum(counts, depth + 1);
        counts[i] += 3;
    }
    if (i <= 6 && counts[i + 1] > 0 && counts[i + 2] > 0) {
        counts[i]--; counts[i + 1]--; counts[i + 2]--;
        ev_groups[depth].kind = MJ_GROUP_SHUNTSU;
        ev_groups[depth].rank = i;
        ev_groups[depth].from_meld = 0;
        ev_groups[depth].meld_closed = 0;
        ev_groups[depth].is_kan = 0;
        decompose_enum(counts, depth + 1);
        counts[i]++; counts[i + 1]++; counts[i + 2]++;
    }
}

int mj_evaluate(const MjHand *hand, const MjEvalContext *ctx, MjEvalResult *result)
{
    int i;
    int need_groups;
    EvalGroup all_groups[4];
    int closed_counts[MJ_RANKS];

    result->is_win = 0;
    result->yaku_mask = 0;
    result->han = 0;
    result->fu = 0;
    result->is_yakuman = 0;
    result->yakuman_count = 0;
    result->dora_count = 0;
    result->uradora_count = 0;
    result->aka_count = 0;
    result->ron_points = 0;
    result->tsumo_all = 0;
    result->tsumo_dealer_pay = 0;
    result->tsumo_child_pay = 0;
    result->total_points = 0;

    if (hand->meld_count < 0 || hand->meld_count > 4) return 0;
    if (mj_tile_total(hand->counts) != 14 - 3 * hand->meld_count) return 0;
    for (i = 0; i < MJ_RANKS; i++) {
        if (hand->counts[i] < 0 || hand->counts[i] > MJ_MAX_COPIES) return 0;
    }
    if (!mj_is_win(hand->counts, hand->meld_count)) return 0;
    result->is_win = 1;

    ev_ctx = ctx;
    ev_is_menzen = 1;
    for (i = 0; i < hand->meld_count; i++) {
        if (!hand->melds[i].closed && hand->melds[i].kind != MJ_MELD_KAN_CLOSED)
            ev_is_menzen = 0;
    }
    need_groups = 4 - hand->meld_count;

    /* 緑一色 (副露含む全牌で判定) */
    ev_all_green = (ctx->suit == MJ_SUIT_SOU) && mj_is_all_green(hand->counts);
    if (ev_all_green) {
        for (i = 0; i < hand->meld_count; i++) {
            const MjMeld *m = &hand->melds[i];
            if (m->kind == MJ_MELD_CHI) {
                if (m->rank != 1) ev_all_green = 0;  /* 順子で緑だけなのは 234 のみ */
            } else {
                int r = m->rank;
                if (!(r == 1 || r == 2 || r == 3 || r == 5 || r == 7)) ev_all_green = 0;
            }
        }
    } else {
        ev_all_green = 0;
    }
    ev_chuuren = (hand->meld_count == 0) && mj_is_chuuren_form(hand->counts);
    /* 純正: 和了牌を除くと 1112345678999 (13面待ち) */
    ev_junsei_chuuren = 0;
    if (ev_chuuren) {
        static const int base[MJ_RANKS] = {3, 1, 1, 1, 1, 1, 1, 1, 3};
        int ok = 1;
        for (i = 0; i < MJ_RANKS; i++) {
            int c = hand->counts[i] - (i == ctx->win_tile ? 1 : 0);
            if (c != base[i]) ok = 0;
        }
        ev_junsei_chuuren = ok;
    }

    ev_found = 0;

    /* 七対子候補 (門前のみ) */
    if (hand->meld_count == 0 && is_chiitoi_form(hand->counts)) {
        unsigned mask = MJ_YAKU_CHIITOI | MJ_YAKU_CHINITSU;
        int yakuman_count = 0;
        int han = 2 + 6;
        int tanyao = 1;
        MjEvalResult r;
        for (i = 0; i < MJ_RANKS; i++) {
            if (hand->counts[i] > 0 && (i == 0 || i == 8)) tanyao = 0;
        }
        if (tanyao) { mask |= MJ_YAKU_TANYAO; han += 1; }
        if (ctx->riichi) {
            if (ctx->double_riichi) { mask |= MJ_YAKU_DOUBLE_RIICHI; han += 2; }
            else { mask |= MJ_YAKU_RIICHI; han += 1; }
        }
        if (ctx->is_tsumo) { mask |= MJ_YAKU_TSUMO; han += 1; }
        if (ctx->is_tsumo && ctx->rinshan) { mask |= MJ_YAKU_RINSHAN; han += 1; }
        if (ctx->ippatsu && ctx->riichi) { mask |= MJ_YAKU_IPPATSU; han += 1; }
        if (ctx->chankan && !ctx->is_tsumo) { mask |= MJ_YAKU_CHANKAN; han += 1; }
        if (ctx->haitei && ctx->is_tsumo && !ctx->rinshan) { mask |= MJ_YAKU_HAITEI; han += 1; }
        if (ctx->houtei && !ctx->is_tsumo) { mask |= MJ_YAKU_HOUTEI; han += 1; }
        if (ctx->tenhou) { mask |= MJ_YAKU_TENHOU; }
        if (ctx->chiihou) { mask |= MJ_YAKU_CHIIHOU; }
        /* 混老頭 (七対子形): 全牌ヤオ九 */
        {
            int honroutou = 1;
            for (i = 0; i < MJ_RANKS; i++)
                if (hand->counts[i] > 0 && i != 0 && i != 8) honroutou = 0;
            if (honroutou) { mask |= MJ_YAKU_HONROUTOU; han += 2; }
        }
        if (!ev_all_green)
            han += ctx->dora_count + ctx->uradora_count + ctx->aka_count;
        if (ev_all_green) { mask |= MJ_YAKU_RYUU; }
        {
            yakuman_count = (ev_all_green ? 1 : 0) +
                            (ctx->tenhou ? 1 : 0) + (ctx->chiihou ? 1 : 0);
            if (yakuman_count == 0 && han >= 13) { mask |= MJ_YAKU_KAZOE; yakuman_count = 1; }
            if (yakuman_count > 0) han = 13 * yakuman_count;
            compute_score(han, 25, yakuman_count, ctx->is_dealer, ctx->is_tsumo, &r);
        }
        r.is_win = 1;
        r.yaku_mask = mask;
        r.dora_count = yakuman_count ? 0 : ctx->dora_count;
        r.uradora_count = yakuman_count ? 0 : ctx->uradora_count;
        r.aka_count = yakuman_count ? 0 : ctx->aka_count;
        ev_best = r;
        ev_found = 1;
    }

    /* 通常形候補: 副露面子を固定し、門前部分を分解する */
    for (i = 0; i < hand->meld_count; i++) {
        const MjMeld *m = &hand->melds[i];
        all_groups[i].rank = m->rank;
        all_groups[i].from_meld = 1;
        all_groups[i].meld_closed = (m->kind == MJ_MELD_KAN_CLOSED) ? 1 : 0;
        all_groups[i].is_kan =
            (m->kind == MJ_MELD_KAN_OPEN || m->kind == MJ_MELD_KAN_CLOSED) ? 1 : 0;
        all_groups[i].kind = (m->kind == MJ_MELD_CHI) ? MJ_GROUP_SHUNTSU : MJ_GROUP_PON;
    }
    /* ev_groups の先頭に副露面子を置き、残りを分解で埋める */
    for (i = 0; i < hand->meld_count; i++) ev_groups[i] = all_groups[i];

    for (i = 0; i < MJ_RANKS; i++) closed_counts[i] = hand->counts[i];
    {
        int p;
        for (p = 0; p < MJ_RANKS; p++) {
            if (closed_counts[p] >= 2) {
                int work[MJ_RANKS];
                int j;
                for (j = 0; j < MJ_RANKS; j++) work[j] = closed_counts[j];
                work[p] -= 2;
                ev_pair_rank = p;
                /* 分解は ev_groups の meld_count 以降を埋める。
                   decompose_enum は depth を面子総数 (副露含む) として扱うため
                   開始 depth = meld_count とし、完成時は depth == 4 になる。 */
                decompose_enum(work, hand->meld_count);
                (void)need_groups;
            }
        }
    }

    if (ev_found) {
        *result = ev_best;
        result->is_win = 1;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* 捨て牌選択                                                          */
/* ------------------------------------------------------------------ */

int mj_best_discard(const int counts_in[MJ_RANKS], int meld_count,
                    int *out_rank, int *out_shanten, int *out_ukeire)
{
    int r, t;
    int best_rank = -1, best_shanten = 99, best_ukeire = -1, best_support = 99;
    int best_edge = -1;
    for (r = 0; r < MJ_RANKS; r++) {
        int counts[MJ_RANKS];
        int i, shanten, ukeire_tiles = 0, support = 0, edge;
        if (counts_in[r] == 0) continue;
        for (i = 0; i < MJ_RANKS; i++) counts[i] = counts_in[i];
        counts[r]--;
        shanten = mj_shanten(counts, meld_count);
        for (t = 0; t < MJ_RANKS; t++) {
            if (counts[t] < MJ_MAX_COPIES) {
                counts[t]++;
                if (mj_shanten(counts, meld_count) < shanten)
                    ukeire_tiles += MJ_MAX_COPIES - (counts[t] - 1);
                counts[t]--;
            }
        }
        for (i = r - 2; i <= r + 2; i++) {
            if (i >= 0 && i < MJ_RANKS && i != r) support += counts_in[i];
        }
        edge = r - 4;
        if (edge < 0) edge = -edge;
        if (shanten < best_shanten ||
            (shanten == best_shanten && ukeire_tiles > best_ukeire) ||
            (shanten == best_shanten && ukeire_tiles == best_ukeire &&
             support < best_support) ||
            (shanten == best_shanten && ukeire_tiles == best_ukeire &&
             support == best_support && edge > best_edge)) {
            best_rank = r;
            best_shanten = shanten;
            best_ukeire = ukeire_tiles;
            best_support = support;
            best_edge = edge;
        }
    }
    if (best_rank < 0) return 0;
    if (out_rank) *out_rank = best_rank;
    if (out_shanten) *out_shanten = best_shanten;
    if (out_ukeire) *out_ukeire = best_ukeire;
    return 1;
}
