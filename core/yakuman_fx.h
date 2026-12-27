/*
 * yakuman_fx.h - 役満チャンス/確定演出の表示ラッチ (C99, 3DS非依存)
 *
 * 同じ聴牌が続いている間は、同じ段階の演出を繰り返し出さない。
 * チャンス (1) から確定 (2) への格上げ時だけは、聴牌継続中でも
 * 1回出す。確定からチャンスへ下がっても、再び確定へ上がっても
 * 同じ聴牌の間は出さない。聴牌を外したらラッチを戻し、入り直したら
 * また出す。
 */
#ifndef YAKUMAN_FX_H
#define YAKUMAN_FX_H

typedef struct {
    int shown_level; /* この聴牌で表示済みの最高段階 (0/1/2) */
} YakumanFxLatch;

static inline void yakuman_fx_reset(YakumanFxLatch *latch)
{
    if (latch) latch->shown_level = 0;
}

/* 捨て牌総数の減少が「局が変わった」合図かどうか。
 * 鳴かれると河から鳴いた牌が取り除かれて総数が1減るので、
 * 1減っただけでは局変わりとみなさない (受付番号4: 相手に
 * 鳴かれると確定/チャンスがまた出てくる不具合の真因)。
 * 局が変われば総数はほぼ0へ大きく減る。 */
static inline int yakuman_fx_discard_drop_is_new_round(int prev_total,
                                                       int total)
{
    return total < prev_total - 1;
}

/* tenpai_status: 1=聴牌 (13枚相当), 0=聴牌でない (13枚相当),
 * -1=判定保留 (ツモ直後の14枚相当など。聴牌継続として扱い、
 * ラッチは戻さず表示もしない)。
 * state: 0=なし 1=役満チャンス 2=役満確定。
 * 戻り値は今回表示する段階 (0=表示しない)。 */
static inline int yakuman_fx_update(YakumanFxLatch *latch,
                                    int tenpai_status, int state)
{
    if (!latch) return 0;
    if (tenpai_status == 0) {
        latch->shown_level = 0;
        return 0;
    }
    if (tenpai_status < 0) return 0;
    if (state > latch->shown_level) {
        latch->shown_level = state;
        return state;
    }
    return 0;
}

#endif /* YAKUMAN_FX_H */
