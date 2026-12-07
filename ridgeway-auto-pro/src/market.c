#define _POSIX_C_SOURCE 200809L
#include "market.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const char *asset_type_name(AssetType t)
{
    static const char *names[ASSET_COUNT] = {
        "Equity", "ETF", "Bond", "Mutual", "Crypto", "FX", "Index"
    };
    if (t < 0 || t >= ASSET_COUNT) {
        return "Unknown";
    }
    return names[t];
}

bool market_load(MarketDB *db, const char *path)
{
    memset(db, 0, sizeof(*db));

    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return false;
    }

    if (fread(&db->header, sizeof(MarketHeader), 1, fp) != 1) {
        fclose(fp);
        return false;
    }

    if (db->header.magic != BLBG_MAGIC || db->header.version != BLBG_VERSION) {
        fclose(fp);
        return false;
    }

    if (db->header.record_size != sizeof(Vehicle) || db->header.num_vehicles == 0) {
        fclose(fp);
        return false;
    }

    db->count = db->header.num_vehicles;
    db->vehicles = calloc(db->count, sizeof(Vehicle));
    if (!db->vehicles) {
        fclose(fp);
        return false;
    }

    size_t n = fread(db->vehicles, sizeof(Vehicle), db->count, fp);
    fclose(fp);
    if (n != db->count) {
        free(db->vehicles);
        db->vehicles = NULL;
        db->count = 0;
        return false;
    }

    return true;
}

void market_free(MarketDB *db)
{
    if (!db) {
        return;
    }
    free(db->vehicles);
    db->vehicles = NULL;
    db->count = 0;
}

int market_find_symbol(const MarketDB *db, const char *symbol)
{
    if (!db || !symbol || !*symbol) {
        return -1;
    }
    for (uint32_t i = 0; i < db->count; i++) {
        if (strcasecmp(db->vehicles[i].symbol, symbol) == 0) {
            return (int)i;
        }
    }
    return -1;
}

static bool str_contains_ci(const char *hay, const char *needle)
{
    if (!*needle) {
        return true;
    }
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) {
            return true;
        }
    }
    return false;
}

int market_search(const MarketDB *db, const char *query,
                  int *out_indices, int max_out)
{
    if (!db || !query || !out_indices || max_out <= 0) {
        return 0;
    }

    int n = 0;
    for (uint32_t i = 0; i < db->count && n < max_out; i++) {
        const Vehicle *v = &db->vehicles[i];
        if (str_contains_ci(v->symbol, query) ||
            str_contains_ci(v->name, query) ||
            str_contains_ci(v->sector, query) ||
            str_contains_ci(v->exchange, query)) {
            out_indices[n++] = (int)i;
        }
    }
    return n;
}

void watchlist_init(Watchlist *wl)
{
    wl->count = 0;
}

bool watchlist_contains(const Watchlist *wl, int index)
{
    for (int i = 0; i < wl->count; i++) {
        if (wl->indices[i] == index) {
            return true;
        }
    }
    return false;
}

bool watchlist_add(Watchlist *wl, int index)
{
    if (index < 0 || wl->count >= MAX_WATCHLIST || watchlist_contains(wl, index)) {
        return false;
    }
    wl->indices[wl->count++] = index;
    return true;
}

bool watchlist_remove(Watchlist *wl, int index)
{
    for (int i = 0; i < wl->count; i++) {
        if (wl->indices[i] == index) {
            memmove(&wl->indices[i], &wl->indices[i + 1],
                    (size_t)(wl->count - i - 1) * sizeof(int));
            wl->count--;
            return true;
        }
    }
    return false;
}

void watchlist_clear(Watchlist *wl)
{
    wl->count = 0;
}

/* xorshift32 */
static uint32_t xs32(uint32_t *s)
{
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x ? x : 0xA5A5A5A5u;
    return *s;
}

void market_tick(MarketDB *db, uint32_t seed)
{
    if (!db || !db->vehicles) {
        return;
    }
    uint32_t s = seed ? seed : 1u;
    /* Update a subset each tick for realism / speed. */
    uint32_t steps = db->count / 40;
    if (steps < 1) {
        steps = 1;
    }
    for (uint32_t k = 0; k < steps; k++) {
        uint32_t i = xs32(&s) % db->count;
        Vehicle *v = &db->vehicles[i];
        double noise = ((int)(xs32(&s) % 2001) - 1000) / 100000.0; /* ±1% */
        double next = v->last * (1.0 + noise);
        if (next < 0.01) {
            next = 0.01;
        }
        v->last = next;
        v->bid = next * 0.9995;
        v->ask = next * 1.0005;
        if (next > v->high) {
            v->high = next;
        }
        if (next < v->low) {
            v->low = next;
        }
        v->change = v->last - v->prev_close;
        v->change_pct = (v->prev_close > 0.0)
                            ? (v->change / v->prev_close) * 100.0
                            : 0.0;
        v->volume += (int64_t)(xs32(&s) % 5000);
    }
}
