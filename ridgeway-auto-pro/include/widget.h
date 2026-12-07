#ifndef WIDGET_H
#define WIDGET_H

#include <stdbool.h>

/* Color-pair IDs used by widgets (must match ui init_pair indices). */
enum {
    WCP_FRAME = 1,   /* header amber/yellow frame accents */
    WCP_AMBER = 2,
    WCP_UP = 3,
    WCP_DOWN = 4,
    WCP_DIM = 5,
    WCP_INPUT = 6,
    WCP_SEL = 7,
    WCP_TITLE = 8,
    WCP_BOX = 9,     /* wireframe box border */
    WCP_FOCUS = 10   /* focused widget border */
};

typedef struct {
    int y;
    int x;
    int h;
    int w;
} WRect;

bool w_rect_contains(const WRect *r, int y, int x);
void w_rect_clip_print(int y, int x, int maxw, const char *s);

/* Wireframe box with optional title. focused => bright border. */
void w_box_draw(const WRect *r, const char *title, bool focused);

/* Single-line label inside a box or free. */
void w_label(int y, int x, const char *text, int pair, bool bold);

/* -------- Text box -------- */
typedef struct {
    WRect r;           /* h should be 3 (border+field) or 1 for borderless */
    char *buf;
    int   cap;
    int   len;
    int   cursor;
    int   view_off;    /* horizontal scroll into buf */
    bool  focused;
    bool  bordered;
    const char *placeholder;
} WTextBox;

void w_textbox_init(WTextBox *tb, char *buf, int cap);
void w_textbox_layout(WTextBox *tb, int y, int x, int w, bool bordered);
void w_textbox_draw(const WTextBox *tb);
bool w_textbox_key(WTextBox *tb, int ch);      /* true if consumed */
bool w_textbox_mouse(WTextBox *tb, int y, int x, int bstate);

/* -------- Scroll viewport (vertical list chrome + scrollbar) -------- */
typedef struct {
    WRect r;           /* outer box including border */
    int   total;       /* item count */
    int   selected;    /* selected index */
    int   scroll;      /* first visible index */
    int   row_h;       /* usually 1 */
    bool  focused;
    bool  bordered;
    const char *title;
} WScroll;

void w_scroll_layout(WScroll *sc, int y, int x, int h, int w,
                     const char *title, bool bordered);
void w_scroll_set_total(WScroll *sc, int total);
void w_scroll_ensure_visible(WScroll *sc);
void w_scroll_draw_chrome(const WScroll *sc);  /* box + scrollbar */
int  w_scroll_inner_top(const WScroll *sc);
int  w_scroll_inner_rows(const WScroll *sc);
int  w_scroll_inner_left(const WScroll *sc);
int  w_scroll_inner_width(const WScroll *sc);
bool w_scroll_key(WScroll *sc, int ch);
bool w_scroll_mouse(WScroll *sc, int y, int x, int bstate);
/* Map mouse Y to item index, or -1. */
int  w_scroll_item_at(const WScroll *sc, int y);

/* -------- Checkbox -------- */
typedef struct {
    int y, x;
    const char *label;
    bool checked;
    bool focused;
} WCheck;

void w_check_draw(const WCheck *c);
bool w_check_key(WCheck *c, int ch);
bool w_check_mouse(WCheck *c, int y, int x, int bstate);
int  w_check_width(const WCheck *c);

/* -------- Radio button (member of a group) -------- */
typedef struct {
    int y, x;
    const char *label;
    bool selected;
    bool focused;
} WRadio;

void w_radio_draw(const WRadio *r);
bool w_radio_key(WRadio *r, int ch); /* Space/Enter selects */
bool w_radio_mouse(WRadio *r, int y, int x, int bstate);
void w_radio_select_group(WRadio *items, int count, int index);
int  w_radio_width(const WRadio *r);

/* -------- Picklist (collapsed field + drop-down list) -------- */
typedef struct {
    WRect r;                 /* collapsed field rect (h=3 bordered) */
    const char **items;
    int count;
    int selected;
    int drop_scroll;
    int drop_rows;           /* max visible rows when open */
    bool open;
    bool focused;
    const char *label;       /* left caption */
} WPickList;

void w_pick_init(WPickList *p, const char **items, int count, int selected);
void w_pick_layout(WPickList *p, int y, int x, int w, const char *label);
void w_pick_draw(const WPickList *p);
bool w_pick_key(WPickList *p, int ch);
bool w_pick_mouse(WPickList *p, int y, int x, int bstate);
WRect w_pick_dropdown_rect(const WPickList *p);

#endif /* WIDGET_H */
