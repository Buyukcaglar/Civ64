/*
 * civ64_game.c - the hand-over from civ64_main.c to the game, in a file without <windows.h>:
 * the translated program's WinMain (1008:0000, core/gen/civ_core.h) shares its name with the
 * Win32 entry point that <windows.h> declares.  Portable C.
 *
 * UNITS-64: the optional units.ini beside civ64.exe (docs/units-ini-record.md).  The game's unit
 * table g_unitTypes (1420:1A38, 28 records of 22 bytes: +4 moves, +8 attack, +0Ah defense, +0Ch
 * cost in tens of shields) is initialised data of the game's DGROUP; the parsed values are
 * written over it once, after the task start-up has loaded DGROUP and before the game's WinMain.
 * A new game (Start a New Game, Play on EARTH, Customize World) then uses them.  The game's own
 * save format carries the whole table (SerializeUnitTypeTable, 10F8:10BD), so a loaded save
 * replaces it with the values that game was played with, and a save made under units.ini keeps
 * its values wherever it is loaded.
 */
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "../core/gen/civ_core.h"
#include "../core/gen/civ_layout.h"
#include "../rt/rt_api.h"
#include "../rt/rt_int.h"
#include "civ64_game.h"

#define UNITS_N 28
#define UNIT_REC 22u
#define UNIT_OF_MOVES 0x4u
#define UNIT_OF_ATTACK 0x8u
#define UNIT_OF_DEFENSE 0xAu
#define UNIT_OF_COST 0xCu

/* the names the game shows, in table order (the Windows edition's civdata0.rsc list) */
static const char *const g_unit_names[UNITS_N] = {
    "Settlers", "Militia", "Phalanx", "Legion", "Musketeers", "Riflemen", "Cavalry", "Knights",
    "Catapult", "Cannon", "Chariot", "Armor", "Mech. Inf.", "Artillery", "Fighter", "Bomber",
    "Trireme", "Sail", "Frigate", "Ironclad", "Cruiser", "Battleship", "Submarine", "Carrier",
    "Transport", "Nuclear", "Diplomat", "Caravan"
};

typedef struct UnitRule {
    int set;
    int attack, defense, moves, cost;   /* cost in shields, a multiple of 10 */
} UnitRule;

static UnitRule g_rules[UNITS_N];

static int16_t units_winmain(uint32_t ra, uint16_t hInstance, uint16_t hPrevInstance, vptr_t lpCmdLine,
                             int16_t nCmdShow)
{
    int i;
    for (i = 0; i < UNITS_N; i++) {
        if (g_rules[i].set) {
            uint32_t r = (uint32_t)VA_g_unitTypes + UNIT_REC * (uint32_t)i;
            mem_wr16((vptr_t)(r + UNIT_OF_MOVES), (uint16_t)g_rules[i].moves);
            mem_wr16((vptr_t)(r + UNIT_OF_ATTACK), (uint16_t)g_rules[i].attack);
            mem_wr16((vptr_t)(r + UNIT_OF_DEFENSE), (uint16_t)g_rules[i].defense);
            mem_wr16((vptr_t)(r + UNIT_OF_COST), (uint16_t)(g_rules[i].cost / 10));
        }
    }
    return WinMain(ra, hInstance, hPrevInstance, lpCmdLine, nCmdShow);
}

void civ64_run_game(void)
{
    int i, any = 0;
    for (i = 0; i < UNITS_N; i++) {
        any |= g_rules[i].set;
    }
    rt_winmain = any ? units_winmain : WinMain;
    rt_WinStartupEntry(0u);
}

/* ---- the parser ---- */

/* a name reduced to its lower-case letters and digits ("Mech. Inf." -> "mechinf") */
static void squash(const char *s, size_t n, char *out, size_t out_n)
{
    size_t i, k = 0;
    for (i = 0; i < n && k + 1u < out_n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 128u && isalnum(c)) {
            out[k++] = (char)tolower(c);
        }
    }
    out[k] = 0;
}

static void trim(const char **s, size_t *n)
{
    while (*n > 0u && (**s == ' ' || **s == '\t')) {
        (*s)++;
        (*n)--;
    }
    while (*n > 0u && ((*s)[*n - 1u] == ' ' || (*s)[*n - 1u] == '\t' || (*s)[*n - 1u] == '\r')) {
        (*n)--;
    }
}

static void add_warn(char *warn, size_t warn_n, int line, const char *what)
{
    size_t used = strlen(warn);
    char one[200];
    if (line > 0) {
        (void)snprintf(one, sizeof one, "Line %d: %s\n", line, what);
    } else {
        (void)snprintf(one, sizeof one, "%s\n", what);
    }
    if (used + strlen(one) + 1u < warn_n) {
        memcpy(warn + used, one, strlen(one) + 1u);
    } else if (used + 5u < warn_n && (used < 4u || strcmp(warn + used - 4u, "...\n") != 0)) {
        memcpy(warn + used, "...\n", 5u);
    }
}

/* four whole numbers separated by commas: 1, else 0 */
static int four_numbers(const char *s, size_t n, int v[4])
{
    size_t i = 0;
    int k;
    for (k = 0; k < 4; k++) {
        long x = 0;
        int digits = 0, neg = 0;
        while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
        if (i < n && (s[i] == '-' || s[i] == '+')) {
            neg = s[i] == '-';
            i++;
        }
        while (i < n && s[i] >= '0' && s[i] <= '9') {
            if (x < 100000L) x = x * 10L + (s[i] - '0');
            digits++;
            i++;
        }
        if (digits == 0) return 0;
        v[k] = (int)(neg ? -x : x);
        while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
        if (k < 3) {
            if (i >= n || s[i] != ',') return 0;
            i++;
        }
    }
    return i == n;
}

int civ64_units_parse(const char *text, size_t len, char *warn, size_t warn_n, char *name, size_t name_n)
{
    enum { SEC_NONE, SEC_RULES, SEC_UNITS, SEC_OTHER } sec = SEC_NONE;
    size_t pos = 0;
    int line = 0, changed = 0, i;
    unsigned char seen[UNITS_N] = {0};
    char msg[160];
    if (warn_n > 0u) warn[0] = 0;
    if (name_n > 0u) name[0] = 0;
    memset(g_rules, 0, sizeof g_rules);
    if (len >= 3u && (unsigned char)text[0] == 0xEFu && (unsigned char)text[1] == 0xBBu &&
        (unsigned char)text[2] == 0xBFu) {
        pos = 3u;                                 /* the UTF-8 byte-order mark */
    } else if (len >= 2u && (((unsigned char)text[0] == 0xFFu && (unsigned char)text[1] == 0xFEu) ||
                             ((unsigned char)text[0] == 0xFEu && (unsigned char)text[1] == 0xFFu))) {
        add_warn(warn, warn_n, 0, "The file is saved as UTF-16 (\"Unicode\"); save it as UTF-8 or ANSI. "
                                  "Nothing was changed.");
        return 0;
    }
    while (pos < len) {
        const char *s = text + pos;
        size_t n = 0, k;
        const char *eq;
        while (pos + n < len && s[n] != '\n') n++;
        pos += n + 1u;
        line++;
        for (k = 0; k < n; k++) {                 /* a comment: ; or # to the end of the line */
            if (s[k] == ';' || s[k] == '#') {
                n = k;
                break;
            }
        }
        trim(&s, &n);
        if (n == 0u) continue;
        if (s[0] == '[') {
            char sq[32];
            if (s[n - 1u] != ']') {
                add_warn(warn, warn_n, line, "a section name needs its closing ]; the lines after it are ignored.");
                sec = SEC_OTHER;
                continue;
            }
            squash(s + 1, n - 2u, sq, sizeof sq);
            sec = strcmp(sq, "units") == 0 ? SEC_UNITS : strcmp(sq, "rules") == 0 ? SEC_RULES : SEC_OTHER;
            if (sec == SEC_OTHER) {
                add_warn(warn, warn_n, line, "unknown section (only [Rules] and [Units] are read); its lines are ignored.");
            }
            continue;
        }
        if (sec == SEC_OTHER) continue;
        eq = memchr(s, '=', n);
        if (eq == NULL) {
            add_warn(warn, warn_n, line, "no = sign; the line is ignored.");
            continue;
        }
        {
            const char *key = s, *val = eq + 1;
            size_t kn = (size_t)(eq - s), vn = n - kn - 1u;
            char sq[32];
            trim(&key, &kn);
            trim(&val, &vn);
            squash(key, kn, sq, sizeof sq);
            if (sec == SEC_RULES || (sec == SEC_NONE && strcmp(sq, "name") == 0)) {
                if (strcmp(sq, "name") == 0) {
                    size_t c = vn < name_n - 1u ? vn : name_n - 1u;
                    memcpy(name, val, c);
                    name[c] = 0;
                } else {
                    add_warn(warn, warn_n, line, "unknown setting in [Rules] (only Name is read); ignored.");
                }
                continue;
            }
            if (sec == SEC_NONE) {
                add_warn(warn, warn_n, line, "a unit line before the [Units] section; ignored.");
                continue;
            }
            for (i = 0; i < UNITS_N; i++) {
                char un[32];
                squash(g_unit_names[i], strlen(g_unit_names[i]), un, sizeof un);
                if (strcmp(un, sq) == 0) break;
            }
            if (i == UNITS_N || sq[0] == 0) {
                char shown[40];
                size_t c = kn < sizeof shown - 1u ? kn : sizeof shown - 1u;
                memcpy(shown, key, c);
                shown[c] = 0;
                (void)snprintf(msg, sizeof msg, "\"%s\" is not a unit of the game; the line is ignored.", shown);
                add_warn(warn, warn_n, line, msg);
                continue;
            }
            {
                int v[4];
                const char *nm = g_unit_names[i];
                if (!four_numbers(val, vn, v)) {
                    (void)snprintf(msg, sizeof msg, "%s needs four whole numbers: attack, defense, moves, cost; "
                                   "the line is ignored.", nm);
                    add_warn(warn, warn_n, line, msg);
                    continue;
                }
                if (v[0] < 0 || v[0] > 99) {
                    (void)snprintf(msg, sizeof msg, "%s: attack %d is outside 0..99; the line is ignored.", nm, v[0]);
                    add_warn(warn, warn_n, line, msg);
                    continue;
                }
                if (v[1] < 0 || v[1] > 99) {
                    (void)snprintf(msg, sizeof msg, "%s: defense %d is outside 0..99; the line is ignored.", nm, v[1]);
                    add_warn(warn, warn_n, line, msg);
                    continue;
                }
                if (v[2] < 1 || v[2] > 20) {
                    (void)snprintf(msg, sizeof msg, "%s: moves %d is outside 1..20; the line is ignored.", nm, v[2]);
                    add_warn(warn, warn_n, line, msg);
                    continue;
                }
                if (v[3] < 10 || v[3] > 300) {
                    (void)snprintf(msg, sizeof msg, "%s: cost %d is outside 10..300 shields; the line is ignored.",
                                   nm, v[3]);
                    add_warn(warn, warn_n, line, msg);
                    continue;
                }
                if (v[3] % 10 != 0) {
                    int r = (v[3] + 5) / 10 * 10;
                    (void)snprintf(msg, sizeof msg, "%s: the game counts costs in tens of shields; cost %d is used "
                                   "as %d.", nm, v[3], r);
                    add_warn(warn, warn_n, line, msg);
                    v[3] = r;
                }
                if (seen[i]) {
                    (void)snprintf(msg, sizeof msg, "%s is listed more than once; this later line is used.", nm);
                    add_warn(warn, warn_n, line, msg);
                }
                seen[i] = 1;
                g_rules[i].set = 1;
                g_rules[i].attack = v[0];
                g_rules[i].defense = v[1];
                g_rules[i].moves = v[2];
                g_rules[i].cost = v[3];
            }
        }
    }
    for (i = 0; i < UNITS_N; i++) {
        changed += g_rules[i].set;
    }
    return changed;
}
