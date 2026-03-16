#pragma once
#include <sys/types.h>

/* Real-time signal used to wake the bar from an external --toggle call.
   The sender looks up the bar's PID from KEROSENE_PID_FILE and raises
   KEROSENE_SIG.  The receiver's async-signal-safe handler writes one byte
   to a self-pipe; the GIOChannel watch on the read-end drives
   toggle_launcher_ui on the GTK main loop.
   No shared memory is required: the signal itself IS the command. */

#define KEROSENE_SIG        SIGRTMIN
#define KEROSENE_PID_FILE   "/tmp/kerosene.pid"

/* Server side (bar process) --------------------------------------------- */
/* write_pipe_fd: write-end of a self-pipe owned by the caller.             */
void ipc_init_server(int write_pipe_fd);
void ipc_cleanup(void);

/* Client side (--toggle invocation) ------------------------------------- */
void ipc_send_toggle(void);