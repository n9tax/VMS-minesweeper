/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Joe <joe@n9tax.com> */
/*
 * keycode.c - print the raw bytes each key sends.
 *
 * This is a diagnostic tool, and it is in the install kit on purpose.  What a
 * terminal *ought* to send and what arrives at a VMS program are different
 * things: the driver eats the leading ESC of an escape sequence, so an arrow
 * key turns up as a bare "[A", and 8-bit terminals send different bytes again.
 * When a key appears to do nothing, run this before theorising -- it reads
 * through exactly the same path as the game, so what it prints is the truth.
 *
 * It does not use the screen layer, only plat.h, so it also works as a check
 * that the platform layer itself is sane.
 *
 * Press q three times in a row to leave.  (Any single key, q included, needs to
 * remain observable, so there is no one-key exit.)
 */
#include "plat.h"

#define LINEMAX 64

static char line[LINEMAX];
static int  linelen;

static void put_str(const char *s)
{
    while (*s && linelen < LINEMAX - 1)
        line[linelen++] = *s++;
}

static void put_ch(char c)
{
    if (linelen < LINEMAX - 1)
        line[linelen++] = c;
}

static void put_dec3(int v)
{
    put_ch((char)('0' + (v / 100) % 10));
    put_ch((char)('0' + (v / 10) % 10));
    put_ch((char)('0' + v % 10));
}

static void put_hex2(int v)
{
    static const char hex[] = "0123456789ABCDEF";
    put_ch(hex[(v >> 4) & 0x0f]);
    put_ch(hex[v & 0x0f]);
}

static void flush_line(void)
{
    put_str("\r\n");
    plat_write(line, linelen);
    linelen = 0;
}

static void message(const char *s)
{
    linelen = 0;
    put_str(s);
    flush_line();
}

int main(void)
{
    int quits = 0;

    if (plat_init() != 0) {
        plat_fatal("keycode: cannot get at the terminal.");
        return 1;
    }

    message("");
    message("Terminal Minesweeper key-code reporter.");
    message("Press keys to see the bytes they send.  Press q three times to quit.");
    message("");

    for (;;) {
        int c = plat_getkey();

        if (c < 0) {
            plat_wait_ms(20);
            continue;
        }

        linelen = 0;
        put_str("dec=");
        put_dec3(c);
        put_str("  hex=");
        put_hex2(c);
        if (c >= 32 && c < 127) {
            put_str("  '");
            put_ch((char)c);
            put_ch('\'');
        } else if (c == 27) {
            put_str("  ESC");
        }
        flush_line();

        if (c == 'q') {
            quits++;
            if (quits >= 3) break;
        } else {
            quits = 0;
        }
    }

    message("");
    plat_shutdown();
    return 0;
}
