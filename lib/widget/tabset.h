/** \file tabset.h
 *  \brief Header: WTabset widget, a row or a column of tabs
 */

#ifndef MC__WIDGET_TABSET_H
#define MC__WIDGET_TABSET_H

/*** typedefs(not structures) and defined constants **********************************************/

#define TABSET(x) ((WTabset *) (x))

/* What tabset_tab_at () gives for the arrows that scroll the tabs */
#define TABSET_ARROW_LEFT  (-2)
#define TABSET_ARROW_RIGHT (-3)

/*** enums ***************************************************************************************/

/*** structures declarations (and typedefs of structures)*****************************************/

/*
 * A row of tabs, or a column of them, a tab a line, one of them current.  Each change is sent to
 * the client, the owner when there is none, as MSG_NOTIFY with the tabset as the sender.  The
 * hotkey of a tab works from anywhere in the group.
 */
typedef struct
{
    Widget widget;
    GPtrArray *tabs;  // tabset_tab_t
    int current;
    int first;             // the first tab seen, when they do not all fit
    gboolean scrolled;     // moved by an arrow: the current tab may be out of sight
    Widget *client;        // told of the changes; NULL for the owner
    gboolean transparent;  // draws its tabs alone: between them what is under it, a frame
    int gap;               // the columns between two tabs
    gboolean vertical;     // a column: a tab a line, Up and Down go from tab to tab
} WTabset;

/*** global variables defined in .c file *********************************************************/

extern const global_keymap_t *tabset_map;

/*** declarations of public functions ************************************************************/

WTabset *tabset_new (int y, int x, int cols, const char *const *labels);
WTabset *tabset_new_plain (int y, int x, int cols, const char *const *labels);

int tabset_get_count (const WTabset *t);
int tabset_get_current (const WTabset *t);
void tabset_set_current (WTabset *t, int index);
void tabset_set_note (WTabset *t, int index, const char *note);
void tabset_set_client (WTabset *t, Widget *client);
void tabset_set_transparent (WTabset *t, gboolean transparent);
void tabset_set_gap (WTabset *t, int gap);
void tabset_set_vertical (WTabset *t, gboolean vertical);
int tabset_get_width (const WTabset *t);
int tabset_get_row_width (const WTabset *t);
int tabset_tab_at (const WTabset *t, int x);
int tabset_tab_at_line (const WTabset *t, int y);

/*** inline functions ****************************************************************************/

#endif
