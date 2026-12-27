/* The ramp material, for the 16-bit engines: everything is a sprite on a 2-pixel grid, lit
 * from the top left through a ramp of four tones that are mixed into each other by ordered
 * dither, with a dark outline, a bright inner edge and a shadow on the ground, in front of
 * three layers of scenery that move at different speeds.
 *
 * The dither would cost a rectangle per pixel if it were drawn. Instead every ramp is baked
 * into the atlas once, a strip per row and column of the dither pattern, and one row of a
 * shape is one quad that takes its piece of the right strip: shading a petal costs as much as
 * filling it. The strips hold what is left of the light (a white one is the brightest tone,
 * the dark ones lean to violet), so one set serves every colour. See material.h. */
#include "material.h"
#include "block_shape.h"
#include "theme.h"

#include <math.h>
#include <string.h>

#define PI_F  3.14159265f
#define PX    2      /* one pixel of this generation on the screen */
#define PAD   56     /* even tone on both sides of a ramp, in texels */
#define RAMPS 5
#define SHAPE_PTS 32

static const int ramp_len[RAMPS] = { 8, 14, 24, 40, 64 };
static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

#define SKY_W 128
#define SKY_H 120
#define HILL_W 160
#define HILL_H 30
#define GLOW_W 64
#define GLOW_H 22
#define SHADOWS 3
static const int shadow_w[SHADOWS] = { 30, 44, 84 };

static struct {
    atlas_rect ramp[RAMPS], sky, hills, glow, shadow[SHADOWS], orb, shine;
    int ok;
} art;

/* ---- Baking ------------------------------------------------------------------------ */

static double threshold(int x, int y)
{
    return ((double)bayer[y & 3][x & 3] + 0.5) / 16.0;
}

/* Tone 0..count-1 at t from 0 to 1: even steps with dither between them. */
static int dithered(double t, int count, int x, int y)
{
    double v = t * (double)(count - 1);
    int k = v <= 0.0 ? 0 : (int)v;
    if (k >= count - 1)
        return count - 1;
    double part = (v - (double)k - 0.2) / 0.6; /* flat, mixed, flat */
    return part > threshold(x, y) ? k + 1 : k;
}

static void bake_ramps(gfx *g)
{
    static const uint32_t tone[4] = { SC_RGB(0xFFFFFF), SC_RGB(0xE4DEEA), SC_RGB(0xB88CAE), SC_RGB(0x7C5290) };
    for (int r = 0; r < RAMPS; ++r) {
        int w = 2 * PAD + ramp_len[r];
        art.ok &= gfx_alloc(g, w, 16, &art.ramp[r]) == 0;
        for (int y = 0; y < 16; ++y)
            for (int x = 0; x < w; ++x) {
                double t = ((double)(x - PAD) + 0.5) / (double)ramp_len[r];
                atlas_put(&g->img, art.ramp[r].x + x, art.ramp[r].y + y,
                          tone[dithered(t < 0.0 ? 0.0 : t, 4, x + (y >> 2), y)]);
            }
    }
}

/* A chain of hills that joins up with itself. */
static double hill_at(int x)
{
    static const struct { int at, w, h; } peak[] = { { 18, 26, 20 }, { 44, 22, 13 }, { 76, 34, 27 },
                                                     { 104, 18, 11 }, { 130, 28, 22 }, { 150, 20, 12 } };
    double top = 4.0;
    for (size_t i = 0; i < sizeof peak / sizeof peak[0]; ++i)
        for (int wrap = -HILL_W; wrap <= HILL_W; wrap += HILL_W) {
            int d = x - peak[i].at - wrap;
            double y = (double)peak[i].h * (1.0 - (double)(d < 0 ? -d : d) / (double)peak[i].w);
            if (y > top) top = y;
        }
    return top;
}

static void bake_scenery(gfx *g)
{
    static const uint32_t sky[6] = { SC_RGB(0x141230), SC_RGB(0x1B1542), SC_RGB(0x261954),
                                     SC_RGB(0x351D66), SC_RGB(0x4A2272), SC_RGB(0x63287A) };
    art.ok &= gfx_alloc(g, SKY_W, SKY_H, &art.sky) == 0;
    for (int y = 0; y < SKY_H; ++y)
        for (int x = 0; x < SKY_W; ++x)
            atlas_put(&g->img, art.sky.x + x, art.sky.y + y,
                      sky[dithered((double)y / (double)(SKY_H - 1), 6, x, y)]);
    static const uint8_t star[][3] = { { 9, 14, 1 }, { 31, 40, 0 }, { 47, 7, 0 }, { 58, 27, 1 }, { 75, 50, 0 },
                                       { 88, 12, 0 }, { 97, 33, 1 }, { 113, 21, 0 }, { 121, 55, 0 }, { 20, 62, 0 } };
    for (size_t i = 0; i < sizeof star / sizeof star[0]; ++i) {
        int x = art.sky.x + star[i][0], y = art.sky.y + star[i][1];
        atlas_put(&g->img, x, y, star[i][2] ? SC_RGB(0xC9C4F0) : SC_RGB(0x6E66A8));
        for (int k = 0; star[i][2] && k < 4; ++k)
            atlas_put(&g->img, x + (k == 0) - (k == 1), y + (k == 2) - (k == 3), SC_RGB(0x4A4488));
    }

    art.ok &= gfx_alloc(g, HILL_W, HILL_H, &art.hills) == 0;
    for (int x = 0; x < HILL_W; ++x) {
        double top = hill_at(x), next = hill_at((x + 2) % HILL_W);
        int lit = next > top; /* the side that faces the light climbs to the right */
        for (int y = 0; y < HILL_H; ++y) {
            double deep = top - (double)(HILL_H - 1 - y);
            uint32_t c = 0;
            if (deep >= 0.0) {
                int k = dithered(deep / 26.0, 3, x, y);
                static const uint32_t bright[3] = { SC_RGB(0x5B3A9C), SC_RGB(0x43308A), SC_RGB(0x33277A) };
                static const uint32_t dark[3] = { SC_RGB(0x2A1F62), SC_RGB(0x241B58), SC_RGB(0x2B2168) };
                c = lit ? bright[k] : dark[k];
                if (deep < 1.0) c = lit ? SC_RGB(0x9A6FD8) : SC_RGB(0x4B3790);
            }
            atlas_put(&g->img, art.hills.x + x, art.hills.y + y, c);
        }
    }

    art.ok &= gfx_alloc(g, GLOW_W, GLOW_H, &art.glow) == 0;
    for (int y = 0; y < GLOW_H; ++y)
        for (int x = 0; x < GLOW_W; ++x) {
            double t = (double)(y + 1) / (double)GLOW_H;
            atlas_put(&g->img, art.glow.x + x, art.glow.y + y, t * t > threshold(x, y) ? 0xFFFFFFFFu : 0x00FFFFFFu);
        }
}

static void bake_small(gfx *g)
{
    for (int i = 0; i < SHADOWS; ++i) {
        int w = shadow_w[i], h = w / 5;
        art.ok &= gfx_alloc(g, w, h, &art.shadow[i]) == 0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                double dx = ((double)x + 0.5) / (double)w * 2.0 - 1.0, dy = ((double)y + 0.5) / (double)h * 2.0 - 1.0;
                double in = 1.0 - (dx * dx + dy * dy);
                atlas_put(&g->img, art.shadow[i].x + x, art.shadow[i].y + y,
                          in > 0.0 && in * 2.2 > threshold(x, y) ? 0xFFFFFFFFu : 0x00FFFFFFu);
            }
    }
    /* a ball of light for drum hits, and the shine on round things */
    static const char *const ball[7] = { ".ddddd.", "dhhmmsd", "dhhmmsd", "dmmmssd", "dmmmssd", "dssssdd", ".ddddd." };
    static const char *const shine[4] = { ".www.", "wwwww", "wwww.", ".ww.." };
    art.ok &= gfx_alloc(g, 7, 7, &art.orb) == 0;
    for (int y = 0; y < 7; ++y)
        for (int x = 0; x < 7; ++x) {
            char c = ball[y][x];
            atlas_put(&g->img, art.orb.x + x, art.orb.y + y,
                      c == 'h' ? SC_RGB(0xFFFFFF) : c == 'm' ? SC_RGB(0xC4C0D4) : c == 's' ? SC_RGB(0x7A6CA6)
                      : c == 'd' ? SC_RGB(0x1C1338) : 0u);
        }
    art.ok &= gfx_alloc(g, 5, 4, &art.shine) == 0;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 5; ++x)
            atlas_put(&g->img, art.shine.x + x, art.shine.y + y, shine[y][x] == 'w' ? 0xFFFFFFFFu : 0u);
}

int material_build(gfx *g)
{
    memset(&art, 0, sizeof art);
    art.ok = 1;
    bake_ramps(g);
    bake_scenery(g);
    bake_small(g);
    material_glow_build();
    art.ok &= material_cell_build(g) == 0;
    return art.ok ? 0 : -1;
}

/* ---- Shapes ------------------------------------------------------------------------- */

static int even(float v)
{
    return (int)floorf(v / (float)PX + 0.5f) * PX;
}

/* The polygon with its corners rounded; players also stand a little larger than blocks. */
static int soften(const mat_shape *s, float *out)
{
    float a[2 * SHAPE_PTS], cx = 0.0f, low = -1e9f;
    int n = s->n > SHAPE_PTS ? SHAPE_PTS : s->n;
    for (int i = 0; i < n; ++i) {
        cx += s->pts[2 * i] / (float)n;
        if (s->pts[2 * i + 1] > low) low = s->pts[2 * i + 1];
    }
    float grow = s->keyline && !s->axis ? 1.1f : 1.0f;
    for (int i = 0; i < n; ++i) {
        out[2 * i] = cx + (s->pts[2 * i] - cx) * grow;
        out[2 * i + 1] = low + (s->pts[2 * i + 1] - low) * grow;
    }
    for (int pass = 0; pass < 2 && n <= 8 && 2 * n <= SHAPE_PTS; ++pass) {
        const float cut = pass ? 0.25f : 0.17f;
        memcpy(a, out, sizeof(float) * 2 * (size_t)n);
        for (int i = 0; i < n; ++i) {
            const float *p = &a[2 * i], *q = &a[2 * ((i + 1) % n)];
            for (int k = 0; k < 2; ++k) {
                out[4 * i + k] = p[k] + (q[k] - p[k]) * cut;
                out[4 * i + 2 + k] = q[k] + (p[k] - q[k]) * cut;
            }
        }
        n *= 2;
    }
    return n;
}

static void grown(gfx *g, const block_rows *rows, uint32_t c)
{
    block_rect q[BLOCK_MAX_RECTS];
    int n = block_grow(rows, PX, q, BLOCK_MAX_RECTS);
    for (int i = 0; i < n; ++i)
        gfx_rect(g, q[i].x, q[i].y, q[i].w, q[i].h, c);
}

/* Across a petal and a little along it, or simply from the top left: the way the light
 * falls over a shape. Never towards the left, so a row always runs from light to dark. */
static void light_over(const mat_shape *s, float *dx, float *dy)
{
    const float l = 0.7071f;
    *dx = 0.6f;
    *dy = 0.8f;
    if (!s->axis)
        return;
    float ax = s->tx - s->bx, ay = s->ty - s->by, len = sqrtf(ax * ax + ay * ay);
    if (len < 1.0f)
        return;
    ax /= len;
    ay /= len;
    float across = l * (ax - ay), along = 0.5f * l * (ax + ay);
    float x = -ay * across + ax * along, y = ax * across + ay * along;
    len = sqrtf(x * x + y * y);
    if (len > 0.01f) {
        *dx = x / len > 0.3f ? x / len : 0.3f;
        *dy = y / len;
    }
}

static double ramp_pose(double d)
{
    return d * (2.0 - d); /* rings on longer than a block */
}

static void ramp_fill(gfx *g, const mat_shape *s)
{
    float pts[2 * SHAPE_PTS], dx, dy, lo = 1e9f, hi = -1e9f;
    block_rows rows;
    int n = soften(s, pts);
    block_cover(pts, n, PX, &rows);
    if (rows.n < 1)
        return;
    if (s->keyline || s->axis)
        grown(g, &rows, material_mix(material_mix(s->colour, SC_RGB(0x1A0F3A), 0.82), SC_RGB(0x05030F), 0.35));

    light_over(s, &dx, &dy);
    for (int i = 0; i < n; ++i) {
        float t = pts[2 * i] * dx + pts[2 * i + 1] * dy;
        if (t < lo) lo = t;
        if (t > hi) hi = t;
    }
    float want = (hi - lo) / dx / (float)PX;
    int r = 0;
    while (r + 1 < RAMPS && (float)ramp_len[r] < 0.8f * want)
        ++r;
    const atlas_rect *strip = &art.ramp[r];
    /* struck, a shape turns towards the light; petals also glow a little with every beat */
    double beat = s->axis && s->phase < 1.0 ? (1.0 - s->phase) * (1.0 - s->phase) : 0.0;
    float bright = (float)(0.34 * s->hit + 0.16 * beat);
    float middle = 0.5f * (lo + hi) + bright * (hi - lo);
    uint32_t tint = material_mix(s->colour, SC_RGB(0xFFFFFF), 0.10 + 0.30 * s->hit);
    uint32_t rim = material_mix(s->colour, SC_RGB(0xFFFFFF), 0.72);

    for (int i = 0; i < rows.n; ++i) {
        int y = rows.y0 + i * PX, a = rows.a[i], w = (rows.b[i] - a) / PX;
        /* where on the strip this row begins, then the strip whose dither fits the screen */
        float xm = (middle - ((float)y + 1.0f) * dy) / dx;
        int u = PAD + ramp_len[r] / 2 + (int)floorf(((float)a - xm) / (float)PX + 0.5f);
        if (u < 0) u = 0;
        if (u + w > strip->w) u = strip->w - w > 0 ? strip->w - w : 0;
        int shift = (a / PX - u) & 3;
        gfx_sprite_part(g, strip, u, 4 * shift + ((y / PX) & 3), w, 1, a, y, PX, tint);
    }

    /* the bright inner edge, along the top and down the lit side */
    if (!s->degrade && rows.n > 5) {
        gfx_rect(g, rows.a[0], rows.y0, rows.b[0] - rows.a[0], PX, rim);
        for (int i = 1; i < rows.n && rows.a[i] <= rows.a[i - 1];) {
            int k = i, step = rows.a[i - 1] - rows.a[i];
            while (k + 1 < rows.n && rows.a[k + 1] == rows.a[i])
                ++k;
            if (k == rows.n - 1 && k > i)
                --k;
            gfx_rect(g, rows.a[i], rows.y0 + i * PX, step > PX ? step : PX, PX * (k - i + 1), rim);
            i = k + 1;
        }
    }
    if (s->n >= 16 && rows.n > 12) { /* round: a shine */
        int h = rows.n * PX, w = rows.b[rows.n / 2] - rows.a[rows.n / 2];
        gfx_sprite_part(g, &art.shine, 0, 0, 5, 4, even((float)rows.a[rows.n / 2] + 0.24f * (float)w),
                        even((float)rows.y0 + 0.2f * (float)h), PX, SC_RGB(0xFFFFFF));
    }
    if (s->glint_on) /* light sweeping over, on a slant */
        for (int i = 1; i + 1 < rows.n; ++i) {
            int y = rows.y0 + i * PX, x = even(s->glint - 0.6f * (float)y), x1 = x + 10;
            if (x < rows.a[i]) x = rows.a[i];
            if (x1 > rows.b[i]) x1 = rows.b[i];
            if (x1 > x)
                gfx_rect(g, x, y, x1 - x, PX, SC_ALPHA(0xFFFFFF, 190));
        }
}

/* Dark glass in a thin frame. */
static void ramp_edge(gfx *g, const mat_shape *s)
{
    float pts[2 * SHAPE_PTS];
    block_rows rows;
    block_cover(pts, soften(s, pts), PX, &rows);
    uint32_t in = material_mix(s->backing ? s->backing : s->ground, SC_RGB(0x0B0820), 0.45);
    uint32_t line = s->keyline ? s->colour : material_mix(s->colour, SC_RGB(0x6A5CB0), 0.55);
    uint32_t low = material_mix(line, SC_RGB(0x2A1F62), 0.6);
    for (int i = 0; i < rows.n; ++i) {
        int y = rows.y0 + i * PX, a = rows.a[i], b = rows.b[i], ia = a + PX, ib = b - PX;
        for (int k = i - 1; k <= i + 1; k += 2) {
            if (k < 0 || k >= rows.n) { ia = ib = b; break; }
            if (rows.a[k] > ia) ia = rows.a[k];
            if (rows.b[k] < ib) ib = rows.b[k];
        }
        gfx_rect(g, a, y, b - a, PX, i < rows.n / 2 ? line : low);
        if (ib > ia)
            gfx_rect(g, ia, y, ib - ia, PX, in);
    }
}

static void ramp_ring(gfx *g, float cx, float cy, float r, float thick, uint32_t argb)
{
    enum { SEGS = 40 };
    float rim[3][2 * SEGS];
    const float at[3] = { r, r - 0.5f * thick, r - 1.5f * thick };
    for (int i = 0; i < SEGS; ++i) {
        float a = 2.0f * PI_F * (float)i / (float)SEGS, c = cosf(a), n = sinf(a);
        for (int k = 0; k < 3; ++k) {
            float d = at[k] > 0.0f ? at[k] : 0.0f;
            rim[k][2 * i] = cx + d * c;
            rim[k][2 * i + 1] = cy + d * n;
        }
    }
    gfx_band(g, rim[0], rim[1], SEGS, argb); /* bright outside, its own shade inside */
    gfx_band(g, rim[1], rim[2], SEGS, SC_ALPHA(material_mix(argb | 0xFF000000u, SC_RGB(0x54428A), 0.6), (argb >> 24) * 2 / 3));
}

static void ramp_burst(gfx *g, float cx, float cy, float size, float dist, uint32_t argb)
{
    if (dist < 1.0f)
        return;
    for (int i = 0; i < 5; ++i) {
        float a = PI_F * (1.1f + 0.2f * (float)i), r = 0.5f * size + dist;
        gfx_sprite_part(g, &art.orb, 0, 0, 7, 7, even(cx + cosf(a) * r - 7.0f), even(cy + sinf(a) * r - 7.0f), PX, argb);
    }
}

/* ---- Scenery ------------------------------------------------------------------------- */

static void tiles(gfx *g, const atlas_rect *r, int w, int y, double scroll, uint32_t tint)
{
    int off = (int)floor(scroll - (double)r->w * floor(scroll / (double)r->w));
    for (int x = -off * PX; x < w; x += r->w * PX)
        gfx_sprite_part(g, r, 0, 0, r->w, r->h, x, y, PX, tint);
}

/* A checkered floor that comes towards you by one row every two beats. */
static void floor_checker(gfx *g, const mat_scene *c, int hz)
{
    enum { ROWS = 9 };
    const float deep = (float)(c->h - hz), mid = 0.5f * (float)c->w, tile = 104.0f;
    double at = 0.5 * c->beats;
    int whole = (int)floor(at), rows = c->degrade ? 5 : ROWS;
    float part = (float)(at - (double)whole);
    gfx_rect(g, 0, hz, c->w, c->h - hz, SC_RGB(0x1A1444));
    for (int k = 0; k < rows; ++k) {
        float z0 = (float)k + 1.0f - part, z1 = z0 + 1.0f; /* near and far edge */
        if (z0 < 0.55f) z0 = 0.55f;
        if (z1 < 1.0f) continue;
        float y0 = (float)(hz + even(deep / z0)), y1 = (float)(hz + even(deep / z1));
        if (y0 <= y1) continue;
        uint32_t tone = material_mix(SC_RGB(0x35297C), SC_RGB(0x4A2272), (double)k / (double)ROWS);
        int cols = (int)(mid * z1 / tile) + 2;
        for (int j = -cols; j < cols; ++j) {
            if ((j + k + whole) & 1)
                continue;
            float l = (float)j * tile, r = l + tile;
            if (mid + r / z0 < 0.0f && mid + r / z1 < 0.0f) continue;
            if (mid + l / z0 > (float)c->w && mid + l / z1 > (float)c->w) continue;
            const float q[8] = { mid + l / z1, y1, mid + r / z1, y1, mid + r / z0, y0, mid + l / z0, y0 };
            gfx_poly(g, q, 4, tone);
        }
    }
}

static void ramp_back(gfx *g, const mat_scene *c)
{
    int hz = c->horizon / PX * PX;
    gfx_clear(g, c->ground);
    tiles(g, &art.sky, c->w, hz - SKY_H * PX, 0.5 * c->beats, SC_RGB(0xFFFFFF)); /* far: a crawl */
    tiles(g, &art.glow, c->w, hz - GLOW_H * PX, 0.0, SC_ALPHA(c->glow, 150));
    tiles(g, &art.hills, c->w, hz - HILL_H * PX, 4.0 * c->beats, SC_RGB(0xFFFFFF)); /* the middle */
    floor_checker(g, c, hz);
    gfx_rect(g, 0, hz, c->w, PX, material_mix(c->glow, SC_RGB(0x63287A), 0.45));
}

/* Three tones from the night to the horizon, each dithered into the next. */
static void ramp_sky(gfx *g, const mat_sky *s)
{
    const int hz = (int)s->horizon / PX * PX;
    const int from[2] = { hz * 9 / 20 / PX * PX, hz - 20 - GLOW_H * PX };
    gfx_clear(g, s->night);
    for (int i = 0; i < 2; ++i) {
        const uint32_t c = material_mix(s->night, s->far, i ? 1.0 : 0.5);
        tiles(g, &art.glow, s->w, from[i], 0.0, c);
        gfx_rect(g, 0, from[i] + GLOW_H * PX, s->w, hz - from[i] - GLOW_H * PX, c);
    }
}

/* Two tones, the light from the top left. */
static void ramp_flat(gfx *g, const float *pts, int n, uint32_t argb, uint32_t ground, int land)
{
    block_rows rows;
    block_rect q[BLOCK_MAX_RECTS];
    block_style st;
    float y0 = pts[1], y1 = y0;
    for (int i = 1; i < n; ++i) {
        if (pts[2 * i + 1] < y0) y0 = pts[2 * i + 1];
        if (pts[2 * i + 1] > y1) y1 = pts[2 * i + 1];
    }
    if (y1 - y0 > (float)(2 * PX * (BLOCK_MAX_ROWS - 1)) || (n == 3 && y1 - y0 > 200.0f)) {
        gfx_poly(g, pts, n, argb); /* light and land over half the screen: like the floor, without pixels */
        return;
    }
    const int px = land || y1 - y0 > 100.0f ? 2 * PX : PX; /* a tall one in larger pixels: a rectangle a row */
    block_cover(pts, n, px, &rows);
    memset(&st, 0, sizeof st);
    st.tiers = 1;
    const int count = block_fill(&rows, &st, q, BLOCK_MAX_RECTS);
    const uint32_t body = land ? argb : material_mix(argb, ground, 0.32);
    for (int i = 0; i < count; ++i) {
        gfx_rect(g, q[i].x, q[i].y, q[i].w, q[i].h, body);
        if (!land && q[i].w > 2 * PX)
            gfx_rect(g, q[i].x, q[i].y, PX, q[i].h, argb);
    }
    if (!land && count > 1)
        gfx_rect(g, q[0].x, q[0].y, q[0].w, PX, argb);
}

static void ramp_shadow(gfx *g, float cx, float feet, float size, float lift)
{
    int i = 0;
    while (i + 1 < SHADOWS && (float)(shadow_w[i] * PX) < 0.95f * size)
        ++i;
    const atlas_rect *r = &art.shadow[i];
    uint32_t a = lift > 2.0f ? 130u : 180u; /* higher up: paler */
    gfx_sprite_part(g, r, 0, 0, r->w, r->h, even(cx) - r->w, even(feet) - r->h + PX, PX, SC_ALPHA(0x06030F, a));
}

/* ---- Effects ------------------------------------------------------------------------- */

static void ramp_ball(gfx *g, const mat_effect *e, float cx, float cy, float r, uint32_t c, double hit)
{
    float pts[32];
    mat_shape s;
    for (int i = 0; i < 16; ++i) {
        const float a = 2.0f * PI_F * ((float)i + 0.5f) / 16.0f;
        pts[2 * i] = cx + r * cosf(a);
        pts[2 * i + 1] = cy + r * sinf(a);
    }
    memset(&s, 0, sizeof s);
    s.pts = pts;
    s.n = 16;
    s.colour = c;
    s.ground = e->ground;
    s.hit = hit;
    s.phase = 1.0;
    s.keyline = 1;
    ramp_fill(g, &s);
}

/* Balls going off into the room, each smaller and dimmer. */
static void ramp_space(gfx *g, const mat_effect *e)
{
    const int u = e->unit;
    for (int i = e->rooms - 1; i >= 0; --i) {
        const fx_square *q = &fx_space_room[i];
        gfx_rect_outline(g, e->x + q->x * u, e->y + q->y * u, q->size * u, q->size * u, PX, SC_ALPHA(theme_dark.sec, 110));
    }
    for (int k = e->repeats; k >= 0; --k) {
        const fx_square *q = &fx_space_shape[k];
        const float r = 0.5f * (float)(q->size * u), cx = (float)(e->x + q->x * u) + r;
        const float cy = (float)(e->y + q->y * u) + r - (k ? 0.0f : (float)even(4.0f * (float)(e->jump * u)));
        if (q->size < 4) {
            gfx_rect(g, (int)(cx - r), (int)(cy - r), q->size * u, q->size * u,
                     material_mix(material_mix(e->accent, e->ground, 0.09 * k), SC_RGB(0xFFFFFF), 0.5 * e->light[k]));
            continue;
        }
        ramp_ball(g, e, cx, cy, r, k ? material_mix(e->accent, e->ground, 0.09 * k) : theme_dark.ink, e->light[k]);
    }
}

/* The hill in the light of the horizon: a bright rim, its foot dithered into the dark. */
static void ramp_hill(gfx *g, const mat_effect *e, const int high[FX_COLUMNS])
{
    const int u = e->unit, w = 2 * u, foot = e->y + FX_UNITS * u;
    const uint32_t rim = material_mix(e->accent, SC_RGB(0xFFFFFF), 0.72);
    for (int i = 0; i < FX_COLUMNS; ++i) {
        const int x = e->x + i * w, h = high[i] * u, low = high[i] < FX_LEVEL ? h : FX_LEVEL * u;
        const int deep = low / PX < GLOW_H ? low / PX : GLOW_H; /* texels of the dither that fit */
        gfx_rect(g, x, foot - low, w, low, theme_dark.ink);
        if (h > low)
            gfx_rect(g, x, foot - h, w, h - low, e->accent);
        gfx_sprite_part(g, &art.glow, i * w / PX % (GLOW_W - 4), GLOW_H - deep, w / PX, deep, x, foot - deep * PX, PX,
                        SC_RGB(0x63287A));
        gfx_rect(g, x, foot - h, w, PX, rim);
        if (i && high[i] > high[i - 1]) /* the side that faces the light */
            gfx_rect(g, x, foot - h, PX, (high[i] - high[i - 1]) * u, rim);
    }
}

static void ramp_tone(gfx *g, const mat_effect *e)
{
    int high[FX_COLUMNS];
    const int u = e->unit, w = 2 * u, foot = e->y + FX_UNITS * u;
    const int gone = fx_tone_heights(e->n, (int)(2.0 * e->lift + 0.5), high);
    ramp_hill(g, e, high);
    for (int i = gone; i < FX_COLUMNS; i += 2)
        gfx_rect(g, e->x + i * w, foot - FX_LEVEL * u, w, PX, theme_dark.sec);
}

static void ramp_pump(gfx *g, const mat_effect *e)
{
    int high[FX_COLUMNS];
    const float r = 0.5f * (float)(FX_KICK * e->unit);
    fx_pump_heights(e->n, high);
    ramp_hill(g, e, high);
    for (int i = 0; i < FX_KICKS; ++i)
        ramp_ball(g, e, (float)(e->x + fx_kick_x(i) * e->unit) + r, (float)(e->y + fx_kick_y(e->n, e->jump) * e->unit) + r,
                  r, e->accent, e->light[0]);
}

static void ramp_effect(gfx *g, const mat_effect *e)
{
    if (e->which == FX_SPACE)
        ramp_space(g, e);
    else if (e->which == FX_PUMP)
        ramp_pump(g, e);
    else
        ramp_tone(g, e);
}

const material material_ramp = {
    "ramp", ramp_pose, ramp_fill, ramp_edge, ramp_ring, ramp_burst, ramp_back, ramp_shadow,
    NULL, NULL, NULL, NULL, ramp_effect, NULL, ramp_sky, ramp_flat, 0, LETTERS_THIN, PLATE_BEVEL, SC_RGB(0x141230), SC_RGB(0xC8467E)
};
