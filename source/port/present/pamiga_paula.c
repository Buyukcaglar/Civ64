/*
 * pamiga_paula.c - Paula's audio channels and the A500's output filters (pamiga_paula.h,
 * docs/amiga-audio-record.md 4).
 */
#include "pamiga_paula.h"

#include <string.h>

/* The filters at 44,100 Hz, from the published A500 values (record 4; scratch derivation a500_filters.py):
 * one-pole alphas 1 - exp(-2 pi fc / fs) in Q30, the LED filter's bilinear biquad (pre-warped) in Q24. */
#define LP_ALPHA 501808009         /* 4,420.97 Hz: 360 ohm, 0.1 uF */
#define HP_ALPHA 795908            /* 5.20 Hz: 1,390 ohm, 22 uF */
#define LED_B0 604907              /* 3,090.53 Hz, Q 0.660: 10 kohm, 10 kohm, 6,800 pF, 3,900 pF */
#define LED_B1 1209814
#define LED_B2 604907
#define LED_A1 (-22946690)
#define LED_A2 8589101

/* v / 2^s rounded toward minus infinity (an arithmetic shift, without relying on the compiler's) */
static int64_t shr(int64_t v, unsigned s)
{
    return v >= 0 ? v >> s : -(((-v) + (((int64_t)1 << s) - 1)) >> s);
}

static uint16_t read_word(const PamigaPaula *p, uint32_t address)
{
    address &= ~1u;
    if (p->mem == NULL || address >= p->size || p->size - address < 2u) return 0u;
    return (uint16_t)((p->mem[address] << 8) | p->mem[address + 1u]);
}

static uint64_t sample_ticks(const PamigaPaulaChannel *c)
{
    return (c->per != 0u ? (uint64_t)c->per : 65536u) * PAMIGA_PAULA_TICKS_PER_CLOCK;
}

static int32_t level(const PamigaPaulaChannel *c)
{
    int32_t v = (c->vol & 64u) != 0u ? 64 : (int32_t)(c->vol & 63u);
    return c->on ? (int32_t)c->sample * v : 0;
}

/* the next word of the pass, the pass reloaded from LC and LEN when it has run out */
static void fetch(const PamigaPaula *p, PamigaPaulaChannel *c)
{
    if (c->left == 0u) {
        c->pt = c->lc & ~1u;
        c->left = c->len != 0u ? c->len : 65536u;
    }
    c->word = read_word(p, c->pt);
    c->pt += 2u;
    c->left--;
    c->half = 0u;
    c->sample = (int8_t)(uint8_t)(c->word >> 8);
}

static void next_sample(const PamigaPaula *p, PamigaPaulaChannel *c)
{
    if (c->half == 0u) {
        c->half = 1u;
        c->sample = (int8_t)(uint8_t)(c->word & 0xFFu);
    } else {
        fetch(p, c);
    }
    c->rem = sample_ticks(c);
}

void pamiga_paula_reset(PamigaPaula *p, const uint8_t *mem, uint32_t size)
{
    memset(p, 0, sizeof *p);
    p->mem = mem;
    p->size = mem != NULL ? size : 0u;
}

void pamiga_paula_dmacon(PamigaPaula *p, uint16_t value)
{
    unsigned i;
    for (i = 0u; i < 4u; i++) {
        PamigaPaulaChannel *c = &p->ch[i];
        if ((value & (1u << i)) == 0u) continue;
        if ((value & 0x8000u) == 0u) {
            c->on = 0u;
        } else if (!c->on) {
            c->on = 1u;
            c->left = 0u;               /* loads LC and LEN */
            fetch(p, c);
            c->rem = sample_ticks(c);
        }
    }
}

void pamiga_paula_lc(PamigaPaula *p, unsigned ch, uint32_t address)
{
    if (ch < 4u) p->ch[ch].lc = address;
}

void pamiga_paula_len(PamigaPaula *p, unsigned ch, uint16_t words)
{
    if (ch < 4u) p->ch[ch].len = words;
}

void pamiga_paula_per(PamigaPaula *p, unsigned ch, uint16_t period)
{
    if (ch < 4u) p->ch[ch].per = period;
}

void pamiga_paula_vol(PamigaPaula *p, unsigned ch, uint16_t volume)
{
    if (ch < 4u) p->ch[ch].vol = volume;
}

void pamiga_paula_led(PamigaPaula *p, int on)
{
    p->led = on ? 1u : 0u;
}

/* one output sample from the mean level: the fixed low-pass, the LED filter (always running, its output used while
 * it is on), the high-pass */
static int16_t output(PamigaPaula *p, int64_t mean)
{
    int64_t x = mean * 65536, y, led, v;
    p->lp += shr((x - p->lp) * LP_ALPHA, 30u);
    led = shr(LED_B0 * p->lp + LED_B1 * p->l1 + LED_B2 * p->l2 - LED_A1 * p->m1 - LED_A2 * p->m2, 24u);
    p->l2 = p->l1;
    p->l1 = p->lp;
    p->m2 = p->m1;
    p->m1 = led;
    y = p->led ? led : p->lp;
    p->hp += shr((y - p->hp) * HP_ALPHA, 30u);
    v = shr(y - p->hp + 32768, 16u);
    return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
}

static void integrate(PamigaPaula *p, PamigaPaulaChannel *c, uint64_t ticks)
{
    while (ticks > 0u && c->on) {
        uint64_t dt = ticks < c->rem ? ticks : c->rem;
        p->area += (int64_t)level(c) * (int64_t)dt;
        c->rem -= dt;
        ticks -= dt;
        if (c->rem == 0u) next_sample(p, c);
    }
}

size_t pamiga_paula_run(PamigaPaula *p, uint64_t ticks, int16_t *out, size_t room)
{
    size_t n = 0u;
    unsigned i;
    while (ticks > 0u) {
        uint64_t step = PAMIGA_PAULA_TICKS_PER_SAMPLE - p->pos;
        if (step > ticks) step = ticks;
        if (p->pos + step == PAMIGA_PAULA_TICKS_PER_SAMPLE && n == room) break;
        for (i = 0u; i < 4u; i++) integrate(p, &p->ch[i], step);
        p->pos += step;
        ticks -= step;
        if (p->pos == PAMIGA_PAULA_TICKS_PER_SAMPLE) {
            int64_t mean = p->area / (int64_t)PAMIGA_PAULA_TICKS_PER_SAMPLE;
            out[n++] = output(p, mean);
            p->area = 0;
            p->pos = 0u;
        }
    }
    return n;
}
