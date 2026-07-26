$ ! KITINSTAL.COM  -  VMSINSTAL install procedure for Terminal Minesweeper V1.0
$ !
$ ! Invoked by:  @SYS$UPDATE:VMSINSTAL MINES010 device:[dir-holding-the-saveset]
$ !
$ ! VMSINSTAL restores save set A into VMI$KWD and then calls this procedure
$ ! once per phase, with the phase name in P1.  Only VMI$_INSTALL is supported.
$ !
$ IF P1 .EQS. "VMI$_INSTALL" THEN GOTO INSTALL
$ EXIT VMI$_UNSUPPORTED
$ !
$ INSTALL:
$ !
$ ! Plain COPY rather than the VMI$CALLBACK PROVIDE_IMAGE / PROVIDE_FILE
$ ! callbacks.  The callbacks are finicky across VMS versions -- spurious
$ ! %VMSINSTAL-W-NOFILE warnings and deferred-move failures -- and this works.
$ !
$ ! VMI$ROOT:[SYSEXE] is SYS$SYSTEM:, VMI$ROOT:[SYSMGR] is SYS$MANAGER:.
$ !
$ COPY/PROTECTION=(S:RWED,O:RWED,G:RE,W:RE) -
      VMI$KWD:MINES.EXE          VMI$ROOT:[SYSEXE]MINES.EXE
$ COPY/PROTECTION=(S:RWED,O:RWED,G:RE,W:RE) -
      VMI$KWD:MINEKEY.EXE        VMI$ROOT:[SYSEXE]MINEKEY.EXE
$ COPY/PROTECTION=(S:RWED,O:RWED,G:RE,W:RE) -
      VMI$KWD:MINES$STARTUP.COM  VMI$ROOT:[SYSMGR]MINES$STARTUP.COM
$ !
$ WRITE SYS$OUTPUT ""
$ WRITE SYS$OUTPUT "  Terminal Minesweeper V1.0 installed in SYS$SYSTEM:."
$ WRITE SYS$OUTPUT ""
$ WRITE SYS$OUTPUT "  Enable the commands with:  $ @SYS$MANAGER:MINES$STARTUP"
$ WRITE SYS$OUTPUT "  (add that line to SYS$MANAGER:SYLOGIN.COM for all users,"
$ WRITE SYS$OUTPUT "   or to your own LOGIN.COM.)"
$ WRITE SYS$OUTPUT ""
$ WRITE SYS$OUTPUT "  Then:   $ MINES        to play"
$ WRITE SYS$OUTPUT "          $ MINEKEY      to report what your keys send,"
$ WRITE SYS$OUTPUT "                         if the arrow keys misbehave"
$ WRITE SYS$OUTPUT ""
$ WRITE SYS$OUTPUT "  Needs an 80x24 VT100 or better."
$ WRITE SYS$OUTPUT ""
$ EXIT VMI$_SUCCESS
