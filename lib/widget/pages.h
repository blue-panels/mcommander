/** \file pages.h
 *  \brief Header: WPages widget, a stack of pages with one of them shown
 */

#ifndef MC__WIDGET_PAGES_H
#define MC__WIDGET_PAGES_H

/*** typedefs(not structures) and defined constants **********************************************/

#define PAGES(x) ((WPages *) (x))

/*** enums ***************************************************************************************/

/*** structures declarations (and typedefs of structures)*****************************************/

/*
 * A stack of pages, each a WGroup, one of them current. The other pages keep their widgets and
 * their state, but are suspended: they are not drawn, take no keys, hotkeys or mouse, and Tab
 * does not go into them. The messages of the widgets of a page (MSG_NOTIFY, MSG_POST_KEY,
 * MSG_CHANGED_FOCUS) go on to the owner of WPages with their sender, as if the widgets were in
 * the dialog. A dialog has one WPages at most.
 */
typedef struct
{
    WGroup base;
    WTabset *tabset;     // kept in step with the current page; NULL for none
    Widget *init_focus;  // chosen by pages_select_widget () before the dialog runs
} WPages;

/*** global variables defined in .c file *********************************************************/

/*** declarations of public functions ************************************************************/

WPages *pages_new (int y, int x, int lines, int cols);
WGroup *pages_add (WPages *p);

int pages_get_count (const WPages *p);
int pages_get_current (const WPages *p);
WGroup *pages_get_page (const WPages *p, int index);
void pages_set_current (WPages *p, int index);
void pages_step (WPages *p, gboolean next);

void pages_set_tabset (WPages *p, WTabset *t);
void pages_select_widget (WPages *p, Widget *w);
WPages *pages_find (const Widget *w);

cb_ret_t pages_callback (Widget *w, Widget *sender, widget_msg_t msg, int parm, void *data);

/*** inline functions ****************************************************************************/

#endif
