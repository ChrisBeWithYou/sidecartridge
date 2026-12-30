/* How the screen is used: edge margin, whole-number scale, widest and tallest picture, cell grid.
 * No SDL here, so the rules can be unit tested. */
#include "app.h"

static int fits(int w, int h)
{
    return w >= LAYOUT_MIN_W && h >= LAYOUT_MIN_H;
}

/* What an edge margin of pct percent on each side leaves of a side, never less than the smallest
 * picture needs. */
static int inside(int size, int pct, int least)
{
    const int left = size - 2 * ((size * pct + 50) / 100);
    return left < least ? least : left;
}

void layout_compute(layout *l, int screen_w, int screen_h, int cell_override, int edge_margin)
{
    static const int cells[] = { 32, 24, 16 };
    int w = screen_w, h = screen_h;
    l->screen_w = screen_w;
    l->screen_h = screen_h;
    l->scale = 1;
    l->too_small = !fits(w, h);
    if (!l->too_small) {
        if (cell_override <= 0)
            while (fits(w / (2 * l->scale), h / (2 * l->scale)))
                l->scale *= 2;
        w = inside(w, edge_margin, LAYOUT_MIN_W);
        h = inside(h, edge_margin, LAYOUT_MIN_H);
        while (!fits(w / l->scale, h / l->scale)) /* the margin took the room for it */
            --l->scale;
        w /= l->scale;
        h /= l->scale;
        /* Rounded up, so that a screen a pixel over 16:9 is not cut for it. */
        const int widest = (h * LAYOUT_WIDE_W + LAYOUT_WIDE_H - 1) / LAYOUT_WIDE_H;
        if (w > widest)
            w = widest;
        if (h > w)
            h = w;
    }
    l->out_w = w;
    l->out_h = h;
    l->view_x = (screen_w - w * l->scale) / 2;
    l->view_y = (screen_h - h * l->scale) / 2;

    l->cell = 16;
    if (cell_override > 0) {
        l->cell = cell_override;
    } else {
        for (int i = 0; i < 3; ++i) {
            if (w / cells[i] >= LAYOUT_MIN_COLS && h / cells[i] >= LAYOUT_MIN_ROWS) {
                l->cell = cells[i];
                break;
            }
        }
    }
    l->cols = w / l->cell;
    l->rows = h / l->cell;
    l->origin_x = (w - l->cols * l->cell) / 2;
    l->origin_y = (h - l->rows * l->cell) / 2;
}
