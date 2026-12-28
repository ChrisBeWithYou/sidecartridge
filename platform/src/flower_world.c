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

/* ---- The land -------------------------------------------------------------------- */

float world_horizon(const flower_look *k, const world_view *v)
{
    static const float y[] = { 320.0f, 344.0f, 312.0f, 296.0f, 320.0f };
    return v->cy + (y[k->place] - HOME_Y) * v->scale;
}

static float water_y(const maker *m, int i) /* line i of 9: further apart towards you */
{
    return world_horizon(m->k, m->v) + ((float)i * 8.0f + (float)(i * (i - 1))) * m->v->scale;
}

static void land(maker *m)
{
    const world_view *v = m->v;
    const float hz = world_horizon(m->k, v), w = (float)v->w, h = (float)v->h, s = v->scale;
    const uint32_t a = m->k->accent_a;
    switch (m->k->place) {
    case PLACE_VOID:
        box(m, 0.0f, (float)v->feet + 6.0f, w, h, a, 0.25f, 0.03f, 1);
        break;
    case PLACE_FIELD: { /* one low hill */
        float pts[2 * WORLD_PTS];
        const int top = WORLD_PTS - 2;
        for (int i = 0; i < top; ++i) {
            const float u = 2.0f * (float)i / (float)(top - 1) - 1.0f;
            pts[2 * i] = 0.5f * w + 0.5f * w * u;
            pts[2 * i + 1] = hz + 22.0f * s * u * u;
        }
        pts[2 * top] = w;
        pts[2 * top + 1] = h;
        pts[2 * top + 2] = 0.0f;
        pts[2 * top + 3] = h;
        piece(m, pts, WORLD_PTS, a, 0.38f, 0.03f, 1);
        break;
    }
    case PLACE_WATER:
        box(m, 0.0f, hz, w, h, a, 0.28f, 0.022f, 1);
        break;
    case PLACE_HALL:
        box(m, 0.0f, hz, w, h, a, 0.30f, 0.026f, 1);
        break;
    default:
        break;
    }
}

/* What lies on the land, in front of what stands behind it. */
static void surface(maker *m)
{
    const world_view *v = m->v;
    const float hz = world_horizon(m->k, v), w = (float)v->w, s = v->scale;
    const float lit = 0.45f + 0.25f * (float)v->bar;
    if (m->k->place == PLACE_HALL)
        box(m, 0.0f, hz, w, hz + 3.0f, m->k->accent_a, lit, 1.0f, 0);
    if (m->k->place != PLACE_WATER)
        return;
    for (int i = 0; i < 9; ++i) {
        const float stir = v->ripple ? 2.0f * s * sinf(PI_F * (float)(2.0 * v->at) + 1.9f * (float)i) : 0.0f;
        const float y = water_y(m, i) + stir;
        if (y < (float)v->h)
            box(m, 0.0f, y, w, y + 3.0f, m->k->accent_a, i ? 0.55f : lit + 0.1f, 1.0f, 0);
    }
    for (int i = 0; i < 5; ++i) { /* the flower's colour, smeared over it; the bass spreads it */
        const float half = (104.0f - 17.0f * (float)i) * s * (1.0f + 0.22f * v->level.bass), y = water_y(m, i) + 5.0f * s;
        const float side = 5.0f * s * (float)((i & 1) * 2 - 1);
        box(m, v->cx - half + side, y, v->cx + half + side, y + (3.0f + (float)i) * s, v->hue, 0.25f, 1.0f, 0);
    }
}

int flower_waterline(const flower_look *k, const world_view *v, world_piece *out)
{
    maker m = { k, v, out, 0, 1 };
    if (k->place != PLACE_WATER || k->arc == 360)
        return 0;
    const float y = water_y(&m, 0), half = 44.0f * v->scale;
    box(&m, v->cx - half, y, v->cx + half, y + 3.0f, k->accent_a, 0.8f, 1.0f, 0);
    return m.n;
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

static void arches(maker *m, float lift)
{
    const float s = m->v->scale, foot = world_horizon(m->k, m->v) - lift;
    for (int i = 0; i < m->k->far_n; ++i) {
        const float x = at_x(m, HOME_X + 120.0f * ((float)i - 0.5f * (float)(m->k->far_n - 1)));
        for (int in = 0; in < 2; ++in) { /* the frame, then the night in its opening */
            float pts[2 * WORLD_PTS];
            const float half = (in ? 36.0f : 45.0f) * s, spring = foot - 144.0f * s;
            const int round = WORLD_PTS - 2;
            for (int k = 0; k < round; ++k) {
                const float a = PI_F * (float)k / (float)(round - 1);
                pts[2 * k] = x - half * cosf(a);
                pts[2 * k + 1] = spring - half * sinf(a);
            }
            pts[2 * round] = x + half;
            pts[2 * round + 1] = foot;
            pts[2 * round + 2] = x - half;
            pts[2 * round + 3] = foot;
            piece(m, pts, WORLD_PTS, m->k->accent_a, in ? 0.0f : 0.5f, 0.03f, in);
        }
    }
}

static void sun(maker *m, float lift)
{
    float pts[2 * WORLD_PTS];
    const float s = m->v->scale, y = world_horizon(m->k, m->v), r = 140.0f * s; /* it has to look over a flower that lies on the water */
    for (int i = 0; i < WORLD_PTS; ++i) { /* the half above the horizon */
        const float a = PI_F * (float)i / (float)(WORLD_PTS - 1);
        pts[2 * i] = m->v->cx - r * cosf(a);
        pts[2 * i + 1] = y - (r + lift) * sinf(a);
    }
    piece(m, pts, WORLD_PTS, m->k->accent_b, 0.5f, 1.0f, 0);
}

static void beams(maker *m)
{
    const world_view *v = m->v;
    const float x = v->cx, y = at_y(m, -40.0f), down = world_horizon(m->k, v) - y, n = (float)m->k->far_n;
    for (int i = 0; i < m->k->far_n; ++i) {
        const float off = (float)i - 0.5f * (n - 1.0f), a = off * 24.0f * PI_F / 180.0f, half = 7.0f * PI_F / 180.0f;
        /* the chord's colour runs through them from the middle outwards */
        const double u = motion_progress(v->turned, 70.0 * (double)fabsf(off), 160.0);
        const uint32_t c = mix(m->k->accent_a, mix(v->hue_old, v->hue, (float)u), 0.55f);
        const float pts[6] = { x, y, x + down * tanf(a + half), y + down, x + down * tanf(a - half), y + down };
        piece(m, pts, 3, c, 0.22f + 0.10f * (float)v->pulse, 0.04f, 0);
    }
}

static void tiles(maker *m, float light)
{
    const float side = 56.0f * m->v->scale, top = world_horizon(m->k, m->v) - 4.0f * side, gap = 2.0f;
    const int turn = (int)floor(m->v->at) & 1, rows = 4, cols = m->k->near_n / (2 * rows);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols; ++c) {
            if ((r + c + turn) & 1)
                continue; /* the dark ones are the wall */
            const float x = 8.0f + (float)c * side, y = top + (float)r * side, q = (float)m->v->w - x - side;
            box(m, x + gap, y + gap, x + side - gap, y + side - gap, m->k->accent_a, 0.42f + light, 1.0f, 0);
            box(m, q + gap, y + gap, q + side - gap, y + side - gap, m->k->accent_a, 0.42f + light, 1.0f, 0);
        }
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
    if (m->k->near == SIGHT_TILES && size >= 1.0f) /* a floor of lights: in a place it would hang in the air */
        tiles(m, light);
    else if (m->k->near == SIGHT_POSTS)
        fence(m, light);
    if (m->k->weather == WEATHER_SPARKS)
        sparks(m);
}

int flower_world(const flower_look *k, const world_view *v, world_piece *out, int max)
{
    maker m = { k, v, out, 0, max };
    if (k->place == PLACE_CHIP)
        return 0;
    const float lift = 4.0f * v->level.bass * v->scale, light = 0.18f * v->level.drums;
    if (k->far == SIGHT_SUN)
        sun(&m, lift);
    else if (k->far == SIGHT_BEAMS)
        beams(&m);
    else if (k->far == SIGHT_ARCHES)
        arches(&m, 0.0f);
    for (int i = 0; k->far == SIGHT_PEAKS && i < k->far_n; ++i) {
        float x, wide, high;
        far_peak(&m, i, &x, &wide, &high);
        peak(&m, x, world_horizon(k, v) + (k->place == PLACE_VOID ? 0.0f : 20.0f * v->scale), wide, high + lift / v->scale, 0.42f);
    }
    land(&m);
    surface(&m);
    sides(&m, light, 1.0f);
    return m.n;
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
