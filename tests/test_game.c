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
    /* 生牌 + 王牌4枚 + 手牌 + 副露 + 河 = 36 (嶺上は生牌末尾から取る) */
    int total = mjg_wall_remaining(g) + MJG_DEAD_WALL;
    int p, r, m;
    for (p = 0; p < MJG_PLAYERS; p++) {
        for (r = 0; r < MJ_RANKS; r++) total += g->hands[p][r];
        total += g->discard_count[p];
        for (m = 0; m < g->meld_count[p]; m++)
            total += (g->melds[p][m].kind == MJ_MELD_CHI ||
                      g->melds[p][m].kind == MJ_MELD_PON) ? 3 : 4;
    }
    return total == MJ_WALL_TILES;
}

static int calls_seen = 0;
static int kan_seen = 0;

static int score_conservation(const MjGame *g)
{
    return g->scores[0] + g->scores[1] + g->kyoutaku * 1000
           == MJG_START_SCORE * 2;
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
                    if (g->hands[me][kan_rank] == 4) {
                        if (!mjg_do_kan_closed(g, kan_rank)) return 0;
                    } else {
                        if (!mjg_do_kan_added(g, kan_rank)) return 0;
                    }
                    continue;
                }
                if (!mj_best_discard(g->hands[me], g->meld_count[me],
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
    g->red_meld_index[0] = g->red_meld_index[1] = -1;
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
            mjg_setup(&g, (MjSuit)suit_i, (int)(seed % 2), seed * 7919u + (unsigned)suit_i);
            CHECK(g.phase == MJG_PHASE_DISCARD);
            CHECK(mjg_wall_remaining(&g) == MJ_WALL_TILES - 26 - MJG_DEAD_WALL - 1);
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
                CHECK(g.win_points > 0);
                CHECK(g.win_result.yaku_mask != 0);
            }
        }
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
        int s0, s1;
        mjg_setup(&g, MJ_SUIT_SOU, 0, 424242u);
        CHECK(autoplay(&g, &riichi_seen));
        s0 = g.scores[0];
        s1 = g.scores[1];
        mjg_next_round(&g, 1, 999u);
        CHECK(g.scores[0] == s0 && g.scores[1] == s1);
        CHECK(g.phase == MJG_PHASE_DISCARD);
        riichi_seen = 0;
        CHECK(autoplay(&g, &riichi_seen));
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
        CHECK(g.red_discard_index[0] == 0);
        CHECK(mjg_can_ron(&g, &r));
        CHECK(r.aka_count == 1);
    }
    {
        MjGame g;
        int s0, s1;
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
        CHECK(g.scores[0] == s0 + 12000 && g.scores[1] == s1 - 12000);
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
                    CHECK(g.win_points == pay);
                    CHECK(g.win_result.total_points == pay);
                    CHECK(g.scores[0] == MJG_START_SCORE + pay);
                    CHECK(g.scores[1] == MJG_START_SCORE - pay);
                }
            }
        }
    }

    printf("test_game: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
