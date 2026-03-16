#include <gio/gio.h>
#include <gtk/gtk.h>
#include "services/battery.h"

/* ── Phosphor horizontal battery icons ──────────────────────────────────── */
#define PH_BAT_CHARGING  "\xee\x82\xbc"
#define PH_BAT_WARNING   "\xee\x82\x8a"
#define PH_BAT_LOW       "\xee\x9e\xbe"
#define PH_BAT_MEDIUM    "\xee\x9f\x80"
#define PH_BAT_HIGH      "\xee\x9f\x82"
#define PH_BAT_FULL      "\xee\x9f\x84"

static const char *battery_icon(double pct, gboolean charging) {
    if (charging)  return PH_BAT_CHARGING;
    if (pct <= 10) return PH_BAT_WARNING;
    if (pct <= 25) return PH_BAT_LOW;
    if (pct <= 50) return PH_BAT_MEDIUM;
    if (pct <= 80) return PH_BAT_HIGH;
    return PH_BAT_FULL;
}

/* ── Filtered interface info ─────────────────────────────────────────────
   Passing a GDBusInterfaceInfo to g_dbus_proxy_new_for_bus restricts the
   property cache to exactly the properties we declare here.  The proxy will
   not allocate GVariants for the ~20 other UPower Device properties we never
   read, and property-change signal dispatch skips them entirely. */

static GDBusPropertyInfo prop_percentage = {
    -1, (char *)"Percentage", (char *)"d", G_DBUS_PROPERTY_INFO_FLAGS_READABLE, NULL
};
static GDBusPropertyInfo prop_state = {
    -1, (char *)"State", (char *)"u", G_DBUS_PROPERTY_INFO_FLAGS_READABLE, NULL
};
static GDBusPropertyInfo *props[] = { &prop_percentage, &prop_state, NULL };

static GDBusInterfaceInfo upower_device_iface = {
    -1,
    (char *)"org.freedesktop.UPower.Device",
    NULL,   /* methods  — we call none */
    NULL,   /* signals  — we use property-change */
    props,
    NULL
};

/* ── Context ──────────────────────────────────────────────────────────── */

typedef struct {
    GtkWidget  *label;
    GDBusProxy *proxy;
} BatteryCtx;

static void battery_ctx_free(gpointer data, GClosure *closure) {
    (void)closure;
    BatteryCtx *ctx = (BatteryCtx *)data;
    /* We don't unref ctx->proxy here because this destroyer is typically
       triggered by the proxy's own finalization or a manual disconnect. */
    g_free(ctx);
}

/* ── UI update ──────────────────────────────────────────────────────────── */

static void update_battery_ui(BatteryCtx *ctx) {
    GVariant *v_pct   = g_dbus_proxy_get_cached_property(ctx->proxy, "Percentage");
    GVariant *v_state = g_dbus_proxy_get_cached_property(ctx->proxy, "State");
    if (!v_pct || !v_state) {
        if (v_pct)   g_variant_unref(v_pct);
        if (v_state) g_variant_unref(v_state);
        return;
    }

    double   pct      = g_variant_get_double(v_pct);
    guint32  state    = g_variant_get_uint32(v_state);
    gboolean charging = (state == 1 || state == 4);   /* 1=Charging 4=FullyCharged */
    g_variant_unref(v_pct);
    g_variant_unref(v_state);

    char markup[128];
    snprintf(markup, sizeof(markup),
             "<span font_family='Phosphor' font_size='13000' rise='-1000'>%s</span>"
             " <span>%.0f%%</span>",
             battery_icon(pct, charging), pct);
    gtk_label_set_markup(GTK_LABEL(ctx->label), markup);

    GtkStyleContext *sc = gtk_widget_get_style_context(ctx->label);
    gtk_style_context_remove_class(sc, "warning");
    gtk_style_context_remove_class(sc, "critical");
    if (!charging) {
        if      (pct <= 10.0) gtk_style_context_add_class(sc, "critical");
        else if (pct <= 25.0) gtk_style_context_add_class(sc, "warning");
    }
}

static void on_properties_changed(GDBusProxy *proxy, GVariant *changed,
                                  GStrv invalidated, gpointer user_data) {
    (void)proxy; (void)changed; (void)invalidated;
    update_battery_ui((BatteryCtx *)user_data);
}

static void on_proxy_ready(GObject *source, GAsyncResult *res, gpointer user_data) {
    (void)source;
    GError     *err   = NULL;
    GDBusProxy *p     = g_dbus_proxy_new_for_bus_finish(res, &err);
    GtkWidget  *label = GTK_WIDGET(user_data);

    if (!p) {
        g_warning("Battery proxy failed: %s", err ? err->message : "unknown");
        g_clear_error(&err);
        return;
    }

    BatteryCtx *ctx = g_new0(BatteryCtx, 1);
    ctx->label = label;
    ctx->proxy = p;

    /* When the proxy is eventually finalized, battery_ctx_free will run. */
    g_signal_connect_data(p, "g-properties-changed",
                          G_CALLBACK(on_properties_changed),
                          ctx, battery_ctx_free, 0);

    /* Ensure the proxy is unreffed when the label is destroyed. */
    g_signal_connect_object(label, "destroy",
                            G_CALLBACK(g_object_unref), p, G_CONNECT_SWAPPED);

    update_battery_ui(ctx);
}

/* ── Public API ──────────────────────────────────────────────────────────── */

void init_battery_service(GtkWidget *label) {
    g_dbus_proxy_new_for_bus(
        G_BUS_TYPE_SYSTEM,
        G_DBUS_PROXY_FLAGS_NONE,
        &upower_device_iface,          /* ← filtered: only Percentage + State cached */
        "org.freedesktop.UPower",
        "/org/freedesktop/UPower/devices/DisplayDevice",
        "org.freedesktop.UPower.Device",
        NULL,
        on_proxy_ready,
        label);
}