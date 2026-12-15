/*
   Widgets for the M-Commander
   Checks for Tab, Shift-Tab, the arrows and the mouse through groups inside a dialog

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

#define TEST_SUITE_NAME "lib/widget/nested_navigation"

#include "tests/mctest.h"

#include "lib/event.h"
#include "lib/strutil.h"
#include "lib/widget.h"

/* --------------------------------------------------------------------------------------------- */

static WDialog *h;
static WCheck *first, *last;  // in the dialog, before and after the group

/* --------------------------------------------------------------------------------------------- */

static WGroup *
group_new (WGroup *owner, int y, gboolean navigable)
{
    WGroup *g;
    WRect r;

    g = g_new0 (WGroup, 1);
    rect_init (&r, y, 1, 5, 40);
    group_init (g, &r, NULL, NULL);
    WIDGET (g)->options |= WOP_SELECTABLE;
    if (navigable)
        WIDGET (g)->options |= WOP_NAVIGATE_INSIDE;
    group_add_widget (owner, g);
    return g;
}

/* --------------------------------------------------------------------------------------------- */

static WCheck *
add_check (WGroup *g, int y)
{
    WCheck *c;

    c = check_new (y, 1, FALSE, "check");
    group_add_widget (g, c);
    return c;
}

/* --------------------------------------------------------------------------------------------- */

static Widget *
focus (void)
{
    return group_get_current_leaf (GROUP (h));
}

/* --------------------------------------------------------------------------------------------- */

/* The dialog: a check, then the group made by @make, then a check */
static WGroup *
dialog_new (WGroup *(*make) (void) )
{
    WGroup *g;

    h = dlg_create (FALSE, 0, 0, 20, 60, WPOS_KEEP_DEFAULT, FALSE, NULL, NULL, NULL, NULL,
                    "navigation");
    first = add_check (GROUP (h), 0);
    g = make ();
    last = add_check (GROUP (h), 18);
    widget_select (WIDGET (first));
    return g;
}

/* --------------------------------------------------------------------------------------------- */

static WCheck *in1, *in2;

static WGroup *
make_navigable (void)
{
    WGroup *g;

    g = group_new (GROUP (h), 2, TRUE);
    in1 = add_check (g, 0);
    in2 = add_check (g, 1);
    return g;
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
}

/* --------------------------------------------------------------------------------------------- */

/* @After */
static void
teardown (void)
{
    GError *error = NULL;

    widget_destroy (WIDGET (h));
    h = NULL;
    ck_assert (mc_event_deinit (&error));
    str_uninit_strings ();
}

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_tab_goes_through_the_group)
{
    dialog_new (make_navigable);

    group_select_next_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (in1));
    group_select_next_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (in2));
    group_select_next_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (last));
    group_select_next_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (first));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_shift_tab_enters_from_the_end)
{
    WGroup *g;

    g = dialog_new (make_navigable);
    // the field the group remembers is not where Shift-Tab enters
    g->current = g_list_find (g->widgets, in1);
    widget_select (WIDGET (last));

    group_select_prev_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (in2));
    group_select_prev_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (in1));
    group_select_prev_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (first));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_tab_enters_at_the_start)
{
    WGroup *g;

    g = dialog_new (make_navigable);
    g->current = g_list_find (g->widgets, in2);

    group_select_next_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (in1));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

static WGroup *
make_empty (void)
{
    return group_new (GROUP (h), 2, TRUE);
}

/* @Test */
START_TEST (test_empty_group_is_skipped)
{
    dialog_new (make_empty);

    group_select_next_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (last));
    group_select_prev_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (first));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

static WGroup *
make_disabled (void)
{
    WGroup *g;

    g = make_navigable ();
    widget_disable (WIDGET (in1), TRUE);
    widget_disable (WIDGET (in2), TRUE);
    return g;
}

/* @Test */
START_TEST (test_group_with_all_disabled_is_skipped)
{
    dialog_new (make_disabled);

    group_select_next_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (last));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

static WCheck *on_page1, *on_page2;

/* Two page groups, with the second page suspended */
static WGroup *
make_pages (void)
{
    WGroup *pages, *page1, *page2;

    pages = group_new (GROUP (h), 2, TRUE);
    page1 = group_new (pages, 2, TRUE);
    on_page1 = add_check (page1, 0);
    page2 = group_new (pages, 2, TRUE);
    on_page2 = add_check (page2, 0);
    widget_set_state (WIDGET (page2), WST_SUSPENDED, TRUE);
    return pages;
}

/* @Test */
START_TEST (test_suspended_page_is_skipped)
{
    dialog_new (make_pages);

    group_select_next_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (on_page1));
    group_select_next_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (last));
    group_select_prev_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (on_page1));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

static WGroup *
make_plain (void)
{
    WGroup *g;

    g = group_new (GROUP (h), 2, FALSE);
    in1 = add_check (g, 0);
    in2 = add_check (g, 1);
    return g;
}

/* @Test */
START_TEST (test_group_without_the_option_is_one_stop)
{
    WGroup *g;

    // as chattr's boxes: Tab goes over the group, which keeps its own current widget
    g = dialog_new (make_plain);
    g->current = g_list_find (g->widgets, in2);

    group_select_next_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (g));
    ck_assert_ptr_eq (g->current->data, in2);
    group_select_next_widget (GROUP (h));
    ck_assert_ptr_eq (focus (), WIDGET (last));
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_click_in_the_group_takes_the_focus)
{
    Gpm_Event event = { 0 };

    dialog_new (make_navigable);

    // in2 is at line 1 of the group, which is at line 2 of the dialog; Gpm counts from 1
    event.buttons = GPM_B_LEFT;
    event.type = GPM_DOWN;
    event.x = WIDGET (in2)->rect.x + 1;
    event.y = WIDGET (in2)->rect.y + 1;
    group_handle_mouse_event (WIDGET (h), &event);

    ck_assert_ptr_eq (focus (), WIDGET (in2));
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
    tcase_add_test (tc_core, test_tab_goes_through_the_group);
    tcase_add_test (tc_core, test_shift_tab_enters_from_the_end);
    tcase_add_test (tc_core, test_tab_enters_at_the_start);
    tcase_add_test (tc_core, test_empty_group_is_skipped);
    tcase_add_test (tc_core, test_group_with_all_disabled_is_skipped);
    tcase_add_test (tc_core, test_suspended_page_is_skipped);
    tcase_add_test (tc_core, test_group_without_the_option_is_one_stop);
    tcase_add_test (tc_core, test_click_in_the_group_takes_the_focus);
    // ***********************************

    return mctest_run_all (tc_core);
}

/* --------------------------------------------------------------------------------------------- */
