/*
 * pbs_check.h - the harness's checks of the Birth synchronisation BS (extension BS, docs/verify/
 * BRIEF-bs.md 5.2): BS1's asset checks (test 1, `--bs-check 1`) and BS2's shadow mirror (test 2,
 * `--bs-mirror 1`).  Portable C; under CIV_OBSERVER 0 the start refuses (no observer, no checks).
 *
 * The checks listen to the observer (one listener of OBS_LISTENERS_MAX) and read the core through the
 * w16q_* queries only: nothing here calls a w16 API, writes the emulation or draws a random number
 * (P0).  A mismatch never stops the run: it writes a line through `line` and counts.
 *
 * Asset checks (PBS_CHECK_ASSETS), against the store of pbs_assets.h (open before the start):
 *   pic      GR_PicRead 10B8:079D exit for 'CvPc' 128..135: width, height, the raw-bits block's first
 *            width * height + 5 bytes and the colour table's 0x400 bytes equal the store's picture
 *            and pbs_pic_color_table (the palette device: g_noPaletteDevice 0);
 *   bitmap   GR_PortDataToBitmap 10B8:0E36 exit for a port read so: the port bitmap (graf.hBitmap)
 *            is width x height x 8 with the picture's first width * height bytes;
 *   text     DrawTextInRect 1098:0ED1 entry from AdvanceMovie (10B0:1280): the C string equals
 *            GetIndString(list, index) of the movie's text item (type 7) starting at the frame, from
 *            the store when the list is 'STR#' 139 (PtoCstr: the bytes up to the first NUL); another
 *            list's text (another movie: the title's credits) is counted only.
 * Lines:
 *   bs pic ID ra SSSS:OOOO base B WxH ok | MISMATCH what [first OFF core C ours O]
 *   bs bitmap ID WxH ok | MISMATCH what
 *   bs text frame F list L index I len N ok | MISMATCH no item | MISMATCH ours len N first OFF
 *   end bs checks pics P bitmaps B texts T other_texts O mismatches M
 *
 * The shadow mirror (PBS_CHECK_MIRROR; BRIEF-bs.md 5.2 test 2): a replica (pbs_movie.h) started from the
 * core's state at the Birth's start (SeekSequence from 11E0:01A5) is stepped, at each core present
 * (pbs_check_frame), to the core's position as the probes show it (AdvanceMovie EN/EX, BirthMovieCallback
 * EN, CreatePaletteFade EN, ApplyPaletteFadeLevel EN, GR_PicRead EN, DrawTextInRect EN, the god palette's
 * OBS_PAL_ANIMATE events; no new probe) and compared: the movie window's visible client pixels with the
 * replica's client, the system palette with the replica's, and the RGB composition (the live screen with
 * the replica's client and palette) with the Windows frame g_win (present_core_xrgb).  Presents it cannot
 * attribute are counted, not compared.  Coverage: the pictures, the texts and every fade level compared
 * equal.  Lines:
 *   bs mirror start virtual_us US frame F items N client WxH at X,Y hwnd H
 *   bs mirror MISMATCH virtual_us US pos F/I/P forced|polled pic ID text J [client N of M first X,Y core
 *     C ours O] [palette entry E core R,G,B ours R,G,B] [rgb N]
 *   bs mirror position lost ... | behind ...   (the presents until the next frame start: unattributed)
 *   bs mirror stopped: the replica failed: ...   (a mismatch; the mirror ends)
 *   bs mirror off: ...   (no replica: not the 256-colour path, the script or an input refused)
 *   bs mirror end virtual_us US (DestroySequencePlayer)
 *   end bs mirror presents P compared C equal E mismatches M client M1 palette M2 rgb M3 rgb_compared R
 *     unattributed U behind B pictures N texts N fades_complete N levels N
 */
#ifndef PBS_CHECK_H
#define PBS_CHECK_H

#include <stdint.h>

enum { PBS_CHECK_ASSETS = 1, PBS_CHECK_MIRROR = 2 };

/* Starts the checks `what` (PBS_CHECK_* bits) after obs_init and before the core starts: 0, or -1
 * (no observer, the listeners full, the store not open, no memory). */
int pbs_check_start(int what, void (*line)(void *ctx, const char *text), void *ctx);
/* the harness's frame hook (a core present): the mirror's comparison point (BS2) */
void pbs_check_frame(void);
/* writes the end line(s) and stops; the listener stays registered until the next obs_init but
 * does nothing */
void pbs_check_end(void);
uint32_t pbs_check_mismatches(void);

#endif /* PBS_CHECK_H */
