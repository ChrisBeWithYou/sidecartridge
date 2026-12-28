/* The picker over the Stage. See overlay.h. */
#include "overlay.h"
#include "chip_order.h"
#include "style_order.h"
#include "bindings.h"
#include "fx_art.h"
#include "chord_edit.h"
#include "keys.h"
#include "material.h"
#include "motion.h"
#include "song_view.h"
#include "stage.h"
#include "style_prog_notes.h"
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
static const char *const picture_name[PICTURES] = { "FLOWER", "GATE", "LEDGES" };
static const char *const row_name[ROW_COUNT] = { "SONG", "CHIP", "STYLE", "CHORDS", "PLAYERS", "EFFECTS" };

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

void style_name(int style, char *out, size_t cap)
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

/* The arp's chair has the second chords part of a style that brings one (sc_style_second_part). */
static const char *player_name(int role, bool second)
{
    return role == SC_SEAT_ARP && second ? "KEYS 2" : role_name(role);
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
    if (!p->open || p->row == ROW_SONG || p->row == ROW_CHORDS || p->row == ROW_PLAYERS || p->row == ROW_EFFECTS || !rows_now(p, v, r))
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

/* The feel of the style that is picked, for the row; nothing where the style has only one. */
static void feel_text(const overlay_view *v, char *out, size_t cap)
{
    const char *name = sc_style_feel_count(v->style) > 1 ? sc_style_feel_name(v->style, v->want->feel, v->want->drums_next != 0) : NULL;
    snprintf(out, cap, "%s", name ? name : "");
    text_caps(out);
}

/* The style is heard already, in another feel. */
static int feel_waits(const overlay_view *v)
{
    return v->style >= 0 && v->style == v->style_heard && v->want->feel != v->heard->feel;
}

/* The record: dark, with the rhythm pressed into it and a hole in the middle. */
static void record(gfx *g, const overlay_view *v, int style, float cx, float cy, float R, int small)
{
    static const float row_r[SC_RHYTHM_ROWS] = { 0.60f, 0.735f, 0.87f };
    static const float reach[4] = { 0.02f, 0.05f, 0.09f, 0.125f };
    const sleeve_colours *pal = sleeve_of(style);
    const uint32_t row_c[SC_RHYTHM_ROWS] = { theme_dark.ink, pal->mid, pal->high };
    const int feel = style == v->style ? v->want->feel : 0;
    const bool next = style == v->style && v->want->drums_next;
    sc_rhythm beat;
    gfx_disc(g, cx, cy, R, small ? 24 : 64, material_mix(pal->card, SC_RGB(0x08090C), 0.62));
    if (small) { /* in a strip: the low row alone */
        if (sc_style_feel_rhythm(style, feel, next, v->density, &beat))
            for (int i = 0; i < SC_RHYTHM_STEPS; i += 2)
                if (beat.hit[SC_RHYTHM_LOW][i] || beat.hit[SC_RHYTHM_MID][i])
                    spoke(g, cx, cy, i, 0.45f * R, 0.9f * R,
                          beat.hit[SC_RHYTHM_MID][i] ? pal->mid : theme_dark.ink);
        gfx_disc(g, cx, cy, 0.25f * R, 12, pal->mid);
        return;
    }
    sc_style_feel_rhythm(style, feel, next, v->density, &beat);
    int now = style == v->style_heard && !feel_waits(v) && v->playing ? (int)v->step & 15 : -1;
    for (int row = 0; row < SC_RHYTHM_ROWS; ++row)
        for (int i = 0; i < SC_RHYTHM_STEPS; ++i) {
            int hit = beat.hit[row][i] & 3;
            uint32_t c = i == now ? theme_dark.flash : row_c[row];
            spoke(g, cx, cy, i, row_r[row] * R, (row_r[row] + reach[hit]) * R + (i == now ? 2.0f : 0.0f),
                  hit ? c : SC_ALPHA(c, i == now ? 200 : 60));
        }
    gfx_disc(g, cx, cy, 0.55f * R, 48, material_of(v->engine_heard)->ground);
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
            if (stairs == 1 || 8 * i + 8 < NOTCH)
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

/* A rectangle `out` pixels around r, as an outline for gfx_shade. */
static void around(const SDL_Rect *r, float out, float pts[8])
{
    const float x0 = (float)r->x - out, y0 = (float)r->y - out;
    const float x1 = (float)(r->x + r->w) + out, y1 = (float)(r->y + r->h) + out;
    const float p[8] = { x0, y0, x1, y0, x1, y1, x0, y1 };
    memcpy(pts, p, sizeof p);
}

/* The window of a modern cartridge: a tube of light around it. */
static void lit_frame(gfx *g, const SDL_Rect *r, uint32_t c)
{
    static const struct { float in, out; uint8_t a, b; } part[4] = {
        { -14.0f, 1.0f, 0, 90 }, { 4.0f, 14.0f, 120, 0 }, { 0.0f, 1.0f, 0, 255 }, { 4.0f, 5.0f, 255, 0 }
    };
    const uint32_t line = material_mix(c, SC_RGB(0xFFFFFF), 0.45);
    float a[8], b[8];
    for (int i = 0; i < 4; ++i) {
        const uint32_t tone = i < 2 ? c : line;
        around(r, part[i].in, a);
        around(r, part[i].out, b);
        gfx_shade(g, a, b, 4, 1, SC_ALPHA(tone, part[i].a), SC_ALPHA(tone, part[i].b));
    }
    around(r, 1.0f, a);
    around(r, 4.0f, b);
    gfx_shade(g, a, b, 4, 1, line, line);
}

static int is_smooth(int engine)
{
    return material_of(engine)->letters == LETTERS_SMOOTH;
}

/* Cut in stairs: the looks that stay on a coarse grid. 2: without the lowest tread's second
 * veil, which shows on a ground that is not black. */
static int has_stairs(int engine)
{
    const int plate = material_of(engine)->plate;
    return plate == PLATE_STAIRS ? 1 : plate == PLATE_CELLS ? 2 : 0;
}

/* The era of a modern cartridge in smooth letters, a long word in two lines. */
static void smooth_era(gfx *g, int x, int cy, int max_w, uint32_t ink, uint32_t tint, const char *era)
{
    char a[32];
    const char *cut = strchr(era, ' ');
    if (!cut)
        cut = strstr(era, "TABLE");
    size_t n = cut ? (size_t)(cut - era) : 0;
    if (font_measure(FONT_XL, era) <= max_w || !n || n >= sizeof a) {
        big_name(g, x, cy - 40, max_w, ink, era);
        return;
    }
    memcpy(a, era, n);
    a[n] = '\0';
    big_name(g, x, cy - 72, max_w, ink, a);
    big_name(g, x, cy - 8, max_w, tint, *cut == ' ' ? cut + 1 : cut);
}

/* What the arrows point at stands on the line about it: a tab w wide around cx from `top` down to
 * the line, which runs along the row. */
static void tab_on_line(gfx *g, const SDL_Rect *in, int cx, int w, int top, int line)
{
    const uint32_t c = theme_dark.focus;
    gfx_rect(g, cx - w / 2, top, w, line - top, SC_ALPHA(c, 26));
    gfx_rect(g, cx - w / 2, top, w, 3, c);
    gfx_rect(g, cx - w / 2, top, 3, line - top, c);
    gfx_rect(g, cx + w / 2 - 3, top, 3, line - top, c);
    gfx_rect(g, in->x, line - 3, cx - w / 2 + 3 - in->x, 3, c);
    gfx_rect(g, cx + w / 2 - 3, line - 3, in->x + in->w - cx - w / 2 + 3, 3, c);
}

/* ---- The song -------------------------------------------------------------------------- */

static const char *song_name(const overlay_view *v)
{
    return v->songs->name[0] ? v->songs->name : v->songs->on && v->songs->loose ? "not saved" : "new song";
}

/* Name, what is in it, and what can be done with it: the chosen thing stands on the line that
 * explains it. */
static void tall_song(gfx *g, const picker *p, const overlay_view *v, const SDL_Rect *in)
{
    const theme *th = &theme_dark;
    const file_state state = session_state(v->songs);
    const sc_song *s = v->want;
    char key[SC_SYMBOL_MAX], style[32], line[96], bars[32];
    heading(g, ROW_SONG, in->x, in->y + 9, in->x + in->w, session_word(state));

    const int air = in->h > 260 ? (in->h - 236) / 3 : 0, y = in->y + 34 + air;
    text_cut(g, FONT_UI_L, in->x, y, in->w, th->ink, song_name(v));
    chord_key_name((chord_key){ s->key_root, s->key_mode }, key);
    style_name(v->style, style, sizeof style);
    snprintf(line, sizeof line, "%s %s   %d BPM   %s", key, chord_mode_name(s->key_mode), (int)(s->tempo_bpm + 0.5f), style);
    gfx_text(g, FONT_UI_M, in->x, y + 40, th->ink, line);
    bars_text(chord_loop_16ths(s->chords, s->chord_count), bars, sizeof bars);
    snprintf(line, sizeof line, "%d %s in %s", s->chord_count, s->chord_count == 1 ? "chord" : "chords", bars);
    gfx_text(g, FONT_UI_M, in->x, y + 60, th->sec, s->chord_count ? line : "no chords yet");

    const int top = y + 92 + air, foot = top + 40;
    int x, wide;
    for (int i = 0; i < SONG_ACTS; ++i) {
        song_act_place(i, in->w, &x, &wide);
        gfx_text_center(g, FONT_UI_M, in->x + x + wide / 2, top + 12, i == p->act ? th->ink : th->sec, song_act_name(i));
    }
    song_act_place(p->act, in->w, &x, &wide);
    tab_on_line(g, in, in->x + x + wide / 2, wide, top, foot);
    gfx_rect(g, in->x, foot, in->w, 52, SC_ALPHA(th->focus, 26));
    keys_draw(g, 1u << BTN_SOUTH, in->x + 12, foot + 12, 28, th->focus, th->sec);
    gfx_text(g, FONT_UI_M, in->x + 54, foot + 17, th->ink, song_act_about(p->act));
}

static void chip_label(gfx *g, const overlay_view *v, const SDL_Rect *in, int engine, int dx)
{
    const theme *th = &theme_dark;
    const material *mat = material_of(engine);
    int same = engine == v->engine_heard;
    uint32_t shell = mat->accent;
    SDL_Rect q = chip_window(in);
    q.x += dx;
    /* the frame of the window, in the cartridge's own manner */
    if (mat->plate == PLATE_LIT) {
        lit_frame(g, &q, shell);
    } else if (mat->plate == PLATE_CELLS) {
        gfx_rect_outline(g, q.x - 8, q.y - 8, q.w + 16, q.h + 16, 8, shell);
    } else if (mat->plate == PLATE_STAIRS) {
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
    uint32_t tint = landed(material_mix(shell, SC_RGB(0xFFFFFF), 0.35), same, v->playing);
    snprintf(era, sizeof era, "%s", sc_engine_label((uint8_t)engine));
    if (is_smooth(engine)) {
        smooth_era(g, x, q.y + q.h / 2, max_w, ink, tint, era);
    } else {
        second = strchr(era, ' ');
        if (second)
            *second++ = '\0';
        int s = 8;
        while (s > 2 && (material_name_width(mat, s, era) > max_w ||
                         (second && material_name_width(mat, s, second) > max_w)))
            --s;
        if (!second)
            y += 4 * s;
        material_name(g, mat, s, x, y, ink, era);
        if (second)
            material_name(g, mat, s, x, y + 9 * s, tint, second);
    }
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
    if (!front) {
        const double beats = v->motion == MOTION_OFF ? 0.0 : (double)v->model->beats + 0.25 * v->step - floor(0.25 * v->step);
        for (int k = moving ? 0 : 1; k < 2; ++k) {
            const material *mat = material_of(k ? p->cart.to : p->cart.from);
            SDL_Rect q = chip_window(in);
            q.x += k ? b : a;
            if (mat->window)
                mat->window(g, &q, beats);
        }
        return;
    }
    if (moving)
        chip_label(g, v, in, p->cart.from, a);
    chip_label(g, v, in, p->cart.to, b);
    SDL_Rect q = chip_window(in);
    const int engines = SC_ENGINE_COUNT;
    snprintf(buf, sizeof buf, "%d OF %d", chip_place(p->cart.to) + 1, engines);
    heading(g, ROW_CHIP, q.x + q.w + 24, in->y + 9, in->x + in->w - 14, buf);
    /* how the Stage shows the chord, and the button that changes it */
    int x = q.x + q.w + 24;
    const int y = in->y + in->h - CONTACTS_H - 30;
    x += keys_draw(g, 1u << BTN_SOUTH, x, y, KEYS_S, theme_dark.focus, theme_dark.sec) + 8;
    for (int i = 0; i < PICTURES; ++i)
        x += gfx_text(g, FONT_UI_M, x, y, i == v->picture ? theme_dark.ink : SC_RGB(0x6E6A64), picture_name[i]) + 14;
}

/* What slides on a line is cut at the ends of its room (picker.h), x0 being where the line begins. While it
 * stands still there is nothing to cut. */
typedef struct slide_cut { SDL_Rect was; int on, was_on; } slide_cut;
static slide_cut cut_begin(gfx *g, int dx, slide_room room, int x0, int y, int h)
{
    slide_cut c = { g->clip, dx != 0, g->clip_on };
    SDL_Rect r = { x0 + room.from, y, room.to - room.from, h };
    if (c.on) {
        if (c.was_on && !SDL_IntersectRect(&c.was, &r, &r))
            r.w = r.h = 0;
        gfx_clip(g, &r);
    }
    return c;
}

static void cut_end(gfx *g, const slide_cut *c)
{
    if (c->on)
        gfx_clip(g, c->was_on ? &c->was : NULL);
}

/* A button and what it does, on a card. Returns the width. */
static int card_key(gfx *g, int button, const char *word, int x, int y, int lit)
{
    const theme *th = &theme_dark;
    const int k = keys_draw(g, 1u << button, x, y, KEYS_S, lit ? th->focus : th->sec, th->sec) + 5;
    return k + gfx_text(g, FONT_UI_M, x + k, y, lit ? th->ink : th->sec, word);
}

#define FEEL_LINE 24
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
        const int up = sc_style_feel_count(style) > 1 ? FEEL_LINE : 0; /* room for the feel below it */
        big_name(g, x + (k ? b : a), cy - 44 - up, right - x, landed(th->ink, style == v->style_heard, v->playing), name);
    }
    style_family_text(p->crate.to, buf, sizeof buf);
    heading(g, ROW_STYLE, x, in->y + 9, right, buf);
    feel_text(v, name, sizeof name);
    if (name[0] && p->crate.to == v->style) { /* its button, its name, which of how many */
        const int feels = sc_style_feel_count(v->style), y = cy + 14;
        int pen = x + b;
        pen += keys_draw(g, 1u << BTN_WEST, pen, y, KEYS_S, th->focus, th->sec) + 5;
        pen += gfx_text(g, FONT_UI_M, pen, y, landed(th->ink, v->style == v->style_heard && !feel_waits(v), v->playing), name) + 14;
        place_text(v->want->feel, feels, buf, sizeof buf);
        gfx_text(g, FONT_UI_M, pen, y, SC_ALPHA(th->ink, 180), buf);
    }
    if (v->playing && (p->crate.to != v->style_heard || feel_waits(v))) {
        gfx_text(g, FONT_UI_M, x, cy + 44, th->focus, "FROM THE NEXT BAR");
    } else if (p->crate.to < 0) { /* nothing is pressed into the record */
        snprintf(buf, sizeof buf, "%d styles to pick from", sc_style_count());
        gfx_text(g, FONT_UI_M, x, cy + 44, th->ink, buf);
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
    /* how much it plays */
    const int d = v->density < 0 ? 0 : v->density > 2 ? 2 : v->density;
    pips(g, x, cy + 73, 10, d, landed(th->ink, d == v->density_heard, v->playing), th->sec);
    gfx_text(g, FONT_UI_M, x + 54, cy + 68, landed(th->ink, d == v->density_heard, v->playing), density_name[d]);
    a = x + card_key(g, BTN_NORTH, "calmer", x, cy + 91, d > 0) + 14;
    card_key(g, BTN_SOUTH, "busier", a, cy + 91, d < 2);
}

/* The chords by name, the one that sounds lit; what they are called; which style's they are and why. */
static void tall_chords(gfx *g, const picker *p, const overlay_view *v, const SDL_Rect *in)
{
    const theme *th = &theme_dark;
    const flip_words *f = v->words;
    const int right = in->x + in->w, foot = in->y + in->h - FLIP_FOOT, wait = v->chords_wait;
    const char *note = style_prog_note(f->source), *rest = note;
    char bars[32] = "", from[40], style[32], part[200];
    sc_style_prog own;
    flip_spots s;
    int a, b, notes = 0;
    heading(g, ROW_CHORDS, in->x, in->y + 9, right, f->count);
    (void)slide(&p->chords, v, SLIDE_SPAN, &a, &b);

    if (v->chords->now.count) {
        form_text(v->chords->now.chord, v->chords->now.count, 0, bars, sizeof bars);
        gfx_text_right(g, FONT_UI_M, right, in->y + FLIP_NAME_Y, wait ? th->focus : th->ink, wait ? "FROM THE NEXT BAR" : bars);
    }
    const int right_w = wait || bars[0] ? font_measure(FONT_UI_M, wait ? "FROM THE NEXT BAR" : bars) : 0;
    slide_cut cut = cut_begin(g, b, flip_name_room(in->w, right_w), in->x, in->y + FLIP_NAME_Y - 4, 26);
    const int name_w = text_cut(g, FONT_UI_M, in->x + b, in->y + FLIP_NAME_Y,
                                in->w - font_measure(FONT_UI_M, "FROM THE NEXT BAR") - 14, th->ink, f->name);
    if (sc_style_prog_info(f->source, &own) && own.style != v->style) {
        style_name(own.style, style, sizeof style);
        snprintf(from, sizeof from, "from %s", style);
        const int room = flip_from_room(in->w, name_w, right_w);
        if (room)
            text_cut(g, FONT_UI_M, in->x + b + name_w + FLIP_FROM_GAP, in->y + FLIP_NAME_Y, room, th->sec, from);
    }
    cut_end(g, &cut);

    for (; rest && *rest && notes < FLIP_NOTE_LINES; ++notes)
        for (rest += font_line(FONT_UI_M, rest, in->w); *rest == ' '; ++rest) {}
    flip_spots_make(&s, v->chords, in->w, flip_chords_h(in->h, notes));
    cut = cut_begin(g, b, (slide_room){ 0, in->w }, in->x, in->y, in->h);
    for (int i = 0; i < s.count; ++i) {
        const int cx = in->x + b + s.x[i], cy = in->y + FLIP_CHORDS_Y + s.y[i], on = i == v->sounding && !wait;
        if (s.x[i] < 0)
            break;
        if (on)
            gfx_rect(g, cx - 5, cy, font_measure(s.face, s.name[i]) + 10, s.line_h - 2, th->focus);
        gfx_text(g, s.face, cx, cy + (s.face == FONT_UI_L ? -2 : 1), on ? th->label_ink : landed(th->ink, !wait, v->playing), s.name[i]);
    }
    cut_end(g, &cut);

    int y = foot - 4 - notes * FLIP_NOTE_LINE;
    for (int i = 0; i < notes; ++i, y += FLIP_NOTE_LINE) {
        note = font_line_take(FONT_UI_M, note, in->w, part, sizeof part);
        gfx_text(g, FONT_UI_M, in->x, y, th->sec, part);
    }
    gfx_text(g, FONT_UI_M, in->x, foot, v->following ? th->sec : th->focus,
             !v->chords->now.count ? "write some, or flip to the style's" : v->following ? "go along with the style" : "stay with any style");
    if (chord_flipped(v->chords)) {
        const char *word = "as before";
        card_key(g, BTN_WEST, word, right - KEYS_S - 5 - font_measure(FONT_UI_M, word), foot, 1);
    }
}

/* One of the eight, hopping on its own notes. */
static void chair(gfx *g, const overlay_view *v, int i, int cx, int feet, int size)
{
    int seat = stage_chair_seat(i), role = sits(v->want, seat);
    const sc_seat *s = &v->want->seats[seat];
    const int muted = s->muted || ((v->muted >> seat) & 1u);
    double hit = 0.0;
    if (role < 0) {
        int q = size > 32 ? 24 : 16;
        for (int k = 0; k < 4; ++k) /* the corners of an empty place */
            gfx_rect(g, k & 1 ? cx + q / 2 - 5 : cx - q / 2, k & 2 ? feet - 4 : feet - q, 5, 3, theme_dark.sec);
        return;
    }
    if (v->playing && !muted && v->heard->seats[seat].enabled && v->motion != MOTION_OFF)
        hit = stage_hit(v->now, v->model->t_seat[seat], v->beat_ms) * (v->motion == MOTION_CALM ? 0.5 : 1.0);
    stage_draw_figure(g, (int)stage_player_for_role((uint8_t)role), s->patch.engine, (float)cx,
                      (float)feet - (float)size * 0.12f * (float)hit, (float)size * (1.0f + 0.12f * (float)hit),
                      muted, hit);
}

/* One of the two lines about the chosen chair: its name, its button, and a value that slides
 * sideways in its room when it is changed. */
#define LINE_H   58
#define VALUE_AT PLAYER_VALUE_X
static void player_line(gfx *g, const overlay_view *v, const SDL_Rect *r, const char *name, uint32_t buttons,
                        const label_slide *s, slide_room room, const char *value, int dy, uint32_t ink)
{
    const theme *th = &theme_dark;
    int a, b;
    (void)slide(s, v, SLIDE_SPAN, &a, &b);
    gfx_rect(g, r->x, r->y, r->w, r->h, SC_ALPHA(th->focus, 26));
    gfx_text(g, FONT_UI_M, r->x + 10, r->y + r->h / 2 - 9, th->focus, name);
    keys_draw(g, buttons, r->x + PLAYER_KEYS_X, r->y + r->h / 2 - 14, 28, th->focus, th->sec);
    const slide_cut cut = cut_begin(g, b, room, r->x, r->y, r->h);
    gfx_text(g, FONT_UI_L, r->x + VALUE_AT + b, r->y + dy, ink, value);
    cut_end(g, &cut);
}

/* The sound: its name and the family as dots, the style's own with a frame; below, which family
 * this is with the buttons for the one before and the next, and how to get back to the style's sound. A player on
 * another chip than the band has the chip's name before the family. */
static void player_sound(gfx *g, const picker *p, const overlay_view *v, const SDL_Rect *r,
                         const sc_seat *s, int waiting)
{
    const theme *th = &theme_dark;
    const int voice = sc_seat_voice(s), right = r->x + r->w - 10, high = r->y + 13, low = r->y + 37;
    const char *name = sc_voice_name(s->patch.engine, (uint8_t)voice);
    char buf[32];
    shelf sh;
    shelf_make(&sh, s->patch.engine, s->role, v->style, v->want->feel);
    const int at = shelf_find(&sh, voice), f = shelf_family(&sh, at);
    const int from = sh.start[f], n = sh.start[f + 1] - from;
    player_line(g, v, r, "SOUND", 1u << BTN_WEST, &p->sound, player_sound_room(r->w, n), name ? name : "", 3,
                landed(th->ink, !waiting, v->playing));

    int x = r->x + VALUE_AT;
    const int stray = s->patch.engine != v->engine;
    if (sh.families > 1 && !stray) /* beside a chip's name there is no room: the hint bar has them */
        x += keys_draw(g, (1u << BTN_L2) | (1u << BTN_R2), x, low, KEYS_S, th->focus, th->sec) + 5;
    if (stray) { /* the dots alone say which one it is: there is no room for both */
        x += gfx_text(g, FONT_UI_M, x, low, th->focus, sc_engine_label(s->patch.engine)) + 5;
        snprintf(buf, sizeof buf, "%s", shelf_family_name(sh.family[f]));
    } else {
        snprintf(buf, sizeof buf, "%s %d/%d", shelf_family_name(sh.family[f]), at - from + 1, n);
    }
    x += gfx_text(g, FONT_UI_M, x, low, th->ink, buf) + (stray ? 8 : 14);
    if (at == 0 && !stray) {
        x += gfx_text(g, FONT_UI_M, x, low, th->sec, v->style < 0 ? "the usual" : "the style's");
        /* the way to another chip, out of the way at the far end, where there is room */
        const ui_binding *chip = binding_find(CTX_PLAYERS, KEY_LONG | BTN_L2, -1);
        if (chip) {
            const int wide = font_measure(FONT_UI_M, "hold") + 5 + keys_measure(chip->show, KEYS_S) + 5 +
                             font_measure(FONT_UI_M, chip->label);
            if (x + 6 + wide <= right) {
                x = right - wide;
                x += gfx_text(g, FONT_UI_M, x, low, th->sec, "hold") + 5;
                x += keys_draw(g, chip->show, x, low, KEYS_S, th->sec, th->sec) + 5;
                gfx_text(g, FONT_UI_M, x, low, th->sec, chip->label);
            }
        }
    } else {
        const ui_binding *back = binding_find(CTX_PLAYERS, BTN_WEST, BTN_SELECT);
        if (back) {
            x += keys_draw(g, 1u << back->hold, x, low, KEYS_S, th->focus, th->sec) + 3;
            x += keys_draw(g, back->show, x, low, KEYS_S, th->focus, th->sec) + 5;
            gfx_text(g, FONT_UI_M, x, low, th->focus, back->label);
        }
    }
    int dx = right - n * 8;
    for (int i = from; i < from + n; ++i, dx += 8) {
        if (i == at)
            gfx_rect(g, dx, high, 6, 16, th->focus);
        else if (i == 0)
            gfx_rect_outline(g, dx, high + 4, 6, 9, 1, th->focus);
        else
            gfx_rect(g, dx, high + 4, 5, 9, SC_ALPHA(th->ink, 110));
    }
}

static void tall_players(gfx *g, const picker *p, const overlay_view *v, const SDL_Rect *in)
{
    const theme *th = &theme_dark;
    const int pitch = in->w / SC_MAX_SEATS, x0 = in->x + pitch / 2;
    const int seat = stage_chair_seat(p->chair), role = sits(v->want, seat);
    const int home = picker_home_role(seat), x = x0 + p->chair * pitch;
    const sc_seat *s = &v->want->seats[seat], *h = &v->heard->seats[seat];
    /* on a tall screen the two lines and the chairs stand apart */
    const int spare = in->h - 30 - 84 - 2 * LINE_H - 16, air = spare > 0 ? spare / 3 : 0;
    const int feet = in->y + 30 + air + 58;
    char buf[32];

    const int waiting = v->playing && (role != sits(v->heard, seat) ||
                                       (role >= 0 && (s->patch.engine != h->patch.engine ||
                                                      sc_seat_voice(s) != sc_seat_voice(h))));
    const int nx = in->x + gfx_text(g, FONT_UI_M, in->x, in->y + 6, th->focus, row_name[ROW_PLAYERS]) + 20;
    keys_draw(g, (1u << BTN_LEFT) | (1u << BTN_RIGHT), nx, in->y + 3, KEYS_L, th->focus, th->sec);
    snprintf(buf, sizeof buf, "CHAIR %d OF %d", p->chair + 1, SC_MAX_SEATS);
    gfx_text(g, FONT_UI_M, nx + KEYS_L + 8, in->y + 6, th->ink, buf);
    if (waiting)
        gfx_text_right(g, FONT_UI_M, in->x + in->w, in->y + 6, th->focus, "FROM THE NEXT BAR");

    /* the chairs, the chosen one standing on the two lines about it */
    SDL_Rect who = { in->x, feet + 24 + air, in->w, LINE_H };
    SDL_Rect snd = { in->x, who.y + LINE_H + 4, in->w, in->y + in->h - who.y - LINE_H - 8 };
    if (snd.h > LINE_H + 10)
        snd.h = LINE_H + 10;
    tab_on_line(g, in, x, pitch, feet - 56, who.y);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        char num[2] = { (char)('1' + i), '\0' };
        int cx = x0 + i * pitch;
        chair(g, v, i, cx, feet, i == p->chair ? 46 : 38);
        gfx_text_center(g, FONT_UI_M, cx, feet + 4, i == p->chair ? th->ink : th->sec, num);
    }

    /* who: the one before and the one after beside it, with the button that brings them */
    player_line(g, v, &who, "WHO", (1u << BTN_NORTH) | (1u << BTN_SOUTH), &p->who, player_who_room(who.w),
                player_name(role, s->feel.pattern > 0), 10, landed(th->ink, role == sits(v->heard, seat), v->playing));
    for (int k = -1; k <= 1; k += 2) {
        const char *name = player_name(picker_next_role(role, home, k),
                                       sc_style_second_part(v->style, v->want->feel, SC_TIER_GROOVE) > 0);
        int cx = who.x + who.w - (k < 0 ? PLAYER_NEXT_W : 100), cy = who.y + 21;
        keys_draw(g, 1u << (k < 0 ? BTN_NORTH : BTN_SOUTH), cx, cy - 1, KEYS_S, th->focus, th->sec);
        gfx_text(g, FONT_UI_M, cx + KEYS_S + 5, cy - 1, th->sec, name);
    }

    if (role < 0) {
        gfx_text(g, FONT_UI_M, snd.x + 10, snd.y + LINE_H / 2 - 9, th->sec, "SOUND");
        gfx_text(g, FONT_UI_M, snd.x + VALUE_AT, snd.y + LINE_H / 2 - 9, th->sec, "nobody sits here");
        return;
    }
    player_sound(g, p, v, &snd, s, waiting);
}

/* ---- Effects -------------------------------------------------------------------------- */

/* The style's mark: what it asks for stands above it. */
static void fx_caret(gfx *g, int cx, int y, int rows, uint32_t c)
{
    for (int i = 0; i < rows; ++i)
        gfx_rect(g, cx - 1 - 2 * i, y + 2 * i, 2 + 4 * i, 2, c);
}

/* The switch: a frame with a knob at one end or the other, w x h. on -1: nobody has a use for it. */
static void fx_switch(gfx *g, int x, int y, int w, int h, int on, uint32_t c)
{
    gfx_rect_outline(g, x, y, w, h, 2, on > 0 ? c : theme_dark.sec);
    if (on >= 0)
        gfx_rect(g, on ? x + w / 2 : x + 4, y + 4, w / 2 - 4, h - 8, on ? c : theme_dark.sec);
}

static void strip_effects(gfx *g, const overlay_view *v, const SDL_Rect *r, int cy)
{
    const theme *th = &theme_dark;
    for (int e = 0; e < FX_COUNT; ++e) {
        const int x = r->x + fx_strip_x(v->w, e), n = fx_heard(v->want, v->melody, e) ? fx_step_of(fx_now(v->want, e)) : 0;
        const int home = fx_step_of(fx_home(v->want, e));
        fx_art_small(g, v->engine, e, n > 0, x, cy - 14);
        gfx_rect(g, x + 34, cy, 4, 2, n ? th->sec : th->ink);
        for (int i = 0; i < FX_STEPS; ++i)
            if (i < n)
                gfx_rect(g, x + 41 + 11 * i, cy - 5, 8, 8, th->ink);
            else
                gfx_rect_outline(g, x + 41 + 11 * i, cy - 5, 8, 8, 2, th->sec);
        if (fx_heard(v->want, v->melody, e))
            fx_caret(g, home ? x + 45 + 11 * (home - 1) : x + 36, cy + 6, 2, th->focus);
    }
    const int x = r->x + fx_strip_x(v->w, FX_HARD), can = fx_heard(v->want, v->melody, FX_HARD), on = can && v->want->hardware;
    fx_art_small(g, v->engine, FX_HARD, on, x, cy - 14);
    fx_switch(g, x + 41, cy - 8, 36, 16, can ? on : -1, th->ink);
}

/* One effect: picture, name, amount and the style's mark. */
static void fx_panel(gfx *g, const picker *p, const overlay_view *v, const SDL_Rect *in,
                     const fx_places *at, int e)
{
    const theme *th = &theme_dark;
    const int sel = e == p->fx, x = in->x + at->panel_x[e], y = in->y;
    const int knob = e == FX_HARD, can = fx_heard(v->want, v->melody, e); /* what cannot be heard waits, dim */
    const int n = knob ? can && v->want->hardware : fx_step_of(fx_now(v->want, e));
    const int heard = knob ? n : fx_step_of(fx_now(v->heard, e));
    const int wait = v->playing && fx_waits(v->want, v->melody, v->heard, v->melody_heard, e), side = FX_UNITS * at->unit;
    const int fresh = sel && v->now - p->t_amount < T_S, stop = sel && v->now - p->t_end < T_S;
    fx_pose pose;
    fx_pose_rest(&pose);
    if (sel && v->playing && v->motion != MOTION_OFF && !v->degrade) {
        const int chords = sc_song_find_seat(v->heard, SC_SEAT_CHORDS);
        const double hit = chords < 0 ? 0.0 : stage_hit(v->now, v->model->t_seat[chords], v->beat_ms);
        fx_pose_at(&pose, v->step, v->beat_ms, hit, v->motion == MOTION_CALM);
    }
    fx_art_draw(g, v->engine, e, can ? n : 0, hard_all(v->want, v->melody), x + at->picture_x, y + at->picture_y, at->unit, &pose,
                v->degrade && !sel);
    if (wait && !fresh) /* at 60 % until it is heard */
        gfx_rect(g, x + at->picture_x, y + at->picture_y, side, side, SC_ALPHA(0x08090C, 102));
    gfx_text_center(g, FONT_UI_M, x + at->panel_w / 2, y + at->name_y, sel ? th->ink : th->sec, fx_name(e));

    const int px = x + at->pips_x, py = y + at->pips_y;
    if (knob) {
        fx_switch(g, x + at->panel_w / 2 - 26, py - 2, 52, 18, can ? n : -1,
                  fresh ? th->flash : wait ? SC_ALPHA(th->ink, 153) : th->ink);
        return;
    }
    gfx_rect(g, x + at->zero_x, py + 9, 6, 2, n == 0 && !stop ? th->ink : th->sec);
    for (int i = 0; i < FX_STEPS; ++i) {
        const int cx = px + FX_PIP_PITCH * i;
        const int on = i < n, moving = i < n ? i >= heard : i < heard; /* picked, or on its way out */
        if (on && fresh && p->fx_dir > 0 && i == n - 1)
            gfx_rect(g, cx, py, FX_PIP, FX_PIP, th->flash);
        else if (on && (!can || (stop && i == n - 1)))
            gfx_rect(g, cx, py, FX_PIP, FX_PIP, th->sec);
        else if (on || (wait && moving))
            gfx_rect(g, cx, py, FX_PIP, FX_PIP, wait && moving ? SC_ALPHA(th->ink, on ? 153 : 90) : th->ink);
        else
            gfx_rect_outline(g, cx, py, FX_PIP, FX_PIP, 2, th->sec);
    }
    const int home = fx_step_of(fx_home(v->want, e));
    if (can)
        fx_caret(g, home ? px + FX_PIP_PITCH * (home - 1) + FX_PIP / 2 : x + at->zero_x + 3, py + 14, 3, th->focus);
}

/* The effects side by side, the chosen one standing on the line about it. */
static void tall_effects(gfx *g, const picker *p, const overlay_view *v, const SDL_Rect *in)
{
    const theme *th = &theme_dark;
    picker_box settled[ROW_COUNT]; /* the pictures do not grow with the row, it uncovers them */
    fx_places at;
    picker_layout(p, v->w, v->h, v->now, 1, settled);
    fx_layout(in->w, settled[ROW_EFFECTS].h - 6, FX_STOPS, &at);
    const int e = p->fx, knob = e == FX_HARD, can = fx_heard(v->want, v->melody, e);
    const int wait = v->playing && fx_waits(v->want, v->melody, v->heard, v->melody_heard, e);
    const int n = knob ? v->want->hardware != 0 : fx_step_of(fx_now(v->want, e)), most = knob ? 1 : FX_STEPS;
    const int set = !knob && can && ((v->fx_set >> e) & 1u), y = in->y + at.line_y;
    const int less = can && n > 0, more = can && n < most;
    int a, b;

    gfx_text(g, FONT_UI_M, in->x, in->y + 9, th->focus, row_name[ROW_EFFECTS]);
    gfx_text_right(g, FONT_UI_M, in->x + in->w, in->y + 9, wait ? th->focus : th->ink,
                   wait ? "FROM THE NEXT BAR" : fx_about(v->want, v->melody, e));
    tab_on_line(g, in, in->x + at.panel_x[e] + at.panel_w / 2, at.panel_w, in->y + at.panel_y, y);
    for (int i = 0; i < FX_STOPS; ++i)
        fx_panel(g, p, v, in, &at, i);

    gfx_rect(g, in->x, y, in->w, FX_LINE_H, SC_ALPHA(th->focus, 26));
    const int kx = in->x + in->w - 174; /* the way the pips grow: less, then more */
    (void)slide(&p->amount, v, SLIDE_SPAN, &a, &b);
    const slide_cut cut = cut_begin(g, b, slide_room_make(0, kx - in->x), in->x, y, FX_LINE_H);
    gfx_text(g, FONT_UI_L, in->x + 10 + b, y + 3, can ? landed(th->ink, !wait, v->playing) : th->sec,
             !can ? knob ? "NOT HERE" : "NOT HEARD" : knob ? n ? "ON" : "OFF" : fx_word(n));
    cut_end(g, &cut);
    gfx_text(g, FONT_UI_M, in->x + 10, y + 37, set ? th->focus : th->sec,
             fx_state(v->want, v->melody, e, set, v->style));
    keys_draw(g, 1u << BTN_NORTH, kx, y + 8, KEYS_S, less ? th->focus : th->sec, th->sec);
    gfx_text(g, FONT_UI_M, kx + 21, y + 8, less ? th->ink : th->sec, knob ? "off" : "less");
    keys_draw(g, 1u << BTN_SOUTH, kx + 80, y + 8, KEYS_S, more ? th->focus : th->sec, th->sec);
    gfx_text(g, FONT_UI_M, kx + 101, y + 8, more ? th->ink : th->sec, knob ? "on" : "more");
    if (set) {
        keys_draw(g, 1u << BTN_WEST, kx, y + 37, KEYS_S, th->focus, th->sec);
        gfx_text(g, FONT_UI_M, kx + 21, y + 37, th->ink, "as the style");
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
    case ROW_SONG: {
        const char *state = session_word(session_state(v->songs));
        gfx_rect_outline(g, ax - 13, cy - 11, 26, 22, 2, th->sec); /* a cartridge on its side */
        gfx_rect(g, ax - 8, cy - 6, 16, 7, th->ink);
        text_cut(g, FONT_UI_L, vx, cy - 19, right - vx - 12 - font_measure(FONT_UI_M, state), th->ink, song_name(v));
        gfx_text_right(g, FONT_UI_M, right, cy - 10, th->ink, state);
        break;
    }
    case ROW_CHIP: {
        const int engines = SC_ENGINE_COUNT;
        stage_draw_emblem(g, p->cart.to, (float)ax, (float)cy, 17.0f, 0.35f);
        if (is_smooth(p->cart.to))
            gfx_text(g, FONT_UI_L, vx, cy - 19, th->ink, sc_engine_label((uint8_t)p->cart.to));
        else
            material_name(g, material_of(p->cart.to), 4, vx, cy - 14, th->ink, sc_engine_label((uint8_t)p->cart.to));
        snprintf(buf, sizeof buf, "%d OF %d", chip_place(p->cart.to) + 1, engines);
        gfx_text_right(g, FONT_UI_M, right, cy - 10, th->ink, buf);
        gfx_text_right(g, FONT_UI_M, right - font_measure(FONT_UI_M, "9 OF 9") - 16, cy - 10, th->sec, picture_name[v->picture]);
        break;
    }
    case ROW_STYLE: {
        char feel[24];
        const int end = right - 150; /* clear of the busy marks */
        record(g, v, p->crate.to, (float)ax, (float)cy, 17.0f, 1);
        style_name(p->crate.to, buf, sizeof buf);
        feel_text(v, feel, sizeof feel);
        const int beside = feel[0] ? 8 + font_measure(FONT_UI_M, feel) : 0;
        int pen = vx;
        char *second = strstr(buf, " / "); /* of a double name the first half, where the feel needs the room */
        if (second && vx + font_measure(FONT_UI_M, buf) + beside > end)
            *second = '\0';
        if (vx + font_measure(FONT_UI_L, buf) + beside <= end)
            pen += gfx_text(g, FONT_UI_L, vx, cy - 19, th->ink, buf);
        else
            pen += gfx_text(g, FONT_UI_M, vx, cy - 10, th->ink, buf);
        gfx_text(g, FONT_UI_M, pen + 8, cy - 10, th->sec, feel);
        place_text(style_place(p->crate.to), sc_style_count(), buf, sizeof buf);
        gfx_text_right(g, FONT_UI_M, right, cy - 10, th->ink, buf);
        pips(g, right - 144, cy - 5, 10, v->density, th->ink, th->sec); /* left of the widest count */
        break;
    }
    case ROW_CHORDS: {
        const flip_words *f = v->words;
        char syms[96];
        for (int i = 0; i < 4; ++i) /* four pads, one of them pressed */
            gfx_rect(g, ax - 11 + 12 * (i & 1), cy - 11 + 12 * (i >> 1), 10, 10, i ? th->sec : th->ink);
        gfx_text_right(g, FONT_UI_M, right, cy - 10, th->ink, f->count);
        const int end = right - (f->count[0] ? font_measure(FONT_UI_M, f->count) + 14 : 0);
        const int x = vx + text_cut(g, FONT_UI_M, vx, cy - 10, end - vx, th->ink, f->name) + 14;
        chord_symbols(chord_edit_key(v->chords), v->chords->now.chord, v->chords->now.count, syms, sizeof syms);
        if (end - x >= 60)
            text_cut(g, FONT_UI_M, x, cy - 10, end - x, th->sec, syms);
        break;
    }
    case ROW_EFFECTS:
        strip_effects(g, v, r, cy);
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
    else if (front && p->row == ROW_CHORDS)
        tall_chords(g, p, v, &in);
    else if (front && p->row == ROW_SONG)
        tall_song(g, p, v, &in);
    else if (front && p->row == ROW_PLAYERS)
        tall_players(g, p, v, &in);
    else if (front)
        tall_effects(g, p, v, &in);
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
            notched_plate(g, &r[i], has_stairs(p->cart.to), th->veil, th->focus);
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
