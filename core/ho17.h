/*
 * ho17.h - 17歩 (C99, 3DS非依存)
 *
 * 2人 (プレイヤー vs CPU)。通常34種136枚を半分ずつ各34枚。
 * 13枚で満貫以上のテンパイを構築し、残り21枚から交互に17巡切る。
 * 1巡目に両者リーチ (棒なし・ダブルリーチにならない)。
 * ツモ・鳴き・カンなし。ロン見逃し／自分の待ち牌切りでフリテン。
 * 満貫縛りは切り上げ満貫。ドラ・一発・河底は翻数に含め、
 * 裏ドラは点数に含めるが満貫判定には含めない。
 * 場風東・両者西 (原作準拠)、点数は子ロン換算・供託/本場なし。
 * 牌番号は simscore / shanten34 と同じ 0..33。
 */
#ifndef MJ_HO17_H
#define MJ_HO17_H

#include "simscore.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HO17_POOL 34
#define HO17_HAND 13
#define HO17_CAND 21
#define HO17_STEPS 17

typedef struct { int tile; int red; } Ho17Tile;

typedef enum {
    HO17_BUILD = 0,   /* 手牌構築中 */
    HO17_DISCARD,     /* 捨て合い中 (turn の番) */
    HO17_RON_PROMPT,  /* プレイヤーがロンするか判断中 */
    HO17_DONE         /* 決着 (winner: 0/1=ロン, 2=流局) */
} Ho17Phase;

typedef struct {
    Ho17Tile pool[2][HO17_POOL];      /* 各自の34枚 (理牌済み) */
    int selected[2][HO17_POOL];       /* 構築で手牌に選んだか */
    Ho17Tile hand[2][HO17_HAND];      /* 固定手牌13枚 (開始後に確定) */
    Ho17Tile cand[2][HO17_CAND];      /* 捨て牌候補21枚 */
    int cand_used[2][HO17_CAND];
    Ho17Tile river[2][HO17_STEPS];
    int river_n[2];
    int dora_ind, ura_ind;
    int first;                        /* 先手 0=プレイヤー 1=CPU */
    int turn;                         /* 次に切る側 */
    int furiten[2];
    Ho17Phase phase;
    int winner;                       /* -1=未決着 0/1=ロン 2=流局 */
    Ho17Tile win_tile;
    SimResult win_result;             /* ロン時の役・点数 (裏ドラ込み) */
    int win_points;                   /* ロン総点数 */
    Ho17Tile last_discard;
    int last_discard_by;
    unsigned rng;
} Ho17;

/* 待ち1種の評価 (構築画面表示用) */
typedef struct {
    int tile;
    int han;          /* リーチ込み・裏ドラなしの翻 (役なしは0) */
    int fu;
    int points;       /* 子ロン点数 (裏ドラなし) */
    int mangan;       /* 満貫以上か (切り上げ満貫含む) */
    int remaining;    /* 見えていない枚数 (4-手牌内) */
} Ho17Wait;

/* 配牌する。first は先手 (0/1)。構築フェーズに入る。
 * プレイヤーの初期選択はおすすめ構築を入れておく。 */
void ho17_init(Ho17 *g, unsigned seed, int first);

/* おすすめ構築の進捗通知 (読み込み中表示用)。done/total は試行回数。
 * NULL で解除。ホストテストでは未設定のまま。 */
void ho17_set_progress_callback(void (*cb)(int done, int total));

/* 構築: プレイヤーの pool[idx] の選択を切り替える。
 * 13枚選択済みで追加しようとしたら何もしない。戻り値=選択枚数。 */
int ho17_toggle(Ho17 *g, int idx);
int ho17_selected_count(const Ho17 *g, int player);

/* おすすめ構築をプレイヤーの選択に入れる */
void ho17_recommend(Ho17 *g);

/* 構築を終えて捨て合い開始。選択が13枚でなければ 0 を返す。
 * CPU の手牌もここで構築する。 */
int ho17_start(Ho17 *g);

/* 手牌13枚の待ちを列挙する (リーチ前提・裏ドラなし)。
 * 戻り値=待ち種類数。テンパイでなければ0。 */
int ho17_waits(const Ho17Tile hand[HO17_HAND], int dora_ind,
               Ho17Wait out[34]);

/* 手牌13枚のシャンテン数 */
int ho17_shanten(const Ho17Tile hand[HO17_HAND]);

/* player が tile でロンできるか (フリテン・満貫縛り込み)。
 * できる場合 out (NULL可) に裏ドラ込みの結果、points に総点数。 */
int ho17_can_ron(const Ho17 *g, int player, Ho17Tile tile,
                 SimResult *out, int *points);

/* turn 側が候補 cand_idx を切る。
 * 戻り値: 0=続行 1=プレイヤーのロン判断待ち 2=決着 (CPUロン/流局) */
int ho17_discard(Ho17 *g, int cand_idx);

/* ロン判断: プレイヤーがロンする / 見逃す (フリテンになる) */
void ho17_player_ron(Ho17 *g);
void ho17_player_pass(Ho17 *g);

/* CPU が切る候補の添字を選ぶ (安全牌優先+危険度推定) */
int ho17_cpu_choose(const Ho17 *g);

#ifdef __cplusplus
}
#endif

#endif /* MJ_HO17_H */
