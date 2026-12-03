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

/* A DOS packed date as YYYY-MM-DD (11 bytes) and a packed time as
 * HH:MM (6 bytes).  Return buf. */
char *fmt_date(unsigned date, char *buf);
char *fmt_time(unsigned time, char *buf);

/* Attributes as four characters, R, H, S and A, or a dot for each one
 * not set (5 bytes).  Returns buf. */
char *fmt_attr(unsigned attr, char *buf);

/* A hexadecimal number of 1 to 8 digits, with blanks around it
 * allowed.  Returns 1 and stores it, or 0. */
int parse_hex(const char *s, unsigned long *v);

/* A decimal number of 1 to 5 digits, no greater than max.  Returns 1
 * and stores it, or 0. */
int parse_num(const char *s, unsigned max, unsigned *v);

/*
 * An attribute change such as "+R -A" or "+rh-s": a sign, then one or
 * more of R, H, S and A, repeated; blanks are ignored.  Returns 1 and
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
