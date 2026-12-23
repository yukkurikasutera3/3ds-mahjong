/*
 * main.c - 3DS麻雀 v1.1 (libctru + citro2d)
 *
 * v1.1: システムフォントで日本語表示に対応 (失敗時は既定フォントに
 * フォールバック)。タイトルに GitHub 自己更新 (updater.c) を追加。
 *
 * 遊べる版: 色選択 -> 対局 (ツモ/ロン/リーチ) -> 結果 -> 再戦/タイトル。
 * 対局進行は core/game.c (MjGame)、役・点数は core/mahjong.c に任せる。
 * プレイヤーは下画面タッチで捨て牌を選ぶ (十字キー+A でも可)。
 * 副露 (ポン/チー/カン) は v1 の範囲外。
 *
 * 操作:
 *   タイトル: 上下/左右で色選択, A で開始, START で終了
 *   対局: タッチで牌をタップ (選択 -> もう一度タップで捨てる)
 *         十字キー左右で選択, A で捨てる, X でツモ, Y でリーチ
 *         ロン可能時: A/X か RON ボタンでロン, B か PASS ボタンで見逃し
 *         START でタイトルへ戻る
 *   結果: A で再戦, B でタイトルへ
 */
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include <math.h>
#include <sys/stat.h>

#include "mahjong.h"
#include "assist.h"
#include "game.h"
#include "updater.h"

/* ---------- 色 ---------- */
#define COL_BG_TOP     C2D_Color32(0x1E, 0x5C, 0x40, 0xFF)  /* 卓の緑 */
#define COL_BG_BOT     C2D_Color32(0x14, 0x3D, 0x2A, 0xFF)
#define COL_PANEL      C2D_Color32(0x0E, 0x2E, 0x20, 0xFF)
#define COL_WHITE      C2D_Color32(0xFF, 0xFF, 0xFF, 0xFF)
#define COL_BLACK      C2D_Color32(0x18, 0x18, 0x18, 0xFF)
#define COL_TILE_FACE  C2D_Color32(0xF8, 0xF4, 0xE8, 0xFF)
#define COL_TILE_EDGE  C2D_Color32(0x60, 0x58, 0x48, 0xFF)
#define COL_TILE_BACK  C2D_Color32(0xD8, 0x6A, 0x20, 0xFF)
#define COL_TILE_SEL   C2D_Color32(0xFF, 0xD5, 0x40, 0xFF)
#define COL_BTN        C2D_Color32(0x2E, 0x7C, 0xB0, 0xFF)
#define COL_BTN_OFF    C2D_Color32(0x55, 0x5F, 0x5A, 0xFF)
#define COL_BTN_RON    C2D_Color32(0xC0, 0x30, 0x28, 0xFF)
#define COL_ACCENT     C2D_Color32(0xFF, 0xD5, 0x40, 0xFF)
#define COL_MAN        C2D_Color32(0x8B, 0x1A, 0x1A, 0xFF)
#define COL_PIN        C2D_Color32(0x1A, 0x3F, 0x8B, 0xFF)
#define COL_SOU        C2D_Color32(0x1E, 0x6B, 0x30, 0xFF)
#define COL_GREEN_TILE C2D_Color32(0x00, 0x96, 0x3C, 0xFF)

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
#define RIVER_TILE_W 14.5f
#define RIVER_TILE_H (RIVER_TILE_W * TILE_IMG_H / TILE_IMG_W)  /* 19.3 */
#define RIVER_PITCH 15.5f
#define CENTER_SIZE 92.0f
#define CENTER_X ((400.0f - CENTER_SIZE) / 2.0f)
#define CENTER_Y 70.0f
#define RIVER_X ((400.0f - (6 * RIVER_PITCH - 1)) / 2.0f)

static C3D_RenderTarget *g_top, *g_bottom;
static C2D_TextBuf g_textbuf;
/* 使用中のフォントと、その出どころ (タイトル画面の診断表示用)。
 * 優先順: 同梱フォント (romfs の font.bcfnt) → システムフォント → 既定フォント。
 * v1.1 のシステムフォント方式 (C2D_FontLoadSystem) は実機で日本語が
 * 表示されなかったため、v1.2 からはアプリにフォントを持たせる方式を本命にした。
 * どれも読めなければ g_font は NULL のままで、既定フォント描画に
 * フォールバックする (英数字のみになるが起動だけはできる)。 */
static C2D_Font g_font = NULL;
static C2D_SpriteSheet g_tiles = NULL;  /* romfs:/tiles.t3x (FluffyStuff 30種+裏) */
static C2D_SpriteSheet g_buttons = NULL; /* romfs:/buttons.t3x (Neonボタン11枚) */
static const char *g_font_source = "DEFAULT";

/* 全テキストはこの2関数を通る。フォントがあれば C2D_TextFontParse、
 * なければ従来の C2D_TextParse でパースする。
 * 注意 (v1.3 で修正した真因): C2D_TextParse / C2D_TextFontParse の戻り値は
 * 成功時に「処理が止まった位置へのポインタ」(通常は末尾の '\0') で、
 * 失敗時のみ NULL。v1.1〜v1.2 は成功判定を逆に書いていたため、
 * 全テキストが描画されずに戻っていた (citro2d 1.7.0 の c2d/text.h 参照)。 */
static const char *text_parse(C2D_Text *t, const char *buf)
{
    if (g_font) return C2D_TextFontParse(t, g_font, g_textbuf, buf);
    return C2D_TextParse(t, g_textbuf, buf);
}

static void draw_text(float x, float y, float scale, u32 color, const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    C2D_Text t;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (text_parse(&t, buf) == NULL) return;
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor, x, y, 0.5f, scale, scale, color);
}

static void draw_text_center(float cx, float y, float scale, u32 color, const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    C2D_Text t;
    float w = 0, h = 0;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (text_parse(&t, buf) == NULL) return;
    C2D_TextOptimize(&t);
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    C2D_DrawText(&t, C2D_WithColor, cx - w / 2.0f, y, 0.5f, scale, scale, color);
}


/*
 * 漆黒プレート (Neonボタンの世界観に寄せた共通UI部品)。
 * 影 + 金縁 + 縦グラデーション3帯 + 上端ハイライト + 内側細線 +
 * 四隅の金L字。selected 時は金縁を明るくし左に青緑のアクセント帯。
 * 設定画面・アシストパネル・補助ボタンで共通に使う。
 */
#define COL_PLATE_BORDER     C2D_Color32(0x8A, 0x6D, 0x2F, 0xFF)
#define COL_PLATE_BORDER_SEL C2D_Color32(0xE8, 0xC8, 0x5A, 0xFF)
#define COL_PLATE_TOP        C2D_Color32(0x1C, 0x34, 0x42, 0xFF)
#define COL_PLATE_MID        C2D_Color32(0x10, 0x22, 0x2E, 0xFF)
#define COL_PLATE_BOT        C2D_Color32(0x08, 0x14, 0x1C, 0xFF)
#define COL_PLATE_TEAL       C2D_Color32(0x3E, 0xD8, 0xC8, 0xFF)
#define COL_PLATE_TEAL_DIM   C2D_Color32(0x1E, 0x6B, 0x62, 0xFF)
#define COL_PLATE_GOLD_DIM   C2D_Color32(0x6B, 0x55, 0x24, 0xFF)

static void draw_plate(float x, float y, float w, float h, int selected)
{
    u32 border = selected ? COL_PLATE_BORDER_SEL : COL_PLATE_BORDER;
    u32 inner = selected ? COL_PLATE_TEAL_DIM : COL_PLATE_GOLD_DIM;
    float band = (h - 2) / 3.0f;
    /* 影 */
    C2D_DrawRectSolid(x + 2, y + 3, 0.5f, w, h,
                      C2D_Color32(0x00, 0x00, 0x00, 0x78));
    /* 金縁 */
    C2D_DrawRectSolid(x, y, 0.5f, w, h, border);
    /* 縦グラデーション (3帯) */
    C2D_DrawRectSolid(x + 1, y + 1, 0.5f, w - 2, band, COL_PLATE_TOP);
    C2D_DrawRectSolid(x + 1, y + 1 + band, 0.5f, w - 2, band, COL_PLATE_MID);
    C2D_DrawRectSolid(x + 1, y + 1 + band * 2, 0.5f, w - 2,
                      h - 2 - band * 2, COL_PLATE_BOT);
    /* 上端ハイライト */
    C2D_DrawRectSolid(x + 2, y + 2, 0.5f, w - 4, 1,
                      C2D_Color32(0xFF, 0xF0, 0xC8, selected ? 0xB4 : 0x5A));
    /* 内側細線 */
    C2D_DrawRectSolid(x + 3, y + 3, 0.5f, w - 6, 1, inner);
    C2D_DrawRectSolid(x + 3, y + h - 4, 0.5f, w - 6, 1, inner);
    C2D_DrawRectSolid(x + 3, y + 3, 0.5f, 1, h - 6, inner);
    C2D_DrawRectSolid(x + w - 4, y + 3, 0.5f, 1, h - 6, inner);
    /* 四隅の金L字 */
    C2D_DrawRectSolid(x, y, 0.5f, 9, 2, border);
    C2D_DrawRectSolid(x, y, 0.5f, 2, 9, border);
    C2D_DrawRectSolid(x + w - 9, y, 0.5f, 9, 2, border);
    C2D_DrawRectSolid(x + w - 2, y, 0.5f, 2, 9, border);
    C2D_DrawRectSolid(x, y + h - 2, 0.5f, 9, 2, border);
    C2D_DrawRectSolid(x, y + h - 9, 0.5f, 2, 9, border);
    C2D_DrawRectSolid(x + w - 9, y + h - 2, 0.5f, 9, 2, border);
    C2D_DrawRectSolid(x + w - 2, y + h - 9, 0.5f, 2, 9, border);
    /* 選択時の左アクセント帯 */
    if (selected)
        C2D_DrawRectSolid(x + 1, y + 4, 0.5f, 3, h - 8, COL_PLATE_TEAL);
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
static void draw_text_fit(float x, float y, float max_w, float scale,
                          u32 color, const char *str)
{
    C2D_Text t;
    float w = 0, h = 0;
    if (text_parse(&t, str) == NULL) return;
    C2D_TextOptimize(&t);
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    if (w > max_w && w > 0) scale *= max_w / w;
    C2D_DrawText(&t, C2D_WithColor, x, y, 0.5f, scale, scale, color);
}

static const char *suit_kanji(MjSuit s)
{
    switch (s) {
        case MJ_SUIT_MAN: return "萬";
        case MJ_SUIT_PIN: return "筒";
        default:          return "索";
    }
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
        draw_text_center(x + w / 2.0f, y + 2, dscale, num_col, "%d", rank0 + 1);
        draw_text_center(x + w / 2.0f, y + h * 0.52f, kscale,
                         suit_color(suit), "%s", suit_kanji(suit));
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

static void draw_tile_tex(float x, float y, float w, int rank0, MjSuit suit,
                          int face_up, float angle,
                          u32 tint_color, float tint_blend)
{
    float h = w * TILE_IMG_H / TILE_IMG_W;
    int red = g_next_tile_red;
    g_next_tile_red = 0;
    if (!g_tiles) {
        draw_tile_fallback(x, y, w, h, rank0, suit, face_up);
        return;
    }
    {
        /* 赤5は各色 index 0 (m0/p0/s0) */
        int idx = !face_up ? 30
                : red ? (int)suit * 10
                : (int)suit * 10 + (rank0 + 1);
        C2D_Image img = C2D_SpriteSheetGetImage(g_tiles, idx);
        C2D_ImageTint tint;
        float scale = w / TILE_IMG_W;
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
    BTN_IMG_NAKI_OFF, BTN_IMG_NAKI_ON, BTN_IMG_AUTO_OFF, BTN_IMG_AUTO_ON
};
static const float btn_img_w[11] = { 84, 84, 84, 86, 86, 96, 96, 76, 76, 76, 76 };
static const float btn_img_h[11] = { 42, 42, 42, 42, 42, 42, 42, 32, 32, 32, 32 };

/* 画像ボタンを描く。判定矩形 = 画像矩形 (x,y,w*scale,h*scale)。
 * 無効時はグレーの tint でグレーアウト。シート未読込なら 0 を返す
 * (呼び出し側で従来のテキストボタンにフォールバック)。 */
static int draw_img_button(float x, float y, int idx, int enabled, float scale)
{
    C2D_Image img;
    C2D_ImageTint tint;
    if (!g_buttons) return 0;
    img = C2D_SpriteSheetGetImage(g_buttons, idx);
    C2D_PlainImageTint(&tint, C2D_Color32(0x40, 0x40, 0x40, 0xFF),
                       enabled ? 0.0f : 0.65f);
    C2D_DrawImageAt(img, x, y, 0.5f, &tint, scale, scale);
    return 1;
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

static int build_call_buttons(MjGame *g, CallBtn *btns)
{
    int nb = 0, i;
    float total = 0, scale, x;
    if (g->call_options & MJG_CALL_RON) {
        btns[nb].opt = MJG_CALL_RON; btns[nb].img = BTN_IMG_RON;
        btns[nb].label = "ロン"; btns[nb].chi_digits[0] = '\0'; nb++;
    }
    if (g->call_options & MJG_CALL_PON) {
        btns[nb].opt = MJG_CALL_PON; btns[nb].img = BTN_IMG_PON;
        btns[nb].label = "ポン"; btns[nb].chi_digits[0] = '\0'; nb++;
    }
    if (g->call_options & MJG_CALL_CHI) {
        for (i = 0; i < g->chi_count; i++) {
            btns[nb].opt = 100 + g->chi_starts[i];
            btns[nb].img = BTN_IMG_CHI;
            btns[nb].label = "チー";
            if (g->chi_count > 1) {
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
    if (g->call_options & MJG_CALL_KAN) {
        btns[nb].opt = MJG_CALL_KAN; btns[nb].img = BTN_IMG_KAN;
        btns[nb].label = "カン"; btns[nb].chi_digits[0] = '\0'; nb++;
    }
    btns[nb].opt = 0; btns[nb].img = BTN_IMG_SKIP;
    btns[nb].label = "見送る"; btns[nb].chi_digits[0] = '\0'; nb++;

    for (i = 0; i < nb; i++) total += btn_img_w[btns[i].img];
    total += 4.0f * (nb - 1);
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

/* 手牌 counts を表示用リスト (rank の並び) に展開。戻り値は枚数 */
static int expand_hand(const int counts[MJ_RANKS], int *out)
{
    int n = 0, r, k;
    for (r = 0; r < MJ_RANKS; r++)
        for (k = 0; k < counts[r]; k++)
            out[n++] = r;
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
           n == 14 - 3 * g->meld_count[0] &&
           g->hands[0][g->drawn_tile] > 0;
}

/*
 * プレイヤー手牌の表示順を作る。
 * 分離局面では理牌済み13枚＋ツモ牌1枚（末尾）になり、選択インデックスも
 * この並びに対応する。それ以外は従来どおり理牌順のみ。
 */
static int expand_player_hand(const MjGame *g, int *out)
{
    int n = expand_hand(g->hands[0], out);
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
static int hand_tile_x(int i, int n, int separated)
{
    int x0 = (320 - HAND_SLOTS * HAND_TILE_W) / 2;
    int slot = (separated && i == n - 1) ? HAND_SLOTS - 1 : i;
    return x0 + slot * (HAND_TILE_W + HAND_TILE_GAP);
}

/* ---------- ゲーム状態 ---------- */
typedef enum { UI_TITLE = 0, UI_GAME, UI_RESULT, UI_UPDATE, UI_SETTINGS } UiState;

static UiState g_ui = UI_TITLE;
static int g_suit_sel = 2;              /* 既定は索子 */
static MjGame g_game;
static int g_dealer = 0;                /* 初局はプレイヤーが親 */
static unsigned g_seed_counter = 1;
static int g_selected = -1;             /* 下画面で選択中の手牌インデックス */
static int g_cpu_timer = 0;
static int g_result_timer = 0;
static int g_last_phase = -1;
static int g_last_turn = -1;
static char g_msg[128] = "";
static int g_naki_nashi = 0;    /* 鳴きなしトグル */
static int g_auto_win = 0;      /* 自動和了トグル */
static int g_aotenjou = 0;      /* 青天井トグル (満貫打ち切りなし) */
static int g_aka_count = 1;     /* 赤ドラ枚数 0〜4 (対局ルール、既定1枚) */
static void set_msg(const char *fmt, ...);
static MjAssistMode g_assist_mode = MJ_ASSIST_STANDARD; /* アシスト設定 */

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
    fclose(f);
}

static void settings_load(void)
{
    FILE *f = fopen(SETTINGS_PATH, "r");
    char line[64];
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        int v;
        if (sscanf(line, "assist_mode=%d", &v) == 1)
            g_assist_mode = v == MJ_ASSIST_HIGH ? MJ_ASSIST_HIGH
                                                : MJ_ASSIST_STANDARD;
        else if (sscanf(line, "naki_nashi=%d", &v) == 1)
            g_naki_nashi = !!v;
        else if (sscanf(line, "auto_win=%d", &v) == 1)
            g_auto_win = !!v;
        else if (sscanf(line, "aotenjou=%d", &v) == 1)
            g_aotenjou = !!v;
        else if (sscanf(line, "aka_count=%d", &v) == 1)
            g_aka_count = v < 0 ? 0 : (v > MJG_MAX_AKA ? MJG_MAX_AKA : v);
    }
    fclose(f);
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
static int g_settings_sel = 0;  /* 設定画面の選択行 (0..4 設定, 5 もどる) */
static int g_auto_timer = 0;    /* リーチ後自動ツモ切り用 */
static int g_riichi_select = 0; /* リーチ宣言牌の選択中 (切れる牌だけ通常表示) */

static void set_msg(const char *fmt, ...)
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

static void start_game(void)
{
    /* 青天井ONなら初期点は両者100万点 */
    mjg_setup_ex2(&g_game, (MjSuit)g_suit_sel, g_dealer, next_seed(),
                  g_aotenjou, g_aka_count);
    g_game.call_enabled[0] = !g_naki_nashi;
    g_ui = UI_GAME;
    g_selected = -1;
    g_cpu_timer = 0;
    g_result_timer = 0;
    g_last_phase = -1;
    set_msg("対局開始！ あなたは%s", g_dealer == 0 ? "親" : "子");
}

static void rematch(void)
{
    /* 勝者が親なら連荘、子が勝てば親交代。流局も親交代 (v1 の割り切り) */
    if (g_game.winner >= 0 && g_game.winner != g_game.dealer)
        g_dealer = 1 - g_game.dealer;
    else if (g_game.winner < 0)
        g_dealer = 1 - g_game.dealer;
    g_game.aka_total = g_aka_count;  /* 次局から設定枚数を反映 */
    mjg_next_round(&g_game, g_dealer, next_seed());
    g_game.call_enabled[0] = !g_naki_nashi;
    g_game.aotenjou = g_aotenjou;
    g_ui = UI_GAME;
    g_selected = -1;
    g_cpu_timer = 0;
    g_result_timer = 0;
    g_last_phase = -1;
    set_msg("対局開始！ あなたは%s", g_dealer == 0 ? "親" : "子");
}

/* CPU の行動 (1手だけ進める) */
static void cpu_act(void)
{
    MjGame *g = &g_game;
    MjEvalResult r;
    if (g->phase == MJG_PHASE_RON_CHECK && g->call_candidate == 1) {
        int chi_start = -1;
        MjgCallAction act = mjg_cpu_call_decision(g, &chi_start);
        switch (act) {
        case MJG_ACT_RON:
            mjg_do_ron(g); set_msg("CPU のロン！"); break;
        case MJG_ACT_PON:
            mjg_do_pon(g); set_msg("CPU がポン！"); break;
        case MJG_ACT_CHI:
            mjg_do_chi(g, chi_start); set_msg("CPU がチー！"); break;
        case MJG_ACT_KAN:
            mjg_do_kan_open(g); set_msg("CPU がカン！"); break;
        default:
            mjg_decline_call(g); break;
        }
        return;
    }
    if (g->phase != MJG_PHASE_DISCARD || g->turn != 1) return;
    if (mjg_can_tsumo(g, &r)) {
        mjg_do_tsumo(g);
        set_msg("CPU のツモ！");
        return;
    }
    if (mjg_can_riichi(g)) {
        int d = -1;
        if (mjg_declare_riichi(g, &d)) {
            set_msg(g->double_riichi[1] ? "CPU がダブルリーチ！ %d%s を捨てた"
                                    : "CPU がリーチ！ %d%s を捨てた",
                    d + 1, suit_kanji(g->suit));
            return;
        }
    }
    if (g->riichi[1]) {
        int kan_rank = mjg_cpu_kan_decision(g);
        if (kan_rank >= 0 && g->hands[1][kan_rank] == 4 &&
            mjg_do_kan_closed(g, kan_rank)) {
            set_msg("CPU がカン！");
            return;
        }
        {
            int d = g->drawn_tile;
            if (mjg_discard(g, d))
                set_msg("CPU: %d%s を捨てた", d + 1, suit_kanji(g->suit));
        }
        return;
    }
    {
        int kan_rank = mjg_cpu_kan_decision(g);
        int d, sh, uk;
        if (kan_rank >= 0) {
            int ok = (g->hands[1][kan_rank] == 4)
                ? mjg_do_kan_closed(g, kan_rank)
                : mjg_do_kan_added(g, kan_rank);
            if (ok) { set_msg("CPU がカン！"); return; }
        }
        if (mj_best_discard(g->hands[1], g->meld_count[1], &d, &sh, &uk)) {
            if (d == g->forbidden_discard) {
                int rr;
                for (rr = 0; rr < MJ_RANKS; rr++)
                    if (rr != d && g->hands[1][rr] > 0) { d = rr; break; }
            }
            if (mjg_discard(g, d))
                set_msg("CPU: %d%s を捨てた", d + 1, suit_kanji(g->suit));
        }
    }
}

static void player_discard_selected(void)
{
    MjGame *g = &g_game;
    int list[14], n = expand_player_hand(g, list);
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
        if (mjg_declare_riichi_with(g, rank)) {
            set_msg(g->double_riichi[0] ? "ダブルリーチ！ %d%s を捨てた"
                                    : "リーチ！ %d%s を捨てた",
                    rank + 1, suit_kanji(g->suit));
            g_riichi_select = 0;
            g_selected = -1;
        }
        return;
    }
    if (g->riichi[0] && rank != g->drawn_tile) {
        set_msg("リーチ中はツモ切りだけです");
        return;
    }
    if (mjg_discard(g, rank)) {
        set_msg("%d%s を捨てた", rank + 1, suit_kanji(g->suit));
        g_selected = -1;
    }
}

static void toggle_riichi_select(void)
{
    if (g_riichi_select) {
        g_riichi_select = 0;
        set_msg("リーチをやめた");
    } else if (mjg_can_riichi(&g_game)) {
        g_riichi_select = 1;
        set_msg("リーチ！ 切る牌を選んでください (もう一度で取消)");
    }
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
            int list[14], n = expand_player_hand(g, list);
            g_riichi_select = 0;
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
        if (++g_result_timer > 50) g_ui = UI_RESULT;
        return;
    }

    /* CPU の手番・CPU のロンは少し間を置いてから */
    if ((g->phase == MJG_PHASE_DISCARD && g->turn == 1) ||
        (g->phase == MJG_PHASE_RON_CHECK && g->call_candidate == 1)) {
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
            int nb = build_call_buttons(g, btns), idx;
            for (idx = 0; idx < nb; idx++) {
                if (tx >= btns[idx].x && tx < btns[idx].x + btns[idx].w &&
                    ty >= btns[idx].y && ty < btns[idx].y + btns[idx].h) {
                    int opt = btns[idx].opt;
                    if (opt == MJG_CALL_RON) { mjg_do_ron(g); set_msg("ロン！"); }
                    else if (opt == MJG_CALL_PON) { mjg_do_pon(g); set_msg("ポン！ 捨ててください"); g_selected = -1; }
                    else if (opt == MJG_CALL_KAN) { mjg_do_kan_open(g); set_msg("カン！ 嶺上ツモ"); g_selected = -1; }
                    else if (opt >= 100) { mjg_do_chi(g, opt - 100); set_msg("チー！ 捨ててください"); g_selected = -1; }
                    else { mjg_decline_call(g); set_msg("見送った"); }
                    return;
                }
            }
        }
        return;
    }

    /* プレイヤーの捨て牌フェーズ */
    if (g->phase == MJG_PHASE_DISCARD && g->turn == 0) {
        int list[14], n = expand_player_hand(g, list);
        /* 自動和了 */
        if (g_auto_win && mjg_can_tsumo(g, NULL)) {
            mjg_do_tsumo(g);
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
                    if (mjg_discard(g, d))
                        set_msg("ツモ切り: %d%s", d + 1, suit_kanji(g->suit));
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
            set_msg("ツモ！");
            return;
        }
        if (down & KEY_L) {
            int kan_opts[MJ_RANKS];
            if (mjg_kan_options(g, kan_opts) > 0) {
                int r = kan_opts[0];
                int ok = (g->hands[0][r] == 4) ? mjg_do_kan_closed(g, r)
                                               : mjg_do_kan_added(g, r);
                if (ok) { set_msg("カン！ 嶺上ツモ"); g_selected = -1; }
                return;
            }
        }
        if (down & KEY_Y) { toggle_riichi_select(); return; }
        if ((down & KEY_B) && g_riichi_select) {
            g_riichi_select = 0;
            set_msg("リーチをやめた");
            return;
        }
        if (touch_down) {
            /* 上部のボタン (画像矩形: ツモ86x42 / リーチ96x42 / カン84x42) */
            if (ty >= 8 && ty < 50) {
                if (tx >= 8 && tx < 94 && mjg_can_tsumo(g, NULL)) {
                    mjg_do_tsumo(g);
                    set_msg("ツモ！");
                    return;
                }
                if (tx >= 112 && tx < 208) {
                    toggle_riichi_select();
                    return;
                }
                if (tx >= 224 && tx < 308) {
                    int kan_opts[MJ_RANKS];
                    if (mjg_kan_options(g, kan_opts) > 0) {
                        int r = kan_opts[0];
                        int ok = (g->hands[0][r] == 4)
                            ? mjg_do_kan_closed(g, r)
                            : mjg_do_kan_added(g, r);
                        if (ok) { set_msg("カン！ 嶺上ツモ"); g_selected = -1; }
                        return;
                    }
                }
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
            /* 手牌タップ: 判定は牌画像の矩形そのもの (余白なし)。
             * 選択牌は浮き上がった位置の矩形で判定する。 */
            {
                int separated = player_drawn_separated(g, n);
                int i;
                for (i = 0; i < n; i++) {
                    int x = hand_tile_x(i, n, separated);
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

/* ---------- 描画: タイトル ---------- */
static void draw_title_top(void)
{
    C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, COL_BG_TOP);
    draw_text_center(200, 40, 1.4f, COL_WHITE, "3DS 麻雀");
    draw_text_center(200, 92, 0.7f, COL_WHITE, "二人打ち・清一色・36枚の短期決戦");
    draw_text_center(200, 130, 0.6f, COL_ACCENT, "色を選んで A で開始");
    draw_text_center(200, 164, 0.55f, COL_WHITE, "アシスト: %s",
                     assist_mode_name(g_assist_mode));
    draw_text_center(200, 200, 0.5f, COL_WHITE, "v" APP_VERSION " / START: 終了");
    draw_text_center(200, 220, 0.45f, COL_WHITE, "FONT: %s", g_font_source);
}

/*
 * タイトル下画面 (320x240)。座標表:
 *   見出し「色を選ぶ」      x24 y14 / 「A で開始」x196 y16
 *   色プレート x24 w240 h40  y38 / y86 / y134 (間隔8)
 *     牌画像 x38 y+6 w21、色名は中央、選択時は金縁+青緑帯+「＞」
 *   歯車 (設定) プレート     x272 y38 w40 h40、歯車中心 (292,58) r13
 *     下に「設定」ラベル x272..312 y82、現在のアシスト表示 y104
 *     タップで設定画面 (UI_SETTINGS) を開く。判定はプレート矩形。
 *   アップデート確認         x24 y190 w288 h32
 */
#define TITLE_SUIT_X 24
#define TITLE_SUIT_W 240
#define TITLE_SUIT_H 40
#define TITLE_SUIT_Y0 38
#define TITLE_SUIT_PITCH 48
#define TITLE_GEAR_X 272
#define TITLE_GEAR_Y 38
#define TITLE_GEAR_W 40
#define TITLE_GEAR_H 40
#define TITLE_UPDATE_Y 190
#define TITLE_UPDATE_H 32

static void draw_title_bottom(void)
{
    static const MjSuit suits[3] = {MJ_SUIT_MAN, MJ_SUIT_PIN, MJ_SUIT_SOU};
    int i;
    C2D_DrawRectSolid(0, 0, 0.5f, 320, 240, COL_BG_BOT);
    draw_text(24, 14, 0.55f, COL_ACCENT, "色を選ぶ");
    draw_text(196, 16, 0.42f, COL_WHITE, "A で開始");
    for (i = 0; i < 3; i++) {
        float y = TITLE_SUIT_Y0 + i * TITLE_SUIT_PITCH;
        int sel = (i == g_suit_sel);
        draw_plate(TITLE_SUIT_X, y, TITLE_SUIT_W, TITLE_SUIT_H, sel);
        draw_tile_tex(38, y + 6, 21, 4, suits[i], 1, 0.0f,
                      COL_WHITE, 0.0f);
        draw_text_center(152, y + 9, 0.8f,
                         sel ? COL_ACCENT : COL_WHITE,
                         "%s", suit_name_jp(suits[i]));
        if (sel)
            draw_text(228, y + 11, 0.6f, COL_PLATE_TEAL, "＞");
    }
    /* 歯車 (設定)。タップで設定画面を開く */
    draw_plate(TITLE_GEAR_X, TITLE_GEAR_Y, TITLE_GEAR_W, TITLE_GEAR_H, 0);
    draw_gear(TITLE_GEAR_X + TITLE_GEAR_W / 2.0f,
              TITLE_GEAR_Y + TITLE_GEAR_H / 2.0f, 13.0f);
    draw_text_center(TITLE_GEAR_X + TITLE_GEAR_W / 2.0f, 82, 0.5f,
                     COL_WHITE, "設定");
    draw_text_center(TITLE_GEAR_X + TITLE_GEAR_W / 2.0f, 104, 0.4f,
                     COL_ACCENT, "%s", assist_mode_name(g_assist_mode));
    /* アップデート確認ボタン (SELECT でも開ける) */
    draw_plate(TITLE_SUIT_X, TITLE_UPDATE_Y, 288, TITLE_UPDATE_H, 0);
    draw_text_center(168, TITLE_UPDATE_Y + 7, 0.5f, COL_WHITE,
                     "アップデート確認 (SELECT)");
}

/*
 * 設定画面 (歯車タップで開く独立画面)。座標表 (下画面320x240):
 *   見出し「設定」 x24 y14
 *   設定行プレート x24 w272 h44  y44 / y96 / y148 (間隔8)
 *     ラベル x38 y+5、説明 x38 y+25 (小)
 *     セグメント2択: 左 x156 w64 / 右 x224 w64 (y+10 h24)
 *       選択中は青緑に塗り金文字。判定はセグメント矩形。
 *     行: 0 アシスト (標準/高打点) 1 鳴きなし (OFF/ON)
 *         2 自動和了 (OFF/ON) 3 青天井 (OFF/ON) 4 赤ドラ (0〜4枚)
 *   もどるプレート x24 y204 w272 h28
 * 十字キー上下で選択行、左右/A で値変更 (もどる行は A/B で戻る)。
 * 変更は即 settings.txt へ保存する。
 */
#define SET_ROW_X 24
#define SET_ROW_W 272
#define SET_ROW_H 30
#define SET_ROW_Y0 32
#define SET_ROW_PITCH 34
#define SET_SEG_L_X 156
#define SET_SEG_R_X 224
#define SET_SEG_W 64
#define SET_BACK_Y 206
#define SET_BACK_H 28

static void draw_segment(float x, float y, const char *label, int sel)
{
    if (sel) {
        C2D_DrawRectSolid(x, y, 0.5f, SET_SEG_W, 24, COL_PLATE_TEAL_DIM);
        C2D_DrawRectSolid(x, y, 0.5f, SET_SEG_W, 1, COL_PLATE_TEAL);
        C2D_DrawRectSolid(x, y + 23, 0.5f, SET_SEG_W, 1, COL_PLATE_TEAL);
    }
    draw_text_center(x + SET_SEG_W / 2.0f, y + 4, 0.52f,
                     sel ? COL_ACCENT : COL_WHITE, "%s", label);
}

static void draw_settings_top(void)
{
    C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, COL_BG_TOP);
    draw_gear(200, 66, 26.0f);
    draw_text_center(200, 104, 1.1f, COL_WHITE, "設定");
    draw_text_center(200, 148, 0.55f, COL_WHITE,
                     "アシスト: %s / 鳴きなし: %s / 自動和了: %s",
                     assist_mode_name(g_assist_mode),
                     g_naki_nashi ? "ON" : "OFF",
                     g_auto_win ? "ON" : "OFF");
    draw_text_center(200, 166, 0.55f,
                     g_aotenjou ? COL_ACCENT : COL_WHITE,
                     "青天井: %s (初期点100万) / 赤ドラ: %d枚",
                     g_aotenjou ? "ON" : "OFF", g_aka_count);
    draw_text_center(200, 184, 0.5f, COL_ACCENT, "変更はすぐに保存されます");
    draw_text_center(200, 214, 0.45f, COL_WHITE, "B でもどる");
}

static void draw_settings_bottom(void)
{
    static const char *labels[5] = { "アシスト", "鳴きなし", "自動和了",
                                     "青天井", "赤ドラ" };
    static const char *descs[5] = {
        "おすすめ切りの基準", "鳴きボタンを出さない",
        "和了できたら自動で和了", "初期100万点・倍々",
        "赤5の枚数"
    };
    int i;
    C2D_DrawRectSolid(0, 0, 0.5f, 320, 240, COL_BG_BOT);
    draw_text(24, 14, 0.55f, COL_ACCENT, "設定");
    draw_text(236, 16, 0.42f, COL_WHITE, "B でもどる");
    for (i = 0; i < 5; i++) {
        float y = SET_ROW_Y0 + i * SET_ROW_PITCH;
        int val = i == 0 ? (int)g_assist_mode
                : i == 1 ? g_naki_nashi
                : i == 2 ? g_auto_win
                : i == 3 ? g_aotenjou : g_aka_count;
        draw_plate(SET_ROW_X, y, SET_ROW_W, SET_ROW_H,
                   g_settings_sel == i);
        draw_text(38, y + 1, 0.5f, COL_WHITE, "%s", labels[i]);
        draw_text(38, y + 17, 0.34f,
                  C2D_Color32(0xB8, 0xC8, 0xC0, 0xFF), "%s", descs[i]);
        if (i == 4) {
            /* 赤ドラ枚数 0〜4 の5択セグメント */
            int k;
            for (k = 0; k <= MJG_MAX_AKA; k++) {
                float x = 152 + k * 27;
                if (val == k) {
                    C2D_DrawRectSolid(x, y + 3, 0.5f, 26, 24,
                                      COL_PLATE_TEAL_DIM);
                    C2D_DrawRectSolid(x, y + 3, 0.5f, 26, 1,
                                      COL_PLATE_TEAL);
                    C2D_DrawRectSolid(x, y + 26, 0.5f, 26, 1,
                                      COL_PLATE_TEAL);
                }
                draw_text_center(x + 13, y + 7, 0.52f,
                                 val == k ? COL_ACCENT : COL_WHITE,
                                 "%d", k);
            }
        } else if (i == 0) {
            draw_segment(SET_SEG_L_X, y + 3, "標準", val == 0);
            draw_segment(SET_SEG_R_X, y + 3, "高打点", val == 1);
        } else {
            draw_segment(SET_SEG_L_X, y + 3, "OFF", val == 0);
            draw_segment(SET_SEG_R_X, y + 3, "ON", val == 1);
        }
    }
    draw_plate(SET_ROW_X, SET_BACK_Y, SET_ROW_W, SET_BACK_H,
               g_settings_sel == 5);
    draw_text_center(160, SET_BACK_Y + 5, 0.55f, COL_WHITE, "もどる");
}

/* 設定行の値を設定して保存する (row 0..3 は val 0/1、row 4 赤ドラは枚数) */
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
 * 自分は少し上、相手は鏡写しで少し下へ寄せる (モック確定)。 */
static void draw_river(const MjGame *g, int player)
{
    int i;
    /* 行ごとの横カーソル。自分は左端から、相手は右端から進む */
    float cursor[3];
    float right_edge = RIVER_X + 6 * RIVER_PITCH - 1;
    for (i = 0; i < 3; i++)
        cursor[i] = (player == 0) ? RIVER_X : right_edge;
    for (i = 0; i < g->discard_count[player]; i++) {
        int row = i < 6 ? 0 : (i < 12 ? 1 : 2);
        int last = (g->phase != MJG_PHASE_OVER && g->last_discarder == player &&
                    i == g->discard_count[player] - 1);
        int sideways = (i == g->riichi_discard_index[player]);
        float slot_w = sideways ? RIVER_TILE_H : RIVER_TILE_W;
        /* player=0 は自分、player=1 は対面 (席2)。4人化時は席番号を渡す */
        float base_angle = seat_base_angle(player == 0 ? 0 : 2);
        float x, y;
        float angle = base_angle + (sideways ? 1.5707963f : 0.0f);
        if (player == 0) {
            x = cursor[row];
            cursor[row] += slot_w + 1;
            y = CENTER_Y + CENTER_SIZE + row * RIVER_TILE_H;
        } else {
            /* 対面視点で左から右 = こちらからは右から左。1列目が中央に接する */
            cursor[row] -= slot_w;
            x = cursor[row];
            cursor[row] -= 1;
            y = CENTER_Y - (row + 1) * RIVER_TILE_H;
        }
        g_next_tile_red = g->red_discard[player][i];
        if (sideways) {
            /* draw_tile_tex は矩形 (W x H) の中心で回転するので、
               横向きの占有矩形 (H x W) の中心に合わせる */
            /* 少し寄せる方向はその家の「上」(自分=画面上、対面=画面下、
               下家=画面左、上家=画面右) */
            float up_x = sinf(base_angle), up_y = -cosf(base_angle);
            float dy = (RIVER_TILE_H - RIVER_TILE_W) / 2.0f + 2.0f * up_y;
            draw_tile_tex(x + (RIVER_TILE_H - RIVER_TILE_W) / 2.0f
                            + 2.0f * up_x,
                          y + dy - (RIVER_TILE_H - RIVER_TILE_W) / 2.0f,
                          RIVER_TILE_W, g->discards[player][i], g->suit,
                          1, angle, COL_ACCENT, last ? 0.45f : 0.0f);
        } else {
            draw_tile_tex(x, y, RIVER_TILE_W, g->discards[player][i], g->suit,
                          1, angle, COL_ACCENT, last ? 0.45f : 0.0f);
        }
        if (last)
            C2D_DrawCircleSolid(x + slot_w / 2.0f,
                                (player == 0) ? y - 3
                                              : y + RIVER_TILE_H + 3,
                                0.6f, 2.5f, COL_ACCENT);
    }
}

/* 副露を描く。ポンは真ん中横向き、チーは左端横向き (頭が左)、
 * カンは4枚 (明槓は1枚横向き、暗槓は両端裏向き)。
 * x,y は左上、w は牌幅。戻り値は消費した幅。 */
static float draw_meld(float x, float y, float w, const MjMeld *m, MjSuit suit,
                       int flip, int red_count)
{
    float h = w * TILE_IMG_H / TILE_IMG_W;
    float cx = x;
    int i, count = (m->kind == MJ_MELD_CHI || m->kind == MJ_MELD_PON) ? 3 : 4;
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
            /* 横向き: 幅と高さが入れ替わる。底辺を揃える */
            draw_tile_tex(cx, y + h - w, w, rank, suit, face,
                          flip ? -1.5707963f : 1.5707963f, COL_WHITE, 0.0f);
            cx += h + 1;
        } else {
            draw_tile_tex(cx, y, w, rank, suit, face,
                          flip ? 3.14159265f : 0.0f, COL_WHITE, 0.0f);
            cx += w + 1;
        }
    }
    return cx - x;
}

static void draw_melds(const MjGame *g, int player, float right_x, float y,
                       float w, int flip)
{
    int i;
    float x = right_x;
    for (i = g->meld_count[player] - 1; i >= 0; i--) {
        const MjMeld *m = &g->melds[player][i];
        float mw = (m->kind == MJ_MELD_CHI || m->kind == MJ_MELD_PON)
            ? (2 * w + w * TILE_IMG_H / TILE_IMG_W + 3)
            : (3 * w + w * TILE_IMG_H / TILE_IMG_W + 4);
        if (m->kind == MJ_MELD_KAN_CLOSED) mw = 4 * w + 4;
        x -= mw;
        draw_meld(x, y, w, m, g->suit, flip, g->red_meld_count[player][i]);
        x -= 6;
    }
}

static void draw_game_top(void)
{
    MjGame *g = &g_game;
    int i, n;
    int backs[14];
    C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, COL_BG_TOP);

    /* CPU の手牌 (裏向き、上端) */
    n = expand_hand(g->hands[1], backs);
    for (i = 0; i < n; i++)
        draw_tile_tex(200.0f - (n * 10 - 1) / 2.0f + i * 10, 0, 9,
                      0, g->suit, 0, 0.0f, COL_WHITE, 0.0f);

    /* 名前・点数は隅に小さく */
    draw_text(6, 2, 0.5f, COL_WHITE, "西 CPU %s%s", fmt_points(g->scores[1]),
              g->riichi[1] ? " [リーチ]" : "");
    draw_text(6, 196, 0.5f, COL_WHITE, "東 あなた %s%s", fmt_points(g->scores[0]),
              g->riichi[0] ? " [リーチ]" : "");
    draw_text(330, 2, 0.5f, COL_WHITE, "親: %s", g->dealer == 0 ? "あなた" : "CPU");

    /* ドラ表示牌 (左上) */
    draw_text(6, 24, 0.5f, COL_ACCENT, "ドラ");
    for (i = 0; i < g->dora_indicator_count; i++) {
        g_next_tile_red = mjg_dora_indicator_is_red(g, i);
        draw_tile_tex(6 + i * 16, 42, 15, g->dora_indicators[i], g->suit,
                      1, 0.0f, COL_WHITE, 0.0f);
    }

    /* CPU の副露 (右上) */
    draw_melds(g, 1, 394, 24, 13, 1);

    /* 河 (中央正方形の上下にぴったり沿わせる) */
    draw_river(g, 1);
    draw_river(g, 0);

    /* 中央の角丸正方形パネル */
    draw_rounded_rect(CENTER_X - 1.5f, CENTER_Y - 1.5f,
                      CENTER_SIZE + 3, CENTER_SIZE + 3, 12, COL_ACCENT);
    draw_rounded_rect(CENTER_X, CENTER_Y, CENTER_SIZE, CENTER_SIZE, 11,
                      COL_PANEL);
    draw_text_center(200, CENTER_Y + 16, 0.75f, COL_WHITE, "%sの対局",
                     suit_name_jp(g->suit));
    draw_text_center(200, CENTER_Y + 44, 0.55f, COL_WHITE, "山 残り %d",
                     mjg_wall_remaining(g));
    draw_text_center(200, CENTER_Y + 66, 0.55f, COL_WHITE, "供託 %d 本",
                     g->kyoutaku);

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
static const char *assist_yaku_name(unsigned bit)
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
    int furiten = 0, x;
    MjAssistEval best_eval, sel_eval;
    char yaku_line[192];

    if (g->phase != MJG_PHASE_DISCARD || g->turn != 0) return;

    memcpy(visible, g->hands[0], sizeof(visible));
    for (p = 0; p < 2; p++)
        for (i2 = 0; i2 < g->discard_count[p]; i2++)
            visible[g->discards[p][i2]]++;
    for (i2 = 0; i2 < g->dora_indicator_count; i2++) {
        visible[g->dora_indicators[i2]]++;
        dora_ranks[i2] = mjg_dora_rank(g->dora_indicators[i2]);
    }
    mjg_riichi_discards(g, riichi_ok);

    /* おすすめ切り (モード別)。リーチ中はツモ切りだけが候補 */
    if (g->riichi[0]) {
        int ok[MJ_RANKS] = {0};
        if (g->drawn_tile >= 0) ok[g->drawn_tile] = 1;
        mj_assist_best_discard(g->hands[0], g->melds[0], g->meld_count[0],
                               g->suit, dora_ranks, g->dora_indicator_count,
                               g->red_in_hand[0],
                               mjg_aka_meld_count(g, 0),
                               g->forbidden_discard, ok,
                               g_assist_mode, visible,
                               &best_rank, &best_eval);
    } else {
        mj_assist_best_discard(g->hands[0], g->melds[0], g->meld_count[0],
                               g->suit, dora_ranks, g->dora_indicator_count,
                               g->red_in_hand[0],
                               mjg_aka_meld_count(g, 0),
                               g->forbidden_discard,
                               g_riichi_select ? riichi_ok : NULL,
                               g_assist_mode, visible,
                               &best_rank, &best_eval);
    }

    selected = (g_selected >= 0 && g_selected < n);
    rank = selected ? list[g_selected] : best_rank;
    if (rank < 0 || g->hands[0][rank] == 0) return;

    memcpy(counts, g->hands[0], sizeof(counts));
    counts[rank]--;
    sh_after = mj_shanten(counts, g->meld_count[0]);
    mj_assist_evaluate(counts, g->melds[0], g->meld_count[0], g->suit,
                       dora_ranks, g->dora_indicator_count,
                       mjg_aka_meld_count(g, 0) + g->red_in_hand[0] -
                       ((rank == 4 && g->red_in_hand[0] > 0) ? 1 : 0),
                       visible, &sel_eval);

    memset(tiles, 0, sizeof(tiles));
    if (sh_after == 0) {
        mj_waits(counts, g->meld_count[0], tiles);
        furiten = g->furiten_riichi[0] || g->furiten_same_turn[0];
        for (r = 0; r < MJ_RANKS; r++) {
            if (!tiles[r]) continue;
            for (i2 = 0; i2 < g->discard_count[0]; i2++)
                if (g->discards[0][i2] == r) furiten = 1;
        }
    } else {
        for (r = 0; r < MJ_RANKS; r++) {
            if (counts[r] >= 4) continue;
            counts[r]++;
            if (mj_shanten(counts, g->meld_count[0]) < sh_after)
                tiles[r] = 1;
            counts[r]--;
        }
    }
    for (r = 0; r < MJ_RANKS; r++) {
        if (!tiles[r]) continue;
        tile_kinds++;
        tile_total += mj_remaining_count(visible, r);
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
        draw_text(102, 58, 0.55f, COL_ACCENT, "おすすめ %d%s切り",
                  rank + 1, suit_kanji(g->suit));
    } else if (sh_after == 0) {
        draw_text(102, 58, 0.55f, COL_ACCENT, "待ち (%d%s切り)",
                  rank + 1, suit_kanji(g->suit));
        if (furiten)
            draw_text(178, 58, 0.5f, C2D_Color32(0xFF, 0x70, 0x70, 0xFF),
                      "フリテン");
    } else {
        draw_text(102, 58, 0.55f, COL_WHITE, "%d%s切り %dシャンテン",
                  rank + 1, suit_kanji(g->suit), sh_after);
        if (rank == g->forbidden_discard)
            draw_text(216, 60, 0.45f, C2D_Color32(0xFF, 0x70, 0x70, 0xFF),
                      "食い替え不可");
        else if (g_riichi_select && !riichi_ok[rank])
            draw_text(216, 60, 0.45f, C2D_Color32(0xFF, 0x70, 0x70, 0xFF),
                      "リーチ不可");
    }
    /* 見出し下の金ライン */
    C2D_DrawRectSolid(102, 76, 0.5f, 200, 1, COL_PLATE_GOLD_DIM);

    /* 待ち／受け入れ牌: 幅20・間隔22で9種すべて収まる */
    x = 102;
    if (tile_kinds == 0)
        draw_text(102, 88, 0.55f, COL_WHITE, "受け入れなし");
    for (r = 0; r < MJ_RANKS; r++) {
        if (!tiles[r]) continue;
        draw_tile_tex(x, 80, 20, r, g->suit, 1, 0.0f,
                      C2D_Color32(0xFF, 0xF0, 0x90, 0xFF), 0.0f);
        draw_text(x, 108, 0.42f, COL_WHITE, "残%d",
                  mj_remaining_count(visible, r));
        if (sh_after == 0) {
            MjHand hand;
            MjEvalContext ctx;
            MjEvalResult res;
            memset(&hand, 0, sizeof(hand));
            memcpy(hand.counts, counts, sizeof(hand.counts));
            hand.counts[r]++;
            hand.meld_count = g->meld_count[0];
            memset(&ctx, 0, sizeof(ctx));
            ctx.suit = g->suit;
            ctx.is_tsumo = 0;
            ctx.win_tile = r;
            ctx.is_dealer = g->dealer == 0;
            if (mj_evaluate(&hand, &ctx, &res) && res.yaku_mask == 0)
                draw_text(x, 120, 0.36f, C2D_Color32(0xFF, 0xCF, 0x7A, 0xFF),
                          "役なし");
        }
        x += 22;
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
        strcat(yaku_line, assist_yaku_name(y->yaku_bit));
    }
    draw_text_fit(102, 134, 200, 0.45f,
                  C2D_Color32(0xBF, 0xE8, 0xC8, 0xFF), yaku_line);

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
        draw_text(102, 150, 0.48f, COL_WHITE, "おすすめ: %d%s切り (テンパイ)",
                  best_rank + 1, suit_kanji(g->suit));
    else if (best_rank >= 0)
        draw_text(102, 150, 0.48f, COL_WHITE,
                  "おすすめ: %d%s切り (%dシャンテン)",
                  best_rank + 1, suit_kanji(g->suit), best_eval.shanten);
}

static void draw_game_bottom(void)
{
    MjGame *g = &g_game;
    int list[14], n = expand_player_hand(g, list);
    int i;
    C2D_DrawRectSolid(0, 0, 0.5f, 320, 240, COL_BG_BOT);

    if (g->phase == MJG_PHASE_RON_CHECK && g->call_candidate == 0) {
        /* ロン/ポン/チー/カン/見送り (タッチ判定と同じ配置) */
        CallBtn btns[8];
        int nb = build_call_buttons(g, btns), bi;
        for (bi = 0; bi < nb; bi++) {
            float scale = btns[bi].w / btn_img_w[btns[bi].img];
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
        if (!draw_img_button(8, 8, BTN_IMG_TSUMO, mjg_can_tsumo(g, NULL), 1.0f))
            draw_button(8, 8, 86, 42, "ツモ", mjg_can_tsumo(g, NULL), COL_BTN_RON);
        if (g_riichi_select) {
            /* 素材にない文言なので、プレート色に寄せたテキストボタン */
            C2D_DrawRectSolid(112, 8, 0.5f, 96, 42,
                              C2D_Color32(0x12, 0x3A, 0x4A, 0xFF));
            draw_text_center(160, 17, 0.6f, COL_ACCENT, "リーチ取消");
        } else if (!draw_img_button(112, 8, BTN_IMG_RIICHI,
                                    mjg_can_riichi(g), 1.0f)) {
            draw_button(112, 8, 96, 42, "リーチ", mjg_can_riichi(g), COL_BTN);
        }
        if (!draw_img_button(224, 8, BTN_IMG_KAN,
                             mjg_kan_options(g, kan_opts) > 0, 1.0f))
            draw_button(224, 8, 84, 42, "カン",
                        mjg_kan_options(g, kan_opts) > 0, COL_BTN);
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

    /* アシスト設定ボタン (トグル列の下、漆黒プレート) */
    draw_plate(8, 156, 76, 26, g_assist_mode == MJ_ASSIST_HIGH);
    draw_text_center(46, 161, 0.5f,
                     g_assist_mode == MJ_ASSIST_HIGH ? COL_ACCENT
                                                     : COL_WHITE,
                     "%s", assist_mode_name(g_assist_mode));

    /* 自分の状態表示 */
    {
        int total = mj_tile_total(g->hands[0]);
        int sh = mj_shanten(g->hands[0], g->meld_count[0]);
        if (total == 13 - 3 * g->meld_count[0] ||
            total == 14 - 3 * g->meld_count[0]) {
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
            draw_text(8, 188, 0.5f, COL_ACCENT, "リーチ中");
        if (mjg_is_furiten(g, 0) && sh == 0)
            draw_text(84, 188, 0.5f,
                      C2D_Color32(0xFF, 0x70, 0x70, 0xFF), "フリテン");
    }

    draw_melds(g, 0, 314, 168, 15, 0);

    /* 手牌（ツモ牌は右端に空き1マスを挟んで分離表示） */
    {
        int separated = player_drawn_separated(g, n);
        int drawn_idx = separated ? n - 1 : -1;
        int red_shown = 0;
        for (i = 0; i < n; i++) {
            int x = hand_tile_x(i, n, separated);
            int y = HAND_Y - (i == g_selected ? HAND_LIFT : 0);
            /* 選択は浮き上がり + tint。牌の周りに枠は描かない。
             * リーチ選択中は切れない牌をグレーアウトする */
            {
                int ok[MJ_RANKS];
                int gray = g_riichi_select &&
                           (!mjg_riichi_discards(g, ok) || !ok[list[i]]);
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
}

/* ---------- 描画: 結果 ---------- */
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

static void draw_result_top(void)
{
    MjGame *g = &g_game;
    C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, COL_BG_TOP);
    if (g->winner < 0) {
        draw_text_center(200, 30, 1.1f, COL_WHITE, "流局");
        draw_text_center(200, 90, 0.6f, COL_WHITE,
                         "あなた: %s / CPU: %s",
                         g->tenpai[0] ? "テンパイ" : "ノーテン",
                         g->tenpai[1] ? "テンパイ" : "ノーテン");
        if (g->nagashi[0] || g->nagashi[1]) {
            draw_text_center(200, 118, 0.7f, COL_ACCENT, "流し満貫%s",
                             g->nagashi[0] && g->nagashi[1] ? " (両者)"
                             : g->nagashi[0] ? " (あなた)" : " (CPU)");
            draw_text_center(200, 146, 0.55f, COL_WHITE,
                             "供託 %d 本は次局へ持ち越し", g->kyoutaku);
        } else {
            draw_text_center(200, 130, 0.55f, COL_WHITE,
                             "供託 %d 本は次局へ持ち越し", g->kyoutaku);
        }
    } else {
        MjEvalResult *r = &g->win_result;
        unsigned bit;
        float y = 86;
        int col = 0;
        draw_text_center(200, 16, 1.0f, COL_ACCENT,
                         g->winner == 0 ? "あなたの和了！" : "CPU の和了");
        draw_text_center(200, 56, 0.6f, COL_WHITE, "%s・%s %d%s",
                         g->winner == g->dealer ? "親" : "子",
                         g->win_by_tsumo ? "ツモ" : "ロン",
                         g->win_tile + 1, suit_kanji(g->suit));
        /* 役一覧 (3つずつ改行) */
        {
            char line[128] = "";
            for (bit = 1; bit <= MJ_YAKU_JUNSEI_CHUUREN; bit <<= 1) {
                const char *nm;
                if (!(r->yaku_mask & bit)) continue;
                nm = yaku_name(bit);
                if (col == 3) {
                    draw_text_center(200, y, 0.6f, COL_WHITE, "%s", line);
                    y += 26;
                    line[0] = '\0';
                    col = 0;
                }
                if (line[0]) strncat(line, " ", sizeof(line) - strlen(line) - 1);
                strncat(line, nm, sizeof(line) - strlen(line) - 1);
                col++;
            }
            if (line[0]) {
                draw_text_center(200, y, 0.6f, COL_WHITE, "%s", line);
                y += 26;
            }
        }
        {
            char bonus[64] = "";
            const char *prefix = r->yakuman_count >= 6 ? "六倍"
                               : r->yakuman_count == 5 ? "五倍"
                               : r->yakuman_count == 4 ? "四倍"
                               : r->yakuman_count == 3 ? "トリプル"
                               : r->yakuman_count == 2 ? "ダブル" : "";
            if (r->dora_count > 0)
                snprintf(bonus + strlen(bonus), sizeof(bonus) - strlen(bonus),
                         "ドラ%d ", r->dora_count);
            if (r->uradora_count > 0)
                snprintf(bonus + strlen(bonus), sizeof(bonus) - strlen(bonus),
                         "裏ドラ%d ", r->uradora_count);
            if (r->aka_count > 0)
                snprintf(bonus + strlen(bonus), sizeof(bonus) - strlen(bonus),
                         "赤ドラ%d ", r->aka_count);
            if (r->aotenjou) {
                /* 青天井: 役満でも翻・符と実点数を出す */
                draw_text_center(200, y + 4, 0.62f, COL_ACCENT,
                                 "青天井 %s%s %d翻 %d符",
                                 prefix, r->is_yakuman ? "役満" : "",
                                 r->han, r->fu);
                draw_text_center(200, y + 30, 0.72f, COL_ACCENT, "%s点%s",
                                 fmt_points(g->win_points),
                                 bonus[0] ? " " : "");
                if (bonus[0])
                    draw_text_center(200, y + 56, 0.5f, COL_WHITE,
                                     "(%s)", bonus);
            } else if (r->is_yakuman) {
                draw_text_center(200, y + 4, 0.7f, COL_ACCENT, "%s役満 %s点",
                                 prefix, fmt_points(g->win_points));
            } else if (bonus[0]) {
                draw_text_center(200, y + 4, 0.7f, COL_ACCENT,
                                 "%d翻 %d符 %s点 (%s)",
                                 r->han, r->fu, fmt_points(g->win_points),
                                 bonus);
            } else
                draw_text_center(200, y + 4, 0.7f, COL_ACCENT,
                                 "%d翻 %d符 %s点",
                                 r->han, r->fu, fmt_points(g->win_points));
        }
        if (g->kyoutaku_gained > 0)
            draw_text_center(200, y + 36, 0.55f, COL_WHITE,
                             "供託 +%d点", g->kyoutaku_gained);
    }
    draw_text_center(200, 208, 0.55f, COL_WHITE, "あなた: %s / CPU: %s",
                     fmt_points(g->scores[0]), fmt_points(g->scores[1]));
}

static void draw_result_bottom(void)
{
    C2D_DrawRectSolid(0, 0, 0.5f, 320, 240, COL_BG_BOT);
    draw_button(30, 90, 120, 44, "再戦 (A)", 1, COL_BTN);
    draw_button(170, 90, 120, 44, "タイトル (B)", 1, COL_BTN);
    draw_text_center(160, 160, 0.5f, COL_WHITE, "再戦は点数持ち越し・親交代あり");
}

/* ---------- 描画: アップデート ---------- */
static void draw_update_top(void)
{
    UpdaterState st = updaterGetState();
    C2D_DrawRectSolid(0, 0, 0.5f, 400, 240, COL_BG_TOP);
    draw_text_center(200, 24, 1.0f, COL_WHITE, "アップデート");
    draw_text_center(200, 76, 0.6f, COL_WHITE, "現在の版: v%s", APP_VERSION);
    if (strcmp(updaterGetRemoteVersion(), "-") != 0)
        draw_text_center(200, 104, 0.6f, COL_WHITE, "最新の版: v%s",
                         updaterGetRemoteVersion());
    draw_text_center(200, 140, 0.6f, COL_ACCENT, "%s", updaterGetMessage());
    if (updaterIsBusy()) {
        int pct = updaterGetProgressPercent();
        /* 処理中表示: 進捗バー (割合が分かる時) + 処理中テキスト */
        C2D_DrawRectSolid(60, 176, 0.5f, 280, 14, COL_PANEL);
        if (pct > 0)
            C2D_DrawRectSolid(60, 176, 0.5f, 280.0f * pct / 100.0f, 14, COL_ACCENT);
        draw_text_center(200, 198, 0.5f, COL_WHITE,
                         pct > 0 ? "処理中... %d%%" : "処理中...", pct);
    }
    (void)st;
}

static void draw_update_bottom(void)
{
    UpdaterState st = updaterGetState();
    C2D_DrawRectSolid(0, 0, 0.5f, 320, 240, COL_BG_BOT);
    if (st == UPDATER_AVAILABLE) {
        draw_button(30, 90, 120, 44, "更新する (A)", 1, COL_BTN_RON);
        draw_button(170, 90, 120, 44, "もどる (B)", 1, COL_BTN);
    } else if (st == UPDATER_DONE) {
        draw_text_center(160, 100, 0.6f, COL_ACCENT, "更新が終わりました");
        draw_text_center(160, 130, 0.55f, COL_WHITE, "何かボタンを押すと再起動します");
    } else if (updaterIsBusy()) {
        draw_button(100, 90, 120, 44, "キャンセル (B)", 1, COL_BTN);
    } else {
        draw_button(100, 90, 120, 44, "もどる (B)", 1, COL_BTN);
    }
}

static void enter_update(void)
{
    updaterReset();
    g_ui = UI_UPDATE;
    updaterStartCheck();
}

/* ---------- メイン ---------- */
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
    /* フォント読み込み (優先順: 同梱 → システム → 既定)。
     * 同梱フォントは romfs の font.bcfnt (M PLUS Rounded 1c のサブセットを
     * mkbcfnt で変換したもの)。本体フォントには頼らない。 */
    romfsInit();
    settings_load();
    g_tiles = C2D_SpriteSheetLoad("romfs:/tiles.t3x");
    g_buttons = C2D_SpriteSheetLoad("romfs:/buttons.t3x");
    g_font = C2D_FontLoad("romfs:/font.bcfnt");
    if (g_font) {
        g_font_source = "ROMFS";
    } else {
        g_font = C2D_FontLoadSystem(CFG_REGION_JPN);
        if (g_font) g_font_source = "SYSTEM";
    }

    while (aptMainLoop()) {
        touchPosition touch;
        u32 down;
        int touch_down = 0, tx = 0, ty = 0;

        hidScanInput();
        down = hidKeysDown();
        if (down & KEY_TOUCH) {
            hidTouchRead(&touch);
            tx = touch.px;
            ty = touch.py;
            touch_down = 1;
        }

        /* 状態ごとの入力 */
        if (g_ui == UI_TITLE) {
            if (down & KEY_START) break;
            if (down & KEY_SELECT) enter_update();
            if (down & (KEY_DUP | KEY_DLEFT))  g_suit_sel = (g_suit_sel + 2) % 3;
            if (down & (KEY_DDOWN | KEY_DRIGHT)) g_suit_sel = (g_suit_sel + 1) % 3;
            if (down & KEY_X) {
                g_settings_sel = 0;
                g_ui = UI_SETTINGS;
            }
            if (down & KEY_A) start_game();
            if (touch_down) {
                int i;
                if (tx >= TITLE_GEAR_X && tx < TITLE_GEAR_X + TITLE_GEAR_W &&
                    ty >= TITLE_GEAR_Y && ty < TITLE_GEAR_Y + TITLE_GEAR_H) {
                    /* 歯車タップで設定画面 */
                    g_settings_sel = 0;
                    g_ui = UI_SETTINGS;
                } else if (tx >= TITLE_SUIT_X && tx < TITLE_SUIT_X + 288 &&
                           ty >= TITLE_UPDATE_Y &&
                           ty < TITLE_UPDATE_Y + TITLE_UPDATE_H) {
                    enter_update();
                } else if (tx >= TITLE_SUIT_X &&
                           tx < TITLE_SUIT_X + TITLE_SUIT_W) {
                    for (i = 0; i < 3; i++) {
                        int y = TITLE_SUIT_Y0 + i * TITLE_SUIT_PITCH;
                        if (ty >= y && ty < y + TITLE_SUIT_H) {
                            if (g_suit_sel == i) start_game();
                            else g_suit_sel = i;
                        }
                    }
                }
            }
        } else if (g_ui == UI_SETTINGS) {
            if (down & KEY_B) {
                g_ui = UI_TITLE;
            } else {
                if (down & KEY_DUP)
                    g_settings_sel = (g_settings_sel + 5) % 6;
                if (down & KEY_DDOWN)
                    g_settings_sel = (g_settings_sel + 1) % 6;
                if (g_settings_sel < 5) {
                    if (g_settings_sel == 4) {
                        /* 赤ドラ枚数: 左右で増減、A で次の枚数へ循環 */
                        if (down & KEY_DLEFT)
                            settings_set_value(4, g_aka_count - 1);
                        if (down & KEY_DRIGHT)
                            settings_set_value(4, g_aka_count + 1);
                        if (down & KEY_A)
                            settings_set_value(4, (g_aka_count + 1) %
                                               (MJG_MAX_AKA + 1));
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
                                                      : g_aotenjou;
                            settings_set_value(g_settings_sel, !val);
                        }
                    }
                } else if (down & KEY_A) {
                    g_ui = UI_TITLE;
                }
                if (touch_down) {
                    int i;
                    if (tx >= SET_ROW_X && tx < SET_ROW_X + SET_ROW_W &&
                        ty >= SET_BACK_Y && ty < SET_BACK_Y + SET_BACK_H) {
                        g_ui = UI_TITLE;
                    } else for (i = 0; i < 5; i++) {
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
                            } else if (tx >= SET_SEG_L_X &&
                                       tx < SET_SEG_L_X + SET_SEG_W)
                                settings_set_value(i, 0);
                            else if (tx >= SET_SEG_R_X &&
                                     tx < SET_SEG_R_X + SET_SEG_W)
                                settings_set_value(i, 1);
                        }
                    }
                }
            }
        } else if (g_ui == UI_UPDATE) {
            UpdaterState st = updaterGetState();
            updaterStep();
            if (st == UPDATER_DONE && down) {
                /* 更新完了後は、何かボタンを押したら自動で再起動する
                 * (自タイトルを chainload してメインループを抜ける) */
                aptSetChainloader(0x000400000FF00200ULL, MEDIATYPE_SD);
                break;
            }
            if (down & KEY_A) {
                if (updaterGetState() == UPDATER_AVAILABLE) updaterStartApply();
            }
            if (down & KEY_B) {
                if (updaterIsBusy()) updaterRequestCancel();
                else {
                    updaterReset();
                    g_ui = UI_TITLE;
                }
            }
            if (touch_down) {
                if (updaterGetState() == UPDATER_AVAILABLE) {
                    if (tx >= 30 && tx < 150 && ty >= 90 && ty < 134)
                        updaterStartApply();
                    else if (tx >= 170 && tx < 290 && ty >= 90 && ty < 134) {
                        updaterReset();
                        g_ui = UI_TITLE;
                    }
                } else if (!updaterIsBusy() && updaterGetState() != UPDATER_DONE) {
                    if (tx >= 100 && tx < 220 && ty >= 90 && ty < 134) {
                        updaterReset();
                        g_ui = UI_TITLE;
                    }
                } else if (updaterIsBusy()) {
                    if (tx >= 100 && tx < 220 && ty >= 90 && ty < 134)
                        updaterRequestCancel();
                }
            }
        } else if (g_ui == UI_GAME) {
            if (down & KEY_START) {
                g_ui = UI_TITLE;
            } else {
                update_game(down, touch_down, tx, ty);
            }
        } else if (g_ui == UI_RESULT) {
            if (down & KEY_A) rematch();
            else if (down & KEY_B) g_ui = UI_TITLE;
            else if (touch_down) {
                if (tx >= 30 && tx < 150 && ty >= 90 && ty < 134) rematch();
                else if (tx >= 170 && tx < 290 && ty >= 90 && ty < 134)
                    g_ui = UI_TITLE;
            }
        }

        /* 描画 */
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C2D_TextBufClear(g_textbuf);
        C2D_TargetClear(g_top, COL_BG_TOP);
        C2D_SceneBegin(g_top);
        if (g_ui == UI_TITLE) draw_title_top();
        else if (g_ui == UI_SETTINGS) draw_settings_top();
        else if (g_ui == UI_GAME) draw_game_top();
        else if (g_ui == UI_UPDATE) draw_update_top();
        else draw_result_top();

        C2D_TargetClear(g_bottom, COL_BG_BOT);
        C2D_SceneBegin(g_bottom);
        if (g_ui == UI_TITLE) draw_title_bottom();
        else if (g_ui == UI_SETTINGS) draw_settings_bottom();
        else if (g_ui == UI_GAME) draw_game_bottom();
        else if (g_ui == UI_UPDATE) draw_update_bottom();
        else draw_result_bottom();
        C3D_FrameEnd(0);
    }

    if (g_tiles) C2D_SpriteSheetFree(g_tiles);
    if (g_buttons) C2D_SpriteSheetFree(g_buttons);
    if (g_font) C2D_FontFree(g_font);
    romfsExit();
    C2D_TextBufDelete(g_textbuf);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
