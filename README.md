# Terminal Minesweeper

Minesweeper for a VT100 terminal, written for OpenVMS on the VAX.

```
  #    # ###### ##   # ######  ##### #    # ###### ###### #####  ###### #####
  ##  ##   ##   ###  # ##     ##     #    # ##     ##     ##  ## ##     ##  ##
  # ## #   ##   # ## # #####   ####  # ## # #####  #####  #####  #####  #####
  #    #   ##   #  ### ##         ## ##  ## ##     ##     ##     ##     ## ##
  #    # ###### #   ## ###### #####  #    # ###### ###### ##     ###### ##  ##
```

Three board sizes, the original rules, and no dependencies — the game writes
escape sequences straight to the terminal driver. No curses, no C99, no dynamic
allocation, no floating point in the game logic. It builds with Compaq C on
OpenVMS VAX V7.3, and with any C89 compiler on Unix for development.

```
┌──────────────┐
│    EXPERT    │  ┌───────────────────────────────────────────────────────────┐
├──────────────┤  │* * * * * * * * * * * * * * * * * * * * * * * * * * * * * *│
│    MINES     │  │* * * * * * * * * * * * * * * * * * * * * * * * * * * * * *│
│     098      │  │* * * * * * * * * * * * * * * * * * * * * * * * * * * * * *│
│              │  │* * * * * * * * * * * * * * * * * * * * * * * * * * * * * *│
│     TIME     │  │* * * * * * * * * * * * * * * * * * * * * * * * * * * * * *│
│     017      │  │* * * * * * * * * * * * * 3 2 3 * * * * * * * * * * * * * *│
├──────────────┤  │* * * * * * * * * 3 2 2 1 F   1 * * * * * * * * * * * * * *│
│ ARROWS move  │  │* * * * * * * * * 1           1 2 2 * * * * * * * * * * * *│
│ WASD   move  │  │* * * * * * * * * 2               1 * * * * * * * * * * * *│
│ SPACE  probe │  │* * * * * * * * * 2 1 1 1     1 1 2 * * * * * * * * * * * *│
│ M      mark  │  │* * * * * * * * * * * * 1     1 * * * * * * * * * * * * * *│
│ N      new   │  │* * * * * * * * * * * * 2 1 1 1 * * * * * * * * * * * * * *│
│ B      boards│  │* * * * * * * * * * * * * * * * * * * * * * * * * * * * * *│
│ R      redraw│  │* * * * * * * * * * * * * * * * * * * * * * * * * * * * * *│
│ Q      quit  │  │* * * * * * * * * * * * * * * * * * * * * * * * * * * * * *│
│              │  │* * * * * * * * * * * * * * * * * * * * * * * * * * * * * *│
└──────────────┘  └───────────────────────────────────────────────────────────┘
```

## Playing

Pick a board on the splash screen with the arrow keys (or `W`/`S`) and press
SPACE, or press `1`, `2` or `3`.

| Key | |
|---|---|
| Arrow keys, or `WASD` | move around the minefield |
| SPACE | uncover the selected square |
| `M` | mark: flag, then question mark, then clear |
| `N` | new game, same board size |
| `B` | back to the board menu |
| `R` | redraw the screen |
| `Q` | quit |

| Board | Size | Mines |
|---|---|---|
| Beginner | 9 × 9 | 10 |
| Intermediate | 16 × 16 | 40 |
| Expert | 30 × 16 | 99 |

| Glyph | |
|---|---|
| `*` | a covered square |
| `1`–`8` | mines next to this square |
| ` ` | uncovered, nothing next to it |
| `F` | your flag |
| `?` | your question mark |
| `x` | a mine |
| `/` | a flag where there turned out to be no mine |

Only `x` is a mine. A `/` is a square you flagged that was safe — it is drawn
differently on purpose, so that counting the mines a number touches gives the
right answer. The losing screen names both glyphs.

The rules follow the original rather than a convenient simplification of it:

- The first square you uncover is never a mine.
- Uncovering a square with no neighbouring mines cascades outwards, and the
  cascade stops at flags.
- Pressing SPACE on an already-uncovered number that has exactly that many flags
  around it uncovers its remaining neighbours in one go. It is fast, and it will
  kill you if one of those flags is wrong.
- The mines counter is allowed to go negative if you over-flag.
- The clock starts when you uncover your first square, not when the board
  appears.

## Building on OpenVMS

```
$ @BUILD                    ! or MMS / MMK, using DESCRIP.MMS
$ RUN MINES
```

That produces `MINES.EXE` and `MINEKEY.EXE`. To build an installable kit:

```
$ SET DEFAULT [.KIT]
$ @MAKE_KIT                 ! -> MINES010.A
$ @SYS$UPDATE:VMSINSTAL MINES010 disk:[...MINESWEEPER-VMS.KIT]
$ @SYS$MANAGER:MINES$STARTUP
$ MINES
```

See [kit/README.md](kit/README.md) for the details, including the three VMSINSTAL
settings that must not be changed.

## Building on Unix

The Unix build is for development and testing. The real target is the VAX.

```sh
make            # ./minesweeper and ./keycode
make run
make test       # the rules in mines.c, ~1400 assertions
make check      # test, plus the VMS-semantics render check
```

`make check` is the one to run before pushing. It replays the game's output onto
a screen that follows VMS carriage-control rules rather than Unix ones, so a bare
LF — which looks perfect on Linux and comes out as a diagonal smear on a real
VT220 — fails here instead of on the VAX.

```sh
./tools/vms-render.py --keys 3,space          # see a screen without a terminal
./tools/vms-render.py --mask                  # see the splash art's attributes
./tools/vms-render.py --vms-arrows --keys 3,up # arrows as VMS delivers them
```

## If the arrow keys do not work

Run `MINEKEY` (or `./keycode`) and press the keys in question. It prints the
bytes your terminal actually sends, read through the same path the game uses.
Press `q` three times to leave.

This is worth knowing about: the OpenVMS terminal driver swallows the leading ESC
of an escape sequence, so an arrow key arrives at the program as a bare `[A`
rather than the textbook `ESC [ A`, and some terminals send 8-bit control bytes
instead. The game accepts every form that turns up in practice, but if a key
reports bytes and still does nothing, that is a bug worth reporting. `WASD` needs
no escape sequences at all and always works.

## Layout

| | |
|---|---|
| [src/mines.c](src/mines.c) | the rules. No I/O, no system headers, testable on its own |
| [src/term.c](src/term.c) | an 80×24 off-screen buffer with differential repaint, and the keyboard decoder |
| [src/plat_vms.c](src/plat_vms.c) | OpenVMS: `$QIO` to the terminal driver, `LIB$WAIT` |
| [src/plat_posix.c](src/plat_posix.c) | POSIX: termios, for development |
| [src/main.c](src/main.c) | splash screen, board menu, status panel, game loop |
| [src/keycode.c](src/keycode.c) | the key-code reporter |
| [kit/](kit/) | the VMSINSTAL kit |
| [tools/](tools/) | the rules test and the VMS-semantics renderer |

Only `plat_*.c` may include a system header. Everything above it goes through
[src/plat.h](src/plat.h), which is what lets one source tree build for a VAX and
a Linux box without conditional compilation scattered through the game.

Output is batched and sent in one write per frame. That is not only tidiness: on
VMS a stdio write to a terminal becomes an RMS record, and RMS attaches carriage
control that corrupts escape sequences, so the VMS backend bypasses stdio
entirely with `$QIO` and `IO$M_NOFORMAT`. Batching also matters on a real
terminal at 9600 baud, which is why the screen layer repaints only what changed.

## Licence

GNU General Public License v3 or later. See [COPYING](COPYING).
