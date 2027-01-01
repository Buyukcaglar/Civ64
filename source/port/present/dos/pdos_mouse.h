/*
 * pdos_mouse.h - the DOS profile's mouse conversion (extension D4c1; prompt 5.6 I5, P15; prompt 8
 * "Inverting the logical scale"; design docs/verify/ext-d1-draft-C.md C.14).  A DOS-form point L on the N
 * canvas (frame 1: N-canvas pixels 0..319 x 0..199, which equal the logical points of the core's N
 * scenes, graphics.md 4.7: the 320 x 200 logical layer drawn at x1.6 into the 512 x 320 dialog client)
 * becomes a device point d in the client of the target window, by the class of the core's consumer:
 *
 *   P  PollMouseClick 1108:0000 stores (int16)(LOWORD(lParam) * 10) / 16 (idiv; stores 1108:017A, 018F):
 *      d = ceil(16 L / 10) maps back to L (C.14.2's proof; the unit vectors are test_pdos_mouse.c's);
 *   W  WaitForKeyOrClick 1038:0C1D and CityScreenWndProc 1030:9C17 store (uint16)(LOWORD(lParam) * 10) >> 4
 *      (1038:0CB6..0CE2, 1030:9CD0..9D3B): the same function for 0 <= d <= 6553, so the same d;
 *   S  rectangles scaled forward by ScaleLogicalX / Y 11E8:0D81 / 0DA8 ((long) v * 160 / 100, idiv):
 *      d = floor(1.6 L) lies strictly inside [floor(1.6 L0), floor(1.6 L1)) for every L in [L0, L1);
 *   C  a control rectangle: the centre of the largest rectangle of the control's visible region
 *      (w16q_wnd_vis) less the windows above it at each level (a child's region keeps its higher siblings
 *      unless WS_CLIPSIBLINGS, but w16's hit test takes the topmost window at a point), so the hit test
 *      delivers the point to that control (no logical conversion);
 *   X  position irrelevant (the skip tests of PumpMessagesCheckSkipInput 11E0:095F, WaitTicksOrInput
 *      11D8:0BD2): the client's centre, or the centre of the client's largest visible rectangle.
 *
 * The posted point is a virtual-screen point (HostEvent.x / y): the client's screen origin plus d.  A point
 * outside the window's visible region has no target: the caller consumes the event (C.14.1).
 * The arithmetic is pure; the window reads go through w16q_* only (under CIV_OBSERVER; P0: read only).
 * Portable C (DESIGN.md 1).
 */
#ifndef PDOS_MOUSE_H
#define PDOS_MOUSE_H

#include <stdint.h>

/* the I5 classes (C.14.2; DOS-PROFILE.md 1.7.1) */
enum PdosI5 {
    PDOS_I5_NONE = 0,                /* no point (keys) */
    PDOS_I5_X,                       /* position irrelevant */
    PDOS_I5_C,                       /* control rectangle */
    PDOS_I5_P,                       /* ceil(16L/10), PollMouseClick's signed form */
    PDOS_I5_W,                       /* ceil(16L/10), WaitForKeyOrClick's unsigned form */
    PDOS_I5_S,                       /* floor(1.6 L), ScaleLogicalX / Y */
    PDOS_I5_A,                       /* extension D6f: a frame-2 point, already a virtual-screen point (the A
                                        canvas shows the Windows layout; a DOS drop-down's row: its Windows item,
                                        pdos_reskin_menu_point); pdos_mouse_point does not take it */
    PDOS_I5_COUNT
};

/* ---- the arithmetic (pure) ------------------------------------------------------------------------- */
/* d = ceil(16 L / 10) = ceil(8 L / 5) for L >= 0 (classes P and W); -1 for L < 0 */
int32_t pdos_mouse_ceil16(int32_t l);
/* d = floor(1.6 L) = (long) L * 160 / 100 for L >= 0 (class S; 11E8:0D81 / 0DA8); -1 for L < 0 */
int32_t pdos_mouse_scale(int32_t l);
/* the core's back conversions of a device coordinate: PollMouseClick's (int16)(d * 10) / 16 (signed, the
 * idiv truncating towards 0; 1108:0169..018F) and WaitForKeyOrClick's (uint16)(d * 10) >> 4
 * (1038:0CB6..0CE2) */
int32_t pdos_mouse_back_p(int32_t d);
int32_t pdos_mouse_back_w(int32_t d);
/* the device coordinate of class P, W (ceil16) or S (scale) for L; -1 for the other classes or L < 0 */
int32_t pdos_mouse_device(int cls, int32_t l);

/* a rectangle list in screen coordinates (right and bottom exclusive, as W16Rect) */
typedef struct PdosMRect {
    int32_t l, t, r, b;
} PdosMRect;
/* the centre (l + (r - l) / 2, t + (b - t) / 2) of the largest non-empty rectangle (the first of equal
 * ones): 1, or 0 when there is none */
int pdos_mouse_centre(const PdosMRect *r, int n, int32_t *x, int32_t *y);
/* 1 when (x, y) lies in one of the rectangles */
int pdos_mouse_in(const PdosMRect *r, int n, int32_t x, int32_t y);
/* the rectangles r[0..n) less s, in place: each one cut into at most 4 pieces (above, below, left, right of
 * s), at most min(cap, PDOS_MRECTS) kept (the others dropped: fewer points, never a wrong one); the count */
#define PDOS_MRECTS 256
int pdos_mouse_sub(PdosMRect *r, int n, int cap, const PdosMRect *s);

/* ---- with the emulation (w16q_*; CIV_OBSERVER, else always 0) ---------------------------------------- */
/* The virtual-screen point of class cls for the window hwnd: C the control's point, X the client's point
 * (lx, ly ignored); P, W, S the client's origin plus the class's d for the logical point (lx, ly), when
 * that point lies in the client's visible region.  1 with *sx, *sy; 0 when the window does not exist, its
 * region is empty or the point is outside it (the caller consumes; C.14.1). */
int pdos_mouse_point(int cls, uint16_t hwnd, int32_t lx, int32_t ly, int16_t *sx, int16_t *sy);
/* the class's name for logs and the generated table ("X", "C", "ceil(16L/10)", ...) */
const char *pdos_mouse_class_name(int cls);

#endif /* PDOS_MOUSE_H */
