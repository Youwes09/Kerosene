#include <stdio.h>
#include <string.h>
#include <glib.h>
#include <gio/gio.h>
#include <gio/gunixinputstream.h>
#include <gtk/gtk.h>
#include "services/workspaces.h"

typedef struct {
    GtkWidget *ws_label;
    GtkWidget *title_label;
} WorkspaceCtx;

static void format_ws_string(GtkWidget *label, int occupied, int active, int urgent) {
    char buf[256] = "", tmp[16];
    int  first    = 1;

    for (int i = 0; i < 9; i++) {
        int mask = 1 << i;
        if (!(occupied & mask) && !(active & mask)) continue;
        if (!first) strcat(buf, " ");
        if      (urgent & mask) snprintf(tmp, sizeof(tmp), "!%d!", i + 1);
        else if (active & mask) snprintf(tmp, sizeof(tmp), "[%d]", i + 1);
        else                    snprintf(tmp, sizeof(tmp), "%d",   i + 1);
        strcat(buf, tmp);
        first = 0;
    }

    if (!*buf) strcpy(buf, "\xe2\x80\x94");   /* UTF-8 em-dash */
    gtk_label_set_text(GTK_LABEL(label), buf);
}

static gboolean on_mmsg(GIOChannel *src, GIOCondition cond, gpointer data) {
    (void)cond;
    WorkspaceCtx *ctx  = (WorkspaceCtx *)data;
    char         *line = NULL;

    if (g_io_channel_read_line(src, &line, NULL, NULL, NULL) == G_IO_STATUS_NORMAL) {
        char ev[64];
        if (sscanf(line, "%*s %63s", ev) == 1) {
            if (!strcmp(ev, "tags")) {
                char o[64], a[64], u[64];
                if (sscanf(line, "%*s %*s %63s %63s %63s", o, a, u) == 3)
                    format_ws_string(ctx->ws_label,
                                     strtoul(o, NULL, 2),
                                     strtoul(a, NULL, 2),
                                     strtoul(u, NULL, 2));
            } else if (!strcmp(ev, "title")) {
                char *t = strstr(line, " title ");
                if (t) {
                    t += 7;
                    t[strcspn(t, "\r\n")] = '\0';
                    gtk_label_set_text(GTK_LABEL(ctx->title_label), t);
                }
            }
        }
        g_free(line);
    }
    return G_SOURCE_CONTINUE;
}

void init_workspaces_service(GtkWidget *ws_l, GtkWidget *t_l) {
    WorkspaceCtx *ctx = g_new0(WorkspaceCtx, 1);
    ctx->ws_label    = ws_l;
    ctx->title_label = t_l;

    GSubprocess *proc = g_subprocess_new(
        G_SUBPROCESS_FLAGS_STDOUT_PIPE, NULL,
        "mmsg", "-w", "-Otc", NULL);

    if (proc) {
        GInputStream *out = g_subprocess_get_stdout_pipe(proc);
        int           fd  = g_unix_input_stream_get_fd(G_UNIX_INPUT_STREAM(out));
        GIOChannel   *ch  = g_io_channel_unix_new(fd);
        g_io_channel_set_flags(ch, G_IO_FLAG_NONBLOCK, NULL);
        g_io_add_watch(ch, G_IO_IN, (GIOFunc)on_mmsg, ctx);
        g_io_channel_unref(ch);
        /* Keep proc alive so the child isn't killed when the local ref drops */
        g_object_ref(proc);
    }
}