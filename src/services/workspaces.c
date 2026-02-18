#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <glib.h>
#include <gtk/gtk.h>
#include "core/state.h"
#include "services/workspaces.h"

static GtkWidget *local_ws_label = NULL, *local_title_label = NULL;

static void format_ws_string(int occupied, int active, int urgent) {
    char buf[256] = "", tmp[16];
    int first = 1;
    for (int i = 0; i < 9; i++) {
        int mask = 1 << i;
        if (!(occupied & mask) && !(active & mask)) continue;
        if (!first) strcat(buf, " ");
        if (urgent & mask) snprintf(tmp, sizeof(tmp), "!%d!", i + 1);
        else if (active & mask) snprintf(tmp, sizeof(tmp), "[%d]", i + 1);
        else snprintf(tmp, sizeof(tmp), "%d", i + 1);
        strcat(buf, tmp);
        first = 0;
    }
    if (!*buf) strcpy(buf, "—");
    g_strlcpy(global_state.ws_text, buf, sizeof(global_state.ws_text));
    if (local_ws_label) gtk_label_set_text(GTK_LABEL(local_ws_label), buf);
}

static gboolean on_mmsg(GIOChannel *src, GIOCondition cond, gpointer data) {
    char *line = NULL;
    if (g_io_channel_read_line(src, &line, NULL, NULL, NULL) == G_IO_STATUS_NORMAL) {
        char ev[64];
        if (sscanf(line, "%*s %63s", ev) == 1) {
            if (!strcmp(ev, "tags")) {
                char o[64], a[64], u[64];
                if (sscanf(line, "%*s %*s %63s %63s %63s", o, a, u) == 3)
                    format_ws_string(strtoul(o,0,2), strtoul(a,0,2), strtoul(u,0,2));
            } else if (!strcmp(ev, "title")) {
                char *t = strstr(line, " title ") + 7;
                t[strcspn(t, "\r\n")] = 0;
                if (local_title_label) gtk_label_set_text(GTK_LABEL(local_title_label), t);
            }
        }
        g_free(line);
    }
    return TRUE;
}

void init_workspaces_service(GtkWidget *ws_l, GtkWidget *t_l) {
    local_ws_label = ws_l; local_title_label = t_l;
    FILE *p = popen("mmsg -w -Otc", "r");
    if (p) {
        GIOChannel *c = g_io_channel_unix_new(fileno(p));
        g_io_channel_set_flags(c, G_IO_FLAG_NONBLOCK, NULL);
        g_io_add_watch(c, G_IO_IN, (GIOFunc)on_mmsg, NULL);
        g_io_channel_unref(c);
    }
}