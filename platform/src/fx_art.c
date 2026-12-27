/* Pictures of the effects: the plain manner, the small ones and how they move. See fx_art.h. */
#include "fx_art.h"
#include "material.h"
#include "motion.h"
#include "theme.h"

#define WHITE SC_RGB(0xFFFFFF)

static atlas_rect small_body[FX_STOPS], small_tint[FX_STOPS], small_edge[FX_STOPS];

int fx_art_build(gfx *g)
{
    int ok = 1;
    for (int e = 0; ok && e < FX_STOPS; ++e) {
        ok = gfx_alloc(g, FX_SMALL, FX_SMALL, &small_body[e]) == 0 &&
             gfx_alloc(g, FX_SMALL, FX_SMALL, &small_tint[e]) == 0 &&
             gfx_alloc(g, FX_SMALL, FX_SMALL, &small_edge[e]) == 0;
        for (int y = 0; ok && y < FX_SMALL; ++y)
            for (int x = 0; x < FX_SMALL; ++x) {
                const int part = fx_small_at(e, x, y, 0), edge = fx_small_at(e, x, y, 1);
                atlas_put(&g->img, small_body[e].x + x, small_body[e].y + y, part == 1 ? 0xFFFFFFFFu : 0x00FFFFFFu);
                atlas_put(&g->img, small_tint[e].x + x, small_tint[e].y + y, part == 2 ? 0xFFFFFFFFu : 0x00FFFFFFu);
                atlas_put(&g->img, small_edge[e].x + x, small_edge[e].y + y, edge ? 0xFFFFFFFFu : 0x00FFFFFFu);
            }
    }
    return ok ? 0 : -1;
}

/* ---- Movement ------------------------------------------------------------------------ */

void fx_pose_rest(fx_pose *p)
{
    for (int k = 0; k <= FX_STEPS; ++k)
        p->light[k] = 0.5;
    p->jump = p->lift = 0.0;
}

void fx_pose_at(fx_pose *p, double step, double beat_ms, double hit, int calm)
{
    for (int k = 0; k <= FX_STEPS; ++k)
        p->light[k] = ease_decay(0.25 * beat_ms * fx_space_since(step, k), beat_ms);
    p->jump = p->light[0] * (calm ? 0.5 : 1.0);
    p->lift = hit * (calm ? 0.5 : 1.0);
}

/* ---- The plain manner ------------------------------------------------------------------- */

static void outline(gfx *g, const mat_effect *e, const fx_square *q, int thick, uint32_t c)
{
    gfx_rect_outline(g, e->x + q->x * e->unit, e->y + q->y * e->unit, q->size * e->unit, q->size * e->unit,
                     thick, c);
}

/* A block lit from the top left, like the players. */
static void plain_block(gfx *g, const mat_effect *e, int x, int y, int size, uint32_t c)
{
    const int s = size * e->unit, edge = size < 10 ? e->unit : 2 * e->unit;
    const uint32_t high = material_mix(c, WHITE, 0.55), low = material_mix(c, e->ground, 0.42);
    gfx_rect(g, x, y, s, s, c);
    if (size < 6)
        return;
    gfx_rect(g, x, y + s - edge, s, edge, low);
    gfx_rect(g, x + s - edge, y, edge, s, low);
    gfx_rect(g, x, y, s - edge, edge, high);
    gfx_rect(g, x, y, edge, s - edge, high);
}

static void plain_space(gfx *g, const mat_effect *e)
{
    const int cell = 2 * e->unit;
    for (int i = 0; i < e->rooms; ++i)
        outline(g, e, &fx_space_room[i], e->unit, SC_ALPHA(theme_dark.sec, 100));
    for (int k = e->repeats; k >= 0; --k) {
        const fx_square *q = &fx_space_shape[k];
        const int s = q->size * e->unit, x = e->x + q->x * e->unit;
        const int y = e->y + q->y * e->unit - (k ? 0 : (int)(2.0 * e->jump + 0.5) * cell);
        uint32_t c = k ? material_mix(e->accent, e->ground, 0.09 * k) : theme_dark.ink;
        if (e->light[k] > 0.7)
            c = material_mix(c, WHITE, 0.5);
        gfx_rect(g, x - e->unit, y - e->unit, s + 2 * e->unit, s + 2 * e->unit, e->ground);
        plain_block(g, e, x, y, q->size, c);
    }
}

static int even_up(int v) { return (v + 1) / 2 * 2; }

static void plain_hill(gfx *g, const mat_effect *e, const int high[FX_COLUMNS])
{
    const int u = e->unit, foot = e->y + FX_UNITS * u;
    for (int i = 0; i < FX_COLUMNS;) {
        const int h = even_up(high[i]), x = e->x + 2 * i * u;
        int run = 1;
        while (i + run < FX_COLUMNS && even_up(high[i + run]) == h)
            ++run;
        const int low = h < FX_LEVEL ? h : FX_LEVEL;
        gfx_rect(g, x, foot - low * u, 2 * run * u, low * u, theme_dark.ink);
        if (h > FX_LEVEL)
            gfx_rect(g, x, foot - h * u, 2 * run * u, (h - FX_LEVEL) * u, e->accent);
        i += run;
    }
}

static void plain_tone(gfx *g, const mat_effect *e)
{
    int high[FX_COLUMNS];
    const int u = e->unit, foot = e->y + FX_UNITS * u;
    const int gone = fx_tone_heights(e->n, (int)(e->lift + 0.5) * 2, high);
    plain_hill(g, e, high);
    for (int i = gone; i < FX_COLUMNS; i += 2)
        gfx_rect(g, e->x + 2 * i * u, foot - FX_LEVEL * u, 2 * u, 2 * u, theme_dark.sec);
}

static void plain_pump(gfx *g, const mat_effect *e)
{
    int high[FX_COLUMNS];
    fx_pump_heights(e->n, high);
    plain_hill(g, e, high);
    for (int i = 0; i < FX_KICKS; ++i)
        plain_block(g, e, e->x + fx_kick_x(i) * e->unit, e->y + fx_kick_y(e->n, e->jump) * e->unit, FX_KICK, e->accent);
}

static void plain_hard(gfx *g, const mat_effect *e)
{
    const int u = e->unit;
    gfx_rect(g, e->x, e->y + FX_FLOOR * u, FX_UNITS * u, 2 * u, theme_dark.sec);
    for (int i = 0; i < 3; ++i) {
        const fx_square *q = &fx_hard_shape[e->n > 0][i];
        const int s = q->size * u, high = (FX_FLOOR - q->y) * u, up = (int)(2.0 * e->jump + 0.5) * 2 * u;
        const uint32_t c = i == 1 ? theme_dark.ink : e->accent;
        gfx_rect(g, e->x + q->x * u, e->y + q->y * u - up, s, high, material_mix(c, e->ground, 0.42));
        gfx_rect(g, e->x + q->x * u, e->y + q->y * u - up, s - u, high - u, c);
    }
}

/* ---- Both sizes --------------------------------------------------------------------------- */

void fx_art_draw(gfx *g, int engine, int which, int n, int hard, int x, int y, int unit,
                 const fx_pose *p, int plain)
{
    const material *mat = material_of(engine);
    mat_effect e;
    e.which = which;
    e.n = n < 0 ? 0 : n > FX_STEPS ? FX_STEPS : n;
    e.repeats = fx_space_repeats(e.n, hard);
    e.rooms = fx_space_rooms(e.n, hard);
    e.x = x;
    e.y = y;
    e.unit = unit;
    for (int k = 0; k <= FX_STEPS; ++k)
        e.light[k] = mat->pose(p->light[k]);
    e.jump = mat->pose(p->jump);
    e.lift = mat->pose(p->lift);
    e.ground = mat->ground;
    e.accent = material_mix(mat->accent, WHITE, 0.35);
    gfx_rect(g, x, y, FX_UNITS * unit, FX_UNITS * unit, mat->ground); /* a window into its world */
    if (which == FX_HARD) /* the same in every look but for the colours */
        plain_hard(g, &e);
    else if (mat->effect && !plain)
        mat->effect(g, &e);
    else if (which == FX_SPACE)
        plain_space(g, &e);
    else if (which == FX_PUMP)
        plain_pump(g, &e);
    else
        plain_tone(g, &e);
}

void fx_art_small(gfx *g, int engine, int which, int on, int x, int y)
{
    const material *mat = material_of(engine);
    const uint32_t tint = material_mix(mat->accent, WHITE, 0.35);
    if (mat->effect_small && which != FX_HARD) {
        mat->effect_small(g, which, on, x, y);
    } else if (on) {
        gfx_sprite_part(g, &small_body[which], 0, 0, FX_SMALL, FX_SMALL, x, y, 2, theme_dark.ink);
        gfx_sprite_part(g, &small_tint[which], 0, 0, FX_SMALL, FX_SMALL, x, y, 2, tint);
    } else {
        gfx_sprite_part(g, &small_edge[which], 0, 0, FX_SMALL, FX_SMALL, x, y, 2, theme_dark.sec);
    }
}
