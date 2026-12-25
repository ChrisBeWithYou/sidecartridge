/* Colour tokens for the light and dark themes, and the Stage ground tints.
 * Colours are 0xAARRGGBB. Shell colours are never used for text or for a part. */
#ifndef SC_THEME_H
#define SC_THEME_H

#include <stdint.h>

#define SC_RGB(c)        (0xFF000000u | (uint32_t)(c))
#define SC_ALPHA(c, a) (((uint32_t)(c) & 0x00FFFFFFu) | ((uint32_t)(a) << 24))

/* FAMILY_COUNT and BAND_COUNT are what the cartridge demo draws; the wavetable engine has a
 * look on the Stage and no cartridge there. */
typedef enum {
    FAMILY_CHIP = 0, FAMILY_FM, FAMILY_ANALOG, FAMILY_SAMPLE, FAMILY_COUNT,
    FAMILY_WAVE = FAMILY_COUNT, FAMILY_LOOKS
} family_id;

typedef enum {
    BAND_CLEAN = 0, BAND_TAPE, BAND_8BIT, BAND_16FM, BAND_16SMP, BAND_DISC, BAND_CART,
    BAND_COUNT, BAND_WAVE = BAND_COUNT, BAND_GROUNDS
} band_id;

typedef struct theme {
    const char *name;
    uint32_t bg;         /* ground */
    uint32_t ink;        /* text, chords part, focus plates */
    uint32_t sec;        /* secondary text */
    uint32_t rule;       /* 1-px rules */
    uint32_t tint;       /* sockets, empty tracks */
    uint32_t paper;      /* cartridge labels, the same in both themes */
    uint32_t bass, arp, lead;
    uint32_t shell[FAMILY_LOOKS];
    uint32_t shell_edge; /* 2-px outline on every shell */
    uint32_t flash;      /* one-frame seat flash */
    uint32_t label_ink;  /* ink on paper labels: always dark */
    uint32_t veil;       /* plates over the Stage, see-through; the same in both themes */
    uint32_t focus;      /* the selected thing on the Stage, nothing else */
} theme;

extern const theme theme_light;
extern const theme theme_dark;

/* Stage ground per character band: dark, each with its own cast. */
extern const uint32_t stage_ground[BAND_GROUNDS];
extern const char *const band_names[BAND_COUNT];

/* Stage players by player_kind and chord flowers by flower_hue (stage_model.h). Every one
 * reads at 4.9:1 or better on the lightest ground. */
#define THEME_PLAYERS 8
#define THEME_HUES    4
extern const uint32_t player_colour[THEME_PLAYERS];
extern const uint32_t flower_colour[THEME_HUES];

/* Sleeves in the style crate: card, the snare's spokes and the hats' spokes. Ink reads at
 * 5:1 or better on every card. */
typedef struct sleeve_colours { uint32_t card, mid, high; } sleeve_colours;
#define THEME_SLEEVES 8
extern const sleeve_colours sleeve_colour[THEME_SLEEVES];

#endif /* SC_THEME_H */
