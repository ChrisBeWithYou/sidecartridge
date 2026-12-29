/* The Chords screen's places: which slots are shown, the pages and their tabs, and that everything
 * fits at each size. Plain C, no SDL. */
#include "bindings.h"
#include "chord_list.h"
#include "chords_shape.h"
#include "font.h"
#include "style_prog_notes.h"

#include <stdio.h>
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

static int apart(const chords_box *a, const chords_box *b)
{
    return a->x + a->w <= b->x || b->x + b->w <= a->x || a->y + a->h <= b->y || b->y + b->h <= a->y;
}

static void test_slots(const chords_places *p)
{
    static const int counts[] = { 0, 1, 4, 7, 8, 9, 15, 16, 17, 23, 24, 25, 31, 32 };
    for (size_t k = 0; k < sizeof counts / sizeof counts[0]; ++k) {
        const int n = counts[k], last = n < CHORD_SLOTS ? n : CHORD_SLOTS - 1;
        for (int cursor = 0; cursor <= last; ++cursor) {
            chords_box box[CHORD_SLOTS], tab[2];
            int shown = 0;
            const int page = cursor / 16, here = n - 16 * page; /* filled slots of this page and later */
            CHECK(chords_page(cursor) == page);
            for (int i = 0; i < CHORD_SLOTS; ++i) {
                if (!chords_slot_box(p, n, cursor, i, &box[shown]))
                    continue;
                const chords_box *b = &box[shown++];
                CHECK(i / 16 == page && b->x >= 0 && b->x + b->w <= p->w && b->y >= p->head_h && b->y + b->h <= p->big_y);
                for (int j = 0; j < shown - 1; ++j)
                    CHECK(apart(b, &box[j]));
            }
            CHECK(shown == (here >= 8 ? 16 : 8)); /* the second row comes when the first is full */
            CHECK(chords_slot_box(p, n, cursor, cursor, &box[0])); /* the cursor is always to be seen */

            const int tabs = chords_tab_box(p, n, 0, &tab[0]) + chords_tab_box(p, n, 1, &tab[1]);
            CHECK(tabs == (n > 16 ? 2 : 0) && !chords_tab_box(p, n, 2, &box[0]));
            for (int t = 0; t < tabs; ++t) {
                CHECK(tab[t].x >= p->w / 2 && tab[t].x + tab[t].w <= p->w - 8);
                CHECK(tab[t].y >= p->big_y && tab[t].y + tab[t].h <= p->big_y + p->big_h / 2 - 18); /* over SLOT */
                CHECK(font_measure(FONT_UI_S, chords_tab_text(t)) <= tab[t].w - 4);
            }
            CHECK(tabs == 0 || apart(&tab[0], &tab[1]));
        }
    }
}

static void test_texts(const chords_places *p)
{
    static chord_edit ed;
    char s[64];
    int x0, x;
    chords_box b, before = { 0, 0, 0, 0 };
    const int cw = chords_cell_w(p, &x0);
    CHECK(x0 + COL_COUNT * cw <= p->w - 8);
    for (int c = 0; c < COL_COUNT; ++c)
        CHECK(font_measure(FONT_UI_M, chord_column_name(0, c)) <= cw - 6);
    for (int n = 0; n <= 512; ++n) {
        length_text(n, s, sizeof s);
        CHECK(font_measure(FONT_UI_S, s) <= cw - 2);
        if (n <= 64 || n % 16 == 0)
            CHECK(font_measure(FONT_UI_M, s) <= cw - 4 || font_measure(FONT_UI_S, s) <= cw - 4);
        length_mark(n, s, sizeof s);
        CHECK(font_measure(FONT_UI_S, s) <= p->slot_w - 10);
    }
    chord_edit_init(&ed);
    for (int c = 0; c < CHORD_KEY_COLS; ++c) {
        chords_key_field(p, c, &x, &b);
        CHECK(x >= before.x + before.w && b.x > x && b.x + b.w <= p->w - 8);
        before = b;
        const int most = c == KEY_ROOT ? 12 : c == KEY_MODE ? SC_MODE_COUNT : c == KEY_BARS ? 513 : 9;
        for (int i = 0; i < most; ++i) {
            if (c == KEY_ROOT)
                ed.now.key_root = (uint8_t)i;
            else if (c == KEY_MODE)
                ed.now.key_mode = (uint8_t)i;
            else if (c == KEY_BARS)
                ed.now.count = 1, ed.now.chord[0].length_16ths = (uint16_t)i;
            else { /* the widest row of letters, and those one steps to */
                static const char *const form[9] = { "", "AABA", "ABAB", "AAB", "AB", "ABAC", "AABB", "ABC", "CACACACA" };
                ed.now.count = (uint8_t)(strlen(form[i]) ? strlen(form[i]) : 1);
                for (int k = 0; k < ed.now.count; ++k)
                    ed.now.chord[k].length_16ths = 32, ed.now.chord[k].section = (uint8_t)(form[i][0] ? form[i][k] - 'A' + 1 : 0);
            }
            chord_detail_text(&ed, -1, c, s, sizeof s);
            const int face = chords_face(s, b.w - 2);
            if (font_measure(face, s) > b.w - 2)
                printf("too wide at %d: %s\n", p->w, s);
            CHECK(font_measure(face, s) <= b.w - 2);
            const int daily = c == KEY_BARS ? i % 16 == 0 : c == KEY_FORM ? i < 8 : c == KEY_ROOT || i < 2;
            if (daily) /* what one sees every day is large */
                CHECK(face == FONT_UI_L);
            else
                CHECK(face != FONT_UI_S || c == KEY_BARS);
        }
    }

    /* the head: the longest key and mode against the longest loop */
    for (int m = 0; m < SC_MODE_COUNT; ++m)
        for (int n = 0; n <= 512; ++n) {
            char bars[32], line[64];
            bars_text(n, bars, sizeof bars);
            text_caps(bars);
            snprintf(line, sizeof line, "%s   %d BPM", bars, 240);
            snprintf(s, sizeof s, "F# %s", chord_mode_name(m));
            CHECK(12 + font_measure(FONT_UI_L, s) + 12 + font_measure(FONT_UI_M, line) + 12 <= p->w);
            if (n % 16) /* a form is whole bars */
                continue;
            snprintf(line, sizeof line, "CACACACA   %s   %d BPM", bars, 240);
            CHECK(12 + font_measure(FONT_UI_L, s) + 12 + font_measure(FONT_UI_M, line) + 12 <= p->w);
        }
}

static int lines_of(const char *s, int w)
{
    int n = 0;
    for (; *s; ++n)
        for (s += font_line(FONT_UI_M, s, w); *s == ' '; ++s) {}
    return n;
}

/* The list of progressions at 640 wide: no name is cut, the columns stay apart, and the sentence below
 * fits in its lines. */
static void test_list(void)
{
    const int w = 640 - 44, end = w - CHORD_END - CHORD_BARS_W - CHORD_GAP;
    char key[32], tempo[16], bars[24];
    for (int source = CHORD_SOURCE_EMPTY; source < sc_progression_count(); ++source)
        CHECK(font_measure(FONT_UI_M, chord_source_title(source)) <= CHORD_NAME_W);
    for (int style = 0; style < sc_style_count(); ++style)
        for (int i = 0; i < sc_style_prog_count(style); ++i) {
            const int source = sc_style_prog_at(style, i);
            CHECK(font_measure(FONT_UI_M, chord_source_title(source)) <= CHORD_NAME_W);
            CHECK(chord_source_home(source, key, tempo));
            CHECK(CHORD_SIDE_X + font_measure(FONT_UI_M, key) + 12 <= end - font_measure(FONT_UI_M, tempo));
            bars_text(chord_source_16ths(source), bars, sizeof bars);
            CHECK(font_measure(FONT_UI_M, bars) <= CHORD_BARS_W);
            CHECK(style_prog_note(source) && lines_of(style_prog_note(source), 640 - 60) <= CHORD_NOTE_LINES);
        }
    /* with a form, "AABA 32", there is no less room; on the CHORDS row it takes that of the line that waits */
    for (int style = 0; style < sc_style_count(); ++style)
        for (int i = 0; i < sc_style_prog_count(style); ++i)
            CHECK(font_measure(FONT_UI_M, chord_source_look((chord_key){ 0, 0 }, sc_style_prog_at(style, i))->length) <= CHORD_BARS_W);
    static const char *const form[] = { "AABA 32", "ABAB 32", "AAB 24", "AB 32", "ABAC 32", "AABB 32", "ABC 32" };
    for (size_t i = 0; i < sizeof form / sizeof form[0]; ++i)
        CHECK(font_measure(FONT_UI_M, form[i]) <= CHORD_BARS_W);
    CHECK(font_measure(FONT_UI_M, "CACACACA 32 bars") <= font_measure(FONT_UI_M, "FROM THE NEXT BAR"));
    CHECK(!style_prog_note(0) && !style_prog_note(CHORD_SOURCE_EMPTY));
}

/* Wrapped text has every word once and in order, however wide the window and however short the buffer a line
 * is copied to. */
static void wraps(const char *s, int w, size_t cap)
{
    char part[400], all[400] = "", want[400] = "";
    size_t n = 0, m = 0;
    for (const char *p = s; *p; ++p)
        if (*p != ' ')
            want[m++] = *p;
    while (s && *s) {
        s = font_line_take(FONT_UI_M, s, w, part, cap);
        CHECK(s && strlen(part) < cap && font_measure(FONT_UI_M, part) <= w);
        for (const char *p = part; s && *p; ++p)
            if (*p != ' ')
                all[n++] = *p;
    }
    CHECK(!strcmp(all, want));
}

/* A buffer of no size takes nothing and is not written to, and one of a single byte has room only for the end. */
static void no_room(void)
{
    char part[2] = "x";
    CHECK(font_line_take(FONT_UI_M, "two words", 400, part, 0) == NULL);
    CHECK(part[0] == 'x');
    CHECK(font_line_take(FONT_UI_M, "two words", 400, part, 1) == NULL);
    CHECK(part[0] == 'x');
}

static void test_wrap(void)
{
    static const int wide[] = { 640, 720, 960, 1280, 1920 };
    static const size_t caps[] = { 400, 96, 24 };
    char line[400], out[16];
    int longest = 0;
    for (size_t i = 0; i < sizeof wide / sizeof wide[0]; ++i)
        for (size_t c = 0; c < sizeof caps / sizeof caps[0]; ++c)
            for (int style = 0; style < sc_style_count(); ++style)
                for (int k = 0; k < sc_style_prog_count(style); ++k) {
                    const int source = sc_style_prog_at(style, k);
                    snprintf(line, sizeof line, "IN F# MIXOLYDIAN:  %s",
                             chord_source_look((chord_key){ 6, (uint8_t)chord_source_mode(source) }, source)->chords);
                    const int n = font_line(FONT_UI_M, line, wide[i] - 60);
                    longest = n > longest ? n : longest;
                    wraps(line, wide[i] - 60, caps[c]);
                    wraps(style_prog_note(source), wide[i] - 60, caps[c]);
                }
    CHECK(longest > 96); /* or the wide ones prove nothing */
    CHECK(!font_line_take(FONT_UI_M, "C", 1, out, sizeof out));
    wraps("Abcdefghijklmnopqrstuvwxyzabcdefghijkl", 580, 16); /* a word longer than the buffer */
    no_room();
}

int main(void)
{
    static const int size[][2] = { { 640, 480 }, { 720, 480 }, { 720, 720 } };
    for (size_t i = 0; i < sizeof size / sizeof size[0]; ++i) {
        chords_places p;
        chords_places_make(&p, size[i][0], size[i][1]);
        CHECK(p.tile_y + 3 * p.tile_h <= p.line_y + 6);
        chords_box first; /* a volume meter of 7 cells starts under its middle and ends in the name's room */
        const int top = chords_volume_y(&p, 112);
        CHECK(chords_slot_box(&p, 1, 0, 0, &first) && top > first.y + first.h * 3 / 4 && top + 112 < p.big_y + p.big_h / 2);
        test_slots(&p);
        test_texts(&p);
    }
    test_list();
    test_wrap();
    printf("test_chords_shape: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
