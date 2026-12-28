/*
 * gacha.c - 雀玉ガチャの抽選・所持・保存 (core/gacha.h 参照)
 * 乱数はガチャ専用の xorshift32 を状態に持ち、引くたびに進める。
 * 消費・結果・所持・天井カウンタ・種は gacha_pull の中で確定し、
 * UI側は演出を始める前に保存する (電源断で結果が変わらない)。
 */
#include "gacha.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define V GACHA_KIND_VOICE
#define T GACHA_KIND_TILE
#define B GACHA_KIND_BUTTON
#define Ti GACHA_KIND_TITLE
#define C GACHA_KIND_CPU
#define F GACHA_KIND_FELT
#define UR GACHA_RARITY_UR
#define SSR GACHA_RARITY_SSR
#define SR GACHA_RARITY_SR
#define R GACHA_RARITY_R
#define N GACHA_RARITY_N

/* 景品172個。先頭44個はモックv2の並び (UR→N)、45個目以降は
 * v1.28.2で84個、129個目以降はv1.28.16で44個追加。
 * IDは所持ビット互換のため固定。追加は末尾へ足すこと。 */
const GachaPrize g_gacha_prizes[GACHA_PRIZE_COUNT] = {
    /* UR 6個 */
    { V, UR, "ずんだもん", "VOICEVOXの声で役を読み上げ", 6, 0x7AC74F,
      50, 50, 50, 50, "" },
    { T, UR, "白磁・虹箔", "虹色に光る牌", -1, 0xF0E6FF,
      50, 50, 50, 50, "" },
    { B, UR, "虹彩", "虹色のボタン", -1, 0xFF9AD5,
      50, 50, 50, 50, "" },
    { Ti, UR, "雀神", "称号", -1, 0xFFD75E, 50, 50, 50, 50, "" },
    { C, UR, "黒猫の化身", "何を考えているか分からない", -1, 0x2A2438,
      85, 60, 95, 55, "にゃあ (それが答えです)" },
    { F, UR, "星空", "星の見える卓", -1, 0x141C3A,
      50, 50, 50, 50, "" },
    /* SSR 8個 */
    { V, SSR, "はやくち", "速い読み上げ", 5, 0xE8C87A,
      50, 50, 50, 50, "" },
    { V, SSR, "四国めたん", "VOICEVOXの声で役を読み上げ", 7, 0xE88BB0,
      50, 50, 50, 50, "" },
    { V, SSR, "春日部つむぎ", "VOICEVOXの声で役を読み上げ", 8, 0xF0A860,
      50, 50, 50, 50, "" },
    { T, SSR, "漆黒・金箔", "黒地に金の牌", -1, 0x3A3226,
      50, 50, 50, 50, "" },
    { B, SSR, "紫電", "紫に光るボタン", -1, 0x9A5CFF,
      50, 50, 50, 50, "" },
    { Ti, SSR, "天和の申し子", "称号", -1, 0xFFD75E, 50, 50, 50, 50, "" },
    { C, SSR, "攻め姫・朱音", "とにかく押す", -1, 0xC03028,
      95, 20, 55, 70, "降りるという選択肢はありません" },
    { F, SSR, "黒曜", "黒い卓", -1, 0x181820, 50, 50, 50, 50, "" },
    /* SR 9個 */
    { V, SR, "あまい", "さらに高い声", 2, 0xF2B8C6,
      50, 50, 50, 50, "" },
    { V, SR, "ひくい", "低い声", 4, 0x8AA0C0, 50, 50, 50, 50, "" },
    { T, SR, "朱塗り", "朱色の牌", -1, 0xE8A090, 50, 50, 50, 50, "" },
    { T, SR, "蒼氷", "氷のような青い牌", -1, 0xB8D8F0,
      50, 50, 50, 50, "" },
    { B, SR, "朱雀", "赤いボタン", -1, 0xE04030, 50, 50, 50, 50, "" },
    { Ti, SR, "読みの鬼", "称号", -1, 0xC0D8FF, 50, 50, 50, 50, "" },
    { C, SR, "守り屋・亀田", "降り上手", -1, 0x4A7A5A,
      25, 90, 70, 30, "ここは降りるのが勝ち筋です" },
    { C, SR, "読み師・梟", "待ちをよく読む", -1, 0x6A5A8A,
      45, 65, 90, 40, "その牌、見えていますよ" },
    { F, SR, "深紫", "紫の卓", -1, 0x2E1F4A, 50, 50, 50, 50, "" },
    /* R 12個 */
    { V, R, "ふつう", "高さを変えない素の声", 1, 0xD8D0C0,
      50, 50, 50, 50, "" },
    { V, R, "おちつき", "少し低くゆっくり", 3, 0xA8B8A8,
      50, 50, 50, 50, "" },
    { T, R, "桜吹雪", "桜色の牌", -1, 0xF6CBD8, 50, 50, 50, 50, "" },
    { T, R, "藍鉄", "藍色の牌", -1, 0x9AB4D8, 50, 50, 50, 50, "" },
    { B, R, "瑠璃青", "青いボタン", -1, 0x3050C8, 50, 50, 50, 50, "" },
    { B, R, "若葉", "緑のボタン", -1, 0x58B058, 50, 50, 50, 50, "" },
    { Ti, R, "ドラ職人", "称号", -1, 0xFFE8A0, 50, 50, 50, 50, "" },
    { Ti, R, "鳴き上手", "称号", -1, 0xFFE8A0, 50, 50, 50, 50, "" },
    { C, R, "鳴き屋・カラス", "よく鳴く", -1, 0x303038,
      60, 35, 40, 95, "鳴ける牌は鳴く、それだけです" },
    { C, R, "速攻・疾風", "早い和了を狙う", -1, 0x58A8C8,
      80, 30, 35, 75, "速さこそ正義です" },
    { F, R, "藍染め", "藍色の卓", -1, 0x1E3458, 50, 50, 50, 50, "" },
    { F, R, "酒蔵", "茶色の卓", -1, 0x4A3420, 50, 50, 50, 50, "" },
    /* N 9個 */
    { T, N, "若竹", "竹色の牌", -1, 0xC8E0B8, 50, 50, 50, 50, "" },
    { B, N, "灰銀", "銀色のボタン", -1, 0xB8BCC4, 50, 50, 50, 50, "" },
    { Ti, N, "流局の達人", "称号", -1, 0xD8D8D8, 50, 50, 50, 50, "" },
    { Ti, N, "一発屋", "称号", -1, 0xD8D8D8, 50, 50, 50, 50, "" },
    { Ti, N, "安全第一", "称号", -1, 0xD8D8D8, 50, 50, 50, 50, "" },
    { C, N, "新人・ぴよ", "よく振る", -1, 0xF0D060,
      55, 15, 15, 60, "えっと、これ切って大丈夫ですか" },
    { C, N, "おっとり・ぽん太", "のんびり打つ", -1, 0xC8A878,
      30, 55, 30, 45, "まあまあ、ゆっくりいきましょう" },
    { F, N, "浅葱", "淡い青緑の卓", -1, 0x2A5A58, 50, 50, 50, 50, "" },
    { F, N, "灰桜", "灰がかった桜色の卓", -1, 0x5A4A52,
      50, 50, 50, 50, "" },
    /* v1.28.2 追加84個 (UR6/SSR12/SR19/R24/N23) */
    { T, UR, "月光・銀箔", "月明かりの牌", -1, 0xE8ECFF,
      50, 50, 50, 50, "" },
    { T, UR, "深海・真珠", "深い青の牌", -1, 0x284878,
      50, 50, 50, 50, "" },
    { B, UR, "金環", "金の輪のボタン", -1, 0xFFC840,
      50, 50, 50, 50, "" },
    { Ti, UR, "天上天下", "称号", -1, 0xFFD75E,
      50, 50, 50, 50, "" },
    { C, UR, "白狐の化身", "静かに待ちを読む", -1, 0xF0E8E0,
      70, 80, 95, 35, "その待ち、見えています" },
    { F, UR, "銀河", "星雲の卓", -1, 0x1A1440,
      50, 50, 50, 50, "" },
    { T, SSR, "翡翠・金縁", "緑に金の牌", -1, 0x2E8B6E,
      50, 50, 50, 50, "" },
    { T, SSR, "紅玉", "赤く光る牌", -1, 0xC02840,
      50, 50, 50, 50, "" },
    { T, SSR, "蒼玉", "青く光る牌", -1, 0x2858C8,
      50, 50, 50, 50, "" },
    { B, SSR, "蒼炎", "青い炎のボタン", -1, 0x3080FF,
      50, 50, 50, 50, "" },
    { B, SSR, "白銀", "白銀のボタン", -1, 0xE8E8F0,
      50, 50, 50, 50, "" },
    { Ti, SSR, "役満請負人", "称号", -1, 0xFFD75E,
      50, 50, 50, 50, "" },
    { Ti, SSR, "不敗の雀士", "称号", -1, 0xFFD75E,
      50, 50, 50, 50, "" },
    { C, SSR, "鉄壁・玄武", "守りが固い", -1, 0x3A5A4A,
      35, 95, 80, 25, "振り込むわけにはいきません" },
    { C, SSR, "疾風・白虎", "速攻で押す", -1, 0xE8E0D0,
      90, 35, 60, 80, "先に上がれば勝ちです" },
    { F, SSR, "翡翠の間", "緑の卓", -1, 0x14402E,
      50, 50, 50, 50, "" },
    { F, SSR, "紅の間", "赤い卓", -1, 0x481818,
      50, 50, 50, 50, "" },
    { F, SSR, "蒼の間", "青い卓", -1, 0x182848,
      50, 50, 50, 50, "" },
    { T, SR, "桜貝", "淡い桃色の牌", -1, 0xF8D8E0,
      50, 50, 50, 50, "" },
    { T, SR, "若葉", "若葉色の牌", -1, 0xA8D888,
      50, 50, 50, 50, "" },
    { T, SR, "夕焼け", "夕色の牌", -1, 0xF0A060,
      50, 50, 50, 50, "" },
    { T, SR, "夜空", "夜色の牌", -1, 0x283058,
      50, 50, 50, 50, "" },
    { T, SR, "雪原", "白い牌", -1, 0xF8F8F8,
      50, 50, 50, 50, "" },
    { B, SR, "蜜柑", "橙のボタン", -1, 0xF08828,
      50, 50, 50, 50, "" },
    { B, SR, "葡萄", "紫のボタン", -1, 0x7030A0,
      50, 50, 50, 50, "" },
    { B, SR, "薄荷", "淡い緑のボタン", -1, 0x88D8B8,
      50, 50, 50, 50, "" },
    { Ti, SR, "ドラの申し子", "称号", -1, 0xC0D8FF,
      50, 50, 50, 50, "" },
    { Ti, SR, "一発の鬼", "称号", -1, 0xC0D8FF,
      50, 50, 50, 50, "" },
    { Ti, SR, "鳴きの達人", "称号", -1, 0xC0D8FF,
      50, 50, 50, 50, "" },
    { Ti, SR, "守りの達人", "称号", -1, 0xC0D8FF,
      50, 50, 50, 50, "" },
    { C, SR, "攻め屋・虎徹", "押して押す", -1, 0xB85828,
      88, 30, 50, 65, "押せるときに押す" },
    { C, SR, "読み屋・狐火", "待ち読みが得意", -1, 0xC86830,
      50, 70, 88, 40, "その牌は危ないですよ" },
    { C, SR, "鳴き屋・燕", "鳴きが速い", -1, 0x384868,
      65, 40, 45, 90, "鳴いて進めます" },
    { F, SR, "桜の卓", "桜色の卓", -1, 0x4A2A34,
      50, 50, 50, 50, "" },
    { F, SR, "竹林", "竹の卓", -1, 0x1E3A24,
      50, 50, 50, 50, "" },
    { F, SR, "海原", "海の卓", -1, 0x14344A,
      50, 50, 50, 50, "" },
    { F, SR, "夕凪", "夕色の卓", -1, 0x3A2A20,
      50, 50, 50, 50, "" },
    { T, R, "蜜柑色", "橙の牌", -1, 0xF8C088,
      50, 50, 50, 50, "" },
    { T, R, "葡萄色", "紫の牌", -1, 0xC8A8D8,
      50, 50, 50, 50, "" },
    { T, R, "薄荷色", "淡緑の牌", -1, 0xB8E8D0,
      50, 50, 50, 50, "" },
    { T, R, "空色", "空色の牌", -1, 0xA8D0F0,
      50, 50, 50, 50, "" },
    { T, R, "桃色", "桃色の牌", -1, 0xF8C0D0,
      50, 50, 50, 50, "" },
    { T, R, "檸檬色", "黄色の牌", -1, 0xF0E090,
      50, 50, 50, 50, "" },
    { B, R, "桃", "桃色のボタン", -1, 0xF090B0,
      50, 50, 50, 50, "" },
    { B, R, "空", "空色のボタン", -1, 0x70B8E8,
      50, 50, 50, 50, "" },
    { B, R, "檸檬", "黄色のボタン", -1, 0xE8D848,
      50, 50, 50, 50, "" },
    { B, R, "若草", "草色のボタン", -1, 0x78C860,
      50, 50, 50, 50, "" },
    { Ti, R, "聴牌職人", "称号", -1, 0xFFE8A0,
      50, 50, 50, 50, "" },
    { Ti, R, "流局名人", "称号", -1, 0xFFE8A0,
      50, 50, 50, 50, "" },
    { Ti, R, "赤ドラ職人", "称号", -1, 0xFFE8A0,
      50, 50, 50, 50, "" },
    { Ti, R, "裏ドラ職人", "称号", -1, 0xFFE8A0,
      50, 50, 50, 50, "" },
    { Ti, R, "槓の職人", "称号", -1, 0xFFE8A0,
      50, 50, 50, 50, "" },
    { C, R, "速攻・隼", "速い", -1, 0x686878,
      82, 28, 38, 70, "速さで決めます" },
    { C, R, "守り・狸", "守り上手", -1, 0x8A6A48,
      32, 82, 62, 28, "ここは降ります" },
    { C, R, "読み・猫", "読みが鋭い", -1, 0x585868,
      55, 62, 82, 42, "にゃんとなく分かります" },
    { C, R, "鳴き・犬", "よく鳴く", -1, 0xA07850,
      62, 38, 35, 92, "鳴けるなら鳴きます" },
    { F, R, "若草の卓", "草色の卓", -1, 0x2A4420,
      50, 50, 50, 50, "" },
    { F, R, "空の卓", "空色の卓", -1, 0x243A50,
      50, 50, 50, 50, "" },
    { F, R, "桃の卓", "桃色の卓", -1, 0x442A34,
      50, 50, 50, 50, "" },
    { F, R, "砂浜", "砂色の卓", -1, 0x4A4030,
      50, 50, 50, 50, "" },
    { F, R, "森の卓", "森の卓", -1, 0x1C3020,
      50, 50, 50, 50, "" },
    { T, N, "生成り", "生成りの牌", -1, 0xE8E0C8,
      50, 50, 50, 50, "" },
    { T, N, "薄灰", "灰色の牌", -1, 0xC8C8C8,
      50, 50, 50, 50, "" },
    { T, N, "薄茶", "茶色の牌", -1, 0xD8B898,
      50, 50, 50, 50, "" },
    { T, N, "薄青", "淡い青の牌", -1, 0xB8CCE0,
      50, 50, 50, 50, "" },
    { B, N, "生成り色", "生成りのボタン", -1, 0xD8C8A8,
      50, 50, 50, 50, "" },
    { B, N, "薄灰色", "灰色のボタン", -1, 0xA8A8A8,
      50, 50, 50, 50, "" },
    { B, N, "薄茶色", "茶色のボタン", -1, 0xB89878,
      50, 50, 50, 50, "" },
    { Ti, N, "初心者", "称号", -1, 0xD8D8D8,
      50, 50, 50, 50, "" },
    { Ti, N, "見習い", "称号", -1, 0xD8D8D8,
      50, 50, 50, 50, "" },
    { Ti, N, "常連", "称号", -1, 0xD8D8D8,
      50, 50, 50, 50, "" },
    { Ti, N, "旅人", "称号", -1, 0xD8D8D8,
      50, 50, 50, 50, "" },
    { Ti, N, "昼寝好き", "称号", -1, 0xD8D8D8,
      50, 50, 50, 50, "" },
    { Ti, N, "お茶好き", "称号", -1, 0xD8D8D8,
      50, 50, 50, 50, "" },
    { C, N, "新人・ひよこ", "まだ慣れていない", -1, 0xF0D888,
      50, 20, 20, 55, "えっと、どうしましょう" },
    { C, N, "おっとり・亀", "のんびり", -1, 0x78A878,
      28, 60, 35, 30, "ゆっくりいきましょう" },
    { C, N, "元気・子犬", "元気に打つ", -1, 0xC8A068,
      68, 25, 28, 75, "どんどんいきます" },
    { C, N, "眠そう・猫", "眠そうに打つ", -1, 0x888898,
      45, 45, 55, 35, "ねむいです" },
    { F, N, "畳の間", "畳色の卓", -1, 0x3A4030,
      50, 50, 50, 50, "" },
    { F, N, "木目の卓", "木の卓", -1, 0x3E2E20,
      50, 50, 50, 50, "" },
    { F, N, "石の卓", "石色の卓", -1, 0x343840,
      50, 50, 50, 50, "" },
    { F, N, "紙の卓", "紙色の卓", -1, 0x444038,
      50, 50, 50, 50, "" },
    { F, N, "土の卓", "土色の卓", -1, 0x3A2E24,
      50, 50, 50, 50, "" },
    { F, N, "灰の卓", "灰色の卓", -1, 0x383838,
      50, 50, 50, 50, "" },    /* v1.28.16 追加44個 (UR4/SSR7/SR10/R12/N11)。
     * ボイスはつくよみちゃん (COEIROINK、れいせいのみ)。 */
    { V, UR, "つくよみちゃん", "COEIROINKの声で役を読み上げ", 9, 0x8FD0E8,
      50, 50, 50, 50, "" },
    { T, UR, "暁・金箔", "暁色に金の牌", -1, 0xF0C8A8,
      50, 50, 50, 50, "" },
    { B, UR, "暁光", "暁色のボタン", -1, 0xFFB060,
      50, 50, 50, 50, "" },
    { F, UR, "暁の卓", "暁色の卓", -1, 0x3A2430,
      50, 50, 50, 50, "" },
    { Ti, SSR, "雀王", "称号", -1, 0xFFD75E, 50, 50, 50, 50, "" },
    { T, SSR, "瑠璃・銀箔", "瑠璃色に銀の牌", -1, 0x2848A0,
      50, 50, 50, 50, "" },
    { T, SSR, "黒檀", "黒檀色の牌", -1, 0x2A2018,
      50, 50, 50, 50, "" },
    { B, SSR, "藤霞", "藤色のボタン", -1, 0xA888D8,
      50, 50, 50, 50, "" },
    { Ti, SSR, "雀聖", "称号", -1, 0xFFD75E, 50, 50, 50, 50, "" },
    { F, SSR, "藤の間", "藤色の卓", -1, 0x2C2444,
      50, 50, 50, 50, "" },
    { F, SSR, "珊瑚の間", "珊瑚色の卓", -1, 0x442824,
      50, 50, 50, 50, "" },
    { B, SR, "若桜", "若桜色のボタン", -1, 0xF0B8D8, 50, 50, 50, 50, "" },
    { T, SR, "藤色", "藤色の牌", -1, 0xC8B0E0, 50, 50, 50, 50, "" },
    { T, SR, "萌黄色", "萌黄色の牌", -1, 0xB8D878, 50, 50, 50, 50, "" },
    { B, SR, "珊瑚", "珊瑚色のボタン", -1, 0xF08878, 50, 50, 50, 50, "" },
    { B, SR, "山吹", "山吹色のボタン", -1, 0xF0B828, 50, 50, 50, 50, "" },
    { Ti, SR, "海底の鬼", "称号", -1, 0xC0D8FF, 50, 50, 50, 50, "" },
    { Ti, SR, "河底の鬼", "称号", -1, 0xC0D8FF, 50, 50, 50, 50, "" },
    { Ti, SR, "槍槓の鬼", "称号", -1, 0xC0D8FF, 50, 50, 50, 50, "" },
    { F, SR, "山吹の卓", "山吹色の卓", -1, 0x40341A,
      50, 50, 50, 50, "" },
    { F, SR, "浅縹の卓", "浅縹色の卓", -1, 0x24384A,
      50, 50, 50, 50, "" },
    { T, R, "珊瑚色", "珊瑚色の牌", -1, 0xF8B8A8, 50, 50, 50, 50, "" },
    { T, R, "山吹色", "山吹色の牌", -1, 0xF8D878, 50, 50, 50, 50, "" },
    { T, R, "利休鼠", "利休鼠色の牌", -1, 0xA8B098, 50, 50, 50, 50, "" },
    { B, R, "菖蒲", "菖蒲色のボタン", -1, 0x6858A8, 50, 50, 50, 50, "" },
    { B, R, "青竹", "青竹色のボタン", -1, 0x68B878, 50, 50, 50, 50, "" },
    { B, R, "薄紅", "薄紅色のボタン", -1, 0xF0A8B8, 50, 50, 50, 50, "" },
    { Ti, R, "門前職人", "称号", -1, 0xFFE8A0, 50, 50, 50, 50, "" },
    { Ti, R, "副露職人", "称号", -1, 0xFFE8A0, 50, 50, 50, 50, "" },
    { Ti, R, "嶺上職人", "称号", -1, 0xFFE8A0, 50, 50, 50, 50, "" },
    { F, R, "菖蒲の卓", "菖蒲色の卓", -1, 0x2A2A4A,
      50, 50, 50, 50, "" },
    { F, R, "若竹の卓", "若竹色の卓", -1, 0x243A2A,
      50, 50, 50, 50, "" },
    { F, R, "薄紅の卓", "薄紅色の卓", -1, 0x442E36,
      50, 50, 50, 50, "" },
    { T, N, "薄藤", "薄藤色の牌", -1, 0xD8C8E8, 50, 50, 50, 50, "" },
    { T, N, "薄緑", "薄緑色の牌", -1, 0xC0DCC0, 50, 50, 50, 50, "" },
    { B, N, "薄藤色", "薄藤色のボタン", -1, 0xB8A8C8, 50, 50, 50, 50, "" },
    { B, N, "薄緑色", "薄緑色のボタン", -1, 0x98B898, 50, 50, 50, 50, "" },
    { Ti, N, "朝活雀士", "称号", -1, 0xD8D8D8, 50, 50, 50, 50, "" },
    { Ti, N, "夜更かし雀士", "称号", -1, 0xD8D8D8, 50, 50, 50, 50, "" },
    { Ti, N, "週末雀士", "称号", -1, 0xD8D8D8, 50, 50, 50, 50, "" },
    { Ti, N, "修行中", "称号", -1, 0xD8D8D8, 50, 50, 50, 50, "" },
    { F, N, "薄藤の卓", "薄藤色の卓", -1, 0x363040,
      50, 50, 50, 50, "" },
    { F, N, "薄緑の卓", "薄緑色の卓", -1, 0x2E3E30,
      50, 50, 50, 50, "" },
    { F, N, "生成りの卓", "生成り色の卓", -1, 0x403C30,
      50, 50, 50, 50, "" },
};

const char *gacha_kind_name(int kind)
{
    static const char *const names[GACHA_KIND_COUNT] = {
        "ボイス", "牌デザイン", "ボタン色", "称号", "CPUキャラ", "卓背景"
    };
    if (kind < 0 || kind >= GACHA_KIND_COUNT) return "?";
    return names[kind];
}

const char *gacha_rarity_name(int rarity)
{
    static const char *const names[GACHA_RARITY_COUNT] = {
        "N", "R", "SR", "SSR", "UR"
    };
    if (rarity < 0 || rarity >= GACHA_RARITY_COUNT) return "?";
    return names[rarity];
}

int gacha_rarity_rate10(int rarity)
{
    /* パーセント×10: N50.0 R34.5 SR12.0 SSR3.0 UR0.5 */
    static const int rates[GACHA_RARITY_COUNT] = { 500, 345, 120, 30, 5 };
    if (rarity < 0 || rarity >= GACHA_RARITY_COUNT) return 0;
    return rates[rarity];
}

int gacha_refund(int rarity)
{
    static const int refunds[GACHA_RARITY_COUNT] = {
        10, 30, 100, 300, 1000
    };
    if (rarity < 0 || rarity >= GACHA_RARITY_COUNT) return 0;
    return refunds[rarity];
}

int gacha_prize_active(int prize_id)
{
    return prize_id >= 0 && prize_id < GACHA_PRIZE_COUNT &&
           g_gacha_prizes[prize_id].kind != GACHA_KIND_CPU;
}

int gacha_sorted_ids(int *ids, int cap, int kind)
{
    int rarity, i, n = 0;
    if (!ids || cap <= 0) return 0;
    for (rarity = GACHA_RARITY_UR; rarity >= GACHA_RARITY_N; rarity--)
        for (i = 0; i < GACHA_PRIZE_COUNT && n < cap; i++)
            if (gacha_prize_active(i) &&
                g_gacha_prizes[i].rarity == rarity &&
                (kind < 0 || g_gacha_prizes[i].kind == kind))
                ids[n++] = i;
    return n;
}

int gacha_rarity_count(int rarity)
{
    int i, n = 0;
    for (i = 0; i < GACHA_PRIZE_COUNT; i++)
        if (gacha_prize_active(i) &&
            g_gacha_prizes[i].rarity == rarity) n++;
    return n;
}

static uint32_t rng_next(GachaState *s)
{
    uint32_t x = s->seed ? s->seed : 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s->seed = x ? x : 0x9E3779B9u;
    return s->seed;
}

/* 0..n-1 (n>0)。偏りはガチャ用途では問題にならない範囲 */
static int rng_below(GachaState *s, int n)
{
    if (n <= 1) return 0;
    return (int)(rng_next(s) % (uint32_t)n);
}

void gacha_init(GachaState *s, uint32_t seed)
{
    int i;
    memset(s, 0, sizeof(*s));
    s->pickup_id = 0; /* ずんだもん */
    s->voice_owned = 1;
    s->cpu_compensated = 1; /* 新規は補填不要。旧保存は parse で判定 */
    for (i = 0; i < GACHA_KIND_COUNT; i++) s->equip[i] = -1;
    for (i = 0; i < 3; i++) s->cpu_seat[i] = -1;
    s->seed = seed ? seed : 0x9E3779B9u;
}

int gacha_add(GachaState *s, int amount)
{
    int before;
    if (!s || amount <= 0) return 0;
    before = s->jantama;
    s->jantama += amount;
    if (s->jantama > GACHA_JANTAMA_MAX) s->jantama = GACHA_JANTAMA_MAX;
    if (s->jantama < 0) s->jantama = 0;
    return s->jantama - before;
}

int gacha_is_owned(const GachaState *s, int prize_id)
{
    const GachaPrize *p;
    if (!s || prize_id < 0 || prize_id >= GACHA_PRIZE_COUNT) return 0;
    p = &g_gacha_prizes[prize_id];
    if (p->kind == GACHA_KIND_VOICE)
        return p->voice_id >= 0 && (s->voice_owned & (1 << p->voice_id));
    return (s->owned[prize_id >> 6] &
            (1ULL << (prize_id & 63))) != 0;
}

int gacha_owned_count(const GachaState *s)
{
    int i, n = 0;
    for (i = 0; i < GACHA_PRIZE_COUNT; i++)
        if (gacha_prize_active(i) && gacha_is_owned(s, i)) n++;
    return n;
}

/* レアリティ抽選。sr_floor=1 ならSR以上確定枠 (10連の10枠目)、
 * ssr_floor=1 ならSSR以上確定枠 (天井)。比率は通常率で正規化する */
static int roll_rarity(GachaState *s, int sr_floor, int ssr_floor)
{
    int lo = ssr_floor ? GACHA_RARITY_SSR
           : sr_floor ? GACHA_RARITY_SR : GACHA_RARITY_N;
    int total = 0, r, acc = 0, i;
    for (i = lo; i < GACHA_RARITY_COUNT; i++)
        total += gacha_rarity_rate10(i);
    r = rng_below(s, total);
    for (i = lo; i < GACHA_RARITY_COUNT; i++) {
        acc += gacha_rarity_rate10(i);
        if (r < acc) return i;
    }
    return GACHA_RARITY_UR;
}

static int roll_prize(GachaState *s, int rarity)
{
    int ids[GACHA_PRIZE_COUNT], n = 0, i;
    /* UR枠の50%はピックアップ */
    if (rarity == GACHA_RARITY_UR && gacha_prize_active(s->pickup_id) &&
        g_gacha_prizes[s->pickup_id].rarity == GACHA_RARITY_UR &&
        rng_below(s, 2) == 0)
        return s->pickup_id;
    for (i = 0; i < GACHA_PRIZE_COUNT; i++)
        if (gacha_prize_active(i) &&
            g_gacha_prizes[i].rarity == rarity) ids[n++] = i;
    return ids[rng_below(s, n)];
}

static void grant(GachaState *s, int prize_id, GachaResult *out)
{
    const GachaPrize *p = &g_gacha_prizes[prize_id];
    out->prize_id = prize_id;
    if (gacha_is_owned(s, prize_id)) {
        out->is_new = 0;
        out->refund = gacha_refund(p->rarity);
        gacha_add(s, out->refund);
    } else {
        out->is_new = 1;
        out->refund = 0;
        if (p->kind == GACHA_KIND_VOICE) {
            if (p->voice_id >= 0) s->voice_owned |= 1 << p->voice_id;
        } else {
            s->owned[prize_id >> 6] |= 1ULL << (prize_id & 63);
        }
    }
}

int gacha_pull(GachaState *s, int count, GachaResult *out)
{
    int cost, i;
    if (!s || !out || (count != 1 && count != 10)) return 0;
    cost = count == 10 ? GACHA_TEN_COST : GACHA_SINGLE_COST;
    if (s->jantama < cost) return 0;
    s->jantama -= cost;
    for (i = 0; i < count; i++) {
        int ssr_floor = s->pity >= GACHA_PITY_LIMIT - 1;
        int sr_floor = count == 10 && i == 9;
        int rarity = roll_rarity(s, sr_floor, ssr_floor);
        int prize = roll_prize(s, rarity);
        grant(s, prize, &out[i]);
        s->total_pulls++;
        s->exchange_pulls++;
        if (rarity >= GACHA_RARITY_SSR) s->pity = 0;
        else s->pity++;
    }
    return 1;
}

int gacha_exchange_ur(GachaState *s, int prize_id, GachaResult *out)
{
    if (!s || !out || !gacha_prize_active(prize_id)) return 0;
    if (g_gacha_prizes[prize_id].rarity != GACHA_RARITY_UR) return 0;
    if (s->exchange_pulls < GACHA_EXCHANGE_PULLS) return 0;
    s->exchange_pulls -= GACHA_EXCHANGE_PULLS;
    grant(s, prize_id, out);
    return 1;
}

int gacha_toggle_equip(GachaState *s, int prize_id)
{
    int kind;
    if (!s || !gacha_prize_active(prize_id)) return -2;
    if (!gacha_is_owned(s, prize_id)) return -2;
    kind = g_gacha_prizes[prize_id].kind;
    s->equip[kind] = s->equip[kind] == prize_id ? -1 : prize_id;
    return s->equip[kind];
}

int gacha_daily_bonus(GachaState *s, int today)
{
    if (!s || today <= s->daily) return 0;
    s->daily = today;
    gacha_add(s, 200);
    return 1;
}

/* ---------- 保存形式 ---------- */

int gacha_serialize(const GachaState *s, char *buf, size_t cap)
{
    int n;
    if (!s || !buf || cap == 0) return 0;
    n = snprintf(buf, cap,
        "jantama=%d\npity=%d\nexchange=%d\ntotal=%d\npickup=%d\n"
        "owned=%llx\nowned2=%llx\nowned3=%llx\nvoice_owned=%d\n"
        "equip=%d,%d,%d,%d,%d,%d\ncpu_per_seat=%d\ncpu_seat=%d,%d,%d\n"
        "cpu_comp=%d\nseed=%u\ndaily=%d\n",
        s->jantama, s->pity, s->exchange_pulls, s->total_pulls,
        s->pickup_id, (unsigned long long)s->owned[0],
        (unsigned long long)s->owned[1],
        (unsigned long long)s->owned[2], s->voice_owned,
        s->equip[0], s->equip[1], s->equip[2], s->equip[3],
        s->equip[4], s->equip[5], s->cpu_per_seat,
        s->cpu_seat[0], s->cpu_seat[1], s->cpu_seat[2],
        s->cpu_compensated, (unsigned)s->seed, s->daily);
    if (n < 0) return 0;
    if ((size_t)n >= cap) return (int)cap - 1;
    return n;
}

static int parse_ints(const char *p, int *out, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        char *end;
        long v = strtol(p, &end, 10);
        if (end == p) return 0;
        out[i] = (int)v;
        p = end;
        if (*p == ',') p++;
    }
    return 1;
}

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

void gacha_parse(GachaState *s, const char *text)
{
    const char *p;
    if (!s) return;
    gacha_init(s, 0x9E3779B9u);
    if (!text) return;
    s->cpu_compensated = 0; /* cpu_comp 行が無い旧保存は補填対象 */
    p = text;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        char line[160];
        if (len >= sizeof(line)) len = sizeof(line) - 1;
        memcpy(line, p, len);
        line[len] = '\0';
        if (!strncmp(line, "jantama=", 8))
            s->jantama = clampi(atoi(line + 8), 0, GACHA_JANTAMA_MAX);
        else if (!strncmp(line, "pity=", 5))
            s->pity = clampi(atoi(line + 5), 0, GACHA_PITY_LIMIT - 1);
        else if (!strncmp(line, "exchange=", 9))
            s->exchange_pulls = clampi(atoi(line + 9), 0, 1000000);
        else if (!strncmp(line, "total=", 6))
            s->total_pulls = clampi(atoi(line + 6), 0, 1000000);
        else if (!strncmp(line, "pickup=", 7)) {
            int v = atoi(line + 7);
            if (gacha_prize_active(v) &&
                g_gacha_prizes[v].rarity == GACHA_RARITY_UR)
                s->pickup_id = v;
        } else if (!strncmp(line, "owned3=", 7)) {
            s->owned[2] = strtoull(line + 7, NULL, 16);
        } else if (!strncmp(line, "owned2=", 7)) {
            s->owned[1] = strtoull(line + 7, NULL, 16);
        } else if (!strncmp(line, "owned=", 6)) {
            s->owned[0] = strtoull(line + 6, NULL, 16);
        } else if (!strncmp(line, "voice_owned=", 12))
            s->voice_owned = (atoi(line + 12) & 0x3FF) | 1;
        else if (!strncmp(line, "equip=", 6)) {
            int v[GACHA_KIND_COUNT], i;
            if (parse_ints(line + 6, v, GACHA_KIND_COUNT))
                for (i = 0; i < GACHA_KIND_COUNT; i++)
                    s->equip[i] = v[i] >= 0 && v[i] < GACHA_PRIZE_COUNT &&
                                  g_gacha_prizes[v[i]].kind == i
                                  ? v[i] : -1;
        } else if (!strncmp(line, "cpu_per_seat=", 13))
            s->cpu_per_seat = !!atoi(line + 13);
        else if (!strncmp(line, "cpu_seat=", 9)) {
            int v[3], i;
            if (parse_ints(line + 9, v, 3))
                for (i = 0; i < 3; i++)
                    s->cpu_seat[i] =
                        v[i] >= 0 && v[i] < GACHA_PRIZE_COUNT &&
                        g_gacha_prizes[v[i]].kind == GACHA_KIND_CPU
                        ? v[i] : -1;
        } else if (!strncmp(line, "cpu_comp=", 9))
            s->cpu_compensated = !!atoi(line + 9);
        else if (!strncmp(line, "seed=", 5)) {
            uint32_t v = (uint32_t)strtoul(line + 5, NULL, 10);
            if (v) s->seed = v;
        } else if (!strncmp(line, "daily=", 6))
            s->daily = clampi(atoi(line + 6), 0, 99999999);
        if (!eol) break;
        p = eol + 1;
    }
    /* CPU景品の削除補填: 所持していたCPU景品を重複変換レートで
     * 雀玉に換え、所持・装備・ピックアップから外す。一度だけ。 */
    if (!s->cpu_compensated) {
        int i, paid = 0;
        for (i = 0; i < GACHA_PRIZE_COUNT; i++) {
            if (g_gacha_prizes[i].kind != GACHA_KIND_CPU) continue;
            if (gacha_is_owned(s, i))
                paid += gacha_refund(g_gacha_prizes[i].rarity);
            s->owned[i >> 6] &= ~(1ULL << (i & 63));
        }
        s->cpu_comp_paid = gacha_add(s, paid);
        s->cpu_compensated = 1;
        s->equip[GACHA_KIND_CPU] = -1;
        s->cpu_per_seat = 0;
        s->cpu_seat[0] = s->cpu_seat[1] = s->cpu_seat[2] = -1;
        if (!gacha_prize_active(s->pickup_id)) s->pickup_id = 0;
    }
    /* 未所持の装備は既定へ戻す (壊れた保存への防御) */
    {
        int i;
        for (i = 0; i < GACHA_KIND_COUNT; i++)
            if (s->equip[i] >= 0 && !gacha_is_owned(s, s->equip[i]))
                s->equip[i] = -1;
        for (i = 0; i < 3; i++)
            if (s->cpu_seat[i] >= 0 &&
                !gacha_is_owned(s, s->cpu_seat[i]))
                s->cpu_seat[i] = -1;
    }
}

/* ---------- CPU性格 ---------- */

static int g_persona_ids[4] = { -1, -1, -1, -1 };

void gacha_set_cpu_personas(const int prize_ids[4])
{
    int i;
    (void)prize_ids; /* CPU景品は廃止。性格は常に既定50 */
    for (i = 0; i < 4; i++) g_persona_ids[i] = -1;
}

void gacha_cpu_persona(int player, int *attack, int *defense,
                       int *read, int *naki)
{
    const GachaPrize *p = NULL;
    if (player >= 0 && player < 4 && g_persona_ids[player] >= 0)
        p = &g_gacha_prizes[g_persona_ids[player]];
    if (attack) *attack = p ? p->attack : 50;
    if (defense) *defense = p ? p->defense : 50;
    if (read) *read = p ? p->read : 50;
    if (naki) *naki = p ? p->naki : 50;
}
