#!/usr/bin/env python3
"""本人提供の音源からメニューBGMの継ぎ目なしループを作る。

自己相似解析で選んだ区間 42.75s..113.00s (70.25s) を使う。
末尾のクロスフェード区間では「区間直後の続き」と「区間冒頭」を
等パワーで混ぜるため、ファイル末尾->先頭の継ぎ目が分からない。

  loop = [start+X, end) + crossfade([end, end+X), [start, start+X))
  末尾は start+X の直前で終わるので、先頭 (start+X) へ自然につながる。
  先頭側の境界も end の続きから始まるため途切れない。

使い方: python3 make_menu_loop.py <input.mp3> [出力.pcm] [開始s] [終了s]
出力: PCM16 LE ステレオ 22050Hz
  メニュー: 42.75..113.00 -> app-3ds/romfs/bgm_menu.pcm
  対局 (リーチなし): 96.75..165.50 -> app-3ds/romfs/bgm_game.pcm
  リーチ時: 89.00..165.25 -> app-3ds/romfs/bgm_riichi.pcm
  (2曲目も自己相似解析で選んだ区間)
"""
import subprocess
import sys

import numpy as np

SR = 22050
START = 42.75
END = 113.00
XFADE = 4.0


def decode(path):
    raw = subprocess.check_output([
        "ffmpeg", "-v", "error", "-i", path,
        "-ac", "2", "-ar", str(SR), "-f", "f32le", "-",
    ])
    return np.frombuffer(raw, dtype=np.float32).reshape(-1, 2).astype(np.float64)


def main():
    src = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else "app-3ds/romfs/bgm_menu.pcm"
    start = float(sys.argv[3]) if len(sys.argv) > 3 else START
    end = float(sys.argv[4]) if len(sys.argv) > 4 else END
    x = decode(src)
    s, e, xf = int(start * SR), int(end * SR), int(XFADE * SR)
    assert e + xf < len(x), "source too short"
    t = np.linspace(0.0, 1.0, xf, endpoint=False)[:, None]
    # 等パワークロスフェード (cos/sin)
    fade_out = np.cos(t * np.pi / 2.0)
    fade_in = np.sin(t * np.pi / 2.0)
    tail = x[e:e + xf] * fade_out + x[s:s + xf] * fade_in
    loop = np.concatenate([x[s + xf:e], tail], axis=0)
    peak = np.max(np.abs(loop))
    if peak > 0.98:
        loop *= 0.98 / peak
    pcm = np.clip(np.round(loop * 32767.0), -32768, 32767).astype("<i2")
    pcm.tofile(out)
    print(f"{out}: {len(loop) / SR:.2f}s, {pcm.nbytes} bytes, "
          f"peak {peak:.3f}, rms {np.sqrt(np.mean(loop ** 2)):.4f}")


if __name__ == "__main__":
    main()
