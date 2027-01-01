/*
 * pdisplay.c - the display axes and their transition (pdisplay.h).
 */
#include <stddef.h>
#include <string.h>

#include "pdisplay.h"

static const wchar_t *const g_styles[PDISPLAY_STYLES] = {L"windowed", L"windowless"};
static const wchar_t *const g_subtypes[PDISPLAY_SUBTYPES] = {L"win31", L"system75", L"native"};

const wchar_t *pdisplay_style_key(int style)
{
    return style >= 0 && style < PDISPLAY_STYLES ? g_styles[style] : NULL;
}

const wchar_t *pdisplay_subtype_key(int subtype)
{
    return subtype >= 0 && subtype < PDISPLAY_SUBTYPES ? g_subtypes[subtype] : NULL;
}

static int key_of(const wchar_t *key, const wchar_t *const *keys, int n)
{
    int i;
    for (i = 0; key != NULL && i < n; i++) {
        if (wcscmp(key, keys[i]) == 0) {
            return i;
        }
    }
    return -1;
}

int pdisplay_style_of(const wchar_t *key)
{
    return key_of(key, g_styles, PDISPLAY_STYLES);
}

int pdisplay_subtype_of(const wchar_t *key)
{
    return key_of(key, g_subtypes, PDISPLAY_SUBTYPES);
}

int pdisplay_intent(const wchar_t *play_style, const wchar_t *windowless, const wchar_t *window_presentation,
                    const wchar_t *native_game_menu, PDisplayAxes *out)
{
    int bad = 0;
    int v = pdisplay_style_of(play_style);
    if (v < 0) {
        bad |= play_style != NULL ? PDISPLAY_BAD_STYLE : 0;
        /* the old key, as civ64_cfg_windowless reads it: "1" on; "0", absent or anything else off */
        v = windowless != NULL && wcscmp(windowless, L"1") == 0 ? PDISPLAY_WINDOWLESS : PDISPLAY_WINDOWED;
    }
    out->style = v;
    v = pdisplay_subtype_of(window_presentation);
    if (v < 0) {
        bad |= window_presentation != NULL ? PDISPLAY_BAD_SUBTYPE : 0;
        v = PDISPLAY_WIN31;
    }
    out->subtype = v;
    out->menu = 0;
    if (native_game_menu != NULL) {
        if (wcscmp(native_game_menu, L"1") == 0) {
            out->menu = 1;
        } else if (wcscmp(native_game_menu, L"0") != 0) {
            bad |= PDISPLAY_BAD_MENU;
        }
    }
    return bad;
}

int pdisplay_effective(const PDisplayAxes *intent, unsigned caps, PDisplayAxes *out)
{
    static const unsigned need[PDISPLAY_SUBTYPES] = {0u, PDISPLAY_CAN_SYSTEM75, PDISPLAY_CAN_NATIVE};
    int why = 0;
    *out = *intent;
    if (out->style != PDISPLAY_WINDOWED &&
        (out->style != PDISPLAY_WINDOWLESS || (caps & PDISPLAY_CAN_WINDOWLESS) == 0u)) {
        out->style = PDISPLAY_WINDOWED;
        why |= PDISPLAY_WHY_STYLE;
    }
    if (out->subtype < 0 || out->subtype >= PDISPLAY_SUBTYPES || (caps & need[out->subtype]) != need[out->subtype]) {
        out->subtype = PDISPLAY_WIN31;
        why |= PDISPLAY_WHY_SUBTYPE;
    }
    if (out->menu != 0 && (caps & PDISPLAY_CAN_MENU) == 0u) {
        why |= PDISPLAY_WHY_MENU;
    }
    out->menu = out->menu != 0 && (caps & PDISPLAY_CAN_MENU) != 0u;
    return why;
}

int pdisplay_equal(const PDisplayAxes *a, const PDisplayAxes *b)
{
    return a->style == b->style && a->subtype == b->subtype && a->menu == b->menu;
}

void pdisplay_init(PDisplayState *s, const PDisplayAxes *intent, unsigned caps)
{
    memset(s, 0, sizeof *s);
    s->caps = caps;
    s->intent = *intent;
    (void)pdisplay_effective(intent, caps, &s->effective);
}

/* prepare, publish, retire; on a refusal nothing shown has changed */
static int apply(PDisplayState *s, const PDisplayAxes *to, const PDisplayOps *ops)
{
    PDisplayAxes from = s->effective;
    PDisplayAxes target = *to;
    if (ops != NULL && ops->prepare != NULL && ops->prepare(ops->ctx, &from, &target) != 0) {
        return PDISPLAY_REFUSED;
    }
    if (ops != NULL && ops->publish != NULL) {
        ops->publish(ops->ctx, &from, &target);
    }
    s->effective = target;
    if (ops != NULL && ops->retire != NULL) {
        ops->retire(ops->ctx, &from, &target);
    }
    return PDISPLAY_APPLIED;
}

int pdisplay_request(PDisplayState *s, const PDisplayAxes *want, unsigned busy, const PDisplayOps *ops)
{
    PDisplayAxes before = s->has_pending ? s->prior : s->intent;
    PDisplayAxes target;
    int r;
    s->intent = *want;
    (void)pdisplay_effective(want, s->caps, &target);
    if (pdisplay_equal(&target, &s->effective)) {
        s->has_pending = 0;
        return PDISPLAY_UNCHANGED;
    }
    if (busy != 0u) {
        s->prior = before;
        s->pending = target;
        s->has_pending = 1;
        return PDISPLAY_DEFERRED;
    }
    s->has_pending = 0;
    r = apply(s, &target, ops);
    if (r == PDISPLAY_REFUSED) {
        s->intent = before;
    }
    return r;
}

int pdisplay_withdraw(PDisplayState *s, unsigned lost, const PDisplayOps *ops)
{
    PDisplayAxes target;
    PDisplayAxes from = s->effective;
    int before = pdisplay_effective(&from, s->caps, &target);
    int after;
    s->caps &= ~lost;
    after = pdisplay_effective(&from, s->caps, &target);   /* the axes in effect less what was lost: a waiting change
                                                              still waits for its boundary */
    if (s->has_pending) {
        PDisplayAxes again;
        (void)pdisplay_effective(&s->pending, s->caps, &again);
        s->pending = again;
        if (pdisplay_equal(&s->pending, &target)) {
            s->has_pending = 0;            /* the waiting change is now the fallback itself */
        }
    }
    if (pdisplay_equal(&target, &from)) {
        return 0;
    }
    if (ops != NULL && ops->publish != NULL) {
        ops->publish(ops->ctx, &from, &target);
    }
    s->effective = target;
    if (ops != NULL && ops->retire != NULL) {
        ops->retire(ops->ctx, &from, &target);
    }
    return after & ~before;
}

unsigned pdisplay_admit(PDisplayState *s, unsigned caps)
{
    s->caps |= caps;
    return s->caps;
}

int pdisplay_boundary(PDisplayState *s, unsigned busy, const PDisplayOps *ops)
{
    int r;
    if (!s->has_pending) {
        return PDISPLAY_UNCHANGED;
    }
    if (busy != 0u) {
        return PDISPLAY_DEFERRED;
    }
    s->has_pending = 0;
    r = apply(s, &s->pending, ops);
    if (r == PDISPLAY_REFUSED) {
        s->intent = s->prior;
    }
    return r;
}
