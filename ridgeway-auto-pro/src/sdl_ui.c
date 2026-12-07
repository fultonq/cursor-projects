#define _POSIX_C_SOURCE 200809L
#include "sdl_ui.h"

#include <SDL.h>
#include <SDL_ttf.h>

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

#define WIN_W 1280
#define WIN_H 800
#define ROW_H 22
#define PAD 8
#define MAX_FILTERED 512
#define FILTER_ASSET_N 8
#define FILTER_SORT_N 4

typedef enum {
    VIEW_WATCH = 0,
    VIEW_LOOKUP,
    VIEW_DES,
    VIEW_MOVERS,
    VIEW_FILTERS,
    VIEW_HELP,
    VIEW_COUNT
} View;

typedef enum {
    FF_QUERY = 0,
    FF_ASSET,
    FF_SORT0,
    FF_SORT1,
    FF_SORT2,
    FF_SORT3,
    FF_LIVE,
    FF_WATCH_ONLY,
    FF_GAINERS,
    FF_LOSERS,
    FF_COUNT
} FilterFocus;

typedef struct {
    Uint8 r, g, b, a;
} RGBA;

static const RGBA C_BG     = {10, 10, 12, 255};
static const RGBA C_PANEL  = {18, 18, 22, 255};
static const RGBA C_AMBER  = {255, 176, 0, 255};
static const RGBA C_DIM    = {80, 180, 200, 255};
static const RGBA C_GREEN  = {0, 200, 83, 255};
static const RGBA C_RED    = {255, 55, 55, 255};
static const RGBA C_WHITE  = {230, 230, 230, 255};
static const RGBA C_SEL_BG = {0, 140, 160, 255};
static const RGBA C_SEL_FG = {0, 0, 0, 255};
static const RGBA C_INPUT  = {20, 40, 90, 255};
static const RGBA C_BORDER = {60, 70, 80, 255};
static const RGBA C_FOCUS  = {255, 200, 40, 255};
static const RGBA C_HEADER = {255, 200, 40, 255};
static const RGBA C_HEADER_FG = {10, 10, 10, 255};

static const char *TAB_LABELS[VIEW_COUNT] = {
    "F2 Watch", "F3 Lookup", "F4 DES", "F5 Movers", "F8 Filters", "F1 Help"
};

static const char *ASSET_ITEMS[FILTER_ASSET_N] = {
    "All types", "Equity", "ETF", "Bond", "Mutual", "Crypto", "FX", "Index"
};

static const char *SORT_ITEMS[FILTER_SORT_N] = {
    "Symbol", "Name", "Change %", "Volume"
};

typedef struct {
    int x, y, w, h;
} Rect;

typedef struct {
    SDL_Window *win;
    SDL_Renderer *ren;
    TTF_Font *font;
    TTF_Font *font_sm;
    MarketDB *db;
    Watchlist watch;
    View view;
    bool running;
    bool live_ticks;
    uint32_t tick_seed;

    int selected;
    int scroll;
    int detail_index;

    char cmdline[128];
    int cmd_len;
    int cmd_cursor;
    bool cmd_focus;

    char search_query[64];
    int search_hits[MAX_SEARCH_HITS];
    int search_count;
    int movers[64];
    int movers_count;

    /* Filters */
    char filter_query[64];
    int filter_cursor;
    int filter_asset;
    int filter_sort;
    bool chk_live;
    bool chk_watch_only;
    bool chk_gainers;
    bool chk_losers;
    bool pick_open;
    FilterFocus filter_focus;
    int filtered[MAX_FILTERED];
    int filtered_count;

    char status[160];
    Uint32 last_tick_ms;
    Uint32 last_frame_ms;

    Rect tab_rects[VIEW_COUNT];
    Rect list_rect;
    Rect cmd_rect;
    Rect live_rect;
    Rect filter_query_rect;
    Rect filter_pick_rect;
    Rect filter_pick_drop;
    Rect filter_sort_rects[FILTER_SORT_N];
    Rect filter_chk_rects[4];
} SdlApp;

static void set_status(SdlApp *a, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(a->status, sizeof(a->status), fmt, ap);
    va_end(ap);
}

static void set_color(SDL_Renderer *ren, RGBA c)
{
    SDL_SetRenderDrawColor(ren, c.r, c.g, c.b, c.a);
}

static void fill_rect(SDL_Renderer *ren, Rect r, RGBA c)
{
    SDL_Rect sr = {r.x, r.y, r.w, r.h};
    set_color(ren, c);
    SDL_RenderFillRect(ren, &sr);
}

static void draw_rect(SDL_Renderer *ren, Rect r, RGBA c)
{
    SDL_Rect sr = {r.x, r.y, r.w, r.h};
    set_color(ren, c);
    SDL_RenderDrawRect(ren, &sr);
}

static void draw_box(SDL_Renderer *ren, Rect r, RGBA border, bool thick)
{
    draw_rect(ren, r, border);
    if (thick) {
        Rect r2 = {r.x + 1, r.y + 1, r.w - 2, r.h - 2};
        draw_rect(ren, r2, border);
    }
}

static bool point_in(Rect r, int x, int y)
{
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

static SDL_Texture *make_text(SDL_Renderer *ren, TTF_Font *font,
                              const char *text, RGBA fg, int *out_w, int *out_h)
{
    if (!text) {
        text = "";
    }
    SDL_Color col = {fg.r, fg.g, fg.b, fg.a};
    SDL_Surface *surf = TTF_RenderUTF8_Blended(font, text, col);
    if (!surf) {
        /* Fallback for empty / bad glyphs */
        surf = TTF_RenderUTF8_Blended(font, " ", col);
        if (!surf) {
            return NULL;
        }
    }
    SDL_Texture *tex = SDL_CreateTextureFromSurface(ren, surf);
    if (out_w) {
        *out_w = surf->w;
    }
    if (out_h) {
        *out_h = surf->h;
    }
    SDL_FreeSurface(surf);
    return tex;
}

static void draw_text(SdlApp *a, int x, int y, const char *text, RGBA fg, bool small)
{
    int tw = 0, th = 0;
    SDL_Texture *tex = make_text(a->ren, small ? a->font_sm : a->font, text, fg, &tw, &th);
    if (!tex) {
        return;
    }
    SDL_Rect dst = {x, y, tw, th};
    SDL_RenderCopy(a->ren, tex, NULL, &dst);
    SDL_DestroyTexture(tex);
}

static void draw_box_title(SdlApp *a, Rect r, const char *title, bool focused)
{
    fill_rect(a->ren, r, C_PANEL);
    draw_box(a->ren, r, focused ? C_FOCUS : C_AMBER, focused);
    if (title && title[0]) {
        char cap[128];
        snprintf(cap, sizeof(cap), " %s ", title);
        int tw = 0, th = 0;
        SDL_Texture *tex = make_text(a->ren, a->font_sm, cap, C_WHITE, &tw, &th);
        if (tex) {
            fill_rect(a->ren, (Rect){r.x + 10, r.y - 1, tw + 4, th}, C_PANEL);
            SDL_Rect dst = {r.x + 12, r.y - th / 2, tw, th};
            if (dst.y < r.y - 2) {
                dst.y = r.y + 2;
            }
            SDL_RenderCopy(a->ren, tex, NULL, &dst);
            SDL_DestroyTexture(tex);
            /* Prefer title on top border */
            draw_text(a, r.x + 14, r.y + 2, cap, C_WHITE, true);
        }
    }
}

static int list_from_view(SdlApp *a, const int **out, int *count)
{
    switch (a->view) {
    case VIEW_WATCH:
        *out = a->watch.indices;
        *count = a->watch.count;
        return 1;
    case VIEW_LOOKUP:
        *out = a->search_hits;
        *count = a->search_count;
        return 1;
    case VIEW_MOVERS:
        *out = a->movers;
        *count = a->movers_count;
        return 1;
    default:
        *out = NULL;
        *count = 0;
        return 0;
    }
}

static void refresh_movers(SdlApp *a)
{
    a->movers_count = 0;
    for (uint32_t i = 0; i < a->db->count && a->movers_count < 64; i++) {
        AssetType t = (AssetType)a->db->vehicles[i].asset_type;
        if (t == ASSET_STOCK || t == ASSET_ETF || t == ASSET_CRYPTO || t == ASSET_INDEX) {
            a->movers[a->movers_count++] = (int)i;
        }
    }
    for (int i = 1; i < a->movers_count; i++) {
        int key = a->movers[i];
        double kabs = fabs(a->db->vehicles[key].change_pct);
        int j = i - 1;
        while (j >= 0 && fabs(a->db->vehicles[a->movers[j]].change_pct) < kabs) {
            a->movers[j + 1] = a->movers[j];
            j--;
        }
        a->movers[j + 1] = key;
    }
}

static bool text_match_ci(const char *hay, const char *needle)
{
    if (!needle || !*needle) {
        return true;
    }
    if (!hay) {
        return false;
    }
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) {
            return true;
        }
    }
    return false;
}

static int cmp_sym(const MarketDB *db, int a, int b)
{
    return strcasecmp(db->vehicles[a].symbol, db->vehicles[b].symbol);
}
static int cmp_name(const MarketDB *db, int a, int b)
{
    return strcasecmp(db->vehicles[a].name, db->vehicles[b].name);
}
static int cmp_chg(const MarketDB *db, int a, int b)
{
    double da = db->vehicles[a].change_pct, dbv = db->vehicles[b].change_pct;
    return (da < dbv) - (da > dbv);
}
static int cmp_vol(const MarketDB *db, int a, int b)
{
    int64_t va = db->vehicles[a].volume, vb = db->vehicles[b].volume;
    return (va < vb) - (va > vb);
}

static void apply_filters(SdlApp *a)
{
    a->live_ticks = a->chk_live;
    a->filtered_count = 0;
    const char *q = a->filter_query;

    for (uint32_t i = 0; i < a->db->count && a->filtered_count < MAX_FILTERED; i++) {
        const Vehicle *v = &a->db->vehicles[i];
        if (a->filter_asset > 0 && (int)v->asset_type != a->filter_asset - 1) {
            continue;
        }
        if (a->chk_watch_only && !watchlist_contains(&a->watch, (int)i)) {
            continue;
        }
        if (a->chk_gainers && v->change_pct < 0.0) {
            continue;
        }
        if (a->chk_losers && v->change_pct >= 0.0) {
            continue;
        }
        if (q[0] && !text_match_ci(v->symbol, q) && !text_match_ci(v->name, q) &&
            !text_match_ci(v->sector, q) && !text_match_ci(v->exchange, q)) {
            continue;
        }
        a->filtered[a->filtered_count++] = (int)i;
    }

    for (int i = 1; i < a->filtered_count; i++) {
        int key = a->filtered[i];
        int j = i - 1;
        while (j >= 0) {
            int c = 0;
            switch (a->filter_sort) {
            case 1: c = cmp_name(a->db, a->filtered[j], key); break;
            case 2: c = cmp_chg(a->db, a->filtered[j], key); break;
            case 3: c = cmp_vol(a->db, a->filtered[j], key); break;
            default: c = cmp_sym(a->db, a->filtered[j], key); break;
            }
            if (c <= 0) {
                break;
            }
            a->filtered[j + 1] = a->filtered[j];
            j--;
        }
        a->filtered[j + 1] = key;
    }

    a->search_count = a->filtered_count < MAX_SEARCH_HITS ? a->filtered_count : MAX_SEARCH_HITS;
    for (int i = 0; i < a->search_count; i++) {
        a->search_hits[i] = a->filtered[i];
    }
    snprintf(a->search_query, sizeof(a->search_query), "%s", q[0] ? q : "(filter)");
}

static void clamp_sel(SdlApp *a, int count)
{
    if (count <= 0) {
        a->selected = 0;
        a->scroll = 0;
        return;
    }
    if (a->selected < 0) {
        a->selected = 0;
    }
    if (a->selected >= count) {
        a->selected = count - 1;
    }
    int rows = (a->list_rect.h - 36) / ROW_H;
    if (rows < 1) {
        rows = 1;
    }
    if (a->selected < a->scroll) {
        a->scroll = a->selected;
    }
    if (a->selected >= a->scroll + rows) {
        a->scroll = a->selected - rows + 1;
    }
    if (a->scroll < 0) {
        a->scroll = 0;
    }
}

static void open_des(SdlApp *a)
{
    const int *list = NULL;
    int count = 0;
    if (!list_from_view(a, &list, &count) || count == 0) {
        return;
    }
    clamp_sel(a, count);
    a->detail_index = list[a->selected];
    a->view = VIEW_DES;
    set_status(a, "DES %s", a->db->vehicles[a->detail_index].symbol);
}

static void toggle_watch(SdlApp *a, int idx)
{
    if (idx < 0) {
        return;
    }
    const char *sym = a->db->vehicles[idx].symbol;
    if (watchlist_contains(&a->watch, idx)) {
        watchlist_remove(&a->watch, idx);
        set_status(a, "Removed %s", sym);
    } else if (watchlist_add(&a->watch, idx)) {
        set_status(a, "Added %s", sym);
    } else {
        set_status(a, "Watchlist full");
    }
}

static void switch_view(SdlApp *a, View v)
{
    a->view = v;
    a->pick_open = false;
    a->cmd_focus = (v != VIEW_FILTERS);
    if (v == VIEW_MOVERS) {
        refresh_movers(a);
    }
    if (v == VIEW_FILTERS) {
        a->filter_focus = FF_QUERY;
        a->chk_live = a->live_ticks;
    }
    if (v == VIEW_WATCH || v == VIEW_LOOKUP || v == VIEW_MOVERS) {
        a->selected = 0;
        a->scroll = 0;
    }
}

static void run_command(SdlApp *a, const char *raw)
{
    char buf[160];
    snprintf(buf, sizeof(buf), "%s", raw);
    char *p = buf;
    while (*p && isspace((unsigned char)*p)) {
        p++;
    }
    if (!*p) {
        return;
    }
    char *end = p + strlen(p);
    while (end > p && isspace((unsigned char)end[-1])) {
        *--end = '\0';
    }
    char verb[32] = {0}, arg[96] = {0};
    sscanf(p, "%31s %95[^\n]", verb, arg);
    for (char *c = verb; *c; c++) {
        *c = (char)toupper((unsigned char)*c);
    }

    if (!strcmp(verb, "QUIT") || !strcmp(verb, "EXIT") || !strcmp(verb, "Q")) {
        a->running = false;
        return;
    }
    if (!strcmp(verb, "HELP") || !strcmp(verb, "H")) {
        switch_view(a, VIEW_HELP);
        return;
    }
    if (!strcmp(verb, "WEI") || !strcmp(verb, "WATCH")) {
        switch_view(a, VIEW_WATCH);
        return;
    }
    if (!strcmp(verb, "FILTER") || !strcmp(verb, "FILT")) {
        switch_view(a, VIEW_FILTERS);
        return;
    }
    if (!strcmp(verb, "TOP") || !strcmp(verb, "MOVERS")) {
        switch_view(a, VIEW_MOVERS);
        return;
    }
    if (!strcmp(verb, "TICK")) {
        market_tick(a->db, ++a->tick_seed);
        refresh_movers(a);
        set_status(a, "Market tick");
        return;
    }
    if (!strcmp(verb, "LIVE")) {
        a->live_ticks = !a->live_ticks;
        a->chk_live = a->live_ticks;
        set_status(a, "Live %s", a->live_ticks ? "ON" : "OFF");
        return;
    }
    if (!strcmp(verb, "LOOKUP") || !strcmp(verb, "FIND")) {
        if (!arg[0]) {
            set_status(a, "Usage: LOOKUP <text>");
            return;
        }
        snprintf(a->search_query, sizeof(a->search_query), "%s", arg);
        a->search_count = market_search(a->db, arg, a->search_hits, MAX_SEARCH_HITS);
        switch_view(a, VIEW_LOOKUP);
        set_status(a, "LOOKUP \"%s\" - %d hits", arg, a->search_count);
        return;
    }
    if (!strcmp(verb, "DES") || !strcmp(verb, "QUOTE")) {
        if (!arg[0]) {
            open_des(a);
            return;
        }
        char sym[SYMBOL_LEN];
        sscanf(arg, "%11s", sym);
        int idx = market_find_symbol(a->db, sym);
        if (idx < 0) {
            set_status(a, "Unknown %s", sym);
            return;
        }
        a->detail_index = idx;
        a->view = VIEW_DES;
        set_status(a, "DES %s", sym);
        return;
    }
    if (!strcmp(verb, "ADD")) {
        char sym[SYMBOL_LEN];
        if (!arg[0]) {
            return;
        }
        sscanf(arg, "%11s", sym);
        int idx = market_find_symbol(a->db, sym);
        if (idx >= 0 && watchlist_add(&a->watch, idx)) {
            set_status(a, "Added %s", sym);
        }
        return;
    }
    if (!strcmp(verb, "REM") || !strcmp(verb, "DEL")) {
        char sym[SYMBOL_LEN];
        if (!arg[0]) {
            return;
        }
        sscanf(arg, "%11s", sym);
        int idx = market_find_symbol(a->db, sym);
        if (idx >= 0) {
            watchlist_remove(&a->watch, idx);
            set_status(a, "Removed %s", sym);
        }
        return;
    }
    if (!arg[0]) {
        int idx = market_find_symbol(a->db, verb);
        if (idx >= 0) {
            a->detail_index = idx;
            a->view = VIEW_DES;
            set_status(a, "DES %s", verb);
            return;
        }
    }
    set_status(a, "Unknown: %s", verb);
}

/* ---------- drawing ---------- */

static void draw_header(SdlApp *a)
{
    Rect hdr = {0, 0, WIN_W, 32};
    fill_rect(a->ren, hdr, C_HEADER);

    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    char tbuf[64];
    strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M:%S", &tm_now);

    char line[256];
    snprintf(line, sizeof(line),
             "  BLBG  SDL2  |  Market Monitor  |  %u SEC  |  %s  |  ",
             a->db->count, tbuf);
    draw_text(a, 4, 7, line, C_HEADER_FG, false);

    int tw = 0, th = 0;
    SDL_Texture *tmp = make_text(a->ren, a->font, line, C_HEADER_FG, &tw, &th);
    if (tmp) {
        SDL_DestroyTexture(tmp);
    }
    a->live_rect = (Rect){tw + 8, 4, 90, 24};
    fill_rect(a->ren, a->live_rect, a->live_ticks ? C_GREEN : C_RED);
    draw_text(a, a->live_rect.x + 8, a->live_rect.y + 4,
              a->live_ticks ? "LIVE:ON" : "LIVE:OFF", C_HEADER_FG, true);
}

static void draw_tabs(SdlApp *a)
{
    int x = 8;
    int y = 40;
    for (int i = 0; i < VIEW_COUNT; i++) {
        int tw = 0, th = 0;
        SDL_Texture *tex = make_text(a->ren, a->font_sm, TAB_LABELS[i], C_AMBER, &tw, &th);
        int w = tw + 20;
        a->tab_rects[i] = (Rect){x, y, w, 28};
        bool on = ((View)i == a->view);
        fill_rect(a->ren, a->tab_rects[i], on ? C_SEL_BG : C_PANEL);
        draw_box(a->ren, a->tab_rects[i], on ? C_FOCUS : C_BORDER, on);
        draw_text(a, x + 10, y + 6, TAB_LABELS[i], on ? C_SEL_FG : C_AMBER, true);
        if (tex) {
            SDL_DestroyTexture(tex);
        }
        x += w + 6;
    }
    draw_text(a, WIN_W - 280, y + 6, "Esc quit   wheel scroll   dbl-click DES", C_DIM, true);
}

static void draw_scrollbar(SdlApp *a, Rect track, int total, int visible, int scroll)
{
    if (total <= visible || visible <= 0) {
        return;
    }
    fill_rect(a->ren, track, C_BORDER);
    int thumb_h = track.h * visible / total;
    if (thumb_h < 16) {
        thumb_h = 16;
    }
    int max_scroll = total - visible;
    int thumb_y = track.y;
    if (max_scroll > 0) {
        thumb_y = track.y + (track.h - thumb_h) * scroll / max_scroll;
    }
    fill_rect(a->ren, (Rect){track.x, thumb_y, track.w, thumb_h}, C_AMBER);
}

static void draw_list(SdlApp *a, const char *title)
{
    const int *list = NULL;
    int count = 0;
    list_from_view(a, &list, &count);
    clamp_sel(a, count);

    char cap[128];
    if (a->view == VIEW_LOOKUP && a->search_query[0]) {
        snprintf(cap, sizeof(cap), "%s   q=%s   (%d)", title, a->search_query, count);
    } else {
        snprintf(cap, sizeof(cap), "%s   (%d)", title, count);
    }

    a->list_rect = (Rect){8, 76, WIN_W - 16, WIN_H - 140};
    draw_box_title(a, a->list_rect, cap, true);

    int ix = a->list_rect.x + 10;
    int iy = a->list_rect.y + 28;
    int iw = a->list_rect.w - 28;
    int ih = a->list_rect.h - 40;
    int rows = ih / ROW_H;
    if (rows < 1) {
        rows = 1;
    }

    draw_text(a, ix, iy - 2,
              "TICKER    NAME                      LAST      CHG     CHG%       VOLUME   TYPE",
              C_DIM, true);

    Rect track = {a->list_rect.x + a->list_rect.w - 14, iy + 16, 8, ih - 16};
    draw_scrollbar(a, track, count, rows, a->scroll);

    if (count == 0) {
        draw_text(a, ix, iy + 24, "(empty - LOOKUP / ADD / F8 Filters)", C_DIM, false);
        return;
    }

    for (int r = 0; r < rows && a->scroll + r < count; r++) {
        int idx = list[a->scroll + r];
        const Vehicle *v = &a->db->vehicles[idx];
        int y = iy + 18 + r * ROW_H;
        Rect row = {ix - 2, y - 2, iw, ROW_H};
        bool sel = (a->scroll + r) == a->selected;
        if (sel) {
            fill_rect(a->ren, row, C_SEL_BG);
        }
        char line[256];
        snprintf(line, sizeof(line),
                 "%-8s  %-24.24s  %8.2f  %+7.2f  %+6.2f%%  %10lld  %-6s",
                 v->symbol, v->name, v->last, v->change, v->change_pct,
                 (long long)v->volume, asset_type_name((AssetType)v->asset_type));
        draw_text(a, ix, y, line, sel ? C_SEL_FG : C_AMBER, false);

        if (!sel) {
            char chg[40];
            snprintf(chg, sizeof(chg), "%+7.2f  %+6.2f%%", v->change, v->change_pct);
            draw_text(a, ix + 360, y, chg, v->change_pct >= 0 ? C_GREEN : C_RED, false);
        }
    }
}

static void draw_des(SdlApp *a)
{
    Rect outer = {8, 76, WIN_W - 16, WIN_H - 140};
    draw_box_title(a, outer, "SECURITY DESCRIPTION  [DES]", true);

    if (a->detail_index < 0 || (uint32_t)a->detail_index >= a->db->count) {
        draw_text(a, outer.x + 16, outer.y + 40, "No security selected.", C_DIM, false);
        return;
    }
    const Vehicle *v = &a->db->vehicles[a->detail_index];

    char head[160];
    snprintf(head, sizeof(head), "%s   %s", v->symbol, v->name);
    draw_text(a, outer.x + 16, outer.y + 32, head, C_WHITE, false);
    snprintf(head, sizeof(head), "%s | %s | %s | %s",
             asset_type_name((AssetType)v->asset_type), v->exchange, v->sector, v->currency);
    draw_text(a, outer.x + 16, outer.y + 56, head, C_DIM, true);

    char price[80];
    snprintf(price, sizeof(price), "LAST  %.4f", v->last);
    draw_text(a, outer.x + 16, outer.y + 88, price, C_AMBER, false);
    snprintf(price, sizeof(price), "%+.4f  (%+.2f%%)", v->change, v->change_pct);
    draw_text(a, outer.x + 220, outer.y + 88, price,
              v->change_pct >= 0 ? C_GREEN : C_RED, false);

    Rect left = {outer.x + 16, outer.y + 130, outer.w / 2 - 28, 280};
    Rect right = {outer.x + outer.w / 2, outer.y + 130, outer.w / 2 - 28, 280};
    draw_box_title(a, left, "Quote", false);
    draw_box_title(a, right, "Fundamentals", false);

    const char *lq[] = {
        NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL
    };
    (void)lq;
    char buf[64];
    int ly = left.y + 36;
    snprintf(buf, sizeof(buf), "BID        %12.4f", v->bid); draw_text(a, left.x + 14, ly, buf, C_AMBER, false); ly += 28;
    snprintf(buf, sizeof(buf), "ASK        %12.4f", v->ask); draw_text(a, left.x + 14, ly, buf, C_AMBER, false); ly += 28;
    snprintf(buf, sizeof(buf), "OPEN       %12.4f", v->open); draw_text(a, left.x + 14, ly, buf, C_AMBER, false); ly += 28;
    snprintf(buf, sizeof(buf), "HIGH       %12.4f", v->high); draw_text(a, left.x + 14, ly, buf, C_AMBER, false); ly += 28;
    snprintf(buf, sizeof(buf), "LOW        %12.4f", v->low); draw_text(a, left.x + 14, ly, buf, C_AMBER, false); ly += 28;
    snprintf(buf, sizeof(buf), "PREV       %12.4f", v->prev_close); draw_text(a, left.x + 14, ly, buf, C_AMBER, false);

    int ry = right.y + 36;
    snprintf(buf, sizeof(buf), "VOLUME     %14lld", (long long)v->volume); draw_text(a, right.x + 14, ry, buf, C_AMBER, false); ry += 28;
    snprintf(buf, sizeof(buf), "AVG VOL    %14lld", (long long)v->avg_volume); draw_text(a, right.x + 14, ry, buf, C_AMBER, false); ry += 28;
    snprintf(buf, sizeof(buf), "MKT CAP $M %14.2f", v->market_cap); draw_text(a, right.x + 14, ry, buf, C_AMBER, false); ry += 28;
    snprintf(buf, sizeof(buf), "P/E        %14.2f", v->pe_ratio); draw_text(a, right.x + 14, ry, buf, C_AMBER, false); ry += 28;
    snprintf(buf, sizeof(buf), "BETA       %14.3f", v->beta); draw_text(a, right.x + 14, ry, buf, C_AMBER, false); ry += 28;
    snprintf(buf, sizeof(buf), "ON WATCH   %14s",
             watchlist_contains(&a->watch, a->detail_index) ? "YES" : "NO");
    draw_text(a, right.x + 14, ry, buf, C_AMBER, false);
}

static void draw_checkbox(SdlApp *a, Rect r, const char *label, bool checked, bool focused)
{
    fill_rect(a->ren, r, focused ? C_SEL_BG : C_PANEL);
    draw_box(a->ren, r, focused ? C_FOCUS : C_BORDER, focused);
    Rect box = {r.x + 8, r.y + 6, 16, 16};
    draw_box(a->ren, box, C_AMBER, false);
    if (checked) {
        fill_rect(a->ren, (Rect){box.x + 3, box.y + 3, 10, 10}, C_AMBER);
    }
    draw_text(a, r.x + 32, r.y + 6, label, focused ? C_SEL_FG : C_AMBER, false);
}

static void draw_radio(SdlApp *a, Rect r, const char *label, bool selected, bool focused)
{
    fill_rect(a->ren, r, focused ? C_SEL_BG : C_PANEL);
    draw_box(a->ren, r, focused ? C_FOCUS : C_BORDER, false);
    /* circle approx as square */
    Rect dot = {r.x + 10, r.y + 8, 12, 12};
    draw_box(a->ren, dot, C_AMBER, false);
    if (selected) {
        fill_rect(a->ren, (Rect){dot.x + 3, dot.y + 3, 6, 6}, C_AMBER);
    }
    draw_text(a, r.x + 30, r.y + 6, label, focused ? C_SEL_FG : C_AMBER, false);
}

static void draw_filters(SdlApp *a)
{
    Rect outer = {8, 76, WIN_W - 16, WIN_H - 140};
    draw_box_title(a, outer, "FILTERS  -  SDL2 widgets", true);

    /* Text box */
    draw_text(a, outer.x + 20, outer.y + 36, "Text box", C_DIM, true);
    a->filter_query_rect = (Rect){outer.x + 100, outer.y + 28, 480, 36};
    fill_rect(a->ren, a->filter_query_rect,
              a->filter_focus == FF_QUERY ? C_INPUT : C_PANEL);
    draw_box(a->ren, a->filter_query_rect,
             a->filter_focus == FF_QUERY ? C_FOCUS : C_AMBER, a->filter_focus == FF_QUERY);
    const char *show = a->filter_query[0] ? a->filter_query : "filter symbol / name / sector...";
    draw_text(a, a->filter_query_rect.x + 10, a->filter_query_rect.y + 8, show,
              a->filter_query[0] ? C_WHITE : C_DIM, false);

    /* Picklist */
    draw_text(a, outer.x + 20, outer.y + 90, "Picklist", C_DIM, true);
    a->filter_pick_rect = (Rect){outer.x + 100, outer.y + 80, 280, 36};
    fill_rect(a->ren, a->filter_pick_rect,
              a->filter_focus == FF_ASSET ? C_INPUT : C_PANEL);
    draw_box(a->ren, a->filter_pick_rect,
             a->filter_focus == FF_ASSET ? C_FOCUS : C_AMBER, a->filter_focus == FF_ASSET);
    char pick[64];
    snprintf(pick, sizeof(pick), "%s   %s",
             ASSET_ITEMS[a->filter_asset], a->pick_open ? "^" : "v");
    draw_text(a, a->filter_pick_rect.x + 10, a->filter_pick_rect.y + 8, pick, C_AMBER, false);

    a->filter_pick_drop = (Rect){a->filter_pick_rect.x, a->filter_pick_rect.y + 36,
                                 a->filter_pick_rect.w, FILTER_ASSET_N * 28 + 8};

    /* Radio group */
    Rect radio_box = {outer.x + 420, outer.y + 80, 260, 180};
    draw_box_title(a, radio_box, "Sort (radio)",
                   a->filter_focus >= FF_SORT0 && a->filter_focus <= FF_SORT3);
    for (int i = 0; i < FILTER_SORT_N; i++) {
        a->filter_sort_rects[i] =
            (Rect){radio_box.x + 16, radio_box.y + 36 + i * 32, 220, 28};
        draw_radio(a, a->filter_sort_rects[i], SORT_ITEMS[i],
                   a->filter_sort == i,
                   a->filter_focus == (FilterFocus)(FF_SORT0 + i));
    }

    /* Checkboxes */
    Rect chk_box = {outer.x + 20, outer.y + 200, 360, 200};
    draw_box_title(a, chk_box, "Options (checkbox)",
                   a->filter_focus >= FF_LIVE && a->filter_focus <= FF_LOSERS);
    const char *clabels[4] = {"Live ticks", "Watchlist only", "Gainers only", "Losers only"};
    bool cvals[4] = {a->chk_live, a->chk_watch_only, a->chk_gainers, a->chk_losers};
    for (int i = 0; i < 4; i++) {
        a->filter_chk_rects[i] =
            (Rect){chk_box.x + 16, chk_box.y + 40 + i * 36, 300, 30};
        draw_checkbox(a, a->filter_chk_rects[i], clabels[i], cvals[i],
                      a->filter_focus == (FilterFocus)(FF_LIVE + i));
    }

    draw_text(a, outer.x + 20, outer.y + outer.h - 36,
              "Tab focus widgets · Space toggle · Enter apply → Lookup · click picklist to open",
              C_DIM, true);

    if (a->pick_open) {
        fill_rect(a->ren, a->filter_pick_drop, C_PANEL);
        draw_box(a->ren, a->filter_pick_drop, C_FOCUS, true);
        for (int i = 0; i < FILTER_ASSET_N; i++) {
            Rect item = {a->filter_pick_drop.x + 4,
                         a->filter_pick_drop.y + 4 + i * 28,
                         a->filter_pick_drop.w - 8, 26};
            bool sel = i == a->filter_asset;
            if (sel) {
                fill_rect(a->ren, item, C_SEL_BG);
            }
            draw_text(a, item.x + 8, item.y + 4, ASSET_ITEMS[i],
                      sel ? C_SEL_FG : C_AMBER, false);
        }
    }
}

static void draw_help(SdlApp *a)
{
    Rect outer = {8, 76, WIN_W - 16, WIN_H - 140};
    draw_box_title(a, outer, "HELP - SDL2 experiment", true);
    const char *lines[] = {
        "This is an SDL2 GUI experiment for BLBG Terminal (same market.dat core).",
        "",
        "Widgets: wireframe boxes, text boxes, scroll lists + scrollbar,",
        "         radio buttons, picklists, checkboxes — all mouse + keyboard.",
        "",
        "F2 Watch   F3 Lookup   F4 DES   F5 Movers   F8 Filters   F1 Help",
        "Click tabs or LIVE pill · wheel scroll · double-click row = DES",
        "Right-click row toggles watchlist · CMD> accepts LOOKUP / DES / ADD",
        "Filters Enter applies into Lookup view.",
        "",
        "Also available: ./blbg  (ncurses TUI)",
        NULL
    };
    for (int i = 0; lines[i]; i++) {
        draw_text(a, outer.x + 24, outer.y + 40 + i * 26, lines[i], C_AMBER, false);
    }
}

static void draw_footer(SdlApp *a)
{
    Rect status = {0, WIN_H - 56, WIN_W, 22};
    fill_rect(a->ren, status, C_BG);
    draw_text(a, 12, status.y + 2, a->status, C_DIM, true);

    a->cmd_rect = (Rect){8, WIN_H - 34, WIN_W - 16, 28};
    fill_rect(a->ren, a->cmd_rect, a->cmd_focus ? C_INPUT : C_PANEL);
    draw_box(a->ren, a->cmd_rect, a->cmd_focus ? C_FOCUS : C_BORDER, a->cmd_focus);
    char line[160];
    snprintf(line, sizeof(line), "CMD> %s", a->cmdline);
    draw_text(a, a->cmd_rect.x + 8, a->cmd_rect.y + 5, line, C_WHITE, false);

    /* caret */
    if (a->cmd_focus) {
        char prefix[160];
        snprintf(prefix, sizeof(prefix), "CMD> %.*s", a->cmd_cursor, a->cmdline);
        int tw = 0, th = 0;
        SDL_Texture *t = make_text(a->ren, a->font, prefix, C_WHITE, &tw, &th);
        if (t) {
            SDL_DestroyTexture(t);
        }
        fill_rect(a->ren, (Rect){a->cmd_rect.x + 8 + tw, a->cmd_rect.y + 6, 2, 16}, C_AMBER);
    }
}

static void frame(SdlApp *a)
{
    set_color(a->ren, C_BG);
    SDL_RenderClear(a->ren);

    draw_header(a);
    draw_tabs(a);

    switch (a->view) {
    case VIEW_WATCH:   draw_list(a, "WATCHLIST"); break;
    case VIEW_LOOKUP:  draw_list(a, "LOOKUP"); break;
    case VIEW_DES:     draw_des(a); break;
    case VIEW_MOVERS:  draw_list(a, "MOVERS"); break;
    case VIEW_FILTERS: draw_filters(a); break;
    case VIEW_HELP:    draw_help(a); break;
    default: break;
    }

    draw_footer(a);
    SDL_RenderPresent(a->ren);
}

/* ---------- input ---------- */

static void cmd_insert(SdlApp *a, char ch)
{
    if (a->cmd_len >= (int)sizeof(a->cmdline) - 1) {
        return;
    }
    memmove(&a->cmdline[a->cmd_cursor + 1], &a->cmdline[a->cmd_cursor],
            (size_t)(a->cmd_len - a->cmd_cursor) + 1);
    a->cmdline[a->cmd_cursor++] = ch;
    a->cmd_len++;
}

static void filter_insert(SdlApp *a, char ch)
{
    int len = (int)strlen(a->filter_query);
    if (len >= (int)sizeof(a->filter_query) - 1) {
        return;
    }
    if (a->filter_cursor > len) {
        a->filter_cursor = len;
    }
    memmove(&a->filter_query[a->filter_cursor + 1], &a->filter_query[a->filter_cursor],
            (size_t)(len - a->filter_cursor) + 1);
    a->filter_query[a->filter_cursor++] = ch;
}

static void handle_filters_key(SdlApp *a, SDL_Keycode key, Uint16 mod)
{
    (void)mod;
    if (key == SDLK_TAB) {
        if (mod & KMOD_SHIFT) {
            a->filter_focus = (FilterFocus)((a->filter_focus + FF_COUNT - 1) % FF_COUNT);
        } else {
            a->filter_focus = (FilterFocus)((a->filter_focus + 1) % FF_COUNT);
        }
        a->pick_open = false;
        return;
    }
    if (key == SDLK_ESCAPE) {
        if (a->pick_open) {
            a->pick_open = false;
        } else {
            switch_view(a, VIEW_WATCH);
        }
        return;
    }
    if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
        if (a->filter_focus == FF_ASSET) {
            a->pick_open = !a->pick_open;
            return;
        }
        a->live_ticks = a->chk_live;
        apply_filters(a);
        switch_view(a, VIEW_LOOKUP);
        set_status(a, "Filter applied - %d matches", a->filtered_count);
        return;
    }
    if (key == SDLK_SPACE) {
        switch (a->filter_focus) {
        case FF_ASSET: a->pick_open = !a->pick_open; break;
        case FF_SORT0: case FF_SORT1: case FF_SORT2: case FF_SORT3:
            a->filter_sort = a->filter_focus - FF_SORT0; break;
        case FF_LIVE: a->chk_live = !a->chk_live; a->live_ticks = a->chk_live; break;
        case FF_WATCH_ONLY: a->chk_watch_only = !a->chk_watch_only; break;
        case FF_GAINERS:
            a->chk_gainers = !a->chk_gainers;
            if (a->chk_gainers) a->chk_losers = false;
            break;
        case FF_LOSERS:
            a->chk_losers = !a->chk_losers;
            if (a->chk_losers) a->chk_gainers = false;
            break;
        default: break;
        }
        return;
    }
    if (a->filter_focus == FF_QUERY) {
        if (key == SDLK_BACKSPACE) {
            int len = (int)strlen(a->filter_query);
            if (a->filter_cursor > 0 && len > 0) {
                memmove(&a->filter_query[a->filter_cursor - 1],
                        &a->filter_query[a->filter_cursor],
                        (size_t)(len - a->filter_cursor) + 1);
                a->filter_cursor--;
            }
        } else if (key == SDLK_LEFT && a->filter_cursor > 0) {
            a->filter_cursor--;
        } else if (key == SDLK_RIGHT && a->filter_cursor < (int)strlen(a->filter_query)) {
            a->filter_cursor++;
        }
        return;
    }
    if (a->pick_open && a->filter_focus == FF_ASSET) {
        if (key == SDLK_UP && a->filter_asset > 0) {
            a->filter_asset--;
        } else if (key == SDLK_DOWN && a->filter_asset + 1 < FILTER_ASSET_N) {
            a->filter_asset++;
        }
    }
}

static void handle_key(SdlApp *a, const SDL_Event *e)
{
    SDL_Keycode key = e->key.keysym.sym;
    Uint16 mod = e->key.keysym.mod;

    if (key == SDLK_ESCAPE) {
        if (a->cmd_len > 0) {
            a->cmdline[0] = '\0';
            a->cmd_len = a->cmd_cursor = 0;
            set_status(a, "Command cleared");
        } else if (a->view == VIEW_DES || a->view == VIEW_HELP || a->view == VIEW_FILTERS) {
            switch_view(a, VIEW_WATCH);
        } else {
            a->running = false;
        }
        return;
    }
    if (key == SDLK_F1) { switch_view(a, VIEW_HELP); return; }
    if (key == SDLK_F2) { switch_view(a, VIEW_WATCH); return; }
    if (key == SDLK_F3) { switch_view(a, VIEW_LOOKUP); return; }
    if (key == SDLK_F4) { switch_view(a, VIEW_DES); return; }
    if (key == SDLK_F5) { switch_view(a, VIEW_MOVERS); return; }
    if (key == SDLK_F8) { switch_view(a, VIEW_FILTERS); return; }
    if (key == SDLK_F6) {
        market_tick(a->db, ++a->tick_seed);
        refresh_movers(a);
        set_status(a, "Market tick");
        return;
    }
    if (key == SDLK_F7) {
        a->live_ticks = !a->live_ticks;
        a->chk_live = a->live_ticks;
        set_status(a, "Live %s", a->live_ticks ? "ON" : "OFF");
        return;
    }
    if (key == SDLK_F10 || ((mod & KMOD_CTRL) && key == SDLK_q)) {
        a->running = false;
        return;
    }

    if (a->view == VIEW_FILTERS) {
        handle_filters_key(a, key, mod);
        return;
    }

    if (key == SDLK_TAB) {
        View next = (View)((a->view + ((mod & KMOD_SHIFT) ? VIEW_COUNT - 1 : 1)) % VIEW_COUNT);
        switch_view(a, next);
        return;
    }

    const int *list = NULL;
    int count = 0;
    list_from_view(a, &list, &count);
    int rows = (a->list_rect.h - 36) / ROW_H;
    if (rows < 1) rows = 1;

    if (key == SDLK_UP) { a->selected--; clamp_sel(a, count); return; }
    if (key == SDLK_DOWN) { a->selected++; clamp_sel(a, count); return; }
    if (key == SDLK_PAGEUP) { a->selected -= rows; clamp_sel(a, count); return; }
    if (key == SDLK_PAGEDOWN) { a->selected += rows; clamp_sel(a, count); return; }
    if (key == SDLK_HOME && a->cmd_len == 0) { a->selected = 0; clamp_sel(a, count); return; }
    if (key == SDLK_END && a->cmd_len == 0) { a->selected = count - 1; clamp_sel(a, count); return; }

    if (key == SDLK_RETURN || key == SDLK_KP_ENTER) {
        if (a->cmd_len > 0) {
            run_command(a, a->cmdline);
            a->cmdline[0] = '\0';
            a->cmd_len = a->cmd_cursor = 0;
        } else if (a->view == VIEW_DES) {
            switch_view(a, VIEW_WATCH);
        } else {
            open_des(a);
        }
        return;
    }

    if (key == SDLK_BACKSPACE && a->cmd_focus) {
        if (a->cmd_cursor > 0) {
            memmove(&a->cmdline[a->cmd_cursor - 1], &a->cmdline[a->cmd_cursor],
                    (size_t)(a->cmd_len - a->cmd_cursor) + 1);
            a->cmd_len--;
            a->cmd_cursor--;
        }
        return;
    }
    if (key == SDLK_LEFT && a->cmd_focus && a->cmd_cursor > 0) {
        a->cmd_cursor--;
        return;
    }
    if (key == SDLK_RIGHT && a->cmd_focus && a->cmd_cursor < a->cmd_len) {
        a->cmd_cursor++;
        return;
    }

    if (a->cmd_len == 0) {
        if (key == SDLK_SPACE) { open_des(a); return; }
        if (key == SDLK_SLASH) {
            snprintf(a->cmdline, sizeof(a->cmdline), "LOOKUP ");
            a->cmd_len = a->cmd_cursor = (int)strlen(a->cmdline);
            a->cmd_focus = true;
            return;
        }
        if (key == SDLK_PLUS || key == SDLK_EQUALS) {
            if (count > 0) toggle_watch(a, list[a->selected]);
            return;
        }
        if (key == SDLK_MINUS) {
            if (count > 0) {
                watchlist_remove(&a->watch, list[a->selected]);
                set_status(a, "Removed");
            }
            return;
        }
        if (key == SDLK_QUESTION) { switch_view(a, VIEW_HELP); return; }
    }
}

static void handle_text(SdlApp *a, const char *text)
{
    for (const char *p = text; *p; p++) {
        if ((unsigned char)*p < 32 || (unsigned char)*p > 126) {
            continue;
        }
        if (a->view == VIEW_FILTERS && a->filter_focus == FF_QUERY) {
            filter_insert(a, *p);
        } else if (a->cmd_focus) {
            cmd_insert(a, *p);
        }
    }
}

static void handle_mouse(SdlApp *a, const SDL_Event *e)
{
    int x = e->button.x;
    int y = e->button.y;
    bool right = e->button.button == SDL_BUTTON_RIGHT;
    bool dbl = e->button.clicks >= 2;

    if (e->type == SDL_MOUSEWHEEL) {
        const int *list = NULL;
        int count = 0;
        if (list_from_view(a, &list, &count) && count > 0) {
            a->selected -= e->wheel.y;
            clamp_sel(a, count);
        }
        return;
    }

    if (e->type != SDL_MOUSEBUTTONDOWN) {
        return;
    }

    if (point_in(a->live_rect, x, y)) {
        a->live_ticks = !a->live_ticks;
        a->chk_live = a->live_ticks;
        set_status(a, "Live %s", a->live_ticks ? "ON" : "OFF");
        return;
    }

    for (int i = 0; i < VIEW_COUNT; i++) {
        if (point_in(a->tab_rects[i], x, y)) {
            switch_view(a, (View)i);
            set_status(a, "View: %s", TAB_LABELS[i]);
            return;
        }
    }

    if (point_in(a->cmd_rect, x, y)) {
        a->cmd_focus = true;
        return;
    }

    if (a->view == VIEW_FILTERS) {
        if (a->pick_open && point_in(a->filter_pick_drop, x, y)) {
            int idx = (y - a->filter_pick_drop.y - 4) / 28;
            if (idx >= 0 && idx < FILTER_ASSET_N) {
                a->filter_asset = idx;
                a->pick_open = false;
            }
            return;
        }
        if (point_in(a->filter_query_rect, x, y)) {
            a->filter_focus = FF_QUERY;
            a->pick_open = false;
            return;
        }
        if (point_in(a->filter_pick_rect, x, y)) {
            a->filter_focus = FF_ASSET;
            a->pick_open = !a->pick_open;
            return;
        }
        for (int i = 0; i < FILTER_SORT_N; i++) {
            if (point_in(a->filter_sort_rects[i], x, y)) {
                a->filter_focus = (FilterFocus)(FF_SORT0 + i);
                a->filter_sort = i;
                a->pick_open = false;
                return;
            }
        }
        for (int i = 0; i < 4; i++) {
            if (point_in(a->filter_chk_rects[i], x, y)) {
                a->filter_focus = (FilterFocus)(FF_LIVE + i);
                if (i == 0) { a->chk_live = !a->chk_live; a->live_ticks = a->chk_live; }
                if (i == 1) a->chk_watch_only = !a->chk_watch_only;
                if (i == 2) { a->chk_gainers = !a->chk_gainers; if (a->chk_gainers) a->chk_losers = false; }
                if (i == 3) { a->chk_losers = !a->chk_losers; if (a->chk_losers) a->chk_gainers = false; }
                a->pick_open = false;
                return;
            }
        }
        a->pick_open = false;
        return;
    }

    {
        const int *list = NULL;
        int count = 0;
        if (list_from_view(a, &list, &count) && count > 0 &&
            point_in(a->list_rect, x, y)) {
            int iy = a->list_rect.y + 46;
            int row = (y - iy) / ROW_H;
            if (row >= 0) {
                int idx = a->scroll + row;
                if (idx >= 0 && idx < count) {
                    a->selected = idx;
                    if (right) {
                        toggle_watch(a, list[idx]);
                    } else if (dbl) {
                        open_des(a);
                    } else {
                        set_status(a, "Selected %s", a->db->vehicles[list[idx]].symbol);
                    }
                }
            }
        }
    }

    if (a->view == VIEW_DES && right && a->detail_index >= 0) {
        toggle_watch(a, a->detail_index);
    }
}

static TTF_Font *load_font(int size)
{
    const char *paths[] = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
        NULL
    };
    for (int i = 0; paths[i]; i++) {
        TTF_Font *f = TTF_OpenFont(paths[i], size);
        if (f) {
            return f;
        }
    }
    return NULL;
}

int sdl_app_run(MarketDB *db)
{
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    if (TTF_Init() != 0) {
        fprintf(stderr, "TTF_Init: %s\n", TTF_GetError());
        SDL_Quit();
        return 1;
    }

    SdlApp app;
    memset(&app, 0, sizeof(app));
    app.db = db;
    app.running = true;
    app.live_ticks = true;
    app.chk_live = true;
    app.cmd_focus = true;
    app.tick_seed = 0xC0FFEEu;
    app.detail_index = -1;
    app.filter_sort = 2;
    watchlist_init(&app.watch);

    app.win = SDL_CreateWindow(
        "BLBG Terminal - SDL2",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        WIN_W, WIN_H, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (!app.win) {
        fprintf(stderr, "SDL_CreateWindow: %s\n", SDL_GetError());
        TTF_Quit();
        SDL_Quit();
        return 1;
    }
    app.ren = SDL_CreateRenderer(app.win, -1,
                                 SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!app.ren) {
        app.ren = SDL_CreateRenderer(app.win, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!app.ren) {
        fprintf(stderr, "SDL_CreateRenderer: %s\n", SDL_GetError());
        SDL_DestroyWindow(app.win);
        TTF_Quit();
        SDL_Quit();
        return 1;
    }
    SDL_SetRenderDrawBlendMode(app.ren, SDL_BLENDMODE_BLEND);

    app.font = load_font(16);
    app.font_sm = load_font(13);
    if (!app.font || !app.font_sm) {
        fprintf(stderr, "Failed to load a TTF font (install fonts-dejavu-core)\n");
        SDL_DestroyRenderer(app.ren);
        SDL_DestroyWindow(app.win);
        TTF_Quit();
        SDL_Quit();
        return 1;
    }

    const char *seeds[] = {"AAPL", "MSFT", "GOOGL", "AMZN", "NVDA",
                           "SPY", "QQQ", "BTC", "EURUSD", "TLT", NULL};
    for (int i = 0; seeds[i]; i++) {
        int idx = market_find_symbol(db, seeds[i]);
        if (idx >= 0) {
            watchlist_add(&app.watch, idx);
        }
    }
    if (app.watch.count == 0) {
        for (uint32_t i = 0; i < db->count && i < 12; i++) {
            watchlist_add(&app.watch, (int)i);
        }
    }
    if (app.watch.count > 0) {
        app.detail_index = app.watch.indices[0];
    }
    refresh_movers(&app);
    set_status(&app, "SDL2 GUI ready — %u vehicles · F8 Filters · mouse + keyboard",
               db->count);

    SDL_StartTextInput();
    app.last_tick_ms = SDL_GetTicks();
    app.last_frame_ms = app.last_tick_ms;

    while (app.running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_QUIT:
                app.running = false;
                break;
            case SDL_KEYDOWN:
                handle_key(&app, &e);
                break;
            case SDL_TEXTINPUT:
                handle_text(&app, e.text.text);
                break;
            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEWHEEL:
                handle_mouse(&app, &e);
                break;
            case SDL_WINDOWEVENT:
                if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    /* Keep logical layout at design size via letterbox? For now redraw. */
                }
                break;
            default:
                break;
            }
        }

        Uint32 now = SDL_GetTicks();
        if (app.live_ticks && now - app.last_tick_ms >= 750) {
            market_tick(app.db, ++app.tick_seed);
            app.last_tick_ms = now;
        }

        frame(&app);

        Uint32 frame_dt = SDL_GetTicks() - app.last_frame_ms;
        if (frame_dt < 16) {
            SDL_Delay(16 - frame_dt);
        }
        app.last_frame_ms = SDL_GetTicks();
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
