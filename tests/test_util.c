/*
 * Host unit tests of src/util.c: wildcard matching, formats, and
 * parsing of what the user types.  Built and run by "make unit".
 */

#include <stdio.h>
#include <string.h>
#include "util.h"

static int pass, fail;

static void ok(int cond, const char *what, int line)
{
    if (cond) {
        pass++;
    } else {
        fail++;
        printf("FAIL: line %d: %s\n", line, what);
    }
}

#define OK(cond)       ok((cond), #cond, __LINE__)
#define STR(got, want) ok(strcmp((got), (want)) == 0, #got " is " want, __LINE__)

static void test_wild(void)
{
    OK(wild_match("*.*", "FOO.TXT"));
    OK(wild_match("*.*", "FOO"));
    OK(wild_match("*", "FOO.TXT"));
    OK(wild_match("*.TXT", "FOO.TXT"));
    OK(!wild_match("*.TXT", "FOO.DAT"));
    OK(!wild_match("*.TXT", "FOO"));
    OK(wild_match("*.txt", "FOO.TXT"));
    OK(wild_match("F*", "FOO.TXT"));
    OK(wild_match("F*", "F"));
    OK(!wild_match("F*", "GOO.TXT"));
    OK(wild_match("F*.T*", "FOO.TXT"));
    OK(!wild_match("F*.T*", "FOO.DAT"));
    /* ? is any character, or none at the end of a part */
    OK(wild_match("FO?.TXT", "FOO.TXT"));
    OK(wild_match("FO?.TXT", "FO.TXT"));
    OK(!wild_match("FO?.TXT", "FOOD.TXT"));
    OK(wild_match("????????.???", "A.B"));
    /* no wildcards: the name itself */
    OK(wild_match("FOO.TXT", "FOO.TXT"));
    OK(!wild_match("FOO.TXT", "FOO.TX"));
    OK(!wild_match("FOO.TXT", "FOOD.TXT"));
    /* no dot in the pattern: any extension */
    OK(wild_match("FOO", "FOO.TXT"));
    OK(wild_match("FOO", "FOO"));
    OK(!wild_match("FOO", "FOOD"));
    /* a dot and nothing: no extension */
    OK(wild_match("FOO.", "FOO"));
    OK(!wild_match("FOO.", "FOO.TXT"));
    /* what follows a * in its part is ignored, as DOS does */
    OK(wild_match("F*X.TXT", "FOO.TXT"));
    OK(wild_match("F20*", "F2000.DAT"));
    OK(!wild_match("F20*", "F2100.DAT"));
}

static void test_formats(void)
{
    char buf[32];

    STR(fmt_num(0, buf), "0");
    STR(fmt_num(999, buf), "999");
    STR(fmt_num(1000, buf), "1,000");
    STR(fmt_num(1234567, buf), "1,234,567");
    STR(fmt_num(4294967295UL, buf), "4,294,967,295");
    STR(fmt_hex(0, 8, buf), "00000000");
    STR(fmt_hex(0x12ABCUL, 8, buf), "00012ABC");
    STR(fmt_hex(0xFFFFFFFFUL, 8, buf), "FFFFFFFF");
    STR(fmt_hex(0x7A, 2, buf), "7A");
    /* 2026-12-02 17:26:10 */
    /* the file list's date and time, as XTreeGold has them */
    STR(fmt_date((46u << 9) | (12u << 5) | 2u, buf), "12-02-26");
    STR(fmt_date((13u << 9) | (2u << 5) | 12u, buf), " 2-12-93");
    STR(fmt_date((13u << 9) | (7u << 5) | 4u, buf), " 7-04-93");
    STR(fmt_date((1u << 5) | 1u, buf), " 1-01-80");
    STR(fmt_date((19u << 9) | (12u << 5) | 31u, buf), "12-31-99");
    STR(fmt_date((20u << 9) | (1u << 5) | 1u, buf), " 1-01-00");
    STR(fmt_date((127u << 9) | (12u << 5) | 31u, buf), "12-31-07");
    STR(fmt_time((17u << 11) | (26u << 5) | 5u, buf), " 5:26:10 pm");
    STR(fmt_time((10u << 11) | (19u << 5) | 2u, buf), "10:19:04 am");
    STR(fmt_time((18u << 11) | (35u << 5) | 18u, buf), " 6:35:36 pm");
    STR(fmt_time(0, buf), "12:00:00 am");
    STR(fmt_time((12u << 11), buf), "12:00:00 pm");
    STR(fmt_time((23u << 11) | (59u << 5) | 29u, buf), "11:59:58 pm");
    /* attributes: r, a, s, h, each alone and together */
    STR(fmt_attr(0, buf), "....");
    STR(fmt_attr(AT_RDONLY, buf), "r...");
    STR(fmt_attr(AT_ARCH, buf), ".a..");
    STR(fmt_attr(AT_SYSTEM, buf), "..s.");
    STR(fmt_attr(AT_HIDDEN, buf), "...h");
    STR(fmt_attr(AT_RDONLY | AT_ARCH, buf), "ra..");
    STR(fmt_attr(AT_SYSTEM | AT_HIDDEN, buf), "..sh");
    STR(fmt_attr(AT_RDONLY | AT_HIDDEN | AT_SYSTEM | AT_ARCH, buf), "rash");
    STR(fmt_attr(AT_SUBDIR, buf), "....");
    /* names in columns */
    STR(fmt_name("XTG_ZIP3.XTP", AT_ARCH, buf), "XTG_ZIP3.XTP");
    STR(fmt_name("XTLINK.COM", 0, buf), "XTLINK  .COM");
    STR(fmt_name("Z.CFG", 0, buf), "Z       .CFG");
    STR(fmt_name("Z.C", 0, buf), "Z       .C  ");
    STR(fmt_name("LONGNAME.EX", 0, buf), "LONGNAME.EX ");
    STR(fmt_name("NOEXT", 0, buf), "NOEXT   .   ");
    STR(fmt_name("LONGNAME", 0, buf), "LONGNAME.   ");
    STR(fmt_name("A.", 0, buf), "A       .   ");
    STR(fmt_name("~GRT000.$$$", 0, buf), "~GRT000 .$$$");
    STR(fmt_name("HID.TXT", AT_HIDDEN, buf), "hid     .txt");
    STR(fmt_name("SYS.TXT", AT_SYSTEM | AT_ARCH, buf), "sys     .txt");
    STR(fmt_name("RO.TXT", AT_RDONLY | AT_ARCH, buf), "RO      .TXT");
    /* sizes in a column */
    STR(fmt_size(0, 9, buf), "0");
    STR(fmt_size(15349, 9, buf), "15,349");
    STR(fmt_size(9999999UL, 9, buf), "9,999,999");
    STR(fmt_size(10000000UL, 9, buf), "10000000");
    STR(fmt_size(999999999UL, 9, buf), "999999999");
    STR(fmt_size(1000000000UL, 9, buf), "976,562K");
    STR(fmt_size(4294967295UL, 9, buf), "4194303K");
    STR(fmt_size(1234567UL, 8, buf), "1234567");
    STR(fmt_size(99999999UL, 8, buf), "99999999");
    STR(fmt_size(100000000UL, 8, buf), "97,656K");
    STR(fmt_size(4294967295UL, 8, buf), "4194303K");
    STR(fmt_size(999999999UL, 12, buf), "999,999,999");
    STR(fmt_size(4294967295UL, 12, buf), "4294967295");
    /* a file's size in the list: eight columns, tagged or not */
    STR(fmt_fsize(0, buf), "0");
    STR(fmt_fsize(999, buf), "999");
    STR(fmt_fsize(1000, buf), "1,000");
    STR(fmt_fsize(999999UL, buf), "999,999");
    STR(fmt_fsize(1000000UL, buf), "1000,000");
    STR(fmt_fsize(1234567UL, buf), "1234,567");
    STR(fmt_fsize(9999999UL, buf), "9999,999");
    STR(fmt_fsize(10000000UL, buf), "10000000");
    STR(fmt_fsize(12345678UL, buf), "12345678");
    STR(fmt_fsize(99999999UL, buf), "99999999");
    /* where XTreeGold has "########" */
    STR(fmt_fsize(100000000UL, buf), "97,656K");
    STR(fmt_fsize(999999999UL, buf), "976,562K");
    STR(fmt_fsize(1023999999UL, buf), "999,999K");
    STR(fmt_fsize(1024000000UL, buf), "1000000K");
    STR(fmt_fsize(4294967295UL, buf), "4194303K");
    {
        /* and never more than the eight */
        unsigned long v;

        for (v = 1; v < 0x80000000UL; v = v * 3 + 1)
            OK(strlen(fmt_fsize(v, buf)) <= FSIZE_LEN);
    }
}

static void test_clock(void)
{
    char b[CLOCK_LEN + 1];

    STR(fmt_clock(2026, 12, 3, 4, 39, 47, b), "12-03-26  4:39:47 am");
    OK(strlen(b) == CLOCK_LEN);
    /* a 12-hour clock: 12 comes before 1, in the morning and after noon */
    STR(fmt_clock(2026, 12, 3, 0, 0, 0, b), "12-03-26 12:00:00 am");
    STR(fmt_clock(2026, 12, 3, 0, 59, 59, b), "12-03-26 12:59:59 am");
    STR(fmt_clock(2026, 12, 3, 1, 0, 0, b), "12-03-26  1:00:00 am");
    STR(fmt_clock(2026, 12, 3, 9, 5, 7, b), "12-03-26  9:05:07 am");
    STR(fmt_clock(2026, 12, 3, 10, 0, 0, b), "12-03-26 10:00:00 am");
    STR(fmt_clock(2026, 12, 3, 11, 59, 59, b), "12-03-26 11:59:59 am");
    STR(fmt_clock(2026, 12, 3, 12, 0, 0, b), "12-03-26 12:00:00 pm");
    STR(fmt_clock(2026, 12, 3, 12, 59, 59, b), "12-03-26 12:59:59 pm");
    STR(fmt_clock(2026, 12, 3, 13, 0, 0, b), "12-03-26  1:00:00 pm");
    STR(fmt_clock(2026, 12, 3, 23, 59, 59, b), "12-03-26 11:59:59 pm");
    /* the date: two digits each, the year without its century */
    STR(fmt_clock(1980, 1, 1, 0, 0, 0, b), "01-01-80 12:00:00 am");
    STR(fmt_clock(1999, 12, 31, 23, 59, 59, b), "12-31-99 11:59:59 pm");
    STR(fmt_clock(2000, 1, 1, 0, 0, 0, b), "01-01-00 12:00:00 am");
    STR(fmt_clock(2099, 9, 30, 15, 4, 5, b), "09-30-99  3:04:05 pm");
}

static void test_path(void)
{
    char b[52];

    STR(fmt_path("C:\\", 51, b), "C:\\");
    STR(fmt_path("C:\\DOS", 6, b), "C:\\DOS");
    STR(fmt_path("C:\\ONE\\TWO", 10, b), "C:\\ONE\\TWO");
    /* one too long: the drive and root, three dots, and the end */
    STR(fmt_path("C:\\ONE\\TWO", 9, b), "C:\\...TWO");
    STR(fmt_path("C:\\ONE\\TWO\\THREE", 12, b), "C:\\...\\THREE");
    STR(fmt_path("C:\\ONE\\TWO\\THREE", 8, b), "C:\\...EE");
    OK(strlen(fmt_path("C:\\AAAAAAAA\\BBBBBBBB\\CCCCCCCC\\DDDDDDDD\\EEEEEEEE"
                       "\\FFFFFFFF\\GGGGGGGG", 51, b)) == 51);
    STR(b, "C:\\...\\CCCCCCCC\\DDDDDDDD\\EEEEEEEE\\FFFFFFFF\\GGGGGGGG");
}

static void test_clock_due(void)
{
    unsigned now;

    /* not within a second of the last change, whenever DOS was asked */
    for (now = 100; now < 118; now++) {
        OK(!clock_due(now, 100, 100));
        OK(!clock_due(now, 100, now - 1));
    }
    /* then at each tick while the second is due */
    for (now = 118; now <= 121; now++) {
        OK(clock_due(now, 100, 100));
        OK(clock_due(now, 100, now - 1));
        /* but once in a tick */
        OK(!clock_due(now, 100, now));
    }
    /* a clock that has stopped: every ninth tick from then on */
    OK(!clock_due(122, 100, 121));
    OK(!clock_due(129, 100, 121));
    OK(clock_due(130, 100, 121));
    OK(!clock_due(130, 100, 130));
    OK(!clock_due(138, 100, 130));
    OK(clock_due(139, 100, 130));
    OK(!clock_due(5000, 100, 4992));
    OK(clock_due(5000, 100, 4991));
    /* not looked at for a while: at once, and once */
    OK(clock_due(900, 100, 100));
    OK(!clock_due(900, 100, 900));
    /* the count wraps */
    OK(!clock_due(5, 65530u, 65530u));
    OK(clock_due(12, 65530u, 65530u));
    OK(clock_due(13, 65530u, 12));
    OK(!clock_due(13, 65530u, 13));
    OK(clock_due(3, 65000u, 65530u));
    OK(!clock_due(3, 65000u, 65531u));
}

static void test_is_binary(void)
{
    int c;

    /* what text has: printable ASCII, the characters above it, and the
     * controls text files use */
    for (c = 0x20; c < 0x7f; c++)
        OK(!is_binary(c));
    for (c = 0x80; c <= 0xff; c++)
        OK(!is_binary(c));
    OK(!is_binary('\b') && !is_binary('\t') && !is_binary('\n'));
    OK(!is_binary('\f') && !is_binary('\r'));
    OK(!is_binary(0x1a) && !is_binary(0x1b));
    /* and what it has not */
    OK(is_binary(0) && is_binary(1) && is_binary(7) && is_binary(11));
    OK(is_binary(14) && is_binary(0x19) && is_binary(0x1c) && is_binary(0x1f));
    OK(is_binary(0x7f));
}

static void test_parse_hex(void)
{
    unsigned long v = 99;

    OK(parse_hex("0", &v) && v == 0);
    OK(parse_hex("12345", &v) && v == 0x12345UL);
    OK(parse_hex("ffffffff", &v) && v == 0xFFFFFFFFUL);
    OK(parse_hex(" 1aB ", &v) && v == 0x1AB);
    v = 7;
    OK(!parse_hex("", &v) && v == 7);
    OK(!parse_hex("  ", &v));
    OK(!parse_hex("12g", &v));
    OK(!parse_hex("1 2", &v));
    OK(!parse_hex("123456789", &v));
    OK(!parse_hex("0x10", &v));
}

static void test_parse_num(void)
{
    unsigned v = 7;

    OK(parse_num("0", 63, &v) && v == 0);
    OK(parse_num("16", 63, &v) && v == 16);
    OK(parse_num("63", 63, &v) && v == 63);
    OK(parse_num("016", 63, &v) && v == 16);
    v = 7;
    OK(!parse_num("64", 63, &v) && v == 7);
    OK(!parse_num("", 63, &v));
    OK(!parse_num(" 1", 63, &v));
    OK(!parse_num("1 ", 63, &v));
    OK(!parse_num("-1", 63, &v));
    OK(!parse_num("1k", 63, &v));
    OK(!parse_num("65552", 63, &v));
    OK(!parse_num("000016", 63, &v));
    OK(parse_num("65535", 65535u, &v) && v == 65535u);
    OK(!parse_num("65536", 65535u, &v));
}

static void test_parse_attr(void)
{
    unsigned set = 99, clear = 99;

    /* the letters in any order, whatever order the prompt names */
    OK(parse_attr("+rash", &set, &clear) && clear == 0 &&
       set == (AT_RDONLY | AT_ARCH | AT_SYSTEM | AT_HIDDEN));
    OK(parse_attr("+hsar", &set, &clear) && clear == 0 &&
       set == (AT_RDONLY | AT_ARCH | AT_SYSTEM | AT_HIDDEN));
    OK(parse_attr("-h +a -s +r", &set, &clear) &&
       set == (AT_ARCH | AT_RDONLY) && clear == (AT_HIDDEN | AT_SYSTEM));
    OK(parse_attr("-sh+ra", &set, &clear) &&
       set == (AT_ARCH | AT_RDONLY) && clear == (AT_HIDDEN | AT_SYSTEM));
    OK(parse_attr("+R", &set, &clear) && set == AT_RDONLY && clear == 0);
    OK(parse_attr("-a", &set, &clear) && set == 0 && clear == AT_ARCH);
    OK(parse_attr("+r +h", &set, &clear) &&
       set == (AT_RDONLY | AT_HIDDEN) && clear == 0);
    OK(parse_attr("-a+s", &set, &clear) && set == AT_SYSTEM && clear == AT_ARCH);
    OK(parse_attr(" +rhs -a ", &set, &clear) &&
       set == (AT_RDONLY | AT_HIDDEN | AT_SYSTEM) && clear == AT_ARCH);
    set = clear = 5;
    OK(!parse_attr("", &set, &clear) && set == 5 && clear == 5);
    OK(!parse_attr("R", &set, &clear));
    OK(!parse_attr("+", &set, &clear));
    OK(!parse_attr("+-R", &set, &clear));
    OK(!parse_attr("+R -", &set, &clear));
    OK(!parse_attr("+X", &set, &clear));
    OK(!parse_attr("+D", &set, &clear));
    OK(!parse_attr("+R -R", &set, &clear));
    OK(!parse_attr("bogus", &set, &clear));
}

static void test_valid_name(void)
{
    OK(valid_name("FOO.TXT"));
    OK(valid_name("A"));
    OK(valid_name("12345678.123"));
    OK(!valid_name(""));
    OK(!valid_name("12345678.1234"));
    OK(!valid_name("A\\B"));
    OK(!valid_name("A/B"));
    OK(!valid_name("C:FOO"));
    OK(!valid_name("*.TXT"));
    OK(!valid_name("FO?"));
    OK(!valid_name("A B"));
    OK(ch_up('a') == 'A' && ch_up('z') == 'Z' && ch_up('A') == 'A' &&
       ch_up('1') == '1' && ch_up(0xE0) == 0xE0);
}

static void test_device_name(void)
{
    static const char *const yes[] = {
        "CON", "con", "PRN", "AUX", "NUL", "CLOCK$", "COM1", "COM4", "COM9",
        "LPT1", "LPT3", "LPT9", "NUL.TXT", "con.dat", "Aux.", "LPT1.DAT",
        "NUL:", "CON  ", "COM2 .X"
    };
    static const char *const no[] = {
        "", "CONS", "CO", "NULL", "NUL1", "COM", "COM0", "COM10", "LPT",
        "LPT0", "LPTA", "CLOCK", "XCON", "FILE.CON", "A.NUL", "CONFIG.SYS",
        "PRINTER.TXT", "AUXILIARY", "12345678.NUL"
    };
    unsigned i;

    for (i = 0; i < sizeof yes / sizeof yes[0]; i++)
        OK(device_name(yes[i]));
    for (i = 0; i < sizeof no / sizeof no[0]; i++)
        OK(!device_name(no[i]));
}

int main(void)
{
    test_wild();
    test_formats();
    test_clock();
    test_path();
    test_clock_due();
    test_is_binary();
    test_parse_hex();
    test_parse_num();
    test_parse_attr();
    test_valid_name();
    test_device_name();
    printf("%d passed, %d failed\n", pass, fail);
    return fail != 0;
}
