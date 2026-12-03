/*
 * screen.c - the display, the keyboard and the prompts.
 *
 * The display is the adapter's 80x25 text buffer, written directly:
 * segment B000h in mode 7 (MDA, Hercules), else B800h (CGA, EGA, VGA).
 * Keys come from the BIOS (INT 16h), or from a file of keystrokes
 * (--keys), which is how the tests drive the program.
 */

#include <dos.h>
#include <string.h>
#include "grtree.h"

/* ------------------------------------------------------------------
 * colours
 *
 * On a colour display, XTreeGold's own, read from its screen: all of
 * it on blue; the frame, the labels, the top line and the words of the
 * commands and questions in bright cyan (1Bh); the entries, the
 * values, the keys of the commands and what is typed in bright white
 * (1Fh); the entry the cursor is on in black on light grey (70h).
 * XTreeGold gives a tagged file no colour of its own, only its mark,
 * and neither does GR-Tree.  The text of a file in the viewers and
 * the editors is bright white on blue as well.
 *
 * The monochrome set is for a monochrome adapter and for --mono:
 * normal, bright and reverse only.
 *
 * The screen is given back to DOS, and to a program that is run, as
 * DOS has it: light grey on black.
 */
static const uchar color_attr[A_COUNT] = {
    0x1F, 0x1B, 0x1B, 0x70, 0x1F, 0x70, 0x1F, 0x1B, 0x1F, 0x1B
};
static const uchar mono_attr[A_COUNT] = {
    0x07, 0x07, 0x70, 0x70, 0x0F, 0x70, 0x0F, 0x0F, 0x70, 0x07
};

static uchar attr[A_COUNT];
static unsigned vseg;
static int mono_mode;       /* BIOS mode 7 */
static int want_mono;

static unsigned __far *cell(int row, int col)
{
    return (unsigned __far *)MK_FP(vseg, (unsigned)(row * 80 + col) * 2);
}

void scr_cursor(int row, int col)
{
    union REGS r;

    r.h.ah = 1;
    r.x.cx = row < 0 ? 0x2000 : mono_mode ? 0x0B0C : 0x0607;
    int86(0x10, &r, &r);
    if (row >= 0) {
        r.h.ah = 2;
        r.h.bh = 0;
        r.h.dh = (uchar)row;
        r.h.dl = (uchar)col;
        int86(0x10, &r, &r);
    }
}

void scr_init(int mono)
{
    union REGS r;
    int mode, as_mono;

    if (mono >= 0)
        want_mono = mono;
    r.h.ah = 0x0F;
    int86(0x10, &r, &r);
    mode = r.h.al & 0x7f;
    if (mode != 7 && mode != 2)
        mode = 3;
    /* setting the mode again gives 25 rows, page 0 and a clear screen
     * whatever was there */
    r.x.ax = (unsigned)mode;
    int86(0x10, &r, &r);
    mono_mode = mode == 7;
    vseg = mono_mode ? 0xB000 : 0xB800;
    as_mono = want_mono || mode != 3;
    memcpy(attr, as_mono ? mono_attr : color_attr, A_COUNT);
    scr_cursor(-1, 0);
}

void scr_fill(int row, int col, int a, int ch, int n)
{
    unsigned __far *p = cell(row, col);
    unsigned v = ((unsigned)attr[a] << 8) | (uchar)ch;

    while (n-- > 0)
        *p++ = v;
}

void scr_put(int row, int col, int a, const char *s, int width)
{
    unsigned __far *p = cell(row, col);
    unsigned hi = (unsigned)attr[a] << 8;

    if (width <= 0)
        width = strlen(s);
    if (width > 80 - col)
        width = 80 - col;
    while (width-- > 0)
        *p++ = hi | (uchar)(*s ? *s++ : ' ');
}

void scr_menu(int row, const char *s)
{
    int col = 0, a = A_LABEL;

#ifdef FAULTS
    fault_note(F_MENU);
#endif
    /* each cell once: the text, then blanks to the end of the row */
    for (; *s && col < 80; s++) {
        if (*s == '~')
            a = a == A_LABEL ? A_KEY : A_LABEL;
        else
            scr_fill(row, col++, a, *s, 1);
    }
    scr_fill(row, col, A_LABEL, ' ', 80 - col);
}

void scr_clear(void)
{
    scr_fill(0, 0, A_NORMAL, ' ', 80 * 25);
}

/* DOS's own colours, not the program's. */
void scr_done(void)
{
    unsigned __far *p = cell(0, 0);
    int n;

    for (n = 0; n < 80 * 25; n++)
        *p++ = 0x0720;
    scr_cursor(0, 0);
}

/* Writes the text of the screen to a file, a line per row with the
 * blanks at its end left out; or its attributes, two hex digits for
 * each of a row's 80 cells.  For the tests ({SNAP file}, {ATTR
 * file}). */
static void scr_snap(const char *path, int attrs)
{
    static const char hex[] = "0123456789ABCDEF";
    char line[162];
    int h, row, col, n, c;
    unsigned w;

    if (_dos_creat(path, _A_NORMAL, &h))
        return;
    for (row = 0; row < 25; row++) {
        n = 0;
        for (col = 0; attrs && col < 80; col++) {
            c = *cell(row, col) >> 8;
            line[n++] = hex[c >> 4];
            line[n++] = hex[c & 15];
        }
        for (col = 0; !attrs && col < 80; col++) {
            c = *cell(row, col) & 0xff;
            if (!c)
                c = ' ';
            line[col] = (char)c;
            if (c != ' ')
                n = col + 1;
        }
        line[n] = '\r';
        line[n + 1] = '\n';
        _dos_write(h, line, n + 2, &w);
    }
    _dos_close(h);
}

/* ------------------------------------------------------------------
 * keys
 *
 * A script (--keys=FILE) is text.  Each character is the key that
 * types it, line ends are skipped, and {NAME} is a key with no
 * character: a cursor or function key, {^X} for Ctrl+X, {LB} for a
 * left brace.  {SNAP file} is not a key: it writes the screen to the
 * file, and {ATTR file} its colours; nor is {WAIT n}, which waits n seconds as the keyboard is
 * waited for; nor {IDLE n}, which looks for a key n times at once, as
 * a loop that never waits does; nor {MOD CTRL}, {MOD ALT}, {MOD BOTH} and {MOD NONE},
 * which say what modifier keys are held from then on.  The program
 * ends when the script does.
 *
 * While the keyboard is waited for, the processor is halted until the
 * next interrupt, of which the timer's comes 18.2 times a second, and
 * key_idle, if set, is called after each: the header's clock (main.c).
 */

void (*key_idle)(void);

extern void cpu_halt(void);
#pragma aux cpu_halt = "hlt"

/* The BIOS's count of timer ticks since midnight, its low word. */
unsigned key_ticks(void)
{
    return *(unsigned __far *)MK_FP(0x40, 0x6C);
}

/* The modifier keys a script says are held ({MOD name}). */
static unsigned script_mods;
static int script;          /* the script's handle (below) */

/* The BIOS keeps the shift state at 0040:0017, which is what INT 16h
 * function 2 returns: bit 2 is Ctrl, bit 3 Alt, either key of each. */
unsigned key_mods(void)
{
    unsigned f;

    if (script >= 0)
        return script_mods;
    f = *(uchar __far *)MK_FP(0x40, 0x17);
    return (f & 4 ? MOD_CTRL : 0) | (f & 8 ? MOD_ALT : 0);
}

#ifdef FAULTS
/* {CALLS name file}: writes the number of calls of the fault's kind
 * made so far to the file, for the tests to count them between two
 * places in a script. */
static void script_calls(const char *spec)
{
    char num[14];
    const char *path = strchr(spec, ' ');
    long n = fault_calls(spec);
    unsigned w;
    int h;

    if (n < 0 || !path)
        die("unknown fault, or no file, in the script: ", spec);
    if (_dos_creat(path + 1, _A_NORMAL, &h))
        return;
    fmt_num((unsigned long)n, num);
    _dos_write(h, num, strlen(num), &w);
    _dos_close(h);
}
#endif

/* Waits for a timer tick or a key, whichever interrupt comes first. */
static void idle(void)
{
    if (key_idle)
        key_idle();
    cpu_halt();
}

/* The ticks are counted as they come: their count starts again at
 * midnight. */
static void wait_seconds(unsigned n)
{
    unsigned long left = (unsigned long)n * 182 / 10;
    unsigned last = key_ticks(), t;

    while (left) {
        idle();
        t = key_ticks();
        if (t != last) {
            last = t;
            left--;
        }
    }
    if (key_idle)
        key_idle();
}

static const struct {
    const char *name;
    int key;
} key_names[] = {
    { "UP", K_UP }, { "DOWN", K_DOWN }, { "LEFT", K_LEFT },
    { "RIGHT", K_RIGHT }, { "HOME", K_HOME }, { "END", K_END },
    { "PGUP", K_PGUP }, { "PGDN", K_PGDN }, { "INS", K_INS },
    { "DEL", K_DEL }, { "ENTER", K_ENTER }, { "ESC", K_ESC },
    { "TAB", K_TAB }, { "BS", K_BS }, { "SPACE", ' ' }, { "LB", '{' },
    { "^HOME", K_CHOME }, { "^END", K_CEND }, { "^PGUP", K_CPGUP },
    { "^PGDN", K_CPGDN }
};

static int script = -1;
static char sbuf[64];
static unsigned slen, spos;

int key_script(const char *path)
{
    return _dos_open(path, 0, &script) ? -1 : 0;
}

static int script_char(void)
{
    if (spos >= slen) {
        if (_dos_read(script, sbuf, sizeof sbuf, &slen) || slen == 0)
            return -1;
        spos = 0;
    }
    return (uchar)sbuf[spos++];
}

static int script_key(void)
{
    char name[40];
    unsigned n, i;
    int c;

    for (;;) {
        c = script_char();
        if (c < 0)
            quit(0);
        if (c == '\r' || c == '\n' || c == '\t' || c == 0x1A)
            continue;
        if (c != '{')
            return c;
        n = 0;
        while ((c = script_char()) >= 0 && c != '}')
            if (n < sizeof name - 1)
                name[n++] = (char)c;
        name[n] = 0;
        if (c < 0)
            die("unfinished key name in the script: ", name);
        if (memcmp(name, "SNAP ", 5) == 0 || memcmp(name, "ATTR ", 5) == 0) {
            scr_snap(name + 5, name[0] == 'A');
            continue;
        }
        if (memcmp(name, "MOD ", 4) == 0) {
            if (strcmp(name + 4, "CTRL") == 0)
                script_mods = MOD_CTRL;
            else if (strcmp(name + 4, "ALT") == 0)
                script_mods = MOD_ALT;
            else if (strcmp(name + 4, "BOTH") == 0)
                script_mods = MOD_CTRL | MOD_ALT;
            else if (strcmp(name + 4, "NONE") == 0)
                script_mods = 0;
            else
                die("not a modifier key in the script: ", name);
            if (key_idle)
                key_idle();
            continue;
        }
        if (memcmp(name, "WAIT ", 5) == 0) {
            if (!parse_num(name + 5, 3600, &n))
                die("not a number of seconds in the script: ", name);
            wait_seconds(n);
            continue;
        }
        if (memcmp(name, "IDLE ", 5) == 0) {
            if (!parse_num(name + 5, 60000u, &n))
                die("not a number of times in the script: ", name);
            while (n-- && key_idle)
                key_idle();
            continue;
        }
#ifdef FAULTS
        if (memcmp(name, "FAULT ", 6) == 0) {
            if (fault_arm(name + 6) < 0)
                die("unknown fault in the script: ", name);
            continue;
        }
        if (memcmp(name, "CALLS ", 6) == 0) {
            script_calls(name + 6);
            continue;
        }
#endif
        if (name[0] == '^' && name[1] && !name[2]) {
            c = ch_up(name[1]);
            return c == 'M' ? K_CTRL_M : K_CTRL(c);
        }
        if (name[0] == 'F' && name[1] >= '1' && name[1] <= '9') {
            c = name[1] - '0';
            if (name[2] == '0' && c == 1)
                c = 10;
            return K_EXT | (0x3A + c);
        }
        for (i = 0; i < sizeof key_names / sizeof key_names[0]; i++)
            if (strcmp(name, key_names[i].name) == 0)
                return key_names[i].key;
        die("unknown key name in the script: ", name);
    }
}

int key_get(void)
{
    union REGS r;

    crit_error = 0;
    if (script >= 0)
        return script_key();
    while (!key_pending())
        idle();
    r.h.ah = 0;
    int86(0x16, &r, &r);
    if (r.h.al == 0 || (r.h.al == 0xE0 && r.h.ah))
        return K_EXT | r.h.ah;
    if (r.h.al == 13 && r.h.ah == 0x32)
        return K_CTRL_M;
    return r.h.al;
}

/* The BIOS has a key when its buffer's head and tail differ. */
int key_pending(void)
{
    unsigned __far *bios = (unsigned __far *)MK_FP(0x40, 0x1A);

    if (script >= 0)
        return 0;
    return bios[0] != bios[1];
}

int key_break(void)
{
    return key_pending() && key_get() == K_ESC;
}

/* ------------------------------------------------------------------
 * prompts, in rows 22 to 24
 */

void prompt_clear(void)
{
    scr_fill(22, 0, A_LABEL, ' ', 240);
    dirty |= D_MENU;
}

int ask(const char *l1, const char *l2, const char *hint, const char *keys)
{
    int k;

    prompt_clear();
    scr_put(22, 1, A_PROMPT, l1, 78);
    scr_put(23, 1, A_NORMAL, l2, 78);
    scr_menu(24, hint);
    for (;;) {
        k = key_get();
        if (!keys || k == K_ESC)
            return 0;
        k = ch_up(k);
        if (k > ' ' && k < 0x100 && strchr(keys, k))
            return k;
    }
}

void notify(const char *l1, const char *l2)
{
    ask(l1, l2, " Press any key", (const char *)0);
}

int input(const char *prompt, char *buf, int max)
{
    int len = strlen(buf), pos = len, k;

    prompt_clear();
    scr_put(22, 1, A_PROMPT, prompt, 78);
    scr_menu(24, " ~ENTER~ accept   ~ESC~ cancel");
    for (;;) {
        scr_put(23, 1, A_INPUT, buf, max + 1);
        scr_cursor(23, 1 + pos);
        k = key_get();
        switch (k) {
        case K_ENTER:
        case K_ESC:
            scr_cursor(-1, 0);
            return k == K_ENTER;
        case K_LEFT:
            if (pos > 0)
                pos--;
            break;
        case K_RIGHT:
            if (pos < len)
                pos++;
            break;
        case K_HOME:
            pos = 0;
            break;
        case K_END:
            pos = len;
            break;
        case K_BS:
            if (pos == 0)
                break;
            pos--;
            /* fall through */
        case K_DEL:
            if (pos < len) {
                memmove(buf + pos, buf + pos + 1, len - pos);
                len--;
            }
            break;
        default:
            if (k >= ' ' && k < 0x100 && len < max) {
                memmove(buf + pos + 1, buf + pos, len - pos + 1);
                buf[pos++] = (char)k;
                len++;
            }
        }
    }
}
