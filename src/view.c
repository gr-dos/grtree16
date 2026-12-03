/*
 * view.c - the text viewer and the hex viewer and editor.
 *
 * V shows a text file as text and a binary file in hex (looks_binary);
 * H and T change between the two.  Nothing can be changed in a file
 * opened with V, and its hex display (view_hex_ro) is a viewer as the
 * text one is: it moves over the file by rows and pages and has no
 * cursor.  E opens the hex editor (view_hex), which has a cursor on a
 * byte, also before editing starts.
 *
 * Neither holds the file in memory, so its size does not matter.  The
 * text viewer keeps the file offset of the top line and reads through
 * a window of the I/O buffer.  The hex viewer reads the page it shows.
 *
 * Hex editing overwrites bytes; the file's length never changes.  A
 * change is kept in a sorted table, as its offset, the new byte and
 * the byte it replaces, until the user saves, which writes the new
 * bytes to the file, or discards, which forgets them.  The table holds
 * MAXPATCH changes; when it is full the user is asked to save before
 * making more.
 *
 * Only bytes that were read can be changed: a page, or a part of one,
 * that DOS could not read is shown as ?? and takes no edits.  If a
 * save fails after some bytes were written, the bytes they replaced
 * are written back, so that the file is as it was and the changes are
 * still unsaved.  If that fails too, the file holds part of the
 * changes: the display says so, and leaving the editor then is not
 * offered as discarding them, since nothing can take them back.
 */

#include <dos.h>
#include <errno.h>
#include <string.h>
#include "grtree.h"

static int vh;                      /* the file, open for reading */
static unsigned long boff;          /* the text window: offset, length */
static unsigned blen;
static unsigned long vsize;
static const char *vpath;
static int rderr;                   /* a read of the text failed */
static int wrote;                   /* a save was begun */
static int may_edit;                /* opened to edit, not to view */

static void title(const char *kind, const char *state)
{
    scr_fill(0, 0, A_TITLE, ' ', 80);
    scr_put(0, 1, A_TITLE, kind, 0);
    scr_put(0, 7, A_TITLE, vpath, 28);
    scr_put(0, 37, A_TITLE, state, 0);
}

/* ------------------------------------------------------------------
 * text
 */

static int vbyte(unsigned long off)
{
    if (off >= vsize)
        return -1;
    if (off < boff || off >= boff + blen) {
        /* a quarter of the window before the offset, for reading back */
        boff = off > iosize / 4 ? (off - iosize / 4) & ~0x1FFUL : 0;
        blen = 0;
        if (dos_seek(vh, (long)boff, 0) < 0 ||
            x_read(vh, iobuf, iosize, &blen))
            blen = 0;
        /* inside the file's length, so not its end: a failure */
        if (off >= boff + blen) {
            rderr = 1;
            return -1;
        }
    }
    return ((uchar __far *)iobuf)[(unsigned)(off - boff)];
}

/* Shows the line at off in the row, unless row is negative, and
 * returns the offset of the next line.  A line ends at a line feed or
 * at the right edge; tabs go to every eighth column. */
static unsigned long text_line(unsigned long off, int row)
{
    char line[81];
    int col = 0, c;

    while (off < vsize) {
        c = vbyte(off);
        if (c < 0) {
            off = vsize;
            break;
        }
        off++;
        if (c == '\n')
            break;
        if (c == '\r')
            continue;
        if (c == '\t') {
            do
                line[col++] = ' ';
            while ((col & 7) && col < 80);
        } else {
            line[col++] = (char)(c ? c : ' ');
        }
        if (col >= 80) {
            /* a line end at the edge is this line's, not an empty one */
            if (vbyte(off) == '\r')
                off++;
            if (vbyte(off) == '\n')
                off++;
            break;
        }
    }
    if (row >= 0) {
        line[col] = 0;
        scr_put(row, 0, A_NORMAL, line, 80);
    }
    return off;
}

/* The offset of the line before the one at off.  A line with no line
 * feed in the 2 KB before it is taken to start there. */
static unsigned long prev_line(unsigned long off)
{
    unsigned long lim, p, q;

    if (off == 0)
        return 0;
    lim = off > 2048 ? off - 2048 : 0;
    p = off - 1;
    while (p > lim && vbyte(p - 1) != '\n')
        p--;
    for (;;) {
        q = text_line(p, -1);
        if (q >= off)
            return p;
        p = q;
    }
}

#define TROWS 23

/* Returns 'H' to change to the hex viewer, 0 to leave.  A read
 * failure ends the view: a page with lines missing would pass for the
 * file. */
static int view_text(void)
{
    char size[24];
    unsigned long top = 0, off, t;
    int row, i, k;

    strcat(fmt_num(vsize, size), " bytes");
    scr_clear();
    scr_menu(24, " ~\x18 \x19 PgUp PgDn Home End~ move   ~H~ hex   ~ESC~ leave");
    for (;;) {
        title("View:", size);
        off = top;
        for (row = 1; row <= TROWS; row++) {
            if (off < vsize)
                off = text_line(off, row);
            else
                scr_fill(row, 0, A_NORMAL, ' ', 80);
        }
        if (rderr) {
            notify("Cannot read the file", dos_error());
            return 0;
        }
        k = ch_up(key_get());
        switch (k) {
        case K_DOWN:
            if (off < vsize)
                top = text_line(top, -1);
            break;
        case K_UP:
            top = prev_line(top);
            break;
        case K_PGDN:
            for (i = 1; i < TROWS && off < vsize; i++) {
                t = text_line(top, -1);
                if (t >= vsize)
                    break;
                top = t;
            }
            break;
        case K_END:
            top = vsize;
            /* fall through */
        case K_PGUP:
            for (i = 1; i < TROWS; i++)
                top = prev_line(top);
            break;
        case K_HOME:
            top = 0;
            break;
        case 'H':
            return 'H';
        case K_ESC:
        case K_ENTER:
        case 'Q':
            return 0;
        }
    }
}

/* ------------------------------------------------------------------
 * hex
 */

#define HROWS    21
#define HPAGE    (HROWS * 16)
#define MAXPATCH 800
#define HEXCOL   12
#define ASCCOL   62

#pragma pack(__push, 1)
struct patch {
    unsigned long off;
    uchar val;
    uchar orig;         /* what the file has there */
};
#pragma pack(__pop)

static struct patch patches[MAXPATCH];      /* in order of offset */
static int npatch;
static uchar hpage[HPAGE];
static unsigned hlen;               /* bytes of the page that were read */
static int herr;                    /* 1 none of it was, 2 not all */
static int hpartial;                /* a failed save left changes in the file */
static unsigned long htop, hpos;
static int hfield, hnib, hedit;
static int hcursor;                 /* the byte at hpos is shown as the cursor's */

/* The first change at or after off. */
static int patch_find(unsigned long off)
{
    int lo = 0, hi = npatch, mid;

    while (lo < hi) {
        mid = (lo + hi) / 2;
        if (patches[mid].off < off)
            lo = mid + 1;
        else
            hi = mid;
    }
    return lo;
}

/* Reads the page at htop.  Bytes of the file that the read did not
 * give are not in hpage, whatever it held before. */
static void load_page(void)
{
    unsigned long left = vsize > htop ? vsize - htop : 0;
    unsigned want = left > HPAGE ? HPAGE : (unsigned)left;
    int i;

    hlen = 0;
    herr = 0;
    if (want && (vh < 0 || dos_seek(vh, (long)htop, 0) < 0 ||
                 x_read(vh, hpage, want, &hlen))) {
        hlen = 0;
        herr = 1;
    } else if (hlen < want) {
        herr = 2;
    }
    for (i = patch_find(htop); i < npatch && patches[i].off < htop + hlen; i++)
        hpage[(unsigned)(patches[i].off - htop)] = patches[i].val;
}

static void hex_row(int r)
{
    char line[81];
    unsigned long off = htop + (unsigned)r * 16;
    unsigned i, n, m, v;

    memset(line, ' ', 80);
    line[80] = 0;
    /* m bytes of the file are in this row, and n of them were read */
    m = off < vsize ? (vsize - off > 16 ? 16 : (unsigned)(vsize - off)) : 0;
    n = (unsigned)r * 16 < hlen ? hlen - (unsigned)r * 16 : 0;
    if (n > m)
        n = m;
    if (m || (r == 0 && vsize == 0)) {
        fmt_hex(off, 8, line + 2);
        line[10] = ' ';
    }
    for (i = 0; i < m; i++) {
        if (i < n) {
            v = hpage[(unsigned)r * 16 + i];
            fmt_hex(v, 2, line + HEXCOL + i * 3);
            line[ASCCOL + i] = (char)(v < 32 ? '.' : v);
        } else {
            line[HEXCOL + i * 3] = line[HEXCOL + i * 3 + 1] = '?';
            line[ASCCOL + i] = '?';
        }
        line[HEXCOL + i * 3 + 2] = (char)(i == 7 && m > 8 ? '-' : ' ');
    }
    scr_put(1 + r, 0, A_NORMAL, line, 80);
    /* the byte at the cursor, in both columns */
    if (hcursor && vsize && hpos >= off && hpos < off + 16) {
        i = (unsigned)(hpos - off);
        line[HEXCOL + i * 3 + 2] = 0;
        scr_put(1 + r, HEXCOL + i * 3, A_SEL, line + HEXCOL + i * 3, 2);
        line[ASCCOL + i + 1] = 0;
        scr_put(1 + r, ASCCOL + i, A_SEL, line + ASCCOL + i, 1);
    }
}

static void hex_menu(void)
{
    scr_fill(22, 0, A_NORMAL, ' ', 160);
    if (hedit)
        scr_menu(24, " Type to overwrite   ~TAB~ hex/text   ~F2~ save"
                     "   ~F5~ go to   ~ESC~ stop editing");
    else if (may_edit)
        scr_menu(24, " ~E~dit   ~G~o to offset   ~T~ext   ~ESC~ leave");
    else
        scr_menu(24, " ~\x18 \x19 PgUp PgDn Home End~ move   ~G~o to offset"
                     "   ~T~ext   ~ESC~ leave");
}

/* Writes the changes numbered below lim to the file, in runs of
 * neighbouring bytes: the new bytes, or with `back` the bytes they
 * replaced.  0, or -1 with *end the number of the change after the run
 * that was not written. */
static int write_runs(int h, int lim, int back, int *end)
{
    uchar run[32];
    unsigned n;
    int i, j;

    for (i = 0; i < lim; i = j) {
        n = 0;
        j = i;
        do {
            run[n++] = back ? patches[j].orig : patches[j].val;
            j++;
        } while (j < lim && n < sizeof run &&
                 patches[j].off == patches[j - 1].off + 1);
        *end = j;
        if (dos_seek(h, (long)patches[i].off, 0) < 0 || x_write(h, run, n))
            return -1;
    }
    return 0;
}

/* Writes the changes to the file.  1: saved.  0: not saved, and the
 * changes are kept to try again; the file is as it was, unless
 * hpartial says it holds part of them.  -1: saved, but the file could
 * not be opened again to go on. */
static int hex_save(void)
{
    const char *err;
    int h, end, undone;

    if (!npatch)
        return 1;
    if (x_open(vpath, 2, &h)) {
        notify("Cannot open the file for writing; nothing is saved", dos_error());
        return 0;
    }
    wrote = 1;
    if (write_runs(h, npatch, 0, &end)) {
        err = dos_error();
        /* Put back what was written: the runs up to the one that
         * failed, of which a part may be in the file.  After an
         * earlier save that could not be undone, any of them may be. */
        undone = write_runs(h, hpartial ? npatch : end, 1, &end) == 0;
        if (x_close(h))
            undone = 0;
        if (undone) {
            hpartial = 0;
            notify("Cannot write the file; it is as it was before the save", err);
        } else {
            hpartial = 1;
            notify("Cannot write the file, nor put back what was written",
                   "The file now holds part of the changes");
        }
        return 0;
    }
    if (x_close(h)) {
        hpartial = 1;
        notify("Cannot finish writing the file", "It may hold part of the changes");
        return 0;
    }
    npatch = 0;
    hpartial = 0;
    /* Read what is on the disk now.  A handle opened before the write
     * need not show it: DOSBox-X keeps each handle of a host file its
     * own buffer. */
    _dos_close(vh);
    blen = 0;
    if (x_open(vpath, 0, &vh)) {
        vh = -1;
        notify("The changes are saved, but the file cannot be opened again",
               dos_error());
        return -1;
    }
    return 1;
}

/* Whether the byte at the cursor was read, and so can be changed. */
static int can_edit(void)
{
    if (hpos >= htop && hpos - htop < hlen)
        return 1;
    notify("This byte could not be read from the file",
           "A byte that is not shown cannot be changed");
    return 0;
}

/* Changes the byte at the cursor, which was read.  0 if the table is
 * full. */
static int set_byte(unsigned v)
{
    int i = patch_find(hpos);

    if (i == npatch || patches[i].off != hpos) {
        if (npatch == MAXPATCH) {
            notify("Too many changes to hold", "Save them with F2, then go on");
            return 0;
        }
        memmove(&patches[i + 1], &patches[i], (npatch - i) * sizeof(struct patch));
        patches[i].off = hpos;
        /* no change was there, so the page has the file's own byte */
        patches[i].orig = hpage[(unsigned)(hpos - htop)];
        npatch++;
    }
    patches[i].val = (uchar)v;
    hpage[(unsigned)(hpos - htop)] = (uchar)v;
    return 1;
}

static int start_edit(void)
{
    unsigned a;

    if (vsize == 0) {
        notify("The file is empty", "There are no bytes to overwrite");
        return 0;
    }
    if (_dos_getfileattr(vpath, &a) == 0 && (a & _A_RDONLY)) {
        notify("The file is read-only", "Change its attributes to edit it");
        return 0;
    }
    hfield = hnib = 0;
    return 1;
}

static int hex_digit(int k)
{
    k = ch_up(k);
    if (k >= '0' && k <= '9')
        return k - '0';
    if (k >= 'A' && k <= 'F')
        return k - 'A' + 10;
    return -1;
}

/* Reads the page at htop and says so if it could not all be read. */
static void show_page(void)
{
    load_page();
    if (herr == 1)
        notify("Cannot read this part of the file", dos_error());
    else if (herr)
        notify("Cannot read all of this part of the file",
               "The bytes shown as ?? were not read");
}

/* The hex display of a file opened to view (V).  It moves over the
 * file as the text viewer does, a row or a page at a time, and has no
 * cursor: no byte is picked out, and the title has the offset of the
 * first row.  The last page ends with the file's last row, so Down
 * and PgDn stop there.  Returns 'T' to change to the text viewer, 0 to
 * leave. */
static int view_hex_ro(void)
{
    char buf[INPUTMAX + 1];
    /* the first row of the last page */
    unsigned long maxtop = vsize > HPAGE ?
                           ((vsize - 1) & ~15UL) - (HPAGE - 16) : 0;
    unsigned long to;
    int k, r;

    scr_clear();
    hedit = hcursor = 0;
    to = htop;
    htop = ~0UL;
    for (;;) {
        to &= ~15UL;
        if (to > maxtop)
            to = maxtop;
        if (to != htop) {
            htop = to;
            show_page();
            for (r = 0; r < HROWS; r++)
                hex_row(r);
            hex_menu();
        }
        strcpy(buf, "at ");
        fmt_hex(htop, 8, buf + 3);
        strcat(buf, " of ");
        fmt_hex(vsize, 8, buf + 15);
        title("Hex:", buf);
        k = key_get();
        switch (k) {
        case K_UP:   to = htop >= 16 ? htop - 16 : 0; break;
        case K_DOWN: to = htop + 16; break;
        case K_PGUP: to = htop >= HPAGE - 16 ? htop - (HPAGE - 16) : 0; break;
        case K_PGDN: to = htop + (HPAGE - 16); break;
        case K_HOME: to = 0; break;
        case K_END:  to = maxtop; break;
        case K_ESC:
        case K_ENTER:
            return 0;
        case K_F5:
        goto_offset:
            buf[0] = 0;
            if (input("Go to offset (hexadecimal):", buf, 8) && buf[0] &&
                !parse_hex(buf, &to)) {
                notify("Not a hexadecimal number", buf);
                to = htop;
            }
            /* the rows under the prompt */
            hex_menu();
            break;
        default:
            switch (ch_up(k)) {
            case 'G':
                goto goto_offset;
            case 'T':
                return 'T';
            case 'Q':
                return 0;
            }
        }
    }
}

/* The hex editor (E), and its display before editing starts or when
 * it cannot: a cursor on one byte, which the keys move.  Returns 'T'
 * to change to the text viewer, 0 to leave. */
static int view_hex(int edit)
{
    char buf[INPUTMAX + 1];
    unsigned long last = vsize ? vsize - 1 : 0, was = hpos, to;
    int full = 1, load = 1, k, d, r;

    scr_clear();
    hcursor = 1;
    hedit = edit && start_edit();
    for (;;) {
        if (hpos < htop || hpos >= htop + HPAGE) {
            htop = hpos & ~15UL;
            if (htop >= (unsigned long)(HPAGE - 16) && hpos > was)
                htop -= HPAGE - 16;
            load = 1;
        }
        if (load) {
            show_page();
            load = 0;
            full = 1;
        }
        if (full) {
            for (r = 0; r < HROWS; r++)
                hex_row(r);
            hex_menu();
            full = 0;
        }
        strcpy(buf, "at ");
        fmt_hex(hpos, 8, buf + 3);
        strcat(buf, " of ");
        fmt_hex(vsize, 8, buf + 15);
        if (hedit)
            strcat(buf, !npatch ? "  EDIT" :
                        hpartial ? "  EDIT, partly saved" : "  EDIT, not saved");
        title("Hex:", buf);
        if (hedit)
            scr_cursor(1 + (int)((hpos - htop) / 16),
                       hfield ? ASCCOL + (int)(hpos & 15)
                              : HEXCOL + (int)(hpos & 15) * 3 + hnib);
        was = hpos;
        to = hpos;
        k = key_get();
        scr_cursor(-1, 0);
        switch (k) {
        case K_LEFT:  if (to) to--; break;
        case K_RIGHT: to++; break;
        case K_UP:    if (to >= 16) to -= 16; break;
        case K_DOWN:  if (to + 16 <= last) to += 16; break;
        case K_PGUP:  to = to >= HPAGE ? to - HPAGE : to & 15; break;
        case K_PGDN:  if (to + HPAGE <= last) to += HPAGE; else to = last; break;
        case K_HOME:  to = 0; break;
        case K_END:   to = last; break;
        case K_F5:
        goto_offset:
            buf[0] = 0;
            full = 1;
            if (input("Go to offset (hexadecimal):", buf, 8) && buf[0]) {
                if (parse_hex(buf, &to))
                    hnib = 0;
                else
                    notify("Not a hexadecimal number", buf);
            }
            break;
        default:
            if (!hedit) {
                switch (ch_up(k)) {
                case 'E':
                    if (may_edit) {
                        hedit = start_edit();
                        full = 1;
                    }
                    break;
                case 'G':
                    goto goto_offset;
                case 'T':
                    return 'T';
                case K_ESC:
                case K_ENTER:
                case 'Q':
                    return 0;
                }
                break;
            }
            if (k == K_TAB) {
                hfield ^= 1;
                hnib = 0;
            } else if (k == K_F2) {
                if (hex_save() < 0)
                    return 0;
                load = 1;
            } else if (k == K_ESC) {
                full = 1;
                if (npatch) {
                    /* a part in the file is not undone by forgetting
                     * the changes, so that is not called discarding */
                    if (hpartial)
                        k = ask("The file holds part of the changes, which "
                                "cannot be taken back", vpath,
                                " ~Y~ try to save again   ~N~ leave the file "
                                "as it is now   ~ESC~ go on editing", "YN");
                    else
                        k = ask("Save the changes to the file?", vpath,
                                " ~Y~es   ~N~o, discard them   ~ESC~ go on editing",
                                "YN");
                    if (!k)
                        break;
                    if (k == 'Y' && (r = hex_save()) <= 0) {
                        if (r < 0)
                            return 0;
                        break;
                    }
                    npatch = 0;
                    hpartial = 0;
                    load = 1;
                }
                hedit = 0;
            } else if ((hfield ? k >= ' ' && k < 0x100 : hex_digit(k) >= 0) &&
                       !can_edit()) {
                full = 1;
            } else if (hfield) {
                if (k >= ' ' && k < 0x100) {
                    if (set_byte((unsigned)k)) {
                        hex_row((int)((hpos - htop) / 16));
                        to++;
                    } else {
                        full = 1;
                    }
                }
            } else if ((d = hex_digit(k)) >= 0) {
                r = hpage[(unsigned)(hpos - htop)];
                r = hnib ? (r & 0xF0) | d : (r & 0x0F) | (d << 4);
                if (!set_byte((unsigned)r)) {
                    full = 1;
                } else {
                    hex_row((int)((hpos - htop) / 16));
                    hnib ^= 1;
                    if (!hnib)
                        to++;
                }
            }
        }
        if (to > last)
            to = last;
        if (to != hpos) {
            hnib = 0;
            hpos = to;
            if (!full && was >= htop && was < htop + HPAGE)
                hex_row((int)((was - htop) / 16));
            if (!full && hpos >= htop && hpos < htop + HPAGE)
                hex_row((int)((hpos - htop) / 16));
        }
    }
}

/* How much of the start of a file is looked at to tell text from
 * binary. */
#define SNIFF 1024

/* Whether the file is binary: one of its first bytes is not found in
 * text (is_binary).  An empty file, and one that cannot be read, which
 * the text viewer then says, is not.  The bytes are read through the
 * text viewer's window, which has them for what is shown next. */
static int looks_binary(void)
{
    unsigned long off;
    int c;

    for (off = 0; off < SNIFF && (c = vbyte(off)) >= 0; off++)
        if (is_binary(c))
            return 1;
    return 0;
}

int view_file(const char *path, int edit)
{
    long size;
    int m;

    if (x_open(path, 0, &vh)) {
        notify("Cannot open the file", dos_error());
        return 0;
    }
    size = dos_size(vh);
    if (size < 0) {
        notify("Cannot read the length of the file", dos_error());
        _dos_close(vh);
        return 0;
    }
    wrote = 0;
    vsize = (unsigned long)size;
    vpath = path;
    boff = 0;
    blen = 0;
    rderr = 0;
    npatch = 0;
    hpartial = 0;
    htop = hpos = 0;
    may_edit = edit;
    m = edit || looks_binary() ? 'H' : 'T';
    while (m) {
        m = m != 'H' ? view_text() : may_edit ? view_hex(edit) : view_hex_ro();
        edit = 0;
    }
    if (vh >= 0)
        _dos_close(vh);
    dirty = D_ALL;
    return wrote;
}
