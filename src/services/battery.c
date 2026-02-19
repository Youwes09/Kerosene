#include <gio/gio.h>
#include <gtk/gtk.h>
#include "services/battery.h"

typedef struct {
    GtkWidget *label;
    GDBusProxy *proxy;
} BatteryCtx;

static void update_battery_ui(BatteryCtx *ctx) {
    GVariant *v_pct = g_dbus_proxy_get_cached_property(ctx->proxy, "Percentage");
    GVariant *v_state = g_dbus_proxy_get_cached_property(ctx->proxy, "State");

    if (v_pct && v_state) {
        double pct = g_variant_get_double(v_pct);
        guint32 state = g_variant_get_uint32(v_state);
        char buf[32];

        // Using Nerd Font icons (ensure your bar font supports them)
        const char *icon = (state == 1 || state == 4) ? "󱐋" : "󰁹";
        snprintf(buf, sizeof(buf), "%s %.0f%%", icon, pct);
        gtk_label_set_text(GTK_LABEL(ctx->label), buf);

        GtkStyleContext *sc = gtk_widget_get_style_context(ctx->label);
        gtk_style_context_remove_class(sc, "warning");
        gtk_style_context_remove_class(sc, "critical");

        if (state != 1 && state != 4) {
            if (pct <= 15.0) gtk_style_context_add_class(sc, "critical");
            else if (pct <= 30.0) gtk_style_context_add_class(sc, "warning");
        }

        g_variant_unref(v_pct);
        g_variant_unref(v_state);
    }
}

static void on_properties_changed(GDBusProxy *proxy, GVariant *changed, GStrv invalidated, gpointer user_data) {
    (void)proxy; (void)changed; (void)invalidated;
    update_battery_ui((BatteryCtx *)user_data);
}

static void on_proxy_ready(GObject *source, GAsyncResult *res, gpointer user_data) {
    (void)source; // Silence unused parameter warning
    GError *err = NULL;
    GDBusProxy *p = g_dbus_proxy_new_for_bus_finish(res, &err);
    GtkWidget *label = GTK_WIDGET(user_data);

    if (!p) {
        g_warning("Battery Proxy failed: %s", err ? err->message : "Unknown");
        g_clear_error(&err);
        return;
    }

    BatteryCtx *ctx = g_new0(BatteryCtx, 1);
    ctx->label = label;
    ctx->proxy = p;

    g_signal_connect(p, "g-properties-changed", G_CALLBACK(on_properties_changed), ctx);
    update_battery_ui(ctx);
}

void init_battery_service(GtkWidget *label) {
    g_dbus_proxy_new_for_bus(
        G_BUS_TYPE_SYSTEM,
        G_DBUS_PROXY_FLAGS_NONE,
        NULL,
        "org.freedesktop.UPower",
        "/org/freedesktop/UPower/devices/DisplayDevice",
        "org.freedesktop.UPower.Device",
        NULL,
        on_proxy_ready,
        label);
}