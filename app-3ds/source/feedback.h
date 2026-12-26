#pragma once
#include <stdbool.h>

/* お問い合わせ (裏メニュー): 本文から GitHub Issue 作成ページ
 * (題名・本文入り) の短縮URLを発行する。本人がスマホで開いて
 * 送信すると Issue になり、定期チェックできる形で届く。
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
const char *feedback_url(void);     /* 発行した短縮URL (完了時のみ) */
const char *feedback_message(void); /* 状態メッセージ */
