/* test_gacha.c - 雀玉ガチャの抽選・天井・交換・保存のテスト */
#include <stdio.h>
#include <string.h>
#include "gacha.h"

static int checks = 0, fails = 0;
#define CHECK(cond) do { checks++; if (!(cond)) { fails++; \
    printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main(void)
{
    GachaState s;
    GachaResult r[10];
    int i, kind_count[GACHA_KIND_COUNT] = {0};

    /* 景品172個の内訳 (v1.28.2で84個、v1.28.16で44個追加) */
    CHECK(GACHA_PRIZE_COUNT == 172);
    /* CPU22個は景品から除外 (現行150個) */
    CHECK(GACHA_ACTIVE_PRIZE_COUNT == 150);
    CHECK(gacha_rarity_count(GACHA_RARITY_UR) == 14);
    CHECK(gacha_rarity_count(GACHA_RARITY_SSR) == 24);
    CHECK(gacha_rarity_count(GACHA_RARITY_SR) == 33);
    CHECK(gacha_rarity_count(GACHA_RARITY_R) == 42);
    CHECK(gacha_rarity_count(GACHA_RARITY_N) == 37);
    for (i = 0; i < GACHA_PRIZE_COUNT; i++)
        kind_count[g_gacha_prizes[i].kind]++;
    CHECK(kind_count[GACHA_KIND_VOICE] == 9);
    CHECK(kind_count[GACHA_KIND_TILE] == 37);
    CHECK(kind_count[GACHA_KIND_BUTTON] == 29);
    CHECK(kind_count[GACHA_KIND_TITLE] == 38);
    CHECK(kind_count[GACHA_KIND_CPU] == 22);
    CHECK(kind_count[GACHA_KIND_FELT] == 37);
    /* ボイス景品の声IDが重複しない */
    {
        int seen = 0;
        for (i = 0; i < GACHA_PRIZE_COUNT; i++) {
            const GachaPrize *p = &g_gacha_prizes[i];
            if (p->kind == GACHA_KIND_VOICE) {
                CHECK(p->voice_id >= 1 && p->voice_id <= 9);
                CHECK(!(seen & (1 << p->voice_id)));
                seen |= 1 << p->voice_id;
            }
        }
        CHECK(seen == 0x3FE);
    }

    /* 初期装備は全種類デフォルト (CPU・ボイス含む) */
    gacha_init(&s, 1);
    for (i = 0; i < GACHA_KIND_COUNT; i++)
        CHECK(s.equip[i] == -1);
    CHECK(s.cpu_per_seat == 0);
    CHECK(s.cpu_seat[0] == -1 && s.cpu_seat[1] == -1 &&
          s.cpu_seat[2] == -1);
    CHECK(s.voice_owned == 1); /* デフォルトボイスのみ所持 */
    CHECK(s.owned[0] == 0 && s.owned[1] == 0 && s.owned[2] == 0);

    /* 残高不足では引けない */
    gacha_init(&s, 12345);
    CHECK(gacha_pull(&s, 1, r) == 0);
    CHECK(s.jantama == 0 && s.total_pulls == 0);

    /* 単発: 消費・所持・天井カウンタ */
    gacha_add(&s, 1000);
    CHECK(gacha_pull(&s, 1, r) == 1);
    CHECK(s.jantama == 900 + r[0].refund);
    CHECK(s.total_pulls == 1 && s.exchange_pulls == 1);
    CHECK(gacha_is_owned(&s, r[0].prize_id));

    /* 10連の10枠目はSR以上確定 */
    {
        int t;
        for (t = 0; t < 200; t++) {
            gacha_init(&s, 777 + t * 131);
            gacha_add(&s, GACHA_TEN_COST);
            CHECK(gacha_pull(&s, 10, r) == 1);
            CHECK(g_gacha_prizes[r[9].prize_id].rarity >=
                  GACHA_RARITY_SR);
        }
    }

    /* 天井: 99連SSR以上なしの次の1枠はSSR以上確定でリセット */
    gacha_init(&s, 4242);
    gacha_add(&s, 100000);
    s.pity = GACHA_PITY_LIMIT - 1;
    CHECK(gacha_pull(&s, 1, r) == 1);
    CHECK(g_gacha_prizes[r[0].prize_id].rarity >= GACHA_RARITY_SSR);
    CHECK(s.pity == 0);

    /* 排出率がだいたい設計どおり (20万連) */
    {
        int counts[GACHA_RARITY_COUNT] = {0};
        int total = 200000;
        gacha_init(&s, 20261227);
        s.jantama = GACHA_JANTAMA_MAX;
        for (i = 0; i < total; i++) {
            /* 天井の影響を消すため毎回リセットし、残高も補充する */
            s.pity = 0;
            s.jantama = GACHA_JANTAMA_MAX;
            if (!gacha_pull(&s, 1, r)) { CHECK(0); break; }
            counts[g_gacha_prizes[r[0].prize_id].rarity]++;
        }
        /* UR0.5% SSR3% SR12% R34.5% N50% (±20%相対で見る) */
        CHECK(counts[GACHA_RARITY_UR] > total * 4 / 1000);
        CHECK(counts[GACHA_RARITY_UR] < total * 6 / 1000);
        CHECK(counts[GACHA_RARITY_SSR] > total * 24 / 1000);
        CHECK(counts[GACHA_RARITY_SSR] < total * 36 / 1000);
        CHECK(counts[GACHA_RARITY_SR] > total * 100 / 1000);
        CHECK(counts[GACHA_RARITY_SR] < total * 140 / 1000);
        CHECK(counts[GACHA_RARITY_R] > total * 320 / 1000);
        CHECK(counts[GACHA_RARITY_R] < total * 370 / 1000);
        CHECK(counts[GACHA_RARITY_N] > total * 470 / 1000);
        CHECK(counts[GACHA_RARITY_N] < total * 530 / 1000);
    }

    /* ピックアップ: URの約半分がピックアップ */
    {
        int ur = 0, pick = 0;
        gacha_init(&s, 999);
        s.pickup_id = 3; /* 雀神 */
        for (i = 0; i < 200000 && ur < 400; i++) {
            s.pity = GACHA_PITY_LIMIT - 1; /* SSR以上確定枠で回す */
            s.jantama = GACHA_JANTAMA_MAX;
            gacha_pull(&s, 1, r);
            if (g_gacha_prizes[r[0].prize_id].rarity ==
                GACHA_RARITY_UR) {
                ur++;
                if (r[0].prize_id == 3) pick++;
            }
        }
        CHECK(ur >= 400);
        CHECK(pick > ur * 35 / 100 && pick < ur * 65 / 100);
    }

    /* 重複は変換玉になる */
    gacha_init(&s, 31337);
    s.owned[0] = ~0ULL;
    s.owned[1] = ~0ULL;
    s.owned[2] = ~0ULL;
    s.voice_owned = 0x3FF;
    gacha_add(&s, GACHA_TEN_COST);
    {
        int refund = 0;
        CHECK(gacha_pull(&s, 10, r) == 1);
        for (i = 0; i < 10; i++) {
            CHECK(r[i].is_new == 0);
            CHECK(r[i].refund ==
                  gacha_refund(g_gacha_prizes[r[i].prize_id].rarity));
            refund += r[i].refund;
        }
        CHECK(s.jantama == refund);
    }

    /* 300連交換 */
    gacha_init(&s, 555);
    CHECK(gacha_exchange_ur(&s, 0, r) == 0);
    s.exchange_pulls = GACHA_EXCHANGE_PULLS;
    CHECK(gacha_exchange_ur(&s, 6, r) == 0); /* SSRは交換不可 */
    CHECK(gacha_exchange_ur(&s, 0, r) == 1);
    CHECK(r[0].is_new == 1);
    CHECK(s.voice_owned & (1 << 6)); /* ずんだもん */
    CHECK(s.exchange_pulls == 0);

    /* 装備トグル */
    gacha_init(&s, 1);
    CHECK(gacha_toggle_equip(&s, 35) == -2); /* 未所持 */
    s.owned[0] |= 1ULL << 35;
    CHECK(gacha_toggle_equip(&s, 35) == 35);
    CHECK(gacha_toggle_equip(&s, 35) == -1);

    /* デイリー (時計戻しでは再取得できない) */
    gacha_init(&s, 1);
    CHECK(gacha_daily_bonus(&s, 20261227) == 1);
    CHECK(s.jantama == 200);
    CHECK(gacha_daily_bonus(&s, 20261227) == 0);
    CHECK(gacha_daily_bonus(&s, 20261226) == 0);
    CHECK(gacha_daily_bonus(&s, 20261228) == 1);
    CHECK(s.jantama == 400);

    /* 残高上限 */
    gacha_init(&s, 1);
    CHECK(gacha_add(&s, GACHA_JANTAMA_MAX + 5000) == GACHA_JANTAMA_MAX);
    CHECK(s.jantama == GACHA_JANTAMA_MAX);

    /* 保存→読み込みの往復 */
    {
        char buf[512];
        GachaState t;
        gacha_init(&s, 987654);
        s.jantama = 12345;
        s.pity = 37;
        s.exchange_pulls = 188;
        s.total_pulls = 488;
        s.pickup_id = 3;
        s.owned[0] = (1ULL << 35) | (1ULL << 12) | (1ULL << 43);
        s.owned[1] = (1ULL << (127 - 64)) | (1ULL << (100 - 64));
        s.owned[2] = 1ULL << (171 - 128);
        s.voice_owned = 1 | (1 << 6) | (1 << 9);
        s.equip[GACHA_KIND_TILE] = 35;
        s.equip[GACHA_KIND_FELT] = 43;
        s.cpu_per_seat = 1;
        s.cpu_seat[0] = 12;
        s.owned[0] |= 1ULL << 12;
        s.daily = 20261227;
        CHECK(gacha_serialize(&s, buf, sizeof(buf)) > 0);
        gacha_parse(&t, buf);
        CHECK(t.jantama == 12345 && t.pity == 37);
        CHECK(t.exchange_pulls == 188 && t.total_pulls == 488);
        CHECK(t.pickup_id == 3 && t.owned[0] == s.owned[0] &&
              t.owned[1] == s.owned[1] && t.owned[2] == s.owned[2]);
        CHECK(gacha_is_owned(&t, 127) && gacha_is_owned(&t, 100));
        CHECK(gacha_is_owned(&t, 171));
        CHECK(gacha_is_owned(&t, 128)); /* つくよみちゃん */
        CHECK(t.voice_owned == s.voice_owned);
        CHECK(t.equip[GACHA_KIND_TILE] == 35);
        CHECK(t.equip[GACHA_KIND_FELT] == 43);
        CHECK(t.cpu_per_seat == 1 && t.cpu_seat[0] == 12);
        CHECK(t.seed == 987654 && t.daily == 20261227);
    }

    /* 壊れた保存でも落ちない */
    {
        GachaState t;
        gacha_parse(&t, "jantama=-50\npity=99999\npickup=35\n"
                        "equip=99,35,0,0,0,0\nseed=0\n");
        CHECK(t.jantama == 0);
        CHECK(t.pity == GACHA_PITY_LIMIT - 1);
        CHECK(t.pickup_id == 0); /* UR以外は既定へ */
        CHECK(t.equip[GACHA_KIND_VOICE] == -1);
        gacha_parse(&t, NULL);
        CHECK(t.jantama == 0);
        /* 旧形式 (owned のみ) も読める */
        gacha_parse(&t, "owned=8\n");
        CHECK(gacha_is_owned(&t, 3) && !gacha_is_owned(&t, 100));
    }

    /* CPU性格は景品廃止で常に既定50 */
    {
        int ids[4] = { -1, 20, -1, 12 };
        int a, d, rd, nk;
        gacha_set_cpu_personas(ids);
        gacha_cpu_persona(1, &a, &d, &rd, &nk);
        CHECK(a == 50 && d == 50 && rd == 50 && nk == 50);
        gacha_cpu_persona(3, &a, &d, &rd, &nk);
        CHECK(a == 50 && d == 50 && rd == 50 && nk == 50);
    }

    /* レアリティ順一覧 (コレクション・景品一覧) */
    {
        int ids[GACHA_PRIZE_COUNT];
        int n = gacha_sorted_ids(ids, GACHA_PRIZE_COUNT, -1);
        CHECK(n == GACHA_ACTIVE_PRIZE_COUNT);
        for (i = 1; i < n; i++)
            CHECK(g_gacha_prizes[ids[i - 1]].rarity >=
                  g_gacha_prizes[ids[i]].rarity);
        for (i = 0; i < n; i++)
            CHECK(g_gacha_prizes[ids[i]].kind != GACHA_KIND_CPU);
        n = gacha_sorted_ids(ids, GACHA_PRIZE_COUNT, GACHA_KIND_TILE);
        CHECK(n == 37);
        for (i = 1; i < n; i++)
            CHECK(g_gacha_prizes[ids[i - 1]].rarity >=
                  g_gacha_prizes[ids[i]].rarity);
    }

    /* CPU景品は引けず、交換・装備もできない */
    {
        gacha_init(&s, 20261227);
        s.jantama = GACHA_JANTAMA_MAX;
        s.exchange_pulls = GACHA_EXCHANGE_PULLS;
        CHECK(gacha_exchange_ur(&s, 4, r) == 0); /* 黒猫の化身 */
        s.owned[0] |= 1ULL << 4;
        CHECK(gacha_toggle_equip(&s, 4) == -2);
        for (i = 0; i < 20000; i++) {
            s.pity = 0;
            s.jantama = GACHA_JANTAMA_MAX;
            CHECK(gacha_pull(&s, 1, r) == 1);
            CHECK(g_gacha_prizes[r[0].prize_id].kind !=
                  GACHA_KIND_CPU);
        }
    }

    /* CPU景品の削除補填: 全部所持で3,640玉、一度だけ */
    {
        GachaState t;
        char buf[512];
        uint64_t cpu_bits[3] = {0, 0, 0};
        for (i = 0; i < GACHA_PRIZE_COUNT; i++)
            if (g_gacha_prizes[i].kind == GACHA_KIND_CPU)
                cpu_bits[i >> 6] |= 1ULL << (i & 63);
        snprintf(buf, sizeof(buf),
                 "jantama=100\nowned=%llx\nowned2=%llx\n"
                 "pickup=4\nequip=-1,-1,-1,-1,4,-1\n"
                 "cpu_per_seat=1\ncpu_seat=4,12,20\n",
                 (unsigned long long)cpu_bits[0],
                 (unsigned long long)cpu_bits[1]);
        gacha_parse(&t, buf);
        CHECK(t.cpu_comp_paid == 3640);
        CHECK(t.jantama == 100 + 3640);
        CHECK(t.owned[0] == 0 && t.owned[1] == 0 && t.owned[2] == 0);
        CHECK(t.equip[GACHA_KIND_CPU] == -1 && t.cpu_per_seat == 0);
        CHECK(t.cpu_seat[0] == -1 && t.pickup_id == 0);
        CHECK(gacha_owned_count(&t) == 0);
        /* 保存して読み直しても二重に払わない */
        CHECK(gacha_serialize(&t, buf, sizeof(buf)) > 0);
        gacha_parse(&t, buf);
        CHECK(t.cpu_comp_paid == 0);
        CHECK(t.jantama == 100 + 3640);
    }

    printf("test_gacha: %d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
