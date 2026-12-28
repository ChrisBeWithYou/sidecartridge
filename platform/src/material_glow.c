/* The glow material, for the wavetable engine: lamps in a dark room. Shapes have soft edges, a
 * fine bright rim, dark glass and a light inside; behind them lie the waves of a table, one
 * behind the other, and a bright line that slides through them as the sound of the chords
 * moves. Everything is made of strips that blend from one colour to another (gfx_shade): the
 * colours of a strip's edges do the softening, there are no textures. See material.h.
 *
 * Without batched geometry a blend is slow and shows steps, so shapes are plain there. */
#include "material.h"
#include "glow_shape.h"
#include "theme.h"

#include <math.h>
#include <string.h>

#define PI_F     3.14159265f
#define WHITE    SC_RGB(0xFFFFFF)
#define ACCENT   SC_RGB(0x5FE3FF)
#define SMALL    28.0f   /* shapes up to this size: only a body and a short halo */
#define FEATHER  1.25f
#define ROUND    48      /* points on the largest circles */
#define FAR_SEGS 36
#define NEAR_SEGS 52

static float s_wave[GLOW_WAVES][GLOW_SAMPLES];

void material_glow_build(void)
{
    glow_waves(s_wave);
}

/* ---- Pieces ------------------------------------------------------------------------- */

static uint32_t faded(uint32_t c, uint32_t alpha)
{
    return (c & 0x00FFFFFFu) | (alpha << 24);
}

static uint32_t alpha_of(double a)
{
    return a <= 0.0 ? 0u : a >= 255.0 ? 255u : (uint32_t)(a + 0.5);
}

/* From outline a, `in` pixels out of the shape's edge, to b, `out` pixels out of it. */
static void rim_strip(gfx *g, const float *pts, int n, float in, float out, uint32_t ci, uint32_t co)
{
    float a[2 * GLOW_PTS], b[2 * GLOW_PTS];
    glow_offset(pts, n, in, a);
    glow_offset(pts, n, out, b);
    gfx_shade(g, a, b, n, 1, ci, co);
}

static void circle(float cx, float cy, float r, int n, float *out)
{
    for (int i = 0; i < n; ++i) {
        const float a = 2.0f * PI_F * (float)i / (float)n;
        out[2 * i] = cx + (r > 0.0f ? r : 0.0f) * cosf(a);
        out[2 * i + 1] = cy + (r > 0.0f ? r : 0.0f) * sinf(a);
    }
}

/* The strip between two circles. */
static void hoop(gfx *g, float cx, float cy, float r0, float r1, int n, uint32_t c0, uint32_t c1)
{
    float a[2 * ROUND], b[2 * ROUND];
    circle(cx, cy, r0, n, a);
    circle(cx, cy, r1, n, b);
    gfx_shade(g, a, b, n, 1, c0, c1);
}

static void bounds(const float *p, int n, float *w, float *h)
{
    float x0 = p[0], x1 = x0, y0 = p[1], y1 = y0;
    for (int i = 1; i < n; ++i) {
        if (p[2 * i] < x0) x0 = p[2 * i];
        if (p[2 * i] > x1) x1 = p[2 * i];
        if (p[2 * i + 1] < y0) y0 = p[2 * i + 1];
        if (p[2 * i + 1] > y1) y1 = p[2 * i + 1];
    }
    *w = x1 - x0;
    *h = y1 - y0;
}

/* A darker c that keeps its glow: the weaker a channel is, the more it loses. Mixed with the
 * ground instead, amber turns to mud. */
static uint32_t deep(uint32_t c, double u)
{
    double top = 1.0;
    uint32_t out = 0xFF000000u;
    for (int sh = 0; sh <= 16; sh += 8)
        if ((double)((c >> sh) & 255u) > top)
            top = (double)((c >> sh) & 255u);
    for (int sh = 0; sh <= 16; sh += 8) {
        const double v = (double)((c >> sh) & 255u);
        out |= (uint32_t)(v * (1.0 - u) * (1.0 - u * (1.0 - v / top)) + 0.5) << sh;
    }
    return out;
}

/* ---- Shapes -------------------------------------------------------------------------- */

static double glow_pose(double d)
{
    return d;
}

static void glow_fill(gfx *g, const mat_shape *s)
{
    float pts[2 * GLOW_PTS], rim[2 * GLOW_PTS], mid[2 * GLOW_PTS], core[2 * GLOW_PTS], w, h, cx, cy;
    const uint32_t edge = material_mix(s->colour, WHITE, 0.6);
    bounds(s->pts, s->n, &w, &h);
    if (w <= SMALL && h <= SMALL) {
        const uint32_t body = material_mix(s->colour, WHITE, 0.25);
        if (!s->degrade)
            rim_strip(g, s->pts, s->n, 0.0f, 6.0f, faded(s->colour, 90), faded(s->colour, 0));
        rim_strip(g, s->pts, s->n, 0.0f, FEATHER, body, faded(body, 0));
        gfx_poly(g, s->pts, s->n, body);
        return;
    }
    const int n = glow_round(s->pts, s->n, pts);
    if (n < 3)
        return;
    glow_offset(pts, n, -glow_inset(pts, n, g->geometry ? 3.4f : 2.0f), rim);
    if (!g->geometry) {
        gfx_poly(g, pts, n, edge);
        gfx_poly(g, rim, n, material_mix(s->colour, WHITE, 0.3 * s->hit));
        return;
    }

    /* light around it: petals only when they are struck */
    const double halo = s->axis ? 150.0 * s->hit : 70.0 + 80.0 * s->hit;
    if (halo >= 4.0 && !(s->degrade && !s->axis))
        rim_strip(g, pts, n, 0.0f, 12.0f + 6.0f * (float)s->hit, faded(s->colour, alpha_of(halo)),
                  faded(s->colour, 0));
    rim_strip(g, pts, n, 0.0f, FEATHER, edge, faded(edge, 0));

    /* the lamp: in the middle, or on a petal's axis, where every beat throws it to the tip */
    glow_centre(pts, n, &cx, &cy);
    if (s->axis) {
        const double beat = s->phase < 1.0 ? (1.0 - s->phase) * (1.0 - s->phase) : 0.0;
        const float at = 0.42f + 0.33f * (float)beat;
        cx = s->bx + (s->tx - s->bx) * at;
        cy = s->by + (s->ty - s->by) * at;
    }
    double white = s->axis ? 0.10 + 0.70 * s->hit : 0.35 + 0.45 * s->hit; /* in the flower light means sound */
    if (s->glint_on) { /* the light that runs over the flower brightens the lamps it meets */
        float d = cx + 0.6f * cy - s->glint;
        if (d < 0.0f) d = -d;
        if (d < 40.0f) white += 0.3 * (1.0 - (double)d / 40.0);
    }
    const uint32_t lamp = material_mix(s->colour, WHITE, white > 0.9 ? 0.9 : white);
    const uint32_t glass = deep(s->colour, 0.50 - 0.34 * s->hit);
    const uint32_t half = material_mix(glass, s->colour, s->axis ? 0.50 + 0.30 * s->hit : 0.70);
    const float bulb = 0.16f * (w < h ? w : h);
    glow_melt(rim, n, cx, cy, 0.62f, bulb, mid);
    glow_melt(rim, n, cx, cy, 0.0f, bulb, core);
    gfx_shade(g, pts, rim, n, 1, edge, glass); /* the rim, soft on both sides */
    gfx_shade(g, rim, mid, n, 1, glass, half);
    gfx_shade(g, mid, core, n, 1, half, lamp);
    gfx_poly(g, core, n, lamp);
}

/* Unlit: dark glass with a thin line around it. */
static void glow_edge(gfx *g, const mat_shape *s)
{
    float pts[2 * GLOW_PTS];
    const int n = glow_round(s->pts, s->n, pts);
    if (n < 3)
        return;
    const int player = s->keyline || !s->backing;
    const uint32_t line = player ? material_mix(s->colour, s->ground, 0.25) : faded(s->colour, 115);
    gfx_poly(g, pts, n, faded(s->ground, 170));
    const float half = player ? 1.0f : 0.0f; /* a player who rests is still easy to find */
    if (player)
        rim_strip(g, pts, n, -half, half, line, line);
    rim_strip(g, pts, n, half, half + 1.4f, line, faded(line, 0));
    rim_strip(g, pts, n, -half - 1.4f, -half, faded(line, 0), line);
}

/* ---- Light without a shape ----------------------------------------------------------- */

static void glow_ring(gfx *g, float cx, float cy, float r, float thick, uint32_t argb)
{
    uint32_t a = argb >> 24;
    if (a > 96u) a = 96u; /* words under it stay readable */
    const uint32_t on = faded(argb, a), off = faded(argb, 0);
    hoop(g, cx, cy, r + 1.0f, r + 2.0f, ROUND, on, off);
    hoop(g, cx, cy, r - 1.0f, r + 1.0f, ROUND, on, on);
    hoop(g, cx, cy, r - 1.0f - 4.0f * thick, r - 1.0f, ROUND, off, faded(argb, a / 2u));
}

static void glow_dot(gfx *g, float cx, float cy, float r, uint32_t argb)
{
    const uint32_t c = argb | 0xFF000000u;
    hoop(g, cx, cy, r, 2.5f * r, 12, faded(argb, 80), faded(argb, 0));
    hoop(g, cx, cy, r, r + 1.0f, 12, c, faded(argb, 0));
    gfx_disc(g, cx, cy, r, 12, material_mix(c, WHITE, 0.35));
}

static void glow_burst(gfx *g, float cx, float cy, float size, float dist, uint32_t argb)
{
    if (dist < 1.0f)
        return;
    for (int i = 0; i < 5; ++i) {
        const float a = PI_F * (1.1f + 0.2f * (float)i), r = 0.5f * size + dist;
        glow_dot(g, cx + cosf(a) * r, cy + sinf(a) * r, 3.0f, argb);
    }
}

static void glow_chosen(gfx *g, float cx, float cy, float r, uint32_t argb)
{
    const uint32_t off = faded(argb, 0);
    hoop(g, cx, cy, r - 8.0f, r, 48, off, faded(argb, 110));
    hoop(g, cx, cy, r + 3.0f, r + 11.0f, 48, faded(argb, 110), off);
    hoop(g, cx, cy, r - 1.0f, r, 48, off, argb);
    hoop(g, cx, cy, r, r + 3.0f, 48, argb, argb);
    hoop(g, cx, cy, r + 3.0f, r + 4.0f, 48, argb, off);
}

static void glow_ray(gfx *g, const float *pts, uint32_t argb)
{
    const float root[4] = { pts[0], pts[1], pts[4], pts[5] };
    const float tip[4] = { pts[2], pts[3], pts[2], pts[3] };
    gfx_shade(g, root, tip, 2, 0, faded(argb, 220), faded(argb, 0));
}

/* A pool of the light on the floor. */
static void glow_shadow(gfx *g, float cx, float feet, float size, float lift)
{
    enum { N = 16 };
    float a[2 * N], b[2 * N];
    if (size > 120.0f)
        return;
    const uint32_t c = ACCENT;
    circle(0.0f, 0.0f, 1.0f, N, a);
    for (int i = 0; i < N; ++i) {
        b[2 * i] = cx;
        b[2 * i + 1] = feet - 3.0f;
        a[2 * i] = cx + 0.7f * size * a[2 * i];
        a[2 * i + 1] = feet - 3.0f + 8.0f * a[2 * i + 1];
    }
    gfx_shade(g, a, b, N, 1, faded(c, 0), faded(c, lift > 2.0f ? 50 : 90));
}

/* ---- The landscape ------------------------------------------------------------------- */

typedef struct table_line {
    float pts[2 * (NEAR_SEGS + 1)];
    int   n;
} table_line;

/* The wave at place k of the table, 0 in front, as it lies on the screen. */
static void lay_line(const mat_scene *c, float k, int segs, table_line *l)
{
    const float base = c->cy + (92.0f - 22.0f * k) * c->scale;
    const float half = (0.62f - 0.043f * k) * (float)c->w; /* two cycles; further off, more fit */
    const float high = (40.0f - 3.0f * k) * c->scale * (0.40f + 0.60f * c->level.loudest);
    const float drift = (float)(0.125 * c->beats - floor(0.125 * c->beats));
    l->n = segs + 1;
    for (int i = 0; i <= segs; ++i) {
        const float u = 2.0f * (float)i / (float)segs - 1.0f, arch = 1.0f - u * u;
        const float x = (0.5f * (float)c->w + 8.0f) * u; /* past both edges of the screen */
        l->pts[2 * i] = 0.5f * (float)c->w + x;
        l->pts[2 * i + 1] = base - high * glow_wave_at(s_wave, k, x / half + 1.0f + drift) -
                            14.0f * c->scale * c->level.bass * arch;
    }
}

/* The strip from `lo` to `hi` pixels above the line. */
static void line_strip(gfx *g, const table_line *l, float lo, float hi, uint32_t cl, uint32_t ch)
{
    float a[2 * (NEAR_SEGS + 1)], b[2 * (NEAR_SEGS + 1)];
    glow_beside(l->pts, l->n, lo, a);
    glow_beside(l->pts, l->n, hi, b);
    gfx_shade(g, a, b, l->n, 0, cl, ch);
}

/* What hangs down from a line, from colour c to colour low. */
static void curtain(gfx *g, const table_line *l, float drop, uint32_t c, uint32_t to)
{
    float low[2 * (NEAR_SEGS + 1)];
    memcpy(low, l->pts, sizeof(float) * 2 * (size_t)l->n);
    for (int i = 0; i < l->n; ++i)
        low[2 * i + 1] += drop;
    gfx_shade(g, l->pts, low, l->n, 0, c, to);
}

static void bright_line(gfx *g, const mat_scene *c, float k)
{
    const uint32_t accent = ACCENT, white = material_mix(accent, WHITE, 0.55);
    table_line l;
    lay_line(c, k, NEAR_SEGS, &l);
    const float core = 0.5f + c->level.drums; /* half of what is solid in it */
    if (g->geometry) {
        if (!c->degrade)
            curtain(g, &l, 40.0f * c->scale, faded(c->glow, 80), faded(c->glow, 0));
        line_strip(g, &l, core, 12.0f, faded(accent, 100), faded(accent, 0));
        line_strip(g, &l, -12.0f, -core, faded(accent, 0), faded(accent, 100));
    }
    line_strip(g, &l, core, core + 1.0f, white, faded(accent, 0));
    line_strip(g, &l, -core - 1.0f, -core, faded(accent, 0), white);
    line_strip(g, &l, -core, core, white, white);
}

/* The chord's light, coming up behind the last ridge. Its hue turns on the way: amber that only
 * fades would pass through brown. */
static void dawn(gfx *g, const mat_scene *c)
{
    static const float up[4] = { 14.0f, -14.0f, -52.0f, -112.0f };
    const double lit = 0.75 + 0.25 * (double)c->level.loudest;
    const uint32_t tone[4] = { faded(c->glow, alpha_of(190.0 * lit)),
                               faded(material_mix(c->glow, SC_RGB(0xE8487C), 0.25), alpha_of(140.0 * lit)),
                               faded(material_mix(c->glow, SC_RGB(0x14323C), 0.65), alpha_of(60.0 * lit)),
                               faded(SC_RGB(0x14323C), 0) };
    const float ridge = c->cy + (92.0f - 22.0f * (float)(GLOW_WAVES - 1)) * c->scale;
    for (int i = 0; i < 3; ++i) {
        const float ya = ridge + up[i] * c->scale, yb = ridge + up[i + 1] * c->scale;
        const float a[4] = { 0.0f, ya, (float)c->w, ya }, b[4] = { 0.0f, yb, (float)c->w, yb };
        gfx_shade(g, a, b, 2, 0, tone[i], tone[i + 1]);
    }
}

static void glow_back(gfx *g, const mat_scene *c)
{
    float where = c->table + 0.35f * c->level.chords;
    where = (float)(GLOW_WAVES - 1) * (where < 0.0f ? 0.0f : where > 1.0f ? 1.0f : where);
    gfx_clear(g, c->ground);
    if (!g->geometry) {
        bright_line(g, c, where);
        return;
    }
    dawn(g, c);
    int drawn = 0;
    for (int k = GLOW_WAVES - 1; k >= 0; --k) {
        if (!drawn && where >= (float)k) {
            bright_line(g, c, where);
            drawn = 1;
        }
        if (c->degrade && (k & 1))
            continue;
        table_line l;
        lay_line(c, (float)k, FAR_SEGS, &l);
        /* lit where the bright line is, and paler into the distance */
        const float off = where > (float)k ? where - (float)k : (float)k - where;
        const double near = off < 2.5f ? 1.0 - (double)off / 2.5 : 0.0;
        const uint32_t line = material_mix(material_mix(SC_RGB(0x3B7F92), SC_RGB(0x2A5666),
                                                        (double)k / (double)(GLOW_WAVES - 1)),
                                           ACCENT, 0.35 * near);
        /* a slope that catches the light at its crest and hides what is behind it */
        const uint32_t slope = material_mix(c->ground, line, 0.46);
        curtain(g, &l, (k ? 38.0f : 60.0f) * c->scale, faded(slope, 240), faded(c->ground, k ? 240 : 0));
        line_strip(g, &l, 0.0f, 1.5f, line, faded(line, 0));
        line_strip(g, &l, -1.5f, 0.0f, faded(line, 0), line);
    }
}

/* A soft light over the horizon, and the dark below it. */
static void glow_sky(gfx *g, const mat_sky *s)
{
    const float w = (float)s->w, hz = s->horizon;
    const float top[4] = { 0.0f, 0.0f, w, 0.0f }, mid[4] = { 0.0f, hz, w, hz }, low[4] = { 0.0f, (float)s->h, w, (float)s->h };
    gfx_clear(g, s->night);
    if (!g->geometry)
        return;
    gfx_shade(g, top, mid, 2, 0, s->night, s->far);
    gfx_shade(g, mid, low, 2, 0, s->far, s->night);
}

/* Dark glass with a thin edge that has the whole colour. */
static void glow_flat(gfx *g, const float *pts, int n, uint32_t argb, uint32_t ground, int land)
{
    float in[2 * GLOW_PTS], out[2 * GLOW_PTS];
    if (land || !g->geometry || n > GLOW_PTS) {
        gfx_poly(g, pts, n, argb);
        return;
    }
    gfx_poly(g, pts, n, material_mix(argb, ground, 0.22));
    glow_offset(pts, n, -glow_inset(pts, n, 1.5f), in);
    glow_offset(pts, n, FEATHER, out);
    gfx_shade(g, pts, in, n, 1, argb, faded(argb, 0));
    gfx_shade(g, pts, out, n, 1, argb, faded(argb, 0));
}

/* ---- Effects ------------------------------------------------------------------------- */

/* A thin tube of light along the sides of a room. */
static void lit_room(gfx *g, const mat_effect *e, const fx_square *q)
{
    const float x0 = (float)(e->x + q->x * e->unit) + 2.0f, y0 = (float)(e->y + q->y * e->unit) + 2.0f;
    const float x1 = x0 + (float)(q->size * e->unit) - 4.0f, y1 = y0 + (float)(q->size * e->unit) - 4.0f;
    const float pts[8] = { x0, y0, x1, y0, x1, y1, x0, y1 };
    const uint32_t line = faded(theme_dark.sec, 130), off = faded(theme_dark.sec, 0);
    rim_strip(g, pts, 4, 0.0f, 1.5f, line, off);
    rim_strip(g, pts, 4, -1.5f, 0.0f, off, line);
}

static void glow_ball(gfx *g, const mat_effect *e, float cx, float cy, float r, uint32_t c, double hit)
{
    float pts[32];
    mat_shape s;
    circle(cx, cy, r, 16, pts);
    memset(&s, 0, sizeof s);
    s.pts = pts;
    s.n = 16;
    s.colour = c;
    s.ground = e->ground;
    s.hit = hit;
    s.phase = 1.0;
    s.keyline = 1;
    glow_fill(g, &s);
}

static void glow_space(gfx *g, const mat_effect *e)
{
    const float u = (float)e->unit;
    for (int i = e->rooms - 1; i >= 0; --i)
        lit_room(g, e, &fx_space_room[i]);
    for (int k = e->repeats; k >= 0; --k) {
        const fx_square *q = &fx_space_shape[k];
        const float r = 0.5f * (float)q->size * u, cx = (float)e->x + (float)q->x * u + r;
        const float cy = (float)e->y + (float)q->y * u + r - (k ? 0.0f : 4.0f * u * (float)e->jump);
        const uint32_t c = k ? material_mix(e->accent, e->ground, 0.09 * k + 0.25 * (1.0 - e->light[k])) : theme_dark.ink;
        if (q->size < 8) {
            glow_dot(g, cx, cy, 0.8f * r, c);
            continue;
        }
        glow_ball(g, e, cx, cy, k ? r : r + 1.0f, c, 0.7 * e->light[k]);
    }
}

/* The hill as light that falls off towards its foot, with one bright line along the top. */
static void glow_hill(gfx *g, const mat_effect *e, const int high[FX_COLUMNS])
{
    table_line l;
    const float u = (float)e->unit, foot = (float)(e->y + FX_UNITS * e->unit);
    const uint32_t white = material_mix(e->accent, WHITE, 0.6);
    float low[2 * (FX_COLUMNS + 2)];
    l.n = FX_COLUMNS + 2;
    for (int i = 0; i < l.n; ++i) {
        const int c = i < 1 ? 0 : i > FX_COLUMNS ? FX_COLUMNS - 1 : i - 1;
        const float x = i < 1 ? 0.0f : i > FX_COLUMNS ? (float)FX_UNITS : 2.0f * (float)c + 1.0f;
        const float peak = high[c] > FX_LEVEL ? 2.0f * (float)e->lift : 0.0f;
        l.pts[2 * i] = low[2 * i] = (float)e->x + x * u;
        l.pts[2 * i + 1] = foot - ((float)high[c] + peak) * u;
        low[2 * i + 1] = foot;
    }
    gfx_shade(g, l.pts, low, l.n, 0, faded(e->accent, 190), faded(e->accent, 12));
    line_strip(g, &l, 1.0f, 7.0f, faded(e->accent, 90), faded(e->accent, 0));
    line_strip(g, &l, 1.0f, 2.0f, white, faded(e->accent, 0));
    line_strip(g, &l, -1.0f, 1.0f, white, white);
}

static void glow_tone(gfx *g, const mat_effect *e)
{
    int high[FX_COLUMNS];
    const float u = (float)e->unit, foot = (float)(e->y + FX_UNITS * e->unit);
    const int gone = fx_tone_heights(e->n, 0, high);
    glow_hill(g, e, high);
    for (int i = gone; i < FX_COLUMNS; i += 2)
        glow_dot(g, (float)e->x + (2.0f * (float)i + 1.0f) * u, foot - (float)FX_LEVEL * u, 1.0f, theme_dark.sec);
}

static void glow_pump(gfx *g, const mat_effect *e)
{
    int high[FX_COLUMNS];
    const float u = (float)e->unit, r = 0.5f * (float)FX_KICK * u;
    fx_pump_heights(e->n, high);
    glow_hill(g, e, high);
    for (int i = 0; i < FX_KICKS; ++i)
        glow_ball(g, e, (float)e->x + (float)fx_kick_x(i) * u + r, (float)e->y + (float)fx_kick_y(e->n, e->jump) * u + r,
                  r, e->accent, 0.7 * e->light[0]);
}

/* Drawn and not baked: this look has no textures. */
static void glow_effect_small(gfx *g, int which, int on, int x, int y)
{
    const uint32_t tint = material_mix(ACCENT, WHITE, 0.35), body = on ? theme_dark.ink : theme_dark.sec;
    const float fx = (float)x, fy = (float)y;
    if (which == FX_SPACE) {
        if (on) {
            gfx_disc(g, fx + 6.5f, fy + 21.0f, 6.5f, 20, body);
            gfx_disc(g, fx + 16.0f, fy + 12.0f, 4.5f, 16, tint);
            gfx_disc(g, fx + 24.0f, fy + 4.0f, 2.5f, 12, tint);
        } else {
            gfx_ring(g, fx + 6.5f, fy + 21.0f, 4.5f, 6.5f, 20, body);
        }
        return;
    }
    if (which == FX_PUMP) {
        static const float dip[7][2] = { { 0, 13 }, { 4, 13 }, { 6, 20 }, { 15, 20 }, { 19, 16 }, { 23, 13 }, { 28, 13 } };
        float up[14], low[14];
        for (int i = 0; i < 7; ++i) {
            up[2 * i] = low[2 * i] = fx + dip[i][0];
            up[2 * i + 1] = fy + dip[i][1];
            low[2 * i + 1] = fy + 28.0f;
        }
        if (on) {
            gfx_shade(g, up, low, 7, 0, body, faded(body, 120));
            gfx_disc(g, fx + 10.5f, fy + 13.5f, 4.5f, 16, tint);
            return;
        }
        for (int i = 0; i < 6; ++i)
            gfx_line(g, up[2 * i], up[2 * i + 1], up[2 * i + 2], up[2 * i + 3], 2.0f, body);
        gfx_line(g, fx + 27.0f, fy + 13.0f, fx + 27.0f, fy + 27.0f, 2.0f, body);
        gfx_line(g, fx + 27.0f, fy + 27.0f, fx + 1.0f, fy + 27.0f, 2.0f, body);
        gfx_line(g, fx + 1.0f, fy + 27.0f, fx + 1.0f, fy + 13.0f, 2.0f, body);
        return;
    }
    static const float top[7][2] = { { 0, 14 }, { 9, 14 }, { 14, 6 }, { 18, 14 }, { 22, 20 }, { 28, 25 }, { 28, 28 } };
    if (on) {
        float up[14], low[14];
        for (int i = 0; i < 7; ++i) {
            up[2 * i] = low[2 * i] = fx + top[i][0];
            up[2 * i + 1] = fy + top[i][1];
            low[2 * i + 1] = fy + 28.0f;
        }
        gfx_shade(g, up, low, 7, 0, body, faded(body, 120));
        gfx_line(g, up[2], up[3], up[4], up[5], 2.0f, tint);
        gfx_line(g, up[4], up[5], up[6], up[7], 2.0f, tint);
        return;
    }
    static const float flat[5][2] = { { 1, 15 }, { 18, 15 }, { 22, 20 }, { 27, 27 }, { 1, 27 } };
    for (int i = 0; i < 5; ++i)
        gfx_line(g, fx + flat[i][0], fy + flat[i][1], fx + flat[(i + 1) % 5][0], fy + flat[(i + 1) % 5][1], 2.0f, body);
}

static void glow_effect(gfx *g, const mat_effect *e)
{
    if (e->which == FX_SPACE)
        glow_space(g, e);
    else if (e->which == FX_PUMP)
        glow_pump(g, e);
    else
        glow_tone(g, e);
}

const material material_glow = {
    "glow", glow_pose, glow_fill, glow_edge, glow_ring, glow_burst, glow_back, glow_shadow,
    glow_chosen, glow_ray, glow_dot, NULL, glow_effect, glow_effect_small, glow_sky, glow_flat, 0, LETTERS_SMOOTH, PLATE_LIT, SC_RGB(0x12161C), ACCENT
};
