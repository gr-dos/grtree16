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
# To add a test: add a step (its keys, its line in steps.bat) and the
# checks for it below.
#
# Usage: tests/run.sh [path/to/grtree.exe]
# Environment: DOSBOX (default dosbox-x), KEEP=1 to keep the work
#              directory.

set -u

top=$(cd "$(dirname "$0")/.." && pwd)
exe=${1:-$top/grtree.exe}
DOSBOX=${DOSBOX:-dosbox-x}

for t in "$DOSBOX" mformat mcopy mattrib mdir mmd; do
    command -v "$t" >/dev/null || { echo "$t not found" >&2; exit 2; }
done
[ -f "$exe" ] || { echo "$exe not found" >&2; exit 2; }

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
awk 'BEGIN { for (i = 0; i < 100000; i++) printf "%c", 65 + i % 26 }' \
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
mcopy -i fd.img c/T/THREE.TXT ::HEX/R.DAT
mattrib -i fd.img +r ::HEX/R.DAT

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
EOS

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
# panel, the line with the label ends in the value
figure() {
    if screen "$1" | grep -F -A2 -e "$2" |
            grep -q -e " $3  *$4.\$"; then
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
has 10A "GR-Tree $(cat "$top/VERSION")"
order 10A '+BIG' '+DEST' '+GAMES' '+T' '+V' '+WIDE' '+X'
has 10A 'GRTREE.EXE'
has 10A 'DIR   Delete  Filespec'
has 10B 'Path: C:\T'
has 10B 'ONE.TXT'
has 10C 'Path: C:\T\SUB'
order 10C '-T' 'OTHER' 'IN.TXT'
has 10D 'Path: C:\T'
hasnt 10D 'OTHER'
has 10D '+T'
has 10E 'GR-Tree'
has 10E 'tag by wildcard'
has 10F 'Quit GR-Tree?'

# the file window
rc 11 0
has 11A 'FILE  Attrib  Copy'
order 11A 'ONE.TXT' 'THREE.TXT' 'TWO.DAT'
has 11A 'ONE.TXT                 14  2001-02-03 04:05'
has 11A 'TWO.DAT              5,000'
figure 11A Directory Files 3
figure 11A Directory Bytes 5,314
has 11B 'Extension'
order 11B 'TWO.DAT' 'ONE.TXT' 'THREE.TXT'
has 11C 'Size'
order 11C 'TWO.DAT' 'THREE.TXT' 'ONE.TXT'
has 11D 'Date'
order 11D 'THREE.TXT' 'ONE.TXT'
has 11E '*.TXT'
order 11E 'THREE.TXT' 'ONE.TXT'
hasnt 11E 'TWO.DAT'
figure 11E Directory Files 2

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
order 13A 'COPY1.TXT' 'ONE.TXT' 'THREE.TXT'
figure 13A Directory Files 4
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
hasnt 15A 'COPY1.TXT'
figure 15A Tagged Files 0
check "step 15: move to another drive" sh -c '
    mcopy -n -i fd.img ::MOVED.DAT fd.MOVED.DAT &&
    [ "$(wc -c < fd.MOVED.DAT)" -eq 5000 ] && [ ! -e c/T/TWO.DAT ]'
hasnt 15B 'TWO.DAT'
figure 15B Directory Files 2

# delete
rc 16 0
has 16A 'Delete D1.TXT?'
has 16B 'Delete 2 tagged files?'
order 16C 'KEEP.TXT' 'RO.TXT' 'RO2.TXT' 'RO3.TXT'
hasnt 16C 'D2.TXT'
has 16D 'RO.TXT is read-only. Delete it anyway?'
has 16E 'KEEP.TXT'
figure 16E Directory Files 1
check "step 16: only KEEP.TXT is left" sh -c '
    [ "$(mdir -i fd.img -b ::DEL | tr -d "\r")" = "::/DEL/KEEP.TXT" ]'

# rename and attributes
rc 17 0
order 17A 'NEW.TXT' 'X2.TXT' 'X3.TXT'
hasnt 17A 'X1.TXT'
has 17B 'Cannot rename NEW.TXT'
has 17B 'That name is already used'
has 17C 'RH.A'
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
has 19A 'RAN.TXT'
check "step 19: a DOS command ran in the directory" cmp -s c/X/A.TXT c/X/RAN.TXT
check "step 19: a program ran, with memory for it" \
    grep -q '^grtree (dos-grtree16)' c/NEST.TXT
has 19B 'Command to run in this directory:'
has 19B 'HELLO.BAT'
has 19C 'FILE  Attrib'
has 19C 'OUT.TXT'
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
figure 24A Directory Files 2,000+
has 24A 'More files than fit'
figure 24B Directory Files 100
hasnt 24B 'More files than fit'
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
has 27A 'MOVED.DAT'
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
has 30B 'Hex:  C:\X\A.TXT'
has 30B 'EDIT'
rc 31 0
check "step 31: GRTREE_VIEW ran on the file" grep -q "view A.TXT" c/VIEWED.TXT
check "step 31: GRTREE_EDIT ran on the file" grep -q "edit A.TXT" c/EDITED.TXT
has 31A 'FILE  Attrib'
has 31A 'Path: C:\X'

# ------------------------------------------------------------------

echo "$pass passed, $fail failed"
if [ "$fail" -ne 0 ] || [ "${KEEP:-0}" = 1 ]; then
    echo "work directory: $work"
else
    rm -rf "$work"
fi
[ "$fail" -eq 0 ]
