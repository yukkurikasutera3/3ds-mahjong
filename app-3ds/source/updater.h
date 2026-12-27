#pragma once
#include <stdbool.h>

/* アプリの版 (GitHub 自己更新の比較に使う)。
 * CIA の TitleVersion もこの版に合わせて単調増加させること
 * (同版数以下だと AM が上書きインストールを拒否する。
 *  app-3ds/build-cia.sh が APP_VERSION から自動で合わせる) */
#define APP_VERSION "1.28.14"
#define APP_VERSION_CODE 12814

/* 更新チャンネル: 3DS MIDI Player と同じ方式。
 * update-channel ブランチの version.json をマニフェストとし、
 * その中の cia_url (GitHub Releases の資産) から CIA を取得する。 */
#define APP_UPDATE_REPOSITORY "yukkurikasutera3/3ds-mahjong"
#define APP_UPDATE_MANIFEST_URL "https://raw.githubusercontent.com/yukkurikasutera3/3ds-mahjong/update-channel/version.json"
#define APP_VERSIONS_MANIFEST_URL "https://raw.githubusercontent.com/yukkurikasutera3/3ds-mahjong/update-channel/versions.json"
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
    UPDATER_LIST_READY,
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
/* 今キャンセルできるか (タイトル削除後は不可) */
bool updaterCanCancel(void);
/* タイトル削除後のインストール失敗で、検証済みCIAから入れ直せるか */
bool updaterCanRetryInstall(void);
bool updaterRetryInstall(void);
UpdaterState updaterGetState(void);
const char* updaterGetMessage(void);
const char* updaterGetRemoteVersion(void);
int updaterGetProgressPercent(void);
/* 進捗の実数 (ダウンロード/インストール共通)。total=0 は不明。 */
unsigned long long updaterGetProgressDone(void);
unsigned long long updaterGetProgressTotal(void);
/* 平滑化した転送・書き込み速度 (bytes/秒)。不明なら 0。 */
unsigned long long updaterGetProgressSpeed(void);
/* 推定残り時間 (秒)。速度が安定するまで -1、完了で 0。 */
int updaterGetEtaSeconds(void);

/* 好きなバージョン取得 (v1.18): update-channel の versions.json に
 * 全リリースと取得不可フラグ (致命的な不具合のあった版) を置き、
 * 一覧から選んでダウンロード・インストールできる。 */
#define UPDATER_MAX_VERSIONS 64
typedef struct {
    char version[16];
    int version_code;
    char cia_url[1024];  /* g_dl_url と同じ長さまで受ける */
    unsigned long long cia_size;
    char cia_sha256[65];
    bool blocked;      /* 致命的な不具合のため取得不可 */
    char reason[256];  /* 取得不可の理由 */
    char note[256];    /* 版の内容メモ (長い文も途中で切らない) */
} UpdaterVersionEntry;

void updaterStartVersionList(void);
int updaterVersionCount(void);
const UpdaterVersionEntry* updaterVersionAt(int index);
/* 選んだ版の取得を開始する。取得不可・処理中なら false。 */
bool updaterStartInstallVersion(int index);
