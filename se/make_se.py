#!/usr/bin/env python3
"""OpenTracks の麻雀SE素材を 3DS 用に変換する。

素材MP3そのものはライセンス上再配布できないため、このリポジトリには
入れない。OpenTracks (https://opentracks.com) でアカウント登録なしに
ダウンロードできる素材を手元に置き、そのフォルダを引数で渡す:

    python3 se/make_se.py <素材MP3のあるフォルダ>

期待するファイル名:
    dahai1.mp3        打牌 Track1 (牌同士が当たる音)
    dahai2.mp3        打牌 Track2 (強い打牌)
    dahai3_open.mp3   打牌 Track3 (手牌オープン)
    tenbo1_riichi.mp3 点棒 Track1 (点棒一本)
    tenbo3_pay.mp3    点棒 Track3 (点棒複数)
    senpai1.mp3       洗牌 Track1
    taiko1.mp3        呑太鼓 Track1
    hyoshigi.mp3      拍子木の音
    quiz_correct.mp3  OtoLogic「クイズ ピンポン05-2(速 長)」(CC BY 4.0)
    quiz_close.mp3    OtoLogic「クイズ ピンポン05-3(速 シングル)」(CC BY 4.0)
    quiz_wrong.mp3    OtoLogic「クイズ ブザー05-4(マルチ)」(CC BY 4.0)

判定音は OtoLogic (https://otologic.jp/free/se/quiz01.html) の素材で、
CC BY 4.0 (クレジット表記で無料・商用可・改変可)。クレジットは
README/SPEC とゲーム内クレジットに明記する。

出力は app-3ds/romfs/se_*.bin (PCM16ステレオ22050Hzを簡易XORしたもの。
素材をそのまま取り出せないようにするための変換で、.gitignore 対象)。
前後の無音を詰め、ピークを揃え、末尾に短いフェードを付ける。
効果音: 稿屋 隆・MATSU / OpenTracks (旧DOVA-SYNDROME)
"""
import array
import math
import os
import subprocess
import sys

RATE = 22050
XOR_KEY = 0xA5
# (素材ファイル, 出力名, 最大秒数, 目標ピーク, 末尾フェード秒)
ITEMS = [
    ("dahai1.mp3", "se_dahai.bin", 1.0, 0.89, 0.03),
    ("dahai2.mp3", "se_dahai_strong.bin", 1.0, 0.95, 0.03),
    ("dahai3_open.mp3", "se_open.bin", 1.5, 0.89, 0.03),
    ("tenbo1_riichi.mp3", "se_riichi.bin", 1.0, 0.80, 0.03),
    ("tenbo3_pay.mp3", "se_pay.bin", 1.5, 0.85, 0.03),
    # 洗牌は局開始のたびに鳴るので短く切る (本人指摘 2026-12-25)。
    # 途中で切る分、末尾フェードを長めにして唐突に止めない
    ("senpai1.mp3", "se_wash.bin", 1.4, 0.80, 0.18),
    ("taiko1.mp3", "se_taiko.bin", 2.5, 0.95, 0.03),
    ("hyoshigi.mp3", "se_hyoshigi.bin", 1.5, 0.85, 0.03),
    # 1人練習の判定音 (OtoLogic CC BY 4.0)。正解=ピンポン連打、
    # 惜しい=ピンポン1回 (シングル)、不正解=ブッ・ブー (マルチ)。
    # 余韻が長いので短めに切って末尾フェードで馴染ませる
    ("quiz_correct.mp3", "se_quiz_correct.bin", 1.7, 0.85, 0.12),
    ("quiz_close.mp3", "se_quiz_close.bin", 1.2, 0.85, 0.12),
    ("quiz_wrong.mp3", "se_quiz_wrong.bin", 0.9, 0.85, 0.05),
]


def decode(path):
    raw = subprocess.check_output(
        ["ffmpeg", "-v", "error", "-i", path,
         "-f", "s16le", "-ac", "2", "-ar", str(RATE), "-"])
    a = array.array("h")
    a.frombytes(raw[: len(raw) - (len(raw) % 4)])
    return a


def trim(a, max_sec):
    """ステレオのまま前後の無音 (-40dB未満) を詰める。"""
    frames = len(a) // 2
    thr = 32768 * 0.01
    first = last = None
    for i in range(frames):
        if abs(a[2 * i]) > thr or abs(a[2 * i + 1]) > thr:
            if first is None:
                first = i
            last = i
    if first is None:
        return a
    # 頭は10ms残し、尻は120ms残す (余韻を切らない)
    start = max(0, first - RATE // 100)
    end = min(frames, last + RATE * 12 // 100)
    end = min(end, start + int(max_sec * RATE))
    return a[2 * start:2 * end]


def normalize_and_fade(a, target_peak, fade_sec=0.03):
    peak = max((abs(x) for x in a), default=0) / 32768.0
    if peak <= 0:
        return a
    gain = target_peak / peak
    # 持ち上げ過ぎない (ノイズ床対策)。下げる分は制限しない
    gain = min(gain, 2.5)
    frames = len(a) // 2
    fade = min(frames, int(RATE * fade_sec))
    out = array.array("h", bytes(len(a) * 2))
    for i in range(frames):
        g = gain
        if fade and i >= frames - fade:
            g *= (frames - i) / fade
        for ch in range(2):
            v = int(a[2 * i + ch] * g)
            out[2 * i + ch] = max(-32768, min(32767, v))
    return out


def main():
    if len(sys.argv) != 2:
        print(__doc__)
        return 2
    src_dir = sys.argv[1]
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    romfs = os.path.join(root, "app-3ds", "romfs")
    os.makedirs(romfs, exist_ok=True)
    missing = []
    for src, dst, max_sec, peak, fade_sec in ITEMS:
        path = os.path.join(src_dir, src)
        if not os.path.exists(path):
            missing.append(src)
            print(f"missing: {src}")
            continue
        a = normalize_and_fade(trim(decode(path), max_sec), peak, fade_sec)
        data = bytes(b ^ XOR_KEY for b in a.tobytes())
        with open(os.path.join(romfs, dst), "wb") as f:
            f.write(data)
        print(f"{src} -> romfs/{dst} {len(data)} bytes "
              f"({len(a) // 2 / RATE:.2f}s)")
    if missing:
        print("不足分は無音になります:", ", ".join(missing))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
