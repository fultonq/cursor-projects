/*
 * Generate a ~3.5 MB packed binary market tape for the BLBG terminal.
 * Target size: 3.5 * 1024 * 1024 bytes including header.
 */
#define _POSIX_C_SOURCE 200809L
#include "../include/market.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TARGET_BYTES (3670016u) /* 3.5 MiB */

static uint32_t rng_state = 0xDEADBEEFu;

static uint32_t rng_u32(void)
{
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state = x ? x : 1u;
    return rng_state;
}

static double rng_uniform(void)
{
    return (rng_u32() & 0xFFFFFF) / (double)0x1000000;
}

static double rng_range(double lo, double hi)
{
    return lo + (hi - lo) * rng_uniform();
}

static const char *EXCHANGES[] = {
    "XNYS", "XNAS", "XLON", "XTKS", "XHKG", "XPAR", "XETR", "XTSE", "ARCA", "BATS"
};
static const char *SECTORS[] = {
    "Technology", "Healthcare", "Financials", "Energy", "Consumer",
    "Industrials", "Utilities", "Materials", "Real Estate", "Telecom",
    "Government", "Crypto", "FX Majors", "Fixed Income", "Broad Market"
};
static const char *CURRENCIES[] = {"USD", "EUR", "GBP", "JPY", "HKD", "CAD", "CHF"};

static const char *NAME_A[] = {
    "Apex", "Nova", "Summit", "Pacific", "Atlas", "Vertex", "Horizon", "Quantum",
    "Cedar", "Iron", "Silver", "Global", "Prime", "Delta", "Orion", "Nexus",
    "Cascade", "Beacon", "Harbor", "Pioneer", "Sterling", "Falcon", "Titan", "Echo"
};
static const char *NAME_B[] = {
    "Dynamics", "Systems", "Holdings", "Capital", "Partners", "Energy", "Bio",
    "Motors", "Media", "Logistics", "Bancorp", "Therapeutics", "Software",
    "Semiconductor", "Retail", "Resources", "Trust", "Fund", "Index", "Corp"
};

/* Hand-curated anchors so the GUI has recognizable tickers. */
typedef struct {
    const char *symbol;
    const char *name;
    const char *exchange;
    const char *sector;
    AssetType type;
    double price;
} Anchor;

static const Anchor ANCHORS[] = {
    {"AAPL",  "Apple Inc",                    "XNAS", "Technology",   ASSET_STOCK,  189.50},
    {"MSFT",  "Microsoft Corporation",        "XNAS", "Technology",   ASSET_STOCK,  425.20},
    {"GOOGL", "Alphabet Inc Class A",         "XNAS", "Technology",   ASSET_STOCK,  165.80},
    {"AMZN",  "Amazon.com Inc",               "XNAS", "Consumer",     ASSET_STOCK,  185.40},
    {"NVDA",  "NVIDIA Corporation",           "XNAS", "Technology",   ASSET_STOCK,  875.30},
    {"META",  "Meta Platforms Inc",           "XNAS", "Technology",   ASSET_STOCK,  510.60},
    {"TSLA",  "Tesla Inc",                    "XNAS", "Consumer",     ASSET_STOCK,  248.90},
    {"JPM",   "JPMorgan Chase & Co",          "XNYS", "Financials",   ASSET_STOCK,  198.75},
    {"XOM",   "Exxon Mobil Corporation",      "XNYS", "Energy",       ASSET_STOCK,  112.40},
    {"JNJ",   "Johnson & Johnson",            "XNYS", "Healthcare",   ASSET_STOCK,  156.20},
    {"SPY",   "SPDR S&P 500 ETF Trust",       "ARCA", "Broad Market", ASSET_ETF,    512.30},
    {"QQQ",   "Invesco QQQ Trust",            "XNAS", "Technology",   ASSET_ETF,    438.10},
    {"IWM",   "iShares Russell 2000 ETF",     "ARCA", "Broad Market", ASSET_ETF,    201.55},
    {"GLD",   "SPDR Gold Shares",             "ARCA", "Materials",    ASSET_ETF,    224.80},
    {"TLT",   "iShares 20+ Year Treasury",    "XNAS", "Fixed Income", ASSET_ETF,     92.15},
    {"AGG",   "iShares Core US Aggregate",    "ARCA", "Fixed Income", ASSET_ETF,     98.40},
    {"VFIAX", "Vanguard 500 Index Admiral",   "XNAS", "Broad Market", ASSET_MUTUAL, 485.20},
    {"FXAIX", "Fidelity 500 Index Fund",      "XNAS", "Broad Market", ASSET_MUTUAL, 185.60},
    {"BTC",   "Bitcoin USD",                  "CRYPTO","Crypto",      ASSET_CRYPTO, 67500.0},
    {"ETH",   "Ethereum USD",                 "CRYPTO","Crypto",      ASSET_CRYPTO, 3450.0},
    {"SOL",   "Solana USD",                   "CRYPTO","Crypto",      ASSET_CRYPTO, 148.20},
    {"EURUSD","Euro / US Dollar",             "FX",   "FX Majors",    ASSET_FOREX,  1.0850},
    {"GBPUSD","British Pound / US Dollar",    "FX",   "FX Majors",    ASSET_FOREX,  1.2720},
    {"USDJPY","US Dollar / Japanese Yen",     "FX",   "FX Majors",    ASSET_FOREX,  151.40},
    {"US10Y", "US Treasury 10 Year",          "OTC",  "Government",   ASSET_BOND,   98.75},
    {"US30Y", "US Treasury 30 Year",          "OTC",  "Government",   ASSET_BOND,   95.20},
    {"SPX",   "S&P 500 Index",                "INDEX","Broad Market", ASSET_INDEX,  5120.5},
    {"NDX",   "Nasdaq 100 Index",             "INDEX","Technology",   ASSET_INDEX, 17840.2},
    {"DJI",   "Dow Jones Industrial Average", "INDEX","Broad Market", ASSET_INDEX, 38500.0},
    {"VIX",   "CBOE Volatility Index",        "INDEX","Broad Market", ASSET_INDEX,  14.85},
};

static void make_symbol(char *out, int n, AssetType type)
{
    /* Unique-ish ticker from index. */
    static const char *alpha = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    if (type == ASSET_FOREX) {
        static const char *pairs[] = {
            "AUDUSD", "USDCAD", "USDCHF", "NZDUSD", "EURGBP",
            "EURJPY", "GBPJPY", "AUDJPY", "EURCHF", "EURAUD"
        };
        snprintf(out, (size_t)n, "%s", pairs[rng_u32() % 10]);
        /* Disambiguate duplicates with digit suffix sometimes */
        if (rng_u32() % 3 == 0) {
            char tmp[SYMBOL_LEN];
            snprintf(tmp, sizeof(tmp), "%s%u", out, (rng_u32() % 9) + 1);
            snprintf(out, (size_t)n, "%s", tmp);
        }
        return;
    }
    if (type == ASSET_CRYPTO) {
        snprintf(out, (size_t)n, "C%c%c%c%u",
                 alpha[rng_u32() % 26], alpha[rng_u32() % 26],
                 alpha[rng_u32() % 26], rng_u32() % 100);
        return;
    }
    if (type == ASSET_MUTUAL) {
        snprintf(out, (size_t)n, "%c%c%c%cX",
                 alpha[rng_u32() % 26], alpha[rng_u32() % 26],
                 alpha[rng_u32() % 26], alpha[rng_u32() % 26]);
        return;
    }
    if (type == ASSET_BOND) {
        snprintf(out, (size_t)n, "BND%04u", rng_u32() % 10000);
        return;
    }
    if (type == ASSET_INDEX) {
        snprintf(out, (size_t)n, "IX%c%c%u",
                 alpha[rng_u32() % 26], alpha[rng_u32() % 26],
                 rng_u32() % 100);
        return;
    }
    /* Stock / ETF */
    int len = 1 + (int)(rng_u32() % 4);
    for (int i = 0; i < len && i < n - 1; i++) {
        out[i] = alpha[rng_u32() % 26];
    }
    out[len] = '\0';
    if (type == ASSET_ETF) {
        char tmp[SYMBOL_LEN];
        snprintf(tmp, sizeof(tmp), "%s%c", out, alpha[rng_u32() % 26]);
        snprintf(out, (size_t)n, "%s", tmp);
    }
}

static void fill_vehicle(Vehicle *v, int index, bool from_anchor, const Anchor *a)
{
    memset(v, 0, sizeof(*v));

    AssetType type;
    double price;

    if (from_anchor) {
        snprintf(v->symbol, sizeof(v->symbol), "%s", a->symbol);
        snprintf(v->name, sizeof(v->name), "%s", a->name);
        snprintf(v->exchange, sizeof(v->exchange), "%s", a->exchange);
        snprintf(v->sector, sizeof(v->sector), "%s", a->sector);
        type = a->type;
        price = a->price;
    } else {
        type = (AssetType)(rng_u32() % ASSET_COUNT);
        make_symbol(v->symbol, (int)sizeof(v->symbol), type);
        snprintf(v->name, sizeof(v->name), "%s %s %u",
                 NAME_A[rng_u32() % (sizeof(NAME_A) / sizeof(NAME_A[0]))],
                 NAME_B[rng_u32() % (sizeof(NAME_B) / sizeof(NAME_B[0]))],
                 (unsigned)(index % 10000));
        snprintf(v->exchange, sizeof(v->exchange), "%s",
                 EXCHANGES[rng_u32() % (sizeof(EXCHANGES) / sizeof(EXCHANGES[0]))]);
        snprintf(v->sector, sizeof(v->sector), "%s",
                 SECTORS[rng_u32() % (sizeof(SECTORS) / sizeof(SECTORS[0]))]);
        switch (type) {
        case ASSET_FOREX:  price = rng_range(0.5, 200.0); break;
        case ASSET_CRYPTO: price = rng_range(0.05, 50000.0); break;
        case ASSET_BOND:   price = rng_range(80.0, 120.0); break;
        case ASSET_INDEX:  price = rng_range(100.0, 50000.0); break;
        default:           price = rng_range(2.0, 800.0); break;
        }
    }

    snprintf(v->currency, sizeof(v->currency), "%s",
             type == ASSET_FOREX ? "USD" :
             CURRENCIES[rng_u32() % (sizeof(CURRENCIES) / sizeof(CURRENCIES[0]))]);

    v->asset_type = (uint8_t)type;
    double chg_pct = rng_range(-4.5, 4.5);
    v->prev_close = price / (1.0 + chg_pct / 100.0);
    v->last = price;
    v->open = v->prev_close * (1.0 + rng_range(-0.01, 0.01));
    v->high = fmax(v->last, v->open) * (1.0 + rng_range(0.0, 0.02));
    v->low = fmin(v->last, v->open) * (1.0 - rng_range(0.0, 0.02));
    v->bid = v->last * 0.9995;
    v->ask = v->last * 1.0005;
    v->change = v->last - v->prev_close;
    v->change_pct = chg_pct;
    v->volume = (int64_t)rng_range(1e4, 8e7);
    v->avg_volume = (int64_t)(v->volume * rng_range(0.7, 1.4));
    v->market_cap = (type == ASSET_STOCK || type == ASSET_ETF)
                        ? rng_range(50.0, 3e6)
                        : 0.0;
    v->pe_ratio = (type == ASSET_STOCK) ? rng_range(5.0, 55.0) : 0.0;
    v->eps = (type == ASSET_STOCK) ? rng_range(-2.0, 25.0) : 0.0;
    v->dividend_yield = (type == ASSET_STOCK || type == ASSET_ETF || type == ASSET_MUTUAL)
                            ? rng_range(0.0, 6.0)
                            : 0.0;
    v->beta = (type == ASSET_FOREX || type == ASSET_BOND) ? 0.0 : rng_range(0.3, 2.2);
    v->week52_high = v->high * rng_range(1.0, 1.35);
    v->week52_low = v->low * rng_range(0.55, 1.0);
}

int main(int argc, char **argv)
{
    const char *out_path = "data/market.dat";
    if (argc >= 2) {
        out_path = argv[1];
    }

    size_t header_sz = sizeof(MarketHeader);
    size_t rec_sz = sizeof(Vehicle);
    if (TARGET_BYTES <= header_sz + rec_sz) {
        fprintf(stderr, "Target too small\n");
        return 1;
    }

    uint32_t count = (uint32_t)((TARGET_BYTES - header_sz) / rec_sz);
    /* Pad so file size is as close as possible to 3.5 MiB. */
    size_t file_sz = header_sz + (size_t)count * rec_sz;

    printf("Vehicle record size: %zu bytes\n", rec_sz);
    printf("Generating %u vehicles → %zu bytes (target %u)\n",
           count, file_sz, TARGET_BYTES);

    Vehicle *vehicles = calloc(count, sizeof(Vehicle));
    if (!vehicles) {
        perror("calloc");
        return 1;
    }

    rng_state = 0xB100BEEFu ^ (uint32_t)time(NULL);

    size_t n_anchors = sizeof(ANCHORS) / sizeof(ANCHORS[0]);
    for (uint32_t i = 0; i < count; i++) {
        if (i < n_anchors) {
            fill_vehicle(&vehicles[i], (int)i, true, &ANCHORS[i]);
        } else {
            fill_vehicle(&vehicles[i], (int)i, false, NULL);
            /* Force uniqueness for synthetic tickers. */
            char tmp[SYMBOL_LEN];
            snprintf(tmp, sizeof(tmp), "%.5s%04u",
                     vehicles[i].symbol, (unsigned)(i % 10000));
            snprintf(vehicles[i].symbol, sizeof(vehicles[i].symbol), "%s", tmp);
        }
    }

    MarketHeader hdr;
    memset(&hdr, 0, sizeof(hdr));
    hdr.magic = BLBG_MAGIC;
    hdr.version = BLBG_VERSION;
    hdr.num_vehicles = count;
    hdr.record_size = (uint32_t)sizeof(Vehicle);
    hdr.generated_unix = (uint64_t)time(NULL);
    snprintf(hdr.description, sizeof(hdr.description),
             "BLBG tape %u vehicles / %.2f MiB",
             count, file_sz / (1024.0 * 1024.0));

    FILE *fp = fopen(out_path, "wb");
    if (!fp) {
        perror(out_path);
        free(vehicles);
        return 1;
    }
    if (fwrite(&hdr, sizeof(hdr), 1, fp) != 1 ||
        fwrite(vehicles, sizeof(Vehicle), count, fp) != count) {
        fprintf(stderr, "Write failed\n");
        fclose(fp);
        free(vehicles);
        return 1;
    }

    /* Pad remaining bytes to hit exactly TARGET_BYTES if short. */
    size_t written = header_sz + (size_t)count * rec_sz;
    if (written < TARGET_BYTES) {
        size_t pad = TARGET_BYTES - written;
        void *zeros = calloc(1, pad);
        if (zeros) {
            fwrite(zeros, 1, pad, fp);
            free(zeros);
            written += pad;
        }
    }
    fclose(fp);
    free(vehicles);

    printf("Wrote %s (%zu bytes, %.3f MiB)\n",
           out_path, written, written / (1024.0 * 1024.0));
    return 0;
}
