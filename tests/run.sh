#!/bin/sh
#
# Test grtree.exe under DOSBox-X.
#
# GR-Tree is a full-screen program, so each step runs it with a file of
# keystrokes (--keys=FILE, see "Scripts" in README.md).  A {SNAP file}
# in the keystrokes writes the text of the screen to a file, and the
# program ends when the keystrokes do.  The checks, made on the host
# afterwards, look at those screens and at what the step did to the
# disks.
#
# Drives: C: is the work directory's c/, mounted from the host; A: is a
# 1.44 MB floppy image, where file attributes are real (a host
# directory has none) and the disk can fill.
#
# One batch file runs every DOS-side step.  Step N's keystrokes are
# KN.TXT, its exit status goes to RN.TXT, and its screens to SNx.TXT.
#
# Steps 40 and up make DOS calls fail, which no disk here does on its
# own.  They run the test build, grtreef.exe (make build/grtreef.exe),
# in which {FAULT name nth count} in the keystrokes makes the nth call
# of that kind from then on fail, and the count - 1 calls after it
# (src/dosx.c has the names).  Each of those steps has a directory of
# its own, so that what is left on the disk shows what the failure did.
# Steps 60 and up run the program with little memory, through hog.exe
# (tests/hog.c).
#
# To add a test: add a step (its keys, its line in steps.bat) and the
# checks for it below.
#
# Usage: tests/run.sh [grtree.exe [grtreef.exe [hog.exe]]]
# Environment: DOSBOX (default dosbox-x), KEEP=1 to keep the work
#              directory.

set -u

top=$(cd "$(dirname "$0")/.." && pwd)
exe=${1:-$top/grtree.exe}
fexe=${2:-$top/build/grtreef.exe}
hog=${3:-$top/build/hog.exe}
DOSBOX=${DOSBOX:-dosbox-x}

for t in "$DOSBOX" mformat mcopy mattrib mdir mmd; do
    command -v "$t" >/dev/null || { echo "$t not found" >&2; exit 2; }
done
for f in "$exe" "$fexe" "$hog"; do
    [ -f "$f" ] || { echo "$f not found" >&2; exit 2; }
done

work=$(mktemp -d "${TMPDIR:-/tmp}/dosgrtree.XXXXXX")
pass=0
fail=0
LC_ALL=C
# file times are compared, so the host and DOSBox-X must agree on them
TZ=UTC
export LC_ALL TZ

# ------------------------------------------------------------------
# fixtures

cd "$work" || exit 2
mkdir c c/T c/T/SUB c/T/OTHER c/GAMES c/DEST c/BIG c/V c/WIDE c/X
cp "$exe" c/grtree.exe
cp "$fexe" c/grtreef.exe
cp "$hog" c/hog.exe

printf 'hello\r\nworld\r\n' > c/T/ONE.TXT
touch -d '2001-02-03 04:05:06' c/T/ONE.TXT
head -c 300 /dev/zero | tr '\0' 't' > c/T/THREE.TXT
head -c 5000 /dev/zero | tr '\0' 'z' > c/T/TWO.DAT
printf 'x' > c/T/SUB/IN.TXT

# more files than the list holds, and more directories than the tree
i=1
while [ $i -le 2100 ]; do
    : > "c/BIG/$(printf 'F%04d.DAT' $i)"
    i=$((i + 1))
done
i=1
while [ $i -le 520 ]; do
    mkdir "c/WIDE/$(printf 'D%03d' $i)"
    i=$((i + 1))
done

# files larger than the program's buffers, and than a 64 KB segment
# (a byte that text does not have, so that E opens the hex editor)
awk 'BEGIN { for (i = 0; i < 100000; i++) printf "%c", i == 600 ? 1 : 65 + i % 26 }' \
    > c/V/BIN.DAT
cp c/V/BIN.DAT bin.orig
head -c 1500000 /dev/zero > c/V/FULL.DAT
awk 'BEGIN { for (i = 1; i <= 6000; i++)
                 printf "line %05d of the long text file, padded out\r\n", i }' \
    > c/V/LINES.TXT
awk 'BEGIN { for (i = 0; i < 100; i++) printf "a"
             printf "\r\n\tEND\r\n" }' > c/V/WRAP.TXT

printf 'a\r\n' > c/X/A.TXT
printf '@echo ran >OUT.TXT\r\n' > c/X/HELLO.BAT

mformat -C -i fd.img -f 1440 -v GRTEST ::
mmd -i fd.img ::DEL ::ATT ::HEX
for f in D1 D2 D3 KEEP RO RO2 RO3; do
    mcopy -i fd.img c/T/ONE.TXT ::DEL/$f.TXT
done
mattrib -i fd.img +r ::DEL/RO.TXT ::DEL/RO2.TXT ::DEL/RO3.TXT
for f in X1 X2 X3; do
    mcopy -i fd.img c/T/ONE.TXT ::ATT/$f.TXT
done
{ printf '\001'; cat c/T/THREE.TXT; } > r.dat
mcopy -i fd.img r.dat ::HEX/R.DAT
mattrib -i fd.img +r ::HEX/R.DAT

# A directory for each step that replaces a file: SRC.TXT, the newer
# file, goes onto OLD.TXT.  The cursor starts on OLD.TXT.  They are all
# in Z, which is last in the root, where the steps above count rows.
mkdir c/Z
printf 'new contents\r\n' > new.txt
touch -d '2002-03-04 05:06:08' new.txt
printf 'old contents, which a failure must not lose\r\n' > old.txt
for d in F1 F2 F3 M1 M2 M3 X1 X2; do
    mkdir c/Z/$d
    cp -p new.txt c/Z/$d/SRC.TXT
    cp old.txt c/Z/$d/OLD.TXT
done
mmd -i fd.img ::F ::G
mcopy -i fd.img old.txt ::F/OLD.TXT
mcopy -i fd.img old.txt ::G/OLD.TXT
mcopy -i fd.img old.txt ::KEEP.DAT
# temporary names already taken, by files that must not be touched
printf 'kept from an earlier failure\r\n' > kept.txt
for d in S1 S2 S3; do
    mkdir c/Z/$d
    cp -p new.txt c/Z/$d/SRC.TXT
    cp old.txt c/Z/$d/OLD.TXT
    cp kept.txt "c/Z/$d/~GRT000.\$\$\$"
    cp kept.txt "c/Z/$d/~GRT001.\$\$\$"
done
# read-only files that will not be deleted
mkdir c/Z/MV
mmd -i fd.img ::DR ::MR
mcopy -i fd.img old.txt ::DR/R.TXT
mcopy -i fd.img old.txt ::DR/R2.TXT
mattrib -i fd.img +r +s ::DR/R.TXT ::DR/R2.TXT
mcopy -i fd.img old.txt ::MR/SRC.TXT
mattrib -i fd.img +r +h ::MR/SRC.TXT
mmd -i fd.img ::RO
mcopy -i fd.img old.txt ::RO/RO.TXT
mattrib -i fd.img +r ::RO/RO.TXT

# files for the viewer's and the hex editor's failures
awk 'BEGIN { for (i = 0; i < 1000; i++) printf "%c", i == 900 ? 1 : 65 + i % 26 }' > hex.orig
for d in H P1 P2 P3 P4; do
    mkdir c/Z/$d
    cp hex.orig c/Z/$d/P.DAT
done
mkdir c/Z/DEV
cp new.txt c/Z/DEV/SRC.TXT

# Directories for the cache of listings (steps 80 and up), each step's
# its own, under Z\ZC, which is last in Z.
mkdir c/Z/ZC
for t in N O X; do
    mkdir c/Z/ZC/$t c/Z/ZC/$t/A c/Z/ZC/$t/A/SUB c/Z/ZC/$t/B c/Z/ZC/$t/C
    for f in ONE.TXT TWO.DAT THREE.TXT; do
        cp c/T/$f c/Z/ZC/$t/A/$f
    done
    printf 'b1\r\n' > c/Z/ZC/$t/B/B1.TXT
    printf 'b2\r\n' > c/Z/ZC/$t/B/B2.DAT
    printf 'c1\r\n' > c/Z/ZC/$t/C/C1.TXT
done
mkdir c/Z/ZC/O/GONE c/Z/ZC/O/OLDN
cp hex.orig c/Z/ZC/O/A/HEX.DAT
# three listings of which two fit in 1 KB, and one that does not
mkdir c/Z/ZC/E
for d in E0 E1 E2 E3; do
    mkdir c/Z/ZC/E/$d
    n=20
    [ $d = E0 ] && n=60
    i=1
    while [ $i -le $n ]; do
        : > "c/Z/ZC/E/$d/$(printf '%s%03d.DAT' $d $i)"
        i=$((i + 1))
    done
done

# the file list's columns: stems short and full, extensions short,
# full and none, each attribute alone and all four, and dates and times
# with one and two digits
mmd -i fd.img ::COL
col() {     # col NAME SIZE WHEN [ATTRIBUTES]
    head -c "$2" /dev/zero > col.tmp
    touch -d "$3" col.tmp
    mcopy -m -i fd.img col.tmp "::COL/$1"
    mattrib -i fd.img -a ${4:-} "::COL/$1"
}
col A.TXT 1234 '1993-10-27 18:35:36'
col ALL.TXT 15349 '1993-10-27 18:35:36' '+r +a +s +h'
col ARC.TXT 29704 '1993-02-12 10:19:04' +a
col BIG.DAT 123456 '1999-12-31 23:59:58'
col HID.TXT 1 '1993-10-27 18:35:36' +h
col LONGNAME.EXT 455 '1993-07-04 15:28:38'
col NOEXT 0 '2000-01-01 00:00:00'
col RO.TXT 1234 '1993-10-27 12:00:00' +r
col SYS.TXT 1234 '1993-10-27 18:35:36' +s
col Z.C 7 '1993-10-27 01:02:04'

# for the panel's totals: a file the filespec hides, to be replaced
mkdir c/Z/ZC/T2
cp -p c/T/ONE.TXT c/T/THREE.TXT c/T/TWO.DAT c/Z/ZC/T2

# for V: a binary file, text with the control characters text has, an
# empty file and plain text
mkdir c/Z/ZC/VB
awk 'BEGIN { for (n = 0; n < 4; n++) for (i = 0; i < 256; i++) printf "%c", i }' \
    > c/Z/ZC/VB/BIN.DAT
cp c/Z/ZC/VB/BIN.DAT vb.orig
printf 'box \332\304\277 \033[1mbold\033[0m\ttab\r\n\014page\r\n\032' > c/Z/ZC/VB/ANSI.TXT
: > c/Z/ZC/VB/EMPTY.TXT
printf 'plain text\r\n' > c/Z/ZC/VB/TXT.TXT
cp c/Z/ZC/VB/TXT.TXT vbtxt.orig

# for E: text files to edit, one to leave alone, one with bare line
# feeds, a long line, an empty file, text too large for the editor's
# memory and a binary file; on the floppy, a hidden and a read-only one
mkdir c/Z/ZC/ED c/Z/ZC/EF
printf 'first line\r\nsecond line\r\n' > c/Z/ZC/ED/NOTE.TXT
printf 'do not touch\r\n' > c/Z/ZC/ED/KEEP.TXT
cp c/Z/ZC/ED/KEEP.TXT keep.orig
touch -d '2001-01-01 00:00:00' c/Z/ZC/ED/KEEP.TXT
printf 'a\nb\n' > c/Z/ZC/ED/UNIX.TXT
awk 'BEGIN { for (i = 0; i < 100; i++) printf "a"; printf "\r\n" }' > c/Z/ZC/ED/LONG.TXT
: > c/Z/ZC/ED/EMPTY.TXT
awk 'BEGIN { for (i = 0; i < 1400; i++)
                 printf "line %05d of a text file too large to edit here\r\n", i }' \
    > c/Z/ZC/ED/BIG.TXT
cp vb.orig c/Z/ZC/ED/BIN.DAT
printf 'safe\r\n' > c/Z/ZC/EF/F.TXT
cp c/Z/ZC/EF/F.TXT ef.orig
# text that leaves the editor's block exactly its 1,024 bytes to type
# into, when DOS has a whole segment to give: 65,520 - 1,024 bytes
mkdir c/Z/ZC/EG
awk 'BEGIN { for (i = 0; i < 1612; i++) printf "%s\r\n", "this line and its end is 40 bytes long"
             printf "sixteen bytes.\r\n" }' > c/Z/ZC/EG/FULL.TXT
[ "$(wc -c < c/Z/ZC/EG/FULL.TXT)" = 64496 ] || { echo "FULL.TXT is the wrong size"; exit 1; }
mkdir c/Z/ZC/EH c/Z/ZC/EI
cp c/Z/ZC/EF/F.TXT c/Z/ZC/EH/F.TXT
cp c/Z/ZC/EF/F.TXT c/Z/ZC/EI/F.TXT
mmd -i fd.img ::ED
printf 'hidden\r\n' > ed.tmp
mcopy -i fd.img ed.tmp ::ED/HID.TXT
mcopy -i fd.img ed.tmp ::ED/RO.TXT
mattrib -i fd.img -a +h ::ED/HID.TXT
mattrib -i fd.img +r ::ED/RO.TXT

# for the size column: files of sizes at each of its widths.  They are
# holes on the host, which only their directory entries are read from.
mkdir c/Z/ZC/SZ
truncate -s 999999 c/Z/ZC/SZ/A.DAT
truncate -s 1234567 c/Z/ZC/SZ/B.DAT
truncate -s 12345678 c/Z/ZC/SZ/C.DAT
truncate -s 100000000 c/Z/ZC/SZ/D.DAT
truncate -s 1234567890 c/Z/ZC/SZ/E.DAT

# for the read-only hex view: a binary file of 64 rows, one of a row
# and a part, and an empty file
mkdir c/Z/ZC/HV
cp vb.orig c/Z/ZC/HV/BIN.DAT
: > c/Z/ZC/HV/EMPTY.DAT
printf '\001nineteen more bytes' > c/Z/ZC/HV/SHORT.DAT
cp c/Z/ZC/HV/SHORT.DAT hvshort.orig

# for the editor's columns: a line of tabs that ends at column 65,544,
# so its last characters are on both sides of 65,535, and one wider
mkdir c/Z/ZC/EW
awk 'BEGIN { for (i = 0; i < 8191; i++) printf "\t"; printf "0123456789ABCDEF\r\n"
             for (i = 0; i < 9000; i++) printf "\t"; printf "END\r\nshort\r\n" }' > c/Z/ZC/EW/WIDE.TXT
awk 'BEGIN { for (i = 0; i < 8191; i++) printf "\t"; printf "0123456X789ABCDEF\r\n"
             for (i = 0; i < 9000; i++) printf "\t"; printf "END\r\nshort\r\n" }' > wide.want

# for the room on the disk after an edit, on the floppy, whose
# clusters are of 512 bytes: a text file of 500 bytes
mmd -i fd.img ::AS
awk 'BEGIN { for (i = 0; i < 10; i++) printf "line %d of ten, each of fifty bytes with its end.\r\n", i }' > as.tmp
[ "$(wc -c < as.tmp)" = 500 ] || { echo "as.tmp is the wrong size"; exit 1; }
mcopy -i fd.img as.tmp ::AS/GROW.TXT

# for the attribute prompt, on the floppy: two plain files
mmd -i fd.img ::AP
printf 'one\r\n' > ap.tmp
mcopy -i fd.img ap.tmp ::AP/ONE.TXT
mcopy -i fd.img ap.tmp ::AP/TWO.TXT

# a path longer than the header has room for beside the clock
mkdir -p c/Z/ZC/P/AAAAAAAA/BBBBBBBB/CCCCCCCC/DDDDDDDD/EEEEEEEE/FFFFFFFF

cat > c/rc.bat <<'EOS'

@echo off
if errorlevel 2 goto rc2
if errorlevel 1 goto rc1
echo rc0 >c:\r%1.txt
goto end
:rc1
echo rc1 >c:\r%1.txt
goto end
:rc2
echo rc2 >c:\r%1.txt
:end
EOS

# keys N: step N's keystrokes, from standard input
keys() {
    sed 's/$/\r/' > "c/K$1.TXT"
}

# --- the tree: move, open and close branches
keys 10 <<'EOS'
{SNAP C:\S10A.TXT}
{DOWN}{DOWN}{DOWN}{DOWN}{SNAP C:\S10B.TXT}
{RIGHT}{DOWN}{DOWN}{SNAP C:\S10C.TXT}
{LEFT}{LEFT}{SNAP C:\S10D.TXT}
{F1}{SNAP C:\S10E.TXT}{ESC}
q{SNAP C:\S10F.TXT}n
EOS

# --- the file window: sort orders and the filespec
keys 11 <<'EOS'
{ENTER}{SNAP C:\S11A.TXT}
s{SNAP C:\S11B.TXT}
s{SNAP C:\S11C.TXT}
s{SNAP C:\S11D.TXT}
f{BS}{BS}{BS}*.txt{ENTER}{SNAP C:\S11E.TXT}
EOS

# --- tagging: one, all, none, by wildcard
keys 12 <<'EOS'
{ENTER}t{SNAP C:\S12A.TXT}
{SPACE}{SNAP C:\S12B.TXT}
{^U}{SNAP C:\S12C.TXT}
{^T}{SNAP C:\S12D.TXT}
{^W}{BS}{BS}{BS}*.txt{ENTER}{SNAP C:\S12E.TXT}
w{BS}{BS}{BS}o*{ENTER}{SNAP C:\S12F.TXT}
EOS

# --- copy: a new name, a directory, replacing, and what is refused
keys 13 <<'EOS'
{ENTER}cCOPY1.TXT{ENTER}{SNAP C:\S13A.TXT}
c\DEST{ENTER}
{DOWN}c\DEST\ONE.TXT{ENTER}{SNAP C:\S13B.TXT}n
{SNAP C:\S13C.TXT}
cTHREE.TXT{ENTER}{SNAP C:\S13D.TXT}{ESC}
c\NOPE\{ENTER}{SNAP C:\S13E.TXT}{ESC}
c*.BAK{ENTER}{SNAP C:\S13F.TXT}{ESC}
cC:\T{ENTER}{SNAP C:\S13G.TXT}{ESC}
EOS

# --- replacing an existing file when the user says yes
keys 14 <<'EOS'
{ENTER}{DOWN}{DOWN}c\DEST\ONE.TXT{ENTER}y
EOS

# --- tagged copy to another drive, tagged move, move across drives
keys 15 <<'EOS'
{ENTER}{^T}{^C}A:\{ENTER}
{^U}t{^M}\GAMES{ENTER}{SNAP C:\S15A.TXT}
{END}mA:\MOVED.DAT{ENTER}{SNAP C:\S15B.TXT}
EOS

# --- delete: the question, tagged files, read-only files
keys 16 <<'EOS'
{ENTER}d{SNAP C:\S16A.TXT}n
dy
tt{^D}{SNAP C:\S16B.TXT}y
{SNAP C:\S16C.TXT}
{DOWN}dy{SNAP C:\S16D.TXT}n
dyy
tt{^D}ya
{SNAP C:\S16E.TXT}
EOS

# --- rename and attributes
keys 17 <<'EOS'
{ENTER}r{HOME}{DEL}{DEL}new{ENTER}{SNAP C:\S17A.TXT}
r{BS}{BS}{BS}{BS}{BS}{BS}{BS}x2.txt{ENTER}{SNAP C:\S17B.TXT}{ESC}
a+r +h{ENTER}{SNAP C:\S17C.TXT}
{DOWN}tt{^A}-a+s{ENTER}
abogus{ENTER}{SNAP C:\S17D.TXT}{ESC}
EOS

# --- directories: make, rename, remove, and what is refused
keys 18 <<'EOS'
mnewdir{ENTER}{SNAP C:\S18A.TXT}
{DOWN}{DOWN}{DOWN}{DOWN}r{BS}{BS}{BS}{BS}{BS}{BS}renamed{ENTER}{SNAP C:\S18B.TXT}
d{SNAP C:\S18C.TXT}y{SNAP C:\S18D.TXT}
{DOWN}{DOWN}{DOWN}{DOWN}dy{SNAP C:\S18E.TXT}{ESC}
{HOME}d{SNAP C:\S18F.TXT}{ESC}
mT{ENTER}{SNAP C:\S18G.TXT}{ESC}
ma*b{ENTER}{SNAP C:\S18H.TXT}{ESC}
EOS

# --- running a DOS command, a program and a batch file
keys 19 <<'EOS'
xcopy A.TXT RAN.TXT{ENTER}{ENTER}{SNAP C:\S19A.TXT}
xC:\GRTREE --version >C:\NEST.TXT{ENTER}{ENTER}
{ENTER}{DOWN}x{SNAP C:\S19B.TXT}{ENTER}{ENTER}{SNAP C:\S19C.TXT}
EOS

# --- the text viewer
keys 20 <<'EOS'
{ENTER}{END}{UP}v{SNAP C:\S20A.TXT}
{PGDN}{SNAP C:\S20B.TXT}
{END}{SNAP C:\S20C.TXT}
{PGUP}{PGUP}{SNAP C:\S20D.TXT}
{HOME}{DOWN}{DOWN}{UP}{SNAP C:\S20E.TXT}
h{SNAP C:\S20F.TXT}t{SNAP C:\S20G.TXT}{ESC}
{END}v{SNAP C:\S20H.TXT}{ESC}
EOS

# --- the hex editor: overwrite in hex and in text, go to, save
keys 21 <<'EOS'
{ENTER}e7A7a{TAB}Hi{SNAP C:\S21A.TXT}
{F5}12345{ENTER}xyz{SNAP C:\S21B.TXT}
{F2}{SNAP C:\S21C.TXT}
{F5}fffff{ENTER}{TAB}21{SNAP C:\S21D.TXT}
{ESC}{SNAP C:\S21E.TXT}y{SNAP C:\S21F.TXT}{ESC}
EOS

# --- the hex editor: discard, and go on editing
keys 22 <<'EOS'
{ENTER}e{TAB}Q{ESC}n{SNAP C:\S22A.TXT}
e{HOME}{RIGHT}{RIGHT}{RIGHT}{RIGHT}2{ESC}{ESC}1{F2}{SNAP C:\S22C.TXT}{ESC}
g10{ENTER}{SNAP C:\S22B.TXT}{ESC}
EOS

# --- the hex editor refuses a read-only file
keys 23 <<'EOS'
{ENTER}e{SNAP C:\S23A.TXT}{ESC}{SNAP C:\S23B.TXT}{ESC}
EOS

# --- a directory with more files than the list holds
keys 24 <<'EOS'
{SNAP C:\S24A.TXT}
f{BS}{BS}{BS}F20*{ENTER}{SNAP C:\S24B.TXT}
EOS

# --- a directory with more subdirectories than the tree holds
keys 25 <<'EOS'
{RIGHT}{SNAP C:\S25A.TXT}{ESC}{SNAP C:\S25B.TXT}
EOS

# --- a copy that fills the disk
keys 26 <<'EOS'
{ENTER}{DOWN}cA:\{ENTER}{SNAP C:\S26A.TXT}{ESC}
EOS

# --- logging a drive, and one that does not exist
keys 27 <<'EOS'
la{SNAP C:\S27A.TXT}
lq{SNAP C:\S27B.TXT}{ESC}
EOS

# --- a bad key name in the script
keys 28 <<'EOS'
{DOWN}{BOGUS}
EOS

# --- hex editing past 1 MB, more than conventional memory
keys 29 <<'EOS'
{ENTER}{DOWN}e{F5}100000{ENTER}{TAB}big{F2}{SNAP C:\S29A.TXT}{ESC}{ESC}
EOS

# --- F3 and F4 without and with an external viewer and editor
keys 30 <<'EOS'
{ENTER}{F3}{SNAP C:\S30A.TXT}{ESC}{F4}{SNAP C:\S30B.TXT}{ESC}{ESC}
EOS
keys 31 <<'EOS'
{ENTER}{F3}{F4}{SNAP C:\S31A.TXT}
EOS
printf '@echo view %%1 >C:\\VIEWED.TXT\r\n' > c/VW.BAT
printf '@echo edit %%1 >C:\\EDITED.TXT\r\n' > c/ED.BAT

# --- a failed copy onto an existing file leaves it, and nothing else
keys 40 <<'EOS'
{ENTER}{DOWN}
{FAULT creat 1}cOLD.TXT{ENTER}y{SNAP C:\S40A.TXT}{ESC}
{FAULT read 1}cOLD.TXT{ENTER}y{SNAP C:\S40B.TXT}{ESC}
{FAULT write 1}cOLD.TXT{ENTER}y{SNAP C:\S40C.TXT}{ESC}
{FAULT close 1}cOLD.TXT{ENTER}y{SNAP C:\S40D.TXT}{ESC}
{FAULT gettime 1}cOLD.TXT{ENTER}y{SNAP C:\S40E.TXT}{ESC}
{FAULT settime 1}cOLD.TXT{ENTER}y{SNAP C:\S40F.TXT}{ESC}
{FAULT getattr 1}cOLD.TXT{ENTER}y{SNAP C:\S40G.TXT}{ESC}
{FAULT setattr 1}cOLD.TXT{ENTER}y{SNAP C:\S40H.TXT}{ESC}
{FAULT open 2}cOLD.TXT{ENTER}y{SNAP C:\S40I.TXT}{ESC}
{FAULT seek 3}cOLD.TXT{ENTER}y{SNAP C:\S40J.TXT}{ESC}
{FAULT rename 1}cOLD.TXT{ENTER}y{SNAP C:\S40K.TXT}{ESC}
{FAULT rename 2}cOLD.TXT{ENTER}y{SNAP C:\S40L.TXT}{ESC}
{SNAP C:\S40M.TXT}
EOS

# --- when undoing a failed copy fails too: what is left, and where
keys 41 <<'EOS'
{ENTER}{DOWN}
{FAULT write 1}{FAULT unlink 1}cOLD.TXT{ENTER}y{SNAP C:\S41A.TXT}{ESC}
{SNAP C:\S41B.TXT}{ESC}{SNAP C:\S41C.TXT}
{FAULT rename 2 2}cOLD.TXT{ENTER}y{SNAP C:\S41D.TXT}{ESC}
{SNAP C:\S41E.TXT}{ESC}{SNAP C:\S41F.TXT}
EOS

# --- a copy that replaces, when the replaced file cannot be removed
keys 42 <<'EOS'
{ENTER}{DOWN}{FAULT unlink 1}cOLD.TXT{ENTER}y{SNAP C:\S42A.TXT}{ESC}
{SNAP C:\S42B.TXT}
EOS

# --- a failed move on one drive leaves both files
keys 43 <<'EOS'
{ENTER}{DOWN}
{FAULT getattr 1}mOLD.TXT{ENTER}y{SNAP C:\S43A.TXT}{ESC}
{FAULT rename 1}mOLD.TXT{ENTER}y{SNAP C:\S43B.TXT}{ESC}
{FAULT rename 2}mOLD.TXT{ENTER}y{SNAP C:\S43C.TXT}{ESC}
{SNAP C:\S43D.TXT}
EOS

# --- and when the replaced file cannot be renamed back, it is kept
keys 44 <<'EOS'
{ENTER}{DOWN}{FAULT rename 2 2}mOLD.TXT{ENTER}y{SNAP C:\S44A.TXT}{ESC}
{SNAP C:\S44B.TXT}{ESC}{SNAP C:\S44C.TXT}
EOS

# --- a move on one drive that replaces a file
keys 45 <<'EOS'
{ENTER}{DOWN}mOLD.TXT{ENTER}y{SNAP C:\S45A.TXT}
EOS

# --- a failed move to another drive leaves the source and the old file
keys 46 <<'EOS'
{ENTER}{DOWN}
{FAULT settime 1}mA:\F\OLD.TXT{ENTER}y{SNAP C:\S46A.TXT}{ESC}
{FAULT getattr 2}mA:\F\OLD.TXT{ENTER}y{SNAP C:\S46B.TXT}{ESC}
{FAULT setattr 1}mA:\F\OLD.TXT{ENTER}y{SNAP C:\S46C.TXT}{ESC}
{FAULT close 1}mA:\F\OLD.TXT{ENTER}y{SNAP C:\S46D.TXT}{ESC}
{FAULT open 2}mA:\F\OLD.TXT{ENTER}y{SNAP C:\S46E.TXT}{ESC}
{FAULT seek 3}mA:\F\OLD.TXT{ENTER}y{SNAP C:\S46F.TXT}{ESC}
{FAULT rename 2}mA:\F\OLD.TXT{ENTER}y{SNAP C:\S46G.TXT}{ESC}
{FAULT unlink 1}mA:\F\OLD.TXT{ENTER}y{SNAP C:\S46H.TXT}{ESC}
{SNAP C:\S46I.TXT}
EOS

# --- a move to another drive that replaces a file
keys 47 <<'EOS'
{ENTER}{DOWN}mA:\G\OLD.TXT{ENTER}y{SNAP C:\S47A.TXT}
EOS

# --- a copy onto an existing file that fills the disk
keys 48 <<'EOS'
{ENTER}{DOWN}cA:\KEEP.DAT{ENTER}y{SNAP C:\S48A.TXT}{ESC}
EOS

# --- the viewer and the hex editor when the file cannot be read:
# its length; the text; a page; half a page; and after a save
keys 49 <<'EOS'
{ENTER}
{FAULT seek 1}v{SNAP C:\S49A.TXT}{ESC}{SNAP C:\S49B.TXT}
{FAULT read 1}v{SNAP C:\S49C.TXT}{ESC}{SNAP C:\S49D.TXT}
e{FAULT seek 1}{PGDN}{SNAP C:\S49E.TXT}{ESC}{SNAP C:\S49F.TXT}
4{SNAP C:\S49G.TXT}{ESC}{TAB}z{SNAP C:\S49H.TXT}{ESC}{TAB}
{HOME}{FAULT short 1}{PGDN}{SNAP C:\S49I.TXT}{ESC}
{UP}{UP}{UP}{UP}{UP}{UP}{UP}{UP}{UP}{UP}4a{SNAP C:\S49J.TXT}
{DOWN}f{SNAP C:\S49K.TXT}{ESC}
{F2}{SNAP C:\S49L.TXT}{ESC}{ESC}
e{TAB}Q{FAULT open 2}{F2}{SNAP C:\S49M.TXT}{ESC}{SNAP C:\S49N.TXT}
EOS

# --- a save that fails part way is undone; then discard, or save again
keys 50 <<'EOS'
{ENTER}e41{F5}100{ENTER}42{FAULT write 2}{F2}{SNAP C:\S50A.TXT}{ESC}
{SNAP C:\S50B.TXT}{ESC}{SNAP C:\S50C.TXT}n{SNAP C:\S50D.TXT}{ESC}
EOS
keys 51 <<'EOS'
{ENTER}e41{F5}100{ENTER}42{FAULT write 2}{F2}{ESC}
{F2}{SNAP C:\S51A.TXT}{ESC}{ESC}
EOS

# --- a save that fails and cannot be undone: leave it, or save again
keys 52 <<'EOS'
{ENTER}e41{F5}100{ENTER}42{FAULT write 2 2}{F2}{SNAP C:\S52A.TXT}{ESC}
{SNAP C:\S52B.TXT}{ESC}{SNAP C:\S52C.TXT}n{SNAP C:\S52D.TXT}{ESC}
EOS
keys 53 <<'EOS'
{ENTER}e41{F5}100{ENTER}42{FAULT write 2 2}{F2}{ESC}
{ESC}y{SNAP C:\S53A.TXT}{ESC}
EOS

# --- DOS device names are not destinations, nor names to give
keys 54 <<'EOS'
{ENTER}cNUL{ENTER}{SNAP C:\S54A.TXT}{ESC}
ccon.txt{ENTER}{SNAP C:\S54B.TXT}{ESC}
c\DEST\LPT1{ENTER}{SNAP C:\S54C.TXT}{ESC}
mAUX{ENTER}{SNAP C:\S54D.TXT}{ESC}
r{BS}{BS}{BS}{BS}{BS}{BS}{BS}prn{ENTER}{SNAP C:\S54E.TXT}{ESC}
{ENTER}mCOM1{ENTER}{SNAP C:\S54F.TXT}{ESC}
EOS

# --- a read-only file is copied, and its copy is read-only
keys 55 <<'EOS'
{ENTER}cRO2.TXT{ENTER}{SNAP C:\S55A.TXT}
EOS

# --- temporary names that files already have are passed over
keys 70 <<'EOS'
{ENTER}{DOWN}cOLD.TXT{ENTER}y{SNAP C:\S70A.TXT}
EOS
# --- the same as DOS 2 does it; and when DOS cannot say if a name is free
keys 71 <<'EOS'
{ENTER}{DOWN}{FAULT olddos 1 99}
{FAULT lookup 1}cOLD.TXT{ENTER}y{SNAP C:\S71A.TXT}{ESC}
cOLD.TXT{ENTER}y{SNAP C:\S71B.TXT}
EOS
# --- the name to set a file aside to: DOS cannot say; and a name that
# looked free and was not
keys 72 <<'EOS'
{ENTER}{DOWN}
{FAULT lookup 1}cOLD.TXT{ENTER}y{SNAP C:\S72A.TXT}{ESC}
{FAULT miss 1}cOLD.TXT{ENTER}y{SNAP C:\S72B.TXT}
EOS
# --- a read-only file that cannot be deleted stays read-only; and
# when that cannot be put back either
keys 73 <<'EOS'
{ENTER}{FAULT unlink 1}dyy{SNAP C:\S73A.TXT}{ESC}
{DOWN}{FAULT unlink 1}{FAULT setattr 2}dyy{SNAP C:\S73B.TXT}{ESC}
{SNAP C:\S73C.TXT}{ESC}{SNAP C:\S73D.TXT}
EOS
# --- the same for the source of a move to another drive
keys 74 <<'EOS'
{ENTER}{FAULT unlink 1}mC:\Z\MV{ENTER}{SNAP C:\S74A.TXT}{ESC}
EOS

# --- little memory: a short file list and the 4 KB buffer, used, and
# taken again after a command; and enough for the whole list
keys 61 <<'EOS'
{F1}{SNAP C:\S61A.TXT}{ESC}{SNAP C:\S61B.TXT}
{ENTER}{END}t{SNAP C:\S61C.TXT}
xecho ran >C:\X61.TXT{ENTER}{ENTER}{SNAP C:\S61D.TXT}
{F1}{SNAP C:\S61E.TXT}{ESC}
EOS
keys 62 <<'EOS'
{F1}{SNAP C:\S62A.TXT}{ESC}{SNAP C:\S62B.TXT}
EOS
keys 63 <<'EOS'
{ENTER}c\DEST\LOW.DAT{ENTER}{F1}{SNAP C:\S63A.TXT}{ESC}
EOS
# --- no memory to take back after a command
keys 65 <<'EOS'
{FAULT alloc 2}xecho ran >C:\X65.TXT{ENTER}{ENTER}{SNAP C:\S65A.TXT}
EOS

# --- the cache: directories shown before are shown again, sorted and
# narrowed, and their branches opened, without the disk being read
# (which the fault makes fail); tags do not outlast the visit
keys 80 <<'EOS'
{ENTER}t{ENTER}{DOWN}{FAULT find 1 99}
{UP}{SNAP C:\S80A.TXT}
{DOWN}{SNAP C:\S80B.TXT}
{UP}{ENTER}s{SNAP C:\S80C.TXT}
f{BS}{BS}{BS}*.txt{ENTER}{SNAP C:\S80D.TXT}
{ENTER}{RIGHT}{SNAP C:\S80E.TXT}
{DOWN}{DOWN}{SNAP C:\S80F.TXT}
{DOWN}{SNAP C:\S80G.TXT}
{RIGHT}{SNAP C:\S80H.TXT}{ESC}
{F1}{SNAP C:\S80I.TXT}{ESC}
EOS

# --- the cache after copy, move, delete, rename and a hex edit, and
# after a directory is made, renamed and removed
keys 81 <<'EOS'
{DOWN}{UP}{ENTER}c..\B{ENTER}
{DOWN}m..\B{ENTER}
{ENTER}{DOWN}{SNAP C:\S81A.TXT}
{UP}{SNAP C:\S81B.TXT}
{DOWN}{ENTER}dy
r{BS}{BS}{BS}{BS}{BS}{BS}{BS}ren.dat{ENTER}
{ENTER}{UP}{DOWN}{SNAP C:\S81C.TXT}
{UP}{F1}{SNAP C:\S81D.TXT}{ESC}
{ENTER}e41{F2}{ESC}{ESC}{F1}{SNAP C:\S81E.TXT}{ESC}
{ENTER}{LEFT}mmade{ENTER}
{DOWN}{DOWN}{DOWN}{DOWN}dy
{DOWN}{DOWN}{DOWN}{DOWN}{DOWN}r{BS}{BS}{BS}{BS}newn{ENTER}
{LEFT}{DOWN}{UP}{LEFT}{RIGHT}{END}{SNAP C:\S81G.TXT}
EOS

# --- the cache is passed over by F5, in the file window and in the
# tree, and emptied by running a command
keys 82 <<'EOS'
{DOWN}{UP}{ENTER}{FAULT find 1}{F5}{SNAP C:\S82A.TXT}
{F5}{SNAP C:\S82B.TXT}
{ENTER}{FAULT find 2}{F5}{SNAP C:\S82C.TXT}
{F5}xecho new >..\B\EXT.TXT{ENTER}{ENTER}
{F1}{SNAP C:\S82D.TXT}{ESC}
{DOWN}{DOWN}{SNAP C:\S82E.TXT}
EOS

# --- a disk that can be changed is read every time
keys 83 <<'EOS'
{DOWN}{UP}{F1}{SNAP C:\S83A.TXT}{ESC}
{FAULT find 1 99}{DOWN}{SNAP C:\S83B.TXT}
EOS

# --- a 1 KB cache: a directory too large for it is shown and not
# kept, and the listing used longest ago makes way for a new one
keys 84 <<'EOS'
{SNAP C:\S84A.TXT}{F1}{SNAP C:\S84B.TXT}{ESC}
{DOWN}{DOWN}{UP}{UP}{F1}{SNAP C:\S84C.TXT}{ESC}
{DOWN}{DOWN}{DOWN}{UP}{UP}{F1}{SNAP C:\S84D.TXT}{ESC}
{FAULT find 1 99}{DOWN}{SNAP C:\S84E.TXT}
{DOWN}{SNAP C:\S84F.TXT}
{UP}{UP}{SNAP C:\S84G.TXT}
{UP}{SNAP C:\S84H.TXT}
EOS

# --- no cache: asked for, and when DOS has no memory for it
keys 85 <<'EOS'
{DOWN}{F1}{SNAP C:\S85A.TXT}{ESC}
{FAULT find 1 99}{UP}{SNAP C:\S85B.TXT}
EOS
keys 86 <<'EOS'
{F1}{SNAP C:\S86A.TXT}{ESC}
EOS
keys 87 <<'EOS'
{F1}{SNAP C:\S87A.TXT}{ESC}
EOS
keys 92 <<'EOS'
{F1}{SNAP C:\S92A.TXT}{ESC}
EOS
keys 88 <<'EOS'
{FAULT alloc 3}xecho ran >C:\X88.TXT{ENTER}{ENTER}
{DOWN}{UP}{SNAP C:\S88A.TXT}{F1}{SNAP C:\S88B.TXT}{ESC}
{FAULT find 1 99}{DOWN}{SNAP C:\S88C.TXT}
EOS

# --- the header's clock: it goes on while the program waits, in the
# tree and in the file window, past noon and past midnight with the
# date; and a long path stops short of it
keys 94 <<'EOS'
{SNAP C:\S94A.TXT}{WAIT 6}{SNAP C:\S94B.TXT}
{F1}{SNAP C:\S94C.TXT}{ESC}{SNAP C:\S94D.TXT}
EOS
keys 95 <<'EOS'
{ENTER}{SNAP C:\S95A.TXT}{WAIT 6}{SNAP C:\S95B.TXT}
EOS
# --- V's hex display moves by rows and pages and has no cursor; the
# hex editor keeps its cursor.  The files are BIN.DAT, EMPTY.DAT and
# SHORT.DAT.
keys 117 <<'EOS'
{ENTER}v{SNAP C:\S117A.TXT}{ATTR C:\S117B.TXT}
{DOWN}{SNAP C:\S117C.TXT}{DOWN}{DOWN}{UP}{SNAP C:\S117D.TXT}
{RIGHT}{RIGHT}{LEFT}{SNAP C:\S117E.TXT}
{PGDN}{SNAP C:\S117F.TXT}{PGDN}{SNAP C:\S117G.TXT}{PGDN}{SNAP C:\S117H.TXT}
{DOWN}{PGDN}{SNAP C:\S117I.TXT}{PGUP}{SNAP C:\S117J.TXT}
{HOME}{SNAP C:\S117K.TXT}{UP}{PGUP}{SNAP C:\S117L.TXT}{END}{SNAP C:\S117M.TXT}
g1F5{ENTER}{SNAP C:\S117N.TXT}{F5}3ff{ENTER}{SNAP C:\S117O.TXT}
g9999{ENTER}{SNAP C:\S117P.TXT}g{ESC}{SNAP C:\S117Q.TXT}
t{SNAP C:\S117R.TXT}h{SNAP C:\S117S.TXT}e7A{TAB}zz{F2}{SNAP C:\S117T.TXT}{ATTR C:\S117U.TXT}{ESC}
e{DOWN}{RIGHT}{SNAP C:\S117V.TXT}{ATTR C:\S117W.TXT}{PGDN}{END}{SNAP C:\S117X.TXT}{ESC}{ESC}
{DOWN}v{SNAP C:\S117Y.TXT}h{SNAP C:\S117Z.TXT}{DOWN}{PGDN}{END}g10{ENTER}{SNAP C:\S117AA.TXT}{ESC}
{DOWN}v{SNAP C:\S117AB.TXT}{DOWN}{PGDN}{END}{SNAP C:\S117AC.TXT}g13{ENTER}{SNAP C:\S117AD.TXT}{ESC}
EOS
# --- the command rows are written once each when a modifier key goes
# down or comes up: three rows written, counted in the test build
keys 116 <<'EOS'
{CALLS menu C:\N116A.TXT}{MOD CTRL}{CALLS menu C:\N116B.TXT}{MOD ALT}{CALLS menu C:\N116C.TXT}
{MOD BOTH}{CALLS menu C:\N116D.TXT}{SNAP C:\S116A.TXT}{ATTR C:\S116B.TXT}
{MOD NONE}{CALLS menu C:\N116E.TXT}{SNAP C:\S116C.TXT}
{ENTER}{CALLS menu C:\N116F.TXT}{MOD CTRL}{CALLS menu C:\N116G.TXT}{SNAP C:\S116D.TXT}
{MOD NONE}{CALLS menu C:\N116H.TXT}{SNAP C:\S116E.TXT}
{MOD NONE}{IDLE 50}{CALLS menu C:\N116I.TXT}
EOS
# --- the text editor past column 65,535: the cursor, the sideways
# scroll, typing there, and the column kept from line to line
keys 115 <<'EOS'
{ENTER}e{END}{SNAP C:\S115A.TXT}
{LEFT}{LEFT}{LEFT}{LEFT}{LEFT}{LEFT}{LEFT}{LEFT}{SNAP C:\S115B.TXT}{LEFT}{SNAP C:\S115C.TXT}
X{SNAP C:\S115D.TXT}{END}{DOWN}{SNAP C:\S115E.TXT}{END}{SNAP C:\S115F.TXT}
{DOWN}{SNAP C:\S115G.TXT}{UP}{SNAP C:\S115H.TXT}{UP}{SNAP C:\S115I.TXT}
{HOME}{RIGHT}{SNAP C:\S115J.TXT}{F2}{ESC}
EOS
# --- the room on the disk after the text editor: a file grown past a
# cluster, shrunk back under it, viewed and left unchanged, and saved
# after a save that left the old file under another name
keys 114 <<'EOS'
{ENTER}{SNAP C:\S114A.TXT}
e12345678901234567890{F2}{ESC}{SNAP C:\S114B.TXT}
e{^Y}{F2}{ESC}{SNAP C:\S114C.TXT}
{CALLS free C:\N114A.TXT}v{ESC}e{ESC}e{RIGHT}{ESC}{CALLS free C:\N114B.TXT}
ex{FAULT rename 2 2}{F2}{ESC}{ESC}{F2}{ESC}{SNAP C:\S114D.TXT}
EOS
# --- the attribute prompt names the attributes in the order they are
# shown, for one file and for tagged files; they may be typed in any
# order (on the floppy, where attributes are real)
keys 113 <<'EOS'
{ENTER}a{SNAP C:\S113A.TXT}+hsr{ENTER}{SNAP C:\S113B.TXT}
a{SNAP C:\S113C.TXT}-s -h -r{ENTER}{SNAP C:\S113D.TXT}
{^T}{^A}{SNAP C:\S113E.TXT}-a+r{ENTER}{SNAP C:\S113F.TXT}
{^A}+a-r{ENTER}{^U}{SNAP C:\S113G.TXT}
EOS
# --- large files: tagging one does not change the size shown, and the
# sizes sort and add up as their bytes
keys 112 <<'EOS'
{ENTER}{SNAP C:\S112A.TXT}{^T}{SNAP C:\S112B.TXT}{^U}{SNAP C:\S112C.TXT}
{DOWN}t{SNAP C:\S112D.TXT}{^U}ss{SNAP C:\S112E.TXT}
EOS
# --- a clock that has stopped is asked the time twice a second, not at
# every look for a key: the calls are counted over four seconds, and
# over 500 looks made at once
keys 111 <<'EOS'
{FAULT clock 1 60000}{WAIT 2}{SNAP C:\S111A.TXT}
{CALLS clock C:\N111A.TXT}{WAIT 4}{CALLS clock C:\N111B.TXT}
{IDLE 500}{CALLS clock C:\N111C.TXT}{SNAP C:\S111B.TXT}
EOS
keys 97 <<'EOS'
{ENTER}{SNAP C:\S97A.TXT}tt{SNAP C:\S97B.TXT}
{ENTER}{SNAP C:\S97C.TXT}
EOS
# --- the right-hand panel: the filespec, the disk, and the directory's
# total, matching and tagged files, with the file or directory at the
# cursor; the totals after copies onto and beside a file not shown
keys 98 <<'EOS'
{SNAP C:\S98A.TXT}
f{BS}{BS}{BS}*.txt{ENTER}{ENTER}tt{DOWN}{SNAP C:\S98B.TXT}
{DOWN}{SNAP C:\S98C.TXT}
EOS
keys 99 <<'EOS'
f{BS}{BS}{BS}*.txt{ENTER}{ENTER}{SNAP C:\S99A.TXT}
cNEW.DAT{ENTER}{SNAP C:\S99B.TXT}
cTWO.DAT{ENTER}y{SNAP C:\S99C.TXT}
EOS
# --- V: a binary file opens in hex and cannot be changed there; text,
# also with escape and end-of-file characters, and an empty file open
# as text
keys 100 <<'EOS'
{ENTER}v{SNAP C:\S100A.TXT}{ESC}
{DOWN}v{SNAP C:\S100B.TXT}
e7A{TAB}zz{F2}{SNAP C:\S100C.TXT}
{PGDN}{SNAP C:\S100D.TXT}{END}{SNAP C:\S100E.TXT}
g100{ENTER}{SNAP C:\S100F.TXT}
t{SNAP C:\S100G.TXT}h{SNAP C:\S100H.TXT}{ESC}{SNAP C:\S100I.TXT}
{DOWN}v{SNAP C:\S100J.TXT}{ESC}
{DOWN}v{SNAP C:\S100K.TXT}h{SNAP C:\S100L.TXT}e41{F2}{SNAP C:\S100M.TXT}{ESC}
EOS
# --- E: text in the text editor, anything else in the hex editor.
# The files are, in order: BIG.TXT, BIN.DAT, EMPTY.TXT, KEEP.TXT,
# LONG.TXT, NOTE.TXT, UNIX.TXT.
keys 101 <<'EOS'
{ENTER}e{SNAP C:\S101A.TXT}{ESC}{SNAP C:\S101B.TXT}{ESC}{ESC}
{DOWN}e{SNAP C:\S101C.TXT}{ESC}{ESC}
{DOWN}enew{ENTER}{SNAP C:\S101D.TXT}{F2}{SNAP C:\S101E.TXT}{ESC}
{DOWN}e{SNAP C:\S101F.TXT}{ESC}
{DOWN}e{END}{SNAP C:\S101G.TXT}{HOME}{SNAP C:\S101H.TXT}{ESC}
{DOWN}e{END}!{DOWN}{HOME}{DEL}S{DOWN}third{ENTER}extra{^Y}
{^PGUP}{DOWN}{HOME}{BS}{ENTER}{^PGDN}{SNAP C:\S101I.TXT}
{ESC}{SNAP C:\S101J.TXT}y{SNAP C:\S101K.TXT}
{DOWN}e{END}x{F2}{ESC}
ezzz{ESC}{SNAP C:\S101L.TXT}n{SNAP C:\S101M.TXT}
EOS
# --- a hidden file stays hidden when saved; a read-only one is not
# opened
keys 102 <<'EOS'
{ENTER}e{END}!{F2}{ESC}{SNAP C:\S102A.TXT}
{DOWN}e{SNAP C:\S102B.TXT}{ESC}{SNAP C:\S102C.TXT}
EOS
# --- a save that fails leaves the file as it was: creating the new
# file, writing it, and putting it in the old one's place
keys 103 <<'EOS'
{ENTER}ex{FAULT creat 1}{F2}{SNAP C:\S103A.TXT}{ESC}
{FAULT write 1}{F2}{SNAP C:\S103B.TXT}{ESC}
{FAULT rename 2}{F2}{SNAP C:\S103C.TXT}{ESC}
{SNAP C:\S103D.TXT}{ESC}n{SNAP C:\S103E.TXT}
EOS
# --- the colours: XTreeGold's on a colour display, in the tree, the
# file window with a tagged file, a question, the viewer and the help;
# and the monochrome set
keys 109 <<'EOS'
{ATTR C:\S109A.TXT}{ENTER}{ATTR C:\S109B.TXT}t{ATTR C:\S109C.TXT}{UP}{ATTR C:\S109D.TXT}
u{UP}d{ATTR C:\S109E.TXT}{ESC}{DOWN}{DOWN}{DOWN}v{ATTR C:\S109F.TXT}{ESC}
{F1}{ATTR C:\S109G.TXT}{ESC}
{MOD CTRL}{ATTR C:\S109H.TXT}{MOD NONE}
EOS
keys 110 <<'EOS'
{ATTR C:\S110A.TXT}{ENTER}t{ATTR C:\S110B.TXT}
EOS
# --- the command rows follow Ctrl and Alt as they are held and let go,
# in the tree and in the file window, and not under a prompt or in the
# viewer.  {MOD} says what is held and nothing of the keys: a Ctrl
# command is its own key, {^T}, with or without {MOD CTRL} before it.
keys 104 <<'EOS'
{SNAP C:\S104A.TXT}{MOD CTRL}{SNAP C:\S104B.TXT}{MOD ALT}{SNAP C:\S104C.TXT}
{MOD BOTH}{SNAP C:\S104D.TXT}{MOD NONE}{SNAP C:\S104E.TXT}
{ENTER}{SNAP C:\S104F.TXT}{MOD CTRL}{SNAP C:\S104G.TXT}{MOD ALT}{SNAP C:\S104H.TXT}
{MOD BOTH}{SNAP C:\S104I.TXT}{MOD CTRL}{SNAP C:\S104J.TXT}{MOD NONE}{SNAP C:\S104K.TXT}
{MOD CTRL}s{SNAP C:\S104L.TXT}{MOD NONE}{SNAP C:\S104M.TXT}
{MOD CTRL}{^T}{SNAP C:\S104U.TXT}{MOD NONE}{SNAP C:\S104V.TXT}
{MOD CTRL}{^U}{SNAP C:\S104W.TXT}{MOD NONE}{SNAP C:\S104X.TXT}
{^T}{SNAP C:\S104AA.TXT}{^U}{SNAP C:\S104AB.TXT}
f{BS}{BS}{BS}*.txt{ENTER}{MOD CTRL}{^T}{SNAP C:\S104Y.TXT}{^U}{MOD NONE}{SNAP C:\S104Z.TXT}
f{BS}{BS}{BS}{BS}{BS}*.*{ENTER}{SNAP C:\S104AC.TXT}{DOWN}
d{MOD CTRL}{SNAP C:\S104N.TXT}{ESC}{SNAP C:\S104O.TXT}{MOD NONE}{SNAP C:\S104P.TXT}
v{MOD ALT}{SNAP C:\S104Q.TXT}{ESC}{SNAP C:\S104R.TXT}{MOD NONE}
{MOD CTRL}{ESC}{SNAP C:\S104S.TXT}{MOD NONE}{SNAP C:\S104T.TXT}
EOS
# --- Enter with room for two bytes, none and one: both bytes go in or
# neither does.  1,022 characters leave two bytes.
keys 105 <<'EOS'
{ENTER}e
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx
{SNAP C:\S105A.TXT}{ENTER}{SNAP C:\S105B.TXT}{F2}
{ENTER}{SNAP C:\S105C.TXT}{ESC}{SNAP C:\S105D.TXT}
{BS}x{F2}{SNAP C:\S105E.TXT}
{ENTER}{SNAP C:\S105F.TXT}{ESC}{SNAP C:\S105G.TXT}
x{SNAP C:\S105H.TXT}{ESC}{SNAP C:\S105I.TXT}{ESC}{SNAP C:\S105J.TXT}
EOS
# --- a save whose new file cannot be closed, opened or measured, or
# is not the length of the text, leaves the file as it was
keys 106 <<'EOS'
{ENTER}ex{FAULT close 1}{F2}{SNAP C:\S106A.TXT}{ESC}
{FAULT open 1}{F2}{SNAP C:\S106B.TXT}{ESC}
{FAULT seek 1}{F2}{SNAP C:\S106C.TXT}{ESC}
{FAULT lost 1}{F2}{SNAP C:\S106D.TXT}{ESC}
{FAULT unlink 1}{FAULT write 1}{F2}{SNAP C:\S106E.TXT}{ESC}{SNAP C:\S106F.TXT}{ESC}
{SNAP C:\S106G.TXT}{ESC}n{SNAP C:\S106H.TXT}
EOS
# --- the new file cannot be renamed into place and the old one cannot
# be put back: it is kept, whole, under the name shown; the text can
# still be saved
keys 107 <<'EOS'
{ENTER}ex{FAULT rename 2 2}{F2}{SNAP C:\S107A.TXT}{ESC}{SNAP C:\S107B.TXT}{ESC}
{SNAP C:\S107C.TXT}{ESC}{SNAP C:\S107D.TXT}{ESC}
{FAULT write 1}{F2}{SNAP C:\S107E.TXT}{ESC}
{SNAP C:\S107F.TXT}{F2}{SNAP C:\S107G.TXT}{ESC}{SNAP C:\S107H.TXT}
EOS
keys 96 <<'EOS'
{SNAP C:\S96A.TXT}
EOS

cat > c/steps.bat <<'EOS'

@echo off
grtree --version >o1.txt
call rc 1
grtree --help >o2.txt
call rc 2
grtree -h >o3.txt
call rc 3
grtree --bogus >o4.txt
call rc 4
grtree C:\T extra >o5.txt
call rc 5
grtree C:\NOPE >o6.txt
call rc 6
grtree --keys=NOPE.TXT >o7.txt
call rc 7
grtree --keys=K10.TXT
call rc 10
grtree --keys=K11.TXT C:\T
call rc 11
grtree --mono --keys=K12.TXT \T
call rc 12
grtree --keys=K13.TXT C:\T
call rc 13
grtree --keys=K14.TXT C:\T
call rc 14
grtree --keys=K15.TXT C:\T
call rc 15
grtree --keys=K16.TXT A:\DEL
call rc 16
grtree --keys=K17.TXT A:\ATT
call rc 17
grtree --keys=K18.TXT
call rc 18
grtree --keys=K19.TXT C:\X
call rc 19
cd >cwd.txt
grtree --keys=K20.TXT C:\V
call rc 20
grtree --keys=K21.TXT C:\V
call rc 21
grtree --keys=K22.TXT C:\V
call rc 22
grtree --keys=K23.TXT A:\HEX
call rc 23
grtree --keys=K24.TXT C:\BIG
call rc 24
grtree --keys=K25.TXT C:\WIDE
call rc 25
grtree --keys=K26.TXT C:\V
call rc 26
grtree --keys=K27.TXT
call rc 27
grtree --keys=K28.TXT
call rc 28
grtree --keys=K29.TXT C:\V
call rc 29
grtree --keys=K30.TXT C:\X
call rc 30
set GRTREE_VIEW=C:\VW.BAT
set GRTREE_EDIT=C:\ED.BAT
grtree --keys=K31.TXT C:\X
call rc 31
set GRTREE_VIEW=
set GRTREE_EDIT=
grtreef --version >o39.txt
grtreef --keys=K40.TXT C:\Z\F1
call rc 40
grtreef --keys=K41.TXT C:\Z\F2
call rc 41
grtreef --keys=K42.TXT C:\Z\F3
call rc 42
grtreef --keys=K43.TXT C:\Z\M1
call rc 43
grtreef --keys=K44.TXT C:\Z\M2
call rc 44
grtreef --keys=K45.TXT C:\Z\M3
call rc 45
grtreef --keys=K46.TXT C:\Z\X1
call rc 46
grtreef --keys=K47.TXT C:\Z\X2
call rc 47
grtreef --keys=K48.TXT C:\V
call rc 48
grtreef --keys=K49.TXT C:\Z\H
call rc 49
grtreef --keys=K50.TXT C:\Z\P1
call rc 50
grtreef --keys=K51.TXT C:\Z\P2
call rc 51
grtreef --keys=K52.TXT C:\Z\P3
call rc 52
grtreef --keys=K53.TXT C:\Z\P4
call rc 53
grtree --keys=K54.TXT C:\Z\DEV
call rc 54
grtree --keys=K55.TXT A:\RO
call rc 55
grtreef --keys=K70.TXT C:\Z\S1
call rc 70
grtreef --keys=K71.TXT C:\Z\S2
call rc 71
grtreef --keys=K72.TXT C:\Z\S3
call rc 72
grtreef --keys=K73.TXT A:\DR
call rc 73
grtreef --keys=K74.TXT A:\MR
call rc 74
grtreef --keys=K80.TXT C:\Z\ZC\N\A
call rc 80
grtree --keys=K81.TXT C:\Z\ZC\O\A
call rc 81
grtreef --keys=K82.TXT C:\Z\ZC\X\A
call rc 82
grtreef --keys=K83.TXT A:\ATT
call rc 83
grtreef --cache=1 --keys=K84.TXT C:\Z\ZC\E\E0
call rc 84
grtreef --cache=0 --keys=K85.TXT C:\Z\ZC\N\A
call rc 85
set GRTREE_CACHE=0
grtree --keys=K86.TXT C:\Z\ZC\N\A
call rc 86
set GRTREE_CACHE=2
grtree --cache=1 --keys=K87.TXT C:\Z\ZC\N\A
call rc 87
set GRTREE_CACHE=64
grtree --keys=K86.TXT C:\Z\ZC\N\A >o89.txt
call rc 89
grtree --cache=1 --keys=K92.TXT C:\Z\ZC\N\A
call rc 92
grtree --help >o93.txt
call rc 93
set GRTREE_CACHE=
grtree --cache=x --keys=K86.TXT C:\Z\ZC\N\A >o90.txt
call rc 90
grtree --cache= --keys=K86.TXT C:\Z\ZC\N\A >o91.txt
call rc 91
grtreef --keys=K88.TXT C:\Z\ZC\N\A
call rc 88
hog 100 C:\GRTREE.EXE --keys=K61.TXT C:\BIG >o60.txt
call rc 60
hog 300 C:\GRTREE.EXE --keys=K61.TXT C:\BIG
call rc 61
hog 1400 C:\GRTREE.EXE --keys=K62.TXT C:\BIG
call rc 62
hog 300 C:\GRTREE.EXE --keys=K63.TXT C:\V
call rc 63
set GRTREE_FAULT=alloc 2
grtreef --keys=K10.TXT >o64.txt
call rc 64
set GRTREE_FAULT=
grtreef --keys=K65.TXT C:\X
call rc 65
grtreef --keys=K114.TXT A:\AS
call rc 114
grtree --keys=K97.TXT A:\COL
call rc 97
grtree --keys=K98.TXT A:\COL
call rc 98
grtree --keys=K99.TXT C:\Z\ZC\T2
call rc 99
grtree --keys=K100.TXT C:\Z\ZC\VB
call rc 100
grtree --keys=K101.TXT C:\Z\ZC\ED
call rc 101
grtree --keys=K102.TXT A:\ED
call rc 102
grtreef --keys=K103.TXT C:\Z\ZC\EF
call rc 103
grtree --keys=K109.TXT C:\Z\ZC\ED
call rc 109
grtree --mono --keys=K110.TXT C:\Z\ZC\ED
call rc 110
grtree --keys=K104.TXT C:\Z\ZC\ED
call rc 104
grtree --keys=K105.TXT C:\Z\ZC\EG
call rc 105
grtreef --keys=K106.TXT C:\Z\ZC\EI
call rc 106
grtreef --keys=K107.TXT C:\Z\ZC\EH
call rc 107
grtree --keys=K96.TXT C:\Z\ZC\P\AAAAAAAA\BBBBBBBB\CCCCCCCC\DDDDDDDD\EEEEEEEE\FFFFFFFF
call rc 96
grtree --keys=K117.TXT C:\Z\ZC\HV
call rc 117
grtreef --keys=K116.TXT C:\Z\ZC\ED
call rc 116
grtree --keys=K115.TXT C:\Z\ZC\EW
call rc 115
grtree --keys=K113.TXT A:\AP
call rc 113
grtree --keys=K112.TXT C:\Z\ZC\SZ
call rc 112
grtreef --keys=K111.TXT C:\T
call rc 111
time 11:59:56
grtree --keys=K94.TXT C:\T
call rc 94
time 23:59:56
grtree --keys=K95.TXT C:\T
call rc 95
EOS

# DOSBox-X starts with the host's date, which steps 94 and 95 show
today=$(date +%m-%d-%y)
tomorrow=$(date -d tomorrow +%m-%d-%y)

SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 600 \
    "$DOSBOX" -defaultconf -silent -nogui -nomenu \
    -set "cpu cycles=max" \
    -c "mount c \"$work/c\"" \
    -c "imgmount a \"$work/fd.img\" -t floppy" \
    -c "c:" -c "steps.bat" -c "exit" >dosbox.log 2>&1

# ------------------------------------------------------------------
# checks

ok()     { pass=$((pass + 1)); }
not_ok() { echo "FAIL: $*"; fail=$((fail + 1)); }

# check NAME COMMAND...
check() {
    name=$1
    shift
    if "$@"; then ok; else not_ok "$name"; fi
}

# rc STEP EXPECTED-STATUS
rc() {
    got=$(tr -d ' \r' < "c/R$1.TXT" 2>/dev/null | sed 's/^rc//')
    if [ "$got" = "$2" ]; then
        ok
    else
        not_ok "step $1: exit status ${got:-missing}, expected $2"
    fi
}

# expect STEP < expected-lines; compares ON.TXT with CRs removed
expect() {
    tr -d '\r' < "c/O$1.TXT" 2>/dev/null > got.txt
    cat > want.txt
    if cmp -s got.txt want.txt; then
        ok
    else
        not_ok "step $1: output differs"
        diff want.txt got.txt | sed 's/^/    /'
    fi
}

# screen NAME: the snapshot SNAME.TXT, CRs removed, on standard output
screen() {
    tr -d '\r' < "c/S$1.TXT" 2>/dev/null
}

# f NAME.EXT: the name as the file list shows it, the stem in 8
# columns, a dot and the extension in 3
f() {
    case $1 in
    *.*) printf '%-8s.%-3s' "${1%%.*}" "${1#*.}" ;;
    *)   printf '%-8s.   ' "$1" ;;
    esac
}

# has NAME TEXT: the screen has the text
has() {
    if screen "$1" | grep -qF -e "$2"; then
        ok
    else
        not_ok "screen $1: no \"$2\""
        screen "$1" | sed 's/^/    | /'
    fi
}

# hasnt NAME TEXT: the screen exists and does not have the text
hasnt() {
    if [ -f "c/S$1.TXT" ] && ! screen "$1" | grep -qF -e "$2"; then
        ok
    else
        not_ok "screen $1: missing, or has \"$2\""
    fi
}

# colour NAME ROW COL ATTR: the cell of the {ATTR} file S<NAME>.TXT
# has the attribute, in hex; rows and columns from 0
colour() {
    got=$(tr -d '\r' < "c/S$1.TXT" 2>/dev/null | sed -n "$(($2 + 1))p" | cut -c$(($3 * 2 + 1))-$(($3 * 2 + 2)))
    if [ "$got" = "$4" ]; then
        ok
    else
        not_ok "colours $1: row $2 column $3 is \"$got\", not $4"
    fi
}

# row NAME N REGEX: row N of the screen, from 0, matches
row() {
    if screen "$1" | sed -n "$(($2 + 1))p" | grep -Eq -e "$3"; then
        ok
    else
        not_ok "screen $1: row $2 is not $3"
        screen "$1" | sed 's/^/    | /'
    fi
}

# colours NAME ATTR...: every cell of the {ATTR} file has one of the
# attributes, and each of them is on the screen
colours() {
    name=$1
    shift
    got=$(tr -d '\r' < "c/S$name.TXT" 2>/dev/null | fold -w 2 | sort -u | tr '\n' ' ')
    if [ "$got" = "$* " ]; then
        ok
    else
        not_ok "colours $name: the screen has $got, not $*"
    fi
}

# order NAME TEXT...: the texts are on the screen, in that order
order() {
    name=$1
    shift
    last=0
    for t in "$@"; do
        n=$(screen "$name" | grep -nF -e "$t" | head -1 | cut -d: -f1)
        if [ -z "$n" ] || [ "$n" -le "$last" ]; then
            not_ok "screen $name: \"$t\" missing or out of order"
            return
        fi
        last=$n
    done
    ok
}

# figure NAME HEADING LABEL VALUE: under the heading in the right-hand
# panel (Total, Matching, Tagged, Available, Current), the line with
# the label ends in the value, a blank and the border
figure() {
    if screen "$1" | grep -F -A2 -e "$2" |
            grep -q -e " $3  *$4 .\$"; then
        ok
    else
        not_ok "screen $1: $2 $3 is not $4"
        screen "$1" | sed 's/^/    | /'
    fi
}

# On the floppy image.  mattrib finds hidden and system files, which
# mdir leaves out; fd_attr FILE is its attribute letters as one word.
fd_has()   { mattrib -i fd.img "::$1" >/dev/null 2>&1; }
fd_hasnt() { ! fd_has "$1"; }
fd_attr() {
    mattrib -i fd.img "::$1" 2>/dev/null | sed 's/::.*//' | tr -d ' \n'
}

# attr_is FILE LETTERS
attr_is() {
    got=$(fd_attr "$1")
    if [ "$got" = "$2" ]; then
        ok
    else
        not_ok "$1: attributes ${got:-none}, expected $2"
    fi
}

# options and operands
rc 1 0
expect 1 <<EOS
grtree (dos-grtree16) $(cat "$top/VERSION")
EOS
rc 2 0
check "step 2: help" grep -q '^Usage: grtree' c/O2.TXT
rc 3 0
check "step 3: -h same as --help" cmp -s c/O2.TXT c/O3.TXT
rc 4 1
expect 4 < /dev/null
rc 5 1
rc 6 1
rc 7 1

# the tree
rc 10 0
has 10A 'Path: C:\'
# the header: the path, and the date and time at the right
clock='[01][0-9]-[0-3][0-9]-[0-9][0-9] [ 1][0-9]:[0-5][0-9]:[0-5][0-9] [ap]m'
# header NAME REGEX: the first line of the screen matches
header() {
    if screen "$1" | head -1 | grep -Eq -e "$2"; then
        ok
    else
        not_ok "screen $1: the header is not $2"
        screen "$1" | head -1 | sed 's/^/    | /'
    fi
}
header 10A "^ Path: C:\\\\ {49}$clock ?\$"
order 10A '+BIG' '+DEST' '+GAMES' '+T' '+V' '+WIDE' '+X'
has 10A "$(f GRTREE.EXE)"
has 10A 'DIR       Delete  Filespec'
has 10B 'Path: C:\T'
has 10B "$(f ONE.TXT)"
has 10C 'Path: C:\T\SUB'
order 10C '-T' 'OTHER' "$(f IN.TXT)"
has 10D 'Path: C:\T'
hasnt 10D 'OTHER'
has 10D '+T'
has 10E "GR-Tree $(cat "$top/VERSION")"
has 10E 'tag by wildcard'
has 10F 'Quit GR-Tree?'

# the file window
rc 11 0
has 11A 'FILE      Attrib  Copy'
order 11A "$(f ONE.TXT)" "$(f THREE.TXT)" "$(f TWO.DAT)"
# the columns: name, size, attributes, date, time
has 11A 'ONE     .TXT       14 '
has 11A ' 2-03-01  4:05:06 am'
has 11A 'TWO     .DAT    5,000 '
figure 11A Matching Files 3
figure 11A Matching Bytes 5,314
has 11B 'Sort:ext'
order 11B "$(f TWO.DAT)" "$(f ONE.TXT)" "$(f THREE.TXT)"
has 11C 'Sort:size'
order 11C "$(f TWO.DAT)" "$(f THREE.TXT)" "$(f ONE.TXT)"
has 11D 'Sort:date'
order 11D "$(f THREE.TXT)" "$(f ONE.TXT)"
has 11E '*.TXT'
order 11E "$(f THREE.TXT)" "$(f ONE.TXT)"
hasnt 11E "$(f TWO.DAT)"
figure 11E Matching Files 2

# tagging
rc 12 0
figure 12A Tagged Files 1
figure 12A Tagged Bytes 14
figure 12B Tagged Files 2
figure 12B Tagged Bytes 314
figure 12C Tagged Files 0
figure 12D Tagged Files 3
figure 12D Tagged Bytes 5,314
figure 12E Tagged Files 1
figure 12E Tagged Bytes 5,000
figure 12F Tagged Files 2
figure 12F Tagged Bytes 5,014

# copy
rc 13 0
order 13A "$(f COPY1.TXT)" "$(f ONE.TXT)" "$(f THREE.TXT)"
figure 13A Matching Files 4
has 13B 'Replace the existing file?'
has 13B 'C:\DEST\ONE.TXT'
has 13D 'Cannot copy THREE.TXT'
has 13D 'Source and destination are the same file'
has 13E 'The destination directory does not exist'
has 13F 'Not a valid destination'
has 13G 'Source and destination are the same file'
# step 15 moves the copy to GAMES
check "step 13: copy to a new name" cmp -s c/T/ONE.TXT c/GAMES/COPY1.TXT
check "step 13: the copy has the file's time" \
    sh -c '[ "$(date -r c/GAMES/COPY1.TXT +%Y%m%d%H%M)" = 200102030405 ]'
rc 14 0
check "step 14: replaced when the user says yes" cmp -s c/T/THREE.TXT c/DEST/ONE.TXT

# tagged copy and move
rc 15 0
check "step 15: tagged copy to A:" sh -c '
    for f in COPY1.TXT ONE.TXT THREE.TXT TWO.DAT; do
        mcopy -n -i fd.img ::$f fd.$f || exit 1
    done
    cmp -s fd.ONE.TXT c/T/ONE.TXT && cmp -s fd.THREE.TXT c/T/THREE.TXT'
check "step 15: tagged move" test -f c/GAMES/COPY1.TXT -a ! -e c/T/COPY1.TXT
hasnt 15A "$(f COPY1.TXT)"
figure 15A Tagged Files 0
check "step 15: move to another drive" sh -c '
    mcopy -n -i fd.img ::MOVED.DAT fd.MOVED.DAT &&
    [ "$(wc -c < fd.MOVED.DAT)" -eq 5000 ] && [ ! -e c/T/TWO.DAT ]'
hasnt 15B "$(f TWO.DAT)"
figure 15B Matching Files 2

# delete
rc 16 0
has 16A 'Delete D1.TXT?'
has 16B 'Delete 2 tagged files?'
order 16C "$(f KEEP.TXT)" "$(f RO.TXT)" "$(f RO2.TXT)" "$(f RO3.TXT)"
hasnt 16C "$(f D2.TXT)"
has 16D 'RO.TXT is read-only. Delete it anyway?'
has 16E "$(f KEEP.TXT)"
figure 16E Matching Files 1
check "step 16: only KEEP.TXT is left" sh -c '
    [ "$(mdir -i fd.img -b ::DEL | tr -d "\r")" = "::/DEL/KEEP.TXT" ]'

# rename and attributes
rc 17 0
order 17A "$(f NEW.TXT)" "$(f X2.TXT)" "$(f X3.TXT)"
hasnt 17A "$(f X1.TXT)"
has 17B 'Cannot rename NEW.TXT'
has 17B 'That name is already used'
has 17C 'ra.h'
has 17D 'Not an attribute change'
check "step 17: renamed" fd_has ATT/NEW.TXT
check "step 17: the old name is gone" fd_hasnt ATT/X1.TXT
attr_is ATT/NEW.TXT AHR
attr_is ATT/X2.TXT S
attr_is ATT/X3.TXT S

# directories
rc 18 0
order 18A 'GAMES' 'NEWDIR' '+T'
has 18B 'Path: C:\RENAMED'
hasnt 18B 'NEWDIR'
has 18C 'Remove the directory C:\RENAMED?'
hasnt 18D 'RENAMED'
has 18D 'Path: C:\'
has 18E 'Cannot remove C:\T'
has 18E 'It is not empty, or it is in use'
has 18F 'The root directory cannot be removed'
has 18G 'That name is already used'
has 18H 'Not a valid directory name'
check "step 18: the directory was removed" test ! -e c/NEWDIR -a ! -e c/RENAMED
check "step 18: a directory with files was not" test -f c/T/ONE.TXT

# running programs
rc 19 0
has 19A 'Path: C:\X'
has 19A "$(f RAN.TXT)"
check "step 19: a DOS command ran in the directory" cmp -s c/X/A.TXT c/X/RAN.TXT
check "step 19: a program ran, with memory for it" \
    grep -q '^grtree (dos-grtree16)' c/NEST.TXT
has 19B 'Command to run in this directory:'
has 19B 'HELLO.BAT'
has 19C 'FILE      Attrib'
has 19C "$(f OUT.TXT)"
check "step 19: a batch file ran" grep -q ran c/X/OUT.TXT
check "step 19: the current directory is as it was" \
    sh -c '[ "$(tr -d "\r" < c/CWD.TXT)" = "C:\\" ]'

# the text viewer
rc 20 0
has 20A 'View: C:\V\LINES.TXT'
has 20A '276,000 bytes'
order 20A 'line 00001 of' 'line 00023 of'
hasnt 20A 'line 00024'
order 20B 'line 00023 of' 'line 00045 of'
hasnt 20B 'line 00022'
order 20C 'line 05979 of' 'line 06000 of'
hasnt 20C 'line 05978'
order 20D 'line 05935 of' 'line 05957 of'
hasnt 20D 'line 05934'
order 20E 'line 00002 of' 'line 00024 of'
hasnt 20E 'line 00001'
has 20F 'Hex:  C:\V\LINES.TXT'
has 20F '00000000  6C 69 6E 65 20 30 30 30-30 31 20 6F 66 20 74 68   line 00001 of th'
has 20G 'line 00001 of'
check "step 20: a long line wraps at the edge" sh -c '
    tr -d "\r" < c/S20H.TXT | sed -n 2p | grep -qx "a\{80\}" &&
    tr -d "\r" < c/S20H.TXT | sed -n 3p | grep -qx "a\{20\}" &&
    tr -d "\r" < c/S20H.TXT | sed -n 4p | grep -qx "        END"'

# the hex editor
rc 21 0
has 21A '00000000  7A 7A 48 69 45 46 47 48-49 4A 4B 4C 4D 4E 4F 50   zzHiEFGHIJKLMNOP'
has 21A 'EDIT, not saved'
has 21B 'at 00012348 of 000186A0'
has 21B '00012340  53 54 55 56 57 78 79 7A-41'
hasnt 21C 'not saved'
has 21C 'EDIT'
has 21D 'at 0001869F of 000186A0'
has 21E 'Save the changes to the file?'
hasnt 21F 'EDIT'
rc 22 0
hasnt 22A 'EDIT'
has 22A '00000000  7A 7A 48 69 45'
has 22B 'at 00000010 of'
has 22C '00000000  7A 7A 48 69 21 46'
hasnt 22C 'not saved'
awk 'BEGIN { printf "zzHi" }' | dd of=bin.orig bs=1 conv=notrunc 2>/dev/null
awk 'BEGIN { printf "xyz" }' | dd of=bin.orig bs=1 seek=74565 conv=notrunc 2>/dev/null
awk 'BEGIN { printf "!" }' | dd of=bin.orig bs=1 seek=99999 conv=notrunc 2>/dev/null
awk 'BEGIN { printf "!" }' | dd of=bin.orig bs=1 seek=4 conv=notrunc 2>/dev/null
check "steps 21, 22: the file has the saved changes and no others" \
    cmp bin.orig c/V/BIN.DAT
rc 23 0
has 23A 'The file is read-only'
hasnt 23B 'EDIT'
has 23B 'Hex:  A:\HEX\R.DAT'

# more than the lists hold
rc 24 0
figure 24A Matching Files 2,000+
figure 24B Matching Files 100
rc 25 0
has 25A 'The tree is full'
has 25B 'D001'

# a full disk
rc 26 0
has 26A 'Cannot copy FULL.DAT'
has 26A 'The disk is full'
check "step 26: nothing is left of the copy" fd_hasnt FULL.DAT

# drives
rc 27 0
has 27A 'Path: A:\'
has 27A 'GRTEST'
has 27A "$(f MOVED.DAT)"
has 27B 'Q: cannot be used'
has 27B 'There is no such drive'

# a bad script
rc 28 2

# a file larger than conventional memory
rc 29 0
has 29A '00100000  62 69 67 00 00'
hasnt 29A 'not saved'
check "step 29: the bytes were written at 1 MB, and the length kept" sh -c '
    [ "$(wc -c < c/V/FULL.DAT)" -eq 1500000 ] &&
    [ "$(dd if=c/V/FULL.DAT bs=1 skip=1048576 count=3 2>/dev/null)" = big ] &&
    [ "$(tr -d "\0" < c/V/FULL.DAT)" = big ]'

# the external viewer and editor
rc 30 0
has 30A 'View: C:\X\A.TXT'
has 30B 'Edit: C:\X\A.TXT'
rc 31 0
check "step 31: GRTREE_VIEW ran on the file" grep -q "view A.TXT" c/VIEWED.TXT
check "step 31: GRTREE_EDIT ran on the file" grep -q "edit A.TXT" c/EDITED.TXT
has 31A 'FILE      Attrib'
has 31A 'Path: C:\X'

# ------------------------------------------------------------------
# failures (the test build)

# no_temp DIR...: no ~GRTnnn.$$$ file is left in the host directories
no_temp() {
    for d in "$@"; do
        if ls "$d" | grep -q '^~GRT'; then
            not_ok "$d: a temporary file is left"
            ls "$d" | sed 's/^/    /'
            return
        fi
    done
    ok
}
# fd_same FILE HOSTFILE: the file on the floppy has those contents
fd_same() {
    mcopy -n -i fd.img "::$1" fd.cmp 2>/dev/null && cmp -s fd.cmp "$2"
    r=$?
    rm -f fd.cmp
    return $r
}
fd_no_temp() {
    if mdir -i fd.img -a -b "::$1" 2>/dev/null | grep -q '~GRT'; then
        not_ok "A:$1: a temporary file is left"
    else
        ok
    fi
}

check "step 39: the test build says what it is" \
    grep -q "^grtree (dos-grtree16) $(cat "$top/VERSION") with fault injection" c/O39.TXT

# F1: a copy onto an existing file that fails
rc 40 0
for x in A B C D E F G H I J K L; do
    has 40$x 'Cannot copy SRC.TXT'
done
has 40A 'Access denied'
has 40B 'The source cannot be read'
has 40C 'Access denied'
has 40D 'The copy cannot be completed'
has 40E 'The date and time cannot be copied'
has 40F 'The date and time cannot be copied'
has 40G 'The attributes cannot be copied'
has 40H 'The attributes cannot be copied'
has 40I 'The copy cannot be checked'
has 40J 'The copy cannot be checked'
has 40K 'The existing file cannot be set aside'
has 40L 'Access denied'
figure 40M Matching Files 2
check "step 40: the existing file survived every failure" cmp -s old.txt c/Z/F1/OLD.TXT
check "step 40: so did the source" cmp -s new.txt c/Z/F1/SRC.TXT
no_temp c/Z/F1

rc 41 0
has 41A 'This file could not be removed and is left on the disk:'
has 41A 'C:\Z\F2\~GRT000.$$$'
has 41B 'Cannot copy SRC.TXT'
order 41C "$(f OLD.TXT)" "$(f SRC.TXT)" "$(f '~GRT000.$$$')"
figure 41C Matching Files 3
has 41D 'The existing file could not be put back. It is kept as:'
has 41D 'C:\Z\F2\~GRT002.$$$'
has 41E 'Cannot copy SRC.TXT'
hasnt 41F "$(f OLD.TXT)"
has 41F "$(f '~GRT002.$$$')"
check "step 41: the file that could not be put back is kept, whole" \
    cmp -s old.txt 'c/Z/F2/~GRT002.$$$'
check "step 41: the unfinished copy that could not be removed is there" \
    test -f 'c/Z/F2/~GRT000.$$$' -a ! -e 'c/Z/F2/~GRT001.$$$' -a ! -e c/Z/F2/OLD.TXT
check "step 41: the source is untouched" cmp -s new.txt c/Z/F2/SRC.TXT

rc 42 0
has 42A 'Done, but the file that was replaced is left as:'
has 42A 'C:\Z\F3\~GRT001.$$$'
has 42B "$(f '~GRT001.$$$')"
check "step 42: the copy replaced the file" cmp -s new.txt c/Z/F3/OLD.TXT
check "step 42: the replaced file is kept" cmp -s old.txt 'c/Z/F3/~GRT001.$$$'

# F2: a move on one drive that fails
rc 43 0
for x in A B C; do
    has 43$x 'Cannot move SRC.TXT'
done
has 43A 'The source cannot be read'
has 43B 'The existing file cannot be set aside'
has 43C 'Access denied'
order 43D "$(f OLD.TXT)" "$(f SRC.TXT)"
figure 43D Matching Files 2
check "step 43: the destination survived the failed rename" cmp -s old.txt c/Z/M1/OLD.TXT
check "step 43: so did the source" cmp -s new.txt c/Z/M1/SRC.TXT
no_temp c/Z/M1

rc 44 0
has 44A 'The existing file could not be put back. It is kept as:'
has 44A 'C:\Z\M2\~GRT000.$$$'
has 44B 'Cannot move SRC.TXT'
order 44C "$(f SRC.TXT)" "$(f '~GRT000.$$$')"
check "step 44: the destination is kept under its temporary name" \
    cmp -s old.txt 'c/Z/M2/~GRT000.$$$'
check "step 44: the source is where it was" cmp -s new.txt c/Z/M2/SRC.TXT

rc 45 0
hasnt 45A "$(f SRC.TXT)"
figure 45A Matching Files 1
check "step 45: the move replaced the file" cmp -s new.txt c/Z/M3/OLD.TXT
check "step 45: the source is gone" test ! -e c/Z/M3/SRC.TXT
no_temp c/Z/M3

# F3: a move to another drive that fails
rc 46 0
for x in A B C D E F G H; do
    has 46$x 'Cannot move SRC.TXT'
done
has 46A 'The date and time cannot be copied'
has 46B 'The attributes cannot be copied'
has 46C 'The attributes cannot be copied'
has 46D 'The copy cannot be completed'
has 46E 'The copy cannot be checked'
has 46F 'The copy cannot be checked'
has 46G 'Access denied'
has 46H 'The source cannot be deleted'
has 46I "$(f SRC.TXT)"
figure 46I Matching Files 2
check "step 46: the source is kept after every failure" cmp -s new.txt c/Z/X1/SRC.TXT
check "step 46: the file on the other drive survived" fd_same F/OLD.TXT old.txt
fd_no_temp F

rc 47 0
hasnt 47A "$(f SRC.TXT)"
check "step 47: the move replaced the file on the other drive" fd_same G/OLD.TXT new.txt
check "step 47: with the source's date and time" sh -c '
    mdir -i fd.img ::G/OLD.TXT | grep -q "2002-03-04  *5:06"'
check "step 47: the source is gone" test ! -e c/Z/X2/SRC.TXT
fd_no_temp G

# F1: the disk fills while a file is replaced
rc 48 0
has 48A 'Cannot copy FULL.DAT'
has 48A 'The disk is full'
check "step 48: the existing file survived the full disk" fd_same KEEP.DAT old.txt
fd_no_temp ""

# F4, F5: the viewer and the hex editor
rc 49 0
has 49A 'Cannot read the length of the file'
has 49B 'FILE      Attrib'
has 49C 'Cannot read the file'
has 49D 'FILE      Attrib'
has 49E 'Cannot read this part of the file'
has 49F '00000010  ?? ?? ?? ?? ?? ?? ?? ??-?? ?? ?? ?? ?? ?? ?? ??   ????????????????'
hasnt 49F 'ABCDEF'
has 49G 'This byte could not be read from the file'
has 49H 'This byte could not be read from the file'
hasnt 49H 'not saved'
has 49I 'Cannot read all of this part of the file'
has 49J '000000B0  4A 56 57 58 59 5A 41 42-?? ?? ?? ?? ?? ?? ?? ??   JVWXYZAB????????'
has 49J 'EDIT, not saved'
has 49K 'This byte could not be read from the file'
hasnt 49L '??'
hasnt 49L 'not saved'
has 49L '000000B0  4A 56 57 58 59 5A 41 42-43 44'
has 49M 'The changes are saved, but the file cannot be opened again'
has 49N 'FILE      Attrib'
cp hex.orig hex.want
printf 'J' | dd of=hex.want bs=1 seek=176 conv=notrunc 2>/dev/null
printf 'Q' | dd of=hex.want bs=1 conv=notrunc 2>/dev/null
check "step 49: only the bytes that were read and changed are changed" \
    cmp hex.want c/Z/H/P.DAT

# F6: a save that fails part way
rc 50 0
has 50A 'Cannot write the file; it is as it was before the save'
has 50B 'EDIT, not saved'
has 50C 'Save the changes to the file?'
hasnt 50D 'EDIT'
has 50D '00000100  57 58 59'
check "step 50: the bytes written before the failure were put back" \
    cmp hex.orig c/Z/P1/P.DAT
rc 51 0
hasnt 51A 'not saved'
has 51A '00000100  42 58 59'
cp hex.orig hex.both
printf 'A' | dd of=hex.both bs=1 conv=notrunc 2>/dev/null
printf 'B' | dd of=hex.both bs=1 seek=256 conv=notrunc 2>/dev/null
check "step 51: saving again after the failure saves every change" \
    cmp hex.both c/Z/P2/P.DAT

rc 52 0
has 52A 'Cannot write the file, nor put back what was written'
has 52A 'The file now holds part of the changes'
has 52B 'EDIT, partly saved'
has 52C 'The file holds part of the changes, which cannot be taken back'
has 52C 'leave the file as it is now'
hasnt 52C 'discard'
hasnt 52D 'EDIT'
has 52D '00000100  57 58 59'
cp hex.orig hex.part
printf 'A' | dd of=hex.part bs=1 conv=notrunc 2>/dev/null
check "step 52: the file has the part that was written, as the display said" \
    cmp hex.part c/Z/P3/P.DAT
rc 53 0
hasnt 53A 'EDIT'
has 53A '00000100  42 58 59'
check "step 53: saving again completes the changes" cmp hex.both c/Z/P4/P.DAT

# F7: devices
rc 54 0
for x in A B C; do
    has 54$x 'Cannot copy SRC.TXT'
    has 54$x 'The destination is a DOS device, not a file'
done
has 54D 'The destination is a DOS device, not a file'
has 54E 'That is the name of a DOS device'
has 54F 'That is the name of a DOS device'
check "step 54: nothing was written or renamed" sh -c '
    [ "$(ls c/Z/DEV)" = SRC.TXT ] && [ -z "$(ls c/DEST | grep -i lpt)" ]'

# a read-only source, whose copy is renamed into place read-only
rc 55 0
hasnt 55A 'Cannot'
figure 55A Matching Files 2
check "step 55: a read-only file is copied whole" fd_same RO/RO2.TXT old.txt
attr_is RO/RO2.TXT AR
fd_no_temp RO

# F9: temporary names.  kept DIR: the two files that had the first two
# names are as they were, and no other temporary file is left
kept() {
    if cmp -s kept.txt "c/Z/$1/~GRT000.\$\$\$" &&
            cmp -s kept.txt "c/Z/$1/~GRT001.\$\$\$" &&
            [ "$(ls "c/Z/$1" | grep -c '^~GRT')" = 2 ]; then
        ok
    else
        not_ok "$1: the files with temporary names are not as they were"
        ls -l "c/Z/$1" | sed 's/^/    /'
    fi
}
rc 70 0
hasnt 70A 'Cannot'
figure 70A Matching Files 4
check "step 70: the file was replaced" cmp -s new.txt c/Z/S1/OLD.TXT
kept S1
rc 71 0
has 71A 'Cannot copy SRC.TXT'
has 71A 'Access denied'
hasnt 71B 'Cannot'
check "step 71: the file was replaced, as on DOS 2" cmp -s new.txt c/Z/S2/OLD.TXT
kept S2
rc 72 0
has 72A 'Cannot copy SRC.TXT'
has 72A 'The existing file cannot be set aside'
hasnt 72B 'Cannot'
check "step 72: the file was replaced" cmp -s new.txt c/Z/S3/OLD.TXT
kept S3

# F10: a read-only file that is not deleted
rc 73 0
has 73A 'Cannot delete R.TXT'
has 73A 'Access denied'
has 73B 'Not deleted, and no longer read-only: its attributes could not be put back'
has 73B 'A:\DR\R2.TXT'
has 73C 'Cannot delete R2.TXT'
has 73C 'Access denied'
has 73D 'ras.'
has 73D '.as.'
check "step 73: the files are whole" sh -c '
    mcopy -n -i fd.img ::DR/R.TXT r1.cmp && cmp -s r1.cmp old.txt &&
    mcopy -n -i fd.img ::DR/R2.TXT r2.cmp && cmp -s r2.cmp old.txt'
attr_is DR/R.TXT ASR
attr_is DR/R2.TXT AS
rc 74 0
has 74A 'Cannot move SRC.TXT'
has 74A 'The source cannot be deleted'
check "step 74: the source is whole" fd_same MR/SRC.TXT old.txt
attr_is MR/SRC.TXT AHR
check "step 74: the copy was removed" sh -c '[ -z "$(ls c/Z/MV)" ]'

# The cache.  From the fault on, a directory that is read from the disk
# says "This directory cannot be read"; one that is shown was not read.
unread='This directory cannot be read'
rc 80 0
has 80A 'Path: C:\Z\ZC\N\A'
order 80A "$(f ONE.TXT)" "$(f THREE.TXT)" "$(f TWO.DAT)"
figure 80A Matching Files 3
figure 80A Matching Bytes 5,314
figure 80A Tagged Files 0
has 80B 'Path: C:\Z\ZC\N\B'
order 80B "$(f B1.TXT)" "$(f B2.DAT)"
figure 80B Matching Files 2
# another sort order and another filespec, of the listing kept
order 80C "$(f TWO.DAT)" "$(f ONE.TXT)" "$(f THREE.TXT)"
order 80D "$(f ONE.TXT)" "$(f THREE.TXT)"
hasnt 80D "$(f TWO.DAT)"
figure 80D Matching Files 2
# a branch opened from the listing kept
has 80E '-A'
hasnt 80E "$unread"
order 80F '-A' 'SUB'
has 80F 'Path: C:\Z\ZC\N\B'
has 80F "$(f B1.TXT)"
hasnt 80F "$(f B2.DAT)"
# a directory not shown before is read, here and for its branch
has 80G 'Path: C:\Z\ZC\N\C'
has 80G "$unread"
has 80H "$unread"
# two listings: 10 bytes, the name's 11, and 23 for each entry
has 80I 'Cache: 2 directories in 180 of 16,368 bytes.'

rc 81 0
# copied and moved to a directory whose listing was kept
order 81A "$(f B1.TXT)" "$(f B2.DAT)" "$(f HEX.DAT)" "$(f ONE.TXT)"
figure 81A Matching Files 4
has 81B 'Path: C:\Z\ZC\O\A'
hasnt 81B "$(f ONE.TXT)"
figure 81B Matching Files 3
# deleted and renamed, then left and shown again
has 81C 'Path: C:\Z\ZC\O\B'
order 81C "$(f HEX.DAT)" "$(f ONE.TXT)" "$(f REN.DAT)"
hasnt 81C "$(f B1.TXT)"
hasnt 81C "$(f B2.DAT)"
figure 81C Matching Files 3
# a saved hex edit takes the directory's listing out
has 81D 'Cache: 2 directories'
has 81E 'Cache: 1 directory in'
# made, removed and renamed directories: the parent's branch, closed
# and opened again from its listing
order 81G '-O' 'MADE' 'NEWN'
hasnt 81G 'GONE'
hasnt 81G 'OLDN'
check "step 81: the directories were made, removed and renamed" sh -c '
    [ -d c/Z/ZC/O/MADE ] && [ -d c/Z/ZC/O/NEWN ] && [ ! -e c/Z/ZC/O/GONE ] &&
    [ ! -e c/Z/ZC/O/OLDN ]'

rc 82 0
has 82A "$unread"
has 82B "$(f ONE.TXT)"
has 82C "$unread"
has 82D 'Cache: 1 directory in'
has 82E 'Path: C:\Z\ZC\X\B'
order 82E "$(f B1.TXT)" "$(f B2.DAT)" "$(f EXT.TXT)"

rc 83 0
has 83A 'Cache: 0 directories in 0 of 16,368 bytes.'
has 83B "$unread"

rc 84 0
has 84A 'Path: C:\Z\ZC\E\E0'
has 84A "$(f E0001.DAT)"
figure 84A Matching Files 60
has 84B 'Cache: 0 directories in 0 of 1,008 bytes.'
# 10 bytes, the name's 12 and 20 entries of 23, twice; E0 took nothing out
has 84C 'Cache: 2 directories in 964 of 1,008 bytes.'
has 84D 'Cache: 2 directories in 964 of 1,008 bytes.'
# E2, shown since E3 was, is kept; E3 made way for E1
has 84E 'Path: C:\Z\ZC\E\E2'
has 84E "$(f E2001.DAT)"
has 84F 'Path: C:\Z\ZC\E\E3'
has 84F "$unread"
has 84G 'Path: C:\Z\ZC\E\E1'
has 84G "$(f E1001.DAT)"
has 84H 'Path: C:\Z\ZC\E\E0'
has 84H "$unread"

rc 85 0
has 85A 'Cache: off.'
has 85B "$unread"
rc 86 0
has 86A 'Cache: off.'
rc 87 0
# the option, not the variable, and the directory shown at the start
has 87A 'Cache: 1 directory in 113 of 1,008 bytes.'
rc 89 1
# a bad size in the variable does not matter when the option gives one,
# nor to --help
rc 92 0
has 92A 'Cache: 1 directory in 113 of 1,008 bytes.'
rc 93 0
check "step 93: help with a bad GRTREE_CACHE" cmp -s c/O2.TXT c/O93.TXT
rc 90 1
rc 91 1
check "steps 89 to 91: a bad cache size shows nothing" sh -c '
    [ ! -s c/O89.TXT ] && [ ! -s c/O90.TXT ] && [ ! -s c/O91.TXT ]'
rc 88 0
check "step 88: the command ran" grep -q ran c/X88.TXT
has 88A "$(f ONE.TXT)"
has 88B 'Cache: none, as there is no memory to spare.'
has 88C "$unread"

# F8: little memory.  The capacity the help screen gives is the one
# the directory is cut short at.
mem_files() {
    screen "$1" | sed -n 's/.*file window holds \([0-9,]*\) files.*/\1/p'
}
# step 60 has step 61's arguments, so its status 1 is for the memory
rc 60 1
expect 60 < /dev/null
rc 61 0
n=$(mem_files 61A)
has 61A 'the copy buffer is 4 KB.'
has 61A 'Cache: none, as there is no memory to spare.'
check "step 61: the file list is shorter with little memory ($n files)" sh -c '
    n=$(echo "$1" | tr -d ,); [ -n "$n" ] && [ "$n" -ge 50 ] && [ "$n" -lt 2000 ]' sh "$n"
figure 61B Matching Files "$n+"
figure 61C Tagged Files 1
check "step 61: a command ran with that memory" grep -q ran c/X61.TXT
figure 61D Matching Files "$n+"
has 61D 'Path: C:\BIG'
check "step 61: the same memory was taken again after the command" sh -c '
    [ -n "$1" ] && [ "$1" = "$2" ]' sh "$n" "$(mem_files 61E)"
has 61E 'the copy buffer is 4 KB.'
rc 62 0
has 62A 'the file window holds 2,000 files; the copy buffer is 16 KB.'
has 62A 'Cache: 0 directories in 0 of 16,368 bytes.'
figure 62B Matching Files 2,000+
rc 63 0
has 63A 'the copy buffer is 4 KB.'
check "step 63: a copy through the 4 KB buffer is whole" cmp -s c/V/BIN.DAT c/DEST/LOW.DAT
rc 64 1
expect 64 <<'EOS'
memory released
EOS
rc 65 2
check "step 65: the command ran before memory ran out" grep -q ran c/X65.TXT
check "step 65: the program ended there" test ! -e c/S65A.TXT

# The file list's columns, as XTreeGold has them: the stem in 8, a dot,
# the extension in 3; the size ending in one column; attributes r, a,
# s, h; the date; the time.  A hidden or system file is in lower case.
rc 97 0
has 97A ' A       .TXT    1,234 .... 10-27-93  6:35:36 pm '
has 97A ' all     .txt   15,349 rash 10-27-93  6:35:36 pm '
has 97A ' ARC     .TXT   29,704 .a..  2-12-93 10:19:04 am '
has 97A ' BIG     .DAT  123,456 .... 12-31-99 11:59:58 pm '
has 97A ' hid     .txt        1 ...h 10-27-93  6:35:36 pm '
has 97A ' LONGNAME.EXT      455 ....  7-04-93  3:28:38 pm '
has 97A ' NOEXT   .           0 ....  1-01-00 12:00:00 am '
has 97A ' RO      .TXT    1,234 r... 10-27-93 12:00:00 pm '
has 97A ' sys     .txt    1,234 ..s. 10-27-93  6:35:36 pm '
has 97A ' Z       .C          7 .... 10-27-93  1:02:04 am '
order 97A "$(f A.TXT)" 'all     .txt' "$(f ARC.TXT)" "$(f BIG.DAT)" 'hid     .txt' \
    "$(f LONGNAME.EXT)" "$(f NOEXT)" "$(f RO.TXT)" 'sys     .txt' "$(f Z.C)"
figure 97A Matching Files 10
# the tag mark follows the name and leaves the columns where they are
mark=$(printf '\004')
has 97B " A       .TXT$mark   1,234 .... 10-27-93  6:35:36 pm "
has 97B " all     .txt$mark  15,349 rash 10-27-93  6:35:36 pm "
has 97B ' ARC     .TXT   29,704 .a..  2-12-93 10:19:04 am '
figure 97B Tagged Files 2
figure 97B Tagged Bytes 16,583
# the same lines in the small file window under the tree
has 97C 'DIR       Delete  Filespec'
has 97C ' ARC     .TXT   29,704 .a..  2-12-93 10:19:04 am '

# The right-hand panel, in XTreeGold's three sections.  No step after
# 98 writes to the floppy, so its free space is the image's.
rc 98 0
has 98A 'FILE  *.*'
has 98A 'DISK  A:GRTEST'
has 98A 'DIRECTORY Stats'
figure 98A Total Files 10
figure 98A Total Bytes 172,674
figure 98A Matching Files 10
figure 98A Matching Bytes 172,674
figure 98A Tagged Files 0
has 98A ' Current Directory'
has 98A '  COL  '
figure 98A Current Bytes 172,674
free=$(mdir -i fd.img :: | sed -n 's/ bytes free.*//p' | tr -d ' ')
check "step 98: the disk's free bytes ($free)" sh -c '
    [ -n "$2" ] && tr -d "\r," < "$1" | grep -A2 " Available" |
        grep -q "  Bytes  *$2 .\$"' sh c/S98A.TXT "$free"
check "step 98: lines divide the panel's three sections" sh -c '
    line=$(printf "\\303\\304\\304\\304\\304\\304\\304\\304\\304\\304\\304\\304\\304\\304\\304\\304\\304\\304\\304\\304\\304\\264")
    [ "$(tr -d "\r" < "$1" | sed -n "4p;8p" | grep -c "$(printf "$line")\$")" = 2 ]' sh c/S98A.TXT
has 98B 'FILE  *.TXT'
figure 98B Total Files 10
figure 98B Total Bytes 172,674
figure 98B Matching Files 6
figure 98B Matching Bytes 48,756
figure 98B Tagged Files 2
figure 98B Tagged Bytes 16,583
has 98B ' Current File'
has 98B '  hid     .txt  '
figure 98B Current Bytes 1
# the cursor moves: the file at it follows, the rest stays
has 98C '  RO      .TXT  '
figure 98C Current Bytes 1,234
figure 98C Matching Files 6
rc 99 0
figure 99A Total Files 3
figure 99A Total Bytes 5,314
figure 99A Matching Files 2
figure 99A Matching Bytes 314
# a new file the filespec does not show
figure 99B Total Files 4
figure 99B Total Bytes 5,328
figure 99B Matching Files 2
# and one put in the place of such a file
figure 99C Total Files 4
figure 99C Total Bytes 342
figure 99C Matching Bytes 314
check "step 99: the copies were made" sh -c '
    cmp -s c/T/ONE.TXT c/Z/ZC/T2/NEW.DAT && cmp -s c/T/ONE.TXT c/Z/ZC/T2/TWO.DAT'

# V: text as text, a binary file in hex, where nothing edits
rc 100 0
has 100A 'View: C:\Z\ZC\VB\ANSI.TXT'
has 100A 'bold'
has 100B 'Hex:  C:\Z\ZC\VB\BIN.DAT'
has 100B '00000000  00 01 02 03 04 05 06 07-08 09 0A 0B 0C 0D 0E 0F'
has 100B 'Go to offset'
hasnt 100B 'Edit'
has 100C '00000000  00 01 02 03 04 05 06 07-08 09 0A 0B 0C 0D 0E 0F'
hasnt 100C 'EDIT'
has 100C 'at 00000000 of 00000400'
has 100D '00000150  50 51 52 53'
# the last page: 21 rows, to the file's last
has 100E 'at 000002B0 of 00000400'
has 100E '000003F0  F0 F1 F2 F3'
has 100F 'at 00000100 of 00000400'
has 100G 'View: C:\Z\ZC\VB\BIN.DAT'
has 100H 'Hex:  C:\Z\ZC\VB\BIN.DAT'
has 100I 'FILE      Attrib'
check "step 100: the binary file is as it was" cmp -s c/Z/ZC/VB/BIN.DAT vb.orig
has 100J 'View: C:\Z\ZC\VB\EMPTY.TXT'
has 100J '0 bytes'
has 100K 'View: C:\Z\ZC\VB\TXT.TXT'
has 100K 'plain text'
has 100L 'Hex:  C:\Z\ZC\VB\TXT.TXT'
hasnt 100L 'Edit'
has 100M '00000000  70 6C 61 69 6E'
hasnt 100M 'EDIT'
check "step 100: the text file is as it was" cmp -s c/Z/ZC/VB/TXT.TXT vbtxt.orig

# E: the text editor for text, the hex editor for the rest
rc 101 0
has 101A 'This file is too large to edit as text here'
has 101B 'Hex:  C:\Z\ZC\ED\BIG.TXT'
has 101B 'EDIT'
has 101C 'Hex:  C:\Z\ZC\ED\BIN.DAT'
has 101C 'EDIT'
# an empty file: typed into, saved
has 101D 'Edit: C:\Z\ZC\ED\EMPTY.TXT'
has 101D 'Line 2  Col 1  not saved'
has 101E 'Line 2  Col 1'
hasnt 101E 'not saved'
check "step 101: what was typed into the empty file" sh -c '
    printf "new\r\n" | cmp -s - c/Z/ZC/ED/EMPTY.TXT'
# opened and left: not written
has 101F 'Edit: C:\Z\ZC\ED\KEEP.TXT'
has 101F 'do not touch'
check "step 101: a file opened and left is not written" sh -c '
    cmp -s keep.orig c/Z/ZC/ED/KEEP.TXT &&
    [ "$(stat -c %Y c/Z/ZC/ED/KEEP.TXT)" = "$(date -d "2001-01-01 00:00:00" +%s)" ]'
# a line longer than the screen moves sideways
has 101G 'Line 1  Col 101'
check "step 101: the end of a long line is shown" sh -c '
    tr -d "\r" < c/S101G.TXT | sed -n 2p | grep -qx "a\{76\} *"'
check "step 101: and its start again" sh -c '
    tr -d "\r" < c/S101H.TXT | sed -n 2p | grep -qx "a\{80\}"'
# typing, deleting, joining and breaking lines, deleting a line
order 101I 'first line!' 'Second line' 'third'
hasnt 101I 'extra'
has 101I 'Line 4  Col 1  not saved'
has 101J 'Save the changes to the file?'
has 101K 'FILE      Attrib'
figure 101K Current Bytes 33
check "step 101: the edited file" sh -c '
    printf "first line!\r\nSecond line\r\nthird\r\n" | cmp -s - c/Z/ZC/ED/NOTE.TXT'
# bare line feeds stay as they are; changes can be discarded
has 101L 'Save the changes to the file?'
has 101M 'FILE      Attrib'
check "step 101: line feeds kept, and discarded changes not written" sh -c '
    printf "ax\nb\n" | cmp -s - c/Z/ZC/ED/UNIX.TXT'
check "step 101: no temporary file is left" sh -c '! ls c/Z/ZC/ED | grep -q "~GRT"'
rc 102 0
has 102A 'hid     .txt'
check "step 102: the hidden file was saved" sh -c '
    mcopy -n -i fd.img ::ED/HID.TXT ed.out && printf "hidden!\r\n" | cmp -s - ed.out'
attr_is ED/HID.TXT AH
has 102B 'The file is read-only'
has 102C 'FILE      Attrib'
check "step 102: the read-only file is as it was" fd_same ED/RO.TXT ed.tmp
attr_is ED/RO.TXT AR
check "step 102: no temporary file is left" sh -c '
    ! mdir -i fd.img -a -b ::ED | grep -q "~GRT"'
rc 103 0
for x in A B C; do
    has 103$x 'Cannot save the file; it is as it was'
done
has 103D 'not saved'
has 103E 'FILE      Attrib'
check "step 103: the file is as it was after each failed save" cmp -s c/Z/ZC/EF/F.TXT ef.orig
check "step 103: no temporary file is left" sh -c '! ls c/Z/ZC/EF | grep -q "~GRT"'

# The colours.  Every screen is bright cyan and bright white on blue,
# with black on light grey for the entry the cursor is on.
rc 109 0
for x in A B D E H; do
    colours 109$x 1B 1F 70
done
# the tree: top line, frame, an entry
colour 109A 0 1 1B
colour 109A 1 0 1B
colour 109A 2 1 1F
# the file window: the cursor's row to column 49, the next row, the
# panel's frame, a label and a value, the commands' label, key and word
colour 109B 2 1 70
colour 109B 2 49 70
colour 109B 2 50 1F
colour 109B 3 1 1F
colour 109B 2 58 1B
colour 109B 2 59 1B
colour 109B 2 65 1F
colour 109B 22 1 1B
colour 109B 22 11 1F
colour 109B 22 12 1B
# a tagged file has its mark and no colour of its own, as XTreeGold's
colours 109C 1B 1F 70
colour 109C 2 1 1F
colour 109C 3 1 70
colour 109D 2 1 70
# a question: its words, and the keys that answer it
colour 109E 22 1 1B
colour 109E 24 1 1F
colour 109E 24 2 1B
# the viewer and the help have no cursor bar
colours 109F 1B 1F
colour 109F 0 1 1B
colour 109F 1 0 1F
colours 109G 1B 1F
# the Ctrl commands
colour 109H 22 1 1B
colour 109H 22 11 1F
# the monochrome set: normal, bright and reverse
rc 110 0
colours 110A 07 0F 70
colours 110B 07 0F 70

# The command rows while Ctrl and Alt are held
rc 104 0
has 104A 'DIR       Delete  Filespec'
hasnt 104A 'CTRL'
has 104B 'CTRL DIR  no Ctrl commands in the tree'
hasnt 104B 'Delete  Filespec'
has 104C 'ALT DIR   no Alt commands'
hasnt 104C 'CTRL'
has 104D "GR-Tree $(cat "$top/VERSION")"
hasnt 104D 'DIR  '
hasnt 104D 'COMMANDS'
has 104E 'DIR       Delete  Filespec'
has 104F 'FILE      Attrib  Copy  Delete  Edit  Filespec'
has 104F 'COMMANDS  Sort:name  Tag  Untag  View'
hasnt 104F 'CTRL'
has 104G 'CTRL FILE Attrib  Copy  Delete  Move  Tag  Untag  Wildcard untag'
has 104G 'COMMANDS  Attrib, Copy, Delete, Move: every tagged file'
hasnt 104G 'Filespec'
hasnt 104G 'F1 help'
has 104H 'ALT FILE  no Alt commands'
hasnt 104H 'COMMANDS'
has 104I "GR-Tree $(cat "$top/VERSION")"
hasnt 104I 'COMMANDS'
has 104J 'CTRL FILE Attrib'
has 104K 'FILE      Attrib  Copy  Delete  Edit  Filespec'
# a key with Ctrl held that is not a Ctrl command: the rows stay Ctrl's
has 104L 'CTRL FILE Attrib'
has 104M 'COMMANDS  Sort:ext'
# Ctrl+T with Ctrl held: every file is tagged and the rows stay Ctrl's
marks() {
    n=$(screen "$1" | sed -n '3,21p' | cut -c1-58 | tr -cd "$mark" | wc -c)
    if [ "$n" = "$2" ]; then
        ok
    else
        not_ok "screen $1: $n files are marked, not $2"
    fi
}
has 104U 'CTRL FILE Attrib  Copy  Delete  Move  Tag  Untag  Wildcard untag'
has 104U 'COMMANDS  Attrib, Copy, Delete, Move: every tagged file'
figure 104U Matching Files 7
figure 104U Tagged Files 7
marks 104U 7
# Ctrl let go: the ordinary rows, and the tags as they were
has 104V 'FILE      Attrib  Copy  Delete  Edit  Filespec'
has 104V 'COMMANDS  Sort:ext  Tag  Untag  View'
hasnt 104V 'CTRL FILE'
figure 104V Tagged Files 7
marks 104V 7
# Ctrl+U the same way: no file is tagged
has 104W 'CTRL FILE Attrib'
figure 104W Tagged Files 0
figure 104W Tagged Bytes 0
marks 104W 0
has 104X 'FILE      Attrib  Copy  Delete  Edit  Filespec'
hasnt 104X 'CTRL FILE'
figure 104X Tagged Files 0
# the keys do the same when the script has not said Ctrl is held: the
# rows are then the ordinary ones
has 104AA 'FILE      Attrib  Copy  Delete  Edit  Filespec'
hasnt 104AA 'CTRL FILE'
figure 104AA Tagged Files 7
marks 104AA 7
figure 104AB Tagged Files 0
marks 104AB 0
# with a filespec, the files that match it and no others
has 104Y 'FILE  *.TXT'
has 104Y 'CTRL FILE Attrib'
figure 104Y Total Files 7
figure 104Y Matching Files 6
figure 104Y Tagged Files 6
marks 104Y 6
has 104Z 'FILE      Attrib  Copy  Delete  Edit  Filespec'
figure 104Z Tagged Files 0
marks 104Z 0
has 104AC 'FILE  *.*'
figure 104AC Matching Files 7
figure 104AC Tagged Files 0
# under a prompt the rows are the prompt's, until it has gone
has 104N 'Yes   No'
hasnt 104N 'COMMANDS'
hasnt 104N 'CTRL FILE'
has 104O 'CTRL FILE Attrib'
has 104P 'FILE      Attrib'
# nor in the viewer, and the rows are right on coming back
has 104Q 'View: C:\Z\ZC\ED'
hasnt 104Q 'ALT FILE'
has 104R 'ALT FILE  no Alt commands'
# and in the tree again
has 104S 'CTRL DIR  no Ctrl commands in the tree'
has 104T 'DIR       Delete  Filespec'

# Enter when the editor's memory is nearly full
rc 105 0
has 105A 'Line 1  Col 1,023  not saved'
# two bytes: the line is broken
has 105B 'Line 2  Col 1  not saved'
# none: nothing changes, and the text stays saved
has 105C 'There is no more room in memory for this file'
has 105D 'Line 2  Col 1'
hasnt 105D 'not saved'
# one: the same
has 105E 'Line 1  Col 1,024'
hasnt 105E 'not saved'
has 105F 'There is no more room in memory for this file'
has 105G 'Line 1  Col 1,024'
hasnt 105G 'not saved'
# and a character takes the last byte, and the next has none
has 105H 'Line 1  Col 1,025  not saved'
has 105I 'Save the changes to the file?'
has 105J 'Line 1  Col 1,025  not saved'
check "step 105: no carriage return was left by a refused Enter" sh -c '
    { awk "BEGIN { for (i = 0; i < 1023; i++) printf \"x\" }"
      awk "BEGIN { for (i = 0; i < 1612; i++) printf \"%s\r\n\", \"this line and its end is 40 bytes long\"
                   printf \"sixteen bytes.\r\n\" }"; } | cmp -s - c/Z/ZC/EG/FULL.TXT'

# A save that cannot be checked is not put in the file's place
rc 106 0
for x in A B C D; do
    has 106$x 'Cannot save the file; it is as it was'
done
has 106B 'The saved file cannot be checked'
has 106C 'The saved file cannot be checked'
has 106D 'The file written is not the length of the text'
# a temporary file that cannot be removed is named, and the message
# after it says one is left
has 106E 'This file could not be removed and is left on the disk:'
has 106E '~GRT000.$$$'
has 106F 'Cannot save the file; it is as it was, with a file left behind'
has 106G 'not saved'
has 106H "$(f '~GRT000.$$$')"
check "step 106: the file is as it was after each failed save" cmp -s c/Z/ZC/EI/F.TXT ef.orig

# The old file could not be put back under its name
rc 107 0
has 107A 'The existing file could not be put back. It is kept as:'
has 107A 'C:\Z\ZC\EH\~GRT001.$$$'
has 107B 'Not saved. The file as it was is kept under this name:'
has 107B 'C:\Z\ZC\EH\~GRT001.$$$'
hasnt 107B 'it is as it was'
has 107C 'not saved'
has 107D 'No file has this name now. Save the text under it?'
has 107E 'Cannot save the file; the changes are still here'
hasnt 107E 'it is as it was'
has 107F 'not saved'
# and the text can be saved under the file's name afterwards
hasnt 107G 'not saved'
has 107H "$(f F.TXT)"
has 107H "$(f '~GRT001.$$$')"
check "step 107: the file as it was is whole under the name shown" \
    cmp -s 'c/Z/ZC/EH/~GRT001.$$$' ef.orig
check "step 107: and the text is saved under the file's name" sh -c '
    printf "xsafe\r\n" | cmp -s - c/Z/ZC/EH/F.TXT && [ "$(ls c/Z/ZC/EH | wc -l)" = 2 ]'

# The clock, with DOS's time set before each step: 6 seconds take it
# past noon, and past midnight into the next day.
rc 94 0
header 94A "^ Path: C:\\\\T {48}$today 11:59:5[4-9] am ?\$"
header 94B "^ Path: C:\\\\T {48}$today 12:00:0[0-9] pm ?\$"
# not on the help screen, and back with the header
hasnt 94C "$today"
header 94D "^ Path: C:\\\\T {48}$today 12:00:0[0-9] pm ?\$"
# V's hex display: rows and pages, no cursor
rc 117 0
# hexview NAME TOP LAST: the title has the offset TOP, the first row
# is TOP's and the last row shown is LAST's
hexview() {
    has "$1" "Hex:  C:\\Z\\ZC\\HV\\BIN.DAT            at $2 of 00000400"
    row "$1" 1 "^  $2  "
    row "$1" 21 "^  $3  "
}
hexview 117A 00000000 00000140
hasnt 117A 'EDIT'
# no byte is picked out: nothing on the screen is in the cursor's colours
colours 117B 1B 1F
# a row at a time, though the page had room to move a cursor in
hexview 117C 00000010 00000150
row 117C 1 '^  00000010  10 11 12 13 14 15 16 17-18 19 1A 1B 1C 1D 1E 1F   '
hexview 117D 00000020 00000160
# Left and Right move nothing
hexview 117E 00000020 00000160
# a page is 20 rows on, with the last row shown first
hexview 117F 00000160 000002A0
hexview 117G 000002A0 000003E0
# the last page ends with the file's last row, and nothing goes past it
hexview 117H 000002B0 000003F0
row 117H 21 '^  000003F0  F0 F1 F2 F3 F4 F5 F6 F7-F8 F9 FA FB FC FD FE FF   '
hexview 117I 000002B0 000003F0
hexview 117J 00000170 000002B0
hexview 117K 00000000 00000140
hexview 117L 00000000 00000140
hexview 117M 000002B0 000003F0
# an offset's row comes to the top, or into the last page
hexview 117N 000001F0 00000330
hexview 117O 000002B0 000003F0
hexview 117P 000002B0 000003F0
hexview 117Q 000002B0 000003F0
has 117Q 'Go to offset   Text   ESC leave'
# to text and back: the place is kept, and nothing edits
has 117R 'View: C:\Z\ZC\HV\BIN.DAT'
hexview 117S 000002B0 000003F0
hexview 117T 000002B0 000003F0
hasnt 117T 'EDIT'
colours 117U 1B 1F
check "step 117: the file is as it was" cmp -s c/Z/ZC/HV/BIN.DAT vb.orig
# the hex editor has its cursor as before: a byte, and the page after it
has 117V 'at 00000011 of 00000400  EDIT'
row 117V 1 '^  00000000  00 01'
colours 117W 1B 1F 70
colour 117W 2 15 70
colour 117W 2 16 70
colour 117W 2 63 70
colour 117W 1 15 1F
has 117X 'at 000003FF of 00000400  EDIT'
# an empty file: text, and in hex its one row with no bytes
has 117Y 'View: C:\Z\ZC\HV\EMPTY.DAT'
has 117Z 'at 00000000 of 00000000'
row 117Z 1 '^  00000000 *$'
row 117Z 2 '^$'
has 117AA 'at 00000000 of 00000000'
row 117AA 1 '^  00000000 *$'
# a file shorter than the page: nothing to move to
has 117AB 'at 00000000 of 00000014'
row 117AB 1 '^  00000000  01 6E 69 6E 65 74 65 65-6E 20 6D 6F 72 65 20 62   \.nineteen more b$'
row 117AB 2 '^  00000010  79 74 65 73 {39}ytes$'
row 117AB 3 '^$'
has 117AC 'at 00000000 of 00000014'
row 117AC 2 '^  00000010  79 74 65 73 '
has 117AD 'at 00000000 of 00000014'
check "step 117: the short file is as it was" cmp -s c/Z/ZC/HV/SHORT.DAT hvshort.orig

# The command rows written once each
rc 116 0
rows() {
    a=$(tr -d ',\r' < "c/N116$1.TXT" 2>/dev/null)
    b=$(tr -d ',\r' < "c/N116$2.TXT" 2>/dev/null)
    if [ -n "$a" ] && [ -n "$b" ] && [ $((b - a)) = "$3" ]; then
        ok
    else
        not_ok "step 116: $4: ${a:-?} to ${b:-?} rows written, not $3 more"
    fi
}
rows A B 3 "Ctrl down in the tree"
rows B C 3 "Alt for Ctrl"
rows C D 3 "both"
rows D E 3 "let go"
rows E F 3 "into the file window"
rows F G 3 "Ctrl down in the file window"
rows G H 3 "let go"
rows H I 0 "nothing changed"
# and what they show is as it was: the name and version in the middle
# of its row, as a key is shown, with the rows about it blank
has 116A "GR-Tree $(cat "$top/VERSION")"
hasnt 116A 'COMMANDS'
colour 116B 23 33 1B
colour 116B 23 34 1F
colour 116B 22 1 1B
colour 116B 24 1 1B
check "step 116: the name is on row 23, from column 34, and rows 22 and 24 are blank" sh -c '
    tr -d "\r" < c/S116A.TXT | sed -n 24p | grep -q "^ \{34\}GR-Tree " &&
    [ -z "$(tr -d "\r" < c/S116A.TXT | sed -n "23p;25p" | tr -d " \n")" ]'
has 116C 'DIR       Delete  Filespec'
has 116C 'COMMANDS  + open branch'
has 116C 'ENTER file window'
has 116D 'CTRL FILE Attrib  Copy  Delete  Move  Tag  Untag  Wildcard untag'
has 116D 'COMMANDS  Attrib, Copy, Delete, Move: every tagged file'
check "step 116: the third row of the Ctrl menu is blank" sh -c '
    [ -z "$(tr -d "\r" < c/S116D.TXT | sed -n 25p | tr -d " ")" ]'
has 116E 'FILE      Attrib  Copy  Delete  Edit  Filespec'
has 116E 'COMMANDS  Sort:name  Tag  Untag  View'
has 116E 'ENTER tree   SPACE tag   F3 view  F4 edit  F5 read again   F1 help'

# The text editor past column 65,535
rc 115 0
# the end of the first line, with its last characters in view
has 115A 'Line 1  Col 65,545'
row 115A 1 '^ {56}0123456789ABCDEF$'
# across the boundary a column at a time
has 115B 'Line 1  Col 65,537'
has 115C 'Line 1  Col 65,536'
row 115C 1 '^ {56}0123456789ABCDEF$'
# typing there
has 115D 'Line 1  Col 65,537  not saved'
row 115D 1 '^ {56}0123456X789ABCDEF$'
# down keeps the column: the tab stop at or before it
has 115E 'Line 2  Col 65,545'
# a wider line still
has 115F 'Line 2  Col 72,004'
row 115F 2 '^ {72}END$'
# a short line brings the display back to the first column
has 115G 'Line 3  Col 6'
row 115G 3 '^short$'
# and up goes back to the column that was kept
has 115H 'Line 2  Col 72,004'
row 115H 2 '^ {72}END$'
has 115I 'Line 1  Col 65,546'
has 115J 'Line 1  Col 9'
check "step 115: the file has the one character more, and its tabs" cmp -s c/Z/ZC/EW/WIDE.TXT wide.want

# The room on the disk after the text editor has saved.  The image is
# as step 114 left it; before it and between, the file had a cluster
# more or fewer.
rc 114 0
avail() {
    if [ -n "$free" ] && screen "$1" | tr -d ',' | grep -A2 " Available" |
            grep -q "  Bytes  *$2 .\$"; then
        ok
    else
        not_ok "screen $1: the available bytes are not $2"
        screen "$1" | sed 's/^/    | /'
    fi
}
free=$(mdir -i fd.img :: | sed -n 's/ bytes free.*//p' | tr -d ' ')
figure 114A Current Bytes 500
avail 114A $((free + 512))
# 520 bytes: a second cluster
figure 114B Current Bytes 520
avail 114B "$free"
# 450 bytes: one again
figure 114C Current Bytes 450
avail 114C $((free + 512))
check "step 114: DOS is not asked for the room after viewing or leaving a file unchanged" sh -c '
    [ -n "$1" ] && [ "$1" = "$2" ]' sh "$(tr -d '\r' < c/N114A.TXT)" "$(tr -d '\r' < c/N114B.TXT)"
# the old file kept under another name, and the text saved: two files
has 114D "$(f '~GRT001.$$$')"
figure 114D Total Files 2
figure 114D Total Bytes 901
avail 114D "$free"
check "step 114: both files are on the image" sh -c '
    mcopy -n -i fd.img "::AS/~GRT001.\$\$\$" as1.out && mcopy -n -i fd.img ::AS/GROW.TXT as2.out &&
    [ "$(wc -c < as1.out)" = 450 ] && [ "$(wc -c < as2.out)" = 451 ]'

# The attribute prompt: R A S H, as the list and the brackets have them
rc 113 0
has 113A 'Attributes of ONE.TXT [.a..] (+ or -, then R A S H):'
hasnt 113A 'R H S A'
# (hidden and system, so in lower case)
has 113B ' one     .txt        5 rash '
has 113C 'Attributes of ONE.TXT [rash] (+ or -, then R A S H):'
has 113D ' ONE     .TXT        5 .a.. '
has 113E 'Attributes of 2 tagged files (+ or -, then R A S H):'
hasnt 113E 'R H S A'
has 113F " ONE     .TXT$mark       5 r... "
has 113F " TWO     .TXT$mark       5 r... "
has 113G ' ONE     .TXT        5 .a.. '
has 113G ' TWO     .TXT        5 .a.. '
attr_is AP/ONE.TXT A
attr_is AP/TWO.TXT A

# The size column: eight columns after the mark's, tagged or not
rc 112 0
sizes() {
    has $1 "A       .DAT$2 999,999 "
    has $1 "B       .DAT${2}1234,567 "
    has $1 "C       .DAT${2}12345678 "
    has $1 "D       .DAT$2 97,656K "
    has $1 "E       .DAT${2}1205632K "
}
sizes 112A ' '
sizes 112B "$mark"
sizes 112C ' '
check "step 112: tagging changes the mark's column and no other" sh -c '
    tr -d "\r" < c/S112A.TXT | sed -n 3,7p | cut -c1-14,16-58 > a.tmp
    tr -d "\r" < c/S112B.TXT | sed -n 3,7p | cut -c1-14,16-58 | cmp -s - a.tmp'
# the figures are of the bytes, whatever the column shows
figure 112B Tagged Files 5
figure 112B Tagged Bytes 1349148134
has 112D "A       .DAT  999,999 "
has 112D "B       .DAT${mark}1234,567 "
figure 112D Tagged Bytes 1,234,567
# largest first
order 112E "$(f E.DAT)" "$(f D.DAT)" "$(f C.DAT)" "$(f B.DAT)" "$(f A.DAT)"
has 112E 'Sort:size'

# the stopped clock is shown, and DOS is not asked at every look
rc 111 0
header 111A "^ Path: C:\\\\T {48}01-01-80 12:00:00 am ?\$"
header 111B "^ Path: C:\\\\T {48}01-01-80 12:00:00 am ?\$"
calls() {
    tr -d ',\r' < "c/N111$1.TXT" 2>/dev/null
}
check "step 111: a stopped clock is asked about twice a second (4 to 14 times in 4 seconds)" sh -c '
    n=$(($2 - $1)); [ "$n" -ge 4 ] && [ "$n" -le 14 ]' sh "$(calls A)" "$(calls B)"
check "step 111: and not at each of 500 looks made at once (3 times at most)" sh -c '
    n=$(($2 - $1)); [ "$n" -ge 0 ] && [ "$n" -le 3 ]' sh "$(calls B)" "$(calls C)"
rc 95 0
has 95A 'FILE      Attrib  Copy'
header 95A "^ Path: C:\\\\T {48}$today 11:59:5[4-9] pm ?\$"
header 95B "^ Path: C:\\\\T {48}$tomorrow 12:00:0[0-9] am ?\$"
# 51 columns for the path, and one blank before the clock
rc 96 0
header 96A "^ Path: C:\\\\\.\.\.\\\\BBBBBBBB\\\\CCCCCCCC\\\\DDDDDDDD\\\\EEEEEEEE\\\\FFFFFFFF $clock ?\$"

# ------------------------------------------------------------------

echo "$pass passed, $fail failed"
if [ "$fail" -ne 0 ] || [ "${KEEP:-0}" = 1 ]; then
    echo "work directory: $work"
else
    rm -rf "$work"
fi
[ "$fail" -eq 0 ]
