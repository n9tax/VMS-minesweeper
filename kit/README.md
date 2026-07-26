# The OpenVMS installation kit

This directory builds `MINES010.A`, a BACKUP save set that VMSINSTAL can
install. Everything here runs on the VAX, not on a development machine.

## Building the kit

```
$ SET DEFAULT disk:[...MINESWEEPER-VMS]
$ @BUILD                        ! produces MINES.EXE and MINEKEY.EXE
$ SET DEFAULT [.KIT]
$ @MAKE_KIT                     ! produces MINES010.A
```

## Installing it

```
$ @SYS$UPDATE:VMSINSTAL MINES010 disk:[...MINESWEEPER-VMS.KIT]
$ @SYS$MANAGER:MINES$STARTUP
$ MINES
```

`%VMSINSTAL-W-ACTIVE, processes still active` is normal — answer `YES`.

## What is in the kit, and what is not

| File | Goes to | In the save set |
|---|---|---|
| `KITINSTAL.COM` | — (VMSINSTAL runs it from `VMI$KWD:`) | yes |
| `MINES$STARTUP.COM` | `SYS$MANAGER:` | yes |
| `MINES.EXE` | `SYS$SYSTEM:` | yes |
| `MINEKEY.EXE` | `SYS$SYSTEM:` | yes |
| `RELEASE_NOTES.TXT` | nowhere — documentation only | **no** |
| `MAKE_KIT.COM` | nowhere — it builds the kit | no |

## Three things that will bite you if changed

These are not stylistic preferences. Each one cost someone a debugging session,
and the details are in `VMS_dev_notes/VMSINSTAL_KIT_HOWTO.md`.

1. **`/SAVE_SET/BLOCK_SIZE=2048` in `MAKE_KIT.COM`.** BACKUP's disk default is
   32256, which makes VMSINSTAL misframe the save set; it fails at restore with
   `INVBLKSIZE` or a CRC error.

2. **Plain `COPY` in `KITINSTAL.COM`, not `VMI$CALLBACK PROVIDE_IMAGE`.** The
   callbacks behave differently across VMS versions and produce spurious
   `%VMSINSTAL-W-NOFILE` warnings and deferred-move failures.

3. **No `*.RELEASE_NOTES` file inside the save set.** VMSINSTAL detects one,
   moves it, and then its deferred cleanup tries `[SYSHLP]*.RELEASE_NOTES`
   again and dies with `%RMS-F-WLD, invalid wildcard operation`. That is why the
   notes here are `RELEASE_NOTES.TXT` and are left out of the `BACKUP` command.

## Version numbering

`MINES010` is facility `MINES`, version `010`, meaning V1.0. A version bump has
to touch three places, which are easy to leave inconsistent:

- `KIT` in `MAKE_KIT.COM`
- the banner text in `KITINSTAL.COM`
- `VERSION` in `src/main.c` (shown on the splash screen)

## Transferring the kit to the VAX

Send `MINES010.A` in **binary/image** mode. If a transferred file will not
restore or an image will not run, its VMS record attributes were lost on the
way; put them back with:

```
$ SET FILE/ATTRIBUTES=(RFM:FIX,MRS:512,LRL:512,RAT:NONE) MINES010.A
```
