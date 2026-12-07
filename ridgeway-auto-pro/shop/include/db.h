#ifndef SHOP_DB_H
#define SHOP_DB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SHOP_NAME_LEN     64
#define SHOP_PHONE_LEN    24
#define SHOP_EMAIL_LEN    64
#define SHOP_ADDR_LEN     96
#define SHOP_NOTES_LEN    128
#define SHOP_VIN_LEN      20
#define SHOP_MAKE_LEN     24
#define SHOP_MODEL_LEN    32
#define SHOP_SKU_LEN      20
#define SHOP_CAT_LEN      24
#define SHOP_LOC_LEN      16
#define SHOP_DESC_LEN     160
#define SHOP_DATE_LEN     12
#define SHOP_STATUS_LEN   16
#define SHOP_ROLE_LEN     12

#define SHOP_MAX_CUSTOMERS     2048
#define SHOP_MAX_VEHICLES      4096
#define SHOP_MAX_PARTS         1024
#define SHOP_MAX_WORKORDERS    4096
#define SHOP_MAX_STAFF         128
#define SHOP_MAX_WO_LINES      8192
#define SHOP_MAX_INVOICES      4096
#define SHOP_MAX_INVOICE_LINES 12288
#define SHOP_MAX_RECEIPTS      4096
#define SHOP_DOC_NUM_LEN       24
#define SHOP_PAY_METHOD_LEN    16

typedef enum {
    ROLE_TECH = 0,
    ROLE_PARTS,
    ROLE_CS,
    ROLE_COUNT
} StaffRole;

typedef enum {
    VEH_ON_LOT = 0,
    VEH_SOLD,
    VEH_IN_SHOP,
    VEH_HOLD,
    VEH_STATUS_COUNT
} VehicleStatus;

typedef enum {
    WO_OPEN = 0,
    WO_IN_PROGRESS,
    WO_WAITING_PARTS,
    WO_READY,
    WO_CLOSED,
    WO_STATUS_COUNT
} WorkOrderStatus;

typedef struct {
    int  id;
    char name[SHOP_NAME_LEN];
    char phone[SHOP_PHONE_LEN];
    char email[SHOP_EMAIL_LEN];
    char address[SHOP_ADDR_LEN];
    char notes[SHOP_NOTES_LEN];
    bool active;
} Customer;

typedef struct {
    int    id;
    char   vin[SHOP_VIN_LEN];
    int    year;
    char   make[SHOP_MAKE_LEN];
    char   model[SHOP_MODEL_LEN];
    char   color[SHOP_MAKE_LEN];
    int    mileage;
    double price;
    int    status;          /* VehicleStatus */
    int    customer_id;     /* 0 if dealer inventory */
    char   notes[SHOP_NOTES_LEN];
} Vehicle;

typedef struct {
    int    id;
    char   sku[SHOP_SKU_LEN];
    char   name[SHOP_NAME_LEN];
    char   category[SHOP_CAT_LEN];
    int    qty;
    int    reorder_at;
    double cost;
    double price;
    char   location[SHOP_LOC_LEN];
    bool   active;
} Part;

typedef struct {
    int    id;
    int    customer_id;
    int    vehicle_id;
    int    tech_id;         /* staff id, ROLE_TECH */
    int    cs_id;           /* who opened it, ROLE_CS, 0 ok */
    int    status;          /* WorkOrderStatus */
    char   opened[SHOP_DATE_LEN];
    char   closed[SHOP_DATE_LEN];
    char   description[SHOP_DESC_LEN];
    double labor_hours;
    double labor_rate;
    double parts_total;
} WorkOrder;

typedef struct {
    int  id;
    char name[SHOP_NAME_LEN];
    int  role;              /* StaffRole */
    char phone[SHOP_PHONE_LEN];
    char bay_or_desk[SHOP_LOC_LEN];
    bool active;
} Staff;

typedef enum {
    WOLINE_LABOR = 0,
    WOLINE_PART,
    WOLINE_FEE,
    WOLINE_KIND_COUNT
} WoLineKind;

typedef struct {
    int    id;
    int    workorder_id;
    int    kind;            /* WoLineKind */
    int    part_id;         /* 0 if none */
    char   sku[SHOP_SKU_LEN];
    char   description[SHOP_DESC_LEN];
    double qty;
    double unit_price;
    double hours;
} WoLine;

typedef enum {
    INV_DRAFT = 0,
    INV_SENT,
    INV_PARTIAL,
    INV_PAID,
    INV_VOID,
    INV_STATUS_COUNT
} InvoiceStatus;

typedef struct {
    int    id;
    char   number[SHOP_DOC_NUM_LEN];
    int    customer_id;
    int    workorder_id;    /* 0 if counter sale */
    int    status;          /* InvoiceStatus */
    char   issued[SHOP_DATE_LEN];
    char   due[SHOP_DATE_LEN];
    double subtotal;
    double tax_rate;        /* e.g. 0.07 */
    double tax;
    double total;
    double paid;
    char   notes[SHOP_NOTES_LEN];
} Invoice;

typedef struct {
    int    id;
    int    invoice_id;
    char   sku[SHOP_SKU_LEN];
    char   description[SHOP_DESC_LEN];
    double qty;
    double unit_price;
    double line_total;
} InvoiceLine;

typedef enum {
    PAY_CASH = 0,
    PAY_CARD,
    PAY_CHECK,
    PAY_OTHER,
    PAY_METHOD_COUNT
} PayMethod;

typedef struct {
    int    id;
    char   number[SHOP_DOC_NUM_LEN];
    int    invoice_id;      /* 0 if standalone counter receipt */
    int    customer_id;
    int    method;          /* PayMethod */
    double amount;
    char   paid_at[SHOP_DATE_LEN];
    int    cashier_id;      /* staff id */
    char   notes[SHOP_NOTES_LEN];
} Receipt;

typedef struct {
    char       data_dir[256];
    Customer   customers[SHOP_MAX_CUSTOMERS];
    int        customer_count;
    int        next_customer_id;
    Vehicle    vehicles[SHOP_MAX_VEHICLES];
    int        vehicle_count;
    int        next_vehicle_id;
    Part       parts[SHOP_MAX_PARTS];
    int        part_count;
    int        next_part_id;
    WorkOrder  workorders[SHOP_MAX_WORKORDERS];
    int        workorder_count;
    int        next_workorder_id;
    Staff      staff[SHOP_MAX_STAFF];
    int        staff_count;
    int        next_staff_id;
    WoLine     wo_lines[SHOP_MAX_WO_LINES];
    int        wo_line_count;
    int        next_wo_line_id;
    Invoice    invoices[SHOP_MAX_INVOICES];
    int        invoice_count;
    int        next_invoice_id;
    InvoiceLine invoice_lines[SHOP_MAX_INVOICE_LINES];
    int        invoice_line_count;
    int        next_invoice_line_id;
    Receipt    receipts[SHOP_MAX_RECEIPTS];
    int        receipt_count;
    int        next_receipt_id;
    bool       dirty;
    int        backup_keep;       /* 0 = no rotation backups */
    char       last_error[160];
} ShopDB;

const char *staff_role_name(int role);
const char *vehicle_status_name(int status);
const char *wo_status_name(int status);
const char *wo_line_kind_name(int kind);
const char *invoice_status_name(int status);
const char *pay_method_name(int method);
bool pay_method_parse(const char *s, int *out_method);

bool shop_db_load(ShopDB *db, const char *data_dir);
bool shop_db_save(ShopDB *db);
bool shop_db_backup_now(ShopDB *db, char *out_path, size_t out_len);
void shop_db_init_empty(ShopDB *db, const char *data_dir);
const char *shop_db_last_error(const ShopDB *db);

/* Reporting helpers */
bool shop_export_daily_report(const ShopDB *db, const char *path);
bool shop_print_workorder(const ShopDB *db, int wo_id, const char *path);

Customer  *shop_find_customer(ShopDB *db, int id);
Vehicle   *shop_find_vehicle(ShopDB *db, int id);
Part      *shop_find_part(ShopDB *db, int id);
Part      *shop_find_part_sku(ShopDB *db, const char *sku);
WorkOrder *shop_find_workorder(ShopDB *db, int id);
Staff     *shop_find_staff(ShopDB *db, int id);

int shop_count_staff_role(const ShopDB *db, int role);
int shop_count_wo_status(const ShopDB *db, int status);
int shop_count_vehicles_status(const ShopDB *db, int status);
int shop_count_low_stock(const ShopDB *db);

/* Create — returns new id or -1. */
int shop_add_customer(ShopDB *db, const Customer *c);
int shop_add_vehicle(ShopDB *db, const Vehicle *v);
int shop_add_part(ShopDB *db, const Part *p);
int shop_add_workorder(ShopDB *db, const WorkOrder *w);
int shop_add_staff(ShopDB *db, const Staff *s);

/* Update — copies fields onto existing record; returns false if missing. */
bool shop_update_customer(ShopDB *db, int id, const Customer *c);
bool shop_update_vehicle(ShopDB *db, int id, const Vehicle *v);
bool shop_update_part(ShopDB *db, int id, const Part *p);
bool shop_update_workorder(ShopDB *db, int id, const WorkOrder *w);
bool shop_update_staff(ShopDB *db, int id, const Staff *s);

/* Delete — hard-remove from arrays. Soft-deactivate helpers keep history. */
bool shop_delete_customer(ShopDB *db, int id);
bool shop_delete_vehicle(ShopDB *db, int id);
bool shop_delete_part(ShopDB *db, int id);
bool shop_delete_workorder(ShopDB *db, int id);
bool shop_delete_staff(ShopDB *db, int id);
bool shop_deactivate_customer(ShopDB *db, int id);
bool shop_deactivate_part(ShopDB *db, int id);
bool shop_deactivate_staff(ShopDB *db, int id);

bool shop_adjust_part_qty(ShopDB *db, int part_id, int delta);
bool shop_set_wo_status(ShopDB *db, int wo_id, int status);
bool shop_assign_tech(ShopDB *db, int wo_id, int tech_id);
bool shop_sell_vehicle(ShopDB *db, int vehicle_id, int customer_id);
bool shop_set_vehicle_status(ShopDB *db, int vehicle_id, int status);

int shop_search_customers(const ShopDB *db, const char *q, int *out, int max_out);
int shop_search_vehicles(const ShopDB *db, const char *q, int *out, int max_out);
int shop_search_parts(const ShopDB *db, const char *q, int *out, int max_out);
int shop_search_workorders(const ShopDB *db, const char *q, int *out, int max_out);

#endif /* SHOP_DB_H */
