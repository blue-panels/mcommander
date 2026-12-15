/*
   Default values and initialization of keybinding engine

   Copyright (C) 2009-2025
   Free Software Foundation, Inc.
   Copyright (C) 2026
   Ilia Maslakov <il.smind@gmail.com>

   Written by:
   Vitja Makarov, 2005
   Ilia Maslakov <il.smind@gmail.com>, 2009, 2010
   Andrew Borodin <aborodin@vmail.ru>, 2010-2021
   Ilia Maslakov <il.smind@gmail.com>, 2026

   This file is part of the M-Commander
   a fork of GNU Midnight Commander.

   M-Commander is free software: you can redistribute it
   and/or modify it under the terms of the GNU General Public License as
   published by the Free Software Foundation, either version 3 of the License,
   or (at your option) any later version.

   M-Commander is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <config.h>

#include "lib/global.h"

#include "lib/fileloc.h"
#include "lib/keybind.h"
#include "lib/mcconfig.h"  // mc_config_t
#include "lib/tty/key.h"   // tty_key_event()
#include "lib/util.h"
#include "lib/widget.h"  // dialog_map, input_map, listbox_map, menu_map, radio_map

#include "args.h"  // mc_args__keymap_file
#include "filemanager/panel.h"
#include "filemanager/filemanager.h"

#include "keymap.h"

/*** global variables ****************************************************************************/

/* Far mode: panel keys of Far Manager, see "Far mode" in the manual */
gboolean keymap_far_mode = FALSE;
/* Far mode: Alt with a character is the fast find of Far in the panels, see "Far mode" */
gboolean keymap_far_fast_find = FALSE;

GArray *filemanager_keymap = NULL;
GArray *filemanager_x_keymap = NULL;
GArray *panel_keymap = NULL;
GArray *dialog_keymap = NULL;
GArray *menu_keymap = NULL;
GArray *input_keymap = NULL;
GArray *listbox_keymap = NULL;
GArray *radio_keymap = NULL;
GArray *tabset_keymap = NULL;
GArray *tree_keymap = NULL;
GArray *help_keymap = NULL;
#ifdef ENABLE_EXT2FS_ATTR
GArray *chattr_keymap = NULL;
#endif
#ifdef USE_INTERNAL_EDIT
GArray *editor_keymap = NULL;
GArray *editor_x_keymap = NULL;
#endif
GArray *viewer_keymap = NULL;
GArray *viewer_hex_keymap = NULL;
GArray *viewer_struct_keymap = NULL;
#ifdef USE_DIFF_VIEW
GArray *diff_keymap = NULL;
#endif
#ifdef ENABLE_MCTERM
GArray *mcterm_keymap = NULL;
#endif

const global_keymap_t *filemanager_map = NULL;
const global_keymap_t *filemanager_x_map = NULL;
const global_keymap_t *panel_map = NULL;
const global_keymap_t *tree_map = NULL;
const global_keymap_t *help_map = NULL;
#ifdef ENABLE_EXT2FS_ATTR
const global_keymap_t *chattr_map = NULL;
#endif
#ifdef USE_INTERNAL_EDIT
const global_keymap_t *editor_map = NULL;
const global_keymap_t *editor_x_map = NULL;
#endif
const global_keymap_t *viewer_map = NULL;
const global_keymap_t *viewer_hex_map = NULL;
const global_keymap_t *viewer_struct_map = NULL;
#ifdef USE_DIFF_VIEW
const global_keymap_t *diff_map = NULL;
#endif
#ifdef ENABLE_MCTERM
const global_keymap_t *mcterm_map = NULL;
#endif

/*** file scope macro definitions ****************************************************************/

/*** file scope type declarations ****************************************************************/

/* default keymaps in ini (key=value) format */
typedef struct global_keymap_ini_t
{
    const char *key;
    const char *value;
} global_keymap_ini_t;

/*** forward declarations (file scope functions) *************************************************/

/*** file scope variables ************************************************************************/

/* Far mode: the keymaps of the file manager, the panels and the edit lines without the keymaps of
   the user, which the fast find of Far tells the bindings of the user from */
#define FAR_FAST_FIND_SECTIONS 3
static GArray *far_fast_find_base[FAR_FAST_FIND_SECTIONS] = { NULL, NULL, NULL };
/* Far mode: the Alt keys that keep their actions in the fast find of Far, found once per load */
static GHashTable *far_fast_find_kept_keys = NULL;

/* midnight */
static const global_keymap_ini_t default_filemanager_keymap[] = {
    { "ChangePanel", "tab; ctrl-i" },
    { "Help", "f1" },
    { "UserMenu", "f2" },
    { "View", "f3" },
    { "Edit", "f4" },
    { "Copy", "f5" },
    { "Move", "f6" },
    { "MakeDir", "f7" },
    { "Delete", "f8" },
    { "Menu", "f9" },
    { "Quit", "f10" },
    { "MenuLastSelected", "f19" },
    { "QuitQuiet", "f20" },
    { "History", "alt-h" },
    { "EditorViewerHistory", "alt-shift-e" },
    { "DirSize", "ctrl-space" },
    // Copy useful information to the command line
    { "PutCurrentPath", "alt-a" },
    { "PutOtherPath", "alt-shift-a" },
    { "PutCurrentSelected", "alt-enter; ctrl-enter" },
    { "PutCurrentFullSelected", "ctrl-shift-enter" },
    { "CdQuick", "alt-c" },
    // To access the directory hotlist
    { "HotList", "ctrl-backslash" },
    // Suspend
    { "Suspend", "ctrl-z" },
    // The filtered view command
    { "ViewFiltered", "alt-exclamation" },
    // Find file
    { "Find", "alt-question" },
    { "CommandPalette", "alt-shift-p" },
    // Panel refresh
    { "Reread", "ctrl-r" },
    // Switch listing between long, user defined and full formats
    // Swap panels
    { "Swap", "ctrl-u" },
    // Resize panels
    { "SplitEqual", "alt-equal" },
    { "SplitMore", "alt-shift-right" },
    { "SplitLess", "alt-shift-left" },
    // View output
    { "Shell", "ctrl-o" },
    { "ShowHidden", "alt-dot" },
    { "SplitVertHoriz", "alt-comma" },
    { "ExtendedKeyMap", "ctrl-x" },
    { "Enter", "enter" },
    // Select/unselect group
    { "Select", "kpplus" },
    { "Unselect", "kpminus" },
    { "SelectInvert", "kpasterisk" },
    // List of screens
    { "ScreenList", "alt-prime" },
    // Drive change (like Far Manager Alt-F1/Alt-F2)
    { "PluginDriveLeft", "alt-f1" },
    { "PluginDriveRight", "alt-f2" },
#ifdef ENABLE_MCTERM
    { "PanelToggleLeft", "ctrl-f1" },
    { "PanelToggleRight", "ctrl-f2" },
#endif
    {
        NULL,
        NULL,
    },
};

static const global_keymap_ini_t default_filemanager_x_keymap[] = {
    { "CompareDirs", "d" },
#ifdef USE_DIFF_VIEW
    { "CompareFiles", "f" },
#endif
    { "PutCurrentPath", "p" },
    { "PutOtherPath", "ctrl-p" },
    { "PutCurrentTagged", "t" },
    { "PutOtherTagged", "ctrl-t" },
    { "ChangeMode", "c" },
    { "ChangeOwn", "o" },
#ifdef ENABLE_EXT2FS_ATTR
    { "ChangeAttributes", "e" },
#endif
    { "PutCurrentLink", "r" },
    { "PutOtherLink", "ctrl-r" },
    { "Link", "l" },
    { "LinkSymbolic", "s" },
    { "LinkSymbolicRelative", "v" },
    { "LinkSymbolicEdit", "ctrl-s" },
    { "PanelInfo", "i" },
    { "PanelQuickView", "q" },
    { "HotListAdd", "h" },
#ifdef ENABLE_BACKGROUND
    { "Jobs", "j" },
#endif
    { "ExternalPanelize", "!" },
    {
        NULL,
        NULL,
    },
};

/* panel */
static const global_keymap_ini_t default_panel_keymap[] = {
    { "PanelModes", "alt-t" },
    { "PanelOtherCd", "alt-o" },
    { "PanelOtherCdLink", "alt-l" },
    { "CopySingle", "f15" },
    { "DeleteSingle", "f18" },
    { "Enter", "enter" },
    { "EditNew", "f14" },
    { "MoveSingle", "f16" },
    { "SelectInvert", "alt-asterisk" },
    { "Select", "alt-plus" },
    { "Unselect", "alt-minus" },
    { "ViewRaw", "f13" },
    { "CdChild", "ctrl-pgdn" },
    { "CdParent", "ctrl-pgup" },
    { "History", "alt-shift-h" },
    { "HistoryNext", "alt-u" },
    { "HistoryPrev", "alt-y" },
    { "BottomOnScreen", "alt-j" },
    { "MiddleOnScreen", "alt-r" },
    { "TopOnScreen", "alt-g" },
    { "Mark", "insert; ctrl-t" },
    { "MarkDown", "shift-down" },
    { "MarkUp", "shift-up" },
    { "MarkPageUp", "shift-pgup" },
    { "MarkPageDown", "shift-pgdn" },
    { "MarkToHome", "shift-home" },
    { "MarkToEnd", "shift-end" },
    { "MarkLeft", "shift-left" },
    { "MarkRight", "shift-right" },
    { "Up", "up; ctrl-p" },
    { "Down", "down; ctrl-n" },
    { "Left", "left" },
    { "Right", "right" },
    { "Top", "alt-lt; home; a1" },
    { "Bottom", "alt-gt; end; c1" },
    { "PageDown", "pgdn; ctrl-v" },
    { "PageUp", "pgup; alt-v" },
    { "SelectCodepage", "alt-e" },
    // Keep both traditional quick-search bindings; quick filter uses shifted Alt-S.
    { "Search", "ctrl-s; alt-s" },
    { "QuickFilter", "alt-shift-s" },
    { "PanelOtherSync", "alt-i" },
    { "PluginConsole", "alt-f3" },
    {
        NULL,
        NULL,
    },
};

/* dialog */
static const global_keymap_ini_t default_dialog_keymap[] = {
    { "Ok", "enter" },
    { "Cancel", "f10; esc; ctrl-g" },
    { "Up", "up; left" },
    { "Down", "down; right" },
#if 0
    {"Left", "up; left"},
    {"Right", "down; right"},
#endif
    { "Help", "f1" },
    { "Suspend", "ctrl-z" },
    { "Refresh", "ctrl-l" },
    { "PageNext", "ctrl-pgdn" },
    { "PagePrev", "ctrl-pgup" },
    { "ScreenList", "alt-prime" },
    { "ScreenNext", "alt-rbrace" },
    { "ScreenPrev", "alt-lbrace" },
    {
        NULL,
        NULL,
    },
};

/* menubar */
static const global_keymap_ini_t default_menu_keymap[] = {
    { "Help", "f1" },
    { "Left", "left; ctrl-b" },
    { "Right", "right; ctrl-f" },
    { "Up", "up; ctrl-p" },
    { "Down", "down; ctrl-n" },
    { "PageUp", "pgup" },
    { "PageDown", "pgdn" },
    { "Home", "home; alt-lt; ctrl-a" },
    { "End", "end; alt-gt; ctrl-e" },
    /* Alacritty keypad Enter sends LF, also used by legacy Ctrl-Enter. */
    { "Enter", "enter; ctrl-enter" },
    { "Quit", "f10; ctrl-g; esc" },
    {
        NULL,
        NULL,
    },
};

/* input line */
static const global_keymap_ini_t default_input_keymap[] = {
    // Motion
    { "Home", "ctrl-a; alt-lt; home; a1" },
    { "End", "ctrl-e; alt-gt; end; c1" },
    { "Left", "left; alt-left; ctrl-b" },
    { "Right", "right; alt-right; ctrl-f" },
    { "WordLeft", "ctrl-left; alt-b" },
    { "WordRight", "ctrl-right; alt-f" },
    // Mark
    { "MarkLeft", "shift-left" },
    { "MarkRight", "shift-right" },
    { "MarkToWordBegin", "ctrl-shift-left" },
    { "MarkToWordEnd", "ctrl-shift-right" },
    { "MarkToHome", "shift-home" },
    { "MarkToEnd", "shift-end" },
    // Editing
    { "Backspace", "backspace; ctrl-h" },
    { "Delete", "delete; ctrl-d" },
    { "DeleteToWordEnd", "alt-d" },
    { "DeleteToWordBegin", "alt-backspace" },
    // Region manipulation
    { "Remove", "ctrl-w" },
    { "Store", "alt-w; ctrl-insert" },
    { "Cut", "shift-delete" },
    { "Paste", "shift-insert" },
    { "Yank", "ctrl-y" },
    { "DeleteToEnd", "ctrl-k" },
    // History
    { "History", "alt-h" },
    { "HistoryPrev", "alt-p; ctrl-down" },
    { "HistoryNext", "alt-n; ctrl-up" },
    // Completion
    { "Complete", "alt-tab" },
    {
        NULL,
        NULL,
    },
};

/* listbox */
static const global_keymap_ini_t default_listbox_keymap[] = {
    { "Up", "up; ctrl-p" },
    { "Down", "down; ctrl-n" },
    { "Top", "home; alt-lt; a1" },
    { "Bottom", "end; alt-gt; c1" },
    { "PageUp", "pgup; alt-v" },
    { "PageDown", "pgdn; ctrl-v" },
    { "Delete", "delete; d" },
    { "Clear", "shift-delete; shift-d" },
    { "View", "f3" },
    { "Edit", "f4" },
    { "Enter", "enter" },
    { "Search", "ctrl-s; alt-s" },
    {
        NULL,
        NULL,
    },
};

/* radio */
static const global_keymap_ini_t default_radio_keymap[] = {
    { "Up", "up; ctrl-p" },
    { "Down", "down; ctrl-n" },
    { "Top", "home; alt-lt; a1" },
    { "Bottom", "end; alt-gt; c1" },
    { "Select", "space" },
    {
        NULL,
        NULL,
    },
};

/* tabset */
static const global_keymap_ini_t default_tabset_keymap[] = {
    { "Left", "left" },
    { "Right", "right" },
    { "Up", "up" },
    { "Down", "down" },
    { "Top", "home; alt-lt; a1" },
    { "Bottom", "end; alt-gt; c1" },
    {
        NULL,
        NULL,
    },
};

/* tree */
static const global_keymap_ini_t default_tree_keymap[] = {
    { "Help", "f1" },
    { "Rescan", "f2; ctrl-r" },
    { "Forget", "f3" },
    { "ToggleNavigation", "f4" },
    { "Copy", "f5" },
    { "Move", "f6" },
#if 0
    {"MakeDir", "f7"},
#endif
    { "Delete", "f8; delete" },
    { "Up", "up; ctrl-p" },
    { "Down", "down; ctrl-n" },
    { "Left", "left" },
    { "Right", "right" },
    { "Top", "home; alt-lt; a1" },
    { "Bottom", "end; alt-gt; c1" },
    { "PageUp", "pgup; alt-v" },
    { "PageDown", "pgdn; ctrl-v" },
    { "Enter", "enter" },
    { "Search", "ctrl-s; alt-s" },
    {
        NULL,
        NULL,
    },
};

/* help */
static const global_keymap_ini_t default_help_keymap[] = {
    { "Help", "f1" },
    { "Index", "f2; c" },
    { "Back", "f3; left; l" },
    { "Quit", "f10; esc" },
    { "Up", "up; ctrl-p" },
    { "Down", "down; ctrl-n" },
    { "PageDown", "f; space; pgdn; ctrl-v" },
    { "PageUp", "b; pgup; alt-v; backspace" },
    { "HalfPageDown", "d" },
    { "HalfPageUp", "u" },
    { "Top", "home; ctrl-home; ctrl-pgup; a1; alt-lt; g" },
    { "Bottom", "end; ctrl-end; ctrl-pgdn; c1; alt-gt; shift-g" },
    { "Enter", "right; enter" },
    { "LinkNext", "tab" },
    { "LinkPrev", "alt-tab" },
    { "NodeNext", "n" },
    { "NodePrev", "p" },
    {
        NULL,
        NULL,
    },
};

#ifdef ENABLE_EXT2FS_ATTR
/* chattr dialog */
static const global_keymap_ini_t default_chattr_keymap[] = {
    { "Up", "up; left; ctrl-p" },
    { "Down", "down; right; ctrl-n" },
    { "Top", "home; alt-lt; a1" },
    { "Bottom", "end; alt-gt; c1" },
    { "PageUp", "pgup; alt-v" },
    { "PageDown", "pgdn; ctrl-v" },
    { "Mark", "t; shift-t" },
    { "MarkAndDown", "insert" },
    {
        NULL,
        NULL,
    },
};
#endif

#ifdef USE_INTERNAL_EDIT
static const global_keymap_ini_t default_editor_keymap[] = {
    { "Enter", "enter" },
    { "Return", "shift-enter; ctrl-enter; ctrl-shift-enter" },  // useful for pasting multiline text
    { "Tab", "tab; shift-tab; ctrl-tab; ctrl-shift-tab" },      // ditto
    { "BackSpace", "backspace; ctrl-h" },
    { "Delete", "delete; ctrl-d" },
    { "Left", "left" },
    { "Right", "right" },
    { "Up", "up" },
    { "Down", "down" },
    // a tab stop at a time, since there are no words to speak of in output
    { "WordLeft", "ctrl-left" },
    { "WordRight", "ctrl-right" },
    { "Home", "home" },
    { "End", "end" },
    { "Home", "home" },
    { "End", "end" },
    { "PageUp", "pgup" },
    { "PageDown", "pgdn" },
    { "WordLeft", "ctrl-left; ctrl-z" },
    { "WordRight", "ctrl-right; ctrl-x" },
    { "InsertOverwrite", "insert" },
    { "Help", "f1" },
    { "Save", "f2" },
    { "Mark", "f3" },
    { "Replace", "f4" },
    { "Copy", "f5" },
    { "Move", "f6" },
    { "Search", "f7" },
    { "Remove", "f8; ctrl-delete" },
    { "Menu", "f9" },
    { "Quit", "f10; esc" },
    { "UserMenu", "f11" },
    { "SaveAs", "f12; ctrl-f2" },
    { "MarkColumn", "f13" },
    { "ReplaceContinue", "f14; ctrl-f4" },
    { "InsertFile", "f15" },
    { "SearchContinue", "f17; ctrl-f7" },
    { "EditNew", "ctrl-n" },
    { "DeleteToWordBegin", "alt-backspace" },
    { "DeleteToWordEnd", "alt-d" },
    { "DeleteLine", "ctrl-y" },
    { "DeleteToEnd", "ctrl-k" },
    { "Undo", "ctrl-u; ctrl-backspace" },
    { "Redo", "alt-r" },
    { "UndoHistory", "alt-shift-u" },
    { "SelectCodepage", "alt-e" },
    { "Goto", "alt-l; alt-shift-l" },
    { "Refresh", "ctrl-l" },
    { "Shell", "ctrl-o" },
    { "Top", "ctrl-home; ctrl-pgup; alt-lt" },
    { "Bottom", "ctrl-end; ctrl-pgdn; alt-gt" },
    { "TopOnScreen", "ctrl-pgup" },
    { "BottomOnScreen", "ctrl-pgdn" },
    { "ScrollUp", "ctrl-up" },
    { "ScrollDown", "ctrl-down" },
    { "Store", "ctrl-insert" },
    { "Paste", "shift-insert" },
    { "Cut", "shift-delete" },
    { "BlockSave", "ctrl-f" },
    { "MarkLeft", "shift-left" },
    { "MarkRight", "shift-right" },
    { "MarkUp", "shift-up" },
    { "MarkDown", "shift-down" },
    { "MarkPageUp", "shift-pgup" },
    { "MarkPageDown", "shift-pgdn" },
    { "MarkToWordBegin", "ctrl-shift-left" },
    { "MarkToWordEnd", "ctrl-shift-right" },
    { "MarkToHome", "shift-home" },
    { "MarkToEnd", "shift-end" },
    { "MarkToFileBegin", "ctrl-shift-home" },
    { "MarkToFileEnd", "ctrl-shift-end" },
    { "MarkToPageBegin", "ctrl-shift-pgup" },
    { "MarkToPageEnd", "ctrl-shift-pgdn" },
    { "MarkScrollUp", "ctrl-shift-up" },
    { "MarkScrollDown", "ctrl-shift-down" },
    { "MarkColumnLeft", "alt-left" },
    { "MarkColumnRight", "alt-right" },
    { "MarkColumnUp", "alt-up" },
    { "MarkColumnDown", "alt-down" },
    { "MarkColumnPageUp", "alt-pgup" },
    { "MarkColumnPageDown", "alt-pgdn" },
    { "Complete", "alt-tab" },
    { "MatchBracket", "alt-b" },
    { "Bookmark", "alt-k" },
    { "BookmarkFlush", "alt-o" },
    { "BookmarkNext", "alt-j" },
    { "BookmarkPrev", "alt-i" },
    { "MacroStartStopRecord", "ctrl-r" },
    { "MarkAll", "ctrl-a" },
    { "ShowNumbers", "alt-n" },
    { "ShowTabTws", "alt-underline" },
    { "SyntaxOnOff", "ctrl-s" },
    { "Find", "alt-enter" },
    { "FilePrev", "alt-minus" },
    { "FileNext", "alt-plus" },
    { "Mail", "alt-m" },
    { "FoldToggle", "alt-shift-f" },
    { "UnfoldAll", "alt-shift-u" },
    { "FilterToggle", "alt-s" },
    { "FilterWord", "alt-shift-s" },
    { "ExtendedKeyMap", "ctrl-x" },
    {
        NULL,
        NULL,
    },
};

/* emacs keyboard layout emulation */
static const global_keymap_ini_t default_editor_x_keymap[] = {
    { NULL, NULL },
};
#endif

/* viewer */
static const global_keymap_ini_t default_viewer_keymap[] = {
    { "Help", "f1" },
    { "WrapMode", "f2" },
    { "Quit", "f3; f10; q; esc" },
    { "HexMode", "f4" },
    { "StructView", "f14" },
    { "Goto", "f5" },
    { "Search", "f7" },
    { "SearchContinue", "f17; n" },
    { "MagicMode", "f8" },
    { "EscRenderMode", "f9" },
    { "Home", "ctrl-a" },
    { "End", "ctrl-e" },
    { "Left", "h; left" },
    { "Right", "l; right" },
    { "LeftQuick", "ctrl-left" },
    { "RightQuick", "ctrl-right" },
    { "Up", "k; y; insert; up; ctrl-p" },
    { "Down", "j; e; delete; down; ctrl-n" },
    { "PageDown", "f; space; pgdn; ctrl-v" },
    { "PageUp", "b; pgup; alt-v; backspace" },
    { "HalfPageDown", "d" },
    { "HalfPageUp", "u" },
    { "Top", "home; ctrl-home; ctrl-pgup; a1; alt-lt; g" },
    { "Bottom", "end; ctrl-end; ctrl-pgdn; c1; alt-gt; shift-g" },
    { "BookmarkGoto", "m" },
    { "Bookmark", "r" },
    { "FileNext", "ctrl-f" },
    { "FilePrev", "ctrl-b" },
    { "SelectCodepage", "alt-e" },
    { "Shell", "ctrl-o" },
    { "Ruler", "alt-r" },
    { "SearchForward", "slash" },
    { "SearchBackward", "question" },
    { "SearchForwardContinue", "ctrl-s" },
    { "SearchBackwardContinue", "ctrl-r" },
    { "SearchOppositeContinue", "shift-n" },
    { "History", "alt-shift-e" },
    { "FilterActivate", "f6" },
    { "FilterFollow", "ctrl-t" },
    { "FilterNext", "rbracket" },
    { "FilterPrev", "lbracket" },
    { "StructMode", "alt-s; t" },
    { "Store", "ctrl-insert; enter" },
    { "Unmark", "ctrl-u" },
    { "MarkLeft", "shift-left" },
    { "MarkRight", "shift-right" },
    { "MarkUp", "shift-up" },
    { "MarkDown", "shift-down" },
    { "MarkPageUp", "shift-pgup" },
    { "MarkPageDown", "shift-pgdn" },
    { "MarkToHome", "shift-home" },
    { "MarkToEnd", "shift-end" },
    {
        NULL,
        NULL,
    },
};

/* hex viewer */
static const global_keymap_ini_t default_viewer_hex_keymap[] = {
    { "Help", "f1" },
    { "HexEditMode", "f2" },
    { "Quit", "f3; f10; q; esc" },
    { "HexMode", "f4" },
    { "StructView", "f14" },
    { "Goto", "f5" },
    { "Save", "f6" },
    { "Search", "f7" },
    { "SearchContinue", "f17; n" },
    { "MagicMode", "f8" },
    { "NroffMode", "f9" },
    { "ToggleNavigation", "tab" },
    { "Home", "ctrl-a; home" },
    { "End", "ctrl-e; end" },
    { "Left", "b; left" },
    { "Right", "f; right" },
    { "Up", "k; y; up" },
    { "Down", "j; delete; down" },
    { "PageDown", "pgdn; ctrl-v" },
    { "PageUp", "pgup; alt-v" },
    { "Top", "ctrl-home; ctrl-pgup; a1; alt-lt; g" },
    { "Bottom", "ctrl-end; ctrl-pgdn; c1; alt-gt; shift-g" },
    { "SelectCodepage", "alt-e" },
    { "Shell", "ctrl-o" },
    { "SearchForward", "slash" },
    { "SearchBackward", "question" },
    { "SearchForwardContinue", "ctrl-s" },
    { "SearchBackwardContinue", "ctrl-r" },
    { "SearchOppositeContinue", "shift-n" },
    { "History", "alt-shift-e" },
    {
        NULL,
        NULL,
    },
};

/* structured (tree) viewer */
static const global_keymap_ini_t default_viewer_struct_keymap[] = {
    { "Help", "f1" },
    { "Quit", "f3; f10; q; esc" },
    { "StructMode", "f4; alt-s; t" },
    { "Search", "f7" },
    { "SearchContinue", "f17; n" },
    { "SearchForward", "slash" },
    { "FilterActivate", "f6" },
    { "FilterNext", "rbracket" },
    { "FilterPrev", "lbracket" },
    { "StructToggleNode", "enter" },
    { "StructExpandSub", "asterisk" },
    { "StructExpandAll", "plus; kpplus" },
    { "StructCollapseAll", "minus; kpminus" },
    { "StructCopyPath", "alt-enter" },
    { "Home", "ctrl-a; home; ctrl-home; ctrl-pgup; alt-lt; g" },
    { "End", "ctrl-e; end; ctrl-end; ctrl-pgdn; alt-gt; shift-g" },
    { "Left", "h; left" },
    { "Right", "l; right" },
    { "Up", "k; up; ctrl-p" },
    { "Down", "j; down; ctrl-n" },
    { "PageDown", "f; space; pgdn; ctrl-v" },
    { "PageUp", "b; pgup; alt-v; backspace" },
    { "SelectCodepage", "alt-e" },
    { "Shell", "ctrl-o" },
    {
        NULL,
        NULL,
    },
};

#ifdef USE_DIFF_VIEW
/* diff viewer */
static const global_keymap_ini_t default_diff_keymap[] = {
    { "ShowSymbols", "alt-s; s" },
    { "ShowNumbers", "alt-n; l" },
    { "SplitFull", "f" },
    { "SplitEqual", "equal" },
    { "SplitMore", "gt" },
    { "SplitLess", "lt" },
    { "Tab2", "2" },
    { "Tab3", "3" },
    { "Tab4", "4" },
    { "Tab8", "8" },
    { "Swap", "ctrl-u" },
    { "ChangePanel", "tab" },
    { "Redo", "ctrl-r" },
    { "HunkNext", "n; enter; space" },
    { "HunkPrev", "p; backspace" },
    { "Goto", "g; shift-g" },
    { "Save", "f2" },
    { "Edit", "f4" },
    { "EditOther", "f14" },
    { "Merge", "f5" },
    { "MergeOther", "f15" },
    { "MergeRight", "f6" },
    { "MergeRightOff", "f16" },
    { "ConflictNext", "rbracket" },
    { "ConflictPrev", "lbracket" },
    { "Search", "f7" },
    { "SearchContinue", "f17" },
    { "Options", "f9" },
    { "Top", "ctrl-home" },
    { "Bottom", "ctrl-end" },
    { "Down", "down" },
    { "Up", "up" },
    { "LeftQuick", "ctrl-left" },
    { "RightQuick", "ctrl-right" },
    { "Left", "left" },
    { "Right", "right" },
    { "PageDown", "pgdn" },
    { "PageUp", "pgup" },
    { "Home", "home" },
    { "End", "end" },
    { "Help", "f1" },
    { "Quit", "f10; q; shift-q; esc" },
    { "SelectCodepage", "alt-e" },
    { "Shell", "ctrl-o" },
    {
        NULL,
        NULL,
    },
};
#endif

#ifdef ENABLE_MCTERM
/* embedded terminal: what is bound here is taken from the shell */
static const global_keymap_ini_t default_mcterm_keymap[] = {
    /* marking the output, and taking it out. The function keys named here are the terminal's own
       while no panel is on screen: the file manager's would work on a cursor nobody can see. */
    { "Store", "ctrl-insert; enter; f2" },
    { "MarkAll", "f3" },
    { "Unmark", "ctrl-shift-u" },
    { "MarkLeft", "shift-left" },
    { "MarkRight", "shift-right" },
    { "MarkUp", "shift-up" },
    { "MarkDown", "shift-down" },
    { "MarkPageUp", "shift-pgup" },
    { "MarkPageDown", "shift-pgdn" },
    { "MarkToHome", "shift-home" },
    { "MarkToEnd", "shift-end" },
    // the cursor over the output, while the terminal holds the focus
    { "Left", "left" },
    { "Right", "right" },
    { "Up", "up" },
    { "Down", "down" },
    /* The view alone, which moves whoever is typing. The keys of a line reach
       the command line when there is something on it. */
    { "ScrollUp", "ctrl-up" },
    { "ScrollDown", "ctrl-down" },
    { "PageUp", "pgup" },
    { "PageDown", "pgdn" },
    { "Top", "ctrl-home" },
    { "Bottom", "ctrl-end" },
    { "Clear", "ctrl-l" },
    { "ClearAll", "ctrl-shift-l; ctrl-alt-l; f6" },
    // the output cut down to the rows that match
    { "FilterWord", "f4" },
    { "FilterToggle", "f5" },
    // a pattern typed the way the panels take one: the output searched, or cut down
    { "Search", "alt-s" },
    { "QuickFilter", "alt-shift-s" },
    {
        NULL,
        NULL,
    },
};
#endif

/* Far mode (opt-in, see "Far mode" in the manual): keys that Far Manager gives to panel actions.
   It is put over the built-in keymap and over the installed keymap.ini, and under the keymaps of
   the user, so that keymap.ini of the user has the last word. An action listed here loses the keys
   that it had before, except the ones kept in the value on purpose. */

static const global_keymap_ini_t far_filemanager_keymap[] = {
    // Alt-F7: find file; Alt-F8: history of the command line; Alt-F11: history of viewed files
    { "Find", "alt-f7; alt-question" },
    { "History", "alt-f8; alt-h" },
    { "EditorViewerHistory", "alt-f11; alt-shift-e" },
    // Ctrl-L: info panel, Ctrl-Q: quick view panel, Ctrl-T: tree panel. Ctrl-, is not here: the
    // key code of a control key keeps the low five bits only, so it is the code of Ctrl-L
    { "PanelInfo", "ctrl-l" },
    { "PanelQuickView", "ctrl-q" },
    { "PanelTree", "ctrl-t" },
    // Ctrl-F: the full name of the file under the cursor goes to the command line; Ctrl-A: the
    // attributes of the file. Ctrl-X goes to the command line history, so the prefix of the
    // extended commands moves to Alt-X
    { "PutCurrentFullSelected", "ctrl-f; ctrl-shift-enter" },
    { "ChangeMode", "ctrl-a" },
    { "ExtendedKeyMap", "alt-x" },
    // Ctrl-G: apply a command to the files; Alt-F6: hard link; Alt-F10: the tree of directories;
    // Shift-F9: save the setup; Shift-F10: the menu item chosen last. Ctrl-\ goes to the root
    // directory (see the panel), so the hotlist moves to Alt and the backslash
    { "ApplyCommand", "ctrl-g" },
    // Esc clears the command line, when no dialog is up
    { "CmdlineClear", "esc" },
    { "Link", "alt-f6" },
    { "Tree", "alt-f10" },
    { "SaveSetup", "f21" },
    { "MenuLastSelected", "f22; f19" },
    { "HotList", "alt-backslash" },
    {
        NULL,
        NULL,
    },
};

/* Dialogs: Ctrl-Enter does the default action (Far), as Enter does outside the buttons */
/* Alt-X g: the Ctrl-G of Far for a terminal that takes Ctrl-G as the interrupt key */
/* Alt-X f: compare the files of the two panels */
static const global_keymap_ini_t far_filemanager_x_keymap[] = {
    { "ApplyCommand", "g" },
#ifdef USE_DIFF_VIEW
    { "CompareFiles", "f" },
#endif
    {
        NULL,
        NULL,
    },
};

static const global_keymap_ini_t far_dialog_keymap[] = {
    { "Ok", "enter; ctrl-enter" },
    // PgDn: the focus goes to the default button
    { "DefaultButton", "pgdn" },
    {
        NULL,
        NULL,
    },
};

static const global_keymap_ini_t far_panel_keymap[] = {
    // Ctrl-T belongs to the tree panel
    { "Mark", "insert" },
    // Alt-F12: history of the directories
    { "History", "alt-shift-h; alt-f12" },
    // Ctrl-F3..Ctrl-F6: sort by name, extension, modification time and size; Ctrl-F12: sort menu
    { "SortByName", "ctrl-f3" },
    { "SortByExt", "ctrl-f4" },
    { "SortByMTime", "ctrl-f5" },
    { "SortBySize", "ctrl-f6" },
    { "Sort", "ctrl-f12" },
    // Ctrl-F7: unsorted; Ctrl-F8: by the time of change, for the creation time of Far; Ctrl-F9: by
    // the time of access. Ctrl-F10 (descriptions) and Ctrl-F11 (owner) are not bound: M-Commander
    // has no such sort orders
    { "SortByUnsorted", "ctrl-f7" },
    { "SortByCTime", "ctrl-f8" },
    { "SortByATime", "ctrl-f9" },
    // Ctrl-\: the root directory
    { "CdRoot", "ctrl-backslash" },
    // Shift-gray plus and minus: select and unselect all the files
    { "SelectAll", "shift-kpplus" },
    { "UnselectAll", "shift-kpminus" },
    // Ctrl-gray plus and minus: select and unselect the files with the extension of the one under
    // the cursor
    { "SelectExt", "ctrl-kpplus" },
    { "UnselectExt", "ctrl-kpminus" },
    // Ctrl-1 .. Ctrl-0: the listing modes of Far
    { "PanelListingMode1", "ctrl-1" },
    { "PanelListingMode2", "ctrl-2" },
    { "PanelListingMode3", "ctrl-3" },
    { "PanelListingMode4", "ctrl-4" },
    { "PanelListingMode5", "ctrl-5" },
    { "PanelListingMode6", "ctrl-6" },
    { "PanelListingMode7", "ctrl-7" },
    { "PanelListingMode8", "ctrl-8" },
    { "PanelListingMode9", "ctrl-9" },
    { "PanelListingMode10", "ctrl-0" },
    {
        NULL,
        NULL,
    },
};

/* The edit lines: the command line and the ones of the dialogs. Ctrl-E and Ctrl-X are the previous
   and the next command of the history, Ctrl-Y deletes the line; the keys of the Emacs that they
   take go to other keys, or are given up */
static const global_keymap_ini_t far_input_keymap[] = {
    { "End", "alt-gt; end; c1" },
    { "HistoryPrev", "alt-p; ctrl-down; ctrl-e" },
    { "HistoryNext", "alt-n; ctrl-up; ctrl-x" },
    { "Clear", "ctrl-y" },
    { "Yank", "alt-y" },
    // Shift-Enter and Ctrl-Shift-Enter: the name of the file of the active and of the passive panel
    { "PutPanelFile", "shift-enter" },
    { "PutOtherPanelFile", "ctrl-shift-enter" },
    { "DeleteToWordBegin", "alt-backspace; ctrl-backspace" },
    { "DeleteToWordEnd", "alt-d; ctrl-delete" },
    {
        NULL,
        NULL,
    },
};

#ifdef USE_INTERNAL_EDIT
static const global_keymap_ini_t far_editor_keymap[] = {
    // Ctrl-F7: replace (F4 quits the editor, as in Far); Shift-F7 goes on searching
    { "Replace", "ctrl-f7" },
    { "SearchContinue", "f17" },
    { "Quit", "f10; esc; f4" },
    // Alt-F8: go to line; Ctrl-F3: line numbers; Alt-F11: history of edited files
    { "Goto", "alt-f8; alt-l; alt-shift-l" },
    { "ShowNumbers", "ctrl-f3; alt-n" },
    { "History", "alt-f11; alt-shift-e" },
    // Ctrl-Z: undo; Ctrl-U: deselect the block; Ctrl-A: select all
    { "Undo", "ctrl-z; ctrl-backspace" },
    { "WordLeft", "ctrl-left" },
    { "Unmark", "ctrl-u" },
    { "MarkAll", "ctrl-a" },
    {
        NULL,
        NULL,
    },
};
#endif

static const global_keymap_ini_t far_viewer_keymap[] = {
    // Alt-F8: go to position; Alt-F7: search in the opposite direction; Alt-F11: history
    { "Goto", "f5; alt-f8" },
    { "SearchOppositeContinue", "shift-n; alt-f7" },
    { "History", "alt-f11; alt-shift-e" },
    {
        NULL,
        NULL,
    },
};

/* --------------------------------------------------------------------------------------------- */
/*** file scope functions ************************************************************************/
/* --------------------------------------------------------------------------------------------- */

static void
create_default_keymap_section (mc_config_t *keymap, const char *section,
                               const global_keymap_ini_t *k)
{
    size_t i;

    for (i = 0; k[i].key != NULL; i++)
        mc_config_set_string_raw (keymap, section, k[i].key, k[i].value);
}

/* --------------------------------------------------------------------------------------------- */

static mc_config_t *
create_default_keymap (void)
{
    mc_config_t *keymap;

    keymap = mc_config_init (NULL, TRUE);

    create_default_keymap_section (keymap, KEYMAP_SECTION_FILEMANAGER, default_filemanager_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_FILEMANAGER_EXT,
                                   default_filemanager_x_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_PANEL, default_panel_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_DIALOG, default_dialog_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_MENU, default_menu_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_INPUT, default_input_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_LISTBOX, default_listbox_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_RADIO, default_radio_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_TABSET, default_tabset_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_TREE, default_tree_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_HELP, default_help_keymap);
#ifdef ENABLE_EXT2FS_ATTR
    create_default_keymap_section (keymap, KEYMAP_SECTION_HELP, default_chattr_keymap);
#endif
#ifdef USE_INTERNAL_EDIT
    create_default_keymap_section (keymap, KEYMAP_SECTION_EDITOR, default_editor_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_EDITOR_EXT, default_editor_x_keymap);
#endif
    create_default_keymap_section (keymap, KEYMAP_SECTION_VIEWER, default_viewer_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_VIEWER_HEX, default_viewer_hex_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_VIEWER_STRUCT,
                                   default_viewer_struct_keymap);
#ifdef USE_DIFF_VIEW
    create_default_keymap_section (keymap, KEYMAP_SECTION_DIFFVIEWER, default_diff_keymap);
#endif
#ifdef ENABLE_MCTERM
    create_default_keymap_section (keymap, KEYMAP_SECTION_MCTERM, default_mcterm_keymap);
#endif

    return keymap;
}

/* --------------------------------------------------------------------------------------------- */

/* Put the keys of Far mode over the keymap; does nothing while the mode is off */

static void
apply_far_mode_keymap (mc_config_t *keymap)
{
    check_far_keys = keymap_far_mode;

    if (!keymap_far_mode)
        return;

    create_default_keymap_section (keymap, KEYMAP_SECTION_FILEMANAGER, far_filemanager_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_FILEMANAGER_EXT,
                                   far_filemanager_x_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_DIALOG, far_dialog_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_PANEL, far_panel_keymap);
    create_default_keymap_section (keymap, KEYMAP_SECTION_INPUT, far_input_keymap);
#ifdef USE_INTERNAL_EDIT
    create_default_keymap_section (keymap, KEYMAP_SECTION_EDITOR, far_editor_keymap);
#endif
    create_default_keymap_section (keymap, KEYMAP_SECTION_VIEWER, far_viewer_keymap);
}

/* --------------------------------------------------------------------------------------------- */

static void
load_keymap_from_section (const char *section_name, GArray *keymap, mc_config_t *cfg)
{
    gchar **profile_keys, **keys;

    if (section_name == NULL)
        return;

    keys = mc_config_get_keys (cfg, section_name, NULL);

    for (profile_keys = keys; *profile_keys != NULL; profile_keys++)
    {
        gchar **values;

        values = mc_config_get_string_list (cfg, section_name, *profile_keys, NULL);
        if (values != NULL)
        {
            long action;

            action = keybind_lookup_action (*profile_keys);
            if (action > 0)
            {
                gchar **curr_values;

                for (curr_values = values; *curr_values != NULL; curr_values++)
                    keybind_cmd_bind (keymap, *curr_values, action);
            }

            g_strfreev (values);
        }
    }

    g_strfreev (keys);
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Get name of config file.
 *
 * @param subdir If not NULL, config is also searched in specified subdir.
 * @param config_file_name If relative, file if searched in standard paths.
 *
 * @return newly allocated string with config name or NULL if file is not found.
 */

static char *
load_setup_get_full_config_name (const char *subdir, const char *config_file_name)
{
    /*
       TODO: IMHO, in future, this function shall be placed in mcconfig module.
     */
    char *lc_basename, *ret;
    char *file_name;

    if (config_file_name == NULL)
        return NULL;

    // check for .keymap suffix
    if (g_str_has_suffix (config_file_name, ".keymap"))
        file_name = g_strdup (config_file_name);
    else
        file_name = g_strconcat (config_file_name, ".keymap", (char *) NULL);

    canonicalize_pathname (file_name);

    if (g_path_is_absolute (file_name))
        return file_name;

    lc_basename = g_path_get_basename (file_name);
    g_free (file_name);

    if (lc_basename == NULL)
        return NULL;

    if (subdir != NULL)
        ret = g_build_filename (mc_config_get_path (), subdir, lc_basename, (char *) NULL);
    else
        ret = g_build_filename (mc_config_get_path (), lc_basename, (char *) NULL);

    if (exist_file (ret))
    {
        g_free (lc_basename);
        canonicalize_pathname (ret);
        return ret;
    }
    g_free (ret);

    if (subdir != NULL)
        ret = g_build_filename (mc_global.share_data_dir, subdir, lc_basename, (char *) NULL);
    else
        ret = g_build_filename (mc_global.share_data_dir, lc_basename, (char *) NULL);

    g_free (lc_basename);

    if (exist_file (ret))
    {
        canonicalize_pathname (ret);
        return ret;
    }

    g_free (ret);
    return NULL;
}

/* --------------------------------------------------------------------------------------------- */
/**
  Create new mc_config object from specified ini-file or
  append data to existing mc_config object from ini-file
*/

static void
load_setup_init_config_from_file (mc_config_t **config, const char *fname, gboolean read_only)
{
    /*
       TODO: IMHO, in future, this function shall be placed in mcconfig module.
     */
    if (exist_file (fname))
    {
        if (*config != NULL)
            mc_config_read_file (*config, fname, read_only, TRUE);
        else
            *config = mc_config_init (fname, read_only);
    }
}

/* --------------------------------------------------------------------------------------------- */

static void
far_fast_find_free_base (void)
{
    size_t i;

    for (i = 0; i < FAR_FAST_FIND_SECTIONS; i++)
        if (far_fast_find_base[i] != NULL)
        {
            g_array_free (far_fast_find_base[i], TRUE);
            far_fast_find_base[i] = NULL;
        }
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Take the keymap @cfg as the keymap without the keymaps of the user, which the fast find of Far
 * tells the bindings of the user from: parse its sections of the file manager, the panels and the
 * edit lines the way the live keymaps are parsed. Nothing is kept unless Far mode and the fast find
 * are on, so the keymap is not parsed twice for nothing.
 */

static void
far_fast_find_set_base (mc_config_t *cfg)
{
    static const char *const sections[FAR_FAST_FIND_SECTIONS] = {
        KEYMAP_SECTION_FILEMANAGER,
        KEYMAP_SECTION_PANEL,
        KEYMAP_SECTION_INPUT,
    };
    size_t i;

    far_fast_find_free_base ();

    if (!keymap_far_mode || !keymap_far_fast_find)
        return;

    for (i = 0; i < FAR_FAST_FIND_SECTIONS; i++)
    {
        far_fast_find_base[i] = g_array_new (TRUE, FALSE, sizeof (global_keymap_t));
        load_keymap_from_section (sections[i], far_fast_find_base[i], cfg);
    }
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Is @fname a keymap of the package, in the directory of its data? A keymap in the directory of
 * the configuration is the administrator's, and it is the user's own for the fast find of Far.
 */

static gboolean
keymap_file_is_global (const char *fname)
{
    gboolean global;
    char *dir, *d;

    if (mc_global.share_data_dir == NULL || *mc_global.share_data_dir == '\0')
        return FALSE;

    dir = g_path_get_dirname (fname);
    canonicalize_pathname (dir);
    d = g_strdup (mc_global.share_data_dir);
    canonicalize_pathname (d);
    global = strcmp (d, dir) == 0;
    g_free (d);
    g_free (dir);

    return global;
}

/* --------------------------------------------------------------------------------------------- */
/* Is @fname a keymap of the user's choice, not one of the global keymaps that are always read? */

static gboolean
keymap_file_is_chosen (const char *fname, const char *share_keymap, const char *sysconfig_keymap)
{
    return fname != NULL && strcmp (fname, sysconfig_keymap) != 0
        && strcmp (fname, share_keymap) != 0;
}

/* --------------------------------------------------------------------------------------------- */
/* The one keymap of the user's choice, by the rules 3) to 6) */

static char *
load_setup_get_user_keymap_name (const char *share_keymap, const char *sysconfig_keymap)
{
    char *fname, *fname2;

    // 3) --keymap=<keymap>
    fname = load_setup_get_full_config_name (NULL, mc_args__keymap_file);
    if (keymap_file_is_chosen (fname, share_keymap, sysconfig_keymap))
        return fname;
    g_free (fname);

    // 4) getenv("MC_KEYMAP")
    fname = load_setup_get_full_config_name (NULL, g_getenv ("MC_KEYMAP"));
    if (keymap_file_is_chosen (fname, share_keymap, sysconfig_keymap))
        return fname;
    g_free (fname);

    // 5) main config; [Midnight Commander] -> keymap
    fname = NULL;
    fname2 = mc_config_get_string (mc_global.main_config, CONFIG_APP_SECTION, "keymap", NULL);
    if (fname2 != NULL && *fname2 != '\0')
        fname = load_setup_get_full_config_name (NULL, fname2);
    g_free (fname2);
    if (keymap_file_is_chosen (fname, share_keymap, sysconfig_keymap))
        return fname;
    g_free (fname);

    // 6) ${XDG_CONFIG_HOME}/mc/mc.keymap
    return mc_config_get_full_path (GLOBAL_KEYMAP_FILE);
}

/* --------------------------------------------------------------------------------------------- */

static mc_config_t *
load_setup_get_keymap_profile_config (gboolean load_from_file)
{
    /*
       TODO: IMHO, in future, this function shall be placed in mcconfig module.
     */
    mc_config_t *keymap_config;
    char *share_keymap, *sysconfig_keymap;
    char *fname;

    // 0) Create default keymap
    keymap_config = create_default_keymap ();
    if (!load_from_file)
    {
        apply_far_mode_keymap (keymap_config);
        far_fast_find_set_base (keymap_config);
        return keymap_config;
    }

    // load and merge global keymaps

    // 1) /usr/share/mcommander (mc_global.share_data_dir)
    share_keymap = g_build_filename (mc_global.share_data_dir, GLOBAL_KEYMAP_FILE, (char *) NULL);
    load_setup_init_config_from_file (&keymap_config, share_keymap, TRUE);

    // 2) /etc/mcommander (mc_global.sysconfig_dir)
    sysconfig_keymap =
        g_build_filename (mc_global.sysconfig_dir, GLOBAL_KEYMAP_FILE, (char *) NULL);
    load_setup_init_config_from_file (&keymap_config, sysconfig_keymap, TRUE);

    // Far mode goes over the global keymaps, which carry every key of the default keymap
    apply_far_mode_keymap (keymap_config);

    // then load and merge one of user-defined keymap, 3) to 6). The fast find of Far tells the
    // bindings of the user from the keymap before it; a keymap of the package that is chosen by
    // name is not the user's own
    fname = load_setup_get_user_keymap_name (share_keymap, sysconfig_keymap);
    if (fname != NULL && keymap_file_is_global (fname))
    {
        load_setup_init_config_from_file (&keymap_config, fname, TRUE);
        far_fast_find_set_base (keymap_config);
    }
    else
    {
        far_fast_find_set_base (keymap_config);
        if (fname != NULL)
            load_setup_init_config_from_file (&keymap_config, fname, TRUE);
    }

    g_free (fname);
    g_free (sysconfig_keymap);
    g_free (share_keymap);

    return keymap_config;
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Does @key do another thing in the live keymap @map than in the keymap @base without the keymaps
 * of the user? Both are looked up as the keys are, the first binding of a key winning, and the
 * actions are compared as commands, so the case of their names does not count. A key the user
 * leaves without an action does not count either.
 */

static gboolean
far_fast_find_changed (const global_keymap_t *map, const GArray *base, int key)
{
    const long command = keybind_lookup_keymap_command (map, key);

    return command != CK_IgnoreKey
        && (base == NULL
            || command
                != keybind_lookup_keymap_command ((const global_keymap_t *) base->data, key));
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Find the keys that keep their actions in the fast find of Far: every key of the dialogs (the
 * screens are switched with them), and every key that the live keymaps of the file manager, the
 * panels or the edit lines bind to another action than the keymap without the keymaps of the user
 * does. The keymap without them is not needed after that.
 */

static void
far_fast_find_set_kept (void)
{
    const global_keymap_t *const maps[FAR_FAST_FIND_SECTIONS] = { filemanager_map, panel_map,
                                                                  input_map };
    size_t i, k;

    if (far_fast_find_kept_keys != NULL)
    {
        g_hash_table_destroy (far_fast_find_kept_keys);
        far_fast_find_kept_keys = NULL;
    }

    // nothing asks for them without the fast find
    if (!keymap_far_mode || !keymap_far_fast_find)
    {
        far_fast_find_free_base ();
        return;
    }

    far_fast_find_kept_keys = g_hash_table_new (g_direct_hash, g_direct_equal);

    for (k = 0; dialog_map != NULL && dialog_map[k].key != 0; k++)
        g_hash_table_add (far_fast_find_kept_keys, GINT_TO_POINTER ((int) dialog_map[k].key));

    for (i = 0; i < FAR_FAST_FIND_SECTIONS; i++)
        for (k = 0; maps[i] != NULL && maps[i][k].key != 0; k++)
        {
            const int key = (int) maps[i][k].key;

            if (far_fast_find_changed (maps[i], far_fast_find_base[i], key))
                g_hash_table_add (far_fast_find_kept_keys, GINT_TO_POINTER (key));
        }

    far_fast_find_free_base ();
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Can a name begin with @c, as the fast find of Far takes it: a letter or a digit of any script, a
 * dot, an underscore or a hyphen? Alt with another character keeps its action.
 */

static gboolean
far_fast_find_name_char (gunichar c)
{
    if (c < 0x80)
        return g_ascii_isalnum ((char) c) || c == '.' || c == '_' || c == '-';

    return g_unichar_isalnum (c);
}

/* --------------------------------------------------------------------------------------------- */

/*** public functions ****************************************************************************/
/* --------------------------------------------------------------------------------------------- */

/**
 * Is @key one of the keys of the fast find of Far: Alt or Alt-Shift with a character a name can
 * begin with (far_fast_find_name_char ()), as the terminal sends it (a byte of the charset of the
 * terminal, or the first byte of a UTF-8 one), or a kitty event of Alt with a key mc has no key
 * code for (a letter of a layout whose key the terminal names without the key of the base layout)?
 * A kitty event decides by the character it types: the key code is the key of the base layout.
 */

gboolean
keymap_far_fast_find_key (int key)
{
    const int c = key & ~(KEY_M_ALT | KEY_M_SHIFT);
    tty_key_event_t ev;

    // the panel takes the text of the event once, when it types into the search
    if (key == KEY_KITTY_EVENT)
        return tty_key_event (key, &ev) && ev.final == 'u' && ev.event != TTY_KITTY_RELEASE
            && (ev.mods & TTY_KITTY_MOD_ALT) != 0
            && (ev.mods
                & (TTY_KITTY_MOD_CTRL | TTY_KITTY_MOD_SUPER | TTY_KITTY_MOD_HYPER
                   | TTY_KITTY_MOD_META))
            == 0
            && far_fast_find_name_char (tty_key_event_char (&ev));

    if ((key & KEY_M_ALT) == 0 || (key & (KEY_M_CTRL | KEY_M_SUPER)) != 0 || c <= ' ' || c == 0x7F
        || c > 0xFF)
        return FALSE;

    if (tty_key_event (key, &ev))
    {
        const gunichar ch = tty_key_event_char (&ev);

        if (ch != 0)
            return far_fast_find_name_char (ch);
        // an event that types nothing is no key of the search, but for a key of the keypad, which
        // kitty names in the private use area: its key code is the character
        if (ev.key < 0xE000 || ev.key > 0xF8FF)
            return FALSE;
    }

    // a byte of an 8-bit charset or the lead byte of UTF-8 does not say what character it is
    return c >= 0x80 || far_fast_find_name_char ((gunichar) c);
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Does @key, an Alt key of the fast find of Far, keep its action instead of going to the search?
 * The keys are looked up in both keymaps as mc looks them up, so a keymap of the user that repeats
 * the global keymap, as a copy of it does, keeps none; see far_fast_find_set_kept ().
 */

gboolean
keymap_far_fast_find_kept (int key)
{
    return far_fast_find_kept_keys != NULL
        && g_hash_table_contains (far_fast_find_kept_keys, GINT_TO_POINTER (key));
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Does the fast find of Far take @key from the panels: Far mode and the fast find are on, @key is
 * Alt with a character and it does not keep its action?
 */

gboolean
keymap_far_fast_find_takes (int key)
{
    return keymap_far_mode && keymap_far_fast_find && keymap_far_fast_find_key (key)
        && !keymap_far_fast_find_kept (key);
}

/* --------------------------------------------------------------------------------------------- */

void
keymap_load (gboolean load_from_file)
{
    /*
     * Load keymap from GLOBAL_KEYMAP_FILE before ${XDG_CONFIG_HOME}/mc/mc.keymap, so that the user
     * definitions override global settings.
     */
    mc_config_t *mc_global_keymap;

    mc_global_keymap = load_setup_get_keymap_profile_config (load_from_file);

    if (mc_global_keymap != NULL)
    {
#define LOAD_KEYMAP(s, km)                                                                         \
    km##_keymap = g_array_new (TRUE, FALSE, sizeof (global_keymap_t));                             \
    load_keymap_from_section (KEYMAP_SECTION_##s, km##_keymap, mc_global_keymap)

        LOAD_KEYMAP (FILEMANAGER, filemanager);
        LOAD_KEYMAP (FILEMANAGER_EXT, filemanager_x);
        LOAD_KEYMAP (PANEL, panel);
        LOAD_KEYMAP (DIALOG, dialog);
        LOAD_KEYMAP (MENU, menu);
        LOAD_KEYMAP (INPUT, input);
        LOAD_KEYMAP (LISTBOX, listbox);
        LOAD_KEYMAP (RADIO, radio);
        LOAD_KEYMAP (TABSET, tabset);
        LOAD_KEYMAP (TREE, tree);
        LOAD_KEYMAP (HELP, help);
#ifdef ENABLE_EXT2FS_ATTR
        LOAD_KEYMAP (CHATTR, chattr);
#endif
#ifdef USE_INTERNAL_EDIT
        LOAD_KEYMAP (EDITOR, editor);
        LOAD_KEYMAP (EDITOR_EXT, editor_x);
#endif
        LOAD_KEYMAP (VIEWER, viewer);
        LOAD_KEYMAP (VIEWER_HEX, viewer_hex);
        LOAD_KEYMAP (VIEWER_STRUCT, viewer_struct);
#ifdef USE_DIFF_VIEW
        LOAD_KEYMAP (DIFFVIEWER, diff);
#endif
#ifdef ENABLE_MCTERM
        LOAD_KEYMAP (MCTERM, mcterm);
#endif

#undef LOAD_KEYMAP
        mc_config_deinit (mc_global_keymap);
    }

#define SET_MAP(m) m##_map = (global_keymap_t *) m##_keymap->data

    SET_MAP (filemanager);
    SET_MAP (filemanager_x);
    SET_MAP (panel);
    SET_MAP (dialog);
    SET_MAP (menu);
    SET_MAP (input);
    SET_MAP (listbox);
    SET_MAP (radio);
    SET_MAP (tabset);
    SET_MAP (tree);
    SET_MAP (help);
#ifdef ENABLE_EXT2FS_ATTR
    SET_MAP (chattr);
#endif
#ifdef USE_INTERNAL_EDIT
    SET_MAP (editor);
    SET_MAP (editor_x);
#endif
    SET_MAP (viewer);
    SET_MAP (viewer_hex);
    SET_MAP (viewer_struct);
#ifdef USE_DIFF_VIEW
    SET_MAP (diff);
#endif
#ifdef ENABLE_MCTERM
    SET_MAP (mcterm);
#endif

#undef SET_MAP

    far_fast_find_set_kept ();
}

/* --------------------------------------------------------------------------------------------- */

void
keymap_free (void)
{
    far_fast_find_free_base ();
    if (far_fast_find_kept_keys != NULL)
    {
        g_hash_table_destroy (far_fast_find_kept_keys);
        far_fast_find_kept_keys = NULL;
    }

#define FREE_KEYMAP(km)                                                                            \
    if (km##_keymap != NULL)                                                                       \
        g_array_free (km##_keymap, TRUE);                                                          \
    km##_keymap = NULL

    FREE_KEYMAP (filemanager);
    FREE_KEYMAP (filemanager_x);
    FREE_KEYMAP (panel);
    FREE_KEYMAP (dialog);
    FREE_KEYMAP (menu);
    FREE_KEYMAP (input);
    FREE_KEYMAP (listbox);
    FREE_KEYMAP (radio);
    FREE_KEYMAP (tabset);
    FREE_KEYMAP (tree);
    FREE_KEYMAP (help);
#ifdef ENABLE_EXT2FS_ATTR
    FREE_KEYMAP (chattr);
#endif
#ifdef USE_INTERNAL_EDIT
    FREE_KEYMAP (editor);
    FREE_KEYMAP (editor_x);
#endif
    FREE_KEYMAP (viewer);
    FREE_KEYMAP (viewer_hex);
    FREE_KEYMAP (viewer_struct);
#ifdef USE_DIFF_VIEW
    FREE_KEYMAP (diff);
#endif
#ifdef ENABLE_MCTERM
    FREE_KEYMAP (mcterm);
#endif

#undef FREE_KEYMAP
}

/* --------------------------------------------------------------------------------------------- */

/* old -> new map pairs for refresh */
typedef struct
{
    const global_keymap_t *old_map;
    const global_keymap_t *new_map;
} keymap_pair_t;

static keymap_pair_t keymap_old_maps[20];
static int keymap_old_count = 0;

void
keymap_save_old_maps (void)
{
    keymap_old_count = 0;

#define SAVE_MAP(m)                                                                                \
    do                                                                                             \
    {                                                                                              \
        if (m##_map != NULL)                                                                       \
        {                                                                                          \
            keymap_old_maps[keymap_old_count].old_map = m##_map;                                   \
            keymap_old_maps[keymap_old_count].new_map = NULL;                                      \
            keymap_old_count++;                                                                    \
        }                                                                                          \
    }                                                                                              \
    while (0)

    SAVE_MAP (filemanager);
    SAVE_MAP (panel);
    SAVE_MAP (dialog);
    SAVE_MAP (input);
    SAVE_MAP (listbox);
    SAVE_MAP (menu);
    SAVE_MAP (radio);
    SAVE_MAP (tree);
    SAVE_MAP (tabset);
#undef SAVE_MAP
}

static void
keymap_fill_new_maps (void)
{
    int i;

    /* set directly -- order matches SAVE_MAP */
    i = 0;
    if (i < keymap_old_count)
        keymap_old_maps[i++].new_map = filemanager_map;
    if (i < keymap_old_count)
        keymap_old_maps[i++].new_map = panel_map;
    if (i < keymap_old_count)
        keymap_old_maps[i++].new_map = dialog_map;
    if (i < keymap_old_count)
        keymap_old_maps[i++].new_map = input_map;
    if (i < keymap_old_count)
        keymap_old_maps[i++].new_map = listbox_map;
    if (i < keymap_old_count)
        keymap_old_maps[i++].new_map = menu_map;
    if (i < keymap_old_count)
        keymap_old_maps[i++].new_map = radio_map;
    if (i < keymap_old_count)
        keymap_old_maps[i++].new_map = tree_map;
    if (i < keymap_old_count)
        keymap_old_maps[i++].new_map = tabset_map;
}

static void
keymap_refresh_widget (Widget *w)
{
    int i;

    if (w == NULL || w->keymap == NULL)
        return;

    for (i = 0; i < keymap_old_count; i++)
    {
        if (w->keymap == keymap_old_maps[i].old_map)
        {
            w->keymap = keymap_old_maps[i].new_map;
            break;
        }
    }

    if (w->ext_keymap != NULL && w == WIDGET (filemanager))
        w->ext_keymap = filemanager_x_map;
}

void
keymap_refresh_widgets (void)
{
    GList *d;

    keymap_fill_new_maps ();

    for (d = top_dlg; d != NULL; d = g_list_next (d))
    {
        WDialog *dlg = DIALOG (d->data);
        WGroup *g = GROUP (dlg);
        GList *l;

        /* refresh the dialog itself */
        keymap_refresh_widget (WIDGET (dlg));

        /* refresh direct children */
        if (g->widgets != NULL)
        {
            for (l = g->widgets; l != NULL; l = g_list_next (l))
                keymap_refresh_widget (WIDGET (l->data));
        }

        /* the menus show the keys of the new keymaps: Far mode and its fast find change them */
        {
            WMenuBar *menubar = menubar_find (dlg);

            if (menubar != NULL)
                menubar_update_shortcuts (menubar);
        }
    }
}

/* --------------------------------------------------------------------------------------------- */
