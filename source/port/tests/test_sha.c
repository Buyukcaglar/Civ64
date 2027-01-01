/*
 * test_sha.c - SHA-256 of platform/w16 (phase 2): the FIPS 180-4 example vectors and the pinned
 * civ.exe of the data directory (x64-port-prompt.md 1; the gamedata copy was verified against
 * claude/docs/original-hashes-before.txt when it was made).
 *
 * Usage: test_sha <gamedata> <outdir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/sha256.h"
#include "headless/host_headless.h"

static int g_checks;
static int g_fail;

static void vec(const char *msg, size_t n, const char *expect)
{
    char hex[65];
    sha256_hex((const uint8_t *)msg, n, hex);
    g_checks++;
    if (strcmp(hex, expect) != 0) {
        g_fail++;
        printf("FAIL: sha256(%zu bytes) = %s, expected %s\n", n, hex, expect);
    }
}

int main(int argc, char **argv)
{
    char path[1024];
    uint8_t *data;
    uint32_t size;
    char hex[65];
    static char million[1000000];
    if (argc < 2) {
        fprintf(stderr, "usage: test_sha <gamedata> <outdir>\n");
        return 2;
    }
    vec("", 0u, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    vec("abc", 3u, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    vec("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56u,
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    memset(million, 'a', sizeof million);
    vec(million, sizeof million, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    snprintf(path, sizeof path, "%s/civ.exe", argv[1]);
    if (hh_read_file(path, &data, &size) != 0) {
        printf("FAIL: cannot read %s\n", path);
        return 1;
    }
    sha256_hex(data, size, hex);
    g_checks++;
    if (size != CIV_EXE_SIZE || strcmp(hex, CIV_EXE_SHA256) != 0) {
        g_fail++;
        printf("FAIL: civ.exe %u bytes, sha256 %s\n", (unsigned)size, hex);
    }
    free(data);
    printf("test_sha: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
