/* The cycle material, for the two-operator FM engine. The cards that chip sat on went with pictures of 256
 * colours, and the cheapest way to make such a picture move was to leave it alone and move its palette. So
 * every shape is five bands of one hue, and the light wanders through them once a beat, from the inside out;
 * behind them a plasma of coarse cells and a road of stripes do the same. See material.h. */
#include "material.h"
#include "cycle_shape.h"
#include "theme.h"

#include <math.h>

#define GROUND  SC_RGB(0x0C1018)
#define ACCENT  SC_RGB(0x57C785)
#define WHITE   SC_RGB(0xFFFFFF)
#define CELL    16
#define ROWS    14

/* A strike goes in eight steps, as a palette does. */
static double cycle_pose(double d)
{
    return ceil(d * 8.0) / 8.0;
}

static float middle(const float *pts, int n, int axis)
{
    float s = 0.0f;
    for (int i = 0; i < n; ++i)
        s += pts[2 * i + axis];
    return s / (float)n;
}

/* The palette's place in a beat; at rest where nothing plays. */
static int beat_step(double phase)
{
    return phase < 1.0 ? (int)(phase * (double)CYCLE_BANDS) : 0;
}

static void bands(gfx *g, const mat_shape *s, float cx, float cy)
{
    const int on = beat_step(s->phase);
    const int count = s->degrade ? 3 : CYCLE_BANDS;
    float p[2 * CYCLE_POINTS];
    double up = 0.45 * s->hit;
    if (s->glint_on) {
        const double away = fabs((double)(cx + 0.6f * cy - s->glint));
        up = away < 40.0 ? fmax(up, 0.6 * (1.0 - away / 40.0)) : up;
    }
    for (int b = 0; b < count; ++b) {
        /* the inside leads: what is there now is further out a step later */
        const double tone = (double)cycle_tone(CYCLE_BANDS - b, on, CYCLE_BANDS);
        const uint32_t c = tone < 0.5 ? material_mix(s->colour, s->ground, 0.34 * (1.0 - 2.0 * tone))
                                      : material_mix(s->colour, WHITE, 0.34 * (2.0 * tone - 1.0));
        cycle_inset(s->pts, s->n, cx, cy, b, p);
        gfx_poly(g, p, s->n, material_mix(c, WHITE, up));
    }
}

static void outline(gfx *g, const mat_shape *s, float thick, uint32_t argb)
{
    for (int i = 0, j = s->n - 1; i < s->n; j = i++)
        gfx_line(g, s->pts[2 * j], s->pts[2 * j + 1], s->pts[2 * i], s->pts[2 * i + 1], thick, argb);
}

static void cycle_fill(gfx *g, const mat_shape *s)
{
    if (s->n < 3)
        return;
    if (s->keyline)
        outline(g, s, 5.0f, s->ground);
    if (s->n > CYCLE_POINTS) {
        gfx_poly(g, s->pts, s->n, s->colour);
        return;
    }
    /* a petal's bands start near its root, the others' in the middle */
    const float cx = s->axis ? s->bx + 0.35f * (s->tx - s->bx) : middle(s->pts, s->n, 0);
    const float cy = s->axis ? s->by + 0.35f * (s->ty - s->by) : middle(s->pts, s->n, 1);
    bands(g, s, cx, cy);
}

static void cycle_edge(gfx *g, const mat_shape *s)
{
    if (s->n < 3)
        return;
    if (s->keyline)
        outline(g, s, 5.0f, s->ground);
    if (s->backing)
        gfx_poly(g, s->pts, s->n, s->backing);
    if (!s->degrade && s->n <= CYCLE_POINTS) { /* one band of it is left */
        float p[2 * CYCLE_POINTS];
        const float cx = middle(s->pts, s->n, 0), cy = middle(s->pts, s->n, 1);
        const uint32_t c = material_mix(s->colour, s->backing ? s->backing : s->ground, 0.6);
        cycle_inset(s->pts, s->n, cx, cy, 2, p);
        for (int i = 0, j = s->n - 1; i < s->n; j = i++)
            gfx_line(g, p[2 * j], p[2 * j + 1], p[2 * i], p[2 * i + 1], 1.0f, c);
    }
    outline(g, s, s->keyline ? 2.0f : 1.5f, s->colour);
}

/* Three rings, each a shade further on. */
static void cycle_ring(gfx *g, float cx, float cy, float r, float thick, uint32_t argb)
{
    const uint32_t a = argb >> 24;
    for (int k = 0; k < 3; ++k) {
        const float in = r - 2.0f * thick * (float)k;
        if (in > thick)
            gfx_ring(g, cx, cy, in - 0.5f * thick, in + 0.5f * thick, 32, SC_ALPHA(argb, a * (uint32_t)(3 - k) / 3u));
    }
}

/* Square sparks. */
static void cycle_burst(gfx *g, float cx, float cy, float size, float dist, uint32_t argb)
{
    if (dist < 1.0f)
        return;
    for (int i = 0; i < 8; ++i) {
        const float a = 6.2831853f * ((float)i + 0.25f) / 8.0f, r = 0.5f * size + dist * (i & 1 ? 0.7f : 1.0f);
        const int px = i & 1 ? 4 : 6;
        gfx_rect(g, (int)(cx + r * cosf(a)) - px / 2, (int)(cy + r * sinf(a)) - px / 2, px, px, argb);
    }
}

/* The plasma in (x, y, w, h), cells of one colour in a row drawn as one. */
static void plasma(gfx *g, int x, int y, int w, int h, int cell, int on, const uint32_t *tone)
{
    const int across = w / cell;
    for (int j = 0; j * cell < h; ++j) {
        const int tall = h - j * cell < cell ? h - j * cell : cell;
        for (int i = 0, from = 0, was = -1; i * cell <= w; ++i) {
            const int c = i * cell < w ? cycle_plasma(i, j, across) : -1;
            if (c == was)
                continue;
            if (was >= 0) {
                const int k = (int)(cycle_tone(was, on, CYCLE_COLOURS) * (float)(CYCLE_COLOURS / 2) + 0.5f);
                const int end = i * cell < w ? i * cell : w;
                gfx_rect(g, x + from * cell, y + j * cell, end - from * cell, tall, tone[k]);
            }
            from = i;
            was = c;
        }
    }
}

/* Stripes across, coming towards us. */
static void road(gfx *g, int x, int y, int w, int h, int on, const uint32_t *tone)
{
    for (int k = 0; k < ROWS; ++k) {
        const int a = (int)(cycle_row(k, ROWS) * (float)h), b = (int)(cycle_row(k + 1, ROWS) * (float)h);
        if (b > a)
            gfx_rect(g, x, y + a, w, b - a, tone[(int)(cycle_tone(k, on, CYCLE_COLOURS) * (float)(CYCLE_COLOURS / 2) + 0.5f)]);
    }
}

/* The dark half of a palette: tone 0 the ground, the last `most` of the way to the colour. */
static void shades(uint32_t *tone, uint32_t ground, uint32_t colour, double most)
{
    for (int k = 0; k <= CYCLE_COLOURS / 2; ++k)
        tone[k] = material_mix(ground, colour, most * (double)k / (double)(CYCLE_COLOURS / 2));
}

static int clock_of(double beats, double steps)
{
    return beats > 0.0 ? (int)fmod(floor(beats * steps), (double)CYCLE_COLOURS) : 0;
}

static void cycle_back(gfx *g, const mat_scene *c)
{
    uint32_t tone[CYCLE_COLOURS / 2 + 1];
    gfx_clear(g, c->ground);
    shades(tone, c->ground, c->glow, 0.21 + 0.05 * c->bar);
    plasma(g, 0, 0, c->w, c->horizon, c->degrade ? 2 * CELL : CELL, clock_of(c->beats, 2.0), tone);
    gfx_rect(g, 0, c->horizon, c->w, 2, material_mix(c->ground, c->glow, 0.34));
    shades(tone, c->ground, c->glow, 0.12);
    road(g, 0, c->horizon + 2, c->w, c->h - c->horizon - 2, clock_of(c->beats, 4.0), tone);
}

static void cycle_shadow(gfx *g, float cx, float feet, float size, float lift)
{
    if (size > 120.0f)
        return;
    const int w = (int)(size * (lift > 2.0f ? 0.7f : 0.95f));
    gfx_rect(g, (int)cx - w / 2, (int)feet - 1, w, 4, SC_RGB(0x05070B));
    gfx_rect(g, (int)cx - w / 3, (int)feet - 3, 2 * (w / 3), 8, SC_RGB(0x05070B));
}

static void cycle_window(gfx *g, const SDL_Rect *r, double beats)
{
    uint32_t tone[CYCLE_COLOURS / 2 + 1];
    const int hz = r->h * 2 / 3;
    gfx_clip(g, r);
    shades(tone, GROUND, ACCENT, 0.30);
    plasma(g, r->x, r->y, r->w, hz, 8, clock_of(beats, 2.0), tone);
    shades(tone, GROUND, ACCENT, 0.20);
    road(g, r->x, r->y + hz, r->w, r->h - hz, clock_of(beats, 4.0), tone);
    gfx_clip(g, NULL);
}

/* The sky in even stripes from night to far, as many as a palette has to spare. */
static void cycle_sky(gfx *g, const mat_sky *s)
{
    const int hz = s->horizon > 0.0f ? (int)s->horizon : s->h / 2;
    gfx_clear(g, s->far);
    for (int k = 0; k < CYCLE_COLOURS; ++k) {
        const int a = hz * k / CYCLE_COLOURS, b = hz * (k + 1) / CYCLE_COLOURS;
        gfx_rect(g, 0, a, s->w, b - a, material_mix(s->night, s->far, (double)k / (double)CYCLE_COLOURS));
    }
}

static void cycle_flat(gfx *g, const float *pts, int n, uint32_t argb, uint32_t ground, int land)
{
    float p[2 * CYCLE_POINTS];
    if (n < 3)
        return;
    if (land || n > CYCLE_POINTS) {
        gfx_poly(g, pts, n, argb);
        return;
    }
    gfx_poly(g, pts, n, material_mix(argb, ground, 0.3));
    cycle_inset(pts, n, middle(pts, n, 0), middle(pts, n, 1), 2, p);
    gfx_poly(g, p, n, argb);
}

const material material_cycle = {
    "cycle", cycle_pose, cycle_fill, cycle_edge, cycle_ring, cycle_burst, cycle_back, cycle_shadow,
    NULL, NULL, NULL, cycle_window, NULL, NULL, cycle_sky, cycle_flat, 0, LETTERS_WIDE, PLATE_STAIRS, GROUND, ACCENT
};
