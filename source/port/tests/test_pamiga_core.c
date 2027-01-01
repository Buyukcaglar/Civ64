/*
 * test_pamiga_core.c - the core addresses of present/pamiga_core.h (PA_CORE_NAMES) against the generated
 * layout core/gen/civ_layout.h: each PA_<global> equals VA_<global>, checked when this file compiles.
 *
 * Usage: test_pamiga_core <gamedata> <outdir>   (the arguments are not used)
 */
#include <stdio.h>
#include "civ_layout.h"
#include "pamiga_core.h"

#define PA_CHECK(name) _Static_assert(PA_##name == VA_##name, "PA_" #name " differs from VA_" #name);
PA_CORE_NAMES(PA_CHECK)
#define PA_COUNT(name) +1

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    printf("test_pamiga_core: PASS (%d addresses equal to civ_layout.h)\n", 0 PA_CORE_NAMES(PA_COUNT));
    return 0;
}
