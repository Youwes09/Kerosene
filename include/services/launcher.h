#pragma once
#include <gtk/gtk.h>

GtkWidget *launcher_create(GtkApplication *app);
gboolean   launcher_is_created(void);
void       launcher_toggle(void);
void       launcher_show(void);
void       launcher_hide(void);
void       launcher_cleanup(void);