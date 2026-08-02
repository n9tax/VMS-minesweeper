/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Joe <joe@n9tax.com> */
/*
 * test_mines.c - checks on the rules in mines.c.
 *
 * mines.c is the one part of the program that can be tested without a terminal,
 * and it is also the part where being subtly wrong is invisible: a cascade that
 * quietly stops one square short, or a first click that can kill you, both look
 * like bad luck rather than a bug.  So it is tested.
 *
 *   make test
 *
 * This links mines.c against a stand-in plat_rand() and never touches the
 * screen.  It is a development tool and is not in the install kit.
 */
#include "mines.h"
#include "plat.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;
static int checks = 0;

#define CHECK(cond, what)                                                     \
    do {                                                                      \
        checks++;                                                             \
        if (!(cond)) {                                                        \
            printf("FAIL line %d: %s\n", __LINE__, (what));                   \
            failures++;                                                       \
        }                                                                     \
    } while (0)

/* mines.c asks the platform layer for its randomness; this is the only symbol
 * it needs from plat.h, so the test can supply it and link without the rest. */
int plat_rand(int n)
{
    if (n < 2) return 0;
    return rand() / (RAND_MAX / n + 1);
}

/* ---------------------------------------------------------------- helpers -- */

static int count_bit(const Board *b, int bit)
{
    int x, y, n = 0;

    for (y = 0; y < b->h; y++)
        for (x = 0; x < b->w; x++)
            if (b->cell[y][x] & bit)
                n++;
    return n;
}

/* The bookkeeping counters must always agree with the board itself. */
static void check_counters(const Board *b, const char *where)
{
    int x, y, opened = 0, flags = 0;

    for (y = 0; y < b->h; y++) {
        for (x = 0; x < b->w; x++) {
            unsigned char c = b->cell[y][x];
            if ((c & CELL_OPEN) && !(c & CELL_MINE)) opened++;
            if (c & CELL_FLAG) flags++;
        }
    }
    CHECK(opened == b->opened, where);
    CHECK(flags == b->flags, where);
}

static int adj_of(const Board *b, int x, int y)
{
    int dx, dy, n = 0;

    for (dy = -1; dy <= 1; dy++) {
        for (dx = -1; dx <= 1; dx++) {
            int nx = x + dx, ny = y + dy;
            if (dx == 0 && dy == 0) continue;
            if (nx < 0 || nx >= b->w || ny < 0 || ny >= b->h) continue;
            if (b->cell[ny][nx] & CELL_MINE) n++;
        }
    }
    return n;
}

static void goto_cell(Board *b, int x, int y)
{
    b->cx = x;
    b->cy = y;
}

/* -------------------------------------------------------------- the tests -- */

/* The first square you uncover is never a mine.  The original guarantees this by
 * relocating the mine; we do it by laying the mines afterwards. */
static void test_first_probe_is_safe(void)
{
    int seed;

    for (seed = 1; seed <= 300; seed++) {
        Board b;
        int x = seed % 9;
        int y = (seed / 9) % 9;

        srand((unsigned int)seed);
        mines_init(&b, 9, 9, 10);
        goto_cell(&b, x, y);
        mines_probe(&b);

        CHECK(b.state != MINES_LOST, "first probe blew up");
        CHECK(!(b.cell[y][x] & CELL_MINE), "first probe was a mine");
        CHECK((b.cell[y][x] & CELL_OPEN) != 0, "first probe did not open");
    }
}

/* Exactly the requested number of mines, and the neighbour counts match. */
static void test_layout(void)
{
    int seed;

    for (seed = 1; seed <= 60; seed++) {
        Board b;
        int x, y, bad = 0;

        srand((unsigned int)seed);
        mines_init(&b, 30, 16, 99);
        goto_cell(&b, 0, 0);
        mines_probe(&b);

        CHECK(count_bit(&b, CELL_MINE) == 99, "wrong number of mines");

        for (y = 0; y < b.h; y++)
            for (x = 0; x < b.w; x++)
                if ((int)b.adj[y][x] != adj_of(&b, x, y))
                    bad++;
        CHECK(bad == 0, "neighbour counts wrong");
        check_counters(&b, "after first probe");
    }
}

/* Uncover every safe square and the game should declare a win, fill in the
 * flags you never placed, and show nothing left to find. */
static void test_win_by_clearing(void)
{
    int seed;

    for (seed = 1; seed <= 40; seed++) {
        Board b;
        int x, y, guard = 0;

        srand((unsigned int)seed);
        mines_init(&b, 9, 9, 10);
        goto_cell(&b, 4, 4);
        mines_probe(&b);

        for (;;) {
            int found = 0;

            for (y = 0; y < b.h && !found; y++) {
                for (x = 0; x < b.w && !found; x++) {
                    unsigned char c = b.cell[y][x];
                    if (!(c & CELL_OPEN) && !(c & CELL_MINE)) {
                        goto_cell(&b, x, y);
                        mines_probe(&b);
                        found = 1;
                    }
                }
            }
            if (!found) break;
            if (++guard > 81) break;
        }

        CHECK(b.state == MINES_WON, "clearing the board did not win");
        CHECK(mines_remaining(&b) == 0, "counter not zero on a win");
        CHECK(count_bit(&b, CELL_FLAG) == 10, "win did not flag the mines");
        check_counters(&b, "after winning");
    }
}

/* Stepping on a mine loses, marks that one square as the detonation, reveals
 * the mines you had not flagged, and crosses out the flags that were wrong. */
static void test_lose_on_mine(void)
{
    Board b;
    int x, y, mx = -1, my = -1;

    srand(12345u);
    mines_init(&b, 9, 9, 10);
    goto_cell(&b, 0, 0);
    mines_probe(&b);

    /* Put one flag somewhere harmless so there is a wrong flag to find. */
    for (y = 0; y < b.h && mx < 0; y++)
        for (x = 0; x < b.w && mx < 0; x++)
            if (b.cell[y][x] & CELL_MINE) { mx = x; my = y; }
    CHECK(mx >= 0, "no mine on the board");

    for (y = 0; y < b.h; y++) {
        for (x = 0; x < b.w; x++) {
            if (!(b.cell[y][x] & (CELL_MINE | CELL_OPEN))) {
                goto_cell(&b, x, y);
                mines_mark(&b);
                y = b.h;
                break;
            }
        }
    }

    goto_cell(&b, mx, my);
    mines_probe(&b);

    CHECK(b.state == MINES_LOST, "probing a mine did not lose");
    CHECK((b.cell[my][mx] & CELL_BOOM) != 0, "detonated mine not marked");
    CHECK(count_bit(&b, CELL_WRONG) == 1, "wrong flag not crossed out");

    for (y = 0; y < b.h; y++) {
        for (x = 0; x < b.w; x++) {
            unsigned char c = b.cell[y][x];
            if ((c & CELL_MINE) && !(c & CELL_FLAG))
                CHECK((c & CELL_OPEN) != 0, "unflagged mine stayed hidden");
        }
    }
}

/*
 * A revealed losing board must add up: the numbers on it have to account for
 * exactly the mines shown, and nothing else may look like a mine.  This is the
 * check a player does by eye when a corner of the board looks wrong, so it is
 * worth doing here on a few hundred boards.
 */
static void test_lost_board_adds_up(void)
{
    int seed;
    int boards = 0;

    for (seed = 1; seed <= 200; seed++) {
        Board b;
        int x, y;

        srand((unsigned int)seed);
        mines_init(&b, 9, 9, 10);
        goto_cell(&b, 4, 4);
        mines_probe(&b);
        if (b.state != MINES_PLAYING) continue;

        /* Flag a few squares blind, so some of them are wrong, then walk onto
         * a mine. */
        for (y = 0; y < b.h; y += 3) {
            for (x = 0; x < b.w; x += 3) {
                if (b.cell[y][x] & CELL_OPEN) continue;
                goto_cell(&b, x, y);
                mines_mark(&b);
            }
        }
        for (y = 0; y < b.h && b.state == MINES_PLAYING; y++)
            for (x = 0; x < b.w && b.state == MINES_PLAYING; x++)
                if ((b.cell[y][x] & CELL_MINE) && !(b.cell[y][x] & CELL_FLAG)) {
                    goto_cell(&b, x, y);
                    mines_probe(&b);
                }
        if (b.state != MINES_LOST) continue;

        CHECK(count_bit(&b, CELL_MINE) == 10, "lost board has the wrong mine count");

        for (y = 0; y < b.h; y++) {
            for (x = 0; x < b.w; x++) {
                unsigned char c = b.cell[y][x];

                /* A "wrong flag" marker on an actual mine would draw a square
                 * that is a mine as though it were not one. */
                CHECK(!((c & CELL_WRONG) && (c & CELL_MINE)),
                      "a mine was marked as a wrong flag");
                /* And every number still has to match its surroundings. */
                if ((c & CELL_OPEN) && !(c & CELL_MINE))
                    CHECK((int)b.adj[y][x] == adj_of(&b, x, y),
                          "a revealed number does not match its neighbours");
            }
        }
        boards++;
    }
    CHECK(boards >= 20, "did not find enough lost boards to check");
}

/* A flag protects the square underneath it: you cannot probe through one. */
static void test_flag_blocks_probe(void)
{
    Board b;
    int x, y, mx = -1, my = -1;

    srand(999u);
    mines_init(&b, 9, 9, 10);
    goto_cell(&b, 4, 4);
    mines_probe(&b);

    for (y = 0; y < b.h && mx < 0; y++)
        for (x = 0; x < b.w && mx < 0; x++)
            if ((b.cell[y][x] & CELL_MINE) && !(b.cell[y][x] & CELL_OPEN)) {
                mx = x; my = y;
            }
    CHECK(mx >= 0, "no covered mine to flag");

    goto_cell(&b, mx, my);
    mines_mark(&b);
    CHECK((b.cell[my][mx] & CELL_FLAG) != 0, "mark did not flag");

    mines_probe(&b);
    CHECK(b.state == MINES_PLAYING, "probed straight through a flag");
}

/* Marking cycles flag -> question mark -> clear, and the counter follows the
 * flags only.  Over-flagging is allowed to drive it negative. */
static void test_mark_cycle_and_counter(void)
{
    Board b;
    int i, placed = 0;

    srand(7u);
    mines_init(&b, 9, 9, 10);

    goto_cell(&b, 0, 0);
    CHECK(mines_remaining(&b) == 10, "counter did not start at the mine count");

    mines_mark(&b);
    CHECK((b.cell[0][0] & CELL_FLAG) != 0, "first mark is not a flag");
    CHECK(mines_remaining(&b) == 9, "flag did not decrement the counter");

    mines_mark(&b);
    CHECK((b.cell[0][0] & CELL_QUERY) != 0, "second mark is not a question");
    CHECK((b.cell[0][0] & CELL_FLAG) == 0, "question kept the flag");
    CHECK(mines_remaining(&b) == 10, "question did not restore the counter");

    mines_mark(&b);
    CHECK((b.cell[0][0] & (CELL_FLAG | CELL_QUERY)) == 0, "third mark not clear");
    CHECK(mines_remaining(&b) == 10, "clearing changed the counter");

    /* Eleven flags on a ten-mine board: the counter goes to -1. */
    for (i = 0; i < 11; i++) {
        goto_cell(&b, i % 9, i / 9);
        mines_mark(&b);
        placed++;
    }
    CHECK(placed == 11, "loop did not run");
    CHECK(mines_remaining(&b) == -1, "counter did not go negative");
    check_counters(&b, "after over-flagging");
}

/*
 * Chording: probing an uncovered number that already has that many flags around
 * it uncovers its other neighbours.  Getting the flags wrong is a real way to
 * lose, and the original does not protect you from it either.
 */
static void test_chord(void)
{
    int seed;
    int chords_tried = 0;
    int wrong_chords_tried = 0;

    for (seed = 1; seed <= 400 && (chords_tried < 5 || wrong_chords_tried < 3);
         seed++) {
        Board b;
        int x, y;

        srand((unsigned int)seed);
        mines_init(&b, 16, 16, 40);
        goto_cell(&b, 8, 8);
        mines_probe(&b);
        if (b.state != MINES_PLAYING) continue;

        /* Find an open number with at least one covered neighbour. */
        for (y = 1; y < b.h - 1; y++) {
            for (x = 1; x < b.w - 1; x++) {
                int dx, dy, covered = 0, mines_near = 0;

                if (!(b.cell[y][x] & CELL_OPEN)) continue;
                if (b.adj[y][x] == 0) continue;

                for (dy = -1; dy <= 1; dy++)
                    for (dx = -1; dx <= 1; dx++) {
                        if (dx == 0 && dy == 0) continue;
                        if (!(b.cell[y + dy][x + dx] & CELL_OPEN)) covered++;
                        if (b.cell[y + dy][x + dx] & CELL_MINE) mines_near++;
                    }
                if (covered == 0) continue;

                if (chords_tried < 5) {
                    /* Flag the real mines around it, then chord: safe, and it
                     * must uncover something. */
                    int before;

                    for (dy = -1; dy <= 1; dy++)
                        for (dx = -1; dx <= 1; dx++) {
                            if (dx == 0 && dy == 0) continue;
                            if ((b.cell[y + dy][x + dx] & CELL_MINE) &&
                                !(b.cell[y + dy][x + dx] & CELL_FLAG)) {
                                goto_cell(&b, x + dx, y + dy);
                                mines_mark(&b);
                            }
                        }
                    before = b.opened;
                    goto_cell(&b, x, y);
                    mines_probe(&b);
                    CHECK(b.state != MINES_LOST, "a correct chord blew up");
                    CHECK(b.opened > before, "a correct chord opened nothing");
                    check_counters(&b, "after a correct chord");
                    chords_tried++;
                } else if (mines_near > 0) {
                    /* Flag the right *number* of squares but the wrong ones. */
                    int flagged = 0;

                    for (dy = -1; dy <= 1 && flagged < (int)b.adj[y][x]; dy++)
                        for (dx = -1; dx <= 1 && flagged < (int)b.adj[y][x];
                             dx++) {
                            if (dx == 0 && dy == 0) continue;
                            if (b.cell[y + dy][x + dx] & (CELL_OPEN | CELL_FLAG))
                                continue;
                            if (b.cell[y + dy][x + dx] & CELL_MINE) continue;
                            goto_cell(&b, x + dx, y + dy);
                            mines_mark(&b);
                            flagged++;
                        }
                    if (flagged != (int)b.adj[y][x]) continue;

                    goto_cell(&b, x, y);
                    mines_probe(&b);
                    CHECK(b.state == MINES_LOST, "a wrong chord was survivable");
                    wrong_chords_tried++;
                }
                y = b.h;                     /* one chord per board */
                break;
            }
        }
    }

    CHECK(chords_tried >= 5, "did not find enough chords to test");
    CHECK(wrong_chords_tried >= 3, "did not find enough wrong chords to test");
}

/* A cascade must not uncover a flagged square. */
static void test_cascade_stops_at_flags(void)
{
    int seed;
    int tested = 0;

    for (seed = 1; seed <= 400 && tested < 10; seed++) {
        Board b;
        int x, y, fx = -1, fy = -1;

        srand((unsigned int)seed);
        mines_init(&b, 16, 16, 40);

        /* Lay the mines with one probe in a corner, then start again from the
         * same layout is not possible, so instead flag a safe covered square
         * and cascade into it from elsewhere. */
        goto_cell(&b, 0, 0);
        mines_probe(&b);
        if (b.state != MINES_PLAYING) continue;

        for (y = 0; y < b.h && fx < 0; y++)
            for (x = 0; x < b.w && fx < 0; x++)
                if (!(b.cell[y][x] & (CELL_OPEN | CELL_MINE)) && b.adj[y][x] == 0) {
                    fx = x; fy = y;
                }
        if (fx < 0) continue;

        goto_cell(&b, fx, fy);
        mines_mark(&b);

        /* Uncover everything reachable; the flagged square must survive. */
        for (y = 0; y < b.h; y++) {
            for (x = 0; x < b.w; x++) {
                if (b.cell[y][x] & (CELL_OPEN | CELL_MINE | CELL_FLAG)) continue;
                goto_cell(&b, x, y);
                mines_probe(&b);
                if (b.state == MINES_LOST) break;
            }
            if (b.state == MINES_LOST) break;
        }

        CHECK(!(b.cell[fy][fx] & CELL_OPEN), "cascade opened a flagged square");
        tested++;
    }
    CHECK(tested >= 10, "did not find enough boards to test cascades");
}

/* The cursor stops at the edges rather than wrapping round. */
static void test_cursor_clamps(void)
{
    Board b;
    int i;

    mines_init(&b, 9, 9, 10);
    for (i = 0; i < 20; i++) mines_move(&b, -1, -1);
    CHECK(b.cx == 0 && b.cy == 0, "cursor did not stop at the top left");
    for (i = 0; i < 40; i++) mines_move(&b, 1, 1);
    CHECK(b.cx == 8 && b.cy == 8, "cursor did not stop at the bottom right");
}

/* An absurd request must be clamped to something playable, not overflow the
 * fixed arrays. */
static void test_init_clamps(void)
{
    Board b;

    mines_init(&b, 999, 999, 999999);
    CHECK(b.w == MINES_MAX_W, "width not clamped");
    CHECK(b.h == MINES_MAX_H, "height not clamped");
    CHECK(b.mines == MINES_MAX_W * MINES_MAX_H - 1, "mine count not clamped");

    mines_init(&b, -5, -5, -5);
    CHECK(b.w >= 2 && b.h >= 2 && b.mines >= 1, "negative sizes not clamped");
}


/* The scoring formula, against the worked examples in
 * VMS_Scoreboard/SCORING.md.  If those numbers and these ever disagree, one of
 * the two is wrong and it matters: this is the only game whose score is
 * invented rather than kept by the game itself. */
static void test_score(void)
{
    Board b;

    /* Beginner, cleared, 40s: 71*10 + 500 - 40*4 = 1050 */
    mines_init(&b, 9, 9, 10);
    b.opened = 71;
    b.state = MINES_WON;
    CHECK(mines_score(&b, 40) == 1050, "beginner cleared in 40s scores 1050");
    CHECK(strcmp(mines_level_name(&b), "BEGINNER") == 0, "and is BEGINNER");

    /* Intermediate, cleared, 120s: 216*10 + 1500 - 120*6 = 2940 */
    mines_init(&b, 16, 16, 40);
    b.opened = 216;
    b.state = MINES_WON;
    CHECK(mines_score(&b, 120) == 2940, "intermediate cleared in 120s scores 2940");
    CHECK(strcmp(mines_level_name(&b), "INTERMEDIATE") == 0, "and is INTERMEDIATE");

    /* Expert, cleared, 300s: 381*10 + 4000 - 300*8 = 5410 */
    mines_init(&b, 30, 16, 99);
    b.opened = 381;
    b.state = MINES_WON;
    CHECK(mines_score(&b, 300) == 5410, "expert cleared in 300s scores 5410");
    CHECK(strcmp(mines_level_name(&b), "EXPERT") == 0, "and is EXPERT");

    /* Harder boards must outrank easier ones, or one shared table is wrong. */
    {
        long beg, inter, exp;
        mines_init(&b, 9, 9, 10);   b.opened = 71;  b.state = MINES_WON;
        beg = mines_score(&b, 40);
        mines_init(&b, 16, 16, 40); b.opened = 216; b.state = MINES_WON;
        inter = mines_score(&b, 120);
        mines_init(&b, 30, 16, 99); b.opened = 381; b.state = MINES_WON;
        exp = mines_score(&b, 300);
        CHECK(exp > inter && inter > beg,
              "a cleared harder board always outranks a cleared easier one");
    }

    /* A lost game still scores, through the opened term -- deliberately. */
    mines_init(&b, 30, 16, 99);
    b.opened = 100;
    b.state = MINES_LOST;
    CHECK(mines_score(&b, 60) == 520, "a lost expert game still scores");

    /* But a hopeless one is worth nothing rather than a negative number. */
    mines_init(&b, 9, 9, 10);
    b.opened = 0;
    b.state = MINES_LOST;
    CHECK(mines_score(&b, 900) == 0, "an endless game floors at zero");

    /* And dawdling really does cost: a slow expert falls below a clean
     * beginner, which is the whole point of the time term. */
    {
        long slow, quick;
        mines_init(&b, 30, 16, 99); b.opened = 381; b.state = MINES_WON;
        slow = mines_score(&b, 900);
        mines_init(&b, 9, 9, 10);   b.opened = 71;  b.state = MINES_WON;
        quick = mines_score(&b, 40);
        CHECK(slow < quick, "a 15-minute expert scores below a brisk beginner");
    }
}

int main(void)
{
    test_first_probe_is_safe();
    test_layout();
    test_win_by_clearing();
    test_lose_on_mine();
    test_lost_board_adds_up();
    test_flag_blocks_probe();
    test_mark_cycle_and_counter();
    test_chord();
    test_cascade_stops_at_flags();
    test_cursor_clamps();
    test_init_clamps();

    test_score();

    printf("%d checks, %d failure%s\n", checks, failures,
           failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
