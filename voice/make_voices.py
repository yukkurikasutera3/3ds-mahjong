#!/usr/bin/env python3
"""役読み上げボイス生成: Open JTalk + Mei (pyopenjtalk) で6ボイス分を生成し、
MP3 32kbps モノラル 22050Hz にエンコードして
app-3ds/romfs/voice.bin にパックする。あわせて
app-3ds/source/voice_clips.h と voice-preview/ の試聴サンプルを出す。

実行: /tmp/voicevenv/bin/python voice/make_voices.py
(voicevenv は pyopenjtalk + numpy 入り。ffmpeg が PATH に必要)

注意: pyopenjtalk.tts の出力は -1..1 ではなく16bit相当の振幅
(ピーク約±3万)。増幅せずピーク-3dBFSに正規化する。

voice.bin フォーマット:
  header 16byte: magic "MJVC", u32le voices, u32le clips, u32le rate
  index: voices*clips 個の {u32le offset, u32le length}
         (offset はファイル先頭から。順序は voice-major)
  以降 MP3 データ連結。clip 順は readings.tsv の行順
  (コメント・空行除く)。
"""
import io
import math
import os
import struct
import subprocess
import sys
import wave

import numpy as np
import pyopenjtalk

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
READINGS = os.path.join(ROOT, "voice", "readings.tsv")
OUT_BIN = os.path.join(ROOT, "app-3ds", "romfs", "voice.bin")
OUT_H = os.path.join(ROOT, "app-3ds", "source", "voice_clips.h")
PREVIEW_DIR = os.path.join(ROOT, "voice-preview")

RATE = 22050
PEAK_DB = -3.0

# (ファイル名用スラッグ, 表示名, half_tone, speed)
VOICES = [
    ("default",   "デフォルト", 5,  1.05),
    ("futsuu",    "ふつう",     0,  1.0),
    ("amai",      "あまい",     8,  1.1),
    ("ochitsuki", "おちつき",   2,  0.9),
    ("hikui",     "ひくい",     -5, 0.95),
    ("hayakuchi", "はやくち",   5,  1.35),
]

PREVIEW_TEXT = "リーチ、ピンフ、タンヤオ、イーペーコー、ドラ。マンガン。"


def synth(text, half_tone, speed):
    """TTS してピーク-3dBFS正規化した int16 PCM とサンプルレートを返す。"""
    x, sr = pyopenjtalk.tts(text, speed=speed, half_tone=half_tone)
    x = np.asarray(x, dtype=np.float64)  # 16bit相当の振幅
    peak = np.max(np.abs(x))
    if peak <= 0:
        raise ValueError(f"無音: {text!r}")
    target = 32767 * (10 ** (PEAK_DB / 20))
    y = x * (target / peak)
    n = int(sr * 0.005)  # クリック防止の5msフェード
    if len(y) > 2 * n:
        y[:n] *= np.linspace(0, 1, n)
        y[-n:] *= np.linspace(1, 0, n)
    pcm = np.clip(np.round(y), -32768, 32767).astype("<i2")
    clipped = int(np.sum(np.abs(pcm.astype(np.int32)) >= 32767))
    assert clipped == 0, f"クリップ発生: {text!r} {clipped}件"
    return pcm, sr


def trim_silence(pcm, sr, thresh_ratio=0.01, pad_sec=0.03):
    """前後の無音を切り詰める (pad だけ残す)。"""
    peak = np.max(np.abs(pcm.astype(np.int32)))
    idx = np.flatnonzero(np.abs(pcm.astype(np.int32)) > peak * thresh_ratio)
    if len(idx) == 0:
        return pcm
    pad = int(sr * pad_sec)
    lo = max(0, idx[0] - pad)
    hi = min(len(pcm), idx[-1] + 1 + pad)
    return pcm[lo:hi]


def wav_bytes(pcm, sr):
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(sr)
        w.writeframes(pcm.tobytes())
    return buf.getvalue()


def encode_mp3(pcm, sr):
    """ffmpeg で MP3 32kbps モノラル 22050Hz にする。"""
    cmd = ["ffmpeg", "-v", "error", "-f", "wav", "-i", "pipe:0",
           "-ac", "1", "-ar", str(RATE), "-codec:a", "libmp3lame",
           "-b:a", "32k", "-f", "mp3", "pipe:1"]
    r = subprocess.run(cmd, input=wav_bytes(pcm, sr),
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if r.returncode != 0 or not r.stdout:
        raise RuntimeError(f"ffmpeg失敗: {r.stderr.decode(errors='replace')}")
    return r.stdout


def load_readings():
    clips = []
    with open(READINGS, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if not line.strip() or line.startswith("#"):
                continue
            name, reading = line.split("\t")
            clips.append((name, reading))
    names = [n for n, _ in clips]
    assert len(names) == len(set(names)), "readings.tsv に役名の重複あり"
    return clips


def main():
    clips = load_readings()
    print(f"clips={len(clips)} voices={len(VOICES)}")

    # voice-major で全クリップ生成
    mp3s = []          # [voice][clip] -> bytes
    durations = []     # [voice] -> 総秒数 (PCM基準)
    for vi, (slug, label, half_tone, speed) in enumerate(VOICES):
        row = []
        total = 0.0
        for name, reading in clips:
            pcm, sr = synth(reading, half_tone, speed)
            pcm = trim_silence(pcm, sr)
            total += len(pcm) / sr
            row.append(encode_mp3(pcm, sr))
        mp3s.append(row)
        durations.append(total)
        print(f"voice{vi} {label} ({slug}): half_tone={half_tone:+d} "
              f"speed={speed} 総時間={total:.1f}s "
              f"MP3合計={sum(len(b) for b in row)}byte")

    # VOICEVOXボイス (生成済みMP3を取り込む。147件+数詞40件)
    extra_slugs = ["zundamon", "metan", "tsumugi"]
    for slug in extra_slugs:
        d = os.path.join(ROOT, "voice", "voicevox_clips", slug)
        row = []
        for ci in range(len(clips)):
            if 147 <= ci < 187:
                # 「○枚」クリップは num01..num40 として生成済み
                path = os.path.join(d, f"num{ci - 146:02d}.mp3")
            else:
                path = os.path.join(d, f"{ci:03d}.mp3")
            with open(path, "rb") as f:
                row.append(f.read())
        mp3s.append(row)
        print(f"voicevox {slug}: {len(row)} clips "
              f"MP3合計={sum(len(b) for b in row)}byte")

    # COEIROINKボイス (つくよみちゃんれいせいのみ、全231件生成済み)
    for slug in ["tsukuyomi"]:
        d = os.path.join(ROOT, "voice", "coeiroink_clips", slug)
        row = []
        for ci in range(len(clips)):
            with open(os.path.join(d, f"{ci:03d}.mp3"), "rb") as f:
                row.append(f.read())
        mp3s.append(row)
        print(f"coeiroink {slug}: {len(row)} clips "
              f"MP3合計={sum(len(b) for b in row)}byte")

    # パック
    n_voices, n_clips = len(mp3s), len(clips)
    header = b"MJVC" + struct.pack("<III", n_voices, n_clips, RATE)
    index_size = n_voices * n_clips * 8
    offset = len(header) + index_size
    index = bytearray()
    body = bytearray()
    for vi in range(n_voices):
        for ci in range(n_clips):
            data = mp3s[vi][ci]
            index += struct.pack("<II", offset, len(data))
            body += data
            offset += len(data)
    os.makedirs(os.path.dirname(OUT_BIN), exist_ok=True)
    with open(OUT_BIN, "wb") as f:
        f.write(header + index + body)
    print(f"{OUT_BIN}: {offset} byte "
          f"(header16 + index{index_size} + mp3{len(body)})")

    # voice_clips.h
    lines = [
        "/* voice/make_voices.py が生成。手で編集しないこと。",
        " * clip 順は voice/readings.tsv の行順で、voice.bin の",
        " * index (voice-major) の clip 番号と一致する。 */",
        "#pragma once",
        "",
        f"#define VOICE_COUNT {n_voices}",
        f"#define VOICE_CLIP_COUNT {n_clips}",
        "",
        "static const char *const g_voice_clip_names[VOICE_CLIP_COUNT] = {",
    ]
    for name, _ in clips:
        esc = name.replace("\\", "\\\\").replace('"', '\\"')
        lines.append(f'    "{esc}",')
    lines.append("};")
    lines.append("")
    with open(OUT_H, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))
    print(f"{OUT_H}: {n_clips} names")

    # 試聴サンプル
    os.makedirs(PREVIEW_DIR, exist_ok=True)
    for vi, (slug, label, half_tone, speed) in enumerate(VOICES):
        pcm, sr = synth(PREVIEW_TEXT, half_tone, speed)
        path = os.path.join(PREVIEW_DIR, f"voice{vi}_{slug}.wav")
        with open(path, "wb") as f:
            f.write(wav_bytes(pcm, sr))
        peak = int(np.max(np.abs(pcm.astype(np.int32))))
        print(f"{os.path.basename(path)}: {len(pcm)/sr:.2f}s sr={sr} "
              f"peak={20*math.log10(peak/32768):.1f}dBFS")


if __name__ == "__main__":
    sys.exit(main())
