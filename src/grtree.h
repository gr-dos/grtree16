/*
 * grtree.h - GR-Tree, a file manager for 16-bit MS-DOS.
 *
 * What the modules share.  The program is small model: the tree and
 * all other state are in DGROUP, and the file list, the I/O buffer
 * (files.c) and the cache of directory listings (cache.c) are three
 * blocks taken from DOS, which are given back while another program
 * runs.
 */

#ifndef GRTREE_H
#define GRTREE_H

#include <dos.h>
#include "util.h"

typedef unsigned char uchar;

/* Longest path with its terminator, as DOS has it. */
#define PATHMAX 80
/* Longest text the prompt line takes. */
#define INPUTMAX 76

/* ---- keys: a character, or K_EXT with a BIOS scan code ---- */

#define K_EXT    0x100
#define K_UP     (K_EXT | 0x48)
#define K_DOWN   (K_EXT | 0x50)
#define K_LEFT   (K_EXT | 0x4B)
#define K_RIGHT  (K_EXT | 0x4D)
#define K_HOME   (K_EXT | 0x47)
#define K_END    (K_EXT | 0x4F)
#define K_PGUP   (K_EXT | 0x49)
#define K_PGDN   (K_EXT | 0x51)
#define K_INS    (K_EXT | 0x52)
#define K_DEL    (K_EXT | 0x53)
/* with Ctrl */
#define K_CHOME  (K_EXT | 0x77)
#define K_CEND   (K_EXT | 0x75)
#define K_CPGUP  (K_EXT | 0x84)
#define K_CPGDN  (K_EXT | 0x76)
#define K_F1     (K_EXT | 0x3B)
#define K_F2     (K_EXT | 0x3C)
#define K_F3     (K_EXT | 0x3D)
#define K_F4     (K_EXT | 0x3E)
#define K_F5     (K_EXT | 0x3F)
#define K_ENTER  13
#define K_ESC    27
#define K_TAB    9
#define K_BS     8
#define K_CTRL(c) ((c) & 0x1f)
/* Ctrl+M, which the BIOS gives Enter's character */
#define K_CTRL_M 0x200

/* ---- screen.c: the display, the keyboard and the prompts ---- */

/* What a piece of the display is; the adapter decides the colours
 * (screen.c, "colours"). */
enum {
    A_NORMAL,       /* entries, values, the text of a file */
    A_BORDER,       /* the frame and the panel's labels */
    A_TITLE,        /* the top line */
    A_SEL,          /* the entry the cursor is on */
    A_TAG,          /* a tagged file */
    A_TAGSEL,       /* a tagged file the cursor is on */
    A_KEY,          /* the key of a command */
    A_PROMPT,       /* a question */
    A_INPUT,        /* what is typed in answer */
    A_LABEL,        /* the words of the command rows */
    A_COUNT
};

/* Finds the adapter and puts it in 80x25 text mode.  mono is 1 for
 * monochrome attributes on any adapter, 0 for the adapter's own, -1
 * for what the last call had. */
void scr_init(int mono);
/* Clears the screen and shows the cursor again. */
void scr_done(void);
/* Writes s at row, col in `width` cells, blank padded; a width of 0
 * is the length of s. */
void scr_put(int row, int col, int a, const char *s, int width);
void scr_fill(int row, int col, int a, int ch, int n);
/* A whole row of text in which ~ turns the key highlight on and off. */
void scr_menu(int row, const char *s);
/* Shows the cursor at row, col; hides it if row is negative. */
void scr_cursor(int row, int col);
void scr_clear(void);

/* Reads keys from the file instead of the keyboard (--keys).  Returns
 * 0, or -1 if it cannot be opened. */
int key_script(const char *path);
/* Waits for a key.  Meanwhile key_idle, if it is set, is called at
 * every tick of the timer, and before the wait if there is one. */
int key_get(void);
extern void (*key_idle)(void);
/* The modifier keys held down now, whether or not with another key. */
#define MOD_CTRL 1
#define MOD_ALT  2
unsigned key_mods(void);
/* The BIOS's count of timer ticks, 18.2 a second: its low word. */
unsigned key_ticks(void);
/* Whether a key is waiting; never so while a script is read. */
int key_pending(void);
/* Whether the user pressed Esc to stop a long operation. */
int key_break(void);

/* The three prompt rows at the bottom of the screen. */
void prompt_clear(void);
/* Shows two lines and a line of choices (as for scr_menu) and waits
 * for one of `keys`, which it returns; 0 for Esc. */
int ask(const char *l1, const char *l2, const char *hint, const char *keys);
/* Shows two lines and waits for any key. */
void notify(const char *l1, const char *l2);
/* Edits buf, at most max characters.  Returns 1 for Enter, 0 for Esc. */
int input(const char *prompt, char *buf, int max);

/* ---- dosx.c: DOS calls libc16 has no function for ---- */

/* Not zero after a critical error (INT 24h): its code plus 1. */
extern int crit_error;

void dos_init(void);
unsigned dos_maxavail(void);            /* paragraphs */
unsigned dos_alloc(unsigned paras);     /* segment, or 0 */
void dos_free(unsigned seg);
int  dos_getdrive(void);                /* 0 is A: */
void dos_setdrive(int d);
/* Free space in blocks of 512 bytes; returns 0 for a drive that is
 * invalid or not ready. */
int  dos_diskfree(int d, unsigned long *blocks);
void dos_label(int d, char *buf);       /* 12 bytes */
/* DOS's date and time as the header shows them (fmt_clock). */
void dos_clock(char *buf);
/* The new position, or -1 with errno set. */
long dos_seek(int h, long off, int whence);
/* The length of the open file, leaving it at its start; -1 on failure. */
long dos_size(int h);
/* File calls: 0, or -1 with errno set.  x_write fails, with ENOSPC, if
 * not every byte was written; x_close closes the handle either way. */
int  x_open(const char *path, unsigned mode, int *h);
/* Creates a file that must not be there yet, and never truncates one:
 * 0, 1 if the name is taken, or -1.  DOS 3.0 and later create it in
 * one call (INT 21h 5Bh); DOS 2 looks first, and creates the file only
 * if DOS says there is none. */
int  x_creatnew(const char *path, int *h);
/* Whether the path is there: 1, 0 if DOS says it is not, and -1 with
 * errno set if DOS could not say (a bad path, a drive not ready). */
int  dos_lookup(const char *path);
int  x_read(int h, void __far *buf, unsigned n, unsigned *got);
int  x_write(int h, const void __far *buf, unsigned n);
int  x_close(int h);
int  x_rename(const char *from, const char *to);
int  x_unlink(const char *path);
int  x_getattr(const char *path, unsigned *a);
int  x_setattr(const char *path, unsigned a);
int  x_getftime(int h, unsigned *date, unsigned *time);
int  x_setftime(int h, unsigned date, unsigned time);
/* Whether the path opens as a character device. */
int  is_device(const char *path);
/* Whether two full paths name one file, also through SUBST, JOIN or
 * ASSIGN: 1, 0, or -1 if DOS cannot say. */
int  same_file(const char *a, const char *b);
/* DOS's own name for the path (128 bytes), which is the same for
 * every name a directory has: 1; 0 on DOS 2, which has none, with the
 * path as it is; -1 if DOS cannot say. */
int  dos_canon(const char *path, char *out);
/* Whether the drive is a fixed disk of this machine: not one whose
 * disk can be changed, nor a network drive. */
int  dos_fixed(int d);
/* Starts reading a directory, as _dos_findfirst does. */
unsigned dos_findfirst(const char *path, unsigned attr, struct find_t *f);

/* Fault injection, in the test build only (dosx.c). */
enum {
    F_OPEN, F_CREAT, F_READ, F_SHORT, F_WRITE, F_CLOSE, F_SEEK, F_RENAME,
    F_UNLINK, F_GETTIME, F_SETTIME, F_GETATTR, F_SETATTR, F_ALLOC,
    F_LOOKUP, F_MISS, F_OLDDOS, F_FIND, F_LOST, F_CLOCK, F_FREE, F_MENU, F_COUNT
};
/* Arms "name [nth [count]]"; -1 if there is no fault of that name. */
int  fault_arm(const char *spec);
/* The calls made so far that the named fault could have failed; -1 if
 * there is no fault of that name. */
long fault_calls(const char *name);
/* Counts a call of a kind that is counted but never failed. */
void fault_note(int k);
/* Why the last DOS call failed. */
const char *dos_error(void);
int  exists(const char *path);
int  is_dir(const char *path);
/* dir and name with a \ between them unless dir ends in one. */
void path_join(char *out, const char *dir, const char *name);

/* ---- tree.c: the directory tree of the logged drive ---- */

#define MAXNODES 500
#define NF_OPEN  1      /* its subdirectories are in the tree */
#define NF_LEAF  2      /* known to have no subdirectories */

/* Nodes are in display order: a directory, then its subdirectories. */
struct node {
    char name[13];
    uchar depth;        /* 0 for the root */
    uchar flags;
};

extern struct node nodes[MAXNODES];
extern int nnodes;
extern int tcur, ttop;                  /* cursor and first row shown */
extern int drive;                       /* 0 is A: */

void tree_path(int i, char *buf);       /* PATHMAX bytes */
int  tree_parent(int i);
int  tree_child(int i, const char *name);
/* Reads i's subdirectories.  0, -1 if the directory cannot be read,
 * -2 if the tree is full. */
int  tree_expand(int i);
void tree_collapse(int i);
void tree_reread(int i);
void tree_remove(int i);
/* Starts a tree for drive d.  -1, changing nothing, if d is not ready. */
int  tree_log(int d);
/* Moves the cursor to the directory, a full path, or as far along it
 * as there are directories. */
void tree_goto(const char *path);

/* ---- files.c: the files of the current directory ---- */

#pragma pack(__push, 1)
struct fent {
    char name[13];
    uchar attr;
    unsigned time, date;
    unsigned long size;
    uchar tag;
};
#pragma pack(__pop)

#define MAXFILES 2000

extern struct fent __far *flist;
extern unsigned fmax, fcount, ntagged;
extern int fcur, ftop;
extern int ftrunc;                      /* more files than fmax */
extern int ferr;                        /* the directory was not read */
extern int files_valid;                 /* flist is curpath's */
extern int sortmode;
extern unsigned long fbytes, tagbytes;
/* The directory's files the filespec does not show, and their bytes. */
extern unsigned hcount;
extern unsigned long hbytes;
extern char filespec[13];
extern void __far *iobuf;               /* for copying and viewing */
extern unsigned iosize;

int  mem_alloc(void);                   /* 0 if there is too little */
void mem_release(void);
void files_load(void);
void files_sort(void);
int  files_find(const char *name);
void files_name(unsigned i, char *buf);
void files_remove(unsigned i);
/* Reads one file's entry again: adds, updates or removes it. */
void files_refresh(const char *name);
/* Puts the cursor on the name, or keeps it inside the list. */
void files_seek(const char *name);
void files_tag(unsigned i, int on);

/* ---- cache.c: the listings of the directories shown last ---- */

extern unsigned cache_kb;               /* the most memory it takes */
#define CACHE_MAX 63                    /* KB: one segment */

/* Takes the cache's memory from DOS, if there is any to spare. */
void cache_alloc(void);
void cache_free(void);
/* The listings kept, the bytes they take and the bytes there are. */
void cache_stat(unsigned *dirs, unsigned *used, unsigned *size);
/* The most entries a listing of the directory, a full path, may have
 * to be kept; 0 if none is kept for it. */
unsigned cache_limit(const char *dir);
/* The directory's entries, files and subdirectories, if they are
 * kept, and the sort order they are in; they stay where they are until
 * the next cache_put or cache_drop. */
struct fent __far *cache_find(const char *dir, unsigned *count, int *order);
void cache_put(const char *dir, const struct fent __far *list, unsigned count,
               int order);
/* The directory has changed on the disk: forgets its listing, and
 * with `below` those of the directories under it. */
void cache_drop(const char *dir, int below);

/* ---- ops.c: the commands that change the disk ---- */

void op_copy(int tagged, int move);
void op_delete(int tagged);
void op_rename(void);
void op_attrib(int tagged);
void op_mkdir(void);
void op_rmdir(void);
void op_rendir(void);
void op_exec(void);
/* Runs the program the environment variable names on the file at the
 * cursor.  0, doing nothing, if the variable is not set. */
int  op_tool(const char *var);

/* For a command that writes a file beside an existing one and then
 * puts it in its place, as a copy onto a file does (ops.c, "copy and
 * move").  file_scratch creates a new temporary file in the directory
 * of the path: 0, or -1.  file_replace puts the temporary file, closed,
 * in the place of the file dst, or under its name if no file has it:
 *    0  done
 *    1  done, but the old file could not be removed and is left under
 *       the temporary name in aside
 *   -1  failed; the temporary file is removed and dst is as it was
 *   -2  failed, and the old file could not be put back under its name
 *       either: it is whole under the name in aside, and no file is dst
 * The user has been told of a file left behind, which file_stale says
 * there is.  file_why is why the last of these, or the DOS call since,
 * failed.  aside has room for PATHMAX + 16 characters. */
int  file_scratch(const char *path, char *tmp, int *h);
void file_discard(const char *tmp);
int  file_replace(const char *tmp, const char *dst, char *aside);
int  file_stale(void);
const char *file_why(void);

/* ---- edit.c: the text editor ---- */

/* Edits the file as text.  0 if it was not written, 1 if it was, 2 if
 * it was and the directory has to be read again; -1, having done
 * nothing, if the file is not text or is too large (which it says):
 * the hex editor is for those. */
int  edit_file(const char *path);

/* ---- view.c: the text viewer and the hex viewer and editor ---- */

/* Returns whether the file was written to. */
int  view_file(const char *path, int edit);

/* ---- main.c ---- */

#define D_FRAME 1
#define D_TREE  2
#define D_FILES 4
#define D_STATS 8
#define D_MENU  16
#define D_ALL   31

extern int dirty;                       /* what to draw again */
extern int mode;                        /* 0 tree, 1 file window */
extern char curpath[PATHMAX];           /* the directory at the cursor */

/* The header, with its clock, is not on the screen any more. */
void header_gone(void);
/* The tree cursor moved: sets curpath and forgets the file list. */
void cur_changed(void);
void disk_stat(void);
/* Leaves the screen and the current directory as they were, and ends. */
void quit(int status);
/* The same, with a message on standard error and exit status 2. */
void die(const char *msg, const char *arg);

#endif
