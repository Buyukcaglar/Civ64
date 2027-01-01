"""Extract complete specialized draw functions, leaving resource/raster code real.

Observer lifecycle and state publication are controlled by the C fixture. This
is bounded draw/placement evidence, not a whole-game or original comparison.
"""
from pathlib import Path
import sys

port = Path(__file__).resolve().parents[2]
dest = Path(sys.argv[1])
source = Path(sys.argv[2]) if len(sys.argv) > 2 else port / "present"
if dest.exists():
    raise SystemExit("Refusing to overwrite existing extraction directory")
dest.mkdir(parents=True)

def block(text, start):
    end = text.index("{", start) + 1
    depth = 1
    while depth:
        depth += (text[end] == "{") - (text[end] == "}")
        end += 1
    return text[start:end]

parts = {
    "dialog": ["static int word(", "static const AmigaImage *science_portrait(", "int pamiga_dialog_draw("],
    "production": ["static int active(", "int pamiga_production_draw("],
    "diplomacy": ["static void copy(", "static int redraw("],
    "ending": ["static uint32_t fp(", "static int str(", "static void copy(", "static int image(",
               "static void fill(", "static void text(", "static void wrapped(", "static void begin(",
               "static void newspaper(", "static void news_prompt("],
    "aerial": ["static void message("],
}
for name, functions in parts.items():
    text = (source / ("pamiga_" + name + ".c")).read_text()
    result = '#include "pamiga_profile.h"\n#include "pamiga_place.h"\n'
    if name == "dialog": result += "enum { RESEARCH=1,BUY,SELL,LAUNCH };\n"
    if name == "diplomacy": result += "enum { QUESTION=1,SPEECH };\n"
    if name == "ending": result += "enum {NONE,NEWS,ARRIVAL,DESTROYED,REPLAY,CONQUEST,ABOUT};\n"
    start = text.index("static struct {")
    end = text.index("} g;", start) + 4
    result += text[start:end] + "\n"
    for signature in functions:
        if signature == "static int redraw(" and signature not in text:
            signature = "static void redraw("
        result += block(text, text.index(signature)) + "\n"
    if name == "ending":
        start = text.index("if(k==NEWS)")
        body = block(text, start)
        result += 'static void fixture_news_start(PamigaEnding *e,const ObsProbe *p,const PamigaCanvas *background) {\n'
        result += 'begin(e,NEWS,background);\n' + body[body.index("{")+1:-1] + '\n}\n'
    (dest / (name + ".inc")).write_text(result)
