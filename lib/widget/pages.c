/*
   Widgets for the M-Commander
   WPages: a stack of pages with one of them shown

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

/** \file pages.c
 *  \brief Source: WPages widget, a stack of pages with one of them shown
 */

#include <config.h>

#include "lib/global.h"
#include "lib/tty/tty.h"
#include "lib/widget.h"

/*** global variables ****************************************************************************/

/*** file scope macro definitions ****************************************************************/

/*** file scope type declarations ****************************************************************/

/*** forward declarations (file scope functions) *************************************************/

/*** file scope variables ************************************************************************/

/* --------------------------------------------------------------------------------------------- */
/*** file scope functions ************************************************************************/
/* --------------------------------------------------------------------------------------------- */

static WGroup *
pages_current_page (const WPages *p)
{
    const WGroup *g = CONST_GROUP (p);

    return g->current != NULL ? GROUP (g->current->data) : NULL;
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Keep the current widget if requested and focusable. Otherwise select the first focusable widget.
 */

static void
pages_page_fix_current (WGroup *page, gboolean keep)
{
    GList *l;

    if (keep && page->current != NULL && widget_is_focusable (WIDGET (page->current->data)))
        return;

    for (l = page->widgets; l != NULL; l = g_list_next (l))
        if (widget_is_focusable (WIDGET (l->data)))
        {
            page->current = l;
            return;
        }
}

/* --------------------------------------------------------------------------------------------- */

static void
pages_suspend_others (WPages *p)
{
    GList *l;

    for (l = GROUP (p)->widgets; l != NULL; l = g_list_next (l))
        if (l != GROUP (p)->current && !widget_get_state (WIDGET (l->data), WST_SUSPENDED))
            widget_set_state (WIDGET (l->data), WST_SUSPENDED, TRUE);
}

/* --------------------------------------------------------------------------------------------- */

static cb_ret_t
pages_set_state (Widget *w, widget_state_t state, gboolean enable)
{
    cb_ret_t ret;

    ret = group_default_set_state (w, state, enable);

    // activating the group also activates hidden pages, suspend them again
    if (state == WST_ACTIVE && enable)
        pages_suspend_others (PAGES (w));

    return ret;
}

/* --------------------------------------------------------------------------------------------- */

static gboolean
pages_should_forward_message (widget_msg_t msg)
{
    return (msg == MSG_NOTIFY || msg == MSG_POST_KEY || msg == MSG_CHANGED_FOCUS);
}

/* --------------------------------------------------------------------------------------------- */

static cb_ret_t
pages_send_to_owner (Widget *w, Widget *sender, widget_msg_t msg, int parm, void *data)
{
    if (widget_is_top (w))
        return MSG_NOT_HANDLED;

    return send_message (w->owner, sender, msg, parm, data);
}

/* --------------------------------------------------------------------------------------------- */

static cb_ret_t
pages_page_callback (Widget *w, Widget *sender, widget_msg_t msg, int parm, void *data)
{
    if (pages_should_forward_message (msg))
        return pages_send_to_owner (w, sender, msg, parm, data);

    return group_default_callback (w, sender, msg, parm, data);
}

/* --------------------------------------------------------------------------------------------- */

static void
pages_init (WPages *p)
{
    GList *l;

    for (l = GROUP (p)->widgets; l != NULL; l = g_list_next (l))
    {
        WGroup *page = GROUP (l->data);
        gboolean chosen = FALSE;

        if (p->init_focus != NULL)
        {
            const Widget *o;

            for (o = p->init_focus; o != NULL && !widget_is_top (o); o = WIDGET (o->owner))
                if (WIDGET (o->owner) == WIDGET (page))
                {
                    chosen = TRUE;
                    break;
                }
        }

        // override the group's default selection unless pages_select_widget() set the initial focus
        pages_page_fix_current (page, chosen);
    }
}

/* --------------------------------------------------------------------------------------------- */

static void
pages_draw (WPages *p)
{
    Widget *w = WIDGET (p);
    const int *colors = widget_get_colors (w);

    // a short page must not leave what a long one drew
    tty_setcolor (colors[DLG_COLOR_NORMAL]);
    tty_fill_region (w->rect.y, w->rect.x, w->rect.lines, w->rect.cols, ' ');
    (void) group_default_callback (w, NULL, MSG_DRAW, 0, NULL);
}

/* --------------------------------------------------------------------------------------------- */

static int
pages_handle_mouse_event (Widget *w, Gpm_Event *event)
{
    WGroup *page = pages_current_page (PAGES (w));

    if (page == NULL || !widget_get_state (WIDGET (page), WST_VISIBLE))
        return MOU_UNHANDLED;

    return WIDGET (page)->mouse_handler (WIDGET (page), event);
}

/* --------------------------------------------------------------------------------------------- */
/*** public functions ****************************************************************************/
/* --------------------------------------------------------------------------------------------- */

cb_ret_t
pages_callback (Widget *w, Widget *sender, widget_msg_t msg, int parm, void *data)
{
    WPages *p = PAGES (w);
    WGroup *page = pages_current_page (p);

    switch (msg)
    {
    case MSG_INIT:
        (void) group_default_callback (w, sender, msg, parm, data);
        pages_init (p);
        return MSG_HANDLED;

    case MSG_NOTIFY:
        if (p->tabset != NULL && sender == WIDGET (p->tabset))
        {
            pages_set_current (p, parm);
            return MSG_HANDLED;
        }
        return pages_send_to_owner (w, sender, msg, parm, data);

    case MSG_POST_KEY:
    case MSG_CHANGED_FOCUS:
        return pages_send_to_owner (w, sender, msg, parm, data);

    case MSG_HOTKEY:
        return page != NULL ? send_message (page, sender, MSG_HOTKEY, parm, data) : MSG_NOT_HANDLED;

    case MSG_CURSOR:
        return page != NULL ? send_message (page, sender, MSG_CURSOR, parm, data) : MSG_NOT_HANDLED;

    case MSG_DRAW:
        pages_draw (p);
        return MSG_HANDLED;

    default:
        return group_default_callback (w, sender, msg, parm, data);
    }
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Create a stack of pages.
 *
 * Tab and the arrows go through the widgets of the current page, see WOP_NAVIGATE_INSIDE.
 *
 * @param y line of the widget
 * @param x column of the widget
 * @param lines height of the widget and of each page
 * @param cols width of the widget and of each page
 *
 * @return new WPages with no page
 */

WPages *
pages_new (int y, int x, int lines, int cols)
{
    WRect r = { y, x, lines, cols };
    WPages *p;
    Widget *w;

    p = g_new0 (WPages, 1);
    w = WIDGET (p);
    group_init (GROUP (p), &r, pages_callback, NULL);
    w->options |= WOP_SELECTABLE | WOP_NAVIGATE_INSIDE | WOP_WANT_HOTKEY | WOP_WANT_CURSOR;
    w->set_state = pages_set_state;
    w->mouse_handler = pages_handle_mouse_event;

    return p;
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Add a page.
 *
 * The page covers the whole WPages. Add widgets to it with coordinates relative to it. The first
 * page added is the current one. Add the pages before the dialog runs.
 *
 * @param p WPages object
 *
 * @return the new page
 */

WGroup *
pages_add (WPages *p)
{
    WGroup *g = GROUP (p);
    GList *current = g->current;
    WGroup *page;
    WRect r;

    page = g_new0 (WGroup, 1);
    rect_init (&r, 0, 0, WIDGET (p)->rect.lines, WIDGET (p)->rect.cols);
    group_init (page, &r, pages_page_callback, NULL);
    WIDGET (page)->options |=
        WOP_SELECTABLE | WOP_NAVIGATE_INSIDE | WOP_WANT_HOTKEY | WOP_WANT_CURSOR;
    // group_add_widget () puts the new widget after the current one and makes it current
    g->current = g_list_last (g->widgets);
    group_add_widget (g, page);
    if (current != NULL)
        g->current = current;

    return page;
}

/* --------------------------------------------------------------------------------------------- */

int
pages_get_count (const WPages *p)
{
    return (int) g_list_length (CONST_GROUP (p)->widgets);
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Get the current page.
 *
 * @param p WPages object
 *
 * @return index of the page, or -1 when there are none
 */

int
pages_get_current (const WPages *p)
{
    const WGroup *g = CONST_GROUP (p);

    return g->current != NULL ? g_list_position (g->widgets, g->current) : -1;
}

/* --------------------------------------------------------------------------------------------- */

WGroup *
pages_get_page (const WPages *p, int index)
{
    GList *l = index >= 0 ? g_list_nth (CONST_GROUP (p)->widgets, (guint) index) : NULL;

    return l != NULL ? GROUP (l->data) : NULL;
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Show a page.
 *
 * The page gets the focus when WPages has it, on the widget it had before; when that one cannot
 * take the focus now, on its first one that can. Update the tabset without sending MSG_NOTIFY.
 *
 * @param p WPages object
 * @param index index of the page
 */

void
pages_set_current (WPages *p, int index)
{
    Widget *w = WIDGET (p);
    WGroup *g = GROUP (p);
    GList *l;
    Widget *old;
    Widget *page;
    gboolean active, focused;

    l = index >= 0 ? g_list_nth (g->widgets, (guint) index) : NULL;
    if (l == NULL || l == g->current)
        return;

    old = g->current != NULL ? WIDGET (g->current->data) : NULL;
    page = WIDGET (l->data);
    active = widget_get_state (w, WST_ACTIVE);
    focused = active && widget_get_state (w, WST_FOCUSED);

    if (active && old != NULL)
    {
        // suspending does not take the focus away
        if (focused)
            widget_set_state (old, WST_FOCUSED, FALSE);
        widget_set_state (old, WST_SUSPENDED, TRUE);
    }

    g->current = l;

    if (active)
    {
        pages_page_fix_current (GROUP (page), TRUE);
        widget_set_state (page, WST_ACTIVE, TRUE);
        if (focused)
            widget_set_state (page, WST_FOCUSED, TRUE);
        widget_draw (w);
        // the cursor goes back to the widget in focus, which may be the tabset
        if (!widget_is_top (w))
            widget_update_cursor (WIDGET (widget_get_dialog (w)));
    }

    if (p->tabset != NULL)
        tabset_set_current (p->tabset, index);
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Show the next or the previous page without wrapping.
 */

void
pages_step (WPages *p, gboolean next)
{
    const int current = pages_get_current (p);

    if (current >= 0)
        pages_set_current (p, current + (next ? 1 : -1));
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Keep a tabset in step with the pages: a tab chosen shows its page, a page shown chooses its tab.
 * The tabset and WPages must live in the same dialog.
 *
 * @param p WPages object
 * @param t WTabset object, NULL for none
 */

void
pages_set_tabset (WPages *p, WTabset *t)
{
    p->tabset = t;

    if (t != NULL)
    {
        tabset_set_client (t, WIDGET (p));
        if (pages_get_current (p) >= 0)
            tabset_set_current (t, pages_get_current (p));
    }
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Show the page of a widget and give the widget the focus, e.g. a field that failed the checks
 * when OK was pressed. Before the dialog runs the widget is where the focus starts.
 *
 * @param p WPages object
 * @param w widget on one of the pages
 */

void
pages_select_widget (WPages *p, Widget *w)
{
    Widget *page;

    for (page = w; page != NULL && !widget_is_top (page); page = WIDGET (page->owner))
        if (WIDGET (page->owner) == WIDGET (p))
            break;

    if (page == NULL || widget_is_top (page))
        return;

    pages_set_current (p, g_list_index (GROUP (p)->widgets, page));

    if (!widget_get_state (WIDGET (p), WST_ACTIVE))
        p->init_focus = w;

    widget_select_chain (w);
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Get the WPages a widget lives in.
 *
 * @param w widget
 *
 * @return the WPages, or NULL when the widget is on no page
 */

WPages *
pages_find (const Widget *w)
{
    const Widget *o;

    for (o = w; o != NULL && !widget_is_top (o); o = CONST_WIDGET (o->owner))
        if (CONST_WIDGET (o->owner)->callback == pages_callback)
            return PAGES (o->owner);

    return NULL;
}

/* --------------------------------------------------------------------------------------------- */
