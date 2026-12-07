#include "platform.h"
#include "ui.h"

#include "invoice.h"
#include "netcomms.h"
#include "receipt.h"
#include "search.h"
#include "validate.h"
#include "version.h"
#include "womodule.h"

#include <SDL.h>
#include <SDL_ttf.h>

#include <ctype.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

#define WIN_W 1440
#define WIN_H 820
#define ROW_H 22
#define MAX_HITS 4096

/* Case-insensitive substring (portable). */
static char *shop_strcasestr(const char *h, const char *n)
{
    if (!n || !*n) {
        return (char *)h;
    }
    if (!h) {
        return NULL;
    }
    for (; *h; h++) {
        const char *a = h, *b = n;
        while (*a && *b &&
               tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
            a++;
            b++;
        }
        if (!*b) {
            return (char *)h;
        }
    }
    return NULL;
}
#define strcasestr shop_strcasestr

typedef enum {
    VIEW_DESK = 0,
    VIEW_CUSTOMERS,
    VIEW_CARS,
    VIEW_PARTS,
    VIEW_WO,
    VIEW_INVOICES,
    VIEW_RECEIPTS,
    VIEW_SEARCH,
    VIEW_STAFF,
    VIEW_HELP,
    VIEW_COUNT
} View;

typedef struct { Uint8 r, g, b, a; } RGBA;
typedef struct { int x, y, w, h; } Rect;

/* Industrial garage palette — charcoal + safety orange, not purple/cream AI defaults. */
static const RGBA C_BG      = {22, 24, 26, 255};
static const RGBA C_PANEL   = {32, 35, 38, 255};
static const RGBA C_ORANGE  = {232, 93, 4, 255};
static const RGBA C_STEEL   = {160, 170, 180, 255};
static const RGBA C_TEXT    = {230, 232, 234, 255};
static const RGBA C_DIM     = {120, 130, 140, 255};
static const RGBA C_GREEN   = {70, 180, 90, 255};
static const RGBA C_YELLOW  = {240, 190, 40, 255};
static const RGBA C_SEL_BG  = {232, 93, 4, 255};
static const RGBA C_SEL_FG  = {20, 20, 20, 255};
static const RGBA C_INPUT   = {40, 48, 56, 255};
static const RGBA C_HEADER  = {232, 93, 4, 255};
static const RGBA C_HDR_FG  = {20, 20, 20, 255};
static const RGBA C_BORDER  = {70, 78, 86, 255};

static const char *TABS[VIEW_COUNT] = {
    "F1 Desk", "F2 Cust", "F3 Cars", "F4 Parts", "F5 WO",
    "F6 Inv", "F7 Rcpt", "F8 Find", "F9 Staff", "F10 Help"
};

typedef struct {
    SDL_Window *win;
    SDL_Renderer *ren;
    TTF_Font *font;
    TTF_Font *font_sm;
    ShopDB *db;
    ShopConfig *cfg;
    ShopAudit *audit;
    View view;
    bool running;

    int selected;
    int scroll;
    int hits[MAX_HITS];
    int hit_count;
    char filter[128];
    ShopSearchQuery search;

    char cmdline[512];
    int cmd_len;
    int cmd_cursor;
    bool cmd_focus;
    int pending_delete_id; /* confirm DEL with second DEL / YES */
    View pending_delete_view;

    char status[180];
    char detail[14][100];
    int detail_lines;

    Rect tab_rects[VIEW_COUNT];
    Rect list_rect;
    Rect detail_rect;
    Rect cmd_rect;
} App;

static void audit(App *a, const char *action, const char *entity, int id, const char *detail)
{
    if (a && a->audit) {
        shop_audit_log(a->audit, "operator", action, entity, id, detail);
    }
}

static void set_status(App *a, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(a->status, sizeof(a->status), fmt, ap);
    va_end(ap);
}

static void set_color(SDL_Renderer *r, RGBA c)
{
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
}

static void fill_rect(SDL_Renderer *ren, Rect r, RGBA c)
{
    SDL_Rect s = {r.x, r.y, r.w, r.h};
    set_color(ren, c);
    SDL_RenderFillRect(ren, &s);
}

static void stroke_rect(SDL_Renderer *ren, Rect r, RGBA c)
{
    SDL_Rect s = {r.x, r.y, r.w, r.h};
    set_color(ren, c);
    SDL_RenderDrawRect(ren, &s);
}

static bool pin(Rect r, int x, int y)
{
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

static SDL_Texture *mktext(SDL_Renderer *ren, TTF_Font *font, const char *t,
                           RGBA fg, int *ow, int *oh)
{
    if (!t || !*t) {
        t = " ";
    }
    SDL_Color col = {fg.r, fg.g, fg.b, fg.a};
    SDL_Surface *s = TTF_RenderUTF8_Blended(font, t, col);
    if (!s) {
        return NULL;
    }
    SDL_Texture *tex = SDL_CreateTextureFromSurface(ren, s);
    if (ow) *ow = s->w;
    if (oh) *oh = s->h;
    SDL_FreeSurface(s);
    return tex;
}

static void draw_text(App *a, int x, int y, const char *t, RGBA fg, bool sm)
{
    int tw = 0, th = 0;
    SDL_Texture *tex = mktext(a->ren, sm ? a->font_sm : a->font, t, fg, &tw, &th);
    if (!tex) return;
    SDL_Rect d = {x, y, tw, th};
    SDL_RenderCopy(a->ren, tex, NULL, &d);
    SDL_DestroyTexture(tex);
}

static void draw_box(App *a, Rect r, const char *title, bool focus)
{
    fill_rect(a->ren, r, C_PANEL);
    stroke_rect(a->ren, r, focus ? C_ORANGE : C_BORDER);
    if (focus) {
        stroke_rect(a->ren, (Rect){r.x + 1, r.y + 1, r.w - 2, r.h - 2}, C_ORANGE);
    }
    if (title && title[0]) {
        char cap[128];
        snprintf(cap, sizeof(cap), " %s ", title);
        fill_rect(a->ren, (Rect){r.x + 12, r.y, (int)strlen(cap) * 8 + 8, 2}, C_PANEL);
        draw_text(a, r.x + 16, r.y + 4, cap, C_TEXT, true);
    }
}

static void clear_detail(App *a)
{
    a->detail_lines = 0;
    for (int i = 0; i < 14; i++) {
        a->detail[i][0] = '\0';
    }
}

static void add_detail(App *a, const char *fmt, ...)
{
    if (a->detail_lines >= 14) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(a->detail[a->detail_lines], sizeof(a->detail[0]), fmt, ap);
    va_end(ap);
    a->detail_lines++;
}

static void rebuild_hits(App *a)
{
    a->hit_count = 0;
    a->selected = 0;
    a->scroll = 0;
    clear_detail(a);
    const char *q = a->filter;
    switch (a->view) {
    case VIEW_CUSTOMERS:
        a->hit_count = shop_search_customers(a->db, q, a->hits, MAX_HITS);
        break;
    case VIEW_CARS:
        a->hit_count = shop_search_vehicles(a->db, q, a->hits, MAX_HITS);
        break;
    case VIEW_PARTS:
        a->hit_count = shop_search_parts(a->db, q, a->hits, MAX_HITS);
        break;
    case VIEW_WO:
        a->hit_count = shop_search_workorders(a->db, q, a->hits, MAX_HITS);
        break;
    case VIEW_INVOICES:
        a->hit_count = shop_search_invoices(a->db, q, a->hits, MAX_HITS);
        break;
    case VIEW_RECEIPTS:
        a->hit_count = shop_search_receipts(a->db, q, a->hits, MAX_HITS);
        break;
    case VIEW_SEARCH: {
        ShopSearchQuery qq = a->search;
        if (q[0] && !qq.text[0]) {
            snprintf(qq.text, sizeof(qq.text), "%s", q);
        }
        a->hit_count = shop_search_run(a->db, &qq, a->hits, MAX_HITS);
        break;
    }
    case VIEW_STAFF:
        for (int i = 0; i < a->db->staff_count && a->hit_count < MAX_HITS; i++) {
            Staff *s = &a->db->staff[i];
            if (!q[0] || strcasestr(s->name, q) || strcasestr(staff_role_name(s->role), q) ||
                strcasestr(s->bay_or_desk, q)) {
                a->hits[a->hit_count++] = i;
            }
        }
        break;
    default:
        break;
    }
}

static void clamp_sel(App *a, int rows)
{
    if (a->hit_count <= 0) {
        a->selected = 0;
        a->scroll = 0;
        return;
    }
    if (a->selected < 0) a->selected = 0;
    if (a->selected >= a->hit_count) a->selected = a->hit_count - 1;
    if (rows < 1) rows = 1;
    if (a->selected < a->scroll) a->scroll = a->selected;
    if (a->selected >= a->scroll + rows) a->scroll = a->selected - rows + 1;
    if (a->scroll < 0) a->scroll = 0;
}

static void fill_detail_for_selection(App *a)
{
    clear_detail(a);
    if (a->hit_count <= 0) return;
    int idx = a->hits[a->selected];
    switch (a->view) {
    case VIEW_CUSTOMERS: {
        Customer *c = &a->db->customers[idx];
        add_detail(a, "CUSTOMER #%d", c->id);
        add_detail(a, "Name     %s", c->name);
        add_detail(a, "Phone    %s", c->phone);
        add_detail(a, "Email    %s", c->email);
        add_detail(a, "Address  %s", c->address);
        add_detail(a, "Notes    %s", c->notes);
        add_detail(a, "Active   %s", c->active ? "YES" : "NO");
        break;
    }
    case VIEW_CARS: {
        Vehicle *v = &a->db->vehicles[idx];
        add_detail(a, "VEHICLE #%d  %s", v->id, vehicle_status_name(v->status));
        add_detail(a, "VIN      %s", v->vin);
        add_detail(a, "Unit     %d %s %s", v->year, v->make, v->model);
        add_detail(a, "Color    %s", v->color);
        add_detail(a, "Miles    %d", v->mileage);
        add_detail(a, "Price    $%.2f", v->price);
        add_detail(a, "Owner ID %d", v->customer_id);
        add_detail(a, "Notes    %s", v->notes);
        break;
    }
    case VIEW_PARTS: {
        Part *p = &a->db->parts[idx];
        add_detail(a, "PART #%d  %s", p->id, p->sku);
        add_detail(a, "Name     %s", p->name);
        add_detail(a, "Category %s", p->category);
        add_detail(a, "Qty      %d  (reorder at %d)", p->qty, p->reorder_at);
        add_detail(a, "Cost     $%.2f", p->cost);
        add_detail(a, "Price    $%.2f", p->price);
        add_detail(a, "Bin      %s", p->location);
        if (p->qty <= p->reorder_at) {
            add_detail(a, "*** LOW STOCK ***");
        }
        break;
    }
    case VIEW_WO: {
        WorkOrder *w = &a->db->workorders[idx];
        Customer *c = shop_find_customer(a->db, w->customer_id);
        Staff *t = shop_find_staff(a->db, w->tech_id);
        Staff *cs = shop_find_staff(a->db, w->cs_id);
        add_detail(a, "WORK ORDER #%d  %s", w->id, wo_status_name(w->status));
        add_detail(a, "Opened   %s", w->opened);
        add_detail(a, "Customer %s", c ? c->name : "(none)");
        add_detail(a, "Tech     %s", t ? t->name : "(unassigned)");
        add_detail(a, "CS desk  %s", cs ? cs->name : "(none)");
        add_detail(a, "Labor    %.2fh @ $%.2f", w->labor_hours, w->labor_rate);
        add_detail(a, "Parts $  %.2f  Lines %d", w->parts_total,
                   shop_count_wo_lines(a->db, w->id));
        add_detail(a, "Total $  %.2f", w->labor_hours * w->labor_rate + w->parts_total);
        add_detail(a, "%s", w->description);
        add_detail(a, "INVOICE <wo> | WOLINE | PRINT %d", w->id);
        break;
    }
    case VIEW_INVOICES: {
        Invoice *inv = &a->db->invoices[idx];
        Customer *c = shop_find_customer(a->db, inv->customer_id);
        add_detail(a, "INVOICE %s  #%d", inv->number, inv->id);
        add_detail(a, "Status   %s", invoice_status_name(inv->status));
        add_detail(a, "Customer %s", c ? c->name : "(none)");
        add_detail(a, "WO       %d", inv->workorder_id);
        add_detail(a, "Issued   %s  Due %s", inv->issued, inv->due);
        add_detail(a, "Subtotal $%.2f  Tax $%.2f", inv->subtotal, inv->tax);
        add_detail(a, "TOTAL    $%.2f", inv->total);
        add_detail(a, "Paid     $%.2f  Bal $%.2f", inv->paid, inv->total - inv->paid);
        add_detail(a, "Notes    %s", inv->notes);
        add_detail(a, "PAY %d amount method | INVPRINT %d", inv->id, inv->id);
        break;
    }
    case VIEW_RECEIPTS: {
        Receipt *r = &a->db->receipts[idx];
        Customer *c = shop_find_customer(a->db, r->customer_id);
        Staff *cash = shop_find_staff(a->db, r->cashier_id);
        add_detail(a, "RECEIPT %s  #%d", r->number, r->id);
        add_detail(a, "Date     %s", r->paid_at);
        add_detail(a, "Customer %s", c ? c->name : "(walk-in)");
        add_detail(a, "Invoice  %d", r->invoice_id);
        add_detail(a, "Amount   $%.2f", r->amount);
        add_detail(a, "Method   %s", pay_method_name(r->method));
        add_detail(a, "Cashier  %s", cash ? cash->name : "(counter)");
        add_detail(a, "Notes    %s", r->notes);
        add_detail(a, "RCPPRINT %d", r->id);
        break;
    }
    case VIEW_SEARCH: {
        char desc[120];
        shop_search_describe(&a->search, desc, sizeof(desc));
        add_detail(a, "ADVANCED SEARCH");
        add_detail(a, "%s", desc);
        add_detail(a, "Hits     %d", a->hit_count);
        SearchEntity ent = a->search.entity;
        if (ent == SEARCH_ANY) {
            ent = SEARCH_CUSTOMERS;
        }
        if (ent == SEARCH_CUSTOMERS) {
            Customer *c = &a->db->customers[idx];
            add_detail(a, "CUST #%d %s", c->id, c->name);
            add_detail(a, "Phone %s", c->phone);
        } else if (ent == SEARCH_WORKORDERS) {
            WorkOrder *w = &a->db->workorders[idx];
            add_detail(a, "WO #%d %s", w->id, wo_status_name(w->status));
            add_detail(a, "%s", w->description);
        } else if (ent == SEARCH_INVOICES) {
            Invoice *inv = &a->db->invoices[idx];
            add_detail(a, "INV %s $%.2f %s", inv->number, inv->total,
                       invoice_status_name(inv->status));
        } else if (ent == SEARCH_RECEIPTS) {
            Receipt *r = &a->db->receipts[idx];
            add_detail(a, "RCP %s $%.2f %s", r->number, r->amount,
                       pay_method_name(r->method));
        } else if (ent == SEARCH_VEHICLES) {
            Vehicle *v = &a->db->vehicles[idx];
            add_detail(a, "VEH #%d %d %s %s", v->id, v->year, v->make, v->model);
        } else if (ent == SEARCH_PARTS) {
            Part *p = &a->db->parts[idx];
            add_detail(a, "PART %s qty=%d $%.2f", p->sku, p->qty, p->price);
        } else if (ent == SEARCH_STAFF) {
            Staff *s = &a->db->staff[idx];
            add_detail(a, "STAFF #%d %s (%s)", s->id, s->name, staff_role_name(s->role));
        }
        add_detail(a, "Q entity=wo status=1 text=brake");
        break;
    }
    case VIEW_STAFF: {
        Staff *s = &a->db->staff[idx];
        add_detail(a, "STAFF #%d", s->id);
        add_detail(a, "Name     %s", s->name);
        add_detail(a, "Role     %s", staff_role_name(s->role));
        add_detail(a, "Phone    %s", s->phone);
        add_detail(a, "Station  %s", s->bay_or_desk);
        add_detail(a, "Active   %s", s->active ? "YES" : "NO");
        break;
    }
    default:
        break;
    }
}

static void switch_view(App *a, View v)
{
    a->view = v;
    a->filter[0] = '\0';
    a->cmd_focus = true;
    rebuild_hits(a);
    fill_detail_for_selection(a);
}

static void today(char *out, size_t n)
{
    time_t t = time(NULL);
    struct tm tm;
    shop_localtime(&t, &tm);
    strftime(out, n, "%Y-%m-%d", &tm);
}

static void set_cmdline(App *a, const char *s)
{
    snprintf(a->cmdline, sizeof(a->cmdline), "%s", s);
    a->cmd_len = (int)strlen(a->cmdline);
    a->cmd_cursor = a->cmd_len;
    a->cmd_focus = true;
}

static int selected_entity_id(App *a)
{
    if (a->hit_count <= 0 || a->selected < 0 || a->selected >= a->hit_count) {
        return -1;
    }
    int idx = a->hits[a->selected];
    switch (a->view) {
    case VIEW_CUSTOMERS: return a->db->customers[idx].id;
    case VIEW_CARS: return a->db->vehicles[idx].id;
    case VIEW_PARTS: return a->db->parts[idx].id;
    case VIEW_WO: return a->db->workorders[idx].id;
    case VIEW_INVOICES: return a->db->invoices[idx].id;
    case VIEW_RECEIPTS: return a->db->receipts[idx].id;
    case VIEW_SEARCH: {
        SearchEntity ent = a->search.entity == SEARCH_ANY ? SEARCH_CUSTOMERS : a->search.entity;
        if (ent == SEARCH_CUSTOMERS) return a->db->customers[idx].id;
        if (ent == SEARCH_VEHICLES) return a->db->vehicles[idx].id;
        if (ent == SEARCH_PARTS) return a->db->parts[idx].id;
        if (ent == SEARCH_WORKORDERS) return a->db->workorders[idx].id;
        if (ent == SEARCH_INVOICES) return a->db->invoices[idx].id;
        if (ent == SEARCH_RECEIPTS) return a->db->receipts[idx].id;
        if (ent == SEARCH_STAFF) return a->db->staff[idx].id;
        return -1;
    }
    case VIEW_STAFF: return a->db->staff[idx].id;
    default: return -1;
    }
}

static void select_entity_id(App *a, int id)
{
    rebuild_hits(a);
    for (int i = 0; i < a->hit_count; i++) {
        int idx = a->hits[i];
        int cur = -1;
        switch (a->view) {
        case VIEW_CUSTOMERS: cur = a->db->customers[idx].id; break;
        case VIEW_CARS: cur = a->db->vehicles[idx].id; break;
        case VIEW_PARTS: cur = a->db->parts[idx].id; break;
        case VIEW_WO: cur = a->db->workorders[idx].id; break;
        case VIEW_INVOICES: cur = a->db->invoices[idx].id; break;
        case VIEW_RECEIPTS: cur = a->db->receipts[idx].id; break;
        case VIEW_STAFF: cur = a->db->staff[idx].id; break;
        default: break;
        }
        if (cur == id) {
            a->selected = i;
            break;
        }
    }
    fill_detail_for_selection(a);
}

static void after_mutate(App *a, int keep_id)
{
    a->pending_delete_id = 0;
    if (keep_id > 0) {
        select_entity_id(a, keep_id);
    } else {
        rebuild_hits(a);
        fill_detail_for_selection(a);
    }
}

static void run_command(App *a, const char *raw);

static void prefill_add(App *a)
{
    switch (a->view) {
    case VIEW_CUSTOMERS:
        set_cmdline(a, "ADD Name|Phone|Email|Address|Notes");
        set_status(a, "CREATE customer - edit fields, Enter to save");
        break;
    case VIEW_CARS:
        set_cmdline(a, "ADD 2019|Honda|Civic|Blue|45000|12995|VINHERE|0");
        set_status(a, "CREATE vehicle - Year|Make|Model|Color|Miles|Price|VIN|Status(0-3)");
        break;
    case VIEW_PARTS:
        set_cmdline(a, "ADD SKU|Name|Category|Qty|Reorder|Cost|Price|Bin");
        set_status(a, "CREATE part - edit fields, Enter to save");
        break;
    case VIEW_WO:
        set_cmdline(a, "ADD 1|0|0|13|Describe the complaint");
        set_status(a, "CREATE WO - CustID|VehID|TechID|CsID|Description");
        break;
    case VIEW_STAFF:
        set_cmdline(a, "ADD Name|0|555-0000|Bay 10");
        set_status(a, "CREATE staff - Name|Role(0tech/1parts/2cs)|Phone|Station");
        break;
    default:
        set_status(a, "Open Customers/Cars/Parts/WO/Staff to add records");
        break;
    }
}

static void prefill_edit(App *a)
{
    int id = selected_entity_id(a);
    if (id < 0) {
        set_status(a, "Select a row first, then Ctrl+E / EDIT");
        return;
    }
    char buf[512];
    switch (a->view) {
    case VIEW_CUSTOMERS: {
        Customer *c = shop_find_customer(a->db, id);
        if (!c) return;
        snprintf(buf, sizeof(buf), "EDIT %d %.40s|%.20s|%.40s|%.40s|%.40s",
                 c->id, c->name, c->phone, c->email, c->address, c->notes);
        break;
    }
    case VIEW_CARS: {
        Vehicle *v = shop_find_vehicle(a->db, id);
        if (!v) return;
        snprintf(buf, sizeof(buf), "EDIT %d %d|%s|%s|%s|%d|%.2f|%s|%d|%s",
                 v->id, v->year, v->make, v->model, v->color, v->mileage,
                 v->price, v->vin, v->status, v->notes);
        break;
    }
    case VIEW_PARTS: {
        Part *p = shop_find_part(a->db, id);
        if (!p) return;
        snprintf(buf, sizeof(buf), "EDIT %d %s|%s|%s|%d|%d|%.2f|%.2f|%s",
                 p->id, p->sku, p->name, p->category, p->qty, p->reorder_at,
                 p->cost, p->price, p->location);
        break;
    }
    case VIEW_WO: {
        WorkOrder *w = shop_find_workorder(a->db, id);
        if (!w) return;
        snprintf(buf, sizeof(buf), "EDIT %d %d|%d|%d|%d|%d|%.2f|%.2f|%.2f|%s",
                 w->id, w->customer_id, w->vehicle_id, w->tech_id, w->cs_id,
                 w->status, w->labor_hours, w->labor_rate, w->parts_total,
                 w->description);
        break;
    }
    case VIEW_STAFF: {
        Staff *s = shop_find_staff(a->db, id);
        if (!s) return;
        snprintf(buf, sizeof(buf), "EDIT %d %s|%d|%s|%s",
                 s->id, s->name, s->role, s->phone, s->bay_or_desk);
        break;
    }
    default:
        set_status(a, "Nothing to edit on this screen");
        return;
    }
    set_cmdline(a, buf);
    set_status(a, "UPDATE #%d - edit fields, Enter to save", id);
}

static void request_delete_selected(App *a)
{
    int id = selected_entity_id(a);
    if (id < 0) {
        set_status(a, "Select a row to delete");
        return;
    }
    if (a->pending_delete_id == id && a->pending_delete_view == a->view) {
        char cmd[64];
        snprintf(cmd, sizeof(cmd), "DEL %d YES", id);
        run_command(a, cmd);
        return;
    }
    a->pending_delete_id = id;
    a->pending_delete_view = a->view;
    char line[64];
    snprintf(line, sizeof(line), "DEL %d YES", id);
    set_cmdline(a, line);
    set_status(a, "Confirm delete of #%d: press Enter (or Esc to cancel)", id);
}

static int split_pipe(char *s, char **fields, int maxf)
{
    int n = 0;
    char *p = s;
    while (n < maxf) {
        fields[n++] = p;
        char *bar = strchr(p, '|');
        if (!bar) {
            break;
        }
        *bar = '\0';
        p = bar + 1;
    }
    return n;
}

static void run_command(App *a, const char *raw)
{
    char buf[280];
    snprintf(buf, sizeof(buf), "%s", raw);
    char *p = buf;
    while (*p && isspace((unsigned char)*p)) p++;
    if (!*p) return;
    char *end = p + strlen(p);
    while (end > p && isspace((unsigned char)end[-1])) *--end = '\0';

    char verb[32] = {0}, arg[240] = {0};
    sscanf(p, "%31s %239[^\n]", verb, arg);
    for (char *c = verb; *c; c++) *c = (char)toupper((unsigned char)*c);

    /* Bare Q / QUIT / EXIT leave the app. "Q <filters>" is advanced search. */
    if (!strcmp(verb, "QUIT") || !strcmp(verb, "EXIT") ||
        (!strcmp(verb, "Q") && !arg[0])) {
        a->running = false;
        return;
    }
    if (!strcmp(verb, "HELP") || !strcmp(verb, "H")) {
        switch_view(a, VIEW_HELP);
        return;
    }
    if (!strcmp(verb, "SAVE")) {
        if (shop_db_save(a->db)) {
            audit(a, "SAVE", "db", 0, "manual");
            set_status(a, "Saved (atomic) to %s", a->db->data_dir);
        } else {
            set_status(a, "Save failed: %s", shop_db_last_error(a->db));
        }
        return;
    }
    if (!strcmp(verb, "BACKUP")) {
        char path[320];
        if (shop_db_backup_now(a->db, path, sizeof(path))) {
            audit(a, "BACKUP", "db", 0, path);
            set_status(a, "Snapshot written: %s", path);
        } else {
            set_status(a, "Backup failed: %s", shop_db_last_error(a->db));
        }
        return;
    }
    if (!strcmp(verb, "REPORT") || !strcmp(verb, "EXPORT")) {
        char path[320];
        time_t now = time(NULL);
        struct tm tm;
        shop_localtime(&now, &tm);
        char stamp[32];
        strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M", &tm);
        snprintf(path, sizeof(path), "%s/reports/daily-%s.txt", a->db->data_dir, stamp);
        char dir[300];
        snprintf(dir, sizeof(dir), "%s/reports", a->db->data_dir);
        mkdir(dir, 0755);
        if (shop_export_daily_report(a->db, path)) {
            audit(a, "REPORT", "file", 0, path);
            set_status(a, "Report: %s", path);
        } else {
            set_status(a, "Report export failed");
        }
        return;
    }
    if (!strcmp(verb, "PRINT")) {
        int id = atoi(arg);
        if (id <= 0) {
            id = selected_entity_id(a);
        }
        if (id <= 0) {
            set_status(a, "Usage: PRINT <wo_id>");
            return;
        }
        char path[320];
        snprintf(path, sizeof(path), "%s/tickets/WO-%d.txt", a->db->data_dir, id);
        char dir[300];
        snprintf(dir, sizeof(dir), "%s/tickets", a->db->data_dir);
        mkdir(dir, 0755);
        if (shop_wo_print_ticket(a->db, id, path)) {
            audit(a, "PRINT", "workorder", id, path);
            set_status(a, "Ticket printed: %s", path);
        } else {
            set_status(a, "PRINT failed (unknown WO?)");
        }
        return;
    }
    if (!strcmp(verb, "VERSION")) {
        set_status(a, "%s", RIDGEWAY_VERSION_STRING);
        return;
    }
    if (!strcmp(verb, "Q") || !strcmp(verb, "AS") || !strcmp(verb, "ADVSEARCH")) {
        char err[80] = {0};
        if (!shop_search_parse(arg, &a->search, err, sizeof(err))) {
            set_status(a, "%s", err[0] ? err : "Bad search query");
            return;
        }
        a->view = VIEW_SEARCH;
        a->filter[0] = '\0';
        rebuild_hits(a);
        fill_detail_for_selection(a);
        char desc[120];
        shop_search_describe(&a->search, desc, sizeof(desc));
        set_status(a, "Search %s -> %d hits", desc, a->hit_count);
        audit(a, "SEARCH", "advanced", a->hit_count, desc);
        return;
    }
    if (!strcmp(verb, "QCLEAR") || !strcmp(verb, "ASCLEAR")) {
        shop_search_query_clear(&a->search);
        a->filter[0] = '\0';
        if (a->view == VIEW_SEARCH) {
            rebuild_hits(a);
            fill_detail_for_selection(a);
        }
        set_status(a, "Advanced search cleared");
        return;
    }
    if (!strcmp(verb, "FIND") || !strcmp(verb, "SEARCH") || !strcmp(verb, "/")) {
        /* If arg contains key=value, treat as advanced search */
        if (strchr(arg, '=')) {
            char rewritten[280];
            snprintf(rewritten, sizeof(rewritten), "Q %s", arg);
            run_command(a, rewritten);
            return;
        }
        snprintf(a->filter, sizeof(a->filter), "%s", arg);
        rebuild_hits(a);
        fill_detail_for_selection(a);
        set_status(a, "Filter \"%s\" - %d hits", a->filter, a->hit_count);
        return;
    }
    if (!strcmp(verb, "CLEAR")) {
        a->filter[0] = '\0';
        rebuild_hits(a);
        fill_detail_for_selection(a);
        set_status(a, "Filter cleared");
        return;
    }
    if (!strcmp(verb, "DESK")) { switch_view(a, VIEW_DESK); return; }
    if (!strcmp(verb, "CUST") || !strcmp(verb, "CUSTOMERS")) { switch_view(a, VIEW_CUSTOMERS); return; }
    if (!strcmp(verb, "CARS") || !strcmp(verb, "VEHICLES")) { switch_view(a, VIEW_CARS); return; }
    if (!strcmp(verb, "PARTS")) { switch_view(a, VIEW_PARTS); return; }
    if (!strcmp(verb, "WO") || !strcmp(verb, "WORK")) { switch_view(a, VIEW_WO); return; }
    if (!strcmp(verb, "INV") || !strcmp(verb, "INVOICE") || !strcmp(verb, "INVOICES")) {
        switch_view(a, VIEW_INVOICES);
        return;
    }
    if (!strcmp(verb, "RCPT") || !strcmp(verb, "RECEIPT") || !strcmp(verb, "RECEIPTS")) {
        switch_view(a, VIEW_RECEIPTS);
        return;
    }
    if (!strcmp(verb, "FINDVIEW") || !strcmp(verb, "ADVFIND")) {
        switch_view(a, VIEW_SEARCH);
        return;
    }
    if (!strcmp(verb, "STAFF")) { switch_view(a, VIEW_STAFF); return; }

    /* READ: SHOW / GET / VIEW <id> */
    if (!strcmp(verb, "SHOW") || !strcmp(verb, "GET") || !strcmp(verb, "VIEW") ||
        !strcmp(verb, "READ")) {
        int id = atoi(arg);
        if (id <= 0) {
            set_status(a, "Usage: SHOW <id> (on current list)");
            return;
        }
        select_entity_id(a, id);
        if (selected_entity_id(a) == id) {
            set_status(a, "Showing #%d", id);
        } else {
            set_status(a, "Not found on this screen: #%d", id);
        }
        return;
    }

    /* CREATE aliases -> ADD on the right screen */
    if (!strcmp(verb, "NEW") || !strcmp(verb, "CREATE") || !strcmp(verb, "NEWCUST") ||
        !strcmp(verb, "NEWWO") || !strcmp(verb, "NEWCAR") || !strcmp(verb, "NEWPART") ||
        !strcmp(verb, "NEWSTAFF")) {
        if (!strcmp(verb, "NEWCUST")) {
            switch_view(a, VIEW_CUSTOMERS);
        } else if (!strcmp(verb, "NEWWO")) {
            switch_view(a, VIEW_WO);
        } else if (!strcmp(verb, "NEWCAR")) {
            switch_view(a, VIEW_CARS);
        } else if (!strcmp(verb, "NEWPART")) {
            switch_view(a, VIEW_PARTS);
        } else if (!strcmp(verb, "NEWSTAFF")) {
            switch_view(a, VIEW_STAFF);
        }
        if (!arg[0]) {
            prefill_add(a);
            return;
        }
        char rewritten[280];
        snprintf(rewritten, sizeof(rewritten), "ADD %s", arg);
        run_command(a, rewritten);
        return;
    }

    /* -------- ADD (Create) -------- */
    if (!strcmp(verb, "ADD")) {
        char tmp[240];
        snprintf(tmp, sizeof(tmp), "%s", arg);
        char *f[12] = {0};
        int nf = split_pipe(tmp, f, 12);

        if (a->view == VIEW_CUSTOMERS || (!arg[0])) {
            if (a->view != VIEW_CUSTOMERS && a->view != VIEW_CARS &&
                a->view != VIEW_PARTS && a->view != VIEW_WO && a->view != VIEW_STAFF) {
                set_status(a, "Switch to a list screen, then ADD");
                return;
            }
        }

        if (a->view == VIEW_CUSTOMERS) {
            if (nf < 1 || !f[0][0]) {
                set_status(a, "ADD Name|Phone|Email|Address|Notes");
                return;
            }
            Customer c;
            memset(&c, 0, sizeof(c));
            snprintf(c.name, sizeof(c.name), "%s", f[0]);
            if (nf > 1) snprintf(c.phone, sizeof(c.phone), "%s", f[1]);
            if (nf > 2) snprintf(c.email, sizeof(c.email), "%s", f[2]);
            if (nf > 3) snprintf(c.address, sizeof(c.address), "%s", f[3]);
            if (nf > 4) snprintf(c.notes, sizeof(c.notes), "%s", f[4]);
            c.active = true;
            ShopValidation vv = shop_validate_customer(&c);
            if (!vv.ok) {
                set_status(a, "Validation: %s", vv.message);
                return;
            }
            int id = shop_add_customer(a->db, &c);
            after_mutate(a, id);
            audit(a, "CREATE", "customer", id, c.name);
            set_status(a, "Created customer #%d", id);
            return;
        }
        if (a->view == VIEW_CARS) {
            if (nf < 7) {
                set_status(a, "ADD Year|Make|Model|Color|Miles|Price|VIN|Status");
                return;
            }
            Vehicle v;
            memset(&v, 0, sizeof(v));
            v.year = atoi(f[0]);
            snprintf(v.make, sizeof(v.make), "%s", f[1]);
            snprintf(v.model, sizeof(v.model), "%s", f[2]);
            snprintf(v.color, sizeof(v.color), "%s", f[3]);
            v.mileage = atoi(f[4]);
            v.price = atof(f[5]);
            snprintf(v.vin, sizeof(v.vin), "%s", f[6]);
            v.status = (nf > 7) ? atoi(f[7]) : VEH_ON_LOT;
            ShopValidation vv = shop_validate_vehicle(&v);
            if (!vv.ok) {
                set_status(a, "Validation: %s", vv.message);
                return;
            }
            int id = shop_add_vehicle(a->db, &v);
            after_mutate(a, id);
            audit(a, "CREATE", "vehicle", id, v.vin);
            set_status(a, "Created vehicle #%d", id);
            return;
        }
        if (a->view == VIEW_PARTS) {
            if (nf < 8) {
                set_status(a, "ADD SKU|Name|Category|Qty|Reorder|Cost|Price|Bin");
                return;
            }
            Part part;
            memset(&part, 0, sizeof(part));
            snprintf(part.sku, sizeof(part.sku), "%s", f[0]);
            snprintf(part.name, sizeof(part.name), "%s", f[1]);
            snprintf(part.category, sizeof(part.category), "%s", f[2]);
            part.qty = atoi(f[3]);
            part.reorder_at = atoi(f[4]);
            part.cost = atof(f[5]);
            part.price = atof(f[6]);
            snprintf(part.location, sizeof(part.location), "%s", f[7]);
            part.active = true;
            ShopValidation vv = shop_validate_part(&part);
            if (!vv.ok) {
                set_status(a, "Validation: %s", vv.message);
                return;
            }
            int id = shop_add_part(a->db, &part);
            after_mutate(a, id);
            audit(a, "CREATE", "part", id, part.sku);
            set_status(a, "Created part #%d %s", id, part.sku);
            return;
        }
        if (a->view == VIEW_WO) {
            int cid = 0, vid = 0, tid = 0;
            int csid = a->cfg ? a->cfg->default_cs_id : 13;
            char desc[SHOP_DESC_LEN] = {0};
            if (nf >= 5) {
                cid = atoi(f[0]);
                vid = atoi(f[1]);
                tid = atoi(f[2]);
                csid = atoi(f[3]);
                snprintf(desc, sizeof(desc), "%s", f[4]);
            } else if (nf == 2) {
                cid = atoi(f[0]);
                snprintf(desc, sizeof(desc), "%s", f[1]);
            } else if (sscanf(arg, "%d %159[^\n]", &cid, desc) >= 1 && cid > 0) {
                /* space-separated: ADD <cust_id> <description> */
            } else {
                set_status(a, "ADD CustID|VehID|TechID|CsID|Description");
                return;
            }
            WorkOrder w;
            memset(&w, 0, sizeof(w));
            w.customer_id = cid;
            w.vehicle_id = vid;
            w.tech_id = tid;
            w.cs_id = csid;
            w.status = tid ? WO_IN_PROGRESS : WO_OPEN;
            w.labor_rate = a->cfg ? a->cfg->labor_rate : 129.0;
            today(w.opened, sizeof(w.opened));
            snprintf(w.description, sizeof(w.description), "%s",
                     desc[0] ? desc : "New repair request");
            ShopValidation vv = shop_validate_workorder(a->db, &w);
            if (!vv.ok) {
                set_status(a, "Validation: %s", vv.message);
                return;
            }
            int id = shop_add_workorder(a->db, &w);
            after_mutate(a, id);
            audit(a, "CREATE", "workorder", id, w.description);
            set_status(a, "Created work order #%d", id);
            return;
        }
        if (a->view == VIEW_STAFF) {
            if (nf < 2) {
                set_status(a, "ADD Name|Role|Phone|Station");
                return;
            }
            Staff s;
            memset(&s, 0, sizeof(s));
            snprintf(s.name, sizeof(s.name), "%s", f[0]);
            s.role = atoi(f[1]);
            if (nf > 2) snprintf(s.phone, sizeof(s.phone), "%s", f[2]);
            if (nf > 3) snprintf(s.bay_or_desk, sizeof(s.bay_or_desk), "%s", f[3]);
            s.active = true;
            ShopValidation vv = shop_validate_staff(&s);
            if (!vv.ok) {
                set_status(a, "Validation: %s", vv.message);
                return;
            }
            int id = shop_add_staff(a->db, &s);
            after_mutate(a, id);
            audit(a, "CREATE", "staff", id, s.name);
            set_status(a, "Created staff #%d", id);
            return;
        }
        set_status(a, "ADD on Customers, Cars, Parts, WO, or Staff");
        return;
    }

    /* -------- EDIT / UPDATE -------- */
    if (!strcmp(verb, "EDIT") || !strcmp(verb, "UPD") || !strcmp(verb, "UPDATE")) {
        int id = 0;
        char rest[240] = {0};
        if (sscanf(arg, "%d %239[^\n]", &id, rest) < 1 || id <= 0) {
            prefill_edit(a);
            return;
        }
        if (!rest[0]) {
            /* EDIT <id> alone: jump and prefill */
            select_entity_id(a, id);
            prefill_edit(a);
            return;
        }
        char tmp[240];
        snprintf(tmp, sizeof(tmp), "%s", rest);
        char *f[12] = {0};
        int nf = split_pipe(tmp, f, 12);

        if (a->view == VIEW_CUSTOMERS) {
            Customer *cur = shop_find_customer(a->db, id);
            if (!cur || nf < 1) {
                set_status(a, "EDIT <id> Name|Phone|Email|Address|Notes");
                return;
            }
            Customer c = *cur;
            snprintf(c.name, sizeof(c.name), "%s", f[0]);
            if (nf > 1) snprintf(c.phone, sizeof(c.phone), "%s", f[1]);
            if (nf > 2) snprintf(c.email, sizeof(c.email), "%s", f[2]);
            if (nf > 3) snprintf(c.address, sizeof(c.address), "%s", f[3]);
            if (nf > 4) snprintf(c.notes, sizeof(c.notes), "%s", f[4]);
            ShopValidation vv = shop_validate_customer(&c);
            if (!vv.ok) {
                set_status(a, "Validation: %s", vv.message);
                return;
            }
            shop_update_customer(a->db, id, &c);
            after_mutate(a, id);
            audit(a, "UPDATE", "customer", id, c.name);
            set_status(a, "Updated customer #%d", id);
            return;
        }
        if (a->view == VIEW_CARS) {
            Vehicle *cur = shop_find_vehicle(a->db, id);
            if (!cur || nf < 6) {
                set_status(a, "EDIT <id> Year|Make|Model|Color|Miles|Price|VIN|Status|Notes");
                return;
            }
            Vehicle v = *cur;
            v.year = atoi(f[0]);
            snprintf(v.make, sizeof(v.make), "%s", f[1]);
            snprintf(v.model, sizeof(v.model), "%s", f[2]);
            snprintf(v.color, sizeof(v.color), "%s", f[3]);
            v.mileage = atoi(f[4]);
            v.price = atof(f[5]);
            if (nf > 6) snprintf(v.vin, sizeof(v.vin), "%s", f[6]);
            if (nf > 7) v.status = atoi(f[7]);
            if (nf > 8) snprintf(v.notes, sizeof(v.notes), "%s", f[8]);
            ShopValidation vv = shop_validate_vehicle(&v);
            if (!vv.ok) {
                set_status(a, "Validation: %s", vv.message);
                return;
            }
            shop_update_vehicle(a->db, id, &v);
            after_mutate(a, id);
            audit(a, "UPDATE", "vehicle", id, v.vin);
            set_status(a, "Updated vehicle #%d", id);
            return;
        }
        if (a->view == VIEW_PARTS) {
            Part *cur = shop_find_part(a->db, id);
            if (!cur || nf < 8) {
                set_status(a, "EDIT <id> SKU|Name|Category|Qty|Reorder|Cost|Price|Bin");
                return;
            }
            Part part = *cur;
            snprintf(part.sku, sizeof(part.sku), "%s", f[0]);
            snprintf(part.name, sizeof(part.name), "%s", f[1]);
            snprintf(part.category, sizeof(part.category), "%s", f[2]);
            part.qty = atoi(f[3]);
            part.reorder_at = atoi(f[4]);
            part.cost = atof(f[5]);
            part.price = atof(f[6]);
            snprintf(part.location, sizeof(part.location), "%s", f[7]);
            ShopValidation vv = shop_validate_part(&part);
            if (!vv.ok) {
                set_status(a, "Validation: %s", vv.message);
                return;
            }
            shop_update_part(a->db, id, &part);
            after_mutate(a, id);
            audit(a, "UPDATE", "part", id, part.sku);
            set_status(a, "Updated part #%d", id);
            return;
        }
        if (a->view == VIEW_WO) {
            WorkOrder *cur = shop_find_workorder(a->db, id);
            if (!cur || nf < 5) {
                set_status(a, "EDIT <id> Cust|Veh|Tech|CS|Status|Hrs|Rate|Parts$|Desc");
                return;
            }
            WorkOrder w = *cur;
            w.customer_id = atoi(f[0]);
            w.vehicle_id = atoi(f[1]);
            w.tech_id = atoi(f[2]);
            w.cs_id = atoi(f[3]);
            w.status = atoi(f[4]);
            if (nf > 5) w.labor_hours = atof(f[5]);
            if (nf > 6) w.labor_rate = atof(f[6]);
            if (nf > 7) w.parts_total = atof(f[7]);
            if (nf > 8) snprintf(w.description, sizeof(w.description), "%s", f[8]);
            if (w.status == WO_CLOSED && !w.closed[0]) {
                today(w.closed, sizeof(w.closed));
            }
            ShopValidation vv = shop_validate_workorder(a->db, &w);
            if (!vv.ok) {
                set_status(a, "Validation: %s", vv.message);
                return;
            }
            shop_update_workorder(a->db, id, &w);
            after_mutate(a, id);
            audit(a, "UPDATE", "workorder", id, w.description);
            set_status(a, "Updated work order #%d", id);
            return;
        }
        if (a->view == VIEW_STAFF) {
            Staff *cur = shop_find_staff(a->db, id);
            if (!cur || nf < 2) {
                set_status(a, "EDIT <id> Name|Role|Phone|Station");
                return;
            }
            Staff s = *cur;
            snprintf(s.name, sizeof(s.name), "%s", f[0]);
            s.role = atoi(f[1]);
            if (nf > 2) snprintf(s.phone, sizeof(s.phone), "%s", f[2]);
            if (nf > 3) snprintf(s.bay_or_desk, sizeof(s.bay_or_desk), "%s", f[3]);
            ShopValidation vv = shop_validate_staff(&s);
            if (!vv.ok) {
                set_status(a, "Validation: %s", vv.message);
                return;
            }
            shop_update_staff(a->db, id, &s);
            after_mutate(a, id);
            audit(a, "UPDATE", "staff", id, s.name);
            set_status(a, "Updated staff #%d", id);
            return;
        }
        set_status(a, "EDIT on the matching list screen");
        return;
    }

    /* -------- DELETE -------- */
    if (!strcmp(verb, "DEL") || !strcmp(verb, "DELETE") || !strcmp(verb, "RM")) {
        int id = 0;
        char conf[32] = {0};
        sscanf(arg, "%d %31s", &id, conf);
        if (id <= 0) {
            id = selected_entity_id(a);
        }
        if (id <= 0) {
            set_status(a, "Usage: DEL <id> [YES]");
            return;
        }
        bool need_confirm = !a->cfg || a->cfg->require_delete_confirm;
        bool confirmed = !strcasecmp(conf, "YES") || !strcasecmp(conf, "CONFIRM") ||
                         !strcasecmp(conf, "Y") ||
                         (a->pending_delete_id == id && a->pending_delete_view == a->view);
        if (need_confirm && !confirmed) {
            a->pending_delete_id = id;
            a->pending_delete_view = a->view;
            set_status(a, "Confirm: DEL %d YES   (or press Del again / Enter on DEL %d)", id, id);
            char line[48];
            snprintf(line, sizeof(line), "DEL %d YES", id);
            set_cmdline(a, line);
            return;
        }
        ShopValidation gate = {.ok = true};
        const char *what = "record";
        switch (a->view) {
        case VIEW_CUSTOMERS:
            gate = shop_can_delete_customer(a->db, id);
            what = "customer";
            break;
        case VIEW_CARS:
            gate = shop_can_delete_vehicle(a->db, id);
            what = "vehicle";
            break;
        case VIEW_PARTS:
            gate = shop_can_delete_part(a->db, id);
            what = "part";
            break;
        case VIEW_WO:
            gate = shop_can_delete_workorder(a->db, id);
            what = "work order";
            break;
        case VIEW_INVOICES:
            gate.ok = shop_find_invoice(a->db, id) != NULL;
            if (!gate.ok) {
                snprintf(gate.message, sizeof(gate.message), "Invoice not found");
            } else if (shop_find_invoice(a->db, id)->status == INV_PAID) {
                gate.ok = false;
                snprintf(gate.message, sizeof(gate.message), "Void paid invoices instead of deleting");
            }
            what = "invoice";
            break;
        case VIEW_RECEIPTS:
            gate.ok = shop_find_receipt(a->db, id) != NULL;
            if (!gate.ok) {
                snprintf(gate.message, sizeof(gate.message), "Receipt not found");
            }
            what = "receipt";
            break;
        case VIEW_STAFF:
            gate = shop_can_delete_staff(a->db, id);
            what = "staff";
            break;
        default:
            set_status(a, "Open a list screen to delete");
            return;
        }
        if (!gate.ok) {
            set_status(a, "Blocked: %s", gate.message);
            return;
        }
        bool ok = false;
        switch (a->view) {
        case VIEW_CUSTOMERS: ok = shop_delete_customer(a->db, id); break;
        case VIEW_CARS: ok = shop_delete_vehicle(a->db, id); break;
        case VIEW_PARTS: ok = shop_delete_part(a->db, id); break;
        case VIEW_WO: ok = shop_delete_workorder(a->db, id); break;
        case VIEW_INVOICES: ok = shop_invoice_delete(a->db, id); break;
        case VIEW_RECEIPTS: ok = shop_receipt_delete(a->db, id); break;
        case VIEW_STAFF: ok = shop_delete_staff(a->db, id); break;
        default: break;
        }
        a->pending_delete_id = 0;
        after_mutate(a, 0);
        if (ok) {
            audit(a, "DELETE", what, id, "confirmed");
            set_status(a, "Deleted %s #%d", what, id);
        } else {
            set_status(a, "Delete failed for #%d", id);
        }
        return;
    }

    /* Soft deactivate */
    if (!strcmp(verb, "DEACTIVATE") || !strcmp(verb, "OFF")) {
        int id = atoi(arg);
        if (id <= 0) id = selected_entity_id(a);
        bool ok = false;
        const char *ent = "record";
        if (a->view == VIEW_CUSTOMERS) {
            ok = shop_deactivate_customer(a->db, id);
            ent = "customer";
        } else if (a->view == VIEW_PARTS) {
            ok = shop_deactivate_part(a->db, id);
            ent = "part";
        } else if (a->view == VIEW_STAFF) {
            ok = shop_deactivate_staff(a->db, id);
            ent = "staff";
        }
        after_mutate(a, id);
        if (ok) {
            audit(a, "DEACTIVATE", ent, id, "");
        }
        set_status(a, ok ? "Deactivated #%d" : "Deactivate failed", id);
        return;
    }

    /* Domain helpers */
    if (!strcmp(verb, "STATUS")) {
        int id = 0, st = 0;
        if (sscanf(arg, "%d %d", &id, &st) == 2) {
            bool ok = false;
            if (a->view == VIEW_CARS) {
                ok = shop_set_vehicle_status(a->db, id, st);
                set_status(a, ok ? "Vehicle #%d -> %s" : "Status failed",
                           id, vehicle_status_name(st));
                if (ok) {
                    audit(a, "STATUS", "vehicle", id, vehicle_status_name(st));
                }
            } else {
                ok = shop_set_wo_status(a->db, id, st);
                set_status(a, ok ? "WO #%d -> %s" : "Status failed",
                           id, wo_status_name(st));
                if (ok) {
                    audit(a, "STATUS", "workorder", id, wo_status_name(st));
                }
            }
            after_mutate(a, id);
        } else {
            set_status(a, "Usage: STATUS <id> <code>");
        }
        return;
    }
    if (!strcmp(verb, "ASSIGN")) {
        int wo = 0, tech = 0;
        if (sscanf(arg, "%d %d", &wo, &tech) == 2 && shop_assign_tech(a->db, wo, tech)) {
            after_mutate(a, wo);
            char detail[48];
            snprintf(detail, sizeof(detail), "tech=%d", tech);
            audit(a, "ASSIGN", "workorder", wo, detail);
            set_status(a, "Assigned tech #%d to WO #%d", tech, wo);
        } else {
            set_status(a, "Usage: ASSIGN <wo_id> <tech_id>");
        }
        return;
    }
    if (!strcmp(verb, "STOCK") || !strcmp(verb, "ADJ")) {
        char key[32];
        int delta = 0;
        if (sscanf(arg, "%31s %d", key, &delta) == 2) {
            Part *part = isdigit((unsigned char)key[0])
                             ? shop_find_part(a->db, atoi(key))
                             : shop_find_part_sku(a->db, key);
            if (part && shop_adjust_part_qty(a->db, part->id, delta)) {
                after_mutate(a, part->id);
                char detail[48];
                snprintf(detail, sizeof(detail), "delta=%d qty=%d", delta, part->qty);
                audit(a, "STOCK", "part", part->id, detail);
                set_status(a, "%s qty now %d", part->sku, part->qty);
            } else {
                set_status(a, "Stock adjust failed");
            }
        } else {
            set_status(a, "Usage: STOCK <sku|id> <+/-qty>");
        }
        return;
    }
    if (!strcmp(verb, "SELL")) {
        int vid = 0, cid = 0;
        if (sscanf(arg, "%d %d", &vid, &cid) == 2 && shop_sell_vehicle(a->db, vid, cid)) {
            after_mutate(a, vid);
            char detail[48];
            snprintf(detail, sizeof(detail), "customer=%d", cid);
            audit(a, "SELL", "vehicle", vid, detail);
            set_status(a, "Sold vehicle #%d to customer #%d", vid, cid);
        } else {
            set_status(a, "Usage: SELL <vehicle_id> <customer_id>");
        }
        return;
    }

    /* ---- Work order lines ---- */
    if (!strcmp(verb, "WOLINE") || !strcmp(verb, "WOL")) {
        int wo = 0;
        char rest[200] = {0};
        if (sscanf(arg, "%d %199[^\n]", &wo, rest) < 1 || wo <= 0) {
            wo = selected_entity_id(a);
            snprintf(rest, sizeof(rest), "%s", arg);
        }
        if (wo <= 0) {
            set_status(a, "Usage: WOLINE <wo> kind|sku|desc|qty|price|hours");
            return;
        }
        char tmp[200];
        snprintf(tmp, sizeof(tmp), "%s", rest);
        char *f[8] = {0};
        int nf = split_pipe(tmp, f, 8);
        if (nf < 3) {
            set_status(a, "WOLINE wo kind|sku|desc|qty|price|hours  kind=0/1/2");
            return;
        }
        WoLine line = {0};
        line.workorder_id = wo;
        line.kind = atoi(f[0]);
        snprintf(line.sku, sizeof(line.sku), "%s", f[1]);
        snprintf(line.description, sizeof(line.description), "%s", f[2]);
        line.qty = nf > 3 ? atof(f[3]) : 1.0;
        line.unit_price = nf > 4 ? atof(f[4]) : 0.0;
        line.hours = nf > 5 ? atof(f[5]) : 0.0;
        int id = shop_wo_add_line(a->db, &line);
        after_mutate(a, wo);
        if (id > 0) {
            audit(a, "WOLINE", "workorder", wo, line.description);
            set_status(a, "Added WO line #%d on WO #%d", id, wo);
        } else {
            set_status(a, "WOLINE failed");
        }
        return;
    }
    if (!strcmp(verb, "WOSYNC")) {
        int wo = atoi(arg);
        if (wo <= 0) {
            wo = selected_entity_id(a);
        }
        int n = shop_wo_ensure_lines(a->db, wo);
        after_mutate(a, wo);
        set_status(a, n >= 0 ? "WO #%d has %d line(s)" : "WOSYNC failed", wo, n);
        return;
    }

    /* ---- Invoice module ---- */
    if (!strcmp(verb, "INVOICE") || !strcmp(verb, "MKINV") || !strcmp(verb, "BILL")) {
        int wo = atoi(arg);
        if (wo <= 0) {
            wo = selected_entity_id(a);
        }
        double tax = 0.07;
        char *sp = strchr(arg, ' ');
        if (sp) {
            tax = atof(sp + 1);
        }
        int id = shop_invoice_from_workorder(a->db, wo, tax);
        after_mutate(a, id);
        if (id > 0) {
            audit(a, "CREATE", "invoice", id, "from_wo");
            switch_view(a, VIEW_INVOICES);
            select_entity_id(a, id);
            set_status(a, "Invoice #%d created from WO #%d", id, wo);
        } else {
            set_status(a, "INVOICE failed (need valid WO)");
        }
        return;
    }
    if (!strcmp(verb, "INVSTATUS")) {
        int id = 0, st = 0;
        if (sscanf(arg, "%d %d", &id, &st) == 2 && shop_invoice_set_status(a->db, id, st)) {
            after_mutate(a, id);
            audit(a, "STATUS", "invoice", id, invoice_status_name(st));
            set_status(a, "Invoice #%d -> %s", id, invoice_status_name(st));
        } else {
            set_status(a, "Usage: INVSTATUS <id> <0draft 1sent 2partial 3paid 4void>");
        }
        return;
    }
    if (!strcmp(verb, "INVPRINT")) {
        int id = atoi(arg);
        if (id <= 0) {
            id = selected_entity_id(a);
        }
        char dir[300], path[340];
        snprintf(dir, sizeof(dir), "%s/invoices", a->db->data_dir);
        mkdir(dir, 0755);
        snprintf(path, sizeof(path), "%s/INV-%d.txt", dir, id);
        if (shop_invoice_print(a->db, id, path)) {
            audit(a, "PRINT", "invoice", id, path);
            set_status(a, "Invoice printed: %s", path);
        } else {
            set_status(a, "INVPRINT failed");
        }
        return;
    }

    /* ---- Receipt / payment module ---- */
    if (!strcmp(verb, "PAY") || !strcmp(verb, "TAKEPAY")) {
        int inv_id = 0;
        double amount = 0.0;
        char method_s[24] = "card";
        if (sscanf(arg, "%d %lf %23s", &inv_id, &amount, method_s) < 2) {
            set_status(a, "Usage: PAY <invoice_id> <amount> [cash|card|check]");
            return;
        }
        if (inv_id <= 0) {
            inv_id = selected_entity_id(a);
        }
        int method = PAY_CARD;
        pay_method_parse(method_s, &method);
        int cashier = a->cfg ? a->cfg->default_cs_id : 0;
        int rid = shop_receipt_pay_invoice(a->db, inv_id, amount, method, cashier, "counter payment");
        after_mutate(a, rid);
        if (rid > 0) {
            audit(a, "PAY", "invoice", inv_id, method_s);
            switch_view(a, VIEW_RECEIPTS);
            select_entity_id(a, rid);
            set_status(a, "Receipt #%d recorded for invoice #%d", rid, inv_id);
        } else {
            set_status(a, "PAY failed (check invoice/balance)");
        }
        return;
    }
    if (!strcmp(verb, "RCPPRINT")) {
        int id = atoi(arg);
        if (id <= 0) {
            id = selected_entity_id(a);
        }
        char dir[300], path[340];
        snprintf(dir, sizeof(dir), "%s/receipts", a->db->data_dir);
        mkdir(dir, 0755);
        snprintf(path, sizeof(path), "%s/RCP-%d.txt", dir, id);
        if (shop_receipt_print(a->db, id, path)) {
            audit(a, "PRINT", "receipt", id, path);
            set_status(a, "Receipt printed: %s", path);
        } else {
            set_status(a, "RCPPRINT failed");
        }
        return;
    }

    /* ---- Network / internet / email ---- */
    if (!strcmp(verb, "NETSTATUS") || !strcmp(verb, "ONLINE") || !strcmp(verb, "NETCHECK")) {
        if (!a->cfg) {
            set_status(a, "No config loaded");
            return;
        }
        ShopNetResult r = shop_net_check_internet(a->cfg);
        audit(a, r.ok ? "NET_OK" : "NET_FAIL", "network", 0, r.message);
        set_status(a, "%s", r.message);
        return;
    }
    if (!strcmp(verb, "NETHOST")) {
        char host[128] = {0};
        int port = 443;
        if (sscanf(arg, "%127s %d", host, &port) < 1 || !host[0]) {
            set_status(a, "Usage: NETHOST <host> [port]");
            return;
        }
        int timeout = a->cfg ? a->cfg->net_timeout_ms : 3000;
        ShopNetResult r = shop_net_check_host(host, port, timeout);
        set_status(a, "%s", r.message);
        return;
    }
    if (!strcmp(verb, "NETPRINT")) {
        char kind[24] = {0};
        int id = 0;
        if (sscanf(arg, "%23s %d", kind, &id) < 2) {
            set_status(a, "Usage: NETPRINT wo|inv|rcpt <id>");
            return;
        }
        ShopDocKind dk = SHOP_DOC_WO;
        if (!strcasecmp(kind, "inv") || !strcasecmp(kind, "invoice")) {
            dk = SHOP_DOC_INVOICE;
        } else if (!strcasecmp(kind, "rcpt") || !strcasecmp(kind, "receipt")) {
            dk = SHOP_DOC_RECEIPT;
        } else if (!strcasecmp(kind, "wo") || !strcasecmp(kind, "work") ||
                   !strcasecmp(kind, "workorder")) {
            dk = SHOP_DOC_WO;
        } else {
            set_status(a, "Usage: NETPRINT wo|inv|rcpt <id>");
            return;
        }
        ShopNetResult r = shop_net_print_doc(a->db, a->cfg, dk, id);
        audit(a, r.ok ? "NETPRINT" : "NETPRINT_FAIL", kind, id, r.message);
        set_status(a, "%s", r.message);
        return;
    }
    if (!strcmp(verb, "EMAIL") || !strcmp(verb, "MAIL")) {
        char kind[24] = {0};
        int id = 0;
        char to[128] = {0};
        int n = sscanf(arg, "%23s %d %127s", kind, &id, to);
        if (n < 2) {
            set_status(a, "Usage: EMAIL wo|inv|rcpt <id> [to@email]");
            return;
        }
        ShopDocKind dk = SHOP_DOC_INVOICE;
        if (!strcasecmp(kind, "wo") || !strcasecmp(kind, "work")) {
            dk = SHOP_DOC_WO;
        } else if (!strcasecmp(kind, "inv") || !strcasecmp(kind, "invoice")) {
            dk = SHOP_DOC_INVOICE;
        } else if (!strcasecmp(kind, "rcpt") || !strcasecmp(kind, "receipt")) {
            dk = SHOP_DOC_RECEIPT;
        } else {
            set_status(a, "Usage: EMAIL wo|inv|rcpt <id> [to@email]");
            return;
        }
        ShopNetResult r = shop_email_send_doc(a->db, a->cfg, dk, id, to[0] ? to : NULL);
        audit(a, r.ok ? "EMAIL" : "EMAIL_FAIL", kind, id, r.message);
        set_status(a, "%s", r.message);
        return;
    }
    if (!strcmp(verb, "EMAILTEST") || !strcmp(verb, "MAILTEST")) {
        char to[128] = {0};
        snprintf(to, sizeof(to), "%s", arg);
        if (!to[0] && a->cfg) {
            snprintf(to, sizeof(to), "%s", a->cfg->smtp_default_to);
        }
        if (!to[0] || !strchr(to, '@')) {
            set_status(a, "Usage: EMAILTEST to@example.com");
            return;
        }
        char dir[300], path[340];
        snprintf(dir, sizeof(dir), "%s/outbox", a->db->data_dir);
        mkdir(dir, 0755);
        snprintf(path, sizeof(path), "%s/email-test.txt", dir);
        FILE *fp = fopen(path, "w");
        if (!fp) {
            set_status(a, "Cannot write test body");
            return;
        }
        fprintf(fp, "Ridgeway Auto Pro email test.\nShop: %s\n",
                a->cfg && a->cfg->shop_name[0] ? a->cfg->shop_name : "Ridgeway");
        fclose(fp);
        ShopNetResult r = shop_email_send_file(a->cfg, to, "Ridgeway email test", path);
        audit(a, r.ok ? "EMAILTEST" : "EMAILTEST_FAIL", "mail", 0, r.message);
        set_status(a, "%s", r.message);
        return;
    }

    set_status(a, "Unknown - HELP | NETSTATUS | NETPRINT | EMAIL | Q | INVOICE | PAY");
}

/* ---------- drawing ---------- */

static void draw_header(App *a)
{
    fill_rect(a->ren, (Rect){0, 0, WIN_W, 34}, C_HEADER);
    time_t now = time(NULL);
    struct tm tm;
    shop_localtime(&now, &tm);
    char tbuf[64];
    strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M", &tm);
    char line[320];
    const char *shop = (a->cfg && a->cfg->shop_name[0]) ? a->cfg->shop_name : "Ridgeway Auto Pro";
    snprintf(line, sizeof(line),
             "  %.28s  |  v%s  |  %s  |  %.36s%s",
             shop, RIDGEWAY_VERSION, tbuf, a->db->data_dir, a->db->dirty ? " *" : "");
    draw_text(a, 6, 8, line, C_HDR_FG, false);
}

static void draw_tabs(App *a)
{
    int x = 8, y = 42;
    for (int i = 0; i < VIEW_COUNT; i++) {
        int tw = 0, th = 0;
        SDL_Texture *tex = mktext(a->ren, a->font_sm, TABS[i], C_ORANGE, &tw, &th);
        int w = tw + 18;
        a->tab_rects[i] = (Rect){x, y, w, 28};
        bool on = (View)i == a->view;
        fill_rect(a->ren, a->tab_rects[i], on ? C_SEL_BG : C_PANEL);
        stroke_rect(a->ren, a->tab_rects[i], on ? C_YELLOW : C_BORDER);
        draw_text(a, x + 8, y + 6, TABS[i], on ? C_SEL_FG : C_STEEL, true);
        if (tex) SDL_DestroyTexture(tex);
        x += w + 6;
    }
}

static void draw_scrollbar(App *a, Rect track, int total, int visible, int scroll)
{
    if (total <= visible || visible <= 0) return;
    fill_rect(a->ren, track, C_BORDER);
    int th = track.h * visible / total;
    if (th < 14) th = 14;
    int maxs = total - visible;
    int ty = track.y + (maxs > 0 ? (track.h - th) * scroll / maxs : 0);
    fill_rect(a->ren, (Rect){track.x, ty, track.w, th}, C_ORANGE);
}

static void draw_desk(App *a)
{
    Rect outer = {8, 78, WIN_W - 16, WIN_H - 150};
    draw_box(a, outer, "FRONT DESK", true);

    int techs = shop_count_staff_role(a->db, ROLE_TECH);
    int parts = shop_count_staff_role(a->db, ROLE_PARTS);
    int cs = shop_count_staff_role(a->db, ROLE_CS);
    int on_lot = shop_count_vehicles_status(a->db, VEH_ON_LOT);
    int in_shop = shop_count_vehicles_status(a->db, VEH_IN_SHOP);
    int low = shop_count_low_stock(a->db);
    int open_wo = shop_count_wo_status(a->db, WO_OPEN) +
                  shop_count_wo_status(a->db, WO_IN_PROGRESS) +
                  shop_count_wo_status(a->db, WO_WAITING_PARTS);

    int inv_open = shop_count_invoice_status(a->db, INV_DRAFT) +
                   shop_count_invoice_status(a->db, INV_SENT) +
                   shop_count_invoice_status(a->db, INV_PARTIAL);
    Rect cards[5] = {
        {outer.x + 16, outer.y + 36, 260, 96},
        {outer.x + 290, outer.y + 36, 260, 96},
        {outer.x + 564, outer.y + 36, 260, 96},
        {outer.x + 838, outer.y + 36, 260, 96},
        {outer.x + 1112, outer.y + 36, 300, 96}
    };
    const char *titles[5] = {"OPEN WORK", "USED CARS", "PARTS", "CREW", "BILLING"};
    char vals[5][48];
    snprintf(vals[0], sizeof(vals[0]), "%d active tickets", open_wo);
    snprintf(vals[1], sizeof(vals[1]), "%d lot / %d shop", on_lot, in_shop);
    snprintf(vals[2], sizeof(vals[2]), "%d low stock", low);
    snprintf(vals[3], sizeof(vals[3]), "%d / %d / %d", techs, parts, cs);
    snprintf(vals[4], sizeof(vals[4]), "%d open inv / %d rcpt",
             inv_open, a->db->receipt_count);
    for (int i = 0; i < 5; i++) {
        draw_box(a, cards[i], titles[i], false);
        draw_text(a, cards[i].x + 14, cards[i].y + 44, vals[i],
                  (i == 2 && low > 0) ? C_YELLOW : C_TEXT, false);
    }

    /* Open WO board */
    Rect board = {outer.x + 16, outer.y + 150, outer.w - 32, outer.h - 180};
    draw_box(a, board, "SHOP FLOOR - OPEN / IN PROGRESS / WAITING", false);
    draw_text(a, board.x + 14, board.y + 28,
              "WO#  STATUS          TECH              CUSTOMER           DESCRIPTION",
              C_DIM, true);
    int y = board.y + 52;
    int shown = 0;
    for (int i = 0; i < a->db->workorder_count && shown < 12; i++) {
        WorkOrder *w = &a->db->workorders[i];
        if (w->status == WO_CLOSED || w->status == WO_READY) continue;
        Staff *t = shop_find_staff(a->db, w->tech_id);
        Customer *c = shop_find_customer(a->db, w->customer_id);
        char line[200];
        snprintf(line, sizeof(line),
                 "%-4d %-14s  %-16.16s  %-16.16s  %-40.40s",
                 w->id, wo_status_name(w->status),
                 t ? t->name : "(none)",
                 c ? c->name : "(none)",
                 w->description);
        draw_text(a, board.x + 14, y, line,
                  w->status == WO_WAITING_PARTS ? C_YELLOW : C_STEEL, false);
        y += ROW_H;
        shown++;
    }
    if (shown == 0) {
        draw_text(a, board.x + 14, y, "No open tickets - quiet bay.", C_DIM, false);
    }
}

static void draw_list_view(App *a, const char *title, const char *header)
{
    a->list_rect = (Rect){8, 78, (int)(WIN_W * 0.62) - 12, WIN_H - 150};
    a->detail_rect = (Rect){a->list_rect.x + a->list_rect.w + 8, 78,
                            WIN_W - a->list_rect.w - 24, WIN_H - 150};

    char cap[96];
    if (a->filter[0]) {
        snprintf(cap, sizeof(cap), "%s  [%d]  filter=\"%s\"", title, a->hit_count, a->filter);
    } else {
        snprintf(cap, sizeof(cap), "%s  [%d]", title, a->hit_count);
    }
    draw_box(a, a->list_rect, cap, true);
    draw_box(a, a->detail_rect, "DETAIL", false);

    int ix = a->list_rect.x + 12;
    int iy = a->list_rect.y + 28;
    int iw = a->list_rect.w - 30;
    int rows = (a->list_rect.h - 50) / ROW_H;
    if (rows < 1) rows = 1;
    clamp_sel(a, rows);
    fill_detail_for_selection(a);

    draw_text(a, ix, iy, header, C_DIM, true);
    Rect track = {a->list_rect.x + a->list_rect.w - 14, iy + 18, 8, rows * ROW_H};
    draw_scrollbar(a, track, a->hit_count, rows, a->scroll);

    for (int r = 0; r < rows && a->scroll + r < a->hit_count; r++) {
        int idx = a->hits[a->scroll + r];
        int y = iy + 20 + r * ROW_H;
        bool sel = (a->scroll + r) == a->selected;
        if (sel) {
            fill_rect(a->ren, (Rect){ix - 4, y - 2, iw, ROW_H}, C_SEL_BG);
        }
        char line[220] = {0};
        RGBA fg = sel ? C_SEL_FG : C_TEXT;
        switch (a->view) {
        case VIEW_CUSTOMERS: {
            Customer *c = &a->db->customers[idx];
            snprintf(line, sizeof(line), "%-4d %-22.22s %-14s %-28.28s",
                     c->id, c->name, c->phone, c->email);
            break;
        }
        case VIEW_CARS: {
            Vehicle *v = &a->db->vehicles[idx];
            snprintf(line, sizeof(line), "%-4d %d %-10.10s %-12.12s %-8.8s %7d $%8.0f %-8s",
                     v->id, v->year, v->make, v->model, v->color, v->mileage, v->price,
                     vehicle_status_name(v->status));
            if (!sel && v->status == VEH_ON_LOT) fg = C_GREEN;
            if (!sel && v->status == VEH_IN_SHOP) fg = C_YELLOW;
            if (!sel && v->status == VEH_SOLD) fg = C_DIM;
            break;
        }
        case VIEW_PARTS: {
            Part *p = &a->db->parts[idx];
            snprintf(line, sizeof(line), "%-4d %-14.14s %-28.28s %5d  $%7.2f  %-6s",
                     p->id, p->sku, p->name, p->qty, p->price, p->location);
            if (!sel && p->qty <= p->reorder_at) fg = C_YELLOW;
            break;
        }
        case VIEW_WO: {
            WorkOrder *w = &a->db->workorders[idx];
            Staff *t = shop_find_staff(a->db, w->tech_id);
            snprintf(line, sizeof(line), "%-4d %-14s %-14.14s L%-2d %-36.36s",
                     w->id, wo_status_name(w->status),
                     t ? t->name : "(none)",
                     shop_count_wo_lines(a->db, w->id), w->description);
            if (!sel && w->status == WO_WAITING_PARTS) fg = C_YELLOW;
            if (!sel && w->status == WO_READY) fg = C_GREEN;
            break;
        }
        case VIEW_INVOICES: {
            Invoice *inv = &a->db->invoices[idx];
            Customer *c = shop_find_customer(a->db, inv->customer_id);
            snprintf(line, sizeof(line), "%-4d %-10s %-8s %-16.16s $%8.2f $%7.2f",
                     inv->id, inv->number, invoice_status_name(inv->status),
                     c ? c->name : "?", inv->total, inv->paid);
            if (!sel && inv->status == INV_PAID) fg = C_GREEN;
            if (!sel && inv->status == INV_PARTIAL) fg = C_YELLOW;
            break;
        }
        case VIEW_RECEIPTS: {
            Receipt *r = &a->db->receipts[idx];
            Customer *c = shop_find_customer(a->db, r->customer_id);
            snprintf(line, sizeof(line), "%-4d %-10s %-16.16s %-6s $%8.2f  %s",
                     r->id, r->number, c ? c->name : "?",
                     pay_method_name(r->method), r->amount, r->paid_at);
            break;
        }
        case VIEW_SEARCH: {
            SearchEntity ent = a->search.entity == SEARCH_ANY ? SEARCH_CUSTOMERS : a->search.entity;
            if (ent == SEARCH_CUSTOMERS) {
                Customer *c = &a->db->customers[idx];
                snprintf(line, sizeof(line), "CUST %-4d %-22.22s %s", c->id, c->name, c->phone);
            } else if (ent == SEARCH_WORKORDERS) {
                WorkOrder *w = &a->db->workorders[idx];
                snprintf(line, sizeof(line), "WO   %-4d %-12s %-40.40s",
                         w->id, wo_status_name(w->status), w->description);
            } else if (ent == SEARCH_INVOICES) {
                Invoice *inv = &a->db->invoices[idx];
                snprintf(line, sizeof(line), "INV  %-10s %-8s $%.2f",
                         inv->number, invoice_status_name(inv->status), inv->total);
            } else if (ent == SEARCH_RECEIPTS) {
                Receipt *r = &a->db->receipts[idx];
                snprintf(line, sizeof(line), "RCP  %-10s $%.2f %s",
                         r->number, r->amount, pay_method_name(r->method));
            } else if (ent == SEARCH_VEHICLES) {
                Vehicle *v = &a->db->vehicles[idx];
                snprintf(line, sizeof(line), "VEH  %-4d %d %-8.8s %-10.10s",
                         v->id, v->year, v->make, v->model);
            } else if (ent == SEARCH_PARTS) {
                Part *p = &a->db->parts[idx];
                snprintf(line, sizeof(line), "PART %-4d %-14.14s qty=%d", p->id, p->sku, p->qty);
            } else if (ent == SEARCH_STAFF) {
                Staff *s = &a->db->staff[idx];
                snprintf(line, sizeof(line), "STAFF%-4d %-20.20s %s",
                         s->id, s->name, staff_role_name(s->role));
            }
            break;
        }
        case VIEW_STAFF: {
            Staff *s = &a->db->staff[idx];
            snprintf(line, sizeof(line), "%-4d %-22.22s %-14s %-10s %s",
                     s->id, s->name, staff_role_name(s->role), s->bay_or_desk,
                     s->active ? "ON" : "OFF");
            break;
        }
        default:
            break;
        }
        draw_text(a, ix, y, line, fg, false);
    }

    for (int i = 0; i < a->detail_lines; i++) {
        draw_text(a, a->detail_rect.x + 14, a->detail_rect.y + 32 + i * 26,
                  a->detail[i], C_STEEL, false);
    }
}

static void draw_help(App *a)
{
    Rect outer = {8, 78, WIN_W - 16, WIN_H - 150};
    draw_box(a, outer, "HELP - RIDGEWAY AUTO PRO", true);
    const char *lines[] = {
        RIDGEWAY_VERSION_STRING " - invoices, receipts, WO lines, advanced search.",
        "F5 WO  F6 Inv  F7 Rcpt  F8 Find | INVOICE <wo> | PAY | INVPRINT / RCPPRINT / NETPRINT",
        "Network: NETSTATUS | NETHOST host port | NETPRINT wo|inv|rcpt id",
        "Email: EMAIL wo|inv|rcpt id [to@email] | EMAILTEST to@email  (SMTP via curl; outbox spool)",
        "WOLINE / WOSYNC / PRINT | Q entity=invoice status=3 | SAVE BACKUP REPORT",
        "print_via=file|lp|jetdirect in shop.conf   RIDGEWAY_SMTP_PASS for SMTP auth",
        "Docs: tickets/ invoices/ receipts/ outbox/   Audit: audit.log",
        NULL
    };
    for (int i = 0; lines[i]; i++) {
        draw_text(a, outer.x + 20, outer.y + 36 + i * 26, lines[i], C_STEEL, false);
    }
}

static void draw_footer(App *a)
{
    fill_rect(a->ren, (Rect){0, WIN_H - 56, WIN_W, 22}, C_BG);
    draw_text(a, 12, WIN_H - 54, a->status, C_DIM, true);

    a->cmd_rect = (Rect){8, WIN_H - 34, WIN_W - 16, 28};
    fill_rect(a->ren, a->cmd_rect, a->cmd_focus ? C_INPUT : C_PANEL);
    stroke_rect(a->ren, a->cmd_rect, a->cmd_focus ? C_ORANGE : C_BORDER);
    char line[280];
    snprintf(line, sizeof(line), "CMD> %.240s", a->cmdline);
    draw_text(a, a->cmd_rect.x + 8, a->cmd_rect.y + 5, line, C_TEXT, false);
    if (a->cmd_focus) {
        char pref[180];
        snprintf(pref, sizeof(pref), "CMD> %.*s", a->cmd_cursor, a->cmdline);
        int tw = 0, th = 0;
        SDL_Texture *t = mktext(a->ren, a->font, pref, C_TEXT, &tw, &th);
        if (t) SDL_DestroyTexture(t);
        fill_rect(a->ren, (Rect){a->cmd_rect.x + 8 + tw, a->cmd_rect.y + 6, 2, 16}, C_ORANGE);
    }
}

static void frame(App *a)
{
    set_color(a->ren, C_BG);
    SDL_RenderClear(a->ren);
    draw_header(a);
    draw_tabs(a);
    switch (a->view) {
    case VIEW_DESK: draw_desk(a); break;
    case VIEW_CUSTOMERS:
        draw_list_view(a, "CUSTOMERS", "ID   NAME                   PHONE          EMAIL");
        break;
    case VIEW_CARS:
        draw_list_view(a, "USED CARS / SHOP VEHICLES",
                       "ID   YEAR MAKE       MODEL        COLOR      MILES    PRICE    STATUS");
        break;
    case VIEW_PARTS:
        draw_list_view(a, "PARTS INVENTORY",
                       "ID   SKU            NAME                          QTY    PRICE   BIN");
        break;
    case VIEW_WO:
        draw_list_view(a, "WORK ORDER MODULE",
                       "ID   STATUS         TECH           LN DESCRIPTION");
        break;
    case VIEW_INVOICES:
        draw_list_view(a, "INVOICE MODULE",
                       "ID   NUMBER     STATUS   CUSTOMER         TOTAL     PAID");
        break;
    case VIEW_RECEIPTS:
        draw_list_view(a, "RECEIPT MODULE",
                       "ID   NUMBER     CUSTOMER         METHOD   AMOUNT    DATE");
        break;
    case VIEW_SEARCH: {
        char title[128];
        snprintf(title, sizeof(title), "ADVANCED SEARCH [%s]",
                 shop_search_entity_name(
                     a->search.entity == SEARCH_ANY ? SEARCH_CUSTOMERS : a->search.entity));
        draw_list_view(a, title, "TYPE ID / KEY                                    DETAIL");
        break;
    }
    case VIEW_STAFF:
        draw_list_view(a, "STAFF ROSTER",
                       "ID   NAME                   ROLE           STATION    FLAG");
        break;
    case VIEW_HELP: draw_help(a); break;
    default: break;
    }
    draw_footer(a);
    SDL_RenderPresent(a->ren);
}

static void cmd_insert(App *a, char ch)
{
    if (a->cmd_len >= (int)sizeof(a->cmdline) - 1) return;
    memmove(&a->cmdline[a->cmd_cursor + 1], &a->cmdline[a->cmd_cursor],
            (size_t)(a->cmd_len - a->cmd_cursor) + 1);
    a->cmdline[a->cmd_cursor++] = ch;
    a->cmd_len++;
}

static void handle_key(App *a, const SDL_Event *e)
{
    SDL_Keycode key = e->key.keysym.sym;
    Uint16 mod = e->key.keysym.mod;
    if (key == SDLK_ESCAPE) {
        if (a->cmd_len > 0) {
            a->cmdline[0] = '\0';
            a->cmd_len = a->cmd_cursor = 0;
            set_status(a, "Command cleared");
        } else if (a->view != VIEW_DESK) {
            switch_view(a, VIEW_DESK);
        } else {
            a->running = false;
        }
        return;
    }
    if (key == SDLK_F1) { switch_view(a, VIEW_DESK); return; }
    if (key == SDLK_F2) { switch_view(a, VIEW_CUSTOMERS); return; }
    if (key == SDLK_F3) { switch_view(a, VIEW_CARS); return; }
    if (key == SDLK_F4) { switch_view(a, VIEW_PARTS); return; }
    if (key == SDLK_F5) { switch_view(a, VIEW_WO); return; }
    if (key == SDLK_F6) { switch_view(a, VIEW_INVOICES); return; }
    if (key == SDLK_F7) { switch_view(a, VIEW_RECEIPTS); return; }
    if (key == SDLK_F8) { switch_view(a, VIEW_SEARCH); return; }
    if (key == SDLK_F9) { switch_view(a, VIEW_STAFF); return; }
    if (key == SDLK_F10) { switch_view(a, VIEW_HELP); return; }
    if (key == SDLK_F10 || ((mod & KMOD_CTRL) && key == SDLK_q)) {
        a->running = false;
        return;
    }
    if (key == SDLK_TAB) {
        View n = (View)((a->view + ((mod & KMOD_SHIFT) ? VIEW_COUNT - 1 : 1)) % VIEW_COUNT);
        switch_view(a, n);
        return;
    }

    int rows = (a->list_rect.h - 50) / ROW_H;
    if (rows < 1) rows = 1;
    if (key == SDLK_UP) { a->selected--; clamp_sel(a, rows); fill_detail_for_selection(a); return; }
    if (key == SDLK_DOWN) { a->selected++; clamp_sel(a, rows); fill_detail_for_selection(a); return; }
    if (key == SDLK_PAGEUP) { a->selected -= rows; clamp_sel(a, rows); fill_detail_for_selection(a); return; }
    if (key == SDLK_PAGEDOWN) { a->selected += rows; clamp_sel(a, rows); fill_detail_for_selection(a); return; }
    if (key == SDLK_HOME && a->cmd_len == 0) { a->selected = 0; clamp_sel(a, rows); fill_detail_for_selection(a); return; }
    if (key == SDLK_END && a->cmd_len == 0) { a->selected = a->hit_count - 1; clamp_sel(a, rows); fill_detail_for_selection(a); return; }

    if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
        if (a->cmd_len > 0) {
            run_command(a, a->cmdline);
            a->cmdline[0] = '\0';
            a->cmd_len = a->cmd_cursor = 0;
        }
        return;
    }
    if (key == SDLK_BACKSPACE && a->cmd_cursor > 0) {
        memmove(&a->cmdline[a->cmd_cursor - 1], &a->cmdline[a->cmd_cursor],
                (size_t)(a->cmd_len - a->cmd_cursor) + 1);
        a->cmd_len--;
        a->cmd_cursor--;
        return;
    }
    if (key == SDLK_LEFT && a->cmd_cursor > 0) { a->cmd_cursor--; return; }
    if (key == SDLK_RIGHT && a->cmd_cursor < a->cmd_len) { a->cmd_cursor++; return; }
    if (key == SDLK_SLASH && a->cmd_len == 0) {
        set_cmdline(a, "FIND ");
        return;
    }
    if (key == SDLK_INSERT || ((mod & KMOD_CTRL) && key == SDLK_n)) {
        prefill_add(a);
        return;
    }
    if ((mod & KMOD_CTRL) && key == SDLK_e) {
        prefill_edit(a);
        return;
    }
    if (key == SDLK_DELETE) {
        request_delete_selected(a);
        return;
    }
}

static void handle_text(App *a, const char *text)
{
    for (const char *p = text; *p; p++) {
        if ((unsigned char)*p >= 32 && (unsigned char)*p < 127) {
            cmd_insert(a, *p);
        }
    }
}

static void handle_mouse(App *a, const SDL_Event *e)
{
    if (e->type == SDL_MOUSEWHEEL) {
        int rows = (a->list_rect.h - 50) / ROW_H;
        if (rows < 1) rows = 1;
        a->selected -= e->wheel.y;
        clamp_sel(a, rows);
        fill_detail_for_selection(a);
        return;
    }
    if (e->type != SDL_MOUSEBUTTONDOWN) return;
    int x = e->button.x, y = e->button.y;

    for (int i = 0; i < VIEW_COUNT; i++) {
        if (pin(a->tab_rects[i], x, y)) {
            switch_view(a, (View)i);
            set_status(a, "%s", TABS[i]);
            return;
        }
    }
    if (pin(a->cmd_rect, x, y)) {
        a->cmd_focus = true;
        return;
    }
    if (a->view != VIEW_DESK && a->view != VIEW_HELP && pin(a->list_rect, x, y)) {
        int iy = a->list_rect.y + 48;
        int row = (y - iy) / ROW_H;
        if (row >= 0) {
            int idx = a->scroll + row;
            if (idx >= 0 && idx < a->hit_count) {
                a->selected = idx;
                fill_detail_for_selection(a);
            }
        }
    }
}

static TTF_Font *load_font(int sz)
{
    /* RIDGEWAY_FONT overrides all platform defaults (macOS / WSL / Linux). */
    const char *env = getenv("RIDGEWAY_FONT");
    if (env && env[0]) {
        TTF_Font *f = TTF_OpenFont(env, sz);
        if (f) {
            return f;
        }
        fprintf(stderr, "Warning: RIDGEWAY_FONT not loadable: %s\n", env);
    }

    const char *paths[] = {
        /* Linux / WSL Ubuntu */
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
        "/usr/share/fonts/truetype/freefont/FreeMono.ttf",
        /* Homebrew Apple Silicon */
        "/opt/homebrew/share/fonts/DejaVuSansMono.ttf",
        "/opt/homebrew/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
        /* Homebrew Intel */
        "/usr/local/share/fonts/DejaVuSansMono.ttf",
        "/usr/local/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
        /* macOS system / supplemental */
        "/System/Library/Fonts/Supplemental/Courier New.ttf",
        "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
        "/Library/Fonts/Arial.ttf",
        "/Library/Fonts/Courier New.ttf",
        NULL
    };
    for (int i = 0; paths[i]; i++) {
        TTF_Font *f = TTF_OpenFont(paths[i], sz);
        if (f) {
            return f;
        }
    }
    fprintf(stderr,
            "No UI font found. Install fonts-dejavu-core (WSL/Ubuntu) or\n"
            "set RIDGEWAY_FONT to a .ttf path (macOS: Courier New / Arial).\n");
    return NULL;
}

int shop_ui_run(ShopDB *db, ShopConfig *cfg, ShopAudit *audit_log)
{
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    if (TTF_Init() != 0) {
        fprintf(stderr, "TTF_Init: %s\n", TTF_GetError());
        SDL_Quit();
        return 1;
    }

    App app;
    memset(&app, 0, sizeof(app));
    app.db = db;
    app.cfg = cfg;
    app.audit = audit_log;
    app.running = true;
    app.cmd_focus = true;
    app.view = VIEW_DESK;
    app.pending_delete_id = 0;
    app.pending_delete_view = VIEW_DESK;
    shop_search_query_clear(&app.search);

    char title[160];
    snprintf(title, sizeof(title), "%s",
             cfg && cfg->shop_name[0] ? cfg->shop_name : RIDGEWAY_NAME);
    app.win = SDL_CreateWindow(title,
                               SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                               WIN_W, WIN_H, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!app.win) {
        fprintf(stderr, "Window: %s\n", SDL_GetError());
        TTF_Quit(); SDL_Quit();
        return 1;
    }
    app.ren = SDL_CreateRenderer(app.win, -1,
                                 SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!app.ren) {
        app.ren = SDL_CreateRenderer(app.win, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!app.ren) {
        fprintf(stderr, "Renderer: %s\n", SDL_GetError());
        SDL_DestroyWindow(app.win);
        TTF_Quit(); SDL_Quit();
        return 1;
    }
    app.font = load_font(15);
    app.font_sm = load_font(13);
    if (!app.font || !app.font_sm) {
        fprintf(stderr, "Font load failed\n");
        return 1;
    }

    set_status(&app,
               "%s ready - inv/rcpt/search modules | F5 WO F6 Inv F7 Rcpt F8 Find F10 Help",
               RIDGEWAY_VERSION);

    SDL_StartTextInput();
    Uint32 last = SDL_GetTicks();
    while (app.running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) app.running = false;
            else if (e.type == SDL_KEYDOWN) handle_key(&app, &e);
            else if (e.type == SDL_TEXTINPUT) handle_text(&app, e.text.text);
            else if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEWHEEL)
                handle_mouse(&app, &e);
        }
        frame(&app);
        Uint32 now = SDL_GetTicks();
        if (now - last < 16) SDL_Delay(16 - (now - last));
        last = SDL_GetTicks();
    }

    if (db->dirty) {
        shop_db_save(db);
    }

    SDL_StopTextInput();
    TTF_CloseFont(app.font);
    TTF_CloseFont(app.font_sm);
    SDL_DestroyRenderer(app.ren);
    SDL_DestroyWindow(app.win);
    TTF_Quit();
    SDL_Quit();
    return 0;
}
