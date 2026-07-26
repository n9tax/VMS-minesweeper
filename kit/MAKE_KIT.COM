$ ! MAKE_KIT.COM  -  build the VMSINSTAL save set for Terminal Minesweeper.
$ !
$ ! Run this from the [.KIT] subdirectory, after building the images in the
$ ! parent directory:
$ !
$ !     $ SET DEFAULT disk:[...MINESWEEPER-VMS]
$ !     $ @BUILD
$ !     $ SET DEFAULT [.KIT]
$ !     $ @MAKE_KIT
$ !
$ ! Produces MINES010.A, which VMSINSTAL reads as facility MINES, version 010
$ ! (V1.0), save set .A.  Bumping the version means changing KIT here *and*
$ ! the version strings in KITINSTAL.COM and src/main.c.
$ !
$ ON ERROR THEN GOTO FAIL
$ SET NOON
$!
$ KIT = "MINES010"
$!
$ ! Bring the freshly built images in flat, so the save set holds them by bare
$ ! name and KITINSTAL.COM can find them in VMI$KWD:.
$ IF F$SEARCH("[-]MINES.EXE")   .EQS. "" THEN GOTO NOIMAGES
$ IF F$SEARCH("[-]MINEKEY.EXE") .EQS. "" THEN GOTO NOIMAGES
$ COPY [-]MINES.EXE   MINES.EXE
$ COPY [-]MINEKEY.EXE MINEKEY.EXE
$!
$ IF F$SEARCH("KITINSTAL.COM")     .EQS. "" THEN GOTO NOCONTROL
$ IF F$SEARCH("MINES$STARTUP.COM") .EQS. "" THEN GOTO NOCONTROL
$!
$ IF F$SEARCH("''KIT'.A") .NES. "" THEN DELETE 'KIT'.A;*
$ WRITE SYS$OUTPUT "Building save set ''KIT'.A ..."
$!
$ ! /BLOCK_SIZE=2048 is not optional.  BACKUP's disk default of 32256 makes
$ ! VMSINSTAL misframe the save set and fail at restore with INVBLKSIZE or a
$ ! CRC error.
$ BACKUP KITINSTAL.COM,MINES$STARTUP.COM,MINES.EXE,MINEKEY.EXE -
      'KIT'.A/SAVE_SET/BLOCK_SIZE=2048/LOG
$!
$ ! Keep the save set, drop the copies of the images.
$ DELETE MINES.EXE;*
$ DELETE MINEKEY.EXE;*
$!
$ WRITE SYS$OUTPUT ""
$ WRITE SYS$OUTPUT "Kit built:  ''F$ENVIRONMENT("DEFAULT")'''KIT'.A"
$ WRITE SYS$OUTPUT "Install:    $ @SYS$UPDATE:VMSINSTAL ''KIT' ''F$ENVIRONMENT("DEFAULT")'"
$ WRITE SYS$OUTPUT ""
$ WRITE SYS$OUTPUT "RELEASE_NOTES.TXT is deliberately not in the save set --"
$ WRITE SYS$OUTPUT "VMSINSTAL trips over a *.RELEASE_NOTES file inside one."
$ WRITE SYS$OUTPUT ""
$ EXIT
$!
$ NOIMAGES:
$ WRITE SYS$OUTPUT "*** Build the images first:  SET DEFAULT [-] then @BUILD ***"
$ EXIT
$!
$ NOCONTROL:
$ WRITE SYS$OUTPUT "*** KITINSTAL.COM / MINES$STARTUP.COM are not in this directory ***"
$ EXIT
$!
$ FAIL:
$ WRITE SYS$OUTPUT "*** KIT BUILD FAILED (status ''$STATUS') ***"
$ EXIT $STATUS
