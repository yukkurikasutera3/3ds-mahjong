/*
 * test_game.c - 対局進行モジュール (core/game.c) のホスト側テスト
 *
 * 両者を自動プレイ (ツモ/ロンは常時選択、リーチ可能なら常時宣言、
 * 捨て牌は mj_best_discard) させて多数のシードで対局し、
 *   - 全局が必ず終了する (無限ループしない)
 *   - 点数の保存 (2人の合計 + 供託 = 50000)
 *   - 牌の保存 (手牌+捨て牌+山 = 36)
 *   - ツモ/ロン/リーチ/流局がそれぞれ実際に発生する
 * ことを検証する。
 */
#include <stdio.h>
#include <string.h>
#include "game.h"

static int failures = 0;
static int checks = 0;

#define CHECK(cond) do { \
    checks++; \
    if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

static int tile_conservation(const MjGame *g)
{
    /* 生牌 + 王牌 (数牌4枚 / 字牌0枚) + 手牌 + 副露 + 河
       = 山の総枚数 (嶺上は生牌末尾から取る) */
    int total = mjg_wall_remaining(g) +
                ((g->honors || g->wall_total < 36) ? 0 : MJG_DEAD_WALL);
    int p, r, m;
    for (p = 0; p < MJG_PLAYERS; p++) {
        for (r = 0; r < MJ_RANKS; r++) total += g->hands[p][r];
        total += g->discard_count[p];
        for (m = 0; m < g->meld_count[p]; m++)
            total += (g->melds[p][m].kind == MJ_MELD_CHI ||
                      g->melds[p][m].kind == MJ_MELD_PON) ? 3 : 4;
    }
    /* 赤ドラ保存: 見えている赤 (手牌+副露+河) は設定枚数以下で、
       手牌・副露・河の赤が実際の5の枚数を超えない */
    {
        int red_visible = 0;
        for (p = 0; p < MJG_PLAYERS; p++) {
            int i;
            if (g->red_in_hand[p] < 0 || g->red_in_hand[p] > g->hands[p][4])
                return 0;
            red_visible += mjg_aka_count(g, p);
            for (i = 0; i < g->discard_count[p]; i++) {
                if (g->red_discard[p][i] && g->discards[p][i] != 4) return 0;
                red_visible += g->red_discard[p][i];
            }
            for (m = 0; m < g->meld_count[p]; m++) {
                const MjMeld *meld = &g->melds[p][m];
                int fives = meld->kind == MJ_MELD_CHI
                    ? (meld->rank <= 4 && 4 <= meld->rank + 2)
                    : (meld->rank == 4
                       ? (meld->kind == MJ_MELD_PON ? 3 : 4) : 0);
                if (g->red_meld_count[p][m] < 0 ||
                    g->red_meld_count[p][m] > fives) return 0;
            }
        }
        if (red_visible > g->aka_total) return 0;
    }
    return total == g->wall_total;
}

static int calls_seen = 0;
static int kan_seen = 0;

static int score_conservation(const MjGame *g)
{
    return mj_points_eq_ll(
        mj_points_add_ll(mj_points_add(g->scores[0], g->scores[1]),
                         g->kyoutaku * 1000),
        (g->aotenjou ? MJG_AOTENJOU_START_SCORE : MJG_START_SCORE) * 2);
}

/* 自動プレイで1局進める。正常に進めば 1 */
static int autoplay(MjGame *g, int *riichi_seen)
{
    int guard = 0;
    while (g->phase != MJG_PHASE_OVER) {
        if (++guard > 1000) return 0;
        if (!tile_conservation(g)) return 0;
        if (!score_conservation(g)) return 0;
        if (g->phase == MJG_PHASE_DISCARD) {
            int me = g->turn;
            MjEvalResult r;
            if (mjg_can_tsumo(g, &r)) {
                if (!mjg_do_tsumo(g)) return 0;
            } else if (mjg_can_riichi(g)) {
                int d = -1;
                if (!mjg_declare_riichi(g, &d)) return 0;
                *riichi_seen = 1;
                (void)me;
            } else if (g->riichi[me]) {
                if (!mjg_discard(g, g->drawn_tile)) return 0;
            } else {
                int kan_rank = mjg_cpu_kan_decision(g);
                int d, sh, uk;
                if (kan_rank >= 0) {
                    kan_seen++;
                    if (g->hands[me][kan_rank] >= 4) {
                        if (!mjg_do_kan_closed(g, kan_rank)) return 0;
                    } else {
                        if (!mjg_do_kan_added(g, kan_rank)) return 0;
                    }
                    continue;
                }
                if (!mj_best_discard_ex(g->hands[me], g->meld_count[me],
                                        mjg_max_copies(g),
                                        &d, &sh, &uk)) return 0;
                if (d == g->forbidden_discard) {
                    int r;
                    for (r = 0; r < MJ_RANKS; r++)
                        if (r != d && g->hands[me][r] > 0) { d = r; break; }
                }
                if (!mjg_discard(g, d)) return 0;
            }
        } else if (g->phase == MJG_PHASE_RON_CHECK) {
            int chi_start = -1;
            MjgCallAction act = mjg_cpu_call_decision(g, &chi_start);
            switch (act) {
            case MJG_ACT_RON: if (!mjg_do_ron(g)) return 0; break;
            case MJG_ACT_PON: calls_seen++; if (!mjg_do_pon(g)) return 0; break;
            case MJG_ACT_CHI: calls_seen++; if (!mjg_do_chi(g, chi_start)) return 0; break;
            case MJG_ACT_KAN: calls_seen++; kan_seen++; if (!mjg_do_kan_open(g)) return 0; break;
            default: if (!mjg_decline_call(g)) return 0; break;
            }
        }
    }
    return tile_conservation(g) && score_conservation(g);
}

/* --- v1.12.6 精算シナリオ用: 勝者=player0 の和了局面を作る ---
   yakuman=1: 九蓮宝燈 (11112345678999、和了牌9)
   yakuman=0: 副露あり清一色5翻=満貫 (ポン999 + 23456788999、和了牌9)
   is_tsumo=0 のときは和了牌を1枚減らし、相手が9を切る形にする。 */
static void setup_pay_case(MjGame *g, int dealer, int yakuman, int is_tsumo)
{
    mjg_setup(g, MJ_SUIT_MAN, dealer, 6000u + (unsigned)dealer);
    memset(g->hands, 0, sizeof(g->hands));
    memset(g->melds, 0, sizeof(g->melds));
    g->meld_count[0] = g->meld_count[1] = 0;
    g->discard_count[0] = 1; g->discards[0][0] = 0;  /* 天和/地和回避、待ち9と無関係 */
    g->discard_count[1] = 1; g->discards[1][0] = 0;
    g->dora_indicators[0] = 8; g->dora_indicator_count = 1;  /* ドラ1は手に無い */
    g->red_in_hand[0] = g->red_in_hand[1] = 0;
    memset(g->red_meld_count, 0, sizeof(g->red_meld_count));
    memset(g->red_discard, 0, sizeof(g->red_discard));
    g->kyoutaku = 0;
    if (yakuman) {
        g->hands[0][0] = 4;
        g->hands[0][1] = g->hands[0][2] = g->hands[0][3] = g->hands[0][4] =
        g->hands[0][5] = g->hands[0][6] = g->hands[0][7] = 1;
        g->hands[0][8] = 3;
    } else {
        g->melds[0][0].kind = MJ_MELD_PON; g->melds[0][0].rank = 8;
        g->meld_count[0] = 1;
        g->any_call_made = 1;
        g->hands[0][1] = g->hands[0][2] = g->hands[0][3] = g->hands[0][4] =
        g->hands[0][5] = g->hands[0][6] = 1;
        g->hands[0][7] = 2;
        g->hands[0][8] = 3;
    }
    if (is_tsumo) {
        g->turn = 0; g->phase = MJG_PHASE_DISCARD; g->drawn_tile = 8;
    } else {
        g->hands[0][8]--;                 /* 13枚 (副露ありなら10枚) 待ち9 */
        g->hands[1][8] = 1; g->hands[1][0] = 4; g->hands[1][1] = 4;
        g->hands[1][2] = 4; g->hands[1][3] = 1;   /* 14枚、9を切る */
        g->turn = 1; g->phase = MJG_PHASE_DISCARD; g->drawn_tile = 8;
    }
}

/* --- v1.16 精算シナリオ用: 流局局面を作る ---
   tenpai[p]=1: 1234567891233 (聴牌) / 0: 1111444477779 (ノーテン) */
static void setup_ryuukyoku_case(MjGame *g, int dealer, int tenpai0, int tenpai1)
{
    int p;
    mjg_setup(g, MJ_SUIT_MAN, dealer, 16000u + (unsigned)dealer);
    memset(g->hands, 0, sizeof(g->hands));
    memset(g->melds, 0, sizeof(g->melds));
    g->meld_count[0] = g->meld_count[1] = 0;
    g->discard_count[0] = g->discard_count[1] = 0;
    g->called_from[0] = g->called_from[1] = 0;
    for (p = 0; p < 2; p++) {
        int tenpai = p == 0 ? tenpai0 : tenpai1;
        if (tenpai) {
            g->hands[p][0] = 2; g->hands[p][1] = 2; g->hands[p][2] = 3;
            g->hands[p][3] = g->hands[p][4] = g->hands[p][5] =
            g->hands[p][6] = g->hands[p][7] = g->hands[p][8] = 1;
        } else {
            g->hands[p][0] = 4; g->hands[p][3] = 4;
            g->hands[p][6] = 4; g->hands[p][8] = 1;
        }
    }
    g->wall_pos = g->live_end;
    g->phase = MJG_PHASE_RON_CHECK;
    g->call_candidate = 0;
    g->call_options = 0;
    g->pending_chankan = 0;
}

/* 配牌の偏り (隠し設定) が項目ごとに効くこと。
 * 同じシード列で -4 / -2 / 0 / +2 / +4 を比べ、
 * 平均が段階どおり並ぶか見る (両端の外側も効くこと)。 */
static void test_deal_bias(void)
{
    enum { N = 240 };
    int item, li;
    double metric[5][5];
    for (item = 0; item < 5; item++) {
        for (li = 0; li < 5; li++) {
            int lvl = li * 2 - 4, b[5] = { 0, 0, 0, 0, 0 }, i;
            double sum = 0;
            b[item] = lvl;
            mjg_set_deal_bias(b[0], b[1], b[2], b[3], b[4]);
            for (i = 0; i < N; i++) {
                MjGame g;
                int h0[MJ_RANKS], h1[MJ_RANKS], sh0, k, useful = 0;
                mjg_setup(&g, MJ_SUIT_SOU, 0, 1000003u + i * 7919u);
                memcpy(h0, g.hands[0], sizeof(h0));
                memcpy(h1, g.hands[1], sizeof(h1));
                h0[g.drawn_tile]--;   /* 親のツモ牌を除いた配牌13枚 */
                sh0 = mj_shanten(h0, 0);
                switch (item) {
                case 0: sum += -sh0; break;
                case 1: sum += -mj_shanten(h1, 0); break;
                case 2: sum += h0[mjg_dora_rank(g.dora_indicators[0])];
                    break;
                case 3: sum += g.red_in_hand[0] -
                               (g.red_wall[26] ? 1 : 0); break;
                default:
                    for (k = 0; k < 3; k++) {
                        int c[MJ_RANKS];
                        memcpy(c, h0, sizeof(c));
                        c[g.wall[26 + 2 * k]]++;
                        if (mj_shanten(c, 0) < sh0) useful++;
                    }
                    sum += useful;
                    break;
                }
            }
            metric[item][li] = sum / N;
        }
        CHECK(metric[item][0] < metric[item][1]);
        CHECK(metric[item][1] < metric[item][2]);
        CHECK(metric[item][2] < metric[item][3]);
        CHECK(metric[item][3] < metric[item][4]);
    }
    mjg_set_deal_bias(0, 0, 0, 0, 0);
}

int main(void)
{
    int games = 0, wins = 0, ryuukyoku = 0, tsumo = 0, ron = 0;
    int riichi_games = 0;
    unsigned seed;
    int suit_i;

    for (suit_i = 0; suit_i < 3; suit_i++) {
        for (seed = 1; seed <= 300; seed++) {
            MjGame g;
            int riichi_seen = 0;
            mjg_setup_ex2(&g, (MjSuit)suit_i, (int)(seed % 2), seed * 7919u + (unsigned)suit_i, 0, (int)(seed % (MJG_MAX_AKA + 1)));
            CHECK(g.phase == MJG_PHASE_DISCARD);
            CHECK(mjg_wall_remaining(&g) == 36 - 26 - MJG_DEAD_WALL - 1);
            if (!autoplay(&g, &riichi_seen)) {
                checks++;
                failures++;
                printf("FAIL autoplay suit=%d seed=%u phase=%d\n",
                       suit_i, seed, (int)g.phase);
                continue;
            }
            games++;
            if (riichi_seen) riichi_games++;
            if (g.winner < 0) {
                ryuukyoku++;
            } else {
                wins++;
                if (g.win_by_tsumo) tsumo++; else ron++;
                CHECK(mj_points_cmp(g.win_points, mj_points_from_ll(0)) > 0);
                CHECK(g.win_result.yaku_mask != 0);
            }
        }
    }

    /* 使用色=字牌: 字牌7種28枚だけ・ドラ循環・自動対局 */
    {
        MjgRules rules;
        MjGame g;
        int riichi_seen = 0, seed, honors_seen = 0, wins = 0;
        CHECK(mjg_dora_rank(8) == 0);    /* 9 -> 1 */
        CHECK(mjg_dora_rank(9) == 10);   /* 東 -> 南 */
        CHECK(mjg_dora_rank(12) == 9);   /* 北 -> 東 */
        CHECK(mjg_dora_rank(13) == 14);  /* 白 -> 發 */
        CHECK(mjg_dora_rank(15) == 13);  /* 中 -> 白 */
        memset(&rules, 0, sizeof(rules));
        rules.naki = MJG_NAKI_ARI;
        rules.dora_display = 1;
        rules.aka_total = 1;
        rules.shibari = MJG_SHIBARI_1HAN;
        rules.match_length = MJG_LENGTH_TONPU;
        rules.honors = 1;
        rules.copies = 4;
        for (seed = 0; seed < 100; seed++) {
            int p, r;
            mjg_setup_rules(&g, MJ_SUIT_SOU, seed % 2,
                            12680u + (unsigned)seed, &rules);
            CHECK(g.honors && g.wall_total == 28);
            CHECK(g.aka_total == 0);
            CHECK(mjg_wall_remaining(&g) == 1);
            for (r = 0; r < g.wall_total; r++)
                CHECK(g.wall[r] >= MJ_SUIT_RANKS && g.wall[r] < MJ_RANKS);
            for (r = 0; r < MJG_MAX_DORA_INDICATORS; r++) {
                CHECK(g.dora_indicators[r] >= MJ_SUIT_RANKS);
                CHECK(g.ura_indicators[r] >= MJ_SUIT_RANKS);
            }
            for (p = 0; p < 2; p++) {
                for (r = 0; r < MJ_SUIT_RANKS; r++)
                    CHECK(g.hands[p][r] == 0);
                for (r = MJ_SUIT_RANKS; r < MJ_RANKS; r++)
                    if (g.hands[p][r] > 0) honors_seen = 1;
            }
            CHECK(autoplay(&g, &riichi_seen));
            if (g.winner >= 0) wins++;
            if (failures > 20) break;
        }
        CHECK(honors_seen);
        printf("honors-only wins=%d/100\n", wins);
        CHECK(wins > 0);
        /* 次局でも字牌選択を保持する */
        mjg_next_round(&g, 1, 12799u);
        CHECK(g.honors && g.wall_total == 28);

        /* 各種8枚: 全56枚で長く打てる (すぐ流局しない) */
        rules.copies = 8;
        wins = 0;
        for (seed = 0; seed < 100; seed++) {
            int p, r, cnt[MJ_RANKS];
            mjg_setup_rules(&g, MJ_SUIT_SOU, seed % 2,
                            12690u + (unsigned)seed, &rules);
            CHECK(g.honors && g.copies == 8 && g.wall_total == 56);
            CHECK(mjg_max_copies(&g) == 8);
            CHECK(mjg_wall_remaining(&g) == 29);
            memset(cnt, 0, sizeof(cnt));
            for (r = 0; r < g.wall_total; r++) {
                CHECK(g.wall[r] >= MJ_SUIT_RANKS && g.wall[r] < MJ_RANKS);
                cnt[g.wall[r]]++;
            }
            for (r = MJ_SUIT_RANKS; r < MJ_RANKS; r++)
                CHECK(cnt[r] == 8);
            for (p = 0; p < 2; p++)
                for (r = 0; r < MJ_SUIT_RANKS; r++)
                    CHECK(g.hands[p][r] == 0);
            CHECK(autoplay(&g, &riichi_seen));
            if (g.winner >= 0) wins++;
            if (failures > 20) break;
        }
        printf("honors-only x8 wins=%d/100\n", wins);
        CHECK(wins > 0);
        mjg_next_round(&g, 1, 12798u);
        CHECK(g.honors && g.wall_total == 56);
        /* 回帰 (2026-12-25 本人報告「リーチした後じゃないと
           カンができねえ」): 同種5枚以上でもリーチ前に暗槓できる。
           UI 側の ==4 振り分けが原因で、core は >=4 で受ける */
        rules.copies = 8;
        mjg_setup_rules(&g, MJ_SUIT_SOU, 0, 12795u, &rules);
        memset(g.hands, 0, sizeof(g.hands));
        memset(g.melds, 0, sizeof(g.melds));
        g.meld_count[0] = g.meld_count[1] = 0;
        g.hands[0][9] = 6; g.hands[0][10] = 6; g.hands[0][11] = 2;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 11;
        CHECK(!g.riichi[0]);
        {
            int opts[MJ_RANKS], n = mjg_kan_options(&g, opts), i, found = 0;
            for (i = 0; i < n; i++) if (opts[i] == 9) found = 1;
            CHECK(found);
        }
        CHECK(mjg_do_kan_closed(&g, 9));
        CHECK(g.hands[0][9] == 2 && g.meld_count[0] == 1);
        /* 回帰 (2026-12-25 本人報告「フリテン状況で嶺上ツモして
           きたのに上がれなかった」): ツモ和了はフリテンでも可能。
           ドラ表示は別デッキなので、手牌+副露+表示で同種上限を
           超えても和了判定を落とさない */
        rules.copies = 8;
        mjg_setup_rules(&g, MJ_SUIT_SOU, 0, 12794u, &rules);
        memset(g.hands, 0, sizeof(g.hands));
        memset(g.melds, 0, sizeof(g.melds));
        g.meld_count[0] = g.meld_count[1] = 0;
        g.discard_count[0] = 3;
        g.hands[0][9] = 4; g.hands[0][10] = 3; g.hands[0][11] = 3;
        g.hands[0][12] = 3; g.hands[0][13] = 1;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 13;
        g.furiten_same_turn[0] = 1;
        g.dora_indicator_count = 5;
        {
            int i;
            for (i = 0; i < 5; i++) {
                g.dora_indicators[i] = 9;
                g.ura_indicators[i] = 9;
            }
        }
        g.wall[g.live_end - 1] = 13;
        g.red_wall[g.live_end - 1] = 0;
        CHECK(mjg_is_furiten(&g, 0));
        CHECK(mjg_do_kan_closed(&g, 9));
        CHECK(g.drawn_rinshan && g.drawn_tile == 13);
        CHECK(mjg_is_furiten(&g, 0));
        CHECK(mjg_can_tsumo(&g, NULL));
        CHECK(mjg_do_tsumo(&g));
        CHECK(g.winner == 0 && g.win_by_tsumo);
        /* 回帰 (2026-12-26 本人報告「フリテンでツモったのにダメ
           扱いされた」): 字牌モード (各種8枚) で和了牌の見え枚数
           (河+ドラ表示+手牌-1) が5以上になると、欠牌和用の
           keppai_visible が simscore の入口検証 (4枚前提) を超え、
           和了形でも評価が落ちてツモできなくなっていた。
           東東東南南南西西西北北北白白 に白ツモ (字一色)、
           自河に白3枚・相手河に白1枚・ドラ表示白で見え6枚。 */
        rules.honors = 1;
        rules.copies = 8;
        mjg_setup_rules(&g, MJ_SUIT_SOU, 0, 12793u, &rules);
        memset(g.hands, 0, sizeof(g.hands));
        memset(g.melds, 0, sizeof(g.melds));
        g.meld_count[0] = g.meld_count[1] = 0;
        g.hands[0][9] = 3; g.hands[0][10] = 3; g.hands[0][11] = 3;
        g.hands[0][12] = 3; g.hands[0][13] = 2;
        g.discard_count[0] = 3;
        g.discards[0][0] = g.discards[0][1] = g.discards[0][2] = 13;
        g.discard_count[1] = 1;
        g.discards[1][0] = 13;
        g.discarded_mask[0] = 1 << 13;
        g.dora_indicator_count = 1;
        g.dora_indicators[0] = 13;
        g.ura_indicators[0] = 13;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 13;
        g.furiten_same_turn[0] = 1;
        CHECK(mjg_is_furiten(&g, 0));
        CHECK(mjg_can_tsumo(&g, NULL));
        CHECK(mjg_do_tsumo(&g));
        CHECK(g.winner == 0 && g.win_by_tsumo);
        /* 各種4枚でもドラ表示4組すべてが和了牌と同種なら同じ */
        rules.copies = 4;
        mjg_setup_rules(&g, MJ_SUIT_SOU, 0, 12792u, &rules);
        memset(g.hands, 0, sizeof(g.hands));
        memset(g.melds, 0, sizeof(g.melds));
        g.meld_count[0] = g.meld_count[1] = 0;
        g.hands[0][9] = 3; g.hands[0][10] = 3; g.hands[0][11] = 3;
        g.hands[0][12] = 3; g.hands[0][13] = 2;
        g.discard_count[0] = g.discard_count[1] = 0;
        g.discarded_mask[0] = 0;
        g.dora_indicator_count = 4;
        {
            int i;
            for (i = 0; i < 4; i++) {
                g.dora_indicators[i] = 13;
                g.ura_indicators[i] = 13;
            }
        }
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 13;
        g.furiten_riichi[0] = 1;
        CHECK(mjg_can_tsumo(&g, NULL));
        CHECK(mjg_do_tsumo(&g));
        CHECK(g.winner == 0 && g.win_by_tsumo);
        /* core の既定 (copies 未指定) は4枚。字牌の既定8枚は
           UI 側が copies=8 を渡す */
        rules.copies = 0;
        mjg_setup_rules(&g, MJ_SUIT_SOU, 0, 12797u, &rules);
        CHECK(g.copies == 4 && g.wall_total == 28);
        /* 字牌12枚も指定できる */
        rules.copies = 12;
        mjg_setup_rules(&g, MJ_SUIT_SOU, 0, 12796u, &rules);
        CHECK(g.copies == 12 && g.wall_total == 84);
        CHECK(autoplay(&g, &riichi_seen));
    }

    /* 各種の最大枚数は数牌でも指定できる (3..16枚) */
    {
        MjgRules rules;
        MjGame g;
        int riichi_seen = 0, seed, wins;
        static const struct { int copies; int wall; int games; } cases[] = {
            { 3, 27, 20 }, { 6, 54, 50 }, { 8, 72, 50 }, { 16, 144, 10 }
        };
        int ci;
        memset(&rules, 0, sizeof(rules));
        rules.naki = MJG_NAKI_ARI;
        rules.dora_display = 1;
        rules.aka_total = 1;
        rules.shibari = MJG_SHIBARI_1HAN;
        rules.match_length = MJG_LENGTH_TONPU;
        rules.honors = 0;
        for (ci = 0; ci < 4; ci++) {
            wins = 0;
            rules.copies = cases[ci].copies;
            for (seed = 0; seed < cases[ci].games; seed++) {
                int r, cnt[MJ_RANKS];
                mjg_setup_rules(&g, MJ_SUIT_PIN, seed % 2,
                                12800u + (unsigned)(ci * 100 + seed),
                                &rules);
                CHECK(!g.honors && g.copies == cases[ci].copies &&
                      g.wall_total == cases[ci].wall);
                CHECK(mjg_max_copies(&g) == cases[ci].copies);
                memset(cnt, 0, sizeof(cnt));
                for (r = 0; r < g.wall_total; r++) {
                    CHECK(g.wall[r] >= 0 && g.wall[r] < MJ_SUIT_RANKS);
                    cnt[g.wall[r]]++;
                }
                for (r = 0; r < MJ_SUIT_RANKS; r++)
                    CHECK(cnt[r] == cases[ci].copies);
                CHECK(autoplay(&g, &riichi_seen));
                if (g.winner >= 0) wins++;
                if (failures > 20) break;
            }
            printf("suit copies=%d wins=%d/%d\n", cases[ci].copies,
                   wins, cases[ci].games);
        }
        /* 範囲外は丸める */
        rules.copies = 99;
        mjg_setup_rules(&g, MJ_SUIT_PIN, 0, 12999u, &rules);
        CHECK(g.copies == 16 && g.wall_total == 144);
        rules.copies = 1;
        mjg_setup_rules(&g, MJ_SUIT_PIN, 0, 12998u, &rules);
        CHECK(g.copies == 3 && g.wall_total == 27);
    }

    printf("games=%d wins=%d (tsumo=%d ron=%d) ryuukyoku=%d riichi_games=%d\n",
           games, wins, tsumo, ron, ryuukyoku, riichi_games);
    CHECK(games == 900);
    CHECK(tsumo > 0);
    CHECK(ron > 0);
    CHECK(riichi_games > 0);
    printf("calls=%d kan=%d\n", calls_seen, kan_seen);
    CHECK(calls_seen > 0);

    /* 再戦 (点数持ち越し) の確認 */
    {
        MjGame g;
        int riichi_seen = 0;
        MjPoints s0, s1;
        mjg_setup(&g, MJ_SUIT_SOU, 0, 424242u);
        CHECK(autoplay(&g, &riichi_seen));
        s0 = g.scores[0];
        s1 = g.scores[1];
        mjg_next_round(&g, 1, 999u);
        CHECK(mj_points_cmp(g.scores[0], s0) == 0 && mj_points_cmp(g.scores[1], s1) == 0);
        CHECK(g.phase == MJG_PHASE_DISCARD);
        riichi_seen = 0;
        CHECK(autoplay(&g, &riichi_seen));
    }

    /* 青天井: 初期点は両者100万点、再戦でも持ち越し (2026-12-23) */
    {
        MjGame g;
        int riichi_seen = 0;
        MjPoints s0, s1;
        mjg_setup_ex(&g, MJ_SUIT_SOU, 0, 777001u, 1);
        CHECK(g.aotenjou == 1);
        CHECK(mj_points_eq_ll(g.scores[0], 1000000) && mj_points_eq_ll(g.scores[1], 1000000));
        CHECK(mj_points_eq_ll(g.scores[0], MJG_AOTENJOU_START_SCORE));
        /* 青天井の対局も完走し、点数合計は200万+供託で保存される
           (score_conservation が青天井初期点で判定する) */
        CHECK(autoplay(&g, &riichi_seen));
        s0 = g.scores[0]; s1 = g.scores[1];
        mjg_next_round(&g, 1, 777002u);
        CHECK(g.aotenjou == 1);
        CHECK(mj_points_cmp(g.scores[0], s0) == 0 && mj_points_cmp(g.scores[1], s1) == 0);
        /* OFF は従来どおり25000点 */
        mjg_setup_ex(&g, MJ_SUIT_SOU, 0, 777003u, 0);
        CHECK(g.aotenjou == 0);
        CHECK(mj_points_eq_ll(g.scores[0], MJG_START_SCORE)
              && mj_points_eq_ll(g.scores[1], MJG_START_SCORE));
    }

    /* リーチ後のツモ切り制限の確認: リーチ中の手番で、ツモ牌以外の
       牌を切ろうとすると失敗し、手牌が変わらないことを実局面で確かめる */
    {
        int found = 0;
        for (seed = 1; seed <= 300 && !found; seed++) {
            MjGame g;
            int guard = 0;
            mjg_setup(&g, MJ_SUIT_PIN, 1, seed * 31u + 7u);
            while (g.phase != MJG_PHASE_OVER && ++guard <= 1000) {
                if (g.phase == MJG_PHASE_DISCARD) {
                    int me = g.turn;
                    MjEvalResult r;
                    if (mjg_can_tsumo(&g, &r)) { mjg_do_tsumo(&g); break; }
                    if (g.riichi[me]) {
                        int r2;
                        for (r2 = 0; r2 < MJ_RANKS; r2++) {
                            if (r2 != g.drawn_tile && g.hands[me][r2] > 0) {
                                int before = mj_tile_total(g.hands[me]);
                                CHECK(mjg_discard(&g, r2) == 0);
                                CHECK(mj_tile_total(g.hands[me]) == before);
                                found = 1;
                                break;
                            }
                        }
                        if (!mjg_discard(&g, g.drawn_tile)) break;
                    } else if (mjg_can_riichi(&g)) {
                        int d;
                        CHECK(mjg_declare_riichi(&g, &d));
                    } else {
                        int dd, sh, uk;
                        if (!mj_best_discard(g.hands[me], g.meld_count[me], &dd, &sh, &uk)) break;
                        if (dd == g.forbidden_discard) { int r3; for (r3 = 0; r3 < MJ_RANKS; r3++) if (r3 != dd && g.hands[me][r3] > 0) { dd = r3; break; } }
                        if (!mjg_discard(&g, dd)) break;
                    }
                } else if (g.phase == MJG_PHASE_RON_CHECK) {
                    mjg_decline_call(&g);
                }
            }
        }
        CHECK(found);   /* ツモ切り制限を実際に試せる局面に到達すること */
    }


    /* --- v1.12 シナリオ: 鳴き・ドラ・フリテン --- */
    {
        MjGame g;
        /* ポン: 相手が5を切り、自分に5が2枚 */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 12345u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[0][0] = 13; g.hands[0][0] = 4; g.hands[0][1] = 4;
        g.hands[0][2] = 4; g.hands[0][4] = 1;      /* 14枚、5を切る */
        g.hands[1][4] = 2; g.hands[1][0] = 4; g.hands[1][1] = 4;
        g.hands[1][2] = 3;                          /* 13枚 */
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
        CHECK(mjg_discard(&g, 4));
        CHECK(g.phase == MJG_PHASE_RON_CHECK);
        CHECK(g.call_options & MJG_CALL_PON);
        CHECK(mjg_do_pon(&g));
        CHECK(g.meld_count[1] == 1 && g.melds[1][0].kind == MJ_MELD_PON);
        CHECK(mj_tile_total(g.hands[1]) == 11);
        CHECK(g.turn == 1 && g.drawn_tile == -1);
        CHECK(mjg_discard(&g, 4) == 0);             /* 食い替え禁止 */
        CHECK(mjg_discard(&g, 0));
    }
    {
        MjGame g;
        /* チー: 相手が5を切り、自分に4・6 */
        mjg_setup(&g, MJ_SUIT_PIN, 0, 999u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[0][0] = 4; g.hands[0][1] = 4; g.hands[0][2] = 4;
        g.hands[0][4] = 2;
        g.hands[1][3] = 1; g.hands[1][5] = 1; g.hands[1][0] = 4;
        g.hands[1][1] = 4; g.hands[1][2] = 3;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
        CHECK(mjg_discard(&g, 4));
        CHECK(g.call_options & MJG_CALL_CHI);
        CHECK(mjg_do_chi(&g, 3));                   /* 456 */
        CHECK(g.meld_count[1] == 1 && g.melds[1][0].kind == MJ_MELD_CHI);
        CHECK(mj_tile_total(g.hands[1]) == 11);
    }
    {
        MjGame g;
        /* 暗槓: 嶺上ツモとカンドラ表示 */
        mjg_setup(&g, MJ_SUIT_SOU, 0, 777u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[0][0] = 4; g.hands[0][1] = 4; g.hands[0][2] = 4;
        g.hands[0][3] = 2;
        g.hands[1][5] = 4; g.hands[1][6] = 4; g.hands[1][7] = 4;
        g.hands[1][8] = 1;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 3;
        CHECK(g.dora_indicator_count == 1);
        CHECK(mjg_do_kan_closed(&g, 0));
        CHECK(g.meld_count[0] == 1);
        CHECK(g.melds[0][0].kind == MJ_MELD_KAN_CLOSED);
        CHECK(g.drawn_tile >= 0 && g.drawn_rinshan == 1);
        CHECK(g.dora_indicator_count == 2);         /* カンドラ */
        CHECK(mjg_is_menzen(&g, 0));                /* 暗槓は門前 */
    }
    {
        MjGame g;
        int k;
        /* ドラ表示は5組 (初回1+カン4回分)。4回暗槓で5組めくれる */
        mjg_setup(&g, MJ_SUIT_SOU, 0, 778u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[0][0] = 4; g.hands[0][1] = 4; g.hands[0][2] = 4;
        g.hands[0][3] = 4; g.hands[0][7] = 2;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 7;
        CHECK(g.dora_indicator_count == 1);
        for (k = 0; k < 4; k++) {
            CHECK(mjg_do_kan_closed(&g, k));
            CHECK(g.dora_indicator_count == k + 2);
        }
        CHECK(g.dora_indicator_count == MJG_MAX_DORA_INDICATORS);
        CHECK(g.meld_count[0] == 4);
    }
    {
        /* ドラ表示牌は表裏通算でも同種4枚まで (別デッキ抽選) */
        unsigned seed;
        int ok = 1;
        for (seed = 1; seed <= 2000 && ok; seed++) {
            MjGame g;
            int cnt[MJ_RANKS] = {0};
            int i;
            mjg_setup(&g, MJ_SUIT_SOU, 0, seed);
            for (i = 0; i < MJG_MAX_DORA_INDICATORS; i++) {
                cnt[g.dora_indicators[i]]++;
                cnt[g.ura_indicators[i]]++;
            }
            for (i = 0; i < MJ_RANKS; i++)
                if (cnt[i] > MJ_MAX_COPIES) ok = 0;
        }
        CHECK(ok);
    }
    {
        MjGame g;
        MjEvalResult r;
        /* ドラ: 表示1萬→ドラ2萬。手に2萬が3枚あればドラ3 */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 555u);
        g.dora_indicators[0] = 0; g.dora_indicator_count = 1;
        memset(g.hands, 0, sizeof(g.hands));
        /* 222 333 444 555 66 和了形 (ツモ6) */
        g.hands[0][0] = 3; g.hands[0][1] = 3; g.hands[0][2] = 3;
        g.hands[0][3] = 1; g.hands[0][4] = 3; g.hands[0][5] = 1;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 5;
        CHECK(mjg_dora_count(&g, 0) == 3);
        CHECK(mjg_can_tsumo(&g, &r));
        CHECK(r.dora_count == 3 || r.is_yakuman);
        CHECK(r.han >= 6 + 1 + 3);                  /* 清一色+ツモ+ドラ3 */
    }
    {
        MjGame g;
        /* 捨て牌フリテン: 待ち牌が自分の河にあるとロン不可 */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 333u);
        memset(g.hands, 0, sizeof(g.hands));
        /* 1112223334445 テンパイ (待ち23456) */
        g.hands[1][0] = 3; g.hands[1][1] = 3; g.hands[1][2] = 3;
        g.hands[1][3] = 3; g.hands[1][4] = 1;
        g.discards[1][0] = 4; g.discard_count[1] = 1;   /* 河に5 */
        CHECK(mjg_is_furiten(&g, 1));
        g.hands[0][0] = 4; g.hands[0][1] = 4; g.hands[0][2] = 4;
        g.hands[0][4] = 2;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
        CHECK(mjg_discard(&g, 4));                  /* 5を切る */
        CHECK(!(g.call_options & MJG_CALL_RON));    /* ロン不可 */
    }
    {
        MjGame g;
        /* 同巡フリテン: ロン見逃し後、自分のツモが来るまでロン不可 */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 222u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[1][0] = 3; g.hands[1][1] = 3; g.hands[1][2] = 3;
        g.hands[1][3] = 3; g.hands[1][4] = 1;       /* テンパイ待ち23456 */
        g.hands[0][4] = 2; g.hands[0][5] = 4; g.hands[0][6] = 4;
        g.hands[0][7] = 4;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
        CHECK(mjg_discard(&g, 4));
        CHECK(g.call_options & MJG_CALL_RON);
        /* 見逃してポンした場合を模す: 同巡フリテンが立つ */
        g.furiten_same_turn[1] = 1;
        CHECK(mjg_is_furiten(&g, 1));
        CHECK(mjg_can_ron(&g, NULL) == 0);
        /* 自分のツモ番が来れば解ける */
        CHECK(mjg_decline_call(&g));
        CHECK(g.turn == 1 && g.phase == MJG_PHASE_DISCARD);
        CHECK(g.furiten_same_turn[1] == 0);
    }
    {
        MjGame g;
        /* リーチ後フリテン: 見逃したらその局ロン不可 (ツモは可) */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 111u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[1][0] = 3; g.hands[1][1] = 3; g.hands[1][2] = 3;
        g.hands[1][3] = 3; g.hands[1][4] = 1;
        g.riichi[1] = 1;
        g.hands[0][4] = 2; g.hands[0][5] = 4; g.hands[0][6] = 4;
        g.hands[0][7] = 4;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
        CHECK(mjg_discard(&g, 4));
        CHECK(g.call_options & MJG_CALL_RON);
        CHECK(mjg_decline_call(&g));                /* 見逃し */
        CHECK(g.furiten_riichi[1] == 1);
        CHECK(mjg_is_furiten(&g, 1));
        /* ツモ番が来てもリーチ後フリテンは解けない */
        CHECK(g.turn == 1);
        CHECK(mjg_is_furiten(&g, 1));
    }
    {
        MjGame g;
        /* 回帰: 待ち牌を切って相手に鳴かれても捨て牌フリテンは解けない。
           鳴かれた牌は河から消えるが自分の捨て牌のまま */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 444u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[1][0] = 3; g.hands[1][1] = 3; g.hands[1][2] = 3;
        g.hands[1][3] = 3; g.hands[1][4] = 1;       /* テンパイ待ち23456 */
        g.hands[1][5] = 1;                          /* 切る牌 (6) は別に用意せず履歴で模す */
        g.hands[1][5] = 0;
        g.discards[1][0] = 4; g.discard_count[1] = 1;   /* 河に5 */
        g.discarded_mask[1] = (1 << 4);
        g.furiten_same_turn[1] = 1;
        g.furiten_riichi[1] = 1;
        CHECK(mjg_is_furiten(&g, 1));
        /* 相手がその5をポンする */
        g.hands[0][4] = 2;
        g.phase = MJG_PHASE_RON_CHECK;
        g.call_candidate = 0;
        g.call_options = MJG_CALL_PON;
        g.last_discard = 4;
        g.last_discarder = 1;
        CHECK(mjg_do_pon(&g));
        CHECK(g.discard_count[1] == 0);             /* 河からは消えた */
        CHECK(mjg_is_furiten(&g, 1));               /* それでもフリテン */
        CHECK(g.furiten_same_turn[1] == 1);         /* 同巡も解けない */
        CHECK(g.furiten_riichi[1] == 1);            /* リーチ後も解けない */
        /* 履歴だけでも判定できる (河に無くても) */
        g.furiten_same_turn[1] = 0;
        g.furiten_riichi[1] = 0;
        CHECK(mjg_is_furiten(&g, 1));
    }
    {
        MjGame g;
        /* 回帰: ロンできる牌を大明槓しても同巡フリテンは解けない
           (嶺上ツモで消えていた) */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 445u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[1][4] = 3;
        g.discards[0][0] = 4; g.discard_count[0] = 1;
        g.phase = MJG_PHASE_RON_CHECK;
        g.call_candidate = 1;
        g.call_options = MJG_CALL_RON | MJG_CALL_KAN;
        g.last_discard = 4;
        g.last_discarder = 0;
        CHECK(mjg_do_kan_open(&g));
        CHECK(g.furiten_same_turn[1] == 1);
        CHECK(mjg_is_furiten(&g, 1));
    }


    /* --- ダブルリーチ --- */
    {
        MjGame g;
        MjEvalResult r;
        /* 成立: 親が第一打でリーチ宣言 → ロン和了で2翻・排他表示 */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 4242u);
        memset(g.hands, 0, sizeof(g.hands));
        /* 1231234567899 (単騎9待ち) + 1 を切って宣言 */
        g.hands[0][0] = 3; g.hands[0][1] = 2; g.hands[0][2] = 2;
        g.hands[0][3] = 1; g.hands[0][4] = 1; g.hands[0][5] = 1;
        g.hands[0][6] = 1; g.hands[0][7] = 1; g.hands[0][8] = 2;
        g.hands[1][5] = 1; g.hands[1][6] = 4;
        g.hands[1][7] = 4; g.hands[1][8] = 4;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 0;
        CHECK(mjg_declare_riichi_with(&g, 0));
        CHECK(g.double_riichi[0] == 1);
        CHECK(g.riichi_discard_index[0] == 0 && g.discards[0][0] == 0);
        if (g.phase == MJG_PHASE_RON_CHECK) CHECK(mjg_decline_call(&g));
        /* 相手が待ち牌9を切ってロン */
        g.drawn_tile = 8; g.turn = 1;
        g.phase = MJG_PHASE_DISCARD;
        CHECK(mjg_discard(&g, 8));
        CHECK(g.call_options & MJG_CALL_RON);
        CHECK(mjg_can_ron(&g, &r));
        CHECK(r.yaku_mask & MJ_YAKU_DOUBLE_RIICHI);
        CHECK(!(r.yaku_mask & MJ_YAKU_RIICHI));
        CHECK(r.han >= 6 + 2);                      /* 清一色+ダブルリーチ */
    }
    {
        MjGame g;
        int d = -1;
        /* 成立: 子が第一打でリーチ (親の第一打を鳴いていない) */
        mjg_setup(&g, MJ_SUIT_PIN, 0, 4343u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[1][0] = 3; g.hands[1][1] = 3; g.hands[1][2] = 3;
        g.hands[1][3] = 3; g.hands[1][4] = 2;
        g.hands[0][5] = 1; g.hands[0][6] = 4;
        g.hands[0][7] = 4; g.hands[0][8] = 4;
        g.discard_count[0] = 1;                     /* 親は既に1枚切った */
        g.turn = 1; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
        CHECK(mjg_declare_riichi(&g, &d));
        CHECK(g.double_riichi[1] == 1);
        /* 相手 (CPU) の宣言牌も河の位置を保持する (横向き描画用) */
        CHECK(g.riichi_discard_index[1] == 0);
        CHECK(g.discards[1][g.riichi_discard_index[1]] == d);
    }
    {
        MjGame g;
        /* 不成立: 相手が鳴いた後のリーチ */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 4444u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[0][0] = 3; g.hands[0][1] = 3; g.hands[0][2] = 3;
        g.hands[0][3] = 3; g.hands[0][4] = 2;
        g.hands[1][4] = 2; g.hands[1][5] = 4;
        g.hands[1][6] = 4; g.hands[1][7] = 3;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
        CHECK(mjg_discard(&g, 4));                  /* 第一打 (宣言なし) */
        CHECK(g.call_options & MJG_CALL_PON);
        CHECK(mjg_do_pon(&g));                      /* 相手がポン */
        CHECK(g.any_call_made == 1);
        CHECK(mjg_discard(&g, 7));
        if (g.phase == MJG_PHASE_RON_CHECK) CHECK(mjg_decline_call(&g));
        g.hands[0][4]++; g.drawn_tile = 4; g.turn = 0;
        g.phase = MJG_PHASE_DISCARD;
        CHECK(mjg_declare_riichi_with(&g, 4));
        CHECK(g.riichi[0] == 1 && g.double_riichi[0] == 0);
    }
    {
        MjGame g;
        /* 不成立: 第一打でも鳴き (カン等) が先にあれば通常リーチ */
        mjg_setup(&g, MJ_SUIT_SOU, 0, 4545u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[0][0] = 3; g.hands[0][1] = 3; g.hands[0][2] = 3;
        g.hands[0][3] = 3; g.hands[0][4] = 2;
        g.hands[1][5] = 1; g.hands[1][6] = 4;
        g.hands[1][7] = 4; g.hands[1][8] = 4;
        g.any_call_made = 1;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
        CHECK(mjg_declare_riichi_with(&g, 4));
        CHECK(g.riichi[0] == 1 && g.double_riichi[0] == 0);
    }


    /* --- 雀魂ルール役: 一発・槍槓・海底・河底・三槓子・裏/赤・流し・天和地和 --- */
    {
        MjGame g; MjEvalResult r;
        /* 一発ロン: リーチ宣言直後の相手の捨て牌でロン */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 5001u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[0][0] = 3; g.hands[0][1] = 2; g.hands[0][2] = 2;
        g.hands[0][3] = 1; g.hands[0][4] = 1; g.hands[0][5] = 1;
        g.hands[0][6] = 1; g.hands[0][7] = 1; g.hands[0][8] = 2;
        g.hands[1][5] = 1; g.hands[1][6] = 4; g.hands[1][7] = 4; g.hands[1][8] = 4;
        g.discard_count[0] = 1;     /* ダブルリーチではない通常リーチ */
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 0;
        CHECK(mjg_declare_riichi_with(&g, 0));
        CHECK(g.ippatsu[0] == 1 && g.double_riichi[0] == 0);
        if (g.phase == MJG_PHASE_RON_CHECK) CHECK(mjg_decline_call(&g));
        g.drawn_tile = 8; g.turn = 1; g.phase = MJG_PHASE_DISCARD;
        CHECK(mjg_discard(&g, 8));
        CHECK(mjg_can_ron(&g, &r));
        CHECK(r.yaku_mask & MJ_YAKU_IPPATSU);
    }
    {
        MjGame g; MjEvalResult r;
        /* 槍槓: 加槓牌でロン */
        mjg_setup(&g, MJ_SUIT_PIN, 0, 5002u);
        memset(g.hands, 0, sizeof(g.hands));
        g.melds[0][0].kind = MJ_MELD_PON; g.melds[0][0].rank = 8;
        g.meld_count[0] = 1;
        g.hands[0][8] = 1; g.hands[0][0] = 4; g.hands[0][1] = 4; g.hands[0][2] = 2;
        g.hands[1][0] = 2; g.hands[1][1] = 2; g.hands[1][2] = 2;
        g.hands[1][3] = 1; g.hands[1][4] = 1; g.hands[1][5] = 1;
        g.hands[1][6] = 1; g.hands[1][7] = 1; g.hands[1][8] = 2;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 8;
        CHECK(mjg_do_kan_added(&g, 8));
        CHECK(g.pending_chankan == 1);
        CHECK(mjg_can_ron(&g, &r));
        CHECK(r.yaku_mask & MJ_YAKU_CHANKAN);
    }
    {
        MjGame g; MjEvalResult r;
        /* 海底摸月: 最後のツモで和了 */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 5003u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[0][0] = 2; g.hands[0][1] = 2; g.hands[0][2] = 2;
        g.hands[0][3] = 1; g.hands[0][4] = 1; g.hands[0][5] = 1;
        g.hands[0][6] = 1; g.hands[0][7] = 1; g.hands[0][8] = 3;
        g.wall_pos = g.live_end;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 2;
        g.drawn_rinshan = 0;
        CHECK(mjg_can_tsumo(&g, &r));
        CHECK(r.yaku_mask & MJ_YAKU_HAITEI);
    }
    {
        MjGame g; MjEvalResult r;
        /* 河底撈魚: 海底牌をツモった人の捨て牌でロン */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 5004u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[1][0] = 2; g.hands[1][1] = 2; g.hands[1][2] = 2;
        g.hands[1][3] = 1; g.hands[1][4] = 1; g.hands[1][5] = 1;
        g.hands[1][6] = 1; g.hands[1][7] = 1; g.hands[1][8] = 2;
        g.hands[0][8] = 2; g.hands[0][0] = 4; g.hands[0][1] = 4; g.hands[0][2] = 4;
        g.wall_pos = g.live_end; g.haitei_turn = 0;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 8;
        CHECK(mjg_discard(&g, 8));
        CHECK(mjg_can_ron(&g, &r));
        CHECK(r.yaku_mask & MJ_YAKU_HOUTEI);
    }
    {
        MjGame g; MjEvalResult r;
        /* 三槓子 */
        mjg_setup(&g, MJ_SUIT_SOU, 0, 5005u);
        memset(g.hands, 0, sizeof(g.hands));
        g.melds[0][0].kind = MJ_MELD_KAN_CLOSED; g.melds[0][0].rank = 0; g.melds[0][0].closed = 1;
        g.melds[0][1].kind = MJ_MELD_KAN_OPEN;   g.melds[0][1].rank = 1;
        g.melds[0][2].kind = MJ_MELD_KAN_CLOSED; g.melds[0][2].rank = 2; g.melds[0][2].closed = 1;
        g.meld_count[0] = 3;
        g.hands[0][3] = 3; g.hands[0][4] = 2;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
        CHECK(mjg_can_tsumo(&g, &r));
        CHECK(r.yaku_mask & MJ_YAKU_SANKANTSU);
    }
    {
        MjGame g; MjEvalResult r;
        /* 裏ドラ+赤ドラ: リーチ和了で裏表示のドラと赤5が翻に乗る */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 5006u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[0][0] = 3; g.hands[0][1] = 3; g.hands[0][2] = 3;
        g.hands[0][3] = 1; g.hands[0][4] = 3; g.hands[0][5] = 1;
        g.riichi[0] = 1;
        g.discard_count[0] = 1;     /* 天和回避 */
        g.red_in_hand[0] = 1;
        g.dora_indicators[0] = 6;   /* ドラ8は手に無い */
        g.ura_indicators[0] = 2;    /* 裏ドラは4 (index3) x1 */
        g.dora_indicator_count = 1;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
        CHECK(mjg_can_tsumo(&g, &r));
        CHECK(r.uradora_count == 1);
        CHECK(r.aka_count == 1);
    }
    {
        MjGame g;
        /* 役満チャンス判定で裏ドラを見ない (2026-12-28 本人指示)。
           23423467888855 (待ち5・8) リーチ清一色断ヤオ一盃口は
           ツモでも10翻。裏ドラ上限推定だと旧仕様ではチャンスに
           なっていたが、今は出さない。 */
        mjg_setup(&g, MJ_SUIT_PIN, 0, 5008u);
        memset(g.hands, 0, sizeof(g.hands));
        memset(g.meld_count, 0, sizeof(g.meld_count));
        memset(g.red_in_hand, 0, sizeof(g.red_in_hand));
        g.hands[0][1] = g.hands[0][2] = g.hands[0][3] = 2;
        g.hands[0][4] = 2;
        g.hands[0][5] = g.hands[0][6] = 1;
        g.hands[0][7] = 3;
        g.riichi[0] = 1;
        g.ippatsu[0] = 0;
        g.discard_count[0] = 1;
        g.dora_indicators[0] = 8;  /* ドラ1は手に無い */
        g.dora_indicators[1] = 8;
        g.dora_indicator_count = 2;
        CHECK(mjg_yakuman_state(&g, 0) == 0);
    }
    {
        MjGame g; MjEvalResult r;
        /* 赤5の捨て牌ロンでも赤ドラが付く */
        mjg_setup(&g, MJ_SUIT_PIN, 0, 5007u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[1][0] = 2; g.hands[1][1] = 2; g.hands[1][2] = 2;
        g.hands[1][3] = 1; g.hands[1][4] = 2; g.hands[1][5] = 1;
        g.hands[1][6] = 1; g.hands[1][7] = 1; g.hands[1][8] = 1;
        g.hands[0][4] = 1; g.hands[0][5] = 4; g.hands[0][6] = 4; g.hands[0][7] = 4;
        g.dora_indicators[0] = 8;
        g.red_in_hand[0] = 1;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
        CHECK(mjg_discard(&g, 4));
        CHECK(g.red_discard[0][0] == 1);
        CHECK(mjg_can_ron(&g, &r));
        CHECK(r.aka_count == 1);
    }
    {
        MjGame g;
        MjPoints s0, s1;
        /* 流し満貫: 河が全てヤオ九・鳴かれていない */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 5008u);
        g.discards[0][0] = 0; g.discards[0][1] = 8; g.discards[0][2] = 0;
        g.discard_count[0] = 3;
        g.discards[1][0] = 4; g.discard_count[1] = 1;
        g.wall_pos = g.live_end;
        s0 = g.scores[0]; s1 = g.scores[1];
        g.phase = MJG_PHASE_RON_CHECK; g.call_candidate = 0;
        g.call_options = 0; g.pending_chankan = 0;
        CHECK(mjg_decline_call(&g));
        CHECK(g.phase == MJG_PHASE_OVER && g.winner == -1);
        CHECK(g.nagashi[0] == 1 && g.nagashi[1] == 0);
        CHECK(mj_points_cmp(g.scores[0], mj_points_add_ll(s0, 12000)) == 0 && mj_points_cmp(g.scores[1], mj_points_add_ll(s1, -12000)) == 0);
    }
    {
        MjGame g; MjEvalResult r;
        /* 天和: 親の配牌和了 */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 5009u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[0][0] = 2; g.hands[0][1] = 2; g.hands[0][2] = 2;
        g.hands[0][3] = 1; g.hands[0][4] = 1; g.hands[0][5] = 1;
        g.hands[0][6] = 1; g.hands[0][7] = 1; g.hands[0][8] = 3;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 2;
        CHECK(mjg_can_tsumo(&g, &r));
        CHECK((r.yaku_mask & MJ_YAKU_TENHOU) && r.is_yakuman);
    }
    {
        MjGame g; MjEvalResult r;
        /* 地和: 子の第一ツモ和了 (鳴きなし) */
        mjg_setup(&g, MJ_SUIT_PIN, 0, 5010u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[1][0] = 2; g.hands[1][1] = 2; g.hands[1][2] = 2;
        g.hands[1][3] = 1; g.hands[1][4] = 1; g.hands[1][5] = 1;
        g.hands[1][6] = 1; g.hands[1][7] = 1; g.hands[1][8] = 3;
        g.discard_count[0] = 1;
        g.turn = 1; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 2;
        CHECK(mjg_can_tsumo(&g, &r));
        CHECK((r.yaku_mask & MJ_YAKU_CHIIHOU) && r.is_yakuman);
    }
    {
        MjGame g;
        /* カンドラ後乗り: 大明槓直後はめくれず、捨て牌後にめくれる */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 5011u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[0][0] = 4; g.hands[0][1] = 4; g.hands[0][2] = 4; g.hands[0][4] = 2;
        g.hands[1][4] = 3; g.hands[1][5] = 4; g.hands[1][6] = 4; g.hands[1][7] = 2;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
        CHECK(mjg_discard(&g, 4));
        CHECK(g.call_options & MJG_CALL_KAN);
        CHECK(mjg_do_kan_open(&g));
        CHECK(g.dora_indicator_count == 1 && g.pending_kan_dora == 1);
        CHECK(mjg_discard(&g, g.drawn_tile));
        if (g.phase == MJG_PHASE_RON_CHECK) CHECK(mjg_decline_call(&g));
        CHECK(g.dora_indicator_count == 2 && g.pending_kan_dora == 0);
    }


    {
        MjGame g;
        /* フリテン時は役満でもロン不可 (通常ルール維持) */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 5012u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[1][0] = 3; g.hands[1][1] = 3; g.hands[1][2] = 3;
        g.hands[1][4] = 3; g.hands[1][6] = 1;   /* 四暗刻単騎待ち7 */
        g.discards[1][0] = 6; g.discard_count[1] = 1;  /* 河に7=フリテン */
        g.hands[0][6] = 2; g.hands[0][0] = 4; g.hands[0][1] = 4; g.hands[0][2] = 4;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 6;
        CHECK(mjg_is_furiten(&g, 1));
        CHECK(mjg_discard(&g, 6));
        CHECK(!(g.call_options & MJG_CALL_RON));
        CHECK(mjg_can_ron(&g, NULL) == 0);
    }
    {
        MjGame g; MjEvalResult r;
        /* 役満複合: 天和+四暗刻単騎 = トリプル役満 */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 5013u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[0][0] = 3; g.hands[0][1] = 3; g.hands[0][2] = 3;
        g.hands[0][4] = 3; g.hands[0][6] = 2;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 6;
        CHECK(mjg_can_tsumo(&g, &r));
        CHECK((r.yaku_mask & MJ_YAKU_TENHOU) &&
              (r.yaku_mask & MJ_YAKU_SUUANKOU_TANKI));
        CHECK(r.yakuman_count == 3);
    }


    /* --- v1.12.6: 二人打ち精算 (ロン・ツモとも相手が全額) --- */
    {
        /* 親/子 x ツモ/ロン x 役満/満貫。勝者は常に player0。
           役満 親48000/子32000、満貫 親12000/子8000。
           通常点 (満貫未満) は清一色常時成立のため実局面では発生せず、
           総点数の計算自体は test_mahjong の mj_total_points で検証。 */
        static const int expected[2][2] = { { 12000, 48000 },   /* 親: 満貫, 役満 */
                                            {  8000, 32000 } }; /* 子: 満貫, 役満 */
        int dealer_case, yakuman, is_tsumo;
        for (dealer_case = 0; dealer_case < 2; dealer_case++) {
            for (yakuman = 0; yakuman < 2; yakuman++) {
                for (is_tsumo = 0; is_tsumo < 2; is_tsumo++) {
                    MjGame g;
                    int dealer = dealer_case ? 1 : 0;  /* dealer_case=1 は player0 が子 */
                    int pay = expected[dealer_case][yakuman];
                    setup_pay_case(&g, dealer, yakuman, is_tsumo);
                    if (is_tsumo) {
                        CHECK(mjg_do_tsumo(&g));
                    } else {
                        CHECK(mjg_discard(&g, 8));
                        CHECK(g.call_options & MJG_CALL_RON);
                        CHECK(mjg_do_ron(&g));
                    }
                    CHECK(g.winner == 0);
                    CHECK(g.win_by_tsumo == is_tsumo);
                    CHECK(mj_points_eq_ll(g.win_points, pay));
                    CHECK(mj_points_eq_ll(g.win_result.total_points, pay));
                    CHECK(mj_points_eq_ll(g.scores[0], MJG_START_SCORE + pay));
                    CHECK(mj_points_eq_ll(g.scores[1], MJG_START_SCORE - pay));
                }
            }
        }
    }


    /* --- 赤ドラ枚数設定 (0〜4枚、2026-12-23 本人指示) --- */
    {
        int aka, seed;
        for (aka = 0; aka <= MJG_MAX_AKA; aka++) {
            for (seed = 0; seed < 20; seed++) {
                MjGame g; int i, n = 0;
                mjg_setup_ex2(&g, MJ_SUIT_SOU, 0, 7000u + (unsigned)seed,
                              0, aka);
                CHECK(g.aka_total == aka);
                for (i = 0; i < MJ_WALL_TILES; i++) {
                    if (g.red_wall[i]) { n++; CHECK(g.wall[i] == 4); }
                }
                CHECK(n == aka);
                CHECK(g.red_in_hand[0] + g.red_in_hand[1] <= aka);
            }
        }
        /* 範囲外は丸める */
        {
            MjGame g;
            mjg_setup_ex2(&g, MJ_SUIT_SOU, 0, 7100u, 0, 99);
            CHECK(g.aka_total == MJG_MAX_AKA);
            mjg_setup_ex2(&g, MJ_SUIT_SOU, 0, 7101u, 0, -3);
            CHECK(g.aka_total == 0);
        }
        /* 次局でも設定枚数を維持する */
        {
            MjGame g; int i, n = 0;
            mjg_setup_ex2(&g, MJ_SUIT_SOU, 0, 7200u, 0, 3);
            mjg_next_round(&g, 1, 7201u);
            CHECK(g.aka_total == 3);
            for (i = 0; i < MJ_WALL_TILES; i++) n += g.red_wall[i];
            CHECK(n == 3);
        }
        /* 赤4枚: 手牌に複数枚あれば翻も複数乗る */
        {
            MjGame g; MjEvalResult r;
            mjg_setup_ex2(&g, MJ_SUIT_MAN, 0, 7300u, 0, 4);
            memset(g.hands, 0, sizeof(g.hands));
            g.hands[0][0] = 3; g.hands[0][1] = 3; g.hands[0][2] = 3;
            g.hands[0][3] = 1; g.hands[0][4] = 3; g.hands[0][5] = 1;
            g.discard_count[0] = 1;     /* 天和回避 */
            g.red_in_hand[0] = 3;
            g.dora_indicators[0] = 6;   /* ドラ8は手に無い */
            g.dora_indicator_count = 1;
            g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
            CHECK(mjg_aka_count(&g, 0) == 3);
            CHECK(mjg_can_tsumo(&g, &r));
            CHECK(r.aka_count == 3);
        }
        /* 赤0枚: 赤5は存在しない */
        {
            MjGame g; int i, n = 0;
            mjg_setup_ex2(&g, MJ_SUIT_MAN, 0, 7400u, 0, 0);
            for (i = 0; i < MJ_WALL_TILES; i++) n += g.red_wall[i];
            CHECK(n == 0);
            CHECK(mjg_aka_count(&g, 0) == 0 && mjg_aka_count(&g, 1) == 0);
        }
        /* 複数赤の移動: 5を切ると1枚だけ河へ、ポンで副露へ集まる */
        {
            MjGame g;
            mjg_setup_ex2(&g, MJ_SUIT_PIN, 0, 7500u, 0, 4);
            memset(g.hands, 0, sizeof(g.hands));
            memset(g.melds, 0, sizeof(g.melds));
            g.meld_count[0] = g.meld_count[1] = 0;
            g.discard_count[0] = g.discard_count[1] = 0;
            memset(g.red_discard, 0, sizeof(g.red_discard));
            memset(g.red_meld_count, 0, sizeof(g.red_meld_count));
            g.hands[0][4] = 2; g.hands[0][0] = 4; g.hands[0][1] = 4;
            g.hands[0][2] = 4;
            g.red_in_hand[0] = 2;
            g.hands[1][4] = 2; g.hands[1][6] = 4; g.hands[1][7] = 4;
            g.hands[1][8] = 3;
            g.red_in_hand[1] = 1;
            g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
            CHECK(mjg_discard(&g, 4));
            CHECK(g.red_in_hand[0] == 1);       /* 1枚だけ切れる */
            CHECK(g.red_discard[0][0] == 1);
            CHECK(g.call_options & MJG_CALL_PON);
            CHECK(mjg_do_pon(&g));
            CHECK(g.red_in_hand[1] == 0);
            CHECK(g.red_meld_count[1][0] == 2); /* 河の赤+手牌の赤 */
            CHECK(mjg_aka_count(&g, 1) == 2);
            CHECK(g.red_discard[0][0] == 0);    /* 河からは消える */
        }
    }

    /* ---- ルール設定 (v1.14: 鳴き/ドラ表示/和了縛り) ---- */
    {
        MjgRules rules;
        MjGame g;
        memset(&rules, 0, sizeof(rules));
        rules.naki = MJG_NAKI_ARI;
        rules.dora_display = 2;
        rules.aka_total = 1;
        rules.aotenjou = 0;
        rules.shibari = MJG_SHIBARI_1HAN;
        mjg_setup_rules(&g, MJ_SUIT_SOU, 0, 9100u, &rules);
        CHECK(g.dora_indicator_count == 2);
        CHECK(g.naki_rule == MJG_NAKI_ARI && g.shibari == MJG_SHIBARI_1HAN);
        /* 次局でもルール保持 */
        mjg_next_round(&g, 1, 9101u);
        CHECK(g.dora_indicator_count == 2 && g.shibari == MJG_SHIBARI_1HAN);

        /* ドラ表示なし: 開始時0枚、暗槓してもめくれない */
        rules.dora_display = 0;
        mjg_setup_rules(&g, MJ_SUIT_SOU, 0, 9200u, &rules);
        CHECK(g.dora_indicator_count == 0);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[0][0] = 4; g.hands[0][1] = 4; g.hands[0][2] = 4;
        g.hands[0][3] = 2;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 3;
        CHECK(mjg_do_kan_closed(&g, 0));
        CHECK(g.dora_indicator_count == 0);
        CHECK(mjg_dora_count(&g, 0) == 0 && mjg_ura_count(&g, 0) == 0);

        /* 鳴き暗槓のみ: ポン選択肢が出ない。暗槓はできる */
        rules.dora_display = 1;
        rules.naki = MJG_NAKI_ANKAN_ONLY;
        mjg_setup_rules(&g, MJ_SUIT_PIN, 0, 9300u, &rules);
        memset(g.hands, 0, sizeof(g.hands));
        memset(g.melds, 0, sizeof(g.melds));
        g.meld_count[0] = g.meld_count[1] = 0;
        g.discard_count[0] = g.discard_count[1] = 0;
        g.hands[0][4] = 2; g.hands[0][0] = 4; g.hands[0][1] = 4;
        g.hands[0][2] = 4;
        g.hands[1][4] = 2; g.hands[1][6] = 4; g.hands[1][7] = 4;
        g.hands[1][8] = 3;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
        CHECK(mjg_discard(&g, 4));
        CHECK(!(g.call_options & MJG_CALL_PON));
        CHECK(!(g.call_options & MJG_CALL_CHI));
        CHECK(!(g.call_options & MJG_CALL_KAN));
        /* 鳴きなし: 暗槓もできない */
        rules.naki = MJG_NAKI_NASHI;
        mjg_setup_rules(&g, MJ_SUIT_PIN, 0, 9400u, &rules);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[0][0] = 4; g.hands[0][1] = 4; g.hands[0][2] = 4;
        g.hands[0][3] = 2;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 3;
        {
            int opts[MJ_RANKS];
            CHECK(mjg_kan_options(&g, opts) == 0);
            CHECK(!mjg_do_kan_closed(&g, 0));
        }
        /* 暗槓のみでは暗槓できる */
        g.naki_rule = MJG_NAKI_ANKAN_ONLY;
        {
            int opts[MJ_RANKS];
            CHECK(mjg_kan_options(&g, opts) > 0);
        }

        /* 和了縛り: 清一色ツモは満貫縛りを通り、役満縛りで止まる。
           九蓮宝燈は役満縛りも通る */
        rules.naki = MJG_NAKI_ARI;
        rules.shibari = MJG_SHIBARI_MANGAN;
        mjg_setup_rules(&g, MJ_SUIT_MAN, 0, 9500u, &rules);
        memset(g.hands, 0, sizeof(g.hands));
        /* 12345678912355 (清一色・平和系。刻子4組だと四暗刻になる) */
        g.hands[0][0] = 2; g.hands[0][1] = 2; g.hands[0][2] = 2;
        g.hands[0][3] = 1; g.hands[0][4] = 3; g.hands[0][5] = 1;
        g.hands[0][6] = 1; g.hands[0][7] = 1; g.hands[0][8] = 1;
        g.dora_indicator_count = 0;   /* ドラで数え役満にならないよう固定 */
        g.red_in_hand[0] = 0;
        g.discard_count[0] = 1;       /* 天和にならないよう1打済みにする */
        g.discards[0][0] = 8;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
        CHECK(mjg_can_tsumo(&g, NULL));
        g.shibari = MJG_SHIBARI_YAKUMAN;
        CHECK(!mjg_can_tsumo(&g, NULL));
        memset(g.hands[0], 0, sizeof(g.hands[0]));
        g.hands[0][0] = 3; g.hands[0][1] = 1; g.hands[0][2] = 1;
        g.hands[0][3] = 1; g.hands[0][4] = 2; g.hands[0][5] = 1;
        g.hands[0][6] = 1; g.hands[0][7] = 1; g.hands[0][8] = 3;
        CHECK(mjg_can_tsumo(&g, NULL));
        /* 回帰 (2026-12-23 本人報告): 青天井+役満縛りで
           数え役満でも和了できなかった */
        memset(g.hands[0], 0, sizeof(g.hands[0]));
        g.hands[0][0] = 2; g.hands[0][1] = 2; g.hands[0][2] = 2;
        g.hands[0][3] = 1; g.hands[0][4] = 3; g.hands[0][5] = 1;
        g.hands[0][6] = 1; g.hands[0][7] = 1; g.hands[0][8] = 1;
        g.aotenjou = 1;
        g.shibari = MJG_SHIBARI_YAKUMAN;
        g.dora_indicator_count = 2;
        g.dora_indicators[0] = 3;   /* ドラ5 */
        g.dora_indicators[1] = 3;
        g.drawn_tile = 4;
        {
            MjEvalResult r;
            CHECK(mjg_can_tsumo(&g, &r));
            CHECK(r.han >= 13 && r.is_yakuman &&
                  (r.yaku_mask & MJ_YAKU_KAZOE));
        }
        /* 役満縛りでは流し満貫は成立しない */
        setup_ryuukyoku_case(&g, 0, 1, 0);
        g.shibari = MJG_SHIBARI_YAKUMAN;
        g.discards[0][0] = 0; g.discards[0][1] = 8; g.discards[0][2] = 0;
        g.discard_count[0] = 3;
        CHECK(mjg_decline_call(&g));
        CHECK(g.nagashi[0] == 0 && g.nagashi_points[0] == 0);
    }


    /* ---- v1.16: 本場・ノーテン罰符・精算スナップショット ---- */
    {
        MjGame g;
        /* 親ツモ満貫 + 2本場 + 供託1本: 12000+600+1000 */
        setup_pay_case(&g, 0, 0, 1);
        g.honba = 2;
        g.kyoutaku = 1;
        g.scores[0] = mj_points_from_ll(25000);
        g.scores[1] = mj_points_from_ll(24000);
        CHECK(mjg_do_tsumo(&g));
        CHECK(mj_points_eq_ll(g.win_points, 12000));
        CHECK(g.honba_at_result == 2 && g.honba_points == 600);
        CHECK(g.kyoutaku_before == 1 && g.kyoutaku_gained == 1000);
        CHECK(mj_points_eq_ll(g.scores_before[0], 25000));
        CHECK(mj_points_eq_ll(g.scores_before[1], 24000));
        CHECK(mj_points_eq_ll(g.score_delta[0], 13600));
        CHECK(mj_points_eq_ll(g.score_delta[1], -12600));
        CHECK(mj_points_eq_ll(g.scores[0], 38600));
        CHECK(mj_points_eq_ll(g.scores[1], 11400));
        CHECK(g.honba == 3);            /* 親和了で次局は3本場 */
        mjg_next_round(&g, 0, 16100u);
        CHECK(g.honba == 3);            /* 次局へ持ち越し */
        CHECK(mj_points_eq_ll(g.score_delta[0], 0));
    }
    {
        MjGame g;
        /* 子ツモ満貫 + 2本場: 8000+600、親交代で本場は0に戻る */
        setup_pay_case(&g, 1, 0, 1);
        g.honba = 2;
        g.scores[0] = mj_points_from_ll(25000);
        g.scores[1] = mj_points_from_ll(25000);
        CHECK(mjg_do_tsumo(&g));
        CHECK(mj_points_eq_ll(g.score_delta[0], 8600));
        CHECK(mj_points_eq_ll(g.score_delta[1], -8600));
        CHECK(g.honba == 0);
    }
    {
        MjGame g;
        /* 親ロン役満 + 1本場: 48000+300 */
        setup_pay_case(&g, 0, 1, 0);
        g.honba = 1;
        CHECK(mjg_discard(&g, 8));
        CHECK(g.call_options & MJG_CALL_RON);
        CHECK(mjg_do_ron(&g));
        CHECK(mj_points_eq_ll(g.win_points, 48000));
        CHECK(mj_points_eq_ll(g.score_delta[0], 48300));
        CHECK(mj_points_eq_ll(g.score_delta[1], -48300));
        CHECK(g.honba == 2);
    }
    {
        MjGame g;
        /* 流局: 片方だけ聴牌でノーテン罰符3000、供託持ち越し、本場+1 */
        setup_ryuukyoku_case(&g, 0, 1, 0);
        g.honba = 2;
        g.kyoutaku = 2;
        g.scores[0] = mj_points_from_ll(23000);
        g.scores[1] = mj_points_from_ll(23000);
        CHECK(mjg_decline_call(&g));
        CHECK(g.phase == MJG_PHASE_OVER && g.winner == -1);
        CHECK(g.tenpai[0] == 1 && g.tenpai[1] == 0);
        CHECK(g.noten_penalty == 3000);
        CHECK(mj_points_eq_ll(g.score_delta[0], 3000));
        CHECK(mj_points_eq_ll(g.score_delta[1], -3000));
        CHECK(mj_points_eq_ll(g.scores[0], 26000));
        CHECK(mj_points_eq_ll(g.scores[1], 20000));
        CHECK(g.kyoutaku == 2 && g.kyoutaku_before == 2);
        CHECK(g.honba_at_result == 2 && g.honba == 3);
    }
    {
        MjGame g;
        /* 流局: 両者聴牌・両者ノーテンは罰符なし */
        setup_ryuukyoku_case(&g, 0, 1, 1);
        CHECK(mjg_decline_call(&g));
        CHECK(g.noten_penalty == 0);
        CHECK(mj_points_eq_ll(g.score_delta[0], 0));
        CHECK(mj_points_eq_ll(g.score_delta[1], 0));
        setup_ryuukyoku_case(&g, 1, 0, 0);
        CHECK(mjg_decline_call(&g));
        CHECK(g.noten_penalty == 0);
        CHECK(mj_points_eq_ll(g.score_delta[0], 0));
        CHECK(mj_points_eq_ll(g.score_delta[1], 0));
        /* CPUだけ聴牌ならこちらが3000払う */
        setup_ryuukyoku_case(&g, 0, 0, 1);
        CHECK(mjg_decline_call(&g));
        CHECK(g.noten_penalty == 3000);
        CHECK(mj_points_eq_ll(g.score_delta[0], -3000));
        CHECK(mj_points_eq_ll(g.score_delta[1], 3000));
    }
    {
        MjGame g;
        /* 流し満貫成立時はノーテン罰符を付けない (親12000のみ) */
        setup_ryuukyoku_case(&g, 0, 1, 0);
        g.discards[0][0] = 0; g.discards[0][1] = 8; g.discards[0][2] = 0;
        g.discard_count[0] = 3;
        g.scores[0] = mj_points_from_ll(25000);
        g.scores[1] = mj_points_from_ll(25000);
        CHECK(mjg_decline_call(&g));
        CHECK(g.nagashi[0] == 1 && g.nagashi_points[0] == 12000);
        CHECK(g.noten_penalty == 0);
        CHECK(mj_points_eq_ll(g.score_delta[0], 12000));
        CHECK(mj_points_eq_ll(g.score_delta[1], -12000));
    }


    /* ---------- 境界漏れ硬化 (v1.18.2) ---------- */
    {
        MjGame g;
        /* rules NULL は既定値で開始できる */
        mjg_setup_rules(&g, MJ_SUIT_SOU, 0, 12345, NULL);
        CHECK(g.phase == MJG_PHASE_DISCARD);
        /* dealer 範囲外は 0 に丸める */
        mjg_setup_rules(&g, MJ_SUIT_SOU, 99, 12345, NULL);
        CHECK(g.dealer == 0 && g.turn == 0);
        mjg_setup_rules(&g, (MjSuit)99, -1, 12345, NULL);
        CHECK(g.dealer == 0);
        /* player 範囲外 */
        CHECK(mjg_is_menzen(&g, 99) == 0);
        CHECK(mjg_is_menzen(&g, -1) == 0);
        CHECK(mjg_dora_count(&g, 99) == 0);
        CHECK(mjg_aka_count(&g, -1) == 0);
        CHECK(mjg_is_furiten(&g, 99) == 0);
        CHECK(mjg_wall_remaining(NULL) == 0);
        CHECK(mjg_dora_rank(99) == 0);
        CHECK(mjg_dora_rank(-1) == 0);
        /* 加槓 rank 検証 (hands[me][rank] の前に弾く) */
        CHECK(mjg_do_kan_added(&g, -1) == 0);
        CHECK(mjg_do_kan_added(&g, 9) == 0);
        CHECK(mjg_do_kan_added(&g, 1000000) == 0);
        CHECK(mjg_do_kan_closed(&g, -1) == 0);
        CHECK(mjg_do_chi(&g, 99) == 0);
        /* 河が満杯なら捨てられない (discard_count < 36 ガード) */
        mjg_setup_rules(&g, MJ_SUIT_SOU, 0, 777, NULL);
        g.discard_count[g.turn] = MJG_MAX_DISCARDS;
        {
            int r0;
            for (r0 = 0; r0 < MJ_RANKS; r0++)
                if (g.hands[g.turn][r0] > 0) break;
            CHECK(r0 < MJ_RANKS);
            CHECK(mjg_discard(&g, r0) == 0);
            CHECK(g.discard_count[g.turn] == MJG_MAX_DISCARDS);
        }
        /* 副露が4つある状態では鳴けない (add_meld 容量ガード) */
        mjg_setup_rules(&g, MJ_SUIT_SOU, 0, 888, NULL);
        g.phase = MJG_PHASE_RON_CHECK;
        g.call_candidate = 0;
        g.last_discarder = 1;
        g.last_discard = 4;
        g.call_options = MJG_CALL_PON | MJG_CALL_KAN;
        g.meld_count[0] = 4;
        g.hands[0][4] = 3;
        CHECK(mjg_do_pon(&g) == 0);
        CHECK(mjg_do_kan_open(&g) == 0);
        CHECK(g.meld_count[0] == 4);
    }


    /* ---- ローカル役追加分: オープンリーチ・連勝・連続槓・欠牌和 ---- */
    {
        MjGame g;
        /* オープンリーチ宣言と通常宣言の委譲 */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 20261223u);
        memset(g.hands, 0, sizeof(g.hands));
        /* 1234567891233 + 4 (4を切って聴牌) */
        g.hands[0][0] = 2; g.hands[0][1] = 2; g.hands[0][2] = 3;
        g.hands[0][3] = 2; g.hands[0][4] = 1; g.hands[0][5] = 1;
        g.hands[0][6] = 1; g.hands[0][7] = 1; g.hands[0][8] = 1;
        g.hands[1][0] = 4; g.hands[1][3] = 4; g.hands[1][6] = 4;
        g.hands[1][8] = 1;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 3;
        g.local_yaku_mask = MJ_LOCAL_OPEN_RIICHI;
        CHECK(mjg_declare_riichi_with_open(&g, 3, 1));
        CHECK(g.riichi[0] == 1 && g.open_riichi[0] == 1);

        mjg_setup(&g, MJ_SUIT_MAN, 0, 20261224u);
        memset(g.hands, 0, sizeof(g.hands));
        g.hands[0][0] = 2; g.hands[0][1] = 2; g.hands[0][2] = 3;
        g.hands[0][3] = 2; g.hands[0][4] = 1; g.hands[0][5] = 1;
        g.hands[0][6] = 1; g.hands[0][7] = 1; g.hands[0][8] = 1;
        g.hands[1][0] = 4; g.hands[1][3] = 4; g.hands[1][6] = 4;
        g.hands[1][8] = 1;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 3;
        CHECK(mjg_declare_riichi_with(&g, 3));
        CHECK(g.riichi[0] == 1 && g.open_riichi[0] == 0);
    }
    {
        MjGame g;
        MjEvalResult r;
        /* オープンリーチへの振り込みは役満払い。振り込んだ側も
           リーチしていたら通常点数 (2026-12-25 本人指示) */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 20261227u);
        memset(g.hands, 0, sizeof(g.hands));
        /* 2343454567899 待ち6 (門前、役満ではない形) */
        g.hands[0][1] = 1; g.hands[0][2] = 2; g.hands[0][3] = 3;
        g.hands[0][4] = 2; g.hands[0][5] = 1; g.hands[0][6] = 1;
        g.hands[0][7] = 1; g.hands[0][8] = 2;
        g.discard_count[0] = 1; g.discards[0][0] = 0;
        g.discard_count[1] = 1; g.discards[1][0] = 5;
        g.dora_indicators[0] = 0; g.dora_indicator_count = 1;
        g.riichi[0] = 1; g.open_riichi[0] = 1;
        g.local_yaku_mask = MJ_LOCAL_OPEN_RIICHI;
        g.phase = MJG_PHASE_RON_CHECK;
        g.call_candidate = 0; g.last_discarder = 1; g.last_discard = 5;
        g.call_options = MJG_CALL_RON;
        CHECK(mjg_can_ron(&g, &r));
        CHECK(r.is_yakuman && r.yakuman_count == 1);
        /* 表示用フラグ (役一覧で「2翻」でなく「役満払い」) */
        CHECK(r.open_riichi_yakuman == 1);
        /* 親の役満ロン = 48000 */
        CHECK(mj_points_cmp(r.total_points,
                            mj_points_from_ll(48000)) == 0);
        /* 振り込んだ側もリーチなら通常点数に戻る */
        g.riichi[1] = 1;
        CHECK(mjg_can_ron(&g, &r));
        CHECK(!r.is_yakuman && r.open_riichi_yakuman == 0);
        CHECK(mj_points_cmp(r.total_points,
                            mj_points_from_ll(48000)) < 0);
    }
    {
        MjGame g;
        MjEvalResult r;
        /* 八連荘: 連勝7から和了で役満、次局へ持ち越し */
        setup_pay_case(&g, 0, 0, 1);
        g.local_yaku_mask = MJ_LOCAL_HACHIRENCHAN;
        g.win_streak[0] = 7;
        g.win_streak[1] = 3;
        CHECK(mjg_can_tsumo(&g, &r));
        CHECK((r.local_yaku_mask & MJ_LOCAL_HACHIRENCHAN) &&
              r.is_yakuman);
        CHECK(mjg_do_tsumo(&g));
        CHECK(g.win_streak[0] == 8 && g.win_streak[1] == 0);
        mjg_next_round(&g, 0, 20261225u);
        CHECK(g.win_streak[0] == 8);        /* 持ち越し */
        CHECK(g.open_riichi[0] == 0 && g.consecutive_kan[0] == 0 &&
              g.first_turn_kan_player == -1);
        /* 流局で連勝リセット */
        setup_ryuukyoku_case(&g, 0, 1, 0);
        g.win_streak[0] = 5;
        g.win_streak[1] = 2;
        CHECK(mjg_decline_call(&g));
        CHECK(g.phase == MJG_PHASE_OVER);
        CHECK(g.win_streak[0] == 0 && g.win_streak[1] == 0);
    }
    {
        MjGame g;
        /* 第1巡暗槓→連続槓→捨て牌でリセット */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 20261226u);
        memset(g.hands, 0, sizeof(g.hands));
        memset(g.melds, 0, sizeof(g.melds));
        g.meld_count[0] = g.meld_count[1] = 0;
        g.discard_count[0] = g.discard_count[1] = 0;
        g.any_call_made = 0;
        g.hands[0][0] = 4; g.hands[0][1] = 4; g.hands[0][2] = 4;
        g.hands[0][3] = 2;
        g.hands[1][4] = 4; g.hands[1][5] = 4; g.hands[1][6] = 4;
        g.hands[1][8] = 1;
        g.turn = 0; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 3;
        CHECK(mjg_do_kan_closed(&g, 0));
        CHECK(g.first_turn_kan_player == 0);
        CHECK(g.consecutive_kan[0] == 1 && g.drawn_rinshan == 1);
        CHECK(mjg_do_kan_closed(&g, 1));
        CHECK(g.consecutive_kan[0] == 2);
        CHECK(mjg_discard(&g, g.drawn_tile));
        CHECK(g.consecutive_kan[0] == 0);
        CHECK(g.first_turn_kan_player == -1);
    }
    {
        MjGame g;
        MjEvalResult r;
        /* 欠牌和: 相手の河に待ち牌3が2枚+ドラ表示3+手牌の3が2枚。
           和了牌自体を除いて見え5枚 */
        mjg_setup(&g, MJ_SUIT_MAN, 1, 20261227u);
        memset(g.hands, 0, sizeof(g.hands));
        memset(g.melds, 0, sizeof(g.melds));
        g.meld_count[0] = g.meld_count[1] = 0;
        /* player0: 1234567894563 (単騎3待ち) */
        g.hands[0][0] = 1; g.hands[0][1] = 1; g.hands[0][2] = 2;
        g.hands[0][3] = 2; g.hands[0][4] = 2; g.hands[0][5] = 2;
        g.hands[0][6] = 1; g.hands[0][7] = 1; g.hands[0][8] = 1;
        /* player1: 3を切る */
        g.hands[1][0] = 4; g.hands[1][1] = 4; g.hands[1][3] = 4;
        g.hands[1][2] = 2;
        g.discards[1][0] = 2; g.discards[1][1] = 2;
        g.discard_count[1] = 2;
        g.discards[0][0] = 0;
        g.discard_count[0] = 1;
        g.dora_indicators[0] = 2;
        g.dora_indicator_count = 1;
        g.red_in_hand[0] = g.red_in_hand[1] = 0;
        g.local_yaku_mask = MJ_LOCAL_KEPPAIHOU;
        g.turn = 1; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 2;
        CHECK(mjg_discard(&g, 2));
        CHECK(g.phase == MJG_PHASE_RON_CHECK);
        CHECK(g.call_options & MJG_CALL_RON);
        CHECK(mjg_can_ron(&g, &r));
        CHECK((r.local_yaku_mask & MJ_LOCAL_KEPPAIHOU) != 0);
    }


    {
        MjgRules rules;
        MjGame g;
        int next_round, next_dealer;
        /* 対局の長さ・飛びなし・ドラ増殖 (v1.26.5) */
        memset(&rules, 0, sizeof(rules));
        rules.naki = MJG_NAKI_ARI;
        rules.dora_display = 1;
        rules.aka_total = 1;
        rules.shibari = MJG_SHIBARI_1HAN;
        rules.match_length = MJG_LENGTH_TONPU;
        rules.dora_growth = 1;
        mjg_setup_rules(&g, MJ_SUIT_SOU, 0, 12650u, &rules);
        CHECK(g.round_index == 0 && g.dora_indicator_count == 1);
        g.round_index = 1; mjg_next_round(&g, 1, 12651u);
        CHECK(g.dora_indicator_count == 2);
        g.round_index = 9; mjg_next_round(&g, 0, 12652u);
        CHECK(g.dora_indicator_count == 4);  /* 開始時は最大4枚 */
        CHECK(mjg_match_final_round(MJG_LENGTH_ONE) == 0);
        CHECK(mjg_match_final_round(MJG_LENGTH_TONPU) == 3);
        CHECK(mjg_match_final_round(MJG_LENGTH_HANCHAN) == 7);
        CHECK(mjg_match_final_round(MJG_LENGTH_ENDLESS) == -1);
        /* 飛びありはマイナスで終局、飛びなし/エンドレスは続く */
        g.phase = MJG_PHASE_OVER; g.winner = 0; g.dealer = 0;
        g.round_index = 0;
        g.scores[0] = mj_points_from_ll(60000);
        g.scores[1] = mj_points_from_ll(-10000);
        g.tobi_nashi = 0;
        CHECK(mjg_match_is_over(&g));
        g.tobi_nashi = 1;
        CHECK(!mjg_match_is_over(&g));
        g.tobi_nashi = 0; g.match_length = MJG_LENGTH_ENDLESS;
        CHECK(!mjg_match_is_over(&g));
        /* オーラス子和了は終局、親トップ和了はあがりやめ */
        g.match_length = MJG_LENGTH_TONPU; g.round_index = 3;
        g.scores[0] = mj_points_from_ll(20000);
        g.scores[1] = mj_points_from_ll(30000);
        g.dealer = 0; g.winner = 1;
        CHECK(mjg_match_is_over(&g));
        g.winner = 0;
        CHECK(!mjg_match_is_over(&g));  /* 親が負けているので連荘 */
        g.scores[0] = mj_points_from_ll(40000);
        g.scores[1] = mj_points_from_ll(10000);
        CHECK(mjg_match_is_over(&g));
        /* 連荘では局が進まず、子和了/流局では進む */
        g.round_index = 2; g.dealer = 1; g.winner = 1;
        mjg_match_next(&g, &next_round, &next_dealer);
        CHECK(next_round == 2 && next_dealer == 1);
        g.winner = 0;
        mjg_match_next(&g, &next_round, &next_dealer);
        CHECK(next_round == 3 && next_dealer == 0);
        g.winner = -1;
        mjg_match_next(&g, &next_round, &next_dealer);
        CHECK(next_round == 3 && next_dealer == 0);
    }
    {
        MjGame g;
        /* 祝儀: 役満10枚 + 裏ドラ/赤ドラも数えて2000点/枚を合算 */
        setup_pay_case(&g, 0, 1, 1);
        g.shugi = 1;
        g.riichi[0] = 1; g.ippatsu[0] = 1;
        g.ura_indicators[0] = 0;      /* 裏ドラ2 (手に2が1枚) */
        g.red_in_hand[0] = 1;         /* 赤5が1枚 */
        CHECK(mjg_do_tsumo(&g));
        CHECK(g.shugi_yakuman == 10);
        CHECK(g.shugi_ippatsu == 1 && g.shugi_uradora == 1 &&
              g.shugi_aka == 1);
        CHECK(g.shugi_gained == 13 && g.shugi_points == 26000);
        CHECK(g.shugi_chips[0] == 13);
        /* 親役満48000 + 祝儀26000 (供託・本場なし) */
        CHECK(mj_points_eq_ll(g.scores[0], MJG_START_SCORE + 74000));
        CHECK(mj_points_eq_ll(g.scores[1], MJG_START_SCORE - 74000));
        /* 祝儀OFFでは加算しない */
        setup_pay_case(&g, 0, 1, 1);
        g.shugi = 0;
        CHECK(mjg_do_tsumo(&g));
        CHECK(g.shugi_gained == 0 && g.shugi_points == 0);
        CHECK(mj_points_eq_ll(g.scores[0], MJG_START_SCORE + 48000));
    }
    {
        MjGame g;
        int d;
        /* CPU降り: 相手リーチで遠い手は現物を切る */
        mjg_setup(&g, MJ_SUIT_MAN, 0, 12653u);
        memset(g.hands, 0, sizeof(g.hands));
        memset(g.melds, 0, sizeof(g.melds));
        g.meld_count[0] = g.meld_count[1] = 0;
        /* CPU: 1111444477779 + 5 (遠い手、現物は1) */
        g.hands[1][0] = 4; g.hands[1][3] = 4; g.hands[1][6] = 4;
        g.hands[1][8] = 1; g.hands[1][4] = 1;
        g.discard_count[0] = 1; g.discards[0][0] = 0;
        g.discarded_mask[0] = 1 << 0;
        g.riichi[0] = 1;
        g.turn = 1; g.phase = MJG_PHASE_DISCARD; g.drawn_tile = 4;
        g.forbidden_discard = -1;
        d = mjg_cpu_discard_decision(&g);
        CHECK(d == 0);
        /* 相手がリーチしていなければ通常の最善切り (現物に縛られない) */
        g.riichi[0] = 0;
        d = mjg_cpu_discard_decision(&g);
        CHECK(d >= 0 && g.hands[1][d] > 0);
        /* 相手リーチ中は遠い手で鳴かない */
        g.riichi[0] = 1;
        g.phase = MJG_PHASE_RON_CHECK;
        g.call_candidate = 1; g.last_discarder = 0; g.last_discard = 0;
        g.call_options = MJG_CALL_PON;
        CHECK(mjg_cpu_call_decision(&g, NULL) == MJG_ACT_PASS);
    }
    {
        MjGame g;
        int d, level;
        /* オープンリーチ: 手牌公開で待ちが確定しているので、
           普通以上は現物が無くても待ち牌を切らない。
           相手 1119992346788 待ち5・7・8、河は2 (現物、フリテンでない)。
           CPU手に現物2は無く、筋の5 (待ち) と安全な1・9・字牌。
           旧実装は筋を最安全として5を切って放銃していた。 */
        for (level = 0; level <= 3; level++) {
            mjg_setup(&g, MJ_SUIT_SOU, 0, 12345u);
            memset(g.hands, 0, sizeof(g.hands));
            memset(g.melds, 0, sizeof(g.melds));
            g.meld_count[0] = g.meld_count[1] = 0;
            g.hands[0][0] = 3; g.hands[0][8] = 3; g.hands[0][1] = 1;
            g.hands[0][2] = 1; g.hands[0][3] = 1; g.hands[0][5] = 1;
            g.hands[0][6] = 1; g.hands[0][7] = 2;
            g.discard_count[0] = 1; g.discards[0][0] = 1;
            g.discarded_mask[0] = 1 << 1;
            g.riichi[0] = 1; g.open_riichi[0] = 1; g.riichi[1] = 0;
            g.hands[1][4] = 1; g.hands[1][0] = 2; g.hands[1][8] = 2;
            g.hands[1][9] = 2; g.hands[1][10] = 2; g.hands[1][11] = 1;
            g.hands[1][12] = 1; g.hands[1][13] = 1; g.hands[1][14] = 1;
            g.hands[1][15] = 1;
            g.turn = 1; g.phase = MJG_PHASE_DISCARD;
            g.drawn_tile = 4; g.forbidden_discard = -1;
            g.cpu_level = level == 0 ? MJG_CPU_NORMAL :
                          level == 1 ? MJG_CPU_ADVANCED :
                          level == 2 ? MJG_CPU_ONI : MJG_CPU_BEGINNER;
            d = mjg_cpu_discard_decision(&g);
            if (g.cpu_level == MJG_CPU_BEGINNER)
                CHECK(d >= 0);  /* 入門は降りないので振ってよい */
            else
                CHECK(d != 4 && d != 6 && d != 7);  /* 待ち5・7・8を切らない */
        }
    }

    test_deal_bias();
    printf("test_game: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
