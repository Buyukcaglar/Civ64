/*
 * psnes_info_page.c - the SNES graphics' World reports (psnes_info.h; docs/snes-graphics-record.md 31).
 *
 * The pages are the edition's Information screens as the viewer's dumps show them (build/snes-analysis/emu: mode 1,
 * the logo pattern on BG3, the page on BG1): the map is built entry by entry as the cartridge leaves it, here with
 * the tiles numbered by their sheets (000h..0FFh the advisor sheet of psnes_report.h's art, 100h.. the score sheet
 * D2:1880 and 140h.. the units sheet D2:12D0, both 2 bits a pixel, 180h + d / 190h + d the large digits D2:0F30 /
 * D2:1130, 1A0h + k / 1B0h + k the buttons D2:1580), the text in the in-game font, the building icons as the city
 * page's.  The layouts (rows, columns of the 32 x 28 map): Top Five the title at rows 2, 3 from column 2, the box
 * 5..26 / 1..30, each city 32 pixels (its line at x 32, its citizens and wonders below; a big city's citizens closer
 * to leave room for three wonders); the Score the box 1..26 / 1..30, "CIVILIZATION SCORE" at row 3, the citizens at
 * row 6 (the pairs that do not fit at row 8), "Achievements:" at 10 and its items from 12; the
 * Demographics the title at rows 2, 3, the buttons at 4, 5 (columns 13, 15, 17), the rows every 3 from row 6 (the
 * label at x 16, the value from column 16, the rank at 28); the Wonders the title at rows 2, 3 from column 4, the
 * buttons at 5, 6 (columns 26, 28), four wonders 40 pixels apart from y 56 (the icon at x 16, the lines of 25 at
 * x 48: 16 pixels left of the edition's for the core's longer words);
 * the historian its headings from y 16 and its lines 24 pixels apart from y 56 at x 24; the World Map the edition's
 * BG2 D2:7916 (32 x 32 entries shown from row 1, its vertical offset 8; the tiles D2:9116, the World Map's colours)
 * over the window of squares at (16, 24) and the view's frame; the Hall of Fame (the edition has none) its title
 * centred at row 2 and Top Five's box, each entry 32 pixels (its first row at x 16, its second at x 40, the new
 * entry in the message box's red).  Pure C over the given image and model.
 */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "psnes_info.h"
#include "psnes_menu.h"
#include "psnes_play.h"
#include "psnes_ppu.h"

#define ROM(b, o) ((uint32_t)((b) - 0xC0) << 16 | (uint32_t)(o))
#define TEXTS ROM(0xC4, 0x0000)         /* the edition's texts: 48 offsets in the bank, FEh between items, FFh end */
#define SCORE_SHEET ROM(0xD2, 0x1880)   /* C I V L Z A T O N S R E, '-', 'x', '(' over, ')' over: 2 bits a pixel */
#define UNITS ROM(0xD2, 0x12D0)         /* '.', st, nd, rd, th, '%', the coin, million, Mtons ..: 2 bits a pixel */
#define DIGIT_TOP ROM(0xD2, 0x0F30)     /* the large digits' upper halves, */
#define DIGIT_LOW ROM(0xD2, 0x1130)     /* their lower halves */
#define BUTTONS ROM(0xD2, 0x1580)       /* up, left, right, down: k 0..7 over 10h + k */
#define ROM_END ROM(0xD2, 0x1A00)
#define WMAP ROM(0xD2, 0x7916)          /* the World Map screen's BG2: 32 x 32 entries */
#define WTILES ROM(0xD2, 0x9116)        /* its 64 tiles, 4 bits a pixel */
#define WEND ROM(0xD2, 0x9916)
#define WIN_X 16                        /* the World Map's window */
#define WIN_Y 24

#define W PSNES_PPU_W
#define H PSNES_PPU_LINES
#define HF 0x4000u
#define VF 0x8000u
#define E(t, p) ((uint16_t)((unsigned)(t) | (unsigned)(p) << 10))

/* the edition's texts used */
enum { TEXT_SCORE = 11, TEXT_WONDERS = 36, TEXT_DEMO = 41, TEXT_TOP5 = 44 };
/* the Score's labels (text 11's items) */
enum { L_CITIZENS, L_ACHIEVEMENTS, L_WONDERS, L_SPACESHIP, L_SUCCESS, L_POLLUTION, L_PEACE, L_FUTURE, L_TOTAL,
       L_BONUS };

#define T_CORNER 0x0D0u                 /* the advisor sheet: a box's corner, edge, side, fill */
#define T_EDGE 0x0D1u
#define T_SIDE 0x0D2u
#define T_FILL 0x0D3u
#define T_BIG 0x0E0u                    /* the bold digits 0E0h + d over 0F0h + d */
#define T_PEOPLE 0x080u                 /* the citizens 080h + k over 090h + k */
#define T_SCORE 0x100u                  /* the score sheet */
#define T_UNIT 0x140u                   /* the units sheet */
#define T_DIGIT 0x180u                  /* the large digits 180h + d over 190h + d */
#define T_BUTTON 0x1A0u                 /* the buttons 1A0h + k over 1B0h + k */
#define S_MINUS 12u                     /* the score sheet's '-', '(' (over 0Fh), ')' (over 11h) */
#define S_OPEN 14u
#define S_CLOSE 16u
#define U_DOT 1u                        /* the units sheet's '.', st (nd, rd, th follow), '%', the coin */
#define U_ST 3u
#define U_PERCENT 7u
#define U_COIN 8u

/* the map's palettes: 0 the texts' (CA:0333), 1..4 the advisor art's rows 1..4 (1 the boxes', 4 the citizens' and
 * the large digits'), 5..7 the buttons' (normal, chosen, not available) */
enum { P_TEXT = 0, P_BOX = 1, P_PEOPLE = 4, P_BUTTON = 5, P_FOCUS = 6, P_OFF = 7 };

static const uint32_t k_pal[4] = {ROM(0xCA, 0x0333), ROM(0xC3, 0x6462), ROM(0xC3, 0x6482), ROM(0xC3, 0x64C2)};

int psnes_info_art_init(PsnesInfoArt *a, const uint8_t *rom, uint32_t size)
{
    int p, c;
    memset(a, 0, sizeof *a);
    if (rom == NULL || size < ROM_END) return 0;
    for (p = 0; p < 4; p++)
        for (c = 0; c < 16; c++)
            a->pal[p][c] = psnes_ppu_xrgb((uint16_t)(rom[k_pal[p] + 2u * (unsigned)c] |
                                                     rom[k_pal[p] + 2u * (unsigned)c + 1u] << 8));
    a->rom = rom;
    a->world_ok = size >= WEND;
    a->ok = 1;
    return 1;
}

/* ---- the words ------------------------------------------------------------------------------------------------ */
int psnes_info_value(const char *s, PsnesInfoValue *v)
{
    static const struct {
        const char *word;
        int unit;
    } k_unit[] = {{"%", PSNES_INFO_UNIT_PERCENT},        {"million", PSNES_INFO_UNIT_MILLION},
                  {"Mtons", PSNES_INFO_UNIT_MTONS},      {"sq.miles", PSNES_INFO_UNIT_SQMILES},
                  {"tons/year", PSNES_INFO_UNIT_TONS_YEAR}, {"per capita", PSNES_INFO_UNIT_PER_CAPITA},
                  {"children", PSNES_INFO_UNIT_CHILDREN}, {"years", PSNES_INFO_UNIT_YEARS},
                  {"yrs", PSNES_INFO_UNIT_YEARS}};
    int digits = 0;
    size_t i;
    memset(v, 0, sizeof *v);
    while (*s == ' ') s++;
    for (; *s != '\0'; s++) {
        int ok = (*s >= '0' && *s <= '9') || (*s == '-' && v->n == 0) || (*s == '.' && digits > 0);
        if (*s == ',' && digits > 0) continue;
        if (!ok) break;
        if (v->n < PSNES_INFO_DIGITS) v->c[v->n++] = *s;
        digits += *s >= '0' && *s <= '9';
    }
    while (v->n > 1 + (v->c[0] == '-') && v->c[v->c[0] == '-'] == '0' &&     /* the core's "00 tons/year": 0 */
           v->c[1 + (v->c[0] == '-')] >= '0' && v->c[1 + (v->c[0] == '-')] <= '9') {
        int at = v->c[0] == '-';
        memmove(v->c + at, v->c + at + 1, (size_t)(v->n - at - 1));
        v->n--;
    }
    for (i = 0; i < sizeof k_unit / sizeof k_unit[0]; i++)
        if (strstr(s, k_unit[i].word) != NULL) {
            v->unit = k_unit[i].unit;
            break;
        }
    if (digits == 0) memset(v, 0, sizeof *v);
    return digits > 0;
}

int psnes_info_number(const char *s)
{
    long n = 0;
    int neg = 0;
    for (; *s != '\0' && !(*s >= '0' && *s <= '9'); s++) neg = *s == '-';
    for (; *s >= '0' && *s <= '9' && n < 100000L; s++) n = 10 * n + (*s - '0');
    return (int)(neg ? -n : n);
}

static void copy(char *to, const char *from, size_t n, size_t cap)
{
    if (cap == 0u) return;
    if (n > cap - 1u) n = cap - 1u;
    memcpy(to, from, n);
    to[n] = '\0';
}

void psnes_info_split(const char *s, int width, char *first, char *second, size_t cap)
{
    size_t len = strlen(s), w = width > 0 ? (size_t)width : 1u, cut = 0, i;
    copy(second, "", 0, cap);
    if (len <= w) {
        copy(first, s, len, cap);
        return;
    }
    for (i = 0; i + 4u <= len && i + 3u <= w; i++)      /* " of " / " in ": the first row with it */
        if (s[i] == ' ' && (strncmp(s + i, " of ", 4) == 0 || strncmp(s + i, " in ", 4) == 0)) cut = i + 3u;
    if (cut != 0u) {
        copy(first, s, cut, cap);
        copy(second, s + cut + 1u, len - cut - 1u, cap);
        return;
    }
    for (i = w; i > 0u && s[i] != ' '; i--) {}
    if (i == 0u) {                      /* one long word: at the letter */
        copy(first, s, w, cap);
        copy(second, s + w, len - w, cap);
        return;
    }
    copy(first, s, i, cap);
    copy(second, s + i + 1u, len - i - 1u, cap);
}

void psnes_info_short(const char *s, char *out, size_t cap)
{
    static const char k_cut[] = " Civilization of the";
    const char *at = strstr(s, k_cut);
    size_t n;
    if (cap == 0u) return;
    if (at == NULL) {
        copy(out, s, strlen(s), cap);
        return;
    }
    n = (size_t)(at - s);
    copy(out, s, n, cap);
    n = strlen(out);
    copy(out + n, at + sizeof k_cut - 1u, strlen(at + sizeof k_cut - 1u), cap - n);
}

static int count(const PsnesInfoModel *m)
{
    switch (m->kind) {
    case PSNES_INFO_WONDERS: return m->nwonders;
    case PSNES_INFO_DEMO: return m->ndemo;
    default: return 0;
    }
}

void psnes_info_clamp(PsnesInfoModel *m)
{
    int last = count(m) - PSNES_INFO_SHOWN;
    if (m->kind != PSNES_INFO_WONDERS) m->top = 0;
    if (m->top > last) m->top = last;
    if (m->top < 0) m->top = 0;
    if (m->kind != PSNES_INFO_DEMO && m->kind != PSNES_INFO_HISTORY) m->page = 0;
    if (m->page < 0) m->page = 0;
    if (m->page > 1) m->page = 1;
    if (m->kind == PSNES_INFO_DEMO && m->ndemo <= PSNES_INFO_DEMO_FIRST) m->page = 0;
    if (m->kind != PSNES_INFO_WORLD) m->wx = m->wy = 0;
    m->wx = (m->wx % PSNES_WORLD_W + PSNES_WORLD_W) % PSNES_WORLD_W;
    if (m->wy > PSNES_WORLD_H - PSNES_INFO_WROWS) m->wy = PSNES_WORLD_H - PSNES_INFO_WROWS;
    if (m->wy < 0) m->wy = 0;
}

void psnes_info_fame_rows(const PsnesInfoFame *f, int rank, char *first, char *second, size_t cap)
{
    char head[16], year[16], names[2 * PSNES_INFO_FAME_NAME + 4];
    int room, n, pad;
    if (cap == 0u) return;
    first[0] = second[0] = '\0';
    (void)snprintf(head, sizeof head, "%d. ", rank);
    if (f->score <= 0) {                /* the core's " Empty" (no rank) */
        (void)snprintf(first, cap, "%*sEmpty", (int)strlen(head), "");
        return;
    }
    (void)snprintf(year, sizeof year, "%d %s", f->year < 0 ? -f->year : f->year, f->year < 0 ? "BC" : "AD");
    (void)snprintf(names, sizeof names, "%s%s%s", f->leader, f->leader[0] != '\0' && f->civ[0] != '\0' ? ", " : "",
                   f->civ);
    room = PSNES_INFO_FAME_COLS - (int)strlen(head) - (int)strlen(year) - 1;
    n = (int)strlen(names);
    if (n > room) n = room > 0 ? room : 0;
    while (n > 0 && (names[n - 1] == ' ' || names[n - 1] == ',')) n--;
    pad = PSNES_INFO_FAME_COLS - (int)strlen(head) - n - (int)strlen(year);
    (void)snprintf(first, cap, "%s%.*s%*s%s", head, n, names, pad > 1 ? pad : 1, "", year);
    /* the core's rating: the 16-bit product of the score and the difficulty + 1, over 50 (1080:04B2..04C9) */
    (void)snprintf(second, cap, "Score: %d  Rating: %d%%", f->score,
                   (int16_t)(uint16_t)((unsigned)f->score * (unsigned)(f->difficulty + 1)) / 50);
}

/* ---- the map -------------------------------------------------------------------------------------------------- */
static void set(uint16_t map[28][32], int r, int c, uint16_t e)
{
    if (r >= 0 && r < 28 && c >= 0 && c < 32) map[r][c] = e;
}

static void box(uint16_t map[28][32], int r0, int c0, int r1, int c1)
{
    int r, c;
    for (c = c0 + 1; c < c1; c++) {
        set(map, r0, c, E(T_EDGE, P_BOX));
        set(map, r1, c, (uint16_t)(E(T_EDGE, P_BOX) | VF));
    }
    for (r = r0 + 1; r < r1; r++) {
        set(map, r, c0, E(T_SIDE, P_BOX));
        set(map, r, c1, (uint16_t)(E(T_SIDE, P_BOX) | HF));
        for (c = c0 + 1; c < c1; c++) set(map, r, c, E(T_FILL, P_BOX));
    }
    set(map, r0, c0, E(T_CORNER, P_BOX));
    set(map, r0, c1, (uint16_t)(E(T_CORNER, P_BOX) | HF));
    set(map, r1, c0, (uint16_t)(E(T_CORNER, P_BOX) | VF));
    set(map, r1, c1, (uint16_t)(E(T_CORNER, P_BOX) | HF | VF));
}

/* n's bold digits from column c (rows r, r + 1): the column after them */
static int bold(uint16_t map[28][32], int n, int r, int c)
{
    char s[16];
    int i, len = snprintf(s, sizeof s, "%d", n < 0 ? -n : n);
    for (i = 0; i < len; i++, c++) {
        set(map, r, c, E(T_BIG + (unsigned)(s[i] - '0'), P_BOX));
        set(map, r + 1, c, E(T_BIG + 0x10u + (unsigned)(s[i] - '0'), P_BOX));
    }
    return c;
}

/* the score sheet's two-row glyph t (over t + 1) */
static void tall(uint16_t map[28][32], unsigned t, int r, int c)
{
    set(map, r, c, E(T_SCORE + t, P_BOX));
    set(map, r + 1, c, E(T_SCORE + t + 1u, P_BOX));
}

/* "(n)" with '(' at column c (a negative n leaves a column for the page's minus): the column after ')' */
static int points(uint16_t map[28][32], int n, int r, int c)
{
    tall(map, S_OPEN, r, c);
    c = bold(map, n, r, c + 1 + (n < 0));
    tall(map, S_CLOSE, r, c);
    return c + 1;
}

/* n's decimal digits */
static int digits(int n)
{
    char s[16];
    return snprintf(s, sizeof s, "%d", n < 0 ? -n : n);
}

/* the score's row of the item k (0..), the total's row after the n items */
static int score_row(int k)
{
    return 12 + 2 * k;
}

/* the Score's items that score, in the core's order: their labels and points (count) */
static int score_items(const PsnesInfoModel *m, int label[5], int value[5])
{
    int n = 0;
    if (m->wonders != 0) label[n] = L_WONDERS, value[n++] = m->wonders;
    if (m->spaceship_shown) label[n] = L_SPACESHIP, value[n++] = m->spaceship;
    if (m->pollution != 0) label[n] = L_POLLUTION, value[n++] = m->pollution;
    if (m->peace != 0) label[n] = L_PEACE, value[n++] = m->peace;
    if (m->future != 0) label[n] = L_FUTURE, value[n++] = m->future;
    return n;
}

static void score_map(uint16_t map[28][32], const PsnesInfoModel *m)
{
    static const char k_title[] = "CIVILIZATION SCORE";
    static const char k_caps[] = "CIVLZATONSRE";
    int label[5], value[5], i, k, c, n, r, first;
    box(map, 1, 1, 26, 30);
    for (i = 0; k_title[i] != '\0'; i++) {
        const char *at = strchr(k_caps, k_title[i]);
        if (k_title[i] != ' ' && at != NULL) set(map, 3, 7 + i, E(T_SCORE + (unsigned)(at - k_caps), P_BOX));
    }
    c = points(map, m->citizens, 6, 10);
    first = c = c > 14 ? c + 1 : 14;    /* the edition's column 14, or after long points */
    for (k = 0, r = 6; k < 4; k++) {    /* each kind's pair and count: happy, content, unhappy, specialists */
        static const unsigned k_pair[4][2] = {{0u, 1u}, {2u, 3u}, {4u, 5u}, {6u, 8u}};
        if (m->people[k] <= 0) continue;
        if (c + 2 + digits(m->people[k]) > 30 && r == 6) r = 8, c = first;     /* the rest on the next pair */
        if (c + 2 + digits(m->people[k]) > 30) continue;
        for (i = 0; i < 2; i++) {
            set(map, r, c + i, E(T_PEOPLE + k_pair[k][i], P_PEOPLE));
            set(map, r + 1, c + i, E(T_PEOPLE + 0x10u + k_pair[k][i], P_PEOPLE));
        }
        c = bold(map, m->people[k], r, c + 2) + 1;
    }
    n = score_items(m, label, value);
    for (k = 0; k < n; k++) (void)points(map, value[k], score_row(k), 13);
    (void)points(map, m->total, score_row(n) + 2, 13);
}

/* a large-digit value from column c (rows r, r + 1) and its unit on the lower row: the column after it */
static int large(uint16_t map[28][32], const PsnesInfoValue *v, int r, int c, int c_end)
{
    static const struct {
        unsigned first, n;
    } k_words[] = {{0u, 0u}, {U_PERCENT, 1u}, {9u, 3u}, {12u, 3u}, {16u, 4u}, {20u, 5u}, {25u, 3u}, {28u, 4u},
                   {32u, 5u}};
    int i;
    unsigned t;
    for (i = 0; i < v->n && c < c_end; i++, c++) {
        if (v->c[i] >= '0' && v->c[i] <= '9') {
            set(map, r, c, E(T_DIGIT + (unsigned)(v->c[i] - '0'), P_PEOPLE));
            set(map, r + 1, c, E(T_DIGIT + 0x10u + (unsigned)(v->c[i] - '0'), P_PEOPLE));
        } else if (v->c[i] == '.') {
            set(map, r + 1, c, E(T_UNIT + U_DOT, P_TEXT));
        }                               /* '-': the page's bar */
    }
    if (v->unit <= PSNES_INFO_UNIT_NONE || v->unit > PSNES_INFO_UNIT_PER_CAPITA) return c;
    if ((v->unit == PSNES_INFO_UNIT_PER_CAPITA) && c < c_end) set(map, r + 1, c++, E(T_UNIT + U_COIN, P_TEXT));
    for (t = 0; t < k_words[v->unit].n && c < c_end; t++, c++)
        set(map, r + 1, c, E(T_UNIT + k_words[v->unit].first + t, P_TEXT));
    if (v->unit == PSNES_INFO_UNIT_MILLION && c < c_end) set(map, r + 1, c++, E(T_UNIT + U_COIN, P_TEXT));
    return c;
}

static void button(uint16_t map[28][32], unsigned k, int c, int r, int pal)
{
    set(map, r, c, E(T_BUTTON + k, pal));
    set(map, r, c + 1, E(T_BUTTON + k + 1u, pal));
    set(map, r + 1, c, E(T_BUTTON + 0x10u + k, pal));
    set(map, r + 1, c + 1, E(T_BUTTON + 0x11u + k, pal));
}

/* the Demographics' rows shown: the first, the count */
static int demo_rows(const PsnesInfoModel *m, int *first)
{
    int n = m->ndemo;
    *first = m->page == 1 ? PSNES_INFO_DEMO_FIRST : 0;
    n -= *first;
    if (n > (m->page == 1 ? PSNES_INFO_DEMO_ROWS - PSNES_INFO_DEMO_FIRST : PSNES_INFO_DEMO_FIRST))
        n = m->page == 1 ? PSNES_INFO_DEMO_ROWS - PSNES_INFO_DEMO_FIRST : PSNES_INFO_DEMO_FIRST;
    return n < 0 ? 0 : n;
}

static void demo_map(uint16_t map[28][32], const PsnesInfoModel *m)
{
    int first, n = demo_rows(m, &first), i, two = m->ndemo > PSNES_INFO_DEMO_FIRST;
    button(map, 2u, 13, 4, m->page == 0 || !two ? P_OFF : P_BUTTON);   /* left, down (out), right */
    button(map, 6u, 15, 4, P_FOCUS);
    button(map, 4u, 17, 4, m->page == 1 || !two ? P_OFF : P_BUTTON);
    for (i = 0; i < n; i++) {
        int r = 6 + 3 * i, rank = m->rank[first + i];
        (void)large(map, &m->value[first + i], r, 16, 28);
        if (rank >= 1 && rank <= 9) {
            set(map, r, 28, E(T_DIGIT + (unsigned)rank, P_PEOPLE));
            set(map, r + 1, 28, E(T_DIGIT + 0x10u + (unsigned)rank, P_PEOPLE));
            set(map, r + 1, 29, E(T_UNIT + U_ST + (unsigned)(rank <= 3 ? rank - 1 : 3), P_TEXT));
        }
    }
}

static void wonders_map(uint16_t map[28][32], const PsnesInfoModel *m)
{
    if (m->nwonders == 0) return;
    button(map, 0u, 26, 5, m->top > 0 ? P_BUTTON : P_OFF);             /* up, down */
    button(map, 6u, 28, 5, m->top + PSNES_INFO_SHOWN < m->nwonders ? P_FOCUS : P_OFF);
}

void psnes_info_map(uint16_t map[28][32], const PsnesInfoModel *m)
{
    memset(map, 0, 28u * 32u * sizeof map[0][0]);
    if (m == NULL) return;
    switch (m->kind) {
    case PSNES_INFO_TOP5:
    case PSNES_INFO_FAME: box(map, 5, 1, 26, 30); break;
    case PSNES_INFO_SCORE: score_map(map, m); break;
    case PSNES_INFO_DEMO: demo_map(map, m); break;
    case PSNES_INFO_WONDERS: wonders_map(map, m); break;
    default: break;
    }
}

/* ---- the drawing ---------------------------------------------------------------------------------------------- */
/* the page's pixel (x, y): the frame's row y is the page's row y + 1 (psnes_report_page.c) */
static void put(uint32_t *px, int x, int y, uint32_t c)
{
    if (x >= 0 && x < W && y >= 1 && y <= H) px[(size_t)(y - 1) * W + (size_t)x] = c;
}

/* an 8 x 8 tile of 2 or 4 bits a pixel at d, colour 0 left */
static void tile(uint32_t *px, const uint8_t *d, int bpp, const uint32_t pal[16], int x, int y, int hf, int vf)
{
    int r, c;
    for (r = 0; r < 8; r++) {
        int s = vf ? 7 - r : r;
        for (c = 0; c < 8; c++) {
            int b = hf ? c : 7 - c;
            unsigned v = ((d[2 * s] >> b) & 1u) | ((d[2 * s + 1] >> b) & 1u) << 1;
            if (bpp == 4) v |= ((d[16 + 2 * s] >> b) & 1u) << 2 | ((d[17 + 2 * s] >> b) & 1u) << 3;
            if (v != 0u) put(px, x + c, y + r, pal[v]);
        }
    }
}

static const uint32_t *palette(const PsnesInfoArt *a, const PsnesReportArt *ra, unsigned p)
{
    if (p == P_TEXT) return a->pal[0];
    if (p >= P_BUTTON) return a->pal[p - P_BUTTON + 1u];
    return ra->bg[p];
}

static void layer(uint32_t *px, const PsnesInfoArt *a, const PsnesReportArt *ra, uint16_t map[28][32])
{
    int r, c;
    for (r = 0; r < 28; r++)
        for (c = 0; c < 32; c++) {
            unsigned e = map[r][c], t = e & 0x3FFu, bpp = 4u;
            const uint8_t *d;
            if (e == 0u) continue;
            if (t < 0x100u) d = ra->sheet + 32u * t;
            else if (t < T_UNIT) d = a->rom + SCORE_SHEET + 16u * (t - T_SCORE), bpp = 2u;
            else if (t < T_DIGIT) d = a->rom + UNITS + 16u * (t - T_UNIT), bpp = 2u;
            else if (t < T_DIGIT + 0x10u) d = a->rom + DIGIT_TOP + 32u * (t - T_DIGIT);
            else if (t < T_BUTTON) d = a->rom + DIGIT_LOW + 32u * (t - T_DIGIT - 0x10u);
            else d = a->rom + BUTTONS + 32u * (t - T_BUTTON);
            tile(px, d, (int)bpp, palette(a, ra, (e >> 10) & 7u), 8 * c, 8 * r, (e & HF) != 0u, (e & VF) != 0u);
        }
}

/* codes (the font's own, else ASCII) in the in-game font at (x, y), left of x_end, in pal's ink 1 and shadow 2 */
static void text(uint32_t *px, const uint8_t *rom, const uint8_t *s, size_t n, int codes, int x, int y, int x_end,
                 const uint32_t pal[16])
{
    size_t i;
    for (i = 0; i < n && x + 8 <= x_end; i++, x += 8) {
        unsigned code = codes ? s[i] : psnes_font_code(s[i]), r, c;
        for (r = 0; code != 0u && r < 16u; r++)
            for (c = 0; c < 8u; c++) {
                unsigned v = psnes_glyph_px(rom, code, c, r);
                if (v != 0u) put(px, x + (int)c, y + (int)r, v == 1u ? pal[1] : pal[2]);
            }
    }
}

static void say(uint32_t *px, const uint8_t *rom, const char *s, int x, int y, int x_end, const uint32_t pal[16])
{
    text(px, rom, (const uint8_t *)s, strlen(s), 0, x, y, x_end, pal);
}

/* the edition's text `entry`, its item (FEh between them): the codes into out, their count */
static size_t item(const uint8_t *rom, int entry, int index, uint8_t *out, size_t cap)
{
    uint32_t at = TEXTS + (uint32_t)(rom[TEXTS + 2u * (unsigned)entry] | rom[TEXTS + 2u * (unsigned)entry + 1u] << 8);
    size_t n = 0;
    int k = 0;
    while (k < index && n < 1024u) {
        uint8_t b = rom[at++];
        n++;
        if (b == 0xFFu) return 0u;
        if (b == 0xFEu) k++;
    }
    for (n = 0; n < cap && rom[at + n] != 0xFEu && rom[at + n] != 0xFFu; n++) out[n] = rom[at + n];
    return n;
}

static void label(uint32_t *px, const PsnesInfoArt *a, int entry, int index, int x, int y, const uint32_t pal[16])
{
    uint8_t s[48];
    size_t n = item(a->rom, entry, index, s, sizeof s);
    text(px, a->rom, s, n, 1, x, y, W - 8, pal);
}

/* the citizen tile of the n-th citizen (psnes_report_page.c's order: happy, content, unhappy, specialists) */
static unsigned citizen(const PsnesInfoCity *c, int n)
{
    int content = c->size - c->specialists - c->happy - c->unhappy;
    unsigned sex = (unsigned)(n & 1);
    if (n < c->happy) return sex;
    n -= c->happy;
    if (n < content) return 2u + sex;
    n -= content;
    if (n < c->unhappy) return 4u + sex;
    n -= c->unhappy;
    if (n >= 8) return 6u;
    {
        unsigned t = (c->specialist_types >> (2 * n)) & 3u;
        return 5u + (t != 0u ? t : 1u);
    }
}

static void top5_draw(uint32_t *px, const PsnesInfoModel *m, const PsnesInfoArt *a, const PsnesReportArt *ra,
                      const PsnesCityArt *ca)
{
    int i, k;
    label(px, a, TEXT_TOP5, 0, 16, 16, a->pal[0]);
    for (i = 0; i < m->ncities && i < PSNES_INFO_CITIES; i++) {
        const PsnesInfoCity *c = &m->city[i];
        int room = 208 - 24 * (c->nwonders < 3 ? c->nwonders : 3);  /* a big city leaves room for 3 wonders */
        int y = 64 + 32 * i, pitch = c->size * 8 <= room ? 8 : room / (c->size > 0 ? c->size : 1), col;
        say(px, a->rom, c->line, 32, 48 + 32 * i, 240, ra->bg[P_BOX]);
        for (k = 0; k < c->size && k < 128; k++) {
            unsigned t = citizen(c, k);
            tile(px, ra->sheet + 32u * (T_PEOPLE + t), 4, ra->bg[P_PEOPLE], 16 + pitch * k, y, 0, 0);
            tile(px, ra->sheet + 32u * (T_PEOPLE + 0x10u + t), 4, ra->bg[P_PEOPLE], 16 + pitch * k, y + 8, 0, 0);
        }
        col = (16 + pitch * (c->size > 0 ? c->size : 0) + 7) / 8 + 1;
        for (k = 0; k < c->nwonders && col <= 26; k++, col += 3)
            if (ca != NULL && c->wonder[k] >= 1 && c->wonder[k] <= 21)
                psnes_city_icon(px, ca, 24 + c->wonder[k], 8 * col, y);
    }
}

static void score_draw(uint32_t *px, const PsnesInfoModel *m, const PsnesInfoArt *a, const PsnesReportArt *ra)
{
    int label_of[5], value[5], k, n = score_items(m, label_of, value);
    label(px, a, TEXT_SCORE, L_CITIZENS, 16, 48, ra->bg[P_BOX]);
    label(px, a, TEXT_SCORE, L_ACHIEVEMENTS, 16, 80, ra->bg[P_BOX]);
    for (k = 0; k <= n; k++) {
        int r = k < n ? score_row(k) : score_row(n) + 2, v = k < n ? value[k] : m->total;
        label(px, a, TEXT_SCORE, k < n ? label_of[k] : m->bonus ? L_BONUS : L_TOTAL, 16, 8 * r, ra->bg[P_BOX]);
        if (v < 0) tile(px, a->rom + SCORE_SHEET + 16u * S_MINUS, 2, ra->bg[P_BOX], 8 * 14, 8 * r + 4, 0, 0);
        if (k < n && label_of[k] == L_SPACESHIP && m->possible)        /* the core's word: not yet arrived */
            say(px, a->rom, "possible", 8 * (16 + digits(v) + (v < 0)), 8 * r, W - 8, ra->bg[P_BOX]);
    }
    if (m->citizens < 0) tile(px, a->rom + SCORE_SHEET + 16u * S_MINUS, 2, ra->bg[P_BOX], 8 * 11, 52, 0, 0);
}

static void demo_draw(uint32_t *px, const PsnesInfoModel *m, const PsnesInfoArt *a)
{
    int first, n = demo_rows(m, &first), i, len = (int)strlen(m->title), col = (30 - len) / 2;
    say(px, a->rom, m->title, 8 * (col < 1 ? 1 : col), 16, W - 8, a->pal[0]);
    for (i = 0; i < n; i++) label(px, a, TEXT_DEMO, first + i, 16, 8 * (6 + 3 * i), a->pal[0]);
}

static void wonders_draw(uint32_t *px, const PsnesInfoModel *m, const PsnesInfoArt *a, const PsnesCityArt *ca)
{
    char first[PSNES_INFO_TEXT], second[PSNES_INFO_TEXT];
    int j;
    label(px, a, TEXT_WONDERS, 0, 32, 16, a->pal[0]);
    if (m->nwonders == 0) {
        say(px, a->rom, m->heading, 32, 56, W - 8, a->pal[0]);
        return;
    }
    for (j = 0; j < PSNES_INFO_SHOWN && m->top + j < m->nwonders; j++) {
        int k = m->top + j, y = 56 + 40 * j;
        if (ca != NULL && m->wonder[k] >= 1 && m->wonder[k] <= 21) psnes_city_icon(px, ca, 24 + m->wonder[k], 16, y);
        psnes_info_split(m->wonder_line[k], 25, first, second, sizeof first);
        say(px, a->rom, first, 48, y, W - 8, a->pal[0]);
        say(px, a->rom, second, 48, y + 16, W - 8, a->pal[0]);
    }
}

/* s wrapped in rows of 30 characters from (16, y): the row after it */
static int wrapped(uint32_t *px, const PsnesInfoArt *a, const char *s, int y)
{
    char first[PSNES_INFO_TEXT], second[PSNES_INFO_TEXT];
    psnes_info_split(s, 30, first, second, sizeof first);
    say(px, a->rom, first, 16, y, W, a->pal[0]);
    if (second[0] == '\0') return y + 16;
    say(px, a->rom, second, 16, y + 16, W, a->pal[0]);
    return y + 32;
}

static void history_draw(uint32_t *px, const PsnesInfoModel *m, const PsnesInfoArt *a)
{
    char s[PSNES_INFO_TEXT];
    int i;
    if (m->page == 0) {
        (void)wrapped(px, a, m->title, 16);
        return;
    }
    (void)wrapped(px, a, m->heading, 16);
    for (i = 0; i < m->nlines && i < 7; i++) {
        psnes_info_short(m->line[i], s, sizeof s);
        say(px, a->rom, s, 24, 56 + 24 * i, W - 8, a->pal[0]);
    }
}

static void fame_draw(uint32_t *px, const PsnesInfoModel *m, const PsnesInfoArt *a, const PsnesReportArt *ra)
{
    static const char k_title[] = "Hall of Fame";
    char first[PSNES_INFO_TEXT], second[PSNES_INFO_TEXT];
    uint32_t red[16];
    int i;
    say(px, a->rom, k_title, (W - 8 * ((int)sizeof k_title - 1)) / 2, 16, W - 8, a->pal[0]);
    memcpy(red, ra->bg[P_BOX], sizeof red);
    red[1] = PSNES_MENU_RED;            /* the new entry: the message box's chosen red */
    for (i = 0; i < m->nfame && i < PSNES_INFO_FAME_SHOWN; i++) {
        const uint32_t *pal = i == m->fame_new ? red : ra->bg[P_BOX];
        psnes_info_fame_rows(&m->fame[i], i + 1, first, second, sizeof first);
        say(px, a->rom, first, 16, 48 + 32 * i, 240, pal);
        say(px, a->rom, second, 40, 64 + 32 * i, 240, pal);
    }
}

/* the World Map's pixel (x, y) where it lies in the window */
static void wput(uint32_t *px, int x, int y, uint32_t c)
{
    if (x >= WIN_X && x < WIN_X + 4 * PSNES_INFO_WCOLS && y >= WIN_Y && y < WIN_Y + 4 * PSNES_INFO_WROWS)
        put(px, x, y, c);
}

/* the edition's view frame (record 17) on FrameRect's rectangle (l, t, r, b) in the window: white lines, each
 * corner's three neighbours gray and the corner dark (one too small for that: white) */
static void wframe(uint32_t *px, int l, int t, int r, int b)
{
    int R = r - 1, B = b - 1, x, y, k, round = R - l >= 4 && B - t >= 4, in = round ? 2 : 0;
    if (R < l || B < t) return;
    for (x = l + in; x <= R - in; x++) {
        wput(px, x, t, PSNES_WORLD_INK);
        wput(px, x, B, PSNES_WORLD_INK);
    }
    for (y = t + in; y <= B - in; y++) {
        wput(px, l, y, PSNES_WORLD_INK);
        wput(px, R, y, PSNES_WORLD_INK);
    }
    for (k = 0; round && k < 4; k++) {
        int cx = k & 1 ? R : l, cy = k & 2 ? B : t, dx = k & 1 ? -1 : 1, dy = k & 2 ? -1 : 1;
        wput(px, cx + dx, cy, PSNES_WORLD_EDGE);
        wput(px, cx, cy + dy, PSNES_WORLD_EDGE);
        wput(px, cx + dx, cy + dy, PSNES_WORLD_EDGE);
        wput(px, cx, cy, PSNES_WORLD_CORNER);
    }
}

/* the World Map screen: the backdrop, the world's squares in the window from column wx (the world wraps) and row wy,
 * the main map's view framed, then the edition's BG2 over them */
static void world_draw(uint32_t *px, const PsnesInfoModel *m, const PsnesInfoArt *a)
{
    const PsnesWorldArt *w = a->world;
    int i, j, u, v, r, c;
    for (i = 0; i < W * H; i++) px[i] = w->rgb[0];
    for (j = 0; j < PSNES_INFO_WROWS && m->wy + j < PSNES_WORLD_H; j++)
        for (i = 0; i < PSNES_INFO_WCOLS; i++) {
            unsigned e = m->sq[m->wy + j][(m->wx + i) % PSNES_WORLD_W];
            if (e >= PSNES_WORLD_ENTRIES) e = PSNES_WORLD_UNSEEN;
            for (v = 0; v < 4; v++)
                for (u = 0; u < 4; u++)
                    put(px, WIN_X + 4 * i + u, WIN_Y + 4 * j + v, w->rgb[w->px[e][4 * v + u] & 0x7Fu]);
        }
    if (m->view[2] > 0 && m->view[3] > 0) {   /* at its place and a world's width to the left (the wrap) */
        int dx = ((m->view[0] - m->wx) % PSNES_WORLD_W + PSNES_WORLD_W) % PSNES_WORLD_W, k;
        for (k = 0; k < 2; k++) {
            int l = WIN_X + 4 * (dx - k * PSNES_WORLD_W), t = WIN_Y + 4 * (m->view[1] - m->wy);
            wframe(px, l, t, l + 4 * m->view[2], t + 4 * m->view[3]);
        }
    }
    for (r = 0; r < 30; r++)            /* its vertical offset 8: row 1 at the top */
        for (c = 0; c < 32; c++) {
            uint32_t o = WMAP + 2u * (uint32_t)(32 * r + c);
            unsigned e = (unsigned)(a->rom[o] | a->rom[o + 1u] << 8), t = e & 0x3FFu;
            if (t != 0u && t < 64u)
                tile(px, a->rom + WTILES + 32u * t, 4, &w->rgb[16u * ((e >> 10) & 7u)], 8 * c, 8 * r - 8,
                     (e & HF) != 0u, (e & VF) != 0u);
        }
}

int psnes_info_drawable(const PsnesInfoModel *m, const PsnesInfoArt *a)
{
    if (m == NULL || a == NULL || !a->ok) return 0;
    return m->kind != PSNES_INFO_WORLD || (a->world_ok && a->world != NULL && a->world->ok);
}

void psnes_info_draw(uint32_t *px, const PsnesInfoModel *m, const PsnesInfoArt *a, const PsnesReportArt *ra,
                     const PsnesCityArt *ca)
{
    uint16_t map[28][32];
    if (m != NULL && m->kind == PSNES_INFO_WORLD) {
        if (psnes_info_drawable(m, a)) world_draw(px, m, a);
        return;
    }
    psnes_report_backdrop(px, ra);
    if (!a->ok || !ra->ok || m == NULL || m->kind == PSNES_INFO_NONE) return;
    if (ca != NULL && !ca->ok) ca = NULL;
    psnes_info_map(map, m);
    layer(px, a, ra, map);
    switch (m->kind) {
    case PSNES_INFO_TOP5: top5_draw(px, m, a, ra, ca); break;
    case PSNES_INFO_SCORE: score_draw(px, m, a, ra); break;
    case PSNES_INFO_DEMO: demo_draw(px, m, a); break;
    case PSNES_INFO_WONDERS: wonders_draw(px, m, a, ca); break;
    case PSNES_INFO_HISTORY: history_draw(px, m, a); break;
    case PSNES_INFO_FAME: fame_draw(px, m, a, ra); break;
    default: break;
    }
}

/* ---- the controls --------------------------------------------------------------------------------------------- */
int psnes_info_hit(const PsnesInfoModel *m, int x, int y)
{
    int c, r;
    if (m == NULL || m->kind == PSNES_INFO_NONE || x < 0 || x >= W || y < 0 || y >= H) return PSNES_INFO_HIT_OUT;
    c = x / 8;
    r = (y + 1) / 8;
    if (m->kind == PSNES_INFO_DEMO && r >= 4 && r <= 5) {
        if (c == 13 || c == 14) return PSNES_INFO_HIT_PREV;
        if (c == 17 || c == 18) return PSNES_INFO_HIT_NEXT;
    }
    if (m->kind == PSNES_INFO_WONDERS && r >= 5 && r <= 6) {
        if (c == 26 || c == 27) return PSNES_INFO_HIT_UP;
        if (c == 28 || c == 29) return PSNES_INFO_HIT_DOWN;
    }
    if (m->kind == PSNES_INFO_WORLD && x >= 106 && x < 150 && y >= 186 && y < 212) {    /* the pad's buttons */
        if (x >= 122 && x < 134) return y < 199 ? PSNES_INFO_HIT_UP : PSNES_INFO_HIT_DOWN;
        if (y >= 192 && y < 207) return x < 122 ? PSNES_INFO_HIT_PREV : PSNES_INFO_HIT_NEXT;
    }
    return PSNES_INFO_HIT_PAGE;
}
