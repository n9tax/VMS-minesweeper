/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Joe <joe@n9tax.com> */
/*
 * main.c - Terminal Minesweeper: splash screen, board menu, and the game loop.
 *
 * Everything visible lives here.  The rules are in mines.c, the screen and
 * keyboard in term.c, and the operating system behind plat.h.  This file draws
 * and decides; it does not know what a terminal is.
 *
 * The screen is exactly 80x24 and every row is accounted for:
 *
 *   row  0        title
 *   rows 2-20     status panel, columns 0-14
 *   rows 2-21     minefield, columns 16-79 (the box is centred in there)
 *   row  22       result banner
 *   row  23       prompt
 *
 * The panel is on the left because the screen is much wider than it is tall:
 * rows are the scarce resource, so the status display spends columns instead.
 * That is also why a square is one character wide with a one-column gap --
 * Expert is 30 squares across, and 30 two-character squares plus the panel
 * would not fit in 80 columns.
 */
#include "mines.h"
#include "term.h"
#include "score.h"

/* Defined further down, but the play loop calls it. */
static void offer_score(const Board *b, long secs);
#include "plat.h"

#include <string.h>

#define VERSION "V1.0"

/* ------------------------------------------------------------- geometry --- */

#define PANEL_X 0
#define PANEL_Y 2
#define PANEL_W 16
#define PANEL_H 19

/* Inside the panel: the key column, the description column, and where a
 * three-digit counter starts if it is to sit centred. */
#define PANEL_KEY (PANEL_X + 2)
#define PANEL_USE (PANEL_X + 9)
#define PANEL_NUM (PANEL_X + 1 + (PANEL_W - 2 - 3) / 2)

#define FIELD_X 17
#define FIELD_W (TERM_COLS - FIELD_X)
#define FIELD_Y 2
#define FIELD_H 20

#define ROW_BANNER 22
#define ROW_PROMPT 23

/* Top-left corner of the minefield box, set by layout(). */
static int box_col = FIELD_X;
static int box_row = FIELD_Y;

typedef struct {
    const char *name;
    int w, h, mines;
} Level;

/* The three classic boards.  Expert is 30x16, which is the widest that fits. */
static const Level levels[3] = {
    { "BEGINNER",      9,  9, 10 },
    { "INTERMEDIATE", 16, 16, 40 },
    { "EXPERT",       30, 16, 99 }
};

#define NLEVELS 3

static void layout(const Board *b)
{
    int w = 2 * b->w + 1;
    int h = b->h + 2;

    box_col = FIELD_X + (FIELD_W - w) / 2;
    box_row = FIELD_Y + (FIELD_H - h) / 2;
    if (box_col < FIELD_X) box_col = FIELD_X;
    if (box_row < FIELD_Y) box_row = FIELD_Y;
}

static int cell_col(int x)
{
    return box_col + 1 + 2 * x;
}

static int cell_row(int y)
{
    return box_row + 1 + y;
}

/* ------------------------------------------------------------ ascii art --- */

/*
 * A 6x5 block font, just the letters MINESWEEPER needs.  Rendered as
 * reverse-video spaces, which is how you get solid blocks out of a VT100.
 * Eleven letters at 6 columns plus a 1-column gap is 76 of the 80 columns.
 */
static const char *const art_font[8][5] = {
    /* M */ { "#    #", "##  ##", "# ## #", "#    #", "#    #" },
    /* I */ { "######", "  ##  ", "  ##  ", "  ##  ", "######" },
    /* N */ { "##   #", "###  #", "# ## #", "#  ###", "#   ##" },
    /* E */ { "######", "##    ", "##### ", "##    ", "######" },
    /* S */ { " #####", "##    ", " #### ", "    ##", "##### " },
    /* W */ { "#    #", "#    #", "# ## #", "##  ##", "#    #" },
    /* P */ { "##### ", "##  ##", "##### ", "##    ", "##    " },
    /* R */ { "##### ", "##  ##", "##### ", "## ## ", "##  ##" }
};

static const char art_index[] = "MINESWPR";

#define ART_W 6
#define ART_H 5

static void draw_art(int top)
{
    static const char word[] = "MINESWEEPER";
    int i, r, c;
    int col0 = (TERM_COLS - ((int)sizeof(word) - 1) * (ART_W + 1) + 1) / 2;

    for (i = 0; word[i]; i++) {
        const char *at = strchr(art_index, word[i]);
        int gi;

        if (at == 0) continue;
        gi = (int)(at - art_index);

        for (r = 0; r < ART_H; r++) {
            const char *bits = art_font[gi][r];
            for (c = 0; c < ART_W; c++) {
                if (bits[c] == '#')
                    term_put(col0 + i * (ART_W + 1) + c, top + r, ' ', T_REVERSE);
            }
        }
    }
}

/* ---------------------------------------------------------------- splash --- */

#define MENU_ROW 11
#define MENU_COL 18
#define MENU_W   43

static void draw_menu_row(int i, int selected)
{
    int attr = selected ? T_REVERSE : T_NORMAL;
    int row = MENU_ROW + i;

    term_fill(MENU_COL, row, MENU_W, ' ', attr);
    term_put(MENU_COL + 2, row, (char)('1' + i), attr | T_BOLD);
    term_puts(MENU_COL + 6, row, levels[i].name, attr);
    term_num(MENU_COL + 21, row, (long)levels[i].w, 2, ' ', attr);
    term_puts(MENU_COL + 24, row, "x", attr);
    term_num(MENU_COL + 26, row, (long)levels[i].h, 2, ' ', attr);
    term_num(MENU_COL + 33, row, (long)levels[i].mines, 3, ' ', attr);
    term_puts(MENU_COL + 37, row, "mines", attr);
}

static void draw_splash(int selected)
{
    int i;

    term_clear();

    term_center(1, "T E R M I N A L", T_BOLD);
    draw_art(3);

    term_fill(8, 9, TERM_COLS - 16, G_HLINE, T_GRAPH);

    for (i = 0; i < NLEVELS; i++)
        draw_menu_row(i, i == selected);

    term_center(15, "Up/Down or W/S to choose    SPACE or ENTER to start"
                    "    1-3 to jump", T_NORMAL);
    term_center(17, "In game:  ARROWS or WASD move    SPACE uncovers"
                    "    M marks a mine", T_NORMAL);
    term_center(19, "Q  quit", T_NORMAL);

    term_center(22, "Terminal Minesweeper " VERSION
                    "   GPL v3 or later, with no warranty", T_NORMAL);

    term_setcursor(MENU_COL + 2, MENU_ROW + selected);
}

/* Returns the chosen level, or -1 to quit. */
static int splash(void)
{
    int selected = 0;
    int dirty = 1;

    term_drain();

    for (;;) {
        int k;

        if (dirty) {
            draw_splash(selected);
            term_refresh();
            dirty = 0;
        }

        k = term_getkey();
        if (k == KEY_NONE) {
            plat_wait_ms(40);
            continue;
        }

        switch (k) {
        case KEY_UP:
        case 'w': case 'W':
            if (selected > 0) { selected--; dirty = 1; }
            break;
        case KEY_DOWN:
        case 's': case 'S':
            if (selected < NLEVELS - 1) { selected++; dirty = 1; }
            break;
        case ' ':
        case KEY_ENTER:
            return selected;
        case '1': return 0;
        case '2': return 1;
        case '3': return 2;
        case 'q': case 'Q':
            return -1;
        case 'r': case 'R':
            term_invalidate();
            dirty = 1;
            break;
        default:
            break;
        }
    }
}

/* ------------------------------------------------------------- the board --- */

/*
 * What a square looks like.  The covered glyph and the mine glyph are from the
 * spec; '/' is a flag that turned out to be wrong, which the original draws as
 * a crossed-out mine.
 *
 * That was 'X' first, and it was a mistake: next to 'x' for a mine it differs
 * only in case, so a losing board looks like it has mines the numbers do not
 * account for.  A wrong flag must not resemble a mine -- someone reading the
 * board is counting mines, and case is not a difference you can count at a
 * glance on a VT100.
 */
static char cell_glyph(const Board *b, int x, int y, int *attr)
{
    int c = mines_cell(b, x, y);

    *attr = T_NORMAL;

    if (c & CELL_WRONG) {
        *attr = T_BOLD;
        return '/';
    }
    if (c & CELL_OPEN) {
        if (c & CELL_MINE) {
            /* The one you stepped on stands out from the rest. */
            *attr = (c & CELL_BOOM) ? T_REVERSE : T_BOLD;
            return 'x';
        }
        if (b->adj[y][x] == 0)
            return ' ';
        *attr = T_BOLD;
        return (char)('0' + b->adj[y][x]);
    }
    if (c & CELL_FLAG) {
        *attr = T_BOLD;
        return 'F';
    }
    if (c & CELL_QUERY) {
        *attr = T_BOLD;
        return '?';
    }
    return '*';
}

static void draw_board(const Board *b)
{
    int x, y, attr;
    char g;

    for (y = 0; y < b->h; y++) {
        for (x = 0; x < b->w; x++) {
            g = cell_glyph(b, x, y, &attr);
            if (x == b->cx && y == b->cy)
                attr |= T_REVERSE;
            term_put(cell_col(x), cell_row(y), g, attr);
        }
    }
}

/* ---------------------------------------------------------------- panel --- */

static void panel_center(int row, const char *s, int attr)
{
    int inner = PANEL_W - 2;
    int col = PANEL_X + 1 + (inner - (int)strlen(s)) / 2;

    if (col < PANEL_X + 1) col = PANEL_X + 1;
    term_puts(col, row, s, attr);
}

static void panel_rule(int row)
{
    term_put(PANEL_X, row, G_LTEE, T_GRAPH);
    term_fill(PANEL_X + 1, row, PANEL_W - 2, G_HLINE, T_GRAPH);
    term_put(PANEL_X + PANEL_W - 1, row, G_RTEE, T_GRAPH);
}

static const char *const help_key[8] = {
    "ARROWS", "WASD", "SPACE", "M", "N", "B", "R", "Q"
};
static const char *const help_use[8] = {
    "move", "move", "probe", "mark", "new", "boards", "redraw", "quit"
};

static void draw_static(int lvl, const Board *b)
{
    int i;

    term_center(0, "TERMINAL MINESWEEPER", T_BOLD);

    term_box(PANEL_X, PANEL_Y, PANEL_W, PANEL_H, T_NORMAL);
    panel_center(PANEL_Y + 1, levels[lvl].name, T_BOLD);
    panel_rule(PANEL_Y + 2);
    panel_center(PANEL_Y + 3, "MINES", T_NORMAL);
    panel_center(PANEL_Y + 6, "TIME", T_NORMAL);
    panel_rule(PANEL_Y + 8);

    for (i = 0; i < 8; i++) {
        term_puts(PANEL_KEY, PANEL_Y + 9 + i, help_key[i], T_BOLD);
        term_puts(PANEL_USE, PANEL_Y + 9 + i, help_use[i], T_NORMAL);
    }

    term_box(box_col, box_row, 2 * b->w + 1, b->h + 2, T_NORMAL);
}

static void draw_counters(const Board *b, long secs)
{
    term_num(PANEL_NUM, PANEL_Y + 4, (long)mines_remaining(b), 3, '0', T_BOLD);
    term_num(PANEL_NUM, PANEL_Y + 7, secs, 3, '0', T_BOLD);
}

static int count_wrong_flags(const Board *b)
{
    int x, y, n = 0;

    for (y = 0; y < b->h; y++)
        for (x = 0; x < b->w; x++)
            if (mines_cell(b, x, y) & CELL_WRONG)
                n++;
    return n;
}

static int digits_of(long v)
{
    int n = 1;

    while (v >= 10) {
        v /= 10;
        n++;
    }
    return n;
}

static void draw_message(const Board *b, long secs)
{
    static const char *const again = "N  new game     B  boards     Q  quit";

    term_fill(0, ROW_BANNER, TERM_COLS, ' ', T_NORMAL);
    term_fill(0, ROW_PROMPT, TERM_COLS, ' ', T_NORMAL);

    if (b->state == MINES_WON) {
        static const char *const pre = "FIELD CLEARED IN ";
        const char *post = (secs == 1) ? " SECOND" : " SECONDS";
        int nd = digits_of(secs);
        int len = (int)strlen(pre) + nd + (int)strlen(post);
        int col = (TERM_COLS - len) / 2;

        term_puts(col, ROW_BANNER, pre, T_BOLD);
        term_num(col + (int)strlen(pre), ROW_BANNER, secs, nd, ' ', T_BOLD);
        term_puts(col + (int)strlen(pre) + nd, ROW_BANNER, post, T_BOLD);
        term_center(ROW_PROMPT, again, T_NORMAL);
    } else if (b->state == MINES_LOST) {
        /* Name the glyphs.  A losing board is the one screen where symbols the
         * player has not seen before all appear at once, and mistaking a wrong
         * flag for a mine makes the numbers look broken. */
        term_center(ROW_BANNER, "*** BOOM ***", T_BOLD | T_REVERSE);
        term_center(ROW_PROMPT,
                    count_wrong_flags(b)
                        ? "x  mine    /  flag, no mine    N  new    "
                          "B  boards    Q  quit"
                        : "x  mine    N  new game    B  boards    Q  quit",
                    T_NORMAL);
    } else if (b->state == MINES_READY) {
        term_center(ROW_PROMPT,
                    "SPACE uncovers a square - your first one is always safe",
                    T_NORMAL);
    }
}

/* ------------------------------------------------------------ game loop --- */

#define R_REPLAY 0
#define R_MENU   1
#define R_QUIT   2

static int play_one(int lvl)
{
    Board b;
    long t0 = 0;
    long elapsed = 0;
    int recorded = 0;
    long shown = -1;
    int started = 0;
    int dirty_board = 1;
    int dirty_status = 1;

    mines_init(&b, levels[lvl].w, levels[lvl].h, levels[lvl].mines);
    layout(&b);
    term_clear();
    draw_static(lvl, &b);
    term_drain();

    for (;;) {
        int k;

        /* The clock starts on the first probe and stops when the game does,
         * which is how the original behaves. */
        if (started && b.state == MINES_PLAYING) {
            elapsed = plat_clock_secs() - t0;
            if (elapsed < 0) elapsed = 0;      /* clock stepped backwards */
            if (elapsed > 999) elapsed = 999;  /* the counter is three digits */
        }
        if (elapsed != shown) {
            shown = elapsed;
            dirty_status = 1;
        }

        if (dirty_board || dirty_status) {
            if (dirty_board)
                draw_board(&b);
            if (dirty_status) {
                draw_counters(&b, elapsed);
                draw_message(&b, elapsed);
            }
            term_setcursor(cell_col(b.cx), cell_row(b.cy));
            term_refresh();
            dirty_board = 0;
            dirty_status = 0;
        }

        k = term_getkey();
        if (k == KEY_NONE) {
            plat_wait_ms(40);
            continue;
        }

        switch (k) {
        case KEY_UP:
        case 'w': case 'W':
            mines_move(&b, 0, -1);
            dirty_board = 1;
            break;
        case KEY_DOWN:
        case 's': case 'S':
            mines_move(&b, 0, 1);
            dirty_board = 1;
            break;
        case KEY_LEFT:
        case 'a': case 'A':
            mines_move(&b, -1, 0);
            dirty_board = 1;
            break;
        case KEY_RIGHT:
        case 'd': case 'D':
            mines_move(&b, 1, 0);
            dirty_board = 1;
            break;
        case ' ':
            if (b.state == MINES_READY) {
                t0 = plat_clock_secs();
                started = 1;
            }
            if (mines_probe(&b)) {
                dirty_board = 1;
                dirty_status = 1;
            }
            if (b.state == MINES_LOST)
                term_bell();

            /* The game just ended, either way.  Offer the score here rather
             * than in draw_message(), which runs every frame and would ask
             * over and over. */
            if (!recorded &&
                (b.state == MINES_WON || b.state == MINES_LOST)) {
                recorded = 1;
                offer_score(&b, elapsed);
                dirty_board = 1;
                dirty_status = 1;
            }
            break;
        case 'm': case 'M':
            if (mines_mark(&b)) {
                dirty_board = 1;
                dirty_status = 1;
            }
            break;
        case 'n': case 'N':
            return R_REPLAY;
        case 'b': case 'B':
            return R_MENU;
        case 'q': case 'Q':
            return R_QUIT;
        case 'r': case 'R':
            term_invalidate();
            break;
        default:
            break;
        }
    }
}


/* Offer the finished board to the high score table, asking for a name only if
 * it earned one.  Minesweeper has no score of its own -- mines_score() builds
 * one from what was uncovered, whether the board was cleared, and how long it
 * took.  See mines.h. */
static void offer_score(const Board *b, long secs)
{
    long sc = mines_score(b, secs);
    char name[SCORE_NAME_LEN];

    if (!score_would_place(sc))
        return;

    term_fill(0, ROW_BANNER, TERM_COLS, ' ', T_NORMAL);
    term_fill(0, ROW_PROMPT, TERM_COLS, ' ', T_NORMAL);
    term_center(ROW_BANNER, "NEW HIGH SCORE - type your name, then RETURN",
                T_BOLD);
    term_refresh();

    term_prompt((TERM_COLS - (SCORE_NAME_LEN - 1)) / 2, ROW_PROMPT,
                name, SCORE_NAME_LEN - 1);

    score_add(sc, name, mines_level_name(b));
}

static int play(int lvl)
{
    for (;;) {
        int r = play_one(lvl);
        if (r != R_REPLAY)
            return r;
    }
}

int main(void)
{
    if (plat_init() != 0) {
        plat_fatal("minesweeper: cannot get at the terminal.");
        return 1;
    }

    score_init("MINES");
    score_load();
    plat_seed_rng();
    term_begin();

    for (;;) {
        int lvl = splash();

        if (lvl < 0)
            break;
        if (play(lvl) == R_QUIT)
            break;
    }

    term_end();
    plat_shutdown();
    return 0;
}
