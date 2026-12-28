/*
 * gacha.h - 雀玉ガチャ (v1.28.0、モックv2/GACHA-DESIGN.md 準拠)
 *
 * 課金なし。通貨は「雀玉」。景品172個 (ボイス9/牌37/ボタン29/称号38/
 * CPU22/卓37。v1.28.16で44個追加、つくよみちゃん1声含む)、排出率 UR0.5/SSR3/SR12/R34.5/N50%、10連の10枠目は
 * SR以上確定、100連でSSR以上確定 (天井)、UR枠の50%はピックアップ、
 * 300連ごとに好きなURと交換できる。重複は雀玉へ変換する。
 * 景品IDは連番固定 (所持ビット互換のため並び替え・削除をしない)。
 * CPUキャラ22個は v1.28.4 で景品から外した (強さ設定で変えられる
 * ため)。IDと所持ビットは互換のため残し、排出・一覧・所持数
 * からは除外する。所持していた分は読み込み時に雀玉で補填する。
 * ボイス所持は設定 voice_owned が正本で、ここでは状態に写して扱い、
 * UI側が両方を保存する。
 */
#ifndef GACHA_H
#define GACHA_H

#include <stdint.h>
#include <stddef.h>

#define GACHA_PRIZE_COUNT 172
#define GACHA_ACTIVE_PRIZE_COUNT 150 /* CPU22個を除いた現行景品数 */
#define GACHA_JANTAMA_MAX 999999
#define GACHA_SINGLE_COST 100
#define GACHA_TEN_COST 1000
#define GACHA_PITY_LIMIT 100     /* SSR以上確定までの連数 */
#define GACHA_EXCHANGE_PULLS 300 /* UR交換までの連数 */

typedef enum {
    GACHA_KIND_VOICE = 0,
    GACHA_KIND_TILE,
    GACHA_KIND_BUTTON,
    GACHA_KIND_TITLE,
    GACHA_KIND_CPU,
    GACHA_KIND_FELT,
    GACHA_KIND_COUNT
} GachaKind;

typedef enum {
    GACHA_RARITY_N = 0,
    GACHA_RARITY_R,
    GACHA_RARITY_SR,
    GACHA_RARITY_SSR,
    GACHA_RARITY_UR,
    GACHA_RARITY_COUNT
} GachaRarity;

typedef struct {
    int kind;          /* GachaKind */
    int rarity;        /* GachaRarity */
    const char *name;  /* 表示名 (ボイスは声の名前) */
    const char *desc;  /* 一覧・コレクションの説明 */
    int voice_id;      /* ボイス景品の声ID (0..9)、他は -1 */
    uint32_t rgb;      /* 牌/ボタン/卓の色替え用 0xRRGGBB */
    int attack;        /* CPU性格: 攻め 0..100 (他は50) */
    int defense;       /* CPU性格: 守り */
    int read;          /* CPU性格: 読み */
    int naki;          /* CPU性格: 鳴き */
    const char *quote; /* CPUの口癖 (他は "") */
} GachaPrize;

extern const GachaPrize g_gacha_prizes[GACHA_PRIZE_COUNT];
const char *gacha_kind_name(int kind);
const char *gacha_rarity_name(int rarity);
/* 排出率 (パーセント×10。UR=5 で 0.5%) */
int gacha_rarity_rate10(int rarity);
/* 重複変換で戻る雀玉 */
int gacha_refund(int rarity);
/* そのレアリティの景品数 */
int gacha_rarity_count(int rarity);

typedef struct {
    int jantama;          /* 残高 0..999999 */
    int pity;             /* SSR以上が出ていない連数 0..99 */
    int exchange_pulls;   /* UR交換カウンタ (300で交換可、交換で-300) */
    int total_pulls;      /* 累計連数 (統計用) */
    int pickup_id;        /* ピックアップ中のUR景品ID */
    uint64_t owned[3];    /* ボイス以外の所持ビット (景品ID 0..171) */
    int voice_owned;      /* ボイス所持マスク (設定と同期) */
    int equip[GACHA_KIND_COUNT]; /* 種類ごとの装備景品ID (-1=既定) */
    int cpu_per_seat;     /* 旧CPUキャラ設定 (互換のため残す) */
    int cpu_seat[3];      /* 旧CPUキャラ席設定 (互換のため残す) */
    int cpu_compensated;  /* CPU景品削除の補填済みか */
    int cpu_comp_paid;    /* 今回の読み込みで払った補填額 (保存しない) */
    uint32_t seed;        /* ガチャ専用乱数の種 */
    int daily;            /* デイリー最終取得日 YYYYMMDD */
} GachaState;

typedef struct {
    int prize_id;
    int is_new;   /* 新規入手なら1、重複なら0 */
    int refund;   /* 重複変換で戻った雀玉 (新規は0) */
} GachaResult;

void gacha_init(GachaState *s, uint32_t seed);
/* 雀玉を加算する (上限で切り捨て)。実際に増えた分を返す */
int gacha_add(GachaState *s, int amount);
/* 現行景品か (CPUキャラは対象外) */
int gacha_prize_active(int prize_id);
/* レアリティ順 (UR→N、同レアリティはID順) の景品ID一覧。
 * kind が -1 なら全種類、それ以外はその種類だけ。戻り値は件数 */
int gacha_sorted_ids(int *ids, int cap, int kind);
int gacha_is_owned(const GachaState *s, int prize_id);
int gacha_owned_count(const GachaState *s);
/* count=1 か 10 を引く。残高不足なら 0 を返して何もしない。
 * 成功時は消費・結果・所持・天井・種まで状態に確定済みで、
 * 呼び出し側は演出の前に保存すること。 */
int gacha_pull(GachaState *s, int count, GachaResult *out);
/* 300連交換: UR景品と交換する。条件を満たさなければ 0。
 * 既に所持していれば重複として変換玉が入る (is_new/refund に入る) */
int gacha_exchange_ur(GachaState *s, int prize_id, GachaResult *out);
/* 装備する。同じものをもう一度選ぶと既定 (-1) に戻る。
 * 戻り値は装備後の景品ID (-1=既定)。未所持は装備できない (-2) */
int gacha_toggle_equip(GachaState *s, int prize_id);
/* デイリー: today (YYYYMMDD) が保存日より後なら +200 して 1 */
int gacha_daily_bonus(GachaState *s, int today);

/* 保存形式 (テキスト)。書き出しは buf に入る分だけ、戻り値は長さ */
int gacha_serialize(const GachaState *s, char *buf, size_t cap);
void gacha_parse(GachaState *s, const char *text);

/* CPU性格の適用先 (旧CPU景品の互換用。現在は常に既定50)。
 * core/game.c・core/multi.c がプレイヤー番号で引く。 */
void gacha_set_cpu_personas(const int prize_ids[4]);
void gacha_cpu_persona(int player, int *attack, int *defense,
                       int *read, int *naki);

#endif
