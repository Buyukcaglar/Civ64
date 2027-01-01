/*
 * pdos_snd.h - a DOS sound driver (*SOUND.CVL) on the DOS clock, rendered to PCM (OPT-AUDIO-IBM-02/03;
 * docs/dos-audio-ibm-record.md 2, 4..6).  The driver's own code runs in the 8086 interpreter (pdos_x86.h): its
 * load module relocated at PDOS_SND_SEG, S#0 at open, S#1(n) for each event, S#3 and S#4 on the VGA timer of the
 * DOS game (TIMING.md 2.3..2.5: a 70.086 Hz frame of 17,024 PIT clocks, S#3 on six of seven frames, S#4 four times
 * a frame while the driver asks for the fast mode).  Its port writes drive the device model; the output is the
 * device level integrated over each sample, then a DC-blocking filter, as 16-bit mono PCM.
 *
 * Devices: the PC speaker (PIT channel 2, ports 42h/43h, mode 3; port 61h bits 0 and 1), used by ISOUND.CVL; the
 * Tandy 1000's sound chip (an SN76489-family PSG on port C0h, OPT-AUDIO-TANDY-02/03), used by TSOUND.CVL; an AdLib
 * card (the YM3812 of pdos_opl.h at ports 388h/389h, OPT-AUDIO-ADLIB-02/03), used by ASOUND.CVL; a Roland MPU-401 at
 * 330h/331h in its UART mode, its MIDI output for an MT-32 (OPT-AUDIO-MT32-02; docs/dos-audio-mt32-record.md 3), used
 * by RSOUND.CVL, with PIT channel 0 (port 40h) on an instruction clock for the driver's delay calibration; the
 * PC-9801-26's YM2203 (pdos_opn.h at ports 188h/18Ah, OPT-AUDIO-PC98-02/03; docs/pc98-audio-record.md), used by the
 * PC-98 game's YSOUND.CVL, on the PC-98 clock instead: S#3 once a VSYNC of its 400-line display, its request ignored,
 * and never S#4 (the PC-98 game's own VSYNC handler; record 2).
 * Single-threaded; the caller serialises open, start, render and close.  Portable C (DESIGN.md 1).
 */
#ifndef PDOS_SND_H
#define PDOS_SND_H

#include <stddef.h>
#include <stdint.h>

#include "pdos_opl.h"
#include "pdos_opn.h"
#include "pdos_x86.h"

#define PDOS_SND_SEG 0x1000u            /* the driver's load segment */
#define PDOS_SND_STACK_SEG 0x8000u      /* its stack: 8000:FFF0 down */
#define PDOS_SND_PIT_HZ 1193182u        /* PIT input clock (PC fact) */
#define PDOS_SND_FRAME 17024u           /* P: one VGA frame in PIT clocks (TIMING.md 2.2) */
#define PDOS_SND_K 4u                   /* k: fast-mode interrupts a frame (TIMING.md 2.2) */
#define PDOS_SND_BUDGET 200000u         /* instructions a driver call may take */
#define PDOS_SND_OPEN_BUDGET 4000000u   /* S#0's (RSOUND's setup sends about 1,300 bytes at the MIDI rate) */
#define PDOS_SND_SLOTS 11
#define PDOS_SND_PARTS 3u               /* S#1's second word: the DOS game's for the leader themes */
#define PDOS_SND_PC98_FRAME 21147u      /* the PC-98's VSYNC in PIT clocks of this time base: 56.42 Hz, the 24 kHz
                                         * 400-line display (21.0526 MHz dots, 848 x 440 a frame; a hardware value,
                                         * docs/pc98-audio-record.md 2) */

/* results of pdos_snd_open */
enum {
    PDOS_SND_OK = 0,
    PDOS_SND_MALFORMED = -1,    /* not an MZ load module with an 11-function sound table at 0032h */
    PDOS_SND_DEVICE = -2,       /* a device without a model here, or a rate out of range */
    PDOS_SND_FAILED = -3        /* S#0 did not return (fault, budget), or ASOUND's or RSOUND's found no card */
};

/* the device of a driver (from its port use; record 1) */
enum { PDOS_SND_NONE = 0, PDOS_SND_SPEAKER, PDOS_SND_TANDY, PDOS_SND_ADLIB, PDOS_SND_MPU, PDOS_SND_OPN };

#define PDOS_SND_PSG_PER_PIT 3u         /* the PSG's clock, 3.579545 MHz (14.31818 / 4), is 3 PIT clocks (/ 12) */
#define PDOS_SND_PSG_AMP 20000u         /* a channel's PCM swing at attenuation 0 (a choice: TSOUND's loudest chords,
                                         * about 1.6 channels at 0 dB, stay below full scale even at their onset) */
#define PDOS_SND_OPN_GAIN 2           /* the PC-98 board's output: the PCM value of a YM2203 DAC step (a choice: the
                                         * PC-98 release's loudest piece, id 36, peaks at 11,931 before it; record 5) */
#define PDOS_SND_ADLIB_BUS 1u           /* an ISA read of the card's status, in PIT clocks (0.84 us; the timers'
                                         * clock runs on with each: record 4) */
#define PDOS_SND_MPU_INSN 1u            /* the MPU-401 machine's instruction clock: PIT clocks an instruction takes (a
                                         * port choice, about 1.2 million instructions a second; MT-32 record 3) */
#define PDOS_SND_MIDI_UNIT 3125u        /* the MIDI line's time unit: a PIT clock is 3,125 of them, so a byte (10 bits
                                         * at 31,250 baud) is PDOS_SND_PIT_HZ of them */
#define PDOS_SND_MIDI_MAX 16384u        /* MIDI bytes sent and not yet received at the rendered time */

/* a MIDI byte the MT-32 receives, at the PIT clock of its last bit */
typedef struct PdosMidi {
    uint64_t t;
    uint8_t b;
} PdosMidi;

/* the MPU-401 and PIT channel 0, as RSOUND uses them (MT-32 record 2, 3) */
typedef struct PdosMpu {
    uint8_t uart;               /* 1: the UART mode (command 3Fh); 0: the intelligent mode it starts in */
    uint8_t ack;                /* 1: an acknowledge (FEh) waits at 330h */
    uint64_t wire;              /* the MIDI line is busy until this, in PDOS_SND_MIDI_UNIT */
    uint16_t latch;             /* PIT channel 0's latched count */
    uint8_t latched;            /* 1: the latch holds a count not read in full */
    uint8_t hi;                 /* 1: the next read of port 40h is the high byte */
    uint64_t cpu_at;            /* the instruction clock: the PIT clock at x86.steps == steps0 */
    uint32_t steps0;
    PdosMidi *midi;             /* the bytes on their way (a ring of PDOS_SND_MIDI_MAX, host_alloc'd) */
    uint32_t head, n;
    uint32_t lost;              /* bytes dropped with the ring full (diagnostic) */
    void (*sink)(void *ctx, uint64_t t, uint8_t b);
    void *sink_ctx;
} PdosMpu;

/* PIT channel 2 and port 61h */
typedef struct PdosSpk {
    uint8_t port61;             /* the last value written */
    uint8_t access;             /* channel 2's access mode (1 low, 2 high, 3 low then high) */
    uint8_t lo_next;            /* 1: the next count byte of access 3 is the high byte */
    uint8_t lo;                 /* that low byte */
    uint32_t count;             /* the count counting (1..65536); 0: none loaded since the control word */
    uint32_t pending;           /* a count written while counting, loaded at the next half period (0: none) */
    int out;                    /* the counter's output */
    uint64_t edge;              /* the clock of the output's next change (counting only) */
} PdosSpk;

/* the PSG: three square-wave tone channels of a 10-bit period (f = clock / (32 N), N = 0 as 1024), a noise channel
 * (bit 2 white, bits 0-1 its rate: clock / 512, / 1024, / 2048, or tone 2's), a 4-bit attenuation each (2 dB a
 * step, 15 off); a byte with bit 7 latches register (bits 6-4) and sets its low four bits, a byte without sets the
 * latched tone's high six bits (or the latched volume or noise control).  The dividers count clock / 16 ticks. */
typedef struct PdosPsg {
    uint16_t period[3];
    uint8_t atten[4];
    uint8_t noise;              /* the noise control (3 bits) */
    uint8_t latch;              /* the latched register: channel * 2 + 1 for its attenuation */
    uint16_t count[4];          /* the dividers, in ticks */
    uint8_t out[4];             /* the outputs (the noise's: its register's bit 0) */
    uint16_t lfsr;              /* the noise register (15 bits) */
    uint8_t flip;               /* the noise divider's output (the register shifts as it rises) */
    unsigned phase;             /* PSG clocks into the current tick (0..15) */
} PdosPsg;

typedef struct PdosSnd {
    PdosX86 x86;                /* the driver's interpreter (not the emulator's cpu: obs_lint) */
    uint8_t *mem;               /* PDOS_X86_MEM bytes */
    uint16_t code_seg;          /* the relocated word 0028h */
    uint16_t fn[PDOS_SND_SLOTS];
    int device;
    PdosSpk spk;
    PdosPsg psg;
    PdosOpl opl;
    uint8_t opl_index;          /* the register the card latched at 388h */
    unsigned opl_phase;         /* PIT clocks into the chip's current sample (0..23) */
    int32_t opl_out;            /* that sample */
    uint64_t bus;               /* the status reads' time so far, in PIT clocks (the chip's clock: now + bus) */
    PdosOpn opn;
    uint8_t opn_index;          /* the register the board latched at 188h */
    uint64_t opn_phase;         /* the time into the YM2203's current sample, in units of 1 / (3,993,600 * PIT_HZ) s */
    int32_t opn_out;            /* that sample */
    PdosMpu mpu;
    /* the DOS clock (record 5) */
    uint64_t now;               /* PIT clocks since open */
    uint64_t frame_at;          /* the next frame interrupt */
    unsigned skip;              /* DGROUP:005E: S#3 skipped when it counts down to 0 */
    int fast;                   /* DGROUP:004C != 1: the driver's last request was the fast mode */
    unsigned sub_left;          /* fast-mode interrupts still due in this frame */
    uint64_t sub_at;            /* the next of them */
    int fault;                  /* 0, or the PDOS_X86_* result of the driver call that failed: silent from then */
    uint32_t calls;             /* driver calls made (diagnostic) */
    /* the output */
    uint32_t rate;              /* samples a second */
    uint64_t units;             /* time rendered in PIT clocks * rate */
    uint64_t sample_end;        /* the units at which the current sample ends (a multiple of PDOS_SND_PIT_HZ) */
    int64_t acc;                /* the device level integrated over the current sample, in units */
    double dc_x, dc_y;          /* the DC-blocking filter */
    int16_t *out;               /* the render call's buffer */
    size_t out_n, out_max;
} PdosSnd;

/* Loads a driver (the CVL file's bytes, `size` of them; copied) for `device` (the caller knows it from the
 * pinned file: ISOUND.CVL the speaker, TSOUND.CVL the Tandy chip, ASOUND.CVL the AdLib card, RSOUND.CVL the MPU-401,
 * the PC-98 game's YSOUND.CVL the YM2203) and runs S#0 (for the AdLib card, the MPU-401 and the YM2203, it must
 * return 0).  On failure the machine holds
 * nothing to free.  rate: the output's samples a second (8000..192000). */
int pdos_snd_open(PdosSnd *s, const uint8_t *cvl, size_t size, int device, uint32_t rate);
void pdos_snd_close(PdosSnd *s);

/* S#1(n, 3) at the current time: the game's "start tune n" (0 silence, 1 end of sequence).  The DOS wrapper
 * R:01A8:046C passes the driver two words; every call site of the leader themes 5..18 (the leader record's word
 * 151Ah) gives 3 as the second, which ASOUND's T5..T18 read as how many of the arrangement's parts to start (3:
 * all; docs/dos-audio-adlib-record.md 2); the other sites leave a stack word no driver reads.  Returns the
 * PDOS_X86_* result (a failure makes the machine silent). */
int pdos_snd_start(PdosSnd *s, int16_t n);

/* Renders the next `frames` samples (the driver's clock runs with them); returns frames.  The MPU-401's own output
 * is silence: its sound is the MT-32's, from the MIDI bytes (pdos_snd_midi_sink). */
size_t pdos_snd_render(PdosSnd *s, int16_t *pcm, size_t frames);

/* The MPU-401's MIDI bytes as the MT-32 receives them, each at its PIT clock, called from pdos_snd_render as the
 * rendering reaches that clock (the synthesizer's input, OPT-AUDIO-MT32-03); fn NULL drops them. */
void pdos_snd_midi_sink(PdosSnd *s, void (*fn)(void *ctx, uint64_t t, uint8_t b), void *ctx);

/* S#5: the driver's tick counter (diagnostic and tests) */
uint16_t pdos_snd_ticks(PdosSnd *s);

/* tests: a port write at the current time, as the driver's own */
void pdos_snd_port_out(PdosSnd *s, uint16_t port, uint8_t v);

#endif /* PDOS_SND_H */
