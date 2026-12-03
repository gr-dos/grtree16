#!/bin/sh
#
# Test grtree.exe on a real DOS kernel: GR-DOS, booted in QEMU.
#
# tests/run.sh runs under DOSBox-X, whose DOS is its own and has no
# SUBST.  This test is for what needs the real one: a file reached by
# two names (SUBST), which INT 21h 60h has to see through; DOS's own
# device names; and replacing and moving files on a FAT disk through
# the kernel's rename, with nothing between the program and DOS.
#
# A: is a copy of the GR-DOS release's boot disk (scripts/fetch-grdos)
# with an AUTOEXEC.BAT that runs the steps; B: is a disk made here, with
# grtree.exe, the keystrokes and the files.  The screens ({SNAP file})
# and the files are read from B: afterwards.  AUTOEXEC.BAT ends by
# writing a line to COM1, which is how this script knows to stop QEMU.
#
# Usage: tests/grdos.sh [grtree.exe [grdos.img]]
# Environment: QEMU (default qemu-system-i386), KEEP=1 to keep the work
#              directory.

set -u

top=$(cd "$(dirname "$0")/.." && pwd)
exe=${1:-$top/grtree.exe}
img=${2:-$top/build/grdos.img}
QEMU=${QEMU:-qemu-system-i386}

for t in "$QEMU" mformat mcopy mattrib mdir mmd mdel; do
    command -v "$t" >/dev/null || { echo "$t not found" >&2; exit 2; }
done
for f in "$exe" "$img"; do
    [ -f "$f" ] || { echo "$f not found" >&2; exit 2; }
done

work=$(mktemp -d "${TMPDIR:-/tmp}/grdosgrtree.XXXXXX")
pass=0
fail=0
LC_ALL=C
export LC_ALL
cd "$work" || exit 2

# ------------------------------------------------------------------
# the disks

cp "$img" a.img
printf '@ECHO OFF\r\nPATH A:\\\r\nB:\r\nSUBST E: B:\\T\r\nB:\\GRTREE --keys=B:\\K1.TXT B:\\T\r\nECHO GRDOS-TEST-END >AUX\r\n' > autoexec.bat
mdel -i a.img ::AUTOEXEC.BAT
mcopy -i a.img autoexec.bat ::AUTOEXEC.BAT

printf 'the first file\r\n' > one.txt
printf 'the second file, a little longer\r\n' > two.txt
head -c 20000 /dev/zero | tr '\0' '3' > three.txt
mformat -C -i b.img -f 1440 -v GRTEST ::
mmd -i b.img ::T ::T/SUB
mcopy -i b.img "$exe" ::GRTREE.EXE
mcopy -i b.img one.txt ::T/ONE.TXT
mcopy -i b.img two.txt ::T/TWO.TXT
mcopy -i b.img three.txt ::T/THREE.TXT
mattrib -i b.img +h -a ::T/THREE.TXT
# a temporary name already taken where a copy will be made
printf 'kept from an earlier failure\r\n' > kept.txt
mcopy -i b.img kept.txt '::T/SUB/~GRT000.$$$'
mcopy -i b.img one.txt ::T/ZRO.TXT
mattrib -i b.img +r ::T/ZRO.TXT

# E: is B:\T.  The cursor starts on ONE.TXT, of ONE, THREE, TWO and
# ZRO, which is read-only.
sed 's/$/\r/' > k1.txt <<'EOS'
{ENTER}
cE:\ONE.TXT{ENTER}{SNAP B:\S1A.TXT}{ESC}
mE:\ONE.TXT{ENTER}{SNAP B:\S1B.TXT}{ESC}
mE:\{ENTER}{SNAP B:\S1C.TXT}{ESC}
cE:\NEW.TXT{ENTER}{SNAP B:\S1D.TXT}
{DOWN}mE:\SUB\{ENTER}{SNAP B:\S1E.TXT}
cNEW.TXT{ENTER}{SNAP B:\S1F.TXT}y{SNAP B:\S1G.TXT}
cNUL{ENTER}{SNAP B:\S1H.TXT}{ESC}
cE:\CON.TXT{ENTER}{SNAP B:\S1I.TXT}{ESC}
cB:\T\SUB\LPT1.DAT{ENTER}{SNAP B:\S1J.TXT}{ESC}
mA:\AUX{ENTER}{SNAP B:\S1K.TXT}{ESC}
r{BS}{BS}{BS}{BS}{BS}{BS}{BS}prn{ENTER}{SNAP B:\S1L.TXT}{ESC}
{END}cZRO2.TXT{ENTER}{SNAP B:\S1M.TXT}
{ENTER}{DOWN}{UP}{F1}{SNAP B:\S1N.TXT}{ESC}
EOS
mcopy -i b.img k1.txt ::K1.TXT

# ------------------------------------------------------------------
# boot, and wait for the line on COM1

: > serial.log
"$QEMU" -display none -m 4 -no-reboot \
    -drive "file=a.img,if=floppy,index=0,format=raw" \
    -drive "file=b.img,if=floppy,index=1,format=raw" \
    -boot a -serial "file:serial.log" -monitor none >qemu.log 2>&1 &
qemu=$!
n=0
while [ $n -lt 480 ] && ! grep -q GRDOS-TEST-END serial.log &&
        kill -0 $qemu 2>/dev/null; do
    sleep 0.25
    n=$((n + 1))
done
grep -q GRDOS-TEST-END serial.log && finished=1 || finished=0
kill $qemu 2>/dev/null
wait $qemu 2>/dev/null

# ------------------------------------------------------------------
# checks

ok()     { pass=$((pass + 1)); }
not_ok() { echo "FAIL: $*"; fail=$((fail + 1)); }

check() {
    name=$1
    shift
    if "$@"; then ok; else not_ok "$name"; fi
}

screen() {
    mcopy -n -i b.img "::S$1.TXT" s.tmp 2>/dev/null && tr -d '\r' < s.tmp
}

has() {
    if screen "$1" | grep -qF -e "$2"; then
        ok
    else
        not_ok "screen $1: no \"$2\""
        screen "$1" | sed 's/^/    | /'
    fi
}

hasnt() {
    if screen "$1" >/dev/null && ! screen "$1" | grep -qF -e "$2"; then
        ok
    else
        not_ok "screen $1: missing, or has \"$2\""
    fi
}

# b_same FILE HOSTFILE: the file on B: has those contents
b_same() {
    mcopy -n -i b.img "::$1" b.cmp 2>/dev/null && cmp -s b.cmp "$2"
    r=$?
    rm -f b.cmp
    return $r
}
b_has()   { mattrib -i b.img "::$1" >/dev/null 2>&1; }
b_hasnt() { ! b_has "$1"; }

check "GR-DOS booted and the steps ran to their end" test "$finished" = 1

# one file under two names
has 1A 'Cannot copy ONE.TXT'
has 1A 'Source and destination are the same file'
has 1B 'Cannot move ONE.TXT'
has 1B 'Source and destination are the same file'
has 1C 'Cannot move ONE.TXT'
has 1C 'Source and destination are the same file'
check "the file is whole after being copied and moved onto itself" \
    b_same T/ONE.TXT one.txt

# another file through the other name: copied, and shown in the list
# of the directory it is in under both names
has 1D 'NEW     .TXT'
has 1D 'Path: B:\T'
# a move between two names of one disk is a copy, checked, then a delete
# THREE.TXT is hidden, which the list shows in lower case
has 1D 'three   .txt'
hasnt 1E 'three   .txt'
hasnt 1E 'THREE   .TXT'
check "moved through the substituted drive, whole" b_same T/SUB/THREE.TXT three.txt
check "with its attributes" sh -c '
    mattrib -i b.img ::T/SUB/THREE.TXT | sed "s/B:.*//;s/::.*//" | tr -d " \n" | grep -qx H'
check "and the source deleted" b_hasnt T/THREE.TXT

# replacing a file, by DOS's own rename
has 1F 'Replace the existing file?'
hasnt 1G 'Cannot'
check "the file was replaced" b_same T/NEW.TXT two.txt
check "no temporary file is left" sh -c '
    ! mdir -i b.img -a -b ::T ::T/SUB | grep "~GRT" | grep -qv "SUB/~GRT000"'
check "a file that had a temporary name was passed over (INT 21h 5Bh)" \
    b_same 'T/SUB/~GRT000.$$$' kept.txt

# a read-only file: its copy is renamed into place read-only
hasnt 1M 'Cannot'
check "a read-only file is copied whole" b_same T/ZRO2.TXT one.txt
check "and its copy is read-only" sh -c '
    mattrib -i b.img ::T/ZRO2.TXT | sed "s/B:.*//;s/::.*//" | tr -d " \n" | grep -qx AR'

# devices
for x in H I J; do
    has 1$x 'Cannot copy TWO.TXT'
    has 1$x 'The destination is a DOS device, not a file'
done
has 1K 'Cannot move TWO.TXT'
has 1K 'The destination is a DOS device, not a file'
has 1L 'That is the name of a DOS device'
check "the file given device names is where it was" b_same T/TWO.TXT two.txt
check "no file has a device's name" sh -c '
    ! mdir -i b.img -a -b ::T ::T/SUB | grep -Eqi "CON|LPT1|PRN"'

# a disk that can be changed is read every time, so its directories
# are not in the cache
has 1N 'Cache: 0 directories in 0 of 16,368 bytes.'

# ------------------------------------------------------------------

echo "$pass passed, $fail failed (GR-DOS)"
if [ "$fail" -ne 0 ] || [ "${KEEP:-0}" = 1 ]; then
    echo "work directory: $work"
else
    rm -rf "$work"
fi
[ "$fail" -eq 0 ]
