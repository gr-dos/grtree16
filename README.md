# grtree16

GR-Tree (`GRTREE.EXE`) is a small, keyboard-driven file manager for
16-bit MS-DOS, in the manner of XTreeGold: a directory tree, a file
window, single-key commands, tagging, a text viewer and a hex editor.
It is an independent program for [GR-DOS](https://github.com/gr-dos),
written from scratch in C with
[libc16](https://github.com/gr-dos/libc16). It shares no code with
XTree and does not try to match it key for key.

`grtree.exe` is a small-model, real-mode executable of about 39 KB that
uses 8086 instructions only, so it runs on an 8088, an 8086 or a NEC V20
as well as anything later. It needs DOS 2.0 and an 80-column text
display (MDA, Hercules, CGA, EGA or VGA). With 122 KB of free
conventional memory it has its full file list, and with 138 KB its
cache of directories as well; it starts with as little as 64 KB, and
uses no EMS or XMS.

## Usage

    grtree [OPTION]... [DIRECTORY]

    grtree              starts in the current directory
    grtree D:\WORK      starts in D:\WORK
    grtree --mono       monochrome display on a colour adapter (-m)
    grtree --cache=KB   memory for the directory cache, 0 (none) to 63
    grtree --help       show help (also -h, -?, /?)
    grtree --version    show version

The exit code is 0 after a normal quit, 1 for a bad option, operand or
`GRTREE_CACHE`, or too little memory, and 2 for a bad keystroke script.

## The display

    row 0        the path of the directory at the cursor, and at the
                 right DOS's date and time: 12-03-26  4:39:47 am
    rows 1-21    left: the directory tree above a small file window,
                 or, after Enter, the file window alone;
                 right: the filespec; the disk and its free bytes;
                 and the directory's figures (below)
    rows 22-24   the commands for the window you are in, or a prompt

The clock runs while GR-Tree waits for a key, in both windows and under
a prompt, and only the characters that change are written. DOS is
asked the time when the next second is due, at most once a timer tick,
and twice a second while the time does not change (a clock that has
stopped, or was set back); otherwise looking at the clock is one read
of the BIOS's tick count. A path too
long for the 51 columns before it keeps its drive and its end, as in
`C:\...\DEEP\DIR`. The version is on the `F1` screen.

A file line is laid out as XTreeGold's:

    XTG_ZIP3.XTP   15,349 .a.. 10-27-93  6:35:36 pm
    XTLINK  .COM   29,704 .a..  2-12-93 10:19:04 am
    msdos   .sys   37,394 rash  4-09-91  5:00:00 am
    README  .       1,234 ....  1-01-00 12:00:00 am

- The name's stem is in 8 columns, then a dot, then the extension in
  3, so the extensions are under each other; a name without an
  extension has the dot alone. This is only how the name is shown:
  commands and prompts use the name as DOS has it.
- A hidden or system file is shown in lower case.
- A tagged file has a diamond after its name, in a column of its own.
- The size has the eight columns after that, tagged or not, and is
  shown as XTreeGold 3.01 shows it: `999,999`, then `1234,567` with
  the one separator there is room for, then `12345678`.
- From 100,000,000 bytes XTreeGold shows `########`. GR-Tree shows the
  size in units of 1024 with a `K` instead, `97,656K`, and without the
  separator from 1,024,000,000 bytes, `1000000K`. Sorting, the panel's
  figures and the commands use the bytes, whatever the column shows.
- The attributes are read-only, archive, system and hidden, in that
  order: a letter for one that is set, a dot for one that is not.
- The date is month-day-year, the time has seconds and `am` or `pm`,
  and neither the month nor the hour has a zero before it.

In the tree, `+` marks a directory that has not been opened and `-` one
that has.

The right-hand panel has XTreeGold's three sections:

    FILE  *.TXT             the filespec
    --------------------
    DISK  C:LABEL           the drive and its label
     Available
      Bytes   1,192,960     free on the disk
    --------------------
    DIRECTORY Stats         of the directory at the cursor:
     Total                  all its files,
      Files          10
      Bytes     172,674
     Matching               the ones the filespec shows,
      Files           6
      Bytes      48,756
     Tagged                 and the ones tagged
      Files           2
      Bytes      16,583
     Current File           the file at the cursor, or in the tree
      hid     .txt          Current Directory and its name,
      Bytes           1     with the bytes of its files

- The figures are of the directory at the cursor in the tree as well.
  XTreeGold shows `DISK Statistics` there, of every directory it has
  read; GR-Tree reads one directory at a time and has no such totals.
- The free space is in bytes up to 999,999,999, and above that in
  units of 1024 with a `K`, as is any figure too wide for its column.
- A `+` after a count of files says the directory has more than the
  list holds: the figures are then of the files read.
- The sort order is not in the panel, as it is not in XTreeGold's: the
  command line shows it, as `Sort:name`, `ext`, `size` or `date`.
- Moving the cursor in the file window writes only the last two lines.

### Colours

On a colour display the colours are XTreeGold's defaults, read from
its own screen:

| What | Colour | Attribute |
|---|---|---|
| everything | on blue | 1xh |
| the frame, the panel's labels, the top line, the words of the commands and of questions | bright cyan | 1Bh |
| directories and files, the panel's values, the keys of the commands, what you type, the text in the viewers and editors | bright white | 1Fh |
| the directory or file the cursor is on, and the byte in the hex display | black on light grey | 70h |

- A tagged file has its mark and no colour of its own, with or
  without the cursor on it: XTreeGold shows it so.
- The cursor's bar on a file covers its columns, name to time, and not
  the blank columns beside the panel.
- `--mono`, a monochrome adapter and any colour mode but 80x25 colour
  text (mode 3) get normal, bright and reverse instead.
- On leaving, and while a command runs, the screen is DOS's light grey
  on black.

## Keys

Letters work in either case. `F1` shows this list in the program.

### In the tree

| Key | Does |
|---|---|
| Up, Down, PgUp, PgDn, Home, End | move |
| Right, `+` | open the branch: read the directory's subdirectories |
| Left, `-` | close the branch, or go to the parent |
| Enter, Tab | go to the file window |
| `M` | make a directory in this one |
| `D` | remove this directory, which must be empty |
| `R` | rename this directory |
| `F5` | read this branch from the disk again |

### In the file window

| Key | Does |
|---|---|
| Up, Down, PgUp, PgDn, Home, End | move |
| Enter, Tab, Esc | go back to the tree |
| Space | tag or untag the file and go down |
| `T`, `U` | tag, untag the file and go down |
| `W` | tag the files matching a wildcard |
| `C`, `M` | copy, move the file to a directory or a new name |
| `D` | delete the file |
| `R` | rename the file |
| `A` | change attributes: `+R`, `-A +H`, ...: a sign, then any of `R` `A` `S` `H` (read-only, archive, system, hidden, as the list shows them), typed in any order |
| `V` | view the file: text as text, any other file in hex |
| `E` | edit the file: text in the text editor, any other file in hex |
| `F3`, `F4` | view, edit with an external program if one is set (below) |
| `F5` | read the directory again |
| Ctrl+`C`, Ctrl+`M`, Ctrl+`D`, Ctrl+`A` | copy, move, delete, change the attributes of every tagged file |
| Ctrl+`T`, Ctrl+`U` | tag, untag every file shown |
| Ctrl+`W` | untag the files matching a wildcard |

The three rows at the bottom show the commands, as XTreeGold's do:

- With no modifier key held, the ordinary commands of the tree or the
  file window, and the sort order beside `Sort`.
- While Ctrl is held, the Ctrl commands instead (`CTRL FILE`). The
  tree has none, and its row says so (`CTRL DIR`).
- While Alt is held, `ALT FILE` or `ALT DIR` and that there are no Alt
  commands: GR-Tree has none, and the rows do not show any that would
  do nothing.
- While both are held, the program's name and version, which is what
  XTreeGold shows.

The rows change when the key goes down and change back when it comes
up, without another key being pressed. GR-Tree reads the BIOS's shift
flags (0040:0017) each time it looks for a key and when the timer
ticks, at most a tick (55 ms) later, and draws the three rows again
only when the flags have changed. The rows are left alone while a
prompt has them and in the viewers and editors. Each row is written
once, with its new text and the blanks after it, and not cleared
first, so nothing shows between on a slow adapter.

### In both

| Key | Does |
|---|---|
| `F` | filespec: which files to show, such as `*.TXT` |
| `S` | sort by name, extension, size (largest first) or date (newest first) |
| `L` | log another drive |
| `X` | run a program, a batch file or a DOS command in this directory |
| `Q` | quit |

### Copy and move

The destination is a directory, or for one file a new name. It is taken
from the directory you are in, not DOS's current one: `BAK`, `..\OLD`,
`\TMP` and `A:\` all work. Tagged files need an existing directory. A
copy keeps the file's time and attributes. A move on the same drive is
a rename; to another drive it is a copy, then a delete.

Nothing is destroyed without a question:

- Deleting asks first, and asks again for a read-only file. A
  read-only file that then cannot be deleted is made read-only again.
- Copying or moving onto an existing file asks whether to replace it
  (Yes, No, All, or Esc to stop); a read-only file is never replaced.
- A file is never copied or moved onto itself, also when the
  destination is the same file under another name (`SUBST`, `JOIN`,
  `ASSIGN`; DOS 3.0 and later, which has them). A DOS device (`NUL`,
  `CON`, `PRN`, `AUX`, `COM1`, `LPT1` and so on, with any directory or
  extension, as `NUL.TXT`) is refused as a destination and as a new
  name.
- A file being replaced stays as it is until its replacement is whole.
  A copy is written to a temporary file in the destination directory,
  `~GRTnnn.$$$`, given the source's time and attributes, and checked to
  be the source's length once closed. The temporary file is created as
  a new file (DOS 3.0 and later in one call, INT 21h 5Bh), so a file
  that already has such a name is passed over, never written over;
  if DOS cannot say whether a name is free, the copy fails instead.
  Then the existing file is renamed
  aside, also to a `~GRTnnn.$$$`, the new one is renamed into place,
  and the old one is deleted. A move deletes its source only after all
  of that, and a move on one drive sets the existing file aside in the
  same way before renaming the source.
- If any step fails, for example on a full disk, the steps before it
  are undone: the unfinished copy is removed and the existing file is
  renamed back. Should that fail too, GR-Tree says which
  `~GRTnnn.$$$` file holds the old contents and leaves it on the disk.
- Replacing a file therefore needs room for both the old and the new
  one until the copy is complete.
- A DOS error stops that one file with a message. With tagged files
  GR-Tree then asks whether to go on with the rest. Esc between files
  stops a tagged run.
- A drive with no disk in it, or a write-protected disk, gives a
  message in the prompt rows rather than DOS's "Abort, Retry, Fail?"
  (DOS 3.0 and later).

### Tags

Tags belong to the file list in memory, which is one directory's. They
last until you move to another directory or the directory is read again
(`F`, `F5`, running a program). Copying, renaming, deleting and sorting
keep them.

### The directory cache

A directory is read from the disk when it is first shown. GR-Tree keeps
what it read, so going up the tree and back down, changing the filespec
or the sort order, and opening the branch of a directory already shown
do not read the disk again. Nothing is read ahead: there is no scan of
the whole disk.

- The cache is 16 KB taken from DOS, which holds about 700 files and
  subdirectories in all: each takes 23 bytes, and each directory 10
  more and its name. `--cache=KB` or `SET GRTREE_CACHE=KB` gives
  another size, from 1 to 63, or 0 for no cache; the option wins. The
  size is all the cache takes, DOS's 16 bytes for the block included.
- When a directory does not fit, the ones shown longest ago are
  dropped until it does. A directory too large for the whole cache
  (more than about 700 entries at 16 KB) is shown as always and read
  from the disk each time; it drops nothing.
- The file list and the copy buffer come first. If DOS has less than
  the cache's size left after them, the cache is what is left, and
  with under 2 KB left there is none: every directory is then read
  each time, as before. `F1` shows the directories and bytes held.
- A command that changes a directory drops what is kept of it: copy
  and move for the destination (and move for the source), delete,
  rename, attributes, a saved hex edit, and making, renaming or
  removing a directory, which also drops the directories below it.
  A directory is known by DOS's own name for it (INT 21h 60h), so one
  reached by two names (`SUBST`) is kept once, and a change through
  either name drops it. On DOS 2, which has no such names, any change
  empties the cache.
- `F5` reads from the disk whatever is kept: the directory in the file
  window, the directory and all below it in the tree.
- Running a program (`X`, `F3`, `F4`) empties the cache, and its memory
  goes back to DOS while the program runs.
- Only fixed disks are cached. DOS cannot say that a floppy was changed
  without reading it, so drives whose disk can be changed (INT 21h
  4408h; on DOS 2, `A:` and `B:`) are read every time, and so are
  network drives, which other machines change. A drive `JOIN`ed into a
  directory of a fixed disk is taken for part of that disk: press `F5`
  after changing its disk.
- GR-Tree does not see what another program changes while it runs (a
  TSR, another task under a multitasker). `F5` reads the directory
  again.

Tags are not kept: a directory shown again from the cache has none, as
when it is read from the disk.

### Viewing and hex editing

`V` shows a text file as text: lines wrap at 80 columns, tabs go to
every eighth column. A binary file it shows in hex, with offsets, the
bytes and their characters, as the hex editor does. `H` changes to hex
and `T` to text, whichever the file was taken for.

- A file is binary if one of its first 1,024 bytes is a control
  character that text does not have: anything below 20h but backspace,
  tab, line feed, form feed, carriage return, the end-of-file mark
  (1Ah) and escape, or 7Fh. Its name does not matter. An empty file is
  text, and so is one whose first binary byte comes later: press `H`.
- Nothing can be changed in a file opened with `V`; the file is only
  ever opened for reading.
- The hex display there is a viewer, as the text one is, and has no
  cursor: no byte is picked out, and the top line has the offset of
  the first row shown. Up and Down move the display one row of 16
  bytes, PgUp and PgDn a page less a row (20 rows), Home and End go
  to the first and the last page, and `G` (or `F5`) asks for an
  offset and brings its row to the top. Left and Right do nothing.
  The last page ends with the file's last row, so nothing moves the
  display past it, and a file that fits the page does not move. A
  cursor on a byte, moved byte by byte, is the hex editor's: `E`.

`E` opens a text file in the text editor (below) and any other file in
the hex editor; text is told from binary as `V` tells it, by the
file's first bytes and not its name.

In the hex editor, type hex digits to overwrite bytes; Tab moves
to the text column, where what you type overwrites bytes as characters.
`G` (or `F5`, also while editing) goes to an offset. Editing only
overwrites: bytes are not inserted or removed, and the file's length
does not change. Nothing reaches the file until you save with `F2`, or
answer Yes when Esc asks; No discards the changes.

A part of the file that DOS cannot read is shown as `??`, with a
message, and those bytes cannot be changed. If a save fails after some
bytes were written, GR-Tree writes back the bytes they replaced, so the
file is as it was and the changes are still there to save again or
discard. If that fails as well, the file holds part of the changes: the
title says `partly saved`, and Esc then offers to try saving again or
to leave the file as it now is, not to discard, since the bytes written
cannot be taken back.

Neither holds the file in memory, so files larger than conventional
memory can be viewed and edited. Up to 800 changed bytes are held
between saves; after that GR-Tree asks you to save before changing
more. A read-only file is not edited.

### Editing text

`E` on a text file opens it in a full-screen editor: 23 lines of the
file, with the line and column at the top.

| Key | Does |
|---|---|
| Arrows, PgUp, PgDn | move |
| Home, End | the start, the end of the line |
| Ctrl+PgUp, Ctrl+PgDn (or Ctrl+Home, Ctrl+End) | the start, the end of the file |
| a character, Tab | is inserted at the cursor |
| Enter | breaks the line |
| Backspace, Del | delete the character before, at the cursor; at the start or the end of a line they join it to its neighbour |
| Ctrl+`Y` | deletes the line |
| `F2` | saves |
| Esc | leaves; with changes not saved it asks whether to save them, discard them or go on |

- Typing inserts; there is no overwrite mode, search, or copying of
  text. A line longer than the screen is not wrapped: the display moves
  sideways with the cursor. Tabs go to every eighth column.
- A line may be as wide as its tabs make it: columns are counted past
  65,535 (a file of tabs that fits the editor is 524,160 columns
  wide), and the bytes of such a line are not changed to show it.
- The file's bytes are kept as they are. A line ends at a line feed,
  with or without a carriage return before it, and each line keeps the
  ending it had; Enter puts in both. An end-of-file mark (1Ah) is an
  ordinary character. Opening a file and leaving it does not write it,
  and saving it unchanged writes the same bytes.
- The whole file is in memory, in a block taken from DOS while the
  editor is open: what DOS has to spare, at most 64 KB less the 1 KB
  kept to type into. If that is not enough, the directory cache gives
  up its memory first and starts empty afterwards. A text file that
  still does not fit (more than about 60 KB, or less with little
  memory free) opens in the hex editor after a message, and so does
  any file when DOS has nothing to spare. When the memory is full, the
  editor says so and takes no more characters.
- A save writes the text to a new file in the same directory,
  `~GRTnnn.$$$`, and only when that is whole sets the old file aside,
  renames the new one into its place and deletes the old one, as a
  copy onto an existing file does. The new file counts as whole only
  when, closed and opened again, it has the length of the text, as a
  copy is checked. If a step fails the file is as it was and the
  changes are still there to save again. Saving therefore needs room
  on the disk for both.
- If the new file cannot be renamed into place and the old one cannot
  be renamed back either, the old file is whole under its `~GRTnnn.$$$`
  name, which the editor shows, and no file has the file's name. The
  editor says that, not that the file is as it was; the changes stay
  in the editor, and a later save writes them under the file's name.
- Enter needs room for both bytes of the line end; with less, nothing
  is inserted. The saved file keeps its hidden and
  system attributes and has the archive attribute set.
- After a save the panel's available bytes are read from the disk
  again, since the file may have grown or shrunk, or a failed save
  may have left a file. Not after the hex editor, which does not
  change a file's length, nor when nothing was written.
- A read-only file is not opened.
- `F4` opens the same editors when `GRTREE_EDIT` is not set.

### Running programs

`X` asks for a command, starting with the file's name if it is a
`.COM`, `.EXE` or `.BAT`; add arguments, or type any DOS command. It
runs through the command processor (`COMSPEC`) in the directory you are
in. Afterwards GR-Tree waits for a key, then shows the tree and the
file window as they were, with the directory's files read again.

While the command runs GR-Tree gives its file list, buffers and cache
back to DOS and keeps about 57 KB (its code, the tree and the stack), so the
program gets the rest of conventional memory. Directories the command
made or removed appear in the tree after `F5` on their parent.

### External viewer and editor

GR-Tree needs no other program. If you have a text viewer or editor,
such as [less16](https://github.com/gr-dos/less16) or tico16, name
them in the environment and `F3` and `F4` run them on the file at the
cursor:

    SET GRTREE_VIEW=LESS
    SET GRTREE_EDIT=TICO

Without the variables `F3` and `F4` do what `V` and `E` do.

## Limits

- The tree is read as you open it: logging a drive reads only its root.
  It holds 500 directories; opening a branch that does not fit is
  refused until you close another.
- The file window holds one directory, up to 2,000 files (fewer if
  memory is short). A directory with more is shown as far as the list
  goes, with a `+` after the counts; narrow it with `F`.
- Memory: about 57 KB for the program, plus up to 46 KB for the file
  list, 16 KB for the copy and view buffer and 16 KB for the directory
  cache, taken from DOS at the start. With less than 64 KB free the
  buffer is 4 KB and the list is what fits, down to 6 KB in all, and
  the cache gets only what the other two leave; `F1` shows what was
  given.
- Paths are DOS's: 66 characters for a directory. Deeper directories
  are left out of the tree.
- The display is written to directly. On an original CGA this shows
  "snow" while the screen changes.
- On DOS 2.x a critical error still gets DOS's own prompt.
- GR-Tree is made for DOS on its own, in real mode. While it waits for
  a key it halts the processor (`HLT`) until the next interrupt, the
  timer's or the keyboard's, to keep the header's clock going. That is
  an 8086 instruction and right on any PC, but a DOS multitasker or a
  virtual-8086 environment (a task switcher, a memory manager's or
  another system's DOS session) may intercept it or treat it
  differently, and those configurations have not been tested: there
  GR-Tree may work, or may be slow to answer keys or to move its
  clock, and none of that is promised. The tests under DOSBox-X and on
  GR-DOS in QEMU pass. If it does not behave in such an environment,
  use a file manager made for it.
- Not in this version: archives, file search, compare, file
  associations, and swapping the program out to disk or EMS when
  running a command.

## Scripts

`--keys=FILE` reads the keystrokes from a text file instead of the
keyboard, and quits when the file ends. This is how the tests drive the
program; it also serves for unattended use.

- A character is the key that types it. Line ends are skipped.
- `{NAME}` is a key with no character: `{UP}` `{DOWN}` `{LEFT}`
  `{RIGHT}` `{HOME}` `{END}` `{PGUP}` `{PGDN}` `{INS}` `{DEL}`
  `{ENTER}` `{ESC}` `{TAB}` `{BS}` `{SPACE}` `{F1}` to `{F10}`,
  `{^C}` for Ctrl+C (any letter), and `{LB}` for a left brace.
- `{SNAP file}` is not a key: it writes the text of the screen to the
  file, 25 lines.
- `{ATTR file}` is not a key: it writes the colours of the screen to
  the file, 25 lines of two hex digits for each of the 80 cells.
- `{WAIT n}` is not a key: it waits n seconds, up to 3600, as the
  keyboard is waited for, so the clock goes on.
- `{MOD CTRL}`, `{MOD ALT}`, `{MOD BOTH}` and `{MOD NONE}` are not
  keys: they say which modifier keys are held from then on, for the
  command rows. They do not change the keys that follow: Ctrl+C is
  still `{^C}`.
- `{IDLE n}` is not a key: it looks for a key n times at once, up to
  60000, without waiting, as a program that is kept busy does.
- `{FAULT name nth count}` and `{CALLS name file}` are only in the
  test build (see Tests).

For example, to delete every `.BAK` file in `C:\WORK`:

    GRTREE --keys=DELBAK.TXT C:\WORK

with `DELBAK.TXT` holding

    {ENTER}w{BS}{BS}{BS}*.BAK{ENTER}{^D}y

An unknown `{NAME}` ends the program with exit code 2.

## Building

`grtree.exe` links [libc16](https://github.com/gr-dos/libc16), a C
runtime for small-model DOS programs, instead of Open Watcom's own, and
is built with the Open Watcom toolchain that libc16 pins. By default
`make` runs `scripts/fetch-libc16`, which downloads the libc16 release
pinned in that script (`libc16-VERSION.zip`), checks it against the
SHA-256 written there before unpacking it, and unpacks it into
`build/libc16`. The release's `tools/fetch-watcom` then fetches the
Open Watcom snapshot libc16 was built with into `build/tools`, also
checked by SHA-256. This needs `curl`, `unzip`, `sha256sum` and `xz`.
To move to a newer libc16, set `version` and `sha256` in
`scripts/fetch-libc16` to the new release's (its `.sha256` asset), both
in the same change.

    make                         # fetches libc16 if needed, builds grtree.exe
    make LIBC16_ROOT=../libc16   # or use a built local libc16 checkout
    make test                    # all of the three below
    make unit                    # host unit tests only
    make dostest                 # tests/run.sh under DOSBox-X only
    make grdostest               # tests/grdos.sh on GR-DOS in QEMU only
    make clean

Everything is built and tested on a Linux host. The build is
reproducible: the same sources, libc16 and Open Watcom give a
byte-identical `grtree.exe`, which CI checks.

## Tests

- **Host unit tests** (`tests/test_util.c`, a C99 compiler, `HOSTCC`):
  wildcard matching as DOS does it, the number, date and attribute
  formats, parsing of hex offsets, attribute changes and names, and
  DOS device names.
- **DOSBox-X** (`tests/run.sh`, `dosbox-x`, mtools): each step runs
  `grtree.exe` with a keystroke script, then the host checks the
  screens it saved and what happened to the disks: a host directory as
  `C:` and a 1.44 MB FAT12 image as `A:`. Covered: moving in the tree
  and opening and closing branches; sort orders and the filespec;
  tagging one, all and by wildcard; copy and move to a name, a
  directory and another drive, with the file's time kept; replacing an
  existing file or not; what is refused (the same file, a missing
  directory, wildcards); delete with its questions, read-only files
  and tagged files; rename; attributes checked on the image; making,
  renaming and removing directories; running a DOS command, a program
  (GR-Tree itself, which needs the memory to have been given back) and
  a batch file, and the current directory afterwards; the text viewer
  on a 276 KB file and a wrapped line; hex edits in hex and text, saved
  and discarded, at the last byte, and at 1 MB in a 1.5 MB file,
  compared byte for byte with the expected file; a read-only file; a
  directory of 2,100 files and one of 520 subdirectories, both more
  than the lists hold; a copy that fills the floppy and leaves nothing
  behind; drives that do not exist; and the external viewer and editor.
- **Failures** (also `tests/run.sh`): no disk in an emulator makes a
  write, a close or a rename fail on demand, so these steps run a test
  build, `build/grtreef.exe`, compiled with `-DFAULTS`. In it
  `{FAULT name nth count}` in the keystrokes makes the nth DOS call of
  that kind from then on fail, and the `count - 1` after it; the names
  are `open creat read short write close seek rename unlink gettime
  settime getattr setattr alloc lookup miss olddos find lost clock free`
  and `menu`, which fails nothing and counts the command rows written
  (`src/dosx.c`). `GRTREE_FAULT` in the
  environment arms one before the program starts. The test build
  prints `with fault injection` after its version and is not released.
  Covered: a copy onto an existing file failing at each step (create,
  read, write, close, time, attributes, the length check, setting the
  old file aside, the rename into place) and on a full disk, with the
  existing file and the source compared afterwards and no temporary
  file left; a move on one drive whose rename fails; a move to another
  drive failing at each step, including deleting the source; each of
  those when undoing fails too, where the old contents must be in the
  file the message names; temporary names that files already have,
  which must be left alone, also by the DOS 2 way of creating them and
  when DOS cannot say whether a name is free; a read-only file whose
  deletion fails, by `D` and as the source of a move, which keeps all
  its attributes, and the message when they cannot be put back; the viewer when the length or the text cannot
  be read; the hex editor on a page that is not read or half read,
  where only read bytes may change; a save that fails after the first
  write and is undone, then discarded or saved again; one that cannot
  be undone, then left or saved again; and a file that cannot be opened
  again after a save.
- **The directory cache** (also `tests/run.sh`, the test build): the
  `find` fault makes every reading of a directory fail, so a directory
  that is still shown was not read. Covered: two directories shown in
  turn, then again with no reading, in another sort order and with
  another filespec, and a branch opened from what is kept, while a
  directory not shown before fails; the bytes each listing takes;
  copy, move, delete, rename and a saved hex edit, and making,
  renaming and removing directories, each followed by leaving and
  coming back; `F5` in the file window and in the tree, and a command
  that writes into a cached directory; the floppy, which is never
  kept; a 1 KB cache, in which the listing used longest ago makes way
  and a directory too large is shown, not kept, and drops nothing; no
  cache by `--cache=0` and by `GRTREE_CACHE`, a bad size, and a bad
  size in the variable passed over when the option gives one; and no
  memory for it, at the start and after a command. Not covered: a
  directory under two names on a fixed disk, since DOSBox-X has no
  `SUBST` and the GR-DOS test has only floppies.
- **The clock** (unit tests and `tests/run.sh`): the format at every
  hour that matters to a 12-hour clock, and the shortening of a long
  path, on the host; under DOSBox-X, with DOS's time set to just
  before noon and just before midnight and `{WAIT 6}` in the
  keystrokes, the header before and after in the tree and in the file
  window, with the next day's date after midnight; the help screen
  without it; and a 63-character path, which stops a column short of
  the clock. When DOS is asked the time is a rule of three tick
  counts, tested on the host: not within a second of a change, once a
  tick while the second is due, every ninth tick after that, never
  twice in a tick, across the wrap of the count. In the test build
  `{FAULT clock 1 60000}` stops the clock at 1 January 1980 and
  `{CALLS clock file}` writes how often it has been asked: 4 to 14
  times in four seconds, and at most 3 times in 500 looks made at once
  with `{IDLE 500}`.
- **The file list's columns** (unit tests and `tests/run.sh`): on the
  floppy image, where attributes are real, a directory of ten files
  with short and full stems, short, full and no extensions, each
  attribute alone and all four, and dates and times with one and two
  digits, each line compared with the one XTreeGold 3.01 shows for
  such a file; the same with two of them tagged, and in the small
  file window. On the host: sizes at each width the column allows.
  Files of 999,999 to 1,234,567,890 bytes, compared with XTreeGold's
  lines up to 99,999,999: untagged, all tagged and untagged again,
  with nothing but the mark's column changing; the tagged bytes in
  the panel; and their order sorted by size.
- **The right-hand panel** (`tests/run.sh`): on the floppy image, the
  filespec, the drive and label, the free bytes against what mtools
  says the image has, the lines between the sections, and total,
  matching and tagged figures with and without a filespec; the file at
  the cursor as it moves, and the directory in the tree; and the
  totals after a copy beside, and one onto, a file the filespec does
  not show.
- **Viewing binary files** (unit tests and `tests/run.sh`): which
  bytes text has; `V` on a file of every byte value, which opens in
  hex with no editing: the keys that edit do nothing, the display
  moves, goes to an offset and changes to text and back, and the file
  is byte for byte what it was; `V` on text with an escape, an
  end-of-file mark and line-drawing characters, and on an empty file,
  which open as text; and `H` from a text file, where `E` does not
  edit either. The hex display's moving: a row and a page at a time
  both ways, both ends, the last page ending with the file's last
  row, offsets inside and past the file, with the offset in the top
  line and the first and last rows shown checked each time; no cell
  in the cursor's colours; an empty file and one shorter than a page;
  and the hex editor's cursor on a byte, as before.
- **The text editor** (`tests/run.sh`): `E` on a binary file and on a
  text file too large for memory, which open in the hex editor; an
  empty file typed into and saved; a file opened and left, whose bytes
  and time are unchanged; a 100-character line, shown at its end and
  at its start; inserting, deleting, joining and breaking lines and
  deleting a line, with the file compared byte for byte afterwards and
  its new size in the list; bare line feeds kept; changes discarded;
  on the floppy image a hidden file, hidden after the save, and a
  read-only one, not opened; and, in the test build, a save failing
  when the new file is created, when it is written and when it is
  renamed into place, with the file as it was each time and no
  temporary file left; a save whose new file cannot be closed, opened
  again or measured, or is a byte short of the text; a temporary file
  that cannot be removed; a failed rename followed by a failed rename
  back, with the old file whole under the name shown and the text
  saved afterwards; and Enter with room for two bytes, one and none
  in a file that fills the editor's memory.
- **The colours** (`tests/run.sh`): the attributes of the screen,
  taken with `{ATTR file}`, in the tree, the file window, with a
  tagged file under the cursor and not, under a question, in the
  viewer, the help and with Ctrl held: no colour but the three, and
  the cells that have each; and with `--mono`, no attribute but
  normal, bright and reverse. What the adapter makes of the
  attributes, and the screen left on leaving, are for the eye:
  `docs/HARDWARE.md` step 2a.
- **The command rows** (`tests/run.sh`): in the tree and in the file
  window, the rows with no modifier, with Ctrl, with Alt and with both
  held, and after each is let go; a key pressed with Ctrl held;
  Ctrl+`T` and Ctrl+`U` with Ctrl held, which tag and untag every
  matching file, with and without a filespec, while the Ctrl rows
  stay and until Ctrl is let go, the tagged count and the marks
  counted each time; the same keys without the script saying Ctrl is
  held; a
  prompt and the viewer opened with a modifier held, whose rows are
  not drawn over, and the rows after each has gone. The script's
  `{MOD name}` stands for the keys, so the BIOS's own flags are read
  only on a real keyboard: `docs/HARDWARE.md` step 19a. In the test
  build the rows written are counted (`{CALLS menu file}`): three for
  each change of the modifier keys or of the window, none when
  nothing changed.
- **Wide lines in the text editor** (`tests/run.sh`): a line of 8,191
  tabs and sixteen characters, which end on both sides of column
  65,535, and one of 9,000 tabs: the column shown and the characters
  in view at the end of each, a column at a time across the boundary,
  a character typed there, Down and Up keeping the column, a short
  line bringing the display back, and the file saved with its tabs.
- **The room on the disk after an edit** (`tests/run.sh`, test
  build): on the floppy image, whose clusters are 512 bytes, a text
  file of 500 bytes grown to 520 and shrunk to 450 in the text editor,
  with the panel's available bytes a cluster fewer and back, against
  what mtools says the image has; the file viewed, and opened and left
  without a change, with the calls for the disk's room counted
  (`{CALLS free file}`) and none made; and a save after one that left
  the old file under another name, with both files counted.
- **Little memory** (also `tests/run.sh`): `build/hog.exe`
  (`tests/hog.c`) takes all of DOS's memory but what `grtree.exe`
  needs to load and a given amount more, then runs it. Covered: too
  little, which ends with exit status 1; 12 KB, which gives the 4 KB
  buffer and a list of about 300 files, with a directory of 2,100 cut
  short there and marked, a file tagged, a command run and the same
  memory taken again, and a 100 KB file copied whole, with no cache;
  and 80 KB, which gives the full list, the 16 KB buffer and the 16 KB
  cache. With a fault: the second
  block failing at the start, where the first must be given back, and
  after a command.
- **GR-DOS in QEMU** (`tests/grdos.sh`, `qemu-system-i386`, mtools):
  DOSBox-X's DOS is its own and has no `SUBST`. This boots the GR-DOS
  release pinned in `scripts/fetch-grdos` (checked by SHA-256) with a
  second floppy holding `grtree.exe` and the files, and `SUBST E:
  B:\T`. Covered, on that real kernel: copying and moving a file onto
  itself through the other name, refused with the file whole; a copy
  and a move between the two names of the one disk; replacing a file;
  and DOS device names as destinations and new names.

      make dostest DOSBOX=$PWD/tests/dosbox-8086

  runs the same suite with DOSBox-X emulating an 8086, where an
  instruction from a later CPU is an illegal opcode. CI runs both.
- **Real hardware**: [docs/HARDWARE.md](docs/HARDWARE.md) is a
  checklist for an XT-class PC or NEC V20. DOSBox-X never raises a
  critical error for its drives, so the empty-drive and write-protect
  cases are only on that list.

`make dostest` needs `dosbox-x` and mtools on the host, `make
grdostest` `qemu-system-i386`, mtools and `curl`. Set `KEEP=1` to keep
the work directory, `DOSBOX=` or `QEMU=` to use another emulator.

## Releases

The version is the one line in `VERSION`, DOS style (0.01, 0.02, ...
1.00), not semantic versioning; `grtree --version` prints

    grtree (dos-grtree16) 0.02

When a PR that changes `VERSION` is merged to `main`, the release
workflow builds and tests that merge commit, tags it `v<VERSION>` and
publishes a GitHub release with `grtree.exe`, `grtree.exe.sha256` and
`GRTREE.txt`, the `HELP GRTREE` topic for GR-DOS (`help/GRTREE.txt`).

`main` changes only through pull requests whose `test` check (from
`ci.yml`) has passed.

## Files

- `src/main.c`: the display's layout, the key commands, start and end
- `src/screen.c`: the text display, the keyboard and keystroke
  scripts, the prompts
- `src/tree.c`: the directory tree, read as it is opened
- `src/files.c`: the file list, its sort and tags, and the memory taken
  from DOS
- `src/ops.c`: copy, move, delete, rename, attributes, directories and
  running programs
- `src/view.c`: the text viewer and the hex viewer and editor
- `src/dosx.c`: DOS calls libc16 has no function for, the
  critical-error handler, and the test build's fault injection
- `src/util.c`, `src/util.h`: wildcards, formats and parsing, which
  need no DOS
- `src/grtree.h`: what the modules share
- `tests/test_util.c`: host unit tests
- `tests/run.sh`: DOS tests under DOSBox-X; `tests/dosbox-8086` runs
  DOSBox-X as an 8086
- `tests/hog.c`: runs a program with little memory free, for the tests
- `tests/grdos.sh`, `scripts/fetch-grdos`: tests on a GR-DOS kernel
  booted in QEMU, and the GR-DOS release they use
- `help/GRTREE.txt`: the `HELP GRTREE` topic for GR-DOS
- `docs/HARDWARE.md`: the real-hardware checklist
- `Makefile`, `scripts/fetch-libc16`: the build
- `VERSION`: the version, compiled in and printed by `--version`
- `.github/workflows/ci.yml`: build and test on PRs and pushes to `main`
- `.github/workflows/release.yml`: tag and release when `VERSION` changes

## License

MIT. See `LICENSE`.
