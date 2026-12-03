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
#include <signal.h>
#include <string.h>
#include "grtree.h"

int crit_error;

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
    if (r.h.al >= 3)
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

int dos_diskfree(int d, unsigned long *kb)
{
    union REGS r;

    r.h.ah = 0x36;
    r.h.dl = (uchar)(d + 1);
    int86(0x21, &r, &r);
    if (r.x.ax == 0xFFFF)
        return 0;
    /* clusters times 512-byte blocks in a cluster, halved; bytes would
     * not fit in 32 bits for a 2 GB drive */
    *kb = (unsigned long)r.x.bx * (((unsigned long)r.x.ax * r.x.cx) >> 9) >> 1;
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

long dos_seek(int h, long off, int whence)
{
    union REGS r;

    r.h.ah = 0x42;
    r.h.al = (uchar)whence;
    r.x.bx = (unsigned)h;
    r.x.cx = (unsigned)((unsigned long)off >> 16);
    r.x.dx = (unsigned)off;
    int86(0x21, &r, &r);
    if (r.x.cflag)
        return -1L;
    return (long)(((unsigned long)r.x.dx << 16) | r.x.ax);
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
