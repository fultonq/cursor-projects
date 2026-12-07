#ifndef MARKET_H
#define MARKET_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#define BLBG_MAGIC       0x424C4247u /* 'BLBG' */
#define BLBG_VERSION     1u
#define SYMBOL_LEN       12
#define NAME_LEN         48
#define EXCHANGE_LEN     8
#define SECTOR_LEN       24
#define CURRENCY_LEN     4
#define MAX_WATCHLIST    64
#define MAX_SEARCH_HITS  256

typedef enum {
    ASSET_STOCK = 0,
    ASSET_ETF,
    ASSET_BOND,
    ASSET_MUTUAL,
    ASSET_CRYPTO,
    ASSET_FOREX,
    ASSET_INDEX,
    ASSET_COUNT
} AssetType;

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint32_t version;
    uint32_t num_vehicles;
    uint32_t record_size;
    uint64_t generated_unix;
    char     description[64];
} MarketHeader;

typedef struct __attribute__((packed)) {
    char     symbol[SYMBOL_LEN];
    char     name[NAME_LEN];
    char     exchange[EXCHANGE_LEN];
    char     sector[SECTOR_LEN];
    char     currency[CURRENCY_LEN];
    uint8_t  asset_type;
    uint8_t  _pad[3];
    double   last;
    double   bid;
    double   ask;
    double   open;
    double   high;
    double   low;
    double   prev_close;
    double   change;
    double   change_pct;
    int64_t  volume;
    int64_t  avg_volume;
    double   market_cap;      /* millions */
    double   pe_ratio;
    double   eps;
    double   dividend_yield;
    double   beta;
    double   week52_high;
    double   week52_low;
} Vehicle;

typedef struct {
    Vehicle *vehicles;
    uint32_t count;
    MarketHeader header;
} MarketDB;

typedef struct {
    int indices[MAX_WATCHLIST];
    int count;
} Watchlist;

const char *asset_type_name(AssetType t);

bool market_load(MarketDB *db, const char *path);
void market_free(MarketDB *db);

int  market_find_symbol(const MarketDB *db, const char *symbol);
int  market_search(const MarketDB *db, const char *query,
                   int *out_indices, int max_out);

void watchlist_init(Watchlist *wl);
bool watchlist_add(Watchlist *wl, int index);
bool watchlist_remove(Watchlist *wl, int index);
bool watchlist_contains(const Watchlist *wl, int index);
void watchlist_clear(Watchlist *wl);

/* Simulate live tick updates in-memory for the UI demo. */
void market_tick(MarketDB *db, uint32_t seed);

#endif /* MARKET_H */
