/* The pages over the Stage: the cartridge, the chair row and the crate of sleeves.
 *
 * All three are cut around the living picture: the cartridge has a window and a sleeve has a
 * hole, and the flower goes on dancing inside. The cartridge and the sleeve are drawn from
 * the same label pieces (a card, a name, a line of facts, a sideways slide), so the two
 * could become one page with two axes by drawing one label for both. */
#ifndef SC_OVERLAY_H
#define SC_OVERLAY_H

#include "gfx.h"
#include "picker.h"
#include "stage_model.h"

typedef struct overlay_view {
    int    w, h;
    double now;
    int    motion;          /* motion_level */
    int    playing;
    double step;            /* position in the bar in 16ths, 0..16 */
    /* what was picked, and what is heard until the next bar line */
    const sc_song *want, *heard;
    int    style, style_heard;    /* -1 = none */
    int    density, density_heard;
} overlay_view;

/* The parts of the Stage a page leaves visible under itself (STAGE_SHOW_*), and how the
 * flower sits in the page's opening. */
typedef struct overlay_frame {
    int   show;
    float flower_dx, flower_scale;
} overlay_frame;
void overlay_under(const picker *p, const overlay_view *v, overlay_frame *out);

/* The page itself, and the one just left while it closes. The crate draws its card first,
 * before the flower: call overlay_draw_back, then the flower, then overlay_draw. */
void overlay_draw_back(gfx *g, const picker *p, const overlay_view *v);
void overlay_draw(gfx *g, const picker *p, const overlay_view *v);

/* Rectangle of the big label on this screen, for the layout tests and the pages. */
SDL_Rect overlay_label_rect(int w, int h, int width);

#endif /* SC_OVERLAY_H */
