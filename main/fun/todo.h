/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: to-do list (own code). Up to 30 items of at most 63 UTF-8 bytes. Pure C, host-tested.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define TODO_MAX 30
#define TODO_TEXT 64

typedef struct {
    char text[TODO_TEXT];
    uint8_t done;
} todo_item_t;

typedef struct {
    uint8_t count;
    todo_item_t items[TODO_MAX];
} todo_list_t;

void todo_init(todo_list_t *l);
/// Repair a loaded list; false when it had to drop data.
bool todo_sanitize(todo_list_t *l);
/// Trimmed, non-empty, list not full; text cut at a UTF-8 boundary. New items go to the end.
bool todo_add(todo_list_t *l, const char *text);
bool todo_toggle(todo_list_t *l, int index);
bool todo_remove(todo_list_t *l, int index);
/// Remove every done item; returns how many were removed.
int todo_clear_done(todo_list_t *l);
int todo_open_count(const todo_list_t *l);
