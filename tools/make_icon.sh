#!/bin/bash
# Regenerates the brand PNGs, docs/logo.png, assets/logo/Tonetrace.icns (macOS bundle) and Tonetrace.ico (Windows bundle) (needs a finished build: build/tonetrace_mklogo).
# The files are committed, so a normal build does not need this.
set -euo pipefail
cd "$(dirname "$0")/.."
build/tonetrace_mklogo assets/logo/png docs/logo.png
iconutil -c icns assets/logo/png/Tonetrace.iconset -o assets/logo/Tonetrace.icns
ls -l assets/logo/Tonetrace.icns
I=assets/logo/png/Tonetrace.iconset
python3 tools/make_ico.py assets/logo/Tonetrace.ico $I/icon_16x16.png $I/icon_32x32.png $I/icon_32x32@2x.png $I/icon_128x128.png $I/icon_256x256.png
