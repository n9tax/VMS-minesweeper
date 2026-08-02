/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Joe <joe@n9tax.com> */
/*
 * plat_vms.c - OpenVMS/VAX implementation of the platform layer.
 *
 * Terminal I/O goes straight to the terminal driver with $QIO:
 *   - reads use IO$_READVBLK | IO$M_NOECHO | IO$M_TIMED | IO$M_NOFILTR with a
 *     zero timeout, which returns whatever single byte is already in the
 *     type-ahead buffer (or SS$_TIMEOUT if none) without blocking.
 *   - writes use IO$_WRITEVBLK | IO$M_NOFORMAT so our escape sequences reach
 *     the terminal untouched.  A stdio write to a VMS terminal becomes an RMS
 *     record and RMS attaches carriage control that corrupts escape sequences,
 *     which is why this layer bypasses stdio entirely.
 *
 * Frame pacing uses LIB$WAIT.  The game clock uses C time(), not SYS$GETTIM:
 * the low longword of a VMS quadword time wraps about every 429 seconds, which
 * is shorter than an Expert game, and this RTL has no dependable 64-bit
 * arithmetic to carry the high longword.
 *
 * This file is compiled only on OpenVMS; the POSIX build uses plat_posix.c.
 */
#include "plat.h"
#include "scoreproto.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ssdef.h>
#include <iodef.h>
#include <ttdef.h>
#include <descrip.h>
#include <starlet.h>
#include <lib$routines.h>

/* Terminal characteristic bits (from ttdef.h); provide fallbacks in case a
 * very old header omits the mask forms. */
#ifndef TT$M_NOECHO
#define TT$M_NOECHO  0x00000040
#endif
#ifndef TT$M_PASSALL
#define TT$M_PASSALL 0x00000020
#endif

/*
 * I/O status block returned by $QIO.
 *
 * The last two words matter more than they look.  A VMS terminal read ends when
 * it sees a terminating character, and that character is *not* placed in the
 * data buffer and *not* included in "count" -- it is reported separately, here.
 * This driver terminates on CR and on ESC even under IO$M_NOFILTR.
 *
 * So a program that trusts "count" alone silently loses every Return the user
 * presses, and loses the ESC that introduces an arrow key.  See plat_getkey().
 */
typedef struct {
    unsigned short status;
    unsigned short count;
    unsigned short terminator;   /* the character that ended the read */
    unsigned short term_size;    /* how many characters it consisted of */
} IOSB;

static unsigned short tt_chan = 0;

/* Original terminal characteristics, saved so we can restore on exit.
 * $QIO SENSEMODE / SETMODE use a 3-longword characteristics buffer. */
static unsigned int saved_char[3];
static int have_saved = 0;

int plat_init(void)
{
    $DESCRIPTOR(tt_dsc, "TT");
    IOSB iosb;
    int status;
    unsigned int newchar[3];

    status = sys$assign(&tt_dsc, &tt_chan, 0, 0);
    if (!(status & 1)) return -1;

    /* Sense the current mode so we can restore it later. */
    status = sys$qiow(0, tt_chan, IO$_SENSEMODE, &iosb, 0, 0,
                      saved_char, sizeof(saved_char), 0, 0, 0, 0);
    if ((status & 1) && (iosb.status & 1))
        have_saved = 1;

    /* Raw-ish mode: NOECHO so the driver does not echo keystrokes, PASSALL so
     * keys arrive without line editing.  The basic terminal characteristics
     * (TT$M_*) occupy the low 24 bits of the second characteristics longword;
     * copying all three longwords first preserves the page width and length
     * the driver reported. */
    if (have_saved) {
        newchar[0] = saved_char[0];
        newchar[1] = saved_char[1];
        newchar[2] = saved_char[2];
        newchar[1] |= (unsigned int)TT$M_NOECHO;
        newchar[1] |= (unsigned int)TT$M_PASSALL;
        sys$qiow(0, tt_chan, IO$_SETMODE, &iosb, 0, 0,
                 newchar, sizeof(newchar), 0, 0, 0, 0);
    }

    return 0;
}

void plat_shutdown(void)
{
    if (tt_chan) {
        if (have_saved) {
            IOSB iosb;
            sys$qiow(0, tt_chan, IO$_SETMODE, &iosb, 0, 0,
                     saved_char, sizeof(saved_char), 0, 0, 0, 0);
        }
        sys$dassgn(tt_chan);
        tt_chan = 0;
    }
}

int plat_getkey(void)
{
    IOSB iosb;
    unsigned char ch = 0;
    int status;

    /* Zeroed first, so a terminator recovered below cannot be a leftover from
     * the previous read. */
    iosb.status = 0;
    iosb.count = 0;
    iosb.terminator = 0;
    iosb.term_size = 0;

    /* Timed read with a zero-second timeout: returns immediately with the next
     * type-ahead byte, or SS$_TIMEOUT if the buffer is empty.  IO$M_NOFILTR
     * stops the driver interpreting control characters. */
    status = sys$qiow(0, tt_chan,
                      IO$_READVBLK | IO$M_NOECHO | IO$M_TIMED | IO$M_NOFILTR,
                      &iosb, 0, 0,
                      &ch, 1, 0 /* timeout seconds */, 0, 0, 0);

    if (!(status & 1) || !(iosb.status & 1))
        return -1;                       /* SS$_TIMEOUT: nothing was typed */

    if (iosb.count >= 1)
        return (int)ch;

    /*
     * Nothing in the buffer, but the read succeeded: it ended on a terminating
     * character, which the driver reports here instead of transferring.  That
     * character is a real keystroke and must be returned, not discarded.
     *
     * This is why Return "does nothing" on VMS.  CR terminates the read, so
     * count is 0, and code that stops at the count above never sees it -- on
     * UNIX the same key arrives as an ordinary byte, so the bug cannot be
     * reproduced off the VAX.  ESC arrives the same way, which is the reason an
     * arrow key turns up at term.c as a bare "[A" with its ESC missing.
     *
     * A tidier fix would be to hand $QIO a P4 terminator mask with no bits set,
     * so that nothing terminates a read at all.  This way needs no untested
     * argument and keeps the ESC-less arrow path working either way.
     */
    if (iosb.terminator != 0)
        return (int)(iosb.terminator & 0xFF);

    return -1;
}

void plat_write(const char *buf, int len)
{
    IOSB iosb;
    if (len <= 0) return;
    sys$qiow(0, tt_chan, IO$_WRITEVBLK | IO$M_NOFORMAT, &iosb, 0, 0,
             (void *)buf, len, 0, 0, 0, 0);
}

void plat_wait_ms(int ms)
{
    float secs;
    if (ms <= 0) return;
    /* LIB$WAIT takes an F-floating seconds value by reference.  C float is
     * F-floating on VAX by default, so no /FLOAT qualifier is needed. */
    secs = (float)ms / 1000.0f;
    lib$wait(&secs, 0, 0);
}

long plat_clock_secs(void)
{
    return (long)time((time_t *)0);
}

void plat_seed_rng(void)
{
    srand((unsigned int)time((time_t *)0));
}

int plat_rand(int n)
{
    if (n < 2) return 0;
    /* Discard the low bits, which are weak in an old rand(). */
    return rand() / (RAND_MAX / n + 1);
}

void plat_fatal(const char *msg)
{
    struct dsc$descriptor_s d;

    d.dsc$w_length  = (unsigned short)strlen(msg);
    d.dsc$b_dtype   = DSC$K_DTYPE_T;
    d.dsc$b_class   = DSC$K_CLASS_S;
    d.dsc$a_pointer = (char *)msg;
    lib$put_output(&d);
}

/* ----------------------------------------------------------- file paths --- */

/* Where this game's own table goes: the player's own directory.  Nothing is
 * shared for writing, so there is no directory to protect. */
int score_dirs(const char **dirs, int max)
{
    const char *env;
    int n = 0;

    if (max <= 0) return 0;
    /* getenv() resolves logical names on DEC C. */
    env = getenv("SCORE_DIR");
    if (env != NULL && *env != '\0' && n < max) dirs[n++] = env;
    if (n < max) dirs[n++] = "SYS$LOGIN:";
    return n;
}

static char rdv_buf[256];

/* Where the scoreboard hub publishes its mailbox name.  Read-only here: no
 * file, no scoreboard, nothing happens. */
const char *score_rdv_path(void)
{
    const char *env = getenv(SCORE_RDV_LOGICAL);

    if (env != NULL && *env != '\0') return env;
    strcpy(rdv_buf, SCORE_RDV_DEFAULT);
    strcat(rdv_buf, SCORE_RENDEZVOUS);
    return rdv_buf;
}
