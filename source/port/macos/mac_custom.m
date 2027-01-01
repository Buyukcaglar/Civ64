/*
 * mac_custom.m - civ64's Custom graphics style on the Mac (mac_custom.h): the port of win64/civ64_main.c's CUSTOM-03,
 * MODERN-48/57/59 code (graphics_mod_start, modern_start, custom_add, custom_use, modern_migrate, entry_relink, the mod
 * kit and the hooks), with UTF-8 paths, NSOpenPanel and NSAlert (hm_message_box), and the app menu's items:
 *   civ64 > Graphics > Graphics Mods > the list's entries (a check: used and Custom chosen; a dash: selected, Custom
 *     not chosen), Add Mod…, Remove "<name>"…, Create Mod Kit…;
 *   civ64 > Add Screen to Mod Kit (the Windows window menu's "Add screen to mod kit").
 * The Mac differences: no built-in Modern entry (civ64.exe's --modern-pack / --graphics modern runs of the probes; hb()
 * is 0), no --graphics-mod or --mod-kit options; GameData and a relative entry are in the per-user folder
 * (mac_mods.h); the Modern pack's own glyph fonts (font_file) have no rasteriser yet (pmod falls back to the pack's
 * atlas or the original glyph) and its cursors go through host_set_cursor_pixels (pmod.h's default).
 */
#import <AppKit/AppKit.h>

#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysctl.h>

#include "../platform/w16/host.h"
#include "../platform/w16/vm.h"            /* CIV_OBSERVER */
#include "../present/gmod.h"
#include "../present/gmodlist.h"
#include "../present/pkit.h"
#include "../present/pmod.h"
#include "../present/profile.h"
#include "mac_custom.h"
#include "mac_mods.h"

#define MC_CUSTOM_STEP 6                       /* the cycle's Custom step, after the styles 0..5 (hook_cycle) */

static const MacWhere *g_w;
static MacCfg *g_c;
static void (*g_save_hook)(void);
static char g_mod_where[MAC_PATH];             /* where the run's mod came from, empty: none */
static GmodList g_mods;                        /* CUSTOM-01: the list as saved */
static int g_custom_on;                        /* Custom is the chosen style (shown, or the next start's) */
static int g_custom_was;                       /* Custom was chosen at some time in this run */
static int g_custom_switching;                 /* a switch Custom makes itself: profile_chosen keeps g_custom_on */
static int g_mod_custom;                       /* the run's mod came from a Custom start */
static int g_mod_parts;                        /* its HM_MOD_CIVWIN / HM_MOD_CIVDOS parts */
static int g_start_pack;                       /* the Custom start's entry is a Modern pack */
static int g_prepared;                         /* the provenance on since the start (present_modern_prepare) */
static int g_pack;                             /* the pack loaded: 0 none, 2 a Custom entry's */
static char g_pack_custom[MAC_PATH];           /* the Custom pack loaded (its root), when g_pack is 2 */
static char g_custom_bad[MAC_PATH];            /* the entry (its list path) found unusable in this run, and why */
static char g_custom_why[512];
static char g_kit_dir[MAC_PATH];               /* MODERN-57: the mod kit's folder (the cfg's mod_kit) */

static void save_settings(void)
{
    if (g_save_hook != NULL) {
        g_save_hook();
    }
}

static void say(const char *text, unsigned type)
{
    (void)hm_message_box(text, HOST_CAPTION, type);
}

static const char *root(void)
{
    return g_w != NULL ? g_w->user_root : "";
}

static int exists(const char *p)
{
    struct stat st;
    return p != NULL && p[0] != '\0' && stat(p, &st) == 0;
}

/* the staged list written and made the saved one (OPT-STATE-003's rule): 0, or -1 (the saved list kept) */
static int mods_commit(GmodList *next)
{
    if (mac_mods_save(root(), next) != 0) return -1;
    gmodlist_free(&g_mods);
    g_mods = *next;                            /* taken over */
    gmodlist_init(next);
    if (g_c != NULL) (void)mac_cfg_unset(g_c, "graphics_mod");   /* MOD-04's key: civ64.cfg drops it at its next save */
    return 0;
}

static void mods_unsaved(void)
{
    say("The list of graphics mods could not be saved.", HM_MB_OK | HM_MB_ICONHAND);
}

static int entry_kind(int i)
{
    return i >= 0 && (uint32_t)i < g_mods.count ? gmodid_kind(&g_mods.entries[i].id) : 0;
}

static int entry_bad(const GmodEntry *e)
{
    return e != NULL && g_custom_bad[0] != '\0' && strcmp(e->path, g_custom_bad) == 0;
}

static void mark_bad(const GmodEntry *e, const char *why)
{
    snprintf(g_custom_bad, sizeof g_custom_bad, "%s", e != NULL ? e->path : "");
    snprintf(g_custom_why, sizeof g_custom_why, "%s", why != NULL && why[0] ? why : "It could not be opened.");
}

/* the profile a mod of the run is shown in (Custom's) */
static int mod_base(void)
{
    return (g_mod_parts & HM_MOD_CIVWIN) || !(g_mod_parts & HM_MOD_CIVDOS) ? PRESENT_PROFILE_WINDOWS : PRESENT_PROFILE_DOS;
}

/* entry i can be shown in this run */
static int entry_live(int i)
{
    const GmodEntry *e = i >= 0 && (uint32_t)i < g_mods.count ? &g_mods.entries[i] : NULL;
    char p[MAC_PATH];
    if (e == NULL || entry_bad(e)) return 0;
    if (entry_kind(i) & HM_MOD_MODERN) return g_prepared;
    return g_mod_custom && gmod_active() != NULL && mac_mods_path(root(), e->path, p) == 0 && strcmp(p, g_mod_where) == 0;
}

static int custom_live(void)
{
    return entry_live(g_mods.selected);
}

int mac_custom_state(void)
{
    const GmodEntry *e = gmodlist_selected(&g_mods);
    int st = g_custom_on ? HM_CUSTOM_CHOSEN : 0;
    if (e != NULL) st |= entry_bad(e) ? HM_CUSTOM_REFUSED : custom_live() ? HM_CUSTOM_LIVE : HM_CUSTOM_RESTART;
    if (g_mod_custom && gmod_active() != NULL) {
        st |= (g_mod_parts & HM_MOD_CIVWIN ? HM_CUSTOM_MOD_WIN : 0) | (g_mod_parts & HM_MOD_CIVDOS ? HM_CUSTOM_MOD_DOS : 0);
    }
    return st;
}

/* a pack loaded: 0, or -1 with *why */
static int pack_load(const char *path, const char **why)
{
#if CIV_OBSERVER
    if (present_modern_set_pack(path) != 0) {
        *why = present_modern_reason();
        return -1;
    }
    return 0;
#else
    (void)path;
    *why = "The Modern graphics are not in this build.";
    return -1;
#endif
}

/* a Custom pack forgotten (the Mac has no run's own pack to put back): the Modern style off, nothing loaded */
static void civ_pack_back(void)
{
    if (g_pack != 2) return;
    g_pack = 0;
    g_pack_custom[0] = '\0';
#if CIV_OBSERVER
    present_modern_enable(0);
    (void)present_modern_set_pack(NULL);
#endif
}

/* the selected entry's pack loaded (0), or -1 (marked unusable, the pack forgotten) */
static int custom_pack_use(void)
{
    const GmodEntry *e = gmodlist_selected(&g_mods);
    char p[MAC_PATH], packroot[MAC_PATH];
    const char *why = "";
    if (e == NULL || !g_prepared) return -1;
    if (mac_mods_path(root(), e->path, p) != 0 || mac_mod_pack_root(p, packroot) != 0) {
        mark_bad(e, "Its manifest.json cannot be found.");
        civ_pack_back();
        return -1;
    }
    if (g_pack == 2 && strcmp(packroot, g_pack_custom) == 0) return 0;
    if (pack_load(packroot, &why) != 0) {
        char text[600];
        snprintf(text, sizeof text, "The Modern pack cannot be used: %s", why != NULL && why[0] ? why : "it was refused.");
        g_pack = 2;                            /* set_pack closed the pack it had: forgotten below */
        mark_bad(e, text);
        civ_pack_back();
        return -1;
    }
    g_pack = 2;
    snprintf(g_pack_custom, sizeof g_pack_custom, "%s", packroot);
    return 0;
}

/* Custom's style shown now (the selected entry live): its pack and the Modern style, or the mod's profile */
static void custom_show(void)
{
    int kind = entry_kind(g_mods.selected);
    if (!custom_live()) {
        civ_pack_back();                       /* shown after a restart */
        return;
    }
    if (kind & HM_MOD_MODERN) {
        if (custom_pack_use() != 0) return;
        g_custom_switching = 1;
        hm_player_profile(PRESENT_PROFILE_MODERN);
        g_custom_switching = 0;
        return;
    }
    civ_pack_back();
    g_custom_switching = 1;
    hm_player_profile(mod_base());
    g_custom_switching = 0;
}

/* nothing selected (MODERN-57): Custom off and the Windows style */
static int none_show(void)
{
    g_custom_on = 0;
    civ_pack_back();
    g_custom_switching = 1;
    hm_player_profile(PRESENT_PROFILE_WINDOWS);
    g_custom_switching = 0;
    save_settings();
    return 0;
}

/* entry i used (staged, then committed); shown at once while Custom is chosen.  0, or -1 (nothing changed) */
static int custom_use(int i)
{
    GmodList next;
    if (i < 0 || (uint32_t)i >= g_mods.count) return -1;
    gmodlist_init(&next);
    gmodlist_copy(&next, &g_mods);
    if (gmodlist_select(&next, i) != 0 || mods_commit(&next) != 0) {
        gmodlist_free(&next);
        mods_unsaved();
        return -1;
    }
    if (g_custom_on) {
        custom_show();
        save_settings();
    }
    return 0;
}

/* the open panel of "Add Mod…": 1 with the path, 0 cancelled */
static int pick_mod(char out[MAC_PATH])
{
    NSOpenPanel *p = [NSOpenPanel openPanel];
    p.message = @"Add a graphics mod: its ZIP file, its folder or any file in it (a Modern pack: its ZIP, its folder "
                @"or its manifest.json).";
    p.canChooseFiles = YES;
    p.canChooseDirectories = YES;
    p.allowsMultipleSelection = NO;
    p.prompt = @"Add";
    [NSApp activateIgnoringOtherApps:YES];
    if ([p runModal] != NSModalResponseOK || p.URL == nil) return 0;
    return (size_t)snprintf(out, MAC_PATH, "%s", p.URL.fileSystemRepresentation) < MAC_PATH;
}

/* "Add Mod…": a ZIP, a folder, a file of a mod's folder or a Modern pack's manifest.json; the mod checked (MOD-01),
 * its identity (CUSTOM-02), copied into GameData (MODERN-59), a new entry or the entry already holding it (D8), which
 * is selected.  choose: Custom chosen with it (the menu's Add; the Options dialog's keeps Windows' rule: only while
 * Custom is chosen).  The new entry's index, or -1 */
static int custom_add(int choose)
{
    char path[MAC_PATH], packroot[MAC_PATH];
    char error[600], text[2048];
    GmodId id;
    GmodList next;
    int r, at = -1, dup = -1, kind;
    if (!pick_mod(path)) return -1;
    gmodid_init(&id);
    error[0] = '\0';
    if (mac_mod_identity(path, &id, error, sizeof error) != 0) {
        gmodid_free(&id);
        say(error[0] ? error : "The graphics mod could not be opened.", HM_MB_OK | HM_MB_ICONEXCLAMATION);
        return -1;
    }
    kind = gmodid_kind(&id);
    if (kind & HM_MOD_MODERN) {
        if (mac_mod_pack_root(path, packroot) != 0) {
            gmodid_free(&id);
            say("The Modern pack's manifest.json cannot be found.", HM_MB_OK | HM_MB_ICONEXCLAMATION);
            return -1;
        }
        snprintf(text, sizeof text, "A Modern pack.");
    } else {
        /* a CivWin or CivDOS mod: what it holds and its notes (the run's notes put back after) */
        Gmod *candidate = (Gmod *)host_alloc(sizeof *candidate);
        char *run_notes = (char *)host_alloc(GMOD_NOTES);
        snprintf(run_notes, GMOD_NOTES, "%s", gmod_notes());
        gmod_notes_clear();
        gmod_init(candidate);
        r = mac_mod_open(path, candidate, error, sizeof error);
        text[0] = '\0';
        if (r == 0) {
            gmod_describe(candidate, text, sizeof text);
            if (gmod_notes()[0] != '\0') {
                strncat(text, " ", sizeof text - strlen(text) - 1u);
                strncat(text, gmod_notes(), sizeof text - strlen(text) - 1u);
            }
        }
        gmod_free(candidate);
        host_free(candidate);
        gmod_notes_set(run_notes);
        host_free(run_notes);
    }
    gmodlist_init(&next);
    gmodlist_copy(&next, &g_mods);
    /* D8: a mod already in the list is not added again; MODERN-59: unless that entry's archive is gone */
    dup = gmodlist_find(&next, &id);
    if (dup >= 0) {
        char there[MAC_PATH], name8[MAC_PATH];
        if (mac_mods_path(root(), next.entries[dup].path, there) == 0 && exists(there)) {
            gmodlist_entry_name(next.entries[dup].path, name8, sizeof name8);
            snprintf(error, sizeof error, "This mod is already in the list as %s.", name8);
            at = dup;
        } else {
            dup = -1;
        }
    }
    if (dup < 0) {
        /* MODERN-59: the mod copied into GameData as one archive; the list's entry is "GameData/<name>" */
        char full[MAC_PATH], rel[MAC_PATH];
        int copied = 0, stale = gmodlist_find(&next, &id);
        const char *base;
        error[0] = '\0';
        if (mac_mod_import(g_w, path, &id, full, rel, &copied, error, sizeof error) != 0) {
            gmodid_free(&id);
            gmodlist_free(&next);
            say(error[0] ? error : "The graphics mod could not be copied.", HM_MB_OK | HM_MB_ICONEXCLAMATION);
            return -1;
        }
        base = strrchr(rel, '/');
        {
            char more[MAC_PATH + 96];
            snprintf(more, sizeof more,
                     copied ? " It was copied into the GameData folder as %s." : " It is %s in the GameData folder.",
                     base != NULL ? base + 1 : rel);
            strncat(text, more, sizeof text - strlen(text) - 1u);
        }
        at = gmodlist_index_of_path(&next, rel);
        if (at < 0 && stale >= 0) {
            host_free(next.entries[stale].path);   /* the entry whose archive is gone now names the new copy */
            next.entries[stale].path = (char *)host_alloc(strlen(rel) + 1u);
            strcpy(next.entries[stale].path, rel);
            at = stale;
        }
        if (at >= 0) {
            (void)gmodlist_set_id(&next, at, &id);
        } else {
            error[0] = '\0';
            at = gmodlist_add(&next, rel, &id, error, sizeof error);
        }
    }
    gmodid_free(&id);
    if (at < 0 || gmodlist_select(&next, at) != 0 || mods_commit(&next) != 0) {
        gmodlist_free(&next);
        mods_unsaved();
        return -1;
    }
    if (dup >= 0) {
        snprintf(text, sizeof text, "%s That entry is chosen.", error);
    }
    if (choose) {
        g_custom_on = 1;
        g_custom_was = 1;
    }
    if (g_custom_on) {
        custom_show();
        save_settings();
    }
    strncat(text,
            !g_custom_on ? (custom_live() ? " Choose it under Graphics Mods to use it."
                                          : " Choose it under Graphics Mods, then restart civ64 to see it.") :
            custom_live() ? " It is shown now." : " Restart civ64 to see it.",
            sizeof text - strlen(text) - 1u);
    say(text, HM_MB_OK | HM_MB_ICONASTERISK);
    return at;
}

/* MODERN-57: the remembered Modern style becomes Custom with a Modern pack of the list: the selected entry when it is
 * one, else the list's first Modern pack, else GameData's Civ-Modern added as "GameData/<name>".  1, or 0 none */
static int modern_migrate(void)
{
    GmodList next;
    char found[MAC_PATH];
    int i, at = -1;
    if (gmodlist_selected(&g_mods) != NULL && (entry_kind(g_mods.selected) & HM_MOD_MODERN)) return 1;
    for (i = 0; i < (int)g_mods.count && at < 0; i++) {
        if (entry_kind(i) & HM_MOD_MODERN) at = i;
    }
    if (at < 0 && mac_modern_pack(root(), found)) {
        char rel[MAC_PATH], error[600];
        GmodId id;
        gmodid_init(&id);
        error[0] = '\0';
        if (mac_mod_identity(found, &id, error, sizeof error) == 0 && (gmodid_kind(&id) & HM_MOD_MODERN) &&
            mac_mods_entry(root(), found, rel) == 0) {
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

/* MODERN-59: the selected entry's mod is gone; a Modern pack: GameData's own Civ-Modern takes its place.  1 when the
 * selected entry can be opened now (or another kind of mod, left to say why itself), 0: the Windows graphics */
static int entry_relink(void)
{
    const GmodEntry *e = gmodlist_selected(&g_mods);
    char p[MAC_PATH], found[MAC_PATH];
    if (e == NULL || (mac_mods_path(root(), e->path, p) == 0 && exists(p))) return 1;
    if (!(entry_kind(g_mods.selected) & HM_MOD_MODERN)) return 1;
    if (mac_modern_pack(root(), found)) {
        char rel[MAC_PATH], error[600];
        GmodId id;
        GmodList next;
        gmodid_init(&id);
        if (mac_mod_identity(found, &id, error, sizeof error) == 0 && (gmodid_kind(&id) & HM_MOD_MODERN) &&
            mac_mods_entry(root(), found, rel) == 0) {
            gmodlist_init(&next);
            gmodlist_copy(&next, &g_mods);
            host_free(next.entries[g_mods.selected].path);
            next.entries[g_mods.selected].path = (char *)host_alloc(strlen(rel) + 1u);
            strcpy(next.entries[g_mods.selected].path, rel);
            (void)gmodlist_set_id(&next, g_mods.selected, &id);
            if (mods_commit(&next) != 0) gmodlist_free(&next);
            gmodid_free(&id);
            return 1;
        }
        gmodid_free(&id);
    }
    return 0;
}

/* ---- MODERN-57: the mod kit (present/pkit.h; docs/ext-MODKIT-record.md) ---- */
typedef struct KitSink {
    char dir[MAC_PATH];
} KitSink;

static int kit_path(const KitSink *k, const char *rel, char out[MAC_PATH])
{
    if (rel == NULL || rel[0] == '\0' || rel[0] == '/' || strstr(rel, "..") != NULL) return -1;
    return (size_t)snprintf(out, MAC_PATH, "%s/%s", k->dir, rel) < MAC_PATH ? 0 : -1;
}

static int kit_write(void *ctx, const char *rel, const uint8_t *data, size_t n)
{
    const KitSink *k = (const KitSink *)ctx;
    char p[MAC_PATH];
    char *s;
    FILE *f;
    int ok;
    if (kit_path(k, rel, p) != 0) return -1;
    for (s = p + strlen(k->dir) + 1u; (s = strchr(s, '/')) != NULL; s++) {
        *s = '\0';
        (void)mkdir(p, 0755);                  /* ref, ctx */
        *s = '/';
    }
    f = fopen(p, "wb");
    if (f == NULL) return -1;
    ok = n == 0u || fwrite(data, 1u, n, f) == n;
    ok = fclose(f) == 0 && ok;
    return ok ? 0 : -1;
}

static int kit_exists(void *ctx, const char *rel)
{
    char p[MAC_PATH];
    struct stat st;
    return kit_path((const KitSink *)ctx, rel, p) == 0 && stat(p, &st) == 0 && S_ISREG(st.st_mode);
}

/* the kit's folder remembered (the cfg's mod_kit: the provenance on from the next start) */
static void kit_remember(const char *dir)
{
    snprintf(g_kit_dir, sizeof g_kit_dir, "%s", dir);
    if (g_c != NULL && mac_cfg_set(g_c, "mod_kit", dir) == 0) (void)mac_cfg_save(g_c);
}

/* the kit written into dir: the page and the references when full, then this screen's context pictures; a message
 * says what was done.  1, or 0 (no page) */
static int kit_make(const char *dir, int full)
{
#if CIV_OBSERVER
    KitSink k;
    PkitSink o;
    PkitStats st;
    PkitShot shot;
    char text[2048];
    int shot_ok;
    memset(&st, 0, sizeof st);
    snprintf(k.dir, sizeof k.dir, "%s", dir);
    o.ctx = &k;
    o.write = kit_write;
    o.exists = kit_exists;
    if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
        say("The mod kit's folder cannot be created.", HM_MB_OK | HM_MB_ICONHAND);
        return 0;
    }
    if (full && pkit_write_page(&o, &st) != 0) {
        say("The mod kit's page cannot be written in that folder.", HM_MB_OK | HM_MB_ICONHAND);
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
    text[0] = '\0';
    if (full) {
        snprintf(text, sizeof text,
                 "The Modern mod kit is in %s.\n\nOpen index.html in a web browser: it lists the %d pictures, tiles, "
                 "fonts and colours a Modern pack can supply, with the Windows picture of each (%d cut from your game "
                 "files%s) and a check for a pack you make.\n\n%s",
                 dir, st.items, st.refs, st.ref_fail ? "; some could not be read" : "",
                 shot_ok ? "" : "Pictures of where each item is used need the Modern graphics prepared from the start: "
                                "restart civ64 (it remembers the kit), then use “Add Screen to Mod Kit”.");
    }
    if (shot_ok) {
        char more[512];
        snprintf(more, sizeof more,
                 "This screen shows %d of the items; %d new pictures of where they are used were added (%d items have "
                 "one now).  Go to other screens and choose “Add Screen to Mod Kit” in the civ64 menu to "
                 "add theirs.",
                 st.ctx_seen, st.ctx_new, st.ctx_have);
        strncat(text, more, sizeof text - strlen(text) - 1u);
    }
    if (st.write_fail) strncat(text, "\n\nSome files could not be written.", sizeof text - strlen(text) - 1u);
    say(text, HM_MB_OK | HM_MB_ICONASTERISK);
    return 1;
#else
    (void)dir;
    (void)full;
    say("The mod kit is not in this build.", HM_MB_OK | HM_MB_ICONASTERISK);
    return 0;
#endif
}

/* "Create Mod Kit…": a folder chosen (New Folder makes one), the kit written */
static int mod_kit_create(void)
{
    NSOpenPanel *p = [NSOpenPanel openPanel];
    char dir[MAC_PATH];
    p.message = @"Choose an empty folder for the Modern mod kit (New Folder makes one).";
    p.canChooseFiles = NO;
    p.canChooseDirectories = YES;
    p.canCreateDirectories = YES;
    p.allowsMultipleSelection = NO;
    p.prompt = @"Choose";
    [NSApp activateIgnoringOtherApps:YES];
    if ([p runModal] != NSModalResponseOK || p.URL == nil ||
        (size_t)snprintf(dir, sizeof dir, "%s", p.URL.fileSystemRepresentation) >= sizeof dir) {
        return 0;
    }
    return kit_make(dir, 1);
}

/* "Add Screen to Mod Kit": this screen's context pictures into the remembered kit (none yet: the kit made first) */
static int mod_kit_screen(void)
{
    if (g_kit_dir[0] == '\0') return mod_kit_create();
    return kit_make(g_kit_dir, 0);
}

/* ---- the hooks (host_macos.h HmCustomHooks) ---- */
int mac_custom_count(void)
{
    return (int)g_mods.count;
}

const char *mac_custom_name(int i)
{
    static char name[MAC_PATH];
    if (i < 0 || (uint32_t)i >= g_mods.count) return "";
    gmodlist_entry_name(g_mods.entries[i].path, name, sizeof name);
    return name;
}

int mac_custom_kind(int i)
{
    return entry_kind(i) | (entry_live(i) ? HM_MOD_NOW : 0);
}

int mac_custom_selected(void)
{
    return g_mods.selected;
}

const char *mac_custom_reason(void)
{
    return g_custom_why;
}

static int modern_state(void)
{
    return 0;                                  /* no built-in Modern entry on the Mac */
}

static int custom_action(int what, int i, int choose)
{
    switch (what) {
    case HM_CUSTOM_ADD:
        return custom_add(choose);
    case HM_CUSTOM_USE:
        return custom_use(i) == 0;
    case HM_CUSTOM_KIT:
        return mod_kit_create();
    case HM_CUSTOM_KIT_SCREEN:
        return mod_kit_screen();
    case HM_CUSTOM_REMOVE: {
        GmodList next;
        int was = i == g_mods.selected;
        if (i < 0 || (uint32_t)i >= g_mods.count) return 0;
        gmodlist_init(&next);
        gmodlist_copy(&next, &g_mods);
        if (gmodlist_remove(&next, i) != 0 || mods_commit(&next) != 0) {
            gmodlist_free(&next);
            mods_unsaved();
            return 0;
        }
        if (was && g_custom_on) {
            (void)none_show();                 /* nothing selected: Custom off, the Windows style */
        }
        return 1;
    }
    case HM_CUSTOM_CHOOSE: {
        const GmodEntry *e = gmodlist_selected(&g_mods);
        if (e == NULL || entry_bad(e)) return 0;
        g_custom_on = 1;
        g_custom_was = 1;
        custom_show();
        save_settings();
        return 1;
    }
    case HM_CUSTOM_LEAVE:
        if (!g_custom_on && g_pack != 2) return 0;
        g_custom_on = 0;
        civ_pack_back();
        save_settings();
        return 1;
    default:
        return 0;
    }
}

int mac_custom_action(int what, int i, void *owner)
{
    (void)owner;
    return custom_action(what, i, 0);
}

/* Switch Graphics with Custom (hook_cycle): the styles 0..4, then Custom (a Modern pack shown at once); a CivWin or
 * CivDOS mod of the run is Custom in its profile's step.  0: none of this applies (the profiles' own cycle, which
 * also takes the DOS drivers' steps) */
int mac_custom_cycle(void)
{
#if CIV_OBSERVER
    int live = custom_live() && (entry_kind(g_mods.selected) & HM_MOD_MODERN) != 0;
    int modrun = g_mod_custom && gmod_active() != NULL;
    int cur, step, cand = -1;
    if (!live && !modrun && g_pack != 2) return 0;
    cur = present_profile_to_come();
    if (cur == PRESENT_PROFILE_MODERN && g_pack == 2) cur = MC_CUSTOM_STEP;
    if (cur == PRESENT_PROFILE_DOS && !g_custom_on) {
        int d;
        for (d = present_dos_driver_to_come() + 1; d < 3; d++) {
            if (present_dos_driver_ready(d)) return 0;   /* MODERN-52: DOS VGA, EGA, PC-98: the profiles' cycle */
        }
    }
    for (step = 1; step <= MC_CUSTOM_STEP + 1; step++) {
        int c = (cur + step) % (MC_CUSTOM_STEP + 1);
        if (c == MC_CUSTOM_STEP ? live : c == PRESENT_PROFILE_MODERN ? 0 : present_profile(c) != NULL) {
            cand = c;
            break;
        }
    }
    if (cand < 0) return 1;
    if (cand == MC_CUSTOM_STEP) {
        g_custom_on = 1;
        g_custom_was = 1;
        custom_show();
    } else {
        civ_pack_back();
        if (cand == PRESENT_PROFILE_DOS) (void)present_request_dos_driver(0);   /* the cycle enters DOS at VGA */
        g_custom_switching = 1;
        hm_player_profile(cand);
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

static const HmCustomHooks g_hooks = {mac_custom_count, mac_custom_name, mac_custom_kind, mac_custom_selected,
                                      mac_custom_state, mac_custom_reason, modern_state, mac_custom_action,
                                      mac_custom_cycle};

/* ---- the start (graphics_mod_start, modern_start, custom_start_profile) ---- */
void mac_custom_init(const MacWhere *w, MacCfg *cfg, void (*save)(void))
{
    g_w = w;
    g_c = cfg;
    g_save_hook = save;
    gmodlist_init(&g_mods);
}

/* MODS-66 (civ64_main.c gamedata_mods_adopt; the user's direction of 2026-11-21: the tile mods in GameData are in
 * Custom's list by themselves, as GameData's Modern pack is): every GameData/Mod-*.zip of the per-user folder that is
 * a CivWin or CivDOS mod and not in the list yet is added as the relative entry "GameData/<name>", never selected
 * here.  Each name is offered once: the cfg's gamedata_mods remembers the names seen ("|a.zip|b.zip|", lower case,
 * civ64.exe's key), so a mod the player removed from the list stays removed.  A name that no longer fits the key's
 * value is left to Add Mod. */
static void gamedata_mods_adopt(void)
{
    char dir[MAC_PATH];
    char seen[MAC_CFG_VALUE];
    const char *was = mac_cfg_get(g_c, "gamedata_mods");
    GmodList next;
    DIR *d;
    struct dirent *de;
    int listed = 0, noted = 0, modern_at = -1;
    if (root()[0] == '\0' || (size_t)snprintf(dir, sizeof dir, "%s/%s", root(), MAC_GAMEDATA) >= sizeof dir) return;
    seen[0] = '\0';
    if (was != NULL && strlen(was) < sizeof seen) strcpy(seen, was);
    if (seen[0] == '\0') strcpy(seen, "|");
    d = opendir(dir);
    if (d == NULL) return;
    gmodlist_init(&next);
    gmodlist_copy(&next, &g_mods);
    while ((de = readdir(d)) != NULL) {
        char key[300], full[MAC_PATH], rel[MAC_PATH], error[600];
        size_t k = strlen(de->d_name), i;
        GmodId id;
        struct stat st;
        if (k < 8u || k > 200u || strncasecmp(de->d_name, "mod-", 4) != 0 || strcasecmp(de->d_name + k - 4, ".zip") != 0 ||
            strchr(de->d_name, '|') != NULL) {
            continue;
        }
        if ((size_t)snprintf(full, sizeof full, "%s/%s", dir, de->d_name) >= sizeof full || stat(full, &st) != 0 ||
            S_ISDIR(st.st_mode)) {
            continue;
        }
        (void)snprintf(key, sizeof key, "|%s|", de->d_name);
        for (i = 0u; key[i] != '\0'; i++) {
            if (key[i] >= 'A' && key[i] <= 'Z') key[i] = (char)(key[i] + 32);
        }
        if (strstr(seen, key) != NULL) continue;
        if (strlen(seen) + k + 2u >= sizeof seen) continue;
        if ((size_t)snprintf(rel, sizeof rel, "%s/%s", MAC_GAMEDATA, de->d_name) >= sizeof rel) continue;
        strcat(seen, key + 1);                 /* "name|" */
        noted = 1;
        if (gmodlist_index_of_path(&next, rel) >= 0) continue;
        gmodid_init(&id);
        error[0] = '\0';
        if (mac_mod_identity(full, &id, error, sizeof error) == 0 && !(gmodid_kind(&id) & GMODID_MODERN) &&
            (gmodid_kind(&id) & (GMODID_CIVWIN | GMODID_CIVDOS)) && gmodlist_find(&next, &id) < 0 &&
            gmodlist_add(&next, rel, &id, error, sizeof error) >= 0) {
            listed++;
        }
        gmodid_free(&id);
    }
    closedir(d);
    {
        /* DISPLAY-69 (P; the user's report of 2026-11-26: "Modern is not presented among the graphics mods", "I am not
         * being able to select Custom"): GameData's own Modern pack joins the list as the tile mods do, once (its name
         * in gamedata_mods), and is the selected entry when none is, so the Custom card can show it */
        char found[MAC_PATH], rel[MAC_PATH], key[300], error[600];
        const char *base;
        size_t i;
        GmodId id;
        if (mac_modern_pack(root(), found) && mac_mods_entry(root(), found, rel) == 0) {
            base = strrchr(rel, '/') != NULL ? strrchr(rel, '/') + 1 : rel;
            (void)snprintf(key, sizeof key, "|%s|", base);
            for (i = 0u; key[i] != '\0'; i++) {
                if (key[i] >= 'A' && key[i] <= 'Z') key[i] = (char)(key[i] + 32);
            }
            if (strstr(seen, key) == NULL && strlen(seen) + strlen(key) < sizeof seen) {
                strcat(seen, key + 1);
                noted = 1;
                if (gmodlist_index_of_path(&next, rel) < 0) {
                    int at;
                    gmodid_init(&id);
                    error[0] = '\0';
                    if (mac_mod_identity(found, &id, error, sizeof error) == 0 && (gmodid_kind(&id) & GMODID_MODERN) &&
                        gmodlist_find(&next, &id) < 0 && (at = gmodlist_add(&next, rel, &id, error, sizeof error)) >= 0) {
                        listed++;
                        if (g_mods.selected < 0) modern_at = at;
                    }
                    gmodid_free(&id);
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
    if (noted && mac_cfg_set(g_c, "gamedata_mods", seen) == 0) (void)mac_cfg_save(g_c);
}

/* FORUM-63 (state63): Custom chosen at some time in this run (the restore's command line drops --graphics) */
int mac_custom_touched(void)
{
    return g_custom_on || g_custom_was;
}

void mac_custom_mods_start(int graphics_arg)
{
    const GmodEntry *e;
    char was[32] = "", chosen[MAC_PATH], error[600];
    const char *v = g_c != NULL ? mac_cfg_get(g_c, "graphics") : NULL;
    Gmod *m;
    int kind, custom;
    if (g_w == NULL || g_c == NULL) return;
    if (v != NULL) snprintf(was, sizeof was, "%s", v);
    custom = graphics_arg < 0 && strcmp(was, "custom") == 0;
    g_mod_where[0] = '\0';
    gmodlist_init(&g_mods);
    if (mac_mods_start(root(), g_c, &g_mods) == 1 && graphics_arg < 0 &&
        (v == NULL || strcmp(was, "windows") == 0 || strncmp(was, "dos", 3) == 0)) {
        custom = 1;                            /* a migrated MOD-04 mod starts in the Custom style */
    }
    gamedata_mods_adopt();                     /* MODS-66 */
    if (graphics_arg < 0 && v != NULL && (strcmp(was, "modern") == 0 || (strcmp(was, "custom") == 0 && g_mods.selected < 0))) {
        /* MODERN-57: the remembered Modern style is Custom with a Modern pack of the list, else the Windows graphics */
        int mig = modern_migrate();
        (void)mac_cfg_set(g_c, "graphics", mig ? "custom" : "windows");
        (void)mac_cfg_save(g_c);
        custom = mig;
    }
    if (custom && graphics_arg < 0 && !entry_relink()) {
        custom = 0;                            /* MODERN-59: the gone pack: the Windows graphics for this run */
    }
    e = gmodlist_selected(&g_mods);
    g_custom_on = custom && e != NULL;
    g_custom_was = g_custom_on;
    if (!g_custom_on || mac_mods_path(root(), e->path, chosen) != 0) return;
    kind = entry_kind(g_mods.selected);
    if (kind == 0) {                           /* not known yet: its identity now */
        GmodId id;
        GmodList next;
        gmodid_init(&id);
        if (mac_mod_identity(chosen, &id, error, sizeof error) == 0) {
            gmodlist_init(&next);
            gmodlist_copy(&next, &g_mods);
            (void)gmodlist_set_id(&next, g_mods.selected, &id);
            if (mods_commit(&next) != 0) gmodlist_free(&next);
            e = gmodlist_selected(&g_mods);
            kind = entry_kind(g_mods.selected);
        }
        gmodid_free(&id);
    }
    if (kind & HM_MOD_MODERN) {
        g_start_pack = 1;
        return;
    }
    m = (Gmod *)host_alloc(sizeof *m);         /* gmod_activate frees it with host_free */
    gmod_init(m);
    error[0] = '\0';
    if (mac_mod_open(chosen, m, error, sizeof error) != 0) {
        host_free(m);
        mark_bad(e, error);
        return;
    }
    {
        int i;
        for (i = 0; i < m->count; i++) {
            g_mod_parts |= m->files[i].kind == GMOD_WIN ? HM_MOD_CIVWIN : HM_MOD_CIVDOS;
        }
    }
    g_mod_custom = 1;
    gmod_activate(m);
    snprintf(g_mod_where, sizeof g_mod_where, "%s", chosen);
}

void mac_custom_modern_start(void)
{
#if CIV_OBSERVER
    char found[MAC_PATH];
    const char *kit = g_c != NULL ? mac_cfg_get(g_c, "mod_kit") : NULL;
    int gamedata = mac_modern_pack(root(), found);
    uint64_t mem = 0u;
    size_t len = sizeof mem;
    uint32_t i;
    int listed = 0;
    for (i = 0u; i < g_mods.count; i++) {
        listed |= (entry_kind((int)i) & HM_MOD_MODERN) != 0;
    }
    if (kit != NULL && kit[0] != '\0') snprintf(g_kit_dir, sizeof g_kit_dir, "%s", kit);
    if (!listed && !gamedata && g_kit_dir[0] == '\0') {
        return;                                /* no Modern pack in the list or GameData, no kit: no cost */
    }
    g_prepared = present_modern_prepare() == 0;
    if (sysctlbyname("hw.memsize", &mem, &len, NULL, 0) == 0 && mem >= 4u) {
        present_modern_set_cache_budget(mem / 4u);
    }
    if (g_start_pack) (void)custom_pack_use();
#endif
}

int mac_custom_start_profile(int start)
{
    if (!g_custom_on) return start;
    if (g_pack == 2) return PRESENT_PROFILE_MODERN;
    if (g_mod_custom && gmod_active() != NULL) return mod_base();
    return PRESENT_PROFILE_WINDOWS;            /* the entry cannot be used now (reason) */
}

void mac_custom_save_settings(MacCfg *cfg)
{
    if (g_custom_on) {
        (void)mac_cfg_set(cfg, "graphics", "custom");
    } else if (g_custom_was) {
#if CIV_OBSERVER
        /* after Custom in this run: the style to come (a DOS driver's value the profiles' code wrote is kept) */
        int p = present_profile_to_come();
        const char *cur = mac_cfg_get(cfg, "graphics");
        if (!(p == PRESENT_PROFILE_DOS && cur != NULL && strncmp(cur, "dos", 3) == 0)) {
            (void)mac_cfg_set(cfg, "graphics", present_profile_name(p == PRESENT_PROFILE_MODERN ? PRESENT_PROFILE_WINDOWS : p));
        }
#else
        (void)mac_cfg_set(cfg, "graphics", "windows");
#endif
    }
}

void mac_custom_profile_chosen(int profile)
{
    if (g_custom_switching) return;
    g_custom_on = 0;                           /* another style than Custom's own switch */
    if (g_pack == 2 && profile != PRESENT_PROFILE_MODERN) civ_pack_back();   /* HM_CUSTOM_LEAVE's */
}

/* ---- the app menu's items ---- */
@interface MacCustomMenu : NSObject <NSMenuDelegate>
@end

static MacCustomMenu *g_menu;

static NSString *str(const char *s)
{
    NSString *t = s != NULL ? [NSString stringWithUTF8String:s] : nil;
    return t != nil ? t : @"";
}

@implementation MacCustomMenu
- (NSMenuItem *)add:(NSMenu *)m title:(NSString *)title action:(SEL)action tag:(NSInteger)tag
{
    NSMenuItem *it = [[NSMenuItem alloc] initWithTitle:title action:action keyEquivalent:@""];
    it.target = self;
    it.tag = tag;
    [m addItem:it];
    return it;
}
- (void)menuNeedsUpdate:(NSMenu *)menu
{
    int n = mac_custom_count(), sel = mac_custom_selected(), st = mac_custom_state(), i;
    [menu removeAllItems];
    if (n == 0) {
        NSMenuItem *none = [self add:menu title:@"No Graphics Mods" action:NULL tag:0];
        none.enabled = NO;
    }
    for (i = 0; i < n; i++) {
        int k = mac_custom_kind(i);
        NSString *what = (k & HM_MOD_MODERN) ? @"Modern pack"
                         : (k & HM_MOD_CIVWIN) && (k & HM_MOD_CIVDOS) ? @"Windows and DOS graphics"
                         : (k & HM_MOD_CIVWIN) ? @"Windows graphics"
                         : (k & HM_MOD_CIVDOS) ? @"DOS graphics" : @"not checked yet";
        NSString *note = i != sel ? @"" : (st & HM_CUSTOM_REFUSED) ? @" — cannot be used"
                         : (st & HM_CUSTOM_CHOSEN) && (st & HM_CUSTOM_RESTART) ? @" — after a restart" : @"";
        NSMenuItem *it = [self add:menu
                             title:[NSString stringWithFormat:@"%@ (%@)%@", str(mac_custom_name(i)), what, note]
                            action:@selector(use:)
                               tag:i];
        it.state = i != sel ? NSControlStateValueOff : (st & HM_CUSTOM_CHOSEN) ? NSControlStateValueOn
                                                                               : NSControlStateValueMixed;
        it.enabled = YES;
    }
    [menu addItem:[NSMenuItem separatorItem]];
    [self add:menu title:@"Add Mod…" action:@selector(addMod:) tag:0].enabled = YES;
    {
        NSMenuItem *rm = [self add:menu
                             title:sel >= 0 ? [NSString stringWithFormat:@"Remove “%@”…", str(mac_custom_name(sel))]
                                            : @"Remove…"
                            action:@selector(remove:)
                               tag:sel];
        rm.enabled = sel >= 0;
    }
    [menu addItem:[NSMenuItem separatorItem]];
    [self add:menu title:@"Create Mod Kit…" action:@selector(createKit:) tag:0].enabled = YES;
}
- (BOOL)validateMenuItem:(NSMenuItem *)item
{
    return item.enabled;
}
- (void)use:(NSMenuItem *)item
{
    int i = (int)item.tag, st;
    hm_pause_begin();
    if (custom_use(i) == 0) {
        if (!g_custom_on) (void)custom_action(HM_CUSTOM_CHOOSE, -1, 0);
        st = mac_custom_state();
        if (st & HM_CUSTOM_REFUSED) {
            char text[700];
            snprintf(text, sizeof text, "%s cannot be used: %s", mac_custom_name(i), mac_custom_reason());
            say(text, HM_MB_OK | HM_MB_ICONEXCLAMATION);
        } else if (st & HM_CUSTOM_RESTART) {
            char text[MAC_PATH + 160];
            snprintf(text, sizeof text, "%s is used from the next start: restart civ64 to see it.", mac_custom_name(i));
            say(text, HM_MB_OK | HM_MB_ICONASTERISK);
        }
    }
    hm_pause_end();
    hm_update_menu();
}
- (void)addMod:(NSMenuItem *)item
{
    (void)item;
    hm_pause_begin();
    (void)custom_action(HM_CUSTOM_ADD, -1, 1);
    hm_pause_end();
    hm_update_menu();
}
- (void)remove:(NSMenuItem *)item
{
    int i = (int)item.tag;
    char text[MAC_PATH + 200];
    snprintf(text, sizeof text,
             "Remove %s from the list of graphics mods? Its archive stays in the GameData folder.", mac_custom_name(i));
    hm_pause_begin();
    if (hm_message_box(text, HOST_CAPTION, HM_MB_OKCANCEL | HM_MB_ICONQUESTION) == HM_IDOK) {
        (void)custom_action(HM_CUSTOM_REMOVE, i, 0);
    }
    hm_pause_end();
    hm_update_menu();
}
- (void)createKit:(NSMenuItem *)item
{
    (void)item;
    hm_pause_begin();
    (void)custom_action(HM_CUSTOM_KIT, -1, 0);
    hm_pause_end();
}
- (void)addScreen:(NSMenuItem *)item
{
    (void)item;
    hm_pause_begin();
    (void)custom_action(HM_CUSTOM_KIT_SCREEN, -1, 0);
    hm_pause_end();
}
@end

/* the items appended to the app menu's Graphics submenu (found by its title) and "Add Screen to Mod Kit" after it;
 * without a Graphics submenu both go to the end of the app menu */
static void menu_install(void)
{
    NSMenu *app = NSApp.mainMenu.itemArray.count > 0 ? NSApp.mainMenu.itemArray[0].submenu : nil;
    NSMenu *graphics = nil;
    NSInteger at = -1, k;
    NSMenuItem *mods, *screen;
    NSMenu *list;
    if (app == nil) return;
    for (k = 0; k < (NSInteger)app.itemArray.count; k++) {
        NSMenuItem *it = app.itemArray[(NSUInteger)k];
        if (it.submenu != nil && [it.submenu.title isEqualToString:@"Graphics"]) {
            graphics = it.submenu;
            at = k;
            break;
        }
    }
    g_menu = [[MacCustomMenu alloc] init];
    list = [[NSMenu alloc] initWithTitle:@"Graphics Mods"];
    list.autoenablesItems = NO;
    list.delegate = g_menu;
    mods = [[NSMenuItem alloc] initWithTitle:@"Graphics Mods" action:NULL keyEquivalent:@""];
    mods.submenu = list;
    mods.enabled = YES;
    if (graphics != nil) {
        [graphics addItem:[NSMenuItem separatorItem]];
        [graphics addItem:mods];
    } else {
        [app addItem:mods];
    }
    screen = [[NSMenuItem alloc] initWithTitle:@"Add Screen to Mod Kit" action:@selector(addScreen:) keyEquivalent:@""];
    screen.target = g_menu;
    screen.enabled = YES;
    if (at >= 0) {
        [app insertItem:screen atIndex:at + 1];
    } else {
        [app addItem:screen];
    }
    [g_menu menuNeedsUpdate:list];
}

void mac_custom_install(void)
{
    hm_set_custom_hooks(&g_hooks);
    hm_set_profile_cycle_hook(mac_custom_cycle);   /* the switch chord's step offered to Custom first */
    menu_install();
}
