#!/usr/bin/env python3
"""vi profile wave 10a: own OTA channel (main/ota_vi/ota_vi_core.c, tools/ota_vi_sign.py).
Test key pairs are generated in a temp dir with the openssl command line (the real signing key is never touched).
Covers: ota.txt import parsing, manifest parse/reject, ECDSA P-256 signature (Python signer -> C core -> libcrypto verify),
board/profile/build/minBuild decisions, SHA mismatch rejection, image build marker, key header, and "the token never reaches a log".
The PSA verify wrapper (ota_vi_store.c) only compiles on the device; it is exercised by the build and the device checklist."""
import glob, hashlib, os, re, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'tools'))
import ota_vi_sign as sign  # noqa: E402

TOKEN = 'SECRETTOKEN0123456789abcdef'


def fake_image(build: int, version='0.3.3-rc118', size=4096, marker=True) -> bytes:
    img = bytearray(os.urandom(size))
    img[0] = 0xE9
    img[0x20:0x24] = sign.APP_DESC_MAGIC.to_bytes(4, 'little')
    img[0x30:0x50] = version.encode().ljust(32, b'\0')
    body = b'KVIBUILD:%d:' % build if marker else b''
    img[0x100:0x100 + len(body)] = body
    return bytes(img)


C = r'''
#include "ota_vi_core.h"
#include <assert.h>
#include <dirent.h>
#include <openssl/bn.h>
#include <openssl/ec.h>
#include <openssl/ecdsa.h>
#include <openssl/obj_mac.h>
#include <openssl/sha.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int osl_verify(const uint8_t pub[65], const uint8_t *msg, size_t len, const uint8_t sig[64]) {
    EC_KEY *k = EC_KEY_new_by_curve_name(NID_X9_62_prime256v1);
    if (!k || !EC_KEY_oct2key(k, pub, 65, NULL)) { EC_KEY_free(k); return -1; }
    unsigned char d[32]; SHA256(msg, len, d);
    ECDSA_SIG *s = ECDSA_SIG_new();
    ECDSA_SIG_set0(s, BN_bin2bn(sig, 32, NULL), BN_bin2bn(sig + 32, 32, NULL));
    int ok = ECDSA_do_verify(d, 32, s, k);
    ECDSA_SIG_free(s); EC_KEY_free(k);
    return ok == 1 ? 0 : -1;
}
static size_t slurp(const char *dir, const char *name, uint8_t *buf, size_t cap) {
    char path[600]; snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb"); assert(f);
    size_t n = fread(buf, 1, cap, f); fclose(f); return n;
}
static ota_vi_manifest_t parse_ok(const char *s) {
    ota_vi_manifest_t m; assert(ota_vi_manifest_parse(s, strlen(s), &m) == OTA_VI_OK); return m;
}
#define SHA64 "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
#define MAN(extra) "{\"v\":1,\"board\":\"metalio47\",\"profile\":\"vi\",\"version\":\"0.3.3-rc118\",\"build\":2612081530,\"size\":4096,\"sha256\":\"" SHA64 "\",\"url\":\"fw/metalio47-vi-2612081530.bin\"" extra "}"

int main(int argc, char **argv) {
    assert(argc == 2);
    const char *dir = argv[1];
    static uint8_t man[8192], sigtxt[512], pub[65], wrongpub[65], zero[65] = {0};
    size_t mlen = slurp(dir, "manifest.json", man, sizeof man);
    size_t slen = slurp(dir, "manifest.sig", sigtxt, sizeof sigtxt);
    assert(slurp(dir, "pub.bin", pub, 65) == 65 && slurp(dir, "wrongpub.bin", wrongpub, 65) == 65);

    /* ---- signature ---- */
    assert(ota_vi_verify(pub, man, mlen, (char *)sigtxt, slen, osl_verify) == OTA_VI_OK);
    assert(ota_vi_verify(wrongpub, man, mlen, (char *)sigtxt, slen, osl_verify) == OTA_VI_E_SIG);
    assert(ota_vi_verify(zero, man, mlen, (char *)sigtxt, slen, osl_verify) == OTA_VI_E_NOKEY);       /* placeholder key refuses */
    for (size_t i = 0; i < mlen; i += 7) { man[i] ^= 1; assert(ota_vi_verify(pub, man, mlen, (char *)sigtxt, slen, osl_verify) == OTA_VI_E_SIG); man[i] ^= 1; }
    assert(ota_vi_verify(pub, man, mlen - 1, (char *)sigtxt, slen, osl_verify) == OTA_VI_E_SIG);        /* truncated manifest */
    for (size_t i = 0; i < 128; i += 5) { char o = (char)sigtxt[i]; sigtxt[i] = o == '0' ? '1' : '0'; assert(ota_vi_verify(pub, man, mlen, (char *)sigtxt, slen, osl_verify) == OTA_VI_E_SIG); sigtxt[i] = (uint8_t)o; }
    assert(ota_vi_verify(pub, man, mlen, (char *)sigtxt, 127, osl_verify) == OTA_VI_E_SIG);            /* short */
    assert(ota_vi_verify(pub, man, mlen, "zz", 2, osl_verify) == OTA_VI_E_SIG);
    { char nothex[129]; memset(nothex, 'g', 128); nothex[128] = 0; assert(ota_vi_verify(pub, man, mlen, nothex, 128, osl_verify) == OTA_VI_E_SIG); }
    assert(ota_vi_verify(pub, man, mlen, (char *)sigtxt, slen, NULL) == OTA_VI_E_ARG);
    /* every signed case made by the Python signer (r/s with leading zeros included) verifies, and a manifest swapped between cases does not */
    int cases = 0; char prev_name[300] = "";
    for (int i = 0; i < 60; ++i) {
        char jn[40], sn[40]; snprintf(jn, sizeof jn, "case%d.json", i); snprintf(sn, sizeof sn, "case%d.sig", i);
        static uint8_t cj[8192], cs[512];
        size_t cl = slurp(dir, jn, cj, sizeof cj), cn = slurp(dir, sn, cs, sizeof cs);
        assert(ota_vi_verify(pub, cj, cl, (char *)cs, cn, osl_verify) == OTA_VI_OK);
        if (prev_name[0]) assert(ota_vi_verify(pub, cj, cl, prev_name, strlen(prev_name), osl_verify) == OTA_VI_E_SIG);
        snprintf(prev_name, sizeof prev_name, "%.*s", (int)cn, (char *)cs); ++cases;
    }
    assert(cases == 60);

    /* ---- the real manifest from the Python builder ---- */
    ota_vi_manifest_t m; assert(ota_vi_manifest_parse((char *)man, mlen, &m) == OTA_VI_OK);
    assert(m.build == 2612081530u && m.size == 4096 && !strcmp(m.board, "metalio47") && !strcmp(m.profile, "vi"));
    assert(!strcmp(m.version, "0.3.3-rc118") && ota_vi_path_ok(m.path) && strlen(m.sha256) == 64 && m.min_build == 0);
    assert(!strcmp(m.notes, "Sửa lỗi A; thêm \"B\"\nDòng 2"));

    /* ---- manifest rejects ---- */
    ota_vi_manifest_t t;
    assert(parse_ok(MAN("")).build == 2612081530u);
    assert(parse_ok(MAN(",\"minBuild\":2612000000")).min_build == 2612000000u);
    assert(parse_ok(MAN(",\"future\":\"x\",\"n\":3")).build == 2612081530u);                           /* unknown keys ignored */
    assert(parse_ok(MAN(",\"notes\":\"a\\nb\\\"c\\\\d\\/e\"")).notes[1] == '\n');
    static const char *const bad[] = {
        "", "{}", "[]", "null", "{\"v\":1", MAN("") " x", MAN("") "{}",
        "{\"v\":2,\"board\":\"metalio47\",\"profile\":\"vi\",\"version\":\"1\",\"build\":1,\"size\":4096,\"sha256\":\"" SHA64 "\",\"url\":\"fw/a.bin\"}",
        MAN(",\"v\":1"),                                                         /* duplicate key */
        MAN(",\"build\":2"),
        MAN(",\"notes\":\"bad \\u00e9\""),                                        /* \u escapes not accepted */
        MAN(",\"minBuild\":\"5\""),                                               /* wrong type */
        MAN(",\"x\":[1]"), MAN(",\"x\":{\"a\":1}"), MAN(",\"x\":true"),
        "{\"v\":1,\"board\":\"metalio47\",\"profile\":\"vi\",\"version\":\"1\",\"build\":0,\"size\":4096,\"sha256\":\"" SHA64 "\",\"url\":\"fw/a.bin\"}",
        "{\"v\":1,\"board\":\"metalio47\",\"profile\":\"vi\",\"version\":\"1\",\"build\":1,\"size\":10,\"sha256\":\"" SHA64 "\",\"url\":\"fw/a.bin\"}",
        "{\"v\":1,\"board\":\"metalio47\",\"profile\":\"vi\",\"version\":\"1\",\"build\":1,\"size\":5242881,\"sha256\":\"" SHA64 "\",\"url\":\"fw/a.bin\"}",
        "{\"v\":1,\"board\":\"metalio47\",\"profile\":\"vi\",\"version\":\"1\",\"build\":1,\"size\":4096,\"sha256\":\"abc\",\"url\":\"fw/a.bin\"}",
        "{\"v\":1,\"board\":\"metalio47\",\"profile\":\"vi\",\"version\":\"1\",\"build\":1,\"size\":4096,\"sha256\":\"" SHA64 "\",\"url\":\"https://evil.example/a.bin\"}",
        "{\"v\":1,\"board\":\"metalio47\",\"profile\":\"vi\",\"version\":\"1\",\"build\":1,\"size\":4096,\"sha256\":\"" SHA64 "\",\"url\":\"fw/../a.bin\"}",
        "{\"v\":1,\"board\":\"metalio47\",\"profile\":\"vi\",\"version\":\"1\",\"build\":1,\"size\":4096,\"sha256\":\"" SHA64 "\",\"url\":\"fw/a/b.bin\"}",
        "{\"v\":1,\"board\":\"metalio47\",\"profile\":\"vi\",\"version\":\"1\",\"build\":1,\"size\":4096,\"sha256\":\"" SHA64 "\",\"url\":\"/fw/a.bin\"}",
        "{\"v\":1,\"board\":\"metalio47\",\"profile\":\"vi\",\"version\":\"1\",\"build\":4294967296,\"size\":4096,\"sha256\":\"" SHA64 "\",\"url\":\"fw/a.bin\"}",
        "{\"v\":1,\"board\":\"metalio47\",\"profile\":\"vi\",\"version\":\"1\",\"build\":01,\"size\":4096,\"sha256\":\"" SHA64 "\",\"url\":\"fw/a.bin\"}",
        "{\"v\":1,\"profile\":\"vi\",\"version\":\"1\",\"build\":1,\"size\":4096,\"sha256\":\"" SHA64 "\",\"url\":\"fw/a.bin\"}",   /* no board */
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        ota_vi_err_t e = ota_vi_manifest_parse(bad[i], strlen(bad[i]), &t);
        if (e != OTA_VI_E_FORMAT) { fprintf(stderr, "bad manifest %zu accepted: %s\n", i, bad[i]); return 1; }
        assert(t.build == 0 && !t.version[0]);                                   /* output wiped on failure */
    }
    assert(ota_vi_manifest_parse(NULL, 1, &t) == OTA_VI_E_ARG);
    { char big[OTA_VI_MANIFEST_MAX + 2]; memset(big, ' ', sizeof big); assert(ota_vi_manifest_parse(big, sizeof big, &t) == OTA_VI_E_FORMAT); }
    { char nul[] = MAN(""); nul[10] = 0; assert(ota_vi_manifest_parse(nul, sizeof nul - 1, &t) == OTA_VI_E_FORMAT); }
    { const char *s = "{\"v\":1,\"board\":\"metalio47\",\"profile\":\"vi\",\"version\":\"1\",\"build\":1,\"size\":4096,\"sha256\":\"ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789\",\"url\":\"fw/a.bin\"}";
      ota_vi_manifest_t up = parse_ok(s); assert(!strncmp(up.sha256, "abcdef", 6)); }                 /* sha is normalised to lower case */

    /* ---- decision: board / profile / build / minBuild ---- */
    bool newer = true; ota_vi_manifest_t d = parse_ok(MAN(""));
    assert(ota_vi_decide(&d, 2612081529u, &newer) == OTA_VI_OK && newer);
    assert(ota_vi_decide(&d, 2612081530u, &newer) == OTA_VI_OK && !newer);                 /* same build = already latest */
    assert(ota_vi_decide(&d, 2612081531u, &newer) == OTA_VI_OK && !newer);                 /* never downgrade */
    assert(ota_vi_decide(&d, 0, &newer) == OTA_VI_OK && newer);
    strcpy(d.board, "pico"); assert(ota_vi_decide(&d, 1, &newer) == OTA_VI_E_BOARD && !newer);
    strcpy(d.board, "metalio47"); strcpy(d.profile, "stock"); assert(ota_vi_decide(&d, 1, &newer) == OTA_VI_E_PROFILE);
    strcpy(d.profile, "vi"); d.min_build = 2612000000u;
    assert(ota_vi_decide(&d, 2611999999u, &newer) == OTA_VI_E_TOO_OLD && !newer);
    assert(ota_vi_decide(&d, 2612000000u, &newer) == OTA_VI_OK && newer);
    assert(ota_vi_decide(NULL, 1, &newer) == OTA_VI_E_ARG);

    /* ---- SHA: a different image (or a flipped digit) is rejected ---- */
    uint8_t digest[32], img[8192];
    size_t il = slurp(dir, "image.bin", img, sizeof img); (void)il;
    uint8_t other[32]; slurp(dir, "image.sha256.bin", digest, 32); memcpy(other, digest, 32); other[31] ^= 1;
    char hex[65], up[65]; for (int i = 0; i < 32; ++i) snprintf(hex + i * 2, 3, "%02x", digest[i]);
    for (int i = 0; i < 65; ++i) up[i] = (char)((hex[i] >= 'a' && hex[i] <= 'f') ? hex[i] - 32 : hex[i]);
    assert(ota_vi_sha_equal(digest, hex) && ota_vi_sha_equal(digest, up) && !ota_vi_sha_equal(other, hex));
    assert(!ota_vi_sha_equal(digest, "") && !ota_vi_sha_equal(digest, "zz") && !ota_vi_sha_equal(digest, NULL));
    { char bad63[65]; memcpy(bad63, hex, 65); bad63[63] = 'g'; assert(!ota_vi_sha_equal(digest, bad63)); }

    /* ---- ota.txt import parsing ---- */
    ota_vi_channel_t ch;
    const char *good = "url=https://ota.example.workers.dev\ntoken=" "SECRETTOKEN0123456789abcdef" "\n";
    assert(ota_vi_channel_parse(good, strlen(good), &ch) == OTA_VI_OK && !strcmp(ch.url, "https://ota.example.workers.dev") && !strcmp(ch.token, "SECRETTOKEN0123456789abcdef"));
    const char *crlf = "\xEF\xBB\xBF# comment\r\n\r\n  url = https://a.example/ota/ \r\ntoken=SECRETTOKEN0123456789abcdef\r\n";
    assert(ota_vi_channel_parse(crlf, strlen(crlf), &ch) == OTA_VI_E_FORMAT);           /* "url " (space before =) is an unknown key */
    const char *crlf2 = "\xEF\xBB\xBF# comment\r\n\r\n  url=https://a.example/ota/  \r\ntoken=SECRETTOKEN0123456789abcdef\r\n";
    assert(ota_vi_channel_parse(crlf2, strlen(crlf2), &ch) == OTA_VI_OK && !strcmp(ch.url, "https://a.example/ota"));   /* BOM, CRLF, comment, trailing slash */
    const char *notail = "url=https://a.example\ntoken=SECRETTOKEN0123456789abcdef";   /* no final newline */
    assert(ota_vi_channel_parse(notail, strlen(notail), &ch) == OTA_VI_OK);
    static const struct { const char *text; ota_vi_err_t err; } ch_bad[] = {
        {"url=http://a.example\ntoken=SECRETTOKEN0123456789abcdef\n", OTA_VI_E_URL},
        {"url=https://user:pw@a.example\ntoken=SECRETTOKEN0123456789abcdef\n", OTA_VI_E_URL},
        {"url=https://a.example/?k=v\ntoken=SECRETTOKEN0123456789abcdef\n", OTA_VI_E_URL},
        {"url=https://a.example/#x\ntoken=SECRETTOKEN0123456789abcdef\n", OTA_VI_E_URL},
        {"url=https://\ntoken=SECRETTOKEN0123456789abcdef\n", OTA_VI_E_URL},
        {"url=https:///x\ntoken=SECRETTOKEN0123456789abcdef\n", OTA_VI_E_URL},
        {"url=https://a b.example\ntoken=SECRETTOKEN0123456789abcdef\n", OTA_VI_E_URL},
        {"token=SECRETTOKEN0123456789abcdef\n", OTA_VI_E_URL},
        {"url=https://a.example\n", OTA_VI_E_TOKEN},
        {"url=https://a.example\ntoken=short\n", OTA_VI_E_TOKEN},
        {"url=https://a.example\ntoken=SECRETTOKEN 0123456789abcdef\n", OTA_VI_E_TOKEN},
        {"url=https://a.example\nurl=https://b.example\ntoken=SECRETTOKEN0123456789abcdef\n", OTA_VI_E_URL},
        {"url=https://a.example\ntoken=SECRETTOKEN0123456789abcdef\ntoken=SECRETTOKEN0123456789abcdeg\n", OTA_VI_E_TOKEN},
        {"url=https://a.example\ntoken=SECRETTOKEN0123456789abcdef\nextra=1\n", OTA_VI_E_FORMAT},
        {"url=https://a.example\njunk line\ntoken=SECRETTOKEN0123456789abcdef\n", OTA_VI_E_FORMAT},
        {"", OTA_VI_E_URL},
    };
    for (size_t i = 0; i < sizeof ch_bad / sizeof ch_bad[0]; ++i) {
        ota_vi_err_t e = ota_vi_channel_parse(ch_bad[i].text, strlen(ch_bad[i].text), &ch);
        if (e != ch_bad[i].err) { fprintf(stderr, "channel case %zu: got %d want %d\n", i, e, ch_bad[i].err); return 1; }
        assert(!ch.url[0] && !ch.token[0]);                                       /* nothing kept on failure */
        const char *txt = ota_vi_err_text(e); assert(!strstr(txt, "SECRETTOKEN"));
    }
    { char long_url[300]; strcpy(long_url, "url=https://"); memset(long_url + 12, 'a', 200); strcpy(long_url + 212, "\ntoken=SECRETTOKEN0123456789abcdef\n");
      assert(ota_vi_channel_parse(long_url, strlen(long_url), &ch) == OTA_VI_E_URL); }
    { char nul2[] = "url=https://a.example\ntoken=SECRETTOKEN0123456789abcdef\n"; nul2[3] = 0; assert(ota_vi_channel_parse(nul2, sizeof nul2 - 1, &ch) == OTA_VI_E_FORMAT); }

    /* ---- url helpers ---- */
    char out[300];
    assert(ota_vi_join("https://a.example/ota", "manifest.json", out, sizeof out) && !strcmp(out, "https://a.example/ota/manifest.json"));
    assert(!ota_vi_join("https://a.example", "manifest.json", out, 20));
    ota_vi_url_host("https://ota.example.workers.dev:8443/x/y", out, sizeof out); assert(!strcmp(out, "ota.example.workers.dev:8443"));
    ota_vi_url_host("http://x", out, sizeof out); assert(!out[0]);
    assert(ota_vi_path_ok("fw/metalio47-vi-1.bin") && !ota_vi_path_ok("fw/.bin/") && !ota_vi_path_ok("manifest.json") && !ota_vi_path_ok("fw/a.BIN") && !ota_vi_path_ok("fw/a b.bin"));
    for (int e = 0; e <= OTA_VI_E_SHA; ++e) assert(ota_vi_err_text((ota_vi_err_t)e)[0]);
    puts("ok");
    return 0;
}
'''


def run():
    prefixes = [os.environ.get('OPENSSL_PREFIX', '')] + ['/opt/homebrew/opt/openssl@3', '/usr/local/opt/openssl@3', '/usr']
    prefix = next((p for p in prefixes if p and Path(p, 'include/openssl/ec.h').is_file()), None)
    assert prefix, 'OpenSSL 3 headers not found (set OPENSSL_PREFIX)'
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        for name in ('key', 'wrong'):
            subprocess.run(['openssl', 'ecparam', '-name', 'prime256v1', '-genkey', '-noout', '-out', str(d / (name + '.pem'))],
                           check=True, capture_output=True)
        pub, wrong = sign.pub_point(d / 'key.pem'), sign.pub_point(d / 'wrong.pem')
        (d / 'pub.bin').write_bytes(pub); (d / 'wrongpub.bin').write_bytes(wrong)
        img = fake_image(2612081530)
        (d / 'image.bin').write_bytes(img); (d / 'image.sha256.bin').write_bytes(hashlib.sha256(img).digest())
        notes = 'Sửa lỗi A; thêm "B"\nDòng 2'
        manifest = sign.build_manifest(img, notes)
        (d / 'manifest.json').write_bytes(manifest)
        (d / 'manifest.sig').write_text(sign.sign_hex(d / 'key.pem', manifest) + '\n')
        for i in range(60):   # varied lengths so r/s with leading zero bytes and high bits all occur
            body = sign.build_manifest(fake_image(2600000000 + i), 'ghi chú %d ' % i + 'x' * (i * 5))
            (d / ('case%d.json' % i)).write_bytes(body)
            (d / ('case%d.sig' % i)).write_text(sign.sign_hex(d / 'key.pem', body) + '\n')
        # DER -> raw conversion on hand-made values: short r, short s, leading zero padding for the high bit
        der = bytes([0x30, 0x08, 0x02, 0x02, 0x00, 0x80, 0x02, 0x02, 0x00, 0xFF])
        assert sign.der_to_raw(der) == (b'\0' * 31 + b'\x80') + (b'\0' * 31 + b'\xff')
        # image marker / descriptor rules
        assert sign.image_info(img) == ('0.3.3-rc118', 2612081530)
        for bad in (fake_image(5, marker=False), img + b'KVIBUILD:7:', b'\0' + img[1:], img[:0x20] + b'\0' * 4 + img[0x24:]):
            try:
                sign.image_info(bad); raise SystemExit('image_info accepted a bad image')
            except AssertionError:
                pass
        try:
            sign.image_info(img + bytes(sign.IMAGE_MAX)); raise SystemExit('oversize image accepted')
        except AssertionError:
            pass
        # public key header matches the key and has 65 bytes
        text = sign.header_text(pub)
        assert bytes(int(x, 16) for x in re.findall(r'0x([0-9a-f]{2})', text)) == pub
        committed = (ROOT / 'main/ota_vi/ota_pubkey.h').read_text()
        raw = bytes(int(x, 16) for x in re.findall(r'0x([0-9a-f]{2})', committed))
        assert len(raw) == 65 and (raw == b'\0' * 65 or raw[0] == 4), 'ota_pubkey.h must be the zero placeholder or a real point'
        # build and run the C core
        src = d / 't.c'; src.write_text(C)
        exe = d / 't'
        subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-Wno-deprecated-declarations', '-fsanitize=address,undefined', '-g',
                        '-I' + str(ROOT / 'main/ota_vi'), '-I' + prefix + '/include', str(src), str(ROOT / 'main/ota_vi/ota_vi_core.c'),
                        '-L' + prefix + '/lib', '-lcrypto', '-Wl,-rpath,' + prefix + '/lib', '-o', str(exe)], check=True)
        res = subprocess.run([str(exe), str(d)], capture_output=True, text=True)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', (res.stdout + res.stderr)[-3000:]
        assert TOKEN not in res.stdout + res.stderr
    # the token must never reach a log: no log/print call in the channel code or in the vi parts of ota_online.c mentions it
    files = [Path(p) for p in glob.glob(str(ROOT / 'main/ota_vi/*.c'))] + [ROOT / 'boards/metalio47/src/main/ota_online.c']
    for f in files:
        for n, line in enumerate(f.read_text().splitlines(), 1):
            if re.search(r'ESP_LOG[EWIDV]|printf\s*\(|puts\s*\(', line) and not re.search(r'snprintf', line) and re.search(r'token|Bearer|s_vi_auth|ch\.|ch->', line, re.I):
                raise SystemExit('%s:%d logs something token-like: %s' % (f.name, n, line.strip()))
    # the UI never prints the token either: status line uses ota_vi_channel_host() only
    ui = (ROOT / 'main/apps/app_device_settings.c').read_text()
    assert 'ota_vi_channel_host' in ui and 'ota_vi_channel_load' not in ui
    print('PASS: own OTA channel: ota.txt import, manifest, ECDSA P-256 signature, build/board/profile decision, SHA reject, build marker, no token in logs')


if __name__ == '__main__':
    run()
