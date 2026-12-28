/* The table of looks and the block material. See material.h. */
#include "material.h"
#include "block_shape.h"
#include "motion.h"
#include "theme.h"

#include <math.h>
#include <string.h>

/* ---- Block: stepped tiers on a 4-px grid, three flat shades ---------------------- */

#define CELL       4
#define SMALL_CELL 2      /* shapes up to this many pixels use the finer grid */
#define SMALL_SIZE 28.0f

uint32_t material_mix(uint32_t a, uint32_t b, double u)
{
    uint32_t out = 0xFF000000u;
    for (int sh = 0; sh <= 16; sh += 8) {
        double x = (double)((a >> sh) & 255u), y = (double)((b >> sh) & 255u);
        out |= (uint32_t)(x + (y - x) * u + 0.5) << sh;
    }
    return out;
}

/* Four poses per decay: struck, two on the way down, rest. */
static double block_pose(double d)
{
    return d > 0.72 ? 1.0 : d > 0.38 ? 2.0 / 3.0 : d > 0.06 ? 1.0 / 3.0 : 0.0;
}

static void cover(const mat_shape *s, block_rows *rows)
{
    float x0 = s->pts[0], x1 = x0, y0 = s->pts[1], y1 = y0;
    for (int i = 1; i < s->n; ++i) {
        float x = s->pts[2 * i], y = s->pts[2 * i + 1];
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
    }
    int small = x1 - x0 <= SMALL_SIZE && y1 - y0 <= SMALL_SIZE;
    block_cover(s->pts, s->n, small ? SMALL_CELL : CELL, rows);
}

static void draw_rects(gfx *g, const block_rect *q, int n, const uint32_t shade[SHADE_COUNT])
{
    for (int i = 0; i < n; ++i)
        gfx_rect(g, q[i].x, q[i].y, q[i].w, q[i].h, shade[q[i].shade]);
}

static void keyline(gfx *g, const mat_shape *s, const block_rows *rows, block_rect *q)
{
    const uint32_t ground[SHADE_COUNT] = { s->ground, s->ground, s->ground };
    if (s->keyline)
        draw_rects(g, q, block_grow(rows, rows->cell, q, BLOCK_MAX_RECTS), ground);
}

static void block_mat_fill(gfx *g, const mat_shape *s)
{
    block_rows rows;
    block_rect q[BLOCK_MAX_RECTS];
    cover(s, &rows);
    keyline(g, s, &rows, q);
    const uint32_t shade[SHADE_COUNT] = { material_mix(s->colour, s->ground, 0.42), s->colour,
                                          material_mix(s->colour, SC_RGB(0xFFFFFF), s->axis ? 0.42 : 0.55) };
    block_style st;
    st.tiers = rows.cell < CELL ? 1 : s->degrade || rows.n < 9 ? 2 : 3;
    st.step = s->hit > 0.9 ? 1 : 0;
    st.notch = s->trait;
    st.axis = s->axis;
    st.bx = s->bx;
    st.by = s->by;
    st.tx = s->tx;
    st.ty = s->ty;
    /* on the beat the light shoots from the root to the tip and falls back in steps */
    st.reach = s->phase < 0.06 ? 0.55f : s->phase < 0.12 ? 0.8f : s->phase < 0.3 ? 1.0f
             : s->phase < 0.42 ? 0.8f : s->phase < 0.55 ? 0.68f : 0.55f;
    draw_rects(g, q, block_fill(&rows, &st, q, BLOCK_MAX_RECTS), shade);
}

static void block_mat_edge(gfx *g, const mat_shape *s)
{
    block_rows rows;
    block_rect q[BLOCK_MAX_RECTS];
    cover(s, &rows);
    keyline(g, s, &rows, q);
    if (s->backing) {
        const uint32_t back[SHADE_COUNT] = { s->backing, s->backing, s->backing };
        block_style st;
        memset(&st, 0, sizeof st);
        st.tiers = 1;
        draw_rects(g, q, block_fill(&rows, &st, q, BLOCK_MAX_RECTS), back);
    }
    const uint32_t shade[SHADE_COUNT] = { s->colour, s->colour, s->colour };
    draw_rects(g, q, block_edge(&rows, q, BLOCK_MAX_RECTS), shade);
}

static int grid(float v)
{
    return (int)floorf(v / CELL + 0.5f) * CELL;
}

/* A square wave front with its corners cut in stairs. Pieces never overlap, so a
 * see-through ring has one even tone. */
static void block_mat_ring(gfx *g, float cx, float cy, float r, float thick, uint32_t argb)
{
    enum { STEPS = 5 };
    int x = grid(cx), y = grid(cy), h = grid(r), t = grid(thick), s = grid(r * 0.075f);
    if (t < CELL) t = CELL;
    if (s < t) s = t;
    int half = h - s * STEPS; /* half the length of the straight sides */
    if (half < t)
        return;
    gfx_rect(g, x - half, y - h, 2 * half, t, argb);
    gfx_rect(g, x - half, y + h - t, 2 * half, t, argb);
    gfx_rect(g, x - h, y - half + t, t, 2 * (half - t), argb);
    gfx_rect(g, x + h - t, y - half + t, t, 2 * (half - t), argb);
    for (int i = 0; i < STEPS; ++i) {
        int x0 = half + i * s, y0 = h - (i + 1) * s; /* tread i, measured from the centre */
        for (int k = 0; k < 4; ++k) {
            int right = k & 1, low = k & 2;
            gfx_rect(g, right ? x + x0 : x - x0 - s, low ? y + y0 - t : y - y0, s, t, argb);
            gfx_rect(g, right ? x + x0 - t : x - x0, low ? y + y0 - t : y - y0 - s + t, t, s, argb);
        }
    }
}

static void block_mat_burst(gfx *g, float cx, float cy, float size, float dist, uint32_t argb)
{
    static const float dir[6][2] = { { -1.0f, -0.35f }, { -0.7f, -0.9f }, { -0.2f, -1.15f },
                                     { 0.3f, -1.1f },   { 0.75f, -0.85f }, { 1.0f, -0.3f } };
    if (dist < 1.0f)
        return;
    for (int i = 0; i < 6; ++i) {
        float r = 0.5f * size + dist - 4.0f;
        gfx_rect(g, grid(cx + dir[i][0] * r - 4.0f), grid(cy + dir[i][1] * r - 4.0f), 8, 8, argb);
    }
}

static void block_mat_sky(gfx *g, const mat_sky *s)
{
    gfx_clear(g, s->night);
}

static void block_mat_flat(gfx *g, const float *pts, int n, uint32_t argb, uint32_t ground, int land)
{
    block_rows rows;
    block_rect q[BLOCK_MAX_RECTS];
    mat_shape s;
    block_style st;
    (void)ground;
    (void)land;
    memset(&s, 0, sizeof s);
    s.pts = pts;
    s.n = n;
    cover(&s, &rows);
    memset(&st, 0, sizeof st);
    st.tiers = 1;
    const uint32_t shade[SHADE_COUNT] = { argb, argb, argb };
    draw_rects(g, q, block_fill(&rows, &st, q, BLOCK_MAX_RECTS), shade);
}

static const material block = {
    "block", block_pose, block_mat_fill, block_mat_edge, block_mat_ring, block_mat_burst,
    NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, block_mat_sky, block_mat_flat, 8, LETTERS_THIN, PLATE_STAIRS, SC_RGB(0x0F1512), SC_RGB(0xE8C340)
};

/* ---- What a figure shows of its sound -------------------------------------------- */

/* The pulse width an 8-bit player's Tone selects, for the notch. */
static float pulse_width(const sc_seat *s)
{
    static const float duty[4] = { 0.125f, 0.25f, 0.5f, 0.75f };
    float tone = s->patch.macros[SC_MACRO_TONE];
    const uint8_t voice = sc_seat_voice_role(s);
    if (tone >= 0.8f || voice == SC_SEAT_BASS || voice == SC_SEAT_DRUMS)
        return 0.0f; /* noise, triangle and the drum kit have no pulse */
    int zone = tone > 0.0f ? (int)(tone * 5.0f) : 0;
    return duty[zone > 3 ? 3 : zone];
}

/* How far a 6581-style player's Tone opens the filter. A kit has no one filter. */
static float filter_open(const sc_seat *s)
{
    const float tone = s->patch.macros[SC_MACRO_TONE];
    if (sc_seat_voice_role(s) == SC_SEAT_DRUMS)
        return 0.0f;
    return tone < 0.05f ? 0.05f : tone > 1.0f ? 1.0f : tone;
}

/* ---- Table ----------------------------------------------------------------------- */

/* Everything the interface knows about a chip's look: one row per engine. A look per style
 * would hook in here, with the style as a second argument of material_of and a material of its
 * own (or a copy with another ground, accent and scenery) before this row is used. */
static const struct { const material *mat; float (*trait)(const sc_seat *s); } looks[SC_ENGINE_COUNT] = {
    [SC_ENGINE_CHIP] = { &block, pulse_width },
    [SC_ENGINE_FM]   = { &material_ramp, NULL },
    [SC_ENGINE_WAVE] = { &material_glow, NULL },
    [SC_ENGINE_SID]  = { &material_cell, filter_open },
    [SC_ENGINE_QUAD] = { &material_tone, NULL },
    [SC_ENGINE_SAMPLER] = { &material_cut, NULL },
    [SC_ENGINE_DISC] = { &material_facet, NULL },
    [SC_ENGINE_OPL]  = { &material_cycle, NULL },
    [SC_ENGINE_CART] = { &material_mist, NULL },
};

const material *material_of(int engine)
{
    if (engine < 0 || engine >= SC_ENGINE_COUNT || !looks[engine].mat)
        return &block;
    return looks[engine].mat;
}

float material_trait(const sc_seat *seat)
{
    const int e = seat->patch.engine;
    return e < SC_ENGINE_COUNT && looks[e].trait ? looks[e].trait(seat) : 0.0f;
}

/* ---- Names ------------------------------------------------------------------------ */

int material_name_width(const material *m, int scale, const char *s)
{
    return m->letters == LETTERS_WIDE ? wide_measure(s, scale) : pix_measure(s, scale);
}

void material_name(gfx *g, const material *m, int scale, int x, int y, uint32_t argb, const char *s)
{
    if (m->letters == LETTERS_WIDE)
        gfx_wide(g, scale, x, y, argb, s);
    else
        gfx_pix(g, scale, x, y, argb, s);
}
