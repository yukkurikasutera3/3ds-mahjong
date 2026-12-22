#!/bin/sh
# .3dsx/.elf ビルドから .cia 生成までを通す。
# CIA の TitleVersion は source/updater.h の APP_VERSION に自動で合わせる
# (単調増加が必須。同版数以下だと AM が自己更新の上書きを拒否する)。
set -eu
cd "$(dirname "$0")"
. /etc/profile.d/devkitpro.sh

VERSION=$(sed -n 's/.*#define APP_VERSION "\([0-9.]*\)".*/\1/p' source/updater.h)
MAJOR=$(echo "$VERSION" | cut -d. -f1)
MINOR=$(echo "$VERSION" | cut -d. -f2)
MICRO=$(echo "$VERSION" | cut -d. -f3)
echo "APP_VERSION=$VERSION -> TitleVersion $MAJOR.$MINOR.$MICRO"

make

cd cia
makerom -f cxi -o mahjong-3ds.cxi -rsf mahjong.rsf -target t -exefslogo \
        -elf ../mahjong-3ds.elf -icon ../mahjong-3ds.smdh
# makerom は -minor/-micro を反映しないため、生成後に版数を書き換える
makerom -f cia -o ../mahjong-3ds.cia -content mahjong-3ds.cxi:0:0 \
        -major "$MAJOR" -minor "$MINOR" -micro "$MICRO"
python3 patch_title_version.py ../mahjong-3ds.cia "$MAJOR" "$MINOR" "$MICRO"

cd ..
ctrtool -t cia mahjong-3ds.cia | grep -iE "TitleId:|TicketVersion|TitleVersion|Product code"
ls -l mahjong-3ds.cia
sha256sum mahjong-3ds.cia
