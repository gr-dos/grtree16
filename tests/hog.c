/*
 * hog - runs a program with little memory free, for the tests.
 *
 *   HOG PARAGRAPHS PROGRAM [ARGUMENT]...
 *
 * Takes all of DOS's memory but what PROGRAM, an .EXE file given with
 * its path, needs to load (from its header) and PARAGRAPHS more (in
 * hexadecimal, 16 bytes each), runs it, and exits with its exit
 * status.  PROGRAM then finds about PARAGRAPHS free: a little less,
 * as the size of its environment is only estimated.
 */

#include <dos.h>
#include <stdio.h>
#include <string.h>

static unsigned hex(const char *s)
{
    unsigned v = 0;

    for (; *s; s++)
        v = v * 16 + (unsigned)(*s <= '9' ? *s - '0' : (*s | 32) - 'a' + 10);
    return v;
}

static unsigned largest(void)
{
    union REGS r;

    r.h.ah = 0x48;
    r.x.bx = 0xFFFF;
    int86(0x21, &r, &r);
    return r.x.bx;
}

int main(int argc, char **argv)
{
    static struct {
        unsigned env;
        char __far *tail;
        void __far *fcb1, __far *fcb2;
    } pb;
    static char tail[130], fcb[40];
    unsigned hdr[14], got, need, env, avail, leave;
    union REGS r;
    struct SREGS s;
    int h, i;

    if (argc < 3) {
        fputs("usage: HOG PARAGRAPHS PROGRAM [ARGUMENT]...\n", stdout);
        return 255;
    }
    if (_dos_open(argv[2], 0, &h) || _dos_read(h, hdr, sizeof hdr, &got) ||
        got != sizeof hdr || hdr[0] != 0x5A4D) {
        fputs("hog: not an .EXE file: ", stdout);
        fputs(argv[2], stdout);
        fputs("\n", stdout);
        return 255;
    }
    _dos_close(h);
    /* the PSP, the image (pages of 512 bytes, less the header) and the
     * memory the header asks for beyond it */
    need = 0x10 + hdr[2] * 32 - hdr[4] + hdr[5];
    if (hdr[1])
        need -= (512 - hdr[1]) / 16;
    /* the program's copy of the environment, and the two blocks' headers */
    env = *(unsigned __far *)MK_FP(*(unsigned __far *)MK_FP(_psp, 0x2C) - 1, 3);
    leave = need + hex(argv[1]) + env + 2;

    avail = largest();
    if (avail > leave + 1) {
        r.h.ah = 0x48;
        r.x.bx = avail - leave - 1;
        int86(0x21, &r, &r);
        if (r.x.cflag) {
            fputs("hog: cannot take the memory\n", stdout);
            return 255;
        }
    }

    tail[1] = 0;
    for (i = 3; i < argc; i++) {
        strcat(tail + 1, " ");
        strcat(tail + 1, argv[i]);
    }
    tail[0] = (char)strlen(tail + 1);
    strcat(tail + 1, "\r");
    segread(&s);
    s.es = s.ds;
    pb.env = 0;
    pb.tail = (char __far *)tail;
    pb.fcb1 = pb.fcb2 = (void __far *)fcb;
    r.x.ax = 0x4B00;
    r.x.dx = (unsigned)argv[2];
    r.x.bx = (unsigned)&pb;
    int86x(0x21, &r, &r, &s);
    if (r.x.cflag) {
        fputs("hog: the program could not be loaded\n", stdout);
        return 254;
    }
    r.h.ah = 0x4D;
    int86(0x21, &r, &r);
    return r.h.al;
}
