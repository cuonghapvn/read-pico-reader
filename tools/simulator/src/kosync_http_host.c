/* SPDX-License-Identifier: Apache-2.0
 * Mac simulator transport for the KOSync client (main/kosync/kosync_http.h) using the system libcurl.
 * Same rules as the device transport: no redirects, TLS peer + host verification on (curl defaults), 15 s timeouts,
 * response capped by the caller's buffer. Wi-Fi is treated as connected (opds_http_host.c).
 */
#include "kosync_http.h"
#include <curl/curl.h>
#include <stdio.h>
#include <string.h>

static size_t on_body(char *ptr, size_t size, size_t n, void *user) {
    kosync_req_t *r = user;
    size_t len = size * n;
    size_t room = r->resp_cap > r->resp_len + 1 ? r->resp_cap - r->resp_len - 1 : 0;
    size_t take = len < room ? len : room;
    memcpy(r->resp + r->resp_len, ptr, take);
    r->resp_len += take;
    return len;   /* drop the surplus instead of failing the transfer */
}
int kosync_http_do(kosync_req_t *req) {
    CURL *curl = curl_easy_init();
    if (!curl) return 0;
    struct curl_slist *headers = NULL;
    char line[320];
    for (size_t i = 0; i < req->header_count; ++i) {
        snprintf(line, sizeof(line), "%s: %s", req->headers[i].name, req->headers[i].value);
        headers = curl_slist_append(headers, line);
    }
    req->resp_len = 0;
    curl_easy_setopt(curl, CURLOPT_URL, req->url);
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, req->method);
    if (req->body) { curl_easy_setopt(curl, CURLOPT_POSTFIELDS, req->body); curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, (long)req->body_len); }
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "KiikoRead-vi-simulator/1 (KOSync)");
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, on_body);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, req);
    CURLcode rc = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    memset(line, 0, sizeof(line));
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    if (req->resp_cap) req->resp[req->resp_len] = 0;
    return rc == CURLE_OK ? (int)status : 0;
}
bool kosync_net_ready_now(void) { return true; }   /* the simulator treats Wi-Fi as connected */
