#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "multi.h"

static int checks = 0, failures = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; \
    printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

static long long pts_ll(MjPoints p)
{
    char buf[64];
    mj_format_points(buf, sizeof(buf), p);
    { char clean[64]; int i,j=0; for(i=0;buf[i];i++) if(buf[i]!=44) clean[j++]=buf[i]; clean[j]=0; return strtoll(clean,NULL,10); }
}
static void play_round(MjmGame *g)
{
    int guard = 0;
    while (g->phase != MJM_PHASE_OVER && guard++ < 10000) {
        if (g->phase == MJM_PHASE_CALL) {
            if (g->call_options & MJM_CALL_RON)
                mjm_do_call(g, MJM_CALL_RON, -1);
            else
                mjm_do_call(g, 0, -1);
        } else if (g->turn == 0) {
            int tile;
            if (mjm_can_tsumo(g, NULL)) { mjm_do_tsumo(g); break; }
            if (mjm_can_kita(g)) { mjm_do_kita(g); continue; }
            if (mjm_can_riichi(g)) {
                int out[34], i, done = 0;
                mjm_riichi_discards(g, out);
                for (i = 0; i < 34; i++) if (out[i]) {
                    mjm_declare_riichi(g, i, 0); done = 1; break;
                }
                if (done) continue;
            }
            tile = mjm_cpu_discard_choice(g, 0);
            if (tile < 0 || !mjm_discard(g, tile)) {
                CHECK(0);
                break;
            }
        } else {
            if (mjm_cpu_step(g) == MJM_ACT_NONE) { CHECK(0); break; }
        }
    }
    CHECK(g->phase == MJM_PHASE_OVER);
    CHECK(guard < 10000);
}
static void test_players(int players, unsigned seed_base)
{
    int round, wins = 0, draws = 0;
    for (round = 0; round < 60; round++) {
        MjmRules rules;
        MjmGame g;
        long long sum = 0;
        int p;
        memset(&rules, 0, sizeof(rules));
        rules.players = players;
        rules.naki = 0;
        rules.dora_display = 1;
        rules.aka_per_suit = 1;
        rules.shibari = 1;
        rules.match_length = 1;
        rules.kita = 1;
        rules.local_yaku_mask = MJ_LOCAL_ALL;
        mjm_setup(&g, &rules, seed_base + round * 7919u);
        CHECK(g.wall_total == (players == 3 ? 108 : 136));
        CHECK(mjm_hand_total(&g, 0) == 14);
        play_round(&g);
        for (p = 0; p < players; p++) sum += pts_ll(g.scores[p]);
        /* 供託が残る流局を除き、点数合計は初期合計と一致する */
        CHECK(sum + g.kyoutaku * 1000LL ==
              (players == 3 ? 105000LL : 100000LL));
        if (g.winner_mask) wins++; else draws++;
    }
    printf("%d players: wins=%d draws=%d\n", players, wins, draws);
    CHECK(wins > 30);
}
static void test_match_flow(void)
{
    MjmRules rules;
    MjmGame g;
    int guard = 0;
    memset(&rules, 0, sizeof(rules));
    rules.players = 4; rules.dora_display = 1; rules.aka_per_suit = 1;
    rules.shibari = 1; rules.match_length = 1; rules.kita = 1;
    mjm_setup(&g, &rules, 424242u);
    while (!mjm_match_is_over(&g) && guard++ < 40) {
        play_round(&g);
        if (mjm_match_is_over(&g)) break;
        mjm_next_round(&g, 1000u + guard * 131u);
    }
    CHECK(mjm_match_is_over(&g));
    CHECK(guard < 40);
}
static void test_kita(void)
{
    MjmRules rules;
    MjmGame g;
    int i;
    memset(&rules, 0, sizeof(rules));
    rules.players = 3; rules.dora_display = 1; rules.aka_per_suit = 1;
    rules.shibari = 1; rules.match_length = 1; rules.kita = 1;
    mjm_setup(&g, &rules, 777u);
    /* 手牌に北を1枚持たせる (合計14枚を保つ) */
    if (g.hand[0][30] == 0) {
        for (i = 0; i < 34; i++)
            if (i != 30 && g.hand[0][i] > 0) {
                g.hand[0][i]--; g.hand[0][30]++; break;
            }
    }
    g.phase = MJM_PHASE_DISCARD; g.turn = 0; g.riichi[0] = 0;
    g.drawn_tile = 0;
    CHECK(mjm_can_kita(&g));            /* ツモ後 */
    g.drawn_tile = -1;
    CHECK(mjm_can_kita(&g));            /* 鳴き直後相当 */
    /* ポン直後: 副露1組・手牌11枚・ツモ牌なしでも抜ける */
    g.meld_count[0] = 1;
    for (i = 0; i < 34 && mjm_hand_total(&g, 0) > 11; i++)
        while (i != 30 && g.hand[0][i] > 0 &&
               mjm_hand_total(&g, 0) > 11)
            g.hand[0][i]--;
    CHECK(mjm_hand_total(&g, 0) == 11);
    CHECK(mjm_can_kita(&g));
    /* リーチ後は手牌の北は抜けず、ツモった北だけ抜ける */
    g.riichi[0] = 1; g.drawn_tile = 0;
    CHECK(!mjm_can_kita(&g));
    g.drawn_tile = 30;
    CHECK(mjm_can_kita(&g));
    /* 北を持っていなければ抜けない */
    g.riichi[0] = 0; g.hand[0][30] = 0;
    CHECK(!mjm_can_kita(&g));
    /* 回帰 (2026-12-26 本人報告の調査): 嶺上牌は王牌先頭4枚だけ。
       3人は北抜き+カンで嶺上5回以上があり得て、5回目にドラ表示牌
       そのものを引くと手牌+副露+表示で同種5枚になり評価が落ちて
       和了できなくなっていた。5回目以降は生牌末尾から取る。 */
    mjm_setup(&g, &rules, 778u);
    memset(g.hand, 0, sizeof(g.hand));
    memset(g.hand_red, 0, sizeof(g.hand_red));
    g.meld_count[0] = g.meld_count[1] = g.meld_count[2] = 0;
    g.hand[0][30] = 1;
    for (i = 0; i < 13; i++) g.hand[0][9 + (i % 9)]++;
    g.turn = 0; g.phase = MJM_PHASE_DISCARD; g.riichi[0] = 0;
    g.drawn_tile = 30;
    g.rinshan_pos = g.wall_total - 10;  /* 嶺上4回消費済み */
    g.live_end = g.wall_total - 18;
    g.wall[g.wall_total - 10].tile = 27;  /* ドラ表示牌の位置 */
    g.wall[g.wall_total - 10].red = 0;
    g.wall[g.live_end - 1].tile = 8;      /* 生牌末尾 (9筒) */
    g.wall[g.live_end - 1].red = 0;
    CHECK(mjm_can_kita(&g));
    CHECK(mjm_do_kita(&g));
    CHECK(g.drawn_rinshan && g.drawn_tile == 8);
    CHECK(g.rinshan_pos == g.wall_total - 10);
}
/* 配牌の偏り (隠し設定) が3人・4人でも項目ごとに効くこと。
 * 以前は3人・4人対局に選別処理が無く全く効いていなかった。
 * -4 / -2 / 0 / +2 / +4 の平均が段階どおり並ぶか見る。 */
static void test_deal_bias(void)
{
    enum { N = 160 };
    int players, item, li;
    for (players = 3; players <= 4; players++) {
        for (item = 0; item < 5; item++) {
            double metric[5];
            for (li = 0; li < 5; li++) {
                int lvl = li * 2 - 4, b[5] = { 0, 0, 0, 0, 0 }, i;
                double sum = 0;
                b[item] = lvl;
                mjm_set_deal_bias(b[0], b[1], b[2], b[3], b[4]);
                for (i = 0; i < N; i++) {
                    MjmRules rules;
                    MjmGame g;
                    int h[34], sh0, k, pp, useful = 0;
                    memset(&rules, 0, sizeof(rules));
                    rules.players = players;
                    rules.dora_display = 1;
                    rules.aka_per_suit = 1;
                    rules.kita = 1;
                    rules.match_length = 1;
                    mjm_setup(&g, &rules, 2000003u + i * 104729u);
                    memcpy(h, g.hand[0], sizeof(h));
                    h[g.drawn_tile]--;   /* 親のツモ牌を除いた配牌13枚 */
                    sh0 = mj_shanten34(h, 0);
                    switch (item) {
                    case 0: sum += -sh0; break;
                    case 1: {
                        double cs = 0;
                        for (pp = 1; pp < players; pp++)
                            cs += mj_shanten34(g.hand[pp], 0);
                        sum += -cs / (players - 1);
                        break;
                    }
                    case 2:
                        sum += h[sim_dora_from_indicator(g.dora_ind[0])];
                        break;
                    case 3:
                        sum += g.hand_red[0] - (g.drawn_red ? 1 : 0);
                        break;
                    default:
                        for (k = 0; k < 3; k++) {
                            int c[34];
                            memcpy(c, h, sizeof(c));
                            c[g.wall[13 * players + k * players].tile]++;
                            if (mj_shanten34(c, 0) < sh0) useful++;
                        }
                        sum += useful;
                        break;
                    }
                }
                metric[li] = sum / N;
            }
            CHECK(metric[0] < metric[1]);
            CHECK(metric[1] < metric[2]);
            CHECK(metric[2] < metric[3]);
            CHECK(metric[3] < metric[4]);
        }
    }
    mjm_set_deal_bias(0, 0, 0, 0, 0);
}
static void test_open_riichi_defense(void)
{
    /* オープンリーチ: 普通以上は公開手牌の待ちを切らない。
       p0 索子1119992346788 待ち5・7・8索、河は2索 (フリテンでない)。
       CPU(p1) は萬子テンパイ形+5索 (待ち) で、旧実装は
       テンパイ維持を優先して5索を切って放銃していた。 */
    int level;
    for (level = 0; level < 4; level++) {
        MjmRules rules;
        MjmGame m;
        int tile;
        memset(&rules, 0, sizeof(rules));
        rules.players = 4; rules.dora_display = 1;
        rules.aka_per_suit = 1; rules.shibari = 1;
        rules.match_length = 1; rules.local_yaku_mask = MJ_LOCAL_ALL;
        rules.cpu_level = level;  /* 0普通 1入門 2上級 3鬼 */
        mjm_setup(&m, &rules, 999u);
        memset(m.hand, 0, sizeof(m.hand));
        memset(m.melds, 0, sizeof(m.melds));
        m.meld_count[0] = m.meld_count[1] = 0;
        m.meld_count[2] = m.meld_count[3] = 0;
        m.hand[0][18] = 3; m.hand[0][26] = 3; m.hand[0][19] = 1;
        m.hand[0][20] = 1; m.hand[0][21] = 1; m.hand[0][23] = 1;
        m.hand[0][24] = 1; m.hand[0][25] = 2;
        m.discard_count[0] = 1; m.discards[0][0].tile = 19;
        m.discarded_mask[0] = 1ULL << 19;
        m.riichi[0] = 1; m.open_riichi[0] = 1; m.riichi[1] = 0;
        m.hand[1][1] = 2; m.hand[1][2] = 3; m.hand[1][3] = 3;
        m.hand[1][4] = 1; m.hand[1][5] = 1; m.hand[1][6] = 1;
        m.hand[1][7] = 2; m.hand[1][22] = 1;
        m.turn = 1; m.phase = MJM_PHASE_DISCARD;
        m.drawn_tile = 22; m.forbidden_mask = 0;
        tile = mjm_cpu_discard_choice(&m, 1);
        if (level == 1)
            CHECK(tile >= 0);  /* 入門は降りないので振ってよい */
        else
            CHECK(tile != 22 && tile != 24 && tile != 25);  /* 待ち5・7・8索を切らない */
    }
}
int main(void)
{
    test_open_riichi_defense();
    /* 和了禁CPU (level 4): ツモ和了できる手でも絶対にツモらない。
       普通 (level 0) は同じ手でツモる。 */
    {
        int level;
        for (level = 0; level <= 4; level += 4) {
            MjmRules rules; MjmGame m; int i, act;
            memset(&rules, 0, sizeof(rules));
            rules.players = 4; rules.dora_display = 1;
            rules.aka_per_suit = 1; rules.shibari = 1;
            rules.match_length = 1; rules.local_yaku_mask = MJ_LOCAL_ALL;
            rules.cpu_level = level;
            mjm_setup(&m, &rules, 4242u);
            memset(m.hand, 0, sizeof(m.hand));
            memset(m.melds, 0, sizeof(m.melds));
            memset(m.meld_count, 0, sizeof(m.meld_count));
            memset(m.riichi, 0, sizeof(m.riichi));
            for (i = 0; i < 9; i++) m.hand[1][i] = 1;   /* 123456789m */
            m.hand[1][9] = m.hand[1][10] = m.hand[1][11] = 1; /* 123p */
            m.hand[1][13] = 2;                          /* 55p */
            m.turn = 1; m.phase = MJM_PHASE_DISCARD;
            m.drawn_tile = 13; m.drawn_red = 0; m.forbidden_mask = 0;
            CHECK(mjm_can_tsumo(&m, NULL));
            act = mjm_cpu_step(&m);
            if (level == 4) CHECK(act != MJM_ACT_TSUMO);
            else CHECK(act == MJM_ACT_TSUMO);
        }
        /* ロンもしない: p1 が5筒単騎テンパイ、p0 が5筒を切る */
        for (level = 0; level <= 4; level += 4) {
            MjmRules rules; MjmGame m; int i;
            memset(&rules, 0, sizeof(rules));
            rules.players = 4; rules.dora_display = 1;
            rules.aka_per_suit = 1; rules.shibari = 1;
            rules.match_length = 1; rules.local_yaku_mask = MJ_LOCAL_ALL;
            rules.cpu_level = level;
            mjm_setup(&m, &rules, 777u);
            memset(m.hand, 0, sizeof(m.hand));
            memset(m.melds, 0, sizeof(m.melds));
            memset(m.meld_count, 0, sizeof(m.meld_count));
            memset(m.riichi, 0, sizeof(m.riichi));
            memset(m.discard_count, 0, sizeof(m.discard_count));
            for (i = 0; i < 9; i++) m.hand[1][i] = 1;
            m.hand[1][9] = m.hand[1][10] = m.hand[1][11] = 1;
            m.hand[1][13] = 1;              /* 5筒単騎 (13枚) */
            for (i = 0; i < 13; i++) m.hand[0][18 + (i % 9)]++;
            m.hand[0][13] = 1;              /* 切る5筒 (14枚) */
            m.turn = 0; m.phase = MJM_PHASE_DISCARD;
            m.drawn_tile = 13; m.drawn_red = 0; m.forbidden_mask = 0;
            CHECK(mjm_discard(&m, 13));
            if (level == 4) {
                CHECK(m.phase != MJM_PHASE_OVER);
                CHECK(!(m.winner_mask & (1 << 1)));
            } else {
                CHECK(m.phase == MJM_PHASE_OVER);
                CHECK(m.winner_mask & (1 << 1));
            }
        }
    }
    /* 捨て牌直後の次家ツモで last_action が消えない
     * (UI の効果音・直近マーカー用。2026-12-27 本人報告) */
    {
        MjmRules rules; MjmGame m;
        memset(&rules, 0, sizeof(rules));
        rules.players = 4; rules.dora_display = 1; rules.shibari = 1;
        mjm_setup(&m, &rules, 4242u);
        memset(m.hand, 0, sizeof(m.hand));
        m.hand[0][0] = 14;
        m.turn = 0; m.phase = MJM_PHASE_DISCARD;
        m.drawn_tile = 0; m.drawn_red = 0; m.forbidden_mask = 0;
        CHECK(mjm_discard(&m, 0));
        CHECK(m.last_action == MJM_ACT_DISCARD);
        CHECK(m.last_actor == 0);
    }
    /* 役満チャンス/確定判定 */
    {
        MjmRules rules; MjmGame m; int i;
        static const int kokushi[13] =
            { 0, 8, 9, 17, 18, 26, 27, 28, 29, 30, 31, 32, 33 };
        memset(&rules, 0, sizeof(rules));
        rules.players = 4; rules.dora_display = 0; rules.shibari = 1;
        rules.local_yaku_mask = MJ_LOCAL_ALL;
        mjm_setup(&m, &rules, 777u);
        m.dora_count = 0;
        memset(m.hand, 0, sizeof(m.hand));
        memset(m.meld_count, 0, sizeof(m.meld_count));
        memset(m.riichi, 0, sizeof(m.riichi));
        memset(m.discard_count, 0, sizeof(m.discard_count));
        memset(m.discarded_mask, 0, sizeof(m.discarded_mask));
        /* 国士無双13面待ち = どう上がっても役満 */
        for (i = 0; i < 13; i++) m.hand[0][kokushi[i]] = 1;
        CHECK(mjm_yakuman_state(&m, 0) == 2);
        /* ツモり四暗刻 (シャンポン): ロンは対々和止まり = チャンス */
        memset(m.hand[0], 0, sizeof(m.hand[0]));
        m.hand[0][0] = 3; m.hand[0][9] = 3; m.hand[0][18] = 3;
        m.hand[0][27] = 2; m.hand[0][31] = 2;
        CHECK(mjm_yakuman_state(&m, 0) == 1);
        /* 通常の聴牌 = なし */
        memset(m.hand[0], 0, sizeof(m.hand[0]));
        m.hand[0][0] = m.hand[0][1] = m.hand[0][2] = 1;
        m.hand[0][3] = m.hand[0][4] = m.hand[0][5] = 1;
        m.hand[0][6] = m.hand[0][7] = m.hand[0][8] = 1;
        m.hand[0][9] = m.hand[0][10] = m.hand[0][11] = 1;
        m.hand[0][27] = 1;
        CHECK(mjm_yakuman_state(&m, 0) == 0);
    }
    /* 北抜きドラが翻数に加算されること (2026-12-28 本人報告)。
       結果行の表示側で北抜きを二重に数えていたため、行の翻数と
       合計が合わなかった。評価側は北抜き1枚=1翻で加算される。 */
    {
        MjmRules rules; MjmGame m; SimResult r0, r2; int c0, c2;
        memset(&rules, 0, sizeof(rules));
        rules.players = 3; rules.dora_display = 1; rules.shibari = 1;
        rules.kita = 1;
        mjm_setup(&m, &rules, 777u);
        memset(m.hand, 0, sizeof(m.hand));
        memset(m.meld_count, 0, sizeof(m.meld_count));
        memset(m.riichi, 0, sizeof(m.riichi));
        memset(m.discard_count, 0, sizeof(m.discard_count));
        /* 234萬 234筒 234索 567筒 55索 (断ヤオ・三色・ツモ) */
        m.hand[0][1] = m.hand[0][2] = m.hand[0][3] = 1;
        m.hand[0][10] = m.hand[0][11] = m.hand[0][12] = 1;
        m.hand[0][19] = m.hand[0][20] = m.hand[0][21] = 1;
        m.hand[0][13] = m.hand[0][14] = m.hand[0][15] = 1;
        m.hand[0][22] = 2;
        m.discard_count[0] = 1;  /* 天和回避 */
        m.turn = 0; m.phase = MJM_PHASE_DISCARD;
        m.drawn_tile = 22; m.drawn_red = 0;
        m.dora_count = 0;
        m.kita_count[0] = 0;
        c0 = mjm_can_tsumo(&m, &r0);
        m.kita_count[0] = 2;
        c2 = mjm_can_tsumo(&m, &r2);
        CHECK(c0 && c2);
        CHECK(r2.dora_count == r0.dora_count + 2);
        CHECK(r2.han == r0.han + 2);
        CHECK(mjm_dora_count(&m, 0) == 2);
    }
    /* 役満チャンス判定で裏ドラを見ないこと (2026-12-28 本人指示)。
       リーチ・清一色等の高打点聴牌でも、裏ドラが乗れば数え役満に
       届くというだけではチャンスにしない。 */
    {
        MjmRules rules; MjmGame m;
        memset(&rules, 0, sizeof(rules));
        rules.players = 4; rules.dora_display = 1; rules.shibari = 1;
        mjm_setup(&m, &rules, 778u);
        memset(m.hand, 0, sizeof(m.hand));
        memset(m.meld_count, 0, sizeof(m.meld_count));
        memset(m.riichi, 0, sizeof(m.riichi));
        memset(m.discard_count, 0, sizeof(m.discard_count));
        memset(m.discarded_mask, 0, sizeof(m.discarded_mask));
        memset(m.hand_red, 0, sizeof(m.hand_red));
        /* 23423467888855筒 (待ち5・8筒): リーチ清一色断ヤオ一盃口
           (ツモでも10翻)。ドラ表示2枚ぶんの裏ドラ上限推定だと
           旧仕様ではチャンス判定になっていた。 */
        m.hand[0][10] = m.hand[0][11] = m.hand[0][12] = 2;
        m.hand[0][13] = 2;
        m.hand[0][14] = m.hand[0][15] = 1;
        m.hand[0][16] = 3;
        m.riichi[0] = 1;
        m.discard_count[0] = 1;
        m.dora_count = 2;
        m.dora_ind[0] = 26;  /* ドラ1索 (手に無い) */
        m.dora_ind[1] = 17;  /* ドラ1筒 (手に無い) */
        CHECK(mjm_hand_total(&m, 0) == 13);
        CHECK(mjm_yakuman_state(&m, 0) == 0);
    }
    test_kita();
    test_deal_bias();
    test_players(4, 1000u);
    test_players(3, 500000u);
    test_match_flow();
    printf("test_multi: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
