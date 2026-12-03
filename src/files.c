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
 *
 * A directory is read whole, files and subdirectories, whatever the
 * filespec, when it is small enough for the cache to keep (cache.c),
 * and then narrowed to the files shown; one that is kept is not read
 * from the disk at all.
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
unsigned hcount;
unsigned long hbytes;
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
    /* last, with what the other two leave */
    cache_alloc();
    return 1;
}

void mem_release(void)
{
    cache_free();
    if (io_seg)
        dos_free(io_seg);
    if (list_seg)
        dos_free(list_seg);
    io_seg = list_seg = 0;
    fcount = ntagged = hcount = 0;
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

/* Whether the directory read last has subdirectories. */
static int subdirs;

/* Leaves, of a directory's every entry, the files the filespec shows. */
static void narrow(void)
{
    char name[13];
    unsigned i, n = 0;

    for (i = 0; i < fcount; i++) {
        if (flist[i].attr & _A_SUBDIR) {
            subdirs = 1;
            continue;
        }
        files_name(i, name);
        if (!wild_match(filespec, name)) {
            hcount++;
            hbytes += flist[i].size;
            continue;
        }
        if (n != i)
            flist[n] = flist[i];
        n++;
    }
    fcount = n;
}

/* Reads the directory from the disk: every entry while there are no
 * more than the cache keeps, and it is given them; else, as far as the
 * list goes, the files shown. */
static void read_dir(void)
{
    char path[PATHMAX + 16];
    struct find_t f;
    unsigned e, limit = cache_limit(curpath);
    int all, sub;

    if (limit > fmax)
        limit = fmax;
    all = limit != 0;
    path_join(path, curpath, "*.*");
    e = dos_findfirst(path, _A_SUBDIR | _A_HIDDEN | _A_SYSTEM | _A_RDONLY, &f);
    while (!e) {
        sub = (f.attrib & _A_SUBDIR) != 0;
        if ((f.attrib & _A_VOLID) || (sub && f.name[0] == '.')) {
            /* not a file: a label, which some systems return unasked,
             * or the directory itself or its parent */
        } else {
            if (all && fcount >= limit) {
                narrow();
                all = 0;
            }
            if (sub && !all) {
                subdirs = 1;
            } else if (all || wild_match(filespec, f.name)) {
                if (fcount >= fmax) {
                    ftrunc = 1;
                    break;
                }
                flist[fcount].tag = 0;
                set_entry(&flist[fcount++], &f);
            } else {
                hcount++;
                hbytes += (unsigned long)f.size;
            }
        }
        e = _dos_findnext(&f);
    }
    if (e && e != 18 && e != 2)
        ferr = 1;
    files_sort();
    if (all) {
        if (!ferr)
            cache_put(curpath, flist, fcount, sortmode);
        narrow();
    }
}

void files_load(void)
{
    struct fent __far *kept;
    unsigned n;
    int order;

    fcount = 0;
    fcur = ftop = 0;
    ftrunc = ferr = 0;
    files_valid = 1;
    subdirs = 0;
    hcount = 0;
    hbytes = 0;
    kept = cache_find(curpath, &n, &order);
    if (kept && n <= fmax) {
        _fmemcpy(flist, kept, n * sizeof(struct fent));
        fcount = n;
        narrow();
        if (order != sortmode)
            files_sort();
    } else {
        read_dir();
    }
    /* the directory's entries also say whether it has subdirectories */
    if (!ferr && !ftrunc && !(nodes[tcur].flags & NF_OPEN)) {
        if (subdirs)
            nodes[tcur].flags &= ~NF_LEAF;
        else
            nodes[tcur].flags |= NF_LEAF;
    }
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
        /* one the filespec does not show is taken for a new file: the
         * caller reads the directory again if it replaced one */
        if (!wild_match(filespec, f.name)) {
            hcount++;
            hbytes += (unsigned long)f.size;
            return;
        }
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
