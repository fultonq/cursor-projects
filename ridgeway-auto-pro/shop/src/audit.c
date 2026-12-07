#include "platform.h"

#include "audit.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

void shop_audit_init(ShopAudit *a, const char *data_dir, bool enabled)
{
    memset(a, 0, sizeof(*a));
    a->enabled = enabled;
    snprintf(a->path, sizeof(a->path), "%s/audit.log",
             data_dir && *data_dir ? data_dir : "shop/data");
}

void shop_audit_log(ShopAudit *a, const char *actor, const char *action,
                    const char *entity, int id, const char *detail)
{
    if (!a || !a->enabled) {
        return;
    }
    FILE *fp = fopen(a->path, "a");
    if (!fp) {
        return;
    }
    time_t now = time(NULL);
    struct tm tm;
    shop_localtime(&now, &tm);
    char ts[32];
    strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%S", &tm);
    fprintf(fp, "%s\t%s\t%s\t%s\t%d\t%s\n",
            ts,
            actor && *actor ? actor : "operator",
            action ? action : "-",
            entity ? entity : "-",
            id,
            detail ? detail : "");
    fclose(fp);
}
