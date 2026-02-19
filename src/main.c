#include <gtk/gtk.h>
#include <gtk-layer-shell.h>
#include "services/battery.h"
#include "services/clock.h"
#include "services/sys_info.h"
#include "services/workspaces.h"

static void apply_css(void) {
    GtkCssProvider *p = gtk_css_provider_new();
    gtk_css_provider_load_from_path(p, "styles/main.css", NULL);
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(p),
        GTK_STYLE_PROVIDER_PRIORITY_USER);
    g_object_unref(p);
}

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
    // Guard against flickering when moving mouse over child widgets
    if (e->detail == GDK_NOTIFY_INFERIOR) return FALSE;

    DrawerCtx *ctx = (DrawerCtx *)data;
    gtk_revealer_set_reveal_child(GTK_REVEALER(ctx->revealer), FALSE);

    if (ctx->timeout_id > 0) {
        g_source_remove(ctx->timeout_id);
        ctx->timeout_id = 0;
    }
    return FALSE;
}

static void activate(GtkApplication *app, gpointer user_data) {
    (void)user_data;
    GtkWidget *win = gtk_application_window_new(app);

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

    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(bar), "Bar");
    gtk_style_context_add_class(gtk_widget_get_style_context(bar), "bar-style-floating");
    gtk_container_add(GTK_CONTAINER(win), bar);

    GtkWidget *left   = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *center = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *right  = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);

    gtk_style_context_add_class(gtk_widget_get_style_context(left),   "bar-left");
    gtk_style_context_add_class(gtk_widget_get_style_context(center), "bar-center");
    gtk_style_context_add_class(gtk_widget_get_style_context(right),  "bar-right");

    gtk_widget_set_halign(left,   GTK_ALIGN_START);
    gtk_widget_set_halign(center, GTK_ALIGN_CENTER);
    gtk_widget_set_halign(right,  GTK_ALIGN_END);

    gtk_box_pack_start(GTK_BOX(bar), left,   TRUE, TRUE, 0);
    gtk_box_set_center_widget(GTK_BOX(bar), center);
    gtk_box_pack_end(GTK_BOX(bar),   right,  TRUE, TRUE, 0);

    /* Left Section */
    GtkWidget *ws_l = gtk_label_new("\xe2\x80\x94");
    gtk_style_context_add_class(gtk_widget_get_style_context(ws_l), "Workspaces");
    gtk_box_pack_start(GTK_BOX(left), ws_l, FALSE, FALSE, 0);

    /* Center Section */
    GtkWidget *tit_l = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(tit_l), "window-title");
    gtk_box_pack_start(GTK_BOX(center), tit_l, TRUE, TRUE, 0);

    /* Right Section: Drawer Setup */
    DrawerCtx *d_ctx    = g_new0(DrawerCtx, 1);
    d_ctx->revealer     = gtk_revealer_new();
    gtk_revealer_set_transition_type(GTK_REVEALER(d_ctx->revealer), GTK_REVEALER_TRANSITION_TYPE_SLIDE_RIGHT);
    gtk_revealer_set_transition_duration(GTK_REVEALER(d_ctx->revealer), 250);

    GtkWidget *drawer_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    gtk_style_context_add_class(gtk_widget_get_style_context(drawer_box), "drawer-content");

    d_ctx->ram_label = gtk_label_new("");
    d_ctx->cpu_label = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(d_ctx->ram_label), "stat-label");
    gtk_style_context_add_class(gtk_widget_get_style_context(d_ctx->cpu_label), "stat-label");

    gtk_box_pack_start(GTK_BOX(drawer_box), d_ctx->ram_label, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(drawer_box), d_ctx->cpu_label, FALSE, FALSE, 0);
    gtk_container_add(GTK_CONTAINER(d_ctx->revealer), drawer_box);

    /* Hover Target */
    GtkWidget *toggle_lbl = gtk_label_new(" ");
    gtk_style_context_add_class(gtk_widget_get_style_context(toggle_lbl), "drawer-toggle");

    GtkWidget *toggle_ev = gtk_event_box_new();
    gtk_widget_add_events(toggle_ev, GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK);
    gtk_container_add(GTK_CONTAINER(toggle_ev), toggle_lbl);
    
    g_signal_connect(toggle_ev, "enter-notify-event", G_CALLBACK(on_hover_enter), d_ctx);
    g_signal_connect(toggle_ev, "leave-notify-event", G_CALLBACK(on_hover_leave), d_ctx);

    /* Passive Labels */
    GtkWidget *bat_l = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(bat_l), "battery-label");

    GtkWidget *clk_l = gtk_label_new("");
    gtk_style_context_add_class(gtk_widget_get_style_context(clk_l), "clock");

    /* Right Packing: Visual order Left->Right: [Revealer] [Toggle] [Battery] [Clock] */
    gtk_box_pack_end(GTK_BOX(right), clk_l,           FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(right), bat_l,           FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(right), toggle_ev,       FALSE, FALSE, 4); // Added small space
    gtk_box_pack_end(GTK_BOX(right), d_ctx->revealer, FALSE, FALSE, 0);

    apply_css();
    gtk_widget_show_all(win);

    init_clock_service(clk_l);
    init_battery_service(bat_l);
    init_workspaces_service(ws_l, tit_l);
}

int main(int argc, char **argv) {
    GtkApplication *app = gtk_application_new("com.kerosene.bar", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}