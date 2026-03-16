#include <gtk/gtk.h>
#include <gtk-layer-shell.h>
#include <string.h>
#include <unistd.h>
#include "services/battery.h"
#include "services/clock.h"
#include "services/sys_info.h"
#include "services/workspaces.h"
#include "services/ipc.h"
#include "services/launcher.h"      /* ← app launcher */

/* Phosphor: aperture (U+E00A) as the drawer hover trigger */
#define PH_APERTURE "\xee\x80\x8a"

static int          ipc_pipe[2]  = {-1, -1};
static GtkApplication *g_app     = NULL;

/* ── CSS ──────────────────────────────────────────────────────────────── */

static void apply_css(void) {
    GtkCssProvider *p = gtk_css_provider_new();
    gtk_css_provider_load_from_path(p, "styles/main.css", NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(p),
        GTK_STYLE_PROVIDER_PRIORITY_USER);
    g_object_unref(p);
}

/* ── IPC pipe → toggle launcher ───────────────────────────────────────── */

static gboolean toggle_launcher_ui(gpointer data) {
    (void)data;
    if (!launcher_is_created())
        launcher_create(g_app);
    launcher_toggle();
    return G_SOURCE_REMOVE;
}

static gboolean on_ipc_pipe_readable(GIOChannel *ch, GIOCondition cond, gpointer data) {
    (void)data;
    if (cond & G_IO_HUP) return G_SOURCE_REMOVE;

    char  buf[64];
    gsize n = 0;
    g_io_channel_read_chars(ch, buf, sizeof(buf), &n, NULL);
    if (n > 0) g_idle_add(toggle_launcher_ui, NULL);
    return G_SOURCE_CONTINUE;
}

/* ── Drawer hover ─────────────────────────────────────────────────────── */

/* DISABLED: sys-info drawer removed
static gboolean on_hover_enter(GtkWidget *w, GdkEventCrossing *e, gpointer data) {
    (void)w; (void)e;
    DrawerCtx *ctx = (DrawerCtx *)data;
    gtk_revealer_set_reveal_child(GTK_REVEALER(ctx->revealer), TRUE);
    if (ctx->timeout_id == 0) {
        update_sys_info(ctx);
        ctx->timeout_id = g_timeout_add_seconds(2, update_sys_info, ctx);
    }
    return FALSE;
}

static gboolean on_hover_leave(GtkWidget *w, GdkEventCrossing *e, gpointer data) {
    (void)w;
    if (e->detail == GDK_NOTIFY_INFERIOR) return FALSE;
    DrawerCtx *ctx = (DrawerCtx *)data;
    gtk_revealer_set_reveal_child(GTK_REVEALER(ctx->revealer), FALSE);
    if (ctx->timeout_id > 0) {
        g_source_remove(ctx->timeout_id);
        ctx->timeout_id = 0;
    }
    return FALSE;
}
*/

static void on_window_destroy(GtkWidget *w, gpointer data) {
    (void)w;
    /* DISABLED: sys-info drawer removed
    DrawerCtx *ctx = (DrawerCtx *)data;
    if (ctx->timeout_id > 0) g_source_remove(ctx->timeout_id);
    sys_info_cleanup();
    */
    (void)data;
    ipc_cleanup();
    if (ipc_pipe[0] >= 0) { close(ipc_pipe[0]); close(ipc_pipe[1]); }
    /* DISABLED: g_free(ctx); */
}

/* ── Activate ─────────────────────────────────────────────────────────── */

static void activate(GtkApplication *app, gpointer user_data) {
    (void)user_data;
    g_app = app;

    if (pipe(ipc_pipe) == 0) {
        GIOChannel *ch = g_io_channel_unix_new(ipc_pipe[0]);
        g_io_channel_set_encoding(ch, NULL, NULL);
        g_io_channel_set_flags(ch, G_IO_FLAG_NONBLOCK, NULL);
        g_io_add_watch(ch, G_IO_IN | G_IO_HUP, on_ipc_pipe_readable, NULL);
        g_io_channel_unref(ch);
    }
    ipc_init_server(ipc_pipe[1]);

    /* ── Bar window ── */
    GtkWidget *win    = gtk_application_window_new(app);
    GdkScreen *screen = gdk_screen_get_default();
    GdkVisual *visual = gdk_screen_get_rgba_visual(screen);
    if (visual) gtk_widget_set_visual(win, visual);
    gtk_widget_set_app_paintable(win, TRUE);

    gtk_layer_init_for_window(GTK_WINDOW(win));
    gtk_layer_set_layer(GTK_WINDOW(win), GTK_LAYER_SHELL_LAYER_TOP);
    gtk_layer_auto_exclusive_zone_enable(GTK_WINDOW(win));
    gtk_layer_set_anchor(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_TOP,   TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_LEFT,  TRUE);
    gtk_layer_set_anchor(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_RIGHT, TRUE);
    gtk_layer_set_margin(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_TOP,   6);
    gtk_layer_set_margin(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_LEFT,  10);
    gtk_layer_set_margin(GTK_WINDOW(win), GTK_LAYER_SHELL_EDGE_RIGHT, 10);

    /* ── Layout ── */
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(bar), "Bar");
    gtk_style_context_add_class(gtk_widget_get_style_context(bar), "bar-style-floating");
    gtk_container_add(GTK_CONTAINER(win), bar);

    GtkWidget *left   = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *center = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *right  = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_halign(left,   GTK_ALIGN_START);
    gtk_widget_set_halign(center, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(right,  GTK_ALIGN_END);
    gtk_box_pack_start(GTK_BOX(bar), left,  TRUE, TRUE, 0);
    gtk_box_set_center_widget(GTK_BOX(bar), center);
    gtk_box_pack_end(GTK_BOX(bar),   right, TRUE, TRUE, 0);

    /* Left: workspaces */
    GtkWidget *ws_l = gtk_label_new("\xe2\x80\x94");
    gtk_style_context_add_class(gtk_widget_get_style_context(ws_l), "Workspaces");
    gtk_box_pack_start(GTK_BOX(left), ws_l, FALSE, FALSE, 0);

    /* Center: window title */
    GtkWidget *tit_l = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(tit_l), "window-title");
    gtk_label_set_ellipsize(GTK_LABEL(tit_l), PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(GTK_LABEL(tit_l), 60);
    gtk_box_pack_start(GTK_BOX(center), tit_l, TRUE, TRUE, 0);

    /* ── Right: drawer area (DISABLED: sys-info drawer removed) ──
    DrawerCtx *d_ctx = g_new0(DrawerCtx, 1);
    d_ctx->revealer  = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(d_ctx->revealer),
                                     GTK_REVEALER_TRANSITION_TYPE_SLIDE_RIGHT);
    gtk_revealer_set_transition_duration(GTK_REVEALER(d_ctx->revealer), 200);

    GtkWidget *drawer_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_style_context_add_class(gtk_widget_get_style_context(drawer_box), "drawer-content");
    d_ctx->ram_label = gtk_label_new("");
    d_ctx->cpu_label = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(d_ctx->ram_label), "stat-label");
    gtk_style_context_add_class(gtk_widget_get_style_context(d_ctx->cpu_label), "stat-label");
    gtk_box_pack_start(GTK_BOX(drawer_box), d_ctx->ram_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(drawer_box), d_ctx->cpu_label, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(d_ctx->revealer), drawer_box);

    GtkWidget *toggle_lbl = gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(toggle_lbl),
                         "<span font_family='Phosphor'>" PH_APERTURE "</span>");
    gtk_style_context_add_class(gtk_widget_get_style_context(toggle_lbl), "drawer-toggle");

    GtkWidget *drawer_inner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_box_pack_start(GTK_BOX(drawer_inner), d_ctx->revealer, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(drawer_inner), toggle_lbl,      FALSE, FALSE, 4);

    GtkWidget *hover_box = gtk_event_box_new();
    gtk_container_add(GTK_CONTAINER(hover_box), drawer_inner);
    g_signal_connect(hover_box, "enter-notify-event", G_CALLBACK(on_hover_enter), d_ctx);
    g_signal_connect(hover_box, "leave-notify-event", G_CALLBACK(on_hover_leave), d_ctx);
    g_signal_connect(win,       "destroy",            G_CALLBACK(on_window_destroy), d_ctx);
    ── */

    GtkWidget *bat_l = gtk_label_new("");
    GtkWidget *clk_l = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(bat_l), "battery-label");
    gtk_style_context_add_class(gtk_widget_get_style_context(clk_l), "clock");

    gtk_box_pack_end(GTK_BOX(right), clk_l,    FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(right), bat_l,     FALSE, FALSE, 0);
    /* DISABLED: gtk_box_pack_end(GTK_BOX(right), hover_box, FALSE, FALSE, 4); */
    g_signal_connect(win, "destroy", G_CALLBACK(on_window_destroy), NULL);

    apply_css();
    gtk_widget_show_all(win);

    init_clock_service(clk_l);
    init_battery_service(bat_l);
    init_workspaces_service(ws_l, tit_l);
}

/* ── Entry point ──────────────────────────────────────────────────────── */

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--toggle") == 0) {
        ipc_send_toggle();
        return 0;
    }
    GtkApplication *app = gtk_application_new("com.kerosene.bar",
                                               G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}