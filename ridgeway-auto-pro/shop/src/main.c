#include "platform.h"

#include "audit.h"
#include "config.h"
#include "db.h"
#include "ui.h"
#include "version.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* ShopDB is large at production scale; keep it on the heap. */

static int lock_fd = -1;

static void usage(const char *argv0)
{
    fprintf(stderr,
            "%s\n\n"
            "Usage:\n"
            "  %s [options] [data_directory]\n\n"
            "Options:\n"
            "  -c, --config PATH   Load shop.conf (default: shop/shop.conf)\n"
            "  -d, --data DIR      Override data directory\n"
            "      --init-config   Write shop/shop.conf.example and exit\n"
            "      --version       Print version and exit\n"
            "  -h, --help          Show this help\n\n"
            "Targets: macOS (Apple Silicon) and Win11 WSL Ubuntu.\n"
            "Production: atomic saves, backups, audit, invoices/receipts, search.\n",
            RIDGEWAY_VERSION_STRING, argv0);
}

static bool acquire_lock(const char *data_dir)
{
    char path[320];
    snprintf(path, sizeof(path), "%s/.ridgeway.lock", data_dir);
    lock_fd = open(path, O_CREAT | O_RDWR, 0644);
    if (lock_fd < 0) {
        fprintf(stderr, "Warning: cannot open lock file (%s)\n", strerror(errno));
        return true; /* non-fatal */
    }
    if (!shop_file_lock_exclusive(lock_fd)) {
        fprintf(stderr,
                "Another Ridgeway instance holds the lock (%s).\n"
                "Close it or remove the stale lock if safe.\n",
                path);
        close(lock_fd);
        lock_fd = -1;
        return false;
    }
    return true;
}

static void release_lock(void)
{
    if (lock_fd >= 0) {
        shop_file_unlock(lock_fd);
        close(lock_fd);
        lock_fd = -1;
    }
}

int main(int argc, char **argv)
{
    const char *config_path = "shop/shop.conf";
    const char *data_override = NULL;
    bool init_config = false;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            usage(argv[0]);
            return 0;
        }
        if (!strcmp(argv[i], "--version") || !strcmp(argv[i], "-V")) {
            printf("%s [%s/%s]\n", RIDGEWAY_VERSION_STRING, SHOP_OS_NAME, SHOP_ARCH_NAME);
            return 0;
        }
        if (!strcmp(argv[i], "--init-config")) {
            init_config = true;
            continue;
        }
        if ((!strcmp(argv[i], "-c") || !strcmp(argv[i], "--config")) && i + 1 < argc) {
            config_path = argv[++i];
            continue;
        }
        if ((!strcmp(argv[i], "-d") || !strcmp(argv[i], "--data")) && i + 1 < argc) {
            data_override = argv[++i];
            continue;
        }
        if (argv[i][0] != '-') {
            data_override = argv[i];
            continue;
        }
        fprintf(stderr, "Unknown option: %s\n", argv[i]);
        usage(argv[0]);
        return 2;
    }

    if (init_config) {
        const char *out = "shop/shop.conf.example";
        if (!shop_config_save_example(out)) {
            fprintf(stderr, "Failed to write %s\n", out);
            return 1;
        }
        printf("Wrote %s\n", out);
        return 0;
    }

    ShopConfig cfg;
    if (!shop_config_load(&cfg, config_path)) {
        shop_config_set_defaults(&cfg);
        fprintf(stderr, "Note: using defaults (no config at %s)\n", config_path);
    }
    if (data_override) {
        snprintf(cfg.data_dir, sizeof(cfg.data_dir), "%s", data_override);
    }

    if (cfg.single_instance_lock && !acquire_lock(cfg.data_dir)) {
        return 1;
    }

    ShopDB *db = calloc(1, sizeof(ShopDB));
    if (!db) {
        fprintf(stderr, "Out of memory allocating shop database\n");
        release_lock();
        return 1;
    }
    if (!shop_db_load(db, cfg.data_dir)) {
        fprintf(stderr, "Failed to load database from '%s': %s\n",
                cfg.data_dir, shop_db_last_error(db));
        free(db);
        release_lock();
        return 1;
    }
    db->backup_keep = cfg.backup_keep;

    ShopAudit audit;
    shop_audit_init(&audit, cfg.data_dir, cfg.audit_enabled);
    shop_audit_log(&audit, "system", "START", "app", 0, RIDGEWAY_VERSION_STRING);

    fprintf(stderr,
            "%s [%s/%s]\n"
            "Loaded %s | staff %d (%d/%d/%d) | cust %d | veh %d | parts %d | WO %d | "
            "inv %d | rcpt %d\n",
            RIDGEWAY_VERSION_STRING, SHOP_OS_NAME, SHOP_ARCH_NAME,
            cfg.shop_name,
            db->staff_count,
            shop_count_staff_role(db, ROLE_TECH),
            shop_count_staff_role(db, ROLE_PARTS),
            shop_count_staff_role(db, ROLE_CS),
            db->customer_count, db->vehicle_count, db->part_count,
            db->workorder_count, db->invoice_count, db->receipt_count);

    int rc = shop_ui_run(db, &cfg, &audit);

    if (db->dirty && cfg.autosave_on_exit) {
        if (shop_db_save(db)) {
            shop_audit_log(&audit, "system", "SAVE", "db", 0, "autosave_on_exit");
            fprintf(stderr, "Autosaved database to %s\n", db->data_dir);
        } else {
            fprintf(stderr, "Warning: autosave failed: %s\n", shop_db_last_error(db));
            rc = rc ? rc : 1;
        }
    } else if (db->dirty) {
        fprintf(stderr, "Warning: unsaved changes discarded (autosave_on_exit=false)\n");
    }

    shop_audit_log(&audit, "system", "STOP", "app", 0, rc == 0 ? "ok" : "error");
    free(db);
    release_lock();
    return rc;
}
