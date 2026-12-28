/* The cut material, for the 16-bit sampler: every shape is a recording on the bench, cut into five
 * slices with the dark showing between them. A strike throws the slices sideways, each its own way, and
 * they snap back. Behind it all lies a long recording in columns, cut on every beat, with the piece
 * that plays lit up. Flat tones, one a slice: no texture, no glow. See material.h. */
#include "material.h"
#include "cut_shape.h"
#include "theme.h"

#include <math.h>

#define GROUND  SC_RGB(0x15110F)
#define ACCENT  SC_RGB(0xE0703A)
#define WHITE   SC_RGB(0xFFFFFF)
#define SMALL   26.0f  /* shapes shorter than this are cut with a finer blade */
#define PIECE   16     /* columns of the recording to a beat */

/* Out at once, back in two jerks. */
static double cut_pose(double d)
{
    return d > 0.7 ? 1.0 : d > 0.4 ? 0.45 : d > 0.15 ? 0.15 : 0.0;
}

static float blade(float length)
{
    return length < SMALL ? 1.0f : length < 70.0f ? 2.0f : 3.0f;
}

static void slices(gfx *g, const float *pts, int n, const cut_line *c, float gap, float far, const uint32_t *tone)
{
    float out[2 * CUT_PTS];
    for (int k = 0; k < CUT_SLICES; ++k) {
        const int m = cut_slice(pts, n, c, k, gap, far * cut_jump(k), out);
        if (m)
            gfx_poly(g, out, m, tone[k]);
    }
}

/* A copy moved away from its middle, for a line of ground around the whole. */
static int grown(const float *pts, int n, float by, float *out)
{
    float cx = 0.0f, cy = 0.0f;
    if (n < 3 || n > CUT_PTS - 2)
        return 0;
    for (int i = 0; i < n; ++i) {
        cx += pts[2 * i] / (float)n;
        cy += pts[2 * i + 1] / (float)n;
    }
    for (int i = 0; i < n; ++i) {
        const float dx = pts[2 * i] - cx, dy = pts[2 * i + 1] - cy, r = sqrtf(dx * dx + dy * dy);
        const float u = r > 0.5f ? (r + by) / r : 1.0f;
        out[2 * i] = cx + dx * u;
        out[2 * i + 1] = cy + dy * u;
    }
    return n;
}

static void cut_fill(gfx *g, const mat_shape *s)
{
    cut_line c;
    uint32_t tone[CUT_SLICES], ground[CUT_SLICES];
    float wide[2 * CUT_PTS];
    if (s->n < 3 || s->n > CUT_PTS - 2) {
        gfx_poly(g, s->pts, s->n, s->colour);
        return;
    }
    cut_plan(s->pts, s->n, s->axis, s->bx, s->by, s->tx, s->ty, &c);
    if (s->hit <= 0.02) { /* whole and round, lit from the upper left, in a line of its own colour */
        enum { STEPS = 5 };
        float in[2 * CUT_PTS], mx = 0.0f, my = 0.0f, reach = 0.0f;
        const uint32_t dark = material_mix(SC_RGB(0x000000), s->colour, 0.25);
        if (s->keyline && grown(s->pts, s->n, c.length < SMALL ? 2.0f : 5.0f, wide))
            gfx_poly(g, wide, s->n, dark);
        for (int i = 0; i < s->n; ++i) {
            mx += s->pts[2 * i] / (float)s->n;
            my += s->pts[2 * i + 1] / (float)s->n;
        }
        for (int i = 0; i < s->n; ++i)
            reach = fmaxf(reach, fabsf(s->pts[2 * i] - mx) + fabsf(s->pts[2 * i + 1] - my));
        const double sweep = s->glint_on ? fmax(0.0, 1.0 - fabs((double)(mx + 0.6f * my - s->glint)) / 40.0) : 0.0;
        const double beat = s->phase < 1.0 ? 0.12 * (1.0 - s->phase) : 0.0;
        for (int k = 0; k < (s->degrade ? 3 : STEPS); ++k) {
            const float u = (float)k / (float)(STEPS - 1), small = 1.0f - 0.82f * u, off = 0.09f * reach * u;
            for (int i = 0; i < s->n; ++i) {
                in[2 * i] = mx + (s->pts[2 * i] - mx) * small - off;
                in[2 * i + 1] = my + (s->pts[2 * i + 1] - my) * small - off;
            }
            gfx_poly(g, in, s->n, k == 0 ? material_mix(s->colour, dark, 0.35) : k == 1 ? s->colour
                                  : material_mix(s->colour, WHITE, fmin(0.25 * (double)(k - 1) + beat + 0.4 * sweep, 0.9)));
        }
        return;
    }
    const float gap = blade(c.length), far = (float)s->hit * (c.length < SMALL ? 3.0f : 9.0f);
    for (int k = 0; k < CUT_SLICES; ++k) {
        /* lit from above, or from the tip of a petal; the beat runs through the slices */
        const int up = s->axis ? CUT_SLICES - 1 - k : k;
        tone[k] = up == 0 ? material_mix(s->colour, WHITE, 0.34) : up == 1 ? material_mix(s->colour, WHITE, 0.14)
                : material_mix(s->colour, s->ground, 0.13 * (double)(up - 2));
        if (s->hit > 0.9 || (s->phase < 0.5 && (int)(s->phase * 2.0 * CUT_SLICES) == CUT_SLICES - 1 - up))
            tone[k] = material_mix(tone[k], WHITE, 0.3);
        ground[k] = s->ground;
    }
    if (s->keyline && grown(s->pts, s->n, 3.0f, wide)) {
        if (s->hit > 0.0)
            slices(g, wide, s->n, &c, 0.0f, far, ground);
        else
            gfx_poly(g, wide, s->n, s->ground);
    }
    slices(g, s->pts, s->n, &c, gap, far, tone);
    if (s->glint_on) {
        float x = 0.0f, y = 0.0f;
        for (int i = 0; i < s->n; ++i) {
            x += s->pts[2 * i] / (float)s->n;
            y += s->pts[2 * i + 1] / (float)s->n;
        }
        const float away = fabsf(x + 0.6f * y - s->glint);
        if (away < 40.0f) { /* the light passes a whole slice at a time */
            float out[2 * CUT_PTS];
            const int m = cut_slice(s->pts, s->n, &c, (int)(away / 8.0f), gap, 0.0f, out);
            if (m)
                gfx_poly(g, out, m, material_mix(s->colour, WHITE, 0.6));
        }
    }
}

static void outline(gfx *g, const float *pts, int n, float thick, uint32_t argb)
{
    for (int i = 0; i < n; ++i) {
        const float *p = &pts[2 * i], *q = &pts[2 * ((i + 1) % n)];
        gfx_line(g, p[0], p[1], q[0], q[1], thick, argb);
    }
}

static void cut_edge(gfx *g, const mat_shape *s)
{
    float wide[2 * CUT_PTS];
    if (s->keyline && grown(s->pts, s->n, 3.0f, wide))
        gfx_poly(g, wide, s->n, s->ground);
    if (s->backing)
        gfx_poly(g, s->pts, s->n, s->backing);
    outline(g, s->pts, s->n, s->keyline ? 2.0f : 1.5f, s->colour);
}

/* A wave front in cuts: every other piece of a circle. */
static void cut_ring(gfx *g, float cx, float cy, float r, float thick, uint32_t argb)
{
    enum { PIECES = 20 };
    for (int i = 0; i < PIECES; ++i) {
        const float a = 6.2831853f * (float)i / (float)PIECES, b = a + 6.2831853f * 0.6f / (float)PIECES;
        gfx_line(g, cx + r * cosf(a), cy + r * sinf(a), cx + r * cosf(b), cy + r * sinf(b), thick, argb);
    }
}

/* Slivers of the drum fly off to both sides. */
static void cut_burst(gfx *g, float cx, float cy, float size, float dist, uint32_t argb)
{
    if (dist < 1.0f)
        return;
    for (int i = 0; i < 6; ++i) {
        const float side = i & 1 ? 1.0f : -1.0f, x = cx + side * (0.5f * size + dist * (0.7f + 0.15f * (float)(i / 2)));
        gfx_rect(g, (int)x - 6, (int)(cy - 0.45f * size + 0.3f * size * (float)(i / 2)), 12, 3, argb);
    }
}

/* The recording from edge to edge, standing on the middle line y, `tall` pixels up and down. */
static void recording(gfx *g, int w, int y, int tall, double beats, uint32_t rest, uint32_t lit, uint32_t line)
{
    const int step = w / CUT_COLUMNS > 0 ? w / CUT_COLUMNS : 1;
    const int now = (int)fmod(beats < 0.0 ? 0.0 : beats, (double)(CUT_COLUMNS / PIECE));
    gfx_rect(g, 0, y, w, 1, line);
    for (int i = 0; i * step < w; ++i) {
        const int h = (int)(cut_wave(i) * (float)tall + 0.5f);
        if (i % PIECE != PIECE - 1) /* the cut */
            gfx_rect(g, i * step, y - h, step > 3 ? step - 2 : step, 2 * h + 1, i % CUT_COLUMNS / PIECE == now ? lit : rest);
    }
}

static void cut_back(gfx *g, const mat_scene *c)
{
    gfx_clear(g, c->ground);
    const int tall = c->horizon * 2 / 5, y = c->horizon - tall / 2;
    recording(g, c->w, y, tall, c->beats, material_mix(c->ground, c->glow, 0.09),
              material_mix(c->ground, c->glow, 0.17 + 0.08 * c->bar), material_mix(c->ground, c->glow, 0.2));
    if (c->feet > 0 && c->feet < c->h) { /* the bench the players stand on, with a mark a beat */
        gfx_rect(g, 0, c->feet, c->w, 2, material_mix(c->ground, ACCENT, 0.35));
        for (int i = 0; i <= 16 && !c->degrade; ++i)
            gfx_rect(g, i * c->w / 16 - (i == 16 ? 2 : 0), c->feet + 2, 2, i % 4 ? 5 : 10, material_mix(c->ground, ACCENT, 0.35));
    }
}

static void cut_shadow(gfx *g, float cx, float feet, float size, float lift)
{
    if (size > 120.0f)
        return;
    enum { N = 16 };
    float pts[2 * N];
    for (int k = 0; k < 2; ++k) { /* round, darker in the middle */
        const float r = size * (lift > 2.0f ? 0.42f : 0.58f) * (k ? 0.7f : 1.0f);
        for (int i = 0; i < N; ++i) {
            pts[2 * i] = cx + r * cosf(6.2831853f * (float)i / (float)N);
            pts[2 * i + 1] = feet + 0.2f * r * sinf(6.2831853f * (float)i / (float)N);
        }
        gfx_poly(g, pts, N, SC_ALPHA(0x080E18, 90));
    }
}

static void cut_window(gfx *g, const SDL_Rect *r, double beats)
{
    const int step = 5, n = r->w / step, mid = r->y + r->h / 2;
    const int now = (int)fmod(beats < 0.0 ? 0.0 : beats, (double)(CUT_COLUMNS / PIECE));
    gfx_rect(g, r->x, r->y, r->w, r->h, GROUND);
    for (int i = 0; i < n; ++i) {
        const int h = (int)(cut_wave(i) * 0.42f * (float)r->h);
        if (i % PIECE != PIECE - 1)
            gfx_rect(g, r->x + i * step, mid - h, step - 2, 2 * h + 1,
                     material_mix(GROUND, ACCENT, i % CUT_COLUMNS / PIECE == now ? 0.32 : 0.16));
    }
}

static void cut_sky(gfx *g, const mat_sky *s)
{
    enum { BANDS = 5 };
    const int hz = (int)s->horizon > 0 ? (int)s->horizon : s->h / 2;
    gfx_clear(g, s->night);
    for (int k = 1; k < BANDS; ++k)
        gfx_rect(g, 0, hz * k / BANDS + 1, s->w, hz * (k + 1) / BANDS - hz * k / BANDS - 2,
                 material_mix(s->night, s->far, (double)k / (double)(BANDS - 1)));
    gfx_rect(g, 0, hz, s->w, s->h - hz, s->far);
}

static void cut_flat(gfx *g, const float *pts, int n, uint32_t argb, uint32_t ground, int land)
{
    cut_line c;
    if (land || n > CUT_PTS - 2) {
        gfx_poly(g, pts, n, argb);
        return;
    }
    cut_plan(pts, n, 0, 0.0f, 0.0f, 0.0f, 0.0f, &c);
    uint32_t tone[CUT_SLICES];
    for (int k = 0; k < CUT_SLICES; ++k)
        tone[k] = material_mix(argb, ground, 0.09 * (double)k);
    slices(g, pts, n, &c, c.length < SMALL ? 1.0f : 2.0f, 0.0f, tone);
}

const material material_cut = {
    "cut", cut_pose, cut_fill, cut_edge, cut_ring, cut_burst, cut_back, cut_shadow,
    NULL, NULL, NULL, cut_window, NULL, NULL, cut_sky, cut_flat, 0, LETTERS_THIN, PLATE_CELLS, GROUND, ACCENT
};
