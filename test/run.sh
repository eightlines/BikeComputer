#!/bin/sh
# Tests the navigation on a computer, then draws preview.png if Pillow is installed.
set -e
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
flags="-Wall -Wextra -Wshadow -O1 -g -fsanitize=address,undefined"
python3 tools/make_map.py --input tools/sample_map.json --title "Sample trails" --output "$tmp/map.c" --segments "$tmp/none" --page "$tmp/page.html" > /dev/null
gcc $flags -Imain -o "$tmp/nav" test/test_nav.c main/nav.c "$tmp/map.c" -lm
"$tmp/nav"
python3 tools/make_map.py --roads --input test/roads.json --segments test/road_segments.csv --features "$tmp/none" --output "$tmp/roads.c" --page "$tmp/page.html" > /dev/null
gcc $flags -Imain -o "$tmp/roads" test/test_nav.c main/nav.c "$tmp/roads.c" -lm
"$tmp/roads"
gcc $flags -Imain -o "$tmp/preview" test/preview.c main/nav.c main/ui.c main/font.c main/font_nav.c "$tmp/map.c" -lm
"$tmp/preview" "$tmp" 1 22 40 69 75 110 250
python3 test/sheet.py nav-preview.png "$tmp"/*.ppm
rm -f "$tmp"/*.ppm
TUBE=1 "$tmp/preview" "$tmp" 1 22 40 69 75 110 250
python3 test/sheet.py tube-preview.png "$tmp"/*.ppm
