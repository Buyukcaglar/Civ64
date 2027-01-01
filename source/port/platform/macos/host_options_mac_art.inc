/*
 * host_options_mac_art.inc - the Options window's symbols and platform logos (included by host_options_mac.inc): the
 * drawing data of platform/win32/host_options_icons.inc, the same figures and numbers, drawn as vector paths
 * (NSBezierPath) in place of its oversampled coverage masks, so they are sharp at every backing scale.
 *
 * A symbol is strokes on a 48-unit square in one colour (opt_icon_strokes).  A platform logo is a stack of coloured
 * layers in its reference artwork's own pixels (opt_logo_layer): figures filled even-odd, letter strokes with flat
 * ends, a layer cut by a line where one interlaced letter passes over another (opt_logo_keep), a figure bitten out of
 * its own layer (the SNES buttons); a layer function draws layer n and gives 1, or 0 after the last.  The colours
 * follow opt_logo_color: on the dark window a dark colour is brightened to a legible luma with its hue kept, the
 * Windows flag's frame and tiles stay black, an unavailable logo is grey and faded.  Both draw in a flipped view
 * (y down, as the artwork's pixels).
 */

enum {
    OPT_SYM_IMAGE, OPT_SYM_MONITOR, OPT_SYM_SPEAKER, OPT_SYM_KEYBOARD, OPT_SYM_FOLDER, OPT_SYM_MUSIC_FOLDER,
    OPT_SYM_INFO, OPT_SYM_INFO_FILLED, OPT_SYM_CHECK_CIRCLE, OPT_SYM_CHEVRON_UP, OPT_SYM_CHEVRON_DOWN,
    OPT_SYM_RADIO_OFF, OPT_SYM_RADIO_ON, OPT_SYM_CHECKBOX_OFF, OPT_SYM_CHECKBOX_ON
};
/* the platforms, in host_options_icons.inc's order (OPT_ICON_PLATFORM_*) */
enum { OPT_LOGO_WINDOWS, OPT_LOGO_DOS, OPT_LOGO_AMIGA, OPT_LOGO_ATARI, OPT_LOGO_PC98, OPT_LOGO_SNES, OPT_LOGOS };

typedef struct OptPt {
    int x, y;
} OptPt;

#define OPT_ART_RGB(r, g, b) (((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
#define OPT_ART_INK 0x01000000u         /* a layer in the caller's ink: the original's black parts (the Atari Fuji) */
#define OPT_ART_BLACK 0x02000000u       /* black on either surface (the Windows flag's frame and tiles) */
#define OPT_ART_LUMA 96u                /* least luma of a logo colour on a dark surface */
#define OPT_ART_MUTED (170.0 / 255.0)   /* opacity of an unavailable (grey) logo */

/* ---- the symbols ---- */
static void art_poly(NSBezierPath *path, const OptPt *p, int n, int bezier)
{
    int i;
    [path moveToPoint:NSMakePoint(p[0].x, p[0].y)];
    if (bezier) {
        for (i = 1; i + 2 < n; i += 3) {
            [path curveToPoint:NSMakePoint(p[i + 2].x, p[i + 2].y)
                 controlPoint1:NSMakePoint(p[i].x, p[i].y)
                 controlPoint2:NSMakePoint(p[i + 1].x, p[i + 1].y)];
        }
    } else {
        for (i = 1; i < n; i++) {
            [path lineToPoint:NSMakePoint(p[i].x, p[i].y)];
        }
    }
}

static void art_oval(NSBezierPath *path, int left, int top, int right, int bottom)
{
    [path appendBezierPathWithOvalInRect:NSMakeRect(left, top, right - left, bottom - top)];
}

static void art_round(NSBezierPath *path, int left, int top, int right, int bottom, int radius)
{
    [path appendBezierPathWithRoundedRect:NSMakeRect(left, top, right - left, bottom - top)
                                  xRadius:radius
                                  yRadius:radius];
}

/* a symbol in the square box, in one colour (strokes 3 units wide with round ends, the music folder's 2) */
static void opt_art_symbol(int kind, NSRect box, NSColor *color)
{
    static const OptPt monitor_stem[] = {{24, 37}, {24, 44}};
    static const OptPt monitor_foot[] = {{16, 44}, {32, 44}};
    static const OptPt landscape[] = {{8, 35}, {20, 23}, {28, 31}, {34, 25}, {40, 33}};
    static const OptPt speaker[] = {{6, 19}, {15, 19}, {27, 8}, {27, 40}, {15, 29}, {6, 29}, {6, 19}};
    static const OptPt sound_inner[] = {{33, 16}, {39, 20}, {39, 28}, {33, 32}};
    static const OptPt sound_outer[] = {{39, 9}, {49, 17}, {49, 31}, {39, 39}};
    static const OptPt folder_rear[] = {{7, 39}, {7, 9}, {18, 9}, {23, 15}, {39, 15}, {39, 22}};
    static const OptPt folder_front[] = {{7, 39}, {14, 21}, {44, 21}, {37, 39}, {7, 39}};
    static const OptPt music_rear[] = {{5, 42}, {5, 8}, {7, 6}, {18, 6}, {23, 12}, {41, 12}, {43, 14}, {43, 18}};
    static const OptPt music_front[] = {{5, 42}, {13, 18}, {47, 18}, {42, 42}, {5, 42}};
    static const OptPt music_beam[] = {{23, 35}, {26, 25}, {37, 22}, {34, 33}};
    static const OptPt music_lower_beam[] = {{25, 29}, {36, 26}};
    static const OptPt check[] = {{13, 24}, {21, 32}, {36, 16}};
    static const OptPt chevron_up[] = {{13, 29}, {24, 18}, {35, 29}};
    static const OptPt chevron_down[] = {{13, 19}, {24, 30}, {35, 19}};
    static const OptPt info_stem[] = {{24, 22}, {24, 35}};
    NSGraphicsContext *g = NSGraphicsContext.currentContext;
    NSAffineTransform *t = [NSAffineTransform transform];
    NSBezierPath *line = [NSBezierPath bezierPath], *solid = [NSBezierPath bezierPath];
    int row, col;
    if (g == nil || box.size.width < 1.0 || color == nil) {
        return;
    }
    [g saveGraphicsState];
    [t translateXBy:box.origin.x yBy:box.origin.y];
    [t scaleBy:box.size.width / 48.0];
    [t concat];
    line.lineWidth = kind == OPT_SYM_MUSIC_FOLDER ? 2.0 : 3.0;
    line.lineCapStyle = NSLineCapStyleRound;
    line.lineJoinStyle = NSLineJoinStyleRound;
    [color set];
    switch (kind) {
    case OPT_SYM_IMAGE:
        art_round(line, 4, 6, 44, 42, 3);
        art_oval(line, 31, 12, 37, 18);
        art_poly(line, landscape, 5, 0);
        break;
    case OPT_SYM_MONITOR:
        art_round(line, 3, 7, 45, 37, 2);
        art_poly(line, monitor_stem, 2, 0);
        art_poly(line, monitor_foot, 2, 0);
        break;
    case OPT_SYM_SPEAKER:
        art_poly(line, speaker, 7, 0);
        art_poly(line, sound_inner, 4, 1);
        art_poly(line, sound_outer, 4, 1);
        break;
    case OPT_SYM_KEYBOARD:
        art_round(line, 3, 10, 45, 38, 3);
        for (row = 0; row < 3; row++) {
            for (col = 0; col < 6; col++) {
                OptPt key[2] = {{8 + col * 6, 16 + row * 6}, {10 + col * 6, 16 + row * 6}};
                if (row == 2 && col > 0 && col < 5) {
                    continue;
                }
                art_poly(line, key, 2, 0);
            }
        }
        {
            static const OptPt space[] = {{15, 29}, {33, 29}};
            art_poly(line, space, 2, 0);
        }
        break;
    case OPT_SYM_FOLDER:
        art_poly(line, folder_rear, 6, 0);
        art_poly(line, folder_front, 5, 0);
        break;
    case OPT_SYM_MUSIC_FOLDER:
        /* a deep open flap and double-beamed notes with hollow heads, distinct from the path field's folder */
        art_poly(line, music_rear, 8, 0);
        art_poly(line, music_front, 5, 0);
        art_poly(line, music_beam, 4, 0);
        art_poly(line, music_lower_beam, 2, 0);
        art_oval(line, 18, 33, 24, 38);
        art_oval(line, 29, 31, 35, 36);
        break;
    case OPT_SYM_INFO:
        art_oval(line, 3, 3, 45, 45);
        art_poly(line, info_stem, 2, 0);
        art_oval(line, 22, 13, 26, 17);
        art_oval(solid, 22, 13, 26, 17);
        break;
    case OPT_SYM_INFO_FILLED: {
        /* the letter is a transparent knockout: it shows the caller's panel, not a fixed colour */
        NSBezierPath *letter = [NSBezierPath bezierPath], *dot = [NSBezierPath bezierPath];
        CGContextRef cg = g.CGContext;
        CGContextBeginTransparencyLayer(cg, NULL);
        art_oval(solid, 3, 3, 45, 45);
        [solid fill];
        solid.lineWidth = 3.0;
        [solid stroke];
        [solid removeAllPoints];
        g.compositingOperation = NSCompositingOperationDestinationOut;
        letter.lineWidth = 4.0;
        letter.lineCapStyle = NSLineCapStyleRound;
        art_poly(letter, info_stem, 2, 0);
        [letter stroke];
        art_oval(dot, 20, 11, 28, 19);
        [dot fill];
        CGContextEndTransparencyLayer(cg);
        break;
    }
    case OPT_SYM_CHECK_CIRCLE:
        art_oval(line, 3, 3, 45, 45);
        art_poly(line, check, 3, 0);
        break;
    case OPT_SYM_CHEVRON_UP:
        art_poly(line, chevron_up, 3, 0);
        break;
    case OPT_SYM_CHEVRON_DOWN:
        art_poly(line, chevron_down, 3, 0);
        break;
    case OPT_SYM_RADIO_OFF:
    case OPT_SYM_RADIO_ON:
        art_oval(line, 3, 3, 45, 45);
        if (kind == OPT_SYM_RADIO_ON) {
            art_oval(solid, 14, 14, 34, 34);
        }
        break;
    case OPT_SYM_CHECKBOX_OFF:
    case OPT_SYM_CHECKBOX_ON:
        /* square, its corners only softened */
        art_round(line, 3, 3, 45, 45, 1);
        if (kind == OPT_SYM_CHECKBOX_ON) {
            art_poly(line, check, 3, 0);
        }
        break;
    default:
        break;
    }
    if (!solid.empty) {
        [solid fill];
    }
    if (!line.empty) {
        [line stroke];
    }
    [g restoreGraphicsState];
}

/* ---- the platform logos ---- */
typedef struct OptArtFrame {
    int left, top, right, bottom;
} OptArtFrame;

/* the part of each reference artwork shown, in its pixels; under 40 layout units Atari keeps its Fuji alone */
static OptArtFrame art_frame(int kind, CGFloat size)
{
    static const OptArtFrame frames[] = {
        {0, -6, 2000, 1650},                                     /* Windows 3.1 */
        {-4, -4, 1599, 2004},                                    /* MS-DOS */
        {-4, 129, 1604, 1370},                                   /* Amiga */
        {0, 30, 1589, 1834},  {80, 30, 1551, 1220},              /* Atari: wordmark, Fuji alone */
        {18, 108, 470, 376},                                     /* NEC PC-98 */
        {-4, -4, 2004, 1438}                                     /* SNES */
    };
    switch (kind) {
    case OPT_LOGO_WINDOWS: return frames[0];
    case OPT_LOGO_DOS: return frames[1];
    case OPT_LOGO_AMIGA: return frames[2];
    case OPT_LOGO_ATARI: return frames[size >= 40.0 ? 3 : 4];
    case OPT_LOGO_PC98: return frames[5];
    default: return frames[6];
    }
}

static unsigned art_luma(unsigned r, unsigned g, unsigned b)
{
    return (299u * r + 587u * g + 114u * b + 500u) / 1000u;
}

/* a layer's colour on the caller's surface (opt_logo_color); ink: the colour of the black parts, 0x00RRGGBB */
static NSColor *art_color(uint32_t color, uint32_t ink, int muted)
{
    unsigned r, g, b, top, luma;
    unsigned ink_luma = art_luma((ink >> 16) & 255u, (ink >> 8) & 255u, ink & 255u);
    int black = color == OPT_ART_BLACK;
    if (color == OPT_ART_INK) color = ink;
    if (black) color = 0u;
    r = (color >> 16) & 255u;
    g = (color >> 8) & 255u;
    b = color & 255u;
    luma = art_luma(r, g, b);
    if (!black && color != ink && ink_luma >= 128u && luma < OPT_ART_LUMA) {
        top = r > g ? r : g;
        if (b > top) top = b;
        if (luma > 0u && top * OPT_ART_LUMA <= 255u * luma) {
            r = r * OPT_ART_LUMA / luma;
            g = g * OPT_ART_LUMA / luma;
            b = b * OPT_ART_LUMA / luma;
        } else {
            if (top > 0u) {
                r = r * 255u / top;
                g = g * 255u / top;
                b = b * 255u / top;
            }
            luma = art_luma(r, g, b);
            if (luma < OPT_ART_LUMA) {         /* rounding can already reach it: no unsigned wrap */
                r += (255u - r) * (OPT_ART_LUMA - luma) / (255u - luma);
                g += (255u - g) * (OPT_ART_LUMA - luma) / (255u - luma);
                b += (255u - b) * (OPT_ART_LUMA - luma) / (255u - luma);
            }
        }
        luma = art_luma(r, g, b);
    }
    if (muted) r = g = b = (luma + ink_luma + 1u) / 2u;
    return [NSColor colorWithSRGBRed:r / 255.0 green:g / 255.0 blue:b / 255.0 alpha:1.0];
}

/* the logo being drawn: the ink of its black parts and whether it is greyed; a layer sets its own colour */
static uint32_t g_art_ink;
static int g_art_muted;
static void art_set(uint32_t color)
{
    [art_color(color, g_art_ink, g_art_muted) set];
}

static NSPoint art_pt(OptPt p)
{
    return NSMakePoint(p.x, p.y);
}

/* figures in reference pixels.  ops: M move, L line, C cubic (three points), E ellipse (two box corners), Z close;
 * an open figure closes itself */
static void art_shape(NSBezierPath *path, const char *ops, const OptPt *p)
{
    int open = 0;
    for (; *ops != '\0'; ops++) {
        switch (*ops) {
        case 'M':
            if (open) [path closePath];
            [path moveToPoint:art_pt(*p++)];
            open = 1;
            break;
        case 'L':
            [path lineToPoint:art_pt(*p++)];
            break;
        case 'C':
            [path curveToPoint:art_pt(p[2]) controlPoint1:art_pt(p[0]) controlPoint2:art_pt(p[1])];
            p += 3;
            break;
        case 'E':
            if (open) [path closePath];
            open = 0;
            [path appendBezierPathWithOvalInRect:NSMakeRect(p[0].x, p[0].y, p[1].x - p[0].x, p[1].y - p[0].y)];
            p += 2;
            break;
        case 'Z':
            if (open) [path closePath];
            open = 0;
            break;
        default:
            break;
        }
    }
    if (open) [path closePath];
}

/* the figures collected in path filled even-odd, the path emptied for the next fill */
static void art_fill(NSBezierPath *path)
{
    path.windingRule = NSWindingRuleEvenOdd;
    [path fill];
    [path removeAllPoints];
}

/* a uniform letter stroke with flat ends along cubic segments (1 + 3n points) */
static void art_stroke(const OptPt *p, int count, CGFloat width)
{
    NSBezierPath *s = [NSBezierPath bezierPath];
    art_poly(s, p, count, 1);
    s.lineWidth = width;
    s.lineCapStyle = NSLineCapStyleButt;
    s.lineJoinStyle = NSLineJoinStyleRound;
    [s stroke];
}

/* keeps what is drawn next on the clockwise side of the directed line a->b (y down); within a saved graphics state */
static void art_keep(int ax, int ay, int bx, int by)
{
    CGFloat dx = bx - ax, dy = by - ay, len = sqrt(dx * dx + dy * dy), big = 100000.0;
    NSBezierPath *half = [NSBezierPath bezierPath];
    if (len <= 0.0) {
        return;
    }
    dx /= len;
    dy /= len;
    [half moveToPoint:NSMakePoint(ax - big * dx, ay - big * dy)];
    [half lineToPoint:NSMakePoint(ax + big * dx, ay + big * dy)];
    [half lineToPoint:NSMakePoint(ax + big * dx - big * dy, ay + big * dy + big * dx)];
    [half lineToPoint:NSMakePoint(ax - big * dx - big * dy, ay - big * dy + big * dx)];
    [half closePath];
    [half addClip];
}

/* Windows 3.1: the waving flag's four panes and the tile columns trailing it; the frame and tiles black */
static int art_windows(int n)
{
    static const OptPt flag[] = {{1060, 114},  {1373, -38},  {1687, -38},  {2000, 114},
                                 {2000, 1516}, {1687, 1364}, {1373, 1364}, {1060, 1516}};
    static const OptPt panes[4][8] = {
        {{1060, 288}, {1168, 240}, {1277, 210}, {1385, 198}, {1385, 655}, {1277, 667}, {1168, 697}, {1060, 745}},
        {{1502, 192}, {1610, 193}, {1718, 212}, {1826, 249}, {1826, 706}, {1718, 669}, {1610, 650}, {1502, 649}},
        {{1060, 864}, {1168, 816}, {1277, 786}, {1385, 774}, {1385, 1231}, {1277, 1243}, {1168, 1273}, {1060, 1321}},
        {{1502, 768}, {1610, 769}, {1718, 788}, {1826, 825}, {1826, 1282}, {1718, 1245}, {1610, 1226}, {1502, 1225}}};
    /* tile columns: left, right, top at the left edge, height, row pitch in tenths.  Rows: black, red, red, black,
     * blue, blue, black; the column beside the flag is all black.  Tiles rise 0.515 to the right. */
    static const int columns[6][5] = {{0, 68, 154, 76, 2017},    {146, 233, 211, 96, 2017},  {303, 418, 270, 114, 2017},
                                      {464, 609, 274, 141, 2017}, {645, 809, 277, 156, 2017}, {848, 1024, 215, 173, 2050}};
    static const int rows[7] = {0, 1, 1, 0, 3, 3, 0};
    static const uint32_t colors[] = {OPT_ART_BLACK, OPT_ART_RGB(255, 0, 0), OPT_ART_RGB(0, 130, 0),
                                      OPT_ART_RGB(0, 0, 255), OPT_ART_RGB(255, 255, 0)};
    NSBezierPath *path = [NSBezierPath bezierPath];
    int c, r;
    if (n < 0 || n > 4) {
        return 0;
    }
    art_set(colors[n]);
    art_shape(path, "MCLCZ", n == 0 ? flag : panes[n - 1]);
    for (c = 0; c < 6; c++) {
        for (r = 0; r < 7; r++) {
            const int *k = columns[c];
            int top = k[2] + r * k[4] / 10, drop = (k[1] - k[0]) * 515 / 1000;
            OptPt tile[4] = {{k[0], top}, {k[1], top - drop}, {k[1], top - drop + k[3]}, {k[0], top + k[3]}};
            if ((c == 5 ? 0 : rows[r]) == n) art_shape(path, "MLLLZ", tile);
        }
    }
    art_fill(path);
    return 1;
}

/* MS-DOS: an indigo MS over a red D, purple O and yellow S that interlace; the last two layers lay the D and the O
 * back over their crossings */
static int art_dos(int n)
{
    static const OptPt m[] = {{1, 19},    {275, 19},  {412, 598}, {549, 19},  {823, 19},  {823, 979}, {637, 979},
                              {637, 418}, {505, 979}, {319, 979}, {188, 420}, {188, 979}, {1, 979}};
    static const OptPt s_top[] = {{1466, 309}, {1466, 170}, {1360, 89},  {1213, 89},  {1060, 89},  {965, 150}, {965, 280},
                                  {965, 420},  {1110, 450}, {1230, 490}, {1350, 530}, {1493, 560}, {1493, 700},
                                  {1493, 840}, {1380, 901}, {1213, 901}, {1040, 901}, {958, 820},  {958, 681}};
    static const OptPt d[] = {{0, 1043},   {420, 1043}, {623, 1043}, {787, 1252}, {787, 1510}, {787, 1768},
                              {623, 1978}, {420, 1978}, {0, 1978},   {186, 1225}, {420, 1225}, {545, 1225},
                              {613, 1325}, {613, 1510}, {613, 1695}, {545, 1795}, {420, 1795}, {186, 1795}};
    static const OptPt o[] = {{362, 1020}, {1291, 1989}, {545, 1193}, {1109, 1836}};
    static const OptPt s_bottom[] = {{1462, 1327}, {1462, 1200}, {1350, 1118}, {1210, 1118}, {1040, 1118},
                                     {932, 1190},  {932, 1300},  {932, 1440},  {1100, 1470}, {1230, 1510},
                                     {1380, 1555}, {1494, 1600}, {1494, 1740}, {1494, 1880}, {1380, 1907},
                                     {1213, 1907}, {1040, 1907}, {918, 1830},  {918, 1682}};
    NSBezierPath *path = [NSBezierPath bezierPath];
    switch (n) {
    case 0:
        art_set(OPT_ART_RGB(32, 0, 128));
        art_shape(path, "MLLLLLLLLLLLLZ", m);
        art_fill(path);
        art_stroke(s_top, 19, 190.0);
        return 1;
    case 1:
    case 4:
        art_set(OPT_ART_RGB(170, 0, 0));
        if (n == 4) art_keep(650, 1240, 704, 1180);
        art_shape(path, "MLCCLZMLCCLZ", d);
        art_fill(path);
        return 1;
    case 2:
    case 5:
        art_set(OPT_ART_RGB(128, 0, 128));
        if (n == 5) {
            art_keep(1040, 2000, 1040, 0);
            art_keep(0, 1330, 2000, 1330);
            art_keep(2000, 1770, 0, 1770);
        }
        art_shape(path, "EE", o);
        art_fill(path);
        return 1;
    case 3:
        art_set(OPT_ART_RGB(255, 204, 0));
        art_stroke(s_bottom, 19, 180.0);
        return 1;
    default:
        return 0;
    }
}

/* Amiga: the double check, banded across.  A band is drawn to its stroke's foot and the next band covers the rest,
 * so bands meet without seams. */
static int art_amiga(int n)
{
    static const uint32_t colors[] = {OPT_ART_RGB(0, 116, 192),  OPT_ART_RGB(0, 130, 143),  OPT_ART_RGB(35, 127, 44),
                                      OPT_ART_RGB(219, 64, 0),   OPT_ART_RGB(242, 107, 0),  OPT_ART_RGB(254, 143, 0),
                                      OPT_ART_RGB(254, 160, 0),  OPT_ART_RGB(252, 193, 0),  OPT_ART_RGB(253, 217, 15)};
    static const int tops[] = {866, 1033, 1200, 133, 333, 533, 733, 933, 1133};
    NSBezierPath *path = [NSBezierPath bezierPath];
    int s;
    if (n < 0 || n > 8) {
        return 0;
    }
    art_set(colors[n]);
    for (s = 0; s < 2; s++) {
        /* the short strokes lean right going down, the long ones left */
        int x = n < 3 ? s * 200 + (tops[n] - 866) * 735 / 1000 : 369 + s * 200 + (1366 - tops[n]) * 7024 / 10000;
        int foot = n < 3 ? s * 200 + 367 : 369 + s * 200;
        OptPt band[4] = {{x, tops[n]}, {x + 165, tops[n]}, {foot + 165, 1366}, {foot, 1366}};
        art_shape(path, "MLLLZ", band);
    }
    art_fill(path);
    return 1;
}

/* Atari: the Fuji in the caller's ink and, in the taller frame, the blue wordmark */
static int art_atari(int n, int wordmark)
{
    static const OptPt bar[] = {{732, 41}, {899, 41}, {899, 1191}, {732, 1191}};
    static const OptPt prong[] = {{612, 41},  {699, 41},   {699, 541},  {688, 725}, {600, 875},
                                  {500, 1045}, {371, 1153}, {91, 1209},  {91, 1031}, {271, 986},
                                  {467, 850},  {523, 700},  {565, 590},  {614, 300}, {612, 41}};
    static const OptPt a[] = {{15, 1823},  {140, 1400}, {158, 1340}, {180, 1296}, {218, 1296}, {256, 1296},
                              {279, 1340}, {297, 1400}, {426, 1823}, {342, 1823}, {301, 1690}, {136, 1690},
                              {95, 1823},  {218, 1415}, {278, 1615}, {158, 1615}};
    static const OptPt t[] = {{369, 1296}, {680, 1296}, {680, 1371}, {566, 1371},
                              {566, 1823}, {486, 1823}, {486, 1371}, {369, 1371}};
    static const OptPt r_stem[] = {{1096, 1296}, {1175, 1296}, {1175, 1823}, {1096, 1823}};
    /* top bar, bowl, the knot where it turns into the leg (a round join), leg */
    static const OptPt r_bowl[] = {{1136, 1334}, {1180, 1334}, {1225, 1334}, {1270, 1334}, {1335, 1334},
                                   {1370, 1380}, {1370, 1440}, {1370, 1500}, {1320, 1550}, {1250, 1585},
                                   {1280, 1650}, {1320, 1730}, {1393, 1823}};
    static const OptPt i_stem[] = {{1492, 1296}, {1571, 1296}, {1571, 1823}, {1492, 1823}};
    NSBezierPath *path = [NSBezierPath bezierPath];
    OptPt copy[16];
    int i;
    if (n == 0) {
        art_set(OPT_ART_INK);
        art_shape(path, "MLLLZ", bar);
        art_shape(path, "MLCCLCCZ", prong);
        for (i = 0; i < 15; i++) {
            copy[i].x = 1631 - prong[i].x;
            copy[i].y = prong[i].y;
        }
        art_shape(path, "MLCCLCCZ", copy);
        art_fill(path);
        return 1;
    }
    if (n != 1 || !wordmark) {
        return 0;
    }
    art_set(OPT_ART_RGB(0, 138, 188));
    art_shape(path, "MLCCLLLLLZMLLZ", a);
    for (i = 0; i < 16; i++) {
        copy[i].x = a[i].x + 621;
        copy[i].y = a[i].y;
    }
    art_shape(path, "MLCCLLLLLZMLLZ", copy);
    art_shape(path, "MLLLLLLLZ", t);
    art_shape(path, "MLLLZ", r_stem);
    art_shape(path, "MLLLZ", i_stem);
    art_fill(path);
    art_stroke(r_bowl, 13, 78.0);
    return 1;
}

/* NEC PC-98: the red italic NEC over PC-98, lettered in Atari's blue; overlapping figures fill separately */
static int art_pc98(int n)
{
    static const OptPt nec_n[] = {{46, 116}, {80, 153}, {90, 116}, {92, 114}, {106, 124}, {97, 125}, {80, 188},
                                  {42, 146}, {37, 174}, {45, 180}, {28, 188}, {36, 137},  {30, 133}};
    static const OptPt nec_e[] = {{110, 117}, {169, 117}, {166, 128}, {162, 135}, {159, 123}, {134, 123}, {129, 147},
                                  {143, 147}, {149, 140}, {146, 164}, {141, 153}, {127, 153}, {124, 181}, {145, 181},
                                  {157, 165}, {155, 187}, {93, 187},  {103, 181}, {115, 125}};
    static const OptPt nec_c[] = {{224, 115}, {230, 131}, {218, 134}, {213, 124}, {200, 126}, {192, 131}, {187, 140},
                                  {185, 150}, {187, 160}, {192, 166}, {204, 168}, {215, 166}, {223, 160}, {228, 158},
                                  {220, 172}, {214, 182}, {205, 188}, {190, 188}, {178, 180}, {172, 170}, {170, 155},
                                  {172, 143}, {178, 133}, {187, 124}, {197, 118}, {210, 115}};
    static const OptPt p_stem[] = {{26, 224}, {62, 224}, {62, 367}, {26, 367}};
    static const OptPt p_bowl[] = {{44, 239},  {60, 239},  {70, 239}, {84, 239}, {98, 239}, {105, 253}, {105, 270},
                                   {105, 288}, {98, 301},  {84, 301}, {78, 301}, {72, 301}, {67, 301}};
    static const OptPt c[] = {{211, 240}, {165, 240}, {142, 262}, {142, 296}, {142, 330}, {165, 354}, {211, 354}};
    static const OptPt dash[] = {{214, 283}, {259, 283}, {259, 305}, {214, 305}};
    static const OptPt nine_ring[] = {{268, 224}, {362, 314}, {298, 255}, {333, 285}};
    static const OptPt nine_tail[] = {{334, 270}, {362, 270}, {325, 368}, {292, 368}};
    static const OptPt eight_top[] = {{371, 224}, {461, 306}, {403, 253}, {429, 282}};
    static const OptPt eight_bottom[] = {{366, 288}, {462, 371}, {399, 308}, {430, 343}};
    NSBezierPath *path = [NSBezierPath bezierPath];
    if (n == 0) {
        art_set(OPT_ART_RGB(255, 20, 5));
        art_shape(path, "MLLLLLLLLLLLLZ", nec_n);
        art_fill(path);
        art_shape(path, "MLLLLLLLLLLLLLLLLLLZ", nec_e);
        art_fill(path);
        art_shape(path, "MLLLLLLLLLLLLLLLLLLLLLLLLLZ", nec_c);
        art_fill(path);
        return 1;
    }
    if (n != 1) {
        return 0;
    }
    art_set(OPT_ART_RGB(0, 138, 188));
    art_shape(path, "MLLLZ", p_stem);
    art_shape(path, "MLLLZ", dash);
    art_shape(path, "EE", nine_ring);
    art_fill(path);
    art_shape(path, "MLLLZ", nine_tail);
    art_fill(path);
    art_shape(path, "EE", eight_top);
    art_fill(path);
    art_shape(path, "EE", eight_bottom);
    art_fill(path);
    art_stroke(p_bowl, 13, 30.0);
    art_stroke(c, 7, 31.0);
    return 1;
}

/* SNES: the four button shapes; the blue and red ones are bitten by a circle of their own size */
static int art_snes(int n)
{
    static const OptPt shapes[4][2] = {{{515, -1}, {1271, 755}},
                                       {{1262, 394}, {2000, 1132}},
                                       {{0, 646}, {797, 1049}},
                                       {{737, 1010}, {1575, 1433}}};
    static const OptPt bites[2][2] = {{{152, 373}, {908, 1129}}, {{908, 759}, {1646, 1497}}};
    static const uint32_t colors[] = {OPT_ART_RGB(10, 18, 255), OPT_ART_RGB(251, 15, 25), OPT_ART_RGB(44, 211, 36),
                                      OPT_ART_RGB(248, 250, 26)};
    NSBezierPath *path = [NSBezierPath bezierPath];
    if (n < 0 || n > 3) {
        return 0;
    }
    art_set(colors[n]);
    if (n < 2) {
        /* the bite: everything but its circle is kept */
        NSBezierPath *outside = [NSBezierPath bezierPathWithRect:NSMakeRect(-10000, -10000, 30000, 30000)];
        art_shape(outside, "E", bites[n]);
        outside.windingRule = NSWindingRuleEvenOdd;
        [outside addClip];
    }
    art_shape(path, "E", shapes[n]);
    art_fill(path);
    return 1;
}

/* a platform logo, its proportions kept, the largest that fits, centred in area.  ink: the colour of its black parts
 * (0x00RRGGBB); muted: grey and faded (an unavailable choice); unit: the points of one layout unit (the frame chosen
 * follows the logo's height in layout units, as the Windows dialog's follows its pixels at 96 dpi) */
static void opt_art_logo(int kind, NSRect area, uint32_t ink, int muted, CGFloat unit)
{
    NSGraphicsContext *g = NSGraphicsContext.currentContext;
    OptArtFrame f;
    CGFloat w = area.size.width, h = area.size.height, fw, fh;
    int pass, n, more;
    if (g == nil || kind < 0 || kind >= OPT_LOGOS || w < 2.0 || h < 2.0 || unit <= 0.0) {
        return;
    }
    for (pass = 0; pass < 3; pass++) {
        f = art_frame(kind, h / unit);
        fw = f.right - f.left;
        fh = f.bottom - f.top;
        if (h * fw / fh <= w + 0.001) break;
        h = w * fh / fw;
    }
    f = art_frame(kind, h / unit);
    fw = f.right - f.left;
    fh = f.bottom - f.top;
    w = h * fw / fh;
    [g saveGraphicsState];
    {
        NSAffineTransform *t = [NSAffineTransform transform];
        [t translateXBy:area.origin.x + (area.size.width - w) / 2.0 yBy:area.origin.y + (area.size.height - h) / 2.0];
        [t scaleBy:h / fh];
        [t translateXBy:-f.left yBy:-f.top];
        [t concat];
    }
    NSRectClip(NSMakeRect(f.left, f.top, fw, fh));
    if (muted) {
        CGContextSetAlpha(g.CGContext, OPT_ART_MUTED);
        CGContextBeginTransparencyLayer(g.CGContext, NULL);
    }
    g_art_ink = ink;
    g_art_muted = muted != 0;
    for (n = 0, more = 1; more; n++) {
        [g saveGraphicsState];                 /* a layer's own clip (art_keep, a bite) ends with it */
        switch (kind) {
        case OPT_LOGO_WINDOWS: more = art_windows(n); break;
        case OPT_LOGO_DOS: more = art_dos(n); break;
        case OPT_LOGO_AMIGA: more = art_amiga(n); break;
        case OPT_LOGO_ATARI: more = art_atari(n, f.bottom >= 1800); break;
        case OPT_LOGO_PC98: more = art_pc98(n); break;
        default: more = art_snes(n); break;
        }
        [g restoreGraphicsState];
    }
    if (muted) {
        CGContextEndTransparencyLayer(g.CGContext);
    }
    [g restoreGraphicsState];
}
