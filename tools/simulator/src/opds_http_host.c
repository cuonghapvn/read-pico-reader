/* SPDX-License-Identifier: Apache-2.0
 * Mac simulator transport for the OPDS client (main/opds/opds_http.h) using the system libcurl.
 * Same rules as the device transport: no automatic redirects (the client follows Location itself and drops
 * credentials on host/scheme changes), TLS peer + host verification on (curl defaults), 20 s stall limit.
 * The host Wi-Fi is treated as connected.
 * shortcut: the whole response is fetched inside opds_http_open() into memory (capped just above the client's
 * 50 MB download limit), so a download cannot be cancelled mid-transfer in the simulator; stream with the
 * curl multi API if cancel needs testing on the Mac.
 */
#include "opds_http.h"
#include <curl/curl.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "opds_client.h"

#define BODY_CAP ((size_t)OPDS_DOWNLOAD_MAX + 1u)

struct opds_http {
    char *data;
    size_t size, cap, pos;
    bool error;
    opds_http_head_t *head;
};

esp_err_t opds_net_up(bool (*cancelled)(void), const char **message) {
    (void)cancelled; (void)message;
    static bool init;
    if (!init) { curl_global_init(CURL_GLOBAL_DEFAULT); init = true; }
    return ESP_OK;
}
void opds_net_down(void) {}

static size_t on_body(char *ptr, size_t size, size_t n, void *user) {
    struct opds_http *h = user;
    size_t len = size * n;
    if (h->size + len > BODY_CAP) { h->error = true; return 0; }       /* abort oversized bodies */
    if (h->size + len > h->cap) {
        size_t cap = h->cap ? h->cap : 65536;
        while (cap < h->size + len) cap *= 2;
        if (cap > BODY_CAP) cap = BODY_CAP;
        char *grown = realloc(h->data, cap);
        if (!grown) { h->error = true; return 0; }
        h->data = grown; h->cap = cap;
    }
    memcpy(h->data + h->size, ptr, len);
    h->size += len;
    return len;
}
static void header_value(const char *line, size_t len, const char *name, char *out, size_t cap) {
    size_t n = strlen(name);
    if (len <= n || strncasecmp(line, name, n)) return;
    line += n; len -= n;
    while (len && (*line == ' ' || *line == '\t')) { ++line; --len; }
    while (len && (line[len - 1] == '\r' || line[len - 1] == '\n' || line[len - 1] == ' ')) --len;
    if (len < cap) { memcpy(out, line, len); out[len] = 0; }           /* too long: stays empty, like the device */
}
static size_t on_header(char *ptr, size_t size, size_t n, void *user) {
    struct opds_http *h = user;
    size_t len = size * n;
    if (len > 5 && !strncmp(ptr, "HTTP/", 5)) { h->head->location[0] = h->head->type[0] = 0; h->head->length = -1; }
    header_value(ptr, len, "location:", h->head->location, sizeof(h->head->location));
    header_value(ptr, len, "content-type:", h->head->type, sizeof(h->head->type));
    char number[24] = "";
    header_value(ptr, len, "content-length:", number, sizeof(number));
    if (number[0]) h->head->length = strtoll(number, NULL, 10);
    return len;
}

opds_http_t *opds_http_open(const char *url, const char *authorization, const char *accept, opds_http_head_t *head) {
    memset(head, 0, sizeof(*head));
    head->length = -1;
    CURL *curl = curl_easy_init();
    struct opds_http *h = calloc(1, sizeof(*h));
    if (!curl || !h) { if (curl) curl_easy_cleanup(curl); free(h); return NULL; }
    h->head = head;
    struct curl_slist *headers = NULL;
    char line[320];
    if (accept) { snprintf(line, sizeof(line), "Accept: %s", accept); headers = curl_slist_append(headers, line); }
    if (authorization) { snprintf(line, sizeof(line), "Authorization: %s", authorization); headers = curl_slist_append(headers, line); }
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "KiikoRead-vi-simulator/1 (OPDS)");
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 20L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, on_body);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, h);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, on_header);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, h);
    CURLcode rc = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    memset(line, 0, sizeof(line));
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    if (rc != CURLE_OK && !status) { free(h->data); free(h); return NULL; }  /* connection/TLS failure */
    if (rc != CURLE_OK) h->error = true;
    head->status = (int)status;
    return h;
}
int opds_http_read(opds_http_t *h, char *buf, int len, bool (*cancelled)(void)) {
    if (!h || (cancelled && cancelled())) return -1;
    size_t left = h->size - h->pos;
    if (!left) return h->error ? -1 : 0;
    size_t n = left < (size_t)len ? left : (size_t)len;
    memcpy(buf, h->data + h->pos, n);
    h->pos += n;
    return (int)n;
}
void opds_http_close(opds_http_t *h) {
    if (!h) return;
    free(h->data);
    free(h);
}
