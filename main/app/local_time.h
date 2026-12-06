/* SPDX-License-Identifier: Apache-2.0
 * lab-eink-reader wave 5b-2: the one place that sets the wall-clock offset used for every displayed time and local
 * date. The RTC (PCF8563 via the PMU) and the system clock stay in UTC; only the display/local-day conversion adds
 * this offset. Upstream hard-codes Beijing time (UTC+8) and has no timezone setting; the vi profile is built for an
 * owner in Japan, so it uses UTC+9 (Japan has no daylight saving time).
 */
#pragma once

#if defined(KIIKO_VI_PROFILE)
#define KIIKO_LOCAL_UTC_OFFSET (9 * 3600)
#define KIIKO_LOCAL_ZONE_LABEL "日本时间 · UTC+9"
#else
#define KIIKO_LOCAL_UTC_OFFSET (8 * 3600)
#define KIIKO_LOCAL_ZONE_LABEL "北京时间 · UTC+8"
#endif
