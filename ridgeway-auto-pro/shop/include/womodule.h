#ifndef SHOP_WOMODULE_H
#define SHOP_WOMODULE_H

#include "db.h"

#include <stdio.h>

/* Persistence hooks used by shop_db_load/save. */
bool shop_womodule_load(ShopDB *db);
bool shop_womodule_write_lines(FILE *fp, ShopDB *db);

WoLine *shop_find_wo_line(ShopDB *db, int id);
int shop_count_wo_lines(const ShopDB *db, int workorder_id);
int shop_list_wo_lines(const ShopDB *db, int workorder_id, int *out, int max_out);

int shop_wo_add_line(ShopDB *db, const WoLine *line);
bool shop_wo_delete_line(ShopDB *db, int line_id);
bool shop_wo_sync_totals(ShopDB *db, int workorder_id);

/* Build default labor + parts lines from header totals when none exist. */
int shop_wo_ensure_lines(ShopDB *db, int workorder_id);

/* Board helpers for the WO module view. */
int shop_wo_board(const ShopDB *db, int status_filter, int tech_filter,
                  int *out, int max_out);

bool shop_wo_print_ticket(const ShopDB *db, int wo_id, const char *path);

#endif /* SHOP_WOMODULE_H */
