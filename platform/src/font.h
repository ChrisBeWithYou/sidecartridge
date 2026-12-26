/* Interface fonts: metrics and glyph data prepared at build time. No SDL here, so
 * text measurement can be unit tested.
 *
 * Smooth faces (font_data.c, made by tools/fonts/bake_fonts.py) are 4-bit alpha
 * glyphs. PIX is the project's own 5x7 pixel face, only ever drawn at 2x or 4x. */
#ifndef SC_FONT_H
#define SC_FONT_H

#include <stddef.h>
#include <stdint.h>

#define FONT_FIRST  32
#define FONT_GLYPHS 95 /* printable ASCII, 32..126 */

typedef enum {
    FONT_UI_S = 0, /* 12 px, labels and hints */
    FONT_UI_M,     /* 16 px bold, values and names */
    FONT_UI_L,     /* 32 px bold, large readouts */
    FONT_XL,       /* 64 px bold, chord and style names (chord glyphs and capitals) */
    FONT_COUNT
} font_id;

typedef struct font_glyph {
    uint32_t offset;  /* byte offset of the glyph's packed alpha in bits */
    uint8_t  w, h;    /* bitmap size; zero for blank glyphs */
    int8_t   x, y;    /* bitmap top-left relative to the pen on the baseline */
    uint8_t  adv;     /* advance in pixels */
    uint8_t  present; /* 0 = not in this face's glyph set */
} font_glyph;

typedef struct font_face {
    const char *name;
    int size;      /* nominal pixel size */
    int line;      /* line height in pixels */
    int baseline;  /* baseline offset from the top of the line */
    int cap;       /* cap height in pixels */
    const font_glyph *glyphs;     /* FONT_GLYPHS entries */
    const unsigned char *bits;    /* shared 4-bit alpha store */
} font_face;

extern const font_face font_faces[FONT_COUNT];

/* Glyph for a character, or NULL when the face has none (the caller skips it). */
const font_glyph *font_glyph_get(int face, int ch);
/* Alpha 0..255 of pixel (x, y) inside a glyph's bitmap. */
uint8_t font_glyph_alpha(int face, const font_glyph *g, int x, int y);
/* Width in pixels of the first n bytes of s (n < 0: whole string). Characters the
 * face lacks advance by nothing. */
int font_measure_n(int face, const char *s, int n);
int font_measure(int face, const char *s);
/* Largest prefix of s, in bytes, that fits in max_w pixels. */
int font_fit(int face, const char *s, int max_w);
/* The same, but ending at a space where there is one: the first of the lines s wraps to. */
int font_line(int face, const char *s, int max_w);
/* That line on its own in out, for drawing, and where the next one begins. One longer than out holds is
 * broken earlier, so whatever is not in out is still to come. NULL when nothing fits. */
const char *font_line_take(int face, const char *s, int max_w, char *out, size_t cap);

/* ---- PIX: own pixel face, 5x7 glyphs on a 6x8 cell ------------------------- */

#define PIX_W    5
#define PIX_H    7
#define PIX_CELL 6

/* Row bits for a character (bit 4 = leftmost column), or NULL if PIX lacks it.
 * PIX has A-Z, 0-9, '-', '.', and space (blank). Lower case maps to upper case. */
const uint8_t *pix_glyph(int ch);
/* Width at the given integer scale: 6 per character minus the trailing gap. */
int pix_measure(const char *s, int scale);

/* ---- WIDE: own pixel face with uprights two pixels wide, on an 8x8 cell ----- */

#define WIDE_W    7 /* most letters use 6 */
#define WIDE_CELL 8
#define WIDE_SPACE 5

/* The same characters as PIX, PIX_H rows; bit 6 = leftmost column. */
const uint8_t *wide_glyph(int ch);
int wide_measure(const char *s, int scale);

#endif /* SC_FONT_H */
