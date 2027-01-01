#ifndef CIV_PAMIGA_POPUP_H
#define CIV_PAMIGA_POPUP_H
#include "pamiga_assets.h"
#include "pamiga_ui.h"
typedef struct PamigaPopup {
    PamigaMenu menu;
    const PamigaAssets *assets;
    int active, selection, positions[32];
    uint16_t handle, window;
    uint32_t generation;
} PamigaPopup;
/* 0: no menu;1: represented root popup;-1: core fallback required. */
int pamiga_popup_read(PamigaPopup *popup, const PamigaAssets *assets, uint16_t map_window);
/* Same source glyph origins/widths as the native bar draw, including inline
 * pen bytes. No equal-width approximation or invisible right-hand targets. */
int pamiga_bar_hit(const PamigaAssets *assets,int x);
int pamiga_bar_width(const PamigaAssets *assets,int item);
int pamiga_bar_origin(int item);
/* Core semantic title: native Game is bound to Win16 File. */
const char *pamiga_bar_name(int item);
struct W16qMenu;
struct W16qMenuItem;
/* Rebuild the native root identically while any tracked child is open. */
int pamiga_popup_root(PamigaPopup *popup,const PamigaAssets *assets,const struct W16qMenu *state);
/* A live core border point, outside all items and deeper popup frames. */
int pamiga_popup_neutral(const struct W16qMenu *state,int level,int16_t *core_x,int16_t *core_y);
/* Root tracking indices include a synthetic system-menu slot. Resolve the
 * real HMENU heading by its observed rectangle, rather than using that index. */
int pamiga_bar_selected(const struct W16qMenu *state,struct W16qMenuItem *item);
void pamiga_popup_draw(const PamigaPopup *popup, PamigaCanvas *canvas, const AmigaImage *texture);
/* Maps native menu points to live core item rectangles. Outside maps to(-1,-1),
 * preserving the core menu loop's cancel behavior. Guarded filter stage only. */
int pamiga_popup_point(const PamigaPopup *popup, int x, int y, int16_t *core_x, int16_t *core_y);
#endif
