/*
 * grtree - GR-Tree, a keyboard-driven file manager for 16-bit MS-DOS
 * (Open Watcom C with libc16), in the manner of XTreeGold.
 *
 * This file is the display's layout, the key commands and the start
 * and end of the program.
 *
 *   row 0        the current path, and the date and time
 *   rows 1-21    a frame: on the left the directory tree above a small
 *                file window, or the file window alone; on the right
 *                the disk, directory and tag figures
 *   rows 22-24   the commands, or a prompt
 */

#include <direct.h>
#include <dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "grtree.h"

#ifndef VERSION
#define VERSION "unknown"
#endif

/* The test build (dosx.c) says what it is, so it is not taken for a
 * release. */
#ifdef FAULTS
#define BUILD VERSION " with fault injection"
#else
#define BUILD VERSION
#endif

#define LW        57        /* width of the left panel, columns 1 to 57 */
#define RCOL      59        /* the right panel, 20 columns */
#define PW        20        /* its width */
#define TREE_ROWS 11        /* rows 2 to 12 */

int dirty;
int mode;
char curpath[PATHMAX];

static int home_drive;
static char home_dir[PATHMAX];
static int screen_on;
static unsigned long free_blocks;    /* of 512 bytes */
static char label[12];

static const char *const sort_names[] = { "name", "ext", "size", "date" };

/* ------------------------------------------------------------------
 * start and end
 */

void quit(int status)
{
    if (screen_on)
        scr_done();
    dos_setdrive(home_drive);
    chdir(home_dir);
    exit(status);
}

void die(const char *msg, const char *arg)
{
    if (screen_on)
        scr_done();
    screen_on = 0;
    fputs("grtree: ", stderr);
    fputs(msg, stderr);
    fputs(arg, stderr);
    fputs("\n", stderr);
    quit(2);
}

void cur_changed(void)
{
    tree_path(tcur, curpath);
    files_valid = 0;
    fcount = ntagged = 0;
    fcur = ftop = 0;
    dirty |= D_TREE | D_FILES | D_STATS;
}

void disk_stat(void)
{
    if (!dos_diskfree(drive, &free_blocks))
        free_blocks = 0;
    dirty |= D_STATS;
}

/* ------------------------------------------------------------------
 * drawing
 */

/* ------------------------------------------------------------------
 * The header's clock: DOS's date and time, at the right of row 0.
 *
 * It is drawn with the header, and from then on, while the header is
 * on the screen, looked at whenever the keyboard is waited for
 * (key_idle) and before each key is taken, so it also goes on while a
 * key is held down and under a prompt.  DOS is asked for the time,
 * three calls, only when clock_due (util.c) says so: a second's worth
 * of timer ticks after the clock last changed, then at most once a
 * tick, and twice a second if the time does not change, as when the
 * clock has stopped or been set back.  Looking otherwise costs one
 * read of the BIOS's tick count.  Only the characters that changed
 * are written.
 */

#define CLOCK_COL (79 - CLOCK_LEN)  /* one blank column after it */

static char clock_text[CLOCK_LEN + 1];
static int clock_on;                /* the header is on the screen */
static unsigned clock_tick;         /* key_ticks at the last change */
static unsigned clock_poll;         /* and when DOS was last asked */

static void clock_draw(int all)
{
    char now[CLOCK_LEN + 1];
    int i, changed = all;

    dos_clock(now);
    clock_poll = key_ticks();
    for (i = 0; i < CLOCK_LEN; i++) {
        if (all || now[i] != clock_text[i]) {
            scr_fill(0, CLOCK_COL + i, A_TITLE, (uchar)now[i], 1);
            changed |= now[i] != clock_text[i];
        }
    }
    if (changed) {
        memcpy(clock_text, now, sizeof now);
        clock_tick = clock_poll;
    }
}

static void clock_idle(void)
{
    if (clock_on && clock_due(key_ticks(), clock_tick, clock_poll))
        clock_draw(0);
}

void header_gone(void)
{
    clock_on = 0;
}

static int file_row0(void)
{
    return mode ? 2 : 14;
}

static int file_rows(void)
{
    return mode ? 19 : 7;
}

static void hline(int row, int left, int mid, int right)
{
    scr_fill(row, 0, A_BORDER, left, 1);
    scr_fill(row, 1, A_BORDER, 0xC4, LW);
    scr_fill(row, LW + 1, A_BORDER, mid, 1);
    scr_fill(row, RCOL, A_BORDER, 0xC4, 20);
    scr_fill(row, 79, A_BORDER, right, 1);
}

static void draw_frame(void)
{
    int row;

    hline(1, 0xDA, 0xC2, 0xBF);
    for (row = 2; row <= 20; row++) {
        scr_fill(row, 0, A_BORDER, 0xB3, 1);
        scr_fill(row, LW + 1, A_BORDER, 0xB3, 1);
        scr_fill(row, 79, A_BORDER, 0xB3, 1);
    }
    hline(21, 0xC0, 0xC1, 0xD9);
    if (!mode) {
        scr_fill(13, 0, A_BORDER, 0xC3, 1);
        scr_fill(13, 1, A_BORDER, 0xC4, LW);
        scr_fill(13, LW + 1, A_BORDER, 0xB4, 1);
    }
    /* the right-hand panel's three sections */
    for (row = 3; row <= 7; row += 4) {
        scr_fill(row, LW + 1, A_BORDER, 0xC3, 1);
        scr_fill(row, RCOL, A_BORDER, 0xC4, PW);
        scr_fill(row, 79, A_BORDER, 0xB4, 1);
    }
}

static void draw_tree_row(int i, int row)
{
    char line[120], root[4];
    uchar more[34];
    const char *name = nodes[i].name;
    int d = nodes[i].depth, n = 0, need, j, l;

    if (d == 0) {
        memcpy(root, curpath, 3);
        root[3] = 0;
        name = root;
    } else {
        /* more[l]: the branch at depth l goes on below this row, which
         * is so when the next node no deeper than l is at depth l */
        memset(more, 0, sizeof more);
        need = d;
        for (j = i + 1; j < nnodes && need > 0; j++) {
            if (nodes[j].depth <= need) {
                more[nodes[j].depth] = 1;
                need = nodes[j].depth - 1;
            }
        }
        for (l = 1; l < d; l++) {
            line[n++] = (char)(more[l] ? 0xB3 : ' ');
            line[n++] = ' ';
            line[n++] = ' ';
        }
        line[n++] = (char)(more[d] ? 0xC3 : 0xC0);
        line[n++] = (char)0xC4;
        line[n++] = (char)(nodes[i].flags & NF_LEAF ? 0xC4 :
                           nodes[i].flags & NF_OPEN ? '-' : '+');
        if (n > LW - 12)
            n = LW - 12;
    }
    line[n] = 0;
    scr_put(row, 1, A_NORMAL, line, LW);
    scr_put(row, 1 + n, i == tcur ? A_SEL : A_NORMAL, name, 0);
}

static void draw_tree(void)
{
    int r;

    if (tcur < ttop)
        ttop = tcur;
    if (tcur >= ttop + TREE_ROWS)
        ttop = tcur - TREE_ROWS + 1;
    for (r = 0; r < TREE_ROWS; r++) {
        if (ttop + r < nnodes)
            draw_tree_row(ttop + r, 2 + r);
        else
            scr_fill(2 + r, 1, A_NORMAL, ' ', LW);
    }
}

/* A file's line, in XTreeGold's columns:
 *   stem in 8, dot, extension in 3; the tag mark; the size, ending in
 *   column 21; the attributes; the date; the time
 *    XTLINK  .COM   29,704 .a..  2-12-93 10:19:04 am
 */
#define BARW 49            /* the columns of a file's row */

static void draw_file_row(unsigned i)
{
    char line[LW + 1], num[14], name[13];
    struct fent __far *p = &flist[i];
    int n, a;

    memset(line, ' ', LW);
    line[LW] = 0;
    files_name(i, name);
    memcpy(line + 1, fmt_name(name, p->attr, num), 12);
    /* the mark has a column of its own before the size's eight, so
     * the size is the same tagged and not */
    if (p->tag)
        line[13] = 0x04;
    fmt_fsize(p->size, num);
    n = strlen(num);
    memcpy(line + 22 - n, num, n);
    memcpy(line + 23, fmt_attr(p->attr, num), 4);
    memcpy(line + 28, fmt_date(p->date, num), 8);
    memcpy(line + 37, fmt_time(p->time, num), 11);
    if (mode && (int)i == fcur)
        a = p->tag ? A_TAGSEL : A_SEL;
    else
        a = p->tag ? A_TAG : A_NORMAL;
    /* the bar is as wide as the columns, as XTreeGold's */
    scr_put(file_row0() + (int)i - ftop, 1, a, line, BARW);
    scr_fill(file_row0() + (int)i - ftop, 1 + BARW, A_NORMAL, ' ', LW - BARW);
}

static void draw_files(void)
{
    int rows = file_rows(), row0 = file_row0(), r;
    const char *note = 0;

    if (fcur < ftop)
        ftop = fcur;
    if (fcur >= ftop + rows)
        ftop = fcur - rows + 1;
    if (!files_valid)
        note = "";
    else if (ferr)
        note = crit_error ? dos_error() : "This directory cannot be read";
    else if (!fcount)
        note = "No files";
    for (r = 0; r < rows; r++) {
        if (!note && ftop + r < (int)fcount)
            draw_file_row((unsigned)(ftop + r));
        else
            scr_fill(row0 + r, 1, A_NORMAL, ' ', LW);
    }
    if (note)
        scr_put(row0, 3, A_NORMAL, note, 0);
}

/* ------------------------------------------------------------------
 * The right-hand panel, in XTreeGold's three sections:
 *
 *   FILE  *.*                  the filespec
 *   ------------------
 *   DISK  C:LABEL              the drive and its label
 *    Available
 *     Bytes    1,234,567       free on the disk
 *   ------------------
 *   DIRECTORY Stats            of the directory at the cursor:
 *    Total                     all its files,
 *     Files          115
 *     Bytes    3,262,920
 *    Matching                  the ones the filespec shows,
 *     Files          115
 *     Bytes    3,262,920
 *    Tagged                    and the ones tagged
 *     Files            0
 *     Bytes            0
 *    Current File              or, in the tree, Current Directory
 *     XTG_ZIP3.XTP
 *     Bytes       15,349
 *
 * A figure ends one column before the border, as XTreeGold's do.  One
 * too wide for its eleven columns is shown as fmt_size shows it.  A +
 * after a count says the directory has more files than the list holds
 * (ftrunc), so that the figures are of the files read.
 */

/* A label, and a value ending in the panel's last column but one. */
static void panel(int row, const char *label, const char *value)
{
    int n = strlen(value);

    scr_put(row, RCOL, A_BORDER, label, PW);
    scr_put(row, RCOL + PW - 1 - n, A_NORMAL, value, 0);
}

static void panel_bytes(int row, unsigned long v)
{
    char buf[14];

    panel(row, "  Bytes", fmt_size(v, 11, buf));
}

static void panel_files(int row, unsigned n)
{
    char buf[14];

    fmt_num(n, buf);
    if (ftrunc)
        strcat(buf, "+");
    panel(row, "  Files", buf);
}

/* The last three rows: the file at the cursor, or in the tree the
 * directory.  Drawn alone when the cursor moves in the file window. */
static void draw_current(void)
{
    char name[13], buf[14];
    unsigned long size;

    scr_put(18, RCOL, A_BORDER, mode ? " Current File" : " Current Directory", PW);
    scr_fill(19, RCOL, A_NORMAL, ' ', PW);
    scr_fill(20, RCOL, A_NORMAL, ' ', PW);
    if (!files_valid || ferr)
        return;
    if (!mode) {
        if (tcur)
            strcpy(buf, nodes[tcur].name);
        else
            memcpy(buf, curpath, 4);
        size = fbytes + hbytes;
    } else if (fcount) {
        files_name(fcur, name);
        fmt_name(name, flist[fcur].attr, buf);
        size = flist[fcur].size;
    } else {
        return;
    }
    scr_put(19, RCOL + 2, A_NORMAL, buf, 0);
    panel_bytes(20, size);
}

static void draw_stats(void)
{
    char buf[CLOCK_COL];
    int row;

    /* the path has the columns up to the one before the clock */
    scr_put(0, 0, A_TITLE, " Path:", 7);
    scr_put(0, 7, A_TITLE, fmt_path(curpath, CLOCK_COL - 8, buf), CLOCK_COL - 7);
    scr_fill(0, 79, A_TITLE, ' ', 1);
    clock_draw(1);
    clock_on = 1;

    scr_put(2, RCOL, A_BORDER, "FILE", PW);
    scr_put(2, RCOL + 6, A_NORMAL, filespec, 0);
    buf[0] = (char)('A' + drive);
    buf[1] = ':';
    strcpy(buf + 2, label);
    scr_put(4, RCOL, A_BORDER, "DISK", PW);
    scr_put(4, RCOL + 6, A_NORMAL, buf, 0);
    scr_put(5, RCOL, A_BORDER, " Available", PW);
    /* in bytes up to 999,999,999, which fit the column */
    if (free_blocks < 1953125UL) {
        panel_bytes(6, free_blocks << 9);
    } else {
        strcat(fmt_num(free_blocks >> 1, buf), "K");
        panel(6, "  Bytes", buf);
    }
    scr_put(8, RCOL, A_NORMAL, "DIRECTORY Stats", PW);
    scr_put(9, RCOL, A_BORDER, " Total", PW);
    scr_put(12, RCOL, A_BORDER, " Matching", PW);
    scr_put(15, RCOL, A_BORDER, " Tagged", PW);
    for (row = 10; row <= 17; row++)
        if (row % 3 != 0)
            scr_put(row, RCOL, A_BORDER, row % 3 == 1 ? "  Files" : "  Bytes", PW);
    if (files_valid && !ferr) {
        panel_files(10, fcount + hcount);
        panel_bytes(11, fbytes + hbytes);
        panel_files(13, fcount);
        panel_bytes(14, fbytes);
        fmt_num(ntagged, buf);
        panel(16, "  Files", buf);
        panel_bytes(17, tagbytes);
    }
    draw_current();
}

/* ------------------------------------------------------------------
 * The command rows, as XTreeGold has them: the commands of the window,
 * and while Ctrl or Alt is held those that take that key instead.  The
 * rows change when the key goes down and change back when it comes up,
 * with no other key pressed (menu_idle).  With both held XTreeGold
 * shows its name and version, and so does GR-Tree.
 *
 * GR-Tree has Ctrl commands in the file window only, and no Alt
 * commands; the rows say so rather than show commands that would do
 * nothing.  S shows the sort order it has set.
 */

static unsigned menu_mods;          /* what the rows on the screen are for */

static void draw_menu(void)
{
    char line[100];
    const char *r22 = "", *r23 = "", *r24 = "";

    /* each row is chosen first and written once, whole: clearing a
     * row and then writing it shows on a slow adapter */
    menu_mods = key_mods();
    if (menu_mods == (MOD_CTRL | MOD_ALT)) {
        /* in the middle of the row */
        r23 = "                                  ~GR-Tree " VERSION "~";
    } else if (menu_mods == MOD_ALT) {
        r22 = mode ? " ALT FILE  no Alt commands" : " ALT DIR   no Alt commands";
    } else if (menu_mods == MOD_CTRL && !mode) {
        r22 = " CTRL DIR  no Ctrl commands in the tree";
    } else if (menu_mods == MOD_CTRL) {
        r22 = " CTRL FILE ~A~ttrib  ~C~opy  ~D~elete  ~M~ove  ~T~ag  ~U~ntag"
              "  ~W~ildcard untag";
        r23 = " COMMANDS  Attrib, Copy, Delete, Move: every tagged file"
              "   Tag, Untag: all";
    } else if (mode) {
        r22 = " FILE      ~A~ttrib  ~C~opy  ~D~elete  ~E~dit  ~F~ilespec"
              "  ~L~og drive  ~M~ove  ~R~ename";
        strcpy(line, " COMMANDS  ~S~ort:");
        strcat(line, sort_names[sortmode]);
        strcat(line, "  ~T~ag  ~U~ntag  ~V~iew  ~W~ildcard tag"
                     "  e~X~ecute  ~Q~uit");
        r23 = line;
        r24 = " ~ENTER~ tree   ~SPACE~ tag   ~F3~ view  ~F4~ edit"
              "  ~F5~ read again   ~F1~ help";
    } else {
        strcpy(line, " DIR       ~D~elete  ~F~ilespec  ~L~og drive  ~M~ake"
                     "  ~R~ename  ~S~ort:");
        strcat(line, sort_names[sortmode]);
        strcat(line, "  e~X~ecute  ~Q~uit");
        r22 = line;
        r23 = " COMMANDS  ~+~ open branch   ~-~ close branch"
              "   ~F5~ read again";
        r24 = " ~ENTER~ file window   ~\x18 \x19~ move   ~F1~ help";
    }
    scr_menu(22, r22);
    scr_menu(23, r23);
    scr_menu(24, r24);
}

/* Draws the command rows again when a modifier key has gone down or
 * come up.  Only while they are on the screen: not under a prompt,
 * which has their rows and marks them to be drawn afterwards, nor in
 * the viewers.  Looking costs one byte read. */
static void menu_idle(void)
{
    if (clock_on && !(dirty & D_MENU) && key_mods() != menu_mods)
        draw_menu();
}

static void on_idle(void)
{
    clock_idle();
    menu_idle();
}

static void redraw(void)
{
    if (dirty & D_FRAME)
        draw_frame();
    if ((dirty & D_TREE) && !mode)
        draw_tree();
    if (dirty & D_FILES)
        draw_files();
    if (dirty & D_STATS)
        draw_stats();
    if (dirty & D_MENU)
        draw_menu();
    dirty = 0;
}

static const char *const help_text[] = {
    "GR-Tree " VERSION " - keys",
    "Tree                                  File window",
    "  Up Down PgUp PgDn Home End  move      Up Down PgUp PgDn Home End  move",
    "  Right or +   open the branch          Space    tag or untag, go down",
    "  Left or -    close it, or go up       T  U     tag, untag",
    "  Enter Tab    the file window          Enter Tab Esc   back to the tree",
    "  M  make a directory                   C  copy       M  move",
    "  D  remove it (when empty)             D  delete     R  rename",
    "  R  rename it                          A  attributes (+R -A ...)",
    "  F5 read the branch again              V  view       E  edit       ",
    "                                        W  tag by wildcard",
    "Both",
    "  F  which files to show (*.TXT)        Ctrl with A C D M works on every",
    "  S  sort by name, extension,           tagged file; Ctrl+T tags all,",
    "     size or date                       Ctrl+U untags all, Ctrl+W untags",
    "  L  log another drive                  by wildcard",
    "  X  run a program or DOS command",
    "  Q  quit                             Tags last until the directory",
    "                                      is left or read again.",
    "V shows and E edits text as text, other files in hex. F2 saves.",
    "F3 and F4 view and edit with the programs named by the environment",
    "variables GRTREE_VIEW and GRTREE_EDIT, or as V and E do if not set."
};

/* The keys, and what DOS had to give for the file list, the buffer
 * and the cache: with little memory free the list is shorter, the
 * buffer 4 KB and the cache smaller, or not there. */
static void help(void)
{
    char line[78], num[14];
    unsigned i, dirs, used, size;

    header_gone();
    scr_clear();
    for (i = 0; i < sizeof help_text / sizeof help_text[0]; i++)
        scr_put((int)i, 2, i ? A_NORMAL : A_BORDER, help_text[i], 0);
    strcpy(line, "Memory: the file window holds ");
    strcat(line, fmt_num(fmax, num));
    strcat(line, " files; the copy buffer is ");
    strcat(line, fmt_num(iosize >> 10, num));
    strcat(line, " KB.");
    scr_put(22, 2, A_NORMAL, line, 0);
    cache_stat(&dirs, &used, &size);
    if (size) {
        strcpy(line, "Cache: ");
        strcat(line, fmt_num(dirs, num));
        strcat(line, dirs == 1 ? " directory in " : " directories in ");
        strcat(line, fmt_num(used, num));
        strcat(line, " of ");
        strcat(line, fmt_num(size, num));
        strcat(line, " bytes.");
    } else {
        strcpy(line, cache_kb ? "Cache: none, as there is no memory to spare."
                              : "Cache: off.");
    }
    scr_put(23, 2, A_NORMAL, line, 0);
    scr_put(24, 2, A_LABEL, "Press any key", 0);
    key_get();
    dirty = D_ALL;
}

/* ------------------------------------------------------------------
 * commands
 */

static void need_files(void)
{
    if (!files_valid) {
        files_load();
        dirty |= D_FILES | D_STATS | D_TREE;
    }
}

static void tree_move(int to)
{
    if (to < 0)
        to = 0;
    if (to >= nnodes)
        to = nnodes - 1;
    if (to != tcur) {
        tcur = to;
        cur_changed();
    }
}

static void file_move(int to)
{
    int old = fcur, rows = file_rows();

    if (to >= (int)fcount)
        to = (int)fcount - 1;
    if (to < 0)
        to = 0;
    if (to == fcur || !fcount)
        return;
    fcur = to;
    if (fcur < ftop || fcur >= ftop + rows) {
        dirty |= D_FILES;
    } else {
        draw_file_row((unsigned)old);
        draw_file_row((unsigned)fcur);
    }
    draw_current();
}

static void expand(void)
{
    int rc = tree_expand(tcur);

    if (rc == -1)
        notify("This directory cannot be read", dos_error());
    else if (rc == -2)
        notify("The tree is full", "Close another branch first");
    dirty |= D_TREE;
}

static void log_drive(void)
{
    char path[PATHMAX], spec[3];
    int k;

    prompt_clear();
    scr_put(22, 1, A_PROMPT, "Log which drive? Press its letter", 0);
    k = ch_up(key_get());
    if (k < 'A' || k > 'Z')
        return;
    spec[0] = (char)k;
    spec[1] = ':';
    spec[2] = 0;
    if (tree_log(k - 'A') < 0) {
        path[0] = (char)k;
        strcpy(path + 1, ": cannot be used");
        notify(path, crit_error ? dos_error() : "There is no such drive");
        return;
    }
    if (_fullpath(path, spec, PATHMAX))
        tree_goto(strupr(path));
    dos_label(drive, label);
    cur_changed();
    disk_stat();
    mode = 0;
    dirty = D_ALL;
}

static void set_filespec(void)
{
    char spec[INPUTMAX + 1];

    strcpy(spec, filespec);
    if (!input("Show the files named (wildcards * and ?):", spec, 12))
        return;
    if (!spec[0])
        strcpy(spec, "*.*");
    strcpy(filespec, strupr(spec));
    cur_changed();
    need_files();
}

static void next_sort(void)
{
    char keep[13];

    sortmode = (sortmode + 1) % 4;
    dirty |= D_STATS | D_FILES | D_MENU;
    if (!files_valid || !fcount)
        return;
    files_name(fcur, keep);
    files_sort();
    files_seek(keep);
}

static void tag_at_cursor(int how)      /* 0 untag, 1 tag, 2 the other */
{
    if (!fcount)
        return;
    files_tag(fcur, how == 2 ? !flist[fcur].tag : how);
    draw_file_row((unsigned)fcur);
    dirty |= D_STATS;
    file_move(fcur + 1);
}

static void tag_matching(const char *spec, int on)
{
    char name[13];
    unsigned i;

    for (i = 0; i < fcount; i++) {
        files_name(i, name);
        if (wild_match(spec, name))
            files_tag(i, on);
    }
    dirty |= D_FILES | D_STATS;
}

static void tag_wild(int on)
{
    char spec[INPUTMAX + 1];

    strcpy(spec, "*.*");
    if (input(on ? "Tag the files named (wildcards * and ?):"
                 : "Untag the files named (wildcards * and ?):", spec, 12) &&
        spec[0])
        tag_matching(spec, on);
}

static void view(int edit)
{
    char path[PATHMAX + 16], name[13];
    int r, text;

    if (!fcount)
        return;
    files_name(fcur, name);
    path_join(path, curpath, name);
    header_gone();
    /* E: a text file in the text editor, any other in the hex editor */
    r = edit ? edit_file(path) : 0;
    text = r > 0;
    if (!edit || r < 0)
        r = view_file(path, edit);
    /* a save changes the file's time, and its size if it is text */
    if (r) {
        /* and with its size the room on the disk, as does a file a
         * save left behind; the hex editor changes neither, and DOS
         * is not asked after it or after a file that was not written */
        if (text)
            disk_stat();
        cache_drop(curpath, 0);
        if (r == 2) {
            cur_changed();
            files_load();
        } else {
            files_refresh(name);
        }
        files_seek(name);
        dirty = D_ALL;
    }
}

/* Commands of both the tree and the file window.  1 if k was one. */
static int common_key(int k)
{
    switch (k) {
    case 'F':
        set_filespec();
        break;
    case 'L':
        log_drive();
        break;
    case 'S':
        next_sort();
        break;
    case 'X':
        op_exec();
        break;
    case 'Q':
        if (ask("Quit GR-Tree?", "", " ~Y~es   ~N~o", "YN") == 'Y')
            quit(0);
        break;
    case K_F1:
        help();
        break;
    default:
        return 0;
    }
    return 1;
}

static void tree_key(int k)
{
    if (common_key(k))
        return;
    switch (k) {
    case K_UP:
        tree_move(tcur - 1);
        break;
    case K_DOWN:
        tree_move(tcur + 1);
        break;
    case K_PGUP:
        tree_move(tcur - TREE_ROWS + 1);
        break;
    case K_PGDN:
        tree_move(tcur + TREE_ROWS - 1);
        break;
    case K_HOME:
        tree_move(0);
        break;
    case K_END:
        tree_move(nnodes - 1);
        break;
    case K_RIGHT:
        if (nodes[tcur].flags & NF_OPEN) {
            tree_move(tcur + 1);
            break;
        }
        /* fall through */
    case '+':
        expand();
        break;
    case K_LEFT:
        if (!(nodes[tcur].flags & NF_OPEN)) {
            tree_move(tree_parent(tcur));
            break;
        }
        /* fall through */
    case '-':
        tree_collapse(tcur);
        dirty |= D_TREE;
        break;
    case K_F5:
        cache_drop(curpath, 1);
        tree_reread(tcur);
        dos_label(drive, label);
        cur_changed();
        disk_stat();
        break;
    case K_ENTER:
    case K_TAB:
        need_files();
        mode = 1;
        dirty = D_ALL;
        break;
    case 'M':
        op_mkdir();
        break;
    case 'D':
        op_rmdir();
        break;
    case 'R':
        op_rendir();
        break;
    }
}

static void file_key(int k)
{
    int page = file_rows() - 1;

    if (common_key(k))
        return;
    switch (k) {
    case K_UP:
        file_move(fcur - 1);
        break;
    case K_DOWN:
        file_move(fcur + 1);
        break;
    case K_PGUP:
        file_move(fcur - page);
        break;
    case K_PGDN:
        file_move(fcur + page);
        break;
    case K_HOME:
        file_move(0);
        break;
    case K_END:
        file_move((int)fcount - 1);
        break;
    case K_ENTER:
    case K_TAB:
    case K_ESC:
        mode = 0;
        dirty = D_ALL;
        break;
    case ' ':
        tag_at_cursor(2);
        break;
    case 'T':
        tag_at_cursor(1);
        break;
    case 'U':
        tag_at_cursor(0);
        break;
    case K_CTRL('T'):
        tag_matching("*.*", 1);
        break;
    case K_CTRL('U'):
        tag_matching("*.*", 0);
        break;
    case 'W':
        tag_wild(1);
        break;
    case K_CTRL('W'):
        tag_wild(0);
        break;
    case 'C':
        op_copy(0, 0);
        break;
    case K_CTRL('C'):
        op_copy(1, 0);
        break;
    case 'M':
        op_copy(0, 1);
        break;
    case K_CTRL_M:
        op_copy(1, 1);
        break;
    case 'D':
        op_delete(0);
        break;
    case K_CTRL('D'):
        op_delete(1);
        break;
    case 'R':
        op_rename();
        break;
    case 'A':
        op_attrib(0);
        break;
    case K_CTRL('A'):
        op_attrib(1);
        break;
    case 'V':
        view(0);
        break;
    case 'E':
        view(1);
        break;
    case K_F3:
        if (!op_tool("GRTREE_VIEW"))
            view(0);
        break;
    case K_F4:
        if (!op_tool("GRTREE_EDIT"))
            view(1);
        break;
    case K_F5:
        cache_drop(curpath, 0);
        cur_changed();
        need_files();
        break;
    }
}

/* ------------------------------------------------------------------
 * main
 */

static void usage(FILE *fp)
{
    fputs(
        "Usage: grtree [OPTION]... [DIRECTORY]\n"
        "GR-Tree: browse a drive's directories and files, and copy, move,\n"
        "rename, delete, view, edit and run them, from the keyboard.\n"
        "Starts in DIRECTORY, or in the current directory. F1 lists the keys.\n"
        "\n"
        "  -m, --mono       monochrome display on a colour adapter\n"
        "      --cache=KB   memory for the directories read, to show them\n"
        "                   again without the disk: 0 (none) to 63; 16 if\n"
        "                   not given, or what GRTREE_CACHE is set to\n"
        "      --keys=FILE  read the keystrokes from FILE, then quit\n"
        "  -h, --help       display this help and exit\n"
        "      --version    output version information and exit\n", fp);
}

static int bad_arg(const char *what, const char *arg)
{
    fputs("grtree: ", stderr);
    fputs(what, stderr);
    fputs(" '", stderr);
    fputs(arg, stderr);
    fputs("'\nTry 'grtree --help' for more information.\n", stderr);
    return 1;
}

int main(int argc, char **argv)
{
    char start[PATHMAX];
    const char *dir = 0, *keys = 0, *cache;
    int mono = 0, sized = 0, i, k;

    for (i = 1; i < argc; i++) {
        const char *a = argv[i];

        if (strcmp(a, "--help") == 0 || strcmp(a, "-h") == 0 ||
            strcmp(a, "-?") == 0 || strcmp(a, "/?") == 0) {
            usage(stdout);
            return 0;
        } else if (strcmp(a, "--version") == 0) {
            fputs("grtree (dos-grtree16) " BUILD "\n", stdout);
            return 0;
        } else if (strcmp(a, "--mono") == 0 || strcmp(a, "-m") == 0) {
            mono = 1;
        } else if (strncmp(a, "--keys=", 7) == 0 && a[7]) {
            keys = a + 7;
        } else if (strncmp(a, "--cache=", 8) == 0) {
            if (!parse_num(a + 8, CACHE_MAX, &cache_kb))
                return bad_arg("bad cache size", a + 8);
            sized = 1;
        } else if (a[0] == '-') {
            return bad_arg("unrecognized option", a);
        } else if (dir) {
            return bad_arg("extra operand", a);
        } else {
            dir = a;
        }
    }

    /* the variable is looked at only when no option gives the size */
    cache = sized ? (const char *)0 : getenv("GRTREE_CACHE");
    if (cache && !parse_num(cache, CACHE_MAX, &cache_kb))
        return bad_arg("bad cache size in GRTREE_CACHE:", cache);

    dos_init();
    home_drive = dos_getdrive();
    if (!getcwd(home_dir, PATHMAX))
        strcpy(home_dir, "\\");
    if (!_fullpath(start, dir ? dir : home_dir, PATHMAX) ||
        !is_dir(strupr(start)))
        return bad_arg("not a directory:", dir ? dir : home_dir);
    if (keys && key_script(keys) < 0)
        return bad_arg("cannot open", keys);
#ifdef FAULTS
    {
        const char *f = getenv("GRTREE_FAULT");
        unsigned before = dos_maxavail();

        if (f && fault_arm(f) < 0)
            return bad_arg("unknown fault", f);
        if (!mem_alloc()) {
            /* a block taken before the failure must have been freed */
            fputs(dos_maxavail() == before ? "memory released\n"
                                           : "memory NOT released\n", stdout);
            fputs("grtree: not enough memory\n", stderr);
            return 1;
        }
        mem_release();
    }
#endif
    if (!mem_alloc()) {
        fputs("grtree: not enough memory\n", stderr);
        return 1;
    }

    scr_init(mono);
    screen_on = 1;
    key_idle = on_idle;
    tree_log(start[0] - 'A');
    tree_goto(start);
    dos_label(drive, label);
    cur_changed();
    disk_stat();
    dirty = D_ALL;
    for (;;) {
        /* the files are read once the cursor rests, so that moving
         * through the tree does not wait for every directory */
        if (!files_valid && !key_pending())
            need_files();
        redraw();
        /* also when keys come faster than they are waited for */
        on_idle();
        k = key_get();
        if (k < 0x100)
            k = ch_up(k);
        if (mode)
            file_key(k);
        else
            tree_key(k);
    }
}
