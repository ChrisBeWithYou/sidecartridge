/* Where things stand in the chips' places (place.h), and the fixed colours they have. Plain C, no SDL, unit
 * tested. A place does not take its colours from the chord: only its lights do. Lengths are pixels at 640x480
 * and are measured up from the players' feet, so a taller screen gets more sky.
 *
 * What passes behind the flower stays below PLACE_BEHIND in luminance or the notes have a dark line around
 * them that carries the contrast; the test holds the numbers. */
#ifndef SC_PLACE_SHAPE_H
#define SC_PLACE_SHAPE_H

#include <stdint.h>

#define PLACE_BEHIND 0.17f

/* 0..n-1, always the same for the same numbers. */
int place_pick(int a, int b, int n);
/* How far something has moved after so many beats, in whole steps of `step` pixels; 0 before the first. */
int place_scroll(double beats, int per_beat, int step);

/* ---- Rooftops: 8-bit ---- */
#define ROOF_HOUSES 8
#define ROOF_PERIOD 832  /* the row of houses repeats after this many pixels */
typedef enum { ROOF_BARE = 0, ROOF_TANK, ROOF_CHIMNEY } roof_top;
typedef struct roof_house { int x, w, high, top; } roof_house; /* high: of the wall above the feet */
/* House i of the row, 0..ROOF_HOUSES-1, within one period. */
roof_house roof_at(int i);
/* 1: this window is lit in this bar, with `loud` 0..1 of them. */
int roof_lit(int house, int window, int bar, float loud);

enum { ROOF_SKY = 0x2F4A9E, ROOF_CLOUD = 0x8FA8E8, ROOF_CLOUD_LOW = 0x5C78C8, ROOF_WALL = 0xB5532F, ROOF_LINE = 0x5A2318,
       ROOF_EDGE = 0xF0B070, ROOF_FLOOR = 0x7A3B22, ROOF_DARK = 0x2A120C, ROOF_EMPTY = 0x1B2A5C };

/* ---- Paper hills: 4-bit ---- */
#define PAPER_PERIOD 1280
#define PAPER_CELL   4
typedef enum { TONE_LIGHT = 0, TONE_MID, TONE_DARK, TONE_DARKEST, TONE_COUNT } tone_step;
typedef struct tone_ink { uint32_t tone[TONE_COUNT]; } tone_ink; /* opaque */
/* The four tones of the screen while a chord of this function (flower_hue) sounds. */
const tone_ink *tone_ink_of(int hue);
/* The ink whose lightest tone this is, or NULL. */
const tone_ink *tone_ink_on(uint32_t ground);
/* How high the far hills and the near ground stand above the feet at x, in whole cells. */
int paper_far(int x);
int paper_near(int x);

/* ---- Cloud sea: 16-bit sampler ---- */
#define MAP_SIZE 64
typedef enum { MAP_SEA = 0, MAP_SHORE, MAP_LAND, MAP_WOOD, MAP_KINDS } map_kind;
/* What lies at a square of the map, which goes on without a seam in every direction. */
int map_at(int x, int y);
/* Row i (4 pixels high, 0 the topmost) of one of two clouds: up to CLOUD_SPANS pieces from a to b, measured from its
 * middle. Returns how many; pieces do not touch. */
#define CLOUD_ROWS  12
#define CLOUD_SPANS 3
int cloud_row(int cloud, int i, int a[CLOUD_SPANS], int b[CLOUD_SPANS]);

enum { SEA_HIGH = 0x1C2A54, SEA_NIGHT = 0x22335F, SEA_VIOLET = 0x4A4678, SEA_ROSE = 0x8A5674, SEA_DUSK = 0xE09A78, SEA_CLOUD = 0xF0C8B0,
       SEA_FRAME = 0xE8E0C8, SEA_FRAME_IN = 0x5A6AA8, SEA_PLATE = 0x141A3C, SEA_EMPTY = 0x2C3464 };
/* The sky's colour at u, 0 at the top .. 1 at the horizon. */
uint32_t sea_sky(float u);

/* ---- Sky islands: 64-bit cart era ---- */
#define ISLE_POINTS 13
/* How deep the rock of an island hangs at point i of ISLE_POINTS from its left to its right end, in half widths. */
float isle_rock(int isle, int i);

enum { ISLE_SKY = 0x1F5874, ISLE_FOG = 0x2F6E88, ISLE_GRASS = 0x7CC05A, ISLE_LIGHT = 0xB8E078, ISLE_ROCK = 0xA87850, ISLE_LOW = 0x6A4A48,
       ISLE_FALL = 0xC8F0F0, ISLE_EDGE = 0x0A1420, ISLE_EMPTY = 0x1C4458 };

/* ---- The falls room: two-operator FM ---- */
#define FALLS_COLOURS 8
/* How far the rock of plane 0 (behind) or 1 (in front) hangs down at x of a picture w wide, and how high it stands
 * above the feet. The middle, where the flower is, stays free. */
int cave_ceiling(int plane, int x, int w);
int cave_floor(int plane, int x, int w);
enum { CAVE_FAR = 0x2A2430, CAVE_MIDDLE = 0x4A2E1E, CAVE_NEAR = 0x6E4426, CAVE_EDGE = 0xA06A34 };

/* ---- Cell city: 6581 ---- */
#define CITY_BLOCKS 9
#define CITY_PERIOD 768
typedef struct city_block { int x, w, high, step, sign; } city_block; /* step: a smaller storey on top */
city_block city_at(int i);

#endif /* SC_PLACE_SHAPE_H */
