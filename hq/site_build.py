#!/usr/bin/env python3
"""Assemble build/site/ (static Vietnamese site + web flasher) from site/, flash/ vendor files and the vi firmware package.

Usage: python3 hq/site_build.py [--package DIR]
Needs build/boards/packages/metalio47/ (from `sh hq/build.sh`). Never flashes, never uploads. Stdlib only.
"""
import argparse, datetime, hashlib, json, re, shutil, struct, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SITE = ROOT / "site"
OUT = ROOT / "build" / "site"
FLASH = ROOT / "flash"
PARTS = ["bootloader.bin", "partitions.bin", "firmware.bin", "ota_data_initial.bin"]
SITE_FILES = ["index.html", "notices.html", "site.css", "site.js", "installer.js", "flasher-integrity.js", "_headers",
              "metalio-flash-core.js", "metalio-connection.js", "metalio-flash-reader.js", "metalio-transport.js",
              "metalio-native-stub.js"]
# Simulator screenshots (docs/mockups/simulator/) used by index.html; the link check below fails if one is missing/unused.
SHOTS = ["wave12-home-book", "fun-home", "wave8-streak", "wave9b-frame-on", "wave7a-reader-selected",
         "wave11-plate-portrait-bold", "wave7b-lock-pinned-note", "wave7a-hub", "pomodoro", "sudoku", "nonogram",
         "caro", "wave6a-kosync-page", "opds-khosach-feed", "wave10a-available"]
LICENSE_SRC = [(ROOT / "licenses", None), (ROOT / "main/assets/OFL-Noto.txt", "OFL-Noto.txt"),
               (ROOT / "main/assets/vi/OFL-NotoSans.txt", "OFL-NotoSans.txt")]


def die(msg):
    print(f"site_build: LỖI: {msg}", file=sys.stderr)
    sys.exit(1)


def sha256(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()


def cstr(b):
    return b.split(b"\0")[0].decode("ascii", "replace")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--package", default=str(ROOT / "build/boards/packages/metalio47"))
    pkg = Path(ap.parse_args().package)

    if not (pkg / "manifest.json").is_file():
        die(f"không thấy gói firmware ở {pkg}. Chạy `sh hq/build.sh` trước (cần ESP-IDF).")
    for n in PARTS:
        if not (pkg / n).is_file():
            die(f"thiếu {pkg / n}. Gói firmware chưa đủ, chạy lại `sh hq/build.sh`.")
    manifest = json.loads((pkg / "manifest.json").read_text())
    ver = json.loads((pkg / "verification.json").read_text()) if (pkg / "verification.json").is_file() else {}
    parts = manifest["builds"][0]["parts"]
    if sorted(p["path"] for p in parts) != sorted(PARTS):
        die("manifest.json của gói không liệt kê đúng 4 phần bootloader/partitions/firmware/ota_data_initial.")
    for p in parts:
        f = pkg / p["path"]
        if f.stat().st_size != p["size"] or sha256(f) != p["sha256"]:
            die(f"{p['path']} không khớp size/sha256 trong manifest.json của gói.")
    fw = (pkg / "firmware.bin").read_bytes()
    if len(fw) < 288 or fw[0] != 0xE9 or struct.unpack_from("<I", fw, 32)[0] != 0xABCD5432:
        die("firmware.bin không phải ảnh ứng dụng ESP hợp lệ.")
    if cstr(fw[48:80]) != manifest["version"] or cstr(fw[80:112]) != manifest["project"]:
        die(f"phiên bản/dự án nhúng trong firmware.bin ({cstr(fw[48:80])}/{cstr(fw[80:112])}) khác manifest.json.")
    if ver and ver.get("sha256") != sha256(pkg / "firmware.bin"):
        die("verification.json nói sha256 firmware khác file thực tế.")

    # Site manifest: keep every key the integrity check reads, add the two it requires that the raw package lacks
    # (new_install_prompt_erase, pico_ota.layout) plus display-only data.
    m = dict(manifest)
    m["new_install_prompt_erase"] = True
    m["pico_ota"] = {"layout": "metalio-s31-dual-5m-v1", "rollback": True}
    m["built_at"] = datetime.datetime.fromtimestamp((pkg / "firmware.bin").stat().st_mtime, datetime.timezone.utc).isoformat(timespec="seconds")
    if ver.get("partitions"):
        m["layout"] = ver["partitions"]
    m["release_notes"] = json.loads((SITE / "release-notes.json").read_text())

    guard = (ROOT / "build" / "site").resolve()
    if OUT.resolve() != guard:
        die("đường dẫn đầu ra bất thường")
    if OUT.exists():
        shutil.rmtree(guard)  # only ever build/site (checked above)
    (OUT / "firmware").mkdir(parents=True)
    (OUT / "img").mkdir()
    (OUT / "licenses").mkdir()

    for n in SITE_FILES:
        if not (SITE / n).is_file():
            die(f"thiếu site/{n}")
        shutil.copy2(SITE / n, OUT / n)
    shutil.copytree(FLASH / "vendor" / "metalio", OUT / "vendor" / "metalio")
    for n in PARTS:
        shutil.copy2(pkg / n, OUT / "firmware" / n)
    (OUT / "firmware" / "manifest.json").write_text(json.dumps(m, indent=1, ensure_ascii=False) + "\n")
    for s in SHOTS:
        src = ROOT / "docs/mockups/simulator" / f"{s}.png"
        if not src.is_file():
            die(f"thiếu ảnh {src}")
        shutil.copy2(src, OUT / "img" / src.name)
    for src, name in LICENSE_SRC:
        if src.is_dir():
            for f in src.iterdir():
                if f.is_file():
                    shutil.copy2(f, OUT / "licenses" / f.name)
        elif src.is_file():
            shutil.copy2(src, OUT / "licenses" / name)
        else:
            die(f"thiếu giấy phép {src}")
    for n in ["LICENSE", "THIRD_PARTY_NOTICES.md"]:
        shutil.copy2(ROOT / n, OUT / n)

    # Link check: every local src/href in the html/js pages must exist; every copied screenshot must be used.
    used = set()
    for page in ["index.html", "notices.html"]:
        html = (OUT / page).read_text()
        for ref in re.findall(r'(?:src|href)="(\./[^"#?]+)', html):
            if not (OUT / ref[2:]).exists():
                die(f"{page} trỏ tới {ref} nhưng build/site không có tệp đó")
            used.add(ref[2:])
    unused = [s for s in SHOTS if f"img/{s}.png" not in used]
    if unused:
        die(f"ảnh không được dùng trong index.html: {unused}")

    total = sum(f.stat().st_size for f in OUT.rglob("*") if f.is_file())
    count = sum(1 for f in OUT.rglob("*") if f.is_file())
    print(f"build/site: {count} tệp, {total / 1048576:.2f} MB (firmware {sum((OUT / 'firmware' / n).stat().st_size for n in PARTS) / 1048576:.2f} MB), phiên bản {m['version']}")


if __name__ == "__main__":
    main()
