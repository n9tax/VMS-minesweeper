/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Joe <joe@n9tax.com> */
/*
 * term.h - VT100 output and input, on top of an 80x24 differential screen.
 *
 * The game paints into an off-screen 80x24 buffer of characters plus
 * attributes.  term_refresh() then compares that buffer with what is currently
 * on the terminal and emits only the cursor moves, attribute changes and
 * characters needed to make the two agree.  On a real serial terminal at 9600
 * baud, repainting 80x24 every frame is far too slow; the differential update
 * is what makes the game playable, and it means the caller can be lazy and
 * simply repaint whatever region it likes.
 *
 * Everything reaches the terminal in one plat_write() per refresh.  Nothing in
 * this layer uses stdio -- see plat_vms.c for why that matters.
 *
 * Coordinates are 0-based, column first, and are clipped: writing off-screen is
 * silently ignored rather than a bug waiting to happen.
 */
#ifndef TERM_H
#define TERM_H

#define TERM_COLS 80
#define TERM_ROWS 24

/* Attribute bits.  T_GRAPH selects the DEC Special Graphics character set for
 * that cell, which is where the box-drawing glyphs live. */
#define T_NORMAL  0x00
#define T_BOLD    0x01
#define T_REVERSE 0x02
#define T_GRAPH   0x04

/* Box-drawing glyphs.  These are the ASCII letters the DEC Special Graphics
 * set maps to line-drawing shapes; draw them with T_GRAPH set. */
#define G_HLINE  'q'
#define G_VLINE  'x'
#define G_ULEFT  'l'
#define G_URIGHT 'k'
#define G_LLEFT  'm'
#define G_LRIGHT 'j'
#define G_LTEE   't'
#define G_RTEE   'u'
#define G_TTEE   'w'
#define G_BTEE   'v'

/* term_getkey() returns either an ordinary character, or one of these.  The
 * values are above 255 so they cannot collide with a byte. */
#define KEY_NONE   (-1)
#define KEY_UP     0x101
#define KEY_DOWN   0x102
#define KEY_RIGHT  0x103
#define KEY_LEFT   0x104
#define KEY_ENTER  0x105
#define KEY_INSERT 0x106
#define KEY_DELETE 0x107

/* Take over the screen: clear it, hide the hardware cursor, reset attributes.
 * Call once after plat_init(). */
void term_begin(void);

/* Put the screen back: attributes off, ASCII character set, cursor visible,
 * parked on the last line. */
void term_end(void);

/* Clear the off-screen buffer to blanks.  Does not touch the terminal until
 * the next term_refresh(). */
void term_clear(void);

/* Paint one cell / a string / a run of one character. */
void term_put(int col, int row, char ch, int attr);
void term_puts(int col, int row, const char *s, int attr);
void term_fill(int col, int row, int len, char ch, int attr);

/* Paint a string centred on the given row. */
void term_center(int row, const char *s, int attr);

/* Paint a box of line-drawing characters with its top-left corner at
 * (col,row).  w and h count the border, so the interior is w-2 by h-2. */
void term_box(int col, int row, int w, int h, int attr);

/* Paint a right-aligned unsigned number in a field of the given width, padded
 * with pad ('0' for the LED-style counters, ' ' otherwise).  Values too large
 * for the field are clamped to all-nines, which is what the original game's
 * three-digit counters do.  Hand-rolled rather than sprintf so that printf
 * stays out of the image. */
void term_num(int col, int row, long v, int width, char pad, int attr);

/* Park the hardware cursor here at the end of the next refresh.  The selected
 * square is drawn in reverse video, but on a terminal that ignores the
 * hide-cursor sequence this puts the blinking cursor in the right place too. */
void term_setcursor(int col, int row);

/* Send everything that changed since the last call. */
void term_refresh(void);

/* Forget what is on the terminal, so the next refresh repaints all of it.
 * This is the 'R' key: it recovers from line noise. */
void term_invalidate(void);

/* Ring the bell (sent on the next refresh). */
void term_bell(void);

/* Next complete keystroke, or KEY_NONE if none is waiting.  Never blocks.
 *
 * Game code must call this and not plat_getkey(): an arrow key is a multi-byte
 * escape sequence, and on VMS it arrives *without* its leading ESC because the
 * terminal driver eats it.  This decodes every form that turns up in practice
 * -- see VMS_dev_notes/TERMINAL_KEYS.md. */
int  term_getkey(void);

/* Throw away any keystrokes already typed ahead, so a burst of input does not
 * carry over into the next screen. */
void term_drain(void);

/*
 * Read a line of text at (col,row), echoing it into a reverse-video field
 * `width` columns wide.  Returns how many characters were entered.
 *
 * Blocks until the player presses Return, refreshing as they type -- it is a
 * modal prompt, so it owns the screen while it runs.  Backspace and DEL both
 * rub out.  Printable ASCII only: anything else, including the arrow keys, is
 * ignored rather than being stuffed into the buffer as an escape sequence.
 *
 * Return is used to confirm, which is the one job VMS_dev_notes/TERMINAL_KEYS.md
 * says it is safe for -- it is a poor key for a time-critical game action, but
 * this is neither timed nor a game action.
 *
 * buf must have room for width+1 bytes.
 */
int term_prompt(int col, int row, char *buf, int width);

#endif /* TERM_H */
