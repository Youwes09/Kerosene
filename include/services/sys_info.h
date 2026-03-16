#ifndef SYS_INFO_H
#define SYS_INFO_H
#include <gtk/gtk.h>

typedef struct {
    GtkWidget *revealer;
    GtkWidget *ram_label;
    GtkWidget *cpu_label;
    guint      timeout_id;
    long       last_total;
    long       last_idle;
} DrawerCtx;

gboolean update_sys_info(gpointer data);
void     sys_info_cleanup(void);

#endif