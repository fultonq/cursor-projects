#include "platform.h"

#include "search.h"
#include "invoice.h"
#include "receipt.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static char *shop_strcasestr(const char *h, const char *n)
{
    if (!n || !*n) {
        return (char *)h;
    }
    if (!h) {
        return NULL;
    }
    for (; *h; h++) {
        const char *a = h, *b = n;
        while (*a && *b &&
               tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
            a++;
            b++;
        }
        if (!*b) {
            return (char *)h;
        }
    }
    return NULL;
}
#define strcasestr shop_strcasestr

void shop_search_query_clear(ShopSearchQuery *q)
{
    memset(q, 0, sizeof(*q));
    q->entity = SEARCH_ANY;
    q->status = -1;
    q->amount_min = -1.0;
    q->amount_max = -1.0;
}

const char *shop_search_entity_name(SearchEntity e)
{
    static const char *n[] = {
        "any", "customers", "vehicles", "parts", "workorders",
        "invoices", "receipts", "staff"
    };
    if (e < 0 || e >= SEARCH_ENTITY_COUNT) {
        return "any";
    }
    return n[e];
}

SearchEntity shop_search_entity_from_name(const char *s)
{
    if (!s || !*s) {
        return SEARCH_ANY;
    }
    if (!strcasecmp(s, "any") || !strcasecmp(s, "*") || !strcasecmp(s, "all")) {
        return SEARCH_ANY;
    }
    if (!strcasecmp(s, "customer") || !strcasecmp(s, "customers") || !strcasecmp(s, "cust")) {
        return SEARCH_CUSTOMERS;
    }
    if (!strcasecmp(s, "vehicle") || !strcasecmp(s, "vehicles") || !strcasecmp(s, "car") ||
        !strcasecmp(s, "cars")) {
        return SEARCH_VEHICLES;
    }
    if (!strcasecmp(s, "part") || !strcasecmp(s, "parts")) {
        return SEARCH_PARTS;
    }
    if (!strcasecmp(s, "wo") || !strcasecmp(s, "work") || !strcasecmp(s, "workorder") ||
        !strcasecmp(s, "workorders")) {
        return SEARCH_WORKORDERS;
    }
    if (!strcasecmp(s, "invoice") || !strcasecmp(s, "invoices") || !strcasecmp(s, "inv")) {
        return SEARCH_INVOICES;
    }
    if (!strcasecmp(s, "receipt") || !strcasecmp(s, "receipts") || !strcasecmp(s, "rcpt")) {
        return SEARCH_RECEIPTS;
    }
    if (!strcasecmp(s, "staff") || !strcasecmp(s, "tech")) {
        return SEARCH_STAFF;
    }
    return SEARCH_ANY;
}

static void trim_inplace(char *s)
{
    char *p = s;
    while (*p && isspace((unsigned char)*p)) {
        p++;
    }
    if (p != s) {
        memmove(s, p, strlen(p) + 1);
    }
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) {
        s[--n] = '\0';
    }
}

bool shop_search_parse(const char *cmdline, ShopSearchQuery *q, char *err, size_t errlen)
{
    if (!q) {
        return false;
    }
    shop_search_query_clear(q);
    if (!cmdline) {
        return true;
    }
    char buf[400];
    snprintf(buf, sizeof(buf), "%s", cmdline);
    trim_inplace(buf);
    if (!buf[0]) {
        return true;
    }

    /* tokenise on spaces; key=value pairs; leftover becomes text */
    char *save = NULL;
    char *tok = strtok_r(buf, " \t", &save);
    char text_acc[80] = {0};
    while (tok) {
        char *eq = strchr(tok, '=');
        if (eq) {
            *eq = '\0';
            char *key = tok;
            char *val = eq + 1;
            if (!strcasecmp(key, "entity") || !strcasecmp(key, "type") ||
                !strcasecmp(key, "in")) {
                q->entity = shop_search_entity_from_name(val);
            } else if (!strcasecmp(key, "status") || !strcasecmp(key, "st")) {
                if (isdigit((unsigned char)val[0]) || val[0] == '-') {
                    q->status = atoi(val);
                } else if (!strcasecmp(val, "open")) {
                    q->status = WO_OPEN;
                    if (q->entity == SEARCH_ANY) {
                        q->entity = SEARCH_WORKORDERS;
                    }
                } else if (!strcasecmp(val, "paid")) {
                    q->status = INV_PAID;
                    if (q->entity == SEARCH_ANY) {
                        q->entity = SEARCH_INVOICES;
                    }
                } else if (!strcasecmp(val, "draft")) {
                    q->status = INV_DRAFT;
                    q->entity = SEARCH_INVOICES;
                } else if (!strcasecmp(val, "closed")) {
                    q->status = WO_CLOSED;
                    q->entity = SEARCH_WORKORDERS;
                } else {
                    q->status = atoi(val);
                }
            } else if (!strcasecmp(key, "cust") || !strcasecmp(key, "customer") ||
                       !strcasecmp(key, "customer_id")) {
                q->customer_id = atoi(val);
            } else if (!strcasecmp(key, "tech") || !strcasecmp(key, "tech_id")) {
                q->tech_id = atoi(val);
            } else if (!strcasecmp(key, "veh") || !strcasecmp(key, "vehicle") ||
                       !strcasecmp(key, "vehicle_id")) {
                q->vehicle_id = atoi(val);
            } else if (!strcasecmp(key, "from") || !strcasecmp(key, "after")) {
                snprintf(q->date_from, sizeof(q->date_from), "%s", val);
            } else if (!strcasecmp(key, "to") || !strcasecmp(key, "before")) {
                snprintf(q->date_to, sizeof(q->date_to), "%s", val);
            } else if (!strcasecmp(key, "amin") || !strcasecmp(key, "min")) {
                q->amount_min = atof(val);
            } else if (!strcasecmp(key, "amax") || !strcasecmp(key, "max")) {
                q->amount_max = atof(val);
            } else if (!strcasecmp(key, "text") || !strcasecmp(key, "q")) {
                snprintf(q->text, sizeof(q->text), "%s", val);
            } else if (!strcasecmp(key, "active")) {
                q->active_only = (atoi(val) != 0) || !strcasecmp(val, "true") ||
                                 !strcasecmp(val, "yes");
            } else if (err && errlen) {
                snprintf(err, errlen, "Unknown filter key: %s", key);
                return false;
            }
        } else {
            /* bare word: first may be entity, else text */
            if (q->entity == SEARCH_ANY &&
                shop_search_entity_from_name(tok) != SEARCH_ANY &&
                !strchr(tok, '@')) {
                SearchEntity e = shop_search_entity_from_name(tok);
                if (e != SEARCH_ANY) {
                    q->entity = e;
                } else {
                    if (text_acc[0]) {
                        strncat(text_acc, " ", sizeof(text_acc) - strlen(text_acc) - 1);
                    }
                    strncat(text_acc, tok, sizeof(text_acc) - strlen(text_acc) - 1);
                }
            } else {
                if (text_acc[0]) {
                    strncat(text_acc, " ", sizeof(text_acc) - strlen(text_acc) - 1);
                }
                strncat(text_acc, tok, sizeof(text_acc) - strlen(text_acc) - 1);
            }
        }
        tok = strtok_r(NULL, " \t", &save);
    }
    if (text_acc[0] && !q->text[0]) {
        snprintf(q->text, sizeof(q->text), "%s", text_acc);
    }
    if (err && errlen) {
        err[0] = '\0';
    }
    return true;
}

void shop_search_describe(const ShopSearchQuery *q, char *out, size_t outlen)
{
    if (!q || !out || !outlen) {
        return;
    }
    snprintf(out, outlen, "in=%s", shop_search_entity_name(q->entity));
    char bit[64];
    if (q->text[0]) {
        snprintf(bit, sizeof(bit), " text=\"%.20s\"", q->text);
        strncat(out, bit, outlen - strlen(out) - 1);
    }
    if (q->status >= 0) {
        snprintf(bit, sizeof(bit), " status=%d", q->status);
        strncat(out, bit, outlen - strlen(out) - 1);
    }
    if (q->customer_id > 0) {
        snprintf(bit, sizeof(bit), " cust=%d", q->customer_id);
        strncat(out, bit, outlen - strlen(out) - 1);
    }
    if (q->tech_id > 0) {
        snprintf(bit, sizeof(bit), " tech=%d", q->tech_id);
        strncat(out, bit, outlen - strlen(out) - 1);
    }
    if (q->vehicle_id > 0) {
        snprintf(bit, sizeof(bit), " veh=%d", q->vehicle_id);
        strncat(out, bit, outlen - strlen(out) - 1);
    }
    if (q->date_from[0]) {
        snprintf(bit, sizeof(bit), " from=%s", q->date_from);
        strncat(out, bit, outlen - strlen(out) - 1);
    }
    if (q->date_to[0]) {
        snprintf(bit, sizeof(bit), " to=%s", q->date_to);
        strncat(out, bit, outlen - strlen(out) - 1);
    }
    if (q->amount_min >= 0) {
        snprintf(bit, sizeof(bit), " min=%.2f", q->amount_min);
        strncat(out, bit, outlen - strlen(out) - 1);
    }
    if (q->amount_max >= 0) {
        snprintf(bit, sizeof(bit), " max=%.2f", q->amount_max);
        strncat(out, bit, outlen - strlen(out) - 1);
    }
    if (q->active_only) {
        strncat(out, " active=1", outlen - strlen(out) - 1);
    }
}

static bool date_in_range(const char *d, const char *from, const char *to)
{
    if (!d || !*d) {
        return !(from && from[0]) && !(to && to[0]);
    }
    if (from && from[0] && strcmp(d, from) < 0) {
        return false;
    }
    if (to && to[0] && strcmp(d, to) > 0) {
        return false;
    }
    return true;
}

static bool amount_in_range(double v, const ShopSearchQuery *q)
{
    if (q->amount_min >= 0 && v < q->amount_min) {
        return false;
    }
    if (q->amount_max >= 0 && v > q->amount_max) {
        return false;
    }
    return true;
}

static int run_customers(const ShopDB *db, const ShopSearchQuery *q, int *out, int max_out)
{
    int *tmp = calloc((size_t)db->customer_count + 1, sizeof(int));
    if (!tmp) {
        return 0;
    }
    int n = shop_search_customers(db, q->text, tmp, db->customer_count);
    int w = 0;
    for (int i = 0; i < n && w < max_out; i++) {
        const Customer *c = &db->customers[tmp[i]];
        if (q->active_only && !c->active) {
            continue;
        }
        if (q->customer_id > 0 && c->id != q->customer_id) {
            continue;
        }
        out[w++] = tmp[i];
    }
    free(tmp);
    return w;
}

static int run_vehicles(const ShopDB *db, const ShopSearchQuery *q, int *out, int max_out)
{
    int *tmp = calloc((size_t)db->vehicle_count + 1, sizeof(int));
    if (!tmp) {
        return 0;
    }
    int n = shop_search_vehicles(db, q->text, tmp, db->vehicle_count);
    int w = 0;
    for (int i = 0; i < n && w < max_out; i++) {
        const Vehicle *v = &db->vehicles[tmp[i]];
        if (q->status >= 0 && v->status != q->status) {
            continue;
        }
        if (q->customer_id > 0 && v->customer_id != q->customer_id) {
            continue;
        }
        if (q->vehicle_id > 0 && v->id != q->vehicle_id) {
            continue;
        }
        if (!amount_in_range(v->price, q)) {
            continue;
        }
        out[w++] = tmp[i];
    }
    free(tmp);
    return w;
}

static int run_parts(const ShopDB *db, const ShopSearchQuery *q, int *out, int max_out)
{
    int *tmp = calloc((size_t)db->part_count + 1, sizeof(int));
    if (!tmp) {
        return 0;
    }
    int n = shop_search_parts(db, q->text, tmp, db->part_count);
    int w = 0;
    for (int i = 0; i < n && w < max_out; i++) {
        const Part *p = &db->parts[tmp[i]];
        if (q->active_only && !p->active) {
            continue;
        }
        if (!amount_in_range(p->price, q)) {
            continue;
        }
        out[w++] = tmp[i];
    }
    free(tmp);
    return w;
}

static int run_wo(const ShopDB *db, const ShopSearchQuery *q, int *out, int max_out)
{
    int *tmp = calloc((size_t)db->workorder_count + 1, sizeof(int));
    if (!tmp) {
        return 0;
    }
    int n = shop_search_workorders(db, q->text, tmp, db->workorder_count);
    int w = 0;
    for (int i = 0; i < n && w < max_out; i++) {
        const WorkOrder *wo = &db->workorders[tmp[i]];
        if (q->status >= 0 && wo->status != q->status) {
            continue;
        }
        if (q->customer_id > 0 && wo->customer_id != q->customer_id) {
            continue;
        }
        if (q->tech_id > 0 && wo->tech_id != q->tech_id) {
            continue;
        }
        if (q->vehicle_id > 0 && wo->vehicle_id != q->vehicle_id) {
            continue;
        }
        if (!date_in_range(wo->opened, q->date_from, q->date_to)) {
            continue;
        }
        double amt = wo->labor_hours * wo->labor_rate + wo->parts_total;
        if (!amount_in_range(amt, q)) {
            continue;
        }
        out[w++] = tmp[i];
    }
    free(tmp);
    return w;
}

static int run_invoices(const ShopDB *db, const ShopSearchQuery *q, int *out, int max_out)
{
    int *tmp = calloc((size_t)db->invoice_count + 1, sizeof(int));
    if (!tmp) {
        return 0;
    }
    int n = shop_search_invoices(db, q->text, tmp, db->invoice_count);
    int w = 0;
    for (int i = 0; i < n && w < max_out; i++) {
        const Invoice *inv = &db->invoices[tmp[i]];
        if (q->status >= 0 && inv->status != q->status) {
            continue;
        }
        if (q->customer_id > 0 && inv->customer_id != q->customer_id) {
            continue;
        }
        if (!date_in_range(inv->issued, q->date_from, q->date_to)) {
            continue;
        }
        if (!amount_in_range(inv->total, q)) {
            continue;
        }
        out[w++] = tmp[i];
    }
    free(tmp);
    return w;
}

static int run_receipts(const ShopDB *db, const ShopSearchQuery *q, int *out, int max_out)
{
    int *tmp = calloc((size_t)db->receipt_count + 1, sizeof(int));
    if (!tmp) {
        return 0;
    }
    int n = shop_search_receipts(db, q->text, tmp, db->receipt_count);
    int w = 0;
    for (int i = 0; i < n && w < max_out; i++) {
        const Receipt *r = &db->receipts[tmp[i]];
        if (q->status >= 0 && r->method != q->status) {
            continue; /* status reused as pay method filter for receipts */
        }
        if (q->customer_id > 0 && r->customer_id != q->customer_id) {
            continue;
        }
        if (!date_in_range(r->paid_at, q->date_from, q->date_to)) {
            continue;
        }
        if (!amount_in_range(r->amount, q)) {
            continue;
        }
        out[w++] = tmp[i];
    }
    free(tmp);
    return w;
}

static int run_staff(const ShopDB *db, const ShopSearchQuery *q, int *out, int max_out)
{
    int w = 0;
    for (int i = 0; i < db->staff_count && w < max_out; i++) {
        const Staff *s = &db->staff[i];
        if (q->active_only && !s->active) {
            continue;
        }
        if (q->status >= 0 && s->role != q->status) {
            continue;
        }
        if (q->text[0]) {
            if (!strcasestr(s->name, q->text) &&
                !strcasestr(staff_role_name(s->role), q->text) &&
                !strcasestr(s->bay_or_desk, q->text)) {
                continue;
            }
        }
        out[w++] = i;
    }
    return w;
}

int shop_search_run(const ShopDB *db, const ShopSearchQuery *q, int *out, int max_out)
{
    if (!db || !q || !out || max_out <= 0) {
        return 0;
    }
    switch (q->entity) {
    case SEARCH_CUSTOMERS:
        return run_customers(db, q, out, max_out);
    case SEARCH_VEHICLES:
        return run_vehicles(db, q, out, max_out);
    case SEARCH_PARTS:
        return run_parts(db, q, out, max_out);
    case SEARCH_WORKORDERS:
        return run_wo(db, q, out, max_out);
    case SEARCH_INVOICES:
        return run_invoices(db, q, out, max_out);
    case SEARCH_RECEIPTS:
        return run_receipts(db, q, out, max_out);
    case SEARCH_STAFF:
        return run_staff(db, q, out, max_out);
    case SEARCH_ANY:
    default: {
        /* Prefer workorders for open-shop queries; else customers by text */
        if (q->status >= 0 || q->tech_id > 0 || q->date_from[0] || q->amount_min >= 0) {
            ShopSearchQuery qq = *q;
            qq.entity = SEARCH_WORKORDERS;
            return run_wo(db, &qq, out, max_out);
        }
        ShopSearchQuery qq = *q;
        qq.entity = SEARCH_CUSTOMERS;
        return run_customers(db, &qq, out, max_out);
    }
    }
}
