/* The cartridge of the start screen. See title.h. */
#include "title.h"
#include "bindings.h"
#include "cell_shape.h"
#include "keys.h"
#include "material.h"
#include "theme.h"

#include <stdio.h>
#include <string.h>

#define PX    2                            /* a pixel of the 16-bit look */
#define WHITE SC_RGB(0xFFFFFF)
#define STRIP_W 32                         /* the widest piece of a letter, and the dither's phase */
#define LIGHT SC_RGB(0x3FBFAE)             /* the power lights */

/* The plate and the first word for each kind of cartridge (mat_plate). A look that is new here
 * takes its kind from its material. */
static const struct { uint32_t plate, accent; } shell[] = {
    [PLATE_STAIRS] = { SC_RGB(0x1F2A24), SC_RGB(0xE8C340) },
    [PLATE_BEVEL]  = { SC_RGB(0x2A1F62), SC_RGB(0xF08AB4) },
    [PLATE_LIT]    = { SC_RGB(0x12161C), SC_RGB(0x5FE3FF) },
    [PLATE_CELLS]  = { SC_RGB(0x120C30), SC_RGB(0xA862DC) },
};

static atlas_rect strip[2]; /* light to dark down the name, for units of 8 and 12 pixels */

int title_build(gfx *g)
{
    static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    static const uint32_t tone[3] = { WHITE, SC_RGB(0xE4DEEA), SC_RGB(0xC09CC4) };
    for (int k = 0; k < 2; ++k) {
        const int h = TITLE_UNITS_H * (k ? 12 : 8) / PX;
        if (gfx_alloc(g, STRIP_W, h, &strip[k]) != 0)
            return -1;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < STRIP_W; ++x) {
                const double v = 2.0 * (double)y / (double)(h - 1), part = v < 1.0 ? v : v - 1.0;
                const int step = part > ((double)bayer[y & 3][x & 3] + 0.5) / 16.0;
                const int i = (v < 1.0 ? 0 : 1) + step;
                atlas_put(&g->img, strip[k].x + x, strip[k].y + y, tone[i > 2 ? 2 : i]);
            }
    }
    return 0;
}

int title_looks(int engine, int out[TITLE_LOOKS])
{
    const int plate = material_of(engine)->plate;
    int n = 0;
    if (plate != PLATE_STAIRS)
        out[n++] = SC_ENGINE_CHIP;
    if (plate == PLATE_LIT)
        out[n++] = SC_ENGINE_FM;
    out[n++] = engine;
    return n;
}

/* ---- The plate --------------------------------------------------------------------- */

/* From (x0, y0) to (x1, y1); nothing when it is empty. */
static void box(gfx *g, int x0, int y0, int x1, int y1, uint32_t c)
{
    if (x1 > x0 && y1 > y0)
        gfx_rect(g, x0, y0, x1 - x0, y1 - y0, c);
}

/* The cut corner: what is left of the plate in it, and its edge. */
static void notch(gfx *g, int x, int y, int plate, uint32_t body, uint32_t line)
{
    enum { N = TITLE_NOTCH };
    if (plate == PLATE_BEVEL || plate == PLATE_LIT) {
        gfx_tri(g, (float)x, (float)y, (float)(x + N), (float)(y + N), (float)x, (float)(y + N), body);
        gfx_line(g, (float)x, (float)y + 1.0f, (float)(x + N) - 1.0f, (float)(y + N), plate == PLATE_LIT ? 2.0f : 4.0f, line);
        return;
    }
    const int step = plate == PLATE_CELLS ? 8 : 16, t = plate == PLATE_CELLS ? 2 : 4;
    for (int i = 1; i < N / step; ++i)
        gfx_rect(g, x, y + i * step, i * step, step, body);
    for (int i = 0; i < N / step; ++i) { /* down, then along, over the edge of the piece below */
        gfx_rect(g, x + i * step - t, y + i * step, t, step + t, line);
        gfx_rect(g, x + i * step, y + (i + 1) * step, step, t, line);
    }
}

/* The frame around the window. */
static void frame(gfx *g, const title_rect *w, int plate, uint32_t body, uint32_t accent)
{
    const int x0 = w->x - TITLE_FRAME, y0 = w->y - TITLE_FRAME, x1 = w->x + w->w + TITLE_FRAME, y1 = w->y + w->h + TITLE_FRAME;
    const uint32_t lit = plate == PLATE_LIT ? material_mix(accent, WHITE, 0.45) : material_mix(body, WHITE, 0.42);
    const uint32_t low = plate == PLATE_LIT ? lit : plate == PLATE_CELLS ? cell_palette[CELL_LAVENDER]
                                                                         : material_mix(body, SC_RGB(0x000000), 0.45);
    if (plate == PLATE_LIT) { /* a tube of light */
        const float a[8] = { (float)x0, (float)y0, (float)x1, (float)y0, (float)x1, (float)y1, (float)x0, (float)y1 };
        const float b[8] = { a[0] - 9.0f, a[1] - 9.0f, a[2] + 9.0f, a[3] - 9.0f, a[4] + 9.0f, a[5] + 9.0f, a[6] - 9.0f, a[7] + 9.0f };
        gfx_shade(g, a, b, 4, 1, SC_ALPHA(accent, 90), SC_ALPHA(accent, 0));
        gfx_rect_outline(g, x0 + 1, y0 + 1, x1 - x0 - 2, y1 - y0 - 2, TITLE_FRAME - 1, lit);
        return;
    }
    if (plate == PLATE_CELLS) {
        gfx_rect_outline(g, x0, y0, x1 - x0, y1 - y0, TITLE_FRAME, low);
        return;
    }
    /* set in: dark where the light comes from, bright opposite */
    gfx_rect(g, x0, y0, x1 - x0, TITLE_FRAME, low);
    gfx_rect(g, x0, w->y, TITLE_FRAME, w->h, low);
    gfx_rect(g, x0, w->y + w->h, x1 - x0, TITLE_FRAME, lit);
    gfx_rect(g, w->x + w->w, w->y, TITLE_FRAME, w->h, lit);
}

/* The ground around the plate, and the plate around the window. No piece lies on another. */
static void body(gfx *g, const title_layout *l, const title_pose *p, int plate, uint32_t ground, uint32_t accent)
{
    const uint32_t c = shell[plate].plate;
    const title_rect *q = &p->plate, *w = &p->window;
    const int right = q->x + q->w, low = q->y + q->h, wr = w->x + w->w, wb = w->y + w->h;
    const int nx = right - TITLE_NOTCH, ny = q->y + TITLE_NOTCH;
    const uint32_t lit = plate == PLATE_LIT ? material_mix(c, accent, 0.65) : plate == PLATE_CELLS ? cell_palette[CELL_LAVENDER]
                                                                                                  : material_mix(c, WHITE, 0.30);
    if (p->cover) {
        box(g, 0, 0, l->w, q->y, ground);
        box(g, 0, low, l->w, l->h, ground);
        box(g, 0, q->y, q->x, low, ground);
        box(g, right, q->y, l->w, low, ground);
        box(g, nx, q->y, right, ny, ground);
    }
    const int above = w->y < ny ? w->y : ny; /* the window's top may lie above or below the notch's foot */
    box(g, q->x, q->y, nx, above, c);
    box(g, q->x, above, w->x, low, c);
    box(g, w->x, ny, wr, w->y, c);
    box(g, w->x, wb, wr, low, c);
    box(g, wr, above, nx, ny, c);
    box(g, wr, ny, right, low, c);
    notch(g, nx, q->y, plate, c, lit);

    /* its edges: lit from the top left; a modern one all around, thinly */
    const int t = plate == PLATE_LIT || plate == PLATE_CELLS ? 2 : 4, round = t == 2;
    const uint32_t dark = round ? lit : material_mix(c, SC_RGB(0x000000), 0.40);
    box(g, q->x, q->y, nx, q->y + t, lit);
    box(g, q->x, q->y + t, q->x + t, low, lit);
    box(g, right - t, ny, right, low, dark);
    box(g, q->x + t, low - t, right - t, low, dark);
}

static void contacts(gfx *g, const title_layout *l, const title_pose *p, int plate, uint32_t accent)
{
    const uint32_t c = shell[plate].plate, off = material_mix(c, plate == PLATE_LIT ? accent : WHITE, 0.16);
    const uint32_t on = plate == PLATE_CELLS ? cell_palette[CELL_ORANGE] : plate == PLATE_LIT ? accent : SC_RGB(0xE8C340);
    for (int i = 0; i < TITLE_CONTACTS; ++i) {
        const int x = p->contact_x + i * l->contact_pitch, y = p->contact_y;
        const uint32_t tone = p->flash ? WHITE : i < p->contacts ? on : off;
        gfx_rect(g, x, y, l->contact_w, l->contact_h, tone);
        if (i < p->contacts && !p->flash) /* the edge that catches the light */
            gfx_rect(g, x, y, l->contact_w, 2, material_mix(on, WHITE, 0.55));
    }
}

/* ---- The name ---------------------------------------------------------------------- */

typedef struct pen {
    gfx     *g;
    int      x, y, u;
    int      plate;
    int      plain;
    double   there; /* 0..1: how far the letter has come up */
    uint32_t colour, body;
} pen;

/* Until a letter is in its place it is still partly the plate's colour. */
static uint32_t rising(const pen *p, uint32_t c)
{
    return material_mix(p->body, c, p->there);
}

static void piece(const pen *p, const title_rect *r, int grow, uint32_t c)
{
    gfx_rect(p->g, p->x + r->x * p->u - grow, p->y + r->y * p->u - grow, r->w * p->u + 2 * grow, r->h * p->u + 2 * grow, c);
}

/* 8-bit: flat, the edges that look up are lit. */
static void block_letter(const pen *p, int i, const title_rect *r, int n)
{
    title_edge e[TITLE_EDGES_MAX];
    for (int k = 0; k < n; ++k)
        piece(p, &r[k], 0, rising(p, p->colour));
    const int m = p->plain ? 0 : title_letter_edges(i, e);
    for (int k = 0; k < m; ++k)
        if (e[k].side == TITLE_TOP)
            gfx_rect(p->g, p->x + e[k].x0 * p->u, p->y + e[k].y0 * p->u, (e[k].x1 - e[k].x0) * p->u, 2,
                     rising(p, material_mix(p->colour, WHITE, 0.7)));
        else if (e[k].side == TITLE_BOTTOM)
            gfx_rect(p->g, p->x + e[k].x0 * p->u, p->y + e[k].y0 * p->u - 2, (e[k].x1 - e[k].x0) * p->u, 2,
                     rising(p, material_mix(p->colour, p->body, 0.45)));
}

/* 16-bit: dithered from light to dark, with a dark outline. */
static void ramp_letter(const pen *p, const title_rect *r, int n)
{
    const atlas_rect *s = &strip[p->u == 12];
    for (int k = 0; k < n; ++k)
        piece(p, &r[k], PX, rising(p, SC_RGB(0x0D0824)));
    for (int k = 0; k < n; ++k) {
        const int x = p->x + r[k].x * p->u, y = p->y + r[k].y * p->u;
        if (p->plain)
            piece(p, &r[k], 0, rising(p, p->colour));
        else
            gfx_sprite_part(p->g, s, (r[k].x * p->u / PX) & 3, r[k].y * p->u / PX, r[k].w * p->u / PX, r[k].h * p->u / PX,
                            x, y, PX, rising(p, p->colour));
    }
}

/* Modern: a thin line of light around dark glass. */
static void glow_letter(const pen *p, int i, const title_rect *r, int n)
{
    static const int8_t out[4][2] = { { 0, -1 }, { 0, 1 }, { -1, 0 }, { 1, 0 } };
    title_edge e[TITLE_EDGES_MAX];
    const uint32_t line = rising(p, material_mix(p->colour, WHITE, 0.45));
    const float reach = 0.75f * (float)p->u;
    if (p->plain) {
        for (int k = 0; k < n; ++k)
            piece(p, &r[k], 0, line);
        return;
    }
    for (int k = 0; k < n; ++k)
        piece(p, &r[k], 0, rising(p, material_mix(p->body, p->colour, 0.40)));
    const int m = title_letter_edges(i, e);
    for (int k = 0; k < m; ++k) {
        const int across = e[k].side <= TITLE_BOTTOM, x = p->x + e[k].x0 * p->u, y = p->y + e[k].y0 * p->u;
        const int len = (e[k].x1 - e[k].x0 + e[k].y1 - e[k].y0) * p->u;
        const float dx = reach * (float)out[e[k].side][0], dy = reach * (float)out[e[k].side][1];
        /* the light around it meets the next piece's at the corner */
        const float in = reach < 0.5f * (float)len ? reach : 0.5f * (float)len; /* never past its own middle */
        const float s0 = e[k].turn0 > 0 ? -reach : in, s1 = e[k].turn1 > 0 ? reach : -in;
        const float a[4] = { (float)x, (float)y, (float)(across ? x + len : x), (float)(across ? y : y + len) };
        const float b[4] = { a[0] + dx + (across ? s0 : 0.0f), a[1] + dy + (across ? 0.0f : s0),
                             a[2] + dx + (across ? s1 : 0.0f), a[3] + dy + (across ? 0.0f : s1) };
        if (p->g->geometry)
            gfx_shade(p->g, a, b, 2, 0, SC_ALPHA(p->colour, (uint32_t)(75.0 * p->there)), SC_ALPHA(p->colour, 0));
        gfx_rect(p->g, e[k].side == TITLE_RIGHT ? x - 2 : x, e[k].side == TITLE_BOTTOM ? y - 2 : y,
                 across ? len : 2, across ? 2 : len, line);
    }
}

/* 6581 style: a colour of the palette every few lines, in a dark outline. */
static void cell_letter(const pen *p, const uint8_t ramp[4], const title_rect *r, int n)
{
    static const uint8_t foot[4] = { 2, 5, 7, TITLE_UNITS_H }; /* rows down to here */
    for (int k = 0; k < n; ++k)
        piece(p, &r[k], 2, rising(p, cell_palette[CELL_BLUE]));
    for (int k = 0; k < n; ++k)
        for (int b = 0, top = 0; b < 4; top = foot[b++]) {
            title_rect q = r[k];
            const int end = q.y + q.h < foot[b] ? q.y + q.h : foot[b];
            q.y = q.y > top ? q.y : top;
            q.h = end - q.y;
            if (q.h > 0)
                piece(p, &q, 0, rising(p, cell_palette[ramp[p->plain ? 1 : b]]));
        }
}

static void name(gfx *g, const title_layout *l, const title_pose *q, int plate, int plain)
{
    static const uint8_t first[4] = { CELL_WHITE, CELL_PINK, CELL_VIOLET, CELL_VIOLET };
    static const uint8_t second[4] = { CELL_WHITE, CELL_WHITE, CELL_SILVER, CELL_SILVER };
    pen p;
    memset(&p, 0, sizeof p);
    p.g = g;
    p.x = q->name_x;
    p.u = l->unit;
    p.plate = plate;
    p.plain = plain;
    p.body = shell[plate].plate;
    for (int i = 0; i < TITLE_LETTERS; ++i) {
        title_rect r[TITLE_RECTS_MAX];
        if (q->letter[i] <= 0.0)
            continue;
        const int n = title_letter_rects(i, r), light = title_letter_light(i);
        p.there = q->letter[i];
        p.y = q->name_y + (int)((double)TITLE_RISE * (1.0 - q->letter[i]) + 0.5);
        p.colour = i < TITLE_FIRST ? shell[plate].accent : theme_dark.ink;
        if (plate == PLATE_BEVEL)
            ramp_letter(&p, r + light, n - light);
        else if (plate == PLATE_LIT)
            glow_letter(&p, i, r + light, n - light);
        else if (plate == PLATE_CELLS)
            cell_letter(&p, i < TITLE_FIRST ? first : second, r + light, n - light);
        else
            block_letter(&p, i, r + light, n - light);
        if (!light)
            continue;
        /* the power light: dark glass until every contact is lit */
        const uint32_t on = plate == PLATE_CELLS ? cell_palette[CELL_CYAN] : LIGHT;
        if (q->lights && !plain)
            piece(&p, &r[0], 2, rising(&p, material_mix(p.body, on, 0.38)));
        piece(&p, &r[0], 0, rising(&p, q->lights ? on : material_mix(p.body, on, 0.22)));
        if (q->lights)
            gfx_rect(g, p.x + r[0].x * p.u + 2, p.y + 2, 2, 2, rising(&p, WHITE));
    }
}

/* ---- All of it ----------------------------------------------------------------------- */

void title_draw(gfx *g, const title_layout *l, const title_pose *p, int look, const char *chip, int plain)
{
    const material *mat = material_of(look);
    const int plate = mat->plate < sizeof shell / sizeof shell[0] ? mat->plate : PLATE_STAIRS;
    const uint32_t accent = shell[plate].accent;
    body(g, l, p, plate, mat->ground, accent);
    frame(g, &p->window, plate, shell[plate].plate, accent);
    if (mat->letters == LETTERS_SMOOTH)
        gfx_text(g, FONT_UI_M, p->chip_x, p->chip_y, theme_dark.ink, chip);
    else
        material_name(g, mat, 2, p->chip_x, p->chip_y, theme_dark.ink, chip);
    contacts(g, l, p, plate, accent);
    name(g, l, p, plate, plain);
}

void title_draw_menu(gfx *g, const title_state *s, const title_layout *l, const title_pose *p, const char *about)
{
    static const char *const word[TITLE_CHOICES] = { "START", "CONTINUE", "LOAD", "NEW", "EXIT" };
    const theme *th = &theme_dark;
    const ui_binding *go = binding_find(CTX_TITLE, KEY_ANY, -1);
    const int y = l->h - TITLE_MENU_H - 1;
    int n = 0;
    gfx_rect(g, 0, y - 1, l->w, TITLE_MENU_H + 2, SC_RGB(0x08090C));
    for (int i = 0; i < TITLE_CHOICES; ++i) {
        if (!((s->offers >> i) & 1u))
            continue;
        const title_rect q = title_menu_place(s, l, n++);
        const int on = i == s->choice;
        if (on)
            gfx_rect(g, q.x, q.y, q.w, q.h, th->focus);
        gfx_text_center(g, FONT_UI_M, q.x + q.w / 2, q.y + 2, on ? th->label_ink : th->ink, word[i]);
    }
    for (int k = 1, x = 8; k <= 2; ++k) { /* what the other two do */
        const ui_binding *b = binding_hint(CTX_TITLE, k);
        if (!b)
            break;
        x += keys_draw(g, b->show, x, y + 3, KEYS_S, th->ink, th->sec) + 4;
        x += gfx_text(g, FONT_UI_S, x, y + 4, th->ink, b->label) + 10;
    }
    if (go)
        gfx_text_right(g, FONT_UI_S, l->w - 8, y + 4, th->ink, go->label);
    if (about && p->plate.y == l->plate.y) /* not while the plate still falls past it */
        gfx_text_center(g, FONT_UI_M, l->w / 2, l->plate.y / 2 - 8, th->ink, about);
}

void title_event(title_state *s, const sc_ui_event *e, double at)
{
    if (s->t_press < 0.0 || s->heard)
        return;
    if (e->type == SC_UI_BEAT)
        title_beat(s, at);
    if (e->type == SC_UI_NOTE_ON && at >= s->t_press) {
        s->heard = 1;
        printf("title: the first note is heard %.1f ms after the button\n", at - s->t_press);
    }
}
