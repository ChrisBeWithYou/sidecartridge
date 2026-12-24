/* Shelf packer and CPU raster helpers for the atlas. No SDL. */
#include "atlas.h"

#include <math.h>
#include <string.h>

void atlas_packer_init(atlas_packer *p, int w, int h, int pad)
{
    memset(p, 0, sizeof *p);
    p->w = w;
    p->h = h;
    p->pad = pad < 0 ? 0 : pad;
}

int atlas_pack(atlas_packer *p, int w, int h, atlas_rect *out)
{
    if (w <= 0 || h <= 0 || w + p->pad > p->w)
        return -1;
    int pw = w + p->pad, ph = h + p->pad;
    if (p->cursor_x + pw > p->w) { /* next shelf */
        p->shelf_y += p->shelf_h;
        p->shelf_h = 0;
        p->cursor_x = 0;
    }
    if (p->shelf_y + ph > p->h)
        return -1;
    out->x = p->cursor_x;
    out->y = p->shelf_y;
    out->w = w;
    out->h = h;
    p->cursor_x += pw;
    if (ph > p->shelf_h)
        p->shelf_h = ph;
    p->used_px += w * h;
    p->items++;
    return 0;
}

void atlas_put(atlas_image *im, int x, int y, uint32_t argb)
{
    if (x >= 0 && y >= 0 && x < im->w && y < im->h)
        im->px[(size_t)y * (size_t)im->w + (size_t)x] = argb;
}

uint32_t atlas_get(const atlas_image *im, int x, int y)
{
    if (x >= 0 && y >= 0 && x < im->w && y < im->h)
        return im->px[(size_t)y * (size_t)im->w + (size_t)x];
    return 0;
}

void atlas_fill(atlas_image *im, int x, int y, int w, int h, uint32_t argb)
{
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i)
            atlas_put(im, x + i, y + j, argb);
}

int atlas_point_in_poly(const float *pts, int n, float x, float y)
{
    int inside = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
        float xi = pts[2 * i], yi = pts[2 * i + 1];
        float xj = pts[2 * j], yj = pts[2 * j + 1];
        if ((yi > y) != (yj > y)) {
            float xc = xj + (y - yj) * (xi - xj) / (yi - yj);
            if (x < xc)
                inside = !inside;
        }
    }
    return inside;
}

void atlas_poly_mask(atlas_image *im, int dx, int dy, int w, int h, const float *pts, int n)
{
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (atlas_point_in_poly(pts, n, (float)x + 0.5f, (float)y + 0.5f))
                atlas_put(im, dx + x, dy + y, 0xFFFFFFFFu);
}

void atlas_poly_edge(atlas_image *im, int dx, int dy, int w, int h, const float *pts, int n,
                     float edge)
{
    int r = (int)ceilf(edge);
    float e2 = edge * edge;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (!atlas_point_in_poly(pts, n, (float)x + 0.5f, (float)y + 0.5f))
                continue;
            int is_edge = 0;
            for (int j = -r; j <= r && !is_edge; ++j) {
                for (int i = -r; i <= r && !is_edge; ++i) {
                    if ((float)(i * i + j * j) > e2)
                        continue;
                    int qx = x + i, qy = y + j;
                    if (qx < 0 || qy < 0 || qx >= w || qy >= h ||
                        !atlas_point_in_poly(pts, n, (float)qx + 0.5f, (float)qy + 0.5f))
                        is_edge = 1;
                }
            }
            if (is_edge)
                atlas_put(im, dx + x, dy + y, 0xFFFFFFFFu);
        }
    }
}
