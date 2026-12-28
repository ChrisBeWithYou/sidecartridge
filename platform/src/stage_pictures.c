/* See stage_pictures.h. Everything that stands for a note goes through the material's `fill` or `edge`, as the
 * petals do, in pieces no longer than a material takes. */
#include "stage_pictures.h"
#include "motion.h"
#include "picture_shape.h"
#include "place.h"

#include <math.h>

#define AHEAD 8 /* chords that can be in the picture */

static double hit_at(const painter *p, double t0)
{
    return p->v->motion == MOTION_OFF ? 0.0 : p->mat->pose(stage_hit(p->now, t0, p->v->beat_ms));
}

static void shape(const painter *p, const float *pts, int n, uint32_t colour, double hit, int filled)
{
    mat_shape s = shape_of(p, pts, n, colour);
    if (filled) {
        s.hit = hit;
        s.keyline = 1;
        p->mat->fill(p->g, &s);
    } else {
        s.backing = p->backing;
        p->mat->edge(p->g, &s);
    }
}

/* A long piece from (x0, y0) to (x1, y1): to a material it is a petal, which keeps still when it is struck. */
static void beam(const painter *p, float x0, float y0, float x1, float y1, float wide, uint32_t colour, double hit)
{
    const float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
    if (len < 1.0f)
        return;
    const float nx = -0.5f * wide * dy / len, ny = 0.5f * wide * dx / len;
    const float pts[8] = { x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny };
    const int whole = p->mat == &material_cut; /* cut up, something this thin would be crumbs: it only gets lighter */
    mat_shape s = shape_of(p, pts, 4, whole ? material_mix(colour, SC_RGB(0xFFFFFF), 0.5 * hit) : colour);
    s.hit = whole ? 0.0 : hit;
    s.keyline = 1;
    s.axis = 1;
    s.phase = p->phase;
    s.bx = x0;
    s.by = y0;
    s.tx = x1;
    s.ty = y1;
    p->mat->fill(p->g, &s);
}

/* What is no material's: the chords to come. A place of one ink has it for them, too. */
static uint32_t ink(const painter *p, uint32_t colour, int hue)
{
    const mat_place *place = place_of(p->v->engine);
    return place && place->one_ink ? place->wave(hue) : colour;
}

static void round_shape(const painter *p, float x, float y, float r, uint32_t colour, double hit, int filled)
{
    float pts[24];
    for (int i = 0; i < 12; ++i) {
        const float a = 6.2831853f * ((float)i + 0.5f) / 12.0f;
        pts[2 * i] = x + r * cosf(a);
        pts[2 * i + 1] = y + r * sinf(a);
    }
    shape(p, pts, 12, colour, hit, filled);
}

static void box(const painter *p, float x0, float y0, float x1, float y1, uint32_t colour, double hit, int filled)
{
    const float pts[8] = { x0, y0, x1, y0, x1, y1, x0, y1 };
    shape(p, pts, 4, colour, hit, filled);
}

/* ---- GATE ---------------------------------------------------------------------------- */

/* A gate that is still on its way: its frame and a spot for every note, in the colour of its chord. */
static void gate_far(const painter *p, const stage_layout *l, const flower_spec *f, int hue, float r)
{
    const float wide = fmaxf(2.0f, GATE_FRAME * r / GATE_R), spot = fmaxf(2.5f, GATE_LAMP * r / GATE_R);
    const uint32_t c = ink(p, flower_colour[f->hue], hue);
    for (int i = 0; i < f->petals; ++i) {
        float x, y, u, v;
        gate_corner(i, f->petals, r, &x, &y);
        gate_corner((i + 1) % f->petals, f->petals, r, &u, &v);
        if (f->petals > 2) {
            gfx_line(p->g, l->cx + x, l->cy + y, l->cx + u, l->cy + v, wide + 3.0f, p->ground);
            gfx_line(p->g, l->cx + x, l->cy + y, l->cx + u, l->cy + v, wide, c);
        } else {
            gfx_line(p->g, l->cx + x, l->cy - 0.7f * r, l->cx + x, l->cy + 0.7f * r, wide + 3.0f, p->ground);
            gfx_line(p->g, l->cx + x, l->cy - 0.7f * r, l->cx + x, l->cy + 0.7f * r, wide, c);
        }
    }
    for (int i = 0; i < f->petals; ++i) {
        float x, y;
        gate_corner(i, f->petals, r, &x, &y);
        gfx_disc(p->g, l->cx + x, l->cy + y, spot + 1.5f, 10, p->ground);
        gfx_disc(p->g, l->cx + x, l->cy + y, spot, 10, c);
    }
}

void stage_gate_draw(const painter *p, const stage_model *m, const stage_layout *l)
{
    const stage_view *v = p->v;
    const flower_spec *f = &m->cur;
    const float s = l->scale, r = GATE_R * s;
    const uint32_t colour = flower_colour[f->hue], teal = player_colour[PLAYER_BASS];
    const double since = v->motion == MOTION_OFF ? 1e9 : p->now - m->t_change;
    picture_chord c[3];

    /* the bass is the ground the gate stands on */
    const double low = hit_at(p, m->t_bass);
    const float half = (92.0f + 34.0f * (float)low) * s, y = l->cy + r + 8.0f * s, thick = (4.0f + 2.0f * (float)low) * s;
    beam(p, l->cx, y, l->cx - half, y, 2.0f * thick, teal, low);
    beam(p, l->cx, y, l->cx + half, y, 2.0f * thick, teal, low);

    /* the ones to come, the farthest first */
    const int n = v->playing ? picture_ahead(v->song, &v->pos, 1e9, c, 3) : 0;
    for (int i = n - 1; i > 0; --i) {
        flower_spec far;
        const double len = c[i - 1].to - c[i - 1].from;
        double left = (i == 1 ? c[0].to : len) / (len > 0.0 ? len : 1.0);
        if (i == 2)
            left += c[0].to / (c[0].to - c[0].from);
        if (v->motion == MOTION_OFF)
            left = (double)i; /* they wait where a chord begins */
        stage_flower_spec(v->song, c[i].slot, v->density, &far);
        gate_far(p, l, &far, m->cur.hue, gate_radius(left) * s);
    }

    /* the one we have just come through, past us */
    if (since < T_S && m->old.petals > 0) {
        const float u = (float)(since / T_S), out = r * (1.0f + 0.16f * u);
        for (int i = 0; i < m->old.petals && m->old.petals > 2; ++i) {
            float x0, y0, x1, y1;
            gate_corner(i, m->old.petals, out, &x0, &y0);
            gate_corner((i + 1) % m->old.petals, m->old.petals, out, &x1, &y1);
            gfx_line(p->g, l->cx + x0, l->cy + y0, l->cx + x1, l->cy + y1, GATE_FRAME * s, SC_ALPHA(ink(p, flower_colour[m->old.hue], m->cur.hue), (uint32_t)(200.0f * (1.0f - u))));
        }
    }
    if (f->petals < 1)
        return;

    /* the frame: from each lamp half of the way to the next, so a struck note lights its own part of it */
    double hit[SC_MAX_CHORD_NOTES];
    for (int i = 0; i < f->petals; ++i)
        hit[i] = hit_at(p, m->t_pc[f->pc[i]]);
    const int first = f->root > 0 ? f->root : 0; /* the root is on top */
    for (int i = 0; i < f->petals; ++i) {
        float x, y0, u, w;
        const int note = (first + i) % f->petals;
        gate_corner(i, f->petals, r, &x, &y0);
        if (f->petals < 3) {
            beam(p, l->cx + x, l->cy - 0.7f * r, l->cx + x, l->cy, GATE_FRAME * s, colour, hit[note]);
            beam(p, l->cx + x, l->cy, l->cx + x, l->cy + 0.7f * r, GATE_FRAME * s, colour, hit[note]);
            continue;
        }
        for (int side = -1; side <= 1; side += 2) {
            gate_corner((i + side + f->petals) % f->petals, f->petals, r, &u, &w);
            beam(p, l->cx + x, l->cy + y0, l->cx + 0.5f * (x + u), l->cy + 0.5f * (y0 + w), GATE_FRAME * s, colour, hit[note]);
        }
    }
    /* what richness adds: small lamps halfway along the sides, all of them there, the played ones filled */
    for (int i = 0; i < f->petals && f->petals > 2; ++i) {
        float x, y0, u, w;
        const int filled = i < f->added;
        const double h = filled ? hit_at(p, m->t_pc[f->add_pc[i]]) : 0.0;
        gate_corner(i, f->petals, r, &x, &y0);
        gate_corner((i + 1) % f->petals, f->petals, r, &u, &w);
        round_shape(p, l->cx + 0.5f * (x + u), l->cy + 0.5f * (y0 + w), (filled ? 13.0f + 3.0f * (float)h : 7.0f) * s, p->th->ink, h, filled);
    }
    /* the lamps; the root is square and larger */
    for (int i = 0; i < f->petals; ++i) {
        float x, y0;
        const int note = (first + i) % f->petals;
        const float grow = 1.0f + 0.25f * (float)hit[note];
        gate_corner(i, f->petals, r, &x, &y0);
        if (note == f->root) {
            const float q = 0.9f * GATE_ROOT * s * grow;
            box(p, l->cx + x - q, l->cy + y0 - q, l->cx + x + q, l->cy + y0 + q, colour, hit[note], 1);
        } else {
            round_shape(p, l->cx + x, l->cy + y0, GATE_LAMP * s * grow, colour, hit[note], 1);
        }
    }
}

/* ---- LEDGES -------------------------------------------------------------------------- */

/* One of a chord to come: plain, half of the way to the dark. */
static void ledge_far(const painter *p, float x0, float x1, float y, float half, uint32_t colour, int hue)
{
    const uint32_t c = material_mix(ink(p, colour, hue), p->ground, 0.3);
    const int px = 2, x = (int)x0 & ~1, w = ((int)x1 & ~1) - x, top = (int)(y - half) & ~1, h = (int)(2.0f * half) & ~1;
    if (w < 4)
        return;
    gfx_rect(p->g, x, top - px, w, h + 2 * px, p->ground);
    gfx_rect(p->g, x, top, w, h, c);
}

/* A ledge from x0 to x1, a piece every half bar. */
static void ledge(const painter *p, float x0, float x1, float y, float half, float piece, uint32_t colour, double hit)
{
    while (x1 - x0 > 7.0f) {
        const float end = x1 - x0 > 1.25f * piece ? x0 + piece : x1;
        beam(p, x0, y, end, y, 2.0f * half, colour, hit);
        x0 = end;
    }
}

/* The last note of a player, as its own shape on the ledge of that note. */
static void hopper(const painter *p, const stage_model *m, const stage_layout *l, player_kind kind, float dx)
{
    const stage_copy *last = NULL;
    for (int i = 0; i < STAGE_COPIES; ++i) {
        const stage_copy *c = &m->copy[i];
        if (c->used && c->t <= p->now && c->seat < SC_MAX_SEATS && stage_player_for_role(p->v->song->seats[c->seat].role) == kind &&
            !((p->v->muted >> c->seat) & 1u) && (!last || c->t > last->t))
            last = c;
    }
    if (!last || p->now - last->t > 8.0 * p->v->beat_ms)
        return;
    const double hit = hit_at(p, last->t);
    const float s = l->scale, r = 11.0f * s, x = l->cx + dx * s;
    const float y = l->cy + (ledge_y(last->pitch, p->v->song->key_root) - 12.0f - 10.0f * (float)hit) * s - r;
    if (kind == PLAYER_BASS) {
        round_shape(p, x, y, r, player_colour[kind], hit, 1);
    } else {
        const float up[6] = { x, y - r, x + r, y + r, x - r, y + r }, four[8] = { x, y - r, x + r, y, x, y + r, x - r, y };
        shape(p, kind == PLAYER_ARP ? up : four, kind == PLAYER_ARP ? 3 : 4, player_colour[kind], hit, 1);
    }
}

void stage_ledges_draw(const painter *p, const stage_model *m, const stage_layout *l)
{
    const stage_view *v = p->v;
    const float s = l->scale, now = l->cx + LEDGE_NOW * s, piece = 0.5f * LEDGE_BAR * s, right = (float)v->w + 8.0f;
    const int key = v->song->key_root;
    stage_position pos = v->pos;
    picture_chord c[AHEAD];
    if (v->motion == MOTION_OFF) { /* the chord stands from its beginning until the next one comes */
        pos.to_next += pos.since;
        pos.at -= pos.since;
        if (pos.at < 0.0)
            pos.at += pos.loop;
        pos.since = 0.0;
    }
    const int n = picture_ahead(v->song, &pos, 4.0 * SC_PPQ * 4.0, c, AHEAD);
    for (int i = n - 1; i >= 0; --i) {
        flower_spec next;
        const flower_spec *f = &m->cur;
        float x0 = l->cx + ledge_x(c[i].from, v->song->tempo_bpm) * s, x1 = l->cx + ledge_x(c[i].to, v->song->tempo_bpm) * s;
        if (i) {
            stage_flower_spec(v->song, c[i].slot, v->density, &next);
            f = &next;
        }
        if (x0 > right)
            continue;
        x0 = fmaxf(x0, now - 56.0f * s);
        x1 = fminf(x1, right);
        const uint32_t colour = flower_colour[f->hue];
        for (int j = 0; j < f->added && !i; ++j) {
            const double hit = hit_at(p, m->t_pc[f->add_pc[j]]);
            ledge(p, x0, x1, l->cy + (ledge_y(f->add_pc[j], key) + 5.0f * (float)hit) * s, 4.0f * s, piece, p->th->ink, hit);
        }
        for (int j = 0; j < f->petals; ++j) {
            const double hit = i ? 0.0 : hit_at(p, m->t_pc[f->pc[j]]);
            const float y = l->cy + (ledge_y(f->pc[j], key) + 5.0f * (float)hit) * s, half = (j == f->root ? 8.0f : 5.5f) * s;
            if (i) {
                ledge_far(p, x0, x1, y, half, colour, m->cur.hue);
                if (j == f->root) /* its stud */
                    ledge_far(p, x0, x0 + 14.0f * s, y, 13.0f * s, colour, m->cur.hue);
                continue;
            }
            ledge(p, x0, x1, y, half, piece, colour, hit);
            if (j == f->root)
                beam(p, x0 - 2.0f * s, y, x0 + 14.0f * s, y, 26.0f * s, colour, hit);
        }
    }
    /* now */
    const float top = l->cy + (LEDGE_LOW - 11.0f * LEDGE_STEP - 26.0f) * s;
    const float mark[6] = { now - 7.0f * s, top - 9.0f * s, now + 7.0f * s, top - 9.0f * s, now, top + 2.0f * s };
    gfx_poly(p->g, mark, 3, ink(p, p->th->ink, m->cur.hue));
    hopper(p, m, l, PLAYER_BASS, LEDGE_NOW - 30.0f);
    hopper(p, m, l, PLAYER_ARP, LEDGE_NOW);
    hopper(p, m, l, PLAYER_LEAD, LEDGE_NOW + 30.0f);
}
