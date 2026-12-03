/*
 * ops.c - the commands that change the disk: copy, move, delete,
 * rename, attributes, directories, and running programs.
 *
 * Nothing is destroyed without a question: deleting asks first, and
 * again for a read-only file; copying or moving onto an existing file
 * asks whether to replace it, never replaces a read-only one, and keeps
 * the existing file until its replacement is complete ("copy and move"
 * below).  A DOS error ends the one file's operation with a message,
 * and a tagged run asks whether to go on with the rest.
 */

#include <dos.h>
#include <direct.h>
#include <errno.h>
#include <io.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "grtree.h"

/* Why an operation failed when it was not DOS that refused it. */
static const char *why;

static const char yes_no[] = " ~Y~es   ~N~o";

static void concat(char *out, const char *a, const char *b, const char *c)
{
    strcpy(out, a);
    strcat(out, b);
    strcat(out, c);
}

static void progress(const char *verb, const char *name)
{
    prompt_clear();
    scr_put(22, 1, A_PROMPT, verb, 0);
    scr_put(22, 2 + strlen(verb), A_NORMAL, name, 0);
    scr_put(24, 1, A_NORMAL, "ESC stops after this file", 0);
}

/* Says what failed.  For one of several files, asks whether to go on
 * with the rest and returns 1 if so. */
static int failed(const char *verb, const char *name, int batch)
{
    char l1[PATHMAX + 40];
    const char *l2 = why ? why : dos_error();

    concat(l1, "Cannot ", verb, " ");
    strcat(l1, name);
    if (!batch) {
        notify(l1, l2);
        return 0;
    }
    return ask(l1, l2, " Go on with the other files?   ~Y~es   ~N~o", "YN") == 'Y';
}

/* Whether the full path is of a file in the current directory. */
static int in_curdir(const char *path)
{
    unsigned n = (unsigned)(strrchr(path, '\\') - path);

    if (n == 2)
        n = 3;
    return n == strlen(curpath) && strnicmp(path, curpath, n) == 0;
}

/* The full path of what the user typed, taken from the current
 * directory of the tree, not DOS's. */
static int resolve(const char *in, char *out)
{
    char tmp[PATHMAX + INPUTMAX + 4];

    if (strpbrk(in, "*?"))
        return 0;
    if (in[1] == ':') {
        strcpy(tmp, in);
    } else if (in[0] == '\\' || in[0] == '/') {
        tmp[0] = curpath[0];
        tmp[1] = ':';
        strcpy(tmp + 2, in);
    } else {
        path_join(tmp, curpath, in);
    }
    if (!_fullpath(out, tmp, PATHMAX))
        return 0;
    strupr(out);
    return 1;
}

/* ------------------------------------------------------------------
 * copy and move
 *
 * A file that is already at the destination is not touched until the
 * one to replace it is whole.  A copy is written to a temporary file
 * in the destination directory (~GRTnnn.$$$), with the source's time
 * and attributes, and its length is checked once it is closed.  The
 * temporary file is created as a new file (x_creatnew), so a file
 * already there under such a name, kept after an earlier failure, is
 * never written over.  Only then is the existing file renamed aside, to another ~GRTnnn.$$$, and
 * the new one renamed into place; a move deletes its source after
 * that, and the file set aside goes last.  If a step fails, the ones
 * before it are undone: the new file is removed and the old one
 * renamed back.  A file that cannot be removed or renamed back stays
 * on the disk under its ~GRTnnn.$$$ name, and the user is told which.
 * (GR-DOS's MOVE.EXE sets a replaced file aside in the same way.)
 */

/* A removal or a rename back failed, so the directory holds a file
 * the list does not show. */
static int stale;
/* The last file copied or moved took the place of one that was there. */
static int replaced;

/* The reason for a failure, taken before the steps that undo it make
 * DOS calls of their own. */
static void reason(const char *stage)
{
    if (!why)
        why = crit_error || !stage ? dos_error() : stage;
}

/* The nth name ~GRTnnn.$$$ in the directory of the path. */
static void scratch_at(const char *path, char *out, unsigned n)
{
    char *name;

    strcpy(out, path);
    name = strrchr(out, '\\') + 1;
    strcpy(name, "~GRT000.$$$");
    name[4] = (char)('0' + n / 100);
    name[5] = (char)('0' + n / 10 % 10);
    name[6] = (char)('0' + n % 10);
}

/* Creates a new file ~GRTnnn.$$$ in the directory of the path.  A
 * name is passed over only when DOS says a file has it; a file that
 * is there, perhaps one kept after an earlier failure, is never
 * opened or truncated. */
static int scratch_create(const char *path, char *out, int *h)
{
    unsigned i;
    int k;

    for (i = 0; i < 1000; i++) {
        scratch_at(path, out, i);
        k = x_creatnew(out, h);
        if (k == 0)
            return 0;
        if (k < 0) {
            reason((const char *)0);
            return -1;
        }
    }
    why = "No name is free for a temporary file";
    return -1;
}

/* Renames the existing file dst to a ~GRTnnn.$$$ no file has.  DOS
 * does not rename onto a file, so none is replaced here either; a
 * name that turns out to be taken after all is passed over. */
static int set_aside(const char *dst, char *aside)
{
    unsigned i;
    int k, e;

    for (i = 0; i < 1000; i++) {
        scratch_at(dst, aside, i);
        k = dos_lookup(aside);
        if (k < 0)
            break;
        if (k)
            continue;
        if (x_rename(dst, aside) == 0)
            return 0;
        e = errno;
        if (dos_lookup(aside) != 1) {
            errno = e;
            break;
        }
    }
    reason("The existing file cannot be set aside");
    aside[0] = 0;
    return -1;
}

/* Removes a file this command made. */
static void discard(const char *path)
{
    x_setattr(path, 0);
    if (x_unlink(path) && exists(path)) {
        stale = 1;
        notify("This file could not be removed and is left on the disk:", path);
    }
}

/* Renames the file that was set aside back to its name.  -1, having
 * said so, if it could not be. */
static int restore(const char *aside, const char *dst)
{
    if (aside[0] && x_rename(aside, dst)) {
        stale = 1;
        notify("The existing file could not be put back. It is kept as:", aside);
        return -1;
    }
    return 0;
}

/* Copies src to a new temporary file in dst's directory, whose name
 * goes to tmp, with its time and attributes, and checks that the copy,
 * closed, is the source's length.  On failure the file is removed. */
static int copy_data(const char *src, const char *dst, char *tmp)
{
    int in = -1, out = -1, made = 0;
    unsigned n, date, time, a;
    long size, total = 0;

    if (x_open(src, 0, &in)) {
        reason("The source cannot be opened");
        return -1;
    }
    if ((size = dos_size(in)) < 0) {
        reason("The source cannot be read");
        goto fail;
    }
    if (scratch_create(dst, tmp, &out)) {
        out = -1;
        goto fail;
    }
    made = 1;
    for (;;) {
        if (x_read(in, iobuf, iosize, &n)) {
            reason("The source cannot be read");
            goto fail;
        }
        if (n == 0)
            break;
        if (x_write(out, iobuf, n)) {
            reason((const char *)0);
            goto fail;
        }
        total += n;
    }
    if (total != size) {
        why = "The source could not be read to its end";
        goto fail;
    }
    /* the time last: it has to follow every write to stay */
    if (x_getftime(in, &date, &time) || x_setftime(out, date, time)) {
        reason("The date and time cannot be copied");
        goto fail;
    }
    n = (unsigned)x_close(out);
    out = -1;
    if (n) {
        reason("The copy cannot be completed");
        goto fail;
    }
    _dos_close(in);
    in = -1;
    if (x_getattr(src, &a) ||
        x_setattr(tmp, a & (_A_RDONLY | _A_HIDDEN | _A_SYSTEM | _A_ARCH))) {
        reason("The attributes cannot be copied");
        goto fail;
    }
    /* what the directory says of the copy now, not what was written */
    if (x_open(tmp, 0, &out)) {
        out = -1;
        reason("The copy cannot be checked");
        goto fail;
    }
    size = dos_size(out);
    _dos_close(out);
    out = -1;
    if (size != total) {
        if (size < 0)
            reason("The copy cannot be checked");
        else
            why = "The copy is not the length of the source";
        goto fail;
    }
    return 0;

fail:
    if (in >= 0)
        _dos_close(in);
    if (out >= 0)
        _dos_close(out);
    if (made)
        discard(tmp);
    return -1;
}

int file_scratch(const char *path, char *tmp, int *h)
{
    why = 0;
    stale = 0;
    return scratch_create(path, tmp, h);
}

void file_discard(const char *tmp)
{
    discard(tmp);
}

int file_replace(const char *tmp, const char *dst, char *aside)
{
    int r;

    aside[0] = 0;
    /* no file has the name, after an earlier failure to put one back:
     * there is nothing to set aside */
    if (dos_lookup(dst) == 0) {
        if (x_rename(tmp, dst)) {
            reason((const char *)0);
            discard(tmp);
            return -1;
        }
        return 0;
    }
    if (set_aside(dst, aside)) {
        discard(tmp);
        return -1;
    }
    if (x_rename(tmp, dst)) {
        reason((const char *)0);
        r = restore(aside, dst);
        discard(tmp);
        return r ? -2 : -1;
    }
    x_setattr(aside, 0);
    if (x_unlink(aside)) {
        stale = 1;
        notify("Saved, but the file that was replaced is left as:", aside);
        return 1;
    }
    return 0;
}

int file_stale(void)
{
    return stale;
}

const char *file_why(void)
{
    return why ? why : dos_error();
}

/* Deletes a file, which may be read-only.  If it cannot be deleted
 * it keeps its attributes: the read-only one, which has to go first,
 * is put back, and the user is told if that fails.  errno and the
 * critical error are the deletion's either way. */
static int del_file(const char *path, unsigned a)
{
    int e, c;

    a &= _A_RDONLY | _A_HIDDEN | _A_SYSTEM | _A_ARCH;
    if (!(a & _A_RDONLY))
        return x_unlink(path);
    if (x_setattr(path, a & ~_A_RDONLY))
        return -1;
    if (x_unlink(path) == 0)
        return 0;
    e = errno;
    c = crit_error;
    if (x_setattr(path, a)) {
        stale = 1;
        notify("Not deleted, and no longer read-only: "
               "its attributes could not be put back", path);
    }
    errno = e;
    crit_error = c;
    return -1;
}

/* Copies or moves one file.  0 done, 1 left alone, -1 failed, -2 the
 * user stopped the command. */
static int transfer(const char *src, const char *dst, int move, int *all)
{
    char tmp[PATHMAX + 16], aside[PATHMAX + 16];
    unsigned a, sa = 0;
    int there, k, renames;

    why = 0;
    k = same_file(src, dst);
    if (k) {
        why = k > 0 ? "Source and destination are the same file"
                    : "DOS cannot tell whether that is the source itself";
        return -1;
    }
    if (device_name(strrchr(dst, '\\') + 1) || is_device(dst)) {
        why = "The destination is a DOS device, not a file";
        return -1;
    }
    there = _dos_getfileattr(dst, &a) == 0;
    replaced = there;
    if (there) {
        if (a & _A_SUBDIR) {
            why = "A directory has that name";
            return -1;
        }
        if (!*all) {
            k = ask("Replace the existing file?", dst,
                    " ~Y~es   ~N~o   ~A~ll   ~ESC~ stop", "YNA");
            if (!k)
                return -2;
            if (k == 'N')
                return 1;
            if (k == 'A')
                *all = 1;
        }
        if (a & _A_RDONLY) {
            why = "The existing file is read-only";
            return -1;
        }
    }
    progress(move ? "Moving" : "Copying", src);
    if (move && x_getattr(src, &sa)) {
        reason("The source cannot be read");
        return -1;
    }
    /* on one drive a move is a rename; anything else is a copy first */
    renames = move && ch_up(src[0]) == ch_up(dst[0]);
    if (!renames && copy_data(src, dst, tmp))
        return -1;
    aside[0] = 0;
    if (there && set_aside(dst, aside)) {
        if (!renames)
            discard(tmp);
        return -1;
    }
    if (x_rename(renames ? src : tmp, dst)) {
        reason((const char *)0);
        restore(aside, dst);
        if (!renames)
            discard(tmp);
        return -1;
    }
    if (move && !renames && del_file(src, sa)) {
        /* the source stays, so the copy goes and the old file returns */
        reason("The source cannot be deleted");
        discard(dst);
        if (!exists(dst))
            restore(aside, dst);
        else if (aside[0])
            notify("The file that was there before is kept as:", aside);
        return -1;
    }
    if (aside[0]) {
        x_setattr(aside, 0);
        if (x_unlink(aside)) {
            stale = 1;
            notify("Done, but the file that was replaced is left as:", aside);
        }
    }
    return 0;
}

void op_copy(int tagged, int move)
{
    char in[INPUTMAX + 1], dest[PATHMAX], prompt[60];
    char src[PATHMAX + 16], dst[PATHMAX + 16], name[13], keep[13];
    const char *verb = move ? "move" : "copy";
    int todir, all = 0, alias, r, c;
    unsigned i;

    if (!fcount || (tagged && !ntagged))
        return;
    files_name(fcur, keep);
    if (tagged) {
        fmt_num(ntagged, name);
        concat(prompt, move ? "Move " : "Copy ", name, " tagged files to directory:");
    } else {
        concat(prompt, move ? "Move " : "Copy ", keep, " to:");
    }
    in[0] = 0;
    if (!input(prompt, in, INPUTMAX) || !in[0])
        return;
    if (!resolve(in, dest)) {
        notify("Not a valid destination", in);
        return;
    }
    todir = is_dir(dest);
    stale = 0;
    /* The destination directory may be the one shown under another
     * name (SUBST), which in_curdir does not see: read it again then. */
    strcpy(dst, dest);
    if (!todir)
        *(strrchr(dst, '\\') + (strrchr(dst, '\\') == dst + 2)) = 0;
    alias = stricmp(dst, curpath) != 0 && same_file(dst, curpath) == 1;
    c = in[strlen(in) - 1];
    if (!todir && (tagged || c == '\\' || c == '/')) {
        notify("The destination directory does not exist", dest);
        return;
    }
    for (i = tagged ? 0 : fcur; i < fcount; ) {
        if (tagged && !flist[i].tag) {
            i++;
            continue;
        }
        files_name(i, name);
        path_join(src, curpath, name);
        if (todir)
            path_join(dst, dest, name);
        else
            strcpy(dst, dest);
        if (strlen(dst) >= PATHMAX) {
            why = "The destination path is too long";
            r = -1;
        } else {
            r = transfer(src, dst, move, &all);
        }
        if (r == 0 && move)
            files_remove(i);
        else
            i++;
        if (r == 0 && alias)
            stale = 1;
        if (r == 0 && in_curdir(dst)) {
            /* a file the filespec hides was replaced: the totals are
             * not known without reading the directory */
            if (replaced && !wild_match(filespec, strrchr(dst, '\\') + 1))
                stale = 1;
            files_refresh(strrchr(dst, '\\') + 1);
            if (!tagged && move)
                strcpy(keep, strrchr(dst, '\\') + 1);
        }
        if (r == -2 || (r == -1 && !failed(verb, name, tagged)))
            break;
        if (!tagged || key_break())
            break;
    }
    /* the listings kept (cache.c) of the directory written to, and of
     * this one if files left it, are not the disk's now */
    if (!todir)
        *(strrchr(dest, '\\') + (strrchr(dest, '\\') == dest + 2)) = 0;
    cache_drop(dest, 0);
    if (move || stale)
        cache_drop(curpath, 0);
    /* a file left under a temporary name is not in the list: read it again */
    if (stale) {
        cur_changed();
        files_load();
    }
    files_seek(keep);
    disk_stat();
    dirty |= D_FILES | D_STATS;
}

/* ------------------------------------------------------------------
 * delete, rename, attributes
 */

void op_delete(int tagged)
{
    char path[PATHMAX + 16], name[13], keep[13], l1[60];
    int all = 0, k, r;
    unsigned i;

    if (!fcount || (tagged && !ntagged))
        return;
    files_name(fcur, keep);
    if (tagged) {
        fmt_num(ntagged, name);
        concat(l1, "Delete ", name, " tagged files?");
    } else {
        files_name(fcur, name);
        concat(l1, "Delete ", name, "?");
    }
    if (ask(l1, "", yes_no, "YN") != 'Y')
        return;
    stale = 0;
    for (i = tagged ? 0 : fcur; i < fcount; ) {
        if (tagged && !flist[i].tag) {
            i++;
            continue;
        }
        files_name(i, name);
        path_join(path, curpath, name);
        why = 0;
        r = 0;
        if ((flist[i].attr & _A_RDONLY) && !all) {
            concat(l1, name, " is read-only. Delete it anyway?", "");
            k = ask(l1, "", tagged ? " ~Y~es   ~N~o   ~A~ll   ~ESC~ stop" : yes_no,
                    tagged ? "YNA" : "YN");
            if (!k)
                break;
            if (k == 'N')
                r = 1;
            if (k == 'A')
                all = 1;
        }
        if (r == 0) {
            progress("Deleting", name);
            r = del_file(path, flist[i].attr) ? -1 : 0;
        }
        if (r == 0)
            files_remove(i);
        else
            i++;
        if (r == -1 && !failed("delete", name, tagged))
            break;
        if (!tagged || key_break())
            break;
    }
    cache_drop(curpath, 0);
    /* a file's attributes are not what the list has: read it again */
    if (stale) {
        cur_changed();
        files_load();
    }
    files_seek(keep);
    disk_stat();
    dirty |= D_FILES | D_STATS;
}

void op_rename(void)
{
    char src[PATHMAX + 16], dst[PATHMAX + 16], name[13], to[INPUTMAX + 1];
    char prompt[40];
    int tag, i;

    if (!fcount)
        return;
    files_name(fcur, name);
    strcpy(to, name);
    concat(prompt, "Rename ", name, " to:");
    if (!input(prompt, to, 12) || !to[0])
        return;
    strupr(to);
    if (strcmp(to, name) == 0)
        return;
    path_join(src, curpath, name);
    path_join(dst, curpath, to);
    why = 0;
    if (!valid_name(to))
        why = "Not a valid file name";
    else if (device_name(to))
        why = "That is the name of a DOS device";
    else if (exists(dst))
        why = "That name is already used";
    if (why || x_rename(src, dst)) {
        failed("rename", name, 0);
        return;
    }
    cache_drop(curpath, 0);
    tag = flist[fcur].tag;
    files_remove(fcur);
    files_refresh(to);
    i = files_find(to);
    if (i >= 0 && tag)
        files_tag(i, 1);
    files_seek(to);
    dirty |= D_FILES | D_STATS;
}

void op_attrib(int tagged)
{
    char path[PATHMAX + 16], name[13], spec[INPUTMAX + 1], prompt[78], cur[5];
    unsigned set, clear, a, i;

    if (!fcount || (tagged && !ntagged))
        return;
    if (tagged) {
        fmt_num(ntagged, name);
        concat(prompt, "Attributes of ", name, " tagged files");
    } else {
        files_name(fcur, name);
        concat(prompt, "Attributes of ", name, " [");
        strcat(prompt, fmt_attr(flist[fcur].attr, cur));
        strcat(prompt, "]");
    }
    strcat(prompt, " (+ or -, then R H S A):");
    spec[0] = 0;
    if (!input(prompt, spec, 20) || !spec[0])
        return;
    if (!parse_attr(spec, &set, &clear)) {
        notify("Not an attribute change", "Type, for example, +R or -A +H");
        return;
    }
    for (i = tagged ? 0 : fcur; i < fcount; i++) {
        if (tagged && !flist[i].tag)
            continue;
        files_name(i, name);
        path_join(path, curpath, name);
        a = ((flist[i].attr | set) & ~clear) &
            (_A_RDONLY | _A_HIDDEN | _A_SYSTEM | _A_ARCH);
        why = 0;
        if (x_setattr(path, a)) {
            if (!failed("change", name, tagged))
                break;
        } else {
            flist[i].attr = (uchar)a;
        }
        if (!tagged)
            break;
    }
    cache_drop(curpath, 0);
    dirty |= D_FILES;
}

/* ------------------------------------------------------------------
 * directories
 */

/* DOS does not remove or rename a drive's current directory. */
static void leave_dir(void)
{
    char root[4];

    memcpy(root, curpath, 3);
    root[3] = 0;
    chdir(root);
}

void op_mkdir(void)
{
    char path[PATHMAX + 16], name[INPUTMAX + 1];
    int rc;

    name[0] = 0;
    if (!input("Make a directory here, named:", name, 12) || !name[0])
        return;
    strupr(name);
    path_join(path, curpath, name);
    why = 0;
    if (!valid_name(name))
        why = "Not a valid directory name";
    else if (device_name(name))
        why = "That is the name of a DOS device";
    else if (strlen(path) > 66)
        why = "The path would be too long";
    else if (exists(path))
        why = "That name is already used";
    if (why || mkdir(path)) {
        failed("make", name, 0);
        return;
    }
    cache_drop(curpath, 0);
    tree_collapse(tcur);
    rc = tree_expand(tcur);
    if (rc == -2)
        notify("The tree is full", "Close a branch to see the new directory");
    disk_stat();
    dirty |= D_TREE | D_STATS;
}

void op_rmdir(void)
{
    char l1[PATHMAX + 30];

    if (tcur == 0) {
        notify("The root directory cannot be removed", "");
        return;
    }
    concat(l1, "Remove the directory ", curpath, "?");
    if (ask(l1, "", yes_no, "YN") != 'Y')
        return;
    leave_dir();
    if (rmdir(curpath)) {
        why = crit_error ? (const char *)0 : "It is not empty, or it is in use";
        failed("remove", curpath, 0);
        return;
    }
    cache_drop(curpath, 1);
    tree_collapse(tcur);
    tree_remove(tcur);
    cur_changed();
    /* the parent's, which lists it */
    cache_drop(curpath, 0);
    disk_stat();
}

void op_rendir(void)
{
    char dst[PATHMAX + 16], name[INPUTMAX + 1], old[13];
    int p;

    if (tcur == 0) {
        notify("The root directory cannot be renamed", "");
        return;
    }
    strcpy(old, nodes[tcur].name);
    strcpy(name, old);
    if (!input("Rename this directory to:", name, 12) || !name[0])
        return;
    strupr(name);
    if (strcmp(name, old) == 0)
        return;
    p = tree_parent(tcur);
    tree_path(p, dst);
    path_join(dst, dst, name);
    why = 0;
    if (!valid_name(name))
        why = "Not a valid directory name";
    else if (device_name(name))
        why = "That is the name of a DOS device";
    else if (exists(dst))
        why = "That name is already used";
    if (!why)
        leave_dir();
    if (why || rename(curpath, dst)) {
        failed("rename", old, 0);
        return;
    }
    /* its listing and those below it, under both names, and the
     * parent's, which lists it */
    cache_drop(curpath, 1);
    cache_drop(dst, 1);
    tree_path(p, dst);
    cache_drop(dst, 0);
    tree_reread(p);
    tcur = tree_child(p, name);
    if (tcur < 0)
        tcur = p;
    cur_changed();
}

/* ------------------------------------------------------------------
 * running a program
 *
 * The command goes to the command processor (COMSPEC /C), so it may
 * be a .COM or .EXE program, a batch file or a DOS command, with
 * arguments.  Before it runs, the file list, the buffer and the cache
 * of directory listings go back to DOS, which leaves the program's
 * code and data, about 57 KB, as all that GR-Tree keeps.  The tree
 * stays in memory, so afterwards the display is as it was, with the
 * directory's files read again: the command may have changed any
 * directory, so no listing is kept through it.
 */

static int is_program(const char *name)
{
    const char *e = strrchr(name, '.');

    return e && (!strcmp(e, ".COM") || !strcmp(e, ".EXE") || !strcmp(e, ".BAT"));
}

/* Runs the command in the current directory, then puts the display
 * back with the cursor on the file `keep`.  With `pause`, waits for a
 * key first, so that what the command wrote can be read. */
static void run(const char *cmd, int pause, const char *keep)
{
    mem_release();
    header_gone();
    scr_done();
    dos_setdrive(drive);
    chdir(curpath);
    if (system(cmd) == -1) {
        fputs("The command processor (COMSPEC) could not be run.\n", stdout);
        pause = 1;
    }
    if (pause) {
        fputs("\nPress any key to return to GR-Tree ", stdout);
        key_get();
    }
    scr_init(-1);
    if (!mem_alloc())
        die("not enough memory to go on", "");
    files_load();
    files_seek(keep);
    disk_stat();
    dirty = D_ALL;
}

void op_exec(void)
{
    char cmd[INPUTMAX + 1], keep[13];

    cmd[0] = keep[0] = 0;
    if (mode && fcount) {
        files_name(fcur, keep);
        if (is_program(keep))
            strcpy(cmd, keep);
    }
    if (!input("Command to run in this directory:", cmd, INPUTMAX) || !cmd[0])
        return;
    run(cmd, 1, keep);
}

/* An external viewer or editor (GRTREE_VIEW, GRTREE_EDIT), such as
 * less16 or tico16.  Neither is needed: without the variable the
 * caller uses GR-Tree's own. */
int op_tool(const char *var)
{
    char cmd[INPUTMAX + 16], keep[13];
    const char *tool = getenv(var);

    if (!tool || !*tool || !fcount || strlen(tool) > INPUTMAX)
        return 0;
    files_name(fcur, keep);
    concat(cmd, tool, " ", keep);
    run(cmd, 0, keep);
    return 1;
}
