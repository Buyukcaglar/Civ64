/*
 * pbuilt.h - which editions of the game this build was made with.  In the published source the presentation files that
 * follow the DOS and PC-98 programs are made from the builder's own copies (recomp/editions.py, which writes pbuilt.c
 * too); without a copy those files draw nothing, so the styles that need them are not offered.  Portable C99.
 */
#ifndef CIV_PBUILT_H
#define CIV_PBUILT_H

enum { PBUILT_DOS = 1, PBUILT_PC98 = 2 };

/* the editions' bits.  The DOS, DOS EGA, Amiga and Atari ST styles need PBUILT_DOS (the last two draw the palace, the
 * Civilopedia and the world screens with the DOS files' layouts), the PC-98 style both. */
unsigned pbuilt_editions(void);

#endif
