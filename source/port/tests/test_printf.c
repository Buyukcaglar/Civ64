/*
 * test_printf.c - sprintf / __vprinter tests (phase 2).  The image is loaded from the data
 * directory's civ.exe at run time (the character-class table g_printfCharClass and "(null)"
 * come from DGROUP); the expected strings are hand-derived from the listing of 1000:19D8, among
 * them the Borland-specific results ('%+u' keeps the sign, '%.0d' of 0 prints nothing, an
 * invalid specification copies the rest of the format and stops).
 *
 * Usage: test_printf <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../core/gen/civ_layout.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/vm.h"
#include "../rt/rt_api.h"
#include "headless/host_headless.h"

#define RA_TEST 0x7FF00010u

static int g_checks;
static int g_fail;
static uint16_t g_sel;
static NeFile g_ne;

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

static vptr_t P(uint16_t off)
{
    return VM_PTR(g_sel, off);
}

static vptr_t put(uint16_t off, const char *s)
{
    mem_write_bytes(P(off), s, (uint32_t)strlen(s) + 1u);
    return P(off);
}

#define OUT_OFF 0x400u
#define FMT_OFF 0x100u

/* sprintf(out, fmt, words...): the words are the argument list as it lies on the stack (the
 * first word at the lowest address) */
static void pf(const char *fmt, int nwords, const uint16_t *words, const char *expect, int line)
{
    char buf[300];
    int i;
    int16_t r;
    uint16_t sp = cpu.sp;
    uint16_t si = cpu.si;
    uint16_t di = cpu.di;
    uint16_t bpv = cpu.bp;
    mem_fill(P(OUT_OFF), 0xEEu, 0x200u);
    put(FMT_OFF, fmt);
    for (i = nwords - 1; i >= 0; i--) {
        stk_push16(words[i]);
    }
    stk_push32(P(FMT_OFF));
    stk_push32(P(OUT_OFF));
    r = rt_sprintf(RA_TEST, P(OUT_OFF), P(FMT_OFF));
    stk_drop((uint16_t)(8u + 2u * (unsigned)nwords));
    mem_read_bytes(P(OUT_OFF), buf, 299u);
    buf[299] = 0;
    g_checks++;
    if (strcmp(buf, expect) != 0 || r != (int16_t)strlen(expect) || cpu.sp != sp || cpu.si != si ||
        cpu.di != di || cpu.bp != bpv) {
        g_fail++;
        printf("FAIL line %d: sprintf(\"%s\") = \"%s\" (%d), expected \"%s\" (%d); sp %04X/%04X\n",
               line, fmt, buf, r, expect, (int)strlen(expect), cpu.sp, sp);
    }
}

#define PF0(f, e) pf((f), 0, NULL, (e), __LINE__)
#define PF(f, e, ...)                                                                          \
    do {                                                                                      \
        static const uint16_t w_[] = {__VA_ARGS__};                                           \
        pf((f), (int)(sizeof w_ / sizeof w_[0]), w_, (e), __LINE__);                          \
    } while (0)

int main(int argc, char **argv)
{
    uint8_t *data;
    uint32_t size;
    char path[1024];
    uint16_t h;
    if (argc < 2) {
        fprintf(stderr, "usage: test_printf <gamedata> <outdir>\n");
        return 2;
    }
    snprintf(path, sizeof path, "%s/civ.exe", argv[1]);
    if (hh_read_file(path, &data, &size) != 0 || ne_parse(&g_ne, data, size) != 0) {
        fprintf(stderr, "cannot load %s\n", path);
        return 2;
    }
    vm_init();
    if (ne_load(&g_ne) != 0) {
        fprintf(stderr, "ne_load failed\n");
        return 2;
    }
    g_sel = vm_block_alloc(0x800u, 0x40u, &h);
    cpu.si = 0x5111u;
    cpu.di = 0xD111u;
    cpu.bp = 0xC000u;

    PF0("Hello", "Hello");
    PF0("", "");
    PF("%d", "123", 123);
    PF("%d", "-5", (uint16_t)-5);
    PF("%d", "0", 0);
    PF("%i", "-32768", 0x8000u);
    PF("%5d", "   42", 42);
    PF("%-5d|", "42   |", 42);
    PF("%05d", "00042", 42);
    PF("%05d", "-0042", (uint16_t)-42);
    PF("%+d", "+5", 5);
    PF("% d", " 5", 5);
    PF("% +d", "+5", 5);
    PF("%+ d", "+5", 5);
    PF("%+05d", "+0005", 5);
    PF("%-+5d|", "-3   |", (uint16_t)-3);
    PF("%5.3d", "  007", 7);
    PF("%.0d", "", 0);
    PF("%.3d", "-005", (uint16_t)-5);
    PF("%x", "ff", 255);
    PF("%X", "FF", 255);
    PF("%#x", "0xff", 255);
    PF("%#X", "0XFF", 255);
    PF("%#6x|", "  0xff|", 255);
    PF("%#06x", "0x00ff", 255);
    PF("%#x", "0", 0);
    PF("%o", "10", 8);
    PF("%#o", "010", 8);
    PF("%u", "65535", 65535);
    PF("%u", "65535", (uint16_t)-1);
    PF("%+u", "+5", 5);
    PF("%ld", "100000", 0x86A0u, 0x0001u);
    PF("%ld", "-100000", 0x7960u, 0xFFFEu);
    PF("%lx", "deadbeef", 0xBEEFu, 0xDEADu);
    PF("%lu", "4294967295", 0xFFFFu, 0xFFFFu);
    PF("%c", "A", 'A');
    PF("%3c", "  A", 'A');
    PF("%-3c|", "A  |", 'A');
    PF0("%%", "%");
    PF0("100%%", "100%");
    PF("%*d", "   7", 4, 7);
    PF("%*d|", "7   |", (uint16_t)-4, 7);
    PF("%.*d", "007", 3, 7);
    PF("%p", "1234:5678", 0x5678u, 0x1234u);
    PF("%Np", "5678", 0x5678u);
    PF0("%y rest %d", "%y rest %d");
    PF0("%5%", "%5%");
    PF0("abc%", "abc%");
    PF("%d %d %d", "1 -2 3", 1, (uint16_t)-2, 3);
    PF("%hd", "-1", 0xFFFFu);
    PF("%3d|%-3d|", "  1|2  |", 1, 2);

    /* strings: far by default, NULL prints "(null)" from DGROUP */
    put(0x10u, "abc");
    put(0x20u, "ab");
    {
        /* the segment word of the far pointers is the test block's selector */
        uint16_t w[6];
        w[0] = 0x10u;
        w[1] = g_sel;
        pf("%s", 2, w, "abc", __LINE__);
        w[0] = 0x20u;
        pf("%5s", 2, w, "   ab", __LINE__);
        pf("%-5s|", 2, w, "ab   |", __LINE__);
        w[0] = 0x10u;
        pf("%.2s", 2, w, "ab", __LINE__);
        pf("[%s]", 2, w, "[abc]", __LINE__);
        w[0] = 0u;
        w[1] = 0u;
        pf("%s", 2, w, "(null)", __LINE__);
        w[0] = 0x10u;
        w[1] = g_sel;
        w[2] = 0x20u;
        w[3] = g_sel;
        pf("%s-%s", 4, w, "abc-ab", __LINE__);
        /* %n through a far pointer: characters written so far */
        w[0] = 0x30u;
        w[1] = g_sel;
        mem_wr16(P(0x30u), 0xFFFFu);
        pf("abc%n!", 2, w, "abc!", __LINE__);
        CHECK(mem_rd16(P(0x30u)) == 3u, "%%n stored %u", (unsigned)mem_rd16(P(0x30u)));
    }

    /* outputs longer than the 80-byte chunk */
    {
        char expect[201];
        memset(expect, ' ', 99);
        expect[99] = '1';
        expect[100] = 0;
        PF("%100d", expect, 1);
        memset(expect, 'x', 200);
        expect[200] = 0;
        {
            char fmt[201];
            memcpy(fmt, expect, 201);
            pf(fmt, 0, NULL, expect, __LINE__);
        }
    }

    vm_shutdown();
    free(data);
    printf("test_printf: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
