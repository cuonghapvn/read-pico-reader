#!/bin/sh
# Build the Metalio S31 firmware package with the same release flags as upstream CI.
# --vi-profile drops Chinese-only resources (Hanzi font, pinyin dictionary, display-test image).
# Output: build/boards/packages/. Never flashes the device.
set -eu
cd "$(dirname "$0")/.."
IDF="${KIIKO_IDF_METALIO47:-$HOME/esp/esp-idf-v6.1}"
# Build number for the own OTA channel (wave 10a): UTC yymmddHHMM, monotonic; hq/ota_publish.sh reads it back from the image.
export KIIKO_VI_BUILD="${KIIKO_VI_BUILD:-$(date -u +%y%m%d%H%M)}"
. "$IDF/export.sh" >/dev/null
exec python tools/build_firmware.py --board metalio47 --idf-metalio47 "$IDF" --python "$(command -v python)" \
  --output build/boards --s31-pie --s31-reader-panel37 --s31-shelf37 --s31-settings-short-motion \
  --s31-early-power-key --s31-rc110-ripple --vi-profile "$@"
