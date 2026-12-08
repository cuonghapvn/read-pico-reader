#!/bin/sh
# Serve build/site on http://127.0.0.1:8766 (loopback only). Build first: python3 hq/site_build.py
set -eu
cd "$(dirname "$0")/.."
[ -f build/site/index.html ] || { echo "Chưa có build/site. Chạy: python3 hq/site_build.py" >&2; exit 1; }
echo "Trang thử: http://127.0.0.1:8766/  (Ctrl+C để dừng)"
exec python3 -m http.server 8766 --bind 127.0.0.1 --directory build/site
