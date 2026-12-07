#ifndef SHOP_VALIDATE_H
#define SHOP_VALIDATE_H

#include "db.h"

#include <stdbool.h>

typedef struct {
    bool ok;
    char message[160];
} ShopValidation;

ShopValidation shop_validate_customer(const Customer *c);
ShopValidation shop_validate_vehicle(const Vehicle *v);
ShopValidation shop_validate_part(const Part *p);
ShopValidation shop_validate_workorder(const ShopDB *db, const WorkOrder *w);
ShopValidation shop_validate_staff(const Staff *s);

/* Referential integrity before hard delete. */
ShopValidation shop_can_delete_customer(const ShopDB *db, int id);
ShopValidation shop_can_delete_vehicle(const ShopDB *db, int id);
ShopValidation shop_can_delete_part(const ShopDB *db, int id);
ShopValidation shop_can_delete_staff(const ShopDB *db, int id);
ShopValidation shop_can_delete_workorder(const ShopDB *db, int id);

#endif /* SHOP_VALIDATE_H */
