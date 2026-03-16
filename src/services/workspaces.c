#include <stdio.h>
#include <string.h>
#include <glib.h>
#include <gio/gio.h>
#include <gio/gunixinputstream.h>
#include <gtk/gtk.h>
#include "services/workspaces.h"

typedef struct {
    GtkWidget   *ws_label;
    GtkWidget   *title_label;
    GSubprocess *proc;
} WorkspaceCtx;

/* ── Workspace string builder ─────────────────────────────────────────────
   Uses pointer arithmetic into a stack buffer — no strcat, no strlen walks,
   bounds-checked throughout.  Supports up to 9 workspaces (bitmask model). */
static void format_ws_string(GtkWidget *label, int occupied, int active, int urgent) {
    char  buf[64];          /* 9 workspaces × max "!9! " (4 chars) + NUL ≪ 64 */
    char *p   = buf;
    char *end = buf + sizeof(buf) - 1;
    int   any = 0;

    for (int i = 0; i < 9 && p < end; i++) {
        int mask = 1 << i;
        if (!(occupied & mask) && !(active & mask)) continue;

        if (any && p < end) *p++ = ' ';
        any = 1;

        if (urgent & mask) {
            p += snprintf(p, (size_t)(end - p), "!%d!", i + 1);
        } else if (active & mask) {
            p += snprintf(p, (size_t)(end - p), "[%d]", i + 1);
        } else {
            p += snprintf(p, (size_t)(end - p), "%d",   i + 1);
        }
    }

    if (!any) {
        /* em-dash U+2014 */
        memcpy(buf, "\xe2\x80\x94", 3);
        buf[3] = '\0';
    } else {
        *p = '\0';
    }

    gtk_label_set_text(GTK_LABEL(label), buf);
}

/* ── Line parser ──────────────────────────────────────────────────────────
   Single pass over the line using strtok_r; no strstr double-scan.
   Format: "<timestamp> <event> [field1] [field2] [field3]"            */
static gboolean on_mmsg(GIOChannel *src, GIOCondition cond, gpointer data) {
    (void)cond;
    WorkspaceCtx *ctx  = (WorkspaceCtx *)data;
    char         *line = NULL;

    if (g_io_channel_read_line(src, &line, NULL, NULL, NULL) != G_IO_STATUS_NORMAL)
        return G_SOURCE_CONTINUE;

    char *save  = NULL;
    char *tok   = strtok_r(line, " \t", &save);   /* timestamp — skip */
    if (!tok) goto done;

    tok = strtok_r(NULL, " \t", &save);            /* event keyword */
    if (!tok) goto done;

    if (strcmp(tok, "tags") == 0) {
        char *a = strtok_r(NULL, " \t", &save);
        char *b = strtok_r(NULL, " \t", &save);
        char *c = strtok_r(NULL, " \t", &save);
        if (a && b && c) {
            format_ws_string(ctx->ws_label,
                             (int)strtoul(a, NULL, 2),
                             (int)strtoul(b, NULL, 2),
                             (int)strtoul(c, NULL, 2));
        }
    } else if (strcmp(tok, "title") == 0) {
        /* Remainder of save (after the event token) is the title.
           strtok_r leaves save pointing past the last delimiter consumed,
           so save now points directly at the title text (or trailing \0). */
        if (save && *save) {
            save[strcspn(save, "\r\n")] = '\0';
            gtk_label_set_text(GTK_LABEL(ctx->title_label), save);
        }
    }

done:
    g_free(line);
    return G_SOURCE_CONTINUE;
}

static void workspace_ctx_free(gpointer data) {
    WorkspaceCtx *ctx = (WorkspaceCtx *)data;
    if (ctx->proc) g_object_unref(ctx->proc);
    g_free(ctx);
}

void init_workspaces_service(GtkWidget *ws_l, GtkWidget *t_l) {
    WorkspaceCtx *ctx = g_new0(WorkspaceCtx, 1);
    ctx->ws_label    = ws_l;
    ctx->title_label = t_l;

    GSubprocess *proc = g_subprocess_new(
        G_SUBPROCESS_FLAGS_STDOUT_PIPE, NULL,
        "mmsg", "-w", "-Otc", NULL);

    if (!proc) {
        g_free(ctx);
        return;
    }

    ctx->proc = proc;

    GInputStream *out = g_subprocess_get_stdout_pipe(proc);
    int           fd  = g_unix_input_stream_get_fd(G_UNIX_INPUT_STREAM(out));
    GIOChannel   *ch  = g_io_channel_unix_new(fd);
    g_io_channel_set_flags(ch, G_IO_FLAG_NONBLOCK, NULL);
    g_io_add_watch_full(ch, G_PRIORITY_DEFAULT, G_IO_IN,
                        (GIOFunc)on_mmsg, ctx, workspace_ctx_free);
    g_io_channel_unref(ch);
}