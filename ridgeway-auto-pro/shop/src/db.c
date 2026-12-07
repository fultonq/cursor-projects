#include "platform.h"

#include "db.h"
#include "invoice.h"
#include "receipt.h"
#include "womodule.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

const char *staff_role_name(int role)
{
    static const char *n[] = {"Technician", "Parts Sales", "Customer Svc"};
    if (role < 0 || role >= ROLE_COUNT) {
        return "Unknown";
    }
    return n[role];
}

const char *vehicle_status_name(int status)
{
    static const char *n[] = {"On Lot", "Sold", "In Shop", "Hold"};
    if (status < 0 || status >= VEH_STATUS_COUNT) {
        return "Unknown";
    }
    return n[status];
}

const char *wo_status_name(int status)
{
    static const char *n[] = {
        "Open", "In Progress", "Waiting Parts", "Ready", "Closed"
    };
    if (status < 0 || status >= WO_STATUS_COUNT) {
        return "Unknown";
    }
    return n[status];
}

const char *wo_line_kind_name(int kind)
{
    static const char *n[] = {"Labor", "Part", "Fee"};
    if (kind < 0 || kind >= WOLINE_KIND_COUNT) {
        return "Unknown";
    }
    return n[kind];
}

const char *invoice_status_name(int status)
{
    static const char *n[] = {"Draft", "Sent", "Partial", "Paid", "Void"};
    if (status < 0 || status >= INV_STATUS_COUNT) {
        return "Unknown";
    }
    return n[status];
}

const char *pay_method_name(int method)
{
    static const char *n[] = {"Cash", "Card", "Check", "Other"};
    if (method < 0 || method >= PAY_METHOD_COUNT) {
        return "Unknown";
    }
    return n[method];
}

bool pay_method_parse(const char *s, int *out_method)
{
    if (!s || !out_method) {
        return false;
    }
    if (isdigit((unsigned char)s[0])) {
        int m = atoi(s);
        if (m < 0 || m >= PAY_METHOD_COUNT) {
            return false;
        }
        *out_method = m;
        return true;
    }
    if (!strcasecmp(s, "cash")) {
        *out_method = PAY_CASH;
        return true;
    }
    if (!strcasecmp(s, "card") || !strcasecmp(s, "credit") || !strcasecmp(s, "debit")) {
        *out_method = PAY_CARD;
        return true;
    }
    if (!strcasecmp(s, "check") || !strcasecmp(s, "cheque")) {
        *out_method = PAY_CHECK;
        return true;
    }
    if (!strcasecmp(s, "other")) {
        *out_method = PAY_OTHER;
        return true;
    }
    return false;
}

static void trim(char *s)
{
    if (!s) {
        return;
    }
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

static bool match_ci(const char *hay, const char *needle)
{
    if (!needle || !*needle) {
        return true;
    }
    if (!hay) {
        return false;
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
    for (int i = 0; i < n; i++) {
        trim(fields[i]);
    }
    return n;
}

static void path_join(char *out, size_t n, const char *dir, const char *file)
{
    snprintf(out, n, "%s/%s", dir, file);
}

static FILE *open_data(const char *dir, const char *file, const char *mode)
{
    char path[320];
    path_join(path, sizeof(path), dir, file);
    return fopen(path, mode);
}

void shop_db_init_empty(ShopDB *db, const char *data_dir)
{
    memset(db, 0, sizeof(*db));
    snprintf(db->data_dir, sizeof(db->data_dir), "%s", data_dir ? data_dir : "shop/data");
    db->next_customer_id = 1;
    db->next_vehicle_id = 1;
    db->next_part_id = 1;
    db->next_workorder_id = 1;
    db->next_staff_id = 1;
    db->next_wo_line_id = 1;
    db->next_invoice_id = 1;
    db->next_invoice_line_id = 1;
    db->next_receipt_id = 1;
    db->backup_keep = 5;
    db->last_error[0] = '\0';
}

const char *shop_db_last_error(const ShopDB *db)
{
    return db && db->last_error[0] ? db->last_error : "";
}

static void set_err(ShopDB *db, const char *msg)
{
    if (!db) {
        return;
    }
    snprintf(db->last_error, sizeof(db->last_error), "%s", msg ? msg : "");
}

static bool ensure_dir(const char *dir)
{
    struct stat st;
    if (stat(dir, &st) == 0) {
        return S_ISDIR(st.st_mode);
    }
    return mkdir(dir, 0755) == 0 || errno == EEXIST;
}

static bool load_customers(ShopDB *db)
{
    FILE *fp = open_data(db->data_dir, "customers.txt", "r");
    if (!fp) {
        return true; /* missing ok on first run */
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
        if (db->customer_count >= SHOP_MAX_CUSTOMERS) {
            break;
        }
        Customer *c = &db->customers[db->customer_count++];
        memset(c, 0, sizeof(*c));
        c->id = atoi(f[0]);
        snprintf(c->name, sizeof(c->name), "%s", f[1]);
        snprintf(c->phone, sizeof(c->phone), "%s", f[2]);
        snprintf(c->email, sizeof(c->email), "%s", f[3]);
        snprintf(c->address, sizeof(c->address), "%s", f[4]);
        snprintf(c->notes, sizeof(c->notes), "%s", f[5]);
        c->active = f[6] ? (atoi(f[6]) != 0) : true;
        if (c->id >= db->next_customer_id) {
            db->next_customer_id = c->id + 1;
        }
    }
    fclose(fp);
    return true;
}

static bool load_vehicles(ShopDB *db)
{
    FILE *fp = open_data(db->data_dir, "vehicles.txt", "r");
    if (!fp) {
        return true;
    }
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') {
            continue;
        }
        char *f[12] = {0};
        if (split_fields(line, f, 12) < 10) {
            continue;
        }
        if (db->vehicle_count >= SHOP_MAX_VEHICLES) {
            break;
        }
        Vehicle *v = &db->vehicles[db->vehicle_count++];
        memset(v, 0, sizeof(*v));
        v->id = atoi(f[0]);
        snprintf(v->vin, sizeof(v->vin), "%s", f[1]);
        v->year = atoi(f[2]);
        snprintf(v->make, sizeof(v->make), "%s", f[3]);
        snprintf(v->model, sizeof(v->model), "%s", f[4]);
        snprintf(v->color, sizeof(v->color), "%s", f[5]);
        v->mileage = atoi(f[6]);
        v->price = atof(f[7]);
        v->status = atoi(f[8]);
        v->customer_id = atoi(f[9]);
        if (f[10]) {
            snprintf(v->notes, sizeof(v->notes), "%s", f[10]);
        }
        if (v->id >= db->next_vehicle_id) {
            db->next_vehicle_id = v->id + 1;
        }
    }
    fclose(fp);
    return true;
}

static bool load_parts(ShopDB *db)
{
    FILE *fp = open_data(db->data_dir, "parts.txt", "r");
    if (!fp) {
        return true;
    }
    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') {
            continue;
        }
        char *f[12] = {0};
        if (split_fields(line, f, 12) < 9) {
            continue;
        }
        if (db->part_count >= SHOP_MAX_PARTS) {
            break;
        }
        Part *p = &db->parts[db->part_count++];
        memset(p, 0, sizeof(*p));
        p->id = atoi(f[0]);
        snprintf(p->sku, sizeof(p->sku), "%s", f[1]);
        snprintf(p->name, sizeof(p->name), "%s", f[2]);
        snprintf(p->category, sizeof(p->category), "%s", f[3]);
        p->qty = atoi(f[4]);
        p->reorder_at = atoi(f[5]);
        p->cost = atof(f[6]);
        p->price = atof(f[7]);
        snprintf(p->location, sizeof(p->location), "%s", f[8]);
        p->active = f[9] ? (atoi(f[9]) != 0) : true;
        if (p->id >= db->next_part_id) {
            db->next_part_id = p->id + 1;
        }
    }
    fclose(fp);
    return true;
}

static bool load_workorders(ShopDB *db)
{
    FILE *fp = open_data(db->data_dir, "workorders.txt", "r");
    if (!fp) {
        return true;
    }
    char line[640];
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') {
            continue;
        }
        char *f[14] = {0};
        if (split_fields(line, f, 14) < 12) {
            continue;
        }
        if (db->workorder_count >= SHOP_MAX_WORKORDERS) {
            break;
        }
        WorkOrder *w = &db->workorders[db->workorder_count++];
        memset(w, 0, sizeof(*w));
        w->id = atoi(f[0]);
        w->customer_id = atoi(f[1]);
        w->vehicle_id = atoi(f[2]);
        w->tech_id = atoi(f[3]);
        w->cs_id = atoi(f[4]);
        w->status = atoi(f[5]);
        snprintf(w->opened, sizeof(w->opened), "%s", f[6]);
        snprintf(w->closed, sizeof(w->closed), "%s", f[7]);
        snprintf(w->description, sizeof(w->description), "%s", f[8]);
        w->labor_hours = atof(f[9]);
        w->labor_rate = atof(f[10]);
        w->parts_total = atof(f[11]);
        if (w->id >= db->next_workorder_id) {
            db->next_workorder_id = w->id + 1;
        }
    }
    fclose(fp);
    return true;
}

static bool load_staff(ShopDB *db)
{
    FILE *fp = open_data(db->data_dir, "staff.txt", "r");
    if (!fp) {
        return true;
    }
    char line[320];
    while (fgets(line, sizeof(line), fp)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') {
            continue;
        }
        char *f[8] = {0};
        if (split_fields(line, f, 8) < 5) {
            continue;
        }
        if (db->staff_count >= SHOP_MAX_STAFF) {
            break;
        }
        Staff *s = &db->staff[db->staff_count++];
        memset(s, 0, sizeof(*s));
        s->id = atoi(f[0]);
        snprintf(s->name, sizeof(s->name), "%s", f[1]);
        s->role = atoi(f[2]);
        snprintf(s->phone, sizeof(s->phone), "%s", f[3]);
        snprintf(s->bay_or_desk, sizeof(s->bay_or_desk), "%s", f[4]);
        s->active = f[5] ? (atoi(f[5]) != 0) : true;
        if (s->id >= db->next_staff_id) {
            db->next_staff_id = s->id + 1;
        }
    }
    fclose(fp);
    return true;
}

bool shop_db_load(ShopDB *db, const char *data_dir)
{
    shop_db_init_empty(db, data_dir);
    if (!ensure_dir(db->data_dir)) {
        set_err(db, "Cannot create/open data directory");
        return false;
    }
    if (!(load_staff(db) && load_customers(db) && load_vehicles(db) &&
          load_parts(db) && load_workorders(db) &&
          shop_womodule_load(db) && shop_invoice_load(db) && shop_receipt_load(db))) {
        set_err(db, "Failed loading one or more tables");
        return false;
    }
    set_err(db, "");
    return true;
}

static bool copy_file(const char *src, const char *dst)
{
    FILE *in = fopen(src, "rb");
    if (!in) {
        return false;
    }
    FILE *out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return false;
    }
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            fclose(in);
            fclose(out);
            return false;
        }
    }
    fclose(in);
    fclose(out);
    return true;
}

static void rotate_backups(const char *backup_dir, const char *base, int keep)
{
    if (keep <= 0) {
        return;
    }
    char path[400], older[400];
    snprintf(path, sizeof(path), "%s/%s.%d", backup_dir, base, keep);
    remove(path);
    for (int i = keep - 1; i >= 1; i--) {
        snprintf(path, sizeof(path), "%s/%s.%d", backup_dir, base, i);
        snprintf(older, sizeof(older), "%s/%s.%d", backup_dir, base, i + 1);
        rename(path, older);
    }
}

static bool backup_table(ShopDB *db, const char *name)
{
    if (db->backup_keep <= 0) {
        return true;
    }
    char backup_dir[300];
    snprintf(backup_dir, sizeof(backup_dir), "%s/backup", db->data_dir);
    if (!ensure_dir(backup_dir)) {
        return false;
    }
    char src[320], dst[360];
    path_join(src, sizeof(src), db->data_dir, name);
    struct stat st;
    if (stat(src, &st) != 0) {
        return true; /* nothing to back up yet */
    }
    rotate_backups(backup_dir, name, db->backup_keep);
    snprintf(dst, sizeof(dst), "%s/%s.1", backup_dir, name);
    return copy_file(src, dst);
}

static bool atomic_write_table(ShopDB *db, const char *name,
                               bool (*writer)(FILE *, ShopDB *))
{
    char tmp[340], finalp[320];
    path_join(finalp, sizeof(finalp), db->data_dir, name);
    snprintf(tmp, sizeof(tmp), "%s.tmp", finalp);
    FILE *fp = fopen(tmp, "w");
    if (!fp) {
        set_err(db, "Cannot open temp file for save");
        return false;
    }
    if (!writer(fp, db)) {
        fclose(fp);
        remove(tmp);
        set_err(db, "Write failed");
        return false;
    }
    if (fflush(fp) != 0) {
        fclose(fp);
        remove(tmp);
        set_err(db, "Flush failed");
        return false;
    }
    fclose(fp);
    backup_table(db, name);
    if (rename(tmp, finalp) != 0) {
        set_err(db, "Atomic rename failed");
        remove(tmp);
        return false;
    }
    return true;
}

static bool write_customers(FILE *fp, ShopDB *db)
{
    fprintf(fp, "# id|name|phone|email|address|notes|active\n");
    for (int i = 0; i < db->customer_count; i++) {
        Customer *c = &db->customers[i];
        fprintf(fp, "%d|%s|%s|%s|%s|%s|%d\n",
                c->id, c->name, c->phone, c->email, c->address, c->notes,
                c->active ? 1 : 0);
    }
    return true;
}

static bool write_vehicles(FILE *fp, ShopDB *db)
{
    fprintf(fp, "# id|vin|year|make|model|color|mileage|price|status|customer_id|notes\n");
    for (int i = 0; i < db->vehicle_count; i++) {
        Vehicle *v = &db->vehicles[i];
        fprintf(fp, "%d|%s|%d|%s|%s|%s|%d|%.2f|%d|%d|%s\n",
                v->id, v->vin, v->year, v->make, v->model, v->color,
                v->mileage, v->price, v->status, v->customer_id, v->notes);
    }
    return true;
}

static bool write_parts(FILE *fp, ShopDB *db)
{
    fprintf(fp, "# id|sku|name|category|qty|reorder_at|cost|price|location|active\n");
    for (int i = 0; i < db->part_count; i++) {
        Part *p = &db->parts[i];
        fprintf(fp, "%d|%s|%s|%s|%d|%d|%.2f|%.2f|%s|%d\n",
                p->id, p->sku, p->name, p->category, p->qty, p->reorder_at,
                p->cost, p->price, p->location, p->active ? 1 : 0);
    }
    return true;
}

static bool write_workorders(FILE *fp, ShopDB *db)
{
    fprintf(fp, "# id|customer_id|vehicle_id|tech_id|cs_id|status|opened|closed|description|labor_hours|labor_rate|parts_total\n");
    for (int i = 0; i < db->workorder_count; i++) {
        WorkOrder *w = &db->workorders[i];
        fprintf(fp, "%d|%d|%d|%d|%d|%d|%s|%s|%s|%.2f|%.2f|%.2f\n",
                w->id, w->customer_id, w->vehicle_id, w->tech_id, w->cs_id,
                w->status, w->opened, w->closed, w->description,
                w->labor_hours, w->labor_rate, w->parts_total);
    }
    return true;
}

static bool write_staff(FILE *fp, ShopDB *db)
{
    fprintf(fp, "# id|name|role|phone|bay_or_desk|active\n");
    fprintf(fp, "# role: 0=Technician 1=Parts Sales 2=Customer Svc\n");
    for (int i = 0; i < db->staff_count; i++) {
        Staff *s = &db->staff[i];
        fprintf(fp, "%d|%s|%d|%s|%s|%d\n",
                s->id, s->name, s->role, s->phone, s->bay_or_desk,
                s->active ? 1 : 0);
    }
    return true;
}

bool shop_db_save(ShopDB *db)
{
    if (!ensure_dir(db->data_dir)) {
        set_err(db, "Cannot create data directory");
        return false;
    }
    if (!atomic_write_table(db, "customers.txt", write_customers) ||
        !atomic_write_table(db, "vehicles.txt", write_vehicles) ||
        !atomic_write_table(db, "parts.txt", write_parts) ||
        !atomic_write_table(db, "workorders.txt", write_workorders) ||
        !atomic_write_table(db, "staff.txt", write_staff) ||
        !atomic_write_table(db, "wo_lines.txt", shop_womodule_write_lines) ||
        !atomic_write_table(db, "invoices.txt", shop_invoice_write) ||
        !atomic_write_table(db, "invoice_lines.txt", shop_invoice_write_lines) ||
        !atomic_write_table(db, "receipts.txt", shop_receipt_write)) {
        return false;
    }
    db->dirty = false;
    set_err(db, "");
    return true;
}

bool shop_db_backup_now(ShopDB *db, char *out_path, size_t out_len)
{
    char stamp[32];
    time_t now = time(NULL);
    struct tm tm;
    shop_localtime(&now, &tm);
    strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tm);
    char dir[320];
    snprintf(dir, sizeof(dir), "%s/backup/snap-%s", db->data_dir, stamp);
    if (!ensure_dir(db->data_dir)) {
        return false;
    }
    char backup_root[300];
    snprintf(backup_root, sizeof(backup_root), "%s/backup", db->data_dir);
    if (!ensure_dir(backup_root) || !ensure_dir(dir)) {
        set_err(db, "Cannot create snapshot directory");
        return false;
    }
    const char *files[] = {
        "customers.txt", "vehicles.txt", "parts.txt", "workorders.txt", "staff.txt",
        "wo_lines.txt", "invoices.txt", "invoice_lines.txt", "receipts.txt", NULL
    };
    for (int i = 0; files[i]; i++) {
        char src[340], dst[400];
        path_join(src, sizeof(src), db->data_dir, files[i]);
        snprintf(dst, sizeof(dst), "%s/%s", dir, files[i]);
        struct stat st;
        if (stat(src, &st) == 0) {
            if (!copy_file(src, dst)) {
                set_err(db, "Snapshot copy failed");
                return false;
            }
        }
    }
    if (out_path && out_len) {
        snprintf(out_path, out_len, "%s", dir);
    }
    return true;
}

bool shop_export_daily_report(const ShopDB *db, const char *path)
{
    FILE *fp = fopen(path, "w");
    if (!fp) {
        return false;
    }
    time_t now = time(NULL);
    struct tm tm;
    shop_localtime(&now, &tm);
    char ts[32];
    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M", &tm);
    fprintf(fp, "RIDGEWAY AUTO PRO - Daily Operations Report\n");
    fprintf(fp, "Generated: %s\n\n", ts);
    fprintf(fp, "Staff: %d tech / %d parts / %d CS\n",
            shop_count_staff_role(db, ROLE_TECH),
            shop_count_staff_role(db, ROLE_PARTS),
            shop_count_staff_role(db, ROLE_CS));
    fprintf(fp, "Customers: %d\n", db->customer_count);
    fprintf(fp, "Vehicles on lot: %d | in shop: %d | sold: %d | hold: %d\n",
            shop_count_vehicles_status(db, VEH_ON_LOT),
            shop_count_vehicles_status(db, VEH_IN_SHOP),
            shop_count_vehicles_status(db, VEH_SOLD),
            shop_count_vehicles_status(db, VEH_HOLD));
    fprintf(fp, "Parts SKUs: %d | low stock: %d\n",
            db->part_count, shop_count_low_stock(db));
    fprintf(fp, "Work orders open/in-progress/waiting/ready/closed: %d/%d/%d/%d/%d\n\n",
            shop_count_wo_status(db, WO_OPEN),
            shop_count_wo_status(db, WO_IN_PROGRESS),
            shop_count_wo_status(db, WO_WAITING_PARTS),
            shop_count_wo_status(db, WO_READY),
            shop_count_wo_status(db, WO_CLOSED));

    fprintf(fp, "=== Open / Active Work Orders ===\n");
    for (int i = 0; i < db->workorder_count; i++) {
        const WorkOrder *w = &db->workorders[i];
        if (w->status == WO_CLOSED) {
            continue;
        }
        const Customer *c = NULL;
        for (int j = 0; j < db->customer_count; j++) {
            if (db->customers[j].id == w->customer_id) {
                c = &db->customers[j];
                break;
            }
        }
        fprintf(fp, "WO#%d [%s] cust=%s tech=#%d  $%.2f  %s\n",
                w->id, wo_status_name(w->status),
                c ? c->name : "?", w->tech_id,
                w->labor_hours * w->labor_rate + w->parts_total,
                w->description);
    }
    fprintf(fp, "\n=== Low Stock ===\n");
    for (int i = 0; i < db->part_count; i++) {
        const Part *p = &db->parts[i];
        if (p->active && p->qty <= p->reorder_at) {
            fprintf(fp, "%s  qty=%d reorder=%d  bin=%s\n",
                    p->sku, p->qty, p->reorder_at, p->location);
        }
    }
    fclose(fp);
    return true;
}

bool shop_print_workorder(const ShopDB *db, int wo_id, const char *path)
{
    WorkOrder *w = shop_find_workorder((ShopDB *)db, wo_id);
    if (!w) {
        return false;
    }
    FILE *fp = fopen(path, "w");
    if (!fp) {
        return false;
    }
    Customer *c = shop_find_customer((ShopDB *)db, w->customer_id);
    Vehicle *v = w->vehicle_id ? shop_find_vehicle((ShopDB *)db, w->vehicle_id) : NULL;
    Staff *t = w->tech_id ? shop_find_staff((ShopDB *)db, w->tech_id) : NULL;
    Staff *cs = w->cs_id ? shop_find_staff((ShopDB *)db, w->cs_id) : NULL;
    double labor = w->labor_hours * w->labor_rate;
    double total = labor + w->parts_total;

    fprintf(fp, "============================================================\n");
    fprintf(fp, "  RIDGEWAY AUTO REPAIR & SALES - WORK ORDER TICKET\n");
    fprintf(fp, "============================================================\n");
    fprintf(fp, "WO #:      %d\n", w->id);
    fprintf(fp, "Status:    %s\n", wo_status_name(w->status));
    fprintf(fp, "Opened:    %s\n", w->opened);
    if (w->closed[0]) {
        fprintf(fp, "Closed:    %s\n", w->closed);
    }
    fprintf(fp, "------------------------------------------------------------\n");
    fprintf(fp, "Customer:  %s  (ID %d)\n", c ? c->name : "(unknown)", w->customer_id);
    if (c) {
        fprintf(fp, "Phone:     %s\n", c->phone);
    }
    if (v) {
        fprintf(fp, "Vehicle:   %d %s %s  VIN %s\n", v->year, v->make, v->model, v->vin);
    } else {
        fprintf(fp, "Vehicle:   (not linked)\n");
    }
    fprintf(fp, "Tech:      %s\n", t ? t->name : "(unassigned)");
    fprintf(fp, "CS Desk:   %s\n", cs ? cs->name : "(none)");
    fprintf(fp, "------------------------------------------------------------\n");
    fprintf(fp, "Complaint / Work:\n  %s\n\n", w->description);
    fprintf(fp, "Labor:     %.2f hrs x $%.2f = $%.2f\n",
            w->labor_hours, w->labor_rate, labor);
    fprintf(fp, "Parts:     $%.2f\n", w->parts_total);
    fprintf(fp, "TOTAL:     $%.2f\n", total);
    fprintf(fp, "============================================================\n");
    fprintf(fp, "Customer signature: ______________________  Date: ________\n");
    fclose(fp);
    return true;
}

Customer *shop_find_customer(ShopDB *db, int id)
{
    for (int i = 0; i < db->customer_count; i++) {
        if (db->customers[i].id == id) {
            return &db->customers[i];
        }
    }
    return NULL;
}

Vehicle *shop_find_vehicle(ShopDB *db, int id)
{
    for (int i = 0; i < db->vehicle_count; i++) {
        if (db->vehicles[i].id == id) {
            return &db->vehicles[i];
        }
    }
    return NULL;
}

Part *shop_find_part(ShopDB *db, int id)
{
    for (int i = 0; i < db->part_count; i++) {
        if (db->parts[i].id == id) {
            return &db->parts[i];
        }
    }
    return NULL;
}

Part *shop_find_part_sku(ShopDB *db, const char *sku)
{
    for (int i = 0; i < db->part_count; i++) {
        if (strcasecmp(db->parts[i].sku, sku) == 0) {
            return &db->parts[i];
        }
    }
    return NULL;
}

WorkOrder *shop_find_workorder(ShopDB *db, int id)
{
    for (int i = 0; i < db->workorder_count; i++) {
        if (db->workorders[i].id == id) {
            return &db->workorders[i];
        }
    }
    return NULL;
}

Staff *shop_find_staff(ShopDB *db, int id)
{
    for (int i = 0; i < db->staff_count; i++) {
        if (db->staff[i].id == id) {
            return &db->staff[i];
        }
    }
    return NULL;
}

int shop_count_staff_role(const ShopDB *db, int role)
{
    int n = 0;
    for (int i = 0; i < db->staff_count; i++) {
        if (db->staff[i].active && db->staff[i].role == role) {
            n++;
        }
    }
    return n;
}

int shop_count_wo_status(const ShopDB *db, int status)
{
    int n = 0;
    for (int i = 0; i < db->workorder_count; i++) {
        if (db->workorders[i].status == status) {
            n++;
        }
    }
    return n;
}

int shop_count_vehicles_status(const ShopDB *db, int status)
{
    int n = 0;
    for (int i = 0; i < db->vehicle_count; i++) {
        if (db->vehicles[i].status == status) {
            n++;
        }
    }
    return n;
}

int shop_count_low_stock(const ShopDB *db)
{
    int n = 0;
    for (int i = 0; i < db->part_count; i++) {
        if (db->parts[i].active && db->parts[i].qty <= db->parts[i].reorder_at) {
            n++;
        }
    }
    return n;
}

int shop_add_customer(ShopDB *db, const Customer *c)
{
    if (db->customer_count >= SHOP_MAX_CUSTOMERS) {
        return -1;
    }
    Customer *d = &db->customers[db->customer_count++];
    *d = *c;
    if (d->id <= 0) {
        d->id = db->next_customer_id++;
    } else if (d->id >= db->next_customer_id) {
        db->next_customer_id = d->id + 1;
    }
    db->dirty = true;
    return d->id;
}

int shop_add_vehicle(ShopDB *db, const Vehicle *v)
{
    if (db->vehicle_count >= SHOP_MAX_VEHICLES) {
        return -1;
    }
    Vehicle *d = &db->vehicles[db->vehicle_count++];
    *d = *v;
    if (d->id <= 0) {
        d->id = db->next_vehicle_id++;
    } else if (d->id >= db->next_vehicle_id) {
        db->next_vehicle_id = d->id + 1;
    }
    db->dirty = true;
    return d->id;
}

int shop_add_part(ShopDB *db, const Part *p)
{
    if (db->part_count >= SHOP_MAX_PARTS) {
        return -1;
    }
    Part *d = &db->parts[db->part_count++];
    *d = *p;
    if (d->id <= 0) {
        d->id = db->next_part_id++;
    } else if (d->id >= db->next_part_id) {
        db->next_part_id = d->id + 1;
    }
    db->dirty = true;
    return d->id;
}

int shop_add_workorder(ShopDB *db, const WorkOrder *w)
{
    if (db->workorder_count >= SHOP_MAX_WORKORDERS) {
        return -1;
    }
    WorkOrder *d = &db->workorders[db->workorder_count++];
    *d = *w;
    if (d->id <= 0) {
        d->id = db->next_workorder_id++;
    } else if (d->id >= db->next_workorder_id) {
        db->next_workorder_id = d->id + 1;
    }
    db->dirty = true;
    return d->id;
}

int shop_add_staff(ShopDB *db, const Staff *s)
{
    if (db->staff_count >= SHOP_MAX_STAFF) {
        return -1;
    }
    Staff *d = &db->staff[db->staff_count++];
    *d = *s;
    if (d->id <= 0) {
        d->id = db->next_staff_id++;
    } else if (d->id >= db->next_staff_id) {
        db->next_staff_id = d->id + 1;
    }
    db->dirty = true;
    return d->id;
}

bool shop_update_customer(ShopDB *db, int id, const Customer *c)
{
    Customer *d = shop_find_customer(db, id);
    if (!d || !c) {
        return false;
    }
    int keep = d->id;
    *d = *c;
    d->id = keep;
    db->dirty = true;
    return true;
}

bool shop_update_vehicle(ShopDB *db, int id, const Vehicle *v)
{
    Vehicle *d = shop_find_vehicle(db, id);
    if (!d || !v) {
        return false;
    }
    int keep = d->id;
    *d = *v;
    d->id = keep;
    db->dirty = true;
    return true;
}

bool shop_update_part(ShopDB *db, int id, const Part *p)
{
    Part *d = shop_find_part(db, id);
    if (!d || !p) {
        return false;
    }
    int keep = d->id;
    *d = *p;
    d->id = keep;
    db->dirty = true;
    return true;
}

bool shop_update_workorder(ShopDB *db, int id, const WorkOrder *w)
{
    WorkOrder *d = shop_find_workorder(db, id);
    if (!d || !w) {
        return false;
    }
    int keep = d->id;
    char opened[SHOP_DATE_LEN];
    snprintf(opened, sizeof(opened), "%s", d->opened);
    *d = *w;
    d->id = keep;
    if (!d->opened[0]) {
        snprintf(d->opened, sizeof(d->opened), "%s", opened);
    }
    db->dirty = true;
    return true;
}

bool shop_update_staff(ShopDB *db, int id, const Staff *s)
{
    Staff *d = shop_find_staff(db, id);
    if (!d || !s) {
        return false;
    }
    int keep = d->id;
    *d = *s;
    d->id = keep;
    db->dirty = true;
    return true;
}

static int index_of_customer(ShopDB *db, int id)
{
    for (int i = 0; i < db->customer_count; i++) {
        if (db->customers[i].id == id) {
            return i;
        }
    }
    return -1;
}

static int index_of_vehicle(ShopDB *db, int id)
{
    for (int i = 0; i < db->vehicle_count; i++) {
        if (db->vehicles[i].id == id) {
            return i;
        }
    }
    return -1;
}

static int index_of_part(ShopDB *db, int id)
{
    for (int i = 0; i < db->part_count; i++) {
        if (db->parts[i].id == id) {
            return i;
        }
    }
    return -1;
}

static int index_of_workorder(ShopDB *db, int id)
{
    for (int i = 0; i < db->workorder_count; i++) {
        if (db->workorders[i].id == id) {
            return i;
        }
    }
    return -1;
}

static int index_of_staff(ShopDB *db, int id)
{
    for (int i = 0; i < db->staff_count; i++) {
        if (db->staff[i].id == id) {
            return i;
        }
    }
    return -1;
}

bool shop_delete_customer(ShopDB *db, int id)
{
    int i = index_of_customer(db, id);
    if (i < 0) {
        return false;
    }
    memmove(&db->customers[i], &db->customers[i + 1],
            (size_t)(db->customer_count - i - 1) * sizeof(Customer));
    db->customer_count--;
    db->dirty = true;
    return true;
}

bool shop_delete_vehicle(ShopDB *db, int id)
{
    int i = index_of_vehicle(db, id);
    if (i < 0) {
        return false;
    }
    memmove(&db->vehicles[i], &db->vehicles[i + 1],
            (size_t)(db->vehicle_count - i - 1) * sizeof(Vehicle));
    db->vehicle_count--;
    db->dirty = true;
    return true;
}

bool shop_delete_part(ShopDB *db, int id)
{
    int i = index_of_part(db, id);
    if (i < 0) {
        return false;
    }
    memmove(&db->parts[i], &db->parts[i + 1],
            (size_t)(db->part_count - i - 1) * sizeof(Part));
    db->part_count--;
    db->dirty = true;
    return true;
}

bool shop_delete_workorder(ShopDB *db, int id)
{
    int i = index_of_workorder(db, id);
    if (i < 0) {
        return false;
    }
    memmove(&db->workorders[i], &db->workorders[i + 1],
            (size_t)(db->workorder_count - i - 1) * sizeof(WorkOrder));
    db->workorder_count--;
    db->dirty = true;
    return true;
}

bool shop_delete_staff(ShopDB *db, int id)
{
    int i = index_of_staff(db, id);
    if (i < 0) {
        return false;
    }
    memmove(&db->staff[i], &db->staff[i + 1],
            (size_t)(db->staff_count - i - 1) * sizeof(Staff));
    db->staff_count--;
    db->dirty = true;
    return true;
}

bool shop_deactivate_customer(ShopDB *db, int id)
{
    Customer *c = shop_find_customer(db, id);
    if (!c) {
        return false;
    }
    c->active = false;
    db->dirty = true;
    return true;
}

bool shop_deactivate_part(ShopDB *db, int id)
{
    Part *p = shop_find_part(db, id);
    if (!p) {
        return false;
    }
    p->active = false;
    db->dirty = true;
    return true;
}

bool shop_deactivate_staff(ShopDB *db, int id)
{
    Staff *s = shop_find_staff(db, id);
    if (!s) {
        return false;
    }
    s->active = false;
    db->dirty = true;
    return true;
}

bool shop_adjust_part_qty(ShopDB *db, int part_id, int delta)
{
    Part *p = shop_find_part(db, part_id);
    if (!p) {
        return false;
    }
    int next = p->qty + delta;
    if (next < 0) {
        return false;
    }
    p->qty = next;
    db->dirty = true;
    return true;
}

bool shop_set_wo_status(ShopDB *db, int wo_id, int status)
{
    WorkOrder *w = shop_find_workorder(db, wo_id);
    if (!w || status < 0 || status >= WO_STATUS_COUNT) {
        return false;
    }
    w->status = status;
    db->dirty = true;
    return true;
}

bool shop_assign_tech(ShopDB *db, int wo_id, int tech_id)
{
    WorkOrder *w = shop_find_workorder(db, wo_id);
    Staff *s = shop_find_staff(db, tech_id);
    if (!w || !s || s->role != ROLE_TECH) {
        return false;
    }
    w->tech_id = tech_id;
    if (w->status == WO_OPEN) {
        w->status = WO_IN_PROGRESS;
    }
    db->dirty = true;
    return true;
}

bool shop_sell_vehicle(ShopDB *db, int vehicle_id, int customer_id)
{
    Vehicle *v = shop_find_vehicle(db, vehicle_id);
    Customer *c = shop_find_customer(db, customer_id);
    if (!v || !c || v->status == VEH_SOLD) {
        return false;
    }
    v->status = VEH_SOLD;
    v->customer_id = customer_id;
    db->dirty = true;
    return true;
}

bool shop_set_vehicle_status(ShopDB *db, int vehicle_id, int status)
{
    Vehicle *v = shop_find_vehicle(db, vehicle_id);
    if (!v || status < 0 || status >= VEH_STATUS_COUNT) {
        return false;
    }
    v->status = status;
    db->dirty = true;
    return true;
}

int shop_search_customers(const ShopDB *db, const char *q, int *out, int max_out)
{
    int n = 0;
    for (int i = 0; i < db->customer_count && n < max_out; i++) {
        const Customer *c = &db->customers[i];
        if (match_ci(c->name, q) || match_ci(c->phone, q) || match_ci(c->email, q)) {
            out[n++] = i;
        }
    }
    return n;
}

int shop_search_vehicles(const ShopDB *db, const char *q, int *out, int max_out)
{
    int n = 0;
    for (int i = 0; i < db->vehicle_count && n < max_out; i++) {
        const Vehicle *v = &db->vehicles[i];
        char year[16];
        snprintf(year, sizeof(year), "%d", v->year);
        if (match_ci(v->vin, q) || match_ci(v->make, q) || match_ci(v->model, q) ||
            match_ci(v->color, q) || match_ci(year, q) ||
            match_ci(vehicle_status_name(v->status), q)) {
            out[n++] = i;
        }
    }
    return n;
}

int shop_search_parts(const ShopDB *db, const char *q, int *out, int max_out)
{
    int n = 0;
    for (int i = 0; i < db->part_count && n < max_out; i++) {
        const Part *p = &db->parts[i];
        if (match_ci(p->sku, q) || match_ci(p->name, q) || match_ci(p->category, q) ||
            match_ci(p->location, q)) {
            out[n++] = i;
        }
    }
    return n;
}

int shop_search_workorders(const ShopDB *db, const char *q, int *out, int max_out)
{
    int n = 0;
    for (int i = 0; i < db->workorder_count && n < max_out; i++) {
        const WorkOrder *w = &db->workorders[i];
        char idbuf[16];
        snprintf(idbuf, sizeof(idbuf), "%d", w->id);
        if (match_ci(idbuf, q) || match_ci(w->description, q) ||
            match_ci(wo_status_name(w->status), q) || match_ci(w->opened, q)) {
            out[n++] = i;
        }
    }
    return n;
}
