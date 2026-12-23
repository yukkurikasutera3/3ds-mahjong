#!/bin/sh
# FluffyStuff riichi-mahjong-tiles (CC0) の Front+面柄を合成した牌画像
# (42x56) 30種 + 裏向き + 字牌7種 を tex3ds でスプライトシート化し romfs へ。
# 並び順 (C2D_SpriteSheetGetImage のインデックス):
#   萬 m0..m9 = 0..9 / 筒 p0..p9 = 10..19 / 索 s0..s9 = 20..29 / 裏 back = 30
#   字牌 z1..z7 (東南西北白發中) = 31..37
#   (各色 0=赤5、1..9=通常牌)
set -eu
cd "$(dirname "$0")"
. /etc/profile.d/devkitpro.sh
tex3ds -i tiles.t3s -o ../romfs/tiles.t3x
ls -l ../romfs/tiles.t3x
