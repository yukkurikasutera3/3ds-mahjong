/*
 * simscore.c - 点数シミュレーション専用モジュール
 * 全34種 (萬筒索+字牌) の役・翻・符・点数。通常/青天井の両方を返す。
 * 既存 core (1色36枚) には手を入れず、MjPoints と表示整形だけ借りる。
 *
 * 役の範囲: 一般役一式 + 役牌 + 三色同順/同刻 + 混一色/混全帯ヤオ +
 * 国士無双・小三元/大三元・字一色・大四喜/小四喜・緑一色・清老頭・
 * 九蓮宝燈・四暗刻・四槓子・天和/地和・大車輪系 (大車輪/大数隣/大竹林)。
 * ローカル役は雀魂14種 + LOCAL-YAKU-CANDIDATES.md 追加分 (真似満除く)
 * 全56種を local_yaku_mask で切り替えて判定する。
 * 自作減点役8種は 2026-12-23 本人指示で削除済み。
 * 流し満貫は対象外。
 * 青天井では役満 (13翻x倍数) に一般役・状況役・ドラを全部複合加算する
 * (既存対局の青天井と同じ方針)。符は通常計算のまま使う
 * (七対子25符、国士無双は分解がないため40符とする)。
 */
#include <string.h>
#include "simscore.h"

/* ---------- 牌の性質 ---------- */
static int tile_suit(int t) { return t / 9; }        /* 0萬 1筒 2索 3字 */
static int tile_rank(int t) { return t % 9; }        /* 0..8 (字牌は0..6) */
static int is_honor(int t) { return t >= 27; }
static int is_terminal(int t)
{
    return t < 27 && (tile_rank(t) == 0 || tile_rank(t) == 8);
}
static int is_yaochu(int t) { return is_honor(t) || is_terminal(t); }
static int is_simple(int t) { return !is_yaochu(t); }
static int is_dragon(int t) { return t >= 31; }
static int is_wind(int t) { return t >= 27 && t <= 30; }

int sim_dora_from_indicator(int ind)
{
    if (ind < 0 || ind >= SIM_TILE_TYPES) return -1;
    if (ind < 27) {
        int s = tile_suit(ind), r = tile_rank(ind);
        return s * 9 + (r + 1) % 9;
    }
    if (is_wind(ind)) return 27 + (ind - 27 + 1) % 4;
    return 31 + (ind - 31 + 1) % 3;
}

int sim_can_add_to_hand(int hand_n, int meld_n, int has_win)
{
    if (hand_n < 0 || meld_n < 0 || meld_n > SIM_MAX_MELDS) return 0;
    if (hand_n >= 13 - 3 * meld_n) return 0;
    return hand_n + 3 * meld_n + (has_win ? 1 : 0) < 14;
}

int sim_fourteenth_is_win(int hand_n, int meld_n, int has_win)
{
    if (has_win) return 0;
    if (hand_n < 0 || meld_n < 0 || meld_n > SIM_MAX_MELDS) return 0;
    return hand_n >= 13 - 3 * meld_n;
}

int sim_can_add_meld(int hand_n, int meld_n)
{
    if (hand_n < 0 || hand_n > 13) return 0;
    if (meld_n < 0 || meld_n >= SIM_MAX_MELDS) return 0;
    /* 追加後の手牌上限 13-3*(meld_n+1) を守る (和了牌の分を残す) */
    return hand_n + 3 * (meld_n + 1) <= 13;
}

void sim_sort_tiles(SimTile *tiles, int n)
{
    int i, j;
    if (!tiles || n <= 0) return;
    if (n > 13) n = 13;
    for (i = 0; i < n; i++)
        for (j = i + 1; j < n; j++)
            if (tiles[j].tile < tiles[i].tile ||
                (tiles[j].tile == tiles[i].tile &&
                 tiles[j].red > tiles[i].red)) {
                SimTile tmp = tiles[i];
                tiles[i] = tiles[j];
                tiles[j] = tmp;
            }
}

int sim_palette_tile(int row, int col, int *tile, int *red)
{
    if (!tile || !red) return 0;
    if (row < 0 || row > 3 || col < 0 || col > 9) return 0;
    *red = 0;
    if (row < 3) {
        if (col < 5) *tile = row * 9 + col;
        else if (col == 5) { *tile = row * 9 + 4; *red = 1; }
        else *tile = row * 9 + col - 1;
    } else {
        if (col >= 7) return 0;
        *tile = 27 + col;
    }
    return 1;
}

int sim_tile_sprite_index(int tile, int red, int face_up)
{
    /* 範囲外は裏面 (30) へ丸める。シート外添字を描画へ渡さない */
    if (!face_up) return 30;
    if (tile < 0 || tile >= SIM_TILE_TYPES) return 30;
    if (tile >= 27) return 31 + (tile - 27);
    if (red && tile % 9 == 4) return (tile / 9) * 10;
    return (tile / 9) * 10 + (tile % 9) + 1;
}

const char *sim_tile_name(int tile)
{
    static const char *names[SIM_TILE_TYPES] = {
        "1萬","2萬","3萬","4萬","5萬","6萬","7萬","8萬","9萬",
        "1筒","2筒","3筒","4筒","5筒","6筒","7筒","8筒","9筒",
        "1索","2索","3索","4索","5索","6索","7索","8索","9索",
        "東","南","西","北","白","發","中"
    };
    if (tile < 0 || tile >= SIM_TILE_TYPES) return "?";
    return names[tile];
}

/* ---------- 点数 (MjPoints の小さい演算) ---------- */
static MjPoints points_mul_small(MjPoints a, int m)
{
    MjPoints r = mj_points_from_ll(0);
    int i;
    for (i = 0; i < m; i++) r = mj_points_add(r, a);
    return r;
}

static unsigned int points_mod_small(MjPoints a, unsigned int d)
{
    uint64_t limbs[4];
    uint64_t cur = 0;
    int i;
    limbs[3] = (uint64_t)a.hi >> 32;
    limbs[2] = (uint64_t)a.hi & 0xffffffffULL;
    limbs[1] = a.lo >> 32;
    limbs[0] = a.lo & 0xffffffffULL;
    for (i = 3; i >= 0; i--) {
        cur = (cur << 32) | limbs[i];
        cur %= d;
    }
    return (unsigned int)cur;
}

static MjPoints ceil100(MjPoints v)
{
    unsigned int rem = points_mod_small(v, 100);
    if (rem) v = mj_points_add_ll(v, 100 - (long long)rem);
    return v;
}

static MjPoints clamp_cap(MjPoints v)
{
    return mj_points_cmp(v, MJ_AOTENJOU_CAP) > 0 ? MJ_AOTENJOU_CAP : v;
}

/* 翻・符・役満倍数から支払い内訳を作る。本場・供託込み。 */
static void compute_points(int han, int fu, int yakuman_count,
                           const SimInput *in, int aotenjou,
                           SimPoints *out)
{
    MjPoints base, zero = mj_points_from_ll(0);
    if (han < 0) han = 0;
    if (han > 200) han = 200;
    if (fu < 0) fu = 0;
    if (fu > 1000) fu = 1000;
    if (yakuman_count < 0) yakuman_count = 0;
    if (yakuman_count > 16) yakuman_count = 16;
    memset(out, 0, sizeof(*out));
    out->total = out->ron = out->tsumo_all = zero;
    out->tsumo_dealer = out->tsumo_child = zero;
    if (han <= 0 && yakuman_count <= 0) return;

    if (aotenjou) {
        int i, n = han + 2;
        base = mj_points_from_ll(fu > 0 ? fu : 30);
        for (i = 0; i < n; i++) {
            base = mj_points_add(base, base);
            if (mj_points_cmp(base, MJ_AOTENJOU_CAP) >= 0) {
                base = MJ_AOTENJOU_CAP;
                break;
            }
        }
    } else if (yakuman_count > 0) {
        base = mj_points_from_ll(8000LL * yakuman_count);
    } else if (han >= 11) base = mj_points_from_ll(6000);  /* 三倍満 */
    else if (han >= 8)  base = mj_points_from_ll(4000);    /* 倍満 */
    else if (han >= 6)  base = mj_points_from_ll(3000);    /* 跳満 */
    else if (han >= 5)  base = mj_points_from_ll(2000);    /* 満貫 */
    else {
        long long b = (long long)fu << (2 + han);
        if (b > 2000) b = 2000;
        base = mj_points_from_ll(b);
    }

    if (in->is_tsumo) {
        if (in->is_dealer) {
            out->tsumo_all = mj_points_add_ll(
                ceil100(points_mul_small(base, 2)), 100LL * in->honba);
            out->tsumo_dealer = out->tsumo_all;
            out->tsumo_child = out->tsumo_all;
            out->total = points_mul_small(out->tsumo_all, 3);
        } else {
            out->tsumo_dealer = mj_points_add_ll(
                ceil100(points_mul_small(base, 2)), 100LL * in->honba);
            out->tsumo_child = mj_points_add_ll(
                ceil100(base), 100LL * in->honba);
            out->total = mj_points_add(out->tsumo_dealer,
                                       points_mul_small(out->tsumo_child, 2));
        }
    } else {
        out->ron = mj_points_add_ll(
            ceil100(points_mul_small(base, in->is_dealer ? 6 : 4)),
            300LL * in->honba);
        out->total = out->ron;
    }
    out->total = mj_points_add_ll(out->total, 1000LL * in->kyotaku);
    if (aotenjou) {
        out->total = clamp_cap(out->total);
        out->ron = clamp_cap(out->ron);
        out->tsumo_all = clamp_cap(out->tsumo_all);
        out->tsumo_dealer = clamp_cap(out->tsumo_dealer);
        out->tsumo_child = clamp_cap(out->tsumo_child);
    }
}

/* ---------- 候補 (解釈1件) ---------- */
typedef struct {
    SimYaku yaku[SIM_MAX_YAKU];
    int yaku_count;
    int general_han;     /* 一般役+状況役+自作役の翻 (役満は含まない。
                            マイナス自作役ぶんも含む) */
    int positive_han;    /* 正の役の翻合計 (役あり判定用) */
    int yakuman_count;   /* 役満の倍数 (自作役満含む) */
    int fu;
    uint32_t custom_mask; /* 成立した自作役のビット */
    int custom_han;       /* 通常翻の自作役の合計 (マイナス含む) */
    unsigned yaku_mask;   /* 成立した既存役 (MJ_YAKU_*、自作役の
                             「既存役と同時成立」条件用) */
    uint64_t local_mask;  /* 成立したローカル役 (MJ_LOCAL_*) */
} Cand;

static const SimInput *g_in;
static int g_all[SIM_TILE_TYPES];  /* 手牌+和了牌+副露 (槓は4枚) */
static int g_menzen;
static int g_open_melds;           /* 暗槓を除く副露数 (十二落抬判定用) */
static int g_dora, g_ura, g_aka;
static Cand g_best;
static int g_have_best;
static int g_custom_count;
static int g_custom_ok[CUSTOM_YAKU_MAX];
static MjPoints g_best_total;      /* 通常点数 (高点法の比較用) */
static int g_best_aotenjou_han;

/* 役名 -> MJ_YAKU_* / MJ_LOCAL_* ビット位置の対応。
   自作役の「既存役と同時成立」条件のために候補へマスクを記録する。
   混一色・役牌・三色同順など MJ_YAKU_* に無い役は対応なし (-1)。 */
static void cand_track_mask(Cand *c, const char *name)
{
    static const struct { const char *name; int yaku; int local; }
    table[] = {
        { "リーチ", 0, -1 }, { "門前清自摸和", 1, -1 },
        { "平和", 2, -1 }, { "断ヤオ", 3, -1 },
        { "一盃口", 4, -1 }, { "二盃口", 5, -1 },
        { "七対子", 6, -1 }, { "対々和", 7, -1 },
        { "三暗刻", 8, -1 }, { "混全帯ヤオ", 9, -1 },
        { "純全帯ヤオ", 10, -1 }, { "清一色", 11, -1 },
        { "四暗刻", 12, -1 }, { "九蓮宝燈", 13, -1 },
        { "緑一色", 14, -1 }, { "嶺上開花", 16, -1 },
        { "ダブルリーチ", 17, -1 }, { "一発", 18, -1 },
        { "槍槓", 19, -1 }, { "海底摸月", 20, -1 },
        { "河底撈魚", 21, -1 }, { "一気通貫", 22, -1 },
        { "三槓子", 23, -1 }, { "混老頭", 24, -1 },
        { "天和", 25, -1 }, { "地和", 26, -1 },
        { "四槓子", 27, -1 }, { "四暗刻単騎", 28, -1 },
        { "純正九蓮宝燈", 29, -1 },
        { "燕返し", -1, 0 }, { "槓振り", -1, 1 },
        { "十二落抬", -1, 2 }, { "三連刻", -1, 3 },
        { "五門斉", -1, 4 }, { "一色三順", -1, 5 },
        { "一筒摸月", -1, 6 }, { "九筒撈魚", -1, 7 },
        { "人和", -1, 8 }, { "大車輪", -1, 9 },
        { "大竹林", -1, 10 }, { "大数隣", -1, 11 },
        { "石の上にも三年", -1, 12 }, { "大七星", -1, 13 },
        { "オープンリーチ", -1, 14 },
        { "オープンダブルリーチ", -1, 14 },
        { "連開花", -1, 15 }, { "頭槓和", -1, 16 },
        { "八連荘", -1, 17 }, { "欠牌和", -1, 18 },
        { "五心通貫", -1, 19 }, { "推不倒", -1, 20 },
        { "跳牌刻", -1, 21 }, { "筋牌刻", -1, 22 },
        { "頂三刻", -1, 23 }, { "四連刻", -1, 24 },
        { "一色四順", -1, 25 }, { "金門橋", -1, 26 },
        { "百万石", -1, 27 }, { "緑一色輪", -1, 28 },
        { "純正緑一色", -1, 29 }, { "断紅和", -1, 30 },
        { "十三不塔", -1, 31 }, { "十三無靠", -1, 32 },
        { "五筒開花", -1, 33 }, { "二索槍槓", -1, 34 },
        { "金鶏独立", -1, 35 }, { "独釣寒江雪", -1, 36 },
        { "三色通貫", -1, 37 }, { "三色連刻", -1, 38 },
        { "鏡同和", -1, 39 }, { "二同刻", -1, 40 },
        { "清盃口", -1, 41 }, { "赤ドラ三色", -1, 42 },
        { "三元七対子", -1, 43 }, { "四喜七対子", -1, 44 },
        { "紅孔雀", -1, 45 }, { "紅一点", -1, 46 },
        { "黒一色", -1, 47 }, { "東北新幹線", -1, 48 },
        { "東北自動車道", -1, 49 }, { "花鳥風月", -1, 50 },
        { "風花雪月", -1, 51 }, { "青ノ洞門", -1, 52 },
        { "南北戦争", -1, 53 }, { "七星無靠", -1, 54 },
        { "双竜争珠", -1, 55 }
    };
    size_t i;
    for (i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        if (strcmp(name, table[i].name) != 0) continue;
        if (table[i].yaku >= 0) c->yaku_mask |= 1u << table[i].yaku;
        if (table[i].local >= 0)
            c->local_mask |= 1ULL << table[i].local;
        return;
    }
}

static void cand_add_internal(Cand *c, const char *name, int han,
                              int track_mask)
{
    if (c->yaku_count < SIM_MAX_YAKU) {
        c->yaku[c->yaku_count].name = name;
        c->yaku[c->yaku_count].voice_name = name;
        c->yaku[c->yaku_count].han = han;
        c->yaku_count++;
    }
    c->general_han += han;
    if (han > 0) c->positive_han += han;
    if (track_mask) cand_track_mask(c, name);
}

static void cand_add(Cand *c, const char *name, int han)
{
    cand_add_internal(c, name, han, 1);
}

/* 表示名と読み上げ名が違う役用 (連風牌の場風表示/ダブ読み上げ) */
static void cand_add_voice(Cand *c, const char *name,
                           const char *voice_name, int han)
{
    int before = c->yaku_count;
    cand_add_internal(c, name, han, 1);
    if (c->yaku_count > before)
        c->yaku[before].voice_name = voice_name;
}

static void cand_add_yakuman_internal(Cand *c, const char *name, int mult,
                                      int track_mask)
{
    if (c->yaku_count < SIM_MAX_YAKU) {
        c->yaku[c->yaku_count].name = name;
        c->yaku[c->yaku_count].voice_name = name;
        c->yaku[c->yaku_count].han = 13 * mult;
        c->yaku_count++;
    }
    c->yakuman_count += mult;
    if (track_mask) cand_track_mask(c, name);
}

static void cand_add_yakuman(Cand *c, const char *name, int mult)
{
    cand_add_yakuman_internal(c, name, mult, 1);
}

/* 自分のカン (明槓・暗槓) があるか。嶺上開花の前提。 */
static int sim_has_kan(const SimInput *in)
{
    int i, n = in->meld_count;
    if (n < 0) n = 0;
    if (n > SIM_MAX_MELDS) n = SIM_MAX_MELDS;
    for (i = 0; i < n; i++)
        if (in->melds[i].kind == SIM_MELD_KAN_OPEN ||
            in->melds[i].kind == SIM_MELD_KAN_CLOSED)
            return 1;
    return 0;
}

/* 天和/地和が成立する指定か。配牌時点の和了なので副露・暗槓とは
 * 両立せず (天和はカンできない)、リーチ・裏ドラも付かない。 */
static int sim_first_draw(const SimInput *in, int menzen)
{
    return menzen && in->meld_count == 0 && in->is_tsumo &&
           ((in->is_dealer && in->tenhou) ||
            (!in->is_dealer && in->chiihou));
}

/* 状況役 (全候補共通)。条件に合わない指定は無視する。 */
static void cand_add_situational(Cand *c)
{
    const SimInput *in = g_in;
    int first_draw = sim_first_draw(in, g_menzen);
    /* 嶺上開花は自分のカンが必須。一発とは複合する (暗槓は一発を
     * 消さない。SPEC の青天井祭り例 101翻もリーチ+一発+嶺上)。 */
    int rinshan = !first_draw && in->is_tsumo && in->rinshan &&
                  sim_has_kan(in);
    /* ダブルリーチは暗槓があると成立しない (通常のリーチに落とす)。
     * オープンリーチはリーチの置き換え (2翻、オープンダブルは3翻) */
    {
        int open = (in->local_yaku_mask & MJ_LOCAL_OPEN_RIICHI) &&
                   in->open_riichi;
        if (!first_draw && g_menzen && in->riichi == 2 &&
            in->meld_count == 0)
            cand_add(c, open ? "オープンダブルリーチ" : "ダブルリーチ",
                     open ? 3 : 2);
        else if (!first_draw && g_menzen && in->riichi)
            cand_add(c, open ? "オープンリーチ" : "リーチ", open ? 2 : 1);
    }
    if (!first_draw && g_menzen && in->riichi && in->ippatsu)
        cand_add(c, "一発", 1);
    if (g_menzen && in->is_tsumo) cand_add(c, "門前清自摸和", 1);
    /* 一筒摸月/九筒撈魚は海底/河底の上位役で複合せず5翻に置き換わる */
    if (!first_draw && in->is_tsumo && in->haitei && !rinshan) {
        if ((in->local_yaku_mask & MJ_LOCAL_IPPIN) && in->win_tile == 9)
            cand_add(c, "一筒摸月", 5);
        else
            cand_add(c, "海底摸月", 1);
    }
    /* 河底撈魚と槍槓は両立しない (槍槓を優先する) */
    if (!in->is_tsumo && in->houtei && !in->chankan) {
        if ((in->local_yaku_mask & MJ_LOCAL_KYUUPIN) && in->win_tile == 17)
            cand_add(c, "九筒撈魚", 5);
        else
            cand_add(c, "河底撈魚", 1);
    }
    /* 五筒開花 (5翻) と連開花 (2翻) は嶺上開花の置き換え */
    if (rinshan) {
        if ((in->local_yaku_mask & MJ_LOCAL_GOUPIN_KAIHOU) &&
            in->win_tile == 13)
            cand_add(c, "五筒開花", 5);
        else if ((in->local_yaku_mask & MJ_LOCAL_RENKAIHOU) &&
                 in->consecutive_kan >= 2)
            cand_add(c, "連開花", 2);
        else
            cand_add(c, "嶺上開花", 1);
    }
    /* 二索槍槓 (5翻) は槍槓の置き換え */
    if (!in->is_tsumo && in->chankan) {
        if ((in->local_yaku_mask & MJ_LOCAL_RYANSOU_CHANKAN) &&
            in->win_tile == 19)
            cand_add(c, "二索槍槓", 5);
        else
            cand_add(c, "槍槓", 1);
    }
    if (first_draw && in->is_dealer) cand_add_yakuman(c, "天和", 1);
    if (first_draw && !in->is_dealer) cand_add_yakuman(c, "地和", 1);
    /* ローカル状況役 */
    if (in->local_yaku_mask) {
        /* 頭槓和: 第1巡の槓からの嶺上開花 */
        if ((in->local_yaku_mask & MJ_LOCAL_TOUKANHOU) &&
            rinshan && in->first_turn_kan)
            cand_add_yakuman(c, "頭槓和", 1);
        /* 八連荘: 8連勝目の和了は牌姿にかかわらず役満 */
        if ((in->local_yaku_mask & MJ_LOCAL_HACHIRENCHAN) &&
            in->win_streak >= 8)
            cand_add_yakuman(c, "八連荘", 1);
      if (!first_draw) {
        if ((in->local_yaku_mask & MJ_LOCAL_TSUBAME) &&
            !in->is_tsumo && in->tsubame_gaeshi)
            cand_add(c, "燕返し", 1);
        if ((in->local_yaku_mask & MJ_LOCAL_KANBURI) &&
            !in->is_tsumo && in->kanburi && !in->chankan)
            cand_add(c, "槓振り", 1);
        /* 人和: 子の第1ツモ前ロン。鳴き・暗槓があると不成立 */
        if ((in->local_yaku_mask & MJ_LOCAL_RENHOU) &&
            !in->is_tsumo && in->renhou && !in->is_dealer &&
            g_menzen && in->meld_count == 0)
            cand_add_yakuman(c, "人和", 1);
        /* 石の上にも三年: ダブルリーチ+海底摸月/河底撈魚 */
        if ((in->local_yaku_mask & MJ_LOCAL_ISHINOU) &&
            g_menzen && in->riichi == 2 && in->meld_count == 0 &&
            ((in->is_tsumo && in->haitei && !rinshan) ||
             (!in->is_tsumo && in->houtei && !in->chankan)))
            cand_add_yakuman(c, "石の上にも三年", 1);
      }
    }
}

/* 色構成: 0=混色 1=混一色 2=清一色 3=字一色 */
static int suit_composition(void)
{
    int suits = 0, honor = 0, s, t;
    for (s = 0; s < 3; s++) {
        for (t = s * 9; t < s * 9 + 9; t++)
            if (g_all[t] > 0) { suits++; break; }
    }
    for (t = 27; t < SIM_TILE_TYPES; t++)
        if (g_all[t] > 0) honor = 1;
    if (suits == 0) return 3;
    if (suits == 1) return honor ? 1 : 2;
    return 0;
}

static int all_simple(void)
{
    int t;
    for (t = 0; t < SIM_TILE_TYPES; t++)
        if (g_all[t] > 0 && !is_simple(t)) return 0;
    return 1;
}

static int all_yaochu(void)
{
    int t;
    for (t = 0; t < SIM_TILE_TYPES; t++)
        if (g_all[t] > 0 && !is_yaochu(t)) return 0;
    return 1;
}

static int all_terminal(void)
{
    int t;
    for (t = 0; t < SIM_TILE_TYPES; t++)
        if (g_all[t] > 0 && !is_terminal(t)) return 0;
    return 1;
}

static int all_green(void)
{
    /* 索子2,3,4,6,8 (18+1,2,3,5,7) と發 (32) */
    static const int green[6] = { 19, 20, 21, 23, 25, 32 };
    int t, i;
    for (t = 0; t < SIM_TILE_TYPES; t++) {
        if (g_all[t] == 0) continue;
        for (i = 0; i < 6; i++) if (green[i] == t) break;
        if (i == 6) return 0;
    }
    return 1;
}

/* 混一色/清一色/字一色を候補へ (字一色は役満) */
static void cand_add_suit_yaku(Cand *c)
{
    switch (suit_composition()) {
    case 3: cand_add_yakuman(c, "字一色", 1); break;
    case 1: cand_add(c, "混一色", g_menzen ? 3 : 2); break;
    case 2: cand_add(c, "清一色", g_menzen ? 6 : 5); break;
    default: break;
    }
}

/* 五門斉: 萬子・筒子・索子・風牌・三元牌をすべて使う */
static int is_uumenchii(void)
{
    int s, t, wind = 0, dragon = 0;
    for (s = 0; s < 3; s++) {
        int found = 0;
        for (t = s * 9; t < s * 9 + 9; t++)
            if (g_all[t] > 0) found = 1;
        if (!found) return 0;
    }
    for (t = 27; t <= 30; t++) if (g_all[t] > 0) wind = 1;
    for (t = 31; t <= 33; t++) if (g_all[t] > 0) dragon = 1;
    return wind && dragon;
}

static int local_on(MjLocalMask bit)
{
    return (g_in->local_yaku_mask & bit) != 0;
}

/* 全牌が tiles[] の集合内にあるか (ホワイトリスト役用、槓は4枚数える) */
static int all_in_set(const int *tiles, int n)
{
    int t, i;
    for (t = 0; t < SIM_TILE_TYPES; t++) {
        if (g_all[t] == 0) continue;
        for (i = 0; i < n; i++) if (tiles[i] == t) break;
        if (i == n) return 0;
    }
    return 1;
}

/* 数牌の数字合計 (槓子は4枚分) */
static int digit_sum(void)
{
    int t, sum = 0;
    for (t = 0; t < 27; t++) sum += g_all[t] * (tile_rank(t) + 1);
    return sum;
}

/* 赤ドラ三色: 3色とも赤5があり、実際に5萬・5筒・5索を含む */
static int aka_sanshoku_ok(void)
{
    return local_on(MJ_LOCAL_AKA_SANSHOKU) &&
           g_in->aka_suits_mask == 7 &&
           g_all[4] > 0 && g_all[13] > 0 && g_all[22] > 0;
}

/* 分解によらない牌集合役 (通常形・七対子共通)。
 * 役満役と一般役が重なっても通常は役満が優先され、青天井では
 * 既存方針どおり全役を複合加算する。 */
static void cand_add_common_shape(Cand *c)
{
    /* 推不倒: 筒1234589・索245689・白 */
    static const int toiputao[] = {
        9, 10, 11, 12, 13, 16, 17, 19, 21, 22, 23, 25, 26, 31
    };
    /* 断紅和: 筒248・索23468 (緑牌)・風牌・白・發 */
    static const int tanfon[] = {
        10, 12, 16, 19, 20, 21, 23, 25, 27, 28, 29, 30, 31, 32
    };
    /* 紅孔雀: 索1579・中 */
    static const int benikujaku[] = { 18, 22, 24, 26, 33 };
    /* 紅一点: 緑牌 (索23468・發) + 中 (中必須) */
    static const int kouitten[] = { 19, 20, 21, 23, 25, 32, 33 };
    /* 黒一色: 筒248・風牌 */
    static const int kuro[] = { 10, 12, 16, 27, 28, 29, 30 };
    /* 東北自動車道: 筒246・東・北 */
    static const int touhoku_dou[] = { 10, 12, 14, 27, 30 };

    if (local_on(MJ_LOCAL_TOIPUTAO) &&
        all_in_set(toiputao, (int)(sizeof(toiputao) / sizeof(int))))
        cand_add(c, "推不倒", 1);
    if (local_on(MJ_LOCAL_TANFONHOU) &&
        all_in_set(tanfon, (int)(sizeof(tanfon) / sizeof(int))))
        cand_add(c, "断紅和", g_menzen ? 3 : 2);
    if (aka_sanshoku_ok())
        cand_add(c, "赤ドラ三色", 2);
    if (local_on(MJ_LOCAL_BENIKUJAKU) &&
        all_in_set(benikujaku, (int)(sizeof(benikujaku) / sizeof(int))))
        cand_add_yakuman(c, "紅孔雀", 1);
    if (local_on(MJ_LOCAL_KOUITTEN) && g_all[33] > 0 &&
        all_in_set(kouitten, (int)(sizeof(kouitten) / sizeof(int))))
        cand_add_yakuman(c, "紅一点", 1);
    if (local_on(MJ_LOCAL_KUROISSHOKU) &&
        all_in_set(kuro, (int)(sizeof(kuro) / sizeof(int))))
        cand_add_yakuman(c, "黒一色", 1);
    if (local_on(MJ_LOCAL_TOUHOKU_JIDOUSHADOU) &&
        all_in_set(touhoku_dou, (int)(sizeof(touhoku_dou) / sizeof(int))))
        cand_add_yakuman(c, "東北自動車道", 1);
    /* 百万石: 萬子清一色で数字合計100以上 (槓子4枚含む) */
    if (local_on(MJ_LOCAL_HYAKUMANGOKU) &&
        suit_composition() == 2 && g_all[0] + g_all[1] + g_all[2] +
        g_all[3] + g_all[4] + g_all[5] + g_all[6] + g_all[7] +
        g_all[8] > 0 && digit_sum() >= 100)
        cand_add_yakuman(c, "百万石", 1);
}

/* 緑一色系。pair_tile は通常形の雀頭、七対子では -1。
 * 純正緑一色 (發なし) は通常緑一色の置き換えでダブル役満。
 * 緑一色輪は五索が雀頭で残りが緑牌の形。 */
static void cand_add_ryuu(Cand *c, int pair_tile)
{
    if (all_green()) {
        if (local_on(MJ_LOCAL_JUNSEI_RYUU) && g_all[32] == 0)
            cand_add_yakuman(c, "純正緑一色", 2);
        else
            cand_add_yakuman(c, "緑一色", 1);
        return;
    }
    if (local_on(MJ_LOCAL_RYUUIISOURIN) && g_all[22] == 2 &&
        (pair_tile < 0 || pair_tile == 22)) {
        static const int green[6] = { 19, 20, 21, 23, 25, 32 };
        int t, i, ok = 1;
        for (t = 0; t < SIM_TILE_TYPES; t++) {
            if (g_all[t] == 0 || t == 22) continue;
            for (i = 0; i < 6; i++) if (green[i] == t) break;
            if (i == 6) ok = 0;
        }
        if (ok) cand_add_yakuman(c, "緑一色輪", 1);
    }
}

/* 候補を確定し、最良なら残す (高点法: 通常点数 > 青天井翻 > 符)。
   自作役は cand_add_customs で一般役と同じく general_han /
   yakuman_count へ入っているため、マイナス翻の仕様 (DESIGN §4) は
   ここで自然に効く: 正の役が無ければ役なし、合計0以下は役なし、
   通常役満はマイナスで崩れず (han=13x倍数)、数え役満は合計で決まる。
   青天井翻はマイナス込みの全加算で、役満成立時は13未満でも
   yakuman_count が残る。 */
static void cand_finish(Cand *c)
{
    int han, yakuman = c->yakuman_count;
    int has_yaku = yakuman > 0 || c->positive_han > 0;
    int best_has_yaku = g_best.yakuman_count > 0 || g_best.positive_han > 0;
    int aotenjou_han = 13 * yakuman + c->general_han + g_dora + g_ura + g_aka;
    SimPoints pts;
    if (yakuman > 0) {
        han = 13 * yakuman;
    } else if (!has_yaku) {
        han = 0;                               /* 役なし (ドラだけでは不可) */
    } else {
        /* 合計。1翻未満は役なし、13翻以上は数え役満 */
        han = c->general_han + g_dora + g_ura + g_aka;
        if (han < 1) han = 0;
        else if (han >= 13) yakuman = 1;       /* 数え役満 */
    }
    compute_points(han, c->fu, yakuman, g_in, 0, &pts);
    if (!g_have_best ||
        mj_points_cmp(pts.total, g_best_total) > 0 ||
        (mj_points_cmp(pts.total, g_best_total) == 0 &&
         ((has_yaku && !best_has_yaku) ||
          (has_yaku == best_has_yaku &&
           (aotenjou_han > g_best_aotenjou_han ||
            (aotenjou_han == g_best_aotenjou_han &&
             (c->yakuman_count > g_best.yakuman_count ||
              (c->yakuman_count == g_best.yakuman_count &&
               c->fu > g_best.fu)))))))) {
        g_best = *c;
        g_best_total = pts.total;
        g_best_aotenjou_han = aotenjou_han;
        g_have_best = 1;
    }
}

/* ---------- 通常形 (4面子1雀頭) ---------- */
typedef struct {
    int is_shuntsu;
    int tile;        /* 順子は先頭、刻子/槓子はその牌 */
    int is_kan;
    int open;        /* 明刻/明槓/チーなら1 (暗槓・暗刻は0) */
    int from_meld;
} Group;

enum { WAIT_RYANMEN, WAIT_PENCHAN, WAIT_KANCHAN, WAIT_SHANPON, WAIT_TANKI };

/* 解釈ごとに特徴量を作って自作役を判定し、候補へ加える。
   groups は通常形の4面子 (ロンで完成した刻子は open 化済み)、
   七対子・国士・特殊形では NULL。wait は WAIT_*。
   成立した自作役は役一覧の末尾に名前+翻 (役満は13x倍数) で並ぶ。 */
static void cand_add_customs(Cand *c, int form, const Group *groups,
                             int pair_tile, int wait)
{
    CustomFeatures f;
    int i;
    if (g_custom_count <= 0) return;
    memset(&f, 0, sizeof(f));
    f.form = form;
    f.group_count = groups ? 4 : 0;
    for (i = 0; i < f.group_count; i++) {
        f.groups[i].kind = groups[i].is_shuntsu ? 0 : 1;
        f.groups[i].tile = groups[i].tile;
        f.groups[i].closed = !groups[i].open;
        f.groups[i].kan = groups[i].is_kan;
        f.groups[i].meld = groups[i].from_meld;
    }
    f.pair_tile = pair_tile;
    memcpy(f.counts, g_all, sizeof(f.counts));
    f.wait = wait == WAIT_TANKI ? CUSTOM_WAIT_TANKI
           : wait == WAIT_SHANPON ? CUSTOM_WAIT_SHANPON
           : wait == WAIT_RYANMEN ? CUSTOM_WAIT_RYANMEN
           : wait == WAIT_PENCHAN ? CUSTOM_WAIT_PENCHAN
           : CUSTOM_WAIT_KANCHAN;
    f.menzen = g_menzen;
    f.is_tsumo = g_in->is_tsumo;
    f.riichi = g_menzen && g_in->riichi &&
               !sim_first_draw(g_in, g_menzen);
    f.meld_count = g_in->meld_count;
    f.open_meld_count = g_open_melds;
    {
        int first_draw = sim_first_draw(g_in, g_menzen);
        int rinshan = !first_draw && g_in->is_tsumo && g_in->rinshan &&
                      sim_has_kan(g_in);
        if (!first_draw && g_in->is_tsumo && g_in->haitei && !rinshan)
            f.situation_flags |= CUSTOM_SIT_HAITEI;
        if (!g_in->is_tsumo && g_in->houtei && !g_in->chankan)
            f.situation_flags |= CUSTOM_SIT_HOUTEI;
        if (rinshan) f.situation_flags |= CUSTOM_SIT_RINSHAN;
        if (!first_draw && g_menzen && g_in->riichi && g_in->ippatsu)
            f.situation_flags |= CUSTOM_SIT_IPPATSU;
    }
    f.yaku_mask = c->yaku_mask;
    f.local_mask = c->local_mask;
    for (i = 0; i < g_custom_count; i++) {
        const CustomYaku *y;
        const char *name;
        if (!g_custom_ok[i]) continue;
        y = &g_in->custom[i];
        if (!custom_yaku_match(y, &f)) continue;
        c->custom_mask |= 1u << i;
        name = y->name[0] ? y->name : "自作役";
        if (y->yakuman_mult > 0) {
            cand_add_yakuman_internal(c, name, y->yakuman_mult, 0);
        } else {
            cand_add_internal(c, name, y->han, 0);
            c->custom_han += y->han;
        }
    }
}

static int groups_has_pon(const Group *groups, int tile)
{
    int i;
    for (i = 0; i < 4; i++)
        if (!groups[i].is_shuntsu && groups[i].tile == tile) return 1;
    return 0;
}

static void eval_normal(const Group *groups_in, int pair_tile, int win_slot)
{
    Group groups[4];
    Cand c;
    int i, wait;
    int ankou = 0, kan = 0, shuntsu_n = 0;
    int dragon_pon = 0, wind_pon = 0;
    int pinfu = 0, dup_pairs = 0;
    
    int all_groups_yaochu = 1;
    int shuntsu_cnt[3][7];
    int pon_cnt[3][9];
    static const char *dragon_names[3] = { "役牌・白", "役牌・發", "役牌・中" };
    static const char *wind_names[4] = { "東", "南", "西", "北" };
    static const char *round_names[4] = {
        "場風・東", "場風・南", "場風・西", "場風・北"
    };
    static const char *seat_names[4] = {
        "自風・東", "自風・南", "自風・西", "自風・北"
    };
    static const char *double_wind_names[4] = {
        "ダブ東", "ダブ南", "ダブ西", "ダブ北"
    };

    memcpy(groups, groups_in, sizeof(groups));
    memset(&c, 0, sizeof(c));
    memset(shuntsu_cnt, 0, sizeof(shuntsu_cnt));
    memset(pon_cnt, 0, sizeof(pon_cnt));
    (void)wind_names;

    /* 待ちの形と、ロンで完成した刻子の明刻化 */
    if (win_slot < 0) {
        wait = WAIT_TANKI;
    } else if (!groups[win_slot].is_shuntsu) {
        wait = WAIT_SHANPON;
        if (!g_in->is_tsumo) groups[win_slot].open = 1;
    } else {
        int pos = g_in->win_tile - groups[win_slot].tile;
        int start_rank = tile_rank(groups[win_slot].tile);
        if (pos == 1) wait = WAIT_KANCHAN;
        else if (pos == 0) wait = start_rank == 6 ? WAIT_PENCHAN : WAIT_RYANMEN;
        else wait = start_rank == 0 ? WAIT_PENCHAN : WAIT_RYANMEN;
    }

    for (i = 0; i < 4; i++) {
        const Group *gr = &groups[i];
        if (gr->is_shuntsu) {
            shuntsu_n++;
            shuntsu_cnt[tile_suit(gr->tile)][tile_rank(gr->tile)]++;
            if (!(tile_rank(gr->tile) == 0 || tile_rank(gr->tile) == 6))
                all_groups_yaochu = 0;
        } else {
            if (!gr->open) ankou++;
            if (gr->is_kan) kan++;
            if (!is_yaochu(gr->tile)) all_groups_yaochu = 0;
            if (is_dragon(gr->tile)) dragon_pon++;
            if (is_wind(gr->tile)) wind_pon++;
            if (gr->tile < 27)
                pon_cnt[tile_suit(gr->tile)][tile_rank(gr->tile)]++;
        }
    }
    if (!is_yaochu(pair_tile)) all_groups_yaochu = 0;

    cand_add_situational(&c);

    /* 平和 */
    {
        int pair_yakuhai = is_dragon(pair_tile) ||
            pair_tile == 27 + g_in->round_wind ||
            pair_tile == 27 + g_in->seat_wind;
        pinfu = g_menzen && shuntsu_n == 4 && !pair_yakuhai &&
                wait == WAIT_RYANMEN;
        if (pinfu) cand_add(&c, "平和", 1);
        /* 符 */
        if (pinfu && g_in->is_tsumo) {
            c.fu = 20;
        } else {
            int fu = 20;
            if (g_menzen && !g_in->is_tsumo) fu += 10;
            if (g_in->is_tsumo) fu += 2;
            if (wait == WAIT_TANKI || wait == WAIT_PENCHAN ||
                wait == WAIT_KANCHAN)
                fu += 2;
            if (is_dragon(pair_tile)) fu += 2;
            if (pair_tile == 27 + g_in->round_wind) fu += 2;
            if (pair_tile == 27 + g_in->seat_wind) fu += 2;
            for (i = 0; i < 4; i++) {
                const Group *gr = &groups[i];
                int f;
                if (gr->is_shuntsu) continue;
                f = is_yaochu(gr->tile) ? 4 : 2;
                if (!gr->open) f *= 2;
                if (gr->is_kan) f *= 4;
                fu += f;
            }
            fu = (fu + 9) / 10 * 10;
            if (fu < 30) fu = 30;   /* 食い平和形ロンなど */
            c.fu = fu;
        }
    }

    if (all_simple()) cand_add(&c, "断ヤオ", 1);

    /*
     * 順子の重なり系。一色四順 (役満・門前) は一色三順/二盃口と
     * 二重に数えず、清盃口 (4翻) は二盃口の置き換え、一色三順は
     * 一盃口の上位役で複合しない。双竜争珠 (5翻) は鏡同和の
     * 制限版なので鏡同和とは二重に数えない。
     */
    {
        int s, r, a, b, r1, r2;
        int issoku = 0, yonjun = 0, chinpeikou = 0;
        int souryuu = 0, mirror = 0;
        for (s = 0; s < 3; s++)
            for (r = 0; r < 7; r++) {
                dup_pairs += shuntsu_cnt[s][r] / 2;
                if (shuntsu_cnt[s][r] >= 3) issoku = 1;
                if (shuntsu_cnt[s][r] == 4) yonjun = 1;
            }
        /* 清盃口: 2色で同じ順子を2組ずつ */
        for (a = 0; a < 3; a++)
            for (b = a + 1; b < 3; b++)
                for (r = 0; r < 7; r++)
                    if (shuntsu_cnt[a][r] == 2 && shuntsu_cnt[b][r] == 2)
                        chinpeikou = 1;
        /* 鏡同和: 2色で同じ2種の順子を1組ずつ */
        for (a = 0; a < 3; a++)
            for (b = a + 1; b < 3; b++)
                for (r1 = 0; r1 < 7; r1++)
                    for (r2 = r1 + 1; r2 < 7; r2++)
                        if (shuntsu_cnt[a][r1] && shuntsu_cnt[a][r2] &&
                            shuntsu_cnt[b][r1] && shuntsu_cnt[b][r2])
                            mirror = 1;
        /* 双竜争珠: 萬と索で重ならない同じ2種の順子、雀頭は筒子 */
        if (pair_tile >= 9 && pair_tile <= 17)
            for (r1 = 0; r1 < 7; r1++)
                for (r2 = r1 + 3; r2 < 7; r2++)
                    if (shuntsu_cnt[0][r1] && shuntsu_cnt[0][r2] &&
                        shuntsu_cnt[2][r1] && shuntsu_cnt[2][r2])
                        souryuu = 1;
        if (yonjun && g_menzen && local_on(MJ_LOCAL_ISSOKU_YONJUN)) {
            cand_add_yakuman(&c, "一色四順", 1);
        } else if (chinpeikou && g_menzen &&
                   local_on(MJ_LOCAL_CHINPEIKOU)) {
            cand_add(&c, "清盃口", 4);
        } else if (issoku && local_on(MJ_LOCAL_ISSOKU)) {
            cand_add(&c, "一色三順", g_menzen ? 3 : 2);
        } else if (g_menzen) {
            if (dup_pairs >= 2) cand_add(&c, "二盃口", 3);
            else if (dup_pairs == 1) cand_add(&c, "一盃口", 1);
        }
        if (souryuu && local_on(MJ_LOCAL_SOURYUU))
            cand_add(&c, "双竜争珠", 5);
        else if (mirror && local_on(MJ_LOCAL_KYOUDONHOU))
            cand_add(&c, "鏡同和", 2);
    }
    {
        int s, r;
        int sanren = 0, suuren = 0;
        /* 三連刻/四連刻: 同色で連続する刻子/槓子。四連刻は三連刻と
         * 二重に数えない */
        for (s = 0; s < 3; s++) {
            for (r = 0; r + 2 < 9; r++)
                if (pon_cnt[s][r] && pon_cnt[s][r + 1] && pon_cnt[s][r + 2])
                    sanren = 1;
            for (r = 0; r + 3 < 9; r++)
                if (pon_cnt[s][r] && pon_cnt[s][r + 1] &&
                    pon_cnt[s][r + 2] && pon_cnt[s][r + 3])
                    suuren = 1;
        }
        if (suuren && local_on(MJ_LOCAL_SUURENKOU))
            cand_add_yakuman(&c, "四連刻", 1);
        else if (sanren && local_on(MJ_LOCAL_SANRENKOU))
            cand_add(&c, "三連刻", 2);
        /*
         * 十二落抬: 4面子すべて副露 (暗槓は不可) の単騎待ち。
         * 金鶏独立 (一索)・独釣寒江雪 (白) はその上位版で置き換える。
         */
        if (g_in->meld_count == 4 && g_open_melds == 4 &&
            wait == WAIT_TANKI) {
            if (pair_tile == 18 && local_on(MJ_LOCAL_KINKEI)) {
                cand_add(&c, "金鶏独立", 5);
            } else if (pair_tile == 31 && local_on(MJ_LOCAL_DOKUCHOU)) {
                cand_add(&c, "独釣寒江雪", 5);
            } else if (local_on(MJ_LOCAL_SHIIN)) {
                cand_add(&c, "十二落抬", 1);
            }
        }
        if (local_on(MJ_LOCAL_UUMENCHII) && is_uumenchii())
            cand_add(&c, "五門斉", 2);
    }

    /* 役牌: 自風→場風の順で1翻ずつ出す (2026-12-27 本人要望)。
       連風牌は「自風・東 1翻」+「場風・東 1翻」に分け、読み上げは
       「東」「ダブ東」になる。自風と場風が別の牌でも同じ順序に
       揃え、三元牌はその後。6枚使い (同種2刻子) は刻子ごとに
       数えるので、連風なら自風×2+ダブ×2=4翻 (三元牌2刻子と
       同じ扱い)。槓は4枚でも1面子として1回分だけ数える。 */
    {
        int pass;
        for (pass = 0; pass < 3; pass++) {
            for (i = 0; i < 4; i++) {
                const Group *gr = &groups[i];
                int w, is_round, is_seat;
                if (gr->is_shuntsu) continue;
                if (is_dragon(gr->tile)) {
                    if (pass == 2)
                        cand_add(&c, dragon_names[gr->tile - 31], 1);
                    continue;
                }
                if (!is_wind(gr->tile)) continue;
                w = gr->tile - 27;
                is_round = w == g_in->round_wind;
                is_seat = w == g_in->seat_wind;
                if (pass == 0 && is_seat)
                    cand_add(&c, seat_names[w], 1);
                else if (pass == 1 && is_round)
                    cand_add_voice(&c, round_names[w],
                                   is_seat ? double_wind_names[w]
                                           : round_names[w], 1);
            }
        }
    }

    /* 三色同順 */
    {
        int r;
        for (r = 0; r < 7; r++)
            if (shuntsu_cnt[0][r] && shuntsu_cnt[1][r] && shuntsu_cnt[2][r]) {
                cand_add(&c, "三色同順", g_menzen ? 2 : 1);
                break;
            }
    }
    /* 一気通貫 (+五心通貫: 5の嵌張待ち) */
    {
        int s;
        for (s = 0; s < 3; s++)
            if (shuntsu_cnt[s][0] && shuntsu_cnt[s][3] && shuntsu_cnt[s][6]) {
                cand_add(&c, "一気通貫", g_menzen ? 2 : 1);
                if (local_on(MJ_LOCAL_GOUSHIN) && wait == WAIT_KANCHAN &&
                    g_in->win_tile == s * 9 + 4)
                    cand_add(&c, "五心通貫", 1);
                break;
            }
    }
    /* 三色同刻 */
    {
        int r;
        for (r = 0; r < 9; r++)
            if (pon_cnt[0][r] && pon_cnt[1][r] && pon_cnt[2][r]) {
                cand_add(&c, "三色同刻", 2);
                break;
            }
    }
    /* 刻子パターン系ローカル役 + 三色通貫 */
    {
        int s, r, a, b, cc, r1, r2;
        int choupai = 0, suji = 0, chousan = 0;
        int renkou3 = 0, doukou2 = 0, tsuukan3 = 0;
        for (s = 0; s < 3; s++) {
            /* 跳牌刻: 1つ飛ばしの3刻子 */
            for (r = 0; r + 4 < 9; r++)
                if (pon_cnt[s][r] && pon_cnt[s][r + 2] && pon_cnt[s][r + 4])
                    choupai = 1;
            /* 筋牌刻: 3つ飛ばしの3刻子 */
            for (r = 0; r + 6 < 9; r++)
                if (pon_cnt[s][r] && pon_cnt[s][r + 3] && pon_cnt[s][r + 6])
                    suji = 1;
            /* 頂三刻: 1・5・9の刻子 */
            if (pon_cnt[s][0] && pon_cnt[s][4] && pon_cnt[s][8])
                chousan = 1;
        }
        /* 三色連刻: 3色で連番の刻子 */
        for (r = 0; r + 2 < 9; r++)
            for (a = 0; a < 3; a++)
                for (b = 0; b < 3; b++)
                    for (cc = 0; cc < 3; cc++)
                        if (a != b && b != cc && a != cc &&
                            pon_cnt[a][r] && pon_cnt[b][r + 1] &&
                            pon_cnt[cc][r + 2])
                            renkou3 = 1;
        /* 二同刻: 2色で同じ2種の数字の刻子を1組ずつ */
        for (a = 0; a < 3; a++)
            for (b = a + 1; b < 3; b++)
                for (r1 = 0; r1 < 9; r1++)
                    for (r2 = r1 + 1; r2 < 9; r2++)
                        if (pon_cnt[a][r1] && pon_cnt[a][r2] &&
                            pon_cnt[b][r1] && pon_cnt[b][r2])
                            doukou2 = 1;
        /* 三色通貫: 3色で123・456・789を1組ずつ */
        for (a = 0; a < 3; a++)
            for (b = 0; b < 3; b++)
                for (cc = 0; cc < 3; cc++)
                    if (a != b && b != cc && a != cc &&
                        shuntsu_cnt[a][0] && shuntsu_cnt[b][3] &&
                        shuntsu_cnt[cc][6])
                        tsuukan3 = 1;
        if (choupai && local_on(MJ_LOCAL_CHOUPAIKOU))
            cand_add(&c, "跳牌刻", 2);
        if (suji && local_on(MJ_LOCAL_SUJIPAIKOU))
            cand_add(&c, "筋牌刻", 2);
        if (chousan && local_on(MJ_LOCAL_CHOUSANKOU))
            cand_add(&c, "頂三刻", 2);
        if (renkou3 && local_on(MJ_LOCAL_SANSHOKU_RENKOU))
            cand_add(&c, "三色連刻", 2);
        if (doukou2 && local_on(MJ_LOCAL_RYAN_DOUKOU))
            cand_add(&c, "二同刻", 2);
        if (tsuukan3 && local_on(MJ_LOCAL_SANSHOKU_TSUUKAN))
            cand_add(&c, "三色通貫", g_menzen ? 2 : 1);
    }

    if (ankou == 3) cand_add(&c, "三暗刻", 2);
    if (kan == 3) cand_add(&c, "三槓子", 2);
    if (shuntsu_n == 0) cand_add(&c, "対々和", 2);

    /* 混全帯ヤオ/純全帯ヤオ/混老頭 */
    if (all_groups_yaochu) {
        int has_honor = 0, t;
        for (t = 27; t < SIM_TILE_TYPES; t++)
            if (g_all[t] > 0) has_honor = 1;
        if (shuntsu_n == 0) cand_add(&c, "混老頭", 2);
        else if (!has_honor)
            cand_add(&c, "純全帯ヤオ", g_menzen ? 3 : 2);
        else
            cand_add(&c, "混全帯ヤオ", g_menzen ? 2 : 1);
    }

    if (dragon_pon == 2 && is_dragon(pair_tile))
        cand_add(&c, "小三元", 2);

    cand_add_suit_yaku(&c);

    /* 面子構成が固定のローカル役満 */
    {
        int s, ikki = 0;
        int wind_pon_tile = groups_has_pon(groups, 27 + g_in->round_wind) ||
                            groups_has_pon(groups, 27 + g_in->seat_wind);
        for (s = 0; s < 3; s++)
            if (shuntsu_cnt[s][0] && shuntsu_cnt[s][3] && shuntsu_cnt[s][6])
                ikki = 1;
        /* 金門橋: 同色で123・345・567・789 */
        for (s = 0; s < 3; s++)
            if (shuntsu_cnt[s][0] && shuntsu_cnt[s][2] &&
                shuntsu_cnt[s][4] && shuntsu_cnt[s][6] &&
                local_on(MJ_LOCAL_KINMONKYOU))
                cand_add_yakuman(&c, "金門橋", 1);
        /* 東北新幹線: 東・北が刻子と雀頭、残り一気通貫、門前のみ */
        if (g_menzen && ikki && local_on(MJ_LOCAL_TOUHOKU_SHINKANSEN) &&
            ((pair_tile == 27 && groups_has_pon(groups, 30)) ||
             (pair_tile == 30 && groups_has_pon(groups, 27))))
            cand_add_yakuman(&c, "東北新幹線", 1);
        /* 花鳥風月: 五筒・一索・場風か自風・一筒の刻子 */
        if (local_on(MJ_LOCAL_KACHOU_FUUGETSU) && wind_pon_tile &&
            groups_has_pon(groups, 13) && groups_has_pon(groups, 18) &&
            groups_has_pon(groups, 9))
            cand_add_yakuman(&c, "花鳥風月", 1);
        /* 風花雪月: 場風か自風・五筒・白・一筒の刻子 */
        if (local_on(MJ_LOCAL_FUUKA_SETSUGETSU) && wind_pon_tile &&
            groups_has_pon(groups, 13) && groups_has_pon(groups, 31) &&
            groups_has_pon(groups, 9))
            cand_add_yakuman(&c, "風花雪月", 1);
        /* 青ノ洞門: 風牌1種+筒248+發の対々形 (全要素必須) */
        if (local_on(MJ_LOCAL_AONODOMON) && shuntsu_n == 0) {
            static const int aonodomon[] = {
                10, 12, 16, 27, 28, 29, 30, 32
            };
            int t, wind_types = 0;
            for (t = 27; t <= 30; t++)
                if (g_all[t] > 0) wind_types++;
            if (wind_types == 1 && g_all[32] > 0 && g_all[10] > 0 &&
                g_all[12] > 0 && g_all[16] > 0 &&
                all_in_set(aonodomon,
                           (int)(sizeof(aonodomon) / sizeof(int))))
                cand_add_yakuman(&c, "青ノ洞門", 1);
        }
    }

    /* 役満 */
    if (ankou == 4) {
        if (wait == WAIT_TANKI) cand_add_yakuman(&c, "四暗刻単騎", 2);
        else cand_add_yakuman(&c, "四暗刻", 1);
    }
    if (kan == 4) cand_add_yakuman(&c, "四槓子", 1);
    if (dragon_pon == 3) cand_add_yakuman(&c, "大三元", 1);
    if (wind_pon == 4) cand_add_yakuman(&c, "大四喜", 2);
    else if (wind_pon == 3 && is_wind(pair_tile))
        cand_add_yakuman(&c, "小四喜", 1);
    if (all_terminal()) cand_add_yakuman(&c, "清老頭", 1);
    /* 九蓮宝燈 (門前・清一色・1112345678999+1枚) */
    if (g_menzen && suit_composition() == 2) {
        int s, r, ok = 1, base = -1;
        static const int pat[9] = { 3,1,1,1,1,1,1,1,3 };
        for (s = 0; s < 3; s++)
            if (g_all[s * 9] > 0) base = s * 9;
        if (base >= 0) {
            int extra = -1;
            for (r = 0; r < 9; r++) {
                int d = g_all[base + r] - pat[r];
                if (d == 1 && extra < 0) extra = r;
                else if (d != 0) ok = 0;
            }
            if (ok && extra >= 0) {
                /* 純正: 和了牌を除くと 1112345678999 ちょうど (13面待ち) */
                int junsei = (base + extra == g_in->win_tile);
                cand_add_yakuman(&c, junsei ? "純正九蓮宝燈" : "九蓮宝燈",
                                 junsei ? 2 : 1);
            }
        }
    }

    cand_add_common_shape(&c);
    cand_add_ryuu(&c, pair_tile);
    /* 欠牌和: 辺張・嵌張・単騎待ちで待ち牌が3枚見えている */
    if (local_on(MJ_LOCAL_KEPPAIHOU) && g_in->keppai_visible >= 3 &&
        (wait == WAIT_PENCHAN || wait == WAIT_KANCHAN ||
         wait == WAIT_TANKI)) {
        cand_add(&c, "欠牌和", 1);
    }
    cand_add_customs(&c, CUSTOM_FORM_NORMAL, groups, pair_tile, wait);
    cand_finish(&c);
}

/* 分解の列挙: 雀頭を決めてから残りを面子に分ける */
static Group g_groups[4];
static int g_group_n;      /* 副露ぶんを含む現在の面子数 */
static int g_pair_tile;

static void decompose_dfs(int counts[SIM_TILE_TYPES])
{
    int i;
    for (i = 0; i < SIM_TILE_TYPES; i++)
        if (counts[i] > 0) break;
    if (i == SIM_TILE_TYPES) {
        /* 和了牌が入る場所 (雀頭/各面子) ごとに解釈を評価する */
        int slot;
        if (g_pair_tile == g_in->win_tile)
            eval_normal(g_groups, g_pair_tile, -1);
        for (slot = 0; slot < 4; slot++) {
            const Group *gr = &g_groups[slot];
            int contains;
            if (gr->from_meld) continue;
            if (gr->is_shuntsu)
                contains = g_in->win_tile >= gr->tile &&
                           g_in->win_tile <= gr->tile + 2 &&
                           tile_suit(g_in->win_tile) == tile_suit(gr->tile);
            else
                contains = gr->tile == g_in->win_tile;
            if (contains) eval_normal(g_groups, g_pair_tile, slot);
        }
        return;
    }
    if (g_group_n >= 4) return;
    /* 刻子 */
    if (counts[i] >= 3) {
        counts[i] -= 3;
        g_groups[g_group_n].is_shuntsu = 0;
        g_groups[g_group_n].tile = i;
        g_groups[g_group_n].is_kan = 0;
        g_groups[g_group_n].open = 0;
        g_groups[g_group_n].from_meld = 0;
        g_group_n++;
        decompose_dfs(counts);
        g_group_n--;
        counts[i] += 3;
    }
    /* 順子 */
    if (i < 27 && tile_rank(i) <= 6 && counts[i + 1] > 0 && counts[i + 2] > 0) {
        counts[i]--; counts[i + 1]--; counts[i + 2]--;
        g_groups[g_group_n].is_shuntsu = 1;
        g_groups[g_group_n].tile = i;
        g_groups[g_group_n].is_kan = 0;
        g_groups[g_group_n].open = 0;
        g_groups[g_group_n].from_meld = 0;
        g_group_n++;
        decompose_dfs(counts);
        g_group_n--;
        counts[i]++; counts[i + 1]++; counts[i + 2]++;
    }
}

/* ---------- 七対子 ---------- */
static void eval_chiitoi(void)
{
    Cand c;
    int t, pairs = 0;
    if (!g_menzen || g_in->meld_count > 0) return;
    for (t = 0; t < SIM_TILE_TYPES; t++) {
        if (g_all[t] == 2) pairs++;
        else if (g_all[t] != 0) return;
    }
    if (pairs != 7) return;
    memset(&c, 0, sizeof(c));
    c.fu = 25;
    cand_add_situational(&c);
    cand_add(&c, "七対子", 2);
    if (all_simple()) cand_add(&c, "断ヤオ", 1);
    if (all_yaochu()) cand_add(&c, "混老頭", 2);
    if (local_on(MJ_LOCAL_UUMENCHII) && is_uumenchii())
        cand_add(&c, "五門斉", 2);
    /* 三元七対子/四喜七対子: 七対子に+1翻。両方揃う形 (字牌7種全部)
     * では複合せず字一色/大七星になる */
    {
        int sangen = g_all[31] == 2 && g_all[32] == 2 && g_all[33] == 2;
        int suushi = g_all[27] == 2 && g_all[28] == 2 &&
                     g_all[29] == 2 && g_all[30] == 2;
        if (!(sangen && suushi)) {
            if (sangen && local_on(MJ_LOCAL_SANGEN_CHIITOI))
                cand_add(&c, "三元七対子", 1);
            if (suushi && local_on(MJ_LOCAL_SUUSHI_CHIITOI))
                cand_add(&c, "四喜七対子", 1);
        }
    }
    /* 大七星: 字牌7種全部の七対子。ダブル役満として数え、
       字一色とは重ねない (合計ダブル役満) */
    {
        int daishichisei = 0;
        if (local_on(MJ_LOCAL_DAISHICHISEI)) {
            daishichisei = 1;
            for (t = 27; t < SIM_TILE_TYPES; t++)
                if (g_all[t] != 2) daishichisei = 0;
        }
        if (daishichisei) {
            cand_add_yakuman(&c, "大七星", 2);
        } else {
            cand_add_suit_yaku(&c);
        }
    }
    /* 大車輪系: 1色の2-8が全部対子 (色ごとの役が有効な時だけ) */
    if (g_in->local_yaku_mask & (MJ_LOCAL_DAISHARIN |
            MJ_LOCAL_DAICHIKURIN | MJ_LOCAL_DAISUURIN)) {
      if (suit_composition() == 2) {
        int s, r;
        static const char *names[3] = { "大数隣", "大車輪", "大竹林" };
        static const MjLocalMask bits[3] = {
            MJ_LOCAL_DAISUURIN, MJ_LOCAL_DAISHARIN, MJ_LOCAL_DAICHIKURIN
        };
        for (s = 0; s < 3; s++) {
            int ok = 1;
            for (r = 1; r <= 7; r++)
                if (g_all[s * 9 + r] != 2) ok = 0;
            if (ok && local_on(bits[s]))
                cand_add_yakuman(&c, names[s], 1);
        }
      }
    }
    cand_add_common_shape(&c);
    cand_add_ryuu(&c, -1);
    /* 欠牌和 (七対子の待ちは単騎扱い) */
    if (local_on(MJ_LOCAL_KEPPAIHOU) && g_in->keppai_visible >= 3)
        cand_add(&c, "欠牌和", 1);
    cand_add_customs(&c, CUSTOM_FORM_CHIITOI, NULL, -1, WAIT_TANKI);
    cand_finish(&c);
}

/* ---------- 国士無双 ---------- */
static void eval_kokushi(void)
{
    static const int yaochu[13] = {
        0, 8, 9, 17, 18, 26, 27, 28, 29, 30, 31, 32, 33
    };
    Cand c;
    int i, pair = 0;
    if (!g_menzen || g_in->meld_count > 0) return;
    for (i = 0; i < 13; i++) {
        if (g_all[yaochu[i]] == 0) return;
        if (g_all[yaochu[i]] == 2) pair++;
        else if (g_all[yaochu[i]] != 1) return;
    }
    if (pair != 1) return;
    /* ヤオチュー以外が混ざっていないこと (合計14枚なので自動で満たす) */
    memset(&c, 0, sizeof(c));
    c.fu = 40;
    cand_add_situational(&c);
    if (local_on(MJ_LOCAL_UUMENCHII) && is_uumenchii())
        cand_add(&c, "五門斉", 2);
    /* 13面待ち: 和了牌を除いても13種全部ある */
    if (g_all[g_in->win_tile] == 2)
        cand_add_yakuman(&c, "国士無双十三面待ち", 2);
    else
        cand_add_yakuman(&c, "国士無双", 1);
    {
        int pair_tile = -1, k;
        for (k = 0; k < 13; k++)
            if (g_all[yaochu[k]] == 2) pair_tile = yaochu[k];
        cand_add_customs(&c, CUSTOM_FORM_KOKUSHI, NULL, pair_tile,
                         WAIT_TANKI);
    }
    cand_finish(&c);
}

/*
 * ---------- 特殊形 (面子分解に乗らない形) ----------
 * 十三不塔・十三無靠・七星無靠・南北戦争。いずれも門前・副露なし
 * (配牌形/特殊形のため暗槓も不可)。符は国士無双と同じ40符とする
 * (役満では通常点数に効かない)。
 * 複数の特殊形に当てはまる手 (七星無靠は十三無靠でもある等) は
 * 候補を分けて高点法で選ぶので、上位役が優先される。
 */
/* 搭子 (同色で数字差1・2の2種) が一切ないか */
static int no_taatsu(void)
{
    int a, b;
    for (a = 0; a < 27; a++) {
        if (g_all[a] == 0) continue;
        for (b = a + 1; b < 27; b++) {
            if (g_all[b] == 0) continue;
            if (tile_suit(a) == tile_suit(b) &&
                tile_rank(b) - tile_rank(a) <= 2)
                return 0;
        }
    }
    return 1;
}

static void eval_special(void)
{
    int t, distinct = 0, pairs = 0, singles = 0;
    int suited_distinct = 0, suited_tiles = 0, honors_single = 0;
    int shisanputa, shisanwukao, shichisei, nanboku = 0;
    int i;
    struct {
        MjLocalMask bit;
        const char *name;
        int yakuman_mult;   /* 0なら一般役 */
        int han;
        int match;
    } forms[4];

    if (g_in->meld_count > 0) return;
    for (t = 0; t < SIM_TILE_TYPES; t++) {
        if (g_all[t] > 0) distinct++;
        if (g_all[t] == 2) pairs++;
        if (g_all[t] == 1) singles++;
        if (t < 27 && g_all[t] > 0) suited_distinct++;
        if (t < 27) suited_tiles += g_all[t];
        if (t >= 27 && g_all[t] == 1) honors_single++;
    }
    shisanputa = pairs == 1 && singles == 12 && no_taatsu();
    shisanwukao = distinct == 14 && singles == 14 && no_taatsu();
    /* 七星無靠: 字牌7種各1枚 + 数牌7種各1枚で搭子なし */
    shichisei = honors_single == 7 && suited_distinct == 7 &&
                suited_tiles == 7 && no_taatsu();
    /* 南北戦争: 南3・北3 + 同色数牌 1x3・8x2・6x2・5x1 (1861/1865) */
    if (g_all[28] == 3 && g_all[30] == 3) {
        int s, r, ok_suits = 0;
        for (s = 0; s < 3; s++) {
            int ok = g_all[s * 9 + 0] == 3 && g_all[s * 9 + 4] == 1 &&
                     g_all[s * 9 + 5] == 2 && g_all[s * 9 + 7] == 2;
            for (r = 0; r < 9; r++)
                if (r != 0 && r != 4 && r != 5 && r != 7 &&
                    g_all[s * 9 + r] != 0)
                    ok = 0;
            if (ok) ok_suits++;
        }
        /* 他の字牌・他色が混ざっていないこと (合計14枚で自動) */
        nanboku = ok_suits == 1;
    }

    forms[0].bit = MJ_LOCAL_SHISANPUTA;
    forms[0].name = "十三不塔";
    forms[0].yakuman_mult = 1; forms[0].han = 0;
    forms[0].match = shisanputa;
    forms[1].bit = MJ_LOCAL_SHISANWUKAO;
    forms[1].name = "十三無靠";
    forms[1].yakuman_mult = 1; forms[1].han = 0;
    forms[1].match = shisanwukao;
    forms[2].bit = MJ_LOCAL_SHICHISEI_WUKAO;
    forms[2].name = "七星無靠";
    forms[2].yakuman_mult = 0; forms[2].han = 5;
    forms[2].match = shichisei;
    forms[3].bit = MJ_LOCAL_NANBOKU_SENSOU;
    forms[3].name = "南北戦争";
    forms[3].yakuman_mult = 1; forms[3].han = 0;
    forms[3].match = nanboku;

    for (i = 0; i < 4; i++) {
        Cand c;
        if (!forms[i].match || !local_on(forms[i].bit)) continue;
        memset(&c, 0, sizeof(c));
        c.fu = 40;
        cand_add_situational(&c);
        if (forms[i].yakuman_mult > 0)
            cand_add_yakuman(&c, forms[i].name, forms[i].yakuman_mult);
        else
            cand_add(&c, forms[i].name, forms[i].han);
        if (aka_sanshoku_ok()) cand_add(&c, "赤ドラ三色", 2);
        {
            int pair_tile = -1, tt;
            for (tt = 0; tt < SIM_TILE_TYPES; tt++)
                if (g_all[tt] == 2) pair_tile = tt;
            /* 特殊形は form=-1 (FORM 条件とは一致しない) */
            cand_add_customs(&c, -1, NULL, pair_tile, WAIT_TANKI);
        }
        cand_finish(&c);
    }
}

/* ---------- 本体 ---------- */
SimStatus sim_evaluate(const SimInput *in, SimResult *out)
{
    int i, concealed_n = 0, shape_n;
    int counts[SIM_TILE_TYPES];
    int max_copies;

    if (!out) return SIM_INVALID;
    memset(out, 0, sizeof(*out));
    out->limit_name = "";
    if (!in) { out->status = SIM_INVALID; return out->status; }
    g_in = in;
    g_custom_count = in->custom_count;
    if (!in->custom || g_custom_count < 0) g_custom_count = 0;
    if (g_custom_count > CUSTOM_YAKU_MAX)
        g_custom_count = CUSTOM_YAKU_MAX;
    {
        int ci;
        for (ci = 0; ci < g_custom_count; ci++)
            g_custom_ok[ci] = in->custom[ci].enabled &&
                              custom_yaku_valid(&in->custom[ci]);
    }

    if (in->meld_count < 0 || in->meld_count > SIM_MAX_MELDS ||
        in->win_tile < -1 || in->win_tile >= SIM_TILE_TYPES ||
        in->dora_ind_count < 0 || in->dora_ind_count > SIM_MAX_DORA_IND ||
        in->ura_ind_count < 0 || in->ura_ind_count > SIM_MAX_DORA_IND ||
        in->round_wind < 0 || in->round_wind > 3 ||
        in->seat_wind < 0 || in->seat_wind > 3 ||
        in->riichi < 0 || in->riichi > 2 ||
        in->aka_count < 0 || in->aka_count > 6 ||
        in->extra_dora_count < 0 || in->extra_dora_count > 8 ||
        in->consecutive_kan < 0 || in->consecutive_kan > 16 ||
        in->win_streak < 0 || in->win_streak > 9999 ||
        in->keppai_visible < -1 || in->keppai_visible > 4 ||
        in->aka_suits_mask < 0 || in->aka_suits_mask > 7 ||
        in->honba < 0 || in->honba > 999 ||
        in->kyotaku < 0 || in->kyotaku > 999) {
        out->status = SIM_INVALID;
        return out->status;
    }

    /* 同種の最大枚数。通常4枚、各種枚数指定の対局では3..16枚 */
    max_copies = in->max_copies;
    if (max_copies <= 0) max_copies = 4;
    if (max_copies > MJ_COPIES_MAX) max_copies = MJ_COPIES_MAX;
    memset(g_all, 0, sizeof(g_all));
    for (i = 0; i < SIM_TILE_TYPES; i++) {
        /* 加算前に上限を確認する (巨大値での concealed_n 溢れ防止) */
        if (in->concealed[i] < 0 || in->concealed[i] > max_copies) {
            out->status = SIM_INVALID; return out->status;
        }
        concealed_n += in->concealed[i];
        g_all[i] = in->concealed[i];
    }
    g_menzen = 1;
    g_open_melds = 0;
    g_group_n = 0;
    for (i = 0; i < in->meld_count; i++) {
        const SimMeld *m = &in->melds[i];
        Group *gr = &g_groups[g_group_n];
        if (m->tile < 0 || m->tile >= SIM_TILE_TYPES) {
            out->status = SIM_INVALID; return out->status;
        }
        gr->from_meld = 1;
        gr->tile = m->tile;
        switch (m->kind) {
        case SIM_MELD_CHI:
            if (m->tile >= 27 || tile_rank(m->tile) > 6) {
                out->status = SIM_INVALID; return out->status;
            }
            gr->is_shuntsu = 1; gr->is_kan = 0; gr->open = 1;
            g_all[m->tile]++; g_all[m->tile + 1]++; g_all[m->tile + 2]++;
            g_menzen = 0; g_open_melds++;
            break;
        case SIM_MELD_PON:
            gr->is_shuntsu = 0; gr->is_kan = 0; gr->open = 1;
            g_all[m->tile] += 3;
            g_menzen = 0; g_open_melds++;
            break;
        case SIM_MELD_KAN_OPEN:
            gr->is_shuntsu = 0; gr->is_kan = 1; gr->open = 1;
            g_all[m->tile] += 4;
            g_menzen = 0; g_open_melds++;
            break;
        case SIM_MELD_KAN_CLOSED:
            gr->is_shuntsu = 0; gr->is_kan = 1; gr->open = 0;
            g_all[m->tile] += 4;
            break;
        default:
            out->status = SIM_INVALID; return out->status;
        }
        g_group_n++;
    }
    if (in->win_tile >= 0) g_all[in->win_tile]++;

    for (i = 0; i < SIM_TILE_TYPES; i++)
        if (g_all[i] > max_copies) { out->status = SIM_INVALID; return out->status; }

    /* ドラ表示・裏ドラ表示も物理牌: 手牌等と通算して同種 max_copies まで */
    {
        int ind_count[SIM_TILE_TYPES];
        memset(ind_count, 0, sizeof(ind_count));
        for (i = 0; i < in->dora_ind_count; i++) {
            if (in->dora_ind[i] < 0 || in->dora_ind[i] >= SIM_TILE_TYPES) {
                out->status = SIM_INVALID; return out->status;
            }
            ind_count[in->dora_ind[i]]++;
        }
        for (i = 0; i < in->ura_ind_count; i++) {
            if (in->ura_ind[i] < 0 || in->ura_ind[i] >= SIM_TILE_TYPES) {
                out->status = SIM_INVALID; return out->status;
            }
            ind_count[in->ura_ind[i]]++;
        }
        /* 対局ではドラ表示は別デッキから抽選するので、手牌と
           通算して上限を超えても不正ではない (超えると和了判定が
           落ちて、フリテン嶺上ツモ等で上がれなくなる) */
        if (!in->indicators_separate_deck)
            for (i = 0; i < SIM_TILE_TYPES; i++)
                if (g_all[i] + ind_count[i] > max_copies) {
                    out->status = SIM_INVALID; return out->status;
                }
    }

    out->is_menzen = g_menzen;
    shape_n = concealed_n + 3 * in->meld_count + (in->win_tile >= 0 ? 1 : 0);
    if (shape_n > 14) { out->status = SIM_INVALID; return out->status; }
    if (shape_n < 14 || in->win_tile < 0) {
        out->status = SIM_NOT_WIN;
        return out->status;
    }

    /* ドラ・裏ドラ・赤ドラ */
    g_dora = 0;
    for (i = 0; i < in->dora_ind_count; i++) {
        int d = sim_dora_from_indicator(in->dora_ind[i]);
        if (d >= 0) g_dora += g_all[d];
    }
    g_ura = 0;
    /* 天和/地和ではリーチが成立しないので裏ドラも数えない */
    if (g_menzen && in->riichi && !sim_first_draw(in, g_menzen)) {
        for (i = 0; i < in->ura_ind_count; i++) {
            int d = sim_dora_from_indicator(in->ura_ind[i]);
            if (d >= 0) g_ura += g_all[d];
        }
    }
    g_dora += in->extra_dora_count > 0 ? in->extra_dora_count : 0;
    g_aka = in->aka_count > 0 ? in->aka_count : 0;
    out->dora_count = g_dora;
    out->ura_count = g_ura;
    out->aka_count = g_aka;

    g_have_best = 0;
    memset(&g_best, 0, sizeof(g_best));

    /* 通常形: 雀頭候補ごとに分解 */
    for (i = 0; i < SIM_TILE_TYPES; i++) counts[i] = in->concealed[i];
    counts[in->win_tile]++;
    {
        int pair, meld_groups = g_group_n;
        for (pair = 0; pair < SIM_TILE_TYPES; pair++) {
            if (counts[pair] < 2) continue;
            counts[pair] -= 2;
            g_pair_tile = pair;
            g_group_n = meld_groups;
            decompose_dfs(counts);
            counts[pair] += 2;
        }
    }
    eval_chiitoi();
    eval_kokushi();
    eval_special();

    if (!g_have_best) {
        out->status = SIM_NOT_WIN;
        return out->status;
    }

    out->fu = g_best.fu;
    out->yaku_count = g_best.yaku_count;
    memcpy(out->yaku, g_best.yaku, sizeof(out->yaku));
    out->yakuman_count = g_best.yakuman_count;
    out->custom_mask = g_best.custom_mask;
    out->custom_han = g_best.custom_han;

    if (g_best.yakuman_count > 0) {
        out->han = 13 * g_best.yakuman_count;
    } else if (g_best.positive_han == 0) {
        /* 正の役なし (マイナス自作役・ドラだけでは和了できない)。
           青天井翻は役一覧+ドラの合計のまま返す */
        out->status = SIM_NO_YAKU;
        out->han = 0;
        out->aotenjou_han = g_best_aotenjou_han;
        return out->status;
    } else {
        out->han = g_best.general_han + g_dora + g_ura + g_aka;
        if (out->han < 1) {
            /* 合計1翻未満: 役なし。青天井翻は役一覧+ドラの
             * 合計のまま返す (一覧と合計を一致させる) */
            out->status = SIM_NO_YAKU;
            out->han = 0;
            out->aotenjou_han = g_best_aotenjou_han;
            return out->status;
        }
        if (out->han >= 13) {
            out->yakuman_count = 1;
            out->kazoe = 1;
        }
    }
    out->aotenjou_han = g_best_aotenjou_han;

    compute_points(out->han, out->fu, out->yakuman_count, in, 0,
                   &out->normal);
    compute_points(out->aotenjou_han, out->fu, 0, in, 1, &out->aotenjou);

    if (out->kazoe) out->limit_name = "数え役満";
    else if (out->yakuman_count == 1) out->limit_name = "役満";
    else if (out->yakuman_count == 2) out->limit_name = "ダブル役満";
    else if (out->yakuman_count >= 3) out->limit_name = "複合役満";
    else if (out->han >= 11) out->limit_name = "三倍満";
    else if (out->han >= 8) out->limit_name = "倍満";
    else if (out->han >= 6) out->limit_name = "跳満";
    else if (out->han >= 5 ||
             (out->han == 4 && out->fu >= 40) ||
             (out->han == 3 && out->fu >= 70))
        out->limit_name = "満貫";

    out->status = SIM_OK;
    return out->status;
}
