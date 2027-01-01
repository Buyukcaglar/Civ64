/*
 * psnes_ending.h - the SNES graphics' endings: the colony on Alpha Centauri, the conqueror's throne room and the
 * Goddess, the civilization destroyed and the end of the rule (OPT-GFX-SNES-06, first part;
 * docs/snes-graphics-record.md 37).
 *
 * The cartridge's own scenes, each a routine that returns (RTL) when it is over: C3:746C the colony (the tribe at
 * 7E:75DB, the year 7E:75D7, the launch year 7E:F735, the colonists / 10000 at 7E:F743), C3:7FAB the throne room
 * (the tribes conquered 7E:7608.., 0 ends, their years 7E:7610..) followed by the Goddess's epilogue C1:0D6D (with
 * 7E:06E5 = 1, as the game sets it), C3:6E66 the archaeologists (the best advance 7E:7620) and C3:7B7E the end of
 * the rule; the leader's name at 7E:7622, the player's number 7E:15CF.  The profile runs them on a copy of its
 * machine (psnes_machine.h) taken at the edition's Birth's start, these fields written from the core.
 *
 * The core's: ShowSpaceshipArrival (11D8:0000) with the human's civilization (the AI's arrival stays the core's
 * newspaper, as the edition's own message), ShowConquerorEnding (1180:152F; its list read from the replay log at its
 * start), ShowCivilizationDestroyed (11D8:087F) and RunEndGameSequence (1088:0B6D) when the years have run out (no
 * conquest, no arrival; a retirement stays the core's).  The colony and the throne room keep their last frame while
 * the core still plays and waits; then its wait (WaitForKeyOrClick 11D8:081C, 1180:17B0) is answered.  The
 * archaeologists and the end of the rule last until the cartridge's scene ends.  ShowHallOfFame (1080:0119, from the
 * title and after a game) is the edition's palace of honor C3:69E6 (its new row's slot in $0100), its table (7E:7563
 * the difficulties, 7E:7569 the names, 11 bytes each, 7E:75AB the tribes, 7E:75B1 the years, 7E:75BD the
 * populations, 7E:75C9 the scores) written from the core's six entries after the cartridge's battery RAM load
 * (C3:6A1C), held for the core's wait (1080:055D) as the colony.  ShowCivilizationRatingRanking (1080:06FF, after the
 * end's score page) with a score is the edition's ranking (C3:656F from C3:65AF: "You result is ...%", the twenty
 * rulers, "over <ruler>!"), its rate at 7E:010D, the core's rank written at C3:65ED, held for the core's wait
 * (1080:0963) and over at C3:6609 (record 41).  Nothing of the core is written;
 * no draw of the game's.  Portable C; the observer parts under CIV_OBSERVER only.
 */
#ifndef CIV_PSNES_ENDING_H
#define CIV_PSNES_ENDING_H
#include <stdint.h>

#include "host.h"
#include "observe.h"
#include "psnes_machine.h"

enum { PSNES_ENDING_NONE = 0, PSNES_ENDING_ARRIVAL, PSNES_ENDING_CONQUEST, PSNES_ENDING_DESTROYED, PSNES_ENDING_RULE,
       PSNES_ENDING_FAME, PSNES_ENDING_RANK };

#define PSNES_ENDING_CALL 0x1E00u       /* the work RAM's place of the call (7E:1E00) */
#define PSNES_ENDING_CONQUESTS 7        /* the throne room's cards */
#define PSNES_ENDING_NAME 15            /* the leader's name: its characters at most */
#define PSNES_ENDING_FAMES 6            /* the palace's entries (the core's g_hallOfFame, the edition's table) */
#define PSNES_ENDING_FAME_NAME 10       /* a palace entry's name: its characters at most */
#define PSNES_ENDING_FILL 0xC36A1Cu     /* C3:69E6 after its battery RAM load (C3:1E50): the table filled there */
#define PSNES_ENDING_RANK_FILL 0xC365EDu    /* C3:656F's ranking after its own rank count: the core's rank there */
#define PSNES_ENDING_RANK_DONE 0xC36609u    /* C3:656F after the ranking's fade-out */
#define PSNES_ENDING_RANKS 20           /* the ranking's rulers (C4 text 0020: Abraham Lincoln .. Dan Quayle) */

/* a palace entry (the core's g_hallOfFame: 4Eh bytes; tribe 0: unused) */
typedef struct PsnesEndingFame {
    int tribe;                          /* the edition's, 1..14 (from the core's plural name), 0: no entry */
    char leader[32];
    int difficulty, year, population, score;  /* population: the core's, in ten thousands */
} PsnesEndingFame;

typedef struct PsnesEndingIn {
    int kind;                           /* PSNES_ENDING_* */
    int tribe;                          /* the edition's tribe, 1..14 (psnes_leader_of_tribe) */
    char leader[32];
    int year;                           /* the game's year (negative: BC) */
    int launch_year;                    /* the colony: the spaceship's launch */
    int colonists;                      /* the colony: its colonists / 10000 */
    int advance;                        /* the archaeologists: the best advance, the core's 0..71, -1: none */
    int conquests;                      /* the throne room: the tribes conquered (edition's) and their years */
    int conquered[PSNES_ENDING_CONQUESTS];
    int conquered_year[PSNES_ENDING_CONQUESTS];
    int fame_rank;                      /* the palace: the new entry's slot 0..5 (highlighted), -1: none */
    int rate;                           /* the ranking: the core's rating, score x (difficulty + 1) / 50 (percent) */
    int rank;                           /* the ranking: the core's rank 0..19 (the ruler below the rating) */
    PsnesEndingFame fame[PSNES_ENDING_FAMES];
} PsnesEndingIn;

/* the edition's tribe 1..14 of a core plural name (Romans .. Indians, Russians .. Mongols; case ignored), 0: none */
int psnes_ending_tribe_of(const char *plural);
/* the palace's table written into m's work RAM (at PSNES_ENDING_FILL, after the cartridge's own load): the six
 * entries' difficulties, names, tribes, years, populations and scores; an entry of tribe 0 empty (year 0: "---").
 * The ranking (at PSNES_ENDING_RANK_FILL): the core's rank + 1 into 7E:0103, the edition's count of its ranks below
 * the rate. */
void psnes_ending_fill(PsnesMachine *m, const PsnesEndingIn *in);

/* the core's year of turn t (TurnToYear) */
int psnes_ending_year(int turn);
/* the tribes the human conquered, from the replay log (log, len bytes): each destruction (record 0Dh) of a
 * civilization by `human`, its edition's tribe and year, at most PSNES_ENDING_CONQUESTS; the tribes as the log
 * plays them (a civilization's set of tribes, alt bit n, flips at each destruction).  The count. */
int psnes_ending_conquests(const uint8_t *log, int len, int human, unsigned alt, int tribe[], int year[]);
/* m, a copy of the machine at the edition's Birth's start: the fields written into its work RAM, the CPU in native
 * mode at the scene's call placed at 7E:1E00, which ends in a branch to itself.  0 when the kind is none or the
 * tribe is not 1..14. */
int psnes_ending_setup(PsnesMachine *m, const PsnesEndingIn *in);
/* the 24-bit address of the call's last instruction (the branch to itself): the scene is over there */
uint32_t psnes_ending_done(int kind);
/* the edition's Birth's names (record 43): the tribe (1..14) at 7E:75DB and the leader (in the font's codes, at most
 * PSNES_ENDING_NAME, FFh-ended) at 7E:7622 of a copy at the Birth's start; 0 when the tribe is not 1..14 */
int psnes_ending_names(PsnesMachine *m, int tribe, const char *leader);
/* the same from the core: the human's tribe and leader name (the Zulus' as the edition's Japanese, record 42); 0
 * when the core's are not known (nothing written) */
int psnes_ending_birth(PsnesMachine *m);
/* the core's rating rank (ShowCivilizationRatingRanking): the rate (score x (difficulty + 1) / 50) and the rank
 * 0..19 (the last i - 1 of 1..20 with i x i / 3 below the rate); -1 when the score gives none (the core then shows
 * nothing or, for a score of 0, its own page) */
int psnes_ending_rank(int score, int difficulty, int *rate);
/* the 24-bit address where the kind's table is filled (psnes_ending_fill), 0: none */
uint32_t psnes_ending_fill_at(int kind);
/* 1 when the kind keeps its last frame for the core's wait (the colony, the throne room, the palace, the ranking) */
int psnes_ending_holds(int kind);

void psnes_ending_reset(void);
void psnes_ending_probe(const ObsProbe *p);
/* 1 while an ending runs in the core */
int psnes_ending_ready(void);
const PsnesEndingIn *psnes_ending_model(void);
uint32_t psnes_ending_generation(void);
/* the profile's: the cartridge's scene is over (its machine at psnes_ending_done) */
void psnes_ending_over(void);
/* the core's wait answered (an Escape) once the scene is over and the core waits, when shown is 1 */
int psnes_ending_release(int shown, HostEvent *out, int max);
#endif
