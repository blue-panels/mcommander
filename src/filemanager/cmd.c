/*
   Routines invoked by a function key
   They normally operate on the current panel.

   Copyright (C) 1994-2025
   Free Software Foundation, Inc.
   Copyright (C) 2026
   Ilia Maslakov <il.smind@gmail.com>

   Written by:
   Andrew Borodin <aborodin@vmail.ru>, 2013-2022
   Ilia Maslakov <il.smind@gmail.com>, 2009-2011, 2013, 2026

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

/** \file cmd.c
 *  \brief Source: routines invoked by a function key
 *
 *  They normally operate on the current panel.
 */

#include <config.h>

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdlib.h>
#include <pwd.h>
#include <grp.h>

#include "lib/global.h"

#include "lib/tty/tty.h"  // LINES, tty_touch_screen()
#include "lib/tty/key.h"  // ALT() macro
#include "lib/mcconfig.h"
#include "lib/filehighlight.h"  // MC_FHL_INI_FILE
#include "lib/vfs/vfs.h"
#include "lib/fileloc.h"
#include "lib/strutil.h"
#include "lib/file-entry.h"
#include "lib/timefmt.h"  // file_date()
#include "lib/util.h"
#include "lib/widget.h"
#include "lib/keybind.h"  // CK_Down, CK_History
#include "lib/event.h"    // mc_event_raise()

#include "src/setup.h"
#include "src/usermenu_ini.h"
#include "src/usermenu.h"  // user_menu_execute()
#include "src/execute.h"   // toggle_panels()
#include "src/history.h"
#include "src/util.h"  // check_for_default(), file_error_message()

#include "src/viewer/mcviewer.h"
#include "src/runtime-viewer-source.h"

#ifdef USE_INTERNAL_EDIT
#include "src/editor/edit.h"
#endif

#ifdef USE_DIFF_VIEW
#include "src/diffviewer/ydiff.h"
#endif

#include "filegui.h"
#include "filenot.h"
#include "hotlist.h"      // hotlist_show()
#include "tree.h"         // tree_chdir()
#include "filemanager.h"  // change_panel()
#include "command.h"      // cmdline
#include "layout.h"       // get_current_type()
#include "ext.h"          // regex_command()
#include "boxes.h"        // cd_box()
#include "dir.h"
#include "cd.h"
#include "mcterm_overlay.h"
#include "ioblksize.h"         // IO_BUFSIZE
#include "panel_plugin_ops.h"  // plugin_panel_create_cmd()
#include "mcmagic.h"

#include "lib/panel-plugin.h"
#include "lib/extension-runtime.h"

#include "cmd.h"  // Our definitions

/*** global variables ****************************************************************************/

/*** file scope macro definitions ****************************************************************/

/*** file scope type declarations ****************************************************************/

enum CompareMode
{
    compare_quick = 0,
    compare_size_only,
    compare_thourough
};

typedef struct
{
    WPanel *panel;
    const char *fname;
} panel_magic_source_data_t;

/*** forward declarations (file scope functions) *************************************************/

/*** file scope variables ************************************************************************/

/* --------------------------------------------------------------------------------------------- */
/*** file scope functions ************************************************************************/
/* --------------------------------------------------------------------------------------------- */

static mc_pp_result_t
panel_magic_get_local_copy (void *data, char **local_path)
{
    panel_magic_source_data_t *source = (panel_magic_source_data_t *) data;

    if (source == NULL || source->panel == NULL || source->panel->plugin == NULL
        || source->panel->plugin_data == NULL || source->panel->plugin->get_local_copy == NULL)
        return MC_PPR_NOT_SUPPORTED;

    return source->panel->plugin->get_local_copy (source->panel->plugin_data, source->fname,
                                                  local_path);
}

/* --------------------------------------------------------------------------------------------- */

static void
panel_magic_view_error (WView *target, const char *fname, const mc_magic_action_t *action)
{
    char *text;

    if (action != NULL && action->plugin_id != NULL && action->operation_id != NULL)
    {
        char *handler_target = action->submodule_id != NULL
            ? g_strdup_printf ("%s(%s)", action->plugin_id, action->submodule_id)
            : g_strdup (action->plugin_id);

        text = g_strdup_printf (_ ("The magic.ini operation %s:%s cannot view %s"), handler_target,
                                action->operation_id, fname);
        g_free (handler_target);
    }
    else
        text = g_strdup_printf (_ ("Invalid magic.ini association for %s"), fname);

    if (target != NULL)
        mcview_load_text (target, text);
    else
        message (D_ERROR, MSG_ERROR, "%s", text);
    g_free (text);
}

/* --------------------------------------------------------------------------------------------- */

static void
panel_magic_show_view (WView *target, char *local_path)
{
    vfs_path_t *vpath;

    if (local_path == NULL)
        return;

    if (target != NULL)
    {
        mcview_load (target, NULL, local_path, 0, 0, 0);
        mcview_set_tmp_preview (target, local_path);
        g_free (local_path);
        return;
    }

    vpath = vfs_path_from_str (local_path);
    (void) view_file (vpath, FALSE, TRUE);
    vfs_path_free (vpath, TRUE);
    unlink (local_path);
    g_free (local_path);
}

/* --------------------------------------------------------------------------------------------- */

static gboolean
panel_magic_runtime_view (const mc_magic_action_t *action, const char *display_name,
                          const char *local_path, WView *target, gboolean *opened)
{
    mc_runtime_file_operation_request_t request = {
        .struct_size = sizeof (request),
        .operation_version = 1,
        .kind = MC_RUNTIME_FILE_OPERATION_VIEW,
        .display_name = display_name,
        .local_path = local_path,
        .mime_type = action->mime_type,
        .magic_group = action->magic_group,
    };
    const char *error = NULL;
    mc_runtime_file_operation_result_t result;

    if (target != NULL)
        request.target_viewer = mc_runtime_handle_for_object (MC_RUNTIME_HANDLE_VIEWER, target);
    result = mc_runtime_plugins_invoke_file_operation (action->plugin_id, action->submodule_id,
                                                       action->operation_id, &request, &error);
    if (opened != NULL)
        *opened = result == MC_RUNTIME_FILE_OPERATION_RESULT_HANDLED;
    if (result == MC_RUNTIME_FILE_OPERATION_RESULT_NOT_SUPPORTED)
        return FALSE;
    if (result == MC_RUNTIME_FILE_OPERATION_RESULT_FAILED
        && (g_strcmp0 (error, "runtime_not_found") == 0
            || g_strcmp0 (error, "package_not_found") == 0
            || g_strcmp0 (error, "operation_not_found") == 0
            || g_strcmp0 (error, "viewer_source_unavailable") == 0))
        return FALSE;
    if (result != MC_RUNTIME_FILE_OPERATION_RESULT_HANDLED)
    {
        const char *text = error != NULL ? error : _ ("The runtime file handler failed");

        if (target != NULL)
            mcview_load_text (target, text);
        else
            message (D_ERROR, MSG_ERROR, "%s", text);
    }
    return TRUE;
}

/* --------------------------------------------------------------------------------------------- */

/* A local panel, or a plugin whose entries are files on the disk below the panel directory */
static gboolean
panel_has_local_files (const WPanel *panel)
{
    return !panel->is_plugin_panel
        || (panel->plugin != NULL && (panel->plugin->flags & MC_PPF_LOCAL_FILES) != 0);
}

/* --------------------------------------------------------------------------------------------- */

static gboolean
panel_magic_view_local_file (WPanel *panel, const char *fname, const vfs_path_t *full_name_vpath,
                             WView *target)
{
    mc_magic_source_t source = {
        .display_name = fname,
        .local_path = vfs_path_as_str (full_name_vpath),
        .get_local_copy = NULL,
        .data = NULL,
    };
    mc_magic_action_t action = { 0 };
    char *type_copy = NULL;
    char *view_path = NULL;
    mc_magic_action_state_t state;
    gboolean handled = FALSE;

    /* An operation is handed a path to open(2), which a name inside an mc
       filesystem is not.  Those keep their mc.ext.ini handling. */
    if (!vfs_file_is_local (full_name_vpath))
        return FALSE;

    state = mc_magic_find_action (&source, "View", &type_copy, &action);
    if (state == MC_MAGIC_ACTION_FOUND)
    {
        if (action.submodule_id != NULL)
        {
            handled = panel_magic_runtime_view (&action, fname, vfs_path_as_str (full_name_vpath),
                                                target, NULL);
            if (!handled)
                goto fallback;
        }
        else
        {
            /* a plugin that is not installed or a full-screen show in quick view: plain viewer */
            if (!panel_plugin_view_operation_usable (action.plugin_id, action.operation_id,
                                                     target == NULL))
                goto fallback;
            handled = panel_plugin_view_local_file_by_operation (
                panel, fname, vfs_path_as_str (full_name_vpath), action.plugin_id,
                action.operation_id, action.magic_group, target == NULL, &view_path);
        }
        if (!handled)
            panel_magic_view_error (target, fname, &action);
        else
            panel_magic_show_view (target, view_path);
        handled = TRUE;
    }
    else if (state == MC_MAGIC_ACTION_ERROR)
    {
        panel_magic_view_error (target, fname, NULL);
        handled = TRUE;
    }

    if (type_copy != NULL)
    {
        unlink (type_copy);
        g_free (type_copy);
    }
    mc_magic_action_clear (&action);
    return handled;

fallback:
    if (type_copy != NULL)
    {
        unlink (type_copy);
        g_free (type_copy);
    }
    mc_magic_action_clear (&action);
    return FALSE;
}

/* --------------------------------------------------------------------------------------------- */

/* When no rule handles the entry, the copy taken to tell its type goes to @copy_out, for the
   viewer to show instead of asking the plugin for the entry a second time */
static gboolean
panel_magic_view_plugin_file (WPanel *panel, const file_entry_t *fe, WView *target, char **copy_out)
{
    panel_magic_source_data_t source_data = {
        .panel = panel,
        .fname = fe->fname->str,
    };
    mc_magic_source_t source = {
        .display_name = fe->fname->str,
        .local_path = NULL,
        .get_local_copy = panel_magic_get_local_copy,
        .data = &source_data,
    };
    mc_magic_action_t action = { 0 };
    char *type_copy = NULL;
    char *view_path = NULL;
    mc_magic_action_state_t state;
    gboolean handled = FALSE;

    state = mc_magic_find_action (&source, "View", &type_copy, &action);
    if (state == MC_MAGIC_ACTION_FOUND)
    {
        if (action.submodule_id != NULL)
        {
            gboolean opened = FALSE;

            if (type_copy == NULL)
                (void) panel_magic_get_local_copy (&source_data, &type_copy);
            if (type_copy != NULL)
                handled =
                    panel_magic_runtime_view (&action, fe->fname->str, type_copy, target, &opened);
            if (!handled)
                goto fallback;
            if (target != NULL && opened)
            {
                mcview_set_tmp_preview (target, type_copy);
                g_free (type_copy);
                type_copy = NULL;
            }
        }
        else
        {
            /* entries of a plugin panel are viewed through a stream: no full-screen show */
            if (!panel_plugin_view_operation_usable (action.plugin_id, action.operation_id, FALSE))
                goto fallback;
            handled =
                panel_plugin_view_entry_by_operation (panel, fe->fname->str, action.plugin_id,
                                                      action.operation_id, type_copy, &view_path);
            type_copy = NULL; /* consumed or released by the native callee */
        }
        if (!handled)
            panel_magic_view_error (target, fe->fname->str, &action);
        else
            panel_magic_show_view (target, view_path);
        handled = TRUE;
    }
    else if (state == MC_MAGIC_ACTION_ERROR)
    {
        panel_magic_view_error (target, fe->fname->str, NULL);
        handled = TRUE;
    }
    else if (state == MC_MAGIC_ACTION_SKIPPED)
        handled = TRUE;

    if (!handled && copy_out != NULL)
    {
        *copy_out = type_copy;
        type_copy = NULL;
    }
    if (type_copy != NULL)
    {
        unlink (type_copy);
        g_free (type_copy);
    }
    mc_magic_action_clear (&action);
    return handled;

fallback:
    if (copy_out != NULL)
    {
        *copy_out = type_copy;
        type_copy = NULL;
    }
    if (type_copy != NULL)
    {
        unlink (type_copy);
        g_free (type_copy);
    }
    mc_magic_action_clear (&action);
    return FALSE;
}

/* --------------------------------------------------------------------------------------------- */

/* A copy of a plugin entry nobody took: removed */
static void
drop_magic_copy (char **copy)
{
    if (*copy != NULL)
    {
        unlink (*copy);
        g_clear_pointer (copy, g_free);
    }
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Run viewer (internal or external) on the current file.
 * If @plain_view is TRUE, force internal viewer and raw mode (used for F13).
 */
static void
do_view_cmd (WPanel *panel, gboolean plain_view)
{
    const file_entry_t *fe;
    char *magic_copy = NULL;  // the entry of a plugin, fetched to tell its type

    fe = panel_current_entry (panel);
    if (fe == NULL)
        return;

    if (!S_ISDIR (fe->st.st_mode) && !link_isdir (fe))
        panel_runtime_publish_file_open (panel, fe, "view");

    if (!plain_view && !S_ISDIR (fe->st.st_mode) && !link_isdir (fe))
    {
        gboolean handled;

        if (!panel_has_local_files (panel))
            handled = panel_magic_view_plugin_file (panel, fe, NULL, &magic_copy);
        else
        {
            vfs_path_t *full_name_vpath =
                vfs_path_append_new (panel->cwd_vpath, fe->fname->str, (char *) NULL);

            handled = panel_magic_view_local_file (panel, fe->fname->str, full_name_vpath, NULL);
            vfs_path_free (full_name_vpath, TRUE);
        }

        if (handled)
        {
            repaint_screen ();
            return;
        }
    }

    if (panel->is_plugin_panel && panel->plugin != NULL && panel->plugin_data != NULL
        && panel->plugin->view != NULL)
    {
        mc_pp_result_t r;

        r = panel->plugin->view (panel->plugin_data, fe->fname->str, &fe->st, plain_view);
        if (r == MC_PPR_OK || r == MC_PPR_FAILED)
        {
            drop_magic_copy (&magic_copy);
            repaint_screen ();
            return;
        }
    }

    // Directories are viewed by changing to them
    if (S_ISDIR (fe->st.st_mode) || link_isdir (fe))
    {
        vfs_path_t *fname_vpath;

        if (confirm_view_dir && (panel->marked != 0 || panel->dirs_marked != 0)
            && query_dialog (_ ("Confirmation"), _ ("Files tagged, want to cd?"), D_NORMAL, 2,
                             _ ("&Yes"), _ ("&No"))
                != 0)
            return;

        // the plugin owns the directories of its panel
        if (panel->is_plugin_panel)
        {
            send_message (panel, NULL, MSG_ACTION, CK_Enter, NULL);
            return;
        }

        fname_vpath = vfs_path_from_str (fe->fname->str);
        if (!panel_cd (panel, fname_vpath, cd_exact))
            cd_error_message (fe->fname->str);
        vfs_path_free (fname_vpath, TRUE);
    }
    else if (panel->is_plugin_panel && panel->plugin != NULL && panel->plugin_data != NULL
             && (panel->plugin->flags & MC_PPF_LOCAL_FILES) == 0)
    {
        if (panel->plugin->get_local_copy == NULL)
        {
            message (D_ERROR, MSG_ERROR, _ ("This plugin does not support file viewing"));
            return;
        }

        {
            char *local_path = NULL;
            mc_pp_result_t r = MC_PPR_OK;

            if (magic_copy != NULL)
            {
                local_path = magic_copy;
                magic_copy = NULL;
            }
            else
                r = panel->plugin->get_local_copy (panel->plugin_data, fe->fname->str, &local_path);
            if (r != MC_PPR_OK || local_path == NULL)
            {
                if (r != MC_PPR_SKIPPED)
                    message (D_ERROR, MSG_ERROR, _ ("Cannot get local copy of %s"), fe->fname->str);
                g_free (local_path);
                return;
            }

            {
                vfs_path_t *local_vpath;

                local_vpath = vfs_path_from_str (local_path);
                view_file (local_vpath, plain_view, use_internal_view);
                vfs_path_free (local_vpath, TRUE);
            }
            unlink (local_path);
            g_free (local_path);
        }
    }
    else
    {
        vfs_path_t *filename_vpath;

        filename_vpath = vfs_path_from_str (fe->fname->str);
        view_file (filename_vpath, plain_view, use_internal_view);
        vfs_path_free (filename_vpath, TRUE);
    }

    drop_magic_copy (&magic_copy);
    repaint_screen ();
}

/* --------------------------------------------------------------------------------------------- */

void
mcview_load_panel_current (struct WView *view, WPanel *panel)
{
    const file_entry_t *fe;
    char *magic_copy = NULL;  // the entry of a plugin, fetched to tell its type

    mcview_remove_tmp_preview ((WView *) view);

    fe = panel != NULL ? panel_current_entry (panel) : NULL;
    if (fe == NULL)
    {
        mcview_load ((WView *) view, NULL, "", 0, 0, 0);
        return;
    }

    if (!S_ISDIR (fe->st.st_mode) && !link_isdir (fe))
    {
        gboolean handled;

        if (!panel_has_local_files (panel))
            handled = panel_magic_view_plugin_file (panel, fe, (WView *) view, &magic_copy);
        else
        {
            vfs_path_t *full_name_vpath =
                vfs_path_append_new (panel->cwd_vpath, fe->fname->str, (char *) NULL);

            handled = panel_magic_view_local_file (panel, fe->fname->str, full_name_vpath,
                                                   (WView *) view);
            vfs_path_free (full_name_vpath, TRUE);
        }
        if (handled)
            return;
    }

    /* Plugin entries need a local copy; the view is given the path to own. */
    if (panel->is_plugin_panel && panel->plugin != NULL && panel->plugin_data != NULL
        && (panel->plugin->flags & MC_PPF_LOCAL_FILES) == 0)
    {
        char *local_path = NULL;
        mc_pp_result_t r = MC_PPR_NOT_SUPPORTED;

        /* A plugin directory is a tree node, not a directory on disk. */
        if (panel->plugin->get_quick_view != NULL)
        {
            gboolean prev_quiet;

            prev_quiet = panel_plugin_set_quiet_messages (TRUE);
            r = panel->plugin->get_quick_view (panel->plugin_data, fe->fname->str, &fe->st,
                                               &local_path);
            panel_plugin_set_quiet_messages (prev_quiet);
        }

        if (r == MC_PPR_NOT_SUPPORTED && !S_ISDIR (fe->st.st_mode)
            && panel->plugin->get_local_copy != NULL)
        {
            if (local_path != NULL)
                unlink (local_path);
            g_free (local_path);
            local_path = NULL;

            if (magic_copy != NULL)
            {
                local_path = magic_copy;
                magic_copy = NULL;
                r = MC_PPR_OK;
            }
            else
            {
                gboolean prev_quiet;

                prev_quiet = panel_plugin_set_quiet_messages (TRUE);
                r = panel->plugin->get_local_copy (panel->plugin_data, fe->fname->str, &local_path);
                panel_plugin_set_quiet_messages (prev_quiet);
            }
        }

        if (r == MC_PPR_OK && local_path != NULL)
        {
            mcview_load ((WView *) view, NULL, local_path, 0, 0, 0);
            mcview_set_tmp_preview ((WView *) view, local_path);
        }
        else
        {
            /* Failed says so in the panel; nothing to preview stays blank. */
            if (r == MC_PPR_FAILED)
                mcview_load_text ((WView *) view, _ ("Cannot read the contents"));
            else
                mcview_load ((WView *) view, NULL, "", 0, 0, 0);
            if (local_path != NULL)
                unlink (local_path);
        }
        g_free (local_path);
        drop_magic_copy (&magic_copy);
        return;
    }

    drop_magic_copy (&magic_copy);
    mcview_load ((WView *) view, NULL, fe->fname->str, 0, 0, 0);
}

/* --------------------------------------------------------------------------------------------- */

static inline void
do_edit (const vfs_path_t *what_vpath)
{
    edit_file_at_line (what_vpath, use_internal_edit, 0);
}

/* --------------------------------------------------------------------------------------------- */

static int
compare_files (const vfs_path_t *vpath1, const vfs_path_t *vpath2, off_t size)
{
    int file1;
    int result = -1;  // Different by default

    if (size == 0)
        return 0;

    file1 = open (vfs_path_as_str (vpath1), O_RDONLY);
    if (file1 >= 0)
    {
        int file2;

        file2 = open (vfs_path_as_str (vpath2), O_RDONLY);
        if (file2 >= 0)
        {
            char buf1[IO_BUFSIZE], buf2[IO_BUFSIZE];
            ssize_t n1, n2;

            rotate_dash (TRUE);
            do
            {
                while ((n1 = read (file1, buf1, sizeof (buf1))) == -1 && errno == EINTR)
                    ;
                while ((n2 = read (file2, buf2, sizeof (buf2))) == -1 && errno == EINTR)
                    ;
            }
            while (n1 == n2 && n1 == sizeof (buf1) && memcmp (buf1, buf2, sizeof (buf1)) == 0);
            result = (n1 != n2) || (memcmp (buf1, buf2, MIN ((size_t) n1, sizeof (buf1))) != 0);
            rotate_dash (FALSE);

            close (file2);
        }
        close (file1);
    }

    return result;
}

/* --------------------------------------------------------------------------------------------- */

static void
compare_dir (WPanel *panel, const WPanel *other, enum CompareMode mode)
{
    int i, j;

    // No marks by default
    panel->marked = 0;
    panel->total = 0;
    panel->dirs_marked = 0;

    // Handle all files in the panel
    for (i = 0; i < panel->dir.len; i++)
    {
        file_entry_t *source = &panel->dir.list[i];
        const char *source_fname;

        // Default: unmarked
        file_mark (panel, i, 0);

        // Skip directories
        if (S_ISDIR (source->st.st_mode))
            continue;

        source_fname = source->fname->str;
        if (panel->is_panelized)
            source_fname = x_basename (source_fname);

        // Search the corresponding entry from the other panel
        for (j = 0; j < other->dir.len; j++)
        {
            const char *other_fname;

            other_fname = other->dir.list[j].fname->str;
            if (other->is_panelized)
                other_fname = x_basename (other_fname);

            if (strcmp (source_fname, other_fname) == 0)
                break;
        }

        if (j >= other->dir.len)
            // Not found -> mark
            do_file_mark (panel, i, 1);
        else
        {
            // Found
            file_entry_t *target = &other->dir.list[j];

            if (mode != compare_size_only)
                // Older version is not marked
                if (source->st.st_mtime < target->st.st_mtime)
                    continue;

            // Newer version with different size is marked
            if (source->st.st_size != target->st.st_size)
            {
                do_file_mark (panel, i, 1);
                continue;
            }

            if (mode == compare_size_only)
                continue;

            if (mode == compare_quick)
            {
                // Thorough compare off, compare only time stamps
                // Mark newer version, don't mark version with the same date
                if (source->st.st_mtime > target->st.st_mtime)
                    do_file_mark (panel, i, 1);

                continue;
            }

            // Thorough compare on, do byte-by-byte comparison
            {
                vfs_path_t *src_name, *dst_name;

                src_name =
                    vfs_path_append_new (panel->cwd_vpath, source->fname->str, (char *) NULL);
                dst_name =
                    vfs_path_append_new (other->cwd_vpath, target->fname->str, (char *) NULL);
                if (compare_files (src_name, dst_name, source->st.st_size))
                    do_file_mark (panel, i, 1);
                vfs_path_free (src_name, TRUE);
                vfs_path_free (dst_name, TRUE);
            }
        }
    }  // for (i ...)
}

/* --------------------------------------------------------------------------------------------- */

static void
do_link (link_type_t link_type, const char *fname)
{
    char *dest = NULL, *src = NULL;
    vfs_path_t *dest_vpath = NULL;

    if (link_type == LINK_HARDLINK)
    {
        vfs_path_t *fname_vpath;

        src = g_strdup_printf (_ ("Link %s to:"), str_trunc (fname, 46));
        dest =
            input_expand_dialog (_ ("Link"), src, MC_HISTORY_FM_LINK, "", INPUT_COMPLETE_FILENAMES);
        if (dest == NULL || *dest == '\0')
            goto cleanup;

        save_cwds_stat ();

        fname_vpath = vfs_path_from_str (fname);
        dest_vpath = vfs_path_from_str (dest);
        if (mc_link (fname_vpath, dest_vpath) == -1)
            file_error_message (_ ("Cannot create link\n%s"), dest);
        vfs_path_free (fname_vpath, TRUE);
    }
    else
    {
        vfs_path_t *s, *d;

        /* suggest the full path for symlink, and either the full or
           relative path to the file it points to  */
        s = vfs_path_append_new (current_panel->cwd_vpath, fname, (char *) NULL);

        if (get_other_type () == view_listing)
            d = vfs_path_append_new (other_panel->cwd_vpath, fname, (char *) NULL);
        else
            d = vfs_path_from_str (fname);

        if (link_type == LINK_SYMLINK_RELATIVE)
        {
            char *s_str;

            s_str = diff_two_paths (other_panel->cwd_vpath, s);
            vfs_path_free (s, TRUE);
            s = vfs_path_from_str_flags (s_str, VPF_NO_CANON);
            g_free (s_str);
        }

        symlink_box (s, d, &dest, &src);
        vfs_path_free (d, TRUE);
        vfs_path_free (s, TRUE);

        if (dest == NULL || *dest == '\0' || src == NULL || *src == '\0')
            goto cleanup;

        save_cwds_stat ();

        dest_vpath = vfs_path_from_str_flags (dest, VPF_NO_CANON);

        s = vfs_path_from_str (src);
        if (mc_symlink (dest_vpath, s) == -1)
            file_error_message (_ ("Cannot create symbolic link\n%s"), dest);
        vfs_path_free (s, TRUE);
    }

    update_panels (UP_OPTIMIZE, UP_KEEPSEL);
    repaint_screen ();

cleanup:
    vfs_path_free (dest_vpath, TRUE);
    g_free (src);
    g_free (dest);
}

/* --------------------------------------------------------------------------------------------- */

/* --------------------------------------------------------------------------------------------- */

static void
configure_panel_listing (WPanel *p, int list_format, int brief_cols, gboolean use_msformat,
                         char **user, char **status)
{
    p->user_mini_status = use_msformat;
    p->list_format = list_format;
    p->view_mode_id = 0;  // the format is hand-picked now, not a named mode

    if (list_format == list_brief)
        p->brief_cols = brief_cols;

    if (list_format == list_user || use_msformat)
    {
        g_free (p->user_format);
        p->user_format = *user;
        *user = NULL;

        g_free (p->user_status_format[list_format]);
        p->user_status_format[list_format] = *status;
        *status = NULL;

        set_panel_formats (p);
    }

    set_panel_formats (p);
    do_refresh ();
}

/* --------------------------------------------------------------------------------------------- */

static void
switch_to_listing (int panel_index)
{
    if (get_panel_type (panel_index) != view_listing)
        create_panel (panel_index, view_listing);
}

/* --------------------------------------------------------------------------------------------- */
/*** public functions ****************************************************************************/
/* --------------------------------------------------------------------------------------------- */

gboolean
view_file_at_line (const vfs_path_t *filename_vpath, gboolean plain_view, gboolean internal,
                   long start_line, off_t search_start, off_t search_end)
{
    gboolean ret = TRUE;

    if (plain_view)
    {
        mcview_mode_flags_t changed_flags;

        mcview_clear_mode_flags (&changed_flags);
        mcview_altered_flags.hex = FALSE;
        mcview_altered_flags.magic = FALSE;
        mcview_altered_flags.nroff = FALSE;
        if (mcview_global_flags.hex)
            changed_flags.hex = TRUE;
        if (mcview_global_flags.magic)
            changed_flags.magic = TRUE;
        if (mcview_global_flags.nroff)
            changed_flags.nroff = TRUE;
        mcview_global_flags.hex = FALSE;
        mcview_global_flags.magic = FALSE;
        mcview_global_flags.nroff = FALSE;

        ret = mcview_viewer (NULL, filename_vpath, start_line, search_start, search_end);

        if (changed_flags.hex && !mcview_altered_flags.hex)
            mcview_global_flags.hex = TRUE;
        if (changed_flags.magic && !mcview_altered_flags.magic)
            mcview_global_flags.magic = TRUE;
        if (changed_flags.nroff && !mcview_altered_flags.nroff)
            mcview_global_flags.nroff = TRUE;

        dialog_switch_process_pending ();
    }
    else if (internal)
    {
        char view_entry[BUF_TINY];

        if (start_line > 0)
            g_snprintf (view_entry, sizeof (view_entry), "View:%ld", start_line);
        else
            strcpy (view_entry, "View");

        ret = (regex_command (filename_vpath, view_entry) == 0);
        if (ret)
        {
            ret = mcview_viewer (NULL, filename_vpath, start_line, search_start, search_end);
            dialog_switch_process_pending ();
        }
    }
    else
    {
        static const char *viewer = NULL;

        if (viewer == NULL)
        {
            viewer = getenv ("VIEWER");
            if (viewer == NULL)
                viewer = getenv ("PAGER");
            if (viewer == NULL)
                viewer = "view";
        }

        execute_external_editor_or_viewer (viewer, filename_vpath, start_line);
    }

    return ret;
}

/* --------------------------------------------------------------------------------------------- */
/** view_file (filename, plain_view, internal)
 *
 * Inputs:
 *   filename_vpath: The file name to view
 *   plain_view:     If set does not do any fancy pre-processing (no filtering) and
 *                   always invokes the internal viewer.
 *   internal:       If set uses the internal viewer, otherwise an external viewer.
 */

gboolean
view_file (const vfs_path_t *filename_vpath, gboolean plain_view, gboolean internal)
{
    return view_file_at_line (filename_vpath, plain_view, internal, 0, 0, 0);
}

/* --------------------------------------------------------------------------------------------- */
/**
 * View a file outside a panel (mview, -v) by its View rule in magic.ini, when that rule is
 * a runtime handler: lua-markdown for a .md file.  The handlers of panel plugins need a panel
 * and are left to mc.ext.ini.  Returns FALSE when no such rule takes the file.
 */

gboolean
view_file_by_magic_rule (const vfs_path_t *filename_vpath)
{
    const char *path;
    mc_magic_source_t source = { 0 };
    mc_magic_action_t action = { 0 };
    char *type_copy = NULL;
    gboolean handled = FALSE;

    if (filename_vpath == NULL || !vfs_file_is_local (filename_vpath))
        return FALSE;

    path = vfs_path_as_str (filename_vpath);
    source.display_name = path;
    source.local_path = path;

    if (mc_magic_find_action (&source, "View", &type_copy, &action) == MC_MAGIC_ACTION_FOUND
        && action.submodule_id != NULL)
        handled = panel_magic_runtime_view (&action, path, path, NULL, NULL);

    if (type_copy != NULL)
    {
        unlink (type_copy);
        g_free (type_copy);
    }
    mc_magic_action_clear (&action);
    return handled;
}

/* --------------------------------------------------------------------------------------------- */
/** Run user's preferred viewer on the current file */

void
view_cmd (WPanel *panel)
{
    do_view_cmd (panel, FALSE);
}

/* --------------------------------------------------------------------------------------------- */
/** Ask for file and run user's preferred viewer on it */

void
view_file_cmd (const WPanel *panel)
{
    const file_entry_t *fe;
    char *filename;
    vfs_path_t *vpath;

    fe = panel_current_entry (panel);
    if (fe == NULL)
        return;

    filename = input_expand_dialog (_ ("View file"), _ ("Filename:"), MC_HISTORY_FM_VIEW_FILE,
                                    fe->fname->str, INPUT_COMPLETE_FILENAMES);
    if (filename == NULL)
        return;

    vpath = vfs_path_from_str (filename);
    g_free (filename);
    view_file (vpath, FALSE, use_internal_view);
    vfs_path_free (vpath, TRUE);
}

/* --------------------------------------------------------------------------------------------- */
/** Run plain internal viewer on the current file */
void
view_raw_cmd (WPanel *panel)
{
    do_view_cmd (panel, TRUE);
}

/* --------------------------------------------------------------------------------------------- */

void
view_filtered_cmd (const WPanel *panel)
{
    char *command;
    char *initial_command;

    initial_command = mcterm_overlay_cmdline_text ();
    if (initial_command == NULL)
    {
        const file_entry_t *fe;

        fe = panel_current_entry (panel);
        if (fe == NULL)
            return;

        initial_command = g_strdup (fe->fname->str);
    }

    command = input_dialog (_ ("Filtered view"), _ ("Filter command and arguments:"),
                            MC_HISTORY_FM_FILTERED_VIEW, initial_command,
                            INPUT_COMPLETE_FILENAMES | INPUT_COMPLETE_COMMANDS);
    g_free (initial_command);

    if (command != NULL)
    {
        mcview_viewer (command, NULL, 0, 0, 0);
        g_free (command);
        dialog_switch_process_pending ();
    }
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Put a file name into the command to apply: %f (or %p) is the name, %n the name without the
 * extension and %x the extension, quoted for the shell. The other macros of the user menu are
 * left for it to expand, and so is %%.
 */

static void
apply_add_line (GString *script, const char *command, const char *fname)
{
    const char *ext;
    const char *s;

    // a name that begins with a dot has no extension
    ext = strrchr (fname, '.');
    if (ext == fname)
        ext = NULL;

    g_string_append_c (script, '\t');

    for (s = command; *s != '\0'; s++)
    {
        char *text = NULL;

        if (*s != '%' || s[1] == '\0')
        {
            g_string_append_c (script, *s);
            continue;
        }

        s++;
        switch (*s)
        {
        case 'f':
        case 'p':
            text = name_quote (fname, TRUE);
            break;
        case 'n':
        {
            char *stem;

            stem = ext == NULL ? g_strdup (fname) : g_strndup (fname, (gsize) (ext - fname));
            text = name_quote (stem, TRUE);
            g_free (stem);
            break;
        }
        case 'x':
            text = ext == NULL ? NULL : name_quote (ext + 1, TRUE);
            break;
        default:
            g_string_append_c (script, '%');
            g_string_append_c (script, *s);
            continue;
        }

        if (text != NULL)
        {
            g_string_append (script, text);
            g_free (text);
        }
    }

    g_string_append_c (script, '\n');
}

/* --------------------------------------------------------------------------------------------- */
/**
 * Apply a command to the files of the panel, which is Ctrl-G of Far mode: the command is run for
 * every tagged file, or for the file under the cursor when none is tagged.
 */

void
apply_cmd (WPanel *panel)
{
    char *command;
    GString *script;
    gboolean any = FALSE;
    int skipped = 0;

    if (panel == NULL)
        return;

    command = input_dialog (_ ("Apply command"),
                            _ ("Command for the files (%f name, %n name without extension, "
                               "%x extension):"),
                            MC_HISTORY_FM_APPLY_COMMAND, "",
                            INPUT_COMPLETE_FILENAMES | INPUT_COMPLETE_COMMANDS);
    if (command == NULL)
        return;

    if (*command == '\0')
    {
        g_free (command);
        return;
    }

    // the first line is the title of a menu entry, the lines under it are the commands
    script = g_string_new (_ ("Apply command"));
    g_string_append_c (script, '\n');

    if (panel->marked != 0)
    {
        int i;

        for (i = 0; i < panel->dir.len; i++)
            if (panel->dir.list[i].f.marked != 0 && !DIR_IS_DOTDOT (panel->dir.list[i].fname->str))
            {
                // a line break would end the command in the script of the user menu
                if (strchr (panel->dir.list[i].fname->str, '\n') != NULL)
                    skipped++;
                else
                {
                    apply_add_line (script, command, panel->dir.list[i].fname->str);
                    any = TRUE;
                }
            }
    }
    else
    {
        const file_entry_t *fe;

        fe = panel_current_entry (panel);
        if (fe != NULL && !DIR_IS_DOTDOT (fe->fname->str))
        {
            if (strchr (fe->fname->str, '\n') != NULL)
                skipped++;
            else
            {
                apply_add_line (script, command, fe->fname->str);
                any = TRUE;
            }
        }
    }

    if (any)
    {
        user_menu_execute (NULL, script->str, TRUE);
        update_panels (UP_OPTIMIZE, UP_KEEPSEL);
        repaint_screen ();
    }

    if (skipped != 0)
        message (D_ERROR, MSG_ERROR,
                 ngettext ("%d file is skipped: its name has a line break",
                           "%d files are skipped: their names have a line break", skipped),
                 skipped);

    g_string_free (script, TRUE);
    g_free (command);
}

/* --------------------------------------------------------------------------------------------- */

void
edit_file_at_line (const vfs_path_t *what_vpath, gboolean internal, long start_line)
{
#ifdef USE_INTERNAL_EDIT
    if (internal)
    {
        const edit_arg_t arg = { (vfs_path_t *) what_vpath, start_line, 0, -1 };

        edit_file (&arg);
        dialog_switch_process_pending ();
    }
    else
#endif
    {
        static const char *editor = NULL;

        (void) internal;

        if (editor == NULL)
        {
            editor = getenv ("EDITOR");
            if (editor == NULL)
                editor = get_default_editor ();
        }

        execute_external_editor_or_viewer (editor, what_vpath, start_line);
    }
}

/* --------------------------------------------------------------------------------------------- */

/* Edit a file that lives on a plugin panel: fetch a local copy, run the editor
   (internal when @force_internal), and push it back via save_file if it
   changed. The entry name is copied before opening the editor. */
static void
edit_plugin_panel_file (const WPanel *panel, const file_entry_t *fe, gboolean force_internal)
{
    char *plugin_fname;
    char *local_path = NULL;
    mc_pp_result_t r;
    vfs_path_t *local_vpath;
    char *before_contents = NULL;
    gsize before_len = 0;
    gboolean had_before;

    if (panel->plugin->get_local_copy == NULL)
    {
        message (D_ERROR, MSG_ERROR, _ ("This plugin does not support file editing"));
        return;
    }

    /* A remote helper asked for a directory may announce a size and then send
       nothing, leaving the fetch waiting for bytes that never arrive. */
    if (S_ISDIR (fe->st.st_mode) || link_isdir (fe))
    {
        message (D_ERROR, MSG_ERROR, _ ("%s\nis not a regular file"), fe->fname->str);
        return;
    }

    plugin_fname = g_strdup (fe->fname->str);
    r = panel->plugin->get_local_copy (panel->plugin_data, plugin_fname, &local_path);
    if (r != MC_PPR_OK || local_path == NULL)
    {
        if (r != MC_PPR_SKIPPED)
            message (D_ERROR, MSG_ERROR, _ ("Cannot get local copy of %s"), plugin_fname);
        g_free (local_path);
        g_free (plugin_fname);
        return;
    }

    had_before = g_file_get_contents (local_path, &before_contents, &before_len, NULL);

    local_vpath = vfs_path_from_str (local_path);
    if (regex_command (local_vpath, "Edit") == 0)
    {
        if (force_internal)
            edit_file_at_line (local_vpath, TRUE, 1);
        else
            do_edit (local_vpath);
    }
    vfs_path_free (local_vpath, TRUE);

    /* Compare contents rather than mtime: mtime has 1-second granularity
       and can miss a quick edit saved within the same second. */
    if (panel->plugin->save_file != NULL)
    {
        char *after_contents = NULL;
        gsize after_len = 0;
        gboolean changed = FALSE;

        if (g_file_get_contents (local_path, &after_contents, &after_len, NULL))
        {
            changed = !had_before || after_len != before_len
                || memcmp (after_contents, before_contents, after_len) != 0;
            g_free (after_contents);
        }

        if (changed
            && panel->plugin->save_file (panel->plugin_data, local_path, plugin_fname) != MC_PPR_OK)
            message (D_ERROR, MSG_ERROR, _ ("Cannot save %s back to plugin"), plugin_fname);
    }

    unlink (local_path);
    g_free (before_contents);
    g_free (local_path);
    g_free (plugin_fname);
}

/* --------------------------------------------------------------------------------------------- */

void
edit_cmd (const WPanel *panel)
{
    const file_entry_t *fe;
    vfs_path_t *fname;

    fe = panel_current_entry (panel);
    if (fe == NULL)
        return;

    if (!S_ISDIR (fe->st.st_mode) && !link_isdir (fe))
        panel_runtime_publish_file_open ((WPanel *) panel, fe, "edit");

    if (panel->is_plugin_panel && panel->plugin != NULL && panel->plugin_data != NULL
        && (panel->plugin->flags & MC_PPF_LOCAL_FILES) == 0)
    {
        edit_plugin_panel_file (panel, fe, FALSE);
        return;
    }

    fname = vfs_path_from_str (fe->fname->str);
    if (regex_command (fname, "Edit") == 0)
        do_edit (fname);
    vfs_path_free (fname, TRUE);
}

/* --------------------------------------------------------------------------------------------- */

#ifdef USE_INTERNAL_EDIT
void
edit_cmd_force_internal (const WPanel *panel)
{
    const file_entry_t *fe;
    vfs_path_t *fname;

    fe = panel_current_entry (panel);
    if (fe == NULL)
        return;

    if (!S_ISDIR (fe->st.st_mode) && !link_isdir (fe))
        panel_runtime_publish_file_open ((WPanel *) panel, fe, "edit");

    if (panel->is_plugin_panel && panel->plugin != NULL && panel->plugin_data != NULL
        && (panel->plugin->flags & MC_PPF_LOCAL_FILES) == 0)
    {
        edit_plugin_panel_file (panel, fe, TRUE);
        return;
    }

    fname = vfs_path_from_str (fe->fname->str);
    if (regex_command (fname, "Edit") == 0)
        edit_file_at_line (fname, TRUE, 1);
    vfs_path_free (fname, TRUE);
}
#endif

/* --------------------------------------------------------------------------------------------- */

void
edit_cmd_new (void)
{
    vfs_path_t *fname_vpath = NULL;

    if (editor_ask_filename_before_edit)
    {
        char *fname;

        fname = input_expand_dialog (_ ("Edit file"), _ ("Enter file name:"), MC_HISTORY_EDIT_LOAD,
                                     "", INPUT_COMPLETE_FILENAMES);
        if (fname == NULL)
            return;

        if (*fname != '\0')
            fname_vpath = vfs_path_from_str (fname);

        g_free (fname);
    }

    mc_global.source_codepage = default_source_codepage;
    do_edit (fname_vpath);

    vfs_path_free (fname_vpath, TRUE);
}

/* --------------------------------------------------------------------------------------------- */

void
mkdir_cmd (WPanel *panel)
{
    const file_entry_t *fe;
    char *dir;
    const char *name = "";

    if (panel != NULL && panel->is_plugin_panel)
    {
        plugin_panel_create_cmd (panel);
        return;
    }

    fe = panel_current_entry (panel);
    if (fe == NULL)
        return;

    // If 'on' then automatically fills name with current item name
    if (auto_fill_mkdir_name && !DIR_IS_DOTDOT (fe->fname->str))
        name = fe->fname->str;

    dir = input_expand_dialog (_ ("Create a new Directory"), _ ("Enter directory name:"),
                               MC_HISTORY_FM_MKDIR, name, INPUT_COMPLETE_FILENAMES);

    if (dir != NULL && *dir != '\0')
    {
        vfs_path_t *absdir;

        if (IS_PATH_SEP (dir[0]) || dir[0] == '~')
            absdir = vfs_path_from_str (dir);
        else
        {
            // possible escaped '~'
            // allow create directory with name '~'
            char *tmpdir = dir;

            if (dir[0] == '\\' && dir[1] == '~')
                tmpdir = dir + 1;

            absdir = vfs_path_append_new (panel->cwd_vpath, tmpdir, (char *) NULL);
        }

        save_cwds_stat ();

        if (my_mkdir (absdir, 0777) != 0)
            file_error_message (_ ("Cannot create directory\n%s"), vfs_path_as_str (absdir));
        else
        {
            update_panels (UP_OPTIMIZE, dir);
            repaint_screen ();
            select_item (panel);
        }

        vfs_path_free (absdir, TRUE);
    }
    g_free (dir);
}

/* --------------------------------------------------------------------------------------------- */

void
reread_cmd (void)
{
    panel_update_flags_t flag = UP_ONLY_CURRENT;

    if (get_current_type () == view_listing && get_other_type () == view_listing
        && vfs_path_equal (current_panel->cwd_vpath, other_panel->cwd_vpath))
        flag = UP_OPTIMIZE;

    update_panels (UP_RELOAD | flag, UP_KEEPSEL);
    repaint_screen ();
}

/* --------------------------------------------------------------------------------------------- */

void
ext_cmd (void)
{
    vfs_path_t *extdir_vpath;
    int dir = 0;

    if (geteuid () == 0)
        dir = query_dialog (_ ("Extension file edit"), _ ("Which extension file you want to edit?"),
                            D_NORMAL, 2, _ ("&User"), _ ("&System Wide"));

    extdir_vpath = vfs_path_build_filename (mc_global.sysconfig_dir, MC_EXT_FILE, (char *) NULL);

    if (dir == 0)
    {
        vfs_path_t *buffer_vpath;

        buffer_vpath = mc_config_get_full_vpath (MC_EXT_FILE);
        check_for_default (extdir_vpath, buffer_vpath);
        do_edit (buffer_vpath);
        vfs_path_free (buffer_vpath, TRUE);
    }
    else if (dir == 1)
    {
        if (!exist_file (vfs_path_get_last_path_str (extdir_vpath)))
        {
            vfs_path_free (extdir_vpath, TRUE);
            extdir_vpath =
                vfs_path_build_filename (mc_global.share_data_dir, MC_EXT_FILE, (char *) NULL);
        }
        do_edit (extdir_vpath);
    }

    vfs_path_free (extdir_vpath, TRUE);
    flush_extension_file ();
}

/* --------------------------------------------------------------------------------------------- */
/** edit file menu for mc */

void
edit_mc_menu_cmd (void)
{
    vfs_path_t *buffer_vpath;
    vfs_path_t *menufile_vpath;
    int dir = 0;

    // The menu that edits itself keeps files of its own, and F2 opens those.
    if (user_menu_ini_own_exists ())
    {
        char *file;

        query_set_sel (1);
        dir = query_dialog (_ ("Menu edit"), _ ("Which menu file do you want to edit?"), D_NORMAL,
                            2, _ ("&Local"), _ ("&User"));
        if (dir < 0)
            return;

        file = user_menu_ini_path (dir == 0);
        buffer_vpath = vfs_path_from_str (file);
        g_free (file);

        edit_file_at_line (buffer_vpath, TRUE, 1);
        vfs_path_free (buffer_vpath, TRUE);
        return;
    }

    query_set_sel (1);
    dir = query_dialog (_ ("Menu edit"), _ ("Which menu file do you want to edit?"), D_NORMAL,
                        geteuid () ? 2 : 3, _ ("&Local"), _ ("&User"), _ ("&System Wide"));

    menufile_vpath =
        vfs_path_build_filename (mc_global.sysconfig_dir, MC_GLOBAL_MENU, (char *) NULL);

    if (!exist_file (vfs_path_get_last_path_str (menufile_vpath)))
    {
        vfs_path_free (menufile_vpath, TRUE);
        menufile_vpath =
            vfs_path_build_filename (mc_global.share_data_dir, MC_GLOBAL_MENU, (char *) NULL);
    }

    switch (dir)
    {
    case 0:
        buffer_vpath = vfs_path_from_str (MC_LOCAL_MENU);
        check_for_default (menufile_vpath, buffer_vpath);
        chmod (vfs_path_get_last_path_str (buffer_vpath), 0600);
        break;

    case 1:
        buffer_vpath = mc_config_get_full_vpath (MC_USERMENU_FILE);
        check_for_default (menufile_vpath, buffer_vpath);
        break;

    case 2:
        buffer_vpath =
            vfs_path_build_filename (mc_global.sysconfig_dir, MC_GLOBAL_MENU, (char *) NULL);
        if (!exist_file (vfs_path_get_last_path_str (buffer_vpath)))
        {
            vfs_path_free (buffer_vpath, TRUE);
            buffer_vpath =
                vfs_path_build_filename (mc_global.share_data_dir, MC_GLOBAL_MENU, (char *) NULL);
        }
        break;

    default:
        vfs_path_free (menufile_vpath, TRUE);
        return;
    }

    do_edit (buffer_vpath);

    vfs_path_free (buffer_vpath, TRUE);
    vfs_path_free (menufile_vpath, TRUE);
}

/* --------------------------------------------------------------------------------------------- */

void
edit_fhl_cmd (void)
{
    vfs_path_t *fhlfile_vpath = NULL;
    int dir = 0;

    if (geteuid () == 0)
        dir = query_dialog (_ ("Highlighting groups file edit"),
                            _ ("Which highlighting file you want to edit?"), D_NORMAL, 2,
                            _ ("&User"), _ ("&System Wide"));

    fhlfile_vpath =
        vfs_path_build_filename (mc_global.sysconfig_dir, MC_FHL_INI_FILE, (char *) NULL);

    if (dir == 0)
    {
        vfs_path_t *buffer_vpath;

        buffer_vpath = mc_config_get_full_vpath (MC_FHL_INI_FILE);
        check_for_default (fhlfile_vpath, buffer_vpath);
        do_edit (buffer_vpath);
        vfs_path_free (buffer_vpath, TRUE);
    }
    else if (dir == 1)
    {
        if (!exist_file (vfs_path_get_last_path_str (fhlfile_vpath)))
        {
            vfs_path_free (fhlfile_vpath, TRUE);
            fhlfile_vpath =
                vfs_path_build_filename (mc_global.sysconfig_dir, MC_FHL_INI_FILE, (char *) NULL);
        }
        do_edit (fhlfile_vpath);
    }

    vfs_path_free (fhlfile_vpath, TRUE);
    // refresh highlighting rules
    mc_fhl_free (&mc_filehighlight);
    mc_filehighlight = mc_fhl_new (TRUE);
}

/* --------------------------------------------------------------------------------------------- */

void
hotlist_cmd (WPanel *panel)
{
    char *target;
    gboolean to_other = FALSE;

    target = hotlist_show (panel, &to_other);
    if (target != NULL)
        hotlist_go (target, to_other);
}

/* --------------------------------------------------------------------------------------------- */

void
hotlist_go (char *target, gboolean to_other)
{
    char *path;

    // a plugin address goes as it is, a path through the parser of the old VFS syntax
    if (panel_plugin_find_by_path (target) != NULL)
        path = target;
    else
    {
        vfs_path_t *vpath;

        vpath = vfs_path_from_str_flags (target, VPF_USE_DEPRECATED_PARSER);
        path = g_strdup (vfs_path_as_str (vpath));
        vfs_path_free (vpath, TRUE);
        g_free (target);
    }

    if (to_other)
    {
        if (get_other_type () != view_listing)
            create_panel (get_other_index (), view_listing);
        panel_navigate_to_path (other_panel, path, TRUE, TRUE);
    }
    else if (get_current_type () == view_tree)
    {
        vfs_path_t *vpath;

        vpath = vfs_path_from_str (path);
        tree_chdir (the_tree, vpath);
        vfs_path_free (vpath, TRUE);
    }
    else
        cd_to (path);  // knows plugin addresses too

    g_free (path);
}

/* --------------------------------------------------------------------------------------------- */

void
compare_dirs_cmd (void)
{
    int choice;
    enum CompareMode thorough_flag;

    choice = query_dialog (_ ("Compare directories"), _ ("Select compare method:"), D_NORMAL, 4,
                           _ ("&Quick"), _ ("&Size only"), _ ("&Thorough"), _ ("&Cancel"));

    if (choice < 0 || choice > 2)
        return;

    thorough_flag = choice;

    if (get_current_type () == view_listing && get_other_type () == view_listing)
    {
        compare_dir (current_panel, other_panel, thorough_flag);
        compare_dir (other_panel, current_panel, thorough_flag);
    }
    else
        message (D_ERROR, MSG_ERROR,
                 _ ("Both panels should be in the listing mode\nto use this command"));
}

/* --------------------------------------------------------------------------------------------- */

#ifdef USE_DIFF_VIEW
void
diff_view_cmd (void)
{
    // both panels must be in the list mode
    if (get_current_type () == view_listing && get_other_type () == view_listing)
    {
        if (get_current_index () == 0)
            dview_diff_cmd (current_panel, other_panel);
        else
            dview_diff_cmd (other_panel, current_panel);

        if (mc_global.mc_run_mode == MC_RUN_FULL)
            update_panels (UP_OPTIMIZE, UP_KEEPSEL);

        dialog_switch_process_pending ();
    }
}
#endif

/* --------------------------------------------------------------------------------------------- */

void
swap_cmd (void)
{
    swap_panels ();
    tty_touch_screen ();
    repaint_screen ();
}

/* --------------------------------------------------------------------------------------------- */

void
link_cmd (link_type_t link_type)
{
    const file_entry_t *fe;

    fe = panel_current_entry (current_panel);
    if (fe != NULL)
        do_link (link_type, fe->fname->str);
}

/* --------------------------------------------------------------------------------------------- */

void
edit_symlink_cmd (void)
{
    const file_entry_t *fe;
    const char *p;

    fe = panel_current_entry (current_panel);
    if (fe == NULL)
        return;

    p = fe->fname->str;

    if (!S_ISLNK (fe->st.st_mode))
        message (D_ERROR, MSG_ERROR, _ ("'%s' is not a symbolic link"), p);
    else
    {
        char buffer[MC_MAXPATHLEN];
        int i;

        i = readlink (p, buffer, sizeof (buffer) - 1);
        if (i > 0)
        {
            char *q, *dest;

            buffer[i] = '\0';

            q = g_strdup_printf (_ ("Symlink '%s\' points to:"), str_trunc (p, 32));
            dest = input_expand_dialog (_ ("Edit symlink"), q, MC_HISTORY_FM_EDIT_LINK, buffer,
                                        INPUT_COMPLETE_FILENAMES);
            g_free (q);

            if (dest != NULL && *dest != '\0' && strcmp (buffer, dest) != 0)
            {
                vfs_path_t *p_vpath;

                p_vpath = vfs_path_from_str (p);

                save_cwds_stat ();

                if (mc_unlink (p_vpath) == -1)
                    file_error_message (_ ("Edit symlink, unable to remove\n%s"), p);
                else
                {
                    vfs_path_t *dest_vpath;

                    dest_vpath = vfs_path_from_str_flags (dest, VPF_NO_CANON);
                    if (mc_symlink (dest_vpath, p_vpath) == -1)
                        file_error_message (_ ("Cannot edit symlink\n%s"),
                                            vfs_path_as_str (dest_vpath));
                    vfs_path_free (dest_vpath, TRUE);
                }

                vfs_path_free (p_vpath, TRUE);

                update_panels (UP_OPTIMIZE, UP_KEEPSEL);
                repaint_screen ();
            }

            g_free (dest);
        }
    }
}

/* --------------------------------------------------------------------------------------------- */

void
help_cmd (void)
{
    ev_help_t event_data = { NULL, NULL, NULL };

    if (current_panel->quick_search.active)
        event_data.node = "[Quick search]";
    else
        event_data.node = "[main]";

    mc_event_raise (MCEVENT_GROUP_CORE, "help", &event_data);
}

/* --------------------------------------------------------------------------------------------- */

/* --------------------------------------------------------------------------------------------- */

/* --------------------------------------------------------------------------------------------- */

void
quick_cd_cmd (WPanel *panel)
{
    char *p;

    p = cd_box (panel);
    if (p != NULL && *p != '\0')
        cd_to (p);
    g_free (p);
}

/* --------------------------------------------------------------------------------------------- */
/*!
   \brief calculate dirs sizes

   calculate dirs sizes and resort panel:
   dirs_selected = show size for selected dirs,
   otherwise = show size for dir under cursor:
   dir under cursor ".." = show size for all dirs,
   otherwise = show size for dir under cursor
 */

void
smart_dirsize_cmd (WPanel *panel)
{
    const file_entry_t *entry;

    entry = panel_current_entry (panel);
    if ((entry != NULL && S_ISDIR (entry->st.st_mode) && DIR_IS_DOTDOT (entry->fname->str))
        || panel->dirs_marked)
        dirsizes_cmd (panel);
    else
        single_dirsize_cmd (panel);
}

/* --------------------------------------------------------------------------------------------- */

void
single_dirsize_cmd (WPanel *panel)
{
    file_entry_t *entry;

    entry = panel_current_entry (panel);

    if (entry != NULL && S_ISDIR (entry->st.st_mode) && !DIR_IS_DOTDOT (entry->fname->str))
    {
        size_t dir_count = 0;
        size_t count = 0;
        uintmax_t total = 0;
        dirsize_status_msg_t dsm;
        vfs_path_t *p;

        p = vfs_path_from_str (entry->fname->str);

        memset (&dsm, 0, sizeof (dsm));
        status_msg_init (STATUS_MSG (&dsm), _ ("Directory scanning"), 0, dirsize_status_init_cb,
                         dirsize_status_update_cb, dirsize_status_deinit_cb);

        if (compute_dir_size (p, &dsm, &dir_count, &count, &total, FALSE) == FILE_CONT)
        {
            entry->st.st_size = (off_t) total;
            entry->f.dir_size_computed = 1;
        }

        vfs_path_free (p, TRUE);

        status_msg_deinit (STATUS_MSG (&dsm));
    }

    if (panels_options.mark_moves_down)
        send_message (panel, NULL, MSG_ACTION, CK_Down, NULL);

    recalculate_panel_summary (panel);

    if (panel->sort_field->sort_routine == (GCompareFunc) sort_size)
        panel_re_sort (panel);

    panel->dirty = TRUE;
}

/* --------------------------------------------------------------------------------------------- */

void
dirsizes_cmd (WPanel *panel)
{
    int i;
    dirsize_status_msg_t dsm;

    memset (&dsm, 0, sizeof (dsm));
    status_msg_init (STATUS_MSG (&dsm), _ ("Directory scanning"), 0, dirsize_status_init_cb,
                     dirsize_status_update_cb, dirsize_status_deinit_cb);

    for (i = 0; i < panel->dir.len; i++)
        if (S_ISDIR (panel->dir.list[i].st.st_mode)
            && ((panel->dirs_marked != 0 && panel->dir.list[i].f.marked != 0)
                || panel->dirs_marked == 0)
            && !DIR_IS_DOTDOT (panel->dir.list[i].fname->str))
        {
            vfs_path_t *p;
            size_t dir_count = 0;
            size_t count = 0;
            uintmax_t total = 0;
            gboolean ok;

            p = vfs_path_from_str (panel->dir.list[i].fname->str);
            ok = compute_dir_size (p, &dsm, &dir_count, &count, &total, FALSE) != FILE_CONT;
            vfs_path_free (p, TRUE);
            if (ok)
                break;

            panel->dir.list[i].st.st_size = (off_t) total;
            panel->dir.list[i].f.dir_size_computed = 1;
        }

    status_msg_deinit (STATUS_MSG (&dsm));

    recalculate_panel_summary (panel);

    if (panel->sort_field->sort_routine == (GCompareFunc) sort_size)
        panel_re_sort (panel);

    panel->dirty = TRUE;
}

/* --------------------------------------------------------------------------------------------- */

void
save_setup_cmd (void)
{
    vfs_path_t *vpath;
    const char *path;

    vpath = vfs_path_from_str_flags (mc_config_get_path (), VPF_STRIP_HOME);
    path = vfs_path_as_str (vpath);

    if (save_setup (TRUE, TRUE))
        message (D_NORMAL, _ ("Setup"), _ ("Setup saved to %s"), path);
    else
        message (D_ERROR, _ ("Setup"), _ ("Unable to save setup to %s"), path);

    vfs_path_free (vpath, TRUE);
}

/* --------------------------------------------------------------------------------------------- */

void
info_cmd_no_menu (void)
{
    if (get_panel_type (0) == view_info)
        create_panel (0, view_listing);
    else if (get_panel_type (1) == view_info)
        create_panel (1, view_listing);
    else
        create_panel (current_panel == left_panel ? 1 : 0, view_info);
}

/* --------------------------------------------------------------------------------------------- */

void
quick_cmd_no_menu (void)
{
    if (get_panel_type (0) == view_quick)
        create_panel (0, view_listing);
    else if (get_panel_type (1) == view_quick)
        create_panel (1, view_listing);
    else
        create_panel (current_panel == left_panel ? 1 : 0, view_quick);
}

/* --------------------------------------------------------------------------------------------- */

void
listing_cmd (void)
{
    WPanel *p;

    switch_to_listing (MENU_PANEL_IDX);

    p = PANEL (get_panel_widget (MENU_PANEL_IDX));

    p->is_panelized = FALSE;
    panel_set_filter (p, NULL);  // including panel reload
}

/* --------------------------------------------------------------------------------------------- */

void
setup_listing_format_cmd (void)
{
    int list_format;
    gboolean use_msformat;
    int brief_cols;
    char *user, *status;
    WPanel *p = NULL;

    if (SELECTED_IS_PANEL)
        p = MENU_PANEL_IDX == 0 ? left_panel : right_panel;

    list_format = panel_listing_box (p, MENU_PANEL_IDX, &user, &status, &use_msformat, &brief_cols);
    if (list_format != -1)
    {
        switch_to_listing (MENU_PANEL_IDX);
        p = MENU_PANEL_IDX == 0 ? left_panel : right_panel;
        configure_panel_listing (p, list_format, brief_cols, use_msformat, &user, &status);
        g_free (user);
        g_free (status);
    }
}

/* --------------------------------------------------------------------------------------------- */

void
panel_tree_cmd (void)
{
    create_panel (MENU_PANEL_IDX, view_tree);
}

/* --------------------------------------------------------------------------------------------- */

void
info_cmd (void)
{
    create_panel (MENU_PANEL_IDX, view_info);
}

/* --------------------------------------------------------------------------------------------- */

void
quick_view_cmd (void)
{
    if (PANEL (get_panel_widget (MENU_PANEL_IDX)) == current_panel)
        (void) change_panel ();
    create_panel (MENU_PANEL_IDX, view_quick);
}

/* --------------------------------------------------------------------------------------------- */

void
encoding_cmd (void)
{
    if (SELECTED_IS_PANEL)
        panel_change_encoding (MENU_PANEL);
}

/* --------------------------------------------------------------------------------------------- */
