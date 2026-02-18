#include <time.h>
#include <gtk/gtk.h>
#include "core/state.h"

static GtkWidget *label = NULL;

gboolean update_clk(gpointer d) {
    time_t t = time(NULL);
    strftime(global_state.clock_text, 32, "%H:%M:%S", localtime(&t));
    if (label) gtk_label_set_text(GTK_LABEL(label), global_state.clock_text);
    return 1;
}

void init_clock_service(GtkWidget *l) {
    label = l;
    update_clk(NULL);
    g_timeout_add_seconds(1, update_clk, NULL);
}