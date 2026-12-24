/*
 * shanten34.h - 通常麻雀34種のシャンテン計算 (C99, 3DS非依存)
 *
 * 牌番号: 0-8 萬子1-9 / 9-17 筒子1-9 / 18-26 索子1-9 /
 *         27 東 28 南 29 西 30 北 31 白 32 發 33 中
 * (core/simscore.h と同じ番号付け)
 *
 * 何切るの初級 (通常34種) と三麻版で使う。対局core (1色36枚) の
 * mj_shanten とは分離する。
 */
#ifndef MJ_SHANTEN34_H
#define MJ_SHANTEN34_H

#ifdef __cplusplus
extern "C" {
#endif

#define MJ_TILES34 34

/* 通常形だけのシャンテン。meld_count は確定面子数 (0..4)。
 * counts は門前部分。和了形は -1。範囲外入力は 8。 */
int mj_shanten34_normal(const int counts[MJ_TILES34], int meld_count);

/* 七対子だけのシャンテン (門前前提) */
int mj_shanten34_chiitoi(const int counts[MJ_TILES34]);

/* 国士無双だけのシャンテン (門前前提) */
int mj_shanten34_kokushi(const int counts[MJ_TILES34]);

/* 通常形・七対子・国士無双の最小値 (後2者は meld_count==0 のみ)。
 * 結果はキャッシュするので同じ手牌の再評価はほぼ0になる。 */
int mj_shanten34(const int counts[MJ_TILES34], int meld_count);

#ifdef __cplusplus
}
#endif

#endif /* MJ_SHANTEN34_H */
