/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 8: the one reading-habit log of the firmware (streak.h) plus its TF file
 * `/sdcard/.readpico/stats/days.bin` (+ `.bak`, FNV-framed like the fun saves). UI thread only. Without a card the log
 * lives in RAM and is rebuilt from the NVS ring (last 32 days) after a reboot.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "streak.h"

/// Loads the file once, merges the NVS ring of the last 30 days (max per day) and returns the log.
streak_log_t *streak_data(void);
/// Hook of book_ticket_record(): adds the reading time of a local day, saves at most every 10 minutes. day 0 (clock unset) is ignored.
void streak_data_record(uint32_t day, uint32_t milliseconds);
/// Re-merge the NVS ring (after the reader flushed) and save when something is pending. False when the card write failed.
bool streak_data_refresh(void);
bool streak_data_save(void);
/// Local day number of now, or INT32_MIN when the clock is not set (same offset as the status bar).
int32_t streak_data_today(void);
