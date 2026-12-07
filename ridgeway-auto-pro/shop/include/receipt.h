#ifndef SHOP_RECEIPT_H
#define SHOP_RECEIPT_H

#include "db.h"

#include <stdio.h>

bool shop_receipt_load(ShopDB *db);
bool shop_receipt_write(FILE *fp, ShopDB *db);

Receipt *shop_find_receipt(ShopDB *db, int id);
Receipt *shop_find_receipt_by_number(ShopDB *db, const char *number);

int shop_receipt_add(ShopDB *db, const Receipt *r);
bool shop_receipt_delete(ShopDB *db, int id);

/* Record payment against an invoice; updates invoice.paid/status. */
int shop_receipt_pay_invoice(ShopDB *db, int invoice_id, double amount,
                             int method, int cashier_id, const char *notes);

bool shop_receipt_print(const ShopDB *db, int receipt_id, const char *path);
int shop_search_receipts(const ShopDB *db, const char *q, int *out, int max_out);

#endif /* SHOP_RECEIPT_H */
