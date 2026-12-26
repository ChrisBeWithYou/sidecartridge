/* Font metrics, text measurement and the PIX pixel face. No SDL. */
#include "font.h"

#include <string.h>

const font_glyph *font_glyph_get(int face, int ch)
{
    if (face < 0 || face >= FONT_COUNT || ch < FONT_FIRST || ch >= FONT_FIRST + FONT_GLYPHS)
        return NULL;
    const font_glyph *g = &font_faces[face].glyphs[ch - FONT_FIRST];
    return g->present ? g : NULL;
}

uint8_t font_glyph_alpha(int face, const font_glyph *g, int x, int y)
{
    if (!g || x < 0 || y < 0 || x >= g->w || y >= g->h)
        return 0;
    uint32_t i = (uint32_t)(y * g->w + x);
    unsigned char b = font_faces[face].bits[g->offset + (i >> 1)];
    unsigned v = (i & 1u) ? (unsigned)(b >> 4) : (unsigned)(b & 15u);
    return (uint8_t)(v * 17u);
}

int font_measure_n(int face, const char *s, int n)
{
    int w = 0;
    if (!s)
        return 0;
    for (int i = 0; s[i] && (n < 0 || i < n); ++i) {
        const font_glyph *g = font_glyph_get(face, (unsigned char)s[i]);
        if (g)
            w += g->adv;
    }
    return w;
}

int font_measure(int face, const char *s)
{
    return font_measure_n(face, s, -1);
}

int font_fit(int face, const char *s, int max_w)
{
    int w = 0, i = 0;
    if (!s)
        return 0;
    for (; s[i]; ++i) {
        const font_glyph *g = font_glyph_get(face, (unsigned char)s[i]);
        int a = g ? g->adv : 0;
        if (w + a > max_w)
            break;
        w += a;
    }
    return i;
}

/* Of the n bytes that fit, those before the last space, unless the text ends there. */
static int line_end(const char *s, int n)
{
    if (s[n])
        for (int k = n; k > 0; --k)
            if (s[k] == ' ')
                return k;
    return n;
}

int font_line(int face, const char *s, int max_w)
{
    return line_end(s, font_fit(face, s, max_w));
}

const char *font_line_take(int face, const char *s, int max_w, char *out, size_t cap)
{
    if (!cap)
        return NULL; /* no room even for the end mark; without this n would be -1 below */
    int n = font_fit(face, s, max_w);
    if (n >= (int)cap)
        n = (int)cap - 1;
    n = line_end(s, n);
    if (n <= 0)
        return NULL;
    memcpy(out, s, (size_t)n);
    out[n] = '\0';
    for (s += n; *s == ' '; ++s) {}
    return s;
}

/* ---- PIX ---------------------------------------------------------------------- */

#define R(a, b, c, d, e, f, g) { 0x##a, 0x##b, 0x##c, 0x##d, 0x##e, 0x##f, 0x##g }

/* Rows as 5-bit values written in hex: bit 4 is the left column. */
static const uint8_t pix_letters[26][PIX_H] = {
    R(0E, 11, 11, 1F, 11, 11, 11), /* A */
    R(1E, 11, 11, 1E, 11, 11, 1E), /* B */
    R(0E, 11, 10, 10, 10, 11, 0E), /* C */
    R(1E, 11, 11, 11, 11, 11, 1E), /* D */
    R(1F, 10, 10, 1E, 10, 10, 1F), /* E */
    R(1F, 10, 10, 1E, 10, 10, 10), /* F */
    R(0E, 11, 10, 17, 11, 11, 0F), /* G */
    R(11, 11, 11, 1F, 11, 11, 11), /* H */
    R(0E, 04, 04, 04, 04, 04, 0E), /* I */
    R(07, 02, 02, 02, 02, 12, 0C), /* J */
    R(11, 12, 14, 18, 14, 12, 11), /* K */
    R(10, 10, 10, 10, 10, 10, 1F), /* L */
    R(11, 1B, 15, 15, 11, 11, 11), /* M */
    R(11, 19, 15, 13, 11, 11, 11), /* N */
    R(0E, 11, 11, 11, 11, 11, 0E), /* O */
    R(1E, 11, 11, 1E, 10, 10, 10), /* P */
    R(0E, 11, 11, 11, 15, 12, 0D), /* Q */
    R(1E, 11, 11, 1E, 14, 12, 11), /* R */
    R(0F, 10, 10, 0E, 01, 01, 1E), /* S */
    R(1F, 04, 04, 04, 04, 04, 04), /* T */
    R(11, 11, 11, 11, 11, 11, 0E), /* U */
    R(11, 11, 11, 11, 11, 0A, 04), /* V */
    R(11, 11, 11, 15, 15, 15, 0A), /* W */
    R(11, 11, 0A, 04, 0A, 11, 11), /* X */
    R(11, 11, 0A, 04, 04, 04, 04), /* Y */
    R(1F, 01, 02, 04, 08, 10, 1F), /* Z */
};

static const uint8_t pix_digits[10][PIX_H] = {
    R(0E, 11, 13, 15, 19, 11, 0E), /* 0 */
    R(04, 0C, 04, 04, 04, 04, 0E), /* 1 */
    R(0E, 11, 01, 02, 04, 08, 1F), /* 2 */
    R(1F, 02, 04, 02, 01, 11, 0E), /* 3 */
    R(02, 06, 0A, 12, 1F, 02, 02), /* 4 */
    R(1F, 10, 1E, 01, 01, 11, 0E), /* 5 */
    R(06, 08, 10, 1E, 11, 11, 0E), /* 6 */
    R(1F, 01, 02, 04, 08, 08, 08), /* 7 */
    R(0E, 11, 11, 0E, 11, 11, 0E), /* 8 */
    R(0E, 11, 11, 0F, 01, 02, 0C), /* 9 */
};

static const uint8_t pix_dash[PIX_H]  = R(00, 00, 00, 1F, 00, 00, 00);
static const uint8_t pix_dot[PIX_H]   = R(00, 00, 00, 00, 00, 0C, 0C);
static const uint8_t pix_blank[PIX_H] = R(00, 00, 00, 00, 00, 00, 00);

/* ---- WIDE --------------------------------------------------------------------- */

/* Rows as 7-bit values written in hex: bit 6 is the left column. */
static const uint8_t wide_letters[26][PIX_H] = {
    R(18, 3C, 66, 66, 7E, 66, 66), /* A */
    R(7C, 66, 66, 7C, 66, 66, 7C), /* B */
    R(3C, 66, 60, 60, 60, 66, 3C), /* C */
    R(78, 6C, 66, 66, 66, 6C, 78), /* D */
    R(7E, 60, 60, 7C, 60, 60, 7E), /* E */
    R(7E, 60, 60, 7C, 60, 60, 60), /* F */
    R(3C, 66, 60, 6E, 66, 66, 3C), /* G */
    R(66, 66, 66, 7E, 66, 66, 66), /* H */
    R(3C, 18, 18, 18, 18, 18, 3C), /* I */
    R(1E, 0C, 0C, 0C, 0C, 6C, 38), /* J */
    R(66, 6C, 78, 70, 78, 6C, 66), /* K */
    R(60, 60, 60, 60, 60, 60, 7E), /* L */
    R(63, 77, 7F, 6B, 63, 63, 63), /* M */
    R(66, 76, 7E, 7E, 6E, 66, 66), /* N */
    R(3C, 66, 66, 66, 66, 66, 3C), /* O */
    R(7C, 66, 66, 7C, 60, 60, 60), /* P */
    R(3C, 66, 66, 66, 66, 6C, 36), /* Q */
    R(7C, 66, 66, 7C, 78, 6C, 66), /* R */
    R(3C, 66, 60, 3C, 06, 66, 3C), /* S */
    R(7E, 18, 18, 18, 18, 18, 18), /* T */
    R(66, 66, 66, 66, 66, 66, 3C), /* U */
    R(66, 66, 66, 66, 66, 3C, 18), /* V */
    R(63, 63, 63, 6B, 7F, 77, 63), /* W */
    R(66, 66, 3C, 18, 3C, 66, 66), /* X */
    R(66, 66, 66, 3C, 18, 18, 18), /* Y */
    R(7E, 06, 0C, 18, 30, 60, 7E), /* Z */
};

static const uint8_t wide_digits[10][PIX_H] = {
    R(3C, 66, 6E, 76, 66, 66, 3C), /* 0 */
    R(18, 38, 18, 18, 18, 18, 3C), /* 1 */
    R(3C, 66, 06, 0C, 30, 60, 7E), /* 2 */
    R(3C, 66, 06, 1C, 06, 66, 3C), /* 3 */
    R(0C, 1C, 3C, 6C, 7E, 0C, 0C), /* 4 */
    R(7E, 60, 7C, 06, 06, 66, 3C), /* 5 */
    R(3C, 60, 60, 7C, 66, 66, 3C), /* 6 */
    R(7E, 66, 0C, 18, 18, 18, 18), /* 7 */
    R(3C, 66, 66, 3C, 66, 66, 3C), /* 8 */
    R(3C, 66, 66, 3E, 06, 66, 3C), /* 9 */
};

static const uint8_t wide_dash[PIX_H] = R(00, 00, 00, 7E, 00, 00, 00);
static const uint8_t wide_dot[PIX_H]  = R(00, 00, 00, 00, 00, 30, 30);

#undef R

const uint8_t *pix_glyph(int ch)
{
    if (ch >= 'a' && ch <= 'z')
        ch -= 'a' - 'A';
    if (ch >= 'A' && ch <= 'Z')
        return pix_letters[ch - 'A'];
    if (ch >= '0' && ch <= '9')
        return pix_digits[ch - '0'];
    if (ch == '-')
        return pix_dash;
    if (ch == '.')
        return pix_dot;
    if (ch == ' ')
        return pix_blank;
    return NULL;
}

const uint8_t *wide_glyph(int ch)
{
    if (ch >= 'a' && ch <= 'z')
        ch -= 'a' - 'A';
    if (ch >= 'A' && ch <= 'Z')
        return wide_letters[ch - 'A'];
    if (ch >= '0' && ch <= '9')
        return wide_digits[ch - '0'];
    if (ch == '-')
        return wide_dash;
    if (ch == '.')
        return wide_dot;
    if (ch == ' ')
        return pix_blank;
    return NULL;
}

int wide_measure(const char *s, int scale)
{
    if (!s || !*s || scale <= 0)
        return 0;
    int w = 0, up = 0;
    for (; *s; ++s) {
        up = (unsigned char)*s & ~32;
        w += *s == ' ' ? WIDE_SPACE : WIDE_CELL;
    }
    return (w - (up == 'M' || up == 'W' ? 1 : 2)) * scale;
}

int pix_measure(const char *s, int scale)
{
    if (!s || !*s || scale <= 0)
        return 0;
    int n = (int)strlen(s);
    return (n * PIX_CELL - (PIX_CELL - PIX_W)) * scale;
}
