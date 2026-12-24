/* The picker over the Stage. See overlay.h. */
#include "overlay.h"
#include "keys.h"
#include "material.h"
#include "motion.h"
#include "stage.h"
#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_F 3.14159265f

#define OPEN_RISE   24.0
#define TAB_W       36     /* the arrow plates at both ends of the highlighted row */
#define PAD         14     /* from a tab to what is in the row */
#define LABEL_X     14     /* in a strip: name, picture, value */
#define ART_X       122
#define VALUE_X     160
#define NOTCH       40     /* the cut corner of the chip's label */
#define FLOWER_R    164.0f /* all of the flower at scale 1, swell and hits included */
#define CONTACTS_H  16

static const char *const density_name[3] = { "SPARSE", "GROOVE", "FULL" };
static const char *const row_name[ROW_COUNT] = { "CHIP", "STYLE", "BUSY", "PLAYERS" };

/* ---- Words ------------------------------------------------------------------------- */

/* Capitals in ASCII, up to the first slash: what fits on a label. */
static void label_text(const char *utf8, char *out, size_t cap)
{
    size_t n = 0;
    for (; utf8 && *utf8 && *utf8 != '/' && n + 1 < cap; ++utf8) {
        unsigned char c = (unsigned char)*utf8;
        if (c == 0xC3u && ((unsigned char)utf8[1] == 0xB1u || (unsigned char)utf8[1] == 0x91u)) {
            out[n++] = 'N';
            ++utf8;
        } else if (c < 0x80u) {
            out[n++] = c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : (char)c;
        }
    }
    while (n > 0 && out[n - 1] == ' ')
        --n;
    out[n] = '\0';
}

static void style_name(int style, char *out, size_t cap)
{
    if (style < 0)
        snprintf(out, cap, "NO STYLE");
    else
        label_text(sc_style_label(style), out, cap);
}

/* A name as large as fits in max_w: the largest face, or the next one, there in two lines
 * when it must be. */
static void big_name(gfx *g, int x, int y, int max_w, uint32_t c, const char *name)
{
    char a[32];
    const char *gap = strrchr(name, ' ');
    size_t n = gap ? (size_t)(gap - name) : 0;
    if (font_measure(FONT_XL, name) <= max_w) {
        gfx_text(g, FONT_XL, x, y, c, name);
    } else if (font_measure(FONT_UI_L, name) <= max_w || !gap || n >= sizeof a) {
        gfx_text(g, FONT_UI_L, x, y + 20, c, name);
    } else {
        memcpy(a, name, n);
        a[n] = '\0';
        gfx_text(g, FONT_UI_L, x, y + 2, c, a);
        gfx_text(g, FONT_UI_L, x, y + 37, c, gap + 1);
    }
}

/* A picked thing is dim until it is the thing you hear. */
static uint32_t landed(uint32_t c, int same, int playing)
{
    return same || !playing ? c : SC_ALPHA(c, 153);
}

static const char *role_name(int role)
{
    static const char *const name[SC_SEAT_ROLE_COUNT] = { "KEYS", "BASS", "ARP", "LEAD", "PAD",
                                                          "DRUMS" };
    return role >= 0 && role < SC_SEAT_ROLE_COUNT ? name[role] : "NOBODY";
}

static int sits(const sc_song *s, int seat)
{
    return s->seats[seat].enabled ? s->seats[seat].role : -1;
}

/* ---- Geometry ---------------------------------------------------------------------- */

static int still(const overlay_view *v) { return v->motion == MOTION_OFF; }

/* The rows where they are now. Returns 0 when there is nothing to draw. */
static int rows_now(const picker *p, const overlay_view *v, SDL_Rect r[ROW_COUNT])
{
    picker_box box[ROW_COUNT];
    double t = v->now - p->t_open;
    int dy = 0;
    if (!p->open) {
        if (still(v) || t >= T_S)
            return 0;
        dy = (int)((v->motion == MOTION_CALM ? OPEN_RISE : (double)v->h) * ease_in(t / T_S));
    } else if (!still(v)) {
        dy = (int)(OPEN_RISE * (1.0 - ease_out(motion_progress(t, 0.0, T_M))));
    }
    picker_layout(p, v->w, v->h, v->now, still(v), box);
    for (int i = 0; i < ROW_COUNT; ++i) {
        r[i].x = box[i].x;
        r[i].y = box[i].y + dy;
        r[i].w = box[i].w;
        r[i].h = box[i].h;
    }
    return 1;
}

int overlay_visible(const picker *p, const overlay_view *v)
{
    SDL_Rect r[ROW_COUNT];
    return rows_now(p, v, r);
}

/* The highlighted row's own area, between the arrows. */
static SDL_Rect inside(const SDL_Rect *r)
{
    SDL_Rect q = { r->x + TAB_W + PAD, r->y + 3, r->w - 2 * (TAB_W + PAD), r->h - 6 };
    return q;
}

/* The chip's window: square, to the left. */
static SDL_Rect chip_window(const SDL_Rect *in)
{
    SDL_Rect q = { in->x + 4, in->y + 13, in->h - 26 - CONTACTS_H, in->h - 26 - CONTACTS_H };
    if (q.w > in->w * 9 / 20)
        q.w = in->w * 9 / 20;
    return q;
}

/* The sleeve's record: radius of the longest spoke. */
static int disc_r(const SDL_Rect *in)
{
    int r = in->h / 2 - 8;
    return r > in->w * 9 / 40 ? in->w * 9 / 40 : r;
}

/* One of the three ways to be busy, and how large its flower is. */
static SDL_Rect busy_panel(const SDL_Rect *in, int d)
{
    const int gap = 12, w = (in->w - 2 * gap) / 3;
    SDL_Rect q = { in->x + d * (w + gap), in->y + 34, w, in->h - 34 - 8 };
    return q;
}

static float busy_scale(const SDL_Rect *q)
{
    int room = q->h - 70 - 26;
    return 0.46f * (float)(room < q->w - 8 ? room : q->w - 8) / FLOWER_R;
}

static int slide(const label_slide *s, const overlay_view *v, double span, int *old_dx, int *new_dx)
{
    double a = 0.0, b = 0.0;
    int moving = v->motion != MOTION_OFF && label_slide_at(s, v->now, span, &a, &b);
    *old_dx = (int)a;
    *new_dx = (int)b;
    return moving;
}

int overlay_flower(const picker *p, const overlay_view *v, overlay_window *out)
{
    SDL_Rect r[ROW_COUNT];
    int a, b;
    if (!p->open || p->row == ROW_PLAYERS || !rows_now(p, v, r))
        return 0;
    SDL_Rect in = inside(&r[p->row]);
    if (in.h < 60)
        return 0;
    if (p->row == ROW_CHIP) {
        SDL_Rect q = chip_window(&in);
        out->clipped = slide(&p->cart, v, in.w, &a, &b);
        out->cx = (float)(q.x + q.w / 2 + b);
        out->cy = (float)(q.y + q.h / 2);
        out->scale = 0.5f * (float)(q.h < q.w ? q.h : q.w) / FLOWER_R;
    } else if (p->row == ROW_BUSY) {
        SDL_Rect q = busy_panel(&in, v->density < 0 ? 0 : v->density > 2 ? 2 : v->density);
        out->clipped = 0;
        out->cx = (float)(q.x + q.w / 2);
        out->cy = (float)(q.y + 70 + (q.h - 96) / 2);
        out->scale = busy_scale(&q);
    } else {
        int R = disc_r(&in);
        out->clipped = slide(&p->crate, v, in.w, &a, &b);
        out->cx = (float)(in.x + 4 + R + b);
        out->cy = (float)(in.y + in.h / 2);
        out->scale = 0.50f * (float)R / FLOWER_R;
    }
    if (out->scale <= 0.0f) /* a row too short for its flower while it grows */
        return 0;
    if (r[p->row].h < 240) /* the row is still growing */
        out->clipped = 1;
    out->clip = in;
    return 1;
}

/* ---- Rhythm ------------------------------------------------------------------------- */

static void spoke(gfx *g, float cx, float cy, int step, float r0, float r1, uint32_t c)
{
    const float half = 0.155f; /* of the 0.39 a sixteenth takes */
    float a = 2.0f * PI_F * (float)step / 16.0f, pts[12];
    for (int k = 0; k < 3; ++k) {
        float b = a + half * (float)(k - 1), s = sinf(b), n = -cosf(b);
        pts[2 * k] = cx + s * r0;
        pts[2 * k + 1] = cy + n * r0;
        pts[2 * (5 - k)] = cx + s * r1;
        pts[2 * (5 - k) + 1] = cy + n * r1;
    }
    gfx_fan(g, cx + sinf(a) * 0.5f * (r0 + r1), cy - cosf(a) * 0.5f * (r0 + r1), pts, 6, c);
}

static const sleeve_colours *sleeve_of(int style)
{
    return &sleeve_colour[(style < 0 ? THEME_SLEEVES - 1 : style) % THEME_SLEEVES];
}

/* The record: dark, with the rhythm pressed into it and a hole in the middle. */
static void record(gfx *g, const overlay_view *v, int style, float cx, float cy, float R, int small)
{
    static const float row_r[SC_RHYTHM_ROWS] = { 0.60f, 0.735f, 0.87f };
    static const float reach[4] = { 0.02f, 0.05f, 0.09f, 0.125f };
    const sleeve_colours *pal = sleeve_of(style);
    const uint32_t row_c[SC_RHYTHM_ROWS] = { theme_dark.ink, pal->mid, pal->high };
    sc_rhythm beat;
    gfx_disc(g, cx, cy, R, small ? 24 : 64, material_mix(pal->card, SC_RGB(0x08090C), 0.62));
    if (small) { /* in a strip: the low row alone */
        if (sc_style_rhythm(style, v->density, &beat))
            for (int i = 0; i < SC_RHYTHM_STEPS; i += 2)
                if (beat.hit[SC_RHYTHM_LOW][i] || beat.hit[SC_RHYTHM_MID][i])
                    spoke(g, cx, cy, i, 0.45f * R, 0.9f * R,
                          beat.hit[SC_RHYTHM_MID][i] ? pal->mid : theme_dark.ink);
        gfx_disc(g, cx, cy, 0.25f * R, 12, pal->mid);
        return;
    }
    sc_style_rhythm(style, v->density, &beat);
    int now = style == v->style_heard && v->playing ? (int)v->step & 15 : -1;
    for (int row = 0; row < SC_RHYTHM_ROWS; ++row)
        for (int i = 0; i < SC_RHYTHM_STEPS; ++i) {
            int hit = beat.hit[row][i] & 3;
            uint32_t c = i == now ? theme_dark.flash : row_c[row];
            spoke(g, cx, cy, i, row_r[row] * R, (row_r[row] + reach[hit]) * R + (i == now ? 2.0f : 0.0f),
                  hit ? c : SC_ALPHA(c, i == now ? 200 : 60));
        }
    gfx_disc(g, cx, cy, 0.55f * R, 48, stage_ground[stage_band(stage_song_engine(v->heard))]);
}

static void pips(gfx *g, int x, int y, int size, int density, uint32_t on, uint32_t off)
{
    for (int i = 0; i < 3; ++i, x += size + size / 2) {
        if (i <= density)
            gfx_rect(g, x, y, size, size, on);
        else
            gfx_rect_outline(g, x, y, size, size, 2, off);
    }
}

/* ---- Row plates, arrows ------------------------------------------------------------- */

/* The highlighted row's arrows: plates with an arrow that leans outward on every beat and
 * jumps when it is used. */
static void arrows(gfx *g, const picker *p, const overlay_view *v, const SDL_Rect *r)
{
    const theme *th = &theme_dark;
    int th_h = r->h - 2 * NOTCH < 96 ? r->h - 2 * NOTCH : 96;
    if (th_h < 28) th_h = r->h < 28 ? r->h : 28;
    double beat = v->playing ? ease_decay(v->beat_ms * (0.25 * v->step - floor(0.25 * v->step)), v->beat_ms)
                             : 0.5 + 0.5 * sinf((float)(v->now - 1200.0 * floor(v->now / 1200.0)) * 2.0f * PI_F / 1200.0f);
    for (int k = 0; k < 2; ++k) {
        int dir = k ? 1 : -1, x = k ? r->x + r->w - TAB_W : r->x, y = r->y + (r->h - th_h) / 2;
        double push = v->motion == MOTION_OFF ? 0.0 : 3.0 * beat;
        int hot = p->nudge == dir && v->now - p->t_nudge < T_M;
        if (hot && v->motion != MOTION_OFF)
            push = 7.0 * (1.0 - motion_progress(v->now, p->t_nudge, T_M));
        gfx_rect(g, x, y, TAB_W, th_h, hot ? th->flash : th->focus);
        int cx = x + TAB_W / 2 + dir * (int)push, cy = y + th_h / 2;
        for (int i = 0; i < 6; ++i) /* a stepped arrow, 36 tall */
            gfx_rect(g, dir < 0 ? cx - 9 + 3 * i : cx + 6 - 3 * i, cy - 3 - 3 * i, 3, 6 + 6 * i, th->label_ink);
    }
    for (int k = 0; k < 2; ++k) /* and small ones to the rows above and below */
        for (int i = 0; i < 3; ++i) {
            int half = 14 - 4 * (2 - i), y = k ? r->y + r->h + 2 * (2 - i) : r->y - 2 - 2 * (2 - i);
            gfx_rect(g, r->x + r->w / 2 - half, y, 2 * half, 2, th->focus);
        }
}

static void frame_rect(gfx *g, const SDL_Rect *r, uint32_t c)
{
    gfx_rect_outline(g, r->x, r->y, r->w, r->h, 3, c);
}

/* The chip's plate: one corner cut off, in stairs or in one stroke, the frame along it. */
static void notched_plate(gfx *g, const SDL_Rect *r, int stairs, uint32_t veil, uint32_t line)
{
    int nx = r->x + r->w - NOTCH, right = r->x + r->w;
    gfx_rect(g, r->x, r->y, r->w - NOTCH, r->h, veil);
    gfx_rect(g, nx, r->y + NOTCH, NOTCH, r->h - NOTCH, veil);
    gfx_rect(g, r->x, r->y, r->w - NOTCH, 3, line);
    gfx_rect(g, r->x, r->y + r->h - 3, r->w, 3, line);
    gfx_rect(g, r->x, r->y + 3, 3, r->h - 6, line);
    gfx_rect(g, right - 3, r->y + NOTCH, 3, r->h - NOTCH - 3, line);
    if (stairs) {
        for (int i = 0; i < NOTCH / 8; ++i) {
            gfx_rect(g, nx, r->y + 8 * i + 8, 8 * i + 8, 8, veil);
            gfx_rect(g, nx + 8 * i - 3, r->y + 8 * i, 3, 11, line);
            gfx_rect(g, nx + 8 * i, r->y + 8 * i + 8, 8, 3, line);
        }
    } else {
        gfx_tri(g, (float)nx, (float)r->y, (float)right, (float)(r->y + NOTCH), (float)nx,
                (float)(r->y + NOTCH), veil);
        gfx_line(g, (float)nx - 1.0f, (float)r->y + 1.0f, (float)right - 1.0f,
                 (float)(r->y + NOTCH) + 1.0f, 3.5f, line);
    }
}

/* Row name and, to the right, which of how many. */
static void heading(gfx *g, int row, int x, int y, int right, const char *count)
{
    gfx_text(g, FONT_UI_M, x, y, theme_dark.focus, row_name[row]);
    gfx_text_right(g, FONT_UI_M, right, y, theme_dark.ink, count);
}

/* ---- The rows, tall ------------------------------------------------------------------ */

static void chip_label(gfx *g, const overlay_view *v, const SDL_Rect *in, int engine, int dx)
{
    const theme *th = &theme_dark;
    int stairs = stage_family(engine) == FAMILY_CHIP;
    int same = engine == stage_song_engine(v->heard);
    uint32_t shell = th->shell[stage_family(engine)];
    SDL_Rect q = chip_window(in);
    q.x += dx;
    /* the frame of the window, in the cartridge's own manner */
    if (stairs) {
        gfx_rect(g, q.x, q.y - 4, q.w, 4, shell);
        gfx_rect(g, q.x, q.y + q.h, q.w, 4, shell);
        gfx_rect(g, q.x - 4, q.y, 4, q.h, shell);
        gfx_rect(g, q.x + q.w, q.y, 4, q.h, shell);
        for (int k = 0; k < 4; ++k) /* corners set in by one step */
            gfx_rect(g, k & 1 ? q.x + q.w - 4 : q.x, k & 2 ? q.y + q.h - 4 : q.y, 4, 4, shell);
    } else {
        const uint32_t ramp[3] = { material_mix(shell, SC_RGB(0xFFFFFF), 0.45), shell,
                                   material_mix(shell, SC_RGB(0x120A30), 0.55) };
        for (int k = 0; k < 3; ++k) /* a bevel: light from the top left */
            for (int s = 0; s < 4; ++s) {
                int d = 2 * k + 2;
                uint32_t c = s < 2 ? ramp[k == 1 ? 0 : 1] : ramp[k == 1 ? 1 : 2];
                if (s == 0) gfx_rect(g, q.x - d, q.y - d, q.w + 2 * d, 2, c);
                if (s == 1) gfx_rect(g, q.x - d, q.y - d, 2, q.h + 2 * d, c);
                if (s == 2) gfx_rect(g, q.x - d, q.y + q.h + d - 2, q.w + 2 * d, 2, c);
                if (s == 3) gfx_rect(g, q.x + q.w + d - 2, q.y - d, 2, q.h + 2 * d, c);
            }
    }

    /* the era, in pixels as large as they fit, one word below the other */
    char era[32], *second;
    int x = q.x + q.w + 24, max_w = in->x + in->w + dx - x, y = q.y + q.h / 2 - 48;
    uint32_t ink = landed(th->ink, same, v->playing);
    snprintf(era, sizeof era, "%s", sc_engine_label((uint8_t)engine));
    second = strchr(era, ' ');
    if (second)
        *second++ = '\0';
    int s = 8;
    while (s > 2 && pix_measure(era, s) > max_w)
        --s;
    if (!second)
        y += 4 * s;
    gfx_pix(g, s, x, y, ink, era);
    if (second)
        gfx_pix(g, s, x, y + 9 * s, landed(material_mix(shell, SC_RGB(0xFFFFFF), 0.35), same, v->playing), second);
    if (!same && v->playing)
        gfx_text(g, FONT_UI_M, x, q.y + q.h - 14, th->focus, "FROM THE NEXT BAR");

    /* the contacts: sixteen to the bar, the current one lit */
    int now = v->playing && v->motion != MOTION_OFF && same ? (int)v->step & 15 : -1;
    int pitch = in->w / 16;
    for (int i = 0; i < 16; ++i)
        gfx_rect(g, in->x + dx + i * pitch + 4, in->y + in->h - CONTACTS_H + (i == now ? 0 : 5), pitch - 8,
                 i == now ? CONTACTS_H : CONTACTS_H - 5, i == now ? th->flash : SC_ALPHA(shell, i % 4 ? 130 : 220));
}

static void tall_chip(gfx *g, const picker *p, const overlay_view *v, const SDL_Rect *in, int front)
{
    int a, b, moving = slide(&p->cart, v, in->w, &a, &b);
    char buf[24];
    if (!front)
        return;
    if (moving)
        chip_label(g, v, in, p->cart.from, a);
    chip_label(g, v, in, p->cart.to, b);
    SDL_Rect q = chip_window(in);
    const int engines = SC_ENGINE_COUNT;
    snprintf(buf, sizeof buf, "%d OF %d", p->cart.to + 1, engines);
    heading(g, ROW_CHIP, q.x + q.w + 24, in->y + 9, in->x + in->w - 14, buf);
}

static void tall_style(gfx *g, const picker *p, const overlay_view *v, const SDL_Rect *in, int front)
{
    const theme *th = &theme_dark;
    int a, b, moving = slide(&p->crate, v, in->w, &a, &b), R = disc_r(in);
    int cy = in->y + in->h / 2, x = in->x + 2 * R + 28, right = in->x + in->w;
    char name[32], buf[24];
    if (!front) {
        for (int k = moving ? 0 : 1; k < 2; ++k)
            record(g, v, k ? p->crate.to : p->crate.from, (float)(in->x + 4 + R + (k ? b : a)),
                   (float)cy, (float)R, 0);
        return;
    }
    for (int k = moving ? 0 : 1; k < 2; ++k) {
        int style = k ? p->crate.to : p->crate.from;
        style_name(style, name, sizeof name);
        big_name(g, x + (k ? b : a), cy - 44, right - x, landed(th->ink, style == v->style_heard, v->playing), name);
    }
    if (p->crate.to >= 0)
        snprintf(buf, sizeof buf, "%d OF %d", p->crate.to + 1, sc_style_count());
    else
        snprintf(buf, sizeof buf, "OF %d", sc_style_count());
    heading(g, ROW_STYLE, x, in->y + 9, right, buf);
    if (v->playing && p->crate.to != v->style_heard) {
        gfx_text(g, FONT_UI_M, x, cy + 44, th->focus, "FROM THE NEXT BAR");
    } else { /* what the three rings are */
        const sleeve_colours *pal = sleeve_of(p->crate.to);
        static const char *const part[3] = { "kick", "snare", "hats" };
        const uint32_t c[3] = { th->ink, pal->mid, pal->high };
        for (int i = 0, pen = x; i < 3; ++i) {
            gfx_rect(g, pen, cy + 48, 8, 8, c[i]);
            pen += 13;
            pen += gfx_text(g, FONT_UI_M, pen, cy + 44, th->ink, part[i]) + 14;
        }
    }
}

static void tall_busy(gfx *g, const overlay_view *v, const SDL_Rect *in, int front)
{
    static const char *const say[3] = { "fewer notes", "the usual", "more notes" };
    const theme *th = &theme_dark;
    if (front)
        heading(g, ROW_BUSY, in->x, in->y + 9, in->x + in->w,
                v->playing && v->density != v->density_heard ? "FROM THE NEXT BAR" : "HOW MUCH THE BAND PLAYS");
    for (int d = 0; d < 3; ++d) {
        int sel = d == v->density;
        SDL_Rect q = busy_panel(in, d);
        int cx = q.x + q.w / 2;
        if (!front) {
            uint32_t c = th->shell[stage_family(stage_song_engine(v->want))];
            gfx_rect(g, q.x, q.y, q.w, q.h, sel ? material_mix(c, SC_RGB(0x08090C), 0.78) : SC_ALPHA(0x000000, 120));
            if (sel)
                gfx_rect_outline(g, q.x, q.y, q.w, q.h, 3, th->ink);
            else /* the chosen one's flower is the living one */
                stage_draw_density(g, stage_song_engine(v->want), (float)cx, (float)(q.y + 70 + (q.h - 96) / 2),
                                   0.9f * busy_scale(&q), d, v->model->cur.hue);
            continue;
        }
        if (!sel)
            gfx_rect(g, q.x, q.y, q.w, q.h, SC_ALPHA(0x08090C, 110));
        gfx_text_center(g, FONT_UI_L, cx, q.y + 5, sel ? th->ink : th->sec, density_name[d]);
        pips(g, cx - 28, q.y + 46, 14, d, sel ? th->focus : th->sec, th->sec);
        gfx_text_center(g, FONT_UI_M, cx, q.y + q.h - 25, sel ? th->ink : th->sec, say[d]);
    }
}

/* One of the eight, hopping on its own notes. */
static void chair(gfx *g, const overlay_view *v, int i, int cx, int feet, int size)
{
    int seat = stage_chair_seat(i), role = sits(v->want, seat);
    const sc_seat *s = &v->want->seats[seat];
    double hit = 0.0;
    if (role < 0) {
        int q = size > 32 ? 24 : 16;
        for (int k = 0; k < 4; ++k) /* the corners of an empty place */
            gfx_rect(g, k & 1 ? cx + q / 2 - 5 : cx - q / 2, k & 2 ? feet - 4 : feet - q, 5, 3, theme_dark.sec);
        return;
    }
    if (v->playing && !s->muted && v->heard->seats[seat].enabled && v->motion != MOTION_OFF)
        hit = stage_hit(v->now, v->model->t_seat[seat], v->beat_ms) * (v->motion == MOTION_CALM ? 0.5 : 1.0);
    stage_draw_figure(g, (int)stage_player_for_role((uint8_t)role), s->patch.engine, (float)cx,
                      (float)feet - (float)size * 0.12f * (float)hit, (float)size * (1.0f + 0.12f * (float)hit),
                      s->muted, hit);
}

static void tall_players(gfx *g, const picker *p, const overlay_view *v, const SDL_Rect *in)
{
    const theme *th = &theme_dark;
    const int pitch = in->w / SC_MAX_SEATS, x0 = in->x + pitch / 2, mid = in->y + in->h / 2 + 4;
    int seat = stage_chair_seat(p->chair), role = sits(v->want, seat), home = picker_home_role(seat);
    int engine = v->want->seats[seat].patch.engine, x = x0 + p->chair * pitch, old_dx, new_dx;
    int moving = slide(&p->who, v, 62.0, &old_dx, &new_dx), right = p->chair < SC_MAX_SEATS / 2;
    char buf[32];

    int waiting = v->playing && role != sits(v->heard, seat);
    snprintf(buf, sizeof buf, waiting ? "FROM THE NEXT BAR" : "CHAIR %d OF %d", p->chair + 1, SC_MAX_SEATS);
    heading(g, ROW_PLAYERS, in->x, in->y + 9, in->x + in->w, buf);
    int nx = in->x + font_measure(FONT_UI_M, row_name[ROW_PLAYERS]) + 16;
    gfx_text(g, FONT_UI_L, nx, in->y, landed(th->ink, !waiting, 1), role_name(role));

    /* the wheel: a lit column through the chosen chair, the next one below, the last above */
    gfx_rect(g, x - pitch / 2, mid - 84, pitch, 168, SC_ALPHA(th->focus, 40));
    gfx_rect_outline(g, x - pitch / 2, mid - 32, pitch, 64, 3, th->focus);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        char num[2] = { (char)('1' + i), '\0' };
        int cx = x0 + i * pitch;
        if (i != p->chair) {
            chair(g, v, i, cx, mid + 20, 40);
            gfx_text_center(g, FONT_UI_M, cx, mid + 28, th->sec, num);
        } else if (!moving) {
            chair(g, v, i, cx, mid + 22, 46);
        }
    }
    for (int k = moving ? -2 : -1; k <= (moving ? 2 : 1); ++k) {
        int r = role;
        if (!k && !moving)
            continue;
        for (int j = 0; j < (k < 0 ? -k : k); ++j)
            r = picker_next_role(r, home, k);
        int cy = mid + k * 62 + (moving ? new_dx : 0), size = k ? 32 : 46;
        if (cy < mid - 70 || cy > mid + 70)
            continue;
        stage_draw_figure(g, r < 0 ? -1 : (int)stage_player_for_role((uint8_t)r), engine, (float)x,
                          (float)(cy + size / 2), (float)size, 0, 0.0);
    }
    { /* in words, under it all */
        static const char text[] = "changes who sits in this chair";
        int w = KEYS_L + 8 + font_measure(FONT_UI_M, text), tx = in->x + (in->w - w) / 2, ty = in->y + in->h - 28;
        keys_draw(g, (1u << BTN_NORTH) | (1u << BTN_SOUTH), tx, ty, KEYS_L, th->focus, th->sec);
        gfx_text(g, FONT_UI_M, tx + KEYS_L + 8, ty + 3, th->ink, text);
    }
    for (int k = -1; k <= 1; k += 2) { /* which button brings whom */
        uint32_t button = 1u << (k < 0 ? BTN_NORTH : BTN_SOUTH);
        const char *who = role_name(picker_next_role(role, home, k));
        int cy = mid + k * 62, bx = right ? x + pitch / 2 + 8 : x - pitch / 2 - 8 - KEYS_L;
        gfx_rect(g, right ? bx - 4 : bx - 8 - font_measure(FONT_UI_M, who), cy - 14,
                 KEYS_L + font_measure(FONT_UI_M, who) + 14, 28, SC_ALPHA(0x08090C, 200));
        keys_draw(g, button, bx, cy - KEYS_L / 2, KEYS_L, th->focus, th->sec);
        if (right)
            gfx_text(g, FONT_UI_M, bx + KEYS_L + 6, cy - 9, th->ink, who);
        else
            gfx_text_right(g, FONT_UI_M, bx - 6, cy - 9, th->ink, who);
    }
}

/* ---- The rows, as strips -------------------------------------------------------------- */

static void strip(gfx *g, const picker *p, const overlay_view *v, int row, const SDL_Rect *r)
{
    const theme *th = &theme_dark;
    int cy = r->y + r->h / 2, right = r->x + r->w - LABEL_X, ax = r->x + ART_X, vx = r->x + VALUE_X;
    char buf[32];
    gfx_text(g, FONT_UI_M, r->x + LABEL_X, cy - 10, th->ink, row_name[row]);
    switch (row) {
    case ROW_CHIP: {
        const int engines = SC_ENGINE_COUNT;
        stage_draw_emblem(g, p->cart.to, (float)ax, (float)cy, 19.0f, 0.39f);
        gfx_pix(g, 4, vx, cy - 14, th->ink, sc_engine_label((uint8_t)p->cart.to));
        snprintf(buf, sizeof buf, "%d OF %d", p->cart.to + 1, engines);
        gfx_text_right(g, FONT_UI_M, right, cy - 10, th->ink, buf);
        break;
    }
    case ROW_STYLE:
        record(g, v, p->crate.to, (float)ax, (float)cy, 19.0f, 1);
        style_name(p->crate.to, buf, sizeof buf);
        gfx_text(g, FONT_UI_L, vx, cy - 19, th->ink, buf);
        snprintf(buf, sizeof buf, "%d OF %d", p->crate.to + 1, sc_style_count());
        if (p->crate.to >= 0)
            gfx_text_right(g, FONT_UI_M, right, cy - 10, th->ink, buf);
        break;
    case ROW_BUSY:
        pips(g, ax - 17, cy - 5, 10, v->density, th->ink, th->sec);
        gfx_text(g, FONT_UI_L, vx, cy - 19, th->ink, density_name[v->density < 0 ? 0 : v->density > 2 ? 2 : v->density]);
        break;
    default: {
        int pitch = (right - ax + 16) / SC_MAX_SEATS;
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            chair(g, v, i, ax + i * pitch, cy + 14, 28);
        break;
    }
    }
}

/* ---- The page ------------------------------------------------------------------------- */

static int is_tall(const SDL_Rect *r) { return r->h > 150; }

/* What the highlighted row holds, clipped while it grows, shrinks or slides. */
static void tall(gfx *g, const picker *p, const overlay_view *v, const SDL_Rect *r, int front)
{
    SDL_Rect in = inside(r);
    int a, b;
    int clip = r->h < 240 || (p->row == ROW_CHIP && slide(&p->cart, v, 1.0, &a, &b)) ||
               (p->row == ROW_STYLE && slide(&p->crate, v, 1.0, &a, &b));
    if (!is_tall(r))
        return;
    if (clip)
        gfx_clip(g, &in);
    if (p->row == ROW_CHIP)
        tall_chip(g, p, v, &in, front);
    else if (p->row == ROW_STYLE)
        tall_style(g, p, v, &in, front);
    else if (p->row == ROW_BUSY)
        tall_busy(g, v, &in, front);
    else if (front)
        tall_players(g, p, v, &in);
    if (clip)
        gfx_clip(g, NULL);
}

void overlay_draw_back(gfx *g, const picker *p, const overlay_view *v)
{
    const theme *th = &theme_dark;
    SDL_Rect r[ROW_COUNT];
    if (!rows_now(p, v, r))
        return;
    for (int i = 0; i < ROW_COUNT; ++i) {
        if (i != p->row) {
            gfx_rect(g, r[i].x, r[i].y, r[i].w, r[i].h, SC_ALPHA(0x08090C, 226));
        } else if (i == ROW_CHIP) {
            notched_plate(g, &r[i], stage_family(p->cart.to) == FAMILY_CHIP, th->veil, th->focus);
        } else if (i == ROW_STYLE) { /* the sleeve itself */
            const sleeve_colours *pal = sleeve_of(p->crate.to);
            gfx_rect(g, r[i].x, r[i].y, r[i].w, r[i].h, pal->card);
            frame_rect(g, &r[i], th->focus);
        } else {
            gfx_rect(g, r[i].x, r[i].y, r[i].w, r[i].h, SC_ALPHA(0x08090C, 236));
            frame_rect(g, &r[i], th->focus);
        }
    }
    tall(g, p, v, &r[p->row], 0);
}

void overlay_draw(gfx *g, const picker *p, const overlay_view *v)
{
    SDL_Rect r[ROW_COUNT];
    if (!rows_now(p, v, r))
        return;
    for (int i = 0; i < ROW_COUNT; ++i)
        if (i != p->row && r[i].h < 100)
            strip(g, p, v, i, &r[i]);
    tall(g, p, v, &r[p->row], 1);
    arrows(g, p, v, &r[p->row]);
}
