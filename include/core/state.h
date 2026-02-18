#ifndef STATE_H
#define STATE_H
#include <glib.h>

typedef struct {
    char battery_text[32];
    char clock_text[32];
    char ws_text[256];
    char window_title[512];
} State;

extern State global_state;
#endif