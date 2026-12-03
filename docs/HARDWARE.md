# grtree16: real-hardware checklist

For an XT-class PC (8088) or a NEC V20 machine, with MS-DOS 3.3 or
later or GR-DOS, a floppy drive and, if it has one, a hard disk or CF
card. The emulator tests cover the details; this checks what an
emulator cannot: the real display adapter and keyboard, speed, critical
errors and low memory, and what the directory cache saves on a real
disk. Run it on an 8088 or V20, a 286 and a 386 where there are any. It
has not been run yet for version 0.01.

## Prepare

1. Copy `GRTREE.EXE` from the release to the machine. Check it against
   `grtree.exe.sha256` on the host first.
2. Have a formatted floppy with a few files, a subdirectory, and room
   to spare; and a second floppy that is write-protected.
3. Note the DOS version (`VER`), the CPU and the display adapter.

## Steps

| # | Do | Expect |
| --- | --- | --- |
| 1 | `GRTREE --VERSION` | `grtree (dos-grtree16) VERSION`, ERRORLEVEL 0 |
| 2 | `GRTREE` on the hard disk | the path and, at the right of the top line, the date and time, ticking once a second; the tree of the root and the current directory, the frame drawn with line characters, the commands in the bottom rows; on MDA or Hercules, bright and inverse text instead of colours |
| 2a | On a colour display: look at the tree, Enter, tag a file, `D`, Esc, `V`, Esc, `Q` `Y` | bright cyan frame, labels and command words and bright white entries, values and command keys, all on blue; the cursor's entry black on light grey; no snow on a CGA; the DOS prompt afterwards light grey on black |
| 3 | Hold Down in a tree of twenty directories or more | the cursor keeps up; files appear when it rests |
| 3a | Watch the clock for a minute: idle, holding Down in the file window, and with a prompt open (`C`) | it keeps time in all three, nothing else on the screen flickers, and keys are taken as promptly as before; on a CGA, note any snow at each tick |
| 3b | `TIME 11:59:50`, then `GRTREE`; the same with `TIME 23:59:50` | `am` turns to `pm` at 12:00:00; at midnight `pm` turns to `am` and the date goes on a day |
| 4 | Right, Left, `+`, `-` on a directory with subdirectories | the branch opens and closes |
| 4a | On the hard disk, rest on a directory, then on the next, and go between the two a few times | the drive light comes on for each the first time only; afterwards the files appear at once. Note how long a first and a later showing of a directory of a few hundred files take |
| 4b | In a directory shown before: `S`, `F` `*.EXE`, and `+` if it has subdirectories | no disk access for any of them |
| 4c | `F5` on that directory | the disk is read |
| 4d | The same going between two directories of a floppy | the drive is read every time; change the floppy for another with a directory of the same name: the other disk's files are shown |
| 4e | `F1` after 4a; then `GRTREE --CACHE=0` and `F1` | `Cache:` with the directories and bytes held, of 16,368; then `Cache: off.` and the disk read every time in 4a |
| 5 | Enter, then PgDn and End in a directory of a few hundred files | the list scrolls without lag you would mind |
| 6 | `S` four times, `F` `*.EXE` | each sort order; then only the `.EXE` files |
| 7 | Tag three files, Ctrl+`C`, `A:\` | the three files on the floppy, same sizes and dates (`DIR A:`) |
| 8 | `C` onto a name that exists on the floppy | the question; No leaves the file, Yes replaces it |
| 9 | `L` `A` with the drive empty (door open) | after the drive gives up, a message in the bottom rows, no `Abort, Retry, Fail?`, and the old drive still shown |
| 10 | Copy a file to the write-protected floppy | "The disk is write-protected", nothing written |
| 11 | Copy files to the floppy until it is full | "The disk is full"; `DIR A:` shows no cut-short file and no `~GRTnnn.$$$` file |
| 11a | With the floppy nearly full, copy a large file onto a small one there and answer Yes | "The disk is full"; the small file is as it was (`COMP`), with no `~GRTnnn.$$$` file |
| 11b | `SUBST E: C:\DOS` (or any directory), then in that directory copy a file to `E:\` under its own name, and move it there | "Source and destination are the same file" both times; the file is unchanged |
| 11c | Copy a file to `NUL`, then to `PRN.TXT` | "The destination is a DOS device, not a file"; nothing printed |
| 12 | `D` on a file, then on a read-only file (`ATTRIB +R`) | one question, then two; No at either keeps the file |
| 13 | `V` on a text file larger than 64 KB; End, PgUp, Home | the last lines, then back; no long waits |
| 14 | `E` on a copy of a binary file: change a byte in hex and one in text, `F2`, Esc, Esc; then `FC /B` or `COMP` against the original | exactly those two bytes differ |
| 15 | `E`, change a byte, Esc, `N` | the file is unchanged |
| 15a | `E` on a copy of `AUTOEXEC.BAT` or another text file: type a line, delete one with Ctrl+`Y`, `F2`, Esc; `TYPE` the file | the text editor, not hex; typing keeps up with the keys; the file has exactly those changes |
| 15b | `E` on a text file of 30 KB or more: PgDn through it, Ctrl+PgDn, Ctrl+PgUp | note how long each takes on this machine |
| 15c | `E` on an `.EXE` file, and `V` on it | the hex editor, with a cursor on a byte; the hex display with no cursor and no editing |
| 15d | In `V` on a large `.EXE`: hold Down, hold PgDn to the end, End, Home | the display moves a row or a page at each key and keeps up; it stops with the file's last row at the bottom |
| 16 | `X` `MEM` (or `CHKDSK`) | free memory is about 57 KB, plus what the command processor run for the command takes, less than at the DOS prompt; a key returns to the same tree and file |
| 17 | `X` on a large program, for example an editor | it runs; GR-Tree returns with the directory shown again |
| 18 | `M`, `R`, `D` in the tree on a scratch directory | made, renamed, removed; `D` on a directory with files is refused |
| 19 | Ctrl+Break and Ctrl+`C` in the tree | nothing happens; the program does not end |
| 19a | In the tree and in the file window: hold Ctrl, let go; hold Alt, let go; hold both; either Ctrl and either Alt key | the bottom rows change to `CTRL ...`, `ALT ...` and the version as each goes down and back as it comes up, with no flicker elsewhere; Alt let go does not leave a menu or a stuck key |
| 20 | `Q`, `Y` | a clear screen, the DOS prompt in the directory you started from |
| 21 | Start with little memory free (from a shell inside another program, or after loading TSRs) | it starts with a shorter file list, which `F1` gives, or says "not enough memory" and returns |
| 22 | On a CGA: steps 2 to 5 | usable; note how much snow there is |

## Record

For each machine: the date, the machine and CPU, the display adapter,
the DOS version, the GR-Tree version, and the number of any step that
did not go as expected, with what happened.
