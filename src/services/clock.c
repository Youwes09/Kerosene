#include <time.h>
#include <gtk/gtk.h>
#include "services/clock.h"

/* ── Tick helpers ─────────────────────────────────────────────────────────
   persistent_tick   : repeating 1-second source; owned by the label.
   alignment_tick    : one-shot source; fires at the next whole-second
                       boundary, installs persistent_tick, then removes itself.

   Lifetime contract
   -----------------
   Both callbacks receive a label pointer that was g_object_ref'd before the
   source was installed.  g_timeout_add_full's GDestroyNotify unrefs it when
   the source is finally removed, whether that happens because the timer fired
   (G_SOURCE_REMOVE), the label was destroyed and we called g_source_remove,
   or any other path.  This means the label can never be freed under us. */

static gboolean persistent_tick(gpointer data) {
    GtkWidget *label = GTK_WIDGET(data);
    time_t     t     = time(NULL);
    struct tm  tm_buf;
    char       buf[16];   /* "HH:MM:SS\0" fits in 9; 16 for alignment */

    strftime(buf, sizeof(buf), "%H:%M:%S", localtime_r(&t, &tm_buf));
    gtk_label_set_text(GTK_LABEL(label), buf);
    return G_SOURCE_CONTINUE;
}

static void cancel_source(gpointer data) {
    guint id = GPOINTER_TO_UINT(data);
    if (id) g_source_remove(id);
}

static void unref_label(gpointer data) {
    g_object_unref(GTK_WIDGET(data));
}

static gboolean alignment_tick(gpointer data) {
    GtkWidget *label = GTK_WIDGET(data);

    persistent_tick(label);   /* update display at the boundary */

    /* Install persistent repeating source.  g_object_ref for its lifetime. */
    g_object_ref(label);
    guint id = g_timeout_add_full(G_PRIORITY_DEFAULT, 1000,
                                  persistent_tick, label, unref_label);

    /* Let the label cancel the repeating source on destroy. */
    g_object_set_data_full(G_OBJECT(label), "clock-source-id",
                           GUINT_TO_POINTER(id), cancel_source);

    return G_SOURCE_REMOVE;   /* alignment one-shot done; unref_label fires */
}

void init_clock_service(GtkWidget *label) {
    /* Populate immediately so there is no blank interval at startup. */
    persistent_tick(label);

    /* Schedule the alignment one-shot. */
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    guint ms = 1000u - (guint)(ts.tv_nsec / 1000000u);
    if (ms == 0) ms = 1000u;   /* avoid a 0-ms timer racing the same second */

    g_object_ref(label);   /* held by the alignment source */
    g_timeout_add_full(G_PRIORITY_DEFAULT, ms,
                       alignment_tick, label, unref_label);
}