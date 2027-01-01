/*
 * pdos_check.h - the counting CHECK of the area-B tests of extension D4a (test_pdos_*.c).  Each test
 * prints one last line "PASS|FAIL test_X: N checks, M failed" and returns 0 or 1.  The tests hold
 * only hand-written vectors and hashes; no DOS byte (extension prompt 2.3).
 */
#ifndef PDOS_CHECK_H
#define PDOS_CHECK_H

#include <stdio.h>

static int g_checks;
static int g_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        g_checks++;                                                                                \
        if (!(c)) {                                                                                \
            g_fail++;                                                                              \
            printf("FAIL: ");                                                                      \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

static inline int pdos_check_finish(const char *name)
{
    printf("%s %s: %d checks, %d failed\n", g_fail == 0 ? "PASS" : "FAIL", name, g_checks, g_fail);
    return g_fail == 0 ? 0 : 1;
}

#endif /* PDOS_CHECK_H */
