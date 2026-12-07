#define _POSIX_C_SOURCE 200809L
#include "market.h"
#include "sdl_ui.h"

#include <stdio.h>
#include <string.h>

static void usage(const char *argv0)
{
    fprintf(stderr,
            "Usage: %s [path/to/market.dat]\n"
            "  BLBG Terminal - SDL2 GUI experiment (C17).\n"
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
                "Failed to load '%s'. Generate with: make data\n", path);
        return 1;
    }

    int rc = sdl_app_run(&db);
    market_free(&db);
    return rc;
}
