/* The worlds behind the flowers. See flower_world.h. No SDL. */
#include "flower_world.h"
#include "motion.h"

#include <math.h>
#include <string.h>

#define PI_F 3.14159265f

/* Places are given as on a picture of 640 x 480, whose flower stands at (320, 208). */
#define HOME_X 320.0f
#define HOME_Y 208.0f

typedef struct maker {
    const flower_look *k;
    const world_view *v;
    world_piece *out;
    int n, max;
} maker;

/* ---- Colours --------------------------------------------------------------------- */

float world_luminance(uint32_t c)
{
    static const float part[3] = { 0.0722f, 0.7152f, 0.2126f };
    float sum = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float x = (float)((c >> (8 * i)) & 255u) / 255.0f;
        sum += part[i] * x * x * (0.8f + 0.2f * x); /* close to the usual curve, without a pow */
    }
    return sum;
}

static uint32_t mix(uint32_t a, uint32_t b, float u)
{
    uint32_t out = 0xFF000000u;
    for (int sh = 0; sh <= 16; sh += 8) {
        const float x = (float)((a >> sh) & 255u), y = (float)((b >> sh) & 255u);
        out |= (uint32_t)(x + (y - x) * u + 0.5f) << sh;
    }
    return out;
}

uint32_t world_tone(uint32_t ground, uint32_t tint, float u, float most)
{
    uint32_t c = mix(ground, tint, u);
    while (u > 0.0f && world_luminance(c) > most) {
        u = u > 0.02f ? u - 0.02f : 0.0f;
        c = mix(ground, tint, u);
    }
    return c;
}

float world_limit(const world_view *v, const float *pts, int n)
{
    /* the piece's box against the flower's circle and the two corners */
    float x0 = pts[0], x1 = x0, y0 = pts[1], y1 = y0;
    for (int i = 1; i < n; ++i) {
        const float x = pts[2 * i], y = pts[2 * i + 1];
        x0 = x < x0 ? x : x0;
        x1 = x > x1 ? x : x1;
        y0 = y < y0 ? y : y0;
        y1 = y > y1 ? y : y1;
    }
    if (y0 < 112.0f && y1 > 12.0f && (x0 < 250.0f || x1 > (float)v->w - 250.0f))
        return WORLD_WORDS;
    const float dx = x0 > v->cx ? x0 - v->cx : x1 < v->cx ? v->cx - x1 : 0.0f;
    const float dy = y0 > v->cy ? y0 - v->cy : y1 < v->cy ? v->cy - y1 : 0.0f, r = FLOWER_REACH * v->scale;
    return dx * dx + dy * dy < r * r ? WORLD_DIM : WORLD_WING;
}

/* ---- Pieces ---------------------------------------------------------------------- */

static float at_x(const maker *m, float x) { return m->v->cx + (x - HOME_X) * m->v->scale; }
static float at_y(const maker *m, float y) { return m->v->cy + (y - HOME_Y) * m->v->scale; }

static void piece(maker *m, const float *pts, int n, uint32_t tint, float u, float most, int land)
{
    if (m->n >= m->max)
        return;
    world_piece *p = &m->out[m->n++];
    const float limit = world_limit(m->v, pts, n);
    memcpy(p->pts, pts, sizeof(float) * 2 * (size_t)n);
    p->n = n;
    p->land = land;
    p->colour = world_tone(m->k->night, tint, u, most < limit ? most : limit);
}

static void box(maker *m, float x0, float y0, float x1, float y1, uint32_t tint, float u, float most, int land)
{
    const float pts[8] = { x0, y0, x1, y0, x1, y1, x0, y1 };
    if (x1 > x0 && y1 > y0)
        piece(m, pts, 4, tint, u, most, land);
}

/* A straight piece `thick` wide from a to b. */
static void bar(maker *m, float ax, float ay, float bx, float by, float thick, uint32_t tint, float u)
{
    const float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy);
    if (len < 0.5f)
        return;
    const float nx = -dy / len * 0.5f * thick, ny = dx / len * 0.5f * thick;
    const float pts[8] = { ax + nx, ay + ny, bx + nx, by + ny, bx - nx, by - ny, ax - nx, ay - ny };
    piece(m, pts, 4, tint, u, 1.0f, 0);
}

static float world_horizon(const flower_look *k, const world_view *v)
{
    static const float y[] = { 320.0f, 344.0f, 312.0f, 296.0f, 320.0f };
    return v->cy + (y[k->place] - HOME_Y) * v->scale;
}

/* ---- Sights ---------------------------------------------------------------------- */

static void peak(maker *m, float x, float foot, float wide, float high, float u)
{
    const float s = m->v->scale, off = (flower_hash((uint32_t)(int)x, 5u) - 0.5f) * 0.3f * wide;
    const float pts[6] = { x + off * s, foot - high * s, x + 0.5f * wide * s, foot, x - 0.5f * wide * s, foot };
    piece(m, pts, 3, m->k->accent_a, u, 1.0f, 0);
}

/* Where far peak i of n stands and how high it is: the middle stays free for the flower. */
static void far_peak(const maker *m, int i, float *x, float *wide, float *high)
{
    const float n = (float)m->k->far_n, u = n > 1.0f ? 2.0f * (float)i / (n - 1.0f) - 1.0f : 0.0f;
    const float off = u < 0.0f ? -u : u, near = 1.0f - fabsf(off - 0.45f) / 0.55f;
    const float own = flower_hash((uint32_t)i, 11u);
    if (m->k->place == PLACE_VOID) {
        *x = at_x(m, HOME_X + 268.0f * u);
        *wide = 40.0f + 20.0f * own;
        *high = 46.0f + 74.0f * near * (0.85f + 0.15f * own);
    } else { /* ridges */
        *x = at_x(m, HOME_X + 0.42f * 640.0f * u);
        *wide = 170.0f + 60.0f * own;
        *high = 34.0f + 26.0f * own;
    }
}

static void near_peak(const maker *m, int i, float *x, float *high)
{
    const int second = i / 2;
    const float in = (second ? 104.0f : 40.0f) * m->v->scale;
    *x = i & 1 ? (float)m->v->w - in : in;
    *high = second ? 170.0f : 236.0f;
}

/* A fence: posts and two rails a side. */
static void fence(maker *m, float light)
{
    const float s = m->v->scale, top = at_y(m, 304.0f), foot = at_y(m, 372.0f);
    const int a_side = m->k->near_n / 2;
    for (int right = 0; right < 2; ++right) {
        const float from = right ? (float)m->v->w - 140.0f * s : 0.0f;
        for (int r = 0; r < 2; ++r) {
            const float y = top + (14.0f + 24.0f * (float)r) * s;
            box(m, from, y, from + 140.0f * s, y + 5.0f * s, m->k->accent_b, 0.42f + light, 1.0f, 0);
        }
        for (int i = 0; i < a_side; ++i) {
            const float in = (18.0f + 46.0f * (float)i) * s, x = right ? (float)m->v->w - in : in;
            box(m, x - 6.0f * s, top + 4.0f * s * flower_hash((uint32_t)i, 3u), x + 6.0f * s, foot, m->k->accent_b,
                0.58f + light, 1.0f, 0);
        }
    }
}

/* From the tips of the peaks when the drums are loud. */
static void sparks(maker *m)
{
    const double t = m->v->hit;
    if (t < 0.0 || t >= 300.0)
        return;
    const float s = m->v->scale, up = 60.0f * (float)ease_out(t / 300.0), u = 1.0f - 0.8f * (float)(t / 300.0);
    for (int i = 0; i < m->k->far_n + m->k->near_n && i < 12; ++i) {
        float x, y, wide, high;
        if (i < m->k->far_n) {
            far_peak(m, i, &x, &wide, &high);
            y = world_horizon(m->k, m->v) - high * s;
        } else {
            near_peak(m, i - m->k->far_n, &x, &high);
            y = (float)m->v->feet - high * s;
        }
        x += (flower_hash((uint32_t)i, 21u) - 0.5f) * 40.0f * s * (float)(t / 300.0);
        y -= up * s * (0.6f + 0.4f * flower_hash((uint32_t)i, 22u));
        box(m, x - 3.0f, y - 3.0f, x + 3.0f, y + 3.0f, m->k->accent_b, u, 1.0f, 0);
    }
}

/* What stands in the wings, and the weather. */
static void sides(maker *m, float light, float size)
{
    if (m->v->degrade)
        return;
    for (int i = 0; m->k->near == SIGHT_PEAKS && i < m->k->near_n; ++i) {
        float x, high;
        near_peak(m, m->k->near_n - 1 - i, &x, &high);
        peak(m, x, (float)m->v->feet, i < m->k->near_n / 2 ? 76.0f * size : 92.0f * size, high * size, 0.52f + light);
    }
    if (m->k->near == SIGHT_POSTS)
        fence(m, light);
    if (m->k->weather == WEATHER_SPARKS)
        sparks(m);
}

/* ---- The stem -------------------------------------------------------------------- */

int flower_props(const flower_look *k, const world_view *v, world_piece *out, int max)
{
    maker m = { k, v, out, 0, max };
    if (k->place != PLACE_CHIP)
        sides(&m, 0.18f * v->level.drums, 0.6f); /* they must not hide the place */
    return m.n;
}

int flower_stem(const flower_look *k, const world_view *v, float x, float y, world_piece *out, int max)
{
    maker m = { k, v, out, 0, max };
    float at[7][2];
    int n = 0;
    if (k->stem == STEM_NONE)
        return 0;
    const float foot = (float)v->feet + 6.0f, s = v->scale;
#define STOP(px, py) (at[n][0] = (px), at[n][1] = (py), ++n)
    if (k->arc < 0) { /* up in the left wing, over, and down to the centre; clear of the words */
        const float left = at_x(&m, 96.0f), high = k->stem == STEM_BENT ? 300.0f : 190.0f;
        STOP(left, foot);
        STOP(left, at_y(&m, high));
        STOP(left + 14.0f * s, at_y(&m, 150.0f));
        STOP(left + 56.0f * s, at_y(&m, 124.0f));
        STOP(left + 134.0f * s, at_y(&m, 118.0f));
        STOP(x - 32.0f * s, at_y(&m, 128.0f));
        STOP(x, y);
    } else if (k->stem == STEM_BENT) {
        STOP(x - 20.0f * s, foot);
        STOP(x + 8.0f * s, at_y(&m, 330.0f));
        STOP(x, y);
    } else if (k->stem == STEM_VINE) {
        for (int i = 0; i < 7; ++i)
            STOP(x + (i < 6 ? 16.0f * s * (float)((i & 1) * 2 - 1) : 0.0f), foot + (y - foot) * (float)i / 6.0f);
    } else {
        STOP(x, foot);
        STOP(x, y);
    }
#undef STOP
    for (int i = 0; i + 1 < n; ++i) { /* a little over the end, so the joints close */
        const float dx = at[i + 1][0] - at[i][0], dy = at[i + 1][1] - at[i][1], len = sqrtf(dx * dx + dy * dy) + 0.01f;
        bar(&m, at[i][0], at[i][1], at[i + 1][0] + 3.0f * s * dx / len, at[i + 1][1] + 3.0f * s * dy / len, 10.0f * s, k->accent_b, 0.5f);
    }
    for (int i = 0; i < k->leaves; ++i) { /* on its first piece */
        float pts[2 * PETAL_PTS];
        const float ly = at_y(&m, 300.0f + (k->arc < 0 ? -40.0f : 60.0f) * (float)i + (k->arc < 0 ? 0.0f : 40.0f));
        const float u = (ly - at[0][1]) / (at[1][1] - at[0][1]), lx = at[0][0] + (at[1][0] - at[0][0]) * u;
        flower_petal(PETAL_LANCE, lx, ly, (i & 1 ? -1.0f : 1.0f) * 0.9f, 2.0f * s, 60.0f * s, 12.0f * s, 0.0f, pts);
        piece(&m, pts, PETAL_PTS, k->accent_b, 0.6f, 1.0f, 0);
    }
    return m.n;
}
