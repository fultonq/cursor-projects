#ifndef SHOP_CONFIG_H
#define SHOP_CONFIG_H

#include <stdbool.h>

#define CFG_STR_LEN 128
#define CFG_PATH_LEN 256

typedef struct {
    char   shop_name[CFG_STR_LEN];
    char   data_dir[CFG_PATH_LEN];
    char   default_cs_name[CFG_STR_LEN]; /* preferred CS for new WOs */
    int    default_cs_id;
    double labor_rate;
    int    backup_keep;          /* rotated backups to retain */
    bool   require_delete_confirm;
    bool   audit_enabled;
    bool   autosave_on_exit;
    bool   single_instance_lock;

    /* Network / internet */
    bool   network_enabled;
    char   internet_check_host[CFG_STR_LEN];
    int    internet_check_port;
    int    net_timeout_ms;

    /* Network printing: print_via = file | lp | jetdirect */
    char   print_via[32];
    char   printer_host[CFG_STR_LEN];
    int    printer_port;         /* JetDirect default 9100 */
    char   printer_queue[CFG_STR_LEN]; /* CUPS queue when print_via=lp */

    /* Email / SMTP (password preferably via RIDGEWAY_SMTP_PASS) */
    bool   smtp_enabled;
    char   smtp_host[CFG_STR_LEN];
    int    smtp_port;
    char   smtp_user[CFG_STR_LEN];
    char   smtp_pass[CFG_STR_LEN];
    char   smtp_from[CFG_STR_LEN];
    char   smtp_default_to[CFG_STR_LEN];
    bool   smtp_use_tls;
    char   email_outbox[CFG_PATH_LEN];
} ShopConfig;

void shop_config_set_defaults(ShopConfig *cfg);
bool shop_config_load(ShopConfig *cfg, const char *path);
bool shop_config_save_example(const char *path);

#endif /* SHOP_CONFIG_H */
