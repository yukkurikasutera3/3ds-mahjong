#!/bin/sh
# v1.17 フォント2系統の生成 (再現用)。
#   見出し用 font-head.bcfnt = 筆文字 Yuji Syuku (mock/fonts/YujiSyuku.ttf)
#   本文用   font-body.bcfnt = 明朝 Shippori Mincho Bold
#                              (mock/fonts/ShipporiMincho.ttf)
# どちらも chars.txt (collect_chars.py が全ソースから収集) の全文字を
# 収録する。片方に無い字はもう片方のサブセットを mkbcfnt の第2入力に
# 渡して補う (本文の「＜＞」は筆文字、見出しの「〜碰秭」等は明朝)。
# どちらにも無い字 (▶◀ と古いかな数種) は表示に使わない
# (▶◀● は図形描画)。表示文字列に不足があればこのスクリプトが失敗する。
# 全角スペース (U+3000) は使わない (半角スペースは必須)。
# ライセンス: SIL Open Font License 1.1、app-3ds/romfs/OFL-1.1.txt 同梱。
set -eu
cd "$(dirname "$0")/../.."
export PATH=/opt/devkitpro/tools/bin:$PATH

python3 gh-update/fontwork/collect_chars.py

python3 - <<'PY'
import glob, re, sys
from fontTools.ttLib import TTFont

chars = open('gh-update/fontwork/chars.txt', encoding='utf-8').read()
assert '\u3000' not in chars, 'fullwidth space in chars.txt'

# 表示文字列 (ソース中の文字列リテラル) の全文字
lits = set()
for path in glob.glob('app-3ds/source/*') + glob.glob('core/*'):
    src = open(path, encoding='utf-8').read()
    assert '\u3000' not in src, f'fullwidth space in {path}'
    for m in re.finditer(r'"((?:[^"\\]|\\.)*)"', src):
        for c in m.group(1).replace('\\n', ''):
            lits.add(c)
lits -= {'\\', '\n', '\r', '\t'}

fonts = {
    'body': 'mock/fonts/ShipporiMincho.ttf',
    'head': 'mock/fonts/YujiSyuku.ttf',
}
cmaps = {k: TTFont(v).getBestCmap() for k, v in fonts.items()}
for name, other in [('body', 'head'), ('head', 'body')]:
    missing = [c for c in chars if ord(c) not in cmaps[name]]
    fallback = [c for c in missing if ord(c) in cmaps[other]]
    uncovered = [c for c in missing if ord(c) not in cmaps[other]]
    bad = [c for c in sorted(lits)
           if ord(c) not in cmaps[name] and ord(c) not in cmaps[other]]
    print(f'{name}: chars={len(chars)} missing={len(missing)} '
          f'fallback={"".join(fallback)!r} uncovered={"".join(uncovered)!r} '
          f'display={len(lits)} display_missing={bad}')
    if bad:
        sys.exit(f'{name}: display chars not covered: {bad}')
    with open(f'gh-update/fontwork/fallback-{name}.txt', 'w',
              encoding='utf-8') as f:
        f.write(''.join(fallback))
PY

for kind in body head; do
    case $kind in
        body) src=mock/fonts/ShipporiMincho.ttf; other=mock/fonts/YujiSyuku.ttf ;;
        head) src=mock/fonts/YujiSyuku.ttf; other=mock/fonts/ShipporiMincho.ttf ;;
    esac
    python3 -m fontTools.subset "$src" \
        --text-file=gh-update/fontwork/chars.txt \
        --no-hinting --desubroutinize \
        --output-file="gh-update/fontwork/subset-$kind.ttf"
    python3 -m fontTools.subset "$other" \
        --text-file="gh-update/fontwork/fallback-$kind.txt" \
        --no-hinting --desubroutinize \
        --output-file="gh-update/fontwork/subset-$kind-fallback.ttf"
    mkbcfnt -s 16 -o "app-3ds/romfs/font-$kind.bcfnt" \
        "gh-update/fontwork/subset-$kind.ttf" \
        "gh-update/fontwork/subset-$kind-fallback.ttf"
done

# 旧1系統フォントは同梱しない (CIA サイズ対策)
rm -f app-3ds/romfs/font.bcfnt
ls -l app-3ds/romfs/
