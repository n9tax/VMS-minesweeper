/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Joe <joe@n9tax.com> */
/*
 * plat_posix.c - POSIX implementation of the platform layer.
 *
 * This exists so the game can be developed and play-tested on a modern Unix
 * box.  The real target is OpenVMS/VAX (plat_vms.c); if the two ever disagree,
 * the VMS side is right.
 *
 * Note that plat_init() clears OPOST.  That is deliberate, not tidiness: with
 * OPOST set the tty helpfully turns a bare "\n" into CR+LF, so code that emits
 * a bare newline works on Linux and then lands every row of the minefield
 * offset from the one above on VMS, where IO$M_NOFORMAT does no such
 * translation.  Clearing it makes both platforms put identical bytes on the
 * wire, so that class of bug shows up here instead of on the VAX.
 *
 * The POSIX build needs _POSIX_C_SOURCE (set in the Makefile) because
 * -std=c89 otherwise hides termios and nanosleep behind __STRICT_ANSI__.  That
 * is a legitimate use of the macro on Linux; do not copy the trick into the
 * VMS build hoping to conjure up C99 functions -- they are simply absent from
 * the VAX RTL.
 *
 * This file is compiled only on POSIX; the VMS build uses plat_vms.c.
 */
#include "plat.h"
#include "scoreproto.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <fcntl.h>
#include <signal.h>
#include <termios.h>
#include <unistd.h>

static int tty_fd = -1;
static struct termios saved_tio;
static int have_saved = 0;

/* Enough of a reset to leave a usable terminal if we are killed mid-frame:
 * attributes off, US-ASCII character set, cursor visible. */
static const char reset_seq[] = "\033[0m\033(B\033[?25h\r\n";

static void restore_tty(void)
{
    if (have_saved && tty_fd >= 0) {
        tcsetattr(tty_fd, TCSANOW, &saved_tio);
        have_saved = 0;
    }
}

static void on_signal(int sig)
{
    if (tty_fd >= 0) {
        ssize_t ignored = write(tty_fd, reset_seq, sizeof(reset_seq) - 1);
        (void)ignored;
    }
    restore_tty();
    _exit(sig == 0 ? 1 : 128 + sig);
}

int plat_init(void)
{
    struct termios tio;

    tty_fd = open("/dev/tty", O_RDWR);
    if (tty_fd < 0) return -1;

    if (tcgetattr(tty_fd, &saved_tio) != 0) {
        close(tty_fd);
        tty_fd = -1;
        return -1;
    }
    have_saved = 1;

    tio = saved_tio;
    tio.c_lflag &= ~(tcflag_t)(ECHO | ICANON | IEXTEN | ISIG);
    tio.c_iflag &= ~(tcflag_t)(IXON | ICRNL | INLCR | ISTRIP);
    tio.c_oflag &= ~(tcflag_t)OPOST;          /* see the header comment */
    tio.c_cc[VMIN]  = 0;                      /* a read never blocks... */
    tio.c_cc[VTIME] = 0;                      /* ...and never waits      */
    if (tcsetattr(tty_fd, TCSANOW, &tio) != 0) {
        restore_tty();
        close(tty_fd);
        tty_fd = -1;
        return -1;
    }

    /* ISIG is cleared above, so Ctrl-C arrives as a byte rather than a signal;
     * these are for a kill from elsewhere. */
    signal(SIGINT,  on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGHUP,  on_signal);

    return 0;
}

void plat_shutdown(void)
{
    restore_tty();
    if (tty_fd >= 0) {
        close(tty_fd);
        tty_fd = -1;
    }
}

int plat_getkey(void)
{
    unsigned char ch;
    ssize_t n;

    if (tty_fd < 0) return -1;
    n = read(tty_fd, &ch, 1);
    if (n == 1) return (int)ch;
    return -1;
}

void plat_write(const char *buf, int len)
{
    int done = 0;

    if (tty_fd < 0 || len <= 0) return;
    while (done < len) {
        ssize_t n = write(tty_fd, buf + done, (size_t)(len - done));
        if (n <= 0) return;
        done += (int)n;
    }
}

void plat_wait_ms(int ms)
{
    struct timespec ts;

    if (ms <= 0) return;
    ts.tv_sec  = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, (struct timespec *)0);
}

long plat_clock_secs(void)
{
    return (long)time((time_t *)0);
}

void plat_seed_rng(void)
{
    srand((unsigned int)time((time_t *)0) ^ (unsigned int)getpid());
}

int plat_rand(int n)
{
    if (n < 2) return 0;
    return rand() / (RAND_MAX / n + 1);
}

void plat_fatal(const char *msg)
{
    fputs(msg, stderr);
    fputc('\n', stderr);
}

/* ----------------------------------------------------------- file paths --- */

/* Where this game's own table goes: the player's own directory.  Nothing is
 * shared for writing -- the scoreboard hub keeps its own board and this game
 * never touches it. */
static char own_dir[256];

int score_dirs(const char **dirs, int max)
{
    const char *env;
    int n = 0;

    if (max <= 0) return 0;
    env = getenv("SCORE_DIR");
    if (env != NULL && *env != '\0' && n < max) {
        size_t len = strlen(env);
        if (len < sizeof(own_dir) - 2) {
            memcpy(own_dir, env, len);
            if (own_dir[len - 1] != '/') own_dir[len++] = '/';
            own_dir[len] = '\0';
            dirs[n++] = own_dir;
        }
    }
    if (n < max) dirs[n++] = "./";
    return n;
}

static char rdv_buf[256];

const char *score_rdv_path(void)
{
    const char *env = getenv("SCORE_RDV");
    const char *dirs[2];

    if (env != NULL && *env != '\0') return env;
    score_dirs(dirs, 2);
    strcpy(rdv_buf, dirs[0]);
    strcat(rdv_buf, SCORE_RENDEZVOUS);
    return rdv_buf;
}
