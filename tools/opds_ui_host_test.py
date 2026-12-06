#!/usr/bin/env python3
"""vi profile wave 4b: pure helpers of the OPDS library page (main/opds/opds_ui.c): bounded back stack (oldest
dropped when full, pop order, over-long URL refused), catalog form validation (name, http(s) URL with a host, no
spaces, password needs a user, credentials only over https), whitespace trim, Vietnamese size labels."""
import subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent

C = r'''
#include "opds_ui.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define OK(n,u,us,p) assert(opds_form_check(n,u,us,p,256) == NULL)
#define BAD(n,u,us,p,frag) do { const char *m = opds_form_check(n,u,us,p,256); assert(m && strstr(m, frag)); } while (0)
int main(void) {
    static opds_back_t b; char url[OPDS_URL_MAX], big[OPDS_URL_MAX + 4];
    opds_back_clear(&b);
    assert(!opds_back_pop(&b, url, sizeof url));
    assert(!opds_back_push(&b, "")); assert(b.count == 0);
    memset(big, 'a', sizeof big - 1); big[sizeof big - 1] = 0;
    assert(!opds_back_push(&b, big)); assert(b.count == 0);
    for (int i = 0; i < OPDS_BACK_DEPTH + 3; ++i) { char u[32]; snprintf(u, sizeof u, "https://x/%d", i); assert(opds_back_push(&b, u)); }
    assert(b.count == OPDS_BACK_DEPTH);
    for (int i = OPDS_BACK_DEPTH + 2; i >= 3; --i) { char want[32]; snprintf(want, sizeof want, "https://x/%d", i);
        assert(opds_back_pop(&b, url, sizeof url)); assert(!strcmp(url, want)); }
    assert(!opds_back_pop(&b, url, sizeof url));
    opds_back_push(&b, "https://example.org/opds");
    char tiny[8]; assert(!opds_back_pop(&b, tiny, sizeof tiny)); assert(b.count == 1);

    char t[32] = "  \tTh\xc6\xb0 vi\xe1\xbb\x87n \n"; opds_trim(t); assert(!strcmp(t, "Th\xc6\xb0 vi\xe1\xbb\x87n"));
    char e[4] = "   "; opds_trim(e); assert(!e[0]);

    OK("Kho", "https://khosach.mnd.vn/api/opds", "", "");
    OK("Mac", "http://192.168.0.11:8080/opds", "", "");
    OK("Calibre", "HTTPS://host:8080/opds", "me", "secret");
    OK("Calibre", "https://host/opds", "me", "");
    BAD("", "https://a/b", "", "", "tên");
    BAD("x", "ftp://a/b", "", "", "http");
    BAD("x", "khosach.mnd.vn", "", "", "http");
    BAD("x", "https://", "", "", "máy chủ");
    BAD("x", "https:///opds", "", "", "máy chủ");
    BAD("x", "https://a b/opds", "", "", "dấu cách");
    BAD("x", "https://a/b", "", "pw", "tên đăng nhập");
    BAD("x", "http://a/b", "me", "pw", "https");
    char longurl[300] = "https://a/"; memset(longurl + 10, 'b', 280); longurl[290] = 0;
    BAD("x", longurl, "", "", "dài");

    char s[16];
    opds_format_size(0, s, sizeof s); assert(!s[0]);
    opds_format_size(1, s, sizeof s); assert(!strcmp(s, "1 KB"));
    opds_format_size(348160, s, sizeof s); assert(!strcmp(s, "340 KB"));
    opds_format_size(1258291, s, sizeof s); assert(!strcmp(s, "1,2 MB"));
    opds_format_size(52428800, s, sizeof s); assert(!strcmp(s, "50,0 MB"));
    puts("ok");
    return 0;
}
'''

def run():
    with tempfile.TemporaryDirectory() as d:
        src = Path(d) / 't.c'; src.write_text(C)
        subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-g',
                        '-I' + str(ROOT / 'main/opds'), str(src), str(ROOT / 'main/opds/opds_ui.c'),
                        str(ROOT / 'main/opds/opds_parse.c'), '-o', str(Path(d) / 't')], check=True)
        res = subprocess.run([str(Path(d) / 't')], capture_output=True, text=True)
        assert res.returncode == 0 and res.stdout.strip() == 'ok', res.stderr[-2000:]
    print('PASS: OPDS page helpers: back stack, form validation, trim, size labels')

if __name__ == '__main__':
    run()
