/*
 * civ64_mac.m - the macOS civ64 program (unit MAC1, docs/verify/BRIEF-mac.md): the translated game (core), the
 * Borland-exact run-time (rt) and the Win16 emulation (platform/w16) over the macOS back end (platform/macos),
 * started as win64/civ64_main.c starts them over the Win32 one.  The options, the settings, the lookup of the game's
 * files and the start-up checks are civ64's (win64/civ64_main.c, civ64_start.c, civ64_locate.c), with these macOS
 * differences (FIDELITY entries of MAC1):
 *   - paths are UTF-8; the settings file is ~/Library/Application Support/civ64/civ64.cfg (mac_cfg.h);
 *   - the window placement is remembered as an NSWindow frame string (key window_mac);
 *   - the VGA system font is the player's own vgasys.fon in the data directory (decision 3 of BRIEF-mac.md);
 *     without it civ64 starts and w16 uses civfonts.fon's first face (FIDELITY F88), with no message;
 *   - the single instance: a second start finds the lock (flock on civ64.lock in the per-user folder) and ends after
 *     the game's own refusal box, naming the running program's folder when it is another copy (extension SI);
 *   - the windowless Windows menus' tile (win64/civ-winmenu-bg.png, the user's single exception) is the application's
 *     resource civ-winmenu-bg.png.
 *
 *   civ64 [--data <dir>] [--dos-data <dir|zip|none>] [--amiga-data <dir|none>] [--atari-data <dir|none>] [--music-sfx <dir|zip|none>] [--fullscreen] [--window <W>x<H>]
 *         [--scale auto|1..8] [--scale-mode integer|fit] [--filter nearest|sharp|smooth|scalenx] [--aspect square|4:3|gameplay|both]
 *         [--timing classic|host] [--dump-frames <dir>] [--dump-presented <dir>]
 *         [--graphics windows|dos|dos-ega|dos-pc98|amiga|atarist|snes]
 *         [--zoom default|-7..+7] [--windowless 0|1] [--crt 0|1] [--multi-instance]
 *
 * --window takes the first client size in device pixels, as the Win32 client's pixels.  Arguments macOS itself adds
 * (-psn_..., -NS... and -Apple... with their values) are ignored.
 */
#import <AppKit/AppKit.h>

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "../platform/macos/host_macos.h"
#include "../platform/w16/clock.h"
#include "../platform/w16/dos.h"
#include "../platform/w16/host.h"
#include "../platform/w16/kernel_task.h"
#include "../platform/w16/ne.h"
#include "../platform/w16/queue.h"
#include "../platform/w16/sha256.h"
#include "../platform/w16/vm.h"
#include "../platform/w16/w16_api.h"
#include "../platform/w16/w16_int.h"
#include "../present/dos/pdos_assets.h"
#include "../present/dos/pdos_audio.h"
#include "../present/dos/pdos_common.h"      /* MODERN-52: pdos_profile_set_ega / _p98 */
#include "../present/dos/pdos_ega.h"         /* OPT-GFX-EGA-07 */
#include "../present/dos/pdos_p98st.h"       /* OPT-GFX-PC98-03 */
#include "../present/dosx/pdosx_api.h"       /* MODERN-52: the DOS drivers' instances */
#include "../present/pdisplay.h"             /* OPT-DISPLAY-MODEL-03 */
#include "../present/psnes_profile.h"        /* OPT-GFX-SNES-02 */
#include "../present/pamiga_profile.h"
#include "../present/patari.h"
#include "../present/pamiga_audio.h"         /* OPT-AUDIO-AMIGA-04 */
#include "../present/patari_audio.h"         /* OPT-AUDIO-ATARI-04 */
#include "../present/paudio.h"
#include "../present/psnes_audio.h"          /* OPT-AUDIO-SNES-04 */
#include "../res/mt32_roms.h"
#include "../res/mt32_synth.h"
#include "../platform/w16/w16_obs.h"         /* w16q_rd16: the leaders' theme ids */
#include "../present/dos/pdos_seq.h"
#include "../present/map/pmap.h"
#include "../present/observe.h"
#include "../present/present.h"
#include "../present/profile.h"
#include "../present/scale.h"
#include "../win64/civ64_game.h"
#include "mac_cfg.h"
#include "mac_custom.h"                         /* CUSTOM-03, MODERN-57: the Custom style and graphics mods */
#include "mac_locate.h"
#include "mac_state.h"                          /* FORUM-63 (state63): Save States */

typedef struct MacOptions {
    char data[MAC_PATH];
    char dos_data[MAC_PATH];
    char amiga_data[MAC_PATH];
    char atari_data[MAC_PATH];
    char music[MAC_PATH];
    char dump[MAC_PATH];
    char dump_presented[MAC_PATH];
    int fullscreen;
    int window_w, window_h;
    int scale;
    int policy, filter, aspect;
    int timing;
    int graphics;
    int dos_ega;                    /* OPT-GFX-EGA-07: --graphics dos (0), dos-ega (1), dos-pc98 (2); -1 none */
    int zoom, zoom_given;
    int windowless;
    int crt;
    int multi_instance;
    /* FORUM-63 (state63; mac_state.h): --state-load 1..5 (internal: the restore of a Save State; 0: not given) and
     * --state-from PID (the civ64 that started the restore and waits for this one; 0: none) */
    int state_load;
    long state_from;
} MacOptions;

static MacCfg g_cfg;
static MacFound g_found;
static MacWhere g_where;
#if CIV_OBSERVER
static int g_chosen = -1;
static int g_zoom_chosen = -99;                /* none (the levels are -7..7) */
static int g_wheel_chosen = -1;
static int g_windowless_chosen = -1;
static int g_dos_chosen = -1;                 /* OPT-GFX-EGA-07: the player's DOS driver (0 VGA, 1 EGA, 2 PC-98), -1: none */
#endif
static int g_subtype_chosen = -1;             /* OPT-DISPLAY-MODEL-03: the player's windowed subtype, -1: none */
static int g_native_menu_chosen = -1;         /* OPT-DISPLAY-NATIVE-MENU: the player's "OS Native Menu", -1: none */
static int g_popup_chosen = -1;               /* MODERN-47: the player's "Popup Scale" (1..3), -1: none */
static int g_tool_chosen = -1;                /* MODERN-56: the player's "Tool Window Scale" (1..3), -1: none */
static int g_aspect_chosen = -1;
static int g_aspect_play_chosen = -1;
static int g_crt_chosen = -1;
static int g_one_chosen = -1;                 /* 1:1: the player's last "1:1 Pixels in Gameplay" state, -1: none */
static int g_audio_chosen = -1;               /* OPT-AUDIO-CORE-02: the player's audio source, -1: none */
static int g_dos_recorded;

static void fail(const char *text)
{
    (void)hm_message_box(text, HOST_CAPTION, HM_MB_OK | HM_MB_ICONEXCLAMATION);
    exit(2);
}

/* ---- the command line (civ64_start.c civ64_parse_args) ------------------------------------------------------- */
static const char g_usage[] =
    "Usage: civ64 [--data <dir>] [--dos-data <dir|zip|none>] [--amiga-data <dir|none>] [--atari-data <dir|none>] [--music-sfx <dir|zip|none>] [--fullscreen] "
    "[--window <W>x<H>] [--scale auto|1..8] [--scale-mode integer|fit] [--filter nearest|sharp|smooth|scalenx] "
    "[--aspect square|4:3|gameplay|both] [--timing classic|host] [--dump-frames <dir>] [--dump-presented <dir>] "
    "[--graphics windows|dos|dos-ega|dos-pc98|amiga|atarist|snes] [--zoom default|-7..+7] [--windowless 0|1] [--crt 0|1] [--multi-instance]";

static int copy_arg(char *dst, const char *src)
{
    size_t len = strlen(src);
    if (len == 0u || len >= MAC_PATH) {
        return -1;
    }
    memcpy(dst, src, len + 1u);
    return 0;
}

static int parse_args(int argc, char **argv, MacOptions *o, char *err, size_t n)
{
    int i;
    memset(o, 0, sizeof *o);
    o->timing = W16_TIMING_CLASSIC;
    o->policy = -1;
    o->filter = -1;
    o->aspect = -1;
    o->graphics = -1;
    o->dos_ega = -1;
    o->windowless = -1;
    o->crt = -1;
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (strncmp(a, "-psn_", 5) == 0) {
            continue;                          /* the process serial number of an old Finder start */
        }
        if (a[0] == '-' && a[1] != '-' && (strncmp(a, "-NS", 3) == 0 || strncmp(a, "-Apple", 6) == 0)) {
            i++;                               /* a user default given on the command line (Xcode's), with its value */
            continue;
        }
        if (strcmp(a, "--fullscreen") == 0) {
            o->fullscreen = 1;
            continue;
        }
        if (strcmp(a, "--multi-instance") == 0) {
            o->multi_instance = 1;
            continue;
        }
        if (v == NULL) {
            snprintf(err, n, "%s", g_usage);
            return -1;
        }
        if (strcmp(a, "--data") == 0) {
            if (copy_arg(o->data, v) != 0) {
                snprintf(err, n, "The --data directory name is empty or too long.");
                return -1;
            }
        } else if (strcmp(a, "--dos-data") == 0) {
            if (copy_arg(o->dos_data, v) != 0) {
                snprintf(err, n, "The --dos-data name is empty or too long.");
                return -1;
            }
        } else if (strcmp(a, "--amiga-data") == 0) {
            if (copy_arg(o->amiga_data, v) != 0) {
                snprintf(err, n, "The --amiga-data directory name is empty or too long.");
                return -1;
            }
        } else if (strcmp(a, "--atari-data") == 0) {
            if (copy_arg(o->atari_data, v) != 0) {
                snprintf(err, n, "The --atari-data directory name is empty or too long.");
                return -1;
            }
        } else if (strcmp(a, "--music-sfx") == 0) {
            if (copy_arg(o->music, v) != 0) {
                snprintf(err, n, "The --music-sfx name is empty or too long.");
                return -1;
            }
        } else if (strcmp(a, "--dump-frames") == 0) {
            if (copy_arg(o->dump, v) != 0) {
                snprintf(err, n, "The --dump-frames directory name is empty or too long.");
                return -1;
            }
        } else if (strcmp(a, "--dump-presented") == 0) {
            if (copy_arg(o->dump_presented, v) != 0) {
                snprintf(err, n, "The --dump-presented directory name is empty or too long.");
                return -1;
            }
        } else if (strcmp(a, "--scale") == 0) {
            if (strcmp(v, "auto") == 0) {
                o->scale = 0;
            } else if (v[0] >= '1' && v[0] <= '8' && v[1] == '\0') {
                o->scale = v[0] - '0';
            } else {
                snprintf(err, n, "--scale takes auto or a whole number from 1 to 8.");
                return -1;
            }
        } else if (strcmp(a, "--scale-mode") == 0) {
            o->policy = strcmp(v, "integer") == 0 ? PRESENT_INTEGER : strcmp(v, "fit") == 0 ? PRESENT_FIT : -2;
            if (o->policy == -2) {
                snprintf(err, n, "--scale-mode takes integer or fit.");
                return -1;
            }
        } else if (strcmp(a, "--filter") == 0) {
            o->filter = strcmp(v, "nearest") == 0   ? PRESENT_NEAREST
                        : strcmp(v, "sharp") == 0   ? PRESENT_SHARP
                        : strcmp(v, "smooth") == 0  ? PRESENT_SMOOTH    /* FILTER-65 */
                        : strcmp(v, "scalenx") == 0 ? PRESENT_SCALENX
                                                    : -2;
            if (o->filter == -2) {
                snprintf(err, n, "--filter takes nearest, sharp, smooth or scalenx.");
                return -1;
            }
        } else if (strcmp(a, "--aspect") == 0) {
            o->aspect = strcmp(v, "square") == 0     ? PRESENT_SQUARE
                        : strcmp(v, "4:3") == 0      ? PRESENT_ASPECT_4_3
                        : strcmp(v, "gameplay") == 0 ? PRESENT_ASPECT_PLAY
                        : strcmp(v, "both") == 0     ? (PRESENT_ASPECT_4_3 | PRESENT_ASPECT_PLAY)
                                                     : -2;
            if (o->aspect == -2) {
                snprintf(err, n, "--aspect takes square, 4:3, gameplay or both.");
                return -1;
            }
        } else if (strcmp(a, "--graphics") == 0) {
            o->graphics = strcmp(v, "windows") == 0    ? PRESENT_PROFILE_WINDOWS
                          : strcmp(v, "dos") == 0      ? PRESENT_PROFILE_DOS
                          : strcmp(v, "dos-ega") == 0  ? PRESENT_PROFILE_DOS   /* OPT-GFX-EGA-07: its EGA driver */
                          : strcmp(v, "dos-pc98") == 0 ? PRESENT_PROFILE_DOS   /* OPT-GFX-PC98-03: its PC-98 driver */
                          : strcmp(v, "amiga") == 0    ? PRESENT_PROFILE_AMIGA
                          : strcmp(v, "atarist") == 0  ? PRESENT_PROFILE_ATARI_ST
                          : strcmp(v, "snes") == 0     ? PRESENT_PROFILE_SNES  /* OPT-GFX-SNES-02 */
                                                       : -2;
            if (o->graphics == -2) {
                snprintf(err, n, "--graphics takes windows, dos, dos-ega, dos-pc98, amiga, atarist or snes.");
                return -1;
            }
            o->dos_ega = o->graphics != PRESENT_PROFILE_DOS ? -1 : strcmp(v, "dos-pc98") == 0 ? 2 : strcmp(v, "dos-ega") == 0;
        } else if (strcmp(a, "--zoom") == 0) {
            o->zoom = strcmp(v, "default") == 0 || strcmp(v, "0") == 0 ? 0
                      : (v[0] == '-' || v[0] == '+') && v[1] >= '1' && v[1] <= '7' && v[2] == '\0'
                          ? (v[0] == '-' ? -(int)(v[1] - '0') : (int)(v[1] - '0'))
                          : -99;
            if (o->zoom == -99) {
                snprintf(err, n, "--zoom takes default, 0, -7 to -1 (half size at -7) or +1 to +7 (double at +7).");
                return -1;
            }
            o->zoom_given = 1;
        } else if (strcmp(a, "--crt") == 0) {
            o->crt = strcmp(v, "1") == 0 ? 1 : strcmp(v, "0") == 0 ? 0 : -2;
            if (o->crt == -2) {
                snprintf(err, n, "--crt takes 0 or 1.");
                return -1;
            }
        } else if (strcmp(a, "--windowless") == 0) {
            o->windowless = strcmp(v, "1") == 0 ? 1 : strcmp(v, "0") == 0 ? 0 : -2;
            if (o->windowless == -2) {
                snprintf(err, n, "--windowless takes 0 or 1.");
                return -1;
            }
        } else if (strcmp(a, "--window") == 0) {
            int w = 0;
            int h = 0;
            char extra = '\0';
            if (sscanf(v, "%dx%d%c", &w, &h, &extra) != 2 || w < 640 || h < 480 || w > 16384 || h > 16384) {
                snprintf(err, n, "--window takes the client size WxH, at least 640x480 (for example 1920x1080).");
                return -1;
            }
            o->window_w = w;
            o->window_h = h;
        } else if (strcmp(a, "--state-load") == 0) {   /* FORUM-63 (state63): internal (mac_state.h) */
            if (v[0] < '1' || v[0] > '5' || v[1] != '\0') {
                snprintf(err, n, "--state-load takes a slot from 1 to 5.");
                return -1;
            }
            o->state_load = v[0] - '0';
        } else if (strcmp(a, "--state-from") == 0) {   /* FORUM-63 (state63): internal */
            o->state_from = strtol(v, NULL, 10);
        } else if (strcmp(a, "--timing") == 0) {
            if (strcmp(v, "host") == 0) {
                o->timing = W16_TIMING_HOST;
            } else if (strcmp(v, "classic") == 0) {
                o->timing = W16_TIMING_CLASSIC;
            } else {
                snprintf(err, n, "--timing takes classic or host.");
                return -1;
            }
        } else {
            snprintf(err, n, "%s", g_usage);
            return -1;
        }
        i++;
    }
    if (o->window_w > 0 && o->scale > 0) {
        snprintf(err, n, "--window and --scale cannot be combined: both set the first size.");
        return -1;
    }
    return 0;
}

/* ---- the data directory (civ64_start.c civ64_open_data) ------------------------------------------------------ */
static int open_data(const char *dir, char full[MAC_PATH], uint8_t **data, uint32_t *size, char *err, size_t n)
{
    char real[PATH_MAX];
    char exe[MAC_PATH];
    struct stat st;
    FILE *f;
    uint8_t *buf;
    char sha[65];
    *data = NULL;
    *size = 0u;
    if (stat(dir, &st) != 0 || !S_ISDIR(st.st_mode)) {
        snprintf(err, n, "The data directory %s does not exist.", dir);
        return -1;
    }
    if (hm_refused_dir(dir)) {
        snprintf(err, n,
                 "The data directory %s is refused: civ64 never runs in the original game directory (original/CIVWIN). "
                 "Copy the game's files to another directory and pass it with --data.",
                 dir);
        return -1;
    }
    /* the same refusal for the folder a symbolic link leads to (phase 8 audit A5) */
    if (realpath(dir, real) == NULL || strlen(real) >= MAC_PATH) {
        snprintf(err, n, "The data directory %s cannot be opened.", dir);
        return -1;
    }
    if (hm_refused_dir(real)) {
        snprintf(err, n,
                 "The data directory leads to %s and is refused: civ64 never runs in the original game directory "
                 "(original/CIVWIN). Copy the game's files to another directory and pass it with --data.",
                 real);
        return -1;
    }
    strcpy(full, real);
    if (hm_set_datadir(full) != 0) {
        snprintf(err, n, "The data directory name is too long: %s", full);
        return -1;
    }
    if (!hm_find_name(full, "civ.exe", 0, exe, sizeof exe)) {
        snprintf(err, n,
                 "The data directory %s has no civ.exe. civ64 needs your own copy of Civilization for Windows (the "
                 "pinned civ.exe and its data files).",
                 full);
        return -1;
    }
    if (stat(exe, &st) != 0 || st.st_size != (off_t)CIV_EXE_SIZE) {
        snprintf(err, n, "civ.exe in %s is not the pinned version (its size is not 832,512 bytes).", full);
        return -1;
    }
    buf = (uint8_t *)malloc(CIV_EXE_SIZE);
    f = fopen(exe, "rb");
    if (buf == NULL || f == NULL || fread(buf, 1u, CIV_EXE_SIZE, f) != CIV_EXE_SIZE) {
        if (f != NULL) {
            fclose(f);
        }
        free(buf);
        snprintf(err, n, "civ.exe in %s cannot be read.", full);
        return -1;
    }
    fclose(f);
    sha256_hex(buf, CIV_EXE_SIZE, sha);
    if (strcmp(sha, CIV_EXE_SHA256) != 0) {
        free(buf);
        snprintf(err, n, "civ.exe in %s is not the pinned version (its SHA-256 differs).", full);
        return -1;
    }
    *data = buf;
    *size = CIV_EXE_SIZE;
    return 0;
}

/* ---- the settings (civ64_main.c) ------------------------------------------------------------------------------ */
static int remembered(const char *key, const char *const *names, int count)
{
    const char *v = mac_cfg_get(&g_cfg, key);
    int i;
    for (i = 0; v != NULL && i < count; i++) {
        if (strcmp(v, names[i]) == 0) {
            return i;
        }
    }
    return -1;
}

static const char *const g_policies[] = {"integer", "fit"};
/* FILTER-65: PresentFilter order; an earlier build reads "smooth" or "scalenx" as absent: nearest */
static const char *const g_filters[] = {"nearest", "sharp", "smooth", "scalenx"};
#if CIV_OBSERVER
static const char *const g_graphics[] = {"windows", "dos", "amiga", "atarist", "snes"};
/* the key map_zoom_step, level + 7, and the earlier builds' keys map_zoom and zoom (civ64_main.c; unit ZF) */
static const char *const g_zooms[] = {"-7", "-6", "-5", "-4", "-3", "-2", "-1", "0",
                                      "1",  "2",  "3",  "4",  "5",  "6",  "7"};
static const char *const g_zooms_5[] = {"-2", "-1", "0", "1", "2"};
static const char *const g_zooms_3[] = {"-1", "0", "1"};
#endif

/* an ASCII settings value as the wide string the portable parsers take (pdisplay_intent, paudio_intent): out, or NULL
 * for an absent key; a value too long or not ASCII reads as "?" (not understood) */
static const wchar_t *wide_value(const char *v, wchar_t out[32])
{
    size_t i;
    if (v == NULL) {
        return NULL;
    }
    for (i = 0; v[i] != '\0' && i + 1 < 32u; i++) {
        if ((unsigned char)v[i] >= 0x80u) {
            break;
        }
        out[i] = (wchar_t)(unsigned char)v[i];
    }
    out[i] = 0;
    if (v[i] != '\0') {
        out[0] = L'?';
        out[1] = 0;
    }
    return out;
}

/* a wide ASCII key (pdisplay_style_key, paudio_key) as the UTF-8 settings value; "" for NULL */
static const char *narrow_key(const wchar_t *w, char out[32])
{
    size_t i;
    for (i = 0; w != NULL && w[i] != 0 && i + 1 < 32u; i++) {
        out[i] = (char)w[i];
    }
    out[i] = '\0';
    return out;
}

static void save_settings(void)
{
    int policy;
    int filter;
    int aspect;
    char frame[256];
    int mx = 0;
    present_get_options(&policy, &filter, &aspect);
    (void)aspect;
    (void)mac_cfg_set(&g_cfg, "scale_mode", g_policies[policy == PRESENT_FIT ? 1 : 0]);
    (void)mac_cfg_set(&g_cfg, "filter", g_filters[filter >= 0 && filter <= PRESENT_SCALENX ? filter : 0]);
    (void)mac_cfg_set_aspect(&g_cfg, g_aspect_chosen);
    (void)mac_cfg_set_aspect_play(&g_cfg, g_aspect_play_chosen);
    if (g_audio_chosen >= 0 && paudio_key(g_audio_chosen) != NULL) {
        /* OPT-AUDIO-CORE-02: the player's audio source as audio_source, and for the builds before it as alt_sounds
         * (extension AMS: "1" Custom, "0" any other) */
        char key[32];
        (void)mac_cfg_set(&g_cfg, "audio_source", narrow_key(paudio_key(g_audio_chosen), key));
        (void)mac_cfg_set(&g_cfg, "alt_sounds", g_audio_chosen == PAUDIO_CUSTOM ? "1" : "0");
    }
    if (g_crt_chosen >= 0) {
        (void)mac_cfg_set(&g_cfg, "crt_scanlines", g_crt_chosen ? "1" : "0");
    }
    if (g_one_chosen >= 0) {
        /* 1:1 (unit ONE, the user's direction of 2026-10-25: remembered): "1:1 Pixels in Gameplay" */
        (void)mac_cfg_set(&g_cfg, "one_to_one", g_one_chosen ? "1" : "0");
    }
    if (g_popup_chosen >= 1) {
        /* MODERN-47: "Popup Scale" 1x, 2x or 3x */
        (void)mac_cfg_set(&g_cfg, "popup_scale", g_popup_chosen == 3 ? "3" : g_popup_chosen == 2 ? "2" : "1");
    }
    if (g_tool_chosen >= 1) {
        /* MODERN-56: "Tool Window Scale" 1x, 2x or 3x */
        (void)mac_cfg_set(&g_cfg, "tool_scale", g_tool_chosen == 3 ? "3" : g_tool_chosen == 2 ? "2" : "1");
    }
    (void)mac_cfg_set(&g_cfg, "fullscreen", hm_fullscreen() ? "1" : "0");
#if CIV_OBSERVER
    if (g_chosen >= 0 && g_chosen < PRESENT_PROFILES) {
        /* the player's switch; --graphics alone is never written.  OPT-GFX-EGA-07: the DOS profile as dos, dos-ega or
         * dos-pc98 (MODERN-52: its driver to come).  A style beside the profiles (Modern, Custom) is written by its
         * own code: never overwritten here as windows */
        int d = present_dos_driver_to_come();
        (void)mac_cfg_set(&g_cfg, "graphics", g_chosen == PRESENT_PROFILE_DOS && d == 2 ? "dos-pc98" :
                                              g_chosen == PRESENT_PROFILE_DOS && d ? "dos-ega" : g_graphics[g_chosen]);
    }
    if (g_dos_chosen >= 0) {
        /* OPT-GFX-EGA-07: the DOS driver to come (MODERN-52: the chord's steps too), kept while another style is */
        int d = present_dos_driver_to_come();
        (void)mac_cfg_set(&g_cfg, "dos_graphics", d == 2 ? "pc98" : d ? "ega" : "vga");
    }
    if (g_zoom_chosen >= PMAP_ZOOM_OUT && g_zoom_chosen <= PMAP_ZOOM_IN) {
        (void)mac_cfg_set(&g_cfg, "map_zoom_step", g_zooms[g_zoom_chosen - PMAP_ZOOM_OUT]);
    }
    if (g_wheel_chosen >= 0) {
        (void)mac_cfg_set_flag(&g_cfg, "wheel_zoom", g_wheel_chosen);
    }
    if (g_windowless_chosen >= 0) {
        /* OPT-DISPLAY-MODEL-03: play_style holds it, and the old key windowless the same for older builds */
        char key[32];
        (void)mac_cfg_set(&g_cfg, "play_style",
                          narrow_key(pdisplay_style_key(g_windowless_chosen ? PDISPLAY_WINDOWLESS : PDISPLAY_WINDOWED),
                                     key));
        (void)mac_cfg_set_flag(&g_cfg, "windowless", g_windowless_chosen);
    }
#endif
    if (g_subtype_chosen >= 0 && pdisplay_subtype_key(g_subtype_chosen) != NULL) {
        char key[32];                          /* OPT-DISPLAY-MODEL-03: the windowed subtype */
        (void)mac_cfg_set(&g_cfg, "window_presentation", narrow_key(pdisplay_subtype_key(g_subtype_chosen), key));
    }
    if (g_native_menu_chosen >= 0) {
        (void)mac_cfg_set(&g_cfg, "native_game_menu", g_native_menu_chosen ? "1" : "0");   /* OPT-DISPLAY-NATIVE-MENU */
    }
    if (hm_placement(frame, sizeof frame, &mx)) {
        (void)mac_cfg_set(&g_cfg, "window_mac", frame);
        (void)mac_cfg_set(&g_cfg, "maximized", mx ? "1" : "0");
    }
    mac_custom_save_settings(&g_cfg);          /* CUSTOM-03: graphics=custom while Custom is chosen */
    /* OPT-STATE-003: the outcome for the Options footer (no per-user folder: nothing is saved) */
    hm_set_settings_saved(g_cfg.path[0] == '\0'         ? HM_SETTINGS_NO_FILE
                          : mac_cfg_save(&g_cfg) == 0 ? HM_SETTINGS_SAVED
                                                      : HM_SETTINGS_UNSAVED);
}

static void profile_chosen(int profile)
{
    mac_custom_profile_chosen(profile);        /* CUSTOM-03: another style than Custom's own switch ends Custom */
#if CIV_OBSERVER
    g_chosen = profile;
    if (profile == PRESENT_PROFILE_DOS && (g_dos_chosen >= 0 || present_dos_driver_to_come() != 0)) {
        g_dos_chosen = present_dos_driver_to_come();   /* MODERN-52: the chord's driver steps */
    }
#else
    (void)profile;
#endif
    save_settings();
}

/* OPT-GFX-EGA-07: the player's DOS driver (0 VGA, 1 EGA, 2 PC-98; MODERN-52: switched live), remembered as
 * dos_graphics and as the DOS style of the key graphics */
static void dos_driver_chosen(int d)
{
#if CIV_OBSERVER
    g_dos_chosen = d >= 0 && d <= 2 ? d : 0;
    g_chosen = PRESENT_PROFILE_DOS;
#else
    (void)d;
#endif
    save_settings();
}

/* OPT-DISPLAY-MODEL-03: the windowed subtype (window_presentation); the settings hook, called right after, writes it */
static void subtype_chosen(int subtype)
{
    g_subtype_chosen = subtype;
}

/* OPT-DISPLAY-NATIVE-MENU: "OS Native Menu" (native_game_menu); the settings hook writes it */
static void native_menu_chosen(int on)
{
    g_native_menu_chosen = on != 0;
}

/* MODERN-47 / MODERN-56: the popups' and the tool windows' factors; the settings hook writes them */
static void popup_chosen(int n)
{
    g_popup_chosen = n;
}

static void tool_chosen(int n)
{
    g_tool_chosen = n;
}

static void zoom_chosen(int level)
{
#if CIV_OBSERVER
    g_zoom_chosen = level;
#else
    (void)level;
#endif
    save_settings();
}

static void windowless_chosen(int on)
{
#if CIV_OBSERVER
    g_windowless_chosen = on != 0;
#else
    (void)on;
#endif
}

static void wheel_chosen(int on)
{
#if CIV_OBSERVER
    g_wheel_chosen = on != 0;
#else
    (void)on;
#endif
    save_settings();
}

static void aspect_chosen(int four_three)
{
    g_aspect_chosen = four_three != 0;
}

static void aspect_play_chosen(int four_three)
{
    g_aspect_play_chosen = four_three != 0;
}

/* OPT-AUDIO-CORE-02: the player's audio source (the app menu's Audio items), written as the keys audio_source and
 * alt_sounds by the settings hook called right after */
static void audio_chosen(int source)
{
    g_audio_chosen = source;
}

static void crt_chosen(int on)
{
    g_crt_chosen = on != 0;
}

/* 1:1: Display's "1:1 Pixels in Gameplay", written as the key one_to_one by the settings hook called right after */
static void one_chosen(int on)
{
    g_one_chosen = on != 0;
}

/* GAMEDATA-61: the Amiga and Atari ST sources (mac_asset_start: --amiga-data / --atari-data read where they are, else
 * the remembered key copied into GameData first, else GameData's archive, else 1.2.5's amiga / atarist folder next to
 * the application copied in), kept for the run; the Locate items copy the chosen files into GameData */
static MacAsset g_amiga;
static void amiga_start(const MacOptions *opt)
{
    if (mac_asset_start(&g_where, &g_cfg, &g_amiga, opt->amiga_data, "amiga_data", MAC_ED_AMIGA, "game", "amiga") == 0)
        (void)pamiga_open(mac_asset_read, &g_amiga);
}
static void locate_amiga(void)
{
    (void)mac_locate_edition_choose(MAC_ED_AMIGA, &g_where, &g_cfg);
}
static MacAsset g_atari;
static void atari_start(const MacOptions *opt)
{
    if (mac_asset_start(&g_where, &g_cfg, &g_atari, opt->atari_data, "atari_data", MAC_ED_ATARI, "game.prg",
                        "atarist") == 0)
        (void)patari_open(mac_asset_read, &g_atari);
}
static void locate_atari(void)
{
    (void)mac_locate_edition_choose(MAC_ED_ATARI, &g_where, &g_cfg);
}
static void locate_dos(void)
{
    if (mac_locate_dos_choose(&g_where, &g_cfg) > 0) {
        g_dos_recorded = 1;
        present_set_dos_located(1);
    }
}

static int dos_present(void)
{
    return pdos_assets_status() == PDOS_OK || g_dos_recorded;
}

/* GAMEDATA-61: the Graphics submenu's "Choose Files" items (host_macos.h hm_edition_choose): an edition's files
 * picked, checked and copied into GameData for the next start (DOS: "Locate DOS Files..."'s path, which also tells
 * the DOS refusal's hint to name a restart).  1 copied, 0 cancelled or refused. */
static int locate_edition(int ed)
{
    if (ed == MAC_ED_DOS) {
        int before = g_dos_recorded;
        locate_dos();
        return g_dos_recorded && !before ? 1 : 0;
    }
    return mac_locate_edition_choose(ed, &g_where, &g_cfg) > 0;
}

/* ---- OPT-GFX-PC98-03, OPT-GFX-SNES-02, MT32-05: the sources read once at the start (civ64_main.c pc98_start,
 * pc98_driver, snes_start, mt32_start) ---- */
static MacAsset g_pc98;

/* the PC-98 source (pc98_data copied in, else GameData/Civ-PC98.zip), kept for the run; its pictures, sprite files and
 * CREDITS.TXT given to the PC-98 graphics' store (all or none) */
static void pc98_start(void)
{
    if (mac_pc98_start(&g_where, &g_cfg, &g_pc98) == 0 && g_pc98.where[0] != '\0') {
        (void)pdos_p98_store_open(mac_asset_read, &g_pc98, NULL);
    }
}

/* the source's YSOUND.CVL (malloc'd, *n its size) when it is the pinned file, else NULL */
static uint8_t *pc98_driver(size_t *n)
{
    uint8_t *cvl;
    int size = g_pc98.where[0] != '\0' ? mac_asset_read(&g_pc98, PDOS_AUDIO_PC98_FILE, NULL, 0u) : -1;
    *n = 0u;
    if (size != (int)PDOS_AUDIO_PC98_SIZE) {
        return NULL;
    }
    cvl = (uint8_t *)malloc((size_t)size);
    if (cvl == NULL) {
        return NULL;
    }
    if (mac_asset_read(&g_pc98, PDOS_AUDIO_PC98_FILE, cvl, (uint32_t)size) != size ||
        !pdos_audio_pc98_pinned(cvl, (size_t)size)) {
        free(cvl);
        return NULL;
    }
    *n = (size_t)size;
    return cvl;
}

/* GameData/MT32-ROMs.zip's bytes (malloc'd, at most 4 MiB), NULL when it is missing or unreadable */
static uint8_t *mt32_zip(uint32_t *n)
{
    char p[MAC_PATH];
    FILE *f;
    long len;
    uint8_t *b = NULL;
    *n = 0u;
    if (!mac_gamedata(&g_where, MT32_ROMS_ZIP, p) || (f = fopen(p, "rb")) == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (len = ftell(f)) > 0 && len <= (4L << 20) && fseek(f, 0, SEEK_SET) == 0 &&
        (b = (uint8_t *)malloc((size_t)len)) != NULL) {
        if (fread(b, 1u, (size_t)len, f) == (size_t)len) {
            *n = (uint32_t)len;
        } else {
            free(b);
            b = NULL;
        }
    }
    fclose(f);
    return b;
}

/* ---- the audio sources (civ64_main.c's OPT-AUDIO-*-04/05 registrations) ---- */

/* paudio_intent over the UTF-8 settings (the keys are ASCII; any other byte makes an unknown value) */
static int audio_intent(const char *audio_source, const char *alt_sounds)
{
    wchar_t a[32], b[32];
    return paudio_intent(wide_value(audio_source, a), wide_value(alt_sounds, b));
}

#if CIV_OBSERVER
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

/* OPT-AUDIO-MT32-04/05: the MT-32 the dos-mt32 source's MIDI bytes play on, libmt32emu over the ROMs of
 * MT32-ROMs.zip; pdos_audio opens and closes it with its driver */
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

/* the ROMs from the bytes of MT32-ROMs.zip (NULL: none), then RSOUND.CVL on them: 1, or 0.  The synthesizer holds
 * copies of the ROMs, so they are freed here. */
static int mt32_start(const uint8_t *zip, uint32_t n)
{
    char err[200];
    int ok = zip != NULL && mt32_roms_load(zip, n, &g_mt32_roms, err, sizeof err) == 0;
    if (ok) {
        pdos_audio_set_synth(&g_mt32_synth);
        ok = pdos_audio_open(PDOS_AUDIO_MT32, PDOS_AUDIO_RATE) == 0;
        mt32_roms_free(&g_mt32_roms);
    }
    return ok;
}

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

/* the Atari and SNES sources take their own ids, mapped by sound_probe just before hm_audio_sound_id */
static int g_atari_sound = -1;
static int g_snes_sound = -1;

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

/* the leaders' theme ids read from the core's g_civAttributes: 1, or 0 when a read failed */
static int civ_themes(int theme[PATARI_AUDIO_CIVS], int alt[PATARI_AUDIO_CIVS])
{
    int ok = 1;
    unsigned c;
    for (c = 0u; c < PATARI_AUDIO_CIVS; c++) {
        uint32_t record = PATARI_AUDIO_WIN16_CIVS + PATARI_AUDIO_WIN16_CIV_SIZE * c;
        theme[c] = (int16_t)w16q_rd16((vptr_t)(record + PATARI_AUDIO_WIN16_THEME), &ok);
        alt[c] = (int16_t)w16q_rd16((vptr_t)(record + PATARI_AUDIO_WIN16_ALT), &ok);
    }
    return ok;
}

/* the game's sound events, read at PlaySoundEffect's entry probe (civ64_main.c's sound_probe) */
static void sound_probe(void *ctx, const ObsProbe *p)
{
    int id = pdos_audio_sound_id(p);
    (void)ctx;
    if (id >= 0) {
        int theme[PATARI_AUDIO_CIVS], alt[PATARI_AUDIO_CIVS];
        int ok = (patari_audio_ready() || psnes_audio_ready()) && civ_themes(theme, alt);
        g_atari_sound = patari_audio_ready() ? (ok ? patari_audio_map(id, p->ra, theme, alt) : -1) : -1;
        g_snes_sound = psnes_audio_ready() ? (ok ? psnes_audio_map(id, theme, alt) : psnes_audio_map(id, NULL, NULL))
                                           : -1;
        hm_audio_sound_id(id);
    }
}
#endif

/* Every audio source's stream, before the window, the clock or the emulation exist: DOS IBM, Tandy and AdLib from
 * the DOS source's ISOUND/TSOUND/ASOUND.CVL (the store, already open); MT-32 from the bytes of MT32-ROMs.zip (NULL:
 * none); Amiga and Atari ST from their GameData sources (amiga_start, atari_start); PC-98 from the bytes of YSOUND.CVL
 * (NULL: none); SNES from the cartridge image's bytes (NULL: none; a cartridge another step opened stays in use).
 * A source whose files are missing is registered without media: "Files not loaded", as on Windows.  The bytes are
 * read here only; the caller keeps or frees them. */
static void audio_start(const uint8_t *mt32_zip, uint32_t mt32_size, const uint8_t *pc98_cvl, size_t pc98_size,
                        const uint8_t *snes_rom, size_t snes_size)
{
#if CIV_OBSERVER
    hm_set_audio_stream(PAUDIO_DOS_IBM, dos_render, dos_event, &g_dos_driver[PDOS_AUDIO_IBM], PDOS_AUDIO_RATE,
                        pdos_audio_open(PDOS_AUDIO_IBM, PDOS_AUDIO_RATE) == 0);
    hm_set_audio_stream(PAUDIO_DOS_TANDY, dos_render, dos_event, &g_dos_driver[PDOS_AUDIO_TANDY], PDOS_AUDIO_RATE,
                        pdos_audio_open(PDOS_AUDIO_TANDY, PDOS_AUDIO_RATE) == 0);
    hm_set_audio_stream(PAUDIO_DOS_ADLIB, dos_render, dos_event, &g_dos_driver[PDOS_AUDIO_ADLIB], PDOS_AUDIO_RATE,
                        pdos_audio_open(PDOS_AUDIO_ADLIB, PDOS_AUDIO_RATE) == 0);
    hm_set_audio_stream(PAUDIO_DOS_MT32, dos_render, dos_event, &g_dos_driver[PDOS_AUDIO_MT32], PDOS_AUDIO_RATE,
                        mt32_start(mt32_zip, mt32_size));
    hm_set_audio_stream(PAUDIO_AMIGA, amiga_render, amiga_event, NULL, PAMIGA_PAULA_RATE,
                        g_amiga.where[0] != '\0' && pamiga_audio_open(mac_asset_read, &g_amiga) == 0);
    hm_set_audio_stream(PAUDIO_ATARI_ST, atari_render, atari_event, NULL, PATARI_YM_RATE,
                        g_atari.where[0] != '\0' && patari_audio_open(mac_asset_read, &g_atari) == 0);
    hm_set_audio_stream(PAUDIO_PC98, dos_render, dos_event, &g_pc98_driver, PDOS_AUDIO_RATE,
                        pc98_cvl != NULL && pdos_audio_open_pc98(pc98_cvl, pc98_size, PDOS_AUDIO_RATE) == 0);
    if (snes_rom != NULL) {
        (void)psnes_audio_open(snes_rom, snes_size);
    }
    hm_set_audio_stream(PAUDIO_SNES, snes_render, snes_event, NULL, PSNES_AUDIO_RATE, psnes_audio_ready());
#else
    (void)mt32_zip;
    (void)mt32_size;
    (void)pc98_cvl;
    (void)pc98_size;
    (void)snes_rom;
    (void)snes_size;
#endif
}

static void layout_saved(int w, int h)
{
    char v[24];
    const char *old = mac_cfg_get(&g_cfg, "layout_screen");
    snprintf(v, sizeof v, "%dx%d", w, h);
    if (old == NULL || strcmp(old, v) != 0) {
        (void)mac_cfg_set(&g_cfg, "layout_screen", v);
        (void)mac_cfg_save(&g_cfg);
    }
}

static void layout_screen(int16_t *w, int16_t *h)
{
    const char *v = mac_cfg_get(&g_cfg, "layout_screen");
    int a = 0;
    int b = 0;
    char extra = '\0';
    *w = 0;
    *h = 0;
    if (v != NULL && sscanf(v, "%dx%d%c", &a, &b, &extra) == 2 && a >= 640 && a <= 2726 && b >= 480 && b <= 1600) {
        *w = (int16_t)a;
        *h = (int16_t)b;
    }
}

static int start_aspect(const MacOptions *o)
{
    if (o->aspect >= 0) {
        return o->aspect;
    }
    return (mac_cfg_flag(&g_cfg, "aspect_4_3") == 0 ? PRESENT_SQUARE : PRESENT_ASPECT_4_3) |
           (mac_cfg_flag(&g_cfg, "aspect_play_4_3") == 1 ? PRESENT_ASPECT_PLAY : PRESENT_SQUARE);
}

/* civ64_start_graphics: --graphics, else the key graphics (dos, dos-ega and dos-pc98 the DOS profile; anything else
 * reads as Windows; Modern and Custom are another unit's), else Windows */
static int start_graphics(const MacOptions *o)
{
    const char *v = mac_cfg_get(&g_cfg, "graphics");
    if (o->graphics >= 0) {
        return o->graphics;
    }
    return v != NULL && strcmp(v, "snes") == 0 ? PRESENT_PROFILE_SNES :
           v != NULL && strcmp(v, "atarist") == 0 ? PRESENT_PROFILE_ATARI_ST :
           v != NULL && strcmp(v, "amiga") == 0 ? PRESENT_PROFILE_AMIGA :
           v != NULL && (strcmp(v, "dos") == 0 || strcmp(v, "dos-ega") == 0 || strcmp(v, "dos-pc98") == 0)
               ? PRESENT_PROFILE_DOS
               : PRESENT_PROFILE_WINDOWS;
}

/* civ64_start_dos_ega (OPT-GFX-EGA-07, OPT-GFX-PC98-03): the run's DOS driver, 0 VGA, 1 EGA, 2 PC-98: --graphics
 * dos / dos-ega / dos-pc98, else the key graphics, else the key dos_graphics (the DOS style chosen last), else VGA */
static int start_dos_driver(const MacOptions *o)
{
    const char *v = mac_cfg_get(&g_cfg, "graphics");
    const char *d = mac_cfg_get(&g_cfg, "dos_graphics");
    if (o->dos_ega >= 0) {
        return o->dos_ega;
    }
    if (v != NULL && strcmp(v, "dos-ega") == 0) {
        return 1;
    }
    if (v != NULL && strcmp(v, "dos-pc98") == 0) {
        return 2;
    }
    if (v != NULL && strcmp(v, "dos") == 0) {
        return 0;
    }
    return d != NULL && strcmp(d, "pc98") == 0 ? 2 : d != NULL && strcmp(d, "ega") == 0;
}

/* MODERN-47 / MODERN-56: the remembered popup_scale / tool_scale ("2" or "3"), else 1x (an unknown value stays) */
static int remembered_scale(const char *key)
{
    const char *v = mac_cfg_get(&g_cfg, key);
    return v != NULL && strcmp(v, "3") == 0 ? 3 : v != NULL && strcmp(v, "2") == 0 ? 2 : 1;
}

/* the windowless Windows menus' tile, the user's single exception (PAU1): the application's resource */
static void menu_image(void)
{
    NSString *p = [NSBundle.mainBundle pathForResource:@"civ-winmenu-bg" ofType:@"png"];
    NSData *d = p != nil ? [NSData dataWithContentsOfFile:p] : nil;
    if (d != nil && d.length > 0u) {
        (void)present_set_menu_png((const uint8_t *)d.bytes, (uint32_t)d.length);
    }
}

/* ---- extension SI: one civ64 at a time ------------------------------------------------------------------------- */
#define SI_TEXT_OFF 0x0056u
#define SI_CAPTION_OFF 0x0076u
static int g_si_fd = -1;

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

/* The lock: civ64.lock in the per-user folder, held (flock) to the end of the process, with the holder's pid, its
 * program and the game's refusal text and caption (written once civ.exe is loaded) in civ64.owner beside it.  A
 * later start shows that refusal (or, for another copy of civ64, the folder it runs from), activates the running
 * civ64 and ends with code 0. */
static void single_instance(int exempt)
{
    char lock[MAC_PATH];
    char owner[MAC_PATH];
    if (exempt || g_where.user_root[0] == '\0') {
        return;
    }
    (void)mkdir(g_where.user_root, 0755);
    snprintf(lock, sizeof lock, "%s/civ64.lock", g_where.user_root);
    snprintf(owner, sizeof owner, "%s/civ64.owner", g_where.user_root);
    g_si_fd = open(lock, O_RDWR | O_CREAT, 0644);
    if (g_si_fd < 0) {
        return;                                /* no lock: the start goes on */
    }
    if (flock(g_si_fd, LOCK_EX | LOCK_NB) == 0) {
        FILE *f = fopen(owner, "w");
        if (f != NULL) {
            fprintf(f, "%ld\n%s\n\n\n", (long)getpid(), NSBundle.mainBundle.bundlePath.fileSystemRepresentation);
            fclose(f);
        }
        return;
    }
    {
        char line[4][MAC_PATH];
        FILE *f = fopen(owner, "r");
        long pid = 0;
        int i;
        memset(line, 0, sizeof line);
        for (i = 0; f != NULL && i < 4 && fgets(line[i], MAC_PATH, f) != NULL; i++) {
            line[i][strcspn(line[i], "\n")] = '\0';
        }
        if (f != NULL) {
            fclose(f);
        }
        pid = strtol(line[0], NULL, 10);
        if (line[1][0] != '\0' && strcmp(line[1], NSBundle.mainBundle.bundlePath.fileSystemRepresentation) != 0) {
            char text[MAC_PATH + 256];
            snprintf(text, sizeof text,
                     "civ64 is already running from another folder:\n\n%s\n\nClose that civ64 before starting this "
                     "copy. After OK, the running civ64 comes to the front.",
                     line[1]);
            (void)hm_message_box(text, HOST_CAPTION, HM_MB_OK | HM_MB_ICONASTERISK);
        } else if (line[2][0] != '\0') {
            NSString *t = [[NSString alloc] initWithBytes:line[2] length:strlen(line[2])
                                                 encoding:NSWindowsCP1252StringEncoding];
            NSString *c = [[NSString alloc] initWithBytes:line[3] length:strlen(line[3])
                                                 encoding:NSWindowsCP1252StringEncoding];
            (void)hm_message_box(t.UTF8String, c.UTF8String, HM_MB_OK | HM_MB_ICONHAND);
        }
        if (pid > 0) {
            NSRunningApplication *app = [NSRunningApplication runningApplicationWithProcessIdentifier:(pid_t)pid];
            [app activateWithOptions:NSApplicationActivateAllWindows];
        }
        exit(0);
    }
}

static void si_publish_texts(void)
{
    char t[256];
    char c[64];
    char owner[MAC_PATH];
    FILE *f;
    if (g_si_fd < 0 || dgroup_string(SI_TEXT_OFF, t, sizeof t) != 0 || dgroup_string(SI_CAPTION_OFF, c, sizeof c) != 0) {
        return;
    }
    snprintf(owner, sizeof owner, "%s/civ64.owner", g_where.user_root);
    f = fopen(owner, "w");
    if (f != NULL) {
        fprintf(f, "%ld\n%s\n%s\n%s\n", (long)getpid(), NSBundle.mainBundle.bundlePath.fileSystemRepresentation, t, c);
        fclose(f);
    }
}

/* ---- UNITS-64 (docs/units-ini-record.md): units.ini beside Civ64.app, else in the per-user folder
 * (~/Library/Application Support/civ64), if there; its problems in one message.  A file without problems changes the
 * unit table without a message.  win64/civ64_main.c units_ini reads it beside civ64.exe. ---- */
static void units_ini(void)
{
    char path[MAC_PATH + 16];
    struct stat st;
    FILE *f;
    long len = 0;
    char *b = NULL;
    int k;
    for (k = 0; k < 2; k++) {
        const char *dir = k == 0 ? g_where.exe_dir : g_where.user_root;
        if (dir[0] != '\0' && (size_t)snprintf(path, sizeof path, "%s/units.ini", dir) < sizeof path &&
            stat(path, &st) == 0 && S_ISREG(st.st_mode)) {
            break;
        }
    }
    if (k == 2) {
        return;
    }
    f = fopen(path, "rb");
    if (f != NULL && fseek(f, 0, SEEK_END) == 0 && (len = ftell(f)) > 0 && len <= 65536L && fseek(f, 0, SEEK_SET) == 0 &&
        (b = (char *)malloc((size_t)len)) != NULL && fread(b, 1u, (size_t)len, f) != (size_t)len) {
        free(b);
        b = NULL;
    }
    if (f != NULL) {
        fclose(f);
    }
    if (b == NULL) {
        host_message(HOST_CAPTION, "units.ini could not be read (empty, larger than 64 KB or unreadable); "
                                   "the game uses its original unit rules.");
        return;
    }
    {
        static char warn[2048];
        char name[64], text[2400];
        int changed = civ64_units_parse(b, (size_t)len, warn, sizeof warn, name, sizeof name);
        free(b);
        if (warn[0] != 0) {
            (void)snprintf(text, sizeof text, "units.ini%s%s%s: %d unit%s changed for new games.\n\nProblems found:\n%s",
                           name[0] ? " (" : "", name, name[0] ? ")" : "", changed, changed == 1 ? "" : "s", warn);
            host_message(HOST_CAPTION, text);
        }
    }
}

/* ---- FORUM-63 (state63; mac_state.h): what the Save States need of this file ---- */
static char g_state_saves[MAC_PATH];          /* the save folder (the data directory) */
static int g_state_target = -1;               /* a restore's graphics style, shown when the game is there (-1: none) */
static int g_si_exempt;                       /* --multi-instance: no lock */

/* the command line's values the player has changed in this run (save_settings writes their keys then) */
static unsigned state_drop(void)
{
    unsigned d = 0u;
    if (mac_custom_touched()) {
        d |= MAC_STATE_DROP_GRAPHICS;
    }
#if CIV_OBSERVER
    if (g_chosen >= 0 || g_dos_chosen >= 0) {
        d |= MAC_STATE_DROP_GRAPHICS;
    }
    if (g_zoom_chosen != -99) {
        d |= MAC_STATE_DROP_ZOOM;
    }
    if (g_windowless_chosen >= 0) {
        d |= MAC_STATE_DROP_WINDOWLESS;
    }
#endif
    if (g_crt_chosen >= 0) {
        d |= MAC_STATE_DROP_CRT;
    }
    if (g_aspect_chosen >= 0 || g_aspect_play_chosen >= 0) {
        d |= MAC_STATE_DROP_ASPECT;
    }
    return d;
}

/* extension SI's lock handed to a restore's new process (0), or taken again when that process did not come (1) */
static void state_instance(int hold)
{
    if (g_si_exempt) {
        return;
    }
    if (!hold) {
        if (g_si_fd >= 0) {
            (void)close(g_si_fd);              /* its only descriptor: the lock is free */
            g_si_fd = -1;
        }
    } else if (g_si_fd < 0) {
        char lock[MAC_PATH];
        snprintf(lock, sizeof lock, "%s/civ64.lock", g_where.user_root);
        g_si_fd = open(lock, O_RDWR | O_CREAT, 0644);
        if (g_si_fd >= 0 && flock(g_si_fd, LOCK_EX | LOCK_NB) != 0) {
            (void)close(g_si_fd);
            g_si_fd = -1;
        }
        if (g_si_fd >= 0) {
            si_publish_texts();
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
        hm_update_menu();
    }
    g_state_target = -1;
}

/* ---- the start ---------------------------------------------------------------------------------------------- */
int main(int argc, char **argv)
{
    static NeFile ne;
    static MacOptions opt;
    char full[MAC_PATH];
    char err[2048];
    int r;
    uint8_t *data = NULL;
    uint32_t size = 0u;
    hm_init_app();
    r = parse_args(argc, argv, &opt, err, sizeof err);
    memset(&g_where, 0, sizeof g_where);
    if (mac_user_root(g_where.user_root, sizeof g_where.user_root) != 0) {
        g_where.user_root[0] = '\0';
    }
    single_instance(r == 0 && opt.multi_instance);
    g_si_exempt = r == 0 && opt.multi_instance;   /* FORUM-63 (state63) */
    if (r != 0) {
        fail(err);
    }
    g_where.music_arg = opt.music;
    if (mac_exe_dir(g_where.exe_dir) != 0) {
        fail("The program's folder cannot be found.");
    }
    mac_cfg_load(&g_cfg, g_where.user_root);
    if (mac_locate(opt.data, opt.dos_data, &g_where, &g_cfg, &g_found, err, sizeof err) != 0) {
        fail(err);
    }
    err[0] = '\0';
    if (open_data(g_found.win_dir, full, &data, &size, err, sizeof err) != 0) {
        fail(err);
    }
    snprintf(g_state_saves, sizeof g_state_saves, "%s", full);   /* FORUM-63 (state63): the saves' folder */
    if (opt.dump[0] != '\0' && hm_set_dump_dir(opt.dump) != 0) {
        snprintf(err, sizeof err, "The --dump-frames directory %s does not exist.", opt.dump);
        fail(err);
    }
    if (opt.dump_presented[0] != '\0' && hm_set_presented_dir(opt.dump_presented) != 0) {
        snprintf(err, sizeof err, "The --dump-presented directory %s does not exist.", opt.dump_presented);
        fail(err);
    }
    if (g_found.dos_src != MAC_SRC_NONE) {
        err[0] = '\0';
        if (g_found.dos_zip == NULL && mac_dos_dir_ok(g_found.dos_from, full, err, sizeof err) != 0) {
            fail(err);
        }
        (void)hm_set_dos_source(g_found.dos_from, g_found.dos_zip, g_found.dos_zip_size);
    }
    /* MOD-04, CUSTOM-03: the list of graphics mods and the Custom style's mod, before the store and the emulation read a
     * file (macos/mac_custom.h) */
    mac_custom_init(&g_where, &g_cfg, save_settings);
    mac_custom_mods_start(opt.graphics);
    (void)pdos_assets_open();
    amiga_start(&opt);
    atari_start(&opt);
    pc98_start();
    {
        /* OPT-AUDIO-*-04/05: the audio sources' streams.  MT32-05: GameData/MT32-ROMs.zip; OPT-AUDIO-PC98-04: the
         * PC-98 source's YSOUND.CVL; OPT-AUDIO-SNES-04 and OPT-GFX-SNES-02: the cartridge image (snes_data copied in,
         * else GameData/Civ-SNES.zip), which the SNES graphics and the SNES audio each copy (psnes_gfx_open,
         * psnes_audio_open), so every buffer is freed after audio_start */
        uint32_t mt32_n = 0u, snes_n = 0u;
        size_t cvl_n = 0u;
        uint8_t *mt32 = mt32_zip(&mt32_n);
        uint8_t *cvl = pc98_driver(&cvl_n);
        uint8_t *rom = mac_snes_start(&g_where, &g_cfg, &snes_n, NULL);
        if (rom != NULL) {
            (void)psnes_gfx_open(rom, snes_n);
        }
        audio_start(mt32, mt32_n, cvl, cvl_n, rom, snes_n);
        free(mt32);
        free(cvl);
        free(rom);
    }
    if (opt.graphics == PRESENT_PROFILE_SNES) {
#if CIV_OBSERVER
        if (!psnes_profile.available(NULL)) fail(psnes_message());
#else
        fail("The SNES graphics are not in this build.");
#endif
    }
    if (opt.graphics == PRESENT_PROFILE_ATARI_ST) {
#if CIV_OBSERVER
        if (!patari_profile.available(NULL)) fail(patari_message());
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
        fail("The map zoom is not in this build.");
    }
    if (opt.windowless == 1) {
        fail("The windowless play mode is not in this build.");
    }
#endif
    {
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
        present_set_options(policy, filter, start_aspect(&opt));
    }
    menu_image();
    {
        const char *frame = mac_cfg_get(&g_cfg, "window_mac");
        const char *mx = mac_cfg_get(&g_cfg, "maximized");
        const char *fs = mac_cfg_get(&g_cfg, "fullscreen");
        if (frame != NULL && opt.window_w <= 0 && opt.scale <= 0) {
            hm_set_placement(frame, mx != NULL && strcmp(mx, "1") == 0);
        }
        /* FORUM-63 (state63): a restore's window is made hidden and shown when the game is there */
        r = hm_create_window_ex(opt.scale, opt.window_w, opt.window_h,
                                opt.fullscreen || (fs != NULL && strcmp(fs, "1") == 0), opt.state_load == 0);
    }
    {
        /* FORUM-63 (state63): the Save States' slots (<the data directory>/States), the menu's items, the shortcuts */
        MacStateEnv env;
        env.save_dir = g_state_saves;
        env.argc = argc;
        env.argv = argv;
        env.save_settings = save_settings;
        env.drop = state_drop;
        env.instance = state_instance;
        mac_state_start(&env);
        mac_state_mark("window made");
    }
    hm_set_settings_hook(save_settings);
    hm_set_profile_hook(profile_chosen);
    hm_set_zoom_hook(zoom_chosen);
    hm_set_wheel_hook(wheel_chosen);
    hm_set_aspect_hook(aspect_chosen);
    hm_set_aspect_play_hook(aspect_play_chosen);
    hm_set_crt_hook(crt_chosen);
    hm_set_one_to_one_hook(one_chosen);         /* 1:1 */
    {
        /* 1:1: the remembered key one_to_one ("1" on), else off */
        const char *one = mac_cfg_get(&g_cfg, "one_to_one");
        hm_set_one_to_one(one != NULL && strcmp(one, "1") == 0);
    }
    hm_set_dos_driver_hook(dos_driver_chosen);  /* OPT-GFX-EGA-07 */
    hm_set_popup_scale_hook(popup_chosen);      /* MODERN-47 */
    hm_set_popup_scale(remembered_scale("popup_scale"));
    hm_set_tool_scale_hook(tool_chosen);        /* MODERN-56 */
    hm_set_tool_scale(remembered_scale("tool_scale"));
    {
        /* extension AMS: the sounds found at the start (g_found keeps their bytes for the run).  OPT-AUDIO-CORE-02: the
         * player's audio source (audio_source; absent, the old alt_sounds: "0" Windows, else Custom), in effect when
         * ready, else Windows; an unknown audio_source stays in the file and Windows plays.  A Custom pack chosen at
         * this start is Custom. */
        int intent = g_found.ams_src == MAC_SRC_CHOSEN
                         ? PAUDIO_CUSTOM
                         : audio_intent(mac_cfg_get(&g_cfg, "audio_source"), mac_cfg_get(&g_cfg, "alt_sounds"));
        int i;
        for (i = 0; i < MAC_AMS_SOUNDS; i++) {
            hm_set_alt_sound(i, g_found.ams_wav[i], g_found.ams_size[i]);
        }
        (void)hm_set_audio_source(intent >= 0 ? intent : PAUDIO_WINDOWS);
        hm_set_audio_hook(audio_chosen);
    }
    {
        const char *crt = mac_cfg_get(&g_cfg, "crt_scanlines");
        hm_set_crt(opt.crt >= 0 ? opt.crt : (crt != NULL && strcmp(crt, "1") == 0));
    }
    hm_set_windowless_hook(windowless_chosen);
    hm_set_subtype_hook(subtype_chosen);        /* OPT-DISPLAY-MODEL-03 */
    hm_set_native_menu_hook(native_menu_chosen); /* OPT-DISPLAY-NATIVE-MENU */
#if CIV_OBSERVER
    if (mac_cfg_flag(&g_cfg, "wheel_zoom") == 0) {
        hm_set_wheel_zoom(0);
    }
#endif
    {
        /* OPT-DISPLAY-MODEL-03: play_style, else the old key windowless; window_presentation; native_game_menu.  A
         * value not understood reads as absent and stays in the file.  --windowless sets this run's play style only */
        wchar_t a[32], b[32], c[32], d[32];
        PDisplayAxes axes;
        int unknown = pdisplay_intent(wide_value(mac_cfg_get(&g_cfg, "play_style"), a),
                                      wide_value(mac_cfg_get(&g_cfg, "windowless"), b),
                                      wide_value(mac_cfg_get(&g_cfg, "window_presentation"), c),
                                      wide_value(mac_cfg_get(&g_cfg, "native_game_menu"), d), &axes);
        if (opt.windowless >= 0) {
            axes.style = opt.windowless ? PDISPLAY_WINDOWLESS : PDISPLAY_WINDOWED;
            unknown &= ~PDISPLAY_BAD_STYLE;
        }
        hm_set_display(&axes, unknown);
    }
    hm_set_locate_hook(locate_dos);
    hm_set_edition_locate_hook(locate_edition); /* GAMEDATA-61: the Graphics submenu's Choose Files items */
    hm_set_amiga_locate_hook(locate_amiga);
    hm_set_atari_locate_hook(locate_atari);
    hm_set_dos_present_hook(dos_present);
    mac_custom_install();                      /* CUSTOM-03, MODERN-57: the Custom hooks and the Graphics Mods items */
    if (r == -1) {
        fail("The drawing surface of the window cannot be created.");
    } else if (r != 0) {
        fail("The window cannot be created.");
    }
    vm_init();
    if (ne_parse(&ne, data, size) != 0 || ne_load(&ne) != 0) {
        fail("civ.exe could not be loaded.");
    }
    si_publish_texts();
    dos_init();
    w16_clock_reset(w16_boot_ms_from_units(
        (uint16_t)((clock_gettime_nsec_np(CLOCK_MONOTONIC_RAW) ^ (uint64_t)time(NULL) ^ (uint64_t)getpid()) % 32768u)));
    w16_queue_reset();
    w16_queue_set_hooks(NULL, NULL, NULL);
    w16_queue_set_mouse_hooks(NULL, NULL);
    w16_desktop_rgb = 0x000000u;
    w16_reset();
    w16_fit_layout = 1;
    layout_screen(&w16_layout_screen_w, &w16_layout_screen_h);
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
        int d = start_dos_driver(&opt);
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
    if (obs_init() != 0) {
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
    pdos_seq_set_autocontinue(1);              /* extension D4b4: the Birth auto-continue (civ64_present_defaults) */
    (void)present_birth_sync(1, NULL);         /* extension BS3 */
    mac_custom_modern_start();                 /* MODERN-03c: the Modern pack, before the core draws */
    {
        int start = mac_custom_start_profile(start_graphics(&opt));   /* CUSTOM-03: a Custom start's profile */
        if (opt.state_load != 0 && start != PRESENT_PROFILE_WINDOWS && start != PRESENT_PROFILE_MODERN) {
            /* FORUM-63 (state63): a restore runs the intro, the title and the load under the Windows graphics, unseen
             * (their keys are the core's own); the run's style is switched in when the game is there (state_show) */
            g_state_target = start;
            start = PRESENT_PROFILE_WINDOWS;
        }
        (void)hm_start_profile(start);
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
            hm_update_menu();
        }
    }
#else
    (void)start_graphics;
    (void)start_dos_driver;
    (void)state_show;
#endif
    if (opt.state_load != 0) {
        mac_state_restore(opt.state_load, opt.state_from, state_show);   /* FORUM-63 (state63) */
    }
    mac_state_mark("run");
    units_ini();                               /* UNITS-64: the optional unit rules, before the game's WinMain */
    civ64_run_game();
    host_exit(0);
    return 0;
}
