#!/usr/bin/env python3
#
# Copyright (C) 2026 Joe <joe@n9tax.com>
# SPDX-License-Identifier: GPL-3.0-or-later

"""Render Terminal Minesweeper's output the way a VMS terminal would.

The game is driven under a pty, its output captured, and the byte stream
replayed onto a screen that follows VMS rules rather than UNIX ones.  The
difference that matters is LF: a UNIX tty with OPOST set quietly turns every LF
into CR LF, while VMS under IO$M_NOFORMAT does not, so a bare LF drops a row and
leaves the column where it was.  Drawing code that leans on the UNIX behaviour
looks perfect on Linux and comes out as a diagonal smear on a VT220.

    ./tools/vms-render.py                     # the splash screen
    ./tools/vms-render.py --keys 1,space      # start Beginner, uncover a square
    ./tools/vms-render.py --check             # non-zero exit on a bare LF
    ./tools/vms-render.py --mask              # show which cells are reverse video
    ./tools/vms-render.py --vms-arrows ...    # send arrows the way VMS delivers
                                              #   them: no ESC, just "[A"

--vms-arrows is the interesting one.  The VMS terminal driver swallows the
leading ESC of an escape sequence, so a real VAX delivers an up arrow as the two
bytes "[" "A".  This flag reproduces that here, which is the only way to test
that path without a VAX.
"""

import argparse
import os
import pty
import select
import sys
import time

WIDTH, HEIGHT = 80, 24

# DEC Special Graphics, as selected by ESC ( 0.  Only the glyphs the game uses
# plus a couple of neighbours.
DEC_GRAPHICS = {
    "j": "┘", "k": "┐", "l": "┌", "m": "└",
    "n": "┼", "q": "─", "t": "├", "u": "┤",
    "v": "┴", "w": "┬", "x": "│",
    "a": "▒", "`": "◆", "0": "█",
}

A_BOLD = 1
A_REVERSE = 2


class Screen(object):
    """Just enough VT100 to lay the game out: absolute and relative cursor
    moves, erase, SGR, character-set selection, and CR/LF with VMS semantics."""

    def __init__(self, w=WIDTH, h=HEIGHT):
        self.w, self.h = w, h
        self.ch = [[" "] * w for _ in range(h)]
        self.at = [[0] * w for _ in range(h)]
        self.x = self.y = 0
        self.attr = 0
        self.graphics = False
        self.bare_lf = []          # (row, col) of every LF not preceded by CR
        self.overflow = 0          # writes past the right margin
        self.bells = 0
        self._prev = None
        # An escape sequence can straddle two read()s.  A real terminal sees one
        # continuous stream and does not care; we have to stitch it back
        # together, or the tail of a cursor move gets printed as text.
        self._pending = b""

    # -- painting ---------------------------------------------------------
    def put(self, c):
        if self.x >= self.w:
            self.overflow += 1
            return
        if self.graphics:
            c = DEC_GRAPHICS.get(c, c)
        self.ch[self.y][self.x] = c
        self.at[self.y][self.x] = self.attr
        self.x += 1

    def erase_all(self):
        self.ch = [[" "] * self.w for _ in range(self.h)]
        self.at = [[0] * self.w for _ in range(self.h)]

    def move(self, x, y):
        self.x = max(0, min(self.w - 1, x))
        self.y = max(0, min(self.h - 1, y))

    # -- the byte stream --------------------------------------------------
    def feed(self, data):
        data = self._pending + data
        self._pending = b""
        i, n = 0, len(data)
        while i < n:
            b = data[i]
            c = chr(b)

            if c == "\033":
                j = self._escape(data, i)
                if j is None:                # incomplete: wait for more bytes
                    self._pending = data[i:]
                    return
                i = j
                continue

            if c == "\r":
                self.x = 0
            elif c == "\n":
                if self._prev != "\r":
                    self.bare_lf.append((self.y, self.x))
                self.y = min(self.h - 1, self.y + 1)
                # No column change: this is the VMS behaviour.
            elif c == "\a":
                self.bells += 1
            elif c == "\b":
                self.x = max(0, self.x - 1)
            elif b >= 32:
                self.put(c)

            self._prev = c
            i += 1

    def _escape(self, data, i):
        """Consume one escape sequence.  Returns the next index, or None if the
        sequence is not complete in what we have so far."""
        n = len(data)
        if i + 1 >= n:
            return None
        nxt = chr(data[i + 1])

        if nxt == "(":                       # character set selection
            if i + 2 >= n:
                return None
            self.graphics = chr(data[i + 2]) == "0"
            self._prev = None
            return i + 3

        if nxt != "[":                       # ESC O ... and friends: skip two
            self._prev = None
            return i + 2

        j = i + 2
        params = ""
        while j < n and not (0x40 <= data[j] <= 0x7E):
            params += chr(data[j])
            j += 1
        if j >= n:
            return None
        final = chr(data[j])
        self._csi(params, final)
        self._prev = None
        return j + 1

    def _csi(self, params, final):
        private = params.startswith("?")
        if private:
            return                            # ESC[?25l / ESC[?25h: no effect

        nums = [int(p) for p in params.split(";") if p.isdigit()]

        if final == "H" or final == "f":
            row = nums[0] if len(nums) > 0 else 1
            col = nums[1] if len(nums) > 1 else 1
            self.move(col - 1, row - 1)
        elif final == "J":
            if not nums or nums[0] == 2:
                self.erase_all()
        elif final == "K":
            upto = self.w if (not nums or nums[0] == 0) else self.x + 1
            start = self.x if (not nums or nums[0] == 0) else 0
            for x in range(start, upto):
                self.ch[self.y][x] = " "
                self.at[self.y][x] = 0
        elif final == "m":
            if not nums:
                nums = [0]
            for v in nums:
                if v == 0:
                    self.attr = 0
                elif v == 1:
                    self.attr |= A_BOLD
                elif v == 7:
                    self.attr |= A_REVERSE
                elif v == 22:
                    self.attr &= ~A_BOLD
                elif v == 27:
                    self.attr &= ~A_REVERSE
        elif final in "ABCD":
            d = nums[0] if nums else 1
            if final == "A":
                self.move(self.x, self.y - d)
            elif final == "B":
                self.move(self.x, self.y + d)
            elif final == "C":
                self.move(self.x + d, self.y)
            else:
                self.move(self.x - d, self.y)

    # -- output -----------------------------------------------------------
    def text(self):
        return "\n".join("".join(row).rstrip() for row in self.ch)

    def mask(self):
        """Reverse-video cells as '#', bold as '+', plain as '.'.  This is how
        you check the splash art, which is drawn as reverse-video spaces."""
        out = []
        for r in range(self.h):
            line = ""
            for c in range(self.w):
                a = self.at[r][c]
                if a & A_REVERSE:
                    line += "#"
                elif a & A_BOLD:
                    line += "+"
                elif self.ch[r][c] != " ":
                    line += "."
                else:
                    line += " "
            out.append(line.rstrip())
        return "\n".join(out)


def key_bytes(token, vms_arrows):
    """One key script token to the bytes a terminal would send."""
    arrows = {"up": "A", "down": "B", "right": "C", "left": "D"}
    t = token.strip().lower()

    if t in arrows:
        # A real VAX delivers these without the ESC; see the module docstring.
        return (b"" if vms_arrows else b"\033") + b"[" + arrows[t].encode()
    if t == "space":
        return b" "
    if t == "enter":
        return b"\r"
    if t == "insert":
        return (b"" if vms_arrows else b"\033") + b"[2~"
    if t == "esc":
        return b"\033"
    if t.startswith("wait"):
        return b""
    return t.encode()


def run(exe, script, vms_arrows, settle):
    pid, fd = pty.fork()
    if pid == 0:
        os.environ["TERM"] = "vt100"
        os.execv(exe, [exe])
        os._exit(1)

    screen = Screen()

    def drain(seconds):
        end = time.time() + seconds
        while time.time() < end:
            r, _, _ = select.select([fd], [], [], max(0.0, end - time.time()))
            if not r:
                continue
            try:
                data = os.read(fd, 65536)
            except OSError:
                return False
            if not data:
                return False
            screen.feed(data)
        return True

    drain(settle)
    for token in script:
        if token.strip().lower().startswith("wait"):
            drain(1.1)
            continue
        b = key_bytes(token, vms_arrows)
        if b:
            os.write(fd, b)
        drain(settle)

    # Leave the program: q quits from the splash and from a game alike.  Only
    # one, and nothing after it -- plat_shutdown() puts echo back, so a stray
    # keystroke would land on the screen we are about to print.
    try:
        os.write(fd, b"q")
        drain(0.3)
    except OSError:
        pass

    try:
        os.close(fd)
    except OSError:
        pass
    try:
        os.waitpid(pid, os.WNOHANG)
    except OSError:
        pass
    return screen


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", default="./minesweeper")
    ap.add_argument("--keys", default="", help="comma-separated key script")
    ap.add_argument("--check", action="store_true",
                    help="exit non-zero if a bare LF or a margin overrun happened")
    ap.add_argument("--mask", action="store_true",
                    help="show attributes instead of characters")
    ap.add_argument("--vms-arrows", action="store_true",
                    help="send arrow keys without ESC, as the VMS driver does")
    ap.add_argument("--settle", type=float, default=0.30)
    args = ap.parse_args()

    script = [k for k in args.keys.split(",") if k.strip()] if args.keys else []
    screen = run(args.exe, script, args.vms_arrows, args.settle)

    print(screen.mask() if args.mask else screen.text())

    problems = []
    if screen.bare_lf:
        problems.append("bare LF at %r" % (screen.bare_lf[:8],))
    if screen.overflow:
        problems.append("%d write(s) past column %d" % (screen.overflow, WIDTH))

    if problems:
        sys.stderr.write("\n".join("FAIL: " + p for p in problems) + "\n")
        if args.check:
            return 1
    elif args.check:
        sys.stderr.write("OK: no bare LF, nothing past the right margin\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
