/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Joe <joe@n9tax.com> */
/*
 * mines.h - the Minesweeper rules.
 *
 * Pure logic: this module knows nothing about terminals, drawing or timing, and
 * includes no system header.  It holds the board and answers questions about
 * it; main.c decides what any of it looks like.
 *
 * Board storage is a fixed array sized for the largest supported board, so
 * there is no dynamic allocation anywhere in the program.
 */
#ifndef MINES_H
#define MINES_H

#define MINES_MAX_W 30
#define MINES_MAX_H 16

/* Per-cell flags. */
#define CELL_MINE  0x01
#define CELL_OPEN  0x02
#define CELL_FLAG  0x04
#define CELL_QUERY 0x08
#define CELL_BOOM  0x10   /* the mine that was walked on */
#define CELL_WRONG 0x20   /* a flag that turned out not to be a mine */

enum mines_state {
    MINES_READY,      /* board is built but the mines are not placed yet */
    MINES_PLAYING,
    MINES_WON,
    MINES_LOST
};

typedef struct {
    int w, h;
    int mines;
    unsigned char cell[MINES_MAX_H][MINES_MAX_W];
    unsigned char adj[MINES_MAX_H][MINES_MAX_W];   /* neighbouring mine count */
    int flags;                 /* flags placed, so the counter can go negative */
    int opened;                /* revealed cells that are not mines */
    enum mines_state state;
    int cx, cy;                /* the selected square */
} Board;

/* Build an empty board.  w, h and nmines are clamped to something playable.
 * The mines are not placed until the first probe, which is what guarantees the
 * first square is safe -- the original game does the same thing by relocating a
 * mine you happen to click first. */
void mines_init(Board *b, int w, int h, int nmines);

/* Move the selected square.  Stops at the edges rather than wrapping. */
void mines_move(Board *b, int dx, int dy);

/* Uncover the selected square.  On a square that is already open and has a
 * number, this is the original's chord: if exactly that many flags surround it,
 * every other neighbour is uncovered.  A flagged square is ignored, so you
 * cannot blow yourself up on one.
 * Returns 1 if anything changed. */
int mines_probe(Board *b);

/* Cycle the mark on the selected square: none -> flag -> query -> none.
 * Returns 1 if anything changed. */
int mines_mark(Board *b);

/* Mines left to find: the mine count less the flags placed.  Negative when
 * over-flagged, which the original also shows. */
int mines_remaining(const Board *b);

/*
 * The board's score, for the high score table and the scoreboard.
 *
 * Minesweeper has no score of its own -- it has a difficulty, an amount
 * uncovered and a time -- and a leaderboard needs those collapsed into one
 * number.  Times alone will not do: "fastest" is meaningless across three board
 * sizes, and a column sorted ascending cannot share a board with four games
 * sorted descending.
 *
 *     score = opened * REVEAL[level]
 *           + (won ? CLEAR_BONUS[level] : 0)
 *           - elapsed * TIME_RATE[level]        floored at 0
 *
 * `opened` counts squares uncovered, not squares flagged: flagging is free, so
 * paying for it would reward carpet-flagging a board never opened.
 *
 * Chosen so a cleared Expert outranks a cleared Intermediate outranks a cleared
 * Beginner, and so that dawdling costs but thinking does not.  A *losing* game
 * still scores, through the opened term -- a deliberate departure from real
 * Minesweeper, because most people at a show play once, lose, and walk off, and
 * scoring the attempt is what makes them want another go.  The full reasoning
 * and the constants are in VMS_Scoreboard/SCORING.md.
 */
long mines_score(const Board *b, long elapsed);

/* "BEGINNER" / "INTERMEDIATE" / "EXPERT", from the board's dimensions.  Used as
 * the detail string beside the score, so a spectator can see which board it
 * was won on. */
const char *mines_level_name(const Board *b);

/* Convenience for the caller's redraw loop. */
int mines_cell(const Board *b, int x, int y);

#endif /* MINES_H */
