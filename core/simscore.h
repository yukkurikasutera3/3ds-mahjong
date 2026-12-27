/*
 * simscore.h - 点数シミュレーション専用モジュール (C99, 3DS非依存)
 *
 * 既存 core (1色36枚対局, mahjong.h) とは分離し、通常麻雀の全34種
 * (萬筒索1-9 + 字牌 東南西北白發中) で役・翻・符・点数を計算する。
 * 通常計算と青天井計算 (満貫打ち切りなし、役満は13翻x倍数として
 * 一般役・ドラと複合加算) を並べて返す。
 *
 * 牌の番号: 0-8 萬子1-9 / 9-17 筒子1-9 / 18-26 索子1-9 /
 *           27 東 28 南 29 西 30 北 31 白 32 發 33 中
 * 赤5は通常の5として数え、赤ドラ枚数は aka_count で別に渡す。
 */
#ifndef SIMSCORE_H
#define SIMSCORE_H

#include "mahjong.h"   /* MjPoints, mj_format_points, MJ_AOTENJOU_CAP */

#ifdef __cplusplus
extern "C" {
#endif

#define SIM_TILE_TYPES 34
#define SIM_MAX_MELDS 4
#define SIM_MAX_DORA_IND 5
#define SIM_MAX_YAKU 80

/* 副露の種類。暗槓だけ門前を保つ。 */
typedef enum {
    SIM_MELD_CHI = 0,        /* 順子 (tile は最小牌) */
    SIM_MELD_PON = 1,        /* 明刻 */
    SIM_MELD_KAN_OPEN = 2,   /* 明槓 (大明槓・加槓) */
    SIM_MELD_KAN_CLOSED = 3  /* 暗槓 */
} SimMeldKind;

typedef struct {
    SimMeldKind kind;
    int tile;   /* 順子なら先頭、刻子/槓子ならその牌 (0..33) */
} SimMeld;

typedef struct {
    int concealed[SIM_TILE_TYPES]; /* 手牌 (和了牌を含まない) の枚数 */
    SimMeld melds[SIM_MAX_MELDS];
    int meld_count;
    int win_tile;        /* 和了牌 0..33。-1 なら未指定 */
    int aka_count;       /* 手牌・副露・和了牌に含まれる赤ドラ枚数 */
    int dora_ind[SIM_MAX_DORA_IND];  /* ドラ表示牌 */
    int dora_ind_count;
    int ura_ind[SIM_MAX_DORA_IND];   /* 裏ドラ表示牌 (リーチ時のみ有効) */
    int ura_ind_count;

    int is_dealer;       /* 1=親 0=子 */
    int is_tsumo;        /* 1=ツモ 0=ロン */
    int round_wind;      /* 場風 0=東 1=南 2=西 3=北 */
    int seat_wind;       /* 自風 0=東 1=南 2=西 3=北 */
    int riichi;          /* 0=なし 1=リーチ 2=ダブルリーチ */
    int ippatsu;         /* 一発 (リーチ前提) */
    int haitei;          /* 海底摸月 (ツモ前提) */
    int houtei;          /* 河底撈魚 (ロン前提) */
    int rinshan;         /* 嶺上開花 (ツモ前提) */
    int chankan;         /* 槍槓 (ロン前提) */
    int tenhou;          /* 天和 (親・ツモ・門前前提) */
    int chiihou;         /* 地和 (子・ツモ・門前前提) */
    MjLocalMask local_yaku_mask; /* 有効なローカル役 (MJ_LOCAL_*、役ごとに切り替え) */
    int tsubame_gaeshi;  /* 燕返し: リーチ宣言牌でロン */
    int kanburi;         /* 槓振り: カン直後の打牌でロン */
    int renhou;          /* 人和: 子の第1ツモ前ロン (鳴きなし前提) */
    int open_riichi;     /* オープンリーチ (riichi前提) */
    int consecutive_kan; /* 連続槓回数 (連開花) */
    int first_turn_kan;  /* 第1巡槓の嶺上 (頭槓和) */
    int win_streak;      /* 何連勝目か (八連荘) */
    int keppai_visible;  /* 待ち牌見え枚数、-1=不明 (欠牌和) */
    int aka_suits_mask;  /* 赤5がある色 bit0萬 bit1筒 bit2索 (赤ドラ三色) */
    int honba;           /* 本場数 */
    int kyotaku;         /* 供託 (リーチ棒) の本数 */
    const CustomYaku *custom; /* 自作ローカル役の一覧 (寿命は呼び出し側。
                                 結果の役一覧は名前ポインタを持つ) */
    int custom_count;    /* custom の件数 (0..CUSTOM_YAKU_MAX、範囲外は丸める) */
    int max_copies;      /* 同種の最大枚数 (0=4枚、字牌各種8枚の対局では8) */
    int extra_dora_count; /* 表示牌によらないドラ枚数 (3人の北抜き等) */
    int indicators_separate_deck; /* ドラ表示が別デッキ (対局)。手牌と通算しない */
} SimInput;

/* 役1件。han は通常計算での翻 (役満は 13x倍数)。
 * aotenjou_han は青天井で加算する翻 (役満も一般役もそのまま)。 */
typedef struct {
    const char *name;       /* 表示名 */
    const char *voice_name; /* 読み上げ名 (表示と違う場合のみ別名) */
    int han;
} SimYaku;

typedef enum {
    SIM_OK = 0,        /* 和了 (役あり) */
    SIM_NOT_WIN,       /* 和了形ではない (枚数不足含む) */
    SIM_NO_YAKU,       /* 和了形だが役なし */
    SIM_INVALID        /* 入力不正 (同種5枚以上など) */
} SimStatus;

/* 点数の内訳 (本場・供託込み)。ツモは支払い内訳を持つ。 */
typedef struct {
    MjPoints total;          /* 得点総額 (供託・本場込み) */
    MjPoints ron;            /* ロン時の支払い (本場込み、供託は別) */
    MjPoints tsumo_all;      /* 親ツモ: 各自の支払い (本場込み) */
    MjPoints tsumo_dealer;   /* 子ツモ: 親の支払い (本場込み) */
    MjPoints tsumo_child;    /* 子ツモ: 子の支払い (本場込み) */
} SimPoints;

typedef struct {
    SimStatus status;
    int is_menzen;
    int fu;                  /* 符 (七対子25、国士無双は青天井用に40) */
    int han;                 /* 通常計算の翻 (役満は13x倍数、ドラ込み。
                                役満時はドラを加えない) */
    int yakuman_count;       /* 役満の倍数 (数え役満は1)。0なら通常役 */
    int kazoe;               /* 数え役満なら1 */
    int open_riichi_yakuman; /* オープンリーチへの非リーチ振り込みで
                                役満払いになったなら1 (表示用) */
    const char *limit_name;  /* 満貫/跳満/倍満/三倍満/役満など。なければ "" */
    int dora_count;
    int ura_count;           /* リーチ時のみ数える */
    int aka_count;
    SimYaku yaku[SIM_MAX_YAKU]; /* 役一覧 (ドラ類は含まない。自作役は
                                   名前+翻 (マイナス含む、役満は13x倍数) で
                                   末尾に並ぶ) */
    int yaku_count;
    uint32_t custom_mask; /* 成立した自作役 (custom の添字ビット)。
                             SIM_NO_YAKU でも成立分は残る */
    int custom_han;       /* 成立した通常翻の自作役の翻合計 (マイナス含む。
                             役満の自作役は含まない) */
    SimPoints normal;        /* 通常計算 */
    int aotenjou_han;        /* 青天井の合計翻 (役満13x倍数+一般役+ドラ) */
    SimPoints aotenjou;      /* 青天井計算 */
} SimResult;

/*
 * 評価する。手牌+副露(3枚換算)+和了牌 = 14枚でなければ SIM_NOT_WIN。
 * 解釈が複数ある場合は通常点数が最も高い解釈 (高点法) を選び、
 * 同点なら青天井の翻・符が高い方を選ぶ。
 */
SimStatus sim_evaluate(const SimInput *in, SimResult *out);

/*
 * 手牌 (和了牌を含まない部分) へもう1枚入れられるか。
 * 手牌の上限は 13 - 3*副露数。和了牌が未選択でも手牌へ14枚目は
 * 入れられない (14枚目は和了牌として入れる)。UI の手牌配列
 * (13枚分) をあふれさせないための境界判定で、UI とテストで共用する。
 */
int sim_can_add_to_hand(int hand_n, int meld_n, int has_win);

/*
 * 次の1枚が14枚目 (和了牌) になる状態か。手牌が上限
 * 13 - 3*副露数 に達していて和了牌が未選択なら真。
 * UI はこの状態でパレットを薄くせず、タップした牌を
 * そのまま和了牌として入れる (14枚目が選択不可になる不具合対策)。
 */
int sim_fourteenth_is_win(int hand_n, int meld_n, int has_win);

/*
 * 副露・暗槓をもう1組入れられるか。追加後も手牌が上限
 * 13 - 3*(副露数+1) を超えず、和了牌の分 (14枚目) を残せる
 * 場合だけ可。形の枚数14未満だけ見ると、手牌11枚+副露1組の
 * ように和了牌を入れられない形ができてしまう (Neonレビュー指摘)。
 */
int sim_can_add_meld(int hand_n, int meld_n);

/* UI の牌1枚 (tile 0..33、red は赤5なら1) */
typedef struct { int tile; int red; } SimTile;

/* 理牌: tile 昇順、同種では赤5を先に。n は13以下を想定 (範囲外は丸める) */
void sim_sort_tiles(SimTile *tiles, int n);

/*
 * 牌パレットの行列 -> 牌。行0萬1筒2索3字、列0..9。
 * 萬筒索は 1,2,3,4,5,赤5,6,7,8,9 (赤5は普通の5の右)、
 * 字牌は東南西北白發中の7列だけ。描画とタッチ判定で共用する。
 * 戻り値: 有効なセルなら1。
 */
int sim_palette_tile(int row, int col, int *tile, int *red);

/*
 * tiles.t3x スプライトシートのインデックス。
 * 萬 m0..m9=0..9 / 筒 p0..p9=10..19 / 索 s0..s9=20..29
 * (各色0=赤5、1..9=通常) / 裏=30 / 字牌 z1..z7=31..37。
 */
int sim_tile_sprite_index(int tile, int red, int face_up);

/* ドラ表示牌 -> ドラ牌 */
int sim_dora_from_indicator(int ind);

/* 牌名 (表示用): "1萬".."9索" / "東".."中" */
const char *sim_tile_name(int tile);

#ifdef __cplusplus
}
#endif

#endif /* SIMSCORE_H */
