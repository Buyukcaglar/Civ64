"""patches.py - civ64's deliberate changes to the game's code (docs/FIDELITY.md), written by hand.

BEFORE: C statements that run before the instruction at an address (after its VM_SITE).  They use the
recompiled function's registers (eax .. edx, si, di, es, ds), its frame (bp) and its C parameters
(arg_<name>).
LOCALS: C declarations added to the function at an address.
"""
INCLUDES = ()

LOCALS = {
    # F360: RenderTileFromKey, ComputeTileAppearanceKey
    "1118:0000": ["int32_t seaQuarters = -1;"],
    "1118:04B4": ["uint32_t landMask = 0u;"],
}

BEFORE = {
    # F360 (core/seakey.h): a road on an Ocean square no longer hides the square's coast.  The key of such a
    # square is an extended key; the renderer turns it back into the original key and the coast's quarters.
    "1118:0034": [
        "if (seakey_is(mem_rd32(FR_PTR(bp, 8)))) {",
        "    seaQuarters = (int32_t)seakey_quarters(mem_rd32(FR_PTR(bp, 8)));",
        "    mem_wr32(FR_PTR(bp, 8), seakey_classic(mem_rd32(FR_PTR(bp, 8))));",
        "}"],
    "1118:005C": ["if (seaQuarters >= 0) { mem_wr16(FR_PTR(bp, -8), (uint16_t)seaQuarters); }"],
    "1118:055B": ["landMask = mem_rd16(FR_PTR(bp, -6));"],
    "1118:0870": [
        "if (mem_rd16(FR_PTR(bp, -4)) == 0xAu && (mem_rd16(FR_PTR(bp, -12)) & 8u) != 0u) {",
        "    mem_wr32(FR_PTR(bp, -18), seakey_make(mem_rd32(FR_PTR(bp, -18)), landMask));",
        "}"],
    # F366: the spaceship window's pointer is cleared when its screen closes (the original keeps it and a
    # computer player's spaceship used the freed window later)
    "1070:031F": ["mem_wr32(VA_g_spaceshipWindow, 0u);"],
    # FORUM-67: city names stay under their cities when the map starts above the world's top edge
    "1208:1E2A": ["if (arg_top < 0) { mem_wr16(FR_PTR(bp, -6), (uint16_t)(mem_rd16(FR_PTR(bp, -6)) + 32u * (uint32_t)(0 - (int32_t)arg_top))); }"],
}
