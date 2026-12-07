#include "platform.h"

#include "netcomms.h"
#include "invoice.h"
#include "receipt.h"
#include "womodule.h"

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#if defined(__APPLE__) || defined(__linux__)
#  include <arpa/inet.h>
#  include <netinet/in.h>
#endif

static ShopNetResult ok_msg(const char *msg)
{
    ShopNetResult r = {.ok = true, .message = {0}};
    snprintf(r.message, sizeof(r.message), "%s", msg ? msg : "ok");
    return r;
}

static ShopNetResult fail_msg(const char *msg)
{
    ShopNetResult r = {.ok = false, .message = {0}};
    snprintf(r.message, sizeof(r.message), "%s", msg ? msg : "failed");
    return r;
}

static bool ensure_dir(const char *dir)
{
    struct stat st;
    if (stat(dir, &st) == 0) {
        return S_ISDIR(st.st_mode);
    }
    return mkdir(dir, 0755) == 0 || errno == EEXIST;
}

static int set_nonblock(int fd, bool on)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) {
        return -1;
    }
    if (on) {
        return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }
    return fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
}

ShopNetResult shop_net_check_host(const char *host, int port, int timeout_ms)
{
    if (!host || !*host || port <= 0 || port > 65535) {
        return fail_msg("Invalid host/port");
    }
    if (timeout_ms <= 0) {
        timeout_ms = 3000;
    }

    char portstr[16];
    snprintf(portstr, sizeof(portstr), "%d", port);

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_family = AF_UNSPEC;

    struct addrinfo *res = NULL;
    int gai = getaddrinfo(host, portstr, &hints, &res);
    if (gai != 0) {
        char buf[160];
        snprintf(buf, sizeof(buf), "DNS failed for %s: %s", host, gai_strerror(gai));
        return fail_msg(buf);
    }

    int sock = -1;
    int connected = 0;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        sock = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (sock < 0) {
            continue;
        }
        (void)set_nonblock(sock, true);
        int rc = connect(sock, ai->ai_addr, ai->ai_addrlen);
        if (rc == 0) {
            connected = 1;
            break;
        }
        if (errno != EINPROGRESS && errno != EALREADY) {
            close(sock);
            sock = -1;
            continue;
        }
        fd_set wfds;
        FD_ZERO(&wfds);
        FD_SET(sock, &wfds);
        struct timeval tv;
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        rc = select(sock + 1, NULL, &wfds, NULL, &tv);
        if (rc > 0) {
            int soerr = 0;
            socklen_t sl = sizeof(soerr);
            if (getsockopt(sock, SOL_SOCKET, SO_ERROR, &soerr, &sl) == 0 && soerr == 0) {
                connected = 1;
                break;
            }
        }
        close(sock);
        sock = -1;
    }
    freeaddrinfo(res);

    if (!connected || sock < 0) {
        char buf[160];
        snprintf(buf, sizeof(buf), "No route/connect to %s:%d", host, port);
        return fail_msg(buf);
    }
    set_nonblock(sock, false);
    close(sock);

    char buf[160];
    snprintf(buf, sizeof(buf), "Reachable %s:%d", host, port);
    return ok_msg(buf);
}

ShopNetResult shop_net_check_internet(const ShopConfig *cfg)
{
    if (!cfg || !cfg->network_enabled) {
        return fail_msg("Network disabled in config (network_enabled=false)");
    }
    const char *host = cfg->internet_check_host[0] ? cfg->internet_check_host : "1.1.1.1";
    int port = cfg->internet_check_port > 0 ? cfg->internet_check_port : 443;
    ShopNetResult r = shop_net_check_host(host, port, cfg->net_timeout_ms);
    if (r.ok) {
        char buf[200];
        snprintf(buf, sizeof(buf), "Internet OK via %s:%d", host, port);
        return ok_msg(buf);
    }
    return r;
}

static ShopNetResult send_bytes_tcp(const char *host, int port, const char *data, size_t len,
                                    int timeout_ms)
{
    ShopNetResult probe = shop_net_check_host(host, port, timeout_ms);
    if (!probe.ok) {
        return probe;
    }

    char portstr[16];
    snprintf(portstr, sizeof(portstr), "%d", port);
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_family = AF_UNSPEC;
    struct addrinfo *res = NULL;
    if (getaddrinfo(host, portstr, &hints, &res) != 0) {
        return fail_msg("DNS failed for printer");
    }
    int sock = -1;
    for (struct addrinfo *ai = res; ai; ai = ai->ai_next) {
        sock = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (sock < 0) {
            continue;
        }
        if (connect(sock, ai->ai_addr, ai->ai_addrlen) == 0) {
            break;
        }
        close(sock);
        sock = -1;
    }
    freeaddrinfo(res);
    if (sock < 0) {
        return fail_msg("Printer connect failed");
    }

    size_t off = 0;
    while (off < len) {
        ssize_t n = send(sock, data + off, len - off, 0);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            close(sock);
            return fail_msg("Printer send failed");
        }
        off += (size_t)n;
    }
    close(sock);
    char buf[160];
    snprintf(buf, sizeof(buf), "Printed %zu bytes to %s:%d", len, host, port);
    return ok_msg(buf);
}

static char *read_file_all(const char *path, size_t *out_len)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long sz = ftell(fp);
    if (sz < 0) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);
    char *buf = malloc((size_t)sz + 1);
    if (!buf) {
        fclose(fp);
        return NULL;
    }
    size_t n = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    buf[n] = '\0';
    if (out_len) {
        *out_len = n;
    }
    return buf;
}

static ShopNetResult print_via_lp(const ShopConfig *cfg, const char *path)
{
    char cmd[512];
    if (cfg->printer_queue[0]) {
        snprintf(cmd, sizeof(cmd), "lp -d '%s' '%s' >/dev/null 2>&1",
                 cfg->printer_queue, path);
    } else {
        snprintf(cmd, sizeof(cmd), "lp '%s' >/dev/null 2>&1 || lpr '%s' >/dev/null 2>&1",
                 path, path);
    }
    int rc = system(cmd);
    if (rc == 0) {
        char buf[200];
        snprintf(buf, sizeof(buf), "Submitted to CUPS/lp%s%s",
                 cfg->printer_queue[0] ? " queue " : "",
                 cfg->printer_queue[0] ? cfg->printer_queue : "");
        return ok_msg(buf);
    }
    return fail_msg("lp/lpr failed (is CUPS installed?)");
}

ShopNetResult shop_net_print_file(const ShopConfig *cfg, const char *path)
{
    if (!cfg || !path || !*path) {
        return fail_msg("Missing print path");
    }
    struct stat st;
    if (stat(path, &st) != 0) {
        return fail_msg("Print file not found");
    }

    const char *mode = cfg->print_via[0] ? cfg->print_via : "file";

    if (!strcasecmp(mode, "file")) {
        char buf[220];
        snprintf(buf, sizeof(buf), "Saved print file: %s", path);
        return ok_msg(buf);
    }

    if (!cfg->network_enabled && strcasecmp(mode, "lp") != 0) {
        return fail_msg("Network disabled; use print_via=file or lp");
    }

    if (!strcasecmp(mode, "lp") || !strcasecmp(mode, "cups")) {
        ShopNetResult r = print_via_lp(cfg, path);
        if (r.ok) {
            return r;
        }
        /* fall through to jetdirect if configured */
        if (!cfg->printer_host[0]) {
            return r;
        }
    }

    if (!strcasecmp(mode, "jetdirect") || !strcasecmp(mode, "raw") ||
        !strcasecmp(mode, "network") || cfg->printer_host[0]) {
        if (!cfg->printer_host[0]) {
            return fail_msg("printer_host not set in shop.conf");
        }
        int port = cfg->printer_port > 0 ? cfg->printer_port : 9100;
        size_t len = 0;
        char *data = read_file_all(path, &len);
        if (!data) {
            return fail_msg("Cannot read print file");
        }
        ShopNetResult r = send_bytes_tcp(cfg->printer_host, port, data, len,
                                         cfg->net_timeout_ms);
        free(data);
        return r;
    }

    char buf[220];
    snprintf(buf, sizeof(buf), "Unknown print_via=%s (use file|lp|jetdirect)", mode);
    return fail_msg(buf);
}

static bool render_doc(ShopDB *db, ShopDocKind kind, int id, char *path, size_t pathlen)
{
    if (!db || id <= 0) {
        return false;
    }
    char dir[300];
    if (kind == SHOP_DOC_WO) {
        snprintf(dir, sizeof(dir), "%s/tickets", db->data_dir);
        ensure_dir(dir);
        snprintf(path, pathlen, "%s/WO-%d.txt", dir, id);
        return shop_wo_print_ticket(db, id, path);
    }
    if (kind == SHOP_DOC_INVOICE) {
        snprintf(dir, sizeof(dir), "%s/invoices", db->data_dir);
        ensure_dir(dir);
        snprintf(path, pathlen, "%s/INV-%d.txt", dir, id);
        return shop_invoice_print(db, id, path);
    }
    if (kind == SHOP_DOC_RECEIPT) {
        snprintf(dir, sizeof(dir), "%s/receipts", db->data_dir);
        ensure_dir(dir);
        snprintf(path, pathlen, "%s/RCP-%d.txt", dir, id);
        return shop_receipt_print(db, id, path);
    }
    return false;
}

ShopNetResult shop_net_print_doc(ShopDB *db, const ShopConfig *cfg,
                                 ShopDocKind kind, int id)
{
    char path[340];
    if (!render_doc(db, kind, id, path, sizeof(path))) {
        return fail_msg("Could not render document for print");
    }
    ShopNetResult r = shop_net_print_file(cfg, path);
    if (r.ok) {
        char buf[240];
        snprintf(buf, sizeof(buf), "%s (%s)", r.message, path);
        return ok_msg(buf);
    }
    /* Always keep the file even if network print fails */
    char buf[240];
    snprintf(buf, sizeof(buf), "%s - file kept at %s", r.message, path);
    ShopNetResult out = fail_msg(buf);
    return out;
}

bool shop_email_resolve_recipient(ShopDB *db, ShopDocKind kind, int id,
                                  char *out, size_t outlen)
{
    if (!db || !out || outlen == 0) {
        return false;
    }
    out[0] = '\0';
    int cust_id = 0;
    if (kind == SHOP_DOC_WO) {
        WorkOrder *w = shop_find_workorder(db, id);
        if (w) {
            cust_id = w->customer_id;
        }
    } else if (kind == SHOP_DOC_INVOICE) {
        Invoice *inv = shop_find_invoice(db, id);
        if (inv) {
            cust_id = inv->customer_id;
        }
    } else if (kind == SHOP_DOC_RECEIPT) {
        Receipt *r = shop_find_receipt(db, id);
        if (r) {
            cust_id = r->customer_id;
        }
    }
    Customer *c = cust_id ? shop_find_customer(db, cust_id) : NULL;
    if (!c || !c->email[0] || !strchr(c->email, '@')) {
        return false;
    }
    snprintf(out, outlen, "%s", c->email);
    return true;
}

static bool write_eml(const char *path, const char *from, const char *to,
                      const char *subject, const char *body)
{
    FILE *fp = fopen(path, "w");
    if (!fp) {
        return false;
    }
    fprintf(fp, "From: %s\r\n", from);
    fprintf(fp, "To: %s\r\n", to);
    fprintf(fp, "Subject: %s\r\n", subject);
    fprintf(fp, "MIME-Version: 1.0\r\n");
    fprintf(fp, "Content-Type: text/plain; charset=UTF-8\r\n");
    fprintf(fp, "Content-Transfer-Encoding: 8bit\r\n");
    fprintf(fp, "\r\n");
    fputs(body ? body : "", fp);
    if (body && body[0] && body[strlen(body) - 1] != '\n') {
        fputc('\n', fp);
    }
    fclose(fp);
    return true;
}

static const char *smtp_password(const ShopConfig *cfg)
{
    const char *env = getenv("RIDGEWAY_SMTP_PASS");
    if (env && env[0]) {
        return env;
    }
    if (cfg->smtp_pass[0]) {
        return cfg->smtp_pass;
    }
    return "";
}

ShopNetResult shop_email_send_file(const ShopConfig *cfg,
                                   const char *to, const char *subject,
                                   const char *body_path)
{
    if (!cfg || !to || !strchr(to, '@')) {
        return fail_msg("Valid To: email required");
    }
    if (!body_path || !*body_path) {
        return fail_msg("Missing email body file");
    }

    size_t body_len = 0;
    char *body = read_file_all(body_path, &body_len);
    if (!body) {
        return fail_msg("Cannot read email body");
    }

    char outbox[300];
    snprintf(outbox, sizeof(outbox), "%s",
             cfg->email_outbox[0] ? cfg->email_outbox : "shop/data/outbox");
    if (!ensure_dir(cfg->data_dir) || !ensure_dir(outbox)) {
        free(body);
        return fail_msg("Cannot create email outbox");
    }

    time_t now = time(NULL);
    struct tm tm;
    shop_localtime(&now, &tm);
    char stamp[32];
    strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tm);

    char eml_path[360];
    snprintf(eml_path, sizeof(eml_path), "%s/mail-%s.eml", outbox, stamp);

    const char *from = cfg->smtp_from[0] ? cfg->smtp_from : "noreply@ridgeway.local";
    const char *subj = subject && subject[0] ? subject : "Ridgeway Auto Pro";
    if (!write_eml(eml_path, from, to, subj, body)) {
        free(body);
        return fail_msg("Failed writing outbox .eml");
    }
    free(body);

    if (!cfg->smtp_enabled || !cfg->smtp_host[0]) {
        char buf[240];
        snprintf(buf, sizeof(buf),
                 "Spooled offline to %s (set smtp_host / smtp_enabled to send)",
                 eml_path);
        return ok_msg(buf);
    }

    if (!cfg->network_enabled) {
        char buf[240];
        snprintf(buf, sizeof(buf), "Network disabled - spooled to %s", eml_path);
        return ok_msg(buf);
    }

    /* Prefer curl for TLS-capable SMTP on macOS + WSL */
    char url[320];
    if (cfg->smtp_use_tls) {
        snprintf(url, sizeof(url), "smtp://%s:%d", cfg->smtp_host,
                 cfg->smtp_port > 0 ? cfg->smtp_port : 587);
    } else {
        snprintf(url, sizeof(url), "smtp://%s:%d", cfg->smtp_host,
                 cfg->smtp_port > 0 ? cfg->smtp_port : 25);
    }

    char cmd[1200];
    const char *pass = smtp_password(cfg);
    if (cfg->smtp_user[0] && pass[0]) {
        if (cfg->smtp_use_tls) {
            snprintf(cmd, sizeof(cmd),
                     "curl -sS --url '%s' --ssl-reqd "
                     "--mail-from '%s' --mail-rcpt '%s' "
                     "--user '%s:%s' -T '%s' >/tmp/ridgeway-smtp.out 2>/tmp/ridgeway-smtp.err",
                     url, from, to, cfg->smtp_user, pass, eml_path);
        } else {
            snprintf(cmd, sizeof(cmd),
                     "curl -sS --url '%s' "
                     "--mail-from '%s' --mail-rcpt '%s' "
                     "--user '%s:%s' -T '%s' >/tmp/ridgeway-smtp.out 2>/tmp/ridgeway-smtp.err",
                     url, from, to, cfg->smtp_user, pass, eml_path);
        }
    } else {
        /* Open relay / local MTA style */
        if (cfg->smtp_use_tls) {
            snprintf(cmd, sizeof(cmd),
                     "curl -sS --url '%s' --ssl-reqd "
                     "--mail-from '%s' --mail-rcpt '%s' -T '%s' "
                     ">/tmp/ridgeway-smtp.out 2>/tmp/ridgeway-smtp.err",
                     url, from, to, eml_path);
        } else {
            snprintf(cmd, sizeof(cmd),
                     "curl -sS --url '%s' "
                     "--mail-from '%s' --mail-rcpt '%s' -T '%s' "
                     ">/tmp/ridgeway-smtp.out 2>/tmp/ridgeway-smtp.err",
                     url, from, to, eml_path);
        }
    }

    int rc = system(cmd);
    if (rc != 0) {
        char errbuf[180] = {0};
        FILE *ef = fopen("/tmp/ridgeway-smtp.err", "r");
        if (ef) {
            if (!fgets(errbuf, sizeof(errbuf), ef)) {
                errbuf[0] = '\0';
            }
            fclose(ef);
        }
        char buf[240];
        snprintf(buf, sizeof(buf), "SMTP send failed (spooled %s)%s%s",
                 eml_path, errbuf[0] ? ": " : "", errbuf);
        return fail_msg(buf);
    }

    char buf[240];
    snprintf(buf, sizeof(buf), "Emailed %s (copy %s)", to, eml_path);
    return ok_msg(buf);
}

ShopNetResult shop_email_send_doc(ShopDB *db, const ShopConfig *cfg,
                                  ShopDocKind kind, int id, const char *to_override)
{
    char path[340];
    if (!render_doc(db, kind, id, path, sizeof(path))) {
        return fail_msg("Could not render document for email");
    }

    char to[CFG_STR_LEN];
    if (to_override && strchr(to_override, '@')) {
        snprintf(to, sizeof(to), "%s", to_override);
    } else if (!shop_email_resolve_recipient(db, kind, id, to, sizeof(to))) {
        if (cfg->smtp_default_to[0]) {
            snprintf(to, sizeof(to), "%s", cfg->smtp_default_to);
        } else {
            return fail_msg("No customer email; pass EMAIL ... to@addr");
        }
    }

    char subject[160];
    if (kind == SHOP_DOC_WO) {
        snprintf(subject, sizeof(subject), "%s - Work Order #%d",
                 cfg->shop_name[0] ? cfg->shop_name : "Ridgeway", id);
    } else if (kind == SHOP_DOC_INVOICE) {
        Invoice *inv = shop_find_invoice(db, id);
        snprintf(subject, sizeof(subject), "%s - Invoice %s",
                 cfg->shop_name[0] ? cfg->shop_name : "Ridgeway",
                 inv ? inv->number : "");
    } else {
        Receipt *r = shop_find_receipt(db, id);
        snprintf(subject, sizeof(subject), "%s - Receipt %s",
                 cfg->shop_name[0] ? cfg->shop_name : "Ridgeway",
                 r ? r->number : "");
    }

    ShopConfig local = *cfg;
    snprintf(local.data_dir, sizeof(local.data_dir), "%s", db->data_dir);
    snprintf(local.email_outbox, sizeof(local.email_outbox), "%s/outbox", db->data_dir);
    return shop_email_send_file(&local, to, subject, path);
}
