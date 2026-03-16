#include <stdio.h>
#include <string.h>
#include <gtk/gtk.h>
#include "services/sys_info.h"

/* Phosphor icons */
#define PH_RAM "\xee\xa7\x84"   /* U+E9C4 memory */
#define PH_CPU "\xee\x98\x90"   /* U+E610 cpu    */

#define ICON_MARKUP(icon) "<span font_family='Phosphor'>" icon "</span>"

/* /proc file handles kept open for the lifetime of the drawer.
   Opened lazily on first hover; closed explicitly via sys_info_cleanup(). */
static FILE *s_meminfo_fp = NULL;
static FILE *s_stat_fp    = NULL;

/* ── /proc/meminfo ────────────────────────────────────────────────────────
   MemTotal and MemAvailable are guaranteed to appear within the first
   ~10 lines of /proc/meminfo on all Linux kernels ≥ 3.14.
   We bail as soon as both are found rather than reading the whole file. */
static void update_ram(GtkWidget *label) {
    if (!s_meminfo_fp) {
        s_meminfo_fp = fopen("/proc/meminfo", "r");
        if (!s_meminfo_fp) return;
    }
    rewind(s_meminfo_fp);

    long total = 0, avail = 0;
    char line[64];   /* longest relevant line: "MemAvailable: 999999999 kB\n" < 32 */
    int  found = 0;

    while (found < 2 && fgets(line, sizeof(line), s_meminfo_fp)) {
        if      (!total && sscanf(line, "MemTotal: %ld kB",     &total) == 1) found++;
        else if (!avail && sscanf(line, "MemAvailable: %ld kB", &avail) == 1) found++;
    }

    if (total > 0) {
        char buf[96];
        snprintf(buf, sizeof(buf),
                 ICON_MARKUP(PH_RAM) " <span>%.1fG</span>",
                 (double)(total - avail) / 1048576.0);
        gtk_label_set_markup(GTK_LABEL(label), buf);
    }
}

/* ── /proc/stat ───────────────────────────────────────────────────────────
   We read only the first line ("cpu  …") which is all we need.
   Delta against the previous sample gives the utilisation percentage. */
static void update_cpu(GtkWidget *label, long *last_total, long *last_idle) {
    if (!s_stat_fp) {
        s_stat_fp = fopen("/proc/stat", "r");
        if (!s_stat_fp) return;
    }
    rewind(s_stat_fp);

    long u, n, s, id, io, ir, si, st;
    if (fscanf(s_stat_fp, "cpu %ld %ld %ld %ld %ld %ld %ld %ld",
               &u, &n, &s, &id, &io, &ir, &si, &st) != 8)
        return;

    long cur_idle  = id + io;
    long cur_total = u + n + s + id + io + ir + si + st;
    long d_total   = cur_total - *last_total;
    long d_idle    = cur_idle  - *last_idle;

    if (d_total > 0) {
        char buf[96];
        snprintf(buf, sizeof(buf),
                 ICON_MARKUP(PH_CPU) " <span>%.0f%%</span>",
                 100.0 * (double)(d_total - d_idle) / (double)d_total);
        gtk_label_set_markup(GTK_LABEL(label), buf);
    }

    *last_total = cur_total;
    *last_idle  = cur_idle;
}

/* ── Public API ─────────────────────────────────────────────────────────── */

gboolean update_sys_info(gpointer data) {
    DrawerCtx *ctx = (DrawerCtx *)data;
    update_ram(ctx->ram_label);
    update_cpu(ctx->cpu_label, &ctx->last_total, &ctx->last_idle);
    return G_SOURCE_CONTINUE;
}

void sys_info_cleanup(void) {
    if (s_meminfo_fp) { fclose(s_meminfo_fp); s_meminfo_fp = NULL; }
    if (s_stat_fp)    { fclose(s_stat_fp);    s_stat_fp    = NULL; }
}