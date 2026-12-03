/*
 * view.c - the text viewer and the hex viewer and editor.
 *
 * Neither holds the file in memory, so its size does not matter.  The
 * text viewer keeps the file offset of the top line and reads through
 * a window of the I/O buffer.  The hex viewer reads the page it shows.
 *
 * Hex editing overwrites bytes; the file's length never changes.  A
 * change is kept as an (offset, byte) pair in a sorted table until the
 * user saves, which writes the pairs to the file, or discards, which
 * forgets them.  The table holds MAXPATCH changes; when it is full the
 * user is asked to save before making more.
 */

#include <dos.h>
#include <string.h>
#include "grtree.h"

static int vh;                      /* the file, open for reading */
static unsigned long boff;          /* the text window: offset, length */
static unsigned blen;
static unsigned long vsize;
static const char *vpath;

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
            _dos_read(vh, iobuf, iosize, &blen))
            blen = 0;
        if (off >= boff + blen)
            return -1;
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

/* Returns 'H' to change to the hex viewer, 0 to leave. */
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
};
#pragma pack(__pop)

static struct patch patches[MAXPATCH];      /* in order of offset */
static int npatch;
static uchar hpage[HPAGE];
static unsigned hlen;
static unsigned long htop, hpos;
static int hfield, hnib, hedit;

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

static void load_page(void)
{
    int i;

    hlen = 0;
    if (dos_seek(vh, (long)htop, 0) < 0 || _dos_read(vh, hpage, HPAGE, &hlen))
        hlen = 0;
    for (i = patch_find(htop); i < npatch && patches[i].off < htop + hlen; i++)
        hpage[(unsigned)(patches[i].off - htop)] = patches[i].val;
}

static void hex_row(int r)
{
    char line[81];
    unsigned long off = htop + (unsigned)r * 16;
    unsigned i, n, v;

    memset(line, ' ', 80);
    line[80] = 0;
    n = (unsigned)r * 16 < hlen ? hlen - (unsigned)r * 16 : 0;
    if (n > 16)
        n = 16;
    if (n || (r == 0 && vsize == 0)) {
        fmt_hex(off, 8, line + 2);
        line[10] = ' ';
    }
    for (i = 0; i < n; i++) {
        v = hpage[(unsigned)r * 16 + i];
        fmt_hex(v, 2, line + HEXCOL + i * 3);
        line[HEXCOL + i * 3 + 2] = (char)(i == 7 && n > 8 ? '-' : ' ');
        line[ASCCOL + i] = (char)(v < 32 ? '.' : v);
    }
    scr_put(1 + r, 0, A_NORMAL, line, 80);
    /* the byte at the cursor, in both columns */
    if (vsize && hpos >= off && hpos < off + 16) {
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
    else
        scr_menu(24, " ~E~dit   ~G~o to offset   ~T~ext   ~ESC~ leave");
}

/* Writes the changes to the file.  A failure keeps them all, so the
 * save can be tried again. */
static int hex_save(void)
{
    uchar run[32];
    int h, i, j;
    unsigned n, w;

    if (!npatch)
        return 1;
    if (_dos_open(vpath, 1, &h)) {
        notify("Cannot open the file for writing", dos_error());
        return 0;
    }
    for (i = 0; i < npatch; i = j) {
        n = 0;
        j = i;
        do
            run[n++] = patches[j++].val;
        while (j < npatch && n < sizeof run &&
               patches[j].off == patches[j - 1].off + 1);
        if (dos_seek(h, (long)patches[i].off, 0) < 0 ||
            _dos_write(h, run, n, &w) || w != n) {
            notify("Cannot write the file; the changes are not all saved",
                   dos_error());
            _dos_close(h);
            return 0;
        }
    }
    if (_dos_close(h)) {
        notify("Cannot write the file", dos_error());
        return 0;
    }
    npatch = 0;
    /* Read what is on the disk now.  A handle opened before the write
     * need not show it: DOSBox-X keeps each handle of a host file its
     * own buffer. */
    _dos_close(vh);
    if (_dos_open(vpath, 0, &vh))
        vh = -1;
    blen = 0;
    return 1;
}

/* Changes the byte at the cursor.  0 if the table is full. */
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

/* Returns 'T' to change to the text viewer, 0 to leave. */
static int view_hex(int edit)
{
    char buf[INPUTMAX + 1];
    unsigned long last = vsize ? vsize - 1 : 0, was = hpos, to;
    int full = 1, k, d, r;

    scr_clear();
    hedit = edit && start_edit();
    for (;;) {
        if (hpos < htop || hpos >= htop + HPAGE) {
            htop = hpos & ~15UL;
            if (htop >= (unsigned long)(HPAGE - 16) && hpos > was)
                htop -= HPAGE - 16;
            full = 1;
        }
        if (full) {
            load_page();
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
            strcat(buf, npatch ? "  EDIT, not saved" : "  EDIT");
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
                    hedit = start_edit();
                    full = 1;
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
                hex_save();
                full = 1;
            } else if (k == K_ESC) {
                full = 1;
                if (npatch) {
                    k = ask("Save the changes to the file?", vpath,
                            " ~Y~es   ~N~o, discard them   ~ESC~ go on editing",
                            "YN");
                    if (!k || (k == 'Y' && !hex_save()))
                        break;
                    npatch = 0;
                }
                hedit = 0;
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

void view_file(const char *path, int edit)
{
    int m;

    if (_dos_open(path, 0, &vh)) {
        notify("Cannot open the file", dos_error());
        return;
    }
    vsize = (unsigned long)dos_seek(vh, 0L, 2);
    vpath = path;
    boff = 0;
    blen = 0;
    npatch = 0;
    htop = hpos = 0;
    m = edit ? 'H' : 'T';
    while (m) {
        m = m == 'H' ? view_hex(edit) : view_text();
        edit = 0;
    }
    if (vh >= 0)
        _dos_close(vh);
    dirty = D_ALL;
}
