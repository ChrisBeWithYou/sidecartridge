/* Drawing the Stage. See stage.h. */
#include "stage.h"
#include "material.h"
#include "motion.h"
#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_F 3.14159265f

typedef char players_have_colours[THEME_PLAYERS == PLAYER_KINDS ? 1 : -1];
typedef char hues_have_colours[THEME_HUES == HUE_COUNT ? 1 : -1];

/* Flower radii at scale 1. */
#define INNER_0     28.0f
#define INNER_1     100.0f
#define ROOT_EXTRA  12.0f
#define OUTER_0     84.0f
#define OUTER_1     140.0f
#define OUTER_1_SPARSE 112.0f
#define SEED_R      148.0f
#define DISC_R      22.0f
#define NOTE_GROW   12.0f
#define DISC_GROW   8.0f
#define SWELL       0.14f
#define TURN_DEG    6.0f
#define BUD_R       24.0f

typedef struct painter {
    gfx *g;
    const stage_view *v;
    const material *mat;
    const theme *th;
    uint32_t ground;
    uint32_t backing; /* inside the petals nobody plays */
    double now;
    double phase;     /* 0..1 through the current beat, 1 when none is running */
} painter;

static mat_shape shape_of(const painter *p, const float *pts, int n, uint32_t colour)
{
    mat_shape s;
    memset(&s, 0, sizeof s);
    s.pts = pts;
    s.n = n;
    s.colour = colour;
    s.ground = p->ground;
    s.phase = 1.0;
    s.degrade = p->v->degrade;
    return s;
}

/* How strongly something hit at t0 shows now, in the material's own steps. */
static double hit_at(const painter *p, double t0)
{
    if (p->v->motion == MOTION_OFF)
        return 0.0;
    return p->mat->pose(stage_hit(p->now, t0, p->v->beat_ms));
}

/* ---- Flower -------------------------------------------------------------------- */

/* A petal along angle a (0 = up, clockwise) from r0 to r1, half as wide as hw doubled.
 * Narrow at the root, widest past the middle, blunt at the tip. Convex. */
#define PETAL_PTS 14
static void petal(float cx, float cy, float a, float r0, float r1, float hw, float *pts)
{
    static const float at[7] = { 0.0f, 0.18f, 0.42f, 0.64f, 0.82f, 0.94f, 1.0f };
    static const float wide[7] = { 0.42f, 0.70f, 0.94f, 1.0f, 0.86f, 0.58f, 0.26f };
    float dx = sinf(a), dy = -cosf(a);
    for (int i = 0; i < 7; ++i) {
        float r = r0 + (r1 - r0) * at[i], w = hw * wide[i];
        pts[2 * i] = cx + dx * r - dy * w;
        pts[2 * i + 1] = cy + dy * r + dx * w;
        int k = PETAL_PTS - 1 - i;
        pts[2 * k] = cx + dx * r + dy * w;
        pts[2 * k + 1] = cy + dy * r - dx * w;
    }
}

static void draw_petal(const painter *p, float cx, float cy, float a, float r0, float r1,
                       float hw, uint32_t colour, double hit, int filled)
{
    float pts[2 * PETAL_PTS];
    if (r1 - r0 < 6.0f)
        return;
    petal(cx, cy, a, r0, r1, hw, pts);
    mat_shape s = shape_of(p, pts, PETAL_PTS, colour);
    s.hit = hit;
    s.keyline = filled;
    if (filled) {
        s.axis = 1;
        s.phase = p->phase;
        s.bx = cx + sinf(a) * r0;
        s.by = cy - cosf(a) * r0;
        s.tx = cx + sinf(a) * r1;
        s.ty = cy - cosf(a) * r1;
        p->mat->fill(p->g, &s);
    } else {
        s.backing = p->backing;
        p->mat->edge(p->g, &s);
    }
}

static const float inner_wide[SC_MAX_CHORD_NOTES + 1] = { 0, 38, 38, 38, 35, 31, 27 };
static const float outer_wide[SC_MAX_CHORD_NOTES + 1] = { 0, 30, 30, 30, 25, 20, 16 };

/* since < 0: the old flower, folding by `fold`; otherwise the time since it began to open. */
static void draw_flower(const painter *p, const stage_model *m, const flower_spec *f, float cx,
                        float cy, float scale, float turn, double since, double fold)
{
    int n = f->petals;
    if (n <= 0)
        return;
    uint32_t hue = flower_colour[f->hue], ink = p->th->ink;
    float outer1 = f->density == 0 ? OUTER_1_SPARSE : OUTER_1;
    float step = 2.0f * PI_F / (float)n;

    if (f->density == 2) {
        for (int j = 0; j < 2 * n; ++j) {
            double u = since < 0.0 ? fold : stage_petal_open(j % n, since);
            if (u < 0.9)
                continue; /* seeds only on an open flower */
            float a = turn + 0.5f * step * (float)j, r = SEED_R * scale;
            int x = (int)floorf((cx + sinf(a) * r) / 4.0f) * 4, y = (int)floorf((cy - cosf(a) * r) / 4.0f) * 4;
            gfx_rect(p->g, x - 4, y - 4, 8, 8, hue);
        }
    }
    for (int j = 0; j < 2 * n; ++j) {
        int k = j % n;
        float u = (float)(since < 0.0 ? fold : stage_petal_open(k, since));
        int filled = k < f->added;
        double hit = filled && since >= 0.0 ? hit_at(p, m->t_pc[f->add_pc[k]]) : 0.0;
        float r0 = OUTER_0 * scale, r1 = outer1 * scale;
        draw_petal(p, cx, cy, turn + ((float)j + 0.5f) * 0.5f * step, r0,
                   r0 + (r1 - r0) * u + NOTE_GROW * 0.5f * (float)hit,
                   outer_wide[n] * scale * (0.1f + 0.9f * u), ink, hit, filled);
    }
    for (int i = 0; i < n; ++i) {
        float u = (float)(since < 0.0 ? fold : stage_petal_open(i, since));
        double hit = since >= 0.0 ? hit_at(p, m->t_pc[f->pc[i]]) : 0.0;
        float r0 = INNER_0 * scale, r1 = (INNER_1 + (i == f->root ? ROOT_EXTRA : 0.0f)) * scale;
        draw_petal(p, cx, cy, turn + step * (float)i, r0,
                   r0 + (r1 - r0) * u + NOTE_GROW * (float)hit,
                   inner_wide[n] * scale * (0.1f + 0.9f * u), hue, hit, 1);
    }
}

static void draw_disc(const painter *p, float cx, float cy, float r, uint32_t colour, double hit)
{
    float pts[32];
    for (int i = 0; i < 16; ++i) {
        float a = 2.0f * PI_F * ((float)i + 0.5f) / 16.0f;
        pts[2 * i] = cx + r * cosf(a);
        pts[2 * i + 1] = cy + r * sinf(a);
    }
    mat_shape s = shape_of(p, pts, 16, colour);
    s.hit = hit;
    s.keyline = 1;
    p->mat->fill(p->g, &s);
}

/* The next chord's flower in miniature. */
static void draw_bud(const painter *p, const flower_spec *f, float cx, float cy, float r, float turn)
{
    for (int i = 0; i < f->petals; ++i) {
        float pts[2 * PETAL_PTS];
        petal(cx, cy, turn + 2.0f * PI_F * (float)i / (float)f->petals, r * 0.22f, r,
              r * (f->petals > 4 ? 0.26f : 0.34f), pts);
        mat_shape s = shape_of(p, pts, PETAL_PTS, flower_colour[f->hue]);
        p->mat->fill(p->g, &s);
    }
    int c = (int)(r / 12.0f + 0.5f) * 2;
    gfx_rect(p->g, (int)cx - c, (int)cy - c, 2 * c, 2 * c, p->th->ink);
}

/* ---- Players ------------------------------------------------------------------- */

/* A player's outline inside a size x size box standing on (cx, feet). */
static int player_shape(int kind, float cx, float feet, float size, float *pts)
{
    static const float pad[] = { -0.55f, 0.36f, 0.55f, 0.36f, 0.55f, 1, -0.55f, 1 };
    static const float keys[] = { -0.5f, 0, 0.5f, 0, 0.5f, 1, -0.5f, 1 };
    static const float strings[] = { -0.3f, 0, 0.3f, 0, 0.3f, 1, -0.3f, 1 };
    static const float horns[] = { -0.5f, 0.32f, 0.5f, 0, 0.5f, 1, -0.5f, 0.68f };
    static const float arp[] = { 0, 0, 0.54f, 1, -0.54f, 1 };
    static const float lead[] = { 0, 0, 0.5f, 0.5f, 0, 1, -0.5f, 0.5f };
    static const float drums[] = { -0.27f, 0, 0.27f, 0, 0.54f, 0.5f, 0.27f, 1, -0.27f, 1,
                                   -0.54f, 0.5f };
    static const struct { const float *p; int n; } shapes[PLAYER_KINDS] = {
        { keys, 4 }, { pad, 4 }, { strings, 4 }, { horns, 4 }, { NULL, 16 }, { arp, 3 },
        { lead, 4 }, { drums, 6 },
    };
    int n = shapes[kind].n;
    for (int i = 0; i < n; ++i) {
        float x, y;
        if (shapes[kind].p) {
            x = shapes[kind].p[2 * i];
            y = shapes[kind].p[2 * i + 1];
        } else {
            float a = 2.0f * PI_F * ((float)i + 0.5f) / 16.0f;
            x = 0.51f * cosf(a);
            y = 0.5f + 0.51f * sinf(a);
        }
        pts[2 * i] = cx + x * size;
        pts[2 * i + 1] = feet - size + y * size;
    }
    return n;
}

/* The pulse width a chip player's Tone selects, for the notch. */
static float duty_of(const sc_seat *s)
{
    static const float duty[4] = { 0.125f, 0.25f, 0.5f, 0.75f };
    float tone = s->patch.macros[SC_MACRO_TONE];
    if (tone >= 0.8f || s->role == SC_SEAT_BASS || s->role == SC_SEAT_DRUMS)
        return 0.0f; /* noise, triangle and the drum kit have no pulse */
    int zone = tone > 0.0f ? (int)(tone * 5.0f) : 0;
    return duty[zone > 3 ? 3 : zone];
}

static void dashed_square(gfx *g, int cx, int feet, int size, uint32_t c)
{
    int x0 = cx - size / 2, y0 = feet - size;
    for (int d = 0; d < size; d += 16) {
        gfx_rect(g, x0 + d, y0, 8, 4, c);
        gfx_rect(g, x0 + d, y0 + size - 4, 8, 4, c);
        gfx_rect(g, x0, y0 + d + (d ? 0 : 4), 4, d && d + 8 < size ? 8 : 4, c);
        gfx_rect(g, x0 + size - 4, y0 + d + (d ? 0 : 4), 4, d && d + 8 < size ? 8 : 4, c);
    }
}

static void brackets(gfx *g, int x, int y, int w, int h, uint32_t c)
{
    const int t = 4, len = 16;
    for (int k = 0; k < 4; ++k) {
        int cx = k & 1 ? x + w - len : x, cy = k & 2 ? y + h - t : y;
        gfx_rect(g, cx, cy, len, t, c);
        gfx_rect(g, k & 1 ? x + w - t : x, k & 2 ? y + h - len : y + t, t, len - t, c);
    }
}

static void draw_players(const painter *p, const stage_model *m, const stage_layout *l,
                         const stage_chair *chairs)
{
    gfx *g = p->g;
    const stage_view *v = p->v;
    float pts[40];

    /* the copies fly behind the players */
    if (v->motion == MOTION_FULL && !v->degrade) {
        for (int i = 0; i < l->chairs; ++i) {
            const stage_chair *c = &chairs[i];
            if (c->state != CHAIR_PLAYING || c->kind == PLAYER_DRUMS)
                continue;
            for (int k = 0; k < STAGE_COPIES; ++k) {
                const stage_copy *cp = &m->copy[k];
                double t = p->now - cp->t;
                if (!cp->used || cp->seat != c->seat || t < 0.0 || t >= STAGE_COPY_MS)
                    continue;
                float rise = (24.0f + 56.0f * (float)stage_pitch_height(cp->pitch)) *
                             (float)ease_out(t / STAGE_COPY_MS);
                float feet = (float)(l->feet_y - l->hit) - rise;
                int n = player_shape(c->kind, (float)l->chair_x[i], feet,
                                     t > 0.7 * STAGE_COPY_MS ? 6.0f : 12.0f, pts);
                mat_shape s = shape_of(p, pts, n, player_colour[c->kind]);
                s.hit = 1.0;
                p->mat->fill(g, &s);
            }
        }
    }

    for (int i = 0; i < l->chairs; ++i) {
        const stage_chair *c = &chairs[i];
        int x = l->chair_x[i], sel = i == v->selected;
        char num[2] = { (char)('1' + i), '\0' };
        int nw = font_measure(FONT_UI_M, num);
        if (sel) {
            brackets(g, x - l->pitch / 2 + 4, l->feet_y - l->hit - 20, l->pitch - 8, l->hit + 24,
                     p->th->focus);
            gfx_rect(g, x - 12, l->number_y, 24, 16, p->th->focus);
        }
        uint32_t nc = sel ? p->th->label_ink : c->state == CHAIR_MUTED ? p->th->sec : p->th->ink;
        if (c->state == CHAIR_EMPTY) {
            dashed_square(g, x, l->feet_y, STAGE_EMPTY, p->th->sec);
            if (sel)
                gfx_text_center(g, FONT_UI_M, x, l->number_y, nc, num);
            continue;
        }
        const sc_seat *seat = &v->song->seats[c->seat];
        uint32_t colour = player_colour[c->kind];
        int muted = c->state == CHAIR_MUTED;
        double hit = muted ? 0.0 : hit_at(p, m->t_seat[c->seat]);
        double jump = hit;
        if (c->kind == PLAYER_DRUMS) /* a soft tap on a cymbal is a small jump */
            jump *= 0.4 + 0.6 * (double)m->v_seat[c->seat];
        if (v->motion == MOTION_CALM)
            jump *= 0.5;
        float feet = (float)l->feet_y + (muted ? 8.0f : -stage_player_hop(jump));
        float size = stage_player_size(l, jump);
        int n = player_shape(c->kind, (float)x, feet, size, pts);
        mat_shape s = shape_of(p, pts, n, colour);
        s.hit = hit;
        s.keyline = 1;
        s.trait = seat->patch.engine == SC_ENGINE_CHIP ? duty_of(seat) : 0.0f;
        if (muted) {
            p->mat->edge(g, &s);
        } else {
            p->mat->fill(g, &s);
            if (c->kind == PLAYER_DRUMS && v->motion == MOTION_FULL && !v->degrade)
                p->mat->burst(g, (float)x, feet - 0.5f * size, size,
                              (float)(stage_burst(p->now - m->t_seat[c->seat]) *
                                      (0.4 + 0.6 * (double)m->v_seat[c->seat])), colour);
        }
        gfx_text_center(g, FONT_UI_M, x, l->number_y, nc, num);
        if (muted)
            gfx_rect(g, x - nw / 2 - 5, l->number_y + 7, nw + 10, 2, nc);
    }
}

/* ---- Text ---------------------------------------------------------------------- */

static void draw_text(const painter *p, const stage_layout *l)
{
    gfx *g = p->g;
    const stage_view *v = p->v;
    const theme *th = p->th;
    char root[SC_SYMBOL_MAX], rest[SC_SYMBOL_MAX], bass[SC_SYMBOL_MAX], buf[24];

    stage_split_symbol(v->chord, root, rest, bass);
    int x = l->left + gfx_text(g, FONT_XL, l->left, 16, th->ink, root) + 4;
    /* a long name steps down a size before it could run into the next chord */
    int room = l->right - 64 - font_measure(FONT_UI_L, v->next) - 24 - x;
    if (font_measure(FONT_UI_L, rest) > room)
        gfx_text(g, FONT_UI_M, x, 24, th->ink, rest);
    else
        gfx_text(g, FONT_UI_L, x, 18, th->ink, rest);
    gfx_text(g, FONT_UI_L, x, 48, th->sec, bass);
    gfx_text(g, FONT_UI_M, l->left, 88, th->ink, v->style);

    /* right: tempo, era, density */
    int rx = l->right;
    for (int i = 2; i >= 0; --i) {
        rx -= 8;
        if (i <= v->density)
            gfx_rect(g, rx, 92, 8, 8, th->ink);
        else
            gfx_rect_outline(g, rx, 92, 8, 8, 2, th->sec);
        rx -= 4;
    }
    const char *era = band_names[v->band];
    rx -= 8 + pix_measure(era, 2);
    gfx_pix(g, 2, rx, 89, th->ink, era);
    snprintf(buf, sizeof buf, "%d", (int)(v->song->tempo_bpm + 0.5f));
    gfx_text_right(g, FONT_UI_M, rx - 12, 88, th->ink, buf);

    int nx = l->right - 64;
    if (!v->playing) {
        gfx_text_right(g, FONT_UI_L, nx, 48, th->ink, "START");
    } else if (*v->next) {
        gfx_text_right(g, FONT_UI_M, nx, 28, th->sec, "NEXT");
        gfx_text_right(g, FONT_UI_L, nx, 46, th->ink, v->next);
    }
}

/* ---- Screen -------------------------------------------------------------------- */

void stage_draw(const stage_model *m, gfx *g, const stage_view *v, double now)
{
    painter p;
    p.g = g;
    p.v = v;
    p.mat = material_get(v->family);
    p.th = &theme_dark; /* the Stage is always dark */
    p.ground = stage_ground[v->band];
    p.backing = SC_RGB(((p.ground >> 1) & 0x7F7F7Fu) + ((p.th->sec >> 3) & 0x1F1F1Fu) +
                       ((p.ground >> 2) & 0x3F3F3Fu));
    p.now = now;
    p.phase = 1.0;

    stage_chair chairs[STAGE_MAX_CHAIRS];
    stage_layout l;
    stage_layout_compute(&l, v->w, v->h, stage_seat_players(v->song, chairs));

    gfx_clear(g, p.ground);

    double beat_u = (now - m->t_beat) / v->beat_ms, bar_u = (now - m->t_bar) / v->beat_ms;
    int moving = v->motion != MOTION_OFF && v->playing;
    if (moving && beat_u >= 0.0 && beat_u < 1.0)
        p.phase = beat_u;

    /* waves: a thin one every beat, a wide coloured one to the corners on the bar */
    if (moving && bar_u >= 0.0 && bar_u < 1.0) {
        p.mat->ring(g, l.cx, l.cy, 40.0f + (float)ease_out(bar_u) * 0.75f * (float)v->w, 8.0f,
                    SC_ALPHA(flower_colour[m->cur.hue], (uint32_t)(200.0 * (1.0 - bar_u))));
    } else if (moving && beat_u >= 0.0 && beat_u < 1.0) {
        p.mat->ring(g, l.cx, l.cy, 40.0f + (float)ease_out(beat_u) * 0.44f * (float)v->w, 4.0f,
                    SC_ALPHA(p.th->ink, (uint32_t)(110.0 * (1.0 - beat_u))));
    }

    /* the flower: swells and turns on the beat, breathes when stopped */
    double pulse = v->playing ? hit_at(&p, m->t_beat) : 0.0;
    float swell = 1.0f, turn = 0.0f;
    if (v->motion != MOTION_OFF) {
        turn = TURN_DEG * PI_F / 180.0f * (float)((double)(m->beats % 60u) - pulse);
        if (v->playing) {
            swell += SWELL * (float)pulse * (v->motion == MOTION_CALM ? 0.5f : 1.0f);
        } else {
            double four = 4.0 * v->beat_ms, t = now - four * floor(now / four);
            swell += 0.03f * sinf(2.0f * PI_F * (float)(t / four));
        }
    }
    float scale = l.scale * swell;
    double since = v->motion == MOTION_OFF ? 1e9 : now - m->t_change;
    double fold = stage_petal_fold(since);
    if (fold > 0.0)
        draw_flower(&p, m, &m->old, l.cx, l.cy, scale, turn, -1.0, fold);
    draw_flower(&p, m, &m->cur, l.cx, l.cy, scale, turn, since < 0.0 ? 0.0 : since, 0.0);
    double bass = hit_at(&p, m->t_bass);
    draw_disc(&p, l.cx, l.cy, DISC_R * scale + DISC_GROW * (float)bass,
              player_colour[PLAYER_BASS], bass);

    /* the bud: waits in the corner, flies in for the last moment before the change */
    float bx = (float)(v->w - 64), by = 64.0f;
    if (!v->playing) {
        float tri[6] = { bx - 14.0f, by - 20.0f, bx + 22.0f, by, bx - 14.0f, by + 20.0f };
        mat_shape s = shape_of(&p, tri, 3, p.th->ink);
        p.mat->fill(g, &s);
    } else if (v->pos.next >= 0) {
        flower_spec bud;
        stage_flower_spec(v->song, v->pos.next, v->density, &bud);
        float r = BUD_R, x = bx, y = by;
        if (moving && v->pos.next != v->pos.chord && v->next_ms < STAGE_BUD_MS) {
            float u = (float)ease_in(1.0 - v->next_ms / STAGE_BUD_MS);
            x += (l.cx - bx) * u;
            y += (l.cy - by) * u;
            r += 14.0f * u;
        } else if (moving && since < T_S + T_M) {
            r *= (float)ease_out(motion_progress(since, T_S, T_M)); /* the one after it */
        }
        if (r >= 8.0f)
            draw_bud(&p, &bud, x, y, r, turn);
    }

    draw_players(&p, m, &l, chairs);
    draw_text(&p, &l);
}
