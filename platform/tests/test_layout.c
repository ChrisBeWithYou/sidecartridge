/* The display rules: the scale of big screens, the edge margin, the widest and tallest picture,
 * the largest cell in {32, 24, 16} that fits a 40x30 grid, margins instead of stretching, and a
 * too-small flag below 640x480. */
#include "app.h"

#include <stdio.h>

static int failures;

static void expect(int w, int h, int override, int cell, int cols, int rows, int ox, int oy,
                   int too_small)
{
    layout l;
    layout_compute(&l, w, h, override, 0);
    if (l.cell != cell || l.cols != cols || l.rows != rows || l.origin_x != ox ||
        l.origin_y != oy || l.too_small != too_small) {
        printf("FAIL %dx%d cell %d: got cell %d grid %dx%d origin %d,%d small %d\n", w, h,
               override, l.cell, l.cols, l.rows, l.origin_x, l.origin_y, l.too_small);
        ++failures;
    }
}

/* The picture itself: its size, its scale and where it is on the screen. */
static void picture(int w, int h, int margin, int pw, int ph, int scale, int x, int y, int cell)
{
    layout l;
    layout_compute(&l, w, h, 0, margin);
    if (l.out_w != pw || l.out_h != ph || l.scale != scale || l.view_x != x || l.view_y != y ||
        l.cell != cell || l.screen_w != w || l.screen_h != h || l.too_small) {
        printf("FAIL %dx%d margin %d: got %dx%d times %d at %d,%d cell %d small %d\n", w, h, margin,
               l.out_w, l.out_h, l.scale, l.view_x, l.view_y, l.cell, l.too_small);
        ++failures;
    }
}

/* What must hold on any screen, with any margin. */
static void always(int w, int h, int margin)
{
    layout l;
    layout_compute(&l, w, h, 0, margin);
    const int right = w - l.view_x - l.out_w * l.scale, low = h - l.view_y - l.out_h * l.scale;
    const int bar_x = right < l.view_x ? right : l.view_x, bar_y = low < l.view_y ? low : l.view_y;
    const int want_x = (w * margin + 50) / 100, want_y = (h * margin + 50) / 100;
    int ok = l.scale >= 1 && l.out_w >= 640 && l.out_h >= 480 && l.cols >= 40 && l.rows >= 30;
    ok = ok && bar_x >= 0 && bar_y >= 0 && right - l.view_x <= 1 && right >= l.view_x &&
         low - l.view_y <= 1 && low >= l.view_y;
    ok = ok && (bar_x >= want_x || l.out_w * l.scale == 640) && (bar_y >= want_y || l.out_h * l.scale == 480);
    ok = ok && l.out_h <= l.out_w && 9 * l.out_w <= 16 * l.out_h + 8;
    if (!ok) {
        printf("FAIL %dx%d margin %d: %dx%d times %d at %d,%d grid %dx%d\n", w, h, margin, l.out_w,
               l.out_h, l.scale, l.view_x, l.view_y, l.cols, l.rows);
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
    expect(1920, 1080, 0, 16, 60, 33, 0, 6, 0); /* times 2: the same cells of 32 on the screen */
    expect(1920, 1080, 32, 32, 60, 33, 0, 12, 0);
    expect(1280, 720, 32, 32, 40, 22, 0, 8, 0);
    expect(480, 320, 0, 16, 30, 20, 0, 0, 1);
    expect(639, 480, 0, 16, 39, 30, 7, 0, 1);

    /*      screen      margin  picture    scale  at      cell */
    picture(640, 480,   0,      640, 480,   1,    0, 0,   16);
    picture(720, 480,   0,      720, 480,   1,    0, 0,   16);
    picture(720, 576,   0,      720, 576,   1,    0, 0,   16);
    picture(720, 720,   0,      720, 720,   1,    0, 0,   16);
    picture(800, 480,   0,      800, 480,   1,    0, 0,   16);
    picture(854, 480,   0,      854, 480,   1,    0, 0,   16);
    picture(1280, 720,  0,      1280, 720,  1,    0, 0,   24);
    picture(1366, 768,  0,      1366, 768,  1,    0, 0,   24);
    picture(1280, 1024, 0,      640, 512,   2,    0, 0,   16);
    picture(1920, 1080, 0,      960, 540,   2,    0, 0,   16);
    picture(1920, 1200, 0,      960, 600,   2,    0, 0,   16);
    picture(2560, 1440, 0,      1280, 720,  2,    0, 0,   24);
    picture(3840, 2160, 0,      960, 540,   4,    0, 0,   16);
    picture(2560, 1080, 0,      960, 540,   2,    320, 0, 16);
    picture(3440, 1440, 0,      1280, 720,  2,    440, 0, 24);
    picture(1080, 1920, 0,      1080, 1080, 1,    0, 420, 24);

    picture(640, 480,   10,     640, 480,   1,    0, 0,   16); /* no room to give */
    picture(720, 480,   5,      648, 480,   1,    36, 0,  16); /* none above and below */
    picture(720, 480,   10,     640, 480,   1,    40, 0,  16);
    picture(720, 576,   5,      648, 518,   1,    36, 29, 16);
    picture(720, 576,   10,     640, 480,   1,    40, 48, 16);
    picture(1280, 720,  5,      1152, 648,  1,    64, 36, 16);
    picture(1280, 720,  10,     1024, 576,  1,    128, 72, 16);
    picture(1920, 1080, 5,      864, 486,   2,    96, 54, 16);
    picture(1920, 1080, 6,      1689, 950,  1,    115, 65, 24);
    picture(2560, 1440, 10,     1024, 576,  2,    256, 144, 16);
    picture(3840, 2160, 10,     1024, 576,  3,    384, 216, 16);

    for (int w = 640; w <= 4100; w += 37)
        for (int h = 480; h <= 2200; h += 29)
            for (int m = 0; m <= EDGE_MARGIN_MAX; ++m)
                always(w, h, m);
    if (failures == 0) printf("test_layout: ok\n");
    return failures ? 1 : 0;
}
