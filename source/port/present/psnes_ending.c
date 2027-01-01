/*
 * psnes_ending.c - the SNES graphics' endings (psnes_ending.h; docs/snes-graphics-record.md 37).
 *
 * The scenes' machine is a copy taken at the edition's Birth's start (its boot and setup done, no world yet); each
 * scene needs of the game only what is written here (checked in the viewer: the scenes from the Birth's start with
 * these fields alone): the tribe (7E:75DB), the year (7E:75D7), the leader's name (7E:7622, the in-game font's
 * codes and FFh), the player's number (7E:15CF), the launch year (7E:F735) and the colonists (7E:F743), the
 * conquered tribes (7E:7608) and their years (7E:7610), the best advance (7E:7620, the edition's number: the core's
 * + 1).
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "dos/pdos_charmap.h"
#include "pamiga_core.h"
#include "psnes_ending.h"
#include "psnes_leader.h"
#include "psnes_names.h"
#include "psnes_play.h"
#include "w16_obs.h"

#define PLAYER 0x15CFu
#define TRIBE 0x75DBu
#define YEAR 0x75D7u
#define LEADER 0x7622u
#define CONQUERED 0x7608u
#define CONQUERED_YEAR 0x7610u
#define ADVANCE 0x7620u
#define LAUNCH 0xF735u
#define COLONISTS 0xF743u
#define FAME_LEVEL 0x7563u              /* the palace's table: the difficulties */
#define FAME_NAME 0x7569u               /* the names, 11 bytes each */
#define FAME_TRIBE 0x75ABu
#define FAME_YEAR 0x75B1u               /* the years (0: an empty row), words */
#define FAME_POPULATION 0x75BDu         /* words, in ten thousands */
#define FAME_SCORE 0x75C9u              /* words */
#define RANK_COUNT 0x0103u              /* the ranking: the ranks below the rate (a word) */
#define RANK_RATE 0x010Du               /* the rate (a word; also at 7E:151D) */
#define RANK_RATE2 0x151Du

/* the core's tribes' plurals in the edition's order (psnes_leader_of_tribe); one packed array, so no run of padding
 * before a name (nodos.py: a linker's zero run before "Babylonians" matched a DOS window) */
static const char k_plurals[14][12] = {"Romans", "Babylonians", "Germans", "Egyptians", "Americans",
                                          "Greeks", "Indians", "Russians", "Zulus", "French",
                                          "Aztecs", "Chinese", "English", "Mongols"};

/* ---- the copy's work RAM -------------------------------------------------------------------------------------- */
int psnes_ending_year(int t)
{
    if (t <= 250) return t * 20 - 4000;
    t -= 250;
    if (t <= 50) return t * 10 + 1000;
    t -= 50;
    if (t <= 50) return t * 5 + 1500;
    t -= 50;
    if (t <= 50) return t * 2 + 1750;
    return t - 50 + 1850;
}

/* the record's payload after its two bytes (PlayReplay 1180:02D3) */
static int payload(int type)
{
    switch (type) {
    case 1: case 9: case 0xC: return 4;
    case 2: case 3: return 1;
    case 5: case 6: case 8: case 0xA: case 0xD: return 2;
    case 0xB: return 3;
    default: return 0;
    }
}

int psnes_ending_conquests(const uint8_t *log, int len, int human, unsigned alt, int tribe[], int year[])
{
    int civ[8], i = 0, n = 0, s;
    for (s = 0; s < 8; s++) civ[s] = alt & 1u << s ? s + 8 : s;
    while (i + 2 <= len) {
        int type = log[i] >> 4, turn = (log[i] & 0xF) << 8 | log[i + 1];
        i += 2;
        if (i + payload(type) > len) break;
        if (type == 0xD) {
            int victim = log[i], by = log[i + 1];
            if (victim >= 1 && victim <= 7) {
                if (by == human && n < PSNES_ENDING_CONQUESTS) {
                    int t = psnes_leader_of_tribe(civ[victim]);
                    if (t != 0) {
                        tribe[n] = t;
                        year[n] = psnes_ending_year(turn);
                        n++;
                    }
                }
                civ[victim] ^= 8;
            }
        }
        i += payload(type);
    }
    return n;
}

static void put16(uint8_t *w, unsigned at, int v)
{
    w[at] = (uint8_t)v;
    w[at + 1u] = (uint8_t)((unsigned)v >> 8);
}

uint32_t psnes_ending_done(int kind)
{
    if (kind == PSNES_ENDING_RANK) return PSNES_ENDING_RANK_DONE;
    return 0x7E0000u | (PSNES_ENDING_CALL + (kind == PSNES_ENDING_CONQUEST ? 18u : kind == PSNES_ENDING_FAME ? 7u : 4u));
}

uint32_t psnes_ending_fill_at(int kind)
{
    return kind == PSNES_ENDING_FAME ? PSNES_ENDING_FILL : kind == PSNES_ENDING_RANK ? PSNES_ENDING_RANK_FILL : 0u;
}

int psnes_ending_holds(int kind)
{
    return kind == PSNES_ENDING_ARRIVAL || kind == PSNES_ENDING_CONQUEST || kind == PSNES_ENDING_FAME ||
           kind == PSNES_ENDING_RANK;
}

int psnes_ending_rank(int score, int difficulty, int *rate)
{
    int i, rank = -1;
    *rate = 0;
    if (score == 0) return -1;
    *rate = (int)(int16_t)(score * (difficulty + 1)) / 50;    /* the core's 16-bit product, IDIV16 */
    for (i = 1; i <= PSNES_ENDING_RANKS; i++)
        if (i * i / 3 < *rate) rank = i - 1;
    return rank;
}

int psnes_ending_tribe_of(const char *plural)
{
    int t;
    for (t = 0; t < 14; t++) {
        const char *a = k_plurals[t], *b = plural;
        while (*a != '\0' && *b != '\0' && (*a | 0x20) == (*b | 0x20)) a++, b++;
        if (*a == '\0' && *b == '\0') return t + 1;
    }
    return 0;
}

void psnes_ending_fill(PsnesMachine *m, const PsnesEndingIn *in)
{
    uint8_t *w = m->wram;
    unsigned i, k;
    if (in->kind == PSNES_ENDING_RANK) {
        put16(w, RANK_COUNT, in->rank + 1);
        return;
    }
    for (i = 0; i < PSNES_ENDING_FAMES; i++) {
        const PsnesEndingFame *f = &in->fame[i];
        uint8_t *name = w + FAME_NAME + 11u * i;
        int used = f->tribe >= 1 && f->tribe <= 14;
        w[FAME_LEVEL + i] = (uint8_t)(used && f->difficulty >= 0 && f->difficulty <= 4 ? f->difficulty : 0);
        w[FAME_TRIBE + i] = (uint8_t)(used ? f->tribe : 0);
        memset(name, 0xFF, 11);
        for (k = 0; used && f->leader[k] != '\0' && k < PSNES_ENDING_FAME_NAME; k++)
            name[k] = (uint8_t)psnes_font_code((unsigned char)f->leader[k]);
        /* a used entry's year 0 (the core's turn 200) would read as empty: 1 AD instead */
        put16(w, FAME_YEAR + 2u * i, used ? (f->year != 0 ? f->year : 1) : 0);
        put16(w, FAME_POPULATION + 2u * i, used && f->population > 0 ? f->population : 0);
        put16(w, FAME_SCORE + 2u * i, used && f->score > 0 ? f->score : 0);
    }
}

static void ending_fields(uint8_t *w, const PsnesEndingIn *in);

int psnes_ending_setup(PsnesMachine *m, const PsnesEndingIn *in)
{
    /* JSL scene; for the throne room SEP #20, LDA #1, STA 7E:06E5, REP #20, JSL C1:0D6D; then BRA to itself */
    static const uint8_t k_epilogue[14] = {0xE2, 0x20, 0xA9, 0x01, 0x8F, 0xE5, 0x06, 0x7E,
                                           0xC2, 0x20, 0x22, 0x6D, 0x0D, 0xC1};
    uint8_t *w = m->wram;
    uint32_t scene;
    unsigned at;
    switch (in->kind) {
    case PSNES_ENDING_ARRIVAL: scene = 0xC3746Cu; break;
    case PSNES_ENDING_CONQUEST: scene = 0xC37FABu; break;
    case PSNES_ENDING_DESTROYED: scene = 0xC36E66u; break;
    case PSNES_ENDING_RULE: scene = 0xC37B7Eu; break;
    case PSNES_ENDING_FAME: scene = 0xC369E6u; break;
    case PSNES_ENDING_RANK: scene = 0xC365AFu; break;
    default: return 0;
    }
    if (in->kind != PSNES_ENDING_FAME && in->kind != PSNES_ENDING_RANK && (in->tribe < 1 || in->tribe > 14)) return 0;
    at = PSNES_ENDING_CALL;
    if (in->kind == PSNES_ENDING_RANK) {
        /* C3:656F's ranking needs what its score page (C3:4570) left: the direct page's 04 = 0Ah, the font and the
         * colours (C3:4A16, a near routine: its RTS to C3:662C's RTL, back here) and DMA channel 1 set for the
         * text buffer 7E:2420 to VRAM 5000h; then on at C3:65AF (the screen made, the ranking, the wait for A) */
        static const uint8_t k_head[10] = {0xE2, 0x20, 0xC2, 0x10, 0xA2, 0x0A, 0x00, 0x86, 0x04, 0x4B};
        static const uint8_t k_dma[31] = {0xE2, 0x20, 0xC2, 0x10, 0xA9, 0x01, 0x8D, 0x10, 0x43, 0xA9, 0x18,
                                          0x8D, 0x11, 0x43, 0xA2, 0x20, 0x24, 0x8E, 0x12, 0x43, 0xA9, 0x7E,
                                          0x8D, 0x14, 0x43, 0xA2, 0x00, 0x08, 0x8E, 0x15, 0x43};
        unsigned back;
        put16(w, RANK_RATE, in->rate);
        put16(w, RANK_RATE2, in->rate);
        memcpy(w + at, k_head, sizeof k_head);  /* SEP #20, REP #10, LDX #000A, STX 04, PHK */
        at += (unsigned)sizeof k_head;
        back = at + 10u - 1u;           /* PEA back - 1 (the RTL's), PEA 662B (the RTS's), JML C3:4A16 */
        w[at++] = 0xF4u;
        w[at++] = (uint8_t)back;
        w[at++] = (uint8_t)(back >> 8);
        w[at++] = 0xF4u;
        w[at++] = 0x2Bu;
        w[at++] = 0x66u;
        w[at++] = 0x5Cu;
        w[at++] = 0x16u;
        w[at++] = 0x4Au;
        w[at++] = 0xC3u;
        memcpy(w + at, k_dma, sizeof k_dma);
        at += (unsigned)sizeof k_dma;
        w[at++] = 0x5Cu;                /* JML C3:65AF; it never comes back (stopped at PSNES_ENDING_RANK_DONE) */
    } else if (in->kind == PSNES_ENDING_FAME) {
        /* LDA #slot (the new row, FFh none), JSL C3:69E6; the table at PSNES_ENDING_FILL */
        w[at++] = 0xA9u;
        w[at++] = (uint8_t)(in->fame_rank >= 0 && in->fame_rank < PSNES_ENDING_FAMES ? in->fame_rank : 0xFF);
        w[at++] = 0;
    } else {
        ending_fields(w, in);
    }
    if (in->kind != PSNES_ENDING_RANK) w[at++] = 0x22u;
    w[at++] = (uint8_t)scene;
    w[at++] = (uint8_t)(scene >> 8);
    w[at++] = (uint8_t)(scene >> 16);
    if (in->kind == PSNES_ENDING_CONQUEST) {
        memcpy(w + at, k_epilogue, sizeof k_epilogue);
        at += (unsigned)sizeof k_epilogue;
    }
    w[at] = 0x80u;
    w[at + 1u] = 0xFEu;
    m->cp.pbr = 0x7Eu;
    m->cp.pc = PSNES_ENDING_CALL;
    m->cp.e = 0;
    m->cp.p = 0x04u;                    /* 16-bit A and index registers, the IRQ masked until the scene clears it */
    m->cp.d = 0;
    m->cp.dbr = 0;
    m->cp.waiting = m->cp.stopped = 0;
    m->stopped_at = 0;
    return 1;
}

/* the endings' fields: the player, the tribe, the year, the leader, the colony's, the cards, the advance */
static void ending_fields(uint8_t *w, const PsnesEndingIn *in)
{
    unsigned i, k;
    w[PLAYER] = 1u;
    w[TRIBE] = (uint8_t)in->tribe;
    put16(w, YEAR, in->year);
    for (i = 0, k = 0; in->leader[i] != '\0' && k < PSNES_ENDING_NAME; i++, k++)
        w[LEADER + k] = (uint8_t)psnes_font_code((unsigned char)in->leader[i]);
    w[LEADER + k] = 0xFFu;
    put16(w, LAUNCH, in->launch_year);
    w[COLONISTS] = (uint8_t)(in->colonists < 0 ? 0 : in->colonists > 255 ? 255 : in->colonists);
    memset(w + CONQUERED, 0, 8);
    memset(w + CONQUERED_YEAR, 0, 2u * PSNES_ENDING_CONQUESTS);
    for (i = 0; (int)i < in->conquests && i < PSNES_ENDING_CONQUESTS; i++) {
        w[CONQUERED + i] = (uint8_t)in->conquered[i];
        put16(w, CONQUERED_YEAR + 2u * i, in->conquered_year[i]);
    }
    w[ADVANCE] = (uint8_t)(in->advance >= 0 && in->advance < 72 ? in->advance + 1 : 0);
}

int psnes_ending_names(PsnesMachine *m, int tribe, const char *leader)
{
    unsigned i, k;
    if (tribe < 1 || tribe > 14) return 0;
    m->wram[TRIBE] = (uint8_t)tribe;
    for (i = 0, k = 0; leader[i] != '\0' && k < PSNES_ENDING_NAME; i++, k++)
        m->wram[LEADER + k] = (uint8_t)psnes_font_code((unsigned char)leader[i]);
    m->wram[LEADER + k] = 0xFFu;
    return 1;
}

/* ---- the core's endings --------------------------------------------------------------------------------------- */
static struct {
    int active, over, waiting, sent;
    int rate;                           /* the ranking's, at its start */
    uint32_t generation;
    PsnesEndingIn m;
} g;

#if !CIV_OBSERVER
int psnes_ending_birth(PsnesMachine *m)
{
    (void)m;
    return 0;
}
#endif

void psnes_ending_reset(void)
{
    uint32_t generation = g.generation + 1u;
    memset(&g, 0, sizeof g);
    g.generation = generation;
}

#if CIV_OBSERVER
static int word(uint32_t at, int *ok)
{
    return core_word(at, ok);
}

/* a core name (NUL-ended within n bytes) folded to 20h..7Eh, 0 when it is not ended */
static int core_name(const uint8_t *raw, size_t n, char out[32])
{
    size_t len;
    for (len = 0; len < n && raw[len] != 0u; len++) {}
    if (len == n) return 0;
    len = pdos_fold(raw, len, (uint8_t *)out, 31u);
    out[len] = '\0';
    return 1;
}

/* the human's tribe, leader and year; 0 when the core's are out of range */
static int human_part(PsnesEndingIn *e, int *human)
{
    uint8_t raw[32];
    int ok = 1, civ = word(PA_g_humanPlayer, &ok), tribe;
    if (!ok || civ < 1 || civ > 7) return 0;
    tribe = word(PA_g_playerCivId + 2u * (unsigned)civ, &ok);
    e->tribe = ok ? psnes_leader_of_tribe(tribe) : 0;
    e->year = word(PA_g_gameYear, &ok);
    if (!ok || e->tribe == 0 || w16q_read((vptr_t)(PA_g_leaderNames + 32u * (unsigned)civ), raw, 32) != 32 ||
        !core_name(raw, 32u, e->leader))
        return 0;
    (void)psnes_names_swap(e->leader, sizeof e->leader);    /* Shaka as the edition's leader (record 42) */
    *human = civ;
    return 1;
}

int psnes_ending_birth(PsnesMachine *m)
{
    PsnesEndingIn e;
    int human = 0;
    memset(&e, 0, sizeof e);
    return human_part(&e, &human) && psnes_ending_names(m, e.tribe, e.leader);
}

/* the core's six Hall of Fame entries (4Eh bytes: the score +0, the difficulty +2, the year +6, the population +0Ch,
 * the leader +0Eh, the plural +2Eh); an entry without a leader's name unused; 0 when an entry's plural is no
 * tribe's (a renamed civilization: the core's page then) */
static int fame_read(PsnesEndingIn *e)
{
    uint8_t b[PSNES_ENDING_FAMES * 0x4E];
    char plural[32];
    int i;
    if (w16q_read((vptr_t)PA_g_hallOfFame, b, sizeof b) != sizeof b) return 0;
    for (i = 0; i < PSNES_ENDING_FAMES; i++) {
        const uint8_t *r = b + 0x4E * i;
        PsnesEndingFame *f = &e->fame[i];
        if (!core_name(r + 0x0E, 32u, f->leader) || !core_name(r + 0x2E, 32u, plural)) return 0;
        if (f->leader[0] == '\0') continue;
        f->tribe = psnes_ending_tribe_of(plural);
        if (f->tribe == 0) return 0;
        f->score = (int16_t)(uint16_t)(r[0] | r[1] << 8);
        f->difficulty = (int16_t)(uint16_t)(r[2] | r[3] << 8);
        f->year = (int16_t)(uint16_t)(r[6] | r[7] << 8);
        f->population = (int16_t)(uint16_t)(r[0xC] | r[0xD] << 8);
    }
    return 1;
}

static void start(int kind, int rank)
{
    PsnesEndingIn e;
    int human = 0, ok = 1;
    memset(&e, 0, sizeof e);
    e.kind = kind;
    e.advance = -1;
    e.fame_rank = rank;
    if (kind == PSNES_ENDING_RANK) {
        e.fame_rank = -1;
        e.rank = rank;
        e.rate = g.rate;
    } else if (kind == PSNES_ENDING_FAME ? !fame_read(&e) : !human_part(&e, &human)) {
        return;
    }
    if (kind == PSNES_ENDING_ARRIVAL) {
        e.launch_year = word(PA_g_spaceshipLaunchYear + 2u * (unsigned)human, &ok);
        e.colonists = word(PA_g_spaceshipHabitation + 2u * (unsigned)human, &ok);
    } else if (kind == PSNES_ENDING_CONQUEST) {
        static uint8_t log[0x1040];
        int len = word(PA_g_replayLogLength, &ok), alt = word(PA_g_altCivSetMask, &ok);
        if (len < 0) len = 0;
        if (len > (int)sizeof log) len = (int)sizeof log;
        if (ok && w16q_read((vptr_t)PA_g_replayLog, log, (uint32_t)len) == (uint32_t)len)
            e.conquests = psnes_ending_conquests(log, len, human, (unsigned)alt, e.conquered, e.conquered_year);
    } else if (kind == PSNES_ENDING_DESTROYED) {
        uint8_t known[10];
        int i;
        if (w16q_read((vptr_t)(PA_g_civKnownAdvances + 10u * (unsigned)human), known, 10) == 10)
            for (i = 71; i >= 0; i--)
                if (known[i >> 3] & 1u << (i & 7)) {
                    e.advance = i;
                    break;
                }
    }
    if (!ok) return;
    g.m = e;
    g.active = 1;
    g.over = g.waiting = g.sent = 0;
    g.generation++;
}

static void stop(void)
{
    g.active = g.waiting = 0;
}
#endif

void psnes_ending_probe(const ObsProbe *p)
{
#if CIV_OBSERVER
    int ok = 1;
    switch (p->id) {
    case OBS_P_ShowSpaceshipArrival:
        if (p->phase == OBS_ENTER) {
            if (w16q_arg16(p, 0) == word(PA_g_humanPlayer, &ok) && ok) start(PSNES_ENDING_ARRIVAL, -1);
        } else {
            OBS_AT_EXIT(OBS_P_ShowSpaceshipArrival);
            if (g.m.kind == PSNES_ENDING_ARRIVAL) stop();
        }
        break;
    case OBS_P_ShowConquerorEnding:
        if (p->phase == OBS_ENTER) {
            start(PSNES_ENDING_CONQUEST, -1);
        } else {
            OBS_AT_EXIT(OBS_P_ShowConquerorEnding);
            if (g.m.kind == PSNES_ENDING_CONQUEST) stop();
        }
        break;
    case OBS_P_ShowCivilizationDestroyed:
        if (p->phase == OBS_ENTER) {
            start(PSNES_ENDING_DESTROYED, -1);
        } else {
            OBS_AT_EXIT(OBS_P_ShowCivilizationDestroyed);
            if (g.m.kind == PSNES_ENDING_DESTROYED) stop();
        }
        break;
    case OBS_P_RunEndGameSequence:
        if (p->phase == OBS_ENTER) {
            /* the years run out (ProcessGameTurn's limit 2100 - 20 x difficulty): no conquest, no arrival */
            int year = word(PA_g_gameYear, &ok), level = word(PA_g_difficultyLevel, &ok);
            int conquest = word(PA_g_conquestVictory, &ok), arrived = word(PA_g_spaceshipArrivedCiv, &ok);
            if (ok && conquest == 0 && (arrived < 1 || arrived > 7) && year >= 2100 - 20 * level)
                start(PSNES_ENDING_RULE, -1);
        } else {
            OBS_AT_EXIT(OBS_P_RunEndGameSequence);
            if (g.m.kind == PSNES_ENDING_RULE) stop();
        }
        break;
    case OBS_P_ShowHallOfFame:
        if (p->phase == OBS_ENTER) {
            start(PSNES_ENDING_FAME, w16q_arg16(p, 0));     /* the new entry's slot, -1 from the title */
        } else {
            OBS_AT_EXIT(OBS_P_ShowHallOfFame);
            if (g.m.kind == PSNES_ENDING_FAME) stop();
        }
        break;
    case OBS_P_ShowCivilizationRatingRanking:
        if (p->phase == OBS_ENTER) {
            /* a score of 0 keeps the core's page (its fallback rank and heading); no rank, no page */
            int rank = psnes_ending_rank(w16q_arg16(p, 1), word(PA_g_difficultyLevel, &ok), &g.rate);
            if (ok && rank >= 0) start(PSNES_ENDING_RANK, rank);
        } else {
            OBS_AT_EXIT(OBS_P_ShowCivilizationRatingRanking);
            if (g.m.kind == PSNES_ENDING_RANK) stop();
        }
        break;
    case OBS_P_WaitForKeyOrClick:
        if (!g.active) break;
        if (p->phase == OBS_ENTER) {
            if ((g.m.kind == PSNES_ENDING_ARRIVAL && p->ra == 0x11D80821u) ||
                (g.m.kind == PSNES_ENDING_CONQUEST && p->ra == 0x118017B5u) ||
                (g.m.kind == PSNES_ENDING_FAME && p->ra == 0x10800562u) ||
                (g.m.kind == PSNES_ENDING_RANK && p->ra == 0x10800968u)) {
                g.waiting = 1;
                g.sent = 0;
            }
        } else {
            OBS_AT_EXIT(OBS_P_WaitForKeyOrClick);
            g.waiting = 0;
        }
        break;
    default: break;
    }
#else
    (void)p;
#endif
}

int psnes_ending_ready(void)
{
    return g.active;
}

const PsnesEndingIn *psnes_ending_model(void)
{
    return &g.m;
}

uint32_t psnes_ending_generation(void)
{
    return g.generation;
}

void psnes_ending_over(void)
{
    g.over = 1;
}

int psnes_ending_release(int shown, HostEvent *out, int max)
{
    if (!shown || !g.active || !g.over || !g.waiting || g.sent || max < 2 || !psnes_ending_holds(g.m.kind)) return 0;
    memset(out, 0, 2u * sizeof *out);
    out[0].type = HOST_EV_KEYDOWN;
    out[0].vk = 0x1Bu;
    out[0].scan = 1u;
    out[0].ch = (uint16_t)(0x8000u | 0x1Bu);
    out[1] = out[0];
    out[1].type = HOST_EV_KEYUP;
    out[1].ch = 0;
    g.sent = 1;
    return 2;
}
