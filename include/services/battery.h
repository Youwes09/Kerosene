#ifndef BATTERY_H
#define BATTERY_H
#include <gtk/gtk.h>

void init_battery_service(GtkWidget *bat_label);
gboolean update_battery_service(gpointer user_data);

#endif