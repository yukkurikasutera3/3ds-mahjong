/*
 * assist.h - アシスト (おすすめ切り / 狙いやすい役) 評価
 *
 * アシスト設定で「何を目指すか」を切り替える。
 *   標準   : シャンテン最小 -> 受け入れ残枚数最大 -> 孤立牌優先
 *   高打点 : 枚数 (受け入れ) に関係なく、高い手が狙いやすい切りを優先。
 *            その切りで残る役の可能性 x 翻の重み + ドラ/赤ドラ保持で
 *            評価する。シャンテンが最小より2以上悪化する切りは候補外、
 *            1悪化は減点した上でなお上回る場合だけ選ぶ。
 *
 * 役の可能性は手の形からのヒューリスティック (0..100)。
 * 清一色のように和了すれば必ず付く役は confirmed=1 (表示は ★)。
 */
#ifndef MJ_ASSIST_H
#define MJ_ASSIST_H

#include "mahjong.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MJ_ASSIST_STANDARD = 0, /* 標準 */
    MJ_ASSIST_HIGH = 1      /* 高打点 */
} MjAssistMode;

#define MJ_ASSIST_MAX_YAKU 10

typedef struct {
    unsigned yaku_bit;  /* MJ_YAKU_* の1つ */
    int han;            /* 狙える翻数 (役満=13、ダブル役満=26) */
    int possibility;    /* 可能性 0..100 */
    int confirmed;      /* 和了すれば必ず付くなら 1 (★表示) */
} MjAssistYaku;

typedef struct {
    int shanten;        /* 切った後のシャンテン */
    int ukeire_kinds;   /* 受け入れの種類数 */
    int ukeire_tiles;   /* 受け入れの残枚数合計 (見えている牌を除く) */
    int score;          /* 高打点評価値 */
    int dora_held;      /* 手牌+副露のドラ枚数 */
    int aka_held;       /* 赤ドラ保持枚数 */
    MjAssistYaku yaku[MJ_ASSIST_MAX_YAKU]; /* 可能性順 (確定が先) */
    int yaku_count;
} MjAssistEval;

/*
 * 切った後の13枚 (門前部分) を評価する。
 * counts13 は門前部分 (13-3*meld_count 枚)。melds は副露面子。
 * dora_ranks はドラ牌そのものの rank 配列 (表示牌ではない)。
 * aka_held は赤ドラ保持枚数 (手牌+副露)。
 * visible は見えている枚数 (受け入れ残枚数の計算用、NULL なら
 * 自分の手牌だけ見えているものとして数える)。
 */
void mj_assist_evaluate(const int counts13[MJ_RANKS],
                        const MjMeld melds[4], int meld_count,
                        MjSuit suit,
                        const int *dora_ranks, int dora_rank_count,
                        int aka_held,
                        const int visible[MJ_RANKS],
                        MjAssistEval *out);
/* max_copies は同種の最大枚数 (4 or 8、字牌各種8枚の対局用) */
void mj_assist_evaluate_ex(const int counts13[MJ_RANKS],
                           const MjMeld melds[4], int meld_count,
                           MjSuit suit,
                           const int *dora_ranks, int dora_rank_count,
                           int aka_held,
                           const int visible[MJ_RANKS],
                           int max_copies,
                           MjAssistEval *out);

/*
 * おすすめ切りを選ぶ。counts14 は門前部分 (14-3*meld_count 枚)。
 * aka_in_hand は手牌の赤5枚数 (5を切ると赤から切る扱いで
 * 1枚失う)。aka_in_meld は副露の赤5枚数。
 * forbidden_rank は食い替え禁止牌 (-1 なら無し)。
 * riichi_ok が非NULLなら 1 の牌だけ候補 (リーチ宣言選択中)。
 * 戻り値: 成功 1。out_rank に切る牌、out_eval にその評価 (任意)。
 */
int mj_assist_best_discard(const int counts14[MJ_RANKS],
                           const MjMeld melds[4], int meld_count,
                           MjSuit suit,
                           const int *dora_ranks, int dora_rank_count,
                           int aka_in_hand, int aka_in_meld,
                           int forbidden_rank,
                           const int riichi_ok[MJ_RANKS],
                           MjAssistMode mode,
                           const int visible[MJ_RANKS],
                           int *out_rank, MjAssistEval *out_eval);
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
                              int *out_rank, MjAssistEval *out_eval);

#ifdef __cplusplus
}
#endif

#endif /* MJ_ASSIST_H */
