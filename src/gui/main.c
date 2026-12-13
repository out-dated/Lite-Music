/*
 * main.c - Native C GUI entry point for Lite Music.
 */
#include "gui.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    (void)argc; (void)argv;

    char err[256] = {0};
    lm_gui *gui = lm_gui_init("Lite Music", 1180, 780, err);
    if (!gui) {
        fprintf(stderr, "Failed to initialize GUI: %s\n", err);
        return 1;
    }

    int ret = lm_gui_run(gui);

    lm_gui_shutdown(gui);
    return ret;
}