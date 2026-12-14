/*
   lib/widget - tests of the history popup filtering

   Copyright (C) 2026
   Ilia Maslakov il.smind@gmail.com

   This file is part of M-Commander.

   M-Commander is free software: you can redistribute it
   and/or modify it under the terms of the GNU General Public License as
   published by the Free Software Foundation, either version 3 of the License,
   or (at your option) any later version.

   M-Commander is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see https://www.gnu.org/licenses/.
 */

#define TEST_SUITE_NAME "/lib/widget/history"

#include "tests/mctest.h"

#include "lib/tty/tty.h"
#include "lib/widget.h"

static int run_history_dialog (WDialog *dlg);
static cb_ret_t skip_draw (Widget *w);

#define dlg_run     run_history_dialog
#define widget_draw skip_draw
#include "lib/widget/history.c"
#undef widget_draw
#undef dlg_run

/* --------------------------------------------------------------------------------------------- */

typedef struct
{
    char *name;
    char *position;
} test_entry_t;

static const global_keymap_t history_test_map[] = {
    { KEY_F (8), CK_Delete, "" },
    { 0, CK_IgnoreKey, "" },
};

static gboolean delete_match;
static int dialog_result;
static WListbox *visible;

/* --------------------------------------------------------------------------------------------- */

static cb_ret_t
skip_draw (Widget *w)
{
    (void) w;
    return MSG_HANDLED;
}

static int
run_history_dialog (WDialog *dlg)
{
    char *text;

    ck_assert_int_eq (listbox_get_length (visible), 3);
    ck_assert_int_eq (send_message (dlg, NULL, MSG_KEY, 'B', NULL), MSG_HANDLED);
    ck_assert_int_eq (listbox_get_length (visible), 1);
    listbox_get_current (visible, &text, NULL);
    ck_assert_str_eq (text, "bravo");

    if (delete_match)
    {
        cb_ret_t handled = send_message (dlg, NULL, MSG_KEY, KEY_F (8), NULL);

        if (handled == MSG_NOT_HANDLED)
            handled = send_message (visible, NULL, MSG_KEY, KEY_F (8), NULL);
        ck_assert_int_eq (handled, MSG_HANDLED);
        ck_assert_int_eq (listbox_get_length (visible), 0);
        ck_assert_int_eq (send_message (dlg, NULL, MSG_KEY, KEY_BACKSPACE, NULL), MSG_HANDLED);
        ck_assert_int_eq (listbox_get_length (visible), 2);
    }

    return dialog_result;
}

/* --------------------------------------------------------------------------------------------- */

static test_entry_t *
entry_new (const char *name, const char *position)
{
    test_entry_t *entry = g_new (test_entry_t, 1);

    entry->name = g_strdup (name);
    entry->position = g_strdup (position);
    return entry;
}

static void
entry_free (void *data)
{
    test_entry_t *entry = data;

    g_free (entry->name);
    g_free (entry->position);
    g_free (entry);
}

static void
create_item (history_descriptor_t *hd, void *data)
{
    const test_entry_t *entry = data;

    listbox_add_item (hd->listbox, LISTBOX_APPEND_AT_END, 0, entry->name,
                      g_strdup (entry->position), TRUE);
}

static void *
release_item (history_descriptor_t *hd, WLEntry *entry)
{
    (void) hd;
    return entry_new (entry->text, entry->data);
}

/* --------------------------------------------------------------------------------------------- */

static void
check_history (int y, int result, gboolean remove_match)
{
    static const char *const names[] = { "alpha", "bravo", "charlie" };
    static const char *const positions[] = { "2;0;5", "8;0;17", "12;0;33" };
    history_descriptor_t hd;
    GList *items = NULL, *item;
    size_t i;

    num_history_items_recorded = 0;
    LINES = 24;
    COLS = 80;
    for (i = 0; i < G_N_ELEMENTS (names); i++)
        items = g_list_append (items, entry_new (names[i], positions[i]));

    history_descriptor_init (&hd, y, 0, g_list_last (items), 0);
    hd.create = create_item;
    hd.release = release_item;
    hd.free = entry_free;
    visible = hd.listbox;
    WIDGET (visible)->keymap = history_test_map;
    delete_match = remove_match;
    dialog_result = result;

    str_init_strings ("UTF-8");
    history_show (&hd);
    str_uninit_strings ();

    if (result == B_ENTER)
        ck_assert_str_eq (hd.text, "bravo");
    else
        ck_assert_ptr_null (hd.text);

    g_free (hd.text);
    items = g_list_first (hd.list);
    ck_assert_uint_eq (g_list_length (items), remove_match ? 2 : 3);
    item = items;
    for (i = 0; i < G_N_ELEMENTS (names); i++)
    {
        const test_entry_t *entry;

        if (remove_match && i == 1)
            continue;
        entry = item->data;
        ck_assert_str_eq (entry->name, names[i]);
        ck_assert_ptr_nonnull (entry->position);
        ck_assert_str_eq (entry->position, positions[i]);
        item = g_list_next (item);
    }
    g_list_free_full (items, entry_free);
}

/* --------------------------------------------------------------------------------------------- */

START_TEST (filter_then_select) { check_history (2, B_ENTER, FALSE); }
END_TEST

START_TEST (filter_then_cancel) { check_history (20, B_CANCEL, FALSE); }
END_TEST

START_TEST (delete_while_filtered) { check_history (2, B_CANCEL, TRUE); }
END_TEST

/* --------------------------------------------------------------------------------------------- */

int
main (void)
{
    TCase *tc = tcase_create ("Core");

    tcase_add_test (tc, filter_then_select);
    tcase_add_test (tc, filter_then_cancel);
    tcase_add_test (tc, delete_while_filtered);
    return mctest_run_all (tc);
}
