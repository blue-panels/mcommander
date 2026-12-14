/*
   Widgets for the Midnight Commander

   Copyright (C) 1994-2025
   Free Software Foundation, Inc.

   Authors:
   Radek Doulik, 1994, 1995
   Miguel de Icaza, 1994, 1995
   Jakub Jelinek, 1995
   Andrej Borsenkow, 1996
   Norbert Warmuth, 1997
   Andrew Borodin <aborodin@vmail.ru>, 2009-2022

   This file is part of the Midnight Commander.

   The Midnight Commander is free software: you can redistribute it
   and/or modify it under the terms of the GNU General Public License as
   published by the Free Software Foundation, either version 3 of the License,
   or (at your option) any later version.

   The Midnight Commander is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

/** \file history.c
 *  \brief Source: show history
 */

#include <config.h>

#include <errno.h>
#include <fcntl.h>  // open(2)
#include <stdlib.h>
#include <sys/types.h>
#include <sys/stat.h>  // chmod(2)
#include <unistd.h>    // close(2)

#include "lib/global.h"

#include "lib/tty/tty.h"  // LINES, COLS
#include "lib/strutil.h"
#include "lib/widget.h"
#include "lib/keybind.h"   // CK_*
#include "lib/fileloc.h"   // MC_HISTORY_FILE
#include "lib/event.h"     // mc_event_raise()
#include "lib/mcconfig.h"  // num_history_items_recorded

/*** global variables ****************************************************************************/

/*** file scope macro definitions ****************************************************************/

#define B_VIEW (B_USER + 1)
#define B_EDIT (B_USER + 2)

/*** file scope type declarations ****************************************************************/

typedef struct
{
    int y;
    int x;
    size_t count;
    size_t max_width;
    GString *filter;
    GQueue *all_items;
    WListbox *listbox;
    char charbuf[MB_LEN_MAX];
    size_t charpoint;
} history_dlg_data;

/*** forward declarations (file scope functions) *************************************************/

/*** file scope variables ************************************************************************/

/* --------------------------------------------------------------------------------------------- */
/*** file scope functions ************************************************************************/
/* --------------------------------------------------------------------------------------------- */

static cb_ret_t
history_dlg_reposition (WDialog *dlg_head)
{
    history_dlg_data *data;
    int x = 0, y, he, wi;
    WRect r;

    // guard checks
    if (dlg_head == NULL || dlg_head->data.p == NULL)
        return MSG_NOT_HANDLED;

    data = (history_dlg_data *) dlg_head->data.p;

    y = data->y;
    he = data->count + 2;

    if (he <= y || y > (LINES - 6))
    {
        he = MIN (he, y - 1);
        y -= he;
    }
    else
    {
        y++;
        he = MIN (he, LINES - y);
    }

    if (data->x > 2)
        x = data->x - 2;

    wi = data->max_width + 4;

    if ((wi + x) > COLS)
    {
        wi = MIN (wi, COLS);
        x = COLS - wi;
    }

    rect_init (&r, y, x, he, wi);

    return dlg_default_callback (WIDGET (dlg_head), NULL, MSG_RESIZE, 0, &r);
}

/* --------------------------------------------------------------------------------------------- */

static void
history_entry_free (void *data)
{
    WLEntry *entry = LENTRY (data);

    g_free (entry->text);
    if (entry->free_data)
        g_free (entry->data);
    g_free (entry);
}

/* --------------------------------------------------------------------------------------------- */

static void
history_dlg_populate (history_dlg_data *data)
{
    GList *item;
    char *filter_lower = NULL;

    if (data->filter->len != 0)
        filter_lower = g_utf8_strdown (data->filter->str, -1);

    for (item = data->all_items->head; item != NULL; item = g_list_next (item))
    {
        WLEntry *entry = LENTRY (item->data);

        if (filter_lower != NULL)
        {
            char *item_lower;
            gboolean match;

            item_lower = g_utf8_strdown (entry->text, -1);
            match = strstr (item_lower, filter_lower) != NULL;
            g_free (item_lower);

            if (!match)
                continue;
        }

        listbox_add_item (data->listbox, LISTBOX_APPEND_AT_END, entry->hotkey, entry->text, entry,
                          FALSE);
    }

    g_free (filter_lower);
}

/* --------------------------------------------------------------------------------------------- */

static void
history_dlg_refilter (WDialog *dlg)
{
    history_dlg_data *data = (history_dlg_data *) dlg->data.p;

    listbox_remove_list (data->listbox);
    history_dlg_populate (data);
    data->count = (size_t) listbox_get_length (data->listbox);

    if (data->filter->len == 0)
        frame_set_title (FRAME (dlg->bg), _ ("History"));
    else
    {
        char *title;

        title = g_strdup_printf ("%s [%s]", _ ("History"), data->filter->str);
        frame_set_title (FRAME (dlg->bg), title);
        g_free (title);
    }

    listbox_select_first (data->listbox);
    send_message (dlg, NULL, MSG_RESIZE, 0, NULL);
    repaint_screen ();
    widget_draw (WIDGET (dlg));
}

/* --------------------------------------------------------------------------------------------- */

static cb_ret_t
history_dlg_callback (Widget *w, Widget *sender, widget_msg_t msg, int parm, void *data)
{
    switch (msg)
    {
    case MSG_RESIZE:
        return history_dlg_reposition (DIALOG (w));

    case MSG_NOTIFY:
    {
        // message from listbox
        WDialog *d = DIALOG (w);

        switch (parm)
        {
        case CK_View:
            d->ret_value = B_VIEW;
            break;
        case CK_Edit:
            d->ret_value = B_EDIT;
            break;
        case CK_Enter:
            d->ret_value = B_ENTER;
            break;
        default:
            return MSG_NOT_HANDLED;
        }

        dlg_close (d);
        return MSG_HANDLED;
    }

    case MSG_KEY:
    {
        history_dlg_data *hdata = (history_dlg_data *) DIALOG (w)->data.p;
        long command;

        if (parm == KEY_BACKSPACE)
        {
            if (hdata->filter->len > 0)
            {
                const char *end = hdata->filter->str + hdata->filter->len;
                const char *prev = g_utf8_find_prev_char (hdata->filter->str, end);

                if (prev != NULL)
                    g_string_truncate (hdata->filter, prev - hdata->filter->str);
                else
                    g_string_truncate (hdata->filter, 0);

                history_dlg_refilter (DIALOG (w));
            }
            return MSG_HANDLED;
        }

        if (parm >= 32 && parm < 256)
        {
            int res;

            if (hdata->charpoint >= MB_LEN_MAX)
                return MSG_HANDLED;

            hdata->charbuf[hdata->charpoint] = (char) parm;
            hdata->charpoint++;

            res = str_is_valid_char (hdata->charbuf, hdata->charpoint);
            if (res < 0)
            {
                if (res != -2)
                    hdata->charpoint = 0;  // broken multibyte char, skip
                return MSG_HANDLED;
            }

            g_string_append_len (hdata->filter, hdata->charbuf, hdata->charpoint);
            hdata->charpoint = 0;
            history_dlg_refilter (DIALOG (w));
            return MSG_HANDLED;
        }

        command = widget_lookup_key (WIDGET (hdata->listbox), parm);
        if (command == CK_Delete || command == CK_Clear)
        {
            int length = listbox_get_length (hdata->listbox);
            void *entry;
            cb_ret_t ret;

            listbox_get_current (hdata->listbox, NULL, &entry);
            ret = send_message (hdata->listbox, NULL, MSG_KEY, parm, NULL);
            if (listbox_get_length (hdata->listbox) < length)
            {
                if (command == CK_Clear)
                {
                    g_queue_free_full (hdata->all_items, history_entry_free);
                    hdata->all_items = g_queue_new ();
                }
                else
                {
                    g_queue_remove (hdata->all_items, entry);
                    history_entry_free (entry);
                }
            }
            return ret;
        }

        return dlg_default_callback (w, sender, msg, parm, data);
    }

    default:
        return dlg_default_callback (w, sender, msg, parm, data);
    }
}

/* --------------------------------------------------------------------------------------------- */

static void
history_create_item (history_descriptor_t *hd, void *data)
{
    char *text = (char *) data;
    size_t width;

    width = str_term_width1 (text);
    hd->max_width = MAX (width, hd->max_width);

    listbox_add_item (hd->listbox, LISTBOX_APPEND_AT_END, 0, text, NULL, TRUE);
}

/* --------------------------------------------------------------------------------------------- */

static void *
history_release_item (history_descriptor_t *hd, WLEntry *le)
{
    void *text;

    (void) hd;

    text = le->text;
    le->text = NULL;

    return text;
}

/* --------------------------------------------------------------------------------------------- */
/*** public functions ****************************************************************************/
/* --------------------------------------------------------------------------------------------- */

/**
 * Load widget history from the ${XDG_DATA_HOME}/mc/history file
 *
 * @param h WDialog object, the event group area
 * @param w Widget object whose history should be loaded. If NULL, history of all widgets of @h
 *                 will be loaded.
 */
void
history_load (const WDialog *h, Widget *w)
{
    char *profile;
    ev_history_load_save_t event_data;

    if (num_history_items_recorded == 0)  // this is how to disable
        return;

    profile = mc_config_get_full_path (MC_HISTORY_FILE);
    event_data.cfg = mc_config_init (profile, TRUE);
    event_data.receiver = w;

    mc_event_raise (h->event_group, MCEVENT_HISTORY_LOAD, &event_data);

    mc_config_deinit (event_data.cfg);
    g_free (profile);
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Save widget history to the ${XDG_DATA_HOME}/mc/history file
 *
 * @param h WDialog object, the event group area
 * @param w Widget object whose history should be saved. If NULL, history of all widgets of @h
 *                 will be saved.
 */
void
history_save (const WDialog *h, Widget *w)
{
    char *profile;
    int i;

    if (num_history_items_recorded == 0)  // this is how to disable
        return;

    profile = mc_config_get_full_path (MC_HISTORY_FILE);
    i = open (profile, O_CREAT | O_EXCL, S_IRUSR | S_IWUSR);
    if (i != -1)
        close (i);

    // Make sure the history is only readable by the user
    if (chmod (profile, S_IRUSR | S_IWUSR) != -1 || errno == ENOENT)
    {
        ev_history_load_save_t event_data;

        event_data.cfg = mc_config_init (profile, FALSE);
        event_data.receiver = w;

        mc_event_raise (h->event_group, MCEVENT_HISTORY_SAVE, &event_data);

        mc_config_save_file (event_data.cfg, NULL);
        mc_config_deinit (event_data.cfg);
    }

    g_free (profile);
}

/* --------------------------------------------------------------------------------------------- */

void
history_descriptor_init (history_descriptor_t *hd, int y, int x, GList *history, int current)
{
    hd->list = history;
    hd->y = y;
    hd->x = x;
    hd->current = current;
    hd->action = CK_IgnoreKey;
    hd->text = NULL;
    hd->max_width = 0;
    hd->listbox = listbox_new (1, 1, 2, 2, TRUE, NULL);
    // in most cases history list contains string only and no any other data
    hd->create = history_create_item;
    hd->release = history_release_item;
    hd->free = g_free;
}

/* --------------------------------------------------------------------------------------------- */

void
history_show (history_descriptor_t *hd)
{
    GList *z, *hi;
    size_t count;
    WDialog *query_dlg;
    history_dlg_data hist_data;
    int dlg_ret;
    gboolean above;

    if (hd == NULL || hd->list == NULL)
        return;

    hd->max_width = str_term_width1 (_ ("History")) + 2;

    for (z = hd->list; z != NULL; z = g_list_previous (z))
        hd->create (hd, z->data);
    // after this, the order of history items is following: recent at begin, oldest at end

    count = listbox_get_length (hd->listbox);

    hist_data.y = hd->y;
    hist_data.x = hd->x;
    hist_data.count = count;
    hist_data.max_width = hd->max_width;
    hist_data.filter = g_string_new ("");
    hist_data.charpoint = 0;
    // Keep the original entries, including their owned data, for the lifetime of the popup.
    hist_data.all_items = hd->listbox->list != NULL ? hd->listbox->list : g_queue_new ();
    hist_data.listbox = hd->listbox;
    hd->listbox->list = NULL;

    query_dlg = dlg_create (TRUE, 0, 0, 4, 4, WPOS_KEEP_DEFAULT, TRUE, dialog_colors,
                            history_dlg_callback, NULL, "[History-query]", _ ("History"));
    query_dlg->data.p = &hist_data;

    /* this call makes list stick to all sides of dialog, effectively make
       it be resized with dialog */
    group_add_widget_autopos (GROUP (query_dlg), hd->listbox, WPOS_KEEP_ALL, NULL);

    /* to avoid diplicating of (calculating sizes in two places)
       code, call history_dlg_callback function here, to set dialog and
       controls positions.
       The main idea - create 4x4 dialog and add 2x2 list in
       center of it, and let dialog function resize it to needed size. */
    send_message (query_dlg, NULL, MSG_RESIZE, 0, NULL);

    above = WIDGET (query_dlg)->rect.y < hd->y;
    if (above)
        // History is above the base widget, so place the most recent item at the bottom.
        g_queue_reverse (hist_data.all_items);

    history_dlg_populate (&hist_data);

    if (above)
    {
        if (hd->current < 0 || (size_t) hd->current >= count)
            listbox_select_last (hd->listbox);
        else
            listbox_set_current (hd->listbox, count - 1 - (size_t) hd->current);
    }
    else
    {
        // history is below base widget -- keep order to place recent item on top
        if (hd->current > 0)
            listbox_set_current (hd->listbox, hd->current);
    }

    dlg_ret = dlg_run (query_dlg);
    if (dlg_ret != B_CANCEL)
    {
        char *q;

        switch (dlg_ret)
        {
        case B_EDIT:
            hd->action = CK_Edit;
            break;
        case B_VIEW:
            hd->action = CK_View;
            break;
        default:
            hd->action = CK_Enter;
        }

        listbox_get_current (hd->listbox, &q, NULL);
        hd->text = g_strdup (q);
    }

    // get modified history from dialog
    z = NULL;
    for (hi = hist_data.all_items->head; hi != NULL; hi = g_list_next (hi))
        // history is being reverted here again
        z = g_list_prepend (z, hd->release (hd, LENTRY (hi->data)));

    // restore history direction
    if (above)
        z = g_list_reverse (z);

    g_string_free (hist_data.filter, TRUE);
    widget_destroy (WIDGET (query_dlg));
    g_queue_free_full (hist_data.all_items, history_entry_free);

    hd->list = g_list_first (hd->list);
    g_list_free_full (hd->list, hd->free);
    hd->list = g_list_last (z);
}

/* --------------------------------------------------------------------------------------------- */
