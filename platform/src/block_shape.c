/* Block material geometry. See block_shape.h. No SDL. */
#include "block_shape.h"

#include <math.h>

#define PLATE_DEPTH 3 /* cells between a shape's edge and its raised plate */
#define CORE_DEPTH  3 /* cells between a petal's edge and its light core */
#define CORE_WIDE   0.42f
#define MAX_RUNS    40

static int snap(float v, int cell)
{
    return (int)floorf(v / (float)cell + 0.5f) * cell;
}

void block_cover(const float *pts, int n, int cell, block_rows *out)
{
    out->cell = cell;
    out->n = 0;
    out->y0 = 0;
    if (n < 3 || cell < 1)
        return;
    float lo = pts[1], hi = pts[1];
    for (int i = 1; i < n; ++i) {
        if (pts[2 * i + 1] < lo) lo = pts[2 * i + 1];
        if (pts[2 * i + 1] > hi) hi = pts[2 * i + 1];
    }
    for (int y = snap(lo, cell); y < snap(hi, cell) && out->n < BLOCK_MAX_ROWS; y += cell) {
        float sy = (float)y + 0.5f * (float)cell, xl = 1e9f, xr = -1e9f;
        for (int i = 0, j = n - 1; i < n; j = i++) {
            float ax = pts[2 * j], ay = pts[2 * j + 1], bx = pts[2 * i], by = pts[2 * i + 1];
            if ((ay <= sy && by > sy) || (by <= sy && ay > sy)) {
                float x = ax + (sy - ay) * (bx - ax) / (by - ay);
                if (x < xl) xl = x;
                if (x > xr) xr = x;
            }
        }
        int a = xr >= xl ? snap(xl, cell) : 0, b = xr >= xl ? snap(xr, cell) : 0;
        if (b <= a) {
            if (out->n == 0)
                continue; /* the shape has not begun yet */
            break;
        }
        if (out->n == 0)
            out->y0 = y;
        out->a[out->n] = a;
        out->b[out->n] = b;
        out->n++;
    }
}

static int covered(const block_rows *r, int row, int x)
{
    return row >= 0 && row < r->n && x >= r->a[row] && x < r->b[row];
}

/* Cells between this one and the shape's edge, up or down, counted to `most`. */
static int depth_y(const block_rows *r, int row, int x, int dir, int most)
{
    int d = 0;
    while (d < most && covered(r, row + dir * (d + 1), x))
        ++d;
    return d;
}

static int cell_shade(const block_rows *r, const block_style *st, int row, int x)
{
    const int most = PLATE_DEPTH + 1, c = r->cell;
    int left = (x - r->a[row]) / c, right = (r->b[row] - c - x) / c;
    int up = depth_y(r, row, x, -1, most), down = depth_y(r, row, x, 1, most);
    int d = left < right ? left : right;
    if (up < d) d = up;
    if (down < d) d = down;
    int lit = left == d || up == d, shaded = right == d || down == d;
    int edge = lit == shaded ? SHADE_MID : lit ? SHADE_LIGHT : SHADE_DARK;

    if (st->tiers >= 2 && d == 0)
        return edge;
    if (st->axis) {
        float ax = st->tx - st->bx, ay = st->ty - st->by, len2 = ax * ax + ay * ay;
        float px = (float)x + 0.5f * (float)c - st->bx;
        float py = (float)(r->y0 + row * c) + 0.5f * (float)c - st->by;
        if (d < CORE_DEPTH || len2 <= 0.0f || st->reach <= 0.0f)
            return SHADE_MID;
        /* along and across the axis, as parts of its length: the core ends in a dome */
        float t = (px * ax + py * ay) / len2 / st->reach;
        float w = (px * ay - py * ax) / len2 / CORE_WIDE;
        return t * t + w * w < 1.0f ? SHADE_LIGHT : SHADE_MID;
    }
    if (st->tiers >= 3 && d == PLATE_DEPTH)
        return edge;
    return SHADE_MID;
}

int block_fill(const block_rows *r, const block_style *st, block_rect *out, int max)
{
    int count = 0, prev[MAX_RUNS], nprev = 0; /* rectangles that end at the row above */

    /* the notch: two cells deep, in the first row wide enough to keep both shoulders */
    int notch_row = -1, na = 0, nb = 0, widest = 0;
    for (int i = 0; i < r->n; ++i)
        if (r->b[i] - r->a[i] > widest)
            widest = r->b[i] - r->a[i];
    if (st->notch > 0.0f) {
        int w = snap(st->notch * (float)widest, r->cell);
        if (w < r->cell) w = r->cell;
        for (int i = 0; i + 1 < r->n && notch_row < 0; ++i)
            if (r->b[i] - r->a[i] >= w + 4 * r->cell) {
                notch_row = i;
                na = r->a[i] + ((r->b[i] - r->a[i] - w) / 2 / r->cell) * r->cell;
                nb = na + w;
            }
    }

    for (int row = 0; row < r->n; ++row) {
        int y = r->y0 + row * r->cell, cur[MAX_RUNS], ncur = 0;
        int cut = notch_row >= 0 && (row == notch_row || row == notch_row + 1);
        for (int x = r->a[row]; x < r->b[row];) {
            if (cut && x >= na && x < nb) {
                x = nb;
                continue;
            }
            int shade = cell_shade(r, st, row, x), x1 = x + r->cell;
            while (x1 < r->b[row] && !(cut && x1 >= na && x1 < nb) &&
                   cell_shade(r, st, row, x1) == shade)
                x1 += r->cell;
            shade += st->step;
            if (shade > SHADE_LIGHT) shade = SHADE_LIGHT;
            int k = -1;
            for (int i = 0; i < nprev && k < 0; ++i) {
                const block_rect *q = &out[prev[i]];
                if (q->x == x && q->w == x1 - x && q->shade == shade)
                    k = prev[i];
            }
            if (k >= 0) {
                out[k].h = (int16_t)(out[k].h + r->cell);
            } else if (count < max) {
                k = count++;
                out[k].x = (int16_t)x;
                out[k].y = (int16_t)y;
                out[k].w = (int16_t)(x1 - x);
                out[k].h = (int16_t)r->cell;
                out[k].shade = (uint8_t)shade;
            }
            if (k >= 0 && ncur < MAX_RUNS)
                cur[ncur++] = k;
            x = x1;
        }
        for (int i = 0; i < ncur; ++i)
            prev[i] = cur[i];
        nprev = ncur;
    }
    return count;
}

static int put(block_rect *out, int count, int max, int x, int y, int w, int h)
{
    if (count > 0 && w > 0) { /* continue the rectangle above when it lines up */
        for (int k = count - 1; k >= 0 && k >= count - 2; --k)
            if (out[k].x == x && out[k].w == w && out[k].y + out[k].h == y) {
                out[k].h = (int16_t)(out[k].h + h);
                return count;
            }
    }
    if (w <= 0 || count >= max)
        return count;
    out[count].x = (int16_t)x;
    out[count].y = (int16_t)y;
    out[count].w = (int16_t)w;
    out[count].h = (int16_t)h;
    out[count].shade = SHADE_MID;
    return count + 1;
}

int block_edge(const block_rows *r, block_rect *out, int max)
{
    int count = 0;
    const int c = r->cell;
    for (int i = 0; i < r->n; ++i) {
        int y = r->y0 + i * c, a = r->a[i], b = r->b[i];
        /* inside: a cell in from both ends and covered above and below */
        int ia = a + c, ib = b - c;
        if (i == 0 || i == r->n - 1) {
            ia = ib = b;
        } else {
            for (int k = i - 1; k <= i + 1; k += 2) {
                if (r->a[k] > ia) ia = r->a[k];
                if (r->b[k] < ib) ib = r->b[k];
            }
        }
        if (ib <= ia) {
            count = put(out, count, max, a, y, b - a, c);
        } else {
            count = put(out, count, max, a, y, ia - a, c);
            count = put(out, count, max, ib, y, b - ib, c);
        }
    }
    return count;
}

int block_grow(const block_rows *r, int px, block_rect *out, int max)
{
    int count = 0;
    /* Each row takes the widest of itself and its neighbours, so the grown rows do not
     * overlap; the first and last rows get one more row of px outside them. */
    for (int i = -1; i <= r->n && r->n > 0; ++i) {
        int a = 1 << 14, b = -(1 << 14);
        for (int k = i - 1; k <= i + 1; ++k)
            if (k >= 0 && k < r->n) {
                if (r->a[k] < a) a = r->a[k];
                if (r->b[k] > b) b = r->b[k];
            }
        int y = r->y0 + i * r->cell, h = r->cell;
        if (i < 0) { y = r->y0 - px; h = px; }
        if (i == r->n) h = px;
        count = put(out, count, max, a - px, y, b - a + 2 * px, h);
    }
    return count;
}
