#ifndef CLOCK_H
#define CLOCK_H

#include <gtk/gtk.h>

void init_clock_service(GtkWidget *clk_label);
gboolean update_clock_service(gpointer user_data);

#endif