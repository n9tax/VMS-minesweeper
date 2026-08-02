/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Joe <joe@n9tax.com> */
/*
 * term.c - the 80x24 differential screen, and the keyboard decoder.
 *
 * See term.h for the interface.  Two things in here are worth knowing about
 * before changing anything:
 *
 * 1. Output is accumulated in one buffer and handed to plat_write() at the end
 *    of a refresh.  Nothing here uses stdio, and every line ending is "\r\n" --
 *    a bare "\n" moves down without returning to column one under VMS
 *    IO$M_NOFORMAT, which puts each row further right than the last.
 *
 * 2. The keyboard decoder accepts far more forms of the arrow keys than the
 *    documentation would suggest it needs.  That is not defensive padding; the
 *    VMS terminal driver swallows the leading ESC of an escape sequence (it
 *    comes back as a read terminator, so a one-byte poll never sees it) and an
 *    arrow key arrives as a bare "[A".  Read
 *    VMS_dev_notes/TERMINAL_KEYS.md before touching it.
 */
#include "term.h"
#include "plat.h"

#include <string.h>

/* ---------------------------------------------------------------- screen --- */

/* What we want on the screen, and what we believe is on it. */
static char          scr_ch[TERM_ROWS][TERM_COLS];
static unsigned char scr_at[TERM_ROWS][TERM_COLS];
static char          cur_ch[TERM_ROWS][TERM_COLS];
static unsigned char cur_at[TERM_ROWS][TERM_COLS];

/* Where the terminal's cursor is and what attributes are in force, as far as we
 * know.  -1 means "no idea, emit an absolute move". */
static int term_col = -1;
static int term_row = -1;
static int term_attr = T_NORMAL;

/* Where the hardware cursor should be parked after a refresh, and where we last
 * left it. */
static int cursor_col = 0;
static int cursor_row = 0;
static int parked_col = -1;
static int parked_row = -1;

static int clear_pending = 0;
static int bell_pending = 0;

/* ---------------------------------------------------------------- output --- */

#define OUTBUF 2048

static char outbuf[OUTBUF];
static int  outlen = 0;

static void out_flush(void)
{
    if (outlen > 0) {
        plat_write(outbuf, outlen);
        outlen = 0;
    }
}

static void out_ch(char c)
{
    if (outlen >= OUTBUF) out_flush();
    outbuf[outlen++] = c;
}

static void out_str(const char *s)
{
    while (*s) out_ch(*s++);
}

/* Small non-negative decimal, for the escape sequence parameters. */
static void out_dec(int v)
{
    char tmp[8];
    int n = 0;

    if (v <= 0) { out_ch('0'); return; }
    while (v > 0 && n < 8) {
        tmp[n++] = (char)('0' + v % 10);
        v /= 10;
    }
    while (n > 0) out_ch(tmp[--n]);
}

static void out_move(int col, int row)
{
    out_str("\033[");
    out_dec(row + 1);
    out_ch(';');
    out_dec(col + 1);
    out_ch('H');
}

static void apply_attr(int attr)
{
    /* SGR and the character set are separate pieces of state; changing one
     * should not reset the other. */
    if ((attr & (T_BOLD | T_REVERSE)) != (term_attr & (T_BOLD | T_REVERSE))) {
        out_str("\033[0");
        if (attr & T_BOLD)    out_str(";1");
        if (attr & T_REVERSE) out_str(";7");
        out_ch('m');
    }
    if ((attr & T_GRAPH) != (term_attr & T_GRAPH))
        out_str((attr & T_GRAPH) ? "\033(0" : "\033(B");
    term_attr = attr;
}

/* Record that the physical screen is now blank. */
static void believe_blank(void)
{
    memset(cur_ch, ' ', sizeof(cur_ch));
    memset(cur_at, T_NORMAL, sizeof(cur_at));
}

/* ------------------------------------------------------------ public API --- */

void term_begin(void)
{
    outlen = 0;
    term_attr = T_NORMAL;
    term_col = term_row = -1;
    parked_col = parked_row = -1;
    cursor_col = cursor_row = 0;
    clear_pending = 0;
    bell_pending = 0;

    term_clear();
    believe_blank();

    /* Attributes off, US-ASCII character set, cursor hidden, screen cleared.
     * A terminal that does not know DECTCEM ignores the hide; that is why the
     * selected square is also drawn in reverse video. */
    out_str("\033[0m\033(B\033[?25l\033[2J\033[H");
    term_col = term_row = 0;
    out_flush();
}

void term_end(void)
{
    /* Unconditional, not via apply_attr(): this is the last thing the program
     * does and it should not depend on our idea of the terminal's state being
     * accurate. */
    out_str("\033[0m\033(B\033[?25h");
    term_attr = T_NORMAL;
    out_move(0, TERM_ROWS - 1);
    out_str("\r\n");
    out_flush();
}

void term_clear(void)
{
    memset(scr_ch, ' ', sizeof(scr_ch));
    memset(scr_at, T_NORMAL, sizeof(scr_at));
}

void term_put(int col, int row, char ch, int attr)
{
    if (col < 0 || col >= TERM_COLS || row < 0 || row >= TERM_ROWS) return;
    scr_ch[row][col] = ch;
    scr_at[row][col] = (unsigned char)attr;
}

void term_puts(int col, int row, const char *s, int attr)
{
    while (*s) {
        term_put(col, row, *s, attr);
        s++;
        col++;
        if (col >= TERM_COLS) return;
    }
}

void term_fill(int col, int row, int len, char ch, int attr)
{
    int i;
    for (i = 0; i < len; i++)
        term_put(col + i, row, ch, attr);
}

void term_center(int row, const char *s, int attr)
{
    int col = (TERM_COLS - (int)strlen(s)) / 2;
    if (col < 0) col = 0;
    term_puts(col, row, s, attr);
}

void term_box(int col, int row, int w, int h, int attr)
{
    int i;
    int a = attr | T_GRAPH;

    if (w < 2 || h < 2) return;

    term_put(col,         row,         G_ULEFT,  a);
    term_put(col + w - 1, row,         G_URIGHT, a);
    term_put(col,         row + h - 1, G_LLEFT,  a);
    term_put(col + w - 1, row + h - 1, G_LRIGHT, a);

    term_fill(col + 1, row,         w - 2, G_HLINE, a);
    term_fill(col + 1, row + h - 1, w - 2, G_HLINE, a);

    for (i = 1; i < h - 1; i++) {
        term_put(col,         row + i, G_VLINE, a);
        term_put(col + w - 1, row + i, G_VLINE, a);
    }
}

void term_num(int col, int row, long v, int width, char pad, int attr)
{
    char digits[16];
    int n = 0;
    int i;

    if (width <= 0) return;

    if (v < 0) {
        /* The original's counters show a minus in the leading position and
         * zero-pad the rest, so -1 reads as "-01". */
        term_put(col, row, '-', attr);
        col++;
        width--;
        pad = '0';
        v = -v;
        if (width <= 0) return;
    }

    do {
        digits[n++] = (char)('0' + (int)(v % 10));
        v /= 10;
    } while (v > 0 && n < 15);

    if (v > 0 || n > width) {
        /* Too big for the field.  Clamping beats silently printing the wrong
         * number in a different place. */
        term_fill(col, row, width, '9', attr);
        return;
    }

    for (i = 0; i < width - n; i++)
        term_put(col + i, row, pad, attr);
    for (i = 0; i < n; i++)
        term_put(col + width - n + i, row, digits[n - 1 - i], attr);
}

void term_setcursor(int col, int row)
{
    if (col < 0) col = 0;
    if (col >= TERM_COLS) col = TERM_COLS - 1;
    if (row < 0) row = 0;
    if (row >= TERM_ROWS) row = TERM_ROWS - 1;
    cursor_col = col;
    cursor_row = row;
}

void term_invalidate(void)
{
    clear_pending = 1;
}

void term_bell(void)
{
    bell_pending = 1;
}

void term_refresh(void)
{
    int r, c;
    int drew = 0;

    if (clear_pending) {
        apply_attr(T_NORMAL);
        out_str("\033[2J");
        believe_blank();
        /* ESC[2J leaves the cursor alone on a VT100 but not on everything. */
        term_col = term_row = -1;
        clear_pending = 0;
        drew = 1;
    }

    for (r = 0; r < TERM_ROWS; r++) {
        for (c = 0; c < TERM_COLS; c++) {
            if (scr_ch[r][c] == cur_ch[r][c] && scr_at[r][c] == cur_at[r][c])
                continue;

            if (term_col != c || term_row != r)
                out_move(c, r);
            apply_attr((int)scr_at[r][c]);
            out_ch(scr_ch[r][c]);

            cur_ch[r][c] = scr_ch[r][c];
            cur_at[r][c] = scr_at[r][c];
            drew = 1;

            term_row = r;
            term_col = c + 1;
            if (term_col >= TERM_COLS) {
                /* The cursor is now in the deferred-wrap state, which is not a
                 * position we can reason about.  Force the next write to move. */
                term_col = term_row = -1;
            }
        }
    }

    if (drew || cursor_col != parked_col || cursor_row != parked_row) {
        apply_attr(T_NORMAL);
        out_move(cursor_col, cursor_row);
        term_col = parked_col = cursor_col;
        term_row = parked_row = cursor_row;
    }

    if (bell_pending) {
        out_ch('\007');
        bell_pending = 0;
    }

    out_flush();
}

/* ----------------------------------------------------------- input ------- */

/* Persistent across calls, because the bytes of one escape sequence can arrive
 * in separate polls. */
static int esc_state = 0;   /* 0 = idle, 1 = saw ESC, 2 = inside CSI/SS3 */
static int esc_param = 0;

static int decode(int c)
{
    char ch = (char)c;

    if (esc_state == 1) {
        if (ch == '[' || ch == 'O') {
            esc_state = 2;
            esc_param = 0;
            return KEY_NONE;
        }
        /* A lone ESC.  Fall through and treat this byte as an ordinary key. */
        esc_state = 0;
    } else if (esc_state == 2) {
        if (ch >= '0' && ch <= '9') {
            esc_param = esc_param * 10 + (ch - '0');
            return KEY_NONE;
        }
        esc_state = 0;
        if (ch == '~') {
            switch (esc_param) {
            case 2:  return KEY_INSERT;
            case 3:  return KEY_DELETE;
            default: return KEY_NONE;
            }
        }
        switch (ch) {
        case 'A': return KEY_UP;
        case 'B': return KEY_DOWN;
        case 'C': return KEY_RIGHT;
        case 'D': return KEY_LEFT;
        case 'M': return KEY_ENTER;      /* SS3 M: the keypad Enter */
        default:  return KEY_NONE;
        }
    }

    if (c == 27) {                       /* 7-bit ESC */
        esc_state = 1;
        return KEY_NONE;
    }
    if (c == 0x9B || c == 0x8F) {        /* 8-bit CSI / SS3 */
        esc_state = 2;
        esc_param = 0;
        return KEY_NONE;
    }
    if (c == '[' || c == 'O') {
        /* The VMS driver ate the ESC.  Neither character is a key this game
         * uses, so claiming them as introducers costs nothing. */
        esc_state = 2;
        esc_param = 0;
        return KEY_NONE;
    }
    if (c == '\r' || c == '\n') return KEY_ENTER;

    return c;
}

int term_getkey(void)
{
    for (;;) {
        int c = plat_getkey();
        int k;

        if (c < 0) return KEY_NONE;
        k = decode(c);
        if (k != KEY_NONE) return k;
    }
}

void term_drain(void)
{
    while (plat_getkey() >= 0)
        ;
    esc_state = 0;
    esc_param = 0;
}

int term_prompt(int col, int row, char *buf, int width)
{
    int n = 0;

    if (width < 1) return 0;
    buf[0] = '\0';

    /* Anything typed ahead was aimed at the game, not at this field.  Without
     * this, the fire button still held down when the last life went arrives
     * here as the first character of the player's name. */
    term_drain();

    for (;;) {
        int k;

        term_fill(col, row, width, ' ', T_REVERSE);
        term_puts(col, row, buf, T_REVERSE);
        /* The cursor is hidden, so the field shows where the next character
         * lands by being a visible block; park it anyway for terminals that
         * ignore the hide. */
        term_setcursor(col + (n < width ? n : width - 1), row);
        term_refresh();

        k = term_getkey();
        if (k == KEY_NONE) {
            plat_wait_ms(30);
            continue;
        }

        if (k == KEY_ENTER)
            break;

        if (k == 8 || k == 127) {            /* BS and DEL both rub out */
            if (n > 0) buf[--n] = '\0';
            continue;
        }

        /* Printable ASCII, but NOT space.
         *
         * Two reasons, and the second is the one that actually bites.  The
         * score file puts the name in a whitespace-delimited field, so a space
         * cannot be stored and would come back as an underscore.  And space is
         * the fire button: a player still mashing it as their last life goes
         * sprays it into this field, and they get "_______JOE" on the board
         * with no idea why.  Refusing it here means what they see typed is what
         * they get.
         *
         * term_getkey() has already turned the arrow keys into KEY_* codes
         * above 255, so those cannot leak in as stray letters either -- which
         * is the bug that would otherwise put "[A" in somebody's initials. */
        if (k > 32 && k < 127 && n < width) {
            buf[n++] = (char)k;
            buf[n] = '\0';
        }
    }

    return n;
}
