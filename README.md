# grtree16

GR-Tree (`GRTREE.EXE`) is a small, keyboard-driven file manager for
16-bit MS-DOS, in the manner of XTreeGold: a directory tree, a file
window, single-key commands, tagging, a text viewer and a hex editor.
It is an independent program for [GR-DOS](https://github.com/gr-dos),
written from scratch in C with
[libc16](https://github.com/gr-dos/libc16). It shares no code with
XTree and does not try to match it key for key.

`grtree.exe` is a small-model, real-mode executable of about 27 KB that
uses 8086 instructions only, so it runs on an 8088, an 8086 or a NEC V20
as well as anything later. It needs DOS 2.0 and an 80-column text
display (MDA, Hercules, CGA, EGA or VGA). With 110 KB of free
conventional memory it has its full file list; it starts with as little
as 50 KB, and uses no EMS or XMS.

## Usage

    grtree [OPTION]... [DIRECTORY]

    grtree              starts in the current directory
    grtree D:\WORK      starts in D:\WORK
    grtree --mono       monochrome display on a colour adapter (-m)
    grtree --help       show help (also -h, -?, /?)
    grtree --version    show version

The exit code is 0 after a normal quit, 1 for a bad option or operand
or too little memory, and 2 for a bad keystroke script.

## The display

    row 0        the path of the directory at the cursor
    rows 1-21    left: the directory tree above a small file window,
                 or, after Enter, the file window alone;
                 right: the filespec and sort order, the disk and its
                 free space, the directory's files and bytes, and the
                 tagged files and bytes
    rows 22-24   the commands for the window you are in, or a prompt

A file line shows a tag mark, the name, the size, the date and time and
the attributes (`R`, `H`, `S`, `A`). In the tree, `+` marks a directory
that has not been opened and `-` one that has.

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
| `A` | change attributes: `+R`, `-A +H`, ... |
| `V` | view the file as text |
| `E` | edit the file in hex |
| `F3`, `F4` | view, edit with an external program if one is set (below) |
| `F5` | read the directory again |
| Ctrl+`C`, Ctrl+`M`, Ctrl+`D`, Ctrl+`A` | copy, move, delete, change the attributes of every tagged file |
| Ctrl+`T`, Ctrl+`U` | tag, untag every file shown |
| Ctrl+`W` | untag the files matching a wildcard |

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

- Deleting asks first, and asks again for a read-only file.
- Copying or moving onto an existing file asks whether to replace it
  (Yes, No, All, or Esc to stop); a read-only file is never replaced,
  and a file is never copied onto itself.
- A copy that fails part way, for example on a full disk, removes what
  it wrote, so no cut-short file is left.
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

### Viewing and hex editing

`V` shows a file as text: lines wrap at 80 columns, tabs go to every
eighth column. `H` changes to hex and `T` back.

`E` opens the hex editor. Type hex digits to overwrite bytes; Tab moves
to the text column, where what you type overwrites bytes as characters.
`G` (or `F5`, also while editing) goes to an offset. Editing only
overwrites: bytes are not inserted or removed, and the file's length
does not change. Nothing reaches the file until you save with `F2`, or
answer Yes when Esc asks; No discards the changes.

Neither holds the file in memory, so files larger than conventional
memory can be viewed and edited. Up to 800 changed bytes are held
between saves; after that GR-Tree asks you to save before changing
more. A read-only file is not edited.

### Running programs

`X` asks for a command, starting with the file's name if it is a
`.COM`, `.EXE` or `.BAT`; add arguments, or type any DOS command. It
runs through the command processor (`COMSPEC`) in the directory you are
in. Afterwards GR-Tree waits for a key, then shows the tree and the
file window as they were, with the directory's files read again.

While the command runs GR-Tree gives its file list and buffers back to
DOS and keeps about 44 KB (its code, the tree and the stack), so the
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
  goes, with a `+` after the count; narrow it with `F`.
- Memory: about 44 KB for the program, plus up to 46 KB for the file
  list and 16 KB for the copy and view buffer, taken from DOS at the
  start. With less than 64 KB free the buffer is 4 KB and the list is
  what fits.
- Paths are DOS's: 66 characters for a directory. Deeper directories
  are left out of the tree.
- The display is written to directly. On an original CGA this shows
  "snow" while the screen changes.
- On DOS 2.x a critical error still gets DOS's own prompt.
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
    make test                    # host unit tests, then DOSBox-X tests
    make unit                    # host unit tests only
    make dostest                 # tests/run.sh under DOSBox-X only
    make clean

Everything is built and tested on a Linux host. The build is
reproducible: the same sources, libc16 and Open Watcom give a
byte-identical `grtree.exe`, which CI checks.

## Tests

- **Host unit tests** (`tests/test_util.c`, a C99 compiler, `HOSTCC`):
  wildcard matching as DOS does it, the number, date and attribute
  formats, and parsing of hex offsets, attribute changes and names.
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

      make dostest DOSBOX=$PWD/tests/dosbox-8086

  runs the same suite with DOSBox-X emulating an 8086, where an
  instruction from a later CPU is an illegal opcode. CI runs both.
- **Real hardware**: [docs/HARDWARE.md](docs/HARDWARE.md) is a
  checklist for an XT-class PC or NEC V20. DOSBox-X never raises a
  critical error for its drives, so the empty-drive and write-protect
  cases are only on that list.

`make dostest` needs `dosbox-x` and mtools on the host. Set `KEEP=1` to
keep the work directory, `DOSBOX=` to use another emulator.

## Releases

The version is the one line in `VERSION`, DOS style (0.01, 0.02, ...
1.00), not semantic versioning; `grtree --version` prints

    grtree (dos-grtree16) 0.01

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
- `src/dosx.c`: DOS calls libc16 has no function for, and the
  critical-error handler
- `src/util.c`, `src/util.h`: wildcards, formats and parsing, which
  need no DOS
- `src/grtree.h`: what the modules share
- `tests/test_util.c`: host unit tests
- `tests/run.sh`: DOS tests under DOSBox-X; `tests/dosbox-8086` runs
  DOSBox-X as an 8086
- `help/GRTREE.txt`: the `HELP GRTREE` topic for GR-DOS
- `docs/HARDWARE.md`: the real-hardware checklist
- `Makefile`, `scripts/fetch-libc16`: the build
- `VERSION`: the version, compiled in and printed by `--version`
- `.github/workflows/ci.yml`: build and test on PRs and pushes to `main`
- `.github/workflows/release.yml`: tag and release when `VERSION` changes

## License

MIT. See `LICENSE`.
