/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Joe <joe@n9tax.com> */
/*
 * plat.h - platform abstraction for Terminal Minesweeper.
 *
 * Everything OS-specific lives behind this interface.  There are two
 * implementations:
 *   plat_vms.c    - OpenVMS/VAX, using $QIO to the terminal driver and LIB$WAIT
 *   plat_posix.c  - POSIX (termios), used for development/testing on Unix
 *
 * The interface is deliberately tiny: raw single-key polling, raw byte output,
 * a sleep, a coarse clock and a random number.  No escape sequence knows about
 * this layer and this layer knows nothing about escape sequences -- all screen
 * formatting happens above it in term.c.
 *
 * Nothing else in the program may include a system header.  That is what keeps
 * one source tree building for both targets; see README.md.
 */
#ifndef PLAT_H
#define PLAT_H

/* Put the controlling terminal into raw, no-echo mode, remembering the
 * previous state so plat_shutdown() can put it back.  Returns 0 on success. */
int  plat_init(void);

/* Restore the terminal to the state plat_init() found it in.  Leaving a
 * terminal raw leaves the invoking shell without echo, so this must run on
 * every exit path. */
void plat_shutdown(void);

/* Non-blocking read of one input byte.  Returns the byte (0..255), or -1 if
 * nothing is waiting.  One byte, not one key: an arrow key is several bytes
 * and term_getkey() is what reassembles them. */
int  plat_getkey(void);

/* Write exactly len raw bytes to the terminal, with no translation and no
 * carriage control added. */
void plat_write(const char *buf, int len);

/* Sleep for approximately ms milliseconds. */
void plat_wait_ms(int ms);

/* Seconds since an arbitrary epoch, for the game clock.  Only differences are
 * ever used.  Deliberately seconds rather than milliseconds: the VAX
 * SYS$GETTIM low longword wraps every 429 seconds, which is shorter than an
 * Expert game. */
long plat_clock_secs(void);

/* Seed the random number generator from the clock. */
void plat_seed_rng(void);

/* Uniform random integer in 0..n-1 (0 if n < 1).  Avoids the low bits of
 * rand(), which are poor on an old RTL. */
int  plat_rand(int n);

/* Report a fatal problem when the screen layer is not available (typically
 * plat_init() failing).  Writes to the process's error stream by whatever
 * means is safe on this platform. */
void plat_fatal(const char *msg);

#endif /* PLAT_H */
