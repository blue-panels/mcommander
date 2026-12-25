/*
   Widgets for the M-Commander
   Checks for WTabset, a row or a column of tabs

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

#define TEST_SUITE_NAME "lib/widget/tabset"

#include "tests/mctest.h"

#include "lib/keybind.h"
#include "lib/strutil.h"
#include "lib/widget.h"

/* --------------------------------------------------------------------------------------------- */

static const char *const labels[] = { "&One", "&Two", "T&hree", NULL };

static int notified;  // the tab the client was told of last, -1 for none
static int notify_count;

static WTabset *t;
static Widget *client;

/* --------------------------------------------------------------------------------------------- */

static cb_ret_t
client_callback (Widget *w, Widget *sender, widget_msg_t msg, int parm, void *data)
{
    if (msg == MSG_NOTIFY && sender == WIDGET (t))
    {
        notified = parm;
        notify_count++;
        return MSG_HANDLED;
    }

    return widget_default_callback (w, sender, msg, parm, data);
}

/* --------------------------------------------------------------------------------------------- */

/* @Before */
static void
setup (void)
{
    WRect r = { 0, 0, 1, 1 };

    str_init_strings (NULL);
    notified = -1;
    notify_count = 0;
    t = tabset_new (0, 0, 40, labels);
    client = g_new0 (Widget, 1);
    widget_init (client, &r, client_callback, NULL);
    tabset_set_client (t, client);
}

/* --------------------------------------------------------------------------------------------- */

/* @After */
static void
teardown (void)
{
    widget_destroy (WIDGET (t));
    widget_destroy (client);
    str_uninit_strings ();
}

/* --------------------------------------------------------------------------------------------- */

static cb_ret_t
action (long command)
{
    return send_message (t, NULL, MSG_ACTION, command, NULL);
}

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_row_takes_left_and_right)
{
    ck_assert_int_eq (tabset_get_count (t), 3);
    ck_assert_int_eq (tabset_get_current (t), 0);

    ck_assert_int_eq (action (CK_Right), MSG_HANDLED);
    ck_assert_int_eq (tabset_get_current (t), 1);
    ck_assert_int_eq (notified, 1);

    ck_assert_int_eq (action (CK_Bottom), MSG_HANDLED);
    ck_assert_int_eq (tabset_get_current (t), 2);
    // no tab after the last one, nobody is told
    ck_assert_int_eq (action (CK_Right), MSG_HANDLED);
    ck_assert_int_eq (notify_count, 2);

    ck_assert_int_eq (action (CK_Top), MSG_HANDLED);
    ck_assert_int_eq (tabset_get_current (t), 0);

    // Up and Down are the owner's: they move the focus off the row
    ck_assert_int_eq (action (CK_Down), MSG_NOT_HANDLED);
    ck_assert_int_eq (action (CK_Up), MSG_NOT_HANDLED);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_column_takes_up_and_down)
{
    tabset_set_vertical (t, TRUE);

    ck_assert_int_eq (action (CK_Down), MSG_HANDLED);
    ck_assert_int_eq (tabset_get_current (t), 1);
    ck_assert_int_eq (action (CK_Up), MSG_HANDLED);
    ck_assert_int_eq (tabset_get_current (t), 0);
    ck_assert_int_eq (action (CK_Right), MSG_NOT_HANDLED);
    ck_assert_int_eq (action (CK_Left), MSG_NOT_HANDLED);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_hotkey_chooses_a_tab)
{
    ck_assert_int_eq (send_message (t, NULL, MSG_HOTKEY, 'h', NULL), MSG_HANDLED);
    ck_assert_int_eq (tabset_get_current (t), 2);
    ck_assert_int_eq (notified, 2);
    ck_assert_int_eq (send_message (t, NULL, MSG_HOTKEY, 'x', NULL), MSG_NOT_HANDLED);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_set_current_tells_nobody)
{
    tabset_set_current (t, 1);
    ck_assert_int_eq (tabset_get_current (t), 1);
    ck_assert_int_eq (notify_count, 0);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_widths)
{
    // "[ One ]" "[ Two ]" "[ Three ]"
    ck_assert_int_eq (tabset_get_row_width (t), 7 + 7 + 9);
    ck_assert_int_eq (tabset_get_width (t), 9);
    tabset_set_gap (t, 1);
    ck_assert_int_eq (tabset_get_row_width (t), 7 + 7 + 9 + 2);
    ck_assert_int_eq (tabset_tab_at (t, 0), 0);
    ck_assert_int_eq (tabset_tab_at (t, 8), 1);
    ck_assert_int_eq (tabset_tab_at (t, 7), -1);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_click_chooses_a_tab)
{
    mouse_event_t event = { 0 };

    event.x = 8;
    WIDGET (t)->mouse_callback (WIDGET (t), MSG_MOUSE_CLICK, &event);
    ck_assert_int_eq (tabset_get_current (t), 1);
    ck_assert_int_eq (notified, 1);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_empty_tabset)
{
    static const char *const none[] = { NULL };
    WTabset *empty;

    empty = tabset_new_plain (0, 0, 20, none);
    ck_assert_int_eq (tabset_get_current (empty), -1);
    ck_assert_int_eq (tabset_tab_at (empty, 0), -1);
    ck_assert_int_eq (send_message (empty, NULL, MSG_ACTION, CK_Right, NULL), MSG_HANDLED);
    ck_assert_int_eq (tabset_get_current (empty), -1);
    // the cursor of an empty row: no tab to read
    ck_assert_int_eq (send_message (empty, NULL, MSG_CURSOR, 0, NULL), MSG_HANDLED);
    widget_destroy (WIDGET (empty));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

int
main (void)
{
    TCase *tc_core;

    tc_core = tcase_create ("Core");

    tcase_add_checked_fixture (tc_core, setup, teardown);

    // Add new tests here: ***************
    tcase_add_test (tc_core, test_row_takes_left_and_right);
    tcase_add_test (tc_core, test_column_takes_up_and_down);
    tcase_add_test (tc_core, test_hotkey_chooses_a_tab);
    tcase_add_test (tc_core, test_set_current_tells_nobody);
    tcase_add_test (tc_core, test_widths);
    tcase_add_test (tc_core, test_click_chooses_a_tab);
    tcase_add_test (tc_core, test_empty_tabset);
    // ***********************************

    return mctest_run_all (tc_core);
}

/* --------------------------------------------------------------------------------------------- */
