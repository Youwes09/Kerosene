#include <gtk/gtk.h>
#include <gtk-layer-shell.h>
#include "core/state.h"
#include "services/battery.h"
#include "services/clock.h"
#include "services/workspaces.h"

typedef struct {
    GtkWidget *battery, *clock, *workspaces, *title;
} BarWidgets;

static void apply_css() {
    GtkCssProvider *p = gtk_css_provider_new();
    gtk_css_provider_load_from_path(p, "styles/main.css", NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),
        GTK_STYLE_PROVIDER(p), GTK_STYLE_PROVIDER_PRIORITY_USER);
    g_object_unref(p);
}

static void activate(GtkApplication* app, gpointer user_data) {
    GtkWidget *win = gtk_application_window_new(app);

    // Enable RGBA so alpha in CSS shows wallpaper through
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

    gtk_box_pack_start(GTK_BOX(bar), left,   TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bar), center, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(bar), right,  TRUE, TRUE, 0);

    BarWidgets *w = g_new0(BarWidgets, 1);
    w->workspaces = gtk_label_new("—");
    w->title      = gtk_label_new("");
    w->battery    = gtk_label_new("");
    w->clock      = gtk_label_new("");

    gtk_style_context_add_class(gtk_widget_get_style_context(w->workspaces), "Workspaces");
    gtk_style_context_add_class(gtk_widget_get_style_context(w->title),      "window-title");
    gtk_style_context_add_class(gtk_widget_get_style_context(w->battery),    "battery-label");
    gtk_style_context_add_class(gtk_widget_get_style_context(w->clock),      "clock");

    gtk_box_pack_start(GTK_BOX(left), w->workspaces, FALSE, FALSE, 0);
    gtk_box_set_center_widget(GTK_BOX(center), w->title);
    gtk_box_pack_end(GTK_BOX(right), w->clock,   FALSE, FALSE, 0);
    gtk_box_pack_end(GTK_BOX(right), w->battery, FALSE, FALSE, 0);

    apply_css();
    gtk_widget_show_all(win);

    init_clock_service(w->clock);
    init_battery_service(w->battery);
    init_workspaces_service(w->workspaces, w->title);
}

int main(int argc, char **argv) {
    GtkApplication *app = gtk_application_new("com.kerosene.bar", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}