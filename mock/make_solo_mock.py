#!/usr/bin/env python3
# 1人モード新練習＋隠しメニュー モック生成
def t(code, w=42, style=""):
    return f'<img class="tileimg" src="../app-3ds/gfx/{code}.png" style="width:{w}px;{style}">'
def row(codes, w=42, gap=2, style=""):
    return f'<div style="display:flex;gap:{gap}px;justify-content:center;{style}">' + "".join(t(c, w) for c in codes) + "</div>"

# 場面2 点数申告: 234m 345p 678s 678p 55p ロン8p リーチ平和 2翻30符 子ロン2000
score_hand = "m2 m3 m4 p3 p4 p5 s6 s7 s8 p6 p7 p5 p5".split()
# 場面3 危険牌あて: CPU河（s6がリーチ宣言牌のつもり）/ 自分の手牌
cpu_river = "m9 p1 z2 s9 m1 p9 z4 s3".split()
my_hand = "m3 m4 m5 p6 p7 s3 s4 s8 s9 z6 z6 m8 p3".split()
# 場面4 役あて: 22334455667788s 二盃口＋清一色（ロン8s）
yaku_hand = "s2 s2 s3 s3 s4 s4 s5 s5 s6 s6 s7 s7 s8".split()

def menu_row(title, desc, right, sel=False, new=False):
    cls = "plate sel" if sel else "plate"
    badge = '<span class="pill red" style="font-size:15px;padding:1px 10px;vertical-align:3px">NEW</span> ' if new else ""
    return (f'<div class="{cls}" style="position:relative;left:0;right:0;margin:0 30px 10px;padding:9px 22px">'
            f'<span style="font-size:25px">{badge}{title}</span>'
            f'<span class="sub" style="font-size:17px;margin-left:14px">{desc}</span>'
            f'<span style="float:right;color:#e8c87a;font-size:19px;padding-top:4px">{right}</span></div>')

solo_rows = "".join([
    menu_row("何切る", "受け入れ最大・高打点", "最高 1000"),
    menu_row("待ち牌あて", "四麻／三麻", "最高 900"),
    menu_row("点数シミュレーション", "手牌を組んで計算", ""),
    menu_row("点数申告", "和了形を見て点数を答える", "未挑戦", sel=True, new=True),
    menu_row("危険牌あて", "リーチ相手に一番安全な牌", "未挑戦", new=True),
    menu_row("役あて", "成立している役を全部選ぶ", "未挑戦", new=True),
])

hidden_rows = "".join([
    menu_row("サウンドテスト", "BGM・効果音を試聴", "▶", sel=True),
    menu_row("役図鑑", "通常役＋ローカル役56種＋自作役", ""),
    menu_row("CPU観戦", "CPU同士の対局を眺める", ""),
    menu_row("統計", "通算和了・最高打点・練習記録", ""),
    menu_row("デバッグ表示", "FPS・処理時間の表示", "OFF"),
    menu_row("クレジット", "素材・ライセンス表記", ""),
])

html = f"""<!DOCTYPE html><html lang="ja"><head><meta charset="utf-8">
<title>3DS麻雀 1人モード新練習＋隠しメニュー モック v1</title>
<style>
@font-face{{font-family:Yuji;src:url(fonts/YujiSyuku.ttf)}}
@font-face{{font-family:Shippori;src:url(fonts/ShipporiMincho.ttf)}}
*{{box-sizing:border-box}} body{{margin:0;background:#0a0a09;font-family:Shippori,serif;color:#f2ead8}}
.wrap{{width:900px;margin:0 auto;padding:26px 50px 40px}}
.label{{font-size:19px;color:#cfc6ae;margin:26px 0 10px;letter-spacing:.08em}} .label b{{color:#e8c87a;font-weight:normal}}
.screen{{position:relative;overflow:hidden;margin:0 auto;background:radial-gradient(120% 90% at 50% 0%,rgba(232,200,122,.10),transparent 55%),radial-gradient(140% 120% at 50% 115%,rgba(0,0,0,.5),transparent 60%),repeating-linear-gradient(45deg,rgba(255,255,255,.014) 0 2px,transparent 2px 7px),linear-gradient(180deg,#153c2b,#0d2b1f 55%,#081f16);box-shadow:0 18px 50px rgba(0,0,0,.65),inset 0 0 0 1px rgba(201,164,92,.35)}}
.top{{width:800px;height:480px}} .bottom{{width:640px;height:480px}}
.head{{font-family:Yuji,serif;color:#f0d896;text-shadow:0 2px 10px rgba(0,0,0,.6)}}
.sub{{color:#b9c4b2}}
.plate{{position:absolute;border-radius:14px;background:linear-gradient(180deg,rgba(38,52,44,.92),rgba(16,26,21,.94) 55%,rgba(10,18,14,.96));border:1px solid rgba(201,164,92,.45);box-shadow:0 10px 24px rgba(0,0,0,.45),inset 0 1px 0 rgba(255,240,200,.22)}}
.plate.sel{{border-color:#e8c87a;background:linear-gradient(180deg,rgba(74,62,34,.95),rgba(34,36,24,.96));box-shadow:0 10px 26px rgba(0,0,0,.5),0 0 0 1px rgba(232,200,122,.35),0 0 28px rgba(232,200,122,.18)}}
.plate.sel::before{{content:"";position:absolute;left:0;top:14px;bottom:14px;width:5px;border-radius:3px;background:#c73e2e}}
.pill{{display:inline-block;border-radius:999px;padding:3px 14px;border:1px solid rgba(201,164,92,.5);color:#d8cba4}}
.pill.on{{background:#e8c87a;color:#241a08;border-color:#e8c87a}}
.pill.red{{background:#c73e2e;color:#fff;border-color:#e8c87a}}
.tileimg{{border-radius:4px;box-shadow:0 2px 5px rgba(0,0,0,.45)}}
.notes{{width:800px;margin:34px auto 0;line-height:1.9;font-size:18px;color:#d8d0ba}} .notes b{{color:#e8c87a;font-weight:normal}}
.btn{{display:inline-block;padding:10px 34px;border-radius:12px;background:linear-gradient(180deg,#8a6d2f,#5e4a1e);border:1px solid #e8c87a;color:#fff3d0;font-size:22px}}
.chip{{display:inline-flex;align-items:center;justify-content:center;width:34px;height:34px;border-radius:50%;background:radial-gradient(circle at 35% 30%,#fff3d0,#e8c87a 55%,#9a7a38);border:2px dashed #6b5524;color:#241a08;font-size:17px}}
.key{{display:inline-flex;align-items:center;justify-content:center;width:44px;height:44px;border-radius:10px;background:linear-gradient(180deg,#3a3f3a,#171a17);border:1px solid rgba(201,164,92,.6);color:#f0d896;font-size:21px;box-shadow:0 4px 0 #000}}
</style></head><body><div class="wrap">

<div class="label"><b>1. 1人モード選択</b>　既存3つ＋新練習3つ（NEW）　上画面＝選択中の説明、下画面＝一覧</div>
<div class="screen top">
  <div class="head" style="position:absolute;top:26px;left:0;right:0;text-align:center;font-size:44px">1人モード</div>
  <div class="plate" style="left:90px;right:90px;top:110px;padding:26px 34px;font-size:24px;line-height:1.75">
    <span class="head" style="font-size:32px">点数申告</span><br>
    和了した手牌と条件を見て、点数を答える練習です。<br>
    初級は翻数、中級は点数の4択、上級は符まで数えて申告します。<br>
    <span class="sub" style="font-size:20px">10問1000点満点。最高記録は難易度ごとに保存されます。</span>
  </div>
  <div style="position:absolute;bottom:36px;left:0;right:0;text-align:center">
    <span class="pill on">初級・翻数</span> <span class="pill">中級・点数</span> <span class="pill">上級・符計算</span>
  </div>
</div>
<div class="screen bottom" style="margin-top:14px;padding-top:22px">
  {solo_rows}
</div>

<div class="label"><b>2. 点数申告（中級）</b>　条件と和了形から点数を4択　答えた後は役・翻・符の内訳を解説</div>
<div class="screen top">
  <div style="position:absolute;top:24px;left:0;right:0;text-align:center;font-size:23px">
    <span class="pill red">リーチ</span> <span class="pill">東場・南家</span> <span class="pill">ロン</span>
    <span class="pill">ドラ表示 {t("s1",26,"vertical-align:-6px")}</span> <span class="pill">3 / 10問</span>
  </div>
  <div style="position:absolute;top:150px;left:0;right:0">
    {row(score_hand, 46)}
    <div style="text-align:center;margin-top:16px;font-size:22px" class="sub">ロン牌　{t("p8",46,"vertical-align:-14px;border:2px solid #c73e2e")}</div>
  </div>
  <div class="head" style="position:absolute;bottom:34px;left:0;right:0;text-align:center;font-size:34px">何点？</div>
</div>
<div class="screen bottom" style="margin-top:14px">
  <div style="display:grid;grid-template-columns:1fr 1fr;gap:16px;padding:44px 40px 0">
    <div class="plate" style="position:relative;padding:22px 0;text-align:center;font-size:32px">1,300</div>
    <div class="plate sel" style="position:relative;padding:22px 0;text-align:center;font-size:32px">2,000</div>
    <div class="plate" style="position:relative;padding:22px 0;text-align:center;font-size:32px">2,600</div>
    <div class="plate" style="position:relative;padding:22px 0;text-align:center;font-size:32px">3,900</div>
  </div>
  <div style="position:absolute;bottom:34px;left:0;right:0;text-align:center;font-size:20px" class="sub">
    正解すると「リーチ・平和　2翻30符」の内訳を表示
  </div>
</div>

<div class="label"><b>3. 危険牌あて</b>　相手リーチの河を見て、一番安全な牌を手牌から選ぶ　現物・筋・壁・字牌の解説付き</div>
<div class="screen top">
  <div style="position:absolute;top:24px;left:0;right:0;text-align:center;font-size:23px">
    <span class="pill red">CPU リーチ</span> <span class="pill">東場・南家</span> <span class="pill">7 / 10問</span>
  </div>
  <div class="sub" style="position:absolute;top:96px;left:0;right:0;text-align:center;font-size:20px">CPUの河（横向きがリーチ宣言牌）</div>
  <div style="position:absolute;top:140px;left:0;right:0">
    {row(cpu_river, 44)}
    <div style="display:flex;gap:2px;justify-content:center;margin-top:8px">
      {t("p9",44)}{t("m2",44)}{t("s6",44,"transform:rotate(90deg);margin:0 8px")}{t("z7",44)}
    </div>
  </div>
  <div class="head" style="position:absolute;bottom:34px;left:0;right:0;text-align:center;font-size:32px">一番安全な牌は？</div>
</div>
<div class="screen bottom" style="margin-top:14px">
  <div class="sub" style="position:absolute;top:60px;left:0;right:0;text-align:center;font-size:20px">自分の手牌から1枚タップ</div>
  <div style="position:absolute;top:170px;left:0;right:0">
    {row(my_hand, 44)}
  </div>
  <div style="position:absolute;bottom:40px;left:0;right:0;text-align:center;font-size:20px" class="sub">
    解説例：三索は河にある現物。五萬は無筋で危険
  </div>
</div>

<div class="label"><b>4. 役あて</b>　和了形に成立している役を全部選ぶ　ローカル役も出題（図鑑と連動）</div>
<div class="screen top">
  <div style="position:absolute;top:24px;left:0;right:0;text-align:center;font-size:23px">
    <span class="pill">門前・ロン</span> <span class="pill">ドラ表示 {t("m1",26,"vertical-align:-6px")}</span> <span class="pill">2 / 10問</span>
  </div>
  <div style="position:absolute;top:150px;left:0;right:0">
    {row(yaku_hand, 46)}
    <div style="text-align:center;margin-top:16px;font-size:22px" class="sub">ロン牌　{t("s8",46,"vertical-align:-14px;border:2px solid #c73e2e")}</div>
  </div>
  <div class="head" style="position:absolute;bottom:34px;left:0;right:0;text-align:center;font-size:32px">成立している役は？</div>
</div>
<div class="screen bottom" style="margin-top:14px">
  <div style="display:flex;flex-wrap:wrap;gap:14px;justify-content:center;padding:52px 36px 0;font-size:25px">
    <span class="pill">リーチ</span><span class="pill on">断ヤオ九</span><span class="pill">平和</span>
    <span class="pill">一盃口</span><span class="pill">三色同順</span><span class="pill on">清一色</span>
    <span class="pill">混一色</span><span class="pill on">二盃口</span><span class="pill">七対子</span>
    <span class="pill">ドラ1</span><span class="pill">赤ドラ</span><span class="pill">嶺上開花</span>
  </div>
  <div style="position:absolute;bottom:36px;left:0;right:0;text-align:center">
    <span class="btn">決定</span>
    <span class="sub" style="font-size:19px">&nbsp; 完全一致100点／1つ違い50点</span>
  </div>
</div>

<div class="label"><b>5. 隠しメニュー入口</b>　タイトル画面でコマンド入力（本体ではヒント表示なし）</div>
<div class="screen top">
  <div class="head" style="position:absolute;top:56px;left:0;right:0;text-align:center;font-size:120px;letter-spacing:.14em">麻雀</div>
  <div style="position:absolute;top:250px;left:0;right:0">
    {row("s2 s3 s4 s5 s6".split(), 52)}
  </div>
  <div style="position:absolute;bottom:44px;left:0;right:0;text-align:center" class="sub">
    <span style="font-size:21px">タイトルで十字キーとボタンを順に入力すると開く（案）</span>
  </div>
</div>
<div class="screen bottom" style="margin-top:14px">
  <div style="position:absolute;top:70px;left:0;right:0;text-align:center">
    <span class="key">↑</span> <span class="key">↑</span> <span class="key">↓</span> <span class="key">↓</span>
    <span class="key">←</span> <span class="key">→</span> <span class="key">←</span> <span class="key">→</span>
    <span class="key">B</span> <span class="key">A</span>
  </div>
  <div class="plate" style="left:60px;right:60px;top:170px;padding:24px 30px;font-size:22px;line-height:1.8">
    入力に成功すると朱の印と短い効果音で知らせ、<br>
    下画面が隠しメニューに切り替わる。<br>
    <span class="sub" style="font-size:19px">一度開いたら、次回からはタイトル下部に小さく入口を出す案もあり。</span>
  </div>
</div>

<div class="label"><b>6. 隠しメニュー</b>　サウンドテスト／役図鑑／CPU観戦／統計／デバッグ表示／クレジット</div>
<div class="screen top">
  <div class="head" style="position:absolute;top:26px;left:0;right:0;text-align:center;font-size:44px">隠しメニュー</div>
  <div class="plate" style="left:90px;right:90px;top:110px;padding:24px 34px;font-size:23px;line-height:1.8">
    <span class="head" style="font-size:30px">サウンドテスト</span><br>
    BGM3曲と効果音をその場で再生できます。<br>
    <span class="sub" style="font-size:20px">メニュー／対局／リーチ、洗牌・打牌・点棒・太鼓・拍子木ほか。</span>
  </div>
  <div style="position:absolute;bottom:40px;left:0;right:0;text-align:center;font-size:21px">
    <span class="pill on">▶ メニューBGM</span> <span class="pill">対局BGM</span> <span class="pill">リーチBGM</span> <span class="pill">洗牌</span> <span class="pill">打牌</span>
  </div>
</div>
<div class="screen bottom" style="margin-top:14px;padding-top:22px">
  {hidden_rows}
</div>

<div class="notes">
<b>仕様案</b><br>
・<b>点数申告</b>：生成した和了形＋条件（場風・自風・ロン/ツモ・リーチ・ドラ表示・本場）から答える。初級＝翻数あて、中級＝点数4択、上級＝符と翻を選んで申告（符は20/25/30/40/50/60/70から選択）。10問1000点、解説で役・翻・符の内訳。既存の点数計算を流用。<br>
・<b>危険牌あて</b>：CPUリーチの河と自分の手牌を提示し、一番安全な牌を選ぶ。判定は現物＞字牌（見え枚数）＞筋＞壁＞無筋の危険度順位で、解説に理由を表示。初級は現物入り、中級は筋・壁、上級は字牌の見え枚数や宣言牌まわりまで見る問題。10問1000点。<br>
・<b>役あて</b>：和了形に成立する役を候補チップから全部選ぶ。候補12個、完全一致100点・1つ違い50点。難易度でローカル役の混入率が上がる。解説は役一覧＋翻数で、役図鑑へ飛べる。<br>
・<b>隠しメニュー</b>：タイトルでコマンド（案：↑↑↓↓←→←→BA）入力で開く。中身はサウンドテスト、役図鑑（通常＋ローカル56＋自作）、CPU観戦（速度切替・手牌公開切替）、統計、デバッグ表示ON/OFF、クレジット。対局を有利にするチートは入れない案。<br>
・最高記録は練習×難易度ごとに保存し、1人モード一覧に表示する。<br>
<br>
<b>候補（今回はモック外）</b><br>
受け入れ枚数あて／何切るタイムアタック（60秒で何問）／鳴き判断（ポン・チーする？しない？）／清一色特訓（待ち牌あての上位版）<br>
<br>
<b>確認したい点</b><br>
1. 新練習はこの3つ（点数申告・危険牌あて・役あて）でよいか。候補から入れ替えたいものはあるか<br>
2. 点数申告の上級は「符＋翻を選ぶ」形でよいか（数字キー入力にするか）<br>
3. 隠しコマンドは↑↑↓↓←→←→BAでよいか。別のコマンドやタップ式がよいか<br>
4. 隠しメニューの中身はこの6つでよいか。足したい・要らないものはあるか<br>
5. 一度開いた後、タイトルに入口を出すか（毎回コマンド必須にするか）
</div>
</div></body></html>"""

with open("solo-mock-v1.html", "w") as f:
    f.write(html)
print("ok", len(html))
