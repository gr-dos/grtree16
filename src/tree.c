/*
 * tree.c - the directory tree of the logged drive.
 *
 * The tree is read lazily: logging a drive reads its root only, and a
 * directory's subdirectories are read when the user opens it.  At most
 * MAXNODES directories are held (7.5 KB); opening one more branch than
 * fits is refused until another is closed.  Nodes are kept in display
 * order with their depth, so a branch is a run of deeper nodes after
 * its directory, and opening or closing one is a memmove.
 */

#include <dos.h>
#include <string.h>
#include "grtree.h"

struct node nodes[MAXNODES];
int nnodes;
int tcur, ttop;
int drive;

int tree_parent(int i)
{
    int d = nodes[i].depth;

    while (i > 0 && nodes[i].depth >= d)
        i--;
    return i;
}

void tree_path(int i, char *buf)
{
    int idx[34], n = 0;

    buf[0] = (char)('A' + drive);
    buf[1] = ':';
    buf[2] = '\\';
    buf[3] = 0;
    while (nodes[i].depth > 0) {
        idx[n++] = i;
        i = tree_parent(i);
    }
    while (n--)
        path_join(buf, buf, nodes[idx[n]].name);
}

int tree_child(int i, const char *name)
{
    int d = nodes[i].depth, j;

    for (j = i + 1; j < nnodes && nodes[j].depth > d; j++)
        if (nodes[j].depth == d + 1 && stricmp(nodes[j].name, name) == 0)
            return j;
    return -1;
}

void tree_collapse(int i)
{
    int j = i + 1, n;

    while (j < nnodes && nodes[j].depth > nodes[i].depth)
        j++;
    n = j - i - 1;
    memmove(&nodes[i + 1], &nodes[j], (nnodes - j) * sizeof(struct node));
    nnodes -= n;
    nodes[i].flags &= ~NF_OPEN;
    if (tcur > i)
        tcur = tcur < j ? i : tcur - n;
}

/* Puts a subdirectory of i in its place among the n the tree has.  0,
 * or -2 if the tree is full. */
static int add(int i, int n, const char *name)
{
    int j;

    if (nnodes >= MAXNODES)
        return -2;
    for (j = i + 1; j <= i + n; j++)
        if (strcmp(nodes[j].name, name) > 0)
            break;
    memmove(&nodes[j + 1], &nodes[j], (nnodes - j) * sizeof(struct node));
    strcpy(nodes[j].name, name);
    nodes[j].depth = (uchar)(nodes[i].depth + 1);
    nodes[j].flags = 0;
    nnodes++;
    return 0;
}

int tree_expand(int i)
{
    char path[PATHMAX + 16];
    struct find_t f;
    struct fent __far *kept;
    unsigned e = 18, k, count;
    int len, order, n = 0, rc = 0;

    if (nodes[i].flags & NF_OPEN)
        return 0;
    tree_path(i, path);
    /* the directory's listing, if it is kept, has its subdirectories */
    kept = cache_find(path, &count, &order);
    path_join(path, path, "");
    len = strlen(path);
    /* DOS takes no directory path longer than 66 characters with its
     * drive, so a deeper one is left out */
    if (kept) {
        for (k = 0; k < count && rc == 0; k++) {
            if (!(kept[k].attr & _A_SUBDIR))
                continue;
            _fmemcpy(f.name, kept[k].name, 13);
            if (len + strlen(f.name) <= 66 && (rc = add(i, n, f.name)) == 0)
                n++;
        }
    } else {
        strcpy(path + len, "*.*");
        e = dos_findfirst(path, _A_SUBDIR | _A_HIDDEN | _A_SYSTEM | _A_RDONLY, &f);
        while (!e) {
            if ((f.attrib & (_A_SUBDIR | _A_VOLID)) == _A_SUBDIR &&
                f.name[0] != '.' && len + strlen(f.name) <= 66) {
                if ((rc = add(i, n, f.name)) != 0)
                    break;
                n++;
            }
            e = _dos_findnext(&f);
        }
    }
    /* 18 is the end of the directory; 2 an empty root */
    if (rc == 0 && e != 18 && e != 2)
        rc = -1;
    if (tcur > i)
        tcur += n;
    nodes[i].flags &= ~(NF_OPEN | NF_LEAF);
    if (n)
        nodes[i].flags |= NF_OPEN;
    else if (rc == 0)
        nodes[i].flags |= NF_LEAF;
    return rc;
}

void tree_reread(int i)
{
    tree_collapse(i);
    tree_expand(i);
}

/* Takes a directory with no subdirectories in the tree out of it. */
void tree_remove(int i)
{
    int p = tree_parent(i);

    memmove(&nodes[i], &nodes[i + 1], (nnodes - i - 1) * sizeof(struct node));
    nnodes--;
    if (p + 1 >= nnodes || nodes[p + 1].depth <= nodes[p].depth)
        nodes[p].flags = NF_LEAF;
    tcur = p;
}

int tree_log(int d)
{
    unsigned long kb;

    if (!dos_diskfree(d, &kb))
        return -1;
    drive = d;
    nnodes = 1;
    nodes[0].name[0] = 0;
    nodes[0].depth = 0;
    nodes[0].flags = 0;
    tcur = ttop = 0;
    tree_expand(0);
    return 0;
}

void tree_goto(const char *path)
{
    char name[13];
    int i = 0, j, n;

    path += 3;
    while (*path) {
        for (n = 0; *path && *path != '\\'; path++)
            if (n < 12)
                name[n++] = *path;
        name[n] = 0;
        if (*path)
            path++;
        tree_expand(i);
        j = tree_child(i, name);
        if (j < 0)
            break;
        i = j;
    }
    tcur = i;
}
