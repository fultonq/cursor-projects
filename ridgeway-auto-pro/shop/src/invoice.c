#include "platform.h"

#include "invoice.h"
#include "womodule.h"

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

static void add_days(const char *from, int days, char *out, size_t n)
{
    struct tm tm = {0};
    if (sscanf(from, "%d-%d-%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday) != 3) {
        today(out, n);
        return;
    }
    tm.tm_year -= 1900;
    tm.tm_mon -= 1;
    tm.tm_mday += days;
    time_t t = mktime(&tm);
    shop_localtime(&t, &tm);
    strftime(out, n, "%Y-%m-%d", &tm);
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

bool shop_invoice_load(ShopDB *db)
{
    char path[320];
    snprintf(path, sizeof(path), "%s/invoices.txt", db->data_dir);
    FILE *fp = fopen(path, "r");
    if (fp) {
        char line[640];
        while (fgets(line, sizeof(line), fp)) {
            if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') {
                continue;
            }
            char *f[14] = {0};
            if (split_fields(line, f, 14) < 12) {
                continue;
            }
            if (db->invoice_count >= SHOP_MAX_INVOICES) {
                break;
            }
            Invoice *inv = &db->invoices[db->invoice_count++];
            memset(inv, 0, sizeof(*inv));
            inv->id = atoi(f[0]);
            snprintf(inv->number, sizeof(inv->number), "%s", f[1]);
            inv->customer_id = atoi(f[2]);
            inv->workorder_id = atoi(f[3]);
            inv->status = atoi(f[4]);
            snprintf(inv->issued, sizeof(inv->issued), "%s", f[5]);
            snprintf(inv->due, sizeof(inv->due), "%s", f[6]);
            inv->subtotal = atof(f[7]);
            inv->tax_rate = atof(f[8]);
            inv->tax = atof(f[9]);
            inv->total = atof(f[10]);
            inv->paid = atof(f[11]);
            if (f[12]) {
                snprintf(inv->notes, sizeof(inv->notes), "%s", f[12]);
            }
            if (inv->id >= db->next_invoice_id) {
                db->next_invoice_id = inv->id + 1;
            }
        }
        fclose(fp);
    }

    snprintf(path, sizeof(path), "%s/invoice_lines.txt", db->data_dir);
    fp = fopen(path, "r");
    if (!fp) {
        return true;
    }
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') {
            continue;
        }
        char *f[8] = {0};
        if (split_fields(line, f, 8) < 6) {
            continue;
        }
        if (db->invoice_line_count >= SHOP_MAX_INVOICE_LINES) {
            break;
        }
        InvoiceLine *l = &db->invoice_lines[db->invoice_line_count++];
        memset(l, 0, sizeof(*l));
        l->id = atoi(f[0]);
        l->invoice_id = atoi(f[1]);
        snprintf(l->sku, sizeof(l->sku), "%s", f[2]);
        snprintf(l->description, sizeof(l->description), "%s", f[3]);
        l->qty = atof(f[4]);
        l->unit_price = atof(f[5]);
        l->line_total = (f[6] && f[6][0]) ? atof(f[6]) : l->qty * l->unit_price;
        if (l->id >= db->next_invoice_line_id) {
            db->next_invoice_line_id = l->id + 1;
        }
    }
    fclose(fp);
    return true;
}

bool shop_invoice_write(FILE *fp, ShopDB *db)
{
    fprintf(fp, "# id|number|customer_id|workorder_id|status|issued|due|subtotal|tax_rate|tax|total|paid|notes\n");
    fprintf(fp, "# status: 0=Draft 1=Sent 2=Partial 3=Paid 4=Void\n");
    for (int i = 0; i < db->invoice_count; i++) {
        Invoice *inv = &db->invoices[i];
        fprintf(fp, "%d|%s|%d|%d|%d|%s|%s|%.2f|%.4f|%.2f|%.2f|%.2f|%s\n",
                inv->id, inv->number, inv->customer_id, inv->workorder_id, inv->status,
                inv->issued, inv->due, inv->subtotal, inv->tax_rate, inv->tax,
                inv->total, inv->paid, inv->notes);
    }
    return true;
}

bool shop_invoice_write_lines(FILE *fp, ShopDB *db)
{
    fprintf(fp, "# id|invoice_id|sku|description|qty|unit_price|line_total\n");
    for (int i = 0; i < db->invoice_line_count; i++) {
        InvoiceLine *l = &db->invoice_lines[i];
        fprintf(fp, "%d|%d|%s|%s|%.2f|%.2f|%.2f\n",
                l->id, l->invoice_id, l->sku, l->description,
                l->qty, l->unit_price, l->line_total);
    }
    return true;
}

Invoice *shop_find_invoice(ShopDB *db, int id)
{
    for (int i = 0; i < db->invoice_count; i++) {
        if (db->invoices[i].id == id) {
            return &db->invoices[i];
        }
    }
    return NULL;
}

Invoice *shop_find_invoice_by_number(ShopDB *db, const char *number)
{
    if (!number || !*number) {
        return NULL;
    }
    for (int i = 0; i < db->invoice_count; i++) {
        if (!strcasecmp(db->invoices[i].number, number)) {
            return &db->invoices[i];
        }
    }
    return NULL;
}

InvoiceLine *shop_find_invoice_line(ShopDB *db, int id)
{
    for (int i = 0; i < db->invoice_line_count; i++) {
        if (db->invoice_lines[i].id == id) {
            return &db->invoice_lines[i];
        }
    }
    return NULL;
}

int shop_invoice_add(ShopDB *db, const Invoice *inv)
{
    if (!db || !inv || db->invoice_count >= SHOP_MAX_INVOICES) {
        return -1;
    }
    Invoice *dst = &db->invoices[db->invoice_count++];
    *dst = *inv;
    if (dst->id <= 0) {
        dst->id = db->next_invoice_id++;
    } else if (dst->id >= db->next_invoice_id) {
        db->next_invoice_id = dst->id + 1;
    }
    if (!dst->number[0]) {
        snprintf(dst->number, sizeof(dst->number), "INV-%05d", dst->id);
    }
    if (!dst->issued[0]) {
        today(dst->issued, sizeof(dst->issued));
    }
    if (!dst->due[0]) {
        add_days(dst->issued, 30, dst->due, sizeof(dst->due));
    }
    db->dirty = true;
    return dst->id;
}

bool shop_invoice_update(ShopDB *db, int id, const Invoice *inv)
{
    Invoice *cur = shop_find_invoice(db, id);
    if (!cur || !inv) {
        return false;
    }
    int keep_id = cur->id;
    *cur = *inv;
    cur->id = keep_id;
    db->dirty = true;
    return true;
}

bool shop_invoice_delete(ShopDB *db, int id)
{
    for (int i = 0; i < db->invoice_count; i++) {
        if (db->invoices[i].id != id) {
            continue;
        }
        /* drop lines */
        for (int j = db->invoice_line_count - 1; j >= 0; j--) {
            if (db->invoice_lines[j].invoice_id == id) {
                memmove(&db->invoice_lines[j], &db->invoice_lines[j + 1],
                        (size_t)(db->invoice_line_count - j - 1) * sizeof(InvoiceLine));
                db->invoice_line_count--;
            }
        }
        memmove(&db->invoices[i], &db->invoices[i + 1],
                (size_t)(db->invoice_count - i - 1) * sizeof(Invoice));
        db->invoice_count--;
        db->dirty = true;
        return true;
    }
    return false;
}

int shop_invoice_add_line(ShopDB *db, const InvoiceLine *line)
{
    if (!db || !line || db->invoice_line_count >= SHOP_MAX_INVOICE_LINES) {
        return -1;
    }
    if (!shop_find_invoice(db, line->invoice_id)) {
        return -1;
    }
    InvoiceLine *dst = &db->invoice_lines[db->invoice_line_count++];
    *dst = *line;
    if (dst->id <= 0) {
        dst->id = db->next_invoice_line_id++;
    } else if (dst->id >= db->next_invoice_line_id) {
        db->next_invoice_line_id = dst->id + 1;
    }
    dst->line_total = dst->qty * dst->unit_price;
    db->dirty = true;
    shop_invoice_recalc(db, dst->invoice_id);
    return dst->id;
}

bool shop_invoice_delete_line(ShopDB *db, int line_id)
{
    for (int i = 0; i < db->invoice_line_count; i++) {
        if (db->invoice_lines[i].id == line_id) {
            int inv = db->invoice_lines[i].invoice_id;
            memmove(&db->invoice_lines[i], &db->invoice_lines[i + 1],
                    (size_t)(db->invoice_line_count - i - 1) * sizeof(InvoiceLine));
            db->invoice_line_count--;
            db->dirty = true;
            shop_invoice_recalc(db, inv);
            return true;
        }
    }
    return false;
}

int shop_invoice_list_lines(const ShopDB *db, int invoice_id, int *out, int max_out)
{
    int n = 0;
    for (int i = 0; i < db->invoice_line_count && n < max_out; i++) {
        if (db->invoice_lines[i].invoice_id == invoice_id) {
            out[n++] = i;
        }
    }
    return n;
}

void shop_invoice_recalc(ShopDB *db, int invoice_id)
{
    Invoice *inv = shop_find_invoice(db, invoice_id);
    if (!inv) {
        return;
    }
    double sub = 0.0;
    for (int i = 0; i < db->invoice_line_count; i++) {
        if (db->invoice_lines[i].invoice_id == invoice_id) {
            db->invoice_lines[i].line_total =
                db->invoice_lines[i].qty * db->invoice_lines[i].unit_price;
            sub += db->invoice_lines[i].line_total;
        }
    }
    inv->subtotal = sub;
    if (inv->tax_rate < 0) {
        inv->tax_rate = 0;
    }
    inv->tax = sub * inv->tax_rate;
    inv->total = inv->subtotal + inv->tax;
    if (inv->status != INV_VOID) {
        if (inv->paid <= 0.009) {
            /* keep draft/sent */
        } else if (inv->paid + 0.009 >= inv->total) {
            inv->status = INV_PAID;
            inv->paid = inv->total;
        } else {
            inv->status = INV_PARTIAL;
        }
    }
    db->dirty = true;
}

int shop_invoice_from_workorder(ShopDB *db, int wo_id, double tax_rate)
{
    WorkOrder *wo = shop_find_workorder(db, wo_id);
    if (!wo) {
        return -1;
    }
    /* prevent duplicate open invoices for same WO */
    for (int i = 0; i < db->invoice_count; i++) {
        if (db->invoices[i].workorder_id == wo_id &&
            db->invoices[i].status != INV_VOID) {
            return db->invoices[i].id;
        }
    }
    shop_wo_ensure_lines(db, wo_id);

    Invoice inv = {0};
    inv.customer_id = wo->customer_id;
    inv.workorder_id = wo_id;
    inv.status = INV_DRAFT;
    inv.tax_rate = tax_rate >= 0 ? tax_rate : 0.07;
    today(inv.issued, sizeof(inv.issued));
    add_days(inv.issued, 30, inv.due, sizeof(inv.due));
    snprintf(inv.notes, sizeof(inv.notes), "From WO #%d", wo_id);
    int id = shop_invoice_add(db, &inv);
    if (id < 0) {
        return -1;
    }

    int idxs[128];
    int n = shop_list_wo_lines(db, wo_id, idxs, 128);
    if (n > 0) {
        for (int i = 0; i < n; i++) {
            WoLine *wl = &db->wo_lines[idxs[i]];
            InvoiceLine line = {0};
            line.invoice_id = id;
            snprintf(line.sku, sizeof(line.sku), "%s",
                     wl->sku[0] ? wl->sku : wo_line_kind_name(wl->kind));
            snprintf(line.description, sizeof(line.description), "%s", wl->description);
            if (wl->kind == WOLINE_LABOR) {
                line.qty = wl->hours > 0 ? wl->hours : wl->qty;
                line.unit_price = wl->unit_price > 0 ? wl->unit_price : wo->labor_rate;
            } else {
                line.qty = wl->qty > 0 ? wl->qty : 1.0;
                line.unit_price = wl->unit_price;
            }
            shop_invoice_add_line(db, &line);
        }
    } else {
        InvoiceLine labor = {0};
        labor.invoice_id = id;
        snprintf(labor.sku, sizeof(labor.sku), "LABOR");
        snprintf(labor.description, sizeof(labor.description), "%s", wo->description);
        labor.qty = wo->labor_hours > 0 ? wo->labor_hours : 1.0;
        labor.unit_price = wo->labor_rate;
        shop_invoice_add_line(db, &labor);
        if (wo->parts_total > 0) {
            InvoiceLine parts = {0};
            parts.invoice_id = id;
            snprintf(parts.sku, sizeof(parts.sku), "PARTS");
            snprintf(parts.description, sizeof(parts.description), "Parts");
            parts.qty = 1.0;
            parts.unit_price = wo->parts_total;
            shop_invoice_add_line(db, &parts);
        }
    }
    shop_invoice_recalc(db, id);
    return id;
}

bool shop_invoice_set_status(ShopDB *db, int invoice_id, int status)
{
    Invoice *inv = shop_find_invoice(db, invoice_id);
    if (!inv || status < 0 || status >= INV_STATUS_COUNT) {
        return false;
    }
    inv->status = status;
    db->dirty = true;
    return true;
}

bool shop_invoice_print(const ShopDB *db, int invoice_id, const char *path)
{
    Invoice *inv = shop_find_invoice((ShopDB *)db, invoice_id);
    if (!inv) {
        return false;
    }
    FILE *fp = fopen(path, "w");
    if (!fp) {
        return false;
    }
    Customer *c = shop_find_customer((ShopDB *)db, inv->customer_id);
    fprintf(fp, "============================================================\n");
    fprintf(fp, "  RIDGEWAY AUTO PRO - INVOICE\n");
    fprintf(fp, "============================================================\n");
    fprintf(fp, "Invoice #: %s   (ID %d)\n", inv->number, inv->id);
    fprintf(fp, "Status:    %s\n", invoice_status_name(inv->status));
    fprintf(fp, "Issued:    %s    Due: %s\n", inv->issued, inv->due);
    if (inv->workorder_id) {
        fprintf(fp, "Work Order:#%d\n", inv->workorder_id);
    }
    fprintf(fp, "------------------------------------------------------------\n");
    fprintf(fp, "Bill To:   %s  (ID %d)\n", c ? c->name : "(unknown)", inv->customer_id);
    if (c) {
        fprintf(fp, "Phone:     %s\n", c->phone);
        fprintf(fp, "Address:   %s\n", c->address);
    }
    fprintf(fp, "------------------------------------------------------------\n");
    fprintf(fp, "%-8s %-40s %6s %10s %10s\n", "SKU", "DESCRIPTION", "QTY", "PRICE", "TOTAL");
    int idxs[128];
    int n = shop_invoice_list_lines(db, invoice_id, idxs, 128);
    for (int i = 0; i < n; i++) {
        const InvoiceLine *l = &db->invoice_lines[idxs[i]];
        fprintf(fp, "%-8.8s %-40.40s %6.2f %10.2f %10.2f\n",
                l->sku, l->description, l->qty, l->unit_price, l->line_total);
    }
    fprintf(fp, "------------------------------------------------------------\n");
    fprintf(fp, "Subtotal:  $%.2f\n", inv->subtotal);
    fprintf(fp, "Tax (%.2f%%): $%.2f\n", inv->tax_rate * 100.0, inv->tax);
    fprintf(fp, "TOTAL:     $%.2f\n", inv->total);
    fprintf(fp, "Paid:      $%.2f\n", inv->paid);
    fprintf(fp, "Balance:   $%.2f\n", inv->total - inv->paid);
    if (inv->notes[0]) {
        fprintf(fp, "Notes:     %s\n", inv->notes);
    }
    fprintf(fp, "============================================================\n");
    fclose(fp);
    return true;
}

int shop_count_invoice_status(const ShopDB *db, int status)
{
    int n = 0;
    for (int i = 0; i < db->invoice_count; i++) {
        if (db->invoices[i].status == status) {
            n++;
        }
    }
    return n;
}

int shop_search_invoices(const ShopDB *db, const char *q, int *out, int max_out)
{
    int n = 0;
    for (int i = 0; i < db->invoice_count && n < max_out; i++) {
        const Invoice *inv = &db->invoices[i];
        char idbuf[16];
        snprintf(idbuf, sizeof(idbuf), "%d", inv->id);
        if (match_ci(inv->number, q) || match_ci(idbuf, q) ||
            match_ci(invoice_status_name(inv->status), q) ||
            match_ci(inv->notes, q) || match_ci(inv->issued, q)) {
            out[n++] = i;
        }
    }
    return n;
}
