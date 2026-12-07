#include "platform.h"

#include "womodule.h"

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

bool shop_womodule_load(ShopDB *db)
{
    char path[320];
    snprintf(path, sizeof(path), "%s/wo_lines.txt", db->data_dir);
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
        if (db->wo_line_count >= SHOP_MAX_WO_LINES) {
            break;
        }
        WoLine *w = &db->wo_lines[db->wo_line_count++];
        memset(w, 0, sizeof(*w));
        w->id = atoi(f[0]);
        w->workorder_id = atoi(f[1]);
        w->kind = atoi(f[2]);
        w->part_id = atoi(f[3]);
        snprintf(w->sku, sizeof(w->sku), "%s", f[4]);
        snprintf(w->description, sizeof(w->description), "%s", f[5]);
        w->qty = atof(f[6]);
        w->unit_price = atof(f[7]);
        w->hours = (f[8] && f[8][0]) ? atof(f[8]) : 0.0;
        if (w->id >= db->next_wo_line_id) {
            db->next_wo_line_id = w->id + 1;
        }
    }
    fclose(fp);
    return true;
}

bool shop_womodule_write_lines(FILE *fp, ShopDB *db)
{
    fprintf(fp, "# id|workorder_id|kind|part_id|sku|description|qty|unit_price|hours\n");
    fprintf(fp, "# kind: 0=Labor 1=Part 2=Fee\n");
    for (int i = 0; i < db->wo_line_count; i++) {
        WoLine *w = &db->wo_lines[i];
        fprintf(fp, "%d|%d|%d|%d|%s|%s|%.2f|%.2f|%.2f\n",
                w->id, w->workorder_id, w->kind, w->part_id, w->sku,
                w->description, w->qty, w->unit_price, w->hours);
    }
    return true;
}

WoLine *shop_find_wo_line(ShopDB *db, int id)
{
    for (int i = 0; i < db->wo_line_count; i++) {
        if (db->wo_lines[i].id == id) {
            return &db->wo_lines[i];
        }
    }
    return NULL;
}

int shop_count_wo_lines(const ShopDB *db, int workorder_id)
{
    int n = 0;
    for (int i = 0; i < db->wo_line_count; i++) {
        if (db->wo_lines[i].workorder_id == workorder_id) {
            n++;
        }
    }
    return n;
}

int shop_list_wo_lines(const ShopDB *db, int workorder_id, int *out, int max_out)
{
    int n = 0;
    for (int i = 0; i < db->wo_line_count && n < max_out; i++) {
        if (db->wo_lines[i].workorder_id == workorder_id) {
            out[n++] = i;
        }
    }
    return n;
}

int shop_wo_add_line(ShopDB *db, const WoLine *line)
{
    if (!db || !line || db->wo_line_count >= SHOP_MAX_WO_LINES) {
        return -1;
    }
    if (!shop_find_workorder(db, line->workorder_id)) {
        return -1;
    }
    WoLine *w = &db->wo_lines[db->wo_line_count++];
    *w = *line;
    if (w->id <= 0) {
        w->id = db->next_wo_line_id++;
    } else if (w->id >= db->next_wo_line_id) {
        db->next_wo_line_id = w->id + 1;
    }
    db->dirty = true;
    shop_wo_sync_totals(db, w->workorder_id);
    return w->id;
}

bool shop_wo_delete_line(ShopDB *db, int line_id)
{
    for (int i = 0; i < db->wo_line_count; i++) {
        if (db->wo_lines[i].id == line_id) {
            int wo = db->wo_lines[i].workorder_id;
            memmove(&db->wo_lines[i], &db->wo_lines[i + 1],
                    (size_t)(db->wo_line_count - i - 1) * sizeof(WoLine));
            db->wo_line_count--;
            db->dirty = true;
            shop_wo_sync_totals(db, wo);
            return true;
        }
    }
    return false;
}

bool shop_wo_sync_totals(ShopDB *db, int workorder_id)
{
    WorkOrder *wo = shop_find_workorder(db, workorder_id);
    if (!wo) {
        return false;
    }
    double labor_h = 0.0, parts = 0.0;
    for (int i = 0; i < db->wo_line_count; i++) {
        WoLine *l = &db->wo_lines[i];
        if (l->workorder_id != workorder_id) {
            continue;
        }
        if (l->kind == WOLINE_LABOR) {
            labor_h += l->hours > 0 ? l->hours : l->qty;
        } else {
            parts += l->qty * l->unit_price;
        }
    }
    if (shop_count_wo_lines(db, workorder_id) > 0) {
        wo->labor_hours = labor_h;
        wo->parts_total = parts;
        db->dirty = true;
    }
    return true;
}

int shop_wo_ensure_lines(ShopDB *db, int workorder_id)
{
    WorkOrder *wo = shop_find_workorder(db, workorder_id);
    if (!wo) {
        return -1;
    }
    if (shop_count_wo_lines(db, workorder_id) > 0) {
        return shop_count_wo_lines(db, workorder_id);
    }
    int added = 0;
    if (wo->labor_hours > 0.0) {
        WoLine labor = {0};
        labor.workorder_id = workorder_id;
        labor.kind = WOLINE_LABOR;
        snprintf(labor.description, sizeof(labor.description), "Labor - %.140s", wo->description);
        labor.qty = 1.0;
        labor.hours = wo->labor_hours;
        labor.unit_price = wo->labor_rate;
        if (shop_wo_add_line(db, &labor) > 0) {
            added++;
        }
    }
    if (wo->parts_total > 0.0) {
        WoLine part = {0};
        part.workorder_id = workorder_id;
        part.kind = WOLINE_PART;
        snprintf(part.sku, sizeof(part.sku), "PARTS");
        snprintf(part.description, sizeof(part.description), "Parts package");
        part.qty = 1.0;
        part.unit_price = wo->parts_total;
        if (shop_wo_add_line(db, &part) > 0) {
            added++;
        }
    }
    if (added == 0) {
        WoLine fee = {0};
        fee.workorder_id = workorder_id;
        fee.kind = WOLINE_FEE;
        snprintf(fee.description, sizeof(fee.description), "%s",
                 wo->description[0] ? wo->description : "Shop service");
        fee.qty = 1.0;
        fee.unit_price = 0.0;
        shop_wo_add_line(db, &fee);
        added = 1;
    }
    return added;
}

int shop_wo_board(const ShopDB *db, int status_filter, int tech_filter,
                  int *out, int max_out)
{
    int n = 0;
    for (int i = 0; i < db->workorder_count && n < max_out; i++) {
        const WorkOrder *w = &db->workorders[i];
        if (status_filter >= 0 && w->status != status_filter) {
            continue;
        }
        if (tech_filter > 0 && w->tech_id != tech_filter) {
            continue;
        }
        out[n++] = i;
    }
    return n;
}

bool shop_wo_print_ticket(const ShopDB *db, int wo_id, const char *path)
{
    if (shop_print_workorder(db, wo_id, path)) {
        /* Append line items if present */
        FILE *fp = fopen(path, "a");
        if (!fp) {
            return true;
        }
        fprintf(fp, "\n--- Line Items ---\n");
        int idxs[64];
        int n = shop_list_wo_lines(db, wo_id, idxs, 64);
        if (n == 0) {
            fprintf(fp, "(none recorded)\n");
        }
        for (int i = 0; i < n; i++) {
            const WoLine *l = &db->wo_lines[idxs[i]];
            fprintf(fp, "  [%s] %-40.40s  qty=%.2f  $%.2f  hrs=%.2f\n",
                    wo_line_kind_name(l->kind), l->description,
                    l->qty, l->unit_price, l->hours);
        }
        char ts[32];
        today(ts, sizeof(ts));
        fprintf(fp, "Printed: %s\n", ts);
        fclose(fp);
        return true;
    }
    return false;
}
