/*
 * pamiga_med.h - the Amiga game's music player, hunk 111 of `game` at the analysis base 0xBA000, reconstructed from
 * its listing (OPT-AUDIO-AMIGA-03, docs/amiga-audio-record.md 3): a MED player of MMD0 modules, sampled, synth and
 * hybrid sounds, on four Paula channels (pamiga_paula.h), driven by a CIA-B timer.
 *
 * A module stays as its file holds it: its pointers are offsets from its start, 0 for none, as RelocModule (BA0B0)
 * leaves a 0 unrelocated; pamiga_med_check verifies every structure the player reads lies inside it.  The player
 * reads the module only; the channels read its sample data and the four zero bytes after it (the player's empty
 * sample, BB1DC), so a module's buffer has PAMIGA_MED_PAD zero bytes after its `size` bytes.
 *
 * The fields keep the original's offsets in their comments (the track structures at BA578, 50h bytes each; the
 * player's words at BA7D0..BA7D6 and BABC0..BABC6).  Byte arithmetic wraps as the 68000's does.  Portable C.
 */
#ifndef CIV_PAMIGA_MED_H
#define CIV_PAMIGA_MED_H
#include <stddef.h>
#include <stdint.h>
#include "pamiga_paula.h"

#define PAMIGA_MED_PAD 8u                  /* zero bytes after a module: the empty sample (4) and alignment */
#define PAMIGA_MED_TIMER_PAL 470000u       /* BAC04: the tempo's dividend (474,326 on an NTSC machine) */

typedef struct PamigaMedTrack {
    uint8_t note;           /* 00 the last note (1-based) */
    uint8_t instr;          /* 01 its instrument (0-based) */
    uint8_t vol;            /* 02 the volume 0..64 */
    uint8_t cmd;            /* 04 the line's command 0..F */
    uint8_t arg;            /* 05 its argument */
    int8_t hold;            /* 07 the hold count, -1 none */
    uint8_t inithold;       /* 08 the instrument's hold */
    uint8_t decay;          /* 09 the instrument's decay */
    int8_t strans;          /* 0A the instrument's transpose */
    uint32_t sample;        /* 0C the instrument's MMD0sample record (offset of the song) */
    uint8_t vibpos;         /* 20 command 4's phase, cleared at a note */
    uint8_t vibcmd;         /* 21 command 4's last argument (speed, depth) */
    uint16_t period;        /* 12 the period */
    uint32_t loop;          /* 18 the loop's address, 0 none */
    uint16_t looplen;       /* 1C the loop's words */
    uint16_t porttarget;    /* 1E command 3's period */
    uint32_t synth;         /* 22 the synth or hybrid sound playing, 0 none */
    uint16_t arppos;        /* 26 the arpeggio's position in the waveform table, 0 none */
    uint16_t arpstart;      /* 28 its first entry */
    uint8_t volcnt;         /* 2A the volume table's tick count */
    uint8_t wfcnt;          /* 2B the waveform table's */
    uint16_t volpos;        /* 2C the volume table's position */
    uint16_t wfpos;         /* 2E the waveform table's */
    uint8_t volwait;        /* 30 */
    uint8_t wfwait;         /* 31 */
    uint16_t synvibspeed;   /* 32 the synth vibrato's speed */
    int16_t perchg;         /* 34 the waveform table's period change a step */
    int8_t volchg;          /* 36 the volume table's change a step */
    uint8_t synthnote;      /* 37 the synth note (0-based, transposed) */
    uint8_t volspeed;       /* 38 */
    uint8_t wfspeed;        /* 39 */
    int16_t peradd;         /* 3A the accumulated period change */
    uint16_t synvibpos;     /* 3C the synth vibrato's phase */
    uint16_t synvibdepth;   /* 3E its depth */
    uint8_t synthvol;       /* 40 the synth volume 0..64 */
    uint8_t pertab;         /* 42 the period table: 0 the samples' (BB0CA), 1 the synth sounds' (BB09A) */
    uint8_t portspeed;      /* 46 command 3's speed */
    uint8_t decayval;       /* 48 the decay */
    uint8_t decaying;       /* 49 the decay running */
    uint16_t volmul;        /* 4E the volume's factor, 100h */
} PamigaMedTrack;

typedef struct PamigaMed {
    PamigaPaula paula;
    const uint8_t *mod;     /* BB060: the module playing (NULL none), `size` bytes and PAMIGA_MED_PAD zeros */
    uint32_t size;
    uint32_t song;          /* the song's offset */
    uint32_t empty;         /* BB1DC: the empty sample's address (the first padding byte, even) */
    PamigaMedTrack trk[4];
    uint8_t tempo2;         /* the song's ticks a line (its 0x301; command 9 writes it there) */
    uint8_t counter;        /* BA7D4: the tick in the line */
    int8_t next;            /* BA7D5: >0 next position (F00), -1 position jump (B) */
    uint16_t tracks;        /* BA7D0: the block's tracks */
    uint16_t lastline;      /* BA7D2: the block's lines less one */
    uint16_t line;          /* BABC0 */
    uint16_t block;         /* BABC2 */
    uint16_t pos;           /* BABC4: the position in the play sequence (B's argument) */
    uint16_t state;         /* BABC6: 2 while a module plays, 0 stopped */
    uint16_t dma;           /* BA576: the channels to start after the interrupt */
    uint8_t hold[63];       /* BB15A: the instruments' hold (the module's expansion), else 0 */
    uint8_t decay[63];      /* BB199 */
    uint16_t latch;         /* the CIA timer's latch (E clocks) */
    uint8_t running;        /* the timer runs */
    uint32_t dividend;      /* BAC04 */
} PamigaMed;

/* The module's structures inside `size` bytes, as the player reads them: 0, or -1. */
int pamiga_med_check(const uint8_t *mod, uint32_t size);
/* InitPlayer (BAEB4): the tracks' factor 100h, no module, the timer stopped at tempo 33, the channels off;
 * `mem` unused until a module plays. */
void pamiga_med_init(PamigaMed *m);
/* PlayModule (BAEEA): mod (checked, `size` bytes then PAMIGA_MED_PAD zeros, kept while it plays) from its first
 * position, the LED filter as its flags say, the timer at its tempo, started. */
void pamiga_med_play(PamigaMed *m, const uint8_t *mod, uint32_t size);
/* StopPlayer (BAF72): the timer stopped, state 0, every channel off. */
void pamiga_med_stop(PamigaMed *m);
/* The interrupt (BA7D8), at the timer's underflow. */
void pamiga_med_interrupt(PamigaMed *m);
/* The timer's period in E clocks (its latch and the count through 0), 0 while it is stopped. */
uint32_t pamiga_med_period(const PamigaMed *m);
#endif
