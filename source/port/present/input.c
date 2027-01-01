/*
 * input.c - the filter stage of the presentation's input (input.h; extension prompt 5.6 I2..I6;
 * claude/port/docs/verify/ext-d1-draft-A.md 10.1; draft C C.12.1).  host_sync.c calls it at the
 * input-taking sync points, inside the observer's guard, for each host event the arrival stage put
 * into the back end's ring, and once per such sync for area C's released translations; it returns
 * the events host_sync.c posts (O4: no presentation code posts).
 *
 * Dispatch by the frame stamped at arrival (not the one visible at the sync, so a switch between
 * arrival and sync cannot misplace a click): frames 0 and 3 pass unchanged (I2), 1 and 2 go to area
 * C's adapter, 4 to area D's ring translation; while the DOS profile is registered, a later part of
 * an action area C decided on frame 1 or 2 goes to C whatever its own frame (C-11, RV2-5).  From D4c1
 * the adapter and the note are area C's pdos_adapt_filter and pdos_adapt_note (dos/pdos_adapt.h: the
 * adapter rows of the DOS intro, title box and Birth, the pairing rule); from M on frame 4
 * goes to the map layer's pmap_filter_ring (D 12.2), which replaced D3's consuming stub.  The whole stage is observer code: under CIV_OBSERVER 0 nothing
 * here is compiled and host_sync.c posts the ring directly (draft A 9).  Portable C (prompt 1).
 * Extension D4b4: the filter notes the key and left-button presses it returns to the sequencer
 * (pdos_seq_note_press; the Birth auto-continue, the user's exception to I1/T3, pdos_seq.h).  Extension
 * D4c2: the default pending release is area C's pending translations (dos/pdos_pend.h, I4, C.13), which
 * release one waiting step per input-taking sync and then call D4b4's Birth auto-continue.
 * MODERN-16: while Modern's startup screens are shown (and for the keys and presses they took) their filter owns
 * the input (modern/pmst.h: frame 8), and their queued choices are released here.
 */
#include <stddef.h>
#include <stdint.h>

#include "dos/pdos_adapt.h"
#include "dos/pdos_fce.h"
#include "dos/pdos_pend.h"
#include "dos/pdos_seq.h"
#include "input.h"
#include "modern/pmst.h"
#include "pamiga_profile.h"
#include "patari.h"
#include "psnes_profile.h"
#include "pmap.h"
#include "present.h"
#include "pspeed.h"                            /* PERF-68: the speed log's polls */
#include "slots.h"
#include "w16_obs.h"
#include "dosx/pdosx_route.h"            /* MODERN-52: the DOS profile's instances (after the DOS headers) */

#if CIV_OBSERVER

/* C.12.1: one host event gives at most PDOS_PEND_EVENTS events, within PI_MAX_OUT; area C's frame numbers
 * are PiFrame's (pdos_adapt.h may not include this header: gen/dos/registry.py's include rule) */
typedef char pi_adapt_bound_ok[(PDOS_PEND_EVENTS <= PI_MAX_OUT) ? 1 : -1];
/* C.13.2 (D4c2): one released step and D4b4's two auto-continue events fit one release */
typedef char pi_release_bound_ok[(PDOS_PEND_EVENTS + 2 <= PI_MAX_OUT) ? 1 : -1];
typedef char pi_adapt_frames_ok[(PDOS_EVF_WINDOWS == PI_FRAME_WINDOWS && PDOS_EVF_N == PI_FRAME_N &&
                                 PDOS_EVF_A == PI_FRAME_A && PDOS_EVF_LAYER == PI_FRAME_LAYER &&
                                 PDOS_EVF_RING == PI_FRAME_RING) ? 1 : -1];
/* D4cF (R5): the capture loss's release mark is the arrival stage's */
typedef char pi_adapt_lost_ok[(PDOS_CH_LOST == PI_CH_CAPTURE_LOST) ? 1 : -1];
/* extension FCE: the adapter's mark on Escape's character for a dialog (pdos_fce.h) is the one host_sync.c reads */
typedef char pi_adapt_dialog_ok[(PDOS_CHAR_TO_DIALOG == PI_CHAR_TO_DIALOG) ? 1 : -1];

/* the defaults: area C's note and adapter (D4c1), its pending translations as the pending release (D4c2:
 * pdos_pend_release, which calls D4b4's Birth auto-continue in turn), M's ring translation */
static const PiDispatch g_stubs = {pdos_adapt_note, pdos_adapt_filter, pdos_pend_release, pmap_filter_ring};
static PiDispatch g_disp = {pdos_adapt_note, pdos_adapt_filter, pdos_pend_release, pmap_filter_ring};
static uint32_t g_unknown;                     /* events with an unknown frame, consumed */

void present_input_set_dispatch(const PiDispatch *d)
{
    g_disp = d != NULL ? *d : g_stubs;
    if (g_disp.adapt_note == NULL) {
        g_disp.adapt_note = pdos_adapt_note;
    }
    if (g_disp.adapt_filter == NULL) {
        g_disp.adapt_filter = pdos_adapt_filter;
    }
    if (g_disp.pend_release == NULL) {
        g_disp.pend_release = pdos_pend_release;
    }
    if (g_disp.filter_ring == NULL) {
        g_disp.filter_ring = pmap_filter_ring;
    }
    g_unknown = 0u;
}

static int dos_registered(void)
{
    return present_profile(PRESENT_PROFILE_DOS) != NULL;
}

/* the n events to post (clamped to 0..max), their key and left-button presses noted to the DOS sequencer
 * (D4b4: the core's movie skip input; pdos_seq_note_press) */
static int to_post(const HostEvent *out, int n, int max)
{
    int i;
    n = n < 0 ? 0 : (n > max ? max : n);
    for (i = 0; i < n; i++) {
        if (out[i].type == HOST_EV_KEYDOWN || out[i].type == HOST_EV_LBUTTONDOWN) {
            pdos_seq_note_press();
        }
    }
    return n;
}

int present_input_filter(const HostEvent *ev, HostEvent *out, int max)
{
    int n;
    if (max < 1) {
        return 0;
    }
    pmst_note_input(ev);                       /* MODERN-17: the global skip ends the Modern Intro too */
    present_note_input(ev);                    /* MODERN-23: the player first */
    if(present_slots_key_filter(ev))return 0;
    if (present_profile(PRESENT_PROFILE_AMIGA) != NULL && pamiga_input_owned(ev))
        return to_post(out, pamiga_input_filter(ev, out, max), max);
    if (present_profile(PRESENT_PROFILE_ATARI_ST) != NULL && patari_input_owned(ev))
        return to_post(out, patari_input_filter(ev, out, max), max);
    if (present_profile(PRESENT_PROFILE_SNES) != NULL && psnes_input_owned(ev))
        return to_post(out, psnes_input_filter(ev, out, max), max);
    if (pmst_input_owned(ev))
        return to_post(out, pmst_input_filter(ev, out, max), max);   /* MODERN-16 */
    if (dos_registered() && ev->frame != PI_FRAME_N && ev->frame != PI_FRAME_A &&
        g_disp.adapt_note(ev)) {
        n = g_disp.adapt_filter(ev, out, max);  /* a part of an action C decided (C-11) */
        return to_post(out, n, max);
    }
    switch (ev->frame) {
    case PI_FRAME_ATARI_ST:
        n = patari_input_filter(ev, out, max);
        break;
    case PI_FRAME_AMIGA:
        n = pamiga_input_filter(ev, out, max);
        break;
    case PI_FRAME_SNES:
        n = psnes_input_filter(ev, out, max);
        break;
    case PI_FRAME_MODERN:
        n = pmst_input_filter(ev, out, max);  /* MODERN-16: the screens gone, a key passes, a point is dropped */
        break;
    case PI_FRAME_WINDOWS:
    case PI_FRAME_LAYER:
        out[0] = *ev;                          /* I2: the identity (frame 3 is a screen point) */
        return to_post(out, 1, max);
    case PI_FRAME_RING:
        n = g_disp.filter_ring(ev, out, max);  /* D 12.2 (M) */
        break;
    case PI_FRAME_N:
    case PI_FRAME_A:
        n = g_disp.adapt_filter(ev, out, max); /* C 12 */
        break;
    default:
        g_unknown++;                           /* an unknown frame: consumed, counted */
        return 0;
    }
    return to_post(out, n, max);
}

int present_input_release(HostEvent *out, int max)
{
    int n;
    pspeed_polled();                           /* PERF-68: the speed log: an input sync of the game */
    n=present_slots_release(out,max);
    if(n>0)return to_post(out,n,max);
    if (present_profile(PRESENT_PROFILE_ATARI_ST) != NULL && max > 0) {
        n = patari_input_release(out, max);
        if (n > 0) return to_post(out, n, max);
    }
    if (present_profile(PRESENT_PROFILE_AMIGA) != NULL && max > 0) {
        n = pamiga_input_release(out, max);
        if (n > 0) return to_post(out, n, max);
    }
    if (present_profile(PRESENT_PROFILE_SNES) != NULL && max > 0) {
        n = psnes_input_release(out, max);
        if (n > 0) return to_post(out, n, max);
    }
    if (max > 0) {
        n = pmst_input_release(out, max);      /* MODERN-16 */
        if (n > 0) return to_post(out, n, max);
    }
    if (!dos_registered() || max < 1) {
        return 0;
    }
    n = g_disp.pend_release(out, max, w16q_now_us());
    return n < 0 ? 0 : (n > max ? max : n);
}

uint32_t present_input_unknown(void)
{
    return g_unknown;
}

#else
typedef int present_input_unused_t;            /* CIV_OBSERVER 0: no filter stage (draft A 9) */
#endif /* CIV_OBSERVER */
