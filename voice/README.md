# 役読み上げ (2026-12-26 調査・生成)

## 生成済み (2026-12-26)

Open JTalk + HTS Voice "Mei" (pyopenjtalk) で6ボイス×147クリップを
生成し、`app-3ds/romfs/voice.bin` (3,099,884 byte) にパック済み。
本体への組み込みは別作業。

### 6ボイス一覧

| 番号 | 名前 | half_tone | speed | 総時間 | MP3合計 |
|---|---|---|---|---|---|
| 0 | デフォルト | +5 | 1.05 | 116.5s | 511,720 byte |
| 1 | ふつう | 0 | 1.0 | 121.3s | 530,109 byte |
| 2 | あまい | +8 | 1.1 | 113.3s | 498,458 byte |
| 3 | おちつき | +2 | 0.9 | 129.0s | 561,254 byte |
| 4 | ひくい | -5 | 0.95 | 124.5s | 542,762 byte |
| 5 | はやくち | +5 | 1.35 | 100.9s | 448,509 byte |

試聴サンプルは `../voice-preview/voice0_default.wav` 〜
`voice5_hayakuchi.wav` (「リーチ、ピンフ、タンヤオ、イーペーコー、
ドラ。マンガン。」、ピーク-3dBFS)。

### クリップ対象 (147件)

`readings.tsv` の行順がそのまま clip 番号。内訳は通常役・役満・
場風/自風/連風牌/役牌の内訳・ドラ類・満貫〜六倍役満のラベル・
ローカル役56種・掛け声 (ポン/チー/カン/北抜き)・テンパイ/聴牌/
ノーテン/和了/流局/流し満貫。結果画面の表記ゆれ (混チャン/純チャン/
断么九/混全帯么九/純全帯么九) は別名クリップとして収録。
core/simscore.c の cand_add 役名、main.c の yaku_name (32種)、
g_local_defs (56種) と機械照合し、不足0件を確認済み。
自作役は名前が任意のため対象外。7倍役満以上は「%d倍役満」の
動的表記でクリップなし (六倍役満まで収録)。

### 生成方法

```
/tmp/voicevenv/bin/python voice/make_voices.py
```

- 読みは `readings.tsv` で全てカナ指定 (漢字のままでは読み間違える)。
- pyopenjtalk.tts の出力は16bit相当の振幅。ピーク-3dBFSに正規化し、
  クリップ0件を assert で確認。前後の無音は30ms残して切り詰め、
  両端5msフェード。
- ffmpeg で MP3 32kbps モノラル 22050Hz にエンコード。
- `app-3ds/source/voice_clips.h` (VOICE_COUNT / VOICE_CLIP_COUNT /
  g_voice_clip_names) も同時生成。手で編集しない。

### パック形式 (voice.bin)

- header 16byte: magic "MJVC"、u32le voices (=6)、u32le clips (=147)、
  u32le rate (=22050)
- index: voices×clips 個の {u32le offset, u32le length}
  (offset はファイル先頭から。順序は voice-major:
  voice0の全clip、voice1の全clip、…)
- 以降 MP3 データ連結。デコードは同梱済み minimp3 を想定。
- 検証済み: index 882件すべてファイル内・連続・末尾一致、
  全クリップ ffmpeg デコード可、mp3/22050Hz/モノラル/32kbps。

### ライセンス

- Open JTalk: 修正BSD
- HTS Voice "Mei": CC BY 3.0 (商用可、帰属表示必須)。
  クレジット「HTS Voice "Mei" © Nagoya Institute of Technology /
  MMDAgent Project Team, CC BY 3.0」「Open JTalk (修正BSD)」を
  README とゲーム内クレジットに入れること。

## 結論

規約問題なしで使える本命は **Open JTalk + HTS Voice "Mei"**。
ゆっくり声そのもの (AquesTalk) も個人非営利なら無料だが、
収益化動画に声が入ると使用ライセンス (6,380円/年) が要るため、
本人の動画利用を考えると Open JTalk 側が安全。

## 候補比較

| 候補 | 声 | ライセンス | ゲーム組み込み・配布 | 判定 |
|---|---|---|---|---|
| AquesTalk (ゆっくり声) | 本物 | 個人非営利は無償。営利 (広告・収益化動画、販売) は使用ライセンス 6,380円/年 (商用コンテンツ向け) または OS別買い切り。生成WAVの権利は主張しない、ゲームに組み込んで販売・配布可 (ライセンス時) | 生成済み音声の組み込み可。ライブラリ自体の組み込み配布は別ライセンス | △ 無料配布ゲーム単体なら可だが、収益化動画でプレイ映像に声が入ると要ライセンス |
| Open JTalk + Mei | 女声・古典的合成音声。高さ+5半音でゆっくり寄りにできる | Open JTalk: 修正BSD。Mei: CC BY 3.0 (商用可、帰属表示必須) | 生成音声の組み込み・配布可。クレジットを README とゲーム内クレジットに入れる | ◎ 本命 |
| Open JTalk + tohoku-f01 | 女声 | CC BY 4.0 (商用可、帰属表示必須) | 同上 | ○ 代替 |
| VOICEVOX (ずんだもん等) | 高品質 | 声ごとに規約。クレジット表記で商用可の声が多い | 生成音声の組み込み可 (声ごとの規約確認必須) | ○ 声の好み次第。ゆっくり感はない |

出典:
- AquesTalk FAQ https://www.a-quest.com/faq.html
- AquesTalk ライセンス https://www.a-quest.com/licence.html
- Mei は pyopenjtalk 同梱の LICENSE_mei_normal.htsvoice (CC BY 3.0) で確認済み

## 試聴サンプル

`../voice-preview/` に4本 (WAV)。
1. sample1_mei_normal: Mei そのまま
2. sample2_mei_high: 高さ+5半音・速さ1.05 (ゆっくり寄せ案)
3. sample3_mei_high_local: ローカル役の読み上げ例
4. sample4_mei_mid: 高さ+3半音

**本人の耳判定待ち。** 声が気に入らなければ AquesTalk (本物) か
VOICEVOX へ切り替える。生成パイプラインは同じ形で差し替え可能。

## 実装案 (判定後に着手)

- 全役名 (通常役・ローカル役56種・ドラ類・満貫等のラベル・
  リーチ/ロン/ツモ等の掛け声) を個別クリップで事前生成。
  自作役は名前が任意のため読み上げ不可 (打牌音のまま)。
- 漢字のまま渡すと読み間違える (実測: 一盃口→「いちさかずきこう」、
  槍槓→「やり」等)。**読みは全てカナで指定する** (readings.tsv)。
- 形式: MP3 32kbps モノラル 22050Hz を1ファイルにパック+索引。
  1クリップ約0.7秒で約2.8KB、全120本で約340KB。
  PCMのままだと約3.6MB増え、自己更新のダウンロードが重くなるため避ける。
  デコードは同梱済み minimp3 を流用。
- 再生: 結果画面で役名が出るたびに読み上げ (現行の短い打牌音と
  差し替え、または併用)。設定で ON/OFF + 音量は効果音に連動。
- クレジット: README と隠しメニューのクレジットに
  「HTS Voice "Mei" © Nagoya Institute of Technology / MMDAgent
  Project Team, CC BY 3.0」「Open JTalk (修正BSD)」を明記。

## 経緯

- 当初は本人の耳判定待ちで本体組み込みを止めていた。その後
  6ボイス生成まで実施 (上の「生成済み」)。本体組み込み・版上げ・
  公開は別作業。

## 音割れ修正 (2026-12-26)
sample1〜4 は生成時のゲイン誤りで全面クリップしていた
(ピーク0dBFS・クリップ率約94%・RMS -0.2dBFS)。
pyopenjtalk.tts の出力は -1..1 ではなく16bit相当の振幅
(ピーク約±3万) なので、そのまま増幅してはいけない。
修正版は sample5〜8 (*_fixed.wav)。ピーク-3dBFSに正規化、
クリップ0件、sample5 は統合ラウドネス-23.4 LUFS / 真ピーク-2.4dBTP。
生成スクリプト: make_samples_fixed.py
