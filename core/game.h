/*
 * game.h - 3DS麻雀 対局進行モジュール (C99, 3DS非依存 / portable)
 *
 * 二人打ち・清一色のみ (36枚) の1局の状態遷移を司る。
 * v1.12: 鳴き (ポン/チー/カン)、ドラ (表示5組・カンドラ)、
 * フリテン (捨て牌/同巡/リーチ後)、役なしロン不可、リーチ後自動ツモ切り
 * (自動化自体は UI 側。core はツモ切り制限を維持)。
 *
 * ドラ表示は5組 (初回1組 + カン4回分)。36枚では配牌26枚と
 * 生牌6枚を確保すると表示5組+裏5枚を物理牌で置けないため、
 * 表示牌は山の牌を消費せず、別デッキ (9種x4枚) から対局開始時に
 * 5組を抽選する。同種の表示牌は最大4枚まで。
 * 山の末尾4枚は王牌として残し、生牌は 36-26-4=6枚に絞る
 * (表示には使わない)。カンドラは暗槓即乗り、大明槓・加槓は
 * 後乗り (捨て牌後)。嶺上牌は生牌末尾から取る。
 * 赤ドラは対局ルールで 0〜4枚に切り替え可能 (既定1枚)。
 * 現行1色36枚では5が4枚あるので、そのうち設定枚数ぶんが赤5になる。
 * 役は雀魂ルールに揃える (一発・槍槓・海底・河底・一気通貫・
 * 三槓子・混老頭・流し満貫・天和・地和・ダブルリーチ含む)。
 * 字牌/多色が要る役は未実装 (SPEC.md 参照)。
 * v1.16: 本場 (300点/本場を相手が全額負担、親和了と流局で+1、
 * 子和了で0に戻る) と流局のノーテン罰符 (片方だけ聴牌なら3000点、
 * 流し満貫成立時は罰符なし) を精算し、結果画面用に精算前後の
 * 持ち点と増減を保持する。
 */
#ifndef MJ_GAME_H
#define MJ_GAME_H

#include "mahjong.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MJG_PLAYERS 2
#define MJG_START_SCORE 25000
#define MJG_AOTENJOU_START_SCORE 1000000LL /* 青天井の初期点 100万 (2026-12-23 本人指示) */
#define MJG_MAX_DISCARDS MJ_WALL_TILES
#define MJG_DEAD_WALL 4
#define MJG_MAX_DORA_INDICATORS 5  /* 初回1組 + カン4回分 */
#define MJG_MAX_AKA 4              /* 赤ドラ最大枚数 (5は4枚まで) */
#define MJG_DEFAULT_AKA 1          /* 赤ドラ既定枚数 */

/* 対局ルール (ルール設定画面で切り替え、全員対象)。
 * 鳴き: あり / 暗槓のみ (ポン・チー・大明槓・加槓不可) / なし (カンも不可)。
 * ドラ表示: 対局開始時にめくる表示牌の枚数。なし (0) はカンドラ・裏ドラも
 *   なし。1枚/2枚はカンのたびに1組ずつ増えて最大5組まで。
 * 和了縛り: なし / 1翻 / 2翻 (役の翻数、ドラを除く) / 満貫 (点数が満貫以上) /
 *   役満 (役満のみ)。役なし和了は縛りに関係なく不可。 */
enum {
    MJG_NAKI_ARI = 0,
    MJG_NAKI_ANKAN_ONLY = 1,
    MJG_NAKI_NASHI = 2
};
enum {
    MJG_LENGTH_ONE = 0,      /* 1局 */
    MJG_LENGTH_TONPU = 1,    /* 東風 (東1〜東4) */
    MJG_LENGTH_HANCHAN = 2,  /* 半荘 (東1〜南4) */
    MJG_LENGTH_ENDLESS = 3   /* エンドレス (飛びなし) */
};
enum {
    MJG_CPU_NORMAL = 0,   /* 普通: 受け入れ+降り判断 (従来・既定) */
    MJG_CPU_BEGINNER = 1, /* 入門: シャンテンのみ、降りない */
    MJG_CPU_ADVANCED = 2, /* 上級: ドラ保持・打点も見る */
    MJG_CPU_ONI = 3,      /* 鬼: 待ち読み・危険度推定まで */
    MJG_CPU_NO_TSUMO = 4  /* 和了禁: 普通相当だが絶対に和了しない
                             (ツモもロンも流し満貫もなし。
                              鳴き・リーチは通常どおり) */
};
enum {
    MJG_SHIBARI_NONE = 0,
    MJG_SHIBARI_1HAN = 1,
    MJG_SHIBARI_2HAN = 2,
    MJG_SHIBARI_MANGAN = 3,
    MJG_SHIBARI_YAKUMAN = 4
};

typedef struct {
    int naki;           /* MJG_NAKI_* */
    int dora_display;   /* 0=なし 1=1枚 2=2枚 */
    int aka_total;      /* 赤ドラ枚数 0〜4 */
    int aotenjou;       /* 青天井なら 1 */
    int shibari;        /* MJG_SHIBARI_* */
    int match_length;   /* MJG_LENGTH_* */
    int tobi_nashi;     /* 1なら持ち点がマイナスでも終局しない */
    int dora_growth;    /* 1なら局が進むごとに開始時ドラ表示+1 (最大4枚) */
    int shugi;          /* 1なら祝儀 (1枚2000点) を精算に合算 */
    int honors;         /* 1なら使用色=字牌 (字牌7種だけ) */
    int cpu_level;      /* MJG_CPU_* (0=普通が既定) */
    int copies;  /* 各種の最大枚数 3..16 (0=4枚。字牌は4..16) */
    MjLocalMask local_yaku_mask; /* 有効なローカル役 (MJ_LOCAL_*、役ごとに切り替え) */
    const CustomYaku *custom; /* 自作ローカル役の一覧 (寿命は UI 側が
                                 対局中保持する) */
    int custom_count;    /* custom の件数 */
} MjgRules;

typedef enum {
    MJG_PHASE_DISCARD = 0,  /* turn の人が捨て牌待ち (ツモ/リーチ/暗槓可) */
    MJG_PHASE_RON_CHECK,    /* 捨て牌が出て、call_candidate がロン/鳴き判断中 */
    MJG_PHASE_OVER          /* 和了または流局で終了 */
} MjgPhase;

/* 鳴き判断の選択肢ビット */
enum {
    MJG_CALL_RON  = 1 << 0,
    MJG_CALL_PON  = 1 << 1,
    MJG_CALL_CHI  = 1 << 2,
    MJG_CALL_KAN  = 1 << 3    /* 大明槓 */
};

/* CPU の鳴き判断結果 */
typedef enum {
    MJG_ACT_PASS = 0,
    MJG_ACT_RON,
    MJG_ACT_PON,
    MJG_ACT_CHI,
    MJG_ACT_KAN
} MjgCallAction;

typedef struct {
    MjSuit suit;
    int dealer;
    int turn;
    int honors;                 /* 使用色=字牌なら 1 */
    int copies;          /* 各種の最大枚数 3..16 (字牌は4..16) */
    int wall_total;             /* 山の総枚数 (種類数 x copies) */
    int wall[MJ_WALL_TILES];
    int wall_pos;               /* 次にツモる位置 (生牌) */
    int live_end;               /* 生牌の終端 (王牌の先頭)。通常 32 */
    int dead_pos;               /* 嶺上を取る位置 (末尾から戻る) */
    int dora_indicators[MJG_MAX_DORA_INDICATORS];
    int ura_indicators[MJG_MAX_DORA_INDICATORS];
    int dora_indicator_count;   /* めくれているドラ表示牌の数 (最大5) */
    int pending_kan_dora;       /* 後乗りでめくる予定のカンドラ数 */
    int hands[MJG_PLAYERS][MJ_RANKS];
    MjMeld melds[MJG_PLAYERS][4];
    int meld_count[MJG_PLAYERS];
    int discards[MJG_PLAYERS][MJG_MAX_DISCARDS];
    int discard_count[MJG_PLAYERS];
    int drawn_tile;             /* 手番の人が今ツモった牌。無い時は -1 (鳴き直後) */
    int drawn_rinshan;          /* drawn_tile が嶺上牌なら 1 */
    int last_discard;
    int last_discarder;
    int last_discard_riichi_declaration; /* 直近の捨て牌がリーチ宣言牌なら1 (燕返し用) */
    int last_discard_after_kan; /* 直近の捨て牌がカン直後の打牌なら1 (槓振り用) */
    int just_kan_player;        /* カンして嶺上ツモ直後の人。無ければ -1 */
    MjPoints scores[MJG_PLAYERS]; /* 青天井の理論値まで届く128bit */
    int riichi[MJG_PLAYERS];
    int double_riichi[MJG_PLAYERS]; /* 第一打・鳴きなしで宣言したら 1 */
    int riichi_discard_index[MJG_PLAYERS]; /* 河の中で宣言牌の位置。無ければ -1 */
    int any_call_made;              /* 鳴き (カン含む) が一度でもあれば 1 */
    int ippatsu[MJG_PLAYERS];       /* 一発の巡内なら 1 (鳴きで消滅) */
    int called_from[MJG_PLAYERS];   /* 自分の捨て牌が鳴かれたら 1 (流し満貫用) */
    int nagashi[MJG_PLAYERS];       /* 流局時に流し満貫成立なら 1 */
    int haitei_turn;                /* 海底牌をツモった人。無ければ -1 */
    /* 赤ドラ (0〜4枚) の所在。aka_total が対局ルールの設定枚数 */
    int aka_total;
    int red_wall[MJ_WALL_TILES];    /* 山の各位置が赤5なら 1 */
    int red_in_hand[MJG_PLAYERS];   /* 手牌中の赤5の枚数 */
    int red_meld_count[MJG_PLAYERS][4]; /* 副露ごとの赤5の枚数 */
    int meld_added_kan[MJG_PLAYERS][4]; /* 加槓した副露なら1 (表示用: 横向き牌に重ねる) */
    int red_discard[MJG_PLAYERS][MJG_MAX_DISCARDS]; /* 河の各牌が赤5なら 1 */
    int red_added_kan;              /* 加槓した牌が赤5なら 1 (槍槓ロン用) */
    int kyoutaku;
    int honba;                  /* この局の本場数 (精算後は次局の本場数) */
    MjgPhase phase;
    int ron_candidate;          /* 互換名。鳴き判断中の人 (= call_candidate) */
    int call_candidate;
    int call_options;           /* MJG_CALL_* の OR */
    int chi_starts[3];          /* チー可能な順子の先頭 (0-based) */
    int chi_count;
    int call_enabled[MJG_PLAYERS];  /* 0 ならポン/チー/カン不可 (鳴きなし) */
    int aotenjou;                   /* 青天井ルールなら 1 (設定画面トグル) */
    int naki_rule;                  /* MJG_NAKI_* (対局ルール、全員対象) */
    int dora_display;               /* 開始時のドラ表示枚数 0/1/2 (0=ドラなし) */
    int shibari;                    /* MJG_SHIBARI_* (和了縛り) */
    int match_length;               /* MJG_LENGTH_* (対局の長さ) */
    int tobi_nashi;                 /* 飛びなしなら 1 */
    int dora_growth;                /* ドラ増殖なら 1 */
    int shugi;                      /* 祝儀なら 1 */
    int cpu_level;                  /* MJG_CPU_* */
    int round_index;                /* 対局開始からの局数 (0=東1、連荘では増えない) */
    int shugi_chips[MJG_PLAYERS];   /* 祝儀チップ所持数 (通算) */
    MjLocalMask local_yaku_mask;       /* 有効なローカル役 (MJ_LOCAL_*) */
    const CustomYaku *custom;          /* 自作ローカル役 (寿命は UI 側) */
    int custom_count;                  /* custom の件数 */
    int open_riichi[MJG_PLAYERS];
    int consecutive_kan[MJG_PLAYERS];
    int first_turn_kan_player; /* 第1巡槓をした人、無ければ-1 */
    int win_streak[MJG_PLAYERS]; /* 現在の連勝数 (次局へ持ち越し) */
    int furiten_same_turn[MJG_PLAYERS];
    int furiten_riichi[MJG_PLAYERS];
    int discarded_mask[MJG_PLAYERS]; /* この局に切った牌の種類 (bit=rank)。鳴かれて河から消えても捨て牌フリテンは残る */
    int forbidden_discard;      /* 鳴き直後の食い替え禁止牌。無ければ -1 */
    int pending_chankan;        /* 加槓へのロン判断中なら 1 */
    int winner;
    int win_by_tsumo;
    int win_tile;
    MjEvalResult win_result;
    MjPoints win_points;
    int kyoutaku_gained;
    int honba_at_result;        /* 精算した局の本場数 */
    int honba_points;           /* 本場ぶんの加算 (300 x 本場、二人打ちは全額) */
    int kyoutaku_before;        /* 精算前の供託本数 */
    int noten_penalty;          /* 流局のノーテン罰符 (片方だけ聴牌で3000) */
    int shugi_gained;           /* この和了で得た祝儀チップ数 */
    int shugi_points;           /* 祝儀ぶんの点数 (チップ数 x 2000) */
    int shugi_ippatsu;          /* 祝儀内訳: 一発 */
    int shugi_uradora;          /* 祝儀内訳: 裏ドラ枚数 */
    int shugi_aka;              /* 祝儀内訳: 赤ドラ枚数 */
    int shugi_yakuman;          /* 祝儀内訳: 役満ぶんチップ数 */
    int nagashi_points[MJG_PLAYERS]; /* 流し満貫で得た点数 (無ければ0) */
    MjPoints scores_before[MJG_PLAYERS]; /* 精算直前の持ち点 */
    MjPoints score_delta[MJG_PLAYERS];   /* 精算による増減 */
    int tenpai[MJG_PLAYERS];
} MjGame;

/* 生牌の残り枚数 (王牌は含まない) */
int mjg_wall_remaining(const MjGame *g);
/* 同種の最大枚数 (通常4、各種枚数指定の対局ではその値) */
int mjg_max_copies(const MjGame *g);

/* ドラ表示牌 rank からドラ rank */
int mjg_dora_rank(int indicator_rank);

/* player の手牌+副露に含まれるドラ枚数 */
int mjg_dora_count(const MjGame *g, int player);

/* 裏ドラ枚数 (めくれている表示牌ぶん) */
int mjg_ura_count(const MjGame *g, int player);

/* 赤ドラ枚数 (手牌+副露の赤5の合計) */
int mjg_aka_count(const MjGame *g, int player);
/* 副露中の赤ドラ枚数 */
int mjg_aka_meld_count(const MjGame *g, int player);

/* ドラ表示牌 i が赤5そのものか */
int mjg_dora_indicator_is_red(const MjGame *g, int i);

/* 門前か (副露なし、または暗槓のみ) */
int mjg_is_menzen(const MjGame *g, int player);

/* フリテンか (捨て牌フリテン/同巡/リーチ後) */
int mjg_is_furiten(const MjGame *g, int player);

void mjg_setup(MjGame *g, MjSuit suit, int dealer, unsigned seed);
/* 青天井フラグ付き初期化。aotenjou=1 なら両者の初期点は100万点 */
void mjg_setup_ex(MjGame *g, MjSuit suit, int dealer, unsigned seed,
                  int aotenjou);
/* 青天井+赤ドラ枚数 (0〜4、範囲外は丸める) 付き初期化 */
void mjg_setup_ex2(MjGame *g, MjSuit suit, int dealer, unsigned seed,
                   int aotenjou, int aka_total);
/* ルール設定一式付き初期化。範囲外の値は丸める。
 * 次局 (mjg_next_round) でもルールは保持される (aka_total/aotenjou と同じく
 * 呼び出し側で書き換えてから次局を始めることもできる)。 */
void mjg_setup_rules(MjGame *g, MjSuit suit, int dealer, unsigned seed,
                     const MjgRules *rules);
void mjg_next_round(MjGame *g, int dealer, unsigned seed);

/* 配牌の偏り設定。各値は -2..2 (0=通常)。範囲外は丸める。
 * self/cpu は手の入り、dora は自分のドラ、aka は自分の赤ドラ、
 * tsumo は自分のツモの入り具合。 */
void mjg_set_deal_bias(int self, int cpu, int dora, int aka, int tsumo);

int mjg_can_tsumo(const MjGame *g, MjEvalResult *out);
/* 役満状態: 0=なし 1=チャンス (状況次第) 2=確定 (どう上がっても役満) */
int mjg_yakuman_state(const MjGame *g, int player);
int mjg_can_ron(const MjGame *g, MjEvalResult *out);
int mjg_can_riichi(const MjGame *g);
int mjg_declare_riichi(MjGame *g, int *out_rank);
/* リーチ宣言で切れる牌を out[rank]=1 で返す。戻り値は種類数 */
int mjg_riichi_discards(const MjGame *g, int out[MJ_RANKS]);
/* 指定牌を切ってリーチ宣言 (切れない牌なら 0) */
int mjg_declare_riichi_with(MjGame *g, int rank);
int mjg_declare_riichi_with_open(MjGame *g, int rank, int open_riichi);
int mjg_discard(MjGame *g, int rank);
int mjg_do_tsumo(MjGame *g);
int mjg_do_ron(MjGame *g);

/* 鳴き判断 (RON_CHECK 中) */
int mjg_do_pon(MjGame *g);
int mjg_do_chi(MjGame *g, int start_rank);
int mjg_do_kan_open(MjGame *g);          /* 大明槓 */
int mjg_decline_call(MjGame *g);         /* 見送り (ロン見逃し含む) */
int mjg_decline_ron(MjGame *g);          /* 互換名 */

/* 自分の捨て牌フェーズでのカン。可能な rank を out_ranks に書き個数を返す */
int mjg_kan_options(const MjGame *g, int out_ranks[MJ_RANKS]);
int mjg_do_kan_closed(MjGame *g, int rank);  /* 暗槓 */
int mjg_do_kan_added(MjGame *g, int rank);   /* 加槓 (槍槓ロン判断あり) */

/* 対局の長さに対する最終局の round_index。エンドレスは -1 */
int mjg_match_final_round(int match_length);
/* 結果確定後に終局か。飛び・オーラスのあがりやめ/聴牌やめを含む。
 * エンドレスと飛びなしではマイナスでも続く。 */
int mjg_match_is_over(const MjGame *g);
/* 次局の round_index と親を結果から決める (連荘では局が進まない)。
 * 流局は親交代で局が進む (現行の割り切りを維持)。 */
void mjg_match_next(const MjGame *g, int *out_round_index, int *out_dealer);

/* CPU の捨て牌判断。相手リーチ時は手の遠さ・打点・オープンリーチで
 * 降り判断し、現物→筋→壁の順に安全牌を選ぶ。切る牌 rank を返す。 */
int mjg_cpu_discard_decision(const MjGame *g);
/* CPUがリーチすべきか (入門は待ち1種ならダマ) */
int mjg_cpu_should_riichi(const MjGame *g);

/* CPU の鳴き判断。CHI の時は *out_chi_start に順子の先頭を返す */
MjgCallAction mjg_cpu_call_decision(const MjGame *g, int *out_chi_start);

/* CPU が暗槓/加槓すべき rank。無ければ -1 */
int mjg_cpu_kan_decision(const MjGame *g);

#ifdef __cplusplus
}
#endif

#endif /* MJ_GAME_H */
