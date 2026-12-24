/* The pages over the Stage. See overlay.h. */
#include "overlay.h"
#include "material.h"
#include "motion.h"
#include "stage.h"
#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define PI_F 3.14159265f

/* Pixels at every size; larger screens show more of the Stage around them. */
#define LABEL_H      448  /* 28 cells, from the second row */
#define LABEL_UP     192  /* of it above the flower's centre */
#define CART_W       608
#define CART_NOTCH   64
#define WINDOW_W     320
#define WINDOW_H     304
#define SLEEVE_W     480
#define SLEEVE_SPAN  496  /* from one sleeve to the next */
#define NAME_MAX     456  /* a name wider than this takes two lines */
#define HOLE_R       104.0f
#define FLOWER_FIT   0.60f /* the flower, swell included, inside the hole */
#define DIAL_W       576
#define DIAL_H       96
#define WHEEL_PITCH  72
#define OPEN_RISE    24.0
#define CRATE_RISE   160.0

static const char *const density_name[3] = { "SPARSE", "GROOVE", "FULL" };

/* ---- Label pieces, shared by the cartridge and the sleeve -------------------------- */

static int flower_y(int h) { return h / 2 - 32; }

SDL_Rect overlay_label_rect(int w, int h, int width)
{
    SDL_Rect r = { (w - width) / 2, flower_y(h) - LABEL_UP, width, LABEL_H };
    return r;
}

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

/* A name in the largest face, or in two lines of the next one when it is too wide. */
static void label_name(gfx *g, int cx, int y, uint32_t c, const char *name)
{
    if (font_measure(FONT_XL, name) <= NAME_MAX) {
        gfx_text_center(g, FONT_XL, cx, y, c, name);
        return;
    }
    char a[32];
    const char *gap = strrchr(name, ' ');
    size_t n = gap ? (size_t)(gap - name) : 0;
    if (!gap || n >= sizeof a) {
        gfx_text_center(g, FONT_UI_L, cx, y + 16, c, name);
        return;
    }
    memcpy(a, name, n);
    a[n] = '\0';
    gfx_text_center(g, FONT_UI_L, cx, y, c, a);
    gfx_text_center(g, FONT_UI_L, cx, y + 31, c, gap + 1);
}

/* Name, density pips and their word, centred on cx. */
static void label_facts(gfx *g, int cx, int y, uint32_t c, const char *left, int density)
{
    const char *word = density_name[density < 0 ? 0 : density > 2 ? 2 : density];
    int lw = left && *left ? font_measure(FONT_UI_M, left) + 20 : 0;
    int x = cx - (lw + 44 + font_measure(FONT_UI_M, word)) / 2;
    if (lw)
        gfx_text(g, FONT_UI_M, x, y, c, left);
    x += lw;
    for (int i = 0; i < 3; ++i, x += 12) {
        if (i <= density)
            gfx_rect(g, x, y + 4, 8, 8, c);
        else
            gfx_rect_outline(g, x, y + 4, 8, 8, 2, c);
    }
    gfx_text(g, FONT_UI_M, x + 8, y, c, word);
}

/* A picked thing is dim until it is the thing you hear. */
static uint32_t landed(uint32_t c, int same, int playing)
{
    return same || !playing ? c : SC_ALPHA(c, 153);
}

/* How far a page is in its place: rises when it opens, drops when it is left. */
static int page_offset(const picker *p, const overlay_view *v, int page, double rise, int *dy)
{
    double t = v->now - p->t_page;
    if (v->motion == MOTION_CALM && rise > OPEN_RISE)
        rise = OPEN_RISE;
    *dy = 0;
    if (p->page == page) {
        if (v->motion != MOTION_OFF)
            *dy = (int)(rise * (1.0 - ease_out(motion_progress(t, 0.0, T_M))));
        return 1;
    }
    /* Another page takes over in one frame: two at once would only be a muddle. */
    if (p->from != page || p->page != PAGE_NONE || v->motion == MOTION_OFF || t >= T_S)
        return 0;
    if (v->motion != MOTION_CALM && page != PAGE_CHAIRS)
        rise = v->h; /* back down where it came from */
    *dy = (int)(rise * ease_in(motion_progress(t, 0.0, T_S)));
    return 1;
}

static int slide(const label_slide *s, const overlay_view *v, double span, int *old_dx, int *new_dx)
{
    double a = 0.0, b = 0.0;
    int moving = v->motion != MOTION_OFF && label_slide_at(s, v->now, span, &a, &b);
    *old_dx = (int)a;
    *new_dx = (int)b;
    return moving;
}

/* ---- Cartridge ------------------------------------------------------------------- */

/* A see-through card with a window, one corner cut off: in stairs or in one stroke. */
static void cart_card(gfx *g, const SDL_Rect *r, const SDL_Rect *hole, int stairs, uint32_t veil)
{
    int nx = r->x + r->w - CART_NOTCH, right = r->x + r->w, below = hole->y + hole->h;
    gfx_rect(g, r->x, r->y, r->w - CART_NOTCH, hole->y - r->y, veil);
    gfx_rect(g, r->x, hole->y, hole->x - r->x, hole->h, veil);
    gfx_rect(g, hole->x + hole->w, hole->y, nx - hole->x - hole->w, hole->h, veil);
    gfx_rect(g, nx, r->y + CART_NOTCH, CART_NOTCH, below - r->y - CART_NOTCH, veil);
    gfx_rect(g, r->x, below, r->w, r->y + r->h - below, veil);
    if (stairs) {
        for (int i = 1; i < 8; ++i)
            gfx_rect(g, nx, r->y + 8 * i, 8 * i, 8, veil);
    } else {
        gfx_tri(g, (float)nx, (float)r->y, (float)right, (float)(r->y + CART_NOTCH), (float)nx,
                (float)(r->y + CART_NOTCH), veil);
    }
}

/* The line around the window and along the cut corner, in the cartridge's own manner. */
static void cart_trim(gfx *g, const SDL_Rect *r, const SDL_Rect *hole, int stairs, uint32_t c)
{
    int nx = r->x + r->w - CART_NOTCH;
    if (stairs) {
        gfx_rect(g, hole->x, hole->y - 4, hole->w, 4, c);
        gfx_rect(g, hole->x, hole->y + hole->h, hole->w, 4, c);
        gfx_rect(g, hole->x - 4, hole->y, 4, hole->h, c);
        gfx_rect(g, hole->x + hole->w, hole->y, 4, hole->h, c);
        for (int k = 0; k < 4; ++k) /* corners set in by one step */
            gfx_rect(g, k & 1 ? hole->x + hole->w - 4 : hole->x,
                     k & 2 ? hole->y + hole->h - 4 : hole->y, 4, 4, c);
        for (int i = 0; i < 8; ++i) {
            gfx_rect(g, nx + 8 * i, r->y + 8 * i, 12, 4, c);
            gfx_rect(g, nx + 8 * i + 8, r->y + 8 * i + 4, 4, 4, c);
        }
        return;
    }
    for (int k = 0; k < 2; ++k) {
        int d = 3 + 6 * k;
        gfx_rect_outline(g, hole->x - d, hole->y - d, hole->w + 2 * d, hole->h + 2 * d, 2,
                         k ? SC_ALPHA(c, 130) : c);
        gfx_line(g, (float)(nx - 7 * k), (float)(r->y + 7 * k),
                 (float)(r->x + r->w - 7 * k), (float)(r->y + CART_NOTCH + 7 * k), 3.0f,
                 k ? SC_ALPHA(c, 130) : c);
    }
}

static int engine_near(int engine, int d)
{
    return (engine + d + SC_ENGINE_COUNT) % SC_ENGINE_COUNT;
}

static void cart_neighbour(gfx *g, const theme *th, int engine, int cx, int cy, int dir)
{
    char era[24];
    label_text(sc_engine_label((uint8_t)engine), era, sizeof era);
    stage_draw_emblem(g, engine, (float)cx, (float)cy, 40.0f, 0.39f);
    gfx_text_center(g, FONT_UI_M, cx, cy + 52, th->ink, era);
    stage_draw_button(g, dir < 0 ? BTN_LEFT : BTN_RIGHT, cx + dir * 58, cy, th->ink, th->sec);
}

static void draw_cart(gfx *g, const picker *p, const overlay_view *v, int engine, int dx, int dy)
{
    const theme *th = &theme_dark;
    SDL_Rect r = overlay_label_rect(v->w, v->h, CART_W);
    char buf[40], style[32];
    const int engines = SC_ENGINE_COUNT;
    r.x += dx;
    r.y += dy;
    if (r.x >= v->w || r.x + r.w <= 0)
        return;
    SDL_Rect hole = { r.x + (r.w - WINDOW_W) / 2, r.y + 32, WINDOW_W, WINDOW_H };
    int cx = r.x + r.w / 2, stairs = stage_family(engine) == FAMILY_CHIP;
    int same = engine == stage_song_engine(v->heard);
    uint32_t shell = th->shell[stage_family(engine)];

    cart_card(g, &r, &hole, stairs, th->veil);
    cart_trim(g, &r, &hole, stairs, shell);

    snprintf(buf, sizeof buf, "CARTRIDGE %d OF %d", engine + 1, engines);
    gfx_text(g, FONT_UI_M, r.x + 16, r.y + 8, th->ink, buf);
    if (engines > 1) {
        int y = hole.y + hole.h / 2 - 12;
        cart_neighbour(g, th, engine_near(engine, -1), (r.x + hole.x) / 2 + 4, y, -1);
        cart_neighbour(g, th, engine_near(engine, 1), (hole.x + hole.w + r.x + r.w) / 2 - 4, y, 1);
    }

    const char *era = sc_engine_label((uint8_t)engine);
    gfx_pix(g, 8, cx - pix_measure(era, 8) / 2, r.y + 349,
            landed(th->ink, same, v->playing), era);
    label_text(v->style >= 0 ? sc_style_label(v->style) : "", style, sizeof style);
    label_facts(g, cx, r.y + 411, landed(th->ink, v->density == v->density_heard, v->playing),
                style, v->density);

    /* the contacts: sixteen to the bar, the current one lit */
    int now = v->playing && v->motion != MOTION_OFF && same ? (int)v->step & 15 : -1;
    for (int i = 0; i < 16; ++i)
        gfx_rect(g, r.x + 36 + i * 34, r.y + r.h - (i == now ? 18 : 14), 26, i == now ? 18 : 14,
                 i == now ? th->flash : SC_ALPHA(shell, i % 4 ? 130 : 220));
    (void)p;
}

/* ---- Chair row --------------------------------------------------------------------- */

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

static void draw_dial(gfx *g, const picker *p, const overlay_view *v, int dy)
{
    const theme *th = &theme_dark;
    stage_layout l;
    stage_layout_compute(&l, v->w, v->h, STAGE_MAX_CHAIRS);
    int seat = stage_chair_seat(p->chair), role = sits(v->want, seat);
    int x = (v->w - DIAL_W) / 2, y = l.feet_y - l.hit - 32 - DIAL_H + dy, px = l.chair_x[p->chair];
    int engine = v->want->seats[seat].patch.engine;
    char buf[32];

    gfx_rect(g, x, y, DIAL_W, DIAL_H, th->veil);
    gfx_rect(g, x, y, DIAL_W, 2, th->focus);
    for (int i = 0; i < 5; ++i) /* the pointer steps down to the chair */
        gfx_rect(g, px - 10 + 2 * i, y + DIAL_H + 2 * i, 20 - 4 * i, 2, th->focus);
    gfx_rect(g, x, y + DIAL_H - 2, DIAL_W, 2, th->focus);

    snprintf(buf, sizeof buf, "CHAIR %d", p->chair + 1);
    gfx_text(g, FONT_UI_M, x + 16, y + 10, th->focus, buf);
    gfx_text(g, FONT_UI_L, x + 16, y + 28, th->ink, role_name(role));
    int waiting = v->playing && (role != sits(v->heard, seat) ||
                                 (role >= 0 && engine != v->heard->seats[seat].patch.engine));
    if (waiting)
        snprintf(buf, sizeof buf, "NEXT BAR");
    else if (role < 0)
        snprintf(buf, sizeof buf, "UP FOR %s", role_name(picker_home_role(seat)));
    else
        label_text(sc_engine_label((uint8_t)engine), buf, sizeof buf);
    gfx_text(g, FONT_UI_M, x + 16, y + 68, th->ink, buf);

    /* the wheel: who would sit down next, up to the right and down to the left */
    int home = picker_home_role(seat), old_dx, new_dx, list[7];
    int moving = slide(&p->who, v, WHEEL_PITCH, &old_dx, &new_dx);
    list[3] = role;
    for (int i = 1; i <= 3; ++i) {
        list[3 + i] = picker_next_role(list[2 + i], home, 1);
        list[3 - i] = picker_next_role(list[4 - i], home, -1);
    }
    int wx = x + 392, mid = y + DIAL_H / 2;
    SDL_Rect clip = { wx - 176, y + 2, 352, DIAL_H - 4 };
    gfx_clip(g, &clip);
    for (int i = 0; i < 7; ++i) {
        float cx = (float)(wx + (i - 3) * WHEEL_PITCH + (moving ? new_dx : 0));
        float off = (cx - (float)wx) / (float)WHEEL_PITCH;
        float near = 1.0f - (off < 0.0f ? -off : off);
        float size = 38.0f + 26.0f * (near > 0.0f ? near : 0.0f);
        int kind = list[i] < 0 ? -1 : (int)stage_player_for_role((uint8_t)list[i]);
        stage_draw_figure(g, kind, engine, cx, (float)mid + 0.5f * size, size, 0,
                          near > 0.9f && moving ? 1.0 : 0.0);
    }
    gfx_clip(g, NULL);
    stage_draw_button(g, BTN_DOWN, wx - 44, mid, th->ink, th->sec);
    stage_draw_button(g, BTN_UP, wx + 44, mid, th->ink, th->sec);
}

/* ---- Crate of sleeves ---------------------------------------------------------------- */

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

static void draw_sleeve(gfx *g, const overlay_view *v, int style, int dx, int dy)
{
    static const float row_r[SC_RHYTHM_ROWS] = { 112.0f, 139.0f, 166.0f };
    static const float reach[4] = { 0.0f, 9.0f, 17.0f, 24.0f };
    const theme *th = &theme_dark;
    const sleeve_colours *pal = &sleeve_colour[(style < 0 ? 0 : style) % THEME_SLEEVES];
    SDL_Rect r = overlay_label_rect(v->w, v->h, SLEEVE_W);
    int front = dx > -SLEEVE_SPAN / 2 && dx < SLEEVE_SPAN / 2;
    char name[32], buf[32];
    r.x += dx;
    r.y += dy;
    if (r.x >= v->w || r.x + r.w <= 0)
        return;
    int cx = r.x + r.w / 2, same = style == v->style_heard;
    float fx = (float)cx, fy = (float)(flower_y(v->h) + dy);
    const uint32_t row_c[SC_RHYTHM_ROWS] = { th->ink, pal->mid, pal->high };

    gfx_rect(g, r.x - 4, r.y - 4, r.w + 8, r.h + 8, SC_ALPHA(0x000000, 120));
    gfx_rect(g, r.x, r.y, r.w, r.h, pal->card);
    gfx_rect(g, r.x, r.y, r.w, 2, SC_ALPHA(th->ink, 90)); /* light on the top edge */
    gfx_rect(g, r.x, r.y, 6, r.h, SC_ALPHA(0x000000, 70)); /* the fold */

    /* the record shows through: dark, with the rhythm pressed into it */
    gfx_disc(g, fx, fy, 191.0f, 64, material_mix(pal->card, SC_RGB(0x08090C), 0.62));
    sc_rhythm beat;
    sc_style_rhythm(style, v->density, &beat);
    int now = same && v->playing ? (int)v->step & 15 : -1;
    for (int row = 0; row < SC_RHYTHM_ROWS; ++row)
        for (int i = 0; i < SC_RHYTHM_STEPS; ++i) {
            int hit = beat.hit[row][i] & 3;
            if (hit)
                spoke(g, fx, fy, i, row_r[row],
                      row_r[row] + reach[hit] + (i == now ? 2.0f : 0.0f),
                      i == now ? th->flash : row_c[row]);
            else
                spoke(g, fx, fy, i, row_r[row] + 1.0f, row_r[row] + 4.0f,
                      SC_ALPHA(i == now ? th->flash : row_c[row], i == now ? 200 : 60));
        }
    gfx_disc(g, fx, fy, HOLE_R, 64, stage_ground[stage_band(stage_song_engine(v->heard))]);

    label_text(sc_style_label(style), name, sizeof name);
    if (front)
        label_name(g, cx, r.y + 383, landed(th->ink, same, v->playing), name);
    snprintf(buf, sizeof buf, "%d", style + 1);
    gfx_text(g, FONT_UI_L, r.x + 18, r.y + 12, th->ink, buf);
    snprintf(buf, sizeof buf, "OF %d", sc_style_count());
    gfx_text(g, FONT_UI_M, r.x + 18, r.y + 44, th->ink, buf);
    for (int i = 0; i < 3; ++i) {
        int bx = r.x + r.w - 18 - 12 * (3 - i) + 4;
        if (i <= v->density)
            gfx_rect(g, bx, r.y + 22, 8, 8, th->ink);
        else
            gfx_rect_outline(g, bx, r.y + 22, 8, 8, 2, th->ink);
    }

    if (!front) { /* in the crate: only an edge shows, so the name runs down it */
        gfx_rect(g, r.x, r.y, r.w, r.h, SC_ALPHA(0x08090C, 90));
        int n = (int)strlen(name), x = dx < 0 ? r.x + r.w - 30 : r.x + 30;
        for (int i = 0; i < n; ++i) {
            char one[2] = { name[i], '\0' };
            gfx_text_center(g, FONT_UI_M, x, (int)fy - 9 * n + 18 * i, th->ink, one);
        }
    }
}

static int style_near(int style, int d)
{
    int n = sc_style_count();
    return (style + d + 2 * n) % n;
}

/* ---- Pages ------------------------------------------------------------------------- */

void overlay_under(const picker *p, const overlay_view *v, overlay_frame *out)
{
    int a, b;
    out->show = STAGE_SHOW_ALL;
    out->flower_dx = 0.0f;
    out->flower_scale = 0.0f;
    if (p->page == PAGE_CART) {
        out->show = STAGE_SHOW_FLOWER | STAGE_SHOW_WAVES;
        out->flower_scale = 1.0f;
        /* on a tall screen the players stand below the card */
        if (v->h - 40 - 72 - 20 > overlay_label_rect(v->w, v->h, CART_W).y + LABEL_H)
            out->show |= STAGE_SHOW_PLAYERS;
    } else if (p->page == PAGE_CRATE) {
        out->show = STAGE_SHOW_FLOWER | STAGE_KEEP;
        out->flower_scale = FLOWER_FIT;
        if (slide(&p->crate, v, SLEEVE_SPAN, &a, &b))
            out->flower_dx = (float)b;
    }
}

void overlay_draw_back(gfx *g, const picker *p, const overlay_view *v)
{
    int dy, a, b;
    if (p->page != PAGE_CRATE || !page_offset(p, v, PAGE_CRATE, CRATE_RISE, &dy))
        return;
    gfx_rect(g, 0, 0, v->w, v->h, theme_dark.veil);
    int s = p->crate.to, d = p->crate.dir;
    if (slide(&p->crate, v, SLEEVE_SPAN, &a, &b)) {
        /* the whole crate moves by one: the sleeves around the old one and the new */
        draw_sleeve(g, v, style_near(s, d), b + d * SLEEVE_SPAN, dy);
        draw_sleeve(g, v, style_near(p->crate.from, -d), a - d * SLEEVE_SPAN, dy);
        draw_sleeve(g, v, p->crate.from, a, dy);
    } else {
        draw_sleeve(g, v, style_near(s, -1), -SLEEVE_SPAN, dy);
        draw_sleeve(g, v, style_near(s, 1), SLEEVE_SPAN, dy);
        b = 0;
    }
    draw_sleeve(g, v, s, b, dy);
}

void overlay_draw(gfx *g, const picker *p, const overlay_view *v)
{
    int dy, a, b;
    if (page_offset(p, v, PAGE_CART, OPEN_RISE, &dy)) {
        if (slide(&p->cart, v, (double)v->w, &a, &b))
            draw_cart(g, p, v, p->cart.from, a, dy);
        else
            b = 0;
        draw_cart(g, p, v, p->cart.to, b, dy);
    }
    if (p->page != PAGE_CRATE && page_offset(p, v, PAGE_CRATE, CRATE_RISE, &dy))
        draw_sleeve(g, v, p->crate.to, 0, dy); /* dropped back in the crate */
    if (page_offset(p, v, PAGE_CHAIRS, OPEN_RISE, &dy))
        draw_dial(g, p, v, dy);
}
