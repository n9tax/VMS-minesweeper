$ ! MINES$STARTUP.COM  -  define the Terminal Minesweeper commands.
$ !
$ ! Run from SYS$MANAGER:SYLOGIN.COM to give every user the commands, or from a
$ ! personal LOGIN.COM:
$ !
$ !     $ @SYS$MANAGER:MINES$STARTUP
$ !
$ MINES   == "$SYS$SYSTEM:MINES.EXE"
$ MINEKEY == "$SYS$SYSTEM:MINEKEY.EXE"
