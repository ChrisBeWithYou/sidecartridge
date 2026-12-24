/* Cell-grid layout. No SDL here, so the rule can be unit tested. */
#include "app.h"

void layout_compute(layout *l, int out_w, int out_h, int cell_override)
{
    static const int cells[] = { 32, 24, 16 };
    l->out_w = out_w;
    l->out_h = out_h;
    l->too_small = out_w < LAYOUT_MIN_W || out_h < LAYOUT_MIN_H;
    l->cell = 16;
    if (cell_override > 0) {
        l->cell = cell_override;
    } else {
        for (int i = 0; i < 3; ++i) {
            if (out_w / cells[i] >= LAYOUT_MIN_COLS && out_h / cells[i] >= LAYOUT_MIN_ROWS) {
                l->cell = cells[i];
                break;
            }
        }
    }
    l->cols = out_w / l->cell;
    l->rows = out_h / l->cell;
    l->origin_x = (out_w - l->cols * l->cell) / 2;
    l->origin_y = (out_h - l->rows * l->cell) / 2;
}
