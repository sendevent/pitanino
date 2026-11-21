#!/bin/bash
# UI fonts with the letters for English, Russian and Montenegrin: Montserrat Medium
# (SIL OFL, from LVGL's scripts/built_in_font) plus the LVGL symbols (FontAwesome,
# the same set as LVGL's built-in fonts) and the flat, natural and sharp signs (♭ ♮ ♯,
# which Montserrat lacks) from DejaVu Sans Bold (free licence; fonts-dejavu-core, or pass
# another font with them as $ACC_FONT: its signs sit at letter height, Noto's lower and smaller). Writes main/gui/fonts/pyt_montserrat_<size>.c.
# Sizes 24 and 28 show digits only and stay LVGL's built-in fonts.
#
#   npm install lv_font_conv@1.5.2      (anywhere; pass its bin dir as $1 or have it on PATH)
#   tools/gen_fonts.sh [path/to/node_modules/.bin]
set -e
cd "$(dirname "$0")/.."
[ -n "$1" ] && PATH="$1:$PATH"
SRC=managed_components/lvgl__lvgl/scripts/built_in_font
OUT=main/gui/fonts
# ASCII, Latin-1 letters (ü, é...), the Montenegrin letters (č ć đ š ž ś ź, both cases),
# Cyrillic А-я + Ёё, degree, en/em dash, quotes, bullet, ellipsis
RANGE="0x20-0x7E,0xA0-0xFF,0x106-0x107,0x10C-0x10D,0x110-0x111,0x15A-0x15B,0x160-0x161,0x179-0x17A,0x17D-0x17E,0x401,0x410-0x44F,0x451,0x2013-0x2014,0x2018-0x201E,0x2022,0x2026"
# Lock (beetles), heart, broken heart, chequered flag (game), drum (metronome), then LVGL's built-in symbols
# (scripts/built_in_font/built_in_font_gen.py)
SYMS="61475,61444,63401,61726,62825,61441,61448,61451,61452,61453,61457,61459,61461,61465,61468,61473,61478,61479,61480,61502,61507,61512,61515,61516,61517,61521,61522,61523,61524,61543,61544,61550,61552,61553,61556,61559,61560,61561,61563,61587,61589,61636,61637,61639,61641,61664,61671,61674,61683,61724,61732,61787,61931,62016,62017,62018,62019,62020,62087,62099,62212,62189,62810,63426,63650"
ACC_FONT=${ACC_FONT:-/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf}
mkdir -p "$OUT"
for size in 10 12 14 16 20; do
    lv_font_conv --no-compress --bpp 4 --size $size \
        --font $SRC/Montserrat-Medium.ttf -r "$RANGE" \
        --font $SRC/FontAwesome5-Solid+Brands+Regular.woff -r "$SYMS" \
        --font "$ACC_FONT" -r 0x266D-0x266F \
        --format lvgl --lv-include lvgl.h \
        --force-fast-kern-format -o $OUT/pyt_montserrat_$size.c
done
ls -l $OUT
