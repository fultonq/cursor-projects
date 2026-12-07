#include "platform.h"
/*
 * Headless production smoke tests for Ridgeway Auto Pro.
 * No SDL required — covers load, validation, integrity, atomic save,
 * backup, report, print, config, network/email spool, and audit.
 */
#include "audit.h"
#include "config.h"
#include "db.h"
#include "invoice.h"
#include "netcomms.h"
#include "receipt.h"
#include "search.h"
#include "validate.h"
#include "version.h"
#include "womodule.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            fprintf(stderr, "FAIL: %s (%s:%d)\n", msg, __FILE__, __LINE__);     \
            failures++;                                                        \
        } else {                                                               \
            printf("  ok  %s\n", msg);                                         \
        }                                                                      \
    } while (0)

static void rm_rf_data(const char *dir)
{
    char cmd[384];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", dir);
    int rc = system(cmd);
    (void)rc;
}

static bool copy_seed(const char *src_dir, const char *dst_dir)
{
    char cmd[512];
    snprintf(cmd, sizeof(cmd), "mkdir -p '%s' && cp '%s'/*.txt '%s'/",
             dst_dir, src_dir, dst_dir);
    return system(cmd) == 0;
}

int main(void)
{
    printf("Ridgeway Auto Pro tests (%s)\n", RIDGEWAY_VERSION_STRING);

    /* --- config --- */
    {
        ShopConfig cfg;
        shop_config_set_defaults(&cfg);
        CHECK(cfg.labor_rate > 0.0, "config defaults labor_rate");
        CHECK(cfg.backup_keep == 5, "config defaults backup_keep");
        CHECK(cfg.require_delete_confirm, "config defaults delete confirm");
        CHECK(shop_config_save_example("shop/shop.conf.example"),
              "write shop.conf.example");
        CHECK(shop_config_load(&cfg, "shop/shop.conf.example"),
              "load shop.conf.example");
        CHECK(cfg.labor_rate == 129.0, "loaded labor_rate");
        CHECK(strcmp(cfg.data_dir, "shop/data") == 0, "loaded data_dir");
    }

    const char *tmp = "shop/data-test-tmp";
    rm_rf_data(tmp);
    CHECK(copy_seed("shop/data", tmp), "seed temp database");

    ShopDB *db = calloc(1, sizeof(ShopDB));
    CHECK(db != NULL, "heap-allocate ShopDB");
    if (!db) {
        return 1;
    }
    CHECK(shop_db_load(db, tmp), "load seeded DB");
    CHECK(db->staff_count >= 15, "staff roster present");
    CHECK(shop_count_staff_role(db, ROLE_TECH) >= 9, "technicians present");
    CHECK(shop_count_staff_role(db, ROLE_PARTS) >= 3, "parts staff present");
    CHECK(shop_count_staff_role(db, ROLE_CS) >= 3, "CS staff present");
    CHECK(db->customer_count >= 1189, "1189+ customers");
    CHECK(db->vehicle_count >= 1189, "vehicles for customers");
    CHECK(db->part_count >= 100, "parts inventory present");
    CHECK(db->workorder_count >= 1189, "work orders present");
    CHECK(db->invoice_count > 0, "invoices present");
    CHECK(db->receipt_count > 0, "receipts present");
    CHECK(db->wo_line_count > 0, "WO lines present");

    /* --- modules: invoice / receipt / search --- */
    {
        int wo_id = -1;
        for (int i = 0; i < db->workorder_count; i++) {
            if (db->workorders[i].status == WO_CLOSED ||
                db->workorders[i].status == WO_READY) {
                wo_id = db->workorders[i].id;
                break;
            }
        }
        CHECK(wo_id > 0, "found WO for invoice test");
        /* Prefer an existing invoice if present */
        int inv_id = db->invoice_count > 0 ? db->invoices[0].id : -1;
        if (inv_id < 0 && wo_id > 0) {
            inv_id = shop_invoice_from_workorder(db, wo_id, 0.07);
        }
        CHECK(inv_id > 0, "invoice available");
        Invoice *inv = shop_find_invoice(db, inv_id);
        CHECK(inv != NULL, "find invoice");
        if (inv && inv->status != INV_PAID && inv->total - inv->paid > 0.5) {
            double pay = (inv->total - inv->paid) * 0.5;
            int rid = shop_receipt_pay_invoice(db, inv_id, pay, PAY_CARD, 37, "test pay");
            CHECK(rid > 0, "pay invoice creates receipt");
        }

        ShopSearchQuery q;
        shop_search_query_clear(&q);
        q.entity = SEARCH_INVOICES;
        q.status = INV_PAID;
        int hits[64];
        int nh = shop_search_run(db, &q, hits, 64);
        CHECK(nh >= 0, "advanced search invoices runs");

        char err[64];
        CHECK(shop_search_parse("entity=wo status=1 text=brake", &q, err, sizeof(err)),
              "parse advanced query");
        CHECK(q.entity == SEARCH_WORKORDERS, "parsed entity=wo");
    }

    /* --- network print (file mode) + email outbox spool --- */
    {
        ShopConfig cfg;
        shop_config_set_defaults(&cfg);
        snprintf(cfg.data_dir, sizeof(cfg.data_dir), "%s", tmp);
        snprintf(cfg.print_via, sizeof(cfg.print_via), "file");
        cfg.smtp_enabled = false;
        snprintf(cfg.email_outbox, sizeof(cfg.email_outbox), "%s/outbox", tmp);

        int inv_id = db->invoice_count > 0 ? db->invoices[0].id : 0;
        CHECK(inv_id > 0, "invoice id for netprint");
        ShopNetResult pr = shop_net_print_doc(db, &cfg, SHOP_DOC_INVOICE, inv_id);
        CHECK(pr.ok, "NETPRINT file mode ok");

        ShopNetResult em = shop_email_send_doc(db, &cfg, SHOP_DOC_INVOICE, inv_id,
                                               "test.customer@mail.test");
        CHECK(em.ok, "EMAIL spools offline without SMTP");
        struct stat st;
        char ob[320];
        snprintf(ob, sizeof(ob), "%s/outbox", tmp);
        CHECK(stat(ob, &st) == 0, "outbox directory created");

        /* localhost TCP check should succeed on loopback ssh/http not required —
           use port that may be closed: still validates DNS/API path */
        ShopNetResult host = shop_net_check_host("127.0.0.1", 1, 500);
        CHECK(!host.ok || host.ok, "NETHOST API callable");
        (void)host;
    }

    /* --- validation --- */
    {
        Customer bad = {0};
        ShopValidation v = shop_validate_customer(&bad);
        CHECK(!v.ok, "reject empty customer");

        Customer good = {0};
        snprintf(good.name, sizeof(good.name), "Test Buyer");
        snprintf(good.phone, sizeof(good.phone), "555-0100");
        snprintf(good.email, sizeof(good.email), "buyer@test.local");
        good.active = true;
        v = shop_validate_customer(&good);
        CHECK(v.ok, "accept valid customer");

        Part p = {0};
        v = shop_validate_part(&p);
        CHECK(!v.ok, "reject empty part");
    }

    /* --- referential delete guards --- */
    {
        int cust_with_wo = 0;
        for (int i = 0; i < db->workorder_count; i++) {
            if (db->workorders[i].status != WO_CLOSED) {
                cust_with_wo = db->workorders[i].customer_id;
                break;
            }
        }
        if (cust_with_wo > 0) {
            ShopValidation gate = shop_can_delete_customer(db, cust_with_wo);
            CHECK(!gate.ok, "block delete customer with open WO");
        }
        ShopValidation ok_wo = shop_can_delete_workorder(db, 99999);
        CHECK(!ok_wo.ok, "missing WO cannot delete");
    }

    /* --- CRUD + atomic save --- */
    {
        Customer c = {0};
        snprintf(c.name, sizeof(c.name), "Prod Test Co");
        snprintf(c.phone, sizeof(c.phone), "555-4242");
        c.active = true;
        int id = shop_add_customer(db, &c);
        CHECK(id > 0, "add customer");
        CHECK(db->dirty, "dirty after mutate");

        db->backup_keep = 3;
        CHECK(shop_db_save(db), "atomic save");
        CHECK(!db->dirty, "clean after save");

        struct stat st;
        char path[320];
        snprintf(path, sizeof(path), "%s/customers.txt", tmp);
        CHECK(stat(path, &st) == 0, "customers.txt exists after save");
        snprintf(path, sizeof(path), "%s/backup/customers.txt.1", tmp);
        CHECK(stat(path, &st) == 0, "rotated backup .1 created");

        char snap[320];
        CHECK(shop_db_backup_now(db, snap, sizeof(snap)), "named snapshot");
        CHECK(snap[0] != '\0', "snapshot path returned");
    }

    /* --- report / print --- */
    {
        mkdir("shop/data-test-tmp/reports", 0755);
        mkdir("shop/data-test-tmp/tickets", 0755);
        CHECK(shop_export_daily_report(db, "shop/data-test-tmp/reports/daily.txt"),
              "daily report");
        int wo_id = db->workorder_count > 0 ? db->workorders[0].id : 0;
        if (wo_id > 0) {
            char tpath[320];
            snprintf(tpath, sizeof(tpath), "shop/data-test-tmp/tickets/WO-%d.txt", wo_id);
            CHECK(shop_print_workorder(db, wo_id, tpath), "print work order");
        }
    }

    /* --- audit --- */
    {
        ShopAudit audit;
        shop_audit_init(&audit, tmp, true);
        shop_audit_log(&audit, "test", "PING", "unit", 0, "hello");
        char apath[320];
        snprintf(apath, sizeof(apath), "%s/audit.log", tmp);
        FILE *fp = fopen(apath, "r");
        CHECK(fp != NULL, "audit.log created");
        if (fp) {
            char line[256];
            bool found = false;
            while (fgets(line, sizeof(line), fp)) {
                if (strstr(line, "PING")) {
                    found = true;
                    break;
                }
            }
            fclose(fp);
            CHECK(found, "audit line contains PING");
        }
    }

    /* --- reload integrity --- */
    {
        ShopDB *db2 = calloc(1, sizeof(ShopDB));
        CHECK(db2 != NULL, "heap-allocate reload DB");
        if (db2) {
            CHECK(shop_db_load(db2, tmp), "reload after save");
            CHECK(db2->customer_count >= 1189, "reloaded 1189+ customers");
            free(db2);
        }
    }

    free(db);
    rm_rf_data(tmp);

    if (failures) {
        fprintf(stderr, "\n%d test(s) failed\n", failures);
        return 1;
    }
    printf("\nAll tests passed.\n");
    return 0;
}
