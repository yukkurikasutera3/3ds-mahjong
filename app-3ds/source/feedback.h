#pragma once
#include <stdbool.h>

/* お問い合わせ (裏メニュー): 3DS単体で送信が完結する。
 * 本文入りの GitHub Issue 作成URLを連番カスタム名で短縮登録し、
 * 受付側が連番を辿って回収する (定期チェック)。
 * 認証情報はゲームに埋め込まない。 */
typedef enum {
    FEEDBACK_IDLE = 0,
    FEEDBACK_SENDING,
    FEEDBACK_DONE,
    FEEDBACK_ERROR
} FeedbackState;

/* kind_label: "バグ報告" / "要望" / "その他"。text は UTF-8 本文。
 * 送信中なら false。結果は feedback_state/url/message で読む。 */
bool feedback_start(const char *kind_label, const char *text);
FeedbackState feedback_state(void);
const char *feedback_url(void);     /* 受付URL (完了時のみ) */
const char *feedback_message(void); /* 状態メッセージ */
