/*
 * pdos_fontmap.c - the font map (pdos_fontmap.h; extension D4a; ext-d1-draft-B.md 10.1).  Portable C.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "observe.h"
#include "pdos_common.h"
#include "pdos_fontmap.h"
#include "w16_obs.h"

/* The rows of 10.1 and DOS-PROFILE.md 2.4.  A site is the return address of a SetCivFont call
 * (core/seg*.c passes it as the first argument: SetCivFont(0x10680A0Eu, 4) is the call at
 * 1068:0A09).  Extension D7a: or, for logical text (the port's font word, pdos_fontmap_logical), the
 * return address of the text call itself, after the core's write of that id to the word. */
static const PdosFontRow g_rows[] = {
    /* the sites with their own DOS font */
    {4, 4, 0x10680A0Eu, 6, PDOS_FM_PROVED,
     "ShowPediaEntry 1068:0A09, id 4: the entry name in DOS font 6 (SP 7.13; PROF F4)"},
    {3, 3, 0x10680A2Eu, 7, PDOS_FM_PROVED,
     "ShowPediaEntry 1068:0A29, id 3: the category in DOS font 7 (SP 7.13; PROF F4)"},
    {7, 7, 0x10680A9Bu, 7, PDOS_FM_PROVED,
     "ShowPediaEntry 1068:0A96, id 7: DOS font 7 (SP 7.13; the same number)"},
    /* extension D7o (a D7h follow-up, row 79): ShowPediaEntry's TextFont(0) at 1068:1B98 after page B, the only
     * TextFont(0) of the core (its SetCivFont at TextFont 1100:0A40); DOS restores font 1 after a page (O8:1655,
     * D7h's inferred index font) */
    {0, 0, 0x11000A45u, 1, PDOS_FM_INFERRED,
     "ShowPediaEntry 1068:1B98's TextFont(0) (SetCivFont at 1100:0A40), id 0: DOS font 1 after a page, O8:1655 "
     "(SP 7.13; inferred, as D7h's index font)"},
    {8, 8, 0x12082027u, 1, PDOS_FM_INFERRED,
     "DrawCityLabels 1208:2022, id 8: DOS draws labels in the font in effect, 1 (OPEN L23; 10.1)"},
    {8, 8, 0x11100B70u, 1, PDOS_FM_INFERRED,
     "DrawMapTile 1110:0B6B, id 8: the city size digits, the font in effect, 1 (D 14.3, L23)"},
    /* extension D7a (D4a second review F1): the report titles, Windows id 7 written to the screen port's
     * font word before a shadowed centred title; DOS draws them in the font in effect (no font write in
     * the DOS routine before the title), 1 by OB4 (2.4 F18) */
    {7, 7, 0x10180234u, 1, PDOS_FM_INFERRED,
     "DrawReportHeader 1018:022F, id 7: the O14 frame's title, R:0182:00B3 in the font in effect, 1 "
     "(SP 7.14; OB4; L14)"},
    {7, 7, 0x10800AFCu, 1, PDOS_FM_INFERRED,
     "ShowTopFiveCities 1080:0AF7, id 7: the title, O3:0AC4's R:0182:0086 in the font in effect, 1 "
     "(SP 7.14; OB4; L14)"},
    /* the rules */
    {1, 8, 0u, 0, PDOS_FM_RULE,
     "ids 1..8 at shared sites: the same number (PROF F1..F6 proved, F7 inferred, F8 by number)"},
    {333, 333, 0u, -1, PDOS_FM_INFERRED,
     "id 333 (the intro caption): not drawn, the N intro shows the DOS credits (PROF F11)"},
    {216, 216, 0u, -1, PDOS_FM_INFERRED,
     "family 216 (About): class W, not drawn by the DOS view (PROF F12)"}};

#define NROWS ((int)(sizeof g_rows / sizeof g_rows[0]))
#define SEEN_MAX 64
#define GRAF_MAX 8

/* The core's globals the tracker reads (core/gen/civ_layout.h; far pointers, offset then selector, so a
 * 32-bit read is the vptr (selector << 16) | offset) */
#define VA_GRAF 0x14209960u             /* VA_g_graf: the current graf */
#define VA_SCREEN_PORT_PTR 0x14202990u  /* VA_g_pScreenPort: -> g_screenPort 1420:297E */
#define OF_PORT_FONT 0x10u              /* OF_ScreenPort_fontId: the port's font word */
#define VA_LEADER_CIV 0x13780058u       /* extension D7k: VA_g_leaderCiv */
#define VA_PLAYER_CIV_ID 0x12D84454u    /* extension D7k: VA_g_playerCivId[8] (int, the tribe ids) */

/* F2: the last setter of each graf */
typedef struct GrafFont {
    uint32_t graf;
    int16_t id;
    int16_t size;
    uint32_t ra;
    uint32_t age;                       /* 0: a free entry */
    int8_t tribe;                       /* extension D7k: the leader tribe noted with the id, -1 none */
} GrafFont;

typedef struct Seen {
    int16_t id;
    uint32_t ra;
    int8_t dos;
    uint8_t mapped;
    uint32_t count;
} Seen;

static const uint8_t *g_leader;       /* E's LEADER_FONT, 16 bytes, once the registry has it (D7) */
static int g_tribe = -1;              /* extension D7k: the audience's tribe (g_playerCivId[g_leaderCiv]), -1 none */
static GrafFont g_graf[GRAF_MAX];
static int g_last;                    /* the entry of the last note, -1 none */
static uint32_t g_age;
static Seen g_seen[SEEN_MAX];
static int g_nseen;

const PdosFontRow *pdos_fontmap_rows(int *n)
{
    if (n != NULL) {
        *n = NROWS;
    }
    return g_rows;
}

int pdos_leader_font(uint8_t b)
{
    int f = 8 + (int)b;                    /* O6:17EA..181E: DGROUP:67EC := 8 + b, 10 replaced by 3 */
    return f == 10 ? 3 : f;
}

void pdos_fontmap_set_leader_table(const uint8_t *t16)
{
    g_leader = t16;
}

/* ---- extension D7k: the leader tribe ---- */
void pdos_fontmap_set_leader_tribe(int tribe)
{
    g_tribe = tribe >= 0 && tribe < 16 ? tribe : -1;
}

int pdos_fontmap_leader_tribe(void)
{
    return g_tribe;
}
/* ---- end of extension D7k ---- */

static int lookup(int id, uint32_t ra, int tribe, int *mapped, int count)
{
    int i, best = -1;
    int m = 1;
    int result;
    for (i = 0; i < NROWS; i++) {
        if (id < g_rows[i].id_lo || id > g_rows[i].id_hi) {
            continue;
        }
        if (g_rows[i].ra != 0u && g_rows[i].ra != ra) {
            continue;
        }
        if (best < 0 || (g_rows[i].ra != 0u && g_rows[best].ra == 0u)) {
            best = i;
        }
    }
    if (best >= 0) {
        int d = g_rows[best].dos;
        result = d == 0 ? id : (d < 0 ? PDOS_FONT_NOT_DRAWN : d);
    } else if (id >= 200 && id <= 215 && g_leader != NULL && tribe >= 0 && tribe < 16) {
        /* extension D7k: b = LEADER_FONT[t], t = g_playerCivId[n] of the audience's civ n (DOS DGROUP:D7F4[n],
           O6:180F..1815; B 10.1: the D7F4 <-> g_playerCivId correspondence inferred), no longer id - 200 */
        result = pdos_leader_font(g_leader[tribe]);
    } else {
        m = 0;
        if (count) {
            pdos_diag_note(PDOS_DIAG_FONT_UNMAPPED);
        }
        result = 1;
    }
    if (mapped != NULL) {
        *mapped = m;
    }
    return result;
}

int pdos_fontmap_lookup(int id, uint32_t ra, int *mapped)
{
    return lookup(id, ra, g_tribe, mapped, 1);
}

void pdos_fontmap_reset(void)
{
    memset(g_graf, 0, sizeof g_graf);
    g_last = -1;
    g_age = 0u;
    g_nseen = 0;
    memset(g_seen, 0, sizeof g_seen);
    g_tribe = -1;                                        /* extension D7k */
}

/* the coverage log: an (id, site) pair mapped (by a note or a logical text) */
static int seen_add(int id, uint32_t ra)
{
    int i, mapped = 0;
    int dos = lookup(id, ra, g_tribe, &mapped, 1);
    for (i = 0; i < g_nseen; i++) {
        if (g_seen[i].id == id && g_seen[i].ra == ra) {
            g_seen[i].count++;
            return dos;
        }
    }
    if (g_nseen < SEEN_MAX) {
        g_seen[g_nseen].id = (int16_t)id;
        g_seen[g_nseen].ra = ra;
        g_seen[g_nseen].dos = (int8_t)dos;
        g_seen[g_nseen].mapped = (uint8_t)mapped;
        g_seen[g_nseen].count = 1u;
        g_nseen++;
    }
    return dos;
}

static int graf_find(uint32_t graf)
{
    int i;
    for (i = 0; i < GRAF_MAX; i++) {
        if (g_graf[i].age != 0u && g_graf[i].graf == graf) {
            return i;
        }
    }
    return -1;
}

void pdos_fontmap_note_on(uint32_t graf, int id, int size, uint32_t ra)
{
    int k = graf_find(graf);
    if (k < 0) {                                         /* a free entry, else the one noted longest ago */
        int i;
        k = 0;
        for (i = 0; i < GRAF_MAX; i++) {
            if (g_graf[i].age == 0u) {
                k = i;
                break;
            }
            if (g_graf[i].age < g_graf[k].age) {
                k = i;
            }
        }
    }
    if (g_age == UINT32_MAX) {                           /* the ages restart in order (not reached in a run) */
        int i;
        for (i = 0; i < GRAF_MAX; i++) {
            g_graf[i].age = g_graf[i].age != 0u ? 1u : 0u;
        }
        g_age = 1u;
    }
    g_graf[k].graf = graf;
    g_graf[k].id = (int16_t)id;
    g_graf[k].size = (int16_t)size;
    g_graf[k].ra = ra;
    g_graf[k].age = ++g_age;
    g_graf[k].tribe = (int8_t)g_tribe;               /* extension D7k */
    g_last = k;
    (void)seen_add(id, ra);
}

void pdos_fontmap_note(int id, uint32_t ra)
{
    pdos_fontmap_note_on(PDOS_FM_GRAF_NONE, id, PDOS_FM_SIZE_NONE, ra);
}

#if CIV_OBSERVER
/* g_graf at the probe (inside the observer's guard) */
static uint32_t graf_now(void)
{
    int ok = 1;
    uint32_t g = w16q_rd32((vptr_t)VA_GRAF, &ok);
    return ok ? g : PDOS_FM_GRAF_NONE;
}

/* extension D7k: a per-civ id is set or read: the tribe of the audience's civ now, g_playerCivId[g_leaderCiv] (the
   leader screen's civ, LoadLeaderScreen 1160:2A50; DOS O6:180F: DGROUP:D7F4[n]) */
static void leader_tribe_note(int id)
{
    int ok = 1;
    int16_t civ, tribe = -1;
    if (id < 200 || id > 215) {
        return;
    }
    civ = (int16_t)w16q_rd16((vptr_t)VA_LEADER_CIV, &ok);
    if (ok && civ >= 0 && civ < 8) {
        tribe = (int16_t)w16q_rd16((vptr_t)(VA_PLAYER_CIV_ID + 2u * (uint32_t)civ), &ok);
    }
    pdos_fontmap_set_leader_tribe(ok ? tribe : -1);
}
#endif

void pdos_fontmap_on_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    if (p->phase != OBS_ENTER) {
        return;
    }
    if (p->id == OBS_P_SetCivFont) {                     /* 11E8:0B40: SetCivFont(id) on g_graf */
        leader_tribe_note((int)(int16_t)w16q_arg16(p, 0));   /* extension D7k */
        pdos_fontmap_note_on(graf_now(), (int)w16q_arg16(p, 0), PDOS_FM_SIZE_NONE, p->ra);
    } else if (p->id == OBS_P_SetTextFontSizeColor) {    /* 1068:1F7E: (id, size, colour) on g_graf */
        leader_tribe_note((int)(int16_t)w16q_arg16(p, 0));   /* extension D7k */
        pdos_fontmap_note_on(graf_now(), (int)w16q_arg16(p, 0), (int)w16q_arg16(p, 1), p->ra);
    }
#else
    (void)p;
#endif
}

int pdos_fontmap_current(void)
{
    return g_last >= 0 ? lookup(g_graf[g_last].id, g_graf[g_last].ra, g_graf[g_last].tribe, NULL, 0) : 0;
}

int pdos_fontmap_current_id(void)
{
    return g_last >= 0 ? g_graf[g_last].id : 0;
}

int pdos_fontmap_current_on(uint32_t graf, int *id, int *size)
{
    int k = graf_find(graf);
    if (id != NULL) {
        *id = k >= 0 ? g_graf[k].id : 0;
    }
    if (size != NULL) {
        *size = k >= 0 ? g_graf[k].size : PDOS_FM_SIZE_NONE;
    }
    return k >= 0 ? lookup(g_graf[k].id, g_graf[k].ra, g_graf[k].tribe, NULL, 0) : 0;
}

int pdos_fontmap_port_font(int word, uint32_t ra)
{
    return seen_add(word, ra);
}

int pdos_fontmap_logical(uint32_t ra, int *id)
{
#if CIV_OBSERVER
    int ok = 1;
    uint32_t port = w16q_rd32((vptr_t)VA_SCREEN_PORT_PTR, &ok);
    uint16_t w = 0u;
    if (ok && port != 0u) {
        /* fp_add: the offset part wraps within the selector */
        w = w16q_rd16((vptr_t)((port & 0xFFFF0000u) | ((port + OF_PORT_FONT) & 0xFFFFu)), &ok);
    }
    if (!ok || port == 0u) {
        if (id != NULL) {
            *id = 0;
        }
        return 0;
    }
    if (id != NULL) {
        *id = (int)(int16_t)w;
    }
    leader_tribe_note((int)(int16_t)w);                  /* extension D7k */
    return pdos_fontmap_port_font((int)(int16_t)w, ra);
#else
    (void)ra;
    if (id != NULL) {
        *id = 0;
    }
    return 0;
#endif
}

int pdos_fontmap_seen_count(void)
{
    return g_nseen;
}

int pdos_fontmap_seen(int i, int *id, uint32_t *ra, int *dos, uint32_t *count, int *mapped)
{
    if (i < 0 || i >= g_nseen) {
        return 0;
    }
    if (id != NULL) {
        *id = g_seen[i].id;
    }
    if (ra != NULL) {
        *ra = g_seen[i].ra;
    }
    if (dos != NULL) {
        *dos = g_seen[i].dos;
    }
    if (count != NULL) {
        *count = g_seen[i].count;
    }
    if (mapped != NULL) {
        *mapped = g_seen[i].mapped;
    }
    return 1;
}
