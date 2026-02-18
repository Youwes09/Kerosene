#include <gio/gio.h>
#include <gtk/gtk.h>
#include "core/state.h"

static GtkWidget *label = NULL;

void update_bat(GDBusProxy *p) {
    GVariant *v = g_dbus_proxy_get_cached_property(p, "Percentage");
    GVariant *s = g_dbus_proxy_get_cached_property(p, "State");
    if (v && s) {
        snprintf(global_state.battery_text, 32, "%.0f%% %s", 
            g_variant_get_double(v), (g_variant_get_uint32(s) == 1) ? "▲" : "▼");
        if (label) gtk_label_set_text(GTK_LABEL(label), global_state.battery_text);
        g_variant_unref(v); g_variant_unref(s);
    }
}

void init_battery_service(GtkWidget *l) {
    label = l;
    GDBusProxy *p = g_dbus_proxy_new_for_bus_sync(G_BUS_TYPE_SYSTEM, 0, NULL,
        "org.freedesktop.UPower", "/org/freedesktop/UPower/devices/DisplayDevice", "org.freedesktop.UPower.Device", NULL, NULL);
    if (p) {
        g_signal_connect(p, "g-signal", G_CALLBACK(update_bat), NULL);
        update_bat(p);
    }
}