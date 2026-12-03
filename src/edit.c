/*
 * edit.c - the text editor.
 *
 * E opens a text file here and any other file in the hex editor
 * (view.c); text is told from binary as V tells it, by the file's
 * first bytes (is_binary).
 *
 * The whole file is in memory, in a block taken from DOS for as long
 * as the editor is open: all DOS has to spare, up to one segment.  If
 * that is too little for the file and ROOM bytes to type into, the
 * cache of directory listings gives its block up first; a file that
 * still does not fit is not opened here.  The text is held with a gap
 * at the cursor: the bytes before the cursor are at the start of the
 * block and the bytes after it at the end, so typing and deleting move
 * nothing, and moving the cursor moves a byte across the gap.
 *
 * A line is as long as it is: it is not wrapped, the display moves
 * sideways with the cursor, and columns are counted in 32 bits
 * (colnum), since a line of tabs has more of them than 65,535.
 *
 * The file's bytes are kept as they are.  A line ends at a line feed;
 * a carriage return before it belongs to the line end and is not
 * shown, and the cursor does not come to rest between the two.  Enter
 * puts in both.  Nothing else is added or taken away, so a file that
 * is opened and saved unchanged is the same file, and one that is
 * opened and left is not written at all.
 *
 * A save writes a new file beside the old one and puts it in the old
 * one's place only when it is whole (file_replace, ops.c), as a copy
 * onto an existing file does.
 */

#include <dos.h>
#include <string.h>
#include "grtree.h"

#define ROWS  23            /* rows 1 to 23 */
#define ROOM  1024          /* the least room to type into */
#define SNIFF 1024          /* as view.c's */

static unsigned bseg;
static char __far *buf;
static unsigned cap;        /* the block's size */
static unsigned gs, ge;     /* the gap: the cursor is at gs */
static unsigned top;        /* where the first line shown starts */
static unsigned line, topline;      /* of the cursor, of the first row */
/* A column of the display.  Tabs make a line of the file wider than
 * its bytes: a block of 65,520 bytes of them is 524,160 columns, so a
 * column does not fit in 16 bits as an offset in the text does. */
typedef unsigned long colnum;

static colnum left;         /* the first column shown */
static colnum want;         /* the column Up and Down make for */
static int changed;
static unsigned eattr;      /* the file's attributes */
static int orphan;          /* a save failed and could not put the file
                               back: no file has its name now */
static const char *epath;

/* The text's length, and the byte at an offset in it. */
static unsigned length(void)
{
    return cap - (ge - gs);
}

static int at(unsigned i)
{
    return (uchar)buf[i < gs ? i : i + (ge - gs)];
}

/* ------------------------------------------------------------------
 * moving
 */

/* One byte, or a line end, to the left.  0 at the start of the text. */
static int go_left(void)
{
    if (!gs)
        return 0;
    buf[--ge] = buf[--gs];
    if (buf[ge] == '\n') {
        line--;
        if (gs && buf[gs - 1] == '\r')
            buf[--ge] = buf[--gs];
    }
    return 1;
}

static int go_right(void)
{
    if (ge == cap)
        return 0;
    if (buf[ge] == '\r' && ge + 1 < cap && buf[ge + 1] == '\n')
        buf[gs++] = buf[ge++];
    if (buf[ge] == '\n')
        line++;
    buf[gs++] = buf[ge++];
    return 1;
}

/* Whether the cursor is at the end of its line. */
static int at_eol(void)
{
    return ge == cap || buf[ge] == '\n' ||
           (buf[ge] == '\r' && ge + 1 < cap && buf[ge + 1] == '\n');
}

/* Where the cursor's line starts. */
static unsigned line_start(void)
{
    unsigned i = gs;

    while (i && buf[i - 1] != '\n')
        i--;
    return i;
}

/* The column after a character at column col. */
static colnum next_col(colnum col, int c)
{
    return c == '\t' ? (col | 7) + 1 : col + 1;
}

/* The cursor's column on the display, from 0. */
static colnum column(void)
{
    unsigned i;
    colnum col = 0;

    for (i = line_start(); i < gs; i++)
        col = next_col(col, (uchar)buf[i]);
    return col;
}

static void to_line_start(void)
{
    while (gs && buf[gs - 1] != '\n')
        go_left();
}

/* Along the line to the wanted column, or to the line's end. */
static void to_column(void)
{
    colnum col = 0;

    while (!at_eol() && next_col(col, (uchar)buf[ge]) <= want) {
        col = next_col(col, (uchar)buf[ge]);
        go_right();
    }
}

static void go_up(void)
{
    to_line_start();
    if (go_left())
        to_line_start();
    to_column();
}

static void go_down(void)
{
    while (!at_eol())
        go_right();
    if (go_right())
        to_column();
}

/* ------------------------------------------------------------------
 * changing
 */

/* Whether the gap has room for n more bytes; says so if not. */
static int room(unsigned n)
{
    if (ge - gs >= n)
        return 1;
    notify("There is no more room in memory for this file",
           "Save it; a larger file needs an editor of its own");
    return 0;
}

static int insert(int c)
{
    if (!room(1))
        return 0;
    buf[gs++] = (char)c;
    changed = 1;
    return 1;
}

static void backspace(void)
{
    if (!gs)
        return;
    if (buf[--gs] == '\n') {
        line--;
        if (gs && buf[gs - 1] == '\r')
            gs--;
    }
    changed = 1;
}

static void del(void)
{
    if (ge == cap)
        return;
    if (buf[ge] == '\r' && ge + 1 < cap && buf[ge + 1] == '\n')
        ge++;
    ge++;
    changed = 1;
}

static void del_line(void)
{
    to_line_start();
    while (!at_eol())
        del();
    del();
}

/* ------------------------------------------------------------------
 * the display
 */

/* Shows the line that starts at offset off in the row, and returns
 * where the next line starts. */
static unsigned show_line(unsigned off, int row)
{
    char out[81];
    unsigned n = length();
    colnum col = 0, next;
    int c;

    memset(out, ' ', 80);
    out[80] = 0;
    while (off < n && (c = at(off)) != '\n') {
        off++;
        next = next_col(col, c);
        if (c == '\r' && off < n && at(off) == '\n')
            continue;
        /* a tab is its blanks; a null would end the row */
        if (c != '\t' && c != 0 && col >= left && col < left + 80)
            out[(unsigned)(col - left)] = (char)c;
        col = next;
    }
    scr_put(row, 0, A_NORMAL, out, 80);
    return off < n ? off + 1 : off;
}

static void show_title(void)
{
    char state[44], num[14];

    strcpy(state, "Line ");
    strcat(state, fmt_num((unsigned long)line + 1, num));
    strcat(state, "  Col ");
    strcat(state, fmt_num(column() + 1, num));
    if (changed)
        strcat(state, "  not saved");
    scr_fill(0, 0, A_TITLE, ' ', 80);
    scr_put(0, 1, A_TITLE, "Edit:", 0);
    scr_put(0, 7, A_TITLE, epath, 40);
    scr_put(0, 49, A_TITLE, state, 0);
}

/* Brings the cursor's line and column into the rows and columns
 * shown.  Returns whether what is shown moved. */
static int scroll(void)
{
    colnum col = column();
    int moved = 0;

    if (line < topline) {
        topline = line;
        top = line_start();
        moved = 1;
    }
    while (line >= topline + ROWS) {
        /* top is before the cursor, so before the gap */
        while (buf[top++] != '\n')
            ;
        topline++;
        moved = 1;
    }
    if (col < left) {
        left = col & ~7UL;
        moved = 1;
    } else if (col >= left + 80) {
        left = (col - 72) & ~7UL;
        moved = 1;
    }
    return moved;
}

static void show_all(void)
{
    unsigned off = top;
    int row;

    for (row = 1; row <= ROWS; row++)
        off = show_line(off, row);
    scr_menu(24, " Type to insert   ~F2~ save   ~^Y~ delete line"
                 "   ~^PgUp ^PgDn~ start, end   ~ESC~ leave");
}

/* ------------------------------------------------------------------
 * the file
 */

/* Writes the text to a new file and puts it in the file's place,
 * once the new file, closed, is found to be the text's length: what
 * the directory says of it, not what the writes said (as copy_data in
 * ops.c checks a copy).  The text stays not saved unless every step
 * succeeds.
 *    1  saved
 *    2  saved, with the old file left under a temporary name
 *    0  not saved; the file is as it was
 *   -2  not saved, and the directory is not as the file list has it:
 *       a temporary file is left, or the file as it was could not be
 *       put back under its name (orphan) and is kept under another */
static int save(void)
{
    char tmp[PATHMAX + 16], aside[PATHMAX + 16];
    const char *msg = 0;
    long size;
    int h, r;

    /* the attributes are the file's, while there is one */
    if ((!orphan && x_getattr(epath, &eattr)) || file_scratch(epath, tmp, &h)) {
        msg = file_why();
    } else {
        if ((gs && x_write(h, buf, gs)) ||
            (ge < cap && x_write(h, buf + ge, cap - ge))) {
            msg = file_why();
            _dos_close(h);
        } else if (x_close(h) ||
                   x_setattr(tmp, (eattr & (_A_HIDDEN | _A_SYSTEM)) | _A_ARCH)) {
            msg = file_why();
        } else if (x_open(tmp, 0, &h)) {
            msg = crit_error ? dos_error() : "The saved file cannot be checked";
        } else {
            size = dos_size(h);
            if (size < 0)
                msg = crit_error ? dos_error() : "The saved file cannot be checked";
            else if ((unsigned long)size != length())
                msg = "The file written is not the length of the text";
            _dos_close(h);
        }
        if (msg)
            file_discard(tmp);
    }
    if (!msg) {
        r = file_replace(tmp, epath, aside);
        if (r >= 0) {
            changed = 0;
            orphan = 0;
            return r ? 2 : 1;
        }
        if (r == -2) {
            /* the reason has been shown with the name; this says where
             * that leaves the file and the text */
            orphan = 1;
            notify("Not saved. The file as it was is kept under this name:",
                   aside);
            return -2;
        }
        msg = file_why();
    }
    if (orphan)
        notify("Cannot save the file; the changes are still here", msg);
    else if (file_stale())
        notify("Cannot save the file; it is as it was, with a file left behind",
               msg);
    else
        notify("Cannot save the file; it is as it was", msg);
    return file_stale() ? -2 : 0;
}

/* Takes the block and reads the file into its end.  0, -1 if DOS
 * cannot read it (said here), -2 if it does not fit. */
static int load(int h, unsigned long size, int *nocache)
{
    unsigned paras, got, n;

    *nocache = 0;
    for (;;) {
        paras = dos_maxavail();
        if (paras > 0xFFF)
            paras = 0xFFF;
        if (((unsigned long)paras << 4) >= size + ROOM)
            break;
        /* the cache's block, once, if that may be enough */
        if (*nocache)
            return -2;
        cache_free();
        *nocache = 1;
    }
    bseg = dos_alloc(paras);
    if (!bseg)
        return -2;
    buf = (char __far *)MK_FP(bseg, 0);
    cap = paras << 4;
    gs = 0;
    ge = cap - (unsigned)size;
    for (n = ge; n < cap; n += got) {
        if (x_read(h, buf + n, cap - n > 0x4000 ? 0x4000 : cap - n, &got) || !got) {
            notify("Cannot read the file", dos_error());
            dos_free(bseg);
            return -1;
        }
    }
    return 0;
}

int edit_file(const char *path)
{
    unsigned long size;
    unsigned a, n, i;
    long sz;
    int h, k, r, nocache, wrote = 0, full = 1;

    if (x_open(path, 0, &h)) {
        notify("Cannot open the file", dos_error());
        return 0;
    }
    if ((sz = dos_size(h)) < 0) {
        notify("Cannot read the length of the file", dos_error());
        _dos_close(h);
        return 0;
    }
    size = (unsigned long)sz;
    /* text or binary, by its first bytes */
    n = 0;
    if (x_read(h, iobuf, size < SNIFF ? (unsigned)size : SNIFF, &n) ||
        dos_seek(h, 0L, 0) < 0) {
        notify("Cannot read the file", dos_error());
        _dos_close(h);
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (is_binary(((uchar __far *)iobuf)[i])) {
            _dos_close(h);
            return -1;
        }
    }
    if (_dos_getfileattr(path, &a) == 0 && (a & _A_RDONLY)) {
        _dos_close(h);
        notify("The file is read-only", "Change its attributes to edit it");
        return 0;
    }
    r = load(h, size, &nocache);
    _dos_close(h);
    if (r == -2)
        notify("This file is too large to edit as text here",
               "It opens in the hex editor, which overwrites bytes");
    if (r) {
        if (nocache)
            cache_alloc();
        return r == -2 ? -1 : 0;
    }

    epath = path;
    top = line = topline = left = want = 0;
    changed = 0;
    orphan = 0;
    scr_clear();
    for (;;) {
        if (scroll() || full)
            show_all();
        else
            show_line(line_start(), 1 + (int)(line - topline));
        full = 0;
        show_title();
        scr_cursor(1 + (int)(line - topline), (int)(column() - left));
        k = key_get();
        scr_cursor(-1, 0);
        switch (k) {
        case K_LEFT:
            go_left();
            break;
        case K_RIGHT:
            go_right();
            break;
        case K_UP:
            go_up();
            continue;
        case K_DOWN:
            go_down();
            continue;
        case K_PGUP:
            for (i = 1; i < ROWS; i++)
                go_up();
            continue;
        case K_PGDN:
            for (i = 1; i < ROWS; i++)
                go_down();
            continue;
        case K_HOME:
            to_line_start();
            break;
        case K_END:
            while (!at_eol())
                go_right();
            break;
        case K_CPGUP:
        case K_CHOME:
            while (go_left())
                ;
            break;
        case K_CPGDN:
        case K_CEND:
            while (go_right())
                ;
            break;
        case K_ENTER:
            /* both bytes or neither: with room for one, nothing
             * changes */
            if (room(2)) {
                insert('\r');
                insert('\n');
                line++;
            }
            full = 1;
            break;
        case K_BS:
            if (gs && buf[gs - 1] == '\n')
                full = 1;
            backspace();
            break;
        case K_DEL:
            if (at_eol())
                full = 1;
            del();
            break;
        case K_CTRL('Y'):
            del_line();
            full = 1;
            break;
        case K_F2:
            r = save();
            if (r == -2 || r > wrote)
                wrote = r < 0 ? 2 : r;
            full = 1;
            break;
        case K_ESC:
            full = 1;
            if (changed) {
                k = ask(orphan ? "No file has this name now. Save the text under it?"
                               : "Save the changes to the file?", epath,
                        " ~Y~es   ~N~o, discard them   ~ESC~ go on editing", "YN");
                if (!k)
                    break;
                if (k == 'Y') {
                    r = save();
                    if (r == -2 || r > wrote)
                        wrote = r < 0 ? 2 : r;
                    if (r <= 0)
                        break;
                }
            }
            dos_free(bseg);
            if (nocache)
                cache_alloc();
            dirty = D_ALL;
            return wrote;
        default:
            if (k == K_TAB || (k >= ' ' && k < 0x100))
                insert(k);
            break;
        }
        want = column();
    }
}
