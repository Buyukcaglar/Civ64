/*
 * psnes_scene.h - the SNES graphics' city scenes: the founding, a building completed, the celebration, the disorder
 * and a captured city (OPT-GFX-SNES-04, sixth part; docs/snes-graphics-record.md 25).
 *
 * The cartridge shows them all with its city picture C1:3942 (A the city, X the mode): mode 4 (the wagon train
 * crossing the empty land) then mode 5 (the new city, its box) at the founding (C2:1A64, C2:1A6D); mode 0 with the
 * item just made (the record's +22h: the new building dissolved in, then the box) when a city completes one
 * (C0:F27E); mode 1 (the festival's people), 2 (the rioters) and 3 (the occupying soldiers) after their messages
 * (C0:FEF2, C0:FB84, C2:13BD).  Its animations are scripts of objects (C3:2334, C3:27A9).  The profile runs that
 * code itself on a copy of its machine (psnes_machine.h) taken at the edition's Birth's start, the city's record,
 * its owner's advances, the wonders, the citizens and the year written into the copy's work RAM from the core.
 *
 * The core's scenes: ShowCityFoundedAnimation (11B8:14E5; ShowCityView with the mode -3 inside it), ShowCityView
 * with the item (a building completed), ShowCityView with the mode -2 followed by PlayCelebrationAnimation,
 * PlayCivilDisorderAnimation or PlayCityCaptureAnimation.  A scene is shown from its start to its end in the core;
 * the cartridge's picture stops at its exit (C1:39BD), keeping its last frame while the core still waits.  Nothing of
 * the core is written.  Portable C; the observer parts under CIV_OBSERVER only.
 */
#ifndef CIV_PSNES_SCENE_H
#define CIV_PSNES_SCENE_H
#include <stdint.h>

#include "host.h"
#include "observe.h"
#include "psnes_cityview.h"
#include "psnes_machine.h"

enum { PSNES_SCENE_NONE = 0, PSNES_SCENE_FOUNDED, PSNES_SCENE_BUILT, PSNES_SCENE_CELEBRATION,
       PSNES_SCENE_DISORDER, PSNES_SCENE_CAPTURED };

#define PSNES_SCENE_CALL 0x1E00u        /* the work RAM's place of the call (7E:1E00) */
#define PSNES_SCENE_DONE 0x7E1E00u      /* .. + the call's length: its last instruction, a branch to itself */
#define PSNES_SCENE_EXIT 0xC139BDu      /* C1:3942's exit: the picture is over */
#define PSNES_SCENE_MODE 0x1A23u        /* C1:3942's mode (work RAM) */

typedef struct PsnesSceneIn {
    int kind;                           /* PSNES_SCENE_* */
    PsnesCityViewIn city;               /* the city (its index: the record's number) */
    int built;                          /* the item made as the record keeps it (+22h): 1..21, or 40h + the wonder */
    uint8_t known[10];                  /* the owner's advances, bit n: the core's advance n */
} PsnesSceneIn;

/* The cartridge's modes of a scene (C1:3942's X): the first, and the second for the founding (else -1). */
void psnes_scene_modes(int kind, int *first, int *second);
/* m, a copy of the machine at the edition's Birth's start: the scene's city (record in->city.index), its owner
 * (civilization 1), the wonders, the citizens and the year written into its work RAM, the CPU in native mode at a
 * call of C1:3942 placed at 7E:1E00 (the founding: two calls), which ends in a branch to itself.  0 when kind is
 * none or the city's number is not 1..128. */
int psnes_scene_setup(PsnesMachine *m, const PsnesSceneIn *in);
/* the mode of m's picture (C1:3942's X, kept at 7E:1A23) */
int psnes_scene_mode(const PsnesMachine *m);
/* the item code of the record's +22h for the core's ShowCityView mode (2..21 an improvement, 25.. a wonder) */
int psnes_scene_item(int mode);

void psnes_scene_reset(void);
void psnes_scene_probe(const ObsProbe *p);
/* 1 while a scene runs in the core */
int psnes_scene_ready(void);
const PsnesSceneIn *psnes_scene_model(void);
uint32_t psnes_scene_generation(void);
/* 1 once the founding's second part (the core's ShowCityView with the mode -3) has begun */
int psnes_scene_second(void);
/* the keys go to the core as they are; a button is a click on the core's active window during the founding's first
 * part (its animation ends, its city view follows), else the core's character 20h */
int psnes_scene_filter(const HostEvent *e, HostEvent *out, int max);
#endif
