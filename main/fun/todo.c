/* SPDX-License-Identifier: Apache-2.0
 * vi profile wave 5a: to-do list, see todo.h. */
#include "todo.h"
#include <string.h>
#include "fun_blob.h"

void todo_init(todo_list_t *l) { memset(l, 0, sizeof(*l)); }
bool todo_sanitize(todo_list_t *l) {
    bool ok = l->count <= TODO_MAX;
    if (!ok) l->count = TODO_MAX;
    for (int i = 0; i < TODO_MAX; ++i) { l->items[i].text[TODO_TEXT - 1] = 0; l->items[i].done = l->items[i].done ? 1 : 0; }
    return ok;
}
bool todo_add(todo_list_t *l, const char *text) {
    char tmp[TODO_TEXT];
    fun_copy_utf8(tmp, sizeof(tmp), text);
    fun_trim(tmp);
    if (!tmp[0] || l->count >= TODO_MAX) return false;
    todo_item_t *it = &l->items[l->count++];
    memset(it, 0, sizeof(*it));
    memcpy(it->text, tmp, sizeof(tmp));
    return true;
}
bool todo_toggle(todo_list_t *l, int index) {
    if (index < 0 || index >= l->count) return false;
    l->items[index].done ^= 1;
    return true;
}
bool todo_remove(todo_list_t *l, int index) {
    if (index < 0 || index >= l->count) return false;
    memmove(&l->items[index], &l->items[index + 1], (size_t)(l->count - index - 1) * sizeof(todo_item_t));
    memset(&l->items[--l->count], 0, sizeof(todo_item_t));
    return true;
}
int todo_clear_done(todo_list_t *l) {
    int removed = 0;
    for (int i = l->count - 1; i >= 0; --i) if (l->items[i].done) { todo_remove(l, i); removed++; }
    return removed;
}
int todo_open_count(const todo_list_t *l) { int n = 0; for (int i = 0; i < l->count; ++i) n += !l->items[i].done; return n; }
