/*
   Handle command line arguments.

   Copyright (C) 2009-2025
   Free Software Foundation, Inc.

   Written by:
   Slava Zanko <slavazanko@gmail.com>, 2009.
   Andrew Borodin <aborodin@vmail.ru>, 2011, 2012.
   Ilia Maslakov <il.smind@gmail.com>, 2026.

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

#include <config.h>
#include <stdlib.h>
#include <stdio.h>

#include "lib/global.h"
#include "lib/tty/tty.h"
#include "lib/strutil.h"
#include "lib/vfs/vfs.h"
#include "lib/util.h"  // x_basename()

#include "src/textconf.h"

#ifdef USE_INTERNAL_EDIT
#include "editor/edit.h"  // edit_arg_t
#endif

#include "src/args.h"

/*** external variables **************************************************************************/

/*** global variables ****************************************************************************/

/* If true, assume we are running on an xterm terminal */
gboolean mc_args__force_xterm = FALSE;

gboolean mc_args__nomouse = FALSE;

/* Force colors, only used by Slang */
gboolean mc_args__force_colors = FALSE;

/* Don't load keymap from file and use default one */
gboolean mc_args__nokeymap = FALSE;

gboolean mc_args__mctree = FALSE;
gboolean mc_args__mcstruct = FALSE;

gboolean mc_args__no_lua = FALSE;

char *mc_args__last_wd_file = NULL;

/* when enabled NETCODE, use following file as logfile */
char *mc_args__netfs_logfile = NULL;

/* keymap file */
char *mc_args__keymap_file = NULL;

void *mc_run_param0 = NULL;
char *mc_run_param1 = NULL;
char *mc_run_param2 = NULL;

char *mc_args__merge_output = NULL;
char *mc_args__browse = NULL;
char *mc_args__merge_base = NULL;

/*** file scope macro definitions ****************************************************************/

/*** file scope type declarations ****************************************************************/

/* A name the program can be called by, and what that name selects */
typedef struct
{
    const char *name;
    mc_run_mode_t mode;
    gboolean *flag;
} mc_run_name_t;

/*** forward declarations (file scope functions) *************************************************/

static gboolean parse_mc_e_argument (const gchar *option_name, const gchar *value, gpointer data,
                                     GError **mcerror);
static gboolean parse_mc_v_argument (const gchar *option_name, const gchar *value, gpointer data,
                                     GError **mcerror);

/*** file scope variables ************************************************************************/

/* The names the program is installed under, as symbolic links to the one binary */
static const mc_run_name_t mc_run_names[] = {
    { "mcommander", MC_RUN_FULL, NULL },
    { "mc6", MC_RUN_FULL, NULL },
    { "mview", MC_RUN_VIEWER, NULL },
    { "view", MC_RUN_VIEWER, NULL },
#ifdef USE_INTERNAL_EDIT
    { "mcedit6", MC_RUN_EDITOR, NULL },
    { "vi", MC_RUN_EDITOR, NULL },
#endif
#ifdef USE_DIFF_VIEW
    { "mcdiff6", MC_RUN_DIFFVIEWER, NULL },
    // the name before 6.1.1; a link left by an older install still opens the diff viewer
    { "mdiff", MC_RUN_DIFFVIEWER, NULL },
    { "diff", MC_RUN_DIFFVIEWER, NULL },
#endif
    { "mctree", MC_RUN_FULL, &mc_args__mctree },
    { "mcstruct", MC_RUN_FULL, &mc_args__mcstruct },
};

/* If true, show version info and exit */
static gboolean mc_args__show_version = FALSE;

static GOptionContext *context;

static gboolean mc_args__show_datadirs = FALSE;
static gboolean mc_args__show_datadirs_extended = FALSE;
#ifdef ENABLE_CONFIGURE_ARGS
static gboolean mc_args__show_configure_opts = FALSE;
#endif

static GOptionGroup *main_group;

static const GOptionEntry argument_main_table[] = {
    // generic options
    {
        "version",
        'V',
        G_OPTION_FLAG_IN_MAIN,
        G_OPTION_ARG_NONE,
        &mc_args__show_version,
        N_ ("Displays the current version"),
        NULL,
    },

    // options for wrappers
    {
        "datadir",
        'f',
        G_OPTION_FLAG_IN_MAIN,
        G_OPTION_ARG_NONE,
        &mc_args__show_datadirs,
        N_ ("Print data directory"),
        NULL,
    },

    // show extended information about used data directories
    {
        "datadir-info",
        'F',
        G_OPTION_FLAG_IN_MAIN,
        G_OPTION_ARG_NONE,
        &mc_args__show_datadirs_extended,
        N_ ("Print extended info about used data directories"),
        NULL,
    },

#ifdef ENABLE_CONFIGURE_ARGS
    // show configure options
    {
        "configure-options",
        '\0',
        G_OPTION_FLAG_IN_MAIN,
        G_OPTION_ARG_NONE,
        &mc_args__show_configure_opts,
        N_ ("Print configure options"),
        NULL,
    },
#endif

    {
        "printwd",
        'P',
        G_OPTION_FLAG_IN_MAIN,
        G_OPTION_ARG_STRING,
        &mc_args__last_wd_file,
        N_ ("Print last working directory to specified file"),
        N_ ("<file>"),
    },

    {
        "no-lua",
        '\0',
        G_OPTION_FLAG_IN_MAIN,
        G_OPTION_ARG_NONE,
        &mc_args__no_lua,
        N_ ("Disables Lua support"),
        NULL,
    },

    // debug options

    {
        // handle arguments manually
        "view",
        'v',
        G_OPTION_FLAG_IN_MAIN | G_OPTION_FLAG_NO_ARG,
        G_OPTION_ARG_CALLBACK,
        (gpointer) parse_mc_v_argument,
        N_ ("Launches the file viewer on a file"),
        N_ ("<file>"),
    },

    {
        // handle arguments manually
        "edit",
        'e',
        G_OPTION_FLAG_IN_MAIN | G_OPTION_FLAG_NO_ARG,
        G_OPTION_ARG_CALLBACK,
        (gpointer) parse_mc_e_argument,
        N_ ("Edit files"),
        N_ ("<file> ..."),
    },

    {
        "browse",
        '\0',
        G_OPTION_FLAG_IN_MAIN,
        G_OPTION_ARG_FILENAME,
        &mc_args__browse,
        N_ ("Browse an archive in one panel, read only"),
        N_ ("<archive>"),
    },

#ifdef USE_DIFF_VIEW
    {
        "output",
        'o',
        G_OPTION_FLAG_IN_MAIN,
        G_OPTION_ARG_FILENAME,
        &mc_args__merge_output,
        N_ ("Diff viewer: save the merge of three files into this file"),
        N_ ("<file>"),
    },
    {
        "base",
        'B',
        G_OPTION_FLAG_IN_MAIN,
        G_OPTION_ARG_FILENAME,
        &mc_args__merge_base,
        N_ ("Diff viewer: merge the two files against this common base"),
        N_ ("<file>"),
    },
#endif

    G_OPTION_ENTRY_NULL,
};

static GOptionGroup *terminal_group;
#define ARGS_TERM_OPTIONS 0
static const GOptionEntry argument_terminal_table[] = {
    // terminal options
    {
        "xterm",
        'x',
        ARGS_TERM_OPTIONS,
        G_OPTION_ARG_NONE,
        &mc_args__force_xterm,
        N_ ("Forces xterm features"),
        NULL,
    },

    {
        "no-x11",
        'X',
        ARGS_TERM_OPTIONS,
        G_OPTION_ARG_NONE,
        &mc_global.tty.disable_x11,
        N_ ("Disable X11 support"),
        NULL,
    },

    {
        "oldmouse",
        'g',
        ARGS_TERM_OPTIONS,
        G_OPTION_ARG_NONE,
        &mc_global.tty.old_mouse,
        N_ ("Tries to use an old highlight mouse tracking"),
        NULL,
    },

    {
        "nomouse",
        'd',
        ARGS_TERM_OPTIONS,
        G_OPTION_ARG_NONE,
        &mc_args__nomouse,
        N_ ("Disable mouse support in text version"),
        NULL,
    },

#ifdef HAVE_SLANG
    { "termcap", 't', ARGS_TERM_OPTIONS, G_OPTION_ARG_NONE, &SLtt_Try_Termcap,
      N_ ("Tries to use termcap instead of terminfo"), NULL },
#endif

    {
        "slow",
        's',
        ARGS_TERM_OPTIONS,
        G_OPTION_ARG_NONE,
        &mc_global.tty.slow_terminal,
        N_ ("To run on slow terminals"),
        NULL,
    },

    {
        "stickchars",
        'a',
        ARGS_TERM_OPTIONS,
        G_OPTION_ARG_NONE,
        &mc_global.tty.ugly_line_drawing,
        N_ ("Use stickchars to draw"),
        NULL,
    },

    {
        "keymap",
        'K',
        ARGS_TERM_OPTIONS,
        G_OPTION_ARG_STRING,
        &mc_args__keymap_file,
        N_ ("Load definitions of key bindings from specified file"),
        N_ ("<file>"),
    },

    {
        "nokeymap",
        '\0',
        ARGS_TERM_OPTIONS,
        G_OPTION_ARG_NONE,
        &mc_args__nokeymap,
        N_ ("Don't load definitions of key bindings from file, use defaults"),
        NULL,
    },

    G_OPTION_ENTRY_NULL,
};

#undef ARGS_TERM_OPTIONS

static GOptionGroup *color_group;
#define ARGS_COLOR_OPTIONS 0
/* #define ARGS_COLOR_OPTIONS G_OPTION_FLAG_IN_MAIN */
static const GOptionEntry argument_color_table[] = {
    // color options
    {
        "nocolor",
        'b',
        ARGS_COLOR_OPTIONS,
        G_OPTION_ARG_NONE,
        &mc_global.tty.disable_colors,
        N_ ("Requests to run in black and white"),
        NULL,
    },

    {
        "color",
        'c',
        ARGS_COLOR_OPTIONS,
        G_OPTION_ARG_NONE,
        &mc_args__force_colors,
        N_ ("Request to run in color mode"),
        NULL,
    },

    {
        "skin",
        'S',
        ARGS_COLOR_OPTIONS,
        G_OPTION_ARG_STRING,
        &mc_global.tty.skin,
        N_ ("Show mc with specified skin"),
        N_ ("<string>"),
    },

    G_OPTION_ENTRY_NULL,
};

#undef ARGS_COLOR_OPTIONS

static gchar *mc_args__loc__colors_string = NULL;
static gchar *mc_args__loc__footer_string = NULL;
static gchar *mc_args__loc__header_string = NULL;
static gchar *mc_args__loc__usage_string = NULL;

/* --------------------------------------------------------------------------------------------- */
/*** file scope functions ************************************************************************/
/* --------------------------------------------------------------------------------------------- */

static void
mc_args_clean_temp_help_strings (void)
{
    MC_PTR_FREE (mc_args__loc__colors_string);
    MC_PTR_FREE (mc_args__loc__footer_string);
    MC_PTR_FREE (mc_args__loc__header_string);
    MC_PTR_FREE (mc_args__loc__usage_string);
}

/* --------------------------------------------------------------------------------------------- */

static gchar *
mc_args_add_usage_info (void)
{
    gchar *s;

    switch (mc_global.mc_run_mode)
    {
#ifdef USE_INTERNAL_EDIT
    case MC_RUN_EDITOR:
        s = g_strdup_printf ("%s\n", _ ("[+lineno] file1[:lineno] [file2[:lineno]...]"));
        break;
#endif
    case MC_RUN_VIEWER:
        s = g_strdup_printf ("%s\n", _ ("file"));
        break;
#ifdef USE_DIFF_VIEW
    case MC_RUN_DIFFVIEWER:
        s = g_strdup_printf ("%s\n%s\n%s\n", _ ("file1 file2"), _ ("local base remote [-o output]"),
                             _ ("local remote -B base [-o output]"));
        break;
#endif
    case MC_RUN_FULL:
    default:
        s = g_strdup_printf ("%s\n", _ ("[this_dir] [other_panel_dir]"));
    }

    mc_args__loc__usage_string = s;

    return mc_args__loc__usage_string;
}

/* --------------------------------------------------------------------------------------------- */

static void
mc_args_add_extended_info_to_help (void)
{
    mc_args__loc__footer_string =
        g_strdup_printf (_ ("\n"
                            "Please send any bug reports (including the output of '%s -V')\n"
                            "as tickets at %s\n"),
                         PACKAGE, PACKAGE_BUGREPORT);
    mc_args__loc__header_string = g_strdup_printf ("%s %s\n", PACKAGE_NAME, mc_global.mc_version);

    g_option_context_set_description (context, mc_args__loc__footer_string);
    g_option_context_set_summary (context, mc_args__loc__header_string);
}

/* --------------------------------------------------------------------------------------------- */

static GString *
mc_args__convert_help_to_syscharset (const gchar *charset, const gchar *error_message_str,
                                     const gchar *help_str)
{
    GString *buffer;
    GIConv conv;
    gchar *full_help_str;

    buffer = g_string_new ("");
    conv = g_iconv_open (charset, "UTF-8");
    full_help_str = g_strdup_printf ("%s\n\n%s\n", error_message_str, help_str);

    str_convert (conv, full_help_str, buffer);

    g_free (full_help_str);
    g_iconv_close (conv);

    return buffer;
}

/* --------------------------------------------------------------------------------------------- */

static gboolean
parse_mc_e_argument (const gchar *option_name, const gchar *value, gpointer data, GError **mcerror)
{
    (void) option_name;
    (void) value;
    (void) data;

    mc_return_val_if_error (mcerror, FALSE);

    mc_global.mc_run_mode = MC_RUN_EDITOR;

    return TRUE;
}

/* --------------------------------------------------------------------------------------------- */

static gboolean
parse_mc_v_argument (const gchar *option_name, const gchar *value, gpointer data, GError **mcerror)
{
    (void) option_name;
    (void) value;
    (void) data;

    mc_return_val_if_error (mcerror, FALSE);

    mc_global.mc_run_mode = MC_RUN_VIEWER;

    return TRUE;
}

/* --------------------------------------------------------------------------------------------- */

#ifdef USE_INTERNAL_EDIT
/**
 * Get list of filenames (and line numbers) from command line, when mc called as editor
 *
 * @param argc count of all arguments
 * @param argv array of strings, contains arguments
 * @return list of edit_arg_t objects
 */

static GList *
parse_mcedit_arguments (int argc, char **argv)
{
    GList *flist = NULL;
    int i;
    long first_line_number = -1;

    for (i = 0; i < argc; i++)
    {
        char *tmp;
        char *end, *p;
        edit_arg_t *arg;

        tmp = argv[i];

        /*
         * First, try to get line number as +lineno.
         */
        if (*tmp == '+')
        {
            long lineno;
            char *error;

            lineno = strtol (tmp + 1, &error, 10);

            if (*error == '\0')
            {
                // this is line number
                first_line_number = lineno;
                continue;
            }
            // this is file name
        }

        /*
         * Check for filename:lineno, followed by an optional colon.
         * This format is used by many programs (especially compilers)
         * in error messages and warnings. It is supported so that
         * users can quickly copy and paste file locations.
         */
        end = tmp + strlen (tmp);
        p = end;

        if (p > tmp && p[-1] == ':')
            p--;
        while (p > tmp && g_ascii_isdigit ((gchar) p[-1]))
            p--;

        if (tmp < p && p < end && p[-1] == ':')
        {
            char *fname;
            vfs_path_t *tmp_vpath, *fname_vpath;
            struct stat st;

            fname = g_strndup (tmp, p - 1 - tmp);
            tmp_vpath = vfs_path_from_str (tmp);
            fname_vpath = vfs_path_from_str (fname);

            /*
             * Check that the file before the colon actually exists.
             * If it doesn't exist, create new file.
             */
            if (mc_stat (tmp_vpath, &st) == -1 && mc_stat (fname_vpath, &st) != -1)
            {
                arg = edit_arg_vpath_new (fname_vpath, atoi (p));
                vfs_path_free (tmp_vpath, TRUE);
            }
            else
            {
                arg = edit_arg_vpath_new (tmp_vpath, 0);
                vfs_path_free (fname_vpath, TRUE);
            }

            g_free (fname);
        }
        else
            arg = edit_arg_new (tmp, 0);

        flist = g_list_prepend (flist, arg);
    }

    if (flist == NULL)
        flist = g_list_prepend (flist, edit_arg_new (NULL, 0));
    else if (first_line_number != -1)
    {
        // overwrite line number for first file
        GList *l;

        l = g_list_last (flist);
        ((edit_arg_t *) l->data)->line_number = first_line_number;
    }

    return flist;
}
#endif

/* --browse ARCHIVE: the archive path made absolute, the run mode is the file manager */
static gboolean
mc_setup_browse (GError **mcerror)
{
    char *path;

    if (mc_global.mc_run_mode != MC_RUN_FULL)
    {
        mc_propagate_error (mcerror, 0, "%s\n", _ ("--browse works only in the file manager."));
        return FALSE;
    }

    if (g_path_is_absolute (mc_args__browse))
        path = g_strdup (mc_args__browse);
    else
    {
        char *cwd = g_get_current_dir ();

        path = g_build_filename (cwd, mc_args__browse, (char *) NULL);
        g_free (cwd);
    }

    if (!g_file_test (path, G_FILE_TEST_IS_REGULAR))
    {
        mc_propagate_error (mcerror, 0, _ ("Cannot open the archive %s: no such file\n"), path);
        g_free (path);
        return FALSE;
    }

    g_free (mc_args__browse);
    mc_args__browse = path;
    MC_PTR_FREE (mc_args__last_wd_file);
    return TRUE;
}

/* --------------------------------------------------------------------------------------------- */

/* --------------------------------------------------------------------------------------------- */
/*** public functions ****************************************************************************/
/* --------------------------------------------------------------------------------------------- */

void
mc_setup_run_mode (char **argv)
{
    const char *base;

    base = x_basename (argv[0]);

    for (size_t i = 0; i < G_N_ELEMENTS (mc_run_names); i++)
        if (strcmp (base, mc_run_names[i].name) == 0)
        {
            mc_global.mc_run_mode = mc_run_names[i].mode;

            if (mc_run_names[i].flag != NULL)
                *mc_run_names[i].flag = TRUE;

            break;
        }
}

/* --------------------------------------------------------------------------------------------- */

gboolean
mc_args_parse (int *argc, char ***argv, const char *translation_domain, GError **mcerror)
{
    const gchar *_system_codepage;
    gboolean ok = TRUE;

    mc_return_val_if_error (mcerror, FALSE);

    _system_codepage = str_detect_termencoding ();

#ifdef ENABLE_NLS
    if (!str_isutf8 (_system_codepage))
        bind_textdomain_codeset ("mc", "UTF-8");
#endif

    context = g_option_context_new (mc_args_add_usage_info ());

    g_option_context_set_ignore_unknown_options (context, FALSE);

    mc_args_add_extended_info_to_help ();

    main_group = g_option_group_new ("main", _ ("Main options"), _ ("Main options"), NULL, NULL);

    g_option_group_add_entries (main_group, argument_main_table);
    g_option_context_set_main_group (context, main_group);
    g_option_group_set_translation_domain (main_group, translation_domain);

    terminal_group =
        g_option_group_new ("terminal", _ ("Terminal options"), _ ("Terminal options"), NULL, NULL);

    g_option_group_add_entries (terminal_group, argument_terminal_table);
    g_option_context_add_group (context, terminal_group);
    g_option_group_set_translation_domain (terminal_group, translation_domain);

    color_group =
        g_option_group_new ("color", _ ("Color options"), _ ("Color options"), NULL, NULL);

    g_option_group_add_entries (color_group, argument_color_table);
    g_option_context_add_group (context, color_group);
    g_option_group_set_translation_domain (color_group, translation_domain);

    if (!g_option_context_parse (context, argc, argv, mcerror))
    {
        if (*mcerror == NULL)
            mc_propagate_error (mcerror, 0, "%s\n", _ ("Arguments parse error!"));
        else
        {
            gchar *help_str;

            help_str = g_option_context_get_help (context, TRUE, NULL);

            if (str_isutf8 (_system_codepage))
                mc_replace_error (mcerror, (*mcerror)->code, "%s\n\n%s\n", (*mcerror)->message,
                                  help_str);
            else
            {
                GString *full_help_str;

                full_help_str = mc_args__convert_help_to_syscharset (_system_codepage,
                                                                     (*mcerror)->message, help_str);
                mc_replace_error (mcerror, (*mcerror)->code, "%s", full_help_str->str);
                g_string_free (full_help_str, TRUE);
            }
            g_free (help_str);
        }

        ok = FALSE;
    }

    g_option_context_free (context);
    mc_args_clean_temp_help_strings ();

#ifdef ENABLE_NLS
    if (!str_isutf8 (_system_codepage))
        bind_textdomain_codeset ("mc", _system_codepage);
#endif

    return ok;
}

/* --------------------------------------------------------------------------------------------- */

gboolean
mc_args_show_info (void)
{
    if (mc_args__show_version)
    {
        show_version ();
        return FALSE;
    }

    if (mc_args__show_datadirs)
    {
        printf ("%s (%s)\n", mc_global.sysconfig_dir, mc_global.share_data_dir);
        return FALSE;
    }

    if (mc_args__show_datadirs_extended)
    {
        show_datadirs_extended ();
        return FALSE;
    }

#ifdef ENABLE_CONFIGURE_ARGS
    if (mc_args__show_configure_opts)
    {
        show_configure_options ();
        return FALSE;
    }
#endif

    return TRUE;
}

/* --------------------------------------------------------------------------------------------- */

gboolean
mc_setup_by_args (int argc, char **argv, GError **mcerror)
{
    char *tmp;

    mc_return_val_if_error (mcerror, FALSE);

    if (mc_args__force_colors)
        mc_global.tty.disable_colors = FALSE;

    tmp = (argc > 0) ? argv[1] : NULL;

    if (mc_args__mcstruct)
    {
        // mcstruct FILE [DEF.STL]: the struct look plugin screen
        if (tmp == NULL)
        {
            mc_propagate_error (mcerror, 0, "%s\n", _ ("No arguments given to mcstruct."));
            return FALSE;
        }

        mc_global.mc_run_mode = MC_RUN_VIEWER;
        mc_run_param0 = g_strdup (tmp);
        if (argc > 2)
        {
            /* a def-file path is resolved here, the plugin does not know the working directory */
            if (strchr (argv[2], PATH_SEP) != NULL && !g_path_is_absolute (argv[2]))
            {
                char *cwd = g_get_current_dir ();

                mc_run_param1 = g_build_filename (cwd, argv[2], (char *) NULL);
                g_free (cwd);
            }
            else
                mc_run_param1 = g_strdup (argv[2]);
        }
        return TRUE;
    }

    if (mc_args__mctree)
    {
        // mctree FILE: viewer in structured (tree) mode
        if (tmp == NULL)
        {
            mc_propagate_error (mcerror, 0, "%s\n", _ ("No arguments given to mctree."));
            return FALSE;
        }

        mc_global.mc_run_mode = MC_RUN_VIEWER;
        mc_run_param0 = g_strdup (tmp);
        return TRUE;
    }

    if (mc_args__browse != NULL)
        return mc_setup_browse (mcerror);

    switch (mc_global.mc_run_mode)
    {
    case MC_RUN_EDITOR:
#ifdef USE_INTERNAL_EDIT
        mc_run_param0 = parse_mcedit_arguments (argc - 1, &argv[1]);
        break;
#else
        mc_propagate_error (mcerror, 0, "%s\n", _ ("MC is built without builtin editor."));
        return FALSE;
#endif

    case MC_RUN_VIEWER:
        if (tmp == NULL)
        {
            mc_propagate_error (mcerror, 0, "%s\n", _ ("No arguments given to the viewer."));
            return FALSE;
        }

        mc_run_param0 = g_strdup (tmp);
        break;

#ifdef USE_DIFF_VIEW
    case MC_RUN_DIFFVIEWER:
        if (argc < 3)
        {
            mc_propagate_error (mcerror, 0, "%s\n",
                                _ ("Two files are required to invoke the diffviewer."));
            return FALSE;
        }
        if (mc_args__merge_base != NULL)
        {
            if (argc != 3)
            {
                mc_propagate_error (mcerror, 0, "%s\n",
                                    _ ("The -B option needs two files: local remote."));
                return FALSE;
            }
            mc_run_param0 = g_strdup (tmp);
            mc_run_param1 = g_strdup (mc_args__merge_base);
            mc_run_param2 = g_strdup (argv[2]);
            break;
        }
        if (argc > 3)
            mc_run_param2 = g_strdup (argv[3]);
        else if (mc_args__merge_output != NULL)
        {
            mc_propagate_error (mcerror, 0, "%s\n",
                                _ ("The -o option needs three files: local base remote."));
            return FALSE;
        }
        MC_FALLTHROUGH;
#endif

    case MC_RUN_FULL:
    default:
        /* set the current dir and the other dir for filemanager,
           or two files for diff viewer */
        if (tmp != NULL)
        {
            mc_run_param0 = g_strdup (tmp);
            tmp = (argc > 1) ? argv[2] : NULL;
            if (tmp != NULL)
                mc_run_param1 = g_strdup (tmp);
        }
        break;
    }

    return TRUE;
}

/* --------------------------------------------------------------------------------------------- */
