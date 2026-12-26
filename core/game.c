/*
 * game.c - 対局進行モジュール 実装 (v1.12: 鳴き・ドラ・フリテン)
 */
#include <string.h>
#include "game.h"
#include "gacha.h"

static unsigned long rng_state;
static unsigned rng_next(void)
{
    rng_state = rng_state * 1103515245UL + 12345UL;
    return (unsigned)((rng_state >> 16) & 0x7fff);
}

/* 境界漏れ硬化 (v1.18.2): player/rank/count の入口検証。
 * 不変条件が壊れても配列外へ増幅させない。 */
static int valid_player(int player)
{
    return player == 0 || player == 1;
}
static int valid_rank(int rank)
{
    return rank >= 0 && rank < MJ_RANKS;
}
static int clamp_count(int v, int cap)
{
    if (v < 0) return 0;
    return v > cap ? cap : v;
}

int mjg_wall_remaining(const MjGame *g)
{
    int live, pos, n;
    if (!g) return 0;
    live = clamp_count(g->live_end, MJ_WALL_TILES);
    pos = clamp_count(g->wall_pos, MJ_WALL_TILES);
    n = live - pos;
    return n < 0 ? 0 : n;
}

int mjg_dora_rank(int indicator_rank)
{
    if (!valid_rank(indicator_rank)) return 0;
    if (indicator_rank < MJ_SUIT_RANKS)
        return (indicator_rank + 1) % MJ_SUIT_RANKS;
    if (indicator_rank <= 12)   /* 風牌 東->南->西->北->東 */
        return 9 + (indicator_rank - 9 + 1) % 4;
    return 13 + (indicator_rank - 13 + 1) % 3;  /* 三元 白->發->中->白 */
}

int mjg_is_menzen(const MjGame *g, int player)
{
    int i, n;
    if (!g || !valid_player(player)) return 0;
    n = clamp_count(g->meld_count[player], 4);
    for (i = 0; i < n; i++)
        if (g->melds[player][i].kind != MJ_MELD_KAN_CLOSED) return 0;
    return 1;
}

static int count_indicator_dora(const MjGame *g, int player,
                                const int *indicators, int count)
{
    int total = 0, i, r;
    if (!g || !valid_player(player) || !indicators) return 0;
    count = clamp_count(count, MJG_MAX_DORA_INDICATORS);
    for (i = 0; i < count; i++) {
        int hand_n;
        if (!valid_rank(indicators[i])) continue;  /* 表示牌の検証 */
        r = mjg_dora_rank(indicators[i]);
        hand_n = g->hands[player][r];
        total += hand_n < 0 ? 0
               : (hand_n > MJ_MAX_COPIES ? MJ_MAX_COPIES : hand_n);
        {
            int m, meld_n = clamp_count(g->meld_count[player], 4);
            for (m = 0; m < meld_n; m++) {
                const MjMeld *meld = &g->melds[player][m];
                if (meld->kind == MJ_MELD_CHI) {
                    if (meld->rank >= 0 && meld->rank <= 6 &&
                        r >= meld->rank && r <= meld->rank + 2) total += 1;
                } else if (meld->kind == MJ_MELD_PON ||
                           meld->kind == MJ_MELD_KAN_OPEN ||
                           meld->kind == MJ_MELD_KAN_CLOSED) {
                    if (meld->rank == r)
                        total += (meld->kind == MJ_MELD_PON) ? 3 : 4;
                }
            }
        }
    }
    return total;
}

int mjg_dora_count(const MjGame *g, int player)
{
    if (!g || !valid_player(player)) return 0;
    return count_indicator_dora(g, player, g->dora_indicators,
                                g->dora_indicator_count);
}

int mjg_ura_count(const MjGame *g, int player)
{
    if (!g || !valid_player(player)) return 0;
    return count_indicator_dora(g, player, g->ura_indicators,
                                g->dora_indicator_count);
}

int mjg_aka_meld_count(const MjGame *g, int player)
{
    int i, n = 0;
    if (!g || !valid_player(player)) return 0;
    for (i = 0; i < 4; i++)
        n += clamp_count(g->red_meld_count[player][i], MJ_MAX_COPIES);
    return n > MJG_MAX_AKA ? MJG_MAX_AKA : n;
}

int mjg_aka_count(const MjGame *g, int player)
{
    int n;
    if (!g || !valid_player(player)) return 0;
    n = clamp_count(g->red_in_hand[player], MJ_MAX_COPIES) +
        mjg_aka_meld_count(g, player);
    return n > MJG_MAX_AKA ? MJG_MAX_AKA : n;
}

int mjg_dora_indicator_is_red(const MjGame *g, int i)
{
    /* 表示牌は山とは別抽選なので赤5そのものにはならない */
    (void)g; (void)i;
    return 0;
}

/* 後乗りのカンドラをめくる (表示は最大5組: 初回+カン4回分)。
 * ドラ表示なしのルールではカンドラもめくらない。 */
static void reveal_pending_kan_dora(MjGame *g)
{
    if (!g) return;
    g->dora_indicator_count =
        clamp_count(g->dora_indicator_count, MJG_MAX_DORA_INDICATORS);
    if (g->pending_kan_dora < 0) g->pending_kan_dora = 0;
    if (g->pending_kan_dora > MJG_MAX_DORA_INDICATORS)
        g->pending_kan_dora = MJG_MAX_DORA_INDICATORS;
    if (g->dora_display <= 0) {
        g->pending_kan_dora = 0;
        return;
    }
    while (g->pending_kan_dora > 0 &&
           g->dora_indicator_count < MJG_MAX_DORA_INDICATORS) {
        g->dora_indicator_count++;
        g->pending_kan_dora--;
    }
    if (g->dora_indicator_count >= MJG_MAX_DORA_INDICATORS)
        g->pending_kan_dora = 0;
}

/* 各種の最大枚数を成立範囲へ丸める。配牌26枚+ツモが要るため
 * 数牌 (9種) は3枚 (27枚)、字牌 (7種) は4枚 (28枚) が下限。
 * 0以下は既定の4枚。 */
static int clamp_copies(int honors, int copies)
{
    int lo = honors ? 4 : 3;
    if (copies <= 0) copies = MJ_MAX_COPIES;
    if (copies < lo) copies = lo;
    if (copies > MJ_COPIES_MAX) copies = MJ_COPIES_MAX;
    return copies;
}

int mjg_max_copies(const MjGame *g)
{
    if (!g) return MJ_MAX_COPIES;
    return clamp_copies(g->honors, g->copies);
}

static int eval_hand(const MjGame *g, int player,
                     const int counts[MJ_RANKS],
                     int win_tile, int is_tsumo, MjEvalResult *out);
/* hypo=1 は役満チャンス/確定判定用の仮和了 (裏ドラ・一発・状況役なし) */
static int eval_hand_ex(const MjGame *g, int player,
                        const int counts[MJ_RANKS],
                        int win_tile, int is_tsumo, MjEvalResult *out,
                        int hypo)
{
    MjHand h;
    MjEvalContext ctx;
    if (!g || !valid_player(player) || !counts || !out) return 0;
    if (!valid_rank(win_tile)) return 0;
    memset(&h, 0, sizeof(h));
    memcpy(h.counts, counts, sizeof(h.counts));
    memcpy(h.melds, g->melds[player], sizeof(h.melds));
    h.meld_count = clamp_count(g->meld_count[player], 4);
    memset(&ctx, 0, sizeof(ctx));
    ctx.suit = g->suit;
    ctx.win_tile = win_tile;
    ctx.is_tsumo = is_tsumo;
    ctx.is_dealer = (player == g->dealer);
    ctx.riichi = g->riichi[player];
    ctx.double_riichi = g->double_riichi[player];
    ctx.ippatsu = g->ippatsu[player];
    ctx.chankan = (!is_tsumo && g->pending_chankan);
    ctx.haitei = (is_tsumo && !g->drawn_rinshan &&
                  mjg_wall_remaining(g) == 0);
    ctx.houtei = (!is_tsumo && !g->pending_chankan &&
                  g->haitei_turn == 1 - player &&
                  mjg_wall_remaining(g) == 0);
    ctx.tenhou = (is_tsumo && player == g->dealer &&
                  g->discard_count[0] == 0 && g->discard_count[1] == 0 &&
                  !g->any_call_made);
    ctx.chiihou = (is_tsumo && player != g->dealer &&
                   g->discard_count[player] == 0 && !g->any_call_made);
    /* ドラ枚数: counts が手牌と異なる場合 (ロン牌追加) も数える */
    {
        int dc = mjg_dora_count(g, player);
        if (!is_tsumo && counts[win_tile] > g->hands[player][win_tile]) {
            int i, dn = clamp_count(g->dora_indicator_count,
                                    MJG_MAX_DORA_INDICATORS);
            for (i = 0; i < dn; i++)
                if (valid_rank(g->dora_indicators[i]) &&
                    mjg_dora_rank(g->dora_indicators[i]) == win_tile) dc++;
        }
        ctx.dora_count = dc;
        /* 裏ドラ: リーチ和了時のみ。ロン牌ぶんも数える */
        if (g->riichi[player]) {
            int uc = mjg_ura_count(g, player);
            if (!is_tsumo && counts[win_tile] > g->hands[player][win_tile]) {
                int i, dn = clamp_count(g->dora_indicator_count,
                                        MJG_MAX_DORA_INDICATORS);
                for (i = 0; i < dn; i++)
                    if (valid_rank(g->ura_indicators[i]) &&
                        mjg_dora_rank(g->ura_indicators[i]) == win_tile) uc++;
            }
            ctx.uradora_count = uc;
        }
        /* 赤ドラ: 手牌+副露の枚数。ロン牌が赤5ならさらに1枚 */
        ctx.aka_count = mjg_aka_count(g, player);
        if (!is_tsumo && win_tile == 4) {
            int opp = 1 - player;
            if (g->pending_chankan && g->red_added_kan)
                ctx.aka_count++;
            else if (g->discard_count[opp] > 0 &&
                     g->discard_count[opp] <= MJG_MAX_DISCARDS &&
                     g->red_discard[opp][g->discard_count[opp] - 1])
                ctx.aka_count++;
        }
    }
    /* 字牌評価 (simscore 委譲) 用の場風・自風・ドラ表示牌。
       自風は親=東・子=南、場風は局の進行 (東場/南場/...) で決める */
    ctx.round_wind = (g->round_index < 0 ? 0 : g->round_index / 4) % 4;
    ctx.seat_wind = (player == g->dealer) ? 0 : 1;
    {
        int dn = clamp_count(g->dora_indicator_count,
                             MJG_MAX_DORA_INDICATORS);
        int i;
        ctx.dora_ind_count = dn;
        ctx.ura_ind_count = dn;
        for (i = 0; i < dn; i++) {
            ctx.dora_ind[i] = g->dora_indicators[i];
            ctx.ura_ind[i] = g->ura_indicators[i];
        }
    }
    ctx.rinshan = (is_tsumo && g->turn == player && g->drawn_rinshan);
    ctx.aotenjou = g->aotenjou;
    ctx.local_yaku_mask = g->local_yaku_mask;
    ctx.custom = g->custom;
    ctx.custom_count = g->custom_count;
    ctx.max_copies = mjg_max_copies(g);
    /* ローカル状況役はロン牌 (直近の捨て牌) に対してだけ立つ */
    ctx.tsubame_gaeshi = (!is_tsumo && !g->pending_chankan &&
                          g->last_discard_riichi_declaration &&
                          g->last_discarder == 1 - player);
    ctx.kanburi = (!is_tsumo && !g->pending_chankan &&
                   g->last_discard_after_kan &&
                   g->last_discarder == 1 - player);
    /* 人和: 子が第1ツモ前にロン。鳴き・暗槓が入ると不成立
       (any_call_made は暗槓でも立つ)。2人打ちでは親の第1打への
       ロンだけが該当する */
    ctx.renhou = (!is_tsumo && player != g->dealer &&
                  g->discard_count[player] == 0 && !g->any_call_made);
    ctx.open_riichi = g->open_riichi[player];
    ctx.consecutive_kan = g->consecutive_kan[player];
    ctx.first_turn_kan = (is_tsumo && g->turn == player &&
                          g->drawn_rinshan &&
                          g->first_turn_kan_player == player);
    /* この和了が何連勝目か (現在の連勝数+1) */
    ctx.win_streak = g->win_streak[player] + 1;
    /* 欠牌和用: 待ち牌 (=和了牌) の見え枚数。
       両者の河 + めくれているドラ表示 + 自分の手牌 (和了前) で数え、
       和了牌自体 (ツモなら手牌中、ロンなら河の末尾) は除く。
       槍槓ロンの牌は河にも手牌にも無いので除かない */
    {
        int visible = 0, pp, ii;
        int dn = clamp_count(g->dora_indicator_count,
                             MJG_MAX_DORA_INDICATORS);
        for (pp = 0; pp < MJG_PLAYERS; pp++) {
            int nd = clamp_count(g->discard_count[pp], MJG_MAX_DISCARDS);
            for (ii = 0; ii < nd; ii++)
                if (g->discards[pp][ii] == win_tile) visible++;
        }
        for (ii = 0; ii < dn; ii++)
            if (g->dora_indicators[ii] == win_tile) visible++;
        visible += clamp_count(g->hands[player][win_tile],
                               MJ_COPIES_MAX);
        if (is_tsumo || !g->pending_chankan) visible--;
        ctx.keppai_visible = visible < 0 ? 0 : visible;
    }
    if (hypo) {
        ctx.ippatsu = ctx.chankan = ctx.haitei = ctx.houtei = 0;
        ctx.tenhou = ctx.chiihou = ctx.rinshan = 0;
        ctx.tsubame_gaeshi = ctx.kanburi = ctx.renhou = 0;
        ctx.first_turn_kan = 0;
        ctx.uradora_count = 0;
        ctx.ura_ind_count = 0;
    }
    /* 役なし・合計0翻以下 (マイナス自作役込み) は han=0 で返る */
    if (!mj_evaluate(&h, &ctx, out) || out->han <= 0) return 0;
    out->actual_uradora_count = ctx.uradora_count;
    out->actual_aka_count = ctx.aka_count;
    /* オープンリーチへの振り込みは役満払い (2026-12-25 本人指示
       「オープンリーチにリーチしてないときに振ったら問題無用で
       役満」)。振り込んだ側がリーチしていないロンだけが対象で、
       槍槓 (捨て牌ではない) は除く。既に役満以上ならそのまま
       (ダブル役満等を下げることはしない)。青天井では13翻役として
       一般役・ドラと複合したまま伸ばす。 */
    if (!is_tsumo && !g->pending_chankan && g->open_riichi[player] &&
        !g->riichi[1 - player] &&
        (g->local_yaku_mask & MJ_LOCAL_OPEN_RIICHI)) {
        out->open_riichi_yakuman = 1;
        if (out->yakuman_count < 1) out->yakuman_count = 1;
        out->is_yakuman = 1;
        if (out->han < 13 * out->yakuman_count)
            out->han = 13 * out->yakuman_count;
        if (!g->aotenjou) {
            out->dora_count = 0;
            out->uradora_count = 0;
            out->aka_count = 0;
        }
        out->ron_points = mj_total_points_ex(out->han, out->fu,
                                             out->yakuman_count,
                                             ctx.is_dealer, 0,
                                             g->aotenjou);
        out->total_points = out->ron_points;
    }
    /* 和了縛り。翻数縛りは役の翻数 (ドラ・裏ドラ・赤ドラを除く) で見る。
     * han にはマイナス自作役が含まれているので縛り判定もマイナス込み。
     * 役満はどの縛りも満たす (役満縛りは役満のみ。青天井で合計13翻
     * 未満でも is_yakuman が維持される役満も含む)。 */
    switch (g->shibari) {
    case MJG_SHIBARI_1HAN:
    case MJG_SHIBARI_2HAN: {
        int yaku_han;
        if (out->is_yakuman) return 1;
        yaku_han = out->han - out->dora_count - out->uradora_count
                 - out->aka_count;
        return yaku_han >= g->shibari;
    }
    case MJG_SHIBARI_MANGAN: {
        long long mangan = ctx.is_dealer ? 12000 : 8000;
        return mj_points_cmp(out->total_points,
                             mj_points_from_ll(mangan)) >= 0;
    }
    case MJG_SHIBARI_YAKUMAN:
        return out->is_yakuman;
    default:
        return 1;
    }
}

/* 捨て牌フリテン: テンパイで、待ち牌が自分の河にある。
   ただし、その牌で実際にロン和了できない場合 (マイナス自作役で
   合計0翻以下になる、縛りを満たさない等) はフリテンにしない
   (DESIGN §4: 和了できない牌は見逃し扱いにしない)。 */
static int discard_furiten(const MjGame *g, int player)
{
    int waits[MJ_RANKS];
    int seen[MJ_RANKS];
    int i, n;
    if (!g || !valid_player(player)) return 0;
    if (g->meld_count[player] < 0 || g->meld_count[player] > 4) return 0;
    if (mj_tile_total(g->hands[player]) != 13 - 3 * g->meld_count[player])
        return 0;
    if (mj_waits_ex(g->hands[player], g->meld_count[player],
                    mjg_max_copies(g), waits) == 0)
        return 0;
    memset(seen, 0, sizeof(seen));
    n = clamp_count(g->discard_count[player], MJG_MAX_DISCARDS);
    /* 鳴かれた捨て牌は河から消えるが、捨て牌フリテンの対象のまま。
       discarded_mask (切った履歴) と河の両方を見る */
    for (i = 0; i < MJ_RANKS; i++)
        if (g->discarded_mask[player] & (1 << i)) seen[i] = 2;
    for (i = 0; i < n; i++) {
        int rank = g->discards[player][i];
        if (valid_rank(rank)) seen[rank] = 2;
    }
    for (i = 0; i < MJ_RANKS; i++) {
        int rank = i;
        int counts[MJ_RANKS];
        MjEvalResult tmp;
        if (!valid_rank(rank) || !waits[rank] || seen[rank] != 2) continue;
        /* 自作役も縛りも無ければ清一色で必ず和了できるので評価を省く
           (描画のたびに呼ばれるため) */
        if (!g->honors && g->custom_count <= 0 &&
            g->shibari == MJG_SHIBARI_NONE)
            return 1;
        memcpy(counts, g->hands[player], sizeof(counts));
        counts[rank]++;
        if (eval_hand(g, player, counts, rank, 0, &tmp)) return 1;
    }
    return 0;
}

int mjg_is_furiten(const MjGame *g, int player)
{
    if (!g || !valid_player(player)) return 0;
    if (g->furiten_riichi[player]) return 1;
    if (g->furiten_same_turn[player]) return 1;
    return discard_furiten(g, player);
}

static void finish_ryuukyoku(MjGame *g)
{
    int p;
    g->phase = MJG_PHASE_OVER;
    g->winner = -1;
    g->win_by_tsumo = 0;
    g->win_points = mj_points_from_ll(0);
    g->kyoutaku_gained = 0;
    g->honba_at_result = g->honba;
    g->honba_points = 0;
    g->kyoutaku_before = g->kyoutaku;
    g->noten_penalty = 0;
    g->shugi_gained = 0;
    g->shugi_points = 0;
    g->shugi_ippatsu = g->shugi_uradora = 0;
    g->shugi_aka = g->shugi_yakuman = 0;
    g->nagashi_points[0] = g->nagashi_points[1] = 0;
    g->scores_before[0] = g->scores[0];
    g->scores_before[1] = g->scores[1];
    for (p = 0; p < MJG_PLAYERS; p++)
        g->tenpai[p] = (mj_shanten(g->hands[p], g->meld_count[p]) == 0);
    /* 流し満貫: 河が全てヤオ九牌で、1枚も鳴かれていない */
    for (p = 0; p < MJG_PLAYERS; p++) {
        int i, dn = clamp_count(g->discard_count[p], MJG_MAX_DISCARDS);
        /* 役満縛りでは流し満貫 (満貫払い) は成立しない */
        int ok = dn > 0 && !g->called_from[p] &&
                 g->shibari != MJG_SHIBARI_YAKUMAN &&
                 !(p == 1 && g->cpu_level == MJG_CPU_NO_TSUMO);
        for (i = 0; i < dn; i++) {
            int r = g->discards[p][i];
            if (r != 0 && r != 8 && r < MJ_SUIT_RANKS) ok = 0;
        }
        g->nagashi[p] = ok;
        if (ok) {
            int pay = (p == g->dealer) ? 12000 : 8000;
            g->nagashi_points[p] = pay;
            g->scores[p] = mj_points_add_ll(g->scores[p], pay);
            g->scores[1 - p] = mj_points_add_ll(g->scores[1 - p], -pay);
        }
    }
    /* ノーテン罰符: 片方だけ聴牌ならノーテンが3000点を払う。
       両者聴牌・両者ノーテンは移動なし。流し満貫が成立した局は
       満貫払いを優先し罰符は付けない。供託は次局へ持ち越す。 */
    if (!g->nagashi[0] && !g->nagashi[1] && g->tenpai[0] != g->tenpai[1]) {
        int tenpai_player = g->tenpai[0] ? 0 : 1;
        g->noten_penalty = 3000;
        g->scores[tenpai_player] =
            mj_points_add_ll(g->scores[tenpai_player], 3000);
        g->scores[1 - tenpai_player] =
            mj_points_add_ll(g->scores[1 - tenpai_player], -3000);
    }
    for (p = 0; p < MJG_PLAYERS; p++)
        g->score_delta[p] = mj_points_sub(g->scores[p], g->scores_before[p]);
    /* 流局で連勝は途切れる (八連荘用) */
    g->win_streak[0] = g->win_streak[1] = 0;
    /* 流局は本場が1つ増えて次局へ (親が替わるかどうかによらない) */
    g->honba++;
}

/* 手番の人のツモを開始する。生牌が尽きていれば流局 */
static void begin_turn(MjGame *g)
{
    int drawn;
    if (!g || !valid_player(g->turn)) return;
    g->wall_pos = clamp_count(g->wall_pos, MJ_WALL_TILES);
    g->live_end = clamp_count(g->live_end, MJ_WALL_TILES);
    if (g->wall_pos >= g->live_end) {
        finish_ryuukyoku(g);
        return;
    }
    if (g->red_wall[g->wall_pos]) g->red_in_hand[g->turn]++;
    drawn = g->wall[g->wall_pos++];
    if (!valid_rank(drawn)) drawn = 0;
    if (g->wall_pos >= g->live_end) g->haitei_turn = g->turn;
    g->hands[g->turn][drawn]++;
    g->drawn_tile = drawn;
    g->drawn_rinshan = 0;
    g->forbidden_discard = -1;
    /* 自分のツモが来たら同巡フリテンは解ける */
    g->furiten_same_turn[g->turn] = 0;
    g->phase = MJG_PHASE_DISCARD;
}


/* 配牌の偏り (-4..4 の9段階)。0なら通常の配牌そのまま。
 * 候補の山を作り、各候補の良さ (score, 0.25単位) に応じた
 * 重みで1つ選ぶ。以前は最良の候補をそのまま採っていたため
 * ±1と±2がほぼ同じ (どちらも天井/底に張り付く) だった。
 * 重みは score が4 (1単位) 上がるごとに約3.3倍になるので、
 * 段階ごとに効き方が分かれる。
 * 両端の外側 (±3, ±4) は係数を倍々 (4, 8) にし、候補の山も
 * 増やす (192 / 768通り) ので、かなり良い/悪いよりさらに
 * 極端な配牌になる。±3以上では受け入れの広さも評価に足し、
 * 聴牌同士でも形の良い手を選ぶ。 */
static int g_bias_self = 0, g_bias_cpu = 0, g_bias_dora = 0;
static int g_bias_aka = 0, g_bias_tsumo = 0;

static int clamp_bias(int v) { return v < -4 ? -4 : (v > 4 ? 4 : v); }

/* 段階 -> 効きの係数。±2までは従来どおり、±3, ±4 は倍々。 */
static int bias_eff(int v)
{
    static const int eff[9] = { -8, -4, -2, -1, 0, 1, 2, 4, 8 };
    return eff[clamp_bias(v) + 4];
}

/* 候補の山の数。極端な段階ほど多く探して珍しい配牌を引く。 */
static int bias_attempts(void)
{
    int m = 0, v[5], i;
    v[0] = g_bias_self; v[1] = g_bias_cpu; v[2] = g_bias_dora;
    v[3] = g_bias_aka; v[4] = g_bias_tsumo;
    for (i = 0; i < 5; i++) {
        int a = v[i] < 0 ? -v[i] : v[i];
        if (a > m) m = a;
    }
    return m >= 4 ? 768 : m == 3 ? 192 : 48;
}

/* 手の形の良さ (対子・搭子の数)。極端な段階で同じシャンテン
 * 同士の優劣を付けるための安い近似。受け入れを全部数えると
 * シャンテン計算が候補ごとに9回増えて重すぎた。 */
static int bias_shape(const int *hand)
{
    int k, n = 0;
    for (k = 0; k < MJ_RANKS; k++) {
        if (hand[k] >= 2) n += 2;
        if (hand[k] >= 3) n += 1;
        if (k + 1 < MJ_RANKS && hand[k] && hand[k + 1]) n += 2;
        if (k + 2 < MJ_RANKS && hand[k] && hand[k + 2]) n += 1;
    }
    return n / 2;
}

void mjg_set_deal_bias(int self, int cpu, int dora, int aka, int tsumo)
{
    g_bias_self = clamp_bias(self);
    g_bias_cpu = clamp_bias(cpu);
    g_bias_dora = clamp_bias(dora);
    g_bias_aka = clamp_bias(aka);
    g_bias_tsumo = clamp_bias(tsumo);
}

/* score に対する重み 1.35^score。極端な段階では score が
 * ±24 を大きく超えるため、整数表の上限で飽和させず double で持つ
 * (飽和するとドラ2枚と4枚が同じ重みになり効きが逆転した)。 */
static double bias_weight(int score)
{
    double w = 1.0;
    int i;
    if (score > 200) score = 200;
    if (score < -200) score = -200;
    for (i = 0; i < score; i++) w *= 1.35;
    for (i = 0; i < -score; i++) w /= 1.35;
    return w;
}

static int bias_score(const MjGame *g, const int *wall,
                      const int *red_wall)
{
    int hand[2][MJ_RANKS];
    int i, score = 0, shanten[2];
    memset(hand, 0, sizeof(hand));
    for (i = 0; i < 13; i++) {
        hand[0][wall[2 * i]]++;
        hand[1][wall[2 * i + 1]]++;
    }
    shanten[0] = mj_shanten(hand[0], 0);
    shanten[1] = mj_shanten(hand[1], 0);
    score += bias_eff(g_bias_self) * (-shanten[0] * 2);
    score += bias_eff(g_bias_cpu) * (-shanten[1] * 2);
    if (g_bias_self >= 3 || g_bias_self <= -3)
        score += (g_bias_self > 0 ? 1 : -1) *
                 (bias_shape(hand[0]) / 4);
    if (g_bias_cpu >= 3 || g_bias_cpu <= -3)
        score += (g_bias_cpu > 0 ? 1 : -1) *
                 (bias_shape(hand[1]) / 4);
    if (g_bias_dora) {
        int dora_n = 0, k;
        for (k = 0; k < g->dora_indicator_count &&
                    k < MJG_MAX_DORA_INDICATORS; k++)
            dora_n += hand[0][mjg_dora_rank(g->dora_indicators[k])];
        score += bias_eff(g_bias_dora) * (dora_n * 2);
    }
    if (g_bias_aka) {
        int aka_n = 0;
        for (i = 0; i < 13; i++) if (red_wall[2 * i]) aka_n++;
        score += bias_eff(g_bias_aka) * (aka_n * 3);
    }
    if (g_bias_tsumo) {
        int useful = 0, first = (g->dealer == 0) ? 26 : 27;
        int draws = (g_bias_tsumo >= 3 || g_bias_tsumo <= -3) ? 6 : 3;
        for (i = 0; i < draws; i++) {
            int pos = first + 2 * i;
            int c[MJ_RANKS];
            if (pos >= g->live_end) break;
            memcpy(c, hand[0], sizeof(c));
            c[wall[pos]]++;
            if (mj_shanten(c, 0) < shanten[0]) useful++;
        }
        /* 有効牌だけ見ると「進む余地の大きい悪い手」が選ばれて
         * ツモを良くするほど配牌が悪く、悪くするほど聴牌だらけに
         * なっていた。手自体の良さも同じ重さで含める。 */
        if (draws > 3)
            /* 極端な段階ではツモ自体の良さを主にする
             * (手の良さが主になると聴牌だらけでツモが進まない) */
            score += bias_eff(g_bias_tsumo) *
                     (useful * 6 - shanten[0] * draws) / draws;
        else
            score += bias_eff(g_bias_tsumo) *
                     (useful - shanten[0] * 2);
    }
    return score;
}

/* 配牌直後 (begin_turn 前) に、山の生牌部分を混ぜ直した候補から
 * 偏り設定に応じた重みで1つ選ぶ。王牌は触らない。 */
static void apply_deal_bias(MjGame *g)
{
    int best_wall[MJ_WALL_TILES], best_red[MJ_WALL_TILES];
    int attempt, i;
    double cum = 0;
    if (!g_bias_self && !g_bias_cpu && !g_bias_dora &&
        !g_bias_aka && !g_bias_tsumo)
        return;
    memcpy(best_wall, g->wall, sizeof(best_wall));
    memcpy(best_red, g->red_wall, sizeof(best_red));
    for (attempt = 0; attempt < bias_attempts(); attempt++) {
        int wall[MJ_WALL_TILES], red[MJ_WALL_TILES];
        int live = g->live_end;
        double w;
        if (live < 26) live = 26;
        if (live > MJ_WALL_TILES) live = MJ_WALL_TILES;
        memcpy(wall, g->wall, sizeof(wall));
        memcpy(red, g->red_wall, sizeof(red));
        if (attempt > 0) {
            for (i = live - 1; i > 0; i--) {
                int j = (int)(rng_next() % (unsigned)(i + 1));
                int t = wall[i]; wall[i] = wall[j]; wall[j] = t;
                t = red[i]; red[i] = red[j]; red[j] = t;
            }
        }
        /* 重み付き貯水池抽選: 候補を全部保持せずに重み比例で選ぶ */
        w = bias_weight(bias_score(g, wall, red));
        cum += w;
        if (attempt == 0 ||
            (rng_next() / 32768.0) * cum < w) {
            memcpy(best_wall, wall, sizeof(best_wall));
            memcpy(best_red, red, sizeof(best_red));
        }
    }
    memcpy(g->wall, best_wall, sizeof(g->wall));
    memcpy(g->red_wall, best_red, sizeof(g->red_wall));
    memset(g->hands, 0, sizeof(g->hands));
    g->red_in_hand[0] = g->red_in_hand[1] = 0;
    g->wall_pos = 0;
    for (i = 0; i < 13; i++) {
        if (g->red_wall[g->wall_pos]) g->red_in_hand[0]++;
        g->hands[0][g->wall[g->wall_pos++]]++;
        if (g->red_wall[g->wall_pos]) g->red_in_hand[1]++;
        g->hands[1][g->wall[g->wall_pos++]]++;
    }
}

static void start_round(MjGame *g, int dealer, unsigned seed)
{
    int wall[MJ_WALL_TILES];
    int i, n = 0;
    int call_enabled0 = g->call_enabled[0];
    int call_enabled1 = g->call_enabled[1];

    dealer = valid_player(dealer) ? dealer : 0;
    g->dealer = dealer;
    g->turn = dealer;
    rng_state = seed ? seed : 1;
    /* 1色の試練: 萬・筒・索は9種、字は字牌7種だけ。
       各種の最大枚数はルールで指定できる (2026-12-25 本人指示
       「すぐ流局するので最大4枚と8枚切替」「字牌以外も対象」
       「最大枚数は自分で好きな数を指定可能に」)。
       既定は数牌4枚 (36枚)・字牌8枚 (56枚) で、指定は3..16枚
       (字牌は配牌の都合で4..16枚)。 */
    g->copies = clamp_copies(g->honors, g->copies);
    g->wall_total = (g->honors ? (MJ_RANKS - MJ_SUIT_RANKS)
                               : MJ_SUIT_RANKS) * g->copies;
    for (i = g->honors ? MJ_SUIT_RANKS : 0;
         i < (g->honors ? MJ_RANKS : MJ_SUIT_RANKS); i++) {
        int k;
        for (k = 0; k < g->copies; k++) wall[n++] = i;
    }
    for (i = n - 1; i > 0; i--) {
        int j = (int)(rng_next() % (unsigned)(i + 1));
        int tmp = wall[i]; wall[i] = wall[j]; wall[j] = tmp;
    }
    memcpy(g->wall, wall, sizeof(wall));
    memset(g->hands, 0, sizeof(g->hands));
    memset(g->melds, 0, sizeof(g->melds));
    g->meld_count[0] = g->meld_count[1] = 0;
    memset(g->discards, 0, sizeof(g->discards));
    g->discard_count[0] = g->discard_count[1] = 0;
    g->riichi[0] = g->riichi[1] = 0;
    g->double_riichi[0] = g->double_riichi[1] = 0;
    g->open_riichi[0] = g->open_riichi[1] = 0;
    g->consecutive_kan[0] = g->consecutive_kan[1] = 0;
    g->first_turn_kan_player = -1;
    /* win_streak は次局へ持ち越す (setup で初期化) */
    g->riichi_discard_index[0] = g->riichi_discard_index[1] = -1;
    g->any_call_made = 0;
    g->ippatsu[0] = g->ippatsu[1] = 0;
    g->called_from[0] = g->called_from[1] = 0;
    g->nagashi[0] = g->nagashi[1] = 0;
    g->haitei_turn = -1;
    g->red_in_hand[0] = g->red_in_hand[1] = 0;
    memset(g->red_meld_count, 0, sizeof(g->red_meld_count));
    memset(g->meld_added_kan, 0, sizeof(g->meld_added_kan));
    memset(g->red_discard, 0, sizeof(g->red_discard));
    memset(g->red_wall, 0, sizeof(g->red_wall));
    if (g->aka_total < 0) g->aka_total = 0;
    if (g->aka_total > MJG_MAX_AKA) g->aka_total = MJG_MAX_AKA;
    if (g->honors) g->aka_total = 0;   /* 字牌に赤5はない */
    g->red_added_kan = 0;
    g->pending_kan_dora = 0;
    g->furiten_same_turn[0] = g->furiten_same_turn[1] = 0;
    g->furiten_riichi[0] = g->furiten_riichi[1] = 0;
    g->discarded_mask[0] = g->discarded_mask[1] = 0;
    g->call_enabled[0] = call_enabled0;
    g->call_enabled[1] = call_enabled1;
    g->drawn_tile = -1;
    g->drawn_rinshan = 0;
    g->last_discard = -1;
    g->last_discarder = -1;
    g->last_discard_riichi_declaration = 0;
    g->last_discard_after_kan = 0;
    g->just_kan_player = -1;
    g->ron_candidate = -1;
    g->call_candidate = -1;
    g->call_options = 0;
    g->chi_count = 0;
    g->forbidden_discard = -1;
    g->pending_chankan = 0;
    g->winner = -1;
    g->win_by_tsumo = 0;
    g->win_tile = -1;
    g->win_points = mj_points_from_ll(0);
    g->kyoutaku_gained = 0;
    g->honba_at_result = g->honba;
    g->honba_points = 0;
    g->kyoutaku_before = g->kyoutaku;
    g->noten_penalty = 0;
    g->shugi_gained = 0;
    g->shugi_points = 0;
    g->shugi_ippatsu = g->shugi_uradora = 0;
    g->shugi_aka = g->shugi_yakuman = 0;
    g->nagashi_points[0] = g->nagashi_points[1] = 0;
    g->scores_before[0] = g->scores[0];
    g->scores_before[1] = g->scores[1];
    g->score_delta[0] = g->score_delta[1] = mj_points_from_ll(0);
    memset(&g->win_result, 0, sizeof(g->win_result));
    g->tenpai[0] = g->tenpai[1] = 0;
    g->wall_pos = 0;
    /* 字牌では配牌26枚の残りがそのまま生牌。王牌は置かない
       (嶺上は生牌末尾から取る既存処理で足りる)。
       数牌は王牌4枚を残すが、各種3枚 (27枚) では配牌+ツモで
       使い切るため王牌なしにする。 */
    g->live_end = (g->honors || g->wall_total < 36)
                ? g->wall_total
                : g->wall_total - MJG_DEAD_WALL;
    g->dead_pos = g->wall_total - 1;
    /* ドラ表示5組 (初回1組+カン4回分) は山を消費せず別デッキ
       (9種x4枚) から表裏合わせて10枚を抽選する。デッキ自体が
       同種4枚までなので、表裏通算でも同種4枚を超えない。
       36枚では配牌26+生牌6+王牌4で使い切るため、表示5組+裏5枚を
       物理牌では確保できない。王牌4枚は生牌を6枚に絞る残し牌として
       維持する。 */
    {
        int deck[MJ_WALL_TILES], dn = 0, k;
        for (i = g->honors ? MJ_SUIT_RANKS : 0;
             i < (g->honors ? MJ_RANKS : MJ_SUIT_RANKS); i++)
            for (k = 0; k < g->copies; k++) deck[dn++] = i;
        for (i = dn - 1; i > 0; i--) {
            int j = (int)(rng_next() % (unsigned)(i + 1));
            int tmp = deck[i]; deck[i] = deck[j]; deck[j] = tmp;
        }
        for (i = 0; i < MJG_MAX_DORA_INDICATORS; i++) {
            g->dora_indicators[i] = deck[2 * i];
            g->ura_indicators[i] = deck[2 * i + 1];
        }
    }
    /* 開始時のドラ表示枚数はルール設定 (なし/1枚/2枚)。
       ドラ増殖ONでは局が進むごとに+1し、開始時は最大4枚まで
       (カンドラで最大5組)。ドラ表示なしでは増殖もしない。 */
    if (g->dora_display < 0) g->dora_display = 0;
    if (g->dora_display > 2) g->dora_display = 2;
    if (g->round_index < 0) g->round_index = 0;
    g->dora_indicator_count = g->dora_display;
    if (g->dora_growth && g->dora_display > 0) {
        g->dora_indicator_count += g->round_index;
        if (g->dora_indicator_count > 4) g->dora_indicator_count = 4;
    }
    /* 赤5は山の中の5 (4枚) のうち aka_total 枚 (位置で同定する)。
       候補位置をシャッフルして先頭から設定枚数ぶんを赤にする。 */
    {
        int red_candidates[MJ_COPIES_MAX], nc = 0, k;
        for (i = 0; i < g->wall_total; i++)
            if (g->wall[i] == 4) red_candidates[nc++] = i;
        for (i = nc - 1; i > 0; i--) {
            int j = (int)(rng_next() % (unsigned)(i + 1));
            int tmp = red_candidates[i];
            red_candidates[i] = red_candidates[j];
            red_candidates[j] = tmp;
        }
        for (k = 0; k < g->aka_total && k < nc; k++)
            g->red_wall[red_candidates[k]] = 1;
    }
    for (i = 0; i < 13; i++) {
        if (g->red_wall[g->wall_pos]) g->red_in_hand[0]++;
        g->hands[0][g->wall[g->wall_pos++]]++;
        if (g->red_wall[g->wall_pos]) g->red_in_hand[1]++;
        g->hands[1][g->wall[g->wall_pos++]]++;
    }
    apply_deal_bias(g);
    begin_turn(g);
}

/* 対局全体の初期化 (点数・供託・ルール既定値)。局はまだ始めない */
static void setup_common(MjGame *g, MjSuit suit, int aotenjou, int aka_total)
{
    memset(g, 0, sizeof(*g));
    g->suit = (suit == MJ_SUIT_MAN || suit == MJ_SUIT_PIN ||
               suit == MJ_SUIT_SOU) ? suit : MJ_SUIT_SOU;
    g->aotenjou = !!aotenjou;
    g->aka_total = aka_total;   /* 範囲外は start_round で丸める */
    g->naki_rule = MJG_NAKI_ARI;
    g->dora_display = 1;
    g->shibari = MJG_SHIBARI_NONE;
    g->match_length = MJG_LENGTH_TONPU;
    g->tobi_nashi = 0;
    g->dora_growth = 0;
    g->shugi = 0;
    g->cpu_level = MJG_CPU_NORMAL;
    g->copies = MJ_MAX_COPIES;
    g->round_index = 0;
    g->shugi_chips[0] = g->shugi_chips[1] = 0;
    g->local_yaku_mask = 0;
    g->scores[0] = g->scores[1] = mj_points_from_ll(
        aotenjou ? MJG_AOTENJOU_START_SCORE : MJG_START_SCORE);
    g->kyoutaku = 0;
    g->honba = 0;
    g->call_enabled[0] = 1;
    g->call_enabled[1] = 1;
}

void mjg_setup_ex2(MjGame *g, MjSuit suit, int dealer, unsigned seed,
                   int aotenjou, int aka_total)
{
    if (!g) return;
    setup_common(g, suit, aotenjou, aka_total);
    start_round(g, dealer, seed);
}

void mjg_setup_rules(MjGame *g, MjSuit suit, int dealer, unsigned seed,
                     const MjgRules *rules)
{
    static const MjgRules defaults = {
        MJG_NAKI_ARI, 1, MJG_DEFAULT_AKA, 0, MJG_SHIBARI_NONE,
        MJG_LENGTH_TONPU, 0, 0, 0, 0, MJ_MAX_COPIES,
        MJG_CPU_NORMAL, 0, NULL, 0
    };
    if (!g) return;
    if (!rules) rules = &defaults;
    setup_common(g, suit, rules->aotenjou, rules->aka_total);
    g->naki_rule = rules->naki < MJG_NAKI_ARI ? MJG_NAKI_ARI
                 : rules->naki > MJG_NAKI_NASHI ? MJG_NAKI_NASHI
                 : rules->naki;
    g->dora_display = rules->dora_display;  /* 範囲外は start_round で丸める */
    g->shibari = rules->shibari < MJG_SHIBARI_NONE ? MJG_SHIBARI_NONE
               : rules->shibari > MJG_SHIBARI_YAKUMAN ? MJG_SHIBARI_YAKUMAN
               : rules->shibari;
    g->match_length = rules->match_length < MJG_LENGTH_ONE
                    ? MJG_LENGTH_ONE
                    : rules->match_length > MJG_LENGTH_ENDLESS
                    ? MJG_LENGTH_ENDLESS : rules->match_length;
    g->tobi_nashi = !!rules->tobi_nashi;
    g->dora_growth = !!rules->dora_growth;
    g->shugi = !!rules->shugi;
    g->honors = !!rules->honors;
    g->cpu_level = rules->cpu_level < 0 ? MJG_CPU_NORMAL
                 : rules->cpu_level > MJG_CPU_NO_TSUMO
                       ? MJG_CPU_NO_TSUMO
                 : rules->cpu_level;
    g->copies = clamp_copies(g->honors, rules->copies);
    g->round_index = 0;
    g->shugi_chips[0] = g->shugi_chips[1] = 0;
    g->local_yaku_mask = rules->local_yaku_mask & MJ_LOCAL_ALL;
    /* 自作役はポインタ+件数だけ保持する (一覧の寿命は UI 側。
       次局でも start_round は触らないので保持される) */
    g->custom = rules->custom;
    g->custom_count = rules->custom_count;
    if (!g->custom || g->custom_count < 0) g->custom_count = 0;
    if (g->custom_count > CUSTOM_YAKU_MAX)
        g->custom_count = CUSTOM_YAKU_MAX;
    start_round(g, dealer, seed);
}

void mjg_setup_ex(MjGame *g, MjSuit suit, int dealer, unsigned seed,
                  int aotenjou)
{
    mjg_setup_ex2(g, suit, dealer, seed, aotenjou, MJG_DEFAULT_AKA);
}

void mjg_setup(MjGame *g, MjSuit suit, int dealer, unsigned seed)
{
    mjg_setup_ex(g, suit, dealer, seed, 0);
}

void mjg_next_round(MjGame *g, int dealer, unsigned seed)
{
    if (!g) return;
    start_round(g, dealer, seed);
}

static int eval_hand(const MjGame *g, int player, const int counts[MJ_RANKS],
                     int win_tile, int is_tsumo, MjEvalResult *out)
{
    return eval_hand_ex(g, player, counts, win_tile, is_tsumo, out, 0);
}

/* 役満チャンス/確定判定。0=なし 1=チャンス 2=確定 (3・4人と同仕様) */
int mjg_yakuman_state(const MjGame *g, int player)
{
    int waits[MJ_RANKS], i, total = 0, any_win = 0;
    int all_yakuman = 1, any_chance = 0, furiten, ura_max = 0, max_count = 0;
    if (!g || !valid_player(player)) return 0;
    for (i = 0; i < MJ_RANKS; i++) {
        total += g->hands[player][i];
        if (g->hands[player][i] > max_count)
            max_count = g->hands[player][i];
    }
    if (total != 13 - 3 * clamp_count(g->meld_count[player], 4)) return 0;
    if (!mj_waits_ex(g->hands[player],
                     clamp_count(g->meld_count[player], 4),
                     mjg_max_copies(g), waits))
        return 0;
    furiten = mjg_is_furiten(g, player);
    if (g->riichi[player]) {
        int dn = clamp_count(g->dora_indicator_count,
                             MJG_MAX_DORA_INDICATORS);
        ura_max = dn * (max_count > 4 ? 4 : max_count);
    }
    for (i = 0; i < MJ_RANKS; i++) {
        int method;
        if (!waits[i]) continue;
        for (method = 0; method < 2; method++) {
            int counts[MJ_RANKS];
            MjEvalResult r;
            int yakuman;
            if (method == 0 && furiten) continue;
            memcpy(counts, g->hands[player], sizeof(counts));
            counts[i]++;
            if (!eval_hand_ex(g, player, counts, i, method, &r, 1))
                continue;
            any_win = 1;
            yakuman = r.yakuman_count > 0 || r.han >= 13;
            if (!yakuman) {
                all_yakuman = 0;
                if (r.han + (g->ippatsu[player] ? 1 : 0) + ura_max >= 13)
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

int mjg_can_tsumo(const MjGame *g, MjEvalResult *out)
{
    MjEvalResult tmp;
    if (!g || !valid_player(g->turn)) return 0;
    if (g->phase != MJG_PHASE_DISCARD) return 0;
    if (!valid_rank(g->drawn_tile)) return 0;  /* 鳴き直後はツモ和了不可 */
    if (!eval_hand(g, g->turn, g->hands[g->turn], g->drawn_tile, 1, &tmp))
        return 0;
    if (out) *out = tmp;
    return 1;
}

/* ロン可能か (役あり・フリテンでない)。phase は問わない内部版 */
static int ron_possible(const MjGame *g, int player, int tile,
                        MjEvalResult *out)
{
    MjEvalResult tmp;
    int counts[MJ_RANKS];
    if (!g || !valid_player(player) || !valid_rank(tile)) return 0;
    if (mjg_is_furiten(g, player)) return 0;
    memcpy(counts, g->hands[player], sizeof(counts));
    counts[tile]++;
    if (!eval_hand(g, player, counts, tile, 0, &tmp)) return 0;
    if (out) *out = tmp;
    return 1;
}

int mjg_can_ron(const MjGame *g, MjEvalResult *out)
{
    if (!g) return 0;
    if (g->phase != MJG_PHASE_RON_CHECK) return 0;
    if (!(g->call_options & MJG_CALL_RON)) return 0;
    return ron_possible(g, g->call_candidate, g->last_discard, out);
}

int mjg_can_riichi(const MjGame *g)
{
    int r, me;
    if (!g || !valid_player(g->turn)) return 0;
    me = g->turn;
    if (g->phase != MJG_PHASE_DISCARD) return 0;
    if (!valid_rank(g->drawn_tile)) return 0;
    if (g->meld_count[me] < 0 || g->meld_count[me] > 4) return 0;
    if (g->riichi[me]) return 0;
    if (!mjg_is_menzen(g, me)) return 0;
    if (mj_points_cmp(g->scores[me], mj_points_from_ll(1000)) < 0) return 0;
    if (mjg_wall_remaining(g) < 1) return 0;
    for (r = 0; r < MJ_RANKS; r++) {
        int counts[MJ_RANKS];
        if (g->hands[me][r] == 0) continue;
        memcpy(counts, g->hands[me], sizeof(counts));
        counts[r]--;
        if (mj_shanten(counts, g->meld_count[me]) == 0) return 1;
    }
    return 0;
}

/* 捨て牌に対する相手の選択肢を計算し、あれば RON_CHECK へ */
static void after_discard(MjGame *g, int discarder, int rank)
{
    int opp;
    if (!g || !valid_player(discarder) || !valid_rank(rank)) return;
    opp = 1 - discarder;
    int options = 0;
    int i;

    g->chi_count = 0;
    if (ron_possible(g, opp, rank, NULL)) options |= MJG_CALL_RON;
    /* 鳴きルールが「あり」の時だけポン・チー・大明槓の選択肢を出す
       (暗槓のみ/なしではロンだけ)。鳴きなしトグル (自分のみ) とは別軸 */
    if (g->naki_rule == MJG_NAKI_ARI &&
        !g->riichi[opp] && g->call_enabled[opp] &&
        g->meld_count[opp] >= 0 && g->meld_count[opp] < 4) {
        if (g->hands[opp][rank] >= 2) options |= MJG_CALL_PON;
        if (g->hands[opp][rank] >= 3) options |= MJG_CALL_KAN;
        for (i = rank - 2; i <= rank; i++) {
            if (i < 0 || i > 6) continue;
            {
                int ok = 1, k;
                for (k = 0; k < 3; k++) {
                    if (i + k == rank) continue;
                    if (g->hands[opp][i + k] == 0) ok = 0;
                }
                if (ok) {
                    options |= MJG_CALL_CHI;
                    g->chi_starts[g->chi_count++] = i;
                }
            }
        }
    }
    /* 後乗りカンドラ: ロンが無ければ捨て牌成立でめくる。
       ロン候補がいる時は見送り/鳴きの確定後にめくる */
    if (!(options & MJG_CALL_RON)) reveal_pending_kan_dora(g);
    if (options) {
        g->call_candidate = opp;
        g->ron_candidate = opp;
        g->call_options = options;
        g->phase = MJG_PHASE_RON_CHECK;
        return;
    }
    g->turn = opp;
    begin_turn(g);
}

static int do_discard(MjGame *g, int rank, int is_riichi_declaration)
{
    int me;
    if (!g || !valid_player(g->turn)) return 0;
    me = g->turn;
    if (g->phase != MJG_PHASE_DISCARD) return 0;
    if (!valid_rank(rank)) return 0;
    if (g->discard_count[me] < 0 ||
        g->discard_count[me] >= MJG_MAX_DISCARDS) return 0;
    if (g->hands[me][rank] <= 0) return 0;
    if (g->riichi[me] && !is_riichi_declaration && rank != g->drawn_tile)
        return 0;   /* リーチ後はツモ切り固定 */
    if (rank == g->forbidden_discard) {
        /* 食い替え禁止。ただし他に切れる牌が無い場合は許可 */
        int r, other = 0;
        for (r = 0; r < MJ_RANKS; r++)
            if (r != rank && g->hands[me][r] > 0) other = 1;
        if (other) return 0;
    }

    g->hands[me][rank]--;
    if (rank == 4 && g->red_in_hand[me] > 0) {
        /* 赤5を切る時は赤から切る扱い (牌選択は数字単位のため) */
        g->red_in_hand[me]--;
        g->red_discard[me][g->discard_count[me]] = 1;
    }
    if (is_riichi_declaration)
        g->riichi_discard_index[me] = g->discard_count[me];
    g->discards[me][g->discard_count[me]++] = rank;
    g->discarded_mask[me] |= (1 << rank);
    /* リーチ宣言後の自分の捨て牌で一発は終わる */
    if (g->riichi[me] && !is_riichi_declaration) g->ippatsu[me] = 0;
    g->last_discard = rank;
    g->last_discarder = me;
    g->last_discard_riichi_declaration = !!is_riichi_declaration;
    g->last_discard_after_kan = (g->just_kan_player == me);
    g->just_kan_player = -1;
    /* 捨て牌で連続槓は途切れる。第1巡槓の嶺上和了機会もここで終わる
       (嶺上ツモ和了の判定は捨て牌前に済んでいる) */
    g->consecutive_kan[me] = 0;
    if (g->first_turn_kan_player == me) g->first_turn_kan_player = -1;
    g->drawn_tile = -1;
    g->drawn_rinshan = 0;
    g->forbidden_discard = -1;
    g->pending_chankan = 0;
    after_discard(g, me, rank);
    return 1;
}

int mjg_discard(MjGame *g, int rank)
{
    return do_discard(g, rank, 0);
}

int mjg_riichi_discards(const MjGame *g, int out[MJ_RANKS])
{
    int r, n = 0, me;
    if (!out) return 0;
    for (r = 0; r < MJ_RANKS; r++) out[r] = 0;
    if (!g || !valid_player(g->turn)) return 0;
    me = g->turn;
    if (!mjg_can_riichi(g)) return 0;
    for (r = 0; r < MJ_RANKS; r++) {
        int counts[MJ_RANKS];
        if (g->hands[me][r] == 0) continue;
        memcpy(counts, g->hands[me], sizeof(counts));
        counts[r]--;
        if (mj_shanten(counts, g->meld_count[me]) == 0) { out[r] = 1; n++; }
    }
    return n;
}

int mjg_declare_riichi_with_open(MjGame *g, int rank, int open_riichi)
{
    int ok[MJ_RANKS], me;
    if (!g || !valid_player(g->turn)) return 0;
    me = g->turn;
    if (!valid_rank(rank)) return 0;
    if (!mjg_riichi_discards(g, ok) || !ok[rank]) return 0;
    g->scores[me] = mj_points_add_ll(g->scores[me], -1000);
    g->kyoutaku++;
    g->riichi[me] = 1;
    g->open_riichi[me] = !!open_riichi;
    /* ダブルリーチ: 鳴きなしの第一打で宣言 */
    g->double_riichi[me] =
        (g->discard_count[me] == 0 && !g->any_call_made);
    g->ippatsu[me] = 1;
    return do_discard(g, rank, 1);
}

int mjg_declare_riichi_with(MjGame *g, int rank)
{
    return mjg_declare_riichi_with_open(g, rank, 0);
}

int mjg_declare_riichi(MjGame *g, int *out_rank)
{
    int discard, sh, uk, me;
    if (!g || !valid_player(g->turn)) return 0;
    me = g->turn;
    if (!mjg_can_riichi(g)) return 0;
    if (!mj_best_discard_ex(g->hands[me], g->meld_count[me],
                            mjg_max_copies(g), &discard, &sh, &uk))
        return 0;
    if (sh != 0) return 0;
    g->scores[me] = mj_points_add_ll(g->scores[me], -1000);
    g->kyoutaku++;
    g->riichi[me] = 1;
    g->open_riichi[me] = 0;
    g->double_riichi[me] =
        (g->discard_count[me] == 0 && !g->any_call_made);
    g->ippatsu[me] = 1;
    if (out_rank) *out_rank = discard;
    return do_discard(g, discard, 1);
}

static void apply_win(MjGame *g, int winner, int is_tsumo, int win_tile,
                      const MjEvalResult *r)
{
    int loser;
    if (!g || !valid_player(winner) || !r) return;
    loser = 1 - winner;
    int p;
    /* 二人打ち: ロン・ツモとも相手が総点数 (total_points) を全額支払う。
       ツモの各自支払い (tsumo_all 等) は四人打ちの内訳なので使わない。
       例: 役満は親48000/子32000、親満貫ツモは4000オールではなく12000。
       本場は300点/本場を相手が全額負担する (ロン・ツモ共通)。 */
    MjPoints pay = r->total_points;
    g->scores_before[0] = g->scores[0];
    g->scores_before[1] = g->scores[1];
    g->honba_at_result = g->honba;
    g->honba_points = 300 * g->honba;
    g->kyoutaku_before = g->kyoutaku;
    g->noten_penalty = 0;
    g->nagashi_points[0] = g->nagashi_points[1] = 0;
    /* 祝儀: 一発・裏ドラ・赤ドラ各1枚、役満は倍数x10枚。
       1枚2000点を相手から受け取り、点数へ合算する (別建てにしない)。
       青天井でも祝儀は固定2000点/枚。 */
    g->shugi_ippatsu = (r->yaku_mask & MJ_YAKU_IPPATSU) ? 1 : 0;
    g->shugi_uradora = r->actual_uradora_count > 0
                     ? r->actual_uradora_count : 0;
    g->shugi_aka = r->actual_aka_count > 0 ? r->actual_aka_count : 0;
    g->shugi_yakuman = r->is_yakuman && r->yakuman_count > 0
                     ? 10 * r->yakuman_count : 0;
    g->shugi_gained = g->shugi ? g->shugi_ippatsu + g->shugi_uradora
                               + g->shugi_aka + g->shugi_yakuman : 0;
    if (!g->shugi) {
        g->shugi_ippatsu = g->shugi_uradora = 0;
        g->shugi_aka = g->shugi_yakuman = 0;
    }
    g->shugi_points = g->shugi_gained * 2000;
    g->shugi_chips[winner] += g->shugi_gained;
    g->scores[winner] = mj_points_add(g->scores[winner], pay);
    g->scores[loser] = mj_points_sub(g->scores[loser], pay);
    g->scores[winner] = mj_points_add_ll(g->scores[winner],
                                         g->honba_points);
    g->scores[loser] = mj_points_add_ll(g->scores[loser],
                                        -g->honba_points);
    if (g->shugi_points > 0) {
        g->scores[winner] = mj_points_add_ll(g->scores[winner],
                                             g->shugi_points);
        g->scores[loser] = mj_points_add_ll(g->scores[loser],
                                            -g->shugi_points);
    }
    g->win_points = pay;
    g->kyoutaku_gained = g->kyoutaku * 1000;
    g->scores[winner] = mj_points_add_ll(g->scores[winner],
                                         g->kyoutaku_gained);
    g->kyoutaku = 0;
    for (p = 0; p < MJG_PLAYERS; p++)
        g->score_delta[p] = mj_points_sub(g->scores[p], g->scores_before[p]);
    /* 親の和了は連荘で本場+1、子の和了は親交代で本場0に戻る */
    g->honba = (winner == g->dealer) ? g->honba + 1 : 0;
    /* 連勝数 (八連荘用): 勝者は+1、敗者はリセット。次局へ持ち越す */
    g->win_streak[winner]++;
    g->win_streak[loser] = 0;
    g->winner = winner;
    g->win_by_tsumo = is_tsumo;
    g->win_tile = win_tile;
    g->win_result = *r;
    g->phase = MJG_PHASE_OVER;
}

int mjg_do_tsumo(MjGame *g)
{
    MjEvalResult r;
    if (!mjg_can_tsumo(g, &r)) return 0;
    apply_win(g, g->turn, 1, g->drawn_tile, &r);
    return 1;
}

int mjg_do_ron(MjGame *g)
{
    MjEvalResult r;
    if (!mjg_can_ron(g, &r)) return 0;
    /* リーチ宣言牌でロンされたら宣言は不成立で、供託1000点は
       宣言者へ戻る (雀魂・天鳳共通。燕返しの時も同じ) */
    if (g->last_discard_riichi_declaration && !g->pending_chankan &&
        valid_player(g->last_discarder) && g->kyoutaku > 0) {
        g->kyoutaku--;
        g->scores[g->last_discarder] =
            mj_points_add_ll(g->scores[g->last_discarder], 1000);
        g->riichi[g->last_discarder] = 0;
        g->double_riichi[g->last_discarder] = 0;
        g->open_riichi[g->last_discarder] = 0;
        g->ippatsu[g->last_discarder] = 0;
    }
    apply_win(g, g->call_candidate, 0, g->last_discard, &r);
    return 1;
}

/* 河の末尾 (鳴いた牌) を取り除く。鳴いた牌が赤5なら 1 */
static int take_last_discard(MjGame *g)
{
    int d, was_red = 0;
    if (!g || !valid_player(g->last_discarder)) return 0;
    d = g->last_discarder;
    if (g->discard_count[d] > 0 &&
        g->discard_count[d] <= MJG_MAX_DISCARDS &&
        g->discards[d][g->discard_count[d] - 1] == g->last_discard) {
        if (g->red_discard[d][g->discard_count[d] - 1]) {
            was_red = 1;
            g->red_discard[d][g->discard_count[d] - 1] = 0;
        }
        g->discard_count[d]--;
    }
    g->called_from[d] = 1;  /* 流し満貫不成立 */
    return was_red;
}

/* カン後の嶺上ツモ。reveal_now=1 は暗槓 (即乗り)、
   0 は大明槓・加槓 (後乗り: 捨て牌後にめくる) */
static void kan_rinshan(MjGame *g, int player, int reveal_now)
{
    int tile;
    if (!g || !valid_player(player)) return;
    g->dora_indicator_count =
        clamp_count(g->dora_indicator_count, MJG_MAX_DORA_INDICATORS);
    g->wall_pos = clamp_count(g->wall_pos, MJ_WALL_TILES);
    g->live_end = clamp_count(g->live_end, MJ_WALL_TILES);
    if (reveal_now) {
        if (g->dora_display > 0 &&
            g->dora_indicator_count < MJG_MAX_DORA_INDICATORS)
            g->dora_indicator_count++;
    } else if (g->pending_kan_dora < MJG_MAX_DORA_INDICATORS) {
        if (g->pending_kan_dora < 0) g->pending_kan_dora = 0;
        g->pending_kan_dora++;
    }
    if (g->wall_pos < g->live_end) {
        int idx = --g->live_end;    /* 嶺上は生牌末尾から */
        if (g->red_wall[idx]) g->red_in_hand[player]++;
        tile = g->wall[idx];
        if (!valid_rank(tile)) tile = 0;
    } else {
        finish_ryuukyoku(g);
        return;
    }
    g->hands[player][tile]++;
    g->turn = player;
    g->drawn_tile = tile;
    g->drawn_rinshan = 1;
    /* 連続槓カウント (連開花用)。捨て牌・鳴きでリセットされ、
       嶺上ツモ和了の判定時には保持されている */
    g->consecutive_kan[player]++;
    g->just_kan_player = player;   /* 次の打牌が槓振りの対象になる */
    g->forbidden_discard = -1;
    /* 同巡フリテンは嶺上ツモでは解けない (ロン牌を大明槓した場合に
       直前で立てたフリテンを消してしまうため)。解けるのは通常の
       自分のツモ (begin_turn) のみ */
    g->phase = MJG_PHASE_DISCARD;
}

/* 第1巡の槓か (頭槓和用)。鳴きが一切なく、自分の捨て牌がまだ無く、
   両者の捨て牌合計が1枚以下なら第1巡。槓の実行前に呼ぶこと
   (add_meld が any_call_made を立てるため)。嶺上和了せず捨てたら
   do_discard で消える */
static void note_first_turn_kan(MjGame *g, int player)
{
    if (!g || !valid_player(player)) return;
    if (g->first_turn_kan_player != -1) return;
    if (g->any_call_made) return;
    if (g->discard_count[player] != 0) return;
    if (g->discard_count[0] + g->discard_count[1] > 1) return;
    g->first_turn_kan_player = player;
}

static void add_meld(MjGame *g, int player, MjMeldKind kind, int rank)
{
    /* 容量ガード: melds[4] をあふれさせない (呼び出し側でも事前確認) */
    if (!g || !valid_player(player)) return;
    if (g->meld_count[player] < 0 || g->meld_count[player] >= 4) return;
    if (kind == MJ_MELD_CHI) {
        if (rank < 0 || rank > 6) return;
    } else if (kind == MJ_MELD_PON || kind == MJ_MELD_KAN_OPEN ||
               kind == MJ_MELD_KAN_CLOSED) {
        if (!valid_rank(rank)) return;
    } else {
        return;
    }
    g->any_call_made = 1;   /* ダブルリーチ不成立条件 */
    g->ippatsu[0] = g->ippatsu[1] = 0;  /* 鳴きで一発消滅 */
    g->meld_added_kan[player][g->meld_count[player]] = 0;
    MjMeld *m = &g->melds[player][g->meld_count[player]++];
    m->kind = kind;
    m->rank = rank;
    m->closed = (kind == MJ_MELD_KAN_CLOSED);
}

/* 手牌から副露へ移る5のうち赤を数えて副露側へ移す。
   hand_fives は手牌から使う5の枚数、discard_red は鳴いた牌が赤5なら1。
   赤から使う扱いなので、手牌の赤は使った5の枚数ぶんまで移る。 */
static void move_red_to_meld(MjGame *g, int me, int meld_index,
                             int hand_fives, int discard_red)
{
    int from_hand;
    if (!g || !valid_player(me)) return;
    if (meld_index < 0 || meld_index >= 4) return;
    if (hand_fives < 0) hand_fives = 0;
    if (hand_fives > MJ_MAX_COPIES) hand_fives = MJ_MAX_COPIES;
    if (g->red_in_hand[me] < 0) g->red_in_hand[me] = 0;
    from_hand = g->red_in_hand[me] < hand_fives
                  ? g->red_in_hand[me] : hand_fives;
    g->red_in_hand[me] -= from_hand;
    g->red_meld_count[me][meld_index] += from_hand + (discard_red ? 1 : 0);
}

int mjg_do_pon(MjGame *g)
{
    int me, rank;
    if (!g) return 0;
    if (g->phase != MJG_PHASE_RON_CHECK) return 0;
    if (!(g->call_options & MJG_CALL_PON)) return 0;
    me = g->call_candidate;
    rank = g->last_discard;
    if (!valid_player(me) || !valid_rank(rank)) return 0;
    if (g->meld_count[me] < 0 || g->meld_count[me] >= 4) return 0;
    if (g->hands[me][rank] < 2) return 0;
    /* ロンできる牌を鳴いた場合も同巡フリテンになる */
    if (g->call_options & MJG_CALL_RON) {
        g->furiten_same_turn[me] = 1;
        if (g->riichi[me]) g->furiten_riichi[me] = 1;
    }
    reveal_pending_kan_dora(g);
    g->consecutive_kan[0] = g->consecutive_kan[1] = 0;
    g->first_turn_kan_player = -1;
    g->hands[me][rank] -= 2;
    add_meld(g, me, MJ_MELD_PON, rank);
    move_red_to_meld(g, me, g->meld_count[me] - 1,
                     rank == 4 ? 2 : 0, take_last_discard(g));
    g->turn = me;
    g->drawn_tile = -1;
    g->drawn_rinshan = 0;
    g->forbidden_discard = rank;
    g->call_options = 0;
    g->phase = MJG_PHASE_DISCARD;
    return 1;
}

int mjg_do_chi(MjGame *g, int start_rank)
{
    int me, rank, i, ok = 0, chi_n;
    if (!g) return 0;
    if (g->phase != MJG_PHASE_RON_CHECK) return 0;
    if (!(g->call_options & MJG_CALL_CHI)) return 0;
    if (start_rank < 0 || start_rank > 6) return 0;
    chi_n = clamp_count(g->chi_count, 3);
    for (i = 0; i < chi_n; i++)
        if (g->chi_starts[i] == start_rank) ok = 1;
    if (!ok) return 0;
    me = g->call_candidate;
    rank = g->last_discard;
    if (!valid_player(me) || !valid_rank(rank)) return 0;
    if (g->meld_count[me] < 0 || g->meld_count[me] >= 4) return 0;
    for (i = 0; i < 3; i++)
        if (start_rank + i != rank && g->hands[me][start_rank + i] < 1)
            return 0;
    if (g->call_options & MJG_CALL_RON) {
        g->furiten_same_turn[me] = 1;
        if (g->riichi[me]) g->furiten_riichi[me] = 1;
    }
    for (i = 0; i < 3; i++) {
        if (start_rank + i == rank) continue;
        g->hands[me][start_rank + i]--;
    }
    reveal_pending_kan_dora(g);
    g->consecutive_kan[0] = g->consecutive_kan[1] = 0;
    g->first_turn_kan_player = -1;
    add_meld(g, me, MJ_MELD_CHI, start_rank);
    move_red_to_meld(g, me, g->meld_count[me] - 1,
                     (start_rank <= 4 && 4 <= start_rank + 2 && rank != 4)
                         ? 1 : 0,
                     take_last_discard(g));
    g->turn = me;
    g->drawn_tile = -1;
    g->drawn_rinshan = 0;
    g->forbidden_discard = rank;
    g->call_options = 0;
    g->phase = MJG_PHASE_DISCARD;
    return 1;
}

int mjg_do_kan_open(MjGame *g)
{
    int me, rank;
    if (!g) return 0;
    if (g->phase != MJG_PHASE_RON_CHECK) return 0;
    if (!(g->call_options & MJG_CALL_KAN)) return 0;
    me = g->call_candidate;
    rank = g->last_discard;
    if (!valid_player(me) || !valid_rank(rank)) return 0;
    if (g->meld_count[me] < 0 || g->meld_count[me] >= 4) return 0;
    if (g->hands[me][rank] < 3) return 0;
    if (g->call_options & MJG_CALL_RON) {
        g->furiten_same_turn[me] = 1;
        if (g->riichi[me]) g->furiten_riichi[me] = 1;
    }
    reveal_pending_kan_dora(g);
    note_first_turn_kan(g, me);
    g->hands[me][rank] -= 3;
    add_meld(g, me, MJ_MELD_KAN_OPEN, rank);
    move_red_to_meld(g, me, g->meld_count[me] - 1,
                     rank == 4 ? 3 : 0, take_last_discard(g));
    g->call_options = 0;
    kan_rinshan(g, me, 0);   /* 大明槓は後乗り */
    return 1;
}

int mjg_decline_call(MjGame *g)
{
    int me;
    if (!g) return 0;
    if (g->phase != MJG_PHASE_RON_CHECK) return 0;
    me = g->call_candidate;
    if (!valid_player(me)) return 0;
    if (g->call_options & MJG_CALL_RON) {
        /* ロン見逃し: 同巡フリテン。リーチ後はその局ずっとフリテン */
        g->furiten_same_turn[me] = 1;
        if (g->riichi[me]) g->furiten_riichi[me] = 1;
    }
    g->call_options = 0;
    g->call_candidate = -1;
    g->ron_candidate = -1;
    if (g->pending_chankan) {
        /* 槍槓見逃し: 加槓した人の嶺上ツモへ */
        int kan_player = 1 - me;
        g->pending_chankan = 0;
        g->red_added_kan = 0;
        kan_rinshan(g, kan_player, 0);  /* 加槓は後乗り */
        return 1;
    }
    reveal_pending_kan_dora(g);
    g->turn = me;
    begin_turn(g);
    return 1;
}

int mjg_decline_ron(MjGame *g)
{
    return mjg_decline_call(g);
}

int mjg_kan_options(const MjGame *g, int out_ranks[MJ_RANKS])
{
    int me, r, n = 0;
    if (!g || !out_ranks || !valid_player(g->turn)) return 0;
    me = g->turn;
    if (g->phase != MJG_PHASE_DISCARD) return 0;
    if (!valid_rank(g->drawn_tile)) return 0;
    if (g->meld_count[me] < 0 || g->meld_count[me] > 4) return 0;
    if (g->naki_rule == MJG_NAKI_NASHI) return 0;  /* カンも不可 */
    for (r = 0; r < MJ_RANKS; r++) {
        int added = 0, i;
        if (g->hands[me][r] >= 4 && g->meld_count[me] < 4) {
            /* 暗槓。リーチ中は待ちが変わらない場合のみ */
            if (g->riichi[me]) {
                int before[MJ_RANKS], after_counts[MJ_RANKS], after[MJ_RANKS];
                int wb, wa, same = 1;
                memcpy(after_counts, g->hands[me], sizeof(after_counts));
                /* 待ちは13枚形で比較: ツモ牌を除いた形と、カン後の形 */
                after_counts[g->drawn_tile]--;
                wb = mj_waits_ex(after_counts, g->meld_count[me],
                                 mjg_max_copies(g), before);
                memcpy(after_counts, g->hands[me], sizeof(after_counts));
                after_counts[r] -= 4;
                wa = mj_waits_ex(after_counts, g->meld_count[me] + 1,
                                 mjg_max_copies(g), after);
                if (wb != wa) same = 0;
                for (i = 0; i < MJ_RANKS; i++)
                    if (before[i] != after[i]) same = 0;
                if (!same) continue;
            }
            out_ranks[n++] = r;
            continue;
        }
        if (g->riichi[me]) continue;
        if (g->naki_rule != MJG_NAKI_ARI) continue;  /* 加槓は鳴きありのみ */
        for (i = 0; i < clamp_count(g->meld_count[me], 4); i++)
            if (g->melds[me][i].kind == MJ_MELD_PON &&
                g->melds[me][i].rank == r && g->hands[me][r] >= 1)
                added = 1;
        if (added) out_ranks[n++] = r;
    }
    return n;
}

int mjg_do_kan_closed(MjGame *g, int rank)
{
    int me, opts[MJ_RANKS], n, i, ok = 0;
    if (!g || !valid_player(g->turn) || !valid_rank(rank)) return 0;
    me = g->turn;
    if (g->meld_count[me] < 0 || g->meld_count[me] >= 4) return 0;
    n = mjg_kan_options(g, opts);
    for (i = 0; i < n; i++) if (opts[i] == rank) ok = 1;
    if (!ok || g->hands[me][rank] < 4) return 0;
    note_first_turn_kan(g, me);
    g->hands[me][rank] -= 4;
    add_meld(g, me, MJ_MELD_KAN_CLOSED, rank);
    if (rank == 4)
        move_red_to_meld(g, me, g->meld_count[me] - 1, 4, 0);
    kan_rinshan(g, me, 1);   /* 暗槓は即乗り */
    return 1;
}

int mjg_do_kan_added(MjGame *g, int rank)
{
    int me, opp, i;
    if (!g || !valid_player(g->turn) || !valid_rank(rank)) return 0;
    me = g->turn;
    if (g->naki_rule != MJG_NAKI_ARI) return 0;
    if (g->phase != MJG_PHASE_DISCARD || !valid_rank(g->drawn_tile)) return 0;
    if (g->riichi[me]) return 0;
    if (g->hands[me][rank] < 1) return 0;
    for (i = 0; i < clamp_count(g->meld_count[me], 4); i++) {
        if (g->melds[me][i].kind == MJ_MELD_PON &&
            g->melds[me][i].rank == rank) {
            note_first_turn_kan(g, me);
            g->melds[me][i].kind = MJ_MELD_KAN_OPEN;
            g->meld_added_kan[me][i] = 1;   /* 表示は加槓 (重ね) */
            g->any_call_made = 1;
            g->ippatsu[0] = g->ippatsu[1] = 0;
            if (rank == 4 && g->red_in_hand[me] > 0) {
                move_red_to_meld(g, me, i, 1, 0);
                g->red_added_kan = 1;
            }
            g->hands[me][rank]--;
            g->drawn_tile = -1;
            g->drawn_rinshan = 0;
            /* 槍槓: 相手がロンできれば判断フェーズへ */
            opp = 1 - me;
            g->last_discard = rank;
            g->last_discarder = me;
            g->last_discard_riichi_declaration = 0;
            g->last_discard_after_kan = 0;   /* 槍槓は槓振りではない */
            if (ron_possible(g, opp, rank, NULL)) {
                g->call_candidate = opp;
                g->ron_candidate = opp;
                g->call_options = MJG_CALL_RON;
                g->pending_chankan = 1;
                g->phase = MJG_PHASE_RON_CHECK;
            } else {
                g->red_added_kan = 0;
                kan_rinshan(g, me, 0);  /* 加槓は後乗り */
            }
            return 1;
        }
    }
    return 0;
}


int mjg_match_final_round(int match_length)
{
    switch (match_length) {
    case MJG_LENGTH_ONE: return 0;
    case MJG_LENGTH_TONPU: return 3;    /* 東4 */
    case MJG_LENGTH_HANCHAN: return 7;  /* 南4 */
    default: return -1;                 /* エンドレス */
    }
}

int mjg_match_is_over(const MjGame *g)
{
    int final_round;
    if (!g || g->phase != MJG_PHASE_OVER) return 0;
    if (g->match_length == MJG_LENGTH_ENDLESS) return 0;
    /* 飛び: どちらかがマイナスで終局。飛びなしでは続く */
    if (!g->tobi_nashi &&
        (mj_points_cmp(g->scores[0], mj_points_from_ll(0)) < 0 ||
         mj_points_cmp(g->scores[1], mj_points_from_ll(0)) < 0))
        return 1;
    final_round = mjg_match_final_round(g->match_length);
    if (final_round < 0 || g->round_index < final_round) return 0;
    if (g->winner >= 0) {
        if (g->winner != g->dealer) return 1;  /* 子和了で親交代=終局 */
        /* あがりやめ: 親がトップで和了したら終局。
           親が負けていれば連荘して逆転の機会を残す */
        return mj_points_cmp(g->scores[g->dealer],
                             g->scores[1 - g->dealer]) > 0;
    }
    /* 流局: 親が聴牌でトップなら聴牌やめ、それ以外は終局
       (流局は親交代する現行仕様のため、親ノーテンは終局) */
    if (g->tenpai[g->dealer] &&
        mj_points_cmp(g->scores[g->dealer],
                      g->scores[1 - g->dealer]) <= 0)
        return 0;   /* 親聴牌だが負けている間は連荘扱いで続ける */
    return 1;
}

void mjg_match_next(const MjGame *g, int *out_round_index, int *out_dealer)
{
    int round_index = 0, dealer = 0;
    if (g) {
        round_index = g->round_index < 0 ? 0 : g->round_index;
        dealer = valid_player(g->dealer) ? g->dealer : 0;
        if (g->winner >= 0 && g->winner == g->dealer) {
            /* 連荘: 局は進まない */
        } else {
            /* 子和了・流局は親交代で次の局へ */
            dealer = 1 - dealer;
            round_index++;
        }
    }
    if (out_round_index) *out_round_index = round_index;
    if (out_dealer) *out_dealer = dealer;
}

/* 相手リーチに対する牌の危険度 (小さいほど安全)。
 * 0=現物、1=筋、2=壁、3=端、4=中張。数牌選択時は字牌が無いため、
 * 筋 (r-3/r+3 が相手の河) と壁 (隣牌が4枚見えている) で見る。 */
static int cpu_tile_danger(const MjGame *g, int me, int rank)
{
    int opp = 1 - me;
    int visible[MJ_RANKS];
    int p, i, m;
    if (g->discarded_mask[opp] & (1 << rank)) return 0;
    for (i = 0; i < MJ_RANKS; i++) visible[i] = g->hands[me][i];
    for (p = 0; p < MJG_PLAYERS; p++) {
        int nd = clamp_count(g->discard_count[p], MJG_MAX_DISCARDS);
        for (i = 0; i < nd; i++)
            if (valid_rank(g->discards[p][i])) visible[g->discards[p][i]]++;
        for (m = 0; m < clamp_count(g->meld_count[p], 4); m++) {
            const MjMeld *meld = &g->melds[p][m];
            if (meld->kind == MJ_MELD_CHI) {
                for (i = 0; i < 3; i++)
                    if (valid_rank(meld->rank + i))
                        visible[meld->rank + i]++;
            } else if (valid_rank(meld->rank)) {
                visible[meld->rank] +=
                    meld->kind == MJ_MELD_PON ? 3 : 4;
            }
        }
    }
    {
        int dn = clamp_count(g->dora_indicator_count,
                             MJG_MAX_DORA_INDICATORS);
        for (i = 0; i < dn; i++)
            if (valid_rank(g->dora_indicators[i]))
                visible[g->dora_indicators[i]]++;
    }
    if (rank >= MJ_SUIT_RANKS) {
        /* 字牌: 見え枚数が多いほど安全 (単騎・シャンポン待ち限定) */
        if (visible[rank] >= 3) return 1;
        if (visible[rank] >= 2) return 2;
        return 3;
    }
    if ((rank >= 3 && (g->discarded_mask[opp] & (1 << (rank - 3)))) ||
        (rank <= 5 && (g->discarded_mask[opp] & (1 << (rank + 3)))))
        return 1;   /* 筋 */
    if ((rank > 0 && visible[rank - 1] >= mjg_max_copies(g)) ||
        (rank < MJ_SUIT_RANKS - 1 && visible[rank + 1] >= mjg_max_copies(g)))
        return 2;   /* 壁 */
    if (rank == 0 || rank == MJ_SUIT_RANKS - 1) return 3;
    return 4;
}


/* CPU強さ用の受け入れ残枚数 (切った後の手でシャンテンが下がる牌) */
static int cpu_ukeire_tiles(const MjGame *g, int me,
                            const int counts_after[MJ_RANKS], int sh_after)
{
    int visible[MJ_RANKS];
    int p, i, m, r, total = 0;
    for (i = 0; i < MJ_RANKS; i++) visible[i] = g->hands[me][i];
    for (p = 0; p < MJG_PLAYERS; p++) {
        int nd = clamp_count(g->discard_count[p], MJG_MAX_DISCARDS);
        for (i = 0; i < nd; i++)
            if (valid_rank(g->discards[p][i])) visible[g->discards[p][i]]++;
        for (m = 0; m < clamp_count(g->meld_count[p], 4); m++) {
            const MjMeld *meld = &g->melds[p][m];
            if (meld->kind == MJ_MELD_CHI) {
                for (i = 0; i < 3; i++)
                    if (valid_rank(meld->rank + i))
                        visible[meld->rank + i]++;
            } else if (valid_rank(meld->rank)) {
                visible[meld->rank] += meld->kind == MJ_MELD_PON ? 3 : 4;
            }
        }
    }
    for (i = 0; i < clamp_count(g->dora_indicator_count,
                                 MJG_MAX_DORA_INDICATORS); i++)
        if (valid_rank(g->dora_indicators[i]))
            visible[g->dora_indicators[i]]++;
    for (r = 0; r < MJ_RANKS; r++) {
        int counts[MJ_RANKS], rem;
        if (counts_after[r] >= mjg_max_copies(g)) continue;
        memcpy(counts, counts_after, sizeof(counts));
        counts[r]++;
        if (mj_shanten(counts, g->meld_count[me]) >= sh_after) continue;
        rem = mjg_max_copies(g) - visible[r];
        if (rem > 0) total += rem;
    }
    return total;
}

static int cpu_is_dora_rank(const MjGame *g, int rank)
{
    int i;
    for (i = 0; i < clamp_count(g->dora_indicator_count,
                                 MJG_MAX_DORA_INDICATORS); i++)
        if (mjg_dora_rank(g->dora_indicators[i]) == rank) return 1;
    return 0;
}

/* CPUがリーチすべきか。入門は待ちが1種だけならダマにしがち、
 * 普通以上は常にリーチする。ただし相手がオープンリーチ中は、
 * 宣言牌で役満払いの放銃になり得るため普通以上は宣言せず降りる。 */
int mjg_cpu_should_riichi(const MjGame *g)
{
    int ok[MJ_RANKS], r;
    if (!g || !mjg_can_riichi(g)) return 0;
    if (g->cpu_level != MJG_CPU_BEGINNER) {
        if (g->open_riichi[1 - g->turn]) return 0;
        return 1;
    }
    mjg_riichi_discards(g, ok);
    for (r = 0; r < MJ_RANKS; r++) {
        int counts[MJ_RANKS], waits[MJ_RANKS], kinds = 0, i;
        if (!ok[r]) continue;
        memcpy(counts, g->hands[g->turn], sizeof(counts));
        counts[r]--;
        mj_waits_ex(counts, g->meld_count[g->turn],
                    mjg_max_copies(g), waits);
        for (i = 0; i < MJ_RANKS; i++) if (waits[i]) kinds++;
        if (kinds >= 2) return 1;
    }
    return 0;
}

int mjg_cpu_discard_decision(const MjGame *g)
{
    int me, opp, best_rank = -1, best_sh = 99, best_uk = -1;
    int r, fold;
    if (!g || !valid_player(g->turn)) return -1;
    me = g->turn;
    opp = 1 - me;
    if (!mj_best_discard_ex(g->hands[me], g->meld_count[me],
                            mjg_max_copies(g),
                            &best_rank, &best_sh, &best_uk))
        return -1;
    if (best_rank == g->forbidden_discard) {
        for (r = 0; r < MJ_RANKS; r++)
            if (r != best_rank && g->hands[me][r] > 0) {
                best_rank = r;
                break;
            }
    }
    /* 入門: シャンテンだけ見て孤立牌から切る。受け入れも降りも見ない */
    if (g->cpu_level == MJG_CPU_BEGINNER) {
        int chosen = best_rank, chosen_iso = -1;
        for (r = 0; r < MJ_RANKS; r++) {
            int counts[MJ_RANKS], iso;
            if (g->hands[me][r] == 0 || r == g->forbidden_discard)
                continue;
            memcpy(counts, g->hands[me], sizeof(counts));
            counts[r]--;
            if (mj_shanten(counts, g->meld_count[me]) != best_sh)
                continue;
            iso = 0;
            if (r < MJ_SUIT_RANKS) {
                if (r > 0 && counts[r - 1] > 0) iso++;
                if (r < MJ_SUIT_RANKS - 1 && counts[r + 1] > 0) iso++;
                if (r > 1 && counts[r - 2] > 0) iso++;
                if (r < MJ_SUIT_RANKS - 2 && counts[r + 2] > 0) iso++;
            }
            if (counts[r] > 0) iso += 2;
            if (chosen_iso < 0 || iso < chosen_iso) {
                chosen = r;
                chosen_iso = iso;
            }
        }
        return chosen;
    }
    /* 上級・鬼: 最小シャンテンの中で受け入れ最大、ドラ・赤5は
       切ると減点。鬼は相手の副露・捨て牌が多い時 (聴牌気配) に
       危険牌へも減点する (待ち読み・危険度推定)。 */
    if (g->cpu_level >= MJG_CPU_ADVANCED &&
        g->cpu_level != MJG_CPU_NO_TSUMO && !g->riichi[me]) {
        int chosen = best_rank, chosen_score = -1000000;
        int opp_threat = g->riichi[opp] || g->meld_count[opp] >= 2 ||
                         g->discard_count[opp] >= 8;
        for (r = 0; r < MJ_RANKS; r++) {
            int counts[MJ_RANKS], score;
            if (g->hands[me][r] == 0 || r == g->forbidden_discard)
                continue;
            memcpy(counts, g->hands[me], sizeof(counts));
            counts[r]--;
            if (mj_shanten(counts, g->meld_count[me]) != best_sh)
                continue;
            score = cpu_ukeire_tiles(g, me, counts, best_sh) * 10;
            if (cpu_is_dora_rank(g, r)) score -= 35;
            if (r == 4 && g->red_in_hand[me] > 0) score -= 30;
            if (opp_threat && !g->riichi[opp] &&
                (g->cpu_level == MJG_CPU_ONI)) {
                int atk, def, rd, nk;
                gacha_cpu_persona(me, &atk, &def, &rd, &nk);
                score -= cpu_tile_danger(g, me, r) * (6 + rd / 10);
            }
            if (score > chosen_score) {
                chosen = r;
                chosen_score = score;
            }
        }
        best_rank = chosen;
    }
    /* 相手がリーチしていない、または自分もリーチ中なら通常どおり攻める */
    if (!g->riichi[opp] || g->riichi[me]) return best_rank;
    /* 降り判断: オープンリーチ (役満払い) は強く降りる。
       2シャンテン以上は降り、テンパイは押す。
       1シャンテンはドラ/赤があれば押す寄り、無ければ降りる。 */
    {
        /* CPUキャラの性格 (ガチャ景品)。既定は全て50で従来どおり。
         * 攻めが高いと1シャンテンでも押し、守りが高いと降りる */
        int atk, def, rd, nk;
        gacha_cpu_persona(me, &atk, &def, &rd, &nk);
        if (g->open_riichi[opp]) fold = 1;
        else if (best_sh >= 2) fold = atk < 90;
        else if (best_sh == 0)
            /* 鬼・守り屋は待ちが狭くドラも無いテンパイでは安全牌優先 */
            fold = (g->cpu_level == MJG_CPU_ONI || def >= 85) &&
                   atk < 80 &&
                   mjg_dora_count(g, me) == 0 &&
                   mjg_aka_count(g, me) == 0 && best_uk <= 2;
        else if (atk >= 80) fold = 0;
        else if (def >= 80)
            fold = !(mjg_dora_count(g, me) >= 2 ||
                     mjg_aka_count(g, me) > 0);
        else if (g->cpu_level == MJG_CPU_ONI)
            fold = !(mjg_dora_count(g, me) >= 2 ||
                     mjg_aka_count(g, me) > 0);
        else fold = !(mjg_dora_count(g, me) > 0 ||
                      mjg_aka_count(g, me) > 0);
    }
    if (!fold) {
        /* 押す場合も、同じシャンテンで安全な牌があればそちらを選ぶ */
        int chosen = best_rank, chosen_danger =
            cpu_tile_danger(g, me, best_rank);
        for (r = 0; r < MJ_RANKS; r++) {
            int counts[MJ_RANKS], sh, danger;
            if (g->hands[me][r] == 0 || r == g->forbidden_discard)
                continue;
            memcpy(counts, g->hands[me], sizeof(counts));
            counts[r]--;
            sh = mj_shanten(counts, g->meld_count[me]);
            if (sh != best_sh) continue;
            danger = cpu_tile_danger(g, me, r);
            if (danger < chosen_danger) {
                chosen = r;
                chosen_danger = danger;
            }
        }
        return chosen;
    }
    /* 降り: 危険度最優先、同危険度ではシャンテンが小さい牌。
       オープンリーチは手牌が公開されているので、河からの推測
       (現物・筋・壁) ではなく実際の待ち牌を避ける。待ちでない
       牌 (または現物・フリテンでロンできない牌) が1枚でもあれば
       待ち牌は切らない。全牌が待ちの時だけ仕方なく切る。 */
    {
        int chosen = -1, chosen_danger = 99, chosen_sh = 99;
        int open_waits[MJ_RANKS];
        int has_safe = 0;
        memset(open_waits, 0, sizeof(open_waits));
        if (g->open_riichi[opp] && !mjg_is_furiten(g, opp))
            mj_waits_ex(g->hands[opp], g->meld_count[opp],
                        mjg_max_copies(g), open_waits);
        for (r = 0; r < MJ_RANKS; r++) {
            if (g->hands[me][r] == 0 || r == g->forbidden_discard)
                continue;
            if (!open_waits[r] ||
                (g->discarded_mask[opp] & (1 << r)))
                has_safe = 1;
        }
        for (r = 0; r < MJ_RANKS; r++) {
            int counts[MJ_RANKS], sh, danger;
            if (g->hands[me][r] == 0 || r == g->forbidden_discard)
                continue;
            if (has_safe && open_waits[r] &&
                !(g->discarded_mask[opp] & (1 << r)))
                continue;
            memcpy(counts, g->hands[me], sizeof(counts));
            counts[r]--;
            sh = mj_shanten(counts, g->meld_count[me]);
            danger = cpu_tile_danger(g, me, r);
            if (danger < chosen_danger ||
                (danger == chosen_danger && sh < chosen_sh)) {
                chosen = r;
                chosen_danger = danger;
                chosen_sh = sh;
            }
        }
        return chosen >= 0 ? chosen : best_rank;
    }
}

/* 鳴いた後の最善シャンテン (鳴いて1枚切った後) */
static int shanten_after_call(const MjGame *g, int me, int remove1, int remove2)
{
    int counts[MJ_RANKS], r, best = 99;
    if (!g || !valid_player(me)) return 99;
    memcpy(counts, g->hands[me], sizeof(counts));
    if (valid_rank(remove1) && counts[remove1] > 0) counts[remove1]--;
    if (valid_rank(remove2) && counts[remove2] > 0) counts[remove2]--;
    for (r = 0; r < MJ_RANKS; r++) {
        int sh;
        if (counts[r] == 0) continue;
        if (r == g->last_discard) continue;   /* 食い替え不可 */
        counts[r]--;
        sh = mj_shanten(counts, g->meld_count[me] + 1);
        counts[r]++;
        if (sh < best) best = sh;
    }
    return best;
}

MjgCallAction mjg_cpu_call_decision(const MjGame *g, int *out_chi_start)
{
    int me, cur_sh, best_sh;
    MjgCallAction best_act = MJG_ACT_PASS;
    int best_chi = -1, i;
    if (!g) return MJG_ACT_PASS;
    if (g->phase != MJG_PHASE_RON_CHECK) return MJG_ACT_PASS;
    if ((g->call_options & MJG_CALL_RON) &&
        g->cpu_level != MJG_CPU_NO_TSUMO) return MJG_ACT_RON;
    me = g->call_candidate;
    if (!valid_player(me) || !valid_rank(g->last_discard))
        return MJG_ACT_PASS;
    cur_sh = mj_shanten(g->hands[me], g->meld_count[me]);
    /* 相手リーチ中は、テンパイでない限り鳴いて手を開かない。
       オープンリーチ相手はテンパイでも鳴かない (役満払い回避)。 */
    if (g->cpu_level != MJG_CPU_BEGINNER && g->riichi[1 - me] &&
        !g->riichi[me] && (g->open_riichi[1 - me] || cur_sh > 0))
        return MJG_ACT_PASS;
    best_sh = cur_sh;
    if (g->call_options & MJG_CALL_KAN) {
        int counts[MJ_RANKS];
        memcpy(counts, g->hands[me], sizeof(counts));
        counts[g->last_discard] -= 3;
        if (mj_shanten(counts, g->meld_count[me] + 1) <= cur_sh)
            return MJG_ACT_KAN;
    }
    if (g->call_options & MJG_CALL_PON) {
        int sh = shanten_after_call(g, me, g->last_discard, g->last_discard);
        if (sh < best_sh) { best_sh = sh; best_act = MJG_ACT_PON; }
    }
    if (g->call_options & MJG_CALL_CHI) {
        for (i = 0; i < clamp_count(g->chi_count, 3); i++) {
            int s = g->chi_starts[i], a = -1, b = -1, k;
            for (k = 0; k < 3; k++) {
                if (s + k == g->last_discard) continue;
                if (a < 0) a = s + k; else b = s + k;
            }
            {
                int sh = shanten_after_call(g, me, a, b);
                if (sh < best_sh) {
                    best_sh = sh; best_act = MJG_ACT_CHI; best_chi = s;
                }
            }
        }
    }
    {
        int atk, def, rd, nk;
        gacha_cpu_persona(me, &atk, &def, &rd, &nk);
        /* 鳴きが低いキャラは遠い手では鳴かない */
        if (best_act != MJG_ACT_PASS && nk < 35 && best_sh > 0 &&
            cur_sh > 1)
            return MJG_ACT_PASS;
    }
    /* テンパイ維持の鳴きもする (門前テンパイを崩さない場合) */
    if (best_act == MJG_ACT_PASS && cur_sh == 0 &&
        g->cpu_level != MJG_CPU_BEGINNER) {
        if (g->call_options & MJG_CALL_PON) {
            if (shanten_after_call(g, me, g->last_discard, g->last_discard) == 0)
                best_act = MJG_ACT_PON;
        }
        if (best_act == MJG_ACT_PASS && (g->call_options & MJG_CALL_CHI)) {
            for (i = 0; i < clamp_count(g->chi_count, 3); i++) {
                int s = g->chi_starts[i], a = -1, b = -1, k;
                for (k = 0; k < 3; k++) {
                    if (s + k == g->last_discard) continue;
                    if (a < 0) a = s + k; else b = s + k;
                }
                if (shanten_after_call(g, me, a, b) == 0) {
                    best_act = MJG_ACT_CHI; best_chi = s; break;
                }
            }
        }
    }
    if (out_chi_start) *out_chi_start = best_chi;
    return best_act;
}

int mjg_cpu_kan_decision(const MjGame *g)
{
    int opts[MJ_RANKS], n, i, me;
    int cur_sh;
    if (!g || !valid_player(g->turn)) return -1;
    me = g->turn;
    /* 相手リーチ中はテンパイでない限りカンしない (ドラを増やさない)。
       オープンリーチ相手はテンパイでもカンしない
       (加槓の槍槓・嶺上ツモ後の放銃を避ける) */
    if (g->cpu_level != MJG_CPU_BEGINNER && g->riichi[1 - me] &&
        !g->riichi[me] &&
        (g->open_riichi[1 - me] ||
         g->cpu_level == MJG_CPU_ONI ||
         mj_shanten(g->hands[me], g->meld_count[me]) > 0))
        return -1;
    n = mjg_kan_options(g, opts);
    if (n == 0) return -1;
    if (g->cpu_level == MJG_CPU_BEGINNER) return opts[0];
    cur_sh = mj_shanten(g->hands[me], g->meld_count[me]);
    for (i = 0; i < n; i++) {
        int counts[MJ_RANKS];
        memcpy(counts, g->hands[me], sizeof(counts));
        if (counts[opts[i]] >= 4) counts[opts[i]] -= 4;
        else counts[opts[i]] -= 1;
        if (mj_shanten(counts, g->meld_count[me] + 1) <= cur_sh)
            return opts[i];
    }
    return -1;
}
