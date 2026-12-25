/*
   Widgets for the M-Commander
   Checks for WPages, a stack of pages with one of them shown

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

#define TEST_SUITE_NAME "lib/widget/pages"

#include "tests/mctest.h"

#include "lib/event.h"
#include "lib/keybind.h"
#include "lib/strutil.h"
#include "lib/widget.h"

/* --------------------------------------------------------------------------------------------- */

static const char *const labels[] = { "&Basic", "&Security", "&Empty", NULL };

static WDialog *h;
static WTabset *tabs;
static WPages *pages;
static WGroup *page1, *page2, *page3;
static WCheck *a1, *a2;  // page 1
static WCheck *b1, *b2;  // page 2; page 3 is empty
static WButton *ok;

static int colors[DLG_COLOR_COUNT];
static Widget *notify_sender;
static int notify_count;

/* --------------------------------------------------------------------------------------------- */

static cb_ret_t
dialog_callback (Widget *w, Widget *sender, widget_msg_t msg, int parm, void *data)
{
    if (msg == MSG_NOTIFY)
    {
        notify_sender = sender;
        notify_count++;
        return MSG_HANDLED;
    }

    return dlg_default_callback (w, sender, msg, parm, data);
}

/* --------------------------------------------------------------------------------------------- */

static WCheck *
add_check (WGroup *g, int y, const char *text)
{
    WCheck *c;

    c = check_new (y, 1, FALSE, text);
    group_add_widget (g, c);
    return c;
}

/* --------------------------------------------------------------------------------------------- */

static void
build (void)
{
    h = dlg_create (FALSE, 0, 0, 20, 60, WPOS_KEEP_DEFAULT, FALSE, colors, dialog_callback, NULL,
                    NULL, "pages");
    tabs = tabset_new (1, 1, 40, labels);
    group_add_widget (GROUP (h), tabs);
    pages = pages_new (2, 1, 10, 50);
    page1 = pages_add (pages);
    page2 = pages_add (pages);
    page3 = pages_add (pages);
    a1 = add_check (page1, 0, "&alpha");
    a2 = add_check (page1, 1, "a&nother");
    b1 = add_check (page2, 0, "&beta");
    b2 = add_check (page2, 1, "b&ravo");
    group_add_widget (GROUP (h), pages);
    pages_set_tabset (pages, tabs);
    ok = button_new (15, 1, B_ENTER, NORMAL_BUTTON, "&ok", NULL);
    group_add_widget (GROUP (h), ok);
}

/* --------------------------------------------------------------------------------------------- */

/* What dlg_init () does to the widgets, without the screen and the event loop */
static void
run (void)
{
    group_default_callback (WIDGET (h), NULL, MSG_INIT, 0, NULL);
    widget_set_state (WIDGET (h), WST_ACTIVE, TRUE);
    widget_set_state (WIDGET (h), WST_FOCUSED, TRUE);
}

/* --------------------------------------------------------------------------------------------- */

static Widget *
focus (void)
{
    return group_get_current_leaf (GROUP (h));
}

/* --------------------------------------------------------------------------------------------- */

/* @Before */
static void
setup (void)
{
    GError *error = NULL;

    str_init_strings (NULL);
    ck_assert (mc_event_init (&error));
    // a dialog saves the histories when destroyed; no files here
    num_history_items_recorded = 0;
    notify_sender = NULL;
    notify_count = 0;
    build ();
}

/* --------------------------------------------------------------------------------------------- */

/* @After */
static void
teardown (void)
{
    GError *error = NULL;

    widget_destroy (WIDGET (h));
    ck_assert (mc_event_deinit (&error));
    str_uninit_strings ();
}

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_only_the_current_page_is_active)
{
    ck_assert_int_eq (pages_get_count (pages), 3);
    ck_assert_int_eq (pages_get_current (pages), 0);

    run ();
    ck_assert (widget_get_state (WIDGET (page1), WST_ACTIVE));
    ck_assert (widget_get_state (WIDGET (page2), WST_SUSPENDED));
    ck_assert (widget_get_state (WIDGET (page3), WST_SUSPENDED));

    // a widget of a hidden page changed from code does not draw itself
    ck_assert_int_eq (widget_draw (WIDGET (b1)), MSG_NOT_HANDLED);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_a_page_starts_at_its_first_widget)
{
    run ();
    ck_assert_ptr_eq (page1->current->data, a1);
    ck_assert_ptr_eq (page2->current->data, b1);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_tab_chooses_the_page)
{
    run ();
    widget_select (WIDGET (tabs));

    ck_assert_int_eq (send_message (tabs, NULL, MSG_ACTION, CK_Right, NULL), MSG_HANDLED);
    ck_assert_int_eq (pages_get_current (pages), 1);
    ck_assert (widget_get_state (WIDGET (page1), WST_SUSPENDED));
    ck_assert (widget_get_state (WIDGET (page2), WST_ACTIVE));
    ck_assert_ptr_eq (focus (), WIDGET (tabs));

    // changing the page also selects its tab
    pages_set_current (pages, 0);
    ck_assert_int_eq (tabset_get_current (tabs), 0);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_switch_moves_the_focus)
{
    run ();
    widget_select_chain (WIDGET (a2));
    ck_assert (widget_get_state (WIDGET (a2), WST_FOCUSED));

    pages_step (pages, TRUE);
    ck_assert_ptr_eq (focus (), WIDGET (b1));
    ck_assert (widget_get_state (WIDGET (b1), WST_FOCUSED));
    ck_assert (!widget_get_state (WIDGET (page1), WST_FOCUSED));
    ck_assert (!widget_get_state (WIDGET (a2), WST_FOCUSED));

    // back: the page remembers its widget
    pages_step (pages, FALSE);
    ck_assert_ptr_eq (focus (), WIDGET (a2));

    // no page before the first one
    pages_step (pages, FALSE);
    ck_assert_int_eq (pages_get_current (pages), 0);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_remembered_widget_disabled)
{
    run ();
    pages_set_current (pages, 1);
    widget_select_chain (WIDGET (b2));
    pages_set_current (pages, 0);
    widget_disable (WIDGET (b2), TRUE);

    pages_set_current (pages, 1);
    ck_assert_ptr_eq (focus (), WIDGET (b1));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_tab_and_hotkeys_keep_to_the_current_page)
{
    run ();
    widget_select (WIDGET (tabs));

    group_select_next_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (a1));
    group_select_next_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (a2));
    group_select_next_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (ok));
    group_select_prev_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (a2));

    // the hotkey of a hidden page does nothing
    ck_assert_int_eq (send_message (h, NULL, MSG_HOTKEY, 'r', NULL), MSG_NOT_HANDLED);
    ck_assert (!b2->state);
    // the one of the current page does
    ck_assert_int_eq (send_message (h, NULL, MSG_HOTKEY, 'n', NULL), MSG_HANDLED);
    ck_assert (a2->state);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_empty_page)
{
    run ();
    widget_select_chain (WIDGET (a1));

    pages_set_current (pages, 2);
    ck_assert_int_eq (group_default_callback (WIDGET (h), NULL, MSG_KEY, 'x', NULL),
                      MSG_NOT_HANDLED);
    // Tab skips the stack with nothing to focus
    widget_select (WIDGET (tabs));
    group_select_next_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (ok));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_messages_go_up_with_their_sender)
{
    run ();

    ck_assert_int_eq (send_message (a1, NULL, MSG_KEY, ' ', NULL), MSG_HANDLED);
    ck_assert (a1->state);
    ck_assert_ptr_eq (notify_sender, WIDGET (a1));
    // a checkbox is not the tabset: the page stays
    ck_assert_int_eq (pages_get_current (pages), 0);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_select_widget)
{
    run ();

    pages_select_widget (pages, WIDGET (b2));
    ck_assert_int_eq (pages_get_current (pages), 1);
    ck_assert_int_eq (tabset_get_current (tabs), 1);
    ck_assert_ptr_eq (focus (), WIDGET (b2));
    ck_assert (widget_get_state (WIDGET (b2), WST_FOCUSED));

    // selecting a widget outside WPages leaves the current page unchanged
    pages_select_widget (pages, WIDGET (ok));
    ck_assert_int_eq (pages_get_current (pages), 1);
    ck_assert_ptr_eq (pages_find (WIDGET (b2)), pages);
    ck_assert_ptr_null (pages_find (WIDGET (ok)));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_select_widget_before_the_dialog_runs)
{
    pages_select_widget (pages, WIDGET (b2));
    run ();

    ck_assert_int_eq (pages_get_current (pages), 1);
    ck_assert (widget_get_state (WIDGET (page2), WST_ACTIVE));
    ck_assert (widget_get_state (WIDGET (page1), WST_SUSPENDED));
    ck_assert_ptr_eq (focus (), WIDGET (b2));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

static void
click (Widget *w)
{
    Gpm_Event event = { 0 };

    event.buttons = GPM_B_LEFT;
    event.type = GPM_DOWN;
    event.x = w->rect.x + 1;
    event.y = w->rect.y + 1;
    WIDGET (h)->mouse_handler (WIDGET (h), &event);
    event.type = GPM_UP;
    WIDGET (h)->mouse_handler (WIDGET (h), &event);
}

/* @Test */
START_TEST (test_mouse_reaches_the_current_page_only)
{
    run ();
    widget_select (WIDGET (ok));

    // b1 lies under a1, on the hidden page
    click (WIDGET (a1));
    ck_assert_ptr_eq (focus (), WIDGET (a1));
    ck_assert (!b1->state);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_hidden_page_moves_with_the_dialog)
{
    WRect r;

    run ();
    r = WIDGET (h)->rect;
    r.y += 3;
    r.x += 5;
    widget_set_size_rect (WIDGET (h), &r);

    ck_assert_int_eq (WIDGET (b1)->rect.y, WIDGET (a1)->rect.y);
    ck_assert_int_eq (WIDGET (b1)->rect.x, WIDGET (a1)->rect.x);
    ck_assert_int_eq (WIDGET (a1)->rect.y, 3 + 2);
    ck_assert_int_eq (WIDGET (a1)->rect.x, 5 + 1 + 1);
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
    tcase_add_test (tc_core, test_only_the_current_page_is_active);
    tcase_add_test (tc_core, test_a_page_starts_at_its_first_widget);
    tcase_add_test (tc_core, test_tab_chooses_the_page);
    tcase_add_test (tc_core, test_switch_moves_the_focus);
    tcase_add_test (tc_core, test_remembered_widget_disabled);
    tcase_add_test (tc_core, test_tab_and_hotkeys_keep_to_the_current_page);
    tcase_add_test (tc_core, test_empty_page);
    tcase_add_test (tc_core, test_messages_go_up_with_their_sender);
    tcase_add_test (tc_core, test_select_widget);
    tcase_add_test (tc_core, test_select_widget_before_the_dialog_runs);
    tcase_add_test (tc_core, test_mouse_reaches_the_current_page_only);
    tcase_add_test (tc_core, test_hidden_page_moves_with_the_dialog);
    // ***********************************

    return mctest_run_all (tc_core);
}

/* --------------------------------------------------------------------------------------------- */
