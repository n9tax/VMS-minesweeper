# Makefile - POSIX/Unix development build for Terminal Minesweeper.
#
# This build exists to DEVELOP and TEST the game on a modern Unix box.  The real
# target is OpenVMS/VAX; build that with BUILD.COM or DESCRIP.MMS.
#
#   make            build ./minesweeper and ./keycode
#   make run        build and play
#   make keys       build and run the key-code reporter
#   make test       check the rules in mines.c
#   make render     show the screen as a VMS terminal would lay it out
#   make vms-syntax syntax-check plat_vms.c, which this machine cannot link
#   make check      test + render + vms-syntax (run this before pushing)
#   make clean
#
# -std=c89 -pedantic is not decoration.  The target compiler is Compaq C V6.4 on
# OpenVMS VAX V7.3, which is C89 and means it: no // comments, no declarations
# after statements, no long long, no trailing comma in an enumerator list.
# Without -pedantic, gcc quietly accepts several of those and you find out on the
# VAX instead of here.
#
# _POSIX_C_SOURCE is needed because -std=c89 otherwise hides termios and
# nanosleep behind __STRICT_ANSI__.  It applies to plat_posix.c only and has
# nothing to do with the VMS build -- do not try the same trick there hoping to
# summon C99 functions, they are absent from the VAX runtime.

CC       ?= cc
CFLAGS   ?= -O2 -Wall -Wextra -std=c89 -pedantic
CPPFLAGS  = -D_POSIX_C_SOURCE=200809L -I$(SRCDIR)
SRCDIR    = src

HDRS      = $(SRCDIR)/mines.h $(SRCDIR)/term.h $(SRCDIR)/plat.h

GAME_SRC  = $(SRCDIR)/main.c $(SRCDIR)/mines.c $(SRCDIR)/term.c \
            $(SRCDIR)/score.c $(SRCDIR)/scorefile.c $(SRCDIR)/notify_posix.c \
            $(SRCDIR)/plat_posix.c
KEY_SRC   = $(SRCDIR)/keycode.c $(SRCDIR)/score.c $(SRCDIR)/scorefile.c $(SRCDIR)/notify_posix.c \
            $(SRCDIR)/plat_posix.c

all: minesweeper keycode

minesweeper: $(GAME_SRC) $(HDRS)
	$(CC) $(CFLAGS) $(CPPFLAGS) -o $@ $(GAME_SRC)

keycode: $(KEY_SRC) $(SRCDIR)/plat.h
	$(CC) $(CFLAGS) $(CPPFLAGS) -o $@ $(KEY_SRC)

test_mines: tools/test_mines.c $(SRCDIR)/mines.c $(SRCDIR)/mines.h $(SRCDIR)/plat.h
	$(CC) $(CFLAGS) $(CPPFLAGS) -o $@ tools/test_mines.c $(SRCDIR)/mines.c

run: minesweeper
	./minesweeper

keys: keycode
	./keycode

test: test_mines
	./test_mines

# Replays the game's output onto a screen with VMS carriage-control semantics,
# so a bare LF or a write past column 80 fails here instead of on a VT220.
render: minesweeper
	./tools/vms-render.py --keys 3,space

# plat_vms.c cannot be linked here, but it can at least be parsed. The stub
# headers prove nothing about VMS behaviour -- see tools/vmsstub/README -- they
# only catch the typos that otherwise cost a round trip to the VAX.
#
# The second half compiles the portable files with no POSIX feature macros,
# which is what stops a stray #include <unistd.h> reaching the VMS build.
vms-syntax:
	$(CC) -std=c89 -Wall -Wextra -c -o /dev/null \
	    -I$(SRCDIR) -Itools/vmsstub $(SRCDIR)/plat_vms.c
	$(CC) -std=c89 -Wall -Wextra -c -o /dev/null \
	    -I$(SRCDIR) -Itools/vmsstub $(SRCDIR)/notify_vms.c
	@for f in main mines term score scorefile keycode; do \
	    $(CC) -std=c89 -pedantic -Wall -Wextra -c -o /dev/null \
	        -I$(SRCDIR) $(SRCDIR)/$$f.c || exit 1; \
	done
	@echo "vms-syntax: plat_vms.c parses, and the portable files need no POSIX"

check: test minesweeper vms-syntax
	./tools/vms-render.py --check --keys 1,space >/dev/null
	./tools/vms-render.py --check --vms-arrows --keys 3,down,right,m,space >/dev/null
	./tools/vms-render.py --check --keys enter,space >/dev/null

clean:
	rm -f minesweeper keycode test_mines

.PHONY: all run keys test render vms-syntax check clean
