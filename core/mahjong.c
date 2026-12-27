/*
 * mahjong.c - 3DS麻雀 ロジック核 v0 実装 (C99)
 * 仕様は mahjong.h と SPEC.md を参照。
 */
#include <stdio.h>
#include <string.h>
#include "mahjong.h"
#include "simscore.h"   /* 字牌入り和了の評価委譲 */

/* 境界漏れ硬化 (v1.18.2): 不変条件が壊れた入力でも増幅させない。
 * counts は各0..4、meld_count は0..4 が前提で、範囲外は安全な値を返す。 */
static int counts_valid(const int counts[MJ_RANKS])
{
    int i;
    if (!counts) return 0;
    for (i = 0; i < MJ_RANKS; i++)
        if (counts[i] < 0 || counts[i] > MJ_COPIES_MAX) return 0;
    return 1;
}
static int meld_count_valid(int meld_count)
{
    return meld_count >= 0 && meld_count <= 4;
}

int mj_tile_total(const int counts[MJ_RANKS])
{
    int i, s = 0;
    if (!counts) return 0;
    for (i = 0; i < MJ_RANKS; i++) {
        int v = counts[i];
        if (v < 0) v = 0;
        if (v > 100) v = 100;   /* 桁あふれ防止の飽和 */
        s += v;
    }
    return s;
}

const char *mj_suit_name(MjSuit suit)
{
    switch (suit) {
    case MJ_SUIT_MAN: return "man";
    case MJ_SUIT_PIN: return "pin";
    case MJ_SUIT_SOU: return "sou";
    }
    return "?";
}


/* ------------------------------------------------------------------ */
/* 128bit点数 (MjPoints) と点数表示                                    */
/* ------------------------------------------------------------------ */

MjPoints mj_points_from_ll(long long v)
{
    MjPoints r;
    r.hi = v < 0 ? -1 : 0;
    r.lo = (uint64_t)v;
    return r;
}

int mj_points_cmp(MjPoints a, MjPoints b)
{
    if (a.hi != b.hi) return a.hi < b.hi ? -1 : 1;
    if (a.lo != b.lo) return a.lo < b.lo ? -1 : 1;
    return 0;
}

int mj_points_eq_ll(MjPoints a, long long v)
{
    return mj_points_cmp(a, mj_points_from_ll(v)) == 0;
}

static MjPoints points_max(void)
{
    MjPoints r; r.hi = INT64_MAX; r.lo = UINT64_MAX; return r;
}
static MjPoints points_min(void)
{
    MjPoints r; r.hi = INT64_MIN; r.lo = 0; return r;
}

MjPoints mj_points_add(MjPoints a, MjPoints b)
{
    /* 飽和判定は符号付き加算が溢れる前に、符号なし演算で行う。
     * 同符号同士で結果の符号が反転したら頭打ち。 */
    MjPoints r;
    uint64_t carry, hi_u;
    int sign_a = a.hi < 0, sign_b = b.hi < 0, sign_r;
    r.lo = a.lo + b.lo;
    carry = (r.lo < a.lo) ? 1 : 0;
    hi_u = (uint64_t)a.hi + (uint64_t)b.hi + carry;
    sign_r = (hi_u >> 63) != 0;
    if (sign_a == sign_b && sign_r != sign_a)
        return sign_a ? points_min() : points_max();
    memcpy(&r.hi, &hi_u, sizeof(r.hi));
    return r;
}

static MjPoints points_neg(MjPoints a)
{
    MjPoints r;
    uint64_t hi_u;
    r.lo = ~a.lo + 1;
    hi_u = ~(uint64_t)a.hi + (r.lo == 0 ? 1 : 0);
    memcpy(&r.hi, &hi_u, sizeof(r.hi));
    return r;
}

MjPoints mj_points_sub(MjPoints a, MjPoints b)
{
    if (mj_points_cmp(b, points_min()) == 0)
        return a.hi >= 0 ? points_max() : mj_points_add(a, points_max());
    return mj_points_add(a, points_neg(b));
}

MjPoints mj_points_add_ll(MjPoints a, long long v)
{
    return mj_points_add(a, mj_points_from_ll(v));
}

/* 非負の MjPoints を小さい正整数で割る。商を返し、余りを *rem へ */
static MjPoints points_divmod_small(MjPoints a, unsigned int d,
                                    unsigned int *rem)
{
    /* 32bitずつ4段で割る */
    uint64_t limbs[4];
    uint64_t q[4];
    uint64_t cur = 0;
    int i;
    MjPoints r;
    limbs[3] = (uint64_t)a.hi >> 32;
    limbs[2] = (uint64_t)a.hi & 0xffffffffULL;
    limbs[1] = a.lo >> 32;
    limbs[0] = a.lo & 0xffffffffULL;
    for (i = 3; i >= 0; i--) {
        cur = (cur << 32) | limbs[i];
        q[i] = cur / d;
        cur %= d;
    }
    r.hi = (int64_t)((q[3] << 32) | q[2]);
    r.lo = (q[1] << 32) | q[0];
    if (rem) *rem = (unsigned int)cur;
    return r;
}

/* 非負の MjPoints に小さい正整数を掛ける (飽和) */
static MjPoints points_mul_small(MjPoints a, unsigned int m)
{
    uint64_t limbs[4];
    if (a.hi < 0) return a;   /* 本関数は非負専用 (呼び出し側の前提) */
    uint64_t carry = 0;
    int i;
    MjPoints r;
    limbs[0] = a.lo & 0xffffffffULL;
    limbs[1] = a.lo >> 32;
    limbs[2] = (uint64_t)a.hi & 0xffffffffULL;
    limbs[3] = (uint64_t)a.hi >> 32;
    for (i = 0; i < 4; i++) {
        uint64_t cur = limbs[i] * m + carry;
        limbs[i] = cur & 0xffffffffULL;
        carry = cur >> 32;
    }
    if (carry || limbs[3] >= 0x80000000ULL) return points_max();
    r.lo = limbs[0] | (limbs[1] << 32);
    r.hi = (int64_t)(limbs[2] | (limbs[3] << 32));
    return r;
}

struct FmtBuf { char *buf; size_t size; size_t len; };

static void fmt_putc(struct FmtBuf *f, char ch)
{
    if (f->len + 1 < f->size) f->buf[f->len] = ch;
    f->len++;
}

static void fmt_puts(struct FmtBuf *f, const char *s)
{
    while (*s) fmt_putc(f, *s++);
}

/* 0..9999 を出す。pad=1 なら4桁ゼロ埋め */
static void fmt_group(struct FmtBuf *f, unsigned int v, int pad)
{
    char tmp[4];
    int n = 0, i;
    if (v == 0) tmp[n++] = '0';
    while (v > 0) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
    if (pad) for (i = n; i < 4; i++) fmt_putc(f, '0');
    for (i = n - 1; i >= 0; i--) fmt_putc(f, tmp[i]);
}

int mj_format_points(char *buf, size_t buf_size, MjPoints points)
{
    /* 4桁ごとの単位 (10^4=万 から極=10^48 まで)。128bitの範囲では
       澗 (10^36) までしか出ないが、表は極まで用意する。 */
    static const char *units[] = {
        "", "万", "億", "兆", "京", "垓", "秭", "穰",
        "溝", "澗", "正", "載", "極"
    };
    struct FmtBuf f;
    MjPoints u;
    f.buf = buf; f.size = buf_size; f.len = 0;
    if (!buf || buf_size == 0) return 0;
    if (points.hi < 0) {
        fmt_putc(&f, '-');
        u = points_neg(points);
        if (u.hi < 0) u = points_max(); /* INT128_MIN の絶対値は表現不可 */
    } else {
        u = points;
    }
    if (mj_points_cmp(u, mj_points_from_ll(10000000000000000LL)) >= 0) {
        /* 1京 (10^16) 以上は単位表記が長すぎるので指数表記。
           例: 1.95×10^34 (有効数字3桁、四捨五入) */
        char digits[40];
        int nd = 0, exp, i;
        int mant[3];
        MjPoints t = u;
        while (mj_points_cmp(t, mj_points_from_ll(0)) > 0 && nd < 40) {
            unsigned int rem;
            t = points_divmod_small(t, 10, &rem);
            digits[nd++] = (char)('0' + rem);
        }
        /* digits は下位桁から。最上位3桁が仮数 */
        exp = nd - 1;
        mant[0] = digits[nd - 1] - '0';
        mant[1] = digits[nd - 2] - '0';
        mant[2] = digits[nd - 3] - '0';
        if (nd >= 4 && digits[nd - 4] >= '5') {
            i = 2;
            while (i >= 0 && mant[i] == 9) { mant[i] = 0; i--; }
            if (i < 0) { mant[0] = 1; exp++; }
            else mant[i]++;
        }
        fmt_putc(&f, (char)('0' + mant[0]));
        fmt_putc(&f, '.');
        fmt_putc(&f, (char)('0' + mant[1]));
        fmt_putc(&f, (char)('0' + mant[2]));
        fmt_puts(&f, "×10^");
        fmt_group(&f, (unsigned int)exp, 0);
    } else if (mj_points_cmp(u, mj_points_from_ll(1000000)) < 0) {
        /* 100万未満は3桁区切り */
        char tmp[8];
        int n = 0, i;
        unsigned int v = (unsigned int)u.lo;
        if (v == 0) tmp[n++] = '0';
        while (v > 0) { tmp[n++] = (char)('0' + (v % 10)); v /= 10; }
        for (i = n - 1; i >= 0; i--) {
            fmt_putc(&f, tmp[i]);
            if (i > 0 && i % 3 == 0) fmt_putc(&f, ',');
        }
    } else {
        /* 100万以上は4桁区切りの単位表記。0の桁群は省略 */
        unsigned int groups[13];
        int ng = 0, i, started = 0;
        while (mj_points_cmp(u, mj_points_from_ll(0)) > 0 && ng < 13) {
            unsigned int rem;
            u = points_divmod_small(u, 10000, &rem);
            groups[ng++] = rem;
        }
        for (i = ng - 1; i >= 0; i--) {
            if (groups[i] == 0) continue;
            fmt_group(&f, groups[i], started);
            fmt_puts(&f, units[i]);
            started = 1;
        }
    }
    buf[f.len < buf_size ? f.len : buf_size - 1] = '\0';
    return (int)(f.len < buf_size ? f.len : buf_size - 1);
}

/* ------------------------------------------------------------------ */
/* シャンテン計算                                                      */
/* ------------------------------------------------------------------ */

static int st_max_groups;   /* 完成させたい面子の数 = 4 - meld_count */
static int st_best;         /* 2*mentsu + taatsu + pair の最大値 */

static void shanten_dfs(int counts[MJ_RANKS], int mentsu, int taatsu, int pair,
                        int tiles_left)
{
    int i;
    /* 枝刈り: 残り牌が全部理想的に化けても現在の最良を超えられない枝は切る。
       残り牌の価値の上限は 面子(3枚で2) + 端数の搭子/雀頭(2枚で1)。 */
    {
        int bound = (tiles_left / 3) * 2 + ((tiles_left % 3) == 2 ? 1 : 0);
        if (2 * mentsu + taatsu + pair + bound <= st_best) return;
    }
    for (i = 0; i < MJ_RANKS; i++) {
        if (counts[i] > 0) break;
    }
    if (i == MJ_RANKS) {
        int t = taatsu;
        int v;
        if (mentsu + t > st_max_groups) t = st_max_groups - mentsu;
        if (t < 0) t = 0;
        v = 2 * mentsu + t + pair;
        if (v > st_best) st_best = v;
        return;
    }
    /* 刻子 */
    if (mentsu < st_max_groups && counts[i] >= 3) {
        counts[i] -= 3;
        shanten_dfs(counts, mentsu + 1, taatsu, pair, tiles_left - 3);
        counts[i] += 3;
    }
    /* 順子 */
    if (mentsu < st_max_groups && i <= 6 && counts[i + 1] > 0 && counts[i + 2] > 0) {
        counts[i]--; counts[i + 1]--; counts[i + 2]--;
        shanten_dfs(counts, mentsu + 1, taatsu, pair, tiles_left - 3);
        counts[i]++; counts[i + 1]++; counts[i + 2]++;
    }
    /* 雀頭 */
    if (!pair && counts[i] >= 2) {
        counts[i] -= 2;
        shanten_dfs(counts, mentsu, taatsu, 1, tiles_left - 2);
        counts[i] += 2;
    }
    /* 搭子 (面子+搭子が上限未満のときだけ意味がある) */
    if (mentsu + taatsu < st_max_groups) {
        if (counts[i] >= 2) {           /* 対子搭子 */
            counts[i] -= 2;
            shanten_dfs(counts, mentsu, taatsu + 1, pair, tiles_left - 2);
            counts[i] += 2;
        }
        if (i <= 7 && counts[i + 1] > 0) {  /* 両面/辺張搭子 */
            counts[i]--; counts[i + 1]--;
            shanten_dfs(counts, mentsu, taatsu + 1, pair, tiles_left - 2);
            counts[i]++; counts[i + 1]++;
        }
        if (i <= 6 && counts[i + 2] > 0) {  /* 嵌張搭子 */
            counts[i]--; counts[i + 2]--;
            shanten_dfs(counts, mentsu, taatsu + 1, pair, tiles_left - 2);
            counts[i]++; counts[i + 2]++;
        }
    }
    /* 孤立牌として捨てる */
    counts[i]--;
    shanten_dfs(counts, mentsu, taatsu, pair, tiles_left - 1);
    counts[i]++;
}

int mj_shanten_normal(const int counts_in[MJ_RANKS], int meld_count)
{
    int counts[MJ_RANKS];
    int i;
    if (!counts_valid(counts_in) || !meld_count_valid(meld_count))
        return 8;   /* 範囲外は最悪シャンテンとして扱う */
    for (i = 0; i < MJ_RANKS; i++) counts[i] = counts_in[i];
    st_max_groups = 4 - meld_count;
    st_best = 0;
    shanten_dfs(counts, 0, 0, 0, mj_tile_total(counts));
    /* 完成形: 2*(4-meld) + meld由来の分を合わせて 8 - best - 2*meld_count ではなく、
       meld 面子は既に 2*meld_count 分の価値を持つので:
       shanten = 8 - (2*meld_count + st_best) */
    return 8 - (2 * meld_count + st_best);
}

int mj_shanten_chiitoi(const int counts[MJ_RANKS])
{
    int i, pairs = 0, types = 0, shanten;
    if (!counts_valid(counts)) return 8;
    for (i = 0; i < MJ_RANKS; i++) {
        if (counts[i] > 0) types++;
        if (counts[i] >= 2) pairs++;
    }
    shanten = 6 - pairs;
    if (types < 7) shanten += 7 - types;
    return shanten;
}

/* シャンテン結果キャッシュ。描画のたびに同じ手牌を何十回も
 * 評価するため (アシストパネル/リーチ可否は毎フレーム再計算)、
 * counts を5進数で符号化してハッシュ表に覚える。衝突したら
 * 上書きするだけなので、間違った値を返すことはない。
 * 実測 (ホスト): アシストのおすすめ切りが約0.22ms/回から
 * 約0.01ms/回へ。初回計算の重さは変わらない。 */
#define SH_CACHE_SIZE 8192
static uint64_t sh_cache_key[SH_CACHE_SIZE];
static int8_t sh_cache_val[SH_CACHE_SIZE];
static uint8_t sh_cache_valid[SH_CACHE_SIZE];

int mj_shanten(const int counts[MJ_RANKS], int meld_count)
{
    int s, i;
    uint64_t key;
    uint32_t h;
    if (!counts_valid(counts) || !meld_count_valid(meld_count)) return 8;
    /* キャッシュキーは16種x9進数 (同種8枚まで) で一意になる。
       同種9枚以上 (各種枚数指定の対局) はキャッシュを使わない */
    for (i = 0; i < MJ_RANKS; i++)
        if (counts[i] > 8) break;
    if (i < MJ_RANKS) {
        s = mj_shanten_normal(counts, meld_count);
        if (meld_count == 0) {
            int c = mj_shanten_chiitoi(counts);
            if (c < s) s = c;
        }
        return s;
    }
    key = (uint64_t)meld_count;
    for (i = MJ_RANKS - 1; i >= 0; i--)
        key = key * 9u + (uint64_t)counts[i];
    h = (uint32_t)((key * 2654435761ull) >> 51);
    if (sh_cache_valid[h] && sh_cache_key[h] == key)
        return sh_cache_val[h];
    s = mj_shanten_normal(counts, meld_count);
    if (meld_count == 0) {
        int c = mj_shanten_chiitoi(counts);
        if (c < s) s = c;
    }
    sh_cache_valid[h] = 1;
    sh_cache_key[h] = key;
    sh_cache_val[h] = (int8_t)s;
    return s;
}

/* ------------------------------------------------------------------ */
/* 和了判定                                                            */
/* ------------------------------------------------------------------ */

/* counts の残りを面子だけで分解できるか (枚数チェックは呼び出し側) */
static int decompose_all(int counts[MJ_RANKS])
{
    int i;
    for (i = 0; i < MJ_RANKS; i++) {
        if (counts[i] > 0) break;
    }
    if (i == MJ_RANKS) return 1;
    if (counts[i] >= 3) {
        counts[i] -= 3;
        if (decompose_all(counts)) { counts[i] += 3; return 1; }
        counts[i] += 3;
    }
    if (i <= 6 && counts[i + 1] > 0 && counts[i + 2] > 0) {
        counts[i]--; counts[i + 1]--; counts[i + 2]--;
        if (decompose_all(counts)) { counts[i]++; counts[i + 1]++; counts[i + 2]++; return 1; }
        counts[i]++; counts[i + 1]++; counts[i + 2]++;
    }
    return 0;
}

static int is_chiitoi_form(const int counts[MJ_RANKS])
{
    int i, pairs = 0;
    for (i = 0; i < MJ_RANKS; i++) {
        if (counts[i] == 2) pairs++;
        else if (counts[i] != 0) return 0;
    }
    return pairs == 7;
}

int mj_waits_ex(const int counts[MJ_RANKS], int meld_count, int max_copies,
                int out_waits[MJ_RANKS])
{
    int c[MJ_RANKS];
    int r, n = 0;
    if (!out_waits) return 0;
    for (r = 0; r < MJ_RANKS; r++) out_waits[r] = 0;
    if (!counts_valid(counts) || !meld_count_valid(meld_count)) return 0;
    if (max_copies <= 0) max_copies = MJ_MAX_COPIES;
    if (max_copies > MJ_COPIES_MAX) max_copies = MJ_COPIES_MAX;
    for (r = 0; r < MJ_RANKS; r++) c[r] = counts[r];
    if (mj_tile_total(counts) != 13 - 3 * meld_count) return 0;
    for (r = 0; r < MJ_RANKS; r++) {
        if (c[r] >= max_copies) continue;
        c[r]++;
        if (mj_is_win(c, meld_count)) {
            out_waits[r] = 1;
            n++;
        }
        c[r]--;
    }
    return n;
}

int mj_waits(const int counts[MJ_RANKS], int meld_count,
             int out_waits[MJ_RANKS])
{
    return mj_waits_ex(counts, meld_count, MJ_MAX_COPIES, out_waits);
}

int mj_remaining_count_ex(const int visible[MJ_RANKS], int rank,
                          int max_copies)
{
    int left;
    if (!visible || rank < 0 || rank >= MJ_RANKS) return 0;
    if (max_copies <= 0) max_copies = MJ_MAX_COPIES;
    if (max_copies > MJ_COPIES_MAX) max_copies = MJ_COPIES_MAX;
    left = max_copies - visible[rank];
    if (left < 0) return 0;
    if (left > max_copies) return max_copies;
    return left;
}

int mj_remaining_count(const int visible[MJ_RANKS], int rank)
{
    return mj_remaining_count_ex(visible, rank, MJ_MAX_COPIES);
}

int mj_is_chuuren_form(const int counts[MJ_RANKS])
{
    static const int base[MJ_RANKS] = {3, 1, 1, 1, 1, 1, 1, 1, 3};
    int i;
    if (!counts_valid(counts)) return 0;
    if (mj_tile_total(counts) != 14) return 0;
    for (i = 0; i < MJ_SUIT_RANKS; i++) {
        if (counts[i] < base[i]) return 0;
    }
    for (i = MJ_SUIT_RANKS; i < MJ_RANKS; i++)
        if (counts[i] > 0) return 0;   /* 字牌入りは九蓮ではない */
    return 1;
}

int mj_is_all_green(const int counts[MJ_RANKS])
{
    /* 緑牌は索子の 2,3,4,6,8 = 0-based で 1,2,3,5,7 と發 (rank14) */
    int i;
    if (!counts_valid(counts)) return 0;
    if (mj_tile_total(counts) == 0) return 0;
    for (i = 0; i < MJ_RANKS; i++) {
        if (counts[i] > 0 &&
            !(i == 1 || i == 2 || i == 3 || i == 5 || i == 7 || i == 14))
            return 0;
    }
    return 1;
}

int mj_is_win(const int counts_in[MJ_RANKS], int meld_count)
{
    int counts[MJ_RANKS];
    int i, p;
    if (!counts_valid(counts_in) || !meld_count_valid(meld_count)) return 0;
    if (mj_tile_total(counts_in) != 14 - 3 * meld_count) return 0;
    if (meld_count == 0 && is_chiitoi_form(counts_in)) return 1;
    for (i = 0; i < MJ_RANKS; i++) counts[i] = counts_in[i];
    for (p = 0; p < MJ_RANKS; p++) {
        if (counts[p] >= 2) {
            int work[MJ_RANKS];
            for (i = 0; i < MJ_RANKS; i++) work[i] = counts[i];
            work[p] -= 2;
            if (decompose_all(work)) return 1;
        }
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* 点数計算                                                            */
/* ------------------------------------------------------------------ */

static MjPoints ceil100_points(MjPoints v)
{
    unsigned int rem;
    MjPoints q = points_divmod_small(v, 100, &rem);
    if (rem) q = mj_points_add_ll(q, 1);
    return points_mul_small(q, 100);
}

/* 青天井の基本点: 符 × 2^(翻+2)。満貫打ち切りなし。
 * 役満は 13翻×倍数として扱う (呼び出し側で han に反映済み)。
 * キャップ (1澗) を超えたら飽和させる。 */
static MjPoints aotenjou_base(int han, int fu)
{
    MjPoints base = mj_points_from_ll(fu > 0 ? fu : 30);
    int i, n;
    if (han < 0) han = 0;
    if (han > 200) han = 200;
    n = han + 2;
    for (i = 0; i < n; i++) {
        base = points_mul_small(base, 2);
        if (mj_points_cmp(base, MJ_AOTENJOU_CAP) >= 0)
            return MJ_AOTENJOU_CAP;
    }
    return base;
}

static void compute_score(int han, int fu, int yakuman_count,
                          int is_dealer, int is_tsumo, int aotenjou,
                          MjEvalResult *r)
{
    MjPoints base;
    MjPoints zero = mj_points_from_ll(0);
    if (han < 0) han = 0;
    if (han > 200) han = 200;
    if (fu < 0) fu = 0;
    if (fu > 1000) fu = 1000;
    if (yakuman_count < 0) yakuman_count = 0;
    if (yakuman_count > 16) yakuman_count = 16;
    r->han = han;
    r->fu = fu;
    r->is_yakuman = yakuman_count > 0;
    r->yakuman_count = yakuman_count;
    r->aotenjou = !!aotenjou;
    r->ron_points = zero;
    r->tsumo_all = zero;
    r->tsumo_dealer_pay = zero;
    r->tsumo_child_pay = zero;
    r->total_points = zero;
    if (han <= 0) return;
    if (aotenjou) {
        /* 青天井: 満貫・跳満・倍満・役満の固定点を使わず計算式を伸ばす。
         * 符は最後まで効く (20符と40符で倍違う)。 */
        base = aotenjou_base(han, fu);
    } else if (yakuman_count > 0) base = mj_points_from_ll(8000LL * yakuman_count);
    else if (han >= 11) base = mj_points_from_ll(6000); /* 三倍満 */
    else if (han >= 8)  base = mj_points_from_ll(4000); /* 倍満 */
    else if (han >= 6)  base = mj_points_from_ll(3000); /* 跳満 */
    else if (han >= 5)  base = mj_points_from_ll(2000); /* 満貫 */
    else {
        long long b = (long long)fu << (2 + han);
        if (b > 2000) b = 2000;   /* 満貫 (4翻40符, 3翻70符など) */
        base = mj_points_from_ll(b);
    }
    if (is_tsumo) {
        if (is_dealer) {
            r->tsumo_all = ceil100_points(points_mul_small(base, 2));
            r->tsumo_dealer_pay = r->tsumo_all;
            r->tsumo_child_pay = r->tsumo_all;
            r->total_points = points_mul_small(r->tsumo_all, 3);
        } else {
            r->tsumo_dealer_pay = ceil100_points(points_mul_small(base, 2));
            r->tsumo_child_pay = ceil100_points(base);
            r->total_points = mj_points_add(r->tsumo_dealer_pay,
                points_mul_small(r->tsumo_child_pay, 2));
        }
    } else {
        r->ron_points = ceil100_points(
            points_mul_small(base, is_dealer ? 6 : 4));
        r->total_points = r->ron_points;
    }
    if (aotenjou && mj_points_cmp(r->total_points, MJ_AOTENJOU_CAP) > 0) {
        /* キャップ: 内訳も総額に合わせて頭打ちにする */
        r->total_points = MJ_AOTENJOU_CAP;
        if (mj_points_cmp(r->ron_points, MJ_AOTENJOU_CAP) > 0)
            r->ron_points = MJ_AOTENJOU_CAP;
        if (mj_points_cmp(r->tsumo_all, MJ_AOTENJOU_CAP) > 0)
            r->tsumo_all = MJ_AOTENJOU_CAP;
        if (mj_points_cmp(r->tsumo_dealer_pay, MJ_AOTENJOU_CAP) > 0)
            r->tsumo_dealer_pay = MJ_AOTENJOU_CAP;
        if (mj_points_cmp(r->tsumo_child_pay, MJ_AOTENJOU_CAP) > 0)
            r->tsumo_child_pay = MJ_AOTENJOU_CAP;
    }
}

MjPoints mj_total_points_ex(int han, int fu, int yakuman_count,
                            int is_dealer, int is_tsumo, int aotenjou)
{
    MjEvalResult r;
    memset(&r, 0, sizeof(r));
    if (yakuman_count < 0) yakuman_count = 0;
    if (yakuman_count > 16) yakuman_count = 16;
    if (aotenjou && yakuman_count > 0 && han < 13 * yakuman_count)
        han = 13 * yakuman_count;
    compute_score(han, fu, yakuman_count, is_dealer, is_tsumo, aotenjou, &r);
    return r.total_points;
}

MjPoints mj_total_points(int han, int fu, int yakuman_count,
                         int is_dealer, int is_tsumo)
{
    return mj_total_points_ex(han, fu, yakuman_count, is_dealer, is_tsumo, 0);
}

/* ------------------------------------------------------------------ */
/* 和了評価                                                            */
/* ------------------------------------------------------------------ */

/* 評価用の面子 (副露由来も含む) */
typedef struct {
    int kind;         /* MjGroupKind */
    int rank;
    int from_meld;    /* 副露由来なら 1 */
    int meld_closed;  /* 副露由来で暗刻扱い (暗槓) なら 1 */
    int is_kan;       /* 槓子なら 1 (符計算用) */
} EvalGroup;

enum { WAIT_TANKI, WAIT_SHANPON, WAIT_RYANMEN, WAIT_PENCHAN, WAIT_KANCHAN };

static const MjEvalContext *ev_ctx;
static int ev_is_menzen;
static int ev_all_green;    /* 緑一色構成か (副露含む) */
static int ev_chuuren;      /* 九蓮宝燈形か */
static int ev_junsei_chuuren; /* 純正九蓮宝燈 (13面待ち) か */
static MjEvalResult ev_best;
static int ev_found;        /* 役あり候補が見つかったか */
static int ev_full[MJ_RANKS]; /* 副露 (槓子は4枚) 込みの全牌枚数 */
static int ev_digit_sum;      /* ev_full の数字合計 (槓子は4枚分) */
static int ev_meld_count;     /* 副露数 (暗槓含む) */
static int ev_open_meld_count;/* 暗槓を除く副露数 */
static int ev_custom_count;   /* 有効範囲に丸めた自作役の件数 */
static int ev_custom_ok[CUSTOM_YAKU_MAX]; /* enabled かつ定義が妥当か */

static int ev_enabled(MjLocalMask bit)
{
    return (ev_ctx->local_yaku_mask & bit) != 0;
}

/* 全牌が allowed[] の数字だけで構成されているか */
static int full_only(const int allowed[MJ_RANKS])
{
    int i;
    for (i = 0; i < MJ_RANKS; i++)
        if (ev_full[i] > 0 && !allowed[i]) return 0;
    return 1;
}

/* 状況役 (通常形・七対子共通)。wait は WAIT_*、menzen は門前か */
static void eval_situational(int wait, int menzen, unsigned *mask,
                             MjLocalMask *local, int *han, int *yakuman)
{
    int renhou_awarded = 0;
    /* リーチ / オープンリーチ (置換: 通常リーチ翻と二重にしない) */
    if (ev_ctx->riichi && menzen) {
        if (ev_ctx->open_riichi && ev_enabled(MJ_LOCAL_OPEN_RIICHI)) {
            *local |= MJ_LOCAL_OPEN_RIICHI;
            *han += ev_ctx->double_riichi ? 3 : 2;
        } else if (ev_ctx->double_riichi) {
            *mask |= MJ_YAKU_DOUBLE_RIICHI; *han += 2;
        } else {
            *mask |= MJ_YAKU_RIICHI; *han += 1;
        }
    }
    if (ev_ctx->is_tsumo && menzen) { *mask |= MJ_YAKU_TSUMO; *han += 1; }
    /* 嶺上開花 / 連開花 (置換) / 五筒開花 (置換・最優先) */
    if (ev_ctx->is_tsumo && ev_ctx->rinshan) {
        if (ev_enabled(MJ_LOCAL_GOUPIN_KAIHOU) &&
            ev_ctx->suit == MJ_SUIT_PIN && ev_ctx->win_tile == 4) {
            *local |= MJ_LOCAL_GOUPIN_KAIHOU; *han += 5;
        } else if (ev_enabled(MJ_LOCAL_RENKAIHOU) &&
                   ev_ctx->consecutive_kan >= 2) {
            *local |= MJ_LOCAL_RENKAIHOU; *han += 2;
        } else {
            *mask |= MJ_YAKU_RINSHAN; *han += 1;
        }
    }
    if (ev_ctx->ippatsu && ev_ctx->riichi && menzen) {
        *mask |= MJ_YAKU_IPPATSU; *han += 1;
    }
    /* 槍槓 / 二索槍槓 (置換) */
    if (ev_ctx->chankan && !ev_ctx->is_tsumo) {
        if (ev_enabled(MJ_LOCAL_RYANSOU_CHANKAN) &&
            ev_ctx->suit == MJ_SUIT_SOU && ev_ctx->win_tile == 1) {
            *local |= MJ_LOCAL_RYANSOU_CHANKAN; *han += 5;
        } else {
            *mask |= MJ_YAKU_CHANKAN; *han += 1;
        }
    }
    /* 一筒摸月/九筒撈魚は海底/河底の上位役で、複合せず5翻に置き換わる */
    if (ev_ctx->haitei && ev_ctx->is_tsumo && !ev_ctx->rinshan) {
        if (ev_enabled(MJ_LOCAL_IPPIN) &&
            ev_ctx->suit == MJ_SUIT_PIN && ev_ctx->win_tile == 0) {
            *local |= MJ_LOCAL_IPPIN; *han += 5;
        } else { *mask |= MJ_YAKU_HAITEI; *han += 1; }
    }
    if (ev_ctx->houtei && !ev_ctx->is_tsumo && !ev_ctx->chankan) {
        if (ev_enabled(MJ_LOCAL_KYUUPIN) &&
            ev_ctx->suit == MJ_SUIT_PIN && ev_ctx->win_tile == 8) {
            *local |= MJ_LOCAL_KYUUPIN; *han += 5;
        } else { *mask |= MJ_YAKU_HOUTEI; *han += 1; }
    }
    if (ev_ctx->tenhou) { *mask |= MJ_YAKU_TENHOU; *yakuman += 1; }
    if (ev_ctx->chiihou) { *mask |= MJ_YAKU_CHIIHOU; *yakuman += 1; }
    if (ev_enabled(MJ_LOCAL_TSUBAME) &&
        !ev_ctx->is_tsumo && ev_ctx->tsubame_gaeshi) {
        *local |= MJ_LOCAL_TSUBAME; *han += 1;
    }
    if (ev_enabled(MJ_LOCAL_KANBURI) &&
        !ev_ctx->is_tsumo && ev_ctx->kanburi && !ev_ctx->chankan) {
        *local |= MJ_LOCAL_KANBURI; *han += 1;
    }
    /* 人和: 子の第1ツモ前ロン (鳴き・暗槓が入ったら不成立は
       呼び出し側で renhou を立てないことで保証する) */
    if (ev_enabled(MJ_LOCAL_RENHOU) &&
        !ev_ctx->is_tsumo && ev_ctx->renhou && !ev_ctx->is_dealer && menzen) {
        *local |= MJ_LOCAL_RENHOU; *yakuman += 1; renhou_awarded = 1;
    }
    /* 石の上にも三年: ダブルリーチ+海底摸月/河底撈魚 */
    if (ev_enabled(MJ_LOCAL_ISHINOU) &&
        menzen && ev_ctx->riichi && ev_ctx->double_riichi &&
        ((ev_ctx->is_tsumo && ev_ctx->haitei && !ev_ctx->rinshan) ||
         (!ev_ctx->is_tsumo && ev_ctx->houtei && !ev_ctx->chankan))) {
        *local |= MJ_LOCAL_ISHINOU; *yakuman += 1;
    }
    /* 頭槓和: 第1巡の槓からの嶺上和了。天和・地和・人和とは複合しない */
    if (ev_enabled(MJ_LOCAL_TOUKANHOU) && ev_ctx->first_turn_kan &&
        ev_ctx->is_tsumo && ev_ctx->rinshan &&
        !ev_ctx->tenhou && !ev_ctx->chiihou && !renhou_awarded) {
        *local |= MJ_LOCAL_TOUKANHOU; *yakuman += 1;
    }
    /* 八連荘: この和了が8連勝目以降 */
    if (ev_enabled(MJ_LOCAL_HACHIRENCHAN) && ev_ctx->win_streak >= 8) {
        *local |= MJ_LOCAL_HACHIRENCHAN; *yakuman += 1;
    }
    /* 欠牌和: 辺張/嵌張/単騎待ちで待ち牌が3枚以上見えている */
    if (ev_enabled(MJ_LOCAL_KEPPAIHOU) && ev_ctx->keppai_visible >= 3 &&
        (wait == WAIT_PENCHAN || wait == WAIT_KANCHAN ||
         wait == WAIT_TANKI)) {
        *local |= MJ_LOCAL_KEPPAIHOU; *han += 1;
    }
}

/* 牌集合で決まる手役 (通常形・七対子共通)。pair_rank は雀頭 (七対子は -1) */
static void eval_tileset(int pair_rank, unsigned *mask, MjLocalMask *local,
                         int *han, int *yakuman)
{
    /* 推不倒: 筒1234589 / 索245689 のみ */
    if (ev_enabled(MJ_LOCAL_TOIPUTAO)) {
        static const int pin_ok[MJ_RANKS] = {1,1,1,1,1,0,0,1,1};
        static const int sou_ok[MJ_RANKS] = {0,1,0,1,1,1,0,1,1};
        if ((ev_ctx->suit == MJ_SUIT_PIN && full_only(pin_ok)) ||
            (ev_ctx->suit == MJ_SUIT_SOU && full_only(sou_ok))) {
            *local |= MJ_LOCAL_TOIPUTAO; *han += 1;
        }
    }
    /* 断紅和: 筒248のみ / 索23468のみ。索は緑一色 (役満) が優先 */
    if (ev_enabled(MJ_LOCAL_TANFONHOU)) {
        static const int pin_ok[MJ_RANKS] = {0,1,0,1,0,0,0,1,0};
        static const int sou_ok[MJ_RANKS] = {0,1,1,1,0,1,0,1,0};
        if ((ev_ctx->suit == MJ_SUIT_PIN && full_only(pin_ok)) ||
            (ev_ctx->suit == MJ_SUIT_SOU && !ev_all_green &&
             full_only(sou_ok))) {
            *local |= MJ_LOCAL_TANFONHOU;
            *han += ev_is_menzen ? 3 : 2;
        }
    }
    /* 百万石: 萬子で数字合計100以上 (槓子は4枚分、ちょうど100も役満1倍) */
    if (ev_enabled(MJ_LOCAL_HYAKUMANGOKU) &&
        ev_ctx->suit == MJ_SUIT_MAN && ev_digit_sum >= 100) {
        *local |= MJ_LOCAL_HYAKUMANGOKU; *yakuman += 1;
    }
    /* 緑一色輪: 索子、雀頭5で他は全て緑牌 (5は雀頭の2枚のみ) */
    if (ev_enabled(MJ_LOCAL_RYUUIISOURIN) && ev_ctx->suit == MJ_SUIT_SOU &&
        pair_rank == 4 && ev_full[4] == 2) {
        static const int green_or5[MJ_RANKS] = {0,1,1,1,1,1,0,1,0};
        if (full_only(green_or5)) {
            *local |= MJ_LOCAL_RYUUIISOURIN; *yakuman += 1;
        }
    }
    /* 緑一色 / 純正緑一色 (ダブル役満化、通常緑一色と二重表示しない) */
    if (ev_all_green) {
        if (ev_enabled(MJ_LOCAL_JUNSEI_RYUU)) {
            *local |= MJ_LOCAL_JUNSEI_RYUU; *yakuman += 2;
        } else {
            *mask |= MJ_YAKU_RYUU; *yakuman += 1;
        }
    }
}

/* 自作役の判定結果 (解釈1件ぶん) */
typedef struct {
    uint32_t mask;      /* 成立した自作役のビット */
    int han;            /* 通常翻の自作役の合計 (マイナス含む) */
    int yakuman;        /* 役満の自作役の倍数合計 */
    int positive;       /* 正の自作役 (通常翻>0 または役満) があるか */
} CustomEval;

/* 解釈ごとに特徴量を作って自作役を判定する。
   groups は通常形の面子 (副露含む)、七対子では NULL。
   wait は WAIT_* (CUSTOM_WAIT_* と同じ並び)。 */
static void eval_custom(int form, const EvalGroup *groups, int ngroups,
                        int pair_rank, int wait, int win_slot,
                        unsigned mask, MjLocalMask local,
                        CustomEval *out)
{
    CustomFeatures f;
    int i;
    memset(out, 0, sizeof(*out));
    if (ev_custom_count <= 0) return;
    memset(&f, 0, sizeof(f));
    f.form = form;
    f.group_count = groups ? ngroups : 0;
    for (i = 0; i < f.group_count; i++) {
        const EvalGroup *g = &groups[i];
        f.groups[i].kind = g->kind == MJ_GROUP_SHUNTSU ? 0 : 1;
        f.groups[i].tile = (int)ev_ctx->suit * 9 + g->rank;
        f.groups[i].kan = g->is_kan;
        f.groups[i].meld = g->from_meld;
        if (g->kind == MJ_GROUP_SHUNTSU) {
            f.groups[i].closed = !(g->from_meld && !g->meld_closed);
        } else if (g->from_meld) {
            f.groups[i].closed = g->meld_closed;
        } else {
            /* ロンで完成した刻子は明刻扱い (暗刻判定と同じ) */
            f.groups[i].closed = (ev_ctx->is_tsumo || i != win_slot);
        }
    }
    f.pair_tile = pair_rank >= 0 ? (int)ev_ctx->suit * 9 + pair_rank : -1;
    for (i = 0; i < MJ_RANKS; i++)
        f.counts[(int)ev_ctx->suit * 9 + i] = ev_full[i];
    f.wait = wait;
    f.menzen = ev_is_menzen;
    f.is_tsumo = ev_ctx->is_tsumo;
    f.riichi = ev_ctx->riichi && ev_is_menzen;
    f.meld_count = ev_meld_count;
    f.open_meld_count = ev_open_meld_count;
    if (ev_ctx->haitei && ev_ctx->is_tsumo && !ev_ctx->rinshan)
        f.situation_flags |= CUSTOM_SIT_HAITEI;
    if (ev_ctx->houtei && !ev_ctx->is_tsumo && !ev_ctx->chankan)
        f.situation_flags |= CUSTOM_SIT_HOUTEI;
    if (ev_ctx->rinshan && ev_ctx->is_tsumo)
        f.situation_flags |= CUSTOM_SIT_RINSHAN;
    if (ev_ctx->ippatsu && ev_ctx->riichi && ev_is_menzen)
        f.situation_flags |= CUSTOM_SIT_IPPATSU;
    f.yaku_mask = mask;
    f.local_mask = local;
    for (i = 0; i < ev_custom_count; i++) {
        const CustomYaku *y;
        if (!ev_custom_ok[i]) continue;
        y = &ev_ctx->custom[i];
        if (!custom_yaku_match(y, &f)) continue;
        out->mask |= 1u << i;
        if (y->yakuman_mult > 0) {
            out->yakuman += y->yakuman_mult;
            out->positive = 1;
        } else {
            out->han += y->han;
            if (y->han > 0) out->positive = 1;
        }
    }
}

/* 候補の最終化: ドラ加算・数え役満・青天井・点数。
   han は既存役の翻合計 (ドラ前、自作役は含まない)。
   マイナス自作役の仕様 (DESIGN §4):
   - 正の役が最低1つ必要。役翻+ドラの合計0以下は和了不可
     (is_win=1, yaku/local マスク0, han=0。custom_mask/custom_han は
      成立分を残して理由を表示できるようにする)。
   - 通常役満はマイナスで崩れない (custom_mask には残し無効表示)。
   - 数え役満はマイナス込み合計13翻以上で成立し、割れたら通常計算。
   - 青天井は全加算。役満成立時は合計13翻未満でも is_yakuman を
     維持するが、合計0以下は和了不可。 */
static void finalize_candidate(unsigned mask, MjLocalMask local, int han,
                               int yakuman_count, int fu,
                               const CustomEval *custom, MjEvalResult *r)
{
    int dora_total = ev_ctx->dora_count + ev_ctx->uradora_count
                   + ev_ctx->aka_count;
    int total_yakuman = yakuman_count + custom->yakuman;
    int positive = mask != 0 || local != 0 || custom->positive ||
                   total_yakuman > 0;
    memset(r, 0, sizeof(*r));
    r->is_win = 1;
    r->custom_mask = custom->mask;
    r->custom_han = custom->han;
    if (ev_ctx->aotenjou) {
        int total = han + custom->han + 13 * total_yakuman + dora_total;
        if (!positive || total <= 0) return;    /* 和了不可 */
        han = total;
        yakuman_count = total_yakuman;
        if (yakuman_count == 0 && han >= 13) {
            mask |= MJ_YAKU_KAZOE;
            yakuman_count = 1;
        }
        compute_score(han, fu, yakuman_count, ev_ctx->is_dealer,
                      ev_ctx->is_tsumo, 1, r);
        r->is_win = 1;
        r->yaku_mask = mask;
        r->local_yaku_mask = local;
        r->custom_mask = custom->mask;
        r->custom_han = custom->han;
        r->dora_count = ev_ctx->dora_count;
        r->uradora_count = ev_ctx->uradora_count;
        r->aka_count = ev_ctx->aka_count;
        return;
    }
    if (total_yakuman > 0) {
        /* 通常役満: 一般役・ドラ・マイナス自作役は無効 */
        compute_score(13 * total_yakuman, fu, total_yakuman,
                      ev_ctx->is_dealer, ev_ctx->is_tsumo, 0, r);
        r->is_win = 1;
        r->yaku_mask = mask;
        r->local_yaku_mask = local;
        r->custom_mask = custom->mask;
        r->custom_han = custom->han;
        return;
    }
    han += custom->han + dora_total;
    if (!positive || han <= 0) return;          /* 和了不可 */
    if (han >= 13) {
        mask |= MJ_YAKU_KAZOE;
        yakuman_count = 1;
        han = 13;
    }
    compute_score(han, fu, yakuman_count, ev_ctx->is_dealer,
                  ev_ctx->is_tsumo, 0, r);
    r->is_win = 1;
    r->yaku_mask = mask;
    r->local_yaku_mask = local;
    r->custom_mask = custom->mask;
    r->custom_han = custom->han;
    r->dora_count = ev_ctx->dora_count;
    r->uradora_count = ev_ctx->uradora_count;
    r->aka_count = ev_ctx->aka_count;
}

static void consider_candidate(const MjEvalResult *r)
{
    if (!ev_found ||
        mj_points_cmp(r->total_points, ev_best.total_points) > 0 ||
        (mj_points_cmp(r->total_points, ev_best.total_points) == 0 &&
         (r->han > ev_best.han ||
          (r->han == ev_best.han &&
           (r->is_yakuman > ev_best.is_yakuman ||
            (r->is_yakuman == ev_best.is_yakuman &&
             r->fu > ev_best.fu)))))) {
        ev_best = *r;
        ev_found = 1;
    }
}


/* 候補1件を評価し、最良なら ev_best に残す */
static void eval_candidate(const EvalGroup *groups, int ngroups, int pair_rank,
                           int win_slot /* 0..ngroups-1: 面子, ngroups: 雀頭 */)
{
    int i;
    int wait;
    int ankou = 0;
    int all_shuntsu = 1, all_pon = 1, has_shuntsu = 0;
    int all_groups_terminal = 1;
    int is_tanyao = 1;
    int shuntsu_count_by_rank[MJ_RANKS];
    int pon_count_by_rank[MJ_RANKS];
    int open_meld_groups = 0;
    int dup_pairs = 0;
    int kan_count = 0;
    int issoku = 0;
    unsigned mask = 0;
    MjLocalMask local_mask = 0;
    int han = 0;
    int fu;
    int yakuman_count = 0;
    MjEvalResult r;

    for (i = 0; i < MJ_RANKS; i++) {
        shuntsu_count_by_rank[i] = 0;
        pon_count_by_rank[i] = 0;
    }

    /* 待ちの形 */
    if (win_slot == ngroups) {
        wait = WAIT_TANKI;
    } else if (groups[win_slot].kind == MJ_GROUP_PON) {
        wait = WAIT_SHANPON;
    } else {
        int pos = ev_ctx->win_tile - groups[win_slot].rank;
        if (pos == 1) wait = WAIT_KANCHAN;
        else if (pos == 0) wait = (groups[win_slot].rank == 6) ? WAIT_PENCHAN : WAIT_RYANMEN;
        else wait = (groups[win_slot].rank == 0) ? WAIT_PENCHAN : WAIT_RYANMEN;
    }

    /* 面子の集計 */
    for (i = 0; i < ngroups; i++) {
        const EvalGroup *g = &groups[i];
        int contains_terminal;
        if (g->from_meld && !g->meld_closed) open_meld_groups++;
        if (g->is_kan) kan_count++;
        if (g->kind == MJ_GROUP_SHUNTSU) {
            all_pon = 0;
            has_shuntsu = 1;
            shuntsu_count_by_rank[g->rank]++;
            contains_terminal = (g->rank == 0 || g->rank == 6);
            if (contains_terminal) is_tanyao = 0;
        } else {
            int is_ankou;
            all_shuntsu = 0;
            pon_count_by_rank[g->rank]++;
            contains_terminal = (g->rank == 0 || g->rank == 8);
            if (contains_terminal) is_tanyao = 0;
            if (g->from_meld) {
                is_ankou = g->meld_closed;
            } else {
                /* ロンで刻子待ちの和了牌の刻子は明刻扱い (v0 の簡略化: mahjong.h 参照) */
                is_ankou = (ev_ctx->is_tsumo || i != win_slot);
            }
            if (is_ankou) ankou++;
        }
        if (!contains_terminal) all_groups_terminal = 0;
    }
    if (!(pair_rank == 0 || pair_rank == 8)) all_groups_terminal = 0;
    if (pair_rank == 0 || pair_rank == 8) is_tanyao = 0;

    for (i = 0; i < MJ_RANKS; i++) dup_pairs += shuntsu_count_by_rank[i] / 2;

    /* ---- 状況役 ---- */
    eval_situational(wait, ev_is_menzen, &mask, &local_mask, &han,
                     &yakuman_count);

    /* 平和: 門前・全順子・両面待ち (役牌雀頭は字牌なしの本変種では不問) */
    if (ev_is_menzen && all_shuntsu && wait == WAIT_RYANMEN) {
        mask |= MJ_YAKU_PINFU; han += 1;
    }
    if (is_tanyao) { mask |= MJ_YAKU_TANYAO; han += 1; }
    /* 一色四順 (役満・門前) は一色三順/二盃口/一盃口と二重にしない。
       一色三順は一盃口の上位役で、複合しない */
    {
        int yonjun = 0;
        if (ev_enabled(MJ_LOCAL_ISSOKU_YONJUN) && ev_is_menzen) {
            for (i = 0; i < MJ_RANKS; i++)
                if (shuntsu_count_by_rank[i] >= 4) yonjun = 1;
        }
        if (yonjun) {
            local_mask |= MJ_LOCAL_ISSOKU_YONJUN; yakuman_count += 1;
        } else {
            if (ev_enabled(MJ_LOCAL_ISSOKU)) {
                for (i = 0; i < MJ_RANKS; i++)
                    if (shuntsu_count_by_rank[i] >= 3) issoku = 1;
            }
            if (issoku) {
                local_mask |= MJ_LOCAL_ISSOKU;
                han += ev_is_menzen ? 3 : 2;
            } else if (dup_pairs == 1) { mask |= MJ_YAKU_IIPEIKOU; han += 1; }
            else if (dup_pairs >= 2 && ev_is_menzen) {
                mask |= MJ_YAKU_RYANPEIKOU; han += 3;
            } else if (dup_pairs >= 2) { mask |= MJ_YAKU_IIPEIKOU; han += 1; }
        }
    }
    /* 五心通貫: 123・46・789 で5の嵌張待ち (一気通貫と複合) */
    if (ev_enabled(MJ_LOCAL_GOUSHIN) && wait == WAIT_KANCHAN &&
        ev_ctx->win_tile == 4 && win_slot < ngroups &&
        groups[win_slot].kind == MJ_GROUP_SHUNTSU &&
        groups[win_slot].rank == 3 &&
        shuntsu_count_by_rank[0] > 0 && shuntsu_count_by_rank[6] > 0) {
        local_mask |= MJ_LOCAL_GOUSHIN; han += 1;
    }
    /* 刻子系ローカル役。四連刻 (役満) は三連刻と二重にしない */
    {
        int suuren = 0;
        if (ev_enabled(MJ_LOCAL_SUURENKOU)) {
            for (i = 0; i + 3 < MJ_RANKS; i++)
                if (pon_count_by_rank[i] && pon_count_by_rank[i + 1] &&
                    pon_count_by_rank[i + 2] && pon_count_by_rank[i + 3])
                    suuren = 1;
        }
        if (suuren) {
            local_mask |= MJ_LOCAL_SUURENKOU; yakuman_count += 1;
        } else if (ev_enabled(MJ_LOCAL_SANRENKOU)) {
            for (i = 0; i + 2 < MJ_RANKS; i++) {
                if (pon_count_by_rank[i] && pon_count_by_rank[i + 1] &&
                    pon_count_by_rank[i + 2]) {
                    local_mask |= MJ_LOCAL_SANRENKOU; han += 2;
                    break;
                }
            }
        }
        /* 跳牌刻: 1つ飛ばしの3刻子 */
        if (ev_enabled(MJ_LOCAL_CHOUPAIKOU)) {
            for (i = 0; i + 4 < MJ_RANKS; i++) {
                if (pon_count_by_rank[i] && pon_count_by_rank[i + 2] &&
                    pon_count_by_rank[i + 4]) {
                    local_mask |= MJ_LOCAL_CHOUPAIKOU; han += 2;
                    break;
                }
            }
        }
        /* 筋牌刻: 3つ飛ばしの3刻子 */
        if (ev_enabled(MJ_LOCAL_SUJIPAIKOU)) {
            for (i = 0; i + 6 < MJ_RANKS; i++) {
                if (pon_count_by_rank[i] && pon_count_by_rank[i + 3] &&
                    pon_count_by_rank[i + 6]) {
                    local_mask |= MJ_LOCAL_SUJIPAIKOU; han += 2;
                    break;
                }
            }
        }
        /* 頂三刻: 1・5・9の刻子 */
        if (ev_enabled(MJ_LOCAL_CHOUSANKOU) &&
            pon_count_by_rank[0] && pon_count_by_rank[4] &&
            pon_count_by_rank[8]) {
            local_mask |= MJ_LOCAL_CHOUSANKOU; han += 2;
        }
    }
    /* 金門橋: 123・345・567・789 */
    if (ev_enabled(MJ_LOCAL_KINMONKYOU) &&
        shuntsu_count_by_rank[0] > 0 && shuntsu_count_by_rank[2] > 0 &&
        shuntsu_count_by_rank[4] > 0 && shuntsu_count_by_rank[6] > 0) {
        local_mask |= MJ_LOCAL_KINMONKYOU; yakuman_count += 1;
    }
    /* 金鶏独立 (索1の裸単騎・4副露) は十二落抬と二重にしない。
       十二落抬: 4面子すべて副露 (暗槓は不可) の単騎待ち */
    if (open_meld_groups == 4 && wait == WAIT_TANKI) {
        if (ev_enabled(MJ_LOCAL_KINKEI) && ev_ctx->suit == MJ_SUIT_SOU &&
            pair_rank == 0) {
            local_mask |= MJ_LOCAL_KINKEI; han += 5;
        } else if (ev_enabled(MJ_LOCAL_SHIIN)) {
            local_mask |= MJ_LOCAL_SHIIN; han += 1;
        }
    }
    if (all_pon) { mask |= MJ_YAKU_TOITOI; han += 2; }
    /* 一気通貫: 123・456・789 の順子が揃う */
    if (shuntsu_count_by_rank[0] > 0 && shuntsu_count_by_rank[3] > 0 &&
        shuntsu_count_by_rank[6] > 0) {
        mask |= MJ_YAKU_IKKI; han += ev_is_menzen ? 2 : 1;
    }
    /* 三槓子・四槓子 */
    if (kan_count == 3) { mask |= MJ_YAKU_SANKANTSU; han += 2; }
    if (kan_count == 4) { mask |= MJ_YAKU_SUUKANTSU; yakuman_count += 1; }
    /* 混老頭: 全牌ヤオ九 (字牌なし本変種では対々形のみ) */
    if (all_pon && all_groups_terminal) { mask |= MJ_YAKU_HONROUTOU; han += 2; }
    if (ankou == 3) { mask |= MJ_YAKU_SANANKOU; han += 2; }
    if (ankou == 4) {
        /* 四暗刻単騎はダブル役満 (雀魂ルール) */
        if (wait == WAIT_TANKI) { mask |= MJ_YAKU_SUUANKOU_TANKI; yakuman_count += 2; }
        else { mask |= MJ_YAKU_SUUANKOU; yakuman_count += 1; }
    }
    if (all_groups_terminal && has_shuntsu) {
        /* 字牌のない本変種では混全帯は発生せず、常に純全帯になる。
           将来字牌を入れたら honors_present で分岐する。 */
        int honors_present = 0;
        if (honors_present) { mask |= MJ_YAKU_HONCHAN; han += ev_is_menzen ? 2 : 1; }
        else { mask |= MJ_YAKU_JUNCHAN; han += ev_is_menzen ? 3 : 2; }
    }
    /* 清一色: 本変種の手は構成上つねに1色 */
    mask |= MJ_YAKU_CHINITSU; han += ev_is_menzen ? 6 : 5;
    if (ev_chuuren) {
        /* 純正九蓮宝燈はダブル役満 (雀魂ルール) */
        if (ev_junsei_chuuren) { mask |= MJ_YAKU_JUNSEI_CHUUREN; yakuman_count += 2; }
        else { mask |= MJ_YAKU_CHUUREN; yakuman_count += 1; }
    }
    /* 推不倒・断紅和・百万石・緑一色輪・緑一色/純正緑一色 */
    eval_tileset(pair_rank, &mask, &local_mask, &han, &yakuman_count);

    /* ---- 符 ---- */
    if (mask & MJ_YAKU_PINFU) {
        fu = ev_ctx->is_tsumo ? 20 : 30;
    } else {
        fu = 20;
        for (i = 0; i < ngroups; i++) {
            const EvalGroup *g = &groups[i];
            if (g->kind == MJ_GROUP_PON) {
                int is_ankou, base = (g->rank == 0 || g->rank == 8) ? 4 : 2;
                if (g->from_meld) is_ankou = g->meld_closed;
                else is_ankou = (ev_ctx->is_tsumo || i != win_slot);
                if (is_ankou) base *= 2;
                if (g->is_kan) base *= 4;
                fu += base;
            }
        }
        if (wait == WAIT_TANKI || wait == WAIT_KANCHAN || wait == WAIT_PENCHAN) fu += 2;
        if (ev_ctx->is_tsumo) fu += 2;
        else if (ev_is_menzen) fu += 10;    /* 門前加符 */
        fu = (fu + 9) / 10 * 10;
        if (!ev_ctx->is_tsumo && fu == 20) fu = 30;  /* 20符ロンは30符扱い */
    }

    {
        CustomEval custom;
        eval_custom(CUSTOM_FORM_NORMAL, groups, ngroups, pair_rank, wait,
                    win_slot, mask, local_mask, &custom);
        finalize_candidate(mask, local_mask, han, yakuman_count, fu,
                           &custom, &r);
    }
    consider_candidate(&r);
}

/* 分解の列挙 */
static EvalGroup ev_groups[4];
static int ev_pair_rank;

static void decompose_enum(int counts[MJ_RANKS], int depth)
{
    int i, s;
    for (i = 0; i < MJ_RANKS; i++) {
        if (counts[i] > 0) break;
    }
    if (i == MJ_RANKS) {
        /* 完成: 和了牌を含む面子/雀頭の解釈ごとに評価する */
        int ngroups = depth;
        for (s = 0; s <= ngroups; s++) {
            if (s == ngroups) {
                if (ev_pair_rank != ev_ctx->win_tile) continue;
            } else if (ev_groups[s].kind == MJ_GROUP_PON) {
                if (ev_groups[s].rank != ev_ctx->win_tile) continue;
            } else {
                if (ev_ctx->win_tile < ev_groups[s].rank ||
                    ev_ctx->win_tile > ev_groups[s].rank + 2) continue;
            }
            eval_candidate(ev_groups, ngroups, ev_pair_rank, s);
        }
        return;
    }
    if (depth >= 4) return;
    if (counts[i] >= 3) {
        counts[i] -= 3;
        ev_groups[depth].kind = MJ_GROUP_PON;
        ev_groups[depth].rank = i;
        ev_groups[depth].from_meld = 0;
        ev_groups[depth].meld_closed = 0;
        ev_groups[depth].is_kan = 0;
        decompose_enum(counts, depth + 1);
        counts[i] += 3;
    }
    if (i <= 6 && counts[i + 1] > 0 && counts[i + 2] > 0) {
        counts[i]--; counts[i + 1]--; counts[i + 2]--;
        ev_groups[depth].kind = MJ_GROUP_SHUNTSU;
        ev_groups[depth].rank = i;
        ev_groups[depth].from_meld = 0;
        ev_groups[depth].meld_closed = 0;
        ev_groups[depth].is_kan = 0;
        decompose_enum(counts, depth + 1);
        counts[i]++; counts[i + 1]++; counts[i + 2]++;
    }
}

/* 字牌を含む和了か (手牌・副露・和了牌のどれかに字牌がある) */
static int hand_has_honors(const MjHand *hand, const MjEvalContext *ctx)
{
    int i;
    if (ctx->win_tile >= MJ_SUIT_RANKS) return 1;
    for (i = MJ_SUIT_RANKS; i < MJ_RANKS; i++)
        if (hand->counts[i] > 0) return 1;
    for (i = 0; i < hand->meld_count; i++)
        if (hand->melds[i].kind != MJ_MELD_CHI &&
            hand->melds[i].rank >= MJ_SUIT_RANKS) return 1;
    return 0;
}

/* rank (0..15) -> simscore の牌番号 (0..33) */
static int sim_tile_of(const MjEvalContext *ctx, int rank)
{
    if (rank < MJ_SUIT_RANKS) return (int)ctx->suit * 9 + rank;
    return 27 + (rank - MJ_SUIT_RANKS);
}

/* 字牌入り和了の評価を simscore (通常34種) へ委譲する。
 * 混一色・役牌・字一色・小三元等は simscore 側の判定が正本。
 * 点数は二人打ちの全額払いと一致する (親役満ツモ16000オール
 * =48000、子役満ツモ16000/8000=32000)。本場・供託は game 側で
 * 加算するため sim へは渡さない。 */
static int evaluate_with_honors(const MjHand *hand,
                                const MjEvalContext *ctx,
                                MjEvalResult *result)
{
    SimInput in;
    SimResult out;
    SimStatus st;
    int i, n;
    memset(&in, 0, sizeof(in));
    for (i = 0; i < MJ_RANKS; i++)
        in.concealed[sim_tile_of(ctx, i)] = hand->counts[i];
    in.concealed[sim_tile_of(ctx, ctx->win_tile)]--;
    if (in.concealed[sim_tile_of(ctx, ctx->win_tile)] < 0)
        in.concealed[sim_tile_of(ctx, ctx->win_tile)] = 0;
    in.meld_count = hand->meld_count;
    for (i = 0; i < hand->meld_count; i++) {
        const MjMeld *m = &hand->melds[i];
        in.melds[i].kind = m->kind == MJ_MELD_CHI ? SIM_MELD_CHI
                         : m->kind == MJ_MELD_PON ? SIM_MELD_PON
                         : m->kind == MJ_MELD_KAN_OPEN ? SIM_MELD_KAN_OPEN
                         : SIM_MELD_KAN_CLOSED;
        in.melds[i].tile = sim_tile_of(ctx, m->rank);
    }
    in.win_tile = sim_tile_of(ctx, ctx->win_tile);
    in.aka_count = ctx->aka_count;
    n = ctx->dora_ind_count;
    if (n < 0) n = 0;
    if (n > SIM_MAX_DORA_IND) n = SIM_MAX_DORA_IND;
    in.dora_ind_count = n;
    for (i = 0; i < n; i++)
        in.dora_ind[i] = (ctx->dora_ind[i] >= 0 &&
                          ctx->dora_ind[i] < MJ_RANKS)
                       ? sim_tile_of(ctx, ctx->dora_ind[i]) : 0;
    n = ctx->ura_ind_count;
    if (n < 0) n = 0;
    if (n > SIM_MAX_DORA_IND) n = SIM_MAX_DORA_IND;
    in.ura_ind_count = n;
    for (i = 0; i < n; i++)
        in.ura_ind[i] = (ctx->ura_ind[i] >= 0 &&
                         ctx->ura_ind[i] < MJ_RANKS)
                      ? sim_tile_of(ctx, ctx->ura_ind[i]) : 0;
    in.is_dealer = ctx->is_dealer;
    in.is_tsumo = ctx->is_tsumo;
    in.round_wind = ctx->round_wind < 0 ? 0
                  : ctx->round_wind > 3 ? 3 : ctx->round_wind;
    in.seat_wind = ctx->seat_wind < 0 ? 0
                 : ctx->seat_wind > 3 ? 3 : ctx->seat_wind;
    in.riichi = ctx->double_riichi ? 2 : ctx->riichi ? 1 : 0;
    in.ippatsu = ctx->ippatsu;
    in.haitei = ctx->haitei;
    in.houtei = ctx->houtei;
    in.rinshan = ctx->rinshan;
    in.chankan = ctx->chankan;
    in.tenhou = ctx->tenhou;
    in.chiihou = ctx->chiihou;
    in.local_yaku_mask = ctx->local_yaku_mask;
    in.tsubame_gaeshi = ctx->tsubame_gaeshi;
    in.kanburi = ctx->kanburi;
    in.renhou = ctx->renhou;
    in.open_riichi = ctx->open_riichi;
    in.consecutive_kan = ctx->consecutive_kan;
    in.first_turn_kan = ctx->first_turn_kan;
    in.win_streak = ctx->win_streak;
    /* 欠牌和は「見え3枚以上」しか見ない。字牌モード (各種8枚以上) や
     * ドラ表示が同種に重なると見え枚数が5以上になり、simscore の
     * 入口検証 (通常麻雀の4枚前提) で和了形でも SIM_INVALID に
     * なってツモ・ロンができなくなっていたため4で頭打ちにする
     * (-1=不明は保持)。2026-12-26 本人報告「フリテンでツモったのに
     * ダメ扱いされた」の真因。 */
    in.keppai_visible = ctx->keppai_visible > 4 ? 4
                      : ctx->keppai_visible;
    in.custom = ctx->custom;
    in.custom_count = ctx->custom_count;
    in.max_copies = ctx->max_copies;
    in.indicators_separate_deck = 1;   /* 対局のドラ表示は別デッキ */

    st = sim_evaluate(&in, &out);
    memset(result, 0, sizeof(*result));
    result->is_win = (st == SIM_OK || st == SIM_NO_YAKU);
    if (!result->is_win) return 0;
    result->custom_mask = out.custom_mask;
    result->custom_han = out.custom_han;
    if (st == SIM_NO_YAKU) return 1;   /* han=0 で役なし */
    result->fu = out.fu;
    result->yakuman_count = out.yakuman_count;
    result->is_yakuman = out.yakuman_count > 0;
    result->aotenjou = !!ctx->aotenjou;
    result->han = ctx->aotenjou ? out.aotenjou_han : out.han;
    result->dora_count = out.dora_count;
    result->uradora_count = out.ura_count;
    result->aka_count = out.aka_count;
    if (out.kazoe) result->yaku_mask |= MJ_YAKU_KAZOE;
    n = out.yaku_count;
    if (n > 32) n = 32;
    result->yaku_name_count = n;
    for (i = 0; i < n; i++) {
        result->yaku_names[i] = out.yaku[i].name;
        result->yaku_voice_names[i] = out.yaku[i].voice_name;
        result->yaku_hans[i] = out.yaku[i].han;
        if (out.yaku[i].name && strcmp(out.yaku[i].name, "一発") == 0)
            result->yaku_mask |= MJ_YAKU_IPPATSU;   /* 祝儀判定用 */
    }
    {
        const SimPoints *pts = ctx->aotenjou ? &out.aotenjou : &out.normal;
        result->total_points = pts->total;
        result->ron_points = pts->ron;
        result->tsumo_all = pts->tsumo_all;
        result->tsumo_dealer_pay = pts->tsumo_dealer;
        result->tsumo_child_pay = pts->tsumo_child;
    }
    return 1;
}

int mj_evaluate(const MjHand *hand, const MjEvalContext *ctx, MjEvalResult *result)
{
    int i;
    int need_groups;
    EvalGroup all_groups[4];
    int closed_counts[MJ_RANKS];

    if (!result) return 0;
    memset(result, 0, sizeof(*result));
    if (!hand || !ctx) return 0;
    if (!meld_count_valid(hand->meld_count)) return 0;
    if (!counts_valid(hand->counts)) return 0;
    if (ctx->win_tile < 0 || ctx->win_tile >= MJ_RANKS) return 0;
    if (ctx->suit != MJ_SUIT_MAN && ctx->suit != MJ_SUIT_PIN &&
        ctx->suit != MJ_SUIT_SOU) return 0;
    if (ctx->dora_count < 0 || ctx->dora_count > 100 ||
        ctx->uradora_count < 0 || ctx->uradora_count > 100 ||
        ctx->aka_count < 0 || ctx->aka_count > 100) return 0;
    /* 副露の kind/rank 検証 (順子は先頭0..6、刻子/槓子は0..8)。
     * 範囲外 rank は面子集計の配列添字になるため入口で弾く。 */
    for (i = 0; i < hand->meld_count; i++) {
        const MjMeld *m = &hand->melds[i];
        if (m->kind == MJ_MELD_CHI) {
            if (m->rank < 0 || m->rank > 6) return 0;
        } else if (m->kind == MJ_MELD_PON ||
                   m->kind == MJ_MELD_KAN_OPEN ||
                   m->kind == MJ_MELD_KAN_CLOSED) {
            if (m->rank < 0 || m->rank >= MJ_RANKS) return 0;
        } else {
            return 0;
        }
    }
    if (mj_tile_total(hand->counts) != 14 - 3 * hand->meld_count) return 0;
    if (!mj_is_win(hand->counts, hand->meld_count)) return 0;
    result->is_win = 1;
    /* 字牌入りは混一色・役牌等が要るため simscore へ委譲する */
    if (hand_has_honors(hand, ctx))
        return evaluate_with_honors(hand, ctx, result);

    ev_ctx = ctx;
    ev_is_menzen = 1;
    ev_meld_count = hand->meld_count;
    ev_open_meld_count = 0;
    for (i = 0; i < hand->meld_count; i++) {
        /* 門前を保つのは暗槓だけ。closed フラグ単独では門前にしない */
        if (hand->melds[i].kind != MJ_MELD_KAN_CLOSED) {
            ev_is_menzen = 0;
            ev_open_meld_count++;
        }
    }
    /* 自作役: 件数を丸め、enabled かつ定義が妥当なものだけ判定する */
    ev_custom_count = ctx->custom_count;
    if (!ctx->custom || ev_custom_count < 0) ev_custom_count = 0;
    if (ev_custom_count > CUSTOM_YAKU_MAX)
        ev_custom_count = CUSTOM_YAKU_MAX;
    for (i = 0; i < ev_custom_count; i++)
        ev_custom_ok[i] = ctx->custom[i].enabled &&
                          custom_yaku_valid(&ctx->custom[i]);
    need_groups = 4 - hand->meld_count;

    /* 緑一色 (副露含む全牌で判定) */
    ev_all_green = (ctx->suit == MJ_SUIT_SOU) && mj_is_all_green(hand->counts);
    if (ev_all_green) {
        for (i = 0; i < hand->meld_count; i++) {
            const MjMeld *m = &hand->melds[i];
            if (m->kind == MJ_MELD_CHI) {
                if (m->rank != 1) ev_all_green = 0;  /* 順子で緑だけなのは 234 のみ */
            } else {
                int r = m->rank;
                if (!(r == 1 || r == 2 || r == 3 || r == 5 || r == 7)) ev_all_green = 0;
            }
        }
    } else {
        ev_all_green = 0;
    }
    ev_chuuren = (hand->meld_count == 0) && mj_is_chuuren_form(hand->counts);
    /* 純正: 和了牌を除くと 1112345678999 (13面待ち) */
    ev_junsei_chuuren = 0;
    if (ev_chuuren) {
        static const int base[MJ_RANKS] = {3, 1, 1, 1, 1, 1, 1, 1, 3};
        int ok = 1;
        for (i = 0; i < MJ_RANKS; i++) {
            int c = hand->counts[i] - (i == ctx->win_tile ? 1 : 0);
            if (c != base[i]) ok = 0;
        }
        ev_junsei_chuuren = ok;
    }

    /* 全牌 (副露込み、槓子は4枚) と数字合計 */
    for (i = 0; i < MJ_RANKS; i++) ev_full[i] = hand->counts[i];
    for (i = 0; i < hand->meld_count; i++) {
        const MjMeld *m = &hand->melds[i];
        if (m->kind == MJ_MELD_CHI) {
            ev_full[m->rank]++; ev_full[m->rank + 1]++; ev_full[m->rank + 2]++;
        } else if (m->kind == MJ_MELD_PON) {
            ev_full[m->rank] += 3;
        } else {
            ev_full[m->rank] += 4;
        }
    }
    ev_digit_sum = 0;
    for (i = 0; i < MJ_RANKS; i++) ev_digit_sum += (i + 1) * ev_full[i];

    ev_found = 0;

    /* 七対子候補 (門前のみ) */
    if (hand->meld_count == 0 && is_chiitoi_form(hand->counts)) {
        unsigned mask = MJ_YAKU_CHIITOI | MJ_YAKU_CHINITSU;
        MjLocalMask local_mask = 0;
        int yakuman_count = 0;
        int han = 2 + 6;
        int tanyao = 1;
        MjEvalResult r;
        for (i = 0; i < MJ_RANKS; i++) {
            if (hand->counts[i] > 0 && (i == 0 || i == 8)) tanyao = 0;
        }
        if (tanyao) { mask |= MJ_YAKU_TANYAO; han += 1; }
        /* 状況役 (待ちは単騎扱い: 欠牌和の判定に使う) */
        eval_situational(WAIT_TANKI, 1, &mask, &local_mask, &han,
                         &yakuman_count);
        if (ctx->local_yaku_mask) {
            /* 大車輪系: 2-8が全部対子。色で役名が変わる */
            int ok = 1;
            MjLocalMask bit;
            for (i = 1; i <= 7; i++)
                if (hand->counts[i] != 2) ok = 0;
            bit = ctx->suit == MJ_SUIT_PIN ? MJ_LOCAL_DAISHARIN
                : ctx->suit == MJ_SUIT_SOU ? MJ_LOCAL_DAICHIKURIN
                : MJ_LOCAL_DAISUURIN;
            if (ok && (ctx->local_yaku_mask & bit)) {
                local_mask |= bit;
                yakuman_count++;
            }
        }
        /* 混老頭 (七対子形): 全牌ヤオ九 */
        {
            int honroutou = 1;
            for (i = 0; i < MJ_RANKS; i++)
                if (hand->counts[i] > 0 && i != 0 && i != 8) honroutou = 0;
            if (honroutou) { mask |= MJ_YAKU_HONROUTOU; han += 2; }
        }
        /* 七対子形でも成立する手役: 推不倒・断紅和・百万石・緑系
           (雀頭が定まらないので緑一色輪は pair_rank=-1 で不成立) */
        eval_tileset(-1, &mask, &local_mask, &han, &yakuman_count);
        {
            CustomEval custom;
            eval_custom(CUSTOM_FORM_CHIITOI, NULL, 0, -1, WAIT_TANKI, -1,
                        mask, local_mask, &custom);
            finalize_candidate(mask, local_mask, han, yakuman_count, 25,
                               &custom, &r);
        }
        consider_candidate(&r);
    }

    /* 通常形候補: 副露面子を固定し、門前部分を分解する */
    for (i = 0; i < hand->meld_count; i++) {
        const MjMeld *m = &hand->melds[i];
        all_groups[i].rank = m->rank;
        all_groups[i].from_meld = 1;
        all_groups[i].meld_closed = (m->kind == MJ_MELD_KAN_CLOSED) ? 1 : 0;
        all_groups[i].is_kan =
            (m->kind == MJ_MELD_KAN_OPEN || m->kind == MJ_MELD_KAN_CLOSED) ? 1 : 0;
        all_groups[i].kind = (m->kind == MJ_MELD_CHI) ? MJ_GROUP_SHUNTSU : MJ_GROUP_PON;
    }
    /* ev_groups の先頭に副露面子を置き、残りを分解で埋める */
    for (i = 0; i < hand->meld_count; i++) ev_groups[i] = all_groups[i];

    for (i = 0; i < MJ_RANKS; i++) closed_counts[i] = hand->counts[i];
    {
        int p;
        for (p = 0; p < MJ_RANKS; p++) {
            if (closed_counts[p] >= 2) {
                int work[MJ_RANKS];
                int j;
                for (j = 0; j < MJ_RANKS; j++) work[j] = closed_counts[j];
                work[p] -= 2;
                ev_pair_rank = p;
                /* 分解は ev_groups の meld_count 以降を埋める。
                   decompose_enum は depth を面子総数 (副露含む) として扱うため
                   開始 depth = meld_count とし、完成時は depth == 4 になる。 */
                decompose_enum(work, hand->meld_count);
                (void)need_groups;
            }
        }
    }

    if (ev_found) {
        *result = ev_best;
        result->is_win = 1;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* 捨て牌選択                                                          */
/* ------------------------------------------------------------------ */

int mj_best_discard_ex(const int counts_in[MJ_RANKS], int meld_count,
                       int max_copies,
                       int *out_rank, int *out_shanten, int *out_ukeire)
{
    int r, t;
    int best_rank = -1, best_shanten = 99, best_ukeire = -1, best_support = 99;
    int best_edge = -1;
    if (!counts_valid(counts_in) || !meld_count_valid(meld_count)) return 0;
    if (max_copies <= 0) max_copies = MJ_MAX_COPIES;
    if (max_copies > MJ_COPIES_MAX) max_copies = MJ_COPIES_MAX;
    for (r = 0; r < MJ_RANKS; r++) {
        int counts[MJ_RANKS];
        int i, shanten, ukeire_tiles = 0, support = 0, edge;
        if (counts_in[r] == 0) continue;
        for (i = 0; i < MJ_RANKS; i++) counts[i] = counts_in[i];
        counts[r]--;
        shanten = mj_shanten(counts, meld_count);
        for (t = 0; t < MJ_RANKS; t++) {
            if (counts[t] < max_copies) {
                counts[t]++;
                if (mj_shanten(counts, meld_count) < shanten)
                    ukeire_tiles += max_copies - (counts[t] - 1);
                counts[t]--;
            }
        }
        if (r < MJ_SUIT_RANKS) {
            for (i = r - 2; i <= r + 2; i++) {
                if (i >= 0 && i < MJ_SUIT_RANKS && i != r)
                    support += counts_in[i];
            }
            edge = r - 4;
            if (edge < 0) edge = -edge;
        } else {
            edge = 5;   /* 字牌は端牌より先に切る寄り */
        }
        if (shanten < best_shanten ||
            (shanten == best_shanten && ukeire_tiles > best_ukeire) ||
            (shanten == best_shanten && ukeire_tiles == best_ukeire &&
             support < best_support) ||
            (shanten == best_shanten && ukeire_tiles == best_ukeire &&
             support == best_support && edge > best_edge)) {
            best_rank = r;
            best_shanten = shanten;
            best_ukeire = ukeire_tiles;
            best_support = support;
            best_edge = edge;
        }
    }
    if (best_rank < 0) return 0;
    if (out_rank) *out_rank = best_rank;
    if (out_shanten) *out_shanten = best_shanten;
    if (out_ukeire) *out_ukeire = best_ukeire;
    return 1;
}

int mj_best_discard(const int counts[MJ_RANKS], int meld_count,
                    int *out_rank, int *out_shanten, int *out_ukeire)
{
    return mj_best_discard_ex(counts, meld_count, MJ_MAX_COPIES,
                              out_rank, out_shanten, out_ukeire);
}

/* ------------------------------------------------------------------ */
/* 役ごとの翻数 (結果画面の役一覧用)                                   */
/* ------------------------------------------------------------------ */

int mj_yaku_is_yakuman(unsigned bit)
{
    switch (bit) {
    case MJ_YAKU_SUUANKOU:
    case MJ_YAKU_CHUUREN:
    case MJ_YAKU_RYUU:
    case MJ_YAKU_KAZOE:
    case MJ_YAKU_TENHOU:
    case MJ_YAKU_CHIIHOU:
    case MJ_YAKU_SUUKANTSU:
    case MJ_YAKU_SUUANKOU_TANKI:
    case MJ_YAKU_JUNSEI_CHUUREN:
        return 1;
    default:
        return 0;
    }
}

int mj_result_show_general_yaku(const MjEvalResult *r)
{
    unsigned bit;
    int i;
    if (!r) return 0;
    if (r->aotenjou) return 1;      /* 青天井は全部複合表示 */
    if (!r->is_yakuman) return 1;   /* 通常和了は全部表示 */
    if (!(r->yaku_mask & MJ_YAKU_KAZOE)) return 0;
    /* 数え役満: 構成役を表示する。ただし真の役満役が混ざっていたら
       そちらが本体なので通常役満として扱う (現行の評価では数え役満は
       役満役がない時だけ立つが、念のため守る)。 */
    for (bit = 1; bit <= MJ_YAKU_JUNSEI_CHUUREN; bit <<= 1)
        if (bit != MJ_YAKU_KAZOE && (r->yaku_mask & bit) &&
            mj_yaku_is_yakuman(bit))
            return 0;
    for (i = 0; i < MJ_LOCAL_COUNT; i++)
        if ((r->local_yaku_mask & (1ULL << i)) &&
            mj_local_yaku_is_yakuman(1ULL << i))
            return 0;
    return 1;
}

int mj_result_show_kazoe_row(const MjEvalResult *r)
{
    /* 数え役満は役ではないので、青天井・通常計算どちらでも
     * 役一覧の行には出さない。合計「13翻以上」と右下ラベル
     * 「数え役満」で示す (2026-12-26 本人指摘: 役みたいに
     * 表示され、演出でも最初にいきなり出てきていた)。 */
    (void)r;
    return 0;
}

int mj_result_yakuman_mult(const MjEvalResult *r)
{
    int mult;
    if (!r || !r->is_yakuman) return 0;
    if (!r->aotenjou) return r->yakuman_count;
    mult = r->han / 13;
    return mult < 1 ? 1 : mult;
}

const char *mj_result_limit_name(const MjEvalResult *r,
                                 char *buf, size_t buf_size)
{
    if (!r) return "";
    if (r->is_yakuman) {
        int mult = mj_result_yakuman_mult(r);
        if (mult >= 2) {
            const char *prefix = mult == 2 ? "ダブル"
                               : mult == 3 ? "トリプル"
                               : mult == 4 ? "四倍"
                               : mult == 5 ? "五倍"
                               : mult == 6 ? "六倍" : NULL;
            if (!buf || buf_size == 0) return "役満";
            if (prefix)
                snprintf(buf, buf_size, "%s役満", prefix);
            else
                snprintf(buf, buf_size, "%d倍役満", mult);
            return buf;
        }
        if (r->yaku_mask & MJ_YAKU_KAZOE) return "数え役満";
        return "役満";
    }
    if (r->han >= 11) return "三倍満";
    if (r->han >= 8)  return "倍満";
    if (r->han >= 6)  return "跳満";
    if (r->han >= 5 || (r->han == 4 && r->fu >= 40) ||
        (r->han == 3 && r->fu >= 70))
        return "満貫";
    return "";
}

int mj_yaku_han(unsigned bit, int menzen)
{
    switch (bit) {
    case MJ_YAKU_RIICHI:        return 1;
    case MJ_YAKU_TSUMO:         return 1;
    case MJ_YAKU_PINFU:         return 1;
    case MJ_YAKU_TANYAO:        return 1;
    case MJ_YAKU_IIPEIKOU:      return 1;
    case MJ_YAKU_RYANPEIKOU:    return 3;
    case MJ_YAKU_CHIITOI:       return 2;
    case MJ_YAKU_TOITOI:        return 2;
    case MJ_YAKU_SANANKOU:      return 2;
    case MJ_YAKU_HONCHAN:       return menzen ? 2 : 1;
    case MJ_YAKU_JUNCHAN:       return menzen ? 3 : 2;
    case MJ_YAKU_CHINITSU:      return menzen ? 6 : 5;
    case MJ_YAKU_HONITSU:       return menzen ? 3 : 2;
    case MJ_YAKU_YAKUHAI:       return 1;
    case MJ_YAKU_RINSHAN:       return 1;
    case MJ_YAKU_DOUBLE_RIICHI: return 2;
    case MJ_YAKU_IPPATSU:       return 1;
    case MJ_YAKU_CHANKAN:       return 1;
    case MJ_YAKU_HAITEI:        return 1;
    case MJ_YAKU_HOUTEI:        return 1;
    case MJ_YAKU_IKKI:          return menzen ? 2 : 1;
    case MJ_YAKU_SANKANTSU:     return 2;
    case MJ_YAKU_HONROUTOU:     return 2;
    case MJ_YAKU_SUUANKOU:
    case MJ_YAKU_CHUUREN:
    case MJ_YAKU_RYUU:
    case MJ_YAKU_TENHOU:
    case MJ_YAKU_CHIIHOU:
    case MJ_YAKU_SUUKANTSU:     return 13;
    case MJ_YAKU_SUUANKOU_TANKI:
    case MJ_YAKU_JUNSEI_CHUUREN: return 26;
    case MJ_YAKU_KAZOE:         return 0;   /* 単独の役ではない */
    default:                    return 0;
    }
}

int mj_local_yaku_is_yakuman(MjLocalMask bit)
{
    switch (bit) {
    case MJ_LOCAL_RENHOU:
    case MJ_LOCAL_DAISHARIN:
    case MJ_LOCAL_DAICHIKURIN:
    case MJ_LOCAL_DAISUURIN:
    case MJ_LOCAL_ISHINOU:
    case MJ_LOCAL_DAISHICHISEI:
    case MJ_LOCAL_TOUKANHOU:
    case MJ_LOCAL_HACHIRENCHAN:
    case MJ_LOCAL_SUURENKOU:
    case MJ_LOCAL_ISSOKU_YONJUN:
    case MJ_LOCAL_KINMONKYOU:
    case MJ_LOCAL_HYAKUMANGOKU:
    case MJ_LOCAL_RYUUIISOURIN:
    case MJ_LOCAL_JUNSEI_RYUU:
    case MJ_LOCAL_SHISANPUTA:
    case MJ_LOCAL_SHISANWUKAO:
    case MJ_LOCAL_BENIKUJAKU:
    case MJ_LOCAL_KOUITTEN:
    case MJ_LOCAL_KUROISSHOKU:
    case MJ_LOCAL_TOUHOKU_SHINKANSEN:
    case MJ_LOCAL_TOUHOKU_JIDOUSHADOU:
    case MJ_LOCAL_KACHOU_FUUGETSU:
    case MJ_LOCAL_FUUKA_SETSUGETSU:
    case MJ_LOCAL_AONODOMON:
    case MJ_LOCAL_NANBOKU_SENSOU:
        return 1;
    default:
        return 0;
    }
}

int mj_local_yaku_han(MjLocalMask bit, int menzen)
{
    switch (bit) {
    case MJ_LOCAL_TSUBAME:
    case MJ_LOCAL_KANBURI:
    case MJ_LOCAL_SHIIN:
    case MJ_LOCAL_KEPPAIHOU:
    case MJ_LOCAL_GOUSHIN:
    case MJ_LOCAL_TOIPUTAO:
    case MJ_LOCAL_SANGEN_CHIITOI:
    case MJ_LOCAL_SUUSHI_CHIITOI:    return 1;
    case MJ_LOCAL_SANRENKOU:
    case MJ_LOCAL_UUMENCHII:
    case MJ_LOCAL_RENKAIHOU:
    case MJ_LOCAL_OPEN_RIICHI:       return 2;  /* オープンダブルは3翻だが
                                                   同一ビットのため区別不可 */
    case MJ_LOCAL_CHOUPAIKOU:
    case MJ_LOCAL_SUJIPAIKOU:
    case MJ_LOCAL_CHOUSANKOU:
    case MJ_LOCAL_RYAN_DOUKOU:
    case MJ_LOCAL_SANSHOKU_RENKOU:   return 2;
    case MJ_LOCAL_ISSOKU:            return menzen ? 3 : 2;
    case MJ_LOCAL_TANFONHOU:         return menzen ? 3 : 2;
    case MJ_LOCAL_SANSHOKU_TSUUKAN:  return menzen ? 2 : 1;
    case MJ_LOCAL_KYOUDONHOU:
    case MJ_LOCAL_AKA_SANSHOKU:      return 2;
    case MJ_LOCAL_CHINPEIKOU:        return 4;
    case MJ_LOCAL_IPPIN:
    case MJ_LOCAL_KYUUPIN:
    case MJ_LOCAL_GOUPIN_KAIHOU:
    case MJ_LOCAL_RYANSOU_CHANKAN:
    case MJ_LOCAL_KINKEI:
    case MJ_LOCAL_DOKUCHOU:
    case MJ_LOCAL_SHICHISEI_WUKAO:
    case MJ_LOCAL_SOURYUU:           return 5;
    case MJ_LOCAL_RENHOU:
    case MJ_LOCAL_DAISHARIN:
    case MJ_LOCAL_DAICHIKURIN:
    case MJ_LOCAL_DAISUURIN:
    case MJ_LOCAL_ISHINOU:
    case MJ_LOCAL_TOUKANHOU:
    case MJ_LOCAL_HACHIRENCHAN:
    case MJ_LOCAL_SUURENKOU:
    case MJ_LOCAL_ISSOKU_YONJUN:
    case MJ_LOCAL_KINMONKYOU:
    case MJ_LOCAL_HYAKUMANGOKU:
    case MJ_LOCAL_RYUUIISOURIN:
    case MJ_LOCAL_SHISANPUTA:
    case MJ_LOCAL_SHISANWUKAO:
    case MJ_LOCAL_BENIKUJAKU:
    case MJ_LOCAL_KOUITTEN:
    case MJ_LOCAL_KUROISSHOKU:
    case MJ_LOCAL_TOUHOKU_SHINKANSEN:
    case MJ_LOCAL_TOUHOKU_JIDOUSHADOU:
    case MJ_LOCAL_KACHOU_FUUGETSU:
    case MJ_LOCAL_FUUKA_SETSUGETSU:
    case MJ_LOCAL_AONODOMON:
    case MJ_LOCAL_NANBOKU_SENSOU:    return 13;
    case MJ_LOCAL_DAISHICHISEI:
    case MJ_LOCAL_JUNSEI_RYUU:       return 26;
    default:                         return 0;
    }
}

int mj_result_plate_layout(int row_count, MjResultPlateLayout *out)
{
    if (!out || row_count < 0) return 0;
    out->cols = row_count <= 4 ? 1 : 2;
    out->rows_per_col = row_count == 0 ? 0
        : (row_count + out->cols - 1) / out->cols;
    out->pitch = out->rows_per_col > 0
        ? 84.0f / (float)out->rows_per_col : 20.0f;
    if (out->pitch > 20.0f) out->pitch = 20.0f;
    out->scale = out->pitch / 34.0f;
    if (out->scale > 0.58f) out->scale = 0.58f;
    out->col_w = out->cols == 1 ? 332.0f : 164.0f;
    out->col_x[0] = 34.0f;
    out->col_x[1] = 202.0f;
    return 1;
}

void mj_sideways_tile_origin(float slot_x, float y, float w,
                             float *out_x, float *out_y)
{
    float h = w * 56.0f / 42.0f;
    float d = (h - w) / 2.0f;
    if (out_x) *out_x = slot_x + d;
    if (out_y) *out_y = y + d;
}
