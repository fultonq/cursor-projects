#ifndef SHOP_NETCOMMS_H
#define SHOP_NETCOMMS_H

#include "config.h"
#include "db.h"

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    SHOP_DOC_WO = 0,
    SHOP_DOC_INVOICE,
    SHOP_DOC_RECEIPT,
    SHOP_DOC_REPORT
} ShopDocKind;

typedef struct {
    bool ok;
    char message[240];
} ShopNetResult;

/* Connectivity */
ShopNetResult shop_net_check_host(const char *host, int port, int timeout_ms);
ShopNetResult shop_net_check_internet(const ShopConfig *cfg);

/* Network / local printing of an existing text document */
ShopNetResult shop_net_print_file(const ShopConfig *cfg, const char *path);

/* Build doc then print (file + optional network/CUPS). */
ShopNetResult shop_net_print_doc(ShopDB *db, const ShopConfig *cfg,
                                 ShopDocKind kind, int id);

/* Email: always spools to outbox; sends via curl SMTP when configured. */
ShopNetResult shop_email_send_file(const ShopConfig *cfg,
                                   const char *to, const char *subject,
                                   const char *body_path);
ShopNetResult shop_email_send_doc(ShopDB *db, const ShopConfig *cfg,
                                  ShopDocKind kind, int id, const char *to_override);

/* Resolve customer email for a document id (empty if unknown). */
bool shop_email_resolve_recipient(ShopDB *db, ShopDocKind kind, int id,
                                  char *out, size_t outlen);

#endif /* SHOP_NETCOMMS_H */
