/*
 * pdos_inst.h - MODERN-52: which of the DOS profile's three driver instances this code is (docs/dos-gfx-ega-record.md
 * 14).  present/dos is instance 0 (the VGA driver); gen/dos/instances.py compiles it again as instance 1 (EGA) and
 * 2 (the PC-98's), each under a namespace that defines PDOS_INSTANCE.  pdosx_selected (present/dosx/pdosx.c) is the
 * instance shown; 0 while the other two are not in use (the unit tests, a run without them).
 */
#ifndef PDOS_INST_H
#define PDOS_INST_H

#ifndef PDOS_INSTANCE
#define PDOS_INSTANCE 0
#endif

int pdosx_selected(void);

#endif /* PDOS_INST_H */
