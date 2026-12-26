/* multi.h - 3人・4人通常対局 (C99, 3DS非依存)
 * 牌番号は simscore と同じ 0..33。プレイヤー0が本人、1..がCPU。
 * 3人は萬子2..8を除く108枚、チーなし、北抜きドラ、ツモ損。
 * 4人は136枚。複数ロンは全員和了、供託は放銃者の下家側から
 * 最も近い和了者へ渡す。 */
#ifndef MJ_MULTI_H
#define MJ_MULTI_H

#include "simscore.h"
#include "shanten34.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MJM_MAX_PLAYERS 4
#define MJM_MAX_DISCARDS 40
#define MJM_WALL_MAX 136

enum {
    MJM_PHASE_DISCARD = 0,
    MJM_PHASE_CALL = 1,   /* 本人のロン/鳴き判断待ち */
    MJM_PHASE_OVER = 2
};
enum {
    MJM_CALL_RON = 1 << 0,
    MJM_CALL_PON = 1 << 1,
    MJM_CALL_CHI = 1 << 2,
    MJM_CALL_KAN = 1 << 3
};
enum {
    MJM_ACT_NONE = 0, MJM_ACT_DRAW, MJM_ACT_DISCARD, MJM_ACT_RIICHI,
    MJM_ACT_PON, MJM_ACT_CHI, MJM_ACT_KAN, MJM_ACT_KITA,
    MJM_ACT_RON, MJM_ACT_TSUMO, MJM_ACT_RYUUKYOKU
};

typedef struct { int tile; int red; } MjmTile;

typedef struct {
    SimMeldKind kind;
    int tile;          /* 順子は先頭、それ以外は牌 */
    int from;          /* 鳴いた相手。暗槓は -1 */
    int called_tile;   /* 鳴いた牌 */
    int called_red;
    int red_count;     /* 副露中の赤5枚数 */
    int added_kan;     /* ポンからの加槓なら1 */
} MjmMeld;

typedef struct {
    int players;       /* 3 or 4 */
    int naki;          /* MJG_NAKI_* と同じ値 */
    int dora_display;  /* 0/1/2 */
    int aka_per_suit;  /* 各色の赤5枚数 0..2 (3人は筒・索のみ) */
    int aotenjou;
    int shibari;       /* MJG_SHIBARI_* と同じ値 */
    int match_length;  /* MJG_LENGTH_* と同じ値 */
    int tobi_nashi;
    int dora_growth;
    int shugi;
    int cpu_level;     /* MJG_CPU_* と同じ値 */
    int kita;          /* 3人の北抜きドラ */
    MjLocalMask local_yaku_mask;
    const CustomYaku *custom;
    int custom_count;
} MjmRules;

typedef struct {
    int players;
    int dealer;
    int turn;
    int round_index;       /* 0=東1。連荘では増えない */
    int honba;
    int kyoutaku;
    int phase;
    MjmTile wall[MJM_WALL_MAX];
    int wall_total;
    int wall_pos;          /* 次のツモ位置 */
    int live_end;          /* 生牌終端 (王牌先頭)。カンで1減る */
    int rinshan_pos;       /* 次の嶺上牌位置 */
    int dora_ind[5];
    int ura_ind[5];
    int dora_count;        /* めくれている表示牌数 */
    int pending_kan_dora;  /* 後乗りカンドラ */
    int hand[MJM_MAX_PLAYERS][34];
    int hand_red[MJM_MAX_PLAYERS]; /* 手牌中の赤5枚数 */
    MjmMeld melds[MJM_MAX_PLAYERS][4];
    int meld_count[MJM_MAX_PLAYERS];
    int kita_count[MJM_MAX_PLAYERS];
    MjmTile discards[MJM_MAX_PLAYERS][MJM_MAX_DISCARDS];
    int discard_count[MJM_MAX_PLAYERS];
    int riichi[MJM_MAX_PLAYERS];
    int double_riichi[MJM_MAX_PLAYERS];
    int open_riichi[MJM_MAX_PLAYERS];
    int riichi_index[MJM_MAX_PLAYERS];
    int ippatsu[MJM_MAX_PLAYERS];
    int furiten_same[MJM_MAX_PLAYERS];
    int furiten_riichi[MJM_MAX_PLAYERS];
    uint64_t discarded_mask[MJM_MAX_PLAYERS];
    int called_from[MJM_MAX_PLAYERS];
    int any_call;
    int kan_total;
    int consecutive_kan[MJM_MAX_PLAYERS];
    int first_turn_kan_player;
    int win_streak[MJM_MAX_PLAYERS];
    int drawn_tile;        /* 手番のツモ牌。鳴き直後は -1 */
    int drawn_red;
    int drawn_rinshan;
    int forbidden_mask;    /* 食い替え禁止 (bit=tile) */
    MjPoints scores[MJM_MAX_PLAYERS];
    MjPoints scores_before[MJM_MAX_PLAYERS];
    MjPoints score_delta[MJM_MAX_PLAYERS];
    int shugi_chips[MJM_MAX_PLAYERS];
    /* 判断待ち (phase==MJM_PHASE_CALL) */
    int call_candidate;
    int call_options;
    int chi_starts[3];
    int chi_count;
    int pending_tile;
    int pending_red;
    int pending_from;
    int pending_kind;      /* 下位4bit: 0=捨て牌 1=加槓 2=北抜き。上位: 判断段階 */
    int discard_after_kan; /* 直近の捨て牌が嶺上ツモ後なら1 */
    /* 結果 */
    int winner_mask;
    int win_by_tsumo;
    int win_tile;
    int win_red;
    int loser;             /* 放銃者。ツモ/流局は -1 */
    SimResult results[MJM_MAX_PLAYERS];
    MjPoints win_points[MJM_MAX_PLAYERS]; /* 各和了者の受取 (供託除く) */
    int kyoutaku_gained[MJM_MAX_PLAYERS];
    int shugi_gained[MJM_MAX_PLAYERS];
    int tenpai[MJM_MAX_PLAYERS];
    int nagashi[MJM_MAX_PLAYERS];
    int abortive;          /* 途中流局なら1 */
    int honba_at_result;
    int kyoutaku_before;
    /* 直近の行動 (UIメッセージ・効果音用) */
    int last_action;
    int last_actor;
    int last_tile;
    int last_red;
    /* ルール保持 */
    MjmRules rules;
    unsigned rng;
} MjmGame;

void mjm_setup(MjmGame *g, const MjmRules *rules, unsigned seed);
/* 配牌の偏り設定。各値は -2..2 (0=通常)。2人対局と同じ意味。 */
void mjm_set_deal_bias(int self, int cpu, int dora, int aka, int tsumo);
void mjm_next_round(MjmGame *g, unsigned seed);
int mjm_wall_remaining(const MjmGame *g);
int mjm_seat_wind(const MjmGame *g, int player);
int mjm_round_wind(const MjmGame *g);
int mjm_is_menzen(const MjmGame *g, int player);
int mjm_is_furiten(const MjmGame *g, int player);
int mjm_hand_total(const MjmGame *g, int player);
int mjm_visible_count(const MjmGame *g, int viewer, int tile);
int mjm_dora_count(const MjmGame *g, int player);
int mjm_aka_count(const MjmGame *g, int player);

int mjm_can_tsumo(const MjmGame *g, SimResult *out);
/* 役満状態: 0=なし 1=チャンス (状況次第) 2=確定 (どう上がっても役満) */
int mjm_yakuman_state(const MjmGame *g, int player);
int mjm_can_riichi(const MjmGame *g);
int mjm_riichi_discards(const MjmGame *g, int out[34]);
int mjm_discard(MjmGame *g, int tile);
int mjm_declare_riichi(MjmGame *g, int tile, int open_riichi);
int mjm_do_tsumo(MjmGame *g);
int mjm_kan_options(const MjmGame *g, int out[34]);
int mjm_do_kan(MjmGame *g, int tile);      /* 暗槓/加槓を自動判定 */
int mjm_can_kita(const MjmGame *g);
int mjm_do_kita(MjmGame *g);
/* 本人の判断 (phase==CALL)。action は MJM_CALL_* の1つ、0=見送り */
int mjm_do_call(MjmGame *g, int action, int chi_start);
/* CPU手番を1手進める。行動コード (MJM_ACT_*) を返す */
int mjm_cpu_step(MjmGame *g);
int mjm_cpu_discard_choice(const MjmGame *g, int player);
/* 本人のおすすめ切りと理由材料 */
int mjm_assist_discard(const MjmGame *g, int *shanten, int *ukeire,
                       int *danger);
int mjm_match_is_over(const MjmGame *g);

#ifdef __cplusplus
}
#endif
#endif
