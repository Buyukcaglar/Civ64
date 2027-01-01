/*
 * rt_fp.c - the run-time library's floating-point entries, written for civ64: the x87 routines of the
 * original are not recompiled.  The game converts doubles to integers and calls pow(256.0, 0..3); every
 * other entry (logarithms, exponentials, printf's %e %f %g) faults.  Portable C.
 */
#include <math.h>

#include "recomp_rt.h"

/* (long)value: toward zero, the low 32 bits of the 64-bit result in DX:AX; out of range: 8000...0h */
int32_t rt___ftol(uint32_t ra, double value)
{
    uint64_t u = 0x8000000000000000u;
    (void)ra;
    if (value > -9223372036854775808.0 && value < 9223372036854775808.0) {
        int64_t v = (int64_t)value;
        u = (uint64_t)v;
    }
    cpu.ax = (uint16_t)(u & 0xFFFFu);
    cpu.dx = (uint16_t)((u >> 16) & 0xFFFFu);
    return vm_s32((uint32_t)(u & 0xFFFFFFFFu));
}

/* pow for a power of two and a small integer exponent: exact by repeated multiplication */
double rt_pow(uint32_t ra, double x, double y)
{
    int e = 0;
    int k = (int)(y > -1024.0 && y < 1024.0 ? y : 1024.0);
    int n = k < 0 ? -k : k;
    double r = 1.0;
    (void)ra;
    if (y != 0.0) {
        double f = frexp(x, &e);
        if (!(f == 0.5 || f == -0.5) || (double)k != y || (e - 1) * n > 1022 || (e - 1) * n < -1022) {
            rc_x87(0x10000EC8u);
        }
        while (n-- > 0) {
            r *= x;
        }
        if (k < 0) {
            r = 1.0 / r;
        }
    }
    return r;
}
