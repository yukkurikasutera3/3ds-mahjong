/*
 * machiate.h - 待ち牌あて (1人モード) の問題生成・判定
 *
 * 聴牌した13枚相当 (副露ありは手牌+副露で13枚相当) を出題し、
 * 待ち牌を全て当てる。牌番号は34種共通 (shanten34.h と同じ)。
 *
 * 手牌タイプ:
 *   四麻: 通常34種。
 *   三麻: 雀魂三麻式。萬子は1・9のみ、北は抜きドラ
 *         (kita_count を表示し残り枚数から引く)。
 *         北は手牌・副露・待ちのどれにも出さない。
 *
 * 難易度:
 *   初級: 待ち1〜2種、門前のみ。ヒント減点なし。
 *   中級: 待ち3〜4種、門前のみ。ヒントで得点半分。
 *   上級: 待ち5種以上、または清一色・七対子・国士無双の
 *         特殊形。副露あり可。ヒントで得点半分。
 *
 * 判定: 完全一致100点 / 見落とし1種だけ・余分1種だけ50点 /
 *       それ以外0点。1セット10問1000点満点。
 */
#ifndef MJ_MACHIATE_H
#define MJ_MACHIATE_H

#include <stdint.h>
#include "shanten34.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MJ_MACHIATE_EASY = 0,
    MJ_MACHIATE_NORMAL = 1,
    MJ_MACHIATE_HARD = 2
} MjMachiateDifficulty;

typedef enum {
    MJ_MACHIATE_YONMA = 0,  /* 四麻 (通常34種) */
    MJ_MACHIATE_SANMA = 1   /* 三麻 (萬子1・9のみ、北抜き) */
} MjMachiateType;

typedef enum {
    MJ_MACHIATE_WRONG = 0,
    MJ_MACHIATE_CLOSE = 1,
    MJ_MACHIATE_CORRECT = 2
} MjMachiateGrade;

/* 副露の種類。横向き牌の位置は sideways_pos で持つ
 * (チーは左端0、ポン・明槓は真ん中1、暗槓は横向きなし-1で
 *  両端裏向き)。 */
typedef enum {
    MJ_MACHIATE_MELD_CHI = 0,
    MJ_MACHIATE_MELD_PON = 1,
    MJ_MACHIATE_MELD_KAN_OPEN = 2,
    MJ_MACHIATE_MELD_KAN_CLOSED = 3
} MjMachiateMeldKind;

#define MJ_MACHIATE_QUESTIONS 10
#define MJ_MACHIATE_MAX_MELDS 4

typedef struct {
    int kind;         /* MjMachiateMeldKind */
    int tile;         /* チーは順子の先頭、他はその牌 */
    int sideways_pos; /* 横向き牌の位置 (暗槓は -1) */
} MjMachiateMeld;

typedef struct {
    uint32_t state;
} MjMachiateRng;

void mj_machiate_rng_seed(MjMachiateRng *rng, uint32_t seed);
uint32_t mj_machiate_rng_next(MjMachiateRng *rng);

/* type でその牌が手牌・待ちに出てよいなら 1
 * (三麻の萬子2-8と北は 0) */
int mj_machiate_tile_allowed(int type, int tile);

typedef struct {
    int difficulty;             /* MjMachiateDifficulty */
    int type;                   /* MjMachiateType */
    int counts[MJ_TILES34];     /* 門前部分 (13-3*meld_count 枚) */
    MjMachiateMeld melds[MJ_MACHIATE_MAX_MELDS];
    int meld_count;             /* 副露数 0..4 */
    int kita_count;             /* 三麻: 抜いた北の枚数 0..4 */
    int strategy;               /* 生成戦略の系統 */

    uint64_t wait_mask;         /* 正解の待ち (牌ビット) */
    int wait_kinds;             /* 待ちの種類数 */
    int wait_tiles;             /* 待ちの残り枚数合計 */
    int remaining[MJ_TILES34];  /* 牌ごとの残り枚数 (見えている分を除く) */
    int is_chinitsu;            /* 清一色形 */
    int is_chiitoi;             /* 七対子聴牌形 */
    int is_kokushi;             /* 国士無双聴牌形 */
    int is_special;             /* 上記のいずれか */
} MjMachiateQuestion;

/*
 * 手牌+副露を評価して待ちを埋める。
 * counts は門前部分で 13-3*meld_count 枚、各種の見えている
 * 合計 (門前+副露+抜き北) は4枚以下、type で許されない牌は
 * 含まないこと。聴牌していなければ 0 を返す。
 */
int mj_machiate_evaluate(const int counts[MJ_TILES34],
                         const MjMachiateMeld *melds, int meld_count,
                         int type, int difficulty, int kita_count,
                         MjMachiateQuestion *out);

/* 問題が難易度条件に合うなら 1 (evaluate 済み前提) */
int mj_machiate_fits(const MjMachiateQuestion *q);

/*
 * 問題を1問生成する。生成方式で大量に候補を作り、難易度条件に
 * 合うものだけを返す。戻り値: 成功 1 (実質常時成功する)。
 */
int mj_machiate_generate(MjMachiateRng *rng, int difficulty, int type,
                         MjMachiateQuestion *out);

/*
 * 解答を判定する。answer_mask は選んだ牌のビット。
 * grade_out / points_out / miss_out / extra_out は NULL 可。
 * miss_out は見落とした種類数、extra_out は余分な種類数。
 */
void mj_machiate_judge(const MjMachiateQuestion *q, uint64_t answer_mask,
                       int hint_used,
                       MjMachiateGrade *grade_out, int *points_out,
                       int *miss_out, int *extra_out);

/* 副露1組の牌を out[4] に展開して枚数を返す (カンは4枚) */
int mj_machiate_meld_tiles(const MjMachiateMeld *meld, int out[4]);

#ifdef __cplusplus
}
#endif

#endif /* MJ_MACHIATE_H */
