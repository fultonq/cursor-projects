#ifndef UI_H
#define UI_H

#include "market.h"
#include "widget.h"

#define FILTER_ASSET_COUNT  (ASSET_COUNT + 1) /* + All */
#define FILTER_SORT_COUNT   4
#define MAX_FILTERED        512

typedef enum {
    VIEW_WATCHLIST = 0,
    VIEW_LOOKUP,
    VIEW_DETAIL,
    VIEW_MOVERS,
    VIEW_FILTERS,
    VIEW_HELP,
    VIEW_COUNT
} ViewMode;

/* Focus targets on the Filters panel. */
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
    FF_APPLY_HINT,
    FF_COUNT
} FilterFocus;

typedef struct {
    int x0;
    int x1;
} HitSpan;

typedef struct {
    MarketDB  *db;
    Watchlist  watchlist;
    ViewMode   view;
    int        selected;
    int        detail_index;
    char       cmdline[128];
    int        cmd_len;
    int        cmd_cursor;
    char       status[160];
    char       search_query[64];
    int        search_hits[MAX_SEARCH_HITS];
    int        search_count;
    int        movers[64];
    int        movers_count;
    bool       running;
    bool       live_ticks;
    bool       mouse_enabled;
    uint32_t   tick_seed;

    /* Widgets shared across list views. */
    WScroll    list_scroll;
    WTextBox   cmd_box;

    /* Filters panel widgets. */
    char       filter_query[64];
    WTextBox   filter_box;
    WPickList  asset_pick;
    WRadio     sort_radio[FILTER_SORT_COUNT];
    WCheck     chk_live;
    WCheck     chk_watch_only;
    WCheck     chk_gainers;
    WCheck     chk_losers;
    FilterFocus filter_focus;
    int        filtered[MAX_FILTERED];
    int        filtered_count;
    int        filter_asset;   /* 0=All, else AssetType+1 */
    int        filter_sort;    /* 0..3 */

    HitSpan    tab_hit[VIEW_COUNT];
    HitSpan    live_hit;
    HitSpan    tick_hit;
    HitSpan    livebtn_hit;
    HitSpan    quit_hit;
    int        cmd_y;
} AppState;

void ui_init(AppState *app);
void ui_shutdown(void);
void ui_draw(AppState *app);
void ui_handle_input(AppState *app, int ch);
void ui_refresh_movers(AppState *app);
void ui_apply_filters(AppState *app);
void ui_set_status(AppState *app, const char *fmt, ...);

static inline void ui_handle_key(AppState *app, int ch)
{
    ui_handle_input(app, ch);
}

#endif /* UI_H */
