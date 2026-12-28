/*
 * main.c - 3DS麻雀 (libctru + citro2d)
 *
 * 選択フロー (v1.14): 初回注意書き -> 人数選択 -> モード選択
 * (◀▶ページ送り) -> ルール設定 (プリセット標準/硬派/インフレ/カスタム)
 * -> 対局 -> 結果。歯車は共通設定 (アシスト等)、SELECT は自己更新。
 * 実働モードは2人「1色の試練」と1人「何切る」「待ち牌あて」「点数
 * シミュレーション」で、他は準備中表示。
 * 対局進行は core/game.c (MjGame)、役・点数は core/mahjong.c に任せる。
 * プレイヤーは下画面タッチで捨て牌を選ぶ (十字キー+A でも可)。
 *
 * 操作:
 *   人数選択: 上下で選択, A で決定, X で設定, Y で前回再開,
 *             L で点数計算, R でリプレイ・牌譜検討,
 *             SELECT で更新確認, START で終了
 *   モード選択: 上下で選択, L/R・左右でページ送り, A で決定, B で戻る
 *   ルール設定: 上下で項目, 左右/A で値変更, START で対局開始, B で戻る
 *   対局: タッチで牌をタップ (選択 -> もう一度タップで捨てる)
 *         十字キー左右で選択, A で捨てる, X でツモ, Y でリーチ
 *         ロン可能時: A/X か RON ボタンでロン, B か PASS ボタンで見逃し
 *         START で人数選択へ戻る
 *   ローカル役一覧: 既存56種+自作役+「＋ 自作役を作る」行。
 *         絞り込みチップ (すべて/使用中/1〜2翻/3翻以上/役満/
 *         点数計算のみ/自作)、AでON/OFF、自作役の行でXで編集。
 *   自作役編集: 名前 (ソフトウェアキーボード、最大10文字)、
 *         翻数 (-12..12・役満x1..x4)、条件最大4つ (種類一覧+
 *         ◀▶でパラメータ、Yで項目切替、Xで条件削除)、
 *         START/保存ボタンで保存、Bで戻る。
 *   結果 (v1.16): 和了演出 (スタンプ->役名->カウントアップ、
 *   フォント (v1.17): 見出し・役名・スタンプは筆文字 Yuji Syuku、
 *         本文・数値・小さい文字は明朝 Shippori Mincho。
 *         任意ボタンでスキップ) の後に手牌・役一覧・点数移動を表示。
 *         A で次局へ, B で終了 (人数選択へ)
 *   点数シミュレーション (v1.15): 人数選択の点数計算ボタン/L、
 *         または1人モードから。牌パレットで手牌・副露・暗槓・
 *         和了牌・ドラ表示・裏ドラ表示を組み、条件を指定すると
 *         役・翻・符・点数を通常/青天井で並べて表示する。
 *         L/R で組み立て/条件ページ切替、B で戻る、Y で1枚戻す
 */
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include <math.h>
#include <sys/stat.h>
#include <dirent.h>

#include "mahjong.h"
#include "assist.h"
#include "game.h"
#include "simscore.h"
#include "custom_yaku.h"
#include "nanikiru.h"
#include "machiate.h"
#include "solo.h"
#include "ho17.h"
#include "replay.h"
#include "multi.h"
#include "updater.h"
#include "feedback.h"
#include "bgm.h"
#include "se.h"
#include "voice.h"
#include "gacha.h"
#include "yakuman_fx.h"
#include "update_game.h"

/* 境界漏れ硬化 (v1.18.2): count 類は容量で丸めてからループ・添字に使う */
static int clamp_count(int v, int cap)
{
    if (v < 0) return 0;
    return v > cap ? cap : v;
}

/* ---------- 色 ---------- */
#define COL_BG_TOP     C2D_Color32(0x14, 0x37, 0x27, 0xFF)  /* 深いフェルト (v1.26.2: グラデーションを弱く) */
#define COL_BG_BOT     C2D_Color32(0x0F, 0x2D, 0x20, 0xFF)
#define COL_PANEL      C2D_Color32(0x10, 0x1A, 0x15, 0xFF)
#define COL_WHITE      C2D_Color32(0xF2, 0xEA, 0xD8, 0xFF)  /* 生成り */
#define COL_BLACK      C2D_Color32(0x18, 0x18, 0x18, 0xFF)
#define COL_TILE_FACE  C2D_Color32(0xF8, 0xF4, 0xE8, 0xFF)
#define COL_TILE_EDGE  C2D_Color32(0x60, 0x58, 0x48, 0xFF)
#define COL_TILE_BACK  C2D_Color32(0xD8, 0x6A, 0x20, 0xFF)
#define COL_TILE_SEL   C2D_Color32(0xE8, 0xC8, 0x7A, 0xFF)
#define COL_BTN        C2D_Color32(0x2E, 0x7C, 0xB0, 0xFF)
#define COL_BTN_OFF    C2D_Color32(0x55, 0x5F, 0x5A, 0xFF)
#define COL_BTN_RON    C2D_Color32(0xC0, 0x30, 0x28, 0xFF)
#define COL_ACCENT     C2D_Color32(0xE8, 0xC8, 0x7A, 0xFF)  /* 真鍮色 */
#define COL_MAN        C2D_Color32(0x8B, 0x1A, 0x1A, 0xFF)
#define COL_PIN        C2D_Color32(0x1A, 0x3F, 0x8B, 0xFF)
#define COL_SOU        C2D_Color32(0x1E, 0x6B, 0x30, 0xFF)
#define COL_GREEN_TILE C2D_Color32(0x00, 0x96, 0x3C, 0xFF)

/* ---------- 雀玉ガチャ (v1.28.0) ---------- */
static GachaState g_gacha;
static int g_gacha_ready = 0;    /* gacha.txt 読み込み済みか */
static int g_frame_counter = 0;  /* 虹色装備などのアニメーション用 */
static char g_gacha_msg[96] = ""; /* ホーム/ガチャ画面の一時表示 */
static void gacha_save_file(void);
static void gacha_apply_equip(void);
static const GachaPrize *gacha_equip_prize(int kind)
{
    int id;
    if (!g_gacha_ready) return NULL;
    id = g_gacha.equip[kind];
    if (id < 0 || id >= GACHA_PRIZE_COUNT) return NULL;
    return &g_gacha_prizes[id];
}
static u32 gacha_rgb_color(uint32_t rgb)
{
    return C2D_Color32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF,
                       rgb & 0xFF, 0xFF);
}
/* 虹色 (白磁・虹箔 / 虹彩): 位置と時間で色相を回す */
static u32 gacha_rainbow_color(float x, float y)
{
    static const uint8_t cols[6][3] = {
        { 0xFF, 0x9A, 0x9A }, { 0xFF, 0xD0, 0x8A },
        { 0xF0, 0xF0, 0x9A }, { 0x9A, 0xE8, 0xB0 },
        { 0x9A, 0xC8, 0xFF }, { 0xD8, 0x9A, 0xFF }
    };
    int idx = ((int)(x + y) / 24 + g_frame_counter / 10) % 6;
    if (idx < 0) idx += 6;
    return C2D_Color32(cols[idx][0], cols[idx][1], cols[idx][2], 0xFF);
}
static const char *gacha_title_name(void)
{
    const GachaPrize *t = gacha_equip_prize(GACHA_KIND_TITLE);
    return t ? t->name : "";
}

/* ---------- レイアウト (下画面 手牌) ---------- */
/*
 * ツモ牌は理牌済み13枚の右に、空き1マスを挟んで置く。
 * 14枚＋空き1マス＝15マスを下画面320pxへ収める最大幅は21px
 * (15*21 = 315px、牌間隙間なし、左右余白は計5px)。
 * 判定は牌画像の矩形そのもの (隣の牌と辺を共有する)。
 */
/* 牌画像 (FluffyStuff 合成 42x56、比率3:4) の比率そのまま */
#define TILE_IMG_W 42.0f
#define TILE_IMG_H 56.0f
#define HAND_TILE_W 21
#define HAND_TILE_H 28          /* 21 * 4/3 = 28 */
#define HAND_TILE_GAP 0
#define HAND_Y 208
#define HAND_LIFT 8             /* 選択牌の浮き上がり量 */
/*
 * 上画面: 中央正方形 + 上下の河。縦240pxの配分は隙間なしで
 * 裏向き12 + 河3列58 + 正方形92 + 河3列58 + メッセージ帯20 = 240。
 * 河牌14.5px幅 (高さ19.3、3列で58) が、正方形92px
 * (= 河6枚分の幅 6*15.5-1) と両立する最大値。
 */
#define RIVER_TILE_W 14.25f
#define RIVER_TILE_H (RIVER_TILE_W * TILE_IMG_H / TILE_IMG_W)  /* 19 */
#define RIVER_PITCH 15.5f
#define RIVER_ROW_PITCH 19.5f  /* 行間0.5px、3行で中央/メッセージ帯にぴったり */
#define CENTER_SIZE 92.0f
#define CENTER_X ((400.0f - CENTER_SIZE) / 2.0f)
#define CENTER_Y 70.0f
#define RIVER_X ((400.0f - (5 * RIVER_PITCH + RIVER_TILE_W)) / 2.0f)

static C3D_RenderTarget *g_top, *g_bottom;
static C2D_TextBuf g_textbuf;
/* 使用中のフォントと、その出どころ (ホーム画面の診断表示用)。
 * v1.17 から2系統を使い分ける:
 *   見出し用 g_font_head = 筆文字 Yuji Syuku (romfs:/font-head.bcfnt)
 *     見出し・役名・ロン/ツモスタンプ等の大きめ文字専用。
 *     小サイズでは潰れるため本文・数値・小さい文字には使わない。
 *   本文用 g_font_body = 明朝 Shippori Mincho (romfs:/font-body.bcfnt)
 *     本文・数値・小さい文字はこちら。
 * どちらも全表示文字列を収録し、片方に無い字 (本文の「＞」、見出しの
 * 「秭」等) はもう片方のグリフで補って生成してある (build_fonts.sh)。
 * ライセンスは romfs:/OFL-1.1.txt (SIL Open Font License 1.1)。
 * 優先順: 同梱フォント → システムフォント → 既定フォント。
 * v1.1 のシステムフォント方式 (C2D_FontLoadSystem) は実機で日本語が
 * 表示されなかったため、v1.2 からはアプリにフォントを持たせる方式を本命にした。
 * 片方だけ読めた場合はもう片方も同じフォントで代用し、どちらも
 * 読めなければ両方 NULL のままで既定フォント描画にフォールバックする
 * (英数字のみになるが起動だけはできる)。 */
static C2D_Font g_font_body = NULL;
static C2D_Font g_font_head = NULL;
/* 自作役の名前専用。任意の漢字はサブセットに無いためシステム
 * フォントで描く。v1.1 で「表示されなかった」のは当時の
 * C2D_TextFontParse 成功判定が逆だった真因 (上のコメント) の
 * 可能性が高く、名前だけに限って試す。読めなければ本文フォント
 * に落ちる。差し替えは custom_name_font() の1か所で済む。 */
static C2D_Font g_font_system = NULL;
static C2D_SpriteSheet g_tiles = NULL;  /* romfs:/tiles.t3x (FluffyStuff 30種+裏) */
static C2D_SpriteSheet g_buttons = NULL; /* romfs:/buttons.t3x (Neonボタン11枚) */
static const char *g_font_source = "DEFAULT";

/* 全テキストはこの2関数を通る。フォントがあれば C2D_TextFontParse、
 * なければ従来の C2D_TextParse でパースする。
 * 注意 (v1.3 で修正した真因): C2D_TextParse / C2D_TextFontParse の戻り値は
 * 成功時に「処理が止まった位置へのポインタ」(通常は末尾の '\0') で、
 * 失敗時のみ NULL。v1.1〜v1.2 は成功判定を逆に書いていたため、
 * 全テキストが描画されずに戻っていた (citro2d 1.7.0 の c2d/text.h 参照)。 */
static const char *text_parse_f(C2D_Font font, C2D_Text *t, const char *buf)
{
    if (font) return C2D_TextFontParse(t, font, g_textbuf, buf);
    return C2D_TextParse(t, g_textbuf, buf);
}
static const char *text_parse(C2D_Text *t, const char *buf)
{
    return text_parse_f(g_font_body, t, buf);
}

static void draw_text_f(C2D_Font font, float x, float y, float scale,
                        u32 color, const char *fmt, va_list ap)
{
    char buf[256];
    C2D_Text t;
    vsnprintf(buf, sizeof(buf), fmt, ap);
    if (text_parse_f(font, &t, buf) == NULL) return;
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor, x, y, 0.5f, scale, scale, color);
}
/* 本文・数値 (明朝) */
static void __attribute__((format(printf, 5, 6))) draw_text(float x, float y, float scale, u32 color, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    draw_text_f(g_font_body, x, y, scale, color, fmt, ap);
    va_end(ap);
}
/* 見出し・役名・スタンプ (筆文字)。小さい文字には使わない */
static void __attribute__((format(printf, 5, 6))) draw_head(float x, float y, float scale, u32 color, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    draw_text_f(g_font_head, x, y, scale, color, fmt, ap);
    va_end(ap);
}

static void draw_text_center_f(C2D_Font font, float cx, float y, float scale,
                               u32 color, const char *fmt, va_list ap)
{
    char buf[256];
    C2D_Text t;
    float w = 0, h = 0;
    vsnprintf(buf, sizeof(buf), fmt, ap);
    if (text_parse_f(font, &t, buf) == NULL) return;
    C2D_TextOptimize(&t);
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    C2D_DrawText(&t, C2D_WithColor, cx - w / 2.0f, y, 0.5f, scale, scale, color);
}
static void __attribute__((format(printf, 5, 6))) draw_text_center(float cx, float y, float scale, u32 color, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    draw_text_center_f(g_font_body, cx, y, scale, color, fmt, ap);
    va_end(ap);
}
static void __attribute__((format(printf, 5, 6))) draw_head_center(float cx, float y, float scale, u32 color, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    draw_text_center_f(g_font_head, cx, y, scale, color, fmt, ap);
    va_end(ap);
}
/* 中央寄せで、実測した文字高を使って cy に縦中央揃えする。 */
static void __attribute__((format(printf, 5, 6))) draw_text_center_vcenter(float cx, float cy, float scale,
                                     u32 color, const char *fmt, ...)
{
    char buf[256];
    C2D_Text t;
    float w = 0, h = 0;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (text_parse(&t, buf) == NULL) return;
    C2D_TextOptimize(&t);
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    C2D_DrawText(&t, C2D_WithColor, cx - w / 2.0f, cy - h / 2.0f, 0.5f,
                 scale, scale, color);
}

/* 左寄せで、実測した文字高を使って cy に縦中央揃えする。
 * 行の高さが通常と違う一覧でも文字が箱からはみ出さない。 */
static void __attribute__((format(printf, 5, 6))) draw_text_vcenter(float x, float cy, float scale, u32 color,
                              const char *fmt, ...)
{
    char buf[256];
    C2D_Text t;
    float w = 0, h = 0;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (text_parse(&t, buf) == NULL) return;
    C2D_TextOptimize(&t);
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    C2D_DrawText(&t, C2D_WithColor, x, cy - h / 2.0f, 0.5f,
                 scale, scale, color);
}


/*
 * 漆黒プレート (Neonボタンの世界観に寄せた共通UI部品)。
 * 影 + 金縁 + 縦グラデーション3帯 + 上端ハイライト + 内側細線 +
 * 四隅の金L字。selected 時は金縁を明るくし左に青緑のアクセント帯。
 * 設定画面・アシストパネル・補助ボタンで共通に使う。
 */
#define COL_PLATE_BORDER     C2D_Color32(0xC9, 0xA4, 0x5C, 0xFF)
#define COL_PLATE_BORDER_SEL C2D_Color32(0xE8, 0xC8, 0x7A, 0xFF)
#define COL_PLATE_TOP        C2D_Color32(0x26, 0x34, 0x2C, 0xFF)
#define COL_PLATE_MID        C2D_Color32(0x10, 0x1A, 0x15, 0xFF)
#define COL_PLATE_BOT        C2D_Color32(0x0A, 0x12, 0x0E, 0xFF)
#define COL_PLATE_TEAL       C2D_Color32(0xE8, 0xC8, 0x7A, 0xFF)  /* 旧青緑アクセントは真鍮へ統一 */
#define COL_PLATE_TEAL_DIM   C2D_Color32(0x4A, 0x3E, 0x22, 0xFF)
#define COL_PLATE_GOLD_DIM   C2D_Color32(0x6B, 0x55, 0x24, 0xFF)

/* 角丸矩形 (矩形+四隅の円)。プレートとスライダーで使う */
static void draw_rounded(float x, float y, float w, float h, float r, u32 col)
{
    if (r > w / 2.0f) r = w / 2.0f;
    if (r > h / 2.0f) r = h / 2.0f;
    if (r < 0) r = 0;
    C2D_DrawRectSolid(x + r, y, 0.5f, w - 2 * r, h, col);
    C2D_DrawRectSolid(x, y + r, 0.5f, w, h - 2 * r, col);
    C2D_DrawCircleSolid(x + r, y + r, 0.5f, r, col);
    C2D_DrawCircleSolid(x + w - r, y + r, 0.5f, r, col);
    C2D_DrawCircleSolid(x + r, y + h - r, 0.5f, r, col);
    C2D_DrawCircleSolid(x + w - r, y + h - r, 0.5f, r, col);
}

/*
 * 背景 (デザインv2): 深いフェルトの縦グラデーション + 上部の
 * 温かい光 + 下部のビネット + 真鍮の細枠。全画面共通。
 * w は 400 (上) か 320 (下)。
 */
static void draw_background_frame(float w, int frame)
{
    int i;
    /* グラデーションは色差を小さくし、4px刻みで補間して
       帯の境目が目立たないようにする (v1.26.2 本人指示)。 */
    {
        /* 装備中の卓背景で色を替える (既定は深緑フェルト) */
        const GachaPrize *felt = gacha_equip_prize(GACHA_KIND_FELT);
        int tr = felt ? (int)((felt->rgb >> 16) & 0xFF) : 0x14;
        int tg = felt ? (int)((felt->rgb >> 8) & 0xFF) : 0x37;
        int tb = felt ? (int)(felt->rgb & 0xFF) : 0x27;
        int br = tr * 3 / 4, bg = tg * 3 / 4, bb = tb * 3 / 4;
        if (!felt) { br = 0x0F; bg = 0x2D; bb = 0x20; }
    for (i = 0; i < 60; i++) {
        float t = i / 59.0f;
        int r = (int)(tr + (br - tr) * t + 0.5f);
        int g = (int)(tg + (bg - tg) * t + 0.5f);
        int b = (int)(tb + (bb - tb) * t + 0.5f);
        C2D_DrawRectSolid(0, i * 4.0f, 0.5f, w, 4.0f,
                          C2D_Color32(r, g, b, 0xFF));
    }
    }
    /* 星空の卓は星を散らす */
    if (g_gacha_ready && g_gacha.equip[GACHA_KIND_FELT] == 5) {
        int k;
        for (k = 0; k < 70; k++) {
            float sx = (float)((k * 73 + 31) % 400) * (w / 400.0f);
            float sy = (float)((k * 47 + 13) % 236);
            int tw = (k + g_frame_counter / 20) % 3;
            C2D_DrawRectSolid(sx, sy, 0.5f, tw == 0 ? 2.0f : 1.0f,
                              1.0f,
                              C2D_Color32(0xFF, 0xFF, 0xE8,
                                          tw == 0 ? 0xC0 : 0x70));
        }
    }
    /* 上部の光 (真鍮色を薄く重ねた同心円) */
    C2D_DrawCircleSolid(w / 2.0f, -70.0f, 0.5f, 190.0f,
                        C2D_Color32(0xE8, 0xC8, 0x7A, 0x08));
    C2D_DrawCircleSolid(w / 2.0f, -70.0f, 0.5f, 130.0f,
                        C2D_Color32(0xE8, 0xC8, 0x7A, 0x08));
    /* 織り目: 疎な点描 (重くならない密度) */
    {
        float x, y;
        for (y = 10.0f; y < 240.0f; y += 18.0f)
            for (x = ((int)(y / 18.0f) % 2) ? 9.0f : 18.0f; x < w; x += 18.0f)
                C2D_DrawRectSolid(x, y, 0.5f, 2.0f, 1.0f,
                                  C2D_Color32(0xFF, 0xFF, 0xFF, 0x06));
    }
    /* 真鍮の細枠 (対局画面は牌が枠を跨ぐため描かない) */
    if (frame) {
        u32 frame = C2D_Color32(0xC9, 0xA4, 0x5C, 0x66);
        C2D_DrawRectSolid(6, 6, 0.5f, w - 12, 1, frame);
        C2D_DrawRectSolid(6, 233, 0.5f, w - 12, 1, frame);
        C2D_DrawRectSolid(6, 6, 0.5f, 1, 228, frame);
        C2D_DrawRectSolid(w - 7, 6, 0.5f, 1, 228, frame);
    }
}

static void draw_background(float w) { draw_background_frame(w, 1); }

static void draw_plate(float x, float y, float w, float h, int selected)
{
    u32 border = selected ? COL_PLATE_BORDER_SEL : COL_PLATE_BORDER;
    float r = h < 28.0f ? 6.0f : 9.0f;
    float band = (h - 2) / 3.0f;
    /* 柔らかい影 */
    draw_rounded(x + 2, y + 3, w, h, r,
                 C2D_Color32(0x00, 0x00, 0x00, 0x78));
    /* 真鍮の縁 */
    draw_rounded(x, y, w, h, r, border);
    /* 漆黒の地 (縦グラデーション3帯、角丸の内側) */
    if (selected) {
        draw_rounded(x + 1, y + 1, w - 2, h - 2, r - 1,
                     C2D_Color32(0x4A, 0x3E, 0x22, 0xFF));
        draw_rounded(x + 1, y + 1 + band, w - 2, h - 2 - band, r - 1,
                     C2D_Color32(0x22, 0x24, 0x18, 0xFF));
    } else {
        draw_rounded(x + 1, y + 1, w - 2, h - 2, r - 1, COL_PLATE_TOP);
        draw_rounded(x + 1, y + 1 + band, w - 2, h - 2 - band, r - 1,
                     COL_PLATE_MID);
        draw_rounded(x + 1, y + 1 + band * 2, w - 2, h - 2 - band * 2,
                     r - 1, COL_PLATE_BOT);
    }
    /* 上端ハイライト */
    C2D_DrawRectSolid(x + r, y + 2, 0.5f, w - 2 * r, 1,
                      C2D_Color32(0xFF, 0xF0, 0xC8, selected ? 0xB4 : 0x5A));
    /* 選択時は左に朱の印 */
    if (selected && h >= 18.0f)
        draw_rounded(x + 2, y + 6, 4, h - 12, 2,
                     C2D_Color32(0xC7, 0x3E, 0x2E, 0xFF));
}

/* 結果画面のボタン用プレート: 装備中のボタン色を重ねる */
static void draw_skin_plate(float x, float y, float w, float h,
                            int selected)
{
    const GachaPrize *bp;
    draw_plate(x, y, w, h, selected);
    bp = gacha_equip_prize(GACHA_KIND_BUTTON);
    if (bp) {
        u32 col = g_gacha.equip[GACHA_KIND_BUTTON] == 2
            ? gacha_rainbow_color(x, y) : gacha_rgb_color(bp->rgb);
        /* 色だけ半透明で重ね、文字はこの後で描く */
        draw_rounded(x + 2, y + 2, w - 4, h - 4, 7.0f,
                     (col & 0x00FFFFFFu) | 0x59000000u);
    }
}

/*
 * 歯車アイコン (図形描画。絵文字・テクスチャは使わない)。
 * 8枚の歯 (放射状の四角形) + 本体円 + 中央の穴 + 青緑の中心点。
 * 漆黒プレートの上に金色で描く。判定はアイコンを載せた
 * プレート矩形そのもの (呼び出し側)。
 */
static void draw_gear(float cx, float cy, float r)
{
    int i;
    /* 歯: 放射方向に伸びる四角形 (三角形2枚) を8方向へ */
    for (i = 0; i < 8; i++) {
        float a = i * 0.7853982f;   /* 45度ずつ */
        float ux = cosf(a), uy = sinf(a);       /* 放射方向 */
        float vx = -uy, vy = ux;                /* 接線方向 */
        float r0 = r * 0.58f, r1 = r * 1.02f, hw = r * 0.21f;
        float x0 = cx + ux * r0 - vx * hw, y0 = cy + uy * r0 - vy * hw;
        float x1 = cx + ux * r0 + vx * hw, y1 = cy + uy * r0 + vy * hw;
        float x2 = cx + ux * r1 + vx * hw, y2 = cy + uy * r1 + vy * hw;
        float x3 = cx + ux * r1 - vx * hw, y3 = cy + uy * r1 - vy * hw;
        C2D_DrawTriangle(x0, y0, COL_PLATE_BORDER_SEL,
                         x1, y1, COL_PLATE_BORDER_SEL,
                         x2, y2, COL_PLATE_BORDER_SEL, 0.5f);
        C2D_DrawTriangle(x0, y0, COL_PLATE_BORDER_SEL,
                         x2, y2, COL_PLATE_BORDER_SEL,
                         x3, y3, COL_PLATE_BORDER_SEL, 0.5f);
    }
    C2D_DrawCircleSolid(cx, cy, 0.5f, r * 0.72f, COL_PLATE_BORDER_SEL);
    C2D_DrawCircleSolid(cx, cy, 0.5f, r * 0.58f,
                        C2D_Color32(0xC8, 0xA4, 0x44, 0xFF));
    /* 中央の穴 (プレート地色) と中心点 */
    C2D_DrawCircleSolid(cx, cy, 0.5f, r * 0.33f, COL_PLATE_MID);
    C2D_DrawCircleSolid(cx, cy, 0.5f, r * 0.13f, COL_PLATE_TEAL);
}

/* 幅 max_w に収まるよう縮小して描く (狙いやすい役の行など) */
static void draw_text_fit_f(C2D_Font font, float x, float y, float max_w,
                            float scale, u32 color, const char *str)
{
    C2D_Text t;
    float w = 0, h = 0;
    if (text_parse_f(font, &t, str) == NULL) return;
    C2D_TextOptimize(&t);
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    if (w > max_w && w > 0) scale *= max_w / w;
    C2D_DrawText(&t, C2D_WithColor, x, y, 0.5f, scale, scale, color);
}
static void draw_text_fit(float x, float y, float max_w, float scale,
                          u32 color, const char *str)
{
    draw_text_fit_f(g_font_body, x, y, max_w, scale, color, str);
}
/* 役名など見出し用 (筆文字) の fit 版 */
static void draw_head_fit(float x, float y, float max_w, float scale,
                          u32 color, const char *str)
{
    draw_text_fit_f(g_font_head, x, y, max_w, scale, color, str);
}
/* 本文フォントでの描画幅 (重なり判定用) */
static float text_width(float scale, const char *str)
{
    C2D_Text t;
    float w = 0, h = 0;
    if (text_parse(&t, str) == NULL) return 0;
    C2D_TextOptimize(&t);
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    return w;
}

/* 実測幅で末尾を "..." に省略して描く。バージョン一覧のように
 * 外部データ (versions.json の note) が長くても、行やタグへ
 * はみ出さないための描画。省略結果はキャッシュし、毎フレーム
 * 全文字を測り直さない。 */
static void draw_text_ellipsis_fit(float x, float y, float max_w,
                                   float scale, u32 color, const char *str)
{
    static struct {
        char src[256];
        char out[256];
        float max_w;
        float scale;
    } cache[8];
    static int cache_next = 0;
    int i;
    if (!str) return;
    if (max_w <= 0) return;
    for (i = 0; i < 8; i++) {
        if (cache[i].src[0] && strcmp(cache[i].src, str) == 0 &&
            cache[i].max_w == max_w && cache[i].scale == scale) {
            draw_text(x, y, scale, color, "%s", cache[i].out);
            return;
        }
    }
    {
        char out[256];
        if (text_width(scale, str) <= max_w) {
            snprintf(out, sizeof(out), "%s", str);
        } else {
            int pos = 0, len = (int)strlen(str), best = 0;
            while (pos < len) {
                unsigned char c = (unsigned char)str[pos];
                int cl = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2
                       : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
                char tmp[256];
                int tl = pos + cl;
                if (tl + 4 >= (int)sizeof(tmp)) break;
                memcpy(tmp, str, (size_t)tl);
                memcpy(tmp + tl, "...", 4);
                if (text_width(scale, tmp) > max_w) break;
                best = tl;
                pos += cl;
            }
            if (best <= 0) {
                snprintf(out, sizeof(out), "...");
                if (text_width(scale, out) > max_w) out[0] = '\0';
            } else {
                memcpy(out, str, (size_t)best);
                memcpy(out + best, "...", 4);
            }
        }
        i = cache_next;
        cache_next = (cache_next + 1) & 7;
        snprintf(cache[i].src, sizeof(cache[i].src), "%s", str);
        snprintf(cache[i].out, sizeof(cache[i].out), "%s", out);
        cache[i].max_w = max_w;
        cache[i].scale = scale;
        draw_text(x, y, scale, color, "%s", out);
    }
}

/* 自作役名の描画 (システムフォント優先)。名前を出す場所は
 * すべてここを通すこと。 */
static C2D_Font custom_name_font(void)
{
    return g_font_system ? g_font_system : g_font_body;
}
/* ユーザー入力文 (任意の漢字を含む) の中央寄せ描画。
 * サブセットに無い漢字でも出るようシステムフォント優先。 */
static void __attribute__((format(printf, 5, 6)))
draw_user_text_center(float cx, float y, float scale, u32 color,
                      const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    draw_text_center_f(custom_name_font(), cx, y, scale, color, fmt, ap);
    va_end(ap);
}
static void draw_custom_name_fit(float x, float y, float max_w, float scale,
                                 u32 color, const char *name)
{
    draw_text_fit_f(custom_name_font(), x, y, max_w, scale, color, name);
}
static float custom_name_width(float scale, const char *name)
{
    C2D_Text t;
    float w = 0, h = 0;
    if (text_parse_f(custom_name_font(), &t, name) == NULL) return 0;
    C2D_TextOptimize(&t);
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    return w;
}

static const char *suit_kanji(MjSuit s)
{
    switch (s) {
        case MJ_SUIT_MAN: return "萬";
        case MJ_SUIT_PIN: return "筒";
        default:          return "索";
    }
}

/* 字牌の漢字 (rank 9..15 = 東南西北白發中) */
static const char *honor_kanji(int rank)
{
    static const char *const names[7] = {
        "東", "南", "西", "北", "白", "發", "中"
    };
    if (rank < 9 || rank > 15) return "";
    return names[rank - 9];
}

/* 牌名を buf へ書く。数牌は「5索」、字牌は「東」だけ。 */
static const char *tile_label(char *buf, size_t cap, int rank, MjSuit suit)
{
    if (rank >= 9) snprintf(buf, cap, "%s", honor_kanji(rank));
    else snprintf(buf, cap, "%d%s", rank + 1, suit_kanji(suit));
    return buf;
}

/* 牌名 (静的バッファ。1回の表示で1つだけ使うこと) */
static const char *tile_name(int rank, MjSuit suit)
{
    static char buf[16];
    return tile_label(buf, sizeof(buf), rank, suit);
}

static const char *suit_name_jp(MjSuit s)
{
    switch (s) {
        case MJ_SUIT_MAN: return "萬子";
        case MJ_SUIT_PIN: return "筒子";
        default:          return "索子";
    }
}

static u32 suit_color(MjSuit s)
{
    switch (s) {
        case MJ_SUIT_MAN: return COL_MAN;
        case MJ_SUIT_PIN: return COL_PIN;
        default:          return COL_SOU;
    }
}

/* 索子の緑牌 (1-based で 2,3,4,6,8) かどうか */
static int is_green_rank(MjSuit s, int rank0)
{
    if (s != MJ_SUIT_SOU) return 0;
    return rank0 == 1 || rank0 == 2 || rank0 == 3 || rank0 == 5 || rank0 == 7;
}

/* 牌を描く (旧・文字描画)。テクスチャが読めない時のフォールバック。
 * 選択表示に枠は使わない (牌画像自体に枠があるため)。 */
static void draw_tile_fallback(float x, float y, float w, float h, int rank0,
                               MjSuit suit, int face_up)
{
    u32 edge = COL_TILE_EDGE;
    C2D_DrawRectSolid(x - 1, y - 1, 0.5f, w + 2, h + 2, edge);
    if (!face_up) {
        C2D_DrawRectSolid(x, y, 0.5f, w, h, COL_TILE_BACK);
        C2D_DrawRectSolid(x + 3, y + 3, 0.5f, w - 6, h - 6,
                          C2D_Color32(0xB8, 0x52, 0x18, 0xFF));
        return;
    }
    C2D_DrawRectSolid(x, y, 0.5f, w, h, COL_TILE_FACE);
    {
        u32 num_col = is_green_rank(suit, rank0) ? COL_GREEN_TILE : COL_BLACK;
        float dscale = (h >= 50) ? 0.85f : 0.55f;
        float kscale = (h >= 50) ? 0.55f : 0.38f;
        if (rank0 >= 9) {
            draw_text_center(x + w / 2.0f, y + h * 0.28f, dscale,
                             COL_BLACK, "%s", honor_kanji(rank0));
        } else {
            draw_text_center(x + w / 2.0f, y + 2, dscale, num_col,
                             "%d", rank0 + 1);
            draw_text_center(x + w / 2.0f, y + h * 0.52f, kscale,
                             suit_color(suit), "%s", suit_kanji(suit));
        }
        /* 下端に色帯 */
        C2D_DrawRectSolid(x + 2, y + h - 5, 0.5f, w - 4, 3,
                          is_green_rank(suit, rank0) ? COL_GREEN_TILE
                                                      : suit_color(suit));
    }
}


/*
 * 牌テクスチャを描く。画像 (42x56) の外側デザインも含めてそのまま使い、
 * こちらの枠・余白は足さない。描画矩形 = 画像矩形 (w x w*4/3)。
 * angle はラジアン (対面は M_PI)。tint_color/tint_blend で明るくする
 * (選択・直近マーカー用。枠は描かない)。
 * シート未読込時は文字描画フォールバックに落ちる。
 */
static int g_next_tile_red = 0; /* 次に描く牌が赤5なら事前に立てる */

/* ドラ光らせ (v1.28.16、モックv1の弱め: 金の縁+少し明るく、静止)。
 * 実際のドラ牌 (表示牌の次牌、カンドラ分も) と赤ドラが、手牌・
 * ツモ牌・河・副露・結果画面で光る。裏ドラは見えないので光らせ
 * ない。ドラ表示牌そのものは g_next_tile_no_glow で外す (赤い
 * 表示牌や、たまたまドラと一致する表示牌を光らせないため)。
 * 対象は描画前に main ループで g_ui に応じて積み、対局系画面
 * 以外では空にする。選択中の浮き上がりとは重ならないよう縁だけ。 */
static int g_dora_glow_active = 0;
static unsigned char g_dora_glow_tile[34];
static int g_next_tile_no_glow = 0; /* 次に描く牌を光らせない */
static void dora_glow_clear(void)
{
    g_dora_glow_active = 0;
    memset(g_dora_glow_tile, 0, sizeof(g_dora_glow_tile));
}
static void dora_glow_add_tile(int tile)
{
    if (tile < 0 || tile >= 34) return;
    g_dora_glow_active = 1;
    g_dora_glow_tile[tile] = 1;
}
/* 表示牌 (34種) から実際のドラ牌を積む */
static void dora_glow_add_indicator(int ind)
{
    if (ind < 0 || ind >= 34) return;
    if (ind < 27) dora_glow_add_tile(ind / 9 * 9 + (ind % 9 + 1) % 9);
    else if (ind < 31) dora_glow_add_tile(27 + (ind - 27 + 1) % 4);
    else dora_glow_add_tile(31 + (ind - 31 + 1) % 3);
}
static int dora_glow_is_tile(int tile, int red, int face_up)
{
    int no_glow = g_next_tile_no_glow;
    g_next_tile_no_glow = 0;
    if (!g_dora_glow_active || no_glow || !face_up) return 0;
    if (red) return 1; /* 赤ドラも同じ光り方 */
    return tile >= 0 && tile < 34 && g_dora_glow_tile[tile];
}
static void draw_dora_glow_edge(float cx, float cy, float w, float h,
                                float angle)
{
    static const float sx[4] = { -1, 1, 1, -1 };
    static const float sy[4] = { -1, -1, 1, 1 };
    float hw = w / 2.0f + 0.5f, hh = h / 2.0f + 0.5f;
    float c = cosf(angle), sn = sinf(angle);
    float px[4], py[4];
    int i;
    for (i = 0; i < 4; i++) {
        px[i] = cx + sx[i] * hw * c - sy[i] * hh * sn;
        py[i] = cy + sx[i] * hw * sn + sy[i] * hh * c;
    }
    for (i = 0; i < 4; i++)
        C2D_DrawLine(px[i], py[i], COL_ACCENT,
                     px[(i + 1) % 4], py[(i + 1) % 4], COL_ACCENT,
                     2.0f, 0.5f);
}

static void draw_tile_tex(float x, float y, float w, int rank0, MjSuit suit,
                          int face_up, float angle,
                          u32 tint_color, float tint_blend)
{
    float h = w * TILE_IMG_H / TILE_IMG_W;
    int red = g_next_tile_red;
    int glow;
    g_next_tile_red = 0;
    glow = dora_glow_is_tile(
        rank0 < 9 ? (int)suit * 9 + rank0 : 27 + (rank0 - 9),
        red, face_up && rank0 >= 0 && rank0 < MJ_RANKS);
    /* 範囲外の rank/suit は裏面として描く (シート外添字を渡さない) */
    if (face_up && (rank0 < 0 || rank0 >= MJ_RANKS ||
                    (int)suit < 0 || (int)suit > 2))
        face_up = 0;
    if (glow)
        draw_dora_glow_edge(x + w / 2.0f, y + h / 2.0f, w, h, angle);
    if (!g_tiles) {
        draw_tile_fallback(x, y, w, h, rank0, suit, face_up);
        return;
    }
    {
        /* 赤5は各色 index 0 (m0/p0/s0)。字牌は z1..z7 = 31..37 */
        int idx = !face_up ? 30
                : rank0 >= 9 ? 31 + (rank0 - 9)
                : red ? (int)suit * 10
                : (int)suit * 10 + (rank0 + 1);
        if (idx < 0 || idx > 37) idx = 30;
        C2D_Image img = C2D_SpriteSheetGetImage(g_tiles, idx);
        C2D_ImageTint tint;
        float scale = w / TILE_IMG_W;
        /* 装備中の牌デザインで色味を替える (選択等のtintが優先)。
         * ドラは装備が無い時だけ少し明るくする (縁は別に描く) */
        if (tint_blend <= 0.0f) {
            const GachaPrize *tp = gacha_equip_prize(GACHA_KIND_TILE);
            if (!tp && glow) {
                tint_color = COL_ACCENT;
                tint_blend = 0.14f;
            } else if (tp) {
                tint_color = g_gacha.equip[GACHA_KIND_TILE] == 1
                    ? gacha_rainbow_color(x, y)
                    : gacha_rgb_color(tp->rgb);
                tint_blend = 0.32f;
            }
        }
        C2D_PlainImageTint(&tint, tint_color, tint_blend);
        C2D_DrawImageAtRotated(img, x + w / 2.0f, y + h / 2.0f, 0.5f,
                               angle, &tint, scale, scale);
    }
}


/* ---------- Neonボタン (画像ボタン) ---------- */
/* buttons.t3x の並び順 (gfx/build-buttons.sh と一致させること) */
enum {
    BTN_IMG_PON = 0, BTN_IMG_CHI, BTN_IMG_KAN, BTN_IMG_RON,
    BTN_IMG_TSUMO, BTN_IMG_RIICHI, BTN_IMG_SKIP,
    BTN_IMG_NAKI_OFF, BTN_IMG_NAKI_ON, BTN_IMG_AUTO_OFF, BTN_IMG_AUTO_ON,
    BTN_IMG_KITA
};
static const float btn_img_w[12] = { 84, 84, 84, 86, 86, 96, 96, 76, 76, 76, 76, 84 };
static const float btn_img_h[12] = { 42, 42, 42, 42, 42, 42, 42, 32, 32, 32, 32, 42 };

/* 画像ボタンを描く。判定矩形 = 画像矩形 (x,y,w*scale,h*scale)。
 * 無効時はグレーの tint でグレーアウト。シート未読込なら 0 を返す
 * (呼び出し側で従来のテキストボタンにフォールバック)。
 * bp は色替えに使うボタン景品 (NULL=既定色)。装備サンプルでは
 * 候補景品を渡し、実際の Neon ボタン画像へ tint して見せる。 */
static int draw_img_button_prize(float x, float y, int idx, int enabled,
                                 float scale, const GachaPrize *bp)
{
    C2D_Image img;
    C2D_ImageTint tint;
    if (!g_buttons) return 0;
    if (idx < 0 || idx >= 12) return 0;   /* シート外添字を渡さない */
    /* シートに無い画像は描かず、呼び出し側のテキストボタンへ落とす
     * (素材不足のシートでボタンが透明になるのを防ぐ) */
    if (idx >= (int)C2D_SpriteSheetCount(g_buttons)) return 0;
    img = C2D_SpriteSheetGetImage(g_buttons, idx);
    if (enabled) {
        if (bp)
            C2D_PlainImageTint(&tint,
                bp == &g_gacha_prizes[2]
                    ? gacha_rainbow_color(x, y)
                    : gacha_rgb_color(bp->rgb), 0.45f);
        else
            C2D_PlainImageTint(&tint,
                               C2D_Color32(0x40, 0x40, 0x40, 0xFF), 0.0f);
    } else {
        C2D_PlainImageTint(&tint, C2D_Color32(0x40, 0x40, 0x40, 0xFF),
                           0.65f);
    }
    C2D_DrawImageAt(img, x, y, 0.5f, &tint, scale, scale);
    return 1;
}

static int draw_img_button(float x, float y, int idx, int enabled, float scale)
{
    /* 装備中のボタン色で色味を替える */
    return draw_img_button_prize(x, y, idx, enabled, scale,
                                 gacha_equip_prize(GACHA_KIND_BUTTON));
}

/* ロン/鳴き判断のボタン列。描画とタッチ判定で同じ配置を使う。
 * 画像の自然幅の合計が下画面に収まらない時だけ一様に縮める。 */
typedef struct {
    int opt;            /* MJG_CALL_* / 100+chi_start / 0=見送る */
    int img;            /* BTN_IMG_* */
    const char *label;  /* フォールバック描画用 */
    char chi_digits[8]; /* チーが複数ある時のみ "456" 等 */
    float x, y, w, h;
} CallBtn;

static int build_call_buttons(MjGame *g, CallBtn *btns, int cap)
{
    int nb = 0, i;
    float total = 0, scale, x;
    if (!g || !btns || cap <= 0) return 0;
    if ((g->call_options & MJG_CALL_RON) && nb < cap) {
        btns[nb].opt = MJG_CALL_RON; btns[nb].img = BTN_IMG_RON;
        btns[nb].label = "ロン"; btns[nb].chi_digits[0] = '\0'; nb++;
    }
    if ((g->call_options & MJG_CALL_PON) && nb < cap) {
        btns[nb].opt = MJG_CALL_PON; btns[nb].img = BTN_IMG_PON;
        btns[nb].label = "ポン"; btns[nb].chi_digits[0] = '\0'; nb++;
    }
    if (g->call_options & MJG_CALL_CHI) {
        for (i = 0; i < clamp_count(g->chi_count, 3) && nb < cap; i++) {
            if (g->chi_starts[i] < 0 || g->chi_starts[i] > 6) continue;
            btns[nb].opt = 100 + g->chi_starts[i];
            btns[nb].img = BTN_IMG_CHI;
            btns[nb].label = "チー";
            if (clamp_count(g->chi_count, 3) > 1) {
                btns[nb].chi_digits[0] = '1' + g->chi_starts[i];
                btns[nb].chi_digits[1] = '2' + g->chi_starts[i];
                btns[nb].chi_digits[2] = '3' + g->chi_starts[i];
                btns[nb].chi_digits[3] = '\0';
            }
            else
                btns[nb].chi_digits[0] = '\0';
            nb++;
        }
    }
    if ((g->call_options & MJG_CALL_KAN) && nb < cap) {
        btns[nb].opt = MJG_CALL_KAN; btns[nb].img = BTN_IMG_KAN;
        btns[nb].label = "カン"; btns[nb].chi_digits[0] = '\0'; nb++;
    }
    if (nb < cap) {
        btns[nb].opt = 0; btns[nb].img = BTN_IMG_SKIP;
        btns[nb].label = "見送る"; btns[nb].chi_digits[0] = '\0'; nb++;
    }

    for (i = 0; i < nb; i++) {
        if (btns[i].img < 0 || btns[i].img >= 12) btns[i].img = BTN_IMG_SKIP;
        total += btn_img_w[btns[i].img];
    }
    if (nb > 0) total += 4.0f * (nb - 1);
    scale = total > 304.0f ? 304.0f / total : 1.0f;
    x = (320.0f - total * scale) / 2.0f;
    for (i = 0; i < nb; i++) {
        btns[i].w = btn_img_w[btns[i].img] * scale;
        btns[i].h = btn_img_h[btns[i].img] * scale;
        btns[i].x = x;
        btns[i].y = 8.0f + (42.0f - btns[i].h) / 2.0f;
        x += btns[i].w + 4.0f * scale;
    }
    return nb;
}

/* 手牌 counts を表示用リスト (rank の並び) に展開。戻り値は枚数。
 * cap を超える分は書かない (counts が壊れていてもあふれさせない)。 */
static int expand_hand(const int counts[MJ_RANKS], int *out, int cap)
{
    int n = 0, r, k;
    if (!counts || !out || cap <= 0) return 0;
    for (r = 0; r < MJ_RANKS; r++) {
        /* 同種5枚以上 (最大枚数指定) もそのまま展開する。
         * 4枚で丸めると手牌表示が欠けて選択もずれる */
        int c = clamp_count(counts[r], MJ_COPIES_MAX);
        for (k = 0; k < c && n < cap; k++)
            out[n++] = r;
    }
    return n;
}

/*
 * プレイヤーが今ツモった牌を、理牌済み手牌から分離して表示する局面か。
 * core ではツモ牌も hands[0] の counts に含まれているため、表示側で
 * 1枚だけ末尾へ移す。相手のターンやロン確認中は分離しない。
 */
static int player_drawn_separated(const MjGame *g, int n)
{
    return g->phase == MJG_PHASE_DISCARD && g->turn == 0 &&
           g->drawn_tile >= 0 && g->drawn_tile < MJ_RANKS &&
           g->meld_count[0] >= 0 && g->meld_count[0] <= 4 &&
           n == 14 - 3 * g->meld_count[0] &&
           g->hands[0][g->drawn_tile] > 0;
}

/*
 * プレイヤー手牌の表示順を作る。
 * 分離局面では理牌済み13枚＋ツモ牌1枚（末尾）になり、選択インデックスも
 * この並びに対応する。それ以外は従来どおり理牌順のみ。
 */
static int expand_player_hand(const MjGame *g, int *out, int cap)
{
    int n;
    if (!g) return 0;
    n = expand_hand(g->hands[0], out, cap);
    int i;

    if (!player_drawn_separated(g, n)) return n;

    /* 同種牌が複数あっても、ツモ牌として1枚だけ末尾へ移す。 */
    for (i = n - 1; i >= 0; i--) {
        if (out[i] == g->drawn_tile) break;
    }
    if (i < 0) return n; /* player_drawn_separated の確認済みなので通常到達しない */

    for (; i < n - 1; i++) out[i] = out[i + 1];
    out[n - 1] = g->drawn_tile;
    return n;
}

/*
 * 手牌 i 枚目の左端x座標。描画とタッチ判定で必ずこの関数を共有する。
 * 枠は理牌13＋空き1＋ツモ1の15枠固定で、x0は枚数・分離状態に
 * よらず固定する (中央寄せにするとツモ/捨牌のたびに全体がずれる)。
 * 理牌は枠0から左詰め、分離局面のツモ牌 (末尾) は枠14。
 * 空きマスを触ってもどの牌にも当たらない。
 */
#define HAND_SLOTS 15
static float hand_tile_x(int i, int n, int separated)
{
    /* 15枠x21px=315px。左右余白を2.5pxずつにして中央に置く */
    float x0 = (320.0f - HAND_SLOTS * HAND_TILE_W) / 2.0f;
    int slot = (separated && i == n - 1) ? HAND_SLOTS - 1 : i;
    return x0 + slot * (HAND_TILE_W + HAND_TILE_GAP);
}

/* ---------- ゲーム状態 ---------- */
typedef enum {
    UI_NOTICE = 0,  /* 初回注意書き */
    UI_PLAYERS,     /* 人数選択 (ホーム) */
    UI_MODES,       /* モード選択 (◀▶ページ送り) */
    UI_RULES,       /* ルール設定 */
    UI_LOCAL_RULES, /* ローカル役の個別設定 (ルール設定から開く) */
    UI_CUSTOM_EDIT, /* 自作役の編集 (ローカル役一覧から開く) */
    UI_GAME, UI_RESULT, UI_UPDATE, UI_SETTINGS, UI_SIM,
    UI_NANIKIRU, /* 何切る (1人モード) */
    UI_MACHIATE, /* 待ち牌あて (1人モード) */
    UI_HO17,    /* 17歩 (2人モード) */
    UI_SOLO,    /* 点数申告・危険牌あて・役あて (1人モード) */
    UI_HIDDEN,  /* 隠しメニュー */
    UI_REPLAY_LIST, /* リプレイ一覧 (ホーム右側ボタン/R) */
    UI_REPLAY_VIEW, /* 牌譜検討 (1手送り) */
    UI_MATCH_END, /* 終局 (順位・最終点・通算成績) */
    UI_MULTI, UI_MULTI_RESULT, UI_MULTI_END, /* 3人・4人通常対局 */
    UI_GACHA    /* 雀玉ガチャ (ホーム右側ボタン) */
} UiState;

static UiState g_ui = UI_PLAYERS;
static int g_suit_sel = 2;              /* 既定は索子 (ルール設定の使用色) */
static int g_notice_seen = 0;           /* 初回注意書きを表示済みか */
static int g_players_sel = 1;           /* 人数選択の選択行 0..3 (1人..4人) */
static int g_last_players = 0;          /* 前回遊んだ人数 (0=なし、前回再開用) */
static int g_mode_page = 0;             /* モード選択のページ */
static int g_mode_sel = 0;              /* モード選択の選択位置 (一覧内の通し番号) */
static int g_rules_sel = 0;             /* ルール設定の選択行 0..6 */
static int g_rules_page = 0;            /* ルール設定のページ (明示操作でのみ送る) */
static int g_rules_focus = 0;           /* 0..2=行 3=◀ 4=対局開始 5=▶ (ページ内ループ) */
static int g_rule_naki = MJG_NAKI_ARI;  /* 鳴き (対局ルール) */
static int g_rule_dora = 1;             /* ドラ表示 0/1/2 */
static int g_rule_shibari = MJG_SHIBARI_1HAN; /* 和了縛り (標準プリセット) */
static int g_rule_length = MJG_LENGTH_TONPU; /* 対局の長さ (既定は東風) */
static int g_rule_tobi_nashi = 0;       /* 飛びなし */
static int g_rule_dora_growth = 0;      /* ドラ増殖 */
static int g_rule_shugi = 0;            /* 祝儀 */
static int g_honors_mode = 0;           /* 1色の試練で使用色=字牌 */
static int g_copies_suit = 4;    /* 数牌の各種最大枚数 3..16 (既定4) */
static int g_copies_honors = 8;  /* 字牌の各種最大枚数 4..16 (既定8) */
static int g_cpu_level = MJG_CPU_NORMAL; /* CPUの強さ (MJG_CPU_*) */
static int g_replay_autosave = 1; /* リプレイ自動保存 */
static int g_assist_reason = 1;   /* アシスト理由 0=なし 1=簡易 2=詳しく */
/* ルール設定の表示順 (和了禁/入門/普通/上級/鬼) と MJG_CPU_* の対応。
 * 和了禁は入門より左 (弱い側) に置く (2026-12-27 本人指示) */
static const int g_cpu_level_by_sel[5] = {
    MJG_CPU_NO_TSUMO, MJG_CPU_BEGINNER, MJG_CPU_NORMAL,
    MJG_CPU_ADVANCED, MJG_CPU_ONI
};
static int cpu_level_sel(void)
{
    int i;
    for (i = 0; i < 5; i++)
        if (g_cpu_level_by_sel[i] == g_cpu_level) return i;
    return 2; /* 普通 */
}
static const char *cpu_level_name(int level)
{
    switch (level) {
    case MJG_CPU_BEGINNER: return "入門";
    case MJG_CPU_ADVANCED: return "上級";
    case MJG_CPU_ONI: return "鬼";
    case MJG_CPU_NO_TSUMO: return "和了しない";
    default: return "普通";
    }
}
static MjLocalMask g_local_yaku_mask = 0; /* 使用するローカル役56種 (役ごとにON/OFF) */
static int g_local_sel = 0;             /* ローカル役一覧の選択 (0..55=既存、
                                         * 56..=自作、末尾=「作る」行) */
/* 自作役 (core/custom_yaku)。対局・シミュレーションへはこの配列の
 * ポインタと件数をそのまま渡すので、寿命は静的確保で保証する。 */
static CustomYaku g_custom_yaku[CUSTOM_YAKU_MAX];
static int g_custom_count = 0;
static int g_custom_gen = 0;  /* 変更世代 (シミュレーション結果キャッシュ用) */
static char g_local_msg[96] = "";  /* 一覧上画面に出す一時メッセージ */
static int custom_yaku_save_file(const CustomYaku *arr, int count);
static void custom_yaku_load_file(void);
static void enter_custom_editor(int idx);  /* idx=-1 は新規 */
static void update_custom_editor(u32 down, int touch_down, int tx, int ty);
static void draw_custom_editor_top(void);
static void draw_custom_editor_bottom(void);
static void draw_sim_tile(float x, float y, float w, int tile, int red,
                          int dim, int highlight, int face_up);
static const char *yaku_name(unsigned bit);
static MjGame g_game;
static int g_dealer = 0;                /* 初局はプレイヤーが親 */
static unsigned g_seed_counter = 1;
static int g_selected = -1;             /* 下画面で選択中の手牌インデックス */
static int g_cpu_timer = 0;
static int g_result_timer = 0;
static int g_fx_frame = 0;      /* 結果演出のアニメーション用フレーム (常に進む) */
static int g_fx_yaku_frame = 0; /* 役表示・読み上げ進行用フレーム (読み上げ中は止まる) */
static int g_fx_total = 0;      /* 結果演出の総フレーム */
static int g_fx_yaku_n = 0;     /* 役一覧の行数 (演出の時間配分用) */
static int g_fx_count_start = -1; /* 3/4人結果用: カウント開始の上書き */
static void enter_result(void);
static int g_match_wins[2] = {0, 0};    /* 通算成績: 和了回数 */
static int g_match_rounds = 0;          /* 通算成績: 局数 */
static MjPoints g_match_best_points;    /* 通算成績: 最高打点 */
static int g_result_counted = 0;        /* この結果を成績へ反映済みか */
static int g_last_phase = -1;
static int g_last_turn = -1;
static char g_msg[128] = "";
static int g_naki_nashi = 0;    /* 鳴きなしトグル */
static int g_auto_win = 0;      /* 自動和了トグル */
static int g_aotenjou = 0;      /* 青天井トグル (満貫打ち切りなし) */
static int g_bgm_on = 1;        /* 旧ON/OFF (音量0と等価、互換用) */
static int g_se_on = 1;
static int g_bgm_volume = 100;  /* BGM音量 0..100 (v1.25、既定は従来の聞こえ方) */
static int g_se_volume = 100;   /* 効果音音量 0..100 */
static int g_aka_count = 1;     /* 赤ドラ枚数 0〜4 (対局ルール、既定1枚) */
static int g_voice_on = 1;      /* 役読み上げ ON/OFF (既定ON) */
static int g_voice_id = 0;      /* 使用中ボイス 0..VOICE_COUNT-1 */
static int g_voice_owned = 1; /* 所持マスク (デフォルトのみ所持。他はガチャ景品) */
static void __attribute__((format(printf, 1, 2))) set_msg(const char *fmt, ...);
/* 効果音は設定OFFなら鳴らさない。素材が無いビルドでも無音で通る */
static void play_se(SeId id) { if (g_se_volume > 0) se_play(id); }
static void play_se_delayed(SeId id, int frames)
{
    if (g_se_volume > 0) se_play_delayed(id, frames);
}
/* 1人モード練習の判定音 (2026-12-27 本人指示でピンポン/ブブーに
 * 差し替え)。素材は OtoLogic「クイズ ピンポン05/ブザー05」
 * (CC BY 4.0、クレジットはゲーム内クレジットとREADMEに明記)。
 * 合成はしない。判定値は全練習共通 (0=不正解, 1=惜しい, 2=正解)。
 * 正解=ピンポン連打、惜しい=ピンポン1回、不正解=ブッ・ブー。 */
static void play_practice_grade_se(int grade)
{
    if (grade >= 2)
        play_se(SE_QUIZ_CORRECT);
    else if (grade == 1)
        play_se(SE_QUIZ_CLOSE);
    else
        play_se(SE_QUIZ_WRONG);
}
/* 役一覧の1行を読み上げる。ドラ類のまとめ行 ("ドラ 2・裏ドラ 1" 等) は
 * 種類別に分けず、合わせた数だけを "ドラ、3" と読む ("枚" は付けない)。
 * 自作役など対応クリップが無い名前は無音。 */
/* CPUごとの声: 自分 (actor 0) は装備ボイス、CPUは席ごとに違う声を
 * 割り当てる。自分の声と重ならない順に、つくよみちゃん・ずんだもん・
 * 四国めたん・春日部つむぎ…の順で配る。
 * 2人対局のCPUは actor 1、観戦の自分側CPUは actor 2 として扱う。 */
static int actor_voice_id(int actor)
{
    static const int pool[10] = { 9, 6, 7, 8, 2, 4, 5, 1, 3, 0 };
    int i, n = 0;
    if (actor <= 0) return g_voice_id;
    for (i = 0; i < 10; i++) {
        if (pool[i] == g_voice_id) continue;
        n++;
        if (n == actor) return pool[i];
    }
    return g_voice_id;
}
static void play_voice_row_actor(int actor, const char *name)
{
    const char *q;
    int total = 0, has_digit = 0;
    if (!g_voice_on || g_se_volume <= 0 || !name) return;
    if ((!strstr(name, "ドラ") && !strstr(name, "北抜き")) ||
        !strpbrk(name, "0123456789")) {
        voice_play_name(actor_voice_id(actor), name);
        return;
    }
    for (q = name; *q; q++) {
        if (*q >= '0' && *q <= '9') {
            int n = 0;
            has_digit = 1;
            while (*q >= '0' && *q <= '9')
                n = n * 10 + (*q++ - '0');
            total += n;
            q--; /* for の q++ と相殺 */
        }
    }
    if (!has_digit || total <= 0) return;
    if (total > 40) total = 40;
    {
        char buf[16];
        voice_play_name(actor_voice_id(actor), "ドラ");
        snprintf(buf, sizeof(buf), "数%d", total);
        voice_play_name(actor_voice_id(actor), buf);
    }
}
/* 鳴き・リーチ・北抜きの読み上げ (actor 0=自分、1..=CPU席) */
static void play_call_voice(int actor, const char *name)
{
    if (!g_voice_on || g_se_volume <= 0) return;
    voice_play_name(actor_voice_id(actor), name);
}
static MjAssistMode g_assist_mode = MJ_ASSIST_STANDARD; /* アシスト設定 */

/* 何切る (1人モード)。問題は core/nanikiru.c の生成方式で
 * 大量に作る (固定リストではない)。 */
typedef enum {
    NANI_DIFF = 0,  /* 難易度選択 */
    NANI_QUESTION,  /* 出題 */
    NANI_EXPLAIN,   /* 解説 */
    NANI_ALL,       /* 全ての切りを見る */
    NANI_RESULT     /* 10問終了後の結果 */
} NaniPhase;
static int g_nani_phase = NANI_DIFF;
static int g_nani_diff_sel = MJ_NANIKIRU_NORMAL; /* 難易度 (保存する) */
static int g_nani_sanma = 0;    /* 旧三麻版の記録互換用 (常に0) */
static int g_nani_best_score[2][3] = {{0, 0, 0}, {0, 0, 0}};
static int g_nani_best_correct[2][3] = {{0, 0, 0}, {0, 0, 0}};
static MjNanikiruQuestion g_nani_q;
static MjNanikiruRng g_nani_rng;
static int g_nani_rng_ready = 0;
static int g_nani_q_index = 0;      /* 0..9 */
static int g_nani_score = 0;
static int g_nani_correct_n = 0, g_nani_close_n = 0, g_nani_wrong_n = 0;
static int g_nani_selected = 13;    /* 選択中の表示インデックス 0..13 */
static int g_nani_hint = 0;         /* ヒント使用済み */
static int g_nani_answer_rank = -1;
static int g_nani_grade = MJ_NANIKIRU_WRONG;
static int g_nani_points = 0;
static int g_nani_new_record = 0;
static char g_nani_aim[160] = "";   /* 上級解説の狙える役 (解答時に作る) */
/* 直近に出した問題の署名。生成候補は大量にあるので、
 * 同じ問題が続けて出ないよう直近40問と照合して引き直す。 */
typedef struct {
    int counts[MJ_NANIKIRU_TILES];
    int dora_indicator, aka_tile, mode, kita_count;
} NaniSignature;
static NaniSignature g_nani_recent[40];
static int g_nani_recent_n = 0;
static int g_nani_recent_pos = 0;

/* 待ち牌あて (1人モード)。問題は core/machiate.c の生成方式で
 * 大量に作る。最高記録は手牌タイプ×難易度の6通りを
 * 何切るとは別キーで保存する。 */
typedef enum {
    MACHI_SELECT = 0,  /* 手牌タイプ・難易度選択 */
    MACHI_QUESTION,    /* 出題 */
    MACHI_EXPLAIN,     /* 解説 */
    MACHI_RESULT       /* 10問終了後の結果 */
} MachiPhase;
static int g_machi_phase = MACHI_SELECT;
static int g_machi_type_sel = MJ_MACHIATE_YONMA; /* 手牌タイプ (保存する) */
static int g_machi_diff_sel = MJ_MACHIATE_NORMAL; /* 難易度 (保存する) */
static int g_machi_best_score[2][3] = {{0, 0, 0}, {0, 0, 0}};
static int g_machi_best_correct[2][3] = {{0, 0, 0}, {0, 0, 0}};
static MjMachiateQuestion g_machi_q;
static MjMachiateRng g_machi_rng;
static int g_machi_rng_ready = 0;
static int g_machi_q_index = 0;      /* 0..9 */
static int g_machi_score = 0;
static int g_machi_correct_n = 0, g_machi_close_n = 0, g_machi_wrong_n = 0;
static uint64_t g_machi_answer_mask = 0;  /* 選択中の待ち牌 */
static int g_machi_hint = 0;         /* ヒント使用済み */
static int g_machi_grade = MJ_MACHIATE_WRONG;
static int g_machi_points = 0;
static int g_machi_miss = 0, g_machi_extra = 0;
static int g_machi_new_record = 0;
static int g_machi_cursor_row = 0, g_machi_cursor_col = 0;
/* 直近に出した問題の署名 (何切ると同じく直近40問と照合する) */
typedef struct {
    int counts[MJ_TILES34];
    MjMachiateMeld melds[MJ_MACHIATE_MAX_MELDS];
    int meld_count, type, kita_count;
} MachiSignature;
static MachiSignature g_machi_recent[40];
static int g_machi_recent_n = 0;
static int g_machi_recent_pos = 0;

/* 点数申告・危険牌あて・役あて (1人モード)。問題は core/solo.c。 */
typedef enum {
    SOLO_DIFF = 0, SOLO_QUESTION, SOLO_EXPLAIN, SOLO_RESULT
} SoloPhase;
static int g_solo_kind = MJ_SOLO_SCORE;
static int g_solo_phase = SOLO_DIFF;
static int g_solo_diff_sel[3] = { 1, 1, 1 };
static int g_solo_best_score[3][3] = {{0,0,0},{0,0,0},{0,0,0}};
static int g_solo_best_correct[3][3] = {{0,0,0},{0,0,0},{0,0,0}};
static MjSoloRng g_solo_rng;
static int g_solo_rng_ready = 0;
static MjSoloScoreQuestion g_solo_score_q;
static MjSoloDangerQuestion g_solo_danger_q;
static MjSoloYakuQuestion g_solo_yaku_q;
static int g_solo_q_index = 0;
static int g_solo_score = 0;
static int g_solo_correct_n = 0, g_solo_close_n = 0, g_solo_wrong_n = 0;
static int g_solo_selected = 0;      /* 選択中の候補 */
static uint32_t g_solo_answer_mask = 0; /* 役あての選択 */
static int g_solo_hint = 0;
static int g_solo_grade = MJ_SOLO_WRONG;
static int g_solo_points = 0;
static int g_solo_new_record = 0;
static void enter_solo(int kind);

/* 隠しメニューまわり (入口の案内は出さない) */
static int g_bias[5] = { 0, 0, 0, 0, 0 }; /* 手・CPU・ドラ・赤・ツモ */
static int g_hidden_page = 0;  /* 0=一覧 1=設定 2=サウンド 3=図鑑 4=統計 5=クレジット */
static int g_hidden_sel = 0;
static int g_hidden_zukan_page = 0;
static int g_debug_overlay = 0;

/* デバッグ表示の本体情報。サービス呼び出しは1秒に1回だけ行い、
 * 文字列にキャッシュする。取得できない項目は -- と出す。
 * cfg:u / ptm:u / mcu::HWC は rsf の ServiceAccessControl に
 * 既に入っている。 */
static char g_dbg_model[64] = "MODEL --";
static char g_dbg_fw[80] = "FW --";
static char g_dbg_bat[80] = "BAT --";
static char g_dbg_misc[80] = "WIFI --";
static int g_dbg_svc_tried = 0;
static int g_dbg_cfgu_ok = 0, g_dbg_ptmu_ok = 0, g_dbg_mcu_ok = 0;

static void debug_refresh_system(void)
{
    static const char *const models[6] = {
        "Old3DS(CTR)", "Old3DSXL(SPR)", "New3DS(KTR)",
        "Old2DS(FTR)", "New3DSXL(RED)", "New2DSXL(JAN)"
    };
    static const char *const regions[7] = {
        "JPN", "USA", "EUR", "AUS", "CHN", "KOR", "TWN"
    };
    static const char *const langs[12] = {
        "JP", "EN", "FR", "DE", "IT", "ES",
        "ZH", "KO", "NL", "PT", "RU", "TW"
    };
    char sysver[32] = "--";
    u32 firm, kern;
    if (!g_dbg_svc_tried) {
        g_dbg_svc_tried = 1;
        g_dbg_cfgu_ok = R_SUCCEEDED(cfguInit());
        g_dbg_ptmu_ok = R_SUCCEEDED(ptmuInit());
        g_dbg_mcu_ok = R_SUCCEEDED(mcuHwcInit());
    }
    if (g_dbg_cfgu_ok) {
        u8 model = 0xFF, region = 0xFF, lang = 0xFF;
        CFGU_GetSystemModel(&model);
        CFGU_SecureInfoGetRegion(&region);
        CFGU_GetSystemLanguage(&lang);
        snprintf(g_dbg_model, sizeof(g_dbg_model),
                 "MODEL %s REG %s LANG %s",
                 model < 6 ? models[model] : "--",
                 region < 7 ? regions[region] : "--",
                 lang < 12 ? langs[lang] : "--");
    }
    osGetSystemVersionDataString(NULL, NULL, sysver, sizeof(sysver));
    firm = osGetFirmVersion();
    kern = osGetKernelVersion();
    snprintf(g_dbg_fw, sizeof(g_dbg_fw),
             "FW %s FIRM %lu.%lu.%lu KERN %lu.%lu.%lu", sysver,
             (unsigned long)GET_VERSION_MAJOR(firm),
             (unsigned long)GET_VERSION_MINOR(firm),
             (unsigned long)GET_VERSION_REVISION(firm),
             (unsigned long)GET_VERSION_MAJOR(kern),
             (unsigned long)GET_VERSION_MINOR(kern),
             (unsigned long)GET_VERSION_REVISION(kern));
    {
        int pct = -1, level = -1, charging = -1, adapter = -1;
        int volt_mv = -1;
        char pct_s[12], lv_s[12], volt_s[16];
        if (g_dbg_mcu_ok) {
            u8 v = 0;
            if (R_SUCCEEDED(MCUHWC_GetBatteryLevel(&v))) pct = v;
            if (R_SUCCEEDED(MCUHWC_GetBatteryVoltage(&v)))
                volt_mv = (int)v * 20; /* 20mV刻み */
        }
        if (g_dbg_ptmu_ok) {
            u8 v = 0;
            bool b = false;
            if (R_SUCCEEDED(PTMU_GetBatteryLevel(&v))) level = v;
            if (R_SUCCEEDED(PTMU_GetBatteryChargeState(&v)))
                charging = v;
            if (R_SUCCEEDED(PTMU_GetAdapterState(&b))) adapter = b;
        }
        if (pct >= 0) snprintf(pct_s, sizeof(pct_s), "%d%%", pct);
        else snprintf(pct_s, sizeof(pct_s), "--%%");
        if (level >= 0) snprintf(lv_s, sizeof(lv_s), "LV%d/5", level);
        else snprintf(lv_s, sizeof(lv_s), "LV--/5");
        if (volt_mv >= 0)
            snprintf(volt_s, sizeof(volt_s), "%d.%02dV",
                     volt_mv / 1000, (volt_mv % 1000) / 10);
        else snprintf(volt_s, sizeof(volt_s), "--V");
        snprintf(g_dbg_bat, sizeof(g_dbg_bat), "BAT %s %s %s %s %s",
                 pct_s, lv_s,
                 charging > 0 ? "CHG" : charging == 0 ? "DIS" : "CHG--",
                 adapter > 0 ? "AC" : adapter == 0 ? "NOAC" : "AC--",
                 volt_s);
    }
    snprintf(g_dbg_misc, sizeof(g_dbg_misc),
             "WIFI %d/3 3D %d%% MEMFREE %luKB",
             (int)osGetWifiStrength(),
             (int)(osGet3DSliderState() * 100.0f + 0.5f),
             (unsigned long)(osGetMemRegionFree(MEMREGION_APPLICATION)
                             / 1024));
}
static int g_watch = 0;        /* CPU観戦中 */
static int g_bgm_override = -1;
static int g_konami_pos = 0;
static void apply_bias(void)
{
    mjg_set_deal_bias(g_bias[0], g_bias[1], g_bias[2], g_bias[3],
                      g_bias[4]);
    mjm_set_deal_bias(g_bias[0], g_bias[1], g_bias[2], g_bias[3],
                      g_bias[4]);
}

/* 17歩 (2人モード)。進行は core/ho17.c。 */
static Ho17 g_ho17;
static int g_ho17_cursor = 0;       /* 構築グリッド/候補の選択位置 */
static int g_ho17_sel_cand = -1;    /* 捨て合い: 選択中の候補 */
static int g_ho17_cpu_timer = 0;
static int g_ho17_first = 0;        /* 先手 (もう1局で交替) */
static int g_ho17_score_diff = 0;   /* 通算点差 (+がプレイヤー優勢) */
static int g_ho17_scored = 0;       /* この局を点差に反映済みか */
static void enter_ho17(void);
/* 読み込み中表示: 重い構築計算の前に画面を出してから実行する。
 * 1=配牌+おすすめ 2=開始(CPU構築) 3=おすすめ再計算 */
static int g_ho17_loading = 0;
static int g_ho17_load_frame = 0;
static int g_ho17_load_done = 0, g_ho17_load_total = 24;
static void start_multi_game(void);
static void multi_next_round(void);
static void update_multi(u32 down, int touch_down, int tx, int ty);
static void draw_multi_top(void);
static void draw_multi_bottom(void);
static void draw_multi_result_top(void);
static void draw_multi_result_bottom(void);
static void draw_multi_end_top(void);
static void draw_multi_end_bottom(void);
static int g_rules_players = 2;
static int g_rule_kita = 1;

/* 設定の保存 (SD)。次回起動でもアシスト/トグルを保持する。 */
#define SETTINGS_DIR  "sdmc:/3ds/mahjong-3ds"
#define SETTINGS_PATH "sdmc:/3ds/mahjong-3ds/settings.txt"

static void settings_save(void)
{
    FILE *f;
    mkdir("sdmc:/3ds", 0777);
    mkdir(SETTINGS_DIR, 0777);
    f = fopen(SETTINGS_PATH, "w");
    if (!f) return;
    fprintf(f, "assist_mode=%d\n", (int)g_assist_mode);
    fprintf(f, "naki_nashi=%d\n", g_naki_nashi);
    fprintf(f, "auto_win=%d\n", g_auto_win);
    fprintf(f, "aotenjou=%d\n", g_aotenjou);
    fprintf(f, "aka_count=%d\n", g_aka_count);
    fprintf(f, "bgm_on=%d\n", g_bgm_volume > 0);
    fprintf(f, "se_on=%d\n", g_se_volume > 0);
    fprintf(f, "bgm_volume=%d\n", g_bgm_volume);
    fprintf(f, "se_volume=%d\n", g_se_volume);
    fprintf(f, "voice_on=%d\n", g_voice_on);
    fprintf(f, "voice_id=%d\n", g_voice_id);
    fprintf(f, "voice_owned=%d\n", g_voice_owned);
    fprintf(f, "notice_seen=%d\n", g_notice_seen);
    fprintf(f, "last_players=%d\n", g_last_players);
    fprintf(f, "suit=%d\n", g_suit_sel);
    fprintf(f, "rule_naki=%d\n", g_rule_naki);
    fprintf(f, "rule_dora=%d\n", g_rule_dora);
    fprintf(f, "rule_shibari=%d\n", g_rule_shibari);
    fprintf(f, "rule_length=%d\n", g_rule_length);
    fprintf(f, "rule_tobi_nashi=%d\n", g_rule_tobi_nashi);
    fprintf(f, "rule_dora_growth=%d\n", g_rule_dora_growth);
    fprintf(f, "rule_shugi=%d\n", g_rule_shugi);
    fprintf(f, "honors_mode=%d\n", g_honors_mode);
    fprintf(f, "copies_suit=%d\n", g_copies_suit);
    fprintf(f, "copies_honors=%d\n", g_copies_honors);
    fprintf(f, "cpu_level=%d\n", g_cpu_level);
    fprintf(f, "replay_autosave=%d\n", g_replay_autosave);
    fprintf(f, "assist_reason=%d\n", g_assist_reason);
    fprintf(f, "rule_kita=%d\n", g_rule_kita);
    fprintf(f, "local_yaku_mask=%llu\n",
            (unsigned long long)g_local_yaku_mask);
    fprintf(f, "nanikiru_diff=%d\n", g_nani_diff_sel);
    fprintf(f, "machiate_type=%d\n", g_machi_type_sel);
    {
        int i;
        for (i = 0; i < 3; i++)
            fprintf(f, "solo_diff%d=%d\n", i, g_solo_diff_sel[i]);
        for (i = 0; i < 9; i++) {
            fprintf(f, "solo_best_score%d=%d\n", i,
                    g_solo_best_score[i / 3][i % 3]);
            fprintf(f, "solo_best_correct%d=%d\n", i,
                    g_solo_best_correct[i / 3][i % 3]);
        }
        fprintf(f, "opt_a=%d\n", g_bias[0]);
        fprintf(f, "opt_b=%d\n", g_bias[1]);
        fprintf(f, "opt_c=%d\n", g_bias[2]);
        fprintf(f, "opt_d=%d\n", g_bias[3]);
        fprintf(f, "opt_e=%d\n", g_bias[4]);
        fprintf(f, "opt_f=%d\n", g_debug_overlay);
    }
    fprintf(f, "machiate_diff=%d\n", g_machi_diff_sel);
    {
        int i;
        for (i = 0; i < 6; i++) {
            fprintf(f, "machiate_best_score%d=%d\n", i,
                    g_machi_best_score[i / 3][i % 3]);
            fprintf(f, "machiate_best_correct%d=%d\n", i,
                    g_machi_best_correct[i / 3][i % 3]);
        }
    }
    {
        int i;
        for (i = 0; i < 3; i++) {
            fprintf(f, "nanikiru_best_score%d=%d\n", i,
                    g_nani_best_score[0][i]);
            fprintf(f, "nanikiru_best_correct%d=%d\n", i,
                    g_nani_best_correct[0][i]);
            fprintf(f, "nanikiru_sanma_best_score%d=%d\n", i,
                    g_nani_best_score[1][i]);
            fprintf(f, "nanikiru_sanma_best_correct%d=%d\n", i,
                    g_nani_best_correct[1][i]);
        }
    }
    fclose(f);
}

/* "key=数値" を読む。桁数が多い値は %d の桁あふれ (未定義動作) を
 * 避けるため、蓄積前に上限で弾く。設定値は小さい整数だけ。 */
static int settings_parse_int(const char *line, const char *key, int *out)
{
    size_t klen = strlen(key);
    const char *p;
    int sign = 1, digits = 0;
    long v = 0;
    if (strncmp(line, key, klen) != 0 || line[klen] != '=') return 0;
    p = line + klen + 1;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '-' || *p == '+') {
        if (*p == '-') sign = -1;
        p++;
    }
    for (; *p >= '0' && *p <= '9'; p++) {
        digits++;
        if (digits > 6) return 0;   /* 設定値としてあり得ない桁数 */
        v = v * 10 + (*p - '0');
    }
    if (digits == 0) return 0;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != '\0') return 0;
    *out = (int)(sign * v);
    return 1;
}

/* "key=符号なし64bit整数" を読む (local_yaku_mask 用)。
 * 旧形式 (14種時代の小さい値) もそのまま読める。負値は0として扱い、
 * 64bitを超える桁は壊れた設定として弾く。 */
static int settings_parse_u64(const char *line, const char *key,
                              unsigned long long *out)
{
    size_t klen = strlen(key);
    const char *p;
    int neg = 0, digits = 0;
    unsigned long long v = 0;
    if (strncmp(line, key, klen) != 0 || line[klen] != '=') return 0;
    p = line + klen + 1;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '-' || *p == '+') {
        neg = (*p == '-');
        p++;
    }
    for (; *p >= '0' && *p <= '9'; p++) {
        int d = *p - '0';
        digits++;
        if (v > (~0ULL - (unsigned long long)d) / 10ULL) return 0;
        v = v * 10ULL + (unsigned long long)d;
    }
    if (digits == 0) return 0;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != '\0') return 0;
    *out = neg ? 0ULL : v;
    return 1;
}

static void settings_load(void)
{
    FILE *f = fopen(SETTINGS_PATH, "r");
    char line[64];
    int local_mask_seen = 0;
    int bgm_volume_seen = 0, se_volume_seen = 0;
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        int v;
        unsigned long long uv;
        if (settings_parse_int(line, "assist_mode", &v))
            g_assist_mode = v == MJ_ASSIST_HIGH ? MJ_ASSIST_HIGH
                                                : MJ_ASSIST_STANDARD;
        else if (settings_parse_int(line, "naki_nashi", &v))
            g_naki_nashi = !!v;
        else if (settings_parse_int(line, "auto_win", &v))
            g_auto_win = !!v;
        else if (settings_parse_int(line, "aotenjou", &v))
            g_aotenjou = !!v;
        else if (settings_parse_int(line, "aka_count", &v))
            g_aka_count = v < 0 ? 0 : (v > MJG_MAX_AKA ? MJG_MAX_AKA : v);
        else if (settings_parse_int(line, "bgm_volume", &v)) {
            g_bgm_volume = v < 0 ? 0 : (v > 100 ? 100 : v);
            bgm_volume_seen = 1;
        }
        else if (settings_parse_int(line, "se_volume", &v)) {
            g_se_volume = v < 0 ? 0 : (v > 100 ? 100 : v);
            se_volume_seen = 1;
        }
        else if (settings_parse_int(line, "voice_on", &v))
            g_voice_on = !!v;
        else if (settings_parse_int(line, "voice_id", &v))
            g_voice_id = v < 0 ? 0 : (v >= VOICE_COUNT ? VOICE_COUNT - 1 : v);
        else if (settings_parse_int(line, "voice_owned", &v)) {
            /* v1.27.8までは全所持で保存されていたため、その値は
             * デフォルトのみ所持へ戻す (他はガチャ景品) */
            g_voice_owned = (v == 63) ? 1
                          : (v & ((1 << VOICE_COUNT) - 1)) | 1;
        }
        else if (settings_parse_int(line, "bgm_on", &v)) {
            g_bgm_on = !!v;
            if (!bgm_volume_seen && !v) g_bgm_volume = 0;
        }
        else if (settings_parse_int(line, "se_on", &v)) {
            g_se_on = !!v;
            if (!se_volume_seen && !v) g_se_volume = 0;
        }
        else if (settings_parse_int(line, "notice_seen", &v))
            g_notice_seen = !!v;
        else if (settings_parse_int(line, "last_players", &v))
            g_last_players = (v >= 1 && v <= 4) ? v : 0;
        else if (settings_parse_int(line, "suit", &v))
            g_suit_sel = (v >= 0 && v <= 2) ? v : 2;
        else if (settings_parse_int(line, "rule_naki", &v))
            g_rule_naki = (v >= MJG_NAKI_ARI && v <= MJG_NAKI_NASHI)
                        ? v : MJG_NAKI_ARI;
        else if (settings_parse_int(line, "rule_dora", &v))
            g_rule_dora = v < 0 ? 0 : (v > 2 ? 2 : v);
        else if (settings_parse_int(line, "rule_shibari", &v))
            g_rule_shibari = (v >= MJG_SHIBARI_NONE &&
                              v <= MJG_SHIBARI_YAKUMAN)
                           ? v : MJG_SHIBARI_1HAN;
        else if (settings_parse_int(line, "rule_length", &v))
            g_rule_length = (v >= MJG_LENGTH_ONE &&
                             v <= MJG_LENGTH_ENDLESS)
                          ? v : MJG_LENGTH_TONPU;
        else if (settings_parse_int(line, "rule_tobi_nashi", &v))
            g_rule_tobi_nashi = !!v;
        else if (settings_parse_int(line, "rule_dora_growth", &v))
            g_rule_dora_growth = !!v;
        else if (settings_parse_int(line, "rule_shugi", &v))
            g_rule_shugi = !!v;
        else if (settings_parse_int(line, "honors_mode", &v))
            g_honors_mode = !!v;
        else if (settings_parse_int(line, "copies_suit", &v))
            g_copies_suit = v < 3 ? 3 : (v > 16 ? 16 : v);
        else if (settings_parse_int(line, "copies_honors", &v))
            g_copies_honors = v < 4 ? 4 : (v > 16 ? 16 : v);
        else if (settings_parse_int(line, "cpu_level", &v))
            g_cpu_level = (v >= 0 && v <= MJG_CPU_NO_TSUMO) ? v
                                                       : MJG_CPU_NORMAL;
        else if (settings_parse_int(line, "replay_autosave", &v))
            g_replay_autosave = !!v;
        else if (settings_parse_int(line, "assist_reason", &v))
            g_assist_reason = v < 0 ? 0 : (v > 2 ? 2 : v);
        else if (settings_parse_int(line, "rule_kita", &v))
            g_rule_kita = !!v;
        else if (settings_parse_int(line, "nanikiru_diff", &v))
            g_nani_diff_sel = (v >= 0 && v <= 2) ? v : MJ_NANIKIRU_NORMAL;
        else if (settings_parse_int(line, "nanikiru_best_score0", &v))
            g_nani_best_score[0][0] = v < 0 ? 0 : (v > 1000 ? 1000 : v);
        else if (settings_parse_int(line, "nanikiru_best_score1", &v))
            g_nani_best_score[0][1] = v < 0 ? 0 : (v > 1000 ? 1000 : v);
        else if (settings_parse_int(line, "nanikiru_best_score2", &v))
            g_nani_best_score[0][2] = v < 0 ? 0 : (v > 1000 ? 1000 : v);
        else if (settings_parse_int(line, "nanikiru_best_correct0", &v))
            g_nani_best_correct[0][0] = v < 0 ? 0 : (v > 10 ? 10 : v);
        else if (settings_parse_int(line, "nanikiru_best_correct1", &v))
            g_nani_best_correct[0][1] = v < 0 ? 0 : (v > 10 ? 10 : v);
        else if (settings_parse_int(line, "nanikiru_best_correct2", &v))
            g_nani_best_correct[0][2] = v < 0 ? 0 : (v > 10 ? 10 : v);
        else if (settings_parse_int(line, "nanikiru_sanma_best_score0", &v))
            g_nani_best_score[1][0] = v < 0 ? 0 : (v > 1000 ? 1000 : v);
        else if (settings_parse_int(line, "nanikiru_sanma_best_score1", &v))
            g_nani_best_score[1][1] = v < 0 ? 0 : (v > 1000 ? 1000 : v);
        else if (settings_parse_int(line, "nanikiru_sanma_best_score2", &v))
            g_nani_best_score[1][2] = v < 0 ? 0 : (v > 1000 ? 1000 : v);
        else if (settings_parse_int(line, "nanikiru_sanma_best_correct0", &v))
            g_nani_best_correct[1][0] = v < 0 ? 0 : (v > 10 ? 10 : v);
        else if (settings_parse_int(line, "nanikiru_sanma_best_correct1", &v))
            g_nani_best_correct[1][1] = v < 0 ? 0 : (v > 10 ? 10 : v);
        else if (settings_parse_int(line, "nanikiru_sanma_best_correct2", &v))
            g_nani_best_correct[1][2] = v < 0 ? 0 : (v > 10 ? 10 : v);
        else if (settings_parse_int(line, "machiate_type", &v))
            g_machi_type_sel = (v == MJ_MACHIATE_SANMA)
                             ? MJ_MACHIATE_SANMA : MJ_MACHIATE_YONMA;
        else if (settings_parse_int(line, "machiate_diff", &v))
            g_machi_diff_sel = (v >= 0 && v <= 2) ? v
                                                  : MJ_MACHIATE_NORMAL;
        else if (settings_parse_int(line, "machiate_best_score0", &v))
            g_machi_best_score[0][0] = v < 0 ? 0 : (v > 1000 ? 1000 : v);
        else if (settings_parse_int(line, "machiate_best_score1", &v))
            g_machi_best_score[0][1] = v < 0 ? 0 : (v > 1000 ? 1000 : v);
        else if (settings_parse_int(line, "machiate_best_score2", &v))
            g_machi_best_score[0][2] = v < 0 ? 0 : (v > 1000 ? 1000 : v);
        else if (settings_parse_int(line, "machiate_best_score3", &v))
            g_machi_best_score[1][0] = v < 0 ? 0 : (v > 1000 ? 1000 : v);
        else if (settings_parse_int(line, "machiate_best_score4", &v))
            g_machi_best_score[1][1] = v < 0 ? 0 : (v > 1000 ? 1000 : v);
        else if (settings_parse_int(line, "machiate_best_score5", &v))
            g_machi_best_score[1][2] = v < 0 ? 0 : (v > 1000 ? 1000 : v);
        else if (settings_parse_int(line, "machiate_best_correct0", &v))
            g_machi_best_correct[0][0] = v < 0 ? 0 : (v > 10 ? 10 : v);
        else if (settings_parse_int(line, "machiate_best_correct1", &v))
            g_machi_best_correct[0][1] = v < 0 ? 0 : (v > 10 ? 10 : v);
        else if (settings_parse_int(line, "machiate_best_correct2", &v))
            g_machi_best_correct[0][2] = v < 0 ? 0 : (v > 10 ? 10 : v);
        else if (settings_parse_int(line, "machiate_best_correct3", &v))
            g_machi_best_correct[1][0] = v < 0 ? 0 : (v > 10 ? 10 : v);
        else if (settings_parse_int(line, "machiate_best_correct4", &v))
            g_machi_best_correct[1][1] = v < 0 ? 0 : (v > 10 ? 10 : v);
        else if (settings_parse_int(line, "machiate_best_correct5", &v))
            g_machi_best_correct[1][2] = v < 0 ? 0 : (v > 10 ? 10 : v);
        else if (settings_parse_int(line, "solo_diff0", &v))
            g_solo_diff_sel[0] = (v >= 0 && v <= 2) ? v : 1;
        else if (settings_parse_int(line, "solo_diff1", &v))
            g_solo_diff_sel[1] = (v >= 0 && v <= 2) ? v : 1;
        else if (settings_parse_int(line, "solo_diff2", &v))
            g_solo_diff_sel[2] = (v >= 0 && v <= 2) ? v : 1;
        else if (strncmp(line, "solo_best_score", 15) == 0 &&
                 line[15] >= '0' && line[15] <= '8' && line[16] == '=') {
            int idx = line[15] - '0';
            if (settings_parse_int(line + 15, "0", &v) ||
                settings_parse_int(line + 15, "1", &v) ||
                settings_parse_int(line + 15, "2", &v) ||
                settings_parse_int(line + 15, "3", &v) ||
                settings_parse_int(line + 15, "4", &v) ||
                settings_parse_int(line + 15, "5", &v) ||
                settings_parse_int(line + 15, "6", &v) ||
                settings_parse_int(line + 15, "7", &v) ||
                settings_parse_int(line + 15, "8", &v))
                g_solo_best_score[idx / 3][idx % 3] =
                    v < 0 ? 0 : (v > 1000 ? 1000 : v);
        }
        else if (strncmp(line, "solo_best_correct", 17) == 0 &&
                 line[17] >= '0' && line[17] <= '8' && line[18] == '=') {
            int idx = line[17] - '0';
            if (settings_parse_int(line + 17, "0", &v) ||
                settings_parse_int(line + 17, "1", &v) ||
                settings_parse_int(line + 17, "2", &v) ||
                settings_parse_int(line + 17, "3", &v) ||
                settings_parse_int(line + 17, "4", &v) ||
                settings_parse_int(line + 17, "5", &v) ||
                settings_parse_int(line + 17, "6", &v) ||
                settings_parse_int(line + 17, "7", &v) ||
                settings_parse_int(line + 17, "8", &v))
                g_solo_best_correct[idx / 3][idx % 3] =
                    v < 0 ? 0 : (v > 10 ? 10 : v);
        }
        else if (settings_parse_int(line, "opt_a", &v))
            g_bias[0] = v < -4 ? -4 : (v > 4 ? 4 : v);
        else if (settings_parse_int(line, "opt_b", &v))
            g_bias[1] = v < -4 ? -4 : (v > 4 ? 4 : v);
        else if (settings_parse_int(line, "opt_c", &v))
            g_bias[2] = v < -4 ? -4 : (v > 4 ? 4 : v);
        else if (settings_parse_int(line, "opt_d", &v))
            g_bias[3] = v < -4 ? -4 : (v > 4 ? 4 : v);
        else if (settings_parse_int(line, "opt_e", &v))
            g_bias[4] = v < -4 ? -4 : (v > 4 ? 4 : v);
        else if (settings_parse_int(line, "opt_f", &v))
            g_debug_overlay = !!v;
        else if (settings_parse_u64(line, "local_yaku_mask", &uv)) {
            g_local_yaku_mask = (MjLocalMask)uv & MJ_LOCAL_ALL;
            local_mask_seen = 1;
        } else if (!local_mask_seen &&
                   settings_parse_int(line, "local_yaku", &v))
            /* 旧形式の一括ON/OFFは全ON/全OFFとして引き継ぐ */
            g_local_yaku_mask = v ? MJ_LOCAL_ALL : 0;
    }
    fclose(f);
    if (!(g_voice_owned & (1 << g_voice_id))) g_voice_id = 0;
}

/* ---------- 雀玉ガチャの保存・入手・ゲームコイン ---------- */
#define GACHA_PATH "sdmc:/3ds/mahjong-3ds/gacha.txt"
#define GACHA_TMP_PATH "sdmc:/3ds/mahjong-3ds/gacha.txt.tmp"

/* 装備を実物へ反映する: ボイス選択 (牌/ボタン/卓/称号は描画時に
 * g_gacha.equip を直接見る)。CPU性格は景品廃止で常に既定 */
static void gacha_apply_equip(void)
{
    int ids[4];
    const GachaPrize *vp = gacha_equip_prize(GACHA_KIND_VOICE);
    /* ボイス装備が既定 (-1) なら使用中ボイスもデフォルトへ戻す。
     * 設定 voice_id だけ残っている場合に既定表示と食い違わないため */
    if (vp && vp->voice_id >= 0 &&
        (g_voice_owned & (1 << vp->voice_id)))
        g_voice_id = vp->voice_id;
    else
        g_voice_id = 0;
    ids[0] = ids[1] = ids[2] = ids[3] = -1;
    gacha_set_cpu_personas(ids);
}

/* 一時ファイルへ書いてから置き換える (書き込み中の電源断対策)。
 * ボイス所持は設定 voice_owned と同期して両方保存する */
static void gacha_save_file(void)
{
    char buf[1024];
    FILE *f;
    if (!g_gacha_ready) return;
    g_gacha.voice_owned |= g_voice_owned;
    g_voice_owned = g_gacha.voice_owned;
    mkdir("sdmc:/3ds", 0777);
    mkdir(SETTINGS_DIR, 0777);
    f = fopen(GACHA_TMP_PATH, "w");
    if (!f) return;
    gacha_serialize(&g_gacha, buf, sizeof(buf));
    fputs(buf, f);
    fclose(f);
    remove(GACHA_PATH);
    rename(GACHA_TMP_PATH, GACHA_PATH);
    settings_save();
}

static void gacha_load_file(void)
{
    FILE *f;
    char buf[2048];
    size_t n = 0;
    time_t now;
    struct tm *lt;
    int today = 0;
    gacha_init(&g_gacha, (uint32_t)time(NULL) * 2654435761u + 97u);
    f = fopen(GACHA_PATH, "r");
    if (f) {
        n = fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
        buf[n] = '\0';
        if (n > 0) gacha_parse(&g_gacha, buf);
    }
    /* ボイス所持は設定とガチャ保存のどちらかで持っていれば所持 */
    g_gacha.voice_owned |= g_voice_owned;
    g_voice_owned = g_gacha.voice_owned;
    if (!(g_voice_owned & (1 << g_voice_id))) g_voice_id = 0;
    g_gacha_ready = 1;
    if (g_gacha.cpu_comp_paid > 0) {
        snprintf(g_gacha_msg, sizeof(g_gacha_msg),
                 "CPU景品の削除補填 +%d玉 (残高 %d玉)",
                 g_gacha.cpu_comp_paid, g_gacha.jantama);
        gacha_save_file();
    }
    /* デイリーボーナス (日付が進んだ時だけ +200) */
    now = time(NULL);
    lt = localtime(&now);
    if (lt)
        today = (lt->tm_year + 1900) * 10000 + (lt->tm_mon + 1) * 100 +
                lt->tm_mday;
    if (today > 0 && gacha_daily_bonus(&g_gacha, today)) {
        snprintf(g_gacha_msg, sizeof(g_gacha_msg),
                 "デイリーボーナス +200玉 (残高 %d玉)", g_gacha.jantama);
        gacha_save_file();
    }
    gacha_apply_equip();
}

/* 雀玉の入手 (対局・練習の節目で呼ぶ)。表示用メッセージも残す */
static void gacha_gain(int amount, const char *why)
{
    int got;
    if (!g_gacha_ready || amount <= 0) return;
    got = gacha_add(&g_gacha, amount);
    if (got > 0 && why)
        snprintf(g_gacha_msg, sizeof(g_gacha_msg),
                 "%s +%d玉 (残高 %d玉)", why, got, g_gacha.jantama);
    gacha_save_file();
}

/* ゲームコイン (本体の歩数コイン)。NAND共有extdata 0xf000000b の
 * /gamecoin.dat (20バイト) オフセット0x4 の u16 が残高 (0..300)。
 * libctruに専用APIが無いので共有extdataを直接読み書きする。
 * 失敗時は -1 を返し、雀玉は増やさない。 */
static int gamecoin_read_write(int new_value, int *out_value)
{
    FS_Archive archive;
    Handle file;
    u32 archive_path[3] = { 0, 0xF000000Bu, 0 }; /* NAND, 共有extdata */
    FS_Path low = { PATH_BINARY, sizeof(archive_path), archive_path };
    u8 data[20];
    u32 read = 0;
    Result rc;
    memset(&archive, 0, sizeof(archive));
    rc = FSUSER_OpenArchive(&archive, ARCHIVE_SHARED_EXTDATA, low);
    if (R_FAILED(rc)) return -1;
    rc = FSUSER_OpenFile(&file, archive,
                         fsMakePath(PATH_ASCII, "/gamecoin.dat"),
                         new_value >= 0 ? FS_OPEN_READ | FS_OPEN_WRITE
                                        : FS_OPEN_READ, 0);
    if (R_FAILED(rc)) {
        FSUSER_CloseArchive(archive);
        return -1;
    }
    rc = FSFILE_Read(file, &read, 0, data, sizeof(data));
    if (R_FAILED(rc) || read < 6) {
        FSFILE_Close(file);
        FSUSER_CloseArchive(archive);
        return -1;
    }
    if (out_value) *out_value = data[4] | (data[5] << 8);
    if (new_value >= 0) {
        u32 written = 0;
        int verify = -1;
        if (new_value > 300) new_value = 300;
        data[4] = (u8)(new_value & 0xFF);
        data[5] = (u8)((new_value >> 8) & 0xFF);
        rc = FSFILE_Write(file, &written, 4, data + 4, 2,
                          FS_WRITE_FLUSH);
        if (R_FAILED(rc) || written != 2) {
            FSFILE_Close(file);
            FSUSER_CloseArchive(archive);
            return -1;
        }
        /* 書いた後に再読して検証する */
        memset(data, 0, sizeof(data));
        read = 0;
        rc = FSFILE_Read(file, &read, 0, data, sizeof(data));
        if (R_SUCCEEDED(rc) && read >= 6)
            verify = data[4] | (data[5] << 8);
        FSFILE_Close(file);
        FSUSER_CloseArchive(archive);
        if (verify != new_value) return -1;
        if (out_value) *out_value = verify;
    } else {
        FSFILE_Close(file);
        FSUSER_CloseArchive(archive);
    }
    return 0;
}
static int gamecoin_balance(void)
{
    int v = -1;
    if (gamecoin_read_write(-1, &v) != 0) return -1;
    return v;
}

static const char *assist_mode_name(MjAssistMode m)
{
    return m == MJ_ASSIST_HIGH ? "高打点" : "標準";
}

static void assist_mode_set(MjAssistMode m)
{
    if (g_assist_mode == m) return;
    g_assist_mode = m;
    settings_save();
    set_msg("アシスト: %s", assist_mode_name(m));
}
static int g_settings_sel = 0;  /* 設定画面の選択行 (0..7 設定, 8 もどる) */
static int g_auto_timer = 0;    /* リーチ後自動ツモ切り用 */
static int g_riichi_select = 0; /* リーチ宣言牌の選択中 (切れる牌だけ通常表示) */
static int g_open_riichi_select = 0; /* リーチ宣言モード中のオープン切替 (宣言のたびOFFから) */

static void __attribute__((format(printf, 1, 2))) set_msg(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_msg, sizeof(g_msg), fmt, ap);
    va_end(ap);
}

/* 点数整形: 100万未満は3桁区切り、100万以上1京未満は万・億・兆の単位表記、
 * 1京以上は指数表記 (例 1.95×10^34) で省略しない
 * (core の mj_format_points)。結果画面・持ち点表示で共用する。 */
static const char *fmt_points(MjPoints v)
{
    static char bufs[4][96];
    static int which = 0;
    char *buf = bufs[which = (which + 1) & 3];
    mj_format_points(buf, sizeof(bufs[0]), v);
    return buf;
}

static unsigned next_seed(void)
{
    g_seed_counter = g_seed_counter * 1103515245u + 12345u;
    return (unsigned)time(NULL) ^ g_seed_counter;
}


/* ---------- リプレイ記録 (2人モード) ---------- */
/* 1手ごとの盤面スナップショットを記録し、終局時に SD へ保存する。
 * 保存先は sdmc:/3ds/mahjong-3ds/replays/、上限は
 * MJ_REPLAY_MAX_FILES (1024) 件で、超えたら古いものから消す。
 * 1件は数KB〜数十KBなので 128GB の SD でも余裕がある。 */
#define REPLAY_DIR "sdmc:/3ds/mahjong-3ds/replays"
static MjReplay g_replay;        /* 記録中 */
static MjReplay g_replay_view;   /* 牌譜検討で開いているもの */
static int g_replay_active = 0;
static int g_replay_saved = 0;
static int g_replay_ron_dealt = 0;
static char g_replay_save_msg[80] = "";

static int replay_name_cmp(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

/* 上限を超える分だけ古いリプレイを消す (これから1件書く前提) */
static void replay_prune(void)
{
    static char names[MJ_REPLAY_MAX_FILES + 64][64];
    DIR *d;
    struct dirent *e;
    int n = 0, i;
    d = opendir(REPLAY_DIR);
    if (!d) return;
    while ((e = readdir(d)) != NULL) {
        if (strncmp(e->d_name, "replay-", 7) != 0) continue;
        if (n < (int)(sizeof(names) / sizeof(names[0]))) {
            strncpy(names[n], e->d_name, sizeof(names[0]) - 1);
            names[n][sizeof(names[0]) - 1] = '\0';
            n++;
        }
    }
    closedir(d);
    if (n < MJ_REPLAY_MAX_FILES) return;
    qsort(names, n, sizeof(names[0]), replay_name_cmp);
    for (i = 0; i <= n - MJ_REPLAY_MAX_FILES; i++) {
        char path[160];
        snprintf(path, sizeof(path), "%s/%s", REPLAY_DIR, names[i]);
        remove(path);
    }
}

/* 記録中のリプレイを保存する。force=手動保存 (自動保存OFFでも書く) */
static int replay_save_current(int force)
{
    char path[160];
    int seq;
    if (!g_replay_active || g_replay_saved) return g_replay_saved;
    if (!force && !g_replay_autosave) return 0;
    if (g_replay.step_count <= 1) return 0;
    mj_replay_finish(&g_replay, &g_game, g_match_rounds,
                     g_match_wins[0], g_match_wins[1],
                     g_replay_ron_dealt);
    mkdir("sdmc:/3ds", 0777);
    mkdir(SETTINGS_DIR, 0777);
    mkdir(REPLAY_DIR, 0777);
    replay_prune();
    for (seq = 0; seq < 10000; seq++) {
        FILE *probe;
        snprintf(path, sizeof(path), "%s/replay-%010lld-%04d.txt",
                 REPLAY_DIR, g_replay.timestamp, seq);
        probe = fopen(path, "r");
        if (!probe) break;
        fclose(probe);
    }
    if (mj_replay_save(&g_replay, path)) {
        g_replay_saved = 1;
        snprintf(g_replay_save_msg, sizeof(g_replay_save_msg),
                 "リプレイを保存しました (%d手)", g_replay.step_count);
        return 1;
    }
    snprintf(g_replay_save_msg, sizeof(g_replay_save_msg),
             "リプレイの保存に失敗しました");
    return 0;
}

static void replay_begin_match(void)
{
    mj_replay_begin(&g_replay, &g_game, (long long)time(NULL));
    g_replay_active = 1;
    g_replay_saved = 0;
    g_replay_ron_dealt = 0;
    g_replay_save_msg[0] = '\0';
    mj_replay_snapshot(&g_replay, &g_game, "対局開始");
}

/* 盤面が変わっていたら1手として記録する (毎フレーム呼ぶ)。
 * 自分の捨て牌は推奨切りと比べて一致率の材料にする。 */
static void replay_record(void)
{
    const MjReplayStep *prev;
    int player_discard = 0, recommended = -1;
    if (!g_replay_active || g_replay.step_count == 0) return;
    prev = &g_replay.steps[g_replay.step_count - 1];
    if (g_game.discard_count[0] > prev->discard_count[0] &&
        g_game.round_index == prev->round_index &&
        prev->phase == MJG_PHASE_DISCARD && prev->turn == 0) {
        int counts[MJ_RANKS], visible[MJ_RANKS];
        int dora_ranks[MJG_MAX_DORA_INDICATORS], dora_n = 0;
        MjMeld melds[4];
        int i, pl, total = 0;
        player_discard = 1;
        for (i = 0; i < MJ_RANKS; i++) {
            counts[i] = prev->hands[0][i];
            visible[i] = prev->hands[0][i];
            total += counts[i];
        }
        for (pl = 0; pl < 2; pl++)
            for (i = 0; i < prev->discard_count[pl]; i++)
                if (prev->discards[pl][i] >= 0 &&
                    prev->discards[pl][i] < MJ_RANKS)
                    visible[prev->discards[pl][i]]++;
        for (i = 0; i < prev->dora_indicator_count; i++) {
            int ind = prev->dora_indicators[i];
            if (ind < 0 || ind >= MJ_RANKS) continue;
            visible[ind]++;
            dora_ranks[dora_n++] = mjg_dora_rank(ind);
        }
        memset(melds, 0, sizeof(melds));
        for (i = 0; i < prev->meld_count[0] && i < 4; i++) {
            melds[i].kind = (MjMeldKind)prev->meld_kind[0][i];
            melds[i].rank = prev->meld_rank[0][i];
        }
        if (total == 14 - 3 * prev->meld_count[0])
            mj_assist_best_discard_ex(counts, melds,
                                      prev->meld_count[0],
                                      g_game.suit, dora_ranks, dora_n,
                                      0, 0, -1, NULL, g_assist_mode,
                                      visible, mjg_max_copies(&g_game),
                                      &recommended, NULL);
    }
    {
        int prev_phase = prev->phase;
        if (!mj_replay_snapshot(&g_replay, &g_game, g_msg)) return;
        if (player_discard && recommended >= 0) {
            MjReplayStep *st =
                &g_replay.steps[g_replay.step_count - 1];
            st->eval_actual = (signed char)g_game.last_discard;
            st->eval_recommended = (signed char)recommended;
            st->eval_match = recommended == g_game.last_discard;
        }
        if (g_game.phase == MJG_PHASE_OVER &&
            prev_phase != MJG_PHASE_OVER && g_game.winner == 1 &&
            !g_game.win_by_tsumo && g_game.last_discarder == 0)
            g_replay_ron_dealt++;
    }
}

static void start_game(void)
{
    /* 前の対局が未保存なら、新しい盤面で上書きする前に保存する */
    replay_save_current(0);
    /* ルール設定の値をそのまま対局へ渡す (青天井ONなら初期点100万点) */
    MjgRules rules;
    rules.naki = g_rule_naki;
    rules.dora_display = g_rule_dora;
    rules.aka_total = g_aka_count;
    rules.aotenjou = g_aotenjou;
    rules.shibari = g_rule_shibari;
    rules.match_length = g_rule_length;
    rules.tobi_nashi = g_rule_tobi_nashi;
    rules.dora_growth = g_rule_dora_growth;
    rules.shugi = g_rule_shugi;
    rules.honors = g_honors_mode;
    rules.copies = g_honors_mode ? g_copies_honors : g_copies_suit;
    rules.cpu_level = g_cpu_level;
    rules.local_yaku_mask = g_local_yaku_mask;
    rules.custom = g_custom_yaku;
    rules.custom_count = g_custom_count;
    g_dealer = 0;   /* 東1局はプレイヤーが親 */
    g_match_wins[0] = g_match_wins[1] = 0;
    g_match_rounds = 0;
    g_match_best_points = mj_points_from_ll(0);
    g_result_counted = 0;
    mjg_setup_rules(&g_game, (MjSuit)g_suit_sel, g_dealer, next_seed(),
                    &rules);
    g_game.call_enabled[0] = !g_naki_nashi;
    replay_begin_match();
    g_last_players = 2;   /* 前回再開用 */
    settings_save();
    g_ui = UI_GAME;
    g_selected = -1;
    g_cpu_timer = 0;
    g_result_timer = 0;
    g_fx_frame = g_fx_yaku_frame = g_fx_total = 0;
    g_last_phase = -1;
    play_se(SE_WASH);
    set_msg("対局開始！ あなたは%s", g_dealer == 0 ? "親" : "子");
}

static void rematch(void)
{
    /* 連荘では局が進まず、子和了・流局では親交代で次の局へ */
    {
        int next_round;
        mjg_match_next(&g_game, &next_round, &g_dealer);
        g_game.round_index = next_round;
    }
    g_result_counted = 0;
    /* 次局からルール設定の現在値を反映する */
    g_game.aka_total = g_aka_count;
    g_game.aotenjou = g_aotenjou;
    g_game.naki_rule = g_rule_naki;
    g_game.dora_display = g_rule_dora;
    g_game.shibari = g_rule_shibari;
    g_game.match_length = g_rule_length;
    g_game.tobi_nashi = g_rule_tobi_nashi;
    g_game.dora_growth = g_rule_dora_growth;
    g_game.shugi = g_rule_shugi;
    g_game.copies = g_honors_mode ? g_copies_honors : g_copies_suit;
    g_game.cpu_level = g_cpu_level;
    g_game.local_yaku_mask = g_local_yaku_mask;
    g_game.custom = g_custom_yaku;
    g_game.custom_count = g_custom_count;
    mjg_next_round(&g_game, g_dealer, next_seed());
    g_game.call_enabled[0] = !g_naki_nashi;
    g_ui = UI_GAME;
    g_selected = -1;
    g_cpu_timer = 0;
    g_result_timer = 0;
    g_fx_frame = g_fx_yaku_frame = g_fx_total = 0;
    g_last_phase = -1;
    play_se(SE_WASH);
    set_msg("対局開始！ あなたは%s", g_dealer == 0 ? "親" : "子");
}

/* CPU の行動 (1手だけ進める) */
static void cpu_act(void)
{
    MjGame *g = &g_game;
    MjEvalResult r;
    if (g->phase == MJG_PHASE_RON_CHECK &&
        (g->call_candidate == 1 || g_watch)) {
        int chi_start = -1;
        MjgCallAction act = mjg_cpu_call_decision(g, &chi_start);
        switch (act) {
        case MJG_ACT_RON:
            mjg_do_ron(g); play_se(SE_DAHAI_STRONG);
            set_msg("CPU のロン！"); break;
        case MJG_ACT_PON: {
            int rank = g->last_discard;
            mjg_do_pon(g); play_se(SE_DAHAI);
            play_call_voice(g->call_candidate ? g->call_candidate : 2,
                            "ポン");
            set_msg("CPU がポン！ %s", tile_name(rank, g->suit)); break;
        }
        case MJG_ACT_CHI: {
            int rank = g->last_discard;
            mjg_do_chi(g, chi_start); play_se(SE_DAHAI);
            play_call_voice(g->call_candidate ? g->call_candidate : 2,
                            "チー");
            set_msg("CPU がチー！ %s", tile_name(rank, g->suit)); break;
        }
        case MJG_ACT_KAN: {
            int rank = g->last_discard;
            mjg_do_kan_open(g); play_se(SE_DAHAI_STRONG);
            play_call_voice(g->call_candidate ? g->call_candidate : 2,
                            "カン");
            set_msg("CPU が大明槓！ %s", tile_name(rank, g->suit)); break;
        }
        default:
            mjg_decline_call(g); break;
        }
        return;
    }
    if (g->phase != MJG_PHASE_DISCARD ||
        (g->turn != 1 && !g_watch)) return;
    if (g->cpu_level != MJG_CPU_NO_TSUMO && mjg_can_tsumo(g, &r)) {
        mjg_do_tsumo(g);
        play_se(SE_DAHAI_STRONG);
        set_msg("CPU のツモ！");
        return;
    }
    if (mjg_can_riichi(g) && mjg_cpu_should_riichi(g)) {
        int d = -1;
        if (mjg_declare_riichi(g, &d)) {
            play_se(SE_DAHAI);
            play_se_delayed(SE_RIICHI, 12);
            play_call_voice(g->turn ? g->turn : 2,
                            g->double_riichi[g->turn]
                                ? "ダブルリーチ" : "リーチ");
            set_msg(g->double_riichi[g->turn] ? "CPU がダブルリーチ！ %s を捨てた"
                                    : "CPU がリーチ！ %s を捨てた",
                    tile_name(d, g->suit));
            return;
        }
    }
    if (g->riichi[g->turn]) {
        int kan_rank = mjg_cpu_kan_decision(g);
        if (kan_rank >= 0 && g->hands[g->turn][kan_rank] >= 4 &&
            mjg_do_kan_closed(g, kan_rank)) {
            play_se(SE_DAHAI_STRONG);
            play_call_voice(g->turn ? g->turn : 2, "カン");
            set_msg("CPU が暗槓！ %s", tile_name(kan_rank, g->suit));
            return;
        }
        {
            int d = g->drawn_tile;
            if (mjg_discard(g, d)) {
                play_se(SE_DAHAI);
                set_msg("CPU: %s を捨てた", tile_name(d, g->suit));
            }
        }
        return;
    }
    {
        int kan_rank = mjg_cpu_kan_decision(g);
        int d;
        if (kan_rank >= 0) {
            int closed = g->hands[g->turn][kan_rank] >= 4;
            int ok = closed ? mjg_do_kan_closed(g, kan_rank)
                            : mjg_do_kan_added(g, kan_rank);
            if (ok) {
                play_se(SE_DAHAI_STRONG);
                play_call_voice(g->turn ? g->turn : 2, "カン");
                set_msg(closed ? "CPU が暗槓！ %s" : "CPU が加槓！ %s",
                        tile_name(kan_rank, g->suit));
                return;
            }
        }
        d = mjg_cpu_discard_decision(g);
        if (d >= 0) {
            if (mjg_discard(g, d)) {
                play_se(SE_DAHAI);
                set_msg("CPU: %s を捨てた", tile_name(d, g->suit));
            }
        }
    }
}

/* オープンリーチがこの対局で有効か (ローカル役設定) */
static int open_riichi_enabled(void)
{
    return !!(g_game.local_yaku_mask & MJ_LOCAL_OPEN_RIICHI);
}
/* オープン切替トグルの矩形 (下画面左下、描画とタッチ判定で共用) */
#define OPEN_TOGGLE_X 8
#define OPEN_TOGGLE_Y 186
#define OPEN_TOGGLE_W 76
#define OPEN_TOGGLE_H 20

static void player_discard_selected(void)
{
    MjGame *g = &g_game;
    int list[14], n = expand_player_hand(g, list, 14);
    int rank;
    if (g->phase != MJG_PHASE_DISCARD || g->turn != 0) return;
    if (g_selected < 0 || g_selected >= n) return;
    rank = list[g_selected];
    if (g_riichi_select) {
        int ok[MJ_RANKS];
        mjg_riichi_discards(g, ok);
        if (!ok[rank]) {
            set_msg("その牌ではリーチできません");
            return;
        }
        if (mjg_declare_riichi_with_open(
                g, rank,
                open_riichi_enabled() && g_open_riichi_select)) {
            play_se(SE_DAHAI);
            play_se_delayed(SE_RIICHI, 12);
            play_call_voice(0, g->open_riichi[0]
                                ? (g->double_riichi[0]
                                       ? "オープンダブルリーチ"
                                       : "オープンリーチ")
                                : (g->double_riichi[0]
                                       ? "ダブルリーチ" : "リーチ"));
            set_msg(g->open_riichi[0]
                        ? (g->double_riichi[0]
                               ? "オープンダブルリーチ！ %s を捨てた"
                               : "オープンリーチ！ %s を捨てた")
                        : (g->double_riichi[0]
                               ? "ダブルリーチ！ %s を捨てた"
                               : "リーチ！ %s を捨てた"),
                    tile_name(rank, g->suit));
            g_riichi_select = 0;
            g_open_riichi_select = 0;
            g_selected = -1;
        }
        return;
    }
    if (g->riichi[0] && rank != g->drawn_tile) {
        set_msg("リーチ中はツモ切りだけです");
        return;
    }
    if (mjg_discard(g, rank)) {
        play_se(SE_DAHAI);
        set_msg("%s を捨てた", tile_name(rank, g->suit));
        g_selected = -1;
    }
}

static void toggle_riichi_select(void)
{
    if (g_riichi_select) {
        g_riichi_select = 0;
        g_open_riichi_select = 0;
        set_msg("リーチをやめた");
    } else if (mjg_can_riichi(&g_game)) {
        g_riichi_select = 1;
        g_open_riichi_select = 0;   /* オープンは毎回OFFから選ぶ */
        if (open_riichi_enabled())
            set_msg("リーチ！ 切る牌を選んでください (左下/Rでオープン切替)");
        else
            set_msg("リーチ！ 切る牌を選んでください (もう一度で取消)");
    }
}

/* カンボタン/Lキー: 選択中の牌がカン候補ならそれを、なければ
 * 先頭の候補をカンする。同種5枚以上 (最大枚数指定) でも暗槓に
 * 振り分ける (==4 判定だと加槓扱いになって無反応だった)。 */
static int player_do_kan(void)
{
    MjGame *g = &g_game;
    int kan_opts[MJ_RANKS];
    int n = mjg_kan_options(g, kan_opts), i, r, ok;
    if (n == 0) return 0;
    r = kan_opts[0];
    {
        int list[14], hn = expand_player_hand(g, list, 14);
        if (g_selected >= 0 && g_selected < hn) {
            for (i = 0; i < n; i++)
                if (kan_opts[i] == list[g_selected]) r = list[g_selected];
        }
    }
    {
        int closed = g->hands[0][r] >= 4;
        ok = closed ? mjg_do_kan_closed(g, r) : mjg_do_kan_added(g, r);
        if (ok) {
            play_se(SE_DAHAI_STRONG); play_call_voice(0, "カン");
            set_msg(closed ? "暗槓！ %s 嶺上ツモ" : "加槓！ %s 嶺上ツモ",
                    tile_name(r, g->suit));
            g_selected = -1;
        }
    }
    return 1;
}

static void update_game(u32 down, int touch_down, int tx, int ty)
{
    MjGame *g = &g_game;

    /* フェーズ遷移の検出 (メッセージと選択初期化) */
    if ((int)g->phase != g_last_phase || g->turn != g_last_turn) {
        g_last_phase = (int)g->phase;
        g_last_turn = g->turn;
        g_cpu_timer = 0;
        if (g->phase == MJG_PHASE_DISCARD && g->turn == 0) {
            int list[14], n = expand_player_hand(g, list, 14);
            g_riichi_select = 0;
            g_open_riichi_select = 0;
            /* 分離表示ではツモ牌が末尾。初期選択も右端のツモ牌に合わせる。 */
            g_selected = n > 0 ? n - 1 : -1;
            if (mjg_can_tsumo(g, NULL))
                set_msg("ツモできます！ X かツモボタン");
            else
                set_msg("あなたの番です。牌を選んで捨ててください");
        } else if (g->phase == MJG_PHASE_RON_CHECK && g->call_candidate == 0) {
            if (g->call_options & MJG_CALL_RON)
                set_msg("ロンできます！");
            else
                set_msg("鳴けます！ ボタンで選んでください");
        }
    }

    if (g->phase == MJG_PHASE_OVER) {
        /* 和了/流局の宣言を少し見せてから結果演出へ */
        if (++g_result_timer > 18) enter_result();
        return;
    }

    /* CPU の手番・CPU のロンは少し間を置いてから (観戦中は両側) */
    if ((g->phase == MJG_PHASE_DISCARD && (g->turn == 1 || g_watch)) ||
        (g->phase == MJG_PHASE_RON_CHECK &&
         (g->call_candidate == 1 || g_watch))) {
        if (++g_cpu_timer > 50) {
            g_cpu_timer = 0;
            cpu_act();
        }
        return;
    }

    /* プレイヤーのロン/鳴き判断 */
    if (g->phase == MJG_PHASE_RON_CHECK && g->call_candidate == 0) {
        /* 自動和了: ロンできるなら即ロン */
        if (g_auto_win && (g->call_options & MJG_CALL_RON)) {
            mjg_do_ron(g);
            play_se(SE_DAHAI_STRONG);
            set_msg("ロン！ (自動和了)");
            return;
        }
        if (down & KEY_B) {
            mjg_decline_call(g);
            set_msg("見送った");
            return;
        }
        if (touch_down) {
            /* ボタン列 (描画と同じ配置、判定は画像矩形そのもの) */
            CallBtn btns[8];
            int nb = build_call_buttons(g, btns, 8), idx;
            for (idx = 0; idx < nb; idx++) {
                if (tx >= btns[idx].x && tx < btns[idx].x + btns[idx].w &&
                    ty >= btns[idx].y && ty < btns[idx].y + btns[idx].h) {
                    int opt = btns[idx].opt;
                    if (opt == MJG_CALL_RON) { mjg_do_ron(g); play_se(SE_DAHAI_STRONG); set_msg("ロン！"); }
                    else if (opt == MJG_CALL_PON) { int rank = g->last_discard; mjg_do_pon(g); play_se(SE_DAHAI); play_call_voice(0, "ポン"); set_msg("ポン！ %s 捨ててください", tile_name(rank, g->suit)); g_selected = -1; }
                    else if (opt == MJG_CALL_KAN) { int rank = g->last_discard; mjg_do_kan_open(g); play_se(SE_DAHAI_STRONG); play_call_voice(0, "カン"); set_msg("大明槓！ %s 嶺上ツモ", tile_name(rank, g->suit)); g_selected = -1; }
                    else if (opt >= 100) { int rank = g->last_discard; mjg_do_chi(g, opt - 100); play_se(SE_DAHAI); play_call_voice(0, "チー"); set_msg("チー！ %s 捨ててください", tile_name(rank, g->suit)); g_selected = -1; }
                    else { mjg_decline_call(g); set_msg("見送った"); }
                    return;
                }
            }
        }
        return;
    }

    /* プレイヤーの捨て牌フェーズ */
    if (g->phase == MJG_PHASE_DISCARD && g->turn == 0) {
        int list[14], n = expand_player_hand(g, list, 14);
        /* 自動和了 */
        if (g_auto_win && mjg_can_tsumo(g, NULL)) {
            mjg_do_tsumo(g);
            play_se(SE_DAHAI_STRONG);
            set_msg("ツモ！ (自動和了)");
            return;
        }
        /* リーチ後は自動ツモ切り (ツモ和了できる時は止まる) */
        if (g->riichi[0] && g->drawn_tile >= 0 && !mjg_can_tsumo(g, NULL)) {
            int kan_opts[MJ_RANKS];
            if (mjg_kan_options(g, kan_opts) == 0) {
                if (++g_auto_timer > 40) {
                    int d = g->drawn_tile;
                    g_auto_timer = 0;
                    if (mjg_discard(g, d)) {
                        play_se(SE_DAHAI);
                        set_msg("ツモ切り: %s", tile_name(d, g->suit));
                    }
                    return;
                }
            }
        } else {
            g_auto_timer = 0;
        }
        if (down & KEY_DLEFT)  { if (g_selected > 0) g_selected--; }
        if (down & KEY_DRIGHT) { if (g_selected < n - 1) g_selected++; }
        if (down & KEY_A) { player_discard_selected(); return; }
        if ((down & KEY_X) && mjg_can_tsumo(g, NULL)) {
            mjg_do_tsumo(g);
            play_se(SE_DAHAI_STRONG);
            set_msg("ツモ！");
            return;
        }
        if ((down & KEY_L) && player_do_kan()) return;
        if (down & KEY_Y) { toggle_riichi_select(); return; }
        if ((down & KEY_R) && g_riichi_select && open_riichi_enabled()) {
            g_open_riichi_select = !g_open_riichi_select;
            set_msg(g_open_riichi_select
                        ? ((g->discard_count[0] == 0 && !g->any_call_made)
                               ? "オープンダブルリーチで宣言します"
                               : "オープンリーチで宣言します")
                        : "通常のリーチで宣言します");
            return;
        }
        if ((down & KEY_B) && g_riichi_select) {
            g_riichi_select = 0;
            g_open_riichi_select = 0;
            set_msg("リーチをやめた");
            return;
        }
        if (touch_down) {
            /* 上部のボタン (画像矩形: ツモ86x42 / リーチ96x42 / カン84x42) */
            if (ty >= 8 && ty < 50) {
                if (tx >= 8 && tx < 94 && mjg_can_tsumo(g, NULL)) {
                    mjg_do_tsumo(g);
                    play_se(SE_DAHAI_STRONG);
                    set_msg("ツモ！");
                    return;
                }
                if (tx >= 112 && tx < 208) {
                    toggle_riichi_select();
                    return;
                }
                if (tx >= 224 && tx < 308 && player_do_kan()) return;
            }
            /* トグル: 鳴きなし / 自動和了 (画像矩形 76x32) */
            if (tx >= 8 && tx < 84 && ty >= 84 && ty < 116) {
                g_naki_nashi = !g_naki_nashi;
                g->call_enabled[0] = !g_naki_nashi;
                settings_save();
                set_msg(g_naki_nashi ? "鳴きなし ON" : "鳴きなし OFF");
                return;
            }
            if (tx >= 8 && tx < 84 && ty >= 120 && ty < 152) {
                g_auto_win = !g_auto_win;
                settings_save();
                set_msg(g_auto_win ? "自動和了 ON" : "自動和了 OFF");
                return;
            }
            /* アシスト設定ボタン (標準/高打点 切替) */
            if (tx >= 8 && tx < 84 && ty >= 156 && ty < 182) {
                assist_mode_set(g_assist_mode == MJ_ASSIST_HIGH
                                ? MJ_ASSIST_STANDARD : MJ_ASSIST_HIGH);
                return;
            }
            /* オープンリーチ切替 (宣言モード中かつ有効時のみ) */
            if (g_riichi_select && open_riichi_enabled() &&
                tx >= OPEN_TOGGLE_X && tx < OPEN_TOGGLE_X + OPEN_TOGGLE_W &&
                ty >= OPEN_TOGGLE_Y && ty < OPEN_TOGGLE_Y + OPEN_TOGGLE_H) {
                g_open_riichi_select = !g_open_riichi_select;
                set_msg(g_open_riichi_select
                            ? ((g->discard_count[0] == 0 &&
                                !g->any_call_made)
                                   ? "オープンダブルリーチで宣言します"
                                   : "オープンリーチで宣言します")
                            : "通常のリーチで宣言します");
                return;
            }
            /* 手牌タップ: 判定は牌画像の矩形そのもの (余白なし)。
             * 選択牌は浮き上がった位置の矩形で判定する。 */
            {
                int separated = player_drawn_separated(g, n);
                int i;
                for (i = 0; i < n; i++) {
                    float x = hand_tile_x(i, n, separated);
                    int y = HAND_Y - (i == g_selected ? HAND_LIFT : 0);
                    if (tx >= x && tx < x + HAND_TILE_W &&
                        ty >= y && ty < y + HAND_TILE_H) {
                        if (g_selected == i) player_discard_selected();
                        else g_selected = i;
                        break;
                    }
                }
            }
        }
    }
}

/* ---------- 描画: 選択フロー (注意書き/人数/モード/ルール) ---------- */
/*
 * 座標は mock/flow-ui-mock.html (320x240実寸) に合わせる。
 * 下画面=操作、上画面=説明・プレビュー。◀▶●はフォントに無いため
 * 三角形・円の図形で描く。判定矩形はプレート矩形そのもの。
 */
#define COL_DIM_TEXT C2D_Color32(0xB9, 0xC4, 0xB2, 0xFF)
#define COL_FAINT    C2D_Color32(0x5A, 0x6E, 0x66, 0xFF)

/* 戻るボタン (x12 y6 w56 h22)。モード/ルール/設定で共通 */
#define BACK_X 12
#define BACK_Y 6
#define BACK_W 56
#define BACK_H 22
static void draw_back_button(void)
{
    draw_plate(BACK_X, BACK_Y, BACK_W, BACK_H, 0);
    /* ◀ 三角形 */
    C2D_DrawTriangle(BACK_X + 10, BACK_Y + 11, COL_ACCENT,
                     BACK_X + 18, BACK_Y + 6, COL_ACCENT,
                     BACK_X + 18, BACK_Y + 16, COL_ACCENT, 0.5f);
    draw_text(BACK_X + 22, BACK_Y + 4, 0.42f, COL_WHITE, "戻る");
}

/* ページ送り矢印 (dir=-1 左 / +1 右)。dim なら暗く描く */
static void draw_page_arrow(float x, float y, float w, float h,
                            int dir, int dim)
{
    float cx = x + w / 2.0f, cy = y + h / 2.0f;
    u32 col = dim ? COL_FAINT : COL_ACCENT;
    draw_plate(x, y, w, h, 0);
    if (dim)
        C2D_DrawRectSolid(x, y, 0.5f, w, h,
                          C2D_Color32(0x00, 0x00, 0x00, 0x66));
    C2D_DrawTriangle(cx + dir * 7, cy, col,
                     cx - dir * 5, cy - 8, col,
                     cx - dir * 5, cy + 8, col, 0.5f);
}

/* ドット + ページ数 (中心 cx、y はドットの中心) */
static void draw_page_dots(float cx, float y, int page, int pages)
{
    int i;
    float x0;
    if (pages < 1) pages = 1;
    if (pages > 16) pages = 16;
    if (page < 0) page = 0;
    if (page >= pages) page = pages - 1;
    x0 = cx - (pages - 1) * 9.0f;
    for (i = 0; i < pages; i++)
        C2D_DrawCircleSolid(x0 + i * 18.0f, y, 0.5f, 4.0f,
                            i == page ? COL_PLATE_TEAL : COL_FAINT);
    draw_text_center(cx, y + 8, 0.4f, COL_DIM_TEXT, "%d / %d",
                     page + 1, pages);
}

static void draw_home_top(const char *sub)
{
    draw_background(400);
    /* 牌を扇状に (右側)。牌画像そのまま、枠は足さない */
    draw_tile_tex(252, 52, 52, 0, MJ_SUIT_MAN, 1, -0.16f, COL_WHITE, 0.0f);
    draw_tile_tex(300, 42, 56, 0, MJ_SUIT_SOU, 1, 0.03f, COL_WHITE, 0.0f);
    draw_tile_tex(348, 56, 52, 8, MJ_SUIT_PIN, 1, 0.18f, COL_WHITE, 0.0f);
    draw_text(28, 26, 0.5f, COL_DIM_TEXT, "3 D S");
    draw_head(24, 44, 2.2f, COL_ACCENT, "麻雀");
    /* 真鍮の罫 */
    {
        int i;
        for (i = 0; i < 16; i++)
            C2D_DrawRectSolid(28 + i * 10, 122, 0.5f, 10, 1,
                              C2D_Color32(0xC9, 0xA4, 0x5C,
                                          (u8)(0xFF - i * 12)));
    }
    draw_text(28, 132, 0.62f, COL_WHITE, "%s", sub);
    draw_text(28, 158, 0.5f, COL_DIM_TEXT,
              "何切る / 待ち牌あて / 点数申告 / 役あて");
    draw_text(28, 178, 0.5f, COL_DIM_TEXT,
              "ローカル役・自作役・青天井");
    if (g_gacha_ready) {
        const char *title = gacha_title_name();
        if (title[0])
            draw_text(28, 196, 0.5f, COL_ACCENT, "称号: %s", title);
        draw_text(252, 196, 0.5f, COL_ACCENT, "雀玉 %d",
                  g_gacha.jantama);
        if (g_gacha_msg[0])
            draw_text(28, 226, 0.4f, COL_PLATE_TEAL, "%s", g_gacha_msg);
    }
    draw_text(28, 212, 0.45f, COL_DIM_TEXT, "v%s", APP_VERSION);
    draw_text(196, 212, 0.45f, COL_DIM_TEXT,
              "SELECT 更新確認 / START 終了");
    if (!g_gacha_msg[0])
        draw_text(28, 226, 0.38f, COL_FAINT, "FONT: %s / アシスト: %s",
                  g_font_source, assist_mode_name(g_assist_mode));
}

/* --- 初回注意書き --- */
#define NOTICE_OK_X 86
#define NOTICE_OK_Y 168
#define NOTICE_OK_W 148
#define NOTICE_OK_H 40
static void draw_notice_bottom(void)
{
    draw_background(320);
    draw_head(24, 12, 0.65f, COL_ACCENT, "はじめに");
    draw_plate(24, 44, 272, 116, 0);
    draw_text(42, 62, 0.58f, COL_WHITE, "相手はCPUのみです。");
    draw_text(42, 88, 0.58f, COL_WHITE, "通信対戦はありません");
    draw_text(42, 114, 0.58f, COL_WHITE, "（コストの都合）。");
    draw_text(42, 138, 0.42f, COL_DIM_TEXT, "（この画面は初回だけ出ます）");
    draw_plate(NOTICE_OK_X, NOTICE_OK_Y, NOTICE_OK_W, NOTICE_OK_H, 1);
    draw_text_center(160, NOTICE_OK_Y + 10, 0.7f, COL_ACCENT, "OK");
}

/* --- 人数選択 --- */
#define PL_ROW_X 24
#define PL_ROW_W 240
#define PL_ROW_H 40
#define PL_ROW_Y0 38
#define PL_ROW_PITCH 48
/* 右側の独立ボタン列 (人数・モードとは別入口)。
 * 設定 / 点数計算 / リプレイ / ガチャ / 前回再開 を縦に並べる */
#define PL_GEAR_X 272
#define PL_GEAR_Y 38
#define PL_GEAR_W 40
#define PL_GEAR_H 34
#define PL_SIM_X 272
#define PL_SIM_Y 78
#define PL_SIM_W 40
#define PL_SIM_H 34
#define PL_REPLAY_X 272
#define PL_REPLAY_Y 118
#define PL_REPLAY_W 40
#define PL_REPLAY_H 34
#define PL_GACHA_X 272
#define PL_GACHA_Y 158
#define PL_GACHA_W 40
#define PL_GACHA_H 34
#define PL_RESUME_X 272
#define PL_RESUME_Y 198
#define PL_RESUME_W 40
#define PL_RESUME_H 34

static const char *const g_player_labels[4] = { "1人", "2人", "3人", "4人" };
static const char *const g_player_descs[4] = {
    "何切る・点数申告・役あて", "1色の試練・17歩", "通常ルール", "通常ルール"
};

static void draw_players_bottom(void)
{
    int i, k;
    draw_background(320);
    draw_head(24, 12, 0.65f, COL_ACCENT, "遊ぶ人数は？");
    draw_text(252, 16, 0.42f, COL_WHITE, "A で決定");
    for (i = 0; i < 4; i++) {
        float y = PL_ROW_Y0 + i * PL_ROW_PITCH;
        int sel = (i == g_players_sel);
        draw_plate(PL_ROW_X, y, PL_ROW_W, PL_ROW_H, sel);
        draw_head(PL_ROW_X + 16, y + 7, 0.85f,
                  sel ? COL_ACCENT : COL_WHITE, "%s", g_player_labels[i]);
        draw_text(PL_ROW_X + 70, y + 15, 0.42f, COL_DIM_TEXT, "%s",
                  g_player_descs[i]);
        /* 人数ぶんの牌アイコン */
        for (k = 0; k <= i; k++)
            draw_tile_tex(202 + k * 12, y + 12, 10, 4, MJ_SUIT_SOU, 1,
                          0.0f, COL_WHITE, 0.0f);
    }
    /* 歯車 (設定、Xでも入れる) */
    draw_plate(PL_GEAR_X, PL_GEAR_Y, PL_GEAR_W, PL_GEAR_H, 0);
    draw_gear(PL_GEAR_X + PL_GEAR_W / 2.0f - 8,
              PL_GEAR_Y + PL_GEAR_H / 2.0f, 9.0f);
    draw_text_center(PL_GEAR_X + PL_GEAR_W / 2.0f + 9,
                     PL_GEAR_Y + 10, 0.42f, COL_WHITE, "設定");
    /* 点数シミュレーション (Lでも入れる) */
    draw_plate(PL_SIM_X, PL_SIM_Y, PL_SIM_W, PL_SIM_H, 1);
    draw_text_center(292, PL_SIM_Y + 2, 0.42f, COL_ACCENT, "点数");
    draw_text_center(292, PL_SIM_Y + 16, 0.42f, COL_ACCENT, "計算");
    /* リプレイ・牌譜検討 (Rでも入れる。人数・モード一覧には置かない) */
    draw_plate(PL_REPLAY_X, PL_REPLAY_Y, PL_REPLAY_W, PL_REPLAY_H, 1);
    draw_text_center(292, PL_REPLAY_Y + 2, 0.42f, COL_ACCENT, "リプ");
    draw_text_center(292, PL_REPLAY_Y + 16, 0.42f, COL_ACCENT, "レイ");
    /* 雀玉ガチャ (引ける残高がある時は ! 表示) */
    draw_plate(PL_GACHA_X, PL_GACHA_Y, PL_GACHA_W, PL_GACHA_H, 1);
    draw_text_center(292, PL_GACHA_Y + 2, 0.42f, COL_ACCENT, "ガチャ");
    if (g_gacha_ready && g_gacha.jantama >= GACHA_SINGLE_COST)
        draw_text_center(292, PL_GACHA_Y + 16, 0.42f,
                         C2D_Color32(0xFF, 0x6A, 0x5A, 0xFF), "!");
    else if (g_gacha_ready)
        draw_text_center(292, PL_GACHA_Y + 16, 0.36f, COL_DIM_TEXT,
                         "%d玉", g_gacha.jantama);
    /* 前回再開 (前回遊んだ人数が実働モードの時だけ) */
    if (g_last_players >= 2) {
        draw_plate(PL_RESUME_X, PL_RESUME_Y, PL_RESUME_W, PL_RESUME_H, 1);
        draw_text_center(292, PL_RESUME_Y + 2, 0.42f, COL_ACCENT, "前回");
        draw_text_center(292, PL_RESUME_Y + 16, 0.42f, COL_ACCENT, "再開");
    }
}

/* --- モード選択 --- */
typedef struct {
    int players;            /* 1..4 */
    const char *name;
    const char *desc;       /* 下画面の1行説明 */
    const char *long1;      /* 上画面の説明 (2行) */
    const char *long2;
    int ready;              /* 1=遊べる 0=準備中 */
    int action;             /* 0=通常 1=点数計算 2=何切る 4=待ち牌あて 5=17歩 6..8=1人練習 */
} ModeDef;

static const ModeDef g_modes[] = {
    { 1, "点数シミュレーション", "手牌を組んで点数を計算",
      "好きに手牌を組んで役・翻・符・点数を計算します。",
      "通常と青天井を並べて比較できます。", 1, 1 },
    { 1, "何切る", "初級は通常34種",
      "難易度を選んで切る牌を当てる一人用です。",
      "初級は通常34種、中級・上級は清一色です。", 1, 2 },
    { 1, "待ち牌あて", "四麻・三麻の待ちを当てる",
      "聴牌した手牌の待ち牌を全て当てる一人用です。",
      "手牌タイプ (四麻/三麻) と難易度を選べます。", 1, 4 },
    { 1, "点数申告", "和了形から点数を当てる",
      "和了形と条件から翻・点数を当てる一人用です。",
      "初級は翻数、中級は点数、上級は符と翻です。", 1, 6 },
    { 1, "危険牌あて", "一番安全な牌を選ぶ",
      "相手のリーチの河を見て、一番安全な牌を",
      "選ぶ一人用です。現物・筋・壁を読みます。", 1, 7 },
    { 1, "役あて", "成立している役を全部選ぶ",
      "和了形で成立している役を候補から",
      "全部選ぶ一人用です。", 1, 8 },
    { 1, "上海ミニ", "牌を消す一人用",
      "同じ牌を消していく一人用です。", "相手はいません。", 0, 0 },
    { 2, "1色の試練", "萬・筒・索・字牌から選ぶ",
      "1種類だけの牌で戦う二人打ち短期決戦です。",
      "使用色で字牌も選べます。相手はCPUです。", 1, 0 },
    { 2, "17歩", "満貫テンパイを作って捨て合い",
      "34枚から満貫以上のテンパイを作り、",
      "残りから17巡捨て合う二人打ちです。", 1, 5 },
    { 2, "索發", "索子と發だけの小型麻雀",
      "索子と發だけを使う小型の二人打ちです。", "", 0, 0 },
    { 2, "すずめ雀", "5枚手の小型麻雀",
      "手牌5枚の小型麻雀です。", "", 0, 0 },
    { 3, "通常ルール", "三人打ち・通常ルール",
      "三人打ちの通常ルールです。萬子は1・9のみ、",
      "北抜きドラとツモ損があります。相手はCPUです。", 1, 9 },
    { 3, "東天紅", "ガリありの三人打ち",
      "ガリ牌のある三人打ちです。", "相手はCPUです。", 0, 0 },
    { 4, "通常ルール", "四人打ち・通常ルール",
      "四人打ちの通常ルールです。", "相手はCPUです。", 1, 9 },
    { 4, "四川血戦", "定缺と血戦の四人打ち",
      "定缺と血戦のある四人打ちです。", "相手はCPUです。", 0, 0 },
};
#define MODE_COUNT ((int)(sizeof(g_modes) / sizeof(g_modes[0])))
#define MODE_PER_PAGE 3
#define MODE_ROW_X 16
#define MODE_ROW_W 288
#define MODE_ROW_H 44
#define MODE_ROW_Y0 36
#define MODE_ROW_PITCH 50
#define MODE_ARROW_Y 196
#define MODE_ARROW_W 52
#define MODE_ARROW_H 32

/* 選択中の人数のモード一覧 (g_modes への添字) を out に書き件数を返す */
static int modes_for_players(int players, int *out)
{
    int i, n = 0;
    for (i = 0; i < MODE_COUNT; i++)
        if (g_modes[i].players == players) out[n++] = i;
    return n;
}

static int mode_pages(int players)
{
    int idx[MODE_COUNT];
    int n = modes_for_players(players, idx);
    return (n + MODE_PER_PAGE - 1) / MODE_PER_PAGE;
}

static void draw_modes_top(void)
{
    int idx[MODE_COUNT];
    int players = g_players_sel + 1;
    int n, sel;
    const ModeDef *m;
    if (players < 1) players = 1;
    if (players > 4) players = 4;
    n = modes_for_players(players, idx);
    sel = g_mode_sel;
    if (sel < 0) sel = 0;
    if (n <= 0) {
        m = &g_modes[0];
    } else {
        if (sel >= n) sel = n - 1;
        m = &g_modes[idx[sel]];
    }
    draw_background(400);
    draw_head_center(200, 30, 1.0f, COL_ACCENT, "%s", m->name);
    draw_text_center(200, 76, 0.6f, COL_WHITE, "%s", m->long1);
    if (m->long2[0])
        draw_text_center(200, 102, 0.6f, COL_WHITE, "%s", m->long2);
    draw_head_center(200, 140, 0.65f,
                     m->ready ? COL_PLATE_TEAL : COL_DIM_TEXT,
                     m->ready ? "遊べます" : "準備中");
    draw_text_center(200, 200, 0.5f, COL_WHITE,
                     "v" APP_VERSION " / B: 戻る");
    draw_text_center(200, 220, 0.45f, COL_WHITE, "FONT: %s", g_font_source);
}

static void draw_modes_bottom(void)
{
    int idx[MODE_COUNT];
    int players = g_players_sel + 1;
    int n, pages;
    if (players < 1) players = 1;
    if (players > 4) players = 4;
    n = modes_for_players(players, idx);
    pages = mode_pages(players);
    if (pages < 1) pages = 1;
    if (g_mode_page < 0) g_mode_page = 0;
    if (g_mode_page >= pages) g_mode_page = pages - 1;
    int i;
    draw_background(320);
    draw_back_button();
    draw_head_center(160, 6, 0.65f, COL_ACCENT, "%d人モード",
                     g_players_sel + 1);
    for (i = 0; i < MODE_PER_PAGE; i++) {
        int pos = g_mode_page * MODE_PER_PAGE + i;
        float y = MODE_ROW_Y0 + i * MODE_ROW_PITCH;
        const ModeDef *m;
        int sel;
        if (pos >= n) break;
        m = &g_modes[idx[pos]];
        sel = (pos == g_mode_sel);
        draw_plate(MODE_ROW_X, y, MODE_ROW_W, MODE_ROW_H, sel);
        if (!m->ready)
            C2D_DrawRectSolid(MODE_ROW_X, y, 0.5f, MODE_ROW_W, MODE_ROW_H,
                              C2D_Color32(0x00, 0x00, 0x00, 0x59));
        /* 象徴牌 (x=150) や「準備中」と重ならない幅に収める */
        draw_head_fit(MODE_ROW_X + 16, y + 5,
                      !m->ready ? 176.0f
                                : m->action == 0 ? 112.0f : 240.0f,
                      0.68f,
                      !m->ready ? COL_DIM_TEXT
                                : sel ? COL_ACCENT : COL_WHITE,
                      m->name);
        if (!m->ready)
            draw_text(MODE_ROW_X + 196, y + 9, 0.42f, COL_DIM_TEXT,
                      "準備中");
        draw_text(MODE_ROW_X + 16, y + 27, 0.42f, COL_DIM_TEXT, "%s",
                  m->desc);
        if (m->ready && m->action == 0) {
            /* 象徴牌 (使用色の1・3・5・7・9、字牌なら東南白發中)。
             * 対局モードだけに出す */
            static const int ranks[5] = { 0, 2, 4, 6, 8 };
            static const int honor_ranks[5] = { 9, 10, 13, 14, 15 };
            int k;
            for (k = 0; k < 5; k++)
                draw_tile_tex(150 + k * 23, y + 7, 20,
                              g_honors_mode ? honor_ranks[k] : ranks[k],
                              (MjSuit)g_suit_sel, 1, 0.0f, COL_WHITE, 0.0f);
            if (sel)
                draw_text(MODE_ROW_X + 262, y + 12, 0.6f, COL_PLATE_TEAL,
                          "＞");
        }
    }
    draw_page_arrow(16, MODE_ARROW_Y, MODE_ARROW_W, MODE_ARROW_H, -1,
                    pages <= 1);
    draw_page_arrow(252, MODE_ARROW_Y, MODE_ARROW_W, MODE_ARROW_H, 1,
                    pages <= 1);
    draw_page_dots(160, MODE_ARROW_Y + 8, g_mode_page, pages);
    draw_text_center(160, MODE_ARROW_Y + 24, 0.36f, COL_FAINT,
                     "L・Rでも送れる");
}

/* --- ローカル役56種 (雀魂14種+追加42種、役ごとに切り替え) --- */
/* han_class は絞り込み用: 1,2=その翻数 / 3=3翻以上(非役満) /
 * 13=役満。sim_only は2人清一色では成立せず点数計算のみの役。
 * オープンリーチとオープンダブルは同一トグル (MJ_LOCAL_OPEN_RIICHI)。
 * 真似満は未実装のため表に無い。 */
typedef struct {
    MjLocalMask bit;
    const char *name;
    const char *han;       /* 上画面の翻数表示 */
    const char *han_short; /* 一覧グリッド右端の短い翻数表示 */
    const char *desc1;
    const char *desc2;
    const char *example;   /* 成立例の牌列 (状況役は場面の文) */
    int han_class;
    int sim_only;
} LocalYakuDef;

static const LocalYakuDef g_local_defs[MJ_LOCAL_COUNT] = {
    { MJ_LOCAL_TSUBAME, "燕返し", "1翻", "1翻",
      "相手のリーチ宣言牌でロンすると成立します。",
      "宣言牌でロンされたリーチは不成立です。", "例: 相手の宣言牌でロンする場面", 1, 0 },
    { MJ_LOCAL_KANBURI, "槓振り", "1翻", "1翻",
      "相手がカンした直後の打牌でロンすると成立します。",
      "槍槓とは別の役です。", "例: 相手のカン直後の打牌でロン", 1, 0 },
    { MJ_LOCAL_SHIIN, "十二落抬", "1翻", "1翻",
      "4面子すべてを副露し、単騎待ちで和了します。",
      "暗槓が含まれる場合は成立しません。", "例: 副露4面子＋単騎待ち", 1, 0 },
    { MJ_LOCAL_SANRENKOU, "三連刻", "2翻", "2翻",
      "同色で連続する3つの刻子または槓子です。",
      "対々和・三暗刻とも複合します。", "例: 333・444・555＋789＋22", 2, 0 },
    { MJ_LOCAL_UUMENCHII, "五門斉", "2翻", "2翻",
      "萬子・筒子・索子・風牌・三元牌をすべて使います。",
      "点数計算のみ。2人清一色では成立しません。", "例: 123萬・456筒・789索・東東東・白白", 2, 1 },
    { MJ_LOCAL_ISSOKU, "一色三順", "3翻（鳴き2翻）", "3翻",
      "同色・同数の順子を3組作ります。",
      "一盃口とは複合しません。", "例: 345・345・345＋678＋99", 3, 0 },
    { MJ_LOCAL_IPPIN, "一筒摸月", "5翻", "5翻",
      "海底ツモの和了牌が一筒です。",
      "筒子選択時のみ。海底摸月とは複合しません。", "例: 海底ツモで一筒を引く場面", 3, 0 },
    { MJ_LOCAL_KYUUPIN, "九筒撈魚", "5翻", "5翻",
      "河底ロンの和了牌が九筒です。",
      "筒子選択時のみ。河底撈魚とは複合しません。", "例: 河底ロンで九筒で和了する場面", 3, 0 },
    { MJ_LOCAL_RENHOU, "人和", "役満", "役満",
      "子が第1ツモ前にロンすると成立します。",
      "途中で鳴き・暗槓が入ると成立しません。", "例: 子が第1ツモ前にロンする場面", 13, 0 },
    { MJ_LOCAL_DAISHARIN, "大車輪", "役満", "役満",
      "筒子2〜8の対子7組を門前で作ります。",
      "", "例: 22・33・44・55・66・77・88（筒子）", 13, 0 },
    { MJ_LOCAL_DAICHIKURIN, "大竹林", "役満", "役満",
      "索子2〜8の対子7組を門前で作ります。",
      "", "例: 22・33・44・55・66・77・88（索子）", 13, 0 },
    { MJ_LOCAL_DAISUURIN, "大数隣", "役満", "役満",
      "萬子2〜8の対子7組を門前で作ります。",
      "", "例: 22・33・44・55・66・77・88（萬子）", 13, 0 },
    { MJ_LOCAL_ISHINOU, "石の上にも三年", "役満", "役満",
      "ダブルリーチで海底摸月または河底撈魚です。",
      "", "例: ダブルリーチで海底摸月する場面", 13, 0 },
    { MJ_LOCAL_DAISHICHISEI, "大七星", "ダブル役満", "役満",
      "字牌7種すべての七対子を門前で作ります。",
      "点数計算のみ。2人清一色では成立しません。", "例: 東東・南南・西西・北北・白白・發發・中中", 13, 1 },
    { MJ_LOCAL_OPEN_RIICHI, "オープンリーチ", "2翻（ダブル3翻）", "2/3翻",
      "リーチ宣言時に手牌を公開します。",
      "ダブルは3翻。リーチしていない相手が振り込むと役満払いです。", "例: 手牌を公開してリーチ宣言する場面", 2, 0 },
    { MJ_LOCAL_RENKAIHOU, "連開花", "2翻", "2翻",
      "カンを2回以上連続して嶺上ツモで和了します。",
      "嶺上開花とは複合しません。", "例: 2回連続カンして嶺上ツモ和了", 2, 0 },
    { MJ_LOCAL_TOUKANHOU, "頭槓和", "役満", "役満",
      "第1巡にカンして嶺上ツモで和了します。",
      "天和・地和・人和とは複合しません。", "例: 第1巡にカンして嶺上ツモ和了", 13, 0 },
    { MJ_LOCAL_HACHIRENCHAN, "八連荘", "役満", "役満",
      "8連勝目の和了が役満になります。",
      "牌姿にかかわらず成立します。", "例: 8連勝目の和了（牌姿は問わない）", 13, 0 },
    { MJ_LOCAL_KEPPAIHOU, "欠牌和", "1翻", "1翻",
      "辺張・嵌張待ちで、待ち牌が3枚見えた和了です。",
      "待ち牌の見え枚数で判定します。", "例: 待ち牌が3枚見えた辺張・嵌張で和了", 1, 0 },
    { MJ_LOCAL_GOUSHIN, "五心通貫", "1翻", "1翻",
      "一気通貫を5の嵌張待ちで和了します。",
      "一気通貫と複合します。", "例: 123・46・789＋555＋22（5待ち）", 1, 0 },
    { MJ_LOCAL_TOIPUTAO, "推不倒", "1翻", "1翻",
      "上下逆にしても同じに見える牌のみで和了します。",
      "筒子・索子のみ成立します。", "例: 筒子123・456・888＋999＋55", 1, 0 },
    { MJ_LOCAL_CHOUPAIKOU, "跳牌刻", "2翻", "2翻",
      "1つ飛ばしの刻子・槓子を3組作ります。",
      "三連刻の兄弟役です。", "例: 333・555・777＋123＋99", 2, 0 },
    { MJ_LOCAL_SUJIPAIKOU, "筋牌刻", "2翻", "2翻",
      "筋（3つ飛ばし）の刻子・槓子を3組作ります。",
      "", "例: 111・444・777＋234＋99", 2, 0 },
    { MJ_LOCAL_CHOUSANKOU, "頂三刻", "2翻", "2翻",
      "1・5・9の刻子・槓子を3組作ります。",
      "", "例: 111・555・999＋234＋66", 2, 0 },
    { MJ_LOCAL_SUURENKOU, "四連刻", "役満", "役満",
      "同色で連続する刻子・槓子を4組作ります。",
      "三連刻の上位役です。", "例: 222・333・444・555＋99", 13, 0 },
    { MJ_LOCAL_ISSOKU_YONJUN, "一色四順", "役満", "役満",
      "同色・同数の順子を4組作ります。",
      "一色三順の上位役です。", "例: 345・345・345・345＋99", 13, 0 },
    { MJ_LOCAL_KINMONKYOU, "金門橋", "役満", "役満",
      "同色で123・345・567・789の4面子を作ります。",
      "", "例: 123・345・567・789＋55", 13, 0 },
    { MJ_LOCAL_HYAKUMANGOKU, "百万石", "役満", "役満",
      "萬子の清一色で、数字の合計が100以上です。",
      "萬子選択時のみ成立します。", "例: 萬子999・888・777・666＋55（合計100）", 13, 0 },
    { MJ_LOCAL_RYUUIISOURIN, "緑一色輪", "役満", "役満",
      "緑牌のみで、雀頭が五索の形です。",
      "索子選択時のみ成立します。", "例: 索子222・333・444・666＋55", 13, 0 },
    { MJ_LOCAL_JUNSEI_RYUU, "純正緑一色", "ダブル役満", "役満",
      "發を使わない緑一色です。",
      "索子選択時のみ成立します。", "例: 索子222・333・444・888＋66", 13, 0 },
    { MJ_LOCAL_TANFONHOU, "断紅和", "3翻（鳴き2翻）", "3翻",
      "赤色を含まない牌のみで和了します。",
      "筒子・索子のみ成立します。", "例: 索子222・333・444・666＋88", 3, 0 },
    { MJ_LOCAL_SHISANPUTA, "十三不塔", "役満", "役満",
      "配牌時に面子・搭子がなく、対子が1組だけです。",
      "点数計算のみ。", "例: 配牌に面子も搭子もなく対子1組", 13, 1 },
    { MJ_LOCAL_SHISANWUKAO, "十三無靠", "役満", "役満",
      "配牌時に面子・搭子・対子が一切ありません。",
      "点数計算のみ。", "例: 配牌がすべて異なる牌の場面", 13, 1 },
    { MJ_LOCAL_GOUPIN_KAIHOU, "五筒開花", "5翻", "5翻",
      "嶺上ツモの和了牌が五筒です。",
      "筒子選択時のみ成立します。", "例: 嶺上ツモで五筒を引いて和了", 3, 0 },
    { MJ_LOCAL_RYANSOU_CHANKAN, "二索槍槓", "5翻", "5翻",
      "二索で槍槓和了します。",
      "索子選択時のみ成立します。", "例: 二索で槍槓ロンする場面", 3, 0 },
    { MJ_LOCAL_KINKEI, "金鶏独立", "5翻", "5翻",
      "4面子を副露し、一索の単騎待ちで和了します。",
      "索子選択時のみ成立します。", "例: 副露4面子＋一索の単騎待ち（索子）", 3, 0 },
    { MJ_LOCAL_DOKUCHOU, "独釣寒江雪", "5翻", "5翻",
      "4面子を副露し、白の単騎待ちで和了します。",
      "点数計算のみ。", "例: 副露4面子＋白の単騎待ち", 3, 1 },
    { MJ_LOCAL_SANSHOKU_TSUUKAN, "三色通貫", "2翻（鳴き1翻）", "2翻",
      "3色で123・456・789の順子を1組ずつ作ります。",
      "点数計算のみ。", "例: 123萬・456筒・789索＋東東東＋白白", 2, 1 },
    { MJ_LOCAL_SANSHOKU_RENKOU, "三色連刻", "2翻", "2翻",
      "3色で連番の刻子・槓子を作ります。",
      "点数計算のみ。", "例: 111萬・222筒・333索＋456萬＋99萬", 2, 1 },
    { MJ_LOCAL_KYOUDONHOU, "鏡同和", "2翻", "2翻",
      "2色で同じ順子を2組ずつ作ります。",
      "点数計算のみ。", "例: 234筒・789筒・234索・789索＋55萬", 2, 1 },
    { MJ_LOCAL_RYAN_DOUKOU, "二同刻", "2翻", "2翻",
      "2色で同じ数字の刻子を2組ずつ作ります。",
      "点数計算のみ。", "例: 333萬・333筒・777萬・777筒＋55索", 2, 1 },
    { MJ_LOCAL_CHINPEIKOU, "清盃口", "4翻", "4翻",
      "二盃口を構成する2翼が同じ順子の形です。",
      "点数計算のみ。二盃口の置き換えです。", "例: 345萬・345萬・345筒・345筒＋99索", 3, 1 },
    { MJ_LOCAL_AKA_SANSHOKU, "赤ドラ三色", "2翻", "2翻",
      "赤5萬・赤5筒・赤5索をすべて使って和了します。",
      "点数計算のみ。", "例: 赤5萬・赤5筒・赤5索をすべて使う", 2, 1 },
    { MJ_LOCAL_SANGEN_CHIITOI, "三元七対子", "七対子+1翻", "+1翻",
      "白・發・中の対子をすべて含む七対子です。",
      "点数計算のみ。", "例: 白白・發發・中中＋22・33・44・55", 1, 1 },
    { MJ_LOCAL_SUUSHI_CHIITOI, "四喜七対子", "七対子+1翻", "+1翻",
      "東・南・西・北の対子をすべて含む七対子です。",
      "点数計算のみ。", "例: 東東・南南・西西・北北＋22・33・55", 1, 1 },
    { MJ_LOCAL_BENIKUJAKU, "紅孔雀", "役満", "役満",
      "索子1・5・7・9と中のみで和了します。",
      "点数計算のみ。", "例: 索子111・555・777・999＋中中", 13, 1 },
    { MJ_LOCAL_KOUITTEN, "紅一点", "役満", "役満",
      "緑牌と中のみで、中を含む和了です。",
      "点数計算のみ。", "例: 索子222・333・444・666＋中中", 13, 1 },
    { MJ_LOCAL_KUROISSHOKU, "黒一色", "役満", "役満",
      "筒子2・4・8と風牌のみで和了します。",
      "点数計算のみ。", "例: 筒子222・444・888＋東東東＋南南", 13, 1 },
    { MJ_LOCAL_TOUHOKU_SHINKANSEN, "東北新幹線", "役満", "役満",
      "東・北と一気通貫で作る門前役です。",
      "点数計算のみ。", "例: 東東東・北北＋123・456・789（索子）", 13, 1 },
    { MJ_LOCAL_TOUHOKU_JIDOUSHADOU, "東北自動車道", "役満", "役満",
      "筒子2・4・6と東・北のみで和了します。",
      "点数計算のみ。", "例: 筒子222・444・666＋東東東＋北北", 13, 1 },
    { MJ_LOCAL_KACHOU_FUUGETSU, "花鳥風月", "役満", "役満",
      "五筒・一索・風牌・一筒をすべて刻子にします。",
      "点数計算のみ。雀頭は自由です。", "例: 555筒・111索・東東東・111筒＋99萬", 13, 1 },
    { MJ_LOCAL_FUUKA_SETSUGETSU, "風花雪月", "役満", "役満",
      "風牌・五筒・白・一筒をすべて刻子にします。",
      "点数計算のみ。雀頭は自由です。", "例: 東東東・555筒・白白白・111筒＋99萬", 13, 1 },
    { MJ_LOCAL_AONODOMON, "青ノ洞門", "役満", "役満",
      "風牌1種と筒子2・4・8・發で作る対々和です。",
      "点数計算のみ。", "例: 筒子222・444・888＋東東東＋發發", 13, 1 },
    { MJ_LOCAL_NANBOKU_SENSOU, "南北戦争", "役満", "役満",
      "南・北の刻子と、1861・1865の並びで作ります。",
      "点数計算のみ。", "例: 南南南・北北北＋1861・1865（同色）", 13, 1 },
    { MJ_LOCAL_SHICHISEI_WUKAO, "七星無靠", "5翻", "5翻",
      "数牌7種と字牌7種、すべて異なる14枚です。",
      "点数計算のみ。", "例: 数牌7種＋字牌7種、すべて異なる14枚", 3, 1 },
    { MJ_LOCAL_SOURYUU, "双竜争珠", "5翻", "5翻",
      "萬子・索子で同じ順子2組ずつ、雀頭は筒子です。",
      "点数計算のみ。", "例: 234萬・789萬・234索・789索＋55筒", 3, 1 },
};

static int local_yaku_count(void)
{
    int i, n = 0;
    for (i = 0; i < MJ_LOCAL_COUNT; i++)
        if (g_local_yaku_mask & g_local_defs[i].bit) n++;
    return n;
}

static int custom_enabled_count(void)
{
    int i, n = 0;
    for (i = 0; i < g_custom_count; i++)
        if (g_custom_yaku[i].enabled) n++;
    return n;
}
/* 一覧の総数と使用中数 (既存56種+自作。「作る」行は含めない) */
static int local_total_count(void) { return MJ_LOCAL_COUNT + g_custom_count; }
static int local_inuse_count(void)
{
    return local_yaku_count() + custom_enabled_count();
}

static void local_yaku_set_mask(MjLocalMask mask)
{
    mask &= MJ_LOCAL_ALL;
    if (g_local_yaku_mask == mask) return;
    g_local_yaku_mask = mask;
    settings_save();
}

/* 絞り込みチップ */
enum {
    LOCAL_FILTER_ALL = 0,   /* すべて */
    LOCAL_FILTER_IN_USE,    /* 使用中 */
    LOCAL_FILTER_HAN12,     /* 1〜2翻 */
    LOCAL_FILTER_HAN3P,     /* 3翻以上 (役満を除く) */
    LOCAL_FILTER_YAKUMAN,   /* 役満 */
    LOCAL_FILTER_SIM,       /* 点数計算のみ */
    LOCAL_FILTER_CUSTOM,    /* 自作 */
    LOCAL_FILTER_COUNT
};
static const char *const g_local_filter_names[LOCAL_FILTER_COUNT] = {
    "すべて", "使用中", "1〜2翻", "3翻以上", "役満", "点数計算のみ", "自作"
};
static int g_local_filter = LOCAL_FILTER_ALL;
static int g_local_page = 0;    /* 絞り込み後一覧のページ */

#define LOCAL_PER_PAGE 12       /* 2列x6行 */

static int local_filter_match(int def_idx)
{
    const LocalYakuDef *d;
    if (def_idx < 0 || def_idx >= MJ_LOCAL_COUNT) return 0;
    d = &g_local_defs[def_idx];
    switch (g_local_filter) {
    case LOCAL_FILTER_IN_USE:  return !!(g_local_yaku_mask & d->bit);
    case LOCAL_FILTER_HAN12:   return d->han_class == 1 || d->han_class == 2;
    case LOCAL_FILTER_HAN3P:   return d->han_class == 3;
    case LOCAL_FILTER_YAKUMAN: return d->han_class == 13;
    case LOCAL_FILTER_SIM:     return d->sim_only;
    case LOCAL_FILTER_CUSTOM:  return 0;
    default:                   return 1;
    }
}

/*
 * 一覧の通し番号 (entry): 0..55=既存56種、56..56+件数-1=自作、
 * 56+件数=「＋ 自作役を作る」行。「作る」行は「すべて」「自作」
 * の絞り込みでのみ出す。マイナス翻の自作役は「すべて」「使用中」
 * 「自作」に出る (マイナス専用タブは設けない)。
 */
static int local_entry_is_custom(int idx)
{
    return idx >= MJ_LOCAL_COUNT && idx < MJ_LOCAL_COUNT + g_custom_count;
}
static int local_entry_is_create(int idx)
{
    return idx == MJ_LOCAL_COUNT + g_custom_count;
}
static int local_entry_total(void)
{
    return MJ_LOCAL_COUNT + g_custom_count + 1;
}
/* 2人清一色では成立し得ない条件を含む自作役か (点数計算のみ判定)。
 * 国士無双・字牌を含む・2色以上・字牌の特定牌を含む、のいずれか。 */
static int custom_yaku_sim_only(const CustomYaku *y)
{
    int i;
    for (i = 0; i < y->cond_count && i < CUSTOM_YAKU_MAX_CONDS; i++) {
        const CustomCond *c = &y->conds[i];
        if (c->type == CUSTOM_COND_FORM && c->p1 == 2) return 1;
        if (c->type == CUSTOM_COND_HONORS && c->p1 == 1) return 1;
        if (c->type == CUSTOM_COND_SUIT_COUNT && c->p1 >= 2) return 1;
        if (c->type == CUSTOM_COND_TILE_INCLUDE &&
            c->p1 >= 27 && c->p2 == 1) return 1;
    }
    return 0;
}
static int local_entry_match(int idx)
{
    const CustomYaku *y;
    if (idx < 0 || idx >= local_entry_total()) return 0;
    if (local_entry_is_create(idx))
        return g_local_filter == LOCAL_FILTER_ALL ||
               g_local_filter == LOCAL_FILTER_CUSTOM;
    if (!local_entry_is_custom(idx)) return local_filter_match(idx);
    y = &g_custom_yaku[idx - MJ_LOCAL_COUNT];
    switch (g_local_filter) {
    case LOCAL_FILTER_IN_USE:  return y->enabled;
    case LOCAL_FILTER_HAN12:
        return y->yakuman_mult == 0 && y->han >= 1 && y->han <= 2;
    case LOCAL_FILTER_HAN3P:
        return y->yakuman_mult == 0 && y->han >= 3;
    case LOCAL_FILTER_YAKUMAN: return y->yakuman_mult > 0;
    case LOCAL_FILTER_SIM:     return custom_yaku_sim_only(y);
    case LOCAL_FILTER_CUSTOM:  return 1;
    default:                   return 1;
    }
}

/* 絞り込み後の件数と、pos 番目 (0始まり) の通し番号 */
static int local_filtered_count(void)
{
    int i, n = 0;
    for (i = 0; i < local_entry_total(); i++)
        if (local_entry_match(i)) n++;
    return n;
}
static int local_filtered_at(int pos)
{
    int i, n = 0;
    if (pos < 0) return -1;
    for (i = 0; i < local_entry_total(); i++) {
        if (!local_entry_match(i)) continue;
        if (n == pos) return i;
        n++;
    }
    return -1;
}
/* 選択中の行が絞り込み後一覧の何番目か (出ていなければ -1) */
static int local_sel_pos(void)
{
    int i, n = 0;
    for (i = 0; i < local_entry_total(); i++) {
        if (!local_entry_match(i)) continue;
        if (i == g_local_sel) return n;
        n++;
    }
    return -1;
}
static int local_page_count(void)
{
    int n = local_filtered_count();
    int pages = (n + LOCAL_PER_PAGE - 1) / LOCAL_PER_PAGE;
    return pages < 1 ? 1 : pages;
}
/* 選択とページを絞り込み後一覧に収める。
 * 選択が一覧から消えていたら prefer_pos の位置 (無ければ先頭) へ移す。 */
static void local_ensure_sel(int prefer_pos)
{
    int count = local_filtered_count();
    int pos = local_sel_pos();
    if (count <= 0) {
        g_local_page = 0;
        return;
    }
    if (pos < 0) {
        if (prefer_pos < 0) prefer_pos = 0;
        if (prefer_pos >= count) prefer_pos = count - 1;
        g_local_sel = local_filtered_at(prefer_pos);
        pos = prefer_pos;
    }
    g_local_page = pos / LOCAL_PER_PAGE;
}
static void local_set_filter(int filter)
{
    if (filter < 0 || filter >= LOCAL_FILTER_COUNT) return;
    g_local_filter = filter;
    local_ensure_sel(0);
}
/* ページ送り (循環)。選択はそのページの先頭へ移す */
static void local_goto_page(int page)
{
    int pages = local_page_count();
    int idx;
    page = ((page % pages) + pages) % pages;
    g_local_page = page;
    idx = local_filtered_at(page * LOCAL_PER_PAGE);
    if (idx >= 0) g_local_sel = idx;
}
/* 表示中 (絞り込み後) の役だけをまとめて ON/OFF する。
 * 既存役はマスク、自作役は enabled を書き換えて保存する。 */
static void local_set_filtered(int on)
{
    MjLocalMask bits = 0;
    int i, pos = local_sel_pos(), changed = 0;
    for (i = 0; i < MJ_LOCAL_COUNT; i++)
        if (local_filter_match(i)) bits |= g_local_defs[i].bit;
    local_yaku_set_mask(on ? (g_local_yaku_mask | bits)
                           : (g_local_yaku_mask & ~bits));
    for (i = 0; i < g_custom_count; i++) {
        if (!local_entry_match(MJ_LOCAL_COUNT + i)) continue;
        if (g_custom_yaku[i].enabled != on) {
            g_custom_yaku[i].enabled = on;
            changed = 1;
        }
    }
    if (changed) {
        g_custom_gen++;
        if (!custom_yaku_save_file(g_custom_yaku, g_custom_count))
            snprintf(g_local_msg, sizeof(g_local_msg),
                     "自作役の保存に失敗しました");
    }
    local_ensure_sel(pos);
}


/* --- ルール設定 --- */
/*
 * 項目7件を3件/ページで出す。プリセット帯 (標準/硬派/インフレ/カスタム)
 * は使用色以外の6項目に効く。値を個別に変えると自動でカスタム表示。
 * 青天井・赤ドラは歯車設定と同じ変数を共有する。
 */
#define RULE_COUNT 16
#define RULE_PER_PAGE 3
#define RULE_ROW_X 16
#define RULE_ROW_W 288
#define RULE_ROW_H 38
#define RULE_ROW_Y0 62
#define RULE_ROW_PITCH 42
#define RULE_SEG_X 128
#define RULE_SEG_W 168
#define PRESET_Y 32
#define PRESET_H 24
#define RULE_FOOT_Y 194
#define RULE_START_X 68
#define RULE_START_W 184
#define RULE_START_H 34

typedef struct {
    const char *name;
    int opt_count;
    const char *opts[5];
    const char *desc1;
    const char *desc2;
    const char *desc3;
} RuleDef;

static const RuleDef g_rule_defs[RULE_COUNT] = {
    { "使用色", 4, { "萬", "筒", "索", "字" },
      "使う牌の種類です。萬・筒・索は1色36枚、",
      "字は字牌7種だけになります。",
      "索子では緑一色も狙えます。" },
    { "鳴き", 3, { "あり", "暗槓のみ", "なし" },
      "全員対象です。暗槓のみはポン・チー・",
      "大明槓・加槓ができず、なしはカンも",
      "できません。" },
    { "ドラ表示", 3, { "なし", "1枚", "2枚" },
      "開始時にめくるドラ表示牌の枚数です。",
      "なしでは裏ドラ・カンドラもありません。",
      "カンで1組ずつ増えます。" },
    { "赤ドラ", 5, { "なし", "1枚", "2枚", "3枚", "4枚" },
      "赤5の枚数です。", "赤5はドラとして1翻増えます。", "" },
    { "青天井", 2, { "OFF", "ON" },
      "満貫で打ち切らず、翻ごとに点数が",
      "倍々になります。初期点は100万点です。", "" },
    { "和了縛り", 5, { "なし", "1翻", "2翻", "満貫", "役満" },
      "役の翻数（ドラを除く）が足りないと",
      "和了できません。1色の試練では通常の",
      "和了は満貫以上で、主に効くのは役満縛りです。" },
    { "ローカル役", 1, { "個別設定" },
      "ローカル役を役ごとに切り替えます。",
      "自作役の作成と編集もここから行えます。",
      "点数計算にも同じ設定が効きます。" },
    { "対局の長さ", 4, { "1局", "東風", "半荘", "エンドレス" },
      "東風は東4まで、半荘は南4までです。",
      "エンドレスは飛びなしで続き、",
      "結果画面からいつでも終局できます。" },
    { "飛び", 2, { "あり", "なし" },
      "ありでは持ち点がマイナスになると",
      "その時点で終局します。なしでは",
      "マイナスのまま対局が続きます。" },
    { "ドラ増殖", 2, { "OFF", "ON" },
      "局が進むごとに開始時のドラ表示が",
      "1枚ずつ増えます。開始時は最大4枚、",
      "カンドラで最大5組まで増えます。" },
    { "祝儀", 2, { "OFF", "ON" },
      "一発・裏ドラ・赤ドラで各1枚、",
      "役満で10枚の祝儀が付きます。",
      "1枚2000点を点数に合算します。" },
    { "各種の最大枚数", 1, { "枚" },
      "同じ牌が何枚まであるかです。",
      "左右で1枚ずつ変えられます。",
      "数牌は3〜16枚、字牌は4〜16枚です。" },
    { "CPUの強さ", 5, { "和了禁", "入門", "普通", "上級", "鬼" },
      "入門はシャンテンだけで降りません。",
      "上級はドラ保持と打点、鬼は待ち読みと",
      "危険度推定まで。和了禁は絶対に和了しません。" },
    { "リプレイ保存", 2, { "手動", "自動" },
      "対局を牌譜としてSDへ保存します。",
      "自動は終局時に保存し、手動は終局画面で",
      "選んだ時だけ保存します。最大1024件です。" },
    { "アシスト理由", 3, { "なし", "簡易", "詳しく" },
      "おすすめ切りの理由の表示量です。",
      "受け入れ・危険度・ドラ保持などを",
      "アシストパネルに出します。" },
    { "北抜きドラ", 2, { "OFF", "ON" },
      "3人対局だけのルールです。北を抜くと",
      "ドラ1枚として数え、嶺上牌を引きます。",
      "抜いた北へのロンもあります。" },
};

/* プリセット値 (鳴き/ドラ表示/赤ドラ/青天井/和了縛り/長さ/飛びなし/
 * ドラ増殖/祝儀)。ローカル役は標準・硬派で全OFF、インフレで全ON。
 * 個別に変えるとカスタム表示になる。 */
static const int g_presets[3][9] = {
    { MJG_NAKI_ARI, 1, 1, 0, MJG_SHIBARI_1HAN,
      MJG_LENGTH_TONPU, 0, 0, 0 },                       /* 標準 */
    { MJG_NAKI_ANKAN_ONLY, 0, 0, 0, MJG_SHIBARI_MANGAN,
      MJG_LENGTH_HANCHAN, 0, 0, 0 },                     /* 硬派 */
    { MJG_NAKI_ARI, 2, 4, 1, MJG_SHIBARI_NONE,
      MJG_LENGTH_TONPU, 1, 1, 1 },                       /* インフレ */
};
static const MjLocalMask g_preset_local_masks[3] = {
    0, 0, MJ_LOCAL_ALL
};
static const char *const g_preset_names[4] = {
    "標準", "硬派", "インフレ", "カスタム"
};

static int rule_value(int row)
{
    switch (row) {
    case 0: return g_honors_mode ? 3 : g_suit_sel;
    case 1: return g_rule_naki;
    case 2: return g_rule_dora;
    case 3: return g_aka_count;
    case 4: return g_aotenjou;
    case 5: return g_rule_shibari;
    case 7: return g_rule_length;
    case 8: return g_rule_tobi_nashi;
    case 9: return g_rule_dora_growth;
    case 10: return g_rule_shugi;
    case 11: return g_honors_mode ? g_copies_honors : g_copies_suit;
    case 12: return cpu_level_sel();
    case 13: return g_replay_autosave;
    case 14: return g_assist_reason;
    case 15: return g_rule_kita;
    default: return 0;   /* ローカル役は個別設定画面で変更する */
    }
}

static void rule_set_value(int row, int val)
{
    int count = g_rule_defs[row].opt_count;
    /* 字牌選択時は赤ドラが無関係なので変更させない */
    if (g_honors_mode && row == 3) return;
    /* 3人・4人では使用色・各種枚数・リプレイ保存は無関係。
     * 北抜きは3人だけ。 */
    if (g_rules_players >= 3 && (row == 0 || row == 11 || row == 13))
        return;
    if (g_rules_players != 3 && row == 15) return;
    /* 各種の最大枚数はステッパー (左右で1枚ずつ、範囲で止まる) */
    if (row == 11) {
        int lo = g_honors_mode ? 4 : 3;
        if (val < lo) val = lo;
        if (val > 16) val = 16;
        if (g_honors_mode) g_copies_honors = val;
        else g_copies_suit = val;
        settings_save();
        return;
    }
    if (val < 0) val = 0;
    if (val >= count) val = count - 1;
    switch (row) {
    case 0:
        if (val == 3) g_honors_mode = 1;
        else { g_honors_mode = 0; g_suit_sel = val; }
        break;
    case 1: g_rule_naki = val; break;
    case 2: g_rule_dora = val; break;
    case 3: g_aka_count = val; break;
    case 4: g_aotenjou = val; break;
    case 5: g_rule_shibari = val; break;
    case 7: g_rule_length = val; break;
    case 8: g_rule_tobi_nashi = val; break;
    case 9: g_rule_dora_growth = val; break;
    case 10: g_rule_shugi = val; break;
    case 12: g_cpu_level = g_cpu_level_by_sel[val]; break;
    case 13: g_replay_autosave = val; break;
    case 14: g_assist_reason = val; break;
    case 15: g_rule_kita = val; break;
    default: return;     /* ローカル役は個別設定画面で変更する */
    }
    settings_save();
}

/* 現在値がどのプリセットか (3=カスタム)。使用色は対象外 */
static int preset_current(void)
{
    int p;
    for (p = 0; p < 3; p++) {
        if (g_rule_naki == g_presets[p][0] &&
            g_rule_dora == g_presets[p][1] &&
            g_aka_count == g_presets[p][2] &&
            g_aotenjou == g_presets[p][3] &&
            g_rule_shibari == g_presets[p][4] &&
            g_rule_length == g_presets[p][5] &&
            g_rule_tobi_nashi == g_presets[p][6] &&
            g_rule_dora_growth == g_presets[p][7] &&
            g_rule_shugi == g_presets[p][8] &&
            g_local_yaku_mask == g_preset_local_masks[p])
            return p;
    }
    return 3;
}

static void preset_apply(int p)
{
    if (p < 0 || p > 2) return;
    g_rule_naki = g_presets[p][0];
    g_rule_dora = g_presets[p][1];
    g_aka_count = g_presets[p][2];
    g_aotenjou = g_presets[p][3];
    g_rule_shibari = g_presets[p][4];
    g_rule_length = g_presets[p][5];
    g_rule_tobi_nashi = g_presets[p][6];
    g_rule_dora_growth = g_presets[p][7];
    g_rule_shugi = g_presets[p][8];
    g_local_yaku_mask = g_preset_local_masks[p];
    settings_save();
}

static void draw_rules_top(void)
{
    const RuleDef *d = &g_rule_defs[g_rules_sel];
    draw_background(400);
    draw_head(24, 16, 0.65f, COL_ACCENT, "%s",
              g_rules_players == 3 ? "3人・通常ルール" :
              g_rules_players == 4 ? "4人・通常ルール" : "1色の試練");
    draw_text(196, 18, 0.55f, COL_PLATE_TEAL, "%s",
              g_preset_names[preset_current()]);
    draw_plate(24, 48, 352, 104, 0);
    draw_head(40, 58, 0.6f, COL_ACCENT, "%s", d->name);
    if (g_honors_mode && g_rules_sel == 3) {
        draw_text(40, 86, 0.55f, COL_WHITE,
                  "字牌だけのため、赤ドラはありません。");
    } else {
        draw_text(40, 86, 0.55f, COL_WHITE, "%s", d->desc1);
        if (d->desc2[0])
            draw_text(40, 110, 0.55f, COL_WHITE, "%s", d->desc2);
        if (d->desc3[0])
            draw_text(40, 134, 0.55f, COL_WHITE, "%s", d->desc3);
    }
    draw_text_fit(24, 166, 352, 0.5f, COL_DIM_TEXT,
                  "適用中のルールは下画面で変更できます");
    {
        char buf[192];
        char local_buf[32];
        char copies_buf[40];
        snprintf(copies_buf, sizeof(copies_buf), "・各種%d枚",
                 g_honors_mode ? g_copies_honors : g_copies_suit);
        if (local_inuse_count() > 0)
            snprintf(local_buf, sizeof(local_buf), " / ローカル%d/%d種",
                     local_inuse_count(), local_total_count());
        else
            local_buf[0] = '\0';
        snprintf(buf, sizeof(buf),
                 "%s%s / %s / 飛び%s / 鳴き%s / ドラ%s%s / 赤%s / 縛り%s%s%s%s",
                 g_honors_mode ? "字牌だけ"
                               : suit_name_jp((MjSuit)g_suit_sel),
                 (!g_honors_mode && g_copies_suit == 4) ? ""
                                                        : copies_buf,
                 g_rule_defs[7].opts[g_rule_length],
                 g_rule_defs[8].opts[g_rule_tobi_nashi],
                 g_rule_defs[1].opts[g_rule_naki],
                 g_rule_defs[2].opts[g_rule_dora],
                 g_rule_dora_growth ? "+増殖" : "",
                 g_honors_mode ? "なし"
                               : g_rule_defs[3].opts[g_aka_count],
                 g_rule_defs[5].opts[g_rule_shibari],
                 g_aotenjou ? " / 青天井" : "",
                 g_rule_shugi ? " / 祝儀" : "",
                 local_buf);
        {
            char cpu_buf[64];
            snprintf(cpu_buf, sizeof(cpu_buf), "CPU %s / リプレイ%s保存",
                     cpu_level_name(g_cpu_level),
                     g_replay_autosave ? "自動" : "手動");
            draw_text_fit(24, 206, 352, 0.42f, COL_DIM_TEXT, cpu_buf);
        }
        draw_text_fit(24, 190, 352, 0.5f, COL_WHITE, buf);
    }
    draw_text(24, 224, 0.42f, COL_FAINT, "上画面は説明、下画面は操作です");
}

static void draw_rules_bottom(void)
{
    int page = g_rules_page;
    int pages = (RULE_COUNT + RULE_PER_PAGE - 1) / RULE_PER_PAGE;
    int i, p;
    draw_background(320);
    draw_back_button();
    draw_head_center(160, 6, 0.65f, COL_ACCENT, "ルール設定");
    draw_plate(248, 6, 60, 22, 0);
    draw_text_center(278, 10, 0.42f, COL_WHITE, "初期化 Y");
    /* プリセット帯 */
    draw_plate(16, PRESET_Y, 288, PRESET_H, 0);
    for (p = 0; p < 4; p++) {
        float x = 20 + p * 71;
        int sel = (preset_current() == p);
        if (sel) {
            C2D_DrawRectSolid(x, PRESET_Y + 2, 0.5f, 68, 20,
                              COL_PLATE_TEAL_DIM);
            C2D_DrawRectSolid(x, PRESET_Y + 2, 0.5f, 68, 1, COL_PLATE_TEAL);
            C2D_DrawRectSolid(x, PRESET_Y + PRESET_H - 3, 0.5f, 68, 1,
                              COL_PLATE_TEAL);
        }
        draw_text_center(x + 34, PRESET_Y + 5, 0.48f,
                         sel ? COL_ACCENT : COL_WHITE, "%s",
                         g_preset_names[p]);
    }
    /* ルール行 (3件/ページ) */
    for (i = 0; i < RULE_PER_PAGE; i++) {
        int row = page * RULE_PER_PAGE + i;
        float y = RULE_ROW_Y0 + i * RULE_ROW_PITCH;
        const RuleDef *d;
        int val, k;
        float seg_w;
        if (row >= RULE_COUNT) break;
        d = &g_rule_defs[row];
        val = rule_value(row);
        {
            int row_disabled = (g_honors_mode && row == 3) ||
                (g_rules_players >= 3 &&
                 (row == 0 || row == 11 || row == 13)) ||
                (g_rules_players != 3 && row == 15);
        draw_plate(RULE_ROW_X, y, RULE_ROW_W, RULE_ROW_H,
                   g_rules_focus == i && g_rules_sel == row);
        draw_head(RULE_ROW_X + 14, y + 10, 0.6f,
                  row_disabled ? COL_DIM_TEXT : COL_WHITE,
                  "%s", d->name);
        if (row == 6) {
            /* ローカル役は使用中の種類数と個別設定への入口を出す */
            C2D_DrawRectSolid(RULE_SEG_X, y + 7, 0.5f, RULE_SEG_W - 2, 24,
                              COL_PLATE_TEAL_DIM);
            C2D_DrawRectSolid(RULE_SEG_X, y + 7, 0.5f, RULE_SEG_W - 2, 1,
                              COL_PLATE_TEAL);
            C2D_DrawRectSolid(RULE_SEG_X, y + 30, 0.5f, RULE_SEG_W - 2, 1,
                              COL_PLATE_TEAL);
            draw_text_center(RULE_SEG_X + (RULE_SEG_W - 2) / 2.0f, y + 11,
                             0.48f, COL_ACCENT, "%d/%d種 個別設定 ＞",
                             local_inuse_count(), local_total_count());
            continue;
        }
        if (row == 11) {
            /* 各種の最大枚数: [-] [N枚] [+] ステッパー */
            float bw = (float)RULE_SEG_W / 3.0f;
            int k2;
            for (k2 = 0; k2 < 3; k2++) {
                float x = RULE_SEG_X + k2 * bw;
                if (k2 == 1) {
                    C2D_DrawRectSolid(x, y + 7, 0.5f, bw - 2, 24,
                                      COL_PLATE_TEAL_DIM);
                    C2D_DrawRectSolid(x, y + 7, 0.5f, bw - 2, 1,
                                      COL_PLATE_TEAL);
                    C2D_DrawRectSolid(x, y + 30, 0.5f, bw - 2, 1,
                                      COL_PLATE_TEAL);
                }
            }
            draw_text_center(RULE_SEG_X + bw / 2.0f, y + 11, 0.48f,
                             COL_WHITE, "−");
            draw_text_center(RULE_SEG_X + bw * 1.5f, y + 11, 0.48f,
                             COL_ACCENT, "%d枚", val);
            draw_text_center(RULE_SEG_X + bw * 2.5f, y + 11, 0.48f,
                             COL_WHITE, "＋");
            continue;
        }
        seg_w = (float)RULE_SEG_W / d->opt_count;
        for (k = 0; k < d->opt_count; k++) {
            float x = RULE_SEG_X + k * seg_w;
            int sel = (val == k) && !row_disabled;
            if (sel) {
                C2D_DrawRectSolid(x, y + 7, 0.5f, seg_w - 2, 24,
                                  COL_PLATE_TEAL_DIM);
                C2D_DrawRectSolid(x, y + 7, 0.5f, seg_w - 2, 1,
                                  COL_PLATE_TEAL);
                C2D_DrawRectSolid(x, y + 30, 0.5f, seg_w - 2, 1,
                                  COL_PLATE_TEAL);
            }
            draw_text_center(x + (seg_w - 2) / 2.0f, y + 11, 0.48f,
                             sel ? COL_ACCENT
                                 : row_disabled
                                       ? COL_DIM_TEXT : COL_WHITE,
                             "%s", d->opts[k]);
        }
        }
    }
    /* フッタ: ◀ 対局開始 ▶ (カーソルはこの順にページ内をループ) */
    draw_page_arrow(16, RULE_FOOT_Y, 44, RULE_START_H, -1, pages <= 1);
    draw_page_arrow(260, RULE_FOOT_Y, 44, RULE_START_H, 1, pages <= 1);
    if (g_rules_focus == 3 || g_rules_focus == 5) {
        float fx = g_rules_focus == 3 ? 16 : 260;
        C2D_DrawRectSolid(fx, RULE_FOOT_Y, 0.5f, 44, 2, COL_PLATE_TEAL);
        C2D_DrawRectSolid(fx, RULE_FOOT_Y + RULE_START_H - 2, 0.5f, 44, 2,
                          COL_PLATE_TEAL);
        C2D_DrawRectSolid(fx, RULE_FOOT_Y, 0.5f, 2, RULE_START_H,
                          COL_PLATE_TEAL);
        C2D_DrawRectSolid(fx + 42, RULE_FOOT_Y, 0.5f, 2, RULE_START_H,
                          COL_PLATE_TEAL);
    }
    draw_plate(RULE_START_X, RULE_FOOT_Y, RULE_START_W, RULE_START_H,
               g_rules_focus == 4);
    draw_text_center(160, RULE_FOOT_Y + 8, 0.6f, COL_ACCENT,
                     "対局開始 (START)");
    draw_text_center(160, 230, 0.36f, COL_FAINT, "%d / %d", page + 1, pages);
}

/* ローカル役の個別設定 (ルール設定の「ローカル役」行から開く)。
 * 下画面 (320x240) の配置:
 *   見出し y6 / 絞り込みチップ6個 y30 h20 / 表示中ON・OFF y54 h20
 *   一覧 2列x6行 (1ページ12種) y78 から行ピッチ21・高さ19
 *   フッタ ◀▶ y204 h28、中央にページドット
 * 上画面は選択中の役の説明と成立例。 */
#define LOCAL_GRID_X0 12
#define LOCAL_GRID_X1 162
#define LOCAL_GRID_W 146
#define LOCAL_GRID_Y0 78
#define LOCAL_GRID_H 19
#define LOCAL_GRID_PITCH 21
#define LOCAL_CHIP_Y 30
#define LOCAL_CHIP_H 20
#define LOCAL_ALL_Y 54
#define LOCAL_ALL_H 20
#define LOCAL_FOOT_Y 204
#define LOCAL_FOOT_H 28
#define LOCAL_ARROW_W 44
/* チップの x と幅 (7個で x4..316 に収める) */
static const float g_local_chip_x[LOCAL_FILTER_COUNT] = {
    4, 46, 88, 136, 188, 222, 284
};
static const float g_local_chip_w[LOCAL_FILTER_COUNT] = {
    40, 40, 46, 50, 32, 60, 32
};

/* 中央寄せ+幅フィット描画 (実体は結果画面の部品群にある) */
static void draw_text_center_fit(float cx, float y, float max_w,
                                 float scale, u32 color, const char *str);


/* --- 自作役の保存・読み込み・表示部品 --- */
#define CUSTOM_YAKU_PATH     "sdmc:/3ds/mahjong-3ds/custom_yaku.txt"
#define CUSTOM_YAKU_TMP_PATH "sdmc:/3ds/mahjong-3ds/custom_yaku.txt.tmp"

/* 一時ファイルへ書いてからリネームする (書き込み中の電源断対策)。
 * custom_yaku_serialize は書いたバイト数 (失敗時0以下) を返す前提。 */
static int custom_yaku_save_file(const CustomYaku *arr, int count)
{
    static char buf[32768];
    int len;
    FILE *f;
    if (count < 0) count = 0;
    if (count > CUSTOM_YAKU_MAX) count = CUSTOM_YAKU_MAX;
    len = custom_yaku_serialize(arr, count, buf, sizeof(buf));
    if (len <= 0) return 0;
    if (len >= (int)sizeof(buf)) len = (int)sizeof(buf) - 1;
    mkdir("sdmc:/3ds", 0777);
    mkdir(SETTINGS_DIR, 0777);
    f = fopen(CUSTOM_YAKU_TMP_PATH, "wb");
    if (!f) return 0;
    if (fwrite(buf, 1, (size_t)len, f) != (size_t)len) {
        fclose(f);
        remove(CUSTOM_YAKU_TMP_PATH);
        return 0;
    }
    if (fclose(f) != 0) {
        remove(CUSTOM_YAKU_TMP_PATH);
        return 0;
    }
    remove(CUSTOM_YAKU_PATH);
    return rename(CUSTOM_YAKU_TMP_PATH, CUSTOM_YAKU_PATH) == 0;
}

/* 起動時読み込み。壊れた役は custom_yaku_parse が読み飛ばす前提。
 * 念のため範囲外の値はここでも丸め、不正な役は使用しない状態で残す。 */
static void custom_yaku_load_file(void)
{
    static char buf[65537];
    FILE *f;
    size_t n;
    int i, count;
    g_custom_count = 0;
    f = fopen(CUSTOM_YAKU_PATH, "rb");
    if (!f) return;
    n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    count = custom_yaku_parse(buf, g_custom_yaku, CUSTOM_YAKU_MAX);
    if (count < 0) count = 0;
    if (count > CUSTOM_YAKU_MAX) count = CUSTOM_YAKU_MAX;
    for (i = 0; i < count; i++) {
        CustomYaku *y = &g_custom_yaku[i];
        y->name[sizeof(y->name) - 1] = '\0';
        y->enabled = y->enabled ? 1 : 0;
        if (y->cond_count < 0) y->cond_count = 0;
        if (y->cond_count > CUSTOM_YAKU_MAX_CONDS)
            y->cond_count = CUSTOM_YAKU_MAX_CONDS;
        if (y->example_win < 0 || y->example_win >= 14)
            y->example_win = -1;
        if (!custom_yaku_valid(y)) y->enabled = 0;
    }
    g_custom_count = count;
    g_custom_gen++;
}

/* 翻数ラベル ("-1翻" / "3翻" / "ダブル役満" など) */
static void custom_han_label(const CustomYaku *y, char *buf, size_t size)
{
    if (y->yakuman_mult > 0) {
        const char *pre = y->yakuman_mult == 2 ? "ダブル"
                        : y->yakuman_mult == 3 ? "トリプル"
                        : y->yakuman_mult == 4 ? "四倍" : "";
        if (y->yakuman_mult >= 5)
            snprintf(buf, size, "%d倍役満", y->yakuman_mult);
        else
            snprintf(buf, size, "%s役満", pre);
    } else {
        snprintf(buf, size, "%d翻", y->han);
    }
}
#define COL_MINUS C2D_Color32(0xFF, 0x70, 0x70, 0xFF)

/* UTF-8の1文字のバイト数 */
static int utf8_len(unsigned char c)
{
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

/*
 * 説明文の折り返し描画。行分けは文字列が変わった時だけ計算して
 * キャッシュする (毎フレーム全文字を測らないため)。
 */
static void draw_wrapped_text(float x, float y, float max_w, float scale,
                              u32 color, const char *str, int max_lines,
                              float pitch)
{
    static char cache_src[512];
    static float cache_w = 0, cache_scale = 0;
    static int cache_starts[8];
    static int cache_lines = 0, cache_max_lines = 0;
    char line[512];
    int i;
    if (!str) return;
    if (max_lines > 8) max_lines = 8;
    if (strcmp(cache_src, str) != 0 || cache_w != max_w ||
        cache_scale != scale || cache_max_lines != max_lines) {
        int pos = 0, len = (int)strlen(str);
        snprintf(cache_src, sizeof(cache_src), "%s", str);
        cache_w = max_w;
        cache_scale = scale;
        cache_max_lines = max_lines;
        cache_lines = 0;
        while (pos < len && cache_lines < max_lines) {
            int start = pos, last = pos;
            cache_starts[cache_lines++] = start;
            while (pos < len) {
                int cl = utf8_len((unsigned char)str[pos]);
                char tmp[512];
                int tl = pos + cl - start;
                if (str[pos] == '\n') { pos++; last = pos; break; }
                if (tl >= (int)sizeof(tmp)) break;
                memcpy(tmp, str + start, (size_t)tl);
                tmp[tl] = '\0';
                if (text_width(scale, tmp) > max_w && pos > start)
                    break;
                pos += cl;
                last = pos;
            }
            if (pos == start) pos += utf8_len((unsigned char)str[pos]);
            else if (last > start && str[last - 1] != '\n') pos = last;
            /* 行頭の空白は落とす */
            while (pos < len && (str[pos] == ' ' || str[pos] == '\n'))
                pos++;
        }
    }
    for (i = 0; i < cache_lines; i++) {
        int start = cache_starts[i];
        int end = (i + 1 < cache_lines) ? cache_starts[i + 1]
                                        : (int)strlen(str);
        int tl = end - start;
        while (tl > 0 && (str[start + tl - 1] == ' ' ||
                          str[start + tl - 1] == '\n'))
            tl--;
        if (tl >= (int)sizeof(line)) tl = (int)sizeof(line) - 1;
        memcpy(line, str + start, (size_t)tl);
        line[tl] = '\0';
        draw_text_fit(x, y + i * pitch, max_w, scale, color, line);
    }
}

/* 成立例手牌14枚を描く。和了牌 (example_win) を光らせる。
 * 例が無ければ「成立例なし」と描いて0を返す。 */
static int draw_custom_example(float x, float y, const CustomYaku *yaku)
{
    int i, ok = 1;
    float tw = 22.0f, pitch = 23.0f;
    for (i = 0; i < 14; i++)
        if (yaku->example[i] < 0 || yaku->example[i] > 33) ok = 0;
    if (!ok) {
        draw_text(x, y + 4, 0.48f, COL_DIM_TEXT, "成立例なし");
        return 0;
    }
    for (i = 0; i < 14; i++)
        draw_sim_tile(x + i * pitch, y, tw, yaku->example[i], 0, 0,
                      i == yaku->example_win, 1);
    return 1;
}

/* チェックボックス (✔/✖ は図形描画。フォントに無い字のため) */
static void draw_checkbox(float bx, float by, int on)
{
    u32 mark = on ? COL_ACCENT : COL_FAINT;
    C2D_DrawRectSolid(bx, by, 0.5f, 12, 1, mark);
    C2D_DrawRectSolid(bx, by + 11, 0.5f, 12, 1, mark);
    C2D_DrawRectSolid(bx, by, 0.5f, 1, 12, mark);
    C2D_DrawRectSolid(bx + 11, by, 0.5f, 1, 12, mark);
    if (on) {
        C2D_DrawLine(bx + 2, by + 6, mark, bx + 5, by + 9, mark,
                     2.0f, 0.5f);
        C2D_DrawLine(bx + 5, by + 9, mark, bx + 10, by + 2, mark,
                     2.0f, 0.5f);
    } else {
        C2D_DrawLine(bx + 3, by + 3, mark, bx + 9, by + 9, mark,
                     2.0f, 0.5f);
        C2D_DrawLine(bx + 9, by + 3, mark, bx + 3, by + 9, mark,
                     2.0f, 0.5f);
    }
}

static void draw_local_rules_top(void)
{
    int count = local_filtered_count();
    char buf[160];
    draw_background(400);
    draw_head(24, 16, 0.65f, COL_ACCENT, "ローカル役 個別設定");
    snprintf(buf, sizeof(buf), "使用中 %d/%d種",
             local_inuse_count(), local_total_count());
    draw_text(376 - text_width(0.55f, buf), 18, 0.55f,
              COL_PLATE_TEAL, "%s", buf);
    draw_plate(24, 48, 352, 122, 0);
    if (count <= 0 || g_local_sel < 0 ||
        g_local_sel >= local_entry_total()) {
        /* 使用中が空など、絞り込み結果が無い場合 */
        draw_head_fit(40, 58, 320, 0.6f, COL_ACCENT,
                      "該当する役がありません");
        draw_text_fit(40, 92, 320, 0.5f, COL_WHITE,
                      "絞り込みを「すべて」に戻してください。");
    } else if (local_entry_is_create(g_local_sel)) {
        draw_head_fit(40, 56, 320, 0.6f, COL_ACCENT, "＋ 自作役を作る");
        if (g_custom_count >= CUSTOM_YAKU_MAX) {
            draw_text_fit(40, 92, 320, 0.5f, COL_MINUS,
                          "自作役は32件までです。これ以上作れません。");
            draw_text_fit(40, 116, 320, 0.5f, COL_WHITE,
                          "不要な自作役を削除してください。");
        } else {
            draw_text_fit(40, 92, 320, 0.5f, COL_WHITE,
                          "条件を最大4つまで組み合わせて役を作ります。");
            draw_text_fit(40, 116, 320, 0.5f, COL_WHITE,
                          "マイナス翻や役満にもできます。");
            snprintf(buf, sizeof(buf), "自作役は現在 %d/%d件です。",
                     g_custom_count, CUSTOM_YAKU_MAX);
            draw_text_fit(40, 140, 320, 0.5f, COL_DIM_TEXT, buf);
        }
    } else if (local_entry_is_custom(g_local_sel)) {
        const CustomYaku *y = &g_custom_yaku[g_local_sel - MJ_LOCAL_COUNT];
        char han[32], desc[384];
        custom_han_label(y, han, sizeof(han));
        draw_custom_name_fit(40, 52, 238, 0.6f, COL_ACCENT, y->name);
        /* 「自作」バッジ */
        C2D_DrawRectSolid(286, 54, 0.5f, 34, 18, COL_PLATE_TEAL_DIM);
        draw_text_center(303, 57, 0.4f, COL_WHITE, "自作");
        draw_text(40, 78, 0.52f,
                  y->han < 0 ? COL_MINUS
                  : y->enabled ? COL_ACCENT : COL_DIM_TEXT,
                  "%s", han);
        draw_text(40 + text_width(0.52f, han) + 10, 78, 0.52f,
                  y->enabled ? COL_ACCENT : COL_DIM_TEXT,
                  "/ %s", y->enabled ? "使用する" : "使用しない");
        custom_yaku_describe(y, desc, sizeof(desc));
        draw_wrapped_text(40, 102, 320, 0.46f, COL_WHITE, desc, 2, 19);
        if (draw_custom_example(40, 132, y))
            draw_text(40, 162, 0.34f, COL_FAINT,
                      "成立例（光っている牌が和了牌）");
    } else {
        const LocalYakuDef *d = &g_local_defs[g_local_sel];
        int on = !!(g_local_yaku_mask & d->bit);
        draw_head_fit(40, 56, 320, 0.6f, COL_ACCENT, d->name);
        draw_text_fit(40, 82, 244, 0.52f,
                      d->han_class < 0 ? COL_MINUS
                      : on ? COL_ACCENT : COL_DIM_TEXT,
                      d->han);
        draw_text(292, 82, 0.52f, on ? COL_ACCENT : COL_DIM_TEXT,
                  "%s", on ? "使用する" : "使用しない");
        draw_text_fit(40, 104, 320, 0.5f, COL_WHITE, d->desc1);
        if (d->desc2[0])
            draw_text_fit(40, 124, 320, 0.5f, COL_WHITE, d->desc2);
        draw_text_fit(40, 146, 320, 0.46f, COL_PLATE_TEAL, d->example);
    }
    snprintf(buf, sizeof(buf),
             "絞り込み: %s (%d件) / %d/%dページ",
             g_local_filter_names[g_local_filter], count,
             g_local_page + 1, local_page_count());
    draw_text_fit(24, 178, 352, 0.48f, COL_DIM_TEXT, buf);
    if (g_local_msg[0]) {
        draw_text_fit(24, 198, 352, 0.48f, COL_MINUS, g_local_msg);
    } else if (local_entry_is_custom(g_local_sel)) {
        draw_text_fit(24, 198, 352, 0.48f, COL_WHITE,
                      "十字キーで選択、Aで切り替え、Xで編集");
    } else if (local_entry_is_create(g_local_sel)) {
        draw_text_fit(24, 198, 352, 0.48f, COL_WHITE,
                      "Aで自作役の編集画面を開きます");
    } else {
        draw_text_fit(24, 198, 352, 0.48f, COL_WHITE,
                      "十字キーで選択、Aで切り替え、L・Rでページ送り");
    }
    draw_text(24, 220, 0.42f, COL_FAINT,
              "Bでルール設定へ戻る / STARTでそのまま対局開始");
}

static void draw_local_rules_bottom(void)
{
    int i, count = local_filtered_count();
    int pages = local_page_count();
    int any_on = 0, any_off = 0;
    char buf[32];
    draw_background(320);
    draw_back_button();
    draw_head_center(160, 6, 0.65f, COL_ACCENT, "ローカル役");
    draw_plate(248, 6, 60, 22, 0);
    snprintf(buf, sizeof(buf), "%d/%d種",
             local_inuse_count(), local_total_count());
    draw_text_center_fit(278, 10, 54, 0.42f, COL_WHITE, buf);
    /* 絞り込みチップ */
    for (i = 0; i < LOCAL_FILTER_COUNT; i++) {
        float x = g_local_chip_x[i], w = g_local_chip_w[i];
        int sel = (g_local_filter == i);
        draw_plate(x, LOCAL_CHIP_Y, w, LOCAL_CHIP_H, sel);
        if (sel)
            C2D_DrawRectSolid(x + 2, LOCAL_CHIP_Y + 2, 0.5f, w - 4,
                              LOCAL_CHIP_H - 4, COL_PLATE_TEAL_DIM);
        draw_text_center_fit(x + w / 2.0f, LOCAL_CHIP_Y + 4, w - 6,
                             0.42f, sel ? COL_ACCENT : COL_WHITE,
                             g_local_filter_names[i]);
    }
    /* すべてON/OFF は表示中 (絞り込み後) の役だけに効く */
    for (i = 0; i < local_entry_total(); i++) {
        int on;
        if (!local_entry_match(i) || local_entry_is_create(i)) continue;
        on = local_entry_is_custom(i)
           ? g_custom_yaku[i - MJ_LOCAL_COUNT].enabled
           : !!(g_local_yaku_mask & g_local_defs[i].bit);
        if (on) any_on = 1; else any_off = 1;
    }
    draw_plate(LOCAL_GRID_X0, LOCAL_ALL_Y, LOCAL_GRID_W, LOCAL_ALL_H,
               any_on && !any_off ? 0 : !any_on && any_off);
    draw_text_center(LOCAL_GRID_X0 + LOCAL_GRID_W / 2.0f, LOCAL_ALL_Y + 4,
                     0.46f, COL_WHITE, "表示中をすべてOFF");
    draw_plate(LOCAL_GRID_X1, LOCAL_ALL_Y, LOCAL_GRID_W, LOCAL_ALL_H,
               any_on && !any_off);
    draw_text_center(LOCAL_GRID_X1 + LOCAL_GRID_W / 2.0f, LOCAL_ALL_Y + 4,
                     0.46f, COL_WHITE, "表示中をすべてON");
    /* 一覧 (このページの12件まで。既存・自作・「作る」行が混ざる) */
    for (i = 0; i < LOCAL_PER_PAGE; i++) {
        int pos = g_local_page * LOCAL_PER_PAGE + i;
        int idx = local_filtered_at(pos);
        float x, y;
        int on;
        if (idx < 0) break;
        x = (i % 2) ? LOCAL_GRID_X1 : LOCAL_GRID_X0;
        y = LOCAL_GRID_Y0 + (i / 2) * LOCAL_GRID_PITCH;
        if (local_entry_is_create(idx)) {
            int full = g_custom_count >= CUSTOM_YAKU_MAX;
            draw_plate(x, y, LOCAL_GRID_W, LOCAL_GRID_H,
                       g_local_sel == idx);
            draw_text_center_fit(x + LOCAL_GRID_W / 2.0f, y + 2,
                                 LOCAL_GRID_W - 10, 0.44f,
                                 full ? COL_FAINT : COL_PLATE_TEAL,
                                 full ? "自作役は上限です（32件）"
                                      : "＋ 自作役を作る");
            continue;
        }
        on = local_entry_is_custom(idx)
           ? g_custom_yaku[idx - MJ_LOCAL_COUNT].enabled
           : !!(g_local_yaku_mask & g_local_defs[idx].bit);
        draw_plate(x, y, LOCAL_GRID_W, LOCAL_GRID_H, g_local_sel == idx);
        if (on) {
            C2D_DrawRectSolid(x + 2, y + 2, 0.5f, LOCAL_GRID_W - 4,
                              LOCAL_GRID_H - 4, COL_PLATE_TEAL_DIM);
        }
        draw_checkbox(x + 8, y + 3, on);
        if (local_entry_is_custom(idx)) {
            const CustomYaku *cy = &g_custom_yaku[idx - MJ_LOCAL_COUNT];
            char han[32];
            float hw, badge_x;
            custom_han_label(cy, han, sizeof(han));
            hw = text_width(0.4f, han);
            badge_x = x + LOCAL_GRID_W - 8 - hw - 26;
            draw_custom_name_fit(x + 28, y + 2,
                                 badge_x - (x + 28) - 4, 0.44f,
                                 on ? COL_ACCENT : COL_DIM_TEXT, cy->name);
            /* 「自作」バッジ + 翻数 (マイナスは赤系) */
            C2D_DrawRectSolid(badge_x, y + 3, 0.5f, 22, 13,
                              COL_PLATE_TEAL_DIM);
            draw_text_center(badge_x + 11, y + 4, 0.34f, COL_WHITE,
                             "自作");
            draw_text(x + LOCAL_GRID_W - 6 - hw, y + 3, 0.4f,
                      cy->han < 0 ? COL_MINUS
                      : on ? COL_ACCENT : COL_FAINT, "%s", han);
        } else {
            draw_text_fit(x + 28, y + 2, LOCAL_GRID_W - 62, 0.44f,
                          on ? COL_ACCENT : COL_DIM_TEXT,
                          g_local_defs[idx].name);
            /* 右端に翻数 */
            {
                const char *hs = g_local_defs[idx].han_short;
                float hw = text_width(0.4f, hs);
                draw_text(x + LOCAL_GRID_W - 6 - hw, y + 3, 0.4f,
                          on ? COL_ACCENT : COL_FAINT, "%s", hs);
            }
        }
    }
    if (count <= 0)
        draw_text_center(160, LOCAL_GRID_Y0 + 30, 0.46f, COL_DIM_TEXT,
                         "該当する役がありません");
    /* フッタ: ◀ ページドット ▶ */
    draw_page_arrow(12, LOCAL_FOOT_Y, LOCAL_ARROW_W, LOCAL_FOOT_H, -1,
                    pages <= 1);
    draw_page_arrow(264, LOCAL_FOOT_Y, LOCAL_ARROW_W, LOCAL_FOOT_H, 1,
                    pages <= 1);
    draw_page_dots(160, LOCAL_FOOT_Y + 9, g_local_page, pages);
}

/* --- 自作役の編集画面 --- */
/*
 * 下画面: 名前 / 翻数 / 条件1〜4 の行 + 保存・削除・戻るボタン。
 * 条件行でAを押すと種類の一覧が開き、◀▶で選択中のパラメータを
 * 変更する。パラメータの切り替えはY (またはパラメータ部分をタップ)。
 * Xで条件を削除する。上画面は役名・説明・成立例のプレビューで、
 * 条件を変えるたびに成立例を探索し直す。
 */
#define CEDIT_ROW_X 12
#define CEDIT_ROW_W 296
#define CEDIT_ROW_H 24
#define CEDIT_ROW_Y0 34
#define CEDIT_ROW_PITCH 27
#define CEDIT_BTN_Y 202
#define CEDIT_BTN_H 30
#define CEDIT_BTN_W 96

static CustomYaku g_cedit;
static int g_cedit_idx = -1;       /* 編集中の自作役 (-1=新規) */
static int g_cedit_focus = 0;      /* 0名前 1翻数 2..5条件 6保存 7削除 8戻る */
static int g_cedit_param[4];       /* 条件ごとの選択中パラメータ (0/1) */
static int g_cedit_pick = -1;      /* 種類一覧を開いている条件 (-1=なし) */
static int g_cedit_pick_sel = 0;
static int g_cedit_confirm_delete = 0;
static int g_cedit_example_found = 0;
static char g_cedit_msg[128] = "";

static int cond_param_count(int type)
{
    switch (type) {
    case CUSTOM_COND_SHUNTSU_COUNT:
    case CUSTOM_COND_PON_COUNT:
    case CUSTOM_COND_ANKOU_COUNT:
    case CUSTOM_COND_KAN_COUNT:
    case CUSTOM_COND_NUMBER_TOTAL:
    case CUSTOM_COND_TILE_INCLUDE:
    case CUSTOM_COND_SUIT_COUNT:
    case CUSTOM_COND_MELD_COUNT:
        return 2;
    case CUSTOM_COND_RIICHI:
        return 0;
    default:
        return 1;
    }
}

static void cond_default(CustomCond *c, int type)
{
    c->type = type;
    c->p1 = 0;
    c->p2 = 0;
    switch (type) {
    case CUSTOM_COND_SHUNTSU_COUNT: c->p1 = 2; break;
    case CUSTOM_COND_PON_COUNT:     c->p1 = 2; break;
    case CUSTOM_COND_ANKOU_COUNT:   c->p1 = 1; break;
    case CUSTOM_COND_KAN_COUNT:     c->p1 = 1; break;
    case CUSTOM_COND_SAME_SHUNTSU:  c->p1 = 2; break;
    case CUSTOM_COND_CONSEC_PON:    c->p1 = 2; break;
    case CUSTOM_COND_NUMBER_TOTAL:  c->p1 = 10; c->p2 = 6; break;
    case CUSTOM_COND_TILE_INCLUDE:  c->p1 = 0; c->p2 = 1; break;
    case CUSTOM_COND_HONORS:        c->p1 = 1; break;
    case CUSTOM_COND_SUIT_COUNT:    c->p1 = 2; break;
    case CUSTOM_COND_TSUMO_RON:     c->p1 = 1; break;
    case CUSTOM_COND_MENZEN:        c->p1 = 1; break;
    case CUSTOM_COND_MELD_COUNT:    c->p1 = 1; break;
    case CUSTOM_COND_RIICHI:        c->p1 = 1; break;
    case CUSTOM_COND_WAIT:          c->p1 = 2; break;
    default: break;
    }
}

static void cond_param_label(const CustomCond *c, int which,
                             char *buf, size_t size)
{
    static const char *const form_names[3] = {
        "通常形", "七対子", "国士無双"
    };
    static const char *const range_names[7] = {
        "偶数のみ", "奇数のみ", "2〜8のみ", "1・9のみ",
        "3〜7のみ", "1〜5のみ", "5〜9のみ"
    };
    static const char *const wait_names[5] = {
        "単騎", "双碰", "両面", "辺張", "嵌張"
    };
    static const char *const situation_names[4] = {
        "海底", "河底", "嶺上開花", "一発"
    };
    buf[0] = '\0';
    if (which == 1) {
        switch (c->type) {
        case CUSTOM_COND_NUMBER_TOTAL:
            snprintf(buf, size, "%d枚%s",
                     c->p2 < 0 ? -c->p2 : c->p2,
                     c->p2 < 0 ? "以下" : "以上");
            break;
        case CUSTOM_COND_TILE_INCLUDE:
            snprintf(buf, size, "%s", c->p2 ? "含む" : "含まない");
            break;
        default:
            snprintf(buf, size, "%s", c->p2 ? "ちょうど" : "以上");
            break;
        }
        return;
    }
    switch (c->type) {
    case CUSTOM_COND_FORM:
        snprintf(buf, size, "%s",
                 form_names[c->p1 >= 0 && c->p1 < 3 ? c->p1 : 0]);
        break;
    case CUSTOM_COND_SAME_SHUNTSU:
    case CUSTOM_COND_CONSEC_PON:
        snprintf(buf, size, "%d組", c->p1);
        break;
    case CUSTOM_COND_NUMBER_RANGE:
        snprintf(buf, size, "%s",
                 range_names[c->p1 >= 0 && c->p1 < 7 ? c->p1 : 0]);
        break;
    case CUSTOM_COND_NUMBER_TOTAL:
        if (c->p1 == 10) snprintf(buf, size, "1・9合計");
        else snprintf(buf, size, "%dの牌", c->p1);
        break;
    case CUSTOM_COND_TILE_INCLUDE:
        snprintf(buf, size, "%s",
                 c->p1 >= 0 && c->p1 <= 33 ? sim_tile_name(c->p1) : "?");
        break;
    case CUSTOM_COND_HONORS:
        snprintf(buf, size, "%s", c->p1 ? "含む" : "含まない");
        break;
    case CUSTOM_COND_SUIT_COUNT:
        snprintf(buf, size, "%d色", c->p1);
        break;
    case CUSTOM_COND_TSUMO_RON:
        snprintf(buf, size, "%s", c->p1 ? "ツモのみ" : "ロンのみ");
        break;
    case CUSTOM_COND_MENZEN:
        snprintf(buf, size, "%s", c->p1 ? "門前のみ" : "鳴き必須");
        break;
    case CUSTOM_COND_MELD_COUNT:
        snprintf(buf, size, "%d面子", c->p1);
        break;
    case CUSTOM_COND_WAIT:
        snprintf(buf, size, "%s",
                 wait_names[c->p1 >= 0 && c->p1 < 5 ? c->p1 : 0]);
        break;
    case CUSTOM_COND_SITUATION:
        snprintf(buf, size, "%s",
                 situation_names[c->p1 >= 0 && c->p1 < 4 ? c->p1 : 0]);
        break;
    case CUSTOM_COND_EXISTING_YAKU:
        if (c->p1 >= 100 && c->p1 < 100 + MJ_LOCAL_COUNT)
            snprintf(buf, size, "%s", g_local_defs[c->p1 - 100].name);
        else if (c->p1 >= 0 && c->p1 < 30)
            snprintf(buf, size, "%s", yaku_name(1u << c->p1));
        else
            snprintf(buf, size, "?");
        break;
    default:
        snprintf(buf, size, "%d", c->p1);
        break;
    }
}

static int wrap_range(int v, int lo, int hi, int delta)
{
    int n = hi - lo + 1;
    v = (v - lo + delta) % n;
    if (v < 0) v += n;
    return lo + v;
}

/* パラメータを delta だけ進める (端では循環する) */
static void cond_adjust(CustomCond *c, int which, int delta)
{
    if (which == 1) {
        if (c->type == CUSTOM_COND_NUMBER_TOTAL) {
            /* p2: 正=その枚数以上、負=その枚数以下。0は飛ばす */
            int seq[28], i, idx = 0;
            for (i = 0; i < 14; i++) seq[i] = -(14 - i);
            for (i = 0; i < 14; i++) seq[14 + i] = i + 1;
            for (i = 0; i < 28; i++)
                if (seq[i] == c->p2) idx = i;
            c->p2 = seq[wrap_range(idx, 0, 27, delta)];
        } else {
            c->p2 = wrap_range(c->p2, 0, 1, delta);
        }
        return;
    }
    switch (c->type) {
    case CUSTOM_COND_FORM:
        c->p1 = wrap_range(c->p1, 0, 2, delta); break;
    case CUSTOM_COND_SHUNTSU_COUNT:
    case CUSTOM_COND_PON_COUNT:
    case CUSTOM_COND_ANKOU_COUNT:
    case CUSTOM_COND_KAN_COUNT:
    case CUSTOM_COND_MELD_COUNT:
        c->p1 = wrap_range(c->p1, 0, 4, delta); break;
    case CUSTOM_COND_SAME_SHUNTSU:
    case CUSTOM_COND_CONSEC_PON:
        c->p1 = wrap_range(c->p1, 2, 4, delta); break;
    case CUSTOM_COND_NUMBER_RANGE:
        c->p1 = wrap_range(c->p1, 0, 6, delta); break;
    case CUSTOM_COND_NUMBER_TOTAL:
        c->p1 = wrap_range(c->p1, 1, 10, delta); break;
    case CUSTOM_COND_TILE_INCLUDE:
        c->p1 = wrap_range(c->p1, 0, 33, delta); break;
    case CUSTOM_COND_HONORS:
    case CUSTOM_COND_TSUMO_RON:
    case CUSTOM_COND_MENZEN:
        c->p1 = wrap_range(c->p1, 0, 1, delta); break;
    case CUSTOM_COND_SUIT_COUNT:
        c->p1 = wrap_range(c->p1, 1, 3, delta); break;
    case CUSTOM_COND_WAIT:
        c->p1 = wrap_range(c->p1, 0, 4, delta); break;
    case CUSTOM_COND_SITUATION:
        c->p1 = wrap_range(c->p1, 0, 3, delta); break;
    case CUSTOM_COND_EXISTING_YAKU: {
        /* 一般役0..29 → ローカル役100..155 の順に循環 */
        int idx = c->p1 >= 100 ? 30 + (c->p1 - 100) : c->p1;
        idx = wrap_range(idx, 0, 30 + MJ_LOCAL_COUNT - 1, delta);
        c->p1 = idx < 30 ? idx : 100 + (idx - 30);
        break;
    }
    default:
        break;
    }
}

/* 翻数ステッパー: -12..-1, 1..12, 役満x1..x4 を一列で循環 */
static int cedit_han_index(void)
{
    if (g_cedit.yakuman_mult > 0)
        return 23 + g_cedit.yakuman_mult;
    if (g_cedit.han < 0) return g_cedit.han + 12;
    return 11 + g_cedit.han;
}
static void cedit_han_step(int delta)
{
    int idx = wrap_range(cedit_han_index(), 0, 27, delta);
    if (idx < 12) {
        g_cedit.han = idx - 12;
        g_cedit.yakuman_mult = 0;
    } else if (idx < 24) {
        g_cedit.han = idx - 11;
        g_cedit.yakuman_mult = 0;
    } else {
        g_cedit.han = 0;
        g_cedit.yakuman_mult = idx - 23;
    }
}

static int cedit_example_valid(const CustomYaku *y)
{
    int i;
    for (i = 0; i < 14; i++)
        if (y->example[i] < 0 || y->example[i] > 33) return 0;
    return 1;
}

/* 条件変更のたびに成立例を探索し直す。見つからなくても保存はできる */
static void cedit_refresh_example(int keep_if_fail)
{
    CustomYaku tmp;
    int i;
    if (g_cedit.cond_count <= 0) {
        for (i = 0; i < 14; i++) g_cedit.example[i] = -1;
        g_cedit.example_win = -1;
        g_cedit_example_found = 0;
        return;
    }
    tmp = g_cedit;
    if (custom_yaku_find_example(&g_cedit, g_suit_sel, &tmp)) {
        memcpy(g_cedit.example, tmp.example, sizeof(g_cedit.example));
        g_cedit.example_win = tmp.example_win;
        g_cedit_example_found = cedit_example_valid(&g_cedit);
    } else if (!keep_if_fail) {
        for (i = 0; i < 14; i++) g_cedit.example[i] = -1;
        g_cedit.example_win = -1;
        g_cedit_example_found = 0;
    } else {
        g_cedit_example_found = cedit_example_valid(&g_cedit);
    }
}

static void enter_custom_editor(int idx)
{
    int i;
    g_cedit_idx = idx;
    if (idx >= 0 && idx < g_custom_count) {
        g_cedit = g_custom_yaku[idx];
    } else {
        g_cedit_idx = -1;
        memset(&g_cedit, 0, sizeof(g_cedit));
        g_cedit.han = 1;
        g_cedit.enabled = 1;
        for (i = 0; i < 14; i++) g_cedit.example[i] = -1;
        g_cedit.example_win = -1;
    }
    g_cedit_focus = 0;
    g_cedit_pick = -1;
    g_cedit_confirm_delete = 0;
    g_cedit_msg[0] = '\0';
    /* 将来版のファイル等、不明な条件を含む役はその旨を出す
     * (削除はできるが、そのままでは保存できない) */
    for (i = 0; i < g_cedit.cond_count; i++) {
        if (g_cedit.conds[i].type < 0 ||
            g_cedit.conds[i].type >= CUSTOM_COND_COUNT)
            snprintf(g_cedit_msg, sizeof(g_cedit_msg),
                     "不明な条件が含まれています");
    }
    for (i = 0; i < 4; i++) g_cedit_param[i] = 0;
    cedit_refresh_example(1);
    g_ui = UI_CUSTOM_EDIT;
}

/* UTF-8で max_chars 文字までに切り詰める */
static void utf8_truncate_chars(char *str, int max_chars)
{
    int pos = 0, chars = 0;
    while (str[pos] && chars < max_chars) {
        pos += utf8_len((unsigned char)str[pos]);
        chars++;
    }
    str[pos] = '\0';
}
static void cedit_edit_name(void)
{
    SwkbdState swkbd;
    char buf[64];
    SwkbdButton button;
    int len;
    swkbdInit(&swkbd, SWKBD_TYPE_NORMAL, 2, 10);
    swkbdSetFeatures(&swkbd, SWKBD_PREDICTIVE_INPUT); /* 漢字変換 */
    swkbdSetHintText(&swkbd, "役名（最大10文字、空でも可）");
    if (g_cedit.name[0])
        swkbdSetInitialText(&swkbd, g_cedit.name);
    button = swkbdInputText(&swkbd, buf, sizeof(buf));
    if (button == SWKBD_BUTTON_LEFT) return;  /* 取消 */
    buf[sizeof(buf) - 1] = '\0';
    /* 前後の空白と改行を落とす */
    len = (int)strlen(buf);
    while (len > 0 && (buf[len - 1] == ' ' || buf[len - 1] == '\n' ||
                       buf[len - 1] == '\r' || buf[len - 1] == '\t'))
        buf[--len] = '\0';
    {
        char *p = buf;
        while (*p == ' ' || *p == '\t') p++;
        if (p != buf) memmove(buf, p, strlen(p) + 1);
    }
    for (len = 0; buf[len]; len++)
        if (buf[len] == '\n' || buf[len] == '\r' || buf[len] == '\t')
            buf[len] = ' ';
    utf8_truncate_chars(buf, 10);
    snprintf(g_cedit.name, sizeof(g_cedit.name), "%s", buf);
    g_cedit_msg[0] = '\0';
}

static int custom_name_taken(const char *name, int exclude_idx)
{
    int i;
    for (i = 0; i < g_custom_count; i++) {
        if (i == exclude_idx) continue;
        if (strcmp(g_custom_yaku[i].name, name) == 0) return 1;
    }
    return 0;
}

/* 空なら「自作役N」を自動で付け、同名なら末尾に番号を付ける */
static void cedit_resolve_name(CustomYaku *y)
{
    char cand[64];
    int n;
    if (!y->name[0]) {
        for (n = 1; n < 1000; n++) {
            snprintf(cand, sizeof(cand), "自作役%d", n);
            if (!custom_name_taken(cand, g_cedit_idx)) break;
        }
        snprintf(y->name, sizeof(y->name), "%s", cand);
        return;
    }
    if (!custom_name_taken(y->name, g_cedit_idx)) return;
    for (n = 2; n < 100; n++) {
        char base[64], suffix[8];
        snprintf(suffix, sizeof(suffix), "%d", n);
        snprintf(base, sizeof(base), "%s", y->name);
        utf8_truncate_chars(base, 10 - (int)strlen(suffix));
        snprintf(cand, sizeof(cand), "%s%s", base, suffix);
        if (!custom_name_taken(cand, g_cedit_idx)) break;
    }
    snprintf(y->name, sizeof(y->name), "%s", cand);
}

static void cedit_return_to_list(int sel_entry)
{
    g_local_sel = sel_entry;
    if (!local_entry_match(g_local_sel))
        g_local_filter = LOCAL_FILTER_CUSTOM;
    local_ensure_sel(0);
    g_ui = UI_LOCAL_RULES;
}

static void cedit_save(void)
{
    CustomYaku cand[CUSTOM_YAKU_MAX];
    CustomYaku y = g_cedit;
    int cnt = g_custom_count, sel;
    if (y.cond_count <= 0) {
        snprintf(g_cedit_msg, sizeof(g_cedit_msg),
                 "条件を1つ以上追加してください");
        return;
    }
    cedit_resolve_name(&y);
    if (!custom_yaku_valid(&y)) {
        snprintf(g_cedit_msg, sizeof(g_cedit_msg),
                 "この条件では保存できません");
        return;
    }
    memcpy(cand, g_custom_yaku, sizeof(cand));
    if (g_cedit_idx < 0) {
        if (cnt >= CUSTOM_YAKU_MAX) {
            snprintf(g_cedit_msg, sizeof(g_cedit_msg),
                     "自作役は32件までです");
            return;
        }
        cand[cnt++] = y;
        sel = MJ_LOCAL_COUNT + cnt - 1;
    } else {
        cand[g_cedit_idx] = y;
        sel = MJ_LOCAL_COUNT + g_cedit_idx;
    }
    if (!custom_yaku_save_file(cand, cnt)) {
        snprintf(g_cedit_msg, sizeof(g_cedit_msg),
                 "保存に失敗しました");
        return;
    }
    memcpy(g_custom_yaku, cand, sizeof(g_custom_yaku));
    g_custom_count = cnt;
    g_custom_gen++;
    g_local_msg[0] = '\0';
    cedit_return_to_list(sel);
}

static void cedit_delete(void)
{
    CustomYaku cand[CUSTOM_YAKU_MAX];
    int cnt = 0, i, sel;
    if (g_cedit_idx < 0) return;
    for (i = 0; i < g_custom_count; i++)
        if (i != g_cedit_idx) cand[cnt++] = g_custom_yaku[i];
    if (!custom_yaku_save_file(cand, cnt)) {
        snprintf(g_cedit_msg, sizeof(g_cedit_msg),
                 "削除の保存に失敗しました");
        g_cedit_confirm_delete = 0;
        return;
    }
    memcpy(g_custom_yaku, cand, sizeof(g_custom_yaku));
    g_custom_count = cnt;
    g_custom_gen++;
    g_local_msg[0] = '\0';
    sel = cnt > 0 ? MJ_LOCAL_COUNT +
                    (g_cedit_idx < cnt ? g_cedit_idx : cnt - 1)
                  : MJ_LOCAL_COUNT;  /* 「作る」行 */
    cedit_return_to_list(sel);
}

static int cedit_focusable(int focus)
{
    if (focus >= 2 && focus <= 5) {
        int slot = focus - 2;
        return slot < g_cedit.cond_count ||
               (slot == g_cedit.cond_count &&
                g_cedit.cond_count < CUSTOM_YAKU_MAX_CONDS);
    }
    if (focus == 7) return g_cedit_idx >= 0;
    return focus >= 0 && focus <= 8;
}
static void cedit_move_focus(int delta)
{
    int f = g_cedit_focus;
    do {
        f = wrap_range(f, 0, 8, delta);
    } while (!cedit_focusable(f));
    g_cedit_focus = f;
}

static void cedit_adjust_focused(int delta)
{
    int slot;
    if (g_cedit_focus == 1) {
        cedit_han_step(delta);
        g_cedit_msg[0] = '\0';
        return;
    }
    slot = g_cedit_focus - 2;
    if (slot < 0 || slot >= g_cedit.cond_count) return;
    if (cond_param_count(g_cedit.conds[slot].type) == 0) return;
    cond_adjust(&g_cedit.conds[slot], g_cedit_param[slot], delta);
    g_cedit_msg[0] = '\0';
    cedit_refresh_example(0);
}

static void cedit_activate_focused(void)
{
    int slot;
    if (g_cedit_focus == 0) {
        cedit_edit_name();
        return;
    }
    if (g_cedit_focus == 1) {
        cedit_han_step(1);
        return;
    }
    if (g_cedit_focus == 6) { cedit_save(); return; }
    if (g_cedit_focus == 7) {
        if (g_cedit_idx >= 0) g_cedit_confirm_delete = 1;
        return;
    }
    if (g_cedit_focus == 8) {
        cedit_return_to_list(g_cedit_idx >= 0
                             ? MJ_LOCAL_COUNT + g_cedit_idx
                             : MJ_LOCAL_COUNT + g_custom_count);
        return;
    }
    slot = g_cedit_focus - 2;
    if (slot == g_cedit.cond_count &&
        g_cedit.cond_count < CUSTOM_YAKU_MAX_CONDS) {
        cond_default(&g_cedit.conds[slot], CUSTOM_COND_FORM);
        g_cedit.cond_count++;
        g_cedit_param[slot] = 0;
        g_cedit_pick = slot;
        g_cedit_pick_sel = CUSTOM_COND_FORM;
        cedit_refresh_example(0);
    } else if (slot >= 0 && slot < g_cedit.cond_count) {
        g_cedit_pick = slot;
        g_cedit_pick_sel = g_cedit.conds[slot].type;
    }
}

static void update_custom_editor(u32 down, int touch_down, int tx, int ty)
{
    int i;
    /* 削除の確認 */
    if (g_cedit_confirm_delete) {
        if (down & KEY_A) cedit_delete();
        else if (down & KEY_B) g_cedit_confirm_delete = 0;
        else if (touch_down) {
            if (tx >= 56 && tx < 152 && ty >= 132 && ty < 162)
                cedit_delete();
            else if (tx >= 168 && tx < 264 && ty >= 132 && ty < 162)
                g_cedit_confirm_delete = 0;
        }
        return;
    }
    /* 条件の種類一覧 */
    if (g_cedit_pick >= 0) {
        if (down & KEY_B) {
            g_cedit_pick = -1;
            return;
        }
        if (down & KEY_DLEFT)
            g_cedit_pick_sel = wrap_range(g_cedit_pick_sel, 0,
                                          CUSTOM_COND_COUNT - 1, -1);
        if (down & KEY_DRIGHT)
            g_cedit_pick_sel = wrap_range(g_cedit_pick_sel, 0,
                                          CUSTOM_COND_COUNT - 1, 1);
        if (down & KEY_DUP)
            g_cedit_pick_sel = wrap_range(g_cedit_pick_sel, 0,
                                          CUSTOM_COND_COUNT - 1, -2);
        if (down & KEY_DDOWN)
            g_cedit_pick_sel = wrap_range(g_cedit_pick_sel, 0,
                                          CUSTOM_COND_COUNT - 1, 2);
        if (down & KEY_A) {
            cond_default(&g_cedit.conds[g_cedit_pick], g_cedit_pick_sel);
            g_cedit_param[g_cedit_pick] = 0;
            g_cedit_pick = -1;
            g_cedit_msg[0] = '\0';
            cedit_refresh_example(0);
            return;
        }
        if (touch_down) {
            for (i = 0; i < CUSTOM_COND_COUNT; i++) {
                int x = (i % 2) ? 162 : 12;
                int y = 54 + (i / 2) * 17;
                if (tx >= x && tx < x + 146 && ty >= y && ty < y + 16) {
                    g_cedit_pick_sel = i;
                    cond_default(&g_cedit.conds[g_cedit_pick], i);
                    g_cedit_param[g_cedit_pick] = 0;
                    g_cedit_pick = -1;
                    g_cedit_msg[0] = '\0';
                    cedit_refresh_example(0);
                    break;
                }
            }
        }
        return;
    }
    if (down & KEY_B) {
        cedit_return_to_list(g_cedit_idx >= 0
                             ? MJ_LOCAL_COUNT + g_cedit_idx
                             : MJ_LOCAL_COUNT + g_custom_count);
        return;
    }
    if (down & KEY_DUP) cedit_move_focus(-1);
    if (down & KEY_DDOWN) cedit_move_focus(1);
    if (g_cedit_focus >= 6) {
        if (down & KEY_DLEFT) {
            do {
                g_cedit_focus = 6 + wrap_range(g_cedit_focus - 6, 0, 2, -1);
            } while (!cedit_focusable(g_cedit_focus));
        }
        if (down & KEY_DRIGHT) {
            do {
                g_cedit_focus = 6 + wrap_range(g_cedit_focus - 6, 0, 2, 1);
            } while (!cedit_focusable(g_cedit_focus));
        }
    } else {
        if (down & KEY_DLEFT) cedit_adjust_focused(-1);
        if (down & KEY_DRIGHT) cedit_adjust_focused(1);
        /* L・Rは条件の牌・既存役の選択を大きく送る */
        if ((down & (KEY_L | KEY_R)) && g_cedit_focus >= 2)
            cedit_adjust_focused((down & KEY_R) ? 9 : -9);
    }
    if (down & KEY_Y) {
        int slot = g_cedit_focus - 2;
        if (slot >= 0 && slot < g_cedit.cond_count &&
            cond_param_count(g_cedit.conds[slot].type) > 1)
            g_cedit_param[slot] = 1 - g_cedit_param[slot];
    }
    if (down & KEY_X) {
        int slot = g_cedit_focus - 2;
        if (slot >= 0 && slot < g_cedit.cond_count) {
            for (i = slot; i + 1 < g_cedit.cond_count; i++) {
                g_cedit.conds[i] = g_cedit.conds[i + 1];
                g_cedit_param[i] = g_cedit_param[i + 1];
            }
            g_cedit.cond_count--;
            g_cedit_msg[0] = '\0';
            cedit_refresh_example(0);
            if (!cedit_focusable(g_cedit_focus))
                cedit_move_focus(-1);
        }
    }
    if (down & KEY_START) cedit_save();
    if (down & KEY_A) cedit_activate_focused();
    if (!touch_down || g_ui != UI_CUSTOM_EDIT) return;
    if (tx >= BACK_X && tx < BACK_X + BACK_W &&
        ty >= BACK_Y && ty < BACK_Y + BACK_H) {
        cedit_return_to_list(g_cedit_idx >= 0
                             ? MJ_LOCAL_COUNT + g_cedit_idx
                             : MJ_LOCAL_COUNT + g_custom_count);
        return;
    }
    /* 保存・削除・戻るボタン */
    if (ty >= CEDIT_BTN_Y && ty < CEDIT_BTN_Y + CEDIT_BTN_H) {
        for (i = 0; i < 3; i++) {
            int x = 12 + i * (CEDIT_BTN_W + 4);
            if (tx >= x && tx < x + CEDIT_BTN_W) {
                g_cedit_focus = 6 + i;
                if (cedit_focusable(g_cedit_focus))
                    cedit_activate_focused();
                return;
            }
        }
        return;
    }
    /* 編集行 */
    for (i = 0; i < 6; i++) {
        int y = CEDIT_ROW_Y0 + i * CEDIT_ROW_PITCH;
        int slot;
        if (ty < y || ty >= y + CEDIT_ROW_H) continue;
        if (tx < CEDIT_ROW_X || tx >= CEDIT_ROW_X + CEDIT_ROW_W) return;
        if (!cedit_focusable(i)) return;
        g_cedit_focus = i;
        slot = i - 2;
        if (i == 1) {           /* 翻数の◀▶ */
            if (tx < 150) cedit_han_step(-1);
            else if (tx >= 190) cedit_han_step(1);
            return;
        }
        if (slot >= 0 && slot < g_cedit.cond_count) {
            if (tx >= 284) {            /* ▶ */
                cedit_adjust_focused(1);
            } else if (tx >= 262) {     /* ◀ */
                cedit_adjust_focused(-1);
            } else if (tx >= 164) {     /* パラメータ切替 */
                if (cond_param_count(g_cedit.conds[slot].type) > 1)
                    g_cedit_param[slot] = 1 - g_cedit_param[slot];
            } else {                    /* 種類一覧を開く */
                cedit_activate_focused();
            }
            return;
        }
        cedit_activate_focused();
        return;
    }
}

static void draw_custom_editor_top(void)
{
    char buf[160], han[32], desc[384];
    draw_background(400);
    draw_head(24, 16, 0.65f, COL_ACCENT,
              g_cedit_idx >= 0 ? "自作役の編集" : "自作役を作る");
    snprintf(buf, sizeof(buf), "%d/%d件",
             g_custom_count, CUSTOM_YAKU_MAX);
    draw_text(376 - text_width(0.55f, buf), 18, 0.55f,
              COL_PLATE_TEAL, "%s", buf);
    draw_plate(24, 48, 352, 122, 0);
    if (g_cedit.name[0])
        draw_custom_name_fit(40, 52, 238, 0.6f, COL_ACCENT, g_cedit.name);
    else
        draw_text_fit(40, 56, 238, 0.5f, COL_DIM_TEXT,
                      "（名前は空でも可）");
    C2D_DrawRectSolid(286, 54, 0.5f, 34, 18, COL_PLATE_TEAL_DIM);
    draw_text_center(303, 57, 0.4f, COL_WHITE, "自作");
    custom_han_label(&g_cedit, han, sizeof(han));
    draw_text(40, 78, 0.52f,
              g_cedit.han < 0 ? COL_MINUS : COL_ACCENT, "%s", han);
    if (g_cedit_idx >= 0)
        draw_text(40 + text_width(0.52f, han) + 10, 78, 0.52f,
                  g_cedit.enabled ? COL_ACCENT : COL_DIM_TEXT,
                  "/ %s", g_cedit.enabled ? "使用する" : "使用しない");
    if (g_cedit.cond_count <= 0) {
        draw_text_fit(40, 104, 320, 0.5f, COL_WHITE,
                      "条件を追加してください。");
    } else {
        custom_yaku_describe(&g_cedit, desc, sizeof(desc));
        draw_wrapped_text(40, 102, 320, 0.46f, COL_WHITE, desc, 2, 19);
        if (g_cedit_example_found) {
            draw_custom_example(40, 132, &g_cedit);
            draw_text(40, 162, 0.34f, COL_FAINT,
                      g_cedit.han < 0
                      ? "合計0翻以下では和了できません"
                      : "成立例（光っている牌が和了牌）");
        } else {
            draw_text_fit(40, 136, 320, 0.48f, COL_DIM_TEXT,
                          "成立する手が見つかりません");
            draw_text_fit(40, 156, 320, 0.42f, COL_FAINT,
                          "このまま保存できます");
        }
    }
    if (g_cedit_msg[0])
        draw_text_fit(24, 178, 352, 0.48f, COL_MINUS, g_cedit_msg);
    else if (g_cedit_pick >= 0)
        draw_text_fit(24, 178, 352, 0.48f, COL_WHITE,
                      "条件の種類を選んでください");
    else
        draw_text_fit(24, 178, 352, 0.48f, COL_DIM_TEXT,
                      "条件はすべて満たすと成立します（最大4つ）");
    draw_text_fit(24, 198, 352, 0.46f, COL_WHITE,
                  "Aで名前・種類、左右で値、Yで項目切替、Xで条件削除");
    draw_text(24, 220, 0.42f, COL_FAINT,
              "STARTで保存 / Bで保存せずに戻る");
}

static void draw_custom_editor_bottom(void)
{
    int i;
    char buf[96];
    draw_background(320);
    draw_back_button();
    draw_head_center(160, 6, 0.65f, COL_ACCENT, "編集");
    draw_plate(248, 6, 60, 22, 0);
    snprintf(buf, sizeof(buf), "%d/%d件",
             g_custom_count, CUSTOM_YAKU_MAX);
    draw_text_center_fit(278, 10, 54, 0.42f, COL_WHITE, buf);
    /* 編集行 */
    for (i = 0; i < 6; i++) {
        float y = CEDIT_ROW_Y0 + i * CEDIT_ROW_PITCH;
        int slot = i - 2;
        int focusable = cedit_focusable(i);
        draw_plate(CEDIT_ROW_X, y, CEDIT_ROW_W, CEDIT_ROW_H,
                   g_cedit_focus == i);
        if (!focusable)
            C2D_DrawRectSolid(CEDIT_ROW_X, y, 0.5f,
                              CEDIT_ROW_W, CEDIT_ROW_H,
                              C2D_Color32(0x00, 0x00, 0x00, 0x66));
        if (i == 0) {
            draw_text(24, y + 4, 0.46f, COL_DIM_TEXT, "名前");
            if (g_cedit.name[0])
                draw_custom_name_fit(76, y + 3, 196, 0.48f,
                                     COL_WHITE, g_cedit.name);
            else
                draw_text_fit(76, y + 4, 196, 0.42f, COL_FAINT,
                              "空のままなら自動で名前が付きます");
            draw_text(284, y + 4, 0.46f, COL_PLATE_TEAL, "＞");
        } else if (i == 1) {
            char han[32];
            custom_han_label(&g_cedit, han, sizeof(han));
            draw_text(24, y + 4, 0.46f, COL_DIM_TEXT, "翻数");
            draw_text_center(140, y + 3, 0.5f, COL_PLATE_TEAL, "＜");
            draw_text_center_fit(170, y + 3, 72, 0.5f,
                                 g_cedit.han < 0 ? COL_MINUS : COL_ACCENT,
                                 han);
            draw_text_center(200, y + 3, 0.5f, COL_PLATE_TEAL, "＞");
            draw_text_fit(216, y + 5, 88, 0.36f, COL_FAINT,
                          "-12翻〜12翻・役満");
        } else if (slot < g_cedit.cond_count) {
            const CustomCond *c = &g_cedit.conds[slot];
            const char *tname = custom_cond_type_name(c->type);
            float px = 164;
            int w;
            snprintf(buf, sizeof(buf), "条件%d", slot + 1);
            draw_text(24, y + 4, 0.46f, COL_DIM_TEXT, "%s", buf);
            draw_text_fit(76, y + 4, 84, 0.44f, COL_WHITE,
                          tname && tname[0] ? tname : "条件");
            for (w = 0; w < cond_param_count(c->type); w++) {
                char pl[64];
                float pw;
                int sel = (g_cedit_focus == i &&
                           g_cedit_param[slot] == w);
                cond_param_label(c, w, pl, sizeof(pl));
                pw = text_width(0.44f, pl);
                {
                    float seg_x = px;
                    float seg_w = pw;
                    if (px + pw > 260) {
                        draw_text_fit(px, y + 4, 260 - px, 0.44f,
                                      sel ? COL_ACCENT : COL_WHITE, pl);
                        seg_w = 260 - px;
                        px = 260;
                    } else {
                        draw_text(px, y + 4, 0.44f,
                                  sel ? COL_ACCENT : COL_WHITE, "%s", pl);
                        px += pw + 8;
                    }
                    if (sel)
                        C2D_DrawRectSolid(seg_x, y + CEDIT_ROW_H - 3,
                                          0.5f, seg_w, 2, COL_ACCENT);
                }
            }
            draw_text_center(273, y + 3, 0.5f, COL_PLATE_TEAL, "＜");
            draw_text_center(296, y + 3, 0.5f, COL_PLATE_TEAL, "＞");
        } else if (slot == g_cedit.cond_count &&
                   g_cedit.cond_count < CUSTOM_YAKU_MAX_CONDS) {
            snprintf(buf, sizeof(buf), "条件%d", slot + 1);
            draw_text(24, y + 4, 0.46f, COL_DIM_TEXT, "%s", buf);
            draw_text(76, y + 4, 0.46f, COL_PLATE_TEAL, "＋ 条件を追加");
        } else {
            snprintf(buf, sizeof(buf), "条件%d", slot + 1);
            draw_text(24, y + 4, 0.46f, COL_FAINT, "%s", buf);
            snprintf(buf, sizeof(buf), "条件%dを追加すると使えます",
                     slot);
            draw_text_fit(76, y + 4, 220, 0.42f, COL_FAINT, buf);
        }
    }
    /* 保存・削除・戻る */
    {
        static const char *const labels[3] = {
            "保存する", "削除する", "戻る"
        };
        for (i = 0; i < 3; i++) {
            float x = 12 + i * (CEDIT_BTN_W + 4);
            int dim = (i == 0 && g_cedit.cond_count <= 0) ||
                      (i == 1 && g_cedit_idx < 0);
            draw_plate(x, CEDIT_BTN_Y, CEDIT_BTN_W, CEDIT_BTN_H,
                       g_cedit_focus == 6 + i);
            if (dim)
                C2D_DrawRectSolid(x, CEDIT_BTN_Y, 0.5f,
                                  CEDIT_BTN_W, CEDIT_BTN_H,
                                  C2D_Color32(0x00, 0x00, 0x00, 0x66));
            draw_text_center(x + CEDIT_BTN_W / 2.0f, CEDIT_BTN_Y + 6,
                             0.52f, dim ? COL_FAINT : COL_WHITE,
                             "%s", labels[i]);
        }
    }
    /* 条件の種類一覧 */
    if (g_cedit_pick >= 0) {
        draw_plate(4, 28, 312, 204, 1);
        draw_text_center(160, 34, 0.5f, COL_ACCENT,
                         "条件の種類を選ぶ（Bで取消）");
        for (i = 0; i < CUSTOM_COND_COUNT; i++) {
            float x = (i % 2) ? 162 : 12;
            float y = 54 + (i / 2) * 17;
            const char *tname = custom_cond_type_name(i);
            draw_plate(x, y, 146, 16, g_cedit_pick_sel == i);
            if (g_cedit_pick_sel == i)
                C2D_DrawRectSolid(x + 2, y + 2, 0.5f, 142, 12,
                                  COL_PLATE_TEAL_DIM);
            draw_text_center_fit(x + 73, y + 1, 138, 0.42f,
                                 g_cedit_pick_sel == i ? COL_ACCENT
                                                       : COL_WHITE,
                                 tname && tname[0] ? tname : "条件");
        }
    }
    /* 削除の確認 */
    if (g_cedit_confirm_delete) {
        draw_plate(40, 76, 240, 92, 1);
        draw_text_center_fit(160, 86, 224, 0.5f, COL_WHITE,
                             "この自作役を削除しますか？");
        {
            float nw = custom_name_width(0.46f, g_cedit.name);
            float nx = 160 - nw / 2.0f;
            if (nx < 48) nx = 48;
            draw_custom_name_fit(nx, 110, 224, 0.46f, COL_ACCENT,
                                 g_cedit.name);
        }
        draw_plate(56, 132, 96, 30, 1);
        draw_text_center(104, 138, 0.5f, COL_MINUS, "削除する");
        draw_plate(168, 132, 96, 30, 0);
        draw_text_center(216, 138, 0.5f, COL_WHITE, "取消");
    }
}



/* ローカル役一覧を開く。絞り込みは「すべて」に戻す */
static void enter_local_rules(void)
{
    g_local_filter = LOCAL_FILTER_ALL;
    g_local_msg[0] = '\0';
    local_ensure_sel(0);
    g_ui = UI_LOCAL_RULES;
}

/* 一覧の行のON/OFF切り替え (既存=マスク、自作=enabledを保存) */
static void local_toggle_entry(int idx)
{
    int old_pos = local_sel_pos();
    g_local_msg[0] = '\0';
    if (local_entry_is_custom(idx)) {
        CustomYaku *y = &g_custom_yaku[idx - MJ_LOCAL_COUNT];
        y->enabled = !y->enabled;
        g_custom_gen++;
        if (!custom_yaku_save_file(g_custom_yaku, g_custom_count))
            snprintf(g_local_msg, sizeof(g_local_msg),
                     "自作役の保存に失敗しました");
    } else if (idx >= 0 && idx < MJ_LOCAL_COUNT) {
        local_yaku_set_mask(g_local_yaku_mask ^ g_local_defs[idx].bit);
    }
    /* 使用中表示でOFFにすると一覧から消えるので
     * 選択を同じ位置の役へ移す */
    local_ensure_sel(old_pos);
}

/* 一覧の行でA/タップした時の動作 */
static void local_activate_entry(int idx)
{
    if (local_entry_is_create(idx)) {
        if (g_custom_count >= CUSTOM_YAKU_MAX) {
            snprintf(g_local_msg, sizeof(g_local_msg),
                     "自作役は32件までです。不要な役を削除してください");
            return;
        }
        enter_custom_editor(-1);
        return;
    }
    local_toggle_entry(idx);
}


/*
 * 設定画面 (歯車タップで開く独立画面)。座標表 (下画面320x240):
 *   見出し「設定」 x24 y12、「B でもどる」右上
 *   設定行プレート x24 w272 h19、y26から20px刻みで8行
 *     ラベルは行の縦中央に1行だけ置く (説明は上画面に選択行ぶんを表示。
 *     以前はラベル+説明の2行が行高19pxに収まらず次の行へずれていた)
 *     値の部品 (セグメント/スライダー/ボイス名) も行の縦中央に揃える
 *     セグメント2択: 左 x156 w64 / 右 x224 w64 (行内 y+1 h17)
 *     行: 0 アシスト 1 鳴きなし 2 自動和了 3 青天井 4 赤ドラ
 *         5 BGM音量 6 効果音音量 7 役読み上げ
 *         (ボイス選択はガチャのコレクションから)
 *   もどるプレート x24 y210 w272 h24
 * 十字キー上下で選択行、左右/A で値変更 (もどる行は A/B で戻る)。
 * 変更は即 settings.txt へ保存する。
 */
#define SET_ROW_X 24
#define SET_ROW_W 272
#define SET_ROW_H 19
#define SET_ROW_Y0 26
#define SET_ROW_PITCH 20
#define SET_SEG_L_X 156
#define SET_SEG_R_X 224
#define SET_SEG_W 64
#define SET_BACK_Y 210
#define SET_BACK_H 24

static const char *const g_settings_labels[8] = {
    "アシスト", "鳴きなし", "自動和了", "青天井", "赤ドラ",
    "BGM音量", "効果音音量", "役読み上げ"
};
static const char *const g_settings_descs[8] = {
    "おすすめ切りの基準", "鳴きボタンを出さない",
    "和了できたら自動で和了", "初期100万点・倍々",
    "赤5の枚数", "左右・スライダーで調整", "変更時に打牌音で試聴",
    "結果画面で役名を読み上げ (ボイスはコレクションで変更)"
};

/* y は行の上端。セグメントは行内 (y+1, h17) に収め文字は縦中央 */
static void draw_segment(float x, float y, const char *label, int sel)
{
    if (sel) {
        C2D_DrawRectSolid(x, y + 1, 0.5f, SET_SEG_W, 17,
                          COL_PLATE_TEAL_DIM);
        C2D_DrawRectSolid(x, y + 1, 0.5f, SET_SEG_W, 1, COL_PLATE_TEAL);
        C2D_DrawRectSolid(x, y + 17, 0.5f, SET_SEG_W, 1, COL_PLATE_TEAL);
    }
    draw_text_center_vcenter(x + SET_SEG_W / 2.0f,
                             y + SET_ROW_H / 2.0f, 0.52f,
                             sel ? COL_ACCENT : COL_WHITE, "%s", label);
}

static void draw_settings_top(void)
{
    draw_background(400);
    draw_gear(200, 66, 26.0f);
    draw_head_center(200, 104, 1.1f, COL_WHITE, "設定");
    draw_text_center(200, 148, 0.55f, COL_WHITE,
                     "アシスト: %s / 鳴きなし: %s / 自動和了: %s",
                     assist_mode_name(g_assist_mode),
                     g_naki_nashi ? "ON" : "OFF",
                     g_auto_win ? "ON" : "OFF");
    draw_text_center(200, 166, 0.55f,
                     g_aotenjou ? COL_ACCENT : COL_WHITE,
                     "青天井: %s (初期点100万) / 赤ドラ: %d枚 / ローカル役: %d/%d種",
                     g_aotenjou ? "ON" : "OFF", g_aka_count,
                     local_inuse_count(), local_total_count());
    {
        char bgm_buf[16], se_buf[16];
        if (g_bgm_volume > 0) snprintf(bgm_buf, sizeof(bgm_buf), "%d", g_bgm_volume);
        else snprintf(bgm_buf, sizeof(bgm_buf), "OFF");
        if (g_se_volume > 0) snprintf(se_buf, sizeof(se_buf), "%d", g_se_volume);
        else snprintf(se_buf, sizeof(se_buf), "OFF");
        draw_text_center(200, 184, 0.5f, COL_WHITE,
                         "BGM音量: %s / 効果音音量: %s / 役読み上げ: %s",
                         bgm_buf, se_buf,
                         g_voice_on ? g_voice_defs[g_voice_id].name
                                    : "OFF");
    }
    draw_text_center(200, 202, 0.5f, COL_ACCENT, "%s",
                     (g_settings_sel >= 0 && g_settings_sel < 8)
                         ? g_settings_descs[g_settings_sel]
                         : "変更はすぐに保存されます");
    draw_text_center(200, 222, 0.45f, COL_WHITE, "B でもどる");
}

/* 音量スライダー (x152..256、値は右に数値/OFF)。判定矩形は
 * 設定入力側と共有する SET_SLIDER_* 定数で決める */
#define SET_SLIDER_X 152
#define SET_SLIDER_W 104
static void draw_volume_slider(float y, int volume)
{
    float cy = y + SET_ROW_H / 2.0f;
    float fill_w = SET_SLIDER_W * volume / 100.0f;
    draw_rounded(SET_SLIDER_X, cy - 3, SET_SLIDER_W, 6, 3,
                 C2D_Color32(0x00, 0x00, 0x00, 0x8C));
    if (fill_w > 6.0f)
        draw_rounded(SET_SLIDER_X, cy - 3, fill_w, 6, 3, COL_ACCENT);
    else if (fill_w > 0.0f)
        C2D_DrawRectSolid(SET_SLIDER_X, cy - 3, 0.5f, fill_w, 6, COL_ACCENT);
    C2D_DrawCircleSolid(SET_SLIDER_X + fill_w, cy, 0.5f, 8.0f,
                        C2D_Color32(0x6B, 0x55, 0x24, 0xFF));
    C2D_DrawCircleSolid(SET_SLIDER_X + fill_w, cy, 0.5f, 7.0f, COL_ACCENT);
    C2D_DrawCircleSolid(SET_SLIDER_X + fill_w - 2, cy - 2, 0.5f, 2.5f,
                        C2D_Color32(0xFF, 0xF3, 0xD0, 0xFF));
    if (volume > 0)
        draw_text_vcenter(264, cy, 0.52f, COL_ACCENT, "%d", volume);
    else
        draw_text_vcenter(262, cy, 0.52f, COL_DIM_TEXT, "OFF");
}

static void draw_settings_bottom(void)
{
    int i;
    draw_background(320);
    draw_head(24, 12, 0.65f, COL_ACCENT, "設定");
    draw_text(236, 16, 0.42f, COL_WHITE, "B でもどる");
    for (i = 0; i < 8; i++) {
        float y = SET_ROW_Y0 + i * SET_ROW_PITCH;
        int val = i == 0 ? (int)g_assist_mode
                : i == 1 ? g_naki_nashi
                : i == 2 ? g_auto_win
                : i == 3 ? g_aotenjou
                : i == 4 ? g_aka_count
                : i == 5 ? g_bgm_volume
                : i == 6 ? g_se_volume
                : g_voice_on;
        draw_plate(SET_ROW_X, y, SET_ROW_W, SET_ROW_H,
                   g_settings_sel == i);
        draw_text_vcenter(38, y + SET_ROW_H / 2.0f, 0.50f, COL_WHITE,
                          "%s", g_settings_labels[i]);
        if (i == 4) {
            /* 赤ドラ枚数 0〜4 の5択セグメント */
            int k;
            for (k = 0; k <= MJG_MAX_AKA; k++) {
                float x = 152 + k * 27;
                if (val == k) {
                    C2D_DrawRectSolid(x, y + 1, 0.5f, 26, 17,
                                      COL_PLATE_TEAL_DIM);
                    C2D_DrawRectSolid(x, y + 1, 0.5f, 26, 1,
                                      COL_PLATE_TEAL);
                    C2D_DrawRectSolid(x, y + 17, 0.5f, 26, 1,
                                      COL_PLATE_TEAL);
                }
                draw_text_center_vcenter(x + 13, y + SET_ROW_H / 2.0f,
                                         0.52f,
                                         val == k ? COL_ACCENT : COL_WHITE,
                                         "%d", k);
            }
        } else if (i == 0) {
            draw_segment(SET_SEG_L_X, y, "標準", val == 0);
            draw_segment(SET_SEG_R_X, y, "高打点", val == 1);
        } else if (i == 5 || i == 6) {
            draw_volume_slider(y, val);
        } else {
            draw_segment(SET_SEG_L_X, y, "OFF", val == 0);
            draw_segment(SET_SEG_R_X, y, "ON", val == 1);
        }
    }
    draw_plate(SET_ROW_X, SET_BACK_Y, SET_ROW_W, SET_BACK_H,
               g_settings_sel == 8);
    draw_text_center_vcenter(160, SET_BACK_Y + SET_BACK_H / 2.0f, 0.55f,
                             COL_WHITE, "もどる");
}

/* 設定行の値を設定して保存する (row 0..3 は val 0/1、row 4 赤ドラは枚数、
 * row 5/6 は音量0..100) */
static void settings_set_value(int row, int val)
{
    if (row == 0)
        assist_mode_set(val ? MJ_ASSIST_HIGH : MJ_ASSIST_STANDARD);
    else if (row == 1) {
        if (g_naki_nashi != !!val) {
            g_naki_nashi = !!val;
            settings_save();
        }
    } else if (row == 2) {
        if (g_auto_win != !!val) {
            g_auto_win = !!val;
            settings_save();
        }
    } else if (row == 3) {
        if (g_aotenjou != !!val) {
            g_aotenjou = !!val;
            settings_save();
            set_msg("青天井 %s", g_aotenjou ? "ON" : "OFF");
        }
    } else if (row == 4) {
        if (val < 0) val = 0;
        if (val > MJG_MAX_AKA) val = MJG_MAX_AKA;
        if (g_aka_count != val) {
            g_aka_count = val;
            settings_save();
            set_msg("赤ドラ %d枚", g_aka_count);
        }
    } else if (row == 5 || row == 6) {
        /* 音量 0..100 (5刻み)。0でOFF。BGMはその場で反映 */
        int *vol = row == 5 ? &g_bgm_volume : &g_se_volume;
        if (val < 0) val = 0;
        if (val > 100) val = 100;
        val = ((val + 2) / 5) * 5;
        if (*vol != val) {
            *vol = val;
            if (row == 5) {
                g_bgm_on = val > 0;
                bgm_set_master_volume(val / 100.0f);
            } else {
                g_se_on = val > 0;
                se_set_master_volume(val / 100.0f);
                voice_set_master_volume(val / 100.0f);
            }
            settings_save();
            if (val > 0)
                set_msg("%s音量 %d", row == 5 ? "BGM" : "効果音", val);
            else
                set_msg("%s OFF", row == 5 ? "BGM" : "効果音");
        }
    } else if (row == 7) {
        if (g_voice_on != !!val) {
            g_voice_on = !!val;
            if (!g_voice_on) voice_stop();
            settings_save();
            set_msg("役読み上げ %s", g_voice_on ? "ON" : "OFF");
            if (g_voice_on && g_se_volume > 0)
                voice_preview(g_voice_id);
        }
    }
}

/* ---------- 描画: 対局 上画面 ---------- */
/* 角丸矩形 (矩形+四隅の円) */
static void draw_rounded_rect(float x, float y, float w, float h, float r, u32 col)
{
    C2D_DrawRectSolid(x + r, y, 0.5f, w - 2 * r, h, col);
    C2D_DrawRectSolid(x, y + r, 0.5f, w, h - 2 * r, col);
    C2D_DrawCircleSolid(x + r, y + r, 0.5f, r, col);
    C2D_DrawCircleSolid(x + w - r, y + r, 0.5f, r, col);
    C2D_DrawCircleSolid(x + r, y + h - r, 0.5f, r, col);
    C2D_DrawCircleSolid(x + w - r, y + h - r, 0.5f, r, col);
}

/* 席の向き (牌の頭が向く方向の回転角)。自分から反時計回りに
 * 0=自分 1=下家(右) 2=対面 3=上家(左)。現行2人打ちは自分と対面のみ
 * だが、4人化したら下家=-90度・上家=+90度回転の河になる。
 * リーチ宣言牌はこの基準角に +90度 (その家の視点で横向き) するので、
 * 上家・下家でもその家の向きに対して横になる。 */
static float seat_base_angle(int seat_from_self)
{
    static const float angles[4] = {
        0.0f, -1.5707963f, 3.14159265f, 1.5707963f
    };
    return angles[seat_from_self & 3];
}

/* 河を描く。player=0 は中央正方形の下、player=1 は上 (180度回転)。
 * 3列x6枚、3列目は6枚以上横へ伸びる。直近の捨て牌は tint+小さな印。
 * リーチ宣言牌は横向き (自分の視点で90度)。横向き牌は幅が
 * RIVER_TILE_H になるので、その行の後続牌をずらして隣と被らせない。
 * 横向き牌は行の上下中央に置き、底辺・上辺の寄せはしない。 */
static void draw_river(const MjGame *g, int player)
{
    int i, discard_n;
    /* 各種枚数が多い対局では捨て牌が増えるため、3行目が画面内に
     * 収まるよう牌を縮める (両者で同じ大きさにする) */
    float tile_w = RIVER_TILE_W;
    float tile_h = RIVER_TILE_H;
    if (!g || (player != 0 && player != 1)) return;
    discard_n = clamp_count(g->discard_count[player], MJG_MAX_DISCARDS);
    {
        int max_n = discard_n;
        int other = clamp_count(g->discard_count[1 - player],
                                MJG_MAX_DISCARDS);
        int row3;
        if (other > max_n) max_n = other;
        row3 = max_n - 12;
        if (row3 > 16) {
            float avail = 400.0f - RIVER_X - 2.0f;
            tile_w = avail / row3 - 1.0f;
            if (tile_w > RIVER_TILE_W) tile_w = RIVER_TILE_W;
            if (tile_w < 4.0f) tile_w = 4.0f;
            tile_h = tile_w * TILE_IMG_H / TILE_IMG_W;
        }
    }
    /* 行ごとの横カーソル。自分は左端から、相手は右端から進む */
    float cursor[3];
    float right_edge = RIVER_X + 5 * RIVER_PITCH + RIVER_TILE_W;
    for (i = 0; i < 3; i++)
        cursor[i] = (player == 0) ? RIVER_X : right_edge;
    for (i = 0; i < discard_n; i++) {
        int row = i < 6 ? 0 : (i < 12 ? 1 : 2);
        int last = (g->phase != MJG_PHASE_OVER && g->last_discarder == player &&
                    i == discard_n - 1);
        int sideways = (i == g->riichi_discard_index[player]);
        float slot_w = sideways ? tile_h : tile_w;
        /* player=0 は自分、player=1 は対面 (席2)。4人化時は席番号を渡す */
        float base_angle = seat_base_angle(player == 0 ? 0 : 2);
        float x, y;
        float angle = base_angle + (sideways ? 1.5707963f : 0.0f);
        if (player == 0) {
            x = cursor[row];
            cursor[row] += slot_w + 1;
            y = CENTER_Y + CENTER_SIZE + row * RIVER_ROW_PITCH;
        } else {
            /* 対面視点で左から右 = こちらからは右から左。1列目が中央に接する */
            cursor[row] -= slot_w;
            x = cursor[row];
            cursor[row] -= 1;
            y = CENTER_Y - tile_h - row * RIVER_ROW_PITCH;
        }
        g_next_tile_red = g->red_discard[player][i];
        if (sideways) {
            /* draw_tile_tex は矩形 (W x H) の中心で回転するので、
               横向きの占有矩形 (H x W) の中心に合わせる */
            /* 占有矩形 (H x W) が x..x+H、行の上下中央に来る原点 */
            draw_tile_tex(x + (tile_h - tile_w) / 2.0f,
                          y,
                          tile_w, g->discards[player][i], g->suit,
                          1, angle, COL_ACCENT, last ? 0.45f : 0.0f);
        } else {
            draw_tile_tex(x, y, tile_w, g->discards[player][i], g->suit,
                          1, angle, COL_ACCENT, last ? 0.45f : 0.0f);
        }
        if (last)
            C2D_DrawCircleSolid(x + slot_w / 2.0f,
                                (player == 0) ? y - 3
                                              : y + tile_h + 3,
                                0.6f, 2.5f, COL_ACCENT);
    }
}

/* 副露を描く。ポンは真ん中横向き、チーは左端横向き (頭が左)、
 * 大明槓は4枚で1枚横向き、暗槓は両端裏向き、加槓はポンの
 * 横向き牌の上に4枚目を横向きで重ねる (正式な表記)。
 * x,y は左上、w は牌幅。戻り値は消費した幅。 */
static float draw_meld(float x, float y, float w, const MjMeld *m, MjSuit suit,
                       int flip, int red_count, int added_kan)
{
    float h = w * TILE_IMG_H / TILE_IMG_W;
    float cx = x;
    int i, count;
    if (!m) return 0;
    if (red_count < 0) red_count = 0;
    if (red_count > 4) red_count = 4;
    count = (m->kind == MJ_MELD_CHI || m->kind == MJ_MELD_PON ||
             added_kan) ? 3 : 4;
    int side_idx = (m->kind == MJ_MELD_CHI) ? 0 :
                   (m->kind == MJ_MELD_PON) ? 1 :
                   (m->kind == MJ_MELD_KAN_OPEN) ? 1 : -1;
    for (i = 0; i < count; i++) {
        int rank = (m->kind == MJ_MELD_CHI) ? m->rank + i : m->rank;
        int face = 1;
        if (red_count > 0 && rank == 4 &&
            !(m->kind == MJ_MELD_KAN_CLOSED && (i == 0 || i == 3))) {
            g_next_tile_red = 1;
            red_count--;    /* 赤5は設定枚数ぶんまで表示 */
        }
        if (m->kind == MJ_MELD_KAN_CLOSED && (i == 0 || i == 3)) face = 0;
        if (i == side_idx) {
            /* 横向き: 中心回転の補正込みで左端と底辺を揃える */
            float ox, oy;
            mj_sideways_tile_origin(cx, y, w, &ox, &oy);
            draw_tile_tex(ox, oy, w, rank, suit, face,
                          flip ? -1.5707963f : 1.5707963f, COL_WHITE, 0.0f);
            cx += h + 1;
        } else {
            draw_tile_tex(cx, y, w, rank, suit, face,
                          flip ? 3.14159265f : 0.0f, COL_WHITE, 0.0f);
            cx += w + 1;
        }
    }
    if (added_kan) {
        /* 加槓: 真ん中の横向き牌の上に重ねる (少し上へずらす) */
        float ox, oy;
        if (red_count > 0 && m->rank == 4) g_next_tile_red = 1;
        mj_sideways_tile_origin(x + w + 1, y, w, &ox, &oy);
        draw_tile_tex(ox, oy - w * 0.55f, w, m->rank, suit, 1,
                      flip ? -1.5707963f : 1.5707963f, COL_WHITE, 0.0f);
    }
    return cx - x;
}

static void draw_melds(const MjGame *g, int player, float right_x, float y,
                       float w, int flip)
{
    int i, meld_n;
    float x = right_x;
    if (!g || (player != 0 && player != 1)) return;
    meld_n = clamp_count(g->meld_count[player], 4);
    for (i = meld_n - 1; i >= 0; i--) {
        const MjMeld *m = &g->melds[player][i];
        /* 見た目の幅 (最後の牌の後ろの1pxは含めない) */
        float mw = (m->kind == MJ_MELD_CHI || m->kind == MJ_MELD_PON ||
                    g->meld_added_kan[player][i])
            ? (2 * w + w * TILE_IMG_H / TILE_IMG_W + 2)
            : (3 * w + w * TILE_IMG_H / TILE_IMG_W + 3);
        if (m->kind == MJ_MELD_KAN_CLOSED) mw = 4 * w + 3;
        x -= mw;
        draw_meld(x, y, w, m, g->suit, flip, g->red_meld_count[player][i],
                  g->meld_added_kan[player][i]);
        x -= 6;
    }
}

/* 局表示 (東1局〜北4局を繰り返す。連荘では進まない) */
static void round_label(char *buf, size_t size, int round_index)
{
    static const char *const winds[4] = { "東", "南", "西", "北" };
    int idx = round_index < 0 ? 0 : round_index;
    snprintf(buf, size, "%s%d局", winds[(idx / 4) % 4], idx % 4 + 1);
}
static const char *match_length_name(int length)
{
    switch (length) {
    case MJG_LENGTH_ONE: return "1局";
    case MJG_LENGTH_HANCHAN: return "半荘";
    case MJG_LENGTH_ENDLESS: return "エンドレス";
    default: return "東風";
    }
}

static void draw_game_top(void)
{
    MjGame *g = &g_game;
    int i, n;
    int backs[14];
    draw_background_frame(400, 0);

    /* CPU の手牌 (裏向き、上端)。対面なので180度回転し、
       開始xは整数に丸めて牌がにじまないようにする */
    n = expand_hand(g->hands[1], backs, 14);
    for (i = 0; i < n; i++)
        draw_tile_tex((400 - (n * 10 - 1) + 1) / 2 + i * 10, 0, 9,
                      0, g->suit, 0, 3.14159265f, COL_WHITE, 0.0f);

    /* 名前・点数は隅に小さく */
    if (g->honors) {
        /* 字牌選択時は役牌の判定どおり親=東・子=南で出す */
        draw_text(6, 2, 0.5f, COL_WHITE, "%s CPU %s%s",
                  g->dealer == 1 ? "東" : "南", fmt_points(g->scores[1]),
                  g->riichi[1] ? " [リーチ]" : "");
        draw_text(6, 196, 0.5f, COL_WHITE, "%s あなた %s%s",
                  g->dealer == 0 ? "東" : "南", fmt_points(g->scores[0]),
                  g->riichi[0] ? " [リーチ]" : "");
    } else {
        draw_text(6, 2, 0.5f, COL_WHITE, "西 CPU %s%s",
                  fmt_points(g->scores[1]),
                  g->riichi[1] ? " [リーチ]" : "");
        draw_text(6, 196, 0.5f, COL_WHITE, "東 あなた %s%s",
                  fmt_points(g->scores[0]),
                  g->riichi[0] ? " [リーチ]" : "");
    }
    draw_text(330, 2, 0.5f, COL_WHITE, "親: %s", g->dealer == 0 ? "あなた" : "CPU");
    if (g->shugi) {
        char sbuf[64];
        snprintf(sbuf, sizeof(sbuf), "祝儀 あなた%d枚 CPU%d枚",
                 g->shugi_chips[0], g->shugi_chips[1]);
        draw_text_fit(252, 24, 142, 0.45f, COL_ACCENT, sbuf);
    }

    /* ドラ表示牌 (左上)。ドラ表示なしのルールでは「ドラなし」 */
    if (g->dora_display > 0) {
        draw_text(6, 24, 0.5f, COL_ACCENT, "ドラ");
        for (i = 0; i < clamp_count(g->dora_indicator_count,
                                    MJG_MAX_DORA_INDICATORS); i++) {
            g_next_tile_red = mjg_dora_indicator_is_red(g, i);
            g_next_tile_no_glow = 1;
            draw_tile_tex(6 + i * RIVER_PITCH, 42, RIVER_TILE_W, g->dora_indicators[i], g->suit,
                          1, 0.0f, COL_WHITE, 0.0f);
        }
    } else {
        draw_text(6, 24, 0.5f, COL_DIM_TEXT, "ドラなし");
    }
    /* 適用中ルールの短縮表示 (標準と違う時だけ左側に出す) */
    {
        float ry = 68;
        if (g->naki_rule == MJG_NAKI_ANKAN_ONLY) {
            draw_text(6, ry, 0.45f, COL_ACCENT, "暗槓のみ");
            ry += 18;
        } else if (g->naki_rule == MJG_NAKI_NASHI) {
            draw_text(6, ry, 0.45f, COL_ACCENT, "鳴きなし");
            ry += 18;
        }
        if (g->shibari >= MJG_SHIBARI_2HAN &&
            g->shibari <= MJG_SHIBARI_YAKUMAN) {
            draw_text(6, ry, 0.45f, COL_ACCENT, "%s縛り",
                      g_rule_defs[5].opts[g->shibari]);
            ry += 18;
        }
        if (g->aotenjou)
            draw_text(6, ry, 0.45f, COL_ACCENT, "青天井");
    }

    /* CPU の副露 (右上) */
    draw_melds(g, 1, 392, 24, 13, 1);

    /* 河 (中央正方形の上下にぴったり沿わせる) */
    draw_river(g, 1);
    draw_river(g, 0);

    /* 中央の角丸正方形パネル */
    draw_rounded_rect(CENTER_X - 1.5f, CENTER_Y - 1.5f,
                      CENTER_SIZE + 3, CENTER_SIZE + 3, 12, COL_ACCENT);
    draw_rounded_rect(CENTER_X, CENTER_Y, CENTER_SIZE, CENTER_SIZE, 11,
                      COL_PANEL);
    {
        char rbuf[32];
        round_label(rbuf, sizeof(rbuf), g->round_index);
        draw_head_center(200, CENTER_Y + 16, 0.75f, COL_WHITE, "%s",
                         rbuf);
    }
    draw_text_center(200, CENTER_Y + 44, 0.55f, COL_WHITE, "山 残り %d",
                     mjg_wall_remaining(g));
    if (g->honba > 0)
        draw_text_center(200, CENTER_Y + 66, 0.55f, COL_WHITE,
                         "供託 %d 本・%d本場", g->kyoutaku, g->honba);
    else
        draw_text_center(200, CENTER_Y + 66, 0.55f, COL_WHITE,
                         "供託 %d 本", g->kyoutaku);

    /* メッセージ帯 */
    C2D_DrawRectSolid(0, 220, 0.5f, 400, 20, COL_PANEL);
    draw_text(8, 222, 0.5f, COL_ACCENT, "%s", g_msg);
}

/* ---------- 描画: 対局 下画面 ---------- */
static void draw_button(float x, float y, float w, float h, const char *label,
                        int enabled, u32 col)
{
    C2D_DrawRectSolid(x, y, 0.5f, w, h, enabled ? col : COL_BTN_OFF);
    draw_text_center(x + w / 2.0f, y + 9, 0.6f, COL_WHITE, "%s", label);
}

/*
 * アシストパネル (待ち／受け入れ／おすすめ切り／狙いやすい役)。
 * 配置は x92..312, y54..166 の漆黒プレート。ボタン列 (y8..50)、
 * トグル+補助ボタン (x8..84, y84..182)、副露 (y168..)、
 * 手牌 (y200..) のどれとも重ならない。描画は下画面の最後。
 * 自分の捨て牌フェーズでは常時出し、非テンパイ時は切った後の
 * シャンテンと受け入れ (シャンテンが下がる牌) を示す。
 * おすすめ切りはアシスト設定で変わる (core/assist.c):
 *   標準   : シャンテン最小→受け入れ残枚数最大→孤立牌優先
 *   高打点 : 役の可能性x翻 + ドラ/赤保持。受け入れ枚数は見ない
 * 狙いやすい役は ★確定役を先に、可能性順に ＞／＝ で並べる
 * (左ほど可能性が高い。モック確定形)。
 */
static const char *assist_yaku_name(unsigned bit, int han)
{
    switch (bit) {
        case MJ_YAKU_RIICHI:     return "リーチ";
        case MJ_YAKU_PINFU:      return "平和";
        case MJ_YAKU_TANYAO:     return "断ヤオ";
        case MJ_YAKU_IIPEIKOU:   return "一盃口";
        case MJ_YAKU_RYANPEIKOU: return "二盃口";
        case MJ_YAKU_CHIITOI:    return "七対子";
        case MJ_YAKU_TOITOI:     return "対々和";
        case MJ_YAKU_SANANKOU:   return "三暗刻";
        case MJ_YAKU_JUNCHAN:    return "純チャン";
        case MJ_YAKU_CHINITSU:   return "清一色";
        case MJ_YAKU_HONITSU:    return han >= 13 ? "字一色" : "混一色";
        case MJ_YAKU_YAKUHAI:    return "役牌";
        case MJ_YAKU_SUUANKOU:   return "四暗刻";
        case MJ_YAKU_CHUUREN:    return "九蓮宝燈";
        case MJ_YAKU_RYUU:       return "緑一色";
        case MJ_YAKU_IKKI:       return "一気通貫";
        case MJ_YAKU_SANKANTSU:  return "三槓子";
        case MJ_YAKU_SUUKANTSU:  return "四槓子";
        default:                 return "";
    }
}

static void draw_assist_panel(MjGame *g, const int *list, int n)
{
    int visible[MJ_RANKS], riichi_ok[MJ_RANKS];
    int dora_ranks[MJG_MAX_DORA_INDICATORS];
    int best_rank = -1, rank, sh_after, selected, r, p, i2;
    int counts[MJ_RANKS], tiles[MJ_RANKS], tile_kinds = 0, tile_total = 0;
    int furiten = 0;
    int meld_n, dora_n = 0;
    MjAssistEval best_eval, sel_eval;
    char yaku_line[192];

    if (!g || !list) return;
    if (g->phase != MJG_PHASE_DISCARD || g->turn != 0) return;
    meld_n = clamp_count(g->meld_count[0], 4);
    {
        memcpy(visible, g->hands[0], sizeof(visible));
        for (p = 0; p < 2; p++) {
            int dn = clamp_count(g->discard_count[p], MJG_MAX_DISCARDS);
            for (i2 = 0; i2 < dn; i2++) {
                int dr = g->discards[p][i2];
                if (dr >= 0 && dr < MJ_RANKS) visible[dr]++;
            }
        }
        for (i2 = 0; i2 < clamp_count(g->dora_indicator_count,
                                      MJG_MAX_DORA_INDICATORS); i2++) {
            int ind = g->dora_indicators[i2];
            if (ind < 0 || ind >= MJ_RANKS) continue;
            visible[ind]++;
            dora_ranks[dora_n++] = mjg_dora_rank(ind);
        }
        mjg_riichi_discards(g, riichi_ok);
    }

    /* おすすめ切り (モード別)。リーチ中はツモ切りだけが候補 */
    if (g->riichi[0]) {
        int ok[MJ_RANKS] = {0};
        if (g->drawn_tile >= 0 && g->drawn_tile < MJ_RANKS)
            ok[g->drawn_tile] = 1;
        mj_assist_best_discard_ex(g->hands[0], g->melds[0], meld_n,
                                  g->suit, dora_ranks, dora_n,
                                  g->red_in_hand[0],
                                  mjg_aka_meld_count(g, 0),
                                  g->forbidden_discard, ok,
                                  g_assist_mode, visible,
                                  mjg_max_copies(g),
                                  &best_rank, &best_eval);
    } else {
        mj_assist_best_discard_ex(g->hands[0], g->melds[0], meld_n,
                                  g->suit, dora_ranks, dora_n,
                                  g->red_in_hand[0],
                                  mjg_aka_meld_count(g, 0),
                                  g->forbidden_discard,
                                  g_riichi_select ? riichi_ok : NULL,
                                  g_assist_mode, visible,
                                  mjg_max_copies(g),
                                  &best_rank, &best_eval);
    }

    selected = (g_selected >= 0 && g_selected < n);
    rank = selected ? list[g_selected] : best_rank;
    if (rank < 0 || rank >= MJ_RANKS || g->hands[0][rank] <= 0) return;

    memcpy(counts, g->hands[0], sizeof(counts));
    counts[rank]--;
    sh_after = mj_shanten(counts, meld_n);
    mj_assist_evaluate_ex(counts, g->melds[0], meld_n, g->suit,
                          dora_ranks, dora_n,
                          mjg_aka_meld_count(g, 0) + g->red_in_hand[0] -
                          ((rank == 4 && g->red_in_hand[0] > 0) ? 1 : 0),
                          visible, mjg_max_copies(g), &sel_eval);

    memset(tiles, 0, sizeof(tiles));
    if (sh_after == 0) {
        mj_waits_ex(counts, meld_n, mjg_max_copies(g), tiles);
        furiten = g->furiten_riichi[0] || g->furiten_same_turn[0];
        for (r = 0; r < MJ_RANKS; r++) {
            if (!tiles[r]) continue;
            if (g->discarded_mask[0] & (1 << r)) furiten = 1;
            for (i2 = 0; i2 < clamp_count(g->discard_count[0],
                                          MJG_MAX_DISCARDS); i2++)
                if (g->discards[0][i2] == r) furiten = 1;
        }
    } else {
        for (r = 0; r < MJ_RANKS; r++) {
            if (counts[r] >= mjg_max_copies(g)) continue;
            counts[r]++;
            if (mj_shanten(counts, meld_n) < sh_after)
                tiles[r] = 1;
            counts[r]--;
        }
    }
    for (r = 0; r < MJ_RANKS; r++) {
        if (!tiles[r]) continue;
        tile_kinds++;
        tile_total += mj_remaining_count_ex(visible, r,
                                            mjg_max_copies(g));
    }

    /* 漆黒プレート x92..312, y54..166 */
    draw_plate(92, 54, 220, 112, g_assist_mode == MJ_ASSIST_HIGH);
    /* モード表示タグ (右上) */
    C2D_DrawRectSolid(254, 58, 0.5f, 50, 16,
                      g_assist_mode == MJ_ASSIST_HIGH
                          ? COL_PLATE_TEAL_DIM : COL_PLATE_BOT);
    draw_text_center(279, 60, 0.42f,
                     g_assist_mode == MJ_ASSIST_HIGH ? COL_ACCENT
                                                     : COL_WHITE,
                     "%s", assist_mode_name(g_assist_mode));

    if (!selected) {
        draw_text(102, 58, 0.55f, COL_ACCENT, "おすすめ %s切り",
                  tile_name(rank, g->suit));
    } else if (sh_after == 0) {
        draw_text(102, 58, 0.55f, COL_ACCENT, "待ち (%s切り)",
                  tile_name(rank, g->suit));
        if (furiten)
            draw_text(178, 58, 0.5f, C2D_Color32(0xFF, 0x70, 0x70, 0xFF),
                      "フリテン");
    } else {
        draw_text(102, 58, 0.55f, COL_WHITE, "%s切り %dシャンテン",
                  tile_name(rank, g->suit), sh_after);
        if (rank == g->forbidden_discard)
            draw_text(216, 60, 0.45f, C2D_Color32(0xFF, 0x70, 0x70, 0xFF),
                      "食い替え不可");
        else if (g_riichi_select && !riichi_ok[rank])
            draw_text(216, 60, 0.45f, C2D_Color32(0xFF, 0x70, 0x70, 0xFF),
                      "リーチ不可");
    }
    /* 見出し下の金ライン */
    C2D_DrawRectSolid(102, 76, 0.5f, 200, 1, COL_PLATE_GOLD_DIM);

    /* 待ち／受け入れ牌: 9種までは幅20・間隔22。
     * 種類が多い時は幅11・間隔12.5に縮めて16種収める */
    {
        float tw = tile_kinds > 9 ? 11.0f : 20.0f;
        float pitch = tile_kinds > 9 ? 12.5f : 22.0f;
        float fx = 102.0f;
    if (tile_kinds == 0)
        draw_text(102, 88, 0.55f, COL_WHITE, "受け入れなし");
    for (r = 0; r < MJ_RANKS; r++) {
        if (!tiles[r]) continue;
        draw_tile_tex(fx, 80, tw, r, g->suit, 1, 0.0f,
                      C2D_Color32(0xFF, 0xF0, 0x90, 0xFF), 0.0f);
        draw_text(fx, 108, tile_kinds > 9 ? 0.34f : 0.42f, COL_WHITE,
                  "残%d", mj_remaining_count_ex(visible, r,
                                                mjg_max_copies(g)));
        if (sh_after == 0) {
            MjHand hand;
            MjEvalContext ctx;
            MjEvalResult res;
            memset(&hand, 0, sizeof(hand));
            memcpy(hand.counts, counts, sizeof(hand.counts));
            hand.counts[r]++;
            hand.meld_count = meld_n;
            memset(&ctx, 0, sizeof(ctx));
            ctx.suit = g->suit;
            ctx.is_tsumo = 0;
            ctx.win_tile = r;
            ctx.is_dealer = g->dealer == 0;
            ctx.local_yaku_mask = g->local_yaku_mask;
            ctx.custom = g_custom_yaku;
            ctx.custom_count = g_custom_count;
            ctx.max_copies = mjg_max_copies(g);
            ctx.round_wind = (g->round_index / 4) % 4;
            ctx.seat_wind = g->dealer == 0 ? 0 : 1;
            if (mj_evaluate(&hand, &ctx, &res) && res.yaku_mask == 0 &&
                res.local_yaku_mask == 0 && res.custom_mask == 0 &&
                res.yaku_name_count == 0)
                draw_text(fx, 120, tile_kinds > 9 ? 0.30f : 0.36f,
                          C2D_Color32(0xFF, 0xCF, 0x7A, 0xFF),
                          "役なし");
        }
        fx += pitch;
    }
    }
    if (sh_after != 0 && tile_kinds > 0)
        draw_text(102, 120, 0.45f, COL_WHITE, "受け入れ %d枚", tile_total);

    /* 狙いやすい役: ★確定を先に、可能性順に ＞／＝ (左ほど高い) */
    yaku_line[0] = '\0';
    strcat(yaku_line, "狙い ");
    for (i2 = 0; i2 < sel_eval.yaku_count && i2 < 5; i2++) {
        const MjAssistYaku *y = &sel_eval.yaku[i2];
        if (i2 > 0) {
            const MjAssistYaku *prev = &sel_eval.yaku[i2 - 1];
            if (prev->confirmed && y->confirmed)
                strcat(yaku_line, " ");
            else if (prev->confirmed ||
                     prev->possibility - y->possibility > 10)
                strcat(yaku_line, " ＞ ");
            else
                strcat(yaku_line, " ＝ ");
        }
        if (y->confirmed) strcat(yaku_line, "★");
        strcat(yaku_line, assist_yaku_name(y->yaku_bit, y->han));
    }
    draw_text_fit(102, g_assist_reason >= 2 ? 130 : 134, 200, 0.45f,
                  C2D_Color32(0xBF, 0xE8, 0xC8, 0xFF), yaku_line);

    if (g_assist_reason == 0) {
        if (!selected) {
            if (sh_after == 0)
                draw_text(102, 150, 0.48f, COL_WHITE,
                          "テンパイ・牌を選んでください");
            else
                draw_text(102, 150, 0.48f, COL_WHITE,
                          "%dシャンテン・牌を選んでください", sh_after);
        }
        else if (best_rank == rank)
            draw_text(102, 150, 0.48f, COL_ACCENT, "おすすめの切りです");
        else if (best_rank >= 0 && best_eval.shanten == 0)
            draw_text(102, 150, 0.48f, COL_WHITE,
                      "おすすめ: %s切り (テンパイ)",
                      tile_name(best_rank, g->suit));
        else if (best_rank >= 0)
            draw_text(102, 150, 0.48f, COL_WHITE,
                      "おすすめ: %s切り (%dシャンテン)",
                      tile_name(best_rank, g->suit), best_eval.shanten);
        return;
    }

    /* 理由表示 (簡易=1行、詳しく=2行)。受け入れ・危険度・
     * ドラ保持・点数状況から理由を作る。 */
    {
        char line1[192], line2[192];
        const char *danger_sel = "", *danger_best = "";
        int is_dora_sel = 0, is_dora_best = 0, i3;
        for (i3 = 0; i3 < dora_n; i3++) {
            if (dora_ranks[i3] == rank) is_dora_sel = 1;
            if (dora_ranks[i3] == best_rank) is_dora_best = 1;
        }
        if (g->riichi[1]) {
            /* 現物・筋・無筋の簡易危険度 */
            int genbutsu_sel = !!(g->discarded_mask[1] & (1 << rank));
            int genbutsu_best = best_rank >= 0 &&
                !!(g->discarded_mask[1] & (1 << best_rank));
            int suji_sel = rank < 9 &&
                ((rank >= 3 &&
                  (g->discarded_mask[1] & (1 << (rank - 3)))) ||
                 (rank <= 5 &&
                  (g->discarded_mask[1] & (1 << (rank + 3)))));
            int suji_best = best_rank >= 0 && best_rank < 9 &&
                ((best_rank >= 3 &&
                  (g->discarded_mask[1] & (1 << (best_rank - 3)))) ||
                 (best_rank <= 5 &&
                  (g->discarded_mask[1] & (1 << (best_rank + 3)))));
            danger_sel = genbutsu_sel ? "現物で安全"
                         : suji_sel ? "筋で比較的安全" : "無筋で危険";
            danger_best = genbutsu_best ? "現物で安全"
                          : suji_best ? "筋で比較的安全" : "無筋で危険";
        }
        if (!selected || best_rank == rank) {
            if (sh_after == 0)
                snprintf(line1, sizeof(line1),
                         "理由: テンパイ・待ち残り%d枚%s%s",
                         tile_total,
                         danger_sel[0] ? "・" : "", danger_sel);
            else
                snprintf(line1, sizeof(line1),
                         "理由: %dシャンテン・受け入れ%d枚%s%s",
                         sh_after, tile_total,
                         danger_sel[0] ? "・" : "", danger_sel);
            snprintf(line2, sizeof(line2),
                     "ドラ保持%d枚・赤%d枚・残り山%d枚%s",
                     sel_eval.dora_held, sel_eval.aka_held,
                     mjg_wall_remaining(g),
                     is_dora_sel ? "・この牌はドラ" : "");
        } else if (best_rank >= 0) {
            char best_name[16];
            tile_label(best_name, sizeof(best_name), best_rank, g->suit);
            snprintf(line1, sizeof(line1),
                     "推奨 %s切り: %dシャンテン・受け入れ%d枚%s%s",
                     best_name, best_eval.shanten,
                     best_eval.ukeire_tiles,
                     danger_best[0] ? "・" : "", danger_best);
            snprintf(line2, sizeof(line2),
                     "この切り: %dシャンテン・受け入れ%d枚%s%s%s",
                     sh_after, tile_total,
                     danger_sel[0] ? "・" : "", danger_sel,
                     is_dora_sel && !is_dora_best
                         ? "・ドラを切る" : "");
        } else {
            snprintf(line1, sizeof(line1), "理由: 候補がありません");
            line2[0] = '\0';
        }
        if (g_assist_reason >= 2) {
            draw_text_fit(102, 144, 200, 0.42f, COL_WHITE, line1);
            if (line2[0])
                draw_text_fit(102, 157, 200, 0.42f, COL_DIM_TEXT, line2);
        } else {
            draw_text_fit(102, 150, 200, 0.44f,
                          best_rank == rank ? COL_ACCENT : COL_WHITE,
                          line1);
        }
    }
}

/* ---------- 役満チャンス/確定演出 ----------
 * 下画面・手牌のすぐ上に筆文字をまっすぐ大きく出し、下の文章は
 * 付けず、約1.5秒 (90フレーム) で消える。同じ聴牌が続く間は
 * 同じ段階を繰り返し出さず、チャンスから確定への格上げ時だけは
 * 聴牌継続中でも1回出す (core/yakuman_fx.h のラッチ、席ごと)。
 * 聴牌を外して入り直したらまた出す。判定は core
 * (mjg_/mjm_yakuman_state): チャンスは状況次第
 * (ツモり四暗刻・数え役満チャンス等)、確定はどう上がっても役満。
 * CPUはオープンリーチ時だけ判定する (手牌が漏れない)。 */
static YakumanFxLatch g_yakuman_latch[4];
static int g_yakuman_show = 0;
static int g_yakuman_until = 0;
static unsigned g_yakuman_hash = 0;
static int g_yakuman_ctx[5] = { -1, -1, -1, -1, -1 };
static int g_yakuman_discard_total = -1;

static unsigned yakuman_hash_mix(unsigned h, int v)
{
    return (h ^ (unsigned)(v + 0x9e37)) * 16777619u;
}

/* 局が変わったらラッチを戻す。戻り値は演出判定をしてよいか
 * (局終了後は判定せず、表示も消す)。 */
static int yakuman_begin(int mode, int round_index, int honba, int dealer,
                         int discard_total, int phase_over)
{
    int ctx[5], i;
    ctx[0] = mode; ctx[1] = round_index; ctx[2] = honba;
    ctx[3] = dealer; ctx[4] = phase_over ? 1 : 0;
    /* 鳴かれると河から牌が消えて discard_total が1減るため、
     * 1減っただけでは局変わりとしてラッチを戻さない。 */
    if (memcmp(ctx, g_yakuman_ctx, sizeof(ctx)) != 0 ||
        yakuman_fx_discard_drop_is_new_round(g_yakuman_discard_total,
                                             discard_total)) {
        for (i = 0; i < 4; i++) yakuman_fx_reset(&g_yakuman_latch[i]);
        g_yakuman_hash = 0;
        if (phase_over) {
            g_yakuman_show = 0;
            g_yakuman_until = 0;
        }
        memcpy(g_yakuman_ctx, ctx, sizeof(ctx));
    }
    g_yakuman_discard_total = discard_total;
    return !phase_over;
}

static void yakuman_fire(int show_state)
{
    if (show_state <= 0) return;
    g_yakuman_show = show_state;
    g_yakuman_until = g_frame_counter + 90;
    play_se(SE_TAIKO);
}

/* 聴牌状態: 1=聴牌 0=聴牌でない -1=保留 (14枚相当など) */
static int yakuman_tenpai_2p(MjGame *g, int player)
{
    int meld = clamp_count(g->meld_count[player], 4);
    if (mj_tile_total(g->hands[player]) != 13 - 3 * meld) return -1;
    return mj_shanten(g->hands[player], meld) == 0;
}

static int yakuman_tenpai_multi(MjmGame *g, int player)
{
    int meld = clamp_count(g->meld_count[player], 4);
    if (mjm_hand_total(g, player) != 13 - 3 * meld) return -1;
    return mj_shanten34(g->hand[player], meld) == 0;
}

static void draw_yakuman_banner(void)
{
    int remain, alpha, i;
    const char *label;
    u32 main_col, edge_col;
    float scale, y;
    if (!g_yakuman_show || g_frame_counter >= g_yakuman_until) return;
    remain = g_yakuman_until - g_frame_counter;
    alpha = remain > 75 ? (90 - remain) * 255 / 15
          : remain < 15 ? remain * 255 / 15 : 255;
    if (alpha < 0) alpha = 0;
    if (alpha > 255) alpha = 255;
    label = g_yakuman_show >= 2 ? "役満確定" : "役満チャンス";
    scale = g_yakuman_show >= 2 ? 1.7f : 1.45f;
    y = HAND_Y - 52;
    main_col = g_yakuman_show >= 2
        ? C2D_Color32(0xFF, 0x5A, 0x3A, alpha)
        : C2D_Color32(0xFF, 0xD7, 0x5E, alpha);
    edge_col = C2D_Color32(0x20, 0x10, 0x08, alpha);
    /* 縁取り (まっすぐ、傾けない) */
    for (i = 0; i < 8; i++) {
        static const int off[8][2] = {
            { -2, 0 }, { 2, 0 }, { 0, -2 }, { 0, 2 },
            { -2, -2 }, { 2, -2 }, { -2, 2 }, { 2, 2 }
        };
        draw_head_center(160 + off[i][0], y + off[i][1], scale,
                         edge_col, "%s", label);
    }
    draw_head_center(160, y, scale, main_col, "%s", label);
}

/* 2人対局の役満状態 (CPUはオープンリーチ時のみ判定) */
static void yakuman_update_2p(void)
{
    MjGame *g = &g_game;
    unsigned h = 2166136261u;
    int i, player, show = 0;
    if (!yakuman_begin(2, g->round_index, g->honba, g->dealer,
                       g->discard_count[0] + g->discard_count[1],
                       g->phase == MJG_PHASE_OVER))
        return;
    for (i = 0; i < MJ_RANKS; i++) {
        h = yakuman_hash_mix(h, g->hands[0][i]);
        h = yakuman_hash_mix(h, g->hands[1][i] * (g->open_riichi[1] ? 1 : 0));
    }
    h = yakuman_hash_mix(h, g->meld_count[0] * 10 + g->meld_count[1]);
    h = yakuman_hash_mix(h, g->riichi[0] * 16 + g->ippatsu[0] * 8 +
                            g->open_riichi[0] * 4 +
                            g->open_riichi[1] * 2 + g->ippatsu[1]);
    h = yakuman_hash_mix(h, g->dora_indicator_count * 100 +
                            g->discard_count[0] * 10 + g->discard_count[1]);
    h = yakuman_hash_mix(h, g->phase * 10 + g->turn);
    if (h == g_yakuman_hash) return;
    g_yakuman_hash = h;
    for (player = 0; player < 2; player++) {
        int fired;
        if (player > 0 && !g->open_riichi[player]) continue;
        fired = yakuman_fx_update(&g_yakuman_latch[player],
                                  yakuman_tenpai_2p(g, player),
                                  mjg_yakuman_state(g, player));
        if (fired > show) show = fired;
    }
    yakuman_fire(show);
}

static void draw_game_bottom(void)
{
    MjGame *g = &g_game;
    int list[14], n = expand_player_hand(g, list, 14);
    int i;
    draw_background_frame(320, 0);

    if (g->phase == MJG_PHASE_RON_CHECK && g->call_candidate == 0) {
        /* ロン/ポン/チー/カン/見送り (タッチ判定と同じ配置) */
        CallBtn btns[8];
        int nb = build_call_buttons(g, btns, 8), bi;
        for (bi = 0; bi < nb; bi++) {
            float scale;
            if (btns[bi].img < 0 || btns[bi].img >= 12)
                btns[bi].img = BTN_IMG_SKIP;
            scale = btns[bi].w / btn_img_w[btns[bi].img];
            if (!draw_img_button(btns[bi].x, btns[bi].y, btns[bi].img, 1, scale))
                draw_button(btns[bi].x, btns[bi].y, btns[bi].w, btns[bi].h,
                            btns[bi].label, 1,
                            btns[bi].opt == MJG_CALL_RON ? COL_BTN_RON : COL_BTN);
            if (btns[bi].chi_digits[0])
                draw_text(btns[bi].x + btns[bi].w - 30, btns[bi].y + btns[bi].h - 18,
                          0.5f, COL_ACCENT, "%s", btns[bi].chi_digits);
        }
    } else if (g->phase == MJG_PHASE_DISCARD && g->turn == 0) {
        int kan_opts[MJ_RANKS];
        int can_tsumo = mjg_can_tsumo(g, NULL);
        int can_riichi = mjg_can_riichi(g);
        int can_kan = mjg_kan_options(g, kan_opts) > 0;
        if (!draw_img_button(8, 8, BTN_IMG_TSUMO, can_tsumo, 1.0f))
            draw_button(8, 8, 86, 42, "ツモ", can_tsumo, COL_BTN_RON);
        if (g_riichi_select) {
            /* 素材にない文言なので、プレート色に寄せたテキストボタン */
            C2D_DrawRectSolid(112, 8, 0.5f, 96, 42,
                              C2D_Color32(0x12, 0x3A, 0x4A, 0xFF));
            draw_text_center(160, 17, 0.6f, COL_ACCENT, "リーチ取消");
        } else if (!draw_img_button(112, 8, BTN_IMG_RIICHI,
                                    can_riichi, 1.0f)) {
            draw_button(112, 8, 96, 42, "リーチ", can_riichi, COL_BTN);
        }
        if (!draw_img_button(224, 8, BTN_IMG_KAN, can_kan, 1.0f))
            draw_button(224, 8, 84, 42, "カン", can_kan, COL_BTN);
    }

    /* トグル: 鳴きなし / 自動和了 (ON/OFF 画像) */
    if (!draw_img_button(8, 84,
                         g_naki_nashi ? BTN_IMG_NAKI_ON : BTN_IMG_NAKI_OFF,
                         1, 1.0f))
        draw_button(8, 84, 76, 32, "鳴きなし", g_naki_nashi, COL_BTN);
    if (!draw_img_button(8, 120,
                         g_auto_win ? BTN_IMG_AUTO_ON : BTN_IMG_AUTO_OFF,
                         1, 1.0f))
        draw_button(8, 120, 76, 32, "自動和了", g_auto_win, COL_BTN);

    /* オープンリーチ切替 (宣言モード中かつ有効時のみ、左下) */
    if (g_riichi_select && open_riichi_enabled()) {
        draw_plate(OPEN_TOGGLE_X, OPEN_TOGGLE_Y, OPEN_TOGGLE_W,
                   OPEN_TOGGLE_H, g_open_riichi_select);
        if (g_open_riichi_select)
            C2D_DrawRectSolid(OPEN_TOGGLE_X + 2, OPEN_TOGGLE_Y + 2, 0.5f,
                              OPEN_TOGGLE_W - 4, OPEN_TOGGLE_H - 4,
                              COL_PLATE_TEAL_DIM);
        draw_text_center_fit(OPEN_TOGGLE_X + OPEN_TOGGLE_W / 2.0f,
                             OPEN_TOGGLE_Y + 4, OPEN_TOGGLE_W - 8, 0.44f,
                             g_open_riichi_select ? COL_ACCENT : COL_WHITE,
                             g_open_riichi_select ? "オープン ON"
                                                  : "オープン OFF");
    }

    /* アシスト設定ボタン (トグル列の下、漆黒プレート) */
    draw_plate(8, 156, 76, 26, g_assist_mode == MJ_ASSIST_HIGH);
    draw_text_center(46, 161, 0.5f,
                     g_assist_mode == MJ_ASSIST_HIGH ? COL_ACCENT
                                                     : COL_WHITE,
                     "%s", assist_mode_name(g_assist_mode));

    /* 自分の状態表示 */
    {
        int total = mj_tile_total(g->hands[0]);
        int meld_n = clamp_count(g->meld_count[0], 4);
        int sh = mj_shanten(g->hands[0], meld_n);
        if (total == 13 - 3 * meld_n ||
            total == 14 - 3 * meld_n) {
            if (sh == -1)
                draw_text(8, 58, 0.55f, COL_ACCENT, "和了形です");
            else if (sh == 0)
                draw_text(8, 58, 0.55f, COL_ACCENT, "テンパイ！");
            else
                draw_text(8, 58, 0.55f, COL_WHITE, "シャンテン: %d", sh);
        }
        /* リーチ中/フリテンはトグル下の左列へ。旧配置 (x200) は
         * アシストパネルに覆われて読めなかった。 */
        if (g->riichi[0])
            draw_text_fit(8, 188, 80, 0.5f, COL_ACCENT,
                          g->open_riichi[0]
                              ? (g->double_riichi[0]
                                     ? "オープンダブルリーチ中"
                                     : "オープンリーチ中")
                              : (g->double_riichi[0] ? "ダブルリーチ中"
                                                      : "リーチ中"));
        if (mjg_is_furiten(g, 0) && sh == 0)
            draw_text(84, 188, 0.5f,
                      C2D_Color32(0xFF, 0x70, 0x70, 0xFF), "フリテン");
    }

    draw_melds(g, 0, 312, 168, 15, 0);

    /* 手牌（ツモ牌は右端に空き1マスを挟んで分離表示） */
    {
        int separated = player_drawn_separated(g, n);
        int drawn_idx = separated ? n - 1 : -1;
        int red_shown = 0;
        /* リーチできる切りは手牌ごとに判定し直さず1回だけ求める
         * (牌の数だけシャンテン計算が走っていた) */
        int riichi_ok[MJ_RANKS];
        int riichi_ok_valid = g_riichi_select &&
                              mjg_riichi_discards(g, riichi_ok);
        for (i = 0; i < n; i++) {
            float x = hand_tile_x(i, n, separated);
            int y = HAND_Y - (i == g_selected ? HAND_LIFT : 0);
            /* 選択は浮き上がり + tint。牌の周りに枠は描かない。
             * リーチ選択中は切れない牌をグレーアウトする */
            {
                int gray = g_riichi_select &&
                           (list[i] < 0 || list[i] >= MJ_RANKS ||
                            !riichi_ok_valid || !riichi_ok[list[i]]);
                if (list[i] == 4 && red_shown < g->red_in_hand[0]) {
                    g_next_tile_red = 1;
                    red_shown++;
                }
                draw_tile_tex(x, y, HAND_TILE_W, list[i], g->suit, 1, 0.0f,
                              gray ? C2D_Color32(0x40, 0x40, 0x40, 0xFF)
                                   : C2D_Color32(0xFF, 0xF0, 0x90, 0xFF),
                              gray ? 0.65f : (i == g_selected ? 0.35f : 0.0f));
            }
            if (i == drawn_idx)
                draw_text_center(x + HAND_TILE_W / 2.0f, HAND_Y - 16,
                                 0.4f, COL_ACCENT, "ツモ");
        }
    }

    /* アシストパネルは最後に描く (配置上は他要素と重ならない) */
    draw_assist_panel(g, list, n);
    yakuman_update_2p();
    draw_yakuman_banner();
}

/* ---------- 描画: 結果 (v1.16 リメイク + 和了演出) ---------- */
/*
 * mock/result-mock.html / win-effect-mock.png の案を実機へ移したもの。
 * 上画面: 見出し (現行フォントで筆文字の代替) + 和了手牌 (副露は
 * 横向き、和了牌は発光強調) + ドラ/裏ドラ表示 + 役一覧 (翻数付き)。
 * 下画面: 点数 + 点数移動 (精算前 -> 精算後と増減) + 供託/本場 +
 * 次局へ/終了ボタン。流局は聴牌手牌・待ち・ノーテン罰符・供託持ち越し。
 * 演出: ロン/ツモのスタンプ拡大 -> 手牌スタッガ -> 役名を1つずつ ->
 * 点数カウントアップ (青天井は対数スケール) -> 点数移動/ボタン。
 * 役満は放射光 + フラッシュ + ダブル役満表示。任意ボタン/タッチで
 * スキップでき、全体で約2.5〜3.5秒に収める。
 * 通常時の真の役満は一般役を表示せず、青天井時は全部複合表示する。
 * 数え役満は通常時も構成役を表示する (2026-12-24 本人指示)。
 */
#define RESULT_BTN_Y 180
#define RESULT_BTN_H 40
#define RESULT_BTN_W 128
#define RESULT_BTN_X0 24
#define RESULT_BTN_X1 168

static const char *yaku_name(unsigned bit)
{
    switch (bit) {
        case MJ_YAKU_RIICHI:     return "リーチ";
        case MJ_YAKU_DOUBLE_RIICHI: return "ダブルリーチ";
        case MJ_YAKU_TSUMO:      return "ツモ";
        case MJ_YAKU_PINFU:      return "平和";
        case MJ_YAKU_TANYAO:     return "断ヤオ";
        case MJ_YAKU_IIPEIKOU:   return "一盃口";
        case MJ_YAKU_RYANPEIKOU: return "二盃口";
        case MJ_YAKU_CHIITOI:    return "七対子";
        case MJ_YAKU_TOITOI:     return "対々和";
        case MJ_YAKU_SANANKOU:   return "三暗刻";
        case MJ_YAKU_HONCHAN:    return "混チャン";
        case MJ_YAKU_JUNCHAN:    return "純チャン";
        case MJ_YAKU_CHINITSU:   return "清一色";
        case MJ_YAKU_HONITSU:    return "混一色";
        case MJ_YAKU_YAKUHAI:    return "役牌";
        case MJ_YAKU_SUUANKOU:   return "四暗刻";
        case MJ_YAKU_CHUUREN:    return "九蓮宝燈";
        case MJ_YAKU_RYUU:       return "緑一色";
        case MJ_YAKU_KAZOE:      return "数え役満";
        case MJ_YAKU_RINSHAN:    return "嶺上開花";
        case MJ_YAKU_IPPATSU:    return "一発";
        case MJ_YAKU_CHANKAN:    return "槍槓";
        case MJ_YAKU_HAITEI:     return "海底摸月";
        case MJ_YAKU_HOUTEI:     return "河底撈魚";
        case MJ_YAKU_IKKI:       return "一気通貫";
        case MJ_YAKU_SANKANTSU:  return "三槓子";
        case MJ_YAKU_HONROUTOU:  return "混老頭";
        case MJ_YAKU_TENHOU:     return "天和";
        case MJ_YAKU_CHIIHOU:    return "地和";
        case MJ_YAKU_SUUKANTSU:  return "四槓子";
        case MJ_YAKU_SUUANKOU_TANKI: return "四暗刻単騎";
        case MJ_YAKU_JUNSEI_CHUUREN: return "純正九蓮宝燈";
        default:                 return "";
    }
}

static const char *local_yaku_name(MjLocalMask bit)
{
    int i;
    for (i = 0; i < MJ_LOCAL_COUNT; i++)
        if (g_local_defs[i].bit == bit) return g_local_defs[i].name;
    return "";
}

/* 役一覧の1行 */
typedef struct {
    char name[64];
    char voice[64];    /* 読み上げ名 (空なら name を読む) */
    char han[40];
    char note[32];     /* 「（役満のため無効）」など */
    int yakuman;
    int custom;        /* 自作役 (名前はシステムフォントで描く) */
    int minus;         /* マイナス翻 (赤系で描く) */
} ResultRow;
#define RESULT_MAX_ROWS 96
static int multi_result_rows(int p, ResultRow *rows, int max_rows);

/* 役一覧を作る。役満役を先に、一般役、最後にドラ類を1行にまとめる。
 * 通常時の真の役満は一般役とドラ類を出さない (青天井は全部出す)。
 * 数え役満は構成役が本体なので通常時も一般役・ドラ類を出す。 */
static int build_result_rows(ResultRow *rows, int max_rows)
{
    MjGame *g = &g_game;
    MjEvalResult *r = &g->win_result;
    int n = 0, pass, menzen;
    int show_general = mj_result_show_general_yaku(r);
    unsigned bit;
    if (g->winner < 0) return 0;
    memset(rows, 0, sizeof(ResultRow) * (size_t)max_rows);
    menzen = mjg_is_menzen(g, g->winner);
    if (r->yaku_name_count > 0) {
        /* 字牌和了: simscore の役名一覧が正本 (字一色・役牌等)。
         * 役満を先に、一般役は通常時の役満では出さない既存方針に従う。 */
        for (pass = 0; pass < 2; pass++) {
            int i;
            for (i = 0; i < r->yaku_name_count && i < 32; i++) {
                int han = r->yaku_hans[i];
                int is_yakuman = han >= 13;
                int open_pay, ci;
                if (!r->yaku_names[i] || !r->yaku_names[i][0]) continue;
                /* オープンリーチ振り込みの役満払いは「2翻」でなく
                   「役満払い」と出し、一般役を隠す時もこの行は残す */
                open_pay = r->open_riichi_yakuman &&
                    (strcmp(r->yaku_names[i], "オープンリーチ") == 0 ||
                     strcmp(r->yaku_names[i],
                            "オープンダブルリーチ") == 0);
                if (pass == 0 && !is_yakuman && !open_pay) continue;
                if (pass == 1 && (is_yakuman || open_pay)) continue;
                if (!show_general && !is_yakuman && !open_pay) continue;
                if (n >= max_rows) return n;
                snprintf(rows[n].name, sizeof(rows[n].name), "%s",
                         r->yaku_names[i]);
                if (r->yaku_voice_names[i])
                    snprintf(rows[n].voice, sizeof(rows[n].voice),
                             "%s", r->yaku_voice_names[i]);
                rows[n].yakuman = is_yakuman || open_pay;
                rows[n].minus = han < 0;
                for (ci = 0; ci < g_custom_count &&
                     ci < CUSTOM_YAKU_MAX; ci++)
                    if (strcmp(g_custom_yaku[ci].name,
                               r->yaku_names[i]) == 0)
                        rows[n].custom = 1;
                if (open_pay)
                    snprintf(rows[n].han, sizeof(rows[n].han),
                             "役満払い");
                else if (is_yakuman && !r->aotenjou)
                    snprintf(rows[n].han, sizeof(rows[n].han), "%s",
                             han >= 26 ? "ダブル役満" : "役満");
                else
                    snprintf(rows[n].han, sizeof(rows[n].han),
                             "%d翻", han);
                n++;
            }
        }
        if ((r->yaku_mask & MJ_YAKU_KAZOE) &&
            mj_result_show_kazoe_row(r) && n < max_rows) {
            snprintf(rows[n].name, sizeof(rows[n].name), "数え役満");
            snprintf(rows[n].han, sizeof(rows[n].han), "役満");
            rows[n].yakuman = 1;
            n++;
        }
    } else
    for (pass = 0; pass < 2; pass++) {
        for (bit = 1; bit <= MJ_YAKU_JUNSEI_CHUUREN; bit <<= 1) {
            int is_yakuman = mj_yaku_is_yakuman(bit);
            if (!(r->yaku_mask & bit)) continue;
            /* 数え役満は役ではないので行に出さない。構成役+合計
               「13翻以上」+右下ラベル「数え役満」で示す */
            if (bit == MJ_YAKU_KAZOE &&
                !mj_result_show_kazoe_row(r)) continue;
            if (pass == 0 && !is_yakuman) continue;
            if (pass == 1 && is_yakuman) continue;
            if (!show_general && !is_yakuman) continue;
            if (n >= max_rows) return n;
            snprintf(rows[n].name, sizeof(rows[n].name), "%s",
                     yaku_name(bit));
            rows[n].yakuman = is_yakuman;
            if (bit == MJ_YAKU_KAZOE) {
                snprintf(rows[n].han, sizeof(rows[n].han), "役満");
            } else if (is_yakuman && !r->aotenjou) {
                int han = mj_yaku_han(bit, menzen);
                snprintf(rows[n].han, sizeof(rows[n].han), "%s",
                         han >= 26 ? "ダブル役満" : "役満");
            } else {
                snprintf(rows[n].han, sizeof(rows[n].han), "%d翻",
                         mj_yaku_han(bit, menzen));
            }
            n++;
        }
        /* ローカル役56種 */
        {
            int li;
            for (li = 0; li < MJ_LOCAL_COUNT; li++) {
                MjLocalMask lbit = 1ULL << li;
                int is_yakuman = mj_local_yaku_is_yakuman(lbit);
                /* オープンリーチ振り込みは「2翻」でなく「役満払い」。
                   一般役を隠す通常役満表示でもこの行は残す */
                int open_pay = r->open_riichi_yakuman &&
                               lbit == MJ_LOCAL_OPEN_RIICHI;
                if (!(r->local_yaku_mask & lbit)) continue;
                if (pass == 0 && !is_yakuman && !open_pay) continue;
                if (pass == 1 && (is_yakuman || open_pay)) continue;
                if (!show_general && !is_yakuman && !open_pay) continue;
                if (n >= max_rows) return n;
                /* オープンダブルは名前もその表記にする (翻数だけ3に
                 * しても「オープンリーチ 3翻」と出てしまうため) */
                snprintf(rows[n].name, sizeof(rows[n].name), "%s",
                         (lbit == MJ_LOCAL_OPEN_RIICHI &&
                          g->double_riichi[g->winner])
                             ? "オープンダブルリーチ"
                             : local_yaku_name(lbit));
                rows[n].yakuman = is_yakuman || open_pay;
                if (open_pay) {
                    snprintf(rows[n].han, sizeof(rows[n].han),
                             "役満払い");
                } else if (is_yakuman && !r->aotenjou) {
                    int han = mj_local_yaku_han(lbit, menzen);
                    snprintf(rows[n].han, sizeof(rows[n].han), "%s",
                             han >= 26 ? "ダブル役満" : "役満");
                } else {
                    int lhan = mj_local_yaku_han(lbit, menzen);
                    if (lbit == MJ_LOCAL_OPEN_RIICHI &&
                        g->double_riichi[g->winner]) lhan = 3;
                    snprintf(rows[n].han, sizeof(rows[n].han), "%d翻", lhan);
                }
                n++;
            }
        }
        /* 自作役。役満は役満の段、正の翻とマイナス翻は通常の段に
         * 出す。通常計算の役満では自作役も無効になるが、行だけは
         * 「（役満のため無効）」と添えて表示する。 */
        {
            int ci, sign_pass;
            for (sign_pass = 0; sign_pass < 2; sign_pass++) {
                for (ci = 0; ci < g_custom_count &&
                     ci < CUSTOM_YAKU_MAX; ci++) {
                    const CustomYaku *cy = &g_custom_yaku[ci];
                    int is_yakuman = cy->yakuman_mult > 0;
                    int invalid;
                    if (!(r->custom_mask & (1u << ci))) continue;
                    if (pass == 0 && !is_yakuman) continue;
                    if (pass == 1 && is_yakuman) continue;
                    if (sign_pass == 0 && cy->han < 0) continue;
                    if (sign_pass == 1 && cy->han >= 0) continue;
                    if (n >= max_rows) return n;
                    invalid = !show_general && !is_yakuman;
                    snprintf(rows[n].name, sizeof(rows[n].name),
                             "%s", cy->name);
                    rows[n].yakuman = is_yakuman;
                    rows[n].custom = 1;
                    rows[n].minus = cy->han < 0;
                    if (invalid)
                        snprintf(rows[n].note, sizeof(rows[n].note),
                                 "（役満のため無効）");
                    if (is_yakuman && !r->aotenjou)
                        custom_han_label(cy, rows[n].han,
                                         sizeof(rows[n].han));
                    else if (is_yakuman)
                        snprintf(rows[n].han, sizeof(rows[n].han),
                                 "%d翻", 13 * cy->yakuman_mult);
                    else
                        snprintf(rows[n].han, sizeof(rows[n].han),
                                 "%d翻", cy->han);
                    n++;
                }
            }
        }
    }
    if (show_general &&
        (r->dora_count > 0 || r->uradora_count > 0 || r->aka_count > 0) &&
        n < max_rows) {
        char *p = rows[n].name;
        size_t left = sizeof(rows[n].name);
        int wrote = 0;
        rows[n].name[0] = '\0';
        if (r->dora_count > 0) {
            int k = snprintf(p, left, "ドラ %d", r->dora_count);
            if (k > 0 && (size_t)k < left) { p += k; left -= (size_t)k; }
            wrote = 1;
        }
        if (r->uradora_count > 0) {
            int k = snprintf(p, left, "%s裏ドラ %d", wrote ? "・" : "",
                             r->uradora_count);
            if (k > 0 && (size_t)k < left) { p += k; left -= (size_t)k; }
            wrote = 1;
        }
        if (r->aka_count > 0)
            snprintf(p, left, "%s赤ドラ %d", wrote ? "・" : "",
                     r->aka_count);
        snprintf(rows[n].han, sizeof(rows[n].han), "%d翻",
                 r->dora_count + r->uradora_count + r->aka_count);
        rows[n].yakuman = 0;
        n++;
    }
    return n;
}

static int result_yaku_count(void)
{
    static ResultRow rows[RESULT_MAX_ROWS];
    return build_result_rows(rows, RESULT_MAX_ROWS);
}

/* 演出の時間配分 (フレーム単位、60fps想定) */
/* 役1行のフェードインにかかるフレーム数。読み上げはこの表示が
 * 終わってから始める (表示前に声だけ出ないようにする)。 */
#define FX_YAKU_FADE_FRAMES 12
static int fx_yaku_interval(void)
{
    int n = g_fx_yaku_n > 0 ? g_fx_yaku_n : 1;
    int iv;
    if (g_voice_on && g_se_volume > 0) {
        /* 役を表示 (フェードイン完了) →読み上げる→次の役、の順序。
         * 読み上げ中は voice_is_busy() で演出フレームを止めるので、
         * ここは表示完了から読み上げ開始までの間と、読み上げ終了後
         * 次の役が出るまでの間だけを決める。 */
        return FX_YAKU_FADE_FRAMES + 6;
    }
    iv = 96 / n;
    if (iv > 15) iv = 15;
    if (iv < 7) iv = 7;
    return iv;
}
static int fx_yaku_start(void) { return 48; }
/* 読み上げ開始は役の表示 (フェードイン) 完了後。読み上げOFF時の
 * 打牌音は従来どおり役が出始める瞬間に鳴らす。 */
static int fx_yaku_sound_delay(void)
{
    return (g_voice_on && g_se_volume > 0) ? FX_YAKU_FADE_FRAMES : 0;
}
static int fx_count_start(void)
{
    if (g_fx_count_start >= 0) return g_fx_count_start;
    if (g_game.winner < 0) return 72;
    return fx_yaku_start() + g_fx_yaku_n * fx_yaku_interval() + 8;
}
#define FX_COUNT_DUR 52
static int result_fx_total_calc(void)
{
    if (g_game.winner < 0) return 124;
    return fx_count_start() + FX_COUNT_DUR + 16;
}

static void enter_result(void)
{
    if (!g_result_counted) {
        g_result_counted = 1;
        g_match_rounds++;
        /* 雀玉: 自分の満貫以上 +50 / 役満 +500 (観戦は除く) */
        if (!g_watch && g_game.winner == 0) {
            if (g_game.win_result.is_yakuman ||
                g_game.win_result.yakuman_count > 0)
                gacha_gain(500, "役満和了");
            else if (g_game.win_result.han >= 5)
                gacha_gain(50, "満貫以上の和了");
        } else if (!g_watch && g_game.nagashi_points[0] > 0) {
            gacha_gain(50, "流し満貫");
        }
        if (g_game.winner >= 0) {
            g_match_wins[g_game.winner]++;
            if (mj_points_cmp(g_game.win_points,
                              g_match_best_points) > 0)
                g_match_best_points = g_game.win_points;
        }
    }
    /* 手牌オープン -> 呑太鼓 -> 点棒の支払い、の順に鳴らす */
    play_se(SE_OPEN);
    if (g_game.winner >= 0) {
        play_se_delayed(SE_TAIKO, 24);
        play_se_delayed(SE_PAY, 72);
    }
    g_ui = UI_RESULT;
    g_fx_count_start = -1;
    g_fx_frame = 0;
    g_fx_yaku_frame = 0;
    g_fx_yaku_n = result_yaku_count();
    g_fx_total = result_fx_total_calc();
}

static float fx_clamp01(float v)
{
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}
/* start から dur フレームで 0->1 (ease-out cubic)。
 * fx_progress は役表示・読み上げ進行の時計、fx_progress_anim は
 * 読み上げ中も止まらないアニメーションの時計で進む。 */
static float fx_progress_at(int frame, int start, int dur)
{
    float t = fx_clamp01((float)(frame - start) / (float)dur);
    float u = 1.0f - t;
    return 1.0f - u * u * u;
}
static float fx_progress(int start, int dur)
{
    return fx_progress_at(g_fx_yaku_frame, start, dur);
}
static float fx_progress_anim(int start, int dur)
{
    return fx_progress_at(g_fx_frame, start, dur);
}
static u32 fx_col(int r, int gg, int b, float alpha)
{
    int a = (int)(fx_clamp01(alpha) * 255.0f);
    return C2D_Color32(r, gg, b, a);
}

/* 右寄せテキスト (本文=明朝 / 見出し=筆文字) */
static void draw_text_right_f(C2D_Font font, float x_right, float y,
                              float scale, u32 color, const char *str)
{
    C2D_Text t;
    float w = 0, h = 0;
    if (text_parse_f(font, &t, str) == NULL) return;
    C2D_TextOptimize(&t);
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    C2D_DrawText(&t, C2D_WithColor, x_right - w, y, 0.5f,
                 scale, scale, color);
}
static void draw_text_right(float x_right, float y, float scale,
                            u32 color, const char *str)
{
    draw_text_right_f(g_font_body, x_right, y, scale, color, str);
}
/* 中央寄せ + 幅に収まるよう縮小 (点数など数値は本文=明朝のまま) */
static void draw_text_center_fit(float cx, float y, float max_w,
                                 float scale, u32 color, const char *str)
{
    C2D_Text t;
    float w = 0, h = 0;
    if (text_parse(&t, str) == NULL) return;
    C2D_TextOptimize(&t);
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    if (w > max_w && w > 0) scale *= max_w / w;
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    C2D_DrawText(&t, C2D_WithColor, cx - w / 2.0f, y, 0.5f,
                 scale, scale, color);
}

/* 結果画面の背景: 暗い緑のグラデーション + 金枠 + 四隅のL字 */
static void draw_result_bg(float w)
{
    int i;
    /* 装備中の卓背景を結果画面にも反映する (既定は暗い緑)。
     * 結果画面らしく対局中より少し暗く落とす。 */
    const GachaPrize *felt = gacha_equip_prize(GACHA_KIND_FELT);
    int tr = felt ? (int)(((felt->rgb >> 16) & 0xFF) * 0.85f) : 0x18;
    int tg = felt ? (int)(((felt->rgb >> 8) & 0xFF) * 0.85f) : 0x25;
    int tb = felt ? (int)((felt->rgb & 0xFF) * 0.85f) : 0x21;
    int br = felt ? tr * 3 / 4 : 0x11;
    int bg = felt ? tg * 3 / 4 : 0x1B;
    int bb = felt ? tb * 3 / 4 : 0x18;
    for (i = 0; i < 60; i++) {
        float t = i / 59.0f;
        int r = (int)(tr + (br - tr) * t + 0.5f);
        int g = (int)(tg + (bg - tg) * t + 0.5f);
        int b = (int)(tb + (bb - tb) * t + 0.5f);
        C2D_DrawRectSolid(0, i * 4.0f, 0.5f, w, 4.0f,
                          C2D_Color32(r, g, b, 0xFF));
    }
    if (g_gacha_ready && g_gacha.equip[GACHA_KIND_FELT] == 5) {
        int k;
        for (k = 0; k < 70; k++) {
            float sx = (float)((k * 73 + 31) % 400) * (w / 400.0f);
            float sy = (float)((k * 47 + 13) % 236);
            int tw = (k + g_frame_counter / 20) % 3;
            C2D_DrawRectSolid(sx, sy, 0.5f, tw == 0 ? 2.0f : 1.0f,
                              1.0f,
                              C2D_Color32(0xFF, 0xFF, 0xE8,
                                          tw == 0 ? 0xC0 : 0x70));
        }
    }
    /* 内側の細い金枠 */
    {
        u32 gold = C2D_Color32(0xC9, 0xA8, 0x4C, 0x88);
        C2D_DrawRectSolid(5, 5, 0.5f, w - 10, 1, gold);
        C2D_DrawRectSolid(5, 234, 0.5f, w - 10, 1, gold);
        C2D_DrawRectSolid(5, 5, 0.5f, 1, 230, gold);
        C2D_DrawRectSolid(w - 6, 5, 0.5f, 1, 230, gold);
    }
    /* 四隅の金L字 */
    {
        u32 gold = C2D_Color32(0xE8, 0xC9, 0x6A, 0xFF);
        C2D_DrawRectSolid(3, 3, 0.5f, 16, 2, gold);
        C2D_DrawRectSolid(3, 3, 0.5f, 2, 16, gold);
        C2D_DrawRectSolid(w - 19, 3, 0.5f, 16, 2, gold);
        C2D_DrawRectSolid(w - 5, 3, 0.5f, 2, 16, gold);
        C2D_DrawRectSolid(3, 235, 0.5f, 16, 2, gold);
        C2D_DrawRectSolid(3, 221, 0.5f, 2, 16, gold);
        C2D_DrawRectSolid(w - 19, 235, 0.5f, 16, 2, gold);
        C2D_DrawRectSolid(w - 5, 221, 0.5f, 2, 16, gold);
    }
}

/* 役満の放射光 */
static void draw_rays(float cx, float cy, float alpha, float rot)
{
    int i;
    for (i = 0; i < 16; i++) {
        float a = rot + i * 0.3926991f;   /* 22.5度ずつ */
        float len = (i % 2 == 0) ? 330.0f : 240.0f;
        u32 col = fx_col(0xF2, 0xD9, 0x8C, alpha * (i % 2 == 0 ? 1.0f : 0.6f));
        C2D_DrawLine(cx, cy, col, cx + cosf(a) * len, cy + sinf(a) * len,
                     fx_col(0xF2, 0xD9, 0x8C, 0.0f), 2.0f, 0.5f);
    }
}

/* 副露1組の幅 (牌幅 w のとき) */
static float result_meld_width(const MjMeld *m, float w, int added_kan)
{
    float h = w * TILE_IMG_H / TILE_IMG_W;
    if (m->kind == MJ_MELD_CHI || m->kind == MJ_MELD_PON || added_kan)
        return 2 * w + h + 2;
    if (m->kind == MJ_MELD_KAN_CLOSED)
        return 4 * w + 3;
    return 3 * w + h + 3;
}

/* 結果画面用の副露描画 (横向き牌あり、スタッガ付き)。
 * *tile_idx は演出の通し番号で、描いた枚数ぶん進める。 */
static float draw_result_meld(float x, float y, float w, const MjMeld *m,
                              MjSuit suit, int red_count, int added_kan,
                              int *tile_idx)
{
    float h = w * TILE_IMG_H / TILE_IMG_W;
    float cx = x;
    int i, count = (m->kind == MJ_MELD_CHI || m->kind == MJ_MELD_PON ||
                    added_kan) ? 3 : 4;
    int side_idx = (m->kind == MJ_MELD_CHI) ? 0 :
                   (m->kind == MJ_MELD_PON) ? 1 :
                   (m->kind == MJ_MELD_KAN_OPEN) ? 1 : -1;
    for (i = 0; i < count; i++) {
        int rank = (m->kind == MJ_MELD_CHI) ? m->rank + i : m->rank;
        int face = 1;
        float alpha = fx_progress_anim(20 + (*tile_idx) * 3, 14);
        float dy = (1.0f - alpha) * 14.0f;
        (*tile_idx)++;
        if (red_count > 0 && rank == 4 &&
            !(m->kind == MJ_MELD_KAN_CLOSED && (i == 0 || i == 3))) {
            g_next_tile_red = 1;
            red_count--;
        }
        if (m->kind == MJ_MELD_KAN_CLOSED && (i == 0 || i == 3)) face = 0;
        if (i == side_idx) {
            float ox, oy;
            mj_sideways_tile_origin(cx, y, w, &ox, &oy);
            draw_tile_tex(ox, oy + dy, w, rank, suit, face,
                          1.5707963f,
                          C2D_Color32(0x0A, 0x12, 0x10, 0xFF),
                          1.0f - alpha);
            cx += h + 1;
        } else {
            draw_tile_tex(cx, y + dy, w, rank, suit, face, 0.0f,
                          C2D_Color32(0x0A, 0x12, 0x10, 0xFF),
                          1.0f - alpha);
            cx += w + 1;
        }
    }
    if (added_kan) {
        float ox, oy;
        float alpha = fx_progress_anim(20 + (*tile_idx) * 3, 14);
        float dy = (1.0f - alpha) * 14.0f;
        (*tile_idx)++;
        if (red_count > 0 && m->rank == 4) g_next_tile_red = 1;
        mj_sideways_tile_origin(x + w + 1, y, w, &ox, &oy);
        draw_tile_tex(ox, oy - w * 0.55f + dy, w, m->rank, suit, 1,
                      1.5707963f, C2D_Color32(0x0A, 0x12, 0x10, 0xFF),
                      1.0f - alpha);
    }
    return cx - x;
}

/*
 * 手牌+副露を中央寄せで描く。win_tile >= 0 なら和了牌を右に離して
 * 発光強調する (ツモは手牌から1枚抜き、ロンは手牌の外から足す)。
 * 牌幅は max_w に収まるよう自動で縮める。
 */
static void draw_result_hand(int player, float cx, float y, float max_w,
                             float max_tile_w, int win_tile)
{
    MjGame *g = &g_game;
    int counts[MJ_RANKS];
    int list[14], n, i, tile_idx = 0;
    int red_left = g->red_in_hand[player];
    int win_red = 0;
    float w = max_tile_w, total, x;

    if (player != 0 && player != 1) return;
    if (win_tile < -1 || win_tile >= MJ_RANKS) win_tile = -1;
    memcpy(counts, g->hands[player], sizeof(counts));
    if (win_tile >= 0 && g->win_by_tsumo && counts[win_tile] > 0)
        counts[win_tile]--;
    n = expand_hand(counts, list, 14);

    /* 和了牌が赤5かどうか */
    if (win_tile == 4) {
        if (g->win_by_tsumo) {
            if (red_left > 0) { win_red = 1; red_left--; }
        } else if (g->pending_chankan && g->red_added_kan) {
            win_red = 1;
        } else {
            int opp = 1 - player;
            if (g->discard_count[opp] > 0 &&
                g->discard_count[opp] <= MJG_MAX_DISCARDS &&
                g->red_discard[opp][g->discard_count[opp] - 1])
                win_red = 1;
        }
    }

    total = n * w + (n > 0 ? n - 1 : 0);
    if (win_tile >= 0) total += 9 + w;
    for (i = 0; i < clamp_count(g->meld_count[player], 4); i++)
        total += 10 + result_meld_width(&g->melds[player][i], w,
                                  g->meld_added_kan[player][i]);
    /* 隙間 (9/10px) は牌幅と一緒に縮まないため、1回の比例縮小では
     * まだ max_w を超えることがある。収まるまで繰り返す */
    while (total > max_w && total > 0 && w > 4.0f) {
        w *= max_w / total;
        total = n * w + (n > 0 ? n - 1 : 0);
        if (win_tile >= 0) total += 9 + w;
        for (i = 0; i < clamp_count(g->meld_count[player], 4); i++)
            total += 10 + result_meld_width(&g->melds[player][i], w,
                                  g->meld_added_kan[player][i]);
    }
    x = cx - total / 2.0f;

    for (i = 0; i < n; i++) {
        float alpha = fx_progress_anim(20 + tile_idx * 3, 14);
        float dy = (1.0f - alpha) * 14.0f;
        tile_idx++;
        if (list[i] == 4 && red_left > 0) {
            g_next_tile_red = 1;
            red_left--;
        }
        draw_tile_tex(x, y + dy, w, list[i], g->suit, 1, 0.0f,
                      C2D_Color32(0x0A, 0x12, 0x10, 0xFF), 1.0f - alpha);
        x += w + 1;
    }
    if (win_tile >= 0) {
        float alpha = fx_progress_anim(20 + tile_idx * 3, 14);
        float dy = (1.0f - alpha) * 14.0f;
        float h = w * TILE_IMG_H / TILE_IMG_W;
        float wx = x + 8, wy = y - 5 + dy;
        tile_idx++;
        /* 発光: 金の円を重ねてにじませる */
        C2D_DrawCircleSolid(wx + w / 2.0f, wy + h / 2.0f, 0.5f, w * 0.95f,
                            fx_col(0xF2, 0xD9, 0x8C, 0.16f * alpha));
        C2D_DrawCircleSolid(wx + w / 2.0f, wy + h / 2.0f, 0.5f, w * 0.72f,
                            fx_col(0xF2, 0xD9, 0x8C, 0.22f * alpha));
        if (win_red) g_next_tile_red = 1;
        if (alpha < 1.0f)
            draw_tile_tex(wx, wy, w, win_tile, g->suit, 1, 0.0f,
                          C2D_Color32(0x0A, 0x12, 0x10, 0xFF), 1.0f - alpha);
        else
            draw_tile_tex(wx, wy, w, win_tile, g->suit, 1, 0.0f,
                          C2D_Color32(0xFF, 0xF0, 0x90, 0xFF), 0.32f);
        draw_text_center(wx + w / 2.0f, y + h + 2, 0.38f,
                         fx_col(0xF2, 0xD9, 0x8C, alpha), "和了牌");
        x = wx + w + 1;
    }
    for (i = 0; i < clamp_count(g->meld_count[player], 4); i++) {
        x += 9;
        x += draw_result_meld(x, y, w, &g->melds[player][i], g->suit,
                              g->red_meld_count[player][i],
                              g->meld_added_kan[player][i], &tile_idx);
    }
}

/* ドラ表示・裏ドラ表示の行 */
static void draw_result_dora(float x, float y, int show_ura)
{
    MjGame *g = &g_game;
    int i;
    float cx = x;
    if (g->dora_display <= 0) {
        draw_text(cx, y + 2, 0.45f, COL_DIM_TEXT, "ドラなし");
        return;
    }
    draw_text(cx, y + 2, 0.45f, COL_DIM_TEXT, "ドラ表示");
    cx += 62;
    /* ドラ表示は河と同寸・同ピッチに統一する */
    for (i = 0; i < clamp_count(g->dora_indicator_count,
                                    MJG_MAX_DORA_INDICATORS); i++) {
        g_next_tile_no_glow = 1;
        draw_tile_tex(cx, y, RIVER_TILE_W, g->dora_indicators[i], g->suit, 1, 0.0f,
                      COL_WHITE, 0.0f);
        cx += RIVER_PITCH;
    }
    if (show_ura) {
        cx += 8;
        draw_text(cx, y + 2, 0.45f, COL_DIM_TEXT, "裏ドラ表示");
        cx += 78;
        for (i = 0; i < clamp_count(g->dora_indicator_count,
                                    MJG_MAX_DORA_INDICATORS); i++) {
            g_next_tile_no_glow = 1;
            draw_tile_tex(cx, y, RIVER_TILE_W, g->ura_indicators[i], g->suit, 1,
                          0.0f, COL_WHITE, 0.0f);
            cx += RIVER_PITCH;
        }
    }
}

/* 役満の倍数ラベル (ダブル役満など) */
static void yakuman_label(char *buf, size_t size, int count)
{
    const char *prefix = count >= 6 ? "六倍"
                       : count == 5 ? "五倍"
                       : count == 4 ? "四倍"
                       : count == 3 ? "トリプル"
                       : count == 2 ? "ダブル" : "";
    if (count >= 7)
        snprintf(buf, size, "%d倍役満", count);
    else
        snprintf(buf, size, "%s役満", prefix);
}

/* 満貫・跳満などのラベル。青天井も合計翻数で決める
 * (26翻=ダブル役満、役満未満は満貫〜三倍満)。core 共用。 */
static const char *limit_label(const MjEvalResult *r, char *buf, size_t size)
{
    return mj_result_limit_name(r, buf, size);
}

/* 役一覧プレート (上画面下部) */
static void draw_result_yaku_plate(void)
{
    MjGame *g = &g_game;
    MjEvalResult *r = &g->win_result;
    static ResultRow rows[RESULT_MAX_ROWS];
    int n = build_result_rows(rows, RESULT_MAX_ROWS);
    MjResultPlateLayout lay;
    int i;
    char buf[64], label_buf[32];
    float total_alpha;

    /* 行数に応じて2列化+ピッチ/文字を比例縮小する (core の配置計算。
     * 役数最大級でも行が重ならずプレートからはみ出さない) */
    mj_result_plate_layout(n, &lay);
    draw_plate(16, 110, 368, 122, r->is_yakuman ? 1 : 0);
    for (i = 0; i < n; i++) {
        int col = lay.cols == 1 ? 0 : i / lay.rows_per_col;
        int row = lay.cols == 1 ? i : i % lay.rows_per_col;
        float x = lay.col_x[col];
        float y = 116 + (84.0f - lay.rows_per_col * lay.pitch) / 2.0f
                + row * lay.pitch;
        float han_right = x + lay.col_w;
        float alpha = fx_progress(fx_yaku_start() + i * fx_yaku_interval(),
                                  FX_YAKU_FADE_FRAMES);
        float dx = (1.0f - alpha) * -18.0f;
        float sc = lay.scale;
        u32 name_col = rows[i].yakuman
            ? fx_col(0xF6, 0xE3, 0xA1, alpha)
            : fx_col(0xE8, 0xF0, 0xEA, alpha);
        float han_w = text_width(sc, rows[i].han);
        float note_w = rows[i].note[0]
                     ? text_width(sc * 0.8f, rows[i].note) + 4.0f : 0;
        float name_max = lay.col_w - han_w - note_w - 8.0f;
        u32 han_col = rows[i].minus
                    ? fx_col(0xFF, 0x70, 0x70, alpha)
                    : fx_col(0xF2, 0xD9, 0x8C, alpha);
        if (name_max < 24.0f) name_max = 24.0f;
        /* 長い役名 (ドラ内訳・自作役名など) は翻数と重ならないよう
         * 実描画幅で縮める。翻数自体も列幅を超えたら縮める。
         * 自作役名だけシステムフォントで描く。 */
        if (rows[i].custom)
            draw_custom_name_fit(x + dx, y, name_max, sc, name_col,
                                 rows[i].name);
        else
            draw_head_fit(x + dx, y, name_max, sc, name_col,
                          rows[i].name);
        if (rows[i].note[0]) {
            float nw = rows[i].custom
                     ? custom_name_width(sc, rows[i].name)
                     : text_width(sc, rows[i].name);
            if (nw > name_max) nw = name_max;
            draw_text_fit(x + dx + nw + 4, y + sc * 6.0f,
                          lay.col_w - nw - han_w - 8.0f, sc * 0.8f,
                          fx_col(0xB8, 0xC8, 0xC0, alpha), rows[i].note);
        }
        if (han_w > lay.col_w - 32.0f && han_w > 0) {
            float hs = sc * (lay.col_w - 32.0f) / han_w;
            float hw2 = text_width(hs, rows[i].han);
            draw_text(han_right + dx - hw2, y, hs, han_col,
                      "%s", rows[i].han);
        } else {
            draw_text_right(han_right + dx, y, sc, han_col, rows[i].han);
        }
    }
    /* 合計行 */
    total_alpha = fx_progress(fx_yaku_start() + n * fx_yaku_interval(), 12);
    C2D_DrawRectSolid(32, 204, 0.5f, 336, 1,
                      fx_col(0xC9, 0xA8, 0x4C, 0.6f * total_alpha));
    if (r->is_yakuman && !r->aotenjou &&
        !(r->yaku_mask & MJ_YAKU_KAZOE))
        yakuman_label(buf, sizeof(buf), r->yakuman_count);
    else if (r->is_yakuman && !r->aotenjou)
        /* 数え役満: 構成役の合計は13翻以上 (han は13に丸めてある) */
        snprintf(buf, sizeof(buf), "合計 13翻以上 %d符", r->fu);
    else
        snprintf(buf, sizeof(buf), "合計 %d翻 %d符", r->han, r->fu);
    /* 左の合計と右のラベルが重ならないよう両方 fit で描く */
    if (r->is_yakuman && !r->aotenjou &&
        !(r->yaku_mask & MJ_YAKU_KAZOE))
        draw_head_fit(34, 208, 190, 0.55f,
                      fx_col(0x7F, 0xE3, 0xD0, total_alpha), buf);
    else
        draw_text_fit(34, 208, 190, 0.55f,
                      fx_col(0x7F, 0xE3, 0xD0, total_alpha), buf);
    {
        const char *label = limit_label(r, label_buf, sizeof(label_buf));
        float lw = text_width(0.55f, label);
        float ls = lw > 130.0f && lw > 0 ? 0.55f * 130.0f / lw : 0.55f;
        draw_head(366 - text_width(ls, label), 208, ls,
                  fx_col(0x7F, 0xE3, 0xD0, total_alpha), "%s", label);
    }
}

/* スタンプ演出 (ロン/ツモ/流局の拡大表示) */
static void draw_result_stamp(const char *main_text, const char *sub_text,
                              int red)
{
    float p, scale, alpha;
    if (g_fx_frame >= 42) return;
    p = fx_progress_anim(0, 30);
    scale = 2.6f - 1.1f * p;
    alpha = fx_clamp01(g_fx_frame / 6.0f) *
            (g_fx_frame > 34 ? fx_clamp01((42 - g_fx_frame) / 8.0f) : 1.0f);
    C2D_DrawRectSolid(0, 0, 0.5f, 400, 240,
                      fx_col(0x00, 0x00, 0x00, 0.55f * alpha));
    draw_head_center(200, 84, scale,
                     red ? fx_col(0xFF, 0xB3, 0xA1, alpha)
                         : fx_col(0xF6, 0xE3, 0xA1, alpha),
                     "%s", main_text);
    draw_text_center_fit(200, 84 + scale * 34.0f, 360, 0.55f,
                         fx_col(0xCF, 0xE3, 0xD8, alpha), sub_text);
}

static void draw_result_top(void)
{
    MjGame *g = &g_game;
    draw_result_bg(400);

    if (g->winner >= 0) {
        MjEvalResult *r = &g->win_result;
        int winner = g->winner;
        char pill[32], sub[64];
        if (r->is_yakuman) {
            float pulse = 0.20f + 0.10f * sinf(g_fx_frame * 0.08f);
            draw_rays(200, 112, pulse, g_fx_frame * 0.0022f);
        }
        /* 見出し */
        draw_head(18, 8, 1.15f,
                  winner == 0 ? C2D_Color32(0xF6, 0xE3, 0xA1, 0xFF)
                              : C2D_Color32(0xFF, 0xB3, 0xA1, 0xFF),
                  "和了");
        draw_text(92, 22, 0.58f, C2D_Color32(0xCF, 0xE3, 0xD8, 0xFF),
                  "%s・%s", winner == 0 ? "あなた" : "CPU",
                  winner == g->dealer ? "親" : "子");
        if (r->aotenjou) {
            /* 青天井スタンプ */
            C2D_DrawRectSolid(196, 12, 0.5f, 64, 24,
                              C2D_Color32(0x3C, 0x10, 0x0A, 0x99));
            C2D_DrawRectSolid(196, 12, 0.5f, 64, 2,
                              C2D_Color32(0xFF, 0x8F, 0x76, 0xFF));
            C2D_DrawRectSolid(196, 34, 0.5f, 64, 2,
                              C2D_Color32(0xFF, 0x8F, 0x76, 0xFF));
            C2D_DrawRectSolid(196, 12, 0.5f, 2, 24,
                              C2D_Color32(0xFF, 0x8F, 0x76, 0xFF));
            C2D_DrawRectSolid(258, 12, 0.5f, 2, 24,
                              C2D_Color32(0xFF, 0x8F, 0x76, 0xFF));
            draw_text_center(228, 16, 0.5f,
                             C2D_Color32(0xFF, 0x8F, 0x76, 0xFF), "青天井");
        }
        snprintf(pill, sizeof(pill), "%s %s",
                 g->win_by_tsumo ? "ツモ" : "ロン",
                 tile_name(g->win_tile, g->suit));
        draw_plate(296, 10, 88, 26, 0);
        draw_text_center(340, 15, 0.52f, COL_PLATE_TEAL, "%s", pill);

        draw_result_dora(16, 44, g->riichi[winner]);
        draw_result_hand(winner, 200, 68, 368, 20, g->win_tile);
        draw_result_yaku_plate();

        /* 役満フラッシュ (スタンプが決まる頃) */
        if (r->is_yakuman && g_fx_frame >= 26 && g_fx_frame < 44) {
            float a = fx_clamp01(1.0f - (g_fx_frame - 26) / 18.0f);
            C2D_DrawRectSolid(0, 0, 0.5f, 400, 240,
                              fx_col(0xFF, 0xF6, 0xD8, 0.45f * a));
        }
        snprintf(sub, sizeof(sub), "%s・%s %s",
                 winner == g->dealer ? "親" : "子",
                 g->win_by_tsumo ? "ツモ" : "ロン",
                 tile_name(g->win_tile, g->suit));
        draw_result_stamp(g->win_by_tsumo ? "ツモ" : "ロン", sub,
                          winner != 0);
        return;
    }

    /* ---- 流局 ---- */
    {
        int show[2], nshow = 0, p, i;
        ResultRow rows[6];
        int nrows = 0;
        draw_head(18, 8, 1.15f, C2D_Color32(0xF6, 0xE3, 0xA1, 0xFF),
                  "流局");
        draw_text(92, 22, 0.58f, C2D_Color32(0xCF, 0xE3, 0xD8, 0xFF),
                  "山が尽きました");
        draw_plate(296, 10, 88, 26, 0);
        draw_text_center(340, 15, 0.52f, COL_PLATE_TEAL, "供託 %d本",
                         g->kyoutaku_before);
        /* 聴牌/ノーテン表示 */
        for (p = 0; p < 2; p++) {
            draw_text_center(p == 0 ? 100 : 300, 46, 0.58f,
                             g->tenpai[p]
                                 ? C2D_Color32(0x7F, 0xE3, 0xD0, 0xFF)
                                 : C2D_Color32(0x8A, 0x97, 0xA3, 0xFF),
                             "%s %s", p == 0 ? "あなた" : "CPU",
                             g->tenpai[p] ? "聴牌" : "ノーテン");
            if (g->tenpai[p]) show[nshow++] = p;
        }
        if (nshow == 0) show[nshow++] = 0;  /* 両者ノーテンは自分の手だけ */

        for (i = 0; i < nshow; i++) {
            float block_y = nshow == 1 ? 74.0f : 68.0f + i * 52.0f;
            int player = show[i];
            draw_text(18, block_y, 0.48f, COL_DIM_TEXT, "%sの手牌",
                      player == 0 ? "あなた" : "CPU");
            /* 手牌の右端を下のプレート右端384に揃える (左端76) */
            draw_result_hand(player, 230, block_y + 2, 308,
                             nshow == 1 ? 21 : 16, -1);
            if (g->tenpai[player]) {
                int waits[MJ_RANKS];
                int visible[MJ_RANKS];
                float wx;
                int r2, q;
                memset(visible, 0, sizeof(visible));
                for (q = 0; q < 2; q++) {
                    int d, m;
                    int dn = clamp_count(g->discard_count[q],
                                         MJG_MAX_DISCARDS);
                    int mn = clamp_count(g->meld_count[q], 4);
                    for (d = 0; d < dn; d++) {
                        int dr = g->discards[q][d];
                        if (dr >= 0 && dr < MJ_RANKS) visible[dr]++;
                    }
                    for (m = 0; m < mn; m++) {
                        const MjMeld *meld = &g->melds[q][m];
                        if (meld->kind == MJ_MELD_CHI) {
                            if (meld->rank < 0 || meld->rank > 6) continue;
                            visible[meld->rank]++;
                            visible[meld->rank + 1]++;
                            visible[meld->rank + 2]++;
                        } else if (meld->kind == MJ_MELD_PON ||
                                   meld->kind == MJ_MELD_KAN_OPEN ||
                                   meld->kind == MJ_MELD_KAN_CLOSED) {
                            if (meld->rank < 0 ||
                                meld->rank >= MJ_RANKS) continue;
                            visible[meld->rank] +=
                                meld->kind == MJ_MELD_PON ? 3 : 4;
                        }
                    }
                }
                for (r2 = 0; r2 < MJ_RANKS; r2++)
                    visible[r2] += clamp_count(g->hands[player][r2],
                                               MJ_COPIES_MAX);
                /* ドラ表示牌は山の牌を消費しない別デッキ抽選 (SPEC)
                 * なので、待ち牌の残り枚数からは引かない */
                mj_waits_ex(g->hands[player],
                            clamp_count(g->meld_count[player], 4),
                            mjg_max_copies(g), waits);
                draw_text(18, block_y + 34, 0.48f, COL_DIM_TEXT, "待ち");
                wx = 76;  /* 手牌エリアの左端に揃える */
                for (r2 = 0; r2 < MJ_RANKS; r2++) {
                    int remain;
                    if (!waits[r2]) continue;
                    remain = mjg_max_copies(g) - visible[r2];
                    draw_tile_tex(wx, block_y + 32, 14, r2, g->suit, 1,
                                  0.0f, C2D_Color32(0x40, 0x40, 0x40, 0xFF),
                                  remain <= 0 ? 0.65f : 0.0f);
                    wx += 16;
                }
            }
        }

        /* 罰符・流し満貫・持ち越しプレート */
        if (g->nagashi[0] || g->nagashi[1]) {
            for (p = 0; p < 2; p++) {
                if (!g->nagashi[p]) continue;
                snprintf(rows[nrows].name, sizeof(rows[nrows].name),
                         "流し満貫 (%s)", p == 0 ? "あなた" : "CPU");
                snprintf(rows[nrows].han, sizeof(rows[nrows].han),
                         "%s点", fmt_points(mj_points_from_ll(
                                     g->nagashi_points[p])));
                rows[nrows].yakuman = 0;
                nrows++;
            }
        } else if (g->noten_penalty > 0) {
            snprintf(rows[nrows].name, sizeof(rows[nrows].name),
                     "ノーテン罰符");
            snprintf(rows[nrows].han, sizeof(rows[nrows].han), "%s点",
                     fmt_points(mj_points_from_ll(g->noten_penalty)));
            rows[nrows].yakuman = 0;
            nrows++;
        } else {
            snprintf(rows[nrows].name, sizeof(rows[nrows].name), "%s",
                     g->tenpai[0] && g->tenpai[1] ? "両者聴牌"
                                                  : "両者ノーテン");
            snprintf(rows[nrows].han, sizeof(rows[nrows].han), "罰符なし");
            rows[nrows].yakuman = 0;
            nrows++;
        }
        draw_plate(16, 176, 368, 56, 0);
        for (i = 0; i < nrows; i++) {
            float alpha = fx_progress_anim(48 + i * 15, 12);
            float dx = (1.0f - alpha) * -18.0f;
            /* 2行 (両者流し満貫) の時は持ち越し行 (y=206) と
             * 重ならないよう行ピッチを詰める */
            float ry = nrows >= 2 ? 179.0f + i * 13.0f
                                  : 182.0f + i * 18.0f;
            draw_head_fit(34 + dx, ry,
                          332 - text_width(0.55f, rows[i].han) - 8, 0.55f,
                          fx_col(0xE8, 0xF0, 0xEA, alpha), rows[i].name);
            draw_text_right(366 + dx, ry, 0.55f,
                            fx_col(0xF2, 0xD9, 0x8C, alpha), rows[i].han);
        }
        {
            float alpha = fx_progress_anim(48 + nrows * 15, 12);
            {
                char kbuf[64];
                snprintf(kbuf, sizeof(kbuf),
                         "供託 %d本は次局へ持ち越し", g->kyoutaku_before);
                draw_text_fit(34, 206,
                              332 - text_width(0.52f, "次局は本場+1") - 8,
                              0.52f, fx_col(0x7F, 0xE3, 0xD0, alpha), kbuf);
            }
            draw_text_right(366, 206, 0.52f,
                            fx_col(0x7F, 0xE3, 0xD0, alpha),
                            "次局は本場+1");
        }
        draw_result_stamp("流局", "山が尽きました", 0);
    }
}

/* MjPoints を double へ (カウントアップの近似表示用) */
static double points_to_double(MjPoints v)
{
    if (v.hi < 0) {
        /* そのまま計算すると小さい負数が丸めで0になるため、
         * 絶対値 (2の補数の反転) から変換して符号を付ける */
        MjPoints a;
        a.lo = ~v.lo + 1;
        a.hi = ~v.hi + (a.lo == 0 ? 1 : 0);
        return -((double)a.hi * 18446744073709551616.0 + (double)a.lo);
    }
    return (double)v.hi * 18446744073709551616.0 + (double)v.lo;
}

/* カウントアップ中の点数文字列 (最後は正確な表記) */
static void countup_points_str(char *buf, size_t size)
{
    MjGame *g = &g_game;
    float p = fx_progress(fx_count_start(), FX_COUNT_DUR);
    double target, val;
    if (p >= 1.0f) {
        snprintf(buf, size, "%s点", fmt_points(g->win_points));
        return;
    }
    target = points_to_double(g->win_points);
    if (target <= 0) {
        snprintf(buf, size, "0点");
        return;
    }
    /* 青天井 (と大きな点数) は対数スケールで数える。
     * 100点起点にしないと序盤が100未満で切り捨てられ0点のまま止まる */
    if ((g->win_result.aotenjou || target > 1000000.0) && target > 100.0)
        val = 100.0 * exp(log(target / 100.0) * p);
    else
        val = target * p;
    val = floor(val / 100.0) * 100.0;
    if (val < 1.0e16) {
        snprintf(buf, size, "%s点",
                 fmt_points(mj_points_from_ll((long long)val)));
    } else {
        int exp10 = (int)floor(log10(val));
        double mant = val / pow(10.0, (double)exp10);
        if (mant >= 9.995) { mant /= 10.0; exp10++; }
        snprintf(buf, size, "%.2f×10^%d点", mant, exp10);
    }
}

/* 点数移動の1行 (名前・バー・精算前->精算後・増減) */
static void draw_score_move_row(int player, float y, float alpha,
                                int stacked)
{
    MjGame *g = &g_game;
    char before[96], after[96], delta[112], move[224];
    const char *name = player == 0 ? "あなた" : "CPU";
    int positive = mj_points_cmp(g->score_delta[player],
                                 mj_points_from_ll(0)) >= 0;
    u32 delta_col = positive ? fx_col(0x7F, 0xE3, 0xD0, alpha)
                             : fx_col(0xFF, 0x9D, 0x8A, alpha);
    snprintf(before, sizeof(before), "%s",
             fmt_points(g->scores_before[player]));
    snprintf(after, sizeof(after), "%s", fmt_points(g->scores[player]));
    snprintf(delta, sizeof(delta), "%s%s", positive ? "+" : "",
             fmt_points(g->score_delta[player]));
    snprintf(move, sizeof(move), "%s → %s", before, after);

    if (stacked) {
        /* 青天井など長い表記は2段に分ける (バーは出さない) */
        draw_text(20, y, 0.52f, fx_col(0xCF, 0xE3, 0xD8, alpha),
                  "%s", name);
        {
            /* 単位表記の最長 (例 +9999兆9999億9999万9900) でも
             * 名前と重ならず右端304に収まるよう縮める */
            float dw = text_width(0.52f, delta);
            float ds = dw > 228.0f && dw > 0 ? 0.52f * 228.0f / dw : 0.52f;
            draw_text_right(304, y, ds, delta_col, delta);
        }
        /* 右寄せのまま幅に収まるよう縮小する */
        {
            float w = text_width(0.46f, move);
            float sc = w > 284.0f && w > 0 ? 0.46f * 284.0f / w : 0.46f;
            draw_text_right(304, y + 18, sc,
                            fx_col(0xB8, 0xC8, 0xC0, alpha), move);
        }
        return;
    }
    draw_text(20, y, 0.52f, fx_col(0xCF, 0xE3, 0xD8, alpha), "%s", name);
    /* バー: 精算後の持ち点の分け前 */
    {
        double a0 = points_to_double(g->scores[0]);
        double a1 = points_to_double(g->scores[1]);
        double denom = (a0 > 0 ? a0 : 0) + (a1 > 0 ? a1 : 0);
        double mine = player == 0 ? a0 : a1;
        float frac = denom > 0 && mine > 0 ? (float)(mine / denom) : 0.0f;
        C2D_DrawRectSolid(64, y + 4, 0.5f, 48, 9,
                          fx_col(0x1A, 0x22, 0x2D, alpha));
        if (frac > 0)
            C2D_DrawRectSolid(64, y + 4, 0.5f, 48 * frac, 9,
                              player == 0
                                  ? fx_col(0x2E, 0xB8, 0xA6, alpha)
                                  : fx_col(0xE0, 0x9A, 0x5A, alpha));
    }
    draw_text_fit(118, y, 304 - 118 - text_width(0.48f, delta) - 8,
                  0.44f, fx_col(0xE8, 0xF0, 0xEA, alpha), move);
    draw_text_right(304, y, 0.48f, delta_col, delta);
}

static void draw_result_bottom(void)
{
    MjGame *g = &g_game;
    float move_alpha = fx_progress(fx_count_start() + 28, 18);
    float btn_alpha = fx_progress(fx_count_start() + 40, 16);
    char buf[256];
    int stacked = 0, p;

    draw_result_bg(320);
    if (g->winner >= 0 && g->win_result.is_yakuman)
        draw_rays(160, 44, 0.16f, g_fx_frame * 0.0022f);

    if (g->winner >= 0) {
        countup_points_str(buf, sizeof(buf));
        draw_text_center_fit(160, 16, 292, 1.05f,
                             C2D_Color32(0xF6, 0xE3, 0xA1, 0xFF), buf);
        if (mj_result_yakuman_mult(&g->win_result) >= 2) {
            float alpha = fx_progress(fx_count_start(), 16);
            char label[32];
            yakuman_label(label, sizeof(label),
                          mj_result_yakuman_mult(&g->win_result));
            {
                float lw = text_width(0.62f, label);
                float ls = lw > 292.0f && lw > 0
                    ? 0.62f * 292.0f / lw : 0.62f;
                draw_head_center(160, 54, ls,
                                 fx_col(0xFF, 0x8F, 0x76, alpha),
                                 "%s", label);
            }
        }
    } else {
        draw_head_center(160, 16, 1.05f,
                         C2D_Color32(0xF6, 0xE3, 0xA1, 0xFF), "流局");
    }

    /* 点数移動 (長い表記なら2段組み)。指数表記はバイト長が短く
     * 長さ判定をすり抜けるため、実描画幅で判定する */
    if (g->win_result.aotenjou) stacked = 1;
    for (p = 0; p < 2; p++) {
        char move[224], delta[112];
        int positive = mj_points_cmp(g->score_delta[p],
                                     mj_points_from_ll(0)) >= 0;
        snprintf(move, sizeof(move), "%s → %s",
                 fmt_points(g->scores_before[p]),
                 fmt_points(g->scores[p]));
        snprintf(delta, sizeof(delta), "%s%s", positive ? "+" : "",
                 fmt_points(g->score_delta[p]));
        if (strstr(move, "×10^") || strstr(delta, "×10^"))
            stacked = 1;
        if (118 + text_width(0.44f, move) + 8 +
                text_width(0.48f, delta) > 304)
            stacked = 1;
    }
    draw_score_move_row(0, stacked ? 76 : 82, move_alpha, stacked);
    draw_score_move_row(1, stacked ? 112 : 112, move_alpha, stacked);

    /* 供託・本場などの内訳 */
    if (g->winner >= 0) {
        if (g->honba_at_result > 0 && g->kyoutaku_before > 0)
            snprintf(buf, sizeof(buf), "本場 +%s点 / 供託 %d本 +%s点",
                     fmt_points(mj_points_from_ll(g->honba_points)),
                     g->kyoutaku_before,
                     fmt_points(mj_points_from_ll(g->kyoutaku_gained)));
        else if (g->honba_at_result > 0)
            snprintf(buf, sizeof(buf), "%d本場 +%s点 / 供託 0本",
                     g->honba_at_result,
                     fmt_points(mj_points_from_ll(g->honba_points)));
        else if (g->kyoutaku_before > 0)
            snprintf(buf, sizeof(buf), "供託 %d本 +%s点 / 本場 0",
                     g->kyoutaku_before,
                     fmt_points(mj_points_from_ll(g->kyoutaku_gained)));
        else
            snprintf(buf, sizeof(buf), "供託 0本 / 本場 0");
        draw_text_center_fit(160, 146, 292, 0.48f,
                             fx_col(0x9D, 0xB8, 0xAB, move_alpha), buf);
        if (g->shugi && g->shugi_gained > 0) {
            /* 祝儀内訳 (一発・裏ドラ・赤ドラ・役満) */
            char parts[160] = "";
            if (g->shugi_ippatsu)
                snprintf(parts + strlen(parts),
                         sizeof(parts) - strlen(parts), "一発%d枚 ",
                         g->shugi_ippatsu);
            if (g->shugi_uradora)
                snprintf(parts + strlen(parts),
                         sizeof(parts) - strlen(parts), "裏ドラ%d枚 ",
                         g->shugi_uradora);
            if (g->shugi_aka)
                snprintf(parts + strlen(parts),
                         sizeof(parts) - strlen(parts), "赤ドラ%d枚 ",
                         g->shugi_aka);
            if (g->shugi_yakuman)
                snprintf(parts + strlen(parts),
                         sizeof(parts) - strlen(parts), "役満%d枚 ",
                         g->shugi_yakuman);
            snprintf(buf, sizeof(buf), "祝儀 %s= %d枚 +%s点",
                     parts, g->shugi_gained,
                     fmt_points(mj_points_from_ll(g->shugi_points)));
            draw_text_center_fit(160, 164, 292, 0.44f,
                                 fx_col(0xF6, 0xE3, 0xA1, move_alpha),
                                 buf);
        } else if (g->win_result.aotenjou)
            draw_text_center_fit(
                160, 164, 292, 0.42f, fx_col(0x9D, 0xB8, 0xAB, move_alpha),
                (g->win_result.yaku_mask & MJ_YAKU_KAZOE)
                    ? "青天井: 数え役満も実翻数のまま計算"
                    : g->win_result.is_yakuman
                    ? "青天井: 役満13翻＋一般役＋ドラを複合加算"
                    : "青天井: 満貫打ち切りなし");
    } else {
        if (g->nagashi[0] || g->nagashi[1])
            snprintf(buf, sizeof(buf), "流し満貫 / 供託 %d本持ち越し",
                     g->kyoutaku_before);
        else if (g->noten_penalty > 0)
            snprintf(buf, sizeof(buf), "聴牌料 / 供託 %d本持ち越し",
                     g->kyoutaku_before);
        else
            snprintf(buf, sizeof(buf), "供託 %d本持ち越し",
                     g->kyoutaku_before);
        draw_text_center_fit(160, 146, 292, 0.48f,
                             fx_col(0x9D, 0xB8, 0xAB, move_alpha), buf);
        snprintf(buf, sizeof(buf), "次局は%d本場", g->honba);
        draw_text_center(160, 164, 0.42f,
                         fx_col(0x9D, 0xB8, 0xAB, move_alpha), "%s", buf);
    }

    /* 次局へ / 終局へ / 終了ボタン。終局条件を満たしたら次局は出さない。
       エンドレスは次局へと終局へを選べる。 */
    if (btn_alpha > 0.01f) {
        int match_over = mjg_match_is_over(g);
        const char *left_label = match_over ? "終局へ (A)" : "次局へ (A)";
        const char *right_label =
            (!match_over && g->match_length == MJG_LENGTH_ENDLESS)
                ? "終局へ (B)" : "終了 (B)";
        float dy = (1.0f - btn_alpha) * 10.0f;
        draw_skin_plate(RESULT_BTN_X0, RESULT_BTN_Y + dy, RESULT_BTN_W,
                   RESULT_BTN_H, 1);
        draw_head_center(RESULT_BTN_X0 + RESULT_BTN_W / 2.0f,
                         RESULT_BTN_Y + 9 + dy, 0.62f,
                         fx_col(0xEA, 0xFF, 0xF8, btn_alpha), "%s",
                         left_label);
        draw_skin_plate(RESULT_BTN_X1, RESULT_BTN_Y + dy, RESULT_BTN_W,
                   RESULT_BTN_H, 0);
        draw_head_center(RESULT_BTN_X1 + RESULT_BTN_W / 2.0f,
                         RESULT_BTN_Y + 9 + dy, 0.62f,
                         fx_col(0xF6, 0xE3, 0xA1, btn_alpha), "%s",
                         right_label);
    }
    if (g_fx_yaku_frame < g_fx_total)
        draw_text_center(160, 226, 0.38f, COL_DIM_TEXT,
                         "ボタンでスキップ");
}


/* ---------- 描画: 終局 ---------- */
static void draw_match_end_top(void)
{
    MjGame *g = &g_game;
    int player_first = mj_points_cmp(g->scores[0], g->scores[1]) >= 0;
    char buf[160];
    draw_result_bg(400);
    draw_head_center(200, 18, 0.9f, COL_ACCENT, "終局");
    draw_text_center_fit(200, 58, 352, 0.5f, COL_DIM_TEXT,
                         match_length_name(g->match_length));
    if (gacha_title_name()[0])
        draw_text_center(200, 196, 0.48f, COL_ACCENT, "称号: %s",
                         gacha_title_name());
    draw_plate(40, 84, 320, 104, 0);
    snprintf(buf, sizeof(buf), "1位  %s  %s点",
             player_first ? "あなた" : "CPU",
             fmt_points(g->scores[player_first ? 0 : 1]));
    draw_head_center(200, 100, 0.68f, COL_ACCENT, "%s", buf);
    snprintf(buf, sizeof(buf), "2位  %s  %s点",
             player_first ? "CPU" : "あなた",
             fmt_points(g->scores[player_first ? 1 : 0]));
    draw_text_center_fit(200, 140, 300, 0.58f, COL_WHITE, buf);
    if (mj_points_cmp(g->scores[0], g->scores[1]) == 0)
        draw_text_center(200, 166, 0.48f, COL_DIM_TEXT, "同点です");
    draw_text_center_fit(200, 202, 352, 0.48f, COL_DIM_TEXT,
                         g->match_length == MJG_LENGTH_ENDLESS
                             ? "エンドレスを終了しました"
                             : g->tobi_nashi ? "飛びなしで最後まで対局しました"
                                             : "対局が終了しました");
}

static void draw_match_end_bottom(void)
{
    MjGame *g = &g_game;
    char buf[192];
    draw_result_bg(320);
    draw_head_center(160, 14, 0.65f, COL_ACCENT, "通算成績");
    draw_plate(24, 48, 272, 104, 0);
    snprintf(buf, sizeof(buf), "局数 %d局 / 和了 あなた%d回 CPU%d回",
             g_match_rounds, g_match_wins[0], g_match_wins[1]);
    draw_text_center_fit(160, 62, 252, 0.5f, COL_WHITE, buf);
    snprintf(buf, sizeof(buf), "最高打点 %s点",
             fmt_points(g_match_best_points));
    draw_text_center_fit(160, 90, 252, 0.5f, COL_WHITE, buf);
    if (g->shugi) {
        snprintf(buf, sizeof(buf), "祝儀通算 あなた%d枚 CPU%d枚",
                 g->shugi_chips[0], g->shugi_chips[1]);
        draw_text_center_fit(160, 118, 252, 0.5f, COL_ACCENT, buf);
    }
    draw_plate(24, 156, 272, 20, g_replay_saved);
    draw_text_center_fit(160, 159, 252, 0.44f,
                         g_replay_saved ? COL_ACCENT : COL_WHITE,
                         g_replay_saved ? g_replay_save_msg
                                        : "リプレイを保存する (X)");
    draw_skin_plate(RESULT_BTN_X0, RESULT_BTN_Y, RESULT_BTN_W, RESULT_BTN_H, 1);
    draw_head_center(RESULT_BTN_X0 + RESULT_BTN_W / 2.0f,
                     RESULT_BTN_Y + 9, 0.62f, COL_WHITE, "もう一度 (A)");
    draw_skin_plate(RESULT_BTN_X1, RESULT_BTN_Y, RESULT_BTN_W, RESULT_BTN_H, 0);
    draw_head_center(RESULT_BTN_X1 + RESULT_BTN_W / 2.0f,
                     RESULT_BTN_Y + 9, 0.62f, COL_ACCENT, "終了 (B)");
}

/* ---------- 描画: アップデート / 好きなバージョン取得 (v1.18) ---------- */
/* SELECT で開く。一覧 (versions.json) から好きな版を選んで入れられる。
 * 致命的な不具合のあった版は取得不可としてグレーアウトし理由を出す。
 * 現在以下の版はタイトルを消してから入れ直す (updater 側)。 */
#define VER_ROW_X 16
#define VER_ROW_W 288
#define VER_ROW_Y0 34
#define VER_ROW_H 28
#define VER_ROW_PITCH 30
#define VER_ROWS_VISIBLE 6
#define VER_BTN_X0 24
#define VER_BTN_X1 168
#define VER_BTN_Y 150
#define VER_BTN_W 128
#define VER_BTN_H 44
static int g_ver_sel = 0;
static int g_ver_scroll = 0;
static int g_ver_confirm = 0; /* 1=入れるか確認中 */


/* 自己更新中の下画面あそび「同じ牌さがし」。
 * クリアするほど盤面がでっかくなる (core/update_game.h)。
 * 更新処理 (ワーカースレッド) には影響しない。音はなし。 */
static UpdGame g_upd_game;
static int g_upd_game_ready = 0;
static int g_upd_pending_timer = 0; /* 外れた2枚を裏に戻すまでのフレーム */

static void upd_game_ensure(void)
{
    if (g_upd_game_ready) return;
    upd_game_init(&g_upd_game,
                  (uint32_t)time(NULL) * 2654435761u +
                  (++g_seed_counter) * 40503u + (uint32_t)g_frame_counter);
    g_upd_pending_timer = 0;
    g_upd_game_ready = 1;
}

/* 盤面レイアウト (描画とタッチ判定で共有)。下端はキャンセル/警告の帯。 */
#define UPD_GAME_BOARD_Y 36.0f
#define UPD_GAME_BOARD_H 164.0f
#define UPD_GAME_STRIP_Y 206.0f
#define UPD_GAME_STRIP_H 28.0f
static void upd_game_layout(float *ox, float *oy, float *pitch_x,
                            float *pitch_y, float *tw, float *th)
{
    float px = 304.0f / g_upd_game.cols;
    float py = UPD_GAME_BOARD_H / g_upd_game.rows;
    float w = px - 8.0f;
    float w_by_h = (py - 8.0f) * TILE_IMG_W / TILE_IMG_H;
    if (w > w_by_h) w = w_by_h;
    if (w > 46.0f) w = 46.0f;
    *pitch_x = px;
    *pitch_y = py;
    *tw = w;
    *th = w * TILE_IMG_H / TILE_IMG_W;
    *ox = (320.0f - px * g_upd_game.cols) / 2.0f;
    *oy = UPD_GAME_BOARD_Y +
          (UPD_GAME_BOARD_H - py * g_upd_game.rows) / 2.0f;
}

static void draw_upd_game_bottom(void)
{
    float ox, oy, px, py, tw, th;
    int i, n;
    char buf[80];
    upd_game_ensure();
    draw_head_center(160, 4, 0.62f, COL_ACCENT, "同じ牌さがし");
    snprintf(buf, sizeof(buf), "手数 %d  そろった %d/%d組",
             g_upd_game.moves, g_upd_game.matched, g_upd_game.pairs);
    draw_text_center_fit(160, 14, 200, 0.42f, COL_DIM_TEXT, buf);
    upd_game_layout(&ox, &oy, &px, &py, &tw, &th);
    n = g_upd_game.pairs * 2;
    for (i = 0; i < n; i++) {
        float x = ox + (i % g_upd_game.cols) * px + (px - tw) / 2.0f;
        float y = oy + (i / g_upd_game.cols) * py + (py - th) / 2.0f;
        if (g_upd_game.state[i] == 2)
            C2D_DrawRectSolid(x - 2, y - 2, 0.45f, tw + 4, th + 4,
                              COL_ACCENT);
        draw_sim_tile(x, y, tw, g_upd_game.tiles[i], 0, 0,
                      g_upd_game.state[i] == 1,
                      g_upd_game.state[i] != 0);
    }
    if (g_upd_game.cleared)
        draw_head_center(160, 96, 0.8f, COL_ACCENT,
                         "クリア! タップでもう一度");
    /* 下端の帯: キャンセルできる間はボタン、入れ直し中は警告 */
    if (updaterCanCancel()) {
        draw_plate(100, UPD_GAME_STRIP_Y, 120, UPD_GAME_STRIP_H, 1);
        draw_text_center(160, UPD_GAME_STRIP_Y + 5, 0.5f, COL_ACCENT,
                         "キャンセル (B)");
    } else {
        draw_text_center_fit(160, UPD_GAME_STRIP_Y + 5, 304, 0.48f,
                             COL_WHITE,
                             "入れ直し中です。電源を切らないでください");
    }
}

/* busy 中の下画面タッチ。キャンセル帯を優先し、それ以外は牌をめくる。 */
static void upd_game_touch(int tx, int ty)
{
    float ox, oy, px, py, tw, th;
    int col, row, idx;
    upd_game_ensure();
    if (g_upd_game.cleared) {
        if (ty < UPD_GAME_STRIP_Y) upd_game_next(&g_upd_game);
        return;
    }
    upd_game_layout(&ox, &oy, &px, &py, &tw, &th);
    (void)tw; (void)th;
    if (tx < ox || ty < oy) return;
    col = (int)((tx - ox) / px);
    row = (int)((ty - oy) / py);
    if (col < 0 || col >= g_upd_game.cols ||
        row < 0 || row >= g_upd_game.rows) return;
    idx = row * g_upd_game.cols + col;
    if (upd_game_pick(&g_upd_game, idx) == 3)
        g_upd_pending_timer = 42; /* 約0.7秒見せてから裏に戻す */
}

static void draw_update_top(void)
{
    UpdaterState st = updaterGetState();
    draw_background(400);
    draw_head_center(200, 18, 1.0f, COL_WHITE, "アップデート");
    {
        char buf[64];
        snprintf(buf, sizeof(buf), "現在の版: v%s", APP_VERSION);
        draw_text_center_fit(200, 62, 384, 0.55f, COL_WHITE, buf);
        if (strcmp(updaterGetRemoteVersion(), "-") != 0) {
            snprintf(buf, sizeof(buf), "最新の版: v%s",
                     updaterGetRemoteVersion());
            draw_text_center_fit(200, 86, 384, 0.55f, COL_WHITE, buf);
        }
    }
    /* 入れ直し失敗時の復旧文面 (CIAパス入り) が見切れないよう縮小する */
    draw_text_center_fit(200, 112, 384, 0.55f, COL_ACCENT,
                         updaterGetMessage());
    if ((st == UPDATER_LIST_READY && !updaterIsBusy()) || g_ver_confirm) {
        const UpdaterVersionEntry *e = updaterVersionAt(g_ver_sel);
        if (e) {
            if (g_ver_confirm) {
                char buf[64];
                snprintf(buf, sizeof(buf), "v%s を入れますか？", e->version);
                draw_text_center_fit(200, 138, 384, 0.6f, COL_WHITE, buf);
                /* 選択版の説明も確認画面で読めるよう折り返す */
                draw_wrapped_text(24, 164, 352, 0.44f, COL_DIM_TEXT,
                                  e->blocked ? e->reason : e->note,
                                  2, 19);
                if (e->version_code < APP_VERSION_CODE)
                    draw_text_center_fit(200, 206, 384, 0.46f, COL_DIM_TEXT,
                        "現在より古い版です。入れ直しになります");
                else if (e->version_code == APP_VERSION_CODE)
                    draw_text_center_fit(200, 206, 384, 0.46f, COL_DIM_TEXT,
                        "現在と同じ版です。入れ直しになります");
                else
                    draw_text_center_fit(200, 206, 384, 0.48f, COL_WHITE,
                                         "A: 入れる / B: やめる");
            } else if (e->blocked) {
                char buf[64];
                snprintf(buf, sizeof(buf), "v%s は取得できません", e->version);
                draw_text_center_fit(200, 138, 384, 0.55f,
                                     C2D_Color32(0xE8, 0x8A, 0x8A, 0xFF),
                                     buf);
                draw_wrapped_text(24, 166, 352, 0.48f, COL_DIM_TEXT,
                                  e->reason, 3, 21);
            } else {
                char buf[64];
                snprintf(buf, sizeof(buf), "v%s", e->version);
                draw_text_center_fit(200, 134, 384, 0.55f, COL_WHITE, buf);
                /* note は過去版も含め長さがまちまちなので、1行へ
                 * 無理に縮めず実測幅で最大3行に折り返す。 */
                draw_wrapped_text(24, 158, 352, 0.46f, COL_WHITE,
                                  e->note, 3, 20);
                snprintf(buf, sizeof(buf), "%llu KB / A: この版を入れる",
                         e->cia_size / 1024ULL);
                draw_text_center_fit(200, 216, 384, 0.44f, COL_DIM_TEXT,
                                     buf);
            }
        }
    }
    if (updaterIsBusy()) {
        /* 跳ねる牌3枚 (17歩の読み込み中と同じ動き) */
        int i;
        for (i = 0; i < 3; i++) {
            float ph = (float)((g_frame_counter + i * 8) % 24) / 24.0f;
            float bounce = ph < 0.5f ? ph * 2.0f : (1.0f - ph) * 2.0f;
            draw_sim_tile(158 + i * 30, 132 - bounce * 14.0f, 24,
                          4 + i * 9, 0, 0, 0, 1);
        }
        {
            int pct = updaterGetProgressPercent();
            unsigned long long done = updaterGetProgressDone();
            unsigned long long total = updaterGetProgressTotal();
            unsigned long long speed = updaterGetProgressSpeed();
            int eta = updaterGetEtaSeconds();
            float bx = 60.0f, bw = 280.0f, by = 176.0f;
            char buf[96];
            C2D_DrawRectSolid(bx, by, 0.5f, bw, 14, COL_PANEL);
            if (total > 0) {
                float fill = bw * (float)pct / 100.0f;
                float streak;
                if (fill > 0)
                    C2D_DrawRectSolid(bx, by, 0.5f, fill, 14, COL_ACCENT);
                /* バー内を光が流れる */
                streak = bx + (float)((g_frame_counter * 3) %
                                       (int)(bw + 40)) - 40.0f;
                if (streak < bx) streak = bx;
                if (streak + 36.0f > bx + fill)
                    streak = bx + fill - 36.0f;
                if (fill > 8.0f && streak >= bx)
                    C2D_DrawRectSolid(streak, by + 2, 0.5f, 36, 10,
                                      C2D_Color32(0xFF, 0xF4, 0xD0, 0x66));
                if (eta == 0 || pct >= 100)
                    snprintf(buf, sizeof(buf), "%d%%  まもなく完了", pct);
                else if (eta < 0)
                    snprintf(buf, sizeof(buf),
                             "%d%%  推定残り時間 ...", pct);
                else if (eta < 60)
                    snprintf(buf, sizeof(buf),
                             "%d%%  推定残り時間 約%d秒", pct, eta);
                else
                    snprintf(buf, sizeof(buf),
                             "%d%%  推定残り時間 約%d分%d秒",
                             pct, eta / 60, eta % 60);
                draw_text_center_fit(200, 196, 384, 0.52f, COL_WHITE, buf);
                if (speed > 0)
                    snprintf(buf, sizeof(buf),
                             "%llu KB / %llu KB  %llu KB/s",
                             done / 1024ULL, total / 1024ULL,
                             speed / 1024ULL);
                else
                    snprintf(buf, sizeof(buf), "%llu KB / %llu KB",
                             done / 1024ULL, total / 1024ULL);
                draw_text_center_fit(200, 218, 384, 0.42f, COL_DIM_TEXT,
                                     buf);
            } else {
                /* 進捗が分からない場面 (一覧取得など) は光の帯が往復 */
                int span = (int)bw - 70;
                int pos = (g_frame_counter * 3) % (span * 2);
                float sx = bx + (pos < span ? pos : span * 2 - pos);
                C2D_DrawRectSolid(sx, by + 2, 0.5f, 70, 10, COL_ACCENT);
                draw_text_center(200, 196, 0.52f, COL_WHITE, "処理中...");
            }
        }
    }
}

static void draw_update_bottom(void)
{
    UpdaterState st = updaterGetState();
    draw_background(320);
    if (st == UPDATER_DONE) {
        draw_text_center(160, 100, 0.6f, COL_ACCENT, "入れ終わりました");
        draw_text_center(160, 130, 0.55f, COL_WHITE, "何かボタンを押すと再起動します");
        return;
    }
    if (updaterIsBusy()) {
        /* 待ち時間は下画面で同じ牌さがし。キャンセルは下端の帯とB。 */
        draw_upd_game_bottom();
        return;
    }
    if (g_ver_confirm) {
        const UpdaterVersionEntry *e = updaterVersionAt(g_ver_sel);
        if (e) {
            char buf[64];
            snprintf(buf, sizeof(buf), "v%s を入れますか？", e->version);
            draw_text_center_fit(160, 60, 304, 0.6f, COL_WHITE, buf);
        }
        draw_plate(VER_BTN_X0, VER_BTN_Y, VER_BTN_W, VER_BTN_H, 1);
        draw_text_center(VER_BTN_X0 + VER_BTN_W / 2.0f, VER_BTN_Y + 12,
                         0.55f, COL_ACCENT, "入れる (A)");
        draw_plate(VER_BTN_X1, VER_BTN_Y, VER_BTN_W, VER_BTN_H, 0);
        draw_text_center(VER_BTN_X1 + VER_BTN_W / 2.0f, VER_BTN_Y + 12,
                         0.55f, COL_WHITE, "やめる (B)");
        return;
    }
    if (st == UPDATER_ERROR && updaterCanRetryInstall()) {
        /* タイトル削除後の失敗: 検証済みCIAから入れ直せる */
        draw_text_center_fit(160, 60, 304, 0.55f, COL_WHITE,
                             "入れ直しに失敗しました");
        draw_text_center_fit(160, 90, 304, 0.48f, COL_DIM_TEXT,
                             "もう一度入れるか、FBIで入れてください");
        draw_plate(VER_BTN_X0, VER_BTN_Y, VER_BTN_W, VER_BTN_H, 1);
        draw_text_center(VER_BTN_X0 + VER_BTN_W / 2.0f, VER_BTN_Y + 12,
                         0.5f, COL_ACCENT, "もう一度入れる (A)");
        draw_plate(VER_BTN_X1, VER_BTN_Y, VER_BTN_W, VER_BTN_H, 0);
        draw_text_center(VER_BTN_X1 + VER_BTN_W / 2.0f, VER_BTN_Y + 12,
                         0.55f, COL_WHITE, "もどる (B)");
        return;
    }
    if (st != UPDATER_LIST_READY) {
        draw_button(100, 90, 120, 44, "もどる (B)", 1, COL_BTN);
        return;
    }
    draw_text_fit(VER_ROW_X, 10, 190, 0.48f, COL_WHITE,
                  "バージョンを選ぶ");
    {
        int count = updaterVersionCount();
        int sel_disp = count <= 0 ? 0
                     : (g_ver_sel < 0 ? 1
                     : (g_ver_sel >= count ? count : g_ver_sel + 1));
        char buf[32];
        snprintf(buf, sizeof(buf), "%d / %d",
                 sel_disp, count < 0 ? 0 : count);
        draw_text_ellipsis_fit(238, 10, 66, 0.42f, COL_DIM_TEXT, buf);
    }
    int i;
    if (g_ver_scroll < 0) g_ver_scroll = 0;
    for (i = 0; i < VER_ROWS_VISIBLE; i++) {
        int idx = g_ver_scroll + i;
        const UpdaterVersionEntry *e = updaterVersionAt(idx);
        if (!e) break;
        int y = VER_ROW_Y0 + i * VER_ROW_PITCH;
        draw_plate(VER_ROW_X, y, VER_ROW_W, VER_ROW_H, idx == g_ver_sel);
        u32 col = e->blocked ? C2D_Color32(0x77, 0x77, 0x77, 0xFF) : COL_WHITE;
        {
            char buf[32];
            const char *tag = e->version_code == APP_VERSION_CODE ? "現在"
                            : idx == 0 ? "最新" : NULL;
            float note_right = tag ? VER_ROW_X + VER_ROW_W - 42
                                   : VER_ROW_X + VER_ROW_W - 12;
            snprintf(buf, sizeof(buf), "v%s", e->version);
            draw_text_ellipsis_fit(VER_ROW_X + 12, y + 6, 72, 0.5f,
                                   col, buf);
            /* 過去版の長い note も、タグと行の右端を侵さないよう
             * 実測幅で省略する (全文は上画面で折り返して表示)。 */
            draw_text_ellipsis_fit(VER_ROW_X + 92, y + 8,
                                   note_right - (VER_ROW_X + 92), 0.42f,
                                   e->blocked ? col : COL_DIM_TEXT,
                                   e->blocked ? "取得不可" : e->note);
            if (tag)
                draw_text_ellipsis_fit(VER_ROW_X + VER_ROW_W - 36, y + 8,
                                       30, 0.42f, COL_ACCENT, tag);
        }
    }
    draw_text_center_fit(160, 218, 304, 0.42f, COL_DIM_TEXT,
                         "上下: 選択 / A: 決定 / B: もどる");
}

static void enter_update(void)
{
    updaterReset();
    g_ver_sel = 0;
    g_ver_scroll = 0;
    g_ver_confirm = 0;
    g_upd_game_ready = 0;
    g_upd_pending_timer = 0;
    g_ui = UI_UPDATE;
    updaterStartVersionList();
}

/* ---------- メイン ---------- */
/* ---------- 点数シミュレーション (v1.15) ---------- */
/*
 * 手牌を自由に組んで役・翻・符・点数を自動計算し、通常/青天井を
 * 並べて比較する画面。下画面1ページ目が牌パレットでの組み立て、
 * 2ページ目が条件指定。上画面に結果を常時表示する。
 * 同種は手牌・副露・暗槓・和了牌・ドラ表示・裏ドラ表示を通算して
 * 4枚まで (赤5は5のうち1枚)。使い切った牌はパレットで薄くなる。
 * 計算は core/simscore.c (全34種対応、対局coreとは分離)。
 */
typedef SimTile SimTileUi;
typedef struct { int kind; int tile; int red; } SimMeldUi; /* red=赤ドラ枚数 */
typedef struct {
    SimTileUi hand[13]; int hand_n;
    SimMeldUi melds[4]; int meld_n;
    int win_tile; int win_red;
    SimTileUi dora[5]; int dora_n;
    SimTileUi ura[5]; int ura_n;
    int dealer, tsumo, round_wind, seat_wind, riichi;
    int ippatsu, haitei, houtei, rinshan, chankan, tenhou, chiihou;
    int tsubame_gaeshi, kanburi, renhou;   /* ローカル状況役 */
    int open_riichi;      /* オープンリーチ (リーチ前提) */
    int consecutive_kan;  /* 連続槓の回数 (連開花。UIでは0か2) */
    int first_turn_kan;   /* 頭槓和 (第1巡槓の嶺上) */
    int win_streak;       /* 何連勝目か (八連荘。UIでは0か8) */
    int keppai_visible;   /* 待ち牌の見え枚数 (欠牌和。-1=不明、UIでは3) */
    int honba, kyotaku;
} SimUiState;

static SimUiState g_sim;
static int g_sim_inited = 0;
static UiState g_sim_return_ui = UI_PLAYERS; /* 戻る先 (遷移元) */
static int g_sim_page = 0;    /* 0=手牌組み立て 1=条件 2=ローカル役 */
static int g_sim_target = 0;  /* 0手牌 1副露 2暗槓 3和了牌 4ドラ表示 5裏ドラ表示 */
static int g_sim_meld_kind = 0; /* 副露の種類 0チー 1ポン 2明槓 */
static int g_sim_use_red = 1;   /* チーで5を含む時、赤5を使うか */
static char g_sim_msg[96] = "";
static SimUiState g_sim_undo[64];
static int g_sim_undo_n = 0;

static void __attribute__((format(printf, 1, 2))) sim_set_msg(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_sim_msg, sizeof(g_sim_msg), fmt, ap);
    va_end(ap);
}

static void sim_push_undo(void)
{
    if (g_sim_undo_n >= 64) {
        memmove(&g_sim_undo[0], &g_sim_undo[1],
                sizeof(SimUiState) * 63);
        g_sim_undo_n = 63;
    }
    g_sim_undo[g_sim_undo_n++] = g_sim;
}

/* 副露が使う牌を展開する (戻り値 3 or 4) */
static int sim_meld_tiles(const SimMeldUi *m, int *out)
{
    if (!m || !out) return 0;
    if (m->kind == SIM_MELD_CHI) {
        out[0] = m->tile; out[1] = m->tile + 1; out[2] = m->tile + 2;
        return 3;
    }
    out[0] = out[1] = out[2] = m->tile;
    if (m->kind == SIM_MELD_PON) return 3;
    out[3] = m->tile;
    return 4;
}

/* 同種の使用枚数 (手牌・副露・暗槓・和了牌・ドラ表示・裏ドラ表示の通算) */
static int sim_used_count(int tile)
{
    int n = 0, i, j, tiles[4];
    if (tile < 0 || tile >= 34) return 0;
    for (i = 0; i < clamp_count(g_sim.hand_n, 13); i++)
        if (g_sim.hand[i].tile == tile) n++;
    for (i = 0; i < clamp_count(g_sim.meld_n, 4); i++) {
        int k = sim_meld_tiles(&g_sim.melds[i], tiles);
        for (j = 0; j < k; j++) if (tiles[j] == tile) n++;
    }
    if (g_sim.win_tile == tile) n++;
    for (i = 0; i < clamp_count(g_sim.dora_n, 5); i++)
        if (g_sim.dora[i].tile == tile) n++;
    for (i = 0; i < clamp_count(g_sim.ura_n, 5); i++)
        if (g_sim.ura[i].tile == tile) n++;
    return n;
}

/* その色の赤5が使用済みか (表示牌含む) */
static int sim_red_used(int suit)
{
    int i;
    if (suit < 0 || suit > 2) return 0;
    for (i = 0; i < clamp_count(g_sim.hand_n, 13); i++)
        if (g_sim.hand[i].red && g_sim.hand[i].tile >= 0 &&
            g_sim.hand[i].tile < 27 && g_sim.hand[i].tile / 9 == suit)
            return 1;
    for (i = 0; i < clamp_count(g_sim.meld_n, 4); i++)
        if (g_sim.melds[i].red > 0 && g_sim.melds[i].tile >= 0 &&
            g_sim.melds[i].tile < 27 && g_sim.melds[i].tile / 9 == suit)
            return 1;
    if (g_sim.win_red && g_sim.win_tile >= 0 && g_sim.win_tile < 27 &&
        g_sim.win_tile / 9 == suit) return 1;
    for (i = 0; i < clamp_count(g_sim.dora_n, 5); i++)
        if (g_sim.dora[i].red && g_sim.dora[i].tile >= 0 &&
            g_sim.dora[i].tile < 27 && g_sim.dora[i].tile / 9 == suit)
            return 1;
    for (i = 0; i < clamp_count(g_sim.ura_n, 5); i++)
        if (g_sim.ura[i].red && g_sim.ura[i].tile >= 0 &&
            g_sim.ura[i].tile < 27 && g_sim.ura[i].tile / 9 == suit)
            return 1;
    return 0;
}

/* 形としての枚数 (副露は3枚換算) */
static int sim_shape_n(void)
{
    return clamp_count(g_sim.hand_n, 13) +
           3 * clamp_count(g_sim.meld_n, 4) +
           (g_sim.win_tile >= 0 && g_sim.win_tile < 34 ? 1 : 0);
}

static int sim_open_meld(void)
{
    int i;
    for (i = 0; i < clamp_count(g_sim.meld_n, 4); i++)
        if (g_sim.melds[i].kind != SIM_MELD_KAN_CLOSED) return 1;
    return 0;
}
static int sim_has_kan_ui(void)
{
    int i;
    for (i = 0; i < clamp_count(g_sim.meld_n, 4); i++)
        if (g_sim.melds[i].kind == SIM_MELD_KAN_OPEN ||
            g_sim.melds[i].kind == SIM_MELD_KAN_CLOSED)
            return 1;
    return 0;
}
/* 天和/地和が成立する指定か (副露・暗槓とは両立しない) */
static int sim_first_draw_on(void)
{
    return g_sim.meld_n == 0 && g_sim.tsumo &&
           ((g_sim.dealer && g_sim.tenhou) ||
            (!g_sim.dealer && g_sim.chiihou));
}
/* 状況役ボタンの薄表示 (計算側の前提条件と一致させる)。
 * 排他する相手がONの場合は薄くせず、タップで相手を消して切り替える。
 * 一発と嶺上は複合するので排他しない。 */
static int sim_flag_dim(int i)
{
    int first = sim_first_draw_on();
    switch (i) {
    case 0: return !g_sim.riichi || first;              /* 一発 */
    case 1: return !g_sim.tsumo || first;               /* 海底 */
    case 2: return g_sim.tsumo;                         /* 河底 */
    case 3: return !g_sim.tsumo || first || !sim_has_kan_ui(); /* 嶺上 */
    case 4: return g_sim.tsumo;                         /* 槍槓 */
    case 5: return !g_sim.dealer || !g_sim.tsumo ||
                   g_sim.meld_n > 0;                    /* 天和 */
    default: return g_sim.dealer || !g_sim.tsumo ||
                    g_sim.meld_n > 0;                   /* 地和 */
    }
}

static void sim_sort_hand(void)
{
    sim_sort_tiles(g_sim.hand, clamp_count(g_sim.hand_n, 13));
}

static void sim_sample(void)
{
    /* モック例: 234m234m345p(赤)55p67s 和了8s リーチ ドラ表示4p */
    static const int hand[13] = { 1,2,3, 1,2,3, 11,12,13, 13,13, 23,24 };
    int i;
    memset(&g_sim, 0, sizeof(g_sim));
    g_sim.win_tile = 25;   /* 8索 */
    g_sim.hand_n = 13;
    for (i = 0; i < 13; i++) {
        g_sim.hand[i].tile = hand[i];
        g_sim.hand[i].red = (i == 8);
    }
    g_sim.dora[0].tile = 12;   /* 4筒 */
    g_sim.dora_n = 1;
    g_sim.riichi = 1;
    g_sim.keppai_visible = -1;   /* 待ち牌の見え枚数は不明 */
    g_sim.round_wind = 0;
    g_sim.seat_wind = 1;
    sim_set_msg("サンプル手牌です。牌をタップして組み替えられます");
}

static void enter_sim(void)
{
    g_sim_return_ui = g_ui;   /* 人数選択 / モード選択のどちらから来たか */
    if (!g_sim_inited) {
        sim_sample();
        g_sim_inited = 1;
    }
    g_sim_page = 0;
    g_ui = UI_SIM;
}

/* パレットの牌を今の入れる先へ入れられるか */
static int sim_can_add(int tile, int red)
{
    int suit;
    if (tile < 0 || tile >= 34) return 0;
    if (g_sim_target < 0 || g_sim_target > 5) return 0;
    /* count が範囲外なら追加先の添字が壊れるので全て拒否 */
    if (g_sim.hand_n < 0 || g_sim.hand_n > 13 ||
        g_sim.meld_n < 0 || g_sim.meld_n > 4 ||
        g_sim.dora_n < 0 || g_sim.dora_n > 5 ||
        g_sim.ura_n < 0 || g_sim.ura_n > 5) return 0;
    suit = tile / 9;
    if (red && sim_red_used(suit)) {
        /* 和了牌の赤5を同じ牌で再タップするのは許可 (case 3 参照) */
        if (!(g_sim_target == 3 && g_sim.win_tile == tile &&
              g_sim.win_red))
            return 0;
    }
    switch (g_sim_target) {
    case 0:  /* 手牌 (上限13-3*副露数。14枚目は和了牌として選べる) */
        return (sim_can_add_to_hand(g_sim.hand_n, g_sim.meld_n,
                                    g_sim.win_tile >= 0) ||
                sim_fourteenth_is_win(g_sim.hand_n, g_sim.meld_n,
                                      g_sim.win_tile >= 0)) &&
               sim_used_count(tile) < 4;
    case 1:  /* 副露 (手牌上限13-3*副露を破らない) */
        if (!sim_can_add_meld(g_sim.hand_n, g_sim.meld_n)) return 0;
        if (g_sim_meld_kind == 0) {          /* チー: タップ牌が先頭 */
            int start = red ? suit * 9 + 2 : tile;  /* 赤5タップは345 */
            if (tile >= 27 || start % 9 > 6) return 0;
            return sim_used_count(start) < 4 &&
                   sim_used_count(start + 1) < 4 &&
                   sim_used_count(start + 2) < 4;
        }
        if (g_sim_meld_kind == 1)            /* ポン */
            return sim_used_count(tile) <= 1;
        return sim_used_count(tile) == 0;    /* 明槓 */
    case 2:  /* 暗槓 */
        return sim_can_add_meld(g_sim.hand_n, g_sim.meld_n) &&
               sim_used_count(tile) == 0;
    case 3: {  /* 和了牌 (入れ替え。旧和了牌は空く) */
        int used;
        if (g_sim.win_tile < 0 && sim_shape_n() >= 14) return 0;
        used = sim_used_count(tile) -
                   (g_sim.win_tile == tile ? 1 : 0);
        if (red && g_sim.win_red && g_sim.win_tile == tile) return 1;
        if (red && sim_red_used(suit) &&
            !(g_sim.win_red && g_sim.win_tile / 9 == suit)) return 0;
        return used < 4;
    }
    case 4:  /* ドラ表示 */
        return g_sim.dora_n < 5 && sim_used_count(tile) < 4;
    default: /* 裏ドラ表示 */
        return g_sim.ura_n < 5 && sim_used_count(tile) < 4;
    }
}

static void sim_add_tile(int tile, int red)
{
    /* 手牌が上限で和了牌が未選択なら、タップした牌が14枚目
     * (和了牌) になる。入れる先を切り替えなくても選べる。 */
    int orig_target = g_sim_target;
    int as_win = (g_sim_target == 0 &&
                  sim_fourteenth_is_win(g_sim.hand_n, g_sim.meld_n,
                                        g_sim.win_tile >= 0));
    if (!sim_can_add(tile, red)) {
        if (g_sim_target == 0 &&
            !sim_can_add_to_hand(g_sim.hand_n, g_sim.meld_n,
                                 g_sim.win_tile >= 0) && !as_win)
            sim_set_msg("14枚揃っています。牌を外してから入れてください");
        else if ((g_sim_target == 1 || g_sim_target == 2) &&
                 !sim_can_add_meld(g_sim.hand_n, g_sim.meld_n))
            sim_set_msg("手牌が多すぎます。先に手牌を外してください");
        else if (g_sim_target == 1 && g_sim_meld_kind == 0 &&
                 (tile >= 27 || tile % 9 > 6) && !red)
            sim_set_msg("チーは順子の先頭牌をタップしてください");
        else
            sim_set_msg("その牌は入れられません (同種4枚まで)");
        return;
    }
    sim_push_undo();
    if (as_win) g_sim_target = 3;
    switch (g_sim_target) {
    case 0:
        g_sim.hand[g_sim.hand_n].tile = tile;
        g_sim.hand[g_sim.hand_n].red = red;
        g_sim.hand_n++;
        sim_sort_hand();
        break;
    case 1:
    case 2: {
        SimMeldUi *m = &g_sim.melds[g_sim.meld_n];
        int suit = tile / 9, rank = tile % 9;
        m->red = 0;
        if (g_sim_target == 2) {
            m->kind = SIM_MELD_KAN_CLOSED;
            m->tile = tile;
            if (rank == 4 && tile < 27) m->red = 1;  /* 5の槓は赤含む */
        } else if (g_sim_meld_kind == 0) {
            m->kind = SIM_MELD_CHI;
            m->tile = red ? suit * 9 + 2 : tile;
            /* 5を含むチーは赤5を使う設定なら赤入り */
            if (m->tile % 9 <= 4 && 4 <= m->tile % 9 + 2 &&
                (red || (g_sim_use_red && !sim_red_used(suit))))
                m->red = 1;
        } else if (g_sim_meld_kind == 1) {
            m->kind = SIM_MELD_PON;
            m->tile = tile;
            m->red = red ? 1 : 0;
        } else {
            m->kind = SIM_MELD_KAN_OPEN;
            m->tile = tile;
            if (rank == 4 && tile < 27) m->red = 1;
        }
        g_sim.meld_n++;
        /* 条件フラグ自動クリア: 副露・暗槓で天和/地和は消える。
         * 開いた副露ではリーチ・一発も成立しない (暗槓はリーチと
         * 一発を維持できるが、ダブルリーチは通常に落ちる) */
        g_sim.tenhou = 0;
        g_sim.chiihou = 0;
        if (m->kind != SIM_MELD_KAN_CLOSED) {
            g_sim.ippatsu = 0;
            g_sim.riichi = 0;
            g_sim.open_riichi = 0;
        } else if (g_sim.riichi == 2) {
            g_sim.riichi = 1;
        }
        sim_set_msg(m->kind == SIM_MELD_CHI ? "チーを追加しました" :
                    m->kind == SIM_MELD_PON ? "ポンを追加しました" :
                    m->kind == SIM_MELD_KAN_OPEN ? "明槓を追加しました" :
                    "暗槓を追加しました");
        break;
    }
    case 3:
        g_sim.win_tile = tile;
        g_sim.win_red = red;
        break;
    case 4:
        g_sim.dora[g_sim.dora_n].tile = tile;
        g_sim.dora[g_sim.dora_n].red = red;
        g_sim.dora_n++;
        break;
    default:
        g_sim.ura[g_sim.ura_n].tile = tile;
        g_sim.ura[g_sim.ura_n].red = red;
        g_sim.ura_n++;
        break;
    }
    if (as_win)
        sim_set_msg("14枚目を和了牌にしました");
    else if (orig_target <= 2 &&
             sim_fourteenth_is_win(g_sim.hand_n, g_sim.meld_n,
                                   g_sim.win_tile >= 0)) {
        /* 手牌・副露が揃ったら入れる先を和了牌へ自動で切り替える */
        g_sim_target = 3;
        sim_set_msg("14枚目 (和了牌) をタップしてください");
    } else if (g_sim_target != 1 && g_sim_target != 2)
        sim_set_msg("");
}

/* 現在の状態を simscore 入力へ変換して評価する */
static SimStatus sim_evaluate_current(SimResult *r)
{
    SimInput in;
    int i;
    memset(&in, 0, sizeof(in));
    in.win_tile = (g_sim.win_tile >= 0 &&
                   g_sim.win_tile < SIM_TILE_TYPES) ? g_sim.win_tile : -1;
    for (i = 0; i < clamp_count(g_sim.hand_n, 13); i++) {
        if (g_sim.hand[i].tile < 0 || g_sim.hand[i].tile >= SIM_TILE_TYPES)
            continue;
        in.concealed[g_sim.hand[i].tile]++;
        in.aka_count += g_sim.hand[i].red ? 1 : 0;
    }
    /* meld/dora/ura は容量 (4/5/5) でクランプし、牌番号も手牌と
     * 同じ形で範囲チェックする。数えるのは実際に積んだ分だけ。 */
    in.meld_count = 0;
    for (i = 0; i < clamp_count(g_sim.meld_n, 4); i++) {
        int tile = g_sim.melds[i].tile;
        int kind = g_sim.melds[i].kind;
        int red_n;
        if (tile < 0 || tile >= SIM_TILE_TYPES) continue;
        if (kind < SIM_MELD_CHI || kind > SIM_MELD_KAN_CLOSED) continue;
        red_n = clamp_count(g_sim.melds[i].red, 4);
        in.melds[in.meld_count].kind = (SimMeldKind)kind;
        in.melds[in.meld_count].tile = tile;
        in.aka_count += red_n;
        in.meld_count++;
    }
    if (in.win_tile >= 0 && g_sim.win_red) in.aka_count++;
    in.dora_ind_count = 0;
    for (i = 0; i < clamp_count(g_sim.dora_n, 5); i++) {
        int tile = g_sim.dora[i].tile;
        if (tile < 0 || tile >= SIM_TILE_TYPES) continue;
        in.dora_ind[in.dora_ind_count++] = tile;
    }
    in.ura_ind_count = 0;
    for (i = 0; i < clamp_count(g_sim.ura_n, 5); i++) {
        int tile = g_sim.ura[i].tile;
        if (tile < 0 || tile >= SIM_TILE_TYPES) continue;
        in.ura_ind[in.ura_ind_count++] = tile;
    }
    in.is_dealer = g_sim.dealer;
    in.is_tsumo = g_sim.tsumo;
    in.round_wind = g_sim.round_wind;
    in.seat_wind = g_sim.seat_wind;
    in.riichi = g_sim.riichi;
    in.ippatsu = g_sim.ippatsu;
    in.haitei = g_sim.haitei;
    in.houtei = g_sim.houtei;
    in.rinshan = g_sim.rinshan;
    in.chankan = g_sim.chankan;
    in.tenhou = g_sim.tenhou;
    in.chiihou = g_sim.chiihou;
    in.local_yaku_mask = g_local_yaku_mask;
    in.custom = g_custom_yaku;
    in.custom_count = g_custom_count;
    in.tsubame_gaeshi = g_sim.tsubame_gaeshi;
    in.kanburi = g_sim.kanburi;
    in.renhou = g_sim.renhou;
    in.open_riichi = (g_sim.open_riichi && g_sim.riichi) ? 1 : 0;
    in.consecutive_kan = g_sim.consecutive_kan;
    in.first_turn_kan = g_sim.first_turn_kan;
    in.win_streak = g_sim.win_streak;
    in.keppai_visible = g_sim.keppai_visible;
    /* 赤ドラ三色用: 手牌・副露・和了牌にある赤5の色 (表示牌は含めない) */
    in.aka_suits_mask = 0;
    for (i = 0; i < clamp_count(g_sim.hand_n, 13); i++)
        if (g_sim.hand[i].red && g_sim.hand[i].tile >= 0 &&
            g_sim.hand[i].tile < 27)
            in.aka_suits_mask |= 1 << (g_sim.hand[i].tile / 9);
    for (i = 0; i < clamp_count(g_sim.meld_n, 4); i++)
        if (g_sim.melds[i].red > 0 && g_sim.melds[i].tile >= 0 &&
            g_sim.melds[i].tile < 27)
            in.aka_suits_mask |= 1 << (g_sim.melds[i].tile / 9);
    if (g_sim.win_red && g_sim.win_tile >= 0 && g_sim.win_tile < 27)
        in.aka_suits_mask |= 1 << (g_sim.win_tile / 9);
    in.honba = g_sim.honba;
    in.kyotaku = g_sim.kyotaku;
    /* 上画面と下画面 (条件/ローカル) が毎フレーム評価するため、
     * 入力が変わっていなければ前回の結果を返す */
    {
        static SimInput cached_in;
        static SimResult cached_r;
        static SimStatus cached_st;
        static int cached_valid = 0;
        static int cached_custom_gen = -1;
        /* 自作役はポインタ渡しなので中身の変更は世代で検出する */
        if (cached_valid && cached_custom_gen == g_custom_gen &&
            memcmp(&cached_in, &in, sizeof(in)) == 0) {
            *r = cached_r;
            return cached_st;
        }
        cached_st = sim_evaluate(&in, &cached_r);
        cached_in = in;
        cached_custom_gen = g_custom_gen;
        cached_valid = 1;
        *r = cached_r;
        return cached_st;
    }
}

/* シミュレーション牌を描く。画像そのまま、枠は足さない。
 * dim=薄く、highlight=青緑に光らせる (和了牌)。 */
static void draw_sim_tile(float x, float y, float w, int tile, int red,
                          int dim, int highlight, int face_up)
{
    float h = w * TILE_IMG_H / TILE_IMG_W;
    int glow = dora_glow_is_tile(tile, red, face_up);
    if (glow && !dim)
        draw_dora_glow_edge(x + w / 2.0f, y + h / 2.0f, w, h, 0.0f);
    if (!g_tiles) {
        C2D_DrawRectSolid(x, y, 0.5f, w, h,
                          dim ? COL_BTN_OFF : COL_TILE_FACE);
        if (face_up)
            draw_text_center(x + w / 2.0f, y + h * 0.3f, w / 34.0f,
                             red ? COL_BTN_RON : COL_BLACK, "%s",
                             sim_tile_name(tile));
        return;
    }
    {
        int idx;
        C2D_Image img;
        C2D_ImageTint tint;
        float scale = w / TILE_IMG_W;
        idx = sim_tile_sprite_index(tile, red, face_up);
        img = C2D_SpriteSheetGetImage(g_tiles, idx);
        if (dim)
            C2D_PlainImageTint(&tint, C2D_Color32(0x30, 0x30, 0x30, 0xFF),
                               0.72f);
        else if (highlight)
            C2D_PlainImageTint(&tint, COL_PLATE_TEAL, 0.35f);
        else {
            /* 装備中の牌デザイン (結果画面・3/4人対局でも反映) */
            const GachaPrize *tp = gacha_equip_prize(GACHA_KIND_TILE);
            if (tp)
                C2D_PlainImageTint(&tint,
                    g_gacha.equip[GACHA_KIND_TILE] == 1
                        ? gacha_rainbow_color(x, y)
                        : gacha_rgb_color(tp->rgb), 0.32f);
            else if (glow)
                C2D_PlainImageTint(&tint, COL_ACCENT, 0.14f);
            else
                C2D_PlainImageTint(&tint, COL_WHITE, 0.0f);
        }
        C2D_DrawImageAt(img, x, y, 0.5f, &tint, scale, scale);
    }
}

/* 手牌+副露+和了牌の表示レイアウト。描画とタッチ判定で共有する。
 * hits: kind 0=手牌 1=副露 2=和了牌、idx はその番号。戻り値は牌幅。 */
typedef struct { float x, y, w, h; int kind, idx; } SimHit;
static float sim_display_layout(float x0, float y, float max_w, float max_tile_w,
                                SimHit *hits, int *hit_n, int hit_cap)
{
    float units = 0, w, x = x0;
    int i, j, hn = 0;
    int hand_n = clamp_count(g_sim.hand_n, 13);
    int meld_n = clamp_count(g_sim.meld_n, 4);
    units += hand_n;
    for (i = 0; i < meld_n; i++) {
        int tiles[4];
        units += sim_meld_tiles(&g_sim.melds[i], tiles) + 0.45f;
    }
    if (g_sim.win_tile >= 0 && g_sim.win_tile < 34) units += 1.55f;
    if (units < 1) units = 1;
    w = max_w / units;
    if (w > max_tile_w) w = max_tile_w;
    for (i = 0; i < hand_n; i++) {
        if (hits && hn < hit_cap) {
            hits[hn].x = x; hits[hn].y = y; hits[hn].w = w;
            hits[hn].h = w * 4.0f / 3.0f; hits[hn].kind = 0;
            hits[hn].idx = i; hn++;
        }
        x += w;
    }
    for (i = 0; i < meld_n; i++) {
        int tiles[4];
        int k = sim_meld_tiles(&g_sim.melds[i], tiles);
        x += w * 0.45f;
        for (j = 0; j < k; j++) {
            if (hits && j == 0 && hn < hit_cap) {
                hits[hn].x = x; hits[hn].y = y; hits[hn].w = w * k;
                hits[hn].h = w * 4.0f / 3.0f; hits[hn].kind = 1;
                hits[hn].idx = i; hn++;
            }
            x += w;
        }
    }
    if (g_sim.win_tile >= 0 && g_sim.win_tile < 34) {
        x += w * 0.55f;
        if (hits && hn < hit_cap) {
            hits[hn].x = x; hits[hn].y = y; hits[hn].w = w;
            hits[hn].h = w * 4.0f / 3.0f; hits[hn].kind = 2;
            hits[hn].idx = 0; hn++;
        }
    }
    if (hit_n) *hit_n = hn;
    return w;
}

static void draw_sim_display(float x0, float y, float max_w, float max_tile_w)
{
    float w = sim_display_layout(x0, y, max_w, max_tile_w, NULL, NULL, 0);
    float x = x0;
    int i, j;
    if (g_sim.hand_n == 0 && g_sim.meld_n == 0 && g_sim.win_tile < 0)
        draw_text(x0 + 4, y + 4, 0.46f, COL_DIM_TEXT,
                  "パレットの牌をタップして手牌を組んでください");
    for (i = 0; i < clamp_count(g_sim.hand_n, 13); i++) {
        draw_sim_tile(x, y, w, g_sim.hand[i].tile, g_sim.hand[i].red,
                      0, 0, 1);
        x += w;
    }
    for (i = 0; i < clamp_count(g_sim.meld_n, 4); i++) {
        int tiles[4];
        int k = sim_meld_tiles(&g_sim.melds[i], tiles);
        int red_left = clamp_count(g_sim.melds[i].red, 4);
        x += w * 0.45f;
        for (j = 0; j < k; j++) {
            int face = 1, red = 0;
            /* 暗槓は両端が裏向き */
            if (g_sim.melds[i].kind == SIM_MELD_KAN_CLOSED &&
                (j == 0 || j == k - 1))
                face = 0;
            if (face && red_left > 0 && tiles[j] % 9 == 4 &&
                tiles[j] < 27) {
                red = 1;
                red_left--;
            }
            draw_sim_tile(x, y, w, tiles[j], red, 0, 0, face);
            x += w;
        }
    }
    if (g_sim.win_tile >= 0 && g_sim.win_tile < 34) {
        x += w * 0.55f;
        draw_sim_tile(x, y, w, g_sim.win_tile, g_sim.win_red, 0, 1, 1);
        draw_text_center(x + w / 2.0f, y - 11, 0.36f, COL_PLATE_TEAL, "和了");
    }
}

/* ドラ表示・裏ドラ表示の小さい列。hits があればタッチ判定用に記録する
 * (kind 3=ドラ 4=裏)。戻り値は列の右端x。 */
static float draw_sim_indicators(float x, float y, SimHit *hits, int *hit_n,
                                 int hit_cap)
{
    int i;
    int dora_n = clamp_count(g_sim.dora_n, 5);
    int ura_n = clamp_count(g_sim.ura_n, 5);
    draw_text(x, y + 2, 0.42f, COL_WHITE, "ドラ");
    x += 34;
    for (i = 0; i < 5; i++) {
        if (i < dora_n) {
            draw_sim_tile(x, y, 13, g_sim.dora[i].tile, g_sim.dora[i].red,
                          0, 0, 1);
            if (hits && hit_n && *hit_n >= 0 && *hit_n < hit_cap) {
                hits[*hit_n].x = x; hits[*hit_n].y = y;
                hits[*hit_n].w = 13; hits[*hit_n].h = 17.3f;
                hits[*hit_n].kind = 3; hits[*hit_n].idx = i;
                (*hit_n)++;
            }
        } else {
            draw_sim_tile(x, y, 13, 0, 0, 1, 0, 0);
        }
        x += 14;
    }
    x += 4;
    draw_text(x, y + 2, 0.42f, COL_WHITE, "裏");
    x += 20;
    for (i = 0; i < 5; i++) {
        if (i < ura_n) {
            draw_sim_tile(x, y, 13, g_sim.ura[i].tile, g_sim.ura[i].red,
                          0, 0, 1);
            if (hits && hit_n && *hit_n >= 0 && *hit_n < hit_cap) {
                hits[*hit_n].x = x; hits[*hit_n].y = y;
                hits[*hit_n].w = 13; hits[*hit_n].h = 17.3f;
                hits[*hit_n].kind = 4; hits[*hit_n].idx = i;
                (*hit_n)++;
            }
        } else {
            draw_sim_tile(x, y, 13, 0, 0, 1, 0, 0);
        }
        x += 14;
    }
    return x;
}

static const char *sim_wind_name(int w)
{
    static const char *names[4] = { "東", "南", "西", "北" };
    return names[w & 3];
}

/* 結果の状態文 (和了でない時) */
static void sim_status_text(const SimResult *r, char *buf, size_t size)
{
    int shape = sim_shape_n();
    if (r->status == SIM_NO_YAKU)
        snprintf(buf, size, "和了形ですが役がありません");
    else if (r->status == SIM_INVALID)
        snprintf(buf, size, "牌の組み合わせが不正です");
    else if (shape < 14)
        snprintf(buf, size, "あと%d枚で14枚になります%s", 14 - shape,
                 g_sim.win_tile < 0 ? " (和了牌も選んでください)" : "");
    else
        snprintf(buf, size, "和了形ではありません");
}

/* 支払い内訳の文字列 */
static void sim_breakdown_text(const SimPoints *p, char *buf, size_t size)
{
    if (!g_sim.tsumo)
        snprintf(buf, size, "ロン %s点", fmt_points(p->ron));
    else if (g_sim.dealer)
        snprintf(buf, size, "%s点オール", fmt_points(p->tsumo_all));
    else
        snprintf(buf, size, "親%s点 / 子%s点",
                 fmt_points(p->tsumo_dealer), fmt_points(p->tsumo_child));
}

/* --- 上画面: 結果 --- */
static void draw_sim_top(void)
{
    SimResult r;
    SimStatus st = sim_evaluate_current(&r);
    char buf[160];
    int i;

    draw_background(400);
    draw_head_center(200, 6, 0.72f, COL_ACCENT, "点数シミュレーション");
    draw_sim_display(16, 36, 368, 20);
    draw_sim_indicators(16, 68, NULL, NULL, 0);
    snprintf(buf, sizeof(buf), "%s・%s 場風%s 自風%s%s",
             g_sim.dealer ? "親" : "子", g_sim.tsumo ? "ツモ" : "ロン",
             sim_wind_name(g_sim.round_wind),
             sim_wind_name(g_sim.seat_wind),
             /* 天和/地和・副露ありではリーチは成立しないので出さない */
             sim_first_draw_on() || sim_open_meld() ? "" :
             g_sim.riichi == 2 && g_sim.meld_n == 0
                 ? (g_sim.open_riichi ? " オープンダブルリーチ"
                                      : " ダブルリーチ") :
             g_sim.riichi ? (g_sim.open_riichi ? " オープンリーチ"
                                               : " リーチ") : "");
    draw_text_fit(238, 70, 150, 0.44f, COL_WHITE, buf);

    draw_plate(12, 92, 376, 128, 0);
    if (st != SIM_OK) {
        sim_status_text(&r, buf, sizeof(buf));
        draw_text_center(200, 138, 0.62f, COL_WHITE, "%s", buf);
        draw_text_center(200, 168, 0.46f, COL_DIM_TEXT,
                         "下画面で牌と条件を選ぶと自動で計算します");
    } else {
        /* 役一覧 + ドラ類。自作役も core が役一覧に入れて返す。
         * 自作役名だけシステムフォントで描き、マイナス翻は赤系。 */
        int n = 0;
        struct { const char *name; int han; int custom; } entries[72];
        for (i = 0; i < r.yaku_count && n < 69; i++) {
            int ci, is_custom = 0;
            for (ci = 0; ci < g_custom_count; ci++) {
                if (r.yaku[i].name == g_custom_yaku[ci].name ||
                    (r.yaku[i].name &&
                     strcmp(r.yaku[i].name, g_custom_yaku[ci].name) == 0))
                    is_custom = 1;
            }
            entries[n].name = r.yaku[i].name;
            entries[n].han = r.yaku[i].han;
            entries[n].custom = is_custom;
            n++;
        }
        if (r.dora_count > 0) {
            entries[n].name = "ドラ";
            entries[n].han = r.dora_count;
            entries[n].custom = 0;
            n++;
        }
        if (r.ura_count > 0) {
            entries[n].name = "裏ドラ";
            entries[n].han = r.ura_count;
            entries[n].custom = 0;
            n++;
        }
        if (r.aka_count > 0) {
            entries[n].name = "赤ドラ";
            entries[n].han = r.aka_count;
            entries[n].custom = 0;
            n++;
        }
        /* 6列で全部出す。行数が多い時はピッチと文字を縮める */
        {
            int rows = (n + 5) / 6;
            float pitch = rows > 4 ? 56.0f / rows : 14.0f;
            float sc = pitch / 14.0f * 0.44f;
            if (sc < 0.26f) sc = 0.26f;
            for (i = 0; i < n; i++) {
                float x = 20 + (i % 6) * 62;
                float y = 96 + (i / 6) * pitch;
                char han[24];
                float hw;
                snprintf(han, sizeof(han), "%d翻", entries[i].han);
                hw = text_width(sc, han);
                if (entries[i].custom)
                    draw_custom_name_fit(x, y, 60 - hw - 4, sc,
                                         COL_WHITE, entries[i].name);
                else
                    draw_head_fit(x, y, 60 - hw - 4, sc, COL_WHITE,
                                  entries[i].name);
                draw_text(x + 60 - hw, y, sc,
                          entries[i].han < 0 ? COL_MINUS : COL_WHITE,
                          "%s", han);
            }
        }
        /* 通常 / 青天井 比較 */
        {
            char sub[128];
            draw_plate(20, 154, 176, 60, 1);
            snprintf(buf, sizeof(buf), "通常 %d翻%d符 %s",
                     r.han, r.fu, r.limit_name);
            draw_text_fit(28, 157, 162, 0.46f, COL_ACCENT, buf);
            snprintf(buf, sizeof(buf), "%s点", fmt_points(r.normal.total));
            draw_text_fit(28, 175, 162, 0.78f, COL_WHITE, buf);
            sim_breakdown_text(&r.normal, sub, sizeof(sub));
            draw_text_fit(28, 198, 162, 0.4f, COL_DIM_TEXT, sub);

            draw_plate(204, 154, 176, 60, 1);
            snprintf(buf, sizeof(buf), "青天井 %d翻%d符",
                     r.aotenjou_han, r.fu);
            draw_text_fit(212, 157, 162, 0.46f, COL_PLATE_TEAL, buf);
            snprintf(buf, sizeof(buf), "%s点",
                     fmt_points(r.aotenjou.total));
            draw_text_fit(212, 175, 162, 0.78f, COL_WHITE, buf);
            sim_breakdown_text(&r.aotenjou, sub, sizeof(sub));
            draw_text_fit(212, 198, 162, 0.4f, COL_DIM_TEXT, sub);
        }
        if (g_sim.honba > 0 || g_sim.kyotaku > 0)
            draw_text(24, 222, 0.4f, COL_DIM_TEXT,
                      "%d本場・供託%d本込み", g_sim.honba, g_sim.kyotaku);
    }
    draw_text_center(200, 224, 0.4f, COL_DIM_TEXT,
                     "B: 戻る / L・R: ページ切替");
}

/* --- 下画面 共通ヘッダ --- */
#define SIM_BACK_X 4
#define SIM_PAGE_X 236
#define SIM_HEAD_Y 4
#define SIM_HEAD_H 20
static void draw_sim_header(void)
{
    draw_plate(SIM_BACK_X, SIM_HEAD_Y, 52, SIM_HEAD_H, 0);
    draw_text_center(SIM_BACK_X + 26, SIM_HEAD_Y + 3, 0.44f, COL_WHITE,
                     "戻る");
    draw_head_center(146, SIM_HEAD_Y + 2, 0.52f, COL_ACCENT,
                     "点数シミュレーション");
    draw_plate(SIM_PAGE_X, SIM_HEAD_Y, 80, SIM_HEAD_H, 1);
    draw_text_center(SIM_PAGE_X + 40, SIM_HEAD_Y + 3, 0.44f, COL_ACCENT,
                     g_sim_page == 0 ? "条件へ"
                     : g_sim_page == 1 ? "ローカルへ" : "手牌を直す");
}

/* --- 下画面1: 手牌組み立て --- */
#define SIM_TARGET_Y 80
#define SIM_KIND_Y 102
#define SIM_PAL_Y 124
#define SIM_PAL_PITCH 29
#define SIM_PAL_X 22
#define SIM_PAL_TILE_W 21
#define SIM_PAL_TILE_PITCH 22.5f

static void draw_sim_build_bottom(void)
{
    static const char *targets[6] = {
        "手牌", "副露", "暗槓", "和了牌", "ドラ表示", "裏ドラ表示"
    };
    static const char *kind_labels[3] = { "チー", "ポン", "明槓" };
    static const char *row_labels[4] = { "萬", "筒", "索", "字" };
    int i, row, col;

    draw_background(320);
    draw_sim_header();
    draw_sim_display(4, 28, 312, 21);
    draw_sim_indicators(4, 58, NULL, NULL, 0);
    draw_text_fit(232, 60, 84, 0.38f, COL_DIM_TEXT, g_sim_msg);

    /* 入れる先 */
    for (i = 0; i < 6; i++) {
        float x = 4 + i * 53;
        draw_plate(x, SIM_TARGET_Y, 50, 20, g_sim_target == i);
        draw_text_center(x + 25, SIM_TARGET_Y + 4, 0.4f,
                         g_sim_target == i ? COL_ACCENT : COL_WHITE,
                         "%s", targets[i]);
    }
    /* 副露の種類 / ヒント */
    if (g_sim_target == 1) {
        for (i = 0; i < 3; i++) {
            float x = 4 + i * 53;
            draw_plate(x, SIM_KIND_Y, 50, 18, g_sim_meld_kind == i);
            draw_text_center(x + 25, SIM_KIND_Y + 3, 0.42f,
                             g_sim_meld_kind == i ? COL_ACCENT : COL_WHITE,
                             "%s", kind_labels[i]);
        }
        /* 赤5の使う/使わないはチーでだけ効く (ポンは赤5タップ、
         * 明槓・暗槓は5の槓に赤5が必ず入る) */
        if (g_sim_meld_kind == 0) {
            draw_plate(170, SIM_KIND_Y, 96, 18, g_sim_use_red);
            draw_text_center(218, SIM_KIND_Y + 3, 0.42f,
                             g_sim_use_red ? COL_ACCENT : COL_WHITE,
                             "赤5: %s", g_sim_use_red ? "使う" : "使わない");
        }
    } else if (g_sim_target == 2) {
        draw_text(6, SIM_KIND_Y + 3, 0.42f, COL_DIM_TEXT,
                  "暗槓にする牌をタップ (4枚全部使います)");
    } else {
        static const char *hints[6] = {
            "手牌に入れる牌をタップ (表示中の牌タップで外す)",
            "", "",
            "和了牌をタップ (もう一度で入れ替え)",
            "ドラ表示牌をタップ (最大5枚)",
            "裏ドラ表示牌をタップ (リーチ時のみ有効)"
        };
        draw_text(6, SIM_KIND_Y + 3, 0.42f, COL_DIM_TEXT, "%s",
                  hints[g_sim_target >= 0 && g_sim_target < 6
                        ? g_sim_target : 0]);
    }

    /* 牌パレット: 萬筒索は 1-5,赤5,6-9 (赤5は普通の5の右)、字牌は東南西北白發中 */
    for (row = 0; row < 4; row++) {
        float y = SIM_PAL_Y + row * SIM_PAL_PITCH;
        draw_text_center(11, y + 7, 0.5f, COL_ACCENT, "%s", row_labels[row]);
        for (col = 0; col < 10; col++) {
            int tile, red = 0;
            float x = SIM_PAL_X + col * SIM_PAL_TILE_PITCH;
            if (!sim_palette_tile(row, col, &tile, &red)) break;
            draw_sim_tile(x, y, SIM_PAL_TILE_W, tile, red,
                          !sim_can_add(tile, red), 0, 1);
        }
    }
    /* 右側ボタン */
    {
        static const char *btns[3] = { "1枚戻す", "全部消す", "サンプル" };
        for (i = 0; i < 3; i++) {
            float y = SIM_PAL_Y + i * SIM_PAL_PITCH;
            draw_plate(252, y, 64, 27, 0);
            draw_text_center(284, y + 6, 0.44f, COL_WHITE, "%s", btns[i]);
        }
        draw_text_center(284, SIM_PAL_Y + 3 * SIM_PAL_PITCH + 6, 0.38f,
                         COL_DIM_TEXT, "形 %d/14枚", sim_shape_n());
    }
}

/* --- 下画面2: 条件 --- */
#define SIM_COND_Y0 30
#define SIM_COND_PITCH 29
static void draw_sim_seg(float x, float y, float w, const char *label,
                         int sel, int dim)
{
    draw_plate(x, y, w, 24, sel && !dim);
    draw_text_center_fit(x + w / 2.0f, y + 5, w - 6, 0.46f,
                         dim ? COL_FAINT : sel ? COL_ACCENT : COL_WHITE,
                         label);
}

static void draw_sim_cond_bottom(void)
{
    SimResult r;
    SimStatus st = sim_evaluate_current(&r);
    char buf[128];
    int i;
    static const char *flag_labels[7] = {
        "一発", "海底", "河底", "嶺上", "槍槓", "天和", "地和"
    };
    int flags[7];
    int open_meld = 0;

    draw_background(320);
    draw_sim_header();
    for (i = 0; i < clamp_count(g_sim.meld_n, 4); i++)
        if (g_sim.melds[i].kind != SIM_MELD_KAN_CLOSED) open_meld = 1;

    /* 親子・ロン/ツモ */
    draw_sim_seg(8, SIM_COND_Y0, 72, "親", g_sim.dealer, 0);
    draw_sim_seg(84, SIM_COND_Y0, 72, "子", !g_sim.dealer, 0);
    draw_sim_seg(168, SIM_COND_Y0, 72, "ロン", !g_sim.tsumo, 0);
    draw_sim_seg(244, SIM_COND_Y0, 68, "ツモ", g_sim.tsumo, 0);
    /* 場風・自風 */
    draw_text(8, SIM_COND_Y0 + SIM_COND_PITCH + 5, 0.46f, COL_WHITE, "場風");
    draw_text(8, SIM_COND_Y0 + SIM_COND_PITCH * 2 + 5, 0.46f, COL_WHITE,
              "自風");
    for (i = 0; i < 4; i++) {
        draw_sim_seg(48 + i * 66, SIM_COND_Y0 + SIM_COND_PITCH, 62,
                     sim_wind_name(i), g_sim.round_wind == i, 0);
        draw_sim_seg(48 + i * 66, SIM_COND_Y0 + SIM_COND_PITCH * 2, 62,
                     sim_wind_name(i), g_sim.seat_wind == i, 0);
    }
    /* リーチ (副露・天和/地和では成立せず、ダブルは暗槓でも不可) */
    {
        int riichi_dim = open_meld || sim_first_draw_on();
        draw_text(8, SIM_COND_Y0 + SIM_COND_PITCH * 3 + 5, 0.46f,
                  riichi_dim ? COL_FAINT : COL_WHITE, "リーチ");
        draw_sim_seg(64, SIM_COND_Y0 + SIM_COND_PITCH * 3, 76, "なし",
                     g_sim.riichi == 0, riichi_dim);
        draw_sim_seg(144, SIM_COND_Y0 + SIM_COND_PITCH * 3, 76, "リーチ",
                     g_sim.riichi == 1, riichi_dim);
        draw_sim_seg(224, SIM_COND_Y0 + SIM_COND_PITCH * 3, 88, "ダブル",
                     g_sim.riichi == 2, riichi_dim || g_sim.meld_n > 0);
    }
    /* 状況役 */
    flags[0] = g_sim.ippatsu; flags[1] = g_sim.haitei;
    flags[2] = g_sim.houtei; flags[3] = g_sim.rinshan;
    flags[4] = g_sim.chankan; flags[5] = g_sim.tenhou;
    flags[6] = g_sim.chiihou;
    for (i = 0; i < 7; i++) {
        float x = 8 + (i % 4) * 78;
        float y = SIM_COND_Y0 + SIM_COND_PITCH * 4 + (i / 4) * 28;
        draw_sim_seg(x, y, 74, flag_labels[i], flags[i], sim_flag_dim(i));
    }
    /* 本場・供託 */
    {
        float y = SIM_COND_Y0 + SIM_COND_PITCH * 4 + 58;
        draw_text(8, y + 5, 0.46f, COL_WHITE, "本場");
        draw_sim_seg(52, y, 36, "-", 0, g_sim.honba <= 0);
        draw_text_center(108, y + 5, 0.5f, COL_ACCENT, "%d", g_sim.honba);
        draw_sim_seg(128, y, 36, "+", 0, 0);
        draw_text(172, y + 5, 0.46f, COL_WHITE, "供託");
        draw_sim_seg(216, y, 36, "-", 0, g_sim.kyotaku <= 0);
        draw_text_center(272, y + 5, 0.5f, COL_ACCENT, "%d", g_sim.kyotaku);
        draw_sim_seg(288, y, 28, "+", 0, 0);
    }
    /* ミニ結果 */
    if (st == SIM_OK) {
        snprintf(buf, sizeof(buf), "%d翻%d符 通常%s点 / 青天井%s点",
                 r.han, r.fu, fmt_points(r.normal.total),
                 fmt_points(r.aotenjou.total));
        draw_text_fit(8, 222, 304, 0.46f, COL_ACCENT, buf);
    } else {
        sim_status_text(&r, buf, sizeof(buf));
        draw_text_fit(8, 222, 304, 0.46f, COL_DIM_TEXT, buf);
    }
}

/* --- 下画面3: ローカル役 --- */
/* 状況フラグ8種 (3列x3行)。形で決まる役は自動判定。 */
#define SIM_LOCAL_FLAG_N 8
#define SIM_LOCAL_FLAG_Y0 (SIM_COND_Y0 + SIM_COND_PITCH + 24)
#define SIM_LOCAL_FLAG_PITCH 28
static const char *const g_sim_local_flag_labels[SIM_LOCAL_FLAG_N] = {
    "燕返し", "槓振り", "人和",
    "オープンリーチ", "連開花", "頭槓和",
    "八連荘", "欠牌和"
};
static int sim_local_flag_value(int i)
{
    switch (i) {
    case 0: return g_sim.tsubame_gaeshi;
    case 1: return g_sim.kanburi;
    case 2: return g_sim.renhou;
    case 3: return g_sim.open_riichi;
    case 4: return g_sim.consecutive_kan >= 2;
    case 5: return g_sim.first_turn_kan;
    case 6: return g_sim.win_streak >= 8;
    default: return g_sim.keppai_visible >= 3;
    }
}
static int sim_local_flag_dim(int i)
{
    static const MjLocalMask bits[SIM_LOCAL_FLAG_N] = {
        MJ_LOCAL_TSUBAME, MJ_LOCAL_KANBURI, MJ_LOCAL_RENHOU,
        MJ_LOCAL_OPEN_RIICHI, MJ_LOCAL_RENKAIHOU, MJ_LOCAL_TOUKANHOU,
        MJ_LOCAL_HACHIRENCHAN, MJ_LOCAL_KEPPAIHOU
    };
    if (i < 0 || i >= SIM_LOCAL_FLAG_N) return 1;
    if (!(g_local_yaku_mask & bits[i])) return 1;
    switch (i) {
    case 0: return g_sim.tsumo;                     /* 燕返し */
    case 1: return g_sim.tsumo;                     /* 槓振り */
    case 2: return g_sim.tsumo || g_sim.dealer ||
                    g_sim.meld_n > 0;               /* 人和 */
    case 3: return !g_sim.riichi || sim_open_meld() ||
                    sim_first_draw_on();            /* オープンリーチ */
    case 4: return !g_sim.tsumo || !sim_has_kan_ui(); /* 連開花 */
    case 5: return !g_sim.tsumo || !sim_has_kan_ui(); /* 頭槓和 */
    default: return 0;                              /* 八連荘・欠牌和 */
    }
}
/* 状況フラグの切り替え (連開花・頭槓和は嶺上も立てる) */
static void sim_local_flag_toggle(int i)
{
    if (sim_local_flag_dim(i)) return;
    switch (i) {
    case 0: g_sim.tsubame_gaeshi = !g_sim.tsubame_gaeshi; break;
    case 1: g_sim.kanburi = !g_sim.kanburi; break;
    case 2: g_sim.renhou = !g_sim.renhou; break;
    case 3: g_sim.open_riichi = !g_sim.open_riichi; break;
    case 4:
        g_sim.consecutive_kan = g_sim.consecutive_kan >= 2 ? 0 : 2;
        if (g_sim.consecutive_kan >= 2) {
            g_sim.rinshan = 1;
            g_sim.haitei = 0;
        }
        break;
    case 5:
        g_sim.first_turn_kan = !g_sim.first_turn_kan;
        if (g_sim.first_turn_kan) {
            g_sim.rinshan = 1;
            g_sim.haitei = 0;
        }
        break;
    case 6: g_sim.win_streak = g_sim.win_streak >= 8 ? 0 : 8; break;
    default:
        g_sim.keppai_visible = g_sim.keppai_visible >= 3 ? -1 : 3;
        break;
    }
}

static void draw_sim_local_bottom(void)
{
    SimResult r;
    SimStatus st = sim_evaluate_current(&r);
    char buf[128];
    int i;
    draw_background(320);
    draw_sim_header();
    draw_text_fit(8, SIM_COND_Y0 + 5, 304, 0.46f, COL_WHITE,
                  "使用する役はルール設定で個別に変更できます");
    draw_text(8, SIM_COND_Y0 + 24, 0.44f, COL_ACCENT,
              "現在 %d/%d種が有効です",
              local_inuse_count(), local_total_count());
    for (i = 0; i < SIM_LOCAL_FLAG_N; i++) {
        float x = 8 + (i % 3) * 104;
        float y = SIM_LOCAL_FLAG_Y0 + (i / 3) * SIM_LOCAL_FLAG_PITCH;
        draw_sim_seg(x, y, 96, g_sim_local_flag_labels[i],
                     sim_local_flag_value(i), sim_local_flag_dim(i));
    }
    draw_text_fit(8, 172, 304, 0.42f, COL_DIM_TEXT,
                  "オープンリーチはリーチと併用、連開花・頭槓和は嶺上ツモ");
    draw_text_fit(8, 190, 304, 0.42f, COL_DIM_TEXT,
                  "八連荘は8連勝目、欠牌和は待ち牌3枚見えで判定します");
    draw_text_fit(8, 208, 304, 0.42f, COL_WHITE,
                  "形で決まる役は自動で付きます");
    if (st == SIM_OK) {
        snprintf(buf, sizeof(buf), "%d翻%d符 通常%s点 / 青天井%s点",
                 r.han, r.fu, fmt_points(r.normal.total),
                 fmt_points(r.aotenjou.total));
        draw_text_fit(8, 224, 304, 0.44f, COL_ACCENT, buf);
    }
}

static void draw_sim_bottom(void)
{
    if (g_sim_page == 0) draw_sim_build_bottom();
    else if (g_sim_page == 1) draw_sim_cond_bottom();
    else draw_sim_local_bottom();
}

/* --- 入力 --- */
static int sim_hit_test(const SimHit *hits, int n, int tx, int ty)
{
    int i;
    for (i = 0; i < n; i++)
        if (tx >= hits[i].x && tx < hits[i].x + hits[i].w &&
            ty >= hits[i].y && ty < hits[i].y + hits[i].h)
            return i;
    return -1;
}

static void sim_remove_hit(const SimHit *hit)
{
    int i, idx;
    if (!hit) return;
    idx = hit->idx;
    /* idx が現在の要素範囲内か検証してから触る (範囲外は無効) */
    switch (hit->kind) {
    case 0:
        if (idx < 0 || idx >= g_sim.hand_n || g_sim.hand_n > 13) return;
        break;
    case 1:
        if (idx < 0 || idx >= g_sim.meld_n || g_sim.meld_n > 4) return;
        break;
    case 2:
        break;
    case 3:
        if (idx < 0 || idx >= g_sim.dora_n || g_sim.dora_n > 5) return;
        break;
    case 4:
        if (idx < 0 || idx >= g_sim.ura_n || g_sim.ura_n > 5) return;
        break;
    default:
        return;
    }
    sim_push_undo();
    switch (hit->kind) {
    case 0:  /* 手牌 */
        for (i = idx; i < g_sim.hand_n - 1; i++)
            g_sim.hand[i] = g_sim.hand[i + 1];
        g_sim.hand_n--;
        break;
    case 1:  /* 副露 */
        for (i = idx; i < g_sim.meld_n - 1; i++)
            g_sim.melds[i] = g_sim.melds[i + 1];
        g_sim.meld_n--;
        break;
    case 2:  /* 和了牌 */
        g_sim.win_tile = -1;
        g_sim.win_red = 0;
        break;
    case 3:  /* ドラ表示 */
        for (i = idx; i < g_sim.dora_n - 1; i++)
            g_sim.dora[i] = g_sim.dora[i + 1];
        g_sim.dora_n--;
        break;
    case 4:  /* 裏ドラ表示 */
        for (i = idx; i < g_sim.ura_n - 1; i++)
            g_sim.ura[i] = g_sim.ura[i + 1];
        g_sim.ura_n--;
        break;
    }
    if (!sim_has_kan_ui()) g_sim.rinshan = 0;
    sim_set_msg("");
}

static void update_sim(u32 down, int touch_down, int tx, int ty)
{
    if (down & KEY_B) { g_ui = g_sim_return_ui; return; }
    if (down & KEY_R) {
        g_sim_page = (g_sim_page + 1) % 3;
        return;
    }
    if (down & KEY_L) {
        g_sim_page = (g_sim_page + 2) % 3;
        return;
    }
    if (down & KEY_Y) {  /* 1枚戻す */
        if (g_sim_undo_n > 0) g_sim = g_sim_undo[--g_sim_undo_n];
        return;
    }
    if (!touch_down) return;

    /* ヘッダ */
    if (ty >= SIM_HEAD_Y && ty < SIM_HEAD_Y + SIM_HEAD_H) {
        if (tx >= SIM_BACK_X && tx < SIM_BACK_X + 52) g_ui = g_sim_return_ui;
        else if (tx >= SIM_PAGE_X && tx < SIM_PAGE_X + 80)
            g_sim_page = (g_sim_page + 1) % 3;
        return;
    }

    if (g_sim_page == 0) {
        SimHit hits[32];
        int hit_n = 0, idx, i;
        sim_display_layout(4, 28, 312, 21, hits, &hit_n, 32);
        /* ドラ/裏ドラ表示の判定 (描画と同じ配置) */
        {
            float x = 4 + 34;
            for (i = 0; i < clamp_count(g_sim.dora_n, 5); i++) {
                if (hit_n >= 0 && hit_n < 32) {
                    hits[hit_n].x = x; hits[hit_n].y = 58;
                    hits[hit_n].w = 13; hits[hit_n].h = 17.3f;
                    hits[hit_n].kind = 3; hits[hit_n].idx = i; hit_n++;
                }
                x += 14;
            }
            x = 4 + 34 + 5 * 14 + 4 + 20;
            for (i = 0; i < clamp_count(g_sim.ura_n, 5); i++) {
                if (hit_n >= 0 && hit_n < 32) {
                    hits[hit_n].x = x; hits[hit_n].y = 58;
                    hits[hit_n].w = 13; hits[hit_n].h = 17.3f;
                    hits[hit_n].kind = 4; hits[hit_n].idx = i; hit_n++;
                }
                x += 14;
            }
        }
        idx = sim_hit_test(hits, hit_n, tx, ty);
        if (idx >= 0) { sim_remove_hit(&hits[idx]); return; }

        /* 入れる先 */
        if (ty >= SIM_TARGET_Y && ty < SIM_TARGET_Y + 20) {
            for (i = 0; i < 6; i++)
                if (tx >= 4 + i * 53 && tx < 4 + i * 53 + 50)
                    g_sim_target = i;
            return;
        }
        /* 副露の種類・赤5設定 */
        if (g_sim_target == 1 && ty >= SIM_KIND_Y &&
            ty < SIM_KIND_Y + 18) {
            for (i = 0; i < 3; i++)
                if (tx >= 4 + i * 53 && tx < 4 + i * 53 + 50)
                    g_sim_meld_kind = i;
            if (g_sim_meld_kind == 0 && tx >= 170 && tx < 266)
                g_sim_use_red = !g_sim_use_red;
            return;
        }
        /* 右側ボタン */
        if (tx >= 252 && tx < 316) {
            for (i = 0; i < 3; i++) {
                float y = SIM_PAL_Y + i * SIM_PAL_PITCH;
                if (ty >= y && ty < y + 27) {
                    if (i == 0) {
                        if (g_sim_undo_n > 0)
                            g_sim = g_sim_undo[--g_sim_undo_n];
                    } else if (i == 1) {
                        sim_push_undo();
                        g_sim.hand_n = 0;
                        g_sim.meld_n = 0;
                        g_sim.win_tile = -1;
                        g_sim.win_red = 0;
                        g_sim.dora_n = 0;
                        g_sim.ura_n = 0;
                        sim_set_msg("全部消しました");
                    } else {
                        sim_push_undo();
                        sim_sample();
                    }
                    return;
                }
            }
        }
        /* パレット */
        if (ty >= SIM_PAL_Y && tx >= SIM_PAL_X) {
            int row = (ty - SIM_PAL_Y) / SIM_PAL_PITCH;
            int col = (int)((tx - SIM_PAL_X) / SIM_PAL_TILE_PITCH);
            if (row >= 0 && row < 4 && col >= 0 && col < 10) {
                int tile, red = 0;
                float px = SIM_PAL_X + col * SIM_PAL_TILE_PITCH;
                if (tx >= px + SIM_PAL_TILE_W) return;  /* 隙間 */
                if (!sim_palette_tile(row, col, &tile, &red)) return;
                sim_add_tile(tile, red);
            }
        }
        return;
    }

    /* ローカル役ページ (使用する役の個別変更はルール設定側) */
    if (g_sim_page == 2) {
        int i;
        for (i = 0; i < SIM_LOCAL_FLAG_N; i++) {
            float x = 8 + (i % 3) * 104;
            float y = SIM_LOCAL_FLAG_Y0 + (i / 3) * SIM_LOCAL_FLAG_PITCH;
            if (tx >= x && tx < x + 96 && ty >= y && ty < y + 24)
                sim_local_flag_toggle(i);
        }
        return;
    }

    /* 条件ページ */
    {
        int i;
        float y;
        /* 親子・ロン/ツモ */
        y = SIM_COND_Y0;
        if (ty >= y && ty < y + 24) {
            /* 条件フラグ自動クリア: 親子・ロン/ツモ切替で
             * 成立しなくなる状況役を落とす */
            if (tx >= 8 && tx < 80) {
                g_sim.dealer = 1;
                g_sim.chiihou = 0;
                g_sim.renhou = 0;
            } else if (tx >= 84 && tx < 156) {
                g_sim.dealer = 0;
                g_sim.tenhou = 0;
            } else if (tx >= 168 && tx < 240) {
                g_sim.tsumo = 0;
                g_sim.haitei = 0;
                g_sim.rinshan = 0;
                g_sim.tenhou = 0;
                g_sim.chiihou = 0;
                g_sim.consecutive_kan = 0;
                g_sim.first_turn_kan = 0;
            } else if (tx >= 244 && tx < 312) {
                g_sim.tsumo = 1;
                g_sim.houtei = 0;
                g_sim.chankan = 0;
                g_sim.tsubame_gaeshi = 0;
                g_sim.kanburi = 0;
                g_sim.renhou = 0;
            }
            return;
        }
        /* 場風・自風 */
        for (i = 0; i < 4; i++) {
            float x = 48 + i * 66;
            if (tx >= x && tx < x + 62) {
                y = SIM_COND_Y0 + SIM_COND_PITCH;
                if (ty >= y && ty < y + 24) g_sim.round_wind = i;
                y = SIM_COND_Y0 + SIM_COND_PITCH * 2;
                if (ty >= y && ty < y + 24) g_sim.seat_wind = i;
            }
        }
        /* リーチ (副露・天和/地和では薄表示で、タップも効かない。
         * ダブルは暗槓がある時も選べない) */
        y = SIM_COND_Y0 + SIM_COND_PITCH * 3;
        if (ty >= y && ty < y + 24) {
            if (sim_open_meld() || sim_first_draw_on()) return;
            if (tx >= 64 && tx < 140) {
                g_sim.riichi = 0;
                g_sim.ippatsu = 0;
                g_sim.open_riichi = 0;
            }
            else if (tx >= 144 && tx < 220) g_sim.riichi = 1;
            else if (tx >= 224 && tx < 312 && g_sim.meld_n == 0)
                g_sim.riichi = 2;
            return;
        }
        /* 状況役 */
        for (i = 0; i < 7; i++) {
            float x = 8 + (i % 4) * 78;
            y = SIM_COND_Y0 + SIM_COND_PITCH * 4 + (i / 4) * 28;
            if (tx >= x && tx < x + 74 && ty >= y && ty < y + 24) {
                int *flags[7] = {
                    &g_sim.ippatsu, &g_sim.haitei, &g_sim.houtei,
                    &g_sim.rinshan, &g_sim.chankan, &g_sim.tenhou,
                    &g_sim.chiihou
                };
                /* 薄表示 (条件に合わない) 項目は切り替えない */
                if (!sim_flag_dim(i)) {
                    *flags[i] = !*flags[i];
                    if (*flags[i]) {
                        /* 排他する相手は消す (一発と嶺上は複合可) */
                        if (i == 1) g_sim.rinshan = 0;        /* 海底 */
                        else if (i == 3) g_sim.haitei = 0;    /* 嶺上 */
                        else if (i == 2) g_sim.chankan = 0;   /* 河底 */
                        else if (i == 4) g_sim.houtei = 0;    /* 槍槓 */
                        else if (i == 5 || i == 6) {          /* 天和/地和 */
                            g_sim.riichi = 0;
                            g_sim.open_riichi = 0;
                            g_sim.ippatsu = 0;
                            g_sim.haitei = 0;
                            g_sim.rinshan = 0;
                            if (i == 5) g_sim.chiihou = 0;
                            else g_sim.tenhou = 0;
                        }
                    }
                }
                return;
            }
        }
        /* 本場・供託 */
        y = SIM_COND_Y0 + SIM_COND_PITCH * 4 + 58;
        if (ty >= y && ty < y + 24) {
            if (tx >= 52 && tx < 88 && g_sim.honba > 0) g_sim.honba--;
            else if (tx >= 128 && tx < 164 && g_sim.honba < 99)
                g_sim.honba++;
            else if (tx >= 216 && tx < 252 && g_sim.kyotaku > 0)
                g_sim.kyotaku--;
            else if (tx >= 288 && tx < 316 && g_sim.kyotaku < 99)
                g_sim.kyotaku++;
        }
    }
}

/* ---------- 何切る (1人モード) ---------- */
/*
 * 難易度選択 -> 出題 (全10問) -> 解説 -> 結果。
 * 問題は core/nanikiru.c が生成方式で大量に作るため、
 * 同じ問題が繰り返し出ることはほぼ無い。直近40問の署名と
 * 照合して引き直すので、同じセット内でも重ならない。
 * 操作は対局と同じダブルタップ (選択 -> もう一度で解答)。
 */
static const char *const g_nani_diff_names[3] = { "初級", "中級", "上級" };
static const char *const g_nani_diff_descs[3] = {
    "通常34種・聴牌〜1シャンテン",
    "清一色・1〜2シャンテン",
    "清一色・ドラ・役を優先する切り"
};
static const char *const g_nani_sanma_descs[3] = {
    "三麻・聴牌〜1シャンテン",
    "三麻・1〜2シャンテン",
    "三麻・ドラ・役を優先する切り"
};
static const char *const g_nani_diff_long1[3] = {
    "切った後は聴牌〜1シャンテンで、",
    "切った後は1〜2シャンテンで、",
    "受け入れ最大の切りと、ドラ・赤ドラや"
};
static const char *const g_nani_diff_long2[3] = {
    "正解と2位の差が大きい問題です。ヒントは減点なし。",
    "正解と2位の差が小さい問題です。ヒントは得点半分。",
    "狙える役を残す切りが食い違う問題です。"
};

static void nani_tile_name(char *buf, size_t size, int tile)
{
    snprintf(buf, size, "%s",
             tile >= 0 && tile < MJ_NANIKIRU_TILES
                 ? sim_tile_name(tile) : "?");
}

/* 何切るの牌を描く (34種対応。画像そのまま、枠は足さない) */
static void nani_draw_tile(float x, float y, float w, int tile, int red,
                           u32 tint_color, float tint_blend)
{
    if (!g_tiles) {
        draw_sim_tile(x, y, w, tile, red, 0, tint_blend > 0.0f, 1);
        return;
    }
    {
        int idx = sim_tile_sprite_index(tile, red, 1);
        C2D_Image img = C2D_SpriteSheetGetImage(g_tiles, idx);
        C2D_ImageTint tint;
        float scale = w / TILE_IMG_W;
        C2D_PlainImageTint(&tint, tint_color, tint_blend);
        C2D_DrawImageAt(img, x, y, 0.5f, &tint, scale, scale);
    }
}

static const char *nani_mode_label(void)
{
    if (g_nani_sanma) return "三麻";
    return g_nani_diff_sel == MJ_NANIKIRU_EASY ? "通常34種" : "清一色";
}

/* 場風・自風の表示 (例「場風：東 自風：南（子）」)。
 * 問題データの round_wind/seat_wind を出題・解説の両画面に出す。 */
static void nani_wind_label(char *buf, size_t size)
{
    static const char *const winds[4] = { "東", "南", "西", "北" };
    int rw = g_nani_q.round_wind, sw = g_nani_q.seat_wind;
    if (rw < 0 || rw > 3) rw = 0;
    if (sw < 0 || sw > 3) sw = 0;
    snprintf(buf, size, "場風：%s 自風：%s（%s）",
             winds[rw], winds[sw], sw == 0 ? "親" : "子");
}

static void nani_shanten_label(char *buf, size_t size, int shanten)
{
    if (shanten <= 0) snprintf(buf, size, "聴牌");
    else snprintf(buf, size, "%dシャンテン", shanten);
}

/* 表示順の手牌14枚 (理牌13枚 + ツモ牌を右端に分離) */
static int nani_hand_list(int out[14])
{
    int counts[MJ_NANIKIRU_TILES], n = 0, r, k;
    memcpy(counts, g_nani_q.counts, sizeof(counts));
    if (g_nani_q.drawn >= 0 && g_nani_q.drawn < MJ_NANIKIRU_TILES &&
        counts[g_nani_q.drawn] > 0)
        counts[g_nani_q.drawn]--;
    for (r = 0; r < MJ_NANIKIRU_TILES; r++)
        for (k = 0; k < counts[r] && n < 13; k++)
            out[n++] = r;
    while (n < 13) out[n++] = g_nani_q.drawn;
    out[13] = g_nani_q.drawn;
    return 14;
}

/* 表示インデックス i の牌が赤5かどうか (5のうち1枚だけ赤) */
static int nani_tile_is_red(const int list[14], int i)
{
    int k;
    if (!g_nani_q.aka || list[i] != g_nani_q.aka_tile) return 0;
    for (k = 0; k < i; k++)
        if (list[k] == g_nani_q.aka_tile) return 0;
    return 1;
}

static int nani_recent_contains(const MjNanikiruQuestion *q)
{
    int i;
    for (i = 0; i < g_nani_recent_n; i++) {
        const NaniSignature *sig = &g_nani_recent[i];
        if (sig->dora_indicator == q->dora_indicator &&
            sig->aka_tile == q->aka_tile && sig->mode == q->mode &&
            sig->kita_count == q->kita_count &&
            memcmp(sig->counts, q->counts, sizeof(sig->counts)) == 0)
            return 1;
    }
    return 0;
}

static void nani_new_question(void)
{
    int tries;
    if (!g_nani_rng_ready) {
        mj_nanikiru_rng_seed(&g_nani_rng, next_seed());
        g_nani_rng_ready = 1;
    }
    for (tries = 0; tries < 30; tries++) {
        if (!mj_nanikiru_generate_ex(
                &g_nani_rng, g_nani_diff_sel,
                mj_nanikiru_mode_for(g_nani_diff_sel, g_nani_sanma),
                (MjSuit)g_suit_sel, &g_nani_q))
            break;
        if (!nani_recent_contains(&g_nani_q)) break;
    }
    {
        NaniSignature *sig = &g_nani_recent[g_nani_recent_pos];
        memcpy(sig->counts, g_nani_q.counts, sizeof(sig->counts));
        sig->dora_indicator = g_nani_q.dora_indicator;
        sig->aka_tile = g_nani_q.aka_tile;
        sig->mode = g_nani_q.mode;
        sig->kita_count = g_nani_q.kita_count;
        g_nani_recent_pos = (g_nani_recent_pos + 1) % 40;
        if (g_nani_recent_n < 40) g_nani_recent_n++;
    }
    g_nani_selected = 13;
    g_nani_hint = 0;
    g_nani_answer_rank = -1;
    g_nani_aim[0] = '\0';
}

static void enter_nanikiru(void)
{
    g_nani_sanma = 0;   /* 何切るは1人モードのみ (三麻版は削除) */
    g_nani_phase = NANI_DIFF;
    g_ui = UI_NANIKIRU;
}

static void nani_start_set(void)
{
    g_nani_q_index = 0;
    g_nani_score = 0;
    g_nani_correct_n = g_nani_close_n = g_nani_wrong_n = 0;
    g_nani_new_record = 0;
    settings_save();    /* 難易度・色の前回選択を保存 */
    nani_new_question();
    g_nani_phase = NANI_QUESTION;
}

/* 上級解説用に、正解の切りで狙える役の行を作る */
static void nani_build_aim(void)
{
    int c13[MJ_RANKS], visible[MJ_RANKS], r, i;
    int base, dora_rank;
    MjAssistEval ev;
    size_t used = 0;
    g_nani_aim[0] = '\0';
    if (g_nani_q.correct_rank < 0) return;
    if (g_nani_q.mode != MJ_NANIKIRU_MODE_CHINITSU) {
        /* 通常34種・三麻は core が作った狙える役を使う */
        snprintf(g_nani_aim, sizeof(g_nani_aim), "%s", g_nani_q.aim);
        return;
    }
    base = g_nani_q.suit * 9;
    dora_rank = g_nani_q.dora_tile % 9;
    for (r = 0; r < MJ_RANKS; r++) {
        c13[r] = g_nani_q.counts[base + r];
        visible[r] = g_nani_q.counts[base + r] +
                     (base + r == g_nani_q.dora_indicator ? 1 : 0);
    }
    c13[g_nani_q.correct_rank - base]--;
    mj_assist_evaluate(c13, NULL, 0, (MjSuit)g_nani_q.suit,
                       &dora_rank, 1,
                       g_nani_q.aka_held[g_nani_q.correct_rank],
                       visible, &ev);
    for (i = 0; i < ev.yaku_count && i < 4; i++) {
        const char *name = assist_yaku_name(ev.yaku[i].yaku_bit,
                                                ev.yaku[i].han);
        int w;
        if (!name[0]) continue;
        w = snprintf(g_nani_aim + used, sizeof(g_nani_aim) - used,
                     "%s%s%s", i ? " ＞ " : "狙い: ",
                     ev.yaku[i].confirmed ? "★" : "", name);
        if (w < 0 || (size_t)w >= sizeof(g_nani_aim) - used) break;
        used += (size_t)w;
    }
}

static void nani_answer(int rank)
{
    MjNanikiruGrade grade;
    int points;
    if (rank < 0 || rank >= MJ_NANIKIRU_TILES || !g_nani_q.valid[rank]) return;
    mj_nanikiru_judge(&g_nani_q, rank, g_nani_hint, &grade, &points);
    g_nani_answer_rank = rank;
    g_nani_grade = grade;
    g_nani_points = points;
    g_nani_score += points;
    if (grade == MJ_NANIKIRU_CORRECT) g_nani_correct_n++;
    else if (grade == MJ_NANIKIRU_CLOSE) g_nani_close_n++;
    else g_nani_wrong_n++;
    play_practice_grade_se(grade);
    nani_build_aim();
    g_nani_phase = NANI_EXPLAIN;
}

static void nani_next(void)
{
    if (g_nani_q_index + 1 >= MJ_NANIKIRU_QUESTIONS) {
        int d = g_nani_diff_sel;
        g_nani_new_record = 0;
        if (g_nani_score > g_nani_best_score[g_nani_sanma][d]) {
            g_nani_best_score[g_nani_sanma][d] = g_nani_score;
            g_nani_new_record = 1;
        }
        if (g_nani_correct_n > g_nani_best_correct[g_nani_sanma][d])
            g_nani_best_correct[g_nani_sanma][d] = g_nani_correct_n;
        settings_save();
        gacha_gain(150, "何切る10問完了");
        g_nani_phase = NANI_RESULT;
    } else {
        g_nani_q_index++;
        nani_new_question();
        g_nani_phase = NANI_QUESTION;
    }
}

/* 下画面の手牌。explain 時は正解を青緑、自分の解答を金で光らせる */
static void nani_draw_hand(int explain)
{
    int list[14], i;
    nani_hand_list(list);
    for (i = 0; i < 14; i++) {
        float x = hand_tile_x(i, 14, 1);
        int y = HAND_Y;
        u32 tint = COL_WHITE;
        float blend = 0.0f;
        if (explain) {
            if (g_nani_q.correct_mask & (1ULL << list[i])) {
                tint = COL_PLATE_TEAL; blend = 0.45f;
            } else if (list[i] == g_nani_answer_rank) {
                tint = COL_ACCENT; blend = 0.45f;
            }
        } else if (i == g_nani_selected) {
            y -= HAND_LIFT;
            tint = COL_TILE_SEL; blend = 0.35f;
        }
        nani_draw_tile(x, y, HAND_TILE_W, list[i],
                       nani_tile_is_red(list, i), tint, blend);
    }
    if (!explain && g_nani_selected >= 0 && g_nani_selected < 14) {
        float x = hand_tile_x(g_nani_selected, 14, 1);
        /* 選択中の牌の上に▲ (図形描画) */
        C2D_DrawTriangle(x + HAND_TILE_W / 2.0f, HAND_Y - HAND_LIFT - 4,
                         COL_ACCENT,
                         x + 4, HAND_Y - HAND_LIFT - 13, COL_ACCENT,
                         x + HAND_TILE_W - 4, HAND_Y - HAND_LIFT - 13,
                         COL_ACCENT, 0.5f);
    }
}

/* 進捗ドット (10問) */
static void nani_draw_progress(float cx, float y)
{
    int i;
    for (i = 0; i < MJ_NANIKIRU_QUESTIONS; i++) {
        u32 col = COL_FAINT;
        if (g_nani_phase == NANI_RESULT ||
            i < g_nani_q_index ||
            (i == g_nani_q_index &&
             (g_nani_phase == NANI_EXPLAIN || g_nani_phase == NANI_ALL)))
            col = COL_PLATE_TEAL;
        else if (i == g_nani_q_index)
            col = COL_ACCENT;
        C2D_DrawCircleSolid(cx + (i - 4.5f) * 18.0f, y, 0.5f, 4.0f, col);
    }
}

static void draw_nanikiru_top(void)
{
    char buf[128], name[16], sh[32];
    draw_background(400);
    if (g_nani_phase == NANI_DIFF) {
        int d = g_nani_diff_sel;
        draw_head_center(200, 24, 1.1f, COL_ACCENT, "%s",
                         g_nani_sanma ? "何切る（三麻）" : "何切る");
        draw_text_center(200, 74, 0.55f, COL_WHITE, "全10問・1000点満点");
        draw_plate(40, 104, 320, 76, 0);
        draw_head_center(200, 112, 0.7f, COL_ACCENT, "%s",
                         g_nani_diff_names[d]);
        draw_text_center(200, 142, 0.5f, COL_WHITE, "%s",
                         g_nani_diff_long1[d]);
        draw_text_center_fit(200, 160, 300, 0.5f, COL_WHITE,
                             g_nani_diff_long2[d]);
        if (g_nani_best_score[g_nani_sanma][d] > 0)
            draw_text_center(200, 196, 0.55f, COL_PLATE_TEAL,
                             "最高記録: %d点 (正解%d問)",
                             g_nani_best_score[g_nani_sanma][d],
                             g_nani_best_correct[g_nani_sanma][d]);
        else
            draw_text_center(200, 196, 0.55f, COL_DIM_TEXT,
                             "最高記録: まだありません");
        return;
    }
    if (g_nani_phase == NANI_RESULT) {
        draw_head_center(200, 30, 1.1f, COL_ACCENT, "結果");
        snprintf(buf, sizeof(buf), "%d点", g_nani_score);
        draw_head_center(200, 82, 1.5f, COL_WHITE, "%s", buf);
        draw_text_center(200, 140, 0.6f, COL_WHITE,
                         "正解%d問・惜しい%d問・不正解%d問",
                         g_nani_correct_n, g_nani_close_n, g_nani_wrong_n);
        if (g_nani_new_record)
            draw_head_center(200, 172, 0.75f, COL_ACCENT,
                             "最高記録を更新しました");
        else
            draw_text_center(200, 176, 0.55f, COL_DIM_TEXT,
                             "最高記録: %d点 (正解%d問)",
                             g_nani_best_score[g_nani_sanma][g_nani_diff_sel],
                             g_nani_best_correct[g_nani_sanma][g_nani_diff_sel]);
        nani_draw_progress(200, 218);
        return;
    }
    if (g_nani_phase == NANI_QUESTION) {
        draw_head_center(200, 14, 0.85f, COL_ACCENT, "何切る");
        draw_text_center(200, 52, 0.55f, COL_WHITE,
                         "第%d問 / 全%d問・%s・%s・スコア %d点",
                         g_nani_q_index + 1, MJ_NANIKIRU_QUESTIONS,
                         g_nani_diff_names[g_nani_diff_sel],
                         nani_mode_label(), g_nani_score);
        draw_plate(40, 84, 320, 84, 0);
        draw_text(64, 98, 0.55f, COL_WHITE, "ドラ表示");
        nani_draw_tile(150, 94, 28, g_nani_q.dora_indicator, 0,
                       COL_WHITE, 0.0f);
        nani_tile_name(name, sizeof(name), g_nani_q.dora_tile);
        draw_text(196, 104, 0.55f, COL_ACCENT, "ドラは%s", name);
        if (g_nani_q.mode == MJ_NANIKIRU_MODE_SANMA) {
            snprintf(buf, sizeof(buf),
                     "三麻・萬子1・9のみ・抜きドラ 北%d枚%s",
                     g_nani_q.kita_count,
                     g_nani_q.aka ? "・赤5入り" : "");
            draw_text_fit(64, 140, 280, 0.5f, COL_DIM_TEXT, buf);
        } else if (g_nani_q.mode == MJ_NANIKIRU_MODE_NORMAL)
            draw_text(64, 140, 0.5f, COL_DIM_TEXT,
                      "通常34種・門前%s",
                      g_nani_q.aka ? "・赤5入り" : "");
        else
            draw_text(64, 140, 0.5f, COL_DIM_TEXT, "%s・門前%s",
                      suit_name_jp((MjSuit)g_nani_q.suit),
                      g_nani_q.aka ? "・赤5入り" : "");
        nani_wind_label(buf, sizeof(buf));
        draw_text_center(200, 156, 0.5f, COL_ACCENT, "%s", buf);
        draw_text_center(200, 182, 0.5f, COL_DIM_TEXT,
                         "正解%d・惜しい%d・不正解%d",
                         g_nani_correct_n, g_nani_close_n, g_nani_wrong_n);
        nani_draw_progress(200, 216);
        return;
    }
    /* 解説・全ての切り */
    {
        int correct = g_nani_q.correct_rank;
        int order[MJ_NANIKIRU_TILES], n, i, rows;
        const char *grade_text =
            g_nani_grade == MJ_NANIKIRU_CORRECT ? "正解" :
            g_nani_grade == MJ_NANIKIRU_CLOSE ? "惜しい" : "不正解";
        u32 grade_col =
            g_nani_grade == MJ_NANIKIRU_CORRECT ? COL_PLATE_TEAL :
            g_nani_grade == MJ_NANIKIRU_CLOSE ? COL_ACCENT : COL_BTN_RON;
        draw_head(24, 10, 0.85f, grade_col, "%s", grade_text);
        draw_text(150, 18, 0.6f, COL_WHITE, "+%d点", g_nani_points);
        nani_tile_name(name, sizeof(name), g_nani_answer_rank);
        draw_text(250, 18, 0.5f, COL_DIM_TEXT, "あなた: %s切り", name);
        nani_wind_label(buf, sizeof(buf));
        draw_text(250, 34, 0.4f, COL_DIM_TEXT, "%s", buf);
        if (g_nani_phase == NANI_EXPLAIN && correct >= 0) {
            /* 正解の受け入れ牌 (残り枚数付き) */
            int x = 24, t;
            nani_tile_name(name, sizeof(name), correct);
            nani_shanten_label(sh, sizeof(sh), g_nani_q.shanten[correct]);
            draw_text(24, 46, 0.55f, COL_WHITE, "正解は%s切り・%s・%s",
                      name, sh,
                      g_nani_q.shanten[correct] == 0 ? "待ち" : "受け入れ");
            draw_text(300, 46, 0.55f, COL_ACCENT, "%d種%d枚",
                      g_nani_q.ukeire_kinds[correct],
                      g_nani_q.ukeire_tiles[correct]);
            {
                int kinds = g_nani_q.ukeire_kinds[correct];
                float tw = kinds <= 9 ? 24.0f : kinds <= 12 ? 20.0f : 16.0f;
                float pitch = kinds > 0 ? 352.0f / kinds : 38.0f;
                if (pitch > 38.0f) pitch = 38.0f;
                for (t = 0; t < MJ_NANIKIRU_TILES; t++) {
                    if (!(g_nani_q.ukeire_mask[correct] & (1ULL << t)))
                        continue;
                    nani_draw_tile(x, 72, tw, t, 0, COL_WHITE, 0.0f);
                    draw_text_center(x + tw / 2.0f, 106, 0.42f,
                                     COL_DIM_TEXT, "残%d",
                                     mj_nanikiru_remaining(&g_nani_q, t));
                    x += (int)pitch;
                }
            }
            if (g_nani_diff_sel == MJ_NANIKIRU_HARD) {
                int u = g_nani_q.ukeire_best_rank;
                nani_tile_name(name, sizeof(name), u);
                snprintf(buf, sizeof(buf),
                         "受け入れ最大は%s切り (%d枚) ですが、"
                         "ドラ・赤を残す切りが正解です",
                         name, g_nani_q.ukeire_tiles[u]);
                draw_text_fit(24, 126, 352, 0.46f, COL_DIM_TEXT, buf);
                if (g_nani_aim[0])
                    draw_text_fit(24, 144, 352, 0.46f, COL_PLATE_TEAL,
                                  g_nani_aim);
            }
        }
        /* 切り比べ (解説は上位5件、全ての切りは全件) */
        n = mj_nanikiru_ranking(&g_nani_q, order);
        rows = g_nani_phase == NANI_ALL ? n : (n < 5 ? n : 5);
        {
            float y0 = g_nani_phase == NANI_ALL ? 52.0f :
                       (g_nani_diff_sel == MJ_NANIKIRU_HARD ? 166.0f : 132.0f);
            float pitch = g_nani_phase == NANI_ALL
                        ? (rows <= 9 ? 20.0f : 180.0f / rows) : 17.0f;
            float tscale = pitch >= 17.0f ? 0.48f : 0.40f;
            if (g_nani_phase == NANI_ALL)
                draw_text(24, 34, 0.5f, COL_DIM_TEXT,
                          "全ての切り比べ (%s順)",
                          g_nani_diff_sel == MJ_NANIKIRU_HARD
                              ? "高打点評価" : "受け入れ");
            for (i = 0; i < rows; i++) {
                int r = order[i];
                float y = y0 + i * pitch;
                int is_correct = (g_nani_q.correct_mask & (1ULL << r)) != 0;
                nani_tile_name(name, sizeof(name), r);
                nani_shanten_label(sh, sizeof(sh), g_nani_q.shanten[r]);
                draw_text(24, y, tscale,
                          is_correct ? COL_PLATE_TEAL : COL_WHITE,
                          "%s切り", name);
                draw_text(120, y, tscale, COL_DIM_TEXT, "%s", sh);
                draw_text(210, y, tscale, COL_WHITE, "%d種%d枚",
                          g_nani_q.ukeire_kinds[r],
                          g_nani_q.ukeire_tiles[r]);
                if (g_nani_diff_sel == MJ_NANIKIRU_HARD)
                    draw_text(290, y, 0.44f, COL_DIM_TEXT, "評価%d",
                              g_nani_q.score[r]);
                if (is_correct)
                    draw_text(352, y, tscale, COL_PLATE_TEAL, "正解");
                else if (r == g_nani_answer_rank)
                    draw_text(340, y, tscale, COL_ACCENT, "あなた");
            }
        }
    }
}

#define NANI_ROW_X 16
#define NANI_ROW_W 288
#define NANI_ROW_H 40
#define NANI_ROW_Y0 36
#define NANI_ROW_PITCH 48
#define NANI_COLOR_X 16
#define NANI_COLOR_Y 184
#define NANI_COLOR_W 176
#define NANI_START_X 204
#define NANI_START_W 100
#define NANI_HINT_X 236
#define NANI_HINT_Y 8
#define NANI_HINT_W 76
#define NANI_HINT_H 36
#define NANI_BTN_Y 150
#define NANI_BTN_H 40

static void draw_nanikiru_bottom(void)
{
    int i;
    char buf[128], name[16], sh[32];
    draw_background(320);
    if (g_nani_phase == NANI_DIFF) {
        draw_back_button();
        draw_head_center(160, 6, 0.65f, COL_ACCENT, "%s",
                         g_nani_sanma ? "難易度を選ぶ（三麻）"
                                      : "難易度を選ぶ");
        for (i = 0; i < 3; i++) {
            float y = NANI_ROW_Y0 + i * NANI_ROW_PITCH;
            int sel = (i == g_nani_diff_sel);
            draw_plate(NANI_ROW_X, y, NANI_ROW_W, NANI_ROW_H, sel);
            draw_head(NANI_ROW_X + 16, y + 6, 0.8f,
                      sel ? COL_ACCENT : COL_WHITE, "%s",
                      g_nani_diff_names[i]);
            draw_text_fit(NANI_ROW_X + 76, y + 13, 150, 0.42f,
                          COL_DIM_TEXT,
                          g_nani_sanma ? g_nani_sanma_descs[i]
                                       : g_nani_diff_descs[i]);
            if (g_nani_best_score[g_nani_sanma][i] > 0)
                draw_text(NANI_ROW_X + 236, y + 13, 0.44f,
                          COL_PLATE_TEAL, "%d点",
                          g_nani_best_score[g_nani_sanma][i]);
        }
        draw_plate(NANI_COLOR_X, NANI_COLOR_Y, NANI_COLOR_W, 40, 0);
        if (g_nani_sanma)
            draw_text_center(NANI_COLOR_X + NANI_COLOR_W / 2.0f,
                             NANI_COLOR_Y + 11, 0.5f, COL_WHITE,
                             "三麻・萬子1・9のみ");
        else if (g_nani_diff_sel == MJ_NANIKIRU_EASY)
            draw_text_center(NANI_COLOR_X + NANI_COLOR_W / 2.0f,
                             NANI_COLOR_Y + 11, 0.55f, COL_WHITE,
                             "通常34種");
        else
            draw_text_center(NANI_COLOR_X + NANI_COLOR_W / 2.0f,
                             NANI_COLOR_Y + 11, 0.55f, COL_WHITE,
                             "色: %s (左右)",
                             suit_name_jp((MjSuit)g_suit_sel));
        draw_plate(NANI_START_X, NANI_COLOR_Y, NANI_START_W, 40, 1);
        draw_head_center(NANI_START_X + NANI_START_W / 2.0f,
                         NANI_COLOR_Y + 7, 0.7f, COL_ACCENT, "始める");
        return;
    }
    if (g_nani_phase == NANI_RESULT) {
        draw_head_center(160, 40, 0.85f, COL_ACCENT, "お疲れさまでした");
        draw_text_center(160, 84, 0.55f, COL_WHITE,
                         "%s・%s・%d点",
                         g_nani_diff_names[g_nani_diff_sel],
                         nani_mode_label(), g_nani_score);
        draw_plate(16, 130, 140, 44, 1);
        draw_head_center(86, 139, 0.65f, COL_ACCENT, "もう一度");
        draw_plate(164, 130, 140, 44, 0);
        draw_head_center(234, 139, 0.65f, COL_WHITE, "難易度選択");
        draw_text_center(160, 196, 0.44f, COL_DIM_TEXT,
                         "A: もう一度 / B: 難易度選択");
        return;
    }
    if (g_nani_phase == NANI_QUESTION) {
        draw_head(16, 12, 0.65f, COL_ACCENT, "切る牌を選ぶ");
        draw_plate(NANI_HINT_X, NANI_HINT_Y, NANI_HINT_W, NANI_HINT_H,
                   g_nani_hint);
        draw_text_center(NANI_HINT_X + NANI_HINT_W / 2.0f,
                         NANI_HINT_Y + 9, 0.52f,
                         g_nani_hint ? COL_ACCENT : COL_WHITE, "ヒント");
        draw_plate(8, 54, 304, 92, 0);
        nani_wind_label(buf, sizeof(buf));
        draw_text(24, 60, 0.46f, COL_ACCENT, "%s", buf);
        if (g_nani_hint) {
            int order[MJ_NANIKIRU_TILES], n, x = 24, shown = 0;
            nani_shanten_label(sh, sizeof(sh), g_nani_q.best_shanten);
            snprintf(buf, sizeof(buf),
                     "ヒント: 切った後は%sまで進みます%s", sh,
                     g_nani_diff_sel == MJ_NANIKIRU_EASY
                         ? "" : " (得点は半分)");
            draw_text_fit(24, 80, 272, 0.5f, COL_WHITE, buf);
            draw_text(24, 102, 0.46f, COL_DIM_TEXT, "候補はこの牌です");
            n = mj_nanikiru_ranking(&g_nani_q, order);
            for (i = 0; i < n && shown < 6; i++) {
                int r = order[i];
                int is_candidate;
                if (g_nani_diff_sel == MJ_NANIKIRU_HARD)
                    is_candidate =
                        g_nani_q.shanten[r] <= g_nani_q.best_shanten + 1 &&
                        g_nani_q.score[r] + 25 >=
                            g_nani_q.score[g_nani_q.correct_rank];
                else
                    is_candidate =
                        g_nani_q.shanten[r] == g_nani_q.best_shanten &&
                        g_nani_q.ukeire_tiles[r] * 2 >=
                            g_nani_q.ukeire_tiles[g_nani_q.ukeire_best_rank];
                if (!is_candidate) continue;
                nani_draw_tile(x, 118, 20, r, 0, COL_WHITE, 0.0f);
                x += 30;
                shown++;
            }
        } else {
            draw_text(24, 84, 0.52f, COL_WHITE,
                      "牌をタップで選択、もう一度で解答");
            draw_text(24, 108, 0.48f, COL_DIM_TEXT, "%s",
                      g_nani_diff_sel == MJ_NANIKIRU_HARD
                          ? "ドラ・赤ドラと狙える役も考えてください"
                          : "受け入れの広い切りを選んでください");
            draw_text(24, 128, 0.44f, COL_DIM_TEXT,
                      "十字キー左右 + Aでも解答できます");
        }
        nani_draw_hand(0);
        return;
    }
    /* 解説・全ての切り */
    {
        int last = g_nani_q_index + 1 >= MJ_NANIKIRU_QUESTIONS;
        nani_tile_name(name, sizeof(name), g_nani_answer_rank);
        draw_text_center(160, 12, 0.55f, COL_WHITE,
                         "あなたの解答: %s切り", name);
        nani_wind_label(buf, sizeof(buf));
        draw_text_center(160, 36, 0.46f, COL_ACCENT, "%s", buf);
        if (g_nani_phase == NANI_EXPLAIN) {
            draw_plate(8, NANI_BTN_Y, 148, NANI_BTN_H, 0);
            draw_text_center(82, NANI_BTN_Y + 11, 0.5f, COL_WHITE,
                             "全ての切りを見る");
            draw_plate(164, NANI_BTN_Y, 148, NANI_BTN_H, 1);
            draw_head_center(238, NANI_BTN_Y + 8, 0.62f, COL_ACCENT,
                             last ? "結果を見る" : "次の問題");
        } else {
            draw_plate(86, NANI_BTN_Y, 148, NANI_BTN_H, 1);
            draw_head_center(160, NANI_BTN_Y + 8, 0.62f, COL_ACCENT,
                             "解説へ戻る");
        }
        nani_draw_hand(1);
    }
}

static void update_nanikiru(u32 down, int touch_down, int tx, int ty)
{
    int i;
    if (g_nani_phase == NANI_DIFF) {
        if (down & KEY_B) g_ui = UI_MODES;
        if (down & KEY_DUP)
            g_nani_diff_sel = (g_nani_diff_sel + 2) % 3;
        if (down & KEY_DDOWN)
            g_nani_diff_sel = (g_nani_diff_sel + 1) % 3;
        if (!g_nani_sanma && g_nani_diff_sel != MJ_NANIKIRU_EASY) {
            if (down & KEY_DLEFT)
                g_suit_sel = (g_suit_sel + 2) % 3;
            if (down & KEY_DRIGHT)
                g_suit_sel = (g_suit_sel + 1) % 3;
        }
        if (down & KEY_A) nani_start_set();
        if (touch_down) {
            if (tx >= BACK_X && tx < BACK_X + BACK_W &&
                ty >= BACK_Y && ty < BACK_Y + BACK_H) {
                g_ui = UI_MODES;
            } else if (tx >= NANI_START_X &&
                       tx < NANI_START_X + NANI_START_W &&
                       ty >= NANI_COLOR_Y && ty < NANI_COLOR_Y + 40) {
                nani_start_set();
            } else if (tx >= NANI_COLOR_X &&
                       tx < NANI_COLOR_X + NANI_COLOR_W &&
                       ty >= NANI_COLOR_Y && ty < NANI_COLOR_Y + 40) {
                if (!g_nani_sanma &&
                    g_nani_diff_sel != MJ_NANIKIRU_EASY)
                    g_suit_sel = (g_suit_sel + 1) % 3;
            } else if (tx >= NANI_ROW_X && tx < NANI_ROW_X + NANI_ROW_W) {
                for (i = 0; i < 3; i++) {
                    int y = NANI_ROW_Y0 + i * NANI_ROW_PITCH;
                    if (ty >= y && ty < y + NANI_ROW_H) {
                        if (g_nani_diff_sel == i) nani_start_set();
                        else g_nani_diff_sel = i;
                    }
                }
            }
        }
        return;
    }
    if (g_nani_phase == NANI_RESULT) {
        if (down & KEY_A) nani_start_set();
        if (down & KEY_B) g_nani_phase = NANI_DIFF;
        if (touch_down) {
            if (tx >= 16 && tx < 156 && ty >= 130 && ty < 174)
                nani_start_set();
            else if (tx >= 164 && tx < 304 && ty >= 130 && ty < 174)
                g_nani_phase = NANI_DIFF;
        }
        return;
    }
    if (g_nani_phase == NANI_QUESTION) {
        int list[14];
        nani_hand_list(list);
        if (down & KEY_B) g_nani_phase = NANI_DIFF;
        if (down & KEY_X) g_nani_hint = 1;
        if (down & KEY_DLEFT)
            g_nani_selected = (g_nani_selected + 13) % 14;
        if (down & KEY_DRIGHT)
            g_nani_selected = (g_nani_selected + 1) % 14;
        if (down & KEY_A) {
            if (g_nani_selected >= 0 && g_nani_selected < 14)
                nani_answer(list[g_nani_selected]);
        }
        if (touch_down) {
            if (tx >= NANI_HINT_X && tx < NANI_HINT_X + NANI_HINT_W &&
                ty >= NANI_HINT_Y && ty < NANI_HINT_Y + NANI_HINT_H) {
                g_nani_hint = 1;
            } else {
                for (i = 0; i < 14; i++) {
                    float x = hand_tile_x(i, 14, 1);
                    int y = HAND_Y - (i == g_nani_selected ? HAND_LIFT : 0);
                    if (tx >= x && tx < x + HAND_TILE_W &&
                        ty >= y && ty < y + HAND_TILE_H) {
                        if (g_nani_selected == i)
                            nani_answer(list[i]);
                        else
                            g_nani_selected = i;
                        break;
                    }
                }
            }
        }
        return;
    }
    if (g_nani_phase == NANI_EXPLAIN) {
        if (down & KEY_A) nani_next();
        if (down & KEY_X) g_nani_phase = NANI_ALL;
        if (down & KEY_B) g_nani_phase = NANI_DIFF;
        if (touch_down) {
            if (tx >= 8 && tx < 156 &&
                ty >= NANI_BTN_Y && ty < NANI_BTN_Y + NANI_BTN_H)
                g_nani_phase = NANI_ALL;
            else if (tx >= 164 && tx < 312 &&
                     ty >= NANI_BTN_Y && ty < NANI_BTN_Y + NANI_BTN_H)
                nani_next();
        }
        return;
    }
    /* NANI_ALL */
    if (down & (KEY_A | KEY_B | KEY_X)) g_nani_phase = NANI_EXPLAIN;
    if (touch_down && tx >= 86 && tx < 234 &&
        ty >= NANI_BTN_Y && ty < NANI_BTN_Y + NANI_BTN_H)
        g_nani_phase = NANI_EXPLAIN;
}


/* ---------- 待ち牌あて (1人モード) ---------- */
/*
 * 手牌タイプ (四麻/三麻)・難易度選択 -> 出題 (全10問) -> 解説
 * -> 結果。問題は core/machiate.c が生成方式で大量に作る。
 * 下画面で手牌・副露・待ちパレットを完結させ、上画面は状況表示
 * (副露は手牌の右に底辺揃え、ポンは真ん中・チーは左端横向き)。
 * 選択は✔+光り、牌画像に枠は足さない。判定は画像矩形。
 */
static const char *const g_machi_type_names[2] = { "四麻", "三麻" };
static const char *const g_machi_diff_descs[3] = {
    "待ち1〜2種・門前",
    "待ち3〜4種・門前",
    "待ち5種以上・特殊形"
};
static const char *const g_machi_diff_long1[3] = {
    "待ちは1〜2種で、門前の手牌です。",
    "待ちは3〜4種で、門前の手牌です。",
    "待ち5種以上、または清一色・七対子・"
};
static const char *const g_machi_diff_long2[3] = {
    "ヒント (待ちの種類数) は減点なしです。",
    "ヒントを使うと得点は半分です。",
    "国士無双などの特殊形です。副露ありも出ます。"
};

static int machi_selected_kinds(void)
{
    int t, n = 0;
    for (t = 0; t < MJ_TILES34; t++)
        if (g_machi_answer_mask & (1ULL << t)) n++;
    return n;
}

static int machi_recent_contains(const MjMachiateQuestion *q)
{
    int i;
    for (i = 0; i < g_machi_recent_n; i++) {
        const MachiSignature *sig = &g_machi_recent[i];
        if (sig->type == q->type && sig->kita_count == q->kita_count &&
            sig->meld_count == q->meld_count &&
            memcmp(sig->counts, q->counts, sizeof(sig->counts)) == 0 &&
            memcmp(sig->melds, q->melds,
                   sizeof(MjMachiateMeld) * MJ_MACHIATE_MAX_MELDS) == 0)
            return 1;
    }
    return 0;
}

static void machi_new_question(void)
{
    int tries;
    if (!g_machi_rng_ready) {
        mj_machiate_rng_seed(&g_machi_rng, next_seed());
        g_machi_rng_ready = 1;
    }
    for (tries = 0; tries < 30; tries++) {
        if (!mj_machiate_generate(&g_machi_rng, g_machi_diff_sel,
                                  g_machi_type_sel, &g_machi_q))
            break;
        if (!machi_recent_contains(&g_machi_q)) break;
    }
    {
        MachiSignature *sig = &g_machi_recent[g_machi_recent_pos];
        memcpy(sig->counts, g_machi_q.counts, sizeof(sig->counts));
        memcpy(sig->melds, g_machi_q.melds, sizeof(sig->melds));
        sig->meld_count = g_machi_q.meld_count;
        sig->type = g_machi_q.type;
        sig->kita_count = g_machi_q.kita_count;
        g_machi_recent_pos = (g_machi_recent_pos + 1) % 40;
        if (g_machi_recent_n < 40) g_machi_recent_n++;
    }
    g_machi_answer_mask = 0;
    g_machi_hint = 0;
    g_machi_cursor_row = 0;
    g_machi_cursor_col = 0;
}

static void enter_machiate(void)
{
    g_machi_phase = MACHI_SELECT;
    g_ui = UI_MACHIATE;
}

static void machi_start_set(void)
{
    g_machi_q_index = 0;
    g_machi_score = 0;
    g_machi_correct_n = g_machi_close_n = g_machi_wrong_n = 0;
    g_machi_new_record = 0;
    settings_save();    /* 手牌タイプ・難易度の前回選択を保存 */
    machi_new_question();
    g_machi_phase = MACHI_QUESTION;
}

static void machi_answer(void)
{
    MjMachiateGrade grade;
    int points, miss, extra;
    mj_machiate_judge(&g_machi_q, g_machi_answer_mask, g_machi_hint,
                      &grade, &points, &miss, &extra);
    g_machi_grade = grade;
    g_machi_points = points;
    g_machi_miss = miss;
    g_machi_extra = extra;
    g_machi_score += points;
    if (grade == MJ_MACHIATE_CORRECT) g_machi_correct_n++;
    else if (grade == MJ_MACHIATE_CLOSE) g_machi_close_n++;
    else g_machi_wrong_n++;
    play_practice_grade_se(grade);
    g_machi_phase = MACHI_EXPLAIN;
}

static void machi_next(void)
{
    if (g_machi_q_index + 1 >= MJ_MACHIATE_QUESTIONS) {
        int t = g_machi_type_sel, d = g_machi_diff_sel;
        g_machi_new_record = 0;
        if (g_machi_score > g_machi_best_score[t][d]) {
            g_machi_best_score[t][d] = g_machi_score;
            g_machi_new_record = 1;
        }
        if (g_machi_correct_n > g_machi_best_correct[t][d])
            g_machi_best_correct[t][d] = g_machi_correct_n;
        settings_save();
        gacha_gain(150, "待ち牌あて10問完了");
        g_machi_phase = MACHI_RESULT;
    } else {
        g_machi_q_index++;
        machi_new_question();
        g_machi_phase = MACHI_QUESTION;
    }
}

/* 回転付きで34種の牌を描く (副露の横向き用。画像そのまま) */
static void machi_draw_tile_rot(float x, float y, float w, int tile,
                                int face_up, float angle)
{
    float h = w * TILE_IMG_H / TILE_IMG_W;
    if (!g_tiles) {
        draw_sim_tile(x, y, w, tile, 0, 0, 0, face_up);
        return;
    }
    {
        int idx = sim_tile_sprite_index(tile, 0, face_up);
        C2D_Image img = C2D_SpriteSheetGetImage(g_tiles, idx);
        C2D_ImageTint tint;
        float scale = w / TILE_IMG_W;
        C2D_PlainImageTint(&tint, COL_WHITE, 0.0f);
        C2D_DrawImageAtRotated(img, x + w / 2.0f, y + h / 2.0f, 0.5f,
                               angle, &tint, scale, scale);
    }
}

/* 手牌+副露を下画面幅に収めて描く。副露は手牌の右に底辺揃えで、
 * 横向き牌の位置は既存の補正 (mj_sideways_tile_origin) を使う。
 * 戻り値は牌幅。 */
static float machi_draw_hand(float y, float max_w, float max_tile_w)
{
    int list[13], n = 0, t, k, i, j;
    float coeff, const_px = 0, w, x;
    for (t = 0; t < MJ_TILES34; t++)
        for (k = 0; k < g_machi_q.counts[t] && n < 13; k++)
            list[n++] = t;
    coeff = (float)n;
    for (i = 0; i < g_machi_q.meld_count; i++) {
        int kind = g_machi_q.melds[i].kind;
        if (kind == MJ_MACHIATE_MELD_KAN_CLOSED) coeff += 4.0f;
        else if (kind == MJ_MACHIATE_MELD_KAN_OPEN) coeff += 3.0f + 4.0f / 3.0f;
        else coeff += 2.0f + 4.0f / 3.0f;
        const_px += 8.0f;   /* 副露ごとの隙間+牌間 */
    }
    if (coeff < 1.0f) coeff = 1.0f;
    w = (max_w - const_px) / coeff;
    if (w > max_tile_w) w = max_tile_w;
    x = (320.0f - (coeff * w + const_px)) / 2.0f;
    if (x < 2.0f) x = 2.0f;
    for (i = 0; i < n; i++) {
        nani_draw_tile(x, y, w, list[i], 0, COL_WHITE, 0.0f);
        x += w;
    }
    for (i = 0; i < g_machi_q.meld_count; i++) {
        const MjMachiateMeld *m = &g_machi_q.melds[i];
        int tiles[4];
        int cnt = mj_machiate_meld_tiles(m, tiles);
        float h = w * TILE_IMG_H / TILE_IMG_W;
        x += 6.0f;
        for (j = 0; j < cnt; j++) {
            int face = !(m->kind == MJ_MACHIATE_MELD_KAN_CLOSED &&
                         (j == 0 || j == cnt - 1));
            if (j == m->sideways_pos) {
                float ox, oy;
                mj_sideways_tile_origin(x, y, w, &ox, &oy);
                machi_draw_tile_rot(ox, oy, w, tiles[j], face,
                                    1.5707963f);
                x += h + 1.0f;
            } else {
                machi_draw_tile_rot(x, y, w, tiles[j], face, 0.0f);
                x += w + 1.0f;
            }
        }
    }
    return w;
}

/* ✔マーク (図形描画。フォントに無い字のため) */
static void machi_draw_check(float x, float y, float s, u32 col)
{
    C2D_DrawLine(x, y + s * 0.55f, col, x + s * 0.38f, y + s * 0.9f,
                 col, 2.5f, 0.6f);
    C2D_DrawLine(x + s * 0.38f, y + s * 0.9f, col, x + s, y,
                 col, 2.5f, 0.6f);
}

/* ✖マーク (図形描画) */
static void machi_draw_cross(float x, float y, float s, u32 col)
{
    C2D_DrawLine(x, y, col, x + s, y + s, col, 2.5f, 0.6f);
    C2D_DrawLine(x, y + s, col, x + s, y, col, 2.5f, 0.6f);
}

static void machi_draw_progress(float cx, float y)
{
    int i;
    for (i = 0; i < MJ_MACHIATE_QUESTIONS; i++) {
        u32 col = COL_FAINT;
        if (g_machi_phase == MACHI_RESULT ||
            i < g_machi_q_index ||
            (i == g_machi_q_index && g_machi_phase == MACHI_EXPLAIN))
            col = COL_PLATE_TEAL;
        else if (i == g_machi_q_index)
            col = COL_ACCENT;
        C2D_DrawCircleSolid(cx + (i - 4.5f) * 18.0f, y, 0.5f, 4.0f, col);
    }
}

/* パレット配置 (描画とタッチ判定で共有する) */
#define MACHI_PAL_X0 55.0f
#define MACHI_PAL_Y0 74.0f
#define MACHI_PAL_TILE_W 21.0f
#define MACHI_PAL_PITCH_X 23.5f
#define MACHI_PAL_PITCH_Y 30.0f
#define MACHI_HINT_X 248
#define MACHI_HINT_Y 4
#define MACHI_HINT_W 64
#define MACHI_HINT_H 24
#define MACHI_ANSWER_X 196
#define MACHI_ANSWER_Y 198
#define MACHI_ANSWER_W 116
#define MACHI_ANSWER_H 36

static int machi_palette_tile(int row, int col)
{
    if (row < 0 || row > 3 || col < 0 || col > 8) return -1;
    if (row == 3 && col > 6) return -1;
    return row * 9 + col;
}

static void draw_machiate_top(void)
{
    char buf[128];
    draw_background(400);
    if (g_machi_phase == MACHI_SELECT) {
        int t = g_machi_type_sel, d = g_machi_diff_sel;
        draw_head_center(200, 24, 1.1f, COL_ACCENT, "待ち牌あて");
        draw_text_center(200, 74, 0.55f, COL_WHITE, "全10問・1000点満点");
        draw_plate(40, 104, 320, 76, 0);
        draw_head_center(200, 112, 0.7f, COL_ACCENT, "%s・%s",
                         g_machi_type_names[t], g_nani_diff_names[d]);
        draw_text_center_fit(200, 142, 300, 0.5f, COL_WHITE,
                             g_machi_diff_long1[d]);
        draw_text_center_fit(200, 160, 300, 0.5f, COL_WHITE,
                             g_machi_diff_long2[d]);
        if (g_machi_best_score[t][d] > 0)
            draw_text_center(200, 196, 0.55f, COL_PLATE_TEAL,
                             "最高記録: %d点 (完全一致%d問)",
                             g_machi_best_score[t][d],
                             g_machi_best_correct[t][d]);
        else
            draw_text_center(200, 196, 0.55f, COL_DIM_TEXT,
                             "最高記録: まだありません");
        return;
    }
    if (g_machi_phase == MACHI_RESULT) {
        draw_head_center(200, 30, 1.1f, COL_ACCENT, "結果");
        snprintf(buf, sizeof(buf), "%d点", g_machi_score);
        draw_head_center(200, 82, 1.5f, COL_WHITE, "%s", buf);
        draw_text_center(200, 140, 0.6f, COL_WHITE,
                         "完全一致%d問・惜しい%d問・不正解%d問",
                         g_machi_correct_n, g_machi_close_n,
                         g_machi_wrong_n);
        if (g_machi_new_record)
            draw_head_center(200, 172, 0.75f, COL_ACCENT,
                             "最高記録を更新しました");
        else
            draw_text_center(200, 176, 0.55f, COL_DIM_TEXT,
                             "最高記録: %d点 (完全一致%d問)",
                             g_machi_best_score[g_machi_type_sel]
                                               [g_machi_diff_sel],
                             g_machi_best_correct[g_machi_type_sel]
                                                 [g_machi_diff_sel]);
        machi_draw_progress(200, 218);
        return;
    }
    if (g_machi_phase == MACHI_QUESTION) {
        draw_head_center(200, 14, 0.85f, COL_ACCENT, "待ち牌あて");
        draw_text_center(200, 52, 0.55f, COL_WHITE,
                         "第%d問 / 全%d問・%s・%s・スコア %d点",
                         g_machi_q_index + 1, MJ_MACHIATE_QUESTIONS,
                         g_machi_type_names[g_machi_type_sel],
                         g_nani_diff_names[g_machi_diff_sel],
                         g_machi_score);
        draw_plate(40, 84, 320, 84, 0);
        if (g_machi_q.type == MJ_MACHIATE_SANMA)
            draw_text_center(200, 98, 0.55f, COL_WHITE,
                             "三麻・萬子1・9のみ・抜きドラ 北%d枚",
                             g_machi_q.kita_count);
        else if (g_machi_q.meld_count > 0)
            draw_text_center(200, 98, 0.55f, COL_WHITE,
                             "四麻・副露%d組", g_machi_q.meld_count);
        else
            draw_text_center(200, 98, 0.55f, COL_WHITE, "四麻・門前");
        if (g_machi_hint)
            draw_text_center(200, 126, 0.55f, COL_ACCENT,
                             "ヒント: 待ちは%d種です%s",
                             g_machi_q.wait_kinds,
                             g_machi_diff_sel == MJ_MACHIATE_EASY
                                 ? " (減点なし)" : " (得点は半分)");
        else
            draw_text_center(200, 126, 0.5f, COL_DIM_TEXT,
                             "待ち牌を全て選んでください");
        draw_text_center(200, 182, 0.5f, COL_DIM_TEXT,
                         "完全一致%d・惜しい%d・不正解%d",
                         g_machi_correct_n, g_machi_close_n,
                         g_machi_wrong_n);
        machi_draw_progress(200, 216);
        return;
    }
    /* 解説 */
    {
        const char *grade_text =
            g_machi_grade == MJ_MACHIATE_CORRECT ? "完全一致" :
            g_machi_grade == MJ_MACHIATE_CLOSE ? "惜しい" : "不正解";
        u32 grade_col =
            g_machi_grade == MJ_MACHIATE_CORRECT ? COL_PLATE_TEAL :
            g_machi_grade == MJ_MACHIATE_CLOSE ? COL_ACCENT : COL_BTN_RON;
        float y;
        int t, x;
        draw_head(24, 10, 0.85f, grade_col, "%s", grade_text);
        draw_text(190, 18, 0.6f, COL_WHITE, "+%d点", g_machi_points);
        if (g_machi_miss > 0 || g_machi_extra > 0)
            draw_text(260, 18, 0.5f, COL_DIM_TEXT,
                      "見落とし%d種・余分%d種",
                      g_machi_miss, g_machi_extra);
        /* 正解の待ち (残り枚数付き、見落としは赤枠) */
        draw_text(24, 46, 0.55f, COL_WHITE, "正解の待ち");
        draw_text(300, 46, 0.55f, COL_ACCENT, "%d種%d枚",
                  g_machi_q.wait_kinds, g_machi_q.wait_tiles);
        y = 70;
        {
            int kinds = g_machi_q.wait_kinds;
            float tw = kinds <= 9 ? 24.0f : kinds <= 12 ? 20.0f : 16.0f;
            float pitch = kinds > 0 ? 352.0f / kinds : 38.0f;
            if (pitch > 38.0f) pitch = 38.0f;
            x = 24;
            for (t = 0; t < MJ_TILES34; t++) {
                int missed;
                if (!(g_machi_q.wait_mask & (1ULL << t))) continue;
                missed = !(g_machi_answer_mask & (1ULL << t));
                nani_draw_tile(x, y, tw, t, 0, COL_WHITE, 0.0f);
                if (missed) {
                    float th = tw * TILE_IMG_H / TILE_IMG_W;
                    C2D_DrawRectSolid(x - 2, y - 2, 0.6f, tw + 4, 2,
                                      COL_BTN_RON);
                    C2D_DrawRectSolid(x - 2, y + th, 0.6f, tw + 4, 2,
                                      COL_BTN_RON);
                    C2D_DrawRectSolid(x - 2, y - 2, 0.6f, 2, th + 4,
                                      COL_BTN_RON);
                    C2D_DrawRectSolid(x + tw, y - 2, 0.6f, 2, th + 4,
                                      COL_BTN_RON);
                }
                draw_text_center(x + tw / 2.0f, y + tw * 4.0f / 3.0f + 2,
                                 0.42f,
                                 missed ? COL_BTN_RON : COL_DIM_TEXT,
                                 "残%d", g_machi_q.remaining[t]);
                x += (int)pitch;
            }
        }
        y += 56;
        if (g_machi_miss > 0)
            draw_text(24, y, 0.46f, COL_BTN_RON, "赤枠は見落としです");
        y += 22;
        /* 余分に選んだ牌 */
        if (g_machi_extra > 0) {
            draw_text(24, y, 0.55f, COL_WHITE, "余分に選んだ牌");
            x = 170;
            for (t = 0; t < MJ_TILES34; t++) {
                if (!(g_machi_answer_mask & (1ULL << t))) continue;
                if (g_machi_q.wait_mask & (1ULL << t)) continue;
                nani_draw_tile(x, y - 4, 20, t, 0,
                               C2D_Color32(0x30, 0x30, 0x30, 0xFF), 0.45f);
                machi_draw_cross(x + 5, y + 3, 10, COL_BTN_RON);
                x += 26;
            }
            y += 34;
        }
        /* 自分の解答 */
        draw_text(24, y, 0.55f, COL_WHITE, "あなたの解答");
        if (machi_selected_kinds() == 0) {
            draw_text(170, y, 0.55f, COL_DIM_TEXT, "なし");
        } else {
            x = 170;
            for (t = 0; t < MJ_TILES34; t++) {
                if (!(g_machi_answer_mask & (1ULL << t))) continue;
                nani_draw_tile(x, y - 4, 20, t, 0, COL_WHITE, 0.0f);
                x += 26;
                if (x > 370) break;
            }
        }
    }
}

static void draw_machiate_bottom(void)
{
    int i, row, col;
    draw_background(320);
    if (g_machi_phase == MACHI_SELECT) {
        draw_back_button();
        draw_head_center(160, 6, 0.65f, COL_ACCENT, "待ち牌あて");
        for (i = 0; i < 3; i++) {
            float y = NANI_ROW_Y0 + i * NANI_ROW_PITCH;
            int sel = (i == g_machi_diff_sel);
            draw_plate(NANI_ROW_X, y, NANI_ROW_W, NANI_ROW_H, sel);
            draw_head(NANI_ROW_X + 16, y + 6, 0.8f,
                      sel ? COL_ACCENT : COL_WHITE, "%s",
                      g_nani_diff_names[i]);
            draw_text_fit(NANI_ROW_X + 76, y + 13, 150, 0.42f,
                          COL_DIM_TEXT, g_machi_diff_descs[i]);
            if (g_machi_best_score[g_machi_type_sel][i] > 0)
                draw_text(NANI_ROW_X + 236, y + 13, 0.44f,
                          COL_PLATE_TEAL, "%d点",
                          g_machi_best_score[g_machi_type_sel][i]);
        }
        draw_plate(NANI_COLOR_X, NANI_COLOR_Y, NANI_COLOR_W, 40, 0);
        draw_text_center(NANI_COLOR_X + NANI_COLOR_W / 2.0f,
                         NANI_COLOR_Y + 11, 0.55f, COL_WHITE,
                         "手牌: %s (左右)",
                         g_machi_type_names[g_machi_type_sel]);
        draw_plate(NANI_START_X, NANI_COLOR_Y, NANI_START_W, 40, 1);
        draw_head_center(NANI_START_X + NANI_START_W / 2.0f,
                         NANI_COLOR_Y + 7, 0.7f, COL_ACCENT, "始める");
        return;
    }
    if (g_machi_phase == MACHI_RESULT) {
        draw_head_center(160, 40, 0.85f, COL_ACCENT, "お疲れさまでした");
        draw_text_center(160, 84, 0.55f, COL_WHITE, "%s・%s・%d点",
                         g_machi_type_names[g_machi_type_sel],
                         g_nani_diff_names[g_machi_diff_sel],
                         g_machi_score);
        draw_plate(16, 130, 140, 44, 1);
        draw_head_center(86, 139, 0.65f, COL_ACCENT, "もう一度");
        draw_plate(164, 130, 140, 44, 0);
        draw_head_center(234, 139, 0.65f, COL_WHITE, "選択画面");
        draw_text_center(160, 196, 0.44f, COL_DIM_TEXT,
                         "A: もう一度 / B: 選択画面");
        return;
    }
    if (g_machi_phase == MACHI_QUESTION) {
        static const char *const row_labels[4] = { "萬", "筒", "索", "字" };
        draw_head(12, 4, 0.6f, COL_ACCENT, "待ち牌を選ぶ");
        draw_plate(MACHI_HINT_X, MACHI_HINT_Y, MACHI_HINT_W,
                   MACHI_HINT_H, g_machi_hint);
        draw_text_center(MACHI_HINT_X + MACHI_HINT_W / 2.0f,
                         MACHI_HINT_Y + 4, 0.46f,
                         g_machi_hint ? COL_ACCENT : COL_WHITE, "ヒント");
        if (g_machi_q.type == MJ_MACHIATE_SANMA)
            draw_text(150, 8, 0.44f, COL_DIM_TEXT, "抜き北%d枚",
                      g_machi_q.kita_count);
        machi_draw_hand(34, 312, 20);
        for (row = 0; row < 4; row++) {
            float y = MACHI_PAL_Y0 + row * MACHI_PAL_PITCH_Y;
            draw_text_center(36, y + 5, 0.5f, COL_DIM_TEXT, "%s",
                             row_labels[row]);
            for (col = 0; col < 9; col++) {
                int tile = machi_palette_tile(row, col);
                float x = MACHI_PAL_X0 + col * MACHI_PAL_PITCH_X;
                int allowed, selected;
                if (tile < 0) continue;
                allowed = mj_machiate_tile_allowed(g_machi_q.type, tile);
                selected = (g_machi_answer_mask & (1ULL << tile)) != 0;
                if (!allowed) {
                    nani_draw_tile(x, y, MACHI_PAL_TILE_W, tile, 0,
                                   C2D_Color32(0x30, 0x30, 0x30, 0xFF),
                                   0.72f);
                    machi_draw_cross(x + 5, y + 8, 11, COL_BTN_RON);
                } else if (selected) {
                    nani_draw_tile(x, y, MACHI_PAL_TILE_W, tile, 0,
                                   COL_PLATE_TEAL, 0.45f);
                    machi_draw_check(x + MACHI_PAL_TILE_W - 13, y + 1,
                                     12, COL_PLATE_TEAL);
                } else {
                    nani_draw_tile(x, y, MACHI_PAL_TILE_W, tile, 0,
                                   COL_WHITE, 0.0f);
                }
                if (row == g_machi_cursor_row &&
                    col == g_machi_cursor_col) {
                    C2D_DrawTriangle(x + MACHI_PAL_TILE_W / 2.0f, y - 3,
                                     COL_ACCENT, x + 4, y - 11, COL_ACCENT,
                                     x + MACHI_PAL_TILE_W - 4, y - 11,
                                     COL_ACCENT, 0.5f);
                }
            }
        }
        draw_text(12, MACHI_ANSWER_Y + 8, 0.52f, COL_WHITE,
                  "選択中 %d種", machi_selected_kinds());
        if (g_machi_hint)
            draw_text(12, MACHI_ANSWER_Y + 26, 0.4f, COL_DIM_TEXT,
                      "待ちは%d種", g_machi_q.wait_kinds);
        draw_plate(MACHI_ANSWER_X, MACHI_ANSWER_Y, MACHI_ANSWER_W,
                   MACHI_ANSWER_H, 1);
        draw_head_center(MACHI_ANSWER_X + MACHI_ANSWER_W / 2.0f,
                         MACHI_ANSWER_Y + 7, 0.65f, COL_ACCENT,
                         "解答する");
        return;
    }
    /* 解説 */
    {
        int last = g_machi_q_index + 1 >= MJ_MACHIATE_QUESTIONS;
        draw_text_center(160, 12, 0.55f, COL_WHITE,
                         "あなたの解答: %d種 (正解は%d種)",
                         machi_selected_kinds(), g_machi_q.wait_kinds);
        machi_draw_hand(40, 312, 22);
        if (g_machi_q.type == MJ_MACHIATE_SANMA)
            draw_text_center(160, 82, 0.46f, COL_DIM_TEXT,
                             "三麻・抜きドラ 北%d枚", g_machi_q.kita_count);
        draw_plate(86, NANI_BTN_Y, 148, NANI_BTN_H, 1);
        draw_head_center(160, NANI_BTN_Y + 8, 0.62f, COL_ACCENT,
                         last ? "結果を見る" : "次の問題");
        machi_draw_progress(160, 216);
    }
}

static void machi_toggle_tile(int tile)
{
    if (tile < 0 || tile >= MJ_TILES34) return;
    if (!mj_machiate_tile_allowed(g_machi_q.type, tile)) return;
    g_machi_answer_mask ^= 1ULL << tile;
}

static void update_machiate(u32 down, int touch_down, int tx, int ty)
{
    int i, row, col;
    if (g_machi_phase == MACHI_SELECT) {
        if (down & KEY_B) g_ui = UI_MODES;
        if (down & KEY_DUP)
            g_machi_diff_sel = (g_machi_diff_sel + 2) % 3;
        if (down & KEY_DDOWN)
            g_machi_diff_sel = (g_machi_diff_sel + 1) % 3;
        if (down & (KEY_DLEFT | KEY_DRIGHT))
            g_machi_type_sel ^= 1;
        if (down & KEY_A) machi_start_set();
        if (touch_down) {
            if (tx >= BACK_X && tx < BACK_X + BACK_W &&
                ty >= BACK_Y && ty < BACK_Y + BACK_H) {
                g_ui = UI_MODES;
            } else if (tx >= NANI_START_X &&
                       tx < NANI_START_X + NANI_START_W &&
                       ty >= NANI_COLOR_Y && ty < NANI_COLOR_Y + 40) {
                machi_start_set();
            } else if (tx >= NANI_COLOR_X &&
                       tx < NANI_COLOR_X + NANI_COLOR_W &&
                       ty >= NANI_COLOR_Y && ty < NANI_COLOR_Y + 40) {
                g_machi_type_sel ^= 1;
            } else if (tx >= NANI_ROW_X && tx < NANI_ROW_X + NANI_ROW_W) {
                for (i = 0; i < 3; i++) {
                    int y = NANI_ROW_Y0 + i * NANI_ROW_PITCH;
                    if (ty >= y && ty < y + NANI_ROW_H) {
                        if (g_machi_diff_sel == i) machi_start_set();
                        else g_machi_diff_sel = i;
                    }
                }
            }
        }
        return;
    }
    if (g_machi_phase == MACHI_RESULT) {
        if (down & KEY_A) machi_start_set();
        if (down & KEY_B) g_machi_phase = MACHI_SELECT;
        if (touch_down) {
            if (tx >= 16 && tx < 156 && ty >= 130 && ty < 174)
                machi_start_set();
            else if (tx >= 164 && tx < 304 && ty >= 130 && ty < 174)
                g_machi_phase = MACHI_SELECT;
        }
        return;
    }
    if (g_machi_phase == MACHI_QUESTION) {
        if (down & KEY_B) g_machi_phase = MACHI_SELECT;
        if (down & KEY_X) g_machi_hint = 1;
        if (down & KEY_DUP)
            g_machi_cursor_row = (g_machi_cursor_row + 3) % 4;
        if (down & KEY_DDOWN)
            g_machi_cursor_row = (g_machi_cursor_row + 1) % 4;
        if (down & KEY_DLEFT)
            g_machi_cursor_col = (g_machi_cursor_col + 8) % 9;
        if (down & KEY_DRIGHT)
            g_machi_cursor_col = (g_machi_cursor_col + 1) % 9;
        if (g_machi_cursor_row == 3 && g_machi_cursor_col > 6)
            g_machi_cursor_col = 6;
        if (down & KEY_A)
            machi_toggle_tile(machi_palette_tile(g_machi_cursor_row,
                                                 g_machi_cursor_col));
        if (down & KEY_START) machi_answer();
        if (touch_down) {
            if (tx >= MACHI_HINT_X && tx < MACHI_HINT_X + MACHI_HINT_W &&
                ty >= MACHI_HINT_Y && ty < MACHI_HINT_Y + MACHI_HINT_H) {
                g_machi_hint = 1;
            } else if (tx >= MACHI_ANSWER_X &&
                       tx < MACHI_ANSWER_X + MACHI_ANSWER_W &&
                       ty >= MACHI_ANSWER_Y &&
                       ty < MACHI_ANSWER_Y + MACHI_ANSWER_H) {
                machi_answer();
            } else {
                for (row = 0; row < 4; row++) {
                    for (col = 0; col < 9; col++) {
                        int tile = machi_palette_tile(row, col);
                        float x = MACHI_PAL_X0 + col * MACHI_PAL_PITCH_X;
                        float y = MACHI_PAL_Y0 + row * MACHI_PAL_PITCH_Y;
                        float h = MACHI_PAL_TILE_W * TILE_IMG_H /
                                  TILE_IMG_W;
                        if (tile < 0) continue;
                        if (tx >= x && tx < x + MACHI_PAL_TILE_W &&
                            ty >= y && ty < y + h) {
                            g_machi_cursor_row = row;
                            g_machi_cursor_col = col;
                            machi_toggle_tile(tile);
                        }
                    }
                }
            }
        }
        return;
    }
    /* 解説 */
    if (down & KEY_A) machi_next();
    if (down & KEY_B) g_machi_phase = MACHI_SELECT;
    if (touch_down && tx >= 86 && tx < 234 &&
        ty >= NANI_BTN_Y && ty < NANI_BTN_Y + NANI_BTN_H)
        machi_next();
}


/* ---------- 点数申告・危険牌あて・役あて (1人モード) ---------- */
/*
 * 難易度選択 -> 出題 (全10問) -> 解説 -> 結果。問題は core/solo.c。
 * 操作は候補タップで選択、もう一度で解答 (役あてはチップ切替+解答ボタン)。
 */
static const char *const g_solo_names[3] = {
    "点数申告", "危険牌あて", "役あて"
};
static const char *const g_solo_diff_descs[3][3] = {
    { "翻数を当てる", "点数を当てる", "符と翻を当てる" },
    { "現物入り", "筋・壁を読む", "字牌の見え枚数まで" },
    { "役3つまで", "役5つまで", "ローカル役も混ざる" }
};
static const char *const g_solo_reason_names[6] = {
    "現物", "字牌", "筋", "壁", "端牌", "無筋"
};

static void enter_solo(int kind)
{
    if (kind < 0) kind = 0;
    if (kind > 2) kind = 2;
    g_solo_kind = kind;
    g_solo_phase = SOLO_DIFF;
    g_ui = UI_SOLO;
}

static void solo_new_question(void)
{
    int diff = g_solo_diff_sel[g_solo_kind];
    if (!g_solo_rng_ready) {
        mj_solo_rng_seed(&g_solo_rng, next_seed());
        g_solo_rng_ready = 1;
    }
    if (g_solo_kind == MJ_SOLO_SCORE)
        mj_solo_score_generate(&g_solo_rng, diff, &g_solo_score_q);
    else if (g_solo_kind == MJ_SOLO_DANGER)
        mj_solo_danger_generate(&g_solo_rng, diff, &g_solo_danger_q);
    else
        mj_solo_yaku_generate(&g_solo_rng, diff, &g_solo_yaku_q);
    g_solo_selected = 0;
    g_solo_answer_mask = 0;
    g_solo_hint = 0;
}

static void solo_start_set(void)
{
    g_solo_q_index = 0;
    g_solo_score = 0;
    g_solo_correct_n = g_solo_close_n = g_solo_wrong_n = 0;
    g_solo_new_record = 0;
    settings_save();
    solo_new_question();
    g_solo_phase = SOLO_QUESTION;
}

static void solo_answer(void)
{
    MjSoloGrade grade;
    int points;
    if (g_solo_kind == MJ_SOLO_SCORE)
        mj_solo_score_judge(&g_solo_score_q, g_solo_selected,
                            g_solo_hint, &grade, &points);
    else if (g_solo_kind == MJ_SOLO_DANGER)
        mj_solo_danger_judge(&g_solo_danger_q, g_solo_selected,
                             g_solo_hint, &grade, &points);
    else
        mj_solo_yaku_judge(&g_solo_yaku_q, g_solo_answer_mask,
                           g_solo_hint, &grade, &points);
    g_solo_grade = grade;
    g_solo_points = points;
    g_solo_score += points;
    if (grade == MJ_SOLO_CORRECT) g_solo_correct_n++;
    else if (grade == MJ_SOLO_CLOSE) g_solo_close_n++;
    else g_solo_wrong_n++;
    play_practice_grade_se(grade);
    g_solo_phase = SOLO_EXPLAIN;
}

static void solo_next(void)
{
    if (g_solo_q_index + 1 >= MJ_SOLO_QUESTIONS) {
        int d = g_solo_diff_sel[g_solo_kind];
        g_solo_new_record = 0;
        if (g_solo_score > g_solo_best_score[g_solo_kind][d]) {
            g_solo_best_score[g_solo_kind][d] = g_solo_score;
            g_solo_new_record = 1;
        }
        if (g_solo_correct_n > g_solo_best_correct[g_solo_kind][d])
            g_solo_best_correct[g_solo_kind][d] = g_solo_correct_n;
        settings_save();
        gacha_gain(150, "1人練習10問完了");
        g_solo_phase = SOLO_RESULT;
    } else {
        g_solo_q_index++;
        solo_new_question();
        g_solo_phase = SOLO_QUESTION;
    }
}

static const MjSoloWinQuestion *solo_win(void)
{
    return g_solo_kind == MJ_SOLO_YAKU ? &g_solo_yaku_q.win
                                       : &g_solo_score_q.win;
}

/* 和了形を上画面に描く (門前+和了牌を分離、副露は右に底辺揃え) */
static void solo_draw_win_hand(float y)
{
    const MjSoloWinQuestion *q = solo_win();
    int list[14], n = 0, i, t, k;
    float w = 21.0f, x;
    for (t = 0; t < SIM_TILE_TYPES; t++)
        for (k = 0; k < q->counts[t] && n < 13; k++)
            list[n++] = t;
    x = (400.0f - (n + 1) * (w + 1.0f) -
         q->meld_count * 3 * (w * 0.82f + 1.0f) - 14.0f) / 2.0f;
    if (x < 8.0f) x = 8.0f;
    for (i = 0; i < n; i++) {
        int red = q->aka_count > 0 &&
                  (list[i] == 4 || list[i] == 13 || list[i] == 22) &&
                  (i == 0 || list[i - 1] != list[i]);
        nani_draw_tile(x, y, w, list[i], red, COL_WHITE, 0.0f);
        x += w + 1.0f;
    }
    x += 8.0f;
    {
        int red = q->aka_count > 0 &&
                  (q->win_tile == 4 || q->win_tile == 13 ||
                   q->win_tile == 22);
        nani_draw_tile(x, y - 6, w, q->win_tile, red,
                       COL_ACCENT, 0.25f);
        draw_text_center(x + w / 2.0f, y + 30, 0.4f, COL_ACCENT,
                         q->is_tsumo ? "ツモ" : "ロン");
        x += w + 6.0f;
    }
    for (i = 0; i < q->meld_count; i++) {
        float mw = w * 0.82f;
        float my = y + (w * 1.333f - mw * 1.333f);
        int base = q->melds[i].tile;
        if (q->melds[i].kind == SIM_MELD_CHI) {
            for (k = 0; k < 3; k++) {
                nani_draw_tile(x, my, mw, base + k, 0, COL_WHITE, 0.0f);
                x += mw + 1.0f;
            }
        } else {
            for (k = 0; k < 3; k++) {
                nani_draw_tile(x, my, mw, base, 0, COL_WHITE, 0.0f);
                x += mw + 1.0f;
            }
        }
        x += 4.0f;
    }
}

static void solo_condition_label(char *buf, size_t size)
{
    const MjSoloWinQuestion *q = solo_win();
    static const char *const winds[4] = { "東", "南", "西", "北" };
    snprintf(buf, size, "%s場 %s家 (%s)・%s%s%s",
             winds[q->round_wind], winds[q->seat_wind],
             q->is_dealer ? "親" : "子",
             q->riichi ? "リーチ" : "リーチなし",
             q->ippatsu ? "・一発" : "",
             q->is_tsumo ? "・ツモ" : "・ロン");
}

static void solo_draw_progress(float cx, float y)
{
    int i;
    for (i = 0; i < MJ_SOLO_QUESTIONS; i++) {
        u32 col = COL_FAINT;
        if (g_solo_phase == SOLO_RESULT || i < g_solo_q_index ||
            (i == g_solo_q_index && g_solo_phase == SOLO_EXPLAIN))
            col = COL_PLATE_TEAL;
        else if (i == g_solo_q_index)
            col = COL_ACCENT;
        C2D_DrawCircleSolid(cx + (i - 4.5f) * 18.0f, y, 0.5f, 4.0f, col);
    }
}

static void draw_solo_top(void)
{
    char buf[192];
    int diff = g_solo_diff_sel[g_solo_kind];
    draw_background(400);
    if (g_solo_phase == SOLO_DIFF) {
        draw_head_center(200, 24, 1.1f, COL_ACCENT, "%s",
                         g_solo_names[g_solo_kind]);
        draw_text_center(200, 74, 0.55f, COL_WHITE, "全10問・1000点満点");
        draw_plate(40, 104, 320, 76, 0);
        draw_head_center(200, 112, 0.7f, COL_ACCENT, "%s",
                         g_nani_diff_names[diff]);
        draw_text_center(200, 146, 0.52f, COL_WHITE, "%s",
                         g_solo_diff_descs[g_solo_kind][diff]);
        if (g_solo_best_score[g_solo_kind][diff] > 0)
            draw_text_center(200, 196, 0.55f, COL_PLATE_TEAL,
                             "最高記録: %d点 (正解%d問)",
                             g_solo_best_score[g_solo_kind][diff],
                             g_solo_best_correct[g_solo_kind][diff]);
        else
            draw_text_center(200, 196, 0.55f, COL_DIM_TEXT,
                             "最高記録: まだありません");
        return;
    }
    if (g_solo_phase == SOLO_RESULT) {
        draw_head_center(200, 30, 1.1f, COL_ACCENT, "結果");
        snprintf(buf, sizeof(buf), "%d点", g_solo_score);
        draw_head_center(200, 82, 1.5f, COL_WHITE, "%s", buf);
        draw_text_center(200, 140, 0.6f, COL_WHITE,
                         "正解%d問・惜しい%d問・不正解%d問",
                         g_solo_correct_n, g_solo_close_n, g_solo_wrong_n);
        if (g_solo_new_record)
            draw_head_center(200, 172, 0.75f, COL_ACCENT,
                             "最高記録を更新しました");
        else
            draw_text_center(200, 176, 0.55f, COL_DIM_TEXT,
                             "最高記録: %d点 (正解%d問)",
                             g_solo_best_score[g_solo_kind][diff],
                             g_solo_best_correct[g_solo_kind][diff]);
        solo_draw_progress(200, 218);
        return;
    }
    draw_head_center(200, 8, 0.8f, COL_ACCENT, "%s",
                     g_solo_names[g_solo_kind]);
    draw_text_center(200, 40, 0.5f, COL_WHITE,
                     "第%d問 / 全%d問・%s・スコア %d点",
                     g_solo_q_index + 1, MJ_SOLO_QUESTIONS,
                     g_nani_diff_names[diff], g_solo_score);
    if (g_solo_kind == MJ_SOLO_DANGER) {
        int i;
        draw_text(24, 62, 0.52f, COL_WHITE, "相手の河 (リーチ中)");
        for (i = 0; i < g_solo_danger_q.river_count; i++) {
            float x = 24 + (i % 6) * 34.0f;
            float y = 86 + (i / 6) * 46.0f;
            int decl = i == g_solo_danger_q.riichi_index;
            nani_draw_tile(x, y, 30, g_solo_danger_q.river[i], 0,
                           decl ? COL_ACCENT : COL_WHITE,
                           decl ? 0.35f : 0.0f);
            if (decl)
                draw_text_center(x + 15, y + 42, 0.38f, COL_ACCENT,
                                 "宣言牌");
        }
        draw_text_center(200, 196, 0.5f, COL_DIM_TEXT,
                         "下の候補から一番安全な牌を選んでください");
    } else {
        const MjSoloWinQuestion *q = solo_win();
        int i;
        solo_condition_label(buf, sizeof(buf));
        draw_text_center(200, 62, 0.55f, COL_ACCENT, "%s", buf);
        solo_draw_win_hand(88);
        draw_text(24, 140, 0.5f, COL_WHITE, "ドラ表示");
        for (i = 0; i < q->dora_ind_count; i++)
            nani_draw_tile(110 + i * 34, 136, 30, q->dora_ind[i], 0,
                           COL_WHITE, 0.0f);
        if (q->riichi && q->ura_ind_count > 0) {
            draw_text(210, 140, 0.5f, COL_WHITE, "裏ドラ表示");
            for (i = 0; i < q->ura_ind_count; i++)
                nani_draw_tile(300 + i * 34, 136, 30, q->ura_ind[i], 0,
                               COL_WHITE, 0.0f);
        }
        if (q->aka_count > 0)
            draw_text(24, 184, 0.48f, COL_DIM_TEXT, "赤ドラ入り");
        if (g_solo_phase == SOLO_EXPLAIN) {
            size_t used = 0;
            buf[0] = '\0';
            for (i = 0; i < q->result.yaku_count; i++) {
                int w = snprintf(buf + used, sizeof(buf) - used,
                                 "%s%s %d翻", i ? " / " : "",
                                 q->result.yaku[i].name,
                                 q->result.yaku[i].han);
                if (w < 0 || (size_t)w >= sizeof(buf) - used) break;
                used += (size_t)w;
            }
            draw_text_fit(24, 202, 352, 0.46f, COL_PLATE_TEAL, buf);
        }
    }
    if (g_solo_phase == SOLO_EXPLAIN) {
        const char *grade_text =
            g_solo_grade == MJ_SOLO_CORRECT ? "正解" :
            g_solo_grade == MJ_SOLO_CLOSE ? "惜しい" : "不正解";
        u32 grade_col =
            g_solo_grade == MJ_SOLO_CORRECT ? COL_PLATE_TEAL :
            g_solo_grade == MJ_SOLO_CLOSE ? COL_ACCENT : COL_BTN_RON;
        draw_head(24, 8, 0.8f, grade_col, "%s", grade_text);
        draw_text(330, 14, 0.55f, COL_WHITE, "+%d点", g_solo_points);
        if (g_solo_kind != MJ_SOLO_DANGER) {
            const MjSoloWinQuestion *q = solo_win();
            draw_text_center(200, 220, 0.52f, COL_WHITE,
                             "合計 %d翻 %d符・ドラ%d・裏%d・赤%d",
                             q->result.han, q->result.fu,
                             q->result.dora_count, q->result.ura_count,
                             q->result.aka_count);
        }
    } else {
        solo_draw_progress(200, 222);
    }
}

#define SOLO_ROW_X 16
#define SOLO_ROW_W 288
#define SOLO_ROW_H 40
#define SOLO_ROW_Y0 36
#define SOLO_ROW_PITCH 48
#define SOLO_CHOICE_Y 64
#define SOLO_CHOICE_H 52
#define SOLO_HINT_X 236
#define SOLO_HINT_Y 8
#define SOLO_HINT_W 76
#define SOLO_HINT_H 36
#define SOLO_BTN_Y 188
#define SOLO_BTN_H 40

static void solo_choice_label(char *buf, size_t size, int idx)
{
    if (g_solo_kind == MJ_SOLO_SCORE) {
        int v = g_solo_score_q.choices[idx];
        int diff = g_solo_diff_sel[g_solo_kind];
        if (diff == MJ_SOLO_EASY)
            snprintf(buf, size, "%d翻", v);
        else if (diff == MJ_SOLO_NORMAL)
            snprintf(buf, size, "%d点", v);
        else
            snprintf(buf, size, "%d符 %d翻", v / 100, v % 100);
    } else if (g_solo_kind == MJ_SOLO_DANGER) {
        snprintf(buf, size, "%s",
                 sim_tile_name(g_solo_danger_q.choices[idx]));
    } else {
        snprintf(buf, size, "%s", g_solo_yaku_q.chips[idx]);
    }
}

static void draw_solo_bottom(void)
{
    int i, diff = g_solo_diff_sel[g_solo_kind];
    char buf[96];
    draw_background(320);
    if (g_solo_phase == SOLO_DIFF) {
        draw_back_button();
        draw_head_center(160, 6, 0.65f, COL_ACCENT, "難易度を選ぶ");
        for (i = 0; i < 3; i++) {
            float y = SOLO_ROW_Y0 + i * SOLO_ROW_PITCH;
            int sel = i == diff;
            draw_plate(SOLO_ROW_X, y, SOLO_ROW_W, SOLO_ROW_H, sel);
            draw_head(SOLO_ROW_X + 16, y + 6, 0.8f,
                      sel ? COL_ACCENT : COL_WHITE, "%s",
                      g_nani_diff_names[i]);
            draw_text_fit(SOLO_ROW_X + 76, y + 13, 150, 0.44f,
                          COL_DIM_TEXT,
                          g_solo_diff_descs[g_solo_kind][i]);
            if (g_solo_best_score[g_solo_kind][i] > 0)
                draw_text(SOLO_ROW_X + 236, y + 13, 0.44f,
                          COL_PLATE_TEAL, "%d点",
                          g_solo_best_score[g_solo_kind][i]);
        }
        draw_plate(204, 184, 100, 40, 1);
        draw_head_center(254, 191, 0.7f, COL_ACCENT, "始める");
        return;
    }
    if (g_solo_phase == SOLO_RESULT) {
        draw_head_center(160, 40, 0.85f, COL_ACCENT, "お疲れさまでした");
        draw_text_center(160, 84, 0.55f, COL_WHITE, "%s・%s・%d点",
                         g_solo_names[g_solo_kind],
                         g_nani_diff_names[diff], g_solo_score);
        draw_plate(16, 130, 140, 44, 1);
        draw_head_center(86, 139, 0.65f, COL_ACCENT, "もう一度");
        draw_plate(164, 130, 140, 44, 0);
        draw_head_center(234, 139, 0.65f, COL_WHITE, "難易度選択");
        draw_text_center(160, 196, 0.44f, COL_DIM_TEXT,
                         "A: もう一度 / B: 難易度選択");
        return;
    }
    /* 出題・解説 */
    draw_head(16, 12, 0.62f, COL_ACCENT, "%s",
              g_solo_phase == SOLO_EXPLAIN ? "解説" :
              g_solo_kind == MJ_SOLO_YAKU ? "成立している役を全部選ぶ" :
              g_solo_kind == MJ_SOLO_DANGER ? "一番安全な牌を選ぶ" :
              "答えを選ぶ");
    if (g_solo_phase == SOLO_QUESTION) {
        draw_plate(SOLO_HINT_X, SOLO_HINT_Y, SOLO_HINT_W, SOLO_HINT_H,
                   g_solo_hint);
        draw_text_center(SOLO_HINT_X + SOLO_HINT_W / 2.0f,
                         SOLO_HINT_Y + 9, 0.52f,
                         g_solo_hint ? COL_ACCENT : COL_WHITE, "ヒント");
        if (g_solo_hint) {
            if (g_solo_kind == MJ_SOLO_SCORE) {
                const MjSoloWinQuestion *q = solo_win();
                if (diff == MJ_SOLO_EASY)
                    snprintf(buf, sizeof(buf),
                             "ドラは%d枚入っています%s",
                             q->result.dora_count + q->result.ura_count +
                             q->result.aka_count,
                             q->result.limit_name[0] ? "・満貫以上" : "");
                else
                    snprintf(buf, sizeof(buf), "合計%d翻です%s",
                             q->result.han,
                             diff == MJ_SOLO_EASY ? "" : " (得点は半分)");
            } else if (g_solo_kind == MJ_SOLO_DANGER) {
                snprintf(buf, sizeof(buf), "一番安全なのは%sです%s",
                         g_solo_reason_names[
                             g_solo_danger_q.reason[
                                 g_solo_danger_q.correct_choice]],
                         diff == MJ_SOLO_EASY ? "" : " (得点は半分)");
            } else {
                snprintf(buf, sizeof(buf), "成立している役は%dつです%s",
                         g_solo_yaku_q.correct_count,
                         diff == MJ_SOLO_EASY ? "" : " (得点は半分)");
            }
            draw_text_fit(16, 40, 288, 0.48f, COL_WHITE, buf);
        }
    }
    if (g_solo_kind == MJ_SOLO_YAKU) {
        for (i = 0; i < MJ_SOLO_YAKU_CHIPS; i++) {
            float x = 12 + (i % 3) * 100.0f;
            float y = 62 + (i / 3) * 34.0f;
            int on = (g_solo_answer_mask & (1u << i)) != 0;
            int correct = (g_solo_yaku_q.correct_mask & (1u << i)) != 0;
            int sel = g_solo_phase == SOLO_QUESTION &&
                      i == g_solo_selected;
            draw_plate(x, y, 96, 30, sel || on);
            if (g_solo_phase == SOLO_EXPLAIN && correct)
                C2D_DrawRectSolid(x, y, 0.5f, 96, 30,
                                  C2D_Color32(0x2E, 0x8B, 0x74, 0x55));
            draw_text_center_fit(x + 48, y + 7, 90, 0.46f,
                                 on ? COL_ACCENT : COL_WHITE,
                                 g_solo_yaku_q.chips[i]);
            if (on)
                C2D_DrawCircleSolid(x + 10, y + 15, 0.5f, 4.0f,
                                    COL_ACCENT);
        }
        if (g_solo_phase == SOLO_QUESTION) {
            draw_plate(86, SOLO_BTN_Y + 8, 148, 36, 1);
            draw_head_center(160, SOLO_BTN_Y + 15, 0.62f, COL_ACCENT,
                             "解答する");
        }
    } else {
        for (i = 0; i < MJ_SOLO_CHOICES; i++) {
            float x = 12 + (i % 2) * 150.0f;
            float y = SOLO_CHOICE_Y + (i / 2) * (SOLO_CHOICE_H + 10);
            int sel = i == g_solo_selected;
            int correct = g_solo_kind == MJ_SOLO_SCORE
                ? i == g_solo_score_q.correct_choice
                : i == g_solo_danger_q.correct_choice;
            draw_plate(x, y, 146, SOLO_CHOICE_H, sel);
            if (g_solo_phase == SOLO_EXPLAIN && correct)
                C2D_DrawRectSolid(x, y, 0.5f, 146, SOLO_CHOICE_H,
                                  C2D_Color32(0x2E, 0x8B, 0x74, 0x55));
            if (g_solo_kind == MJ_SOLO_DANGER) {
                nani_draw_tile(x + 12, y + 6, 30,
                               g_solo_danger_q.choices[i], 0,
                               COL_WHITE, 0.0f);
                solo_choice_label(buf, sizeof(buf), i);
                draw_head(x + 54, y + 12, 0.66f,
                          sel ? COL_ACCENT : COL_WHITE, "%s", buf);
                if (g_solo_phase == SOLO_EXPLAIN)
                    draw_text(x + 54, y + 34, 0.42f, COL_DIM_TEXT, "%s",
                              g_solo_reason_names[
                                  g_solo_danger_q.reason[i]]);
            } else {
                solo_choice_label(buf, sizeof(buf), i);
                draw_head_center(x + 73, y + 13, 0.72f,
                                 sel ? COL_ACCENT : COL_WHITE, "%s", buf);
            }
            if (g_solo_phase == SOLO_EXPLAIN && correct)
                draw_text(x + 104, y + 6, 0.44f, COL_PLATE_TEAL, "正解");
        }
        if (g_solo_kind == MJ_SOLO_DANGER) {
            /* 自分の手牌 */
            for (i = 0; i < MJ_SOLO_MAX_HAND; i++) {
                float x = 16 + i * 22.0f;
                nani_draw_tile(x, 196, 21, g_solo_danger_q.hand[i], 0,
                               COL_WHITE, 0.0f);
            }
        }
    }
    if (g_solo_phase == SOLO_EXPLAIN) {
        int last = g_solo_q_index + 1 >= MJ_SOLO_QUESTIONS;
        if (g_solo_kind == MJ_SOLO_DANGER) {
            draw_plate(196, 150, 112, 36, 1);
            draw_head_center(252, 157, 0.58f, COL_ACCENT,
                             last ? "結果を見る" : "次の問題");
        } else {
            draw_plate(86, SOLO_BTN_Y + 8, 148, 36, 1);
            draw_head_center(160, SOLO_BTN_Y + 15, 0.62f, COL_ACCENT,
                             last ? "結果を見る" : "次の問題");
        }
    }
}

static void update_solo(u32 down, int touch_down, int tx, int ty)
{
    int i, diff = g_solo_diff_sel[g_solo_kind];
    if (g_solo_phase == SOLO_DIFF) {
        if (down & KEY_B) g_ui = UI_MODES;
        if (down & KEY_DUP)
            g_solo_diff_sel[g_solo_kind] = (diff + 2) % 3;
        if (down & KEY_DDOWN)
            g_solo_diff_sel[g_solo_kind] = (diff + 1) % 3;
        if (down & KEY_A) solo_start_set();
        if (touch_down) {
            if (tx >= BACK_X && tx < BACK_X + BACK_W &&
                ty >= BACK_Y && ty < BACK_Y + BACK_H) {
                g_ui = UI_MODES;
            } else if (tx >= 204 && tx < 304 && ty >= 184 && ty < 224) {
                solo_start_set();
            } else if (tx >= SOLO_ROW_X && tx < SOLO_ROW_X + SOLO_ROW_W) {
                for (i = 0; i < 3; i++) {
                    int y = SOLO_ROW_Y0 + i * SOLO_ROW_PITCH;
                    if (ty >= y && ty < y + SOLO_ROW_H) {
                        if (diff == i) solo_start_set();
                        else g_solo_diff_sel[g_solo_kind] = i;
                    }
                }
            }
        }
        return;
    }
    if (g_solo_phase == SOLO_RESULT) {
        if (down & KEY_A) solo_start_set();
        if (down & KEY_B) g_solo_phase = SOLO_DIFF;
        if (touch_down) {
            if (tx >= 16 && tx < 156 && ty >= 130 && ty < 174)
                solo_start_set();
            else if (tx >= 164 && tx < 304 && ty >= 130 && ty < 174)
                g_solo_phase = SOLO_DIFF;
        }
        return;
    }
    if (g_solo_phase == SOLO_EXPLAIN) {
        if (down & KEY_A) solo_next();
        if (down & KEY_B) g_solo_phase = SOLO_DIFF;
        if (touch_down) {
            if (g_solo_kind == MJ_SOLO_DANGER) {
                if (tx >= 196 && tx < 308 && ty >= 150 && ty < 186)
                    solo_next();
            } else if (tx >= 86 && tx < 234 &&
                       ty >= SOLO_BTN_Y + 8 && ty < SOLO_BTN_Y + 44) {
                solo_next();
            }
        }
        return;
    }
    /* 出題 */
    if (down & KEY_B) g_solo_phase = SOLO_DIFF;
    if (down & KEY_X) g_solo_hint = 1;
    if (g_solo_kind == MJ_SOLO_YAKU) {
        if (down & KEY_DLEFT)
            g_solo_selected = (g_solo_selected + MJ_SOLO_YAKU_CHIPS - 1) %
                              MJ_SOLO_YAKU_CHIPS;
        if (down & KEY_DRIGHT)
            g_solo_selected = (g_solo_selected + 1) % MJ_SOLO_YAKU_CHIPS;
        if (down & KEY_DUP)
            g_solo_selected = (g_solo_selected + MJ_SOLO_YAKU_CHIPS - 3) %
                              MJ_SOLO_YAKU_CHIPS;
        if (down & KEY_DDOWN)
            g_solo_selected = (g_solo_selected + 3) % MJ_SOLO_YAKU_CHIPS;
        if (down & KEY_A)
            g_solo_answer_mask ^= 1u << g_solo_selected;
        if (down & KEY_START) solo_answer();
        if (touch_down) {
            if (tx >= SOLO_HINT_X && tx < SOLO_HINT_X + SOLO_HINT_W &&
                ty >= SOLO_HINT_Y && ty < SOLO_HINT_Y + SOLO_HINT_H) {
                g_solo_hint = 1;
            } else if (tx >= 86 && tx < 234 &&
                       ty >= SOLO_BTN_Y + 8 && ty < SOLO_BTN_Y + 44) {
                solo_answer();
            } else {
                for (i = 0; i < MJ_SOLO_YAKU_CHIPS; i++) {
                    float x = 12 + (i % 3) * 100.0f;
                    float y = 62 + (i / 3) * 34.0f;
                    if (tx >= x && tx < x + 96 && ty >= y && ty < y + 30) {
                        g_solo_selected = i;
                        g_solo_answer_mask ^= 1u << i;
                        break;
                    }
                }
            }
        }
        return;
    }
    if (down & KEY_DLEFT)
        g_solo_selected = (g_solo_selected + MJ_SOLO_CHOICES - 1) %
                          MJ_SOLO_CHOICES;
    if (down & KEY_DRIGHT)
        g_solo_selected = (g_solo_selected + 1) % MJ_SOLO_CHOICES;
    if (down & (KEY_DUP | KEY_DDOWN))
        g_solo_selected = (g_solo_selected + 2) % MJ_SOLO_CHOICES;
    if (down & KEY_A) solo_answer();
    if (touch_down) {
        if (tx >= SOLO_HINT_X && tx < SOLO_HINT_X + SOLO_HINT_W &&
            ty >= SOLO_HINT_Y && ty < SOLO_HINT_Y + SOLO_HINT_H) {
            g_solo_hint = 1;
        } else {
            for (i = 0; i < MJ_SOLO_CHOICES; i++) {
                float x = 12 + (i % 2) * 150.0f;
                float y = SOLO_CHOICE_Y + (i / 2) * (SOLO_CHOICE_H + 10);
                if (tx >= x && tx < x + 146 &&
                    ty >= y && ty < y + SOLO_CHOICE_H) {
                    if (g_solo_selected == i) solo_answer();
                    else g_solo_selected = i;
                    break;
                }
            }
        }
    }
}



/* ---------- 雀玉ガチャ画面 (v1.28.0) ---------- */
/* モックv2準拠: ピックアップ・天井2段 (100連SSR確定/300連UR交換)・
 * 景品一覧150個 (レアリティ順)・コレクション着せ替え・ゲームコイン交換。
 * 結果は引いた瞬間に保存してから演出する。 */
typedef enum {
    GACHA_PAGE_MAIN = 0, GACHA_PAGE_LIST, GACHA_PAGE_COLLECTION,
    GACHA_PAGE_HOWTO, GACHA_PAGE_ANIM, GACHA_PAGE_RESULT,
    GACHA_PAGE_EXCHANGE, GACHA_PAGE_COIN
} GachaPage;
static int g_gacha_page = GACHA_PAGE_MAIN;
static int g_gacha_sel = 0;
static int g_gacha_scroll = 0;
static int g_gacha_kind = 0;        /* コレクションの種類タブ */
static int g_gacha_preview_id = -1; /* ボイス試聴済みの景品ID */
static GachaResult g_gacha_results[10];
static int g_gacha_result_count = 0;
static int g_gacha_anim_frame = 0;
static int g_gacha_revealed = 0;
static int g_gacha_coin_balance = -2; /* -2=未読 -1=読めない */
static int g_gacha_coin_amount = 1;
static char g_gacha_note[128] = "";

static void enter_gacha(void)
{
    g_gacha_page = GACHA_PAGE_MAIN;
    g_gacha_sel = 0;
    g_gacha_scroll = 0;
    g_gacha_note[0] = '\0';
    g_ui = UI_GACHA;
}

static u32 gacha_rarity_color(int rarity)
{
    switch (rarity) {
    case GACHA_RARITY_UR:
        return gacha_rainbow_color((float)g_frame_counter, 0);
    case GACHA_RARITY_SSR: return C2D_Color32(0xFF, 0xD7, 0x5E, 0xFF);
    case GACHA_RARITY_SR: return C2D_Color32(0xC8, 0x9A, 0xFF, 0xFF);
    case GACHA_RARITY_R: return C2D_Color32(0x8A, 0xC8, 0xFF, 0xFF);
    default: return C2D_Color32(0xC8, 0xCC, 0xC8, 0xFF);
    }
}

static void gacha_bar(float x, float y, float w, int value, int max,
                      u32 color)
{
    float frac = max > 0 ? (float)value / (float)max : 0.0f;
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    C2D_DrawRectSolid(x, y, 0.4f, w, 8, C2D_Color32(0x2A, 0x2A, 0x2A, 0xFF));
    C2D_DrawRectSolid(x, y, 0.45f, w * frac, 8, color);
}

static void gacha_draw_card(float x, float y, float w, float h,
                            const GachaResult *r, int revealed)
{
    const GachaPrize *p = &g_gacha_prizes[r->prize_id];
    u32 col = gacha_rarity_color(p->rarity);
    draw_plate(x, y, w, h, revealed && p->rarity >= GACHA_RARITY_SSR);
    if (!revealed) {
        draw_tile_tex(x + w / 2.0f - 13, y + h / 2.0f - 18, 26, 0,
                      MJ_SUIT_SOU, 0, 0.0f, COL_WHITE, 0.0f);
        return;
    }
    /* レアリティ色の縁 */
    C2D_DrawRectSolid(x + 2, y + 2, 0.55f, w - 4, 3, col);
    C2D_DrawRectSolid(x + 2, y + h - 5, 0.55f, w - 4, 3, col);
    draw_text_center(x + w / 2.0f, y + 7, w > 90 ? 0.6f : 0.44f, col,
                     "%s", gacha_rarity_name(p->rarity));
    draw_text_center(x + w / 2.0f, y + h * 0.34f, w > 90 ? 0.62f : 0.4f,
                     COL_WHITE, "%s", p->name);
    draw_text_center(x + w / 2.0f, y + h * 0.58f, 0.36f, COL_DIM_TEXT,
                     "%s", gacha_kind_name(p->kind));
    if (r->is_new)
        draw_text_center(x + w / 2.0f, y + h - 20, 0.42f,
                         C2D_Color32(0xFF, 0x6A, 0x5A, 0xFF), "NEW");
    else
        draw_text_center(x + w / 2.0f, y + h - 20, 0.38f, COL_DIM_TEXT,
                         "重複 +%d玉", r->refund);
}

static void gacha_draw_cards_top(int revealed)
{
    int i;
    if (g_gacha_result_count == 1) {
        gacha_draw_card(140, 40, 120, 150, &g_gacha_results[0],
                        revealed >= 1);
        return;
    }
    for (i = 0; i < g_gacha_result_count; i++) {
        float x = 16 + (i % 5) * 74.0f;
        float y = 24 + (i / 5) * 104.0f;
        gacha_draw_card(x, y, 68, 96, &g_gacha_results[i], i < revealed);
    }
}

#define GACHA_ROW_X 24
#define GACHA_ROW_W 272
#define GACHA_ROW_H 24
#define GACHA_ROW_Y0 8
#define GACHA_ROW_PITCH 27

static void gacha_draw_rows(const char *const *labels, int n, int sel)
{
    int i;
    for (i = 0; i < n; i++) {
        float y = GACHA_ROW_Y0 + i * GACHA_ROW_PITCH;
        draw_plate(GACHA_ROW_X, y, GACHA_ROW_W, GACHA_ROW_H, i == sel);
        draw_text_vcenter(GACHA_ROW_X + 14, y + GACHA_ROW_H / 2.0f,
                          0.5f, i == sel ? COL_ACCENT : COL_WHITE,
                          "%s", labels[i]);
    }
}

static const char *const g_gacha_main_labels[8] = {
    "1回引く (100玉)", "10連引く (1,000玉・SR以上確定)",
    "景品一覧 (150個)", "コレクション・着せ替え", "玉の集め方",
    "ゲームコイン交換", "UR交換 (300連)", "戻る"
};

static int gacha_collection_rows(int *ids, int cap);

/* コレクション上画面の空き (右側) に、選択中の景品を装備した
 * ときの見た目サンプルを出す。選択中の種類だけ候補に差し替え、
 * 他の種類は現在の装備のまま組み合わせて見せる。未所持でも
 * 色味は見せるが名前・口癖は伏せる。 */
static void gacha_draw_preview(int sel_id)
{
    const GachaPrize *cand =
        sel_id >= 0 ? &g_gacha_prizes[sel_id] : NULL;
    const GachaPrize *eff[GACHA_KIND_COUNT];
    int k, i, owned = sel_id < 0 || gacha_is_owned(&g_gacha, sel_id);
    /* 右側の空きを埋める大きさで見せる (下端は操作説明の上まで) */
    float px = 200, py = 74, pw = 184, ph = 138;
    float sx = px + 8, sy = py + 22, sw = pw - 16, sh = 92;
    static const int ranks[5] = { 0, 3, 4, 7, 8 };
    static const MjSuit suits[5] = {
        MJ_SUIT_MAN, MJ_SUIT_PIN, MJ_SUIT_SOU, MJ_SUIT_PIN, MJ_SUIT_MAN
    };
    char cap[160];
    for (k = 0; k < GACHA_KIND_COUNT; k++)
        eff[k] = cand && cand->kind == k ? cand
                                         : gacha_equip_prize(k);
    /* 既定行を選んでいる種類は既定の見た目に戻して見せる */
    if (!cand) eff[g_gacha_kind] = NULL;

    draw_plate(px, py, pw, ph, 0);
    draw_text(px + 8, py + 3, 0.36f, COL_DIM_TEXT, "装備サンプル");
    if (cand && !owned)
        draw_text(px + 112, py + 3, 0.36f, COL_DIM_TEXT, "未所持");
    /* 卓背景 */
    {
        const GachaPrize *felt = eff[GACHA_KIND_FELT];
        int tr = felt ? (int)((felt->rgb >> 16) & 0xFF) : 0x14;
        int tg = felt ? (int)((felt->rgb >> 8) & 0xFF) : 0x37;
        int tb = felt ? (int)(felt->rgb & 0xFF) : 0x27;
        C2D_DrawRectSolid(sx, sy, 0.5f, sw, sh / 2,
                          C2D_Color32(tr, tg, tb, 0xFF));
        C2D_DrawRectSolid(sx, sy + sh / 2, 0.5f, sw, sh - sh / 2,
                          C2D_Color32(tr * 3 / 4, tg * 3 / 4,
                                      tb * 3 / 4, 0xFF));
        if (felt && felt == &g_gacha_prizes[5]) {
            for (i = 0; i < 24; i++) {
                float starx = sx + (float)((i * 37 + 11) % 160);
                float stary = sy + (float)((i * 23 + 5) % 84);
                C2D_DrawRectSolid(starx, stary, 0.5f, 1.5f, 1.5f,
                                  C2D_Color32(0xFF, 0xFF, 0xE8, 0xC0));
            }
        }
    }
    /* 牌5枚 */
    for (i = 0; i < 5; i++) {
        float tx = sx + 4 + i * 32.0f;
        const GachaPrize *tp = eff[GACHA_KIND_TILE];
        u32 tint = COL_WHITE;
        float blend = 0.01f; /* 装備中tintへ落ちないための最小値 */
        if (tp) {
            tint = tp == &g_gacha_prizes[1]
                       ? gacha_rainbow_color(tx, sy)
                       : gacha_rgb_color(tp->rgb);
            blend = 0.32f;
        }
        draw_tile_tex(tx, sy + 4, 30, ranks[i], suits[i], 1, 0.0f,
                      tint, blend);
    }
    /* ボタン見本: 実際の Neon ボタン画像 (ロン 86x42) を実寸で出し、
     * 候補 (または装備中) のボタン色を tint して見せる */
    {
        float bx = sx + (sw - 86) / 2.0f, by = sy + 46;
        const GachaPrize *bp = eff[GACHA_KIND_BUTTON];
        if (!draw_img_button_prize(bx, by, BTN_IMG_RON, 1, 1.0f, bp)) {
            draw_plate(bx, by, 86, 42, 0);
            draw_text_center(bx + 43, by + 10, 0.5f, COL_WHITE, "ロン");
        }
    }
    /* 種類ごとの一言 (称号・声・CPUは文字で見せる) */
    if (!cand) {
        snprintf(cap, sizeof(cap), "既定の見た目");
    } else if (!owned) {
        snprintf(cap, sizeof(cap), "%s: ？？？",
                 gacha_kind_name(cand->kind));
    } else if (cand->kind == GACHA_KIND_VOICE) {
        snprintf(cap, sizeof(cap), "声: %s「リーチ」", cand->name);
    } else if (cand->kind == GACHA_KIND_TITLE) {
        snprintf(cap, sizeof(cap), "称号: %s", cand->name);
    } else {
        snprintf(cap, sizeof(cap), "%s: %s",
                 gacha_kind_name(cand->kind), cand->name);
    }
    draw_text_fit(sx + 4, sy + sh + 4, sw - 8, 0.42f, COL_WHITE, cap);
}

static void draw_gacha_top(void)
{
    const GachaPrize *pick;
    draw_background(400);
    if (g_gacha_page == GACHA_PAGE_ANIM ||
        g_gacha_page == GACHA_PAGE_RESULT) {
        int i, news = 0, refund = 0;
        draw_head_center(200, 2, 0.55f, COL_ACCENT, "雀玉ガチャ");
        gacha_draw_cards_top(g_gacha_page == GACHA_PAGE_RESULT
                                 ? g_gacha_result_count
                                 : g_gacha_revealed);
        if (g_gacha_page == GACHA_PAGE_RESULT) {
            for (i = 0; i < g_gacha_result_count; i++) {
                if (g_gacha_results[i].is_new) news++;
                refund += g_gacha_results[i].refund;
            }
            draw_text_center(200, 218, 0.46f, COL_WHITE,
                             "新規 %d件 / 重複変換 +%d玉 / 残高 %d玉",
                             news, refund, g_gacha.jantama);
        }
        return;
    }
    draw_head(24, 10, 0.9f, COL_ACCENT, "雀玉ガチャ");
    draw_text(268, 16, 0.58f, COL_ACCENT, "%d 玉", g_gacha.jantama);
    if (g_gacha_page == GACHA_PAGE_LIST) {
        int ids[GACHA_PRIZE_COUNT];
        int n = gacha_sorted_ids(ids, GACHA_PRIZE_COUNT, -1);
        int sel_id = g_gacha_sel >= 0 && g_gacha_sel < n
                         ? ids[g_gacha_sel] : 0;
        const GachaPrize *p = &g_gacha_prizes[sel_id];
        int rate10 = gacha_rarity_rate10(p->rarity);
        int cnt = gacha_rarity_count(p->rarity);
        draw_plate(24, 52, 352, 118, 0);
        draw_text(42, 62, 0.58f, gacha_rarity_color(p->rarity),
                  "%s %s「%s」", gacha_rarity_name(p->rarity),
                  gacha_kind_name(p->kind), p->name);
        draw_text(42, 92, 0.5f, COL_WHITE, "%s", p->desc);
        draw_text(42, 120, 0.48f, COL_DIM_TEXT,
                  "排出率: %s枠 %d.%d%% の %d個中1個 (約 %.3f%%)",
                  gacha_rarity_name(p->rarity), rate10 / 10, rate10 % 10,
                  cnt, rate10 / 10.0 / cnt);
        draw_text(42, 144, 0.48f, COL_DIM_TEXT, "%s",
                  gacha_is_owned(&g_gacha, sel_id)
                      ? "所持しています"
                      : "未所持");
        if (p->rarity == GACHA_RARITY_UR)
            draw_text(42, 144, 0.48f, COL_ACCENT,
                      "%s", g_gacha.pickup_id == sel_id
                                ? "ピックアップ中 (UR枠の50%)"
                                : "Aでピックアップにする");
        draw_text_center(200, 190, 0.46f, COL_DIM_TEXT,
                         "上下で選択・L/Rでページ・Bで戻る");
        if (g_gacha_note[0])
            draw_text_center(200, 214, 0.46f, COL_PLATE_TEAL, "%s",
                             g_gacha_note);
        return;
    }
    if (g_gacha_page == GACHA_PAGE_COLLECTION) {
        int i;
        /* 種類タブ (CPUキャラは景品から外した) */
        static const int tab_kinds[5] = {
            GACHA_KIND_VOICE, GACHA_KIND_TILE, GACHA_KIND_BUTTON,
            GACHA_KIND_TITLE, GACHA_KIND_FELT
        };
        for (i = 0; i < 5; i++) {
            float x = 16 + i * 74.0f;
            draw_plate(x, 46, 70, 24, tab_kinds[i] == g_gacha_kind);
            draw_text_center(x + 35, 51, 0.36f,
                             tab_kinds[i] == g_gacha_kind ? COL_ACCENT
                                                          : COL_WHITE,
                             "%s", gacha_kind_name(tab_kinds[i]));
        }
        draw_text(24, 82, 0.48f, COL_DIM_TEXT,
                  "所持 %d / %d (既定は所持扱い)",
                  gacha_owned_count(&g_gacha), GACHA_ACTIVE_PRIZE_COUNT);
        {
            /* 選択中の景品の詳細 */
            int ids[GACHA_PRIZE_COUNT + 1];
            int n = gacha_collection_rows(ids, GACHA_PRIZE_COUNT + 1);
            int id = g_gacha_sel >= 0 && g_gacha_sel < n
                         ? ids[g_gacha_sel] : -1;
            if (id >= 0) {
                const GachaPrize *pr = &g_gacha_prizes[id];
                int owned = gacha_is_owned(&g_gacha, id);
                draw_text(24, 150, 0.52f,
                          gacha_rarity_color(pr->rarity),
                          "%s %s", gacha_rarity_name(pr->rarity),
                          owned ? pr->name : "？？？");
                if (owned)
                    draw_text_fit(24, 172, 168, 0.46f, COL_DIM_TEXT,
                                  pr->desc);
            }
            gacha_draw_preview(id);
        }
        if (g_gacha_note[0])
            draw_text_fit(24, 196, 168, 0.46f, COL_PLATE_TEAL,
                          g_gacha_note);
        draw_text(24, 218, 0.42f, COL_DIM_TEXT,
                  "Aで装備/解除・L/Rで種類・Bで戻る");
        return;
    }
    if (g_gacha_page == GACHA_PAGE_HOWTO) {
        static const char *const lines[] = {
            "対局終了 +100玉 / 1位で終局 +150玉",
            "満貫以上の和了 +50玉 / 役満 +500玉",
            "1人練習10問完了 +150玉",
            "デイリーボーナス +200玉 (日付が変わって初回)",
            "ゲームコイン1枚 = 30玉 (1回1〜10枚)",
            "重複景品は玉に変換 (N10/R30/SR100/SSR300/UR1000)",
            "単発100玉 / 10連1,000玉 (10枠目はSR以上確定)",
            "課金はありません。残高上限 999,999玉"
        };
        int i;
        draw_plate(24, 52, 352, 164, 0);
        for (i = 0; i < 8; i++)
            draw_text(42, 62 + i * 19, 0.48f, COL_WHITE, "%s", lines[i]);
        return;
    }
    if (g_gacha_page == GACHA_PAGE_EXCHANGE) {
        draw_plate(24, 52, 352, 110, 0);
        draw_text(42, 64, 0.55f, COL_WHITE,
                  "300連ごとに好きなURと交換できます");
        draw_text(42, 94, 0.52f, COL_DIM_TEXT,
                  "交換カウンタ: %d / 300連", g_gacha.exchange_pulls);
        gacha_bar(42, 124, 316,
                  g_gacha.exchange_pulls > 300 ? 300
                                               : g_gacha.exchange_pulls,
                  300, COL_ACCENT);
        if (g_gacha_note[0])
            draw_text_center(200, 190, 0.48f, COL_PLATE_TEAL, "%s",
                             g_gacha_note);
        draw_text_center(200, 216, 0.44f, COL_DIM_TEXT,
                         "Aで交換・Bで戻る");
        return;
    }
    if (g_gacha_page == GACHA_PAGE_COIN) {
        draw_plate(24, 52, 352, 128, 0);
        draw_text(42, 64, 0.55f, COL_WHITE,
                  "ゲームコイン1枚 = 雀玉30玉");
        if (g_gacha_coin_balance >= 0)
            draw_text(42, 94, 0.52f, COL_DIM_TEXT,
                      "本体のコイン残高: %d枚 (上限300枚)",
                      g_gacha_coin_balance);
        else
            draw_text(42, 94, 0.52f, COL_DIM_TEXT,
                      "本体のコイン残高を読めませんでした");
        draw_text(42, 122, 0.48f, COL_DIM_TEXT,
                  "すれちがいMii広場などと共通の財布です");
        draw_text(42, 146, 0.48f, COL_DIM_TEXT,
                  "交換すると本体のコインが減ります");
        if (g_gacha_note[0])
            draw_text_center(200, 196, 0.48f, COL_PLATE_TEAL, "%s",
                             g_gacha_note);
        draw_text_center(200, 218, 0.44f, COL_DIM_TEXT,
                         "左右で枚数・Aで交換・Bで戻る");
        return;
    }
    /* メイン */
    pick = &g_gacha_prizes[g_gacha.pickup_id];
    draw_plate(24, 50, 352, 62, 1);
    draw_text(42, 58, 0.5f, COL_DIM_TEXT,
              "ピックアップ (UR枠の半分がこれ)");
    draw_text(42, 82, 0.58f, gacha_rarity_color(GACHA_RARITY_UR),
              "UR %s「%s」", gacha_kind_name(pick->kind), pick->name);
    draw_text(268, 84, 0.46f, COL_DIM_TEXT, "所持 %d/%d",
              gacha_owned_count(&g_gacha), GACHA_ACTIVE_PRIZE_COUNT);
    draw_text(24, 124, 0.48f, COL_WHITE,
              "排出率 UR 0.5%% SSR 3%% SR 12%% R 34.5%% N 50%%");
    draw_text(24, 148, 0.48f, COL_DIM_TEXT,
              "SSR天井まで あと%d連 (100連でSSR以上確定)",
              GACHA_PITY_LIMIT - g_gacha.pity);
    gacha_bar(24, 170, 352, g_gacha.pity, GACHA_PITY_LIMIT,
              C2D_Color32(0xFF, 0xD7, 0x5E, 0xFF));
    draw_text(24, 184, 0.48f, COL_DIM_TEXT,
              "UR交換まで あと%d連 (300連で好きなURと交換)",
              g_gacha.exchange_pulls >= GACHA_EXCHANGE_PULLS
                  ? 0
                  : GACHA_EXCHANGE_PULLS - g_gacha.exchange_pulls);
    gacha_bar(24, 206, 352,
              g_gacha.exchange_pulls > 300 ? 300 : g_gacha.exchange_pulls,
              300, gacha_rarity_color(GACHA_RARITY_UR));
    if (g_gacha_note[0])
        draw_text_center(200, 222, 0.44f, COL_PLATE_TEAL, "%s",
                         g_gacha_note);
}

/* コレクションの行一覧: 先頭が既定 (-1)、続いてその種類の景品を
 * レアリティ順 (UR→N) に並べる */
static int gacha_collection_rows(int *ids, int cap)
{
    int n = 0;
    if (n < cap) ids[n++] = -1;
    n += gacha_sorted_ids(ids + n, cap - n, g_gacha_kind);
    return n;
}

static void draw_gacha_bottom(void)
{
    draw_background(320);
    if (g_gacha_page == GACHA_PAGE_MAIN) {
        gacha_draw_rows(g_gacha_main_labels, 8, g_gacha_sel);
        return;
    }
    if (g_gacha_page == GACHA_PAGE_ANIM) {
        draw_text_center(160, 100, 0.55f, COL_WHITE,
                         "タップ / A でスキップ");
        draw_text_center(160, 130, 0.44f, COL_DIM_TEXT,
                         "結果は保存済みです");
        return;
    }
    if (g_gacha_page == GACHA_PAGE_RESULT) {
        static const char *const labels[3] = {
            "もう一度引く", "コレクションへ", "ガチャへ戻る"
        };
        char buf[64];
        const char *labs[3];
        snprintf(buf, sizeof(buf), "もう一度引く (%s)",
                 g_gacha_result_count == 10 ? "10連 1,000玉"
                                            : "1回 100玉");
        labs[0] = buf;
        labs[1] = labels[1];
        labs[2] = labels[2];
        gacha_draw_rows(labs, 3, g_gacha_sel);
        return;
    }
    if (g_gacha_page == GACHA_PAGE_HOWTO) {
        static const char *const labels[1] = { "戻る" };
        gacha_draw_rows(labels, 1, 0);
        return;
    }
    if (g_gacha_page == GACHA_PAGE_COIN) {
        char buf[64];
        const char *labs[3];
        snprintf(buf, sizeof(buf), "交換する (%d枚 → %d玉)",
                 g_gacha_coin_amount, g_gacha_coin_amount * 30);
        labs[0] = buf;
        labs[1] = "枚数を変える (左右)";
        labs[2] = "戻る";
        gacha_draw_rows(labs, 3, g_gacha_sel);
        return;
    }
    if (g_gacha_page == GACHA_PAGE_LIST ||
        g_gacha_page == GACHA_PAGE_EXCHANGE) {
        int i, start, total;
        int ids[GACHA_PRIZE_COUNT], n = 0;
        if (g_gacha_page == GACHA_PAGE_EXCHANGE) {
            int all[GACHA_PRIZE_COUNT];
            int m = gacha_sorted_ids(all, GACHA_PRIZE_COUNT, -1);
            for (i = 0; i < m; i++)
                if (g_gacha_prizes[all[i]].rarity == GACHA_RARITY_UR)
                    ids[n++] = all[i];
        } else {
            n = gacha_sorted_ids(ids, GACHA_PRIZE_COUNT, -1);
        }
        total = n;
        if (g_gacha_sel < g_gacha_scroll) g_gacha_scroll = g_gacha_sel;
        if (g_gacha_sel >= g_gacha_scroll + 8)
            g_gacha_scroll = g_gacha_sel - 7;
        start = g_gacha_scroll;
        for (i = 0; i < 8 && start + i < total; i++) {
            int id = ids[start + i];
            const GachaPrize *p = &g_gacha_prizes[id];
            float y = GACHA_ROW_Y0 + i * GACHA_ROW_PITCH;
            int sel = start + i == g_gacha_sel;
            draw_plate(GACHA_ROW_X, y, GACHA_ROW_W, GACHA_ROW_H, sel);
            draw_text_vcenter(GACHA_ROW_X + 12, y + GACHA_ROW_H / 2.0f,
                              0.46f, gacha_rarity_color(p->rarity),
                              "%s", gacha_rarity_name(p->rarity));
            draw_text_vcenter(GACHA_ROW_X + 58, y + GACHA_ROW_H / 2.0f,
                              0.46f, sel ? COL_ACCENT : COL_WHITE,
                              "%s「%s」", gacha_kind_name(p->kind),
                              p->name);
            draw_text_vcenter(GACHA_ROW_X + 228, y + GACHA_ROW_H / 2.0f,
                              0.42f, COL_DIM_TEXT, "%s",
                              g_gacha.pickup_id == id ? "ピックアップ"
                              : gacha_is_owned(&g_gacha, id) ? "所持"
                                                             : "");
        }
        return;
    }
    if (g_gacha_page == GACHA_PAGE_COLLECTION) {
        int ids[GACHA_PRIZE_COUNT + 1];
        int n = gacha_collection_rows(ids, GACHA_PRIZE_COUNT + 1);
        int i, start;
        if (g_gacha_sel >= n) g_gacha_sel = n - 1;
        if (g_gacha_sel < g_gacha_scroll) g_gacha_scroll = g_gacha_sel;
        if (g_gacha_sel >= g_gacha_scroll + 8)
            g_gacha_scroll = g_gacha_sel - 7;
        start = g_gacha_scroll;
        for (i = 0; i < 8 && start + i < n; i++) {
            int id = ids[start + i];
            float y = GACHA_ROW_Y0 + i * GACHA_ROW_PITCH;
            int sel = start + i == g_gacha_sel;
            int equipped, owned;
            draw_plate(GACHA_ROW_X, y, GACHA_ROW_W, GACHA_ROW_H, sel);
            if (id < 0) {
                equipped = g_gacha.equip[g_gacha_kind] < 0;
                draw_text_vcenter(GACHA_ROW_X + 12,
                                  y + GACHA_ROW_H / 2.0f, 0.46f,
                                  COL_DIM_TEXT, "既定");
                draw_text_vcenter(GACHA_ROW_X + 58,
                                  y + GACHA_ROW_H / 2.0f, 0.46f,
                                  sel ? COL_ACCENT : COL_WHITE, "%s",
                                  g_gacha_kind == GACHA_KIND_VOICE
                                      ? "デフォルト"
                                  : g_gacha_kind == GACHA_KIND_TITLE
                                      ? "称号なし"
                                      : "いつもの");
                if (equipped)
                    draw_text_vcenter(GACHA_ROW_X + 228,
                                      y + GACHA_ROW_H / 2.0f, 0.42f,
                                      COL_ACCENT, "使用中");
                continue;
            }
            owned = gacha_is_owned(&g_gacha, id);
            equipped = g_gacha.equip[g_gacha_kind] == id;
            draw_text_vcenter(GACHA_ROW_X + 12, y + GACHA_ROW_H / 2.0f,
                              0.46f,
                              gacha_rarity_color(
                                  g_gacha_prizes[id].rarity),
                              "%s",
                              gacha_rarity_name(
                                  g_gacha_prizes[id].rarity));
            draw_text_vcenter(GACHA_ROW_X + 58, y + GACHA_ROW_H / 2.0f,
                              0.46f,
                              owned ? (sel ? COL_ACCENT : COL_WHITE)
                                    : COL_FAINT,
                              "%s",
                              owned ? g_gacha_prizes[id].name : "？？？");
            draw_text_vcenter(GACHA_ROW_X + 228, y + GACHA_ROW_H / 2.0f,
                              0.42f, COL_ACCENT, "%s",
                              equipped ? "使用中"
                              : owned ? "所持" : "未所持");
        }
        return;
    }
}

static void gacha_start_pull(int count)
{
    if (!gacha_pull(&g_gacha, count, g_gacha_results)) {
        snprintf(g_gacha_note, sizeof(g_gacha_note),
                 "雀玉が足りません (残高 %d玉)", g_gacha.jantama);
        play_se(SE_QUIZ_WRONG);
        return;
    }
    /* 演出の前に結果を確定保存する */
    gacha_save_file();
    g_gacha_result_count = count;
    g_gacha_anim_frame = 0;
    g_gacha_revealed = 0;
    g_gacha_page = GACHA_PAGE_ANIM;
    play_se(SE_WASH);
}

static void gacha_collection_activate(void)
{
    int ids[GACHA_PRIZE_COUNT + 1];
    int n = gacha_collection_rows(ids, GACHA_PRIZE_COUNT + 1);
    int id;
    if (g_gacha_sel < 0 || g_gacha_sel >= n) return;
    id = ids[g_gacha_sel];
    if (id < 0) {
        g_gacha.equip[g_gacha_kind] = -1;
        if (g_gacha_kind == GACHA_KIND_VOICE) g_voice_id = 0;
        gacha_apply_equip();
        gacha_save_file();
        snprintf(g_gacha_note, sizeof(g_gacha_note), "既定に戻しました");
        play_se(SE_HYOSHIGI);
        return;
    }
    if (!gacha_is_owned(&g_gacha, id)) {
        snprintf(g_gacha_note, sizeof(g_gacha_note),
                 "未所持です。ガチャで入手できます");
        play_se(SE_QUIZ_WRONG);
        return;
    }
    /* ボイスは1回目で試聴、もう一度で装備 */
    if (g_gacha_kind == GACHA_KIND_VOICE &&
        g_gacha_preview_id != id) {
        g_gacha_preview_id = id;
        if (g_se_volume > 0)
            voice_preview(g_gacha_prizes[id].voice_id);
        snprintf(g_gacha_note, sizeof(g_gacha_note),
                 "「%s」試聴中。もう一度Aで装備",
                 g_gacha_prizes[id].name);
        return;
    }
    gacha_toggle_equip(&g_gacha, id);
    gacha_apply_equip();
    gacha_save_file();
    snprintf(g_gacha_note, sizeof(g_gacha_note), "%s「%s」%s",
             gacha_kind_name(g_gacha_kind), g_gacha_prizes[id].name,
             g_gacha.equip[g_gacha_kind] == id
                 ? "を装備しました"
                 : "の装備を外しました");
    play_se(SE_HYOSHIGI);
}

static void update_gacha(u32 down, int touch_down, int tx, int ty)
{
    int row = -1;
    if (touch_down && tx >= GACHA_ROW_X && tx < GACHA_ROW_X + GACHA_ROW_W) {
        int i;
        for (i = 0; i < 8; i++) {
            float y = GACHA_ROW_Y0 + i * GACHA_ROW_PITCH;
            if (ty >= y && ty < y + GACHA_ROW_H) row = i;
        }
    }
    switch (g_gacha_page) {
    case GACHA_PAGE_MAIN: {
        if (down & KEY_B) { g_ui = UI_PLAYERS; return; }
        if (down & KEY_DUP) g_gacha_sel = (g_gacha_sel + 7) % 8;
        if (down & KEY_DDOWN) g_gacha_sel = (g_gacha_sel + 1) % 8;
        if (row >= 0) {
            if (g_gacha_sel == row) down |= KEY_A;
            else g_gacha_sel = row;
        }
        if (down & KEY_A) {
            g_gacha_note[0] = '\0';
            switch (g_gacha_sel) {
            case 0: gacha_start_pull(1); break;
            case 1: gacha_start_pull(10); break;
            case 2:
                g_gacha_page = GACHA_PAGE_LIST;
                g_gacha_sel = 0;
                g_gacha_scroll = 0;
                break;
            case 3:
                g_gacha_page = GACHA_PAGE_COLLECTION;
                g_gacha_sel = 0;
                g_gacha_scroll = 0;
                g_gacha_preview_id = -1;
                break;
            case 4: g_gacha_page = GACHA_PAGE_HOWTO; break;
            case 5:
                g_gacha_page = GACHA_PAGE_COIN;
                g_gacha_sel = 0;
                g_gacha_coin_amount = 1;
                g_gacha_coin_balance = gamecoin_balance();
                break;
            case 6:
                g_gacha_page = GACHA_PAGE_EXCHANGE;
                g_gacha_sel = 0;
                g_gacha_scroll = 0;
                break;
            default: g_ui = UI_PLAYERS; break;
            }
        }
        break;
    }
    case GACHA_PAGE_LIST: {
        if (down & KEY_B) {
            g_gacha_page = GACHA_PAGE_MAIN;
            g_gacha_sel = 2;
            return;
        }
        if (down & KEY_DUP)
            g_gacha_sel = (g_gacha_sel + GACHA_ACTIVE_PRIZE_COUNT - 1) %
                          GACHA_ACTIVE_PRIZE_COUNT;
        if (down & KEY_DDOWN)
            g_gacha_sel = (g_gacha_sel + 1) % GACHA_ACTIVE_PRIZE_COUNT;
        if (down & KEY_L)
            g_gacha_sel = g_gacha_sel >= 8 ? g_gacha_sel - 8 : 0;
        if (down & KEY_R)
            g_gacha_sel = g_gacha_sel + 8 < GACHA_ACTIVE_PRIZE_COUNT
                              ? g_gacha_sel + 8
                              : GACHA_ACTIVE_PRIZE_COUNT - 1;
        if (row >= 0 &&
            g_gacha_scroll + row < GACHA_ACTIVE_PRIZE_COUNT) {
            if (g_gacha_sel == g_gacha_scroll + row) down |= KEY_A;
            else g_gacha_sel = g_gacha_scroll + row;
        }
        if (down & KEY_A) {
            int ids[GACHA_PRIZE_COUNT];
            int n = gacha_sorted_ids(ids, GACHA_PRIZE_COUNT, -1);
            int sel_id = g_gacha_sel >= 0 && g_gacha_sel < n
                             ? ids[g_gacha_sel] : -1;
            if (sel_id >= 0 &&
                g_gacha_prizes[sel_id].rarity == GACHA_RARITY_UR) {
                g_gacha.pickup_id = sel_id;
                gacha_save_file();
                snprintf(g_gacha_note, sizeof(g_gacha_note),
                         "ピックアップを「%s」にしました",
                         g_gacha_prizes[sel_id].name);
                play_se(SE_HYOSHIGI);
            } else {
                snprintf(g_gacha_note, sizeof(g_gacha_note),
                         "ピックアップにできるのはURだけです");
            }
        }
        break;
    }
    case GACHA_PAGE_COLLECTION: {
        int ids[GACHA_PRIZE_COUNT + 1];
        int n = gacha_collection_rows(ids, GACHA_PRIZE_COUNT + 1);
        if (down & KEY_B) {
            g_gacha_page = GACHA_PAGE_MAIN;
            g_gacha_sel = 3;
            return;
        }
        if (down & (KEY_L | KEY_R)) {
            /* CPUキャラを飛ばして種類を巡回する */
            static const int kinds[5] = {
                GACHA_KIND_VOICE, GACHA_KIND_TILE, GACHA_KIND_BUTTON,
                GACHA_KIND_TITLE, GACHA_KIND_FELT
            };
            int idx = 0, i;
            for (i = 0; i < 5; i++)
                if (kinds[i] == g_gacha_kind) idx = i;
            idx = (idx + ((down & KEY_R) ? 1 : 4)) % 5;
            g_gacha_kind = kinds[idx];
            g_gacha_sel = 0;
            g_gacha_scroll = 0;
            g_gacha_preview_id = -1;
        }
        if (down & KEY_DUP) g_gacha_sel = (g_gacha_sel + n - 1) % n;
        if (down & KEY_DDOWN) g_gacha_sel = (g_gacha_sel + 1) % n;
        if (row >= 0 && g_gacha_scroll + row < n) {
            if (g_gacha_sel == g_gacha_scroll + row) down |= KEY_A;
            else {
                g_gacha_sel = g_gacha_scroll + row;
                g_gacha_preview_id = -1;
            }
        }
        if (down & KEY_A) gacha_collection_activate();
        break;
    }
    case GACHA_PAGE_HOWTO:
        if (down & (KEY_B | KEY_A) || row == 0) {
            g_gacha_page = GACHA_PAGE_MAIN;
            g_gacha_sel = 4;
        }
        break;
    case GACHA_PAGE_ANIM: {
        int want;
        g_gacha_anim_frame++;
        want = g_gacha_anim_frame < 30
                   ? 0
                   : (g_gacha_anim_frame - 30) / 22 + 1;
        if (want > g_gacha_result_count) want = g_gacha_result_count;
        while (g_gacha_revealed < want) {
            const GachaPrize *p =
                &g_gacha_prizes[g_gacha_results[g_gacha_revealed]
                                    .prize_id];
            play_se(SE_DAHAI);
            if (p->rarity >= GACHA_RARITY_SSR) play_se(SE_TAIKO);
            if (p->kind == GACHA_KIND_VOICE && g_se_volume > 0)
                voice_preview(p->voice_id);
            g_gacha_revealed++;
        }
        if (g_gacha_revealed >= g_gacha_result_count &&
            g_gacha_anim_frame > 30 + g_gacha_result_count * 22 + 30) {
            g_gacha_page = GACHA_PAGE_RESULT;
            g_gacha_sel = 0;
        }
        if (down & (KEY_A | KEY_B) || touch_down) {
            g_gacha_revealed = g_gacha_result_count;
            g_gacha_page = GACHA_PAGE_RESULT;
            g_gacha_sel = 0;
        }
        break;
    }
    case GACHA_PAGE_RESULT: {
        if (down & KEY_DUP) g_gacha_sel = (g_gacha_sel + 2) % 3;
        if (down & KEY_DDOWN) g_gacha_sel = (g_gacha_sel + 1) % 3;
        if (row >= 0 && row < 3) {
            if (g_gacha_sel == row) down |= KEY_A;
            else g_gacha_sel = row;
        }
        if (down & KEY_B) {
            g_gacha_page = GACHA_PAGE_MAIN;
            g_gacha_sel = 0;
            return;
        }
        if (down & KEY_A) {
            if (g_gacha_sel == 0) {
                g_gacha_page = GACHA_PAGE_MAIN;
                gacha_start_pull(g_gacha_result_count);
                if (g_gacha_page != GACHA_PAGE_ANIM)
                    g_gacha_sel = g_gacha_result_count == 10 ? 1 : 0;
            } else if (g_gacha_sel == 1) {
                g_gacha_page = GACHA_PAGE_COLLECTION;
                g_gacha_sel = 0;
                g_gacha_scroll = 0;
            } else {
                g_gacha_page = GACHA_PAGE_MAIN;
                g_gacha_sel = 0;
            }
        }
        break;
    }
    case GACHA_PAGE_EXCHANGE: {
        int ids[GACHA_PRIZE_COUNT], n = 0, i;
        {
            int all[GACHA_PRIZE_COUNT];
            int m = gacha_sorted_ids(all, GACHA_PRIZE_COUNT, -1);
            for (i = 0; i < m; i++)
                if (g_gacha_prizes[all[i]].rarity == GACHA_RARITY_UR)
                    ids[n++] = all[i];
        }
        if (down & KEY_B) {
            g_gacha_page = GACHA_PAGE_MAIN;
            g_gacha_sel = 6;
            return;
        }
        if (down & KEY_DUP) g_gacha_sel = (g_gacha_sel + n - 1) % n;
        if (down & KEY_DDOWN) g_gacha_sel = (g_gacha_sel + 1) % n;
        if (row >= 0 && row < n) {
            if (g_gacha_sel == row) down |= KEY_A;
            else g_gacha_sel = row;
        }
        if (down & KEY_A) {
            GachaResult r;
            if (gacha_exchange_ur(&g_gacha, ids[g_gacha_sel], &r)) {
                gacha_save_file();
                if (r.is_new)
                    snprintf(g_gacha_note, sizeof(g_gacha_note),
                             "「%s」を入手しました",
                             g_gacha_prizes[r.prize_id].name);
                else
                    snprintf(g_gacha_note, sizeof(g_gacha_note),
                             "所持済みのため +%d玉に変換しました",
                             r.refund);
                play_se(SE_TAIKO);
                if (g_gacha_prizes[r.prize_id].kind ==
                        GACHA_KIND_VOICE &&
                    g_se_volume > 0)
                    voice_preview(g_gacha_prizes[r.prize_id].voice_id);
            } else {
                snprintf(g_gacha_note, sizeof(g_gacha_note),
                         "あと%d連で交換できます",
                         GACHA_EXCHANGE_PULLS - g_gacha.exchange_pulls);
                play_se(SE_QUIZ_WRONG);
            }
        }
        break;
    }
    case GACHA_PAGE_COIN: {
        if (down & KEY_B) {
            g_gacha_page = GACHA_PAGE_MAIN;
            g_gacha_sel = 5;
            return;
        }
        if (down & KEY_DUP) g_gacha_sel = (g_gacha_sel + 2) % 3;
        if (down & KEY_DDOWN) g_gacha_sel = (g_gacha_sel + 1) % 3;
        if (down & KEY_DLEFT)
            g_gacha_coin_amount =
                g_gacha_coin_amount > 1 ? g_gacha_coin_amount - 1 : 10;
        if (down & KEY_DRIGHT)
            g_gacha_coin_amount =
                g_gacha_coin_amount < 10 ? g_gacha_coin_amount + 1 : 1;
        if (row >= 0 && row < 3) {
            if (g_gacha_sel == row) down |= KEY_A;
            else g_gacha_sel = row;
        }
        if (down & KEY_A) {
            if (g_gacha_sel == 2) {
                g_gacha_page = GACHA_PAGE_MAIN;
                g_gacha_sel = 5;
            } else if (g_gacha_sel == 1) {
                g_gacha_coin_amount =
                    g_gacha_coin_amount < 10 ? g_gacha_coin_amount + 1
                                             : 1;
            } else {
                int bal = gamecoin_balance();
                int after = -1;
                g_gacha_coin_balance = bal;
                if (bal < 0) {
                    snprintf(g_gacha_note, sizeof(g_gacha_note),
                             "コイン残高を読めませんでした");
                    play_se(SE_QUIZ_WRONG);
                } else if (bal < g_gacha_coin_amount) {
                    snprintf(g_gacha_note, sizeof(g_gacha_note),
                             "コインが足りません (残高 %d枚)", bal);
                    play_se(SE_QUIZ_WRONG);
                } else if (gamecoin_read_write(
                               bal - g_gacha_coin_amount, &after) != 0) {
                    snprintf(g_gacha_note, sizeof(g_gacha_note),
                             "交換に失敗しました (雀玉は増えていません)");
                    play_se(SE_QUIZ_WRONG);
                } else {
                    /* コイン減算の検証が済んでから雀玉を増やす */
                    g_gacha_coin_balance = after;
                    gacha_add(&g_gacha, g_gacha_coin_amount * 30);
                    gacha_save_file();
                    snprintf(g_gacha_note, sizeof(g_gacha_note),
                             "%d枚 → %d玉に交換しました (残高 %d玉)",
                             g_gacha_coin_amount,
                             g_gacha_coin_amount * 30, g_gacha.jantama);
                    play_se(SE_PAY);
                }
            }
        }
        break;
    }
    }
}


/* ---------- 隠しメニュー ---------- */
static const char *const g_hidden_items[10] = {
    "設定", "サウンドテスト", "役図鑑", "CPU観戦",
    "統計", "デバッグ表示", "雀玉", "お問い合わせ",
    "クレジット", "戻る"
};
static const char *const g_hidden_gacha_items[6] = {
    "雀玉 +1,000", "雀玉 +10,000", "雀玉 MAX",
    "ゲームコインを300枚にする", "残高を表示", "戻る"
};
static const char *const g_bias_labels[5] = {
    "自分の手の入り", "CPUの手の入り", "ドラの入り",
    "赤ドラの入り", "ツモの入り"
};
static const char *const g_bias_values[9] = {
    "最悪", "極端に悪い", "かなり悪い", "悪い", "普通",
    "良い", "かなり良い", "極端に良い", "最高"
};
/* 一覧の説明 (上画面に選択中の項目の説明を出す) */
static const char *const g_hidden_descs[10][2] = {
    { "手の入りやツモの入りを", "9段階で調整できます。" },
    { "効果音とBGMを", "その場で再生できます。" },
    { "通常役とローカル役の", "翻数を確認できます。" },
    { "CPU同士の対局を自動で進行します。", "STARTで終了します。" },
    { "1人モードの最高記録を", "難易度別に表示します。" },
    { "FPSや版などの情報を", "画面に重ねて表示します。" },
    { "雀玉とゲームコインを", "増やし放題にできます。" },
    { "バグ報告や要望を", "送るためのフォームです。" },
    { "素材とフォントの", "出典を表示します。" },
    { "人数選択へ戻ります。", "" }
};
static const char *const g_bias_descs[7] = {
    "配牌のシャンテンの良さを調整します。",
    "CPUの配牌の良さを調整します。",
    "自分の手牌に入るドラの枚数を調整します。",
    "自分の手牌に入る赤ドラを調整します。",
    "最初のツモの良さを調整します。",
    "設定をすべて普通に戻します。",
    "一覧へ戻ります。"
};
static const char *const g_sound_items[13] = {
    "打牌", "強い打牌", "手牌オープン", "リーチ", "点棒",
    "洗牌", "呑太鼓", "拍子木",
    "BGM メニュー", "BGM 対局", "BGM リーチ", "BGM 停止", "戻る"
};
/* 役図鑑の通常役 (名前と翻数) */
static const char *const g_zukan_standard[][2] = {
    { "リーチ", "1翻" }, { "一発", "1翻" }, { "門前清自摸和", "1翻" },
    { "平和", "1翻" }, { "断么九", "1翻" }, { "一盃口", "1翻" },
    { "役牌", "1翻" }, { "槍槓", "1翻" }, { "嶺上開花", "1翻" },
    { "海底摸月", "1翻" }, { "河底撈魚", "1翻" },
    { "ダブルリーチ", "2翻" }, { "三色同順", "2翻（鳴き1翻）" },
    { "一気通貫", "2翻（鳴き1翻）" }, { "混全帯么九", "2翻（鳴き1翻）" },
    { "七対子", "2翻" }, { "対々和", "2翻" }, { "三暗刻", "2翻" },
    { "混老頭", "2翻" }, { "三色同刻", "2翻" }, { "三槓子", "2翻" },
    { "小三元", "2翻" }, { "混一色", "3翻（鳴き2翻）" },
    { "純全帯么九", "3翻（鳴き2翻）" }, { "二盃口", "3翻" },
    { "清一色", "6翻（鳴き5翻）" },
    { "国士無双", "役満" }, { "四暗刻", "役満" }, { "大三元", "役満" },
    { "小四喜", "役満" }, { "大四喜", "ダブル役満" },
    { "字一色", "役満" }, { "緑一色", "役満" }, { "清老頭", "役満" },
    { "九蓮宝燈", "役満" }, { "四槓子", "役満" }, { "天和", "役満" },
    { "地和", "役満" }
};
#define ZUKAN_STD_N ((int)(sizeof(g_zukan_standard) / \
                           sizeof(g_zukan_standard[0])))
#define ZUKAN_PER_PAGE 8

static int hidden_row_count(void)
{
    switch (g_hidden_page) {
    case 1: return 7;   /* 設定5+全部普通+戻る */
    case 2: return 13;  /* サウンド */
    case 6: return 6;   /* 雀玉 */
    case 7: return 4;   /* お問い合わせ */
    default: return 10; /* 一覧 */
    }
}

/* お問い合わせ (page 7): 種類選択→本文入力→3DSから直接送信。
 * 本文はSDにも保存する (送信失敗時の控え)。 */
static int g_feedback_kind = 0;   /* 0=バグ報告 1=要望 2=その他 */
static char g_feedback_text[1024] = "";
static const char *const g_feedback_kinds[3] = {
    "バグ報告", "要望", "その他"
};
static const char *const g_feedback_items[4] = {
    "種類", "本文を入力", "送信", "戻る"
};

static void feedback_edit_text(void)
{
    SwkbdState swkbd;
    char buf[1024];
    SwkbdButton button;
    swkbdInit(&swkbd, SWKBD_TYPE_NORMAL, 2, 200);
    /* 予測変換を有効化しないと日本語キーボードで漢字変換が
     * できない (libctru: SWKBD_PREDICTIVE_INPUT は漢字入力に必須) */
    swkbdSetFeatures(&swkbd, SWKBD_PREDICTIVE_INPUT);
    swkbdSetHintText(&swkbd, "バグ報告・要望 (最大200文字)");
    if (g_feedback_text[0])
        swkbdSetInitialText(&swkbd, g_feedback_text);
    button = swkbdInputText(&swkbd, buf, sizeof(buf));
    if (button == SWKBD_BUTTON_LEFT) return;
    buf[sizeof(buf) - 1] = '\0';
    utf8_truncate_chars(buf, 200);
    snprintf(g_feedback_text, sizeof(g_feedback_text), "%s", buf);
}

static void feedback_save_sd(void)
{
    FILE *f;
    mkdir(SETTINGS_DIR, 0777);
    f = fopen("sdmc:/3ds/mahjong-3ds/requests.txt", "a");
    if (!f) return;
    fprintf(f, "[v%s][%s]\n%s\n---\n", APP_VERSION,
            g_feedback_kinds[g_feedback_kind], g_feedback_text);
    fclose(f);
}

static void hidden_activate(void)
{
    if (g_hidden_page == 0) {
        switch (g_hidden_sel) {
        case 0: g_hidden_page = 1; g_hidden_sel = 0; break;
        case 1: g_hidden_page = 2; g_hidden_sel = 0; break;
        case 2: g_hidden_page = 3; g_hidden_sel = 0; break;
        case 3:
            g_watch = 1;
            start_game();
            set_msg("CPU観戦中 (STARTで終了)");
            break;
        case 4: g_hidden_page = 4; g_hidden_sel = 0; break;
        case 5:
            g_debug_overlay = !g_debug_overlay;
            settings_save();
            break;
        case 6: g_hidden_page = 6; g_hidden_sel = 0; break;
        case 7: g_hidden_page = 7; g_hidden_sel = 0; break;
        case 8: g_hidden_page = 5; g_hidden_sel = 0; break;
        default:
            g_bgm_override = -1;
            g_ui = UI_PLAYERS;
            break;
        }
    } else if (g_hidden_page == 1) {
        if (g_hidden_sel < 5) {
            g_bias[g_hidden_sel]++;
            if (g_bias[g_hidden_sel] > 4) g_bias[g_hidden_sel] = -4;
            apply_bias();
            settings_save();
        } else if (g_hidden_sel == 5) {
            int i;
            for (i = 0; i < 5; i++) g_bias[i] = 0;
            apply_bias();
            settings_save();
        } else {
            g_hidden_page = 0;
            g_hidden_sel = 0;
        }
    } else if (g_hidden_page == 6) {
        switch (g_hidden_sel) {
        case 0:
            gacha_add(&g_gacha, 1000);
            gacha_save_file();
            play_se(SE_PAY);
            break;
        case 1:
            gacha_add(&g_gacha, 10000);
            gacha_save_file();
            play_se(SE_PAY);
            break;
        case 2:
            g_gacha.jantama = GACHA_JANTAMA_MAX;
            gacha_save_file();
            play_se(SE_TAIKO);
            break;
        case 3: {
            int after = -1;
            if (gamecoin_read_write(300, &after) == 0)
                play_se(SE_PAY);
            else
                play_se(SE_QUIZ_WRONG);
            break;
        }
        case 4:
            play_se(SE_HYOSHIGI);
            break;
        default:
            g_hidden_page = 0;
            g_hidden_sel = 6;
            break;
        }
    } else if (g_hidden_page == 7) {
        switch (g_hidden_sel) {
        case 0:
            g_feedback_kind = (g_feedback_kind + 1) % 3;
            break;
        case 1:
            feedback_edit_text();
            break;
        case 2:
            if (g_feedback_text[0] &&
                feedback_state() != FEEDBACK_SENDING) {
                feedback_save_sd();
                feedback_start(g_feedback_kinds[g_feedback_kind],
                               g_feedback_text);
            }
            break;
        default:
            g_hidden_page = 0;
            g_hidden_sel = 7;
            break;
        }
    } else if (g_hidden_page == 2) {
        if (g_hidden_sel < 8) {
            play_se((SeId)g_hidden_sel);
        } else if (g_hidden_sel == 8) g_bgm_override = BGM_MENU;
        else if (g_hidden_sel == 9) g_bgm_override = BGM_GAME;
        else if (g_hidden_sel == 10) g_bgm_override = BGM_RIICHI;
        else if (g_hidden_sel == 11) g_bgm_override = BGM_OFF;
        else {
            g_bgm_override = -1;
            g_hidden_page = 0;
            g_hidden_sel = 1;
        }
    }
}

static void draw_hidden_top(void)
{
    int i;
    draw_background(400);
    if (g_hidden_page == 3) {
        int total = ZUKAN_STD_N + MJ_LOCAL_COUNT;
        int pages = (total + ZUKAN_PER_PAGE - 1) / ZUKAN_PER_PAGE;
        if (g_hidden_zukan_page < 0) g_hidden_zukan_page = 0;
        if (g_hidden_zukan_page >= pages) g_hidden_zukan_page = pages - 1;
        draw_head_center(200, 12, 0.85f, COL_ACCENT, "役図鑑");
        draw_text_center(200, 44, 0.46f, COL_DIM_TEXT,
                         "%d / %d ページ (L・Rで送る)",
                         g_hidden_zukan_page + 1, pages);
        for (i = 0; i < ZUKAN_PER_PAGE; i++) {
            int idx = g_hidden_zukan_page * ZUKAN_PER_PAGE + i;
            float y = 68 + i * 20.0f;
            if (idx >= total) break;
            if (idx < ZUKAN_STD_N) {
                draw_text(60, y, 0.52f, COL_WHITE, "%s",
                          g_zukan_standard[idx][0]);
                draw_text(280, y, 0.52f, COL_ACCENT, "%s",
                          g_zukan_standard[idx][1]);
            } else {
                const LocalYakuDef *d = &g_local_defs[idx - ZUKAN_STD_N];
                draw_text(60, y, 0.52f, COL_WHITE, "%s", d->name);
                draw_text(280, y, 0.52f, COL_ACCENT, "%s", d->han);
            }
        }
        return;
    }
    if (g_hidden_page == 4) {
        int d;
        draw_head_center(200, 12, 0.85f, COL_ACCENT, "統計");
        draw_text(40, 52, 0.52f, COL_WHITE, "何切る");
        for (d = 0; d < 3; d++)
            draw_text(160 + d * 76, 52, 0.52f, COL_DIM_TEXT, "%s %d点",
                      g_nani_diff_names[d], g_nani_best_score[0][d]);
        draw_text(40, 80, 0.52f, COL_WHITE, "待ち牌あて");
        for (d = 0; d < 3; d++)
            draw_text(160 + d * 76, 80, 0.52f, COL_DIM_TEXT, "%s %d点",
                      g_nani_diff_names[d], g_machi_best_score[0][d]);
        for (i = 0; i < 3; i++) {
            draw_text(40, 108 + i * 28, 0.52f, COL_WHITE, "%s",
                      g_solo_names[i]);
            for (d = 0; d < 3; d++)
                draw_text(160 + d * 76, 108 + i * 28, 0.52f,
                          COL_DIM_TEXT, "%s %d点", g_nani_diff_names[d],
                          g_solo_best_score[i][d]);
        }
        draw_text_center(200, 206, 0.48f, COL_DIM_TEXT, "v%s",
                         APP_VERSION);
        return;
    }
    if (g_hidden_page == 5) {
        draw_head_center(200, 24, 1.0f, COL_ACCENT, "クレジット");
        draw_text_center(200, 62, 0.55f, COL_WHITE,
                         "3DS麻雀 v%s", APP_VERSION);
        draw_text_center(200, 92, 0.5f, COL_DIM_TEXT,
                         "牌画像: FluffyStuff (CC0)");
        draw_text_center(200, 114, 0.5f, COL_DIM_TEXT,
                         "効果音: 稿屋隆・MATSU / OpenTracks");
        draw_text_center(200, 136, 0.5f, COL_DIM_TEXT,
                         "フォント: Yuji Syuku / Shippori Mincho");
        draw_text_center(200, 158, 0.5f, COL_DIM_TEXT,
                         "BGM: 本人提供");
        draw_text_center(200, 172, 0.42f, COL_DIM_TEXT,
                         "役読み上げ: HTS Voice Mei (CC BY 3.0) / Open JTalk");
        draw_text_center(200, 186, 0.42f, COL_DIM_TEXT,
                         "VOICEVOX:ずんだもん / VOICEVOX:四国めたん");
        draw_text_center(200, 200, 0.42f, COL_DIM_TEXT,
                         "VOICEVOX:春日部つむぎ / COEIROINK:つくよみちゃん");
        draw_text_center(200, 214, 0.42f, COL_DIM_TEXT,
                         "フリー素材キャラクターつくよみちゃん (c) Rei Yumesaki");
        draw_text_center(200, 228, 0.42f, COL_DIM_TEXT,
                         "判定音: OtoLogic (CC BY 4.0)");
        return;
    }
    if (g_hidden_page == 7) {
        draw_head_center(200, 16, 0.95f, COL_ACCENT, "お問い合わせ");
        draw_text_center(200, 52, 0.48f, COL_DIM_TEXT,
                         "種類と本文を入れて送信してください。");
        draw_text_center(200, 72, 0.48f, COL_DIM_TEXT,
                         "3DSからそのまま届きます。");
        if (g_feedback_text[0]) {
            /* 本文を24文字ごとに折って最大3行 */
            char line[160];
            const char *p = g_feedback_text;
            int row;
            for (row = 0; row < 3 && *p; row++) {
                int chars = 0, bytes = 0;
                while (p[bytes] && chars < 24) {
                    bytes += utf8_len((unsigned char)p[bytes]);
                    chars++;
                }
                if (bytes >= (int)sizeof(line)) bytes = sizeof(line) - 1;
                memcpy(line, p, bytes);
                line[bytes] = '\0';
                draw_user_text_center(200, 100 + row * 20, 0.48f,
                                      COL_WHITE, "%s", line);
                p += bytes;
            }
        } else {
            draw_text_center(200, 104, 0.5f, COL_DIM_TEXT,
                             "本文はまだありません");
        }
        if (feedback_state() == FEEDBACK_DONE) {
            draw_text_center(200, 168, 0.52f, COL_ACCENT, "%s",
                             feedback_message());
            draw_text_center(200, 192, 0.72f, COL_WHITE, "%s",
                             feedback_url());
        } else if (feedback_state() != FEEDBACK_IDLE) {
            draw_text_center(200, 176, 0.52f,
                             feedback_state() == FEEDBACK_ERROR
                                 ? C2D_Color32(0xFF, 0x70, 0x70, 0xFF)
                                 : COL_DIM_TEXT,
                             "%s", feedback_message());
        }
        return;
    }
    if (g_hidden_page == 6) {
        int coin = gamecoin_balance();
        draw_head_center(200, 28, 1.0f, COL_ACCENT, "雀玉");
        draw_text_center(200, 84, 0.62f, COL_WHITE,
                         "雀玉 %d / %d", g_gacha.jantama,
                         GACHA_JANTAMA_MAX);
        if (coin >= 0)
            draw_text_center(200, 118, 0.55f, COL_DIM_TEXT,
                             "ゲームコイン %d / 300枚", coin);
        else
            draw_text_center(200, 118, 0.55f, COL_DIM_TEXT,
                             "ゲームコイン残高を読めません");
        draw_text_center(200, 152, 0.48f, COL_DIM_TEXT,
                         "増やし放題です");
        return;
    }
    draw_head_center(200, 28, 1.1f, COL_ACCENT, "麻雀");
    if (g_hidden_page == 0) {
        int sel = g_hidden_sel < 0 ? 0 : g_hidden_sel > 9 ? 9
                                                        : g_hidden_sel;
        draw_text_center(200, 88, 0.62f, COL_WHITE, "%s",
                         g_hidden_items[sel]);
        draw_text_center(200, 124, 0.5f, COL_DIM_TEXT, "%s",
                         g_hidden_descs[sel][0]);
        draw_text_center(200, 150, 0.5f, COL_DIM_TEXT, "%s",
                         g_hidden_descs[sel][1]);
    } else if (g_hidden_page == 1) {
        int sel = g_hidden_sel < 0 ? 0 : g_hidden_sel > 6 ? 6
                                                        : g_hidden_sel;
        draw_text_center(200, 88, 0.62f, COL_WHITE, "設定");
        draw_text_center(200, 124, 0.5f, COL_DIM_TEXT, "%s",
                         g_bias_descs[sel]);
        draw_text_center(200, 176, 0.48f, COL_DIM_TEXT,
                         "左右で変更・次の対局から反映");
    } else if (g_hidden_page == 2) {
        draw_text_center(200, 88, 0.62f, COL_WHITE, "サウンドテスト");
        draw_text_center(200, 124, 0.5f, COL_DIM_TEXT,
                         "効果音とBGMをその場で再生できます。");
        draw_text_center(200, 152, 0.48f, COL_DIM_TEXT, "Aで再生");
    }
}

#define HIDDEN_ROW_X 36
#define HIDDEN_ROW_W 248
#define HIDDEN_ROW_H 24
#define HIDDEN_ROW_Y0 8
#define HIDDEN_ROW_PITCH 27
/* 13行の一覧は行を詰める。文字も行高に合わせて小さくし、
 * 実測高で縦中央に置く (通常行と同じ大きさ・位置だと
 * 文字が箱の下へはみ出す。2026-12-25 本人指摘)。 */
#define HIDDEN_DENSE_ROW_H 16.0f
#define HIDDEN_DENSE_ROW_Y0 6.0f
#define HIDDEN_DENSE_ROW_PITCH 17.5f

static float hidden_row_y(int rows, int i)
{
    return rows > 8 ? HIDDEN_DENSE_ROW_Y0 + i * HIDDEN_DENSE_ROW_PITCH
                    : HIDDEN_ROW_Y0 + i * HIDDEN_ROW_PITCH;
}
static float hidden_row_h(int rows)
{
    return rows > 8 ? HIDDEN_DENSE_ROW_H : HIDDEN_ROW_H;
}

static void draw_hidden_bottom(void)
{
    int i, rows;
    draw_background(320);
    if (g_hidden_page >= 3 && g_hidden_page != 6 &&
        g_hidden_page != 7) {
        draw_plate(86, 96, 148, 44, 1);
        draw_head_center(160, 105, 0.65f, COL_ACCENT, "戻る");
        return;
    }
    rows = hidden_row_count();
    for (i = 0; i < rows; i++) {
        float rh = hidden_row_h(rows);
        float y = hidden_row_y(rows, i);
        float cy = y + rh / 2.0f;
        float scale = rows > 8 ? 0.44f : 0.52f;
        int sel = i == g_hidden_sel;
        const char *label;
        if (g_hidden_page == 0) label = g_hidden_items[i];
        else if (g_hidden_page == 7) label = g_feedback_items[i];
        else if (g_hidden_page == 6) label = g_hidden_gacha_items[i];
        else if (g_hidden_page == 1)
            label = i < 5 ? g_bias_labels[i] :
                    i == 5 ? "全部普通に戻す" : "戻る";
        else label = g_sound_items[i];
        draw_plate(HIDDEN_ROW_X, y, HIDDEN_ROW_W, rh, sel);
        draw_text_vcenter(HIDDEN_ROW_X + 14, cy, scale,
                          sel ? COL_ACCENT : COL_WHITE, "%s", label);
        if (g_hidden_page == 0 && i == 5)
            draw_text_vcenter(HIDDEN_ROW_X + 180, cy, scale,
                              COL_DIM_TEXT, "%s",
                              g_debug_overlay ? "ON" : "OFF");
        if (g_hidden_page == 1 && i < 5)
            draw_text_vcenter(HIDDEN_ROW_X + 150, cy, scale, COL_ACCENT,
                              "%s", g_bias_values[g_bias[i] + 4]);
        if (g_hidden_page == 7 && i == 0)
            draw_text_vcenter(HIDDEN_ROW_X + 150, cy, scale, COL_ACCENT,
                              "%s", g_feedback_kinds[g_feedback_kind]);
    }
}

static void update_hidden(u32 down, int touch_down, int tx, int ty)
{
    int rows = hidden_row_count();
    if (g_hidden_page >= 3 && g_hidden_page != 6 &&
        g_hidden_page != 7) {
        if (g_hidden_page == 3) {
            int total = ZUKAN_STD_N + MJ_LOCAL_COUNT;
            int pages = (total + ZUKAN_PER_PAGE - 1) / ZUKAN_PER_PAGE;
            if (down & (KEY_L | KEY_DLEFT))
                g_hidden_zukan_page =
                    (g_hidden_zukan_page + pages - 1) % pages;
            if (down & (KEY_R | KEY_DRIGHT))
                g_hidden_zukan_page = (g_hidden_zukan_page + 1) % pages;
        }
        if ((down & (KEY_B | KEY_A)) ||
            (touch_down && tx >= 86 && tx < 234 &&
             ty >= 96 && ty < 140)) {
            g_hidden_page = 0;
            g_hidden_sel = 0;
        }
        return;
    }
    if (down & KEY_B) {
        if (g_hidden_page == 0) {
            g_bgm_override = -1;
            g_ui = UI_PLAYERS;
        } else {
            g_bgm_override = -1;
            g_hidden_page = 0;
            g_hidden_sel = 0;
        }
        return;
    }
    if (down & KEY_DUP)
        g_hidden_sel = (g_hidden_sel + rows - 1) % rows;
    if (down & KEY_DDOWN)
        g_hidden_sel = (g_hidden_sel + 1) % rows;
    if (g_hidden_page == 1 && g_hidden_sel < 5 &&
        (down & (KEY_DLEFT | KEY_DRIGHT))) {
        g_bias[g_hidden_sel] += (down & KEY_DRIGHT) ? 1 : -1;
        if (g_bias[g_hidden_sel] > 4) g_bias[g_hidden_sel] = 4;
        if (g_bias[g_hidden_sel] < -4) g_bias[g_hidden_sel] = -4;
        apply_bias();
        settings_save();
    }
    if (down & KEY_A) hidden_activate();
    if (touch_down && tx >= HIDDEN_ROW_X &&
        tx < HIDDEN_ROW_X + HIDDEN_ROW_W) {
        int i;
        for (i = 0; i < rows; i++) {
            float rh = hidden_row_h(rows);
            float y = hidden_row_y(rows, i);
            if (ty >= y && ty < y + rh) {
                if (g_hidden_sel == i) hidden_activate();
                else g_hidden_sel = i;
                break;
            }
        }
    }
}


/* ---------- 17歩 ---------- */
/* 構築グリッド: 12列x3行。捨て合い候補: 11列x2行。
 * 描画とタッチ判定で同じ配置定数を共有する。 */
#define HO17_GRID_X 10.0f
#define HO17_GRID_Y 34.0f
#define HO17_GRID_W 23.0f
#define HO17_GRID_PX 25.0f
#define HO17_GRID_PY 36.0f
#define HO17_BTN_Y 150
#define HO17_BTN_H 40

static const char *ho17_loading_label(void)
{
    return g_ho17_loading == 2 ? "CPUの手牌を作っています"
           : g_ho17_loading == 3 ? "おすすめ手牌を考えています"
                                 : "配牌しています";
}
/* 読み込み中画面 (上下)。牌が跳ねるアニメーション+進捗バー。
 * 計算中も進捗コールバックから描き直すので固まって見えない。 */
static void draw_ho17_loading(float w, int top)
{
    float cx = w / 2.0f;
    int i, dots = (g_ho17_load_frame / 12) % 4;
    char buf[64];
    draw_background(w);
    draw_head_center(cx, top ? 52 : 34, 0.9f, COL_ACCENT, "17歩");
    for (i = 0; i < 3; i++) {
        float ph = (float)((g_ho17_load_frame + i * 8) % 24) / 24.0f;
        float bounce = ph < 0.5f ? ph * 2.0f : (1.0f - ph) * 2.0f;
        nani_draw_tile(cx - 42 + i * 30, (top ? 96 : 78) - bounce * 14.0f,
                       24, 4 + i * 9, 0, COL_WHITE, 0.0f);
    }
    snprintf(buf, sizeof(buf), "読み込み中%.*s", dots, "...");
    draw_head_center(cx, top ? 148 : 128, 0.72f, COL_WHITE, "%s", buf);
    draw_text_center(cx, top ? 182 : 160, 0.5f, COL_DIM_TEXT, "%s",
                     ho17_loading_label());
    if (g_ho17_load_total > 0) {
        float bw = 180.0f, bx = cx - bw / 2.0f, by = top ? 206 : 184;
        float frac = (float)g_ho17_load_done /
                     (float)g_ho17_load_total;
        if (frac < 0.0f) frac = 0.0f;
        if (frac > 1.0f) frac = 1.0f;
        C2D_DrawRectSolid(bx, by, 0.4f, bw, 8,
                          C2D_Color32(0x2A, 0x2A, 0x2A, 0xFF));
        C2D_DrawRectSolid(bx, by, 0.45f, bw * frac, 8, COL_ACCENT);
    }
}
static void ho17_progress_cb(int done, int total)
{
    if (!g_ho17_loading) return;
    g_ho17_load_done = done;
    g_ho17_load_total = total;
    g_ho17_load_frame += 4;
    se_update();
    voice_update();
    bgm_update(BGM_MENU);
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C2D_TextBufClear(g_textbuf);
    C2D_TargetClear(g_top, COL_BG_TOP);
    C2D_SceneBegin(g_top);
    draw_ho17_loading(400, 1);
    C2D_TargetClear(g_bottom, COL_BG_BOT);
    C2D_SceneBegin(g_bottom);
    draw_ho17_loading(320, 0);
    C3D_FrameEnd(0);
}
static void ho17_request_loading(int action)
{
    if (g_ho17_loading) return;
    g_ho17_loading = action;
    g_ho17_load_frame = 0;
    g_ho17_load_done = 0;
    g_ho17_load_total = 24;
    ho17_set_progress_callback(ho17_progress_cb);
}

static void ho17_new_game(void)
{
    unsigned seed = (unsigned)time(NULL) * 2654435761u +
                    (++g_seed_counter) * 40503u;
    ho17_init(&g_ho17, seed, g_ho17_first);
    g_ho17_cursor = 0;
    g_ho17_sel_cand = -1;
    g_ho17_cpu_timer = 0;
    g_ho17_scored = 0;
    play_se(SE_WASH);
}

static void enter_ho17(void)
{
    g_ho17_first = 0;
    g_ho17_score_diff = 0;
    g_ui = UI_HO17;
    ho17_request_loading(1);
}

static void ho17_after_discard(int ev)
{
    play_se(SE_DAHAI);
    g_ho17_sel_cand = -1;
    if (ev == 2 && g_ho17.winner == 1) {
        play_se(SE_DAHAI_STRONG);
        play_se_delayed(SE_TAIKO, 24);
    }
    if (g_ho17.phase == HO17_DISCARD && g_ho17.turn == 1)
        g_ho17_cpu_timer = 45;
    if (g_ho17.phase == HO17_DONE && !g_ho17_scored) {
        g_ho17_scored = 1;
        if (g_ho17.winner == 0) g_ho17_score_diff += g_ho17.win_points;
        else if (g_ho17.winner == 1)
            g_ho17_score_diff -= g_ho17.win_points;
    }
}

static void ho17_start_discard(void)
{
    if (!ho17_start(&g_ho17)) return;
    play_se(SE_RIICHI);
    g_ho17_sel_cand = -1;
    g_ho17_cursor = 0;
    if (g_ho17.turn == 1) g_ho17_cpu_timer = 60;
}

/* 選択中の13枚 (構築中) を手牌配列へ */
static int ho17_selected_hand(Ho17Tile hand[HO17_HAND])
{
    int i, n = 0;
    for (i = 0; i < HO17_POOL && n < HO17_HAND; i++)
        if (g_ho17.selected[0][i]) hand[n++] = g_ho17.pool[0][i];
    return n;
}

static void draw_ho17_top(void)
{
    int i;
    if (g_ho17_loading) { draw_ho17_loading(400, 1); return; }
    draw_background(400);
    if (g_ho17.phase == HO17_BUILD) {
        Ho17Tile hand[HO17_HAND];
        int n = ho17_selected_hand(hand);
        draw_head(24, 10, 0.9f, COL_ACCENT, "17歩");
        draw_text(110, 18, 0.52f, COL_WHITE,
                  "場風：東 自風：西 先手：%s",
                  g_ho17.first == 0 ? "あなた" : "CPU");
        draw_text(24, 48, 0.55f, COL_WHITE, "ドラ表示");
        g_next_tile_no_glow = 1;
        nani_draw_tile(110, 42, 24, g_ho17.dora_ind, 0, COL_WHITE, 0.0f);
        draw_text(150, 48, 0.55f, COL_WHITE, "選択 %d / 13枚", n);
        if (g_ho17_score_diff != 0)
            draw_text(260, 48, 0.55f, COL_PLATE_TEAL, "点差 %+d",
                      g_ho17_score_diff);
        draw_plate(24, 84, 352, 118, 0);
        if (n < HO17_HAND) {
            draw_text_center(200, 110, 0.58f, COL_WHITE,
                             "13枚選んでテンパイを作ってください");
            draw_text_center(200, 138, 0.5f, COL_DIM_TEXT,
                             "満貫以上の待ちでないとロンできません");
            draw_text_center(200, 162, 0.5f, COL_DIM_TEXT,
                             "残り21枚から17巡切り合います");
        } else {
            int sh = ho17_shanten(hand);
            if (sh > 0) {
                draw_head_center(200, 104, 0.75f, COL_BTN_RON,
                                 "%dシャンテン", sh);
                draw_text_center(200, 146, 0.52f, COL_DIM_TEXT,
                                 "このまま始めることもできます");
            } else {
                Ho17Wait waits[34];
                int wn = ho17_waits(hand, g_ho17.dora_ind, waits);
                int mg = 0;
                float x = 44;
                for (i = 0; i < wn; i++)
                    if (waits[i].mangan) mg = 1;
                draw_head_center(200, 92, 0.75f,
                                 mg ? COL_PLATE_TEAL : COL_BTN_RON,
                                 mg ? "聴牌・満貫以上" : "聴牌・満貫未満");
                for (i = 0; i < wn && i < 9; i++) {
                    nani_draw_tile(x, 128, 24, waits[i].tile, 0,
                                   COL_WHITE, 0.0f);
                    draw_text_center(x + 12, 162, 0.4f,
                                     waits[i].mangan ? COL_PLATE_TEAL
                                                     : COL_BTN_RON,
                                     "%d翻", waits[i].han);
                    draw_text_center(x + 12, 178, 0.4f, COL_DIM_TEXT,
                                     "%d点", waits[i].points);
                    x += 36;
                }
                if (wn > 9)
                    draw_text(x, 140, 0.5f, COL_DIM_TEXT, "他%d種",
                              wn - 9);
            }
        }
        draw_text_center(200, 216, 0.44f, COL_DIM_TEXT,
                         "タップで選択 / おすすめは自動で作ります");
        return;
    }
    if (g_ho17.phase == HO17_DONE) {
        int w = g_ho17.winner;
        float x;
        if (w == 2) {
            draw_head_center(200, 16, 1.0f, COL_WHITE, "流局");
            draw_text_center(200, 62, 0.55f, COL_DIM_TEXT,
                             "17歩切り終えました");
        } else {
            draw_head_center(200, 12, 1.0f,
                             w == 0 ? COL_PLATE_TEAL : COL_BTN_RON,
                             w == 0 ? "ロン" : "CPU ロン");
            draw_text_center(200, 54, 0.58f, COL_WHITE, "%d点",
                             g_ho17.win_points);
        }
        /* 和了手牌 (流局時は自分の手牌) + 和了牌。
         * 流局時は和了牌がないぶん、下のCPU手牌 (x=40) と左端を
         * 揃える。和了時は和了牌込みの幅で x=34。 */
        {
            int p = (w == 1) ? 1 : 0;
            x = (w == 2) ? 40 : 34;
            for (i = 0; i < HO17_HAND; i++) {
                nani_draw_tile(x, 84, 21, g_ho17.hand[p][i].tile,
                               g_ho17.hand[p][i].red, COL_WHITE, 0.0f);
                x += 21;
            }
            if (w != 2) {
                x += 8;
                nani_draw_tile(x, 80, 24, g_ho17.win_tile.tile,
                               g_ho17.win_tile.red, COL_ACCENT, 0.35f);
            }
        }
        if (w != 2) {
            /* 役一覧 (2列) */
            int col, row;
            for (i = 0; i < g_ho17.win_result.yaku_count && i < 12; i++) {
                col = i / 6; row = i % 6;
                draw_text_fit(40 + col * 190, 126 + row * 17, 150,
                              0.46f, COL_WHITE,
                              g_ho17.win_result.yaku[i].name);
                draw_text(160 + col * 190, 126 + row * 17, 0.46f,
                          COL_ACCENT, "%d翻",
                          g_ho17.win_result.yaku[i].han);
            }
            draw_text(40, 126 + 6 * 17, 0.46f, COL_DIM_TEXT,
                      "ドラ%d 裏ドラ%d 赤%d",
                      g_ho17.win_result.dora_count,
                      g_ho17.win_result.ura_count,
                      g_ho17.win_result.aka_count);
            draw_text(240, 126 + 6 * 17, 0.46f, COL_DIM_TEXT,
                      "裏ドラ表示");
            nani_draw_tile(330, 122 + 6 * 17, 18, g_ho17.ura_ind, 0,
                           COL_WHITE, 0.0f);
        } else {
            /* 流局: 相手の手牌公開 */
            draw_text(40, 126, 0.5f, COL_DIM_TEXT, "CPUの手牌");
            x = 40;
            for (i = 0; i < HO17_HAND; i++) {
                nani_draw_tile(x, 150, 21, g_ho17.hand[1][i].tile,
                               g_ho17.hand[1][i].red, COL_WHITE, 0.0f);
                x += 21;
            }
            if (g_ho17.furiten[0])
                draw_text(40, 192, 0.5f, COL_BTN_RON,
                          "あなたはフリテンでした");
            if (g_ho17.furiten[1])
                draw_text(220, 192, 0.5f, COL_DIM_TEXT,
                          "CPUはフリテンでした");
        }
        return;
    }
    /* 捨て合い */
    {
        int step = g_ho17.river_n[g_ho17.first] + 1;
        float x, y;
        if (step > HO17_STEPS) step = HO17_STEPS;
        /* CPU 裏向き手牌 */
        x = 62;
        for (i = 0; i < HO17_HAND; i++) {
            machi_draw_tile_rot(x, 4, 18, 0, 0, 3.14159265f);
            x += 18;
        }
        draw_text(330, 8, 0.48f, COL_DIM_TEXT, "CPU");
        if (g_ho17.furiten[1])
            draw_text(330, 26, 0.44f, COL_BTN_RON, "フリテン");
        /* CPU 河 (180度回転、6枚x3列) */
        for (i = 0; i < g_ho17.river_n[1]; i++) {
            int col = i % 6, row = i / 6;
            float rx = 200 + (2.5f - col) * 22.0f - 10;
            float ry = 34 + row * 28.0f;
            machi_draw_tile_rot(rx, ry, 20, g_ho17.river[1][i].tile,
                                1, 3.14159265f);
            if (g_ho17.river[1][i].red)
                draw_text_center(rx + 10, ry + 24, 0.34f, COL_BTN_RON,
                                 "赤");
        }
        /* 中央 */
        draw_plate(150, 122, 100, 40, 1);
        draw_head_center(200, 128, 0.7f, COL_ACCENT, "%d / 17歩", step);
        draw_text(24, 128, 0.5f, COL_WHITE, "ドラ");
        g_next_tile_no_glow = 1;
        nani_draw_tile(62, 122, 22, g_ho17.dora_ind, 0, COL_WHITE, 0.0f);
        draw_text(292, 128, 0.5f,
                  g_ho17.turn == 0 ? COL_PLATE_TEAL : COL_DIM_TEXT,
                  g_ho17.phase == HO17_RON_PROMPT ? "ロンできます"
                  : g_ho17.turn == 0 ? "あなたの番" : "CPUの番");
        if (g_ho17.furiten[0])
            draw_text(292, 146, 0.48f, COL_BTN_RON, "フリテン");
        /* 自分の河 */
        for (i = 0; i < g_ho17.river_n[0]; i++) {
            int col = i % 6, row = i / 6;
            x = 200 + (col - 2.5f) * 22.0f - 10;
            y = 168 + row * 24.0f;
            nani_draw_tile(x, y, 18, g_ho17.river[0][i].tile,
                           g_ho17.river[0][i].red, COL_WHITE, 0.0f);
        }
        /* 自分の待ち */
        {
            Ho17Wait waits[34];
            int wn = ho17_waits(g_ho17.hand[0], g_ho17.dora_ind, waits);
            draw_text(16, 172, 0.48f, COL_DIM_TEXT, "待ち");
            x = 16;
            for (i = 0; i < wn && i < 6; i++) {
                nani_draw_tile(x, 192, 18, waits[i].tile, 0,
                               waits[i].mangan ? COL_WHITE
                                               : C2D_Color32(0x40, 0x40,
                                                             0x40, 0xFF),
                               waits[i].mangan ? 0.0f : 0.6f);
                x += 20;
            }
            if (wn == 0)
                draw_text(16, 196, 0.46f, COL_BTN_RON, "ノーテン");
        }
        draw_text(330, 196, 0.46f, COL_DIM_TEXT, "点差 %+d",
                  g_ho17_score_diff);
    }
}

static void draw_ho17_bottom(void)
{
    int i;
    if (g_ho17_loading) { draw_ho17_loading(320, 0); return; }
    draw_background(320);
    if (g_ho17.phase == HO17_BUILD) {
        int n = ho17_selected_count(&g_ho17, 0);
        draw_head_center(160, 6, 0.65f, COL_ACCENT,
                         "手牌を作る (%d/13)", n);
        for (i = 0; i < HO17_POOL; i++) {
            int col = i % 12, row = i / 12;
            float x = HO17_GRID_X + col * HO17_GRID_PX;
            float y = HO17_GRID_Y + row * HO17_GRID_PY;
            int sel = g_ho17.selected[0][i];
            if (sel) y -= 4;
            nani_draw_tile(x, y, HO17_GRID_W, g_ho17.pool[0][i].tile,
                           g_ho17.pool[0][i].red,
                           sel ? COL_ACCENT
                               : C2D_Color32(0x38, 0x38, 0x38, 0xFF),
                           sel ? 0.3f : 0.55f);
            if (sel)
                machi_draw_check(x + HO17_GRID_W - 11, y + 1, 10,
                                 COL_PLATE_TEAL);
            if (i == g_ho17_cursor) {
                C2D_DrawTriangle(x + HO17_GRID_W / 2.0f, y - 3,
                                 COL_ACCENT, x + 4, y - 11, COL_ACCENT,
                                 x + HO17_GRID_W - 4, y - 11,
                                 COL_ACCENT, 0.5f);
            }
        }
        draw_plate(16, HO17_BTN_Y, 140, HO17_BTN_H, 0);
        draw_head_center(86, HO17_BTN_Y + 8, 0.62f, COL_WHITE,
                         "おすすめ");
        draw_plate(164, HO17_BTN_Y, 140, HO17_BTN_H, n == HO17_HAND);
        draw_head_center(234, HO17_BTN_Y + 8, 0.62f,
                         n == HO17_HAND ? COL_ACCENT : COL_DIM_TEXT,
                         "この手で開始");
        draw_text_center(160, 202, 0.44f, COL_DIM_TEXT,
                         "タップで選択・解除 / B: 戻る");
        return;
    }
    if (g_ho17.phase == HO17_DONE) {
        draw_head_center(160, 30, 0.85f, COL_ACCENT,
                         g_ho17.winner == 0 ? "勝ち" :
                         g_ho17.winner == 1 ? "負け" : "引き分け");
        draw_text_center(160, 72, 0.58f, COL_WHITE, "通算点差 %+d",
                         g_ho17_score_diff);
        draw_plate(16, 116, 140, 44, 1);
        draw_head_center(86, 125, 0.65f, COL_ACCENT, "もう1局");
        draw_plate(164, 116, 140, 44, 0);
        draw_head_center(234, 125, 0.65f, COL_WHITE, "モード選択");
        draw_text_center(160, 182, 0.44f, COL_DIM_TEXT,
                         "A: もう1局 (先手交替) / B: 戻る");
        return;
    }
    /* 捨て合い: 候補グリッド + 固定手牌 */
    draw_head(12, 4, 0.6f, COL_ACCENT, "捨て牌候補");
    draw_text(200, 8, 0.46f, COL_DIM_TEXT, "2回タップで切る");
    for (i = 0; i < HO17_CAND; i++) {
        int col = i % 11, row = i / 11;
        float x = 14 + col * 27.0f;
        float y = 30 + row * 38.0f;
        int used = g_ho17.cand_used[0][i];
        int sel = (i == g_ho17_sel_cand);
        if (sel) y -= 5;
        nani_draw_tile(x, y, 24, g_ho17.cand[0][i].tile,
                       g_ho17.cand[0][i].red,
                       used ? C2D_Color32(0x28, 0x28, 0x28, 0xFF)
                            : sel ? COL_ACCENT : COL_WHITE,
                       used ? 0.75f : sel ? 0.35f : 0.0f);
        if (used)
            machi_draw_cross(x + 6, y + 9, 12, COL_BTN_RON);
        if (i == g_ho17_cursor && g_ho17.turn == 0 &&
            g_ho17.phase == HO17_DISCARD) {
            C2D_DrawTriangle(x + 12, y - 3, COL_ACCENT, x + 4, y - 11,
                             COL_ACCENT, x + 20, y - 11, COL_ACCENT,
                             0.5f);
        }
    }
    /* 固定手牌 */
    {
        float x = 24;
        draw_text(12, 112, 0.48f, COL_DIM_TEXT, "手牌 (固定)");
        for (i = 0; i < HO17_HAND; i++) {
            nani_draw_tile(x, 132, 20, g_ho17.hand[0][i].tile,
                           g_ho17.hand[0][i].red, COL_WHITE, 0.0f);
            x += 20;
        }
    }
    if (g_ho17.phase == HO17_RON_PROMPT) {
        draw_plate(30, 170, 260, 58, 1);
        draw_head_center(160, 176, 0.7f, COL_BTN_RON, "ロンできます");
        draw_plate(48, 200, 100, 24, 1);
        draw_text_center(98, 203, 0.55f, COL_ACCENT, "ロン (A)");
        draw_plate(172, 200, 100, 24, 0);
        draw_text_center(222, 203, 0.55f, COL_WHITE, "見送り (B)");
    } else {
        draw_text_center(160, 172, 0.5f, COL_DIM_TEXT,
                         g_ho17.turn == 0
                             ? "切る牌を選んでください"
                             : "CPUが考えています");
        if (g_ho17.furiten[0])
            draw_text_center(160, 194, 0.52f, COL_BTN_RON,
                             "フリテン (ロンできません)");
    }
}

static void update_ho17(u32 down, int touch_down, int tx, int ty)
{
    int i;
    if (g_ho17_loading) {
        /* 読み込み中画面を数フレーム見せてから重い計算を実行する */
        g_ho17_load_frame++;
        if (g_ho17_load_frame >= 4) {
            int action = g_ho17_loading;
            if (action == 1) ho17_new_game();
            else if (action == 2) ho17_start_discard();
            else { ho17_recommend(&g_ho17); play_se(SE_HYOSHIGI); }
            g_ho17_loading = 0;
            ho17_set_progress_callback(NULL);
        }
        return;
    }
    if (g_ho17.phase == HO17_BUILD) {
        if (down & KEY_B) { g_ui = UI_MODES; return; }
        if (down & KEY_DLEFT)
            g_ho17_cursor = (g_ho17_cursor + HO17_POOL - 1) % HO17_POOL;
        if (down & KEY_DRIGHT)
            g_ho17_cursor = (g_ho17_cursor + 1) % HO17_POOL;
        if (down & KEY_DUP)
            g_ho17_cursor = (g_ho17_cursor + HO17_POOL - 12) % HO17_POOL;
        if (down & KEY_DDOWN)
            g_ho17_cursor = (g_ho17_cursor + 12) % HO17_POOL;
        if (down & KEY_A) ho17_toggle(&g_ho17, g_ho17_cursor);
        if (down & KEY_X) ho17_request_loading(3);
        if ((down & KEY_START) &&
                ho17_selected_count(&g_ho17, 0) == HO17_HAND)
                ho17_request_loading(2);
        if (touch_down) {
            if (tx >= 16 && tx < 156 && ty >= HO17_BTN_Y &&
                ty < HO17_BTN_Y + HO17_BTN_H) {
                ho17_request_loading(3);
            } else if (tx >= 164 && tx < 304 && ty >= HO17_BTN_Y &&
                       ty < HO17_BTN_Y + HO17_BTN_H) {
                if (ho17_selected_count(&g_ho17, 0) == HO17_HAND)
                    ho17_request_loading(2);
            } else {
                for (i = 0; i < HO17_POOL; i++) {
                    int col = i % 12, row = i / 12;
                    float x = HO17_GRID_X + col * HO17_GRID_PX;
                    float y = HO17_GRID_Y + row * HO17_GRID_PY;
                    float h = HO17_GRID_W * TILE_IMG_H / TILE_IMG_W;
                    if (tx >= x && tx < x + HO17_GRID_W &&
                        ty >= y - 6 && ty < y + h) {
                        g_ho17_cursor = i;
                        ho17_toggle(&g_ho17, i);
                    }
                }
            }
        }
        return;
    }
    if (g_ho17.phase == HO17_DONE) {
        if ((down & KEY_A) ||
            (touch_down && tx >= 16 && tx < 156 &&
             ty >= 116 && ty < 160)) {
            g_ho17_first ^= 1;
            ho17_request_loading(1);
        } else if ((down & KEY_B) ||
                   (touch_down && tx >= 164 && tx < 304 &&
                    ty >= 116 && ty < 160)) {
            g_ui = UI_MODES;
        }
        return;
    }
    if (g_ho17.phase == HO17_RON_PROMPT) {
        if ((down & KEY_A) ||
            (touch_down && tx >= 48 && tx < 148 &&
             ty >= 200 && ty < 224)) {
            ho17_player_ron(&g_ho17);
            play_se(SE_DAHAI_STRONG);
            play_se_delayed(SE_TAIKO, 24);
            if (!g_ho17_scored) {
                g_ho17_scored = 1;
                g_ho17_score_diff += g_ho17.win_points;
            }
        } else if ((down & KEY_B) ||
                   (touch_down && tx >= 172 && tx < 272 &&
                    ty >= 200 && ty < 224)) {
            ho17_player_pass(&g_ho17);
            if (g_ho17.phase == HO17_DISCARD && g_ho17.turn == 1)
                g_ho17_cpu_timer = 45;
            if (g_ho17.phase == HO17_DONE && !g_ho17_scored)
                g_ho17_scored = 1;
        }
        return;
    }
    /* 捨て合い */
    if (g_ho17.turn == 1) {
        if (g_ho17_cpu_timer > 0) {
            g_ho17_cpu_timer--;
        } else {
            int idx = ho17_cpu_choose(&g_ho17);
            if (idx >= 0) ho17_after_discard(ho17_discard(&g_ho17, idx));
        }
        return;
    }
    if (down & KEY_DLEFT)
        g_ho17_cursor = (g_ho17_cursor + HO17_CAND - 1) % HO17_CAND;
    if (down & KEY_DRIGHT)
        g_ho17_cursor = (g_ho17_cursor + 1) % HO17_CAND;
    if (down & KEY_DUP)
        g_ho17_cursor = (g_ho17_cursor + HO17_CAND - 11) % HO17_CAND;
    if (down & KEY_DDOWN)
        g_ho17_cursor = (g_ho17_cursor + 11) % HO17_CAND;
    if (down & KEY_A) {
        if (g_ho17.cand_used[0][g_ho17_cursor]) {
            /* 使用済みは無反応 */
        } else if (g_ho17_sel_cand == g_ho17_cursor) {
            ho17_after_discard(ho17_discard(&g_ho17, g_ho17_cursor));
        } else {
            g_ho17_sel_cand = g_ho17_cursor;
        }
    }
    if (touch_down) {
        for (i = 0; i < HO17_CAND; i++) {
            int col = i % 11, row = i / 11;
            float x = 14 + col * 27.0f;
            float y = 30 + row * 38.0f;
            float h = 24 * TILE_IMG_H / TILE_IMG_W;
            if (tx >= x && tx < x + 24 && ty >= y - 6 && ty < y + h) {
                g_ho17_cursor = i;
                if (g_ho17.cand_used[0][i]) {
                    /* 使用済みは無反応 */
                } else if (g_ho17_sel_cand == i) {
                    ho17_after_discard(ho17_discard(&g_ho17, i));
                } else {
                    g_ho17_sel_cand = i;
                }
            }
        }
    }
}




/* ---------- 3人・4人通常対局 ---------- */
static MjmGame g_multi;
static int g_multi_players = 4;
static int g_multi_selected = -1;
static int g_multi_timer = 0;
static int g_multi_result_timer = 0;
static int g_multi_income_counted = 0; /* この局の雀玉付与済みか */
static int g_multi_riichi_select = 0;
static int g_multi_open_select = 0;
static char g_multi_msg[128] = "";

static const char *multi_player_name(int p)
{
    if (p == 0) return "あなた";
    if (g_multi.players == 3) return p == 1 ? "CPU下家" : "CPU上家";
    return p == 1 ? "CPU下家" : p == 2 ? "CPU対面" : "CPU上家";
}
static void __attribute__((format(printf, 1, 2))) multi_set_msg(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(g_multi_msg, sizeof(g_multi_msg), fmt, ap);
    va_end(ap);
}
static void multi_action_msg(void)
{
    const char *name = multi_player_name(g_multi.last_actor);
    const char *tile = g_multi.last_tile >= 0
                           ? sim_tile_name(g_multi.last_tile) : "";
    switch (g_multi.last_action) {
    case MJM_ACT_DISCARD:
        multi_set_msg("%s: %sを捨てた", name, tile); break;
    case MJM_ACT_RIICHI:
        multi_set_msg("%sが%sリーチ！ %sを捨てた", name,
                      g_multi.open_riichi[g_multi.last_actor]
                          ? (g_multi.double_riichi[g_multi.last_actor]
                                 ? "オープンダブル" : "オープン")
                          : (g_multi.double_riichi[g_multi.last_actor]
                                 ? "ダブル" : ""),
                      tile);
        play_se_delayed(SE_RIICHI, 12);
        play_call_voice(g_multi.last_actor,
                        g_multi.open_riichi[g_multi.last_actor]
                            ? (g_multi.double_riichi[g_multi.last_actor]
                                   ? "オープンダブルリーチ"
                                   : "オープンリーチ")
                            : (g_multi.double_riichi[g_multi.last_actor]
                                   ? "ダブルリーチ" : "リーチ"));
        break;
    case MJM_ACT_PON:
        multi_set_msg("%sがポン！ %s", name, tile);
        play_call_voice(g_multi.last_actor, "ポン"); break;
    case MJM_ACT_CHI:
        multi_set_msg("%sがチー！ %s", name, tile);
        play_call_voice(g_multi.last_actor, "チー"); break;
    case MJM_ACT_KAN: {
        const char *kind = "カン";
        int i;
        for (i = 0; i < g_multi.meld_count[g_multi.last_actor]; i++) {
            const MjmMeld *m = &g_multi.melds[g_multi.last_actor][i];
            if (m->tile != g_multi.last_tile) continue;
            if (m->added_kan) kind = "加槓";
            else if (m->kind == SIM_MELD_KAN_CLOSED) kind = "暗槓";
            else if (m->kind == SIM_MELD_KAN_OPEN) kind = "大明槓";
        }
        multi_set_msg("%sが%s！ %s", name, kind, tile);
        play_call_voice(g_multi.last_actor, "カン");
        break;
    }
    case MJM_ACT_KITA:
        multi_set_msg("%sが北を抜いた", name);
        play_call_voice(g_multi.last_actor, "北抜き"); /* 「ペイ」 */
        break;
    case MJM_ACT_RON: multi_set_msg("ロン！"); break;
    case MJM_ACT_TSUMO: multi_set_msg("%sのツモ！", name); break;
    case MJM_ACT_RYUUKYOKU: multi_set_msg("流局"); break;
    default: break;
    }
    if (g_multi.last_action == MJM_ACT_DISCARD ||
        g_multi.last_action == MJM_ACT_RIICHI ||
        g_multi.last_action == MJM_ACT_PON ||
        g_multi.last_action == MJM_ACT_CHI ||
        g_multi.last_action == MJM_ACT_KITA)
        play_se(SE_DAHAI);
    else if (g_multi.last_action == MJM_ACT_KAN ||
             g_multi.last_action == MJM_ACT_RON ||
             g_multi.last_action == MJM_ACT_TSUMO)
        play_se(SE_DAHAI_STRONG);
}
static void start_multi_game(void)
{
    MjmRules rules;
    memset(&rules, 0, sizeof(rules));
    rules.players = g_multi_players;
    rules.naki = g_naki_nashi ? MJG_NAKI_NASHI : g_rule_naki;
    rules.dora_display = g_rule_dora;
    rules.aka_per_suit = g_aka_count > 2 ? 2 : g_aka_count;
    rules.aotenjou = g_aotenjou;
    rules.shibari = g_rule_shibari;
    rules.match_length = g_rule_length;
    rules.tobi_nashi = g_rule_tobi_nashi;
    rules.dora_growth = g_rule_dora_growth;
    rules.shugi = g_rule_shugi;
    rules.cpu_level = g_cpu_level;
    rules.kita = g_rule_kita;
    rules.local_yaku_mask = g_local_yaku_mask;
    rules.custom = g_custom_yaku;
    rules.custom_count = g_custom_count;
    mjm_setup(&g_multi, &rules, next_seed());
    g_last_players = g_multi_players;
    settings_save();
    g_ui = UI_MULTI;
    g_multi_selected = -1;
    g_multi_timer = 0;
    g_multi_result_timer = 0;
    g_multi_income_counted = 0;
    g_multi_riichi_select = 0;
    play_se(SE_WASH);
    g_fx_frame = g_fx_yaku_frame = g_fx_total = 0;
    g_fx_count_start = -1;
    multi_set_msg("対局開始！ あなたは親");
}
static void multi_next_round(void)
{
    /* 次局へ設定の現在値を反映 */
    g_multi.rules.naki = g_naki_nashi ? MJG_NAKI_NASHI : g_rule_naki;
    g_multi.rules.dora_display = g_rule_dora;
    g_multi.rules.aka_per_suit = g_aka_count > 2 ? 2 : g_aka_count;
    g_multi.rules.aotenjou = g_aotenjou;
    g_multi.rules.shibari = g_rule_shibari;
    g_multi.rules.match_length = g_rule_length;
    g_multi.rules.tobi_nashi = g_rule_tobi_nashi;
    g_multi.rules.dora_growth = g_rule_dora_growth;
    g_multi.rules.shugi = g_rule_shugi;
    g_multi.rules.cpu_level = g_cpu_level;
    g_multi.rules.kita = g_rule_kita;
    g_multi.rules.local_yaku_mask = g_local_yaku_mask;
    g_multi.rules.custom = g_custom_yaku;
    g_multi.rules.custom_count = g_custom_count;
    mjm_next_round(&g_multi, next_seed());
    g_ui = UI_MULTI;
    g_multi_selected = -1;
    g_multi_timer = 0;
    g_multi_result_timer = 0;
    g_multi_income_counted = 0;
    g_multi_riichi_select = 0;
    g_fx_frame = g_fx_yaku_frame = g_fx_total = 0;
    g_fx_count_start = -1;
    play_se(SE_WASH);
    multi_set_msg("対局開始！ あなたは%s",
                  g_multi.dealer == 0 ? "親" : "子");
}
static int multi_hand_list(MjmTile out[14])
{
    int counts[34], red_left = g_multi.hand_red[0], n = 0, i, k;
    memcpy(counts, g_multi.hand[0], sizeof(counts));
    if (g_multi.phase == MJM_PHASE_DISCARD && g_multi.turn == 0 &&
        g_multi.drawn_tile >= 0) {
        counts[g_multi.drawn_tile]--;
        if (g_multi.drawn_red) red_left--;
    }
    for (i = 0; i < 34; i++)
        for (k = 0; k < counts[i] && n < 14; k++) {
            out[n].tile = i;
            out[n].red = (i % 9 == 4 && i < 27 && red_left > 0) ? 1 : 0;
            if (out[n].red) red_left--;
            n++;
        }
    if (g_multi.phase == MJM_PHASE_DISCARD && g_multi.turn == 0 &&
        g_multi.drawn_tile >= 0 && n < 14) {
        out[n].tile = g_multi.drawn_tile;
        out[n].red = g_multi.drawn_red;
        n++;
    }
    return n;
}
static void multi_player_discard(void)
{
    MjmTile list[14];
    int n = multi_hand_list(list), tile;
    if (g_multi.phase != MJM_PHASE_DISCARD || g_multi.turn != 0) return;
    if (g_multi_selected < 0 || g_multi_selected >= n) return;
    tile = list[g_multi_selected].tile;
    if (g_multi_riichi_select) {
        int out[34];
        mjm_riichi_discards(&g_multi, out);
        if (!out[tile]) {
            multi_set_msg("その牌ではリーチできません");
            return;
        }
        if (mjm_declare_riichi(&g_multi, tile, g_multi_open_select)) {
            g_multi_riichi_select = 0;
            g_multi_open_select = 0;
            g_multi_selected = -1;
            multi_action_msg();
        }
        return;
    }
    if (mjm_discard(&g_multi, tile)) {
        g_multi_selected = -1;
        multi_action_msg();
    } else if (g_multi.riichi[0]) {
        multi_set_msg("リーチ中はツモ切りだけです");
    } else if (g_multi.forbidden_mask & (1ULL << tile)) {
        multi_set_msg("食い替えはできません");
    }
}
typedef struct { int action; int chi_start; int img;
                 const char *label; char chi_digits[8];
                 float x, y, w, h; } MultiBtn;
static int multi_call_buttons(MultiBtn *btns, int cap)
{
    int n = 0, i;
    float total = 0, x;
    if ((g_multi.call_options & MJM_CALL_RON) && n < cap) {
        btns[n].action = MJM_CALL_RON; btns[n].chi_start = -1;
        btns[n].img = BTN_IMG_RON; btns[n].label = "ロン";
        btns[n].chi_digits[0] = '\0'; n++;
    }
    if ((g_multi.call_options & MJM_CALL_PON) && n < cap) {
        btns[n].action = MJM_CALL_PON; btns[n].chi_start = -1;
        btns[n].img = BTN_IMG_PON; btns[n].label = "ポン";
        btns[n].chi_digits[0] = '\0'; n++;
    }
    if (g_multi.call_options & MJM_CALL_CHI)
        for (i = 0; i < g_multi.chi_count && n < cap; i++) {
            btns[n].action = MJM_CALL_CHI;
            btns[n].chi_start = g_multi.chi_starts[i];
            btns[n].img = BTN_IMG_CHI; btns[n].label = "チー";
            btns[n].chi_digits[0] = '\0';
            if (g_multi.chi_count > 1) {
                btns[n].chi_digits[0] = '1' + g_multi.chi_starts[i] % 9;
                btns[n].chi_digits[1] = '2' + g_multi.chi_starts[i] % 9;
                btns[n].chi_digits[2] = '3' + g_multi.chi_starts[i] % 9;
                btns[n].chi_digits[3] = '\0';
            }
            n++;
        }
    if ((g_multi.call_options & MJM_CALL_KAN) && n < cap) {
        btns[n].action = MJM_CALL_KAN; btns[n].chi_start = -1;
        btns[n].img = BTN_IMG_KAN; btns[n].label = "カン";
        btns[n].chi_digits[0] = '\0'; n++;
    }
    if (n < cap) {
        btns[n].action = 0; btns[n].chi_start = -1;
        btns[n].img = BTN_IMG_SKIP; btns[n].label = "見送る";
        btns[n].chi_digits[0] = '\0'; n++;
    }
    for (i = 0; i < n; i++) {
        if (btns[i].img < 0 || btns[i].img >= 12)
            btns[i].img = BTN_IMG_SKIP;
        total += btn_img_w[btns[i].img];
    }
    if (n > 0) total += 4.0f * (n - 1);
    {
        float scale = total > 304.0f ? 304.0f / total : 1.0f;
        x = (320.0f - total * scale) / 2.0f;
        for (i = 0; i < n; i++) {
            btns[i].w = btn_img_w[btns[i].img] * scale;
            btns[i].h = btn_img_h[btns[i].img] * scale;
            btns[i].x = x;
            btns[i].y = 8.0f + (42.0f - btns[i].h) / 2.0f;
            x += btns[i].w + 4.0f * scale;
        }
    }
    return n;
}
/* 捨て牌番のアクションボタン列 (ツモ/リーチ/カン[/北抜き])。
 * 描画とタッチ判定で同じ配置を使う。北抜きがある3人対局では
 * 4つを上段 (y8..50) に一様縮小して並べ、アシストパネル
 * (x92..312, y54..166) には重ねない。北抜きが無い時は
 * 従来どおりの配置 (8 / 112 / 224) のまま。 */
enum { MULTI_ACT_TSUMO = 1, MULTI_ACT_RIICHI, MULTI_ACT_KAN,
       MULTI_ACT_KITA };
static int multi_action_buttons(MultiBtn *btns, int cap)
{
    int n = 0, i;
    int kita = g_multi.players == 3 && g_multi.rules.kita;
    static const struct { int action; int img; const char *label; }
        defs[4] = {
            { MULTI_ACT_TSUMO, BTN_IMG_TSUMO, "ツモ" },
            { MULTI_ACT_RIICHI, BTN_IMG_RIICHI, "リーチ" },
            { MULTI_ACT_KAN, BTN_IMG_KAN, "カン" },
            { MULTI_ACT_KITA, BTN_IMG_KITA, "北抜き" },
        };
    for (i = 0; i < (kita ? 4 : 3) && n < cap; i++) {
        btns[n].action = defs[i].action;
        btns[n].chi_start = -1;
        btns[n].img = defs[i].img;
        btns[n].label = defs[i].label;
        btns[n].chi_digits[0] = '\0';
        n++;
    }
    if (!kita) {
        static const float xs[3] = { 8.0f, 112.0f, 224.0f };
        for (i = 0; i < n; i++) {
            btns[i].x = xs[i];
            btns[i].y = 8.0f;
            btns[i].w = btn_img_w[btns[i].img];
            btns[i].h = btn_img_h[btns[i].img];
        }
        return n;
    }
    {
        float total = 0, scale, x;
        for (i = 0; i < n; i++) total += btn_img_w[btns[i].img];
        total += 4.0f * (n - 1);
        scale = total > 304.0f ? 304.0f / total : 1.0f;
        x = (320.0f - total * scale) / 2.0f;
        for (i = 0; i < n; i++) {
            btns[i].w = btn_img_w[btns[i].img] * scale;
            btns[i].h = btn_img_h[btns[i].img] * scale;
            btns[i].x = x;
            btns[i].y = 8.0f + (42.0f - btns[i].h) / 2.0f;
            x += btns[i].w + 4.0f * scale;
        }
    }
    return n;
}
static void update_multi(u32 down, int touch_down, int tx, int ty)
{
    MjmTile list[14];
    int n;
    if (g_multi.phase == MJM_PHASE_OVER) {
        /* 和了/流局の宣言を少し見せてから結果演出へ (2人対局と同じ) */
        if (++g_multi_result_timer > 18) {
            int p, rows = 0;
            if (!g_multi_income_counted) {
                g_multi_income_counted = 1;
                if (g_multi.winner_mask & 1) {
                    if (g_multi.results[0].yakuman_count > 0)
                        gacha_gain(500, "役満和了");
                    else if (g_multi.results[0].han >= 5)
                        gacha_gain(50, "満貫以上の和了");
                } else if (g_multi.nagashi[0]) {
                    gacha_gain(50, "流し満貫");
                }
            }
            play_se(SE_OPEN);
            if (g_multi.winner_mask != 0) {
                play_se_delayed(SE_TAIKO, 24);
                play_se_delayed(SE_PAY, 72);
            }
            for (p = 0; p < g_multi.players; p++) {
                static ResultRow tmp[RESULT_MAX_ROWS];
                if (g_multi.winner_mask & (1 << p))
                    rows += multi_result_rows(p, tmp, RESULT_MAX_ROWS);
            }
            g_fx_yaku_n = rows > 0 ? rows : 1;
            g_fx_count_start = g_multi.winner_mask != 0
                ? fx_yaku_start() + g_fx_yaku_n * fx_yaku_interval() + 8
                : 72;
            g_fx_frame = 0;
            g_fx_yaku_frame = 0;
            g_fx_total = g_multi.winner_mask != 0
                ? g_fx_count_start + FX_COUNT_DUR + 16 : 124;
            g_ui = UI_MULTI_RESULT;
        }
        return;
    }
    if (g_multi.phase == MJM_PHASE_CALL) {
        MultiBtn btns[8];
        int nb = multi_call_buttons(btns, 8), i;
        if (g_auto_win && (g_multi.call_options & MJM_CALL_RON)) {
            mjm_do_call(&g_multi, MJM_CALL_RON, -1);
            multi_action_msg();
            return;
        }
        if (down & KEY_B) {
            mjm_do_call(&g_multi, 0, -1);
            multi_set_msg("見送った");
            return;
        }
        if (touch_down)
            for (i = 0; i < nb; i++)
                if (tx >= btns[i].x && tx < btns[i].x + btns[i].w &&
                    ty >= btns[i].y && ty < btns[i].y + btns[i].h) {
                    mjm_do_call(&g_multi, btns[i].action,
                                btns[i].chi_start);
                    g_multi_selected = -1;
                    /* 見送りでは直前の捨て牌音をもう一度鳴らさない */
                    if (btns[i].action == 0)
                        multi_set_msg("見送った");
                    else
                        multi_action_msg();
                    return;
                }
        return;
    }
    if (g_multi.turn != 0) {
        if (++g_multi_timer > 50) {
            g_multi_timer = 0;
            mjm_cpu_step(&g_multi);
            multi_action_msg();
        }
        return;
    }
    n = multi_hand_list(list);
    if (g_multi_selected < 0 || g_multi_selected >= n)
        g_multi_selected = n > 0 ? n - 1 : -1;
    if (g_auto_win && mjm_can_tsumo(&g_multi, NULL)) {
        mjm_do_tsumo(&g_multi);
        multi_action_msg();
        return;
    }
    if (g_multi.riichi[0] && g_multi.drawn_tile >= 0 &&
        !mjm_can_tsumo(&g_multi, NULL)) {
        int opts[34];
        if (!mjm_kan_options(&g_multi, opts) && !mjm_can_kita(&g_multi)) {
            if (++g_multi_timer > 40) {
                g_multi_timer = 0;
                mjm_discard(&g_multi, g_multi.drawn_tile);
                multi_action_msg();
            }
            return;
        }
    } else g_multi_timer = 0;
    if (down & KEY_DLEFT) { if (g_multi_selected > 0) g_multi_selected--; }
    if (down & KEY_DRIGHT) {
        if (g_multi_selected < n - 1) g_multi_selected++;
    }
    if (down & KEY_A) { multi_player_discard(); return; }
    if ((down & KEY_X) && mjm_can_tsumo(&g_multi, NULL)) {
        mjm_do_tsumo(&g_multi); multi_action_msg(); return;
    }
    if (down & KEY_Y) {
        if (g_multi_riichi_select) {
            g_multi_riichi_select = 0;
            multi_set_msg("リーチをやめた");
        } else if (mjm_can_riichi(&g_multi)) {
            g_multi_riichi_select = 1;
            g_multi_open_select = 0;
            multi_set_msg("リーチ！ 切る牌を選んでください");
        }
        return;
    }
    if ((down & KEY_R) && g_multi_riichi_select &&
        (g_multi.rules.local_yaku_mask & MJ_LOCAL_OPEN_RIICHI)) {
        g_multi_open_select = !g_multi_open_select;
        multi_set_msg(g_multi_open_select
                          ? "オープンリーチで宣言します"
                          : "通常のリーチで宣言します");
        return;
    }
    if ((down & KEY_B) && g_multi_riichi_select) {
        g_multi_riichi_select = 0;
        g_multi_open_select = 0;
        multi_set_msg("リーチをやめた");
        return;
    }
    if (down & KEY_L) {
        int opts[34], i, tile = -1;
        /* 北を選んでいる時はカンより北抜きを優先する */
        if (g_multi_selected >= 0 && g_multi_selected < n &&
            list[g_multi_selected].tile == 30 &&
            mjm_can_kita(&g_multi) && mjm_do_kita(&g_multi)) {
            g_multi_selected = -1;
            multi_action_msg();
            return;
        }
        if (mjm_kan_options(&g_multi, opts)) {
            tile = g_multi_selected >= 0 && g_multi_selected < n
                       ? list[g_multi_selected].tile : -1;
            if (tile < 0 || !opts[tile]) {
                tile = -1;
                for (i = 0; i < 34; i++) if (opts[i]) { tile = i; break; }
            }
            if (tile >= 0 && mjm_do_kan(&g_multi, tile)) {
                g_multi_selected = -1;
                multi_action_msg();
                return;
            }
        }
        if (mjm_can_kita(&g_multi) && mjm_do_kita(&g_multi)) {
            g_multi_selected = -1;
            multi_action_msg();
            return;
        }
    }
    if (touch_down) {
        int i;
        /* 上段アクション列 (ツモ/リーチ/カン[/北抜き]、描画と同じ配置) */
        {
            MultiBtn abtns[4];
            int nab = multi_action_buttons(abtns, 4), bi;
            for (bi = 0; bi < nab; bi++) {
                if (tx < abtns[bi].x || tx >= abtns[bi].x + abtns[bi].w ||
                    ty < abtns[bi].y || ty >= abtns[bi].y + abtns[bi].h)
                    continue;
                if (abtns[bi].action == MULTI_ACT_TSUMO) {
                    if (mjm_can_tsumo(&g_multi, NULL)) {
                        mjm_do_tsumo(&g_multi); multi_action_msg();
                    }
                    return;
                }
                if (abtns[bi].action == MULTI_ACT_RIICHI) {
                    if (g_multi_riichi_select) g_multi_riichi_select = 0;
                    else if (mjm_can_riichi(&g_multi)) {
                        g_multi_riichi_select = 1;
                        g_multi_open_select = 0;
                        multi_set_msg("リーチ！ 切る牌を選んでください");
                    }
                    return;
                }
                if (abtns[bi].action == MULTI_ACT_KAN) {
                    int opts[34], tile = -1;
                    if (mjm_kan_options(&g_multi, opts)) {
                        /* 選択中の牌がカン候補ならそれをカン (2人対局と同じ) */
                        if (g_multi_selected >= 0 && g_multi_selected < n &&
                            opts[list[g_multi_selected].tile])
                            tile = list[g_multi_selected].tile;
                        else
                            for (i = 0; i < 34; i++)
                                if (opts[i]) { tile = i; break; }
                        if (tile >= 0 && mjm_do_kan(&g_multi, tile)) {
                            g_multi_selected = -1; multi_action_msg();
                        }
                    }
                    return;
                }
                if (abtns[bi].action == MULTI_ACT_KITA) {
                    if (mjm_can_kita(&g_multi) && mjm_do_kita(&g_multi)) {
                        g_multi_selected = -1; multi_action_msg();
                    } else {
                        multi_set_msg(g_multi.hand[0][30] > 0
                                          ? "今は北を抜けません"
                                          : "北を持っていません");
                    }
                    return;
                }
            }
        }
        if (tx >= 8 && tx < 84 && ty >= 84 && ty < 116) {
            g_naki_nashi = !g_naki_nashi;
            settings_save();
            multi_set_msg(g_naki_nashi ? "鳴きなし ON (次局から)"
                                       : "鳴きなし OFF (次局から)");
            return;
        }
        if (tx >= 8 && tx < 84 && ty >= 120 && ty < 152) {
            g_auto_win = !g_auto_win;
            settings_save();
            multi_set_msg(g_auto_win ? "自動和了 ON" : "自動和了 OFF");
            return;
        }
        /* アシスト設定ボタン (標準/高打点 切替、2人対局と同じ) */
        if (tx >= 8 && tx < 84 && ty >= 156 && ty < 182) {
            g_assist_mode = g_assist_mode == MJ_ASSIST_HIGH
                                ? MJ_ASSIST_STANDARD : MJ_ASSIST_HIGH;
            settings_save();
            multi_set_msg("アシスト: %s", assist_mode_name(g_assist_mode));
            return;
        }
        /* オープンリーチ切替 (宣言モード中かつ有効時のみ) */
        if (g_multi_riichi_select &&
            (g_multi.rules.local_yaku_mask & MJ_LOCAL_OPEN_RIICHI) &&
            tx >= OPEN_TOGGLE_X && tx < OPEN_TOGGLE_X + OPEN_TOGGLE_W &&
            ty >= OPEN_TOGGLE_Y && ty < OPEN_TOGGLE_Y + OPEN_TOGGLE_H) {
            g_multi_open_select = !g_multi_open_select;
            multi_set_msg(g_multi_open_select
                              ? "オープンリーチで宣言します"
                              : "通常のリーチで宣言します");
            return;
        }
        for (i = 0; i < n; i++) {
            float x = hand_tile_x(i, n, g_multi.drawn_tile >= 0 &&
                                     g_multi.turn == 0);
            int y = HAND_Y - (i == g_multi_selected ? HAND_LIFT : 0);
            if (tx >= x && tx < x + HAND_TILE_W &&
                ty >= y && ty < y + HAND_TILE_H) {
                if (g_multi_selected == i) multi_player_discard();
                else g_multi_selected = i;
                break;
            }
        }
    }
}
/* ---------- 描画: 3人・4人対局 (既存2人対局UIに統一) ----------
 * 上画面は2人対局と同じ中央角丸正方形 (CENTER_X/Y/SIZE) に四方の河を
 * 隙間なく沿わせ、河牌は RIVER_TILE_W/H・行ピッチ RIVER_ROW_PITCH、
 * リーチ宣言牌は席基準で横向き、直近の捨て牌に印を付ける。
 * 下画面は2人対局と同じ Neon 画像ボタン (ツモ/リーチ/カン、鳴き
 * 判断、鳴きなし/自動和了トグル)、アシストパネル (x92..312,
 * y54..166 の漆黒プレート)、副露 (横向き表記・加槓重ね)、
 * 手牌15枠・ツモ牌分離・選択浮き上がりを使う。
 * 結果・終局も2人対局と同じ背景・スタンプ・役プレート・
 * 点数移動・ボタン配置を使う。 */
static int multi_seat(int p)
{
    if (g_multi.players == 3) return p == 0 ? 0 : p == 1 ? 1 : 3;
    return p;
}
static void draw_multi_tile_rot(float cx, float cy, float w, int tile,
                                int red, float angle, int face_up,
                                int dim, int highlight)
{
    float h = w * TILE_IMG_H / TILE_IMG_W;
    int glow;
    if (!g_tiles) {
        draw_sim_tile(cx - w / 2.0f, cy - h / 2.0f, w, tile, red,
                      dim, highlight, face_up);
        return;
    }
    glow = dora_glow_is_tile(tile, red, face_up);
    if (glow && !dim)
        draw_dora_glow_edge(cx, cy, w, h, angle);
    {
        int idx = sim_tile_sprite_index(tile, red, face_up);
        C2D_Image img = C2D_SpriteSheetGetImage(g_tiles, idx);
        C2D_ImageTint tint;
        float scale = w / TILE_IMG_W;
        if (dim)
            C2D_PlainImageTint(&tint, C2D_Color32(0x30, 0x30, 0x30, 0xFF),
                               0.65f);
        else if (highlight)
            C2D_PlainImageTint(&tint, C2D_Color32(0xFF, 0xF0, 0x90, 0xFF),
                               0.35f);
        else {
            const GachaPrize *tp = gacha_equip_prize(GACHA_KIND_TILE);
            if (tp)
                C2D_PlainImageTint(&tint,
                    g_gacha.equip[GACHA_KIND_TILE] == 1
                        ? gacha_rainbow_color(cx, cy)
                        : gacha_rgb_color(tp->rgb), 0.32f);
            else if (glow)
                C2D_PlainImageTint(&tint, COL_ACCENT, 0.14f);
            else
                C2D_PlainImageTint(&tint, COL_WHITE, 0.0f);
        }
        C2D_DrawImageAtRotated(img, cx, cy, 0.5f, angle, &tint,
                               scale, scale);
    }
}
/* 左上 (x,y) 指定で回転牌を描く。占有矩形は回転に応じて入れ替わる */
static void draw_multi_tile_at(float x, float y, float w, int tile, int red,
                               float angle, int face_up, int dim,
                               int highlight)
{
    float h = w * TILE_IMG_H / TILE_IMG_W;
    int sideways = angle > 0.7f && angle < 2.4f ||
                   angle < -0.7f && angle > -2.4f;
    float cx = x + (sideways ? h : w) / 2.0f;
    float cy = y + (sideways ? w : h) / 2.0f;
    draw_multi_tile_rot(cx, cy, w, tile, red, angle, face_up, dim,
                        highlight);
}
/* 副露1組の見た目の幅 (2人対局 draw_meld と同じ表記) */
static float multi_meld_width(const MjmMeld *m, float w)
{
    float h = w * TILE_IMG_H / TILE_IMG_W;
    if (m->kind == SIM_MELD_CHI || m->kind == SIM_MELD_PON ||
        m->added_kan)
        return 2 * w + h + 2;
    if (m->kind == SIM_MELD_KAN_CLOSED) return 4 * w + 3;
    return 3 * w + h + 3;
}
/* 副露1組を描く。ポンは真ん中横向き、チーは左端横向き、
 * 大明槓は4枚で1枚横向き、暗槓は両端裏向き、加槓はポンの
 * 横向き牌の上に4枚目を横向きで重ねる (2人対局と共通の正式表記)。
 * flip=1 は対面用に180度回転。戻り値は消費した幅。 */
static float draw_multi_meld(float x, float y, float w, const MjmMeld *m,
                             int flip)
{
    float h = w * TILE_IMG_H / TILE_IMG_W;
    float cx = x;
    int i, count, red_left = m->red_count;
    int side_idx = m->kind == SIM_MELD_CHI ? 0 :
                   m->kind == SIM_MELD_PON || m->added_kan ? 1 :
                   m->kind == SIM_MELD_KAN_OPEN ? 1 : -1;
    count = (m->kind == SIM_MELD_CHI || m->kind == SIM_MELD_PON ||
             m->added_kan) ? 3 : 4;
    for (i = 0; i < count; i++) {
        int tile = m->kind == SIM_MELD_CHI ? m->tile + i : m->tile;
        int face = !(m->kind == SIM_MELD_KAN_CLOSED &&
                     (i == 0 || i == 3));
        int red = 0;
        float angle = flip ? 3.14159265f : 0.0f;
        if (face && tile < 27 && tile % 9 == 4 && red_left > 0) {
            red = 1;
            red_left--;
        }
        if (i == side_idx) {
            angle += 1.5707963f;
            if (flip) {
                /* 対面視点で横向き: 占有矩形 (h x w) の左上は cx、
                   底辺は y+h に揃える */
                draw_multi_tile_at(cx, y + h - w, w, tile, red, angle,
                                   face, 0, 0);
            } else {
                draw_multi_tile_at(cx, y + h - w, w, tile, red, angle,
                                   face, 0, 0);
            }
            cx += h + 1;
        } else {
            draw_multi_tile_at(cx, y, w, tile, red, angle, face, 0, 0);
            cx += w + 1;
        }
    }
    if (m->added_kan) {
        int red = (m->tile < 27 && m->tile % 9 == 4 && red_left > 0);
        float sx = x + w + 1;
        draw_multi_tile_at(sx, y + h - w - w * 0.55f, w, m->tile, red,
                           (flip ? 3.14159265f : 0.0f) + 1.5707963f,
                           1, 0, 0);
    }
    return cx - x;
}
/* 副露+北抜きの合計幅 (牌幅 w のとき、組間6px) */
static float multi_melds_width(int p, float w)
{
    float total = 0;
    int i;
    for (i = 0; i < g_multi.meld_count[p]; i++)
        total += multi_meld_width(&g_multi.melds[p][i], w) + 6;
    total += g_multi.kita_count[p] * (w + 1);
    return total > 0 ? total - 6 : 0;
}
/* 副露を右端 right_x に揃えて描く (2人対局 draw_melds と同じ)。
 * 収まらない時は牌を縮める。 */
static void draw_multi_melds_right(int p, float right_x, float y,
                                   float w, float max_w, int flip)
{
    float total = multi_melds_width(p, w);
    float x;
    int i;
    if (total > max_w && total > 0) {
        w *= max_w / total;
        total = multi_melds_width(p, w);
    }
    x = right_x - total;
    for (i = 0; i < g_multi.meld_count[p]; i++) {
        x += draw_multi_meld(x, y, w, &g_multi.melds[p][i], flip) + 6;
    }
    for (i = 0; i < g_multi.kita_count[p]; i++) {
        /* 北抜きは副露の右に横向きで置く */
        draw_multi_tile_at(x, y + w * TILE_IMG_H / TILE_IMG_W - w, w,
                           30, 0, flip ? -1.5707963f : 1.5707963f,
                           1, 0, 1);
        x += w * TILE_IMG_H / TILE_IMG_W + 1;
    }
}
/* 河を描く。中央正方形の四辺に隙間なく沿わせる (2人対局と同じ寸法)。
 * 3列x6枚、3列目は6枚以上伸びる。リーチ宣言牌は横向きで
 * 後続牌をずらす。直近の捨て牌は tint+印。 */
static void draw_multi_river(int p)
{
    int seat = multi_seat(p);
    int i, n = g_multi.discard_count[p];
    float cursor[3];
    float angle0 = seat_base_angle(seat);
    if (n > MJM_MAX_DISCARDS) n = MJM_MAX_DISCARDS;
    /* 行ごとの開始位置 (席の視点で左端)。自分/下家は正方向、
       対面/上家は逆方向へ進む */
    for (i = 0; i < 3; i++) {
        if (seat == 0) cursor[i] = RIVER_X;
        else if (seat == 2)
            cursor[i] = RIVER_X + 5 * RIVER_PITCH + RIVER_TILE_W;
        else if (seat == 1) cursor[i] = CENTER_Y;
        else cursor[i] = CENTER_Y + CENTER_SIZE;
    }
    for (i = 0; i < n; i++) {
        int row = i < 6 ? 0 : i < 12 ? 1 : 2;
        int sideways = g_multi.riichi[p] &&
                       i == g_multi.riichi_index[p];
        float slot = sideways ? RIVER_TILE_H : RIVER_TILE_W;
        float angle = angle0 + (sideways ? 1.5707963f : 0.0f);
        float x = 0, y = 0, mx = 0, my = 0;
        int last = g_multi.phase != MJM_PHASE_OVER &&
                   g_multi.last_actor == p &&
                   (g_multi.last_action == MJM_ACT_DISCARD ||
                    g_multi.last_action == MJM_ACT_RIICHI) &&
                   i == n - 1;
        if (seat == 0) {
            x = cursor[row];
            cursor[row] += slot + 1;
            y = CENTER_Y + CENTER_SIZE + row * RIVER_ROW_PITCH;
            if (sideways) y += (RIVER_TILE_H - RIVER_TILE_W) / 2.0f;
            mx = x + slot / 2.0f; my = y - 3;
        } else if (seat == 2) {
            cursor[row] -= slot;
            x = cursor[row];
            cursor[row] -= 1;
            y = CENTER_Y - RIVER_TILE_H - row * RIVER_ROW_PITCH;
            if (sideways) y += (RIVER_TILE_H - RIVER_TILE_W) / 2.0f;
            mx = x + slot / 2.0f; my = y + RIVER_TILE_H + 3;
        } else if (seat == 1) {
            /* 下家: 中央の右辺。席視点の左から右 = 上から下 */
            float occ_w = sideways ? RIVER_TILE_W : RIVER_TILE_H;
            float occ_h = slot;
            x = CENTER_X + CENTER_SIZE + row * RIVER_ROW_PITCH;
            if (sideways) x += (RIVER_TILE_H - RIVER_TILE_W) / 2.0f;
            y = cursor[row];
            cursor[row] += slot + 1;
            (void)occ_w; (void)occ_h;
            mx = x - 3; my = y + slot / 2.0f;
        } else {
            /* 上家: 中央の左辺。席視点の左から右 = 下から上 */
            x = CENTER_X - RIVER_TILE_H - row * RIVER_ROW_PITCH;
            if (sideways) x += (RIVER_TILE_H - RIVER_TILE_W) / 2.0f;
            cursor[row] -= slot;
            y = cursor[row];
            cursor[row] -= 1;
            mx = x + RIVER_TILE_H + 3; my = y + slot / 2.0f;
        }
        draw_multi_tile_at(x, y, RIVER_TILE_W,
                           g_multi.discards[p][i].tile,
                           g_multi.discards[p][i].red, angle, 1, 0, last);
        if (last)
            C2D_DrawCircleSolid(mx, my, 0.6f, 2.5f, COL_ACCENT);
    }
}
/* CPU の裏向き手牌 (2人対局の対面表示を四方へ一般化) */
static void draw_multi_backs(int p)
{
    int seat = multi_seat(p);
    int n = mjm_hand_total(&g_multi, p);
    int i;
    if (n > 14) n = 14;
    for (i = 0; i < n; i++) {
        if (seat == 2) {
            draw_multi_tile_at((400 - (n * 10 - 1) + 1) / 2 + i * 10,
                               0, 9, 0, 0, 3.14159265f, 0, 0, 0);
        } else if (seat == 1) {
            float cy = 116 + (i - (n - 1) / 2.0f) * 10;
            draw_multi_tile_rot(394, cy, 9, 0, 0, -1.5707963f, 0, 0, 0);
        } else if (seat == 3) {
            float cy = 116 - (i - (n - 1) / 2.0f) * 10;
            draw_multi_tile_rot(6, cy, 9, 0, 0, 1.5707963f, 0, 0, 0);
        }
    }
}
static void multi_score_label(int p, float x, float y, float max_w)
{
    static const char *const winds[4] = { "東", "南", "西", "北" };
    char buf[96];
    int turn = g_multi.turn == p && g_multi.phase == MJM_PHASE_DISCARD;
    snprintf(buf, sizeof(buf), "%s %s %s%s",
             winds[mjm_seat_wind(&g_multi, p)], multi_player_name(p),
             fmt_points(g_multi.scores[p]),
             g_multi.riichi[p]
                 ? (g_multi.open_riichi[p]
                        ? (g_multi.double_riichi[p]
                               ? " [オープンダブルリーチ]"
                               : " [オープンリーチ]")
                        : (g_multi.double_riichi[p] ? " [ダブルリーチ]"
                                                    : " [リーチ]"))
                 : "");
    draw_text_fit(x, y, max_w, 0.5f, turn ? COL_ACCENT : COL_WHITE, buf);
}
static void draw_multi_top(void)
{
    int p, i;
    char rbuf[32];
    draw_background_frame(400, 0);
    for (p = 1; p < g_multi.players; p++) draw_multi_backs(p);
    /* 名前・点数は隅に小さく (2人対局と同じ) */
    multi_score_label(0, 6, 196, 140);
    if (g_multi.players == 4) multi_score_label(2, 6, 2, 150);
    multi_score_label(1, 308, 150, 86);
    multi_score_label(g_multi.players - 1, 6, 150, 86);
    {
        char dbuf[64];
        snprintf(dbuf, sizeof(dbuf), "親: %s",
                 multi_player_name(g_multi.dealer));
        draw_text_fit(252, 2, 142, 0.5f, COL_WHITE, dbuf);
    }
    if (g_multi.rules.shugi) {
        char sbuf[96] = "祝儀";
        for (p = 0; p < g_multi.players; p++) {
            char part[32];
            snprintf(part, sizeof(part), " %s%d枚",
                     p == 0 ? "あなた" : multi_player_name(p) + 3,
                     g_multi.shugi_chips[p]);
            strncat(sbuf, part, sizeof(sbuf) - strlen(sbuf) - 1);
        }
        draw_text_fit(252, 178, 142, 0.45f, COL_ACCENT, sbuf);
    }
    /* ドラ表示牌 (左上、2人対局と同じ) */
    if (g_multi.rules.dora_display > 0) {
        draw_text(6, 24, 0.5f, COL_ACCENT, "ドラ");
        for (i = 0; i < g_multi.dora_count && i < 5; i++) {
            g_next_tile_no_glow = 1;
            draw_sim_tile(6 + i * RIVER_PITCH, 42, RIVER_TILE_W,
                          g_multi.dora_ind[i], 0, 0, 0, 1);
        }
    } else {
        draw_text(6, 24, 0.5f, COL_DIM_TEXT, "ドラなし");
    }
    /* 適用中ルールの短縮表示 (2人対局と同じ左側) */
    {
        float ry = 68;
        if (g_multi.rules.naki == MJG_NAKI_ANKAN_ONLY) {
            draw_text(6, ry, 0.45f, COL_ACCENT, "暗槓のみ");
            ry += 18;
        } else if (g_multi.rules.naki == MJG_NAKI_NASHI) {
            draw_text(6, ry, 0.45f, COL_ACCENT, "鳴きなし");
            ry += 18;
        }
        if (g_multi.rules.shibari >= MJG_SHIBARI_2HAN &&
            g_multi.rules.shibari <= MJG_SHIBARI_YAKUMAN) {
            draw_text(6, ry, 0.45f, COL_ACCENT, "%s縛り",
                      g_rule_defs[5].opts[g_multi.rules.shibari]);
            ry += 18;
        }
        if (g_multi.rules.aotenjou)
            draw_text(6, ry, 0.45f, COL_ACCENT, "青天井");
    }
    /* 副露 (四隅。対面は右上=2人対局のCPU位置) */
    if (g_multi.players == 4)
        draw_multi_melds_right(2, 392, 24, 13, 140, 1);
    draw_multi_melds_right(1, 392, 196, 13, 86, 0);
    draw_multi_melds_right(g_multi.players - 1, 92, 172, 13, 86, 0);
    /* 河 (中央正方形の四辺にぴったり沿わせる) */
    for (p = 0; p < g_multi.players; p++) draw_multi_river(p);
    /* 中央の角丸正方形パネル (2人対局と同じ) */
    draw_rounded_rect(CENTER_X - 1.5f, CENTER_Y - 1.5f,
                      CENTER_SIZE + 3, CENTER_SIZE + 3, 12, COL_ACCENT);
    draw_rounded_rect(CENTER_X, CENTER_Y, CENTER_SIZE, CENTER_SIZE, 11,
                      COL_PANEL);
    round_label(rbuf, sizeof(rbuf), g_multi.round_index);
    draw_head_center(200, CENTER_Y + 16, 0.75f, COL_WHITE, "%s", rbuf);
    draw_text_center(200, CENTER_Y + 44, 0.55f, COL_WHITE, "山 残り %d",
                     mjm_wall_remaining(&g_multi));
    if (g_multi.honba > 0)
        draw_text_center(200, CENTER_Y + 66, 0.55f, COL_WHITE,
                         "供託 %d 本・%d本場", g_multi.kyoutaku,
                         g_multi.honba);
    else
        draw_text_center(200, CENTER_Y + 66, 0.55f, COL_WHITE,
                         "供託 %d 本", g_multi.kyoutaku);
    /* メッセージ帯 (2人対局と同じ) */
    C2D_DrawRectSolid(0, 220, 0.5f, 400, 20, COL_PANEL);
    draw_text_fit(8, 222, 384, 0.5f, COL_ACCENT, g_multi_msg);
}
/* アシスト評価材料: 切った後のシャンテン・受け入れ種類/枚数・危険度 */
typedef struct {
    int tile, shanten, ukeire_kinds, ukeire_tiles, danger;
    int kinds[34];
} MultiAssistEval;
static int multi_visible_count(int tile)
{
    int p, i, n = g_multi.hand[0][tile];
    for (p = 0; p < g_multi.players; p++) {
        for (i = 0; i < g_multi.discard_count[p]; i++)
            if (g_multi.discards[p][i].tile == tile) n++;
        for (i = 0; i < g_multi.meld_count[p]; i++) {
            const MjmMeld *m = &g_multi.melds[p][i];
            if (m->kind == SIM_MELD_CHI) {
                if (tile >= m->tile && tile <= m->tile + 2) n++;
            } else if (m->tile == tile) {
                n += m->kind == SIM_MELD_PON && !m->added_kan ? 3 : 4;
            }
        }
        if (tile == 30) n += g_multi.kita_count[p];
    }
    for (i = 0; i < g_multi.dora_count && i < 5; i++)
        if (g_multi.dora_ind[i] == tile) n++;
    return n;
}
static int multi_tile_copies(int tile)
{
    if (g_multi.players == 3 && tile >= 1 && tile <= 7) return 0;
    return 4;
}
static int multi_remaining(int tile)
{
    int r = multi_tile_copies(tile) - multi_visible_count(tile);
    return r > 0 ? r : 0;
}
static int multi_danger_of(int tile)
{
    /* リーチしている相手全員に対する現物/筋/無筋 (0=安全 1=筋 2=無筋) */
    int p, worst = 0, any = 0;
    for (p = 1; p < g_multi.players; p++) {
        int d;
        if (!g_multi.riichi[p]) continue;
        any = 1;
        if (g_multi.discarded_mask[p] & (1ULL << tile)) d = 0;
        else if (tile < 27 &&
                 ((tile % 9 >= 3 &&
                   (g_multi.discarded_mask[p] &
                    (1ULL << (tile - 3)))) ||
                  (tile % 9 <= 5 &&
                   (g_multi.discarded_mask[p] &
                    (1ULL << (tile + 3))))))
            d = 1;
        else d = 2;
        if (d > worst) worst = d;
    }
    return any ? worst : -1;
}
static void multi_eval_discard(int tile, MultiAssistEval *ev)
{
    int counts[34], t;
    memset(ev, 0, sizeof(*ev));
    ev->tile = tile;
    memcpy(counts, g_multi.hand[0], sizeof(counts));
    if (tile >= 0 && tile < 34 && counts[tile] > 0) counts[tile]--;
    ev->shanten = mj_shanten34(counts, g_multi.meld_count[0]);
    for (t = 0; t < 34; t++) {
        if (multi_tile_copies(t) == 0) continue;
        if (counts[t] >= 4) continue;
        counts[t]++;
        if (mj_shanten34(counts, g_multi.meld_count[0]) < ev->shanten) {
            ev->kinds[t] = 1;
            ev->ukeire_kinds++;
            ev->ukeire_tiles += multi_remaining(t);
        }
        counts[t]--;
    }
    ev->danger = multi_danger_of(tile);
}
static int multi_is_dora_tile(int tile)
{
    int i;
    for (i = 0; i < g_multi.dora_count && i < 5; i++) {
        int ind = g_multi.dora_ind[i], dora;
        if (ind < 27) dora = ind / 9 * 9 + (ind % 9 + 1) % 9;
        else if (ind < 31) dora = 27 + (ind - 27 + 1) % 4;
        else dora = 31 + (ind - 31 + 1) % 3;
        if (dora == tile) return 1;
    }
    return 0;
}
/* おすすめ切り (標準=シャンテン最小→受け入れ最大→安全、
 * 高打点=シャンテン最小→ドラ保持→受け入れ) */
static int multi_best_discard(MultiAssistEval *best_ev)
{
    int riichi_ok[34], t, best = -1;
    int use_riichi = g_multi_riichi_select &&
                     mjm_riichi_discards(&g_multi, riichi_ok);
    for (t = 0; t < 34; t++) {
        MultiAssistEval ev;
        if (g_multi.hand[0][t] <= 0) continue;
        if (g_multi.riichi[0] && t != g_multi.drawn_tile) continue;
        if (g_multi.forbidden_mask & (1ULL << t)) continue;
        if (use_riichi && !riichi_ok[t]) continue;
        multi_eval_discard(t, &ev);
        if (best < 0) {
            best = t; *best_ev = ev; continue;
        }
        if (ev.shanten != best_ev->shanten) {
            if (ev.shanten < best_ev->shanten) { best = t; *best_ev = ev; }
            continue;
        }
        if (g_assist_mode == MJ_ASSIST_HIGH) {
            int dora_ev = multi_is_dora_tile(t);
            int dora_best = multi_is_dora_tile(best);
            if (dora_ev != dora_best) {
                if (!dora_ev) { best = t; *best_ev = ev; }
                continue;
            }
        }
        if (ev.ukeire_tiles != best_ev->ukeire_tiles) {
            if (ev.ukeire_tiles > best_ev->ukeire_tiles) {
                best = t; *best_ev = ev;
            }
            continue;
        }
        if (ev.danger >= 0 && best_ev->danger >= 0 &&
            ev.danger < best_ev->danger) {
            best = t; *best_ev = ev;
        }
    }
    return best;
}
/* アシストパネル (2人対局 draw_assist_panel と同じ配置・様式) */
static void draw_multi_assist_panel(const MjmTile *list, int n)
{
    MultiAssistEval best_ev, sel_ev;
    int best, selected, rank, t, kinds = 0;
    char line1[192], line2[192];
    if (g_multi.phase != MJM_PHASE_DISCARD || g_multi.turn != 0) return;
    best = multi_best_discard(&best_ev);
    selected = g_multi_selected >= 0 && g_multi_selected < n;
    rank = selected ? list[g_multi_selected].tile : best;
    if (rank < 0 || rank >= 34) return;
    if (selected) multi_eval_discard(rank, &sel_ev);
    else sel_ev = best_ev;
    kinds = sel_ev.ukeire_kinds;
    /* 漆黒プレート x92..312, y54..166 */
    draw_plate(92, 54, 220, 112, g_assist_mode == MJ_ASSIST_HIGH);
    C2D_DrawRectSolid(254, 58, 0.5f, 50, 16,
                      g_assist_mode == MJ_ASSIST_HIGH
                          ? COL_PLATE_TEAL_DIM : COL_PLATE_BOT);
    draw_text_center(279, 60, 0.42f,
                     g_assist_mode == MJ_ASSIST_HIGH ? COL_ACCENT
                                                     : COL_WHITE,
                     "%s", assist_mode_name(g_assist_mode));
    if (!selected) {
        draw_text(102, 58, 0.55f, COL_ACCENT, "おすすめ %s切り",
                  sim_tile_name(rank));
    } else if (sel_ev.shanten == 0) {
        draw_text(102, 58, 0.55f, COL_ACCENT, "待ち (%s切り)",
                  sim_tile_name(rank));
        if (mjm_is_furiten(&g_multi, 0))
            draw_text(178, 58, 0.5f, C2D_Color32(0xFF, 0x70, 0x70, 0xFF),
                      "フリテン");
    } else {
        draw_text(102, 58, 0.55f, COL_WHITE, "%s切り %dシャンテン",
                  sim_tile_name(rank), sel_ev.shanten);
        if (g_multi.forbidden_mask & (1ULL << rank))
            draw_text(216, 60, 0.45f, C2D_Color32(0xFF, 0x70, 0x70, 0xFF),
                      "食い替え不可");
    }
    C2D_DrawRectSolid(102, 76, 0.5f, 200, 1, COL_PLATE_GOLD_DIM);
    /* 待ち/受け入れ牌 */
    {
        float tw = kinds > 9 ? 11.0f : 20.0f;
        float pitch = kinds > 9 ? 12.5f : 22.0f;
        float fx = 102.0f;
        if (kinds == 0)
            draw_text(102, 88, 0.55f, COL_WHITE, "受け入れなし");
        for (t = 0; t < 34; t++) {
            if (!sel_ev.kinds[t]) continue;
            draw_sim_tile(fx, 80, tw, t, 0, 0, 1, 1);
            draw_text(fx, 108, kinds > 9 ? 0.34f : 0.42f, COL_WHITE,
                      "残%d", multi_remaining(t));
            fx += pitch;
        }
    }
    if (sel_ev.shanten != 0 && kinds > 0)
        draw_text(102, 120, 0.45f, COL_WHITE, "受け入れ %d枚",
                  sel_ev.ukeire_tiles);
    /* 狙い行の代わりに手の形 (門前/副露・ドラ・赤・北抜き) */
    {
        char aim[128];
        snprintf(aim, sizeof(aim), "狙い %s・ドラ%d枚・赤%d枚%s",
                 g_multi.meld_count[0] == 0 ? "門前" : "副露",
                 mjm_dora_count(&g_multi, 0), mjm_aka_count(&g_multi, 0),
                 g_multi.kita_count[0] > 0 ? "・北抜き" : "");
        draw_text_fit(102, g_assist_reason >= 2 ? 130 : 134, 200, 0.45f,
                      C2D_Color32(0xBF, 0xE8, 0xC8, 0xFF), aim);
    }
    if (g_assist_reason == 0) {
        if (!selected) {
            if (sel_ev.shanten == 0)
                draw_text(102, 150, 0.48f, COL_WHITE,
                          "テンパイ・牌を選んでください");
            else
                draw_text(102, 150, 0.48f, COL_WHITE,
                          "%dシャンテン・牌を選んでください",
                          sel_ev.shanten);
        } else if (best == rank)
            draw_text(102, 150, 0.48f, COL_ACCENT, "おすすめの切りです");
        else if (best >= 0 && best_ev.shanten == 0)
            draw_text(102, 150, 0.48f, COL_WHITE,
                      "おすすめ: %s切り (テンパイ)", sim_tile_name(best));
        else if (best >= 0)
            draw_text(102, 150, 0.48f, COL_WHITE,
                      "おすすめ: %s切り (%dシャンテン)",
                      sim_tile_name(best), best_ev.shanten);
        return;
    }
    /* 理由表示 (簡易=1行、詳しく=2行。2人対局と同じ文面) */
    {
        const char *danger_sel = sel_ev.danger == 0 ? "現物で安全" :
                                 sel_ev.danger == 1 ? "筋で比較的安全" :
                                 sel_ev.danger == 2 ? "無筋で危険" : "";
        const char *danger_best = best_ev.danger == 0 ? "現物で安全" :
                                  best_ev.danger == 1 ? "筋で比較的安全" :
                                  best_ev.danger == 2 ? "無筋で危険" : "";
        if (!selected || best == rank) {
            if (sel_ev.shanten == 0)
                snprintf(line1, sizeof(line1),
                         "理由: テンパイ・待ち残り%d枚%s%s",
                         sel_ev.ukeire_tiles,
                         danger_sel[0] ? "・" : "", danger_sel);
            else
                snprintf(line1, sizeof(line1),
                         "理由: %dシャンテン・受け入れ%d枚%s%s",
                         sel_ev.shanten, sel_ev.ukeire_tiles,
                         danger_sel[0] ? "・" : "", danger_sel);
            snprintf(line2, sizeof(line2),
                     "ドラ保持%d枚・赤%d枚・残り山%d枚%s",
                     mjm_dora_count(&g_multi, 0),
                     mjm_aka_count(&g_multi, 0),
                     mjm_wall_remaining(&g_multi),
                     multi_is_dora_tile(rank) ? "・この牌はドラ" : "");
        } else if (best >= 0) {
            snprintf(line1, sizeof(line1),
                     "推奨 %s切り: %dシャンテン・受け入れ%d枚%s%s",
                     sim_tile_name(best), best_ev.shanten,
                     best_ev.ukeire_tiles,
                     danger_best[0] ? "・" : "", danger_best);
            snprintf(line2, sizeof(line2),
                     "この切り: %dシャンテン・受け入れ%d枚%s%s%s",
                     sel_ev.shanten, sel_ev.ukeire_tiles,
                     danger_sel[0] ? "・" : "", danger_sel,
                     multi_is_dora_tile(rank) &&
                     !multi_is_dora_tile(best) ? "・ドラを切る" : "");
        } else {
            snprintf(line1, sizeof(line1), "理由: 候補がありません");
            line2[0] = '\0';
        }
        if (g_assist_reason >= 2) {
            draw_text_fit(102, 144, 200, 0.42f, COL_WHITE, line1);
            if (line2[0])
                draw_text_fit(102, 157, 200, 0.42f, COL_DIM_TEXT, line2);
        } else {
            draw_text_fit(102, 150, 200, 0.44f,
                          best == rank ? COL_ACCENT : COL_WHITE, line1);
        }
    }
}
static void draw_multi_bottom(void)
{
    MjmTile list[14];
    int n = multi_hand_list(list), i;
    draw_background_frame(320, 0);
    if (g_multi.phase == MJM_PHASE_CALL) {
        /* ロン/ポン/チー/カン/見送り (Neon画像ボタン、2人対局と同じ) */
        MultiBtn btns[8];
        int nb = multi_call_buttons(btns, 8), bi;
        for (bi = 0; bi < nb; bi++) {
            float scale = btns[bi].w / btn_img_w[btns[bi].img];
            if (!draw_img_button(btns[bi].x, btns[bi].y, btns[bi].img,
                                 1, scale))
                draw_button(btns[bi].x, btns[bi].y, btns[bi].w,
                            btns[bi].h, btns[bi].label, 1,
                            btns[bi].action == MJM_CALL_RON
                                ? COL_BTN_RON : COL_BTN);
            if (btns[bi].chi_digits[0])
                draw_text(btns[bi].x + btns[bi].w - 30,
                          btns[bi].y + btns[bi].h - 18, 0.5f,
                          COL_ACCENT, "%s", btns[bi].chi_digits);
        }
    } else if (g_multi.phase == MJM_PHASE_DISCARD &&
               g_multi.turn == 0) {
        int opts[34];
        int can_tsumo = mjm_can_tsumo(&g_multi, NULL);
        int can_riichi = mjm_can_riichi(&g_multi);
        int can_kan = mjm_kan_options(&g_multi, opts) > 0;
        int can_kita = mjm_can_kita(&g_multi);
        /* 上段アクション列。北抜きがある時は4つを一様縮小して
         * 並べ、アシストパネル (y54..166) には重ねない。 */
        {
            MultiBtn abtns[4];
            int nab = multi_action_buttons(abtns, 4), bi;
            for (bi = 0; bi < nab; bi++) {
                int enabled = abtns[bi].action == MULTI_ACT_TSUMO
                                  ? can_tsumo
                              : abtns[bi].action == MULTI_ACT_RIICHI
                                  ? can_riichi
                              : abtns[bi].action == MULTI_ACT_KAN
                                  ? can_kan
                                  : can_kita;
                float scale = abtns[bi].w / btn_img_w[abtns[bi].img];
                if (abtns[bi].action == MULTI_ACT_RIICHI &&
                    g_multi_riichi_select) {
                    C2D_DrawRectSolid(abtns[bi].x, abtns[bi].y, 0.5f,
                                      abtns[bi].w, abtns[bi].h,
                                      C2D_Color32(0x12, 0x3A, 0x4A, 0xFF));
                    draw_text_center_fit(
                        abtns[bi].x + abtns[bi].w / 2.0f,
                        abtns[bi].y + abtns[bi].h / 2.0f - 9,
                        abtns[bi].w - 4, 0.6f, COL_ACCENT, "リーチ取消");
                } else if (!draw_img_button(abtns[bi].x, abtns[bi].y,
                                            abtns[bi].img, enabled,
                                            scale)) {
                    draw_button(abtns[bi].x, abtns[bi].y, abtns[bi].w,
                                abtns[bi].h, abtns[bi].label, enabled,
                                abtns[bi].action == MULTI_ACT_TSUMO
                                    ? COL_BTN_RON : COL_BTN);
                }
            }
        }
    }
    /* トグル: 鳴きなし / 自動和了 (ON/OFF 画像、2人対局と同じ) */
    if (!draw_img_button(8, 84,
                         g_naki_nashi ? BTN_IMG_NAKI_ON : BTN_IMG_NAKI_OFF,
                         1, 1.0f))
        draw_button(8, 84, 76, 32, "鳴きなし", g_naki_nashi, COL_BTN);
    if (!draw_img_button(8, 120,
                         g_auto_win ? BTN_IMG_AUTO_ON : BTN_IMG_AUTO_OFF,
                         1, 1.0f))
        draw_button(8, 120, 76, 32, "自動和了", g_auto_win, COL_BTN);
    /* オープンリーチ切替 (宣言モード中かつ有効時のみ、左下) */
    if (g_multi_riichi_select &&
        (g_multi.rules.local_yaku_mask & MJ_LOCAL_OPEN_RIICHI)) {
        draw_plate(OPEN_TOGGLE_X, OPEN_TOGGLE_Y, OPEN_TOGGLE_W,
                   OPEN_TOGGLE_H, g_multi_open_select);
        if (g_multi_open_select)
            C2D_DrawRectSolid(OPEN_TOGGLE_X + 2, OPEN_TOGGLE_Y + 2, 0.5f,
                              OPEN_TOGGLE_W - 4, OPEN_TOGGLE_H - 4,
                              COL_PLATE_TEAL_DIM);
        draw_text_center_fit(OPEN_TOGGLE_X + OPEN_TOGGLE_W / 2.0f,
                             OPEN_TOGGLE_Y + 4, OPEN_TOGGLE_W - 8, 0.44f,
                             g_multi_open_select ? COL_ACCENT : COL_WHITE,
                             g_multi_open_select ? "オープン ON"
                                                 : "オープン OFF");
    }
    /* アシスト設定ボタン (トグル列の下、漆黒プレート) */
    draw_plate(8, 156, 76, 26, g_assist_mode == MJ_ASSIST_HIGH);
    draw_text_center(46, 161, 0.5f,
                     g_assist_mode == MJ_ASSIST_HIGH ? COL_ACCENT
                                                     : COL_WHITE,
                     "%s", assist_mode_name(g_assist_mode));
    /* 自分の状態表示 (2人対局と同じ) */
    {
        int total = mjm_hand_total(&g_multi, 0);
        int sh = mj_shanten34(g_multi.hand[0], g_multi.meld_count[0]);
        if (total == 13 - 3 * g_multi.meld_count[0] ||
            total == 14 - 3 * g_multi.meld_count[0]) {
            if (sh == -1)
                draw_text(8, 58, 0.55f, COL_ACCENT, "和了形です");
            else if (sh == 0)
                draw_text(8, 58, 0.55f, COL_ACCENT, "テンパイ！");
            else
                draw_text(8, 58, 0.55f, COL_WHITE, "シャンテン: %d", sh);
        }
        if (g_multi.riichi[0])
            draw_text_fit(8, 188, 80, 0.5f, COL_ACCENT,
                          g_multi.open_riichi[0]
                              ? (g_multi.double_riichi[0]
                                     ? "オープンダブルリーチ中"
                                     : "オープンリーチ中")
                              : (g_multi.double_riichi[0]
                                     ? "ダブルリーチ中" : "リーチ中"));
        if (mjm_is_furiten(&g_multi, 0) && sh == 0)
            draw_text(84, 188, 0.5f,
                      C2D_Color32(0xFF, 0x70, 0x70, 0xFF), "フリテン");
    }
    draw_multi_melds_right(0, 312, 168, 15, 220, 0);
    /* 手牌（ツモ牌は右端に空き1マスを挟んで分離表示、2人対局と同じ） */
    {
        int separated = g_multi.phase == MJM_PHASE_DISCARD &&
                        g_multi.turn == 0 && g_multi.drawn_tile >= 0;
        int riichi_ok[34];
        int riichi_ok_valid = g_multi_riichi_select &&
                              mjm_riichi_discards(&g_multi, riichi_ok);
        for (i = 0; i < n; i++) {
            float x = hand_tile_x(i, n, separated);
            int y = HAND_Y - (i == g_multi_selected ? HAND_LIFT : 0);
            int gray = g_multi_riichi_select &&
                       (!riichi_ok_valid || !riichi_ok[list[i].tile]);
            draw_sim_tile(x, y, HAND_TILE_W, list[i].tile, list[i].red,
                          gray, i == g_multi_selected, 1);
            if (separated && i == n - 1)
                draw_text_center(x + HAND_TILE_W / 2.0f, HAND_Y - 16,
                                 0.4f, COL_ACCENT, "ツモ");
        }
    }
    /* アシストパネルは最後に描く (2人対局と同じ)。
     * 北抜きは上段アクション列にあるので重ならない。 */
    draw_multi_assist_panel(list, n);
    /* 役満チャンス/確定 (CPUはオープンリーチ時のみ判定) */
    {
        unsigned h = 2166136261u;
        int pp, tt, discard_total = 0;
        for (pp = 0; pp < g_multi.players; pp++)
            discard_total += g_multi.discard_count[pp];
        if (yakuman_begin(g_multi.players, g_multi.round_index,
                          g_multi.honba, g_multi.dealer, discard_total,
                          g_multi.phase == MJM_PHASE_OVER)) {
            for (pp = 0; pp < g_multi.players; pp++) {
                h = yakuman_hash_mix(h, g_multi.discard_count[pp] + pp * 131);
                if (pp > 0 && !g_multi.open_riichi[pp]) continue;
                for (tt = 0; tt < 34; tt++)
                    h = yakuman_hash_mix(h, g_multi.hand[pp][tt] + pp * 7);
                h = yakuman_hash_mix(h, g_multi.meld_count[pp] * 10 + pp);
                h = yakuman_hash_mix(h, g_multi.riichi[pp] * 4 +
                                        g_multi.ippatsu[pp] * 2 +
                                        g_multi.open_riichi[pp]);
                h = yakuman_hash_mix(h, g_multi.kita_count[pp] + pp * 17);
            }
            h = yakuman_hash_mix(h, g_multi.dora_count);
            for (tt = 0; tt < g_multi.dora_count && tt < 5; tt++)
                h = yakuman_hash_mix(h, g_multi.dora_ind[tt] + tt * 37);
            h = yakuman_hash_mix(h, g_multi.phase * 100 +
                                    g_multi.turn * 10);
            if (h != g_yakuman_hash) {
                int show = 0;
                g_yakuman_hash = h;
                for (pp = 0; pp < g_multi.players; pp++) {
                    int fired;
                    if (pp > 0 && !g_multi.open_riichi[pp]) continue;
                    fired = yakuman_fx_update(
                        &g_yakuman_latch[pp], yakuman_tenpai_multi(&g_multi, pp),
                        mjm_yakuman_state(&g_multi, pp));
                    if (fired > show) show = fired;
                }
                yakuman_fire(show);
            }
        }
    }
    draw_yakuman_banner();
}
/* 結果画面用の和了手牌 (副露横向き・和了牌発光、2人対局と同じ様式) */
static void draw_multi_result_hand(int p, float cx, float y, float max_w,
                                   float max_tile_w)
{
    int tiles[14], reds[14], n = 0, i, k;
    int red_left = g_multi.hand_red[p];
    float units, w, x;
    for (i = 0; i < 34; i++)
        for (k = 0; k < g_multi.hand[p][i] && n < 14; k++) {
            tiles[n] = i;
            reds[n] = (i < 27 && i % 9 == 4 && red_left > 0) ? 1 : 0;
            if (reds[n]) red_left--;
            n++;
        }
    units = n + 1.55f;
    for (i = 0; i < g_multi.meld_count[p]; i++)
        units += multi_meld_width(&g_multi.melds[p][i], 1.0f) + 0.45f;
    units += g_multi.kita_count[p] * 1.4f;
    w = max_w / units;
    if (w > max_tile_w) w = max_tile_w;
    x = cx - units * w / 2.0f;
    for (i = 0; i < n; i++) {
        float alpha = fx_progress_anim(20 + i * 3, 14);
        draw_sim_tile(x, y + (1.0f - alpha) * 14.0f, w, tiles[i],
                      reds[i], alpha < 1.0f, 0, 1);
        x += w + 1;
    }
    if (g_multi.win_tile >= 0) {
        float h = w * TILE_IMG_H / TILE_IMG_W;
        float wx = x + 8, wy = y - 5;
        C2D_DrawCircleSolid(wx + w / 2.0f, wy + h / 2.0f, 0.5f,
                            w * 0.95f,
                            fx_col(0xF2, 0xD9, 0x8C, 0.16f));
        C2D_DrawCircleSolid(wx + w / 2.0f, wy + h / 2.0f, 0.5f,
                            w * 0.72f,
                            fx_col(0xF2, 0xD9, 0x8C, 0.22f));
        draw_sim_tile(wx, wy, w, g_multi.win_tile, g_multi.win_red,
                      0, 1, 1);
        draw_text_center(wx + w / 2.0f, y + h + 2, 0.38f,
                         fx_col(0xF2, 0xD9, 0x8C, 1.0f), "和了牌");
        x = wx + w + 1;
    }
    for (i = 0; i < g_multi.meld_count[p]; i++) {
        x += 9;
        x += draw_multi_meld(x, y, w, &g_multi.melds[p][i], 0);
    }
    for (i = 0; i < g_multi.kita_count[p]; i++) {
        x += 4;
        draw_multi_tile_at(x, y + w * TILE_IMG_H / TILE_IMG_W - w, w,
                           30, 0, 1.5707963f, 1, 0, 1);
        x += w * TILE_IMG_H / TILE_IMG_W + 1;
    }
}
/* 役一覧の行を作る (2人対局 build_result_rows と同じ並び) */
static int multi_result_rows(int p, ResultRow *rows, int max_rows)
{
    SimResult *r = &g_multi.results[p];
    int n = 0, i;
    for (i = 0; i < r->yaku_count && n < max_rows; i++) {
        /* オープンリーチ振り込みは「2翻」でなく「役満払い」 */
        int open_pay = r->open_riichi_yakuman &&
            (strcmp(r->yaku[i].name, "オープンリーチ") == 0 ||
             strcmp(r->yaku[i].name, "オープンダブルリーチ") == 0);
        snprintf(rows[n].name, sizeof(rows[n].name), "%s",
                 r->yaku[i].name);
        rows[n].voice[0] = '\0';
        if (r->yaku[i].voice_name)
            snprintf(rows[n].voice, sizeof(rows[n].voice), "%s",
                     r->yaku[i].voice_name);
        if (open_pay)
            snprintf(rows[n].han, sizeof(rows[n].han), "役満払い");
        else
            snprintf(rows[n].han, sizeof(rows[n].han), "%d翻",
                     r->yaku[i].han);
        rows[n].note[0] = '\0';
        rows[n].yakuman = r->yaku[i].han >= 13 || open_pay;
        rows[n].custom = 0;
        rows[n].minus = r->yaku[i].han < 0;
        n++;
    }
    if (n < max_rows &&
        (r->dora_count > 0 || r->ura_count > 0 || r->aka_count > 0 ||
         g_multi.kita_count[p] > 0)) {
        char *dst = rows[n].name;
        size_t left = sizeof(rows[n].name);
        /* r->dora_count には北抜き分 (extra_dora_count) が既に
           含まれている。表示では北抜きを分けて出すので、ドラ側は
           北抜きを引いた数にする (引かないと北抜きが二重に数えられ、
           行の翻数と合計翻数が合わなくなる。2026-12-28 本人報告) */
        int plain_dora = r->dora_count - g_multi.kita_count[p];
        if (plain_dora < 0) plain_dora = 0;
        rows[n].voice[0] = '\0';
        int wrote = 0;
        dst[0] = '\0';
        if (plain_dora > 0) {
            int k = snprintf(dst, left, "ドラ %d", plain_dora);
            if (k > 0 && (size_t)k < left) { dst += k; left -= k; }
            wrote = 1;
        }
        if (r->ura_count > 0) {
            int k = snprintf(dst, left, "%s裏ドラ %d",
                             wrote ? "・" : "", r->ura_count);
            if (k > 0 && (size_t)k < left) { dst += k; left -= k; }
            wrote = 1;
        }
        if (r->aka_count > 0) {
            int k = snprintf(dst, left, "%s赤ドラ %d",
                             wrote ? "・" : "", r->aka_count);
            if (k > 0 && (size_t)k < left) { dst += k; left -= k; }
            wrote = 1;
        }
        if (g_multi.kita_count[p] > 0)
            snprintf(dst, left, "%s北抜き %d", wrote ? "・" : "",
                     g_multi.kita_count[p]);
        /* 北抜きは dora_count に含まれているので足し直さない */
        snprintf(rows[n].han, sizeof(rows[n].han), "%d翻",
                 r->dora_count + r->ura_count + r->aka_count);
        rows[n].note[0] = '\0';
        rows[n].yakuman = 0;
        rows[n].custom = 0;
        rows[n].minus = 0;
        n++;
    }
    return n;
}
/* 結果演出で i 行目が出る時に読み上げる (2人・3人・4人共通)。
 * ボイスON時は打牌音の代わりに読み上げ、OFF時は従来の打牌音。 */
static void play_result_row_sound(int multi, int idx)
{
    static ResultRow rows[RESULT_MAX_ROWS];
    static int owners[RESULT_MAX_ROWS];
    int n = 0, p;
    if (!g_voice_on || g_se_volume <= 0) {
        play_se(SE_DAHAI);
        return;
    }
    if (multi) {
        for (p = 0; p < g_multi.players && n < RESULT_MAX_ROWS; p++)
            if (g_multi.winner_mask & (1 << p)) {
                int m = multi_result_rows(p, rows + n,
                                          RESULT_MAX_ROWS - n);
                int i;
                for (i = 0; i < m; i++) owners[n + i] = p;
                n += m;
            }
    } else {
        int i;
        n = build_result_rows(rows, RESULT_MAX_ROWS);
        for (i = 0; i < n; i++)
            owners[i] = g_game.winner == 0 && !g_watch ? 0
                        : g_game.winner == 0 ? 2 : 1;
    }
    if (idx >= 0 && idx < n)
        play_voice_row_actor(owners[idx],
                             rows[idx].voice[0] ? rows[idx].voice
                                                : rows[idx].name);
    else
        play_se(SE_DAHAI);
}
static int multi_winner_count(void)
{
    int p, n = 0;
    for (p = 0; p < g_multi.players; p++)
        if (g_multi.winner_mask & (1 << p)) n++;
    return n;
}
static int multi_first_winner(void)
{
    int p;
    for (p = 0; p < g_multi.players; p++)
        if (g_multi.winner_mask & (1 << p)) return p;
    return -1;
}
static void draw_multi_result_top(void)
{
    int p, i;
    draw_result_bg(400);
    if (g_multi.winner_mask != 0) {
        int winner = multi_first_winner();
        int nw = multi_winner_count();
        SimResult *r = &g_multi.results[winner];
        char pill[64], sub[96], names[96] = "";
        if (r->yakuman_count > 0) {
            float pulse = 0.20f + 0.10f * sinf(g_fx_frame * 0.08f);
            draw_rays(200, 112, pulse, g_fx_frame * 0.0022f);
        }
        draw_head(18, 8, 1.15f,
                  winner == 0 ? C2D_Color32(0xF6, 0xE3, 0xA1, 0xFF)
                              : C2D_Color32(0xFF, 0xB3, 0xA1, 0xFF),
                  "和了");
        for (p = 0; p < g_multi.players; p++) {
            if (!(g_multi.winner_mask & (1 << p))) continue;
            if (names[0]) strncat(names, "・",
                                  sizeof(names) - strlen(names) - 1);
            strncat(names, multi_player_name(p),
                    sizeof(names) - strlen(names) - 1);
        }
        draw_text_fit(92, 22, 196, 0.58f,
                      C2D_Color32(0xCF, 0xE3, 0xD8, 0xFF), names);
        if (g_multi.rules.aotenjou) {
            C2D_DrawRectSolid(196, 12, 0.5f, 64, 24,
                              C2D_Color32(0x3C, 0x10, 0x0A, 0x99));
            C2D_DrawRectSolid(196, 12, 0.5f, 64, 2,
                              C2D_Color32(0xFF, 0x8F, 0x76, 0xFF));
            C2D_DrawRectSolid(196, 34, 0.5f, 64, 2,
                              C2D_Color32(0xFF, 0x8F, 0x76, 0xFF));
            C2D_DrawRectSolid(196, 12, 0.5f, 2, 24,
                              C2D_Color32(0xFF, 0x8F, 0x76, 0xFF));
            C2D_DrawRectSolid(258, 12, 0.5f, 2, 24,
                              C2D_Color32(0xFF, 0x8F, 0x76, 0xFF));
            draw_text_center(228, 16, 0.5f,
                             C2D_Color32(0xFF, 0x8F, 0x76, 0xFF),
                             "青天井");
        }
        snprintf(pill, sizeof(pill), "%s %s",
                 g_multi.win_by_tsumo ? "ツモ" : "ロン",
                 sim_tile_name(g_multi.win_tile));
        draw_plate(296, 10, 88, 26, 0);
        draw_text_center(340, 15, 0.52f, COL_PLATE_TEAL, "%s", pill);
        /* ドラ/裏ドラ表示 (2人対局 draw_result_dora と同じ) */
        if (g_multi.rules.dora_display > 0) {
            float cx = 16;
            draw_text(cx, 46, 0.45f, COL_DIM_TEXT, "ドラ表示");
            cx += 62;
            for (i = 0; i < g_multi.dora_count && i < 5; i++) {
                g_next_tile_no_glow = 1;
                draw_sim_tile(cx, 44, RIVER_TILE_W,
                              g_multi.dora_ind[i], 0, 0, 0, 1);
                cx += RIVER_PITCH;
            }
            if (g_multi.riichi[winner]) {
                cx += 8;
                draw_text(cx, 46, 0.45f, COL_DIM_TEXT, "裏ドラ表示");
                cx += 78;
                for (i = 0; i < g_multi.dora_count && i < 5; i++) {
                    g_next_tile_no_glow = 1;
                    draw_sim_tile(cx, 44, RIVER_TILE_W,
                                  g_multi.ura_ind[i], 0, 0, 0, 1);
                    cx += RIVER_PITCH;
                }
            }
        } else {
            draw_text(16, 46, 0.45f, COL_DIM_TEXT, "ドラなし");
        }
        /* 和了手牌 (複数ロンは段組み) */
        {
            int shown = 0;
            for (p = 0; p < g_multi.players; p++) {
                if (!(g_multi.winner_mask & (1 << p))) continue;
                if (nw > 1)
                    draw_text(18, 64 + shown * 24, 0.44f, COL_DIM_TEXT,
                              "%s", multi_player_name(p));
                draw_multi_result_hand(p, 200,
                                       nw == 1 ? 68 : 62 + shown * 24,
                                       368, nw == 1 ? 20 : 15);
                shown++;
            }
        }
        /* 役一覧プレート (2人対局と同じ配置・演出) */
        {
            static ResultRow rows[RESULT_MAX_ROWS];
            int n = 0;
            MjResultPlateLayout lay;
            float total_alpha;
            char buf[64];
            for (p = 0; p < g_multi.players; p++) {
                if (!(g_multi.winner_mask & (1 << p))) continue;
                if (nw > 1 && n < RESULT_MAX_ROWS) {
                    snprintf(rows[n].name, sizeof(rows[n].name), "%s",
                             multi_player_name(p));
                    snprintf(rows[n].han, sizeof(rows[n].han), "%s点",
                             fmt_points(g_multi.win_points[p]));
                    rows[n].note[0] = '\0';
                    rows[n].yakuman = 1;
                    rows[n].custom = 0;
                    rows[n].minus = 0;
                    n++;
                }
                n += multi_result_rows(p, rows + n,
                                       RESULT_MAX_ROWS - n);
            }
            mj_result_plate_layout(n, &lay);
            draw_plate(16, 110, 368, 122, r->yakuman_count > 0);
            for (i = 0; i < n; i++) {
                int col = lay.cols == 1 ? 0 : i / lay.rows_per_col;
                int row = lay.cols == 1 ? i : i % lay.rows_per_col;
                float x = lay.col_x[col];
                float y = 116 + (84.0f - lay.rows_per_col * lay.pitch) /
                                2.0f + row * lay.pitch;
                float alpha = fx_progress(
                    fx_yaku_start() + i * fx_yaku_interval(),
                    FX_YAKU_FADE_FRAMES);
                float dx = (1.0f - alpha) * -18.0f;
                draw_head_fit(x + dx, y, lay.col_w - 64, lay.scale,
                              rows[i].yakuman
                                  ? fx_col(0xF6, 0xE3, 0xA1, alpha)
                                  : fx_col(0xE8, 0xF0, 0xEA, alpha),
                              rows[i].name);
                draw_text_right(x + lay.col_w + dx, y, lay.scale,
                                rows[i].minus
                                    ? fx_col(0xFF, 0x70, 0x70, alpha)
                                    : fx_col(0xF2, 0xD9, 0x8C, alpha),
                                rows[i].han);
            }
            total_alpha = fx_progress(
                fx_yaku_start() + n * fx_yaku_interval(), 12);
            C2D_DrawRectSolid(32, 204, 0.5f, 336, 1,
                              fx_col(0xC9, 0xA8, 0x4C,
                                     0.6f * total_alpha));
            if (r->yakuman_count > 0 && !g_multi.rules.aotenjou &&
                !r->kazoe)
                yakuman_label(buf, sizeof(buf), r->yakuman_count);
            else
                snprintf(buf, sizeof(buf), "合計 %d翻 %d符",
                         g_multi.rules.aotenjou ? r->aotenjou_han
                                                : r->han,
                         r->fu);
            draw_text_fit(34, 208, 190, 0.55f,
                          fx_col(0x7F, 0xE3, 0xD0, total_alpha), buf);
            {
                const char *label = r->limit_name ? r->limit_name : "";
                float lw = text_width(0.55f, label);
                float ls = lw > 130.0f && lw > 0
                               ? 0.55f * 130.0f / lw : 0.55f;
                draw_head(366 - text_width(ls, label), 208, ls,
                          fx_col(0x7F, 0xE3, 0xD0, total_alpha),
                          "%s", label);
            }
        }
        if (r->yakuman_count > 0 && g_fx_frame >= 26 && g_fx_frame < 44) {
            float a = fx_clamp01(1.0f - (g_fx_frame - 26) / 18.0f);
            C2D_DrawRectSolid(0, 0, 0.5f, 400, 240,
                              fx_col(0xFF, 0xF6, 0xD8, 0.45f * a));
        }
        snprintf(sub, sizeof(sub), "%s・%s %s", names,
                 g_multi.win_by_tsumo ? "ツモ" : "ロン",
                 sim_tile_name(g_multi.win_tile));
        draw_result_stamp(g_multi.win_by_tsumo ? "ツモ" : "ロン", sub,
                          winner != 0);
        return;
    }
    /* ---- 流局 (2人対局と同じ様式) ---- */
    draw_head(18, 8, 1.15f, C2D_Color32(0xF6, 0xE3, 0xA1, 0xFF),
              g_multi.abortive ? "途中流局" : "流局");
    draw_text(92, 22, 0.58f, C2D_Color32(0xCF, 0xE3, 0xD8, 0xFF),
              "山が尽きました");
    draw_plate(296, 10, 88, 26, 0);
    draw_text_center(340, 15, 0.52f, COL_PLATE_TEAL, "供託 %d本",
                     g_multi.kyoutaku_before);
    for (p = 0; p < g_multi.players; p++) {
        float y = 52 + p * 34;
        draw_text_fit(18, y, 120, 0.52f,
                      g_multi.tenpai[p]
                          ? C2D_Color32(0x7F, 0xE3, 0xD0, 0xFF)
                          : C2D_Color32(0x8A, 0x97, 0xA3, 0xFF),
                      multi_player_name(p));
        draw_text(140, y, 0.52f, COL_WHITE, "%s%s",
                  g_multi.tenpai[p] ? "聴牌" : "ノーテン",
                  g_multi.nagashi[p] ? " 流し満貫" : "");
        if (g_multi.tenpai[p]) {
            int tiles[14], n = 0, k;
            float hx = 230;
            for (i = 0; i < 34; i++)
                for (k = 0; k < g_multi.hand[p][i] && n < 14; k++)
                    tiles[n++] = i;
            for (i = 0; i < n; i++) {
                draw_sim_tile(hx, y - 2, 11, tiles[i], 0, 0, 0, 1);
                hx += 11;
            }
        }
    }
    draw_plate(16, 196, 368, 36, 0);
    {
        char kbuf[96];
        snprintf(kbuf, sizeof(kbuf), "供託 %d本は次局へ持ち越し",
                 g_multi.kyoutaku_before);
        draw_text_fit(34, 206, 220, 0.52f,
                      C2D_Color32(0x7F, 0xE3, 0xD0, 0xFF), kbuf);
        draw_text_right(366, 206, 0.52f,
                        C2D_Color32(0x7F, 0xE3, 0xD0, 0xFF),
                        "次局は本場+1");
    }
    draw_result_stamp(g_multi.abortive ? "途中流局" : "流局",
                      "山が尽きました", 0);
}
static void draw_multi_result_bottom(void)
{
    float move_alpha = fx_progress(fx_count_start() + 28, 18);
    float btn_alpha = fx_progress(fx_count_start() + 40, 16);
    char buf[192];
    int p;
    draw_result_bg(320);
    if (g_multi.winner_mask != 0) {
        int winner = multi_first_winner();
        if (g_multi.results[winner].yakuman_count > 0)
            draw_rays(160, 44, 0.16f, g_fx_frame * 0.0022f);
        /* 点数カウントアップ (2人対局と同じ対数スケール) */
        {
            float pr = fx_progress(fx_count_start(), FX_COUNT_DUR);
            MjPoints total = mj_points_from_ll(0);
            double target, val;
            for (p = 0; p < g_multi.players; p++)
                if (g_multi.winner_mask & (1 << p))
                    total = mj_points_add(total, g_multi.win_points[p]);
            target = points_to_double(total);
            if (pr >= 1.0f || target <= 0) {
                snprintf(buf, sizeof(buf), "%s点", fmt_points(total));
            } else {
                if ((g_multi.rules.aotenjou || target > 1000000.0) &&
                    target > 100.0)
                    val = 100.0 * exp(log(target / 100.0) * pr);
                else
                    val = target * pr;
                val = floor(val / 100.0) * 100.0;
                if (val < 1.0e16)
                    snprintf(buf, sizeof(buf), "%s点",
                             fmt_points(mj_points_from_ll(
                                 (long long)val)));
                else {
                    int e10 = (int)floor(log10(val));
                    double mant = val / pow(10.0, (double)e10);
                    if (mant >= 9.995) { mant /= 10.0; e10++; }
                    snprintf(buf, sizeof(buf), "%.2f×10^%d点",
                             mant, e10);
                }
            }
            draw_text_center_fit(160, 16, 292, 1.05f,
                                 C2D_Color32(0xF6, 0xE3, 0xA1, 0xFF),
                                 buf);
        }
    } else {
        draw_head_center(160, 16, 1.05f,
                         C2D_Color32(0xF6, 0xE3, 0xA1, 0xFF),
                         g_multi.abortive ? "途中流局" : "流局");
    }
    /* 点数移動 (2人対局 draw_score_move_row と同じ並び) */
    for (p = 0; p < g_multi.players; p++) {
        float y = 64 + p * 24;
        char move[160], delta[96];
        int positive = mj_points_cmp(g_multi.score_delta[p],
                                     mj_points_from_ll(0)) >= 0;
        draw_text_fit(16, y, 76, 0.48f,
                      fx_col(0xE8, 0xF0, 0xEA, move_alpha),
                      multi_player_name(p));
        snprintf(move, sizeof(move), "%s → %s",
                 fmt_points(g_multi.scores_before[p]),
                 fmt_points(g_multi.scores[p]));
        draw_text_fit(96, y, 132, 0.44f,
                      fx_col(0xCF, 0xE3, 0xD8, move_alpha), move);
        snprintf(delta, sizeof(delta), "%s%s", positive ? "+" : "",
                 fmt_points(g_multi.score_delta[p]));
        draw_text_right(304, y, 0.48f,
                        positive ? fx_col(0x7F, 0xE3, 0xD0, move_alpha)
                                 : fx_col(0xFF, 0xB3, 0xA1, move_alpha),
                        delta);
    }
    if (g_multi.winner_mask != 0) {
        snprintf(buf, sizeof(buf), "供託 %d本 / %d本場",
                 g_multi.kyoutaku_before, g_multi.honba_at_result);
        draw_text_center_fit(160, 164, 292, 0.48f,
                             fx_col(0x9D, 0xB8, 0xAB, move_alpha), buf);
    } else {
        snprintf(buf, sizeof(buf), "供託 %d本持ち越し / 次局は%d本場",
                 g_multi.kyoutaku_before, g_multi.honba);
        draw_text_center_fit(160, 164, 292, 0.48f,
                             fx_col(0x9D, 0xB8, 0xAB, move_alpha), buf);
    }
    /* 次局へ / 終局へ / 終了ボタン (2人対局と同じ配置) */
    if (btn_alpha > 0.01f) {
        int match_over = mjm_match_is_over(&g_multi);
        const char *left_label = match_over ? "終局へ (A)" : "次局へ (A)";
        const char *right_label =
            (!match_over &&
             g_multi.rules.match_length == MJG_LENGTH_ENDLESS)
                ? "終局へ (B)" : "終了 (B)";
        float dy = (1.0f - btn_alpha) * 10.0f;
        draw_skin_plate(RESULT_BTN_X0, RESULT_BTN_Y + dy, RESULT_BTN_W,
                   RESULT_BTN_H, 1);
        draw_head_center(RESULT_BTN_X0 + RESULT_BTN_W / 2.0f,
                         RESULT_BTN_Y + 9 + dy, 0.62f,
                         fx_col(0xEA, 0xFF, 0xF8, btn_alpha), "%s",
                         left_label);
        draw_skin_plate(RESULT_BTN_X1, RESULT_BTN_Y + dy, RESULT_BTN_W,
                   RESULT_BTN_H, 0);
        draw_head_center(RESULT_BTN_X1 + RESULT_BTN_W / 2.0f,
                         RESULT_BTN_Y + 9 + dy, 0.62f,
                         fx_col(0xF6, 0xE3, 0xA1, btn_alpha), "%s",
                         right_label);
    }
    if (g_fx_yaku_frame < g_fx_total)
        draw_text_center(160, 226, 0.38f, COL_DIM_TEXT,
                         "ボタンでスキップ");
}
static void draw_multi_end_top(void)
{
    int order[4], i, j;
    draw_result_bg(400);
    draw_head_center(200, 18, 0.9f, COL_ACCENT, "終局");
    draw_text_center_fit(200, 58, 352, 0.5f, COL_DIM_TEXT,
                         match_length_name(g_multi.rules.match_length));
    for (i = 0; i < g_multi.players; i++) order[i] = i;
    for (i = 0; i < g_multi.players; i++)
        for (j = i + 1; j < g_multi.players; j++)
            if (mj_points_cmp(g_multi.scores[order[j]],
                              g_multi.scores[order[i]]) > 0) {
                int t = order[i]; order[i] = order[j]; order[j] = t;
            }
    draw_plate(40, 84, 320, 104, 0);
    for (i = 0; i < g_multi.players; i++) {
        char buf[160];
        int p = order[i];
        snprintf(buf, sizeof(buf), "%d位  %s  %s点", i + 1,
                 multi_player_name(p), fmt_points(g_multi.scores[p]));
        if (i == 0)
            draw_head_center(200, 92 + i * 24, 0.62f, COL_ACCENT,
                             "%s", buf);
        else
            draw_text_center_fit(200, 92 + i * 24, 300, 0.54f,
                                 COL_WHITE, buf);
    }
    draw_text_center_fit(200, 202, 352, 0.48f, COL_DIM_TEXT,
                         g_multi.rules.match_length ==
                                 MJG_LENGTH_ENDLESS
                             ? "エンドレスを終了しました"
                             : g_multi.rules.tobi_nashi
                                   ? "飛びなしで最後まで対局しました"
                                   : "対局が終了しました");
}
static void draw_multi_end_bottom(void)
{
    char buf[192];
    int p;
    draw_result_bg(320);
    draw_head_center(160, 14, 0.65f, COL_ACCENT, "通算成績");
    draw_plate(24, 48, 272, 104, 0);
    snprintf(buf, sizeof(buf), "%d人対局 / %s", g_multi.players,
             match_length_name(g_multi.rules.match_length));
    draw_text_center_fit(160, 62, 252, 0.5f, COL_WHITE, buf);
    if (g_multi.rules.shugi) {
        char *dst = buf;
        size_t left = sizeof(buf);
        int k = snprintf(dst, left, "祝儀通算");
        if (k > 0 && (size_t)k < left) { dst += k; left -= k; }
        for (p = 0; p < g_multi.players; p++) {
            k = snprintf(dst, left, " %s%d枚",
                         p == 0 ? "あなた" : multi_player_name(p) + 3,
                         g_multi.shugi_chips[p]);
            if (k > 0 && (size_t)k < left) { dst += k; left -= k; }
        }
        draw_text_center_fit(160, 90, 252, 0.5f, COL_ACCENT, buf);
    }
    draw_skin_plate(RESULT_BTN_X0, RESULT_BTN_Y, RESULT_BTN_W, RESULT_BTN_H,
               1);
    draw_head_center(RESULT_BTN_X0 + RESULT_BTN_W / 2.0f,
                     RESULT_BTN_Y + 9, 0.62f, COL_WHITE, "もう一度 (A)");
    draw_skin_plate(RESULT_BTN_X1, RESULT_BTN_Y, RESULT_BTN_W, RESULT_BTN_H,
               0);
    draw_head_center(RESULT_BTN_X1 + RESULT_BTN_W / 2.0f,
                     RESULT_BTN_Y + 9, 0.62f, COL_ACCENT, "終了 (B)");
}

/* ---------- リプレイ一覧・牌譜検討 (ホームから入る) ---------- */
typedef struct {
    char name[64];
    long long timestamp;
    int suit, honors, cpu_level, match_length, rounds;
    int wins[2], ron_dealt, steps;
    MjPoints final_scores[2];
} ReplayEntry;
static ReplayEntry g_replay_entries[MJ_REPLAY_MAX_FILES];
static int g_replay_entry_count = 0;
static int g_replay_sel = 0;
static int g_replay_scroll = 0;
static int g_replay_step = 0;
static int g_replay_show_cpu = 0;
#define REPLAY_ROWS 6
#define REPLAY_ROW_Y0 36
#define REPLAY_ROW_PITCH 30
#define REPLAY_ROW_H 28

static int replay_entry_cmp(const void *a, const void *b)
{
    /* 新しい順 (ファイル名に日時が入っている) */
    return strcmp(((const ReplayEntry *)b)->name,
                  ((const ReplayEntry *)a)->name);
}

static void replay_scan(void)
{
    DIR *d;
    struct dirent *e;
    g_replay_entry_count = 0;
    mkdir("sdmc:/3ds", 0777);
    mkdir(SETTINGS_DIR, 0777);
    mkdir(REPLAY_DIR, 0777);
    d = opendir(REPLAY_DIR);
    if (!d) return;
    while ((e = readdir(d)) != NULL &&
           g_replay_entry_count < MJ_REPLAY_MAX_FILES) {
        char path[160];
        ReplayEntry *en;
        if (strncmp(e->d_name, "replay-", 7) != 0) continue;
        snprintf(path, sizeof(path), "%s/%s", REPLAY_DIR, e->d_name);
        if (!mj_replay_load_summary(&g_replay_view, path)) continue;
        en = &g_replay_entries[g_replay_entry_count++];
        memset(en, 0, sizeof(*en));
        strncpy(en->name, e->d_name, sizeof(en->name) - 1);
        en->timestamp = g_replay_view.timestamp;
        en->suit = g_replay_view.suit;
        en->honors = g_replay_view.honors;
        en->cpu_level = g_replay_view.cpu_level;
        en->match_length = g_replay_view.match_length;
        en->rounds = g_replay_view.rounds;
        en->wins[0] = g_replay_view.wins[0];
        en->wins[1] = g_replay_view.wins[1];
        en->ron_dealt = g_replay_view.ron_dealt;
        en->steps = g_replay_view.step_count;
        en->final_scores[0] = g_replay_view.final_scores[0];
        en->final_scores[1] = g_replay_view.final_scores[1];
    }
    closedir(d);
    qsort(g_replay_entries, g_replay_entry_count,
          sizeof(ReplayEntry), replay_entry_cmp);
    if (g_replay_sel >= g_replay_entry_count)
        g_replay_sel = g_replay_entry_count > 0
                     ? g_replay_entry_count - 1 : 0;
    if (g_replay_sel < 0) g_replay_sel = 0;
    g_replay_scroll = 0;
}

static void enter_replay_list(void)
{
    replay_scan();
    g_ui = UI_REPLAY_LIST;
}

static void replay_date_label(char *buf, size_t size, long long ts)
{
    time_t t = (time_t)ts;
    struct tm *tmv = localtime(&t);
    if (tmv)
        snprintf(buf, size, "%04d/%02d/%02d %02d:%02d",
                 tmv->tm_year + 1900, tmv->tm_mon + 1, tmv->tm_mday,
                 tmv->tm_hour, tmv->tm_min);
    else
        snprintf(buf, size, "日時不明");
}

static void draw_replay_list_top(void)
{
    draw_background(400);
    draw_head_center(200, 18, 0.9f, COL_ACCENT, "リプレイ・牌譜検討");
    draw_text_center(200, 56, 0.5f, COL_DIM_TEXT,
                     "保存 %d件 (最大%d件)", g_replay_entry_count,
                     MJ_REPLAY_MAX_FILES);
    if (g_replay_entry_count == 0) {
        draw_text_center(200, 110, 0.6f, COL_WHITE,
                         "保存された対局はまだありません");
        draw_text_center(200, 140, 0.5f, COL_DIM_TEXT,
                         "2人対局を終えると自動で保存されます");
        return;
    }
    {
        const ReplayEntry *en = &g_replay_entries[g_replay_sel];
        char date[32], buf[256];
        int win = mj_points_cmp(en->final_scores[0],
                                en->final_scores[1]);
        replay_date_label(date, sizeof(date), en->timestamp);
        draw_plate(40, 84, 320, 108, 0);
        draw_text_center(200, 94, 0.58f, COL_WHITE, "%s", date);
        snprintf(buf, sizeof(buf), "%s / %s / CPU %s / %d局",
                 en->honors ? "字牌だけ"
                            : suit_name_jp((MjSuit)en->suit),
                 match_length_name(en->match_length),
                 cpu_level_name(en->cpu_level), en->rounds);
        draw_text_center_fit(200, 122, 300, 0.5f, COL_DIM_TEXT, buf);
        snprintf(buf, sizeof(buf), "%s %s点 対 CPU %s点",
                 win > 0 ? "勝ち" : win < 0 ? "負け" : "同点",
                 fmt_points(en->final_scores[0]),
                 fmt_points(en->final_scores[1]));
        draw_text_center_fit(200, 148, 300, 0.55f, COL_ACCENT, buf);
        snprintf(buf, sizeof(buf), "和了 %d回 / 放銃 %d回 / %d手",
                 en->wins[0], en->ron_dealt, en->steps);
        draw_text_center_fit(200, 172, 300, 0.5f, COL_WHITE, buf);
    }
    draw_text_center(200, 212, 0.45f, COL_DIM_TEXT,
                     "A で開く / B で戻る / X で削除");
}

static void draw_replay_list_bottom(void)
{
    int i;
    draw_background(320);
    draw_back_button();
    draw_head_center(160, 6, 0.65f, COL_ACCENT, "リプレイ一覧");
    if (g_replay_entry_count == 0) {
        draw_text_center(160, 110, 0.55f, COL_WHITE, "まだありません");
        return;
    }
    if (g_replay_sel < g_replay_scroll)
        g_replay_scroll = g_replay_sel;
    if (g_replay_sel >= g_replay_scroll + REPLAY_ROWS)
        g_replay_scroll = g_replay_sel - REPLAY_ROWS + 1;
    for (i = 0; i < REPLAY_ROWS; i++) {
        int idx = g_replay_scroll + i;
        float y = REPLAY_ROW_Y0 + i * REPLAY_ROW_PITCH;
        const ReplayEntry *en;
        char date[32], buf[160];
        int win;
        if (idx >= g_replay_entry_count) break;
        en = &g_replay_entries[idx];
        win = mj_points_cmp(en->final_scores[0], en->final_scores[1]);
        replay_date_label(date, sizeof(date), en->timestamp);
        draw_plate(16, y, 288, REPLAY_ROW_H, idx == g_replay_sel);
        snprintf(buf, sizeof(buf), "%s %s CPU%s %s",
                 date, match_length_name(en->match_length),
                 cpu_level_name(en->cpu_level),
                 win > 0 ? "勝ち" : win < 0 ? "負け" : "同点");
        draw_text_fit(28, y + 6, 264, 0.46f,
                      idx == g_replay_sel ? COL_ACCENT : COL_WHITE, buf);
    }
    draw_text_center(160, 222, 0.4f, COL_DIM_TEXT, "%d / %d",
                     g_replay_sel + 1, g_replay_entry_count);
}

static void replay_open_selected(void)
{
    char path[160];
    if (g_replay_entry_count == 0) return;
    snprintf(path, sizeof(path), "%s/%s", REPLAY_DIR,
             g_replay_entries[g_replay_sel].name);
    if (mj_replay_load(&g_replay_view, path) &&
        g_replay_view.step_count > 0) {
        g_replay_step = 0;
        g_replay_show_cpu = 0;
        g_ui = UI_REPLAY_VIEW;
    }
}

static void update_replay_list(u32 down, int touch_down, int tx, int ty)
{
    if (down & KEY_B) { g_ui = UI_PLAYERS; return; }
    if (g_replay_entry_count == 0) {
        if (touch_down && tx >= BACK_X && tx < BACK_X + BACK_W &&
            ty >= BACK_Y && ty < BACK_Y + BACK_H)
            g_ui = UI_PLAYERS;
        return;
    }
    if (down & KEY_DUP)
        g_replay_sel = (g_replay_sel + g_replay_entry_count - 1) %
                       g_replay_entry_count;
    if (down & KEY_DDOWN)
        g_replay_sel = (g_replay_sel + 1) % g_replay_entry_count;
    if (down & KEY_L) {
        g_replay_sel -= REPLAY_ROWS;
        if (g_replay_sel < 0) g_replay_sel = 0;
    }
    if (down & KEY_R) {
        g_replay_sel += REPLAY_ROWS;
        if (g_replay_sel >= g_replay_entry_count)
            g_replay_sel = g_replay_entry_count - 1;
    }
    if (down & KEY_X) {
        char path[160];
        snprintf(path, sizeof(path), "%s/%s", REPLAY_DIR,
                 g_replay_entries[g_replay_sel].name);
        remove(path);
        replay_scan();
        return;
    }
    if (down & KEY_A) { replay_open_selected(); return; }
    if (touch_down) {
        int i;
        if (tx >= BACK_X && tx < BACK_X + BACK_W &&
            ty >= BACK_Y && ty < BACK_Y + BACK_H) {
            g_ui = UI_PLAYERS;
            return;
        }
        for (i = 0; i < REPLAY_ROWS; i++) {
            int idx = g_replay_scroll + i;
            int y = REPLAY_ROW_Y0 + i * REPLAY_ROW_PITCH;
            if (idx < g_replay_entry_count && tx >= 16 && tx < 304 &&
                ty >= y && ty < y + REPLAY_ROW_H) {
                if (idx == g_replay_sel) replay_open_selected();
                else g_replay_sel = idx;
            }
        }
    }
}

/* 牌譜検討: 手牌 (counts) を横一列に描く */
static void replay_draw_hand(const unsigned char counts[MJ_RANKS],
                             float x, float y, float w, MjSuit suit,
                             int face_up)
{
    int r, k;
    float cx = x;
    for (r = 0; r < MJ_RANKS; r++)
        for (k = 0; k < counts[r]; k++) {
            draw_tile_tex(cx, y, w, r, suit, face_up, 0.0f,
                          COL_WHITE, 0.0f);
            cx += w + 1;
        }
}

static void replay_draw_river(const MjReplayStep *st, int player,
                              float x, float y, MjSuit suit)
{
    int i;
    for (i = 0; i < st->discard_count[player]; i++) {
        float tx = x + (i % 12) * 15.0f;
        float ty = y + (i / 12) * 20.0f;
        int last = st->last_discarder == player &&
                   i == st->discard_count[player] - 1;
        draw_tile_tex(tx, ty, 14, st->discards[player][i], suit, 1,
                      0.0f, last ? C2D_Color32(0xFF, 0xF0, 0x90, 0xFF)
                                 : COL_WHITE,
                      last ? 0.35f : 0.0f);
    }
}

static const char *replay_meld_name(int kind, int added)
{
    if (added) return "加槓";
    switch (kind) {
    case MJ_MELD_PON: return "ポン";
    case MJ_MELD_CHI: return "チー";
    case MJ_MELD_KAN_CLOSED: return "暗槓";
    case MJ_MELD_KAN_OPEN: return "大明槓";
    default: return "副露";
    }
}

/* 牌譜検討の副露を牌グラフィックで描く (文字だけにしない)。
 * ポン真ん中横向き・チー左端横向き・大明槓4枚・暗槓両端裏向き・
 * 加槓は横向き牌に重ねる、対局画面と同じ表記。戻り値は消費幅。 */
static float replay_draw_melds(const MjReplayStep *st, int player,
                               float x, float y, float w, MjSuit suit)
{
    float cx = x;
    int i;
    for (i = 0; i < st->meld_count[player] && i < 4; i++) {
        MjMeld m;
        m.kind = (MjMeldKind)st->meld_kind[player][i];
        m.rank = st->meld_rank[player][i];
        m.closed = (m.kind == MJ_MELD_KAN_CLOSED);
        cx += draw_meld(cx, y, w, &m, suit, 0, 0,
                        st->meld_added[player][i]) + 8;
    }
    return cx - x;
}

static void replay_meld_label(char *buf, size_t size,
                              const MjReplayStep *st, int player,
                              MjSuit suit)
{
    int i;
    buf[0] = '\0';
    for (i = 0; i < st->meld_count[player]; i++) {
        char tile[16];
        tile_label(tile, sizeof(tile), st->meld_rank[player][i], suit);
        snprintf(buf + strlen(buf), size - strlen(buf), "%s%s ",
                 replay_meld_name(st->meld_kind[player][i],
                                  st->meld_added[player][i]), tile);
    }
    if (buf[0] == '\0') snprintf(buf, size, "副露なし");
}

static void draw_replay_view_top(void)
{
    const MjReplay *r = &g_replay_view;
    const MjReplayStep *st;
    char buf[256], round[32], melds[128];
    MjSuit suit;
    int i;
    draw_background(400);
    if (r->step_count == 0) {
        draw_text_center(200, 110, 0.6f, COL_WHITE, "牌譜がありません");
        return;
    }
    if (g_replay_step < 0) g_replay_step = 0;
    if (g_replay_step >= r->step_count)
        g_replay_step = r->step_count - 1;
    st = &r->steps[g_replay_step];
    suit = (MjSuit)r->suit;
    round_label(round, sizeof(round), st->round_index);
    draw_head(20, 10, 0.65f, COL_ACCENT, "牌譜検討 %s%s", round,
              st->honba > 0 ? "・本場あり" : "");
    snprintf(buf, sizeof(buf), "あなた %s点 / CPU %s点 / 山%d枚",
             fmt_points(st->scores[0]), fmt_points(st->scores[1]),
             st->wall_remaining);
    draw_text_fit(20, 36, 360, 0.48f, COL_WHITE, buf);
    /* ドラ表示 */
    draw_text(20, 56, 0.45f, COL_DIM_TEXT, "ドラ表示");
    for (i = 0; i < st->dora_indicator_count; i++) {
        g_next_tile_no_glow = 1;
        draw_tile_tex(84 + i * 17, 52, 15, st->dora_indicators[i],
                      suit, 1, 0.0f, COL_WHITE, 0.0f);
    }
    if (st->riichi[1])
        draw_text(300, 56, 0.5f, COL_ACCENT, "%s",
                  st->open_riichi[1] ? "CPUオープンリーチ"
                                     : "CPUリーチ");
    /* CPU手牌 (Yで公開切替) */
    draw_text(20, 82, 0.45f, COL_DIM_TEXT, "CPU %s",
              g_replay_show_cpu ? "" : "(Yで公開)");
    replay_draw_hand(st->hands[1], 20, 100, 17, suit,
                     g_replay_show_cpu);
    replay_meld_label(melds, sizeof(melds), st, 1, suit);
    if (st->meld_count[1] > 0) {
        float used = replay_draw_melds(st, 1, 20, 124, 12, suit);
        draw_text_fit(24 + used, 126, 360 - used, 0.42f,
                      COL_DIM_TEXT, melds);
    } else {
        draw_text_fit(20, 126, 360, 0.42f, COL_DIM_TEXT, melds);
    }
    draw_text(20, 144, 0.45f, COL_DIM_TEXT, "CPUの河");
    replay_draw_river(st, 1, 20, 162, suit);
    draw_text(212, 144, 0.45f, COL_DIM_TEXT, "あなたの河");
    replay_draw_river(st, 0, 212, 162, suit);
}

static void draw_replay_view_bottom(void)
{
    const MjReplay *r = &g_replay_view;
    const MjReplayStep *st;
    char buf[256], melds[128];
    MjSuit suit;
    int matched, total, rate;
    draw_background(320);
    draw_back_button();
    if (r->step_count == 0) return;
    if (g_replay_step < 0) g_replay_step = 0;
    if (g_replay_step >= r->step_count)
        g_replay_step = r->step_count - 1;
    st = &r->steps[g_replay_step];
    suit = (MjSuit)r->suit;
    draw_head_center(160, 6, 0.6f, COL_ACCENT, "%d / %d手",
                     g_replay_step + 1, r->step_count);
    draw_plate(16, 32, 288, 44, 0);
    draw_text_fit(28, 40, 264, 0.5f, COL_WHITE,
                  st->label[0] ? st->label : "盤面");
    if (st->eval_match >= 0) {
        char actual[16], rec[16];
        tile_label(actual, sizeof(actual), st->eval_actual, suit);
        tile_label(rec, sizeof(rec), st->eval_recommended, suit);
        snprintf(buf, sizeof(buf), "あなたの切り %s / 推奨 %s %s",
                 actual, rec,
                 st->eval_match ? "一致" : "不一致");
        draw_text_fit(28, 60, 264, 0.46f,
                      st->eval_match ? COL_ACCENT
                                     : C2D_Color32(0xFF, 0xB0, 0x70,
                                                   0xFF),
                      buf);
    } else if (st->winner >= 0) {
        snprintf(buf, sizeof(buf), "%sの和了",
                 st->winner == 0 ? "あなた" : "CPU");
        draw_text_fit(28, 60, 264, 0.46f, COL_ACCENT, buf);
    }
    /* 一致率バー */
    rate = mj_replay_match_rate(r, &matched, &total);
    if (rate >= 0) {
        snprintf(buf, sizeof(buf), "推奨一致率 %d%% (%d/%d)",
                 rate, matched, total);
        draw_text(16, 84, 0.46f, COL_WHITE, "%s", buf);
        C2D_DrawRectSolid(16, 104, 0.5f, 288, 8,
                          C2D_Color32(0x00, 0x00, 0x00, 0x8C));
        if (rate > 0)
            C2D_DrawRectSolid(16, 104, 0.5f, 288.0f * rate / 100.0f,
                              8, COL_ACCENT);
    }
    replay_meld_label(melds, sizeof(melds), st, 0, suit);
    if (st->meld_count[0] > 0) {
        float used = replay_draw_melds(st, 0, 16, 116, 11, suit);
        draw_text_fit(20 + used, 118, 220 - used, 0.42f,
                      COL_DIM_TEXT, melds);
    } else {
        draw_text_fit(16, 118, 288, 0.42f, COL_DIM_TEXT, melds);
    }
    if (st->riichi[0])
        draw_text(240, 118, 0.46f, COL_ACCENT, "リーチ中");
    replay_draw_hand(st->hands[0], 16, 140, 19, suit, 1);
    /* 操作ボタン */
    draw_plate(16, 196, 64, 34, 0);
    draw_text_center(48, 205, 0.55f, COL_WHITE, "前へ");
    draw_plate(240, 196, 64, 34, 1);
    draw_text_center(272, 205, 0.55f, COL_ACCENT, "次へ");
    draw_text_center(160, 200, 0.42f, COL_DIM_TEXT,
                     "左右で1手 / L・Rで10手");
    draw_text_center(160, 216, 0.42f, COL_DIM_TEXT,
                     "Y CPU手牌 / B 戻る");
}

static void update_replay_view(u32 down, int touch_down, int tx, int ty)
{
    int n = g_replay_view.step_count;
    if (down & KEY_B) { g_ui = UI_REPLAY_LIST; return; }
    if (down & KEY_Y) g_replay_show_cpu = !g_replay_show_cpu;
    if (down & KEY_DLEFT) g_replay_step--;
    if (down & KEY_DRIGHT) g_replay_step++;
    if (down & KEY_L) g_replay_step -= 10;
    if (down & KEY_R) g_replay_step += 10;
    if (down & KEY_DUP) g_replay_step = 0;
    if (down & KEY_DDOWN) g_replay_step = n - 1;
    if (touch_down) {
        if (tx >= BACK_X && tx < BACK_X + BACK_W &&
            ty >= BACK_Y && ty < BACK_Y + BACK_H) {
            g_ui = UI_REPLAY_LIST;
            return;
        }
        if (tx >= 16 && tx < 80 && ty >= 196 && ty < 230)
            g_replay_step--;
        if (tx >= 240 && tx < 304 && ty >= 196 && ty < 230)
            g_replay_step++;
    }
    if (g_replay_step < 0) g_replay_step = 0;
    if (n > 0 && g_replay_step >= n) g_replay_step = n - 1;
}


int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;

    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();
    g_top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    g_bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    g_textbuf = C2D_TextBufNew(32768);
    /* フォント読み込み (優先順: 同梱2系統 → システム → 既定)。
     * 見出し=筆文字 Yuji Syuku、本文=明朝 Shippori Mincho の
     * サブセットを mkbcfnt で変換したもの (build_fonts.sh)。
     * 本体フォントには頼らない。片方だけ読めたらもう片方も代用する。 */
    romfsInit();
    settings_load();
    gacha_load_file();
    apply_bias();
    bgm_init();
    se_init();
    voice_init();
    bgm_set_master_volume(g_bgm_volume / 100.0f);
    se_set_master_volume(g_se_volume / 100.0f);
    voice_set_master_volume(g_se_volume / 100.0f);
    custom_yaku_load_file();
    if (!g_notice_seen) g_ui = UI_NOTICE;
    g_tiles = C2D_SpriteSheetLoad("romfs:/tiles.t3x");
    g_buttons = C2D_SpriteSheetLoad("romfs:/buttons.t3x");
    g_font_body = C2D_FontLoad("romfs:/font-body.bcfnt");
    g_font_head = C2D_FontLoad("romfs:/font-head.bcfnt");
    if (g_font_body && g_font_head) {
        g_font_source = "ROMFS2";
    } else if (g_font_body || g_font_head) {
        if (!g_font_body) g_font_body = g_font_head;
        if (!g_font_head) g_font_head = g_font_body;
        g_font_source = "ROMFS1";
    } else {
        g_font_body = C2D_FontLoadSystem(CFG_REGION_JPN);
        g_font_head = g_font_body;
        if (g_font_body) g_font_source = "SYSTEM";
    }
    /* 自作役の名前専用にシステムフォントも読む。読めなければ
     * 本文フォントで描く (任意の漢字は欠ける)。 */
    g_font_system = g_font_source[0] == 'S'
                  ? g_font_body
                  : C2D_FontLoadSystem(CFG_REGION_JPN);

    while (aptMainLoop()) {
        touchPosition touch;
        u32 down;
        int touch_down = 0, tx = 0, ty = 0;
        int touch_held = 0, hx = 0, hy = 0;

        hidScanInput();
        g_frame_counter++;
        down = hidKeysDown();
        /* メニュー系画面は1曲目、対局中リーチなしは2曲目 (控えめ)、
         * どちらかがリーチしたら3曲目。結果画面ではフェードアウト。 */
        se_update();
        voice_update();
        bgm_update(g_bgm_override >= 0 ? (BgmMode)g_bgm_override
                   : g_bgm_volume <= 0 ? BGM_OFF
                   : g_ui == UI_GAME
                       ? ((g_game.riichi[0] || g_game.riichi[1])
                              ? BGM_RIICHI : BGM_GAME)
                   : g_ui == UI_HO17
                       ? (g_ho17.phase == HO17_DISCARD ||
                          g_ho17.phase == HO17_RON_PROMPT
                              ? BGM_RIICHI
                          : g_ho17.phase == HO17_DONE ? BGM_OFF
                                                      : BGM_MENU)
                   : g_ui == UI_MULTI
                       ? ((g_multi.riichi[0] || g_multi.riichi[1] ||
                           g_multi.riichi[2] || g_multi.riichi[3])
                              ? BGM_RIICHI : BGM_GAME)
                   : g_ui == UI_RESULT || g_ui == UI_MULTI_RESULT
                       ? BGM_OFF
                                       : BGM_MENU);
        if (down & KEY_TOUCH) {
            hidTouchRead(&touch);
            tx = touch.px;
            ty = touch.py;
            touch_down = 1;
        }
        if (hidKeysHeld() & KEY_TOUCH) {
            hidTouchRead(&touch);
            hx = touch.px;
            hy = touch.py;
            touch_held = 1;
        }

        /* 隠しメニューの入口 (案内は出さない) */
        if (g_ui == UI_PLAYERS && down) {
            static const u32 seq[10] = {
                KEY_DUP, KEY_DUP, KEY_DDOWN, KEY_DDOWN,
                KEY_DLEFT, KEY_DRIGHT, KEY_DLEFT, KEY_DRIGHT,
                KEY_B, KEY_A
            };
            if (down & seq[g_konami_pos]) {
                g_konami_pos++;
                if (g_konami_pos >= 10) {
                    g_konami_pos = 0;
                    g_hidden_page = 0;
                    g_hidden_sel = 0;
                    g_ui = UI_HIDDEN;
                    play_se(SE_HYOSHIGI);
                    down = 0;
                    touch_down = 0;
                }
            } else if (down & (KEY_DUP | KEY_DDOWN | KEY_DLEFT |
                               KEY_DRIGHT | KEY_B | KEY_A)) {
                g_konami_pos = (down & KEY_DUP) ? 1 : 0;
            }
        }

        /* 状態ごとの入力 */
        if (g_ui == UI_NOTICE) {
            if ((down & KEY_A) ||
                (touch_down && tx >= NOTICE_OK_X &&
                 tx < NOTICE_OK_X + NOTICE_OK_W &&
                 ty >= NOTICE_OK_Y && ty < NOTICE_OK_Y + NOTICE_OK_H)) {
                g_notice_seen = 1;
                settings_save();
                g_ui = UI_PLAYERS;
            }
        } else if (g_ui == UI_PLAYERS) {
            if (down & KEY_START) break;
            if (down & KEY_SELECT) enter_update();
            if (down & KEY_DUP)
                g_players_sel = (g_players_sel + 3) % 4;
            if (down & KEY_DDOWN)
                g_players_sel = (g_players_sel + 1) % 4;
            if (down & KEY_X) {
                g_settings_sel = 0;
                g_ui = UI_SETTINGS;
            }
            if ((down & KEY_Y) && g_last_players == 2) start_game();
            if ((down & KEY_Y) && g_last_players >= 3) {
                g_multi_players = g_last_players;
                g_rules_players = g_last_players;
                start_multi_game();
            }
            if (down & KEY_L) enter_sim();
            if (down & KEY_R) enter_replay_list();
            if (down & KEY_A) {
                g_mode_page = 0;
                g_mode_sel = 0;
                g_ui = UI_MODES;
            }
            if (touch_down) {
                int i;
                if (tx >= PL_GEAR_X && tx < PL_GEAR_X + PL_GEAR_W &&
                    ty >= PL_GEAR_Y && ty < PL_GEAR_Y + PL_GEAR_H) {
                    /* 歯車タップで設定画面 */
                    g_settings_sel = 0;
                    g_ui = UI_SETTINGS;
                } else if (tx >= PL_SIM_X && tx < PL_SIM_X + PL_SIM_W &&
                           ty >= PL_SIM_Y && ty < PL_SIM_Y + PL_SIM_H) {
                    enter_sim();   /* 点数シミュレーション */
                } else if (tx >= PL_REPLAY_X &&
                           tx < PL_REPLAY_X + PL_REPLAY_W &&
                           ty >= PL_REPLAY_Y &&
                           ty < PL_REPLAY_Y + PL_REPLAY_H) {
                    enter_replay_list();   /* リプレイ・牌譜検討 */
                } else if (tx >= PL_GACHA_X &&
                           tx < PL_GACHA_X + PL_GACHA_W &&
                           ty >= PL_GACHA_Y &&
                           ty < PL_GACHA_Y + PL_GACHA_H) {
                    enter_gacha();         /* 雀玉ガチャ */
                } else if (g_last_players >= 2 &&
                           tx >= PL_RESUME_X &&
                           tx < PL_RESUME_X + PL_RESUME_W &&
                           ty >= PL_RESUME_Y &&
                           ty < PL_RESUME_Y + PL_RESUME_H) {
                    if (g_last_players >= 3) {
                        g_multi_players = g_last_players;
                        g_rules_players = g_last_players;
                        start_multi_game();
                    } else start_game();   /* 前回再開 */
                } else if (tx >= PL_ROW_X && tx < PL_ROW_X + PL_ROW_W) {
                    for (i = 0; i < 4; i++) {
                        int y = PL_ROW_Y0 + i * PL_ROW_PITCH;
                        if (ty >= y && ty < y + PL_ROW_H) {
                            if (g_players_sel == i) {
                                g_mode_page = 0;
                                g_mode_sel = 0;
                                g_ui = UI_MODES;
                            } else {
                                g_players_sel = i;
                            }
                        }
                    }
                }
            }
        } else if (g_ui == UI_MODES) {
            int idx[MODE_COUNT];
            int players = g_players_sel + 1;
            int n, pages;
            if (players < 1) players = 1;
            if (players > 4) players = 4;
            n = modes_for_players(players, idx);
            pages = mode_pages(players);
            if (pages < 1) pages = 1;
            if (g_mode_sel < 0) g_mode_sel = 0;
            if (n > 0 && g_mode_sel >= n) g_mode_sel = n - 1;
            if (g_mode_page < 0) g_mode_page = 0;
            if (g_mode_page >= pages) g_mode_page = pages - 1;
            if (down & KEY_B) g_ui = UI_PLAYERS;
            if (n > 0 && (down & KEY_DUP))
                g_mode_sel = (g_mode_sel + n - 1) % n;
            if (n > 0 && (down & KEY_DDOWN))
                g_mode_sel = (g_mode_sel + 1) % n;
            /* 1ページだけの時は矢印で選択をリセットしない */
            if (pages > 1 && (down & (KEY_L | KEY_DLEFT))) {
                g_mode_page = (g_mode_page + pages - 1) % pages;
                g_mode_sel = g_mode_page * MODE_PER_PAGE;
            }
            if (pages > 1 && (down & (KEY_R | KEY_DRIGHT))) {
                g_mode_page = (g_mode_page + 1) % pages;
                g_mode_sel = g_mode_page * MODE_PER_PAGE;
            }
            if (down & (KEY_DUP | KEY_DDOWN))
                g_mode_page = g_mode_sel / MODE_PER_PAGE;
            if ((down & KEY_A) && n > 0 &&
                g_mode_sel >= 0 && g_mode_sel < n &&
                g_modes[idx[g_mode_sel]].ready) {
                if (g_modes[idx[g_mode_sel]].action == 1) {
                    enter_sim();
                } else if (g_modes[idx[g_mode_sel]].action == 2) {
                    enter_nanikiru();
                } else if (g_modes[idx[g_mode_sel]].action == 4) {
                    enter_machiate();
                } else if (g_modes[idx[g_mode_sel]].action == 5) {
                    enter_ho17();
                } else if (g_modes[idx[g_mode_sel]].action == 9) {
                    g_rules_players = players;
                    g_multi_players = players;
                    g_rules_sel = 1;
                    g_rules_page = 0;
                    g_rules_focus = 1;
                    g_ui = UI_RULES;
                } else if (g_modes[idx[g_mode_sel]].action >= 6) {
                    enter_solo(g_modes[idx[g_mode_sel]].action - 6);
                } else {
                    g_rules_players = 2;
                    g_rules_sel = 0;
                    g_rules_page = 0;
                    g_rules_focus = 0;
                    g_ui = UI_RULES;
                }
            }
            if (touch_down) {
                int i;
                if (tx >= BACK_X && tx < BACK_X + BACK_W &&
                    ty >= BACK_Y && ty < BACK_Y + BACK_H) {
                    g_ui = UI_PLAYERS;
                } else if (pages > 1 && ty >= MODE_ARROW_Y &&
                           ty < MODE_ARROW_Y + MODE_ARROW_H &&
                           tx >= 16 && tx < 16 + MODE_ARROW_W) {
                    g_mode_page = (g_mode_page + pages - 1) % pages;
                    g_mode_sel = g_mode_page * MODE_PER_PAGE;
                } else if (pages > 1 && ty >= MODE_ARROW_Y &&
                           ty < MODE_ARROW_Y + MODE_ARROW_H &&
                           tx >= 252 && tx < 252 + MODE_ARROW_W) {
                    g_mode_page = (g_mode_page + 1) % pages;
                    g_mode_sel = g_mode_page * MODE_PER_PAGE;
                } else if (tx >= MODE_ROW_X &&
                           tx < MODE_ROW_X + MODE_ROW_W) {
                    for (i = 0; i < MODE_PER_PAGE; i++) {
                        int pos = g_mode_page * MODE_PER_PAGE + i;
                        int y = MODE_ROW_Y0 + i * MODE_ROW_PITCH;
                        if (pos >= 0 && pos < n && ty >= y &&
                            ty < y + MODE_ROW_H) {
                            if (g_mode_sel == pos &&
                                g_modes[idx[pos]].ready) {
                                if (g_modes[idx[pos]].action == 1) {
                                    enter_sim();
                                } else if (g_modes[idx[pos]].action == 2) {
                                    enter_nanikiru();
                                } else if (g_modes[idx[pos]].action == 4) {
                                    enter_machiate();
                                } else if (g_modes[idx[pos]].action == 5) {
                                    enter_ho17();
                                } else if (g_modes[idx[pos]].action == 9) {
                                    g_rules_players = players;
                                    g_multi_players = players;
                                    g_rules_sel = 1;
                                    g_rules_page = 0;
                                    g_rules_focus = 1;
                                    g_ui = UI_RULES;
                                } else if (g_modes[idx[pos]].action >= 6) {
                                    enter_solo(g_modes[idx[pos]].action - 6);
                                } else {
                                    g_rules_players = 2;
                                    g_rules_sel = 0;
                                    g_rules_page = 0;
                                    g_rules_focus = 0;
                                    g_ui = UI_RULES;
                                }
                            } else {
                                g_mode_sel = pos;
                            }
                        }
                    }
                }
            }
        } else if (g_ui == UI_RULES) {
            int pages = (RULE_COUNT + RULE_PER_PAGE - 1) / RULE_PER_PAGE;
            if (down & KEY_B) g_ui = UI_MODES;
            {
                /* カーソルは同じページ内だけをループする。上下は
                 * 行0..2 -> 対局開始 -> 行0.. と巡回し、フッタでは
                 * 左右で ◀ -> 対局開始 -> ▶ -> ◀ と巡回する。
                 * ページをまたぐ自動移動はしない。ページ送りは
                 * ◀▶ で A、L/R、◀▶ タップの明示操作のみ。 */
                int rows = RULE_COUNT - g_rules_page * RULE_PER_PAGE;
                if (rows > RULE_PER_PAGE) rows = RULE_PER_PAGE;
                if (g_rules_focus < 0 || g_rules_focus > 5)
                    g_rules_focus = 0;
                if (g_rules_focus < 3 && g_rules_focus >= rows)
                    g_rules_focus = rows - 1;
                if (down & KEY_DDOWN) {
                    if (g_rules_focus < rows - 1) g_rules_focus++;
                    else if (g_rules_focus < 3) g_rules_focus = 4;
                    else g_rules_focus = 0;
                }
                if (down & KEY_DUP) {
                    if (g_rules_focus == 0) g_rules_focus = 4;
                    else if (g_rules_focus >= 3) g_rules_focus = rows - 1;
                    else g_rules_focus--;
                }
                if (g_rules_focus < 3)
                    g_rules_sel = g_rules_page * RULE_PER_PAGE +
                                  g_rules_focus;
                if (g_rules_focus >= 3) {
                    if (down & KEY_DLEFT)
                        g_rules_focus = 3 + (g_rules_focus - 3 + 2) % 3;
                    if (down & KEY_DRIGHT)
                        g_rules_focus = 3 + (g_rules_focus - 3 + 1) % 3;
                } else if (g_rules_sel == 6) {
                    /* ローカル役は左右/Aで個別設定画面を開く */
                    if (down & (KEY_DLEFT | KEY_DRIGHT | KEY_A))
                        enter_local_rules();
                } else {
                    if (down & KEY_DLEFT)
                        rule_set_value(g_rules_sel,
                                       rule_value(g_rules_sel) - 1);
                    if (down & KEY_DRIGHT)
                        rule_set_value(g_rules_sel,
                                       rule_value(g_rules_sel) + 1);
                }
                if (down & KEY_A) {
                    if (g_rules_focus == 3) {
                        g_rules_page = (g_rules_page + pages - 1) % pages;
                        g_rules_sel = g_rules_page * RULE_PER_PAGE;
                    } else if (g_rules_focus == 5) {
                        g_rules_page = (g_rules_page + 1) % pages;
                        g_rules_sel = g_rules_page * RULE_PER_PAGE;
                    } else if (g_rules_focus == 4) {
                        if (g_rules_players >= 3) start_multi_game();
                        else start_game();
                    } else if (g_rules_sel == 6) {
                        enter_local_rules();
                    } else if (g_rules_sel == 11) {
                        /* ステッパー: Aで+1、上限で下限へ戻る */
                        int lo = g_honors_mode ? 4 : 3;
                        int v = rule_value(11) + 1;
                        rule_set_value(11, v > 16 ? lo : v);
                    } else {
                        rule_set_value(g_rules_sel,
                                       (rule_value(g_rules_sel) + 1) %
                                       g_rule_defs[g_rules_sel].opt_count);
                    }
                }
            }
            if (down & KEY_Y) preset_apply(0);   /* 初期化=標準 */
            if (down & KEY_L) {
                g_rules_page = (g_rules_page + pages - 1) % pages;
                g_rules_sel = g_rules_page * RULE_PER_PAGE;
                g_rules_focus = 0;
            }
            if (down & KEY_R) {
                g_rules_page = (g_rules_page + 1) % pages;
                g_rules_sel = g_rules_page * RULE_PER_PAGE;
                g_rules_focus = 0;
            }
            if (down & KEY_START) {
                if (g_rules_players >= 3) start_multi_game();
                else start_game();
            }
            if (touch_down) {
                int i, p;
                int page = g_rules_page;
                if (tx >= BACK_X && tx < BACK_X + BACK_W &&
                    ty >= BACK_Y && ty < BACK_Y + BACK_H) {
                    g_ui = UI_MODES;
                } else if (tx >= 248 && tx < 308 &&
                           ty >= 6 && ty < 28) {
                    preset_apply(0);
                } else if (ty >= PRESET_Y && ty < PRESET_Y + PRESET_H &&
                           tx >= 16 && tx < 304) {
                    for (p = 0; p < 3; p++)
                        if (tx >= 20 + p * 71 && tx < 20 + p * 71 + 68)
                            preset_apply(p);
                } else if (ty >= RULE_FOOT_Y &&
                           ty < RULE_FOOT_Y + RULE_START_H &&
                           tx >= RULE_START_X &&
                           tx < RULE_START_X + RULE_START_W) {
                    if (g_rules_players >= 3) start_multi_game();
                    else start_game();
                } else if (ty >= RULE_FOOT_Y &&
                           ty < RULE_FOOT_Y + RULE_START_H &&
                           tx >= 16 && tx < 60) {
                    g_rules_page = (page + pages - 1) % pages;
                    g_rules_sel = g_rules_page * RULE_PER_PAGE;
                    g_rules_focus = 3;
                } else if (ty >= RULE_FOOT_Y &&
                           ty < RULE_FOOT_Y + RULE_START_H &&
                           tx >= 260 && tx < 304) {
                    g_rules_page = (page + 1) % pages;
                    g_rules_sel = g_rules_page * RULE_PER_PAGE;
                    g_rules_focus = 5;
                } else if (tx >= RULE_ROW_X &&
                           tx < RULE_ROW_X + RULE_ROW_W) {
                    for (i = 0; i < RULE_PER_PAGE; i++) {
                        int row = page * RULE_PER_PAGE + i;
                        int y = RULE_ROW_Y0 + i * RULE_ROW_PITCH;
                        if (row < RULE_COUNT && ty >= y &&
                            ty < y + RULE_ROW_H) {
                            int k;
                            float seg_w = (float)RULE_SEG_W /
                                          g_rule_defs[row].opt_count;
                            g_rules_sel = row;
                            g_rules_focus = i;
                            if (row == 6) {
                                enter_local_rules();
                                break;
                            }
                            if (row == 11) {
                                /* [-] [N枚] [+] のタップ */
                                float bw = (float)RULE_SEG_W / 3.0f;
                                if (tx >= RULE_SEG_X &&
                                    tx < RULE_SEG_X + bw)
                                    rule_set_value(11,
                                                   rule_value(11) - 1);
                                else if (tx >= RULE_SEG_X + bw * 2 &&
                                         tx < RULE_SEG_X + RULE_SEG_W)
                                    rule_set_value(11,
                                                   rule_value(11) + 1);
                                break;
                            }
                            for (k = 0; k < g_rule_defs[row].opt_count; k++)
                                if (tx >= RULE_SEG_X + k * seg_w &&
                                    tx < RULE_SEG_X + (k + 1) * seg_w)
                                    rule_set_value(row, k);
                        }
                    }
                }
            }
        } else if (g_ui == UI_LOCAL_RULES) {
            /* ローカル役の個別設定 (既存56種+自作+「作る」行)。
             * 絞り込み+ページ送り。B/戻るでルール設定へ戻る。
             * 自作役の行でXを押すと編集画面を開く (それ以外の行では
             * Xは従来どおり表示中をすべてON、YはすべてOFF)。 */
            local_ensure_sel(0);
            if (down & KEY_B) {
                g_ui = UI_RULES;
            } else {
                int count = local_filtered_count();
                int pos = local_sel_pos();
                if (count > 0 && pos >= 0) {
                    /* 十字キーは絞り込み後一覧の中を移動する */
                    if (down & KEY_DLEFT)
                        pos = (pos % 2) ? pos - 1
                              : (pos + 1 < count ? pos + 1 : pos);
                    if (down & KEY_DRIGHT)
                        pos = (pos % 2) ? pos - 1
                              : (pos + 1 < count ? pos + 1 : pos);
                    if (down & KEY_DUP)
                        pos = (pos + count - 2) % count;
                    if (down & KEY_DDOWN)
                        pos = (pos + 2) % count;
                    if (pos != local_sel_pos()) {
                        g_local_sel = local_filtered_at(pos);
                        g_local_page = pos / LOCAL_PER_PAGE;
                        g_local_msg[0] = '\0';
                    }
                    if (down & KEY_A)
                        local_activate_entry(g_local_sel);
                }
                if (g_ui == UI_LOCAL_RULES) {
                    if (down & KEY_L) local_goto_page(g_local_page - 1);
                    if (down & KEY_R) local_goto_page(g_local_page + 1);
                    if (down & KEY_X) {
                        if (local_entry_is_custom(g_local_sel))
                            enter_custom_editor(g_local_sel -
                                                MJ_LOCAL_COUNT);
                        else if (local_entry_is_create(g_local_sel))
                            local_activate_entry(g_local_sel);
                        else
                            local_set_filtered(1);
                    }
                    if (down & KEY_Y) local_set_filtered(0);
                    if (down & KEY_START) {
                        if (g_rules_players >= 3) start_multi_game();
                        else start_game();
                    }
                }
                if (touch_down && g_ui == UI_LOCAL_RULES) {
                    int i;
                    if (tx >= BACK_X && tx < BACK_X + BACK_W &&
                        ty >= BACK_Y && ty < BACK_Y + BACK_H) {
                        g_ui = UI_RULES;
                    } else if (ty >= LOCAL_CHIP_Y &&
                               ty < LOCAL_CHIP_Y + LOCAL_CHIP_H) {
                        for (i = 0; i < LOCAL_FILTER_COUNT; i++)
                            if (tx >= g_local_chip_x[i] &&
                                tx < g_local_chip_x[i] + g_local_chip_w[i]) {
                                g_local_msg[0] = '\0';
                                local_set_filter(i);
                            }
                    } else if (ty >= LOCAL_ALL_Y &&
                               ty < LOCAL_ALL_Y + LOCAL_ALL_H) {
                        if (tx >= LOCAL_GRID_X0 &&
                            tx < LOCAL_GRID_X0 + LOCAL_GRID_W)
                            local_set_filtered(0);
                        else if (tx >= LOCAL_GRID_X1 &&
                                 tx < LOCAL_GRID_X1 + LOCAL_GRID_W)
                            local_set_filtered(1);
                    } else if (ty >= LOCAL_FOOT_Y &&
                               ty < LOCAL_FOOT_Y + LOCAL_FOOT_H &&
                               tx >= 12 && tx < 12 + LOCAL_ARROW_W) {
                        local_goto_page(g_local_page - 1);
                    } else if (ty >= LOCAL_FOOT_Y &&
                               ty < LOCAL_FOOT_Y + LOCAL_FOOT_H &&
                               tx >= 264 && tx < 264 + LOCAL_ARROW_W) {
                        local_goto_page(g_local_page + 1);
                    } else {
                        for (i = 0; i < LOCAL_PER_PAGE; i++) {
                            int idx = local_filtered_at(
                                g_local_page * LOCAL_PER_PAGE + i);
                            int x = (i % 2) ? LOCAL_GRID_X1 : LOCAL_GRID_X0;
                            int y = LOCAL_GRID_Y0 +
                                    (i / 2) * LOCAL_GRID_PITCH;
                            if (idx < 0) break;
                            if (tx >= x && tx < x + LOCAL_GRID_W &&
                                ty >= y && ty < y + LOCAL_GRID_H) {
                                g_local_sel = idx;
                                local_activate_entry(idx);
                                break;
                            }
                        }
                    }
                }
            }
        } else if (g_ui == UI_CUSTOM_EDIT) {
            update_custom_editor(down, touch_down, tx, ty);
        } else if (g_ui == UI_SETTINGS) {
            if (down & KEY_B) {
                g_ui = UI_PLAYERS;
            } else {
                if (down & KEY_DUP)
                    g_settings_sel = (g_settings_sel + 8) % 9;
                if (down & KEY_DDOWN)
                    g_settings_sel = (g_settings_sel + 1) % 9;
                if (g_settings_sel < 8) {
                    if (g_settings_sel == 4) {
                        /* 赤ドラ枚数: 左右で増減、A で次の枚数へ循環 */
                        if (down & KEY_DLEFT)
                            settings_set_value(4, g_aka_count - 1);
                        if (down & KEY_DRIGHT)
                            settings_set_value(4, g_aka_count + 1);
                        if (down & KEY_A)
                            settings_set_value(4, (g_aka_count + 1) %
                                               (MJG_MAX_AKA + 1));
                    } else if (g_settings_sel == 5 ||
                               g_settings_sel == 6) {
                        /* 音量: 左右で5刻み、A で+5 (100の次は0=OFF) */
                        int cur = g_settings_sel == 5 ? g_bgm_volume
                                                      : g_se_volume;
                        int nv = cur;
                        if (down & KEY_DLEFT) nv = cur - 5;
                        if (down & KEY_DRIGHT) nv = cur + 5;
                        if (down & KEY_A) nv = cur >= 100 ? 0 : cur + 5;
                        if (nv != cur) {
                            settings_set_value(g_settings_sel, nv);
                            if (g_settings_sel == 6)
                                play_se(SE_DAHAI);  /* 試聴 */
                        }
                    } else {
                        if (down & KEY_DLEFT)
                            settings_set_value(g_settings_sel, 0);
                        if (down & KEY_DRIGHT)
                            settings_set_value(g_settings_sel, 1);
                        if (down & KEY_A) {
                            int val = g_settings_sel == 0
                                ? (int)g_assist_mode
                                : g_settings_sel == 1 ? g_naki_nashi
                                : g_settings_sel == 2 ? g_auto_win
                                : g_settings_sel == 7 ? g_voice_on
                                : g_aotenjou;
                            settings_set_value(g_settings_sel, !val);
                        }
                    }
                } else if (down & KEY_A) {
                    g_ui = UI_PLAYERS;
                }
                if (touch_down) {
                    int i;
                    if (tx >= SET_ROW_X && tx < SET_ROW_X + SET_ROW_W &&
                        ty >= SET_BACK_Y && ty < SET_BACK_Y + SET_BACK_H) {
                        g_ui = UI_PLAYERS;
                    } else for (i = 0; i < 8; i++) {
                        int y = SET_ROW_Y0 + i * SET_ROW_PITCH;
                        if (ty >= y && ty < y + SET_ROW_H &&
                            tx >= SET_ROW_X && tx < SET_ROW_X + SET_ROW_W) {
                            g_settings_sel = i;
                            if (i == 4) {
                                int k;
                                for (k = 0; k <= MJG_MAX_AKA; k++)
                                    if (tx >= 152 + k * 27 &&
                                        tx < 152 + k * 27 + 26)
                                        settings_set_value(4, k);
                            } else if (i == 5 || i == 6) {
                                if (tx >= SET_SLIDER_X - 8 &&
                                    tx < SET_SLIDER_X + SET_SLIDER_W + 8) {
                                    int v = (tx - SET_SLIDER_X) * 100 /
                                            SET_SLIDER_W;
                                    settings_set_value(i, v);
                                    if (i == 6) play_se(SE_DAHAI);
                                }
                            } else if (tx >= SET_SEG_L_X &&
                                       tx < SET_SEG_L_X + SET_SEG_W)
                                settings_set_value(i, 0);
                            else if (tx >= SET_SEG_R_X &&
                                     tx < SET_SEG_R_X + SET_SEG_W)
                                settings_set_value(i, 1);
                        }
                    }
                }
                /* スライダーのドラッグ (押し続けながら横移動) */
                if (touch_held && !touch_down) {
                    int i;
                    for (i = 5; i < 7; i++) {
                        int y = SET_ROW_Y0 + i * SET_ROW_PITCH;
                        if (hy >= y && hy < y + SET_ROW_H &&
                            hx >= SET_SLIDER_X - 8 &&
                            hx < SET_SLIDER_X + SET_SLIDER_W + 8) {
                            g_settings_sel = i;
                            settings_set_value(i, (hx - SET_SLIDER_X) *
                                               100 / SET_SLIDER_W);
                        }
                    }
                }
            }
        } else if (g_ui == UI_UPDATE) {
            UpdaterState st = updaterGetState();
            updaterStep();
            if (st == UPDATER_DONE && down) {
                /* 完了後は、何かボタンを押したら自動で再起動する
                 * (自タイトルを chainload してメインループを抜ける) */
                aptSetChainloader(0x000400000FF00200ULL, MEDIATYPE_SD);
                break;
            }
            if (updaterIsBusy()) {
                /* 外れた2枚は少し見せてから裏に戻す */
                if (g_upd_pending_timer > 0 &&
                    --g_upd_pending_timer == 0)
                    upd_game_hide_pending(&g_upd_game);
                if (updaterCanCancel() &&
                    ((down & KEY_B) ||
                     (touch_down && tx >= 100 && tx < 220 &&
                      ty >= UPD_GAME_STRIP_Y &&
                      ty < UPD_GAME_STRIP_Y + UPD_GAME_STRIP_H)))
                    updaterRequestCancel();
                else if (touch_down)
                    upd_game_touch(tx, ty);
            } else if (g_ver_confirm) {
                int tap_ok = touch_down && tx >= VER_BTN_X0 &&
                             tx < VER_BTN_X0 + VER_BTN_W &&
                             ty >= VER_BTN_Y && ty < VER_BTN_Y + VER_BTN_H;
                int tap_no = touch_down && tx >= VER_BTN_X1 &&
                             tx < VER_BTN_X1 + VER_BTN_W &&
                             ty >= VER_BTN_Y && ty < VER_BTN_Y + VER_BTN_H;
                if ((down & KEY_A) || tap_ok) {
                    g_ver_confirm = 0;
                    updaterStartInstallVersion(g_ver_sel);
                } else if ((down & KEY_B) || tap_no) {
                    g_ver_confirm = 0;
                }
            } else if (st == UPDATER_ERROR && updaterCanRetryInstall()) {
                int tap_ok = touch_down && tx >= VER_BTN_X0 &&
                             tx < VER_BTN_X0 + VER_BTN_W &&
                             ty >= VER_BTN_Y && ty < VER_BTN_Y + VER_BTN_H;
                int tap_no = touch_down && tx >= VER_BTN_X1 &&
                             tx < VER_BTN_X1 + VER_BTN_W &&
                             ty >= VER_BTN_Y && ty < VER_BTN_Y + VER_BTN_H;
                if ((down & KEY_A) || tap_ok) {
                    updaterRetryInstall();
                } else if ((down & KEY_B) || tap_no) {
                    updaterReset();
                    g_ui = UI_PLAYERS;
                }
            } else if (st == UPDATER_LIST_READY) {
                int count = updaterVersionCount();
                if (count < 0) count = 0;
                if (count == 0) {
                    g_ver_sel = 0;
                    g_ver_scroll = 0;
                } else {
                    if (down & KEY_DOWN) g_ver_sel++;
                    if (down & KEY_UP) g_ver_sel--;
                    if (g_ver_sel < 0) g_ver_sel = 0;
                    if (g_ver_sel > count - 1) g_ver_sel = count - 1;
                }
                if (count > 0 && touch_down && tx >= VER_ROW_X &&
                    tx < VER_ROW_X + VER_ROW_W && ty >= VER_ROW_Y0) {
                    int idx = g_ver_scroll + (ty - VER_ROW_Y0) / VER_ROW_PITCH;
                    if (idx >= 0 && idx < count &&
                        idx < g_ver_scroll + VER_ROWS_VISIBLE) {
                        if (idx == g_ver_sel) {
                            const UpdaterVersionEntry *e =
                                updaterVersionAt(idx);
                            if (e && !e->blocked) g_ver_confirm = 1;
                        } else {
                            g_ver_sel = idx;
                        }
                    }
                }
                if (count > 0) {
                    if (g_ver_scroll < 0) g_ver_scroll = 0;
                    if (g_ver_sel < g_ver_scroll) g_ver_scroll = g_ver_sel;
                    if (g_ver_sel >= g_ver_scroll + VER_ROWS_VISIBLE)
                        g_ver_scroll = g_ver_sel - VER_ROWS_VISIBLE + 1;
                    if (g_ver_scroll < 0) g_ver_scroll = 0;
                }
                if (count > 0 && (down & KEY_A)) {
                    const UpdaterVersionEntry *e = updaterVersionAt(g_ver_sel);
                    if (e && !e->blocked) g_ver_confirm = 1;
                }
                if (down & KEY_B) {
                    updaterReset();
                    g_ui = UI_PLAYERS;
                }
            } else {
                if ((down & KEY_B) ||
                    (touch_down && tx >= 100 && tx < 220 &&
                     ty >= 90 && ty < 134)) {
                    updaterReset();
                    g_ui = UI_PLAYERS;
                }
            }
        } else if (g_ui == UI_SIM) {
            update_sim(down, touch_down, tx, ty);
        } else if (g_ui == UI_NANIKIRU) {
            update_nanikiru(down, touch_down, tx, ty);
        } else if (g_ui == UI_MACHIATE) {
            update_machiate(down, touch_down, tx, ty);
        } else if (g_ui == UI_SOLO) {
            update_solo(down, touch_down, tx, ty);
        } else if (g_ui == UI_GACHA) {
            update_gacha(down, touch_down, tx, ty);
        } else if (g_ui == UI_GACHA) {
            update_gacha(down, touch_down, tx, ty);
        } else if (g_ui == UI_HIDDEN) {
            update_hidden(down, touch_down, tx, ty);
        } else if (g_ui == UI_HO17) {
            update_ho17(down, touch_down, tx, ty);
        } else if (g_ui == UI_REPLAY_LIST) {
            update_replay_list(down, touch_down, tx, ty);
        } else if (g_ui == UI_REPLAY_VIEW) {
            update_replay_view(down, touch_down, tx, ty);
        } else if (g_ui == UI_GAME) {
            if (down & KEY_START) {
                g_watch = 0;
                g_ui = UI_PLAYERS;
            } else {
                update_game(down, touch_down, tx, ty);
            }
        } else if (g_ui == UI_MULTI) {
            if (down & KEY_START) g_ui = UI_PLAYERS;
            else update_multi(down, touch_down, tx, ty);
        } else if (g_ui == UI_MULTI_RESULT) {
            g_fx_frame++; /* アニメーションは読み上げ中も止めない */
            if (g_fx_yaku_frame < g_fx_total) {
                /* 演出中: 任意ボタン/タッチでスキップ (2人対局と同じ) */
                if (down || touch_down) {
                    g_fx_yaku_frame = g_fx_total;
                    if (g_fx_frame < 42) g_fx_frame = 42;
                    voice_stop();
                } else if (g_voice_on && voice_is_busy() &&
                           g_fx_yaku_frame >= fx_yaku_start() &&
                           g_fx_yaku_frame < fx_count_start()) {
                    /* 読み上げ中は次の役を出さない (アニメーションは継続) */
                } else {
                    int i;
                    g_fx_yaku_frame++;
                    for (i = 0; i < g_fx_yaku_n; i++)
                        if (g_fx_yaku_frame == fx_yaku_start() +
                                              i * fx_yaku_interval() +
                                              fx_yaku_sound_delay())
                            play_result_row_sound(1, i);
                }
            } else if (down & KEY_A) {
                if (mjm_match_is_over(&g_multi)) g_ui = UI_MULTI_END;
                else multi_next_round();
            } else if (down & KEY_B) {
                if (!mjm_match_is_over(&g_multi) &&
                    g_multi.rules.match_length == MJG_LENGTH_ENDLESS)
                    g_ui = UI_MULTI_END;
                else g_ui = UI_PLAYERS;
            } else if (touch_down) {
                if (tx >= RESULT_BTN_X0 &&
                    tx < RESULT_BTN_X0 + RESULT_BTN_W &&
                    ty >= RESULT_BTN_Y && ty < RESULT_BTN_Y + RESULT_BTN_H) {
                    if (mjm_match_is_over(&g_multi)) g_ui = UI_MULTI_END;
                    else multi_next_round();
                } else if (tx >= RESULT_BTN_X1 &&
                           tx < RESULT_BTN_X1 + RESULT_BTN_W &&
                           ty >= RESULT_BTN_Y &&
                           ty < RESULT_BTN_Y + RESULT_BTN_H) {
                    if (!mjm_match_is_over(&g_multi) &&
                        g_multi.rules.match_length == MJG_LENGTH_ENDLESS)
                        g_ui = UI_MULTI_END;
                    else g_ui = UI_PLAYERS;
                }
            }
        } else if (g_ui == UI_MULTI_END) {
            if (down & KEY_A) start_multi_game();
            else if (down & KEY_B) g_ui = UI_PLAYERS;
            else if (touch_down) {
                if (tx >= RESULT_BTN_X0 &&
                    tx < RESULT_BTN_X0 + RESULT_BTN_W &&
                    ty >= RESULT_BTN_Y && ty < RESULT_BTN_Y + RESULT_BTN_H)
                    start_multi_game();
                else if (tx >= RESULT_BTN_X1 &&
                         tx < RESULT_BTN_X1 + RESULT_BTN_W &&
                         ty >= RESULT_BTN_Y &&
                         ty < RESULT_BTN_Y + RESULT_BTN_H)
                    g_ui = UI_PLAYERS;
            }
        } else if (g_ui == UI_MATCH_END) {
            if (down & KEY_X) replay_save_current(1);
            else if (down & KEY_A) start_game();
            else if (down & KEY_B) g_ui = UI_PLAYERS;
            else if (touch_down) {
                if (tx >= 24 && tx < 296 && ty >= 156 && ty < 176)
                    replay_save_current(1);
                else if (tx >= RESULT_BTN_X0 &&
                    tx < RESULT_BTN_X0 + RESULT_BTN_W &&
                    ty >= RESULT_BTN_Y && ty < RESULT_BTN_Y + RESULT_BTN_H)
                    start_game();
                else if (tx >= RESULT_BTN_X1 &&
                         tx < RESULT_BTN_X1 + RESULT_BTN_W &&
                         ty >= RESULT_BTN_Y &&
                         ty < RESULT_BTN_Y + RESULT_BTN_H)
                    g_ui = UI_PLAYERS;
            }
        } else if (g_ui == UI_RESULT) {
            g_fx_frame++; /* アニメーションは読み上げ中も止めない */
            if (g_fx_yaku_frame < g_fx_total) {
                /* 演出中: 任意ボタン/タッチでスキップ (その入力では
                   次局へ進まない) */
                if (down || touch_down) {
                    g_fx_yaku_frame = g_fx_total;
                    if (g_fx_frame < 42) g_fx_frame = 42;
                    voice_stop();
                } else if (g_voice_on && voice_is_busy() &&
                           g_fx_yaku_frame >= fx_yaku_start() &&
                           g_fx_yaku_frame < fx_count_start()) {
                    /* 読み上げ中は次の役を出さない (アニメーションは継続) */
                } else {
                    int i;
                    g_fx_yaku_frame++;
                    /* 役が表示されてから読み上げ (OFF時は打牌音)。
                     * フェードイン開始と同時に鳴らすと、まだ見えて
                     * いない役を先に読んでしまうため完了後に鳴らす。 */
                    for (i = 0; i < g_fx_yaku_n; i++)
                        if (g_fx_yaku_frame == fx_yaku_start() +
                                              i * fx_yaku_interval() +
                                              fx_yaku_sound_delay())
                            play_result_row_sound(0, i);
                }
            } else if (g_watch && ++g_result_timer > 180) {
                g_result_timer = 0;
                if (mjg_match_is_over(&g_game)) {
                    g_watch = 0;
                    g_ui = UI_MATCH_END;
                } else rematch();
            } else if (down & KEY_A) {
                if (mjg_match_is_over(&g_game)) g_ui = UI_MATCH_END;
                else rematch();
            } else if (down & KEY_B) {
                g_watch = 0;
                if (!mjg_match_is_over(&g_game) &&
                    g_game.match_length == MJG_LENGTH_ENDLESS)
                    g_ui = UI_MATCH_END;
                else
                    g_ui = UI_PLAYERS;
            } else if (touch_down) {
                if (tx >= RESULT_BTN_X0 &&
                    tx < RESULT_BTN_X0 + RESULT_BTN_W &&
                    ty >= RESULT_BTN_Y && ty < RESULT_BTN_Y + RESULT_BTN_H) {
                    if (mjg_match_is_over(&g_game)) g_ui = UI_MATCH_END;
                    else rematch();
                } else if (tx >= RESULT_BTN_X1 &&
                         tx < RESULT_BTN_X1 + RESULT_BTN_W &&
                         ty >= RESULT_BTN_Y &&
                         ty < RESULT_BTN_Y + RESULT_BTN_H) {
                    if (!mjg_match_is_over(&g_game) &&
                        g_game.match_length == MJG_LENGTH_ENDLESS)
                        g_ui = UI_MATCH_END;
                    else
                        g_ui = UI_PLAYERS;
                }
            }
        }

        /* 雀玉: 終局 +100 / 1位で終局 +150。途中終了では付かない。
         * 終局画面へ入る遷移で1回だけ付ける (観戦は除く) */
        {
            static UiState prev_end_ui = UI_PLAYERS;
            if (!g_watch && prev_end_ui != UI_MATCH_END &&
                g_ui == UI_MATCH_END) {
                gacha_gain(100, "対局終了");
                if (mj_points_cmp(g_game.scores[0],
                                  g_game.scores[1]) >= 0)
                    gacha_gain(150, "1位で終局");
            }
            if (prev_end_ui != UI_MULTI_END && g_ui == UI_MULTI_END) {
                int p, first = 1;
                gacha_gain(100, "対局終了");
                for (p = 1; p < g_multi.players; p++)
                    if (mj_points_cmp(g_multi.scores[0],
                                      g_multi.scores[p]) < 0)
                        first = 0;
                if (first) gacha_gain(150, "1位で終局");
            }
            prev_end_ui = g_ui;
        }

        /* リプレイ記録: 盤面が変わった手だけを積む。
         * 終局に入ったら自動保存 (設定ON時)、対局系画面を離れたら
         * 未保存分を保存する (途中終了でも牌譜が残る)。 */
        {
            static UiState prev_ui = UI_PLAYERS;
            if (g_ui == UI_GAME || g_ui == UI_RESULT ||
                g_ui == UI_MATCH_END)
                replay_record();
            if (g_ui == UI_MATCH_END)
                replay_save_current(0);
            if ((prev_ui == UI_GAME || prev_ui == UI_RESULT ||
                 prev_ui == UI_MATCH_END) &&
                g_ui != UI_GAME && g_ui != UI_RESULT &&
                g_ui != UI_MATCH_END)
                replay_save_current(0);
            prev_ui = g_ui;
        }

        /* ドラ光らせ対象を画面ごとに積む (対局・結果・17歩・牌譜。
         * 裏ドラは積まないので光らない) */
        dora_glow_clear();
        if ((g_ui == UI_GAME || g_ui == UI_RESULT) &&
            g_game.dora_display > 0) {
            int i;
            for (i = 0; i < clamp_count(g_game.dora_indicator_count,
                                        MJG_MAX_DORA_INDICATORS); i++) {
                int rank = mjg_dora_rank(g_game.dora_indicators[i]);
                dora_glow_add_tile(rank < 9
                                       ? (int)g_game.suit * 9 + rank
                                       : 27 + (rank - 9));
            }
        } else if ((g_ui == UI_MULTI || g_ui == UI_MULTI_RESULT) &&
                   g_multi.rules.dora_display > 0) {
            int i;
            for (i = 0; i < g_multi.dora_count && i < 5; i++)
                dora_glow_add_indicator(g_multi.dora_ind[i]);
            /* 3人の北抜きドラ (北そのもの) も光らせる */
            if (g_multi.players == 3 && g_multi.rules.kita)
                dora_glow_add_tile(30);
        } else if (g_ui == UI_HO17) {
            dora_glow_add_indicator(g_ho17.dora_ind);
        } else if (g_ui == UI_REPLAY_VIEW &&
                   g_replay_view.step_count > 0) {
            const MjReplayStep *st =
                &g_replay_view.steps[clamp_count(
                    g_replay_step, g_replay_view.step_count - 1)];
            int i;
            for (i = 0; i < st->dora_indicator_count &&
                        i < MJG_MAX_DORA_INDICATORS; i++) {
                int rank = mjg_dora_rank(st->dora_indicators[i]);
                dora_glow_add_tile(rank < 9
                                       ? g_replay_view.suit * 9 + rank
                                       : 27 + (rank - 9));
            }
        }

        /* 描画 */
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C2D_TextBufClear(g_textbuf);
        C2D_TargetClear(g_top, COL_BG_TOP);
        C2D_SceneBegin(g_top);
        if (g_ui == UI_NOTICE)
            draw_home_top("二人打ち・清一色・36枚の短期決戦");
        else if (g_ui == UI_PLAYERS)
            draw_home_top("二人打ち・清一色・36枚の短期決戦");
        else if (g_ui == UI_MODES) draw_modes_top();
        else if (g_ui == UI_RULES) draw_rules_top();
        else if (g_ui == UI_LOCAL_RULES) draw_local_rules_top();
        else if (g_ui == UI_CUSTOM_EDIT) draw_custom_editor_top();
        else if (g_ui == UI_SETTINGS) draw_settings_top();
        else if (g_ui == UI_SIM) draw_sim_top();
        else if (g_ui == UI_NANIKIRU) draw_nanikiru_top();
        else if (g_ui == UI_MACHIATE) draw_machiate_top();
        else if (g_ui == UI_SOLO) draw_solo_top();
        else if (g_ui == UI_GACHA) draw_gacha_top();
        else if (g_ui == UI_HIDDEN) draw_hidden_top();
        else if (g_ui == UI_HO17) draw_ho17_top();
        else if (g_ui == UI_REPLAY_LIST) draw_replay_list_top();
        else if (g_ui == UI_REPLAY_VIEW) draw_replay_view_top();
        else if (g_ui == UI_GAME) draw_game_top();
        else if (g_ui == UI_MULTI) draw_multi_top();
        else if (g_ui == UI_MULTI_RESULT) draw_multi_result_top();
        else if (g_ui == UI_MULTI_END) draw_multi_end_top();
        else if (g_ui == UI_UPDATE) draw_update_top();
        else if (g_ui == UI_MATCH_END) draw_match_end_top();
        else draw_result_top();
        if (g_debug_overlay) {
            static int dbg_frames = 0, dbg_fps = 0;
            static time_t dbg_last = 0;
            time_t now = time(NULL);
            dbg_frames++;
            if (now != dbg_last) {
                dbg_fps = dbg_frames;
                dbg_frames = 0;
                dbg_last = now;
                debug_refresh_system();
            }
            /* 深度は他と同じ0.5で描画順に任せる。0.9にすると
             * 深度テストで後続の文字 (0.5) が矩形に隠れて
             * デバッグ表示が読めなくなる (受付番号3) */
            C2D_DrawRectSolid(0, 0, 0.5f, 312, 80,
                              C2D_Color32(0x00, 0x00, 0x00, 0xAA));
            draw_text(6, 3, 0.42f, COL_WHITE,
                      "v%s FPS %d UI %d FONT %s BGM %d SE %d",
                      APP_VERSION, dbg_fps, (int)g_ui,
                      g_font_source, g_bgm_volume, g_se_volume);
            draw_text(6, 18, 0.42f, COL_DIM_TEXT, "%s", g_dbg_model);
            draw_text(6, 33, 0.42f, COL_DIM_TEXT, "%s", g_dbg_fw);
            draw_text(6, 48, 0.42f, COL_DIM_TEXT, "%s", g_dbg_bat);
            draw_text(6, 63, 0.42f, COL_DIM_TEXT, "%s", g_dbg_misc);
        }

        C2D_TargetClear(g_bottom, COL_BG_BOT);
        C2D_SceneBegin(g_bottom);
        if (g_ui == UI_NOTICE) draw_notice_bottom();
        else if (g_ui == UI_PLAYERS) draw_players_bottom();
        else if (g_ui == UI_MODES) draw_modes_bottom();
        else if (g_ui == UI_RULES) draw_rules_bottom();
        else if (g_ui == UI_LOCAL_RULES) draw_local_rules_bottom();
        else if (g_ui == UI_CUSTOM_EDIT) draw_custom_editor_bottom();
        else if (g_ui == UI_SETTINGS) draw_settings_bottom();
        else if (g_ui == UI_SIM) draw_sim_bottom();
        else if (g_ui == UI_NANIKIRU) draw_nanikiru_bottom();
        else if (g_ui == UI_MACHIATE) draw_machiate_bottom();
        else if (g_ui == UI_SOLO) draw_solo_bottom();
        else if (g_ui == UI_GACHA) draw_gacha_bottom();
        else if (g_ui == UI_HIDDEN) draw_hidden_bottom();
        else if (g_ui == UI_HO17) draw_ho17_bottom();
        else if (g_ui == UI_REPLAY_LIST) draw_replay_list_bottom();
        else if (g_ui == UI_REPLAY_VIEW) draw_replay_view_bottom();
        else if (g_ui == UI_GAME) draw_game_bottom();
        else if (g_ui == UI_MULTI) draw_multi_bottom();
        else if (g_ui == UI_MULTI_RESULT) draw_multi_result_bottom();
        else if (g_ui == UI_MULTI_END) draw_multi_end_bottom();
        else if (g_ui == UI_UPDATE) draw_update_bottom();
        else if (g_ui == UI_MATCH_END) draw_match_end_bottom();
        else draw_result_bottom();
        C3D_FrameEnd(0);
    }

    if (g_tiles) C2D_SpriteSheetFree(g_tiles);
    if (g_buttons) C2D_SpriteSheetFree(g_buttons);
    /* 代用で同一ポインタになっている場合は二重解放しない */
    if (g_font_system && g_font_system != g_font_body &&
        g_font_system != g_font_head)
        C2D_FontFree(g_font_system);
    if (g_font_head && g_font_head != g_font_body)
        C2D_FontFree(g_font_head);
    if (g_font_body) C2D_FontFree(g_font_body);
    voice_exit();
    se_exit();
    bgm_exit();
    romfsExit();
    C2D_TextBufDelete(g_textbuf);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
