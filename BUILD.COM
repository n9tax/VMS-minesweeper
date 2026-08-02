$! BUILD.COM - build Terminal Minesweeper on OpenVMS with Compaq C / DEC C.
$!
$! Usage:   @BUILD
$!          @BUILD CLEAN     ! delete objects and executables
$!
$! Produces:  MINES.EXE    - the game
$!            MINEKEY.EXE  - the key-code reporter (run this when a key seems
$!                           not to work; it prints the bytes the key sends)
$!
$! /PREFIX=ALL is what makes both the C runtime and the system service names
$! resolve at link time.  Without it you get undefined uppercase symbols.
$!
$ ON ERROR THEN GOTO FAIL
$ SET NOON
$!
$ IF P1 .EQS. "CLEAN"
$ THEN
$     IF F$SEARCH("[.SRC]*.OBJ") .NES. "" THEN DELETE/NOLOG [.SRC]*.OBJ;*
$     IF F$SEARCH("MINES.EXE")   .NES. "" THEN DELETE/NOLOG MINES.EXE;*
$     IF F$SEARCH("MINEKEY.EXE") .NES. "" THEN DELETE/NOLOG MINEKEY.EXE;*
$     WRITE SYS$OUTPUT "Cleaned."
$     EXIT
$ ENDIF
$!
$ CDEF = "CC/DECC/PREFIX=ALL/INCLUDE=([.SRC])/OBJECT=[.SRC]"
$!
$ WRITE SYS$OUTPUT "Compiling game sources..."
$ 'CDEF' [.SRC]MAIN.C
$ 'CDEF' [.SRC]MINES.C
$ 'CDEF' [.SRC]TERM.C
$ 'CDEF' [.SRC]SCORE.C
$ 'CDEF' [.SRC]SCOREFILE.C
$ 'CDEF' [.SRC]NOTIFY_VMS.C
$ 'CDEF' [.SRC]PLAT_VMS.C
$!
$ WRITE SYS$OUTPUT "Linking MINES.EXE..."
$ LINK/EXECUTABLE=MINES.EXE -
      [.SRC]MAIN.OBJ, [.SRC]MINES.OBJ, [.SRC]TERM.OBJ, -
      [.SRC]SCORE.OBJ, [.SRC]SCOREFILE.OBJ, [.SRC]NOTIFY_VMS.OBJ, -
      [.SRC]PLAT_VMS.OBJ
$!
$ WRITE SYS$OUTPUT "Compiling key-code reporter..."
$ 'CDEF' [.SRC]KEYCODE.C
$!
$ WRITE SYS$OUTPUT "Linking MINEKEY.EXE..."
$ LINK/EXECUTABLE=MINEKEY.EXE -
      [.SRC]KEYCODE.OBJ, [.SRC]PLAT_VMS.OBJ
$!
$ WRITE SYS$OUTPUT ""
$ WRITE SYS$OUTPUT "Build complete.  To play:"
$ WRITE SYS$OUTPUT "    $ RUN MINES"
$ WRITE SYS$OUTPUT ""
$ WRITE SYS$OUTPUT "Tip: define a foreign command so you can just type MINES:"
$ WRITE SYS$OUTPUT "    $ MINES == ""$"" + F$ENVIRONMENT(""DEFAULT"") + ""MINES.EXE"""
$ WRITE SYS$OUTPUT ""
$ WRITE SYS$OUTPUT "To build an installable kit:  SET DEFAULT [.KIT] then @MAKE_KIT"
$ EXIT
$!
$ FAIL:
$ WRITE SYS$OUTPUT "Build FAILED (status ''$STATUS')."
$ EXIT $STATUS
