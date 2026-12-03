/*
 * files.c - the files of the current directory, and the memory taken
 * from DOS.
 *
 * Only one directory's files are held at a time, in a block outside
 * DGROUP of at most MAXFILES entries (46 KB), fewer when DOS has less
 * to give; a directory with more files is shown as far as the list
 * goes and marked as cut short.  A second block is the buffer for
 * copying and viewing.  Both are given back to DOS while another
 * program runs (op_exec), so that it gets all the memory but the
 * program's own code and data.
 */

#include <dos.h>
#include <string.h>
#include "grtree.h"

struct fent __far *flist;
unsigned fmax, fcount, ntagged;
int fcur, ftop;
int ftrunc, ferr, files_valid;
int sortmode;
unsigned long fbytes, tagbytes;
char filespec[13] = "*.*";
void __far *iobuf;
unsigned iosize;

static unsigned list_seg, io_seg;

int mem_alloc(void)
{
    unsigned avail = dos_maxavail();
    unsigned io_paras, paras;

    /* a 16 KB buffer when there is 64 KB to share, else 4 KB */
    io_paras = avail >= 0x1000 ? 0x400 : 0x100;
    if (avail < io_paras + 0x80)
        return 0;
    paras = avail - io_paras - 0x40;
    if (paras > (MAXFILES * sizeof(struct fent) + 15) / 16)
        paras = (MAXFILES * sizeof(struct fent) + 15) / 16;
    fmax = (unsigned)(((unsigned long)paras << 4) / sizeof(struct fent));
    list_seg = dos_alloc(paras);
    io_seg = dos_alloc(io_paras);
    if (!list_seg || !io_seg) {
        mem_release();
        return 0;
    }
    flist = (struct fent __far *)MK_FP(list_seg, 0);
    iobuf = MK_FP(io_seg, 0);
    iosize = io_paras << 4;
    fcount = 0;
    files_valid = 0;
    return 1;
}

void mem_release(void)
{
    if (io_seg)
        dos_free(io_seg);
    if (list_seg)
        dos_free(list_seg);
    io_seg = list_seg = 0;
    fcount = ntagged = 0;
    files_valid = 0;
}

static void totals(void)
{
    unsigned i;

    fbytes = tagbytes = 0;
    ntagged = 0;
    for (i = 0; i < fcount; i++) {
        fbytes += flist[i].size;
        if (flist[i].tag) {
            tagbytes += flist[i].size;
            ntagged++;
        }
    }
}

static void set_entry(struct fent __far *p, struct find_t *f)
{
    _fmemcpy(p->name, f->name, 13);
    p->attr = (uchar)f->attrib;
    p->time = f->wr_time;
    p->date = f->wr_date;
    p->size = (unsigned long)f->size;
}

void files_load(void)
{
    char path[PATHMAX + 16];
    struct find_t f;
    unsigned e;
    int subdirs = 0;

    fcount = 0;
    fcur = ftop = 0;
    ftrunc = ferr = 0;
    files_valid = 1;
    path_join(path, curpath, "*.*");
    e = _dos_findfirst(path, _A_SUBDIR | _A_HIDDEN | _A_SYSTEM | _A_RDONLY, &f);
    while (!e) {
        if (f.attrib & _A_VOLID) {
            /* not a file; some systems return it unasked */
        } else if (f.attrib & _A_SUBDIR) {
            if (f.name[0] != '.')
                subdirs = 1;
        } else if (wild_match(filespec, f.name)) {
            if (fcount >= fmax) {
                ftrunc = 1;
                break;
            }
            flist[fcount].tag = 0;
            set_entry(&flist[fcount++], &f);
        }
        e = _dos_findnext(&f);
    }
    if (e && e != 18 && e != 2)
        ferr = 1;
    /* the search also says whether the directory has subdirectories */
    if (!ferr && !ftrunc && !(nodes[tcur].flags & NF_OPEN)) {
        if (subdirs)
            nodes[tcur].flags &= ~NF_LEAF;
        else
            nodes[tcur].flags |= NF_LEAF;
    }
    files_sort();
    totals();
}

static int far_cmp(const char __far *a, const char __far *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (int)(uchar)*a - (int)(uchar)*b;
}

static const char __far *ext_of(const char __far *name)
{
    while (*name && *name != '.')
        name++;
    return name;
}

/* The order of two entries in the current sort. */
static int compare(struct fent __far *a, struct fent __far *b)
{
    int r = 0;

    switch (sortmode) {
    case 1:
        r = far_cmp(ext_of(a->name), ext_of(b->name));
        break;
    case 2:     /* largest first */
        r = a->size < b->size ? 1 : a->size > b->size ? -1 : 0;
        break;
    case 3:     /* newest first */
        r = a->date < b->date ? 1 : a->date > b->date ? -1 :
            a->time < b->time ? 1 : a->time > b->time ? -1 : 0;
        break;
    }
    return r ? r : far_cmp(a->name, b->name);
}

/* Shell sort: no memory but one entry, and quick on a list that is
 * nearly in order already. */
void files_sort(void)
{
    struct fent t;
    unsigned gap, i, j;

    for (gap = 1; gap < fcount / 3; gap = gap * 3 + 1)
        ;
    for (; gap > 0; gap /= 3) {
        for (i = gap; i < fcount; i++) {
            t = flist[i];
            for (j = i; j >= gap && compare(&flist[j - gap], &t) > 0; j -= gap)
                flist[j] = flist[j - gap];
            flist[j] = t;
        }
    }
}

int files_find(const char *name)
{
    unsigned i;

    for (i = 0; i < fcount; i++)
        if (far_cmp(flist[i].name, name) == 0)
            return (int)i;
    return -1;
}

void files_name(unsigned i, char *buf)
{
    _fmemcpy(buf, flist[i].name, 13);
}

void files_remove(unsigned i)
{
    if ((int)i < fcur)
        fcur--;
    for (; i + 1 < fcount; i++)
        flist[i] = flist[i + 1];
    fcount--;
    totals();
    files_seek("");
}

void files_refresh(const char *name)
{
    char path[PATHMAX + 16];
    struct find_t f;
    int i = files_find(name);

    path_join(path, curpath, name);
    if (_dos_findfirst(path, _A_HIDDEN | _A_SYSTEM | _A_RDONLY, &f)) {
        if (i >= 0)
            files_remove(i);
        return;
    }
    if (i < 0) {
        if (!wild_match(filespec, f.name))
            return;
        if (fcount >= fmax) {
            ftrunc = 1;
            return;
        }
        i = fcount++;
        flist[i].tag = 0;
    }
    set_entry(&flist[i], &f);
    files_sort();
    totals();
}

void files_seek(const char *name)
{
    int i = *name ? files_find(name) : -1;

    if (i >= 0)
        fcur = i;
    if (fcur >= (int)fcount)
        fcur = fcount ? (int)fcount - 1 : 0;
}

void files_tag(unsigned i, int on)
{
    struct fent __far *p = &flist[i];

    on = on != 0;
    if (p->tag == on)
        return;
    p->tag = (uchar)on;
    if (on) {
        ntagged++;
        tagbytes += p->size;
    } else {
        ntagged--;
        tagbytes -= p->size;
    }
}
