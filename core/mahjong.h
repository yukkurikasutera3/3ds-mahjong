/*
 * mahjong.h - 3DS麻雀 ロジック核 v0 (C99, 3DS非依存 / portable)
 *
 * 二人打ち・清一色のみの短期決戦用ロジック。
 * 牌は「1色 9種」だけを扱い、手牌は各数字(1..9)の枚数配列 counts[9] で表す。
 * 使用色(萬子/筒子/索子)は表示だけの問題であり、ロジック内部では扱わない。
 * 色が意味を持つのは緑一色だけ(索子選択時、2・3・4・6・8 のみで構成された手)。
 * 色は EvalContext.suit で渡す。
 *
 * v0 の範囲:
 *   - シャンテン計算 (通常形 + 七対子、小さい方)
 *   - 和了判定 (通常形の面子分解 + 七対子 + 九蓮宝燈形)
 *   - 役判定・符・点数計算の第一版 (門前中心)
 *   - 捨て牌選択ヘルパ (シャンテン + 受け入れ)
 *
 * 副露(鳴き)について:
 *   - Meld 構造体と Hand.melds[] という「データ構造だけ」用意してある。
 *   - mj_evaluate は副露面子を固定面子として数えることはできるが、
 *     鳴き判断・食い下がり・副露時の暗刻判定などの本格対応は次マイルストーン。
 *     (README 参照)
 */
#ifndef MAHJONG_H
#define MAHJONG_H

#include <stddef.h>
#include <stdint.h>
#include "custom_yaku.h"   /* 自作ローカル役 (CustomYaku) */

#ifdef __cplusplus
extern "C" {
#endif

#define MJ_SUIT_RANKS 9     /* 1色 = 数字 1..9 の 9種 (rank 0..8) */
#define MJ_RANKS 16         /* 数牌9種 + 字牌7種 (rank 9=東 10=南 11=西
                               12=北 13=白 14=發 15=中)。
                               数牌選択時は字牌を使わない */
#define MJ_MAX_COPIES 4     /* 各種 4枚 (通常) */
#define MJ_COPIES_MAX 16 /* 各種の最大枚数の上限 (指定は3..16枚) */
#define MJ_WALL_TILES 144   /* 山配列の容量。1色9種x16枚が最大 */

/* 点数用の符号付き128bit整数 (hi:lo の2の補数)。
 * 青天井の理論値 (本作71翻90符で約5.1x10^24、一般ルール102翻で
 * 約1.95x10^34) は64bitに収まらないため自前で持つ。
 * ARM32 の gcc は __int128 非対応 (実測) なので構造体で実装する。 */
typedef struct {
    int64_t hi;
    uint64_t lo;
} MjPoints;

MjPoints mj_points_from_ll(long long v);
int mj_points_cmp(MjPoints a, MjPoints b);       /* a<b:-1 a==b:0 a>b:1 */
int mj_points_eq_ll(MjPoints a, long long v);
MjPoints mj_points_add(MjPoints a, MjPoints b);  /* 飽和加算 */
MjPoints mj_points_sub(MjPoints a, MjPoints b);  /* 飽和減算 */
MjPoints mj_points_add_ll(MjPoints a, long long v);

/* 使用色。ロジックは suit を表示と緑一色判定にしか使わない。 */
typedef enum {
    MJ_SUIT_MAN = 0,    /* 萬子 */
    MJ_SUIT_PIN = 1,    /* 筒子 */
    MJ_SUIT_SOU = 2     /* 索子 */
} MjSuit;

/* 面子の種類 (副露・分解共通) */
typedef enum {
    MJ_GROUP_SHUNTSU = 0,   /* 順子: rank は最小数字 (0-based) */
    MJ_GROUP_PON = 1        /* 刻子: rank はその数字 */
} MjGroupKind;

typedef struct {
    MjGroupKind kind;
    int rank;       /* 0-based: 順子なら先頭、刻子ならその数字 */
} MjGroup;

/* 副露面子 (v0 ではデータ構造のみ。本格対応は次マイルストーン) */
typedef enum {
    MJ_MELD_CHI = 0,
    MJ_MELD_PON = 1,
    MJ_MELD_KAN_OPEN = 2,
    MJ_MELD_KAN_CLOSED = 3
} MjMeldKind;

typedef struct {
    MjMeldKind kind;
    int rank;       /* 順子なら先頭、刻子/槓子ならその数字 (0-based) */
    int closed;     /* 暗槓なら 1。それ以外は 0 */
} MjMeld;

/* 手牌: 門前部分は枚数配列、副露は melds[] (v0 では構造のみ用意) */
typedef struct {
    int counts[MJ_RANKS];   /* 門前部分の各数字の枚数 */
    MjMeld melds[4];
    int meld_count;
} MjHand;

/* 役フラグ (EvalResult.yaku_mask) */
enum {
    MJ_YAKU_RIICHI    = 1u << 0,
    MJ_YAKU_TSUMO     = 1u << 1,   /* 門前清自摸和 */
    MJ_YAKU_PINFU     = 1u << 2,   /* 平和 */
    MJ_YAKU_TANYAO    = 1u << 3,   /* 断ヤオチー (おまけ: 一覧外だが自然に出る役) */
    MJ_YAKU_IIPEIKOU  = 1u << 4,   /* 一盃口 */
    MJ_YAKU_RYANPEIKOU= 1u << 5,   /* 二盃口 (門前のみ。七対子とは別に数える) */
    MJ_YAKU_CHIITOI   = 1u << 6,   /* 七対子 */
    MJ_YAKU_TOITOI    = 1u << 7,   /* 対々和 */
    MJ_YAKU_SANANKOU  = 1u << 8,   /* 三暗刻 */
    MJ_YAKU_HONCHAN   = 1u << 9,   /* 混全帯ヤオチー (字牌のない本変種では発生せず純チャンになる) */
    MJ_YAKU_JUNCHAN   = 1u << 10,  /* 純全帯ヤオチー */
    MJ_YAKU_CHINITSU  = 1u << 11,  /* 清一色 */
    MJ_YAKU_SUUANKOU  = 1u << 12,  /* 四暗刻 (役満) */
    MJ_YAKU_CHUUREN   = 1u << 13,  /* 九蓮宝燈 (役満) */
    MJ_YAKU_RYUU      = 1u << 14,  /* 緑一色 (役満, 索子 2,3,4,6,8 のみ) */
    MJ_YAKU_KAZOE     = 1u << 15,  /* 数え役満 (13翻以上) */
    MJ_YAKU_RINSHAN   = 1u << 16,  /* 嶺上開花 */
    MJ_YAKU_DOUBLE_RIICHI = 1u << 17, /* ダブルリーチ (2翻、リーチとは排他) */
    MJ_YAKU_IPPATSU   = 1u << 18,  /* 一発 */
    MJ_YAKU_CHANKAN   = 1u << 19,  /* 槍槓 */
    MJ_YAKU_HAITEI    = 1u << 20,  /* 海底摸月 */
    MJ_YAKU_HOUTEI    = 1u << 21,  /* 河底撈魚 */
    MJ_YAKU_IKKI      = 1u << 22,  /* 一気通貫 */
    MJ_YAKU_SANKANTSU = 1u << 23,  /* 三槓子 */
    MJ_YAKU_HONROUTOU = 1u << 24,  /* 混老頭 */
    MJ_YAKU_TENHOU    = 1u << 25,  /* 天和 (役満) */
    MJ_YAKU_CHIIHOU   = 1u << 26,  /* 地和 (役満) */
    MJ_YAKU_SUUKANTSU = 1u << 27,  /* 四槓子 (役満) */
    MJ_YAKU_SUUANKOU_TANKI = 1u << 28, /* 四暗刻単騎 (ダブル役満) */
    MJ_YAKU_JUNSEI_CHUUREN = 1u << 29, /* 純正九蓮宝燈 (ダブル役満) */
    MJ_YAKU_HONITSU   = 1u << 30,  /* 混一色 (アシスト表示用。字牌だけでは字一色として使う) */
    MJ_YAKU_YAKUHAI   = 1u << 31   /* 役牌 (同上) */
};

/* ローカル役フラグ (EvalResult.local_yaku_mask)。64bitマスク。
 * 雀魂14種 + LOCAL-YAKU-CANDIDATES.md 追加分のうち真似満と
 * 自作減点役8種を除く42種 (真似満は精算仕様未確定、減点役は
 * 2026-12-23 本人指示「けそう」で削除)。
 * simのみの役は対局coreでは成立せず simscore 側でのみ判定する。 */
typedef uint64_t MjLocalMask;
#define MJ_LOCAL_TSUBAME (1ULL << 0) /* 燕返し 1翻 */
#define MJ_LOCAL_KANBURI (1ULL << 1) /* 槓振り 1翻 */
#define MJ_LOCAL_SHIIN (1ULL << 2) /* 十二落抬 1翻 */
#define MJ_LOCAL_SANRENKOU (1ULL << 3) /* 三連刻 2翻 */
#define MJ_LOCAL_UUMENCHII (1ULL << 4) /* 五門斉 2翻 (simのみ) */
#define MJ_LOCAL_ISSOKU (1ULL << 5) /* 一色三順 3翻 (食い下がり2翻) */
#define MJ_LOCAL_IPPIN (1ULL << 6) /* 一筒摸月 5翻 */
#define MJ_LOCAL_KYUUPIN (1ULL << 7) /* 九筒撈魚 5翻 */
#define MJ_LOCAL_RENHOU (1ULL << 8) /* 人和 役満 */
#define MJ_LOCAL_DAISHARIN (1ULL << 9) /* 大車輪 役満 */
#define MJ_LOCAL_DAICHIKURIN (1ULL << 10) /* 大竹林 役満 */
#define MJ_LOCAL_DAISUURIN (1ULL << 11) /* 大数隣 役満 */
#define MJ_LOCAL_ISHINOU (1ULL << 12) /* 石の上にも三年 役満 */
#define MJ_LOCAL_DAISHICHISEI (1ULL << 13) /* 大七星 ダブル役満 (simのみ) */
#define MJ_LOCAL_OPEN_RIICHI (1ULL << 14) /* オープンリーチ 2翻/オープンダブル3翻 (リーチ置換、同一トグル) */
#define MJ_LOCAL_RENKAIHOU (1ULL << 15) /* 連開花 2翻 (嶺上置換) */
#define MJ_LOCAL_TOUKANHOU (1ULL << 16) /* 頭槓和 役満 */
#define MJ_LOCAL_HACHIRENCHAN (1ULL << 17) /* 八連荘 役満 */
#define MJ_LOCAL_KEPPAIHOU (1ULL << 18) /* 欠牌和 1翻 */
#define MJ_LOCAL_GOUSHIN (1ULL << 19) /* 五心通貫 1翻 */
#define MJ_LOCAL_TOIPUTAO (1ULL << 20) /* 推不倒 1翻 (筒/索) */
#define MJ_LOCAL_CHOUPAIKOU (1ULL << 21) /* 跳牌刻 2翻 */
#define MJ_LOCAL_SUJIPAIKOU (1ULL << 22) /* 筋牌刻 2翻 */
#define MJ_LOCAL_CHOUSANKOU (1ULL << 23) /* 頂三刻 2翻 */
#define MJ_LOCAL_SUURENKOU (1ULL << 24) /* 四連刻 役満 */
#define MJ_LOCAL_ISSOKU_YONJUN (1ULL << 25) /* 一色四順 役満 */
#define MJ_LOCAL_KINMONKYOU (1ULL << 26) /* 金門橋 役満 */
#define MJ_LOCAL_HYAKUMANGOKU (1ULL << 27) /* 百万石 役満 (萬) */
#define MJ_LOCAL_RYUUIISOURIN (1ULL << 28) /* 緑一色輪 役満 (索) */
#define MJ_LOCAL_JUNSEI_RYUU (1ULL << 29) /* 純正緑一色 ダブル役満 (索) */
#define MJ_LOCAL_TANFONHOU (1ULL << 30) /* 断紅和 3翻/鳴き2翻 (筒/索) */
#define MJ_LOCAL_SHISANPUTA (1ULL << 31) /* 十三不塔 役満 (simのみ) */
#define MJ_LOCAL_SHISANWUKAO (1ULL << 32) /* 十三無靠 役満 (simのみ) */
#define MJ_LOCAL_GOUPIN_KAIHOU (1ULL << 33) /* 五筒開花 5翻 (筒) */
#define MJ_LOCAL_RYANSOU_CHANKAN (1ULL << 34) /* 二索槍槓 5翻 (索) */
#define MJ_LOCAL_KINKEI (1ULL << 35) /* 金鶏独立 5翻 (索) */
#define MJ_LOCAL_DOKUCHOU (1ULL << 36) /* 独釣寒江雪 5翻 (simのみ) */
#define MJ_LOCAL_SANSHOKU_TSUUKAN (1ULL << 37) /* 三色通貫 2翻/鳴き1翻 (simのみ) */
#define MJ_LOCAL_SANSHOKU_RENKOU (1ULL << 38) /* 三色連刻 2翻 (simのみ) */
#define MJ_LOCAL_KYOUDONHOU (1ULL << 39) /* 鏡同和 2翻 (simのみ) */
#define MJ_LOCAL_RYAN_DOUKOU (1ULL << 40) /* 二同刻 2翻 (simのみ) */
#define MJ_LOCAL_CHINPEIKOU (1ULL << 41) /* 清盃口 4翻 (simのみ、二盃口置換) */
#define MJ_LOCAL_AKA_SANSHOKU (1ULL << 42) /* 赤ドラ三色 2翻 (simのみ) */
#define MJ_LOCAL_SANGEN_CHIITOI (1ULL << 43) /* 三元七対子 七対子+1翻 (simのみ) */
#define MJ_LOCAL_SUUSHI_CHIITOI (1ULL << 44) /* 四喜七対子 七対子+1翻 (simのみ) */
#define MJ_LOCAL_BENIKUJAKU (1ULL << 45) /* 紅孔雀 役満 (simのみ) */
#define MJ_LOCAL_KOUITTEN (1ULL << 46) /* 紅一点 役満 (simのみ) */
#define MJ_LOCAL_KUROISSHOKU (1ULL << 47) /* 黒一色 役満 (simのみ) */
#define MJ_LOCAL_TOUHOKU_SHINKANSEN (1ULL << 48) /* 東北新幹線 役満 (simのみ) */
#define MJ_LOCAL_TOUHOKU_JIDOUSHADOU (1ULL << 49) /* 東北自動車道 役満 (simのみ) */
#define MJ_LOCAL_KACHOU_FUUGETSU (1ULL << 50) /* 花鳥風月 役満 (simのみ) */
#define MJ_LOCAL_FUUKA_SETSUGETSU (1ULL << 51) /* 風花雪月 役満 (simのみ) */
#define MJ_LOCAL_AONODOMON (1ULL << 52) /* 青ノ洞門 役満 (simのみ) */
#define MJ_LOCAL_NANBOKU_SENSOU (1ULL << 53) /* 南北戦争 役満 (simのみ) */
#define MJ_LOCAL_SHICHISEI_WUKAO (1ULL << 54) /* 七星無靠 5翻 (simのみ) */
#define MJ_LOCAL_SOURYUU (1ULL << 55) /* 双竜争珠 5翻 (simのみ) */
#define MJ_LOCAL_COUNT 56
/* 旧設定の上位ビット (削除済み自作減点役56..63) は読み込み時に落とす */
#define MJ_LOCAL_ALL ((1ULL << MJ_LOCAL_COUNT) - 1ULL)

/* 和了評価の文脈 */
typedef struct {
    MjSuit suit;        /* 使用色 (緑一色判定に使う) */
    int win_tile;       /* 和了牌の数字 0..8 */
    int is_tsumo;       /* 1=ツモ, 0=ロン */
    int is_dealer;      /* 1=親, 0=子 */
    int riichi;         /* リーチ宣言済みなら 1 (引数で受ける) */
    int double_riichi;  /* ダブルリーチなら 1 (riichi=1 前提、2翻) */
    int dora_count;     /* ドラ枚数 (役ではない。役がある時だけ翻に加算) */
    int uradora_count;  /* 裏ドラ枚数 (リーチ和了時のみ呼び出し側で数える) */
    int aka_count;      /* 赤ドラ枚数 */
    int rinshan;        /* 嶺上ツモなら 1 */
    int ippatsu;        /* 一発の巡内なら 1 (鳴きで無効化は呼び出し側) */
    int chankan;        /* 槍槓ロンなら 1 */
    int haitei;         /* 海底ツモなら 1 */
    int houtei;         /* 河底ロンなら 1 */
    int tenhou;         /* 天和なら 1 */
    int chiihou;        /* 地和なら 1 */
    MjLocalMask local_yaku_mask; /* 有効なローカル役 */
    int tsubame_gaeshi; /* ロン牌が相手のリーチ宣言牌なら 1 */
    int kanburi;        /* ロン牌が相手のカン直後の打牌なら 1 */
    int renhou;         /* 子の第1ツモ前ロン (鳴きなし) なら 1 */
    int open_riichi;    /* オープンリーチ宣言なら1 (riichi前提) */
    int consecutive_kan;/* 連続槓の回数 (連開花用、嶺上ツモ時) */
    int first_turn_kan; /* 第1巡の槓からの嶺上なら1 (頭槓和用) */
    int win_streak;     /* この和了が何連勝目か (八連荘用、1始まり) */
    int keppai_visible; /* 待ち牌の見え枚数 (和了牌を除く。欠牌和用、-1=不明) */
    int aotenjou;       /* 青天井: 満貫打ち切りなしで符×2^(翻+2) を伸ばす */
    const CustomYaku *custom; /* 自作ローカル役の一覧 (寿命は呼び出し側) */
    int custom_count;   /* custom の件数 (0..CUSTOM_YAKU_MAX、範囲外は丸める) */
    /* 字牌の評価用。字牌を含む和了は simscore へ
     * 委譲するため、場風・自風とドラ表示牌そのものが要る。
     * dora_count/uradora_count は字牌なし和了の従来経路で使う。 */
    int round_wind;     /* 場風 0=東 1=南 2=西 3=北 */
    int seat_wind;      /* 自風 0=東 1=南 2=西 3=北 */
    int dora_ind[5];    /* ドラ表示牌 rank (0..15) */
    int dora_ind_count;
    int ura_ind[5];     /* 裏ドラ表示牌 rank (リーチ和了時のみ有効) */
    int ura_ind_count;
    int max_copies;     /* 同種の最大枚数 (0=4枚、指定時は3..16) */
} MjEvalContext;

/* 和了評価の結果 */
typedef struct {
    int is_win;         /* 和了形かどうか */
    unsigned yaku_mask; /* MJ_YAKU_* の OR。0 なら役なし (和了形でも不可) */
    MjLocalMask local_yaku_mask; /* MJ_LOCAL_* の OR */
    int han;            /* 翻数 (役満は 13 として返す) */
    int fu;             /* 符 (七対子は 25) */
    int is_yakuman;     /* 役満 (数え含む) なら 1 */
    int yakuman_count;  /* 役満の倍数 (ダブル=2、複合は加算。数え役満は1で複合しない) */
    int dora_count;     /* 翻に含めたドラ枚数 (役満時は 0) */
    int uradora_count;  /* 翻に含めた裏ドラ枚数 (役満時は 0) */
    int aka_count;      /* 翻に含めた赤ドラ枚数 (役満時は 0) */
    int actual_uradora_count; /* 役満時も含めた実際の裏ドラ枚数 (祝儀用) */
    int actual_aka_count;     /* 役満時も含めた実際の赤ドラ枚数 (祝儀用) */
    int aotenjou;       /* 青天井で計算したなら 1 (表示用) */
    int open_riichi_yakuman; /* オープンリーチへの非リーチ振り込みで
                                役満払いになったなら 1 (表示用。
                                役一覧では「2翻」でなく「役満払い」) */
    uint32_t custom_mask; /* 成立した自作役 (custom の添字ビット)。
                             通常役満時はマイナス自作役も残る (無効表示用)。
                             和了不可 (役なし/合計0翻以下) でも成立分は残し、
                             yaku_mask/local_yaku_mask は 0、han は 0 になる */
    int custom_han;     /* 成立した通常翻の自作役の翻合計 (マイナス含む。
                             役満の自作役は含まない。通常役満時は無効だが
                             合計自体は残す) */
    /* 点数。青天井の理論値まで届く128bit (キャップは MJ_AOTENJOU_CAP) */
    MjPoints ron_points;          /* ロン時の総点数 (is_tsumo=0 のとき有効) */
    MjPoints tsumo_all;          /* 親ツモ時のオール (四人打ちの各自支払い内訳) */
    MjPoints tsumo_dealer_pay;   /* 子ツモ時: 親の支払い (同上) */
    MjPoints tsumo_child_pay;    /* 子ツモ時: 子の支払い (同上) */
    MjPoints total_points;        /* この和了で得る総点数 (ロン/ツモ共通)。
                               二人打ちでは相手がこれを全額支払う */
    /* 字牌和了 (simscore 委譲) の役一覧。名前は文字列リテラルか
     * 自作役名へのポインタ (寿命は呼び出し側)。字牌なし和了では
     * yaku_name_count=0 で、従来どおり yaku_mask から表示する。 */
    const char *yaku_names[32];
    const char *yaku_voice_names[32]; /* 読み上げ名 (表示と違う場合) */
    int yaku_hans[32];            /* 役満は13x倍数 */
    int yaku_name_count;
} MjEvalResult;

/* counts[] の合計枚数 */
int mj_tile_total(const int counts[MJ_RANKS]);

/*
 * シャンテン数。
 * counts は門前部分 (13枚/14枚など)。meld_count は既に確定した面子数
 * (副露・暗刻槓など。門前なら 0)。
 * 通常形と七対子 (meld_count==0 のときだけ) の小さい方を返す。
 * 和了形は -1。
 */
int mj_shanten(const int counts[MJ_RANKS], int meld_count);

/* 七対子だけのシャンテン (meld_count==0 前提) */
int mj_shanten_chiitoi(const int counts[MJ_RANKS]);

/* 通常形だけのシャンテン */
int mj_shanten_normal(const int counts[MJ_RANKS], int meld_count);

/*
 * 和了判定。
 * counts は門前部分の全牌 (和了牌を含む)。meld_count は確定面子数。
 * 門前部分は (14 - 3*meld_count) 枚であること。
 */
int mj_is_win(const int counts[MJ_RANKS], int meld_count);

/*
 * テンパイ時の待ち牌。counts は門前部分 (14-3*meld_count-1 枚)。
 * out_waits[r] に rank r (0..8) が待ちなら 1、そうでなければ 0 を書く。
 * 既に4枚持っている牌は待ちにしない。戻り値は待ちの種類数
 * (0 ならテンパイしていない)。
 */
int mj_waits(const int counts[MJ_RANKS], int meld_count,
             int out_waits[MJ_RANKS]);
/* max_copies は同種の最大枚数 (3..16)。既に max_copies 枚ある牌は
 * 待ちにしない。字牌各種8枚の対局用。 */
int mj_waits_ex(const int counts[MJ_RANKS], int meld_count, int max_copies,
                int out_waits[MJ_RANKS]);

/*
 * 待ち牌の残り枚数。visible は見えている枚数
 * (自分の手牌＋両者の河＋ドラ表示など)。相手の手牌は見えないので
 * 含めない。戻り値は 4 - visible[rank] (0未満にはしない)。
 */
int mj_remaining_count(const int visible[MJ_RANKS], int rank);
int mj_remaining_count_ex(const int visible[MJ_RANKS], int rank,
                          int max_copies);

/* 九蓮宝燈形かどうか (門前部分14枚、meld_count==0 前提) */
int mj_is_chuuren_form(const int counts[MJ_RANKS]);

/* 緑一色の構成かどうか (索子の 2,3,4,6,8 のみ)。suit は呼び出し側で確認すること */
int mj_is_all_green(const int counts[MJ_RANKS]);

/*
 * 和了評価 (役・符・点数)。
 * hand.counts は和了牌を含む門前部分全牌。
 * 役なし和了形の場合は is_win=1, yaku_mask=0, han=0 で返る。
 * 自作役 (ctx.custom) は解釈ごとに判定して高点法に含める。
 * 和了には正の役 (一般/ローカル/正の自作/役満) が最低1つ必要で、
 * 役翻+ドラの合計が0以下なら和了不可 (is_win=1, han=0)。
 * 通常役満はマイナス自作役で崩れず、数え役満はマイナスで崩れる。
 * 青天井は全て加算し、役満成立時は合計13翻未満でも is_yakuman を
 * 維持するが、合計0以下は和了不可。
 * 戻り値: 和了形なら 1、そうでなければ 0 (result はゼロ初期化される)。
 */
int mj_evaluate(const MjHand *hand, const MjEvalContext *ctx, MjEvalResult *result);

/*
 * 翻・符から総点数を返す。二人打ちでは相手がこの総額を全額支払う
 * (ロン・ツモ共通。例: 役満 親48000/子32000、親3翻25符ツモは
 * 1600オールではなく4800、子1翻30符ツモは400・700ではなく1100)。
 * yakuman_count > 0 なら役満として数える (han/fu は無視)。
 */
MjPoints mj_total_points(int han, int fu, int yakuman_count,
                          int is_dealer, int is_tsumo);

/* 青天井版。aotenjou=1 で満貫打ち切りを外し、役満は 13翻×倍数として
 * 符×2^(翻+2) で計算する (ドラ加算は mj_evaluate 側)。
 * キャップは 1澗 (10^36)。本作の理論値 (71翻90符・親ツモ総額
 * 5秭1001垓5580京1499兆2168億3079万1800点) も、一般ルールの理論値
 * (102翻160符・総額約1.95x10^34点) も超える、実質到達しない飽和値。 */
#define MJ_AOTENJOU_CAP ((MjPoints){ (int64_t)0xc097ce7bc90715LL, \
                                     (uint64_t)0xb34b9f1000000000ULL })
MjPoints mj_total_points_ex(int han, int fu, int yakuman_count,
                             int is_dealer, int is_tsumo, int aotenjou);

/*
 * 捨て牌選択ヘルパ (CPU用)。
 * 14枚 (meld_count 面子確定済みなら 14-3*meld_count 枚) から 1枚切るとき、
 * 「切った後のシャンテン最小、次いで受け入れ (シャンテンを下げる牌) の
 * 総残り枚数最大、次いで孤立牌を優先」で選ぶ。
 * out_rank に切る牌 (0..8)、任意で out_shanten / out_ukeire に
 * 切った後のシャンテンと受け入れ総枚数を返す。
 * 戻り値: 成功 1。
 */
int mj_best_discard(const int counts[MJ_RANKS], int meld_count,
                    int *out_rank, int *out_shanten, int *out_ukeire);
int mj_best_discard_ex(const int counts[MJ_RANKS], int meld_count,
                       int max_copies,
                       int *out_rank, int *out_shanten, int *out_ukeire);

/*
 * 点数の表示整形。絶対値 100万未満は3桁区切り (例: 25,000)。
 * 100万以上1京未満は4桁区切りの単位表記 (万・億・兆。
 * 例: 100万 / 1572万8700 / 322億1225万4800 / 1兆0099万9900)。
 * 0 の桁群は省略し、下位の桁群は4桁にゼロ埋めするので値は正確に
 * 読める。1京 (10^16) 以上は長すぎるので指数表記 (有効数字3桁、
 * 例: 1.95×10^34)。負数は先頭に '-'。戻り値は書いた文字数
 * (終端 NUL を含まない)。buf が足りなければ切り詰める。
 */
int mj_format_points(char *buf, size_t buf_size, MjPoints points);

/* 役1つの翻数 (結果画面の役一覧用)。menzen は門前かどうかで
 * 食い下がり (清一色6->5、一気通貫2->1、純チャン3->2、混チャン2->1)
 * を切り替える。役満役は13、ダブル役満役 (四暗刻単騎・純正九蓮) は26。
 * 数え役満は単独の役ではないので0を返す (表示は役満ラベルのみ)。
 * 青天井では全役の合計+ドラ類が EvalResult.han と一致し、通常の
 * 役満では役満役だけの合計が han (13x倍数) と一致する。 */
int mj_yaku_han(unsigned bit, int menzen);

/* 役満役 (数え役満含む) なら 1。結果画面で通常時に一般役を
 * 表示しない判定に使う。 */
int mj_yaku_is_yakuman(unsigned bit);

/* 結果画面で一般役・ローカル通常役・自作通常役・ドラ類を表示するか。
 * 通常計算の真の役満では表示しないが、数え役満は構成役の積み上げが
 * 本体なので、青天井・通常計算のどちらでも構成役を表示する
 * (2026-12-24 本人指示「数え役満の場合も何の役があったか言うように」)。 */
int mj_result_show_general_yaku(const MjEvalResult *r);

/* 結果画面の役一覧に「数え役満」の行を出すか。数え役満は役では
 * ないので常に出さない。構成役と合計「13翻以上」、右下ラベル
 * 「数え役満」で示す (2026-12-25 本人指摘「1マス占領する」、
 * 2026-12-26 本人指摘「役みたいに表示されている」)。 */
int mj_result_show_kazoe_row(const MjEvalResult *r);

/* 結果画面の役満倍数。青天井は合計翻数で数える (26翻=ダブル役満、
 * 39翻=トリプル役満)。通常計算は yakuman_count のまま。
 * 役満でなければ0、青天井でマイナス込み13翻未満の役満は1。 */
int mj_result_yakuman_mult(const MjEvalResult *r);

/* 結果画面右下のラベル (満貫/跳満/倍満/三倍満/数え役満/○○役満)。
 * 青天井でも「青天井」「役満＋一般役」とは出さず、合計翻数で
 * 決める: 26翻以上はダブル役満等、13〜25翻は数え役満 (数え) /
 * 役満 (真の役満+一般役)、役満未満は満貫〜三倍満、満貫未満は
 * 空文字列 (2026-12-25 本人仕様)。buf は32バイト以上推奨。 */
const char *mj_result_limit_name(const MjEvalResult *r,
                                 char *buf, size_t buf_size);

/* ローカル役1つの翻数 (結果画面の役一覧用)。一色三順は食い下がり
 * (3->2)。役満役は13、大七星は26。 */
int mj_local_yaku_han(MjLocalMask bit, int menzen);

/* ローカル役が役満役なら 1 */
int mj_local_yaku_is_yakuman(MjLocalMask bit);

/*
 * 結果画面の役一覧プレート配置 (上画面400x240)。
 * プレートは x16 y110 w368 h122、役行の領域は内側 x34..366 の
 * y116..200 (高さ84px)。行数が増えたら2列化し、さらに増えたら
 * 行ピッチと文字スケールを比例して縮める。文字の高さは同梱
 * フォントの実寸 (scale 1.0 で約31px) に対して pitch 以下に
 * 収まるよう scale <= pitch/34 とするので、役数が何行になっても
 * 行同士が重ならずプレートからはみ出さない (自作役名など将来の
 * 役追加でも同じ)。列の右端は x366 以内。
 */
typedef struct {
    int cols;           /* 1 or 2 */
    int rows_per_col;   /* 1列あたりの行数 */
    float pitch;        /* 行ピッチ (px) */
    float scale;        /* 役名・翻数の文字スケール */
    float col_x[2];     /* 各列の左端 */
    float col_w;        /* 1列の幅 (翻数は右端に右寄せ) */
} MjResultPlateLayout;
int mj_result_plate_layout(int row_count, MjResultPlateLayout *out);

/*
 * 副露の横向き牌の描画原点。牌画像は 42x56 (幅w・高さh=w*4/3) で、
 * 描画は矩形 (w x h) の中心で90度回転するため、実際に占有する
 * 矩形は (h x w) になり中心も同じ。横向き牌の占有矩形の左端を
 * slot_x、底辺を縦向き牌の底辺 (y+h) に揃えるための原点を返す。
 * 補正なしで (slot_x, y+h-w) に描くと左へ (h-w)/2 はみ出して
 * 隣の牌に重なり、底辺も (h-w)/2 下へずれる。
 */
void mj_sideways_tile_origin(float slot_x, float y, float w,
                             float *out_x, float *out_y);

/* 色名 ("man"/"pin"/"sou") を返す。表示用 */
const char *mj_suit_name(MjSuit suit);

#ifdef __cplusplus
}
#endif

#endif /* MAHJONG_H */
