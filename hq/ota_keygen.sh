#!/bin/sh
# Wave 10a: create the OTA signing key (ECDSA P-256) once and write the public half into the firmware source.
# The private key goes to ~/.config/lab-eink-reader/ota-signing.pem (mode 600), outside the repo; it is never printed.
# Refuses to overwrite an existing key. Rebuild (sh hq/build.sh) after the first run so the image carries the key.
set -eu
cd "$(dirname "$0")/.."
KEY="${OTA_SIGNING_KEY:-$HOME/.config/lab-eink-reader/ota-signing.pem}"
if [ -e "$KEY" ]; then
  echo "Key exists: $KEY (not touched). Rewriting only the public key header." >&2
  exec python3 tools/ota_vi_sign.py header --key "$KEY" --header main/ota_vi/ota_pubkey.h
fi
python3 tools/ota_vi_sign.py keygen --key "$KEY" --header main/ota_vi/ota_pubkey.h
echo "Private key: $KEY (mode 600). Back it up outside the repo; losing it means every device needs a USB reflash to change keys."
