#ifndef SHOP_AUDIT_H
#define SHOP_AUDIT_H

#include <stdbool.h>

typedef struct {
    char path[256];
    bool enabled;
} ShopAudit;

void shop_audit_init(ShopAudit *a, const char *data_dir, bool enabled);
void shop_audit_log(ShopAudit *a, const char *actor, const char *action,
                    const char *entity, int id, const char *detail);

#endif /* SHOP_AUDIT_H */
