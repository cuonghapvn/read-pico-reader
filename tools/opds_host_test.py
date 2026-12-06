#!/usr/bin/env python3
"""vi profile wave 4: OPDS parser and helpers (main/opds/opds_parse.c) on real fixture feeds
(tools/fixtures/opds: khosach.mnd.vn, gutenberg.org, fetched without credentials), fed whole and in tiny
chunks; relative URL resolution; OpenSearch template fill with Vietnamese percent-encoding; safe file names;
credentials only over https; Basic auth base64."""
import re, subprocess, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
FIX = ROOT / 'tools/fixtures/opds'

C = r'''
#include "opds.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static opds_entry_t entries[OPDS_PAGE_ENTRIES];
static char *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb"); assert(f); fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    char *b = malloc(*n + 1); assert(fread(b, 1, *n, f) == *n); fclose(f); b[*n] = 0; return b;
}
static void parse(const char *doc, size_t n, size_t chunk, unsigned cap, opds_feed_t *feed, opds_parser_t *p) {
    feed->entries = entries; feed->capacity = cap; opds_parser_init(p, feed);
    for (size_t i = 0; i < n; i += chunk) opds_parser_feed(p, doc + i, n - i < chunk ? n - i : chunk);
}
static void dump(const char *path) {
    size_t n; char *doc = slurp(path, &n);
    static opds_parser_t p; static opds_feed_t a, b;
    parse(doc, n, n, OPDS_PAGE_ENTRIES, &a, &p);
    printf("FEED|%s|%s|%s|%s|%d|%s|%u|%u\n", a.title, a.next, a.prev, a.search, a.search_template, a.osd_template, a.count, a.skipped);
    for (unsigned i = 0; i < a.count; ++i)
        printf("ENTRY|%s|%s|%s|%s|%d|%u|%.40s\n", entries[i].title, entries[i].author, entries[i].nav, entries[i].acq, entries[i].acq_type, entries[i].acq_length, entries[i].summary);
    /* same result fed in 1-byte and 7-byte chunks */
    static opds_entry_t keep[OPDS_PAGE_ENTRIES]; memcpy(keep, entries, sizeof(keep));
    for (size_t chunk = 1; chunk <= 7; chunk += 6) {
        parse(doc, n, chunk, OPDS_PAGE_ENTRIES, &b, &p);
        assert(!strcmp(a.title, b.title) && !strcmp(a.next, b.next) && !strcmp(a.search, b.search) && a.count == b.count);
        assert(!memcmp(keep, entries, sizeof(keep[0]) * a.count));
    }
    /* entry cap: bounded memory, the rest is only counted */
    parse(doc, n, 64, 5, &b, &p);
    assert(b.count == (a.count < 5 ? a.count : 5) && b.count + b.skipped >= a.count);
    free(doc);
}
#define RES(base, ref, want) do { char o[OPDS_URL_MAX]; assert(opds_url_resolve(base, ref, o, sizeof o)); \
    if (strcmp(o, want)) { fprintf(stderr, "resolve %s + %s = %s (want %s)\n", base, ref, o, want); abort(); } } while (0)
int main(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) dump(argv[i]);
    /* inline: CDATA, comments, numeric entities, html summary, multiple authors, prefixed atom names */
    const char *x = "<?xml version='1.0'?><!DOCTYPE feed><a:feed xmlns:a='http://www.w3.org/2005/Atom'><!-- <entry> -->"
        "<a:title><![CDATA[Th\xc6\xb0 vi\xe1\xbb\x87n & <b>]]></a:title><a:entry><a:title>Truy&#x1EC7;n Ki&#7873;u</a:title>"
        "<a:author><a:name>Nguy\xe1\xbb\x85n Du</a:name></a:author><a:author><a:name>B</a:name></a:author>"
        "<a:content type='html'>&lt;p&gt;M\xe1\xbb\x99t&lt;/p&gt;   <![CDATA[<i>hai</i>]]></a:content>"
        "<a:link rel='http://opds-spec.org/acquisition' type='text/plain' href='k.txt'/>"
        "<a:link rel=\"http://opds-spec.org/acquisition/open-access\" type=\"application/epub+zip\" href=\"k.epub?a=1&amp;b=2\" length=\"42\"/>"
        "<a:link rel='http://opds-spec.org/acquisition' type='application/epub+zip' href='second.epub'/>"
        "<a:link rel='related' type='application/atom+xml' href='rel.xml'/></a:entry>"
        "<a:link rel='search' type='application/atom+xml' href='/s?q={searchTerms}'/></a:feed>";
    static opds_parser_t p; static opds_feed_t f;
    parse(x, strlen(x), 3, 4, &f, &p);
    assert(!strcmp(f.title, "Th\xc6\xb0 vi\xe1\xbb\x87n & <b>") && f.count == 1);
    assert(!strcmp(entries[0].title, "Truy\xe1\xbb\x87n Ki\xe1\xbb\x81u"));
    assert(!strcmp(entries[0].author, "Nguy\xe1\xbb\x85n Du, B"));
    assert(!strcmp(entries[0].summary, "M\xe1\xbb\x99t hai"));
    assert(entries[0].acq_type == OPDS_ACQ_EPUB && !strcmp(entries[0].acq, "k.epub?a=1&b=2") && entries[0].acq_length == 42);
    assert(!entries[0].nav[0] && f.search_template && !strcmp(f.search, "/s?q={searchTerms}"));
    /* truncated giant attribute (data: URI) is dropped without breaking the next entry */
    char big[9000]; int m = snprintf(big, sizeof big, "<feed><entry><title>A</title><link rel='subsection' type='application/atom+xml' href='data:");
    memset(big + m, 'x', 6000); m += 6000; m += snprintf(big + m, sizeof big - m, "'/></entry><entry><title>B</title><link rel='subsection' type='application/atom+xml' href='/b'/></entry></feed>");
    parse(big, (size_t)m, 100, 4, &f, &p);
    assert(f.count == 2 && !entries[0].nav[0] && !strcmp(entries[1].nav, "/b"));

    RES("http://a/b/c/d;p?q", "g", "http://a/b/c/g");
    RES("http://a/b/c/d;p?q", "./g", "http://a/b/c/g");
    RES("http://a/b/c/d;p?q", "g/", "http://a/b/c/g/");
    RES("http://a/b/c/d;p?q", "/g", "http://a/g");
    RES("http://a/b/c/d;p?q", "//g", "http://g");
    RES("http://a/b/c/d;p?q", "?y", "http://a/b/c/d;p?y");
    RES("http://a/b/c/d;p?q", "g?y", "http://a/b/c/g?y");
    RES("http://a/b/c/d;p?q", "../g", "http://a/b/g");
    RES("http://a/b/c/d;p?q", "../..", "http://a/");
    RES("http://a/b/c/d;p?q", "../../../g", "http://a/g");
    RES("http://a/b/c/d;p?q", "g;x=1/../y", "http://a/b/c/y");
    RES("https://www.gutenberg.org/ebooks.opds/", "/ebooks/11.opds", "https://www.gutenberg.org/ebooks/11.opds");
    RES("https://www.gutenberg.org/ebooks/search.opds/?sort_order=downloads", "/ebooks/search.opds/?sort_order=downloads&start_index=26",
        "https://www.gutenberg.org/ebooks/search.opds/?sort_order=downloads&start_index=26");
    RES("https://khosach.mnd.vn/api/opds", "https://cdn.example/x.epub", "https://cdn.example/x.epub");
    RES("http://192.168.0.11:8080/opds", "books/1.epub", "http://192.168.0.11:8080/books/1.epub");
    RES("http://h:8080", "x", "http://h:8080/x");
    char o[OPDS_URL_MAX];
    assert(!opds_url_resolve("not a url", "g", o, sizeof o));
    assert(!opds_url_resolve("http://a/", "g", o, 8));

    assert(opds_search_fill("https://khosach.mnd.vn/api/opds/search?q={searchTerms}", "truy\xe1\xbb\x87n ki\xe1\xbb\x81u", o, sizeof o));
    assert(!strcmp(o, "https://khosach.mnd.vn/api/opds/search?q=truy%E1%BB%87n%20ki%E1%BB%81u"));
    assert(opds_search_fill("/s?q={searchTerms}&p={startPage?}&n={count}&l={language}&x={os:unknown}&a+b", "a&b=c/~", o, sizeof o));
    assert(!strcmp(o, "/s?q=a%26b%3Dc%2F~&p=&n=20&l=*&x=&a+b"));
    assert(!opds_search_fill("/s?q={searchTerms}", "long query", o, 12));
    assert(!opds_search_fill("/s?q={searchTerms", "x", o, sizeof o));

    char name[160];
    opds_safe_filename("Truy\xe1\xbb\x87n Ki\xe1\xbb\x81u: t\xe1\xba\xadp 1?", "epub", name, sizeof name);
    assert(!strcmp(name, "Truy\xe1\xbb\x87n Ki\xe1\xbb\x81u_ t\xe1\xba\xadp 1_.epub"));
    opds_safe_filename("../../etc/passwd", "txt", name, sizeof name);
    assert(!strchr(name, '/') && name[0] != '.' && !strcmp(name + strlen(name) - 4, ".txt"));
    opds_safe_filename("a\\b\x01\x7f<>|*\"c", "epub", name, sizeof name); assert(!strcmp(name, "a_b_______c.epub"));
    opds_safe_filename("", "epub", name, sizeof name); assert(!strcmp(name, "book.epub"));
    opds_safe_filename("  ...  ", "txt", name, sizeof name); assert(!strcmp(name, "book.txt"));
    opds_safe_filename("Name. ", "epub", name, sizeof name); assert(!strcmp(name, "Name.epub"));
    char longt[400] = ""; for (int i = 0; i < 100; ++i) strcat(longt, "\xe1\xbb\x87");
    opds_safe_filename(longt, "epub", name, sizeof name);
    assert(strlen(name) <= 108 && strlen(name) % 3 == 2 /* whole 3-byte characters + ".epub" */);

    assert(opds_credentials_allowed("https://opds.example/opds") && opds_credentials_allowed("HTTPS://X/"));
    assert(!opds_credentials_allowed("http://192.168.0.11:8080/opds") && !opds_credentials_allowed("ftp://x") && !opds_credentials_allowed(NULL));
    assert(opds_base64("user:pass", o, sizeof o) && !strcmp(o, "dXNlcjpwYXNz"));
    assert(opds_base64("ab", o, sizeof o) && !strcmp(o, "YWI="));
    assert(!opds_base64("user:pass", o, 8));
    assert(opds_url_host("https://u@Opds.Example.com:8443/opds?x", o, sizeof o) && !strcmp(o, "opds.example.com:8443"));
    assert(!opds_url_host("/relative", o, sizeof o));
    puts("OK");
    return 0;
}
'''

def run():
    fixtures = ['khosach-root.xml', 'khosach-recent.xml', 'khosach-osd.xml', 'gutenberg-root.xml', 'gutenberg-popular.xml', 'gutenberg-book.xml']
    with tempfile.TemporaryDirectory() as d:
        c = Path(d) / 't.c'; c.write_text(C)
        subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-g', '-I' + str(ROOT / 'main/opds'),
                        str(c), str(ROOT / 'main/opds/opds_parse.c'), '-o', str(Path(d) / 't')], check=True)
        res = subprocess.run([str(Path(d) / 't')] + [str(FIX / f) for f in fixtures], capture_output=True, text=True)
        assert res.returncode == 0, 'harness failed (%d): %s' % (res.returncode, res.stderr[-1500:])
        out = res.stdout
    blocks, cur = {}, None
    names = iter(fixtures)
    for line in out.splitlines():
        if line.startswith('FEED|'):
            cur = next(names); blocks[cur] = {'feed': line.split('|')[1:], 'entries': []}
        elif line.startswith('ENTRY|'):
            blocks[cur]['entries'].append(line.split('|')[1:])
    assert out.rstrip().endswith('OK'), out[-300:]
    def entries_in(name): return len(re.findall(r'<entry>', (FIX / name).read_text()))

    title, nxt, prev, search, tmpl, osd, count, skipped = blocks['khosach-root.xml']['feed']
    assert title == 'Kho Sách' and search == 'https://khosach.mnd.vn/api/opds/opensearch.xml' and tmpl == '0'
    assert int(count) == entries_in('khosach-root.xml') == 3
    e = blocks['khosach-root.xml']['entries'][0]
    assert e[0] == 'Recently Added' and e[2] == 'https://khosach.mnd.vn/api/opds/recent' and e[3] == '' and e[6] == 'Newest books in the library'

    feed = blocks['khosach-recent.xml']['feed']; ents = blocks['khosach-recent.xml']['entries']
    assert feed[1] == 'https://khosach.mnd.vn/api/opds/recent?page=2' and int(feed[6]) == entries_in('khosach-recent.xml') > 5
    assert ents[0][0] == 'Dân Trí - 06/12/2026' and ents[0][1] == 'Dân Trí' and ents[0][3] == 'https://khosach.mnd.vn/api/files/book/38743/epub' and ents[0][4] == '2'

    assert blocks['khosach-osd.xml']['feed'][5] == 'https://khosach.mnd.vn/api/opds/search?q={searchTerms}'

    feed = blocks['gutenberg-root.xml']['feed']; ents = blocks['gutenberg-root.xml']['entries']
    assert feed[0] == 'Project Gutenberg' and feed[3] == 'https://www.gutenberg.org/catalog/osd-books.xml'
    assert ents[0][0] == 'Popular' and ents[0][2] == '/ebooks/search.opds/?sort_order=downloads'
    assert int(feed[6]) == entries_in('gutenberg-root.xml')

    feed = blocks['gutenberg-popular.xml']['feed']; ents = blocks['gutenberg-popular.xml']['entries']
    assert feed[1] == '/ebooks/search.opds/?sort_order=downloads&start_index=26' and int(feed[6]) == 25 == entries_in('gutenberg-popular.xml')
    assert ents[0][2] == '/ebooks/1342.opds' and ents[0][0] and all(x[2].startswith('/ebooks/') for x in ents)

    ents = blocks['gutenberg-book.xml']['entries']
    book = [x for x in ents if x[3]][0]
    assert book[3] == 'https://www.gutenberg.org/ebooks/11.epub.noimages' and book[4] == '2' and book[5] == '136756', book
    assert 'Carroll' in book[1] and "Alice" in book[0], book
    print('PASS: OPDS parser on %d fixture feeds (whole + 1/7-byte chunks, entry cap), URL resolve, search fill, safe names, https-only credentials' % len(fixtures))

run()
