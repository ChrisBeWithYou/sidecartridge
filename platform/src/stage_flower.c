/* See stage_flower.h. What is a note goes through the material's `fill`; what is not (dark petals behind,
 * marks) through its cheap `flat`. */
#include "stage_flower.h"
#include "motion.h"

#include <math.h>

#define PI_F 3.14159265f

/* Radii at scale 1. */
#define INNER_0     28.0f
#define INNER_1     100.0f
#define ROOT_EXTRA  12.0f
#define OUTER_0     84.0f
#define OUTER_1     140.0f
#define OUTER_1_SPARSE 112.0f
#define SEED_R      148.0f
#define STAMEN_R    116.0f
#define DISC_GROW   8.0f

static const float outer_wide[SC_MAX_CHORD_NOTES + 1] = { 0, 30, 30, 30, 25, 20, 16 };

static double hit_at(const painter *p, const flower_look *k, double t0)
{
    if (p->v->motion == MOTION_OFF)
        return 0.0;
    return p->mat->pose(stage_hit(p->now, t0, p->v->beat_ms * (double)k->hold));
}

/* One petal as it is drawn. */
typedef struct blade {
    float cx, cy, a, r0, r1, hw, lean;
    uint32_t colour;
    double hit;
    int filled;
} blade;

static void draw_blade(const painter *p, int outline, const blade *b)
{
    float pts[2 * PETAL_PTS];
    if (b->r1 - b->r0 < 6.0f)
        return;
    flower_petal(outline, b->cx, b->cy, b->a, b->r0, b->r1, b->hw, b->lean, pts);
    mat_shape s = shape_of(p, pts, PETAL_PTS, b->colour);
    s.hit = b->hit;
    s.keyline = b->filled;
    if (b->filled) {
        s.axis = 1;
        s.phase = p->phase;
        s.bx = b->cx + sinf(b->a) * b->r0;
        s.by = b->cy - cosf(b->a) * b->r0;
        s.tx = b->cx + sinf(b->a) * b->r1;
        s.ty = b->cy - cosf(b->a) * b->r1;
        s.glint_on = p->glint_on;
        s.glint = p->glint;
        p->mat->fill(p->g, &s);
    } else {
        s.backing = p->backing;
        p->mat->edge(p->g, &s);
    }
}

static void flat(const painter *p, const float *pts, int n, uint32_t c)
{
    p->mat->flat(p->g, pts, n, c, p->ground, 0);
}

/* A point r along the petal's axis and `side` across it, leaning with it. */
static void on_blade(const blade *b, float r, float side, float *x, float *y)
{
    const float dx = sinf(b->a), dy = -cosf(b->a), q = side + tanf(b->lean) * (r - b->r0);
    *x = b->cx + dx * r - dy * q;
    *y = b->cy + dy * r + dx * q;
}

/* What stands out at the end of a petal, behind it: its own outline reads as a fold. */
static void draw_tip(const painter *p, const flower_look *k, const blade *b, float scale)
{
    float pts[2 * PETAL_PTS], x, y;
    if (p->v->degrade || (k->tip != TIP_FRILL && k->tip != TIP_SPUR && k->tip != TIP_FORK))
        return;
    if (k->tip == TIP_FRILL) {
        for (int i = -1; i <= 1; ++i) {
            on_blade(b, b->r1 - (i ? 9.0f : 3.0f) * scale, (float)i * 0.62f * b->hw, &x, &y);
            for (int j = 0; j < 8; ++j) {
                pts[2 * j] = x + 9.0f * scale * sinf(0.25f * PI_F * ((float)j + 0.5f));
                pts[2 * j + 1] = y - 9.0f * scale * cosf(0.25f * PI_F * ((float)j + 0.5f));
            }
            mat_shape s = shape_of(p, pts, 8, b->colour);
            s.hit = b->hit;
            p->mat->fill(p->g, &s);
        }
        return;
    }
    const int two = k->tip == TIP_FORK;
    on_blade(b, b->r1 - 22.0f * scale, 0.0f, &x, &y);
    for (int i = 0; i <= two; ++i) {
        const float off = two ? (i ? 18.0f : -18.0f) * PI_F / 180.0f : 0.0f;
        flower_petal(PETAL_DROP, x, y, b->a + b->lean + off, 0.0f, (two ? 36.0f : 38.0f) * scale, 5.0f * scale, 0.0f, pts);
        mat_shape s = shape_of(p, pts, PETAL_PTS, b->colour);
        s.hit = b->hit;
        p->mat->fill(p->g, &s);
    }
}

static void draw_mark(const painter *p, const flower_look *k, const blade *b, float scale)
{
    const uint32_t c = material_mix(b->colour, p->ground, 0.45 + 0.2 * (p->mat->steps ? 1.0 : 0.0));
    const float len = b->r1 - b->r0;
    float pts[2 * PETAL_PTS];
    if (k->mark == MARK_NONE || len < 40.0f * scale)
        return;
    if (k->mark == MARK_SPINE) {
        float hw = 0.13f * b->hw;
        if (hw < 2.0f) hw = 2.0f;
        blade rib = *b;
        rib.r0 = b->r0 + 0.15f * len;
        rib.r1 = b->r0 + 0.80f * len;
        on_blade(b, rib.r0, 0.0f, &rib.cx, &rib.cy);
        flower_petal(PETAL_STRAP, rib.cx, rib.cy, b->a, 0.0f, rib.r1 - rib.r0, hw, b->lean, pts);
        flat(p, pts, PETAL_PTS, c);
        return;
    }
    if (k->mark == MARK_EYE) {
        float x, y;
        on_blade(b, b->r0 + 0.30f * len, 0.0f, &x, &y);
        for (int i = 0; i < 8; ++i) {
            pts[2 * i] = x + 0.34f * b->hw * sinf(0.25f * PI_F * (float)i);
            pts[2 * i + 1] = y - 0.34f * b->hw * cosf(0.25f * PI_F * (float)i);
        }
        flat(p, pts, 8, c);
        return;
    }
    for (int i = 0; i < 2; ++i) { /* bars across it */
        const float r = b->r0 + (0.44f + 0.26f * (float)i) * len, half = 0.80f * b->hw, thick = 2.5f * scale;
        on_blade(b, r - thick, -half, &pts[0], &pts[1]);
        on_blade(b, r - thick, half, &pts[2], &pts[3]);
        on_blade(b, r + thick, half, &pts[4], &pts[5]);
        on_blade(b, r + thick, -half, &pts[6], &pts[7]);
        flat(p, pts, 4, c);
    }
}

/* A stated tone's petal with all that belongs to it. */
static void draw_petal(const painter *p, const flower_look *k, const blade *b, float scale)
{
    if (k->tip == TIP_SPLIT) { /* two halves */
        for (int i = -1; i <= 1; i += 2) {
            blade h = *b;
            h.a += (float)i * (0.55f * b->hw / (0.62f * b->r1) + 0.5f * PI_F / 180.0f);
            h.hw = 0.55f * b->hw;
            draw_blade(p, k->outline, &h);
            draw_mark(p, k, &h, scale);
        }
        return;
    }
    if (b->r1 - b->r0 >= 30.0f * scale)
        draw_tip(p, k, b, scale);
    draw_blade(p, k->outline, b);
    draw_mark(p, k, b, scale);
}

static void dot(const painter *p, float x, float y, float r, uint32_t c)
{
    if (p->mat->dot) {
        p->mat->dot(p->g, x, y, r, c);
        return;
    }
    const int half = (int)(r + 0.5f), gx = (int)floorf(x / 2.0f + 0.5f) * 2, gy = (int)floorf(y / 2.0f + 0.5f) * 2;
    gfx_rect(p->g, gx - half, gy - half, 2 * half, 2 * half, c);
}

/* The dark petals behind: they are no notes and never move on their own. */
static void draw_sepals(const painter *p, const flower_look *k, const flower_spec *f, const flower_stand *at, float u)
{
    const int n = f->petals, fan = k->arc != 360, times = fan ? 1 : (SEPALS_LEAST + n - 1) / n, rows = p->v->degrade && k->sepals > 1 ? 1 : k->sepals;
    const float s = at->scale, step = (fan ? fabsf((float)k->arc) * PI_F / 180.0f : 2.0f * PI_F) / (float)n;
    const float longest = INNER_1 * k->length;
    for (int row = rows - 1; row >= 0; --row) {
        const uint32_t c = world_tone(p->ground, k->accent_a, row ? 0.40f : 0.62f, row ? 0.03f : WORLD_DIM);
        for (int i = 0; i < n * times + fan; ++i) {
            float pts[2 * PETAL_PTS], a = at->turn;
            if (fan) /* one on either side of every petal */
                a += k->arc < 0 ? PI_F - step * ((float)i - 0.5f * (float)n) : step * ((float)i - 0.5f * (float)n);
            else
                a += step / (float)times * ((float)i + 0.5f);
            const float r1 = INNER_0 + (longest * (row ? 0.82f : 0.96f) - INNER_0) * u;
            float hw = flower_petal_width(k, n) * (times > 1 ? (row ? 1.0f : 0.8f) : row ? 1.5f : 1.1f);
            if (hw > 48.0f) hw = 48.0f;
            flower_petal(k->outline, at->cx, at->cy + (k->place == PLACE_WATER ? 14.0f * s : 0.0f), a, INNER_0 * s, r1 * s,
                         hw * s, k->lean * PI_F / 180.0f, pts);
            flat(p, pts, PETAL_PTS, c);
        }
    }
}

/* Where an added tone's petal lies between its root and its tip. */
static void added_span(const flower_look *k, int density, float *r0, float *r1)
{
    *r0 = OUTER_0;
    *r1 = density == 0 ? OUTER_1_SPARSE : OUTER_1;
    if (k->added == ADDED_BEHIND) {
        *r0 = 60.0f;
        *r1 = density == 0 ? 124.0f : 140.0f;
    } else if (k->added == ADDED_INSIDE) {
        *r0 = 26.0f;
        *r1 = 62.0f;
    } else if (k->added == ADDED_STAMEN) {
        *r0 = 0.0f;
        *r1 = STAMEN_R;
    }
}

static void draw_stamen(const painter *p, const flower_stand *at, float a, float r, double hit)
{
    const float s = at->scale, x = at->cx + sinf(a) * r, y = at->cy - cosf(a) * r, half = 1.5f * s;
    const float nx = cosf(a) * half, ny = sinf(a) * half;
    const float thread[8] = { at->cx + nx, at->cy + ny, x + nx, y + ny, x - nx, y - ny, at->cx - nx, at->cy - ny };
    float pts[2 * WORLD_PTS];
    p->mat->flat(p->g, thread, 4, material_mix(p->th->ink, p->ground, 0.45), p->ground, 1);
    for (int i = 0; i < 12; ++i) {
        pts[2 * i] = x + (9.0f * s + 2.0f * (float)hit) * cosf(PI_F * ((float)i + 0.5f) / 6.0f);
        pts[2 * i + 1] = y + (9.0f * s + 2.0f * (float)hit) * sinf(PI_F * ((float)i + 0.5f) / 6.0f);
    }
    mat_shape q = shape_of(p, pts, 12, p->th->ink);
    q.hit = hit;
    q.keyline = 1;
    p->mat->fill(p->g, &q);
}

/* The places for added tones, those that are filled and those nobody plays. only: 1 the filled, 0 the rest,
 * -1 both, in the order of the places. */
static void draw_added(const painter *p, const stage_model *m, const flower_look *k, const flower_spec *f,
                       const flower_stand *at, int only)
{
    const int n = f->petals;
    const float s = at->scale, share = k->added == ADDED_BETWEEN ? 1.0f : 0.7f;
    float from, to;
    added_span(k, f->density, &from, &to);
    for (int j = 0; j < 2 * n; ++j) {
        const int tone = j % n, filled = tone < f->added;
        petal_way way;
        petal_answer ans;
        if ((only == 1 && !filled) || (only == 0 && filled) || (!filled && k->empty == EMPTY_NONE))
            continue;
        flower_open(k, tone, n, f->root, at->since, &way);
        const double hit = filled ? hit_at(p, k, m->t_pc[f->add_pc[tone]]) : 0.0;
        const float a = at->turn + way.twist + flower_added_angle(k, j, n, f->added);
        if (!filled && k->empty == EMPTY_TIPS) {
            const float r = (k->added == ADDED_INSIDE ? 118.0f : to) * s; /* not on top of a petal */
            if (way.u > 0.9f)
                dot(p, at->cx + sinf(a) * r, at->cy - cosf(a) * r, 3.0f, p->th->sec);
            continue;
        }
        if (k->added == ADDED_STAMEN) {
            if (way.u > 0.2f)
                draw_stamen(p, at, a, to * s * way.u, hit);
            continue;
        }
        flower_answer(k, hit, &ans);
        blade b;
        b.cx = at->cx;
        b.cy = at->cy + way.sink * s;
        b.a = a;
        b.r0 = from * s;
        b.r1 = b.r0 + (to * s - b.r0) * way.u + 0.5f * ans.longer;
        b.hw = outer_wide[n] * share * s * (0.1f + 0.9f * way.u) * ans.wider;
        b.lean = k->lean * PI_F / 180.0f + (tone & 1 ? -ans.lean : ans.lean);
        b.colour = p->th->ink;
        b.hit = hit;
        b.filled = filled;
        draw_blade(p, k->outline, &b);
    }
}

/* How a stated tone's petal lies with its flower fully open and nothing played. */
static blade petal_at_rest(const painter *p, const flower_look *k, const flower_spec *f, const flower_stand *at, int i)
{
    blade b;
    float off, part, r1 = INNER_1 * k->length;
    flower_rough(k, i, &off, &part);
    r1 = r1 * part + (i == f->root ? ROOT_EXTRA : 0.0f);
    if (k->turn_how != TURN_COUNT) { /* the first flower is within bounds as it is */
        const float most = flower_longest(k);
        if (r1 > most) r1 = most;
    }
    (void)p;
    b.cx = at->cx;
    b.cy = at->cy;
    b.a = at->turn + flower_angle(k, i, f->petals, f->root) + off;
    b.r0 = INNER_0 * at->scale;
    b.r1 = r1 * at->scale;
    b.hw = flower_petal_width(k, f->petals) * at->scale;
    b.lean = k->lean * PI_F / 180.0f;
    b.colour = flower_colour[f->hue];
    b.hit = 0.0;
    b.filled = 1;
    return b;
}

/* The dots of the full density, on an open flower only. fold: how far one that folds is out, below 0 for one
 * that opens. */
static void draw_seeds(const painter *p, const flower_look *k, const flower_spec *f, const flower_stand *at, float fold)
{
    const int n = f->petals;
    const float step = 2.0f * PI_F / (float)n;
    for (int j = 0; j < 2 * n; ++j) {
        petal_way way;
        flower_open(k, j % n, n, f->root, at->since, &way);
        if ((fold < 0.0f ? way.u : fold) < 0.9f)
            continue;
        const float a = k->arc == 360 ? at->turn + 0.5f * step * (float)j : at->turn + flower_added_angle(k, j, n, n);
        const float r = SEED_R * at->scale, x = at->cx + sinf(a) * r, y = at->cy - cosf(a) * r;
        if (p->mat->dot)
            p->mat->dot(p->g, x, y, 4.0f, flower_colour[f->hue]);
        else
            gfx_rect(p->g, (int)floorf(x / 4.0f) * 4 - 4, (int)floorf(y / 4.0f) * 4 - 4, 8, 8, flower_colour[f->hue]);
    }
}

void stage_flower_draw(const painter *p, const stage_model *m, const flower_look *k, const flower_stand *at)
{
    const flower_spec *f = &m->cur;
    const int n = f->petals, calm = p->v->motion == MOTION_CALM && k->turn_how != TURN_COUNT;
    if (n <= 0)
        return;
    if (k->sepals) {
        petal_way way;
        flower_open(k, 0, n, 0, at->since, &way);
        draw_sepals(p, k, f, at, way.u > 1.0f ? 1.0f : way.u);
    }
    if (f->density == 2)
        draw_seeds(p, k, f, at, -1.0f);
    if (k->added != ADDED_INSIDE)
        draw_added(p, m, k, f, at, -1);
    /* in a fan the outermost first, so that the root lies on top */
    const int fan = k->arc != 360;
    for (int far = fan ? n : 0; far >= 0; --far)
        for (int i = 0; i < n; ++i) {
            petal_way way;
            petal_answer ans;
            if (fan && flower_pair(k, i, n, f->root) != far)
                continue;
            flower_open(k, i, n, f->root, at->since, &way);
            const double hit = hit_at(p, k, m->t_pc[f->pc[i]]);
            flower_answer(k, calm ? 0.5 * hit : hit, &ans);
            blade b = petal_at_rest(p, k, f, at, i);
            if (k->fill == FILL_FLUTTER && p->v->motion != MOTION_OFF && m->fill && m->fill_hits) {
                const double shake = stage_hit(p->now, m->t_fill_hit[(m->fill_hits - 1u) % STAGE_SHED], p->v->beat_ms);
                ans.lean += 0.07f * (float)shake * ((m->fill_hits + (uint32_t)i) & 1u ? 1.0f : -1.0f);
            }
            b.a += way.twist;
            b.cy += way.sink * at->scale;
            b.r1 = b.r0 + (b.r1 - b.r0) * way.u + ans.longer;
            b.hw = b.hw * (0.1f + 0.9f * way.u) * ans.wider;
            b.lean += i & 1 ? -ans.lean : ans.lean;
            b.hit = hit;
            draw_petal(p, k, &b, at->scale);
        }
    if (k->added == ADDED_INSIDE)
        draw_added(p, m, k, f, at, -1);
}

/* ---- On its way out ----------------------------------------------------------------- */

/* A third of a petal, thrown outwards. */
static void splinter(const painter *p, int outline, const blade *b, int part, double gone, float scale)
{
    float pts[2 * PETAL_PTS], q[12];
    const float left = 1.0f - (float)ease_in(gone), away = 90.0f * scale * (float)ease_out(gone);
    const float a = b->a + 0.26f * (float)(part - 1);
    flower_petal(outline, b->cx, b->cy, b->a, b->r0, b->r1, b->hw, b->lean, pts);
    float mx = 0.0f, my = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const int lo = 2 * part + i, hi = PETAL_PTS - 1 - lo;
        q[2 * i] = pts[2 * lo];
        q[2 * i + 1] = pts[2 * lo + 1];
        q[2 * (5 - i)] = pts[2 * hi];
        q[2 * (5 - i) + 1] = pts[2 * hi + 1];
    }
    for (int i = 0; i < 6; ++i) {
        mx += q[2 * i] / 6.0f;
        my += q[2 * i + 1] / 6.0f;
    }
    for (int i = 0; i < 6; ++i) {
        q[2 * i] = mx + (q[2 * i] - mx) * left + sinf(a) * away;
        q[2 * i + 1] = my + (q[2 * i + 1] - my) * left - cosf(a) * away;
    }
    p->mat->flat(p->g, q, 6, material_mix(b->colour, p->ground, 0.5 * gone), p->ground, 0);
}

void stage_flower_leave(const painter *p, const stage_model *m, const flower_look *k, const flower_stand *at)
{
    const flower_spec *f = &m->old;
    const int n = f->petals;
    const double gone = at->since > 0.0 ? at->since / flower_fold_ms(k) : 0.0;
    if (n <= 0 || gone >= 1.0)
        return;
    const float home = k->arc < 0 ? PI_F : 0.0f, s = at->scale;
    if (k->fold == FOLD_FOLD) { /* back into the centre, places nobody plays as well */
        const float u = (float)stage_petal_fold(at->since);
        float from, to;
        if (u <= 0.0f)
            return;
        added_span(k, f->density, &from, &to);
        if (f->density == 2)
            draw_seeds(p, k, f, at, u);
        for (int j = 0; j < 2 * n && k->added != ADDED_STAMEN; ++j) {
            const int filled = j % n < f->added;
            if (!filled && k->empty != EMPTY_OUTLINE)
                continue;
            blade b = { at->cx, at->cy, at->turn + flower_added_angle(k, j, n, f->added), from * s, 0.0f,
                        outer_wide[n] * s * (0.1f + 0.9f * u), 0.0f, p->th->ink, 0.0, filled };
            b.r1 = b.r0 + (to * s - b.r0) * u;
            draw_blade(p, k->outline, &b);
        }
        for (int i = 0; i < n; ++i) {
            blade b = petal_at_rest(p, k, f, at, i);
            b.r1 = b.r0 + (b.r1 - b.r0) * u;
            b.hw *= 0.1f + 0.9f * u;
            draw_petal(p, k, &b, s);
        }
        return;
    }
    for (int i = 0; i < n; ++i) {
        blade b = petal_at_rest(p, k, f, at, i);
        const float g = (float)ease_in(gone);
        switch (k->fold) {
        case FOLD_SHUT: { /* all of them towards the root */
            float off = b.a - at->turn - home;
            while (off > PI_F) off -= 2.0f * PI_F;
            b.a = at->turn + home + off * (1.0f - g);
            b.cy += 10.0f * s * g;
            b.hw *= 1.0f - 0.7f * g;
            b.r1 = b.r0 + (b.r1 - b.r0) * (1.0f - 0.6f * g);
            draw_blade(p, k->outline, &b);
            break;
        }
        case FOLD_FALL: { /* off, turning, down to the ground */
            const float mid = 0.5f * (b.r0 + b.r1), x = b.cx + sinf(b.a) * mid, y = b.cy - cosf(b.a) * mid;
            const float fall = (float)(gone * gone), half = 0.5f * (b.r1 - b.r0), side = sinf(b.a) < 0.0f ? -1.0f : 1.0f;
            float pts[2 * PETAL_PTS];
            flower_petal(k->outline, x + side * 14.0f * s * (float)gone, y + (at->floor - y) * fall, b.a + side * 1.4f * (float)gone,
                         -half, half * (1.0f - 0.35f * (float)gone), b.hw * (k->tip == TIP_SPLIT ? 0.55f : 1.0f), 0.0f, pts);
            p->mat->flat(p->g, pts, PETAL_PTS, material_mix(b.colour, p->ground, 0.15 + 0.7 * gone), p->ground, 0);
            break;
        }
        case FOLD_SHATTER:
            for (int part = 0; part < 3; ++part)
                splinter(p, k->outline, &b, part, gone, s);
            break;
        default: /* stays behind the new one as an outline that goes out */
            b.r1 *= 1.15f;
            b.colour = material_mix(b.colour, p->ground, 0.35 + 0.6 * gone);
            b.filled = 0;
            draw_blade(p, k->outline, &b);
            break;
        }
    }
}

/* ---- The rest ------------------------------------------------------------------------ */

void stage_flower_centre(const painter *p, const flower_look *k, const flower_stand *at, double hit)
{
    const uint32_t teal = player_colour[PLAYER_BASS];
    const float s = at->scale, r = k->centre_r * s + DISC_GROW * (float)hit;
    const float tall = k->centre == CENTRE_CONE ? 1.2f : 1.0f, body = k->centre == CENTRE_STAR ? 0.75f * r : r;
    float pts[2 * WORLD_PTS];
    if (k->centre == CENTRE_STAR)
        for (int i = 0; i < 6; ++i) {
            flower_petal(PETAL_DROP, at->cx, at->cy, at->turn + PI_F * ((float)i + 0.5f) / 3.0f, 0.6f * body, body + 14.0f * s, 5.0f * s, 0.0f, pts);
            mat_shape q = shape_of(p, pts, PETAL_PTS, teal);
            q.hit = hit;
            p->mat->fill(p->g, &q);
        }
    if (k->centre == CENTRE_RINGED) /* it turns the other way */
        for (int i = 0; i < 8; ++i) {
            const float a = 0.25f * PI_F * (float)i - at->turn;
            flower_petal(PETAL_PADDLE, at->cx, at->cy, a, 1.12f * r, 1.55f * r, 6.0f * s, 0.0f, pts);
            flat(p, pts, PETAL_PTS, material_mix(k->accent_b, p->ground, 0.25));
        }
    if (k->centre == CENTRE_SQUARE) {
        const float d = 1.2f * r;
        const float q[8] = { at->cx, at->cy - d, at->cx + d, at->cy, at->cx, at->cy + d, at->cx - d, at->cy };
        mat_shape sq = shape_of(p, q, 4, teal);
        sq.hit = hit;
        sq.keyline = 1;
        p->mat->fill(p->g, &sq);
        return;
    }
    for (int i = 0; i < 16; ++i) {
        const float a = 2.0f * PI_F * ((float)i + 0.5f) / 16.0f;
        pts[2 * i] = at->cx + body * cosf(a);
        pts[2 * i + 1] = at->cy + body * (tall != 1.0f ? tall * sinf(a) : sinf(a));
    }
    mat_shape q = shape_of(p, pts, 16, teal);
    q.hit = hit;
    q.keyline = 1;
    q.glint_on = p->glint_on;
    q.glint = p->glint;
    p->mat->fill(p->g, &q);
    if (k->centre == CENTRE_HOLE) {
        for (int i = 0; i < 16; ++i) {
            pts[2 * i] = at->cx + (pts[2 * i] - at->cx) * (1.0f - 8.0f * s / body);
            pts[2 * i + 1] = at->cy + (pts[2 * i + 1] - at->cy) * (1.0f - 8.0f * s / body);
        }
        p->mat->flat(p->g, pts, 16, p->ground, p->ground, 1);
    }
    if (k->centre == CENTRE_CONE) {
        const uint32_t c = material_mix(teal, p->ground, 0.75);
        for (int i = 0; i < 7; ++i) {
            const float a = PI_F * (float)i / 3.0f, d = i < 6 ? 0.52f * body : 0.0f, h = 3.0f * s;
            const int x = (int)floorf(at->cx + d * sinf(a) - h + 0.5f), y = (int)floorf(at->cy - tall * d * cosf(a) - h + 0.5f);
            gfx_rect(p->g, x, y, (int)(2.0f * h), (int)(2.0f * h), c);
        }
    }
}

void stage_flower_shed(const painter *p, const stage_model *m, const flower_look *k, const flower_stand *at)
{
    if (k->fill != FILL_SHED || p->v->motion == MOTION_OFF || p->v->degrade)
        return;
    const uint32_t first = m->fill_hits > STAGE_SHED ? m->fill_hits - STAGE_SHED : 0u;
    for (uint32_t i = first; i < m->fill_hits; ++i) {
        const double t = (p->now - m->t_fill_hit[i % STAGE_SHED]) / T_XL;
        if (t < 0.0 || t >= 1.0)
            continue;
        const float a = 2.0f * PI_F * flower_hash(i, 31u), r = 70.0f * at->scale, side = sinf(a) < 0.0f ? -1.0f : 1.0f;
        const float x = at->cx + sinf(a) * r + side * 110.0f * at->scale * (float)t;
        const float y = at->cy - cosf(a) * r - 40.0f * at->scale * (float)(4.0 * t * (1.0 - t)) + (at->floor - at->cy) * (float)(t * t);
        float pts[2 * PETAL_PTS];
        flower_petal(k->outline, x, y, a + 5.0f * (float)t * side, -14.0f * at->scale, 14.0f * at->scale, 6.0f * at->scale, 0.0f, pts);
        p->mat->flat(p->g, pts, PETAL_PTS, material_mix(flower_colour[m->cur.hue], p->ground, 0.15 + 0.6 * t), p->ground, 0);
    }
}

void stage_flower_bud(const painter *p, const flower_look *k, const flower_spec *f, float cx, float cy, float r, float turn)
{
    for (int i = 0; i < f->petals; ++i) {
        float pts[2 * PETAL_PTS];
        flower_petal(k->outline, cx, cy, turn + flower_angle(k, i, f->petals, f->root), r * 0.22f, r,
                     r * (f->petals > 4 ? 0.26f : 0.34f) * k->width, k->lean * PI_F / 180.0f, pts);
        mat_shape s = shape_of(p, pts, PETAL_PTS, flower_colour[f->hue]);
        p->mat->fill(p->g, &s);
    }
    if (p->mat->dot) {
        p->mat->dot(p->g, cx, cy, r / 6.0f, p->th->ink);
        return;
    }
    const int c = (int)(r / 12.0f + 0.5f) * 2;
    gfx_rect(p->g, (int)cx - c, (int)cy - c, 2 * c, 2 * c, p->th->ink);
}
