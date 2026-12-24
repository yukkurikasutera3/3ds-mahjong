# 効果音候補（合成なし・生録音中心）

方針: 波形合成・AI生成・シンセ素材は除外。実物を録音した素材だけを候補にする。
各リンク先の公式ページで試聴できる。

## 本命: OpenTracks（旧DOVA-SYNDROME）稿屋 隆「麻雀シリーズ」

全て元素材「生録音」。作者コメントで用途まで指定されている。

| 用途 | 素材 | 試聴 |
|---|---|---|
| ツモ・捨て牌・鳴き（牌同士が当たる音） | 打牌 Track1 | https://opentracks.com/se/detail/310 |
| ロン・強い打牌 | 打牌 Track2 | https://opentracks.com/se/detail/310 |
| 和了・流局の手牌オープン | 打牌 Track3 | https://opentracks.com/se/detail/310 |
| リーチ（点棒一本） | 点棒 Track1 | https://opentracks.com/se/detail/308/track/3 |
| 点棒の支払い | 点棒 Track2/3 | https://opentracks.com/se/detail/308/track/3 |
| 局開始・洗牌 | 洗牌 Track1〜3 | https://opentracks.com/se/detail/307/track/3 |
| サイコロ（起家決め等） | 賽を振る | https://opentracks.com/se/detail/309 |
| 和了スタンプ・タイトルコール（呑太鼓、自前録音） | 呑太鼓 Track1〜3 | https://opentracks.com/se/detail/420 |
| 決定・リーチ宣言の締め（拍子木、実物録音） | 拍子木の音 by MATSU | https://opentracks.com/se/detail/5 |

作者コメント要旨（打牌）: Track1はツモ・捨て牌・食いなど牌の大方の動作、Track2は強い音でロン等のここぞ、Track3は上がりや聴牌流局の手牌オープン。麻雀音は全て録音したものを整えただけ。

### ライセンス（公式で確認済み 2026-12-24）
- 音源利用ライセンス: https://opentracks.com/help/articles/license/
- ゲームでの利用: https://opentracks.com/help/articles/game_trpg/
- 商用・非営利とも無料、クレジット原則不要（可能な範囲で表示推奨）、加工可（形式変換・音量・切り出し・ループ・エフェクト）
- ゲームへの組み込み可。ただし音源ファイルを容易に取り出せない対策（暗号化・コンバート）を推奨。難しい場合は「抽出して別用途に使うな」をゲームの利用規約等に明記する等の3条件で可
- 音源そのものの配布・販売は禁止。AI学習禁止
- ダウンロードにアカウント登録は不要（2026-12-25確認。公式ヘルプにも「アカウント登録なしで検索・試聴・ダウンロード可能」と明記。詳細ページの「アカウント登録すると利用できます」はコレクション等の追加機能の案内）

### このプロジェクトでの注意
- 公開GitHubリポジトリに素材MP3をそのまま入れると「音源の配布」に当たる恐れがある。素材ファイルはgitignoreして手元・PCビルド側だけに置き、CIAには変換済み（DSP-ADPCM等）で組み込む。READMEに抽出禁止の一文とクレジット（効果音：稿屋 隆／OpenTracks）を入れるのが安全。

## 対抗: Freesound CC0（実物録音、再配布も可）

CC0なのでリポジトリ同梱も問題ない。ただし麻雀専用素材は少なく、牌同士の音の代用。

| 用途 | 素材 | ライセンス | 試聴 |
|---|---|---|---|
| 牌同士が当たる音（ゲーム用タイル） | clack.wav by schizoid2k | CC0 | https://freesound.org/s/107360/ |
| 硬いクラック音（Edirol R-1録音） | Clack.wav by RutgerMuller | CC0 | https://freesound.org/people/RutgerMuller/sounds/51133/ |
| クラック音 | clack.wav by Reitanna | CC0 | https://freesound.org/people/Reitanna/sounds/244724/ |

Freesoundはダウンロードにログインが必要。ライセンスは素材ごとに違うのでCC0以外は個別確認必須（CC BY-NC等は除外）。

## その他の確認済みサイト（ボタン・ジングル用）

- 効果音ラボ https://soundeffect-lab.info/agreement/ — 商用無料・クレジット不要・アプリ操作音への組み込み可（音源むき出しでも可と明記）。ただし再配布定義が広く、効果音紹介動画等は禁止。公開リポジトリへの素材同梱は避ける。
- 小森平の無料効果音 — 作者自身の録音、商用無料・クレジット不要・製品組み込み可。素材そのものの再配布・販売は禁止。麻雀専用素材は未確認（「麻雀」は鳥のスズメ）。
- 魔王魂 — 商用無料だが著作表記が必要（「効果音：魔王魂」）。ジングル系はシンセ中心のため今回の方針では優先度低。

## 除外したもの（合成・AI生成のため）

- SFXMint「Mahjong Sound Effects」— CC0だがAI生成と明記
- itch.io各種ボードゲームSEパック（Tabletop Tactile / Baize & Bell / Board Game Pieces / Crisp Cards）— いずれも合成・AI支援と明記
- OpenTracks内の「拍子木・場面転換」「場面転換・和太鼓の音」— 元素材シンセサイザー
- 雀攻房の音 — CC BY-NC（非商用のみ）

## おすすめ構成

1. 牌まわり・リーチ・和了オープンは稿屋 隆シリーズで統一（音の世界観が揃う）
2. 和了の締めに呑太鼓、決定・宣言に拍子木
3. ボタンは拍子木の短い一打か、Freesound CC0クラックで代用
4. 素材はリポジトリに入れず、変換してCIA組み込み＋READMEに抽出禁止とクレジット
