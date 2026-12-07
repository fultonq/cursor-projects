#include "platform.h"

#include "config.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static bool parse_bool(const char *val)
{
    return (atoi(val) != 0) || !strcasecmp(val, "true") || !strcasecmp(val, "yes") ||
           !strcasecmp(val, "on");
}

void shop_config_set_defaults(ShopConfig *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    snprintf(cfg->shop_name, sizeof(cfg->shop_name), "Ridgeway Auto Repair & Sales");
    snprintf(cfg->data_dir, sizeof(cfg->data_dir), "shop/data");
    snprintf(cfg->default_cs_name, sizeof(cfg->default_cs_name), "Helen Wright");
    cfg->default_cs_id = 37;
    cfg->labor_rate = 129.0;
    cfg->backup_keep = 5;
    cfg->require_delete_confirm = true;
    cfg->audit_enabled = true;
    cfg->autosave_on_exit = true;
    cfg->single_instance_lock = true;

    cfg->network_enabled = true;
    snprintf(cfg->internet_check_host, sizeof(cfg->internet_check_host), "1.1.1.1");
    cfg->internet_check_port = 443;
    cfg->net_timeout_ms = 3000;

    snprintf(cfg->print_via, sizeof(cfg->print_via), "file");
    cfg->printer_port = 9100;

    cfg->smtp_enabled = false;
    cfg->smtp_port = 587;
    cfg->smtp_use_tls = true;
    snprintf(cfg->smtp_from, sizeof(cfg->smtp_from), "noreply@ridgeway.local");
    snprintf(cfg->email_outbox, sizeof(cfg->email_outbox), "shop/data/outbox");
}

static void trim(char *s)
{
    char *p = s;
    while (*p && isspace((unsigned char)*p)) {
        p++;
    }
    if (p != s) {
        memmove(s, p, strlen(p) + 1);
    }
    size_t n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) {
        s[--n] = '\0';
    }
    char *hash = strchr(s, '#');
    if (hash && (hash == s || isspace((unsigned char)hash[-1]))) {
        *hash = '\0';
        n = strlen(s);
        while (n > 0 && isspace((unsigned char)s[n - 1])) {
            s[--n] = '\0';
        }
    }
}

bool shop_config_load(ShopConfig *cfg, const char *path)
{
    shop_config_set_defaults(cfg);
    if (!path || !*path) {
        return true;
    }
    FILE *fp = fopen(path, "r");
    if (!fp) {
        return false;
    }
    char line[384];
    while (fgets(line, sizeof(line), fp)) {
        trim(line);
        if (!line[0] || line[0] == '#' || line[0] == ';') {
            continue;
        }
        char *eq = strchr(line, '=');
        if (!eq) {
            continue;
        }
        *eq = '\0';
        char *key = line;
        char *val = eq + 1;
        trim(key);
        trim(val);
        if (!strcmp(key, "shop_name")) {
            snprintf(cfg->shop_name, sizeof(cfg->shop_name), "%s", val);
        } else if (!strcmp(key, "data_dir")) {
            snprintf(cfg->data_dir, sizeof(cfg->data_dir), "%s", val);
        } else if (!strcmp(key, "default_cs_id")) {
            cfg->default_cs_id = atoi(val);
        } else if (!strcmp(key, "default_cs_name")) {
            snprintf(cfg->default_cs_name, sizeof(cfg->default_cs_name), "%s", val);
        } else if (!strcmp(key, "labor_rate")) {
            cfg->labor_rate = atof(val);
        } else if (!strcmp(key, "backup_keep")) {
            cfg->backup_keep = atoi(val);
            if (cfg->backup_keep < 0) {
                cfg->backup_keep = 0;
            }
            if (cfg->backup_keep > 30) {
                cfg->backup_keep = 30;
            }
        } else if (!strcmp(key, "require_delete_confirm")) {
            cfg->require_delete_confirm = parse_bool(val);
        } else if (!strcmp(key, "audit_enabled")) {
            cfg->audit_enabled = parse_bool(val);
        } else if (!strcmp(key, "autosave_on_exit")) {
            cfg->autosave_on_exit = parse_bool(val);
        } else if (!strcmp(key, "single_instance_lock")) {
            cfg->single_instance_lock = parse_bool(val);
        } else if (!strcmp(key, "network_enabled")) {
            cfg->network_enabled = parse_bool(val);
        } else if (!strcmp(key, "internet_check_host")) {
            snprintf(cfg->internet_check_host, sizeof(cfg->internet_check_host), "%s", val);
        } else if (!strcmp(key, "internet_check_port")) {
            cfg->internet_check_port = atoi(val);
        } else if (!strcmp(key, "net_timeout_ms")) {
            cfg->net_timeout_ms = atoi(val);
            if (cfg->net_timeout_ms < 500) {
                cfg->net_timeout_ms = 500;
            }
        } else if (!strcmp(key, "print_via")) {
            snprintf(cfg->print_via, sizeof(cfg->print_via), "%s", val);
        } else if (!strcmp(key, "printer_host")) {
            snprintf(cfg->printer_host, sizeof(cfg->printer_host), "%s", val);
        } else if (!strcmp(key, "printer_port")) {
            cfg->printer_port = atoi(val);
        } else if (!strcmp(key, "printer_queue")) {
            snprintf(cfg->printer_queue, sizeof(cfg->printer_queue), "%s", val);
        } else if (!strcmp(key, "smtp_enabled")) {
            cfg->smtp_enabled = parse_bool(val);
        } else if (!strcmp(key, "smtp_host")) {
            snprintf(cfg->smtp_host, sizeof(cfg->smtp_host), "%s", val);
        } else if (!strcmp(key, "smtp_port")) {
            cfg->smtp_port = atoi(val);
        } else if (!strcmp(key, "smtp_user")) {
            snprintf(cfg->smtp_user, sizeof(cfg->smtp_user), "%s", val);
        } else if (!strcmp(key, "smtp_pass")) {
            snprintf(cfg->smtp_pass, sizeof(cfg->smtp_pass), "%s", val);
        } else if (!strcmp(key, "smtp_from")) {
            snprintf(cfg->smtp_from, sizeof(cfg->smtp_from), "%s", val);
        } else if (!strcmp(key, "smtp_default_to")) {
            snprintf(cfg->smtp_default_to, sizeof(cfg->smtp_default_to), "%s", val);
        } else if (!strcmp(key, "smtp_use_tls")) {
            cfg->smtp_use_tls = parse_bool(val);
        } else if (!strcmp(key, "email_outbox")) {
            snprintf(cfg->email_outbox, sizeof(cfg->email_outbox), "%s", val);
        }
    }
    fclose(fp);
    return true;
}

bool shop_config_save_example(const char *path)
{
    FILE *fp = fopen(path, "w");
    if (!fp) {
        return false;
    }
    fputs(
        "# Ridgeway Auto Pro configuration\n"
        "shop_name = Ridgeway Auto Repair & Sales\n"
        "data_dir = shop/data\n"
        "labor_rate = 129.00\n"
        "default_cs_id = 37\n"
        "default_cs_name = Helen Wright\n"
        "backup_keep = 5\n"
        "require_delete_confirm = true\n"
        "audit_enabled = true\n"
        "autosave_on_exit = true\n"
        "single_instance_lock = true\n"
        "\n"
        "# --- Network / internet ---\n"
        "network_enabled = true\n"
        "internet_check_host = 1.1.1.1\n"
        "internet_check_port = 443\n"
        "net_timeout_ms = 3000\n"
        "\n"
        "# --- Printing: file (default) | lp (CUPS) | jetdirect (TCP 9100) ---\n"
        "print_via = file\n"
        "# printer_host = 192.168.1.50\n"
        "printer_port = 9100\n"
        "# printer_queue = Ridgeway_Counter\n"
        "\n"
        "# --- Email (curl SMTP). Prefer: export RIDGEWAY_SMTP_PASS=...\n"
        "smtp_enabled = false\n"
        "# smtp_host = smtp.example.com\n"
        "smtp_port = 587\n"
        "smtp_use_tls = true\n"
        "# smtp_user = shop@example.com\n"
        "# smtp_pass =\n"
        "smtp_from = noreply@ridgeway.local\n"
        "# smtp_default_to = office@example.com\n"
        "email_outbox = shop/data/outbox\n",
        fp);
    fclose(fp);
    return true;
}
