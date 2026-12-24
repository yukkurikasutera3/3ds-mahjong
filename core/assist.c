/*
 * assist.c - アシスト評価の実装 (assist.h 参照)
 *
 * 役の可能性は「その役の形にどれだけ寄っているか」の目安。
 * 厳密な和了確率ではなく、おすすめ切りの順位付けと
 * 「狙いやすい役」表示の並びに使う。
 */
#include <string.h>
#include "assist.h"

static int clamp100(int v)
{
    if (v < 0) return 0;
    if (v > 100) return 100;
    return v;
}

/* 翻数 -> 高打点評価の重み (点数の伸びに寄せた非線形) */
static int han_weight(int han)
{
    switch (han) {
    case 1:  return 10;
    case 2:  return 26;
    case 3:  return 48;
    case 4:  return 70;
    case 5:  return 95;
    case 6:  return 120;
    case 13: return 300;  /* 役満 */
    case 26: return 600;  /* ダブル役満 */
    default: return han * 16;
    }
}

static void add_yaku(MjAssistEval *out, unsigned bit, int han,
                     int possibility, int confirmed)
{
    MjAssistYaku *y;
    if (possibility <= 0 || out->yaku_count >= MJ_ASSIST_MAX_YAKU) return;
    y = &out->yaku[out->yaku_count++];
    y->yaku_bit = bit;
    y->han = han;
    y->possibility = clamp100(possibility);
    if (!confirmed && y->possibility > 95) y->possibility = 95;
    y->confirmed = confirmed;
}

/* 副露面子の牌を all[] に加える。戻り値は暗槓の数 */
static int add_meld_tiles(const MjMeld melds[4], int meld_count,
                          int all[MJ_RANKS], int *open_out, int *kan_out)
{
    int i, closed_kan = 0;
    if (!open_out || !kan_out || !all) return 0;
    *open_out = 0;
    *kan_out = 0;
    if (!melds) return 0;
    if (meld_count < 0) meld_count = 0;
    if (meld_count > 4) meld_count = 4;
    for (i = 0; i < meld_count; i++) {
        const MjMeld *m = &melds[i];
        /* kind/rank 検証: 範囲外は all[] の添字になるため読み飛ばす */
        if (m->kind == MJ_MELD_CHI) {
            if (m->rank < 0 || m->rank > 6) continue;
            all[m->rank]++; all[m->rank + 1]++; all[m->rank + 2]++;
            *open_out = 1;
        } else if (m->kind == MJ_MELD_PON) {
            if (m->rank < 0 || m->rank >= MJ_RANKS) continue;
            all[m->rank] += 3;
            *open_out = 1;
        } else if (m->kind == MJ_MELD_KAN_OPEN ||
                   m->kind == MJ_MELD_KAN_CLOSED) {
            if (m->rank < 0 || m->rank >= MJ_RANKS) continue;
            all[m->rank] += 4;
            (*kan_out)++;
            if (m->kind == MJ_MELD_KAN_CLOSED) closed_kan++;
            else *open_out = 1;
        }
        /* 不正な kind は無視する */
    }
    return closed_kan;
}

/* meld_count を容量内へ丸める (melds が NULL なら0) */
static int clamp_meld_count(const MjMeld melds[4], int meld_count)
{
    if (!melds || meld_count < 0) return 0;
    return meld_count > 4 ? 4 : meld_count;
}

void mj_assist_evaluate_ex(const int counts13[MJ_RANKS],
                           const MjMeld melds[4], int meld_count,
                           MjSuit suit,
                           const int *dora_ranks, int dora_rank_count,
                           int aka_held,
                           const int visible[MJ_RANKS],
                           int max_copies,
                           MjAssistEval *out)
{
    int all[MJ_RANKS];
    int counts[MJ_RANKS];
    int open, kans, closed_kan, menzen;
    int r, i, pairs = 0, triplets = 0, quads = 0;
    int terminals, seq_dup = 0, seq_starts = 0;
    int honors = 0, honor_pairs = 0, honor_triplets = 0;
    int suited = 0;
    int score = 0;

    if (!out) return;
    memset(out, 0, sizeof(*out));
    if (!counts13) { out->shanten = 8; return; }
    if (max_copies <= 0) max_copies = MJ_MAX_COPIES;
    if (max_copies > MJ_COPIES_MAX) max_copies = MJ_COPIES_MAX;
    /* 枚数は0..max_copiesへ丸めてから使う (巨大値の演算増幅防止) */
    for (r = 0; r < MJ_RANKS; r++) {
        int v = counts13[r];
        counts[r] = v < 0 ? 0 : (v > max_copies ? max_copies : v);
    }
    counts13 = counts;
    meld_count = clamp_meld_count(melds, meld_count);
    if (!dora_ranks || dora_rank_count < 0) dora_rank_count = 0;
    if (dora_rank_count > 5) dora_rank_count = 5;
    memcpy(all, counts13, sizeof(all));
    closed_kan = add_meld_tiles(melds, meld_count, all, &open, &kans);
    menzen = !open;

    out->shanten = mj_shanten(counts13, meld_count);
    out->aka_held = aka_held < 0 ? 0 : (aka_held > 4 ? 4 : aka_held);

    /* ドラ保持 (手牌+副露) */
    out->dora_held = 0;
    for (i = 0; i < dora_rank_count; i++)
        if (dora_ranks[i] >= 0 && dora_ranks[i] < MJ_RANKS)
            out->dora_held += all[dora_ranks[i]];

    /* 受け入れ (シャンテンが下がる牌) */
    {
        int c[MJ_RANKS];
        memcpy(c, counts13, sizeof(c));
        for (r = 0; r < MJ_RANKS; r++) {
            if (c[r] >= max_copies) continue;
            c[r]++;
            if (mj_shanten(c, meld_count) < out->shanten) {
                out->ukeire_kinds++;
                out->ukeire_tiles += visible
                    ? mj_remaining_count_ex(visible, r, max_copies)
                    : max_copies - counts13[r];
            }
            c[r]--;
        }
    }

    for (r = 0; r < MJ_RANKS; r++) {
        if (all[r] >= 2) pairs++;
        if (all[r] >= 3) triplets++;
        if (all[r] >= 4) quads++;
    }
    for (r = 0; r < MJ_SUIT_RANKS; r++) suited += all[r];
    terminals = all[0] + all[8];
    for (r = MJ_SUIT_RANKS; r < MJ_RANKS; r++) {
        honors += all[r];
        if (all[r] >= 2) honor_pairs++;
        if (all[r] >= 3) honor_triplets++;
    }
    terminals += honors;   /* 断ヤオ判定では字牌もヤオ九 */
    for (r = 0; r + 2 < MJ_SUIT_RANKS; r++) {
        int m = counts13[r];
        if (counts13[r + 1] < m) m = counts13[r + 1];
        if (counts13[r + 2] < m) m = counts13[r + 2];
        if (m >= 1) seq_starts++;
        if (m >= 2) seq_dup++;
    }

    /* --- 役の可能性 --- */
    /* 清一色: 字牌が無ければ和了すれば必ず付く。
       数牌が無ければ字牌だけなので字一色 (役満) が確定。
       混ざっている時だけ混一色の可能性として出す */
    if (honors == 0)
        add_yaku(out, MJ_YAKU_CHINITSU, menzen ? 6 : 5, 100, 1);
    else if (suited == 0)
        add_yaku(out, MJ_YAKU_HONITSU, 13, 100, 1);
    else
        add_yaku(out, MJ_YAKU_HONITSU, menzen ? 3 : 2,
                 honors >= 6 ? 90 : 55 + honors * 6, 0);
    /* 役牌: 字牌の対子・刻子がある時 (場風/自風/三元は近似) */
    if (honor_triplets > 0)
        add_yaku(out, MJ_YAKU_YAKUHAI, 1, 85, 0);
    else if (honor_pairs > 0)
        add_yaku(out, MJ_YAKU_YAKUHAI, 1, 45, 0);

    /* 断ヤオ */
    if (terminals == 0)
        add_yaku(out, MJ_YAKU_TANYAO, 1, 100, 1);
    else if (terminals <= 3)
        add_yaku(out, MJ_YAKU_TANYAO, 1, 78 - terminals * 18, 0);

    /* リーチ／ダブルリーチは出さない (2026-12-23 本人指示:
     * 「リーチは出さんでもいい、だって本人が決めるもん」) */

    /* 平和 (門前・順子寄り・刻子が少ない。字牌だけでは付かない) */
    if (menzen && meld_count == 0 && suited > 0) {
        int poss = 16 + seq_starts * 7 - triplets * 14 - quads * 10;
        if (poss > 85) poss = 85;
        if (all[0] >= 2 || all[8] >= 2) poss -= 6; /* 雀頭が端だと不利 */
        add_yaku(out, MJ_YAKU_PINFU, 1, poss, 0);
    }

    /* 一盃口 / 二盃口 (門前のみ) */
    if (menzen && meld_count == 0) {
        if (suited > 0 && seq_dup >= 1)
            add_yaku(out, MJ_YAKU_IIPEIKOU, 1, 38 + seq_dup * 16, 0);
        if (suited > 0 && (seq_dup >= 2 || (seq_dup >= 1 && pairs >= 5)))
            add_yaku(out, MJ_YAKU_RYANPEIKOU, 3, 30 + seq_dup * 16, 0);
        /* 七対子 */
        if (pairs >= 4)
            add_yaku(out, MJ_YAKU_CHIITOI, 2, 10 + pairs * 9, 0);
    }

    /* 対々和 / 三暗刻 / 四暗刻 */
    {
        int pon_melds = 0;
        for (i = 0; i < meld_count; i++)
            if (melds[i].kind != MJ_MELD_CHI) pon_melds++;
        if (triplets + pon_melds >= 2 && pairs >= 3)
            add_yaku(out, MJ_YAKU_TOITOI, 2,
                     10 + (triplets + pon_melds) * 13 + pairs * 4, 0);
    }
    {
        int closed_triplets = 0;
        for (r = 0; r < MJ_RANKS; r++)
            if (counts13[r] >= 3) closed_triplets++;
        closed_triplets += closed_kan;
        if (closed_triplets >= 2)
            add_yaku(out, MJ_YAKU_SANANKOU, 2, 22 + closed_triplets * 20, 0);
        if (closed_triplets >= 3 && pairs >= 4)
            add_yaku(out, MJ_YAKU_SUUANKOU, 13, 14 + closed_triplets * 12, 0);
    }

    /* 純チャン (全ての面子・雀頭に1/9が絡む形) */
    {
        int bad = 0; /* 1/9に絡めない中張牌の枚数 */
        int meld_bad = 0;
        for (r = 2; r <= 6; r++) bad += counts13[r];
        /* 2,3 は123に、7,8 は789に絡めるので半分だけ不利 */
        bad += (counts13[1] + counts13[7]) / 2;
        for (i = 0; i < meld_count; i++)
            if (melds[i].kind == MJ_MELD_CHI &&
                melds[i].rank != 0 && melds[i].rank != 6)
                meld_bad = 1;
        if (suited > 0 && !meld_bad && terminals >= 4) {
            if (honors > 0)
                add_yaku(out, MJ_YAKU_HONCHAN, menzen ? 2 : 1,
                         58 - bad * 7 + terminals * 2, 0);
            else
                add_yaku(out, MJ_YAKU_JUNCHAN, menzen ? 3 : 2,
                         58 - bad * 7 + terminals * 2, 0);
        }
    }

    /* 一気通貫 (123・456・789 の揃い具合) */
    {
        int seg = 0, s;
        for (s = 0; s < 3; s++) {
            int base = s * 3, have = 0;
            for (r = base; r < base + 3; r++)
                if (all[r] > 0) have++;
            if (have == 3) seg++;
            else if (have == 2) seg += 0; /* 部分点は下で */
        }
        if (seg >= 2)
            add_yaku(out, MJ_YAKU_IKKI, menzen ? 2 : 1, 14 + seg * 18, 0);
    }

    /* 九蓮宝燈 (門前・1112345678999 への近さ) */
    if (menzen && meld_count == 0 && honors == 0) {
        static const int chuuren[MJ_SUIT_RANKS] = {3,1,1,1,1,1,1,1,3};
        int match = 0, lack = 0;
        for (r = 0; r < MJ_SUIT_RANKS; r++) {
            int m = counts13[r] < chuuren[r] ? counts13[r] : chuuren[r];
            match += m;
            if (counts13[r] < chuuren[r]) lack += chuuren[r] - counts13[r];
        }
        if (match >= 11)
            add_yaku(out, MJ_YAKU_CHUUREN, 13, 10 + (match - 10) * 20 - lack * 6, 0);
    }

    /* 緑一色 (索子のみ。字牌だけでは付かない) */
    if (suit == MJ_SUIT_SOU && suited > 0) {
        int non_green = all[0] + all[4] + all[6] + all[8]
                      + honors - all[14];   /* 發は緑牌 */
        if (non_green <= 3)
            add_yaku(out, MJ_YAKU_RYUU, 13, 64 - non_green * 16, 0);
    }

    /* 三槓子 / 四槓子 */
    if (kans >= 2)
        add_yaku(out, MJ_YAKU_SANKANTSU, 2, 30 + kans * 18, 0);
    if (kans >= 3)
        add_yaku(out, MJ_YAKU_SUUKANTSU, 13, 36 + kans * 14, 0);

    /* 並び替え: 確定が先 (翻の高い順)、次に可能性の高い順 */
    for (i = 0; i < out->yaku_count; i++) {
        int j;
        for (j = i + 1; j < out->yaku_count; j++) {
            MjAssistYaku *a = &out->yaku[i], *b = &out->yaku[j];
            int swap = 0;
            if (a->confirmed != b->confirmed) swap = b->confirmed;
            else if (a->confirmed) swap = b->han > a->han;
            else if (a->possibility != b->possibility)
                swap = b->possibility > a->possibility;
            else swap = b->han > a->han;
            if (swap) {
                MjAssistYaku tmp = *a;
                *a = *b;
                *b = tmp;
            }
        }
    }

    /* 高打点評価値: 役の可能性 x 翻の重み + ドラ/赤保持。
     * 受け入れ枚数は入れない (本人指示「枚数は関係なしに」)。 */
    for (i = 0; i < out->yaku_count; i++)
        score += out->yaku[i].possibility * han_weight(out->yaku[i].han) / 100;
    score += out->dora_held * 20;
    score += out->aka_held * 20;
    out->score = score;
}

void mj_assist_evaluate(const int counts13[MJ_RANKS],
                        const MjMeld melds[4], int meld_count,
                        MjSuit suit,
                        const int *dora_ranks, int dora_rank_count,
                        int aka_held,
                        const int visible[MJ_RANKS],
                        MjAssistEval *out)
{
    mj_assist_evaluate_ex(counts13, melds, meld_count, suit,
                          dora_ranks, dora_rank_count, aka_held,
                          visible, MJ_MAX_COPIES, out);
}

int mj_assist_best_discard_ex(const int counts14[MJ_RANKS],
                              const MjMeld melds[4], int meld_count,
                              MjSuit suit,
                              const int *dora_ranks, int dora_rank_count,
                              int aka_in_hand, int aka_in_meld,
                              int forbidden_rank,
                              const int riichi_ok[MJ_RANKS],
                              MjAssistMode mode,
                              const int visible[MJ_RANKS],
                              int max_copies,
                              int *out_rank, MjAssistEval *out_eval)
{
    int r, best_rank = -1, best_sh = 99;
    MjAssistEval evals[MJ_RANKS];
    int valid[MJ_RANKS];

    if (!counts14) return 0;
    if (max_copies <= 0) max_copies = MJ_MAX_COPIES;
    if (max_copies > MJ_COPIES_MAX) max_copies = MJ_COPIES_MAX;
    for (r = 0; r < MJ_RANKS; r++)
        if (counts14[r] < 0 || counts14[r] > max_copies) return 0;
    meld_count = clamp_meld_count(melds, meld_count);
    if (!dora_ranks || dora_rank_count < 0) dora_rank_count = 0;
    if (dora_rank_count > 5) dora_rank_count = 5;
    if (aka_in_hand < 0) aka_in_hand = 0;
    if (aka_in_hand > 4) aka_in_hand = 4;
    if (aka_in_meld < 0) aka_in_meld = 0;
    if (aka_in_meld > 4) aka_in_meld = 4;
    if (forbidden_rank < -1 || forbidden_rank >= MJ_RANKS)
        forbidden_rank = -1;
    memset(valid, 0, sizeof(valid));
    for (r = 0; r < MJ_RANKS; r++) {
        int c[MJ_RANKS];
        int aka;
        if (counts14[r] == 0) continue;
        if (r == forbidden_rank) continue;
        if (riichi_ok && !riichi_ok[r]) continue;
        memcpy(c, counts14, sizeof(c));
        c[r]--;
        /* 赤5は5を切ると先に切れる扱い (既存仕様)。複数枚でも1枚だけ失う */
        aka = aka_in_meld + aka_in_hand;
        if (r == 4 && aka_in_hand > 0) aka--;
        mj_assist_evaluate_ex(c, melds, meld_count, suit,
                              dora_ranks, dora_rank_count, aka,
                              visible, max_copies, &evals[r]);
        valid[r] = 1;
        if (evals[r].shanten < best_sh) best_sh = evals[r].shanten;
    }
    if (best_sh == 99) return 0;

    if (mode == MJ_ASSIST_HIGH) {
        int best_adj = -1000000, best_uke = -1;
        for (r = 0; r < MJ_RANKS; r++) {
            int adj;
            if (!valid[r]) continue;
            /* シャンテンが2以上悪化する切りは候補外 */
            if (evals[r].shanten > best_sh + 1) continue;
            adj = evals[r].score - (evals[r].shanten - best_sh) * 20;
            if (adj > best_adj ||
                (adj == best_adj && evals[r].ukeire_tiles > best_uke)) {
                best_adj = adj;
                best_uke = evals[r].ukeire_tiles;
                best_rank = r;
            }
        }
    } else {
        int best_uke = -1, best_support = 99;
        for (r = 0; r < MJ_RANKS; r++) {
            int support = 0, t;
            if (!valid[r]) continue;
            if (evals[r].shanten != best_sh) continue;
            if (r < MJ_SUIT_RANKS)
                for (t = r - 2; t <= r + 2; t++)
                    if (t >= 0 && t < MJ_SUIT_RANKS && t != r)
                        support += counts14[t];
            if (evals[r].ukeire_tiles > best_uke ||
                (evals[r].ukeire_tiles == best_uke &&
                 support < best_support)) {
                best_uke = evals[r].ukeire_tiles;
                best_support = support;
                best_rank = r;
            }
        }
    }
    if (best_rank < 0) return 0;
    if (out_rank) *out_rank = best_rank;
    if (out_eval) *out_eval = evals[best_rank];
    return 1;
}

int mj_assist_best_discard(const int counts14[MJ_RANKS],
                           const MjMeld melds[4], int meld_count,
                           MjSuit suit,
                           const int *dora_ranks, int dora_rank_count,
                           int aka_in_hand, int aka_in_meld,
                           int forbidden_rank,
                           const int riichi_ok[MJ_RANKS],
                           MjAssistMode mode,
                           const int visible[MJ_RANKS],
                           int *out_rank, MjAssistEval *out_eval)
{
    return mj_assist_best_discard_ex(counts14, melds, meld_count, suit,
                                     dora_ranks, dora_rank_count,
                                     aka_in_hand, aka_in_meld,
                                     forbidden_rank, riichi_ok, mode,
                                     visible, MJ_MAX_COPIES,
                                     out_rank, out_eval);
}
