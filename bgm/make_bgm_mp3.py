#!/usr/bin/env python3
"""本人提供の音源3曲を継ぎ目なしループのMP3にしてRomFSへ置く (v1.24.1)。

v1.24.0はPCM16ステレオ22050Hzで3曲合計約18MB、CIAが約21MBあった。
圧縮のため、同じ区間・同じ4秒等パワークロスフェードのループを
32000Hzで作り直し、MP3 CBR 160kbps (ステレオ) にする。

継ぎ目の保ち方:
  ループ長をMP3フレーム (1152サンプル) の倍数に丸め、ループを3回
  繰り返した音声をエンコードして、真ん中の1ループ分のフレームだけを
  切り出す。真ん中のループは「同じループの終わり」の直後として
  エンコードされているため、切り出したフレーム列を繰り返しデコード
  すると境界のMDCTオーバーラップまで周期的に一致し、継ぎ目が出ない。
  ビットリザーバは無効化し、フレーム単体で完結させる (先頭フレームの
  冷間始動の影響はフェードイン中に消える)。

使い方: python3 make_bgm_mp3.py
入力: ~/workspace/user/files/upload*.mp3 (本人提供の原曲)
出力: app-3ds/romfs/bgm_{menu,game,riichi}.mp3
"""
import subprocess
import sys
from pathlib import Path

import numpy as np

SR = 32000
XFADE = 4.0
BITRATE = "160k"
FRAME = 1152
FRAME_BYTES = 144 * 160000 // SR  # CBR 160kbps/32kHz = 720 bytes/frame

ROOT = Path(__file__).resolve().parent.parent
FILES = Path.home() / "workspace/user/files"
TRACKS = {
    # 出力名: (原曲, 区間開始s, 区間終了s) 区間は自己相似解析で選定済み
    "menu": (FILES / "upload.mp3", 42.75, 113.00),
    "game": (FILES / "upload-d9bc0e77.mp3", 96.75, 165.50),
    "riichi": (FILES / "upload-501781e9.mp3", 89.00, 165.25),
}


def decode(path):
    raw = subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", str(path),
        "-ac", "2", "-ar", str(SR), "-f", "f32le", "-",
    ])
    return np.frombuffer(raw, dtype=np.float32).reshape(-1, 2).astype(np.float64)


def make_loop(x, start, end):
    s = int(start * SR)
    length = int(round((end - start) * SR / FRAME)) * FRAME
    e = s + length
    xf = int(XFADE * SR)
    assert e + xf < len(x), "source too short"
    t = np.linspace(0.0, 1.0, xf, endpoint=False)[:, None]
    tail = x[e:e + xf] * np.cos(t * np.pi / 2.0) \
        + x[s:s + xf] * np.sin(t * np.pi / 2.0)
    loop = np.concatenate([x[s + xf:e], tail], axis=0)
    assert len(loop) == length
    peak = np.max(np.abs(loop))
    if peak > 0.98:
        loop *= 0.98 / peak
    return loop


def encode_middle_loop(loop):
    """ループx3をエンコードし、真ん中の1ループ分のフレーム列を返す。"""
    rep = np.concatenate([loop] * 3, axis=0)
    pcm = np.clip(np.round(rep * 32767.0), -32768, 32767).astype("<i2")
    mp3 = subprocess.check_output([
        "ffmpeg", "-v", "error",
        "-f", "s16le", "-ar", str(SR), "-ac", "2", "-i", "-",
        "-c:a", "libmp3lame", "-b:a", BITRATE,
        "-reservoir", "0", "-write_xing", "0",
        "-f", "mp3", "-",
    ], input=pcm.tobytes())
    frames = len(loop) // FRAME
    # 先頭に情報フレームが付く場合があるため、フレーム同期位置から数える
    first = mp3.find(b"\xff\xfb")
    assert first >= 0
    body = mp3[first:]
    total_frames = len(body) // FRAME_BYTES
    # 音声フレームは3*frames個。余分は先頭の情報フレームとして飛ばす
    skip = total_frames - 3 * frames
    assert 0 <= skip <= 2, f"unexpected frame count {total_frames} vs {3*frames}"
    start = (skip + frames) * FRAME_BYTES
    out = body[start:start + frames * FRAME_BYTES]
    assert len(out) == frames * FRAME_BYTES
    # 全フレームが同期ヘッダで始まること
    for i in range(frames):
        h = out[i * FRAME_BYTES:i * FRAME_BYTES + 2]
        assert h[0] == 0xFF and (h[1] & 0xE0) == 0xE0, f"bad frame {i}"
    return out


def main():
    for name, (src, start, end) in TRACKS.items():
        loop = make_loop(decode(src), start, end)
        mp3 = encode_middle_loop(loop)
        out = ROOT / "app-3ds/romfs" / f"bgm_{name}.mp3"
        out.write_bytes(mp3)
        print(f"{out}: {len(loop)/SR:.2f}s loop, {len(mp3)} bytes "
              f"({len(mp3)*8/len(loop)*SR/1000:.0f} kbps)")


if __name__ == "__main__":
    sys.exit(main())
