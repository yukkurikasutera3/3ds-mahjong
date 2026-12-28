#!/usr/bin/env python3
"""voice.bin を再パックする。

既存 voice.bin の先頭9ボイス (Mei 6 + VOICEVOX 3) のMP3をそのまま
取り出し、COEIROINK つくよみちゃん (れいせいのみ、
voice/coeiroink_clips/tsukuyomi/NNN.mp3) を末尾に足して
10ボイスで書き直す。
あわせて app-3ds/source/voice_clips.h を生成する。
pyopenjtalk が無い環境でも全ボイス再生成なしで追加できる形。
"""
import os
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "app-3ds", "romfs", "voice.bin")
OUT_H = os.path.join(ROOT, "app-3ds", "source", "voice_clips.h")
READINGS = os.path.join(ROOT, "voice", "readings.tsv")
RATE = 22050
NEW_SLUGS = ["tsukuyomi"]


def load_clips():
    clips = []
    with open(READINGS, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if not line.strip() or line.startswith("#"):
                continue
            clips.append(line.split("\t")[0])
    return clips


def main():
    clips = load_clips()
    data = open(BIN, "rb").read()
    assert data[:4] == b"MJVC"
    voices, n_clips, rate = struct.unpack("<III", data[4:16])
    assert rate == RATE and n_clips == len(clips), (voices, n_clips, rate)
    assert voices in (9, 10), voices
    mp3s = []
    for vi in range(min(voices, 9)):
        row = []
        for ci in range(n_clips):
            off, length = struct.unpack(
                "<II", data[16 + (vi * n_clips + ci) * 8:
                            16 + (vi * n_clips + ci) * 8 + 8])
            row.append(data[off:off + length])
        mp3s.append(row)
        print(f"existing voice{vi}: {sum(len(b) for b in row)}byte")
    for slug in NEW_SLUGS:
        d = os.path.join(ROOT, "voice", "coeiroink_clips", slug)
        row = []
        for ci in range(n_clips):
            path = os.path.join(d, f"{ci:03d}.mp3")
            with open(path, "rb") as f:
                row.append(f.read())
        assert all(row), slug
        mp3s.append(row)
        print(f"coeiroink {slug}: {len(row)} clips "
              f"{sum(len(b) for b in row)}byte")
    n_voices = len(mp3s)
    header = b"MJVC" + struct.pack("<III", n_voices, n_clips, RATE)
    index_size = n_voices * n_clips * 8
    offset = len(header) + index_size
    index = bytearray()
    body = bytearray()
    for vi in range(n_voices):
        for ci in range(n_clips):
            b = mp3s[vi][ci]
            index += struct.pack("<II", offset, len(b))
            body += b
            offset += len(b)
    with open(BIN, "wb") as f:
        f.write(header + index + body)
    print(f"{BIN}: {offset} byte voices={n_voices} clips={n_clips}")
    lines = [
        "/* voice/make_voices.py / pack_voices.py が生成。手で編集しない。",
        " * clip 順は voice/readings.tsv の行順で、voice.bin の",
        " * index (voice-major) の clip 番号と一致する。 */",
        "#pragma once",
        "",
        f"#define VOICE_COUNT {n_voices}",
        f"#define VOICE_CLIP_COUNT {n_clips}",
        "",
        "static const char *const g_voice_clip_names[VOICE_CLIP_COUNT] = {",
    ]
    for name in clips:
        esc = name.replace("\\", "\\\\").replace('"', '\\"')
        lines.append(f'    "{esc}",')
    lines.append("};")
    lines.append("")
    with open(OUT_H, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))
    print(f"{OUT_H}: {n_clips} names")
    return 0


if __name__ == "__main__":
    sys.exit(main())
