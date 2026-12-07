#ifndef SHOP_SEARCH_H
#define SHOP_SEARCH_H

#include "db.h"

typedef enum {
    SEARCH_ANY = 0,
    SEARCH_CUSTOMERS,
    SEARCH_VEHICLES,
    SEARCH_PARTS,
    SEARCH_WORKORDERS,
    SEARCH_INVOICES,
    SEARCH_RECEIPTS,
    SEARCH_STAFF,
    SEARCH_ENTITY_COUNT
} SearchEntity;

typedef struct {
    SearchEntity entity;
    char text[80];
    int  status;          /* -1 = any */
    int  customer_id;     /* 0 = any */
    int  tech_id;         /* 0 = any */
    int  vehicle_id;      /* 0 = any */
    char date_from[SHOP_DATE_LEN];
    char date_to[SHOP_DATE_LEN];
    double amount_min;    /* < 0 = ignore */
    double amount_max;    /* < 0 = ignore */
    bool active_only;
} ShopSearchQuery;

void shop_search_query_clear(ShopSearchQuery *q);
bool shop_search_parse(const char *cmdline, ShopSearchQuery *q, char *err, size_t errlen);
const char *shop_search_entity_name(SearchEntity e);
SearchEntity shop_search_entity_from_name(const char *s);

/* Returns count of hit indices written to out (entity-local row indices). */
int shop_search_run(const ShopDB *db, const ShopSearchQuery *q, int *out, int max_out);

/* Human-readable summary of active filters. */
void shop_search_describe(const ShopSearchQuery *q, char *out, size_t outlen);

#endif /* SHOP_SEARCH_H */
