/*
   Widgets for the M-Commander
   WTabset: a row or a column of tabs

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

/** \file tabset.c
 *  \brief Source: WTabset widget, a row of tabs
 */

#include <config.h>

#include <string.h>

#include "lib/global.h"
#include "lib/tty/tty.h"
#include "lib/strutil.h"
#include "lib/widget.h"

/*** global variables ****************************************************************************/

const global_keymap_t *tabset_map = NULL;

/*** file scope macro definitions ****************************************************************/

/* "[<] " and " [>]": an arrow and the column beside it */
#define TABSET_ARROW_WIDTH 4
// narrower than this, the arrows would overlap or run past the widget
#define TABSET_ARROWS_MIN (2 * (TABSET_ARROW_WIDTH - 1))

/*** file scope type declarations ****************************************************************/

typedef struct
{
    hotkey_t label;
    char *note;  // NULL for none
} tabset_tab_t;

/*** forward declarations (file scope functions) *************************************************/

/*** file scope variables ************************************************************************/

/* --------------------------------------------------------------------------------------------- */
/*** file scope functions ************************************************************************/
/* --------------------------------------------------------------------------------------------- */

static void
tabset_tab_free (gpointer data)
{
    tabset_tab_t *tab = (tabset_tab_t *) data;

    hotkey_free (tab->label);
    g_free (tab->note);
    g_free (tab);
}

/* --------------------------------------------------------------------------------------------- */

static const tabset_tab_t *
tabset_tab (const WTabset *t, int index)
{
    return (const tabset_tab_t *) g_ptr_array_index (t->tabs, index);
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Get the width of a tab, "[ Name note ]".
 */
static int
tabset_tab_width (const tabset_tab_t *tab)
{
    int width = hotkey_width (tab->label);

    if (tab->note != NULL && *tab->note != '\0')
        width += 1 + str_term_width1 (tab->note);
    return width + 4;
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Check whether the tabs do not fit the widget.
 *
 * Then "[<] " and " [>]" at its ends scroll them.
 */
static gboolean
tabset_overflow (const WTabset *t)
{
    return tabset_get_row_width (t) > CONST_WIDGET (t)->rect.cols;
}

/* --------------------------------------------------------------------------------------------- */

static void
tabset_area (const WTabset *t, int *left, int *width)
{
    const int cols = WIDGET (t)->rect.cols;

    if (tabset_overflow (t))
    {
        *left = TABSET_ARROW_WIDTH;
        *width = MAX (cols - 2 * TABSET_ARROW_WIDTH, 0);
    }
    else
    {
        *left = 0;
        *width = cols;
    }
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Get the column of a tab from the left of the widget.
 *
 * @return the column, or -1 when the tab is not seen whole
 */
static int
tabset_tab_x (const WTabset *t, int index)
{
    int left, width, x, i;

    if (index < t->first || index >= (int) t->tabs->len)
        return -1;
    tabset_area (t, &left, &width);
    x = left;
    for (i = t->first; i < index; i++)
        x += tabset_tab_width (tabset_tab (t, i)) + t->gap;
    if (x + tabset_tab_width (tabset_tab (t, index)) > left + width)
        return -1;
    return x;
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Choose the first tab seen so that the current one is seen whole.
 */
static void
tabset_show_current (WTabset *t)
{
    if (t->current < 0)
        return;
    if (t->vertical)
    {
        const int lines = MAX (WIDGET (t)->rect.lines, 1);

        if (t->current < t->first)
            t->first = t->current;
        else if (t->current >= t->first + lines)
            t->first = t->current - lines + 1;
        t->first = MAX (t->first, 0);
        return;
    }
    if (!tabset_overflow (t))
    {
        t->first = 0;
        return;
    }
    if (t->current < t->first)
        t->first = t->current;
    while (t->first < t->current && tabset_tab_x (t, t->current) < 0)
        t->first++;
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Redraw after a change.
 *
 * The owner is redrawn too when it draws what is between the tabs.
 */
static void
tabset_redraw (WTabset *t)
{
    Widget *w = WIDGET (t);

    if (t->transparent && w->owner != NULL)
        widget_draw (WIDGET (w->owner));
    else
        widget_draw (w);
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Scroll the tabs by @step.
 *
 * The current tab stays the same.
 */
static void
tabset_scroll (WTabset *t, int step)
{
    const int first = t->first + step;

    if (!tabset_overflow (t) || first < 0 || first >= (int) t->tabs->len)
        return;
    if (step > 0 && tabset_tab_x (t, (int) t->tabs->len - 1) >= 0)
        return;
    t->first = first;
    t->scrolled = TRUE;
    tabset_redraw (t);
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Make a tab current on the user's choice and tell the client.
 */
static void
tabset_choose (WTabset *t, int index)
{
    Widget *w = WIDGET (t);
    Widget *client;

    if (index < 0 || index >= (int) t->tabs->len || index == t->current)
        return;
    t->current = index;
    t->scrolled = FALSE;
    tabset_show_current (t);
    tabset_redraw (t);
    client = t->client != NULL ? t->client : WIDGET (w->owner);
    if (client != NULL)
        send_message (client, w, MSG_NOTIFY, index, NULL);
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Draw a tab where the cursor is: "[ Name note ]", @color, the hotkey in @hot.
 */
static void
tabset_draw_tab (const tabset_tab_t *tab, int color, int hot)
{
    tty_setcolor (color);
    tty_print_string ("[ ");
    tty_print_string (tab->label.start);
    if (tab->label.hotkey != NULL)
    {
        tty_setcolor (hot);
        tty_print_string (tab->label.hotkey);
        tty_setcolor (color);
    }
    if (tab->label.end != NULL)
        tty_print_string (tab->label.end);
    if (tab->note != NULL && *tab->note != '\0')
    {
        tty_print_char (' ');
        tty_print_string (tab->note);
    }
    tty_print_string (" ]");
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Draw a column of tabs, a tab a line from the first seen.
 */
static void
tabset_draw_vertical (WTabset *t)
{
    Widget *w = WIDGET (t);
    const int *colors = widget_get_colors (w);
    const gboolean focused = widget_get_state (w, WST_FOCUSED);
    int line;

    tabset_show_current (t);
    for (line = 0; line < w->rect.lines; line++)
    {
        const int i = t->first + line;

        if (!t->transparent)
        {
            tty_setcolor (colors[DLG_COLOR_NORMAL]);
            tty_draw_hline (w->rect.y + line, w->rect.x, ' ', w->rect.cols);
        }
        if (i < (int) t->tabs->len)
        {
            const gboolean current = i == t->current;
            const int color = current
                ? colors[focused ? DLG_COLOR_SELECTED_FOCUS : DLG_COLOR_SELECTED_NORMAL]
                : colors[DLG_COLOR_NORMAL];

            widget_gotoyx (w, line, 0);
            tabset_draw_tab (tabset_tab (t, i), color,
                             current ? color : colors[DLG_COLOR_HOT_NORMAL]);
        }
    }
    if (focused && t->current >= t->first)
        widget_gotoyx (w, t->current - t->first, 2);
}

/* --------------------------------------------------------------------------------------------- */

static void
tabset_draw (WTabset *t)
{
    Widget *w = WIDGET (t);
    const int *colors = widget_get_colors (w);
    const gboolean focused = widget_get_state (w, WST_FOCUSED);
    int left, width, x;
    guint i;

    if (t->vertical)
    {
        tabset_draw_vertical (t);
        return;
    }
    if (!tabset_overflow (t))
        t->scrolled = FALSE;
    if (!t->scrolled)
        tabset_show_current (t);
    tabset_area (t, &left, &width);
    if (!t->transparent)
    {
        tty_setcolor (colors[DLG_COLOR_NORMAL]);
        tty_draw_hline (w->rect.y, w->rect.x, ' ', w->rect.cols);
    }
    if (tabset_overflow (t) && w->rect.cols >= TABSET_ARROWS_MIN)
    {
        // the arrows, in the color of a hotkey where there are tabs to scroll to
        tty_setcolor (t->first > 0 ? colors[DLG_COLOR_HOT_NORMAL] : colors[DLG_COLOR_NORMAL]);
        widget_gotoyx (w, 0, 0);
        tty_print_string ("[<]");
        tty_setcolor (tabset_tab_x (t, (int) t->tabs->len - 1) < 0 ? colors[DLG_COLOR_HOT_NORMAL]
                                                                   : colors[DLG_COLOR_NORMAL]);
        widget_gotoyx (w, 0, w->rect.cols - (TABSET_ARROW_WIDTH - 1));
        tty_print_string ("[>]");
    }
    x = left;
    for (i = (guint) MAX (t->first, 0); i < t->tabs->len; i++)
    {
        const tabset_tab_t *tab = tabset_tab (t, (int) i);
        const int tab_width = tabset_tab_width (tab);
        const gboolean current = (int) i == t->current;
        const int color = current
            ? colors[focused ? DLG_COLOR_SELECTED_FOCUS : DLG_COLOR_SELECTED_NORMAL]
            : colors[DLG_COLOR_NORMAL];
        const int hot = current ? color : colors[DLG_COLOR_HOT_NORMAL];

        if (x + tab_width > left + width)
            break;
        widget_gotoyx (w, 0, x);
        tabset_draw_tab (tab, color, hot);
        x += tab_width;
        if (t->gap > 0 && i + 1 < t->tabs->len)
        {
            tty_setcolor (colors[DLG_COLOR_NORMAL]);
            tty_draw_hline (w->rect.y, w->rect.x + x, ' ', MIN (t->gap, left + width - x));
        }
        x += t->gap;
    }
    if (focused && t->current >= 0 && tabset_tab_x (t, t->current) >= 0)
        widget_gotoyx (w, 0, tabset_tab_x (t, t->current) + 2);
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Run a command of the tabset keymap. Leave navigation perpendicular to the tab row or column to
 * the owner.
 */
static cb_ret_t
tabset_execute_cmd (WTabset *t, long command)
{
    switch (command)
    {
    case CK_Left:
    case CK_Up:
        if (t->vertical != (command == CK_Up))
            return MSG_NOT_HANDLED;
        tabset_choose (t, t->current - 1);
        return MSG_HANDLED;

    case CK_Right:
    case CK_Down:
        if (t->vertical != (command == CK_Down))
            return MSG_NOT_HANDLED;
        tabset_choose (t, t->current + 1);
        return MSG_HANDLED;

    case CK_Top:
        tabset_choose (t, 0);
        return MSG_HANDLED;

    case CK_Bottom:
        tabset_choose (t, (int) t->tabs->len - 1);
        return MSG_HANDLED;

    default:
        return MSG_NOT_HANDLED;
    }
}

/* --------------------------------------------------------------------------------------------- */

static cb_ret_t
tabset_callback (Widget *w, Widget *sender, widget_msg_t msg, int parm, void *data)
{
    WTabset *t = TABSET (w);
    guint i;

    switch (msg)
    {
    case MSG_HOTKEY:
        // the letter of a tab: from anywhere in the group
        for (i = 0; i < t->tabs->len; i++)
        {
            const tabset_tab_t *tab = tabset_tab (t, (int) i);

            if (tab->label.hotkey != NULL && g_ascii_tolower ((gchar) tab->label.hotkey[0]) == parm)
            {
                tabset_choose (t, (int) i);
                return MSG_HANDLED;
            }
        }
        return MSG_NOT_HANDLED;

    case MSG_KEY:
    {
        const long command = widget_lookup_key (w, parm);

        return command == CK_IgnoreKey ? MSG_NOT_HANDLED : tabset_execute_cmd (t, command);
    }

    case MSG_ACTION:
        return tabset_execute_cmd (t, parm);

    case MSG_CURSOR:
        if (t->vertical)
        {
            widget_gotoyx (w, MAX (t->current - t->first, 0), 2);
            return MSG_HANDLED;
        }
        else
        {
            // on the name of the current tab; at the start when it is not seen, inside the widget
            const int x = tabset_tab_x (t, t->current);

            widget_gotoyx (w, 0, x >= 0 ? MIN (x + 2, w->rect.cols - 1) : 0);
            return MSG_HANDLED;
        }

    case MSG_DRAW:
        tabset_draw (t);
        return MSG_HANDLED;

    case MSG_DESTROY:
        g_ptr_array_free (t->tabs, TRUE);
        return MSG_HANDLED;

    default:
        return widget_default_callback (w, sender, msg, parm, data);
    }
}

/* --------------------------------------------------------------------------------------------- */

static void
tabset_mouse_callback (Widget *w, mouse_msg_t msg, mouse_event_t *event)
{
    WTabset *t = TABSET (w);

    switch (msg)
    {
    case MSG_MOUSE_DOWN:
        widget_select (w);
        break;

    case MSG_MOUSE_CLICK:
        if (t->vertical)
        {
            const int index = tabset_tab_at_line (t, event->y);

            if (index >= 0 && event->x < tabset_tab_width (tabset_tab (t, index)))
                tabset_choose (t, index);
        }
        else
        {
            const int index = tabset_tab_at (t, event->x);

            if (index == TABSET_ARROW_LEFT)
                tabset_scroll (t, -1);
            else if (index == TABSET_ARROW_RIGHT)
                tabset_scroll (t, 1);
            else if (index >= 0)
                tabset_choose (t, index);
        }
        break;

    case MSG_MOUSE_SCROLL_UP:
        if (!t->vertical)
            tabset_scroll (t, -1);
        break;

    case MSG_MOUSE_SCROLL_DOWN:
        if (!t->vertical)
            tabset_scroll (t, 1);
        break;

    default:
        break;
    }
}

/* --------------------------------------------------------------------------------------------- */

static WTabset *
tabset_create (int y, int x, int cols, const char *const *labels, gboolean hotkeys)
{
    WRect r = { y, x, 1, MAX (cols, 1) };
    WTabset *t;
    Widget *w;

    t = g_new0 (WTabset, 1);
    w = WIDGET (t);
    widget_init (w, &r, tabset_callback, tabset_mouse_callback);
    w->options |= WOP_SELECTABLE | WOP_WANT_HOTKEY | WOP_WANT_CURSOR;
    w->keymap = tabset_map;
    t->tabs = g_ptr_array_new_with_free_func (tabset_tab_free);
    for (; labels != NULL && *labels != NULL; labels++)
    {
        tabset_tab_t *tab = g_new0 (tabset_tab_t, 1);

        if (hotkeys)
            tab->label = hotkey_new (*labels);
        else
            tab->label.start = g_strdup (*labels);
        g_ptr_array_add (t->tabs, tab);
    }
    t->current = t->tabs->len > 0 ? 0 : -1;
    return t;
}

/* --------------------------------------------------------------------------------------------- */
/*** public functions ****************************************************************************/
/* --------------------------------------------------------------------------------------------- */

/**
 * Create a row of tabs.
 *
 * @param y line of the widget
 * @param x column of the widget
 * @param cols width of the widget
 * @param labels names of the tabs, NULL-terminated, a hotkey after "&" in each
 *
 * @return new WTabset; the first tab is current
 */
WTabset *
tabset_new (int y, int x, int cols, const char *const *labels)
{
    return tabset_create (y, x, cols, labels, TRUE);
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Create a row of tabs with labels shown as they are.
 *
 * No hotkeys: "&" is an ordinary character. Use it for names of files and buffers.
 *
 * @param y line of the widget
 * @param x column of the widget
 * @param cols width of the widget
 * @param labels names of the tabs, NULL-terminated
 *
 * @return new WTabset; the first tab is current
 */
WTabset *
tabset_new_plain (int y, int x, int cols, const char *const *labels)
{
    return tabset_create (y, x, cols, labels, FALSE);
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Get the number of tabs.
 */
int
tabset_get_count (const WTabset *t)
{
    return (int) t->tabs->len;
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Get the current tab.
 *
 * @return index of the tab, or -1 when there are none
 */
int
tabset_get_current (const WTabset *t)
{
    return t->current;
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Make a tab current, as the owner chooses it.
 *
 * Nobody is told of the change.
 *
 * @param t WTabset object
 * @param index index of the tab
 */
void
tabset_set_current (WTabset *t, int index)
{
    if (index < 0 || index >= (int) t->tabs->len || index == t->current)
        return;
    t->current = index;
    t->scrolled = FALSE;
    tabset_show_current (t);
    tabset_redraw (t);
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Set the note shown after the name of a tab.
 *
 * @param t WTabset object
 * @param index index of the tab
 * @param note text after the name, "2" for "[ Headers 2 ]"; NULL or "" for none
 */
void
tabset_set_note (WTabset *t, int index, const char *note)
{
    tabset_tab_t *tab;

    if (index < 0 || index >= (int) t->tabs->len)
        return;
    tab = (tabset_tab_t *) g_ptr_array_index (t->tabs, index);
    if (g_strcmp0 (tab->note, note) == 0)
        return;
    g_free (tab->note);
    tab->note = note != NULL && *note != '\0' ? g_strdup (note) : NULL;
    tabset_redraw (t);
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Set the widget told of the changes.
 *
 * @param t WTabset object
 * @param client the widget, or NULL for the owner
 */
void
tabset_set_client (WTabset *t, Widget *client)
{
    t->client = client;
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Draw only the tabs.
 *
 * The owner draws what is between them and is redrawn when they change.
 *
 * @param t WTabset object
 * @param transparent TRUE to draw only the tabs
 */
void
tabset_set_transparent (WTabset *t, gboolean transparent)
{
    t->transparent = transparent;
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Set the blank columns between two tabs; there are none by default.
 *
 * @param t WTabset object
 * @param gap number of columns
 */
void
tabset_set_gap (WTabset *t, int gap)
{
    t->gap = MAX (gap, 0);
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Get the total width of all tabs, including gaps.
 */
int
tabset_get_row_width (const WTabset *t)
{
    int width = 0;
    guint i;

    for (i = 0; i < t->tabs->len; i++)
        width += tabset_tab_width (tabset_tab (t, (int) i)) + (i > 0 ? t->gap : 0);
    return width;
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Get the tab drawn at a column.
 *
 * @param t WTabset object
 * @param x column from the left of the widget
 *
 * @return index of the tab, TABSET_ARROW_LEFT or TABSET_ARROW_RIGHT for an arrow, -1 for none
 */
int
tabset_tab_at (const WTabset *t, int x)
{
    const int cols = WIDGET (t)->rect.cols;
    int i;

    if (tabset_overflow (t) && cols >= TABSET_ARROWS_MIN)
    {
        if (x >= 0 && x < TABSET_ARROW_WIDTH - 1)
            return TABSET_ARROW_LEFT;
        if (x >= cols - (TABSET_ARROW_WIDTH - 1) && x < cols)
            return TABSET_ARROW_RIGHT;
    }
    for (i = MAX (t->first, 0); i < (int) t->tabs->len; i++)
    {
        const int start = tabset_tab_x (t, i);

        if (start < 0)
            break;
        if (x >= start && x < start + tabset_tab_width (tabset_tab (t, i)))
            return i;
    }
    return -1;
}

/* --------------------------------------------------------------------------------------------- */

/* --------------------------------------------------------------------------------------------- */

/**
 * Make the tabs a column, a tab a line, or a row again.
 *
 * The owner gives the widget its lines; a column scrolls to its current tab when there are more
 * tabs than lines.
 *
 * @param t WTabset object
 * @param vertical TRUE for a column
 */
void
tabset_set_vertical (WTabset *t, gboolean vertical)
{
    t->vertical = vertical;
    t->first = 0;
    t->scrolled = FALSE;
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Get the width of the widest tab, the width a column of them needs.
 *
 * @param t WTabset object
 *
 * @return columns
 */
int
tabset_get_width (const WTabset *t)
{
    int width = 0;
    guint i;

    for (i = 0; i < t->tabs->len; i++)
        width = MAX (width, tabset_tab_width (tabset_tab (t, (int) i)));
    return width;
}

/* --------------------------------------------------------------------------------------------- */

/**
 * Get the tab drawn on a line of a column.
 *
 * @param t WTabset object
 * @param y line from the top of the widget
 *
 * @return index of the tab, -1 for none
 */
int
tabset_tab_at_line (const WTabset *t, int y)
{
    const int i = t->first + y;

    if (!t->vertical || y < 0 || y >= WIDGET (t)->rect.lines || i >= (int) t->tabs->len)
        return -1;
    return i;
}

/* --------------------------------------------------------------------------------------------- */
