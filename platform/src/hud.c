/* Debug HUD primitives. The 8x8 font lives in one texture built at startup and is
 * scaled by whole numbers (cell / 8) with nearest-neighbour sampling. */
#include "hud.h"
#include "hud_font.h"

#include <stdarg.h>
#include <string.h>

#define COLOR_MARGIN 0x000000u
#define COLOR_GRID   0x11151Bu
#define COLOR_TRACK  0x262D36u

static void set_color(SDL_Renderer *r, uint32_t rgb)
{
    SDL_SetRenderDrawColor(r, (Uint8)(rgb >> 16), (Uint8)(rgb >> 8), (Uint8)rgb, 255);
}

int hud_init(hud *h, SDL_Renderer *ren)
{
    memset(h, 0, sizeof *h);
    h->ren = ren;
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, HUD_FONT_COUNT * 8, 8, 32,
                                                    SDL_PIXELFORMAT_RGBA32);
    if (!s) {
        fprintf(stderr, "hud: cannot create font surface: %s\n", SDL_GetError());
        return -1;
    }
    SDL_LockSurface(s);
    for (int g = 0; g < HUD_FONT_COUNT; ++g) {
        for (int y = 0; y < 8; ++y) {
            Uint32 *row = (Uint32 *)(void *)((Uint8 *)s->pixels + y * s->pitch);
            for (int x = 0; x < 8; ++x)
                row[g * 8 + x] = (hud_font[g][y] >> x) & 1u ? 0xFFFFFFFFu : 0u;
        }
    }
    SDL_UnlockSurface(s);
    h->font = SDL_CreateTextureFromSurface(ren, s);
    SDL_FreeSurface(s);
    if (!h->font) {
        fprintf(stderr, "hud: cannot create font texture: %s\n", SDL_GetError());
        return -1;
    }
    SDL_SetTextureBlendMode(h->font, SDL_BLENDMODE_BLEND);
    return 0;
}

void hud_destroy(hud *h)
{
    if (h->font) SDL_DestroyTexture(h->font);
    h->font = NULL;
}

void hud_set_layout(hud *h, const layout *l)
{
    h->lay = *l;
}

void hud_clear(hud *h)
{
    const layout *l = &h->lay;
    set_color(h->ren, COLOR_MARGIN);
    SDL_RenderClear(h->ren);
    if (l->too_small) return;
    SDL_Rect grid = { l->origin_x, l->origin_y, l->cols * l->cell, l->rows * l->cell };
    set_color(h->ren, COLOR_GRID);
    SDL_RenderFillRect(h->ren, &grid);
}

static void draw_string(hud *h, int x, int y, int size, int max_chars, const char *s)
{
    SDL_Rect src = { 0, 0, 8, 8 }, dst = { x, y, size, size };
    for (int i = 0; s[i] && i < max_chars; ++i) {
        int c = (unsigned char)s[i];
        if (c > ' ' && c < HUD_FONT_FIRST + HUD_FONT_COUNT) {
            src.x = (c - HUD_FONT_FIRST) * 8;
            SDL_RenderCopy(h->ren, h->font, &src, &dst);
        }
        dst.x += size;
    }
}

void hud_text(hud *h, int col, int row, uint32_t rgb, const char *fmt, ...)
{
    static char buf[256];
    const layout *l = &h->lay;
    if (row < 0 || row >= l->rows || col < 0 || col >= l->cols) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    SDL_SetTextureColorMod(h->font, (Uint8)(rgb >> 16), (Uint8)(rgb >> 8), (Uint8)rgb);
    draw_string(h, l->origin_x + col * l->cell, l->origin_y + row * l->cell, l->cell,
                l->cols - col, buf);
}

void hud_bar(hud *h, int col, int row, int width_cells, float frac, uint32_t rgb)
{
    const layout *l = &h->lay;
    if (row < 0 || row >= l->rows || width_cells <= 0) return;
    if (col + width_cells > l->cols) width_cells = l->cols - col;
    if (width_cells <= 0) return;
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    int inset = l->cell / 4;
    SDL_Rect track = { l->origin_x + col * l->cell, l->origin_y + row * l->cell + inset,
                       width_cells * l->cell, l->cell - 2 * inset };
    set_color(h->ren, COLOR_TRACK);
    SDL_RenderFillRect(h->ren, &track);
    SDL_Rect fill = track;
    fill.w = (int)((float)track.w * frac + 0.5f);
    if (fill.w > 0) {
        set_color(h->ren, rgb);
        SDL_RenderFillRect(h->ren, &fill);
    }
}

void hud_too_small(hud *h)
{
    static char line2[64];
    const layout *l = &h->lay;
    const char *line1 = "screen too small";
    snprintf(line2, sizeof line2, "%dx%d, need 640x480", l->out_w, l->out_h);
    int size = l->out_w >= 400 ? 16 : 8;
    int w1 = (int)strlen(line1) * size, w2 = (int)strlen(line2) * size;
    int y = l->out_h / 2 - size;
    SDL_SetTextureColorMod(h->font, 255, 255, 255);
    draw_string(h, (l->out_w - w1) / 2, y, size, 64, line1);
    draw_string(h, (l->out_w - w2) / 2, y + size + size / 2, size, 64, line2);
}
