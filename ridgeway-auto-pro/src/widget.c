#define _POSIX_C_SOURCE 200809L
#include "widget.h"

#include <ctype.h>
#include <ncurses.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

bool w_rect_contains(const WRect *r, int y, int x)
{
    return y >= r->y && y < r->y + r->h && x >= r->x && x < r->x + r->w;
}

void w_rect_clip_print(int y, int x, int maxw, const char *s)
{
    if (maxw <= 0 || !s) {
        return;
    }
    mvaddnstr(y, x, s, maxw);
}

void w_label(int y, int x, const char *text, int pair, bool bold)
{
    if (bold) {
        attron(COLOR_PAIR(pair) | A_BOLD);
    } else {
        attron(COLOR_PAIR(pair));
    }
    mvaddstr(y, x, text ? text : "");
    if (bold) {
        attroff(COLOR_PAIR(pair) | A_BOLD);
    } else {
        attroff(COLOR_PAIR(pair));
    }
}

void w_box_draw(const WRect *r, const char *title, bool focused)
{
    if (r->h < 2 || r->w < 2) {
        return;
    }
    int pair = focused ? WCP_FOCUS : WCP_BOX;
    attron(COLOR_PAIR(pair) | (focused ? A_BOLD : 0));
    mvaddch(r->y, r->x, ACS_ULCORNER);
    mvaddch(r->y, r->x + r->w - 1, ACS_URCORNER);
    mvaddch(r->y + r->h - 1, r->x, ACS_LLCORNER);
    mvaddch(r->y + r->h - 1, r->x + r->w - 1, ACS_LRCORNER);
    mvhline(r->y, r->x + 1, ACS_HLINE, r->w - 2);
    mvhline(r->y + r->h - 1, r->x + 1, ACS_HLINE, r->w - 2);
    mvvline(r->y + 1, r->x, ACS_VLINE, r->h - 2);
    mvvline(r->y + 1, r->x + r->w - 1, ACS_VLINE, r->h - 2);
    attroff(COLOR_PAIR(pair) | (focused ? A_BOLD : 0));

    if (title && title[0] && r->w > 6) {
        char cap[96];
        snprintf(cap, sizeof(cap), " %.*s ", r->w - 4, title);
        attron(COLOR_PAIR(WCP_TITLE) | A_BOLD);
        mvaddnstr(r->y, r->x + 2, cap, r->w - 4);
        attroff(COLOR_PAIR(WCP_TITLE) | A_BOLD);
    }
}

/* ---------------- text box ---------------- */

void w_textbox_init(WTextBox *tb, char *buf, int cap)
{
    memset(tb, 0, sizeof(*tb));
    tb->buf = buf;
    tb->cap = cap;
    if (buf) {
        tb->len = (int)strlen(buf);
        tb->cursor = tb->len;
    }
    tb->bordered = true;
}

void w_textbox_layout(WTextBox *tb, int y, int x, int w, bool bordered)
{
    tb->r.y = y;
    tb->r.x = x;
    tb->r.w = w;
    tb->r.h = bordered ? 3 : 1;
    tb->bordered = bordered;
}

static int tb_field_width(const WTextBox *tb)
{
    int w = tb->bordered ? tb->r.w - 2 : tb->r.w;
    return w > 1 ? w : 1;
}

static int tb_field_y(const WTextBox *tb)
{
    return tb->bordered ? tb->r.y + 1 : tb->r.y;
}

static int tb_field_x(const WTextBox *tb)
{
    return tb->bordered ? tb->r.x + 1 : tb->r.x;
}

static void tb_sync_view(WTextBox *tb)
{
    int fw = tb_field_width(tb);
    if (tb->cursor < tb->view_off) {
        tb->view_off = tb->cursor;
    }
    if (tb->cursor - tb->view_off >= fw) {
        tb->view_off = tb->cursor - fw + 1;
    }
    if (tb->view_off < 0) {
        tb->view_off = 0;
    }
}

void w_textbox_draw(const WTextBox *tb)
{
    if (tb->bordered) {
        w_box_draw(&tb->r, NULL, tb->focused);
    }

    int fy = tb_field_y(tb);
    int fx = tb_field_x(tb);
    int fw = tb_field_width(tb);

    attron(COLOR_PAIR(tb->focused ? WCP_INPUT : WCP_DIM));
    mvhline(fy, fx, ' ', fw);

    const char *show = tb->buf;
    bool ph = false;
    if ((!show || !show[0]) && tb->placeholder && !tb->focused) {
        show = tb->placeholder;
        ph = true;
    }
    if (show) {
        int off = ph ? 0 : tb->view_off;
        if (off < 0) {
            off = 0;
        }
        if ((int)strlen(show) > off) {
            mvaddnstr(fy, fx, show + off, fw);
        }
    }
    attroff(COLOR_PAIR(tb->focused ? WCP_INPUT : WCP_DIM));

    if (tb->focused && !ph) {
        int cx = fx + (tb->cursor - tb->view_off);
        if (cx >= fx && cx < fx + fw) {
            move(fy, cx);
            curs_set(1);
        }
    }
}

bool w_textbox_key(WTextBox *tb, int ch)
{
    if (!tb->focused) {
        return false;
    }
    if (ch == KEY_LEFT) {
        if (tb->cursor > 0) {
            tb->cursor--;
        }
        tb_sync_view(tb);
        return true;
    }
    if (ch == KEY_RIGHT) {
        if (tb->cursor < tb->len) {
            tb->cursor++;
        }
        tb_sync_view(tb);
        return true;
    }
    if (ch == KEY_HOME || ch == 1) {
        tb->cursor = 0;
        tb_sync_view(tb);
        return true;
    }
    if (ch == KEY_END || ch == 5) {
        tb->cursor = tb->len;
        tb_sync_view(tb);
        return true;
    }
    if (ch == 21) { /* Ctrl-U */
        tb->buf[0] = '\0';
        tb->len = 0;
        tb->cursor = 0;
        tb->view_off = 0;
        return true;
    }
    if (ch == 11) { /* Ctrl-K */
        tb->buf[tb->cursor] = '\0';
        tb->len = tb->cursor;
        return true;
    }
    if (ch == KEY_BACKSPACE || ch == 127 || ch == 8) {
        if (tb->cursor > 0) {
            memmove(&tb->buf[tb->cursor - 1], &tb->buf[tb->cursor],
                    (size_t)(tb->len - tb->cursor) + 1);
            tb->len--;
            tb->cursor--;
            tb_sync_view(tb);
        }
        return true;
    }
    if (ch == KEY_DC) {
        if (tb->cursor < tb->len) {
            memmove(&tb->buf[tb->cursor], &tb->buf[tb->cursor + 1],
                    (size_t)(tb->len - tb->cursor));
            tb->len--;
        }
        return true;
    }
    if (ch >= 32 && ch < 127) {
        if (tb->len >= tb->cap - 1) {
            return true;
        }
        memmove(&tb->buf[tb->cursor + 1], &tb->buf[tb->cursor],
                (size_t)(tb->len - tb->cursor) + 1);
        tb->buf[tb->cursor] = (char)ch;
        tb->len++;
        tb->cursor++;
        tb_sync_view(tb);
        return true;
    }
    return false;
}

bool w_textbox_mouse(WTextBox *tb, int y, int x, int bstate)
{
    (void)bstate;
    if (!w_rect_contains(&tb->r, y, x)) {
        return false;
    }
    tb->focused = true;
    int fx = tb_field_x(tb);
    int fy = tb_field_y(tb);
    if (y == fy) {
        int pos = x - fx + tb->view_off;
        if (pos < 0) {
            pos = 0;
        }
        if (pos > tb->len) {
            pos = tb->len;
        }
        tb->cursor = pos;
        tb_sync_view(tb);
    }
    return true;
}

/* ---------------- scroll ---------------- */

void w_scroll_layout(WScroll *sc, int y, int x, int h, int w,
                     const char *title, bool bordered)
{
    sc->r.y = y;
    sc->r.x = x;
    sc->r.h = h;
    sc->r.w = w;
    sc->title = title;
    sc->bordered = bordered;
    sc->row_h = 1;
}

void w_scroll_set_total(WScroll *sc, int total)
{
    sc->total = total < 0 ? 0 : total;
    if (sc->selected >= sc->total) {
        sc->selected = sc->total > 0 ? sc->total - 1 : 0;
    }
    if (sc->selected < 0) {
        sc->selected = 0;
    }
    w_scroll_ensure_visible(sc);
}

int w_scroll_inner_top(const WScroll *sc)
{
    return sc->bordered ? sc->r.y + 1 : sc->r.y;
}

int w_scroll_inner_rows(const WScroll *sc)
{
    int h = sc->bordered ? sc->r.h - 2 : sc->r.h;
    return h > 0 ? h : 0;
}

int w_scroll_inner_left(const WScroll *sc)
{
    return sc->bordered ? sc->r.x + 1 : sc->r.x;
}

int w_scroll_inner_width(const WScroll *sc)
{
    /* Reserve 1 col for scrollbar when bordered and total > rows. */
    int w = sc->bordered ? sc->r.w - 2 : sc->r.w;
    if (sc->bordered && sc->total > w_scroll_inner_rows(sc)) {
        w -= 1;
    }
    return w > 1 ? w : 1;
}

void w_scroll_ensure_visible(WScroll *sc)
{
    int rows = w_scroll_inner_rows(sc);
    if (rows <= 0) {
        sc->scroll = 0;
        return;
    }
    if (sc->selected < sc->scroll) {
        sc->scroll = sc->selected;
    }
    if (sc->selected >= sc->scroll + rows) {
        sc->scroll = sc->selected - rows + 1;
    }
    if (sc->scroll < 0) {
        sc->scroll = 0;
    }
    int max_scroll = sc->total - rows;
    if (max_scroll < 0) {
        max_scroll = 0;
    }
    if (sc->scroll > max_scroll) {
        sc->scroll = max_scroll;
    }
}

void w_scroll_draw_chrome(const WScroll *sc)
{
    if (sc->bordered) {
        w_box_draw(&sc->r, sc->title, sc->focused);
    } else if (sc->title) {
        w_label(sc->r.y, sc->r.x, sc->title, WCP_TITLE, true);
    }

    int rows = w_scroll_inner_rows(sc);
    if (!sc->bordered || rows <= 0 || sc->total <= rows) {
        return;
    }

    /* Scrollbar on right inner edge. */
    int bar_x = sc->r.x + sc->r.w - 2;
    int top = w_scroll_inner_top(sc);
    attron(COLOR_PAIR(WCP_DIM));
    for (int i = 0; i < rows; i++) {
        mvaddch(top + i, bar_x, ACS_CKBOARD);
    }
    attroff(COLOR_PAIR(WCP_DIM));

    int thumb_h = rows * rows / sc->total;
    if (thumb_h < 1) {
        thumb_h = 1;
    }
    int max_scroll = sc->total - rows;
    int thumb_y = top;
    if (max_scroll > 0) {
        thumb_y = top + (rows - thumb_h) * sc->scroll / max_scroll;
    }
    attron(COLOR_PAIR(sc->focused ? WCP_FOCUS : WCP_AMBER) | A_BOLD);
    for (int i = 0; i < thumb_h && thumb_y + i < top + rows; i++) {
        mvaddch(thumb_y + i, bar_x, ACS_BLOCK);
    }
    attroff(COLOR_PAIR(sc->focused ? WCP_FOCUS : WCP_AMBER) | A_BOLD);
}

int w_scroll_item_at(const WScroll *sc, int y)
{
    int top = w_scroll_inner_top(sc);
    int rows = w_scroll_inner_rows(sc);
    if (y < top || y >= top + rows) {
        return -1;
    }
    int idx = sc->scroll + (y - top);
    if (idx < 0 || idx >= sc->total) {
        return -1;
    }
    return idx;
}

bool w_scroll_key(WScroll *sc, int ch)
{
    if (!sc->focused) {
        return false;
    }
    int rows = w_scroll_inner_rows(sc);
    if (ch == KEY_UP) {
        if (sc->selected > 0) {
            sc->selected--;
        }
        w_scroll_ensure_visible(sc);
        return true;
    }
    if (ch == KEY_DOWN) {
        if (sc->selected + 1 < sc->total) {
            sc->selected++;
        }
        w_scroll_ensure_visible(sc);
        return true;
    }
    if (ch == KEY_PPAGE) {
        sc->selected -= rows > 0 ? rows : 1;
        if (sc->selected < 0) {
            sc->selected = 0;
        }
        w_scroll_ensure_visible(sc);
        return true;
    }
    if (ch == KEY_NPAGE) {
        sc->selected += rows > 0 ? rows : 1;
        if (sc->total > 0 && sc->selected >= sc->total) {
            sc->selected = sc->total - 1;
        }
        w_scroll_ensure_visible(sc);
        return true;
    }
    if (ch == KEY_HOME) {
        sc->selected = 0;
        w_scroll_ensure_visible(sc);
        return true;
    }
    if (ch == KEY_END) {
        sc->selected = sc->total > 0 ? sc->total - 1 : 0;
        w_scroll_ensure_visible(sc);
        return true;
    }
    return false;
}

bool w_scroll_mouse(WScroll *sc, int y, int x, int bstate)
{
    if (!w_rect_contains(&sc->r, y, x)) {
        return false;
    }
    sc->focused = true;

    if (bstate & BUTTON4_PRESSED) {
        if (sc->selected > 0) {
            sc->selected--;
        }
        w_scroll_ensure_visible(sc);
        return true;
    }
    if (bstate & BUTTON5_PRESSED) {
        if (sc->selected + 1 < sc->total) {
            sc->selected++;
        }
        w_scroll_ensure_visible(sc);
        return true;
    }

    int idx = w_scroll_item_at(sc, y);
    if (idx >= 0 && (bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED |
                               BUTTON1_DOUBLE_CLICKED | BUTTON3_CLICKED |
                               BUTTON3_PRESSED))) {
        sc->selected = idx;
        w_scroll_ensure_visible(sc);
        return true;
    }
    return true; /* click inside box focuses even on border */
}

/* ---------------- checkbox ---------------- */

int w_check_width(const WCheck *c)
{
    return 4 + (c->label ? (int)strlen(c->label) : 0);
}

void w_check_draw(const WCheck *c)
{
    int pair = c->focused ? WCP_SEL : WCP_AMBER;
    if (c->focused) {
        attron(COLOR_PAIR(pair) | A_BOLD);
    } else {
        attron(COLOR_PAIR(pair));
    }
    mvprintw(c->y, c->x, "[%c] %s", c->checked ? 'X' : ' ',
             c->label ? c->label : "");
    if (c->focused) {
        attroff(COLOR_PAIR(pair) | A_BOLD);
    } else {
        attroff(COLOR_PAIR(pair));
    }
}

bool w_check_key(WCheck *c, int ch)
{
    if (!c->focused) {
        return false;
    }
    if (ch == ' ' || ch == '\n' || ch == KEY_ENTER) {
        c->checked = !c->checked;
        return true;
    }
    return false;
}

bool w_check_mouse(WCheck *c, int y, int x, int bstate)
{
    if (!(bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED))) {
        return false;
    }
    if (y != c->y) {
        return false;
    }
    if (x < c->x || x >= c->x + w_check_width(c)) {
        return false;
    }
    c->focused = true;
    c->checked = !c->checked;
    return true;
}

/* ---------------- radio ---------------- */

int w_radio_width(const WRadio *r)
{
    return 4 + (r->label ? (int)strlen(r->label) : 0);
}

void w_radio_draw(const WRadio *r)
{
    int pair = r->focused ? WCP_SEL : WCP_AMBER;
    if (r->focused) {
        attron(COLOR_PAIR(pair) | A_BOLD);
    } else {
        attron(COLOR_PAIR(pair));
    }
    mvprintw(r->y, r->x, "(%c) %s", r->selected ? '*' : ' ',
             r->label ? r->label : "");
    if (r->focused) {
        attroff(COLOR_PAIR(pair) | A_BOLD);
    } else {
        attroff(COLOR_PAIR(pair));
    }
}

void w_radio_select_group(WRadio *items, int count, int index)
{
    for (int i = 0; i < count; i++) {
        items[i].selected = (i == index);
    }
}

bool w_radio_key(WRadio *r, int ch)
{
    if (!r->focused) {
        return false;
    }
    if (ch == ' ' || ch == '\n' || ch == KEY_ENTER) {
        r->selected = true;
        return true;
    }
    return false;
}

bool w_radio_mouse(WRadio *r, int y, int x, int bstate)
{
    if (!(bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED))) {
        return false;
    }
    if (y != r->y) {
        return false;
    }
    if (x < r->x || x >= r->x + w_radio_width(r)) {
        return false;
    }
    r->focused = true;
    r->selected = true;
    return true;
}

/* ---------------- picklist ---------------- */

void w_pick_init(WPickList *p, const char **items, int count, int selected)
{
    memset(p, 0, sizeof(*p));
    p->items = items;
    p->count = count;
    p->selected = (selected >= 0 && selected < count) ? selected : 0;
    p->drop_rows = 8;
}

void w_pick_layout(WPickList *p, int y, int x, int w, const char *label)
{
    p->label = label;
    int lx = label ? (int)strlen(label) + 1 : 0;
    p->r.y = y;
    p->r.x = x + lx;
    p->r.w = w - lx;
    if (p->r.w < 8) {
        p->r.w = 8;
    }
    p->r.h = 3;
}

WRect w_pick_dropdown_rect(const WPickList *p)
{
    WRect d;
    int rows = p->count < p->drop_rows ? p->count : p->drop_rows;
    if (rows < 1) {
        rows = 1;
    }
    d.y = p->r.y + p->r.h - 1;
    d.x = p->r.x;
    d.w = p->r.w;
    d.h = rows + 2;
    return d;
}

void w_pick_draw(const WPickList *p)
{
    if (p->label) {
        w_label(p->r.y + 1, p->r.x - (int)strlen(p->label) - 1, p->label,
                WCP_DIM, false);
    }
    w_box_draw(&p->r, NULL, p->focused && !p->open);

    const char *cur = (p->items && p->selected >= 0 && p->selected < p->count)
                          ? p->items[p->selected]
                          : "";
    attron(COLOR_PAIR(p->focused ? WCP_INPUT : WCP_AMBER));
    mvhline(p->r.y + 1, p->r.x + 1, ' ', p->r.w - 2);
    char line[128];
    snprintf(line, sizeof(line), "%.*s %s", p->r.w - 4, cur,
             p->open ? "▲" : "▼");
    /* Prefer ASCII arrows for terminals without unicode. */
    snprintf(line, sizeof(line), "%-*.*s %c", p->r.w - 4, p->r.w - 4, cur,
             p->open ? '^' : 'v');
    mvaddnstr(p->r.y + 1, p->r.x + 1, line, p->r.w - 2);
    attroff(COLOR_PAIR(p->focused ? WCP_INPUT : WCP_AMBER));

    if (!p->open || !p->items) {
        return;
    }

    WRect d = w_pick_dropdown_rect(p);
    w_box_draw(&d, NULL, true);
    int rows = d.h - 2;
    if (p->drop_scroll < 0) {
        /* const cast via local */
    }
    int scroll = p->drop_scroll;
    if (scroll > p->count - rows) {
        scroll = p->count - rows;
    }
    if (scroll < 0) {
        scroll = 0;
    }
    for (int i = 0; i < rows && scroll + i < p->count; i++) {
        bool sel = (scroll + i) == p->selected;
        if (sel) {
            attron(COLOR_PAIR(WCP_SEL));
        } else {
            attron(COLOR_PAIR(WCP_AMBER));
        }
        mvhline(d.y + 1 + i, d.x + 1, ' ', d.w - 2);
        mvaddnstr(d.y + 1 + i, d.x + 1, p->items[scroll + i], d.w - 2);
        if (sel) {
            attroff(COLOR_PAIR(WCP_SEL));
        } else {
            attroff(COLOR_PAIR(WCP_AMBER));
        }
    }
}

bool w_pick_key(WPickList *p, int ch)
{
    if (!p->focused) {
        return false;
    }
    if (ch == ' ' || ch == KEY_ENTER || ch == '\n') {
        if (p->open) {
            p->open = false;
        } else {
            p->open = true;
            p->drop_scroll = p->selected - p->drop_rows / 2;
            if (p->drop_scroll < 0) {
                p->drop_scroll = 0;
            }
        }
        return true;
    }
    if (!p->open) {
        if (ch == KEY_DOWN || ch == KEY_UP) {
            p->open = true;
            return true;
        }
        return false;
    }
    if (ch == 27) { /* Esc */
        p->open = false;
        return true;
    }
    if (ch == KEY_UP) {
        if (p->selected > 0) {
            p->selected--;
        }
        if (p->selected < p->drop_scroll) {
            p->drop_scroll = p->selected;
        }
        return true;
    }
    if (ch == KEY_DOWN) {
        if (p->selected + 1 < p->count) {
            p->selected++;
        }
        int rows = p->drop_rows;
        if (p->selected >= p->drop_scroll + rows) {
            p->drop_scroll = p->selected - rows + 1;
        }
        return true;
    }
    if (ch == KEY_HOME) {
        p->selected = 0;
        p->drop_scroll = 0;
        return true;
    }
    if (ch == KEY_END) {
        p->selected = p->count > 0 ? p->count - 1 : 0;
        return true;
    }
    return false;
}

bool w_pick_mouse(WPickList *p, int y, int x, int bstate)
{
    bool click = (bstate & (BUTTON1_CLICKED | BUTTON1_PRESSED |
                            BUTTON1_DOUBLE_CLICKED)) != 0;
    bool wheel_up = (bstate & BUTTON4_PRESSED) != 0;
    bool wheel_down = (bstate & BUTTON5_PRESSED) != 0;

    if (p->open) {
        WRect d = w_pick_dropdown_rect(p);
        if (w_rect_contains(&d, y, x)) {
            p->focused = true;
            if (wheel_up && p->drop_scroll > 0) {
                p->drop_scroll--;
                return true;
            }
            if (wheel_down && p->drop_scroll + (d.h - 2) < p->count) {
                p->drop_scroll++;
                return true;
            }
            if (click && y > d.y && y < d.y + d.h - 1) {
                int idx = p->drop_scroll + (y - d.y - 1);
                if (idx >= 0 && idx < p->count) {
                    p->selected = idx;
                    p->open = false;
                }
                return true;
            }
            return true;
        }
        if (click) {
            /* Click outside closes. */
            p->open = false;
            /* Don't consume so other widgets can handle. */
            return false;
        }
    }

    if (w_rect_contains(&p->r, y, x)) {
        p->focused = true;
        if (click) {
            p->open = !p->open;
            if (p->open) {
                p->drop_scroll = p->selected - p->drop_rows / 2;
                if (p->drop_scroll < 0) {
                    p->drop_scroll = 0;
                }
            }
            return true;
        }
        return true;
    }
    return false;
}
