#!/usr/bin/env python3
# 対局の長さ・CPU降り・ドラ増殖・祝儀 モック生成
def t(code, w=42, style=""):
    return f'<img class="tileimg" src="../app-3ds/gfx/{code}.png" style="width:{w}px;{style}">'
def row(codes, w=42, gap=2, style=""):
    return f'<div style="display:flex;gap:{gap}px;justify-content:center;{style}">' + "".join(t(c, w) for c in codes) + "</div>"

# 場面2: 東3局・ドラ表示3枚・自分リーチ、CPUは現物で降りている河
cpu_river = "s1 s9 s2 s8 s1 s9 s3".split()          # 序盤は普通に切る
cpu_safe  = "s4 s6 s5".split()                     # リーチ後は現物（自分の河にある牌）
my_river  = "s9 s1 s4 s6 s5 s2 s8 s3".split()      # s5 がリーチ宣言牌のつもり
hand = "s2 s3 s4 s3 s4 s5 s6 s7 s8 s5 s5 s6 s6".split()

# 場面3: 結果（祝儀内訳）
win_hand = "s2 s3 s4 s3 s4 s5 s6 s7 s8 s6 s7 s8 s5".split()

html = f"""<!DOCTYPE html><html lang="ja"><head><meta charset="utf-8">
<title>3DS麻雀 対局の長さ・降り・ドラ増殖・祝儀 モック v1</title>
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
</style></head><body><div class="wrap">

<div class="label"><b>1. ルール設定（新ページ）</b>　対局の長さ／ドラ増殖／祝儀　上画面＝説明、下画面＝3行</div>
<div class="screen top">
  <div class="head" style="position:absolute;top:26px;left:0;right:0;text-align:center;font-size:44px">ルール設定</div>
  <div style="position:absolute;top:96px;left:0;right:0;text-align:center;font-size:21px">
    <span class="pill">標準</span> <span class="pill">硬派</span> <span class="pill on">インフレ</span> <span class="pill">カスタム</span>
  </div>
  <div class="plate" style="left:90px;right:90px;top:160px;padding:26px 34px;font-size:24px;line-height:1.75">
    <span class="head" style="font-size:30px">対局の長さ</span><br>
    東風は東1局から東4局まで。半荘は南4局まで進みます。<br>
    <span style="color:#e8c87a">エンドレス</span>は終わりがなく、点数がマイナスになっても続きます。いつでも対局を終えられます。
  </div>
  <div class="sub" style="position:absolute;bottom:34px;left:0;right:0;text-align:center;font-size:20px">索子 ／ 鳴きあり ／ ドラ1枚 ／ 赤ドラ4枚 ／ 青天井 ／ 東風 ／ ドラ増殖 ／ 祝儀あり</div>
</div>
<div class="screen bottom" style="margin-top:14px">
  <div class="plate sel" style="left:36px;right:36px;top:28px;padding:14px 26px;font-size:26px">
    対局の長さ
    <span style="float:right"><span class="pill">1局</span> <span class="pill on">東風</span> <span class="pill">半荘</span> <span class="pill">エンドレス</span></span>
  </div>
  <div class="plate" style="left:36px;right:36px;top:128px;padding:14px 26px;font-size:26px">
    ドラ増殖
    <span style="float:right"><span class="pill">OFF</span> <span class="pill on">ON</span></span>
    <div class="sub" style="font-size:19px;margin-top:6px">局が進むごとに、開始時のドラ表示が1枚増えます（最大4枚）</div>
  </div>
  <div class="plate" style="left:36px;right:36px;top:248px;padding:14px 26px;font-size:26px">
    祝儀
    <span style="float:right"><span class="pill">OFF</span> <span class="pill on">ON</span></span>
    <div class="sub" style="font-size:19px;margin-top:6px">一発・裏ドラ・赤ドラでチップ、1枚2,000点で精算</div>
  </div>
  <div style="position:absolute;bottom:26px;left:0;right:0;text-align:center;font-size:22px">
    <span class="pill">◀</span>&nbsp;&nbsp;<span class="btn">対局開始</span>&nbsp;&nbsp;<span class="pill">▶</span>
    <span class="sub" style="font-size:18px">&nbsp; 3 / 4</span>
  </div>
</div>

<div class="label"><b>2. 対局中（東3局・ドラ増殖）</b>　ドラ表示3枚／自分リーチ後、CPUは現物を切って降りる</div>
<div class="screen top">
  <div style="position:absolute;top:20px;left:34px;font-size:21px" class="sub">CPU　18,400点</div>
  <div style="position:absolute;top:16px;right:34px;display:flex;align-items:center;gap:10px;font-size:20px">
    <span class="sub">ドラ表示</span>{t("s2",34)}{t("s6",34)}{t("s8",34)}
  </div>
  {row(["back"]*13, 34, 2, "position:absolute;top:58px;left:0;right:0;filter:brightness(.5) saturate(.7)")}
  <div style="position:absolute;top:122px;left:0;right:0;text-align:center" class="sub">CPUの河（リーチ後は現物だけを切っている）</div>
  <div style="position:absolute;top:152px;left:0;right:0;display:flex;gap:3px;justify-content:center">
    {"".join(t(c,40) for c in cpu_river)}
    <span style="width:16px"></span>
    {"".join(t(c,40,"outline:3px solid #7fb069;outline-offset:-1px") for c in cpu_safe)}
  </div>
  <div class="plate" style="left:300px;right:300px;top:232px;padding:12px 0;text-align:center">
    <div class="head" style="font-size:34px">東3局</div>
    <div class="sub" style="font-size:19px">1本場　供託1,000</div>
  </div>
  <div style="position:absolute;top:356px;left:0;right:0;display:flex;gap:3px;justify-content:center">
    {"".join(t(c,40) for c in my_river)}
  </div>
  <div style="position:absolute;bottom:20px;left:34px;font-size:21px">あなた　31,600点　<span class="pill red">リーチ</span></div>
  <div style="position:absolute;bottom:16px;right:34px;display:flex;align-items:center;gap:8px;font-size:20px">
    <span class="chip">祝</span> ×3
  </div>
</div>
<div class="screen bottom" style="margin-top:14px">
  <div class="sub" style="position:absolute;top:30px;left:0;right:0;text-align:center;font-size:21px">待ち　2索・5索・8索　（フリテンではありません）</div>
  {row(hand, 40, 2, "position:absolute;bottom:56px;left:0;right:0")}
  <div class="sub" style="position:absolute;bottom:18px;left:0;right:0;text-align:center;font-size:18px">自動ツモ切り中　／　エンドレス時はここに「対局を終える」</div>
</div>

<div class="label"><b>3. 結果画面（祝儀の内訳）</b>　点数に合算して表示</div>
<div class="screen top">
  <div class="head" style="position:absolute;top:24px;left:0;right:0;text-align:center;font-size:46px">ロン</div>
  {row(win_hand + ["s5"], 38, 2, "position:absolute;top:96px;left:0;right:0")}
  <div class="plate" style="left:110px;right:110px;top:176px;padding:20px 32px;font-size:24px;line-height:1.8">
    リーチ　1翻<br>一発　1翻<br>清一色　6翻<br>ドラ2　2翻<br>裏ドラ1　1翻<br>
    <span style="color:#e8c87a">合計 11翻 40符　三倍満</span>
  </div>
</div>
<div class="screen bottom" style="margin-top:14px">
  <div class="plate" style="left:44px;right:44px;top:36px;padding:20px 28px;font-size:24px;line-height:1.85">
    24,000点　＋　本場300点<br>
    <span class="chip" style="width:30px;height:30px;font-size:15px">祝</span>
    祝儀　一発1枚・裏ドラ1枚・赤ドラ1枚　＝　3枚 × 2,000点<br>
    <span style="color:#e8c87a;font-size:30px">合計 30,300点</span>
  </div>
  <div style="position:absolute;top:300px;left:0;right:0;text-align:center;font-size:23px;line-height:1.8">
    あなた　31,600 → <span style="color:#e8c87a">61,900</span><br>
    CPU　18,400 → <span style="color:#c73e2e">−11,900</span>（飛び）
  </div>
  <div style="position:absolute;bottom:28px;left:0;right:0;text-align:center">
    <span class="btn">終局へ</span>
  </div>
</div>

<div class="label"><b>4. 終局画面</b>　東風・半荘の終わり／エンドレスはこの画面をいつでも出せる</div>
<div class="screen top">
  <div class="head" style="position:absolute;top:36px;left:0;right:0;text-align:center;font-size:52px">終局</div>
  <div class="sub" style="position:absolute;top:112px;left:0;right:0;text-align:center;font-size:22px">東風戦　東3局でCPUが飛びました</div>
  <div class="plate sel" style="left:150px;right:150px;top:168px;padding:22px 34px;font-size:28px">
    1位　あなた<span style="float:right;color:#e8c87a">61,900点</span>
  </div>
  <div class="plate" style="left:150px;right:150px;top:268px;padding:22px 34px;font-size:28px">
    2位　CPU<span style="float:right">−11,900点</span>
  </div>
  <div class="sub" style="position:absolute;bottom:44px;left:0;right:0;text-align:center;font-size:20px">和了 5回 ／ 放銃 2回 ／ 最高打点 三倍満 ／ 祝儀 通算9枚</div>
</div>
<div class="screen bottom" style="margin-top:14px">
  <div class="plate" style="left:44px;right:44px;top:36px;padding:18px 30px;font-size:22px;line-height:1.85">
    <span class="head" style="font-size:28px">エンドレスの場合</span><br>
    飛んでも終わらず、点数はマイナスのまま続きます。<br>
    局表示は東1局→…→北4局のあと、また東1局に戻ります。<br>
    下画面の「対局を終える」でいつでもこの終局画面へ。
  </div>
  <div style="position:absolute;bottom:36px;left:0;right:0;text-align:center">
    <span class="btn">もう一戦</span>&nbsp;&nbsp;<span class="btn">モード選択へ</span>
  </div>
</div>

<div class="notes">
<b>仕様案</b><br>
・<b>対局の長さ</b>：1局／東風（東1〜東4）／半荘（南4まで）／エンドレス。親の交替と連荘は現行のまま。東風・半荘はどちらかが飛んだら終局、オーラスはあがりやめ・聴牌やめあり。エンドレスは飛びでも継続（箱下）、局は北4の次に東1へ戻り、「対局を終える」でいつでも終局画面へ。初期値は東風、プリセットは標準＝東風／硬派＝半荘／インフレ＝東風。<br>
・<b>CPUの降り判断</b>：設定項目にはせず挙動改善として常時入れる。相手リーチ時に、自分の手が遠い（2シャンテン以上）か安い場合は現物→筋→壁の順に安全牌を切る。聴牌・高打点のときは押す。オープンリーチ相手は役満払いがあるので現物のみで強く降りる。リーチしていない通常時は今までどおり攻める。<br>
・<b>ドラ増殖</b>：ONで、局が進むごとに開始時のドラ表示が1枚増える（東1＝1枚、東2＝2枚…最大4枚、カンドラで最大5組）。ドラ表示の設定（なし／1枚／2枚）が土台になり、そこから増える。エンドレスでも上限4枚で止まる。インフレプリセットでON。<br>
・<b>祝儀</b>：ONで、一発・裏ドラ・赤ドラ各1枚、役満は10枚のチップが付き、1枚2,000点で点数に合算して精算する（別建てにしない）。結果画面に内訳、対局中は所持枚数を表示。青天井と併用可（チップ分はそのまま加算）。インフレプリセットでON。<br>
<br>
<b>確認したい点</b><br>
1. 祝儀は1枚2,000点合算でよいか（別建てチップ制にするか、金額を変えるか）<br>
2. 祝儀の対象は一発・裏・赤・役満でよいか（本場祝儀も入れるか）<br>
3. ドラ増殖の上限4枚・増え方（1局ごとに+1）でよいか<br>
4. エンドレスの局表示（北4の次は東1に戻る）でよいか<br>
5. CPU降りは常時ONの挙動でよいか（設定で切れるようにするか）
</div>
</div></body></html>"""

with open("length-mock-v1.html", "w") as f:
    f.write(html)
print("ok", len(html))
