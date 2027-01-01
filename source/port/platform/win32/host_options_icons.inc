/* Settings interface symbols and the platform logos.
 *
 * A small 4x grayscale coverage mask is box-filtered into a premultiplied
 * bitmap. This gives the thin rounded strokes in the approved design without
 * font glyphs, device-dependent one-pixel diagonals or another UI framework.
 * A symbol is one caller colour. A platform logo is a stack of coloured
 * coverage layers traced from the original mark in its reference artwork's
 * own pixels (opt_logo_layer); shapes fill even-odd in software, since GDI
 * paths and polygons are not on the Windows 7 import list.
 * The caller owns the bounded cache and releases it when the dialog closes. */
#pragma comment(lib, "msimg32.lib")

enum {
    OPT_ICON_IMAGE, OPT_ICON_MONITOR, OPT_ICON_SPEAKER, OPT_ICON_KEYBOARD,
    OPT_ICON_FOLDER, OPT_ICON_MUSIC_FOLDER, OPT_ICON_INFO, OPT_ICON_INFO_FILLED,
    OPT_ICON_CHECK_CIRCLE, OPT_ICON_CHEVRON_UP, OPT_ICON_CHEVRON_DOWN,
    OPT_ICON_RADIO_OFF, OPT_ICON_RADIO_ON,
    OPT_ICON_CHECKBOX_OFF, OPT_ICON_CHECKBOX_ON,
    /* Drawn after the original marks, in their colours: the Windows 3.1 flag,
       MS-DOS, the Amiga check, the Atari Fuji, NEC PC-98, the SNES buttons.
       Order: the platforms. */
    OPT_ICON_PLATFORM_WINDOWS, OPT_ICON_PLATFORM_DOS, OPT_ICON_PLATFORM_AMIGA,
    OPT_ICON_PLATFORM_ATARI, OPT_ICON_PLATFORM_PC98, OPT_ICON_PLATFORM_SNES,
    OPT_ICON_PLATFORM_MODERN,   /* MODERN-03c: no platform; a gold four-point star over a blue diamond */
    OPT_ICON_COUNT
};
#define OPT_ICON_CACHE_SIZE 64
#define OPT_ICON_OVERSAMPLE 4
/* A logo layer coloured OPT_ICON_INK takes the caller's colour: the original's
   black parts, which then read on the dark dialog too (the Atari Fuji). One
   coloured OPT_LOGO_BLACK stays black on either surface (the Windows flag's
   frame and tiles, as the user directed on 2026-10-29). */
#define OPT_ICON_INK 0x01000000u
#define OPT_LOGO_BLACK 0x02000000u
#define OPT_LOGO_LUMA 96u        /* least luma of a logo colour on a dark surface */
#define OPT_LOGO_MUTED 170u      /* opacity of an unavailable (grey) logo, of 255 */
#define OPT_LOGO_EDGES 1024

typedef struct OptionsIconEntry {
    HBITMAP bitmap;
    COLORREF color;
    int kind, width, size, muted;
} OptionsIconEntry;

typedef struct OptionsIconCache {
    OptionsIconEntry entries[OPT_ICON_CACHE_SIZE];
    unsigned next;
} OptionsIconCache;

static void opt_icons_release(OptionsIconCache *cache)
{
    unsigned i;
    if(cache == NULL)return;
    for(i = 0; i < OPT_ICON_CACHE_SIZE; i++) {
        if(cache->entries[i].bitmap != NULL)(void)DeleteObject(cache->entries[i].bitmap);
    }
    memset(cache, 0, sizeof *cache);
}

/* Geometry uses a 48-unit square: two units are one design pixel at24px. */
static int opt_icon_coord(int value, int extent)
{
    return MulDiv(value, extent, 48);
}

static void opt_icon_path(HDC dc, int extent, const POINT *points, int count, int bezier)
{
    POINT scaled[16];
    int i;
    if(count < 2 || count > 16)return;
    for(i = 0; i < count; i++) {
        scaled[i].x = opt_icon_coord(points[i].x, extent);
        scaled[i].y = opt_icon_coord(points[i].y, extent);
    }
    if(bezier)(void)PolyBezier(dc, scaled, (DWORD)count);
    else (void)Polyline(dc, scaled, count);
}

static void opt_icon_ellipse(HDC dc, int extent, int left, int top, int right, int bottom)
{
    (void)Ellipse(dc, opt_icon_coord(left, extent), opt_icon_coord(top, extent),
                  opt_icon_coord(right, extent), opt_icon_coord(bottom, extent));
}

static void opt_icon_round(HDC dc, int extent, int left, int top, int right, int bottom, int radius)
{
    (void)RoundRect(dc, opt_icon_coord(left, extent), opt_icon_coord(top, extent),
                    opt_icon_coord(right, extent), opt_icon_coord(bottom, extent),
                    opt_icon_coord(radius * 2, extent), opt_icon_coord(radius * 2, extent));
}

static void opt_icon_strokes(HDC dc, int extent, int kind)
{
    static const POINT monitor_stem[] = {{24,37},{24,44}};
    static const POINT monitor_foot[] = {{16,44},{32,44}};
    static const POINT landscape[] = {{8,35},{20,23},{28,31},{34,25},{40,33}};
    static const POINT speaker[] = {{6,19},{15,19},{27,8},{27,40},{15,29},{6,29},{6,19}};
    static const POINT sound_inner[] = {{33,16},{39,20},{39,28},{33,32}};
    static const POINT sound_outer[] = {{39,9},{49,17},{49,31},{39,39}};
    static const POINT folder_rear[] = {{7,39},{7,9},{18,9},{23,15},{39,15},{39,22}};
    static const POINT folder_front[] = {{7,39},{14,21},{44,21},{37,39},{7,39}};
    static const POINT music_folder_rear[] = {{5,42},{5,8},{7,6},{18,6},{23,12},{41,12},{43,14},{43,18}};
    static const POINT music_folder_front[] = {{5,42},{13,18},{47,18},{42,42},{5,42}};
    static const POINT music_beam[] = {{23,35},{26,25},{37,22},{34,33}};
    static const POINT music_lower_beam[] = {{25,29},{36,26}};
    static const POINT check[] = {{13,24},{21,32},{36,16}};
    static const POINT chevron_up[] = {{13,29},{24,18},{35,29}};
    static const POINT chevron_down[] = {{13,19},{24,30},{35,19}};
    static const POINT info_stem[] = {{24,22},{24,35}};
    HGDIOBJ old_brush,old_pen;
    int row,col;
    switch(kind) {
    case OPT_ICON_IMAGE:
        opt_icon_round(dc,extent,4,6,44,42,3);
        opt_icon_ellipse(dc,extent,31,12,37,18);
        opt_icon_path(dc,extent,landscape,5,0);
        break;
    case OPT_ICON_MONITOR:
        opt_icon_round(dc,extent,3,7,45,37,2);
        opt_icon_path(dc,extent,monitor_stem,2,0);
        opt_icon_path(dc,extent,monitor_foot,2,0);
        break;
    case OPT_ICON_SPEAKER:
        opt_icon_path(dc,extent,speaker,7,0);
        opt_icon_path(dc,extent,sound_inner,4,1);
        opt_icon_path(dc,extent,sound_outer,4,1);
        break;
    case OPT_ICON_KEYBOARD:
        opt_icon_round(dc,extent,3,10,45,38,3);
        for(row = 0; row < 3; row++)for(col = 0; col < 6; col++) {
            POINT key[2] = {{8 + col * 6,16 + row * 6},{10 + col * 6,16 + row * 6}};
            if(row == 2 && col > 0 && col < 5)continue;
            opt_icon_path(dc,extent,key,2,0);
        }
        {static const POINT space[] = {{15,29},{33,29}};opt_icon_path(dc,extent,space,2,0);}
        break;
    case OPT_ICON_FOLDER:
        opt_icon_path(dc,extent,folder_rear,6,0);
        opt_icon_path(dc,extent,folder_front,5,0);
        break;
    case OPT_ICON_MUSIC_FOLDER:
        /* The reference has a deep open flap and double-beamed notes with
           hollow heads, distinct from the compact path-field folder. */
        opt_icon_path(dc,extent,music_folder_rear,8,0);
        opt_icon_path(dc,extent,music_folder_front,5,0);
        opt_icon_path(dc,extent,music_beam,4,0);
        opt_icon_path(dc,extent,music_lower_beam,2,0);
        opt_icon_ellipse(dc,extent,18,33,24,38);
        opt_icon_ellipse(dc,extent,29,31,35,36);
        break;
    case OPT_ICON_INFO:
    case OPT_ICON_INFO_FILLED:
        if(kind == OPT_ICON_INFO_FILLED) {
            old_brush=SelectObject(dc,GetStockObject(WHITE_BRUSH));
            opt_icon_ellipse(dc,extent,3,3,45,45);
            (void)SelectObject(dc,old_brush);
            /* The letter is a clean transparent knockout, revealing the
               caller's dark panel rather than a fixed background color. */
            {
                LOGBRUSH lb={BS_SOLID,RGB(0,0,0),0};
                HPEN knockout=ExtCreatePen(PS_GEOMETRIC|PS_SOLID|PS_ENDCAP_ROUND|PS_JOIN_ROUND,
                                           (DWORD)opt_icon_coord(4,extent),&lb,0,NULL);
                old_pen=SelectObject(dc,knockout!=NULL?knockout:GetStockObject(BLACK_PEN));
                opt_icon_path(dc,extent,info_stem,2,0);
                old_brush=SelectObject(dc,GetStockObject(BLACK_BRUSH));
                opt_icon_ellipse(dc,extent,22,13,26,17);
                (void)SelectObject(dc,old_brush);(void)SelectObject(dc,old_pen);
                if(knockout!=NULL)(void)DeleteObject(knockout);
            }
        } else {
            opt_icon_ellipse(dc,extent,3,3,45,45);
            opt_icon_path(dc,extent,info_stem,2,0);
            old_brush=SelectObject(dc,GetStockObject(WHITE_BRUSH));
            opt_icon_ellipse(dc,extent,22,13,26,17);
            (void)SelectObject(dc,old_brush);
        }
        break;
    case OPT_ICON_CHECK_CIRCLE:
        opt_icon_ellipse(dc,extent,3,3,45,45);
        opt_icon_path(dc,extent,check,3,0);
        break;
    case OPT_ICON_CHEVRON_UP:opt_icon_path(dc,extent,chevron_up,3,0);break;
    case OPT_ICON_CHEVRON_DOWN:opt_icon_path(dc,extent,chevron_down,3,0);break;
    case OPT_ICON_RADIO_OFF:
    case OPT_ICON_RADIO_ON:
        opt_icon_ellipse(dc,extent,3,3,45,45);
        if(kind == OPT_ICON_RADIO_ON) {
            old_brush=SelectObject(dc,GetStockObject(WHITE_BRUSH));
            old_pen=SelectObject(dc,GetStockObject(NULL_PEN));
            opt_icon_ellipse(dc,extent,14,14,34,34);
            (void)SelectObject(dc,old_pen);(void)SelectObject(dc,old_brush);
        }
        break;
    case OPT_ICON_CHECKBOX_OFF:
    case OPT_ICON_CHECKBOX_ON:
        /* The reference checkbox is square; only its one-pixel corner joins
           are softened by coverage, unlike the larger rounded panels. */
        opt_icon_round(dc,extent,3,3,45,45,1);
        if(kind == OPT_ICON_CHECKBOX_ON)opt_icon_path(dc,extent,check,3,0);
        break;
    default:break;
    }
}

/* ---- Platform logos ---------------------------------------------------- */

typedef struct OptionsLogoEdge { int x0, y0, x1, y1; } OptionsLogoEdge;

/* One layer being drawn: the oversampled mask (a DWORD a sample, selected into
 * dc for GDI strokes), the reference-pixel frame mapped onto its height, and
 * the edges collected for the next fill, in sixteenths of a sample. */
typedef struct OptionsLogo {
    HDC dc;
    DWORD *mask;
    int width, height, count;
    RECT frame;
    OptionsLogoEdge edges[OPT_LOGO_EDGES];
} OptionsLogo;

/* The part of each reference artwork shown, in its pixels. Under 40px Atari
 * keeps its Fuji; the Windows flag keeps all its tile columns at every size. */
static RECT opt_logo_frame(int kind, int size)
{
    static const RECT frames[] = {
        {0,-6,2000,1650},                       /* Windows 3.1 */
        {-4,-4,1599,2004},                      /* MS-DOS */
        {-4,129,1604,1370},                     /* Amiga */
        {0,30,1589,1834},{80,30,1551,1220},     /* Atari: wordmark, Fuji alone */
        {18,108,470,376},                       /* NEC PC-98 */
        {-4,-4,2004,1438},                      /* SNES */
        {-4,-4,1004,1004}                       /* Modern (MODERN-03c) */
    };
    switch(kind) {
    case OPT_ICON_PLATFORM_WINDOWS:return frames[0];
    case OPT_ICON_PLATFORM_DOS:return frames[1];
    case OPT_ICON_PLATFORM_AMIGA:return frames[2];
    case OPT_ICON_PLATFORM_ATARI:return frames[size>=40?3:4];
    case OPT_ICON_PLATFORM_PC98:return frames[5];
    case OPT_ICON_PLATFORM_MODERN:return frames[7];
    default:return frames[6];
    }
}

/* The largest logo height whose width fits too; the proportions follow the
 * detail level, which follows the height. */
static void opt_logo_fit(int kind, int *width, int *height)
{
    RECT f;
    int pass,h=*height;
    for(pass=0;pass<3;pass++) {
        f=opt_logo_frame(kind,h);
        if(MulDiv(h,f.right-f.left,f.bottom-f.top)<=*width)break;
        h=MulDiv(*width,f.bottom-f.top,f.right-f.left);
    }
    f=opt_logo_frame(kind,h);
    *width=MulDiv(h,f.right-f.left,f.bottom-f.top);*height=h;
}

static int opt_logo_map(const OptionsLogo *l, int value, int origin, int unit)
{
    return MulDiv(value-origin,l->height*unit,l->frame.bottom-l->frame.top);
}

static POINT opt_logo_point(const OptionsLogo *l, POINT p)
{
    POINT q;
    q.x=opt_logo_map(l,p.x,l->frame.left,16);q.y=opt_logo_map(l,p.y,l->frame.top,16);
    return q;
}

static void opt_logo_line(OptionsLogo *l, POINT a, POINT b)
{
    OptionsLogoEdge *e;
    if(a.y==b.y||l->count>=OPT_LOGO_EDGES)return;
    e=&l->edges[l->count++];e->x0=a.x;e->y0=a.y;e->x1=b.x;e->y1=b.y;
}

/* p: four mapped points; sixteen chords. */
static void opt_logo_cubic(OptionsLogo *l, const POINT *p)
{
    POINT prev=p[0],next;
    int i;
    for(i=1;i<=16;i++) {
        LONGLONG t=i,u=16-i;
        next.x=(LONG)((u*u*u*p[0].x+3*u*u*t*p[1].x+3*u*t*t*p[2].x+t*t*t*p[3].x)/4096);
        next.y=(LONG)((u*u*u*p[0].y+3*u*u*t*p[1].y+3*u*t*t*p[2].y+t*t*t*p[3].y)/4096);
        opt_logo_line(l,prev,next);prev=next;
    }
}

/* Figures in reference pixels. ops: M move, L line, C cubic (three points),
 * E ellipse (two box corners), Z close; an open figure closes itself. */
static void opt_logo_shape(OptionsLogo *l, const char *ops, const POINT *p)
{
    POINT start={0,0},at={0,0},q[4];
    int open=0,i;
    for(;*ops!='\0';ops++) {
        switch(*ops) {
        case 'M':if(open)opt_logo_line(l,at,start);start=at=opt_logo_point(l,*p++);open=1;break;
        case 'L':q[0]=opt_logo_point(l,*p++);opt_logo_line(l,at,q[0]);at=q[0];break;
        case 'C':
            q[0]=at;for(i=1;i<4;i++)q[i]=opt_logo_point(l,*p++);
            opt_logo_cubic(l,q);at=q[3];
            break;
        case 'E': {
            POINT a=opt_logo_point(l,p[0]),b=opt_logo_point(l,p[1]);
            LONG cx=(a.x+b.x)/2,cy=(a.y+b.y)/2,rx=(b.x-a.x)/2,ry=(b.y-a.y)/2;
            LONG kx=MulDiv(rx,5523,10000),ky=MulDiv(ry,5523,10000);
            POINT arc[13]={{cx+rx,cy},{cx+rx,cy+ky},{cx+kx,cy+ry},{cx,cy+ry},{cx-kx,cy+ry},
                           {cx-rx,cy+ky},{cx-rx,cy},{cx-rx,cy-ky},{cx-kx,cy-ry},{cx,cy-ry},
                           {cx+kx,cy-ry},{cx+rx,cy-ky},{cx+rx,cy}};
            if(open)opt_logo_line(l,at,start);
            open=0;p+=2;
            for(i=0;i<12;i+=3)opt_logo_cubic(l,&arc[i]);
            break;
        }
        case 'Z':if(open)opt_logo_line(l,at,start);at=start;open=0;break;
        default:break;
        }
    }
    if(open)opt_logo_line(l,at,start);
}

/* The first sample whose centre is at or right of v (sixteenths). */
static int opt_logo_cell(int v)
{
    v-=8;
    return v>=0?(v+15)/16:-(-v/16);
}

/* Even-odd scanline fill of the collected figures at sample centres. A zero
 * value cuts them out of this layer only. */
static void opt_logo_fill(OptionsLogo *l, DWORD value)
{
    int x[64],y,i,j,n,top=0,bottom=-1;
    (void)GdiFlush();
    for(i=0;i<l->count;i++) {
        const OptionsLogoEdge *e=&l->edges[i];
        int lo=e->y0<e->y1?e->y0:e->y1,hi=e->y0<e->y1?e->y1:e->y0;
        if(i==0||lo<top)top=lo;
        if(i==0||hi>bottom)bottom=hi;
    }
    top=opt_logo_cell(top);bottom=opt_logo_cell(bottom);
    if(top<0)top=0;
    if(bottom>l->height)bottom=l->height;
    for(y=top;y<bottom;y++) {
        int sy=y*16+8;
        DWORD *row=l->mask+(size_t)y*(size_t)l->width;
        for(n=0,i=0;i<l->count&&n<64;i++) {
            const OptionsLogoEdge *e=&l->edges[i];
            if((e->y0<=sy)!=(e->y1<=sy))
                x[n++]=e->x0+(int)((LONGLONG)(sy-e->y0)*(e->x1-e->x0)/(e->y1-e->y0));
        }
        for(i=1;i<n;i++) {
            int v=x[i];
            for(j=i;j>0&&x[j-1]>v;j--)x[j]=x[j-1];
            x[j]=v;
        }
        for(i=0;i+1<n;i+=2) {
            int from=opt_logo_cell(x[i]),to=opt_logo_cell(x[i+1]);
            if(from<0)from=0;
            if(to>l->width)to=l->width;
            for(j=from;j<to;j++)row[j]=value;
        }
    }
    l->count=0;
}

/* A uniform letter stroke with flat ends along cubic segments (1+3n points),
 * drawn by GDI's geometric pen. */
static void opt_logo_stroke(OptionsLogo *l, const POINT *p, int count, int width)
{
    LOGBRUSH lb={BS_SOLID,RGB(255,255,255),0};
    POINT q[19];
    HPEN pen;
    HGDIOBJ old;
    int i;
    if(count<4||count>19)return;
    for(i=0;i<count;i++) {
        q[i].x=opt_logo_map(l,p[i].x,l->frame.left,1);q[i].y=opt_logo_map(l,p[i].y,l->frame.top,1);
    }
    pen=ExtCreatePen(PS_GEOMETRIC|PS_SOLID|PS_ENDCAP_FLAT|PS_JOIN_ROUND,(DWORD)opt_logo_map(l,width,0,1),&lb,0,NULL);
    if(pen==NULL)return;
    old=SelectObject(l->dc,pen);
    (void)PolyBezier(l->dc,q,(DWORD)count);
    (void)SelectObject(l->dc,old);(void)DeleteObject(pen);
}

/* Keeps this layer on the clockwise side of the directed line a->b (reference
 * pixels): where one interlaced letter passes over another. */
static void opt_logo_keep(OptionsLogo *l, int ax, int ay, int bx, int by)
{
    POINT a={ax,ay},b={bx,by};
    int x,y;
    (void)GdiFlush();
    a=opt_logo_point(l,a);b=opt_logo_point(l,b);
    for(y=0;y<l->height;y++)for(x=0;x<l->width;x++) {
        LONGLONG cross=(LONGLONG)(b.x-a.x)*(y*16+8-a.y)-(LONGLONG)(b.y-a.y)*(x*16+8-a.x);
        if(cross<0)l->mask[(size_t)y*(size_t)l->width+(size_t)x]=0;
    }
}

/* Windows 3.1: the waving flag's four panes and the tile columns trailing it.
 * The frame and tiles are black, as the original's, on either surface. */
static COLORREF opt_logo_windows(OptionsLogo *l, int n)
{
    static const POINT flag[] = {{1060,114},{1373,-38},{1687,-38},{2000,114},
                                 {2000,1516},{1687,1364},{1373,1364},{1060,1516}};
    static const POINT panes[4][8] = {
        {{1060,288},{1168,240},{1277,210},{1385,198},{1385,655},{1277,667},{1168,697},{1060,745}},
        {{1502,192},{1610,193},{1718,212},{1826,249},{1826,706},{1718,669},{1610,650},{1502,649}},
        {{1060,864},{1168,816},{1277,786},{1385,774},{1385,1231},{1277,1243},{1168,1273},{1060,1321}},
        {{1502,768},{1610,769},{1718,788},{1826,825},{1826,1282},{1718,1245},{1610,1226},{1502,1225}}};
    /* Tile columns: left, right, top at the left edge, height, row pitch in
       tenths. Rows: black, red, red, black, blue, blue, black; the column
       beside the flag is all black. Tiles rise 0.515 to the right. */
    static const int columns[6][5] = {{0,68,154,76,2017},{146,233,211,96,2017},{303,418,270,114,2017},
                                      {464,609,274,141,2017},{645,809,277,156,2017},{848,1024,215,173,2050}};
    static const int rows[7] = {0,1,1,0,3,3,0};
    static const COLORREF colors[] = {OPT_LOGO_BLACK,RGB(255,0,0),RGB(0,130,0),RGB(0,0,255),RGB(255,255,0)};
    int c,r;
    if(n<0||n>4)return CLR_INVALID;
    opt_logo_shape(l,"MCLCZ",n==0?flag:panes[n-1]);
    for(c=0;c<6;c++)for(r=0;r<7;r++) {
        const int *k=columns[c];
        int top=k[2]+r*k[4]/10,drop=(k[1]-k[0])*515/1000;
        POINT tile[4]={{k[0],top},{k[1],top-drop},{k[1],top-drop+k[3]},{k[0],top+k[3]}};
        if((c==5?0:rows[r])==n)opt_logo_shape(l,"MLLLZ",tile);
    }
    opt_logo_fill(l,0xFFFFFFFFu);
    return colors[n];
}

/* MS-DOS: an indigo MS over a red D, purple O and yellow S that interlace; the
 * last two layers lay the D and the O back over their crossings. */
static COLORREF opt_logo_dos(OptionsLogo *l, int n)
{
    static const POINT m[] = {{1,19},{275,19},{412,598},{549,19},{823,19},{823,979},{637,979},
                              {637,418},{505,979},{319,979},{188,420},{188,979},{1,979}};
    static const POINT s_top[] = {{1466,309},{1466,170},{1360,89},{1213,89},{1060,89},{965,150},{965,280},
                                  {965,420},{1110,450},{1230,490},{1350,530},{1493,560},{1493,700},
                                  {1493,840},{1380,901},{1213,901},{1040,901},{958,820},{958,681}};
    static const POINT d[] = {{0,1043},{420,1043},{623,1043},{787,1252},{787,1510},{787,1768},{623,1978},{420,1978},{0,1978},
                              {186,1225},{420,1225},{545,1225},{613,1325},{613,1510},{613,1695},{545,1795},{420,1795},{186,1795}};
    static const POINT o[] = {{362,1020},{1291,1989},{545,1193},{1109,1836}};
    static const POINT s_bottom[] = {{1462,1327},{1462,1200},{1350,1118},{1210,1118},{1040,1118},{932,1190},{932,1300},
                                     {932,1440},{1100,1470},{1230,1510},{1380,1555},{1494,1600},{1494,1740},
                                     {1494,1880},{1380,1907},{1213,1907},{1040,1907},{918,1830},{918,1682}};
    switch(n) {
    case 0:
        opt_logo_shape(l,"MLLLLLLLLLLLLZ",m);opt_logo_fill(l,0xFFFFFFFFu);
        opt_logo_stroke(l,s_top,19,190);
        return RGB(32,0,128);
    case 1:case 4:
        opt_logo_shape(l,"MLCCLZMLCCLZ",d);opt_logo_fill(l,0xFFFFFFFFu);
        if(n==4)opt_logo_keep(l,650,1240,704,1180);
        return RGB(170,0,0);
    case 2:case 5:
        opt_logo_shape(l,"EE",o);opt_logo_fill(l,0xFFFFFFFFu);
        if(n==5){opt_logo_keep(l,1040,2000,1040,0);opt_logo_keep(l,0,1330,2000,1330);opt_logo_keep(l,2000,1770,0,1770);}
        return RGB(128,0,128);
    case 3:
        opt_logo_stroke(l,s_bottom,19,180);
        return RGB(255,204,0);
    default:return CLR_INVALID;
    }
}

/* Amiga: the double check, banded across. A band is drawn to its stroke's foot
 * and the next band covers the rest, so bands meet without seams. */
static COLORREF opt_logo_amiga(OptionsLogo *l, int n)
{
    static const COLORREF colors[] = {RGB(0,116,192),RGB(0,130,143),RGB(35,127,44),
                                      RGB(219,64,0),RGB(242,107,0),RGB(254,143,0),RGB(254,160,0),RGB(252,193,0),RGB(253,217,15)};
    static const int tops[] = {866,1033,1200,133,333,533,733,933,1133};
    int s;
    if(n<0||n>8)return CLR_INVALID;
    for(s=0;s<2;s++) {
        /* The short strokes lean right going down, the long ones left. */
        int x=n<3?s*200+(tops[n]-866)*735/1000:369+s*200+(1366-tops[n])*7024/10000;
        int foot=n<3?s*200+367:369+s*200;
        POINT band[4]={{x,tops[n]},{x+165,tops[n]},{foot+165,1366},{foot,1366}};
        opt_logo_shape(l,"MLLLZ",band);
    }
    opt_logo_fill(l,0xFFFFFFFFu);
    return colors[n];
}

/* Atari: the Fuji in the caller's ink and, at 40px and up, the blue wordmark. */
static COLORREF opt_logo_atari(OptionsLogo *l, int n)
{
    static const POINT bar[] = {{732,41},{899,41},{899,1191},{732,1191}};
    static const POINT prong[] = {{612,41},{699,41},{699,541},{688,725},{600,875},{500,1045},{371,1153},{91,1209},
                                  {91,1031},{271,986},{467,850},{523,700},{565,590},{614,300},{612,41}};
    static const POINT a[] = {{15,1823},{140,1400},{158,1340},{180,1296},{218,1296},{256,1296},{279,1340},{297,1400},
                              {426,1823},{342,1823},{301,1690},{136,1690},{95,1823},{218,1415},{278,1615},{158,1615}};
    static const POINT t[] = {{369,1296},{680,1296},{680,1371},{566,1371},{566,1823},{486,1823},{486,1371},{369,1371}};
    static const POINT r_stem[] = {{1096,1296},{1175,1296},{1175,1823},{1096,1823}};
    /* Top bar, bowl, the knot where it turns into the leg (a round join), leg. */
    static const POINT r_bowl[] = {{1136,1334},{1180,1334},{1225,1334},{1270,1334},{1335,1334},{1370,1380},{1370,1440},
                                   {1370,1500},{1320,1550},{1250,1585},{1280,1650},{1320,1730},{1393,1823}};
    static const POINT i_stem[] = {{1492,1296},{1571,1296},{1571,1823},{1492,1823}};
    POINT copy[16];
    int i;
    if(n==0) {
        opt_logo_shape(l,"MLLLZ",bar);
        opt_logo_shape(l,"MLCCLCCZ",prong);
        for(i=0;i<15;i++){copy[i].x=1631-prong[i].x;copy[i].y=prong[i].y;}
        opt_logo_shape(l,"MLCCLCCZ",copy);
        opt_logo_fill(l,0xFFFFFFFFu);
        return OPT_ICON_INK;
    }
    if(n!=1||l->frame.bottom<1800)return CLR_INVALID;
    opt_logo_shape(l,"MLCCLLLLLZMLLZ",a);
    for(i=0;i<16;i++){copy[i].x=a[i].x+621;copy[i].y=a[i].y;}
    opt_logo_shape(l,"MLCCLLLLLZMLLZ",copy);
    opt_logo_shape(l,"MLLLLLLLZ",t);
    opt_logo_shape(l,"MLLLZ",r_stem);
    opt_logo_shape(l,"MLLLZ",i_stem);
    opt_logo_fill(l,0xFFFFFFFFu);
    opt_logo_stroke(l,r_bowl,13,78);
    return RGB(0,138,188);
}

/* NEC PC-98: the red italic NEC over PC-98, lettered in Atari's blue as the
 * user chose for the supplied logo. Overlapping figures fill separately. */
static COLORREF opt_logo_pc98(OptionsLogo *l, int n)
{
    static const POINT nec_n[] = {{46,116},{80,153},{90,116},{92,114},{106,124},{97,125},{80,188},
                                  {42,146},{37,174},{45,180},{28,188},{36,137},{30,133}};
    static const POINT nec_e[] = {{110,117},{169,117},{166,128},{162,135},{159,123},{134,123},{129,147},{143,147},{149,140},
                                  {146,164},{141,153},{127,153},{124,181},{145,181},{157,165},{155,187},{93,187},{103,181},{115,125}};
    static const POINT nec_c[] = {{224,115},{230,131},{218,134},{213,124},{200,126},{192,131},{187,140},{185,150},{187,160},
                                  {192,166},{204,168},{215,166},{223,160},{228,158},{220,172},{214,182},{205,188},{190,188},
                                  {178,180},{172,170},{170,155},{172,143},{178,133},{187,124},{197,118},{210,115}};
    static const POINT p_stem[] = {{26,224},{62,224},{62,367},{26,367}};
    static const POINT p_bowl[] = {{44,239},{60,239},{70,239},{84,239},{98,239},{105,253},{105,270},
                                   {105,288},{98,301},{84,301},{78,301},{72,301},{67,301}};
    static const POINT c[] = {{211,240},{165,240},{142,262},{142,296},{142,330},{165,354},{211,354}};
    static const POINT dash[] = {{214,283},{259,283},{259,305},{214,305}};
    static const POINT nine_ring[] = {{268,224},{362,314},{298,255},{333,285}};
    static const POINT nine_tail[] = {{334,270},{362,270},{325,368},{292,368}};
    static const POINT eight_top[] = {{371,224},{461,306},{403,253},{429,282}};
    static const POINT eight_bottom[] = {{366,288},{462,371},{399,308},{430,343}};
    if(n==0) {
        opt_logo_shape(l,"MLLLLLLLLLLLLZ",nec_n);opt_logo_fill(l,0xFFFFFFFFu);
        opt_logo_shape(l,"MLLLLLLLLLLLLLLLLLLZ",nec_e);opt_logo_fill(l,0xFFFFFFFFu);
        opt_logo_shape(l,"MLLLLLLLLLLLLLLLLLLLLLLLLLZ",nec_c);opt_logo_fill(l,0xFFFFFFFFu);
        return RGB(255,20,5);
    }
    if(n!=1)return CLR_INVALID;
    opt_logo_shape(l,"MLLLZ",p_stem);
    opt_logo_shape(l,"MLLLZ",dash);
    opt_logo_shape(l,"EE",nine_ring);opt_logo_fill(l,0xFFFFFFFFu);
    opt_logo_shape(l,"MLLLZ",nine_tail);opt_logo_fill(l,0xFFFFFFFFu);
    opt_logo_shape(l,"EE",eight_top);opt_logo_fill(l,0xFFFFFFFFu);
    opt_logo_shape(l,"EE",eight_bottom);opt_logo_fill(l,0xFFFFFFFFu);
    opt_logo_stroke(l,p_bowl,13,30);
    opt_logo_stroke(l,c,7,31);
    return RGB(0,138,188);
}

/* SNES: the four button shapes; the blue and red ones are bitten by a circle
 * of their own size. */
static COLORREF opt_logo_snes(OptionsLogo *l, int n)
{
    static const POINT shapes[4][2] = {{{515,-1},{1271,755}},{{1262,394},{2000,1132}},
                                       {{0,646},{797,1049}},{{737,1010},{1575,1433}}};
    static const POINT bites[2][2] = {{{152,373},{908,1129}},{{908,759},{1646,1497}}};
    static const COLORREF colors[] = {RGB(10,18,255),RGB(251,15,25),RGB(44,211,36),RGB(248,250,26)};
    if(n<0||n>3)return CLR_INVALID;
    opt_logo_shape(l,"E",shapes[n]);opt_logo_fill(l,0xFFFFFFFFu);
    if(n<2){opt_logo_shape(l,"E",bites[n]);opt_logo_fill(l,0);}
    return colors[n];
}

/* MODERN-03c: the Modern card's mark (no original platform logo exists): a blue diamond under a gold four-point
 * star, in a 1000-unit square. */
static COLORREF opt_logo_modern(OptionsLogo *l, int n)
{
    static const POINT diamond[] = {{500,140},{860,500},{500,860},{140,500}};
    static const POINT star[] = {{500,0},{590,410},{1000,500},{590,590},{500,1000},{410,590},{0,500},{410,410}};
    if(n==0){opt_logo_shape(l,"MLLLZ",diamond);opt_logo_fill(l,0xFFFFFFFFu);return RGB(30,96,200);}
    if(n==1){opt_logo_shape(l,"MLLLLLLLZ",star);opt_logo_fill(l,0xFFFFFFFFu);return RGB(232,176,40);}
    return CLR_INVALID;
}

/* Draws layer n of a platform logo into the cleared mask and returns its
 * colour: an RGB, OPT_ICON_INK or OPT_LOGO_BLACK, or CLR_INVALID after the
 * last layer. */
static COLORREF opt_logo_layer(OptionsLogo *l, int kind, int n)
{
    switch(kind) {
    case OPT_ICON_PLATFORM_WINDOWS:return opt_logo_windows(l,n);
    case OPT_ICON_PLATFORM_DOS:return opt_logo_dos(l,n);
    case OPT_ICON_PLATFORM_AMIGA:return opt_logo_amiga(l,n);
    case OPT_ICON_PLATFORM_ATARI:return opt_logo_atari(l,n);
    case OPT_ICON_PLATFORM_PC98:return opt_logo_pc98(l,n);
    case OPT_ICON_PLATFORM_SNES:return opt_logo_snes(l,n);
    case OPT_ICON_PLATFORM_MODERN:return opt_logo_modern(l,n);
    default:return CLR_INVALID;
    }
}

static unsigned opt_icon_luma(unsigned r, unsigned g, unsigned b)
{
    return (299u*r+587u*g+114u*b+500u)/1000u;
}

/* A logo colour on the caller's surface. The marks are drawn for white; with a
 * light ink (a dark dialog) a dark colour is brightened to a legible luma,
 * keeping its hue: scaled up, then mixed with white; OPT_LOGO_BLACK stays
 * black. An unavailable logo is grey, its tones halfway to the (muted) ink so
 * they stay apart yet legible. */
static COLORREF opt_logo_color(COLORREF color, COLORREF ink, int muted)
{
    unsigned r,g,b,top,luma,ink_luma=opt_icon_luma(GetRValue(ink),GetGValue(ink),GetBValue(ink));
    int black=color==OPT_LOGO_BLACK;
    if(color==OPT_ICON_INK)color=ink;
    if(black)color=RGB(0,0,0);
    r=GetRValue(color);g=GetGValue(color);b=GetBValue(color);
    luma=opt_icon_luma(r,g,b);
    if(!black&&color!=ink&&ink_luma>=128u&&luma<OPT_LOGO_LUMA) {
        top=r>g?r:g;if(b>top)top=b;
        if(luma>0u&&top*OPT_LOGO_LUMA<=255u*luma) {
            r=r*OPT_LOGO_LUMA/luma;g=g*OPT_LOGO_LUMA/luma;b=b*OPT_LOGO_LUMA/luma;
        } else {
            if(top>0u){r=r*255u/top;g=g*255u/top;b=b*255u/top;}
            luma=opt_icon_luma(r,g,b);
            r+=(255u-r)*(OPT_LOGO_LUMA-luma)/(255u-luma);
            g+=(255u-g)*(OPT_LOGO_LUMA-luma)/(255u-luma);
            b+=(255u-b)*(OPT_LOGO_LUMA-luma)/(255u-luma);
        }
        luma=opt_icon_luma(r,g,b);
    }
    if(muted)r=g=b=(luma+ink_luma+1u)/2u;
    return RGB(r,g,b);
}

/* Box-filters the oversampled coverage and composites color over the
 * premultiplied output. */
static void opt_icon_compose(BYTE *output, const BYTE *coverage, int width, int size, COLORREF color)
{
    unsigned c[3];
    int x,y,sx,sy,k,stride=width*OPT_ICON_OVERSAMPLE;
    c[0]=GetBValue(color);c[1]=GetGValue(color);c[2]=GetRValue(color);
    for(y=0;y<size;y++)for(x=0;x<width;x++) {
        unsigned sum=0,alpha,keep,v;BYTE *p=output+4u*((size_t)y*(size_t)width+(size_t)x);
        for(sy=0;sy<OPT_ICON_OVERSAMPLE;sy++)for(sx=0;sx<OPT_ICON_OVERSAMPLE;sx++) {
            size_t index=(size_t)(y*OPT_ICON_OVERSAMPLE+sy)*(size_t)stride+(size_t)(x*OPT_ICON_OVERSAMPLE+sx);
            sum+=coverage[index*4u];
        }
        alpha=(sum+OPT_ICON_OVERSAMPLE*OPT_ICON_OVERSAMPLE/2u)/(OPT_ICON_OVERSAMPLE*OPT_ICON_OVERSAMPLE);
        if(alpha==0u)continue;
        keep=255u-alpha;
        p[3]=(BYTE)(alpha+(p[3]*keep+127u)/255u);
        for(k=0;k<3;k++) {
            v=(c[k]*alpha+127u)/255u+(p[k]*keep+127u)/255u;
            p[k]=(BYTE)(v<p[3]?v:p[3]);
        }
    }
}

/* width x size pixels. A logo stacks its layers; muted greys it and fades it.
 * color: a symbol's colour, or the ink of a logo's black parts. */
static HBITMAP opt_icon_bitmap(int kind, int width, int size, COLORREF color, int muted)
{
    BITMAPINFO info;
    HDC dc=NULL;
    HBITMAP mask=NULL,result=NULL;
    HGDIOBJ old_bitmap=NULL,old_pen=NULL,old_brush=NULL;
    BYTE *coverage=NULL,*output=NULL;
    HPEN pen=NULL;
    LOGBRUSH lb={BS_SOLID,RGB(255,255,255),0};
    size_t samples;
    int extent,i,selected=0,ok=0;
    if(kind<0||kind>=OPT_ICON_COUNT||size<4||size>256||width<4||width>512)return NULL;
    extent=size*OPT_ICON_OVERSAMPLE;
    samples=(size_t)width*OPT_ICON_OVERSAMPLE*(size_t)extent;
    memset(&info,0,sizeof info);
    info.bmiHeader.biSize=sizeof info.bmiHeader;
    info.bmiHeader.biWidth=width*OPT_ICON_OVERSAMPLE;info.bmiHeader.biHeight=-extent;
    info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    mask=CreateDIBSection(NULL,&info,DIB_RGB_COLORS,(void **)&coverage,NULL,0);
    info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-size;
    result=CreateDIBSection(NULL,&info,DIB_RGB_COLORS,(void **)&output,NULL,0);
    dc=CreateCompatibleDC(NULL);
    if(mask==NULL||coverage==NULL||result==NULL||output==NULL||dc==NULL)goto done;
    memset(output,0,(size_t)width*(size_t)size*4u);
    old_bitmap=SelectObject(dc,mask);
    if(old_bitmap==NULL||old_bitmap==HGDI_ERROR)goto done;
    selected=1;
    if(kind>=OPT_ICON_PLATFORM_WINDOWS) {
        OptionsLogo logo;
        logo.dc=dc;logo.mask=(DWORD *)coverage;logo.width=width*OPT_ICON_OVERSAMPLE;logo.height=extent;
        logo.count=0;logo.frame=opt_logo_frame(kind,size);
        for(i=0;;i++) {
            COLORREF layer;
            memset(coverage,0,samples*4u);
            layer=opt_logo_layer(&logo,kind,i);
            if(layer==CLR_INVALID)break;
            (void)GdiFlush();
            opt_icon_compose(output,coverage,width,size,opt_logo_color(layer,color,muted));
        }
        if(muted)for(i=0;i<width*size*4;i++)output[i]=(BYTE)((output[i]*OPT_LOGO_MUTED+127u)/255u);
    } else {
        memset(coverage,0,samples*4u);
        pen=ExtCreatePen(PS_GEOMETRIC|PS_SOLID|PS_ENDCAP_ROUND|PS_JOIN_ROUND,
                         (DWORD)opt_icon_coord(kind==OPT_ICON_MUSIC_FOLDER?2:3,extent),&lb,0,NULL);
        if(pen==NULL)goto done;
        old_pen=SelectObject(dc,pen);old_brush=SelectObject(dc,GetStockObject(HOLLOW_BRUSH));
        opt_icon_strokes(dc,extent,kind);
        (void)GdiFlush();
        opt_icon_compose(output,coverage,width,size,color);
    }
    ok=1;
done:
    if(dc!=NULL) {
        if(old_brush!=NULL)(void)SelectObject(dc,old_brush);
        if(old_pen!=NULL)(void)SelectObject(dc,old_pen);
        if(selected)(void)SelectObject(dc,old_bitmap);
    }
    if(pen!=NULL)(void)DeleteObject(pen);
    if(mask!=NULL)(void)DeleteObject(mask);
    if(dc!=NULL)(void)DeleteDC(dc);
    if(!ok&&result!=NULL){(void)DeleteObject(result);result=NULL;}
    return result;
}

/* Bounds are physical pixels. A symbol keeps its square design grid and a logo
 * its artwork's proportions, the largest that fits, centred in the slot. Color
 * is the symbol's colour, or a logo's ink; muted greys a logo for an unavailable
 * choice. Transparent coverage composites over the caller's surface. */
static int opt_icon_paint(HDC target, OptionsIconCache *cache, int kind,
                          const RECT *bounds, COLORREF color, int muted)
{
    OptionsIconEntry *entry=NULL;
    HDC source;
    HGDIOBJ previous;
    int width,size,x,y,ok=0;
    unsigned i;
    BLENDFUNCTION blend={AC_SRC_OVER,0,255,AC_SRC_ALPHA};
    if(target==NULL||cache==NULL||bounds==NULL||kind<0||kind>=OPT_ICON_COUNT)return 0;
    width=bounds->right-bounds->left;size=bounds->bottom-bounds->top;
    if(kind>=OPT_ICON_PLATFORM_WINDOWS)opt_logo_fit(kind,&width,&size);
    else{if(width<size)size=width;width=size;muted=0;}
    muted=muted!=0;
    if(size<4||size>256||width<4||width>512)return 0;
    for(i=0;i<OPT_ICON_CACHE_SIZE;i++) {
        OptionsIconEntry *candidate=&cache->entries[i];
        if(candidate->bitmap!=NULL&&candidate->kind==kind&&candidate->width==width&&candidate->size==size&&
           candidate->color==color&&candidate->muted==muted) {
            entry=candidate;break;
        }
    }
    if(entry==NULL) {
        HBITMAP bitmap=opt_icon_bitmap(kind,width,size,color,muted);
        if(bitmap==NULL)return 0;
        entry=&cache->entries[cache->next++%OPT_ICON_CACHE_SIZE];
        if(entry->bitmap!=NULL)(void)DeleteObject(entry->bitmap);
        entry->bitmap=bitmap;entry->kind=kind;entry->width=width;entry->size=size;entry->color=color;entry->muted=muted;
    }
    source=CreateCompatibleDC(target);if(source==NULL)return 0;
    previous=SelectObject(source,entry->bitmap);
    if(previous!=NULL&&previous!=HGDI_ERROR) {
        x=bounds->left+(bounds->right-bounds->left-width)/2;
        y=bounds->top+(bounds->bottom-bounds->top-size)/2;
        ok=AlphaBlend(target,x,y,width,size,source,0,0,width,size,blend)!=0;
        (void)SelectObject(source,previous);
    }
    (void)DeleteDC(source);
    return ok;
}

static int opt_icon_draw(HDC target, OptionsIconCache *cache, int kind,
                         const RECT *bounds, COLORREF color)
{
    return opt_icon_paint(target,cache,kind,bounds,color,0);
}
