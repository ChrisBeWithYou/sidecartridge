/* The geometry and motion of the chord flower. See flower_look.h. No SDL. */
#include "flower_look.h"
#include "motion.h"

#include <math.h>

#define PI_F 3.14159265f
#define RAD  (PI_F / 180.0f)

const flower_look flower_soul = { FLOWER_SOUL };

/* ---- Shapes ------------------------------------------------------------------------ */

/* A point is not quite one: the soft looks need every side of an outline to have a direction. */
static const float station[PETAL_STATIONS] = { 0.0f, 0.18f, 0.42f, 0.64f, 0.82f, 0.94f, 1.0f };
static const float wide_at[PETAL_OUTLINES][PETAL_STATIONS] = {
    [PETAL_SPOON]  = { 0.42f, 0.70f, 0.94f, 1.0f, 0.86f, 0.58f, 0.26f },
    [PETAL_ROUND]  = { 0.30f, 0.74f, 1.0f, 1.0f, 0.80f, 0.50f, 0.20f },
    [PETAL_SHELL]  = { 0.14f, 0.40f, 0.72f, 0.94f, 1.0f, 0.80f, 0.46f },
    [PETAL_WEDGE]  = { 0.20f, 0.344f, 0.536f, 0.712f, 0.856f, 0.952f, 1.0f },
    [PETAL_PADDLE] = { 0.55f, 0.80f, 0.96f, 1.0f, 1.0f, 1.0f, 1.0f },
    [PETAL_STRAP]  = { 0.80f, 0.92f, 1.0f, 1.0f, 0.94f, 0.74f, 0.40f },
    [PETAL_LANCE]  = { 0.30f, 0.68f, 1.0f, 0.80f, 0.44f, 0.15f, 0.004f },
    [PETAL_DROP]   = { 0.50f, 0.90f, 1.0f, 0.82f, 0.50f, 0.19f, 0.004f },
    [PETAL_BLADE]  = { 1.0f, 0.92f, 0.76f, 0.56f, 0.32f, 0.12f, 0.004f },
    [PETAL_KITE]   = { 0.10f, 0.37f, 0.73f, 1.0f, 0.51f, 0.18f, 0.004f },
};

void flower_petal(int outline, float cx, float cy, float a, float r0, float r1, float hw, float lean,
                  float pts[2 * PETAL_PTS])
{
    const float *wide = wide_at[outline >= 0 && outline < PETAL_OUTLINES ? outline : PETAL_SPOON];
    const float dx = sinf(a), dy = -cosf(a), aside = lean != 0.0f ? tanf(lean) * (r1 - r0) : 0.0f;
    for (int i = 0; i < PETAL_STATIONS; ++i) {
        const float r = r0 + (r1 - r0) * station[i], w = hw * wide[i], s = aside * station[i];
        const int o = PETAL_PTS - 1 - i;
        pts[2 * i] = cx + dx * r - dy * (s + w); /* a shear, so it stays convex */
        pts[2 * i + 1] = cy + dy * r + dx * (s + w);
        pts[2 * o] = cx + dx * r - dy * (s - w);
        pts[2 * o + 1] = cy + dy * r + dx * (s - w);
    }
}

float flower_petal_width(const flower_look *k, int n)
{
    static const float usual[SC_MAX_CHORD_NOTES + 1] = { 0, 38, 38, 38, 35, 31, 27 };
    if (n < 1 || n > SC_MAX_CHORD_NOTES)
        return 0.0f;
    const float w = usual[n] * k->width, least = n > 5 ? 11.0f : 13.0f;
    return w < least ? least : w;
}

float flower_drop(const flower_look *k)
{
    if (k->arc == 360)
        return 0.0f;
    return k->arc < 0 ? -FLOWER_SHIFT : k->place == PLACE_WATER ? FLOWER_AFLOAT : FLOWER_SHIFT;
}

float flower_longest(const flower_look *k)
{
    static const float answer[] = { 12.0f, 18.0f, 0.0f, 0.0f, 4.0f }, tip[] = { 0.0f, 0.0f, 6.0f, 16.0f, 14.0f };
    return FLOWER_REACH / (1.0f + k->swell) - answer[k->note] - tip[k->tip];
}

float flower_angle(const flower_look *k, int i, int n, int root)
{
    if (k->arc == 360)
        return 2.0f * PI_F / (float)n * (float)i;
    /* the root in the middle, then right, left, right; an even number stands half a step to the left */
    const int rank = i == root ? 0 : i < root ? i + 1 : i;
    const float unit = fabsf((float)k->arc) / (float)n * RAD;
    float a = unit * (float)(rank & 1 ? (rank + 1) / 2 : -(rank / 2));
    if (!(n & 1))
        a -= 0.5f * unit;
    return k->arc < 0 ? PI_F - a : a;
}

float flower_added_angle(const flower_look *k, int j, int n, int added)
{
    const int tone = j % n, second = j >= n;
    /* with room for all of them they stand right between two petals */
    const int middle = k->added != ADDED_BETWEEN && k->empty == EMPTY_NONE && 2 * added <= n;
    if (k->arc == 360) {
        const float step = 2.0f * PI_F / (float)n;
        if (!middle)
            return ((float)j + 0.5f) * 0.5f * step;
        const float a = ((float)tone + 0.5f) * step;
        return second ? 2.0f * PI_F - a : a;
    }
    const float unit = fabsf((float)k->arc) / (float)n * RAD;
    float a = ((float)tone + (middle && (n & 1) ? 0.5f : 0.5f * (float)!middle)) * unit * (middle ? 1.0f : 0.5f);
    if (middle && !(n & 1))
        a += unit; /* the one in the middle would be alone */
    if (second)
        a = -a;
    return k->arc < 0 ? PI_F - a : a;
}

float flower_hash(uint32_t a, uint32_t b)
{
    uint32_t x = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu;
    x ^= x >> 15;
    x *= 0x2C1B3C6Du;
    x ^= x >> 12;
    x *= 0x297A2D39u;
    x ^= x >> 15;
    return (float)(x >> 8) / 16777216.0f;
}

void flower_rough(const flower_look *k, int i, float *angle, float *length)
{
    *angle = 0.0f;
    *length = 1.0f;
    if (k->rough <= 0.0f)
        return;
    *angle = 7.0f * RAD * k->rough * (2.0f * flower_hash((uint32_t)i, 1u) - 1.0f);
    *length = 1.0f - 0.10f * k->rough * flower_hash((uint32_t)i, 2u);
}

/* ---- Motion ------------------------------------------------------------------------- */

void flower_answer(const flower_look *k, double u, petal_answer *out)
{
    const float f = (float)u;
    out->longer = out->lean = 0.0f;
    out->wider = 1.0f;
    if (u <= 0.0)
        return;
    switch (k->note) {
    case NOTE_SNAP: /* out at once, too far back, home */
        out->longer = f > 0.5f ? -6.0f + 48.0f * (f - 0.5f) : -12.0f * f;
        break;
    case NOTE_SWAY:
        out->lean = 9.0f * RAD * f;
        break;
    case NOTE_SHIVER:
        out->lean = 4.0f * RAD * (f > 0.98f ? 1.0f : cosf(6.0f * PI_F * (1.0f - f) * (0.4f + 0.6f * f)) * (0.4f + 0.6f * f));
        break;
    case NOTE_BLOOM:
        out->longer = 4.0f * f;
        out->wider = 1.0f + 0.28f * f;
        break;
    default:
        out->longer = 12.0f * f;
        break;
    }
}

int flower_pair(const flower_look *k, int i, int n, int root)
{
    if (k->arc == 360) {
        const int d = (i - (root < 0 ? 0 : root) + n) % n;
        return d < n - d ? d : n - d;
    }
    return ((i == root ? 0 : i < root ? i + 1 : i) + 1) / 2;
}

void flower_open(const flower_look *k, int i, int n, int root, double t, petal_way *out)
{
    out->twist = out->sink = 0.0f;
    switch (k->open) {
    case OPEN_ALL: { /* a moment of bare centre, then a little too far, and back */
        const double up = ease_out(motion_progress(t, 60.0, 100.0)), back = ease_out(motion_progress(t, 160.0, 90.0));
        out->u = (float)(1.08 * up - 0.08 * back);
        break;
    }
    case OPEN_PAIRS:
        out->u = (float)ease_out(motion_progress(t, 50.0 * (double)flower_pair(k, i, n, root), 200.0));
        break;
    case OPEN_SPIN:
        out->u = (float)ease_out(motion_progress(t, 0.0, 220.0));
        out->twist = -60.0f * RAD * (1.0f - out->u);
        break;
    case OPEN_RISE:
        out->u = (float)ease_out(motion_progress(t, 0.0, 260.0));
        out->sink = 24.0f * (1.0f - out->u);
        break;
    default:
        out->u = (float)stage_petal_open(i, t);
        break;
    }
}

double flower_fold_ms(const flower_look *k)
{
    static const double ms[] = { T_S, 120.0, T_XL, 200.0, T_XL };
    return ms[k->fold];
}

/* Beats since the last of the moments that come every `every` beats, the first at `first`. */
static double beats_since(double at, double first, double every)
{
    const double x = (at - first) / every;
    return (x - floor(x)) * every;
}

double flower_pulse(const flower_look *k, const flower_time *t)
{
    double ago; /* in beats */
    if (!t->playing)
        return 0.0;
    switch (k->pulse) {
    case PULSE_BACKBEAT: ago = beats_since(t->at, 1.0, 2.0); break;
    case PULSE_OFFBEAT:  ago = beats_since(t->at, t->swing, 1.0); break;
    case PULSE_HALF:     ago = beats_since(t->at, 2.0, 4.0); break;
    case PULSE_BAR:      return stage_hit(t->now, t->m->t_bar, t->beat_ms);
    case PULSE_BASS:     return stage_hit(t->now, t->m->t_bass, t->beat_ms);
    default:             return stage_hit(t->now, t->m->t_beat, t->beat_ms);
    }
    return stage_hit(ago * t->beat_ms, 0.0, t->beat_ms);
}

static double stepped(double beats, int steps)
{
    return steps > 0 ? floor(beats * (double)steps) / (double)steps : beats;
}

float flower_turn(const flower_look *k, const flower_time *t, double pulse)
{
    if (k->turn_how == TURN_COUNT)
        return k->turn * PI_F / 180.0f * (float)((double)(t->m->beats % 60u) - pulse);
    if (!t->playing) {
        if (k->rest != REST_NOD)
            return 0.0f;
        const double x = t->now / (4.0 * t->beat_ms);
        return 3.0f * RAD * sinf(2.0f * PI_F * (float)(x - floor(x)));
    }
    if (k->turn_how == TURN_ROCK)
        return k->turn * RAD * sinf(PI_F * (float)stepped(beats_since(t->at, 0.0, 2.0), t->steps));
    if (k->turn_how == TURN_GLIDE)
        return k->turn * RAD * (float)stepped(t->since, t->steps);
    /* on the beat it jumps back to where the last one ended, and arrives while the beat fades */
    const double whole = floor(t->since), part = t->since - whole;
    return whole < 1.0 ? 0.0f : k->turn * RAD * (float)(whole - 1.0 + ease_out(part < 0.25 ? 4.0 * part : 1.0));
}

void flower_strain(const flower_look *k, const flower_time *t, float *size, float *turn)
{
    const stage_model *m = t->m;
    const double after = t->now - m->t_fill;
    *size = 1.0f;
    *turn = 0.0f;
    if (!t->playing || !m->fill_hits || (!m->fill && after >= T_L))
        return;
    const double left = m->fill ? 1.0 : 1.0 - ease_out(motion_progress(after, 0.0, T_L));
    if (k->fill == FILL_STRAIN) {
        const double in = m->fill_hits > 8u ? 0.12 : 0.015 * (double)m->fill_hits;
        *size = (float)(m->fill ? 1.0 - in : 1.0 - in * (1.0 - motion_progress(after, 0.0, 60.0)) + 0.04 * left);
        if (*size > 1.0f && k->swell > 0.13f) /* no further than its swell takes it */
            *size = 1.0f;
    } else if (k->fill == FILL_WHIRL) {
        *turn = 15.0f * RAD * (float)((double)(m->fill_hits % 24u) * left);
    }
}
