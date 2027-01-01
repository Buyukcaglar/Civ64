/*
 * civ64_start.c - the start-up checks of civ64.exe (phase 6; civ64_start.h).
 *
 *   civ64.exe [--data <dir|zip>] [--dos-data <dir|zip|none>] [--amiga-data <dir|zip|none>] [--atari-data <dir|zip|none>] [--graphics-mod <dir|zip>] [--modern-pack <dir|zip>] [--fullscreen] [--window <W>x<H>]
 *             [--scale auto|<k>] [--scale-mode integer|fit] [--filter nearest|sharp|smooth|scalenx]
 *             [--aspect square|4:3|gameplay|both] [--timing classic|host] [--dump-frames <dir>]
 *             [--dump-presented <dir>] [--graphics windows|dos|dos-ega|dos-pc98|amiga|atarist|snes|modern|custom] [--zoom default|-7..+7]
 *             [--windowless 0|1] [--crt 0|1] [--multi-instance]
 *
 * (prompt 4 item 10; extension 5.11; --multi-instance and the single-instance start: extension SI,
 * civ64_start.h).  The command line overrides; the presentation choices the
 * player makes are remembered in %LOCALAPPDATA%\civ64\civ64.cfg (civ64_cfg.h; the extension's
 * Settings-file grant) and the game's files are found as civ64_locate.h describes.  Each failure
 * is a port-level failure: its cause, named in `err`, goes into a message box and civ64 exits with
 * a non-zero code (civ64_main.c).
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../platform/w16/host.h"
#include "../platform/w16/sha256.h"
#include "../platform/w16/w16_int.h"
#include "../platform/win32/host_win32.h"
#include "../present/dos/pdos_seq.h"
#include "../present/dos/pdos_scn_slots.h"       /* FORUM-63 (state63): a saved game's header (civ64_state.inc) */
#include "../platform/w16/w16_obs.h"             /* FORUM-63 (state63): w16q_host_slept_us */
#include "../present/profile.h"
#include "../present/scale.h"
#include "../res/zip.h"
#include "civ64_cfg.h"
#include "civ64_start.h"
#include "../present/dosx/pdosx_route.h"            /* MODERN-52: the DOS profile's instances (after the DOS headers) */

static const char g_usage[] =
    "Usage: civ64 [--data <dir|zip>] [--dos-data <dir|zip|none>] [--amiga-data <dir|zip|none>] [--atari-data <dir|zip|none>] [--music-sfx <dir|zip|none>] [--graphics-mod <dir|zip>] [--modern-pack <dir|zip>] [--mod-kit <dir>] [--fullscreen] "
    "[--window <W>x<H>] "
    "[--scale auto|1..8] [--scale-mode integer|fit] [--filter nearest|sharp|smooth|scalenx] "
    "[--aspect square|4:3|gameplay|both] [--timing classic|host] [--dump-frames <dir>] [--dump-presented <dir>] "
    "[--graphics windows|dos|dos-ega|dos-pc98|amiga|atarist|snes|modern|custom] [--zoom default|-7..+7] [--windowless 0|1] [--crt 0|1] "
    "[--multi-instance]";

/* a wide path in a message (Windows-1252, best fit) */
static void narrow(const wchar_t *w, char *out, size_t n)
{
    if (n == 0u) {
        return;
    }
    if (WideCharToMultiByte(1252, 0, w, -1, out, (int)n, NULL, NULL) == 0) {
        out[0] = '\0';
    }
    out[n - 1u] = '\0';
}

static int fail(char *err, size_t n, const char *text, const wchar_t *path)
{
    char p[CIV64_PATH * 2];
    narrow(path != NULL ? path : L"", p, sizeof p);
    snprintf(err, n, text, p);
    return -1;
}

static int copy_arg(wchar_t *dst, const wchar_t *src)
{
    size_t len = wcslen(src);
    if (len == 0u || len >= CIV64_PATH) {
        return -1;
    }
    memcpy(dst, src, (len + 1u) * sizeof(wchar_t));
    return 0;
}

int civ64_parse_args(int argc, wchar_t **argv, Civ64Options *o, char *err, size_t n)
{
    int i;
    memset(o, 0, sizeof *o);
    o->timing = W16_TIMING_CLASSIC;
    o->policy = -1;
    o->filter = -1;
    o->aspect = -1;
    o->graphics = -1;
    o->dos_ega = -1;                           /* OPT-GFX-EGA-07 */
    o->windowless = -1;                        /* extension WL */
    o->crt = -1;                               /* extension CRT */
    for (i = 1; i < argc; i++) {
        const wchar_t *a = argv[i];
        const wchar_t *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (wcscmp(a, L"--fullscreen") == 0) { /* the options without a value */
            o->fullscreen = 1;
            continue;
        }
        if (wcscmp(a, CIV64_SI_SWITCH) == 0) { /* extension SI: the automated tests' starts */
            o->multi_instance = 1;
            continue;
        }
        if (v == NULL) {                       /* every other option takes a value */
            snprintf(err, n, "%s", g_usage);
            return -1;
        }
        if (wcscmp(a, L"--data") == 0) {
            if (copy_arg(o->data, v) != 0) {
                return fail(err, n, "The --data directory name is empty or too long.", NULL);
            }
        } else if (wcscmp(a, L"--dos-data") == 0) {
            if (copy_arg(o->dos_data, v) != 0) {
                return fail(err, n, "The --dos-data name is empty or too long.", NULL);
            }
        } else if (wcscmp(a, L"--amiga-data") == 0) {
            if (copy_arg(o->amiga_data, v) != 0)
                return fail(err, n, "The --amiga-data directory name is empty or too long.", NULL);
        } else if (wcscmp(a, L"--atari-data") == 0) {
            if (copy_arg(o->atari_data, v) != 0)
                return fail(err, n, "The --atari-data directory name is empty or too long.", NULL);
        } else if (wcscmp(a, L"--music-sfx") == 0) {   /* extension AMS (docs/ext-AMS-record.md) */
            if (copy_arg(o->music, v) != 0) {
                return fail(err, n, "The --music-sfx name is empty or too long.", NULL);
            }
        } else if (wcscmp(a, L"--graphics-mod") == 0) {   /* MOD-04 (docs/graphics-mods-record.md) */
            if (copy_arg(o->graphics_mod, v) != 0) {
                return fail(err, n, "The --graphics-mod name is empty or too long.", NULL);
            }
        } else if (wcscmp(a, L"--modern-pack") == 0) {   /* MODERN-03c (docs/modern-pack-format.md) */
            if (copy_arg(o->modern_pack, v) != 0) {
                return fail(err, n, "The --modern-pack name is empty or too long.", NULL);
            }
        } else if (wcscmp(a, L"--mod-kit") == 0) {   /* MODERN-57 (docs/ext-MODKIT-record.md) */
            if (copy_arg(o->mod_kit, v) != 0) {
                return fail(err, n, "The --mod-kit folder name is empty or too long.", NULL);
            }
        } else if (wcscmp(a, L"--dump-frames") == 0) {
            if (copy_arg(o->dump, v) != 0) {
                return fail(err, n, "The --dump-frames directory name is empty or too long.", NULL);
            }
        } else if (wcscmp(a, L"--dump-presented") == 0) {
            if (copy_arg(o->dump_presented, v) != 0) {
                return fail(err, n, "The --dump-presented directory name is empty or too long.",
                            NULL);
            }
        } else if (wcscmp(a, L"--scale") == 0) {
            if (wcscmp(v, L"auto") == 0) {
                o->scale = 0;
            } else if (v[0] >= L'1' && v[0] <= L'8' && v[1] == L'\0') {
                o->scale = (int)(v[0] - L'0');
            } else {
                return fail(err, n, "--scale takes auto or a whole number from 1 to 8.", NULL);
            }
        } else if (wcscmp(a, L"--scale-mode") == 0) {
            o->policy = wcscmp(v, L"integer") == 0 ? PRESENT_INTEGER
                        : wcscmp(v, L"fit") == 0   ? PRESENT_FIT
                                                   : -2;
            if (o->policy == -2) {
                return fail(err, n, "--scale-mode takes integer or fit.", NULL);
            }
        } else if (wcscmp(a, L"--filter") == 0) {
            o->filter = wcscmp(v, L"nearest") == 0   ? PRESENT_NEAREST
                        : wcscmp(v, L"sharp") == 0   ? PRESENT_SHARP
                        : wcscmp(v, L"smooth") == 0  ? PRESENT_SMOOTH    /* FILTER-65 */
                        : wcscmp(v, L"scalenx") == 0 ? PRESENT_SCALENX
                                                     : -2;
            if (o->filter == -2) {
                return fail(err, n, "--filter takes nearest, sharp, smooth or scalenx.", NULL);
            }
        } else if (wcscmp(a, L"--aspect") == 0) {
            /* extension A43: gameplay and both add the DOS gameplay item (scale.h PRESENT_ASPECT_PLAY) */
            o->aspect = wcscmp(v, L"square") == 0     ? PRESENT_SQUARE
                        : wcscmp(v, L"4:3") == 0      ? PRESENT_ASPECT_4_3
                        : wcscmp(v, L"gameplay") == 0 ? PRESENT_ASPECT_PLAY
                        : wcscmp(v, L"both") == 0     ? (PRESENT_ASPECT_4_3 | PRESENT_ASPECT_PLAY)
                                                      : -2;
            if (o->aspect == -2) {
                return fail(err, n, "--aspect takes square, 4:3, gameplay or both.", NULL);
            }
        } else if (wcscmp(a, L"--graphics") == 0) {   /* extension D3 (draft A 11) */
            o->graphics = wcscmp(v, L"windows") == 0 ? PRESENT_PROFILE_WINDOWS
                          : wcscmp(v, L"dos") == 0   ? PRESENT_PROFILE_DOS
                          : wcscmp(v, L"dos-ega") == 0 ? PRESENT_PROFILE_DOS   /* OPT-GFX-EGA-07: its EGA driver */
                          : wcscmp(v, L"dos-pc98") == 0 ? PRESENT_PROFILE_DOS  /* OPT-GFX-PC98-03: its PC-98 driver */
                          : wcscmp(v, L"amiga") == 0 ? PRESENT_PROFILE_AMIGA
                          : wcscmp(v, L"atarist") == 0 ? PRESENT_PROFILE_ATARI_ST
                          : wcscmp(v, L"snes") == 0 ? PRESENT_PROFILE_SNES   /* OPT-GFX-SNES-02 */
                          : wcscmp(v, L"modern") == 0 ? PRESENT_PROFILE_MODERN   /* MODERN-03c */
                          : wcscmp(v, L"custom") == 0 ? CIV64_GRAPHICS_CUSTOM    /* CUSTOM-03 */
                                                     : -2;
            if (o->graphics == -2) {
                return fail(err, n, "--graphics takes windows, dos, dos-ega, dos-pc98, amiga, atarist, snes, modern or custom.",
                            NULL);
            }
            o->dos_ega = o->graphics != PRESENT_PROFILE_DOS ? -1 : wcscmp(v, L"dos-pc98") == 0 ? 2 :
                                                                   wcscmp(v, L"dos-ega") == 0;
        } else if (wcscmp(a, L"--zoom") == 0) {   /* extension M (draft D 13, C1) */
            /* the levels -7..+7 (unit ZF, the user's request of 2026-12-22): a sign and one digit */
            o->zoom = wcscmp(v, L"default") == 0 || wcscmp(v, L"0") == 0 ? 0
                      : (v[0] == L'-' || v[0] == L'+') && v[1] >= L'1' && v[1] <= L'7' && v[2] == L'\0'
                          ? (v[0] == L'-' ? -(int)(v[1] - L'0') : (int)(v[1] - L'0'))
                          : -99;
            if (o->zoom == -99) {
                return fail(err, n, "--zoom takes default, 0, -7 to -1 (half size at -7) or +1 to +7 (double at +7).", NULL);
            }
            o->zoom_given = 1;
        } else if (wcscmp(a, L"--crt") == 0) {   /* extension CRT (docs/ext-CRT-record.md) */
            o->crt = wcscmp(v, L"1") == 0 ? 1 : wcscmp(v, L"0") == 0 ? 0 : -2;
            if (o->crt == -2) {
                return fail(err, n, "--crt takes 0 or 1.", NULL);
            }
        } else if (wcscmp(a, L"--windowless") == 0) {   /* extension WL (docs/ext-WL-record.md) */
            o->windowless = wcscmp(v, L"1") == 0 ? 1 : wcscmp(v, L"0") == 0 ? 0 : -2;
            if (o->windowless == -2) {
                return fail(err, n, "--windowless takes 0 or 1.", NULL);
            }
        } else if (wcscmp(a, L"--window") == 0) {
            int w = 0;
            int h = 0;
            wchar_t extra = L'\0';
            if (swscanf(v, L"%dx%d%lc", &w, &h, &extra) != 2 || w < 640 || h < 480 || w > 16384 ||
                h > 16384) {
                return fail(err, n,
                            "--window takes the client size WxH, at least 640x480 (for example "
                            "1920x1080).",
                            NULL);
            }
            o->window_w = w;
            o->window_h = h;
        } else if (wcscmp(a, L"--state-load") == 0) {   /* FORUM-63 (state63): internal (civ64_state.h) */
            if (v[0] < L'1' || v[0] > L'5' || v[1] != L'\0') {
                return fail(err, n, "--state-load takes a slot from 1 to 5.", NULL);
            }
            o->state_load = (int)(v[0] - L'0');
        } else if (wcscmp(a, L"--state-from") == 0) {   /* FORUM-63 (state63): internal */
            o->state_from = wcstoul(v, NULL, 10);
        } else if (wcscmp(a, L"--timing") == 0) {
            if (wcscmp(v, L"host") == 0) {
                o->timing = W16_TIMING_HOST;
            } else if (wcscmp(v, L"classic") == 0) {
                o->timing = W16_TIMING_CLASSIC;
            } else {
                return fail(err, n, "--timing takes classic or host.", NULL);
            }
        } else {
            snprintf(err, n, "%s", g_usage);
            return -1;
        }
        i++;
    }
    if (o->window_w > 0 && o->scale > 0) {
        return fail(err, n, "--window and --scale cannot be combined: both set the first size.",
                    NULL);
    }
    return 0;
}

/* extension UX2; extension UX3: the key aspect_4_3, the default 4:3 again (civ64_start.h) */
int civ64_start_aspect(const Civ64Options *o, const struct Civ64Cfg *c)
{
    if (o != NULL && o->aspect >= 0) {
        return o->aspect;
    }
    /* extension A43: the gameplay item's key aspect_play_4_3, off unless "1" */
    return (c != NULL && civ64_cfg_aspect(c) == 0 ? PRESENT_SQUARE : PRESENT_ASPECT_4_3) |
           (c != NULL && civ64_cfg_aspect_play(c) == 1 ? PRESENT_ASPECT_PLAY : PRESENT_SQUARE);
}

int civ64_start_graphics(const Civ64Options *o, const struct Civ64Cfg *c)
{
    const wchar_t *v = c != NULL ? civ64_cfg_get(c, "graphics") : NULL;
    if (o != NULL && o->graphics >= 0) {
        return o->graphics;
    }
    return v != NULL && wcscmp(v, L"custom") == 0 ? CIV64_GRAPHICS_CUSTOM :    /* CUSTOM-03 */
           v != NULL && wcscmp(v, L"modern") == 0 ? PRESENT_PROFILE_MODERN :   /* MODERN-03c */
           v != NULL && wcscmp(v, L"snes") == 0 ? PRESENT_PROFILE_SNES :
           v != NULL && wcscmp(v, L"atarist") == 0 ? PRESENT_PROFILE_ATARI_ST :
           v != NULL && wcscmp(v, L"amiga") == 0 ? PRESENT_PROFILE_AMIGA :
           v != NULL && (wcscmp(v, L"dos") == 0 || wcscmp(v, L"dos-ega") == 0 || wcscmp(v, L"dos-pc98") == 0)
               ? PRESENT_PROFILE_DOS
               : PRESENT_PROFILE_WINDOWS;
}

int civ64_start_dos_ega(const Civ64Options *o, const struct Civ64Cfg *c)
{
    const wchar_t *v = c != NULL ? civ64_cfg_get(c, "graphics") : NULL;
    const wchar_t *d = c != NULL ? civ64_cfg_get(c, "dos_graphics") : NULL;
    if (o != NULL && o->dos_ega >= 0) {
        return o->dos_ega;
    }
    if (v != NULL && wcscmp(v, L"dos-ega") == 0) {
        return 1;
    }
    if (v != NULL && wcscmp(v, L"dos-pc98") == 0) {
        return 2;                              /* OPT-GFX-PC98-03 */
    }
    if (v != NULL && wcscmp(v, L"dos") == 0) {
        return 0;
    }
    return d != NULL && wcscmp(d, L"pc98") == 0 ? 2 : d != NULL && wcscmp(d, L"ega") == 0;
}

int civ64_open_data(const wchar_t *dir, wchar_t full[CIV64_PATH], uint8_t **data, uint32_t *size,
                    char *err, size_t n)
{
    wchar_t p[CIV64_PATH + 16];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    DWORD attr;
    LARGE_INTEGER s;
    DWORD got = 0;
    uint8_t *buf;
    char sha[65];
    DWORD len;
    *data = NULL;
    *size = 0u;
    len = GetFullPathNameW(dir, CIV64_PATH, full, NULL);
    if (len == 0u || len >= CIV64_PATH) {
        return fail(err, n, "The data directory name is not valid or too long: %s", dir);
    }
    while (len > 3u && (full[len - 1u] == L'\\' || full[len - 1u] == L'/')) {
        full[--len] = L'\0';                   /* no trailing separator (C:\ keeps its own) */
    }
    if (hw_refused_dir(full)) {
        return fail(err, n,
                    "The data directory %s is refused: civ64 never runs in the original game "
                    "directory (original\\CIVWIN). Copy the game's files to another directory and "
                    "pass it with --data.",
                    full);
    }
    attr = GetFileAttributesW(full);
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY) == 0u) {
        return fail(err, n, "The data directory %s does not exist.", full);
    }
    {
        /* the same refusal for the directory a junction, symbolic link or substituted drive leads to
         * (phase 8 audit A5): the final path of an opened handle (\\?\ form) */
        wchar_t fin[CIV64_PATH];
        DWORD fl = 0u;
        HANDLE d = CreateFileW(full, 0u, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                               OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
        if (d != INVALID_HANDLE_VALUE) {
            fl = GetFinalPathNameByHandleW(d, fin, CIV64_PATH, FILE_NAME_NORMALIZED);
            CloseHandle(d);
        }
        if (fl == 0u || fl >= CIV64_PATH) {
            return fail(err, n, "The data directory %s cannot be opened.", full);
        }
        if (hw_refused_dir(fin)) {
            return fail(err, n,
                        "The data directory leads to %s and is refused: civ64 never runs in the "
                        "original game directory (original\\CIVWIN). Copy the game's files to "
                        "another directory and pass it with --data.",
                        fin);
        }
    }
    swprintf(p, sizeof p / sizeof p[0], L"%s\\*", full);
    h = FindFirstFileW(p, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return fail(err, n, "The data directory %s cannot be read.", full);
    }
    FindClose(h);
    if (hw_set_datadir(full) != 0) {
        return fail(err, n, "The data directory name is too long: %s", full);
    }
    swprintf(p, sizeof p / sizeof p[0], L"%s\\civ.exe", full);
    h = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                    NULL);
    if (h == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        if (e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND) {
            return fail(err, n,
                        "The data directory %s has no civ.exe. civ64 needs your own copy of "
                        "Civilization for Windows (the pinned civ.exe and its data files).",
                        full);
        }
        return fail(err, n, "civ.exe in %s cannot be read.", full);
    }
    if (!GetFileSizeEx(h, &s) || s.QuadPart != (LONGLONG)CIV_EXE_SIZE) {
        CloseHandle(h);
        return fail(err, n,
                    "civ.exe in %s is not the pinned version (its size is not 832,512 bytes).",
                    full);
    }
    buf = (uint8_t *)malloc(CIV_EXE_SIZE);
    if (buf == NULL || !ReadFile(h, buf, CIV_EXE_SIZE, &got, NULL) || got != CIV_EXE_SIZE) {
        CloseHandle(h);
        free(buf);
        return fail(err, n, "civ.exe in %s cannot be read.", full);
    }
    CloseHandle(h);
    sha256_hex(buf, CIV_EXE_SIZE, sha);
    if (strcmp(sha, CIV_EXE_SHA256) != 0) {
        free(buf);
        return fail(err, n, "civ.exe in %s is not the pinned version (its SHA-256 differs).",
                    full);
    }
    *data = buf;
    *size = CIV_EXE_SIZE;
    return 0;
}

int civ64_open_data_zip(const wchar_t *from, const uint8_t *zip, uint32_t zip_size, uint8_t **data, uint32_t *size,
                        char *err, size_t n)
{
    ZipArchive z;
    char zerr[600];
    char sha[65];
    uint8_t *buf;
    int e;
    *data = NULL;
    *size = 0u;
    if (zip_open(&z, zip, zip_size, zerr, sizeof zerr) != 0) {
        return fail(err, n, "The ZIP file %s cannot be used.", from);
    }
    e = zip_find_base(&z, "civ.exe", NULL);
    if (e < 0 || z.entries[e].usize != CIV_EXE_SIZE) {
        zip_close(&z);
        return fail(err, n, "The ZIP file %s does not hold the pinned civ.exe.", from);
    }
    buf = (uint8_t *)malloc(CIV_EXE_SIZE);
    if (buf == NULL || zip_extract(&z, (uint32_t)e, buf, zerr, sizeof zerr) != 0) {
        zip_close(&z);
        free(buf);
        return fail(err, n, "civ.exe in %s cannot be read.", from);
    }
    zip_close(&z);
    sha256_hex(buf, CIV_EXE_SIZE, sha);
    if (strcmp(sha, CIV_EXE_SHA256) != 0) {
        free(buf);
        return fail(err, n, "civ.exe in %s is not the pinned version (its SHA-256 differs).", from);
    }
    if (hw_set_datazip(zip, zip_size) != 0) {
        free(buf);
        return fail(err, n, "The ZIP file %s cannot be used.", from);
    }
    *data = buf;
    *size = CIV_EXE_SIZE;
    return 0;
}

int civ64_open_saves(const wchar_t *dir, char *err, size_t n)
{
    if (hw_set_savedir(dir) != 0) {
        return fail(err, n, "The save folder name is too long: %s", dir);
    }
    return 0;
}

int civ64_open_dump(const wchar_t *dir, char *err, size_t n)
{
    wchar_t full[CIV64_PATH];
    DWORD len = GetFullPathNameW(dir, CIV64_PATH, full, NULL);
    if (len == 0u || len >= CIV64_PATH) {
        return fail(err, n, "The --dump-frames directory name is not valid or too long: %s", dir);
    }
    if (hw_set_dump_dir(full) != 0) {
        return fail(err, n, "The --dump-frames directory %s does not exist.", full);
    }
    return 0;
}

int civ64_check_fonts(char *err, size_t n)
{
    uint32_t size = 0u;
    if (host_system_font(&size) == NULL) {
        return fail(err, n,
                    "The VGA system font (Fonts\\vgasys.fon in the Windows directory) cannot be "
                    "read.",
                    NULL);
    }
    return 0;
}

void civ64_present_defaults(void)
{
    /* extension D4b4 (the user's direction of 2026-10-15): the Birth auto-continue is on in civ64 */
    pdos_seq_set_autocontinue(1);
    /* extension BS3 (BRIEF-bs.md D6): the Birth synchronisation is on in civ64; with the DOS profile
     * registered (its store open) the Windows Birth's store opens here, after obs_init and before the
     * core starts; without it (no DOS files, a refused store) the Windows Birth plays natively */
    (void)present_birth_sync(1, NULL);
}

/* ---- extension SI (begin): the single-instance start (civ64_start.h) ------------------------------ */

/* civ64's lock, unique to civ64 (its name and a fixed GUID): "Local\" + this is the mutex, + ".owner"
 * the published block */
#define CIV64_SI_NAME L"civ64.single-instance.{9C2D6E41-7A35-4F08-B1E6-2D84C0F3A957}"
#define CIV64_SI_MAGIC 0x53343643u             /* "C64S" */
/* the game's refusal in its DGROUP (WinMain 1008:0077 push offset 0056h, 1008:007B push offset 0076h) */
#define CIV64_SI_TEXT_OFF 0x0056u
#define CIV64_SI_CAPTION_OFF 0x0076u

/* the published block: written by the holder only, after it took the lock */
typedef struct SiBlock {
    volatile uint32_t magic;                   /* CIV64_SI_MAGIC once pid and created are written */
    uint32_t pid;
    uint64_t created;                          /* the holder's creation time (a reused id is not it) */
    volatile uint32_t texts;                   /* CIV64_SI_MAGIC once text and caption are written */
    char text[CIV64_SI_TEXT];                  /* the game's refusal text and caption (Windows-1252) */
    char caption[CIV64_SI_CAPTION];
} SiBlock;

void civ64_si_text(const wchar_t *path, wchar_t *out, size_t n)
{
    wchar_t dir[CIV64_SI_PATH];
    const wchar_t *slash;
    size_t len;
    if (n == 0u) {
        return;
    }
    path = path != NULL ? path : L"";
    slash = wcsrchr(path, L'\\');
    len = slash != NULL ? (size_t)(slash - path) : wcslen(path);
    if (len >= CIV64_SI_PATH) {
        len = CIV64_SI_PATH - 1u;
    }
    if (len == 2u && path[1] == L':' && slash != NULL) {
        len = 3u;                              /* a drive's root keeps its backslash: C:\ */
    }
    memcpy(dir, path, len * sizeof(wchar_t));
    dir[len] = L'\0';
    (void)swprintf(out, n,
                   L"civ64 is already running from another folder:\n\n%ls\n\n"
                   L"Close that civ64 before starting this copy. After OK, the running civ64 "
                   L"comes to the front.",
                   dir);
    out[n - 1u] = L'\0';
}

int civ64_single_instance(int exempt, const Civ64SiOps *ops)
{
    static Civ64SiHolder h;
    static wchar_t text[CIV64_SI_PATH + 256];
    unsigned waited = 0u;
    int same = -1;                             /* the holder's program: -1 unknown yet, 1 this one, 0 another */
    int told = 0;
    void *win = NULL;
    if (exempt || ops == NULL) {
        return CIV64_SI_RUN;                   /* --multi-instance: the lock is neither taken nor read */
    }
    for (;;) {
        int known;
        int visible = 0;
        if (ops->acquire(ops->ctx) != 0) {
            return CIV64_SI_RUN;               /* the first start (or the holder ended), or no lock */
        }
        memset(&h, 0, sizeof h);
        known = ops->owner(ops->ctx, &h);
        if (known != 0 && !told) {
            if (same < 0) {
                same = known == 1 ? ops->same_program(ops->ctx, h.path) != 0 : 1;   /* unknown: no folder */
            }
            if (!same) {
                civ64_si_text(h.path, text, sizeof text / sizeof text[0]);
                ops->tell(ops->ctx, text, HOST_CAPTIONW, MB_OK | MB_ICONINFORMATION);
                told = 1;
                continue;                      /* the lock again: that civ64 may be closed now */
            }
            if (h.text[0] != L'\0') {
                ops->tell(ops->ctx, h.text, h.caption, MB_OK | MB_ICONHAND);   /* the game's own box */
                told = 1;
                continue;
            }
        }
        win = NULL;
        if (known != 0) {
            win = ops->find(ops->ctx, h.pid, &visible);
            if (win != NULL && visible && told) {
                break;
            }
        }
        if (waited >= ops->wait_ms) {
            break;                             /* in time no box (no texts) or no visible window */
        }
        ops->sleep(ops->ctx, ops->step_ms);
        waited += ops->step_ms;
    }
    if (win != NULL) {
        ops->activate(ops->ctx, win);
    }
    return CIV64_SI_EXIT;
}

/* a zero-terminated string at DGROUP:off, at most n bytes with its zero: 0, or -1 */
static int dgroup_string(uint16_t off, char *out, size_t n)
{
    size_t i;
    for (i = 0u; i < n; i++) {
        out[i] = (char)mem_rd8(DSTR(off + i));
        if (out[i] == '\0') {
            return i > 0u ? 0 : -1;
        }
    }
    out[n - 1u] = '\0';
    return -1;
}

int civ64_si_game_texts(char text[CIV64_SI_TEXT], char caption[CIV64_SI_CAPTION])
{
    if (dgroup_string(CIV64_SI_TEXT_OFF, text, CIV64_SI_TEXT) != 0 ||
        dgroup_string(CIV64_SI_CAPTION_OFF, caption, CIV64_SI_CAPTION) != 0) {
        text[0] = '\0';
        caption[0] = '\0';
        return -1;
    }
    return 0;
}

/* ---- the Win32 operations ---- */

static uint64_t process_created(HANDLE p)
{
    FILETIME c;
    FILETIME e;
    FILETIME k;
    FILETIME u;
    if (!GetProcessTimes(p, &c, &e, &k, &u)) {
        return 0u;
    }
    return ((uint64_t)c.dwHighDateTime << 32) | c.dwLowDateTime;
}

static void si_publish(Civ64SiWin32 *s)
{
    SiBlock *b;
    HANDLE f = CreateFileMappingW(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0u, (DWORD)sizeof(SiBlock),
                                  s->block);
    if (f == NULL) {
        return;                                /* later starts then find no holder: they wait, then end */
    }
    b = (SiBlock *)MapViewOfFile(f, FILE_MAP_WRITE, 0u, 0u, sizeof(SiBlock));
    if (b != NULL) {
        b->magic = 0u;                         /* an earlier holder's block (kept open by a reader) */
        b->texts = 0u;
        MemoryBarrier();
        b->pid = (uint32_t)GetCurrentProcessId();
        b->created = process_created(GetCurrentProcess());
        MemoryBarrier();
        b->magic = CIV64_SI_MAGIC;
        (void)UnmapViewOfFile(b);
    }
    s->map = f;                                /* kept to the end of the process */
}

void civ64_si_publish_texts(Civ64SiWin32 *s, const char *text, const char *caption)
{
    SiBlock *b;
    if (s == NULL || s->mutex == NULL || s->map == NULL) {
        return;                                /* not the holder (--multi-instance, no lock) */
    }
    b = (SiBlock *)MapViewOfFile((HANDLE)s->map, FILE_MAP_WRITE, 0u, 0u, sizeof(SiBlock));
    if (b == NULL) {
        return;
    }
    b->texts = 0u;
    MemoryBarrier();
    (void)snprintf(b->text, sizeof b->text, "%s", text != NULL ? text : "");
    (void)snprintf(b->caption, sizeof b->caption, "%s", caption != NULL ? caption : "");
    MemoryBarrier();
    b->texts = CIV64_SI_MAGIC;
    (void)UnmapViewOfFile(b);
}

static int si_acquire(void *ctx)
{
    Civ64SiWin32 *s = (Civ64SiWin32 *)ctx;
    HANDLE m;
    DWORD w;
    if (s->mutex != NULL) {
        return 1;
    }
    m = CreateMutexW(NULL, FALSE, s->lock);
    if (m == NULL) {
        return -1;                             /* no lock: the start goes on */
    }
    w = WaitForSingleObject(m, 0u);
    if (w == WAIT_OBJECT_0 || w == WAIT_ABANDONED) {
        s->mutex = m;                          /* held to the end of the process (WAIT_ABANDONED: */
        si_publish(s);                         /* the previous holder ended without releasing it) */
        return 1;
    }
    CloseHandle(m);
    return w == WAIT_TIMEOUT ? 0 : -1;
}

/* a published Windows-1252 string into a wide one (empty when it does not end within its bound) */
static void si_widen(const char *s, size_t n, wchar_t *out, int wn)
{
    out[0] = L'\0';
    if (memchr(s, '\0', n) != NULL && MultiByteToWideChar(1252, 0, s, -1, out, wn) == 0) {
        out[0] = L'\0';
    }
}

static int si_owner(void *ctx, Civ64SiHolder *h)
{
    Civ64SiWin32 *s = (Civ64SiWin32 *)ctx;
    static SiBlock b;
    const SiBlock *v;
    HANDLE p;
    DWORD len = CIV64_SI_PATH;
    HANDLE f = OpenFileMappingW(FILE_MAP_READ, FALSE, s->block);
    memset(h, 0, sizeof *h);
    if (f == NULL) {
        return 0;
    }
    v = (const SiBlock *)MapViewOfFile(f, FILE_MAP_READ, 0u, 0u, sizeof(SiBlock));
    if (v == NULL) {
        CloseHandle(f);
        return 0;
    }
    b.magic = v->magic;
    b.texts = v->texts;
    MemoryBarrier();
    b.pid = v->pid;
    b.created = v->created;
    memcpy(b.text, v->text, sizeof b.text);
    memcpy(b.caption, v->caption, sizeof b.caption);
    (void)UnmapViewOfFile(v);
    CloseHandle(f);
    if (b.magic != CIV64_SI_MAGIC || b.pid == 0u || b.pid == GetCurrentProcessId()) {
        return 0;
    }
    p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, (DWORD)b.pid);
    if (p == NULL) {
        return 0;                              /* ended (or not ours to read): not known */
    }
    if (WaitForSingleObject(p, 0u) != WAIT_TIMEOUT || process_created(p) != b.created) {
        CloseHandle(p);
        return 0;                              /* ended, or its id reused by another process */
    }
    h->pid = b.pid;
    if (b.texts == CIV64_SI_MAGIC) {
        si_widen(b.text, sizeof b.text, h->text, CIV64_SI_TEXT);
        si_widen(b.caption, sizeof b.caption, h->caption, CIV64_SI_CAPTION);
    }
    if (!QueryFullProcessImageNameW(p, 0u, h->path, &len)) {
        h->path[0] = L'\0';
        CloseHandle(p);
        return 2;                              /* its program unknown: no folder to name */
    }
    CloseHandle(p);
    return 1;
}

/* a file's identity (volume and index): 0, or -1 when it cannot be read */
static int file_id(const wchar_t *path, BY_HANDLE_FILE_INFORMATION *fi)
{
    int r;
    HANDLE h = CreateFileW(path, 0u, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return -1;
    }
    r = GetFileInformationByHandle(h, fi) ? 0 : -1;
    CloseHandle(h);
    return r;
}

static int si_same(void *ctx, const wchar_t *path)
{
    static wchar_t self[CIV64_SI_PATH];
    BY_HANDLE_FILE_INFORMATION a;
    BY_HANDLE_FILE_INFORMATION b;
    DWORD n = GetModuleFileNameW(NULL, self, CIV64_SI_PATH);
    (void)ctx;
    if (n == 0u || n >= CIV64_SI_PATH) {
        return 1;                              /* this program's name unknown: no folder to name */
    }
    if (CompareStringOrdinal(self, -1, path, -1, TRUE) == CSTR_EQUAL) {
        return 1;
    }
    /* the same file under another name (a short name, a substituted drive, a link) */
    return file_id(self, &a) == 0 && file_id(path, &b) == 0 &&
           a.dwVolumeSerialNumber == b.dwVolumeSerialNumber && a.nFileIndexHigh == b.nFileIndexHigh &&
           a.nFileIndexLow == b.nFileIndexLow;
}

typedef struct SiFind {
    DWORD pid;
    HWND frame;                                /* the holder's Civ64Host window */
    HWND other;                                /* else its first visible unowned top-level window */
} SiFind;

static BOOL CALLBACK si_find_cb(HWND h, LPARAM l)
{
    SiFind *f = (SiFind *)l;
    DWORD pid = 0u;
    wchar_t cls[32];
    (void)GetWindowThreadProcessId(h, &pid);
    if (pid != f->pid) {
        return TRUE;
    }
    if (GetClassNameW(h, cls, 32) > 0 && wcscmp(cls, L"Civ64Host") == 0) {
        f->frame = h;
        return FALSE;
    }
    if (f->other == NULL && IsWindowVisible(h) && GetWindow(h, GW_OWNER) == NULL) {
        f->other = h;
    }
    return TRUE;
}

static void *si_find(void *ctx, unsigned long pid, int *visible)
{
    SiFind f;
    (void)ctx;
    f.pid = (DWORD)pid;
    f.frame = NULL;
    f.other = NULL;
    (void)EnumWindows(si_find_cb, (LPARAM)&f);
    if (f.frame != NULL) {
        *visible = IsWindowVisible(f.frame) ? 1 : 0;
        return f.frame;
    }
    *visible = f.other != NULL;
    return f.other;
}

static void si_activate(void *ctx, void *window)
{
    HWND w = (HWND)window;
    HWND pop;
    (void)ctx;
    if (IsIconic(w)) {
        (void)ShowWindowAsync(w, SW_RESTORE);  /* asynchronous: another process's window */
    }
    pop = GetLastActivePopup(w);               /* its open message box or dialog, else itself */
    (void)SetForegroundWindow(pop != NULL && IsWindowVisible(pop) ? pop : w);
}

static void si_tell(void *ctx, const wchar_t *text, const wchar_t *caption, unsigned type)
{
    (void)ctx;
    (void)hw_message_box(NULL, text, caption, type);
}

static void si_sleep(void *ctx, unsigned ms)
{
    (void)ctx;
    Sleep(ms);
}

void civ64_si_win32(Civ64SiOps *ops, Civ64SiWin32 *state, const wchar_t *name)
{
    memset(state, 0, sizeof *state);
    (void)swprintf(state->lock, sizeof state->lock / sizeof state->lock[0], L"Local\\%ls",
                   name != NULL ? name : CIV64_SI_NAME);
    (void)swprintf(state->block, sizeof state->block / sizeof state->block[0], L"%ls.owner", state->lock);
    ops->ctx = state;
    ops->wait_ms = CIV64_SI_WAIT_MS;
    ops->step_ms = CIV64_SI_STEP_MS;
    ops->acquire = si_acquire;
    ops->owner = si_owner;
    ops->same_program = si_same;
    ops->find = si_find;
    ops->activate = si_activate;
    ops->tell = si_tell;
    ops->sleep = si_sleep;
}

/* ---- extension SI (end) ---- */

#include "civ64_state.inc"                   /* FORUM-63 (state63): Save States (civ64_state.h) */
