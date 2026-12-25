#!/bin/sh
# Neonボタン素材 (assets/neon-buttons、透過PNG 12枚) を tex3ds で
# スプライトシート化し romfs へ。並び順 (C2D_SpriteSheetGetImage):
#   pon0 chi1 kan2 ron3 tsumo4 riichi5 skip6
#   naki-off7 naki-on8 auto-off9 auto-on10 kita11
set -eu
cd "$(dirname "$0")"
. /etc/profile.d/devkitpro.sh
tex3ds -i buttons.t3s -o ../romfs/buttons.t3x
ls -l ../romfs/buttons.t3x
