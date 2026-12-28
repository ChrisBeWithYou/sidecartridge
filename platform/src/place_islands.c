/* The 64-bit cart era's place: islands in the sky on a clear morning. That machine shaded everything softly and
 * hid what was far in a bright fog; its worlds were round and cheerful and its camera swung. The players stand
 * on a meadow, and the light under the islands is the chord's. See place.h. */
#include "place.h"
#include "place_shape.h"
#include "theme.h"

#include <math.h>

#define TURN 6.2831853f

static void ellipse(float cx, float cy, float rx, float ry, int n, float *out)
{
    for (int i = 0; i < n; ++i) {
        out[2 * i] = cx + rx * cosf(TURN * (float)i / (float)n);
        out[2 * i + 1] = cy + ry * sinf(TURN * (float)i / (float)n);
    }
}

/* Something round and soft: `argb` in the middle, nothing at the edge. */
static void puff(gfx *g, float cx, float cy, float rx, float ry, uint32_t argb)
{
    enum { N = 16 };
    float in[2 * N], out[2 * N];
    ellipse(cx, cy, 0.35f * rx, 0.35f * ry, N, in);
    ellipse(cx, cy, rx, ry, N, out);
    gfx_poly(g, in, N, argb);
    gfx_shade(g, in, out, N, 1, argb, SC_ALPHA(argb, 0));
}

/* A solid round thing, lit from the upper left. */
static void ball(gfx *g, float cx, float cy, float rx, float ry, uint32_t dark, uint32_t light)
{
    enum { N = 16 };
    float in[2 * N], out[2 * N];
    ellipse(cx - 0.25f * rx, cy - 0.3f * ry, 0.4f * rx, 0.35f * ry, N, in);
    ellipse(cx, cy, rx, ry, N, out);
    gfx_shade(g, in, out, N, 1, light, dark);
    gfx_poly(g, in, N, light);
}

/* An island: its top is an ellipse around (x, y), w half its width; `fog` of it is lost in the distance. */
static void isle(gfx *g, const mat_scene *c, int which, float x, float y, float w, double fog, int fall)
{
    enum { N = 20 };
    const uint32_t mist = SC_RGB(ISLE_FOG), grass = material_mix(SC_RGB(ISLE_GRASS), mist, fog), light = material_mix(SC_RGB(ISLE_LIGHT), mist, fog);
    const uint32_t rock = material_mix(SC_RGB(ISLE_ROCK), mist, fog), low = material_mix(SC_RGB(ISLE_LOW), mist, fog);
    float a[2 * ISLE_POINTS], b[2 * ISLE_POINTS], top[2 * N];
    puff(g, x, y + 0.95f * w, 1.1f * w, 0.42f * w, SC_ALPHA(c->glow, (uint32_t)(190.0 * (1.0 - fog))));
    for (int i = 0; i < ISLE_POINTS; ++i) {
        a[2 * i] = x - w + 2.0f * w * (float)i / (float)(ISLE_POINTS - 1);
        a[2 * i + 1] = y;
        b[2 * i] = x + 0.86f * (a[2 * i] - x);
        b[2 * i + 1] = y + 0.1f * w + w * isle_rock(which, i);
    }
    gfx_shade(g, a, b, ISLE_POINTS, 0, rock, low);
    ellipse(x, y + 0.05f * w, 1.04f * w, 0.24f * w, N, top);
    gfx_poly(g, top, N, material_mix(grass, low, 0.45));
    ball(g, x, y - 0.03f * w, 1.04f * w, 0.21f * w, grass, light);
    if (fall) {
        const int fx = (int)(x + (float)fall * 0.55f * w), y0 = (int)(y + 0.08f * w), tall = (int)(1.3f * w);
        gfx_rect(g, fx - 6, y0, 12, tall, SC_RGB(ISLE_FALL));
        for (int i = 0; i < 5; ++i) { /* it runs */
            const int at = (int)fmod(20.0 * (double)i + 32.0 * c->beats, (double)(tall - 10));
            gfx_rect(g, fx - 4 + 5 * (i & 1), y0 + at, 3, 10, SC_RGB(0x8CD0D8));
        }
        puff(g, (float)fx, (float)(y0 + tall), 20.0f, 9.0f, SC_ALPHA(ISLE_FALL, 200));
    }
    for (int i = 0; i < (w > 40.0f ? 2 : 1); ++i) {
        const float tx = x + w * (w > 40.0f ? (i ? 0.28f : -0.45f) * (fall < 0 ? -1.0f : 1.0f) : 0.0f), t = w * (i ? 0.4f : 0.5f);
        gfx_rect(g, (int)(tx - 0.08f * t), (int)(y - 0.45f * t), (int)(0.16f * t) + 1, (int)(0.45f * t), low);
        ball(g, tx, y - 0.78f * t, 0.45f * t, 0.42f * t, material_mix(grass, low, 0.35), light);
    }
}

static void islands(gfx *g, const mat_scene *c)
{
    const float swing = sinf(TURN * (float)fmod(c->beats / 16.0, 1.0)), low = (float)c->feet, sink = 4.0f * c->level.bass;
    float a[2 * ISLE_POINTS], b[2 * ISLE_POINTS];
    gfx_clear(g, SC_RGB(ISLE_FOG));
    const float t0[4] = { 0.0f, 0.0f, (float)c->w, 0.0f }, t1[4] = { 0.0f, low - 140.0f, (float)c->w, low - 140.0f };
    gfx_shade(g, t0, t1, 2, 0, SC_RGB(ISLE_SKY), SC_RGB(ISLE_FOG));
    static const struct { float x, up, w, fog, bob; } far[3] = { { -88.0f, 120.0f, 24.0f, 0.72f, 8.0f }, { 104.0f, 136.0f, 20.0f, 0.78f, 16.0f }, { 10.0f, 88.0f, 30.0f, 0.62f, 32.0f } };
    for (int i = 0; i < 3 && !c->degrade; ++i)
        isle(g, c, i, c->cx + far[i].x + 8.0f * swing, low - far[i].up + 3.0f * sinf(TURN * (float)fmod(c->beats / (double)far[i].bob, 1.0)), far[i].w, (double)far[i].fog, 0);
    static const float cloud[4][3] = { { -170.0f, 48.0f, 84.0f }, { 150.0f, 40.0f, 92.0f }, { -20.0f, 28.0f, 70.0f }, { 250.0f, 60.0f, 64.0f } };
    for (int i = 0; i < 4 && !c->degrade; ++i)
        puff(g, c->cx + cloud[i][0] + 4.0f * swing, low - cloud[i][1], cloud[i][2], 24.0f, SC_ALPHA(0xE2F4F6, (uint32_t)(70.0f + 110.0f * c->level.loudest)));
    isle(g, c, 3, c->cx - 246.0f - 14.0f * swing, low - 172.0f + sink + 3.0f * sinf(TURN * (float)fmod(c->beats / 8.0, 1.0)), 66.0f, 0.0, 1);
    isle(g, c, 4, c->cx + 252.0f - 14.0f * swing, low - 194.0f + sink + 3.0f * sinf(TURN * (float)fmod(0.5 + c->beats / 12.0, 1.0)), 62.0f, 0.0, -1);
    for (int i = 0; i < ISLE_POINTS; ++i) { /* the meadow, highest in the middle */
        const float u = 2.0f * (float)i / (float)(ISLE_POINTS - 1) - 1.0f;
        a[2 * i] = b[2 * i] = 0.5f * (float)c->w * (1.0f + u);
        a[2 * i + 1] = low - 24.0f + 16.0f * u * u;
        b[2 * i + 1] = (float)c->h;
    }
    gfx_shade(g, a, b, ISLE_POINTS, 0, SC_RGB(ISLE_LIGHT), SC_RGB(0x3E8A4A));
}

static uint32_t ground(int hue)
{
    (void)hue;
    return SC_RGB(ISLE_EDGE);
}

static uint32_t wave(int hue)
{
    (void)hue;
    return SC_RGB(0xE2F4F6);
}

static void plate(gfx *g, int x, int y, int w, int h, int hue)
{
    (void)hue;
    place_round(g, x, y, w, h, 22, SC_RGB(0x08090C));
}

const mat_place place_islands = { "sky islands", islands, ground, wave, plate, SC_RGB(ISLE_EMPTY), 0, 0 };
