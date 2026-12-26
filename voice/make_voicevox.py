#!/usr/bin/env python3
"""VOICEVOX で役読み上げボイスを生成する。

前提: 公式 VOICEVOX ENGINE (Linux CPU x64) が 127.0.0.1:50021 で起動中。
出力:
  voice/voicevox_clips/{zundamon,metan,tsumugi}/000.mp3 ... (readings.tsv 行順)
  voice/voicevox_clips/{zundamon,metan,tsumugi}/num01.mp3 ... num40.mp3
  voice-preview/voice6_zundamon.wav / voice7_metan.wav / voice8_tsumugi.wav
形式: MP3 32kbps モノラル 22050Hz、ピーク-3dBFS正規化、クリップ0、
前後無音30ms残し、両端5msフェード。

クレジット表記必須: VOICEVOX:ずんだもん / VOICEVOX:四国めたん /
VOICEVOX:春日部つむぎ
"""
import io
import json
import math
import os
import subprocess
import sys
import urllib.parse
import urllib.request
import wave
from concurrent.futures import ThreadPoolExecutor

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
READINGS = os.path.join(ROOT, "voice", "readings.tsv")
CLIPS_DIR = os.path.join(ROOT, "voice", "voicevox_clips")
PREVIEW_DIR = os.path.join(ROOT, "voice-preview")
BASE = os.environ.get("VOICEVOX_BASE", "http://127.0.0.1:50021")

RATE = 22050
PEAK_DB = -3.0
PREVIEW_TEXT = "リーチ、ピンフ、タンヤオ、イーペーコー、ドラ。マンガン。"

# (スラッグ, キャラ名, スタイル名, 試聴ファイル名)
VOICES = [
    ("zundamon", "ずんだもん", "ノーマル", "voice6_zundamon.wav"),
    ("metan", "四国めたん", "ノーマル", "voice7_metan.wav"),
    ("tsumugi", "春日部つむぎ", "ノーマル", "voice8_tsumugi.wav"),
]

NUM_READINGS = [
    "イチマイ", "ニマイ", "サンマイ", "ヨンマイ", "ゴマイ",
    "ロクマイ", "ナナマイ", "ハチマイ", "キュウマイ", "ジュウマイ",
    "ジュウイチマイ", "ジュウニマイ", "ジュウサンマイ", "ジュウヨンマイ",
    "ジュウゴマイ", "ジュウロクマイ", "ジュウナナマイ", "ジュウハチマイ",
    "ジュウキュウマイ", "ニジュウマイ",
    "ニジュウイチマイ", "ニジュウニマイ", "ニジュウサンマイ",
    "ニジュウヨンマイ", "ニジュウゴマイ", "ニジュウロクマイ",
    "ニジュウナナマイ", "ニジュウハチマイ", "ニジュウキュウマイ",
    "サンジュウマイ",
    "サンジュウイチマイ", "サンジュウニマイ", "サンジュウサンマイ",
    "サンジュウヨンマイ", "サンジュウゴマイ", "サンジュウロクマイ",
    "サンジュウナナマイ", "サンジュウハチマイ", "サンジュウキュウマイ",
    "ヨンジュウマイ",
]
assert len(NUM_READINGS) == 40


def http_json(path, params=None, body=None):
    url = BASE + path
    if params:
        url += "?" + urllib.parse.urlencode(params)
    data = None
    headers = {}
    if body is not None:
        data = json.dumps(body).encode()
        headers["Content-Type"] = "application/json"
    req = urllib.request.Request(url, data=data, headers=headers,
                                 method="POST" if body is not None or params else "GET")
    with urllib.request.urlopen(req, timeout=120) as r:
        return r.read()


def speaker_ids():
    speakers = json.loads(http_json("/speakers"))
    ids = {}
    for slug, name, style, _ in VOICES:
        for sp in speakers:
            if sp["name"] == name:
                for st in sp["styles"]:
                    if st["name"] == style:
                        ids[slug] = st["id"]
        if slug not in ids:
            raise RuntimeError(f"speaker not found: {name} ({style})")
    return ids


def synth_raw(text, speaker):
    """VOICEVOX 合成して (float64 PCM -1..1, sr) を返す。"""
    last = None
    for _ in range(3):
        try:
            q = json.loads(http_json("/audio_query",
                                     params={"text": text, "speaker": speaker}))
            wav = http_json("/synthesis", params={"speaker": speaker}, body=q)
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
    # 元の無音が30ms未満だった場合はゼロ詰めして30ms確保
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


def make_clip(args):
    text, speaker = args
    x, sr = synth_raw(text, speaker)
    x = trim_silence(x, sr)
    pcm = normalize_fade(x, sr)
    return encode_mp3(pcm, sr), len(pcm) / sr


def main():
    version = json.loads(http_json("/version"))
    print(f"engine version={version} base={BASE}", flush=True)
    ids = speaker_ids()
    print(f"speaker ids={ids}", flush=True)
    clips = load_readings()
    print(f"readings={len(clips)} nums={len(NUM_READINGS)}", flush=True)

    failures = []
    for slug, name, style, preview_name in VOICES:
        sid = ids[slug]
        out_dir = os.path.join(CLIPS_DIR, slug)
        os.makedirs(out_dir, exist_ok=True)
        jobs = [(reading, sid) for _, reading in clips] + \
               [(r, sid) for r in NUM_READINGS]
        names = [f"{i:03d}.mp3" for i in range(len(clips))] + \
                [f"num{i + 1:02d}.mp3" for i in range(len(NUM_READINGS))]
        total_bytes = 0
        total_dur = 0.0
        done = 0
        with ThreadPoolExecutor(max_workers=3) as ex:
            results = list(ex.map(
                lambda a: _safe(make_clip, a), jobs))
        for fname, (data, dur, err) in zip(names, results):
            if err:
                failures.append(f"{slug}/{fname}: {err}")
                continue
            with open(os.path.join(out_dir, fname), "wb") as f:
                f.write(data)
            total_bytes += len(data)
            total_dur += dur
            done += 1
        print(f"{slug} {name}({style}) id={sid}: {done}/{len(jobs)} "
              f"total={total_bytes}byte dur={total_dur:.1f}s", flush=True)

        # 試聴 wav (正規化+フェードのみ、切り詰めなし)
        x, sr = synth_raw(PREVIEW_TEXT, sid)
        pcm = normalize_fade(x, sr)
        os.makedirs(PREVIEW_DIR, exist_ok=True)
        path = os.path.join(PREVIEW_DIR, preview_name)
        with open(path, "wb") as f:
            f.write(wav_bytes(pcm, sr))
        peak = int(np.max(np.abs(pcm.astype(np.int32))))
        print(f"{preview_name}: {len(pcm) / sr:.2f}s sr={sr} "
              f"peak={20 * math.log10(peak / 32768):.2f}dBFS "
              f"size={os.path.getsize(path)}", flush=True)

    if failures:
        print("FAILURES:")
        for f_ in failures:
            print(" ", f_)
        return 1
    print("ALL OK")
    return 0


def _safe(fn, arg):
    try:
        data, dur = fn(arg)
        return data, dur, None
    except Exception as e:  # noqa: BLE001
        return None, 0.0, repr(e)


if __name__ == "__main__":
    sys.exit(main())
