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

static void two(unsigned v, char *buf)
{
    buf[0] = (char)('0' + v / 10 % 10);
    buf[1] = (char)('0' + v % 10);
}

char *fmt_date(unsigned date, char *buf)
{
    unsigned year = 1980 + ((date >> 9) & 0x7f);

    two(year / 100, buf);
    two(year % 100, buf + 2);
    buf[4] = '-';
    two((date >> 5) & 15, buf + 5);
    buf[7] = '-';
    two(date & 31, buf + 8);
    buf[10] = 0;
    return buf;
}

char *fmt_time(unsigned time, char *buf)
{
    two((time >> 11) & 31, buf);
    buf[2] = ':';
    two((time >> 5) & 63, buf + 3);
    buf[5] = 0;
    return buf;
}

static void pair(char *p, unsigned v, unsigned pad)
{
    p[0] = (char)(v >= 10 ? '0' + v / 10 % 10 : pad);
    p[1] = (char)('0' + v % 10);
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

char *fmt_attr(unsigned attr, char *buf)
{
    buf[0] = (char)(attr & AT_RDONLY ? 'R' : '.');
    buf[1] = (char)(attr & AT_HIDDEN ? 'H' : '.');
    buf[2] = (char)(attr & AT_SYSTEM ? 'S' : '.');
    buf[3] = (char)(attr & AT_ARCH ? 'A' : '.');
    buf[4] = 0;
    return buf;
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
