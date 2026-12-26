/* Drawing layer on top of SDL_Renderer.
 *
 * Everything is drawn from one texture atlas: solid shapes use a white texel,
 * glyphs and sprites are white or coloured masks tinted per vertex. Draws are
 * collected into one vertex batch and submitted with SDL_RenderGeometry, so a
 * whole screen is usually one or two draw calls.
 *
 * SDL_RenderGeometry appeared in SDL 2.0.18. The handheld build compiles against
 * older headers, so the function is looked up at run time there; the firmware's
 * SDL is newer and has it. Without it (or with SC_GFX_NO_GEOMETRY=1 in the
 * environment) every primitive falls back to plain SDL rectangle and copy calls:
 * same picture, many more draw calls.
 *
 * Colours are 0xAARRGGBB (see theme.h). Coordinates are picture pixels (layout in app.h). */
#ifndef SC_GFX_H
#define SC_GFX_H

#include "atlas.h"
#include "font.h"

#include <SDL.h>

#define GFX_ATLAS_SIZE 1024
#define GFX_MAX_VERTS  12288
#define GFX_MAX_INDEX  18432

typedef struct gfx_vertex {
    float     x, y;
    SDL_Color color;
    float     u, v;
} gfx_vertex; /* same layout as SDL_Vertex */

typedef struct gfx_stats {
    uint32_t draw_calls; /* SDL submissions this frame */
    uint32_t quads;      /* rectangles, sprites and glyphs */
    uint32_t tris;       /* triangles from polygons, lines and rings */
} gfx_stats;

typedef struct gfx {
    SDL_Renderer *ren;
    SDL_Texture  *tex;
    atlas_image   img;    /* CPU copy, kept for re-upload after a device reset */
    atlas_packer  pack;
    atlas_rect    white;
    atlas_rect    glyph[FONT_COUNT][FONT_GLYPHS];
    atlas_rect    pix[128], wide[128];
    int           geometry;  /* 1 = batched SDL_RenderGeometry path */
    int           clip_on;
    SDL_Rect      clip;

    gfx_vertex    v[GFX_MAX_VERTS];
    int           idx[GFX_MAX_INDEX];
    int           nv, ni;

    gfx_stats     cur, last;
} gfx;

/* Creates the atlas image, packs the fonts into it and picks the draw path.
 * Other modules add their sprites with gfx_alloc before gfx_upload. */
int  gfx_init(gfx *g, SDL_Renderer *ren);
void gfx_destroy(gfx *g);
/* Reserves a w x h area of the atlas image. Returns 0 and the rectangle. */
int  gfx_alloc(gfx *g, int w, int h, atlas_rect *out);
/* Creates (or re-creates after a device reset) the GPU texture from the image. */
int  gfx_upload(gfx *g);
const char *gfx_path_name(const gfx *g);

/* Frame. gfx_end submits what is left and records the frame's counts. */
void gfx_begin(gfx *g);
void gfx_end(gfx *g);
void gfx_flush(gfx *g);
void gfx_clear(gfx *g, uint32_t argb);
/* Clip to a rectangle (NULL = no clip). Flushes the batch. */
void gfx_clip(gfx *g, const SDL_Rect *r);

/* Shapes. */
void gfx_rect(gfx *g, int x, int y, int w, int h, uint32_t argb);
void gfx_rect_outline(gfx *g, int x, int y, int w, int h, int t, uint32_t argb);
void gfx_tri(gfx *g, float x0, float y0, float x1, float y1, float x2, float y2,
             uint32_t argb);
/* Convex polygon, pts = n (x, y) pairs, n <= 64. */
void gfx_poly(gfx *g, const float *pts, int n, uint32_t argb);
void gfx_line(gfx *g, float x0, float y0, float x1, float y1, float thick, uint32_t argb);
/* A closed outline of n points filled as a fan from (cx, cy), which must see every edge:
 * waves and stars, not only convex shapes. */
void gfx_fan(gfx *g, float cx, float cy, const float *pts, int n, uint32_t argb);
/* The band between two closed outlines of n points each. */
void gfx_band(gfx *g, const float *outer, const float *inner, int n, uint32_t argb);
/* The strip between two lines of n points each, blending from colour ca along a to cb along b.
 * closed: the lines are outlines, joined at their ends. */
void gfx_shade(gfx *g, const float *a, const float *b, int n, int closed, uint32_t ca,
               uint32_t cb);
void gfx_disc(gfx *g, float cx, float cy, float r, int segs, uint32_t argb);
void gfx_ring(gfx *g, float cx, float cy, float r_in, float r_out, int segs, uint32_t argb);

/* Sprites from the atlas: whole, or a sub-rectangle at an integer scale. */
void gfx_sprite(gfx *g, const atlas_rect *r, int x, int y, uint32_t argb);
void gfx_sprite_part(gfx *g, const atlas_rect *r, int sx, int sy, int sw, int sh, int x,
                     int y, int scale, uint32_t argb);

/* Text. y is the top of the line box; returns the width drawn. */
int  gfx_text(gfx *g, int face, int x, int y, uint32_t argb, const char *s);
int  gfx_text_right(gfx *g, int face, int right, int y, uint32_t argb, const char *s);
int  gfx_text_center(gfx *g, int face, int cx, int y, uint32_t argb, const char *s);
/* PIX pixel face at an integer scale (2 or 4); y is the top of the glyphs. */
int  gfx_pix(gfx *g, int scale, int x, int y, uint32_t argb, const char *s);

/* The same in the WIDE face. */
int  gfx_wide(gfx *g, int scale, int x, int y, uint32_t argb, const char *s);

#endif /* SC_GFX_H */
