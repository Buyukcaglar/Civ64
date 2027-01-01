/*
 * pdos_rc.h - what the files made by recomp/editions16.py share: the recompiled DOS routines run on one machine
 * (recomp/dosc.h) whose memory and stack are here.  A glue file fills the words its routines read and takes the results
 * out again, so nothing but a call in progress depends on the machine's contents.
 */
#ifndef CIV_PDOS_RC_H
#define CIV_PDOS_RC_H
#include "../../recomp/dosc.h"

#define PDOS_RC_DS 0x2B01u              /* the program's DGROUP (pdos_exe.h) */
#define PDOS_RC_SS 0x9000u              /* the glue's stack segment */
#define PDOS_RC_SP 0xFF00u
#define PDOS_RC_SCRATCH 0x8000u         /* a driver's own data segment, where the glue fills it */
#define PDOS_RC_MG 0xC000u              /* editions16.py MG, EG */
#define PDOS_RC_EG 0xC800u
/* Segments of their own for the glue files whose routines run inside another's hook (ds, or ss and ds, so that neither
 * the outer run's words nor its stack are touched): the drawing helpers and menu boxes, the text helpers, the driver's
 * text engine, the palettes */
#define PDOS_RC_UI 0x4000u
#define PDOS_RC_TXT 0xF000u             /* (5000h: pdos_scn_city's visibility table) */
#define PDOS_RC_GLY 0x6000u
#define PDOS_RC_PAL 0x7000u
#define PDOS_RC_TL 0xD000u              /* the timelines (pdos_tlrc.h): their DGROUP and stack, and a table segment */
#define PDOS_RC_TLT 0xE000u
/* a cpu on the shared memory, cleared, its stack below `outer`'s when it is called inside another run (else NULL) */
void pdos_rc_cpu(DosCpu *c, const DosCpu *outer, DosHook hook, void *ctx);
#endif
