#ifndef CIV_PAMIGA_CURSOR_H
#define CIV_PAMIGA_CURSOR_H
#include "pamiga_assets.h"
#include "profile.h"
typedef struct PamigaPointer {
    uint8_t sprite[56];
#ifdef CIV_ATARI_ST
    uint32_t argb[16 * 16];
#else
    uint32_t argb[16 * 12];
#endif
    int selector, hidden, changed;
} PamigaPointer;
void pamiga_pointer_reset(PamigaPointer *pointer);
int pamiga_pointer_update(PamigaPointer *pointer, const PamigaAssets *assets,
                          const uint8_t rgb[768], int selector, int hidden);
int pamiga_pointer_take(PamigaPointer *pointer, PresentCursor *cursor, int *changed);
#endif
