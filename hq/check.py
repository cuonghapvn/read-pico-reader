#!/usr/bin/env python3
"""Holdings wrapper: `test` runs the upstream host tests that cover the Metalio S31 board,
`health [--json]` checks git, the ESP-IDF SDK and the last firmware package. Read-only."""
import json, os, subprocess, sys, time
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
IDF = Path(os.environ.get('KIIKO_IDF_METALIO47', Path.home() / 'esp/esp-idf-v6.1'))
PACKAGES = ROOT / 'build/boards/packages'
BACKUP = Path.home() / 'Project/metalio-backup'

# Upstream CI host tests (.github/workflows/build.yml) that need no extra venv or SDK.
TESTS = [
    'tools/board_layer_host_test.py',
    'tools/license_notices_host_test.py',
    'tools/test_s31_pipeline_lut.py',
    'tools/test_s31_lcd_interrupt_guard.py',
    'tools/test_s31_dma_chain.py',
    'tools/test_s31_line_queue.py',
    'tools/test_s31_radio_margin.py',
    'tools/metalio_mount_resume_host_test.py',
    'tools/metalio_sd_access_host_test.py',
    'tools/metalio_power_host_test.py',
    'tools/metalio_charger_host_test.py',
    'tools/txt_utf16_host_test.py',
    'tools/vi_profile_host_test.py',
    'tools/vi_nfc_host_test.py',
    'tools/vi_telex_host_test.py',
    'tools/vi_fold_host_test.py',
    'tools/vi_catalog_host_test.py',
    'tools/vi_glyph_host_test.py',
    'tools/opds_host_test.py',
    'tools/opds_ui_host_test.py',
    'tools/kosync_host_test.py',
    'tools/kosync_xpath_host_test.py',
    'tools/fun_host_test.py',
    'tools/fun2_host_test.py',
    'tools/notes_host_test.py',
    'tools/lock_plate_host_test.py',
    'tools/lock_extra_host_test.py',
    'tools/streak_host_test.py',
    'tools/home_simple_host_test.py',
    'tools/home_shelf_host_test.py',
    'tools/home_custom_host_test.py',
    'tools/big_text_host_test.py',
    'tools/lunar_host_test.py',
    'tools/ota_vi_host_test.py',
    'tools/orange_key_host_test.py',
    'tools/weather_host_test.py',
    'tools/library_tiles_host_test.py',
    'tools/reader_rotate_host_test.py',
    'tools/dict_host_test.py',
    'tools/web26_host_test.py',
    'tools/system25_host_test.py',
    'tools/vi_hanzi_scan.py',
    'tools/keymap25_host_test.py',
]


def run_tests(only=None):
    failed = []
    for test in TESTS:
        if only and only not in test:
            continue
        start = time.time()
        rc = subprocess.run([sys.executable, test], cwd=ROOT, stdout=subprocess.DEVNULL,
                            stderr=subprocess.PIPE, text=True)
        mark = 'ok' if rc.returncode == 0 else 'FAIL'
        print(f'{mark:4} {test} ({time.time() - start:.1f}s)')
        if rc.returncode:
            failed.append(test)
            print('     ' + '\n     '.join(rc.stderr.strip().splitlines()[-5:]))
    print(f'{len(failed)} failed' if failed else 'all passed')
    return 1 if failed else 0


def git(*args):
    return subprocess.run(['git', *args], cwd=ROOT, capture_output=True, text=True).stdout.strip()


def health():
    checks = []
    dirty = len([l for l in git('status', '--porcelain').splitlines() if l])
    checks.append({'area': 'data', 'name': 'git', 'level': 'ok' if dirty == 0 else 'warn',
                   'detail': f'{dirty} file chưa commit' if dirty else 'sạch'})
    sdk_ok = (IDF / 'tools/idf.py').is_file() and (IDF / 'components/soc/esp32s31').is_dir()
    checks.append({'area': 'mac', 'name': 'ESP-IDF v6.1 (esp32s31)', 'level': 'ok' if sdk_ok else 'bad',
                   'detail': str(IDF).replace(str(Path.home()), '~') if sdk_ok else 'chưa cài'})
    pkgs = sorted(PACKAGES.glob('*metalio*'), key=lambda p: p.stat().st_mtime) if PACKAGES.is_dir() else []
    if pkgs:
        age = (time.time() - pkgs[-1].stat().st_mtime) / 86400
        checks.append({'area': 'data', 'name': 'Bản build gần nhất', 'level': 'ok', 'detail': f'{pkgs[-1].name} ({age:.0f} ngày)'})
    else:
        checks.append({'area': 'data', 'name': 'Bản build gần nhất', 'level': 'warn', 'detail': 'chưa build'})
    backups = list(BACKUP.glob('*/*full16MB.bin')) if BACKUP.is_dir() else []
    checks.append({'area': 'data', 'name': 'Backup flash gốc', 'level': 'ok' if backups else 'bad',
                   'detail': f'{len(backups)} bản' if backups else 'không thấy ~/Project/metalio-backup'})
    return checks


def main(argv):
    cmd = argv[0] if argv else ''
    if cmd == 'test':
        only = argv[argv.index('--only') + 1] if '--only' in argv else None
        return run_tests(only)
    if cmd == 'health':
        checks = health()
        if '--json' in argv:
            print(json.dumps({'at': datetime.now(timezone.utc).isoformat(timespec='seconds'), 'checks': checks}, ensure_ascii=False))
        else:
            for c in checks:
                print(f"{ {'ok': '✓', 'warn': '⚠', 'bad': '✗'}[c['level']]} {c['area']:5} {c['name']}: {c['detail']}")
        return 1 if any(c['level'] == 'bad' for c in checks) else 0
    print('usage: hq/check.py test [--only NAME] | health [--json]', file=sys.stderr)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
