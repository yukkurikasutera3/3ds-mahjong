#pragma once
#include <stdbool.h>

/* アプリの版 (GitHub 自己更新の比較に使う)。
 * CIA の TitleVersion もこの版に合わせて単調増加させること
 * (同版数以下だと AM が上書きインストールを拒否する。
 *  app-3ds/build-cia.sh が APP_VERSION から自動で合わせる) */
#define APP_VERSION "1.12.1"
#define APP_VERSION_CODE 11201

/* 更新チャンネル: 3DS MIDI Player と同じ方式。
 * update-channel ブランチの version.json をマニフェストとし、
 * その中の cia_url (GitHub Releases の資産) から CIA を取得する。 */
#define APP_UPDATE_REPOSITORY "yukkurikasutera3/3ds-mahjong"
#define APP_UPDATE_MANIFEST_URL "https://raw.githubusercontent.com/yukkurikasutera3/3ds-mahjong/update-channel/version.json"
#define APP_UPDATE_CIA_PATH "sdmc:/cias/mahjong_update.cia"
#define APP_UPDATE_PART_PATH "sdmc:/cias/mahjong_update.cia.part"

typedef enum {
    UPDATER_IDLE,
    UPDATER_CHECKING,
    UPDATER_AVAILABLE,
    UPDATER_DOWNLOADING,
    UPDATER_INSTALLING,
    UPDATER_CURRENT,
    UPDATER_DONE,
    UPDATER_CANCELLED,
    UPDATER_ERROR
} UpdaterState;

/* 非同期 API: 確認と適用を分離し、確認後にユーザーの了承を挟む。
 * 実際の通信・インストールはワーカースレッド (libcurl) が行うので、
 * 呼び出し側は描画と入力を継続できる。updaterStep() は互換用の空関数。 */
void updaterStartCheck(void);
void updaterStartApply(void);
void updaterStep(void);
void updaterRequestCancel(void);
void updaterReset(void);
bool updaterIsBusy(void);
UpdaterState updaterGetState(void);
const char* updaterGetMessage(void);
const char* updaterGetRemoteVersion(void);
int updaterGetProgressPercent(void);
