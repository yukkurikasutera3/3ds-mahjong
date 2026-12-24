/*
 * nanikiru.h - 何切る (1人モード) の問題生成・判定
 *
 * 牌は現行対局と同じ清一色36枚 (1色9種×4枚、色は表示と
 * 緑一色の可能性評価だけに使う)。
 *
 * 問題候補は固定リストではなく生成方式で大量に作る。
 * 生成戦略は複数系統 (完全ランダム / 和了形からの変形 /
 * 聴牌形+ツモ / 面子・搭子・対子の断片組み立て / 七対子寄り /
 * 断ヤオ・一気通貫・九蓮寄り / 刻子寄り / ドラ・赤ドラ絡み 等) を
 * 乱数で切り替え、全ての切りを評価して難易度条件に合うものだけを
 * 出題する。組み合わせは実質無限で、同じ問題が繰り返し出ることは
 * ほぼ無い (テストで数千問生成して重複率を確認する)。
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
 * 判定は既存 core のシャンテン計算とアシスト評価を共用する。
 */
#ifndef MJ_NANIKIRU_H
#define MJ_NANIKIRU_H

#include "mahjong.h"
#include "assist.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MJ_NANIKIRU_EASY = 0,   /* 初級 */
    MJ_NANIKIRU_NORMAL = 1, /* 中級 */
    MJ_NANIKIRU_HARD = 2    /* 上級 */
} MjNanikiruDifficulty;

#define MJ_NANIKIRU_QUESTIONS 10   /* 1セットの問題数 */
#define MJ_NANIKIRU_STRATEGIES 10  /* 生成戦略の系統数 */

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

typedef struct {
    int difficulty;             /* MjNanikiruDifficulty */
    int suit;                   /* MjSuit */
    int counts[MJ_RANKS];       /* 手牌14枚 (ツモ牌を含む) */
    int drawn;                  /* ツモ牌の rank (表示で分離する) */
    int dora_indicator;         /* ドラ表示牌の rank */
    int dora_rank;              /* ドラ牌そのものの rank */
    int aka;                    /* 赤5が手牌にあるなら 1 (5のうち1枚) */
    int strategy;               /* 生成戦略の系統 (0..MJ_NANIKIRU_STRATEGIES-1) */

    /* 切りごとの評価 (手牌にある rank だけ valid=1) */
    int valid[MJ_RANKS];
    int shanten[MJ_RANKS];      /* 切った後のシャンテン */
    int ukeire_kinds[MJ_RANKS]; /* 受け入れの種類数 */
    int ukeire_tiles[MJ_RANKS]; /* 受け入れの残枚数合計 */
    int ukeire_mask[MJ_RANKS];  /* 受け入れ牌の rank ビット */
    int score[MJ_RANKS];        /* 高打点評価値 (アシスト共用) */
    int dora_held[MJ_RANKS];    /* 切った後に残るドラ枚数 */
    int aka_held[MJ_RANKS];     /* 切った後に残る赤ドラ枚数 */

    int best_shanten;           /* 最小シャンテン */
    int ukeire_best_mask;       /* 受け入れ最大の切り (同率全て) */
    int ukeire_best_rank;       /* その代表 (最小 rank) */
    int high_best_mask;         /* 高打点評価1位の切り (同率全て) */
    int high_best_rank;         /* その代表 */
    int correct_mask;           /* 正解の切り (難易度で軸が変わる) */
    int correct_rank;           /* その代表 */
    int gap;                    /* 正解と2位の受け入れ差 (枚)。
                                 * 2位がシャンテンで劣る場合は
                                 * 正解の受け入れ枚数そのもの */
} MjNanikiruQuestion;

/*
 * 手牌14枚を評価して問題データを埋める (生成の内部でも使う)。
 * counts は14枚で各種4枚以下、drawn/dora_indicator は 0..8。
 * 戻り値: 評価できたら 1。不正な入力は 0。
 * 難易度条件に合うかどうかは mj_nanikiru_fits で別に判定する。
 */
int mj_nanikiru_evaluate(const int counts[MJ_RANKS], int drawn,
                         int dora_indicator, int aka,
                         MjSuit suit, int difficulty,
                         MjNanikiruQuestion *out);

/* 問題が難易度条件に合うなら 1 (evaluate 済み前提) */
int mj_nanikiru_fits(const MjNanikiruQuestion *q);

/*
 * 問題を1問生成する。生成戦略を乱数で切り替えながら候補を大量に
 * 作り、難易度条件に合うものが出るまで繰り返す。
 * 戻り値: 成功 1 (実質常時成功する。試行上限到達時は条件を
 * 緩めた候補を返す)。
 */
int mj_nanikiru_generate(MjNanikiruRng *rng, int difficulty,
                         MjSuit suit, MjNanikiruQuestion *out);

/*
 * 解答を判定する。rank は切った牌。
 * grade_out に判定、points_out に得点 (ヒント使用時は
 * 初級以外で半分) を書く (どちらも NULL 可)。
 */
void mj_nanikiru_judge(const MjNanikiruQuestion *q, int rank,
                       int hint_used,
                       MjNanikiruGrade *grade_out, int *points_out);

/* 受け入れ牌 rank の残り枚数 (手牌14枚とドラ表示牌を除く) */
int mj_nanikiru_remaining(const MjNanikiruQuestion *q, int rank);

/*
 * 切り比べの並び順を作る。order に valid な rank を
 * 「正解の軸で良い順」に並べて件数を返す (最大9件)。
 * 初級・中級はシャンテン→受け入れ、上級は高打点評価順。
 */
int mj_nanikiru_ranking(const MjNanikiruQuestion *q, int order[MJ_RANKS]);

#ifdef __cplusplus
}
#endif

#endif /* MJ_NANIKIRU_H */
