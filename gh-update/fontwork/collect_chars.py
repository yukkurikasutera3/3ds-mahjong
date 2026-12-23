#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""app-3ds/source/ の全ソースから使用文字を収集し、かな・記号・麻雀漢字を
加えた文字セット (chars.txt) を生成する。"""
import glob, sys

chars = set()

# 1) ソース中の全文字 (文字列リテラルもコメントも含め、使われている字は全部拾う)
for path in glob.glob('/home/hatch/workspace/mahjong-3ds/app-3ds/source/*') + glob.glob('/home/hatch/workspace/mahjong-3ds/core/*'):
    with open(path, encoding='utf-8') as f:
        for ch in f.read():
            if ch not in '\r\n\t':
                chars.add(ch)

# 2) ひらがな・カタカナ全般 + CJK 記号
for lo, hi in [(0x3040, 0x309F),   # ひらがな
               (0x30A0, 0x30FF)]:  # カタカナ
    # 記号類は全範囲を入れるとグリフ数が約1000を超えてbcfntが
    # 2シート化し容量が倍増するため、使う記号だけに絞る (v1.14)。
    # 半角カタカナ (FF61-FF9F) もUIで使わないため収録しない。
    for cp in range(lo, hi + 1):
        chars.add(chr(cp))

for ch in "、。々「」『』【】〜！（）：；？［］｛｝＝＞＜＋－／％＠":
    chars.add(ch)

# 3) 半角 ASCII 印字可能文字
for cp in range(0x20, 0x7F):
    chars.add(chr(cp))

# 4) 麻雀用語の漢字 (役名一式・牌字・対局まわり)
mahjong_kanji = (
    # 牌字・色
    "萬筒索東南西北白發発中一二三四五六七八九"
    # 役名
    "平和断公九摸自清門前対子七刻三暗四暗混全帯純一気通貫小大"
    "嶺上海底摸月河撈魚槍槓流満貫国士無双喜元字緑老蓮宝天人"
    "立直両面辺嵌単騎双碰役牌翻符跳倍数満貫役満数"
    # 対局まわり
    "局本場供託点和了流親子高安捨牌手河山残表示確認更"
    "新最選始終了戻再戦勝敗引分同聴牌向聴向落振聴赤裏表"
    "鳴鳴泣切上張込先行後攻守攻防速遅強弱差合計回半荘風"
    # その他 UI で使いそうな漢字
    "画音設定保存読込完了失敗成功待機中通信接続切断送信受信"
    "年月日時分秒回目個枚本名様円万億兆京垓秭穰溝澗正載極"
)
for ch in mahjong_kanji:
    chars.add(ch)

# versions.json の note/reason は画面表示されるので収録する (v1.18)
import json, os
_vp = '/home/hatch/workspace/mahjong-3ds/gh-update/versions.json'
if os.path.exists(_vp):
    for _e in json.load(open(_vp, encoding='utf-8'))['versions']:
        for ch in _e.get('note','') + _e.get('reason',''):
            chars.add(ch)

chars.discard('\u3000')  # 全角スペースは使わない(半角スペースは必須: 除外すると ? に化ける)
out = ''.join(sorted(chars))
with open('/home/hatch/workspace/mahjong-3ds/gh-update/fontwork/chars.txt', 'w', encoding='utf-8') as f:
    f.write(out)
jp = [c for c in chars if ord(c) > 0x7E]
print(f"total={len(chars)} non-ascii={len(jp)}")
print('sample:', ''.join(sorted(jp))[:120])
