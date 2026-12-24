/*
 * nanikiru.h - 何切る (1人モード) の問題生成・判定
 *
 * 牌の種類 (mode):
 *   初級       : 通常34種 (萬筒索1-9 + 字牌)。清一色は初級には
 *                重すぎるため (2026-12-24 本人指示)。
 *   中級・上級 : 現行対局と同じ清一色36枚 (1色9種×4枚)。
 *   三麻版     : 雀魂三麻式。萬子は1・9のみ (2-8は無い)、
 *                筒子・索子・字牌は通常どおり。北は抜きドラで、
 *                既に抜いた北の枚数 (kita_count) を問題に含める。
 *                赤5は筒・索のみ。チーなしは門前問題には影響しない。
 * 三麻版は難易度 (初級/中級/上級) と組み合わせて使う。
 *
 * 牌番号は34種共通: 0-8 萬1-9 / 9-17 筒1-9 / 18-26 索1-9 /
 * 27 東 28 南 29 西 30 北 31 白 32 發 33 中 (simscore と同じ)。
 * 清一色では suit の色の9種だけを使う。
 *
 * 問題候補は固定リストではなく生成方式で大量に作る。
 * 生成戦略は複数系統を乱数で切り替え、全ての切りを評価して
 * 難易度条件に合うものだけを出題する。
 *
 * 難易度:
 *   初級: 切った後が聴牌〜1シャンテン、正解と2位の差が大きい。
 *         ヒントは減点なし。
 *   中級: 切った後が1〜2シャンテン、正解と2位の差が小さい。
 *         ヒントは得点半分。
 *   上級: 受け入れ最大の切りと高打点評価 (ドラ・赤ドラ保持、
 *         狙える役) の切りが食い違う問題。正解は高打点側で、
 *         受け入れ最大の切りは「惜しい」。ヒントは得点半分。
 *
 * シャンテンは core/shanten34.c (通常形+七対子+国士無双)。
 * 清一色の高打点評価と狙える役はアシスト評価を共用する。
 */
#ifndef MJ_NANIKIRU_H
#define MJ_NANIKIRU_H

#include "mahjong.h"
#include "assist.h"
#include "shanten34.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MJ_NANIKIRU_EASY = 0,   /* 初級 */
    MJ_NANIKIRU_NORMAL = 1, /* 中級 */
    MJ_NANIKIRU_HARD = 2    /* 上級 */
} MjNanikiruDifficulty;

typedef enum {
    MJ_NANIKIRU_MODE_CHINITSU = 0, /* 清一色36枚 (中級・上級) */
    MJ_NANIKIRU_MODE_NORMAL = 1,   /* 通常34種 (初級) */
    MJ_NANIKIRU_MODE_SANMA = 2     /* 三麻 (萬子1・9のみ) */
} MjNanikiruMode;

#define MJ_NANIKIRU_QUESTIONS 10   /* 1セットの問題数 */
#define MJ_NANIKIRU_STRATEGIES 10  /* 生成戦略の系統数 */
#define MJ_NANIKIRU_TILES MJ_TILES34

/* 判定結果 */
typedef enum {
    MJ_NANIKIRU_WRONG = 0,  /* 不正解 0点 */
    MJ_NANIKIRU_CLOSE = 1,  /* 惜しい 50点 */
    MJ_NANIKIRU_CORRECT = 2 /* 正解 100点 */
} MjNanikiruGrade;

typedef struct {
    uint32_t state;
} MjNanikiruRng;

void mj_nanikiru_rng_seed(MjNanikiruRng *rng, uint32_t seed);
uint32_t mj_nanikiru_rng_next(MjNanikiruRng *rng);

/* mode でその牌が山にあるなら 1 (三麻の萬子2-8は 0) */
int mj_nanikiru_tile_allowed(int mode, int tile);

/* ドラ表示牌 -> ドラ牌。三麻の萬子は 1<->9 で循環する。
 * 字牌は風 (東->南->西->北->東) と三元 (白->發->中->白) で循環。 */
int mj_nanikiru_dora_from_indicator(int mode, int indicator);

typedef struct {
    int difficulty;             /* MjNanikiruDifficulty */
    int mode;                   /* MjNanikiruMode */
    int suit;                   /* MjSuit (清一色のみ意味を持つ) */
    int counts[MJ_NANIKIRU_TILES]; /* 手牌14枚 (ツモ牌を含む) */
    int drawn;                  /* ツモ牌 (表示で分離する) */
    int dora_indicator;         /* ドラ表示牌 */
    int dora_tile;              /* ドラ牌そのもの */
    int aka;                    /* 赤5が手牌にあるなら 1 */
    int aka_tile;               /* 赤5の牌 (無ければ -1) */
    int kita_count;             /* 三麻: 既に抜いた北の枚数 0..4 */
    int round_wind;             /* 場風 0=東..3=北 (役牌評価用) */
    int seat_wind;              /* 自風 0=東..3=北 */
    int strategy;               /* 生成戦略の系統 (0..9) */

    /* 切りごとの評価 (手牌にある牌だけ valid=1) */
    int valid[MJ_NANIKIRU_TILES];
    int shanten[MJ_NANIKIRU_TILES];      /* 切った後のシャンテン */
    int ukeire_kinds[MJ_NANIKIRU_TILES]; /* 受け入れの種類数 */
    int ukeire_tiles[MJ_NANIKIRU_TILES]; /* 受け入れの残枚数合計 */
    uint64_t ukeire_mask[MJ_NANIKIRU_TILES]; /* 受け入れ牌ビット */
    int score[MJ_NANIKIRU_TILES];        /* 高打点評価値 */
    int dora_held[MJ_NANIKIRU_TILES];    /* 切った後に残るドラ枚数 */
    int aka_held[MJ_NANIKIRU_TILES];     /* 切った後に残る赤ドラ枚数 */

    int best_shanten;           /* 最小シャンテン */
    uint64_t ukeire_best_mask;  /* 受け入れ最大の切り (同率全て) */
    int ukeire_best_rank;       /* その代表 (最小の牌番号) */
    uint64_t high_best_mask;    /* 高打点評価1位の切り (同率全て) */
    int high_best_rank;         /* その代表 */
    uint64_t correct_mask;      /* 正解の切り (難易度で軸が変わる) */
    int correct_rank;           /* その代表 */
    int gap;                    /* 正解と2位の受け入れ差 (枚)。
                                 * 2位がシャンテンで劣る場合は
                                 * 正解の受け入れ枚数そのもの */
    char aim[128];              /* 上級解説の狙える役 (通常/三麻のみ。
                                 * 清一色は空で UI がアシストから作る) */
} MjNanikiruQuestion;

/*
 * 手牌14枚を評価して問題データを埋める (生成の内部でも使う)。
 * counts は14枚で各種4枚以下、mode で許されない牌は含まないこと。
 * kita_count は三麻のみ (0..4、北は手牌に含めない前提で
 * 残り枚数から引く)。round_wind/seat_wind は 0..3。
 * 戻り値: 評価できたら 1。不正な入力は 0。
 */
int mj_nanikiru_evaluate_ex(const int counts[MJ_NANIKIRU_TILES],
                            int drawn, int dora_indicator, int aka_tile,
                            int mode, MjSuit suit, int difficulty,
                            int kita_count, int round_wind, int seat_wind,
                            MjNanikiruQuestion *out);

/*
 * 清一色36枚の旧形式評価 (counts は1色9種、drawn/dora_indicator は
 * rank 0..8、aka は赤5の有無)。テストと互換用。
 */
int mj_nanikiru_evaluate(const int counts[MJ_RANKS], int drawn,
                         int dora_indicator, int aka,
                         MjSuit suit, int difficulty,
                         MjNanikiruQuestion *out);

/* 問題が難易度条件に合うなら 1 (evaluate 済み前提) */
int mj_nanikiru_fits(const MjNanikiruQuestion *q);

/*
 * 問題を1問生成する。mode は MJ_NANIKIRU_MODE_*。
 * 1人モードでは難易度で mode が決まる (初級=通常34種、
 * 中級・上級=清一色) ため、呼び出し側は
 * mj_nanikiru_mode_for(difficulty, sanma) で決めるとよい。
 * 戻り値: 成功 1 (実質常時成功する。試行上限到達時は条件を
 * 緩めた候補を返す)。
 */
int mj_nanikiru_generate_ex(MjNanikiruRng *rng, int difficulty,
                            int mode, MjSuit suit,
                            MjNanikiruQuestion *out);

/* 旧形式生成 (清一色)。初級でも清一色になるので通常は使わない */
int mj_nanikiru_generate(MjNanikiruRng *rng, int difficulty,
                         MjSuit suit, MjNanikiruQuestion *out);

/* 難易度と三麻かどうかから mode を決める */
int mj_nanikiru_mode_for(int difficulty, int sanma);

/*
 * 解答を判定する。tile は切った牌。
 * grade_out に判定、points_out に得点 (ヒント使用時は
 * 初級以外で半分) を書く (どちらも NULL 可)。
 */
void mj_nanikiru_judge(const MjNanikiruQuestion *q, int tile,
                       int hint_used,
                       MjNanikiruGrade *grade_out, int *points_out);

/* 受け入れ牌の残り枚数 (手牌14枚・ドラ表示牌・抜いた北を除く) */
int mj_nanikiru_remaining(const MjNanikiruQuestion *q, int tile);

/*
 * 切り比べの並び順を作る。order に valid な牌を
 * 「正解の軸で良い順」に並べて件数を返す (最大14件)。
 * 初級・中級はシャンテン→受け入れ、上級は高打点評価順。
 */
int mj_nanikiru_ranking(const MjNanikiruQuestion *q,
                        int order[MJ_NANIKIRU_TILES]);

#ifdef __cplusplus
}
#endif

#endif /* MJ_NANIKIRU_H */
