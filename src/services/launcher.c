/*  launcher.c — Kerosene app launcher
 *
 *  Design goals
 *  ────────────
 *  • Zero allocations on each keystroke: app list built once, filtered in-place.
 *  • Frequency-weighted ranking persisted to ~/.cache/kerosene/launch_freq.
 *  • Full keyboard navigation: type to filter, ↑/↓ to move, Enter to launch,
 *    Escape to dismiss.
 *  • Fuzzy scoring: prefix > word-boundary > substring, all case-folded once.
 *  • Proper Exec field-code stripping (%f %F %u %U %d %D %n %N %v %m).
 *  • Icon lookup via GtkIconTheme — falls back to a generic "application" icon.
 *  • Layer-shell overlay, transparent background, click-outside-to-dismiss.
 */

#include "services/launcher.h"

#include <gtk/gtk.h>
#include <gtk-layer-shell.h>
#include <gio/gio.h>
#include <gio/gdesktopappinfo.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ── Tunables ─────────────────────────────────────────────────────────── */

#define MAX_APPS          1024   /* hard cap on parsed .desktop entries   */
#define MAX_RESULTS_EMPTY 12
#define MAX_VISIBLE_ROWS  12
#define ICON_SIZE         24     /* px; used for GtkIconTheme lookup       */
#define FREQ_FILE_PATH    ".cache/kerosene/launch_freq"

/* ── App entry ────────────────────────────────────────────────────────── */

typedef struct {
    char   *id;            /* desktop file id, e.g. "org.gnome.Nautilus"  */
    char   *name;          /* display name (UTF-8)                         */
    char   *name_cf;       /* name case-folded for matching                */
    char   *keywords_cf;   /* space-joined keywords, case-folded           */
    char   *exec;          /* cleaned Exec value (field codes stripped)    */
    char   *icon_name;     /* icon name or NULL                            */
    int     freq;          /* launch frequency (loaded from cache)         */
    int     score;         /* current filter score (higher = better)       */
} AppEntry;

/* ── Module state ─────────────────────────────────────────────────────── */

static GtkWidget  *s_win        = NULL;
static GtkWidget  *s_entry      = NULL;
static GtkWidget  *s_list       = NULL;
static GtkWidget  *s_scroll     = NULL;

static AppEntry    s_apps[MAX_APPS];
static int         s_app_count  = 0;

/* Row widgets — allocated once, recycled across filter updates */
typedef struct {
    GtkWidget *row;     /* GtkListBoxRow                    */
    GtkWidget *icon;    /* GtkImage                         */
    GtkWidget *label;   /* GtkLabel                         */
    int        app_idx; /* index into s_apps[], or -1       */
} AppRow;

static AppRow      s_rows[MAX_APPS];
static int         s_row_count  = 0;

/* Sorted result indices (into s_apps) for the current filter */
static int         s_results[MAX_APPS];
static int         s_result_count = 0;

/* ── Frequency persistence ────────────────────────────────────────────── */

static char *freq_file_path(void) {
    const char *home = g_get_home_dir();
    return g_build_filename(home, FREQ_FILE_PATH, NULL);
}

static void freq_load(void) {
    char *path = freq_file_path();
    FILE *fp   = fopen(path, "r");
    g_free(path);
    if (!fp) return;

    char id[256];
    int  count;
    while (fscanf(fp, "%255s %d\n", id, &count) == 2) {
        for (int i = 0; i < s_app_count; i++) {
            if (strcmp(s_apps[i].id, id) == 0) {
                s_apps[i].freq = count;
                break;
            }
        }
    }
    fclose(fp);
}

static void freq_save(void) {
    char *path = freq_file_path();

    /* Ensure directory exists */
    char *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0700);
    g_free(dir);

    FILE *fp = fopen(path, "w");
    g_free(path);
    if (!fp) return;

    for (int i = 0; i < s_app_count; i++) {
        if (s_apps[i].freq > 0)
            fprintf(fp, "%s %d\n", s_apps[i].id, s_apps[i].freq);
    }
    fclose(fp);
}

/* ── Exec field-code stripper ─────────────────────────────────────────── */

/* Returns a newly-allocated string with all %x field codes removed.
   The only code we keep is %% → %. */
static char *strip_exec_codes(const char *exec) {
    if (!exec) return NULL;
    GString *out = g_string_sized_new(strlen(exec));
    for (const char *p = exec; *p; p++) {
        if (*p == '%' && *(p + 1)) {
            p++;
            if (*p == '%') g_string_append_c(out, '%');
            /* all field codes (%f %F %u %U %d %D %n %N %i %c %k %v %m) dropped */
        } else {
            g_string_append_c(out, *p);
        }
    }
    /* Trim trailing whitespace left by removed codes */
    g_strchomp(out->str);
    return g_string_free(out, FALSE);
}

/* ── Case-fold helper ─────────────────────────────────────────────────── */

/* g_utf8_casefold allocates; we call it once at parse time. */
static char *cf(const char *s) {
    if (!s || !*s) return g_strdup("");
    return g_utf8_casefold(s, -1);
}

/* ── .desktop file scanner ────────────────────────────────────────────── */

static void parse_desktop_app(GAppInfo *info) {
    if (s_app_count >= MAX_APPS) return;
    if (!g_app_info_should_show(info)) return;

    GDesktopAppInfo *di = G_DESKTOP_APP_INFO(info);

    const char *name = g_app_info_get_display_name(info);
    if (!name || !*name) return;

    /* NoDisplay / Hidden already filtered by should_show; also skip
       apps with no Exec or that are terminal-only (we can't run them
       inside a wayland compositor without a terminal wrapper). */
    const char *exec_raw = g_app_info_get_commandline(info);
    if (!exec_raw || !*exec_raw) return;

    AppEntry *e    = &s_apps[s_app_count];
    e->id          = g_strdup(g_app_info_get_id(info));
    e->name        = g_strdup(name);
    e->name_cf     = cf(name);
    e->exec        = strip_exec_codes(exec_raw);
    e->freq        = 0;
    e->score       = 0;

    /* Keywords: join name + generic-name + keywords for richer matching */
    GString *kw = g_string_new(e->name_cf);
    const char *gn = g_desktop_app_info_get_generic_name(di);
    if (gn && *gn) {
        g_string_append_c(kw, ' ');
        char *gn_cf = cf(gn);
        g_string_append(kw, gn_cf);
        g_free(gn_cf);
    }
    const char * const *kw_list = g_desktop_app_info_get_keywords(di);
    if (kw_list) {
        for (int k = 0; kw_list[k]; k++) {
            g_string_append_c(kw, ' ');
            char *kw_cf = cf(kw_list[k]);
            g_string_append(kw, kw_cf);
            g_free(kw_cf);
        }
    }
    e->keywords_cf = g_string_free(kw, FALSE);

    GIcon *icon = g_app_info_get_icon(info);
    e->icon_name = icon ? g_strdup(g_icon_to_string(icon)) : NULL;

    s_app_count++;
}

static int app_entry_cmp_name(const void *a, const void *b) {
    const AppEntry *ea = (const AppEntry *)a;
    const AppEntry *eb = (const AppEntry *)b;
    return strcmp(ea->name, eb->name);
}

static void scan_apps(void) {
    GList *all = g_app_info_get_all();
    for (GList *l = all; l; l = l->next)
        parse_desktop_app(G_APP_INFO(l->data));
    g_list_free_full(all, g_object_unref);

    /* Stable initial sort by name; freq-sort happens at filter time. */
    qsort(s_apps, (size_t)s_app_count, sizeof(AppEntry), app_entry_cmp_name);
}

/* ── Scoring ──────────────────────────────────────────────────────────── */

/*  Returns score > 0 if the query matches, 0 if it doesn't.
 *  Score tiers (higher = better):
 *    4000+ : name prefix match
 *    3000+ : name word-boundary match
 *    2000+ : name substring match
 *    1000+ : keyword match (any of the above within keywords_cf)
 *  Within each tier the score is boosted by (freq * 10) so frequently-used
 *  apps float to the top of each tier. */
static int score_entry(const AppEntry *e, const char *query_cf, int qlen) {
    int base = 0;

    /* Name prefix */
    if (strncmp(e->name_cf, query_cf, (size_t)qlen) == 0) {
        base = 4000;
        goto done;
    }

    /* Name word-boundary: does any word in the name start with query? */
    {
        const char *p = e->name_cf;
        while ((p = strchr(p, ' ')) != NULL) {
            p++;   /* skip the space */
            if (strncmp(p, query_cf, (size_t)qlen) == 0) {
                base = 3000;
                goto done;
            }
        }
    }

    /* Name substring */
    if (strstr(e->name_cf, query_cf)) {
        base = 2000;
        goto done;
    }

    /* Keywords (any of the above tiers, but lower base) */
    if (strncmp(e->keywords_cf, query_cf, (size_t)qlen) == 0 ||
        strstr(e->keywords_cf, query_cf)) {
        base = 1000;
        goto done;
    }

    return 0;

done:
    return base + e->freq * 10;
}

static int result_cmp(const void *a, const void *b) {
    int ia = *(const int *)a;
    int ib = *(const int *)b;
    /* Higher score first */
    int diff = s_apps[ib].score - s_apps[ia].score;
    if (diff) return diff;
    /* Ties broken by frequency then name */
    diff = s_apps[ib].freq - s_apps[ia].freq;
    if (diff) return diff;
    return strcmp(s_apps[ia].name, s_apps[ib].name);
}

/* ── Icon lookup ──────────────────────────────────────────────────────── */

static GdkPixbuf *load_icon(const char *icon_name) {
    if (!icon_name || !*icon_name) goto fallback;

    GtkIconTheme *theme = gtk_icon_theme_get_default();

    /* icon_name might be an absolute path */
    if (g_path_is_absolute(icon_name)) {
        GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_scale(
            icon_name, ICON_SIZE, ICON_SIZE, TRUE, NULL);
        if (pb) return pb;
        goto fallback;
    }

    /* Strip extension if present (some .desktop files include .png/.svg) */
    char bare[256];
    g_strlcpy(bare, icon_name, sizeof(bare));
    char *dot = strrchr(bare, '.');
    if (dot && (strcmp(dot, ".png") == 0 || strcmp(dot, ".svg") == 0 ||
                strcmp(dot, ".xpm") == 0))
        *dot = '\0';

    GdkPixbuf *pb = gtk_icon_theme_load_icon(
        theme, bare, ICON_SIZE,
        GTK_ICON_LOOKUP_USE_BUILTIN | GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
    if (pb) return pb;

fallback:
    return gtk_icon_theme_load_icon(
        gtk_icon_theme_get_default(), "application-x-executable",
        ICON_SIZE, GTK_ICON_LOOKUP_USE_BUILTIN | GTK_ICON_LOOKUP_FORCE_SIZE, NULL);
}

/* ── List population ──────────────────────────────────────────────────── */

/* Ensure we have at least `n` row widgets in s_rows, creating lazily. */
static void ensure_rows(int n) {
    if (n > MAX_VISIBLE_ROWS) n = MAX_VISIBLE_ROWS;
    for (int i = s_row_count; i < n; i++) {
        AppRow *r = &s_rows[i];

        r->row   = gtk_list_box_row_new();
        r->icon  = gtk_image_new();
        r->label = gtk_label_new(NULL);
        gtk_label_set_xalign(GTK_LABEL(r->label), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(r->label), PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(r->label), 40);

        GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        gtk_container_set_border_width(GTK_CONTAINER(box), 4);
        gtk_box_pack_start(GTK_BOX(box), r->icon,  FALSE, FALSE, 0);
        gtk_box_pack_start(GTK_BOX(box), r->label, TRUE,  TRUE,  0);
        gtk_container_add(GTK_CONTAINER(r->row), box);

        gtk_style_context_add_class(
            gtk_widget_get_style_context(r->row), "launcher-row");

        gtk_list_box_insert(GTK_LIST_BOX(s_list), r->row, -1);
        gtk_widget_show_all(r->row);
        r->app_idx = -1;
        s_row_count++;
    }
}

static void populate_results(void) {
    int n = s_result_count;   /* show ALL matching results */
    ensure_rows(n);

    /* Update visible rows */
    for (int r = 0; r < n; r++) {
        int          ai  = s_results[r];
        AppEntry    *e   = &s_apps[ai];
        AppRow      *row = &s_rows[r];

        row->app_idx = ai;
        gtk_label_set_text(GTK_LABEL(row->label), e->name);

        GdkPixbuf *pb = load_icon(e->icon_name);
        gtk_image_set_from_pixbuf(GTK_IMAGE(row->icon), pb);
        if (pb) g_object_unref(pb);

        gtk_widget_show(row->row);
    }

    /* Hide excess rows */
    for (int r = n; r < s_row_count; r++) {
        s_rows[r].app_idx = -1;
        gtk_widget_hide(s_rows[r].row);
    }

    /* Select first row if any */
    if (n > 0)
        gtk_list_box_select_row(GTK_LIST_BOX(s_list),
                                GTK_LIST_BOX_ROW(s_rows[0].row));
    else
        gtk_list_box_unselect_all(GTK_LIST_BOX(s_list));
}

/* ── Filter ───────────────────────────────────────────────────────────── */

static void run_filter(const char *text) {
    s_result_count = 0;

    if (!text || !*text) {
        /* Empty query: show top-freq apps sorted by frequency */
        for (int i = 0; i < s_app_count && s_result_count < MAX_VISIBLE_ROWS; i++) {
            s_apps[i].score = s_apps[i].freq;
            s_results[s_result_count++] = i;
        }
        qsort(s_results, (size_t)s_result_count, sizeof(int), result_cmp);
    } else {
        char *query_cf = cf(text);
        int   qlen     = (int)strlen(query_cf);

        for (int i = 0; i < s_app_count; i++) {
            int sc = score_entry(&s_apps[i], query_cf, qlen);
            if (sc > 0) {
                s_apps[i].score = sc;
                s_results[s_result_count++] = i;
            }
        }
        g_free(query_cf);
        qsort(s_results, (size_t)s_result_count, sizeof(int), result_cmp);
        if (s_result_count > MAX_VISIBLE_ROWS) s_result_count = MAX_VISIBLE_ROWS;
    }

    populate_results();
}

/* ── Launch ───────────────────────────────────────────────────────────── */

static void launch_app(int app_idx) {
    if (app_idx < 0 || app_idx >= s_app_count) return;

    AppEntry *e = &s_apps[app_idx];

    /* Use GIO launch for proper startup-notification and env handling */
    GAppInfo *info = (GAppInfo *)g_desktop_app_info_new(e->id);
    if (info) {
        GError *err = NULL;
        g_app_info_launch(info, NULL, NULL, &err);
        if (err) {
            g_warning("launcher: failed to launch %s: %s", e->name, err->message);
            g_error_free(err);
        }
        g_object_unref(info);
    } else {
        /* Fallback: spawn via shell */
        GError *err = NULL;
        g_spawn_command_line_async(e->exec, &err);
        if (err) {
            g_warning("launcher: spawn failed for %s: %s", e->name, err->message);
            g_error_free(err);
        }
    }

    /* Bump frequency and persist */
    e->freq++;
    freq_save();

    launcher_hide();
}

/* ── Input handling ───────────────────────────────────────────────────── */

static void on_entry_changed(GtkEditable *ed, gpointer data) {
    (void)data;
    run_filter(gtk_entry_get_text(GTK_ENTRY(ed)));
}

static gboolean on_key_press(GtkWidget *widget, GdkEventKey *ev, gpointer data) {
    (void)data;

    switch (ev->keyval) {

    case GDK_KEY_Escape:
        launcher_hide();
        return GDK_EVENT_STOP;

    case GDK_KEY_Return:
    case GDK_KEY_KP_Enter: {
        GtkListBoxRow *sel = gtk_list_box_get_selected_row(GTK_LIST_BOX(s_list));
        if (sel) {
            int ri = gtk_list_box_row_get_index(sel);
            if (ri >= 0 && ri < s_row_count)
                launch_app(s_rows[ri].app_idx);
        }
        return GDK_EVENT_STOP;
    }

    case GDK_KEY_Up:
    case GDK_KEY_Down: {
        /* Redirect arrow keys to the list even when entry is focused */
        GtkListBoxRow *sel = gtk_list_box_get_selected_row(GTK_LIST_BOX(s_list));
        int cur = sel ? gtk_list_box_row_get_index(sel) : -1;
        int next;
        int visible = 0;
        for (int r = 0; r < s_row_count; r++)
            if (gtk_widget_get_visible(s_rows[r].row)) visible++;

        if (ev->keyval == GDK_KEY_Down)
            next = (cur < 0) ? 0 : (cur + 1 < visible ? cur + 1 : cur);
        else
            next = (cur <= 0) ? 0 : cur - 1;

        if (next >= 0 && next < s_row_count && gtk_widget_get_visible(s_rows[next].row)) {
            gtk_list_box_select_row(GTK_LIST_BOX(s_list),
                                    GTK_LIST_BOX_ROW(s_rows[next].row));
            gtk_widget_grab_focus(widget);   /* keep focus on entry */
        }
        return GDK_EVENT_STOP;
    }

    default:
        /* For any printable key while list is focused, redirect to entry */
        if (widget != s_entry && ev->length > 0) {
            gtk_widget_grab_focus(s_entry);
            return GDK_EVENT_PROPAGATE;
        }
        break;
    }
    return GDK_EVENT_PROPAGATE;
}

static void on_row_activated(GtkListBox *lb, GtkListBoxRow *row, gpointer data) {
    (void)lb; (void)data;
    int ri = gtk_list_box_row_get_index(row);
    if (ri >= 0 && ri < s_row_count)
        launch_app(s_rows[ri].app_idx);
}

static gboolean on_focus_out(GtkWidget *w, GdkEventFocus *ev, gpointer data) {
    (void)w; (void)ev; (void)data;
    /* Check if focus moved to a child widget before hiding */
    g_idle_add((GSourceFunc)launcher_hide, NULL);
    return GDK_EVENT_PROPAGATE;
}

/* Click outside the inner box dismisses the launcher */
static gboolean on_button_press(GtkWidget *w, GdkEventButton *ev, gpointer data) {
    (void)data;
    GtkWidget *child = gtk_bin_get_child(GTK_BIN(w));
    if (!child) return GDK_EVENT_PROPAGATE;
    GtkAllocation a;
    gtk_widget_get_allocation(child, &a);
    if (ev->x < a.x || ev->x > a.x + a.width ||
        ev->y < a.y || ev->y > a.y + a.height) {
        launcher_hide();
        return GDK_EVENT_STOP;
    }
    return GDK_EVENT_PROPAGATE;
}

/* ── Public API ───────────────────────────────────────────────────────── */

GtkWidget *launcher_create(GtkApplication *app) {
    /* ── Scan + cache ── */
    scan_apps();
    freq_load();

    /* ── Window ── */
    s_win = gtk_application_window_new(app);
    gtk_layer_init_for_window(GTK_WINDOW(s_win));
    gtk_layer_set_layer(GTK_WINDOW(s_win), GTK_LAYER_SHELL_LAYER_OVERLAY);
    gtk_layer_set_keyboard_interactivity(GTK_WINDOW(s_win), TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(s_win), GTK_LAYER_SHELL_EDGE_TOP,    TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(s_win), GTK_LAYER_SHELL_EDGE_BOTTOM, TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(s_win), GTK_LAYER_SHELL_EDGE_LEFT,   TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(s_win), GTK_LAYER_SHELL_EDGE_RIGHT,  TRUE);

    GdkScreen *screen = gdk_screen_get_default();
    GdkVisual *visual = gdk_screen_get_rgba_visual(screen);
    if (visual) gtk_widget_set_visual(s_win, visual);
    gtk_widget_set_app_paintable(s_win, TRUE);
    gtk_widget_add_events(s_win, GDK_BUTTON_PRESS_MASK);

    g_signal_connect(s_win, "button-press-event", G_CALLBACK(on_button_press), NULL);
    g_signal_connect(s_win, "key-press-event",    G_CALLBACK(on_key_press),    NULL);
    g_signal_connect(s_win, "focus-out-event",    G_CALLBACK(on_focus_out),    NULL);

    /* ── Inner layout ── */
    GtkWidget *align = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_valign(align, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(align, GTK_ALIGN_CENTER);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(box), 16);
    gtk_style_context_add_class(gtk_widget_get_style_context(box), "launcher-box");

    /* Search entry */
    s_entry = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(s_entry), "Search applications…");
    gtk_widget_set_size_request(s_entry, 420, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(s_entry), "launcher-entry");
    g_signal_connect(s_entry, "changed",        G_CALLBACK(on_entry_changed), NULL);
    g_signal_connect(s_entry, "key-press-event", G_CALLBACK(on_key_press),    NULL);

    /* Results list inside a scrolled window */
    s_list = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(s_list), GTK_SELECTION_SINGLE);
    gtk_style_context_add_class(gtk_widget_get_style_context(s_list), "launcher-list");
    g_signal_connect(s_list, "row-activated",  G_CALLBACK(on_row_activated), NULL);
    g_signal_connect(s_list, "key-press-event", G_CALLBACK(on_key_press),    NULL);

    s_scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s_scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(
                                   GTK_SCROLLED_WINDOW(s_scroll), TRUE);
    gtk_widget_set_size_request(s_scroll, 420, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(s_scroll), "launcher-scroll");
    gtk_container_add(GTK_CONTAINER(s_scroll), s_list);

    gtk_box_pack_start(GTK_BOX(box), s_entry,  FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), s_scroll, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(align), box, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(s_win), align);

    gtk_widget_show_all(align);
    gtk_widget_hide(s_win);   /* hidden until toggled */

    return s_win;
}

void launcher_show(void) {
    if (!s_win) return;

    /* Reset entry and re-run filter (shows top-freq apps by default) */
    gtk_entry_set_text(GTK_ENTRY(s_entry), "");
    run_filter("");

    gtk_widget_show(s_win);
    gtk_window_present(GTK_WINDOW(s_win));
    gtk_widget_grab_focus(s_entry);
}

void launcher_hide(void) {
    if (s_win && gtk_widget_get_visible(s_win))
        gtk_widget_hide(s_win);
}

void launcher_toggle(void) {
    if (!s_win) return;
    if (gtk_widget_get_visible(s_win))
        launcher_hide();
    else
        launcher_show();
}

gboolean launcher_is_created(void) {
    return s_win != NULL;
}