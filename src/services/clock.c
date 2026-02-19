#include <time.h>
#include <gtk/gtk.h>
#include "services/clock.h"

static gboolean update_clk(gpointer data) {
    GtkWidget *label = GTK_WIDGET(data);
    time_t     t     = time(NULL);
    struct tm  tm_buf;
    char       buf[32];

    strftime(buf, sizeof(buf), "%H:%M:%S", localtime_r(&t, &tm_buf));
    gtk_label_set_text(GTK_LABEL(label), buf);
    return G_SOURCE_CONTINUE;
}

void init_clock_service(GtkWidget *label) {
    update_clk(label);
    g_timeout_add_seconds(1, update_clk, label);
}