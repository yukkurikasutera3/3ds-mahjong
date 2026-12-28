#!/usr/bin/env python3
"""COEIROINK でつくよみちゃんの役読み上げボイスを生成する。

前提: COEIROINK ENGINE (Linux CPU) が 127.0.0.1:50032 で起動中、
speaker_info に tsukuyomichan (れいせいのみ使う) の
モデルが入っていること。
出力:
  voice/coeiroink_clips/{tsukuyomi,tsukuyomi_genki,
                         tsukuyomi_oshitoyaka}/000.mp3 ... (231件)
  voice-preview/voice9_tsukuyomi.wav 他
形式: MP3 32kbps モノラル 22050Hz、ピーク-3dBFS正規化、クリップ0、
前後無音30ms残し、両端5msフェード。既存ファイルはスキップ (再開可)。

規約 (2026-12-28 公式ページで確認):
  COEIROINK つくよみちゃんは個人・法人とも商用利用可。
  クレジット表記必須: 「COEIROINK:つくよみちゃん」
  (https://coeiroink.com/character/audio-character/tsukuyomi-chan)
  あわせてつくよみちゃんキャラクターライセンスの説明・クレジット
  (フリー素材キャラクターつくよみちゃん © Rei Yumesaki) を
  README とゲーム内クレジットに明記する。
"""
import io
import json
import math
import os
import subprocess
import sys
import urllib.request
import wave
from concurrent.futures import ThreadPoolExecutor

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
READINGS = os.path.join(ROOT, "voice", "readings.tsv")
CLIPS_DIR = os.path.join(ROOT, "voice", "coeiroink_clips")
PREVIEW_DIR = os.path.join(ROOT, "voice-preview")
BASE = os.environ.get("COEIROINK_BASE", "http://127.0.0.1:50032")
UUID = "3c37646f-3881-5374-2a83-149267990abc"

RATE = 22050
PEAK_DB = -3.0
PREVIEW_TEXT = "リーチ、ピンフ、タンヤオ、イーペーコー、ドラ。マンガン。"

# (スラッグ, スタイル名, styleId, 試聴ファイル名)
VOICES = [
    ("tsukuyomi", "れいせい", 0, "voice9_tsukuyomi.wav"),
]


def synth_raw(text, style_id):
    body = json.dumps({
        "speakerUuid": UUID, "styleId": style_id, "text": text,
        "speedScale": 1.0, "volumeScale": 1.0, "pitchScale": 0.0,
        "intonationScale": 1.0, "prePhonemeLength": 0.1,
        "postPhonemeLength": 0.1, "outputSamplingRate": 44100,
    }).encode()
    last = None
    for _ in range(3):
        try:
            req = urllib.request.Request(
                BASE + "/v1/synthesis", data=body,
                headers={"Content-Type": "application/json"})
            with urllib.request.urlopen(req, timeout=300) as r:
                wav = r.read()
            break
        except Exception as e:  # noqa: BLE001
            last = e
    else:
        raise RuntimeError(f"synthesis failed: {text!r}: {last}")
    with wave.open(io.BytesIO(wav), "rb") as w:
        sr = w.getframerate()
        n = w.getnframes()
        ch = w.getnchannels()
        sw = w.getsampwidth()
        raw = w.readframes(n)
    if sw != 2:
        raise RuntimeError(f"unexpected sample width {sw}")
    x = np.frombuffer(raw, dtype="<i2").astype(np.float64) / 32768.0
    if ch > 1:
        x = x.reshape(-1, ch).mean(axis=1)
    return x, sr


def trim_silence(x, sr, thresh_ratio=0.01, pad_sec=0.03):
    peak = np.max(np.abs(x))
    idx = np.flatnonzero(np.abs(x) > peak * thresh_ratio)
    if len(idx) == 0:
        raise ValueError("無音")
    pad = int(round(sr * pad_sec))
    lo = max(0, idx[0] - pad)
    hi = min(len(x), idx[-1] + 1 + pad)
    y = x[lo:hi]
    pre = idx[0] - lo
    post = hi - (idx[-1] + 1)
    if pre < pad:
        y = np.concatenate([np.zeros(pad - pre), y])
    if post < pad:
        y = np.concatenate([y, np.zeros(pad - post)])
    return y


def normalize_fade(x, sr):
    peak = np.max(np.abs(x))
    if peak <= 0:
        raise ValueError("無音")
    target = 10 ** (PEAK_DB / 20)
    y = x * (target / peak)
    n = int(round(sr * 0.005))
    if len(y) > 2 * n:
        y[:n] *= np.linspace(0, 1, n)
        y[-n:] *= np.linspace(1, 0, n)
    pcm = np.clip(np.round(y * 32767), -32768, 32767).astype("<i2")
    clipped = int(np.sum(np.abs(pcm.astype(np.int32)) >= 32767))
    assert clipped == 0, f"クリップ発生 {clipped}件"
    return pcm


def wav_bytes(pcm, sr):
    buf = io.BytesIO()
    with wave.open(buf, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(sr)
        w.writeframes(pcm.tobytes())
    return buf.getvalue()


def encode_mp3(pcm, sr):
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
    return clips


def make_one(job):
    slug, style_id, idx, reading = job
    path = os.path.join(CLIPS_DIR, slug, f"{idx:03d}.mp3")
    if os.path.exists(path) and os.path.getsize(path) > 0:
        return slug, idx, "skip"
    x, sr = synth_raw(reading, style_id)
    x = trim_silence(x, sr)
    pcm = normalize_fade(x, sr)
    data = encode_mp3(pcm, sr)
    tmp = path + ".tmp"
    with open(tmp, "wb") as f:
        f.write(data)
    os.replace(tmp, path)
    return slug, idx, f"{len(data)}byte {len(pcm) / sr:.2f}s"


def main():
    clips = load_readings()
    print(f"clips={len(clips)} voices={len(VOICES)} base={BASE}",
          flush=True)
    jobs = []
    for slug, _style, style_id, _prev in VOICES:
        os.makedirs(os.path.join(CLIPS_DIR, slug), exist_ok=True)
        for i, (_name, reading) in enumerate(clips):
            jobs.append((slug, style_id, i, reading))
    done = 0
    failures = []
    with ThreadPoolExecutor(max_workers=1) as ex:
        for slug, idx, info in ex.map(_safe, jobs):
            done += 1
            if info.startswith("ERR"):
                failures.append(f"{slug}/{idx:03d}: {info}")
            if done % 20 == 0 or done == len(jobs):
                print(f"{done}/{len(jobs)} {slug}/{idx:03d} {info}",
                      flush=True)
    # 試聴 wav
    os.makedirs(PREVIEW_DIR, exist_ok=True)
    for slug, style, style_id, preview_name in VOICES:
        path = os.path.join(PREVIEW_DIR, preview_name)
        if os.path.exists(path):
            continue
        x, sr = synth_raw(PREVIEW_TEXT, style_id)
        pcm = normalize_fade(x, sr)
        with open(path, "wb") as f:
            f.write(wav_bytes(pcm, sr))
        peak = int(np.max(np.abs(pcm.astype(np.int32))))
        print(f"{preview_name} ({style}): {len(pcm) / sr:.2f}s "
              f"peak={20 * math.log10(peak / 32768):.2f}dBFS",
              flush=True)
    if failures:
        print("FAILURES:")
        for f_ in failures:
            print(" ", f_)
        return 1
    print("ALL OK")
    return 0


def _safe(job):
    try:
        return make_one(job)
    except Exception as e:  # noqa: BLE001
        return job[0], job[2], f"ERR {e!r}"


if __name__ == "__main__":
    sys.exit(main())
