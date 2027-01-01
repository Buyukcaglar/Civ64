/*
 * pmst_assets.h - MODERN-44 (audit F9): the test hook of the startup art's preparation (pmst_assets.c).  The
 * preparation itself is declared in pmst_int.h (pmst_art_step, pmst_art_free, pmst_art_available).  Portable C.
 */
#ifndef CIV_PMST_ASSETS_H
#define CIV_PMST_ASSETS_H

/* the row bands each fitted picture, the Intro's strip and the selection panels are made in (tests: 1, 3, 800 give
 * the same pixels); 0 (the default) the pool's threads (host_par_threads), the strip twice as many */
void pmst_assets_test_bands(int n);

#endif /* CIV_PMST_ASSETS_H */
