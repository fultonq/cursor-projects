#define _POSIX_C_SOURCE 200809L
#include "ui.h"

#include <ctype.h>
#include <math.h>
#include <ncurses.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>

static const char *TAB_LABELS[VIEW_COUNT] = {
    "F2 WATCH", "F3 LOOKUP", "F4 DES", "F5 MOVERS", "F8 FILTER", "F1 HELP"
};

static const char *ASSET_PICK_ITEMS[FILTER_ASSET_COUNT] = {
    "All types", "Equity", "ETF", "Bond", "Mutual", "Crypto", "FX", "Index"
};

static const char *SORT_LABELS[FILTER_SORT_COUNT] = {
    "Symbol", "Name", "Change %", "Volume"
};

static void cmdline_sync_from_box(AppState *app)
{
    app->cmd_len = app->cmd_box.len;
    app->cmd_cursor = app->cmd_box.cursor;
}

static void cmdline_sync_to_box(AppState *app)
{
    app->cmd_box.len = (int)strlen(app->cmdline);
    app->cmd_len = app->cmd_box.len;
    if (app->cmd_cursor > app->cmd_len) {
        app->cmd_cursor = app->cmd_len;
    }
    app->cmd_box.cursor = app->cmd_cursor;
}

void ui_set_status(AppState *app, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(app->status, sizeof(app->status), fmt, ap);
    va_end(ap);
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

void ui_refresh_movers(AppState *app)
{
    app->movers_count = 0;
    for (uint32_t i = 0; i < app->db->count && app->movers_count < 64; i++) {
        AssetType t = (AssetType)app->db->vehicles[i].asset_type;
        if (t == ASSET_STOCK || t == ASSET_ETF || t == ASSET_CRYPTO || t == ASSET_INDEX) {
            app->movers[app->movers_count++] = (int)i;
        }
    }
    for (int i = 1; i < app->movers_count; i++) {
        int key = app->movers[i];
        double kabs = fabs(app->db->vehicles[key].change_pct);
        int j = i - 1;
        while (j >= 0 &&
               fabs(app->db->vehicles[app->movers[j]].change_pct) < kabs) {
            app->movers[j + 1] = app->movers[j];
            j--;
        }
        app->movers[j + 1] = key;
    }
}

static int cmp_symbol(const MarketDB *db, int a, int b)
{
    return strcasecmp(db->vehicles[a].symbol, db->vehicles[b].symbol);
}

static int cmp_name(const MarketDB *db, int a, int b)
{
    return strcasecmp(db->vehicles[a].name, db->vehicles[b].name);
}

static int cmp_chg(const MarketDB *db, int a, int b)
{
    double da = db->vehicles[a].change_pct;
    double dbv = db->vehicles[b].change_pct;
    if (da < dbv) {
        return 1;
    }
    if (da > dbv) {
        return -1;
    }
    return 0;
}

static int cmp_vol(const MarketDB *db, int a, int b)
{
    int64_t va = db->vehicles[a].volume;
    int64_t vb = db->vehicles[b].volume;
    if (va < vb) {
        return 1;
    }
    if (va > vb) {
        return -1;
    }
    return 0;
}

void ui_apply_filters(AppState *app)
{
    app->filter_asset = app->asset_pick.selected;
    app->filter_sort = 0;
    for (int i = 0; i < FILTER_SORT_COUNT; i++) {
        if (app->sort_radio[i].selected) {
            app->filter_sort = i;
            break;
        }
    }
    app->live_ticks = app->chk_live.checked;

    const char *q = app->filter_query;
    app->filtered_count = 0;

    for (uint32_t i = 0; i < app->db->count && app->filtered_count < MAX_FILTERED; i++) {
        const Vehicle *v = &app->db->vehicles[i];
        if (app->filter_asset > 0 &&
            (int)v->asset_type != app->filter_asset - 1) {
            continue;
        }
        if (app->chk_watch_only.checked &&
            !watchlist_contains(&app->watchlist, (int)i)) {
            continue;
        }
        if (app->chk_gainers.checked && v->change_pct < 0.0) {
            continue;
        }
        if (app->chk_losers.checked && v->change_pct >= 0.0) {
            continue;
        }
        if (q[0]) {
            if (!text_match_ci(v->symbol, q) && !text_match_ci(v->name, q) &&
                !text_match_ci(v->sector, q) && !text_match_ci(v->exchange, q)) {
                continue;
            }
        }
        app->filtered[app->filtered_count++] = (int)i;
    }

    /* Simple insertion sort by chosen key. */
    for (int i = 1; i < app->filtered_count; i++) {
        int key = app->filtered[i];
        int j = i - 1;
        while (j >= 0) {
            int c = 0;
            switch (app->filter_sort) {
            case 1: c = cmp_name(app->db, app->filtered[j], key); break;
            case 2: c = cmp_chg(app->db, app->filtered[j], key); break;
            case 3: c = cmp_vol(app->db, app->filtered[j], key); break;
            default: c = cmp_symbol(app->db, app->filtered[j], key); break;
            }
            if (c <= 0) {
                break;
            }
            app->filtered[j + 1] = app->filtered[j];
            j--;
        }
        app->filtered[j + 1] = key;
    }

    /* Also push into lookup results for browsing. */
    app->search_count = app->filtered_count < MAX_SEARCH_HITS
                            ? app->filtered_count
                            : MAX_SEARCH_HITS;
    for (int i = 0; i < app->search_count; i++) {
        app->search_hits[i] = app->filtered[i];
    }
    snprintf(app->search_query, sizeof(app->search_query), "%s",
             q[0] ? q : "(filter)");
}

static int list_from_view(AppState *app, const int **out, int *count)
{
    switch (app->view) {
    case VIEW_WATCHLIST:
        *out = app->watchlist.indices;
        *count = app->watchlist.count;
        return 1;
    case VIEW_LOOKUP:
        *out = app->search_hits;
        *count = app->search_count;
        return 1;
    case VIEW_MOVERS:
        *out = app->movers;
        *count = app->movers_count;
        return 1;
    default:
        *out = NULL;
        *count = 0;
        return 0;
    }
}

static void switch_view(AppState *app, ViewMode view)
{
    app->view = view;
    if (view == VIEW_MOVERS) {
        ui_refresh_movers(app);
    }
    app->list_scroll.focused = (view == VIEW_WATCHLIST || view == VIEW_LOOKUP ||
                                view == VIEW_MOVERS);
    app->cmd_box.focused = false;
    if (view == VIEW_FILTERS) {
        app->filter_focus = FF_QUERY;
        app->filter_box.focused = true;
        app->asset_pick.focused = false;
        for (int i = 0; i < FILTER_SORT_COUNT; i++) {
            app->sort_radio[i].focused = false;
        }
        app->chk_live.focused = false;
        app->chk_watch_only.focused = false;
        app->chk_gainers.focused = false;
        app->chk_losers.focused = false;
    }
    if (view != VIEW_DETAIL && view != VIEW_HELP && view != VIEW_FILTERS) {
        app->list_scroll.selected = 0;
        app->selected = 0;
        w_scroll_ensure_visible(&app->list_scroll);
    }
}

static void open_detail_from_selection(AppState *app)
{
    const int *list = NULL;
    int count = 0;
    if (!list_from_view(app, &list, &count) || count == 0) {
        return;
    }
    app->selected = app->list_scroll.selected;
    if (app->selected < 0 || app->selected >= count) {
        return;
    }
    app->detail_index = list[app->selected];
    app->view = VIEW_DETAIL;
    ui_set_status(app, "DES %s", app->db->vehicles[app->detail_index].symbol);
}

static void toggle_watch_selected(AppState *app)
{
    const int *list = NULL;
    int count = 0;
    int idx = -1;
    if (app->view == VIEW_DETAIL && app->detail_index >= 0) {
        idx = app->detail_index;
    } else if (list_from_view(app, &list, &count) && count > 0) {
        app->selected = app->list_scroll.selected;
        idx = list[app->selected];
    }
    if (idx < 0) {
        return;
    }
    const char *sym = app->db->vehicles[idx].symbol;
    if (watchlist_contains(&app->watchlist, idx)) {
        watchlist_remove(&app->watchlist, idx);
        ui_set_status(app, "Removed %s", sym);
    } else if (watchlist_add(&app->watchlist, idx)) {
        ui_set_status(app, "Added %s", sym);
    } else {
        ui_set_status(app, "Watchlist full");
    }
}

static void add_watch_selected(AppState *app)
{
    const int *list = NULL;
    int count = 0;
    int idx = -1;
    if (app->view == VIEW_DETAIL && app->detail_index >= 0) {
        idx = app->detail_index;
    } else if (list_from_view(app, &list, &count) && count > 0) {
        idx = list[app->list_scroll.selected];
    }
    if (idx < 0) {
        return;
    }
    if (watchlist_add(&app->watchlist, idx)) {
        ui_set_status(app, "Added %s", app->db->vehicles[idx].symbol);
    } else {
        ui_set_status(app, "%s already watched or list full",
                      app->db->vehicles[idx].symbol);
    }
}

static void rem_watch_selected(AppState *app)
{
    const int *list = NULL;
    int count = 0;
    int idx = -1;
    if (app->view == VIEW_DETAIL && app->detail_index >= 0) {
        idx = app->detail_index;
    } else if (list_from_view(app, &list, &count) && count > 0) {
        idx = list[app->list_scroll.selected];
    }
    if (idx < 0) {
        return;
    }
    if (watchlist_remove(&app->watchlist, idx)) {
        ui_set_status(app, "Removed %s", app->db->vehicles[idx].symbol);
    } else {
        ui_set_status(app, "%s not on watchlist", app->db->vehicles[idx].symbol);
    }
}

static void filters_set_focus(AppState *app, FilterFocus f)
{
    app->filter_focus = f;
    app->filter_box.focused = (f == FF_QUERY);
    app->asset_pick.focused = (f == FF_ASSET);
    if (f != FF_ASSET) {
        app->asset_pick.open = false;
    }
    for (int i = 0; i < FILTER_SORT_COUNT; i++) {
        app->sort_radio[i].focused = (f == (FilterFocus)(FF_SORT0 + i));
    }
    app->chk_live.focused = (f == FF_LIVE);
    app->chk_watch_only.focused = (f == FF_WATCH_ONLY);
    app->chk_gainers.focused = (f == FF_GAINERS);
    app->chk_losers.focused = (f == FF_LOSERS);
}

static void draw_quote_row(int y, int x, int maxw, const Vehicle *v, bool selected)
{
    if (selected) {
        attron(COLOR_PAIR(WCP_SEL));
    } else {
        attron(COLOR_PAIR(WCP_AMBER));
    }
    char line[256];
    snprintf(line, sizeof(line),
             "%-8s %-24s %8.2f %+7.2f %+6.2f%% %10lld %-6s",
             v->symbol, v->name, v->last, v->change, v->change_pct,
             (long long)v->volume,
             asset_type_name((AssetType)v->asset_type));
    mvaddnstr(y, x, line, maxw);
    if (selected) {
        attroff(COLOR_PAIR(WCP_SEL));
    } else {
        attroff(COLOR_PAIR(WCP_AMBER));
        int chg_pair = v->change_pct >= 0 ? WCP_UP : WCP_DOWN;
        attron(COLOR_PAIR(chg_pair));
        char chg[32];
        snprintf(chg, sizeof(chg), "%+7.2f %+6.2f%%", v->change, v->change_pct);
        int cx = x + 8 + 1 + 24 + 1 + 8 + 1;
        if (cx + (int)strlen(chg) <= x + maxw) {
            mvaddstr(y, cx, chg);
        }
        attroff(COLOR_PAIR(chg_pair));
    }
}

void ui_init(AppState *app)
{
    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    meta(stdscr, TRUE);
    curs_set(1);
    nodelay(stdscr, TRUE);

    mmask_t mask = BUTTON1_CLICKED | BUTTON1_DOUBLE_CLICKED | BUTTON1_PRESSED |
                   BUTTON3_CLICKED | BUTTON3_PRESSED |
                   BUTTON4_PRESSED | BUTTON5_PRESSED;
    mmask_t old = 0;
    app->mouse_enabled = (mousemask(mask, &old) != 0);
    mouseinterval(180);

    if (has_colors()) {
        start_color();
        use_default_colors();
        init_pair(WCP_FRAME, COLOR_BLACK, COLOR_YELLOW);
        init_pair(WCP_AMBER, COLOR_YELLOW, COLOR_BLACK);
        init_pair(WCP_UP, COLOR_GREEN, COLOR_BLACK);
        init_pair(WCP_DOWN, COLOR_RED, COLOR_BLACK);
        init_pair(WCP_DIM, COLOR_CYAN, COLOR_BLACK);
        init_pair(WCP_INPUT, COLOR_WHITE, COLOR_BLUE);
        init_pair(WCP_SEL, COLOR_BLACK, COLOR_CYAN);
        init_pair(WCP_TITLE, COLOR_WHITE, COLOR_BLACK);
        init_pair(WCP_BOX, COLOR_CYAN, COLOR_BLACK);
        init_pair(WCP_FOCUS, COLOR_YELLOW, COLOR_BLACK);
    }

    app->view = VIEW_WATCHLIST;
    app->selected = 0;
    app->detail_index = -1;
    app->cmdline[0] = '\0';
    app->cmd_len = 0;
    app->cmd_cursor = 0;
    app->search_query[0] = '\0';
    app->search_count = 0;
    app->running = true;
    app->live_ticks = true;
    app->tick_seed = 0xC0FFEEu;
    app->filter_query[0] = '\0';
    app->filter_asset = 0;
    app->filter_sort = 2;
    app->filtered_count = 0;
    watchlist_init(&app->watchlist);

    w_textbox_init(&app->cmd_box, app->cmdline, (int)sizeof(app->cmdline));
    app->cmd_box.placeholder = "type HELP, LOOKUP <q>, DES <sym> ...";
    app->cmd_box.bordered = false;

    w_textbox_init(&app->filter_box, app->filter_query,
                   (int)sizeof(app->filter_query));
    app->filter_box.placeholder = "filter text (symbol/name/sector)";
    app->filter_box.bordered = true;

    w_pick_init(&app->asset_pick, ASSET_PICK_ITEMS, FILTER_ASSET_COUNT, 0);

    for (int i = 0; i < FILTER_SORT_COUNT; i++) {
        app->sort_radio[i].label = SORT_LABELS[i];
        app->sort_radio[i].selected = (i == app->filter_sort);
        app->sort_radio[i].focused = false;
    }

    app->chk_live = (WCheck){0, 0, "Live ticks", true, false};
    app->chk_watch_only = (WCheck){0, 0, "Watchlist only", false, false};
    app->chk_gainers = (WCheck){0, 0, "Gainers only", false, false};
    app->chk_losers = (WCheck){0, 0, "Losers only", false, false};

    memset(&app->list_scroll, 0, sizeof(app->list_scroll));
    app->list_scroll.bordered = true;
    app->list_scroll.focused = true;

    const char *seeds[] = {"AAPL", "MSFT", "GOOGL", "AMZN", "NVDA",
                           "SPY", "QQQ", "BTC", "EURUSD", "TLT", NULL};
    for (int i = 0; seeds[i]; i++) {
        int idx = market_find_symbol(app->db, seeds[i]);
        if (idx >= 0) {
            watchlist_add(&app->watchlist, idx);
        }
    }
    if (app->watchlist.count == 0) {
        for (uint32_t i = 0; i < app->db->count && i < 12; i++) {
            watchlist_add(&app->watchlist, (int)i);
        }
    }

    ui_refresh_movers(app);
    if (app->watchlist.count > 0) {
        app->detail_index = app->watchlist.indices[0];
    }
    ui_set_status(app,
                  "Ready - widgets: box/textbox/scroll/radio/picklist/check  F8=Filters  mouse:%s",
                  app->mouse_enabled ? "on" : "off");
}

void ui_shutdown(void)
{
    mousemask(0, NULL);
    endwin();
}

static void draw_header(AppState *app)
{
    attron(COLOR_PAIR(WCP_FRAME) | A_BOLD);
    mvhline(0, 0, ' ', COLS);

    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    char tbuf[64];
    strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M:%S", &tm_now);

    mvprintw(0, 1, " BLBG  TERMINAL  |  Market Monitor  |  %u SEC  |  %s  |  ",
             app->db->count, tbuf);
    app->live_hit.x0 = getcurx(stdscr);
    printw("LIVE:%s", app->live_ticks ? "ON " : "OFF");
    app->live_hit.x1 = getcurx(stdscr);
    attroff(COLOR_PAIR(WCP_FRAME) | A_BOLD);
}

static void draw_tabs(AppState *app)
{
    int x = 1;
    for (int i = 0; i < VIEW_COUNT; i++) {
        if ((ViewMode)i == app->view) {
            attron(COLOR_PAIR(WCP_SEL) | A_BOLD);
        } else {
            attron(COLOR_PAIR(WCP_AMBER));
        }
        app->tab_hit[i].x0 = x;
        mvprintw(1, x, " %s ", TAB_LABELS[i]);
        int w = (int)strlen(TAB_LABELS[i]) + 2;
        app->tab_hit[i].x1 = x + w;
        if ((ViewMode)i == app->view) {
            attroff(COLOR_PAIR(WCP_SEL) | A_BOLD);
        } else {
            attroff(COLOR_PAIR(WCP_AMBER));
        }
        x += w + 1;
    }

    attron(COLOR_PAIR(WCP_DIM));
    int right = COLS - 28;
    if (right < x + 2) {
        right = x + 2;
    }
    app->tick_hit.x0 = right;
    mvprintw(1, right, "F6 tick");
    app->tick_hit.x1 = right + 7;
    app->livebtn_hit.x0 = app->tick_hit.x1 + 2;
    mvprintw(1, app->livebtn_hit.x0, "F7 live");
    app->livebtn_hit.x1 = app->livebtn_hit.x0 + 7;
    app->quit_hit.x0 = app->livebtn_hit.x1 + 2;
    mvprintw(1, app->quit_hit.x0, "F10 quit");
    app->quit_hit.x1 = app->quit_hit.x0 + 8;
    attroff(COLOR_PAIR(WCP_DIM));
}

static void draw_list_view(AppState *app, const char *title)
{
    const int *list = NULL;
    int count = 0;
    list_from_view(app, &list, &count);

    char box_title[96];
    if (app->view == VIEW_LOOKUP && app->search_query[0]) {
        snprintf(box_title, sizeof(box_title), "%s  q=%s  (%d)",
                 title, app->search_query, count);
    } else {
        snprintf(box_title, sizeof(box_title), "%s  (%d)", title, count);
    }

    int top = 2;
    int box_h = LINES - top - 3;
    if (box_h < 5) {
        box_h = 5;
    }
    w_scroll_layout(&app->list_scroll, top, 0, box_h, COLS, box_title, true);
    w_scroll_set_total(&app->list_scroll, count);
    app->list_scroll.selected = app->selected;
    w_scroll_ensure_visible(&app->list_scroll);
    app->selected = app->list_scroll.selected;

    w_scroll_draw_chrome(&app->list_scroll);

    int iy = w_scroll_inner_top(&app->list_scroll);
    int rows = w_scroll_inner_rows(&app->list_scroll);
    int ix = w_scroll_inner_left(&app->list_scroll);
    int iw = w_scroll_inner_width(&app->list_scroll);

    /* Column header inside box. */
    if (rows >= 1) {
        attron(COLOR_PAIR(WCP_DIM) | A_BOLD);
        mvaddnstr(iy, ix,
                  "TICKER   NAME                     LAST     CHG    CHG%     VOLUME TYPE",
                  iw);
        attroff(COLOR_PAIR(WCP_DIM) | A_BOLD);
        iy++;
        rows--;
        /* Adjust scroll window to account for header line visually:
           we keep selected relative to data rows below header. */
    }

    if (count == 0) {
        attron(COLOR_PAIR(WCP_DIM));
        mvaddnstr(iy, ix + 1, "(empty - LOOKUP / ADD / F8 Filters)", iw - 1);
        attroff(COLOR_PAIR(WCP_DIM));
        return;
    }

    /* Recompute scroll for data rows only. */
    int data_rows = rows;
    if (data_rows < 1) {
        return;
    }
    int start = app->list_scroll.scroll;
    /* When header takes a row, ensure_visible used full inner rows;
       clamp start again for data_rows. */
    if (app->selected < start) {
        start = app->selected;
    }
    if (app->selected >= start + data_rows) {
        start = app->selected - data_rows + 1;
    }
    if (start < 0) {
        start = 0;
    }
    app->list_scroll.scroll = start;

    for (int r = 0; r < data_rows && start + r < count; r++) {
        const Vehicle *v = &app->db->vehicles[list[start + r]];
        draw_quote_row(iy + r, ix, iw, v, (start + r) == app->selected);
    }
}

static void draw_detail(AppState *app)
{
    WRect box = {2, 0, LINES - 5, COLS};
    if (box.h < 10) {
        box.h = 10;
    }
    w_box_draw(&box, "SECURITY DESCRIPTION  [DES]", true);

    if (app->detail_index < 0 ||
        (uint32_t)app->detail_index >= app->db->count) {
        w_label(4, 3, "No security selected. Double-click a row or DES <symbol>.",
                WCP_DIM, false);
        return;
    }

    const Vehicle *v = &app->db->vehicles[app->detail_index];
    int chg = v->change_pct >= 0 ? WCP_UP : WCP_DOWN;

    attron(COLOR_PAIR(WCP_AMBER) | A_BOLD);
    mvprintw(4, 3, "%s", v->symbol);
    attroff(COLOR_PAIR(WCP_AMBER) | A_BOLD);
    attron(COLOR_PAIR(WCP_TITLE));
    mvprintw(4, 15, "%s", v->name);
    attroff(COLOR_PAIR(WCP_TITLE));

    attron(COLOR_PAIR(WCP_DIM));
    mvprintw(5, 3, "%s | %s | %s | %s",
             asset_type_name((AssetType)v->asset_type),
             v->exchange, v->sector, v->currency);
    attroff(COLOR_PAIR(WCP_DIM));

    attron(COLOR_PAIR(WCP_AMBER) | A_BOLD);
    mvprintw(7, 3, "LAST  %12.4f", v->last);
    attroff(COLOR_PAIR(WCP_AMBER) | A_BOLD);
    attron(COLOR_PAIR(chg) | A_BOLD);
    mvprintw(7, 28, "%+.4f  (%+.2f%%)", v->change, v->change_pct);
    attroff(COLOR_PAIR(chg) | A_BOLD);

    /* Two inner wireframe panels. */
    WRect left = {9, 2, 10, COLS / 2 - 3};
    WRect right = {9, COLS / 2, 10, COLS / 2 - 2};
    if (right.x + right.w >= COLS - 1) {
        right.w = COLS - right.x - 2;
    }
    w_box_draw(&left, "Quote", false);
    w_box_draw(&right, "Fundamentals", false);

    attron(COLOR_PAIR(WCP_AMBER));
    mvprintw(11, 4, "BID        %12.4f", v->bid);
    mvprintw(12, 4, "ASK        %12.4f", v->ask);
    mvprintw(13, 4, "OPEN       %12.4f", v->open);
    mvprintw(14, 4, "HIGH       %12.4f", v->high);
    mvprintw(15, 4, "LOW        %12.4f", v->low);
    mvprintw(16, 4, "PREV       %12.4f", v->prev_close);

    mvprintw(11, right.x + 2, "VOLUME     %14lld", (long long)v->volume);
    mvprintw(12, right.x + 2, "AVG VOL    %14lld", (long long)v->avg_volume);
    mvprintw(13, right.x + 2, "MKT CAP $M %14.2f", v->market_cap);
    mvprintw(14, right.x + 2, "P/E        %14.2f", v->pe_ratio);
    mvprintw(15, right.x + 2, "EPS        %14.2f", v->eps);
    mvprintw(16, right.x + 2, "ON WATCH   %14s",
             watchlist_contains(&app->watchlist, app->detail_index) ? "YES" : "NO");
    attroff(COLOR_PAIR(WCP_AMBER));
}

static void draw_filters(AppState *app)
{
    app->chk_live.checked = app->live_ticks;

    WRect outer = {2, 0, LINES - 5, COLS};
    if (outer.h < 14) {
        outer.h = 14;
    }
    w_box_draw(&outer, "FILTERS  [wireframe / textbox / radio / picklist / checkbox]", true);

    /* Query text box */
    w_label(4, 3, "Text box", WCP_DIM, false);
    w_textbox_layout(&app->filter_box, 3, 14, COLS - 18, true);
    w_textbox_draw(&app->filter_box);

    /* Picklist */
    w_pick_layout(&app->asset_pick, 6, 3, 36, "Picklist");
    w_pick_draw(&app->asset_pick);

    /* Radio group in a box */
    WRect radio_box = {6, 42, 8, 28};
    if (radio_box.x + radio_box.w >= COLS - 1) {
        radio_box.x = 3;
        radio_box.y = 10;
    }
    w_box_draw(&radio_box, "Sort (radio)", app->filter_focus >= FF_SORT0 &&
                                              app->filter_focus <= FF_SORT3);
    for (int i = 0; i < FILTER_SORT_COUNT; i++) {
        app->sort_radio[i].y = radio_box.y + 2 + i;
        app->sort_radio[i].x = radio_box.x + 2;
        w_radio_draw(&app->sort_radio[i]);
    }

    /* Checkboxes in a box */
    WRect chk_box = {10, 3, 7, 36};
    if (app->asset_pick.open) {
        /* keep checkboxes visible below dropdown when possible */
        chk_box.y = 15;
        if (chk_box.y + chk_box.h >= LINES - 4) {
            chk_box.y = LINES - 4 - chk_box.h;
        }
    }
    w_box_draw(&chk_box, "Options (checkbox)",
               app->filter_focus >= FF_LIVE && app->filter_focus <= FF_LOSERS);
    app->chk_live.y = chk_box.y + 1;
    app->chk_live.x = chk_box.x + 2;
    app->chk_watch_only.y = chk_box.y + 2;
    app->chk_watch_only.x = chk_box.x + 2;
    app->chk_gainers.y = chk_box.y + 3;
    app->chk_gainers.x = chk_box.x + 2;
    app->chk_losers.y = chk_box.y + 4;
    app->chk_losers.x = chk_box.x + 2;
    w_check_draw(&app->chk_live);
    w_check_draw(&app->chk_watch_only);
    w_check_draw(&app->chk_gainers);
    w_check_draw(&app->chk_losers);

    attron(COLOR_PAIR(WCP_DIM));
    mvprintw(outer.y + outer.h - 2, 3,
             "Tab/Shift-Tab focus widgets | Space toggle | Enter apply -> LOOKUP | Esc close picklist");
    attroff(COLOR_PAIR(WCP_DIM));

    /* Draw picklist dropdown last so it overlays. */
    if (app->asset_pick.open) {
        w_pick_draw(&app->asset_pick);
    }
}

static void draw_help(AppState *app)
{
    WRect box = {2, 0, LINES - 5, COLS};
    w_box_draw(&box, "HELP", true);

    static const char *lines[] = {
        "Widgets: wireframe box | text box | scroll list+bar | radio | picklist | checkbox",
        "",
        "F2 Watch  F3 Lookup  F4 DES  F5 Movers  F8 Filters  F1 Help  F10 Quit",
        "Tab cycles main views; on Filters, Tab cycles widgets",
        "Lists: arrows/PgUp/PgDn/Home/End, mouse wheel, click, double-click=DES",
        "CMD text box: type LOOKUP/DES/ADD/REM  |  / starts LOOKUP  |  + - watch",
        "Filters: text box query, asset picklist, sort radios, option checkboxes",
        NULL
    };
    attron(COLOR_PAIR(WCP_AMBER));
    for (int i = 0; lines[i] && 4 + i < box.y + box.h - 1; i++) {
        mvprintw(4 + i, 3, "%s", lines[i]);
    }
    attroff(COLOR_PAIR(WCP_AMBER));
    if (!app->mouse_enabled) {
        attron(COLOR_PAIR(WCP_DOWN));
        mvprintw(box.y + box.h - 2, 3, "Mouse unavailable (TERM=%s)",
                 getenv("TERM") ? getenv("TERM") : "?");
        attroff(COLOR_PAIR(WCP_DOWN));
    }
}

static void draw_footer(AppState *app)
{
    int y = LINES - 2;
    app->cmd_y = y;

    attron(COLOR_PAIR(WCP_DIM));
    mvhline(y - 1, 0, ACS_HLINE, COLS);
    mvprintw(y - 1, 2, " %s ", app->status);
    attroff(COLOR_PAIR(WCP_DIM));

    /* Command text box (borderless field with label). */
    attron(COLOR_PAIR(WCP_INPUT) | A_BOLD);
    mvhline(y, 0, ' ', COLS);
    mvaddstr(y, 0, " CMD>");
    attroff(COLOR_PAIR(WCP_INPUT) | A_BOLD);
    w_textbox_layout(&app->cmd_box, y, 5, COLS - 5, false);
    /* Keep focus false unless user clicked CMD - caret still shown when typing. */
    if (app->view != VIEW_FILTERS) {
        app->cmd_box.focused = true;
    }
    cmdline_sync_to_box(app);
    w_textbox_draw(&app->cmd_box);

    attron(COLOR_PAIR(WCP_DIM));
    mvhline(y + 1, 0, ' ', COLS);
    mvprintw(y + 1, 1, "C17 | widgets | mouse:%s | %s",
             app->mouse_enabled ? "on" : "off",
             app->db->header.description);
    attroff(COLOR_PAIR(WCP_DIM));
}

void ui_draw(AppState *app)
{
    erase();
    draw_header(app);
    draw_tabs(app);

    switch (app->view) {
    case VIEW_WATCHLIST:
        draw_list_view(app, "WATCHLIST");
        break;
    case VIEW_LOOKUP:
        draw_list_view(app, "LOOKUP");
        break;
    case VIEW_DETAIL:
        draw_detail(app);
        break;
    case VIEW_MOVERS:
        draw_list_view(app, "MOVERS");
        break;
    case VIEW_FILTERS:
        draw_filters(app);
        break;
    case VIEW_HELP:
        draw_help(app);
        break;
    default:
        break;
    }

    draw_footer(app);
    refresh();
}

static bool hit_span(const HitSpan *h, int x)
{
    return h->x1 > h->x0 && x >= h->x0 && x < h->x1;
}

static void run_command(AppState *app, const char *raw);

static void handle_filters_key(AppState *app, int ch)
{
    if (ch == '\t') {
        filters_set_focus(app, (FilterFocus)((app->filter_focus + 1) % FF_COUNT));
        return;
    }
    if (ch == KEY_BTAB) {
        filters_set_focus(app,
                          (FilterFocus)((app->filter_focus + FF_COUNT - 1) % FF_COUNT));
        return;
    }
    if (ch == 27) {
        if (app->asset_pick.open) {
            app->asset_pick.open = false;
            return;
        }
        switch_view(app, VIEW_WATCHLIST);
        return;
    }

    if (app->filter_box.focused && w_textbox_key(&app->filter_box, ch)) {
        return;
    }
    if (app->asset_pick.focused && w_pick_key(&app->asset_pick, ch)) {
        return;
    }
    for (int i = 0; i < FILTER_SORT_COUNT; i++) {
        if (app->sort_radio[i].focused && w_radio_key(&app->sort_radio[i], ch)) {
            w_radio_select_group(app->sort_radio, FILTER_SORT_COUNT, i);
            return;
        }
    }
    if (app->chk_live.focused && w_check_key(&app->chk_live, ch)) {
        app->live_ticks = app->chk_live.checked;
        return;
    }
    if (app->chk_watch_only.focused && w_check_key(&app->chk_watch_only, ch)) {
        return;
    }
    if (app->chk_gainers.focused && w_check_key(&app->chk_gainers, ch)) {
        if (app->chk_gainers.checked) {
            app->chk_losers.checked = false;
        }
        return;
    }
    if (app->chk_losers.focused && w_check_key(&app->chk_losers, ch)) {
        if (app->chk_losers.checked) {
            app->chk_gainers.checked = false;
        }
        return;
    }

    if (ch == '\n' || ch == KEY_ENTER) {
        ui_apply_filters(app);
        switch_view(app, VIEW_LOOKUP);
        app->list_scroll.selected = 0;
        app->selected = 0;
        ui_set_status(app, "Filter applied - %d matches", app->filtered_count);
        return;
    }

    /* Arrow navigate focus when not in open picklist/textbox typing. */
    if (ch == KEY_DOWN && !app->asset_pick.open && !app->filter_box.focused) {
        filters_set_focus(app, (FilterFocus)((app->filter_focus + 1) % FF_COUNT));
    } else if (ch == KEY_UP && !app->asset_pick.open && !app->filter_box.focused) {
        filters_set_focus(app,
                          (FilterFocus)((app->filter_focus + FF_COUNT - 1) % FF_COUNT));
    }
}

static void handle_mouse(AppState *app)
{
    MEVENT ev;
    if (getmouse(&ev) != OK) {
        return;
    }
    int x = ev.x;
    int y = ev.y;
    bool btn1 = (ev.bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED | BUTTON1_DOUBLE_CLICKED)) != 0;
    bool btn1_dbl = (ev.bstate & BUTTON1_DOUBLE_CLICKED) != 0;
    bool btn3 = (ev.bstate & (BUTTON3_CLICKED | BUTTON3_PRESSED)) != 0;

    if (y == 0 && btn1 && hit_span(&app->live_hit, x)) {
        app->live_ticks = !app->live_ticks;
        app->chk_live.checked = app->live_ticks;
        ui_set_status(app, "Live ticks %s", app->live_ticks ? "ON" : "OFF");
        return;
    }
    if (y == 1) {
        for (int i = 0; i < VIEW_COUNT; i++) {
            if (hit_span(&app->tab_hit[i], x) && (btn1 || btn3)) {
                switch_view(app, (ViewMode)i);
                if ((ViewMode)i == VIEW_FILTERS) {
                    filters_set_focus(app, FF_QUERY);
                }
                ui_set_status(app, "View: %s", TAB_LABELS[i]);
                return;
            }
        }
        if (btn1 && hit_span(&app->tick_hit, x)) {
            market_tick(app->db, ++app->tick_seed);
            ui_refresh_movers(app);
            ui_set_status(app, "Market tick applied");
            return;
        }
        if (btn1 && hit_span(&app->livebtn_hit, x)) {
            app->live_ticks = !app->live_ticks;
            app->chk_live.checked = app->live_ticks;
            ui_set_status(app, "Live ticks %s", app->live_ticks ? "ON" : "OFF");
            return;
        }
        if (btn1 && hit_span(&app->quit_hit, x)) {
            app->running = false;
            return;
        }
    }

    if (app->view == VIEW_FILTERS) {
        if (w_textbox_mouse(&app->filter_box, y, x, ev.bstate)) {
            filters_set_focus(app, FF_QUERY);
            return;
        }
        if (w_pick_mouse(&app->asset_pick, y, x, ev.bstate)) {
            filters_set_focus(app, FF_ASSET);
            return;
        }
        for (int i = 0; i < FILTER_SORT_COUNT; i++) {
            if (w_radio_mouse(&app->sort_radio[i], y, x, ev.bstate)) {
                w_radio_select_group(app->sort_radio, FILTER_SORT_COUNT, i);
                filters_set_focus(app, (FilterFocus)(FF_SORT0 + i));
                return;
            }
        }
        if (w_check_mouse(&app->chk_live, y, x, ev.bstate)) {
            filters_set_focus(app, FF_LIVE);
            app->live_ticks = app->chk_live.checked;
            return;
        }
        if (w_check_mouse(&app->chk_watch_only, y, x, ev.bstate)) {
            filters_set_focus(app, FF_WATCH_ONLY);
            return;
        }
        if (w_check_mouse(&app->chk_gainers, y, x, ev.bstate)) {
            filters_set_focus(app, FF_GAINERS);
            if (app->chk_gainers.checked) {
                app->chk_losers.checked = false;
            }
            return;
        }
        if (w_check_mouse(&app->chk_losers, y, x, ev.bstate)) {
            filters_set_focus(app, FF_LOSERS);
            if (app->chk_losers.checked) {
                app->chk_gainers.checked = false;
            }
            return;
        }
        return;
    }

    if (y == app->cmd_y && btn1) {
        app->cmd_box.focused = true;
        w_textbox_mouse(&app->cmd_box, y, x, ev.bstate);
        cmdline_sync_from_box(app);
        return;
    }

    {
        const int *list = NULL;
        int count = 0;
        if (list_from_view(app, &list, &count) && count > 0) {
            if (w_scroll_mouse(&app->list_scroll, y, x, ev.bstate)) {
                app->selected = app->list_scroll.selected;
                if (btn3) {
                    toggle_watch_selected(app);
                    return;
                }
                if (btn1_dbl) {
                    open_detail_from_selection(app);
                    return;
                }
                if (btn1) {
                    ui_set_status(app, "Selected %s",
                                  app->db->vehicles[list[app->selected]].symbol);
                }
                return;
            }
        }
    }

    if (app->view == VIEW_DETAIL && btn3) {
        toggle_watch_selected(app);
    }
}

static void run_command(AppState *app, const char *raw)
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

    char verb[32] = {0};
    char arg[96] = {0};
    if (sscanf(p, "%31s %95[^\n]", verb, arg) < 1) {
        return;
    }
    for (char *c = verb; *c; c++) {
        *c = (char)toupper((unsigned char)*c);
    }

    if (strcmp(verb, "QUIT") == 0 || strcmp(verb, "EXIT") == 0 || strcmp(verb, "Q") == 0) {
        app->running = false;
        return;
    }
    if (strcmp(verb, "HELP") == 0 || strcmp(verb, "H") == 0) {
        switch_view(app, VIEW_HELP);
        return;
    }
    if (strcmp(verb, "WEI") == 0 || strcmp(verb, "WATCH") == 0) {
        switch_view(app, VIEW_WATCHLIST);
        ui_set_status(app, "Watchlist - %d", app->watchlist.count);
        return;
    }
    if (strcmp(verb, "FILTER") == 0 || strcmp(verb, "FILT") == 0) {
        switch_view(app, VIEW_FILTERS);
        filters_set_focus(app, FF_QUERY);
        return;
    }
    if (strcmp(verb, "TOP") == 0 || strcmp(verb, "MOVERS") == 0) {
        switch_view(app, VIEW_MOVERS);
        return;
    }
    if (strcmp(verb, "TICK") == 0) {
        market_tick(app->db, ++app->tick_seed);
        ui_refresh_movers(app);
        ui_set_status(app, "Market tick applied");
        return;
    }
    if (strcmp(verb, "CLEAR") == 0) {
        watchlist_clear(&app->watchlist);
        ui_set_status(app, "Watchlist cleared");
        return;
    }
    if (strcmp(verb, "LIVE") == 0) {
        if (strcasecmp(arg, "on") == 0) {
            app->live_ticks = true;
        } else if (strcasecmp(arg, "off") == 0) {
            app->live_ticks = false;
        } else {
            app->live_ticks = !app->live_ticks;
        }
        app->chk_live.checked = app->live_ticks;
        ui_set_status(app, "Live ticks %s", app->live_ticks ? "ON" : "OFF");
        return;
    }
    if (strcmp(verb, "LOOKUP") == 0 || strcmp(verb, "FIND") == 0 || strcmp(verb, "SECF") == 0) {
        if (!arg[0]) {
            ui_set_status(app, "Usage: LOOKUP <text>");
            return;
        }
        snprintf(app->search_query, sizeof(app->search_query), "%s", arg);
        app->search_count = market_search(app->db, arg, app->search_hits, MAX_SEARCH_HITS);
        switch_view(app, VIEW_LOOKUP);
        ui_set_status(app, "LOOKUP \"%s\" - %d hits", arg, app->search_count);
        return;
    }
    if (strcmp(verb, "DES") == 0 || strcmp(verb, "QUOTE") == 0) {
        if (!arg[0]) {
            open_detail_from_selection(app);
            return;
        }
        char sym[SYMBOL_LEN];
        sscanf(arg, "%11s", sym);
        int idx = market_find_symbol(app->db, sym);
        if (idx < 0) {
            ui_set_status(app, "Unknown symbol: %s", sym);
            return;
        }
        app->detail_index = idx;
        app->view = VIEW_DETAIL;
        ui_set_status(app, "DES %s", sym);
        return;
    }
    if (strcmp(verb, "ADD") == 0) {
        if (!arg[0]) {
            add_watch_selected(app);
            return;
        }
        char sym[SYMBOL_LEN];
        sscanf(arg, "%11s", sym);
        int idx = market_find_symbol(app->db, sym);
        if (idx < 0) {
            ui_set_status(app, "Unknown: %s", sym);
            return;
        }
        if (watchlist_add(&app->watchlist, idx)) {
            ui_set_status(app, "Added %s", sym);
        } else {
            ui_set_status(app, "%s already watched or full", sym);
        }
        return;
    }
    if (strcmp(verb, "REM") == 0 || strcmp(verb, "DEL") == 0) {
        if (!arg[0]) {
            rem_watch_selected(app);
            return;
        }
        char sym[SYMBOL_LEN];
        sscanf(arg, "%11s", sym);
        int idx = market_find_symbol(app->db, sym);
        if (idx < 0) {
            ui_set_status(app, "Unknown: %s", sym);
            return;
        }
        if (watchlist_remove(&app->watchlist, idx)) {
            ui_set_status(app, "Removed %s", sym);
        } else {
            ui_set_status(app, "%s not watched", sym);
        }
        return;
    }
    if (!arg[0] && strlen(verb) <= SYMBOL_LEN - 1) {
        int idx = market_find_symbol(app->db, verb);
        if (idx >= 0) {
            app->detail_index = idx;
            app->view = VIEW_DETAIL;
            ui_set_status(app, "DES %s", verb);
            return;
        }
    }
    ui_set_status(app, "Unknown command: %s - HELP", verb);
}

void ui_handle_input(AppState *app, int ch)
{
    if (ch == KEY_MOUSE) {
        handle_mouse(app);
        return;
    }
    if (ch == KEY_RESIZE) {
        ui_set_status(app, "Resized %dx%d", COLS, LINES);
        return;
    }
    if (ch == KEY_F(10) || ch == 17) {
        app->running = false;
        return;
    }
    if (ch == KEY_F(1)) {
        switch_view(app, VIEW_HELP);
        return;
    }
    if (ch == KEY_F(2)) {
        switch_view(app, VIEW_WATCHLIST);
        return;
    }
    if (ch == KEY_F(3)) {
        switch_view(app, VIEW_LOOKUP);
        return;
    }
    if (ch == KEY_F(4)) {
        switch_view(app, VIEW_DETAIL);
        return;
    }
    if (ch == KEY_F(5)) {
        switch_view(app, VIEW_MOVERS);
        return;
    }
    if (ch == KEY_F(8)) {
        switch_view(app, VIEW_FILTERS);
        filters_set_focus(app, FF_QUERY);
        return;
    }
    if (ch == KEY_F(6)) {
        market_tick(app->db, ++app->tick_seed);
        ui_refresh_movers(app);
        ui_set_status(app, "Market tick applied");
        return;
    }
    if (ch == KEY_F(7)) {
        app->live_ticks = !app->live_ticks;
        app->chk_live.checked = app->live_ticks;
        ui_set_status(app, "Live ticks %s", app->live_ticks ? "ON" : "OFF");
        return;
    }

    if (app->view == VIEW_FILTERS) {
        handle_filters_key(app, ch);
        return;
    }

    /* Global Tab cycles main views (not Filters focus). */
    if (ch == '\t') {
        ViewMode next = (ViewMode)((app->view + 1) % VIEW_COUNT);
        switch_view(app, next);
        if (next == VIEW_FILTERS) {
            filters_set_focus(app, FF_QUERY);
        }
        ui_set_status(app, "View: %s", TAB_LABELS[app->view]);
        return;
    }
    if (ch == KEY_BTAB) {
        ViewMode prev = (ViewMode)((app->view + VIEW_COUNT - 1) % VIEW_COUNT);
        switch_view(app, prev);
        ui_set_status(app, "View: %s", TAB_LABELS[app->view]);
        return;
    }

    /* List scroll keys when command line empty-ish navigation preferred:
       always allow scroll keys; text goes to cmd box. */
    if (ch == KEY_UP || ch == KEY_DOWN || ch == KEY_PPAGE || ch == KEY_NPAGE ||
        ((ch == KEY_HOME || ch == KEY_END) && app->cmd_box.len == 0)) {
        const int *list = NULL;
        int count = 0;
        if (list_from_view(app, &list, &count)) {
            app->list_scroll.focused = true;
            w_scroll_set_total(&app->list_scroll, count);
            app->list_scroll.selected = app->selected;
            if (w_scroll_key(&app->list_scroll, ch)) {
                app->selected = app->list_scroll.selected;
                return;
            }
        }
    }

    if (ch == '\n' || ch == KEY_ENTER) {
        cmdline_sync_from_box(app);
        if (app->cmd_box.len > 0) {
            run_command(app, app->cmdline);
            app->cmdline[0] = '\0';
            app->cmd_box.len = 0;
            app->cmd_box.cursor = 0;
            app->cmd_box.view_off = 0;
            cmdline_sync_from_box(app);
        } else if (app->view == VIEW_DETAIL) {
            switch_view(app, VIEW_WATCHLIST);
        } else {
            open_detail_from_selection(app);
        }
        return;
    }

    if (ch == 27) {
        if (app->cmd_box.len > 0) {
            app->cmdline[0] = '\0';
            app->cmd_box.len = 0;
            app->cmd_box.cursor = 0;
            cmdline_sync_from_box(app);
            ui_set_status(app, "Command cleared");
        } else if (app->view == VIEW_DETAIL || app->view == VIEW_HELP) {
            switch_view(app, VIEW_WATCHLIST);
        }
        return;
    }

    /* Shortcuts when cmd empty */
    if (app->cmd_box.len == 0) {
        if (ch == ' ') {
            open_detail_from_selection(app);
            return;
        }
        if (ch == '+' || ch == '=') {
            add_watch_selected(app);
            return;
        }
        if (ch == '-' || ch == '_') {
            rem_watch_selected(app);
            return;
        }
        if (ch == '/') {
            snprintf(app->cmdline, sizeof(app->cmdline), "LOOKUP ");
            app->cmd_box.len = (int)strlen(app->cmdline);
            app->cmd_box.cursor = app->cmd_box.len;
            return;
        }
        if (ch == '?') {
            switch_view(app, VIEW_HELP);
            return;
        }
    }

    app->cmd_box.focused = true;
    if (w_textbox_key(&app->cmd_box, ch)) {
        cmdline_sync_from_box(app);
    }
}
