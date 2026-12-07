#include "platform.h"

#include "receipt.h"
#include "invoice.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

static void today(char *buf, size_t n)
{
    time_t now = time(NULL);
    struct tm tm;
    shop_localtime(&now, &tm);
    strftime(buf, n, "%Y-%m-%d", &tm);
}

static int split_fields(char *line, char **fields, int max_fields)
{
    int n = 0;
    char *p = line;
    while (n < max_fields) {
        fields[n++] = p;
        char *bar = strchr(p, '|');
        if (!bar) {
            break;
        }
        *bar = '\0';
        p = bar + 1;
    }
    size_t len = strlen(fields[n - 1]);
    while (len > 0 && (fields[n - 1][len - 1] == '\n' || fields[n - 1][len - 1] == '\r')) {
        fields[n - 1][--len] = '\0';
    }
    return n;
}

static bool match_ci(const char *hay, const char *needle)
{
    if (!needle || !*needle) {
        return true;
    }
    if (!hay) {
        return false;
    }
    size_t nlen = strlen(needle);
    for (const char *h = hay; *h; h++) {
        size_t i = 0;
        while (i < nlen && h[i] &&
               tolower((unsigned char)h[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) {
            return true;
        }
    }
    return false;
}

bool shop_receipt_load(ShopDB *db)
{
    char path[320];
    snprintf(path, sizeof(path), "%s/receipts.txt", db->data_dir);
    FILE *fp = fopen(path, "r");
    if (!fp) {
        return true;
    }
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') {
            continue;
        }
        char *f[10] = {0};
        if (split_fields(line, f, 10) < 8) {
            continue;
        }
        if (db->receipt_count >= SHOP_MAX_RECEIPTS) {
            break;
        }
        Receipt *r = &db->receipts[db->receipt_count++];
        memset(r, 0, sizeof(*r));
        r->id = atoi(f[0]);
        snprintf(r->number, sizeof(r->number), "%s", f[1]);
        r->invoice_id = atoi(f[2]);
        r->customer_id = atoi(f[3]);
        r->method = atoi(f[4]);
        r->amount = atof(f[5]);
        snprintf(r->paid_at, sizeof(r->paid_at), "%s", f[6]);
        r->cashier_id = atoi(f[7]);
        if (f[8]) {
            snprintf(r->notes, sizeof(r->notes), "%s", f[8]);
        }
        if (r->id >= db->next_receipt_id) {
            db->next_receipt_id = r->id + 1;
        }
    }
    fclose(fp);
    return true;
}

bool shop_receipt_write(FILE *fp, ShopDB *db)
{
    fprintf(fp, "# id|number|invoice_id|customer_id|method|amount|paid_at|cashier_id|notes\n");
    fprintf(fp, "# method: 0=Cash 1=Card 2=Check 3=Other\n");
    for (int i = 0; i < db->receipt_count; i++) {
        Receipt *r = &db->receipts[i];
        fprintf(fp, "%d|%s|%d|%d|%d|%.2f|%s|%d|%s\n",
                r->id, r->number, r->invoice_id, r->customer_id, r->method,
                r->amount, r->paid_at, r->cashier_id, r->notes);
    }
    return true;
}

Receipt *shop_find_receipt(ShopDB *db, int id)
{
    for (int i = 0; i < db->receipt_count; i++) {
        if (db->receipts[i].id == id) {
            return &db->receipts[i];
        }
    }
    return NULL;
}

Receipt *shop_find_receipt_by_number(ShopDB *db, const char *number)
{
    if (!number || !*number) {
        return NULL;
    }
    for (int i = 0; i < db->receipt_count; i++) {
        if (!strcasecmp(db->receipts[i].number, number)) {
            return &db->receipts[i];
        }
    }
    return NULL;
}

int shop_receipt_add(ShopDB *db, const Receipt *r)
{
    if (!db || !r || db->receipt_count >= SHOP_MAX_RECEIPTS) {
        return -1;
    }
    Receipt *dst = &db->receipts[db->receipt_count++];
    *dst = *r;
    if (dst->id <= 0) {
        dst->id = db->next_receipt_id++;
    } else if (dst->id >= db->next_receipt_id) {
        db->next_receipt_id = dst->id + 1;
    }
    if (!dst->number[0]) {
        snprintf(dst->number, sizeof(dst->number), "RCP-%05d", dst->id);
    }
    if (!dst->paid_at[0]) {
        today(dst->paid_at, sizeof(dst->paid_at));
    }
    db->dirty = true;
    return dst->id;
}

bool shop_receipt_delete(ShopDB *db, int id)
{
    for (int i = 0; i < db->receipt_count; i++) {
        if (db->receipts[i].id == id) {
            memmove(&db->receipts[i], &db->receipts[i + 1],
                    (size_t)(db->receipt_count - i - 1) * sizeof(Receipt));
            db->receipt_count--;
            db->dirty = true;
            return true;
        }
    }
    return false;
}

int shop_receipt_pay_invoice(ShopDB *db, int invoice_id, double amount,
                             int method, int cashier_id, const char *notes)
{
    Invoice *inv = shop_find_invoice(db, invoice_id);
    if (!inv || inv->status == INV_VOID) {
        return -1;
    }
    if (amount <= 0.0) {
        return -1;
    }
    double balance = inv->total - inv->paid;
    if (amount > balance + 0.009) {
        amount = balance;
    }
    Receipt r = {0};
    r.invoice_id = invoice_id;
    r.customer_id = inv->customer_id;
    r.method = method;
    r.amount = amount;
    r.cashier_id = cashier_id;
    if (notes) {
        snprintf(r.notes, sizeof(r.notes), "%s", notes);
    }
    int rid = shop_receipt_add(db, &r);
    if (rid < 0) {
        return -1;
    }
    inv->paid += amount;
    shop_invoice_recalc(db, invoice_id);
    if (inv->status == INV_DRAFT) {
        inv->status = (inv->paid + 0.009 >= inv->total) ? INV_PAID : INV_PARTIAL;
    }
    return rid;
}

bool shop_receipt_print(const ShopDB *db, int receipt_id, const char *path)
{
    Receipt *r = shop_find_receipt((ShopDB *)db, receipt_id);
    if (!r) {
        return false;
    }
    FILE *fp = fopen(path, "w");
    if (!fp) {
        return false;
    }
    Customer *c = shop_find_customer((ShopDB *)db, r->customer_id);
    Staff *cashier = r->cashier_id ? shop_find_staff((ShopDB *)db, r->cashier_id) : NULL;
    Invoice *inv = r->invoice_id ? shop_find_invoice((ShopDB *)db, r->invoice_id) : NULL;

    fprintf(fp, "========================================\n");
    fprintf(fp, "  RIDGEWAY AUTO PRO - RECEIPT\n");
    fprintf(fp, "========================================\n");
    fprintf(fp, "Receipt #: %s\n", r->number);
    fprintf(fp, "Date:      %s\n", r->paid_at);
    fprintf(fp, "Customer:  %s\n", c ? c->name : "(walk-in)");
    if (inv) {
        fprintf(fp, "Invoice:   %s\n", inv->number);
    }
    fprintf(fp, "----------------------------------------\n");
    fprintf(fp, "Amount:    $%.2f\n", r->amount);
    fprintf(fp, "Method:    %s\n", pay_method_name(r->method));
    fprintf(fp, "Cashier:   %s\n", cashier ? cashier->name : "(counter)");
    if (inv) {
        fprintf(fp, "Inv Total: $%.2f\n", inv->total);
        fprintf(fp, "Inv Paid:  $%.2f\n", inv->paid);
        fprintf(fp, "Balance:   $%.2f\n", inv->total - inv->paid);
    }
    if (r->notes[0]) {
        fprintf(fp, "Notes:     %s\n", r->notes);
    }
    fprintf(fp, "========================================\n");
    fprintf(fp, "Thank you for choosing Ridgeway Auto.\n");
    fclose(fp);
    return true;
}

int shop_search_receipts(const ShopDB *db, const char *q, int *out, int max_out)
{
    int n = 0;
    for (int i = 0; i < db->receipt_count && n < max_out; i++) {
        const Receipt *r = &db->receipts[i];
        char idbuf[16];
        snprintf(idbuf, sizeof(idbuf), "%d", r->id);
        if (match_ci(r->number, q) || match_ci(idbuf, q) ||
            match_ci(pay_method_name(r->method), q) ||
            match_ci(r->paid_at, q) || match_ci(r->notes, q)) {
            out[n++] = i;
        }
    }
    return n;
}
