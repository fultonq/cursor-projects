#ifndef SHOP_UI_H
#define SHOP_UI_H

#include "audit.h"
#include "config.h"
#include "db.h"

int shop_ui_run(ShopDB *db, ShopConfig *cfg, ShopAudit *audit);

#endif /* SHOP_UI_H */
