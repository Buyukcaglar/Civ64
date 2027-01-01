/*
 * harness.c - the headless harness (see harness.h).  Back-end code: may use the C library and
 * the MSVC directory functions.
 *
 * Snapshot file (<name>.snap, little-endian; DESIGN.md 9, decided in phase 2):
 *   "CIVSNAP1", u32 record count, then records of five u32 words
 *   (kind, selector, allocation id, tile index, byte count) followed by the bytes, padded to 4:
 *   kind 1 NE data segment image, 2 block tile (VM_SEG_BLOCK), 3 registers (11 u16: sp bp si di
 *   ds ax bx cx dx es sp_min), 4 clock and timers (clock.c), 5 queue (queue.c), 6 the checked
 *   build's out-of-range records (vm_oob_hits).
 * The index (<name>.txt) lists every record and every global (civ_gtable.c) with its SHA-256,
 * the labels of blocks that far-pointer globals point to, and the SHA-256 of the .snap file.
 *
 * Comparison mask (DESIGN.md 9; applied with `mask`): the instance header 1420:0000..000F, the
 * emulated stack and local heap 1420:B4BE..E4BD, the selector word of every far-pointer global,
 * the run-time library's selector and handle words (rtl_masked: _psp, _hInstance, _envseg,
 * g_subHeap's selector, the buffer/curp selectors of the 20 FILEs, the tzname and _atexittbl
 * selectors;
 * heap_segments: the next/prev selector words of every far-heap segment header), block
 * selectors (blocks are matched by allocation id and tile), and the registers, clock, queue
 * and checked-build records.  Still open (before the first comparison with a non-port
 * snapshot): handle-typed game globals and the pointer and handle fields inside structures and
 * arrays (inventory/pointer-handle.md).
 */
#include <direct.h>
#include <io.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../core/gen/civ_core.h"
#include "../../core/gen/civ_layout.h"
#include "../../platform/w16/clock.h"
#include "../../platform/w16/dos.h"
#include "../../platform/w16/kernel_task.h"
#include "../../platform/w16/ne.h"
#include "../../platform/w16/queue.h"
#include "../../platform/w16/sha256.h"
#include "../../platform/w16/vm.h"
#include "../../platform/w16/w16_api.h"
#include "../../platform/w16/w16_int.h"
#include "../../platform/w16/w16_obs.h"
#include "../../platform/w16/prov.h"     /* MODERN-11: the material census in prov_dump */
#include "../../present/bs/pbs_assets.h"   /* extension BS */
#include "../../present/bs/pbs_check.h"
#include "../../present/bs/pbs_view.h"     /* extension BS3 */
#include "../../present/modern/pmst.h"    /* MODERN-16: `modernstartup skip` */
#include "../../present/dos/pdos_adapt.h"
#include "../../present/dos/pdos_aplay.h"  /* extension D6e */
#include "../../present/dos/pdos_assets.h"
#include "../../present/gmod.h"
#include "../../present/dos/pdos_pend.h"
#include "../../present/dos/pdos_replay.h"  /* extension D6b */
#include "../../present/dos/pdos_reskin.h"  /* extension D6f: pdos_reskin_diag */
#include "../../present/dos/pdos_scn_custom.h"   /* extension D5eR: the Customize boxes' check */
#include "../../present/dos/pdos_scn_palace.h"   /* extension D7j */
#include "../../present/dos/pdos_scn_leader.h"   /* extension D7k */
#include "../../present/dos/pdos_scn_city.h"     /* extension D7d */
#include "../../present/dos/pdos_scn_space.h"    /* extension D7l */
#include "../../present/dos/pdos_scn_cityview.h" /* extension D7e */
#include "../../present/dos/pdos_rdlg.h"         /* extension D7f */
#include "../../present/dos/pdos_scn_pedia.h"    /* extension D7h */
#include "../../present/dos/pdos_scene.h"        /* extension D7o: scenes.log */
#include "../../present/dos/pdos_common.h"       /* extension D7o: the counters in scenes.log */
#include "../../present/dos/pdos_shadow.h"       /* extension D7o: the last unexplained event */
#include "../../present/dos/pdos_compose.h"      /* extension D7o: pdos_compose_wover */
#include "../../present/dos/pdos_scn_report.h"   /* extension D7a */
#include "../../present/dos/pdos_scn_news.h"     /* extension D7i */
#include "../../present/dos/pdos_seq.h"
#include "../../present/input.h"
#include "../../present/map/pmap.h"
#include "../../present/observe.h"
#include "../../present/pmod.h"                 /* MODERN-02b/03 */
#include "../../present/pmod_int.h"             /* MODERN-20: the pack's assets in the gap census */
#include "../../present/present.h"
#include "../../present/wl.h"                   /* extension WL: pwl_check, pwl_counts */
#include "../../res/png.h"                      /* MODERN-04: --review-sheet */
#include "../../res/amiga_resource.h"           /* MODERN-37: the hidden profiles' sources */
#include "../../res/zip.h"
#include "../../present/pamiga_profile.h"
#include "../../present/patari.h"
#include "../../present/psnes_profile.h"
#include "../../rt/rt_api.h"
#include "../../rt/rt_int.h"
#include "harness.h"
#include "host_headless.h"

/* the phase-2 stub core (stub_core.c) */
int16_t StubWinMain(uint32_t ra, uint16_t hInstance, uint16_t hPrevInstance, vptr_t lpCmdLine,
                    int16_t nCmdShow);

int hh_stub_mode;

enum { REC_SEGMENT = 1, REC_BLOCK = 2, REC_CPU = 3, REC_CLOCK = 4, REC_QUEUE = 5, REC_OOB = 6 };

typedef struct ScriptEvent {
    uint64_t at_us;
    uint16_t hwnd;
    uint16_t message;
    uint16_t wParam;
    uint32_t lParam;
    int16_t x, y;
    uint16_t xlat;                            /* keydown: 0x8000 | its character, else 0 */
} ScriptEvent;

static const HhOptions *g_opt;

/* the commands of a script (extension D3, ext-d1-draft-A.md 12.1): not input; applied in step() at
 * VM_STEP_API when due, inside the observer's guard */
enum { CMD_PROFILE = 1, CMD_POLICY = 2, CMD_HOSTSIZE = 3, CMD_ZOOM = 4, CMD_BURN = 5, CMD_WINDOWLESS = 6,
       CMD_PROVDUMP = 7, CMD_CRT = 8, CMD_ONE = 9, CMD_MODERN = 10, CMD_MODERNSTARTUP = 11,
       CMD_VIEWDUMP = 12 };                  /* FILTER-65 */
/* MODERN-02b: the names of the provdump lines (a: the index) */
#define PROV_NAMES 64
static char g_prov_names[PROV_NAMES][16];
/* FILTER-65: the script's `viewdump NAME` lines: the host view (the window's picture) as <out>/view-NAME.bmp */
#define VIEW_NAMES 256
static char g_view_names[VIEW_NAMES][16];
static int g_view_nnames;
static int g_prov_nnames;
typedef struct ScriptCmd {
    uint64_t at_us;
    int kind;
    int a, b, c;      /* profile: PRESENT_PROFILE_* or -1 (toggle); policy: policy, filter, aspect
                         (-1: kept); hostsize: w, h; zoom: -7..7 or 9 (reset) */
} ScriptCmd;
static ScriptCmd *g_cmds;
static uint32_t g_ncmds;
static uint32_t g_next_cmd;
static jmp_buf g_jmp;
static FILE *g_log;
static uint32_t g_nsnap;
static uint32_t g_cp_hits[HH_MAX_CHECKPOINTS];
static uint32_t g_probe_hits[HH_MAX_PROBES];
static uint64_t g_max_steps;
static uint64_t g_max_us;
static ScriptEvent *g_events;
static uint32_t g_nevents;
static uint32_t g_next_event;
static uint32_t g_dropped;
static int g_stopping;
#if CIV_OBSERVER
/* extension D7o: scenes.log's w_over_n origin (the scenes.log block below) */
static uint32_t g_in_script;                    /* the script's w16-level input events posted */
static uint32_t g_in_host;                      /* the host-form lines applied */
static uint32_t g_in_script0;                   /* g_in_script at the last clean show */
static uint32_t g_in_host0;                     /* g_in_host at the last w_over_n line */
static uint64_t g_in_clean_us;                  /* the last clean show's time */
#endif

/* ---- the event trace (P4-8; DESIGN.md 9 "Event trace") ---------------------------------------
 * <outdir>/events.log, one line per item:
 *   event ID virtual_us US frame_next F KIND A B TEXT
 *       KIND as in w16_int.h W16_TRACE ("dialog", "menu", "accel", "popup", "lbitem" (a list-box
 *       item inserted: A its index, TEXT its bytes in hex), "palette", "realize"; a
 *       palette event equal to the one logged just before it is only counted), "sound"
 *       (host_headless.h),
 *       "windows" (the set of visible top-level windows changed at a present: A = their number,
 *       TEXT = "HWND "text"" for each, by handle) and "mark" (the first hit of a --mark site:
 *       A = the site, TEXT = its name); F is the first present that can show the event (for
 *       "windows" the present that showed the change); TEXT "-" when none.
 *   stable ID frame N virtual_us US held_us H sha256 SHA
 *       the event's first stable frame: the first present N >= F that was not replaced for the
 *       stable time (--stable-ms, default 200 ms of virtual time, so that each phase of the
 *       active unit's 220 ms blink counts; held_us is how long it stayed, to the end of the run
 *       for the last present); with --dump-frames it is also written as stable-NNNNN.bmp beside
 *       the frame dumps.
 *   unresolved ID      (no stable present followed the event before the run ended)
 *   mark NAME SSSS:OOOO hits N      (at the end, every --mark)
 * The trace observes only: no emulated memory, clock or queue state is changed by it. */
#define EV_MAX_PENDING 4096u
#define EV_MAX_TOP 64u
static FILE *g_evlog;
static uint32_t g_evid;
static uint32_t g_pend_id[EV_MAX_PENDING];
static uint32_t g_pend_first[EV_MAX_PENDING];
static uint32_t g_npend;
static uint32_t g_pend_lost;
static uint64_t g_stable_us;
static uint32_t g_prev_index;                 /* the last present (0: none yet) */
static uint64_t g_prev_us;
static char g_prev_sha[65];
static uint8_t *g_hold;                       /* its screen and palette, when dumping frames */
static int g_hold_w, g_hold_h;                /* the held screen's size */
static uint32_t g_hold_index;
static char g_winsig[2048];
static uint32_t g_mark_hits[HH_MAX_MARKS];
static uint8_t g_mark_filter[8192];           /* 65,536-bit filter of the marked sites */
static const char *g_last_kind;               /* the last event logged */
static uint32_t g_last_a;
static uint32_t g_last_b;
static uint32_t g_repeats;                    /* palette events counted, not logged */

static uint32_t mark_hash(uint32_t site)
{
    return (uint32_t)((site * 2654435761u) >> 16);
}

static void ev_add(const char *kind, uint32_t a, uint32_t b, const char *text, uint32_t first)
{
    char t[sizeof g_winsig];
    size_t k;
    if (g_evlog == NULL || g_stopping) {
        return;
    }
    snprintf(t, sizeof t, "%s", (text != NULL && text[0] != '\0') ? text : "-");
    for (k = 0u; t[k] != '\0'; k++) {
        if ((unsigned char)t[k] < 0x20u) {
            t[k] = ' ';
        }
    }
    g_last_kind = kind;
    g_last_a = a;
    g_last_b = b;
    g_evid++;
    fprintf(g_evlog, "event %u virtual_us %llu frame_next %u %s %X %X %s\n", (unsigned)g_evid,
            (unsigned long long)w16_clock_us(), (unsigned)first, kind, (unsigned)a, (unsigned)b, t);
    if (g_npend < EV_MAX_PENDING) {
        g_pend_id[g_npend] = g_evid;
        g_pend_first[g_npend] = first;
        g_npend++;
    } else {
        g_pend_lost++;
    }
}

/* W16_TRACE and hh_trace_fn: the next present is the first that can show the event.  A
 * "palette" or "realize" event equal to the event logged just before it is counted, not logged
 * (the steps of one fade or cycle; the count is in the end line). */
static void trace(const char *kind, uint32_t a, uint32_t b, const char *text)
{
    if ((strcmp(kind, "palette") == 0 || strcmp(kind, "realize") == 0) && g_last_kind != NULL &&
        strcmp(kind, g_last_kind) == 0 && a == g_last_a && b == g_last_b) {
        g_repeats++;
        return;
    }
    ev_add(kind, a, b, text, hh_frame_count + 1u);
}

/* present `index` (shown at `at_us`, held `held_us`) is stable: it resolves the pending events
 * that it can show */
static void ev_resolve(uint32_t index, uint64_t at_us, uint64_t held_us, const char *sha)
{
    uint32_t k;
    uint32_t n = 0u;
    int dump = 0;
    for (k = 0u; k < g_npend; k++) {
        if (g_pend_first[k] <= index) {
            fprintf(g_evlog, "stable %u frame %u virtual_us %llu held_us %llu sha256 %s\n",
                    (unsigned)g_pend_id[k], (unsigned)index, (unsigned long long)at_us,
                    (unsigned long long)held_us, sha);
            dump = 1;
        } else {
            g_pend_id[n] = g_pend_id[k];
            g_pend_first[n] = g_pend_first[k];
            n++;
        }
    }
    g_npend = n;
    if (dump && g_hold != NULL && g_hold_index == index && hh_dump_dir != NULL) {
        char fp[700];
        snprintf(fp, sizeof fp, "%s\\stable-%05u.bmp", hh_dump_dir, (unsigned)index);
        (void)hh_write_bmp(fp, g_hold, g_hold_w, g_hold_h,
                           g_hold + (size_t)W16_SCREEN_MAX_W * W16_SCREEN_MAX_H);
    }
}

static int cmp_u16(const void *a, const void *b)
{
    return (int)*(const uint16_t *)a - (int)*(const uint16_t *)b;
}

/* the visible top-level windows, by handle, with their texts */
static uint32_t window_set(char *out, size_t size)
{
    uint16_t hw[EV_MAX_TOP];
    uint32_t n = 0u;
    uint32_t k;
    size_t at = 0u;
    uint16_t h;
    out[0] = '\0';
    for (h = w16_wnd_first_child(w16_GetDesktopWindow()); h != 0u && n < EV_MAX_TOP;
         h = w16_wnd_next(h)) {
        if (w16_wnd_visible(h)) {
            hw[n++] = h;
        }
    }
    qsort(hw, n, sizeof hw[0], cmp_u16);
    for (k = 0u; k < n && at + 1u < size; k++) {
        int w = snprintf(out + at, size - at, "%s%04X \"%.40s\"", k ? " " : "", (unsigned)hw[k],
                         w16_wnd_text(hw[k]));
        if (w < 0) {
            break;
        }
        at += (size_t)w;
    }
    return n;
}

static void ev_frame(uint32_t index, const char *sha)
{
    uint64_t now = w16_clock_us();
    char sig[sizeof g_winsig];
    uint32_t n;
    if (g_evlog == NULL) {
        return;
    }
    if (g_prev_index != 0u && now - g_prev_us >= g_stable_us) {
        ev_resolve(g_prev_index, g_prev_us, now - g_prev_us, g_prev_sha);
    }
    n = window_set(sig, sizeof sig);
    if (strcmp(sig, g_winsig) != 0) {
        memcpy(g_winsig, sig, sizeof g_winsig);
        ev_add("windows", n, 0u, sig, index);
    }
    g_prev_index = index;
    g_prev_us = now;
    memcpy(g_prev_sha, sha, 65u);
    if (g_hold != NULL) {
        g_hold_w = W16_SCREEN_W;
        g_hold_h = W16_SCREEN_H;
        memcpy(g_hold, w16_screen(), (size_t)g_hold_w * (size_t)g_hold_h);
        memcpy(g_hold + (size_t)W16_SCREEN_MAX_W * W16_SCREEN_MAX_H, w16_system_rgb(), 768u);
        g_hold_index = index;
    }
}

static void ev_begin(const HhOptions *o)
{
    char path[1100];
    int i;
    g_evid = 0u;
    g_last_kind = NULL;
    g_repeats = 0u;
    g_npend = 0u;
    g_pend_lost = 0u;
    g_prev_index = 0u;
    g_prev_us = 0u;
    g_hold_index = 0u;
    g_winsig[0] = '\0';
    g_stable_us = (uint64_t)(o->stable_ms != 0u ? o->stable_ms : 200u) * 1000u;
    memset(g_mark_hits, 0, sizeof g_mark_hits);
    memset(g_mark_filter, 0, sizeof g_mark_filter);
    for (i = 0; i < o->nmarks; i++) {
        uint32_t h = mark_hash(o->marks[i].site);
        g_mark_filter[h >> 3] = (uint8_t)(g_mark_filter[h >> 3] | (1u << (h & 7u)));
    }
    g_hold = (hh_dump_dir != NULL)
                 ? (uint8_t *)malloc((size_t)W16_SCREEN_MAX_W * W16_SCREEN_MAX_H + 768u) : NULL;
    snprintf(path, sizeof path, "%s\\events.log", o->outdir);
    g_evlog = fopen(path, "w");
    if (g_evlog != NULL) {
        fprintf(g_evlog, "stable_ms %u marks %d\n", (unsigned)(g_stable_us / 1000u), o->nmarks);
    }
    w16_trace_fn = trace;
    hh_trace_fn = trace;
}

static void ev_end(const HhOptions *o)
{
    uint64_t now = w16_clock_us();
    uint32_t k;
    int i;
    w16_trace_fn = NULL;
    hh_trace_fn = NULL;
    if (g_evlog != NULL) {
        if (g_prev_index != 0u && now - g_prev_us >= g_stable_us) {
            ev_resolve(g_prev_index, g_prev_us, now - g_prev_us, g_prev_sha);
        }
        for (k = 0u; k < g_npend; k++) {
            fprintf(g_evlog, "unresolved %u\n", (unsigned)g_pend_id[k]);
        }
        for (i = 0; i < o->nmarks; i++) {
            fprintf(g_evlog, "mark %s %04X:%04X hits %u\n", o->marks[i].name,
                    (unsigned)(o->marks[i].site >> 16), (unsigned)(o->marks[i].site & 0xFFFFu),
                    (unsigned)g_mark_hits[i]);
        }
        fprintf(g_evlog, "end events %u lost %u repeats %u virtual_us %llu\n", (unsigned)g_evid,
                (unsigned)g_pend_lost, (unsigned)g_repeats, (unsigned long long)now);
        fclose(g_evlog);
        g_evlog = NULL;
    }
    free(g_hold);
    g_hold = NULL;
}

/* <outdir>/fonts.txt (P4-9, prompt 5.5's font index test), written at the end of a game-core
 * run: one line per g_civFonts entry (1420:5484, 30 words), `font I HANDLE` and, for a live font,
 * `res ID height H face NAME` (its face's FONT resource id, cell height tmHeight and face name),
 * or `gone` for a handle that is no longer a font.  Observation only. */
static void write_fonts(const HhOptions *o)
{
    char path[1100];
    FILE *f;
    int i;
    snprintf(path, sizeof path, "%s\\fonts.txt", o->outdir);
    f = fopen(path, "w");
    if (f == NULL) {
        return;
    }
    for (i = 0; i < (int)(SZ_g_civFonts / 2u); i++) {
        uint16_t h = mem_rd16(fp_add(VA_g_civFonts, (uint32_t)i * 2u));
        if (h == 0u) {
            fprintf(f, "font %d 0000\n", i);
        } else if (w16_obj_kind(h, GO_FONT) == NULL) {
            fprintf(f, "font %d %04X gone\n", i, (unsigned)h);
        } else {
            int face = w16_font_face_of(h);
            uint8_t lf[50];
            w16_font_logfont(face, lf);
            fprintf(f, "font %d %04X res %u height %d face %s\n", i, (unsigned)h,
                    (unsigned)w16_font_res_id(face), (int)w16_font_height(face),
                    (const char *)(lf + 18));
        }
    }
    fclose(f);
}

static void hex32(const uint8_t d[32], char out[65])
{
    static const char hx[] = "0123456789abcdef";
    int i;
    for (i = 0; i < 32; i++) {
        out[2 * i] = hx[d[i] >> 4];
        out[2 * i + 1] = hx[d[i] & 15u];
    }
    out[64] = '\0';
}

/* ---- files ------------------------------------------------------------------------------------ */
static int refused_dir(const char *path)
{
    size_t n = strlen(path);
    const char *tail = "\\original\\CIVWIN";
    size_t t = strlen(tail);
    char buf[1024];
    size_t i;
    if (n >= sizeof buf) {
        return 1;
    }
    for (i = 0; i <= n; i++) {
        buf[i] = (path[i] == '/') ? '\\' : path[i];
    }
    while (n > 0 && buf[n - 1] == '\\') {
        buf[--n] = '\0';
    }
    return n >= t && _stricmp(buf + n - t, tail) == 0;
}

static int copy_file(const char *src, const char *dst)
{
    FILE *in;
    FILE *out;
    char buf[65536];
    size_t n;
    int ok = 1;
#ifdef __APPLE__
    /* unit MAC0: an APFS clone (the same bytes without new space: hundreds of runs each copy the data directory) */
    if (pc_clonefile(src, dst) == 0) {
        return 0;
    }
#endif
    in = fopen(src, "rb");
    if (in == NULL) {
        return -1;
    }
    out = fopen(dst, "wb");
    if (out == NULL) {
        fclose(in);
        return -1;
    }
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            ok = 0;
            break;
        }
    }
    fclose(in);
    if (fclose(out) != 0) {
        ok = 0;
    }
    return ok ? 0 : -1;
}

static int copy_dir(const char *src, const char *dst)
{
    char pat[1100];
    struct _finddata_t fd;
    intptr_t h;
    int n = 0;
    snprintf(pat, sizeof pat, "%s\\*", src);
    h = _findfirst(pat, &fd);
    if (h == -1) {
        return -1;
    }
    do {
        char a[1400];
        char b[1400];
        if (fd.attrib & _A_SUBDIR) {
            continue;
        }
        snprintf(a, sizeof a, "%s\\%s", src, fd.name);
        snprintf(b, sizeof b, "%s\\%s", dst, fd.name);
        if (copy_file(a, b) != 0) {
            _findclose(h);
            return -1;
        }
        n++;
    } while (_findnext(h, &fd) == 0);
    _findclose(h);
    return n;
}

/* ---- snapshots ------------------------------------------------------------------------------- */
typedef struct Buf {
    uint8_t *p;
    size_t n, cap;
} Buf;

static void buf_put(Buf *b, const void *data, size_t n)
{
    if (b->n + n > b->cap) {
        size_t cap = b->cap ? b->cap : 65536u;
        uint8_t *q;
        while (cap < b->n + n) {
            cap *= 2u;
        }
        q = (uint8_t *)realloc(b->p, cap);
        if (q == NULL) {
            fprintf(stderr, "harness: out of memory\n");
            exit(4);
        }
        b->p = q;
        b->cap = cap;
    }
    memcpy(b->p + b->n, data, n);
    b->n += n;
}

static void buf_u32(Buf *b, uint32_t v)
{
    uint8_t e[4];
    e[0] = (uint8_t)v;
    e[1] = (uint8_t)(v >> 8);
    e[2] = (uint8_t)(v >> 16);
    e[3] = (uint8_t)(v >> 24);
    buf_put(b, e, 4u);
}

static void record(Buf *b, FILE *idx, uint32_t kind, uint32_t sel, uint32_t alloc, uint32_t tile,
                   const uint8_t *data, uint32_t n, const char *label)
{
    static const uint8_t pad[4] = {0, 0, 0, 0};
    char sha[65];
    sha256_hex(data, n, sha);
    buf_u32(b, kind);
    buf_u32(b, sel);
    buf_u32(b, alloc);
    buf_u32(b, tile);
    buf_u32(b, n);
    buf_put(b, data, n);
    buf_put(b, pad, (4u - (n & 3u)) & 3u);
    switch (kind) {
    case REC_SEGMENT:
        fprintf(idx, "segment %04X bytes %X sha256 %s\n", (unsigned)sel, (unsigned)n, sha);
        break;
    case REC_BLOCK:
        fprintf(idx, "block %u tile %u sel %04X bytes %X label %s sha256 %s\n", (unsigned)alloc,
                (unsigned)tile, (unsigned)sel, (unsigned)n, label ? label : "-", sha);
        break;
    case REC_CPU:
        fprintf(idx, "cpu sha256 %s\n", sha);
        break;
    case REC_CLOCK:
        fprintf(idx, "clock sha256 %s\n", sha);
        break;
    case REC_QUEUE:
        fprintf(idx, "queue sha256 %s\n", sha);
        break;
    default:
        fprintf(idx, "oob records %u sha256 %s\n", (unsigned)(n / 24u), sha);
        break;
    }
}

int hh_snapshot(const char *outdir, const char *name, char out_sha[65])
{
    char path[1100];
    char ipath[1100];
    FILE *idx;
    FILE *f;
    Buf b = {NULL, 0u, 0u};
    uint32_t nrec = 0u;
    uint32_t i;
    uint8_t d[32];
    static char labels[VM_NSEL][96];
    snprintf(path, sizeof path, "%s\\%s.snap", outdir, name);
    snprintf(ipath, sizeof ipath, "%s\\%s.txt", outdir, name);
    idx = fopen(ipath, "w");
    if (idx == NULL) {
        return -1;
    }
    fprintf(idx, "snapshot %s\nsite %04X:%04X steps %llu virtual_us %llu boot_ms %u\n", name,
            (unsigned)(vm_site >> 16), (unsigned)(vm_site & 0xFFFFu), (unsigned long long)vm_steps,
            (unsigned long long)w16_clock_us(), (unsigned)w16_clock_boot_ms());
    /* labels: blocks that far-pointer globals point to */
    for (i = 0u; i < VM_NSEL; i++) {
        labels[i][0] = '\0';
    }
    for (i = 0u; i < civ_globals_count; i++) {
        const CivGlobalDesc *g = &civ_globals[i];
        const VmSeg *gs = vm_seg(VM_SEL(g->va));
        uint32_t v;
        const VmSeg *t;
        if (!g->far_ptr || gs == NULL || gs->base == NULL || VM_OFF(g->va) + 3u > gs->limit) {
            continue;
        }
        v = mem_rd32(g->va);
        t = vm_seg(VM_SEL(v));
        if (t != NULL && t->kind == VM_SEG_BLOCK && t->base != NULL) {
            char *l = labels[t->first_sel >> 3];
            size_t used = strlen(l);
            if (used + strlen(g->name) + 3u < sizeof labels[0]) {
                snprintf(l + used, sizeof labels[0] - used, "%s*%s", used ? "," : "", g->name);
            }
        }
    }
    buf_put(&b, "CIVSNAP1", 8u);
    buf_u32(&b, 0u);                           /* record count, patched below */
    for (i = 0u; i < VM_NSEL; i++) {
        const VmSeg *s = &vm_segs[i];
        uint16_t sel = (uint16_t)(i * 8u);
        if (s->base == NULL) {
            continue;
        }
        if (s->kind == VM_SEG_DATA) {
            record(&b, idx, REC_SEGMENT, sel, 0u, 0u, s->base, s->limit + 1u, NULL);
            nrec++;
        } else if (s->kind == VM_SEG_BLOCK) {
            const char *l = labels[s->first_sel >> 3];
            record(&b, idx, REC_BLOCK, sel, s->alloc_id, (uint32_t)((sel - s->first_sel) / 8u),
                   s->base, s->limit + 1u, l[0] ? l : NULL);
            nrec++;
        }
    }
    {
        uint8_t regs[22];
        uint16_t v[11];
        uint8_t clk[W16_CLOCK_STATE_BYTES];
        static uint8_t q[W16_QUEUE_STATE_BYTES];
        uint32_t k;
        v[0] = cpu.sp;
        v[1] = cpu.bp;
        v[2] = cpu.si;
        v[3] = cpu.di;
        v[4] = cpu.ds;
        v[5] = cpu.ax;
        v[6] = cpu.bx;
        v[7] = cpu.cx;
        v[8] = cpu.dx;
        v[9] = cpu.es;
        v[10] = cpu.sp_min;
        for (k = 0u; k < 11u; k++) {
            regs[2u * k] = (uint8_t)v[k];
            regs[2u * k + 1u] = (uint8_t)(v[k] >> 8);
        }
        record(&b, idx, REC_CPU, 0u, 0u, 0u, regs, 22u, NULL);
        record(&b, idx, REC_CLOCK, 0u, 0u, 0u, clk, w16_clock_serialize(clk, sizeof clk), NULL);
        record(&b, idx, REC_QUEUE, 0u, 0u, 0u, q, w16_queue_serialize(q, sizeof q), NULL);
        record(&b, idx, REC_OOB, 0u, 0u, 0u, (const uint8_t *)vm_oob_hits,
               (uint32_t)(vm_oob_count * sizeof vm_oob_hits[0]), NULL);
        nrec += 4u;
    }
    b.p[8] = (uint8_t)nrec;
    b.p[9] = (uint8_t)(nrec >> 8);
    b.p[10] = (uint8_t)(nrec >> 16);
    b.p[11] = (uint8_t)(nrec >> 24);
    /* the stack and every global, by name */
    {
        const VmSeg *dg = vm_seg((uint16_t)VM_SEL_DGROUP);
        char sha[65];
        sha256_hex(dg->base + VM_STACK_BOTTOM, VM_STACK_TOP - VM_STACK_BOTTOM, sha);
        fprintf(idx, "stack 1420:%04X..%04X sp %04X sp_min %04X sha256 %s\n",
                (unsigned)VM_STACK_BOTTOM, (unsigned)(VM_STACK_TOP - 1u), (unsigned)cpu.sp,
                (unsigned)cpu.sp_min, sha);
    }
    for (i = 0u; i < civ_globals_count; i++) {
        const CivGlobalDesc *g = &civ_globals[i];
        const VmSeg *gs = vm_seg(VM_SEL(g->va));
        char sha[65];
        if (gs == NULL || gs->base == NULL || VM_OFF(g->va) + g->size - 1u > gs->limit) {
            fprintf(idx, "global %s %04X:%04X %X unmapped\n", g->name, (unsigned)VM_SEL(g->va),
                    (unsigned)VM_OFF(g->va), (unsigned)g->size);
            continue;
        }
        sha256_hex(gs->base + VM_OFF(g->va), g->size, sha);
        fprintf(idx, "global %s %04X:%04X %X sha256 %s\n", g->name, (unsigned)VM_SEL(g->va),
                (unsigned)VM_OFF(g->va), (unsigned)g->size, sha);
    }
    {
        Sha256 c;
        sha256_init(&c);
        sha256_update(&c, b.p, b.n);
        sha256_final(&c, d);
        hex32(d, out_sha);
    }
    fprintf(idx, "file %s.snap bytes %u sha256 %s\n", name, (unsigned)b.n, out_sha);
    fclose(idx);
    f = fopen(path, "wb");
    if (f == NULL || fwrite(b.p, 1, b.n, f) != b.n) {
        if (f != NULL) {
            fclose(f);
        }
        free(b.p);
        return -1;
    }
    fclose(f);
    free(b.p);
    return 0;
}

static void take(const char *name)
{
    char sha[65];
    if (hh_snapshot(g_opt->outdir, name, sha) == 0) {
        g_nsnap++;
        if (g_log != NULL) {
            fprintf(g_log, "snapshot %s sha256 %s site %04X:%04X steps %llu virtual_us %llu\n",
                    name, sha, (unsigned)(vm_site >> 16), (unsigned)(vm_site & 0xFFFFu),
                    (unsigned long long)vm_steps, (unsigned long long)w16_clock_us());
        }
    } else if (g_log != NULL) {
        fprintf(g_log, "snapshot %s FAILED\n", name);
    }
}

/* --hash-pictures (P4-9): <outdir>/pictures.txt gets one line per call of DitherPictureTo16Colors
 * (10C8:0000; reached under --display 16, where ConvertArtworkFor16ColorDisplay loads every picture
 * through GR_PicRead): at its first statement (10C8:0012) its arguments on the emulated stack
 * (pixels BP+6, width BP+14, height BP+16, picId BP+18) give the SHA-256 of the width x height
 * bytes that LoadGifPicture's GIF-LZW decoder produced, before the dithering changes them.
 * It also gets a "decoded" line per picture that LoadGifPicture (10B8:11BC) decodes, in any display
 * mode: the picture id from LoadGifPicture's first statement (10B8:11CB, picId BP+6), then at
 * PicDecompress's last statement (10B8:1B3D) its arguments destStride BP+14, width BP+16,
 * height BP+18 and dest BP+20 give the SHA-256 of the width x height pixels it wrote; the line
 * ends with colorBase (BP+10), which the decoder adds to every pixel.
 * Observation only (port output). */
static FILE *g_pics;
static int32_t g_pic_id = -1;     /* LoadGifPicture's picId until its PicDecompress returns */

static void hash_pixels(const char *kind, uint16_t id, vptr_t pix, uint16_t stride, uint16_t w,
                        uint16_t h, int base)
{
    uint32_t n = (uint32_t)w * h;
    uint32_t x, y;
    uint8_t *buf;
    char sha[65];
    if (n == 0u || (buf = (uint8_t *)malloc(n)) == NULL) {
        fprintf(g_pics, "%s %u %u %u not hashed\n", kind, (unsigned)id, (unsigned)w, (unsigned)h);
        return;
    }
    for (y = 0u; y < h; y++) {
        for (x = 0u; x < w; x++) {                      /* a huge block: AHINCR per 64 KB */
            buf[y * w + x] = mem_rd8(hp_add(pix, (int32_t)(y * stride + x)));
        }
    }
    sha256_hex(buf, n, sha);
    free(buf);
    fprintf(g_pics, "%s %u %u %u sha256 %s", kind, (unsigned)id, (unsigned)w, (unsigned)h, sha);
    if (base >= 0) {
        fprintf(g_pics, " base %d", base);
    }
    fputc('\n', g_pics);
}

static vptr_t frame_far_ptr(uint16_t bp, uint16_t disp)
{
    return (vptr_t)(((uint32_t)mem_rd16(SS_PTR((uint16_t)(bp + disp + 2u))) << 16) |
                    mem_rd16(SS_PTR((uint16_t)(bp + disp))));
}

static void hash_picture(uint32_t site)
{
    uint16_t bp = cpu.bp;
    if (site == 0x10C80012u) {                          /* DitherPictureTo16Colors */
        uint16_t w = mem_rd16(SS_PTR((uint16_t)(bp + 14u)));
        hash_pixels("picture", mem_rd16(SS_PTR((uint16_t)(bp + 18u))), frame_far_ptr(bp, 6u), w, w,
                    mem_rd16(SS_PTR((uint16_t)(bp + 16u))), -1);
    } else if (site == 0x10B811CBu) {                   /* LoadGifPicture */
        g_pic_id = mem_rd16(SS_PTR((uint16_t)(bp + 6u)));
    } else if (g_pic_id >= 0) {                         /* PicDecompress's last statement */
        hash_pixels("decoded", (uint16_t)g_pic_id, frame_far_ptr(bp, 20u),
                    mem_rd16(SS_PTR((uint16_t)(bp + 14u))), mem_rd16(SS_PTR((uint16_t)(bp + 16u))),
                    mem_rd16(SS_PTR((uint16_t)(bp + 18u))), mem_rd8(SS_PTR((uint16_t)(bp + 10u))));
        g_pic_id = -1;
    }
}

/* --probe (harness.h HhProbe): one run.log line per marker hit */
static void probe(const HhProbe *p, uint32_t hit)
{
#if CIV_CHECKED
    static const char *const kinds[] = {"none", "code", "prolog", "platform"};
    uint16_t addr = (uint16_t)((uint32_t)cpu.bp + (uint32_t)p->disp);
    uint64_t entry = vm_frame_steps();
    VmWriteInfo w[2];
    char part[2][128];
    int k;
    vm_last_write(addr, &w[0]);
    vm_last_write((uint16_t)(addr + 1u), &w[1]);
    for (k = 0; k < 2; k++) {
        snprintf(part[k], sizeof part[k], "%s %s %04X:%04X %llu %u %u %04X:%04X %u %u",
                 k == 0 ? "lo" : "hi", kinds[w[k].kind & 3u], (unsigned)(w[k].site >> 16),
                 (unsigned)(w[k].site & 0xFFFFu), (unsigned long long)(vm_steps - w[k].steps),
                 (unsigned)w[k].api_after, (unsigned)w[k].api_dist,
                 (unsigned)(w[k].api_site >> 16), (unsigned)(w[k].api_site & 0xFFFFu),
                 (unsigned)w[k].api_calls, (unsigned)w[k].api_exact);
    }
    if (g_log != NULL) {
        fprintf(g_log, "probe %s %04X:%04X hit %u bp %04X addr %04X word %04X stale %d %s %s\n",
                p->name, (unsigned)(p->site >> 16), (unsigned)(p->site & 0xFFFFu), (unsigned)hit,
                (unsigned)cpu.bp, (unsigned)addr, (unsigned)mem_rd16(SS_PTR(addr)),
                w[0].steps < entry && w[1].steps < entry, part[0], part[1]);
    }
#else
    (void)p;
    if (g_log != NULL && hit == 1u) {
        fprintf(g_log, "probe %s: checked build only\n", p->name);
    }
#endif
}

/* ---- the script --------------------------------------------------------------------------------
 * Lines: `at <virtual ms> <event>`, `hwnd active` (the following events go to the window that is
 * active when each is posted, P4-8: a dialog whose handle the script does not know) or
 * `hwnd <hex>` (target window of the following events; with
 * `hwnd 0` keyboard events go to the focus window when read, and mouse events are raw input at the
 * screen position x y, routed by the window manager when read (queue.c, user_wnd.c; P4-1); with a
 * window, mouse x y are its client coordinates and the message goes to it as given) or `#`
 * comments.  Events: keydown <vk hex> <scan hex> [<char hex>],
 * keyup <vk> <scan>, char <code hex>, move <x> <y>, ldown <x> <y>, lup <x> <y>, rdown <x> <y>,
 * rup <x> <y>.  Key lParam: repeat 1, scan code in bits 16..23 (+0x100 = extended bit 24),
 * key up: bits 30 and 31.  Mouse lParam: (y << 16) | (x & 0xFFFF).  A keydown's optional third
 * value is the character TranslateMessage posts when the game translates that key down
 * (w16_queue_post_key, queue.c); a `char` line is a separate input message. */
#define HWND_ACTIVE 0xFFFFu                  /* `hwnd active` */

/* a command line of the script (draft A 12.1):
 *   at <ms> profile windows|dos|toggle
 *   at <ms> policy integer|fit [nearest|sharp] [square|4:3]     (an omitted part is kept)
 *   at <ms> hostsize <W>x<H>
 *   at <ms> zoom -7..+7|0|reset  (extension M, draft D 13: pmap_request_zoom, centre anchor)
 *   at <ms> burn <d>                  (extension D4b2b2, C.15.3 T6: the virtual clock advances by d ms at
 *                                      the first API step at or after ms, outside the observer's guard,
 *                                      with no presentation tick: a long CPU-bound gap; it changes the
 *                                      core's clock, so a burn run is a scenario of its own)
 *   at <ms> windowless on|off         (extension WL: present_set_windowless)
 *   at <ms> provdump NAME             (MODERN-02b: --dump-prov's kinds image and HARNESS_PROV line; MODERN-04:
 *                                      with --modern-pack the view too, and a tile of --review-sheet)
 *   at <ms> crt on|off                (MODERN-04: present_set_crt)
 *   at <ms> onetoone on|off           (MODERN-04: present_set_one_to_one)
 *   at <ms> modern on|off             (MODERN-04: present_modern_enable)
 *   at <ms> viewdump NAME             (FILTER-65: the host view, as the window shows it, to <out>/view-NAME.bmp)
 * `profile`, `zoom` and `windowless` are refused under CIV_OBSERVER 0 (exit 2) */
static int load_command(const char *line, uint64_t at_us, const char *what)
{
    static uint32_t cap;
    ScriptCmd c;
    char w1[16] = "";
    char w2[16] = "";
    char w3[16] = "";
    int n = sscanf(line, "at %*u %*s %15s %15s %15s", w1, w2, w3);
    memset(&c, 0, sizeof c);
    c.at_us = at_us;
    if (strcmp(what, "zoom") == 0) {
#if !CIV_OBSERVER
        fprintf(stderr, "harness: the zoom command: not in this build (CIV_OBSERVER 0)\n");
        return -1;
#else
        c.kind = CMD_ZOOM;
        c.a = strcmp(w1, "reset") == 0 ? 9 : strcmp(w1, "0") == 0 ? 0 : -99;
        if ((w1[0] == '-' || w1[0] == '+') && w1[1] >= '1' && w1[1] <= '7' && w1[2] == '\0') {
            c.a = w1[0] == '-' ? -(w1[1] - '0') : w1[1] - '0';    /* unit ZF: -7..+7 */
        }
        if (n != 1 || c.a == -99) {
            fprintf(stderr, "harness: at <ms> zoom -7..+7|0|reset\n");
            return -1;
        }
#endif
    } else if (strcmp(what, "profile") == 0) {
#if !CIV_OBSERVER
        fprintf(stderr, "harness: the profile command: not in this build (CIV_OBSERVER 0)\n");
        return -1;
#else
        c.kind = CMD_PROFILE;
        c.a = strcmp(w1, "windows") == 0 ? PRESENT_PROFILE_WINDOWS
              : strcmp(w1, "dos") == 0   ? PRESENT_PROFILE_DOS
              : strcmp(w1, "modern") == 0 ? PRESENT_PROFILE_MODERN   /* MODERN-03c: the player's switch */
              : strcmp(w1, "amiga") == 0 ? PRESENT_PROFILE_AMIGA     /* MODERN-37: with --amiga-data */
              : strcmp(w1, "atarist") == 0 ? PRESENT_PROFILE_ATARI_ST
              : strcmp(w1, "snes") == 0 ? PRESENT_PROFILE_SNES
              : strcmp(w1, "toggle") == 0 ? -1
                                          : -2;
        if (n != 1 || c.a == -2) {
            fprintf(stderr, "harness: at <ms> profile windows|dos|modern|amiga|atarist|snes|toggle\n");
            return -1;
        }
#endif
    } else if (strcmp(what, "windowless") == 0) {
#if !CIV_OBSERVER
        fprintf(stderr, "harness: the windowless command: not in this build (CIV_OBSERVER 0)\n");
        return -1;
#else
        c.kind = CMD_WINDOWLESS;              /* extension WL */
        c.a = strcmp(w1, "on") == 0 ? 1 : strcmp(w1, "off") == 0 ? 0 : -2;
        if (n != 1 || c.a == -2) {
            fprintf(stderr, "harness: at <ms> windowless on|off\n");
            return -1;
        }
#endif
    } else if (strcmp(what, "provdump") == 0) {
        c.kind = CMD_PROVDUMP;                /* MODERN-02b */
        if (n != 1 || g_prov_nnames >= PROV_NAMES) {
            fprintf(stderr, "harness: at <ms> provdump NAME (at most %d)\n", PROV_NAMES);
            return -1;
        }
        memcpy(g_prov_names[g_prov_nnames], w1, sizeof g_prov_names[0]);
        c.a = g_prov_nnames++;
    } else if (strcmp(what, "viewdump") == 0) {
        c.kind = CMD_VIEWDUMP;                /* FILTER-65 */
        if (n != 1 || g_view_nnames >= VIEW_NAMES) {
            fprintf(stderr, "harness: at <ms> viewdump NAME (at most %d)\n", VIEW_NAMES);
            return -1;
        }
        memcpy(g_view_names[g_view_nnames], w1, sizeof g_view_names[0]);
        c.a = g_view_nnames++;
    } else if (strcmp(what, "crt") == 0 || strcmp(what, "onetoone") == 0 || strcmp(what, "modern") == 0) {
        c.kind = what[0] == 'c' ? CMD_CRT : what[0] == 'o' ? CMD_ONE : CMD_MODERN;   /* MODERN-04 */
        c.a = strcmp(w1, "on") == 0 ? 1 : strcmp(w1, "off") == 0 ? 0 : -2;
        if (n != 1 || c.a == -2) {
            fprintf(stderr, "harness: at <ms> %s on|off\n", what);
            return -1;
        }
    } else if (strcmp(what, "modernstartup") == 0) {
        /* MODERN-16: Modern's Intro ended at its menu, the presentation alone (the core is not told: P0) */
        c.kind = CMD_MODERNSTARTUP;
        if (n != 1 || strcmp(w1, "skip") != 0) {
            fprintf(stderr, "harness: at <ms> modernstartup skip\n");
            return -1;
        }
    } else if (strcmp(what, "burn") == 0) {
        char *end = NULL;
        unsigned long d = strtoul(w1, &end, 10);
        c.kind = CMD_BURN;
        if (n != 1 || end == w1 || *end != '\0' || d == 0u || d > 3600000u) {
            fprintf(stderr, "harness: at <ms> burn <d ms> (1..3600000)\n");
            return -1;
        }
        c.a = (int)d;
    } else if (strcmp(what, "policy") == 0) {
        int k;
        const char *ws[3];
        ws[0] = w1;
        ws[1] = w2;
        ws[2] = w3;
        c.kind = CMD_POLICY;
        c.a = strcmp(w1, "integer") == 0 ? PRESENT_INTEGER : strcmp(w1, "fit") == 0 ? PRESENT_FIT : -2;
        c.b = -1;
        c.c = -1;
        for (k = 1; k < n; k++) {
            if (strcmp(ws[k], "nearest") == 0 || strcmp(ws[k], "sharp") == 0 || strcmp(ws[k], "smooth") == 0 ||
                strcmp(ws[k], "scalenx") == 0) {   /* FILTER-65 */
                c.b = strcmp(ws[k], "sharp") == 0 ? PRESENT_SHARP : strcmp(ws[k], "smooth") == 0 ? PRESENT_SMOOTH
                      : strcmp(ws[k], "scalenx") == 0 ? PRESENT_SCALENX : PRESENT_NEAREST;
            } else if (strcmp(ws[k], "square") == 0 || strcmp(ws[k], "4:3") == 0) {
                c.c = strcmp(ws[k], "4:3") == 0 ? PRESENT_ASPECT_4_3 : PRESENT_SQUARE;
            } else {
                c.a = -2;
            }
        }
        if (n < 1 || c.a == -2) {
            fprintf(stderr, "harness: at <ms> policy integer|fit [nearest|sharp] [square|4:3]\n");
            return -1;
        }
    } else {
        int w = 0;
        int h = 0;
        char extra = 0;
        c.kind = CMD_HOSTSIZE;
        if (n != 1 || sscanf(w1, "%dx%d%c", &w, &h, &extra) != 2 || w < 1 || h < 1 || w > 8192 ||
            h > 8192) {
            fprintf(stderr, "harness: at <ms> hostsize WxH (1..8192)\n");
            return -1;
        }
        c.a = w;
        c.b = h;
    }
    if (g_ncmds == 0u) {
        cap = 0u;
    }
    if (g_ncmds == cap) {
        ScriptCmd *m;
        cap = cap ? cap * 2u : 32u;
        m = (ScriptCmd *)realloc(g_cmds, cap * sizeof *m);
        if (m == NULL) {
            return -1;
        }
        g_cmds = m;
    }
    g_cmds[g_ncmds++] = c;
    return 0;
}

static int load_script(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[256];
    uint16_t hwnd = 0u;
    uint32_t cap = 0u;
    if (f == NULL) {
        return -1;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        ScriptEvent e;
        unsigned long ms;
        char what[32];
        unsigned a = 0u;
        unsigned c = 0u;
        unsigned ch = 0u;
        int x = 0;
        int y = 0;
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') {
            continue;
        }
        if (strncmp(line, "hwnd active", 11) == 0) {
            hwnd = HWND_ACTIVE;
            continue;
        }
        if (sscanf(line, "hwnd %x", &a) == 1) {
            hwnd = (uint16_t)a;
            continue;
        }
        if (sscanf(line, "at %lu %31s", &ms, what) != 2) {
            fclose(f);
            return -1;
        }
        if (strcmp(what, "profile") == 0 || strcmp(what, "policy") == 0 ||
            strcmp(what, "hostsize") == 0 || strcmp(what, "zoom") == 0 || strcmp(what, "burn") == 0 ||
            strcmp(what, "windowless") == 0 || strcmp(what, "provdump") == 0 || strcmp(what, "crt") == 0 ||
            strcmp(what, "onetoone") == 0 || strcmp(what, "modern") == 0 || strcmp(what, "modernstartup") == 0 ||
            strcmp(what, "viewdump") == 0) {
            if (load_command(line, (uint64_t)ms * 1000u, what) != 0) {
                fclose(f);
                return -1;
            }
            continue;
        }
        memset(&e, 0, sizeof e);
        e.at_us = (uint64_t)ms * 1000u;
        e.hwnd = hwnd;
        if (strcmp(what, "keydown") == 0 || strcmp(what, "keyup") == 0) {
            int n = sscanf(line, "at %*u %*s %x %x %x", &a, &c, &ch);
            if (n < 1 || (n == 3 && what[3] != 'd')) {
                fclose(f);
                return -1;
            }
            e.message = (what[3] == 'd') ? W16_WM_KEYDOWN : W16_WM_KEYUP;
            e.wParam = (uint16_t)a;
            e.xlat = (n == 3) ? (uint16_t)(0x8000u | (ch & 0xFFu)) : 0u;
            e.lParam = 1u | ((uint32_t)(c & 0xFFu) << 16) | ((c & 0x100u) ? 0x01000000u : 0u) |
                       ((e.message == W16_WM_KEYUP) ? 0xC0000000u : 0u);
        } else if (strcmp(what, "char") == 0) {
            if (sscanf(line, "at %*u %*s %x", &a) != 1) {
                fclose(f);
                return -1;
            }
            e.message = W16_WM_CHAR;
            e.wParam = (uint16_t)(a & 0xFFu);
            e.lParam = 1u;
        } else {
            static const struct { const char *n; uint16_t m; uint16_t mk; } mouse[] = {
                {"move", 0x0200u, 0u}, {"ldown", 0x0201u, 1u}, {"lup", 0x0202u, 0u},
                {"rdown", 0x0204u, 2u}, {"rup", 0x0205u, 0u}};
            uint32_t k;
            for (k = 0u; k < 5u && strcmp(what, mouse[k].n) != 0; k++) {
            }
            if (k == 5u || sscanf(line, "at %*u %*s %d %d", &x, &y) != 2) {
                fclose(f);
                return -1;
            }
            e.message = mouse[k].m;
            e.wParam = mouse[k].mk;
            e.x = (int16_t)x;
            e.y = (int16_t)y;
            e.lParam = ((uint32_t)(uint16_t)y << 16) | (uint16_t)x;
        }
        if (g_nevents == cap) {
            ScriptEvent *n;
            cap = cap ? cap * 2u : 64u;
            n = (ScriptEvent *)realloc(g_events, cap * sizeof *n);
            if (n == NULL) {
                fclose(f);
                return -1;
            }
            g_events = n;
        }
        g_events[g_nevents++] = e;
    }
    fclose(f);
    return 0;
}

/* ---- the profiles' trace (extension D3, ext-d1-draft-A.md 12.2): <outdir>/profiles.log ------- */
static FILE *g_profiles;
#if CIV_OBSERVER
static FILE *g_mirror;                      /* --mirror 1: mirror.log (extension M, draft D 10.2) */

/* one line of the mirror checks (pmap_check.c) */
static void mirror_line(void *ctx, const char *text)
{
    fprintf((FILE *)ctx, "%s\n", text);
}

/* ---- extension BS (BRIEF-bs.md 5.2) (begin) ---- */
static FILE *g_bslog;                       /* --bs-check 1, --bs-mirror 1: bs.log */
static char g_bsdiag[320];                  /* extension BS3: the view's diagnostics at the run's end */

/* the end of the BS checks (the end line) and the store; any run's end, the error paths too */
static void bs_end(void)
{
    if (g_bslog != NULL) {
        pbs_check_end();
        fclose(g_bslog);
        g_bslog = NULL;
    }
    (void)snprintf(g_bsdiag, sizeof g_bsdiag, "%s", pbs_view_diag());   /* extension BS3 */
    pbs_view_reset();                       /* the view's replica before its store */
    pbs_assets_close();
}
/* ---- extension BS (end) ---- */
#endif
static uint32_t g_preq;             /* requests (refused ones included) */
static uint32_t g_pswitch;
static uint32_t g_prefused;
static uint32_t g_preplaced;        /* requests that replaced a pending one (draft A 8.2) */
static uint32_t g_pwithdrawn;       /* the player's requests withdrawn by the next chord (7.8) */
static uint64_t g_switch_us;        /* --switch-every in us (0: none) */
static uint64_t g_switch_next_us;   /* its next multiple */

#if CIV_OBSERVER
/* a frame's hash as the presented frame hash (host_headless.c host_show): W and H as 4-byte
 * little-endian words, then each XRGB pixel as B, G, R, X */
static void frame_sha(const PresentFrame *f, char out[65])
{
    static uint8_t row[4u * 4096u];
    Sha256 c;
    uint8_t d[32];
    uint8_t wh[8];
    int32_t x;
    int32_t y;
    int i;
    for (i = 0; i < 4; i++) {
        wh[i] = (uint8_t)((uint32_t)f->w >> (8 * i));
        wh[4 + i] = (uint8_t)((uint32_t)f->h >> (8 * i));
    }
    sha256_init(&c);
    sha256_update(&c, wh, 8u);
    for (y = 0; y < f->h && f->w <= 4096; y++) {
        const uint32_t *s = f->px + (size_t)y * (size_t)f->w;
        for (x = 0; x < f->w; x++) {
            row[4 * x] = (uint8_t)(s[x] & 0xFFu);
            row[4 * x + 1] = (uint8_t)((s[x] >> 8) & 0xFFu);
            row[4 * x + 2] = (uint8_t)((s[x] >> 16) & 0xFFu);
            row[4 * x + 3] = (uint8_t)(s[x] >> 24);
        }
        sha256_update(&c, row, 4u * (size_t)f->w);
    }
    sha256_final(&c, d);
    hex32(d, out);
}

/* the hash of w x h bytes after their size (8 bytes, little-endian), as frame_sha */
static void bytes_sha(const uint8_t *px, int32_t w, int32_t h, char out[65])
{
    Sha256 c;
    uint8_t d[32];
    uint8_t wh[8];
    int i;
    for (i = 0; i < 4; i++) {
        wh[i] = (uint8_t)((uint32_t)w >> (8 * i));
        wh[4 + i] = (uint8_t)((uint32_t)h >> (8 * i));
    }
    sha256_init(&c);
    sha256_update(&c, wh, 8u);
    sha256_update(&c, px, (size_t)w * (size_t)h);
    sha256_final(&c, d);
    hex32(d, out);
}

/* a profile request (the profile command, --switch-every): to PRESENT_PROFILE_* or -1, the other
 * profile than the pending request's, else than the visible one */
static void profile_request(int to)
{
    const char *why = "";
    uint64_t now = w16_clock_us();
    if (to < 0) {
        int cur = present_profile_pending() >= 0 ? present_profile_pending() : present_profile_visible();
        to = cur == PRESENT_PROFILE_WINDOWS ? PRESENT_PROFILE_DOS : PRESENT_PROFILE_WINDOWS;
    }
    g_preq++;
    if (present_profile_pending() >= 0) {
        g_preplaced++;                         /* it replaces the pending request */
    }
    if (g_profiles != NULL) {
        fprintf(g_profiles, "request virtual_us %llu to %s\n", (unsigned long long)now,
                present_profile_name(to));
    }
    if (to == PRESENT_PROFILE_MODERN) {        /* MODERN-03c: a style, through the player's switch */
        if (present_player_profile(to) < 0) {
            g_prefused++;
        }
        return;
    }
    if (present_request_profile(to, &why) != 0) {
        g_prefused++;
        if (g_profiles != NULL) {
            fprintf(g_profiles, "switch virtual_us %llu refused %s: %s\n", (unsigned long long)now,
                    present_profile_name(to), why != NULL ? why : "");
        }
    }
}

/* the tick's hooks (present_set_hooks): a switch made, a sample due */
static void profile_switched(uint64_t t_us, int from, int to)
{
    g_pswitch++;
    if (g_profiles != NULL) {
        fprintf(g_profiles, "switch virtual_us %llu from %s to %s\n", (unsigned long long)t_us,
                present_profile_name(from), present_profile_name(to));
    }
}

static void profile_sample(uint64_t k, uint64_t t_us)
{
    int i;
    if (g_profiles == NULL) {
        return;
    }
    fprintf(g_profiles, "sample %llu virtual_us %llu", (unsigned long long)k,
            (unsigned long long)t_us);
    for (i = 0; i < PRESENT_PROFILES; i++) {
        const PresentProfile *p = present_profile(i);
        if (p != NULL) {
            char sha[65];
            frame_sha(p->peek(), sha);
            fprintf(g_profiles, " %s %s", present_profile_name(i), sha);
        }
    }
    if (pmap_level() != 0) {
        /* the map layer's image while the level is not 0 (extension M, draft D A-6): `map
         * <profile> SHA` */
        /* ---- extension D6d (draft D 16.3, A-6): for each registered profile, its layer rendered now from its own
         * sources in its current palette (pmap_layer_sample: XRGB, hashed as 4 w bytes a row), whichever profile is
         * visible; absent while that layer has no geometry or no in-view source ---- */
        for (i = 0; i < PRESENT_PROFILES; i++) {
            int32_t lw = 0;
            int32_t lh = 0;
            const uint32_t *img = present_profile(i) != NULL ? pmap_layer_sample(i, &lw, &lh) : NULL;
            if (img != NULL) {
                char sha[65];
                bytes_sha((const uint8_t *)(const void *)img, 4 * lw, lh, sha);
                fprintf(g_profiles, " map %s %s", present_profile_name(i), sha);
            }
        }
        /* ---- end of extension D6d ---- */
        /* ---- extension D6e (draft D 2 and 5.8 "not zoomed", 19's rule coverage): the DOS small map's model
         * (pdos_aplay: one DOS colour per square, without the frame's outline or the zoom area), `smmap SHA`,
         * whichever profile is visible, while the DOS profile has drawn one ---- */
        {
            const PdosAplaySm *sm = pdos_aplay_sm();
            if (sm->valid) {
                char sha[65];
                bytes_sha(&sm->img[0][0], PDOS_APLAY_SM_W, PDOS_APLAY_SM_H, sha);
                fprintf(g_profiles, " smmap %s", sha);
            }
        }
        /* ---- end of extension D6e ---- */
    }
    fprintf(g_profiles, "\n");
}

/* ---- the DOS timelines' step log (extension D4b2b1; ext-d1-draft-C.md C.5.4, C.15.3):
 * <outdir>/timeline.log, written whenever the DOS profile is registered (--dos-data with a working
 * store).  One line per DOS step of pdos_seq's timelines:
 *   step <seq> <op> frame F us U dos ADDR arg A
 * (<seq>: PdosSeq, 1 the intro; F the timeline frame of the instant; U virtual microseconds), and one
 * line per hit of the sequencer's probes (C.11.2), written by a listener of the harness's own after the
 * profiles':
 *   probe <name> enter|exit ra SSSS:OOOO us U
 * Neither run.log, events.log nor presented.log changes (P0). */
static FILE *g_timeline;
static uint32_t g_tl_steps;
static uint32_t g_tl_probes;

static void timeline_step(void *ctx, const PdosLogStep *s)
{
    (void)ctx;
    g_tl_steps++;
    if (g_timeline != NULL) {
        fprintf(g_timeline, "step %u %s frame %u us %llu dos %s arg %ld\n", (unsigned)s->seq, s->op,
                (unsigned)s->frame, (unsigned long long)s->us, s->dos, (long)s->arg);
    }
}

static void timeline_probe(void *ctx, const ObsProbe *p)
{
    (void)ctx;
    if (g_timeline == NULL) {
        return;
    }
    if ((p->site >= 0 && (p->id == OBS_P_CreateSequencePlayer || p->id == OBS_P_SetGameCursor ||
                          p->id == OBS_P_MenuZ || p->id == OBS_P_SeekSequence ||
                          p->id == OBS_P_DestroySequencePlayer || p->id == OBS_P_RunNewGameSetup)) ||
        p->id == OBS_P_RunIntroAndTitleMenu || p->id == OBS_P_BeginWorldCreation) {
        g_tl_probes++;
        fprintf(g_timeline, "probe %s %s ra %04X:%04X us %llu\n", OBS_PROBES[p->id].name,
                p->phase == OBS_ENTER ? "enter" : "exit", (unsigned)(p->ra >> 16),
                (unsigned)(p->ra & 0xFFFFu), (unsigned long long)p->t_us);
    }
}

/* --dos-watch (C-9): the DOS profile's presented frame at each watched instant of the DOS intro;
 * --dos-birth-watch (extension D4b3): of DOS Birth (ctx &g_bwatch_mark), written as `bwatch` */
static int g_bwatch_mark;

static void timeline_watch(void *ctx, uint32_t frame, uint64_t us)
{
    const PresentProfile *p = present_profile(PRESENT_PROFILE_DOS);
    char sha[65];
    if (g_timeline == NULL || p == NULL) {
        return;
    }
    frame_sha(p->peek(), sha);
    fprintf(g_timeline, "%s frame %u us %llu sha256 %s\n", ctx == &g_bwatch_mark ? "bwatch" : "watch",
            (unsigned)frame, (unsigned long long)us, sha);
    if (ctx == &g_bwatch_mark && pbs_view_enabled()) {
        /* extension BS3: the Birth synchronisation's view at the same instant (DOS Birth is there) */
        const PresentFrame *v;
        pbs_view_advance(us);
        v = pbs_view_peek();
        if (v != NULL) {
            frame_sha(v, sha);
            fprintf(g_timeline, "bswatch frame %u us %llu sha256 %s\n", (unsigned)frame, (unsigned long long)us,
                    sha);
        }
    }
}

/* extension BS3: the Birth synchronisation's lines (pbs_view.h) */
static void timeline_bs_line(void *ctx, const char *line)
{
    (void)ctx;
    if (g_timeline != NULL) {
        fprintf(g_timeline, "%s\n", line);
    }
}

static void timeline_begin(const HhOptions *o)
{
    char pp[1100];
    ObsListener l;
    g_timeline = NULL;
    g_tl_steps = 0u;
    g_tl_probes = 0u;
    if (present_profile(PRESENT_PROFILE_DOS) == NULL) {
        return;                                 /* no DOS profile: no DOS timeline */
    }
    snprintf(pp, sizeof pp, "%s\\timeline.log", o->outdir);
    g_timeline = fopen(pp, "w");
    if (g_timeline == NULL) {
        return;
    }
    fprintf(g_timeline, "timeline virtual_us %llu\n", (unsigned long long)w16_clock_us());
    memset(&l, 0, sizeof l);
    l.on_probe = timeline_probe;
    if (obs_listen(&l) != 0) {
        fprintf(g_timeline, "note probe listener refused (listeners full)\n");
    }
    pdos_seq_set_log(timeline_step, NULL);
    if (o->ndos_watch > 0) {
        pdos_seq_set_watch(o->dos_watch, o->ndos_watch, timeline_watch, NULL);
    }
    if (o->ndos_bwatch > 0) {
        pdos_seq_set_birth_watch(o->dos_bwatch, o->ndos_bwatch, timeline_watch, &g_bwatch_mark);
    }
    if (o->birth_sync) {
        pbs_view_set_log(timeline_bs_line, NULL);   /* extension BS3 */
    }
}

static void timeline_end(void)
{
    pbs_view_set_log(NULL, NULL);              /* extension BS3 */
    pdos_seq_set_log(NULL, NULL);
    pdos_seq_set_watch(NULL, 0, NULL, NULL);
    pdos_seq_set_birth_watch(NULL, 0, NULL, NULL);
    if (g_timeline != NULL) {
        fprintf(g_timeline, "end steps %u probes %u\n", (unsigned)g_tl_steps, (unsigned)g_tl_probes);
        fclose(g_timeline);
        g_timeline = NULL;
    }
}
#endif

/* ---- the 7.8 mode (extension D3, ext-d1-draft-A.md 12.4): host-form input ------------------------
 * --host-input FILE: lines `at <ms> <form>` and `sync <n> <form>`, `#` comments, and the commands of
 * 12.1 (`at <ms>` lines).  Forms (host client pixels of the headless view; hex for keys, characters
 * and buttons):
 *   hkey down|up <vk> <scan> [ch <hex>] [repeat] [alt] [ctrl] [shift]
 *   hmouse move|ldown|lup|rdown|rup <hx> <hy> [buttons <hex>]   (default: ldown 1, rdown 2, else 0)
 *   hwheel <delta> <hx> <hy>
 *   hchar <hex>
 *   hfocus lost
 *   hcapture lost
 *   hquit
 * `ch` is the host's translation of a press (the WM_CHAR that TranslateMessage would post); `alt`
 * is WM_SYSKEYDOWN's context bit, `ctrl` and `shift` the host's key state.  An `at` line goes through
 * the arrival stage (present/arrive.c) at the first VM_STEP_API at or after its time, a `sync <n>`
 * line at the start of the n-th input-taking sync (w16_host_input_sync_fn), both inside the
 * observer's guard (the lines sorted by time or sync, equal ones in file order); the arrival's
 * events go into the headless ring, which the syncs post through the filter stage (host_sync.c,
 * W16_TIMING_SCRIPT) as in Win32.  A host command acts as civ64's
 * does: the profile chord through present_player_profile (profiles.log `request ... player`,
 * `withdraw ... player`, `switch ... refused ...: player chord`); full screen is only recorded.
 * <outdir>/hostinput.log, one line per host line:
 *   host virtual_us US sync N line L FORM events E cmd C
 * (N: the input-taking syncs so far; E: the events the arrival put into the ring; C none,
 * fullscreen, profile, zoom_in, zoom_out or zoom_reset; a zoom command goes to pmap_zoom_command
 * as civ64's does, a refusal is written to presented.log as the script command's).  <outdir>/coreinput.log (--core-input-log 1):
 *   post virtual_us US msg MMMM wparam WWWW lparam LLLLLLLL x X y Y ch CC
 * for every message the syncs posted.  hwnd-form lines (keydown, char, move, ...) have no host form
 * and are refused (exit 2).  Nothing here changes the core except through the posted input. */
#if CIV_OBSERVER
enum { HL_KEY = 1, HL_MOUSE, HL_WHEEL, HL_CHAR, HL_FOCUS, HL_CAPTURE, HL_QUIT };
typedef struct HostLine {
    uint64_t at_us;
    uint32_t sync;            /* a `sync <n>` line: n; an `at` line: 0 */
    uint32_t line;            /* its line number in the file */
    int kind;                 /* HL_* */
    PiKey key;
    uint16_t mtype;           /* HL_MOUSE: HOST_EV_MOUSEMOVE .. HOST_EV_RBUTTONUP */
    uint16_t buttons;
    int32_t hx, hy;
    int16_t delta;
    uint16_t ch;
} HostLine;
static HostLine *g_hl;        /* the `at` lines, in file order */
static uint32_t g_nhl;
static uint32_t g_next_hl;
static HostLine *g_hs;        /* the `sync` lines, in file order */
static uint32_t g_nhs;
static uint32_t g_next_hs;
static FILE *g_hostlog;
static FILE *g_corelog;
static FILE *g_adaptlog;      /* adapt.log (D4c2): the DOS filter stage's decisions and pending translations */
static PiOut g_pio;           /* one arrival's output (kept off the stack) */

/* the words of s (changed in place), at most max */
static int split_words(char *s, char **w, int max)
{
    int n = 0;
    while (*s != '\0' && n < max) {
        while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') {
            *s++ = '\0';
        }
        if (*s == '\0') {
            break;
        }
        w[n++] = s;
        while (*s != '\0' && *s != ' ' && *s != '\t' && *s != '\r' && *s != '\n') {
            s++;
        }
    }
    return n;
}

static int hex_word(const char *s, unsigned max, unsigned *v)
{
    char *end = NULL;
    unsigned long x = strtoul(s, &end, 16);
    if (end == s || *end != '\0' || x > max) {
        return -1;
    }
    *v = (unsigned)x;
    return 0;
}

static int int_word(const char *s, long lo, long hi, long *v)
{
    char *end = NULL;
    long x = strtol(s, &end, 10);
    if (end == s || *end != '\0' || x < lo || x > hi) {
        return -1;
    }
    *v = x;
    return 0;
}

/* a host form (w[0] the form's name, n words): 0, or -1 */
static int parse_host(char **w, int n, HostLine *h)
{
    static const struct { const char *name; uint16_t type; uint16_t mk; } mouse[] = {
        {"move", HOST_EV_MOUSEMOVE, 0u},     {"ldown", HOST_EV_LBUTTONDOWN, 1u},
        {"lup", HOST_EV_LBUTTONUP, 0u},      {"rdown", HOST_EV_RBUTTONDOWN, 2u},
        {"rup", HOST_EV_RBUTTONUP, 0u}};
    unsigned a = 0u;
    unsigned b = 0u;
    long x = 0;
    long y = 0;
    int k;
    if (strcmp(w[0], "hkey") == 0) {
        if (n < 4 || (strcmp(w[1], "down") != 0 && strcmp(w[1], "up") != 0) ||
            hex_word(w[2], 0xFFu, &a) != 0 || hex_word(w[3], 0x1FFu, &b) != 0) {
            return -1;
        }
        h->kind = HL_KEY;
        h->key.down = (uint8_t)(w[1][0] == 'd');
        h->key.vk = (uint16_t)a;
        h->key.scan = (uint16_t)b;
        for (k = 4; k < n; k++) {
            if (strcmp(w[k], "ch") == 0 && k + 1 < n && hex_word(w[k + 1], 0xFFu, &a) == 0) {
                h->key.ch = (uint16_t)(0x8000u | a);
                k++;
            } else if (strcmp(w[k], "repeat") == 0) {
                h->key.repeat = 1u;
            } else if (strcmp(w[k], "alt") == 0) {
                h->key.mods |= (uint8_t)PI_ALT;
            } else if (strcmp(w[k], "ctrl") == 0) {
                h->key.mods |= (uint8_t)PI_CTRL;
            } else if (strcmp(w[k], "shift") == 0) {
                h->key.mods |= (uint8_t)PI_SHIFT;
            } else {
                return -1;
            }
        }
        return !h->key.down && (h->key.ch != 0u || h->key.repeat) ? -1 : 0;
    }
    if (strcmp(w[0], "hmouse") == 0) {
        for (k = 0; k < 5 && (n < 2 || strcmp(w[1], mouse[k].name) != 0); k++) {
        }
        if (k == 5 || n < 4 || int_word(w[2], -32768, 32767, &x) != 0 ||
            int_word(w[3], -32768, 32767, &y) != 0) {
            return -1;
        }
        h->kind = HL_MOUSE;
        h->mtype = mouse[k].type;
        h->buttons = mouse[k].mk;
        h->hx = (int32_t)x;
        h->hy = (int32_t)y;
        if (n == 6 && strcmp(w[4], "buttons") == 0 && hex_word(w[5], 0xFFFFu, &a) == 0) {
            h->buttons = (uint16_t)a;
        } else if (n != 4) {
            return -1;
        }
        return 0;
    }
    if (strcmp(w[0], "hwheel") == 0) {
        long d = 0;
        if (n != 4 || int_word(w[1], -32768, 32767, &d) != 0 ||
            int_word(w[2], -32768, 32767, &x) != 0 || int_word(w[3], -32768, 32767, &y) != 0) {
            return -1;
        }
        h->kind = HL_WHEEL;
        h->delta = (int16_t)d;
        h->hx = (int32_t)x;
        h->hy = (int32_t)y;
        return 0;
    }
    if (strcmp(w[0], "hchar") == 0) {
        if (n != 2 || hex_word(w[1], 0xFFu, &a) != 0) {
            return -1;
        }
        h->kind = HL_CHAR;
        h->ch = (uint16_t)a;
        return 0;
    }
    if ((strcmp(w[0], "hfocus") == 0 || strcmp(w[0], "hcapture") == 0) && n == 2 &&
        strcmp(w[1], "lost") == 0) {
        h->kind = w[0][1] == 'f' ? HL_FOCUS : HL_CAPTURE;
        return 0;
    }
    if (strcmp(w[0], "hquit") == 0 && n == 1) {
        h->kind = HL_QUIT;
        return 0;
    }
    return -1;
}

static int add_host_line(HostLine **v, uint32_t *n, uint32_t *cap, const HostLine *h)
{
    if (*n == *cap) {
        HostLine *m;
        *cap = *cap ? *cap * 2u : 64u;
        m = (HostLine *)realloc(*v, *cap * sizeof *m);
        if (m == NULL) {
            return -1;
        }
        *v = m;
    }
    (*v)[(*n)++] = *h;
    return 0;
}

/* the `at` lines by time, the `sync` lines by sync (a stable insertion sort: lines with equal keys keep
 * the file's order), so that a line out of order does not hold back the lines after it */
static void sort_host_lines(HostLine *v, uint32_t n)
{
    uint32_t i;
    for (i = 1u; i < n; i++) {
        HostLine h = v[i];
        uint32_t k = i;
        while (k > 0u && (v[k - 1u].sync > h.sync ||
                          (v[k - 1u].sync == h.sync && v[k - 1u].at_us > h.at_us))) {
            v[k] = v[k - 1u];
            k--;
        }
        v[k] = h;
    }
}

static int load_host_input(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[256];
    uint32_t ln = 0u;
    uint32_t cap_at = 0u;
    uint32_t cap_sync = 0u;
    if (f == NULL) {
        return -1;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        char buf[256];
        char *w[16];
        int n;
        long v = 0;
        HostLine h;
        ln++;
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') {
            continue;
        }
        memcpy(buf, line, sizeof buf);
        n = split_words(buf, w, 16);
        if (n == 0) {
            continue;
        }
        if (n < 3 || (strcmp(w[0], "at") != 0 && strcmp(w[0], "sync") != 0) ||
            int_word(w[1], strcmp(w[0], "sync") == 0 ? 1 : 0, 2147483647L, &v) != 0) {
            fprintf(stderr, "harness: --host-input line %u: at <ms> | sync <n> <form>\n",
                    (unsigned)ln);
            fclose(f);
            return -1;
        }
        if (strcmp(w[0], "at") == 0 &&
            (strcmp(w[2], "profile") == 0 || strcmp(w[2], "policy") == 0 ||
             strcmp(w[2], "hostsize") == 0 || strcmp(w[2], "zoom") == 0)) {
            if (load_command(line, (uint64_t)v * 1000u, w[2]) != 0) {
                fclose(f);
                return -1;
            }
            continue;
        }
        memset(&h, 0, sizeof h);
        h.line = ln;
        if (w[0][0] == 'a') {
            h.at_us = (uint64_t)v * 1000u;
        } else {
            h.sync = (uint32_t)v;
        }
        if (parse_host(w + 2, n - 2, &h) != 0) {
            fprintf(stderr, "harness: --host-input line %u: not a host-form line (hwnd-form lines "
                            "have no host form in the 7.8 mode)\n", (unsigned)ln);
            fclose(f);
            return -1;
        }
        if ((h.sync != 0u ? add_host_line(&g_hs, &g_nhs, &cap_sync, &h)
                          : add_host_line(&g_hl, &g_nhl, &cap_at, &h)) != 0) {
            fclose(f);
            return -1;
        }
    }
    fclose(f);
    sort_host_lines(g_hl, g_nhl);
    sort_host_lines(g_hs, g_nhs);
    return 0;
}

/* the player's chord (PI_CMD_PROFILE): civ64's handler, recorded in profiles.log */
static void player_chord(void)
{
    uint64_t now = w16_clock_us();
    int r = present_player_profile(PRESENT_PROFILE_TOGGLE);
    int to = present_profile_pending();
    if (r == 0 && to >= 0) {
        g_preq++;
        if (g_profiles != NULL) {
            fprintf(g_profiles, "request virtual_us %llu to %s player\n", (unsigned long long)now,
                    present_profile_name(to));
        }
    } else if (r == 0) {
        g_pwithdrawn++;                        /* back to the visible profile before a tick */
        if (g_profiles != NULL) {
            fprintf(g_profiles, "withdraw virtual_us %llu to %s player\n", (unsigned long long)now,
                    present_profile_name(present_profile_visible()));
        }
    } else if (r < 0) {
        g_preq++;                              /* counted as --switch-every counts refusals */
        g_prefused++;
        if (g_profiles != NULL) {
            fprintf(g_profiles, "switch virtual_us %llu refused dos: player chord, refusal %u\n",
                    (unsigned long long)now, (unsigned)present_player_refusals());
        }
    }
}

static void zoom_refused(const char *why);

/* the player's zoom (chord or wheel, extension M): civ64's handler (draft D 13) */
static void player_zoom(const PiOut *o)
{
    const char *why = "";
    if (pmap_zoom_command(o->cmd, o->cmd_steps, o->cmd_at, o->cmd_hx, o->cmd_hy, &why) < 0) {
        zoom_refused(why);
    }
}

/* one host line through the arrival stage, inside the observer's guard */
static void host_apply(const HostLine *h)
{
    static const char *const forms[] = {"?", "hkey", "hmouse", "hwheel", "hchar", "hfocus",
                                        "hcapture", "hquit"};
    static const char *const cmds[] = {"none", "fullscreen", "profile", "zoom_in", "zoom_out",
                                       "zoom_reset"};
    g_in_host++;                                  /* extension D7o: scenes.log's w_over_n origin */
    PiOut *o = &g_pio;
    int i;
    switch (h->kind) {
    case HL_KEY:
        pi_arrive_key(&h->key, o);
        break;
    case HL_MOUSE:
        pi_arrive_mouse(h->mtype, h->hx, h->hy, h->buttons, o);
        break;
    case HL_WHEEL:
        pi_arrive_wheel(h->hx, h->hy, h->delta, o);
        break;
    case HL_CHAR:
        pi_arrive_char(h->ch, 0u, o);
        break;
    case HL_FOCUS:
        pi_arrive_focus_lost(o);
        break;
    case HL_CAPTURE:
        pi_arrive_capture_lost(o);
        break;
    default:
        pi_arrive_quit(o);
        break;
    }
    for (i = 0; i < o->n; i++) {
        hh_push_event(&o->ev[i]);
    }
    if (o->cmd == PI_CMD_PROFILE) {
        player_chord();
    }
    if (o->cmd == PI_CMD_ZOOM_IN || o->cmd == PI_CMD_ZOOM_OUT || o->cmd == PI_CMD_ZOOM_RESET) {
        player_zoom(o);
    }
    if (g_hostlog != NULL) {
        fprintf(g_hostlog, "host virtual_us %llu sync %u line %u %s events %d cmd %s\n",
                (unsigned long long)w16_clock_us(), (unsigned)w16_host_input_syncs(),
                (unsigned)h->line, forms[h->kind >= HL_KEY && h->kind <= HL_QUIT ? h->kind : 0],
                o->n, cmds[o->cmd >= PI_CMD_NONE && o->cmd <= PI_CMD_ZOOM_RESET ? o->cmd : 0]);
    }
}

/* the `at` lines due at this VM_STEP_API */
static void host_due(void)
{
    uint64_t now = w16_clock_us();
    if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_INPUT)) {
        while (g_next_hl < g_nhl && g_hl[g_next_hl].at_us <= now) {
            host_apply(&g_hl[g_next_hl++]);
        }
        W16_OBS_GUARD_END();
    }
}

/* w16_host_input_sync_fn: the `sync <n>` lines at the start of the n-th input-taking sync (a line
 * whose sync has passed goes at this one) */
static void host_sync_lines(uint32_t n)
{
    if (g_next_hs < g_nhs && g_hs[g_next_hs].sync <= n &&
        W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_INPUT)) {
        while (g_next_hs < g_nhs && g_hs[g_next_hs].sync <= n) {
            host_apply(&g_hs[g_next_hs++]);
        }
        W16_OBS_GUARD_END();
    }
}

/* w16_host_post_fn: coreinput.log */
static void core_post(uint16_t msg, uint16_t wparam, uint32_t lparam, int16_t x, int16_t y,
                      uint8_t ch)
{
    if (g_corelog != NULL) {
        fprintf(g_corelog, "post virtual_us %llu msg %04X wparam %04X lparam %08X x %d y %d ch %02X\n",
                (unsigned long long)w16_clock_us(), (unsigned)msg, (unsigned)wparam,
                (unsigned)lparam, (int)x, (int)y, (unsigned)ch);
    }
}

/* --birth-continue 1 (extension D4b4): the produced Birth skip, before its two posts */
static void autocontinue_line(void *ctx, uint64_t us)
{
    (void)ctx;
    if (g_corelog != NULL) {
        fprintf(g_corelog, "autocontinue virtual_us %llu sync %u\n", (unsigned long long)us,
                (unsigned)w16_host_input_syncs());
    }
}

/* adapt.log (extension D4c2; ext-d1-draft-C.md C.13.4, C.15.4): with --host-input and the DOS profile
 * registered, one line per decided user action of the DOS filter stage and per start, refusal, release,
 * completion and cancellation of a pending translation, each with the virtual time and the input-taking
 * sync's ordinal (the `sync N` of a Windows-form host line that posts at that sync, A 12.4):
 *   decide virtual_us U sync N row ID dec D out O actions A
 *   start|refuse|release|done|cancel virtual_us U sync N row ID step K steps S pred P arg G why W events E
 *       action A                                                             (one line; P, G: step K's)
 *   event virtual_us U sync N type T vk VK scan SC ch CH x X y Y buttons B   (after a release line)
 *   end starts S refused R releases L done D cancel_action A cancel_timeout T cancel_state S
 *       cancel_overflow O events E actions X                                 (one line)
 * (ID: the adapter row's id, `-` for a later part's decision; D pass, consume, map, steps, drag; W action,
 * timeout, state, overflow or the refusal's steps, acts, pred, act).  Nothing here changes the core. */
static const char *adapt_row_id(const PdosAdaptRow *r)
{
    return r != NULL && r->id != NULL ? r->id : "-";
}

static void adapt_decide_line(void *ctx, uint64_t us, const PdosAdaptRow *row, int decision, int nout)
{
    static const char *const decs[] = {"none", "pass", "consume", "map", "steps", "drag"};
    (void)ctx;
    if (g_adaptlog != NULL) {
        fprintf(g_adaptlog, "decide virtual_us %llu sync %u row %s dec %s out %d actions %u\n",
                (unsigned long long)us, (unsigned)w16_host_input_syncs(), adapt_row_id(row),
                decs[decision >= PDOS_DEC_PASS && decision <= PDOS_DEC_DRAG ? decision : 0], nout,
                (unsigned)pdos_adapt_actions());
    }
}

static void adapt_pend_line(void *ctx, const PdosPendLog *l)
{
    static const char *const kinds[] = {"?", "start", "release", "done", "cancel", "refuse"};
    static const char *const cancels[] = {"-", "action", "timeout", "state", "overflow"};
    static const char *const refusals[] = {"-", "steps", "acts", "pred", "act"};
    const char *why = "-";
    int i;
    (void)ctx;
    if (g_adaptlog == NULL) {
        return;
    }
    if (l->kind == PDOS_PL_CANCEL && l->why >= PDOS_PC_ACTION && l->why <= PDOS_PC_OVERFLOW) {
        why = cancels[l->why];
    } else if (l->kind == PDOS_PL_REFUSE && l->why >= PDOS_PF_STEPS && l->why <= PDOS_PF_ACT) {
        why = refusals[l->why];
    }
    fprintf(g_adaptlog, "%s virtual_us %llu sync %u row %s step %u steps %u pred %u arg %d why %s events %d "
            "action %u\n", kinds[l->kind >= PDOS_PL_START && l->kind <= PDOS_PL_REFUSE ? l->kind : 0],
            (unsigned long long)l->us, (unsigned)w16_host_input_syncs(),
            l->row < (uint16_t)pdos_adapt_nrows ? adapt_row_id(&pdos_adapt_rows[l->row]) : "-",
            (unsigned)l->step, (unsigned)l->nsteps, (unsigned)l->pred, (int)l->arg, why, l->n,
            (unsigned)l->action);
    for (i = 0; l->ev != NULL && i < l->n; i++) {
        const HostEvent *e = &l->ev[i];
        fprintf(g_adaptlog, "event virtual_us %llu sync %u type %u vk %04X scan %04X ch %04X x %d y %d "
                "buttons %04X\n", (unsigned long long)l->us, (unsigned)w16_host_input_syncs(),
                (unsigned)e->type, (unsigned)e->vk, (unsigned)e->scan, (unsigned)e->ch, (int)e->x, (int)e->y,
                (unsigned)e->buttons);
    }
}

static void adapt_log_end(void)
{
    PdosPendStats s;
    pdos_adapt_set_log(NULL, NULL);
    pdos_pend_set_log(NULL, NULL);
    if (g_adaptlog == NULL) {
        return;
    }
    pdos_pend_stats(&s);
    fprintf(g_adaptlog, "end starts %u refused %u releases %u done %u cancel_action %u cancel_timeout %u "
            "cancel_state %u cancel_overflow %u events %u actions %u\n", (unsigned)s.starts,
            (unsigned)s.refused, (unsigned)s.releases, (unsigned)s.done, (unsigned)s.cancels[PDOS_PC_ACTION],
            (unsigned)s.cancels[PDOS_PC_TIMEOUT], (unsigned)s.cancels[PDOS_PC_STATE],
            (unsigned)s.cancels[PDOS_PC_OVERFLOW], (unsigned)s.events, (unsigned)pdos_adapt_actions());
    fclose(g_adaptlog);
    g_adaptlog = NULL;
}

/* the end of a 7.8 run (or an error): the hooks off, the timing back to none, the logs closed */
static void host_input_end(void)
{
    w16_host_timing = W16_TIMING_NONE;
    w16_host_input_sync_fn = NULL;
    w16_host_post_fn = NULL;
    pdos_seq_set_autocontinue(0);
    pdos_seq_set_autocontinue_hook(NULL, NULL);
    adapt_log_end();
    if (g_hostlog != NULL) {
        fclose(g_hostlog);
        g_hostlog = NULL;
    }
    if (g_corelog != NULL) {
        fclose(g_corelog);
        g_corelog = NULL;
    }
    free(g_hl);
    g_hl = NULL;
    g_nhl = 0u;
    g_next_hl = 0u;
    free(g_hs);
    g_hs = NULL;
    g_nhs = 0u;
    g_next_hs = 0u;
}
#endif

/* the script's and the host input's commands in time order (a stable sort: both files may have
 * commands) */
static void sort_commands(void)
{
    uint32_t i;
    for (i = 1u; i < g_ncmds; i++) {
        ScriptCmd c = g_cmds[i];
        uint32_t k = i;
        while (k > 0u && g_cmds[k - 1u].at_us > c.at_us) {
            g_cmds[k] = g_cmds[k - 1u];
            k--;
        }
        g_cmds[k] = c;
    }
}

#if CIV_OBSERVER
static void zoom_command(int a);
#endif
static void prov_dump(const char *name);

/* the commands due now and a --switch-every request (draft A 12.1): they call only
 * present_request_profile, present_set_options, hh_set_view and (M) pmap_request_zoom */
static void commands_apply(uint64_t now)
{
    while (g_next_cmd < g_ncmds && g_cmds[g_next_cmd].at_us <= now) {
        const ScriptCmd *c;
        if (g_cmds[g_next_cmd].kind == CMD_BURN) {
            break;                             /* step() runs it, outside the guard */
        }
        c = &g_cmds[g_next_cmd++];
        if (c->kind == CMD_POLICY) {
            int policy;
            int filter;
            int aspect;
            present_get_options(&policy, &filter, &aspect);
            present_set_options(c->a, c->b >= 0 ? c->b : filter, c->c >= 0 ? c->c : aspect);
        } else if (c->kind == CMD_HOSTSIZE) {
            if (hh_set_view(c->a, c->b) != 0 && g_log != NULL) {
                fprintf(g_log, "hostsize %dx%d: the view cannot be allocated\n", c->a, c->b);
            }
        } else if (c->kind == CMD_ZOOM) {
#if CIV_OBSERVER
            zoom_command(c->a);
#endif
        } else if (c->kind == CMD_WINDOWLESS) {
            (void)present_set_windowless(c->a);   /* extension WL */
        } else if (c->kind == CMD_PROVDUMP) {
            prov_dump(g_prov_names[c->a]);        /* MODERN-02b */
        } else if (c->kind == CMD_VIEWDUMP) {     /* FILTER-65 */
            int32_t vw = 0;
            int32_t vh = 0;
            const uint32_t *v = hh_view(&vw, &vh);
            if (v != NULL && vw > 0 && vh > 0 && g_opt != NULL && g_opt->outdir != NULL) {
                char path[700];
                snprintf(path, sizeof path, "%s\\view-%s.bmp", g_opt->outdir, g_view_names[c->a]);
                (void)hh_write_bmp24(path, v, vw, vh);
            }
        } else if (c->kind == CMD_CRT) {
            (void)present_set_crt(c->a);          /* MODERN-04 */
        } else if (c->kind == CMD_ONE) {
            (void)present_set_one_to_one(c->a);
        } else if (c->kind == CMD_MODERN) {
            present_modern_enable(c->a);
        } else if (c->kind == CMD_MODERNSTARTUP) {
            pmst_skip_intro();                    /* MODERN-16 */
        } else {
#if CIV_OBSERVER
            profile_request(c->a);
#endif
        }
    }
#if CIV_OBSERVER
    if (g_switch_us != 0u && now >= g_switch_next_us) {
        profile_request(-1);                   /* one request however many multiples passed */
        g_switch_next_us = (now / g_switch_us + 1u) * g_switch_us;
    }
#endif
}

/* commands_apply inside the observer's guard */
static void commands_due(void)
{
    uint64_t now = w16_clock_us();
    if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
        commands_apply(now);
        W16_OBS_GUARD_END();
    }
}

/* ---- the step function ------------------------------------------------------------------------ */
static void stop_watchdog(void)
{
    g_stopping = 1;
    vm_set_step_fn(NULL);
    take("watchdog");
    longjmp(g_jmp, 3);
}

static void step(uint32_t site)
{
    int i;
    if (site == VM_STEP_API) {
        while (g_next_event < g_nevents && g_events[g_next_event].at_us <= w16_clock_us()) {
            const ScriptEvent *e = &g_events[g_next_event++];
            uint16_t to = (e->hwnd == HWND_ACTIVE) ? w16_wnd_active() : e->hwnd;
            int r = (e->xlat != 0u)
                        ? w16_queue_post_key(to, e->message, e->wParam, e->lParam,
                                             (uint8_t)(e->xlat & 0xFFu))
                        : w16_queue_post_input(to, e->message, e->wParam, e->lParam, e->x, e->y);
#if CIV_OBSERVER
            g_in_script++;                    /* extension D7o: scenes.log's w_over_n origin */
#endif
            if (r != 0) {
                g_dropped++;                  /* the input queue is full (W16_INPUT_MAX) */
                if (g_log != NULL) {
                    fprintf(g_log, "input dropped: event %u (message %04X) at virtual_us %llu, "
                            "queue full\n", (unsigned)(g_next_event - 1u), (unsigned)e->message,
                            (unsigned long long)w16_clock_us());
                }
            }
        }
#if CIV_OBSERVER
        if (g_next_hl < g_nhl && g_hl[g_next_hl].at_us <= w16_clock_us()) {
            host_due();                       /* the 7.8 mode's host-form lines (12.4) */
        }
#endif
        while (g_next_cmd < g_ncmds && g_cmds[g_next_cmd].kind == CMD_BURN &&
               g_cmds[g_next_cmd].at_us <= w16_clock_us()) {
            /* `burn` (C.15.3 T6): the clock advances with no presentation tick in between */
            uint64_t a = w16_clock_us();
            w16_clock_advance((uint64_t)g_cmds[g_next_cmd].a * 1000u);
            g_next_cmd++;
            if (g_log != NULL) {
                fprintf(g_log, "burn virtual_us %llu to %llu\n", (unsigned long long)a,
                        (unsigned long long)w16_clock_us());
            }
        }
        if ((g_next_cmd < g_ncmds && g_cmds[g_next_cmd].at_us <= w16_clock_us()) ||
            (g_switch_us != 0u && w16_clock_us() >= g_switch_next_us)) {
            commands_due();
        }
        if (g_max_us != 0u && w16_clock_us() >= g_max_us) {
            stop_watchdog();
        }
    } else {
        if (g_opt->nmarks != 0) {
            uint32_t h = mark_hash(site);
            if (g_mark_filter[h >> 3] & (1u << (h & 7u))) {
                for (i = 0; i < g_opt->nmarks; i++) {
                    if (g_opt->marks[i].site == site && ++g_mark_hits[i] == 1u) {
                        trace("mark", site, 0u, g_opt->marks[i].name);
                    }
                }
            }
        }
        for (i = 0; i < g_opt->nprobes; i++) {
            if (g_opt->probes[i].site == site) {
                probe(&g_opt->probes[i], ++g_probe_hits[i]);
            }
        }
        if (g_pics != NULL &&
            (site == 0x10C80012u || site == 0x10B811CBu || site == 0x10B81B3Du)) {
            hash_picture(site);
        }
        for (i = 0; i < g_opt->ncheckpoints; i++) {
            if (g_opt->checkpoints[i].site == site) {
                char name[96];
                g_cp_hits[i]++;
                if (g_cp_hits[i] == 1u) {
                    snprintf(name, sizeof name, "%s", g_opt->checkpoints[i].name);
                } else {
                    snprintf(name, sizeof name, "%s-%u", g_opt->checkpoints[i].name,
                             (unsigned)g_cp_hits[i]);
                }
                take(name);
            }
        }
    }
    if (vm_steps >= g_max_steps) {
        stop_watchdog();
    }
}

static void frame(uint32_t index, const char *sha)
{
    if (g_log != NULL) {
        fprintf(g_log, "frame %u virtual_us %llu sha256 %s\n", (unsigned)index,
                (unsigned long long)w16_clock_us(), sha);
    }
    ev_frame(index, sha);
#if CIV_OBSERVER
    if (g_bslog != NULL) {
        pbs_check_frame();                      /* extension BS2: the shadow mirror's core present */
    }
#endif
}

/* ---- the presented-frame trace (extension S1, DESIGN.md 12): <outdir>/presented.log ---------- */
static FILE *g_presented;
static uint32_t g_present_mismatch;
static uint32_t g_wl_mismatch;             /* extension WL: canvases that differed from their definition */
static int g_wl_used;                      /* extension WL: --windowless 1 or a windowless command in the script */
static uint32_t g_tick_shows;
static uint32_t g_view_dumps;

#if CIV_OBSERVER
/* a refused zoom (the command, the player's) in presented.log (draft D 13) */
static void zoom_refused(const char *why)
{
    if (g_presented != NULL) {
        fprintf(g_presented, "zoom refused %s\n", why != NULL ? why : "");
    }
}

/* the script's zoom command: -7..7, or 9 for reset (centre anchor) */
static void zoom_command(int a)
{
    const char *why = "";
    int r = a == 9 ? pmap_zoom_command(PI_CMD_ZOOM_RESET, 1, 0, 0, 0, &why)
                   : pmap_request_zoom(a, 0, 0, 0, &why);
    if (r < 0) {
        zoom_refused(why);
    }
}
#endif

/* the zoom fields of a show line while the map layer is drawn (extension M, draft D 13, A-6):
 * ` zoom L view CWxCH view_sha256 SHA`, the whole host view buffer's hash (as host_show hashes a
 * frame); --dump-presented writes view-NNNNN.bmp (24-bit) for those shows */
static void zoom_fields(char *buf, size_t cap)
{
    static const char hex[] = "0123456789abcdef";
    static uint8_t row[4u * 8192u];
    int32_t cw = 0;
    int32_t ch = 0;
    const uint32_t *v;
    Sha256 c;
    uint8_t d[32];
    uint8_t wh[8];
    char sha[65];
    int32_t x;
    int32_t y;
    int i;
    buf[0] = '\0';
    if (!pmap_active()) {
        if (present_modern_active() && hh_presented_dir != NULL && (v = hh_view(&cw, &ch)) != NULL && cw > 0 && ch > 0) {
            char path[700];                     /* MODERN-03c: the latest view with the Modern pack */
            snprintf(path, sizeof path, "%s\\view-modern.bmp", hh_presented_dir);
            (void)hh_write_bmp24(path, v, cw, ch);
        }
        return;
    }
    v = hh_view(&cw, &ch);
    if (v == NULL || cw < 1 || ch < 1 || cw > 8192) {
        return;
    }
    for (i = 0; i < 4; i++) {
        wh[i] = (uint8_t)((uint32_t)cw >> (8 * i));
        wh[4 + i] = (uint8_t)((uint32_t)ch >> (8 * i));
    }
    sha256_init(&c);
    sha256_update(&c, wh, 8u);
    for (y = 0; y < ch; y++) {
        const uint32_t *s = v + (size_t)y * (size_t)cw;
        for (x = 0; x < cw; x++) {
            row[4 * x] = (uint8_t)(s[x] & 0xFFu);
            row[4 * x + 1] = (uint8_t)((s[x] >> 8) & 0xFFu);
            row[4 * x + 2] = (uint8_t)((s[x] >> 16) & 0xFFu);
            row[4 * x + 3] = (uint8_t)(s[x] >> 24);
        }
        sha256_update(&c, row, 4u * (size_t)cw);
    }
    sha256_final(&c, d);
    for (i = 0; i < 32; i++) {
        sha[2 * i] = hex[d[i] >> 4];
        sha[2 * i + 1] = hex[d[i] & 15u];
    }
    sha[64] = '\0';
    snprintf(buf, cap, " zoom %d view %dx%d view_sha256 %s", pmap_level(), (int)cw, (int)ch, sha);
    if (hh_presented_dir != NULL) {
        char path[700];
        g_view_dumps++;
        snprintf(path, sizeof path, "%s\\view-%05u.bmp", hh_presented_dir, (unsigned)g_view_dumps);
        (void)hh_write_bmp24(path, v, cw, ch);
    }
}

/* every show of present/: its presented frame hash, told apart by present_show_reason() (D3, draft
 * A 7.3).  A CORE show while the Windows profile is visible carries the S1 relation: the Windows
 * frame (present_core_xrgb) is the RGB conversion of the virtual screen through the system
 * palette.  TICK and VIEW shows (the tick's damage; the view attached, the options, a switch)
 * name the visible profile and are not compared. */
/* extension D5eR (item 2): at every show while the DOS Customize questions are asked, the drawn boxes whose
 * highlight differs from the core's selection of their group (pdos_custom_stale, read at the show), by the visible
 * profile; written to presentation-diag.log as `custom_sync` */
static uint32_t g_cu_shows[2];
static uint32_t g_cu_stale[2];
static unsigned long long g_cu_first_us;

static void custom_check(void)
{
    int v = present_profile_visible() == PRESENT_PROFILE_WINDOWS ? 1 : 0;
    if (pdos_custom_phase() != PDOS_CU_ASK) {
        return;
    }
    g_cu_shows[v]++;
    if (pdos_custom_stale() > 0) {
        if (g_cu_stale[0] + g_cu_stale[1] == 0u) {
            g_cu_first_us = (unsigned long long)w16_clock_us();
        }
        g_cu_stale[v]++;
    }
}

/* ---- extension UX3 (begin): --presented 2's layout fields ----
 * ` layout SWxSH at OX,OY pixel AN/AD` after a show line (the visible frame's layout: present_view_layout) and
 * ` factors KXxKY` after a cursor line (present_pointer_factors at that issue); nothing under --presented 1 */
static int g_presented_level;

static void layout_fields(char *buf, size_t cap)
{
    const PresentLayout *L = g_presented_level >= 2 ? present_view_layout() : NULL;
    buf[0] = '\0';
    if (L != NULL) {
        snprintf(buf, cap, " layout %dx%d at %d,%d pixel %d/%d", (int)L->sw, (int)L->sh, (int)L->ox, (int)L->oy,
                 (int)L->an, (int)L->ad);
    }
}
/* ---- extension UX3 (end) ---- */

/* ---- extension D7o (begin; BRIEF-d7.md decision 16): <outdir>/scenes.log, with --presented while the DOS profile
 * is registered.  At each show whose scene state differs from the last line's, one line
 *   show N virtual_us U profile P depth D top ROW CLS READY rs E topn ROW CLS READY win W aown O
 * (N the show's index, as presented.log's; `top` the innermost scene row, `topn` the innermost row of a class other
 * than R; ROW 0 and CLS - when there is none; CLS N, R, A or W; READY 1 when the row's renderer has registered
 * itself, pdos_scene_is_ready; E 1 when `top` is an R row whose bound window is a re-skin element,
 * pdos_reskin_is_elem; W 1 when `topn` is a window row (a dialog template, or a bound window), 0 for a row that
 * spans its function only, such as ProcessCity's row 97 while no city screen is open; O 1 while a scene owner draws
 * the scene's DOS form on the A canvas with its own elements, pdos_news_on_a: D7i's newspaper over the play screen,
 * whose picture dialog's row 25 stays not ready), and at the end `end shows N lines L`.  tests/harness/features.py
 * --scenes reads it: the frame of a FEATURES row's reaching event is the DOS form unless `top` is an R row neither
 * ready nor re-skinned, or `topn` a window N row that is not ready and O is 0 (the A fallback).  Each increase of one of decision 8's counters (pdos_rows: unexplained, w_over_n,
 * font_unmapped, colour_nearest, prov_unknown), checked after each observer event (a listener after the profiles')
 * and at each show, gives one line
 *   count NAME N virtual_us U at event|show type T op O rep R stack ROW/CLS/READY,... [unexplained: sk K key H
 *   uop O rect L,T,R,B probe NAME rs S]
 * (T the ObsEvent type and O its draw op, 0 for none; R pdos_report_active; the stack from the bottom; the unexplained
 * fields from the shadow's last kept event), so that tests/harness/ext_p0.py can attribute each count by what showed.
 * A w_over_n line (a D7d follow-up, row 97) ends with ` in script S host H clean C`: S the script's w16-level input
 * events posted since C, the last show at which no window was over an N scene (pdos_compose_wover 0) and the w16
 * input queue was empty (w16_queue_input_count 0), so that the window over it was opened by input posted after C;
 * H the host-form lines (--host-input) applied since the previous w_over_n line or the run's start.  S > 0 with H 0
 * is the class "scripted w16 input": input no host event produced (ext_p0.py lists it apart).
 * Neither run.log, events.log nor presented.log changes (P0). */
#if CIV_OBSERVER
static FILE *g_scenes;
static char g_scene_last[160];
static uint32_t g_scene_lines;
static uint32_t g_scene_cnt[5];                 /* the counters' totals at the last check */
static const int g_scene_ids[5] = {PDOS_DIAG_UNEXPLAINED, PDOS_DIAG_W_OVER_N, PDOS_DIAG_FONT_UNMAPPED,
                                   PDOS_DIAG_COLOUR_NEAREST, PDOS_DIAG_PROV_UNKNOWN};

static char scene_cls(const PdosSceneRow *r)
{
    return r == NULL ? '-' : r->cls == PDOS_N ? 'N' : r->cls == PDOS_R ? 'R' : r->cls == PDOS_A ? 'A' : 'W';
}

static void scenes_counts(const char *at, int type, int op)
{
    int k;
    for (k = 0; k < 5; k++) {
        uint32_t n = pdos_diag_count(g_scene_ids[k]);
        char stack[256];
        size_t sl = 0u;
        int level;
        if (n == g_scene_cnt[k] || g_scenes == NULL) {
            continue;
        }
        stack[0] = '\0';
        for (level = 0; level < pdos_scene_depth() && sl + 16u < sizeof stack; level++) {
            const PdosSceneRow *r = pdos_scene_at(level);
            sl += (size_t)snprintf(stack + sl, sizeof stack - sl, "%s%u/%c/%d", level > 0 ? "," : "",
                                   r != NULL ? (unsigned)r->row : 0u, scene_cls(r),
                                   r != NULL ? pdos_scene_is_ready(r->row) : 0);
        }
        fprintf(g_scenes, "count %s %u virtual_us %llu at %s type %d op %d rep %d stack %s",
                pdos_diag_name(g_scene_ids[k]), (unsigned)(n - g_scene_cnt[k]), (unsigned long long)w16_clock_us(),
                at, type, op, pdos_report_active(), sl > 0u ? stack : "-");
        if (g_scene_ids[k] == PDOS_DIAG_UNEXPLAINED && pdos_shadow_unexplained_kept() > 0) {
            const PdosUnexplained *u = pdos_shadow_unexplained_at(pdos_shadow_unexplained_kept() - 1);
            fprintf(g_scenes, " sk %u key %04X uop %u rect %ld,%ld,%ld,%ld probe %s rs %u", (unsigned)u->kind,
                    (unsigned)u->key, (unsigned)u->op, (long)u->l, (long)u->t, (long)u->r, (long)u->b,
                    u->probe < OBS_NPROBES ? OBS_PROBES[u->probe].name : "-", (unsigned)u->rule_set);
        }
        if (g_scene_ids[k] == PDOS_DIAG_W_OVER_N) {
            fprintf(g_scenes, " in script %u host %u clean %llu", (unsigned)(g_in_script - g_in_script0),
                    (unsigned)(g_in_host - g_in_host0), (unsigned long long)g_in_clean_us);
            g_in_host0 = g_in_host;
        }
        fprintf(g_scenes, "\n");
        g_scene_cnt[k] = n;
    }
}

static void scenes_event(void *ctx, const ObsEvent *e)
{
    (void)ctx;
    scenes_counts("event", (int)e->type, e->type == OBS_DRAW && e->u.draw != NULL ? (int)e->u.draw->op : 0);
}

static void scenes_line(uint32_t index)
{
    char s[sizeof g_scene_last];
    const PdosSceneRow *t;
    const PdosSceneRow *n;
    uint16_t hwnd;
    int win;
    int level;
    if (g_scenes == NULL) {
        return;
    }
    t = pdos_scene_top();
    n = pdos_scene_top_non_r();
    hwnd = pdos_scene_depth() > 0 ? pdos_scene_hwnd_at(pdos_scene_depth() - 1) : 0u;
    win = 0;
    for (level = pdos_scene_depth() - 1; n != NULL && level >= 0; level--) {
        if (pdos_scene_at(level) == n) {
            win = n->dlg != 0u || pdos_scene_hwnd_at(level) != 0u;
            break;
        }
    }
    snprintf(s, sizeof s, "profile %s depth %d top %u %c %d rs %d topn %u %c %d win %d aown %d",
             present_profile_name(present_profile_visible()), pdos_scene_depth(), t != NULL ? (unsigned)t->row : 0u,
             scene_cls(t), t != NULL ? pdos_scene_is_ready(t->row) : 0,
             (t != NULL && t->cls == PDOS_R && hwnd != 0u) ? pdos_reskin_is_elem(hwnd) : 0,
             n != NULL ? (unsigned)n->row : 0u, scene_cls(n), n != NULL ? pdos_scene_is_ready(n->row) : 0, win,
             pdos_news_on_a());
    scenes_counts("show", 0, 0);
    if (pdos_compose_wover() == 0 && w16_queue_input_count() == 0u) {
        g_in_script0 = g_in_script;                 /* a clean show: nothing over an N scene, no input pending */
        g_in_clean_us = w16_clock_us();
    }
    if (strcmp(s, g_scene_last) != 0) {
        fprintf(g_scenes, "show %u virtual_us %llu %s\n", (unsigned)index, (unsigned long long)w16_clock_us(), s);
        memcpy(g_scene_last, s, sizeof s);
        g_scene_lines++;
    }
}

static void scenes_end(void)
{
    if (g_scenes != NULL) {
        fprintf(g_scenes, "end shows %u lines %u\n", (unsigned)hh_show_count, (unsigned)g_scene_lines);
        fclose(g_scenes);
        g_scenes = NULL;
    }
}
#endif
/* ---- extension D7o (end) ---- */
#if CIV_OBSERVER
/* ---- extension WL (docs/ext-WL-record.md): the facts tests/harness/ext_wl.py's input pairs are built from, as
 * presented.log lines `wl <what> us <virtual us> ...` written before a show line when they changed (only while
 * --windowless 1 or a windowless command is in the script; all frame coordinates, rectangles l t r b):
 *   wl arrange  showing S active A paused P canvas CW CH left L, the shown frame's layout (w h kx ky ox oy), each
 *               piece (on, src, dx, dy) with its window's client rectangle and visible rectangles (count, -1: the whole
 *               client), the bar and its visible rectangles, the floats (src, anchor, dx, dy) bottom to top (wl.h)
 *   wl bar      the map window's menu-bar titles (w16q_menu_bar)
 *   wl popup    the menu loop's depth and each open popup's frame and items (index, id, text with '_' for spaces,
 *               rectangle; w16q_menu_state, w16q_menu_item)
 *   wl windows  the other shown top-level windows (handle, window rectangle) with their shown BUTTON children (id,
 *               rectangle)
 *   wl view     the game's map view as the map layer last took it (pmap_view_current: the client's world origin xv, yv
 *               in world pixels, the columns and rows; the user's direction of 2026-10-18 about 06:20 UTC: the play map
 *               jumps by a World Map click and by a left click on the play map)
 * Read only (the observer's query API at the show, as the relation reads the screen); nothing else changes (P0). */
static char g_wl_seen[5][4096];

#define WL_PUT(...)                                                                                                    \
    do {                                                                                                               \
        if (n < sizeof t) {                                                                                            \
            int k_ = snprintf(t + n, sizeof t - n, __VA_ARGS__);                                                       \
            n += k_ > 0 ? (size_t)k_ : 0u;                                                                             \
        }                                                                                                              \
    } while (0)

static void wl_line(int k, const char *what, const char *text)
{
    if (strcmp(g_wl_seen[k], text) != 0) {
        snprintf(g_wl_seen[k], sizeof g_wl_seen[k], "%s", text);
        fprintf(g_presented, "wl %s us %llu%s\n", what, (unsigned long long)w16_clock_us(), text);
    }
}

static const char *wl_word(const char *s)
{
    static char w[W16Q_MENU_TEXT];
    size_t i;
    for (i = 0u; s[i] != '\0' && i + 1u < sizeof w; i++) {
        w[i] = (s[i] == ' ' || s[i] == '\t') ? '_' : s[i];
    }
    w[i] = '\0';
    return i == 0u ? "-" : w;
}

static void wl_facts(void)
{
    static char t[4096];
    size_t n = 0u;
    const PwlArr *a = pwl_arr();
    const PwlScene *sc = pwl_scene();
    const PresentLayout *L = present_view_layout();
    W16Rect bar;
    W16Rect items[16];
    W16qMenu m;
    uint16_t hm = 0u;
    uint16_t h;
    int i;
    int k;
    t[0] = '\0';
    WL_PUT(" showing %d active %d paused %d canvas %d %d left %d", present_windowless_showing(), (int)a->active,
           (int)a->paused, (int)a->cw, (int)a->ch, (int)a->left);
    if (L != NULL) {
        WL_PUT(" layout %d %d %d %d %d %d", (int)L->w, (int)L->h, (int)L->kx, (int)L->ky, (int)L->ox, (int)L->oy);
    }
    for (k = 0; k < PWL_PIECES; k++) {
        const PwlPiece *p = &a->p[k];
        const PwlWin *pw = &sc->win[k];
        WL_PUT(" piece %d %d %d %d %d %d %d %d client %d %d %d %d vis %d", k, (int)p->on, (int)p->src.l, (int)p->src.t,
               (int)p->src.r, (int)p->src.b, (int)p->dx, (int)p->dy, (int)pw->cr.l, (int)pw->cr.t, (int)pw->cr.r,
               (int)pw->cr.b, pw->nvis);
        for (i = 0; i < pw->nvis && i < PWL_RECTS; i++) {
            WL_PUT(" %d %d %d %d", (int)pw->vis[i].l, (int)pw->vis[i].t, (int)pw->vis[i].r, (int)pw->vis[i].b);
        }
    }
    /* extension WL2: the bar piece (at the canvas's top left) and S's inserted rows */
    WL_PUT(" barpiece %d %d %d %d %d %d %d sext %d %d", (int)a->p[PWL_B].on, (int)a->p[PWL_B].src.l,
           (int)a->p[PWL_B].src.t, (int)a->p[PWL_B].src.r, (int)a->p[PWL_B].src.b, (int)a->p[PWL_B].dx,
           (int)a->p[PWL_B].dy, (int)a->s_cut, (int)a->s_ext);
    WL_PUT(" bar %d %d %d %d vis %d", (int)sc->bar.l, (int)sc->bar.t, (int)sc->bar.r, (int)sc->bar.b, sc->nbarvis);
    for (i = 0; i < sc->nbarvis && i < PWL_RECTS; i++) {
        WL_PUT(" %d %d %d %d", (int)sc->barvis[i].l, (int)sc->barvis[i].t, (int)sc->barvis[i].r,
               (int)sc->barvis[i].b);
    }
    WL_PUT(" floats %d", a->nfloat);
    for (i = 0; i < a->nfloat && i < PWL_FLOATS; i++) {
        const PwlFloat *f = &a->f[i];
        WL_PUT(" %d %d %d %d %d %d %d", (int)f->src.l, (int)f->src.t, (int)f->src.r, (int)f->src.b, f->anchor,
               (int)f->dx, (int)f->dy);
    }
    wl_line(0, "arrange", t);
    n = 0u;
    t[0] = '\0';
    if (sc->win[PWL_M].ok) {
        int nt = w16q_menu_bar(sc->win[PWL_M].hwnd, &hm, &bar, items, 16);
        WL_PUT(" n %d", nt);
        for (i = 0; i < nt && i < 16; i++) {
            WL_PUT(" %d %d %d %d", (int)items[i].l, (int)items[i].t, (int)items[i].r, (int)items[i].b);
        }
    }
    wl_line(1, "bar", t);
    n = 0u;
    t[0] = '\0';
    if (w16q_menu_state(&m)) {
        WL_PUT(" depth %d", (int)m.depth);
        for (k = 1; k <= m.depth && k < W16Q_MENU_LEVELS; k++) {
            WL_PUT(" level %d frame %d %d %d %d n %d", k, (int)m.lv[k].frame.l, (int)m.lv[k].frame.t,
                   (int)m.lv[k].frame.r, (int)m.lv[k].frame.b, (int)m.lv[k].n);
            for (i = 0; i < m.lv[k].n; i++) {
                W16qMenuItem it;
                if (w16q_menu_item(m.lv[k].hmenu, i, &it) && it.has_rect) {
                    WL_PUT(" item %d %u %s %d %d %d %d", i, (unsigned)it.id, wl_word(it.text), (int)it.rect.l,
                           (int)it.rect.t, (int)it.rect.r, (int)it.rect.b);
                }
            }
        }
    }
    wl_line(2, "popup", t);
    n = 0u;
    t[0] = '\0';
    for (h = w16q_wnd_first(w16q_desktop()); h != 0u; h = w16q_wnd_next(h)) {
        W16qWnd w;
        uint16_t c;
        if ((sc->win[PWL_M].ok && h == sc->win[PWL_M].hwnd) || (sc->win[PWL_W].ok && h == sc->win[PWL_W].hwnd) ||
            (sc->win[PWL_S].ok && h == sc->win[PWL_S].hwnd) || !w16q_wnd(h, &w) || !w.shown) {
            continue;
        }
        WL_PUT(" win %u %d %d %d %d", (unsigned)h, (int)w.wr.l, (int)w.wr.t, (int)w.wr.r, (int)w.wr.b);
        for (c = w16q_wnd_first(h); c != 0u; c = w16q_wnd_next(c)) {
            W16qWnd cw;
            W16qBtn b;
            if (w16q_btn(c, &b) && w16q_wnd(c, &cw) && cw.shown) {
                WL_PUT(" button %u %d %d %d %d", (unsigned)cw.id, (int)cw.wr.l, (int)cw.wr.t, (int)cw.wr.r,
                       (int)cw.wr.b);
            }
        }
    }
    wl_line(3, "windows", t);
    n = 0u;
    t[0] = '\0';
    {
        const PmapView *v = pmap_view_current();
        WL_PUT(" xv %d yv %d cols %d rows %d gen %u", (int)v->xv, (int)v->yv, (int)v->cols, (int)v->rows,
               v->gen != 0u ? 1u : 0u);
    }
    wl_line(4, "view", t);
}
#undef WL_PUT
/* ---- end of extension WL ---- */
#endif

static void shown(uint32_t index, const char *sha, int32_t w, int32_t h)
{
    int reason = present_show_reason();
    char zoom[280];
    size_t zl;
    int wl = present_windowless_showing();     /* extension WL: the shown frame is the windowless canvas */
#if CIV_OBSERVER
    if (g_presented != NULL && g_wl_used) {
        wl_facts();                            /* extension WL: before the show line */
    }
#endif
#if CIV_OBSERVER
    scenes_line(index);                             /* extension D7o: the scene state at this show */
#endif
    custom_check();
    zoom_fields(zoom, sizeof zoom);
    zl = strlen(zoom);
    layout_fields(zoom + zl, sizeof zoom - zl);   /* extension UX3: after the zoom fields */
    if (wl) {
        /* extension WL: the canvas against its definition (wl.h pwl_check), after the other fields */
        uint32_t bad = pwl_check(present_shown_frame());
        zl = strlen(zoom);
        snprintf(zoom + zl, sizeof zoom - zl, " wl %dx%d%s", (int)w, (int)h, bad != 0u ? " wl MISMATCH" : "");
        if (bad != 0u) {
            g_wl_mismatch++;
        }
    }
    if (reason == PRESENT_SHOW_CORE) {
        const PresentFrame *f = present_core_xrgb();
        const uint8_t *scr = w16_screen();
        const uint8_t *rgb = w16_system_rgb();
        /* extension WL: the Windows frame's relation holds whatever the canvas's size */
        int ok = f->w == W16_SCREEN_W && f->h == W16_SCREEN_H && (wl || (w == f->w && h == f->h));
        uint32_t i;
        if (present_profile_visible() == PRESENT_PROFILE_WINDOWS) {
            for (i = 0; ok && i < (uint32_t)f->w * (uint32_t)f->h; i++) {
                const uint8_t *c = rgb + 3u * scr[i];
                ok = f->px[i] == (((uint32_t)c[0] << 16) | ((uint32_t)c[1] << 8) | c[2]);
                /* ---- extension MZW: the World Map's patch at -1 and +1 replaces these pixels by design ---- */
                if (!ok && f->w > 0) {
                    ok = pmap_smrect_owns((int32_t)(i % (uint32_t)f->w), (int32_t)(i / (uint32_t)f->w));
                }
                /* ---- end of extension MZW ---- */
            }
            if (!ok) {
                g_present_mismatch++;
            }
        } else {
            ok = 1;
        }
        if (g_presented != NULL) {
            fprintf(g_presented, "presented %u core_frame %u virtual_us %llu w %d h %d sha256 %s%s%s\n",
                    (unsigned)index, (unsigned)(hh_frame_count + 1u),
                    (unsigned long long)w16_clock_us(), (int)w, (int)h, sha,
                    ok ? "" : " relation MISMATCH", zoom);
        }
        return;
    }
    if (reason == PRESENT_SHOW_TICK) {
        g_tick_shows++;
    }
    if (g_presented != NULL) {
        fprintf(g_presented, "presented %u %s virtual_us %llu profile %s w %d h %d sha256 %s%s\n",
                (unsigned)index, reason == PRESENT_SHOW_TICK ? "tick" : "view",
                (unsigned long long)w16_clock_us(), present_profile_name(present_profile_visible()),
                (int)w, (int)h, sha, zoom);
    }
}

/* each cursor the presentation issues (draft A 7.3, 8.5) */
static void cursor_line(const char *desc)
{
    if (g_presented != NULL) {
        char fac[48];
        fac[0] = '\0';
        if (g_presented_level >= 2) {               /* extension UX3 */
            int kx = 1;
            int ky = 1;
            present_pointer_factors(&kx, &ky);
            snprintf(fac, sizeof fac, " factors %dx%d", kx, ky);
        }
        fprintf(g_presented, "cursor virtual_us %llu %s%s\n", (unsigned long long)w16_clock_us(), desc, fac);
    }
}

/* ---- the DOS asset store (extension D2; ext-d1-draft-E.md E.3.4) ------------------------------ */
/* --dos-data: the store is activated once, before vm_init, from the DOS source (read only); the
 * result goes to <outdir>/dos-assets.log only, never to run.log, events.log, presented.log or the
 * summary line, which G-1 and the P0 runner compare */
static void dos_activate(const HhOptions *o)
{
    char path[1100];
    FILE *f;
    int i, st, decoded = 0;
    int src;
    {   /* tests: CIV_HARNESS_GMOD=<zip> activates that graphics mod (gmod.h) before the DOS store, with what it
         * holds and its notes on stderr */
        const char *gm = getenv("CIV_HARNESS_GMOD");
        if (gm != NULL && gm[0] != '\0') {
            FILE *zf = fopen(gm, "rb");
            static uint8_t zip[16u << 20];
            size_t zn = zf != NULL ? fread(zip, 1, sizeof zip, zf) : 0;
            char err[300] = "";
            char what[600] = "";
            Gmod *m = (Gmod *)host_alloc(sizeof *m);
            if (zf != NULL) {
                fclose(zf);
            }
            gmod_init(m);
            if (zn == 0 || gmod_add_zip(m, zip, (uint32_t)zn, err, sizeof err) != 0 ||
                gmod_finish(m, err, sizeof err) != 0) {
                fprintf(stderr, "harness: graphics mod refused: %s\n", err);
                host_free(m);
            } else {
                gmod_describe(m, what, sizeof what);
                fprintf(stderr, "harness: graphics mod: %s\n", what);
                gmod_activate(m);
            }
        }
    }
    src = hh_set_dos_source(o->dos_data);
    hh_dos_inject(NULL, 0);
    for (i = 0; i < o->ndos_inject; i++) {
        hh_dos_inject(o->dos_inject[i].name, o->dos_inject[i].kind);
    }
    st = pdos_assets_open();
    if (st == PDOS_OK) {
        for (i = 0; i < PDOS_F_COUNT; i++) {
            decoded += (pdos_pins[i].kind == PDOS_K_PIC || pdos_pins[i].kind == PDOS_K_PAL) &&
                       pdos_pins[i].use == PDOS_USE_REQ;
        }
    }
    snprintf(path, sizeof path, "%s\\dos-assets.log", o->outdir);
    f = fopen(path, "w");
    if (f != NULL) {
        const PdosShapeStore *s = pdos_shapes_store();
        fprintf(f, "dos_assets status %d files %u decoded %d shapes %u source %s%s\n", st,
                st == PDOS_OK ? (unsigned)PDOS_REQ_COUNT : 0u, decoded,
                s != NULL ? (unsigned)s->filled : 0u, host_dos_where(),
                src != 0 ? " (not a folder or a ZIP with CIV.EXE)" : "");
        fprintf(f, "failed_file %s\n", pdos_assets_failed_file() >= 0
                                           ? pdos_pins[pdos_assets_failed_file()].name : "-");
        fprintf(f, "message %s\n", pdos_assets_message());
        fclose(f);
    }
    if (getenv("CIV_HARNESS_GMOD") != NULL) {
        fprintf(stderr, "harness: graphics mod notes: [%s]\n", gmod_notes());
    }
}

/* ---- extension BS (BRIEF-bs.md 5.2) (begin) ---- */
/* --bs-check 1, --bs-mirror 1: the Windows Birth's store (pbs_assets.h) from the run directory (the
 * data directory is set), once before the core starts; the result goes to <outdir>/bs-assets.log only
 * (sizes, colour counts and source files; never a pixel, a colour or a text byte).  0, or -1 when the
 * store is refused. */
static int bs_activate(const HhOptions *o)
{
    char path[1100];
    FILE *f;
    int i;
    int st = pbs_assets_open();
    snprintf(path, sizeof path, "%s\\bs-assets.log", o->outdir);
    f = fopen(path, "w");
    if (f != NULL) {
        fprintf(f, "bs_assets status %s message %s\n", pbs_status_name(st), pbs_assets_message());
        for (i = 0; st == PBS_OK && i < PBS_PICS; i++) {
            const PbsPic *p = pbs_pic((int16_t)(PBS_PIC_FIRST + i));
            fprintf(f, "bs_assets pic %d file CivData%d.rsc %ux%u colours %u min_code %u\n",
                    PBS_PIC_FIRST + i, pbs_assets_file_of((int16_t)(PBS_PIC_FIRST + i)), p->w, p->h,
                    p->ncolors, p->min_code);
        }
        if (st == PBS_OK) {
            fprintf(f, "bs_assets texts file CivData%d.rsc count %u\n", pbs_assets_file_of(PBS_STR_LIST),
                    (unsigned)pbs_text_count());
        }
        fclose(f);
    }
    return st == PBS_OK ? 0 : -1;
}
/* ---- extension BS (end) ---- */

/* ---- MODERN-37 (begin): the hidden profiles' sources (--amiga-data, --atari-data, --snes-data) ----
 * Read only, as civ64 reads them (win64/civ64_main.c asset_open, amiga_read, snes_image): a folder, or a ZIP read in
 * memory whose files are those in the folder of its anchor file (game, GAME.PRG); the SNES image a file or the first
 * pinned .sfc/.smc entry of a ZIP.  Opened once before the observer registers the profiles and kept for the run; the
 * result goes to <outdir>/hidden-assets.log only (never run.log, events.log or presented.log). */
#if CIV_OBSERVER
typedef struct HiddenSource {
    const char *dir;                /* the folder, or the ZIP's path (its reads then fail when it was refused) */
    uint8_t *zip_data;              /* a ZIP's bytes (malloc), NULL for a folder */
    ZipArchive zip;
    char prefix[ZIP_MAX_NAME + 1u]; /* the anchor's folder in the ZIP, with its '/' */
} HiddenSource;
static HiddenSource g_hid_amiga;
static HiddenSource g_hid_atari;

/* the file at path whole (at most max bytes): its bytes (malloc) and *n, or NULL */
static uint8_t *hidden_whole(const char *path, uint32_t max, uint32_t *n)
{
    FILE *f = fopen(path, "rb");
    uint8_t *b = NULL;
    long size;
    *n = 0u;
    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 0 && (unsigned long)size <= max && fseek(f, 0, SEEK_SET) == 0) {
        b = (uint8_t *)malloc((size_t)size);
        if (b != NULL && fread(b, 1u, (size_t)size, f) != (size_t)size) {
            free(b);
            b = NULL;
        }
        if (b != NULL) {
            *n = (uint32_t)size;
        }
    }
    fclose(f);
    return b;
}

static int hidden_tail(const char *p, const char *tail)
{
    size_t n = strlen(p);
    size_t t = strlen(tail);
    return n > t && _stricmp(p + n - t, tail) == 0;
}

/* path: a folder, or a ZIP holding anchor: 0, or -1 */
static int hidden_open(HiddenSource *s, const char *path, const char *anchor)
{
    char zerr[600];
    size_t prefix = 0u;
    uint32_t n = 0u;
    int e;
    memset(s, 0, sizeof *s);
    s->dir = path;
    if (!hidden_tail(path, ".zip")) {
        return 0;
    }
    s->zip_data = hidden_whole(path, ZIP_MAX_TOTAL_SIZE, &n);
    if (s->zip_data == NULL || zip_open(&s->zip, s->zip_data, n, zerr, sizeof zerr) != 0) {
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

/* PamigaRead / PatariRead: the file's size (buf NULL) or its bytes into buf; -1 when absent or too large */
static int hidden_read(void *ctx, const char *name, uint8_t *buf, uint32_t capacity)
{
    const HiddenSource *s = (const HiddenSource *)ctx;
    size_t len = strlen(name);
    if (s->zip_data != NULL) {
        char full[ZIP_MAX_NAME + 1u];
        char zerr[600];
        size_t a = strlen(s->prefix);
        uint32_t u;
        int e;
        if (a + len > ZIP_MAX_NAME) {
            return -1;
        }
        memcpy(full, s->prefix, a);
        memcpy(full + a, name, len + 1u);
        e = zip_find(&s->zip, full);
        if (e < 0 || s->zip.entries[e].is_dir) {
            return -1;
        }
        u = s->zip.entries[e].usize;
        if (u == 0u || u > AMIGA_RESOURCE_MAX) {
            return -1;
        }
        if (buf == NULL) {
            return (int)u;
        }
        return u <= capacity && zip_extract(&s->zip, (uint32_t)e, buf, zerr, sizeof zerr) == 0 ? (int)u : -1;
    }
    {
        char path[1400];
        size_t i;
        size_t n = strlen(s->dir);
        FILE *f;
        long size;
        int result = -1;
        if (n == 0u || n + len + 2u > sizeof path) {
            return -1;
        }
        memcpy(path, s->dir, n);
        path[n++] = '\\';
        for (i = 0; i <= len; i++) {
            path[n + i] = name[i] == '/' ? '\\' : name[i];
        }
        f = fopen(path, "rb");
        if (f == NULL) {
            return -1;
        }
        if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 0 && (unsigned long)size <= AMIGA_RESOURCE_MAX) {
            if (buf == NULL) {
                result = (int)size;
            } else if ((unsigned long)size <= capacity && fseek(f, 0, SEEK_SET) == 0 &&
                       fread(buf, 1u, (size_t)size, f) == (size_t)size) {
                result = (int)size;
            }
        }
        fclose(f);
        return result;
    }
}

/* the SNES image at path (a file, or the first pinned .sfc/.smc entry of a ZIP) into psnes_gfx_open: 0, or -1 */
static int hidden_snes(const char *path)
{
    const uint32_t max = 16u * 1024u * 1024u;
    uint32_t n = 0u;
    uint32_t e;
    uint8_t *b;
    int st = -1;
    if (!hidden_tail(path, ".zip")) {
        b = hidden_whole(path, max, &n);
        st = b != NULL ? psnes_gfx_open(b, n) : -1;
        free(b);
        return st;
    }
    b = hidden_whole(path, ZIP_MAX_TOTAL_SIZE, &n);
    if (b != NULL) {
        ZipArchive z;
        char zerr[600];
        if (zip_open(&z, b, n, zerr, sizeof zerr) == 0) {
            for (e = 0u; e < z.count && st != 0; e++) {
                const ZipEntry *ze = &z.entries[e];
                uint8_t *rom;
                if (ze->is_dir || !(hidden_tail(ze->name, ".sfc") || hidden_tail(ze->name, ".smc")) ||
                    ze->usize == 0u || ze->usize > max) {
                    continue;
                }
                rom = (uint8_t *)malloc(ze->usize);
                if (rom != NULL && zip_extract(&z, e, rom, zerr, sizeof zerr) == 0) {
                    st = psnes_gfx_open(rom, ze->usize);
                }
                free(rom);
            }
            zip_close(&z);
        }
        free(b);
    }
    return st;
}

/* before obs_init: the given sources opened (their profiles then registered, hidden) and --hidden-skip applied */
static void hidden_activate(const HhOptions *o)
{
    char path[1100];
    FILE *f;
    if (o->amiga_data != NULL && hidden_open(&g_hid_amiga, o->amiga_data, "game") == 0) {
        (void)pamiga_open(hidden_read, &g_hid_amiga);
    }
    if (o->atari_data != NULL && hidden_open(&g_hid_atari, o->atari_data, "game.prg") == 0) {
        (void)patari_open(hidden_read, &g_hid_atari);
    }
    if (o->snes_data != NULL) {
        (void)hidden_snes(o->snes_data);
    }
    if (o->hidden_skip != 0) {
        present_test_hidden_skip(o->hidden_skip);
    }
    if (o->amiga_data == NULL && o->atari_data == NULL && o->snes_data == NULL && o->hidden_skip == 0) {
        return;
    }
    snprintf(path, sizeof path, "%s\\hidden-assets.log", o->outdir);
    f = fopen(path, "w");
    if (f != NULL) {
        fprintf(f, "hidden amiga %s atarist %s snes %s skip %d\n",
                o->amiga_data == NULL ? "-" : pamiga_profile.available(NULL) ? "available" : "refused",
                o->atari_data == NULL ? "-" : patari_profile.available(NULL) ? "available" : "refused",
                o->snes_data == NULL ? "-" : psnes_profile.available(NULL) ? "available" : "refused",
                o->hidden_skip);
        if (o->amiga_data != NULL && !pamiga_profile.available(NULL)) {
            fprintf(f, "amiga message %s\n", pamiga_message());
        }
        if (o->atari_data != NULL && !patari_profile.available(NULL)) {
            fprintf(f, "atarist message %s\n", patari_message());
        }
        fclose(f);
    }
}

/* at the run's end: the probes the skip did not deliver (hidden-assets.log's last line) */
static void hidden_finish(const HhOptions *o)
{
    char path[1100];
    FILE *f;
    if (o->amiga_data == NULL && o->atari_data == NULL && o->snes_data == NULL && o->hidden_skip == 0) {
        return;
    }
    snprintf(path, sizeof path, "%s\\hidden-assets.log", o->outdir);
    f = fopen(path, "a");
    if (f != NULL) {
        fprintf(f, "skipped %llu sites %llu\n", (unsigned long long)present_test_hidden_skipped(),
                (unsigned long long)present_test_hidden_skipped_at());     /* MODERN-39: g_hid_at's among them */
        fclose(f);
    }
}
#endif
/* ---- MODERN-37 (end) ---- */

/* ---- the observer (extension D3a; ext-d1-draft-A.md 4.1, 6.3) --------------------------------
 * <outdir>/observer-probes.log: each probe of OBS_PROBES[] with its phases and hit counts, then the
 * events delivered by type; <outdir>/presentation-diag.log: the observer's diagnostics (w16q_diag).
 * Neither is run.log, events.log or presented.log, which G-1 and the P0 runner compare. */
#if CIV_OBSERVER
static void obs_write_logs(const HhOptions *o)
{
    char path[1100];
    FILE *f;
    uint16_t i;
    snprintf(path, sizeof path, "%s\\observer-probes.log", o->outdir);
    f = fopen(path, "w");
    if (f != NULL) {
        fprintf(f, "observer probes %u installed %u callsites %u\n", (unsigned)OBS_NPROBES,
                (unsigned)vm_probe_count(), (unsigned)OBS_NCALLSITES);
        for (i = 0u; i < (uint16_t)OBS_NPROBES; i++) {
            uint64_t en = 0u;
            uint64_t ex = 0u;
            const ObsProbeRow *p = &OBS_PROBES[i];
            obs_probe_hits(i, &en, &ex);
            fprintf(f, "probe %04X:%04X %s phases %s%s%s enter %llu exit %llu\n",
                    (unsigned)(p->addr >> 16), (unsigned)(p->addr & 0xFFFFu), p->name,
                    (p->phases & OBS_ENTER) ? "E" : "",
                    (p->phases & (OBS_ENTER | OBS_EXIT)) == (OBS_ENTER | OBS_EXIT) ? "," : "",
                    (p->phases & OBS_EXIT) ? "X" : "", (unsigned long long)en,
                    (unsigned long long)ex);
        }
        for (i = 1u; i < (uint16_t)OBS_EVENT_TYPES; i++) {
            fprintf(f, "events %u %llu\n", (unsigned)i, (unsigned long long)obs_event_count(i));
        }
        fclose(f);
    }
    snprintf(path, sizeof path, "%s\\presentation-diag.log", o->outdir);
    f = fopen(path, "w");
    if (f != NULL) {
        const W16qDiag *d = w16q_diag();
        uint32_t k;
        uint32_t n = d->nlast < W16Q_DIAG_LAST ? d->nlast : W16Q_DIAG_LAST;
        fprintf(f, "bad_reads %u bad_handles %u forbidden %u dropped %u rgn_overflows %u "
                   "records %u\n",
                (unsigned)d->bad_reads, (unsigned)d->bad_handles, (unsigned)d->forbidden,
                (unsigned)d->dropped, (unsigned)d->rgn_overflows, (unsigned)d->nlast);
        for (k = 0u; k < n; k++) {
            fprintf(f, "last %08X probe %u\n", (unsigned)d->last[k].p, (unsigned)d->last[k].probe);
        }
        fprintf(f, "pdos");                    /* the DOS store's accessor diagnostics (D3) */
        for (k = 0u; k < (uint32_t)PDOS_DIAG_COUNT; k++) {
            fprintf(f, " %s %u", pdos_diag_name((int)k), (unsigned)pdos_diag_count((int)k));
        }
        fprintf(f, "\n");
        /* extension D5f (BRIEF-d5.md decision 8): the gate's counters by the scene row on top of the stack,
           each nonzero one as r<row>.<counter> <n> (row 65535: no row on the stack) */
        fprintf(f, "pdos_rows");
        for (k = 0u; k < (uint32_t)pdos_diag_rows(); k++) {
            uint32_t c[PDOS_DR_COUNT];
            uint16_t row = pdos_diag_row_at((int)k, c);
            int kc;
            for (kc = 0; kc < PDOS_DR_COUNT; kc++) {
                if (c[kc] != 0u) {
                    fprintf(f, " r%u.%s %u", (unsigned)row, pdos_diag_row_name(kc), (unsigned)c[kc]);
                }
            }
        }
        fprintf(f, "\n");
        fprintf(f, "custom_sync shows_dos %u stale_dos %u shows_windows %u stale_windows %u first_us %llu\n",
                (unsigned)g_cu_shows[0], (unsigned)g_cu_stale[0], (unsigned)g_cu_shows[1],
                (unsigned)g_cu_stale[1], g_cu_first_us);   /* extension D5eR */
        fprintf(f, "%s\n", pmap_diag());       /* the map layer's diagnostics (extension M) */
        fprintf(f, "%s\n", pdos_replay_diag_line());   /* the logical replay's (extension D6b) */
        fprintf(f, "%s\n", pdos_report_diag_line());   /* the O14 reports and the return (extension D7a) */
        fprintf(f, "%s\n", pdos_palace_diag_line());   /* the palace (extension D7j) */
        fprintf(f, "%s\n", pdos_leader_diag_line());   /* the leader screen (extension D7k) */
        fprintf(f, "%s\n", pdos_city_diag_line());     /* the DOS city screen, its self-check (extension D7d) */
        fprintf(f, "%s\n", pdos_space_diag_line());    /* the spaceship screen (extension D7l) */
        fprintf(f, "%s\n", pdos_cityview_diag_line()); /* the city view, the founding, the animations (D7e) */
        fprintf(f, "%s\n", pdos_rdlg_diag_line());     /* the DOS list, entry, production, buy, stack boxes (D7f) */
        fprintf(f, "%s\n", pdos_aplay_diag_line());    /* the play elements, the nuclear explosion (D7n) */
        fprintf(f, "%s\n", pdos_pedia_diag_line());    /* the DOS Civilopedia (D7h) */
        fprintf(f, "%s\n", pdos_news_diag_line());     /* the newspaper, cabinet, discoveries, quiz (D7i) */
        fprintf(f, "%s\n", g_bsdiag[0] != '\0' ? g_bsdiag : pbs_view_diag());   /* extension BS3 */
        fprintf(f, "%s\n", pdos_reskin_diag());   /* the menu bar's and the A boxes' places (extension D6f) */
        fprintf(f, "%s\n", pdos_reskin_diag2());  /* the A box's section and DOS place (extension D6fSd) */
        fclose(f);
    }
}
#endif

static void dos_release(void)
{
    pdos_assets_close();
    hh_dos_inject(NULL, 0);
    (void)hh_set_dos_source(NULL);
}

/* ---- the run ---------------------------------------------------------------------------------- */
/* an error after the run log was opened: closes it, frees `data` and the script */
static int run_error(uint8_t *data)
{
    dos_release();
    if (g_evlog != NULL) {
        fclose(g_evlog);
        g_evlog = NULL;
    }
    w16_trace_fn = NULL;
    hh_trace_fn = NULL;
    free(g_hold);
    g_hold = NULL;
    free(data);
    free(g_events);
    g_events = NULL;
    g_nevents = 0u;
    free(g_cmds);
    g_cmds = NULL;
    g_ncmds = 0u;
    if (g_profiles != NULL) {
        fclose(g_profiles);
        g_profiles = NULL;
    }
    if (g_presented != NULL) {
        fclose(g_presented);
        g_presented = NULL;
    }
#if CIV_OBSERVER
    scenes_end();                                   /* extension D7o */
#endif
    hh_show_fn = NULL;
    hh_presented_dir = NULL;
    hh_cursor_fn = NULL;
    present_set_hooks(NULL);
#if CIV_OBSERVER
    host_input_end();
    timeline_end();
    bs_end();                              /* extension BS */
#endif
    if (g_log != NULL) {
        fprintf(g_log, "result ERROR (see the harness's standard error)\n");
        fclose(g_log);
        g_log = NULL;
    }
    return -1;
}

/* ---- MODERN-02b: --dump-prov (present/pmod.h) ---------------------------------------------------- */
static FILE *g_provlog;
static const char *g_prov_prefix;
static uint32_t g_prov_dumps;

/* MODERN-04: --review-sheet FILE.png, the contact sheet of the views at the provdump lines (in order, 4 a row,
 * each fitted into REVIEW_W x REVIEW_H by a box filter), written at the end with png_encode */
#define REVIEW_W 480
#define REVIEW_H 360
#define REVIEW_MAX 48
static uint32_t *g_review[REVIEW_MAX];
static int g_nreview;

static void review_add(const uint32_t *v, int32_t cw, int32_t ch)
{
    uint32_t *t;
    int32_t x;
    int32_t y;
    double s;
    int32_t tw;
    int32_t th;
    if (g_opt->review_sheet == NULL || g_nreview >= REVIEW_MAX || v == NULL || cw <= 0 || ch <= 0) {
        return;
    }
    s = (double)REVIEW_W / (double)cw < (double)REVIEW_H / (double)ch ? (double)REVIEW_W / (double)cw
                                                                      : (double)REVIEW_H / (double)ch;
    tw = (int32_t)(cw * s);
    th = (int32_t)(ch * s);
    t = (uint32_t *)host_alloc((size_t)REVIEW_W * REVIEW_H * sizeof(uint32_t));
    for (y = 0; y < th; y++) {
        int32_t y0 = (int32_t)(y / s);
        int32_t y1 = (int32_t)((y + 1) / s);
        for (x = 0; x < tw; x++) {
            int32_t x0 = (int32_t)(x / s);
            int32_t x1 = (int32_t)((x + 1) / s);
            uint64_t r = 0u;
            uint64_t g = 0u;
            uint64_t b = 0u;
            uint64_t n = 0u;
            int32_t yy;
            int32_t xx;
            for (yy = y0; yy < (y1 > y0 ? y1 : y0 + 1) && yy < ch; yy++) {
                for (xx = x0; xx < (x1 > x0 ? x1 : x0 + 1) && xx < cw; xx++) {
                    uint32_t c = v[(size_t)yy * (size_t)cw + (size_t)xx];
                    r += (c >> 16) & 255u;
                    g += (c >> 8) & 255u;
                    b += c & 255u;
                    n++;
                }
            }
            if (n != 0u) {
                t[(size_t)y * REVIEW_W + (size_t)x] = (uint32_t)(r / n) << 16 | (uint32_t)(g / n) << 8 | (uint32_t)(b / n);
            }
        }
    }
    g_review[g_nreview++] = t;
}

static void review_write(void)
{
    int cols = g_nreview < 4 ? g_nreview : 4;
    int rows = (g_nreview + 3) / 4;
    int32_t sw = cols * (REVIEW_W + 8) + 8;
    int32_t sh = rows * (REVIEW_H + 8) + 8;
    uint32_t *sheet;
    uint8_t *png;
    size_t n = 0u;
    int i;
    if (g_opt->review_sheet == NULL || g_nreview == 0) {
        return;
    }
    sheet = (uint32_t *)host_alloc((size_t)sw * (size_t)sh * sizeof(uint32_t));
    for (i = 0; i < sw * sh; i++) {
        sheet[i] = 0x303030u;
    }
    for (i = 0; i < g_nreview; i++) {
        int32_t ox = 8 + (i % 4) * (REVIEW_W + 8);
        int32_t oy = 8 + (i / 4) * (REVIEW_H + 8);
        int32_t y;
        for (y = 0; y < REVIEW_H; y++) {
            memcpy(sheet + (size_t)(oy + y) * (size_t)sw + (size_t)ox, g_review[i] + (size_t)y * REVIEW_W,
                   REVIEW_W * sizeof(uint32_t));
        }
        host_free(g_review[i]);
        g_review[i] = NULL;
    }
    png = png_encode(sheet, sw, sh, 0, &n);
    if (png != NULL) {
        FILE *f = fopen(g_opt->review_sheet, "wb");
        if (f != NULL) {
            (void)fwrite(png, 1u, n, f);
            fclose(f);
        }
        host_free(png);
    }
    host_free(sheet);
    g_nreview = 0;
}

static double pct(uint64_t a, uint64_t b)
{
    return b != 0u ? 100.0 * (double)a / (double)b : 0.0;
}

#if !CIV_OBSERVER
/* without the observer there are no planes (MODERN-02b): the view's tile of --review-sheet only */
static void prov_dump(const char *name)
{
    int32_t vw = 0;
    int32_t vh = 0;
    const uint32_t *view;
    (void)name;
    present_flush_modern();                   /* MODERN-18: a deferred pass ended first */
    view = hh_view(&vw, &vh);
    if (view != NULL && vw > 0 && vh > 0) {
        review_add(view, vw, vh);
    }
}
#else
/* the kinds image of the screen and the counts of the map client's visible part (the screen without a map) */
static void prov_dump(const char *name)
{
    char line[1024];
    char path[1100];
    const PmapView *v = pmap_view_current();
    const PmodProbeStats *ps = pmod_probe_stats();
    PmodRegionStats sum;
    PresentRect all;
    W16qRgn rg;
    int32_t cx = 0;
    int32_t cy = 0;
    int32_t sw = 0;
    int32_t sh = 0;
    int32_t kw = 0;
    int32_t kh = 0;
    uint32_t *img;
    uint64_t ver = 0u;
    int map = 0;
    int i;
    int k;
    present_flush_modern();                   /* MODERN-18: a deferred pass ended first */
    if (g_prov_prefix == NULL) {
        int32_t vw = 0;
        int32_t vh = 0;
        review_add(hh_view(&vw, &vh), vw, vh);  /* MODERN-04: the sheet without the kinds images */
        return;
    }
    g_prov_dumps++;
    (void)w16q_screen(&sw, &sh);
    all.l = 0;
    all.t = 0;
    all.r = sw;
    all.b = sh;
    memset(&sum, 0, sizeof sum);
    memset(&rg, 0, sizeof rg);
    if (v != NULL && v->hwnd != 0u && w16q_wnd_client_vis(v->hwnd, &cx, &cy, &rg) == 0 && rg.n > 0) {
        map = 1;
        for (i = 0; i < rg.n; i++) {
            PmodRegionStats st;
            PresentRect r;
            r.l = rg.r[i].l;
            r.t = rg.r[i].t;
            r.r = rg.r[i].r;
            r.b = rg.r[i].b;
            if (pmod_region_stats(&r, &st) == 0) {
                sum.total += st.total;
                for (k = 0; k < PMOD_K_COUNT; k++) {
                    sum.kind[k] += st.kind[k];
                    sum.verified[k] += st.verified[k];
                }
            }
        }
    } else {
        (void)pmod_region_stats(&all, &sum);
    }
    for (k = 1; k < PMOD_K_COUNT; k++) {
        ver += sum.verified[k];
    }
    snprintf(line, sizeof line,
             "HARNESS_PROV %s us %llu region %s pixels %u none %u pic %u/%u tile %u/%u glyph %u material %u/%u "
             "chrome %u other %u verified_tile_pic %.2f%% verified %.2f%% fallback %.2f%% squares %u "
             "verified_squares %.2f%% | pictures %u tiles %u "
             "probes pic %u tile %u overlay %u composite %u port %u fill %u subst %u recolour %u refused %u full %u/%u",
             name, (unsigned long long)w16_clock_us(), map ? "map" : "screen", (unsigned)sum.total,
             (unsigned)sum.kind[PMOD_K_NONE], (unsigned)sum.kind[PMOD_K_PIC], (unsigned)sum.verified[PMOD_K_PIC],
             (unsigned)sum.kind[PMOD_K_TILE], (unsigned)sum.verified[PMOD_K_TILE], (unsigned)sum.kind[PMOD_K_GLYPH],
             (unsigned)sum.kind[PMOD_K_MATERIAL], (unsigned)sum.verified[PMOD_K_MATERIAL],
             (unsigned)sum.kind[PMOD_K_CHROME],
             (unsigned)(sum.kind[PMOD_K_CURSOR] + sum.kind[PMOD_K_EXT]),
             pct((uint64_t)sum.verified[PMOD_K_PIC] + sum.verified[PMOD_K_TILE], sum.total), pct(ver, sum.total),
             pct(sum.total - ver, sum.total), (unsigned)(sum.total - sum.kind[PMOD_K_MATERIAL]),
             pct((uint64_t)sum.verified[PMOD_K_PIC] + sum.verified[PMOD_K_TILE],
                 (uint64_t)sum.total - sum.kind[PMOD_K_MATERIAL]),
             (unsigned)pmod_pic_count(), (unsigned)pmod_tile_count(),
             (unsigned)ps->pic_reads, (unsigned)ps->tile_renders, (unsigned)ps->overlays, (unsigned)ps->composites,
             (unsigned)ps->port_draws, (unsigned)ps->fills, (unsigned)ps->substs, (unsigned)ps->recolours, (unsigned)ps->refused,
             (unsigned)ps->pic_full, (unsigned)ps->tile_full);
    printf("%s\n", line);
    if (g_provlog != NULL) {
        fprintf(g_provlog, "%s\n", line);
    }
    {
        /* MODERN-11: the screen's MATERIAL pixels by palette index (the materials' `index` census) */
        const uint32_t *top = w16q_prov_screen_top();
        uint32_t cnt[256];
        size_t n = 0;
        size_t p;
        memset(cnt, 0, sizeof cnt);
        if (top != NULL && sw > 0 && sh > 0) {
            for (p = 0; p < (size_t)sw * (size_t)sh; p++) {
                if (w16q_prov_kind(top[p]) == W16_PROV_MATERIAL) {
                    cnt[w16q_prov_material_index(top[p]) & 255u]++;
                }
            }
        }
        n = (size_t)snprintf(line, sizeof line, "HARNESS_PROV_MATERIALS %s", name);
        for (k = 0; k < 256 && n < sizeof line - 24; k++) {
            if (cnt[k] != 0u) {
                n += (size_t)snprintf(line + n, sizeof line - n, " %d:%u", k, (unsigned)cnt[k]);
            }
        }
        printf("%s\n", line);
        if (g_provlog != NULL) {
            fprintf(g_provlog, "%s\n", line);
        }
    }
    {
        /* the screen's pixels by (kind, 8-bit screen index): the largest 16 pairs */
        const uint32_t *top = w16q_prov_screen_top();
        const uint8_t *scr = w16q_screen(&sw, &sh);
        static uint32_t pair[8 * 256];
        size_t n;
        size_t p;
        int j;
        memset(pair, 0, sizeof pair);
        if (top != NULL && scr != NULL) {
            for (p = 0; p < (size_t)sw * (size_t)sh; p++) {
                pair[(w16q_prov_kind(top[p]) & 7u) * 256u + scr[p]]++;
            }
        }
        n = (size_t)snprintf(line, sizeof line, "HARNESS_PROV_PAIRS %s", name);
        for (j = 0; j < 16; j++) {
            int best = -1;
            for (k = 0; k < 8 * 256; k++) {
                if (pair[k] != 0u && (best < 0 || pair[k] > pair[best])) {
                    best = k;
                }
            }
            if (best < 0) {
                break;
            }
            n += (size_t)snprintf(line + n, sizeof line - n, " k%d/%d:%u", best / 256, best % 256, (unsigned)pair[best]);
            pair[best] = 0u;
        }
        printf("%s\n", line);
        if (g_provlog != NULL) {
            fprintf(g_provlog, "%s\n", line);
        }
    }
    {
        /* MODERN-11b: the screen's NONE pixels, their total and by 8-bit screen index with each index's bounding box */
        const uint32_t *top = w16q_prov_screen_top();
        const uint8_t *scr = w16q_screen(&sw, &sh);
        uint32_t cnt[256];
        int32_t bx[256][4];
        uint32_t total = 0u;
        size_t n;
        int32_t x;
        int32_t y;
        memset(cnt, 0, sizeof cnt);
        if (scr != NULL) {
            for (y = 0; y < sh; y++) {
                for (x = 0; x < sw; x++) {
                    size_t p = (size_t)y * (size_t)sw + (size_t)x;
                    uint8_t ix = scr[p];
                    if (top != NULL && w16q_prov_kind(top[p]) != W16_PROV_NONE) {
                        continue;
                    }
                    if (cnt[ix]++ == 0u) {
                        bx[ix][0] = bx[ix][2] = x;
                        bx[ix][1] = bx[ix][3] = y;
                    }
                    bx[ix][0] = x < bx[ix][0] ? x : bx[ix][0];
                    bx[ix][2] = x > bx[ix][2] ? x : bx[ix][2];
                    bx[ix][3] = y;
                    total++;
                }
            }
        }
        n = (size_t)snprintf(line, sizeof line, "HARNESS_PROV_NONE %s total %u", name, (unsigned)total);
        for (k = 0; k < 256 && n < sizeof line - 48; k++) {
            if (cnt[k] != 0u) {
                n += (size_t)snprintf(line + n, sizeof line - n, " %d:%u@%d,%d-%d,%d", k, (unsigned)cnt[k], (int)bx[k][0],
                                      (int)bx[k][1], (int)bx[k][2] + 1, (int)bx[k][3] + 1);
            }
        }
        printf("%s\n", line);
        if (g_provlog != NULL) {
            fprintf(g_provlog, "%s\n", line);
        }
    }
    if (getenv("CIV64_PROV_NOASSET") != NULL && pmod_pack() != NULL) {
        /* MODERN-20: the pack's gaps, with CIV64_PROV_NOASSET set and a pack: the screen's verified picture claims
         * no pack asset holds, by (picture id, 16-pixel source cell), with each cell's screen bounding box */
        static uint32_t ck[1024];
        static uint32_t cn[1024];
        static int32_t cb[1024][4];
        const PmodPack *pk = pmod_pack();
        const uint32_t *top = w16q_prov_screen_top();
        const uint8_t *scr = w16q_screen(&sw, &sh);
        uint32_t nk = 0u;
        uint32_t total = 0u;
        size_t n;
        int32_t x;
        int32_t y;
        for (y = 0; top != NULL && scr != NULL && y < sh; y++) {
            for (x = 0; x < sw; x++) {
                size_t p = (size_t)y * (size_t)sw + (size_t)x;
                uint32_t w = top[p];
                const PmodPic *pp;
                int32_t px;
                int32_t py;
                int32_t a;
                int has = 0;
                uint32_t key;
                uint32_t j;
                if (w16q_prov_kind(w) != W16_PROV_PIC || !pmod_verify(w, scr[p], NULL)) {
                    continue;
                }
                pp = pmod_pic(w16q_prov_pic_id(w));
                if (pp == NULL) {
                    continue;
                }
                px = (int32_t)w16q_prov_pic_x(w);
                py = (int32_t)w16q_prov_pic_y(w);
                for (a = 0; a < pk->nassets && !has; a++) {
                    const PmodAsset *as = &pk->assets[a];
                    has = as->pic == (int32_t)pp->id &&
                          (as->w == 0 || (px >= as->x && py >= as->y && px < as->x + as->w && py < as->y + as->h));
                }
                if (has) {
                    continue;
                }
                total++;
                key = ((uint32_t)pp->id << 16) | ((uint32_t)(px >> 4) << 8) | (uint32_t)(py >> 4);
                for (j = 0u; j < nk && ck[j] != key; j++) {
                }
                if (j == nk) {
                    if (nk == 1024u) {
                        continue;
                    }
                    ck[nk] = key;
                    cn[nk] = 0u;
                    cb[nk][0] = cb[nk][2] = x;
                    cb[nk][1] = cb[nk][3] = y;
                    nk++;
                }
                cn[j]++;
                cb[j][0] = x < cb[j][0] ? x : cb[j][0];
                cb[j][1] = y < cb[j][1] ? y : cb[j][1];
                cb[j][2] = x > cb[j][2] ? x : cb[j][2];
                cb[j][3] = y > cb[j][3] ? y : cb[j][3];
            }
        }
        n = (size_t)snprintf(line, sizeof line, "HARNESS_PROV_NOASSET %s total %u cells %u", name, (unsigned)total,
                             (unsigned)nk);
        printf("%s\n", line);
        if (g_provlog != NULL) {
            fprintf(g_provlog, "%s\n", line);
        }
        for (k = 0; k < (int)nk; k++) {
            /* pic/x16,y16 (source pixel x16*16, y16*16): count @ screen box */
            snprintf(line, sizeof line, "HARNESS_PROV_NOASSET_CELL %s pic %u src %u,%u n %u @%d,%d-%d,%d", name,
                     (unsigned)(ck[k] >> 16), (unsigned)((ck[k] >> 8) & 255u) * 16u, (unsigned)(ck[k] & 255u) * 16u,
                     (unsigned)cn[k], (int)cb[k][0], (int)cb[k][1], (int)cb[k][2] + 1, (int)cb[k][3] + 1);
            if (g_provlog != NULL) {
                fprintf(g_provlog, "%s\n", line);
            }
        }
        (void)n;
        if (getenv("CIV64_PROV_NOASSET_TILES") != NULL) {
            /* the TILE dictionary's ocean entries whose bare mask leaves pixels to the picture claims */
            uint32_t t;
            for (t = 1u; t <= pmod_tile_count(); t++) {
                const PmodTile *pt = pmod_tile(t);
                int z = 0;
                int q;
                if (pt == NULL || pt->terrain != 10 || !pt->bare_ok) {
                    continue;
                }
                for (q = 0; q < 32 * 32; q++) {
                    z += !pt->terrain_px[q];
                }
                if (z != 0 && g_provlog != NULL) {
                    fprintf(g_provlog, "HARNESS_PROV_NOASSET_TILE %s id %u key %08X bare %08X off %d\n", name,
                            (unsigned)t, (unsigned)pt->key, (unsigned)pt->bare_key, z);
                }
            }
        }
    }
    if (getenv("CIV64_PROV_WORDS") != NULL) {
        /* MODERN-31: the words of a screen rectangle (CIV64_PROV_WORDS=l,t,r,b), both planes and the screen index,
         * one pixel a line, into PREFIX-NAME-words.txt (a diagnostic: the compositor reads them) */
        const uint32_t *top = w16q_prov_screen_top();
        const uint32_t *bel = w16q_prov_screen_below();
        const uint8_t *scr = w16q_screen(&sw, &sh);
        int wl = 0;
        int wt = 0;
        int wr = 0;
        int wb = 0;
        FILE *wf;
        snprintf(path, sizeof path, "%s-%s-words.txt", g_prov_prefix, name);
        if (sscanf(getenv("CIV64_PROV_WORDS"), "%d,%d,%d,%d", &wl, &wt, &wr, &wb) == 4 && top != NULL && scr != NULL &&
            (wf = fopen(path, "w")) != NULL) {
            int32_t x;
            int32_t y;
            for (y = wt < 0 ? 0 : wt; y < wb && y < sh; y++) {
                for (x = wl < 0 ? 0 : wl; x < wr && x < sw; x++) {
                    size_t p = (size_t)y * (size_t)sw + (size_t)x;
                    uint32_t ws[2];
                    int pl;
                    ws[0] = top[p];
                    ws[1] = bel != NULL ? bel[p] : 0u;
                    fprintf(wf, "%d %d i%u", (int)x, (int)y, (unsigned)scr[p]);
                    for (pl = 0; pl < 2; pl++) {
                        uint32_t w = ws[pl];
                        uint32_t kd = w16q_prov_kind(w);
                        const char *pn = pl == 0 ? "T" : "B";
                        if (kd == W16_PROV_PIC) {
                            const PmodPic *pp = pmod_pic(w16q_prov_pic_id(w));
                            fprintf(wf, " %s:P%u/%u,%u", pn, pp != NULL ? (unsigned)pp->id : 9999u,
                                    (unsigned)w16q_prov_pic_x(w), (unsigned)w16q_prov_pic_y(w));
                        } else if (kd == W16_PROV_TILE) {
                            fprintf(wf, " %s:T%u/%u,%u", pn, (unsigned)w16q_prov_tile_dict(w),
                                    (unsigned)w16q_prov_tile_x(w), (unsigned)w16q_prov_tile_y(w));
                        } else if (kd == W16_PROV_MATERIAL) {
                            fprintf(wf, " %s:M%u", pn, (unsigned)w16q_prov_material_index(w));
                        } else if (kd == W16_PROV_GLYPH) {
                            fprintf(wf, " %s:G%u/%u", pn, (unsigned)w16q_prov_glyph_face(w),
                                    (unsigned)w16q_prov_glyph_char(w));
                        } else {
                            fprintf(wf, " %s:K%u", pn, (unsigned)kd);
                        }
                    }
                    fprintf(wf, "\n");
                }
            }
            fclose(wf);
        }
    }
    if (getenv("CIV64_PROV_PX") != NULL && g_provlog != NULL) {
        /* MODERN-31: screen pixels' words (CIV64_PROV_PX=x,y;x,y...): the index, both planes' words and their kinds,
         * and whether the top word verifies (MODERN-28: the screen's own planes; the compositor carries no
         * diagnostic) */
        const char *s = getenv("CIV64_PROV_PX");
        const uint32_t *top = w16q_prov_screen_top();
        const uint32_t *bel = w16q_prov_screen_below();
        const uint8_t *scr = w16q_screen(&sw, &sh);
        while (*s != '\0') {
            int px = 0;
            int py = 0;
            if (sscanf(s, "%d,%d", &px, &py) == 2 && top != NULL && scr != NULL && px >= 0 && py >= 0 && px < sw &&
                py < sh) {
                size_t p = (size_t)py * (size_t)sw + (size_t)px;
                uint32_t tw = top[p];
                uint32_t bw = bel != NULL ? bel[p] : 0u;
                int sub = 0;
                fprintf(g_provlog, "HARNESS_PROV_PX %s px %d %d idx %u top k%u %08X below k%u %08X verify %d\n", name,
                        px, py, (unsigned)scr[p], (unsigned)w16q_prov_kind(tw), (unsigned)tw,
                        (unsigned)w16q_prov_kind(bw), (unsigned)bw, pmod_verify(tw, scr[p], &sub));
            }
            while (*s != '\0' && *s != ';') {
                s++;
            }
            if (*s == ';') {
                s++;
            }
        }
    }
    img = pmod_kinds_image(&all, &kw, &kh);
    if (img != NULL) {
        if (map) {
            /* the map client's visible part outlined in orange */
            for (i = 0; i < rg.n; i++) {
                int32_t x;
                int32_t y;
                for (x = rg.r[i].l; x < rg.r[i].r; x++) {
                    if (x >= 0 && x < kw && rg.r[i].t >= 0 && rg.r[i].b - 1 < kh) {
                        img[(size_t)rg.r[i].t * (size_t)kw + (size_t)x] = 0xFF8000u;
                        img[(size_t)(rg.r[i].b - 1) * (size_t)kw + (size_t)x] = 0xFF8000u;
                    }
                }
                for (y = rg.r[i].t; y < rg.r[i].b; y++) {
                    if (y >= 0 && y < kh && rg.r[i].l >= 0 && rg.r[i].r - 1 < kw) {
                        img[(size_t)y * (size_t)kw + (size_t)rg.r[i].l] = 0xFF8000u;
                        img[(size_t)y * (size_t)kw + (size_t)(rg.r[i].r - 1)] = 0xFF8000u;
                    }
                }
            }
        }
        snprintf(path, sizeof path, "%s-%s.bmp", g_prov_prefix, name);
        (void)hh_write_bmp24(path, img, kw, kh);
        host_free(img);
    }
    {
        /* MODERN-04: the view as presented (with --modern-pack the pack's art) and the compositor's counters */
        int32_t vw = 0;
        int32_t vh = 0;
        const uint32_t *view = hh_view(&vw, &vh);
        const PmodCompStats *cs = pmod_comp_stats();
        if (view != NULL && vw > 0 && vh > 0) {
            snprintf(path, sizeof path, "%s-%s-view.bmp", g_prov_prefix, name);
            (void)hh_write_bmp24(path, view, vw, vh);
            review_add(view, vw, vh);
        }
        snprintf(line, sizeof line, "HARNESS_MODERN %s active %d drawn %llu fallback %llu unverified %llu"
                 " palpasses %llu paljobs %llu",
                 name, present_modern_active(), (unsigned long long)cs->drawn, (unsigned long long)cs->fallback,
                 (unsigned long long)cs->unverified, (unsigned long long)cs->pal_passes,
                 (unsigned long long)cs->pal_jobs);
        printf("%s\n", line);
        if (g_provlog != NULL) {
            fprintf(g_provlog, "%s\n", line);
        }
        pmod_comp_stats_reset();
    }
}
#endif /* CIV_OBSERVER */

int hh_run(const HhOptions *o, HhReport *r)
{
    static NeFile ne;
    char path[1100];
    uint8_t *data = NULL;
    uint32_t size = 0u;
    char sha[65];
    int jr;
    int faults;
    int exits;
    memset(r, 0, sizeof *r);
    r->result = HH_ERROR;
    g_opt = o;
    g_nsnap = 0u;
    g_stopping = 0;
    g_nevents = 0u;
    g_next_event = 0u;
    g_dropped = 0u;
    g_ncmds = 0u;
    g_next_cmd = 0u;
    g_preq = 0u;
    g_pswitch = 0u;
    g_prefused = 0u;
    g_preplaced = 0u;
    g_pwithdrawn = 0u;
    g_tick_shows = 0u;
    g_switch_us = (uint64_t)o->switch_every_ms * 1000u;
    g_switch_next_us = g_switch_us;
    memset(g_cp_hits, 0, sizeof g_cp_hits);
    memset(g_probe_hits, 0, sizeof g_probe_hits);
    if (refused_dir(o->gamedata) || refused_dir(o->rundir)) {
        fprintf(stderr, "harness: refusing the original data directory\n");
        return -1;
    }
    if (_access(o->rundir, 0) == 0) {
        fprintf(stderr, "harness: run directory %s exists (each run needs a fresh one)\n", o->rundir);
        return -1;
    }
    (void)_mkdir(o->outdir);
    if (_mkdir(o->rundir) != 0 || copy_dir(o->gamedata, o->rundir) <= 0) {
        fprintf(stderr, "harness: cannot prepare %s\n", o->rundir);
        return -1;
    }
    if (o->seed_src != NULL) {
        /* --seed-file: a file of an earlier port run (for example a save written over a longer
         * file, prompt section 9); an existing name (one of the run's data files) is refused */
        snprintf(path, sizeof path, "%s\\%s", o->rundir, o->seed_name);
        if (_access(path, 0) == 0 || copy_file(o->seed_src, path) != 0) {
            fprintf(stderr, "harness: cannot seed %s as %s\n", o->seed_src, o->seed_name);
            return -1;
        }
    }
    snprintf(path, sizeof path, "%s\\run.log", o->outdir);
    g_log = fopen(path, "w");
    snprintf(path, sizeof path, "%s\\civ.exe", o->rundir);
    if (hh_read_file(path, &data, &size) != 0) {
        fprintf(stderr, "harness: cannot read %s\n", path);
        return run_error(NULL);
    }
    sha256_hex(data, size, sha);
    if (size != CIV_EXE_SIZE || strcmp(sha, CIV_EXE_SHA256) != 0) {
        fprintf(stderr, "harness: %s is not the pinned civ.exe\n", path);
        return run_error(data);
    }
    if (o->script != NULL && load_script(o->script) != 0) {
        fprintf(stderr, "harness: cannot read the script %s\n", o->script);
        return run_error(data);
    }
#if CIV_OBSERVER
    if (o->host_input != NULL && load_host_input(o->host_input) != 0) {
        fprintf(stderr, "harness: cannot read the host input %s\n", o->host_input);
        return run_error(data);
    }
#endif
    sort_commands();
    if (o->dos_data != NULL) {
        dos_activate(o);                   /* before vm_init: no emulation state exists (E.14) */
    }
    vm_init();
    if (ne_parse(&ne, data, size) != 0 || ne_load(&ne) != 0) {
        fprintf(stderr, "harness: NE load failed\n");
        vm_shutdown();
        return run_error(data);
    }
    /* `data` stays alive while the VM runs: ne_loaded() reads resources from it */
    hh_set_datadir(o->rundir);
    if ((o->bs_check || o->bs_mirror) && bs_activate(o) != 0) {
        /* extension BS: the store from the run directory, before the core starts */
        fprintf(stderr, "harness: --bs-check/--bs-mirror: the Birth's store is refused: %s\n",
                pbs_assets_message());
        pbs_assets_close();
        vm_shutdown();
        return run_error(data);
    }
    if (o->datetime_set) {
        hh_set_datetime(&o->datetime);
    }
    dos_init();
    w16_clock_reset(o->boot_ms_set ? o->boot_ms : w16_boot_ms_from_units(o->boot_units));
    w16_queue_reset();
    w16_queue_set_hooks(NULL, NULL, NULL);
    w16_queue_set_mouse_hooks(NULL, NULL);
    w16_desktop_rgb = o->black_desktop ? 0x000000u : 0xC0C0C0u;  /* F24 / F107, before the reset */
    w16_reset();                           /* GDI and USER state; installs the window hooks */
    w16_caps_16_colours = o->display16;    /* the test switch (w16_int.h), after the reset */
    w16_fit_layout = o->fit_layout;        /* civ64's start-up layout (F103), after the reset */
    w16_layout_screen_w = (int16_t)o->layout_w;  /* F105: the screen civ.prf's layout belongs to */
    w16_layout_screen_h = (int16_t)o->layout_h;
    hh_game_w = o->game_w;                 /* F105: the game screen */
    hh_game_h = o->game_h;
    hh_game_view = o->game_view;
    if (w16_task_set_environment(o->env, o->env_len) != 0) {
        fprintf(stderr, "harness: malformed environment\n");
        vm_shutdown();
        return run_error(data);
    }
    hh_stub_mode = o->stub_mode;
    rt_winmain = o->stub_core ? StubWinMain : WinMain;
    hh_frame_count = 0u;
    hh_frame_fn = frame;
    /* the presentation (extension S1): the headless view and the presented-frame trace */
    present_reset();
    present_set_options(o->policy, o->filter, o->aspect);
    g_wl_mismatch = 0u;                        /* extension WL */
#if CIV_OBSERVER
    memset(g_wl_seen, 0, sizeof g_wl_seen);
#endif
    g_wl_used = o->windowless;
    for (jr = 0; jr < (int)g_ncmds; jr++) {
        g_wl_used = g_wl_used || g_cmds[jr].kind == CMD_WINDOWLESS;
    }
    (void)present_set_windowless(o->windowless);
    if (o->tick_period_us >= 0) {
        /* extension D6fS-a: --tick-period-us (present_reset set the virtual 16,667 us) */
        present_set_tick_clock(o->tick_period_us == 0 ? PRESENT_TICK_EVERY : PRESENT_TICK_VIRTUAL,
                               (uint32_t)o->tick_period_us);
    }
#if CIV_OBSERVER
    hidden_activate(o);                     /* MODERN-37: before the profiles register (obs_init) */
    if (obs_init() != 0) {                  /* the observer, before the core starts (draft A 4.1) */
        fprintf(stderr, "harness: the observer's probe table was refused\n");
        vm_shutdown();
        return run_error(data);
    }
    if (o->no_probes) {
        (void)w16q_obs_start(NULL, NULL, 0u);   /* --probes 0: an empty table (Open A5) */
    }
    {
        /* extension D3 (draft A 8.2, 12.2): the start profile, the tick's hooks, profiles.log */
        const char *why = "";
        PresentHooks hk;
        int i;
        int cmd = 0;
        for (i = 0; i < (int)g_ncmds; i++) {
            cmd |= g_cmds[i].kind == CMD_PROFILE;
        }
        if (o->graphics >= 0 && o->graphics != PRESENT_PROFILE_MODERN &&   /* modern: after the pack (below) */
            present_start_profile(o->graphics, &why) != 0) {
            fprintf(stderr, "harness: --graphics %s: %s\n", present_profile_name(o->graphics),
                    why != NULL ? why : "");
            vm_shutdown();
            return run_error(data);
        }
        if (o->zoom != 0 && pmap_request_zoom(o->zoom, 0, 0, 0, &why) < 0) {
            fprintf(stderr, "harness: --zoom %d: %s\n", o->zoom, why != NULL ? why : "");
            vm_shutdown();
            return run_error(data);
        }
        if (o->mirror) {
            /* extension M (draft D 10.2): the mirror checks into mirror.log */
            char mp[1100];
            snprintf(mp, sizeof mp, "%s\\mirror.log", o->outdir);
            g_mirror = fopen(mp, "w");
            if (g_mirror == NULL || pmap_mirror_start(o->mirror, mirror_line, g_mirror) != 0) {
                fprintf(stderr, "harness: --mirror %d: the checks cannot start\n", o->mirror);
                if (g_mirror != NULL) {
                    fclose(g_mirror);
                    g_mirror = NULL;
                }
                vm_shutdown();
                return run_error(data);
            }
        }
        if (o->bs_check || o->bs_mirror) {
            /* extension BS (BRIEF-bs.md 5.2): the checks into bs.log, a listener before the timeline's */
            char bp[1100];
            snprintf(bp, sizeof bp, "%s\\bs.log", o->outdir);
            g_bslog = fopen(bp, "w");
            if (g_bslog == NULL ||
                pbs_check_start((o->bs_check ? PBS_CHECK_ASSETS : 0) | (o->bs_mirror ? PBS_CHECK_MIRROR : 0),
                                mirror_line, g_bslog) != 0) {
                fprintf(stderr, "harness: --bs-check/--bs-mirror: the checks cannot start\n");
                if (g_bslog != NULL) {
                    fclose(g_bslog);
                    g_bslog = NULL;
                }
                vm_shutdown();
                return run_error(data);
            }
        }
        memset(&hk, 0, sizeof hk);
        hk.on_switch = profile_switched;
        hk.on_sample = profile_sample;
        hk.sample_every_us = (uint64_t)o->profile_samples_ms * 1000u;
        present_set_hooks(&hk);
        if (o->graphics >= 0 || o->switch_every_ms != 0u || o->profile_samples_ms != 0u || cmd ||
            o->host_input != NULL) {
            char pp[1100];
            snprintf(pp, sizeof pp, "%s\\profiles.log", o->outdir);
            g_profiles = fopen(pp, "w");
            if (g_profiles != NULL) {
                fprintf(g_profiles, "start virtual_us %llu profile %s registered windows%s\n",
                        (unsigned long long)w16_clock_us(),
                        present_profile_name(present_profile_visible()),
                        present_profile(PRESENT_PROFILE_DOS) != NULL ? ",dos" : "");
            }
        }
        if (o->graphics == PRESENT_PROFILE_MODERN && !o->prov) {
            fprintf(stderr, "harness: --graphics modern needs --prov and --modern-pack\n");
            vm_shutdown();
            return run_error(data);
        }
        if (o->prov) {
            /* MODERN-02b/03: the planes on before the core starts; a pack drawn */
            char pp[1100];
            (void)present_modern_prepare();
            if (o->modern_pack != NULL) {
                if (present_modern_set_pack(o->modern_pack) != 0) {
                    fprintf(stderr, "harness: --modern-pack: refused: %s\n", present_modern_reason());
                    vm_shutdown();
                    return run_error(data);
                }
                present_modern_enable(1);
                if (getenv("CIV64_PROV_NOCACHE") != NULL) {
                    pmod_test_caches(0);           /* MODERN-31, a diagnostic: every compose without the memo */
                }
            }
            present_set_modern_defer(o->modern_defer);   /* MODERN-18 */
            if (o->graphics == PRESENT_PROFILE_MODERN) {
                const char *mwhy = "";             /* MODERN-03c: --graphics modern, the Windows profile with the pack */
                if (present_start_profile(PRESENT_PROFILE_MODERN, &mwhy) != 0) {
                    fprintf(stderr, "harness: --graphics modern: %s\n", mwhy != NULL ? mwhy : "");
                    vm_shutdown();
                    return run_error(data);
                }
            }
            g_prov_prefix = o->dump_prov;
            g_prov_dumps = 0u;
            snprintf(pp, sizeof pp, "%s\\prov.log", o->outdir);
            g_provlog = o->dump_prov != NULL ? fopen(pp, "w") : NULL;
        }
        timeline_begin(o);                     /* extension D4b2b1: timeline.log */
        {
            /* extension BS3 (BRIEF-bs.md D6): the Birth synchronisation, after the profiles registered and
             * before the core starts (its store opened when the DOS profile is registered) */
            const char *bwhy = "";
            if (present_birth_sync(o->birth_sync, &bwhy) != 0 && g_timeline != NULL) {
                fprintf(g_timeline, "bs off: %s\n", bwhy);
            }
        }
    }
#endif
    hh_show_count = 0u;
    hh_cursor_count = 0u;
    hh_tick_dumps = 0u;
    g_view_dumps = 0u;
    g_present_mismatch = 0u;
    g_presented = NULL;
    hh_presented_dir = NULL;
    if (o->dump_presented != NULL) {
        (void)_mkdir(o->dump_presented);
        hh_presented_dir = o->dump_presented;
    }
    if (o->presented) {
        char pp[1100];
        snprintf(pp, sizeof pp, "%s\\presented.log", o->outdir);
        g_presented = fopen(pp, "w");
        hh_show_fn = shown;
        hh_cursor_fn = cursor_line;
#if CIV_OBSERVER
        g_scenes = NULL;                            /* extension D7o: scenes.log */
        g_scene_last[0] = '\0';
        g_scene_lines = 0u;
        memset(g_scene_cnt, 0, sizeof g_scene_cnt);
        g_in_script = g_in_host = g_in_script0 = g_in_host0 = 0u;
        g_in_clean_us = 0u;
        if (present_profile(PRESENT_PROFILE_DOS) != NULL) {
            ObsListener sl;
            snprintf(pp, sizeof pp, "%s\\scenes.log", o->outdir);
            g_scenes = fopen(pp, "w");
            memset(&sl, 0, sizeof sl);
            sl.on_event = scenes_event;
            if (g_scenes != NULL && obs_listen(&sl) != 0) {
                fprintf(g_scenes, "note counters listener refused (listeners full)\n");
            }
        }
#endif
    }
    g_presented_level = o->presented;              /* extension UX3 */
    jr = hh_set_view(o->host_w > 0 ? o->host_w : 640, o->host_h > 0 ? o->host_h : 480);
    if (jr != 0) {
        fprintf(stderr, "harness: the headless view cannot be allocated\n");
        vm_shutdown();
        return run_error(data);
    }
#if CIV_OBSERVER
    if (o->host_input != NULL || o->core_input_log || o->birth_continue) {
        /* the 7.8 mode (draft A 12.4): an empty ring, the logs, the hooks, then the syncs take
         * input (W16_TIMING_SCRIPT: no host clock); --birth-continue 1 (D4b4) needs the syncs too,
         * where the produced skip is posted */
        HostEvent drop;
        char pp[1100];
        while (host_poll_event(&drop)) {
        }
        if (o->host_input != NULL) {
            snprintf(pp, sizeof pp, "%s\\hostinput.log", o->outdir);
            g_hostlog = fopen(pp, "w");
            w16_host_input_sync_fn = host_sync_lines;
            if (present_profile(PRESENT_PROFILE_DOS) != NULL) {
                snprintf(pp, sizeof pp, "%s\\adapt.log", o->outdir);   /* D4c2: the DOS filter stage's log */
                g_adaptlog = fopen(pp, "w");
                pdos_adapt_set_log(adapt_decide_line, NULL);
                pdos_pend_set_log(adapt_pend_line, NULL);
            }
        }
        if (o->host_input != NULL || o->birth_continue) {
            w16_host_start(W16_TIMING_SCRIPT);
        }
        if (o->core_input_log) {
            snprintf(pp, sizeof pp, "%s\\coreinput.log", o->outdir);
            g_corelog = fopen(pp, "w");
            w16_host_post_fn = core_post;
        }
    }
    pdos_seq_set_autocontinue(o->birth_continue);   /* D4b4: off unless --birth-continue 1 */
    pdos_seq_set_autocontinue_hook(o->birth_continue ? autocontinue_line : NULL, NULL);
#endif
    ev_begin(o);
    g_pics = NULL;
    g_pic_id = -1;
    if (o->hash_pictures) {
        char pp[1100];
        snprintf(pp, sizeof pp, "%s\\pictures.txt", o->outdir);
        g_pics = fopen(pp, "w");
    }
    g_max_steps = o->max_steps ? o->max_steps : ((uint64_t)1 << 32);
    g_max_us = o->max_virtual_ms * 1000u;
    if (g_log != NULL) {
        fprintf(g_log, "run %s\ngamedata %s\nboot_units %u boot_ms %u\nmax_steps %llu "
                "max_virtual_ms %llu\nscript %s events %u\ncore %s stub_mode %d\n", o->rundir,
                o->gamedata, (unsigned)o->boot_units, (unsigned)w16_clock_boot_ms(),
                (unsigned long long)g_max_steps, (unsigned long long)o->max_virtual_ms,
                o->script ? o->script : "-", (unsigned)g_nevents, o->stub_core ? "stub" : "game",
                o->stub_mode);
    }
    faults = hh_fault_count;
    exits = hh_exit_count;
    hh_fault_jmp = &g_jmp;
    hh_exit_jmp = &g_jmp;
    vm_set_step_fn(step);
    jr = setjmp(g_jmp);
    if (jr == 0) {
        rt_WinStartupEntry(0u);
        vm_set_step_fn(NULL);
        r->result = HH_ERROR;              /* the entry returned: impossible (exit ends the run) */
    } else {
        vm_set_step_fn(NULL);
#if CIV_OBSERVER
        w16_obs_reset();                    /* a longjmp may leave the observer's guard entered */
#endif
        if (jr == 3) {
            r->result = HH_WATCHDOG;
        } else if (hh_exit_count != exits) {
            r->result = HH_EXIT;
            r->exit_code = hh_exit_code;
            take("exit");
        } else if (hh_fault_count != faults) {
            r->result = HH_FAULT;
            r->fault_kind = hh_fault_kind;
            r->fault_address = hh_fault_address;
            take("fault");
        }
    }
    hh_fault_jmp = NULL;
    hh_exit_jmp = NULL;
    hh_frame_fn = NULL;
    hh_show_fn = NULL;
    hh_cursor_fn = NULL;
    hh_presented_dir = NULL;
    if (g_presented != NULL && g_wl_used) {
        uint32_t ws = 0u;
        uint32_t wp = 0u;
        uint32_t wa = 0u;
        pwl_counts(&ws, &wp, &wa);             /* extension WL */
        fprintf(g_presented, "wl shows %u pauses %u arranges %u mismatches %u\n", (unsigned)ws, (unsigned)wp,
                (unsigned)wa, (unsigned)g_wl_mismatch);
    }
    if (g_presented != NULL) {
        fprintf(g_presented, "end presents %u relation_mismatches %u tick_shows %u\n",
                (unsigned)hh_show_count, (unsigned)g_present_mismatch, (unsigned)g_tick_shows);
        fclose(g_presented);
        g_presented = NULL;
    }
#if CIV_OBSERVER
    scenes_end();                                   /* extension D7o */
#endif
    if (g_profiles != NULL) {
        fprintf(g_profiles,
                "end requests %u switches %u refused %u pending %u replaced %u withdrawn %u\n",
                (unsigned)g_preq, (unsigned)g_pswitch, (unsigned)g_prefused,
                present_profile_pending() >= 0 ? 1u : 0u, (unsigned)g_preplaced,
                (unsigned)g_pwithdrawn);
        fclose(g_profiles);
        g_profiles = NULL;
    }
    present_set_hooks(NULL);
#if CIV_OBSERVER
    host_input_end();
    timeline_end();
#endif
    free(g_cmds);
    g_cmds = NULL;
    g_ncmds = 0u;
    if (o->presented && g_present_mismatch != 0u) {
        printf("HARNESS_PRESENT_MISMATCH %u\n", (unsigned)g_present_mismatch);
    }
    if (o->presented && g_wl_mismatch != 0u) {
        printf("HARNESS_WL_MISMATCH %u\n", (unsigned)g_wl_mismatch);   /* extension WL */
    }
    ev_end(o);
    if (g_pics != NULL) {
        fclose(g_pics);
        g_pics = NULL;
    }
    if (!o->stub_core) {
        write_fonts(o);
    }
#if CIV_OBSERVER
    if (g_mirror != NULL) {
        pmap_mirror_end();                      /* the end line (draft D 10.2) */
        fclose(g_mirror);
        g_mirror = NULL;
    }
    bs_end();                                   /* extension BS: bs.log's end line, the store */
    obs_write_logs(o);
    hidden_finish(o);                       /* MODERN-37 */
    if (g_prov_prefix != NULL && g_prov_dumps == 0u) {
        prov_dump("end");                       /* MODERN-02b: no provdump line */
    }
    g_prov_prefix = NULL;
    if (g_provlog != NULL) {
        fclose(g_provlog);
        g_provlog = NULL;
    }
#endif
    review_write();                             /* MODERN-04: --review-sheet */
    r->site = vm_site;
    r->steps = vm_steps;
    r->virtual_us = w16_clock_us();
    r->boot_ms = w16_clock_boot_ms();
    r->snapshots = g_nsnap;
    r->frames = hh_frame_count;
    r->dropped_events = g_dropped;
    {
        char sp[1100];
        FILE *f;
        snprintf(sp, sizeof sp, "%s\\%s.txt", o->outdir,
                 r->result == HH_EXIT ? "exit" : r->result == HH_FAULT ? "fault" : "watchdog");
        f = fopen(sp, "r");
        if (f != NULL) {
            char line[256];
            while (fgets(line, sizeof line, f) != NULL) {
                if (strncmp(line, "file ", 5) == 0) {
                    const char *s = strstr(line, "sha256 ");
                    if (s != NULL) {
                        memcpy(r->final_sha, s + 7, 64);
                        r->final_sha[64] = '\0';
                    }
                }
            }
            fclose(f);
        }
    }
    if (g_log != NULL) {
        fprintf(g_log, "result %s exit_code %d fault_kind %d fault_address %08X site %04X:%04X "
                "steps %llu virtual_us %llu snapshots %u frames %u dropped_events %u\n",
                r->result == HH_EXIT ? "EXIT" : r->result == HH_FAULT ? "FAULT" :
                r->result == HH_WATCHDOG ? "WATCHDOG" : "ERROR", r->exit_code, r->fault_kind,
                (unsigned)r->fault_address, (unsigned)(r->site >> 16), (unsigned)(r->site & 0xFFFFu),
                (unsigned long long)r->steps, (unsigned long long)r->virtual_us,
                (unsigned)r->snapshots, (unsigned)r->frames, (unsigned)r->dropped_events);
        if (r->result == HH_FAULT) {
            fprintf(g_log, "fault_what %s\n", hh_fault_what);
        }
        fclose(g_log);
        g_log = NULL;
    }
    if (hh_dump_dir != NULL) {
        char fp[700];
        snprintf(fp, sizeof fp, "%s\\final.bmp", hh_dump_dir);
        (void)hh_write_bmp(fp, w16_screen(), W16_SCREEN_W, W16_SCREEN_H, w16_system_rgb());
    }
    free(g_events);
    g_events = NULL;
    vm_shutdown();
    free(data);
    dos_release();                         /* frees the store (leak-neutral; never during a run) */
    return 0;
}

/* ---- comparison ------------------------------------------------------------------------------ */
typedef struct Rec {
    uint32_t kind, sel, alloc, tile, n;
    const uint8_t *data;
} Rec;

static int load_snap(const char *path, uint8_t **buf, Rec **recs, uint32_t *nrec)
{
    uint32_t size;
    uint32_t i;
    size_t pos = 12u;
    if (hh_read_file(path, buf, &size) != 0 || size < 12u || memcmp(*buf, "CIVSNAP1", 8u) != 0) {
        return -1;
    }
    *nrec = (uint32_t)(*buf)[8] | ((uint32_t)(*buf)[9] << 8) | ((uint32_t)(*buf)[10] << 16) |
            ((uint32_t)(*buf)[11] << 24);
    *recs = (Rec *)calloc(*nrec ? *nrec : 1u, sizeof **recs);
    if (*recs == NULL) {
        return -1;
    }
    for (i = 0u; i < *nrec; i++) {
        uint32_t w[5];
        uint32_t k;
        if (pos + 20u > size) {
            return -1;
        }
        for (k = 0u; k < 5u; k++) {
            const uint8_t *q = *buf + pos + 4u * k;
            w[k] = (uint32_t)q[0] | ((uint32_t)q[1] << 8) | ((uint32_t)q[2] << 16) |
                   ((uint32_t)q[3] << 24);
        }
        pos += 20u;
        if (pos + w[4] > size) {
            return -1;
        }
        (*recs)[i].kind = w[0];
        (*recs)[i].sel = w[1];
        (*recs)[i].alloc = w[2];
        (*recs)[i].tile = w[3];
        (*recs)[i].n = w[4];
        (*recs)[i].data = *buf + pos;
        pos += (w[4] + 3u) & ~3u;
    }
    return 0;
}

static uint16_t rd16le(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));
}

/* The run-time library's words that hold values the port's allocators assign (DESIGN.md 9,
 * "RTL internals"): selectors and handles.  Offsets are not masked: the exact heap and stream
 * algorithms reproduce them. */
static int rtl_masked(uint32_t off)
{
    static const uint32_t words[] = {VA__psp, VA__hInstance, VA__envseg, VA_g_subHeap + 2u};
    uint32_t i;
    for (i = 0u; i < sizeof words / sizeof words[0]; i++) {
        if (off - VM_OFF(words[i]) < 2u) {
            return 1;
        }
    }
    /* _streams[20] (20-byte FILEs): the selector words of buffer (+8) and curp (+0Ch) */
    if (off - VM_OFF(VA__streams) < SZ__streams) {
        uint32_t f = (off - VM_OFF(VA__streams)) % 0x14u;
        return f == 0x0Au || f == 0x0Bu || f == 0x0Eu || f == 0x0Fu;
    }
    /* tzname[2] (far pointers into DGROUP) and _atexittbl[32] (far code pointers): the
     * selector words */
    if (off - VM_OFF(VA_tzname) < SZ_tzname) {
        return (off - VM_OFF(VA_tzname)) % 4u >= 2u;
    }
    if (off - VM_OFF(VA__atexittbl) < SZ__atexittbl) {
        return (off - VM_OFF(VA__atexittbl)) % 4u >= 2u;
    }
    return 0;
}

#define MAX_HEAP_SEGMENTS 64u

/* The selectors of the far heap's segments in one snapshot: from g_subHeap's far pointer along
 * each segment header's next pointer (+0, far), to a null selector, a repeat or a missing
 * block.  Their headers' next/prev selector words (+2, +6) are RTL internals. */
static uint32_t heap_segments(const Rec *recs, uint32_t n, uint16_t *sels)
{
    const Rec *dg = NULL;
    uint32_t i;
    uint32_t k = 0u;
    uint16_t sel;
    for (i = 0u; i < n; i++) {
        if (recs[i].kind == REC_SEGMENT && recs[i].sel == VM_SEL_DGROUP) {
            dg = &recs[i];
        }
    }
    if (dg == NULL || VM_OFF(VA_g_subHeap) + 4u > dg->n) {
        return 0u;
    }
    sel = rd16le(dg->data + VM_OFF(VA_g_subHeap) + 2u);
    while (sel != 0u && k < MAX_HEAP_SEGMENTS) {
        const Rec *b = NULL;
        for (i = 0u; i < k; i++) {
            if (sels[i] == sel) {
                return k;
            }
        }
        for (i = 0u; i < n; i++) {
            if (recs[i].kind == REC_BLOCK && recs[i].tile == 0u && recs[i].sel == sel) {
                b = &recs[i];
                break;
            }
        }
        if (b == NULL || b->n < 8u) {
            break;
        }
        sels[k++] = sel;
        sel = rd16le(b->data + 2u);
    }
    return k;
}

static int masked_byte(const Rec *r, uint32_t off, const uint16_t *heap, uint32_t nheap)
{
    uint32_t i;
    if (r->kind == REC_SEGMENT && r->sel == VM_SEL_DGROUP) {
        if (off < 0x10u || (off >= VM_STACK_BOTTOM && off < 0xE4BEu) || rtl_masked(off)) {
            return 1;
        }
    }
    if (r->kind == REC_BLOCK && r->tile == 0u && (off == 2u || off == 3u || off == 6u || off == 7u)) {
        for (i = 0u; i < nheap; i++) {
            if (heap[i] == r->sel) {
                return 1;
            }
        }
    }
    if (r->kind == REC_SEGMENT) {
        for (i = 0u; i < civ_globals_count; i++) {
            const CivGlobalDesc *g = &civ_globals[i];
            if (g->far_ptr && VM_SEL(g->va) == r->sel && off >= VM_OFF(g->va) + 2u &&
                off < VM_OFF(g->va) + 4u) {
                return 1;
            }
        }
    }
    return 0;
}

static const Rec *find_rec(const Rec *recs, uint32_t n, const Rec *like, int mask)
{
    uint32_t i;
    for (i = 0u; i < n; i++) {
        if (recs[i].kind != like->kind) {
            continue;
        }
        if (like->kind == REC_BLOCK) {
            if (recs[i].alloc == like->alloc && recs[i].tile == like->tile &&
                (mask || recs[i].sel == like->sel)) {
                return &recs[i];
            }
        } else if (like->kind == REC_SEGMENT) {
            if (recs[i].sel == like->sel) {
                return &recs[i];
            }
        } else {
            return &recs[i];
        }
    }
    return NULL;
}

/* the narrowest global of the layout headers that contains far address va, or NULL */
static const CivGlobalDesc *global_at(uint32_t va)
{
    const CivGlobalDesc *best = NULL;
    uint32_t i;
    for (i = 0u; i < civ_globals_count; i++) {
        const CivGlobalDesc *g = &civ_globals[i];
        if (VM_SEL(g->va) == VM_SEL(va) && VM_OFF(va) >= VM_OFF(g->va) &&
            (uint32_t)(VM_OFF(va) - VM_OFF(g->va)) < g->size &&
            (best == NULL || g->size < best->size)) {
            best = g;
        }
    }
    return best;
}

static int allowed(const HhAllow *allow, uint32_t nallow, uint32_t va)
{
    uint32_t i;
    for (i = 0u; i < nallow; i++) {
        if (VM_SEL(allow[i].va) == VM_SEL(va) && VM_OFF(va) >= VM_OFF(allow[i].va) &&
            (uint32_t)(VM_OFF(va) - VM_OFF(allow[i].va)) < allow[i].len) {
            return 1;
        }
    }
    return 0;
}

#define MAX_PRINTED_RUNS 64u

/* a run of differing bytes of one segment image that the same global (or none) contains */
typedef struct Run {
    uint32_t first, last;
    const CivGlobalDesc *g;
    uint32_t printed;
    uint32_t more;
} Run;

static void run_flush(uint32_t sel, Run *run)
{
    if (run->first > run->last) {
        return;                               /* no open run */
    }
    if (run->printed < MAX_PRINTED_RUNS) {
        if (run->g != NULL) {
            printf("differs: %04X:%04X..%04X %s+0x%02X (%u bytes of %u)\n", (unsigned)sel,
                   (unsigned)run->first, (unsigned)run->last, run->g->name,
                   (unsigned)(run->first - VM_OFF(run->g->va)),
                   (unsigned)(run->last - run->first + 1u), (unsigned)run->g->size);
        } else {
            printf("differs: %04X:%04X..%04X (no global, %u bytes)\n", (unsigned)sel,
                   (unsigned)run->first, (unsigned)run->last,
                   (unsigned)(run->last - run->first + 1u));
        }
        run->printed++;
    } else {
        run->more++;
    }
    run->g = NULL;
    run->first = 1u;
    run->last = 0u;
}

int hh_compare(const char *a, const char *b, int mask, const HhAllow *allow, uint32_t nallow,
               uint32_t *outside)
{
    uint8_t *ba = NULL;
    uint8_t *bb = NULL;
    Rec *ra = NULL;
    Rec *rb = NULL;
    uint32_t na = 0u;
    uint32_t nb = 0u;
    uint32_t i;
    int differ = 0;
    uint16_t heap[MAX_HEAP_SEGMENTS];
    uint32_t nheap;
    *outside = 0u;
    if (load_snap(a, &ba, &ra, &na) != 0 || load_snap(b, &bb, &rb, &nb) != 0) {
        free(ba);
        free(bb);
        free(ra);
        free(rb);
        return -1;
    }
    nheap = mask ? heap_segments(ra, na, heap) : 0u;
    for (i = 0u; i < na; i++) {
        const Rec *x = &ra[i];
        const Rec *y;
        uint32_t off;
        uint32_t first = 0xFFFFFFFFu;
        uint32_t count = 0u;
        Run run;
        if (mask && (x->kind == REC_CPU || x->kind == REC_CLOCK || x->kind == REC_QUEUE ||
                     x->kind == REC_OOB)) {
            continue;
        }
        y = find_rec(rb, nb, x, mask);
        if (y == NULL) {
            printf("only in %s: kind %u sel %04X alloc %u tile %u\n", a, (unsigned)x->kind,
                   (unsigned)x->sel, (unsigned)x->alloc, (unsigned)x->tile);
            differ = 1;
            (*outside)++;
            continue;
        }
        if (x->n != y->n) {
            printf("size differs: kind %u sel %04X alloc %u: %X / %X\n", (unsigned)x->kind,
                   (unsigned)x->sel, (unsigned)x->alloc, (unsigned)x->n, (unsigned)y->n);
            differ = 1;
            (*outside)++;
            continue;
        }
        run.g = NULL;
        run.first = 1u;
        run.last = 0u;
        run.printed = 0u;
        run.more = 0u;
        for (off = 0u; off < x->n; off++) {
            if (x->data[off] == y->data[off] || (mask && masked_byte(x, off, heap, nheap))) {
                continue;
            }
            if (first == 0xFFFFFFFFu) {
                first = off;
            }
            count++;
            if (x->kind == REC_SEGMENT) {
                uint32_t va = VM_PTR(x->sel, off);
                const CivGlobalDesc *g = global_at(va);
                if (!allowed(allow, nallow, va)) {
                    (*outside)++;
                }
                if (run.first > run.last || off != run.last + 1u || g != run.g) {
                    run_flush(x->sel, &run);
                    run.first = off;
                    run.g = g;
                }
                run.last = off;
            } else {
                (*outside)++;
            }
        }
        if (count != 0u) {
            differ = 1;
            if (x->kind == REC_SEGMENT) {
                run_flush(x->sel, &run);
                if (run.more != 0u) {
                    printf("differs: %04X: %u more runs\n", (unsigned)x->sel, (unsigned)run.more);
                }
            } else {
                printf("differs: kind %u sel %04X alloc %u tile %u: %u bytes, first at %X\n",
                       (unsigned)x->kind, (unsigned)x->sel, (unsigned)x->alloc, (unsigned)x->tile,
                       (unsigned)count, (unsigned)first);
            }
        }
    }
    for (i = 0u; i < nb; i++) {
        if (mask && (rb[i].kind == REC_CPU || rb[i].kind == REC_CLOCK || rb[i].kind == REC_QUEUE ||
                     rb[i].kind == REC_OOB)) {
            continue;
        }
        if (find_rec(ra, na, &rb[i], mask) == NULL) {
            printf("only in %s: kind %u sel %04X alloc %u tile %u\n", b, (unsigned)rb[i].kind,
                   (unsigned)rb[i].sel, (unsigned)rb[i].alloc, (unsigned)rb[i].tile);
            differ = 1;
            (*outside)++;
        }
    }
    free(ba);
    free(bb);
    free(ra);
    free(rb);
    return differ;
}
