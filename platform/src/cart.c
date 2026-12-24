/* Cartridge sprites: shells, emblems, bands; and drawing them. See cart.h. */
#include "cart.h"
#include "motion.h"

#include <math.h>
#include <string.h>

const cart_def cart_defs[FAMILY_COUNT] = {
    { "PULSE",  FAMILY_CHIP,   BAND_8BIT },
    { "FM4",    FAMILY_FM,     BAND_16FM },
    { "POLY",   FAMILY_ANALOG, BAND_CLEAN },
    { "SAMPLE", FAMILY_SAMPLE, BAND_16SMP },
};

const cart_geom cart_geoms[CART_SIZES] = {
    /* hero: 8 x 10 cells */
    { 128, 144, 160, 24, 2, 12, 24, 104, 112, 16, 46, 4, 12, 114, 104, 18,
      { 20, 44, 68, 92 }, 16, 4, 12, 68, 8, 8, 18, 28 },
    /* badge: 4 x 5 cells, half the hero in every dimension */
    { 64, 72, 80, 12, 2, 6, 12, 52, 56, 8, 18, 2, 6, 54, 52, 10,
      { 10, 22, 34, 46 }, 8, 2, 6, 34, 4, 4, 0, 0 },
    /* glyph: one cell, shell only */
    { 16, 16, 16, 4, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
      { 0, 0, 0, 0 }, 0, 0, 0, 0, 0, 0, 0, 0 },
};

/* ---- Shell outline ------------------------------------------------------------ */

/* Builds the shell polygon for a family and size. Returns the point count. */
static int shell_poly(int family, cart_size sz, float *p)
{
    int n = 0;
    float W, H, C, x0 = 0.0f;
    float s; /* scale from hero units */
    if (sz == CART_GLYPH) {
        W = 12.0f; H = 16.0f; C = 4.0f; x0 = 2.0f; s = 0.125f;
    } else {
        const cart_geom *g = &cart_geoms[sz];
        W = (float)g->w; H = (float)g->body_h; C = (float)g->chamfer;
        s = sz == CART_HERO ? 1.0f : 0.5f;
    }
#define PT(X, Y) do { p[2 * n] = x0 + (X); p[2 * n + 1] = (Y); ++n; } while (0)
    PT(0.0f, 0.0f);
    switch (family) {
    case FAMILY_CHIP: /* one square cut, x16-32, depth 12 */
        if (sz == CART_GLYPH) { PT(3, 0); PT(3, 2); PT(6, 2); PT(6, 0); break; }
        PT(16 * s, 0); PT(16 * s, 12 * s); PT(32 * s, 12 * s); PT(32 * s, 0);
        break;
    case FAMILY_FM: /* two narrow cuts, x16-24 and x32-40, depth 12 */
        if (sz == CART_GLYPH) {
            PT(2, 0); PT(2, 2); PT(4, 2); PT(4, 0); PT(5, 0); PT(5, 2); PT(7, 2); PT(7, 0);
            break;
        }
        PT(16 * s, 0); PT(16 * s, 12 * s); PT(24 * s, 12 * s); PT(24 * s, 0);
        PT(32 * s, 0); PT(32 * s, 12 * s); PT(40 * s, 12 * s); PT(40 * s, 0);
        break;
    case FAMILY_ANALOG: /* one V cut, x16-40, depth 12 */
        if (sz == CART_GLYPH) { PT(2, 0); PT(4.5f, 2.5f); PT(7, 0); break; }
        PT(16 * s, 0); PT(28 * s, 12 * s); PT(40 * s, 0);
        break;
    default: /* sample: one long shallow slot, x16-56, depth 6 */
        if (sz == CART_GLYPH) { PT(2, 0); PT(2, 1); PT(8, 1); PT(8, 0); break; }
        PT(16 * s, 0); PT(16 * s, 6 * s); PT(56 * s, 6 * s); PT(56 * s, 0);
        break;
    }
    PT(W - C, 0.0f);
    PT(W, C);
    PT(W, H);
    PT(0.0f, H);
#undef PT
    return n;
}

/* ---- Emblems: 24 x 16 art, index 1 ink, 2 colour ------------------------------- */

typedef uint8_t emblem_px[EMBLEM_H][EMBLEM_W];

static void em_rect(emblem_px e, int x, int y, int w, int h, uint8_t v)
{
    for (int j = y; j < y + h; ++j)
        for (int i = x; i < x + w; ++i)
            if (i >= 0 && j >= 0 && i < EMBLEM_W && j < EMBLEM_H)
                e[j][i] = v;
}

static void em_column(emblem_px e, int x, int y0, int y1, uint8_t v)
{
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    em_rect(e, x, y0, 1, y1 - y0 + 1, v);
}

static void emblem_pulse(emblem_px e)
{
    /* three periods of a square wave, the third narrower; noise dots below */
    static const int hi[3][2] = { { 0, 6 }, { 10, 16 }, { 19, 22 } };
    static const int lo[3][2] = { { 7, 9 }, { 17, 18 }, { 23, 23 } };
    for (int i = 0; i < 3; ++i) {
        int a = hi[i][0], b = hi[i][1];
        if (b - a - 3 > 0)
            em_rect(e, a + 2, 3, b - a - 3, 8, 2);
        em_rect(e, a, 1, b - a + 1, 2, 1);
        em_rect(e, a, 1, 2, 10, 1);
        em_rect(e, b - 1, 1, 2, 10, 1);
        em_rect(e, lo[i][0], 9, lo[i][1] - lo[i][0] + 1, 2, 1);
    }
    for (int x = 1; x < EMBLEM_W; x += 3)
        em_rect(e, x, 13, 1, 1, 1);
}

static void em_ring(emblem_px e, int x, int y, uint8_t fill)
{
    em_rect(e, x + 1, y, 3, 1, 1);
    em_rect(e, x + 1, y + 4, 3, 1, 1);
    em_rect(e, x, y + 1, 1, 3, 1);
    em_rect(e, x + 4, y + 1, 1, 3, 1);
    if (fill)
        em_rect(e, x + 1, y + 1, 3, 3, fill);
}

static void emblem_fm(emblem_px e)
{
    /* four operators in series, the last (carrier) filled; feedback hook on the
     * first; a modulated wiggle underneath */
    for (int i = 0; i < 4; ++i) {
        int x = 1 + 6 * i;
        em_ring(e, x, 4, i == 3 ? 2 : 0);
        if (i < 3)
            em_rect(e, x + 5, 6, 1, 1, 1);
    }
    em_rect(e, 3, 1, 1, 3, 1);
    em_rect(e, 0, 1, 3, 1, 1);
    em_rect(e, 0, 2, 1, 4, 1);
    int prev = -1;
    for (int x = 1; x < 23; ++x) {
        double ph = x * 0.8 + 1.5 * sin(x * 0.25);
        int y = 13 + (int)floor(1.6 * sin(ph) + 0.5);
        if (prev >= 0)
            em_column(e, x, prev, y, 1);
        em_rect(e, x, y, 1, 1, 1);
        prev = y;
    }
}

static void emblem_analog(emblem_px e)
{
    /* a sawtooth softening into a low-pass curve with a resonant hump */
    for (int x = 0; x < 12; ++x) {
        int ph = x % 6;
        int y = 12 - (int)floor(ph * 1.5 + 0.5);
        if (ph != 5)
            em_rect(e, x, y + 1, 1, 13 - y, 2);
        em_rect(e, x, y, 1, 1, 1);
        if (ph == 5)
            em_column(e, x, y, 12, 1);
    }
    int prev = 12;
    for (int x = 12; x < EMBLEM_W; ++x) {
        double d = x - 16.0;
        double yy = 9.0 - 5.0 * motion_exp(-(d * d) / 3.0) + (d > 0.0 ? d * 0.6 : 0.0);
        int y = (int)floor(yy + 0.5);
        for (int r = y + 1; r <= 14; ++r)
            if (((x + r) & 1) == 0)
                em_rect(e, x, r, 1, 1, 2);
        em_column(e, x, prev, y, 1);
        prev = y;
    }
}

static void emblem_sample(emblem_px e)
{
    /* a symmetric burst of 1-px bars with three slice marks */
    static const float jitter[12] = { 0.7f, 1.0f, 0.8f, 0.95f, 0.6f, 0.9f,
                                      0.75f, 0.85f, 0.55f, 0.7f, 0.5f, 0.6f };
    for (int i = 0; i < 12; ++i) {
        int x = 1 + 2 * i;
        float env = x < 6 ? (float)x / 6.0f : (float)motion_exp(-(double)(x - 6) / 8.0);
        int a = (int)floorf(7.0f * env * jitter[i] + 0.5f);
        if (a < 1) a = 1;
        em_rect(e, x, 8 - a, 1, 2 * a, 2);
    }
    for (int k = 1; k <= 3; ++k)
        em_rect(e, 6 * k, 0, 1, EMBLEM_H, 1);
}

/* ---- Bands -------------------------------------------------------------------- */

int cart_band_pixel(int band, int x, int y, int h, int u)
{
    if (u < 1) u = 1;
    switch (band) {
    case BAND_CLEAN:
        return y < u ? 1 : 0;
    case BAND_TAPE: {
        int top = (h - 4 * u) / 2;
        return (y >= top && y < top + u) || (y >= top + 3 * u && y < top + 4 * u) ? 1 : 0;
    }
    case BAND_8BIT:
        return ((x / (2 * u)) + (y / (2 * u))) % 2 == 0 ? 1 : 0;
    case BAND_16FM: {
        int gap = (h - 6 * u) / 4;
        if (gap < 0) gap = 0;
        int y0 = gap, y1 = y0 + 2 * u + gap, y2 = y1 + 2 * u + gap;
        if (y >= y0 && y < y0 + 2 * u) return 1;
        if (y >= y1 && y < y1 + 2 * u) return 2;
        if (y >= y2 && y < y2 + 2 * u) return 1;
        return 0;
    }
    case BAND_16SMP:
        return ((x + y) % (4 * u)) < 2 * u ? 1 : 0;
    case BAND_DISC: {
        float px = (float)(x % (5 * u)) + 0.5f - 2.5f * (float)u;
        float py = (float)y + 0.5f - (float)h / 2.0f;
        float r = 1.5f * (float)u;
        return px * px + py * py <= r * r ? 1 : 0;
    }
    case BAND_CART: {
        int sq = 3 * u, top = (h - sq) / 2, xm = x % (8 * u);
        if (xm >= 2 * u && xm < 2 * u + sq && y >= top && y < top + sq) return 2;
        return 1;
    }
    default:
        return 0;
    }
}

static void build_band(gfx *g, int band, int w, int h, int u, atlas_rect *ink, atlas_rect *col)
{
    if (gfx_alloc(g, w, h, ink) != 0 || gfx_alloc(g, w, h, col) != 0)
        return;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            int v = cart_band_pixel(band, x, y, h, u);
            if (v == 1) atlas_put(&g->img, ink->x + x, ink->y + y, 0xFFFFFFFFu);
            if (v == 2) atlas_put(&g->img, col->x + x, col->y + y, 0xFFFFFFFFu);
        }
}

/* ---- Build -------------------------------------------------------------------- */

int cart_build(cart_art *a, gfx *g)
{
    memset(a, 0, sizeof *a);
    for (int f = 0; f < FAMILY_COUNT; ++f) {
        for (int sz = 0; sz < CART_SIZES; ++sz) {
            const cart_geom *cg = &cart_geoms[sz];
            float pts[64];
            int n = shell_poly(f, (cart_size)sz, pts);
            int w = cg->w, h = cg->body_h;
            if (gfx_alloc(g, w, h, &a->fill[f][sz]) != 0 ||
                gfx_alloc(g, w, h, &a->edge[f][sz]) != 0)
                return -1;
            atlas_poly_mask(&g->img, a->fill[f][sz].x, a->fill[f][sz].y, w, h, pts, n);
            atlas_poly_edge(&g->img, a->edge[f][sz].x, a->edge[f][sz].y, w, h, pts, n,
                            cg->edge == 1 ? 1.0f : 2.2f);
        }
        emblem_px e;
        memset(e, 0, sizeof e);
        switch (f) {
        case FAMILY_CHIP:   emblem_pulse(e); break;
        case FAMILY_FM:     emblem_fm(e); break;
        case FAMILY_ANALOG: emblem_analog(e); break;
        default:            emblem_sample(e); break;
        }
        if (gfx_alloc(g, EMBLEM_W, EMBLEM_H, &a->emb_ink[f]) != 0 ||
            gfx_alloc(g, EMBLEM_W, EMBLEM_H, &a->emb_col[f]) != 0)
            return -1;
        for (int y = 0; y < EMBLEM_H; ++y)
            for (int x = 0; x < EMBLEM_W; ++x) {
                if (e[y][x] == 1)
                    atlas_put(&g->img, a->emb_ink[f].x + x, a->emb_ink[f].y + y, 0xFFFFFFFFu);
                else if (e[y][x] == 2)
                    atlas_put(&g->img, a->emb_col[f].x + x, a->emb_col[f].y + y, 0xFFFFFFFFu);
            }
    }
    for (int b = 0; b < BAND_COUNT; ++b) {
        build_band(g, b, cart_geoms[CART_HERO].band_w, cart_geoms[CART_HERO].band_h, 2,
                   &a->band_ink[b][0], &a->band_col[b][0]);
        build_band(g, b, cart_geoms[CART_BADGE].band_w, cart_geoms[CART_BADGE].band_h, 1,
                   &a->band_ink[b][1], &a->band_col[b][1]);
        build_band(g, b, STRIP_W, STRIP_H, 2, &a->strip_ink[b], &a->strip_col[b]);
    }
    return 0;
}

/* ---- Drawing ------------------------------------------------------------------ */

void cart_draw_band(gfx *g, const cart_art *a, const theme *th, int band, int family, int badge,
                    int x, int y, int w, int inverted, int lit)
{
    int s = badge ? 1 : 0;
    const atlas_rect *ink = &a->band_ink[band][s], *col = &a->band_col[band][s];
    if (w > ink->w) w = ink->w;
    if (w <= 0) return;
    uint32_t paper = lit ? th->paper : th->tint;
    uint32_t inkc = lit ? th->label_ink : th->sec;
    uint32_t colc = lit ? th->shell[family] : th->sec;
    if (inverted) { uint32_t t = paper; paper = inkc; inkc = t; }
    gfx_rect(g, x, y, w, ink->h, paper);
    gfx_sprite_part(g, ink, 0, 0, w, ink->h, x, y, 1, inkc);
    gfx_sprite_part(g, col, 0, 0, w, col->h, x, y, 1, colc);
}

static void draw_label(gfx *g, const cart_art *a, const theme *th, int family, cart_size sz,
                       int x, int y, const cart_look *lk)
{
    const cart_geom *cg = &cart_geoms[sz];
    int band = lk->band >= 0 ? lk->band : (int)cart_defs[family].band;
    int lit_any = lk->light > 0.0 || lk->flash;
    uint32_t paper = lk->flash ? th->flash : (lit_any ? th->paper : th->tint);
    gfx_rect(g, x + cg->label_x, y + cg->label_y, cg->label_w, cg->label_h, paper);

    /* emblem: unlit in sec, then lit rows appear top to bottom */
    int es = cg->emblem_scale, ex = x + cg->emblem_x, ey = y + cg->emblem_y;
    int lit_rows = lk->flash ? EMBLEM_H : (int)floor(lk->light * EMBLEM_H + 0.5);
    if (lit_rows < EMBLEM_H) {
        gfx_sprite_part(g, &a->emb_col[family], 0, lit_rows, EMBLEM_W, EMBLEM_H - lit_rows, ex,
                        ey + lit_rows * es, es, th->sec);
        gfx_sprite_part(g, &a->emb_ink[family], 0, lit_rows, EMBLEM_W, EMBLEM_H - lit_rows, ex,
                        ey + lit_rows * es, es, th->sec);
    }
    if (lit_rows > 0) {
        gfx_sprite_part(g, &a->emb_col[family], 0, 0, EMBLEM_W, lit_rows, ex, ey, es,
                        th->shell[family]);
        gfx_sprite_part(g, &a->emb_ink[family], 0, 0, EMBLEM_W, lit_rows, ex, ey, es,
                        th->label_ink);
    }

    /* band: fills left to right while lighting */
    int bx = x + cg->band_x, by = y + cg->band_y, bw = cg->band_w;
    int badge = sz == CART_BADGE;
    if (lk->flash) {
        cart_draw_band(g, a, th, band, family, badge, bx, by, bw, 1, 1);
    } else {
        int lit_w = (int)floor(lk->light * bw + 0.5);
        if (lit_w < bw)
            cart_draw_band(g, a, th, band, family, badge, bx, by, bw, 0, 0);
        if (lit_w > 0)
            cart_draw_band(g, a, th, band, family, badge, bx, by, lit_w, 0, 1);
    }

    if (sz == CART_HERO) {
        uint32_t text = lk->flash ? th->label_ink : (lit_any ? th->label_ink : th->sec);
        gfx_pix(g, 2, x + cg->name_x, y + cg->name_y, text, cart_defs[family].name);
        /* character code on a paper plate in the middle of the band */
        const char *code = band_names[band];
        int tw = pix_measure(code, 2), pw = tw + 8;
        int px = bx + (bw - pw) / 2;
        uint32_t plate = lk->flash ? th->label_ink : (lk->light >= 1.0 ? th->paper : th->tint);
        uint32_t ptxt = lk->flash ? th->paper : (lk->light >= 1.0 ? th->label_ink : th->sec);
        gfx_rect(g, px, by, pw, cg->band_h, plate);
        gfx_pix(g, 2, px + 4, by + 2, ptxt, code);
    }
}

void cart_draw(gfx *g, const cart_art *a, const theme *th, int family, cart_size sz, int x,
               int y, const cart_look *lk)
{
    const cart_geom *cg = &cart_geoms[sz];
    uint32_t shell = th->shell[family], edge = th->shell_edge;
    if (sz != CART_GLYPH) {
        for (int i = 0; i < 4; ++i) {
            float t = lk->teeth[i];
            if (t < 0.0f) t = 0.0f;
            if (t > 1.0f) t = 1.0f;
            int len = cg->tooth_min + (int)floorf(t * (float)cg->tooth_range + 0.5f);
            int tx = x + cg->tooth_x[i], ty = y + cg->body_h - cg->edge;
            int th_ = len + cg->edge;
            gfx_rect(g, tx, ty, cg->tooth_w, th_, edge);
            gfx_rect(g, tx + cg->edge, ty, cg->tooth_w - 2 * cg->edge, th_ - cg->edge, shell);
        }
    }
    gfx_sprite(g, &a->fill[family][sz], x, y, shell);
    gfx_sprite(g, &a->edge[family][sz], x, y, edge);
    if (sz == CART_GLYPH)
        return;
    draw_label(g, a, th, family, sz, x, y, lk);
    if (lk->pip == PIP_LIT) {
        gfx_rect(g, x + cg->pip_x, y + cg->pip_y, cg->pip_s, cg->pip_s, lk->pip_color);
    } else if (lk->pip == PIP_HOLLOW) {
        gfx_rect_outline(g, x + cg->pip_x, y + cg->pip_y, cg->pip_s, cg->pip_s,
                         sz == CART_HERO ? 2 : 1, lk->pip_color);
    }
}
