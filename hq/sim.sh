#!/bin/sh
# Build and launch the macOS source simulator for metalio47 + vi profile (no SDK, no device).
# Books/fonts: tools/simulator/Data/card/books and Data/card/fonts (created on first launch).
# Extra arguments go to the app, e.g. `sh hq/sim.sh --open /sdcard/books/truyen-kieu-nfc.txt --snapshot`.
# SIM_NO_OPEN=1 builds and packages only.
set -eu
cd "$(dirname "$0")/../tools/simulator"
SIM_BOARD="${SIM_BOARD:-metalio47}" SIM_VI="${SIM_VI:-1}" PICO_SIM_FIRMWARE=../.. python3 build.py
python3 package.py
mkdir -p Data/card/books
# Sample Vietnamese texts (NFC + NFD); never overwrites the owner's files.
for f in samples/*.txt; do [ -e "Data/card/books/$(basename "$f")" ] || cp "$f" Data/card/books/; done
[ "${SIM_NO_OPEN:-}" = 1 ] && exit 0
if [ $# -gt 0 ]; then open -n "Pico Simulator.app" --args "$@"; else open -n "Pico Simulator.app"; fi
