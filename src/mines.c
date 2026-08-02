/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Joe <joe@n9tax.com> */
/*
 * mines.c - the Minesweeper rules.  See mines.h.
 *
 * The behaviour follows the original game rather than any convenient
 * simplification of it:
 *   - the mines are laid after the first probe, so the first square you pick is
 *     never a mine (the original relocates the offending mine instead; the
 *     result is the same);
 *   - uncovering a square with no neighbouring mines cascades, and the cascade
 *     stops at flags;
 *   - probing an already-uncovered number is a chord -- if it is surrounded by
 *     exactly that many flags, its other neighbours are uncovered, mines
 *     included, which is a real way to lose;
 *   - marking cycles flag -> question mark -> clear;
 *   - the mine counter is allowed to go negative;
 *   - losing reveals the unflagged mines and crosses out the wrong flags;
 *     winning fills in the flags you had not bothered to place.
 */
#include "mines.h"
#include "plat.h"

#include <string.h>

#define CELLS (MINES_MAX_W * MINES_MAX_H)

/* --------------------------------------------------------------- helpers --- */

static int in_bounds(const Board *b, int x, int y)
{
    return x >= 0 && x < b->w && y >= 0 && y < b->h;
}

static void place_mines(Board *b, int ex, int ey)
{
    /* static rather than automatic: a 480-entry array is more stack than a VAX
     * program should be casual about. */
    static short pool[CELLS];
    int n = 0;
    int i, x, y;

    for (y = 0; y < b->h; y++)
        for (x = 0; x < b->w; x++)
            if (x != ex || y != ey)
                pool[n++] = (short)(y * MINES_MAX_W + x);

    /* Partial Fisher-Yates: pick one at random, swap the tail down over it. */
    for (i = 0; i < b->mines && n > 0; i++) {
        int pick = plat_rand(n);
        int cellno = (int)pool[pick];
        pool[pick] = pool[--n];
        b->cell[cellno / MINES_MAX_W][cellno % MINES_MAX_W] |= CELL_MINE;
    }
}

static void compute_adj(Board *b)
{
    int x, y, dx, dy, n;

    for (y = 0; y < b->h; y++) {
        for (x = 0; x < b->w; x++) {
            n = 0;
            for (dy = -1; dy <= 1; dy++) {
                for (dx = -1; dx <= 1; dx++) {
                    if (dx == 0 && dy == 0) continue;
                    if (!in_bounds(b, x + dx, y + dy)) continue;
                    if (b->cell[y + dy][x + dx] & CELL_MINE) n++;
                }
            }
            b->adj[y][x] = (unsigned char)n;
        }
    }
}

static void mark_open(Board *b, int x, int y)
{
    b->cell[y][x] &= (unsigned char)~CELL_QUERY;
    b->cell[y][x] |= CELL_OPEN;
    if (!(b->cell[y][x] & CELL_MINE))
        b->opened++;
}

/*
 * Uncover (x0,y0) and, if it has no neighbouring mines, everything that
 * cascades from it.
 *
 * The stack holds cells that are already marked open and whose neighbours still
 * need looking at.  Marking on push rather than on pop is what bounds the stack
 * at one entry per cell -- mark on pop and a cell can be pushed once per
 * neighbour, needing eight times the space.
 */
static void flood(Board *b, int x0, int y0)
{
    static short sx[CELLS];
    static short sy[CELLS];
    int sp = 0;

    if (!in_bounds(b, x0, y0)) return;
    if (b->cell[y0][x0] & (CELL_OPEN | CELL_FLAG)) return;

    mark_open(b, x0, y0);
    sx[sp] = (short)x0;
    sy[sp] = (short)y0;
    sp++;

    while (sp > 0) {
        int x, y, dx, dy;

        sp--;
        x = (int)sx[sp];
        y = (int)sy[sp];

        if (b->adj[y][x] != 0)
            continue;                     /* a number does not cascade */

        for (dy = -1; dy <= 1; dy++) {
            for (dx = -1; dx <= 1; dx++) {
                int nx = x + dx;
                int ny = y + dy;

                if (dx == 0 && dy == 0) continue;
                if (!in_bounds(b, nx, ny)) continue;
                if (b->cell[ny][nx] & (CELL_OPEN | CELL_FLAG)) continue;

                mark_open(b, nx, ny);
                if (sp < CELLS) {
                    sx[sp] = (short)nx;
                    sy[sp] = (short)ny;
                    sp++;
                }
            }
        }
    }
}

static void lose(Board *b, int bx, int by)
{
    int x, y;

    b->state = MINES_LOST;
    b->cell[by][bx] |= CELL_BOOM | CELL_OPEN;

    for (y = 0; y < b->h; y++) {
        for (x = 0; x < b->w; x++) {
            unsigned char c = b->cell[y][x];

            if ((c & CELL_MINE) && !(c & CELL_FLAG))
                b->cell[y][x] |= CELL_OPEN;      /* show what you missed */
            else if (!(c & CELL_MINE) && (c & CELL_FLAG))
                b->cell[y][x] |= CELL_WRONG;     /* and what you got wrong */
        }
    }
}

static void check_win(Board *b)
{
    int x, y;

    if (b->opened < b->w * b->h - b->mines)
        return;

    b->state = MINES_WON;

    for (y = 0; y < b->h; y++) {
        for (x = 0; x < b->w; x++) {
            if ((b->cell[y][x] & CELL_MINE) && !(b->cell[y][x] & CELL_FLAG)) {
                b->cell[y][x] &= (unsigned char)~CELL_QUERY;
                b->cell[y][x] |= CELL_FLAG;
                b->flags++;
            }
        }
    }
}

static int neighbour_flags(const Board *b, int x, int y)
{
    int dx, dy, n = 0;

    for (dy = -1; dy <= 1; dy++) {
        for (dx = -1; dx <= 1; dx++) {
            if (dx == 0 && dy == 0) continue;
            if (!in_bounds(b, x + dx, y + dy)) continue;
            if (b->cell[y + dy][x + dx] & CELL_FLAG) n++;
        }
    }
    return n;
}

static int chord(Board *b, int x, int y)
{
    int dx, dy, changed = 0;

    if (b->adj[y][x] == 0)
        return 0;
    if (neighbour_flags(b, x, y) != (int)b->adj[y][x])
        return 0;

    for (dy = -1; dy <= 1; dy++) {
        for (dx = -1; dx <= 1; dx++) {
            int nx = x + dx;
            int ny = y + dy;

            if (dx == 0 && dy == 0) continue;
            if (!in_bounds(b, nx, ny)) continue;
            if (b->cell[ny][nx] & (CELL_OPEN | CELL_FLAG)) continue;

            if (b->cell[ny][nx] & CELL_MINE) {
                /* Your flags were in the wrong place.  This is a legitimate
                 * way to lose and the original does not protect you from it. */
                lose(b, nx, ny);
                return 1;
            }
            flood(b, nx, ny);
            changed = 1;
        }
    }

    if (changed)
        check_win(b);
    return changed;
}

/* ------------------------------------------------------------ public API --- */

void mines_init(Board *b, int w, int h, int nmines)
{
    if (w < 2) w = 2;
    if (w > MINES_MAX_W) w = MINES_MAX_W;
    if (h < 2) h = 2;
    if (h > MINES_MAX_H) h = MINES_MAX_H;
    if (nmines < 1) nmines = 1;
    if (nmines > w * h - 1) nmines = w * h - 1;

    memset(b, 0, sizeof(*b));
    b->w = w;
    b->h = h;
    b->mines = nmines;
    b->state = MINES_READY;
    b->cx = w / 2;
    b->cy = h / 2;
}

void mines_move(Board *b, int dx, int dy)
{
    int x = b->cx + dx;
    int y = b->cy + dy;

    if (x < 0) x = 0;
    if (x >= b->w) x = b->w - 1;
    if (y < 0) y = 0;
    if (y >= b->h) y = b->h - 1;

    b->cx = x;
    b->cy = y;
}

int mines_probe(Board *b)
{
    int x = b->cx;
    int y = b->cy;
    unsigned char c;

    if (b->state == MINES_WON || b->state == MINES_LOST)
        return 0;

    if (b->state == MINES_READY) {
        place_mines(b, x, y);
        compute_adj(b);
        b->state = MINES_PLAYING;
    }

    c = b->cell[y][x];

    if (c & CELL_FLAG)
        return 0;                        /* a flag protects the square */
    if (c & CELL_OPEN)
        return chord(b, x, y);
    if (c & CELL_MINE) {
        lose(b, x, y);
        return 1;
    }

    flood(b, x, y);
    check_win(b);
    return 1;
}

int mines_mark(Board *b)
{
    unsigned char *c;

    if (b->state == MINES_WON || b->state == MINES_LOST)
        return 0;

    c = &b->cell[b->cy][b->cx];
    if (*c & CELL_OPEN)
        return 0;

    if (*c & CELL_FLAG) {
        *c &= (unsigned char)~CELL_FLAG;
        *c |= CELL_QUERY;
        b->flags--;
    } else if (*c & CELL_QUERY) {
        *c &= (unsigned char)~CELL_QUERY;
    } else {
        *c |= CELL_FLAG;
        b->flags++;
    }
    return 1;
}

int mines_remaining(const Board *b)
{
    return b->mines - b->flags;
}

int mines_cell(const Board *b, int x, int y)
{
    if (!in_bounds(b, x, y))
        return 0;
    return (int)b->cell[y][x];
}

/* ----------------------------------------------------------------- score --- */

/* Which of the three classic boards this is, by size.  Anything unrecognised
 * is treated as Beginner rather than refused: a board that is not one of the
 * three cannot be compared with them anyway, and scoring it low is a kinder
 * failure than scoring it zero. */
static int level_index(const Board *b)
{
    if (b->w >= 30 || b->mines >= 99) return 2;      /* Expert       */
    if (b->w >= 16 || b->mines >= 40) return 1;      /* Intermediate */
    return 0;                                        /* Beginner     */
}

static const char *level_names[3] = {
    "BEGINNER", "INTERMEDIATE", "EXPERT"
};

/* See mines.h and VMS_Scoreboard/SCORING.md for where these come from. */
static const long reveal_pts[3]  = {   10,   10,   10 };
static const long clear_bonus[3] = {  500, 1500, 4000 };
static const long time_rate[3]   = {    4,    6,    8 };

const char *mines_level_name(const Board *b)
{
    return level_names[level_index(b)];
}

long mines_score(const Board *b, long elapsed)
{
    int lv = level_index(b);
    long s;

    if (elapsed < 0) elapsed = 0;

    s = (long)b->opened * reveal_pts[lv];
    if (b->state == MINES_WON)
        s += clear_bonus[lv];
    s -= elapsed * time_rate[lv];

    /* A game long enough to go negative is worth nothing, not a debt. */
    return (s > 0) ? s : 0;
}
