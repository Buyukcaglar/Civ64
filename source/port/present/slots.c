/*
 * slots.c - the bridge of the DOS Save/Load slot screens (extension SL; slots.h; present/dos/pdos_scn_slots.h).
 * Portable C (DESIGN.md 1).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dos/pdos_compose.h"
#include "dos/pdos_scn_slots.h"
#include "host.h"
#include "input.h"
#include "modern/pmst.h"
#include "pmod.h"
#include "observe.h"
#include "present.h"
#include "pamiga_profile.h"
#include "pamiga_slots.h"
#include "patari.h"
#include "psnes_profile.h"
#include "psnes_slots.h"
#include "slots.h"
#include "w16_obs.h"
#include "dosx/pdosx_route.h"            /* MODERN-52: the DOS profile's instances (after the DOS headers) */

/* Windows virtual keys (the host's; HostEvent.vk's low byte) */
#define VK_SHIFT_ 0x10u
#define VK_CONTROL_ 0x11u
#define VK_MENU_ 0x12u
#define VK_PAUSE_ 0x13u
#define VK_CAPITAL_ 0x14u
#define VK_ESCAPE_ 0x1Bu
#define VK_SPACE_ 0x20u
#define VK_PRIOR_ 0x21u              /* PgUp; 0x22 PgDn, 0x23 End, 0x24 Home, 0x25 Left */
#define VK_UP_ 0x26u
#define VK_RIGHT_ 0x27u
#define VK_DOWN_ 0x28u
#define VK_INSERT_ 0x2Du
#define VK_DELETE_ 0x2Eu
#define VK_RETURN_ 0x0Du
#define VK_F1_ 0x70u
#define VK_F12_ 0x7Bu
#define MK_LBUTTON_ 0x0001u
#define MK_RBUTTON_ 0x0002u

#if CIV_OBSERVER
static uint8_t g_alt;                /* VK_MENU delivered down */
static int g_backend;               /* 1 DOS, 2 Amiga, 3 Atari, 4 SNES, 5 Modern (MODERN-17); chooser-local */
/* A synchronous chooser cannot post into the core. Preserve raw releases
 * borrowed from ordinary native input until the next input-taking sync. No
 * ordinary native keydown runs inside this loop, so at most one physical
 * release per virtual key can be pending (even if both profiles own it). */
static HostEvent g_release[256];
static uint8_t g_release_live[256],g_release_order[256];
static unsigned g_release_head,g_release_count;
static uint8_t g_entry_keys[256];

static void keep_release(const HostEvent *e,const HostEvent *out,int n)
{
    unsigned vk=e->vk&255u;
    if(n!=1||out->type!=HOST_EV_KEYUP||out->vk!=e->vk||out->scan!=e->scan||
       out->frame!=PI_FRAME_WINDOWS||g_release_live[vk])return;
    g_release[vk]=*out;g_release_live[vk]=1;
    g_release_order[(g_release_head+g_release_count)&255u]=(uint8_t)vk;
    g_release_count++;
}

static int inherited_key(const HostEvent *e)
{
    HostEvent out;int amiga,atari,snes,modern,n;
    if(e->type!=HOST_EV_KEYDOWN&&e->type!=HOST_EV_KEYUP)return 0;
    amiga=pamiga_input_owned(e);atari=patari_input_owned(e);snes=psnes_input_owned(e);
    modern=pmst_key_held(e);            /* MODERN-17: a key held from Modern's screens */
    if(e->type==HOST_EV_KEYUP) {
        if(amiga){n=pamiga_input_filter(e,&out,1);keep_release(e,&out,n);}
        if(atari){n=patari_input_filter(e,&out,1);keep_release(e,&out,n);}
        if(snes){n=psnes_input_filter(e,&out,1);keep_release(e,&out,n);}
        if(modern){n=pmst_input_filter(e,&out,1);keep_release(e,&out,n);}
    }
    return amiga||atari||snes||modern;
}

static int native_slot_key(const HostEvent *e)
{
    int amiga=pamiga_slots_key_filter(e),atari=patari_slots_key_filter(e),snes=psnes_slots_key_filter(e);
    int modern=pmst_slots_key_filter(e);
    return amiga||atari||snes||modern;
}

static int entry_key(const HostEvent *e)
{
    unsigned vk;int inherited,slot;HostEvent raw;
    if(e->type!=HOST_EV_KEYDOWN&&e->type!=HOST_EV_KEYUP)return 0;
    vk=e->vk&255u;if(!g_entry_keys[vk])return 0;
    if(e->type==HOST_EV_KEYDOWN)return 1;
    g_entry_keys[vk]=0;inherited=inherited_key(e);slot=native_slot_key(e);
    if(!inherited&&!slot){raw=*e;raw.frame=PI_FRAME_WINDOWS;keep_release(e,&raw,1);}
    return 1;
}

/* a key press as R:1D05:0AC9 gives it to the menu: 1 with *in set, 0 for a key with no DOS code */
static int key_in(const HostEvent *ev, PdosSlotsIn *in)
{
    unsigned vk = ev->vk & 0xFFu;
    unsigned ch = (ev->type == HOST_EV_CHAR) ? (ev->ch & 0xFFu) : ((ev->ch & 0x8000u) != 0u ? (ev->ch & 0xFFu) : 0u);
    memset(in, 0, sizeof *in);
    if (ev->type == HOST_EV_KEYDOWN) {
        if (vk == VK_MENU_) {
            g_alt = 1u;
            return 0;
        }
        if (vk == VK_SHIFT_ || vk == VK_CONTROL_ || vk == VK_CAPITAL_ || vk == VK_PAUSE_) {
            return 0;
        }
        if (g_alt) {                                              /* BIOS Alt+letter: the scan code, byte 0 */
            in->kind = vk == 'H' ? PDOS_SLOTS_IN_ALT_H : vk == 'V' ? PDOS_SLOTS_IN_ALT_V : PDOS_SLOTS_IN_HOTKEY;
            return 1;
        }
        if (vk == VK_UP_) {
            in->kind = PDOS_SLOTS_IN_UP;                          /* 4800h */
            return 1;
        }
        if (vk == VK_DOWN_) {
            in->kind = PDOS_SLOTS_IN_DOWN;                        /* 5000h */
            return 1;
        }
        if (ch == 0u && (vk == VK_RETURN_ || vk == VK_ESCAPE_ || vk == VK_SPACE_)) {
            ch = vk;                                              /* a key whose character the host dropped */
        }
    }
    if (ch != 0u) {
        if (ch == 0x0Du || ch == 0x20u) {
            in->kind = PDOS_SLOTS_IN_CHOOSE;
        } else if (ch == 0x1Bu) {
            in->kind = PDOS_SLOTS_IN_ESCAPE;
        } else {
            in->kind = PDOS_SLOTS_IN_HOTKEY;
            in->key = (uint8_t)ch;
        }
        return 1;
    }
    if (ev->type == HOST_EV_KEYDOWN && ((vk >= VK_PRIOR_ && vk <= VK_RIGHT_) || vk == VK_INSERT_ ||
                                        vk == VK_DELETE_ || (vk >= VK_F1_ && vk <= VK_F12_))) {
        in->kind = PDOS_SLOTS_IN_HOTKEY;                          /* a scan code: the low byte 0 */
        return 1;
    }
    return 0;
}

static void point(const HostEvent *ev, PdosSlotsIn *in)
{
    if (ev->frame == PI_FRAME_N) {
        int k = pdos_compose_n_scale();               /* OPT-GFX-PC98-03: the 640 x 400 N frame's points */
        in->x = k == 2 ? (int16_t)(ev->x >= 0 ? ev->x / 2 : (ev->x - 1) / 2) : ev->x;
        in->y = k == 2 ? (int16_t)(ev->y >= 0 ? ev->y / 2 : (ev->y - 1) / 2) : ev->y;
    } else {
        in->x = -1;                                               /* not a point of the slot screen */
        in->y = -1;
    }
}
#endif

int present_slots_begin(int save)
{
#if CIV_OBSERVER
    int r = 0;
    if (!W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
        return 0;
    }
    g_backend=0;
    if(present_profile_visible()==PRESENT_PROFILE_WINDOWS &&
       pmst_slots_pending()==(save?2:1)) {
        r=pmst_slots_open();if(r)g_backend=5;   /* MODERN-17: Modern's Load and Save pages */
    } else if(present_profile_visible()==PRESENT_PROFILE_SNES &&
       psnes_slots_pending()==(save?PSNES_SLOTS_SAVE:PSNES_SLOTS_LOAD)&&psnes_slots_page_ok(save)) {
        r=psnes_slots_open();if(r)g_backend=4;
    } else if(present_profile_visible()==PRESENT_PROFILE_ATARI_ST &&
       patari_slots_pending()==(save?PATARI_SLOTS_SAVE:PATARI_SLOTS_LOAD)) {
        r=patari_slots_open();if(r)g_backend=3;
    } else if(present_profile_visible()==PRESENT_PROFILE_AMIGA &&
       pamiga_slots_pending()==(save?PAMIGA_SLOTS_SAVE:PAMIGA_SLOTS_LOAD)) {
        r=pamiga_slots_open();if(r)g_backend=2;
    } else if (present_profile_visible() == PRESENT_PROFILE_DOS &&
        pdos_slots_pending() == (save ? PDOS_SLOTS_SAVE : PDOS_SLOTS_LOAD)) {
        r = pdos_slots_open();
        g_alt = 0u;
        if(r)g_backend=1;
    }
    W16_OBS_GUARD_END();
    return r;
#else
    (void)save;
    return 0;
#endif
}

int present_slots_event(const HostEvent *ev0, char name[13])
{
#if CIV_OBSERVER
    PdosSlotsIn in;
    HostEvent pad;
    const HostEvent *ev = &pad;
    int r = PRESENT_SLOTS_GOING;
    int have = 0;
    if (ev0 == NULL || name == NULL) {
        return PRESENT_SLOTS_GOING;
    }
    /* KEYPAD-NAV: this loop takes host input itself (no sync of the game runs), so the keypad's navigation keys
     * become the dedicated keys here (input.h pi_keypad_nav): in the DOS, SNES and Modern slot lists, which have
     * no text field.  The Amiga's and the Atari ST's pages keep the host's keys (their replay name is typed on
     * the same page).  A release follows its press, also one from before this screen. */
    pad = *ev0;
    (void)pi_keypad_nav(&pad, g_backend == 1 || g_backend == 4 || g_backend == 5);
    if(g_backend>=2&&g_backend<=5) {
        if(ev->type==HOST_EV_QUIT)return PRESENT_SLOTS_CANCELLED;
        if(!W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER,W16_OBS_OTHER_COMMAND))return PRESENT_SLOTS_GOING;
        if(!present_slots_key_filter(ev)&&!inherited_key(ev))
            r=g_backend==5?pmst_slots_input(ev,name):
              g_backend==4?psnes_slots_input(ev,name):
              g_backend==3?patari_slots_input(ev,name):pamiga_slots_input(ev,name);
        W16_OBS_GUARD_END();return r;
    }
    memset(&in, 0, sizeof in);
    switch (ev->type) {
    case HOST_EV_KEYDOWN:
    case HOST_EV_CHAR:
        have = key_in(ev, &in);
        break;
    case HOST_EV_KEYUP:
        if ((ev->vk & 0xFFu) == VK_MENU_) {
            g_alt = 0u;
        }
        break;
    case HOST_EV_LBUTTONDOWN:
    case HOST_EV_RBUTTONDOWN:
        in.kind = PDOS_SLOTS_IN_PRESS;
        in.right = (uint8_t)(ev->type == HOST_EV_RBUTTONDOWN);
        point(ev, &in);
        have = 1;
        break;
    case HOST_EV_MOUSEMOVE:
        in.kind = PDOS_SLOTS_IN_MOVE;
        point(ev, &in);
        have = 1;
        break;
    case HOST_EV_LBUTTONUP:
    case HOST_EV_RBUTTONUP: {
        uint16_t gone = ev->type == HOST_EV_LBUTTONUP ? MK_LBUTTON_ : MK_RBUTTON_;
        in.kind = PDOS_SLOTS_IN_RELEASE;
        in.held = (uint8_t)((ev->buttons & (uint16_t)(MK_LBUTTON_ | MK_RBUTTON_) & (uint16_t)~gone) != 0u);
        point(ev, &in);
        have = 1;
        break;
    }
    case HOST_EV_QUIT:
        return PRESENT_SLOTS_CANCELLED;                           /* the back end keeps it for the core */
    default:
        break;
    }
    if (!have) {
        return PRESENT_SLOTS_GOING;
    }
    if (!W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
        return PRESENT_SLOTS_GOING;
    }
    if (!pdos_slots_live()) {
        r = PRESENT_SLOTS_CANCELLED;
    } else {
        int k = pdos_slots_input(&in, name);
        r = k == PDOS_SLOTS_CHOSEN ? PRESENT_SLOTS_CHOSEN
            : k == PDOS_SLOTS_CANCEL ? PRESENT_SLOTS_CANCELLED : PRESENT_SLOTS_GOING;
    }
    W16_OBS_GUARD_END();
    return r;
#else
    (void)ev0;
    (void)name;
    return PRESENT_SLOTS_CANCELLED;
#endif
}

int present_slots_key_filter(const HostEvent *ev)
{
#if CIV_OBSERVER
    return entry_key(ev)||native_slot_key(ev);
#else
    (void)ev;return 0;
#endif
}

int present_slots_native(void)
{
#if CIV_OBSERVER
    return g_backend>=2&&g_backend<=5;
#else
    return 0;
#endif
}

int present_slots_entry_event(const HostEvent *e0)
{
#if CIV_OBSERVER
    HostEvent raw,pad;const HostEvent *e=&pad;
    if(!e0||!present_slots_native()||(e0->type!=HOST_EV_KEYDOWN&&
       e0->type!=HOST_EV_KEYUP&&e0->type!=HOST_EV_CHAR))return 0;
    if(!W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER,W16_OBS_OTHER_COMMAND))return 0;
    /* KEYPAD-NAV: these events are taken here and nowhere else; a keypad key's release is given as its press
     * was (input.h pi_keypad_nav), a press from before the page stays the host's (it acts on nothing). */
    pad=*e0;(void)pi_keypad_nav(&pad,0);
    /* Pre-opening keyboard actions cannot act on a newer chooser/page.
     * Ups still release their original native owner or a raw core-held key. */
    if(e->type==HOST_EV_KEYUP&&!present_slots_key_filter(e)&&!inherited_key(e)) {
        raw=*e;raw.frame=PI_FRAME_WINDOWS;keep_release(e,&raw,1);
    }
    W16_OBS_GUARD_END();return 1;
#else
    (void)e0;return 0;
#endif
}

void present_slots_entry_finish(void)
{
#if CIV_OBSERVER
    unsigned vk;
    if(!present_slots_native())return;
    /* The native loop keeps this host window's focus. Only already delivered
     * physical holds are blocked; arrival owns held-back modifiers/chords. */
    for(vk=0;vk<256u;vk++)if(pi_arrive_key_held(vk))g_entry_keys[vk]=1;
#endif
}

void present_slots_reset(void)
{
#if CIV_OBSERVER
    g_backend=0;g_alt=0;g_release_head=g_release_count=0;
    memset(g_release_live,0,sizeof g_release_live);
    memset(g_entry_keys,0,sizeof g_entry_keys);
#endif
}

int present_slots_release(HostEvent *out,int max)
{
#if CIV_OBSERVER
    int n=0;
    if(!out)return 0;
    while(n<max&&g_release_count) {
        unsigned vk=g_release_order[g_release_head];
        out[n++]=g_release[vk];g_release_live[vk]=0;
        g_release_head=(g_release_head+1u)&255u;g_release_count--;
    }
    return n;
#else
    (void)out;(void)max;return 0;
#endif
}

int present_slots_tick(void)
{
#if CIV_OBSERVER
    int r = PRESENT_SLOTS_GOING;
    if (!W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
        return PRESENT_SLOTS_GOING;
    }
    present_tick_flush(w16q_now_us());
    if(g_backend==5 && (present_profile_visible()!=PRESENT_PROFILE_WINDOWS||!present_modern_active())) {
        pmst_slots_close();r=PRESENT_SLOTS_SWITCHED;   /* MODERN-17: Modern left: the host's chooser */
    } else if(g_backend==4 && present_profile_visible()!=PRESENT_PROFILE_SNES) {
        psnes_slots_close();r=PRESENT_SLOTS_SWITCHED;
    } else if(g_backend==3 && present_profile_visible()!=PRESENT_PROFILE_ATARI_ST) {
        patari_slots_close();r=PRESENT_SLOTS_SWITCHED;
    } else if(g_backend==2 && present_profile_visible()!=PRESENT_PROFILE_AMIGA) {
        pamiga_slots_close();r=PRESENT_SLOTS_SWITCHED;
    } else if (g_backend<2 && present_profile_visible() != PRESENT_PROFILE_DOS) {
        pdos_slots_close();                                       /* a switch: the host's chooser takes over */
        r = PRESENT_SLOTS_SWITCHED;
    }
    W16_OBS_GUARD_END();
    return r;
#else
    return PRESENT_SLOTS_SWITCHED;
#endif
}

void present_slots_end(void)
{
#if CIV_OBSERVER
    if (W16_OBS_GUARD_BEGIN(W16_OBS_IN_OTHER, W16_OBS_OTHER_COMMAND)) {
        pdos_slots_close();
        pamiga_slots_close();
        patari_slots_close();
        psnes_slots_close();
        pmst_slots_close();
        g_backend=0;
        g_alt = 0u;
        W16_OBS_GUARD_END();
    }
#endif
}
