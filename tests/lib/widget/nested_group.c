/*
   Widgets for the M-Commander
   Checks for widgets that live in a group inside the dialog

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

#define TEST_SUITE_NAME "lib/widget/nested_group"

#include "tests/mctest.h"

#include "lib/event.h"
#include "lib/event/internal.h"
#include "lib/fileloc.h"
#include "lib/mcconfig.h"
#include "lib/strutil.h"
#include "lib/tty/key.h"  // ALT()
#include "lib/vfs/vfs.h"
#include "lib/widget.h"

#include "src/vfs/local/local.c"

/* --------------------------------------------------------------------------------------------- */

#define B_INNER (B_USER + 1)
#define B_OUTER (B_USER + 2)

static char *tmp_dir;

/* --------------------------------------------------------------------------------------------- */

static guint
subscribers (const WDialog *h, const char *event)
{
    GTree *group;
    GPtrArray *callbacks;

    group = mc_event_get_event_group_by_name (h->event_group, FALSE, NULL);
    ck_assert_ptr_nonnull (group);
    callbacks = mc_event_get_event_by_name (group, event, FALSE, NULL);
    ck_assert_ptr_nonnull (callbacks);
    return callbacks->len;
}

/* --------------------------------------------------------------------------------------------- */

static WDialog *
dialog_new (void)
{
    return dlg_create (FALSE, 0, 0, 20, 60, WPOS_KEEP_DEFAULT, FALSE, NULL, NULL, NULL, NULL,
                       "nested");
}

/* --------------------------------------------------------------------------------------------- */

/* A group as a page of a dialog would be: selectable, wants the hotkeys of its widgets */
static WGroup *
page_new (WGroup *owner)
{
    WGroup *page;
    WRect r;

    page = g_new0 (WGroup, 1);
    rect_init (&r, 1, 1, 10, 50);
    group_init (page, &r, NULL, NULL);
    WIDGET (page)->options |= WOP_SELECTABLE | WOP_WANT_HOTKEY | WOP_NAVIGATE_INSIDE;
    group_add_widget (owner, page);
    return page;
}

/* --------------------------------------------------------------------------------------------- */

/* Make @w current in its owner and each owner current in its own, without running the dialog */
static void
make_current (Widget *w)
{
    while (!widget_is_top (w))
    {
        WGroup *g = w->owner;

        g->current = g_list_find (g->widgets, w);
        w = WIDGET (g);
    }
}

/* --------------------------------------------------------------------------------------------- */

/* The key as the dialog passes it on after Tab and its own callback (dlg_key_event ()) */
static cb_ret_t
dialog_key (WDialog *h, int key)
{
    return group_default_callback (WIDGET (h), NULL, MSG_KEY, key, NULL);
}

/* --------------------------------------------------------------------------------------------- */

/* @Before */
static void
setup (void)
{
    GError *error = NULL;

    tmp_dir = g_dir_make_tmp ("mc-nested-XXXXXX", NULL);
    ck_assert_ptr_nonnull (tmp_dir);
    // a dialog saves the histories where the configuration is
    g_setenv ("HOME", tmp_dir, TRUE);
    g_setenv ("XDG_CONFIG_HOME", tmp_dir, TRUE);
    g_setenv ("XDG_DATA_HOME", tmp_dir, TRUE);
    g_setenv ("XDG_CACHE_HOME", tmp_dir, TRUE);
    str_init_strings (NULL);
    mc_config_init_config_paths (&error);
    ck_assert_ptr_null (error);
    vfs_init ();
    vfs_init_localfs ();
    ck_assert (mc_event_init (&error));
}

/* --------------------------------------------------------------------------------------------- */

/* @After */
static void
teardown (void)
{
    GError *error = NULL;
    char *cmd;

    ck_assert (mc_event_deinit (&error));
    vfs_shut ();
    mc_config_deinit_config_paths ();
    str_uninit_strings ();
    cmd = g_strdup_printf ("rm -rf '%s'", tmp_dir);
    ck_assert_int_eq (system (cmd), 0);
    g_free (cmd);
    g_clear_pointer (&tmp_dir, g_free);
}

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_get_dialog)
{
    WDialog *h = dialog_new ();
    WGroup *page, *inner;
    WCheck *c;
    WCheck *loose;

    page = page_new (GROUP (h));
    inner = page_new (page);
    c = check_new (1, 1, FALSE, "&check");
    group_add_widget (inner, c);
    loose = check_new (1, 1, FALSE, "&loose");

    ck_assert_ptr_eq (widget_get_dialog (WIDGET (c)), h);
    ck_assert_ptr_eq (widget_get_dialog (WIDGET (page)), h);
    ck_assert_ptr_null (widget_get_dialog (WIDGET (loose)));
    ck_assert_ptr_eq (widget_get_dialog (WIDGET (h)), h);

    ck_assert (widget_get_options (WIDGET (h), WOP_IS_GROUP));
    ck_assert (widget_get_options (WIDGET (page), WOP_IS_GROUP));
    ck_assert (!widget_get_options (WIDGET (c), WOP_IS_GROUP));

    widget_destroy (WIDGET (loose));
    widget_destroy (WIDGET (h));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_current_leaf)
{
    WDialog *h = dialog_new ();
    WGroup *page, *empty;
    WCheck *c;

    page = page_new (GROUP (h));
    c = check_new (1, 1, FALSE, "&check");
    group_add_widget (page, c);
    make_current (WIDGET (c));
    ck_assert_ptr_eq (group_get_current_leaf (GROUP (h)), WIDGET (c));

    // an empty group is the end of the chain itself
    empty = page_new (GROUP (h));
    make_current (WIDGET (empty));
    ck_assert_ptr_eq (group_get_current_leaf (GROUP (h)), WIDGET (empty));
    ck_assert_ptr_null (group_get_current_leaf (empty));

    widget_destroy (WIDGET (h));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_input_history_in_a_page)
{
    WDialog *h = dialog_new ();
    WGroup *page;
    WInput *in;

    page = page_new (GROUP (h));
    in = input_new (1, 1, NULL, 20, "text", "nested-history", INPUT_COMPLETE_NONE);
    group_add_widget (page, in);

    // subscribes in the dialog, not in the page; as dlg_init () sends it
    group_default_callback (WIDGET (h), NULL, MSG_INIT, 0, NULL);
    ck_assert_uint_eq (subscribers (h, MCEVENT_HISTORY_LOAD), 1);
    ck_assert_uint_eq (subscribers (h, MCEVENT_HISTORY_SAVE), 1);

    // Cancel: the dialog's ret_value is read on the history save
    h->ret_value = B_CANCEL;
    widget_destroy (WIDGET (h));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_button_in_a_page)
{
    WDialog *h = dialog_new ();
    WGroup *page;
    WButton *b;

    page = page_new (GROUP (h));
    b = button_new (1, 1, B_INNER, NORMAL_BUTTON, "&test", NULL);
    group_add_widget (page, b);

    ck_assert_int_eq (send_message (b, NULL, MSG_KEY, ' ', NULL), MSG_HANDLED);
    ck_assert_int_eq (h->ret_value, B_INNER);
    ck_assert (widget_get_state (WIDGET (h), WST_CLOSED));

    widget_destroy (WIDGET (h));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_typing_in_a_page_is_no_hotkey)
{
    WDialog *h = dialog_new ();
    WGroup *page;
    WInput *in;
    WButton *ok;

    page = page_new (GROUP (h));
    in = input_new (1, 1, NULL, 20, "", NULL, INPUT_COMPLETE_NONE);
    group_add_widget (page, in);
    ok = button_new (15, 1, B_OUTER, NORMAL_BUTTON, "&ok", NULL);
    group_add_widget (GROUP (h), ok);
    make_current (WIDGET (in));

    ck_assert_int_eq (dialog_key (h, 'o'), MSG_HANDLED);
    ck_assert_int_ne (h->ret_value, B_OUTER);
    ck_assert_str_eq (input_get_ctext (in), "o");

    // Alt-letter still activates the dialog hotkey
    ck_assert_int_eq (dialog_key (h, ALT ('o')), MSG_HANDLED);
    ck_assert_int_eq (h->ret_value, B_OUTER);

    widget_destroy (WIDGET (h));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_alt_hotkey_inside_a_page_from_an_input)
{
    WDialog *h = dialog_new ();
    WGroup *page;
    WInput *in;
    WCheck *c;

    page = page_new (GROUP (h));
    in = input_new (1, 1, NULL, 20, "", NULL, INPUT_COMPLETE_NONE);
    group_add_widget (page, in);
    c = check_new (2, 1, FALSE, "&check");
    group_add_widget (page, c);
    make_current (WIDGET (in));

    // the input must not consume the page hotkey
    ck_assert_int_eq (dialog_key (h, ALT ('c')), MSG_HANDLED);
    ck_assert (c->state);
    ck_assert_str_eq (input_get_ctext (in), "");

    widget_destroy (WIDGET (h));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_enter_presses_the_focused_button_in_a_page)
{
    WDialog *h = dialog_new ();
    WGroup *page;
    WButton *inner, *def;

    def = button_new (15, 1, B_OUTER, DEFPUSH_BUTTON, "&ok", NULL);
    group_add_widget (GROUP (h), def);
    page = page_new (GROUP (h));
    inner = button_new (1, 1, B_INNER, NORMAL_BUTTON, "&test", NULL);
    group_add_widget (page, inner);
    make_current (WIDGET (inner));

    ck_assert_int_eq (dialog_key (h, '\n'), MSG_HANDLED);
    ck_assert_int_eq (h->ret_value, B_INNER);

    widget_destroy (WIDGET (h));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_key_to_an_empty_page)
{
    WDialog *h = dialog_new ();
    WGroup *page;

    page = page_new (GROUP (h));
    make_current (WIDGET (page));

    ck_assert_int_eq (dialog_key (h, 'x'), MSG_NOT_HANDLED);
    ck_assert_int_eq (send_message (page, NULL, MSG_KEY, 'x', NULL), MSG_NOT_HANDLED);

    widget_destroy (WIDGET (h));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_select_chain)
{
    WDialog *h = dialog_new ();
    WGroup *page1, *page2;
    WCheck *c1, *c2;

    page1 = page_new (GROUP (h));
    c1 = check_new (1, 1, FALSE, "&one");
    group_add_widget (page1, c1);
    page2 = page_new (GROUP (h));
    c2 = check_new (1, 1, FALSE, "&two");
    group_add_widget (page2, c2);
    make_current (WIDGET (c1));

    widget_select_chain (WIDGET (c2));
    ck_assert_ptr_eq (GROUP (h)->current->data, page2);
    ck_assert_ptr_eq (page2->current->data, c2);
    ck_assert_ptr_eq (group_get_current_leaf (GROUP (h)), WIDGET (c2));

    widget_destroy (WIDGET (h));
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
    tcase_add_test (tc_core, test_get_dialog);
    tcase_add_test (tc_core, test_current_leaf);
    tcase_add_test (tc_core, test_input_history_in_a_page);
    tcase_add_test (tc_core, test_button_in_a_page);
    tcase_add_test (tc_core, test_typing_in_a_page_is_no_hotkey);
    tcase_add_test (tc_core, test_alt_hotkey_inside_a_page_from_an_input);
    tcase_add_test (tc_core, test_enter_presses_the_focused_button_in_a_page);
    tcase_add_test (tc_core, test_key_to_an_empty_page);
    tcase_add_test (tc_core, test_select_chain);
    // ***********************************

    return mctest_run_all (tc_core);
}

/* --------------------------------------------------------------------------------------------- */
