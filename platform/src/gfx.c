/* Drawing layer: atlas, batch, primitives, text. See gfx.h. */
#include "gfx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI_F 3.14159265f

/* ---- SDL_RenderGeometry, direct or looked up at run time --------------------- */

typedef int (SDLCALL *geometry_fn)(SDL_Renderer *, SDL_Texture *, const gfx_vertex *, int,
                                   const int *, int);
static geometry_fn s_geometry;

#if SDL_VERSION_ATLEAST(2, 0, 18)
/* gfx_vertex must match SDL_Vertex exactly. */
typedef char gfx_vertex_size_check[sizeof(gfx_vertex) == sizeof(SDL_Vertex) ? 1 : -1];
static int SDLCALL geometry_direct(SDL_Renderer *r, SDL_Texture *t, const gfx_vertex *v, int nv,
                                   const int *idx, int ni)
{
    return SDL_RenderGeometry(r, t, (const SDL_Vertex *)(const void *)v, nv, idx, ni);
}
#endif

static void find_geometry(void)
{
    s_geometry = NULL;
    const char *off = SDL_getenv("SC_GFX_NO_GEOMETRY");
    if (off && *off && *off != '0')
        return;
    SDL_version v;
    SDL_GetVersion(&v);
    if (SDL_VERSIONNUM(v.major, v.minor, v.patch) < SDL_VERSIONNUM(2, 0, 18))
        return;
#if SDL_VERSION_ATLEAST(2, 0, 18)
    s_geometry = geometry_direct;
#else
    /* Built against older headers: the running library may still have it. */
    static const char *const names[] = { "libSDL2-2.0.so.0", "libSDL2.so", "SDL2.dll" };
    for (size_t i = 0; i < sizeof names / sizeof names[0] && !s_geometry; ++i) {
        void *lib = SDL_LoadObject(names[i]);
        if (!lib)
            continue;
        void *fp = SDL_LoadFunction(lib, "SDL_RenderGeometry");
        if (fp) {
            /* memcpy, because ISO C has no cast from object to function pointer */
            memcpy(&s_geometry, &fp, sizeof s_geometry);
        }
        /* The library stays loaded: it is the one this process already uses. */
    }
#endif
}

/* ---- Atlas ---------------------------------------------------------------------- */

int gfx_alloc(gfx *g, int w, int h, atlas_rect *out)
{
    if (atlas_pack(&g->pack, w, h, out) != 0) {
        fprintf(stderr, "gfx: atlas full (%dx%d requested, %d items)\n", w, h, g->pack.items);
        memset(out, 0, sizeof *out);
        return -1;
    }
    return 0;
}

static void add_pixels(gfx *g, const uint8_t *(*glyph)(int ch), int w, atlas_rect out[128])
{
    for (int c = 0; c < 128; ++c) {
        const uint8_t *rows = glyph(c);
        memset(&out[c], 0, sizeof out[c]);
        if (!rows || (c >= 'a' && c <= 'z') || c == ' ')
            continue;
        if (gfx_alloc(g, w, PIX_H, &out[c]) != 0)
            continue;
        for (int y = 0; y < PIX_H; ++y)
            for (int x = 0; x < w; ++x)
                if ((rows[y] >> (w - 1 - x)) & 1u)
                    atlas_put(&g->img, out[c].x + x, out[c].y + y, 0xFFFFFFFFu);
    }
}

static void add_fonts(gfx *g)
{
    for (int f = 0; f < FONT_COUNT; ++f) {
        for (int c = 0; c < FONT_GLYPHS; ++c) {
            const font_glyph *gl = font_glyph_get(f, FONT_FIRST + c);
            atlas_rect *r = &g->glyph[f][c];
            memset(r, 0, sizeof *r);
            if (!gl || gl->w == 0 || gl->h == 0)
                continue;
            if (gfx_alloc(g, gl->w, gl->h, r) != 0)
                continue;
            for (int y = 0; y < gl->h; ++y)
                for (int x = 0; x < gl->w; ++x) {
                    uint32_t a = font_glyph_alpha(f, gl, x, y);
                    atlas_put(&g->img, r->x + x, r->y + y, (a << 24) | 0x00FFFFFFu);
                }
        }
    }
    add_pixels(g, pix_glyph, PIX_W, g->pix);
    add_pixels(g, wide_glyph, WIDE_W, g->wide);
}

int gfx_init(gfx *g, SDL_Renderer *ren)
{
    memset(g, 0, sizeof *g);
    g->ren = ren;
    g->img.w = g->img.h = GFX_ATLAS_SIZE;
    g->img.px = (uint32_t *)calloc((size_t)GFX_ATLAS_SIZE * GFX_ATLAS_SIZE, sizeof(uint32_t));
    if (!g->img.px) {
        fprintf(stderr, "gfx: out of memory for the atlas\n");
        return -1;
    }
    atlas_packer_init(&g->pack, GFX_ATLAS_SIZE, GFX_ATLAS_SIZE, 1);
    /* 4x4 white block; its centre texel is used for solid shapes */
    gfx_alloc(g, 4, 4, &g->white);
    atlas_fill(&g->img, g->white.x, g->white.y, 4, 4, 0xFFFFFFFFu);
    add_fonts(g);

    find_geometry();
    g->geometry = s_geometry != NULL;
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    printf("gfx: draw path %s\n", gfx_path_name(g));
    return 0;
}

int gfx_upload(gfx *g)
{
    if (g->tex)
        SDL_DestroyTexture(g->tex);
    g->tex = SDL_CreateTexture(g->ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC,
                               g->img.w, g->img.h);
    if (!g->tex) {
        fprintf(stderr, "gfx: cannot create the atlas texture: %s\n", SDL_GetError());
        return -1;
    }
    SDL_UpdateTexture(g->tex, NULL, g->img.px, g->img.w * (int)sizeof(uint32_t));
    SDL_SetTextureBlendMode(g->tex, SDL_BLENDMODE_BLEND);
    printf("gfx: atlas %dx%d, %d items, %.0f%% of the area used\n", g->img.w, g->img.h,
           g->pack.items, 100.0 * g->pack.used_px / ((double)g->img.w * g->img.h));
    return 0;
}

void gfx_destroy(gfx *g)
{
    if (g->tex)
        SDL_DestroyTexture(g->tex);
    g->tex = NULL;
    free(g->img.px);
    g->img.px = NULL;
}

const char *gfx_path_name(const gfx *g)
{
    return g->geometry ? "batched geometry" : "fallback (rectangles and copies)";
}

/* ---- Batch ---------------------------------------------------------------------- */

static SDL_Color to_color(uint32_t argb)
{
    SDL_Color c;
    c.r = (Uint8)(argb >> 16);
    c.g = (Uint8)(argb >> 8);
    c.b = (Uint8)argb;
    c.a = (Uint8)(argb >> 24);
    return c;
}

void gfx_flush(gfx *g)
{
    if (g->ni == 0) {
        g->nv = 0;
        return;
    }
    s_geometry(g->ren, g->tex, g->v, g->nv, g->idx, g->ni);
    g->cur.draw_calls++;
    g->nv = g->ni = 0;
}

static int reserve(gfx *g, int nv, int ni)
{
    if (nv > GFX_MAX_VERTS || ni > GFX_MAX_INDEX)
        return 0;
    if (g->nv + nv > GFX_MAX_VERTS || g->ni + ni > GFX_MAX_INDEX)
        gfx_flush(g);
    return 1;
}

static void put_vert(gfx *g, float x, float y, SDL_Color c, float u, float v)
{
    gfx_vertex *p = &g->v[g->nv++];
    p->x = x;
    p->y = y;
    p->color = c;
    p->u = u;
    p->v = v;
}

void gfx_begin(gfx *g)
{
    memset(&g->cur, 0, sizeof g->cur);
    g->nv = g->ni = 0;
}

void gfx_end(gfx *g)
{
    if (g->geometry)
        gfx_flush(g);
    g->last = g->cur;
}

void gfx_clear(gfx *g, uint32_t argb)
{
    if (g->geometry)
        gfx_flush(g);
    SDL_Color c = to_color(argb);
    SDL_SetRenderDrawColor(g->ren, c.r, c.g, c.b, 255);
    SDL_RenderClear(g->ren);
    g->cur.draw_calls++;
}

void gfx_clip(gfx *g, const SDL_Rect *r)
{
    if (g->geometry)
        gfx_flush(g);
    if (r) {
        g->clip = *r;
        g->clip_on = 1;
        SDL_RenderSetClipRect(g->ren, &g->clip);
    } else {
        g->clip_on = 0;
        SDL_RenderSetClipRect(g->ren, NULL);
    }
}

/* Axis-aligned textured quad: the one primitive behind rects, sprites and glyphs. */
static void quad(gfx *g, float x, float y, float w, float h, const atlas_rect *src, int sx,
                 int sy, int sw, int sh, uint32_t argb)
{
    if (w <= 0.0f || h <= 0.0f || (argb >> 24) == 0)
        return;
    g->cur.quads++;
    if (g->geometry) {
        if (!reserve(g, 4, 6))
            return;
        SDL_Color c = to_color(argb);
        float iw = 1.0f / (float)g->img.w, ih = 1.0f / (float)g->img.h;
        float u0, v0, u1, v1;
        if (src) {
            u0 = (float)(src->x + sx) * iw;
            v0 = (float)(src->y + sy) * ih;
            u1 = (float)(src->x + sx + sw) * iw;
            v1 = (float)(src->y + sy + sh) * ih;
        } else { /* solid: the white block's centre */
            u0 = u1 = ((float)g->white.x + 2.0f) * iw;
            v0 = v1 = ((float)g->white.y + 2.0f) * ih;
        }
        int b = g->nv;
        put_vert(g, x, y, c, u0, v0);
        put_vert(g, x + w, y, c, u1, v0);
        put_vert(g, x + w, y + h, c, u1, v1);
        put_vert(g, x, y + h, c, u0, v1);
        int *ix = &g->idx[g->ni];
        ix[0] = b; ix[1] = b + 1; ix[2] = b + 2;
        ix[3] = b; ix[4] = b + 2; ix[5] = b + 3;
        g->ni += 6;
        return;
    }
    SDL_Color c = to_color(argb);
    SDL_Rect dst = { (int)floorf(x + 0.5f), (int)floorf(y + 0.5f), (int)(w + 0.5f),
                     (int)(h + 0.5f) };
    if (!src) {
        SDL_SetRenderDrawColor(g->ren, c.r, c.g, c.b, c.a);
        SDL_RenderFillRect(g->ren, &dst);
    } else {
        SDL_Rect s = { src->x + sx, src->y + sy, sw, sh };
        SDL_SetTextureColorMod(g->tex, c.r, c.g, c.b);
        SDL_SetTextureAlphaMod(g->tex, c.a);
        SDL_RenderCopy(g->ren, g->tex, &s, &dst);
    }
    g->cur.draw_calls++;
}

/* Fallback for convex polygons: horizontal spans, one fill call per polygon. */
static void poly_spans(gfx *g, const float *pts, int n, SDL_Color c)
{
    float miny = pts[1], maxy = pts[1];
    for (int i = 1; i < n; ++i) {
        if (pts[2 * i + 1] < miny) miny = pts[2 * i + 1];
        if (pts[2 * i + 1] > maxy) maxy = pts[2 * i + 1];
    }
    static SDL_Rect spans[1024];
    int ns = 0;
    int y0 = (int)floorf(miny), y1 = (int)ceilf(maxy);
    for (int y = y0; y < y1 && ns < 1024; ++y) {
        float sy = (float)y + 0.5f, xl = 1e9f, xr = -1e9f;
        for (int i = 0, j = n - 1; i < n; j = i++) {
            float ax = pts[2 * j], ay = pts[2 * j + 1], bx = pts[2 * i], by = pts[2 * i + 1];
            if ((ay <= sy && by > sy) || (by <= sy && ay > sy)) {
                float xc = ax + (sy - ay) * (bx - ax) / (by - ay);
                if (xc < xl) xl = xc;
                if (xc > xr) xr = xc;
            }
        }
        int a = (int)floorf(xl + 0.5f), b = (int)floorf(xr + 0.5f);
        if (b > a) {
            spans[ns].x = a;
            spans[ns].y = y;
            spans[ns].w = b - a;
            spans[ns].h = 1;
            ++ns;
        }
    }
    if (ns) {
        SDL_SetRenderDrawColor(g->ren, c.r, c.g, c.b, c.a);
        SDL_RenderFillRects(g->ren, spans, ns);
        g->cur.draw_calls++;
    }
}

void gfx_poly(gfx *g, const float *pts, int n, uint32_t argb)
{
    if (n < 3 || n > 64 || (argb >> 24) == 0)
        return;
    g->cur.tris += (uint32_t)(n - 2);
    SDL_Color c = to_color(argb);
    if (!g->geometry) {
        poly_spans(g, pts, n, c);
        return;
    }
    if (!reserve(g, n, 3 * (n - 2)))
        return;
    float u = ((float)g->white.x + 2.0f) / (float)g->img.w;
    float v = ((float)g->white.y + 2.0f) / (float)g->img.h;
    int b = g->nv;
    for (int i = 0; i < n; ++i)
        put_vert(g, pts[2 * i], pts[2 * i + 1], c, u, v);
    for (int i = 1; i + 1 < n; ++i) {
        g->idx[g->ni++] = b;
        g->idx[g->ni++] = b + i;
        g->idx[g->ni++] = b + i + 1;
    }
}

void gfx_tri(gfx *g, float x0, float y0, float x1, float y1, float x2, float y2, uint32_t argb)
{
    float p[6] = { x0, y0, x1, y1, x2, y2 };
    gfx_poly(g, p, 3, argb);
}

void gfx_line(gfx *g, float x0, float y0, float x1, float y1, float thick, uint32_t argb)
{
    float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
    if (len < 1e-4f)
        return;
    float nx = -dy / len * thick * 0.5f, ny = dx / len * thick * 0.5f;
    float p[8] = { x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny };
    gfx_poly(g, p, 4, argb);
}

static int solid(gfx *g, const float *pts, int n, SDL_Color c)
{
    float u = ((float)g->white.x + 2.0f) / (float)g->img.w;
    float v = ((float)g->white.y + 2.0f) / (float)g->img.h;
    int b = g->nv;
    for (int i = 0; i < n; ++i)
        put_vert(g, pts[2 * i], pts[2 * i + 1], c, u, v);
    return b;
}

void gfx_fan(gfx *g, float cx, float cy, const float *pts, int n, uint32_t argb)
{
    const float mid[2] = { cx, cy };
    if (n < 3 || (argb >> 24) == 0)
        return;
    if (!g->geometry) {
        for (int i = 0, j = n - 1; i < n; j = i++)
            gfx_tri(g, cx, cy, pts[2 * j], pts[2 * j + 1], pts[2 * i], pts[2 * i + 1], argb);
        return;
    }
    if (!reserve(g, n + 1, 3 * n))
        return;
    g->cur.tris += (uint32_t)n;
    int b = solid(g, pts, n, to_color(argb)), c = solid(g, mid, 1, to_color(argb));
    for (int i = 0, j = n - 1; i < n; j = i++) {
        g->idx[g->ni++] = c;
        g->idx[g->ni++] = b + j;
        g->idx[g->ni++] = b + i;
    }
}

void gfx_band(gfx *g, const float *outer, const float *inner, int n, uint32_t argb)
{
    if (n < 3 || (argb >> 24) == 0)
        return;
    if (!g->geometry) {
        for (int i = 0, j = n - 1; i < n; j = i++) {
            const float q[8] = { outer[2 * j], outer[2 * j + 1], outer[2 * i], outer[2 * i + 1],
                                 inner[2 * i], inner[2 * i + 1], inner[2 * j], inner[2 * j + 1] };
            gfx_poly(g, q, 4, argb);
        }
        return;
    }
    if (!reserve(g, 2 * n, 6 * n))
        return;
    g->cur.tris += 2u * (uint32_t)n;
    int a = solid(g, outer, n, to_color(argb)), b = solid(g, inner, n, to_color(argb));
    for (int i = 0, j = n - 1; i < n; j = i++) {
        const int q[6] = { a + j, a + i, b + i, a + j, b + i, b + j };
        for (int k = 0; k < 6; ++k)
            g->idx[g->ni++] = q[k];
    }
}

/* Fallback for a blended strip: three flat ones side by side. */
static void shade_flat(gfx *g, const float *a, const float *b, int n, int closed, uint32_t ca,
                       uint32_t cb)
{
    enum { STEPS = 3 };
    for (int s = 0; s < STEPS; ++s) {
        const float u0 = (float)s / (float)STEPS, u1 = (float)(s + 1) / (float)STEPS;
        uint32_t c = 0;
        for (int sh = 0; sh <= 24; sh += 8) {
            float x = (float)((ca >> sh) & 255u), y = (float)((cb >> sh) & 255u);
            c |= (uint32_t)(x + (y - x) * 0.5f * (u0 + u1) + 0.5f) << sh;
        }
        for (int i = closed ? 0 : 1, j = closed ? n - 1 : 0; i < n; j = i++) {
            float q[8];
            for (int k = 0; k < 2; ++k) {
                const float p0 = a[2 * j + k], p1 = a[2 * i + k];
                const float d0 = b[2 * j + k] - p0, d1 = b[2 * i + k] - p1;
                q[k] = p0 + d0 * u0;
                q[2 + k] = p1 + d1 * u0;
                q[4 + k] = p1 + d1 * u1;
                q[6 + k] = p0 + d0 * u1;
            }
            gfx_poly(g, q, 4, c);
        }
    }
}

void gfx_shade(gfx *g, const float *a, const float *b, int n, int closed, uint32_t ca,
               uint32_t cb)
{
    if (n < 2 || ((ca | cb) >> 24) == 0)
        return;
    if (!g->geometry) {
        shade_flat(g, a, b, n, closed, ca, cb);
        return;
    }
    const int strips = closed ? n : n - 1;
    if (!reserve(g, 2 * n, 6 * strips))
        return;
    g->cur.tris += 2u * (uint32_t)strips;
    const int p = solid(g, a, n, to_color(ca)), q = solid(g, b, n, to_color(cb));
    for (int i = closed ? 0 : 1, j = closed ? n - 1 : 0; i < n; j = i++) {
        const int t[6] = { p + j, p + i, q + i, p + j, q + i, q + j };
        for (int k = 0; k < 6; ++k)
            g->idx[g->ni++] = t[k];
    }
}

void gfx_disc(gfx *g, float cx, float cy, float r, int segs, uint32_t argb)
{
    float p[128];
    if (segs < 3) segs = 3;
    if (segs > 64) segs = 64;
    for (int i = 0; i < segs; ++i) {
        float a = 2.0f * PI_F * (float)i / (float)segs;
        p[2 * i] = cx + r * cosf(a);
        p[2 * i + 1] = cy + r * sinf(a);
    }
    gfx_poly(g, p, segs, argb);
}

void gfx_ring(gfx *g, float cx, float cy, float r_in, float r_out, int segs, uint32_t argb)
{
    if (segs < 3) segs = 3;
    float pc = cosf(0.0f), ps = sinf(0.0f);
    for (int i = 1; i <= segs; ++i) {
        float a = 2.0f * PI_F * (float)i / (float)segs;
        float c = cosf(a), s = sinf(a);
        float q[8] = { cx + r_in * pc, cy + r_in * ps, cx + r_out * pc, cy + r_out * ps,
                       cx + r_out * c, cy + r_out * s, cx + r_in * c,  cy + r_in * s };
        gfx_poly(g, q, 4, argb);
        pc = c;
        ps = s;
    }
}

void gfx_rect(gfx *g, int x, int y, int w, int h, uint32_t argb)
{
    quad(g, (float)x, (float)y, (float)w, (float)h, NULL, 0, 0, 0, 0, argb);
}

void gfx_rect_outline(gfx *g, int x, int y, int w, int h, int t, uint32_t argb)
{
    if (w <= 2 * t || h <= 2 * t) {
        gfx_rect(g, x, y, w, h, argb);
        return;
    }
    gfx_rect(g, x, y, w, t, argb);
    gfx_rect(g, x, y + h - t, w, t, argb);
    gfx_rect(g, x, y + t, t, h - 2 * t, argb);
    gfx_rect(g, x + w - t, y + t, t, h - 2 * t, argb);
}

void gfx_sprite(gfx *g, const atlas_rect *r, int x, int y, uint32_t argb)
{
    if (r->w > 0)
        quad(g, (float)x, (float)y, (float)r->w, (float)r->h, r, 0, 0, r->w, r->h, argb);
}

void gfx_sprite_part(gfx *g, const atlas_rect *r, int sx, int sy, int sw, int sh, int x, int y,
                     int scale, uint32_t argb)
{
    if (r->w <= 0 || sw <= 0 || sh <= 0)
        return;
    if (sx < 0) { sw += sx; sx = 0; }
    if (sy < 0) { sh += sy; sy = 0; }
    if (sx + sw > r->w) sw = r->w - sx;
    if (sy + sh > r->h) sh = r->h - sy;
    if (sw <= 0 || sh <= 0)
        return;
    quad(g, (float)x, (float)y, (float)(sw * scale), (float)(sh * scale), r, sx, sy, sw, sh,
         argb);
}

/* ---- Text ----------------------------------------------------------------------- */

int gfx_text(gfx *g, int face, int x, int y, uint32_t argb, const char *s)
{
    if (face < 0 || face >= FONT_COUNT || !s)
        return 0;
    int pen = x, base = y + font_faces[face].baseline;
    for (; *s; ++s) {
        int ch = (unsigned char)*s;
        const font_glyph *gl = font_glyph_get(face, ch);
        if (!gl)
            continue;
        if (gl->w)
            gfx_sprite(g, &g->glyph[face][ch - FONT_FIRST], pen + gl->x, base + gl->y, argb);
        pen += gl->adv;
    }
    return pen - x;
}

int gfx_text_right(gfx *g, int face, int right, int y, uint32_t argb, const char *s)
{
    return gfx_text(g, face, right - font_measure(face, s), y, argb, s);
}

int gfx_text_center(gfx *g, int face, int cx, int y, uint32_t argb, const char *s)
{
    return gfx_text(g, face, cx - font_measure(face, s) / 2, y, argb, s);
}

static int pixels(gfx *g, const atlas_rect *glyph, int w, int cell, int space, int scale, int x,
                  int y, uint32_t argb, const char *s)
{
    if (!s || scale <= 0)
        return 0;
    int pen = x;
    for (; *s; ++s) {
        int ch = (unsigned char)*s;
        if (ch >= 'a' && ch <= 'z')
            ch -= 'a' - 'A';
        if (ch < 128 && glyph[ch].w)
            gfx_sprite_part(g, &glyph[ch], 0, 0, w, PIX_H, pen, y, scale, argb);
        pen += (ch == ' ' ? space : cell) * scale;
    }
    return pen > x ? pen - x - (cell - w) * scale : 0;
}

int gfx_pix(gfx *g, int scale, int x, int y, uint32_t argb, const char *s)
{
    return pixels(g, g->pix, PIX_W, PIX_CELL, PIX_CELL, scale, x, y, argb, s);
}

int gfx_wide(gfx *g, int scale, int x, int y, uint32_t argb, const char *s)
{
    return pixels(g, g->wide, WIDE_W, WIDE_CELL, WIDE_SPACE, scale, x, y, argb, s);
}
