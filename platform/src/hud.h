/* Debug HUD primitives: text and bars on the cell grid at native resolution.
 * This is a debug readout, not the product UI. */
#ifndef SC_HUD_H
#define SC_HUD_H

#include "app.h"

#include <SDL.h>

typedef struct hud {
    SDL_Renderer *ren;
    SDL_Texture  *font;
    layout        lay;
} hud;

int  hud_init(hud *h, SDL_Renderer *ren);
void hud_destroy(hud *h);
void hud_set_layout(hud *h, const layout *l);

/* Clears the screen: black margins, dark grid area. */
void hud_clear(hud *h);
/* Formats into a static buffer (no allocation) and draws one glyph per cell. */
void hud_text(hud *h, int col, int row, uint32_t rgb, const char *fmt, ...);
/* A horizontal bar inside one row, frac in 0..1. */
void hud_bar(hud *h, int col, int row, int width_cells, float frac, uint32_t rgb);
/* Plain centred message used when the screen is below 640x480. */
void hud_too_small(hud *h);

#endif /* SC_HUD_H */
