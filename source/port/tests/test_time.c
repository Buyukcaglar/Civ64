/*
 * test_time.c - the run-time date/time functions of rt_time.c (getdate, gettime, time,
 * dostounix, tzset, __isDST) and atol (rt_num.c), with the headless back end's harness-set
 * date and time (phase 2).  The DGROUP image (timezone, daylight, tzname and its buffers,
 * the month tables, _ctype, environ, "TZ"/"EST"/"EDT") is loaded at run time from the data
 * directory's civ.exe.  Hand-written vectors: Unix times of known dates (computed independently
 * with Python's calendar.timegm), the US daylight-saving transition Sundays of 1986 (last
 * Sunday of April), 1987, 1991 and the leap year 1992 (first Sunday of April, last Sunday of
 * October), TZ strings (unset, PST8PDT, GMT0, CET-1CEST, malformed ones), atol's 16/32-bit
 * paths, and the call-model invariants (SP after the caller's drop; SI, DI, BP, DS preserved).
 *
 * Usage: test_time <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/gen/civ_layout.h"
#include "../platform/w16/dos.h"
#include "../platform/w16/host.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/vm.h"
#include "../rt/rt_api.h"
#include "headless/host_headless.h"

#define RA_TEST 0x7FF00010u

static int g_checks;
static int g_fail;
static uint16_t g_sel;          /* 0x400-byte buffer block */

#define CHECK(cond, ...)                                                                       \
    do {                                                                                      \
        g_checks++;                                                                           \
        if (!(cond)) {                                                                        \
            g_fail++;                                                                         \
            printf("FAIL line %d: ", __LINE__);                                               \
            printf(__VA_ARGS__);                                                              \
            printf("\n");                                                                     \
        }                                                                                     \
    } while (0)

typedef struct Regs {
    uint16_t sp, bp, si, di, ds;
} Regs;

static Regs save(void)
{
    Regs r;
    r.sp = cpu.sp;
    r.bp = cpu.bp;
    r.si = cpu.si;
    r.di = cpu.di;
    r.ds = cpu.ds;
    return r;
}

static void same_regs(Regs r, const char *what)
{
    CHECK(cpu.sp == r.sp && cpu.bp == r.bp && cpu.si == r.si && cpu.di == r.di && cpu.ds == r.ds,
          "%s: registers not preserved (sp %04X/%04X bp %04X/%04X si %04X/%04X di %04X/%04X)", what,
          cpu.sp, r.sp, cpu.bp, r.bp, cpu.si, r.si, cpu.di, r.di);
}

static vptr_t P(uint16_t off)
{
    return VM_PTR(g_sel, off);
}

static vptr_t put(uint16_t off, const char *s)
{
    mem_write_bytes(P(off), s, (uint32_t)strlen(s) + 1u);
    return P(off);
}

static int str_at(vptr_t p, const char *expect)
{
    char buf[64];
    uint32_t i;
    for (i = 0; i + 1u < sizeof buf; i++) {
        buf[i] = (char)mem_rd8(fp_add(p, i));
        if (buf[i] == '\0') {
            break;
        }
    }
    buf[i] = '\0';
    return strcmp(buf, expect) == 0;
}

/* environ = { "TZ=<tz>", NULL }, or NULL when tz is NULL */
static void set_tz(const char *tz)
{
    char e[64];
    if (tz == NULL) {
        mem_wr32(VA_environ, 0u);
        return;
    }
    snprintf(e, sizeof e, "TZ=%s", tz);
    mem_wr32(P(0x200u), put(0x100u, e));
    mem_wr32(P(0x204u), 0u);
    mem_wr32(VA_environ, P(0x200u));
}

static void set_clock(uint16_t year, uint8_t month, uint8_t day, uint8_t dow, uint8_t hour,
                      uint8_t minute, uint8_t second, uint8_t hund)
{
    HostDateTime t;
    t.year = year;
    t.month = month;
    t.day = day;
    t.dow = dow;
    t.hour = hour;
    t.minute = minute;
    t.second = second;
    t.hundredths = hund;
    hh_set_datetime(&t);
}

static int32_t g_timezone(void)
{
    return vm_s32(mem_rd32(VA_timezone));
}

static uint16_t g_daylight(void)
{
    return mem_rd16(VA_daylight);
}

static vptr_t tzname(int i)
{
    return mem_rd32(VA_tzname + 4u * (uint32_t)i);
}

/* ---- callers ----------------------------------------------------------------------------------- */
static void c_tzset(void)
{
    Regs r = save();
    rt_tzset(RA_TEST);
    same_regs(r, "tzset");
}

static void c_ptr1(void (*f)(uint32_t, vptr_t), vptr_t p, const char *what)
{
    Regs r = save();
    stk_push32(p);
    f(RA_TEST, p);
    stk_drop(4u);
    same_regs(r, what);
}

static int32_t c_time(vptr_t timer)
{
    Regs r = save();
    int32_t v;
    stk_push32(timer);
    v = rt_time(RA_TEST, timer);
    stk_drop(4u);
    same_regs(r, "time");
    CHECK((uint32_t)v == (((uint32_t)cpu.dx << 16) | cpu.ax), "time DX:AX");
    return v;
}

/* dostounix on a date/time written into the buffer block */
static int32_t c_dostounix(uint16_t year, uint8_t mon, uint8_t day, uint8_t hour, uint8_t min,
                           uint8_t sec)
{
    Regs r = save();
    int32_t v;
    mem_wr16(P(0x000u), year);
    mem_wr8(P(0x002u), day);
    mem_wr8(P(0x003u), mon);
    mem_wr8(P(0x010u), min);
    mem_wr8(P(0x011u), hour);
    mem_wr8(P(0x012u), 0u);
    mem_wr8(P(0x013u), sec);
    stk_push32(P(0x010u));
    stk_push32(P(0x000u));
    v = rt_dostounix(RA_TEST, P(0x000u), P(0x010u));
    stk_drop(8u);
    same_regs(r, "dostounix");
    CHECK((uint32_t)v == (((uint32_t)cpu.dx << 16) | cpu.ax), "dostounix DX:AX");
    return v;
}

/* __isDST is near pascal: the callee pops its 8 argument bytes */
static int16_t c_isdst(uint16_t hour, uint16_t yday, uint16_t month, uint16_t year)
{
    Regs r = save();
    int16_t v;
    stk_push16(hour);
    stk_push16(yday);
    stk_push16(month);
    stk_push16(year);
    v = rt___isDST(RA_TEST & 0xFFFFu, hour, yday, month, year);
    same_regs(r, "__isDST");
    CHECK((uint16_t)v == cpu.ax, "__isDST AX");
    return v;
}

static int32_t c_atol(const char *s)
{
    Regs r = save();
    vptr_t p = put(0x300u, s);
    uint16_t es = cpu.es;
    int32_t v;
    stk_push32(p);
    v = rt_atol(RA_TEST, p);
    stk_drop(4u);
    same_regs(r, "atol");
    CHECK(cpu.es == es, "atol restores ES");
    CHECK((uint32_t)v == (((uint32_t)cpu.dx << 16) | cpu.ax), "atol DX:AX");
    return v;
}

static int setup(const char *gamedata, const char *outdir)
{
    static NeFile ne;
    char path[1024];
    uint8_t *data;
    uint32_t size;
    uint16_t h;
    (void)outdir;
    snprintf(path, sizeof path, "%s/civ.exe", gamedata);
    if (hh_read_file(path, &data, &size) != 0) {
        printf("FAIL: cannot read %s\n", path);
        return -1;
    }
    vm_init();
    if (ne_parse(&ne, data, size) != 0 || ne_load(&ne) != 0) {
        printf("FAIL: NE load\n");
        free(data);
        return -1;
    }
    free(data);
    g_sel = vm_block_alloc(0x400u, 0x40u, &h);
    cpu.si = 0x5111u;
    cpu.di = 0xD111u;
    cpu.bp = 0xC000u;
    cpu.es = 0x1234u;
    dos_init();
    return 0;
}

int main(int argc, char **argv)
{
    int32_t v;
    if (argc < 3) {
        fprintf(stderr, "usage: test_time <gamedata> <outdir>\n");
        return 2;
    }
    if (setup(argv[1], argv[2]) != 0) {
        return 1;
    }
    printf("image: timezone %ld, daylight %u, tzname %08X %08X\n", (long)g_timezone(), g_daylight(),
           tzname(0), tzname(1));

    /* ---- getdate / gettime ---------------------------------------------------------------------- */
    set_clock(1991u, 7u, 4u, 4u, 13u, 45u, 30u, 12u);
    mem_write_bytes(P(0x020u), "\xAA\xAA\xAA\xAA\xAA", 5u);
    c_ptr1(rt_getdate, P(0x020u), "getdate");
    CHECK(mem_rd16(P(0x020u)) == 1991u && mem_rd8(P(0x022u)) == 4u && mem_rd8(P(0x023u)) == 7u &&
              mem_rd8(P(0x024u)) == 0xAAu,
          "struct date {1991, day 4, month 7}");
    c_ptr1(rt_gettime, P(0x020u), "gettime");
    CHECK(mem_rd8(P(0x020u)) == 45u && mem_rd8(P(0x021u)) == 13u && mem_rd8(P(0x022u)) == 12u &&
              mem_rd8(P(0x023u)) == 30u,
          "struct time {min 45, hour 13, hund 12, sec 30}");

    /* ---- tzset ------------------------------------------------------------------------------------- */
    set_tz(NULL);
    c_tzset();
    CHECK(g_timezone() == 18000 && g_daylight() == 1u && str_at(tzname(0), "EST") &&
              str_at(tzname(1), "EDT"),
          "no TZ: EST5EDT defaults (%ld %u)", (long)g_timezone(), g_daylight());
    set_tz("PST8PDT");
    c_tzset();
    CHECK(g_timezone() == 28800 && g_daylight() == 1u && str_at(tzname(0), "PST") &&
              str_at(tzname(1), "PDT"),
          "PST8PDT (%ld %u)", (long)g_timezone(), g_daylight());
    set_tz("GMT0");
    c_tzset();
    CHECK(g_timezone() == 0 && g_daylight() == 0u && str_at(tzname(0), "GMT") && str_at(tzname(1), ""),
          "GMT0 (%ld %u)", (long)g_timezone(), g_daylight());
    set_tz("CET-1CEST");
    c_tzset();
    CHECK(g_timezone() == -3600 && g_daylight() == 1u && str_at(tzname(0), "CET") &&
              str_at(tzname(1), "CES"),
          "CET-1CEST: the daylight name is cut to 3 letters (%ld %u)", (long)g_timezone(),
          g_daylight());
    set_tz("JST-9");
    c_tzset();
    CHECK(g_timezone() == -32400 && g_daylight() == 0u, "JST-9 (%ld %u)", (long)g_timezone(),
          g_daylight());
    set_tz("ABC+10XY");
    c_tzset();
    CHECK(g_timezone() == 36000 && g_daylight() == 0u, "a daylight name needs 3 letters (%ld %u)",
          (long)g_timezone(), g_daylight());
    set_tz("XY5");
    c_tzset();
    CHECK(g_timezone() == 18000 && g_daylight() == 1u && str_at(tzname(0), "EST"), "too short: defaults");
    set_tz("E1T5");
    c_tzset();
    CHECK(g_timezone() == 18000 && str_at(tzname(1), "EDT"), "TZ[1] not a letter: defaults");
    set_tz("ABC+X");
    c_tzset();
    CHECK(g_timezone() == 18000, "a sign without a digit: defaults");

    /* ---- __isDST: transition Sundays (0-based day of the year, month 0) ------------------------ */
    CHECK(c_isdst(1u, 96u, 0u, 21u) == 0 && c_isdst(2u, 96u, 0u, 21u) == 1, "1991-04-07 01h/02h");
    CHECK(c_isdst(23u, 95u, 0u, 21u) == 0, "1991-04-06");
    CHECK(c_isdst(12u, 184u, 0u, 21u) == 1, "1991-07-04");
    CHECK(c_isdst(1u, 299u, 0u, 21u) == 1 && c_isdst(2u, 299u, 0u, 21u) == 0, "1991-10-27 01h/02h");
    CHECK(c_isdst(0u, 300u, 0u, 21u) == 0 && c_isdst(23u, 298u, 0u, 21u) == 1, "around 1991-10-27");
    CHECK(c_isdst(12u, 14u, 0u, 21u) == 0 && c_isdst(12u, 360u, 0u, 21u) == 0, "January, December");
    CHECK(c_isdst(2u, 116u, 0u, 16u) == 1 && c_isdst(23u, 115u, 0u, 16u) == 0, "1986: last Sunday of April");
    CHECK(c_isdst(12u, 96u, 0u, 16u) == 0, "1986-04-07 is still standard time");
    CHECK(c_isdst(2u, 94u, 0u, 17u) == 1 && c_isdst(1u, 94u, 0u, 17u) == 0, "1987-04-05");
    CHECK(c_isdst(2u, 95u, 0u, 22u) == 1 && c_isdst(23u, 94u, 0u, 22u) == 0, "leap 1992-04-05");
    CHECK(c_isdst(1u, 298u, 0u, 22u) == 1 && c_isdst(2u, 298u, 0u, 22u) == 0, "leap 1992-10-25");
    CHECK(c_isdst(12u, 4u, 7u, 21u) == 1 && c_isdst(12u, 4u, 3u, 21u) == 0, "month given: July, March");

    /* ---- dostounix and time ------------------------------------------------------------------------ */
    set_tz(NULL);
    v = c_dostounix(1992u, 1u, 1u, 12u, 0u, 0u);
    CHECK(v == 694285200, "1992-01-01 12:00 EST = %ld", (long)v);
    v = c_dostounix(1991u, 7u, 4u, 12u, 0u, 0u);
    CHECK(v == 678643200, "1991-07-04 12:00 EDT = %ld", (long)v);
    v = c_dostounix(1991u, 7u, 4u, 13u, 45u, 30u);
    CHECK(v == 678649530, "1991-07-04 13:45:30 EDT = %ld", (long)v);
    set_tz("GMT0");
    v = c_dostounix(1992u, 1u, 1u, 12u, 0u, 0u);
    CHECK(v == 694267200, "1992-01-01 12:00 GMT = %ld", (long)v);
    set_tz(NULL);
    set_clock(1992u, 1u, 1u, 3u, 12u, 0u, 0u, 0u);
    mem_wr32(P(0x030u), 0xAAAAAAAAu);
    v = c_time(P(0x030u));
    CHECK(v == 694285200 && mem_rd32(P(0x030u)) == 694285200u, "time(&t) at 1992-01-01 12:00 EST");
    set_clock(1991u, 7u, 4u, 4u, 13u, 45u, 30u, 12u);
    CHECK(c_time(0u) == 678649530, "time(NULL) at 1991-07-04 13:45:30 EDT");

    /* ---- atol --------------------------------------------------------------------------------------- */
    CHECK(c_atol("  -123") == -123, "atol -123");
    CHECK(c_atol("+42x") == 42, "atol +42x");
    CHECK(c_atol("\t\n 7") == 7, "atol skips tab/newline/space");
    CHECK(c_atol("65535") == 65535, "atol 65535 (16-bit path)");
    CHECK(c_atol("65536") == 65536, "atol 65536 (switches to 32 bits)");
    CHECK(c_atol("70000") == 70000, "atol 70000");
    CHECK(c_atol("2147483647") == 2147483647, "atol INT32_MAX");
    CHECK(c_atol("-2147483648") == (-2147483647 - 1), "atol INT32_MIN");
    CHECK(c_atol("4294967297") == 1, "atol wraps silently");
    CHECK(c_atol("") == 0 && c_atol("abc") == 0 && c_atol("-") == 0, "atol of no digits");

    dos_shutdown();
    vm_shutdown();
    printf("test_time: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
