/* The tone material and its place, for the four-channel 4-bit wave engine. Its machine had one ink in four
 * tones on a small light screen, so this is the one light picture of all the chips, and the whole of it takes
 * the ink of the chord. Colour tells nothing here: a stated tone is dark with a light line in it, an added one
 * light in a thick outline, a struck one as dark as it gets, and the players are told apart by their shapes.
 * Everywhere else (the band page, the next chord on its plate) the ground is dark, and a shape has four tones
 * of its own colour instead. See material.h and place.h. */
#include "block_shape.h"
#include "material.h"
#include "place.h"
#include "place_shape.h"
#include "theme.h"

#include <string.h>

#define PX     2
#define POINTS 40
#define GROUND SC_RGB(0x161C38)
#define ACCENT SC_RGB(0x88A0BC)

static double tone_pose(double d)
{
    return d > 0.6 ? 1.0 : d > 0.2 ? 0.5 : 0.0;
}

static void rects(gfx *g, const block_rect *q, int n, uint32_t argb)
{
    for (int i = 0; i < n; ++i)
        gfx_rect(g, q[i].x, q[i].y, q[i].w, q[i].h, argb);
}

/* The shape drawn in to u of its size, or grown by px, in one tone. */
static void layer(gfx *g, const float *pts, int n, float u, int px, uint32_t argb)
{
    float in[2 * POINTS] = { 0.0f }, mx = 0.0f, my = 0.0f;
    block_rows rows;
    block_rect q[BLOCK_MAX_RECTS];
    block_style st;
    if (n < 3 || n > POINTS)
        return;
    for (int i = 0; i < n; ++i) {
        mx += pts[2 * i] / (float)n;
        my += pts[2 * i + 1] / (float)n;
    }
    for (int i = 0; i < n; ++i) {
        in[2 * i] = mx + (pts[2 * i] - mx) * u;
        in[2 * i + 1] = my + (pts[2 * i + 1] - my) * u;
    }
    float y0 = in[1], y1 = in[1];
    for (int i = 1; i < n; ++i) {
        if (in[2 * i + 1] < y0) y0 = in[2 * i + 1];
        if (in[2 * i + 1] > y1) y1 = in[2 * i + 1];
    }
    block_cover(in, n, y1 - y0 > (float)(PX * (BLOCK_MAX_ROWS - 2)) ? 2 * PX : PX, &rows);
    memset(&st, 0, sizeof st);
    st.tiers = 1;
    rects(g, q, px > 0 ? block_grow(&rows, px, q, BLOCK_MAX_RECTS) : block_fill(&rows, &st, q, BLOCK_MAX_RECTS), argb);
}

/* The tones a shape is drawn in. */
static const tone_ink *tones(const mat_shape *s, tone_ink *own)
{
    const tone_ink *ink = tone_ink_on(s->ground);
    if (ink)
        return ink;
    own->tone[TONE_LIGHT] = material_mix(s->colour, SC_RGB(0xFFFFFF), 0.6);
    own->tone[TONE_MID] = s->colour;
    own->tone[TONE_DARK] = material_mix(s->colour, s->ground, 0.5);
    own->tone[TONE_DARKEST] = s->ground;
    return own;
}

/* Bone and other near whites: the added tones, and the drummer. */
static int pale(uint32_t c)
{
    return ((c >> 16) & 255u) > 200u && ((c >> 8) & 255u) > 200u && (c & 255u) > 200u;
}

static void tone_fill(gfx *g, const mat_shape *s)
{
    tone_ink own;
    const tone_ink *k = tones(s, &own);
    const int on_paper = k != &own, light = pale(s->colour), hit = s->hit > 0.9 ? 2 : s->hit > 0.3 ? 1 : 0;
    uint32_t body = k->tone[on_paper ? TONE_DARK : TONE_MID], line = k->tone[TONE_LIGHT], heart = k->tone[on_paper ? TONE_MID : TONE_DARK];
    if (light && on_paper) {
        body = k->tone[TONE_LIGHT];
        line = k->tone[TONE_MID];
        heart = k->tone[TONE_LIGHT];
    }
    if (hit == 2) { /* struck: turned round, the heart light */
        body = k->tone[on_paper ? TONE_DARKEST : TONE_LIGHT];
        line = k->tone[on_paper ? TONE_LIGHT : TONE_DARK];
        heart = k->tone[TONE_LIGHT];
    } else if (hit == 1) {
        heart = k->tone[TONE_LIGHT];
    }
    if (s->keyline)
        layer(g, s->pts, s->n, 1.0f, light ? 6 : 4, k->tone[TONE_DARKEST]);
    layer(g, s->pts, s->n, 1.0f, 0, body);
    if (s->degrade)
        return;
    layer(g, s->pts, s->n, 0.80f, 0, line);
    layer(g, s->pts, s->n, 0.68f, 0, body);
    layer(g, s->pts, s->n, 0.34f, 0, heart);
}

static void tone_edge(gfx *g, const mat_shape *s)
{
    tone_ink own;
    const tone_ink *k = tones(s, &own);
    const int on_paper = k != &own;
    if (on_paper) {
        layer(g, s->pts, s->n, 1.0f, 2, k->tone[s->keyline ? TONE_DARK : TONE_MID]);
        layer(g, s->pts, s->n, 1.0f, 0, k->tone[TONE_LIGHT]);
    } else {
        layer(g, s->pts, s->n, 1.0f, 2, k->tone[TONE_DARK]);
        layer(g, s->pts, s->n, 1.0f, 0, s->backing ? s->backing : s->ground);
    }
}

/* A square front with cut corners. */
static void tone_ring(gfx *g, float cx, float cy, float r, float thick, uint32_t argb)
{
    const int x = (int)cx & ~1, y = (int)cy & ~1, h = (int)r & ~3, t = thick < 6.0f ? 2 : 4, cut = (h * 3 / 10) & ~3;
    if (h < 16)
        return;
    gfx_rect(g, x - h + cut, y - h, 2 * (h - cut), t, argb);
    gfx_rect(g, x - h + cut, y + h - t, 2 * (h - cut), t, argb);
    gfx_rect(g, x - h, y - h + cut, t, 2 * (h - cut), argb);
    gfx_rect(g, x + h - t, y - h + cut, t, 2 * (h - cut), argb);
    for (int i = 0; i < cut; i += 4)
        for (int k = 0; k < 4; ++k)
            gfx_rect(g, k & 1 ? x + h - cut + i : x - h + cut - i - 4, k & 2 ? y + h - i - 4 : y - h + i, 4, 4, argb);
}

static void tone_burst(gfx *g, float cx, float cy, float size, float dist, uint32_t argb)
{
    static const float dir[6][2] = { { -1.0f, -0.4f }, { -0.7f, -0.9f }, { -0.2f, -1.1f }, { 0.2f, -1.1f }, { 0.7f, -0.9f }, { 1.0f, -0.4f } };
    if (dist < 1.0f)
        return;
    for (int i = 0; i < 6; ++i) {
        const float r = 0.5f * size + dist;
        const int x = (int)(cx + dir[i][0] * r) & ~1, y = (int)(cy + dir[i][1] * r) & ~1;
        gfx_rect(g, x - 5, y - 5, 10, 10, GROUND);
        gfx_rect(g, x - 3, y - 3, 6, 6, argb);
    }
}

static void tone_dot(gfx *g, float cx, float cy, float r, uint32_t argb)
{
    const int h = (int)(r + 1.0f) & ~1;
    gfx_rect(g, ((int)cx & ~1) - h, ((int)cy & ~1) - h, 2 * h, 2 * h, argb);
}

static void tone_sky(gfx *g, const mat_sky *s)
{
    gfx_clear(g, s->night);
}

static void tone_flat(gfx *g, const float *pts, int n, uint32_t argb, uint32_t ground, int land)
{
    const tone_ink *ink = tone_ink_on(ground);
    (void)land;
    layer(g, pts, n, 1.0f, 0, ink ? ink->tone[TONE_MID] : argb);
}

const material material_tone = {
    "tone", tone_pose, tone_fill, tone_edge, tone_ring, tone_burst,
    NULL, NULL, NULL, NULL, tone_dot, NULL, NULL, NULL, tone_sky, tone_flat, 4, LETTERS_THIN, PLATE_STAIRS, GROUND, ACCENT
};

/* ---- Paper hills --------------------------------------------------------------------- */

/* A line of hills: runs of one height, a line in `line` along the top, thinner ones below it like the levels
 * on a map, down to y1. */
static void hills(gfx *g, int w, int feet, int on, int (*high)(int x), int y1, int edge, int gap, uint32_t body, uint32_t line,
                  uint32_t level)
{
    for (int x = -(on % PAPER_CELL); x < w;) {
        const int h = high((x + on) % PAPER_PERIOD);
        int x1 = x + PAPER_CELL;
        while (x1 < w && high((x1 + on) % PAPER_PERIOD) == h)
            x1 += PAPER_CELL;
        const int y = feet - h;
        gfx_rect(g, x, y, x1 - x, y1 - y, body);
        if (edge)
            gfx_rect(g, x, y, x1 - x, edge, line);
        for (int q = y + gap; q < y1; q += gap)
            gfx_rect(g, x, q, x1 - x, edge ? 4 : 2, level);
        x = x1;
    }
}

static void tree(gfx *g, int x, int y, int swing, uint32_t c)
{
    gfx_rect(g, x - 4, y - 32, 8, 34, c);
    for (int k = 0; k < 3; ++k)
        for (int i = 0; i < 6; ++i) { /* one of three skirts, in steps, the topmost leaning with the bar */
            const int half = (i + 1) * (22 - 5 * k) / 3 & ~1;
            gfx_rect(g, x - half + (k == 2 ? swing : 0), y - 68 - 26 * k + 8 * i, 2 * half, 8, c);
        }
}

static void signpost(gfx *g, int x, int y, uint32_t c)
{
    gfx_rect(g, x - 4, y - 96, 8, 98, c);
    gfx_rect(g, x - 28, y - 98, 52, 18, c);
    for (int i = 0; i < 4; ++i)
        gfx_rect(g, x + 24 + 4 * i, y - 105 + 4 * i, 4, 32 - 8 * i, c);
}

static void bird(gfx *g, int x, int y, int up, uint32_t c)
{
    for (int i = 0; i < 4; ++i) {
        const int dy = up ? -3 * i : i;
        gfx_rect(g, x - 4 - 4 * i, y + dy, 4, 4, c);
        gfx_rect(g, x + 4 * i, y + dy, 4, 4, c);
    }
}

static void paper(gfx *g, const mat_scene *c)
{
    const tone_ink *k = tone_ink_on(c->ground);
    const int near_on = place_scroll(c->beats, 16, PX), far_on = place_scroll(c->beats, 4, PX), beat = (int)c->beats;
    if (!k)
        k = tone_ink_of(0);
    gfx_clear(g, k->tone[TONE_LIGHT]);
    /* birds at the sides while it is loud */
    static const int at[6][2] = { { -250, 264 }, { 240, 276 }, { 268, 264 }, { -222, 240 }, { -274, 226 }, { 214, 236 } };
    for (int i = 0; i < 6 && (float)i < 7.0f * c->level.loudest; ++i)
        bird(g, c->w / 2 + at[i][0], c->feet - at[i][1], (beat + i) & 1, k->tone[TONE_DARK]);
    hills(g, c->w, c->feet, far_on, paper_far, c->feet - 20, 0, c->degrade ? 40 : 14, k->tone[TONE_MID], 0, k->tone[TONE_LIGHT]);
    /* something by the path every 160 pixels; paler where it passes behind the flower */
    for (int i = near_on / 160, x = 80 - near_on % 160; x < c->w + 64; x += 160, ++i) {
        const float away = ((float)x - c->cx) / c->scale;
        const uint32_t tone = k->tone[away > -150.0f && away < 150.0f ? TONE_MID : TONE_DARK];
        const int y = c->feet - paper_near((x + near_on) % PAPER_PERIOD) + 4;
        if (i % 4 == 2)
            signpost(g, x, y, tone);
        else if (i % 4 != 3)
            tree(g, x, y, (beat / 4) & 1 ? 2 : -2, tone);
    }
    hills(g, c->w, c->feet, near_on, paper_near, c->h, 6, 16, k->tone[TONE_MID], k->tone[TONE_DARK], k->tone[TONE_LIGHT]);
}

static uint32_t paper_ground(int hue)
{
    return tone_ink_of(hue)->tone[TONE_LIGHT];
}

static uint32_t paper_wave(int hue)
{
    return tone_ink_of(hue)->tone[TONE_DARK];
}

static void paper_plate(gfx *g, int x, int y, int w, int h, int hue)
{
    const tone_ink *k = tone_ink_of(hue);
    gfx_rect(g, x, y, w, h, k->tone[TONE_DARKEST]);
    gfx_rect_outline(g, x + 4, y + 4, w - 8, h - 8, PX, k->tone[TONE_DARK]);
}

const mat_place place_paper = { "paper hills", paper, paper_ground, paper_wave, paper_plate, 0, 1, 1 };
