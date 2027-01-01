"""Extract the exact presentation clock policy for the bounded clock fixture.

The complete native clock bridges are linked separately. This avoids linking
the game/host/renderer graph just to exercise its selected-clock policy.
"""
from pathlib import Path
import sys

port = Path(__file__).resolve().parents[2]
source = (port / "present/present.c").read_text()
result = ('#include "host.h"\n#include "present.h"\n'
          'static int g_tick_clock;\nstatic uint32_t g_tick_period;\n'
          'static uint64_t g_tick_last;\n')
for signature in ("void present_set_tick_clock(", "void present_get_tick_clock(",
                  "uint64_t present_animation_time("):
    start = source.index(signature)
    end = source.index("{", start) + 1
    depth = 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    result += source[start:end] + "\n"
Path(sys.argv[1]).write_text(result)
