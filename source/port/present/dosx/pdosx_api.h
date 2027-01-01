/*
 * pdosx_api.h - the DOS profile's three driver instances seen from outside present/dos (MODERN-52;
 * docs/dos-gfx-ega-record.md 14).  Instance 0 is present/dos itself (the VGA driver), instances 1 (EGA) and 2 (the
 * PC-98's) its copies under gen/dos/instances.py's namespaces.  Each instance runs from the run's start (it listens
 * to every event and probe, as the other graphics profiles do), so a switch of the DOS driver shows the chosen
 * driver's picture at once; the present layer registers pdosx_profile, which hands the observer's input to every
 * instance in use and takes the picture, the pointer and the input's answers from the selected one.
 *
 * The code outside present/dos that calls an instance's functions does so through a table (PdosxApi) of each
 * instance's entries; pdosx_route.h's macros send a call to the selected instance (pdosx_cur), the map layer's to
 * the instance the map layer is bound to (pdosx_map), and a call every instance must see to all of them.
 */
#ifndef PDOSX_API_H
#define PDOSX_API_H

#include <stdint.h>

#include "dos/pdos_adapt.h"
#include "dos/pdos_aplay.h"
#include "dos/pdos_bsync.h"
#include "dos/pdos_common.h"
#include "dos/pdos_compose.h"
#include "dos/pdos_draw.h"
#include "dos/pdos_ega.h"
#include "dos/pdos_glyph.h"
#include "dos/pdos_mach.h"
#include "dos/pdos_pal.h"
#include "dos/pdos_pend.h"
#include "dos/pdos_rdlg.h"
#include "dos/pdos_reskin.h"
#include "dos/pdos_scn_city.h"
#include "dos/pdos_scn_slots.h"
#include "dos/pdos_seq.h"
#include "dos/pdos_shadow.h"
#include "dos/pdos_shapes.h"
#include "dos/pdos_shapes98.h"
#include "dos/pdos_ublink.h"
#include "dos/pdos_ui.h"
#include "profile.h"

struct ObsProbe;

#define PDOSX_INSTANCES 3
enum { PDOSX_VGA = 0, PDOSX_EGA = 1, PDOSX_P98 = 2 };

typedef struct PdosxApi {
    const PresentProfile *profile;
    /* the filter stage (present/input.c) */
    int (*adapt_filter)(const HostEvent *ev, HostEvent *out, int max);
    int (*adapt_note)(const HostEvent *ev);
    int (*pend_release)(HostEvent *out, int max, uint64_t now_us);
    void (*seq_note_press)(void);
    int (*seq_autocontinue_release)(struct HostEvent *out, int max, uint64_t now_us);
    void (*seq_set_autocontinue)(int on);
    /* the Birth synchronisation */
    int (*bsync)(PdosBsync *out);
    const char *(*bsync_name)(int phase);
    /* the present layer, windowless play, the slot screens */
    int (*profile_handoff)(void);
    const char *(*reskin_diag)(void);
    const char *(*reskin_diag2)(void);
    int (*reskin_a_rects)(PresentRect *out, int max);
    int (*reskin_a_rects_drop)(PresentRect *out, uint8_t *drop, int max);
    const PdosRBar *(*reskin_bar)(int32_t *x, int32_t *y, const PdosSurf **s);
    int (*reskin_bar_ext)(int32_t fx, int32_t fy, uint32_t *xrgb);
    int (*reskin_hidden_wnds)(uint16_t *out, int max);
    int (*reskin_popup_hidden)(int level);
    int (*reskin_popups_shown)(PresentRect *excl, int max);
    uint32_t (*r_cover_gen)(void);
    int (*r_covers)(PresentRect *out, int max, int closing);
    int (*compose_n_scale)(void);
    void (*compose_under_want)(const PresentRect *r, int n);   /* PARITY-WM */
    const uint32_t *(*compose_under)(const PresentFrame *a, const PresentRect *box, int32_t *pitch);
    void (*slots_close)(void);
    int (*slots_input)(const PdosSlotsIn *in, char name[13]);
    int (*slots_live)(void);
    int (*slots_open)(void);
    int (*slots_pending)(void);
    /* the map layer (present/map) */
    void (*aplay_set_zoom_area)(int on, int32_t l, int32_t t, int32_t r, int32_t b);
    void (*compose_core_present)(PresentRect r);
    void (*compose_elem_remove)(uint16_t id, int canvas);
    int (*compose_elem_set)(const PdosElem *e);
    int (*compose_kind)(void);
    void (*compose_reset)(void);
    PdosMach *(*ma)(void);
    PdosPlay *(*play)(void);
    void (*p98_fill)(PdosPort *p, int32_t x, int32_t y, int32_t w, int32_t h, uint8_t colour);
    void (*put)(PdosPort *p, int32_t x, int32_t y, uint8_t v, int op, PresentRect *bb);
    void (*put_row)(PdosPort *p, int32_t x, int32_t y, const uint8_t *v, int32_t n, PresentRect *bb);
    void (*recolour)(PdosPort *p, int16_t x, int16_t y, uint16_t w, uint16_t h, uint8_t old, uint8_t nw);
    PresentRect (*sprite_clipped)(PdosPort *p, int16_t x, int16_t y, const PdosShape *sh);
    int (*ega_active)(void);
    int16_t (*line_height)(int font);
    void (*text_shadow)(PdosPort *p, const uint8_t *s, int16_t x, int16_t y, uint16_t colour);
    int16_t (*text_t)(PdosPort *p, const uint8_t *s, int16_t x, int16_t y, uint16_t colour);
    int16_t (*text_width)(const PdosPort *p, const uint8_t *s);
    void (*truncate)(const PdosPort *p, uint8_t *s, int16_t maxw);
    void (*port_init)(PdosPort *p, PdosSurf *s, int k);
    void (*surf_dirty)(PdosSurf *s, int32_t l, int32_t t, int32_t r, int32_t b);
    void (*surf_free)(PdosSurf *s);
    void (*surf_init)(PdosSurf *s, int32_t w, int32_t h, int page);
    PresentRect (*surf_take_damage)(PdosSurf *s);
    const uint8_t *(*play_rgb8)(PdosPlay *p, const PdosDac *d, uint32_t *gen);
    void (*rdlg_set_unit)(void (*fn)(int civ, int unit, PdosSurf *dst, int32_t dx, int32_t dy,
                                     const PresentRect *clip));
    void (*city_set_map)(const PdosCityMap *m);
    const struct ObsProbe *(*shadow_context)(uint16_t key);
    void *(*shadow_ctx)(PdosShadow *s);
    unsigned (*shadow_dropping)(uint8_t kind, uint16_t key);
    PdosShadow *(*shadow_find)(uint8_t kind, uint16_t key, int rule_set);
    PdosShadow *(*shadow_get)(uint8_t kind, uint16_t key, int rule_set, int logical_bitmap);
    int (*shadow_hooks)(const char *owner, const PdosShadowHooks *h, void *ctx);
    int (*shadow_macros)(const char *owner, const PdosMacro *m, int n);
    int (*shadow_rule_set)(const PdosShadow *s);
    PdosSurf *(*shadow_surf)(PdosShadow *s);
    uint32_t (*shadow_unexplained_rs)(int rule_set);
    void (*shadow_unhook)(const char *owner);  /* MODERN-52: the map layer's move */
    int (*shadow_depth)(void);
    const PdosShape *(*shape)(int family, int index);
    uint8_t (*shapes98_civ_colour)(int civ);
    const PdosShapeStore *(*shapes98_store)(void);
    const PdosUb *(*ub)(void);
    void (*outline)(PdosPort *p, int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c);
} PdosxApi;

extern const PdosxApi pdosx_api0, pdosx_api1, pdosx_api2;   /* pdosx_api0.c .. 2.c (pdosx_api.inc) */
extern const PdosxApi *pdosx_cur;              /* the selected instance's (the picture's) */
extern const PdosxApi *pdosx_map;              /* the instance the map layer draws into */

/* the profile the present layer registers for the DOS profile (pdosx.c) */
extern const PresentProfile pdosx_profile;

/* civ64 (before the observer starts): the instances in use besides instance 0 (bit 1 EGA, bit 2 PC-98) and the
 * one shown; unit tests leave instance 0 alone, as before MODERN-52 */
void pdosx_enable(unsigned mask, int selected);
unsigned pdosx_enabled(void);                  /* bit i: instance i in use (bit 0 always) */
/* the instance shown from now (0..2, an enabled one; else nothing changes): 1 when it changed.  The present layer
 * calls it between ticks (present_tick_at), then redraws the window */
int pdosx_select(int i);
/* MODERN-52: the instance the map layer is bound to (pdosx_map outside the instances' calls); bind_map moves the
 * pointer only (pmap_model_move does the rest) */
int pdosx_map_index(void);
void pdosx_bind_map(int i);
int pdosx_selected(void);                      /* also pdos_inst.h, for the instances themselves */

/* the selected instance's filter stage, as functions (present/input.c's tables name them) */
int pdosx_adapt_filter_sel(const HostEvent *ev, HostEvent *out, int max);
int pdosx_adapt_note_sel(const HostEvent *ev);
int pdosx_pend_release_sel(HostEvent *out, int max, uint64_t now_us);

/* the calls every instance must see (pdosx_route.h); a value is the selected instance's */
void pdosx_seq_note_press_all(void);
void pdosx_seq_set_autocontinue_all(int on);
void pdosx_aplay_set_zoom_area_all(int on, int32_t l, int32_t t, int32_t r, int32_t b);
void pdosx_compose_core_present_all(PresentRect r);
void pdosx_rdlg_set_unit_all(void (*fn)(int civ, int unit, PdosSurf *dst, int32_t dx, int32_t dy,
                                        const PresentRect *clip));
void pdosx_city_set_map_all(const PdosCityMap *m);
int pdosx_slots_open_all(void);
void pdosx_slots_close_all(void);
int pdosx_slots_input_all(const PdosSlotsIn *in, char name[13]);

#endif /* PDOSX_API_H */
