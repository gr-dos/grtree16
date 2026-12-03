/*
 * dosx.c - DOS calls libc16 has no function for, and the critical
 * error handler.
 *
 * Critical errors (INT 24h): a drive with no disk in it, a
 * write-protected disk or a bad sector makes DOS ask "Abort, Retry,
 * Fail?" over the display.  GR-Tree answers Fail itself, so the DOS
 * call returns an error, which the command that made it reports in the
 * prompt rows; crit_error says which error it was.  Fail is DOS 3.0
 * and later, so on DOS 2.x the handler is not installed and DOS asks.
 */

#include <dos.h>
#include <errno.h>
#include <io.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include "grtree.h"

int crit_error;

static int dos_major;

/* ------------------------------------------------------------------
 * Fault injection, in the test build only (make build/grtreef.exe,
 * -DFAULTS).  A fault is armed by name: its nth call from then on
 * fails as DOS would fail it, and so do the count - 1 calls after it.
 * tests/run.sh arms them from the keystroke script ({FAULT name nth
 * count}) or the environment (GRTREE_FAULT), to reach the error paths
 * no emulator disk produces.
 */

#ifdef FAULTS

static const char *const fault_names[F_COUNT] = {
    "open", "creat", "read", "short", "write", "close", "seek", "rename",
    "unlink", "gettime", "settime", "getattr", "setattr", "alloc",
    /* lookup: dos_lookup fails; miss: it says a file is not there
     * whatever is; olddos: x_creatnew does what it does on DOS 2 */
    "lookup", "miss", "olddos",
    /* find: a directory cannot be read */
    "find",
    /* lost: a write says it wrote every byte and wrote one fewer */
    "lost",
    /* clock: DOS's clock has stopped, at 1 January 1980 */
    "clock",
    /* free: the room on a disk cannot be read */
    "free",
    /* menu: not a fault; counts the command rows written (scr_menu) */
    "menu"
};
static unsigned fault_nth[F_COUNT], fault_count[F_COUNT];
/* the calls of each kind made so far, failed or not */
static unsigned fault_seen[F_COUNT];

static unsigned number(const char **s)
{
    unsigned v = 0;

    while (**s == ' ')
        ++*s;
    while (**s >= '0' && **s <= '9')
        v = v * 10 + (unsigned)(*(*s)++ - '0');
    return v;
}

/* The fault the text begins with, or F_COUNT; *spec is moved past its
 * name. */
static unsigned fault_named(const char **spec)
{
    unsigned k, n;

    for (k = 0; k < F_COUNT; k++) {
        n = strlen(fault_names[k]);
        if (strncmp(*spec, fault_names[k], n) == 0 &&
            ((*spec)[n] == ' ' || !(*spec)[n])) {
            *spec += n;
            break;
        }
    }
    return k;
}

long fault_calls(const char *name)
{
    unsigned k = fault_named(&name);

    return k == F_COUNT ? -1L : (long)fault_seen[k];
}

void fault_note(int k)
{
    fault_seen[k]++;
}

int fault_arm(const char *spec)
{
    unsigned k = fault_named(&spec);

    if (k == F_COUNT)
        return -1;
    fault_nth[k] = number(&spec);
    fault_count[k] = number(&spec);
    if (!fault_nth[k])
        fault_nth[k] = 1;
    if (!fault_count[k])
        fault_count[k] = 1;
    return 0;
}

static int fault(int k)
{
    fault_seen[k]++;
    if (!fault_nth[k] || --fault_nth[k])
        return 0;
    if (--fault_count[k])
        fault_nth[k] = 1;
    errno = EACCES;
    return 1;
}

#define FAULT(k, fail) if (fault(k)) return fail

#else

#define FAULT(k, fail)

#endif

static int __cdecl __far on_critical(unsigned deverror, unsigned errcode,
                                     unsigned __far *devhdr)
{
    (void)deverror;
    (void)devhdr;
    crit_error = (int)(errcode & 0xff) + 1;
    return _HARDERR_FAIL;
}

void dos_init(void)
{
    union REGS r;

    r.x.ax = 0x3000;
    int86(0x21, &r, &r);
    dos_major = r.h.al;
    if (dos_major >= 3)
        _harderr(on_critical);
    /* Ctrl+C and Ctrl+Break must not end the program with the display
     * and the current directory as they are. */
    signal(SIGINT, SIG_IGN);
}

unsigned dos_maxavail(void)
{
    union REGS r;

    r.h.ah = 0x48;
    r.x.bx = 0xFFFF;
    int86(0x21, &r, &r);
    return r.x.bx;
}

unsigned dos_alloc(unsigned paras)
{
    union REGS r;

    FAULT(F_ALLOC, 0);
    r.h.ah = 0x48;
    r.x.bx = paras;
    int86(0x21, &r, &r);
    return r.x.cflag ? 0 : r.x.ax;
}

void dos_free(unsigned seg)
{
    union REGS r;
    struct SREGS s;

    segread(&s);
    s.es = seg;
    r.h.ah = 0x49;
    int86x(0x21, &r, &r, &s);
}

int dos_getdrive(void)
{
    union REGS r;

    r.h.ah = 0x19;
    int86(0x21, &r, &r);
    return r.h.al;
}

void dos_setdrive(int d)
{
    union REGS r;

    r.h.ah = 0x0E;
    r.h.dl = (uchar)d;
    int86(0x21, &r, &r);
}

int dos_diskfree(int d, unsigned long *blocks)
{
    union REGS r;

    FAULT(F_FREE, 0);
    r.h.ah = 0x36;
    r.h.dl = (uchar)(d + 1);
    int86(0x21, &r, &r);
    if (r.x.ax == 0xFFFF)
        return 0;
    /* clusters times 512-byte blocks in a cluster; bytes would not fit
     * in 32 bits for a 4 GB drive */
    *blocks = (unsigned long)r.x.bx * (((unsigned long)r.x.ax * r.x.cx) >> 9);
    return 1;
}

void dos_label(int d, char *buf)
{
    char path[8];
    struct find_t f;
    const char *s;

    strcpy(path, "A:\\*.*");
    path[0] = (char)('A' + d);
    *buf = 0;
    if (_dos_findfirst(path, _A_VOLID, &f) == 0 && (f.attrib & _A_VOLID)) {
        for (s = f.name; *s; s++)
            if (*s != '.')
                *buf++ = *s;
        *buf = 0;
    }
}

/* The date is read before and after the time, and all of them again
 * if midnight came between. */
void dos_clock(char *buf)
{
    union REGS d, t, e;

#ifdef FAULTS
    if (fault(F_CLOCK)) {
        fmt_clock(1980, 1, 1, 0, 0, 0, buf);
        return;
    }
#endif
    do {
        d.h.ah = 0x2A;
        int86(0x21, &d, &d);
        t.h.ah = 0x2C;
        int86(0x21, &t, &t);
        e.h.ah = 0x2A;
        int86(0x21, &e, &e);
    } while (d.h.dl != e.h.dl);
    fmt_clock(d.x.cx, d.h.dh, d.h.dl, t.h.ch, t.h.cl, t.h.dh, buf);
}

long dos_seek(int h, long off, int whence)
{
    union REGS r;

    FAULT(F_SEEK, -1L);
    r.h.ah = 0x42;
    r.h.al = (uchar)whence;
    r.x.bx = (unsigned)h;
    r.x.cx = (unsigned)((unsigned long)off >> 16);
    r.x.dx = (unsigned)off;
    int86(0x21, &r, &r);
    if (r.x.cflag) {
        errno = EACCES;
        return -1L;
    }
    return (long)(((unsigned long)r.x.dx << 16) | r.x.ax);
}

long dos_size(int h)
{
    long size = dos_seek(h, 0L, 2);

    if (size < 0 || dos_seek(h, 0L, 0) < 0)
        return -1L;
    return size;
}

/* ------------------------------------------------------------------
 * The file calls of the commands that change the disk and of the
 * viewer.  Each returns 0, or -1 with errno set.
 */

int x_open(const char *path, unsigned mode, int *h)
{
    FAULT(F_OPEN, -1);
    return _dos_open(path, mode, h) ? -1 : 0;
}

/* errno for the error code of a DOS call made with int86 */
static void set_errno(unsigned code)
{
    errno = code == 2 || code == 3 || code == 18 ? ENOENT :
            code == 4 ? EMFILE : EACCES;
}

int dos_lookup(const char *path)
{
    union REGS r;

    FAULT(F_LOOKUP, -1);
#ifdef FAULTS
    if (fault(F_MISS))
        return 0;
#endif
    r.x.ax = 0x4300;
    r.x.dx = (unsigned)path;
    int86(0x21, &r, &r);
    if (!r.x.cflag)
        return 1;
    /* "file not found" and "no more files" alone mean it is not there;
     * "path not found", "access denied" and the rest do not */
    if (r.x.ax == 2 || r.x.ax == 18)
        return 0;
    set_errno(r.x.ax);
    return -1;
}

int x_creatnew(const char *path, int *h)
{
    union REGS r;
    int old = dos_major < 3, k;

    FAULT(F_CREAT, -1);
#ifdef FAULTS
    if (fault(F_OLDDOS))
        old = 1;
#endif
    if (old) {
        /* nothing else runs between the two calls on DOS 2 */
        k = dos_lookup(path);
        if (k)
            return k;
        return _dos_creat(path, _A_NORMAL, h) ? -1 : 0;
    }
    r.h.ah = 0x5B;
    r.x.cx = 0;
    r.x.dx = (unsigned)path;
    int86(0x21, &r, &r);
    if (!r.x.cflag) {
        *h = (int)r.x.ax;
        return 0;
    }
    if (r.x.ax == 80)       /* file exists */
        return 1;
    set_errno(r.x.ax);
    return -1;
}

int x_read(int h, void __far *buf, unsigned n, unsigned *got)
{
    FAULT(F_READ, -1);
#ifdef FAULTS
    if (fault(F_SHORT))
        n /= 2;
#endif
    return _dos_read(h, buf, n, got) ? -1 : 0;
}

int x_write(int h, const void __far *buf, unsigned n)
{
    unsigned w;

    FAULT(F_WRITE, -1);
#ifdef FAULTS
    if (n && fault(F_LOST))
        return _dos_write(h, buf, n - 1, &w) ? -1 : 0;
#endif
    if (_dos_write(h, buf, n, &w))
        return -1;
    if (w != n) {
        errno = ENOSPC;
        return -1;
    }
    return 0;
}

int x_close(int h)
{
#ifdef FAULTS
    if (fault(F_CLOSE)) {
        _dos_close(h);
        errno = EACCES;
        return -1;
    }
#endif
    return _dos_close(h) ? -1 : 0;
}

int x_rename(const char *from, const char *to)
{
    FAULT(F_RENAME, -1);
    return rename(from, to) ? -1 : 0;
}

int x_unlink(const char *path)
{
    FAULT(F_UNLINK, -1);
    return unlink(path) ? -1 : 0;
}

int x_getattr(const char *path, unsigned *a)
{
    FAULT(F_GETATTR, -1);
    return _dos_getfileattr(path, a) ? -1 : 0;
}

int x_setattr(const char *path, unsigned a)
{
    FAULT(F_SETATTR, -1);
    return _dos_setfileattr(path, a) ? -1 : 0;
}

int x_getftime(int h, unsigned *date, unsigned *time)
{
    FAULT(F_GETTIME, -1);
    return _dos_getftime(h, date, time) ? -1 : 0;
}

int x_setftime(int h, unsigned date, unsigned time)
{
    FAULT(F_SETTIME, -1);
    return _dos_setftime(h, date, time) ? -1 : 0;
}

/* ------------------------------------------------------------------
 * devices and aliases
 */

int is_device(const char *path)
{
    union REGS r;
    int h, dev;

    if (_dos_open(path, 0, &h))
        return 0;
    r.x.ax = 0x4400;
    r.x.bx = (unsigned)h;
    int86(0x21, &r, &r);
    dev = !r.x.cflag && (r.x.dx & 0x80);
    _dos_close(h);
    return dev;
}

/* DOS's own name for the path (INT 21h 60h, DOS 3.0 and later), which
 * sees through SUBST, JOIN and ASSIGN.  out takes 128 bytes. */
static int truename(const char *path, char *out)
{
    union REGS r;
    struct SREGS s;

    segread(&s);
    s.es = s.ds;
    r.h.ah = 0x60;
    r.x.si = (unsigned)path;
    r.x.di = (unsigned)out;
    int86x(0x21, &r, &r, &s);
    return r.x.cflag ? -1 : 0;
}

int same_file(const char *a, const char *b)
{
    static char ta[128], tb[128];

    if (stricmp(a, b) == 0)
        return 1;
    /* DOS 2 has no SUBST, JOIN or ASSIGN: one file has one name */
    if (dos_major < 3)
        return 0;
    if (truename(a, ta) || truename(b, tb))
        return -1;
    return stricmp(ta, tb) == 0;
}

int dos_canon(const char *path, char *out)
{
    if (dos_major < 3) {
        strcpy(out, path);
        return 0;
    }
    return truename(path, out) ? -1 : 1;
}

/* INT 21h 4408h (DOS 3.0 and later) says whether a drive's disk can be
 * changed, and fails for a network drive.  DOS 2 has hard disks from
 * C: on, and no networks. */
int dos_fixed(int d)
{
    union REGS r;

    if (dos_major < 3)
        return d >= 2;
    r.x.ax = 0x4408;
    r.x.bx = (unsigned)(d + 1);
    int86(0x21, &r, &r);
    return !r.x.cflag && r.x.ax == 1;
}

unsigned dos_findfirst(const char *path, unsigned attr, struct find_t *f)
{
    FAULT(F_FIND, 5);
    return _dos_findfirst(path, attr, f);
}

const char *dos_error(void)
{
    switch (crit_error) {
    case 0:
        break;
    case 1:
        return "The disk is write-protected";
    case 3:
        return "The drive is not ready";
    default:
        return "The disk cannot be read or written";
    }
    switch (errno) {
    case ENOENT:
        return "File or directory not found";
    case EACCES:
        return "Access denied";
    case ENOSPC:
        return "The disk is full";
    case EMFILE:
        return "Too many open files";
    case ENOMEM:
        return "Not enough memory";
    case EXDEV:
        return "Not the same drive";
    }
    return "DOS reported an error";
}

int exists(const char *path)
{
    unsigned a;

    return _dos_getfileattr(path, &a) == 0;
}

int is_dir(const char *path)
{
    unsigned a;
    unsigned long kb;

    if (path[0] && path[1] == ':' && path[2] == '\\' && !path[3])
        return dos_diskfree(ch_up(path[0]) - 'A', &kb);
    return _dos_getfileattr(path, &a) == 0 && (a & _A_SUBDIR);
}

void path_join(char *out, const char *dir, const char *name)
{
    int n = strlen(dir);

    memmove(out, dir, n);
    if (n && out[n - 1] != '\\')
        out[n++] = '\\';
    strcpy(out + n, name);
}
