/* Texture atlas building on the CPU: a shelf packer and a small RGBA image with
 * the raster helpers the build-time-style sprites need. No SDL, unit tested. */
#ifndef SC_ATLAS_H
#define SC_ATLAS_H

#include <stdint.h>

typedef struct atlas_rect { int x, y, w, h; } atlas_rect;

/* Shelf packer: fills rows left to right; a new shelf opens below when an item
 * does not fit. Every item keeps `pad` empty pixels to its right and below, so
 * nearest sampling never picks up a neighbour. */
typedef struct atlas_packer {
    int w, h, pad;
    int shelf_y, shelf_h, cursor_x;
    int used_px;  /* sum of item areas, for the fill report */
    int items;
} atlas_packer;

void atlas_packer_init(atlas_packer *p, int w, int h, int pad);
/* Returns 0 and the placement, or -1 when the item does not fit any more. */
int  atlas_pack(atlas_packer *p, int w, int h, atlas_rect *out);

/* 32-bit image, pixels as 0xAARRGGBB in native byte order. */
typedef struct atlas_image {
    int w, h;
    uint32_t *px;
} atlas_image;

void atlas_put(atlas_image *im, int x, int y, uint32_t argb);
uint32_t atlas_get(const atlas_image *im, int x, int y);
void atlas_fill(atlas_image *im, int x, int y, int w, int h, uint32_t argb);

/* Polygon masks. pts are n (x, y) pairs in pixel units; a pixel is inside when
 * its centre is inside the polygon (even-odd rule), so concave shapes work. */
int  atlas_point_in_poly(const float *pts, int n, float x, float y);
/* Writes white (alpha 255) where the polygon covers a w x h box at (dx, dy). */
void atlas_poly_mask(atlas_image *im, int dx, int dy, int w, int h, const float *pts, int n);
/* Writes white where a pixel is inside the polygon and lies within `edge` pixels
 * (Euclidean, measured centre to centre) of a pixel outside it. Outside the box
 * counts as outside. Used for the outline layer of a shape. */
void atlas_poly_edge(atlas_image *im, int dx, int dy, int w, int h, const float *pts, int n,
                     float edge);

#endif /* SC_ATLAS_H */
