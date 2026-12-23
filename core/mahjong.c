/*
 * mahjong.c - 3DS麻雀 ロジック核 v0 実装 (C99)
 * 仕様は mahjong.h と SPEC.md を参照。
 */
#include <string.h>
#include "mahjong.h"

/* 境界漏れ硬化 (v1.18.2): 不変条件が壊れた入力でも増幅させない。
 * counts は各0..4、meld_count は0..4 が前提で、範囲外は安全な値を返す。 */
static int counts_valid(const int counts[MJ_RANKS])
{
    int i;
    if (!counts) return 0;
    for (i = 0; i < MJ_RANKS; i++)
        if (counts[i] < 0 || counts[i] > MJ_MAX_COPIES) return 0;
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

int mj_shanten(const int counts[MJ_RANKS], int meld_count)
{
    int s;
    if (!counts_valid(counts) || !meld_count_valid(meld_count)) return 8;
    s = mj_shanten_normal(counts, meld_count);
    if (meld_count == 0) {
        int c = mj_shanten_chiitoi(counts);
        if (c < s) s = c;
    }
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

int mj_waits(const int counts[MJ_RANKS], int meld_count,
             int out_waits[MJ_RANKS])
{
    int c[MJ_RANKS];
    int r, n = 0;
    if (!out_waits) return 0;
    for (r = 0; r < MJ_RANKS; r++) out_waits[r] = 0;
    if (!counts_valid(counts) || !meld_count_valid(meld_count)) return 0;
    for (r = 0; r < MJ_RANKS; r++) c[r] = counts[r];
    if (mj_tile_total(counts) != 13 - 3 * meld_count) return 0;
    for (r = 0; r < MJ_RANKS; r++) {
        if (c[r] >= 4) continue;
        c[r]++;
        if (mj_is_win(c, meld_count)) {
            out_waits[r] = 1;
            n++;
        }
        c[r]--;
    }
    return n;
}

int mj_remaining_count(const int visible[MJ_RANKS], int rank)
{
    int left;
    if (!visible || rank < 0 || rank >= MJ_RANKS) return 0;
    left = 4 - visible[rank];
    if (left < 0) return 0;
    if (left > MJ_MAX_COPIES) return MJ_MAX_COPIES;
    return left;
}

int mj_is_chuuren_form(const int counts[MJ_RANKS])
{
    static const int base[MJ_RANKS] = {3, 1, 1, 1, 1, 1, 1, 1, 3};
    int i;
    if (!counts_valid(counts)) return 0;
    if (mj_tile_total(counts) != 14) return 0;
    for (i = 0; i < MJ_RANKS; i++) {
        if (counts[i] < base[i]) return 0;
    }
    return 1;
}

int mj_is_all_green(const int counts[MJ_RANKS])
{
    /* 緑牌は索子の 2,3,4,6,8 = 0-based で 1,2,3,5,7 */
    int i;
    if (!counts_valid(counts)) return 0;
    if (mj_tile_total(counts) == 0) return 0;
    for (i = 0; i < MJ_RANKS; i++) {
        if (counts[i] > 0 && !(i == 1 || i == 2 || i == 3 || i == 5 || i == 7))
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
    unsigned mask = 0;
    unsigned local_mask = 0;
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
            (void)ankou;
        }
        if (!contains_terminal) all_groups_terminal = 0;
    }
    if (!(pair_rank == 0 || pair_rank == 8)) all_groups_terminal = 0;
    if (pair_rank == 0 || pair_rank == 8) is_tanyao = 0;

    for (i = 0; i < MJ_RANKS; i++) dup_pairs += shuntsu_count_by_rank[i] / 2;

    /* ---- 役 ---- */
    if (ev_ctx->riichi && ev_is_menzen) {
        if (ev_ctx->double_riichi) { mask |= MJ_YAKU_DOUBLE_RIICHI; han += 2; }
        else { mask |= MJ_YAKU_RIICHI; han += 1; }
    }
    if (ev_ctx->is_tsumo && ev_is_menzen) { mask |= MJ_YAKU_TSUMO; han += 1; }
    if (ev_ctx->is_tsumo && ev_ctx->rinshan) { mask |= MJ_YAKU_RINSHAN; han += 1; }
    if (ev_ctx->ippatsu && ev_ctx->riichi && ev_is_menzen) { mask |= MJ_YAKU_IPPATSU; han += 1; }
    if (ev_ctx->chankan && !ev_ctx->is_tsumo) { mask |= MJ_YAKU_CHANKAN; han += 1; }
    /* 一筒摸月/九筒撈魚は海底/河底の上位役で、複合せず5翻に置き換わる */
    if (ev_ctx->haitei && ev_ctx->is_tsumo && !ev_ctx->rinshan) {
        if ((ev_ctx->local_yaku_mask & MJ_LOCAL_IPPIN) &&
            ev_ctx->suit == MJ_SUIT_PIN && ev_ctx->win_tile == 0) {
            local_mask |= MJ_LOCAL_IPPIN; han += 5;
        } else { mask |= MJ_YAKU_HAITEI; han += 1; }
    }
    if (ev_ctx->houtei && !ev_ctx->is_tsumo && !ev_ctx->chankan) {
        if ((ev_ctx->local_yaku_mask & MJ_LOCAL_KYUUPIN) &&
            ev_ctx->suit == MJ_SUIT_PIN && ev_ctx->win_tile == 8) {
            local_mask |= MJ_LOCAL_KYUUPIN; han += 5;
        } else { mask |= MJ_YAKU_HOUTEI; han += 1; }
    }
    if (ev_ctx->tenhou) { mask |= MJ_YAKU_TENHOU; yakuman_count += 1; }
    if (ev_ctx->chiihou) { mask |= MJ_YAKU_CHIIHOU; yakuman_count += 1; }
    /* ローカル状況役 */
    if (ev_ctx->local_yaku_mask) {
        if ((ev_ctx->local_yaku_mask & MJ_LOCAL_TSUBAME) &&
            !ev_ctx->is_tsumo && ev_ctx->tsubame_gaeshi) {
            local_mask |= MJ_LOCAL_TSUBAME; han += 1;
        }
        if ((ev_ctx->local_yaku_mask & MJ_LOCAL_KANBURI) &&
            !ev_ctx->is_tsumo && ev_ctx->kanburi && !ev_ctx->chankan) {
            local_mask |= MJ_LOCAL_KANBURI; han += 1;
        }
        /* 人和: 子の第1ツモ前ロン (鳴き・暗槓が入ったら不成立は
           呼び出し側で renhou を立てないことで保証する) */
        if ((ev_ctx->local_yaku_mask & MJ_LOCAL_RENHOU) &&
            !ev_ctx->is_tsumo && ev_ctx->renhou && !ev_ctx->is_dealer &&
            ev_is_menzen) {
            local_mask |= MJ_LOCAL_RENHOU; yakuman_count += 1;
        }
        /* 石の上にも三年: ダブルリーチ+海底摸月/河底撈魚 */
        if ((ev_ctx->local_yaku_mask & MJ_LOCAL_ISHINOU) &&
            ev_is_menzen && ev_ctx->riichi && ev_ctx->double_riichi &&
            ((ev_ctx->is_tsumo && ev_ctx->haitei && !ev_ctx->rinshan) ||
             (!ev_ctx->is_tsumo && ev_ctx->houtei && !ev_ctx->chankan))) {
            local_mask |= MJ_LOCAL_ISHINOU; yakuman_count += 1;
        }
    }

    /* 平和: 門前・全順子・両面待ち (役牌雀頭は字牌なしの本変種では不問) */
    if (ev_is_menzen && all_shuntsu && wait == WAIT_RYANMEN) {
        mask |= MJ_YAKU_PINFU; han += 1;
    }
    if (is_tanyao) { mask |= MJ_YAKU_TANYAO; han += 1; }
    /* 一色三順は一盃口の上位役で、複合しない */
    {
        int issoku = 0;
        if (ev_ctx->local_yaku_mask & MJ_LOCAL_ISSOKU) {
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
    if (ev_ctx->local_yaku_mask & (MJ_LOCAL_SANRENKOU | MJ_LOCAL_SHIIN)) {
        /* 三連刻: 連続する3つの刻子/槓子 (四連刻でも三連刻1つ分) */
        for (i = 0; i + 2 < MJ_RANKS; i++) {
            if ((ev_ctx->local_yaku_mask & MJ_LOCAL_SANRENKOU) &&
                pon_count_by_rank[i] && pon_count_by_rank[i + 1] &&
                pon_count_by_rank[i + 2]) {
                local_mask |= MJ_LOCAL_SANRENKOU; han += 2;
                break;
            }
        }
        /* 十二落抬: 4面子すべて副露 (暗槓は不可) の単騎待ち。
           ロン・ツモどちらでも成立する (雀魂の「単騎待ちで和了」) */
        if ((ev_ctx->local_yaku_mask & MJ_LOCAL_SHIIN) &&
            open_meld_groups == 4 && wait == WAIT_TANKI) {
            local_mask |= MJ_LOCAL_SHIIN; han += 1;
        }
    }
    if (all_pon) { mask |= MJ_YAKU_TOITOI; han += 2; }
    /* 一気通貫: 123・456・789 の順子が揃う */
    if (shuntsu_count_by_rank[0] > 0 && shuntsu_count_by_rank[3] > 0 &&
        shuntsu_count_by_rank[6] > 0) {
        mask |= MJ_YAKU_IKKI; han += ev_is_menzen ? 2 : 1;
    }
    /* 三槓子 */
    {
        int kan_count = 0;
        for (i = 0; i < ngroups; i++) if (groups[i].is_kan) kan_count++;
        if (kan_count == 3) { mask |= MJ_YAKU_SANKANTSU; han += 2; }
        if (kan_count == 4) { mask |= MJ_YAKU_SUUKANTSU; yakuman_count += 1; }
    }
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
    if (ev_all_green) { mask |= MJ_YAKU_RYUU; yakuman_count += 1; }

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

    if ((mask != 0 || local_mask != 0) &&
        (yakuman_count == 0 || ev_ctx->aotenjou))
        han += ev_ctx->dora_count + ev_ctx->uradora_count + ev_ctx->aka_count;
    if (ev_ctx->aotenjou) {
        /* 青天井: 数え役満に丸めず実翻数のまま伸ばす。
         * 役満は 13翻×倍数として、一般役 (清一色・対々和等) と
         * ドラ類も複合加算する (2026-12-23 本人指示)。
         * ただし13翻以上は数え役満として is_yakuman を立てる
         * (役満縛りで和了できない不具合の修正。点数は実翻数のまま)。 */
        if (yakuman_count > 0)
            han += 13 * yakuman_count;
        else if (han >= 13) { mask |= MJ_YAKU_KAZOE; yakuman_count = 1; }
    } else {
        /* 数え役満は役満と複合しない */
        if (yakuman_count == 0 && han >= 13) { mask |= MJ_YAKU_KAZOE; yakuman_count = 1; }
        if (yakuman_count > 0) han = 13 * yakuman_count;
    }
    compute_score(han, fu, yakuman_count, ev_ctx->is_dealer, ev_ctx->is_tsumo,
                  ev_ctx->aotenjou, &r);
    r.is_win = 1;
    r.yaku_mask = mask;
    r.local_yaku_mask = local_mask;
    r.dora_count = (yakuman_count && !ev_ctx->aotenjou) ? 0 : ev_ctx->dora_count;
    r.uradora_count = (yakuman_count && !ev_ctx->aotenjou) ? 0 : ev_ctx->uradora_count;
    r.aka_count = (yakuman_count && !ev_ctx->aotenjou) ? 0 : ev_ctx->aka_count;

    if (!ev_found ||
        mj_points_cmp(r.total_points, ev_best.total_points) > 0 ||
        (mj_points_cmp(r.total_points, ev_best.total_points) == 0 &&
         (r.han > ev_best.han ||
          (r.han == ev_best.han && r.fu > ev_best.fu)))) {
        ev_best = r;
        ev_found = 1;
    }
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

    ev_ctx = ctx;
    ev_is_menzen = 1;
    for (i = 0; i < hand->meld_count; i++) {
        /* 門前を保つのは暗槓だけ。closed フラグ単独では門前にしない */
        if (hand->melds[i].kind != MJ_MELD_KAN_CLOSED)
            ev_is_menzen = 0;
    }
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

    ev_found = 0;

    /* 七対子候補 (門前のみ) */
    if (hand->meld_count == 0 && is_chiitoi_form(hand->counts)) {
        unsigned mask = MJ_YAKU_CHIITOI | MJ_YAKU_CHINITSU;
        unsigned local_mask = 0;
        int local_yakuman = 0;
        int yakuman_count = 0;
        int han = 2 + 6;
        int tanyao = 1;
        MjEvalResult r;
        for (i = 0; i < MJ_RANKS; i++) {
            if (hand->counts[i] > 0 && (i == 0 || i == 8)) tanyao = 0;
        }
        if (tanyao) { mask |= MJ_YAKU_TANYAO; han += 1; }
        if (ctx->riichi) {
            if (ctx->double_riichi) { mask |= MJ_YAKU_DOUBLE_RIICHI; han += 2; }
            else { mask |= MJ_YAKU_RIICHI; han += 1; }
        }
        if (ctx->is_tsumo) { mask |= MJ_YAKU_TSUMO; han += 1; }
        if (ctx->is_tsumo && ctx->rinshan) { mask |= MJ_YAKU_RINSHAN; han += 1; }
        if (ctx->ippatsu && ctx->riichi) { mask |= MJ_YAKU_IPPATSU; han += 1; }
        if (ctx->chankan && !ctx->is_tsumo) { mask |= MJ_YAKU_CHANKAN; han += 1; }
        if (ctx->haitei && ctx->is_tsumo && !ctx->rinshan) {
            if ((ctx->local_yaku_mask & MJ_LOCAL_IPPIN) &&
                ctx->suit == MJ_SUIT_PIN && ctx->win_tile == 0) {
                local_mask |= MJ_LOCAL_IPPIN; han += 5;
            } else { mask |= MJ_YAKU_HAITEI; han += 1; }
        }
        if (ctx->houtei && !ctx->is_tsumo && !ctx->chankan) {
            if ((ctx->local_yaku_mask & MJ_LOCAL_KYUUPIN) &&
                ctx->suit == MJ_SUIT_PIN && ctx->win_tile == 8) {
                local_mask |= MJ_LOCAL_KYUUPIN; han += 5;
            } else { mask |= MJ_YAKU_HOUTEI; han += 1; }
        }
        if (ctx->tenhou) { mask |= MJ_YAKU_TENHOU; }
        if (ctx->chiihou) { mask |= MJ_YAKU_CHIIHOU; }
        if (ctx->local_yaku_mask) {
            if ((ctx->local_yaku_mask & MJ_LOCAL_TSUBAME) &&
                !ctx->is_tsumo && ctx->tsubame_gaeshi) {
                local_mask |= MJ_LOCAL_TSUBAME; han += 1;
            }
            if ((ctx->local_yaku_mask & MJ_LOCAL_KANBURI) &&
                !ctx->is_tsumo && ctx->kanburi && !ctx->chankan) {
                local_mask |= MJ_LOCAL_KANBURI; han += 1;
            }
            if ((ctx->local_yaku_mask & MJ_LOCAL_RENHOU) &&
                !ctx->is_tsumo && ctx->renhou && !ctx->is_dealer) {
                local_mask |= MJ_LOCAL_RENHOU; local_yakuman++;
            }
            if ((ctx->local_yaku_mask & MJ_LOCAL_ISHINOU) &&
                ctx->riichi && ctx->double_riichi &&
                ((ctx->is_tsumo && ctx->haitei && !ctx->rinshan) ||
                 (!ctx->is_tsumo && ctx->houtei && !ctx->chankan))) {
                local_mask |= MJ_LOCAL_ISHINOU; local_yakuman++;
            }
            /* 大車輪系: 2-8が全部対子。色で役名が変わる */
            {
                int ok = 1;
                for (i = 1; i <= 7; i++)
                    if (hand->counts[i] != 2) ok = 0;
                if (ok) {
                    unsigned bit = ctx->suit == MJ_SUIT_PIN
                        ? MJ_LOCAL_DAISHARIN
                        : ctx->suit == MJ_SUIT_SOU
                        ? MJ_LOCAL_DAICHIKURIN : MJ_LOCAL_DAISUURIN;
                    if (ctx->local_yaku_mask & bit) {
                        local_mask |= bit;
                        local_yakuman++;
                    }
                }
            }
        }
        /* 混老頭 (七対子形): 全牌ヤオ九 */
        {
            int honroutou = 1;
            for (i = 0; i < MJ_RANKS; i++)
                if (hand->counts[i] > 0 && i != 0 && i != 8) honroutou = 0;
            if (honroutou) { mask |= MJ_YAKU_HONROUTOU; han += 2; }
        }
        if ((!ev_all_green && local_yakuman == 0 &&
             !ctx->tenhou && !ctx->chiihou) || ctx->aotenjou)
            han += ctx->dora_count + ctx->uradora_count + ctx->aka_count;
        if (ev_all_green) { mask |= MJ_YAKU_RYUU; }
        {
            yakuman_count = (ev_all_green ? 1 : 0) + local_yakuman +
                            (ctx->tenhou ? 1 : 0) + (ctx->chiihou ? 1 : 0);
            if (ctx->aotenjou) {
                /* 青天井: 役満でも一般役・ドラ類を複合加算。
                 * 13翻以上は数え役満として is_yakuman を立てる
                 * (通常形と同じ。役満縛り対策)。 */
                if (yakuman_count > 0)
                    han += 13 * yakuman_count;
                else if (han >= 13) { mask |= MJ_YAKU_KAZOE; yakuman_count = 1; }
            } else {
                if (yakuman_count == 0 && han >= 13) { mask |= MJ_YAKU_KAZOE; yakuman_count = 1; }
                if (yakuman_count > 0) han = 13 * yakuman_count;
            }
            compute_score(han, 25, yakuman_count, ctx->is_dealer,
                          ctx->is_tsumo, ctx->aotenjou, &r);
        }
        r.is_win = 1;
        r.yaku_mask = mask;
        r.local_yaku_mask = local_mask;
        r.dora_count = (yakuman_count && !ctx->aotenjou) ? 0 : ctx->dora_count;
        r.uradora_count = (yakuman_count && !ctx->aotenjou) ? 0 : ctx->uradora_count;
        r.aka_count = (yakuman_count && !ctx->aotenjou) ? 0 : ctx->aka_count;
        ev_best = r;
        ev_found = 1;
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

int mj_best_discard(const int counts_in[MJ_RANKS], int meld_count,
                    int *out_rank, int *out_shanten, int *out_ukeire)
{
    int r, t;
    int best_rank = -1, best_shanten = 99, best_ukeire = -1, best_support = 99;
    int best_edge = -1;
    if (!counts_valid(counts_in) || !meld_count_valid(meld_count)) return 0;
    for (r = 0; r < MJ_RANKS; r++) {
        int counts[MJ_RANKS];
        int i, shanten, ukeire_tiles = 0, support = 0, edge;
        if (counts_in[r] == 0) continue;
        for (i = 0; i < MJ_RANKS; i++) counts[i] = counts_in[i];
        counts[r]--;
        shanten = mj_shanten(counts, meld_count);
        for (t = 0; t < MJ_RANKS; t++) {
            if (counts[t] < MJ_MAX_COPIES) {
                counts[t]++;
                if (mj_shanten(counts, meld_count) < shanten)
                    ukeire_tiles += MJ_MAX_COPIES - (counts[t] - 1);
                counts[t]--;
            }
        }
        for (i = r - 2; i <= r + 2; i++) {
            if (i >= 0 && i < MJ_RANKS && i != r) support += counts_in[i];
        }
        edge = r - 4;
        if (edge < 0) edge = -edge;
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

int mj_local_yaku_is_yakuman(unsigned bit)
{
    switch (bit) {
    case MJ_LOCAL_RENHOU:
    case MJ_LOCAL_DAISHARIN:
    case MJ_LOCAL_DAICHIKURIN:
    case MJ_LOCAL_DAISUURIN:
    case MJ_LOCAL_ISHINOU:
    case MJ_LOCAL_DAISHICHISEI:
        return 1;
    default:
        return 0;
    }
}

int mj_local_yaku_han(unsigned bit, int menzen)
{
    switch (bit) {
    case MJ_LOCAL_TSUBAME:
    case MJ_LOCAL_KANBURI:
    case MJ_LOCAL_SHIIN:        return 1;
    case MJ_LOCAL_SANRENKOU:
    case MJ_LOCAL_UUMENCHII:    return 2;
    case MJ_LOCAL_ISSOKU:       return menzen ? 3 : 2;
    case MJ_LOCAL_IPPIN:
    case MJ_LOCAL_KYUUPIN:      return 5;
    case MJ_LOCAL_RENHOU:
    case MJ_LOCAL_DAISHARIN:
    case MJ_LOCAL_DAICHIKURIN:
    case MJ_LOCAL_DAISUURIN:
    case MJ_LOCAL_ISHINOU:      return 13;
    case MJ_LOCAL_DAISHICHISEI: return 26;
    default:                    return 0;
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
