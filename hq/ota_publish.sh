#!/bin/sh
# Wave 10a: prepare one OTA release from an already built vi image. Never builds, never flashes.
#   sh hq/ota_publish.sh --notes "Sửa lỗi A; thêm B" [--bin PATH] [--min-build N] [--yes]
# Writes build/ota-publish/{manifest.json,manifest.sig,fw/<name>.bin} and prints the upload commands.
# Only with --yes it runs them (wrangler r2 object put --remote, needs a logged-in wrangler: owner-gated, wave 10b).
set -eu
cd "$(dirname "$0")/.."
KEY="${OTA_SIGNING_KEY:-$HOME/.config/lab-eink-reader/ota-signing.pem}"
BUCKET="${OTA_BUCKET:-lab-eink-ota}"
BIN="" NOTES="" MINB=0 YES=0
while [ $# -gt 0 ]; do
  case "$1" in
    --bin) BIN="$2"; shift 2;;
    --notes) NOTES="$2"; shift 2;;
    --min-build) MINB="$2"; shift 2;;
    --yes) YES=1; shift;;
    *) echo "unknown argument: $1" >&2; exit 2;;
  esac
done
[ -n "$NOTES" ] || { echo "--notes is required (Vietnamese, short, shown on the device)" >&2; exit 2; }
[ -f "$KEY" ] || { echo "No signing key at $KEY: run sh hq/ota_keygen.sh first, then rebuild." >&2; exit 1; }
if [ -z "$BIN" ]; then BIN="$(ls -t build/boards/packages/metalio47/kiikoread-metalio47-*.bin 2>/dev/null | head -1)"; fi
[ -f "$BIN" ] || { echo "No image found; run sh hq/build.sh first or pass --bin." >&2; exit 1; }
OUT=build/ota-publish
mkdir -p "$OUT/fw"
python3 tools/ota_vi_sign.py manifest --bin "$BIN" --notes "$NOTES" --min-build "$MINB" --out "$OUT/manifest.json"
NAME="$(python3 -c "import json,sys;print(json.load(open(sys.argv[1]))['url'])" "$OUT/manifest.json")"
cp "$BIN" "$OUT/$NAME"
python3 tools/ota_vi_sign.py sign --key "$KEY" --in "$OUT/manifest.json" --out "$OUT/manifest.sig"
cat "$OUT/manifest.json"
# Order: image first, then manifest, then signature (a device that reads between the last two just fails the signature and retries).
CMDS="cd infra/ota-worker
npx wrangler r2 object put $BUCKET/$NAME --file ../../$OUT/$NAME --content-type application/octet-stream --remote
npx wrangler r2 object put $BUCKET/manifest.json --file ../../$OUT/manifest.json --content-type application/json --remote
npx wrangler r2 object put $BUCKET/manifest.sig --file ../../$OUT/manifest.sig --content-type text/plain --remote"
if [ "$YES" -eq 1 ]; then
  echo "Uploading with wrangler (--yes)..." >&2
  sh -c "set -e; $CMDS"
else
  echo "--- upload commands (not run; add --yes to run them) ---"
  echo "$CMDS"
fi
