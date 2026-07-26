! DESCRIP.MMS - MMS/MMK description file for Terminal Minesweeper on OpenVMS.
!
!   $ MMS            ! or MMK, if you use the free MMK clone
!   $ MMS CLEAN
!
! Builds MINES.EXE (the game) and MINEKEY.EXE (the key-code reporter).
! @BUILD does the same thing without needing MMS installed.

CC      = CC/DECC/PREFIX=ALL/INCLUDE=([.SRC])

.SUFFIXES : .OBJ .C

{[.SRC]}.C{[.SRC]}.OBJ :
	$(CC)/OBJECT=$(MMS$TARGET) $(MMS$SOURCE)

GAMEOBJS = [.SRC]MAIN.OBJ, [.SRC]MINES.OBJ, [.SRC]TERM.OBJ, -
           [.SRC]PLAT_VMS.OBJ

KEYOBJS  = [.SRC]KEYCODE.OBJ, [.SRC]PLAT_VMS.OBJ

ALL : MINES.EXE MINEKEY.EXE
	@ WRITE SYS$OUTPUT "Build complete."

MINES.EXE : $(GAMEOBJS)
	LINK/EXECUTABLE=$(MMS$TARGET) $(GAMEOBJS)

MINEKEY.EXE : $(KEYOBJS)
	LINK/EXECUTABLE=$(MMS$TARGET) $(KEYOBJS)

! Header dependencies
[.SRC]MAIN.OBJ     : [.SRC]MAIN.C     [.SRC]MINES.H [.SRC]TERM.H [.SRC]PLAT.H
[.SRC]MINES.OBJ    : [.SRC]MINES.C    [.SRC]MINES.H [.SRC]PLAT.H
[.SRC]TERM.OBJ     : [.SRC]TERM.C     [.SRC]TERM.H  [.SRC]PLAT.H
[.SRC]PLAT_VMS.OBJ : [.SRC]PLAT_VMS.C [.SRC]PLAT.H
[.SRC]KEYCODE.OBJ  : [.SRC]KEYCODE.C  [.SRC]PLAT.H

CLEAN :
	IF F$SEARCH("[.SRC]*.OBJ") .NES. "" THEN DELETE/NOLOG [.SRC]*.OBJ;*
	IF F$SEARCH("*.EXE") .NES. "" THEN DELETE/NOLOG *.EXE;*
