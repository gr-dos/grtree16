/*
 * ops.c - the commands that change the disk: copy, move, delete,
 * rename, attributes, directories, and running programs.
 *
 * Nothing is destroyed without a question: deleting asks first, and
 * again for a read-only file; copying or moving onto an existing file
 * asks whether to replace it, and never replaces a read-only one.  A
 * copy that fails part way removes what it wrote.  A DOS error ends
 * the one file's operation with a message, and a tagged run asks
 * whether to go on with the rest.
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
 */

/* Copies the data, time and attributes.  On failure nothing of the
 * destination is left. */
static int copy_data(const char *src, const char *dst)
{
    int in, out, e;
    unsigned n, w, date, time, a;

    if (_dos_open(src, 0, &in))
        return -1;
    if (_dos_creat(dst, _A_NORMAL, &out)) {
        e = errno;
        _dos_close(in);
        errno = e;
        return -1;
    }
    for (;;) {
        if (_dos_read(in, iobuf, iosize, &n))
            goto fail;
        if (n == 0)
            break;
        if (_dos_write(out, iobuf, n, &w))
            goto fail;
        if (w != n) {
            errno = ENOSPC;
            goto fail;
        }
    }
    /* the time last: it has to follow every write to stay */
    if (_dos_getftime(in, &date, &time) == 0)
        _dos_setftime(out, date, time);
    _dos_close(in);
    if (_dos_close(out)) {
        e = errno;
        unlink(dst);
        errno = e;
        return -1;
    }
    if (_dos_getfileattr(src, &a) == 0)
        _dos_setfileattr(dst, a & (_A_RDONLY | _A_HIDDEN | _A_SYSTEM | _A_ARCH));
    return 0;

fail:
    e = errno;
    _dos_close(in);
    _dos_close(out);
    unlink(dst);
    errno = e;
    return -1;
}

static int del_file(const char *path, unsigned a)
{
    if ((a & _A_RDONLY) && _dos_setfileattr(path, a & (_A_HIDDEN | _A_SYSTEM | _A_ARCH)))
        return -1;
    return unlink(path);
}

/* Copies or moves one file.  0 done, 1 left alone, -1 failed, -2 the
 * user stopped the command. */
static int transfer(const char *src, const char *dst, int move, int *all)
{
    unsigned a;
    int there, k;

    why = 0;
    if (stricmp(src, dst) == 0) {
        why = "Source and destination are the same file";
        return -1;
    }
    there = _dos_getfileattr(dst, &a) == 0;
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
    if (move && ch_up(src[0]) == ch_up(dst[0])) {
        if (there && unlink(dst))
            return -1;
        return rename(src, dst) ? -1 : 0;
    }
    if (copy_data(src, dst))
        return -1;
    if (move) {
        if (_dos_getfileattr(src, &a))
            a = 0;
        if (del_file(src, a))
            return -1;
    }
    return 0;
}

void op_copy(int tagged, int move)
{
    char in[INPUTMAX + 1], dest[PATHMAX], prompt[60];
    char src[PATHMAX + 16], dst[PATHMAX + 16], name[13], keep[13];
    const char *verb = move ? "move" : "copy";
    int todir, all = 0, r, c;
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
        if (r == 0 && in_curdir(dst)) {
            files_refresh(strrchr(dst, '\\') + 1);
            if (!tagged && move)
                strcpy(keep, strrchr(dst, '\\') + 1);
        }
        if (r == -2 || (r == -1 && !failed(verb, name, tagged)))
            break;
        if (!tagged || key_break())
            break;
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
    else if (exists(dst))
        why = "That name is already used";
    if (why || rename(src, dst)) {
        failed("rename", name, 0);
        return;
    }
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
        if (_dos_setfileattr(path, a)) {
            if (!failed("change", name, tagged))
                break;
        } else {
            flist[i].attr = (uchar)a;
        }
        if (!tagged)
            break;
    }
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
    else if (strlen(path) > 66)
        why = "The path would be too long";
    else if (exists(path))
        why = "That name is already used";
    if (why || mkdir(path)) {
        failed("make", name, 0);
        return;
    }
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
    tree_collapse(tcur);
    tree_remove(tcur);
    cur_changed();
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
    else if (exists(dst))
        why = "That name is already used";
    if (!why)
        leave_dir();
    if (why || rename(curpath, dst)) {
        failed("rename", old, 0);
        return;
    }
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
 * arguments.  Before it runs, the file list and the buffer go back to
 * DOS, which leaves the program's code and data, about 44 KB, as all
 * that GR-Tree keeps.  The tree stays in memory, so afterwards the
 * display is as it was, with the directory's files read again.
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
