/*
   Widgets for the M-Commander
   Checks for pages in the quick dialog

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

#define TEST_SUITE_NAME "lib/widget/quick_pages"

#include "tests/mctest.h"

#include "lib/event.h"
#include "lib/fileloc.h"
#include "lib/mcconfig.h"
#include "lib/strutil.h"
#include "lib/tty/tty.h"  // COLS
#include "lib/vfs/vfs.h"
#include "lib/widget.h"

#include "src/vfs/local/local.c"

/* --------------------------------------------------------------------------------------------- */

static char *tmp_dir;

static unsigned long name_id, pages_id, host_id, passive_id, tls_id, ca_id, ok_id;
static Widget *notify_sender;
static gboolean checked;  // the callback got to its checks
static gboolean check_layout;
static unsigned long first_focus_id;
static int dialog_cols;
static int first_tab;  // what is in the first column of the tabs

/* --------------------------------------------------------------------------------------------- */

static Widget *
find (WDialog *h, unsigned long id)
{
    Widget *w = widget_find_by_id (WIDGET (h), id);

    ck_assert_ptr_nonnull (w);
    return w;
}

/* --------------------------------------------------------------------------------------------- */

/* Look at the dialog as it is shown first, change a field on the hidden page, close */
static cb_ret_t
dialog_callback (Widget *w, Widget *sender, widget_msg_t msg, int parm, void *data)
{
    WDialog *h = DIALOG (w);

    switch (msg)
    {
    case MSG_NOTIFY:
        notify_sender = sender;
        return MSG_HANDLED;

    case MSG_DRAW:
        if (!checked && !check_layout)
        {
            checked = TRUE;
            first_focus_id = group_get_current_leaf (GROUP (h))->id;
            dialog_cols = w->rect.cols;
            first_tab = tabset_tab_at (PAGES (find (h, pages_id))->tabset, 0);
            dlg_close (h);
        }
        else if (!checked)
        {
            WPages *pages = PAGES (find (h, pages_id));
            Widget *host = find (h, host_id);
            Widget *passive = find (h, passive_id);
            Widget *tls = find (h, tls_id);
            Widget *ca = find (h, ca_id);
            Widget *ok = find (h, ok_id);
            Widget *pw = WIDGET (pages);

            checked = TRUE;
            first_focus_id = group_get_current_leaf (GROUP (h))->id;

            ck_assert_int_eq (pages_get_count (pages), 2);
            ck_assert_ptr_nonnull (pages->tabset);
            ck_assert_int_eq (tabset_get_count (pages->tabset), 2);
            ck_assert_int_eq (WIDGET (pages->tabset)->rect.y, pw->rect.y - 1);

            ck_assert_ptr_eq (WIDGET (host->owner), WIDGET (pages_get_page (pages, 0)));
            ck_assert_ptr_eq (WIDGET (passive->owner), WIDGET (pages_get_page (pages, 0)));
            ck_assert_ptr_eq (WIDGET (tls->owner), WIDGET (pages_get_page (pages, 1)));
            ck_assert_ptr_eq (WIDGET (ok->owner), w);
            ck_assert_ptr_eq (pages_find (ca), pages);

            // both pages start on the first line of the pages
            ck_assert_int_eq (host->rect.y, pw->rect.y);
            ck_assert_int_eq (tls->rect.y, pw->rect.y + 1);  // below the groupbox title
            // the column of the dialog; the input with its label on the left after "Host: "
            ck_assert_int_eq (pw->rect.x, w->rect.x + 3);
            ck_assert_int_eq (host->rect.x, pw->rect.x + 6);
            ck_assert_int_eq (passive->rect.x, pw->rect.x);
            // the higher page sets the height; the buttons are below it
            ck_assert_int_ge (pw->rect.lines, 6);
            ck_assert_int_gt (ok->rect.y, pw->rect.y + pw->rect.lines - 1);
            ck_assert_int_eq (pw->rect.cols, w->rect.cols - 6);

            // a field on the hidden page
            ck_assert (widget_get_state (WIDGET (pages_get_page (pages, 1)), WST_SUSPENDED));
            input_assign_text (INPUT (ca), "ca.pem");

            // a checkbox on a page tells the dialog
            ck_assert_int_eq (send_message (tls, NULL, MSG_KEY, ' ', NULL), MSG_HANDLED);
            ck_assert_ptr_eq (notify_sender, tls);

            dlg_close (h);
        }
        return dlg_default_callback (w, sender, msg, parm, data);

    default:
        return dlg_default_callback (w, sender, msg, parm, data);
    }
}

/* --------------------------------------------------------------------------------------------- */

/* @Before */
static void
setup (void)
{
    GError *error = NULL;

    tmp_dir = g_dir_make_tmp ("mc-quick-pages-XXXXXX", NULL);
    ck_assert_ptr_nonnull (tmp_dir);
    // a dialog loads the histories from where the configuration is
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
    num_history_items_recorded = 0;
    notify_sender = NULL;
    checked = FALSE;
    first_focus_id = 0;
    check_layout = FALSE;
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
START_TEST (test_pages_in_a_quick_dialog)
{
    const char *modes[] = { "&Implicit", "&Explicit" };
    char *name = NULL, *host = NULL, *ca = NULL;
    gboolean passive = FALSE, tls = FALSE;
    int mode = 0;
    int ret;

    quick_widget_t quick_widgets[] = {
        // clang-format off
        QUICK_LABELED_INPUT ("Name:", input_label_above, "site", NULL, &name, &name_id,
                             FALSE, FALSE, INPUT_COMPLETE_NONE),
        QUICK_START_PAGES (&pages_id),
            QUICK_PAGE ("&Basic"),
                QUICK_LABELED_INPUT ("Host:", input_label_left, "example.org", NULL, &host,
                                     &host_id, FALSE, FALSE, INPUT_COMPLETE_NONE),
                QUICK_CHECKBOX ("&Passive", &passive, &passive_id),
            QUICK_PAGE ("&Security"),
                QUICK_START_GROUPBOX ("TLS"),
                    QUICK_CHECKBOX ("Use &TLS", &tls, &tls_id),
                    QUICK_RADIO (2, modes, &mode, NULL),
                    QUICK_LABELED_INPUT ("CA file:", input_label_above, "", NULL, &ca, &ca_id,
                                         FALSE, FALSE, INPUT_COMPLETE_NONE),
                QUICK_STOP_GROUPBOX,
        QUICK_STOP_PAGES,
        QUICK_START_BUTTONS (TRUE, TRUE),
            QUICK_BUTTON ("&OK", B_ENTER, NULL, &ok_id),
            QUICK_BUTTON ("&Cancel", B_CANCEL, NULL, NULL),
        QUICK_END,
        // clang-format on
    };

    quick_dialog_t qdlg = {
        .rect = { -1, -1, 0, 50 },
        .title = "Connection",
        .help = NULL,
        .widgets = quick_widgets,
        .callback = dialog_callback,
        .mouse_callback = NULL,
    };

    check_layout = TRUE;
    ret = quick_dialog (&qdlg);

    ck_assert (checked);
    ck_assert_int_ne (ret, B_CANCEL);
    // the focus starts in the first field
    ck_assert_int_eq (first_focus_id, name_id);
    ck_assert_str_eq (name, "site");
    ck_assert_str_eq (host, "example.org");
    ck_assert_str_eq (ca, "ca.pem");
    ck_assert (tls);
    ck_assert (!passive);

    g_free (name);
    g_free (host);
    g_free (ca);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_focus_starts_on_the_first_page)
{
    char *host = NULL, *ca = NULL;
    int ret;

    quick_widget_t quick_widgets[] = {
        // clang-format off
        QUICK_START_PAGES (&pages_id),
            QUICK_PAGE ("&Basic"),
                QUICK_LABELED_INPUT ("Host:", input_label_left, "h", NULL, &host, &host_id,
                                     FALSE, FALSE, INPUT_COMPLETE_NONE),
                QUICK_CHECKBOX ("&Passive", &(gboolean){ FALSE }, &passive_id),
            QUICK_PAGE ("&Security"),
                QUICK_CHECKBOX ("Use &TLS", &(gboolean){ FALSE }, &tls_id),
                QUICK_LABELED_INPUT ("CA file:", input_label_above, "", NULL, &ca, &ca_id,
                                     FALSE, FALSE, INPUT_COMPLETE_NONE),
        QUICK_STOP_PAGES,
        QUICK_START_BUTTONS (TRUE, TRUE),
            QUICK_BUTTON ("&OK", B_ENTER, NULL, &ok_id),
        QUICK_END,
        // clang-format on
    };

    quick_dialog_t qdlg = {
        .rect = { -1, -1, 0, 40 },
        .title = "Connection",
        .help = NULL,
        .widgets = quick_widgets,
        .callback = dialog_callback,
        .mouse_callback = NULL,
    };

    ret = quick_dialog (&qdlg);

    ck_assert (checked);
    ck_assert_int_ne (ret, B_CANCEL);
    ck_assert_int_eq (first_focus_id, host_id);

    g_free (host);
    g_free (ca);
}
END_TEST

/* --------------------------------------------------------------------------------------------- */

/* @Test */
START_TEST (test_tabs_wider_than_the_screen)
{
    const int cols = COLS;
    gboolean a = FALSE, b = FALSE, c = FALSE;
    int i;

    for (i = 0; i < 2; i++)
    {
        quick_widget_t quick_widgets[] = {
            // clang-format off
            QUICK_START_PAGES (&pages_id),
                QUICK_PAGE ("The first page"),
                    QUICK_CHECKBOX ("a", &a, NULL),
                QUICK_PAGE ("The second page"),
                    QUICK_CHECKBOX ("b", &b, NULL),
                QUICK_PAGE ("The third page"),
                    QUICK_CHECKBOX ("c", &c, NULL),
            QUICK_STOP_PAGES,
            QUICK_BUTTONS_OK_CANCEL,
            QUICK_END,
            // clang-format on
        };

        quick_dialog_t qdlg = {
            .rect = { -1, -1, 0, 20 },
            .title = "Tabs",
            .help = NULL,
            .widgets = quick_widgets,
            .callback = dialog_callback,
            .mouse_callback = NULL,
        };

        // the row of the tabs takes 57 columns
        COLS = i == 0 ? 80 : 40;
        checked = FALSE;
        (void) quick_dialog (&qdlg);
        ck_assert (checked);
        ck_assert_int_eq (dialog_cols, i == 0 ? 63 : 40);
        ck_assert_int_eq (first_tab, i == 0 ? 0 : TABSET_ARROW_LEFT);
    }

    COLS = cols;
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
    tcase_add_test (tc_core, test_pages_in_a_quick_dialog);
    tcase_add_test (tc_core, test_focus_starts_on_the_first_page);
    tcase_add_test (tc_core, test_tabs_wider_than_the_screen);
    // ***********************************

    return mctest_run_all (tc_core);
}

/* --------------------------------------------------------------------------------------------- */
