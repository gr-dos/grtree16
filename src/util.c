/* util.c - see util.h */

#include <string.h>
#include "util.h"

int ch_up(int c)
{
    return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
}

/* Spreads a name or pattern into 11 characters, blank padded. */
static void spread(const char *s, char *out, int pattern)
{
    int i = 0;

    memset(out, ' ', 11);
    while (*s && *s != '.' && i < 8) {
        if (*s == '*') {
            while (i < 8)
                out[i++] = '?';
            break;
        }
        out[i++] = (char)ch_up(*s++);
    }
    while (*s && *s != '.')
        s++;
    if (*s == '.') {
        s++;
        i = 8;
        while (*s && i < 11) {
            if (*s == '*') {
                while (i < 11)
                    out[i++] = '?';
                break;
            }
            out[i++] = (char)ch_up(*s++);
        }
    } else if (pattern) {
        out[8] = out[9] = out[10] = '?';
    }
}

int wild_match(const char *pattern, const char *name)
{
    char p[11], n[11];
    int i;

    spread(pattern, p, 1);
    spread(name, n, 0);
    for (i = 0; i < 11; i++)
        if (p[i] != '?' && p[i] != n[i])
            return 0;
    return 1;
}

char *fmt_num(unsigned long v, char *buf)
{
    char tmp[14];
    int n = 0, digits = 0, i = 0;

    do {
        if (digits && digits % 3 == 0)
            tmp[n++] = ',';
        tmp[n++] = (char)('0' + (int)(v % 10));
        v /= 10;
        digits++;
    } while (v);
    while (n)
        buf[i++] = tmp[--n];
    buf[i] = 0;
    return buf;
}

char *fmt_hex(unsigned long v, int digits, char *buf)
{
    int i;

    for (i = digits - 1; i >= 0; i--) {
        buf[i] = "0123456789ABCDEF"[(int)(v & 15)];
        v >>= 4;
    }
    buf[digits] = 0;
    return buf;
}

static void pair(char *p, unsigned v, unsigned pad)
{
    p[0] = (char)(v >= 10 ? '0' + v / 10 % 10 : pad);
    p[1] = (char)('0' + v % 10);
}

int clock_due(unsigned now, unsigned shown, unsigned polled)
{
    /* 16 bits, as the tick counts are, where unsigned is wider */
    unsigned since = (now - shown) & 0xFFFFu, idle = (now - polled) & 0xFFFFu;

    if (since < CLOCK_SECOND || !idle)
        return 0;
    if (since <= CLOCK_SECOND + CLOCK_LATE)
        return 1;
    return idle >= CLOCK_STALL;
}

char *fmt_clock(unsigned year, unsigned month, unsigned day,
                unsigned hour, unsigned min, unsigned sec, char *buf)
{
    unsigned h = hour % 12;

    pair(buf, month, '0');
    pair(buf + 3, day, '0');
    pair(buf + 6, year % 100, '0');
    pair(buf + 9, h ? h : 12, ' ');
    pair(buf + 12, min, '0');
    pair(buf + 15, sec, '0');
    buf[2] = buf[5] = '-';
    buf[8] = buf[17] = ' ';
    buf[11] = buf[14] = ':';
    buf[18] = (char)(hour % 24 < 12 ? 'a' : 'p');
    buf[19] = 'm';
    buf[20] = 0;
    return buf;
}

char *fmt_path(const char *path, unsigned width, char *buf)
{
    unsigned n = strlen(path);

    if (n <= width) {
        strcpy(buf, path);
    } else {
        memcpy(buf, path, 3);
        memcpy(buf + 3, "...", 3);
        strcpy(buf + 6, path + n - (width - 6));
    }
    return buf;
}

char *fmt_date(unsigned date, char *buf)
{
    pair(buf, (date >> 5) & 15, ' ');
    buf[2] = '-';
    pair(buf + 3, date & 31, '0');
    buf[5] = '-';
    pair(buf + 6, (80 + ((date >> 9) & 0x7f)) % 100, '0');
    buf[8] = 0;
    return buf;
}

char *fmt_time(unsigned time, char *buf)
{
    char all[CLOCK_LEN + 1];

    fmt_clock(0, 0, 0, (time >> 11) & 31, (time >> 5) & 63, (time & 31) * 2, all);
    strcpy(buf, all + 9);
    return buf;
}

char *fmt_attr(unsigned attr, char *buf)
{
    buf[0] = (char)(attr & AT_RDONLY ? 'r' : '.');
    buf[1] = (char)(attr & AT_ARCH ? 'a' : '.');
    buf[2] = (char)(attr & AT_SYSTEM ? 's' : '.');
    buf[3] = (char)(attr & AT_HIDDEN ? 'h' : '.');
    buf[4] = 0;
    return buf;
}

char *fmt_name(const char *name, unsigned attr, char *buf)
{
    const char *dot = strchr(name, '.');
    unsigned n = dot ? (unsigned)(dot - name) : strlen(name), i;

    memset(buf, ' ', 12);
    buf[12] = 0;
    if (n > 8)
        n = 8;
    memcpy(buf, name, n);
    buf[8] = '.';
    for (i = 0; dot && i < 3 && dot[1 + i]; i++)
        buf[9 + i] = dot[1 + i];
    if (attr & (AT_HIDDEN | AT_SYSTEM))
        for (i = 0; i < 12; i++)
            if (buf[i] >= 'A' && buf[i] <= 'Z')
                buf[i] = (char)(buf[i] + 32);
    return buf;
}

static char *plain(unsigned long v, char *buf)
{
    char tmp[11];
    int n = 0, i = 0;

    do {
        tmp[n++] = (char)('0' + (int)(v % 10));
        v /= 10;
    } while (v);
    while (n)
        buf[i++] = tmp[--n];
    buf[i] = 0;
    return buf;
}

char *fmt_fsize(unsigned long v, char *buf)
{
    unsigned n;

    if (v >= 100000000UL)
        return fmt_size(v, FSIZE_LEN, buf);
    n = strlen(fmt_num(v, buf));
    /* "1,234,567": without the first separator */
    if (n == FSIZE_LEN + 1)
        memmove(buf + 1, buf + 2, n - 1);
    else if (n > FSIZE_LEN)
        plain(v, buf);
    return buf;
}

char *fmt_size(unsigned long v, unsigned width, char *buf)
{
    if (strlen(fmt_num(v, buf)) <= width || strlen(plain(v, buf)) <= width)
        return buf;
    if (strlen(fmt_num(v >> 10, buf)) >= width)
        plain(v >> 10, buf);
    return strcat(buf, "K");
}

int is_binary(int c)
{
    return c == 0x7f ||
           (c < 0x20 && c != 8 && c != 9 && c != 10 && c != 12 && c != 13 &&
            c != 0x1a && c != 0x1b);
}

int parse_hex(const char *s, unsigned long *v)
{
    unsigned long r = 0;
    int n = 0, c;

    while (*s == ' ')
        s++;
    for (;; s++) {
        c = ch_up(*s);
        if (c >= '0' && c <= '9')
            c -= '0';
        else if (c >= 'A' && c <= 'F')
            c -= 'A' - 10;
        else
            break;
        if (++n > 8)
            return 0;
        r = (r << 4) | (unsigned long)c;
    }
    while (*s == ' ')
        s++;
    if (*s || !n)
        return 0;
    *v = r;
    return 1;
}

int parse_num(const char *s, unsigned max, unsigned *v)
{
    unsigned long n = 0;
    int digits = 0;

    for (; *s >= '0' && *s <= '9'; s++) {
        n = n * 10 + (unsigned long)(*s - '0');
        if (++digits > 5)
            return 0;
    }
    if (*s || !digits || n > max)
        return 0;
    *v = (unsigned)n;
    return 1;
}

int parse_attr(const char *s, unsigned *set, unsigned *clear)
{
    unsigned on = 0, off = 0, bit;
    int sign = 0, letters = 0;

    for (; *s; s++) {
        if (*s == ' ')
            continue;
        if (*s == '+' || *s == '-') {
            if (sign && !letters)
                return 0;
            sign = *s;
            letters = 0;
            continue;
        }
        switch (ch_up(*s)) {
        case 'R': bit = AT_RDONLY; break;
        case 'H': bit = AT_HIDDEN; break;
        case 'S': bit = AT_SYSTEM; break;
        case 'A': bit = AT_ARCH; break;
        default: return 0;
        }
        if (!sign)
            return 0;
        if (sign == '+')
            on |= bit;
        else
            off |= bit;
        letters++;
    }
    if (!letters || (on & off))
        return 0;
    *set = on;
    *clear = off;
    return 1;
}

int valid_name(const char *s)
{
    if (!*s || strlen(s) > 12)
        return 0;
    for (; *s; s++)
        if (strchr("\\/:*?\" <>|", *s))
            return 0;
    return 1;
}

int device_name(const char *s)
{
    static const char *const names[] = {
        "CON", "PRN", "AUX", "NUL", "CLOCK$", "COM", "LPT"
    };
    char base[9];
    unsigned n = 0, i;

    while (*s && *s != '.' && *s != ':') {
        if (n == 8)
            return 0;
        base[n++] = (char)ch_up(*s++);
    }
    /* DOS takes no notice of blanks at the end of the name */
    while (n && base[n - 1] == ' ')
        n--;
    base[n] = 0;
    for (i = 0; i < sizeof names / sizeof names[0]; i++) {
        unsigned l = strlen(names[i]);

        if (strncmp(base, names[i], l) != 0)
            continue;
        if (i < 5 ? n == l : n == l + 1 && base[l] >= '1' && base[l] <= '9')
            return 1;
    }
    return 0;
}
