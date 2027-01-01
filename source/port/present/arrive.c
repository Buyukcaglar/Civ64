/*
 * arrive.c - the arrival stage of the presentation's input (input.h; extension prompt 5.6 I2, I7, I8,
 * 5.7, 5.11; DESIGN.md 12.2, 12.5; claude/port/docs/verify/ext-d1-draft-A.md 10.1, 10.2).  Always
 * compiled (RV1-13): the Win32 back end and the harness's 7.8 mode run their host input through the
 * same code (decision K4), and S2's 7.2 tests through hw_window_message stay its regression guard.
 *
 * Phase S2's rules, moved here from host_win32.c:
 * - Alt+Enter is a host chord (full screen): neither its Alt nor its Enter press, repeats or
 *   releases reach the game; an Alt press is held back until the next key event shows whether it
 *   belongs to a chord; another key while Alt is down delivers the Alt press first; Alt released
 *   alone delivers its press and release together; a mouse press delivers a held Alt first; focus
 *   loss drops a held Alt (FIDELITY F101).
 * - Focus loss releases every delivered key, with a Tab press first while a delivered Alt is down
 *   (review P5MT-2).  Capture loss releases the buttons where the mouse was last seen (extension D4cF:
 *   each such release marked HostEvent.ch PI_CH_CAPTURE_LOST, input.h).
 * - A press outside the image is not delivered, nor its release; buttons swallowed so are left out
 *   of the button state of later moves; a release outside after a press inside is delivered at the
 *   clamped point (5.7, F100).
 * Phase D3 adds:
 * - the modifier hold rule (decision K3): a Ctrl or Shift press, and its repeats, is held back like
 *   Alt while Alt is up; the chord Ctrl+Shift+Backspace (the graphics profile) consumes the held
 *   presses, its key's press, repeats and release and the held keys' later releases; another key
 *   or a mouse press delivers the held presses first, in press order; a held key released alone is
 *   delivered with its press, after the presses held before it; a Backspace already delivered down
 *   makes no chord; Alt+Enter serves only the held Alt; while a Ctrl or Shift press is held back its
 *   MK_CONTROL / MK_SHIFT bit is cleared in mouse moves and releases (RV1-15); a press carries the
 *   host's bits; a press that is not delivered (F100) leaves the held presses held;
 * - HostEvent.frame on every event (K5): the visible profile's input frame, or for the map layer
 *   (M) 3 and 4;
 * - the press latch (RV2-3): a delivered button press fixes the class of its action (ring, layer
 *   view, or off the layer) until its release; capture loss releases the held buttons with their
 *   class (focus loss releases keys only, as in S2).
 * Phase M adds (claude/port/docs/verify/ext-d1-draft-D.md 12.3, 13):
 * - the zoom chords Ctrl+Shift+Plus (VK_OEM_PLUS, VK_ADD), Ctrl+Shift+Minus (VK_OEM_MINUS,
 *   VK_SUBTRACT) and Ctrl+Shift+0 ('0', VK_NUMPAD0), taken as Ctrl+Shift+Backspace is; only a press
 *   without the repeat bit gives the command;
 * - the wheel (I8): over the map (pmap_hit) its deltas accumulate, each full 120 one zoom step,
 *   forward in, with the wheel's point as the anchor; elsewhere it is ignored and the sum clears.
 * Extension UX1 (the user's direction of 2026-10-15 about 14:03 UTC) adds:
 * - Alt+F4 is a host chord (PI_CMD_CLOSE: the back end's exit, with its warning in the game), taken
 *   exactly as Alt+Enter: only a press with the host's Alt (PI_ALT) and without the repeat bit gives
 *   the command; the held Alt it serves, F4's press, repeats and release never reach the game, so
 *   the emulated USER no longer turns it into SC_CLOSE (P4-5, FIDELITY F78); an F4 already
 *   delivered down makes no chord.
 * Extension UX4 (begin; the user's M-3 result of 2026-10-16: "Ctrl+Shift+0 is not working both on numlock and
 * keyboard row"; docs/ext-UX4-record.md) adds, for the keypad's 0:
 * - the key is the zoom reset also as VK_INSERT with the keypad's own scan code 0x52 (not extended): Windows
 *   gives VK_NUMPAD0 only while Num Lock is on and Shift is up, so with Ctrl+Shift down the key always arrives
 *   as VK_INSERT (the gray Insert key, 0x52 extended, stays a key of the game);
 * - with Num Lock on and Shift down, Windows releases Shift itself just before the keypad key (a system
 *   keystroke, PiKey.fake): that release is held back until the next event; when the next event is the keypad
 *   0 making the reset chord, the release is dropped (Shift stays down for the chord and serves it), else it
 *   is taken first, exactly as it was before UX4.
 * Extension UX4 (end).
 * Extension UX4b (begin; the user's choice of 2026-10-16 about 15:05 UTC: "Add Ctrl+Shift+Home";
 * docs/ext-UX4b-record.md) adds Ctrl+Shift+Home as one more key of the zoom reset, taken exactly as Ctrl+Shift+0:
 * VK_HOME whatever its scan code, so the gray Home key (0x47 extended, 0x147 in PiKey.scan) and the keypad's 7
 * with Num Lock off (0x47) both count.  With Num Lock on, Shift turns the keypad's 7 into Home only after
 * Windows' own Shift release (UX4's held-back release), which is taken first: Shift is then up, so no chord, and
 * Ctrl, Shift, its release and Home reach the game as before (the keypad's 7 stays a digit key).  Home without
 * both Ctrl and Shift, or with Alt, reaches the game unchanged.
 * Extension UX4b (end).
 * State in, events out: nothing here touches the emulation (the back end posts nothing; host_sync.c
 * posts at the game's polls, after the filter stage).  Portable C (prompt 1).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "input.h"
#include "pmap.h"
#include "present.h"
#include "w16_obs.h"

/* virtual keys and MK_ flags (windows.h 3.1) */
#define PI_VK_BACK 0x08u
#define PI_VK_TAB 0x09u
#define PI_VK_RETURN 0x0Du
#define PI_VK_SHIFT 0x10u
#define PI_VK_CONTROL 0x11u
#define PI_VK_MENU 0x12u
#define PI_VK_F4 0x73u
/* extension UX4 (begin): the keypad's 0 as VK_INSERT (kbd.h: the keypad's scan codes 0x47..0x53 without the
 * extended flag; the gray Insert key is 0x52 with it, 0x152 in PiKey.scan) */
#define PI_VK_INSERT 0x2Du
#define PI_SCAN_PAD0 0x52u
/* extension UX4 (end) */
/* extension UX4b (begin): Home (the gray key 0x47 extended, the keypad's 7 without Num Lock 0x47) */
#define PI_VK_HOME 0x24u
/* extension UX4b (end) */
#define PI_MK_LBUTTON 0x0001u
#define PI_MK_RBUTTON 0x0002u
#define PI_MK_SHIFT 0x0004u
#define PI_MK_CONTROL 0x0008u
#define PI_MK_BUTTONS (PI_MK_LBUTTON | PI_MK_RBUTTON)
#define PI_WHEEL_DELTA 120            /* WHEEL_DELTA: one notch */

/* a modifier press held back (Alt, Ctrl, Shift: each at most once), in press order */
typedef struct Held {
    uint16_t vk;
    uint16_t scan;
    uint8_t served;           /* a chord used it: its press and release are not delivered */
    uint8_t blocked;          /* first pressed while the displayed handoff was inert */
} Held;
static Held g_held[3];
static int g_nheld;
static uint16_t g_down[256];  /* keys delivered down: 1 + scan code (+0x100 extended) */
static uint8_t g_key_frame[256], g_key_live[256]; /* delivered key actions retain their arrival frame */
static uint16_t g_key_block[256]; /* undelivered physical keys: 1 + scan, until up/new down */
static unsigned g_chord_vk;   /* the key of a chord taken: its repeats and release are not delivered */

/* the mouse: the class each delivered press latched (RV2-3) */
enum { LATCH_NONE = 0, LATCH_OFF, LATCH_VIEW, LATCH_RING };
typedef struct Latch {
    uint8_t cls;
    int16_t col, row;         /* LATCH_RING: the press's square */
    int16_t x, y;             /* the last point delivered for this button's action, and its frame */
    uint8_t frame;            /* (a capture-loss release, per button: D3b2 review finding 10, M) */
    int8_t part;              /* extension WL: LATCH_OFF's windowless part (present_view_point_part), -1 none */
    int profile;             /* the profile which received this physical press */
    uint8_t pop;              /* MODERN-47: pressed on a magnified popup (present_pop_point): its moves and release
                                 through the layer too */
    int32_t phx, phy;         /* MODERN-47: the press's client point, and the 1:1 point it mapped to */
    int32_t psx, psy;
} Latch;
static Latch g_latch[2];      /* left, right */
static int g_first = -1;      /* the button pressed first among the latched ones, -1 none */
static uint16_t g_swallow;    /* MK_LBUTTON / MK_RBUTTON pressed and not delivered (F100) */
static uint16_t g_mbuttons;   /* MK_LBUTTON | MK_RBUTTON down in the delivered input */
static int16_t g_mx, g_my;    /* the last delivered mouse position */
static uint8_t g_mframe;      /* and its frame */
static PiLayerFn g_layer;     /* the map layer's classification (M), NULL: none */
static int32_t g_wheel;       /* the wheel's deltas over the map not yet a step (M) */
/* extension UX4 (begin): Windows' own Shift release before a keypad key, held back (pi_arrive_key) */
static int g_fake;            /* 1 while one is held back */
static PiKey g_fake_key;      /* that release */
/* extension UX4 (end) */
/* KEYPAD-NAV (begin): pi_keypad_nav's state */
#define PI_PAD_FIRST 0x47u    /* the keypad's 7 (kbd.h: 0x47..0x51 without the extended flag) */
#define PI_PAD_COUNT 11u
enum { PAD_DOWN = 1, PAD_NAV = 2 };
/* the dedicated key's virtual key by scan code - 0x47: 7 8 9 - 4 5 6 + 1 2 3 (0: no navigation key) */
static const uint8_t g_pad_vk[PI_PAD_COUNT] = {0x24u, 0x26u, 0x21u, 0u, 0x25u, 0u, 0x27u, 0u, 0x23u, 0x28u, 0x22u};
/* by scan code - 0x47: PAD_DOWN while the key is down in the input taken, PAD_NAV when its last press was given as
 * the navigation key (kept after the release, so that a second release of that press is rewritten too) */
static uint8_t g_pad[PI_PAD_COUNT];
/* KEYPAD-NAV (end) */

void pi_reset(void)
{
    g_fake = 0;                                /* extension UX4 */
    memset(g_held, 0, sizeof g_held);
    g_nheld = 0;
    memset(g_down, 0, sizeof g_down);
    memset(g_key_frame, 0, sizeof g_key_frame);
    memset(g_key_live, 0, sizeof g_key_live);
    memset(g_key_block, 0, sizeof g_key_block);
    g_chord_vk = 0u;
    memset(g_latch, 0, sizeof g_latch);
    g_first = -1;
    g_swallow = 0u;
    g_mbuttons = 0u;
    g_mx = 0;
    g_my = 0;
    g_mframe = 0u;
    g_wheel = 0;
    memset(g_pad, 0, sizeof g_pad);            /* KEYPAD-NAV */
}

void pi_set_layer(PiLayerFn fn)
{
    g_layer = fn;
}

static void begin(PiOut *o)
{
    o->n = 0;
    o->cmd = PI_CMD_NONE;
    o->cmd_hx = 0;
    o->cmd_hy = 0;
    o->cmd_steps = 0;
    o->cmd_at = 0u;
    o->capture = PI_CAPTURE_NONE;
}

static void put(PiOut *o, const HostEvent *e)
{
    if (o->n < PI_OUT_MAX) {
        o->ev[o->n++] = *e;
    }
}

/* A delivered key action stays in its original frame through repeats and up.
 * Otherwise a Windows-origin up can be swallowed by a newly visible native
 * modal. Characters/quit and a new key still use the current arrival frame. */
static int key_event(PiOut *o, uint16_t type, uint16_t vk, uint16_t scan, uint16_t ch)
{
    HostEvent e;
    unsigned key = vk & 255u;
    if(type==HOST_EV_KEYDOWN&&!g_key_live[key]&&(g_key_block[key]||present_input_suspended())) {
        g_key_block[key]=(uint16_t)(1u+scan);return 0;
    }
    if(type==HOST_EV_KEYUP&&g_key_block[key]&&!g_key_live[key]) {
        g_key_block[key]=0;return 0;
    }
    memset(&e, 0, sizeof e);
    e.type = type;
    e.vk = vk;
    e.scan = scan;
    e.ch = ch;
    e.frame = present_input_frame();
    if (type == HOST_EV_KEYDOWN) {
        if (!g_key_live[key]) {
            g_key_frame[key] = e.frame;
            g_key_live[key] = 1u;
        }
        e.frame = g_key_frame[key];
    } else if (type == HOST_EV_KEYUP && g_key_live[key]) {
        e.frame = g_key_frame[key];
        g_key_live[key] = 0u;
    }
    put(o, &e);
    return 1;
}

/* ---- keys ------------------------------------------------------------------------------------ */
/* the zoom chords' keys (draft D 13): their command, PI_CMD_NONE for another key.  Extension UX4: `scan` (the
 * key's scan code, +0x100 extended) for the keypad's 0 as VK_INSERT */
static int zoom_key(unsigned vk, unsigned scan)
{
#if !CIV_OBSERVER
    (void)vk;
    (void)scan;
    return PI_CMD_NONE;                        /* no map layer (draft D 1): the keys reach the game */
#else
    switch (vk) {
    case 0xBBu:                                /* VK_OEM_PLUS */
    case 0x6Bu:                                /* VK_ADD */
        return PI_CMD_ZOOM_IN;
    case 0xBDu:                                /* VK_OEM_MINUS */
    case 0x6Du:                                /* VK_SUBTRACT */
        return PI_CMD_ZOOM_OUT;
    case 0x30u:                                /* '0' */
    case 0x60u:                                /* VK_NUMPAD0 */
        return PI_CMD_ZOOM_RESET;
    case PI_VK_INSERT:                         /* extension UX4: the keypad's 0 with Shift down or */
        return scan == PI_SCAN_PAD0 ? PI_CMD_ZOOM_RESET : PI_CMD_NONE;   /* Num Lock off; not gray Insert */
    /* extension UX4b (begin): Home, the gray key (0x147) and the keypad's 7 with Num Lock off (0x47) */
    case PI_VK_HOME:
        return PI_CMD_ZOOM_RESET;
    /* extension UX4b (end) */
    default:
        return PI_CMD_NONE;
    }
#endif
}

static int held_at(unsigned vk)
{
    int i;
    for (i = 0; i < g_nheld; i++) {
        if (g_held[i].vk == vk) {
            return i;
        }
    }
    return -1;
}

static int is_down(unsigned vk)
{
    return held_at(vk) >= 0 || g_down[vk] != 0u;
}

/* a modifier press held back; a repeat of one already held changes nothing */
static void hold(unsigned vk, uint16_t scan)
{
    if (held_at(vk) < 0 && g_nheld < 3) {
        g_held[g_nheld].vk = (uint16_t)vk;
        g_held[g_nheld].scan = scan;
        g_held[g_nheld].served = 0u;
        g_held[g_nheld].blocked = (uint8_t)(present_input_suspended()!=0);
        g_nheld++;
    }
}

/* the held presses delivered now, in press order: another key or a mouse press came */
static void flush(PiOut *o)
{
    int i;
    for (i = 0; i < g_nheld; i++) {
        if(g_held[i].blocked)g_key_block[g_held[i].vk]=(uint16_t)(1u+g_held[i].scan);
        if(key_event(o, HOST_EV_KEYDOWN, g_held[i].vk, g_held[i].scan, 0u))
            g_down[g_held[i].vk] = (uint16_t)(1u + g_held[i].scan);
    }
    g_nheld = 0;
}

/* a chord taken: the held presses that serve it (`only`: that modifier alone, Alt for Alt+Enter, so
 * that a Shift held before it keeps S2's delivery; 0: all), and its key belongs to it until its
 * release */
static void chord(unsigned vk, unsigned only)
{
    int i;
    for (i = 0; i < g_nheld; i++) {
        if (only == 0u || g_held[i].vk == only) {
            g_held[i].served = 1u;
        }
    }
    g_chord_vk = vk;
}

/* unit MACB2 (input.h): a key combination the host took itself; its held modifiers are served (never delivered) */
void pi_arrive_host_shortcut(void)
{
    int i;
    for (i = 0; i < g_nheld; i++) {
        g_held[i].served = 1u;
    }
}

static void key_up(const PiKey *k, unsigned vk, PiOut *o)
{
    int i;
    if (g_chord_vk != 0u && vk == g_chord_vk) {
        g_chord_vk = 0u;                       /* the release of a chord's key */
        g_key_block[vk]=0;
        return;
    }
    i = held_at(vk);
    if (i >= 0) {
        Held h = g_held[i];
        int j;
        if (h.served) {
            memmove(&g_held[i], &g_held[i + 1], (size_t)(g_nheld - i - 1) * sizeof g_held[0]);
            g_nheld--;
            g_key_block[vk]=0;
            return;                            /* a chord's modifier: never delivered */
        }
        for (j = 0; j < i; j++) {              /* the presses held before it first, in order */
            if(g_held[j].blocked)g_key_block[g_held[j].vk]=(uint16_t)(1u+g_held[j].scan);
            if(key_event(o, HOST_EV_KEYDOWN, g_held[j].vk, g_held[j].scan, 0u))
                g_down[g_held[j].vk] = (uint16_t)(1u + g_held[j].scan);
        }
        memmove(&g_held[0], &g_held[i + 1], (size_t)(g_nheld - i - 1) * sizeof g_held[0]);
        g_nheld -= i + 1;
        if(h.blocked)g_key_block[h.vk]=(uint16_t)(1u+h.scan);
        (void)key_event(o, HOST_EV_KEYDOWN, h.vk, h.scan, 0u);   /* released alone: press and release */
    }
    key_event(o, HOST_EV_KEYUP, k->vk, k->scan, 0u);
    g_down[vk] = 0u;
}

/* the Ctrl+Shift chords' command for the press k (Backspace: the profile; Plus, Minus, 0: the zoom), PI_CMD_NONE
 * when it makes none: a key already delivered down is no chord (its release must reach the game), nor one while
 * Alt is down.  (Extension UX4 moved the condition here unchanged; pi_arrive_key and the held-back release ask
 * it.) */
static int ctrl_shift_cmd(const PiKey *k, unsigned vk, int alt)
{
    int cmd = vk == PI_VK_BACK ? PI_CMD_PROFILE : zoom_key(vk, k->scan);
    if (cmd == PI_CMD_NONE || g_down[vk] != 0u || alt ||
        ((k->mods & PI_CTRL) == 0u && !is_down(PI_VK_CONTROL)) ||
        ((k->mods & PI_SHIFT) == 0u && !is_down(PI_VK_SHIFT))) {
        return PI_CMD_NONE;
    }
    return cmd;
}

/* ---- extension UX4 (begin): Windows' own Shift release before a keypad key ------------------------------- */
/* With Num Lock on and Shift down a keypad key acts as its navigation key (the keypad's 0 as VK_INSERT), and
 * Windows releases Shift first, a system keystroke (PiKey.fake; Win32: FAKE_KEYSTROKE, lParam bit 25, kbd.h).
 * Such a release is held back only while it may serve the keypad's reset chord: the chords exist (the
 * observer), Shift is down here, Ctrl is down and Alt is up. */
static int fake_may_serve(const PiKey *k)
{
#if !CIV_OBSERVER
    (void)k;
    return 0;
#else
    return is_down(PI_VK_SHIFT) && ((k->mods & PI_CTRL) != 0u || is_down(PI_VK_CONTROL)) &&
           (k->mods & PI_ALT) == 0u && !is_down(PI_VK_MENU);
#endif
}

/* the held-back release taken now, as pi_arrive_key took it before UX4 (its events first in o) */
static void fake_release(PiOut *o)
{
    if (g_fake) {
        g_fake = 0;
        key_up(&g_fake_key, g_fake_key.vk & 0xFFu, o);
    }
}
/* ---- extension UX4 (end) --------------------------------------------------------------------------------- */

void pi_arrive_key(const PiKey *k, PiOut *o)
{
    unsigned vk = k->vk & 0xFFu;
    int alt;
    int cmd;
    begin(o);
    if(k->down&&!k->repeat&&!g_key_live[vk])g_key_block[vk]=0;
    /* extension UX4 (begin): a held-back Windows Shift release is dropped when this press is the keypad's 0
     * making the reset chord (Shift stays down and serves it, as the player holds it); before anything else it
     * is taken first, so the events are those of before UX4 */
    if (g_fake) {
        if (k->down && !k->repeat && vk == PI_VK_INSERT &&
            ctrl_shift_cmd(k, vk, (k->mods & PI_ALT) != 0u || is_down(PI_VK_MENU)) == PI_CMD_ZOOM_RESET) {
            g_fake = 0;
        } else {
            fake_release(o);
        }
    }
    if (!k->down && k->fake && vk == PI_VK_SHIFT && fake_may_serve(k)) {
        g_fake = 1;                            /* held back until the next event shows its use */
        g_fake_key = *k;
        return;
    }
    /* extension UX4 (end) */
    if (!k->down) {
        key_up(k, vk, o);
        return;
    }
    if (g_chord_vk != 0u && vk == g_chord_vk) {
        return;                                /* the chord key's repeats belong to the chord */
    }
    alt = (k->mods & PI_ALT) != 0u || is_down(PI_VK_MENU);
    if (vk == PI_VK_MENU && g_down[PI_VK_MENU] == 0u) {
        hold(vk, k->scan);                     /* S2's Alt rule (F101) */
        return;
    }
    if ((vk == PI_VK_CONTROL || vk == PI_VK_SHIFT) && g_down[vk] == 0u && !alt) {
        hold(vk, k->scan);                     /* K3: while Alt is up, where the chords need it */
        return;
    }
    if (vk == PI_VK_RETURN && (k->mods & PI_ALT) != 0u) {
        chord(vk, PI_VK_MENU);                 /* Alt+Enter: full screen (S2) */
        if (!k->repeat) {
            o->cmd = PI_CMD_FULLSCREEN;
        }
        return;
    }
    if (vk == PI_VK_F4 && (k->mods & PI_ALT) != 0u && g_down[vk] == 0u) {
        /* Alt+F4: the host's exit (UX1), as Alt+Enter; an F4 already delivered down is no chord
         * (its release must reach the game) */
        chord(vk, PI_VK_MENU);
        if (!k->repeat) {
            o->cmd = PI_CMD_CLOSE;
        }
        return;
    }
    /* Ctrl+Shift+Backspace: the graphics profile; Ctrl+Shift+Plus, Minus, 0: the map zoom (M); a
     * key already delivered down is no chord (its release must reach the game) */
    cmd = ctrl_shift_cmd(k, vk, alt);          /* extension UX4: the condition in one place */
    if (cmd != PI_CMD_NONE) {
        chord(vk, 0u);
        if (!k->repeat) {
            o->cmd = cmd;
            o->cmd_steps = 1;
        }
        return;
    }
    flush(o);                                  /* another key: the held presses first */
    if(key_event(o, HOST_EV_KEYDOWN, k->vk, k->scan, k->ch))
        g_down[vk] = (uint16_t)(1u + k->scan);
}

void pi_arrive_char(uint16_t ch, uint16_t scan, PiOut *o)
{
    unsigned vk;
    begin(o);
    fake_release(o);                           /* extension UX4: a held-back release first */
    if(present_input_suspended())return;
    for(vk=0;vk<256;vk++)if(g_key_block[vk]&&
        (!scan||((g_key_block[vk]-1u)&255u)==(scan&255u)))return;
    key_event(o, HOST_EV_CHAR, 0u, scan, ch);
}

void pi_arrive_quit(PiOut *o)
{
    begin(o);
    fake_release(o);                           /* extension UX4 */
    key_event(o, HOST_EV_QUIT, 0u, 0u, 0u);
}

/* ---- the mouse --------------------------------------------------------------------------------- */
/* the buttons still down released where the mouse was last seen, each with its latched class */
static void release_buttons(PiOut *o)
{
    static const uint16_t mk[2] = {PI_MK_LBUTTON, PI_MK_RBUTTON};
    static const uint16_t up[2] = {HOST_EV_LBUTTONUP, HOST_EV_RBUTTONUP};
    int i;
    g_swallow = 0u;                            /* presses not delivered: nothing to release */
    for (i = 0; i < 2; i++) {
        if ((g_mbuttons & mk[i]) != 0u) {
            HostEvent e;
            memset(&e, 0, sizeof e);
            g_mbuttons &= (uint16_t)~mk[i];
            e.type = up[i];
            e.buttons = g_mbuttons;
            e.ch = PI_CH_CAPTURE_LOST;             /* D4cF (R5): no user release (input.h) */
            if (g_latch[i].cls == LATCH_RING) {
                e.x = g_latch[i].col;          /* the ring press's square (RV2-3) */
                e.y = g_latch[i].row;
                e.frame = PI_FRAME_RING;
            } else if (g_latch[i].cls != LATCH_NONE) {
                e.x = g_latch[i].x;            /* its own action's last point and frame (M) */
                e.y = g_latch[i].y;
                e.frame = g_latch[i].frame;
            } else {
                e.x = g_mx;
                e.y = g_my;
                e.frame = g_mframe;
            }
            put(o, &e);
        }
        g_latch[i].cls = LATCH_NONE;
    }
    g_first = -1;
}

/* A held gesture belongs to its original profile. Reinterpreting its release
 * through a newly selected native frame can leave the old core tracker down.
 * Cancel at the original last point, then wait for the physical up (or a new
 * down) before this button can act in the new profile. */
static void cancel_switched_buttons(PiOut *o)
{
    int i, profile = present_profile_visible();
    for (i = 0; i < 2; i++) {
        if (g_latch[i].cls != LATCH_NONE && g_latch[i].profile != profile) {
            int first = o->n, j;
            uint16_t swallow = (uint16_t)(g_swallow | g_mbuttons);
            release_buttons(o);
            /* Raw core input has no capture-loss flag at queue delivery. An
             * up over its previous highlighted row would choose that row. */
            for (j = first; j < o->n; j++)
                if (o->ev[j].frame == PI_FRAME_WINDOWS || o->ev[j].frame == PI_FRAME_LAYER)
                    o->ev[j].x = o->ev[j].y = -1;
            g_swallow = swallow;
            return;
        }
    }
}

void pi_arrive_focus_lost(PiOut *o)
{
    unsigned vk;
    int i;
    begin(o);
    fake_release(o);                           /* extension UX4: a held-back release first, as before */
    for(i=0;i<g_nheld;i++)if(g_held[i].blocked)
        g_key_block[g_held[i].vk]=(uint16_t)(1u+g_held[i].scan);
    g_nheld = 0;                               /* held presses were never delivered */
    g_chord_vk = 0u;
    if (g_down[PI_VK_MENU] != 0u && g_down[PI_VK_TAB] == 0u) {
        /* Alt+Tab took the focus: the Tab press Windows 3.1 gave the program first (S2) */
        if(key_event(o, HOST_EV_KEYDOWN, PI_VK_TAB, 0x0Fu, 0u))
            g_down[PI_VK_TAB] = (uint16_t)(1u + 0x0Fu);
    }
    for (vk = 0u; vk < 256u; vk++) {
        if (g_down[vk] != 0u) {
            key_event(o, HOST_EV_KEYUP, (uint16_t)vk, (uint16_t)(g_down[vk] - 1u), 0u);
            g_down[vk] = 0u;
        }
    }
    /* the buttons stay down until the capture goes, as in S2 (docs/ext-D3b2-record.md, deviations) */
}

/* ---- KEYPAD-NAV (begin): the keypad's navigation keys as the dedicated keys (input.h pi_keypad_nav) ------------ */
int pi_keypad_nav(HostEvent *ev, int nav)
{
    unsigned i;
    uint8_t st;
    if (ev == NULL || (ev->type != HOST_EV_KEYDOWN && ev->type != HOST_EV_KEYUP) || ev->scan < PI_PAD_FIRST ||
        ev->scan >= PI_PAD_FIRST + PI_PAD_COUNT) {
        return 0;                              /* (an extended key's scan code is 0x100 more) */
    }
    i = ev->scan - PI_PAD_FIRST;
    if (g_pad_vk[i] == 0u) {
        return 0;
    }
    st = g_pad[i];
    if (ev->type == HOST_EV_KEYUP) {
        st &= (uint8_t)~PAD_DOWN;
    } else if ((st & PAD_DOWN) == 0u) {        /* a press (not a repeat): decided here */
        st = (uint8_t)(PAD_DOWN | (nav ? PAD_NAV : 0));
    }
    g_pad[i] = st;
    if ((st & PAD_NAV) == 0u) {
        return 0;
    }
    ev->vk = g_pad_vk[i];
    ev->scan = (uint16_t)(ev->scan | 0x100u);
    ev->ch = 0u;
    return 1;
}

/* the virtual key the filter stage saw for the delivered key vk with the scan code `scan` (a keypad key's
 * navigation key while its press, given so, is down in the input taken) */
static unsigned pad_seen_vk(unsigned vk, unsigned scan)
{
    if (scan >= PI_PAD_FIRST && scan < PI_PAD_FIRST + PI_PAD_COUNT &&
        g_pad[scan - PI_PAD_FIRST] == (PAD_DOWN | PAD_NAV)) {
        return g_pad_vk[scan - PI_PAD_FIRST];
    }
    return vk;
}
/* ---- KEYPAD-NAV (end) ------------------------------------------------------------------------------------- */

int pi_arrive_key_held(unsigned vk)
{
    unsigned v;
    if (vk >= 256u) {
        return 0;
    }
    for (v = 0u; v < 256u; v++) {              /* KEYPAD-NAV: by the key the filter stage saw */
        if (g_down[v] != 0u && pad_seen_vk(v, g_down[v] - 1u) == vk) {
            return 1;
        }
    }
    return 0;
}

void pi_arrive_capture_lost(PiOut *o)
{
    begin(o);
    fake_release(o);                           /* extension UX4 */
    release_buttons(o);
}

void pi_arrive_wheel(int32_t hx, int32_t hy, int16_t delta, PiOut *o)
{
    int32_t steps;
    begin(o);                                  /* I8: never an event; it zooms the map (D 12.3) */
    fake_release(o);                           /* extension UX4: a held-back key release is an event */
    (void)present_pop_point(hx, hy, &hx, &hy, 0);   /* MODERN-47: over a magnified popup, its 1:1 point */
    if (!pmap_hit(hx, hy)) {
        g_wheel = 0;                           /* elsewhere: ignored, the sum clears */
        return;
    }
    g_wheel += delta;
    steps = g_wheel / PI_WHEEL_DELTA;          /* each full 120, towards zero */
    if (steps == 0) {
        return;
    }
    g_wheel -= steps * PI_WHEEL_DELTA;
    o->cmd = steps > 0 ? PI_CMD_ZOOM_IN : PI_CMD_ZOOM_OUT;   /* forward zooms in */
    o->cmd_steps = steps > 0 ? (int)steps : (int)-steps;
    o->cmd_at = 1u;
    o->cmd_hx = hx;
    o->cmd_hy = hy;
}

void pi_arrive_wheel_clear(void)
{
    g_wheel = 0;                               /* extension LP: the wheel's zoom switched off */
}

/* the visible frame's point (present_view_point, clamped to the image's nearest pixel): 1 on the
 * image.  Extension WL: through the windowless canvas's part part_in when >= 0 (a latched press's), and the part
 * that mapped it into *part (may be NULL) */
static int view_point_in(int32_t hx, int32_t hy, int part_in, int *part, HostEvent *e)
{
    int32_t lx = 0;
    int32_t ly = 0;
    int inside = present_view_point_part(hx, hy, part_in, &lx, &ly, part);
    e->x = (int16_t)lx;
    e->y = (int16_t)ly;
    e->frame = present_input_frame();
    return inside;
}

static int view_point(int32_t hx, int32_t hy, HostEvent *e)
{
    return view_point_in(hx, hy, -1, NULL, e);
}

/* the layer's classification; 1 when no layer is drawn (PI_LAYER_GONE, reported as NONE) */
static int layer_point(int32_t hx, int32_t hy, PiLayerPt *pt)
{
    memset(pt, 0, sizeof *pt);
    pt->kind = PI_LAYER_NONE;
    if (g_layer != NULL) {
        g_layer(hx, hy, pt);
    }
    if (pt->kind == PI_LAYER_GONE) {
        pt->kind = PI_LAYER_NONE;
        return 1;
    }
    return 0;
}

/* the latched button a move follows: the one pressed first; -1 none */
static int first_latched(void)
{
    if (g_first >= 0 && g_latch[g_first].cls != LATCH_NONE) {
        return g_first;
    }
    return g_latch[0].cls != LATCH_NONE ? 0 : g_latch[1].cls != LATCH_NONE ? 1 : -1;
}

/* a move or the release of latched press i: its class wherever the pointer is (RV2-3) */
static void latched_part(int i, int32_t hx, int32_t hy, HostEvent *e)
{
    PiLayerPt pt;
    if (g_latch[i].cls == LATCH_RING) {
        e->x = g_latch[i].col;
        e->y = g_latch[i].row;
        e->frame = PI_FRAME_RING;
    } else if (g_latch[i].cls == LATCH_VIEW && !layer_point(hx, hy, &pt)) {
        e->x = (int16_t)pt.sx;                 /* D's clamped point, over the ring and poles too */
        e->y = (int16_t)pt.sy;
        e->frame = PI_FRAME_LAYER;
    } else {
        /* off the layer, or the layer went during the press (a zoom, a switch, the map window
         * gone): the visible frame's point, as the picture now shows it (extension WL: an off-layer press's
         * moves and release through its windowless part) */
        (void)view_point_in(hx, hy, g_latch[i].cls == LATCH_OFF ? g_latch[i].part : -1, NULL, e);
    }
}

/* a move, or a release with no press latched, classified on its own (D 12.1's table): 1, or 0 for
 * a release on the ring or beyond the poles (consumed) */
static int own_part(int release, int32_t hx, int32_t hy, HostEvent *e)
{
    PiLayerPt pt;
    (void)layer_point(hx, hy, &pt);
    if (pt.kind == PI_LAYER_NONE) {
        (void)view_point(hx, hy, e);
        return 1;
    }
    if (release && (pt.kind == PI_LAYER_RING || pt.kind == PI_LAYER_POLE)) {
        return 0;
    }
    e->x = (int16_t)pt.sx;                     /* in the view, or the clamped nearest point */
    e->y = (int16_t)pt.sy;
    e->frame = PI_FRAME_LAYER;
    return 1;
}

void pi_arrive_mouse(uint16_t type, int32_t hx, int32_t hy, uint16_t buttons, PiOut *o)
{
    HostEvent e;
    uint16_t b = (type == HOST_EV_LBUTTONDOWN || type == HOST_EV_LBUTTONUP)   ? PI_MK_LBUTTON
                 : (type == HOST_EV_RBUTTONDOWN || type == HOST_EV_RBUTTONUP) ? PI_MK_RBUTTON
                                                                              : 0u;
    int press = type == HOST_EV_LBUTTONDOWN || type == HOST_EV_RBUTTONDOWN;
    int release = type == HOST_EV_LBUTTONUP || type == HOST_EV_RBUTTONUP;
    int i = b == PI_MK_RBUTTON ? 1 : 0;
    int part = -1;                             /* the latched button this event belongs to */
    int wl_part = -1;                          /* extension WL: the windowless part of a press */
    begin(o);
    fake_release(o);                           /* extension UX4: a held-back release first, as before */
    cancel_switched_buttons(o);
    memset(&e, 0, sizeof e);
    e.type = type;
    /* MODERN-47 (present.h present_pop_point): a client point over a magnified popup is the 1:1 point it shows, before
     * anything classifies it; a press latches that (its moves and release follow it: always mapped, a caption drag of
     * the system's move loop one to one from the press); a press elsewhere keeps its points as they are */
    if (press) {
        int32_t sx = hx;
        int32_t sy = hy;
        g_latch[i].pop = (uint8_t)present_pop_point(hx, hy, &sx, &sy, 0);   /* MODERN-56: its layer (1..3) */
        g_latch[i].phx = hx;
        g_latch[i].phy = hy;
        g_latch[i].psx = sx;
        g_latch[i].psy = sy;
        hx = sx;
        hy = sy;
    } else if (b == 0u || (g_swallow & b) == 0u) {
        int k = release ? i : first_latched();
        if (k < 0 || g_latch[k].cls == LATCH_NONE) {
            (void)present_pop_point(hx, hy, &hx, &hy, 0);
        } else if (g_latch[k].pop) {
            if (present_pop_tracking()) {
                hx = g_latch[k].psx + (hx - g_latch[k].phx);
                hy = g_latch[k].psy + (hy - g_latch[k].phy);
            } else {
                (void)present_pop_point(hx, hy, &hx, &hy, g_latch[k].pop);
            }
        }
    }
    if (press) {
        PiLayerPt pt;
        g_swallow &= (uint16_t)~b;
        g_latch[i].cls = LATCH_NONE;
        if(present_input_suspended()) {
            g_swallow|=b;o->capture=PI_CAPTURE_TAKE;return;
        }
        (void)layer_point(hx, hy, &pt);
        if (pt.kind == PI_LAYER_VIEW) {
            e.x = (int16_t)pt.sx;              /* a press on the layer view: frame 3 */
            e.y = (int16_t)pt.sy;
            e.frame = PI_FRAME_LAYER;
            g_latch[i].cls = LATCH_VIEW;
        } else if (pt.kind == PI_LAYER_RING && b == PI_MK_LBUTTON) {
            e.x = pt.col;                      /* a left press on a ring square: frame 4 */
            e.y = pt.row;
            e.frame = PI_FRAME_RING;
            g_latch[i].cls = LATCH_RING;
            g_latch[i].col = pt.col;
            g_latch[i].row = pt.row;
        } else if (pt.kind == PI_LAYER_NONE && view_point_in(hx, hy, -1, &wl_part, &e)) {
            g_latch[i].cls = LATCH_OFF;
            g_latch[i].part = (int8_t)wl_part;     /* extension WL: -1 without the windowless canvas */
        } else {
            /* outside the image (F100), or covered, a right press on the ring, beyond the poles
             * (D 12.1): not delivered, nor its release, which the capture lets the host see */
            g_swallow |= b;
            o->capture = PI_CAPTURE_TAKE;
            return;
        }
        if (g_latch[1 - i].cls == LATCH_NONE) {
            g_first = i;
        }
        part = i;
        flush(o);                              /* held modifiers before the press */
    } else if (b != 0u && (g_swallow & b) != 0u) {
        g_swallow &= (uint16_t)~b;             /* the release of a press not delivered */
        if ((buttons & PI_MK_BUTTONS) == 0u) {
            o->capture = PI_CAPTURE_RELEASE;
        }
        return;
    } else {
        int k = release ? i : first_latched();
        if (k >= 0 && g_latch[k].cls != LATCH_NONE) {
            latched_part(k, hx, hy, &e);
            part = k;
        } else if (!own_part(release, hx, hy, &e)) {
            if ((buttons & PI_MK_BUTTONS) == 0u) {
                o->capture = PI_CAPTURE_RELEASE;
            }
            return;
        }
        if (release) {
            g_latch[i].cls = LATCH_NONE;
            if (g_first == i) {
                g_first = g_latch[1 - i].cls != LATCH_NONE ? 1 - i : -1;
            }
        }
    }
    e.buttons = (uint16_t)(buttons & (PI_MK_BUTTONS | PI_MK_SHIFT | PI_MK_CONTROL) & ~g_swallow);
    if (!press) {
        /* RV1-15: the core never sees a modifier's flag before its key down */
        e.buttons &= (uint16_t)~((held_at(PI_VK_SHIFT) >= 0 ? PI_MK_SHIFT : 0u) |
                                 (held_at(PI_VK_CONTROL) >= 0 ? PI_MK_CONTROL : 0u));
    }
    g_mx = e.x;
    g_my = e.y;
    g_mframe = e.frame;
    if (part >= 0 && g_latch[part].cls != LATCH_NONE) {
        g_latch[part].x = e.x;
        g_latch[part].y = e.y;
        g_latch[part].frame = e.frame;
        g_latch[part].profile = present_profile_visible();
    }
    g_mbuttons = (uint16_t)(buttons & PI_MK_BUTTONS & ~g_swallow);
    put(o, &e);
    if (press) {
        o->capture = PI_CAPTURE_TAKE;
    } else if (release && (buttons & PI_MK_BUTTONS) == 0u) {
        o->capture = PI_CAPTURE_RELEASE;
    }
}
