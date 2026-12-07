#!/usr/bin/env python3
"""vi profile wave 6a: KOSync core (main/kosync/). MD5 vectors, KOReader partial-MD5 document id against an
independent Python implementation on generated files (sizes around every sampling offset), filename id, progress
JSON build/parse (fixtures in tools/fixtures/kosync/), chapter + percentage mapping, account/URL rules (the key
never goes over http:// to a public host) and the client over a fake transport (headers, status mapping)."""
import hashlib, subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
FIX = ROOT / 'tools/fixtures/kosync'

def koreader_partial_md5(data: bytes) -> str:
    """KOReader util.partialMD5: 1024 bytes at 0 and at 1024 << 2i (i = 0..10), stop at the first empty read."""
    h = hashlib.md5()
    for i in range(-1, 11):
        off = 0 if i < 0 else 1024 << (2 * i)
        chunk = data[off:off + 1024]
        if not chunk:
            break
        h.update(chunk)
    return h.hexdigest()

def blob(n: int) -> bytes:
    return bytes((i * 7 + i // 251) % 256 for i in range(n))

C = r'''
#include "kosync_client.h"
#include "kosync_http.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- fake transport ---- */
static int g_calls, g_status; static const char *g_body = "";
static char g_method[8], g_url[300], g_req_body[800]; static char g_hv[6][2][130]; static size_t g_hn;
int kosync_http_do(kosync_req_t *r) {
    ++g_calls;
    snprintf(g_method, sizeof g_method, "%s", r->method); snprintf(g_url, sizeof g_url, "%s", r->url);
    snprintf(g_req_body, sizeof g_req_body, "%s", r->body ? r->body : "");
    g_hn = r->header_count;
    for (size_t i = 0; i < r->header_count && i < 6; ++i) {
        snprintf(g_hv[i][0], 130, "%s", r->headers[i].name); snprintf(g_hv[i][1], 130, "%s", r->headers[i].value);
    }
    snprintf(r->resp, r->resp_cap, "%s", g_body); r->resp_len = strlen(r->resp);
    return g_status;
}
static const char *hdr(const char *name) { for (size_t i = 0; i < g_hn; ++i) if (!strcmp(g_hv[i][0], name)) return g_hv[i][1]; return NULL; }
static void script(int status, const char *body) { g_status = status; g_body = body; g_calls = 0; }

static char *slurp(const char *path) {
    FILE *f = fopen(path, "rb"); assert(f);
    static char buf[4096]; size_t n = fread(buf, 1, sizeof buf - 1, f); buf[n] = 0; fclose(f); return buf;
}
/* layout fixture: 4 chapters */
static const uint32_t STARTS[4] = {0, 1000, 3000, 3500};
static uint32_t start_of(void *ctx, uint32_t ch) { (void)ctx; return STARTS[ch]; }

int main(int argc, char **argv) {
    assert(argc == 3);
    const char *dir = argv[1], *cases = argv[2];
    char hex[33]; kosync_md5_t m;

    /* MD5 vectors (RFC 1321 + well known) */
    kosync_md5_string("", hex); assert(!strcmp(hex, "d41d8cd98f00b204e9800998ecf8427e"));
    kosync_md5_string("abc", hex); assert(!strcmp(hex, "900150983cd24fb0d6963f7d28e17f72"));
    kosync_md5_string("The quick brown fox jumps over the lazy dog", hex); assert(!strcmp(hex, "9e107d9d372bb6826bd81d3542a419d6"));
    kosync_md5_string("12345678901234567890123456789012345678901234567890123456789012345678901234567890", hex);
    assert(!strcmp(hex, "57edf4a22be3c955ac49da2e2107b67a"));
    kosync_md5_init(&m); for (int i = 0; i < 1000000; ++i) kosync_md5_update(&m, "a", 1); kosync_md5_hex(&m, hex);
    assert(!strcmp(hex, "7707d6ae4e027c70eea2a935c2296f21"));             /* byte-wise feed crosses every buffer state */
    kosync_md5_string("55 bytes-55 bytes-55 bytes-55 bytes-55 bytes-55 bytes-", hex); /* padding edge: 55/56/64 bytes */
    char fix[400]; snprintf(fix, sizeof fix, "%s/abc.txt", dir);
    assert(kosync_doc_id_content(fix, hex) && !strcmp(hex, "900150983cd24fb0d6963f7d28e17f72"));

    /* document ids: "<path> <expected>" lines written by the test from an independent implementation */
    FILE *cf = fopen(cases, "r"); assert(cf);
    char path[400], want[40]; int n = 0;
    while (fscanf(cf, "%399s %39s", path, want) == 2) { assert(kosync_doc_id_content(path, hex)); assert(!strcmp(hex, want)); ++n; }
    fclose(cf); assert(n >= 8);
    assert(!kosync_doc_id_content("/nonexistent/file.epub", hex));
    assert(kosync_doc_id_filename("/sdcard/books/abc.epub", hex)); kosync_md5_string("abc.epub", want); assert(!strcmp(hex, want));
    assert(kosync_doc_id_filename("plain.txt", hex)); kosync_md5_string("plain.txt", want); assert(!strcmp(hex, want));
    assert(!kosync_doc_id_filename("/sdcard/books/", hex));
    assert(kosync_doc_id_valid("0123456789abcdefABCDEF0123456789") && !kosync_doc_id_valid("xyz") && !kosync_doc_id_valid("0123456789abcdef0123456789abcdeg"));

    /* URL + account rules */
    assert(kosync_url_valid("https://sync.koreader.rocks", 160) && kosync_url_valid("http://192.168.0.11:8080/x", 160));
    assert(!kosync_url_valid("ftp://a", 160) && !kosync_url_valid("https://", 160) && !kosync_url_valid("https://a b", 160));
    assert(!kosync_url_valid("http://192.168.0.1@evil.com/", 160) && !kosync_url_valid("https://:80/", 160));
    assert(!kosync_url_valid("https://sync.koreader.rocks", 10));
    assert(kosync_url_key_allowed("https://sync.koreader.rocks") && kosync_url_key_allowed("HTTPS://x.y:8443/z"));
    assert(kosync_url_key_allowed("http://192.168.0.11:8080") && kosync_url_key_allowed("http://10.1.2.3") &&
           kosync_url_key_allowed("http://172.16.0.1/") && kosync_url_key_allowed("http://172.31.255.254") &&
           kosync_url_key_allowed("http://127.0.0.1:5000"));
    assert(!kosync_url_key_allowed("http://sync.koreader.rocks") && !kosync_url_key_allowed("http://8.8.8.8") &&
           !kosync_url_key_allowed("http://172.32.0.1") && !kosync_url_key_allowed("http://192.169.0.1") &&
           !kosync_url_key_allowed("http://192.168.0.256") && !kosync_url_key_allowed("http://192.168.0") &&
           !kosync_url_key_allowed("http://localhost:5000") && !kosync_url_key_allowed("http://192.168.0.1.evil.com") &&
           !kosync_url_key_allowed("http://010.0.0.1") && !kosync_url_key_allowed("http://192.168.0.1@evil.com") &&
           !kosync_url_key_allowed("http://192.168.0.1:80a") && !kosync_url_key_allowed("ftp://192.168.0.1"));
    char u[64] = "  https://x.org///  "; kosync_url_normalize(u); assert(!strcmp(u, "https://x.org"));
    kosync_cfg_t cfg; kosync_cfg_defaults(&cfg);
    assert(!strcmp(cfg.server, KOSYNC_DEFAULT_SERVER) && !kosync_cfg_has_account(&cfg) && kosync_cfg_check(&cfg));
    snprintf(cfg.user, sizeof cfg.user, "reader"); kosync_md5_string("pw", cfg.key);
    snprintf(cfg.device_id, sizeof cfg.device_id, "00112233445566778899aabbccddeeff");
    assert(kosync_cfg_has_account(&cfg) && !kosync_cfg_check(&cfg));
    assert(strcmp(cfg.key, "pw") && strlen(cfg.key) == 32);                 /* only the md5 is kept */
    kosync_cfg_t bad = cfg; snprintf(bad.user, sizeof bad.user, "a\r\nb"); assert(kosync_cfg_check(&bad));
    bad = cfg; snprintf(bad.key, sizeof bad.key, "nothex"); assert(kosync_cfg_check(&bad) && !kosync_cfg_has_account(&bad));

    /* JSON: build against the fixture, escapes, overflow */
    kosync_progress_t p; memset(&p, 0, sizeof p);
    snprintf(p.progress, sizeof p.progress, "/body/DocFragment[3]/body"); p.percentage = 0.25f;
    snprintf(p.device, sizeof p.device, "Metalio E-Ink"); snprintf(p.device_id, sizeof p.device_id, "00112233445566778899aabbccddeeff");
    char body[700]; snprintf(fix, sizeof fix, "%s/put-body.json", dir); char *want_body = slurp(fix);
    assert(kosync_json_build_progress(body, sizeof body, "0123456789abcdef0123456789abcdef", &p) == strlen(want_body));
    assert(!strcmp(body, want_body));
    kosync_progress_t q; assert(kosync_json_parse_progress(body, strlen(body), &q));
    assert(!strcmp(q.progress, p.progress) && fabsf(q.percentage - 0.25f) < 1e-6f && !strcmp(q.device, p.device) && !strcmp(q.device_id, p.device_id));
    snprintf(p.progress, sizeof p.progress, "a\"b\\c\n\x01"); p.percentage = 7.0f;
    assert(kosync_json_build_progress(body, sizeof body, "d", &p));
    assert(strstr(body, "a\\\"b\\\\c\\u000a\\u0001") && strstr(body, "\"percentage\":1.000000"));
    assert(kosync_json_parse_progress(body, strlen(body), &q) && !strcmp(q.progress, "a\"b\\c\n\x01") && q.percentage == 1.0f);
    for (size_t cap = 1; cap < 40; ++cap) assert(kosync_json_build_progress(body, cap, "d", &p) == 0);   /* never overruns */
    p.percentage = NAN; assert(kosync_json_build_progress(body, sizeof body, "d", &p) && strstr(body, "\"percentage\":0.000000"));

    /* JSON: parse the server fixture (nested values, unicode escape, quotes in strings, extra keys) */
    snprintf(fix, sizeof fix, "%s/server-progress.json", dir); char *srv = slurp(fix);
    assert(kosync_json_parse_progress(srv, strlen(srv), &q));
    assert(!strcmp(q.progress, "/body/DocFragment[7]/body/div/p[12]/text().53") && fabsf(q.percentage - 0.4217f) < 1e-6f);
    assert(!strcmp(q.device, "PocketBook \"Verse\"") && !strcmp(q.device_id, "A1B2C3D4E5F60718293A4B5C6D7E8F90") && q.timestamp == 1764000000);
    assert(!kosync_json_parse_progress("{}", 2, &q) && !kosync_json_parse_progress("", 0, &q) && !kosync_json_parse_progress("[1]", 3, &q));
    assert(!kosync_json_parse_progress("{\"progress\":\"abc", 16, &q) && !kosync_json_parse_progress("{\"progress\" \"x\"}", 15, &q));
    assert(kosync_json_parse_progress("{\"percentage\":-3}", 17, &q) && q.percentage == 0.0f);
    assert(kosync_json_parse_progress("{\"percentage\":0.5e0,\"junk\":[1,{\"a\":\"]\"}]}", 41, &q) && q.percentage == 0.5f);
    char longp[400]; memset(longp, 'x', sizeof longp); memcpy(longp, "{\"progress\":\"", 13); memcpy(longp + 380, "\"}", 3);
    assert(kosync_json_parse_progress(longp, strlen(longp), &q) && strlen(q.progress) == sizeof q.progress - 1);   /* truncated, not overrun */

    /* mapping */
    kosync_layout_t L = {4, 6000, start_of, NULL}; char xp[64]; float pct; uint32_t ch, off; bool fx;
    assert(kosync_to_remote(&L, 1, 500, xp, sizeof xp, &pct)); assert(!strcmp(xp, "/body/DocFragment[2]/body") && fabsf(pct - 0.25f) < 1e-6f);
    assert(kosync_to_remote(&L, 0, 0, xp, sizeof xp, &pct) && !strcmp(xp, "/body/DocFragment[1]/body") && pct == 0.0f);
    assert(kosync_to_remote(&L, 1, 99999, xp, sizeof xp, &pct) && fabsf(pct - 0.5f) < 1e-6f);      /* offset clamped to the chapter */
    assert(kosync_to_remote(&L, 3, 2500, xp, sizeof xp, &pct) && pct == 1.0f);
    assert(!kosync_to_remote(&L, 4, 0, xp, sizeof xp, &pct) && !kosync_to_remote(&L, 1, 0, xp, 5, &pct));
    assert(kosync_from_remote(&L, "/body/DocFragment[2]/body", 0.25f, &ch, &off, &fx) && ch == 1 && off == 500 && fx);
    assert(kosync_from_remote(&L, "/body/DocFragment[3]/body/p[4]/text().9", 0.1f, &ch, &off, &fx) && ch == 2 && off == 0 && fx);  /* pct elsewhere: chapter start */
    assert(kosync_from_remote(&L, "", 0.75f, &ch, &off, &fx) && ch == 3 && off == 1000 && !fx);
    assert(kosync_from_remote(&L, NULL, 0.0f, &ch, &off, NULL) && ch == 0 && off == 0);
    assert(kosync_from_remote(&L, "/body/DocFragment[9]/body", 0.55f, &ch, &off, &fx) && ch == 2 && off == 300 && !fx);   /* out of range: percentage */
    assert(kosync_from_remote(&L, "/body/DocFragment[0]/body", 0.0f, &ch, &off, &fx) && ch == 0 && !fx);
    assert(kosync_from_remote(&L, "/body/DocFragment[x]/body", 0.5f, &ch, &off, &fx) && ch == 2 && !fx);
    assert(kosync_from_remote(&L, "", 1.0f, &ch, &off, NULL) && ch == 3 && off == 2499);
    assert(kosync_from_remote(&L, "", NAN, &ch, &off, NULL) && ch == 0 && off == 0);
    assert(kosync_from_remote(&L, "", 5.0f, &ch, &off, NULL) && ch == 3 && off == 2499);
    kosync_layout_t one = {1, 800, start_of, NULL};                    /* TXT: one chapter */
    assert(kosync_to_remote(&one, 0, 200, xp, sizeof xp, &pct) && fabsf(pct - 0.25f) < 1e-6f);
    assert(kosync_from_remote(&one, "", 0.5f, &ch, &off, NULL) && ch == 0 && off == 400);
    kosync_layout_t badl = {0, 10, start_of, NULL}; assert(!kosync_from_remote(&badl, "", 0.5f, &ch, &off, NULL));
    badl.chapters = 1; badl.total = 0; assert(!kosync_to_remote(&badl, 0, 0, xp, sizeof xp, &pct));
    assert(kosync_compare(0.5f, 0.5005f) == KOSYNC_SAME && kosync_compare(0.6f, 0.5f) == KOSYNC_LOCAL_AHEAD &&
           kosync_compare(0.4f, 0.5f) == KOSYNC_REMOTE_AHEAD && kosync_compare(NAN, 0.5f) == KOSYNC_SAME);

    /* wave 6b: sync decision, descriptions, doc id by match mode, abs offset split, layout round trip */
    assert(kosync_plan(false, 0.3f, 0.0f, false) == KOSYNC_PLAN_PUSH);                 /* server has nothing: push */
    assert(kosync_plan(true, 0.5f, 0.5005f, false) == KOSYNC_PLAN_SAME);
    assert(kosync_plan(true, 0.6f, 0.5f, false) == KOSYNC_PLAN_PUSH);                  /* ours ahead */
    assert(kosync_plan(true, 0.4f, 0.5f, false) == KOSYNC_PLAN_ASK);                   /* theirs ahead: ask */
    assert(kosync_plan(true, 0.4f, 0.5f, true) == KOSYNC_PLAN_PUSH);                   /* the "remote" is this device: we went back */
    assert(kosync_plan(true, 0.5f, 0.5f, true) == KOSYNC_PLAN_SAME);
    assert(kosync_plan(true, NAN, 0.5f, false) == KOSYNC_PLAN_SAME);
    char dsc[64];
    kosync_describe(12, 2, 0.25f, dsc, sizeof dsc); assert(!strcmp(dsc, "chương 3/12 · 25%"));
    kosync_describe(1, 0, 0.456f, dsc, sizeof dsc); assert(!strcmp(dsc, "46%"));
    kosync_describe(4, 3, 7.0f, dsc, sizeof dsc); assert(!strcmp(dsc, "chương 4/4 · 100%"));
    kosync_describe(4, 0, NAN, dsc, sizeof dsc); assert(!strcmp(dsc, "chương 1/4 · 0%"));
    kosync_describe(4, 0, 0.5f, dsc, 5); assert(strlen(dsc) == 4);                     /* truncates, never overruns */
    assert(kosync_split_abs(&L, 0, &ch, &off) && ch == 0 && off == 0);
    assert(kosync_split_abs(&L, 999, &ch, &off) && ch == 0 && off == 999);
    assert(kosync_split_abs(&L, 1000, &ch, &off) && ch == 1 && off == 0);
    assert(kosync_split_abs(&L, 3499, &ch, &off) && ch == 2 && off == 499);
    assert(kosync_split_abs(&L, 999999, &ch, &off) && ch == 3 && off == 999999 - 3500);
    kosync_layout_t nochap = {0, 10, start_of, NULL}; assert(!kosync_split_abs(&nochap, 0, &ch, &off));
    /* round trip: our (chapter, offset) -> remote -> back lands on the same chapter, within a rounding step */
    for (uint32_t c = 0; c < 4; ++c) {
        uint32_t len = (c + 1 < 4 ? STARTS[c + 1] : 6000) - STARTS[c];
        for (uint32_t o = 0; o < len; o += (len / 7 ? len / 7 : 1)) {
            kosync_progress_t rp; memset(&rp, 0, sizeof rp); float pp;
            assert(kosync_to_remote(&L, c, o, rp.progress, sizeof rp.progress, &pp)); rp.percentage = pp;
            uint32_t c2, o2; bool fx2;
            assert(kosync_from_remote(&L, rp.progress, rp.percentage, &c2, &o2, &fx2) && c2 == c && fx2);
            assert(o2 + 2 >= o && o2 <= o + 2);
        }
    }
    /* TXT-style: one sync chapter, absolute offsets mapped back onto the real chapter table */
    {
        uint32_t c3, o3;
        kosync_layout_t one6 = {1, 6000, start_of, NULL}, real = {4, 6000, start_of, NULL};
        assert(kosync_to_remote(&one6, 0, 4200, xp, sizeof xp, &pct) && !strcmp(xp, "/body/DocFragment[1]/body"));
        assert(kosync_from_remote(&one6, xp, pct, &c3, &o3, NULL) && c3 == 0 && o3 >= 4198 && o3 <= 4202);
        assert(kosync_to_remote(&one6, 0, 3200, xp, sizeof xp, &pct));
        assert(kosync_from_remote(&one6, xp, pct, &c3, &o3, NULL) && o3 == 3200);
        assert(kosync_split_abs(&real, o3, &c3, &o3) && c3 == 2 && o3 == 200);
    }
    kosync_cfg_t dc = cfg; char d1[33], d2[33];
    snprintf(fix, sizeof fix, "%s/abc.txt", dir);
    dc.match = KOSYNC_MATCH_CONTENT; assert(kosync_doc_id(&dc, fix, d1) && !strcmp(d1, "900150983cd24fb0d6963f7d28e17f72"));
    dc.match = KOSYNC_MATCH_FILENAME; assert(kosync_doc_id(&dc, fix, d2));
    kosync_md5_string("abc.txt", d1); assert(!strcmp(d1, d2));
    dc.match = KOSYNC_MATCH_CONTENT; assert(!kosync_doc_id(&dc, "/nonexistent/x.epub", d1));

    /* client over the fake transport */
    const char *doc = "0123456789abcdef0123456789abcdef", *pwmd5 = "098f6bcd4621d373cade4e832627b4f6";   /* md5("test") */
    kosync_md5_string("test", cfg.key); assert(!strcmp(cfg.key, pwmd5));
    snprintf(cfg.server, sizeof cfg.server, "https://sync.example.org"); int http = 0;
    script(200, "{\"authorized\":\"OK\"}"); assert(kosync_auth(&cfg, &http) == KOSYNC_OK && http == 200);
    assert(!strcmp(g_method, "GET") && !strcmp(g_url, "https://sync.example.org/users/auth"));
    assert(!strcmp(hdr("x-auth-user"), "reader") && !strcmp(hdr("x-auth-key"), pwmd5) && !strcmp(hdr("Accept"), "application/vnd.koreader.v1+json"));
    assert(!hdr("Content-Type") && !hdr("Authorization"));
    script(401, ""); assert(kosync_auth(&cfg, &http) == KOSYNC_AUTH && http == 401);
    script(0, ""); assert(kosync_auth(&cfg, &http) == KOSYNC_NETWORK);
    script(302, ""); assert(kosync_auth(&cfg, &http) == KOSYNC_SERVER && g_calls == 1);       /* redirects are not followed */
    script(404, ""); assert(kosync_auth(&cfg, NULL) == KOSYNC_SERVER);
    script(500, ""); assert(kosync_auth(&cfg, NULL) == KOSYNC_SERVER);
    script(204, ""); assert(kosync_auth(&cfg, NULL) == KOSYNC_OK);
    kosync_progress_t g;
    script(200, srv); assert(kosync_get_progress(&cfg, doc, &g) == KOSYNC_OK && !strcmp(g.progress, "/body/DocFragment[7]/body/div/p[12]/text().53"));
    assert(!strcmp(g_url, "https://sync.example.org/syncs/progress/0123456789abcdef0123456789abcdef") && !strcmp(g_method, "GET"));
    script(404, ""); assert(kosync_get_progress(&cfg, doc, &g) == KOSYNC_NOT_FOUND);
    script(204, ""); assert(kosync_get_progress(&cfg, doc, &g) == KOSYNC_NOT_FOUND);
    script(200, " {}"); assert(kosync_get_progress(&cfg, doc, &g) == KOSYNC_NOT_FOUND);
    script(200, "<html>"); assert(kosync_get_progress(&cfg, doc, &g) == KOSYNC_BAD_JSON);
    script(401, ""); assert(kosync_get_progress(&cfg, doc, &g) == KOSYNC_AUTH);
    script(200, ""); assert(kosync_get_progress(&cfg, "../../x", &g) == KOSYNC_BAD_ARG && g_calls == 0);   /* doc id is validated before it enters a URL */
    memset(&p, 0, sizeof p); snprintf(p.progress, sizeof p.progress, "/body/DocFragment[3]/body"); p.percentage = 0.25f;
    script(200, "{}"); assert(kosync_put_progress(&cfg, doc, &p) == KOSYNC_OK);
    assert(!strcmp(g_method, "PUT") && !strcmp(g_url, "https://sync.example.org/syncs/progress") && !strcmp(hdr("Content-Type"), "application/json"));
    assert(!strcmp(g_req_body, "{\"document\":\"0123456789abcdef0123456789abcdef\",\"progress\":\"/body/DocFragment[3]/body\",\"percentage\":0.250000,\"device\":\"Metalio E-Ink\",\"device_id\":\"00112233445566778899aabbccddeeff\"}"));
    assert(strstr(g_req_body, "\"device\":\"Metalio E-Ink\"") && strstr(g_req_body, "\"device_id\":\"00112233445566778899aabbccddeeff\"") &&
           !strstr(g_req_body, "test") && !strstr(g_req_body, pwmd5));            /* neither the password nor the key is in the body */
    script(201, ""); assert(kosync_put_progress(&cfg, doc, &p) == KOSYNC_OK);
    script(204, ""); assert(kosync_put_progress(&cfg, doc, &p) == KOSYNC_OK);
    script(500, ""); assert(kosync_put_progress(&cfg, doc, &p) == KOSYNC_SERVER);
    p.progress[0] = 0; script(200, ""); assert(kosync_put_progress(&cfg, doc, &p) == KOSYNC_BAD_ARG && g_calls == 0);

    /* the key never goes over http:// to a public host: refused before the transport is called */
    snprintf(cfg.server, sizeof cfg.server, "http://sync.example.org"); script(200, "{}");
    assert(kosync_auth(&cfg, NULL) == KOSYNC_URL_REFUSED && g_calls == 0);
    snprintf(p.progress, sizeof p.progress, "/body/DocFragment[1]/body");
    assert(kosync_put_progress(&cfg, doc, &p) == KOSYNC_URL_REFUSED && kosync_get_progress(&cfg, doc, &g) == KOSYNC_URL_REFUSED && g_calls == 0);
    snprintf(cfg.server, sizeof cfg.server, "http://8.8.8.8:5000"); assert(kosync_auth(&cfg, NULL) == KOSYNC_URL_REFUSED && g_calls == 0);
    snprintf(cfg.server, sizeof cfg.server, "http://192.168.0.11:5000"); script(200, "{}");
    assert(kosync_auth(&cfg, NULL) == KOSYNC_OK && g_calls == 1 && !strcmp(g_url, "http://192.168.0.11:5000/users/auth"));
    kosync_cfg_t none; kosync_cfg_defaults(&none); script(200, "{}");
    assert(kosync_auth(&none, NULL) == KOSYNC_NO_ACCOUNT && g_calls == 0);
    for (int e = 0; e <= KOSYNC_BAD_ARG; ++e) assert(kosync_err_text((kosync_err_t)e)[0]);
    puts("ok");
    return 0;
}
'''

def run():
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        cases = []
        for size in (0, 1, 1023, 1024, 1025, 4095, 4096, 5000, 16384, 20000, 70000, 300000, 1048576, 1048576 + 5000, 5000000):
            data = blob(size)
            f = d / f'f{size}.bin'
            f.write_bytes(data)
            cases.append(f'{f} {koreader_partial_md5(data)}')
        (d / 'cases.txt').write_text('\n'.join(cases) + '\n')
        src = d / 't.c'; src.write_text(C)
        subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-g',
                        '-I' + str(ROOT / 'main/kosync'), str(src), str(ROOT / 'main/kosync/kosync_core.c'),
                        str(ROOT / 'main/kosync/kosync_md5.c'), str(ROOT / 'main/kosync/kosync_client.c'),
                        '-lm', '-o', str(d / 't')], check=True)
        res = subprocess.run([str(d / 't'), str(FIX), str(d / 'cases.txt')], capture_output=True, text=True)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', (res.stdout + res.stderr)[-3000:]
    print('PASS: KOSync: md5, KReader doc id, progress JSON, mapping, url/key rules, client over fake transport')

if __name__ == '__main__':
    run()
