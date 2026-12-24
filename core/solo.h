/*
 * solo.h - 1人モード新練習 (点数申告 / 危険牌あて / 役あて)
 *
 * 問題は生成方式で大量に作る (固定リストではない)。牌番号は
 * 全34種共通 (simscore.h と同じ)。各練習とも全10問1000点満点で、
 * 正解100点 / 惜しい50点 / 不正解0点。ヒントは初級のみ減点なし。
 */
#ifndef MJ_SOLO_H
#define MJ_SOLO_H

#include <stdint.h>
#include "simscore.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MJ_SOLO_QUESTIONS 10
#define MJ_SOLO_CHOICES 4
#define MJ_SOLO_YAKU_CHIPS 12
#define MJ_SOLO_MAX_RIVER 15
#define MJ_SOLO_MAX_HAND 13

typedef enum {
    MJ_SOLO_SCORE = 0,   /* 点数申告 */
    MJ_SOLO_DANGER = 1,  /* 危険牌あて */
    MJ_SOLO_YAKU = 2     /* 役あて */
} MjSoloKind;

typedef enum {
    MJ_SOLO_EASY = 0,
    MJ_SOLO_NORMAL = 1,
    MJ_SOLO_HARD = 2
} MjSoloDifficulty;

typedef enum {
    MJ_SOLO_WRONG = 0,
    MJ_SOLO_CLOSE = 1,
    MJ_SOLO_CORRECT = 2
} MjSoloGrade;

typedef struct {
    uint32_t state;
} MjSoloRng;

void mj_solo_rng_seed(MjSoloRng *rng, uint32_t seed);
uint32_t mj_solo_rng_next(MjSoloRng *rng);

/* ---- 点数申告 / 役あて 共通の和了形 ---- */
typedef struct {
    int difficulty;
    int counts[SIM_TILE_TYPES]; /* 門前部分 (和了牌を含まない) */
    SimMeld melds[SIM_MAX_MELDS];
    int meld_count;
    int win_tile;
    int aka_count;
    int dora_ind[SIM_MAX_DORA_IND];
    int dora_ind_count;
    int ura_ind[SIM_MAX_DORA_IND];
    int ura_ind_count;
    int is_dealer;
    int is_tsumo;
    int round_wind;  /* 0=東 1=南 */
    int seat_wind;   /* 0..3 */
    int riichi;      /* 0/1 */
    int ippatsu;
    SimResult result;
} MjSoloWinQuestion;

/* 点数申告: 初級=翻数4択 / 中級=点数4択 / 上級=符と翻の組4択。
 * choices の値は難易度で意味が変わる (翻 / 点数 / 符*100+翻)。 */
typedef struct {
    MjSoloWinQuestion win;
    int choices[MJ_SOLO_CHOICES];
    int correct_choice;  /* choices の添字 */
} MjSoloScoreQuestion;

int mj_solo_score_generate(MjSoloRng *rng, int difficulty,
                           MjSoloScoreQuestion *out);
void mj_solo_score_judge(const MjSoloScoreQuestion *q, int choice,
                         int hint_used,
                         MjSoloGrade *grade_out, int *points_out);

/* ---- 役あて ---- */
typedef struct {
    MjSoloWinQuestion win;
    const char *chips[MJ_SOLO_YAKU_CHIPS]; /* 候補の役名 */
    uint32_t correct_mask;                 /* 正解チップのビット */
    int correct_count;
} MjSoloYakuQuestion;

int mj_solo_yaku_generate(MjSoloRng *rng, int difficulty,
                          MjSoloYakuQuestion *out);
/* 完全一致100点 / 違い1つだけ50点 / それ以外0点 */
void mj_solo_yaku_judge(const MjSoloYakuQuestion *q, uint32_t answer_mask,
                        int hint_used,
                        MjSoloGrade *grade_out, int *points_out);

/* ---- 危険牌あて ---- */
/* 安全な理由の分類 (解説表示用) */
typedef enum {
    MJ_SOLO_SAFE_GENBUTSU = 0, /* 現物 */
    MJ_SOLO_SAFE_HONOR = 1,    /* 字牌 */
    MJ_SOLO_SAFE_SUJI = 2,     /* 筋 */
    MJ_SOLO_SAFE_KABE = 3,     /* 壁 */
    MJ_SOLO_SAFE_TERMINAL = 4, /* 端牌 */
    MJ_SOLO_SAFE_NONE = 5      /* 無筋 */
} MjSoloSafeReason;

typedef struct {
    int difficulty;
    int river[MJ_SOLO_MAX_RIVER]; /* 相手の河 (宣言牌は横向き位置) */
    int river_count;
    int riichi_index;             /* リーチ宣言牌の位置 */
    int hand[MJ_SOLO_MAX_HAND];   /* 自分の手牌13枚 (理牌済み) */
    int choices[MJ_SOLO_CHOICES]; /* 候補牌 (手牌の中の牌) */
    int danger[MJ_SOLO_CHOICES];  /* 候補ごとの危険度 (小さいほど安全) */
    int reason[MJ_SOLO_CHOICES];  /* MjSoloSafeReason */
    int correct_choice;           /* 最も安全な候補の添字 */
} MjSoloDangerQuestion;

/*
 * 牌の危険度。river は相手の河、visible は河+自分の手牌など
 * 見えている枚数。値が小さいほど安全。reason_out は NULL 可。
 */
int mj_solo_danger_score(int tile, const int *river, int river_count,
                         const int visible[SIM_TILE_TYPES],
                         int *reason_out);

int mj_solo_danger_generate(MjSoloRng *rng, int difficulty,
                            MjSoloDangerQuestion *out);
/* 最も安全なら100点 / 2番目に安全なら50点 / それ以外0点 */
void mj_solo_danger_judge(const MjSoloDangerQuestion *q, int choice,
                          int hint_used,
                          MjSoloGrade *grade_out, int *points_out);

#ifdef __cplusplus
}
#endif

#endif /* MJ_SOLO_H */
