/*
 * civ64_main.c - the civ64.exe program (phase 5 P5-3, phase 6): the translated game (core), the
 * Borland-exact run-time (rt) and the Win16 emulation (platform/w16) over the Win32 back end
 * (platform/win32), started as tests/headless/harness.c starts them headless.
 *
 *   civ64.exe [--data <dir|zip>] [--dos-data <dir|zip|none>] [--amiga-data <dir|zip|none>] [--atari-data <dir|zip|none>] [--fullscreen] [--window <W>x<H>]
 *             [--scale auto|1..8] [--scale-mode integer|fit] [--filter nearest|sharp|smooth|scalenx]
 *             [--aspect square|4:3|gameplay|both] [--timing classic|host] [--dump-frames <dir>]
 *             [--dump-presented <dir>] [--graphics windows|dos|amiga|atarist] [--zoom default|-7..+7]
 *             [--windowless 0|1] [--crt 0|1] [--multi-instance]
 *
 * Extension SI (the user's direction of 2026-10-16 about 19:44 UTC): one civ64 runs in the user's
 *   logon session (civ64_start.h, civ64_single_instance).  A start while civ64 runs opens no window of
 *   its own and ignores its command line: it shows the game's own refusal box (the running civ64's text
 *   and caption from its civ.exe, as the original's second instance does), or, when the running civ64
 *   is another program file (another folder), civ64's box naming that folder; after OK the running
 *   civ64 comes to the front (restored when minimized) and the start ends with code 0.
 *   --multi-instance (the automated tests) starts without the check.
 * --data: the game's files, a folder or a ZIP (read in memory, never extracted).  It must hold the
 *   pinned civ.exe (size and SHA-256, prompt 1) and the game's data files.  A directory ending in
 *   \original\CIVWIN is refused (prompt 2.1: the original installation is never modified).  Without
 *   --data the game's files are looked up (extension phase R, civ64_locate.h: GameData\Civ-Windows.zip,
 *   the program's folder, the player's choice; GAMEDATA-61: a choice, or a location an earlier build remembered,
 *   is copied into GameData as Civ-Windows.zip and used from there).  Saves, civ.prf, famehall.civ
 *   and replays are written to the save folder (the user's direction of 2026-10-29, civ64_save_dir):
 *   Save beside civ64.exe, else Save in %LOCALAPPDATA%\civ64; a file there hides the source's file of
 *   the same name.
 * --dos-data: the DOS version's files (optional; extension phase R), none: not looked up.
 * --amiga-data, --atari-data: a folder or a ZIP (none: not looked up), read where it is (the tests); without them
 *   GameData\Civ-Amiga.zip / GameData\Civ-AtariST.zip (GAMEDATA-61: a location an earlier build remembered is
 *   copied in first).  The PC-98 files (OPT-AUDIO-PC98-04/05, its sound driver YSOUND.CVL) have no option:
 *   GameData\Civ-PC98.zip.  The files picked in Options are copied into GameData (civ64_data_import).
 * --scale: the first client size 640k x 480k (default auto: the largest k <= 8 that fits the work
 *   area); --window: the first client size; --fullscreen: start in full screen (Alt+Enter).
 * --scale-mode, --filter, --aspect: extension 5.7; without them the player's last choice
 *   (civ64.cfg), else integer, nearest, 4:3 (decision X3; extension UX3 made 4:3 the default again
 *   after UX2's square; 4:3 acts on 320x200 pictures only, and with the DOS graphics not on DOS Birth,
 *   present.c; extension UX5: the DOS intro and title menu follow it).  The aspect is remembered as the key aspect_4_3, written
 *   only when the player changed it through the system menu in the run (UX3); --aspect is for its run
 *   only; the keys aspect and aspect_320x200 of earlier builds are not read and go at the next save
 *   (civ64_cfg.h).
 * --graphics: the start graphics profile (extension D3, ext-d1-draft-A.md 11); without it the
 *   remembered key graphics, else windows.  dos without the DOS files exits with code 2 and the
 *   asset store's message; a remembered dos without them starts windows without a message.  The
 *   player's switch (Ctrl+Shift+Backspace, the system menu) is remembered; --graphics is not.
 *   The system menu's "Locate DOS files..." records the DOS files for the next start.  Extension HM: the
 *   window menu's submenus Display, Map zoom and Graphics (host_win32.h); Graphics > "Switch graphics" is the
 *   chord's command, and "DOS files present" (disabled) replaced "Locate DOS files..." while the run's DOS
 *   graphics were available or a Locate succeeded in the run.  Since the Options dialog (2026-10-28) these are
 *   its controls; the window menu has no Graphics submenu (host_win32.h).
 * --zoom: the map zoom level -7..+7 (extension M, ext-d1-draft-D.md 13; unit ZF, docs/ext-ZF-record.md: -7 halves,
 *   +7 doubles; default and 0 are the same level); without it the remembered key map_zoom_step (-7..7), else the
 *   earlier builds' keys map_zoom (-2..2) or zoom (-1..1), read with their sizes, else 0.  The
 *   player's change (Ctrl+Shift+Plus, Minus, 0, Home (UX4b), the wheel over the map, the system menu's Zoom
 *   out, Normal zoom and Zoom in, one step each) is remembered; --zoom is not.  A build
 *   without the observer refuses --zoom (exit 2).  The system menu's checkable "Mouse wheel zooms the
 *   map" (extension LP; on by default) is remembered as the key wheel_zoom (1 or 0; anything else is
 *   ignored); off, the wheel does nothing, while the chords, the zoom items and --zoom stay.
 * --timing: DESIGN.md 6 items 5 and 7 (default classic, prompt 5.5).
 * --dump-frames: an existing directory; every present is written there as frame-NNNNN.bmp.
 * --dump-presented: an existing directory; every presented frame as presented-NNNNN.bmp.
 * The checks are in civ64_start.c.  A port-level failure (a bad option, a refused, missing or
 * unreadable data directory, a missing or different civ.exe, the system font, the window or its
 * drawing surface) shows a message box naming the cause and exits with code 2.  The boot offset
 * of the emulated GetTickCount is drawn once per process from [0, 32768) TickCount units
 * (DESIGN.md 6 item 1).  The run never returns here: the game ends through host_exit, a fault
 * through host_fault.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>

#include "../platform/w16/clock.h"
#include "../platform/w16/dos.h"
#include "../platform/w16/host.h"
#include "../platform/w16/kernel_task.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/queue.h"
#include "../platform/w16/vm.h"
#include "../platform/w16/w16_api.h"
#include "../platform/w16/w16_int.h"
#include "../platform/w16/w16_obs.h"     /* OPT-AUDIO-ATARI-04: w16q_rd16 */
#include "../platform/win32/host_win32.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_audio.h"
#include "../present/dos/pdos_common.h"       /* OPT-GFX-EGA-07: pdos_profile_set_ega */
#include "../present/dos/pdos_ega.h"          /* MODERN-52: pdos_ega_admit */
#include "../present/dosx/pdosx_api.h"        /* MODERN-52: the DOS profile's driver instances */
#include "../present/dos/pdos_p98st.h"        /* OPT-GFX-PC98-03: the PC-98 graphics store */
#include "../present/gmod.h"                  /* MOD-04: the graphics mod */
#include "../present/gmodlist.h"              /* CUSTOM-01, CUSTOM-02: the list of graphics mods */
#include "../present/pmod.h"                  /* MODERN-03c: the Modern pack */
#include "../present/pkit.h"                  /* MODERN-57: the mod kit */
#include "../present/pbuilt.h"               /* the editions the build was made with */
#include "../present/pamiga_audio.h"         /* OPT-AUDIO-AMIGA-04 */
#include "../present/patari_audio.h"         /* OPT-AUDIO-ATARI-04 */
#include "../present/psnes_audio.h"          /* OPT-AUDIO-SNES-04 */
#include "../present/psnes_profile.h"        /* OPT-GFX-SNES-02 */
#include "../present/pamiga_profile.h"
#include "../present/paudio.h"
#include "../present/pdisplay.h"
#include "../present/patari.h"
#include "../res/mt32_roms.h"
#include "../res/mt32_synth.h"
#include "../res/zip.h"
#include <commdlg.h>
#include "../present/map/pmap.h"
#include "../present/observe.h"
#include "../present/present.h"
#include "civ64_cfg.h"
#include "civ64_game.h"
#include "civ64_locate.h"
#include "civ64_start.h"
#include "civ64_state.h"                       /* FORUM-63 (state63): Save States */

static Civ64Cfg g_cfg;
static Civ64Found g_found;
static Civ64Where g_where;                    /* where the files were looked for (Locate, D3) */
/* The Amiga and Atari ST files (the user's direction of 2026-10-29: never extracted; GAMEDATA-61: the archive in
 * GameData, else --amiga-data / --atari-data's folder or ZIP): a folder, or a ZIP read in memory whose files are those
 * in the folder of its anchor file (game, GAME.PRG); kept for the run */
#define ASSET_ZIP_MAX (512u * 1024u * 1024u)
typedef struct AssetSource {
    wchar_t where[CIV64_PATH];      /* the folder or the ZIP (Options shows it); empty: none */
    uint8_t *zip_data;              /* a ZIP's bytes (malloc), NULL for a folder */
    uint32_t zip_size;
    ZipArchive zip;
    char prefix[ZIP_MAX_NAME + 1u]; /* the anchor's folder in the ZIP, with its '/' */
} AssetSource;
static AssetSource g_amiga;
static AssetSource g_atari;
static AssetSource g_pc98;                    /* OPT-AUDIO-PC98-04: the PC-98 files (OPT-GFX-PC98-03: and pictures) */

static int is_zip_name(const wchar_t *p)
{
    size_t n = wcslen(p);
    return n > 4u && _wcsicmp(p + n - 4u, L".zip") == 0;
}

/* a file whole (at most max bytes): its bytes (malloc), or NULL */
static uint8_t *whole_file(const wchar_t *p, uint32_t max, uint32_t *n)
{
    HANDLE file = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    LARGE_INTEGER size;
    DWORD got = 0;
    uint8_t *b = NULL;
    if (file == INVALID_HANDLE_VALUE) return NULL;
    if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart <= (LONGLONG)max) {
        b = (uint8_t *)malloc((size_t)size.QuadPart);
        if (b != NULL && (!ReadFile(file, b, (DWORD)size.QuadPart, &got, NULL) || got != (DWORD)size.QuadPart)) {
            free(b);
            b = NULL;
        }
        *n = (uint32_t)size.QuadPart;
    }
    CloseHandle(file);
    return b;
}

static void asset_close(AssetSource *s)
{
    if (s->zip_data != NULL) {
        zip_close(&s->zip);
        free(s->zip_data);
    }
    memset(s, 0, sizeof *s);
}

/* path: a folder, or a ZIP holding anchor: 0, or -1 (the reads then fail, and the reader names the missing file) */
static int asset_open(AssetSource *s, const wchar_t *path, const char *anchor)
{
    char zerr[600];
    size_t prefix = 0u;
    int e;
    asset_close(s);
    if (wcslen(path) >= CIV64_PATH) return -1;
    wcscpy_s(s->where, CIV64_PATH, path);
    if (!is_zip_name(path)) return 0;
    s->zip_data = whole_file(path, ASSET_ZIP_MAX, &s->zip_size);
    if (s->zip_data == NULL || zip_open(&s->zip, s->zip_data, s->zip_size, zerr, sizeof zerr) != 0) {
        free(s->zip_data);
        s->zip_data = NULL;
        return -1;
    }
    e = zip_find_base(&s->zip, anchor, &prefix);
    if (e < 0 || prefix > ZIP_MAX_NAME) {
        zip_close(&s->zip);
        free(s->zip_data);
        s->zip_data = NULL;
        return -1;
    }
    memcpy(s->prefix, s->zip.entries[e].name, prefix);
    s->prefix[prefix] = '\0';
    return 0;
}

static int amiga_read(void *ctx, const char *name, uint8_t *buf, uint32_t capacity)
{
    const AssetSource *s = (const AssetSource *)ctx;
    const wchar_t *dir = s->where;
    wchar_t path[CIV64_PATH + 128];
    size_t i, n = wcslen(dir), len = strlen(name);
    HANDLE file;
    LARGE_INTEGER size;
    DWORD got = 0;
    int result = -1;
    if (s->zip_data != NULL) {
        char full[ZIP_MAX_NAME + 1u];
        char zerr[600];
        size_t a = strlen(s->prefix);
        uint32_t u;
        int e;
        if (a + len > ZIP_MAX_NAME) return -1;
        memcpy(full, s->prefix, a); memcpy(full + a, name, len + 1u);
        e = zip_find(&s->zip, full);
        if (e < 0 || s->zip.entries[e].is_dir) return -1;
        u = s->zip.entries[e].usize;
        if (u == 0u || u > AMIGA_RESOURCE_MAX) return -1;
        if (buf == NULL) return (int)u;
        return u <= capacity && zip_extract(&s->zip, (uint32_t)e, buf, zerr, sizeof zerr) == 0 ? (int)u : -1;
    }
    if (n == 0 || n + len + 2u > sizeof path / sizeof path[0]) return -1;
    memcpy(path, dir, n * sizeof *path); path[n++] = L'\\';
    for (i = 0; i <= len; i++) path[n + i] = name[i] == '/' ? L'\\' : (wchar_t)(unsigned char)name[i];
    file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return -1;
    if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart <= AMIGA_RESOURCE_MAX) {
        if (buf == NULL) result = (int)size.QuadPart;
        else if ((uint64_t)size.QuadPart <= capacity && ReadFile(file, buf, (DWORD)size.QuadPart, &got, NULL) &&
                 got == (DWORD)size.QuadPart) result = (int)got;
    }
    CloseHandle(file); return result;
}
/* GAMEDATA-61 (the user's direction of 2026-11-14; civ64_locate.h civ64_data_import): the files the player picked for
 * an edition (checked by the caller) copied into GameData as its archive, with the wait cursor; the location key
 * removed and civ64.cfg saved; the closing message.  1, or 0 with the reason shown (once: the pick then ends). */
static void import_say(void *owner, const char *text, UINT type)
{
    wchar_t message[1200];
    if (!MultiByteToWideChar(1252, 0, text, -1, message, 1200)) wcscpy_s(message, 1200, L"The files could not be copied.");
    (void)hw_message_box(owner, message, HOST_CAPTIONW, MB_OK | type);
}
static int import_pick(int ed, const char *key, const wchar_t *path, void *owner)
{
    wchar_t out[CIV64_PATH];
    char err[1024], text[1024];
    int copied = 0, r;
    HCURSOR was = SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_WAIT));
    err[0] = '\0';
    r = civ64_data_import(&g_where, ed, path, out, &copied, err, sizeof err);
    (void)SetCursor(was);
    if (r != 0) {
        import_say(owner, err[0] ? err : "The files could not be copied into the GameData folder.", MB_ICONWARNING);
        return 0;
    }
    {
        Civ64Cfg next = g_cfg;
        if (civ64_cfg_unset(&next, key) > 0 && civ64_cfg_save(&next) != 0)
            import_say(owner, "The files are in the GameData folder, but the settings could not be saved.", MB_ICONWARNING);
        g_cfg = next;
    }
    snprintf(text, sizeof text,
             copied ? "The %s files were copied into the GameData folder as %s.%s"
                    : "The GameData folder already holds these %s files as %s.%s",
             civ64_edition_name(ed), civ64_edition_zip(ed), " Restart Civilization to use them.");
    import_say(owner, text, MB_ICONINFORMATION);
    return 1;
}
/* GAMEDATA-61: a location remembered in civ64.cfg by an earlier build (rem, a copy): its files copied into GameData once,
 * silently, and the key removed: GameData's archive into buf.  Gone: GameData's archive when there is one, else none
 * (the edition is unavailable until the player chooses its files in Options; no question at the start, the user's
 * rule of 2026-11-14), the key removed either way.  The location itself when it cannot be copied (GameData not
 * writable): read where it is, as before, and tried again next time. */
static const wchar_t *asset_adopt(int ed, const char *key, const wchar_t *rem, wchar_t buf[CIV64_PATH])
{
    char err[1024];
    int copied = 0;
    Civ64Cfg next;
    if (GetFileAttributesW(rem) != INVALID_FILE_ATTRIBUTES) {
        if (civ64_data_import(&g_where, ed, rem, buf, &copied, err, sizeof err) != 0) return rem;
    } else if (!civ64_gamedata(&g_where, civ64_edition_zip(ed), buf)) {
        buf[0] = 0;
    }
    next = g_cfg;
    if (civ64_cfg_unset(&next, key) > 0) (void)civ64_cfg_save(&next);
    g_cfg = next;
    return buf;
}
/* the start's source: --amiga-data / --atari-data (read where it is), else the remembered key (GAMEDATA-61: copied into
 * GameData first, asset_adopt), else the ZIP in GameData (none: a source without files, so that the reader's message
 * names what is missing); 0, or -1 for "none" (not looked up) */
static int asset_start(AssetSource *s, const wchar_t *arg, const char *key, int ed, const char *anchor)
{
    const wchar_t *dir = arg[0] != 0 ? arg : civ64_cfg_get(&g_cfg, key);
    wchar_t packed[CIV64_PATH], kept[CIV64_PATH];
    if (dir != NULL && wcscmp(dir, L"none") == 0) return -1;
    if (arg[0] == 0 && dir != NULL && dir[0] != 0 && wcslen(dir) < CIV64_PATH) {
        wcscpy_s(kept, CIV64_PATH, dir);
        dir = asset_adopt(ed, key, kept, packed);
    }
    if (dir == NULL || dir[0] == 0) dir = civ64_gamedata(&g_where, civ64_edition_zip(ed), packed) ? packed : L"";
    (void)asset_open(s, dir, anchor);
    return 0;
}
static void amiga_start(const Civ64Options *opt)
{
    if (asset_start(&g_amiga, opt->amiga_data, "amiga_data", CIV64_ED_AMIGA, "game") == 0)
        (void)pamiga_open(amiga_read, &g_amiga);
}
/* the file the player chose: a ZIP, else the folder of the anchor file (with its trailing separator) */
static int chosen_source(wchar_t path[CIV64_PATH], AssetSource *s, const char *anchor)
{
    wchar_t *slash;
    if (!is_zip_name(path)) {
        slash = wcsrchr(path, L'\\');
        if (slash == NULL) return -1;
        slash[1] = 0;
    }
    return asset_open(s, path, anchor);
}
static int locate_amiga_for(void *owner)
{
    OPENFILENAMEW ofn;
    wchar_t path[CIV64_PATH] = L"";
    PamigaAssets *candidate;
    AssetSource source;
    char error[256];
    memset(&ofn, 0, sizeof ofn); ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = (HWND)owner; ofn.lpstrFile = path; ofn.nMaxFile = CIV64_PATH;
    ofn.lpstrTitle = L"Select game in the Amiga data folder, or a ZIP file of it";
    ofn.lpstrFilter = L"Amiga game file or ZIP\0game;*.zip\0All files\0*.*\0\0";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return 0;
    memset(&source, 0, sizeof source);
    if (chosen_source(path, &source, "game") != 0) {
        asset_close(&source);
        (void)hw_message_box(owner, L"The selected Amiga files could not be opened.", HOST_CAPTIONW, MB_OK | MB_ICONWARNING);
        return 0;
    }
    candidate = pamiga_assets_open(amiga_read, &source, error, sizeof error);
    asset_close(&source);
    if (candidate == NULL) {
        wchar_t message[512];
        if (!MultiByteToWideChar(CP_UTF8, 0, error, -1, message, 512))
            wcscpy_s(message, 512, L"The selected Amiga files could not be opened.");
        (void)hw_message_box(owner, message, HOST_CAPTIONW, MB_OK | MB_ICONWARNING);
        return 0;
    }
    pamiga_assets_close(candidate);
    return import_pick(CIV64_ED_AMIGA, "amiga_data", path, owner);   /* GAMEDATA-61: copied into GameData */
}
static void locate_amiga(void) { (void)locate_amiga_for(hw_window()); }

static void atari_start(const Civ64Options *opt)
{
    if(asset_start(&g_atari,opt->atari_data,"atari_data",CIV64_ED_ATARI,"game.prg")==0)
        (void)patari_open(amiga_read,&g_atari);
}
static int locate_atari_for(void *owner)
{
    OPENFILENAMEW ofn;wchar_t path[CIV64_PATH]=L"";PatariAssets *candidate;AssetSource source;char error[256];
    memset(&ofn,0,sizeof ofn);ofn.lStructSize=sizeof ofn;ofn.hwndOwner=(HWND)owner;
    ofn.lpstrFile=path;ofn.nMaxFile=CIV64_PATH;ofn.lpstrTitle=L"Select GAME.PRG in the Atari ST folder, or a ZIP file of it";
    ofn.lpstrFilter=L"Atari ST game or ZIP\0game.prg;*.zip\0All files\0*.*\0\0";
    ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;if(!GetOpenFileNameW(&ofn))return 0;
    memset(&source,0,sizeof source);
    if(chosen_source(path,&source,"game.prg")!=0){asset_close(&source);
        (void)hw_message_box(owner,L"The selected Atari ST files could not be opened.",HOST_CAPTIONW,MB_OK|MB_ICONWARNING);return 0;}
    candidate=patari_assets_open(amiga_read,&source,error,sizeof error);asset_close(&source);
    if(!candidate){wchar_t message[512];if(!MultiByteToWideChar(CP_UTF8,0,error,-1,message,512))wcscpy_s(message,512,L"The selected Atari ST files could not be opened.");
        (void)hw_message_box(owner,message,HOST_CAPTIONW,MB_OK|MB_ICONWARNING);return 0;}
    if(patari_assets_warning(candidate)[0]) {
        (void)hw_message_box(owner,L"These disks contain a truncated SLAM1.LBM. The Atari ST conquest cabinet cannot be shown completely. Other decoded artwork can be used.",HOST_CAPTIONW,MB_OK|MB_ICONWARNING);
    }
    patari_assets_close(candidate);
    return import_pick(CIV64_ED_ATARI,"atari_data",path,owner);   /* GAMEDATA-61: copied into GameData */
}
/* OPT-AUDIO-PC98-04/05 (docs/pc98-audio-record.md 6): the PC-98 files, GameData\Civ-PC98.zip (GAMEDATA-61: an
 * earlier build's remembered key pc98_data copied in first, asset_adopt); kept for the run */
static void pc98_start(void)
{
    if (asset_start(&g_pc98, L"", "pc98_data", CIV64_ED_PC98, "ysound.cvl") == 0) {
        /* OPT-GFX-PC98-03: the PC-98 graphics' pictures, sprite files and CREDITS.TXT (pdos_p98st.h), all or none */
        (void)pdos_p98_store_open(amiga_read, &g_pc98, NULL);
    }
}
/* the source's YSOUND.CVL (malloc'd, *n its size) when it is the pinned file, else NULL */
static uint8_t *pc98_driver(AssetSource *s, int *n)
{
    uint8_t *cvl;
    *n = amiga_read(s, PDOS_AUDIO_PC98_FILE, NULL, 0u);
    if (*n != (int)PDOS_AUDIO_PC98_SIZE) return NULL;
    cvl = (uint8_t *)malloc((size_t)*n);
    if (cvl == NULL) return NULL;
    if (amiga_read(s, PDOS_AUDIO_PC98_FILE, cvl, (uint32_t)*n) != *n || !pdos_audio_pc98_pinned(cvl, (size_t)*n)) {
        free(cvl);
        return NULL;
    }
    return cvl;
}
static int locate_pc98_for(void *owner)
{
    OPENFILENAMEW ofn;
    wchar_t path[CIV64_PATH] = L"";
    AssetSource source;
    uint8_t *cvl = NULL;
    int n = 0;
    memset(&ofn, 0, sizeof ofn); ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = (HWND)owner; ofn.lpstrFile = path; ofn.nMaxFile = CIV64_PATH;
    ofn.lpstrTitle = L"Select YSOUND.CVL in the PC-98 folder, or a ZIP file of it";
    ofn.lpstrFilter = L"PC-98 sound driver or ZIP\0ysound.cvl;*.zip\0All files\0*.*\0\0";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return 0;
    memset(&source, 0, sizeof source);
    if (chosen_source(path, &source, "ysound.cvl") == 0) cvl = pc98_driver(&source, &n);
    asset_close(&source);
    if (cvl == NULL) {
        (void)hw_message_box(owner, L"The selected files do not hold the PC-98 edition's YSOUND.CVL.", HOST_CAPTIONW,
                             MB_OK | MB_ICONWARNING);
        return 0;
    }
    free(cvl);
    return import_pick(CIV64_ED_PC98, "pc98_data", path, owner);   /* GAMEDATA-61: copied into GameData */
}
/* OPT-AUDIO-SNES-04/05 (docs/snes-audio-record.md 6): the SNES cartridge image, the remembered key snes_data (the
 * image, a .sfc or .smc file; a ZIP holding it; or a folder holding it), else GameData\Civ-SNES.zip; read once at the
 * start, the source keeping a copy of its sound bank; the SNES graphics profile (OPT-GFX-SNES-02..07) is given the
 * same image. */
static wchar_t g_snes_where[CIV64_PATH];       /* where the run's cartridge came from, empty: none */
#define SNES_IMAGE_MAX (PSNES_AUDIO_ROM_SIZE + 512u)

static int is_rom_name(const char *name)
{
    size_t n = strlen(name);
    return n > 4u && (_stricmp(name + n - 4u, ".sfc") == 0 || _stricmp(name + n - 4u, ".smc") == 0);
}

/* the file at path when it is the pinned image: its bytes (malloc), *n its size; else NULL */
static uint8_t *snes_file(const wchar_t *path, uint32_t *n)
{
    uint8_t *b = whole_file(path, SNES_IMAGE_MAX, n);
    if (b != NULL && !psnes_audio_pinned(b, *n)) {
        free(b);
        b = NULL;
    }
    return b;
}

/* the pinned image at path: the file, the first pinned .sfc or .smc entry of a ZIP, or the first pinned .sfc or .smc
 * file of a folder; its bytes (malloc), *n its size; NULL when there is none */
static uint8_t *snes_image(const wchar_t *path, uint32_t *n)
{
    uint8_t *b = NULL, *zip_data;
    uint32_t zip_size = 0u, e;
    ZipArchive zip;
    char zerr[600];
    DWORD attributes = GetFileAttributesW(path);
    *n = 0u;
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        static const wchar_t *const patterns[] = {L"\\*.sfc", L"\\*.smc"};
        size_t k, len = wcslen(path);
        for (k = 0u; k < 2u && b == NULL; k++) {
            wchar_t find[CIV64_PATH + 8];
            WIN32_FIND_DATAW fd;
            HANDLE h;
            if (len + 7u >= sizeof find / sizeof find[0]) return NULL;
            wcscpy_s(find, sizeof find / sizeof find[0], path);
            wcscat_s(find, sizeof find / sizeof find[0], patterns[k]);
            h = FindFirstFileW(find, &fd);
            if (h == INVALID_HANDLE_VALUE) continue;
            do {
                wchar_t file[CIV64_PATH + MAX_PATH + 2];
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
                if (swprintf(file, sizeof file / sizeof file[0], L"%ls\\%ls", path, fd.cFileName) < 0) continue;
                b = snes_file(file, n);
            } while (b == NULL && FindNextFileW(h, &fd));
            FindClose(h);
        }
        return b;
    }
    if (!is_zip_name(path)) return snes_file(path, n);
    zip_data = whole_file(path, ASSET_ZIP_MAX, &zip_size);
    if (zip_data == NULL || zip_open(&zip, zip_data, zip_size, zerr, sizeof zerr) != 0) {
        free(zip_data);
        return NULL;
    }
    for (e = 0u; e < zip.count && b == NULL; e++) {
        const ZipEntry *z = &zip.entries[e];
        if (z->is_dir || !is_rom_name(z->name) || z->usize == 0u || z->usize > SNES_IMAGE_MAX) continue;
        b = (uint8_t *)malloc(z->usize);
        if (b != NULL && (zip_extract(&zip, e, b, zerr, sizeof zerr) != 0 || !psnes_audio_pinned(b, z->usize))) {
            free(b);
            b = NULL;
        }
        if (b != NULL) *n = z->usize;
    }
    zip_close(&zip);
    free(zip_data);
    return b;
}

#if CIV_OBSERVER
/* GameData\Civ-SNES.zip (GAMEDATA-61: an earlier build's remembered snes_data copied in first, asset_adopt; "none"
 * refused): the source opened on its image */
static void snes_start(void)
{
    const wchar_t *p = civ64_cfg_get(&g_cfg, "snes_data");
    wchar_t packed[CIV64_PATH], kept[CIV64_PATH];
    uint32_t n = 0u;
    uint8_t *rom;
    g_snes_where[0] = 0;
    if (p != NULL && wcscmp(p, L"none") == 0) return;
    if (p != NULL && p[0] != 0 && wcslen(p) < CIV64_PATH) {   /* GAMEDATA-61: copied into GameData first */
        wcscpy_s(kept, CIV64_PATH, p);
        p = asset_adopt(CIV64_ED_SNES, "snes_data", kept, packed);
    }
    if (p == NULL || p[0] == 0) p = civ64_gamedata(&g_where, "civ-snes.zip", packed) ? packed : L"";
    if (p[0] == 0 || wcslen(p) >= CIV64_PATH) return;
    rom = snes_image(p, &n);
    if (rom != NULL && psnes_audio_open(rom, n) == 0) wcscpy_s(g_snes_where, CIV64_PATH, p);
    if (rom != NULL) (void)psnes_gfx_open(rom, n);   /* OPT-GFX-SNES-02: the graphics keep their own copy */
    free(rom);
}
#endif

/* FORUM-63: why a refused pick is not the pinned image.  The cartridge header of b (a copier header of 512 bytes
 * dropped; HiROM at FFC0h, else LoROM at 7FC0h, taken when its checksum and complement fit): 1 with its region and
 * version bytes, 0 when b is no SNES cartridge image. */
static int snes_header(const uint8_t *b, uint32_t n, uint8_t *region, uint8_t *version)
{
    static const uint32_t at[] = {0xFFC0u, 0x7FC0u};
    size_t k;
    if (n % 1024u == 512u) { b += 512; n -= 512u; }
    for (k = 0u; k < 2u; k++) {
        const uint8_t *h = b + at[k];
        if (n < at[k] + 0x40u) continue;
        if ((uint8_t)(h[0x1C] ^ h[0x1E]) == 0xFFu && (uint8_t)(h[0x1D] ^ h[0x1F]) == 0xFFu) {
            *region = h[0x19];
            *version = h[0x1B];
            return 1;
        }
    }
    return 0;
}

/* the first cartridge image at path that is not the pinned one (a .sfc or .smc file, or such an entry of a ZIP): 1
 * with its header's region and version, else 0 */
static int snes_other_edition(const wchar_t *path, uint8_t *region, uint8_t *version)
{
    enum { OTHER_MAX = 8u * 1024u * 1024u + 512u };
    uint32_t n = 0u, zip_size = 0u, e;
    uint8_t *b, *zip_data;
    ZipArchive zip;
    char zerr[600];
    int found = 0;
    if (!is_zip_name(path)) {
        b = whole_file(path, OTHER_MAX, &n);
        found = b != NULL && snes_header(b, n, region, version);
        free(b);
        return found;
    }
    zip_data = whole_file(path, ASSET_ZIP_MAX, &zip_size);
    if (zip_data == NULL || zip_open(&zip, zip_data, zip_size, zerr, sizeof zerr) != 0) {
        free(zip_data);
        return 0;
    }
    for (e = 0u; e < zip.count && !found; e++) {
        const ZipEntry *z = &zip.entries[e];
        if (z->is_dir || !is_rom_name(z->name) || z->usize == 0u || z->usize > OTHER_MAX) continue;
        b = (uint8_t *)malloc(z->usize);
        found = b != NULL && zip_extract(&zip, e, b, zerr, sizeof zerr) == 0 && snes_header(b, z->usize, region, version);
        free(b);
    }
    zip_close(&zip);
    free(zip_data);
    return found;
}

/* the refusal's text: the edition found, when the pick is a cartridge image of another one */
static void snes_refusal(const wchar_t *path, wchar_t *text, size_t count)
{
    static const wchar_t need[] = L"civ64 reads the USA edition only (Sid Meier's Civilization, USA): "
                                  L"its graphics and sounds are read at that image's own addresses.";
    uint8_t region = 0u, version = 0u;
    const wchar_t *where;
    if (!snes_other_edition(path, &region, &version)) {
        (void)swprintf(text, count, L"The selected file does not hold the cartridge image of the SNES edition "
                                    L"(Sid Meier's Civilization, USA).");
        return;
    }
    where = region == 0x00u ? L"the Japanese edition" : region == 0x01u ? NULL :
            region == 0x02u ? L"the European (PAL) edition" : region == 0x06u ? L"the French edition" :
            region == 0x09u ? L"the German edition" : L"an edition of another region";
    if (where != NULL) {
        (void)swprintf(text, count, L"The selected file is a SNES cartridge image, but of %ls.\n\n%ls", where, need);
    } else {
        (void)swprintf(text, count, L"The selected file is a SNES cartridge image of the USA region, but not the "
                                    L"expected one (another game, another revision, or a changed copy; header "
                                    L"version 1.%u).\n\n%ls", (unsigned)version, need);
    }
}

static int locate_snes_for(void *owner)
{
    OPENFILENAMEW ofn;
    wchar_t path[CIV64_PATH] = L"";
    wchar_t why[600];
    uint32_t n = 0u;
    uint8_t *rom;
    memset(&ofn, 0, sizeof ofn); ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = (HWND)owner; ofn.lpstrFile = path; ofn.nMaxFile = CIV64_PATH;
    ofn.lpstrTitle = L"Select the SNES cartridge image (.sfc or .smc), or a ZIP file of it";
    ofn.lpstrFilter = L"SNES cartridge image or ZIP\0*.sfc;*.smc;*.zip\0All files\0*.*\0\0";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return 0;
    rom = snes_image(path, &n);
    if (rom == NULL) {
        snes_refusal(path, why, sizeof why / sizeof why[0]);   /* FORUM-63: names the edition found */
        (void)hw_message_box(owner, why, HOST_CAPTIONW, MB_OK | MB_ICONWARNING);
        return 0;
    }
    free(rom);
    return import_pick(CIV64_ED_SNES, "snes_data", path, owner);   /* GAMEDATA-61: copied into GameData */
}

/* MOD-04 (docs/graphics-mods-record.md): the graphics mod.  The run's mod is read once at the start
 * (graphics_mod_start: --graphics-mod, else the selected entry of the list when the run starts in the Custom style).
 * CUSTOM-01, CUSTOM-02: the remembered mods are the list (present/gmodlist.h, <per-user folder>\graphics-mods.cfg).
 * CUSTOM-03: the Options dialog's Custom card and its list (host_win32.h HwCustomHooks; the record's section CUSTOM-03):
 * Custom is a style beside the profiles, remembered as graphics=custom.  Its selected entry is
 *   - a Modern-format pack: shown at once, the Modern style drawing that pack in place of GameData's (the same pmod
 *     loader, present_modern_set_pack), while the provenance is on since the start (it is turned on when GameData has a
 *     pack or the list holds a Modern pack); otherwise after a restart;
 *   - a CivWin or CivDOS mod: read at the start of a run in the Custom style (the resources and the DOS store take it
 *     once), so it is shown after a restart; in such a run Custom is its profile (Windows for a mod with a CivWin
 *     part, else DOS), and the mod stays in that profile until a restart.
 * Ctrl+Shift+Backspace has Custom as a step after Modern only while it can be shown at once (a Modern pack); a
 * CivWin or CivDOS mod's profile is its own step.  Every change of the list is staged on a copy and becomes the run's
 * list only when graphics-mods.cfg was written (mods_commit, OPT-STATE-003's rule).
 * MODERN-48: the Modern card is merged into Custom: GameData's Modern pack is the list's built-in first entry (the
 * hooks' entry 0), in use while no entry is selected; Custom with it is the Modern style, remembered as graphics=modern
 * as before (builtin_used, builtin_chosen, builtin_show).  graphics=custom with no entry selected starts Modern. */
static wchar_t g_mod_where[CIV64_PATH];        /* where the run's mod came from, empty: none */
static GmodList g_mods;                        /* CUSTOM-01: the list as saved (graphics_mod_start loads it) */
static int g_custom_on;                        /* CUSTOM-03: Custom is the chosen style (shown, or the next start's) */
static int g_custom_was;                       /* Custom was chosen at some time in this run (save_settings) */
static int g_custom_switching;                 /* a switch Custom makes itself: profile_chosen keeps g_custom_on */
static int g_mod_custom;                       /* the run's mod came from a Custom start */
static int g_mod_parts;                        /* its HW_MOD_CIVWIN / HW_MOD_CIVDOS parts */
static int g_start_pack;                       /* the Custom start's entry is a Modern pack (modern_start loads it) */
static int g_start_builtin;                    /* MODERN-48: a Custom start with the built-in Modern entry in use */
static wchar_t g_civ_pack[CIV64_PATH];         /* GameData's Modern pack (or --modern-pack's), empty none */
static int g_civ_refused;                      /* it was refused when loaded */
static int g_prepared;                         /* the provenance on since the start (present_modern_prepare) */
static int g_pack;                             /* the pack loaded: 0 none, 1 GameData's, 2 a Custom entry's */
static wchar_t g_pack_custom[CIV64_PATH];      /* the Custom pack loaded (its root), when g_pack is 2 */
static char g_custom_bad[CIV64_PATH * 3];      /* the entry (its list path) found unusable in this run, and why */
static wchar_t g_custom_why[512];
static int g_modern_offer;                     /* MODERN-57: set by the start's Modern question, removed by the GAMEDATA-61 fix: 0 */
static int g_add_quiet;                        /* MODERN-57: custom_add without its closing message (no caller since GAMEDATA-61) */
static wchar_t g_kit_dir[CIV64_PATH];          /* MODERN-57: the mod kit's folder (--mod-kit, the cfg's mod_kit) */
static int g_kit_quiet;                        /* MODERN-57: --mod-kit's run (the probes): a line to stderr, no box */
static void save_settings(void);

static void mod_say(void *owner, const char *text, unsigned type)
{
    wchar_t message[2048];
    if (!MultiByteToWideChar(CP_UTF8, 0, text, -1, message, 2048))
        wcscpy_s(message, 2048, L"The graphics mod could not be opened.");
    (void)hw_message_box(owner, message, HOST_CAPTIONW, type);
}

/* CUSTOM-01: the staged list written and made the saved one (OPT-STATE-003's rule): 0, or -1 (the saved list kept) */
static int mods_commit(GmodList *next)
{
    if (civ64_mods_save(g_where.user_root, next) != 0) return -1;
    gmodlist_free(&g_mods);
    g_mods = *next;                            /* taken over */
    gmodlist_init(next);
    (void)civ64_cfg_unset(&g_cfg, "graphics_mod");   /* MOD-04's key, if still there: civ64.cfg drops it at its next save */
    return 0;
}

/* CUSTOM-03: an entry's HW_MOD_* bits (gmodid_kind's are the same) */
static int entry_kind(int i)
{
    return i >= 0 && (uint32_t)i < g_mods.count ? gmodid_kind(&g_mods.entries[i].id) : 0;
}

/* the entry found unusable in this run: 1 */
static int entry_bad(const GmodEntry *e)
{
    return e != NULL && g_custom_bad[0] != '\0' && strcmp(e->path, g_custom_bad) == 0;
}

static void mark_bad(const GmodEntry *e, const char *why)
{
    strcpy_s(g_custom_bad, sizeof g_custom_bad, e != NULL ? e->path : "");
    if (!MultiByteToWideChar(CP_UTF8, 0, why != NULL && why[0] ? why : "It could not be opened.", -1, g_custom_why,
                             512)) {
        wcscpy_s(g_custom_why, 512, L"It could not be opened.");
    }
}

/* GameData's pack can be shown in this run */
static int civ_ok(void)
{
    return g_civ_pack[0] != L'\0' && g_prepared && !g_civ_refused;
}

/* the profile a mod of the run is shown in (Custom's) */
static int mod_base(void)
{
    return (g_mod_parts & HW_MOD_CIVWIN) || !(g_mod_parts & HW_MOD_CIVDOS) ? PRESENT_PROFILE_WINDOWS : PRESENT_PROFILE_DOS;
}

/* the selected entry can be shown in this run */
static int entry_live(int i)
{
    const GmodEntry *e = i >= 0 && (uint32_t)i < g_mods.count ? &g_mods.entries[i] : NULL;
    wchar_t w[CIV64_PATH];
    if (e == NULL || entry_bad(e)) return 0;
    if (entry_kind(i) & HW_MOD_MODERN) return g_prepared;
    return g_mod_custom && gmod_active() != NULL && civ64_mods_wide(e->path, w) == 0 && wcscmp(w, g_mod_where) == 0;
}

static int custom_live(void)
{
    return entry_live(g_mods.selected);
}

static int custom_state(void)
{
    const GmodEntry *e = gmodlist_selected(&g_mods);
    int st = g_custom_on ? HW_CUSTOM_CHOSEN : 0;
    if (e != NULL) st |= entry_bad(e) ? HW_CUSTOM_REFUSED : custom_live() ? HW_CUSTOM_LIVE : HW_CUSTOM_RESTART;
    if (g_mod_custom && gmod_active() != NULL) {
        st |= (g_mod_parts & HW_MOD_CIVWIN ? HW_CUSTOM_MOD_WIN : 0) | (g_mod_parts & HW_MOD_CIVDOS ? HW_CUSTOM_MOD_DOS : 0);
    }
    return st;
}

/* a pack (wide path) loaded with pmod's narrow names: 0, or -1 with *why */
static int pack_load(const wchar_t *w, const char **why)
{
#if CIV_OBSERVER
    char path[4 * CIV64_PATH];
    if (civ64_narrow_path(w, path, sizeof path) != 0) {
        *why = "The pack's path has characters this system cannot pass on (and no short name).";
        return -1;
    }
    if (present_modern_set_pack(path) != 0) {
        *why = present_modern_reason();
        return -1;
    }
    return 0;
#else
    (void)w;
    *why = "The Modern graphics are not in this build.";
    return -1;
#endif
}

/* GameData's pack in place of a Custom one (none: the Modern style off, nothing loaded) */
static void civ_pack_back(void)
{
    const char *why = "";
    if (g_pack != 2) return;
    g_pack = 0;
    g_pack_custom[0] = L'\0';
    if (civ_ok() && pack_load(g_civ_pack, &why) == 0) {
        g_pack = 1;
        return;
    }
    if (civ_ok()) g_civ_refused = 1;
#if CIV_OBSERVER
    present_modern_enable(0);
    (void)present_modern_set_pack(NULL);
#endif
}

/* the selected entry's pack loaded (0), or -1 (marked unusable, GameData's pack back) */
static int custom_pack_use(void)
{
    const GmodEntry *e = gmodlist_selected(&g_mods);
    wchar_t w[CIV64_PATH], root[CIV64_PATH];
    const char *why = "";
    if (e == NULL || !g_prepared) return -1;
    if (civ64_mods_wide(e->path, w) != 0 || civ64_mod_pack_root(w, root) != 0) {
        mark_bad(e, "Its manifest.json cannot be found.");
        civ_pack_back();
        return -1;
    }
    if (g_pack == 2 && _wcsicmp(root, g_pack_custom) == 0) return 0;
    if (pack_load(root, &why) != 0) {
        char text[600];
        snprintf(text, sizeof text, "The Modern pack cannot be used: %s", why != NULL && why[0] ? why : "it was refused.");
        g_pack = 2;                            /* set_pack closed the pack it had: civ_pack_back loads GameData's again */
        mark_bad(e, text);
        civ_pack_back();
        return -1;
    }
    g_pack = 2;
    wcscpy_s(g_pack_custom, CIV64_PATH, root);
    return 0;
}

/* Custom's style shown now (the selected entry live): its pack and the Modern style, or the mod's profile */
static void custom_show(void)
{
    int kind = entry_kind(g_mods.selected);
    if (!custom_live()) {
        civ_pack_back();                       /* shown after a restart: GameData's pack where a Custom one was */
        return;
    }
    if (kind & HW_MOD_MODERN) {
        if (custom_pack_use() != 0) return;
        g_custom_switching = 1;
        hw_player_profile(PRESENT_PROFILE_MODERN);
        g_custom_switching = 0;
        return;
    }
    civ_pack_back();
    g_custom_switching = 1;
    hw_player_profile(mod_base());
    g_custom_switching = 0;
}

/* MODERN-48 (the user's request of 2026-11-12: Modern merged into Custom; host_win32.h HW_MOD_BUILTIN): GameData's
 * Modern pack is the built-in entry of Custom's list, the hooks' entry 0 (the list's entries follow it), in use while
 * no entry of the list is selected (graphics-mods.cfg selected=0).  Custom with it is the Modern style of GameData's
 * pack exactly as the old Modern card chose it: g_custom_on stays 0 (Custom's own bit is for the list's entries),
 * profile_chosen remembers the Modern style (graphics=modern). */
static int builtin_used(void)
{
    return g_civ_pack[0] != L'\0' && g_mods.selected < 0;
}

/* MODERN-57 (the user's direction of 2026-11-14: Modern is no longer built in; a Modern pack is a download the player
 * adds to Custom's list): the built-in row is there only for a run given its own pack on the command line
 * (--modern-pack, or --graphics modern with GameData's Civ-Modern: the probes'); 1 when it is, the hooks' entries of
 * the list then one further on */
static int hb(void)
{
    return g_civ_pack[0] != L'\0';
}

static int builtin_show(void);

/* MODERN-57: nothing selected: the run's own pack (builtin_show), else Custom off and the Windows style */
static int none_show(void)
{
    if (hb()) return builtin_show();
    g_custom_on = 0;
    civ_pack_back();
    g_custom_switching = 1;
    hw_player_profile(PRESENT_PROFILE_WINDOWS);
    g_custom_switching = 0;
    save_settings();
    return 0;
}

/* Custom is chosen with the built-in entry: GameData's Modern to come */
static int builtin_chosen(void)
{
    return !g_custom_on && builtin_used() && g_pack != 2 && present_profile_to_come() == PRESENT_PROFILE_MODERN;
}

/* Custom with the built-in entry shown: Custom's own bit off, GameData's pack back, the Modern style (as the old Modern
 * card's LEAVE and its command); 1 when the pack can be shown */
static int builtin_show(void)
{
    int ok = civ_ok();
    g_custom_on = 0;
    civ_pack_back();
    save_settings();
    if (ok) hw_player_profile(PRESENT_PROFILE_MODERN);
    return ok;
}

/* entry i used (staged, then committed), MODERN-48: -1 the built-in Modern entry; shown at once while Custom is chosen
 * (Custom's own bit, or the built-in entry's Modern to come).  0, or -1 (nothing changed) */
static int custom_use(int i, void *owner)
{
    GmodList next;
    int chosen = g_custom_on || builtin_chosen();
    if (i < -1 || (i >= 0 && (uint32_t)i >= g_mods.count) || (i < 0 && (builtin_used() || !hb()))) return -1;
    gmodlist_init(&next);
    gmodlist_copy(&next, &g_mods);
    if (gmodlist_select(&next, i) != 0 || mods_commit(&next) != 0) {
        gmodlist_free(&next);
        (void)hw_message_box(owner, L"The list of graphics mods could not be saved.", HOST_CAPTIONW, MB_OK | MB_ICONERROR);
        return -1;
    }
    if (chosen && i < 0) {
        (void)builtin_show();
    } else if (chosen) {
        g_custom_on = 1;
        g_custom_was = 1;
        custom_show();
        save_settings();
    }
    return 0;
}

/* the Add button: a ZIP, a file of a mod's folder or a Modern pack's manifest.json; the mod checked (MOD-01), its
 * identity (CUSTOM-02), a new entry or the entry already holding it (D8), which is used */
static int custom_add(void *owner)
{
    OPENFILENAMEW ofn;
    wchar_t path[CIV64_PATH] = L"", keep[CIV64_PATH];
    char path8[CIV64_PATH * 3];
    char error[600], text[2048];
    GmodId id;
    GmodList next;
    int r, at = -1, dup = -1, kind;
    int chosen = builtin_chosen();             /* MODERN-48: Custom chosen with the built-in entry: the new one shown */
    memset(&ofn, 0, sizeof ofn); ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = (HWND)owner; ofn.lpstrFile = path; ofn.nMaxFile = CIV64_PATH;
    ofn.lpstrTitle = L"Add a graphics mod: its ZIP file or any file in its folder (a Modern pack: its ZIP or manifest.json)";
    ofn.lpstrFilter = L"ZIP file, manifest.json or a civdata .rsc\0*.zip;manifest.json;*.rsc\0All files\0*.*\0\0";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return -1;
    gmodid_init(&id);
    error[0] = '\0';
    if (civ64_mod_identity(path, &id, error, sizeof error) != 0) {
        gmodid_free(&id);
        mod_say(owner, error[0] ? error : "The graphics mod could not be opened.", MB_OK | MB_ICONWARNING);
        return -1;
    }
    kind = gmodid_kind(&id);
    wcscpy_s(keep, CIV64_PATH, path);
    if (kind & HW_MOD_MODERN) {
        if (civ64_mod_pack_root(path, keep) != 0) {
            gmodid_free(&id);
            mod_say(owner, "The Modern pack's manifest.json cannot be found.", MB_OK | MB_ICONWARNING);
            return -1;
        }
        snprintf(text, sizeof text, "A Modern pack.");
    } else {
        /* a CivWin or CivDOS mod: what it holds and its notes (the run's notes put back after), the folder kept for a
         * file of it (its name is the folder's) */
        Gmod *candidate = (Gmod *)host_alloc(sizeof *candidate);
        char *run_notes = (char *)host_alloc(GMOD_NOTES);
        size_t len = wcslen(path);
        strcpy_s(run_notes, GMOD_NOTES, gmod_notes());
        gmod_notes_clear();
        gmod_init(candidate);
        r = civ64_mod_open(path, candidate, error, sizeof error);
        text[0] = '\0';
        if (r == 0) {
            gmod_describe(candidate, text, sizeof text);
            if (gmod_notes()[0] != '\0') {
                strcat_s(text, sizeof text, " ");
                strncat_s(text, sizeof text, gmod_notes(), _TRUNCATE);
            }
        }
        gmod_free(candidate);
        host_free(candidate);
        gmod_notes_set(run_notes);
        host_free(run_notes);
        if (!(len > 4u && _wcsicmp(path + len - 4u, L".zip") == 0)) {
            DWORD a = GetFileAttributesW(path);
            wchar_t *slash = wcsrchr(keep, L'\\');
            if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY) && slash != NULL) *slash = L'\0';
        }
    }
    (void)keep;
    gmodlist_init(&next);
    gmodlist_copy(&next, &g_mods);
    /* CUSTOM-02 (D8): a mod already in the list is not added again; MODERN-59: unless that entry's archive is gone
     * (an entry of an older folder, a GameData of another copy of civ64): then this one is copied in its place */
    dup = gmodlist_find(&next, &id);
    if (dup >= 0) {
        wchar_t there[CIV64_PATH];
        char name8[CIV64_PATH * 3];
        DWORD a;
        if (civ64_mods_wide(next.entries[dup].path, there) == 0 &&
            (a = GetFileAttributesW(there)) != INVALID_FILE_ATTRIBUTES) {
            gmodlist_entry_name(next.entries[dup].path, name8, sizeof name8);
            snprintf(error, sizeof error, "This mod is already in the list as %s.", name8);
            at = dup;
        } else {
            dup = -1;
        }
    }
    if (dup < 0) {
        /* MODERN-59 (the user's direction of 2026-11-14): the mod copied into GameData as one archive, as the
         * ports' files are; the list's entry is that archive ("GameData\<name>", beside civ64.exe) */
        wchar_t full[CIV64_PATH], rel[CIV64_PATH];
        int copied = 0, stale = gmodlist_find(&next, &id);
        HCURSOR was_cursor = SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_WAIT));
        error[0] = '\0';
        r = civ64_mod_import(&g_where, path, &id, full, rel, &copied, error, sizeof error);
        (void)SetCursor(was_cursor);
        if (r != 0 || civ64_mods_utf8(rel, path8, sizeof path8) != 0) {
            gmodid_free(&id);
            gmodlist_free(&next);
            mod_say(owner, error[0] ? error : "The graphics mod's name is too long.", MB_OK | MB_ICONWARNING);
            return -1;
        }
        {
            const wchar_t *base = wcsrchr(rel, L'\\');
            char b8[CIV64_PATH * 3];
            if (civ64_mods_utf8(base != NULL ? base + 1 : rel, b8, sizeof b8) == 0) {
                char more[CIV64_PATH * 3 + 96];
                snprintf(more, sizeof more, copied ? " It was copied into the GameData folder as %s." :
                                                     " It is %s in the GameData folder.", b8);
                strncat_s(text, sizeof text, more, _TRUNCATE);
            }
        }
        at = gmodlist_index_of_path(&next, path8);
        if (at < 0 && stale >= 0) {
            /* the entry whose archive is gone now names the new copy */
            host_free(next.entries[stale].path);
            next.entries[stale].path = (char *)host_alloc(strlen(path8) + 1u);
            strcpy(next.entries[stale].path, path8);
            at = stale;
        }
        if (at >= 0) {
            (void)gmodlist_set_id(&next, at, &id);
        } else {
            error[0] = '\0';
            at = gmodlist_add(&next, path8, &id, error, sizeof error);
        }
    }
    gmodid_free(&id);
    if (at < 0 || gmodlist_select(&next, at) != 0 || mods_commit(&next) != 0) {
        gmodlist_free(&next);
        (void)hw_message_box(owner, L"The list of graphics mods could not be saved.", HOST_CAPTIONW, MB_OK | MB_ICONERROR);
        return -1;
    }
    if (dup >= 0) {
        /* CUSTOM-02 (D8): "This mod is already in the list as <entry name>." and that entry is used */
        strcpy_s(text, sizeof text, error);
        strncat_s(text, sizeof text, " That entry is chosen.", _TRUNCATE);
    }
    if (chosen) {
        g_custom_on = 1;                       /* MODERN-48: Custom stays chosen, now with the new entry */
        g_custom_was = 1;
    }
    if (g_custom_on) {
        custom_show();
        save_settings();
    }
    if (g_add_quiet) return at;                /* MODERN-57: modern_offer's start goes on in the Custom style */
    strncat_s(text, sizeof text,
              !g_custom_on ? (custom_live() ? " Choose the Custom card to use it."
                                            : " Choose the Custom card, then restart civ64 to see it.") :
              custom_live() ? " The Custom card shows it now." : " Restart civ64 to see it.", _TRUNCATE);
    mod_say(owner, text, MB_OK | MB_ICONINFORMATION);
    return at;
}

/* MODERN-57 (the user's direction of 2026-11-14: Modern is no longer built in, a Modern pack is a download the player
 * adds to Custom's list): the remembered Modern style (graphics=modern, or MODERN-48's graphics=custom with the built-in
 * entry) becomes Custom with a Modern pack of the list: the selected entry when it is one, else the list's first Modern
 * pack, else GameData's Civ-Modern (.zip or folder) added as the entry "GameData\<name>" (a relative entry, resolved
 * beside civ64.exe by civ64_mods_wide, so it follows the program to another folder).  1 when Custom has one, 0 none. */
static int modern_migrate(void)
{
    GmodList next;
    wchar_t found[CIV64_PATH];
    int i, at = -1;
    if (gmodlist_selected(&g_mods) != NULL && (entry_kind(g_mods.selected) & HW_MOD_MODERN)) return 1;
    for (i = 0; i < (int)g_mods.count && at < 0; i++) {
        if (entry_kind(i) & HW_MOD_MODERN) at = i;
    }
    if (at < 0 && civ64_modern_pack(&g_where, found)) {
        size_t n = wcslen(g_where.exe_dir);
        const wchar_t *tail = n > 0u && _wcsnicmp(found, g_where.exe_dir, n) == 0 && found[n] == L'\\' ? found + n + 1 : found;
        char rel[CIV64_PATH * 3];
        char error[600];
        GmodId id;
        gmodid_init(&id);
        error[0] = '\0';
        if (civ64_mod_identity(found, &id, error, sizeof error) == 0 && (gmodid_kind(&id) & HW_MOD_MODERN) &&
            civ64_mods_utf8(tail, rel, sizeof rel) == 0) {
            gmodlist_init(&next);
            gmodlist_copy(&next, &g_mods);
            at = gmodlist_index_of_path(&next, rel);
            if (at >= 0) {
                (void)gmodlist_set_id(&next, at, &id);
            } else if ((at = gmodlist_add(&next, rel, &id, error, sizeof error)) < 0) {
                at = gmodlist_find(&next, &id);
            }
            if (at < 0 || gmodlist_select(&next, at) != 0 || mods_commit(&next) != 0) {
                gmodlist_free(&next);
                if (at >= 0 && (uint32_t)at >= g_mods.count) at = -1;   /* not saved: not in the run's list */
            }
        }
        gmodid_free(&id);
    }
    if (at < 0) return 0;
    if (at != g_mods.selected) {
        gmodlist_init(&next);
        gmodlist_copy(&next, &g_mods);
        if (gmodlist_select(&next, at) != 0 || mods_commit(&next) != 0) {
            gmodlist_free(&next);
            g_mods.selected = at;              /* for this run; found again at the next start */
        }
    }
    return 1;
}

/* MODERN-59 (the user's direction of 2026-11-14: mods live in GameData as single archives): the selected entry's mod
 * is gone (an older civ64's entry, "GameData\Civ-Modern" of a folder not there).  A Modern pack: GameData's own
 * Civ-Modern (.zip, else the folder) takes its place; with none there the run starts in the Windows graphics, the
 * entry kept for the player to fix in Options (GAMEDATA-61 fix: no question at the start, the user's rule of
 * 2026-11-14).  1 when the selected entry can be opened now (or another kind of mod, left to say why itself), 0: the
 * Windows graphics. */
static int entry_relink(void)
{
    const GmodEntry *e = gmodlist_selected(&g_mods);
    wchar_t p[CIV64_PATH], found[CIV64_PATH];
    if (e == NULL || (civ64_mods_wide(e->path, p) == 0 && GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES)) return 1;
    if (!(entry_kind(g_mods.selected) & HW_MOD_MODERN)) return 1;
    if (civ64_modern_pack(&g_where, found)) {
        size_t n = wcslen(g_where.exe_dir);
        const wchar_t *tail = n > 0u && _wcsnicmp(found, g_where.exe_dir, n) == 0 && found[n] == L'\\' ? found + n + 1 : found;
        char rel[CIV64_PATH * 3], error[600];
        GmodId id;
        GmodList next;
        gmodid_init(&id);
        if (civ64_mod_identity(found, &id, error, sizeof error) == 0 && (gmodid_kind(&id) & HW_MOD_MODERN) &&
            civ64_mods_utf8(tail, rel, sizeof rel) == 0) {
            gmodlist_init(&next);
            gmodlist_copy(&next, &g_mods);
            host_free(next.entries[g_mods.selected].path);
            next.entries[g_mods.selected].path = (char *)host_alloc(strlen(rel) + 1u);
            strcpy(next.entries[g_mods.selected].path, rel);
            (void)gmodlist_set_id(&next, g_mods.selected, &id);
            if (mods_commit(&next) != 0) gmodlist_free(&next);   /* not saved: found again at the next start */
            gmodid_free(&id);
            return 1;
        }
        gmodid_free(&id);
    }
    return 0;
}

/* ---- MODERN-57: the mod kit (present/pkit.h; docs/ext-MODKIT-record.md) ---------------------------------------- */
typedef struct KitSink {
    wchar_t dir[CIV64_PATH];
} KitSink;

/* rel ('/' separated) beside the kit folder: 0, or -1 */
static int kit_path(const KitSink *k, const char *rel, wchar_t out[CIV64_PATH])
{
    wchar_t w[CIV64_PATH];
    size_t n = wcslen(k->dir), i;
    if (!MultiByteToWideChar(CP_UTF8, 0, rel, -1, w, CIV64_PATH) || n + 1u + wcslen(w) + 1u > CIV64_PATH) return -1;
    for (i = 0; w[i]; i++) {
        if (w[i] == L'/') w[i] = L'\\';
    }
    swprintf(out, CIV64_PATH, L"%s\\%s", k->dir, w);
    return 0;
}

static int kit_write(void *ctx, const char *rel, const uint8_t *data, size_t n)
{
    const KitSink *k = (const KitSink *)ctx;
    wchar_t p[CIV64_PATH];
    wchar_t *slash;
    HANDLE h;
    DWORD done = 0u;
    BOOL ok;
    if (kit_path(k, rel, p) != 0 || n > 0x7FFFFFFFu) return -1;
    slash = wcsrchr(p, L'\\');
    if (slash != NULL && slash > p + wcslen(k->dir)) {
        *slash = L'\0';
        (void)CreateDirectoryW(p, NULL);       /* ref, ctx */
        *slash = L'\\';
    }
    h = CreateFileW(p, GENERIC_WRITE, 0u, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return -1;
    ok = WriteFile(h, data, (DWORD)n, &done, NULL) && done == (DWORD)n;
    ok = CloseHandle(h) && ok;
    return ok ? 0 : -1;
}

static int kit_exists(void *ctx, const char *rel)
{
    wchar_t p[CIV64_PATH];
    DWORD a;
    if (kit_path((const KitSink *)ctx, rel, p) != 0) return 0;
    a = GetFileAttributesW(p);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* the kit's folder remembered (the cfg's mod_kit: the provenance on from the next start, modern_start) */
static void kit_remember(const wchar_t *dir)
{
    Civ64Cfg next = g_cfg;
    wcscpy_s(g_kit_dir, CIV64_PATH, dir);
    if (civ64_cfg_set(&next, "mod_kit", dir) == 0) (void)civ64_cfg_commit(&g_cfg, &next);
}

/* the kit written into dir: the page and the references when full, then this screen's context pictures; a message
 * says what was done (quiet: --mod-kit's, to stderr in the tests' quiet mode as every message).  1, or 0 (no page) */
static int kit_make(void *owner, const wchar_t *dir, int full)
{
#if CIV_OBSERVER
    KitSink k;
    PkitSink o;
    PkitStats st;
    PkitShot shot;
    wchar_t text[2048];
    int shot_ok;
    memset(&st, 0, sizeof st);
    wcscpy_s(k.dir, CIV64_PATH, dir);
    o.ctx = &k;
    o.write = kit_write;
    o.exists = kit_exists;
    if (!CreateDirectoryW(dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        (void)hw_message_box(owner, L"The mod kit's folder cannot be created.", HOST_CAPTIONW, MB_OK | MB_ICONERROR);
        return 0;
    }
    if (full && pkit_write_page(&o, &st) != 0) {
        (void)hw_message_box(owner, L"The mod kit's page cannot be written in that folder.", HOST_CAPTIONW,
                             MB_OK | MB_ICONERROR);
        return 0;
    }
    if (full) (void)pkit_write_refs(&o, &st);
    if (!full && !kit_exists(&k, "index.html")) {
        (void)pkit_write_page(&o, &st);       /* the folder emptied since: the page again (the references too) */
        (void)pkit_write_refs(&o, &st);
        full = 1;
    }
    shot_ok = pkit_shot_take(&shot) == 0;
    if (shot_ok) {
        (void)pkit_write_contexts(&o, &shot, &st);
        pkit_shot_free(&shot);
    }
    kit_remember(dir);
    if (full) {
        swprintf(text, 2048,
                 L"The Modern mod kit is in %s.\n\nOpen index.html in a web browser: it lists the %d pictures, tiles, "
                 L"fonts and colours a Modern pack can supply, with the Windows picture of each (%d cut from your game "
                 L"files%s) and a check for a pack you make.\n\n%s",
                 dir, st.items, st.refs, st.ref_fail ? L"; some could not be read" : L"",
                 shot_ok ? L"" : L"Pictures of where each item is used need the Modern graphics prepared from the start: "
                                 L"restart civ64 (it remembers the kit), then use \x201C" L"Add screen to mod kit\x201D.");
    } else {
        text[0] = L'\0';
    }
    if (shot_ok) {
        wchar_t more[512];
        swprintf(more, 512,
                 L"This screen shows %d of the items; %d new pictures of where they are used were added (%d items have "
                 L"one now).  Go to other screens and choose \x201C" L"Add screen to mod kit\x201D in the window menu "
                 L"(Alt+Space) to add theirs.",
                 st.ctx_seen, st.ctx_new, st.ctx_have);
        wcscat_s(text, 2048, more);
    }
    if (st.write_fail) wcscat_s(text, 2048, L"\n\nSome files could not be written.");
    if (g_kit_quiet) {
        fprintf(stderr, "mod kit: page %d refs %d ref_fail %d seen %d new %d have %d write_fail %d shot %d\n", full,
                st.refs, st.ref_fail, st.ctx_seen, st.ctx_new, st.ctx_have, st.write_fail, shot_ok);
        return 1;
    }
    (void)hw_message_box(owner, text, HOST_CAPTIONW, MB_OK | MB_ICONINFORMATION);
    return 1;
#else
    (void)dir;
    (void)full;
    (void)hw_message_box(owner, L"The mod kit is not in this build.", HOST_CAPTIONW, MB_OK | MB_ICONINFORMATION);
    return 0;
#endif
}

/* Options, Custom, "Create mod kit...": a folder chosen (a new folder may be made in the picker), the kit written */
static int mod_kit_create(void *owner)
{
    BROWSEINFOW bi;
    PIDLIST_ABSOLUTE pidl;
    wchar_t dir[MAX_PATH];
    HRESULT co = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    int r = 0;
    memset(&bi, 0, sizeof bi);
    bi.hwndOwner = (HWND)owner;
    bi.lpszTitle = L"Choose an empty folder for the Modern mod kit (Make New Folder makes one).";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    pidl = SHBrowseForFolderW(&bi);
    if (pidl != NULL) {
        if (SHGetPathFromIDListW(pidl, dir)) r = kit_make(owner, dir, 1);
        CoTaskMemFree(pidl);
    }
    if (SUCCEEDED(co)) CoUninitialize();
    return r;
}

/* the window menu's "Add screen to mod kit": this screen's context pictures into the remembered kit (none yet: the
 * kit made first) */
static int mod_kit_screen(void *owner)
{
    if (g_kit_dir[0] == L'\0') return mod_kit_create(owner);
    return kit_make(owner, g_kit_dir, 0);
}

/* CUSTOM-03: the hooks (host_win32.h HwCustomHooks).  MODERN-48: the hooks' entry 0 is the built-in Modern entry, the
 * list's entry i the hooks' i + 1 (MODERN-57: only in a run given its own pack, hb) */
static int hook_count(void)
{
    return (int)g_mods.count + hb();
}

static const wchar_t *hook_name(int i)
{
    static wchar_t w[CIV64_PATH];
    char name[CIV64_PATH * 3];
    if (hb() && i == 0) return L"Modern (this run's pack)";   /* MODERN-48, MODERN-57: the command line's */
    i -= hb();
    if (i < 0 || (uint32_t)i >= g_mods.count) return L"";
    gmodlist_entry_name(g_mods.entries[i].path, name, sizeof name);
    if (!MultiByteToWideChar(CP_UTF8, 0, name, -1, w, CIV64_PATH)) w[0] = L'\0';
    return w;
}

static int hook_selected(void)
{
    return builtin_used() ? 0 : g_mods.selected < 0 ? -1 : g_mods.selected + hb();
}

static const wchar_t *hook_reason(void)
{
    return g_custom_why;
}

/* the Modern card: GameData's pack */
static int hook_modern_state(void)
{
#if CIV_OBSERVER
    if (civ_ok()) return HW_SOURCE_READY;
    return g_civ_pack[0] != L'\0' ? HW_SOURCE_CONFIGURED : 0;
#else
    return HW_SOURCE_NOT_BUILT;
#endif
}

static int hook_action(int what, int i, void *owner)
{
    switch (what) {
    case HW_CUSTOM_ADD: {
        int at = custom_add(owner);
        return at >= 0 ? at + hb() : at;       /* MODERN-48: the hooks' index */
    }
    case HW_CUSTOM_USE:
        return i >= 0 && custom_use(i - hb(), owner) == 0;   /* MODERN-48: 0 the built-in entry (-1) */
    case HW_CUSTOM_KIT:
        return mod_kit_create(owner);          /* MODERN-57 */
    case HW_CUSTOM_KIT_SCREEN:
        return mod_kit_screen(owner);
    case HW_CUSTOM_REMOVE: {
        GmodList next;
        int was;
        if (i < hb()) return 0;                /* MODERN-48: the built-in entry is never removed */
        i -= hb();
        was = i == g_mods.selected;
        if ((uint32_t)i >= g_mods.count) return 0;
        gmodlist_init(&next);
        gmodlist_copy(&next, &g_mods);
        if (gmodlist_remove(&next, i) != 0 || mods_commit(&next) != 0) {
            gmodlist_free(&next);
            (void)hw_message_box(owner, L"The list of graphics mods could not be saved.", HOST_CAPTIONW,
                                 MB_OK | MB_ICONERROR);
            return 0;
        }
        if (was && g_custom_on) {
            (void)none_show();                 /* MODERN-48, MODERN-57: nothing selected: the run's pack or Windows */
        }
        return 1;
    }
    case HW_CUSTOM_CHOOSE: {
        const GmodEntry *e = gmodlist_selected(&g_mods);
        if (builtin_used()) return builtin_show();   /* MODERN-48 (the dialog takes the Modern command's path itself) */
        if (e == NULL || entry_bad(e)) return 0;
        g_custom_on = 1;
        g_custom_was = 1;
        custom_show();
        save_settings();
        return 1;
    }
    case HW_CUSTOM_LEAVE:
        (void)i;
        if (!g_custom_on && g_pack != 2) return 0;
        g_custom_on = 0;
        civ_pack_back();
        save_settings();                       /* the style shown now; the card's own switch saves again */
        return 1;
    default:
        return 0;
    }
}

#if CIV_OBSERVER
static int g_dos_chosen = -1;                 /* the DOS card the player chose last in this run (the driver), -1: none */
#endif

/* Ctrl+Shift+Backspace with Custom: the styles 0..4, Modern (GameData's pack), Custom (a Modern pack shown at once);
 * a CivWin or CivDOS mod of the run is Custom in its profile's step.  0: none of this applies (the profiles' cycle).
 * MODERN-48: Modern once: GameData's Modern only while the built-in entry is in use (then the profiles' cycle, its
 * Modern step being Custom's), a Modern pack of the list only while it is in use */
static int hook_cycle(void)
{
#if CIV_OBSERVER
    int live = !builtin_used() && custom_live() && (entry_kind(g_mods.selected) & HW_MOD_MODERN) != 0;
    int modrun = g_mod_custom && gmod_active() != NULL;
    int cur, step, cand = -1;
    if (builtin_used() && g_pack != 2 && !modrun) return 0;
    cur = present_profile_to_come();
    if (cur == PRESENT_PROFILE_MODERN && g_pack == 2) cur = 6;
    if (cur == PRESENT_PROFILE_DOS && !g_custom_on) {   /* MODERN-52: DOS VGA, DOS EGA, PC-98, then the next style */
        int d;
        for (d = present_dos_driver_to_come() + 1; d < PDOSX_INSTANCES; d++) {
            if (present_dos_driver_ready(d) && present_request_dos_driver(d) == 0) {
                g_dos_chosen = d;
                save_settings();
                return 1;
            }
        }
    }
    for (step = 1; step <= 7; step++) {
        int c = (cur + step) % 7;
        if (c == 6 ? live : c == PRESENT_PROFILE_MODERN ? builtin_used() && civ_ok() : present_profile(c) != NULL) {
            cand = c;
            break;
        }
    }
    if (cand < 0) return 1;
    if (cand == 6) {
        g_custom_on = 1;
        g_custom_was = 1;
        custom_show();
    } else {
        civ_pack_back();
        if (cand == PRESENT_PROFILE_DOS) {
            (void)present_request_dos_driver(0);   /* MODERN-52: the cycle enters DOS at its VGA driver */
            g_dos_chosen = 0;
        }
        g_custom_switching = 1;
        hw_player_profile(cand);
        g_custom_switching = 0;
        g_custom_on = modrun && cand == mod_base();
        g_custom_was |= g_custom_on;
    }
    save_settings();
    return 1;
#else
    return 0;
#endif
}

/* an entry's kind for the list, with HW_MOD_NOW when it could be shown in this run once used */
static int hook_kind(int i)
{
    if (hb() && i == 0) return HW_MOD_MODERN | HW_MOD_BUILTIN | (civ_ok() ? HW_MOD_NOW : 0);   /* MODERN-48 */
    i -= hb();
    return entry_kind(i) | (entry_live(i) ? HW_MOD_NOW : 0);
}

static const HwCustomHooks g_custom_hooks = {hook_count, hook_name, hook_kind, hook_selected, custom_state,
                                             hook_reason, hook_modern_state, hook_action, hook_cycle};

/* MODS-66 (the user's direction of 2026-11-21: the tile mods shipped in GameData are in Custom's list by themselves,
 * as GameData's Modern pack is): every GameData\Mod-*.zip beside civ64.exe that is a CivWin or CivDOS mod and not in
 * the list yet is added as the relative entry "GameData\<name>" (resolved beside civ64.exe, so it follows the
 * program), never selected here.  Each name is offered once: civ64.cfg's gamedata_mods remembers the names seen
 * ("|a.zip|b.zip|", lower case), so a mod the player removed from the list stays removed.  A name that no longer
 * fits the key's value is left to Options, Add mod. */
static void gamedata_mods_adopt(void)
{
    WIN32_FIND_DATAW fd;
    HANDLE h;
    wchar_t pat[CIV64_PATH];
    wchar_t seen[CIV64_CFG_VALUE];
    const wchar_t *was = civ64_cfg_get(&g_cfg, "gamedata_mods");
    GmodList next;
    int listed = 0, noted = 0, modern_at = -1;
    if (g_where.exe_dir[0] == L'\0' ||
        swprintf(pat, CIV64_PATH, L"%s\\%s\\Mod-*.zip", g_where.exe_dir, CIV64_GAMEDATA) < 0) return;
    seen[0] = L'\0';
    if (was != NULL && wcslen(was) < CIV64_CFG_VALUE) wcscpy(seen, was);
    if (seen[0] == L'\0') wcscpy(seen, L"|");
    h = FindFirstFileW(pat, &fd);
    gmodlist_init(&next);
    gmodlist_copy(&next, &g_mods);
    if (h != INVALID_HANDLE_VALUE) do {
        wchar_t key[300], relw[CIV64_PATH], full[CIV64_PATH];
        char rel[CIV64_PATH * 3];
        char error[600];
        GmodId id;
        size_t k = wcslen(fd.cFileName);
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || k > 200u || wcschr(fd.cFileName, L'|') != NULL) continue;
        (void)swprintf(key, 300, L"|%s|", fd.cFileName);
        (void)_wcslwr_s(key, 300);
        if (wcsstr(seen, key) != NULL) continue;
        if (wcslen(seen) + k + 2u >= CIV64_CFG_VALUE) continue;
        if (swprintf(relw, CIV64_PATH, L"%s\\%s", CIV64_GAMEDATA, fd.cFileName) < 0 ||
            swprintf(full, CIV64_PATH, L"%s\\%s", g_where.exe_dir, relw) < 0 ||
            civ64_mods_utf8(relw, rel, sizeof rel) != 0) continue;
        wcscat(seen, key + 1);                 /* "name|" */
        noted = 1;
        if (gmodlist_index_of_path(&next, rel) >= 0) continue;
        gmodid_init(&id);
        error[0] = '\0';
        if (civ64_mod_identity(full, &id, error, sizeof error) == 0 && !(gmodid_kind(&id) & HW_MOD_MODERN) &&
            (gmodid_kind(&id) & (HW_MOD_CIVWIN | HW_MOD_CIVDOS)) && gmodlist_find(&next, &id) < 0 &&
            gmodlist_add(&next, rel, &id, error, sizeof error) >= 0) {
            listed++;
        }
        gmodid_free(&id);
    } while (FindNextFileW(h, &fd));
    if (h != INVALID_HANDLE_VALUE) (void)FindClose(h);
    {
        /* DISPLAY-69 (P; the user's report of 2026-11-26 on the Mac: "Modern is not presented among the graphics
         * mods", "I am not being able to select Custom"; the same gap here): GameData's own Modern pack joins the
         * list as the tile mods do, once (its name in gamedata_mods), and is the selected entry when none is, so the
         * Custom card can show it */
        wchar_t found[CIV64_PATH], key[300];
        if (civ64_modern_pack(&g_where, found)) {
            size_t n = wcslen(g_where.exe_dir);
            const wchar_t *tail = n > 0u && _wcsnicmp(found, g_where.exe_dir, n) == 0 && found[n] == L'\\' ? found + n + 1 : found;
            const wchar_t *base = wcsrchr(found, L'\\') != NULL ? wcsrchr(found, L'\\') + 1 : found;
            char rel[CIV64_PATH * 3];
            char error[600];
            if (wcslen(base) <= 200u && wcschr(base, L'|') == NULL && civ64_mods_utf8(tail, rel, sizeof rel) == 0) {
                (void)swprintf(key, 300, L"|%s|", base);
                (void)_wcslwr_s(key, 300);
                if (wcsstr(seen, key) == NULL && wcslen(seen) + wcslen(key) < CIV64_CFG_VALUE) {
                    wcscat(seen, key + 1);
                    noted = 1;
                    if (gmodlist_index_of_path(&next, rel) < 0) {
                        GmodId id;
                        int at;
                        gmodid_init(&id);
                        error[0] = '\0';
                        if (civ64_mod_identity(found, &id, error, sizeof error) == 0 && (gmodid_kind(&id) & HW_MOD_MODERN) &&
                            gmodlist_find(&next, &id) < 0 && (at = gmodlist_add(&next, rel, &id, error, sizeof error)) >= 0) {
                            listed++;
                            if (g_mods.selected < 0) modern_at = at;
                        }
                        gmodid_free(&id);
                    }
                }
            }
        }
    }
    if (listed) {
        int sel = modern_at >= 0 ? modern_at : g_mods.selected;
        if (gmodlist_select(&next, sel) != 0 && sel >= 0) {
            gmodlist_free(&next);
            return;
        }
        if (mods_commit(&next) != 0) {         /* not saved: offered again at the next start */
            gmodlist_free(&next);
            return;
        }
    } else {
        gmodlist_free(&next);
    }
    if (noted && civ64_cfg_set(&g_cfg, "gamedata_mods", seen) == 0) (void)civ64_cfg_save(&g_cfg);
}

/* The run's mod, before the emulation and the DOS store: --graphics-mod (a failure stops civ64 with its message;
 * for its run only, the list unchanged), else, in a run that starts in the Custom style (custom), the list's selected
 * entry: a CivWin or CivDOS mod opened here (one that cannot be used now is marked so: the Custom card says why), a
 * Modern pack left to modern_start.  CUSTOM-01: the list is loaded first and MOD-04's graphics_mod migrated into it
 * (civ64_mods_start); CUSTOM-03: a migrated mod starts in the Custom style when the remembered style was Windows, DOS
 * or none (MOD-04 showed it there).  An entry whose identity is not known yet (a migrated one) gets it when it is
 * used.  Without either nothing is read. */
static void graphics_mod_start(const Civ64Options *opt, int custom, void (*stop)(const char *))
{
    const GmodEntry *e;
    wchar_t chosen[CIV64_PATH];
    const wchar_t *path = NULL;
    const wchar_t *was = civ64_cfg_get(&g_cfg, "graphics");
    Gmod *m;
    char error[600];
    int kind = 0;
    g_mod_where[0] = L'\0';
    gmodlist_init(&g_mods);
    if (civ64_mods_start(g_where.user_root, &g_cfg, &g_mods) == 1 && opt->graphics < 0 &&
        (was == NULL || wcscmp(was, L"windows") == 0 || wcsncmp(was, L"dos", 3) == 0)) {
        custom = 1;
    }
    if (!opt->graphics_mod[0]) gamedata_mods_adopt();   /* MODS-66 */
    if (!opt->graphics_mod[0] && g_mods.selected >= 0 && opt->graphics == PRESENT_PROFILE_MODERN) {
        g_mods.selected = -1;                  /* MODERN-48: --graphics modern: the run's own pack, for its run only */
    } else if (!opt->graphics_mod[0] && opt->graphics < 0 && !opt->modern_pack[0] && was != NULL &&
               (wcscmp(was, L"modern") == 0 || (wcscmp(was, L"custom") == 0 && g_mods.selected < 0))) {
        /* MODERN-57: the remembered Modern style (graphics=modern, or MODERN-48's custom with the built-in entry) is
         * Custom with a Modern pack of the list now (modern_migrate), else the Windows graphics (GAMEDATA-61 fix: no
         * question at the start, the user's rule of 2026-11-14; a pack is added in Options, Custom) */
        int mig = modern_migrate();
        (void)civ64_cfg_set(&g_cfg, "graphics", mig ? L"custom" : L"windows");
        (void)civ64_cfg_save(&g_cfg);
        was = NULL;
        custom = mig;
    }
    if (custom && !opt->graphics_mod[0] && !opt->modern_pack[0] && opt->graphics < 0 && !entry_relink()) {
        custom = 0;                            /* MODERN-59: the gone pack: the Windows graphics for this run; the entry
                                                * and the remembered style kept for Options (GAMEDATA-61 fix) */
    }
    e = gmodlist_selected(&g_mods);
    g_custom_on = custom && !opt->graphics_mod[0] && e != NULL;   /* MODERN-48: none selected: the built-in entry */
    g_start_builtin = custom && !opt->graphics_mod[0] && e == NULL;
    g_custom_was = g_custom_on;
    if (opt->graphics_mod[0]) {
        path = opt->graphics_mod;
    } else if (g_custom_on && e != NULL && civ64_mods_wide(e->path, chosen) == 0) {
        kind = entry_kind(g_mods.selected);
        if (kind == 0) {                       /* not known yet: its identity now */
            GmodId id;
            GmodList next;
            gmodid_init(&id);
            if (civ64_mod_identity(chosen, &id, error, sizeof error) == 0) {
                gmodlist_init(&next);
                gmodlist_copy(&next, &g_mods);
                (void)gmodlist_set_id(&next, g_mods.selected, &id);
                if (mods_commit(&next) != 0) gmodlist_free(&next);   /* not saved: found again at the next start */
                e = gmodlist_selected(&g_mods);
                kind = entry_kind(g_mods.selected);
            }
            gmodid_free(&id);
        }
        if (kind & HW_MOD_MODERN) {
            g_start_pack = 1;
            return;
        }
        path = chosen;
    }
    if (path == NULL || path[0] == L'\0') return;
    m = (Gmod *)host_alloc(sizeof *m);         /* never NULL (host.h); gmod_activate frees it with host_free */
    gmod_init(m);
    error[0] = '\0';
    if (civ64_mod_open(path, m, error, sizeof error) != 0) {
        host_free(m);
        if (opt->graphics_mod[0]) stop(error[0] ? error : "The graphics mod could not be opened.");
        mark_bad(e, error);                    /* the Custom card says why */
        return;
    }
    if (!opt->graphics_mod[0]) {
        int i;
        for (i = 0; i < m->count; i++) {
            g_mod_parts |= m->files[i].kind == GMOD_WIN ? HW_MOD_CIVWIN : HW_MOD_CIVDOS;
        }
        g_mod_custom = 1;
    }
    gmod_activate(m);
    wcscpy_s(g_mod_where, CIV64_PATH, path);
}

static int g_options_pending[7];
static void options_browse(int source, void *owner)
{
    int chosen;
    if (source < 0 || source > 6) return;
    chosen = source == 6 ? locate_snes_for(owner) : source == 5 ? locate_pc98_for(owner) :
             source == 4 ? locate_atari_for(owner) : source == 2 ? locate_amiga_for(owner) : civ64_locate_options_choose(source, &g_where, &g_cfg, owner);
    if (chosen) {
        g_options_pending[source] = 1;
        if (source == 1) present_set_dos_located(1);
    }
}
static const wchar_t *options_path(int source)
{
    static const char *const keys[] = {"windows_data", "dos_data", "amiga_data", "music_data", "atari_data", "pc98_data", "snes_data"};
    if (source < 0 || source > 6) return L"";
    if (g_options_pending[source]) {
        /* GAMEDATA-61: the files chosen are GameData's archive now (no location is kept) */
        static const int eds[] = {CIV64_ED_WINDOWS, CIV64_ED_DOS, CIV64_ED_AMIGA, CIV64_ED_MUSIC, CIV64_ED_ATARI,
                                  CIV64_ED_PC98, CIV64_ED_SNES};
        static wchar_t archive[CIV64_PATH];
        const wchar_t *saved = civ64_cfg_get(&g_cfg, keys[source]);
        if (saved != NULL && saved[0] != 0) return saved;
        return civ64_gamedata(&g_where, civ64_edition_zip(eds[source]), archive) ? archive : L"";
    }
    switch (source) {
    case 0: return g_found.win_from;
    case 1: return g_found.dos_from;
    case 2: return g_amiga.where;
    case 4: return g_atari.where;
    case 5: return g_pc98.where;
    case 6: return g_snes_where;
    default: return g_found.ams_from;
    }
}
/* OPT-STATE-002: the location this run's files came from (the loaded origin), whatever was saved since */
static const wchar_t *options_loaded(int source)
{
    switch (source) {
    case 0: return g_found.win_from;
    case 1: return g_found.dos_from;
    case 2: return g_amiga.where;
    case 3: return g_found.ams_from;
    case 4: return g_atari.where;
    case 5: return g_pc98.where;
    case 6: return g_snes_where;
    default: return L"";
    }
}
static int options_state(int source)
{
    int ready;
    const wchar_t *path;
    if (source < 0 || source > 6) return 0;
    path = options_path(source);
    ready = source == 0 ? 1 : source == 1 ? pdos_assets_status() == PDOS_OK :
            source == 2 ? present_profile(PRESENT_PROFILE_AMIGA) != NULL :
            source == 4 ? present_profile(PRESENT_PROFILE_ATARI_ST) != NULL :
            source == 5 ? pdos_p98_store_ready() && pdos_assets_status() == PDOS_OK :   /* OPT-GFX-PC98-03: the card */
            source == 6 ? psnes_audio_ready() || psnes_gfx_ready() :
            hw_alt_sounds_available();
#if !CIV_OBSERVER
    if (source == 1 || source == 2 || source == 4 || source == 5 || source == 6)
        return HW_SOURCE_NOT_BUILT | (g_options_pending[source] ? HW_SOURCE_RESTART : 0) |
               (path != NULL && path[0] ? HW_SOURCE_CONFIGURED : 0);   /* OPT-STATE-001: the build's reason */
#endif
    if (((source == 1 || source == 2 || source == 4) && (pbuilt_editions() & PBUILT_DOS) == 0u) ||
        (source == 5 && pbuilt_editions() != (PBUILT_DOS | PBUILT_PC98))) {
        return HW_SOURCE_NOT_BUILT | (path != NULL && path[0] ? HW_SOURCE_CONFIGURED : 0);   /* pbuilt.h */
    }
    return (ready ? HW_SOURCE_READY : 0) | (g_options_pending[source] ? HW_SOURCE_RESTART : 0) |
           (path != NULL && path[0] ? HW_SOURCE_CONFIGURED : 0) |
           (source==4&&ready&&patari_warning()[0]?HW_SOURCE_INCOMPLETE:0);
}
#if CIV_OBSERVER
static int g_chosen = -1;                     /* the player's last profile switch, -1: none (D3) */
static int g_zoom_chosen = -99;               /* the player's last zoom level, -99: none (M) */
static int g_wheel_chosen = -1;               /* the player's last "Mouse wheel zooms" state, -1: none (LP) */
static int g_windowless_chosen = -1;          /* extension WL: the player's last "Windowless play" state, -1: none */
#endif
static int g_subtype_chosen = -1;             /* OPT-DISPLAY-MODEL-03: the player's windowed subtype, -1: none */
static int g_native_menu_chosen = -1;         /* OPT-DISPLAY-NATIVE-MENU: the player's "OS native menu", -1: none */
static int g_aspect_chosen = -1;              /* UX3: the player's last 4:3 item state in this run, -1: none */
static int g_aspect_play_chosen = -1;         /* extension A43: likewise the 4:3 DOS gameplay item */
static int g_crt_chosen = -1;                 /* extension CRT: the player's last "CRT scanlines" state, -1: none */
static int g_one_chosen = -1;                 /* 1:1: the player's last "1:1 pixels in gameplay" state, -1: none */
static int g_tool_chosen = -1;                /* MODERN-56: the player's last "Draw World Map and Status Windows at" */
static int g_popup_chosen = -1;               /* MODERN-47: the player's last "Draw popup content at" (1..3), -1: none */
static int g_audio_chosen = -1;               /* OPT-AUDIO-CORE-02: the player's last audio source (PAUDIO_*), -1: none */
static Civ64SiWin32 g_si;                     /* extension SI: the single-instance lock, held to the end */

static void fail(const char *text)
{
    host_message(HOST_CAPTION, text);
    ExitProcess(2);
}

/* UNITS-64 (docs/units-ini-record.md): units.ini beside civ64.exe, if there; its problems in one message.
 * A file without problems changes the unit table without a message. */
static void units_ini(void)
{
    wchar_t dir[CIV64_PATH], path[CIV64_PATH + 16];
    uint32_t n = 0;
    uint8_t *b;
    if (civ64_exe_dir(dir) != 0 || swprintf(path, sizeof path / sizeof path[0], L"%ls\\units.ini", dir) < 0) return;
    if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) return;
    b = whole_file(path, 65536u, &n);
    if (b == NULL) {
        host_message(HOST_CAPTION, "units.ini could not be read (empty, larger than 64 KB or locked); "
                                   "the game uses its original unit rules.");
        return;
    }
    {
        static char warn[2048];
        char name[64], text[2400];
        int changed = civ64_units_parse((const char *)b, n, warn, sizeof warn, name, sizeof name);
        free(b);
        if (warn[0] != 0) {
            (void)snprintf(text, sizeof text,
                           "units.ini%s%s%s: %d unit%s changed for new games.\n\nProblems found:\n%s",
                           name[0] ? " (" : "", name, name[0] ? ")" : "", changed, changed == 1 ? "" : "s", warn);
            host_message(HOST_CAPTION, text);
        }
    }
}

/* ---- FORUM-63 (state63; civ64_state.h): what the Save States need of this file ---- */
static wchar_t g_state_saves[CIV64_PATH];     /* the save folder */
static int g_state_target = -1;               /* a restore's graphics style, shown when the game is there (-1: none) */
static int g_si_checked;                      /* the single-instance lock is this process's to give up */

/* the command line's values the player has changed in this run (save_settings writes their keys then) */
static unsigned state_drop(void)
{
    unsigned d = 0u;
    if (g_custom_on || g_custom_was) {
        d |= CIV64_STATE_DROP_GRAPHICS;
    }
#if CIV_OBSERVER
    if (g_chosen >= 0) {
        d |= CIV64_STATE_DROP_GRAPHICS;
    }
    if (g_zoom_chosen != -99) {
        d |= CIV64_STATE_DROP_ZOOM;
    }
    if (g_windowless_chosen >= 0) {
        d |= CIV64_STATE_DROP_WINDOWLESS;
    }
#endif
    if (g_crt_chosen >= 0) {
        d |= CIV64_STATE_DROP_CRT;
    }
    if (g_aspect_chosen >= 0 || g_aspect_play_chosen >= 0) {
        d |= CIV64_STATE_DROP_ASPECT;
    }
    return d;
}

/* extension SI's lock handed to a restore's new process (0), or taken again when that process did not come (1) */
static void state_instance(int hold)
{
    if (!g_si_checked) {
        return;                                /* --multi-instance: no lock */
    }
    if (!hold) {
        if (g_si.map != NULL) {
            (void)CloseHandle((HANDLE)g_si.map);
            g_si.map = NULL;
        }
        if (g_si.mutex != NULL) {
            (void)CloseHandle((HANDLE)g_si.mutex);   /* its last handle: the lock is free */
            g_si.mutex = NULL;
        }
    } else {
        Civ64SiOps ops;
        char t[CIV64_SI_TEXT];
        char c[CIV64_SI_CAPTION];
        civ64_si_win32(&ops, &g_si, NULL);
        if (ops.acquire(ops.ctx) == 1 && civ64_si_game_texts(t, c) == 0) {
            civ64_si_publish_texts(&g_si, t, c);
        }
    }
}

/* a restore's game is there (or failed): the run's graphics style in place of the Windows graphics it loaded under;
 * not the player's switch, so nothing is remembered */
static void state_show(int failed)
{
    (void)failed;
    if (g_state_target >= 0 && g_state_target != PRESENT_PROFILE_WINDOWS) {
        (void)present_player_profile(g_state_target);
        hw_update_menu();
    }
    g_state_target = -1;
}

/* a remembered presentation setting: its value's index in names, or -1 */
static int remembered(const char *key, const wchar_t *const *names, int count)
{
    const wchar_t *v = civ64_cfg_get(&g_cfg, key);
    int i;
    for (i = 0; v != NULL && i < count; i++) {
        if (wcscmp(v, names[i]) == 0) {
            return i;
        }
    }
    return -1;
}

/* PRESENT_* order; a remembered "stretch" (removed in phase G, F105) reads as absent: integer */
static const wchar_t *const g_policies[] = {L"integer", L"fit"};
/* FILTER-65: PresentFilter order; an earlier build reads "smooth" or "scalenx" as absent: nearest */
static const wchar_t *const g_filters[] = {L"nearest", L"sharp", L"smooth", L"scalenx"};
#if CIV_OBSERVER
/* PRESENT_PROFILE_* order (extension D3): the key graphics; anything else reads as absent */
static const wchar_t *const g_graphics[] = {L"windows", L"dos", L"amiga", L"atarist", L"snes", L"modern"};   /* MODERN-03c: [5] */
/* level + 7 (extension M, draft D 13; unit ZF, the user's request of 2026-12-22): the key map_zoom_step; anything else
 * reads as absent.  The earlier builds' keys: map_zoom held half, three quarters, normal, one and a half and double as
 * -2..2 (g_zooms_5), zoom half, normal and double as -1, 0, 1 (g_zooms_3) */
static const wchar_t *const g_zooms[] = {L"-7", L"-6", L"-5", L"-4", L"-3", L"-2", L"-1", L"0",
                                         L"1",  L"2",  L"3",  L"4",  L"5",  L"6",  L"7"};
static const wchar_t *const g_zooms_5[] = {L"-2", L"-1", L"0", L"1", L"2"};
static const wchar_t *const g_zooms_3[] = {L"-1", L"0", L"1"};
#endif

/* the player changed a presentation setting (system menu, Alt+Enter): remembered in civ64.cfg */
/* OPT-STATE-003 (docs/options-save-record.md): every save stages the run's values on a copy of the saved set (g_cfg
 * is always what civ64.cfg holds) and commits it; any refused key or a failed write discards the copy, so a later
 * source location's save cannot carry these values.  The values stay in use; the next save, or the Options dialog's
 * Retry save, stages them again.  The host keeps the outcome for the dialog (hw_settings_saved); no message box. */
static void save_settings(void)
{
    Civ64Cfg next = g_cfg;
    int policy;
    int filter;
    int aspect;
    int bad = 0;
    int saved;
    present_get_options(&policy, &filter, &aspect);
    (void)aspect;                              /* UX3: the aspect only as the player chose it (below) */
    bad |= civ64_cfg_set(&next, "scale_mode", g_policies[policy == PRESENT_FIT ? 1 : 0]);
    bad |= civ64_cfg_set(&next, "filter", g_filters[filter >= 0 && filter <= PRESENT_SCALENX ? filter : 0]);
    /* extension UX3: aspect_4_3 only after the player's menu change in this run (never --aspect alone,
     * never the default); the keys of earlier builds, aspect and aspect_320x200, go at every save */
    bad |= civ64_cfg_set_aspect(&next, g_aspect_chosen);
    bad |= civ64_cfg_set_aspect_play(&next, g_aspect_play_chosen);   /* extension A43: likewise */
    if (g_audio_chosen >= 0 && paudio_key(g_audio_chosen) != NULL) {
        /* OPT-AUDIO-CORE-02: the player's audio source as audio_source, and for the builds before it as alt_sounds
         * (extension AMS: "1" Custom, "0" any other); a Custom pack chosen at a start removes both (Custom) */
        bad |= civ64_cfg_set(&next, "audio_source", paudio_key(g_audio_chosen));
        bad |= civ64_cfg_set(&next, "alt_sounds", g_audio_chosen == PAUDIO_CUSTOM ? L"1" : L"0");
    }
    if (g_crt_chosen >= 0) {
        /* extension CRT: the player's "CRT scanlines"; --crt alone is never written */
        bad |= civ64_cfg_set(&next, "crt_scanlines", g_crt_chosen ? L"1" : L"0");
    }
    if (g_one_chosen >= 0) {
        /* 1:1 (the user's direction of 2026-10-25: remembered): the player's "1:1 pixels in gameplay" */
        bad |= civ64_cfg_set(&next, "one_to_one", g_one_chosen ? L"1" : L"0");
    }
    if (g_popup_chosen >= 1) {
        /* MODERN-47 (the user's request of 2026-11-09): the player's "Draw popup content at" 1x, 2x or 3x */
        bad |= civ64_cfg_set(&next, "popup_scale", g_popup_chosen == 3 ? L"3" : g_popup_chosen == 2 ? L"2" : L"1");
    }
    if (g_tool_chosen >= 1) {
        /* MODERN-56 (the user's request of 2026-11-14): "Draw World Map and Status Windows at" 1x, 2x or 3x */
        bad |= civ64_cfg_set(&next, "tool_scale", g_tool_chosen == 3 ? L"3" : g_tool_chosen == 2 ? L"2" : L"1");
    }
    bad |= civ64_cfg_set(&next, "fullscreen", hw_fullscreen() ? L"1" : L"0");
#if CIV_OBSERVER
    if (g_custom_on) {
        bad |= civ64_cfg_set(&next, "graphics", L"custom");   /* CUSTOM-03: the Custom style */
    } else if (g_chosen >= 0 || g_custom_was) {
        /* CUSTOM-03: after Custom in this run, the style to come (Custom's switches do not tell g_chosen) */
        int chosen = g_custom_was ? present_profile_to_come() : g_chosen;
        /* the player's switch (chord, system menu); --graphics alone is never written (draft A 11).  OPT-GFX-EGA-07: the
         * DOS profile as dos, dos-ega or dos-pc98, MODERN-52: its driver to come (each switched live) */
        int ega = present_dos_driver_to_come();
        bad |= civ64_cfg_set(&next, "graphics", chosen == PRESENT_PROFILE_DOS && ega == 2 ? L"dos-pc98" :
                                                chosen == PRESENT_PROFILE_DOS && ega ? L"dos-ega" :
                                                g_graphics[chosen >= 0 && chosen <= PRESENT_PROFILE_MODERN ? chosen : 0]);
    }
    if (g_dos_chosen >= 0) {
        /* OPT-GFX-EGA-07: the DOS driver to come (MODERN-52: the chord's steps too), kept while another style is */
        int d = present_dos_driver_to_come();
        bad |= civ64_cfg_set(&next, "dos_graphics", d == 2 ? L"pc98" : d ? L"ega" : L"vga");
    }
    if (g_zoom_chosen >= PMAP_ZOOM_OUT && g_zoom_chosen <= PMAP_ZOOM_IN) {
        /* the player's zoom (chord, wheel, system menu); --zoom alone is never written (D 13) */
        bad |= civ64_cfg_set(&next, "map_zoom_step", g_zooms[g_zoom_chosen - PMAP_ZOOM_OUT]);
    }
    if (g_wheel_chosen >= 0) {
        /* the player's "Mouse wheel zooms the map" item (extension LP); never written unchanged */
        bad |= civ64_cfg_set_wheel_zoom(&next, g_wheel_chosen);
    }
    if (g_windowless_chosen >= 0) {
        /* extension WL: the player's "Windowless play" item; --windowless alone is never written. OPT-DISPLAY-MODEL-03:
         * play_style holds it, and the old key the same for older builds */
        bad |= civ64_cfg_set(&next, "play_style", pdisplay_style_key(g_windowless_chosen ? PDISPLAY_WINDOWLESS
                                                                                         : PDISPLAY_WINDOWED));
        bad |= civ64_cfg_set_windowless(&next, g_windowless_chosen);
    }
#else
    if (g_custom_on || g_custom_was) {
        bad |= civ64_cfg_set(&next, "graphics", g_custom_on ? L"custom" : L"windows");   /* CUSTOM-03 */
    }
#endif
    if (g_subtype_chosen >= 0 && pdisplay_subtype_key(g_subtype_chosen) != NULL) {
        /* OPT-DISPLAY-MODEL-03: the player's windowed subtype (Simulated Windows 3.1, the only one with an adapter) */
        bad |= civ64_cfg_set(&next, "window_presentation", pdisplay_subtype_key(g_subtype_chosen));
    }
    if (g_native_menu_chosen >= 0) {
        /* OPT-DISPLAY-NATIVE-MENU: the player's "OS native menu" */
        bad |= civ64_cfg_set(&next, "native_game_menu", g_native_menu_chosen ? L"1" : L"0");
    }
    {
        /* NW-10: the Amiga and Atari ST panels' places, once the player moved one */
        wchar_t v[96];
        if (hw_native_windows_panels_text(v, (int)(sizeof v / sizeof v[0]))) {
            bad |= civ64_cfg_set(&next, "native_panels", v);
        }
    }
    {
        int l;
        int t;
        int r;
        int b;
        int mx;
        wchar_t v[64];
        if (hw_placement(&l, &t, &r, &b, &mx)) { /* F111: the windowed placement */
            swprintf(v, sizeof v / sizeof v[0], L"%d,%d,%d,%d", l, t, r, b);
            bad |= civ64_cfg_set(&next, "window", v);
            bad |= civ64_cfg_set(&next, "maximized", mx ? L"1" : L"0");
        }
    }
    saved = bad != 0 ? -1 : civ64_cfg_commit(&g_cfg, &next);
    hw_set_settings_saved(saved == 0 ? HW_SETTINGS_SAVED : saved > 0 ? HW_SETTINGS_NO_FILE : HW_SETTINGS_UNSAVED);
}

/* extension D3 (ext-d1-draft-A.md 10.2, 11): the player's accepted profile switch is remembered as
 * the key graphics; "Locate DOS files..." records the DOS files for the next start */
static void profile_chosen(int profile)
{
    if (!g_custom_switching) {
        g_custom_on = 0;                       /* CUSTOM-03: another style than Custom's own switch */
    }
#if CIV_OBSERVER
    g_chosen = profile;
    if (profile == PRESENT_PROFILE_DOS && (g_dos_chosen >= 0 || present_dos_driver_to_come() != 0)) {
        g_dos_chosen = present_dos_driver_to_come();   /* MODERN-52: the chord's driver steps (present.c) */
    }
#else
    (void)profile;
#endif
    save_settings();
}

/* OPT-GFX-EGA-07: the Options dialog's DOS card (1 DOS EGA, OPT-GFX-PC98-03: 2 PC-98): the DOS style to come
 * (MODERN-52: switched live; host_win32.h hw_set_dos_driver_hook) */
static void dos_driver_chosen(int ega)
{
#if CIV_OBSERVER
    g_dos_chosen = ega >= 0 && ega <= 2 ? ega : 0;
    g_chosen = PRESENT_PROFILE_DOS;
#else
    (void)ega;
#endif
    save_settings();
}

/* extension M (ext-d1-draft-D.md 13): the player's map zoom is remembered as the key zoom */
static void zoom_chosen(int level)
{
#if CIV_OBSERVER
    g_zoom_chosen = level;
#else
    (void)level;
#endif
    save_settings();
}

/* extension WL: Display's "Windowless play" is remembered as the key windowless; the back end's settings hook,
 * called right after, writes it */
static void windowless_chosen(int on)
{
#if CIV_OBSERVER
    g_windowless_chosen = on != 0;
#else
    (void)on;
#endif
}

/* OPT-DISPLAY-MODEL-03: the windowed subtype chosen in Options is remembered as window_presentation; the settings
 * hook, called right after, writes it */
static void subtype_chosen(int subtype)
{
    g_subtype_chosen = subtype;
}

/* OPT-DISPLAY-NATIVE-MENU: "OS native menu" is remembered as native_game_menu; the settings hook writes it */
static void native_menu_chosen(int on)
{
    g_native_menu_chosen = on != 0;
}

/* extension LP: the system menu's "Mouse wheel zooms the map" is remembered as the key wheel_zoom */
static void wheel_chosen(int on)
{
#if CIV_OBSERVER
    g_wheel_chosen = on != 0;
#else
    (void)on;
#endif
    save_settings();
}

/* extension UX3: the player's "4:3 aspect ratio for 320 x 200 screens" (system menu); the back end's
 * settings hook, called right after, writes it as the key aspect_4_3 */
static void aspect_chosen(int four_three)
{
    g_aspect_chosen = four_three != 0;
}

/* extension A43: the player's "4:3 aspect ratio for 320 x 200 DOS gameplay", written as the key aspect_play_4_3 by
 * the settings hook called right after */
static void aspect_play_chosen(int four_three)
{
    g_aspect_play_chosen = four_three != 0;
}

/* OPT-AUDIO-CORE-02: the player's audio source (Options' audio rows; extension AMS's command 0x1140 between Custom and
 * Windows), written as the keys audio_source and alt_sounds by the settings hook called right after */
static void audio_chosen(int source)
{
    g_audio_chosen = source;
}

#if CIV_OBSERVER
/* OPT-AUDIO-IBM-04, OPT-AUDIO-TANDY-04, OPT-AUDIO-ADLIB-04, OPT-AUDIO-MT32-04 (docs/dos-audio-ibm-record.md 6,
 * docs/dos-audio-tandy-record.md, docs/dos-audio-adlib-record.md, docs/dos-audio-mt32-record.md 9): the DOS sources'
 * streams, ctx the driver
 * (pdos_audio.h; the host serialises render and event), and the game's sound events, read at PlaySoundEffect's entry
 * probe */
static int g_dos_driver[PDOS_AUDIO_DRIVERS] = {PDOS_AUDIO_IBM, PDOS_AUDIO_TANDY, PDOS_AUDIO_ADLIB, PDOS_AUDIO_MT32};
static int g_pc98_driver = PDOS_AUDIO_PC98;   /* OPT-AUDIO-PC98-04: the pc98 source's stream */

static size_t dos_render(void *ctx, int16_t *pcm, size_t frames)
{
    return pdos_audio_render(*(const int *)ctx, pcm, frames);
}

static void dos_event(void *ctx, int id)
{
    pdos_audio_event(*(const int *)ctx, id);
}

/* OPT-AUDIO-MT32-04/05 (docs/dos-audio-mt32-record.md 9): the MT-32 the dos-mt32 source's MIDI bytes play on,
 * libmt32emu (res/mt32_synth.h) over GameData's MT32-ROMs.zip, read at the start; pdos_audio opens and closes it
 * with its driver */
static Mt32Roms g_mt32_roms;

static void *mt32_open(uint32_t rate)
{
    Mt32Synth *s = NULL;
    char err[200];
    return mt32_synth_open(&s, &g_mt32_roms, rate, err, sizeof err) == 0 ? (void *)s : NULL;
}

static void mt32_close(void *syn)
{
    mt32_synth_close((Mt32Synth *)syn);
}

static void mt32_midi(void *syn, uint8_t b)
{
    mt32_synth_midi((Mt32Synth *)syn, b);
}

static void mt32_render(void *syn, int16_t *pcm, size_t frames)
{
    mt32_synth_render((Mt32Synth *)syn, pcm, frames);
}

static const PdosAudioSynth g_mt32_synth = {mt32_open, mt32_close, mt32_midi, mt32_render};

/* MT32-05: the ROMs from GameData\MT32-ROMs.zip (the user's direction of 2026-10-29: the final build uses them from
 * there), then RSOUND.CVL on them: 1, or 0 (the package missing or its ROMs not the pinned pair, the driver refused;
 * Options shows "Files not loaded").  The synthesizer holds copies of the ROMs, so they are freed here. */
static int mt32_start(void)
{
    wchar_t p[CIV64_PATH];
    char err[200];
    uint32_t n = 0u;
    uint8_t *zip = civ64_gamedata(&g_where, MT32_ROMS_ZIP, p) ? whole_file(p, 4u << 20, &n) : NULL;
    int ok = zip != NULL && mt32_roms_load(zip, n, &g_mt32_roms, err, sizeof err) == 0;
    free(zip);
    if (ok) {
        pdos_audio_set_synth(&g_mt32_synth);
        ok = pdos_audio_open(PDOS_AUDIO_MT32, PDOS_AUDIO_RATE) == 0;
        mt32_roms_free(&g_mt32_roms);
    }
    return ok;
}

/* OPT-AUDIO-AMIGA-04/05 (docs/amiga-audio-record.md 5): the amiga source's stream, the game's MED modules read
 * from the Amiga source at the start (Civ-Amiga.zip of GameData, or the folder); the host serialises the two */
static size_t amiga_render(void *ctx, int16_t *pcm, size_t frames)
{
    (void)ctx;
    return pamiga_audio_render(pcm, frames);
}

static void amiga_event(void *ctx, int id)
{
    (void)ctx;
    pamiga_audio_event(id);
}

/* OPT-AUDIO-ATARI-04/05 (docs/atari-audio-record.md 5): the atari-st source's stream, GAME.PRG's sound driver read
 * from the Atari source at the start (Civ-AtariST.zip of GameData, or the folder).  sound_probe maps each sound to
 * the Atari game's _DoSound id just before hw_audio_sound_id hands it to the playing source (on this thread) */
static int g_atari_sound = -1;

static size_t atari_render(void *ctx, int16_t *pcm, size_t frames)
{
    (void)ctx;
    return patari_audio_render(pcm, frames);
}

static void atari_event(void *ctx, int id)
{
    (void)ctx;
    (void)id;
    patari_audio_event(g_atari_sound);
}

/* the Atari id of the core's sound `id`, its call's return address `ra`: the leaders' theme ids read from the
 * core's g_civAttributes */
static int atari_sound_of(int id, uint32_t ra)
{
    int theme[PATARI_AUDIO_CIVS], alt[PATARI_AUDIO_CIVS], ok = 1;
    unsigned c;
    for (c = 0u; c < PATARI_AUDIO_CIVS; c++) {
        uint32_t record = PATARI_AUDIO_WIN16_CIVS + PATARI_AUDIO_WIN16_CIV_SIZE * c;
        theme[c] = (int16_t)w16q_rd16((vptr_t)(record + PATARI_AUDIO_WIN16_THEME), &ok);
        alt[c] = (int16_t)w16q_rd16((vptr_t)(record + PATARI_AUDIO_WIN16_ALT), &ok);
    }
    return ok ? patari_audio_map(id, ra, theme, alt) : -1;
}

/* OPT-AUDIO-SNES-04/05 (docs/snes-audio-record.md 6): the snes source's stream, the cartridge's sound program read
 * at the start (snes_start); sound_probe maps each sound to the SNES game's request beside the Atari id */
static int g_snes_sound = -1;

static size_t snes_render(void *ctx, int16_t *pcm, size_t frames)
{
    (void)ctx;
    return psnes_audio_render(pcm, frames);
}

static void snes_event(void *ctx, int id)
{
    (void)ctx;
    (void)id;
    psnes_audio_event(g_snes_sound);
}

/* the SNES request of the core's sound `id`: the leaders' theme ids read from the core's g_civAttributes */
static int snes_sound_of(int id)
{
    int theme[PSNES_AUDIO_CIVS], alt[PSNES_AUDIO_CIVS], ok = 1;
    unsigned c;
    for (c = 0u; c < PSNES_AUDIO_CIVS; c++) {
        uint32_t record = PATARI_AUDIO_WIN16_CIVS + PATARI_AUDIO_WIN16_CIV_SIZE * c;
        theme[c] = (int16_t)w16q_rd16((vptr_t)(record + PATARI_AUDIO_WIN16_THEME), &ok);
        alt[c] = (int16_t)w16q_rd16((vptr_t)(record + PATARI_AUDIO_WIN16_ALT), &ok);
    }
    return ok ? psnes_audio_map(id, theme, alt) : psnes_audio_map(id, NULL, NULL);
}

static void sound_probe(void *ctx, const ObsProbe *p)
{
    int id = pdos_audio_sound_id(p);
    (void)ctx;
    if (id >= 0) {
        g_atari_sound = patari_audio_ready() ? atari_sound_of(id, p->ra) : -1;
        g_snes_sound = psnes_audio_ready() ? snes_sound_of(id) : -1;
        hw_audio_sound_id(id);
    }
}
#endif

/* extension CRT: Display's "CRT scanlines", written as the key crt_scanlines by the settings hook called right after */
static void crt_chosen(int on)
{
    g_crt_chosen = on != 0;
}

/* 1:1: Display's "1:1 pixels in gameplay", written as the key one_to_one by the settings hook called right after */
static void one_chosen(int on)
{
    g_one_chosen = on != 0;
}

/* MODERN-47: "Draw popup content at", written as the key popup_scale by the settings hook called right after */
static void popup_chosen(int n)
{
    g_popup_chosen = n;
}

/* MODERN-56: "Draw World Map and Status Windows at", written as the key tool_scale by the settings hook */
static void tool_chosen(int n)
{
    g_tool_chosen = n;
}

/* extension HM: a "Locate DOS files..." that succeeded in this run records its files for the next start.  HM's
 * "DOS files present" (dos_present, g_dos_recorded) left with the Graphics submenu: the Options dialog shows the
 * state (options_state; HW_SOURCE_RESTART after a choice in the run). */
static void locate_dos(void)
{
    if (civ64_locate_dos_choose(&g_where, &g_cfg, hw_window()) > 0)
        present_set_dos_located(1);           /* the refusal's hint: restart civ64 (present.c) */
}

/* FIDELITY F111: the remembered placement (save_settings) for the first window, unless --window
 * or --scale gives the first size; a value that is not four numbers of a rectangle is ignored.
 * Extension LP: the rectangle is in screen coordinates (hw_placement); with none remembered the
 * window is centred in the primary monitor's work area, and a remembered one that meets no monitor
 * at all goes to that work area's top-left corner (hw_place_decide). */
static void remembered_placement(const Civ64Options *o)
{
    const wchar_t *v = civ64_cfg_get(&g_cfg, "window");
    const wchar_t *mx = civ64_cfg_get(&g_cfg, "maximized");
    int l = 0;
    int t = 0;
    int r = 0;
    int b = 0;
    wchar_t extra = 0;
    if (o->window_w > 0 || o->scale > 0 || v == NULL ||
        swscanf(v, L"%d,%d,%d,%d%lc", &l, &t, &r, &b, &extra) != 4 || r - l < 100 || b - t < 100 ||
        r - l > 32768 || b - t > 32768) {
        return;
    }
    hw_set_placement(l, t, r, b, mx != NULL && wcscmp(mx, L"1") == 0);
}

/* FIDELITY F105: civ.prf's layout was just written on a w x h screen; remembered as
 * layout_screen=WxH so that the next game's layout can follow a different screen size */
static void layout_saved(int w, int h)
{
    wchar_t v[24];
    const wchar_t *old = civ64_cfg_get(&g_cfg, "layout_screen");
    swprintf(v, sizeof v / sizeof v[0], L"%dx%d", w, h);
    if (old == NULL || wcscmp(old, v) != 0) {
        /* OPT-STATE-003: kept only when saved; after a failed write the next layout write tries again.  The key is
         * read once, at the start (layout_screen), so the run is the same either way. */
        Civ64Cfg next = g_cfg;
        if (civ64_cfg_set(&next, "layout_screen", v) == 0) {
            (void)civ64_cfg_commit(&g_cfg, &next);
        }
    }
}

/* the remembered layout_screen (layout_saved), 0 x 0 when absent or not a size */
static void layout_screen(int16_t *w, int16_t *h)
{
    const wchar_t *v = civ64_cfg_get(&g_cfg, "layout_screen");
    int a = 0;
    int b = 0;
    wchar_t extra = 0;
    *w = 0;
    *h = 0;
    if (v != NULL && swscanf(v, L"%dx%d%lc", &a, &b, &extra) == 2 && a >= 640 && a <= 2726 &&
        b >= 480 && b <= 1600) {
        *w = (int16_t)a;
        *h = (int16_t)b;
    }
}

/* extension WL5 (the user's direction of 2026-10-20 about 23:00 UTC; docs/ext-WL5-record.md): the windowless Windows
 * menus' background, the user's own reworked tile civ-winmenu-bg.png.  Extension PAU1 (the user's decision of
 * 2026-10-22 about 13:25 UTC: "this shall be included in the civ64.exe as a resource and the final release shall not
 * require its existence as a separate file"): the image is civ64.exe's resource RCDATA 2 (win64/civ64.rc), read once
 * at the start; the file beside civ64.exe is no longer looked for.  The rule that no original or game-derived art goes
 * in the exe or the repository still stands; this single tile is an exception to that rule (the user, 2026-10-22 about
 * 13:30 UTC), and the only one.  Missing or refused by present_set_menu_png (not a PNG civ64 reads, another size):
 * WL4's game tile, without a message. */
#define CIV64_MENU_PNG_RES 2
static void menu_image(void)
{
    HMODULE m = GetModuleHandleW(NULL);
    HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(CIV64_MENU_PNG_RES), MAKEINTRESOURCEW(10));   /* RT_RCDATA */
    HGLOBAL g = r != NULL ? LoadResource(m, r) : NULL;
    const void *data = g != NULL ? LockResource(g) : NULL;
    DWORD size = r != NULL ? SizeofResource(m, r) : 0u;
    if (data != NULL && size > 0u) {
        (void)present_set_menu_png((const uint8_t *)data, (uint32_t)size);
    }
}

/* MODERN-03c (D3, D7; docs/modern-pack-format.md): the Modern pack of this run: --modern-pack, else GameData's
 * Civ-Modern.zip, else its folder Civ-Modern.  Only when one is found (none: no cost; the Options card says where to
 * put it) the provenance is turned on before the core draws (present_modern_prepare), the decoded-image cache gets a
 * quarter of the physical memory, and the pack is loaded; a refused pack leaves its reason for the card. */
static void modern_start(const Civ64Options *opt)
{
#if CIV_OBSERVER
    wchar_t found[CIV64_PATH];
    int gamedata = civ64_modern_pack(&g_where, found);
    /* MODERN-57: the run's own pack only from the command line (--modern-pack, or --graphics modern with GameData's:
     * the probes'); a player's Modern pack is an entry of Custom's list */
    const wchar_t *w = opt->modern_pack[0] != 0 ? opt->modern_pack :
                       opt->graphics == PRESENT_PROFILE_MODERN && gamedata ? found : NULL;
    const wchar_t *kit = civ64_cfg_get(&g_cfg, "mod_kit");
    const char *why = "";
    MEMORYSTATUSEX ms;
    uint32_t i;
    int listed = 0;
    for (i = 0u; i < g_mods.count; i++) {
        listed |= (entry_kind((int)i) & HW_MOD_MODERN) != 0;
    }
    if (w != NULL) {
        wcscpy_s(g_civ_pack, CIV64_PATH, w);
    }
    if (opt->mod_kit[0] != L'\0') {
        wcscpy_s(g_kit_dir, CIV64_PATH, opt->mod_kit);   /* MODERN-57: the probes' kit */
        g_kit_quiet = 1;
    } else if (kit != NULL && kit[0] != L'\0') {
        wcscpy_s(g_kit_dir, CIV64_PATH, kit);
    }
    if (w == NULL && !listed && !gamedata && !g_modern_offer && g_kit_dir[0] == L'\0') {
        return;                                /* CUSTOM-03: nor a Modern pack in the list of mods (MODERN-57: nor
                                                * GameData's, nor a kit to take screens for) */
    }
    g_prepared = present_modern_prepare() == 0;
    memset(&ms, 0, sizeof ms);
    ms.dwLength = sizeof ms;
    if (GlobalMemoryStatusEx(&ms) && ms.ullTotalPhys >= 4u) {
        present_modern_set_cache_budget((uint64_t)(ms.ullTotalPhys / 4u));
    }
    if (g_start_pack && custom_pack_use() == 0) {
        return;                                /* CUSTOM-03: a Custom start's pack in place of GameData's */
    }
    if (g_pack == 0 && w != NULL) {
        if (pack_load(w, &why) == 0) {
            g_pack = 1;
        } else {
            g_civ_refused = 1;                 /* the Modern card says so */
        }
    }
#else
    (void)opt;
#endif
}

/* CUSTOM-03: the profile a run in the Custom style starts in: its pack's Modern style, its mod's profile, else (the
 * entry cannot be used now; the Custom card says why) Windows */
static int custom_start_profile(void)
{
    if (g_pack == 2) {
        return PRESENT_PROFILE_MODERN;
    }
    if (g_mod_custom && gmod_active() != NULL) {
        return mod_base();
    }
    return PRESENT_PROFILE_WINDOWS;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrev, PWSTR lpCmdLine, int nShow)
{
    static NeFile ne;
    static Civ64Options opt;
    wchar_t full[CIV64_PATH];
    wchar_t saves[CIV64_PATH];                 /* the save folder (civ64_save_dir) */
    wchar_t **argv;
    char err[1024];
    int argc;
    int r;
    uint8_t *data = NULL;
    uint32_t size = 0u;
    LARGE_INTEGER q;
    (void)hInstance;
    (void)hPrev;
    (void)lpCmdLine;
    (void)nShow;
    argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv == NULL) {
        fail("The command line cannot be read.");
    }
    r = civ64_parse_args(argc, argv, &opt, err, sizeof err);
    LocalFree(argv);
    {
        /* extension SI: the single-instance start, before anything is read, written or shown; a later
         * start ends here with code 0 whatever its command line (a bad one too: r != 0); only a
         * correct command line with --multi-instance (the automated tests) skips the check */
        Civ64SiOps ops;
        civ64_si_win32(&ops, &g_si, NULL);
        if (civ64_single_instance(r == 0 && opt.multi_instance, &ops) == CIV64_SI_EXIT) {
            ExitProcess(0);
        }
        g_si_checked = !(r == 0 && opt.multi_instance);   /* FORUM-63 (state63) */
    }
    if (r != 0) {
        fail(err);
    }
    {
        /* the settings file and the game's files (extension S2 and R) */
        memset(&g_where, 0, sizeof g_where);
        g_where.music_arg = opt.music;          /* extension AMS: --music-sfx */
        if (civ64_exe_dir(g_where.exe_dir) != 0) {
            fail("The program's directory cannot be found.");
        }
        if (civ64_user_root(g_where.user_root, CIV64_PATH) != 0) {
            g_where.user_root[0] = L'\0';      /* nothing is remembered, no ZIP extracted */
        }
        civ64_cfg_load(&g_cfg, g_where.user_root);
        if (civ64_locate(opt.data, opt.dos_data, &g_where, &g_cfg, &g_found, err, sizeof err) != 0 ||
            civ64_save_dir(&g_where, saves, err, sizeof err) != 0) {
            fail(err);
        }
    }
    err[0] = '\0';
    full[0] = L'\0';                           /* a ZIP source has no folder */
    if ((g_found.win_zip != NULL
             ? civ64_open_data_zip(g_found.win_from, g_found.win_zip, g_found.win_zip_size, &data, &size, err,
                                   sizeof err)
             : civ64_open_data(g_found.win_dir, full, &data, &size, err, sizeof err)) != 0 ||
        civ64_open_saves(saves, err, sizeof err) != 0 ||
        (opt.dump[0] != L'\0' && civ64_open_dump(opt.dump, err, sizeof err) != 0) ||
        (opt.dump_presented[0] != L'\0' && hw_set_presented_dir(opt.dump_presented) != 0) ||
        civ64_check_fonts(err, sizeof err) != 0) {
        if (opt.dump_presented[0] != L'\0' && err[0] == '\0') {
            snprintf(err, sizeof err, "The --dump-presented directory does not exist.");
        }
        fail(err);
    }
    if (g_found.dos_src != CIV64_SRC_NONE) {
        /* extension D2 (ext-d1-draft-E.md E.3.3): the DOS source, never the data directory itself
         * (5.9, E.18-1), then the asset store, before the window, the clock or the emulation exist
         * (E.14); g_found keeps a ZIP's bytes for the whole run */
        err[0] = '\0';
        if (g_found.dos_zip == NULL && civ64_dos_dir_ok(g_found.dos_from, full, err, sizeof err) != 0) {
            fail(err);
        }
        (void)hw_set_dos_source(g_found.dos_from, g_found.dos_zip, g_found.dos_zip_size);
    }
    /* the store's one call site in civ64: the result is kept for the whole run; the profile switch
     * (area A, D3) asks pdos_assets_status() and shows pdos_assets_message() (E.4.3, RV1-8) */
    /* MOD-04: the mod, before the store and the emulation read a file; CUSTOM-03: the Custom style's */
    graphics_mod_start(&opt, civ64_start_graphics(&opt, &g_cfg) == CIV64_GRAPHICS_CUSTOM, fail);
    (void)pdos_assets_open();
#if CIV_OBSERVER
    /* OPT-AUDIO-IBM-04, OPT-AUDIO-TANDY-04, OPT-AUDIO-ADLIB-04: the DOS source's ISOUND.CVL, TSOUND.CVL and
     * ASOUND.CVL, read with the store (before the emulation starts); the sources dos-ibm, dos-tandy and dos-adlib-sb
     * are built in observer builds (their events are the observer's), the media of each its file */
    hw_set_audio_stream(PAUDIO_DOS_IBM, dos_render, dos_event, &g_dos_driver[PDOS_AUDIO_IBM], PDOS_AUDIO_RATE,
                        pdos_audio_open(PDOS_AUDIO_IBM, PDOS_AUDIO_RATE) == 0);
    hw_set_audio_stream(PAUDIO_DOS_TANDY, dos_render, dos_event, &g_dos_driver[PDOS_AUDIO_TANDY], PDOS_AUDIO_RATE,
                        pdos_audio_open(PDOS_AUDIO_TANDY, PDOS_AUDIO_RATE) == 0);
    hw_set_audio_stream(PAUDIO_DOS_ADLIB, dos_render, dos_event, &g_dos_driver[PDOS_AUDIO_ADLIB], PDOS_AUDIO_RATE,
                        pdos_audio_open(PDOS_AUDIO_ADLIB, PDOS_AUDIO_RATE) == 0);
    /* OPT-AUDIO-MT32-04/05: dos-mt32, RSOUND.CVL with the MT-32 of GameData\MT32-ROMs.zip */
    hw_set_audio_stream(PAUDIO_DOS_MT32, dos_render, dos_event, &g_dos_driver[PDOS_AUDIO_MT32], PDOS_AUDIO_RATE,
                        mt32_start());
#endif
    amiga_start(&opt);
#if CIV_OBSERVER
    /* OPT-AUDIO-AMIGA-04/05: amiga, the modules of the Amiga source just opened (none: "Files not loaded") */
    hw_set_audio_stream(PAUDIO_AMIGA, amiga_render, amiga_event, NULL, PAMIGA_PAULA_RATE,
                        pamiga_audio_open(amiga_read, &g_amiga) == 0);
#endif
    atari_start(&opt);
#if CIV_OBSERVER
    /* OPT-AUDIO-ATARI-04/05: atari-st, the driver of the Atari source's GAME.PRG (none: "Files not loaded") */
    hw_set_audio_stream(PAUDIO_ATARI_ST, atari_render, atari_event, NULL, PATARI_YM_RATE,
                        patari_audio_open(amiga_read, &g_atari) == 0);
#endif
    pc98_start();
#if CIV_OBSERVER
    /* OPT-AUDIO-PC98-04/05: pc98, the PC-98 source's YSOUND.CVL on the YM2203 (none: "Files not loaded") */
    {
        int n = 0;
        uint8_t *cvl = pc98_driver(&g_pc98, &n);
        hw_set_audio_stream(PAUDIO_PC98, dos_render, dos_event, &g_pc98_driver, PDOS_AUDIO_RATE,
                            cvl != NULL && pdos_audio_open_pc98(cvl, (size_t)n, PDOS_AUDIO_RATE) == 0);
        free(cvl);
    }
    /* OPT-AUDIO-SNES-04/05: snes, the cartridge's sound program on the SPC700 and S-DSP (none: "Files not loaded") */
    snes_start();
    hw_set_audio_stream(PAUDIO_SNES, snes_render, snes_event, NULL, PSNES_AUDIO_RATE, psnes_audio_ready());
#endif
    if (opt.graphics == PRESENT_PROFILE_SNES) {
#if CIV_OBSERVER
        if (!psnes_profile.available(NULL)) fail(psnes_message());
#else
        fail("The SNES graphics are not in this build.");
#endif
    }
    if(opt.graphics==PRESENT_PROFILE_ATARI_ST) {
#if CIV_OBSERVER
        if(!patari_profile.available(NULL))fail(patari_message());
#else
        fail("The Atari ST graphics are not in this build.");
#endif
    }
    if (opt.graphics == PRESENT_PROFILE_AMIGA) {
#if CIV_OBSERVER
        if (!pamiga_profile.available(NULL)) fail(pamiga_message());
#else
        fail("The Amiga graphics are not in this build.");
#endif
    }
    if (opt.graphics == PRESENT_PROFILE_DOS) {
        /* --graphics dos without a working store (or the observer): exit 2 (draft A 11, E.4.3) */
#if CIV_OBSERVER
        if (pdos_assets_status() != PDOS_OK) {
            fail(pdos_assets_message());
        }
#else
        fail("The DOS graphics are not in this build.");
#endif
    }
#if !CIV_OBSERVER
    if (opt.zoom_given) {
        fail("The map zoom is not in this build.");   /* draft D 1, 13: exit 2 */
    }
    if (opt.windowless == 1) {
        fail("The windowless play mode is not in this build.");   /* extension WL: exit 2 */
    }
#endif
    {
        /* the command line, else the player's last choice, else integer / nearest / 4:3 (the
         * aspect: civ64_start_aspect; UX3, the default 4:3 again after UX2's square) */
        int policy = opt.policy >= 0 ? opt.policy : remembered("scale_mode", g_policies, 2);
        int filter = opt.filter >= 0 ? opt.filter : remembered("filter", g_filters, 4);
        const int policies[2] = {PRESENT_INTEGER, PRESENT_FIT};
        const int filters[4] = {PRESENT_NEAREST, PRESENT_SHARP, PRESENT_SMOOTH, PRESENT_SCALENX};
        if (opt.policy < 0) {
            policy = policy >= 0 ? policies[policy] : PRESENT_INTEGER;
        }
        if (opt.filter < 0) {
            filter = filter >= 0 ? filters[filter] : PRESENT_NEAREST;
        }
        present_set_options(policy, filter, civ64_start_aspect(&opt, &g_cfg));
    }
    menu_image();                              /* extension WL5; PAU1: the resource */
    err[0] = '\0';
    {
        const wchar_t *fs = civ64_cfg_get(&g_cfg, "fullscreen");
        remembered_placement(&opt);
        /* FORUM-63 (state63): a restore's window is made hidden and shown when the game is there */
        r = hw_create_window_ex(opt.scale, opt.window_w, opt.window_h,
                                opt.fullscreen || (fs != NULL && wcscmp(fs, L"1") == 0), opt.state_load == 0);
    }
    {
        /* FORUM-63 (state63): the Save States' slots (Save\States), the menu's items and the shortcuts */
        Civ64StateEnv env;
        (void)wcscpy_s(g_state_saves, CIV64_PATH, saves);
        env.save_dir = g_state_saves;
        env.save_settings = save_settings;
        env.drop = state_drop;
        env.instance = state_instance;
        civ64_state_start(&env);
        civ64_state_mark("window made");
    }
    hw_set_settings_hook(save_settings);
    if (g_cfg.path[0] == L'\0') {
        hw_set_settings_saved(HW_SETTINGS_NO_FILE);   /* OPT-STATE-003: no per-user folder, nothing is saved */
    }
    hw_set_profile_hook(profile_chosen);
    hw_set_dos_driver_hook(dos_driver_chosen);   /* OPT-GFX-EGA-07 */
    hw_set_zoom_hook(zoom_chosen);
    hw_set_wheel_hook(wheel_chosen);
    hw_set_aspect_hook(aspect_chosen);         /* extension UX3 */
    hw_set_aspect_play_hook(aspect_play_chosen);   /* extension A43 */
    hw_set_crt_hook(crt_chosen);               /* extension CRT */
    hw_set_one_to_one_hook(one_chosen);        /* 1:1 */
    {
        /* 1:1: the remembered key one_to_one ("1" on), else off */
        const wchar_t *one = civ64_cfg_get(&g_cfg, "one_to_one");
        hw_set_one_to_one(one != NULL && wcscmp(one, L"1") == 0);
    }
    hw_set_popup_scale_hook(popup_chosen);     /* MODERN-47 */
    {
        /* MODERN-47: the remembered key popup_scale ("2" or "3"), else 1x (an unknown value stays in the file) */
        const wchar_t *ps = civ64_cfg_get(&g_cfg, "popup_scale");
        hw_set_popup_scale(ps != NULL && wcscmp(ps, L"3") == 0 ? 3 : ps != NULL && wcscmp(ps, L"2") == 0 ? 2 : 1);
    }
    hw_set_tool_scale_hook(tool_chosen);       /* MODERN-56 */
    {
        /* MODERN-56: the remembered key tool_scale ("2" or "3"), else 1x */
        const wchar_t *ts = civ64_cfg_get(&g_cfg, "tool_scale");
        hw_set_tool_scale(ts != NULL && wcscmp(ts, L"3") == 0 ? 3 : ts != NULL && wcscmp(ts, L"2") == 0 ? 2 : 1);
    }
    {
        /* extension AMS: the sounds found at the start (g_found keeps their bytes for the run).  OPT-AUDIO-CORE-02: the
         * player's audio source (audio_source; absent, the old alt_sounds: "0" Windows, else Custom), in effect when
         * ready, else Windows; an unknown audio_source stays in the file and Windows plays.  A Custom pack chosen at
         * this start is Custom (ask_ams removed both keys; OPT-STATE-003: also when that could not be saved). */
        int intent = g_found.ams_src == CIV64_SRC_CHOSEN
                         ? PAUDIO_CUSTOM
                         : paudio_intent(civ64_cfg_get(&g_cfg, "audio_source"), civ64_cfg_get(&g_cfg, "alt_sounds"));
        int i;
        for (i = 0; i < CIV64_AMS_SOUNDS; i++) {
            hw_set_alt_sound(i, g_found.ams_wav[i], g_found.ams_size[i]);
            hw_set_alt_sound_reason(i, g_found.ams_reason[i]);   /* OPT-AUDIO-CUSTOM-02: the Options list */
        }
        (void)hw_set_audio_source(intent >= 0 ? intent : PAUDIO_WINDOWS);
        hw_set_audio_hook(audio_chosen);
    }
    {
        /* extension CRT: the command line, else the remembered key crt_scanlines ("1" on), else off */
        const wchar_t *crt = civ64_cfg_get(&g_cfg, "crt_scanlines");
        hw_set_crt(opt.crt >= 0 ? opt.crt : (crt != NULL && wcscmp(crt, L"1") == 0));
    }
    hw_set_windowless_hook(windowless_chosen); /* extension WL */
    hw_set_subtype_hook(subtype_chosen);       /* OPT-DISPLAY-MODEL-03 */
    hw_set_native_menu_hook(native_menu_chosen); /* OPT-DISPLAY-NATIVE-MENU */
#if CIV_OBSERVER
    if (civ64_cfg_wheel_zoom(&g_cfg) == 0) {   /* extension LP: the remembered "off"; anything else: on */
        hw_set_wheel_zoom(0);
    }
#endif
    {
        /* OPT-DISPLAY-MODEL-03: play_style, else the old key windowless; window_presentation; native_game_menu. A
         * value not understood reads as absent, stays in the file and is noted in Options. --windowless sets this
         * run's play style only (extension WL: the command line, else the remembered choice, else off). */
        PDisplayAxes axes;
        int unknown = pdisplay_intent(civ64_cfg_get(&g_cfg, "play_style"), civ64_cfg_get(&g_cfg, "windowless"),
                                      civ64_cfg_get(&g_cfg, "window_presentation"),
                                      civ64_cfg_get(&g_cfg, "native_game_menu"), &axes);
        if (opt.windowless >= 0) {
            axes.style = opt.windowless ? PDISPLAY_WINDOWLESS : PDISPLAY_WINDOWED;
            unknown &= ~PDISPLAY_BAD_STYLE;
        }
        hw_set_display(&axes, unknown);
    }
    /* NW-10: the Amiga and Atari ST panels' places as the player left them (native_panels; absent or not understood:
     * the default places) */
    hw_native_windows_panels_parse(civ64_cfg_get(&g_cfg, "native_panels"));
    hw_set_locate_hook(locate_dos);
    /* the refusal's hint: the window menu has no Graphics submenu here; its Options dialog locates them */
    present_set_locate_hint(" To use them, choose \"Options\x85\" in the window menu and locate them under "
                            "Graphics file locations; the DOS graphics become available the next time civ64 "
                            "starts.");
    hw_set_amiga_locate_hook(locate_amiga);
    hw_set_options_sources(options_browse, options_path, options_state);
    hw_set_options_loaded(options_loaded);     /* OPT-STATE-002 */
    hw_set_custom_hooks(&g_custom_hooks);      /* CUSTOM-03: the Custom card and its list */
    if (r == -1) {
        fail("The 640 x 480 drawing surface (a DIB section) cannot be created.");
    } else if (r != 0) {
        fail("The window cannot be created.");
    }
    vm_init();
    if (ne_parse(&ne, data, size) != 0 || ne_load(&ne) != 0) {
        fail("civ.exe could not be loaded.");
    }
    {
        /* extension SI: the game's own refusal text and caption, from its loaded data, for a later start
         * (it shows them as the original's second instance does, WinMain 1008:0070) */
        char t[CIV64_SI_TEXT];
        char c[CIV64_SI_CAPTION];
        if (civ64_si_game_texts(t, c) == 0) {
            civ64_si_publish_texts(&g_si, t, c);
        }
    }
    dos_init();
    QueryPerformanceCounter(&q);
    w16_clock_reset(w16_boot_ms_from_units(
        (uint16_t)(((uint64_t)q.QuadPart ^ (uint64_t)GetTickCount64() ^ (uint64_t)time(NULL)) %
                   32768u)));
    w16_queue_reset();
    w16_queue_set_hooks(NULL, NULL, NULL);
    w16_queue_set_mouse_hooks(NULL, NULL);
    w16_desktop_rgb = 0x000000u;              /* the desktop is black (FIDELITY F107) */
    w16_reset();
    w16_fit_layout = 1;                       /* the start-up window layout (FIDELITY F103) */
    layout_screen(&w16_layout_screen_w, &w16_layout_screen_h);   /* and its screen (F105) */
    w16_layout_saved = layout_saved;
    if (w16_task_set_environment(NULL, 0u) != 0) {
        fail("The emulated environment could not be set up.");
    }
    w16_host_start(opt.timing);
#if CIV_OBSERVER
    /* OPT-GFX-EGA-07: the run's DOS driver, before the profiles' registration (obs_init resets the DOS profile).
     * MODERN-52: each driver is an instance of the DOS profile (present/dosx/pdosx_api.h): instance 0 is DOS VGA, the
     * EGA instance runs with the DOS files admitted for EGA, the PC-98 one with the PC-98 pictures; all of them follow
     * the run from its start, the one remembered shown (a driver not in use: VGA) */
    {
        int d = civ64_start_dos_ega(&opt, &g_cfg);
        char eerr[160];
        unsigned mask = 1u;
        if (pdos_ega_admit(eerr, sizeof eerr) == 0) {
            mask |= 2u;
        }
        if (pdos_p98_store_ready() && pdos_assets_status() == PDOS_OK) {
            mask |= 4u;                       /* OPT-GFX-PC98-03: the PC-98 pictures (and the DOS files under them) */
        }
        pdos_profile_set_ega(0);
        pdos_profile_set_p98(0);
        pdosx_enable(mask, d >= 0 && d < PDOSX_INSTANCES && (mask & (1u << d)) ? d : 0);
    }
    if (obs_init() != 0) {                    /* the observer, before the core (draft A 4.1) */
        fail("The presentation observer could not be set up.");
    }
    {
        ObsListener l;                        /* OPT-AUDIO-IBM-04: the game's sound events */
        l.on_event = NULL;
        l.on_probe = sound_probe;
        l.ctx = NULL;
        if (obs_listen(&l) != 0) {
            fail("The presentation observer could not be set up.");
        }
    }
    civ64_present_defaults();                 /* extension D4b4: the Birth auto-continue on */
    modern_start(&opt);                       /* MODERN-03c: the Modern pack, before the core draws */
    {
        /* the start profile (draft A 11): the command line (checked above), else the remembered
         * key graphics, which starts windows without a message when the DOS files are missing;
         * extension UX2: hw_start_profile also marks it in the system menu, created before it */
        int start = civ64_start_graphics(&opt, &g_cfg);
        start = g_custom_on ? custom_start_profile() :
                start == CIV64_GRAPHICS_CUSTOM && g_start_builtin && civ_ok() ? PRESENT_PROFILE_MODERN :
                start == CIV64_GRAPHICS_CUSTOM ? PRESENT_PROFILE_WINDOWS : start;   /* MODERN-48 */
        if (opt.state_load != 0 && start != PRESENT_PROFILE_WINDOWS && start != PRESENT_PROFILE_MODERN) {
            /* FORUM-63 (state63): a restore runs the intro, the title and the load under the Windows graphics, unseen
             * (their keys are the core's own; Modern is the Windows graphics drawn anew, so it stays); the run's
             * style is switched in when the game is there (state_show) */
            g_state_target = start;
            start = PRESENT_PROFILE_WINDOWS;
        }
        (void)hw_start_profile(start);
    }
    {
        /* the map zoom (extension M, draft D 13): the command line, else the remembered key map_zoom_step (unit ZF),
         * else the earlier builds' keys map_zoom and zoom (their sizes are levels of today), else 0; it applies when
         * the map window exists */
        int z = opt.zoom;
        if (!opt.zoom_given) {
            int i = remembered("map_zoom_step", g_zooms, 15);
            z = i >= 0 ? i + PMAP_ZOOM_OUT : 0;
            if (i < 0) {
                static const int sizes[] = {PMAP_ZOOM_OUT, PMAP_ZOOM_3_4, 0, PMAP_ZOOM_3_2, PMAP_ZOOM_IN};
                i = remembered("map_zoom", g_zooms_5, 5);
                i = i >= 0 ? i : 2 * remembered("zoom", g_zooms_3, 3);
                z = i >= 0 ? sizes[i] : 0;
            }
        }
        if (z != 0) {
            (void)pmap_request_zoom(z, 0, 0, 0, NULL);
            hw_update_menu();                 /* extension UX2: the zoom items' mark at once */
        }
    }
#endif
    if (opt.state_load != 0) {
        civ64_state_restore(opt.state_load, opt.state_from, state_show);   /* FORUM-63 (state63) */
    }
    civ64_state_mark("run");
    units_ini();                              /* UNITS-64: the optional unit rules, before the game's WinMain */
    civ64_run_game();
    host_exit(0);
    return 0;
}
