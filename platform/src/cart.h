/* Cartridges: the sound objects of the interface.
 *
 * Invented silhouette: a shell with a 45-degree chamfer at the top right, a key
 * cut in the top edge whose shape names the engine family, a paper label with an
 * emblem and a character band, and four teeth whose lengths show the four macros.
 * Shell masks, emblems and band patterns are drawn in code into the atlas at
 * start-up and tinted when drawn. Hero and badge are separate sprites (the badge
 * is never a scaled hero). */
#ifndef SC_CART_H
#define SC_CART_H

#include "gfx.h"
#include "theme.h"

typedef enum { CART_HERO = 0, CART_BADGE, CART_GLYPH, CART_SIZES } cart_size;

/* Emblem art: 24 x 16 art pixels, drawn at 4x on heroes and 2x on badges. */
#define EMBLEM_W 24
#define EMBLEM_H 16
/* Stage border strip: one tile of each band pattern, 80 x 8. */
#define STRIP_W 80
#define STRIP_H 8

typedef struct cart_def {
    const char *name;  /* engine name printed on the hero label (PIX) */
    family_id   family;
    band_id     band;  /* default character */
} cart_def;

extern const cart_def cart_defs[FAMILY_COUNT];

typedef struct cart_geom {
    int w, body_h, h;          /* sprite width, shell height, height with teeth */
    int chamfer, edge;
    int label_x, label_y, label_w, label_h;
    int emblem_x, emblem_y, emblem_scale;
    int band_x, band_y, band_w, band_h;
    int tooth_x[4], tooth_w, tooth_min, tooth_range;
    int pip_x, pip_y, pip_s;
    int name_x, name_y;        /* hero only */
} cart_geom;

extern const cart_geom cart_geoms[CART_SIZES];

typedef struct cart_art {
    atlas_rect fill[FAMILY_COUNT][CART_SIZES];
    atlas_rect edge[FAMILY_COUNT][CART_SIZES];
    atlas_rect emb_ink[FAMILY_COUNT], emb_col[FAMILY_COUNT];
    atlas_rect band_ink[BAND_COUNT][2], band_col[BAND_COUNT][2]; /* [hero, badge] */
    atlas_rect strip_ink[BAND_COUNT], strip_col[BAND_COUNT];
} cart_art;

/* Draws every cartridge sprite into the atlas image. Call before gfx_upload. */
int cart_build(cart_art *a, gfx *g);

enum { PIP_ABSENT = 0, PIP_HOLLOW, PIP_LIT };

typedef struct cart_look {
    double   light;     /* label: 0 unlit .. 1 lit; between, the band and emblem fill in */
    int      flash;     /* label white, band inverted */
    int      pip;       /* PIP_ABSENT, PIP_HOLLOW, PIP_LIT */
    uint32_t pip_color; /* part colour */
    float    teeth[4];  /* 0..1 of the full tooth length */
    int      band;      /* character band, -1 = the cartridge's default */
} cart_look;

/* Draws cartridge `family` at size `sz` with its top-left at (x, y). */
void cart_draw(gfx *g, const cart_art *a, const theme *th, int family, cart_size sz, int x,
               int y, const cart_look *look);
/* A band pattern strip (hero or badge size) at any position; used by labels and
 * as a legend. inverted swaps ink and paper. */
void cart_draw_band(gfx *g, const cart_art *a, const theme *th, int band, int family, int badge,
                    int x, int y, int w, int inverted, int lit);

/* Pattern value of a band at a pixel: 0 paper, 1 ink, 2 shell colour. Pure; unit
 * is 2 for hero-size patterns and 1 for badge-size ones. */
int cart_band_pixel(int band, int x, int y, int h, int unit);

#endif /* SC_CART_H */
