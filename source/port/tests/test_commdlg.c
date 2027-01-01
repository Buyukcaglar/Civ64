/*
 * test_commdlg.c - COMMDLG GetOpenFileName / GetSaveFileName / CommDlgExtendedError
 * (platform/w16/commdlg.c) with the headless back end's answer queue, in a fresh data
 * directory <outdir>/commdlg.  Hand-written vectors: the game's two OPENFILENAME setups
 * (Open: Flags 0x180C, Save As: Flags 0x806, lpstrDefExt "sav", nMaxFile 0x80), the written
 * path C:\CIV\NAME.EXT with nFileOffset 7 and nFileExtension, the default extension, upper
 * case, OFN_FILEMUSTEXIST asking again, an invalid name asking again, cancel (error 0), the
 * wrong structure size (CDERR_STRUCTSIZE), a short buffer (FNERR_BUFFERTOOSMALL with the needed
 * size in the first word), lpstrFileTitle, and the overwrite prompt.
 *
 * Usage: test_commdlg <gamedata> <outdir>
 */
#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/vm.h"
#include "../platform/w16/w16_api.h"
#include "headless/host_headless.h"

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
    char buf[200];
    uint32_t i;
    for (i = 0; i + 1u < sizeof buf; i++) {
        buf[i] = (char)mem_rd8(fp_add(p, i));
        if (buf[i] == '\0') {
            break;
        }
    }
    buf[i] = '\0';
    if (strcmp(buf, expect) != 0) {
        printf("  (have \"%s\", want \"%s\")\n", buf, expect);
        return 0;
    }
    return 1;
}

/* the game's OPENFILENAME at P(0x100): ChooseFileToOpen (save 0) or ChooseFileToSave (save 1) */
static vptr_t ofn(int save, uint32_t size, uint32_t max_file, vptr_t file_title)
{
    vptr_t o = P(0x100u);
    uint32_t i;
    for (i = 0; i < 0x48u; i++) {
        mem_wr8(fp_add(o, i), 0u);
    }
    mem_wr32(o, size);                                       /* lStructSize */
    mem_wr16(fp_add(o, 4u), 0x2004u);                        /* hwndOwner */
    mem_wr32(fp_add(o, 8u), put(0x000u, "Game Files (*.sav)"));   /* lpstrFilter (text only) */
    mem_wr32(fp_add(o, 20u), 1u);                            /* nFilterIndex */
    mem_wr32(fp_add(o, 24u), P(0x200u));                     /* lpstrFile */
    mem_wr32(fp_add(o, 28u), max_file);                      /* nMaxFile */
    mem_wr32(fp_add(o, 32u), file_title);                    /* lpstrFileTitle */
    mem_wr32(fp_add(o, 36u), file_title != 0u ? 13u : 0u);   /* nMaxFileTitle */
    mem_wr32(fp_add(o, 40u), save ? put(0x080u, "C:\\CIV\\") : 0u);   /* lpstrInitialDir */
    mem_wr32(fp_add(o, 44u), put(0x0A0u, save ? "Save Game As..." : "Select a File"));
    mem_wr32(fp_add(o, 48u), save ? 0x806u : 0x180Cu);       /* Flags */
    mem_wr32(fp_add(o, 56u), put(0x0C0u, "sav"));            /* lpstrDefExt */
    put(0x200u, save ? "CIVIL0.SAV" : "");                   /* the shared buffer's old text */
    return o;
}

static uint16_t w(vptr_t o, uint32_t off)
{
    return mem_rd16(fp_add(o, off));
}

int main(int argc, char **argv)
{
    char dir[1024];
    uint16_t h;
    vptr_t o;
    int fid;
    if (argc < 3) {
        fprintf(stderr, "usage: test_commdlg <gamedata> <outdir>\n");
        return 2;
    }
    vm_init();
    g_sel = vm_block_alloc(0x400u, 0x40u, &h);
    snprintf(dir, sizeof dir, "%s/commdlg", argv[2]);
    (void)_mkdir(dir);
    hh_set_datadir(dir);
    host_file_delete("NEW.SAV");
    host_file_delete("OK.SV");
    fid = host_file_open("GAME1.SAV", HOST_OPEN_WRITE, 1, 1);
    CHECK(fid >= 0, "create GAME1.SAV");
    if (fid >= 0) {
        host_file_close(fid);
    }

    /* Open: a name without extension gets ".SAV", upper case */
    hh_push_file_answer("game1");
    o = ofn(0, 0x48u, 0x80u, 0u);
    CHECK(w16_GetOpenFileName(o) == 1, "Open game1 -> TRUE");
    CHECK(str_at(P(0x200u), "C:\\CIV\\GAME1.SAV"), "lpstrFile is the virtual DOS path");
    CHECK(w(o, 52u) == 7u && w(o, 54u) == 13u, "nFileOffset 7, nFileExtension 13: %u %u",
          w(o, 52u), w(o, 54u));
    CHECK(w16_CommDlgExtendedError() == 0u, "no error");

    /* Open: OFN_FILEMUSTEXIST refuses a missing file and asks again; lpstrFileTitle */
    hh_push_file_answer("MISSING.SAV");
    hh_push_file_answer("GAME1.SAV");
    o = ofn(0, 0x48u, 0x80u, P(0x300u));
    CHECK(w16_GetOpenFileName(o) == 1, "Open MISSING then GAME1 -> TRUE");
    CHECK(str_at(P(0x200u), "C:\\CIV\\GAME1.SAV"), "the second answer is taken");
    CHECK(str_at(P(0x300u), "GAME1.SAV"), "lpstrFileTitle is the name");

    /* Open: cancel */
    hh_push_file_answer("");
    o = ofn(0, 0x48u, 0x80u, 0u);
    CHECK(w16_GetOpenFileName(o) == 0 && w16_CommDlgExtendedError() == 0u, "cancel: FALSE, 0");

    /* Open: wrong structure size; the queue is not consulted */
    o = ofn(0, 0x40u, 0x80u, 0u);
    CHECK(w16_GetOpenFileName(o) == 0 && w16_CommDlgExtendedError() == 0x0001u,
          "lStructSize 0x40: CDERR_STRUCTSIZE");

    /* Save As: a new name, an invalid name asks again, an explicit extension is kept */
    hh_push_file_answer("new");
    o = ofn(1, 0x48u, 0x80u, 0u);
    CHECK(w16_GetSaveFileName(o) == 1, "Save new -> TRUE");
    CHECK(str_at(P(0x200u), "C:\\CIV\\NEW.SAV"), "the default extension is added");
    hh_push_file_answer("toolongname.sav");
    hh_push_file_answer("ok.sv");
    o = ofn(1, 0x48u, 0x80u, 0u);
    CHECK(w16_GetSaveFileName(o) == 1, "Save toolongname then ok.sv -> TRUE");
    CHECK(str_at(P(0x200u), "C:\\CIV\\OK.SV") && w(o, 54u) == 10u, "OK.SV, extension at 10: %u",
          w(o, 54u));

    /* Save As over an existing file: the headless overwrite prompt replaces */
    hh_push_file_answer("GAME1");
    o = ofn(1, 0x48u, 0x80u, 0u);
    CHECK(w16_GetSaveFileName(o) == 1 && str_at(P(0x200u), "C:\\CIV\\GAME1.SAV"),
          "overwrite of GAME1.SAV confirmed");

    /* a buffer too small for the path: FNERR_BUFFERTOOSMALL, the needed size in the first word */
    hh_push_file_answer("GAME1.SAV");
    o = ofn(0, 0x48u, 10u, 0u);
    CHECK(w16_GetOpenFileName(o) == 0 && w16_CommDlgExtendedError() == 0x3003u,
          "nMaxFile 10: FNERR_BUFFERTOOSMALL");
    CHECK(mem_rd16(P(0x200u)) == 17u, "needed size 17: %u", mem_rd16(P(0x200u)));

    /* no answer left: cancelled */
    o = ofn(0, 0x48u, 0x80u, 0u);
    CHECK(w16_GetOpenFileName(o) == 0 && w16_CommDlgExtendedError() == 0u, "empty queue: cancel");

    printf("test_commdlg: %s (%d checks, %d failures)\n", g_fail ? "FAIL" : "PASS", g_checks,
           g_fail);
    return g_fail ? 1 : 0;
}
