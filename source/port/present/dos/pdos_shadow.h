/*
 * pdos_shadow.h - shadow surfaces: the DOS-style counterparts of the emulation's drawing surfaces,
 * their brackets (macros), copies, hooks and unexplained events (extension D4a; design
 * docs/verify/ext-d1-draft-B.md 7).  One engine owns the shadow table and the bracket stack; the
 * map model (area D) registers an owner with hooks and a macro table and keeps no shadows of its own
 * (7.5, decision C5).  The engine is fed by pdos_profile.c: pdos_shadow_on_event / _on_probe.
 *
 * Keys of macros are OBS_P_* row numbers of the observer's probe table (obs_tables.h), as the scene
 * table's (pdos_scene.h): a static initialiser cannot read OBS_PROBES[].  The call-site filter is the
 * full return address, resolved with obs_callsite at registration.  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SHADOW_H
#define PDOS_SHADOW_H

#include <stdint.h>

#include "frame.h"
#include "pdos_mach.h"

struct ObsEvent;
struct ObsProbe;
struct ObsDraw;

#define PDOS_SHADOW_MAX 256            /* 7.1: at most 256 shadows */
#define PDOS_MACRO_MAX 128             /* 7.3: at most 128 macros */
#define PDOS_OWNER_MAX 10              /* 7.5: at most 4 owners; extension D6e: 5 (setup, pmap, replay, aplay + one);
                                          extension D7a: 6 (report too); extension D7j: 8 (palace, and D7d's city:
                                          the combined value of the stacked tracks); extension D7l: 9 (space: the
                                          profile's eight owners and one more, which test_pdos_profile registers
                                          after pdos_profile.reset); extension D7e: 10 (cityview, the ninth) */
#define PDOS_BRACKET_MAX 32            /* 14: bracket depth */
#define PDOS_BRACKET_TEXT 512          /* the text a bracket records */

enum { PDOS_RS_DOS = 0, PDOS_RS_WIN = 1 };              /* rule sets */
enum { PDOS_SK_BITMAP = 1, PDOS_SK_WINDOW = 2 };        /* shadow kinds; key = handle */
enum { PDOS_RES_LOGICAL = 1, PDOS_RES_MAP = 2, PDOS_RES_HALF = 3 };
enum { PDOS_MAC_DROP = 1, PDOS_MAC_CONTEXT = 2 };       /* PdosMacro.flags */
/* ---- extension D6b: the D4a second review's S3, option (a) (draft B 7.3) ---------------------------------
 * PDOS_MAC_LEAVE_DRAWS (with PDOS_MAC_DROP): the macro's leave draws on its target.  While such a bracket owns
 * its target (the outermost unmuted DROP bracket on the surface, 7.3) a copy FROM the target (a flush to the
 * window: CopyPortToWindow 10D0:0854, DrawShapeAndFlush 11E8:0776 with g_autoFlushToWindow) is queued in the
 * bracket for the macro's rule sets, instead of being applied when its BITBLT arrives, and the queue is applied
 * in arrival order after the leave (also when the bracket closes without its leave; dropped, and counted, when
 * the bracket was detached, S7, or closed by a re-registration, S9).  At most PDOS_S3_QUEUE copies a bracket; a further one is applied at once
 * (counted).  The copies of other rule sets are applied at once, as before. */
enum { PDOS_MAC_LEAVE_DRAWS = 4 };
#define PDOS_S3_QUEUE 8
/* ---- end of extension D6b ---- */
#define PDOS_RSBIT(rs) (1u << (rs))

typedef struct PdosShadow PdosShadow;

typedef struct PdosShadowRes {
    uint8_t res;               /* LOGICAL: one DOS pixel per logical pixel (8.3), k 1; MAP: device (map)
                                  pixels, DOS art at 2x, k 2 (D 6.2); HALF: DOS resolution of a 2x A
                                  element (12), k 1 */
    int32_t w, h;              /* shadow size in surface pixels */
    uint8_t unit;              /* OPT-GFX-PC98-05: 2 makes an owner's LOGICAL shadow a surface of two pixels a DOS
                                  pixel (w x h DOS pixels, k 2: the PC-98 driver's page's unit; the program's single
                                  PC-98 pixels drawable); 0 or 1 one */
} PdosShadowRes;

typedef struct PdosShadowHooks {
    uint8_t rule_sets;         /* bit per rule set this owner keeps (D: DOS; WIN under --mirror 2) */
    /* claim a surface for one rule set: 1 with its resolution and per-shadow context, 0: not this
     * owner's.  Extension D7b: negative declines the surface for that rule set altogether: no shadow is
     * made now (no later owner's, not the engine's own of 7.2/7.4), so its drawing, its copies and its raw
     * bits are not followed (the report's DrawTile buffers, 11A8:12D5: pdos_scn_report.c); asked again at
     * the next pdos_shadow_get */
    int (*claim)(uint8_t kind, uint16_t key, int32_t dev_w, int32_t dev_h, int rule_set,
                 PdosShadowRes *res, void **sctx, void *ctx);
    /* a drawing event to an owned shadow outside any DROP bracket on it of this shadow's rule set (a
     * DROP bracket drops only for its macro's rule_sets, 7.5): 1 handled, 0: the default */
    int (*on_draw)(PdosShadow *s, const struct ObsDraw *d, void *ctx);
    /* a copy touching an owned shadow (either end): 1 handled, 0: the engine's copy (7.4) */
    int (*on_copy)(PdosShadow *dst, PdosShadow *src, const struct ObsDraw *d, void *ctx);
    /* the surface changed size: the engine has reallocated the shadow black; the owner may refill it */
    void (*on_resize)(PdosShadow *s, int32_t dev_w, int32_t dev_h, void *ctx);
    /* before the shadow is freed (bitmap delete, window destroy) */
    void (*on_free)(PdosShadow *s, void *ctx);
} PdosShadowHooks;

typedef struct PdosBracket {   /* what the core did inside the bracket */
    uint8_t target_kind;
    uint16_t target_key;       /* the target (named at entry, or the first suppressed event's) */
    PresentRect changed;       /* union of the suppressed device rectangles: each event's ObsDraw.rect,
                                  in the target's DC (client / bitmap) coordinates, unclipped; never
                                  ObsDraw.changed (screen coordinates) */
    uint32_t nevents;          /* 0: the core drew nothing */
    char text[PDOS_BRACKET_TEXT];
    uint16_t text_len;         /* TEXTOUT / DRAWTEXT bytes seen (copied, 512 at most) */
    /* extension D6b: the DC's text colour (ObsDraw.text_rgb, a COLORREF) of the last TEXTOUT / DRAWTEXT seen */
    uint8_t text_rgb_set;
    uint32_t text_rgb;
} PdosBracket;

typedef struct PdosMacro {
    uint16_t key;              /* OBS_P_* of the function (its probe key) */
    uint32_t ra;               /* call-site filter (the return address), 0 = any */
    uint8_t flags;             /* PDOS_MAC_DROP, PDOS_MAC_CONTEXT */
    uint8_t rule_sets;         /* bit per rule set the macro draws for (B's: DOS only) */
    /* at entry: 1 and the target surface; 0: not ours, no bracket.  NULL: the target is the destination
     * of the first suppressed drawing event (B's replay) */
    int (*target)(const struct ObsProbe *p, uint8_t *kind, uint16_t *key, void *ctx);
    /* at entry, per rule set with a shadow for the target (dst NULL when the target is pending) */
    void (*enter)(const struct ObsProbe *p, PdosShadow *dst, int rule_set, void *ctx);
    /* at exit, per rule set: draw from what the core did; NULL allowed */
    void (*leave)(const struct ObsProbe *p, PdosShadow *dst, int rule_set, const PdosBracket *b,
                  void *ctx);
    void *ctx;
} PdosMacro;

/* ---- queries on the emulation, injectable for tests ---------------------------------------------- */
typedef struct PdosShadowQ {
    /* the surface a DC draws on: 1 with its kind and key, 0 for none */
    int (*dc_target)(uint16_t hdc, uint8_t *kind, uint16_t *key);
    /* the client size of a window in device pixels: 1, or 0 for no such window */
    int (*wnd_client)(uint16_t hwnd, int32_t *w, int32_t *h);
    /* up to n bytes at a far pointer: the count copied */
    uint32_t (*read)(uint32_t vptr, void *dst, uint32_t n);
    /* ---- extension D5a (S4) ----
     * the device offset of a window's client top-left from the N canvas's reference, the 512 x 320 device
     * rectangle centred on the desktop (where GR_DialogOpen 1098:124F puts every fixed-size N dialog through
     * CenterWindowPortOnScreen 1098:0B33): 1, or 0 when unknown (the client is then placed at (0, 0)).
     * Asked only for an N window whose logical client is not 320 x 200.  NULL: the default (w16q_wnd of
     * the window and of the desktop under the observer, 0 without it). */
    int (*wnd_place)(uint16_t hwnd, int32_t *dx, int32_t *dy);
} PdosShadowQ;
/* NULL restores the default (w16q_* under the observer, nothing without it) */
void pdos_shadow_set_query(const PdosShadowQ *q);

/* ---- the engine ---------------------------------------------------------------------------------- */
/* Forgets the shadows, the open brackets and the surface registry; keeps the registrations; resolves
 * the macros' call sites again (obs_callsite).  Frees every surface. */
void pdos_shadow_reset(void);
/* replaces that owner's macros; -1 when the table (128) or the owners (4) would overflow.  A macro
 * whose key has no exit phase, whose ra names no OBS_CALLSITES row, that has neither a DROP nor a
 * CONTEXT flag, or a DROP macro with no rule set, is a configuration error: counted (pdos_diag
 * macro_config) and not registered.  Brackets still open are closed without their leave and counted
 * (pdos_diag detached; D4a second review S9): registration belongs between runs.
 * Robustness (extension D4b2b2, second review): a bracket whose target surface is freed or recycled
 * (a window or bitmap destroyed or created with that handle) is detached and counted (detached; S7):
 * it drops, records and draws nothing more; a DROP bracket with a NULL target bound late by its first
 * suppressed event mutes the DROP brackets opened inside it on the same surface (S6).
 * Extension D6b: PDOS_MAC_LEAVE_DRAWS without PDOS_MAC_DROP is a configuration error too. */
int pdos_shadow_macros(const char *owner, const PdosMacro *m, int n);
/* replaces that owner's hooks (at most 4 owners) */
int pdos_shadow_hooks(const char *owner, const PdosShadowHooks *h, void *ctx);
int pdos_shadow_macro_count(void);
/* MODERN-52: the owner gone from this engine: its shadows freed (its on_free hook called for each), its macros and
 * hooks removed (another owner's stay).  Brackets still open are closed without their leave and counted as at a
 * registration (pdos_shadow_macros); the caller unhooks between brackets (pdos_shadow_depth 0).  An owner not
 * registered: nothing. */
void pdos_shadow_unhook(const char *owner);

void pdos_shadow_on_event(const struct ObsEvent *e);
void pdos_shadow_on_probe(const struct ObsProbe *p);

/* The innermost open bracket of that function (a CONTEXT macro's saved entry probe), or NULL. */
const struct ObsProbe *pdos_shadow_context(uint16_t key);
int pdos_shadow_depth(void);

/* ---- shadows ------------------------------------------------------------------------------------- */
PdosShadow *pdos_shadow_find(uint8_t kind, uint16_t key, int rule_set);          /* NULL: none */
/* the shadow, created lazily when the surface can have one (claim, then the window table of 7.2, or
 * for a bitmap its known size at the logical resolution when `logical_bitmap` is 1).  Extension D6a: a
 * copy makes its destination bitmap's logical shadow only when the source's shadow is a logical one
 * (draft B 7.4's lazy destination; a map shadow's copy into a DrawTile buffer makes none). */
PdosShadow *pdos_shadow_get(uint8_t kind, uint16_t key, int rule_set, int logical_bitmap);
/* a shadow of an explicit resolution on a surface of the caller's (the N canvas: page 0 of pdos_mn, no
 * copy); the surface is not freed with the shadow */
PdosShadow *pdos_shadow_attach(uint8_t kind, uint16_t key, int rule_set, uint8_t res,
                               PdosSurf *external);
PdosSurf *pdos_shadow_surf(PdosShadow *s);
PdosPort pdos_shadow_port(PdosShadow *s);          /* origin 0, clip the surface, k of its resolution */
int pdos_shadow_rule_set(const PdosShadow *s);
uint8_t pdos_shadow_res(const PdosShadow *s);
void *pdos_shadow_ctx(PdosShadow *s);              /* the owner's per-shadow context (claim's *sctx) */
int pdos_shadow_count(void);
/* the shadows of (kind, old_key) move to new_key (GR_PortDataToBitmap's rebinding, 7.1); a shadow
 * already at new_key is freed.  Extension D6a (D4a second review S8): a bitmap shadow takes the new
 * bitmap's device size when its OBS_BITMAP create gave one, and a different size reallocates it black and
 * calls its owner's on_resize (7.5); the open brackets on (kind, old_key) follow it to new_key (their
 * target and PdosBracket.target_key), and those on new_key are detached and counted (S7's rule for a
 * recycled handle). */
void pdos_shadow_rebind(uint8_t kind, uint16_t old_key, uint16_t new_key);
/* ---- extension D6a: GR_PortDataToBitmap 10B8:0E36 (draft B 7.1) -------------------------------------
 * Between the entry and the exit of GR_PortDataToBitmap(port, freeRawBits) the engine keeps the port's
 * hdc (port + 0x18) and old bitmap (port + 0x1A, GrPort.graf.hBitmap) read at the entry.  The function
 * selects its new bitmap into that DC and deletes the old one (10B8:113F): at that delete the shadows of
 * the old bitmap are rebound to the DC's current bitmap (pdos_shadow_rebind) instead of freed.  Any other
 * delete, and a delete when the DC shows no other bitmap, frees as before.  The count of rebinds: */
uint32_t pdos_shadow_rebinds(void);
/* the rule sets (PDOS_RSBIT mask) for which an open DROP bracket on (kind, key) drops its drawing events
 * now (detached brackets excepted; a muted bracket still drops) */
unsigned pdos_shadow_dropping(uint8_t kind, uint16_t key);
/* ---- end of extension D6a ---- */
/* ---- extension D6b (S3): the copies queued after a leave (PDOS_MAC_LEAVE_DRAWS), applied at once because the
 * bracket's queue was full, and dropped with a detached bracket, since the reset ---- */
uint32_t pdos_shadow_s3_deferred(void);
uint32_t pdos_shadow_s3_full(void);
uint32_t pdos_shadow_s3_dropped(void);
/* ---- end of extension D6b ---- */
/* ---- extension D5a: the N-window binding (draft B 7.2 "Open for D5", D4a second review S4 and O1) -------
 * The window that is the N scene (7.2; pdos_profile.c names it after every event and probe, 0 for none).
 * At most one shadow is attached to page 0 of pdos_mn, the N window's logical window shadow, which every
 * logical window has privately as well:
 *   - a change of the N window detaches the old one: page 0's part under its client is copied into its
 *     private surface, which is its surface again;
 *   - the new one is attached when its shadow exists (at once, or at its lazy creation): a client of
 *     exactly 320 x 200 logical pixels sits at (0, 0) and its surface is page 0 itself (no copy, 7.2);
 *     another size sits at its logical position (the wnd_place query mapped by L(d)), its own surface
 *     kept, and each change of it is copied into page 0 after the engine's event or probe and at this
 *     call; the part outside page 0 is dropped and counted (pdos_diag n_clip, once per attach);
 *   - O1 (decided): page 0 is never cleared at an attach.  The private surface is copied into page 0 only
 *     when it changed after the shadow's creation or its last detach (a window drawn while it was not the
 *     N window); otherwise page 0 keeps what it shows and the window takes it over as it is (draft B 11.5's
 *     takeover without a redraw; the DOS screen stays until the DOS view draws over it).
 * A destroyed attached window leaves page 0 as it is.  Only logical windows (the dialog templates of 7.2)
 * have shadows; the caller names only those (pdos_shadow_logical_template). */
void pdos_shadow_set_n_window(uint16_t hwnd);
/* 1 for a dialog template whose windows have a logical shadow (7.2: 130, 142, 143, 144, 146..149, 151) */
int pdos_shadow_logical_template(uint16_t tmpl);
/* the shadow attached to page 0 now, NULL: none (tests) */
PdosShadow *pdos_shadow_n_attached(void);
/* ---- end of extension D5a ---- */

/* device <-> shadow pixel mapping (8.3, 7.4) of a shadow's resolution */
int32_t pdos_shadow_dev_to_px(uint8_t res, int32_t d);        /* L(d) = floor((10 d + 9) / 16) for LOGICAL */
int32_t pdos_shadow_px_to_dev(uint8_t res, int32_t p);        /* floor(16 p / 10) for LOGICAL */
PresentRect pdos_shadow_map_rect(uint8_t res, int32_t l, int32_t t, int32_t r, int32_t b);
/* the logical size of a device size: ceil(dev * 10 / 16) */
int32_t pdos_shadow_logical_size(int32_t dev);

/* ---- unexplained events (7.6) --------------------------------------------------------------------- */
typedef struct PdosUnexplained {
    uint8_t kind;
    uint16_t key;
    uint16_t op;
    int32_t l, t, r, b;
    uint16_t probe;            /* the innermost open probe row, 0xFFFF: none */
    uint8_t rule_set;          /* extension D6a: the rule set of the shadow concerned */
} PdosUnexplained;
uint32_t pdos_shadow_unexplained(void);
/* extension D6a: the count of one rule set (the sum of both is pdos_shadow_unexplained) */
uint32_t pdos_shadow_unexplained_rs(int rule_set);
const PdosUnexplained *pdos_shadow_unexplained_at(int i);     /* the last 16, oldest first */
int pdos_shadow_unexplained_kept(void);

#endif /* PDOS_SHADOW_H */
