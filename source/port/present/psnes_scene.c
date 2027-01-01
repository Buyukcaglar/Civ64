/*
 * psnes_scene.c - the SNES graphics' city scenes (psnes_scene.h; docs/snes-graphics-record.md 25).
 *
 * The scene's machine is a copy taken at the edition's Birth's start (its boot and setup done, no world yet); the
 * city picture C1:3942 needs of the game only what is written here (checked against the cartridge's own records in
 * the viewer: the pictures of all modes equal with only these fields): the city's record (7E:7839 + 41 (n - 1): the
 * owner, the name, the size, the specialists, the improvements, the layout byte, the item made), the owner's count
 * of advances and their bits (7E:7654 + 67 (owner - 1)), the wonders' cities (7E:75E3), the year (7E:75D7) and the
 * citizens the city window counted (7E:1990..1992).  The owner is always the civilization 1 of the copy: its block
 * holds the city's owner's advances.
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "pamiga_core.h"
#include "psnes_play.h"
#include "psnes_scene.h"
#include "w16_obs.h"

#define RECORDS 0x7839u                 /* the cities' records, 41 bytes each */
#define RECORD 41u
#define CIVS 0x7654u                    /* the civilizations' blocks, 67 bytes each: the count, the advances' bits */
#define CIV 67u
#define WONDERS 0x75E3u                 /* each wonder's city (its record's number), 0: none */
#define YEAR 0x75D7u
#define CITIZENS 0x1990u                /* the happy, content and unhappy citizens */
#define CALL_END 0x1E14u                /* the call's last instruction (7E:1E14): a branch to itself */
#define NAME_MAX 14                     /* the record's name: at most 14 characters and FFh (+2..+10h) */


/* ---- the copy's work RAM -------------------------------------------------------------------------------------- */
void psnes_scene_modes(int kind, int *first, int *second)
{
    *second = -1;
    switch (kind) {
    case PSNES_SCENE_FOUNDED: *first = 4; *second = 5; break;
    case PSNES_SCENE_BUILT: *first = 0; break;
    case PSNES_SCENE_CELEBRATION: *first = 1; break;
    case PSNES_SCENE_DISORDER: *first = 2; break;
    case PSNES_SCENE_CAPTURED: *first = 3; break;
    default: *first = -1; break;
    }
}

int psnes_scene_item(int mode)
{
    if (mode >= 2 && mode <= 21) return mode;               /* an improvement */
    if (mode >= 25 && mode <= 45) return 0x40 | (mode - 24);   /* a wonder */
    return 0;
}

/* LDA #city, LDX #mode, JSL C1:3942 at w + at (10 bytes) */
static void call(uint8_t *w, unsigned at, unsigned city, int mode)
{
    static const uint8_t k_call[10] = {0xA9, 0, 0, 0xA2, 0, 0, 0x22, 0x42, 0x39, 0xC1};
    memcpy(w + at, k_call, sizeof k_call);
    w[at + 1u] = (uint8_t)city;
    w[at + 4u] = (uint8_t)mode;
}

int psnes_scene_setup(PsnesMachine *m, const PsnesSceneIn *in)
{
    const PsnesCityViewIn *c = &in->city;
    uint8_t *w = m->wram, *rec;
    unsigned n = (unsigned)c->index, i, k;
    int first, second, size = c->size < 0 ? 0 : c->size > 255 ? 255 : c->size;
    psnes_scene_modes(in->kind, &first, &second);
    if (first < 0 || c->index < 1 || c->index > 128) return 0;
    rec = w + RECORDS + RECORD * (n - 1u);
    memset(rec, 0, RECORD);
    rec[0] = 1u;
    for (i = 0, k = 0; c->name[i] != '\0' && k < NAME_MAX; i++, k++)
        rec[2u + k] = (uint8_t)psnes_font_code((unsigned char)c->name[i]);   /* 0: a space or a sign it lacks */
    rec[2u + k] = 0xFFu;
    rec[0x11] = (uint8_t)size;
    rec[0x15] = (uint8_t)(c->specialists < 0 ? 0 : c->specialists > 255 ? 255 : c->specialists);
    rec[0x16] = (uint8_t)c->specialist_types;
    rec[0x17] = (uint8_t)(c->specialist_types >> 8);
    rec[0x18] = (uint8_t)c->buildings;
    rec[0x19] = (uint8_t)(c->buildings >> 8);
    rec[0x1A] = (uint8_t)(c->buildings >> 16 & 0x1Fu);
    rec[0x20] = (uint8_t)c->style;
    rec[0x22] = (uint8_t)(in->kind == PSNES_SCENE_BUILT ? in->built : 0);
    memset(w + CIVS, 0, CIV);
    w[CIVS] = (uint8_t)(c->advances < 0 ? 0 : c->advances > 255 ? 255 : c->advances);
    memcpy(w + CIVS + 1u, in->known, sizeof in->known);
    for (i = 0; i < 21u; i++) w[WONDERS + i] = (uint8_t)(c->wonders & 1u << i ? n : 0u);
    w[YEAR] = (uint8_t)c->year;
    w[YEAR + 1u] = (uint8_t)((unsigned)c->year >> 8);
    w[CITIZENS] = (uint8_t)(c->happy < 0 ? 0 : c->happy > 255 ? 255 : c->happy);
    w[CITIZENS + 1u] = (uint8_t)(c->content < 0 ? 0 : c->content > 255 ? 255 : c->content);
    w[CITIZENS + 2u] = (uint8_t)(c->unhappy < 0 ? 0 : c->unhappy > 255 ? 255 : c->unhappy);
    /* the call: one (then a branch over the second's place) or two, then a branch to itself */
    call(w, PSNES_SCENE_CALL, n, first);
    if (second >= 0) {
        call(w, PSNES_SCENE_CALL + 10u, n, second);
    } else {
        w[PSNES_SCENE_CALL + 10u] = 0x80u;
        w[PSNES_SCENE_CALL + 11u] = (uint8_t)(CALL_END - (PSNES_SCENE_CALL + 12u));
    }
    w[CALL_END] = 0x80u;
    w[CALL_END + 1u] = 0xFEu;
    m->cp.pbr = 0x7Eu;
    m->cp.pc = PSNES_SCENE_CALL;
    m->cp.e = 0;
    m->cp.p = 0x04u;                    /* 16-bit A and index registers, the IRQ masked (C1:3942 keeps it) */
    m->cp.d = 0;
    m->cp.dbr = 0;
    m->cp.waiting = m->cp.stopped = 0;
    m->stopped_at = 0;
    return 1;
}

int psnes_scene_mode(const PsnesMachine *m)
{
    return m->wram[PSNES_SCENE_MODE];
}

/* ---- the core's scenes ---------------------------------------------------------------------------------------- */
static struct {
    int depth;                          /* ShowCityView's nesting */
    int active, second, owner_depth;
    int pending;                        /* a ShowCityView with the mode -2 of an unknown caller: its city, or -1 */
    uint32_t generation;
    PsnesSceneIn m;
} g = {0, 0, 0, 0, -1, 0, {0}};

void psnes_scene_reset(void)
{
    uint32_t generation = g.generation + 1u;
    memset(&g, 0, sizeof g);
    g.pending = -1;
    g.generation = generation;
}

#if CIV_OBSERVER
static int minus2(int kind)
{
    return kind == PSNES_SCENE_CELEBRATION || kind == PSNES_SCENE_DISORDER || kind == PSNES_SCENE_CAPTURED;
}

static void stop(void)
{
    g.active = g.second = 0;
    g.generation++;
}

/* the scene of the core's city at its start */
static int start(int kind, int city, int built)
{
    PsnesSceneIn s;
    uint8_t owner = 0;
    memset(&s, 0, sizeof s);
    if (!psnes_cityview_read(city, &s.city) ||
        w16q_read((vptr_t)(PA_g_cities + 28u * (unsigned)city + 11u), &owner, 1) != 1 || owner > 7u ||
        w16q_read((vptr_t)(PA_g_civKnownAdvances + 10u * owner), s.known, 10) != 10)
        return 0;
    s.kind = kind;
    s.built = built;
    g.m = s;
    g.active = 1;
    g.second = 0;
    g.generation++;
    return 1;
}
#endif

void psnes_scene_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    int kind;
    switch (p->id) {
    case OBS_P_ShowCityFoundedAnimation:
        if (p->phase == OBS_ENTER) {
            if (g.active) stop();
            (void)start(PSNES_SCENE_FOUNDED, w16q_arg16(p, 0), 0);
        } else {
            OBS_AT_EXIT(OBS_P_ShowCityFoundedAnimation);
            if (g.active && g.m.kind == PSNES_SCENE_FOUNDED) stop();
        }
        break;
    case OBS_P_ShowCityView:
        if (p->phase == OBS_ENTER) {
            int city = w16q_arg16(p, 0), mode = w16q_arg16(p, 1);
            g.depth++;
            if (g.active && g.m.kind == PSNES_SCENE_FOUNDED) {
                if (mode == -3) g.second = 1;   /* the founding's city view (11B8:18C2) */
            } else if (g.depth == 1 && psnes_scene_item(mode) != 0) {
                if (g.active) stop();
                if (start(PSNES_SCENE_BUILT, city, psnes_scene_item(mode))) g.owner_depth = g.depth;
            } else if (g.depth == 1 && mode == -2) {
                /* its picture stays for the animation that follows (1030:6929, 1030:6E0A, 1038:04DA) */
                kind = p->ra == 0x10306E0Fu   ? PSNES_SCENE_CELEBRATION
                       : p->ra == 0x1030692Eu ? PSNES_SCENE_DISORDER
                       : p->ra == 0x103804DFu ? PSNES_SCENE_CAPTURED
                                              : PSNES_SCENE_NONE;
                if (g.active) stop();
                g.pending = -1;
                if (kind == PSNES_SCENE_NONE) g.pending = city;
                else (void)start(kind, city, 0);
            }
        } else {
            OBS_AT_EXIT(OBS_P_ShowCityView);
            if (g.active && g.m.kind == PSNES_SCENE_BUILT && g.depth == g.owner_depth) stop();
            if (g.depth > 0) g.depth--;
        }
        break;
    case OBS_P_PlayCelebrationAnimation:
    case OBS_P_PlayCivilDisorderAnimation:
    case OBS_P_PlayCityCaptureAnimation:
        kind = p->id == OBS_P_PlayCelebrationAnimation     ? PSNES_SCENE_CELEBRATION
               : p->id == OBS_P_PlayCivilDisorderAnimation ? PSNES_SCENE_DISORDER
                                                           : PSNES_SCENE_CAPTURED;
        if (p->phase == OBS_ENTER) {
            if (g.active && minus2(g.m.kind) && g.m.kind != kind) {
                g.m.kind = kind;
                g.generation++;
            } else if (!g.active && g.pending >= 0) {
                (void)start(kind, g.pending, 0);
            }
            g.pending = -1;
        } else {
            OBS_AT_EXIT(OBS_P_PlayCelebrationAnimation);
            if (g.active && minus2(g.m.kind)) stop();
        }
        break;
    default: break;
    }
#else
    (void)p;
#endif
}

int psnes_scene_ready(void)
{
    return g.active;
}

const PsnesSceneIn *psnes_scene_model(void)
{
    return &g.m;
}

uint32_t psnes_scene_generation(void)
{
    return g.generation;
}

int psnes_scene_second(void)
{
    return g.active && g.second;
}

int psnes_scene_filter(const HostEvent *e, HostEvent *out, int max)
{
    if (max < 1 || !g.active || (e->type != HOST_EV_LBUTTONDOWN && e->type != HOST_EV_RBUTTONDOWN)) return 0;
#if CIV_OBSERVER
    if (g.m.kind == PSNES_SCENE_FOUNDED && !g.second) {
        int n = core_click(w16q_active(), out, max);
        if (n > 0) return n;
    }
#endif
    memset(out, 0, sizeof *out);
    out[0].type = HOST_EV_CHAR;
    out[0].ch = (uint16_t)(0x8000u | 0x20u);
    return 1;
}
