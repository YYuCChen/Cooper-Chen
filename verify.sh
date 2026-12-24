#!/bin/bash
set -eu
cd "$(dirname "$0")"
mkdir -p work out/screens
python3 -B toolchain/atlas.py
c++ -std=c++14 -O1 -Isrc tests/shift.cpp -o work/shift
work/shift </dev/null
c++ -std=c++14 -O1 -Isrc tests/startup_guard.cpp -o work/startup_guard
work/startup_guard
c++ -std=c++14 -Wall -Wextra -Werror -O1 -DCC_PIXELS -Isrc tests/jcw_draw_pixels.cpp src/jcw_draw.cpp -lz -o work/draw
work/draw
cmp out/screens/17-short.png out/screens/17-estimate.png
python3 -B toolchain/jcw_resources.py work/ui
