/* Pure parts of the drawing layer: eases, the swap timeline, atlas packing,
 * polygon masks and text measurement. Plain C, no SDL. */
#include "atlas.h"
#include "font.h"
#include "motion.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        ++checks;                                                                 \
        if (!(c)) {                                                               \
            ++failures;                                                           \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);          \
        }                                                                         \
    } while (0)

static int approx(double a, double b, double eps) { return fabs(a - b) <= eps; }

static void test_eases(void)
{
    CHECK(ease_out(0.0) == 0.0 && ease_out(1.0) == 1.0);
    CHECK(ease_in(0.0) == 0.0 && ease_in(1.0) == 1.0);
    CHECK(approx(ease_out(0.5), 0.875, 1e-12));
    CHECK(approx(ease_in(0.5), 0.125, 1e-12));
    CHECK(ease_out(-1.0) == 0.0 && ease_out(2.0) == 1.0);
    CHECK(ease_in(NAN) == 0.0);
    double prev = -1.0;
    int mono = 1;
    for (int i = 0; i <= 100; ++i) {
        double v = ease_out(i / 100.0);
        if (v < prev) mono = 0;
        prev = v;
    }
    CHECK(mono);
    CHECK(ease_decay(0.0, 500.0) == 1.0);
    CHECK(approx(ease_decay(125.0, 500.0), exp(-1.0), 1e-12));
    CHECK(ease_decay(-5.0, 500.0) == 0.0);
    CHECK(approx(motion_beat_ms(120.0), 500.0, 1e-9));
    CHECK(motion_progress(50.0, 0.0, 100.0) == 0.5);
    CHECK(motion_progress(150.0, 0.0, 100.0) == 1.0);
    /* the ceiling: no interface animation is longer than t.xl */
    CHECK(swap_length(0) <= T_XL && swap_length(1) <= T_XL);
}

static void test_swap(void)
{
    swap_pose p;
    CHECK(approx(swap_length(0), 386.0, 1e-9));
    CHECK(approx(swap_length(1), 164.0, 1e-9));

    swap_eval(1, 0, 144.0, -1.0, &p);
    CHECK(p.phase == SWAP_IDLE && p.old_visible && !p.new_visible);

    swap_eval(1, 0, 144.0, 0.0, &p);
    CHECK(p.phase == SWAP_EJECT && p.old_visible && !p.new_visible && p.old_dy == 0.0);
    CHECK(p.light == 0.0); /* the old label is unlit at once */
    swap_eval(1, 0, 144.0, 89.9, &p);
    CHECK(p.old_dy < -23.0 && p.old_dy >= -24.0);

    swap_eval(1, 0, 144.0, 90.0, &p); /* R1: the new one comes from the right */
    CHECK(p.phase == SWAP_SLIDE && p.old_visible && p.new_visible);
    CHECK(approx(p.new_dx, 144.0, 1e-9) && approx(p.old_dx, 0.0, 1e-9));
    CHECK(p.new_dy == -SWAP_RISE && p.old_dy == -SWAP_RISE);
    swap_eval(-1, 0, 144.0, 150.0, &p); /* L1: from the left */
    CHECK(p.new_dx < 0.0 && p.old_dx > 0.0);

    swap_eval(1, 0, 144.0, 210.0, &p);
    CHECK(p.phase == SWAP_SEAT && !p.old_visible && approx(p.new_dy, -24.0, 1e-9));
    swap_eval(1, 0, 144.0, 289.9, &p);
    CHECK(p.new_dy > -0.1 && p.new_dy <= 0.0);

    swap_eval(1, 0, 144.0, 295.0, &p);
    CHECK(p.phase == SWAP_THUNK && p.socket_dy == SWAP_OVERSHOOT && p.teeth == 0.0);
    swap_eval(1, 0, 144.0, 310.0, &p);
    CHECK(p.phase == SWAP_FLASH && p.flash && p.teeth == 0.0);
    swap_eval(1, 0, 144.0, 354.0, &p);
    CHECK(p.phase == SWAP_LIGHT && p.light > 0.0 && p.light < 1.0 && approx(p.teeth, p.light, 1e-12));
    swap_eval(1, 0, 144.0, 386.0, &p);
    CHECK(p.phase == SWAP_DONE && p.light == 1.0 && p.teeth < 0.0);

    swap_eval(1, 1, 144.0, 50.0, &p); /* quick: seated height, no flash */
    CHECK(p.phase == SWAP_SLIDE && p.new_dy == 0.0 && p.old_dy == 0.0 && !p.flash);
    swap_eval(1, 1, 144.0, 130.0, &p);
    CHECK(p.phase == SWAP_LIGHT && p.light > 0.0);
    swap_eval(1, 1, 144.0, 164.0, &p);
    CHECK(p.phase == SWAP_DONE);
}

static void test_atlas(void)
{
    atlas_packer pk;
    atlas_packer_init(&pk, 256, 256, 1);
    atlas_rect r[400];
    int n = 0;
    unsigned seed = 12345u;
    for (; n < 400; ++n) {
        seed = seed * 1103515245u + 12345u;
        int w = 1 + (int)((seed >> 16) % 40u);
        seed = seed * 1103515245u + 12345u;
        int h = 1 + (int)((seed >> 16) % 40u);
        if (atlas_pack(&pk, w, h, &r[n]) != 0)
            break;
    }
    CHECK(n > 20 && n < 400); /* filled up, then refused */
    int ok = 1;
    for (int i = 0; i < n; ++i) {
        if (r[i].x < 0 || r[i].y < 0 || r[i].x + r[i].w > 256 || r[i].y + r[i].h > 256) ok = 0;
        for (int j = i + 1; j < n; ++j) {
            /* rectangles grown by the pad must not overlap */
            int ax1 = r[i].x + r[i].w + 1, ay1 = r[i].y + r[i].h + 1;
            int bx1 = r[j].x + r[j].w + 1, by1 = r[j].y + r[j].h + 1;
            if (r[i].x < bx1 && r[j].x < ax1 && r[i].y < by1 && r[j].y < ay1) ok = 0;
        }
    }
    CHECK(ok);
    atlas_rect big;
    atlas_packer_init(&pk, 64, 64, 1);
    CHECK(atlas_pack(&pk, 64, 8, &big) != 0); /* wider than the atlas with its pad */
    CHECK(atlas_pack(&pk, 63, 63, &big) == 0 && big.x == 0 && big.y == 0);
    CHECK(atlas_pack(&pk, 1, 1, &big) != 0);
    CHECK(atlas_pack(&pk, 0, 5, &big) != 0);

    /* polygon masks: a 10x10 square, its 2-px edge, and a concave notch */
    uint32_t px[32 * 32];
    atlas_image im = { 32, 32, px };
    memset(px, 0, sizeof px);
    float sq[8] = { 0, 0, 10, 0, 10, 10, 0, 10 };
    atlas_poly_mask(&im, 0, 0, 10, 10, sq, 4);
    int cnt = 0;
    for (int i = 0; i < 32 * 32; ++i) cnt += px[i] != 0;
    CHECK(cnt == 100);
    memset(px, 0, sizeof px);
    atlas_poly_edge(&im, 0, 0, 10, 10, sq, 4, 2.2f);
    cnt = 0;
    for (int i = 0; i < 32 * 32; ++i) cnt += px[i] != 0;
    CHECK(cnt == 100 - 36);
    float notch[16] = { 0, 0, 4, 0, 4, 3, 6, 3, 6, 0, 10, 0, 10, 10, 0, 10 };
    CHECK(atlas_point_in_poly(notch, 8, 2.5f, 1.5f));
    CHECK(!atlas_point_in_poly(notch, 8, 5.0f, 1.5f));
    CHECK(atlas_point_in_poly(notch, 8, 5.0f, 5.0f));
}

static void test_text(void)
{
    CHECK(font_measure(FONT_UI_M, "") == 0);
    CHECK(font_measure(FONT_UI_M, NULL) == 0);
    const font_glyph *a = font_glyph_get(FONT_UI_M, 'A'), *b = font_glyph_get(FONT_UI_M, 'B');
    CHECK(a && b);
    if (a && b)
        CHECK(font_measure(FONT_UI_M, "AB") == a->adv + b->adv);
    CHECK(font_measure_n(FONT_UI_M, "ABAB", 2) == font_measure(FONT_UI_M, "AB"));
    int w = font_measure(FONT_UI_S, "hello world");
    CHECK(w > 40 && w < 90);
    CHECK(font_fit(FONT_UI_S, "hello world", w) == 11);
    CHECK(font_fit(FONT_UI_S, "hello world", w - 1) == 10);
    CHECK(font_fit(FONT_UI_S, "hello", 0) == 0);
    /* the largest face has the chord glyphs and the capitals, not all of the lower case */
    CHECK(font_glyph_get(FONT_XL, 'z') == NULL);
    CHECK(font_measure(FONT_XL, "z") == 0);
    for (int c = 'A'; c <= 'Z'; ++c)
        CHECK(font_glyph_get(FONT_XL, c) != NULL);
    CHECK(font_glyph_get(FONT_XL, '#') != NULL && font_glyph_get(FONT_XL, 'b') != NULL);
    CHECK(font_measure(FONT_XL, "Am7") > font_measure(FONT_UI_L, "Am7"));
    /* baked sizes follow the spec: cap 9, 12, 23 and 46 (one pixel of slack) */
    CHECK(abs(font_faces[FONT_UI_S].cap - 9) <= 1);
    CHECK(abs(font_faces[FONT_UI_M].cap - 12) <= 1);
    CHECK(abs(font_faces[FONT_UI_L].cap - 23) <= 1);
    CHECK(abs(font_faces[FONT_XL].cap - 46) <= 1);
    CHECK(font_faces[FONT_UI_S].line == 16 && font_faces[FONT_UI_L].line == 32);
    /* glyph boxes stay inside sane bounds and alpha decodes */
    int sane = 1, ink = 0;
    for (int f = 0; f < FONT_COUNT; ++f)
        for (int c = 33; c < 127; ++c) {
            const font_glyph *g = font_glyph_get(f, c);
            if (!g) continue;
            if (g->w > 80 || g->h > 90 || g->adv == 0) sane = 0;
            for (int y = 0; y < g->h; ++y)
                for (int x = 0; x < g->w; ++x)
                    ink += font_glyph_alpha(f, g, x, y) > 128;
        }
    CHECK(sane);
    CHECK(ink > 1000);
    /* PIX */
    CHECK(pix_measure("ABC", 2) == (3 * 6 - 1) * 2);
    CHECK(pix_measure("", 2) == 0);
    CHECK(pix_glyph('a') == pix_glyph('A'));
    CHECK(pix_glyph('?') == NULL);
    CHECK(pix_glyph('-') != NULL && pix_glyph('8') != NULL);
    /* WIDE: the same characters, uprights two pixels wide, a narrow space */
    int same = 1, inside = 1, strokes = 1;
    for (int c = 0; c < 128; ++c) {
        const uint8_t *p = pix_glyph(c), *q = wide_glyph(c);
        same &= !p == !q;
        for (int y = 0; q && y < PIX_H; ++y) {
            inside &= q[y] < 1 << WIDE_W;
            for (int x = 0; x < WIDE_W; ++x) /* no pixel stands alone in its row */
                if ((q[y] >> x) & 1 && !((q[y] >> (x + 1)) & 1) && !(x && (q[y] >> (x - 1)) & 1))
                    strokes &= c == 'M' || c == 'W' || c == 'm' || c == 'w';
        }
    }
    CHECK(same && inside && strokes);
    CHECK(wide_measure("AB", 2) == (8 + 6) * 2 && wide_measure("AM", 1) == 8 + 7);
    CHECK(wide_measure("A B", 1) == 8 + WIDE_SPACE + 6);
    CHECK(wide_measure("", 2) == 0 && wide_measure(NULL, 2) == 0);
}

/* The local exponential against known values (the desktop C library is not used as
 * the reference, so the test means the same on every target). */
static void test_exp(void)
{
    static const struct { double x, y; } K[] = {
        { 0.0, 1.0 }, { 1.0, 2.718281828459045 }, { -1.0, 0.36787944117144233 },
        { -3.0, 0.049787068367863944 }, { -0.125, 0.8824969025845955 },
        { 5.5, 244.69193226422038 }, { -20.0, 2.061153622438558e-09 },
    };
    for (size_t i = 0; i < sizeof K / sizeof K[0]; ++i)
        CHECK(approx(motion_exp(K[i].x), K[i].y, K[i].y * 1e-9));
    CHECK(motion_exp(-1000.0) == 0.0);
    CHECK(motion_exp(-0.5) > motion_exp(-0.6));
}

int main(void)
{
    test_exp();
    test_eases();
    test_swap();
    test_atlas();
    test_text();
    printf("test_gfx_pure: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
