#include <stdio.h>
#include <gtk/gtk.h>
#include "services/sys_info.h"

gboolean update_sys_info(gpointer data) {
    DrawerCtx *ctx = (DrawerCtx *)data;

    /* RAM: parse MemTotal and MemAvailable from /proc/meminfo */
    FILE *fp = fopen("/proc/meminfo", "r");
    if (fp) {
        long total = 0, avail = 0;
        char line[128];
        while (fgets(line, sizeof(line), fp)) {
            sscanf(line, "MemTotal: %ld kB", &total);
            if (sscanf(line, "MemAvailable: %ld kB", &avail) == 1) break;
        }
        fclose(fp);
        if (total > 0) {
            char buf[32];
            /* \xe2\x96\xaa = ▪ (U+25AA) */
            snprintf(buf, sizeof(buf), "\xe2\x96\xaa MEM %.1fG",
                     (total - avail) / 1024.0 / 1024.0);
            gtk_label_set_text(GTK_LABEL(ctx->ram_label), buf);
        }
    }

    /* CPU: diff jiffies against previous tick from /proc/stat */
    fp = fopen("/proc/stat", "r");
    if (fp) {
        long u, n, s, id, io, ir, si, st;
        if (fscanf(fp, "cpu %ld %ld %ld %ld %ld %ld %ld %ld",
                   &u, &n, &s, &id, &io, &ir, &si, &st) == 8) {
            long cur_idle  = id + io;
            long cur_total = u + n + s + id + io + ir + si + st;
            long d_total   = cur_total - ctx->last_total;
            long d_idle    = cur_idle  - ctx->last_idle;

            if (d_total > 0) {
                char buf[32];
                snprintf(buf, sizeof(buf), "\xe2\x96\xaa CPU %.0f%%",
                         100.0f * (d_total - d_idle) / d_total);
                gtk_label_set_text(GTK_LABEL(ctx->cpu_label), buf);
            }
            ctx->last_total = cur_total;
            ctx->last_idle  = cur_idle;
        }
        fclose(fp);
    }

    return G_SOURCE_CONTINUE;
}