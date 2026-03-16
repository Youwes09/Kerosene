#include "services/ipc.h"
#include <stdio.h>
#include <unistd.h>
#include <signal.h>

static int pipe_wfd = -1;   /* write-end of the caller's self-pipe */

/* Async-signal-safe: only write(2) is called. */
static void handle_sigrt(int sig, siginfo_t *info, void *ctx) {
    (void)sig; (void)info; (void)ctx;
    if (pipe_wfd >= 0) {
        char           byte = 1;
        volatile ssize_t r  = write(pipe_wfd, &byte, 1);
        (void)r;   /* cannot retry or log from signal context; intentional */
    }
}

/* ── Server side ──────────────────────────────────────────────────────── */

void ipc_init_server(int write_pipe_fd) {
    pipe_wfd = write_pipe_fd;

    struct sigaction sa = {0};
    sa.sa_sigaction = handle_sigrt;
    sa.sa_flags     = SA_SIGINFO | SA_RESTART;
    sigemptyset(&sa.sa_mask);
    sigaction(KEROSENE_SIG, &sa, NULL);

    /* Publish PID so the client can target us. */
    FILE *f = fopen(KEROSENE_PID_FILE, "w");
    if (f) {
        fprintf(f, "%d", getpid());
        fclose(f);
    }
}

void ipc_cleanup(void) {
    remove(KEROSENE_PID_FILE);
}

/* ── Client side ──────────────────────────────────────────────────────── */

void ipc_send_toggle(void) {
    FILE *f = fopen(KEROSENE_PID_FILE, "r");
    if (!f) return;

    pid_t target = 0;
    if (fscanf(f, "%d", &target) == 1 && target > 0)
        kill(target, KEROSENE_SIG);
    fclose(f);
}