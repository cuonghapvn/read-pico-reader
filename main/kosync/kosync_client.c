/* SPDX-License-Identifier: Apache-2.0
 * KOSync client over kosync_http.h. Ported in part from CrossPoint Reader KOReaderSyncClient (MIT, Copyright (c)
 * 2025 CrossPoint Reader organization; see LICENSE-CrossPoint.txt). Rich-position extensions and the
 * Calibre-Web Basic header of the reference are not ported (6a speaks plain KOSync).
 */
#include "kosync_client.h"
#include <stdio.h>
#include <string.h>
#include "kosync_http.h"

#define DEVICE_NAME "Metalio E-Ink"
#define RESP_MAX 2048

const char *kosync_err_text(kosync_err_t e) {
    switch (e) {
        case KOSYNC_OK: return "Đăng nhập thành công";
        case KOSYNC_NO_ACCOUNT: return "Chưa nhập tài khoản";
        case KOSYNC_URL_REFUSED: return "Không gửi mật khẩu qua http:// ra Internet. Hãy dùng địa chỉ https://";
        case KOSYNC_NETWORK: return "Không kết nối được máy chủ. Kiểm tra Wi-Fi và địa chỉ";
        case KOSYNC_AUTH: return "Sai tên đăng nhập hoặc mật khẩu";
        case KOSYNC_NOT_FOUND: return "Máy chủ chưa có tiến độ cho sách này";
        case KOSYNC_SERVER: return "Máy chủ báo lỗi";
        case KOSYNC_BAD_JSON: return "Máy chủ trả dữ liệu không đọc được";
        default: return "Yêu cầu không hợp lệ";
    }
}

static kosync_err_t call(const kosync_cfg_t *cfg, const char *method, const char *path, const char *body,
                         char *resp, size_t resp_cap, int *status) {
    if (!kosync_cfg_has_account(cfg)) return KOSYNC_NO_ACCOUNT;
    if (kosync_cfg_check(cfg)) return KOSYNC_BAD_ARG;
    if (!kosync_url_key_allowed(cfg->server)) return KOSYNC_URL_REFUSED;
    char url[KOSYNC_SERVER_MAX + 96];
    int w = snprintf(url, sizeof(url), "%s%s", cfg->server, path);
    if (w < 0 || (size_t)w >= sizeof(url)) return KOSYNC_BAD_ARG;
    kosync_header_t h[4] = {{"Accept", "application/vnd.koreader.v1+json"}, {"x-auth-user", cfg->user}, {"x-auth-key", cfg->key}};
    size_t n = 3;
    if (body) h[n++] = (kosync_header_t){"Content-Type", "application/json"};
    kosync_req_t req = {.method = method, .url = url, .headers = h, .header_count = n, .body = body,
                        .body_len = body ? strlen(body) : 0, .resp = resp, .resp_cap = resp_cap};
    if (resp_cap) resp[0] = 0;
    int code = kosync_http_do(&req);
    if (status) *status = code;
    if (code <= 0) return KOSYNC_NETWORK;
    if (code == 401) return KOSYNC_AUTH;
    if (code == 404) return KOSYNC_NOT_FOUND;
    if (code >= 200 && code < 300) return KOSYNC_OK;
    return KOSYNC_SERVER;       /* includes 3xx: never followed */
}

kosync_err_t kosync_auth(const kosync_cfg_t *cfg, int *http) {
    char resp[RESP_MAX];
    kosync_err_t e = call(cfg, "GET", "/users/auth", NULL, resp, sizeof(resp), http);
    return e == KOSYNC_NOT_FOUND ? KOSYNC_SERVER : e;       /* a missing /users/auth is a wrong server, not "no progress" */
}
kosync_err_t kosync_get_progress(const kosync_cfg_t *cfg, const char *doc, kosync_progress_t *out) {
    if (!kosync_doc_id_valid(doc)) return KOSYNC_BAD_ARG;
    char path[64], resp[RESP_MAX];
    int status = 0;
    snprintf(path, sizeof(path), "/syncs/progress/%s", doc);
    kosync_err_t e = call(cfg, "GET", path, NULL, resp, sizeof(resp), &status);
    if (e != KOSYNC_OK) return e;
    if (status == 204) return KOSYNC_NOT_FOUND;             /* Spring-style servers: no stored progress */
    if (kosync_json_parse_progress(resp, strlen(resp), out)) return KOSYNC_OK;
    const char *p = resp;
    while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') ++p;
    return !strncmp(p, "{}", 2) ? KOSYNC_NOT_FOUND : KOSYNC_BAD_JSON;   /* reference server: 200 with {} */
}
kosync_err_t kosync_put_progress(const kosync_cfg_t *cfg, const char *doc, const kosync_progress_t *p) {
    if (!kosync_doc_id_valid(doc) || !p->progress[0]) return KOSYNC_BAD_ARG;
    kosync_progress_t q = *p;
    if (!q.device[0]) snprintf(q.device, sizeof(q.device), "%s", DEVICE_NAME);
    if (!q.device_id[0]) snprintf(q.device_id, sizeof(q.device_id), "%s", cfg->device_id[0] ? cfg->device_id : "metalio");
    char body[640], resp[RESP_MAX];
    if (!kosync_json_build_progress(body, sizeof(body), doc, &q)) return KOSYNC_BAD_ARG;
    return call(cfg, "PUT", "/syncs/progress", body, resp, sizeof(resp), NULL);
}
