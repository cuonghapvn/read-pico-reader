/* SPDX-License-Identifier: Apache-2.0
 * OPDS background worker (vi profile). One FreeRTOS task per job; status is published under a spinlock and the
 * finished page is double-buffered so the list on screen never changes under the UI.
 * Safety: credentials only over https:// to the catalog host (refused, with a message, over http://); redirects
 * followed manually (max 5); feed bytes capped at 4 MB, entries at OPDS_PAGE_ENTRIES; downloads capped at 50 MB,
 * written to a temp file on the TF card and renamed to a sanitised unique name only when complete.
 */
#include "opds_client.h"
#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "book_store.h"
#include "read_pico_sd.h"
#include "opds_http.h"

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static opds_status_t s_status;
static atomic_bool s_running, s_cancel;
static opds_feed_t s_feeds[2];
static int s_shown = -1, s_pending = -1;
static struct {
    opds_job_kind_t kind;
    opds_catalog_t catalog;
    char url[OPDS_URL_MAX], title[OPDS_TITLE_MAX], terms[128];
    bool is_template;
    opds_acq_t type;
    uint32_t length;
} s_job;
static char s_auth[192];
static char *s_buf;  /* 8 KB PSRAM read buffer, per job */
#define BUF_SIZE 8192

static bool cancelled(void) { return atomic_load(&s_cancel); }
static bool has(const char *s, const char *needle) {
    for (size_t n = strlen(needle); *s; ++s) if (!strncasecmp(s, needle, n)) return true;
    return false;
}
static void publish(opds_phase_t phase, const char *message) {
    portENTER_CRITICAL(&s_lock);
    s_status.phase = phase;
    if (message) snprintf(s_status.message, sizeof(s_status.message), "%s", message);
    ++s_status.revision;
    portEXIT_CRITICAL(&s_lock);
}
static void progress(uint32_t received, uint32_t total) {
    portENTER_CRITICAL(&s_lock);
    s_status.received = received; s_status.total = total; ++s_status.revision;
    portEXIT_CRITICAL(&s_lock);
}
static void set_url(const char *url) {
    portENTER_CRITICAL(&s_lock);
    snprintf(s_status.url, sizeof(s_status.url), "%s", url);
    portEXIT_CRITICAL(&s_lock);
}
static bool same_host(const char *a, const char *b) {
    char ha[128], hb[128];
    return opds_url_host(a, ha, sizeof(ha)) && opds_url_host(b, hb, sizeof(hb)) && !strcmp(ha, hb);
}

/// GET with manual redirects. `url` (OPDS_URL_MAX) is updated to the final URL. Publishes the failure itself.
static esp_err_t request(char *url, const char *accept, opds_http_t **out, opds_http_head_t *head) {
    bool creds = s_job.catalog.user[0] != 0;
    for (int hop = 0; hop <= 5; ++hop) {
        const char *auth = NULL;
        if (creds && same_host(url, s_job.catalog.url)) {
            if (!opds_credentials_allowed(url)) { publish(OPDS_FAILED, "Không gửi mật khẩu qua http:// (không mã hóa). Hãy dùng địa chỉ https://"); return ESP_ERR_NOT_ALLOWED; }
            auth = s_auth;
        }
        opds_http_t *h = opds_http_open(url, auth, accept, head);
        if (cancelled()) { opds_http_close(h); return ESP_ERR_INVALID_STATE; }
        if (!h) { publish(OPDS_FAILED, "Không kết nối được máy chủ. Kiểm tra Wi-Fi và địa chỉ thư viện"); return ESP_FAIL; }
        int st = head->status;
        if ((st == 301 || st == 302 || st == 303 || st == 307 || st == 308) && head->location[0]) {
            char next[OPDS_URL_MAX];
            opds_http_close(h);
            if (!opds_url_resolve(url, head->location, next, sizeof(next))) break;
            strcpy(url, next);
            continue;
        }
        if (st == 401) {
            opds_http_close(h);
            if (!opds_credentials_allowed(url)) publish(OPDS_FAILED, "Thư viện cần đăng nhập nhưng dùng http://; chỉ gửi mật khẩu qua https://");
            else publish(OPDS_NEED_AUTH, creds ? "Sai tên đăng nhập hoặc mật khẩu" : "Thư viện này cần đăng nhập");
            return ESP_ERR_INVALID_RESPONSE;
        }
        if (st != 200) {
            char msg[64]; snprintf(msg, sizeof(msg), "Máy chủ báo lỗi %d", st);
            opds_http_close(h); publish(OPDS_FAILED, msg); return ESP_FAIL;
        }
        *out = h; return ESP_OK;
    }
    publish(OPDS_FAILED, "Máy chủ chuyển hướng quá nhiều lần");
    return ESP_FAIL;
}

static esp_err_t load_feed(char *url, opds_feed_t *feed) {
    opds_http_t *h; opds_http_head_t head;
    esp_err_t err = request(url, "application/atom+xml;profile=opds-catalog, application/atom+xml, application/opensearchdescription+xml;q=0.9, application/xml;q=0.8, */*;q=0.5", &h, &head);
    if (err != ESP_OK) return err;
    if (has(head.type, "json")) { opds_http_close(h); publish(OPDS_FAILED, "OPDS 2.0 (JSON) chưa được hỗ trợ, hãy dùng địa chỉ OPDS 1.x"); return ESP_ERR_NOT_SUPPORTED; }
    if (has(head.type, "html")) { opds_http_close(h); publish(OPDS_FAILED, "Địa chỉ này là trang web, không phải danh mục OPDS"); return ESP_ERR_INVALID_RESPONSE; }
    opds_parser_t *p = heap_caps_malloc(sizeof(*p), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) { opds_http_close(h); publish(OPDS_FAILED, "Không đủ bộ nhớ"); return ESP_ERR_NO_MEM; }
    opds_parser_init(p, feed);
    uint32_t total = 0; int n;
    while ((n = opds_http_read(h, s_buf, BUF_SIZE, cancelled)) > 0) {
        opds_parser_feed(p, s_buf, (size_t)n);
        if ((total += (uint32_t)n) >= OPDS_FEED_MAX) { n = 0; break; }  /* oversized page: keep what was parsed */
    }
    opds_http_close(h); free(p);
    if (cancelled()) return ESP_ERR_INVALID_STATE;
    if (n < 0) { publish(OPDS_FAILED, "Mất kết nối khi tải danh mục"); return ESP_FAIL; }
    set_url(url);
    return ESP_OK;
}

static int feed_slot(void) { return s_shown == 0 ? 1 : 0; }
static void job_feed(void) {
    char url[OPDS_URL_MAX]; snprintf(url, sizeof(url), "%s", s_job.url);
    int slot = feed_slot();
    if (load_feed(url, &s_feeds[slot]) != ESP_OK) return;
    if (!s_feeds[slot].count && !s_feeds[slot].title[0]) { publish(OPDS_FAILED, "Không đọc được danh mục (không phải OPDS Atom?)"); return; }
    s_pending = slot; publish(OPDS_DONE, "");
}
static void job_search(void) {
    char tmpl[OPDS_URL_MAX], base[OPDS_URL_MAX], filled[OPDS_URL_MAX], url[OPDS_URL_MAX];
    int slot = feed_slot();
    snprintf(base, sizeof(base), "%s", s_job.url);
    if (s_job.is_template) snprintf(tmpl, sizeof(tmpl), "%s", s_job.url);
    else {
        if (load_feed(base, &s_feeds[slot]) != ESP_OK) return;
        if (!s_feeds[slot].osd_template[0]) { publish(OPDS_FAILED, "Thư viện không có mẫu tìm kiếm dùng được"); return; }
        snprintf(tmpl, sizeof(tmpl), "%s", s_feeds[slot].osd_template);
    }
    if (!opds_search_fill(tmpl, s_job.terms, filled, sizeof(filled)) || !opds_url_resolve(base, filled, url, sizeof(url))) {
        publish(OPDS_FAILED, "Từ khóa quá dài"); return;
    }
    if (load_feed(url, &s_feeds[slot]) != ESP_OK) return;
    s_pending = slot; publish(OPDS_DONE, "");
}

static bool exists(const char *path) { struct stat st; return stat(path, &st) == 0; }
static void job_download(void) {
    const char *ext = s_job.type == OPDS_ACQ_TXT ? "txt" : "epub";
    book_store_root_t root;
    if (!read_pico_sd_io_ready() || book_store_upload_root(&root) != ESP_OK || root.is_flash) { publish(OPDS_FAILED, "Chưa có thẻ TF: hãy lắp thẻ nhớ để tải sách"); return; }
    uint64_t free_bytes = book_store_free_bytes(&root);  /* 0 = unknown */
    if (s_job.length > OPDS_DOWNLOAD_MAX) { publish(OPDS_FAILED, "Tệp quá lớn (trên 50 MB)"); return; }
    if (free_bytes && s_job.length && free_bytes < (uint64_t)s_job.length + 1048576u) { publish(OPDS_FAILED, "Thẻ TF không đủ chỗ trống"); return; }
    if (mkdir(root.path, 0755) != 0 && errno != EEXIST) { publish(OPDS_FAILED, "Không tạo được thư mục sách trên thẻ TF"); return; }
    char url[OPDS_URL_MAX]; snprintf(url, sizeof(url), "%s", s_job.url);
    opds_http_t *h; opds_http_head_t head;
    if (request(url, "application/epub+zip, text/plain;q=0.9, */*;q=0.5", &h, &head) != ESP_OK) return;
    if (head.length > (int64_t)OPDS_DOWNLOAD_MAX) { opds_http_close(h); publish(OPDS_FAILED, "Tệp quá lớn (trên 50 MB)"); return; }
    if (free_bytes && head.length > 0 && free_bytes < (uint64_t)head.length + 1048576u) { opds_http_close(h); publish(OPDS_FAILED, "Thẻ TF không đủ chỗ trống"); return; }
    if (has(head.type, "html")) { opds_http_close(h); publish(OPDS_FAILED, "Máy chủ trả về trang web thay vì tệp sách (cần đăng nhập?)"); return; }
    char temp[300]; snprintf(temp, sizeof(temp), "%s/.opds-download.part", root.path);
    FILE *f = fopen(temp, "wb");
    if (!f) { opds_http_close(h); publish(OPDS_FAILED, "Không ghi được vào thẻ TF"); return; }
    uint32_t total = head.length > 0 ? (uint32_t)head.length : s_job.length, received = 0;
    const char *error = NULL; int n;
    progress(0, total);
    while ((n = opds_http_read(h, s_buf, BUF_SIZE, cancelled)) > 0) {
        if (received + (uint32_t)n > OPDS_DOWNLOAD_MAX) { error = "Tệp quá lớn (trên 50 MB)"; break; }
        if (!read_pico_sd_io_ready()) { error = "Thẻ TF đã bị rút ra"; break; }
        if (fwrite(s_buf, 1, (size_t)n, f) != (size_t)n) { error = errno == ENOSPC ? "Thẻ TF đầy, hãy xóa bớt tệp" : "Lỗi ghi thẻ TF"; break; }
        received += (uint32_t)n; progress(received, total);
    }
    opds_http_close(h);
    if (!error && n < 0 && !cancelled()) error = "Mất kết nối khi tải sách, hãy thử lại";
    if (fflush(f) || fsync(fileno(f))) { if (!error) error = errno == ENOSPC ? "Thẻ TF đầy, hãy xóa bớt tệp" : "Lỗi ghi thẻ TF"; }
    if (fclose(f) && !error) error = "Lỗi ghi thẻ TF";
    if (!error && !cancelled() && head.length > 0 && received != (uint32_t)head.length) error = "Tải về không đủ dữ liệu, hãy thử lại";
    if (!error && !cancelled() && s_job.type == OPDS_ACQ_EPUB) {
        unsigned char magic[4] = {0}; FILE *r = fopen(temp, "rb");
        if (!r || fread(magic, 1, 4, r) != 4 || memcmp(magic, "PK\x03\x04", 4)) error = "Tệp tải về không phải EPUB hợp lệ";
        if (r) fclose(r);
    }
    if (error || cancelled()) { unlink(temp); if (error) publish(OPDS_FAILED, error); return; }
    char name[128], path[288];
    opds_safe_filename(s_job.title, ext, name, sizeof(name));
    char *dot = strrchr(name, '.'); size_t stem = dot ? (size_t)(dot - name) : strlen(name);
    path[0] = 0;
    for (int i = 1; i < 100; ++i) {
        if (i == 1) snprintf(path, sizeof(path), "%s/%s", root.path, name);
        else snprintf(path, sizeof(path), "%s/%.*s (%d).%s", root.path, (int)stem, name, i, ext);
        if (!exists(path)) break;
        path[0] = 0;
    }
    if (!path[0] || rename(temp, path) != 0) { unlink(temp); publish(OPDS_FAILED, "Không lưu được tệp sách trên thẻ TF"); return; }
    portENTER_CRITICAL(&s_lock); snprintf(s_status.path, sizeof(s_status.path), "%s", path); portEXIT_CRITICAL(&s_lock);
    publish(OPDS_DONE, "Đã tải xong và thêm vào kệ sách");
}

static void worker(void *arg) {
    (void)arg;
    const char *message = NULL;
    if (!cancelled() && opds_net_up(cancelled, &message) != ESP_OK) { if (!cancelled()) publish(OPDS_FAILED, message); }
    else if (!cancelled()) {
        if (s_job.kind == OPDS_JOB_FEED) job_feed();
        else if (s_job.kind == OPDS_JOB_SEARCH) job_search();
        else job_download();
    }
    opds_net_down();
    if (cancelled()) publish(OPDS_CANCELLED, "Đã hủy");
    opds_catalog_wipe(&s_job.catalog);
    memset(s_auth, 0, sizeof(s_auth));
    free(s_buf); s_buf = NULL;
    atomic_store(&s_running, false);
    vTaskDelete(NULL);
}

static esp_err_t start(opds_job_kind_t kind, const opds_catalog_t *catalog, const char *url) {
    if (!catalog || !url || strlen(url) >= OPDS_URL_MAX) return ESP_ERR_INVALID_ARG;
    if (atomic_exchange(&s_running, true)) return ESP_ERR_INVALID_STATE;
    atomic_store(&s_cancel, false);
    for (int i = 0; i < 2; ++i) if (!s_feeds[i].entries) {
        s_feeds[i].entries = heap_caps_calloc(OPDS_PAGE_ENTRIES, sizeof(opds_entry_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        s_feeds[i].capacity = s_feeds[i].entries ? OPDS_PAGE_ENTRIES : 0;
    }
    s_buf = heap_caps_malloc(BUF_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    portENTER_CRITICAL(&s_lock);
    unsigned revision = s_status.revision + 1;
    memset(&s_status, 0, sizeof(s_status));
    s_status.phase = OPDS_BUSY; s_status.job = kind; s_status.revision = revision;
    snprintf(s_status.message, sizeof(s_status.message), "%s", kind == OPDS_JOB_DOWNLOAD ? "Đang tải sách..." : "Đang tải danh mục...");
    portEXIT_CRITICAL(&s_lock);
    const char *refuse = !s_feeds[0].entries || !s_feeds[1].entries || !s_buf ? "Không đủ bộ nhớ" : NULL;
    s_job.kind = kind; s_job.catalog = *catalog;
    snprintf(s_job.url, sizeof(s_job.url), "%s", url);
    s_auth[0] = 0;
    if (!refuse && s_job.catalog.user[0]) {
        if (!opds_credentials_allowed(s_job.catalog.url)) refuse = "Không gửi mật khẩu qua http:// (không mã hóa). Hãy đổi sang https:// hoặc xóa tài khoản";
        else {
            char pair[130]; snprintf(pair, sizeof(pair), "%s:%s", s_job.catalog.user, s_job.catalog.pass);
            memcpy(s_auth, "Basic ", 6);
            if (!opds_base64(pair, s_auth + 6, sizeof(s_auth) - 6)) refuse = "Tên hoặc mật khẩu quá dài";
            memset(pair, 0, sizeof(pair));
        }
    }
    if (!refuse && xTaskCreate(worker, "opds", 12288, NULL, 3, NULL) != pdPASS) refuse = "Không đủ bộ nhớ";
    if (refuse) {
        opds_catalog_wipe(&s_job.catalog); memset(s_auth, 0, sizeof(s_auth));
        free(s_buf); s_buf = NULL;
        publish(OPDS_FAILED, refuse); atomic_store(&s_running, false);
        return ESP_FAIL;
    }
    return ESP_OK;
}
esp_err_t opds_client_fetch(const opds_catalog_t *catalog, const char *url) { return start(OPDS_JOB_FEED, catalog, url); }
esp_err_t opds_client_search(const opds_catalog_t *catalog, const char *search, bool is_template, const char *terms) {
    if (!terms || !terms[0] || strlen(terms) >= sizeof(s_job.terms) || s_running) return ESP_ERR_INVALID_ARG;
    snprintf(s_job.terms, sizeof(s_job.terms), "%s", terms); s_job.is_template = is_template;
    return start(OPDS_JOB_SEARCH, catalog, search);
}
esp_err_t opds_client_download(const opds_catalog_t *catalog, const char *url, const char *title, opds_acq_t type, uint32_t length) {
    if (s_running || type == OPDS_ACQ_NONE) return ESP_ERR_INVALID_ARG;
    snprintf(s_job.title, sizeof(s_job.title), "%s", title ? title : ""); s_job.type = type; s_job.length = length;
    return start(OPDS_JOB_DOWNLOAD, catalog, url);
}
void opds_client_status(opds_status_t *out) {
    portENTER_CRITICAL(&s_lock); *out = s_status; portEXIT_CRITICAL(&s_lock);
}
const opds_feed_t *opds_client_take_feed(void) {
    if (!s_running && s_pending >= 0) { s_shown = s_pending; s_pending = -1; }
    return opds_client_feed();
}
const opds_feed_t *opds_client_feed(void) { return s_shown >= 0 ? &s_feeds[s_shown] : NULL; }
void opds_client_cancel_join(void) {
    atomic_store(&s_cancel, true);
    /* bounded: a stalled read gives up after 20 s; the host simulator runs tasks synchronously */
    for (int i = 0; atomic_load(&s_running) && i < 3000; ++i) vTaskDelay(pdMS_TO_TICKS(10));
}
void opds_client_ack(void) {
    if (s_running) return;
    portENTER_CRITICAL(&s_lock); s_status.phase = OPDS_IDLE; ++s_status.revision; portEXIT_CRITICAL(&s_lock);
}
