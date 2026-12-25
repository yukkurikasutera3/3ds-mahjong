#!/usr/bin/env python3
"""CIA のチケット/TMD 内 TitleVersion (u16 BE) を書き換える。

makerom v0.19.0 は -minor/-micro を TMD/チケットへ反映せず major だけが
残る (実測: 1.6.0 指定 -> 1.0.0)。TitleVersion が同版数以下だと AM が
上書きインストールを書き込み段階で拒否する (C8E083FC) ため、完成した
CIA の版数2か所をアプリ版数に合わせて書き換える。

使い方: patch_title_version.py <file.cia> <major> <minor> <micro>
符号化: (major << 10) | (minor << 4) | micro
ただし v1.26.16 は micro が 4bit を超えるため符号化値1456
(= 1.27.0 の通常符号化値) で公開済み。単調増加を保つため、
v1.27.0 以降は符号化値に +1 する (v1.27.0 -> 1457)。
"""
import struct
import sys

# チケット/TMD 内の title_id と title_version のオフセット (実ファイルで検証済み)
TICKET_TITLE_ID_OFF = 0x1DC
TICKET_VERSION_OFF = 0x1E6
TMD_TITLE_ID_OFF = 0x18C
TMD_VERSION_OFF = 0x1DC
EXPECTED_TITLE_ID = bytes.fromhex("000400000ff00200")


def align64(x):
    return (x + 63) & ~63


def main():
    path = sys.argv[1]
    major, minor, micro = (int(a) for a in sys.argv[2:5])
    version = (major << 10) | (minor << 4) | micro
    if (major, minor, micro) >= (1, 27, 0):
        version += 1

    with open(path, "r+b") as f:
        data = bytearray(f.read())

    header_size, _type, _ver, cert_size, ticket_size, tmd_size, _meta = \
        struct.unpack_from("<IHHIIII", data, 0)
    ticket_off = align64(header_size) + align64(cert_size)
    tmd_off = ticket_off + align64(ticket_size)

    for name, off, id_off, ver_off in (
        ("ticket", ticket_off, TICKET_TITLE_ID_OFF, TICKET_VERSION_OFF),
        ("tmd", tmd_off, TMD_TITLE_ID_OFF, TMD_VERSION_OFF),
    ):
        title_id = bytes(data[off + id_off:off + id_off + 8])
        if title_id != EXPECTED_TITLE_ID:
            sys.exit(f"{name}: title_id mismatch: {title_id.hex()}")
        old = struct.unpack_from(">H", data, off + ver_off)[0]
        struct.pack_into(">H", data, off + ver_off, version)
        print(f"{name}: TitleVersion {old} -> {version} "
              f"({major}.{minor}.{micro})")

    with open(path, "wb") as f:
        f.write(data)


if __name__ == "__main__":
    main()
