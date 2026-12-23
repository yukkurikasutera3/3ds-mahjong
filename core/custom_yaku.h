/*
 * custom_yaku.h - 自作ローカル役 (条件ブロック型) 判定エンジン
 * (C99, 3DS非依存 / portable)。設計は CUSTOM-YAKU-DESIGN.md。
 *
 * 1役につき条件ブロックを最大4つまで積み、すべて満たしたら成立 (AND)。
 * 判定は「手牌の特徴量 (CustomFeatures)」に対する述語として書き、
 * 対局 core (mahjong.c、1色) と点数シミュレーション (simscore.c、全34種)
 * がそれぞれの分解結果から特徴量を埋めて同じ custom_yaku_match() を呼ぶ。
 *
 * 牌の番号は simscore と同じ: 0-8 萬子1-9 / 9-17 筒子1-9 /
 * 18-26 索子1-9 / 27 東 28 南 29 西 30 北 31 白 32 發 33 中。
 * 対局 core は使用色の位置に展開して渡す。
 */
#ifndef CUSTOM_YAKU_H
#define CUSTOM_YAKU_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CUSTOM_YAKU_MAX 32        /* 保存件数の上限 */
#define CUSTOM_YAKU_MAX_CONDS 4   /* 1役の条件ブロック上限 */

/* 条件ブロックの種類。p1/p2 の意味は種類ごとに下記のとおり。
 * count系 (順子/刻子/暗刻/槓子/色/副露の数) は p1=数、p2: 0=以上 1=ちょうど。 */
enum CustomCondType {
    CUSTOM_COND_FORM = 0,     /* 形: p1 0=通常形 1=七対子 2=国士無双 */
    CUSTOM_COND_SHUNTSU_COUNT,/* 順子の数 (count系) */
    CUSTOM_COND_PON_COUNT,    /* 刻子+槓子の数 (count系) */
    CUSTOM_COND_ANKOU_COUNT,  /* 暗刻の数 (暗槓含む、count系) */
    CUSTOM_COND_KAN_COUNT,    /* 槓子の数 (count系) */
    CUSTOM_COND_SAME_SHUNTSU, /* 同じ順子が p1 組以上 (p1: 2..4) */
    CUSTOM_COND_CONSEC_PON,   /* 同色で連続する刻子が p1 組以上 (連刻、p1: 2..4) */
    CUSTOM_COND_NUMBER_RANGE, /* 使う数字の範囲: p1 0=偶数のみ 1=奇数のみ
                                 2=2-8のみ 3=1・9のみ 4=3-7のみ
                                 5=1-5のみ 6=5-9のみ。字牌を含むと不成立 */
    CUSTOM_COND_NUMBER_TOTAL, /* 特定の数字の合計枚数: p1 1..9=その数字
                                 (全色合計), 10=1・9合計。
                                 p2 符号付き閾値: 正=その枚数以上,
                                 負=絶対値以下 */
    CUSTOM_COND_TILE_INCLUDE, /* 特定の牌: p1 牌0..33, p2 1=含む 0=含まない */
    CUSTOM_COND_HONORS,       /* 字牌: p1 1=含む 0=含まない */
    CUSTOM_COND_SUIT_COUNT,   /* 色の数 (萬筒索のうち使う色数、count系。
                                 字牌は色に数えない) */
    CUSTOM_COND_TSUMO_RON,    /* p1 1=ツモのみ 0=ロンのみ */
    CUSTOM_COND_MENZEN,       /* p1 1=門前のみ 0=鳴き必須 (副露あり) */
    CUSTOM_COND_MELD_COUNT,   /* 副露の数 (暗槓含む、count系) */
    CUSTOM_COND_RIICHI,       /* リーチ中のみ (パラメータなし) */
    CUSTOM_COND_WAIT,         /* 待ちの形: p1 0=単騎 1=双碰 2=両面
                                 3=辺張 4=嵌張 */
    CUSTOM_COND_SITUATION,    /* 状況: p1 0=海底 1=河底 2=嶺上 3=一発 */
    CUSTOM_COND_EXISTING_YAKU,/* 既存役と同時成立: p1 0..29=MJ_YAKU_* の
                                 ビット位置, 100..155=ローカル役
                                 (100+MJ_LOCAL_* のビット位置) */
    CUSTOM_COND_COUNT
};

/* 待ちの形 (CUSTOM_COND_WAIT の p1 / CustomFeatures.wait) */
enum {
    CUSTOM_WAIT_TANKI = 0,    /* 単騎 */
    CUSTOM_WAIT_SHANPON = 1,  /* 双碰 */
    CUSTOM_WAIT_RYANMEN = 2,  /* 両面 */
    CUSTOM_WAIT_PENCHAN = 3,  /* 辺張 */
    CUSTOM_WAIT_KANCHAN = 4   /* 嵌張 */
};

/* 形 (CUSTOM_COND_FORM の p1 / CustomFeatures.form) */
enum {
    CUSTOM_FORM_NORMAL = 0,   /* 通常形 (4面子1雀頭) */
    CUSTOM_FORM_CHIITOI = 1,  /* 七対子 */
    CUSTOM_FORM_KOKUSHI = 2   /* 国士無双 */
    /* CustomFeatures.form が -1 のときは上記以外の特殊形
       (十三不塔など、simscore のみ)。FORM 条件とは一致しない */
};

/* 状況フラグ (CustomFeatures.situation_flags のビット) */
enum {
    CUSTOM_SIT_HAITEI = 1 << 0,  /* 海底摸月 */
    CUSTOM_SIT_HOUTEI = 1 << 1,  /* 河底撈魚 */
    CUSTOM_SIT_RINSHAN = 1 << 2, /* 嶺上開花 */
    CUSTOM_SIT_IPPATSU = 1 << 3  /* 一発 */
};

typedef struct {
    int type;   /* enum CustomCondType */
    int p1, p2; /* パラメータ (種類ごとの意味は上記) */
} CustomCond;

typedef struct {
    char name[64];     /* UTF-8。空可 (UI 側で「自作役N」を自動で付ける) */
    int han;           /* -12..-1, 1..12。役満のときは 0 */
    int yakuman_mult;  /* 0=通常翻, 1..4=役満倍数 (han と排他) */
    int enabled;       /* 使用する 1 / しない 0 */
    int cond_count;    /* 1..CUSTOM_YAKU_MAX_CONDS */
    CustomCond conds[CUSTOM_YAKU_MAX_CONDS];
    int example[14];   /* 成立例手牌 (牌0..33、-1=なし)。表示用 */
    int example_win;   /* 成立例の和了牌の位置 0..13、無ければ -1 */
} CustomYaku;

/*
 * 手牌の特徴量。解釈 (面子分解) ごとに作る。
 * counts は槓子を4枚として数える (対局 core / simscore とも同じ)。
 * groups は通常形の4面子。七対子・国士・特殊形では group_count=0。
 * groups[].closed は暗刻 (刻子) / 門前部分の面子 (順子) なら1、
 * 明刻・明槓・チーなら0。meld は副露由来 (暗槓含む) なら1。
 * pair_tile は雀頭 (七対子・特殊形では -1)。
 * yaku_mask / local_mask はこの解釈で成立した既存役
 * (MJ_YAKU_* / MJ_LOCAL_* のビット。数え役満ビットは含まない)。
 */
typedef struct {
    int form;              /* CUSTOM_FORM_*、特殊形は -1 */
    struct {
        int kind;          /* 0=順子 (tile は先頭) 1=刻子・槓子 */
        int tile;          /* 牌 0..33 */
        int closed;        /* 暗刻 / 門前部分なら 1 */
        int kan;           /* 槓子なら 1 */
        int meld;          /* 副露由来なら 1 */
    } groups[4];
    int group_count;
    int pair_tile;
    int counts[34];
    int wait;              /* CUSTOM_WAIT_* */
    int menzen;            /* 門前 (暗槓のみ含む) なら 1 */
    int is_tsumo;
    int riichi;            /* リーチが有効な状態なら 1 */
    int meld_count;        /* 副露数 (暗槓含む) */
    int open_meld_count;   /* 暗槓を除く副露数 */
    int situation_flags;   /* CUSTOM_SIT_* の OR */
    unsigned yaku_mask;    /* MJ_YAKU_* */
    uint64_t local_mask;   /* MJ_LOCAL_* */
} CustomFeatures;

/*
 * 条件がすべて満たされるか。enabled は見ない (呼び出し側で判定する)。
 * 未知の条件種類を含む役は成立しない。
 */
int custom_yaku_match(const CustomYaku *y, const CustomFeatures *f);

/*
 * 役の定義として妥当か。名前は空可 (改行・終端なしは不可)。
 * han は -12..-1 / 1..12、yakuman_mult は 1..4 で排他、
 * cond_count は 1..4、各条件のパラメータ範囲を検証する。
 * 未知の条件種類は不可 (保存ファイル読み込みでは使用しない状態で
 * 保持する扱いのため、parse 側で特別扱いする)。
 */
int custom_yaku_valid(const CustomYaku *y);

/*
 * 条件から日本語の説明文を生成する (例:
 * 「偶数の牌だけ・門前のみで和了すると成立します（3翻）。」)。
 * buf_size に収まるよう切り詰める。buf が NULL / buf_size=0 なら何もしない。
 */
void custom_yaku_describe(const CustomYaku *y, char *buf, size_t buf_size);

/* 条件ブロック種類の短い名前 (編集画面の一覧用)。未知の種類は「不明」 */
const char *custom_cond_type_name(int type);

/*
 * 条件を満たす和了形14枚を探索し、example / example_win を埋める。
 * out_or_same は y と同じポインタでもよい (その場合は上書き)。
 * suit_hint: 0=萬 1=筒 2=索 -1=任意。その色を優先して探す
 * (条件が多色・字牌を要する場合はその範囲で探す)。
 * 状況・門前・ツモ/ロン・リーチ・既存役の条件も考慮する
 * (既存役は基本役を自前判定できる範囲。判定できない役や、
 * 物理的に両立しない条件の組み合わせでは見つからないことがある)。
 * 見つかれば 1、見つからなければ example を全て -1、
 * example_win を -1 にして 0 を返す (他の項目は out へコピーする)。
 */
int custom_yaku_find_example(const CustomYaku *y, int suit_hint,
                             CustomYaku *out_or_same);

/*
 * 保存形式 (DESIGN §7) の読み書き。
 *   version=1
 *   count=N
 *   yaku_begin
 *   name=...
 *   han=... / yakuman=... / enabled=...
 *   cond=種類,p1,p2        (最大4行)
 *   example=牌,牌,...      (14個)
 *   example_win=位置
 *   yaku_end
 * parse: 壊れた役 (範囲外・形式不正) は読み飛ばし、読み込めた件数を返す。
 * 未知の条件種類を含む役は削除せず enabled=0 で保持する (§7)。
 * max 件を超えた分は読み捨てる。
 * serialize: 書いた長さ (終端 NUL を含まない) を返す。
 * buf が不足する場合は -1 (buf[0] は '\0' になる)。
 */
int custom_yaku_parse(const char *text, CustomYaku *out, int max);
int custom_yaku_serialize(const CustomYaku *yaku, int count,
                          char *buf, size_t buf_size);

#ifdef __cplusplus
}
#endif

#endif /* CUSTOM_YAKU_H */
