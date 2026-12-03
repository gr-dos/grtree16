/*
 * util.h - the parts of GR-Tree that need no DOS: wildcard matching,
 * number, date and attribute formats, and parsing of what the user
 * types.  Built for DOS with the rest, and on the host by the unit
 * tests (tests/test_util.c).
 */

#ifndef UTIL_H
#define UTIL_H

/* DOS file attributes */
#define AT_RDONLY 0x01
#define AT_HIDDEN 0x02
#define AT_SYSTEM 0x04
#define AT_SUBDIR 0x10
#define AT_ARCH   0x20

/* ASCII upper case */
int ch_up(int c);

/*
 * Whether the 8.3 name matches the DOS wildcard pattern, as DOS
 * matches them: both are spread into 8 + 3 characters, * fills the
 * rest of its part with ?, and ? matches any character or none.  A
 * pattern without a dot matches any extension, as DIR's does.  Case
 * is ignored.
 */
int wild_match(const char *pattern, const char *name);

/* v in decimal with thousands separators: 1,234,567.  Returns buf,
 * which needs 14 bytes. */
char *fmt_num(unsigned long v, char *buf);

/* v as exactly `digits` upper-case hexadecimal digits.  Returns buf. */
char *fmt_hex(unsigned long v, int digits, char *buf);

/* Whether the header's clock should ask DOS the time now.  The three
 * are counts of timer ticks (18.2 a second) that wrap at 65,536: now,
 * when the time shown last changed, and when DOS was last asked.
 *
 * Not within a second of the change; then once a tick for
 * CLOCK_LATE ticks, in which the next second comes; and if it has not
 * come by then, because the clock has stopped or was set back, once
 * every CLOCK_STALL ticks.  Never twice in a tick.  (When the count
 * wraps with the clock stopped, an hour on, DOS is not asked for one
 * second.) */
#define CLOCK_SECOND 18
#define CLOCK_LATE   3
#define CLOCK_STALL  9
int clock_due(unsigned now, unsigned shown, unsigned polled);

/* A date and a time of day as the header shows them, MM-DD-YY and a
 * 12-hour clock: "12-03-26  4:39:47 am" (21 bytes).  The hour, 0 to
 * 23, takes two columns; 0 is 12 am and 12 is 12 pm.  Returns buf. */
#define CLOCK_LEN 20
char *fmt_clock(unsigned year, unsigned month, unsigned day,
                unsigned hour, unsigned min, unsigned sec, char *buf);

/* The path in at most `width` characters, 8 or more: one that is
 * longer keeps its drive and root and its end, with "..." between
 * them, as in C:\...\LONG\PATH (width + 1 bytes).  Returns buf. */
char *fmt_path(const char *path, unsigned width, char *buf);

/* A DOS packed date and time as the file list shows them, in
 * XTreeGold's manner: " 2-12-93", the month without a zero before it
 * (9 bytes), and "10:19:04 am", the hour likewise (12 bytes).  Return
 * buf. */
char *fmt_date(unsigned date, char *buf);
char *fmt_time(unsigned time, char *buf);

/* Attributes as four characters in XTreeGold's order, r, a, s and h,
 * or a dot for each one not set (5 bytes).  Returns buf. */
char *fmt_attr(unsigned attr, char *buf);

/* A file's name in columns, the extensions under each other: the stem
 * in 8, a dot, the extension in 3, as in "Z       .CFG" and, with no
 * extension, "NOEXT   .   " (13 bytes).  The name of a hidden or
 * system file is put in lower case, as XTreeGold shows it.  Returns
 * buf. */
char *fmt_name(const char *name, unsigned attr, char *buf);

/* v in at most `width` characters, 8 or more: with thousands
 * separators if they fit, else its digits alone, else in units of 1024
 * with a K after them (14 bytes).  Returns buf. */
char *fmt_size(unsigned long v, unsigned width, char *buf);

/* A file's size in the file list's eight columns, as XTreeGold 3.01
 * shows it up to 99,999,999 bytes: "999,999", then "1234,567" with
 * the one separator eight columns have room for, then "12345678".
 * XTreeGold shows a larger size as "########"; here it is in units of
 * 1024 with a K, "97,656K" and from 1,024,000,000 bytes "1000000K"
 * (14 bytes).  Returns buf. */
#define FSIZE_LEN 8
char *fmt_fsize(unsigned long v, char *buf);

/* Whether a byte with this value is not found in text: a control
 * character other than backspace, tab, line feed, form feed, carriage
 * return, the end-of-file mark (1Ah) and escape, which ANSI sequences
 * begin with.  Characters from 80h up are text: accented letters and
 * line-drawing characters. */
int is_binary(int c);

/* A hexadecimal number of 1 to 8 digits, with blanks around it
 * allowed.  Returns 1 and stores it, or 0. */
int parse_hex(const char *s, unsigned long *v);

/* A decimal number of 1 to 5 digits, no greater than max.  Returns 1
 * and stores it, or 0. */
int parse_num(const char *s, unsigned max, unsigned *v);

/*
 * An attribute change such as "+R -A" or "+rh-s": a sign, then one or
 * more of R, A, S and H in any order, repeated; blanks are ignored.  Returns 1 and
 * stores the attributes to set and to clear, or 0 if the text is not
 * one, is empty, or sets and clears the same attribute.
 */
int parse_attr(const char *s, unsigned *set, unsigned *clear);

/* Whether s can be the name of one file or directory: not empty, at
 * most 12 characters, and no path separator, drive colon, wildcard or
 * blank. */
int valid_name(const char *s);

/* Whether DOS takes the file name, without its directory, as a
 * device whatever directory or extension it is given with: CON, PRN,
 * AUX, NUL, CLOCK$, COM1 to COM9 and LPT1 to LPT9, as in NUL.TXT. */
int device_name(const char *s);

#endif
