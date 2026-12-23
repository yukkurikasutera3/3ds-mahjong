# 3DS麻雀（仮）

3DS（homebrew）で動く麻雀ゲーム。仕様の正本は [SPEC.md](SPEC.md)。
最初のマイルストーン「ロジック核 v0」の成果物をまとめたもの。

## ゲームの形（v0 の前提）

- 二人打ち・清一色のみの短期決戦。牌は1色9種×4枚＝36枚、配牌13枚×2人、山は残り10枚。
- 使用色は萬子／筒子／索子に切り替え可能。ロジック内部は数字1〜9だけを扱い、色は表示と緑一色の判定にだけ効く。
- 索子選択時は、緑牌（2・3・4・6・8）だけで作る緑一色が役満として有り得る。

## 構成

```
mahjong-3ds/
  SPEC.md            仕様メモ（決定事項・未決定事項）
  README.md          このファイル
  Makefile           ホスト側ビルド（テスト／シミュレーション）
  core/
    mahjong.h        ロジック核 API（C99、3DS非依存）
    mahjong.c        ロジック核 実装
  tests/
    test_mahjong.c   単体テスト
  sim/
    sim.c            CPU対CPU 簡易対局シミュレーション（CLI）
  app-3ds/
    Makefile         devkitPro 標準テンプレート準拠（../core も一緒にリンク）
    source/main.c    libctru 雛形（タイトル画面相当の最小表示＋核の自己チェック表示）
```

## ロジック核（core/）

手牌は各数字の枚数配列 `counts[9]` で表現する。

- `mj_shanten()` — シャンテン計算。通常形（面子分解の深さ優先探索＋枝刈り）と七対子の小さい方。和了形は −1。
  - シャンテンは手牌パターンの性質として数える。1と5を4枚ずつ抱えた手のように「実際にはもう引けない牌」がある場合でも、標準の定義どおりパターンで計算する（テストに明記）。
- `mj_is_win()` — 和了判定。通常形の面子分解＋七対子＋九蓮宝燈形。
- `mj_evaluate()` — 役判定・符・点数計算の第一版。
  - 対応する役：リーチ（宣言フラグを引数で受ける）、門前清自摸和、平和、断ヤオチー（役一覧外だが自然に出るため実装）、一盃口、二盃口、七対子、対々和、三暗刻、四暗刻、清一色、純チャン、混チャン、九蓮宝燈、緑一色（索子2・3・4・6・8のみ）、数え役満。
  - 混チャンは字牌のない本変種では発生しない（全帯ヤオ形は常に純チャンになる）。コード上は将来字牌を入れた場合に分岐できる形にしてある。
  - 符は面子分解と待ちの解釈を列挙し、点数が最大になる解釈を採用する（平和の両面判定、四暗刻の単騎／刻子待ちの区別など）。平和ツモ20符、七対子25符固定。
  - 親／子・ロン／ツモの点数を返す。役満は単独まで（ダブル役満は数えない。緑一色と清一色の複合も単独扱い：SPEC の未決定事項）。
  - 門前中心の第一版。副露は下記参照。
- `mj_best_discard()` — CPU用捨て牌選択。シャンテン最小 → 受け入れ総枚数最大 → 孤立牌優先。

### 副露（鳴き）の扱い

`MjHand.melds[]` と `MjMeld` というデータ構造だけ用意してある。`mj_evaluate()` は副露面子を固定面子として数えることはできるが、鳴き判断（ポン／チー／カンの可否）、食い下がり、副露時の暗刻・符の厳密な扱いなどの本格対応は次マイルストーン。ロン和了で「和了牌と同種の刻子は明刻扱い」という簡略化も v0 の割り切りとして残っている（単騎待ちの四暗刻は正しく役満になる）。

## ビルド／テスト方法（ホスト側）

```sh
make            # test と sim_cpu をビルド
make check      # 単体テスト全件 + シミュレーション200局
./test          # 単体テストのみ
./sim_cpu [局数] [seed] [man|pin|sou]
```

### 結果（2026-12-21、VM内 gcc 13.3）

- 単体テスト：**58/58 パス**
  - シャンテン 0／1／2 のケースは、和了判定だけを使う「テンパイまでの交換距離」という独立した方法でも検証済み（2シャンテンは両方式で一致した手を採用）。
  - 九蓮宝燈、緑一色、四暗刻単騎は役満の点数まで確認。平和ツモ（20符・倍満のツモ支払い）、三暗刻ロン（50符）、七対子（25符）、純チャン＋一盃口、清一色の跳満ロン（子12000／親18000）など。
- CPU対CPUシミュレーション（鳴きなし、ツモ／ロンのみ、リーチ宣言なし）：
  - 索子 1000局（seed 20261221）：和了 999局（99.9%、ツモ456／ロン543）、流局 1局、平均ツモ回数 2.8回／局
  - 筒子 1000局（seed 42）：和了 998局、流局 2局、平均 2.9回
  - 萬子 1000局（seed 7）：和了 1000局、流局 0局、平均 2.9回
  - 全局が必ず和了か流局で終了することを確認。配牌時点からテンパイ近辺の手が多く、想定どおり超短期決戦になっている。

## 3DS側のビルド

前提：devkitPro（devkitARM + libctru）が導入されていること。

```sh
export DEVKITPRO=/opt/devkitpro
cd app-3ds
make        # mahjong-3ds.3dsx ができる
```

現状、この VM には devkitPro が入っていないため **.3dsx の実ビルドは未実施**。雛形（Makefile と source/main.c）は用意済みで、main.c はスタブヘッダでの構文チェックのみ通過している。実ビルドはツールチェーン導入が前提。

## 今回の到達点と残り

到達点：
- ロジック核 v0（シャンテン／和了／役・符・点数／捨て牌選択）がホストでテスト全件パス
- CPU対CPUで1局が最後まで回ることを確認
- 3DS側の雛形（タイトル画面相当＋核の自己チェック表示、STARTで終了）

残り（次マイルストーン以降）：
- 副露判定の本格対応（ポン／チー／カン、鳴き判断、食い下がり、暗刻判定の厳密化）
- 王牌／ドラの扱い（SPEC の未決定事項：山が10枚しかない前提での簡略化）
- リーチ宣言まわり（供託、裏ドラ、一発）
- 流局の条件と罰符／ノーテン扱い、連荘、対局の長さ（東風／半荘／1局）
- 緑一色＋清一色の複合をダブル役満にするか
- 3DS実機向け：描画（牌の絵、索子2・3・4・6・8は緑単色で描く）、タッチ入力、対局画面、効果音
- 色の決め方（対局ごとに選択画面／設定で固定）

## 3DS実ビルド結果（2026-12-21 追記）

VM に構築済みの devkitPro（arm-none-eabi-gcc 16.1.0、libctru/citro2d）で実ビルド成功。上記「未実施」の記述はこの追記で更新される。

手順：

```sh
source /etc/profile.d/devkitpro.sh   # DEVKITPRO / DEVKITARM / PATH を設定
cd app-3ds
make        # mahjong-3ds.3dsx / .smdh / .elf を生成
```

結果：

- 生成物：`app-3ds/mahjong-3ds.3dsx`（126,836 bytes、先頭マジック `3DSX`（33 44 53 58）を確認、SHA-256: 6c6e5a507223ba17d77f26f20afcbbd8210ac5d84565c865c52ff76d6f69e7bf）
- `source/main.c` と `core/` は無修正で実ヘッダでもコンパイル通過（ロジック核の公開APIに変更なし）。
- 修正は `app-3ds/Makefile` のみ（現行 devkitPro テンプレートへの追随）：
  1. チェック対象を DEVKITPRO → DEVKITARM に変更し、include を `$(DEVKITPRO)/libctru/3ds_rules` → `$(DEVKITARM)/3ds_rules` に変更
  2. CFLAGS に `-D__3DS__` を追加
  3. SMDH の依存を現行方式に変更（`export _3DSXDEPS := $(if $(NO_SMDH),,$(OUTPUT).smdh)` を追加し、.3dsx の依存を `$(_3DSXFLAGS)` → `$(_3DSXDEPS)` に変更。旧書き方では `--smdh=...` が依存ファイル名として解釈され smdhtool が失敗していた）

## .cia 生成結果（2026-12-21 追記、バナーなし版）

makerom v0.19.0（/opt/devkitpro/tools/bin/makerom）で、麻雀アプリ本体の .cia を生成した。
**この .cia にはバナー（banner.bin）が入っていない**（bannertool は使用していない）。
インストールと起動には支障ないが、ホームメニューで選択した時に上画面のバナー表示は出ない。

手順：

```sh
export PATH=/opt/devkitpro/tools/bin:$PATH
cd app-3ds/cia
# CXI化（-banner を指定しない＝バナーなし）。rsf は app-3ds/cia/mahjong.rsf
makerom -f cxi -o mahjong-3ds.cxi -rsf mahjong.rsf -target t -exefslogo \
        -elf ../mahjong-3ds.elf -icon ../mahjong-3ds.smdh
# CIA化
makerom -f cia -o ../mahjong-3ds.cia -content mahjong-3ds.cxi:0:0
```

rsf の要点（3DS MIDI Player の template.rsf 流用パターンを麻雀用に変更）：
- Title: "3DS MAHJONG" / ProductCode: "CTR-P-MJ3D"
- UniqueId: **0xFF002**（MIDI Player の 0xF4D49、CIA検証テストの 0xFF001 とは別の値。今後の更新でも変更しないこと）

結果：
- 生成物：`app-3ds/mahjong-3ds.cia`（121,792 bytes、SHA-256: f9d4197a6872fd3b4e6b2afa4120387958282e3ede4fdd3ba40d739e9c4e3736）
- TitleId：`000400000ff00200`
- ctrtool で構造検証済み：証明書チェーン／チケット／TMD が読め、NCCH コンテンツ（0x16800 bytes、Product code CTR-P-MJ3D）も正しく格納されている。

## v1「遊べる版」実装結果（2026-12-21 追記）

1局まるごと遊べる版を実装し、.3dsx / .cia とも作り直した。

### 実装内容

- 対局進行モジュール `core/game.h` / `core/game.c`（C99、3DS非依存）：
  - 配牌13枚×2・山36枚、ツモ→捨て牌の交互進行、山が尽きたら流局
  - ツモ／ロン（相手の捨て牌へのロン確認フェーズ付き）の判定と点数移動
  - リーチ宣言：宣言可能な時のみ可。捨て牌は最善手（テンパイになる牌）を自動選択し、1000点を供託に出す。宣言後はツモ切り固定。和了者が供託を回収し、流局時は次局へ持ち越し
  - 二人打ちのツモ払い：core の評価は4人前提（親ツモ total＝all×3 等）なので、本モジュールで「相手1人分だけ」の支払いに直して適用する。ロンは ron_points をそのまま使用
  - 再戦は点数・供託を持ち越して次局開始できる
- 3DS側 `app-3ds/source/main.c` を全面実装（citro2d の図形＋文字）：
  - 色選択画面：萬子／筒子／索子を十字キーまたはタップで選び、A／再タップで開始
  - 上画面：対局状況（山の残り・供託・親・両者の点数とリーチ表示、CPU の手牌（裏向き）と両者の河、メッセージ）
  - 下画面：自分の手牌。タップで選択→もう一度タップで捨てる（十字キー左右＋A でも可）。ツモ牌には「ツモ」表示、シャンテン／テンパイ表示あり
  - ツモ／リーチ／ロン／見逃しは画面ボタン（タッチ）とキー（X／Y／A／B）の両対応
  - CPU は mj_best_discard（シャンテン最小→受け入れ最大）で捨て、リーチ可能なら宣言する。CPU の手番と CPU のロンは約50フレーム置いてから実行
  - 結果画面：役一覧・翻・符・点数（役満表示対応）、供託回収分、流局時はテンパイ／ノーテンと供託持ち越しを表示。A で再戦（勝者が親なら連荘、それ以外と流局は親交代）、B でタイトルへ
  - 牌の表示：数字＋色の漢字。索子の緑牌（2・3・4・6・8）は数字を緑色で描き、色帯も緑にする（緑一色の見分けのため）
- `app-3ds/Makefile`：LIBS に `-lcitro2d -lcitro3d` を追加

### v1 の範囲外（割り切り）

- 副露（ポン／チー／カン）は未実装。鳴いた手では遊べない
- リーチの細部：供託と回収・持ち越しは実装したが、裏ドラ・一発・ドラ自体はなし（王牌もなし）
- フリテンは見ない（自分の河でロンできる牌でもロン可能として扱う）
- 流局時の罰符（ノーテン罰符）はなし。点数移動はしない
- 対局は1局ずつの繰り返し（東風／半荘の概念なし）。親決めは上記の簡易ルール

### ホスト側検証（VM内 gcc）

- `make check`：既存の単体テスト **58/58 パス**（ロジック核は無変更）
- 対局モジュールの新規テスト `tests/test_game.c`：自動プレイ（ツモ／ロンは常時選択、リーチ可能なら常時宣言）で3色×300シード＝**900局、全て終了**。3601チェック・失敗0
  - 内訳：和了894局（ツモ431／ロン463）、流局6局、リーチ宣言があった局762局
  - 全局面で点数の保存（2人の合計＋供託＝50000）と牌の保存（手牌＋河＋山＝36）を検証
  - リーチ後のツモ切り制限（ツモ牌以外を切ろうとすると失敗し手牌が変わらない）も実局面で検証
  - 再戦（点数持ち越し）も検証
- CPU対CPUシミュレーション（sim/）も従来どおり完走

### 3DS実ビルド結果（v1）

```sh
source /etc/profile.d/devkitpro.sh
cd app-3ds && make        # .3dsx
export PATH=/opt/devkitpro/tools/bin:$PATH
cd app-3ds/cia
makerom -f cxi -o mahjong-3ds.cxi -rsf mahjong.rsf -target t -exefslogo \
        -elf ../mahjong-3ds.elf -icon ../mahjong-3ds.smdh
makerom -f cia -o ../mahjong-3ds.cia -content mahjong-3ds.cxi:0:0
```

- `app-3ds/mahjong-3ds.3dsx`：**169,564 bytes**、マジック `3DSX` 確認、SHA-256: 1b2063489583fbc4609fe92e7e918b923078da4f73608d0c7e543bc6e8a99ae0、コンパイル警告なし
- `app-3ds/mahjong-3ds.cia`：**152,000 bytes**（バナーなし、v0 と同じ）、SHA-256: 5439231d2b66c0b3863aaa44f6a8c73bb16504a0468dae0c13707ac706ab5934
- ctrtool 検証済み：TitleId `000400000ff00200`（UniqueId 0xFF002 を維持）がチケット／TMD／NCCH で一致、Product code CTR-P-MJ3D

## v1.1 実装状況（2026-12-21 追記）

実装は完了し、実ビルドも完了した（2026-12-21、環境再構築後）。残るブロッカーは GitHub リポジトリ／リリース作成のみ（下記）。

### 実装内容

- **日本語フォント修正**：`app-3ds/source/main.c` の全テキスト描画（draw_text / draw_text_center の2箇所に集約）を、システムフォント使用に変更。起動時に `C2D_FontLoadSystem(CFG_REGION_JPN)` で読み込み、成功したら全文字列を `C2D_TextFontParse` でパースする。読み込み失敗時は g_font = NULL のまま従来の `C2D_TextParse`（既定フォント）で描画するフォールバック付き。見た目の作り込みはしていない（デザインは後の版）。
- **GitHub 自己更新**：新規 `app-3ds/source/updater.h` / `updater.c`。3DS MIDI Player の updater を踏襲：
  - マニフェスト `https://raw.githubusercontent.com/yukkurikasutera3/3ds-mahjong/update-channel/version.json`（version / version_code / cia_url / cia_size / cia_sha256）を取得し、version_code と比較
  - 新しい版があれば GitHub Releases の資産 CIA を `sdmc:/cias/mahjong_update.cia.part` にダウンロードし、サイズと SHA-256 を検証してから確定
  - AM サービス（AM_StartCiaInstall 等）経由でアプリ内インストールし、再起動を促す
  - 差分：MIDI Player は libcurl + ワーカースレッドだが、本環境の portlibs に curl が無いため転送は libctru 標準の httpc、処理は毎フレーム少しずつ進める協調型ステップ（処理中表示と進捗バー、B でキャンセル可）。TLS 証明書検証は MIDI Player と同様に無効化し、完全性は SHA-256 照合で担保
  - アプリ側の版は APP_VERSION "1.1.0" / APP_VERSION_CODE 10100（updater.h）
  - タイトル画面に「アップデート確認 (SELECT)」ボタン追加。確認→あれば「更新する (A) / もどる (B)」→ダウンロード→インストール→「再起動してください」。最新なら「最新です」、通信エラー時は内容を表示してタイトルへ戻れる
- updater.c は実ヘッダの署名に合わせたスタブでホスト構文チェック済み（gcc -Wall -Wextra、警告なし）。ホスト側テストは従来どおり 58/58 + 対局テスト 900局・3601チェック全件パス（core/ は無変更）。

### ブロッカー（未完の理由）

1. **devkitPro 環境が VM 再起動で消失** → **解決済み（2026-12-21）**：ユーザーの明示許可（「開発環境の作り直し、進めてよい」）を得て、`~/workspace/devkitpro-setup/install.sh` 相当の手順で再構築した（pkgs/ キャッシュから復旧。途中でVM起動時のシステム apt 処理がロックを保持していたため apt 経由の前提導入は省略し、libarchive-tools の代わりに Flatpak ランタイム同梱の bsdtar を使うラッパーを /usr/local/bin/bsdtar に置いて repo-add を通した。dkp-pacman の dpkg 状態も正常化済み、登録パッケージ20個）。再構築後の実ビルド結果：
   - `app-3ds/mahjong-3ds.3dsx`：**197,584 bytes**、マジック `3DSX` 確認、SHA-256: 8222a23963f7b0b0c6008438f60715ef389bc35e306a93defa274d88e8466c7c（警告なしでビルド）
   - `app-3ds/mahjong-3ds.cia`：**169,920 bytes**（バナーなし、UniqueId 0xFF002 維持）、SHA-256: 3ec1323f2e3e2da71d5ecb1dc62fd7969dbb95d08213c7ff61e8407d8b31c1b5
   - ctrtool 検証済み：TitleId `000400000ff00200` がチケット／TMD／NCCH で一致、Product code CTR-P-MJ3D
   - 環境検証：公式 hello-world サンプルが 124,756 bytes の .3dsx を生成（再構築前と同一サイズ）
   - ホスト側テスト再確認：既存 58/58 パス＋対局テスト 900局・3601チェック失敗0（core/ 無変更）
   - `gh-update/version.json` を生成済み（version 1.1.0 / version_code 10100 / cia_url は想定リリースURL `https://github.com/yukkurikasutera3/3ds-mahjong/releases/download/v1.1/mahjong-3ds.cia`、cia_size と cia_sha256 は上記 .cia の実測値）。配置（update-channel ブランチへの push）はリポジトリ作成後。
2. **GitHub リポジトリ作成・リリース作成がコネクタ経由で不可**：
   - `create_repository` は GitHub API から 403（Resource not accessible by integration）を返し、Muse GitHub App 連携では新規リポジトリを作れない。gh CLI は未ログイン（コネクタ運用上、別途の認証フローは行わない）。
   - コネクタのツール一式にリリース作成・資産アップロード用ツールが無いため、v1.1 リリースの作成もこちらでは行えない。
   - 必要なユーザー作業：(a) github.com で public の空リポジトリ `yukkurikasutera3/3ds-mahjong` を作成し、Muse GitHub App の対象に含める。(b) ビルド後に作る v1.1 リリース（タグ `v1.1`、資産 `mahjong-3ds.cia` と `mahjong-3ds.3dsx`）を GitHub 上で作成する。リリースノートの下書きは `RELEASE_NOTES_v1.1.md`。
   - リポジトリができれば、ソース一式の push と update-channel ブランチへの version.json 配置はコネクタ（push_files）で実施可能。version.json は CIA ビルド後に `gh-update/make_version_json.sh` で生成する。

### 実機で確認してほしいポイント

- タイトルで色（萬子／筒子／索子）が十字キーとタップの両方で選べて、対局が始まるか
- 下画面の手牌タップ：1回で選択（浮き上がり＋黄色枠）、もう1回で捨てられるか。ツモ牌の「ツモ」表示が見えるか
- 上画面に CPU の河・自分の河・山の残り・点数が正しく増えていくか
- CPU が捨て牌／リーチ／ツモ／ロンをする様子と、間（約1秒弱）が不自然でないか
- 自分がロンできる時にロンボタンが出て、見逃しもできるか
- リーチボタンが出る局面で宣言でき、供託1000点が減点され、以後ツモ切りになるか
- 和了時に役・翻・符・点数と点数移動が結果画面に出て、再戦（A）とタイトル戻り（B）が動くか
- 索子選択時、2・3・4・6・8 の数字が緑色で表示されるか
- 日本語表示（漢字・かな）が化けずに読めるか

## GitHub 公開と自動リリース（2026-12-21 追記）

- リポジトリ：https://github.com/yukkurikasutera3/3ds-mahjong （public、ユーザーが作成）
- ソース一式を main ブランチへ push 済み（ビルド成果物・中間ファイルは .gitignore で除外）。
- ワークフロー配置の注意（2026-12-21）：`.github/workflows/release.yml` は Muse GitHub App の権限（Workflows 権限なし）のためコネクタ経由で push できなかった（Git Trees / Contents API とも 403）。同一内容を `gh-update/workflow-release.yml` としてリポジトリに置いてあるので、**ユーザーが GitHub の Web UI で `.github/workflows/release.yml` を新規作成し、その内容を貼り付ける**作業が一度だけ必要。ファイルを追加する commit が main に入れば、その push でワークフローが起動し、以降は自動で回る。
- 自動リリース：`.github/workflows/release.yml`（GitHub Actions）
  - main へ push されると devkitPro 公式 Docker イメージ（devkitpro/devkitarm）でアプリをビルドし、makerom（Project_CTR のソースからビルド）で .cia 化する。
  - バージョンの単一の正は `app-3ds/source/updater.h` の APP_VERSION / APP_VERSION_CODE。リリースタグは APP_VERSION の major.minor から `v<major>.<minor>`（例：1.1.0 → v1.1）と機械的に決める。
  - その版のリリースがまだ無ければ GitHub Releases に `mahjong-3ds.cia` と `mahjong-3ds.3dsx` を資産として公開し、update-channel ブランチの `version.json`（アプリ内アップデータが読むマニフェスト）を新しい版に更新する。既存リリースがある場合はビルドを省略し、資産から version.json を再生成するだけにする。
  - 認証はワークフロー標準の GITHUB_TOKEN（contents: write）。
- アプリ内アップデータの流れ：タイトル画面で SELECT → update-channel の version.json を確認 → 新しい版があれば Releases の CIA をダウンロードし SHA-256 を検証 → AM サービス経由でインストール。

## v1.2 実装結果（2026-12-21 追記）日本語フォントの同梱化

v1.1 のシステムフォント方式（`C2D_FontLoadSystem`）は実機で日本語が表示されなかった（ユーザー確認済み）。v1.2 では本体フォントに頼らず、アプリにフォントを持たせる方式に変更した。

### フォント生成（gh-update/fontwork/ に作業物）

- 文字セット（825文字）：`app-3ds/source/` の全ソースから使用文字を収集し、ひらがな・カタカナ全般、CJK 記号、全角/半角の英数・記号、麻雀用語の漢字（役名一式、東南西北白發中などの牌字、局・本場・供託・点数まわり）を追加（収集スクリプトは `gh-update/fontwork/collect_chars.py`、文字一覧は同 `chars.txt`）。
- 元フォント：M PLUS Rounded 1c Regular（`~/workspace/ostplayer-v4/scratch/neon-3ds/materials/fonts-compare/MPLUSRounded1c-Regular.ttf`）。
- `pyftsubset`（`python3 -m fontTools.subset --text-file=chars.txt --no-hinting --desubroutinize`）でサブセット化（796グリフ、234,696 bytes）→ `mkbcfnt -s 16` で BCFNT 化。セル寸法 31x30（本体フォントとほぼ同寸）、1シート、**528,284 bytes**。
- 生成物を `app-3ds/romfs/font.bcfnt` に配置（.gitignore の対象外なので、ソース push 時にそのまま含められる）。

### 組み込みと読み込み

- `app-3ds/Makefile`：`ROMFS := romfs` を追加し、.3dsx へ romfs を同梱（`--romfs`）。
- CIA 側：mkromfs3ds の出力は IVFC 形式でなく makerom に弾かれるため、`app-3ds/cia/mahjong.rsf` に `RomFs: RootPath: "../romfs"` を追加し、makerom 自身にディレクトリから RomFS（IVFC）を構築させる。**コマンドラインで `-romfs` を渡すと import 扱いになって失敗する**ので渡さないこと。CI ワークフローも同じ rsf を使うため、この変更だけで追随する。
- `main.c`：起動時に `romfsInit()` → `C2D_FontLoad("romfs:/font.bcfnt")` → 失敗したら `C2D_FontLoadSystem` → それも失敗したら既定フォント、の順にフォールバック。タイトル画面下部に診断行 `FONT: ROMFS / SYSTEM / DEFAULT`（英字）を追加し、実機でどのフォントが使われたか分かるようにした。デザインの作り込みはしていない。

### ビルドと検証

```sh
source /etc/profile.d/devkitpro.sh
cd app-3ds && make        # .3dsx (romfs 同梱)
export PATH=/opt/devkitpro/tools/bin:$PATH
cd app-3ds/cia
makerom -f cxi -o mahjong-3ds.cxi -rsf mahjong.rsf -target t -exefslogo \
        -elf ../mahjong-3ds.elf -icon ../mahjong-3ds.smdh
makerom -f cia -o ../mahjong-3ds.cia -content mahjong-3ds.cxi:0:0
```

- `app-3ds/mahjong-3ds.3dsx`：**727,276 bytes**、マジック `3DSX` 確認、SHA-256: c69b56c3090c1063834ca786bdeb9392cb60b0754be58c18e1dc0b51533b14da
- `app-3ds/mahjong-3ds.cia`：**721,856 bytes**（バナーなし、UniqueId 0xFF002 維持）、SHA-256: 2ad65e417334888e28162c492d1303d2f05fa9a63a632966e4e73a5acc956a40
- ctrtool 検証済み：TitleId `000400000ff00200`、Product code CTR-P-MJ3D、NCCH の RomFS（0x86000 bytes）を展開して `font.bcfnt`（528,284 bytes、SHA-256 が同梱元と一致）が入っていることを確認。
- ホスト側テスト：既存 58/58 パス、対局テスト 900局・3601チェック失敗0、CPUシミュレーション完走（core/ は無変更）。
- バージョン：`APP_VERSION "1.2.0"` / `APP_VERSION_CODE 10200`（updater.h が単一の正）。`gh-update/version.json` も v1.2 の CIA 実測値で再生成済み（ローカルのみ）。
- **GitHub への push・リリースはまだ行っていない。** 実機で日本語表示（タイトル画面の診断行が `FONT: ROMFS` になること）を確認してから別途行う。

### 実機で確認してほしいポイント（v1.2）

- タイトル画面に日本語が表示されるか。あわせて診断行が `FONT: ROMFS` になっているか（`SYSTEM` / `DEFAULT` の場合は同梱フォントの読み込みに失敗している）。
- 対局画面・結果画面・アップデート画面の日本語も読めるか。

## v1.3 実装結果（2026-12-22 追記）文字が一切出ない不具合の修正

v1.2 を実機へ入れたが、日本語どころか英字の診断行 `FONT: ROMFS` すら出なかった。

### 真因

`main.c` の `draw_text` / `draw_text_center` の成功判定が逆だった。

```c
if (text_parse(&t, buf) != 0) return;   /* 誤り */
```

citro2d 1.7.0 の `c2d/text.h` によれば、`C2D_TextParse` / `C2D_TextFontParse` は
成功時に「処理が止まった位置へのポインタ」（通常は末尾の `'\0'`）を返し、
失敗時のみ NULL を返す。つまり旧コードは成功するたびに描画せず戻っており、
フォントの出どころによらず全テキストが表示されなかった（v1.1 で導入された
`text_parse` ラッパー以来の不具合）。`== NULL` 判定に修正し、再発防止の
コメントも付けた。

### あわせて直したもの（アップデータ）

- 受信長を `httpcGetDownloadSizeState` の差分で測っていたのを、
  実受信長を返す `httpcDownloadData` に変更。小さい応答（version.json）が
  全量届いた状態で差分が 0 になり中身を捨てる経路を潰した
  （実機で更新確認が一瞬で失敗した疑いの1つ。確定ではない）。
- `httpcInit` は GET のみなので 0 を先に試す形に変更。
- 更新確認の前に Wi-Fi 接続状態（`ACU_GetStatus`）を見て、未接続なら
  その旨を表示する。マニフェスト形式エラーの表示に受信バイト数を追加。
  エラー表示の `(%08lX)` 形式は維持（フォント修正後は読めるはず）。

### ビルドと検証

- バージョン：`APP_VERSION "1.3.0"` / `APP_VERSION_CODE 10300`、UniqueId 0xFF002 維持。
- `app-3ds/mahjong-3ds.3dsx`：**727,896 bytes**、マジック `3DSX` 確認、
  SHA-256: 342d4a3f5491bea967ee391ba7fab1ca2c6df2934451d27eee8ca427784788a5
- `app-3ds/mahjong-3ds.cia`：**721,856 bytes**（バナーなし）、
  SHA-256: 9344d424803dd792a3f078a129856007708cd93ea227e498ac9a74539c4fc2dd
- ctrtool 検証済み：TitleId `000400000ff00200`、Product code CTR-P-MJ3D、
  RomFS を展開して `font.bcfnt`（528,284 bytes、SHA-256 が同梱元と一致）を確認。
- ホスト側テスト：58/58 パス、対局テスト 900局・3601チェック失敗0、sim 完走。
- **公開はしていない**（テスト版 CIA まで）。実機確認後に別途判断する。

### 実機で確認してほしいポイント（v1.3）

- タイトル画面に日本語と診断行 `FONT: ROMFS` が出るか。
- タイトルで SELECT → 更新確認がどうなるか（「最新です」か、エラーなら
  その文面とコード）。

## v1.4 実装結果（2026-12-22 追記）アップデータを libcurl 方式へ置換

v1.3 で日本語表示は直った（実機確認済み）が、更新確認は
「更新情報が取得できません (HTTP 2115098112)」で失敗した。
2115098112 は HTTP ステータスとしてあり得ない値で、httpc 経路の
どこかでゴミ値が入っている。深追いせず、3DS MIDI Player で
実機実績のある libcurl + mbedtls + ワーカースレッド方式へ置換した。

### 変更点

- `app-3ds/source/updater.c`：通信部分を全面置換。MIDI Player の
  updater.c を踏襲（socInit 1MB バッファ＋curl_global_init、
  リダイレクト最大8回追従、進捗％、B キャンセル、CA 検証無効＋
  SHA-256 照合）。UI 側の状態機械（UpdaterState）と画面遷移・
  ボタン操作、日本語メッセージ文面は維持。エラー表示は
  `(curl %d)` / `(HTTP %ld)` / `(%08lX)` のコード付き。
  `updaterStep()` は互換用の空関数になった。
- `app-3ds/Makefile`：LIBS に `-lcurl -lmbedtls -lmbedx509
  -lmbedcrypto -lz` を追加、LIBDIRS に `$(PORTLIBS)` を追加。
- RSF は変更なし（soc:U、ssl:C、http:C、ac:u、am:u は既存）。
- バージョン：`APP_VERSION "1.4.0"` / `APP_VERSION_CODE 10400`、
  UniqueId 0xFF002 維持。

### ビルドと検証

- `app-3ds/mahjong-3ds.3dsx`：**1,539,952 bytes**（curl/mbedtls リンク分増）、
  SHA-256: 70b50f76b40b186f216ea824bfad82013929b019384441e2f27658141efcf7b2
- `app-3ds/mahjong-3ds.cia`：**1,229,760 bytes**（バナーなし）、
  SHA-256: 1a0a3c3f82ce9ba08ad4b2e0cba4af2c2139d8241b2020d733f8562d58125375
- ctrtool 検証済み：TitleId `000400000ff00200`、Product code CTR-P-MJ3D、
  RomFS を展開して `font.bcfnt`（528,284 bytes、SHA-256 が同梱元と一致）を確認。
- ホスト側テスト：58/58 パス、対局テスト 900局・3601チェック失敗0。
- **公開はしていない**（テスト版 CIA まで）。公開中の version.json は
  1.2.0 のままなので、v1.4 本体で更新確認すると「最新です (v1.4.0)」が正常系。

### 実機で確認してほしいポイント（v1.4）

- タイトルで SELECT → 「最新です (v1.4.0)」と出るか
  （エラーなら文面とコードをそのまま）。
- 更新確認中に B でキャンセルして戻れるか。

## v1.5 実装結果（2026-12-22 追記）ツモ牌を右端に分離表示

本人の指示「つもった牌をみぎはしに牌1マス分開けておけ」への対応。
core ではツモ牌も手牌 counts に含まれているため、表示側で理牌済み13枚と
ツモ牌1枚に分け、ツモ牌を右端へ空き1マスを挟んで置くようにした。

### 変更点

- `app-3ds/source/main.c`：
  - プレイヤーの捨て牌フェーズでは、表示リストを「理牌済み13枚＋ツモ牌」
    の順にし、初期選択も右端のツモ牌に合わせた。
  - 描画とタッチ判定で同じ座標計算（`hand_tile_x`）を共有。空きマスや
    牌間の1pxを触っても選択されず、ツモ牌のタップ／再タップ捨て牌、
    十字キー選択、選択ハイライト、「ツモ」表示、リーチ中表示は従来どおり。
  - 相手のターン、ロン確認中などツモ牌を分離しない局面では、従来どおり
    理牌順に詰めて表示する。
  - 14枚＋空き1マス＝15マスを下画面320pxへ収めるため、手牌の牌幅を
    21pxから20pxへ調整（全体314px、左右余白は各3px）。
- バージョン：`APP_VERSION "1.5.0"` / `APP_VERSION_CODE 10500`、
  UniqueId 0xFF002 維持。

### ビルドと検証

- `app-3ds/mahjong-3ds.3dsx`：**1,540,012 bytes**、
  SHA-256: eb332948f7c2172bacffd2ae73c0f4e7db67602b7ba950cd5789bfd3faa016aa
- `app-3ds/mahjong-3ds.cia`：**1,229,760 bytes**（バナーなし）、
  SHA-256: 1ccdcdcc04ab321cff65cea8d5807fb9a170a73c0f2179260b5fbb32b3973e3f
- ctrtool 検証済み：TitleId `000400000ff00200`、Product code CTR-P-MJ3D、
  RomFS を展開して `font.bcfnt`（528,284 bytes、SHA-256 が同梱元と一致）を確認。
- ホスト側テスト：58/58 パス、対局テスト 900局・3601チェック失敗0、
  CPUシミュレーション200局完走。
- **公開はしていない**（テスト版 CIA まで）。

### 実機で確認してほしいポイント（v1.5）

- 自分の番で、理牌済み13枚の右に空き1マスを挟んでツモ牌だけが
  右端に離れて表示され、初期選択もそのツモ牌になっているか。
- 空きマスをタップしても選択が変わらず、ツモ牌や理牌側の牌を
  タップ→再タップで正しく捨てられるか。
- 相手のターンやロン確認中は、手牌が詰めて表示されるか。
- リーチ中もツモ牌が右端に分離表示され、ツモ切りできるか。

## v1.6（2026-12-22、自己更新インストール失敗の修正）

実機で v1.4 から SELECT 自己更新したところ、ダウンロード後の
インストール書き込みで `C8E083FC` が出た。原因は CIA の TitleVersion が
全版 0.0.0 (0) だったこと。AM は同版数以下への上書きインストールを
書き込み段階で拒否する（FBI 経由が通るのは FBI が既存タイトルを
先に消すため）。

### ビルド手順（今後の版もこれで）

**CIA の TitleVersion はアプリ版数に合わせて単調増加させること**
（3DS MIDI Player の慣例と同じ）。makerom v0.19.0 は `-minor`/`-micro`
を TMD/チケットへ反映せず major だけが残る（実測：1.6.0 指定 →
1.0.0 (1024)）ため、生成後にチケット/TMD の版数フィールド
（u16 BE）を書き換える。

`app-3ds/build-cia.sh` が一連の手順を自動で行う：

1. `source/updater.h` の `APP_VERSION` から版数を読む
2. `make` で .elf/.3dsx をビルド
3. makerom で CXI → CIA（`-major/-minor/-micro` 付き）
4. `cia/patch_title_version.py` でチケット（+0x1E6）と
   TMD（+0x1DC）の TitleVersion を
   `(major<<10)|(minor<<4)|micro` に書き換え
5. ctrtool で TitleId / TicketVersion / TitleVersion を表示

版を上げるときは `updater.h` の `APP_VERSION` / `APP_VERSION_CODE`
を更新して `build-cia.sh` を実行するだけでよい。

### ビルドと検証（v1.6）

- バージョン：`APP_VERSION "1.6.0"` / `APP_VERSION_CODE 10600`、
  UniqueId 0xFF002 維持。本体機能は v1.5 と同じ。
- `app-3ds/mahjong-3ds.cia`：**1,229,760 bytes**（バナーなし）、
  SHA-256: 6f79efce2bc21cb336aeb663c9a6896fc247feb905af9ff57f650084673b56b6
- ctrtool 検証済み：TitleId `000400000ff00200`、Product code CTR-P-MJ3D、
  **TicketVersion / TitleVersion とも 1.6.0 (1120)**、
  RomFS 内 `font.bcfnt`（528,284 bytes）の同梱を確認。
- ホスト側テスト：58/58 パス、対局テスト 900局・3601チェック失敗0、
  CPUシミュレーション200局完走。

## v1.7（2026-12-22、自己更新インストール失敗の再対策）

v1.6（TitleVersion 1.6.0 (1120)）でも実機の自己更新は同じ
`C8E083FC` で失敗した。自己更新が通る 3DS MIDI Player との差分を
実測したところ、MIDI Player の CIA は makerom 一段ビルド
（`-f cia -elf -icon -banner -major/-minor/-micro`）で TMD の
content ID が非ゼロなのに対し、麻雀は二段ビルド
（CXI→CIA、`-content cxi:0:0`）で content ID が 0 だった。
v1.7 では一段ビルドに変更してこの差分を潰す（banner は
bannertool 不在のため付けないまま）。

### ビルド手順の変更

`app-3ds/build-cia.sh` の makerom 実行を一段ビルドに変更：

```
makerom -f cia -o ../mahjong-3ds.cia -elf ../mahjong-3ds.elf \
        -icon ../mahjong-3ds.smdh -rsf mahjong.rsf -target t -exefslogo \
        -major "$MAJOR" -minor "$MINOR" -micro "$MICRO"
```

（`cia/` から実行する。RSF の RomFs RootPath `../romfs` が
そのまま効き、font.bcfnt が RomFS に入ることを確認済み。）
TitleVersion の書き換え（`cia/patch_title_version.py`）は従来どおり。

### ビルドと検証（v1.7）

- バージョン：`APP_VERSION "1.7.0"` / `APP_VERSION_CODE 10700`、
  UniqueId 0xFF002 維持。本体機能は v1.6 と同じ。
- `app-3ds/mahjong-3ds.cia`：**1,229,760 bytes**（バナーなし）、
  SHA-256: 7811b507f4792fc3e10342351057987a4f41c92d65d7b95cd451da7c397c102a
- ctrtool 検証済み：TitleId `000400000ff00200`、Product code CTR-P-MJ3D、
  **ContentId 0x6ac3a19e（非ゼロ）**、
  **TicketVersion / TitleVersion とも 1.7.0 (1136)**、
  RomFS 内 `font.bcfnt`（528,284 bytes）の SHA-256 が同梱元と一致、
  exefs 内に icon（SMDH 14,016 bytes）あり。
- ホスト側テスト：58/58 パス、対局テスト 900局・3601チェック失敗0、
  CPUシミュレーション200局完走。

## v1.8（2026-12-22、更新完了後の自動再起動）

本人の実機で v1.4→v1.7 の自己更新が成功した（一段ビルド化が
効いた）。v1.8 では本人の指示により、更新完了画面
（UPDATER_DONE）で何かボタンを押したら自動で再起動するようにした。

- `app-3ds/source/main.c`：UPDATER_DONE 状態で任意のボタン入力
  （`down` のいずれかのビット）を受けたら
  `aptSetChainloader(0x000400000FF00200ULL, MEDIATYPE_SD)` で
  自タイトルを指定してメインループを抜ける。キャンセル・エラー
  状態のボタン操作は従来どおり。
- 完了メッセージを「何かボタンを押すと再起動します」に更新
  （updater.c の完了メッセージと下画面表示の両方）。
- 新文面の「何」「押」が同梱フォント未収録だったため、
  `gh-update/fontwork/collect_chars.py` で文字セットを再収集
  （871文字）し、pyftsubset＋`mkbcfnt -s 16` で font.bcfnt を
  再生成（528,608 bytes、842グリフ）して romfs へ配置。

### ビルドと検証（v1.8）

- バージョン：`APP_VERSION "1.8.0"` / `APP_VERSION_CODE 10800`、
  UniqueId 0xFF002 維持。
- `app-3ds/mahjong-3ds.cia`：**1,233,856 bytes**（バナーなし）、
  SHA-256: 5403095cb2b633429764d5dc9f9cb1acce17d590fff3eb53430d20c6507f3b51
- ctrtool 検証済み：TitleId `000400000ff00200`、Product code CTR-P-MJ3D、
  **ContentId 0xd53f9d66（非ゼロ）**、
  **TicketVersion / TitleVersion とも 1.8.0 (1152)**、
  RomFS 内 `font.bcfnt`（528,608 bytes）の SHA-256 が同梱元と一致。
- ホスト側テスト：58/58 パス、対局テスト 900局・3601チェック失敗0、
  CPUシミュレーション200局完走。

## v1.12（2026-12-22、鳴き・ドラ・フリテン）

- 鳴き: ポン（真ん中横向き）・チー（左端横向き）・大明槓・暗槓・加槓（槍槓ロンあり）。
  プレイヤーとCPU両方。副露で手牌が減り、食い替え禁止あり。
  鳴きボタン＋見送り、時間制限なし。「鳴きなし」「自動和了」トグル付き。
  CPUはシャンテンが下がる（またはテンパイ維持の）鳴きをする。
- ドラ: 王牌4枚（生牌6枚）。ドラ表示は上画面左上、カンごとにカンドラ表示。
  3回目以降のカンは生牌末尾から嶺上を取りカンドラは増えない。
  裏ドラ・赤牌なし。嶺上開花あり。
- フリテン: 捨て牌フリテン・同巡フリテン（見逃し後、自分のツモまでロン不可）・
  リーチ後フリテン（見逃したらその局ロン不可、ツモ可）。役なしロン不可も判定
  （清一色が常時付く現行ルールでは実質発生しない）。
- リーチ後は自動ツモ切り（ツモ和了できる時と暗槓できる時は止まる）。
- 同梱フォント再生成（903文字、嶺上開花の「花」等を含む）。UI文字列に全角スペースなし。
- バージョン 1.12.0 / 11200、TitleVersion 1.12.0 (1216)。

## v1.12.2（2026-12-22、Neonボタン組み込み）

- 下画面のボタン（ポン/チー/カン/ロン/ツモ/リーチ/見送り、
  鳴きなし/自動和了トグル）をNeon作の画像ボタン
  （assets/neon-buttons、透過PNG 11枚）に差し替え。
  tex3dsで buttons.t3x 化して romfs 同梱（gfx/build-buttons.sh）。
- タップ判定は画像矩形そのもの。無効時は tint でグレーアウト。
  チーが複数ある時は画像上に数字（456等）を重ねる。
  リーチ取消は素材にない文言のためプレート色のテキストボタン。
  シートが読めない時は従来テキストボタンへフォールバック。
- バージョン 1.12.2 / 11202、TitleVersion 1.12.2 (1218)。
  CIA 1,500,096 bytes、SHA-256
  142ad072748f30879556da7d10d7adca94c7b06d1d5a3953d007db6efce18354、
  ContentId 0xe22356a5（非ゼロ）。RomFS内 buttons.t3x / tiles.t3x /
  font.bcfnt のSHAが同梱元と一致することをctrtoolで確認。
- ホスト側テスト：67/67 パス、対局900局・3604チェック失敗0。

## v1.12.3（2026-12-22、アシスト表示の修正）

- 実機報告「なにきるといいよ（おすすめ／待ち表示）が出ない」への対応。
  旧待ち表示は「選択牌を切るとテンパイになる時だけ」出る仕様で、
  ほとんどの局面では何も表示されなかったのが主因。あわせて旧パネル
  (x100..312, y52..152) が「リーチ中」「フリテン」表示 (x200) の上に
  重なって潰していた。
- 「あなたの手牌 (タップで選択→もう一度タップで捨てる)」ラベルを削除。
- アシストパネルを x92..312, y54..158 へ配置（ボタン列・トグル・
  副露 y168・手牌 y208 のどれとも重ならない）。下画面の最後に描画し、
  外枠アクセント付き。待ち／受け入れ牌は幅20・間隔22で9種すべて収まる。
- 自分の捨て牌フェーズでは常時表示：テンパイになる切りでは待ち牌・
  残枚数・役なし・フリテン、非テンパイでは「切ると何シャンテンか」と
  受け入れ牌・残枚数・合計枚数。おすすめ切り（シャンテン最小→
  受け入れ残枚数最大→孤立牌優先、食い替え禁止・リーチ不可牌は除外、
  リーチ中はツモ切り固定）を下段に表示し、選択牌がおすすめなら
  「おすすめの切りです」。未選択時（鳴き直後等）はおすすめ切り自体を
  表示して「牌を選んでください」。
- 「リーチ中」「フリテン」はトグル下の左列 (x8, y158/176) へ移動。
- 新規文言は同梱フォント収録済み文字のみ（subset.ttf の cmap で確認、
  フォント再生成なし）。UI文字列に全角スペースなし。
- バージョン 1.12.3 / 11203、TitleVersion 1.12.3 (1219)。
  CIA 1,504,192 bytes、SHA-256
  ed74ac2ba3d4aa2fca414b4ec929cefe753e22a09163d188e302c0066497e9e9、
  ContentId 0x82479b25（非ゼロ）、TitleId 000400000ff00200。
- ホスト側テスト：67/67 パス、対局900局・3604チェック失敗0。

## v1.12.4（2026-12-22、ダブルリーチ）

- ダブルリーチを実装。配牌後、鳴き（カン含む）なしの第一打で
  リーチ宣言したら2翻。相手が鳴いていたら不成立。CPUも同様。
- 結果画面の役表示は「ダブルリーチ」（リーチとは重複表示しない）。
  宣言時のメッセージも「ダブルリーチ！」になる。
- 「ダブルリーチ」の文字は同梱フォント収録済み（カタカナ全収録、
  フォント再生成なし）。UI文字列に全角スペースなし。
- バージョン 1.12.4 / 11204、TitleVersion 1.12.4 (1220)。
  CIA 1,504,192 bytes、SHA-256
  4283c4cf157df91ae783632409d9ec850e04f8ba38e609e14c06b99d2f715bcb、
  ContentId 0x4003895f（非ゼロ）、TitleId 000400000ff00200。
- ホスト側テスト：67/67 パス、対局900局・3623チェック失敗0
  （ダブルリーチ成立／鳴きあり不成立／カン先行不成立の
  シナリオ追加）。

## v1.12.4（2026-12-22、ダブルリーチ）

- ダブルリーチを実装。配牌後、鳴き（カン含む）なしの第一打で
  リーチ宣言したら2翻。相手が鳴いていたら不成立。CPUも同様。
- 結果画面の役表示は「ダブルリーチ」（リーチとは重複表示しない）。
  宣言時のメッセージも「ダブルリーチ！」になる。
- バージョン 1.12.4 / 11204、TitleVersion 1.12.4 (1220)。
  CIA 1,504,192 bytes、SHA-256
  4283c4cf157df91ae783632409d9ec850e04f8ba38e609e14c06b99d2f715bcb、
  ContentId 0x4003895f（非ゼロ）。

## v1.12.5（2026-12-23、雀魂ルール役の追加）

- 役は雀魂ルールで揃える方針（本人確定）。不足役を追加:
  一発（鳴かれた時点で無効）、槍槓、海底摸月、河底撈魚、一気通貫、
  三槓子、混老頭（現行1色では発生しない）、流し満貫、天和、地和、
  四槓子。四暗刻単騎と純正九蓮宝燈はダブル役満。役満複合は加算
  （数え役満は複合しない）。フリテン時のロンは役満でも不可。
- 裏ドラ（リーチ和了時、結果画面に表示）と赤ドラ（赤5が1枚、
  手牌・河・副露・ドラ表示で赤画像表示）を追加。王牌は
  (ドラ表示,裏ドラ表示) x2組に変更。槓ドラは暗槓即乗り、
  大明槓・加槓は後乗り。嶺上牌は生牌末尾から取る。
- ローカル役（燕返し、槓振り、十二落抬、三連刻、五門斉、一色三順、
  一筒摸月、九筒撈魚、人和、大車輪、大竹林、大数隣、石の上にも三年、
  大七星）は後で設定切り替え式。字牌・多色が要る役は普通の麻雀化の段。
  詳細は SPEC.md。
- 「地」が同梱フォント未収録だったため文字セット再収集（986文字）し
  font.bcfnt 再生成（957グリフ、529,412 bytes）。
- バージョン 1.12.5 / 11205、TitleVersion 1.12.5 (1221)。
  CIA 1,504,192 bytes、SHA-256
  ad75132c0002bf9ffc8bf0a402f1a02e7a8acaa094ecf33f3e3541a8e5130c8f、
  ContentId 0x5fa8f614（非ゼロ）、TitleId 000400000ff00200。
- ホスト側テスト：71/71 パス、対局900局・3664チェック失敗0。

## v1.12.6（2026-12-23、二人打ちの全額支払い）

- 点数精算を二人打ち仕様に修正。ロン・ツモとも相手が総点数を
  全額支払う（役満は親48000／子32000、満貫は親12000／子8000）。
  従来はツモ時に四人打ちの各自支払い分（親ツモのオール、子ツモの
  親支払い分）だけを精算していたため、役満ツモが16000になっていた。
- 結果画面の点数表示も総額表示になる（win_points が総額）。
- core に mj_total_points() を追加し、通常点（親3翻25符ツモ
  1600オール=総額4800、子1翻30符ツモ400・700=総額1100）も検証。
  実局面では清一色常時成立のため満貫未満は発生しない。
- バージョン 1.12.6 / 11206、TitleVersion 1.12.6 (1222)。
  CIA 1,504,192 bytes、SHA-256
  042093d440dccca2e2caec56e7c68db44f15c743a573118d9766a5708444dde0、
  ContentId 0x52f9672f（非ゼロ）、TitleId 000400000ff00200。
- ホスト側テスト：83/83 パス、対局900局・3728チェック失敗0
  （親/子 x ツモ/ロン x 役満/満貫の精算シナリオ追加）。

## v1.12.7（2026-12-23、リーチ宣言牌の横向き）

- 相手（CPU）のリーチ宣言牌が河で横向きになっていなかった問題を修正。
  宣言牌の河内位置を core が保持するようにし（riichi_discard_index）、
  自分・相手とも宣言牌を横向きで描く。横向き牌の分だけその行の
  後続牌をずらして隣と被らせない。寄せはその家の「上」基準
  （自分は少し上、対面は少し下）。
- 河の回転は席基準に一般化（自分0度／下家-90度／対面180度／
  上家+90度、宣言牌は基準角+90度）。4人化しても上家・下家で
  その家の向きに対して横になる。SPEC.md に明記。
- バージョン 1.12.7 / 11207、TitleVersion 1.12.7 (1223)。
  CIA 1,504,192 bytes、SHA-256
  55e4d3211bf142af6174e8013dcafcc5cb22fff2d4e99ad2c415ea42fe38a45e、
  ContentId 0x1469c419（非ゼロ）、TitleId 000400000ff00200。
- ホスト側テスト：83/83 パス、対局900局・3731チェック失敗0
  （自分・相手の宣言牌インデックス保持シナリオ追加）。

## v1.13.0（2026-12-23、アシスト設定）

- アシスト設定を追加。タイトル下画面のセグメント（標準／高打点）と
  対局中の下画面左列ボタンで切り替え、設定は
  sdmc:/3ds/mahjong-3ds/settings.txt に保存して次回起動でも保持
  （鳴きなし／自動和了も同ファイルに保存）。
- 標準は従来どおりシャンテン最小→受け入れ最大。高打点は受け入れ
  枚数を見ず、役の可能性 x 翻 + ドラ/赤ドラ保持でおすすめを選ぶ
  （シャンテン2以上悪化は候補外）。
- 赤ドラ枚数を対局ルールで切り替え可能にした（本人指示）。
  設定画面（歯車）の「赤ドラ」行で0／1／2／3／4枚（既定1枚）、
  settings.txt（aka_count）に保存。対局開始時・次局開始時に反映し、
  手牌・河・副露の赤表示と赤ドラ翻数は枚数ぶん数える。
- ドラ表示を5組（初回1組+カン4回分）に修正（本人訂正）。
  36枚では表示5組+裏5枚を物理牌で確保できないため、表示牌は
  山を消費せず別デッキ（9種x4枚）から抽選する。詳細は SPEC.md。
- アシストパネルに「狙いやすい役」行を追加。★確定役を先に、
  可能性順に ＞／＝ で表示。パネル右上に現在のモード表示。
- UIを漆黒プレート（金縁＋青緑アクセント）の共通部品で作り込み。
  タイトル画面の色選択・アシスト設定・アップデート確認も同部品化。
  実機座標モック: mock/assist-ui-mock.html / .png。
- 「狙」「★」等を含むためフォント再生成（994グリフ、529,672 bytes）。
- バージョン 1.13.0 / 11300、TitleVersion 1.13.0 (1232)。
  CIA 1,524,672 bytes、SHA-256
  0f47c66f8d5f12388e9684f9c4b1e1ddb174bb3a237085cd84934535ddea0294、
  ContentId 0xd1ddbbdc（非ゼロ）、TitleId 000400000ff00200。
- ホスト側テスト：91/91 パス（アシスト選定シナリオ8件追加）、
  対局900局・3731チェック失敗0。

## v1.14.0（2026-12-23、選択フロー）

- 選択フローを実装。初回注意書き（「相手はCPUのみです。通信対戦は
  ありません（コストの都合）。」OKボタン、settings.txt の notice_seen
  で2回目以降は出さない）→人数選択（1人・2人・3人・4人、各行に
  ルール例）→モード選択（◀▶ページ送り、L/R・左右キー・タッチ、
  ドットとページ数表示）→ルール設定→対局開始。
- 実働モードは2人「清一色 36枚」のみ。17歩・清一色の試練・索發・
  すずめ雀、1人（何切る・牌効率・役作りスコア・上海ミニ）、
  3人（通常ルール・東天紅）、4人（通常ルール・四川血戦）は
  「準備中」表示で選択不可（暗転）。
- ルール設定6項目: 使用色（萬/筒/索、従来タイトルの色選択を統合）・
  鳴き（あり/暗槓のみ/なし、全員対象）・ドラ表示（なし/1枚/2枚、
  なしは裏ドラ・カンドラもなし）・赤ドラ（なし〜4枚）・
  青天井（OFF/ON）・和了縛り（なし/1翻/2翻/満貫/役満、役の翻数で判定）。
  プリセット標準（鳴きあり・ドラ1枚・赤1枚・縛り1翻）／
  硬派（暗槓のみ・ドラなし・赤なし・満貫縛り）／
  インフレ（ドラ2枚・赤4枚・青天井・縛りなし）。個別変更で
  自動的に「カスタム」表示。初期化（Y）で標準に戻る。
  上画面に選択中項目の説明と適用中ルールを表示。
- 人数選択に歯車設定（アシスト等、従来どおり）と前回再開（Y、
  前回ルールのまま即対局）を配置。SELECTで更新確認、STARTで終了。
  設定は settings.txt に保存し再起動後も保持
  （notice_seen / last_players / suit / rule_naki / rule_dora /
  rule_shibari を追加）。
- core に MjgRules と mjg_setup_rules を追加（鳴き制限・ドラ表示枚数・
  和了縛りを対局へ反映、次局でも保持）。従来の mjg_setup 系は互換維持。
- フォント再生成（900グリフ、529,688 bytes）。M PLUS Rounded 1c に
  無い「槓」「發」等は Shippori Mincho のサブセットを mkbcfnt の
  第2入力で補い、表示文字列の全文字が収録済みであることを確認。
  記号類の収録を絞り1シートに収めた（collect_chars.py 参照）。
- バージョン 1.14.0 / 11400、TitleVersion 1.14.0 (1248)。
  CIA 1,541,056 bytes、SHA-256
  d91aa1ced94a7739025af63fd62da63e796380e07c3160040159b9c96384b30e、
  ContentId 0xb20652b9（非ゼロ）、TitleId 000400000ff00200。
  RomFS 内 font.bcfnt の SHA 一致を ctrtool で確認。
- ホスト側テスト: 132/132 パス、対局900局・4286チェック失敗0、
  sim 200局完走。
