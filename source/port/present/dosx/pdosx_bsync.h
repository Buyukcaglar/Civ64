/* pdosx_bsync.h - MODERN-52: the Birth synchronisation's reads of the DOS Birth (dos/pdos_bsync.h), from the DOS
 * profile's instance shown (pdosx_api.h).  Included after dos/pdos_bsync.h by present/bs and the Amiga's Birth. */
#ifndef PDOSX_BSYNC_H
#define PDOSX_BSYNC_H

#include "dos/pdos_bsync.h"

int pdosx_bsync(PdosBsync *out);
const char *pdosx_bsync_name(int phase);
#define pdos_bsync pdosx_bsync
#define pdos_bsync_name pdosx_bsync_name

#endif /* PDOSX_BSYNC_H */
