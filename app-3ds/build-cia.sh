#!/bin/sh
# .3dsx/.elf ビルドから .cia 生成までを通す。
# CIA は makerom 一段ビルド (-f cia -elf ...) で作ること。
# 二段ビルド (CXI->CIA、-content cxi:0:0) だと TMD の content ID が 0 になり、
# AM の自己更新インストールが書き込み段階で失敗する (C8E083FC) 疑いがある。
# (自己更新が通る 3DS MIDI Player は一段ビルドで content ID 非ゼロ)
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
# RSF の RomFs RootPath は ../romfs (この cia/ から見た相対) なので
# makerom は cia/ から実行する。banner/banner.bnr があれば組み込む。
BANNER_ARGS=""
if [ -f ../../banner/banner.bnr ]; then BANNER_ARGS="-banner ../../banner/banner.bnr"; echo "Banner: ../../banner/banner.bnr"; else echo "Banner: none"; fi
MICRO_MAKEROM=$MICRO; [ "$MICRO_MAKEROM" -gt 15 ] && MICRO_MAKEROM=15
makerom -f cia -o ../mahjong-3ds.cia -elf ../mahjong-3ds.elf \
        -icon ../mahjong-3ds.smdh -rsf mahjong.rsf -target t -exefslogo \
        -major "$MAJOR" -minor "$MINOR" -micro "$MICRO_MAKEROM" $BANNER_ARGS
# makerom は -minor/-micro を反映しないため、生成後に版数を書き換える
python3 patch_title_version.py ../mahjong-3ds.cia "$MAJOR" "$MINOR" "$MICRO"

cd ..
ctrtool -t cia mahjong-3ds.cia | grep -iE "TitleId:|TicketVersion|TitleVersion|Product code|ContentId"
ls -l mahjong-3ds.cia
sha256sum mahjong-3ds.cia
