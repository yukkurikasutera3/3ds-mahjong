/*
 * replay.h - 対局リプレイ (牌譜) の記録・保存・読み込み
 *
 * 1手ごとの盤面スナップショットを並べる方式。イベント再生と違い、
 * 鳴き・カン・精算の再現漏れが起きない。1対局 (東風/半荘/エンドレス)
 * を1ファイルに保存する。エンドレス等で上限を超えたら古い手から
 * 捨てず、記録を打ち切って truncated=1 にする (終局側を残すより
 * 開始側の完全性を優先する)。
 *
 * 保存上限は UI 側で MJ_REPLAY_MAX_FILES 件。1件は数KB〜数十KBなので、
 * 128GB の SD でも余裕がある上限にしている。
 */
#ifndef MJ_REPLAY_H
#define MJ_REPLAY_H

#include "game.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MJ_REPLAY_MAX_STEPS 2048
#define MJ_REPLAY_MAX_FILES 1024
#define MJ_REPLAY_MAX_DISCARDS 72
#define MJ_REPLAY_LABEL_LEN 96

typedef struct {
    /* 盤面 */
    unsigned char hands[2][MJ_RANKS];
    unsigned char meld_kind[2][4];
    signed char meld_rank[2][4];
    unsigned char meld_count[2];
    unsigned char meld_added[2][4]; /* 加槓した副露なら1 */
    signed char discards[2][MJ_REPLAY_MAX_DISCARDS];
    unsigned char discard_count[2];
    signed char dora_indicators[MJG_MAX_DORA_INDICATORS];
    unsigned char dora_indicator_count;
    MjPoints scores[2];
    unsigned char riichi[2];
    unsigned char open_riichi[2];
    signed char dealer;
    short round_index;
    short honba;
    short kyoutaku;
    short wall_remaining;
    signed char turn;
    signed char phase;          /* MjgPhase */
    signed char drawn_tile;
    signed char last_discard;
    signed char last_discarder;
    signed char winner;         /* -1=なし/流局 */
    signed char win_tile;
    unsigned char win_by_tsumo;
    /* この手の説明と評価 (牌譜検討用) */
    char label[MJ_REPLAY_LABEL_LEN];
    signed char eval_match;     /* 自分の捨て牌: 1=推奨一致 0=不一致 -1=対象外 */
    signed char eval_recommended; /* 推奨切り rank (-1=なし) */
    signed char eval_actual;      /* 実際の切り rank (-1=なし) */
} MjReplayStep;

typedef struct {
    /* メタ情報 */
    long long timestamp;        /* time() の値 */
    int suit;                   /* MjSuit */
    int honors;
    int copies;
    int cpu_level;              /* MJG_CPU_* */
    int match_length;           /* MJG_LENGTH_* */
    int aotenjou;
    int rounds;                 /* 局数 */
    int wins[2];
    int ron_dealt;              /* 自分の放銃回数 */
    MjPoints final_scores[2];
    int truncated;              /* 上限で記録を打ち切った */
    int step_count;
    MjReplayStep steps[MJ_REPLAY_MAX_STEPS];
} MjReplay;

/* 記録開始 (メタを初期化する) */
void mj_replay_begin(MjReplay *r, const MjGame *g, long long timestamp);

/* 現在の盤面を1手として追加する。直前と同一盤面なら追加しない。
 * label はこの手の説明 (NULL 可)。戻り値は追加したら 1。
 * eval_* は呼び出し側が後から steps[step_count-1] へ書いてよい。 */
int mj_replay_snapshot(MjReplay *r, const MjGame *g, const char *label);

/* 終局時のメタ確定 (最終点・局数・勝敗は呼び出し側の集計を渡す) */
void mj_replay_finish(MjReplay *r, const MjGame *g, int rounds,
                      int wins0, int wins1, int ron_dealt);

/* 自分の捨て牌の推奨一致率 (対象が無ければ -1)。matched/total も返す */
int mj_replay_match_rate(const MjReplay *r, int *out_matched,
                         int *out_total);

/* テキスト形式で保存/読み込み。成功したら 1 */
int mj_replay_save(const MjReplay *r, const char *path);
int mj_replay_load(MjReplay *r, const char *path);

/* 一覧表示用の要約だけを読む (全手は読まない)。成功したら 1。
 * out の steps は未初期化のまま step_count だけ入る。 */
int mj_replay_load_summary(MjReplay *out, const char *path);

#ifdef __cplusplus
}
#endif

#endif /* MJ_REPLAY_H */
