#define _POSIX_C_SOURCE 200809L
#include "market.h"
#include "ui.h"

#include <ncurses.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static void usage(const char *argv0)
{
    fprintf(stderr,
            "Usage: %s [path/to/market.dat]\n"
            "  Bloomberg-style market terminal (C17 + ncurses).\n"
            "  Default data file: data/market.dat\n",
            argv0);
}

int main(int argc, char **argv)
{
    const char *path = "data/market.dat";
    if (argc >= 2) {
        if (strcmp(argv[1], "-h") == 0 || strcmp(argv[1], "--help") == 0) {
            usage(argv[0]);
            return 0;
        }
        path = argv[1];
    }

    MarketDB db;
    if (!market_load(&db, path)) {
        fprintf(stderr,
                "Failed to load market data from '%s'.\n"
                "Generate it with: make data\n",
                path);
        return 1;
    }

    AppState app;
    memset(&app, 0, sizeof(app));
    app.db = &db;

    ui_init(&app);

    struct timespec last_tick = {0};
    clock_gettime(CLOCK_MONOTONIC, &last_tick);

    while (app.running) {
        int ch = getch();
        if (ch != ERR) {
            ui_handle_input(&app, ch);
        }

        if (app.live_ticks) {
            struct timespec now;
            clock_gettime(CLOCK_MONOTONIC, &now);
            long ms = (now.tv_sec - last_tick.tv_sec) * 1000L +
                      (now.tv_nsec - last_tick.tv_nsec) / 1000000L;
            if (ms >= 750) {
                market_tick(app.db, ++app.tick_seed);
                last_tick = now;
            }
        }

        ui_draw(&app);
        usleep(33000); /* ~30 FPS */
    }

    ui_shutdown();
    market_free(&db);
    return 0;
}
