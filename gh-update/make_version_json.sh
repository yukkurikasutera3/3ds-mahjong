#!/bin/sh
# 使い方: ./make_version_json.sh <cia-file> <version> <version_code> <tag>
# 例:     ./make_version_json.sh ../app-3ds/mahjong-3ds.cia 1.1.0 10100 v1.1
# 出力する version.json を update-channel ブランチのルートに置くと、
# アプリ内アップデータがそれを読んで GitHub Releases の CIA を取得する。
set -eu
CIA="$1"; VERSION="$2"; CODE="$3"; TAG="$4"
SIZE=$(stat -c %s "$CIA")
SHA=$(sha256sum "$CIA" | cut -d' ' -f1)
cat > "$(dirname "$0")/version.json" <<JSON
{
  "version": "$VERSION",
  "version_code": $CODE,
  "cia_url": "https://github.com/yukkurikasutera3/3ds-mahjong/releases/download/$TAG/mahjong-3ds.cia",
  "cia_size": $SIZE,
  "cia_sha256": "$SHA"
}
JSON
echo "wrote version.json (size=$SIZE sha256=$SHA)"
