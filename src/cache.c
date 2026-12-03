/*
 * cache.c - the listings of the directories shown last.
 *
 * Going up the tree and back down would read each directory from the
 * disk again.  The cache keeps what was read: every entry of a
 * directory, files and subdirectories, whatever the filespec, so that
 * showing it again, with any filespec or sort order, and opening its
 * branch in the tree need no disk.  Nothing is read ahead: a listing
 * gets here when its directory is first shown.
 *
 * Memory: one block from DOS, cache_kb KB with the block's own header
 * (16 KB unless --cache or GRTREE_CACHE says otherwise; 0 for no
 * cache), or less if DOS has less to spare after the file list and the
 * buffer.  It goes back to DOS while another program runs, with the
 * listings: a program may change any directory.  The listings lie in
 * the block one after another, each a struct chead, the directory's
 * name and its entries, 23 bytes each (struct fent).  When a new one
 * does not fit, the listing used longest ago goes, and the ones after
 * it move down, until it does.  A directory whose listing alone is
 * larger than the block is not kept, and is read from the disk each
 * time, as every directory is when there is no block.
 *
 * A listing is found by DOS's own name for its directory (INT 21h
 * 60h), so a directory reached by two names (SUBST, ASSIGN) has one
 * listing, which a change made through either name removes.  DOS 2 has
 * no such names; there any change empties the cache.
 *
 * Only directories on fixed disks are kept.  DOS does not say when
 * the disk in a drive has been changed without reading it, so a
 * listing of a removable disk could be another disk's; nor when
 * another machine changes a network drive.  (A drive JOINed into a
 * directory of a fixed disk is taken for part of that disk.)
 *
 * The commands that change a directory say so with cache_drop
 * (ops.c, main.c), since a listing here is not looked at again while
 * it is kept.
 */

#include <dos.h>
#include <string.h>
#include "grtree.h"

#pragma pack(__push, 1)
struct chead {
    unsigned size;          /* of the listing, with this, in bytes */
    unsigned count;         /* entries */
    unsigned long used;     /* the clock when it was last used */
    uchar order;            /* the sort order the entries are in */
    uchar len;              /* of the name, which follows */
};
#pragma pack(__pop)

/* What the block leaves DOS, in paragraphs, as the file list does. */
#define SPARE 0x40
#define NONE  0xFFFFu

unsigned cache_kb = 16;

static unsigned cseg;       /* the block, 0 if there is none */
static unsigned csize;      /* its size in bytes */
static unsigned cused;      /* the bytes the listings take */
static unsigned long tick;
static char key[128];       /* DOS's name for the directory asked about */
static unsigned klen;

void cache_alloc(void)
{
    unsigned want = cache_kb * 64, avail;

    cseg = 0;
    csize = cused = 0;
    if (!want)
        return;
    avail = dos_maxavail();
    if (avail < SPARE + 0x40)
        return;
    /* DOS's header of the block is a paragraph of the budget */
    want--;
    if (want > avail - SPARE)
        want = avail - SPARE;
    cseg = dos_alloc(want);
    if (cseg)
        csize = want << 4;
}

void cache_free(void)
{
    if (cseg)
        dos_free(cseg);
    cseg = 0;
    csize = cused = 0;
}

void cache_stat(unsigned *dirs, unsigned *used, unsigned *size)
{
    unsigned o;

    *dirs = 0;
    for (o = 0; o < cused; o += ((struct chead __far *)MK_FP(cseg, o))->size)
        ++*dirs;
    *used = cused;
    *size = csize;
}

static struct chead __far *at(unsigned off)
{
    return (struct chead __far *)MK_FP(cseg, off);
}

/* Whether the listing's name begins with the key. */
static int begins(struct chead __far *h)
{
    const char __far *p = (const char __far *)(h + 1);
    unsigned i;

    if (h->len < klen)
        return 0;
    for (i = 0; i < klen; i++)
        if (p[i] != key[i])
            return 0;
    return 1;
}

/* The listing of the directory the key names, or NONE. */
static unsigned find(void)
{
    unsigned o;

    for (o = 0; o < cused; o += at(o)->size)
        if (at(o)->len == klen && begins(at(o)))
            return o;
    return NONE;
}

static void discard(unsigned off)
{
    unsigned size = at(off)->size;

    /* down onto itself: _fmemcpy copies from the lowest address up
     * (libc16's docs/spec/string.md, "Copies and fills") */
    _fmemcpy(at(off), at(off + size), cused - off - size);
    cused -= size;
}

/* Sets the key for the directory, and says whether its listing may be
 * kept. */
static int keeps(const char *dir)
{
    int d = ch_up(dir[0]) - 'A';

    if (!csize || dos_canon(dir, key) < 0 || key[1] != ':')
        return 0;
    klen = strlen(key);
    if (!dos_fixed(d))
        return 0;
    return key[0] - 'A' == d || dos_fixed(key[0] - 'A');
}

unsigned cache_limit(const char *dir)
{
    if (!keeps(dir))
        return 0;
    return (csize - sizeof(struct chead) - klen) / sizeof(struct fent);
}

struct fent __far *cache_find(const char *dir, unsigned *count, int *order)
{
    struct chead __far *h;
    unsigned o;

    if (!keeps(dir) || (o = find()) == NONE)
        return 0;
    h = at(o);
    h->used = ++tick;
    *count = h->count;
    *order = h->order;
    return (struct fent __far *)((char __far *)(h + 1) + klen);
}

void cache_put(const char *dir, const struct fent __far *list, unsigned count,
               int order)
{
    struct chead __far *h;
    unsigned long need;
    unsigned o, old;

    if (!keeps(dir))
        return;
    if ((o = find()) != NONE)
        discard(o);
    need = sizeof(struct chead) + klen + (unsigned long)count * sizeof(struct fent);
    if (need > csize)
        return;
    while (csize - cused < need) {
        old = 0;
        for (o = 0; o < cused; o += at(o)->size)
            if (at(o)->used < at(old)->used)
                old = o;
        discard(old);
    }
    h = at(cused);
    h->size = (unsigned)need;
    h->count = count;
    h->used = ++tick;
    h->order = (uchar)order;
    h->len = (uchar)klen;
    _fmemcpy(h + 1, key, klen);
    _fmemcpy((char __far *)(h + 1) + klen, list, count * sizeof(struct fent));
    cused += (unsigned)need;
}

void cache_drop(const char *dir, int below)
{
    struct chead __far *h;
    unsigned o;

    if (!cused)
        return;
    /* without DOS's name for it, it may be any directory here */
    if (dos_canon(dir, key) != 1) {
        cused = 0;
        return;
    }
    klen = strlen(key);
    for (o = 0; o < cused; ) {
        h = at(o);
        if (begins(h) && (h->len == klen || (below &&
                (key[klen - 1] == '\\' ||
                 ((const char __far *)(h + 1))[klen] == '\\'))))
            discard(o);
        else
            o += h->size;
    }
}
