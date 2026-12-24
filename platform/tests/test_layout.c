/* The display rule: largest cell in {32, 24, 16} that fits a 40x30 grid, margins
 * instead of stretching, and a too-small flag below 640x480. */
#include "app.h"

#include <stdio.h>

static int failures;

static void expect(int w, int h, int override, int cell, int cols, int rows, int ox, int oy,
                   int too_small)
{
    layout l;
    layout_compute(&l, w, h, override);
    if (l.cell != cell || l.cols != cols || l.rows != rows || l.origin_x != ox ||
        l.origin_y != oy || l.too_small != too_small) {
        printf("FAIL %dx%d cell %d: got cell %d grid %dx%d origin %d,%d small %d\n", w, h,
               override, l.cell, l.cols, l.rows, l.origin_x, l.origin_y, l.too_small);
        ++failures;
    }
}

int main(void)
{
    expect(640, 480, 0, 16, 40, 30, 0, 0, 0);
    expect(720, 480, 0, 16, 45, 30, 0, 0, 0);
    expect(720, 720, 0, 16, 45, 45, 0, 0, 0);
    expect(1024, 768, 0, 24, 42, 32, 8, 0, 0);
    expect(1280, 720, 0, 24, 53, 30, 4, 0, 0);
    expect(1920, 1080, 0, 32, 60, 33, 0, 12, 0);
    expect(1280, 720, 32, 32, 40, 22, 0, 8, 0);
    expect(480, 320, 0, 16, 30, 20, 0, 0, 1);
    expect(639, 480, 0, 16, 39, 30, 7, 0, 1);
    if (failures == 0) printf("test_layout: ok\n");
    return failures ? 1 : 0;
}
