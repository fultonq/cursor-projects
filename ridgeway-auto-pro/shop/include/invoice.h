#ifndef SHOP_INVOICE_H
#define SHOP_INVOICE_H

#include "db.h"

#include <stdio.h>

bool shop_invoice_load(ShopDB *db);
bool shop_invoice_write(FILE *fp, ShopDB *db);
bool shop_invoice_write_lines(FILE *fp, ShopDB *db);

Invoice *shop_find_invoice(ShopDB *db, int id);
Invoice *shop_find_invoice_by_number(ShopDB *db, const char *number);
InvoiceLine *shop_find_invoice_line(ShopDB *db, int id);

int shop_invoice_add(ShopDB *db, const Invoice *inv);
bool shop_invoice_update(ShopDB *db, int id, const Invoice *inv);
bool shop_invoice_delete(ShopDB *db, int id);
int shop_invoice_add_line(ShopDB *db, const InvoiceLine *line);
bool shop_invoice_delete_line(ShopDB *db, int line_id);
int shop_invoice_list_lines(const ShopDB *db, int invoice_id, int *out, int max_out);

void shop_invoice_recalc(ShopDB *db, int invoice_id);
int shop_invoice_from_workorder(ShopDB *db, int wo_id, double tax_rate);
bool shop_invoice_set_status(ShopDB *db, int invoice_id, int status);
bool shop_invoice_print(const ShopDB *db, int invoice_id, const char *path);

int shop_count_invoice_status(const ShopDB *db, int status);
int shop_search_invoices(const ShopDB *db, const char *q, int *out, int max_out);

#endif /* SHOP_INVOICE_H */
