/* Drawing the Stage. See stage.h. */
#include "stage.h"
#include "keys.h"
#include "material.h"
#include "motion.h"
#include "picker.h"
#include "place.h"
#include "stage_flower.h"
#include "stage_pictures.h"
#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_F 3.14159265f

typedef char players_have_colours[THEME_PLAYERS == PLAYER_KINDS ? 1 : -1];
typedef char hues_have_colours[THEME_HUES == HUE_COUNT ? 1 : -1];

#define BUD_R       24.0f
#define SHINE_AT    320.0 /* ms after the bar line */

/* How strongly something hit at t0 shows now, in the material's own steps. */
static double hit_at(const painter *p, double t0)
{
    if (p->v->motion == MOTION_OFF)
        return 0.0;
    return p->mat->pose(stage_hit(p->now, t0, p->v->beat_ms));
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

/* Behind the drummer while a fill goes on: rays that turn with every hit. */
static void fill_star(const painter *p, const stage_model *m, float cx, float cy, float size,
                      float out, float hit)
{
    const float turn = 0.13f * (float)(m->hits % 48u) + 0.12f * hit;
    const mat_place *place = place_of(p->v->engine);
    const uint32_t ink = place && place->one_ink ? place->wave(m->cur.hue) : 0;
    for (int i = 0; i < 12; ++i) {
        const float a = turn + 2.0f * PI_F * (float)i / 12.0f, w = i & 1 ? 0.07f : 0.10f;
        const float r0 = 0.62f * size, r1 = r0 + size * out * ((i & 1 ? 0.30f : 0.48f) + 0.22f * hit);
        const float ray[6] = { cx + sinf(a - w) * r0, cy - cosf(a - w) * r0, cx + sinf(a) * r1,
                               cy - cosf(a) * r1, cx + sinf(a + w) * r0, cy - cosf(a + w) * r0 };
        const uint32_t c = ink ? ink : i & 1 ? p->th->flash : p->th->focus;
        if (p->mat->ray)
            p->mat->ray(p->g, ray, c);
        else
            gfx_poly(p->g, ray, 3, c);
    }
}

static void draw_players(const painter *p, const stage_model *m, const stage_layout *l,
                         const stage_chair *chairs)
{
    gfx *g = p->g;
    const stage_view *v = p->v;
    float pts[40];
    /* a change on its way blinks with the eighths, or steadily while nothing plays */
    double eighth = (p->now - m->t_beat) / (0.5 * v->beat_ms);
    int blink = (int)(eighth - 2.0 * floor(0.5 * eighth)) & 1;

    /* the copies fly behind the players */
    if (v->motion == MOTION_FULL && !v->degrade) {
        for (int i = 0; i < l->chairs; ++i) {
            const stage_chair *c = &chairs[i];
            /* a muted lead has rested, not lost its instrument: what you play still flies */
            if ((c->state != CHAIR_PLAYING && c->seat != v->lead_seat) || c->state == CHAIR_EMPTY ||
                c->kind == PLAYER_DRUMS)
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
                material_of(v->song->seats[c->seat].patch.engine)->fill(g, &s);
            }
        }
    }

    for (int i = 0; i < l->chairs; ++i) {
        const stage_chair *c = &chairs[i];
        int x = l->chair_x[i], sel = i == v->selected;
        char num[2] = { (char)('1' + i), '\0' };
        int nw = font_measure(FONT_UI_M, num), wait = (int)((v->waiting >> c->seat) & 1u);
        int struck = (int)((v->want_muted >> c->seat) & 1u);
        if (x < -l->pitch || x > v->w + l->pitch)
            continue;
        if (sel) {
            brackets(g, x - l->pitch / 2 + 4, l->feet_y - l->hit - 20, l->pitch - 8, l->hit + 24,
                     p->th->focus);
            if (!v->mute_hint)
                gfx_rect(g, x - 12, l->number_y, 24, 16, p->th->focus);
        }
        uint32_t nc = sel ? p->th->label_ink : struck ? p->th->sec : p->th->ink;
        int hidden = wait && blink;
        if (c->state == CHAIR_EMPTY) {
            dashed_square(g, x, l->feet_y, STAGE_EMPTY, p->th->sec);
            if ((sel || wait) && !hidden)
                gfx_text_center(g, FONT_UI_M, x, l->number_y, nc, num);
            continue;
        }
        const sc_seat *seat = &v->song->seats[c->seat];
        const material *mat = material_of(seat->patch.engine);
        double walk = v->motion == MOTION_OFF ? 1.0 : stage_walk(m, c->seat, p->now);
        if (walk <= 0.0)
            continue; /* still in the wings */
        uint32_t colour = player_colour[c->kind];
        int muted = c->state == CHAIR_MUTED && c->seat != v->lead_seat;
        double star = c->kind == PLAYER_DRUMS && !muted && v->motion != MOTION_OFF
                          ? stage_fill_star(m, p->now) : 0.0;
        double hit = muted || walk < 1.0 || v->motion == MOTION_OFF ? 0.0
                     : mat->pose(stage_hit(p->now, m->t_seat[c->seat], v->beat_ms));
        double jump = hit;
        if (c->kind == PLAYER_DRUMS) /* a soft tap on a cymbal is a small jump */
            jump *= 0.4 + 0.6 * (double)m->v_seat[c->seat];
        if (v->motion == MOTION_CALM)
            jump *= 0.5;
        float feet = (float)l->feet_y + (muted ? 8.0f : -stage_player_hop(jump)) -
                     (v->motion == MOTION_CALM ? 60.0f : 180.0f) * (float)(1.0 - walk);
        float size = stage_player_size(l, jump);
        int n = player_shape(c->kind, (float)x, feet, size, pts);
        mat_shape s = shape_of(p, pts, n, colour);
        s.hit = hit;
        s.keyline = 1;
        s.trait = material_trait(seat);
        if (star > 0.0)
            fill_star(p, m, (float)x, feet - 0.5f * size, (float)l->hit, (float)star, (float)hit);
        if (c->seat == v->lead_seat && mat->chosen) /* your player: the melody is yours now */
            mat->chosen(g, (float)x, feet - 0.5f * size, 0.68f * size, p->th->focus);
        else if (c->seat == v->lead_seat)
            gfx_ring(g, (float)x, feet - 0.5f * size, 0.68f * size, 0.68f * size + 4.0f, 40, p->th->focus);
        if (muted) {
            mat->edge(g, &s);
        } else {
            if (mat->shadow)
                mat->shadow(g, (float)x, (float)l->feet_y + 6.0f, size, (float)l->feet_y - feet);
            mat->fill(g, &s);
            if (c->kind == PLAYER_DRUMS && v->motion == MOTION_FULL && !v->degrade)
                mat->burst(g, (float)x, feet - 0.5f * size, size,
                              (float)(stage_burst(p->now - m->t_seat[c->seat]) *
                                      (0.4 + 0.6 * (double)m->v_seat[c->seat])), colour);
        }
        if (hidden)
            continue;
        if (place_of(v->engine)) { /* it may be bright there */
            const int half = v->mute_hint ? 18 : 11, more = v->mute_hint ? 5 : 1;
            if (!sel || v->mute_hint)
                gfx_rect(g, x - half, l->number_y - more, 2 * half, 16 + 2 * more, SC_RGB(0x08090C));
        }
        if (v->mute_hint)
            keys_draw_center(g, 1u << picker_mute_button(c->seat), x, l->number_y + 12, KEYS_L,
                             p->th->focus, p->th->sec);
        else
            gfx_text_center(g, FONT_UI_M, x, l->number_y, nc, num);
        if (struck && !v->mute_hint)
            gfx_rect(g, x - nw / 2 - 5, l->number_y + 7, nw + 10, 2, sel ? nc : p->th->ink);
    }
}

/* ---- Text ---------------------------------------------------------------------- */

void stage_draw_keys(gfx *g, int x, int y, int keys)
{
    const theme *th = &theme_dark;
    if (keys & KEYS_CHORD)
        gfx_rect(g, x, y, KEYS_MARK_W / 2, 12, th->focus);
    if (keys & KEYS_MELODY)
        gfx_rect(g, x + KEYS_MARK_W / 2, y, KEYS_MARK_W / 2, 12, th->focus);
    gfx_rect_outline(g, x, y, KEYS_MARK_W, 12, 2, th->sec);
    for (int i = 1; i < 6; ++i) /* the gaps between the keys; the middle one is where the hands part */
        gfx_rect(g, x + i * KEYS_MARK_W / 6 - 1, y + (i == 3 ? 0 : 5), 2, i == 3 ? 12 : 7, i == 3 ? th->ink : th->sec);
}

static void draw_text(const painter *p, const stage_layout *l)
{
    gfx *g = p->g;
    const stage_view *v = p->v;
    const theme *th = p->th;
    char root[SC_SYMBOL_MAX], rest[SC_SYMBOL_MAX], bass[SC_SYMBOL_MAX];

    stage_split_symbol(v->chord, root, rest, bass);
    int x = l->left + gfx_text(g, FONT_XL, l->left, 16, th->ink, root) + 4;
    /* a long name steps down a size before it could run into the next chord */
    int room = l->right - 64 - font_measure(FONT_UI_L, v->next) - 24 - x;
    if (font_measure(FONT_UI_L, rest) > room)
        gfx_text(g, FONT_UI_M, x, 24, th->ink, rest);
    else
        gfx_text(g, FONT_UI_L, x, 18, th->ink, rest);
    gfx_text(g, FONT_UI_L, x, 48, th->sec, bass);
    if (v->by_hand)
        gfx_rect(g, l->left, 80, x - l->left - 4, 4, th->focus);
    gfx_text(g, FONT_UI_M, l->left, 88, th->ink, v->style);
    /* the tempo stands here, clear of the flower whatever the era is called */
    char bpm[16];
    snprintf(bpm, sizeof bpm, "%d", (int)(v->tempo + 0.5f));
    gfx_text(g, FONT_UI_M, l->left + (*v->style ? font_measure(FONT_UI_M, v->style) + 10 : 0), 88,
             v->tempo_waits ? th->focus : th->sec, bpm);
    if (v->tempo_waits) /* under the tempo, or under the form where there is one */
        gfx_text(g, FONT_UI_S, l->left, v->form.count ? STAGE_FORM_Y + STAGE_FORM_H - 1 : 100, th->focus, "FROM THE NEXT BAR");
    if (v->keys)
        stage_draw_keys(g, l->left + (*v->style ? font_measure(FONT_UI_M, v->style) + 10 : 0) + font_measure(FONT_UI_M, bpm) + 12,
                        90, v->keys);

    /* right: era, density */
    const int on_plate = place_of(v->engine) != NULL; /* there it goes over the next chord: a long era name needs the line */
    const int dy = on_plate ? 18 : 92;
    int rx = l->right;
    for (int i = 2; i >= 0; --i) {
        rx -= 8;
        if (i <= v->density)
            gfx_rect(g, rx, dy, 8, 8, th->ink);
        else
            gfx_rect_outline(g, rx, dy, 8, 8, 2, th->sec);
        rx -= 4;
    }
    const char *era = sc_engine_label((uint8_t)v->engine);
    rx = on_plate ? l->right : rx - 8;
    if (p->mat->letters == LETTERS_SMOOTH)
        gfx_text_right(g, FONT_UI_M, rx, 88, th->ink, era);
    else
        material_name(g, p->mat, 2, rx - material_name_width(p->mat, 2, era), 89, th->ink, era);

    int nx = l->right - 64;
    if (!v->playing) {
        gfx_text_right(g, FONT_UI_L, nx, 48, th->ink, "START");
    } else if (*v->next) {
        gfx_text_right(g, FONT_UI_M, nx, 28, v->hand_next ? th->focus : th->sec, v->next_word ? v->next_word : "NEXT");
        gfx_text_right(g, FONT_UI_L, nx, 46, v->hand_next ? th->focus : th->ink, v->next);
    }
}

/* The form under the style's name, a cell for each section: the one that plays is lit, and in its last bar the
 * next one beats. */
static void draw_form(const painter *p, const stage_layout *l)
{
    const stage_form *f = &p->v->form;
    for (int i = 0; i < f->count; ++i) {
        const char s[2] = { f->letter[i], 0 };
        const int x = l->left + 16 * i, lit = p->v->playing && i == f->now;
        const double beat = !p->v->playing || i != f->next ? 0.0 : p->v->motion == MOTION_OFF ? 0.5 : 1.0 - f->beat;
        if (lit)
            gfx_rect(p->g, x, STAGE_FORM_Y, 15, STAGE_FORM_H, p->th->ink);
        gfx_text_center(p->g, FONT_UI_M, x + 8, STAGE_FORM_Y + 1, lit ? p->th->label_ink : material_mix(p->th->sec, p->th->focus, beat), s);
    }
}

/* The plates behind the words, and the loop as a strip of its bars: the one that sounds is lit. */
static void draw_plates(const painter *p, const mat_place *place, const stage_layout *l, int hue)
{
    const stage_view *v = p->v;
    char root[SC_SYMBOL_MAX], rest[SC_SYMBOL_MAX], bass[SC_SYMBOL_MAX], bpm[16];
    const int form = v->form.count > 0;
    const int strip_y = form ? STAGE_FORM_Y + STAGE_FORM_H + 4 : 106;
    const int low = (v->tempo_waits ? STAGE_FORM_Y + (form ? STAGE_FORM_H + 14 : 4) : strip_y + 10);

    stage_split_symbol(v->chord, root, rest, bass);
    const int from = font_measure(FONT_XL, root) + 4, room = l->right - 64 - font_measure(FONT_UI_L, v->next) - 24 - l->left - from;
    int name = font_measure(FONT_UI_L, rest), under = font_measure(FONT_UI_L, bass);
    if (name > room)
        name = font_measure(FONT_UI_M, rest);
    name = from + (name > under ? name : under);
    snprintf(bpm, sizeof bpm, "%d", (int)(v->tempo + 0.5f));
    int line = font_measure(FONT_UI_M, bpm) + (*v->style ? font_measure(FONT_UI_M, v->style) + 10 : 0) + (v->keys ? KEYS_MARK_W + 12 : 0);
    if (line < 16 * v->form.count)
        line = 16 * v->form.count;
    if (v->tempo_waits && line < font_measure(FONT_UI_S, "FROM THE NEXT BAR"))
        line = font_measure(FONT_UI_S, "FROM THE NEXT BAR");
    int wide = name > line ? name : line;
    wide = wide < 164 ? 164 : (wide + 15) / 16 * 16; /* it does not breathe with every chord */
    place->plate(p->g, l->left - 10, 6, wide + 20, low - 6, hue);

    const char *era = sc_engine_label((uint8_t)v->engine);
    const int words = p->mat->letters == LETTERS_SMOOTH ? font_measure(FONT_UI_M, era) : material_name_width(p->mat, 2, era);
    int next = font_measure(FONT_UI_L, v->playing ? v->next : "START"), over = font_measure(FONT_UI_M, v->next_word ? v->next_word : "NEXT");
    next = 64 + (next > over ? next : over);
    const int right = words > next ? words : next;
    place->plate(p->g, l->right - right - 10, 6, right + 20, 110, hue);

    const int bars = (int)(v->pos.loop / (4.0 * SC_PPQ) + 0.5), now = (int)(v->pos.at / (4.0 * SC_PPQ));
    if (bars < 1 || v->tempo_waits)
        return;
    for (int i = 0; i < bars; ++i) {
        const int x0 = l->left + wide * i / bars, x1 = l->left + wide * (i + 1) / bars;
        gfx_rect(p->g, x0, strip_y, x1 - x0 - (bars > 16 ? 1 : 3), 4, v->playing && i == now ? p->th->focus : v->playing && i < now ? p->th->ink : SC_RGB(0x4A4844));
    }
}

/* ---- Pieces for the pages over the Stage ---------------------------------------- */

static void painter_ground(painter *p, uint32_t ground)
{
    p->ground = ground;
    p->backing = SC_RGB(((p->ground >> 1) & 0x7F7F7Fu) + ((p->th->sec >> 3) & 0x1F1F1Fu) +
                        ((p->ground >> 2) & 0x3F3F3Fu));
}

static void painter_init(painter *p, gfx *g, const stage_view *v, int engine, double now)
{
    memset(p, 0, sizeof *p);
    p->g = g;
    p->v = v;
    p->mat = material_of(engine);
    p->th = &theme_dark; /* the Stage is always dark */
    painter_ground(p, p->mat->ground);
    p->now = now;
    p->phase = 1.0;
}

void stage_draw_figure(gfx *g, int kind, int engine, float cx, float feet, float size,
                       int outline, double hit)
{
    if (kind < 0) {
        dashed_square(g, (int)cx, (int)feet, (int)size & ~7, theme_dark.ink);
        return;
    }
    stage_view v;
    painter p;
    float pts[40];
    memset(&v, 0, sizeof v);
    painter_init(&p, g, &v, engine, 0.0);
    int n = player_shape(kind, cx, feet, size, pts);
    mat_shape s = shape_of(&p, pts, n, player_colour[kind]);
    s.hit = p.mat->pose(hit);
    s.keyline = 1;
    if (outline)
        p.mat->edge(g, &s);
    else
        p.mat->fill(g, &s);
}

void stage_draw_emblem(gfx *g, int engine, float cx, float cy, float r, float turn)
{
    static const flower_spec four = { 4, 0, HUE_HOME, 1, { 0, 4, 7, 11 }, { 0 }, 0, 0 };
    stage_view v;
    painter p;
    memset(&v, 0, sizeof v);
    painter_init(&p, g, &v, engine, 0.0);
    stage_flower_bud(&p, &flower_soul, &four, cx, cy, r, turn);
}

/* ---- Screen -------------------------------------------------------------------- */

static void chairs_and_layout(const stage_view *v, stage_chair *chairs, stage_layout *l)
{
    int n = stage_seat_players(v->song, chairs);
    stage_mute_players(chairs, v->muted);
    stage_layout_blend(l, v->w, v->h, v->chairs_from ? v->chairs_from : n,
                       v->chairs ? v->chairs : n, v->motion == MOTION_OFF ? 1.0 : v->chairs_u);
}

void stage_draw_players(const stage_model *m, gfx *g, const stage_view *v, double now)
{
    stage_chair chairs[STAGE_MAX_CHAIRS];
    stage_layout l;
    painter p;
    painter_init(&p, g, v, v->engine, now);
    chairs_and_layout(v, chairs, &l);
    draw_players(&p, m, &l, chairs);
}

static void draw_pieces(const painter *p, const world_piece *q, int n)
{
    for (int i = 0; i < n; ++i)
        p->mat->flat(p->g, q[i].pts, q[i].n, q[i].colour, p->ground, q[i].land);
}

/* What a world moves with: mostly what the chip's scenery does. */
static void world_from(world_view *w, const painter *p, const stage_model *m, const stage_layout *l, const mat_scene *c, int moving)
{
    const int drums = sc_song_find_seat(p->v->song, SC_SEAT_DRUMS);
    memset(w, 0, sizeof *w);
    w->w = c->w;
    w->h = c->h;
    w->feet = c->feet;
    w->cx = l->cx;
    w->cy = l->cy;
    w->scale = l->scale;
    w->now = p->now;
    w->at = p->v->motion == MOTION_OFF ? 0.0 : p->v->pos.at / (double)SC_PPQ;
    w->bar = c->bar;
    w->hit = moving && drums >= 0 && m->v_seat[drums] > 0.55f && !((p->v->muted >> drums) & 1u) ? p->now - m->t_seat[drums] : 1e9;
    w->turned = p->v->motion == MOTION_OFF ? 1e9 : p->now - m->t_change;
    w->hue = flower_colour[m->cur.hue];
    w->hue_old = flower_colour[m->old.hue];
    w->level = c->level;
    w->ripple = moving && m->fill;
    w->degrade = c->degrade;
}

/* The world of a style that has one, instead of the chip's own scenery. */
static void draw_world(const painter *p, const flower_look *k, const mat_scene *c, const world_view *w)
{
    world_piece q[WORLD_PIECES];
    mat_sky sky = { c->w, c->h, c->feet, world_horizon(k, w), k->night, world_tone(k->night, k->accent_a, 0.35f, WORLD_WORDS),
                    k->night_lifted, c->beats };
    p->mat->sky(p->g, &sky);
    draw_pieces(p, q, flower_world(k, w, q, WORLD_PIECES));
}

void stage_draw(const stage_model *m, gfx *g, const stage_view *v, double now)
{
    painter p;
    painter_init(&p, g, v, v->engine, now);

    stage_chair chairs[STAGE_MAX_CHAIRS];
    stage_layout l;
    chairs_and_layout(v, chairs, &l);

    double beat_u = (now - m->t_beat) / v->beat_ms, bar_u = (now - m->t_bar) / v->beat_ms;
    int moving = v->motion != MOTION_OFF && v->playing;
    const flower_look *look = v->plain ? &flower_soul : flower_look_of(m->cur.style - 1);
    const mat_place *place = v->show & STAGE_KEEP ? NULL : place_of(v->engine);
    const int own_world = !place && look->place != PLACE_CHIP; /* until every chip has a place */
    world_view world;
    if (moving && beat_u >= 0.0 && beat_u < 1.0)
        p.phase = beat_u;

    if (place) {
        painter_ground(&p, place->ground(m->cur.hue));
        if (place->backing)
            p.backing = place->backing;
    } else if (own_world && !(v->show & STAGE_KEEP)) {
        painter_ground(&p, look->night);
    }
    if (v->show & STAGE_KEEP) {
        /* over what is there */
    } else if (place || p.mat->back || own_world) {
        mat_scene c;
        memset(&c, 0, sizeof c);
        c.w = v->w;
        c.h = v->h;
        c.horizon = (int)(0.62f * (float)v->h);
        c.feet = l.feet_y;
        c.bar = moving ? hit_at(&p, m->t_bar) * (v->motion == MOTION_CALM ? 0.5 : 1.0) : 0.0;
        c.beats = moving ? (double)m->beats + (beat_u < 0.0 ? 0.0 : beat_u > 1.0 ? 1.0 : beat_u)
                         : (double)m->beats;
        if (v->motion == MOTION_CALM)
            c.beats *= 0.5;
        if (v->motion == MOTION_OFF)
            c.beats = 0.0;
        c.ground = p.ground;
        c.glow = material_mix(flower_colour[m->old.hue], flower_colour[m->cur.hue],
                              motion_progress(now, m->t_change, T_L));
        c.hue = flower_colour[m->cur.hue];
        c.degrade = v->degrade;
        c.cx = l.cx;
        c.cy = l.cy;
        c.scale = l.scale;
        const int chords = sc_song_find_seat(v->song, SC_SEAT_CHORDS);
        c.table = chords >= 0 ? v->song->seats[chords].patch.macros[SC_MACRO_SHAPE] : 0.0f;
        const float keep = v->motion == MOTION_OFF ? 0.0f : v->motion == MOTION_CALM ? 0.5f : 1.0f;
        c.level.chords = keep * v->level.chords;
        c.level.bass = keep * v->level.bass;
        c.level.drums = keep * v->level.drums;
        c.level.loudest = keep * v->level.loudest;
        world_from(&world, &p, m, &l, &c, moving);
        if (place) {
            world_piece q[WORLD_PIECES];
            place->back(g, &c);
            draw_pieces(&p, q, flower_props(look, &world, q, WORLD_PIECES));
        } else if (own_world) {
            draw_world(&p, look, &c, &world);
        } else {
            p.mat->back(g, &c);
        }
        if (!place && !own_world && p.mat->shadow && (v->show & STAGE_SHOW_FLOWER))
            p.mat->shadow(g, l.cx, (float)c.horizon + 34.0f, 150.0f * l.scale, 0.0f);
    } else {
        gfx_clear(g, p.ground);
    }

    /* waves: a thin one every beat, a wide coloured one to the corners on the bar */
    const uint32_t wave = place ? place->wave(m->cur.hue) : p.th->ink, wide_wave = place ? wave : flower_colour[m->cur.hue];
    const int home = !(v->flower_scale > 0.0f);
    const int picture = home && !(v->show & STAGE_KEEP) ? v->picture : PICTURE_FLOWER;
    if (!(v->show & STAGE_SHOW_WAVES) || picture == PICTURE_LEDGES) { /* nothing stands in the middle there */
        /* none */
    } else if (moving && bar_u >= 0.0 && bar_u < 1.0) {
        p.mat->ring(g, l.cx, l.cy, 40.0f + (float)ease_out(bar_u) * 0.75f * (float)v->w, 8.0f,
                    SC_ALPHA(wide_wave, (uint32_t)(200.0 * (1.0 - bar_u))));
    } else if (moving && beat_u >= 0.0 && beat_u < 1.0) {
        p.mat->ring(g, l.cx, l.cy, 40.0f + (float)ease_out(beat_u) * 0.44f * (float)v->w, 4.0f,
                    SC_ALPHA(wave, (uint32_t)(110.0 * (1.0 - beat_u))));
    }
    /* a new cartridge is heard: one heavy wave in the new material */
    double skin = motion_progress(now, m->t_skin, T_XL);
    if (v->motion != MOTION_OFF && skin < 1.0 && !(v->show & STAGE_KEEP))
        p.mat->ring(g, l.cx, l.cy, 40.0f + (float)ease_out(skin) * 0.75f * (float)v->w, 24.0f,
                    SC_ALPHA(wave, (uint32_t)(220.0 * (1.0 - skin))));
    if (place && (v->show & STAGE_SHOW_TEXT))
        draw_plates(&p, place, &l, m->cur.hue);

    /* the flower: swells and turns on its pulse, breathes when stopped */
    flower_time time;
    memset(&time, 0, sizeof time);
    time.now = now;
    time.beat_ms = v->beat_ms;
    time.at = v->pos.at / (double)SC_PPQ;
    time.since = v->pos.since / (double)SC_PPQ;
    time.swing = v->song->swing_grid == 8 ? 0.01 * (double)v->song->swing_pct : 0.5;
    time.steps = p.mat->steps;
    time.playing = v->playing;
    time.m = m;
    double pulse = v->motion == MOTION_OFF ? 0.0 : p.mat->pose(flower_pulse(look, &time));
    float swell = 1.0f, turn = 0.0f, strain = 1.0f;
    if (v->motion != MOTION_OFF) {
        const float half = v->motion == MOTION_CALM ? 0.5f : 1.0f;
        float whirl;
        turn = flower_turn(look, &time, pulse);
        flower_strain(look, &time, &strain, &whirl);
        if (look->turn_how != TURN_COUNT)
            turn = half * (turn + whirl);
        if (v->playing) {
            swell += look->swell * (float)pulse * half;
        } else if (look->rest == REST_BREATHE) {
            double four = 4.0 * v->beat_ms, t = now - four * floor(now / four);
            swell += 0.03f * sinf(2.0f * PI_F * (float)(t / four));
        }
    }
    if (place && place->still)
        turn = 0.0f;
    flower_stand at;
    at.scale = (home ? l.scale : v->flower_scale) * swell * strain;
    at.cx = home ? l.cx : v->flower_cx;
    at.cy = (home ? l.cy : v->flower_cy) + flower_drop(look) * (home ? l.scale : v->flower_scale);
    if (own_world && look->place == PLACE_WATER)
        at.cy += 6.0f * l.scale * (float)pulse; /* afloat: every swell presses it down */
    at.turn = turn;
    at.floor = home ? (float)l.feet_y : at.cy + 100.0f * v->flower_scale;
    at.since = v->motion == MOTION_OFF ? 1e9 : now - m->t_change;
    at.time = &time;
    double since = at.since;
    if (moving && v->motion == MOTION_FULL && !v->degrade && now - m->t_bar < SHINE_AT + T_XL) {
        /* light runs across it once a bar, when a flower that opened on the bar is all out */
        float reach = 175.0f * at.scale * 1.6f;
        p.glint_on = 1;
        p.glint = at.cx + 0.6f * at.cy + reach * (float)(2.0 * motion_progress(now, m->t_bar + SHINE_AT, T_XL) - 1.0);
    }
    if ((v->show & STAGE_SHOW_FLOWER) && picture == PICTURE_GATE) {
        stage_gate_draw(&p, m, &l);
    } else if ((v->show & STAGE_SHOW_FLOWER) && picture == PICTURE_LEDGES) {
        stage_ledges_draw(&p, m, &l);
    } else if (v->show & STAGE_SHOW_FLOWER) {
        const flower_look *was = v->plain ? &flower_soul : flower_look_of(m->old.style - 1);
        flower_stand from = at;
        world_piece q[16];
        from.cy += (flower_drop(was) - flower_drop(look)) * (home ? l.scale : v->flower_scale);
        const int own = home && own_world && !(v->show & STAGE_KEEP);
        if (own && look->stem)
            draw_pieces(&p, q, flower_stem(look, &world, at.cx, at.cy, q, 16));
        stage_flower_leave(&p, m, was, &from);
        at.since = since < 0.0 ? 0.0 : since;
        stage_flower_draw(&p, m, look, &at);
        stage_flower_centre(&p, look, &at, hit_at(&p, m->t_bass));
        if (own)
            draw_pieces(&p, q, flower_waterline(look, &world, q));
        stage_flower_shed(&p, m, look, &at);
    }

    /* the bud: waits in the corner, flies in for the last moment before the change */
    float bx = (float)(v->w - 64), by = 64.0f;
    if (place && (v->show & STAGE_SHOW_TEXT)) /* on its plate */
        painter_ground(&p, SC_RGB(0x08090C));
    if (!(v->show & STAGE_SHOW_BUD)) {
        /* none */
    } else if (!v->playing) {
        float tri[6] = { bx - 14.0f, by - 20.0f, bx + 22.0f, by, bx - 14.0f, by + 20.0f };
        mat_shape s = shape_of(&p, tri, 3, p.th->ink);
        p.mat->fill(g, &s);
    } else if (v->pos.next >= 0) {
        flower_spec bud;
        stage_flower_spec(v->song, v->pos.next, v->density, &bud);
        float r = BUD_R, x = bx, y = by;
        if (moving && picture == PICTURE_FLOWER && v->pos.next != v->pos.chord && v->next_ms < STAGE_BUD_MS) {
            float u = (float)ease_in(1.0 - v->next_ms / STAGE_BUD_MS);
            x += (l.cx - bx) * u;
            y += (l.cy + flower_drop(look) * l.scale - by) * u;
            r += 14.0f * u;
        } else if (moving && since < T_S + T_M) {
            r *= (float)ease_out(motion_progress(since, T_S, T_M)); /* the one after it */
        }
        if (r >= 8.0f)
            stage_flower_bud(&p, look, &bud, x, y, r, turn);
    }

    if (place) {
        painter_ground(&p, place->ground(m->cur.hue));
        if (place->backing)
            p.backing = place->backing;
    }
    if (v->show & STAGE_SHOW_PLAYERS)
        draw_players(&p, m, &l, chairs);
    if (v->show & STAGE_SHOW_TEXT)
        draw_text(&p, &l);
    if (v->show & STAGE_SHOW_TEXT)
        draw_form(&p, &l);
}
