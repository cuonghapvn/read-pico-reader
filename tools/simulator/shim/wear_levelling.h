#pragma once
typedef int wl_handle_t;
#define WL_INVALID_HANDLE -1
/* Metalio flash-data partition probe: the host has no raw flash, report an empty partition. */
static inline size_t wl_size(wl_handle_t h){(void)h;return 0;}
static inline int wl_read(wl_handle_t h,size_t off,void *dst,size_t n){(void)h;(void)off;(void)dst;(void)n;return ESP_FAIL;}
static inline int wl_unmount(wl_handle_t h){(void)h;return ESP_OK;}
