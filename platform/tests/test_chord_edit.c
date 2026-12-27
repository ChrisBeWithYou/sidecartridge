/* Writing a progression: the chords on the buttons, the cursor, the colours, undo, the detail
 * view, and what a press means. Plain C, no SDL. */
#include "bindings.h"
#include "chord_edit.h"
#include "chord_keys.h"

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

#define SAME(want, got)                                                           \
    do {                                                                          \
        const char *got_ = (got);                                                 \
        ++checks;                                                                 \
        if (strcmp(got_, want) != 0) {                                            \
            ++failures;                                                           \
            printf("%s:%d: wanted \"%s\", got \"%s\"\n", __FILE__, __LINE__, want, got_); \
        }                                                                         \
    } while (0)

enum { S = BTN_SOUTH, W = BTN_WEST, E = BTN_EAST, N = BTN_NORTH };
static const int faces[4] = { S, W, E, N };
static chord_edit ed;

/* The whole progression in words. */
static const char *loop(void)
{
    static char text[CHORD_SLOTS * (SC_SYMBOL_MAX + 1)];
    size_t n = 0;
    text[0] = '\0';
    for (int i = 0; i < ed.now.count; ++i) {
        char s[SC_SYMBOL_MAX];
        sc_chord_symbol(&ed.now.chord[i], ed.now.key_root, ed.now.key_mode, SC_SYMBOL_FULL, s, NULL);
        n += (size_t)snprintf(text + n, sizeof text - n, "%s%s", i ? " " : "", s);
    }
    return text;
}

static const char *bank_text(int mode, int bank, int borrowed, int colour)
{
    static char text[80];
    size_t n = 0;
    for (int i = 0; i < 4; ++i) {
        sc_slot f;
        char s[SC_SYMBOL_MAX] = ".";
        const chord_key key = { 0, (uint8_t)mode };
        if (chord_on_face(key, bank, faces[i], borrowed, colour, &f))
            chord_name(key, &f, SC_SYMBOL_GRID, s);
        n += (size_t)snprintf(text + n, sizeof text - n, "%s%s", i ? " " : "", s);
    }
    return text;
}

static void empty(int root, int mode)
{
    chord_edit_init(&ed);
    while (ed.now.count)
        chord_delete(&ed);
    ed.now.key_root = (uint8_t)root;
    ed.now.key_mode = (uint8_t)mode;
    ed.undos = ed.redos = 0;
}

static chord_result put(int button, int colour)
{
    sc_chord heard;
    return chord_place(&ed, button, ed.bank, 0, colour, &heard);
}

static chord_result put_from(int button, int bank, int borrowed)
{
    sc_chord heard;
    return chord_place(&ed, button, bank, borrowed, 0, &heard);
}

static void test_banks(void)
{
    /* South, West, East, North in C: section 6 of chord-input.md, row by row */
    static const struct { int mode; const char *a, *b, *other_a, *other_b; } k[] = {
        { SC_MODE_MAJOR, "C F G Am", "Dm Bdim Em Bb", "Cm Fm Gm Ab", "Ddim Bb Eb ." },
        { SC_MODE_MINOR, "Cm Fm Gm Ab", "Ddim Bb Eb Db", "C F G Am", "Dm Bdim Em ." },
        { SC_MODE_DORIAN, "Cm F Gm Adim", "Dm Bb Eb Db", "C . G Am", ". Bdim Em ." },
        { SC_MODE_PHRYGIAN, "Cm Fm Gdim Ab", "Db Bbm Eb G", "C F G Am", "Dm Bdim Em ." },
        { SC_MODE_LYDIAN, "C F#dim G Am", "D Bm Em Bb", "Cm Fm Gm Ab", "Ddim Bb Eb ." },
        { SC_MODE_MIXOLYDIAN, "C F Gm Am", "Dm Bb Edim Fm", "Cm Fm . Ab", "Ddim . Eb ." },
        { SC_MODE_HARMONIC_MINOR, "Cm Fm G Ab", "Ddim Bdim Ebaug Db", ". . Gm .", ". Bb Eb ." },
        { SC_MODE_MELODIC_MINOR, "Cm F G Adim", "Dm Bdim Ebaug Bb", ". Fm Gm Ab", "Ddim Bb Eb ." },
        { SC_MODE_LOCRIAN, "Cdim Fm Gb Ab", "Db Bbm Ebm Bb", "Cm . Gm .", "Ddim Bb Eb ." }
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) {
        SAME(k[i].a, bank_text(k[i].mode, 0, 0, 0));
        SAME(k[i].b, bank_text(k[i].mode, 1, 0, 0));
        SAME(k[i].other_a, bank_text(k[i].mode, 0, 1, 0));
        SAME(k[i].other_b, bank_text(k[i].mode, 1, 1, 0));
    }
    SAME("Cmaj7 Fmaj7 G7 Am7", bank_text(0, 0, 0, COLOUR_SEVENTH));
    SAME("Csus4 Fsus4 Gsus4 Asus4", bank_text(0, 0, 0, COLOUR_SUS));
    SAME("Cmaj9 Fmaj9 G9 Am9", bank_text(0, 0, 0, COLOUR_NINTH));
    SAME("C7 F7 G7 A7", bank_text(0, 0, 0, COLOUR_LEAD));
    SAME("Cm7 Fm7 G7 Abmaj7", bank_text(SC_MODE_MINOR, 0, 0, COLOUR_SEVENTH));
    SAME("Dm7 Bbmaj7 Ebmaj7 Dbmaj7", bank_text(SC_MODE_DORIAN, 1, 0, COLOUR_SEVENTH));

    /* where a dominant wants to go */
    static const char *const to[4] = { "F", "Bb", "C", "Dm" };
    for (int i = 0; i < 4; ++i) {
        sc_slot f;
        char s[SC_SYMBOL_MAX];
        CHECK(chord_on_face((chord_key){ 0, 0 }, 0, faces[i], 0, COLOUR_LEAD, &f));
        chord_target_name((chord_key){ 0, 0 }, &f, s);
        SAME(to[i], s);
    }
    sc_slot f;
    CHECK(!chord_on_face((chord_key){ 0, 0 }, 0, BTN_L1, 0, 0, &f));
    CHECK(!chord_on_face((chord_key){ 0, 0 }, 1, N, 1, 0, &f)); /* the eighth has no other side */
}

static void test_loops(void)
{
    /* the test loops of chord-input.md, section 2 */
    empty(0, SC_MODE_MAJOR);
    CHECK(put(S, 0) == CHORD_DONE && put(E, 0) == CHORD_DONE);
    put(N, 0), put(W, 0);
    SAME("C G Am F", loop());
    CHECK(ed.cursor == 3 && ed.advance && ed.undos == 4 && chord_edit_bars16(&ed) == 64);

    empty(0, SC_MODE_MAJOR);
    put_from(S, 1, 0);
    chord_part(&ed, COLOUR_SEVENTH);
    put(E, COLOUR_SEVENTH), put(S, COLOUR_SEVENTH), put(N, COLOUR_SEVENTH);
    SAME("Dm7 G7 Cmaj7 Am7", loop());

    empty(0, SC_MODE_MINOR);
    put(S, 0), put(N, 0), put_from(E, 1, 0), put_from(W, 1, 0);
    SAME("Cm Ab Eb Bb", loop());

    empty(0, SC_MODE_MAJOR);
    put(S, 0), put(W, 0), put_from(W, 0, 1), put(S, 0);
    SAME("C F Fm C", loop());

    empty(0, SC_MODE_MAJOR);
    put(S, COLOUR_NINTH), put(N, COLOUR_NINTH), put_from(S, 1, 0), chord_part(&ed, COLOUR_NINTH);
    put(E, COLOUR_NINTH), chord_part(&ed, COLOUR_SUS);
    SAME("Cmaj9 Am9 Dm9 G9sus4", loop());

    empty(9, SC_MODE_MINOR);
    put(S, 0), put_from(N, 1, 0), put(S, 0), put_from(E, 0, 1);
    SAME("Am Bb Am E", loop());

    /* i7 three times, then the last one planed up a half step in the detail view */
    empty(0, SC_MODE_MINOR);
    for (int i = 0; i < 4; ++i)
        put(S, COLOUR_SEVENTH);
    chord_detail_toggle(&ed);
    CHECK(chord_detail_half(&ed, 1) == CHORD_DONE);
    chord_detail_toggle(&ed);
    SAME("Cm7 Cm7 Cm7 C#m7", loop());
    CHECK(ed.cursor == 3 && ed.advance);
}

/* The rounds of L2 with a direction, spelled out. */
static void round_of(int colour, const char *want)
{
    static char text[8 * SC_SYMBOL_MAX];
    const char *was = loop();
    size_t n = (size_t)snprintf(text, sizeof text, "%s", was);
    char first[64];
    snprintf(first, sizeof first, "%s", was);
    for (int i = 0; i < 6; ++i) {
        sc_slot f;
        char offered[SC_SYMBOL_MAX];
        const int any = chord_part_offer(&ed, colour, &f);
        const chord_result r = chord_part(&ed, colour);
        CHECK((r == CHORD_DONE) == any);
        if (!any)
            break;
        chord_name(chord_edit_key(&ed), &f, SC_SYMBOL_FULL, offered);
        SAME(offered, loop()); /* what was promised */
        n += (size_t)snprintf(text + n, sizeof text - n, " %s", loop());
        if (!strcmp(first, loop()))
            break;
    }
    SAME(want, text);
}

static void one(int mode, int button, int bank, int borrowed, int colour)
{
    sc_chord heard;
    empty(0, mode);
    chord_place(&ed, button, bank, borrowed, colour, &heard);
}

static void test_parts(void)
{
    one(0, S, 0, 0, 0);
    round_of(COLOUR_SEVENTH, "C Cmaj7 C6 C");
    round_of(COLOUR_SUS, "C Csus4 Csus2 C5 C");
    round_of(COLOUR_NINTH, "C Cmaj9 Cadd9 C");
    round_of(COLOUR_LEAD, "C C7 Gb7 C");
    one(0, N, 0, 0, 0);
    round_of(COLOUR_SEVENTH, "Am Am7 Am6 Am");
    one(0, W, 1, 0, 0);
    round_of(COLOUR_SEVENTH, "Bdim Bm7b5 Bdim7 Bdim");
    one(SC_MODE_HARMONIC_MINOR, W, 1, 0, 0);
    round_of(COLOUR_SEVENTH, "Bdim Bdim7 Bdim"); /* the sixth would be the same chord */
    one(SC_MODE_MINOR, E, 0, 0, 0);
    round_of(COLOUR_SEVENTH, "Gm G7 Gm6 Gm");

    /* placed in a colour: the round goes on from there and ends at the plain chord */
    one(0, S, 0, 0, COLOUR_SUS);
    chord_part(&ed, COLOUR_SUS), chord_part(&ed, COLOUR_SUS);
    SAME("C5", loop());
    CHECK(chord_part(&ed, COLOUR_SEVENTH) == CHORD_NOTHING && chord_part(&ed, COLOUR_LEAD) == CHORD_NOTHING &&
          chord_part(&ed, COLOUR_NINTH) == CHORD_NOTHING); /* nothing to colour on a power chord */
    chord_part(&ed, COLOUR_SUS);
    SAME("C", loop());
    one(0, E, 0, 0, COLOUR_LEAD);
    chord_part(&ed, COLOUR_LEAD);
    SAME("Db7", loop());
    CHECK(ed.now.chord[0].h[0] == 0x29 && ed.now.chord[0].h[1] == 0x08); /* bII, stated major, b7 */
    chord_part(&ed, COLOUR_LEAD);
    SAME("G", loop());
    one(0, S, 0, 0, COLOUR_NINTH);
    chord_part(&ed, COLOUR_NINTH), chord_part(&ed, COLOUR_NINTH);
    SAME("C", loop());

    /* a part leaves the others alone, and a borrowed root too */
    one(0, W, 0, 1, 0);
    round_of(COLOUR_SUS, "Fm Fsus4 Fsus2 F5 Fm");
    chord_part(&ed, COLOUR_SEVENTH), chord_part(&ed, COLOUR_SUS);
    SAME("F7sus4", loop());
    chord_part(&ed, COLOUR_SUS), chord_part(&ed, COLOUR_SUS), chord_part(&ed, COLOUR_SUS);
    SAME("Fm7", loop()); /* the seventh is back after the power chord */
    one(0, N, 0, 1, 0);
    chord_part(&ed, COLOUR_SEVENTH);
    SAME("Abmaj7", loop());
    one(0, S, 0, 0, COLOUR_SEVENTH);
    round_of(COLOUR_NINTH, "Cmaj7 Cmaj9 Cadd9 Cmaj7"); /* the seventh comes back */
    one(0, S, 0, 0, COLOUR_SUS);
    chord_part(&ed, COLOUR_LEAD);
    SAME("C7sus4", loop());

    /* spelled in every key and mode as the model says: never two signs, always a valid slot */
    for (int mode = 0; mode < SC_MODE_COUNT; ++mode)
        for (int root = 0; root < 12; ++root)
            for (int i = 0; i < 8; ++i) {
                empty(root, mode);
                put_from(faces[i & 3], i >> 2, 0);
                sc_harmony_frame a, b;
                sc_harmony_compile_one((uint8_t)root, (uint8_t)mode, &ed.now.chord[0], NULL, &a);
                chord_part(&ed, COLOUR_LEAD), chord_part(&ed, COLOUR_LEAD);
                sc_harmony_compile_one((uint8_t)root, (uint8_t)mode, &ed.now.chord[0], NULL, &b);
                CHECK(sc_slot_valid(ed.now.chord[0].h) && (b.root_pc + 12 - a.root_pc) % 12 % 6 == 0);
                CHECK(!strstr(loop(), "##") && !strstr(loop(), "bb"));
            }

    empty(0, 0);
    CHECK(chord_part(&ed, COLOUR_SUS) == CHORD_NO_SLOT && chord_delete(&ed) == CHORD_NO_SLOT && !ed.undos);
}

static void test_cursor(void)
{
    chord_edit_init(&ed);
    CHECK(ed.now.count == 4 && ed.cursor == 0 && !ed.advance && ed.now.source == -1);
    put(S, 0);
    CHECK(ed.now.count == 4 && ed.cursor == 0 && ed.advance && chord_edit_target(&ed) == 1);
    put(S, 0);
    CHECK(ed.now.count == 4 && ed.cursor == 1);
    chord_move(&ed, BTN_LEFT);
    CHECK(ed.cursor == 0 && !ed.advance && chord_edit_target(&ed) == 0);
    chord_move(&ed, BTN_LEFT);
    CHECK(ed.cursor == 0);
    for (int i = 0; i < 9; ++i)
        chord_move(&ed, BTN_RIGHT);
    CHECK(ed.cursor == 4 && chord_edit_slot(&ed) == -1); /* one past the last, no further */
    chord_move(&ed, BTN_DOWN);
    CHECK(ed.cursor == 4); /* there is no other row yet */
    put(W, 0);
    chord_move(&ed, BTN_LEFT);
    chord_move(&ed, BTN_RIGHT);
    CHECK(!ed.advance && chord_edit_target(&ed) == 4);
    for (int i = 5; i < CHORD_SLOTS; ++i) {
        ed.cursor = ed.now.count, ed.advance = 0;
        CHECK(put(S, 0) == CHORD_DONE);
        CHECK(ed.now.count == i + 1 && ed.cursor == i);
    }
    /* full: heard, not written */
    const chord_song was = ed.now;
    const int undos = ed.undos;
    sc_chord heard;
    CHECK(chord_place(&ed, N, 0, 0, 0, &heard) == CHORD_FULL && heard.h[0] == 5);
    CHECK(chord_recolour(&ed, COLOUR_SEVENTH, &heard) == CHORD_FULL && sc_slot_seventh_auto(heard.h));
    CHECK(!memcmp(&was, &ed.now, sizeof was) && ed.undos == undos && ed.cursor == 31);
    CHECK(chord_edit_room(&ed) == CHORD_FULL);
    chord_move(&ed, BTN_RIGHT);
    CHECK(ed.cursor == 31 && put(N, 0) == CHORD_DONE && ed.now.count == 32);
    /* up through the four rows, over the page's edge, and down again */
    static const int rows[] = { 23, 15, 7, 7 }, back[] = { 15, 23, 31, 31 };
    for (int i = 0; i < 4; ++i) {
        chord_move(&ed, BTN_UP);
        CHECK(ed.cursor == rows[i]);
    }
    for (int i = 0; i < 4; ++i) {
        chord_move(&ed, BTN_DOWN);
        CHECK(ed.cursor == back[i]);
    }
    ed.cursor = 15;
    chord_move(&ed, BTN_RIGHT);
    CHECK(ed.cursor == 16);
    chord_move(&ed, BTN_LEFT);
    CHECK(ed.cursor == 15);
    ed.cursor = 14;
    for (int i = 0; i < 13; ++i)
        chord_delete(&ed);
    CHECK(ed.now.count == 19 && ed.cursor == 14);
    chord_move(&ed, BTN_DOWN); /* the next row is shorter: to its end, the empty slot */
    CHECK(ed.cursor == 19 && chord_edit_slot(&ed) == -1);
    chord_move(&ed, BTN_DOWN);
    CHECK(ed.cursor == 19);
    CHECK(chord_delete(&ed) == CHORD_NO_SLOT);
}

static void test_undo(void)
{
    sc_chord heard;
    empty(0, 0);
    CHECK(!chord_undo(&ed) && !chord_redo(&ed));
    put(S, 0);
    CHECK(chord_recolour(&ed, COLOUR_SEVENTH, &heard) == CHORD_DONE);
    SAME("Cmaj7", loop());
    CHECK(ed.undos == 1); /* one step for the chord and its late colour */
    put(W, 0), put(E, 0), put(N, 0);
    chord_move(&ed, BTN_LEFT), chord_move(&ed, BTN_LEFT);
    chord_delete(&ed);
    SAME("Cmaj7 G Am", loop());
    CHECK(ed.cursor == 1 && !ed.advance);
    CHECK(chord_undo(&ed));
    SAME("Cmaj7 F G Am", loop());
    CHECK(ed.cursor == 1);
    CHECK(chord_undo(&ed) && ed.cursor == 3 && ed.now.count == 3 && !ed.advance);
    CHECK(chord_undo(&ed) && chord_undo(&ed) && chord_undo(&ed) && !chord_undo(&ed));
    CHECK(ed.now.count == 0 && ed.cursor == 0);
    CHECK(chord_redo(&ed) && ed.cursor == 0 && ed.advance);
    SAME("Cmaj7", loop());
    for (int i = 0; i < 4; ++i)
        CHECK(chord_redo(&ed));
    SAME("Cmaj7 G Am", loop());
    CHECK(!chord_redo(&ed));
    chord_undo(&ed);
    put(S, 0); /* a new edit ends the way forward */
    CHECK(!chord_redo(&ed));

    /* the bank is not an edit; stepping back and forth never loses a part's round */
    const int undos = ed.undos;
    chord_lock(&ed);
    CHECK(ed.bank == 1 && ed.undos == undos);
    chord_lock(&ed);
    one(0, S, 0, 0, 0);
    chord_part(&ed, COLOUR_LEAD), chord_part(&ed, COLOUR_LEAD);
    chord_undo(&ed);
    chord_part(&ed, COLOUR_LEAD), chord_part(&ed, COLOUR_LEAD);
    SAME("C", loop());

    /* 64 steps and no more, each of them exact, there and back twice */
    static chord_song seen[101];
    empty(0, 0);
    seen[0] = ed.now;
    for (int i = 1; i <= 100; ++i) {
        ed.cursor = i % (ed.now.count + 1) % CHORD_SLOTS;
        ed.advance = 0;
        put_from(faces[i & 3], (i >> 2) & 1, 0);
        seen[i] = ed.now;
    }
    for (int pass = 0; pass < 2; ++pass) {
        int n = 0, ok = 1;
        while (chord_undo(&ed))
            ok &= !memcmp(&ed.now, &seen[100 - ++n], sizeof ed.now);
        CHECK(ok && n == CHORD_HISTORY);
        n = 100 - n;
        while (chord_redo(&ed))
            ok &= !memcmp(&ed.now, &seen[++n], sizeof ed.now);
        CHECK(ok && n == 100);
    }
}

static void test_load(void)
{
    /* what the band gets is what it always got */
    static sc_song a, b;
    chord_edit_init(&ed);
    for (int p = -1; p < sc_progression_count(); ++p) {
        memset(&a, 0, sizeof a);
        sc_song_demo(&a);
        b = a;
        if (p >= 0)
            sc_song_apply_progression(&a, p);
        chord_load(&ed, p);
        chord_edit_apply(&ed, &b);
        sc_song_compile(&b);
        CHECK(!memcmp(&a, &b, sizeof a) && ed.now.source == p);
    }
    CHECK(ed.undos == 1); /* leafing is one step */
    empty(5, SC_MODE_MINOR);
    put(S, 0);
    chord_load(&ed, 3), chord_load(&ed, 4);
    CHECK(ed.now.key_root == 5 && ed.cursor == 0 && !ed.advance && ed.now.source == 4);
    chord_undo(&ed);
    SAME("Fm", loop());
    CHECK(ed.now.key_mode == SC_MODE_MINOR && ed.now.source == -1);
    chord_redo(&ed);
    CHECK(ed.now.source == 4);

    /* those of the styles, whose numbers are far above */
    int own = 0;
    for (int style = 0; style < sc_style_count(); ++style)
        for (int i = 0; i < sc_style_prog_count(style); ++i, ++own) {
            const int source = sc_style_prog_at(style, i);
            sc_style_prog p;
            CHECK(sc_style_prog_info(source, &p));
            memset(&a, 0, sizeof a);
            sc_song_demo(&a);
            b = a;
            sc_song_apply_style_prog(&a, source, false);
            chord_load(&ed, source);
            ed.now.key_root = a.key_root;
            chord_edit_apply(&ed, &b);
            sc_song_compile(&b);
            CHECK(!memcmp(&a, &b, sizeof a) && ed.now.source == source && chord_edit_as_loaded(&ed));
            CHECK(!strcmp(chord_source_name(source), p.id) && chord_source_16ths(source) == p.bars * 16);
            chord_edit_open(&ed, &a, source); /* as a saved song brings it back */
            CHECK(ed.now.source == source && chord_edit_as_loaded(&ed));
            ed.now.chord[0].length_16ths++;
            CHECK(!chord_edit_as_loaded(&ed));
            CHECK(chord_source_find(p.id) == source);
        }
    CHECK(own > 127);

    /* a chord that came as a dominant keeps its round: itself and its substitute */
    for (int p = 0; p < sc_progression_count(); ++p) {
        chord_load(&ed, p);
        for (int i = 0; i < ed.now.count; ++i)
            for (int c = COLOUR_SEVENTH; c < COLOUR_COUNT; ++c) {
                ed.cursor = i;
                for (int k = 0; k < 5; ++k)
                    chord_part(&ed, c);
                CHECK(sc_slot_valid(ed.now.chord[i].h));
            }
    }
}

static const char *cell(int row, int column)
{
    static char text[SC_SYMBOL_MAX + 8];
    chord_detail_text(&ed, row, column, text, sizeof text);
    return text;
}

static void test_detail(void)
{
    empty(0, 0);
    put(S, 0), put(E, 0);
    const int undos = ed.undos;
    chord_detail_toggle(&ed);
    CHECK(ed.detail && ed.cursor == 1 && ed.column == COL_ROOT && !ed.on_key);
    SAME("G", cell(1, COL_ROOT));
    SAME("auto", cell(1, COL_TRIAD));
    SAME("-", cell(1, COL_SEVENTH));
    SAME("root", cell(1, COL_BASS));
    SAME("1 bar", cell(1, COL_LENGTH));
    chord_detail_move(&ed, BTN_RIGHT), chord_detail_move(&ed, BTN_RIGHT);
    CHECK(ed.column == COL_SEVENTH);
    chord_detail_change(&ed, 1), chord_detail_change(&ed, 1), chord_detail_change(&ed, 1);
    SAME("C Gmaj7", loop());
    CHECK(ed.undos == undos + 1); /* the same cell again is the same step */
    chord_detail_reset(&ed);
    SAME("C G7", loop());
    chord_detail_change(&ed, -1);
    CHECK(ed.undos == undos); /* back where it was: nothing to undo */
    chord_detail_move(&ed, BTN_RIGHT);
    for (int i = 0; i < 5; ++i)
        chord_detail_change(&ed, 1);
    SAME("C G(#11)", loop());
    chord_undo(&ed);
    SAME("C G", loop());
    CHECK(ed.detail && ed.cursor == 1);
    while (ed.column != COL_BASS)
        chord_detail_move(&ed, BTN_RIGHT);
    for (int i = 0; i < 4; ++i)
        chord_detail_change(&ed, 1);
    SAME("C G/B", loop());
    SAME("B", cell(1, COL_BASS));
    chord_detail_move(&ed, BTN_RIGHT);
    chord_detail_change(&ed, 1);
    SAME("2 bars", cell(1, COL_LENGTH));
    CHECK(chord_edit_bars16(&ed) == 48);
    CHECK(chord_detail_copy(&ed) == CHORD_DONE);
    SAME("C G/B G/B", loop());
    CHECK(ed.cursor == 2 && ed.now.chord[2].length_16ths == 32);

    /* round: the key line, the slots, the key line */
    chord_detail_move(&ed, BTN_DOWN);
    CHECK(ed.on_key && ed.column == 0);
    SAME("C", cell(-1, 0));
    SAME("MAJOR", cell(-1, 1));
    const int before = ed.undos;
    for (int i = 0; i < 3; ++i)
        chord_detail_change(&ed, -1);
    SAME("A E/G# E/G#", loop());
    CHECK(ed.undos == before + 1);
    chord_detail_move(&ed, BTN_RIGHT);
    chord_detail_change(&ed, 1);
    SAME("Am Em/G# Em/G#", loop()); /* the bass is stored as so many half steps */
    CHECK(ed.undos == before + 2 && ed.now.key_mode == SC_MODE_MINOR);
    CHECK(chord_detail_copy(&ed) == CHORD_NO_SLOT && chord_delete(&ed) == CHORD_NO_SLOT &&
          chord_detail_half(&ed, 1) == CHORD_NO_SLOT && chord_detail_reset(&ed) == CHORD_NOTHING);
    chord_undo(&ed), chord_undo(&ed);
    SAME("C G/B G/B", loop());
    CHECK(ed.on_key);
    chord_detail_key(&ed);
    CHECK(!ed.on_key && ed.cursor == 2);
    chord_delete(&ed);
    CHECK(ed.cursor == 1); /* the view has no empty row */
    chord_delete(&ed), chord_delete(&ed);
    CHECK(ed.on_key && !ed.now.count);
    chord_detail_key(&ed), chord_detail_move(&ed, BTN_DOWN);
    CHECK(ed.on_key);
    chord_undo(&ed);
    CHECK(!ed.on_key && ed.now.count == 1);
    chord_detail_toggle(&ed);
    chord_move(&ed, BTN_RIGHT);
    chord_detail_toggle(&ed);
    CHECK(ed.on_key); /* opened on the empty slot */
    chord_detail_toggle(&ed);

    /* every value of every cell is a chord that has a name */
    for (int col = 0; col < COL_COUNT; ++col)
        for (int triad = 0; triad < 9; ++triad) {
            one(SC_MODE_DORIAN, N, 0, 0, COLOUR_SEVENTH);
            chord_detail_toggle(&ed);
            ed.column = COL_TRIAD;
            for (int i = 0; i < triad; ++i)
                chord_detail_change(&ed, 1);
            const chord_song was = ed.now;
            ed.column = col;
            for (int i = 0; i < 24; ++i) {
                const chord_result r = chord_detail_change(&ed, 1);
                CHECK(r != CHORD_NO_SLOT && sc_slot_valid(ed.now.chord[0].h) && loop()[0] && cell(0, col)[0]);
            }
            for (int i = 0; i < 24; ++i)
                chord_detail_change(&ed, -1);
            if (col != COL_TRIAD && col != COL_ROOT)
                CHECK(!memcmp(was.chord[0].h, ed.now.chord[0].h, 4));
        }
    /* twelve half steps lead home, in every key; on the way it stays the same chord */
    for (int mode = 0; mode < SC_MODE_COUNT; ++mode)
        for (int root = 0; root < 12; ++root) {
            empty(root, mode);
            put(N, COLOUR_SEVENTH);
            sc_harmony_frame a, b;
            sc_harmony_compile_one((uint8_t)root, (uint8_t)mode, &ed.now.chord[0], NULL, &a);
            for (int i = 1; i <= 12; ++i) {
                chord_detail_half(&ed, 1);
                sc_harmony_compile_one((uint8_t)root, (uint8_t)mode, &ed.now.chord[0], NULL, &b);
                CHECK(b.root_pc == (a.root_pc + i) % 12 && b.stated_mask == a.stated_mask);
            }
        }
}

/* ---- Lengths and limits ---------------------------------------------------------------------- */

static const char *said(void (*f)(int, char *, size_t), int n)
{
    static char text[32];
    f(n, text, sizeof text);
    return text;
}

static void lengths(int count, const int *l)
{
    static sc_song none;
    chord_edit_open(&ed, &none, -1);
    ed.now.count = (uint8_t)count;
    for (int i = 0; i < count; ++i) {
        const sc_slot f = { 0 };
        ed.now.chord[i] = chord_make(&f);
        ed.now.chord[i].length_16ths = (uint16_t)l[i];
    }
}

/* What the screen says of a loop is what the engine plays: at 120 a 16th is 6000 frames. */
static void as_played(void)
{
    static sc_song s;
    sc_song_demo(&s);
    s.tempo_bpm = 120.0f;
    chord_edit_apply(&ed, &s);
    sc_song_compile(&s);
    CHECK(sc_song_loop_frames(&s, 48000) == (uint64_t)chord_edit_bars16(&ed) * 6000u);
}

static void test_lengths(void)
{
    printf("the undo history: %u bytes, a step %u\n", (unsigned)sizeof ed.step, (unsigned)sizeof ed.step[0]);
    SAME("0 bars", said(bars_text, 0));
    SAME("1 bar", said(bars_text, 16));
    SAME("32 bars", said(bars_text, 512));
    SAME("1 beat", said(bars_text, 4));
    SAME("1 bar 2 beats", said(bars_text, 24));
    SAME("2 bars 3/8", said(bars_text, 38));
    SAME("7/16", said(bars_text, 7));
    SAME("1/16", said(length_text, 1));
    SAME("1/8", said(length_text, 2));
    SAME("1/2 bar", said(length_text, 8));
    SAME("6 beats", said(length_text, 24));
    SAME("19/16", said(length_text, 19));
    SAME("32 bars", said(length_text, 512));
    SAME("", said(length_mark, 16));
    SAME("3/4", said(length_mark, 12));
    SAME("x4", said(length_mark, 64));
    SAME("5/4", said(length_mark, 20));
    static char seen[513][16];
    for (int n = 0; n <= 512; ++n) { /* exact: no two lengths look the same */
        length_text(n, seen[n], sizeof seen[n]);
        for (int k = 0; k < n; ++k)
            CHECK(strcmp(seen[k], seen[n]) != 0);
    }

    /* every built-in, and odd ones */
    for (int p = -1; p < sc_progression_count(); ++p) {
        chord_load(&ed, p);
        as_played();
        CHECK(chord_source_16ths(p) == chord_edit_bars16(&ed));
    }
    lengths(3, (const int[]){ 7, 24, 3 });
    as_played();
    lengths(3, (const int[]){ 400, 400, 1 }); /* a file may say so; the engine cuts it */
    as_played();
    CHECK(chord_edit_bars16(&ed) == 512);
    lengths(2, (const int[]){ 0, 0 });
    as_played();

    /* a new chord is as long as the one before it, the first a bar; one that is replaced keeps its own */
    empty(0, 0);
    put(S, 0);
    CHECK(ed.now.chord[0].length_16ths == 16);
    ed.now.chord[0].length_16ths = 6;
    put(W, 0), put(E, 0);
    CHECK(ed.now.chord[1].length_16ths == 6 && ed.now.chord[2].length_16ths == 6);
    ed.now.chord[1].length_16ths = 20;
    ed.cursor = 1, ed.advance = 0;
    put(N, 0);
    CHECK(ed.now.chord[1].length_16ths == 20);

    /* 32 bars: no chord, no copy, no longer length; less is always possible */
    sc_chord heard;
    lengths(4, (const int[]){ 128, 128, 128, 127 });
    ed.cursor = 4;
    chord_song was = ed.now;
    CHECK(chord_edit_room(&ed) == CHORD_LONG && chord_place(&ed, S, 0, 0, 0, &heard) == CHORD_LONG && heard.h[0] == 0);
    CHECK(chord_recolour(&ed, COLOUR_SEVENTH, &heard) == CHORD_LONG);
    ed.cursor = 3;
    CHECK(chord_edit_room(&ed) == CHORD_DONE); /* it would replace this one */
    chord_detail_toggle(&ed);
    ed.column = COL_LENGTH;
    CHECK(chord_detail_copy(&ed) == CHORD_LONG && !memcmp(&was, &ed.now, sizeof was) && !ed.undos);
    CHECK(chord_detail_change(&ed, 1) == CHORD_DONE && ed.now.chord[3].length_16ths == 128 && chord_edit_bars16(&ed) == 512);
    was = ed.now;
    CHECK(chord_detail_change(&ed, 1) == CHORD_LONG && !memcmp(&was, &ed.now, sizeof was));
    CHECK(chord_detail_change(&ed, -1) == CHORD_DONE && ed.now.chord[3].length_16ths == 127); /* its own is a stop */
    CHECK(chord_detail_change(&ed, -1) == CHORD_DONE && ed.now.chord[3].length_16ths == 64);
    CHECK(chord_detail_copy(&ed) == CHORD_DONE && ed.now.chord[4].length_16ths == 64);
    CHECK(chord_detail_copy(&ed) == CHORD_LONG);
    lengths(2, (const int[]){ 500, 100 });
    chord_detail_toggle(&ed);
    ed.column = COL_LENGTH;
    CHECK(chord_detail_change(&ed, -1) == CHORD_DONE && chord_detail_reset(&ed) == CHORD_DONE);

    /* the steps of a length: from any there can be, both ways, and home again */
    for (int n = 0; n <= 512; ++n) {
        lengths(1, &n);
        chord_detail_toggle(&ed);
        ed.column = COL_LENGTH;
        int at = n, stops = 0;
        while (chord_detail_change(&ed, 1) == CHORD_DONE) {
            CHECK(ed.now.chord[0].length_16ths > at);
            at = ed.now.chord[0].length_16ths;
            ++stops;
        }
        CHECK(at == 512 && stops <= 10);
        int home = n == 512;
        while (chord_detail_change(&ed, -1) == CHORD_DONE) {
            CHECK(ed.now.chord[0].length_16ths < at);
            at = ed.now.chord[0].length_16ths;
            home |= at == n;
        }
        CHECK(home && at == (n ? 1 : 0));
        while (ed.now.chord[0].length_16ths != n && chord_detail_change(&ed, 1) == CHORD_DONE)
            ;
        CHECK(ed.now.chord[0].length_16ths == n && !ed.undos); /* and it is as if nothing had been */
    }
}

static void test_double(void)
{
    /* any loop with room comes back exactly, pushes and all; the undo knows each press */
    lengths(4, (const int[]){ 16, 7, 24, 0 });
    ed.now.chord[1].push = SC_PUSH_8TH;
    ed.now.chord[2].push = SC_PUSH_QUARTER;
    ed.now.chord[2].top_tone = 1;
    chord_song first = ed.now;
    chord_detail_toggle(&ed);
    chord_detail_key(&ed);
    chord_detail_move(&ed, BTN_LEFT), chord_detail_move(&ed, BTN_LEFT);
    CHECK(ed.on_key && ed.column == KEY_BARS);
    SAME("BARS", chord_column_name(-1, KEY_BARS));
    SAME("2 15/16", cell(-1, KEY_BARS));
    CHECK(chord_detail_change(&ed, -1) == CHORD_ODD && chord_edit_odd(&ed) == 1); /* the second has no half */
    CHECK(!memcmp(&first, &ed.now, sizeof first) && !ed.undos);
    CHECK(chord_detail_reset(&ed) == CHORD_NOTHING);
    CHECK(chord_detail_change(&ed, 1) == CHORD_DONE && chord_edit_bars16(&ed) == 94);
    SAME("7/8", cell(1, COL_LENGTH));
    SAME("3 bars", cell(2, COL_LENGTH));
    CHECK(ed.now.chord[1].push == SC_PUSH_8TH && ed.now.chord[3].length_16ths == 0);
    const chord_song twice = ed.now;
    CHECK(chord_detail_change(&ed, 1) == CHORD_DONE && ed.undos == 2);
    CHECK(chord_detail_change(&ed, -1) == CHORD_DONE && !memcmp(&twice, &ed.now, sizeof twice));
    CHECK(chord_detail_change(&ed, -1) == CHORD_DONE && !memcmp(&first, &ed.now, sizeof first));
    CHECK(ed.undos == 4 && chord_undo(&ed) && !memcmp(&twice, &ed.now, sizeof twice));
    CHECK(chord_undo(&ed) && chord_undo(&ed) && chord_undo(&ed) && !memcmp(&first, &ed.now, sizeof first));
    CHECK(chord_redo(&ed) && !memcmp(&twice, &ed.now, sizeof twice) && ed.on_key && ed.column == KEY_BARS);

    /* up to 32 bars exactly, and no further */
    chord_edit_init(&ed);
    chord_detail_toggle(&ed), chord_detail_key(&ed);
    ed.column = KEY_BARS;
    int doubled = 0;
    while (chord_detail_change(&ed, 1) == CHORD_DONE)
        ++doubled;
    CHECK(doubled == 3 && chord_edit_bars16(&ed) == 512);
    const chord_song full = ed.now;
    CHECK(chord_detail_change(&ed, 1) == CHORD_LONG && !memcmp(&full, &ed.now, sizeof full));
    SAME("32", cell(-1, KEY_BARS));
    int halved = 0;
    while (chord_detail_change(&ed, -1) == CHORD_DONE)
        ++halved;
    CHECK(halved == 7 && chord_edit_bars16(&ed) == 4 && chord_edit_odd(&ed) == 0);
    SAME("1/4", cell(-1, KEY_BARS));

    /* after a half, the next chord is a half too */
    empty(0, 0);
    put(S, 0), put(W, 0);
    chord_detail_toggle(&ed), chord_detail_key(&ed);
    ed.column = KEY_BARS;
    chord_detail_change(&ed, -1);
    chord_detail_toggle(&ed);
    ed.cursor = 2, ed.advance = 0;
    put(E, 0);
    CHECK(ed.now.chord[2].length_16ths == 8 && chord_edit_bars16(&ed) == 24);

    empty(0, 0);
    chord_detail_toggle(&ed);
    ed.column = KEY_BARS;
    SAME("0", cell(-1, KEY_BARS));
    CHECK(ed.on_key && chord_detail_change(&ed, 1) == CHORD_NO_SLOT && !ed.undos);
}

static void test_voicing(void)
{
    for (int p = 0; p < sc_progression_count(); ++p) {
        chord_load(&ed, p);
        for (int i = 0; i < ed.now.count; ++i)
            for (int rich = 0; rich < SC_RICHNESS_LEVELS; ++rich) {
                sc_harmony_frame f;
                uint8_t note[CHORD_VOICES];
                sc_harmony_compile_one(ed.now.key_root, ed.now.key_mode, &ed.now.chord[i], NULL, &f);
                const int n = chord_voicing(&f, rich, note);
                unsigned pcs = 0;
                CHECK(n >= f.tone_count && n <= CHORD_VOICES);
                for (int k = 0; k < n; ++k) {
                    CHECK(note[k] >= 43 && note[k] <= 90);
                    pcs |= 1u << ((note[k] + 12 - f.root_pc) % 12);
                    for (int m = 0; m < k; ++m)
                        CHECK(note[m] != note[k]);
                }
                CHECK((pcs & f.stated_mask) == f.stated_mask);
                CHECK(!(pcs & ~(unsigned)(f.stated_mask | f.add_mask[rich] | (1u << f.bass_iv))));
            }
    }
}

/* ---- What is heard while an edit waits ---------------------------------------------------- */

/* Where each chord of the heard song is in the progression now, "-" = nowhere. */
static const char *sounding(const sc_song *heard)
{
    static char text[4 * CHORD_SLOTS];
    size_t n = 0;
    text[0] = '\0';
    for (int i = 0; i < heard->chord_count; ++i) {
        const int at = chord_edit_sounding(&ed, heard, i);
        n += (size_t)(at < 0 ? snprintf(text + n, sizeof text - n, "%s-", i ? " " : "")
                             : snprintf(text + n, sizeof text - n, "%s%d", i ? " " : "", at));
    }
    return text;
}

static void test_sounding(void)
{
    static sc_song heard;
    chord_edit_init(&ed);
    ed.now.count = 0;
    put(S, 0), put(W, 0), put(E, 0);
    SAME("C F G", loop());
    memset(&heard, 0, sizeof heard);
    chord_edit_apply(&ed, &heard);
    SAME("0 1 2", sounding(&heard));
    CHECK(chord_edit_sounding(&ed, &heard, -1) == -1 && chord_edit_sounding(&ed, &heard, 3) == -1);

    put(N, 0); /* one more at the end moves nobody */
    SAME("C F G Am", loop());
    SAME("0 1 2", sounding(&heard));
    chord_undo(&ed);

    ed.cursor = 0, ed.advance = 0;
    chord_delete(&ed); /* the others move up, and the first is gone */
    SAME("F G", loop());
    SAME("- 0 1", sounding(&heard));
    ed.cursor = ed.now.count, ed.advance = 0;
    put(E, 0); /* as many as before, but not the same ones */
    SAME("F G G", loop());
    SAME("- - 2", sounding(&heard));
    chord_undo(&ed);
    chord_undo(&ed);

    ed.cursor = 1, ed.advance = 0;
    put(N, 0); /* another chord in its place: the slot is still the one being played */
    SAME("C Am G", loop());
    SAME("0 1 2", sounding(&heard));
    chord_undo(&ed);

    ed.cursor = 1, ed.advance = 0;
    chord_detail_copy(&ed); /* one put in between */
    SAME("C F F G", loop());
    SAME("0 1 3", sounding(&heard));

    chord_undo(&ed);
    ed.now.key_root = 2; /* another key has the same slots */
    SAME("0 1 2", sounding(&heard));
    ed.now.count = 0;
    SAME("- - -", sounding(&heard));
}

/* ---- Presses --------------------------------------------------------------------------------- */

typedef struct ev { int poll, button, down; } ev;

static const char *replay(int detail, const ev *q, int n)
{
    static const char *const names[BTN_COUNT] = { "Up", "Down", "Left", "Right", "N", "E", "S", "W",
                                                  "L1", "L2", "R1", "R2", "Start", "Select" };
    static char text[200];
    chord_keys k;
    size_t len = 0;
    text[0] = '\0';
    chord_keys_init(&k);
    for (int i = 0; i < n; ++i) {
        chord_press p;
        if (!chord_keys_feed(&k, detail, q[i].button, q[i].down, 0xFFFFFFF0u + (uint32_t)q[i].poll, &p))
            continue; /* the count may run over */
        len += (size_t)snprintf(text + len, sizeof text - len, "%s", len ? " " : "");
        if (p.hold >= 0)
            len += (size_t)snprintf(text + len, sizeof text - len, "%s+", names[p.hold]);
        len += (size_t)snprintf(text + len, sizeof text - len, "%s%s%s", names[KEY_BUTTON(p.key)],
                                p.key & KEY_TAP ? "!" : "", p.late ? "~" : "");
    }
    CHECK(!k.held && !k.used);
    return text;
}

#define PRESSES(detail, want, ...)                                                \
    do {                                                                          \
        static const ev q_[] = { __VA_ARGS__ };                                   \
        SAME(want, replay(detail, q_, (int)(sizeof q_ / sizeof q_[0])));          \
    } while (0)

/* Section marks: who keeps one when chords come and go. */
static const char *marks(const chord_song *s)
{
    static char text[CHORD_SLOTS + 1];
    for (int i = 0; i < s->count; ++i)
        text[i] = "-ABC?"[s->chord[i].section > 3 ? 4 : s->chord[i].section];
    text[s->count] = 0;
    return text;
}

static void test_marks(void)
{
    sc_chord heard;
    sc_song song;
    memset(&song, 0, sizeof song);
    for (int i = 0; i < 8; ++i) {
        song.chords[i] = chord_make(&(sc_slot){ .degree = (uint8_t)(i % 7) });
        song.chords[i].section = (uint8_t)(i % 2 ? 0 : 1 + (i == 4));
    }
    song.chord_count = 8;
    chord_edit_open(&ed, &song, CHORD_SOURCE_DEMO);
    CHECK(!strcmp(marks(&ed.now), "A-A-B-A-"));
    ed.cursor = 2;
    CHECK(chord_place(&ed, BTN_EAST, 0, 0, COLOUR_NONE, &heard) == CHORD_DONE && !strcmp(marks(&ed.now), "A-A-B-A-"));
    CHECK(chord_part(&ed, COLOUR_SUS) == CHORD_DONE && !strcmp(marks(&ed.now), "A-A-B-A-"));
    CHECK(chord_delete(&ed) == CHORD_DONE && !strcmp(marks(&ed.now), "A-AB-A-")); /* to the chord after it */
    CHECK(chord_delete(&ed) == CHORD_DONE && !strcmp(marks(&ed.now), "A-B-A-"));  /* which had one */
    CHECK(chord_undo(&ed) && chord_undo(&ed) && !strcmp(marks(&ed.now), "A-A-B-A-"));
    ed.detail = 1;
    CHECK(chord_detail_copy(&ed) == CHORD_DONE && !strcmp(marks(&ed.now), "A-A--B-A-") && ed.cursor == 3);
    CHECK(chord_undo(&ed));
    ed.detail = 0;
    ed.cursor = 8;
    ed.advance = 0;
    CHECK(chord_place(&ed, BTN_EAST, 0, 0, COLOUR_NONE, &heard) == CHORD_DONE && !strcmp(marks(&ed.now), "A-A-B-A--"));
    CHECK(chord_undo(&ed));
    ed.detail = ed.on_key = 1; /* twice as long, or half: the sections with it */
    ed.column = KEY_BARS;
    CHECK(chord_detail_change(&ed, 1) == CHORD_DONE && sc_chord_sections(ed.now.chord, 8, NULL, NULL) == 4);
    CHECK(chord_undo(&ed));

    /* the last mark but the first chord's: that one says nothing alone */
    while (ed.now.count > 3)
        ed.detail = 0, ed.cursor = ed.now.count - 1, chord_delete(&ed);
    CHECK(!strcmp(marks(&ed.now), "A-A"));
    ed.cursor = 2;
    CHECK(chord_delete(&ed) == CHORD_DONE && !strcmp(marks(&ed.now), "--"));
    CHECK(chord_undo(&ed) && !strcmp(marks(&ed.now), "A-A"));

    /* a mark is no other chord: what sounds is still found */
    chord_edit_open(&ed, &song, CHORD_SOURCE_DEMO);
    for (int i = 0; i < 8; ++i)
        ed.now.chord[i].section = 0;
    for (int i = 0; i < 8; ++i)
        CHECK(chord_edit_sounding(&ed, &song, i) == i);
}

/* ---- Forms ------------------------------------------------------------------------- */

/* A loop of so many chords, each this long and no two alike, with marks as in "A---B---"; the key line's
 * FORM is under the cursor. */
static void loop_marked(int count, int length, const char *m)
{
    sc_song song;
    memset(&song, 0, sizeof song);
    for (int i = 0; i < count; ++i) {
        song.chords[i] = chord_make(&(sc_slot){ .degree = (uint8_t)(i % 7), .tensions = (uint8_t)(i / 7) });
        song.chords[i].length_16ths = (uint16_t)length;
        song.chords[i].section = (uint8_t)(m && m[i] != '-' ? m[i] - 'A' + 1 : 0);
    }
    song.chord_count = (uint8_t)count;
    chord_edit_open(&ed, &song, CHORD_SOURCE_DEMO);
    ed.detail = ed.on_key = 1;
    ed.column = KEY_FORM;
}

static const char *shape(void) /* "A8 A8 B8 A8" */
{
    static char text[64];
    sc_section s[SC_MAX_SECTIONS];
    const int k = sc_chord_sections(ed.now.chord, ed.now.count, s, NULL);
    size_t n = 0;
    text[0] = 0;
    for (int i = 0; i < k; ++i)
        n += (size_t)snprintf(text + n, sizeof text - n, "%s%c%d", i ? " " : "", 'A' + s[i].letter - 1, s[i].bars);
    return text;
}

static chord_result up(void) { return chord_detail_change(&ed, 1); }
static chord_result down(void) { return chord_detail_change(&ed, -1); }

static const char *fault(void)
{
    static char text[48];
    chord_form_fault(&ed, text, sizeof text);
    return text;
}

static void test_form_grows(void)
{
    /* four chords in eight bars: the loop is A, and B and C begin as copies */
    static const char *const want[] = { "A8 A8 B8 A8", "A8 B8 A8 B8", "A8 A8 B8", "A8 B8", "A8 B8 A8 C8", "A8 A8 B8 B8",
                                        "A8 B8 C16", "" };
    loop_marked(4, 32, NULL);
    SAME("NONE", cell(-1, KEY_FORM));
    SAME("FORM", chord_column_name(-1, KEY_FORM));
    const chord_song first = ed.now;
    for (int round = 0; round < 2; ++round)
        for (int i = 0; i < 8; ++i) {
            CHECK(up() == CHORD_DONE);
            SAME(want[i], shape());
            CHECK(ed.undos == (i < 7)); /* the run is one step, and none where it began */
            for (int k = 0; k < ed.now.count; ++k) {
                sc_chord c = ed.now.chord[k];
                c.section = 0;
                CHECK(!memcmp(&c, &first.chord[k % 4], sizeof c));
            }
            CHECK(ed.now.count == chord_edit_bars16(&ed) / 32 && !*fault());
        }
    CHECK(!memcmp(&first, &ed.now, sizeof first));
    CHECK(down() == CHORD_DONE); /* and the other way */
    SAME("ABC", cell(-1, KEY_FORM));
    chord_detail_move(&ed, BTN_LEFT), chord_detail_move(&ed, BTN_RIGHT); /* the cursor ends no run */
    CHECK(down() == CHORD_DONE && ed.undos == 1);
    SAME("A8 A8 B8 B8", shape());
    CHECK(chord_undo(&ed) && !memcmp(&first, &ed.now, sizeof first) && ed.on_key);
    CHECK(chord_redo(&ed));
    SAME("AABB", cell(-1, KEY_FORM));

    /* another edit in between begins a new run, from the form there is */
    ed.on_key = 0, ed.cursor = 8, ed.column = COL_ROOT; /* the first chord of B */
    CHECK(chord_detail_change(&ed, 1) == CHORD_DONE);
    const sc_chord b = ed.now.chord[8];
    ed.on_key = 1, ed.column = KEY_FORM;
    CHECK(up() == CHORD_DONE && ed.undos == 3);
    SAME("A8 B8 C16", shape()); /* B is the first B, C is A twice */
    CHECK(!memcmp(ed.now.chord[4].h, b.h, sizeof b.h) && !memcmp(ed.now.chord[8].h, first.chord[0].h, sizeof b.h) &&
          !memcmp(ed.now.chord[12].h, first.chord[0].h, sizeof b.h));
    CHECK(up() == CHORD_DONE && ed.now.count == 16); /* NONE leaves the chords of before the run */
    SAME("", shape());
    CHECK(!memcmp(ed.now.chord[8].h, b.h, sizeof b.h));
    CHECK(up() == CHORD_DONE);
    SAME("A8 A8 B8 A8", shape());
    CHECK(!memcmp(ed.now.chord[8].h, b.h, sizeof b.h) && !memcmp(ed.now.chord[12].h, first.chord[0].h, sizeof b.h));
    CHECK(chord_detail_reset(&ed) == CHORD_DONE); /* East: none, at once */
    SAME("NONE", cell(-1, KEY_FORM));
}

static void test_form_marks(void)
{
    /* what cannot grow is marked where it stands, if it is as long as a form and has chords in the places */
    loop_marked(12, 16, NULL);
    chord_song first = ed.now;
    CHECK(down() == CHORD_DONE);
    SAME("A12 B12", shape()); /* 48 bars are too many for ABC, AABB and ABAC */
    CHECK(down() == CHORD_DONE);
    SAME("A4 A4 B4", shape());
    CHECK(ed.now.count == 12 && ed.undos == 1);
    CHECK(chord_undo(&ed) && !memcmp(&first, &ed.now, sizeof first));

    loop_marked(32, 16, NULL);
    static const char *const want[] = { "A8 A8 B8 A8", "A8 B8 A8 B8", "A16 B16", "A8 B8 A8 C8", "A8 A8 B8 B8", "A8 B8 C16", "" };
    for (int i = 0; i < 7; ++i) { /* AAB is passed over: 24 bars */
        CHECK(up() == CHORD_DONE && ed.now.count == 32);
        SAME(want[i], shape());
    }
    loop_marked(16, 16, NULL);
    CHECK(up() == CHORD_DONE);
    SAME("A4 A4 B4 A4", shape());

    /* 32 bars, too long to grow, and no chord where a part would start */
    loop_marked(17, 8, NULL);
    for (int i = 0; i < 17; ++i)
        ed.now.chord[i].length_16ths = (uint16_t)(i < 16 ? 24 : 128);
    CHECK(up() == CHORD_LONG && !ed.undos);

    /* the reasons, and that nothing is changed */
    static const struct { int chords, length; chord_result why; } no[] = {
        { 3, 8, CHORD_NOT_BARS }, { 1, 16, CHORD_SHORT }, { 4, 2, CHORD_NOT_BARS }, { 17, 16, CHORD_LONG },
        { 3, 160, CHORD_LONG }, { 20, 8, CHORD_MANY }, { 0, 16, CHORD_NO_SLOT }
    };
    for (size_t i = 0; i < sizeof no / sizeof no[0]; ++i) {
        loop_marked(no[i].chords, no[i].length, NULL);
        first = ed.now;
        CHECK(up() == no[i].why && down() == no[i].why && !ed.undos && !memcmp(&first, &ed.now, sizeof first));
    }
    CHECK(chord_detail_reset(&ed) == CHORD_NO_SLOT);
}

static void test_form_by_hand(void)
{
    /* parts of a form made by hand: its own place among the others, and each letter its first statement */
    loop_marked(16, 16, "A---B-C-A-------");
    const chord_song first = ed.now;
    SAME("ABCA", cell(-1, KEY_FORM));
    CHECK(up() == CHORD_DONE);
    SAME("NONE", cell(-1, KEY_FORM));
    CHECK(up() == CHORD_DONE);
    SAME("A4 A4 B2 A4", shape());
    CHECK(!memcmp(ed.now.chord[8].h, first.chord[4].h, 4));
    for (int i = 0; i < 6; ++i)
        CHECK(up() == CHORD_DONE);
    SAME("A4 B2 C2", shape()); /* it had a C, so that is not A twice */
    CHECK(up() == CHORD_DONE && !memcmp(&first, &ed.now, sizeof first) && !ed.undos);
}

static void test_part(void)
{
    loop_marked(8, 16, NULL);
    const chord_song first = ed.now;
    ed.on_key = 0, ed.column = COL_PART, ed.cursor = 4;
    SAME("PART", chord_column_name(0, COL_PART));
    SAME("-", cell(4, COL_PART));
    CHECK(up() == CHORD_DONE && !strcmp(marks(&ed.now), "A---A---")); /* the first one with it */
    CHECK(up() == CHORD_DONE && !strcmp(marks(&ed.now), "A---B---") && ed.undos == 1);
    SAME("B", cell(4, COL_PART));
    CHECK(up() == CHORD_DONE && !strcmp(marks(&ed.now), "A---C---"));
    CHECK(up() == CHORD_DONE && !memcmp(&first, &ed.now, sizeof first) && !ed.undos); /* round, and as it was */
    CHECK(down() == CHORD_DONE && down() == CHORD_DONE && !strcmp(marks(&ed.now), "A---B---"));

    ed.cursor = 0; /* the first has a letter as long as another has */
    CHECK(down() == CHORD_DONE && !strcmp(marks(&ed.now), "C---B---"));
    CHECK(up() == CHORD_DONE && up() == CHORD_DONE && !strcmp(marks(&ed.now), "B---B---"));
    CHECK(chord_detail_reset(&ed) == CHORD_NOTHING);
    ed.cursor = 4;
    CHECK(chord_detail_reset(&ed) == CHORD_DONE && !memcmp(&first, &ed.now, sizeof first));

    /* too short a part, and a loop that is no longer whole bars: said, and kept */
    ed.cursor = 7;
    CHECK(up() == CHORD_DONE);
    SAME("PARTS NEED 2 BARS OR MORE", fault());
    CHECK(chord_undo(&ed) && !*fault());
    ed.cursor = 4;
    CHECK(up() == CHORD_DONE && up() == CHORD_DONE && !*fault());
    ed.cursor = 5, ed.column = COL_LENGTH;
    CHECK(down() == CHORD_DONE);
    SAME("A FORM NEEDS WHOLE BARS", fault());
    ed.cursor = 1;
    CHECK(down() == CHORD_DONE);
    SAME("PART B MUST START ON A BAR LINE", fault());
    SAME("NONE", cell(-1, KEY_FORM));
    CHECK(!strcmp(marks(&ed.now), "A---B---"));
    ed.column = COL_PART, ed.cursor = 2; /* a slot inside a bar takes none */
    CHECK(up() == CHORD_OFF_BAR && down() == CHORD_OFF_BAR && chord_detail_reset(&ed) == CHORD_OFF_BAR);
    ed.cursor = 4; /* but the one that is there can go */
    CHECK(up() == CHORD_DONE && !strcmp(marks(&ed.now), "--------") && !*fault());
    CHECK(chord_undo(&ed) && chord_undo(&ed) && chord_undo(&ed) && !*fault());
    SAME("A4 B4", shape());

    /* eight parts and no more */
    loop_marked(32, 16, "A---B---A---B---A---B---A---B---");
    CHECK(!*fault());
    ed.on_key = 0, ed.column = COL_PART, ed.cursor = 2;
    CHECK(up() == CHORD_PARTS && !ed.undos);
    ed.cursor = 4;
    CHECK(up() == CHORD_DONE && ed.now.chord[4].section == 3);
}

static void test_part_copy(void)
{
    loop_marked(12, 16, "A---B---A---");
    CHECK(chord_part_copy(&ed) == CHORD_NO_SLOT && !chord_part_letter(&ed));
    ed.on_key = 0;
    ed.cursor = 5;
    CHECK(chord_part_copy(&ed) == CHORD_ONLY && !chord_part_letter(&ed));
    ed.cursor = 9;
    CHECK(chord_part_letter(&ed) == 1);
    ed.now.chord[9].push = SC_PUSH_8TH;
    ed.now.chord[10].top_tone = 2;
    ed.now.was[8].has = 5;
    const chord_song first = ed.now;
    CHECK(chord_part_copy(&ed) == CHORD_DONE && ed.undos == 1 && ed.cursor == 9);
    CHECK(!strcmp(marks(&ed.now), "A---B---A---") && ed.now.was[0].has == 5);
    CHECK(!memcmp(&ed.now.chord[0], &first.chord[8], 4 * sizeof first.chord[0]) && !memcmp(&ed.now.chord[4], &first.chord[4], 8 * sizeof first.chord[0]));
    CHECK(chord_part_copy(&ed) == CHORD_ALIKE && ed.undos == 1);
    CHECK(chord_undo(&ed) && !memcmp(&first, &ed.now, sizeof first) && ed.cursor == 9);

    /* another number of chords: the cursor stays in its own part, and the form is whole */
    ed.cursor = 8;
    CHECK(chord_detail_copy(&ed) == CHORD_DONE && ed.cursor == 9);
    CHECK(chord_part_copy(&ed) == CHORD_DONE && ed.now.count == 14 && ed.cursor == 10);
    SAME("A5 B4 A5", shape());
    CHECK(!strcmp(marks(&ed.now), "A----B---A----"));

    /* what does not fit is refused whole */
    loop_marked(8, 16, "A-B-A---");
    ed.now.chord[7].length_16ths = 14 * 16;
    ed.on_key = 0, ed.cursor = 6;
    CHECK(chord_part_letter(&ed) == 1 && chord_part_copy(&ed) == CHORD_LONG && ed.now.count == 8 && !ed.undos);
    loop_marked(30, 8, "A---B---A---------------------");
    ed.on_key = 0, ed.cursor = 12;
    CHECK(chord_part_copy(&ed) == CHORD_MANY && ed.now.count == 30 && !ed.undos);
    loop_marked(8, 16, NULL);
    ed.on_key = 0, ed.cursor = 2;
    CHECK(chord_part_copy(&ed) == CHORD_NO_FORM && !chord_part_letter(&ed));
}

static void test_presses(void)
{
    enum { U = BTN_UP, D = BTN_DOWN, L = BTN_LEFT, R = BTN_RIGHT, L2 = BTN_L2, R2 = BTN_R2, SEL = BTN_SELECT };
    PRESSES(0, "S", { 0, S, 1 }, { 5, S, 0 });
    /* a direction: a tap moves, a long look does not */
    PRESSES(0, "Right!", { 0, R, 1 }, { 15, R, 0 });
    PRESSES(0, "", { 0, R, 1 }, { 16, R, 0 });
    /* held first: a colour, however short, and used up */
    PRESSES(0, "Up+S", { 0, U, 1 }, { 1, S, 1 }, { 2, S, 0 }, { 3, U, 0 });
    PRESSES(0, "Up+S Up+W", { 0, U, 1 }, { 40, S, 1 }, { 42, S, 0 }, { 50, W, 1 }, { 52, W, 0 }, { 53, U, 0 });
    /* the face first: the same poll and three later still colour it, the fourth does not */
    PRESSES(0, "S Up+S~", { 0, S, 1 }, { 0, U, 1 }, { 5, S, 0 }, { 6, U, 0 });
    PRESSES(0, "S Up+S~", { 0, S, 1 }, { 3, U, 1 }, { 5, S, 0 }, { 6, U, 0 });
    PRESSES(0, "S", { 0, S, 1 }, { 4, U, 1 }, { 5, S, 0 }, { 6, U, 0 });
    PRESSES(0, "S Up+S~", { 0, S, 1 }, { 2, S, 0 }, { 3, U, 1 }, { 6, U, 0 }); /* a very short face */
    PRESSES(0, "S Up+S~", { 0, S, 1 }, { 1, U, 1 }, { 2, L, 1 }, { 5, S, 0 }, { 6, U, 0 }, { 7, L, 0 }); /* once */
    PRESSES(0, "S Left+E", { 0, S, 1 }, { 8, L, 1 }, { 9, S, 0 }, { 10, E, 1 }, { 12, E, 0 }, { 13, L, 0 }); /* legato */
    PRESSES(0, "S W Up+W~", { 0, S, 1 }, { 2, W, 1 }, { 4, U, 1 }, { 5, S, 0 }, { 6, W, 0 }, { 7, U, 0 });
    /* two directions: the newer one */
    PRESSES(0, "Down+S", { 0, U, 1 }, { 2, D, 1 }, { 5, S, 1 }, { 6, S, 0 }, { 7, D, 0 }, { 8, U, 0 });
    /* L2 */
    PRESSES(0, "L2!", { 0, L2, 1 }, { 15, L2, 0 });
    PRESSES(0, "", { 0, L2, 1 }, { 16, L2, 0 });
    PRESSES(0, "L2+S L2+Up L2+Up L2+R2", { 0, L2, 1 }, { 1, S, 1 }, { 2, S, 0 }, { 3, U, 1 }, { 4, U, 0 }, { 5, U, 1 },
            { 6, U, 0 }, { 7, R2, 1 }, { 8, R2, 0 }, { 9, L2, 0 });
    PRESSES(0, "L2+S", { 0, L2, 1 }, { 1, S, 1 }, { 2, L2, 0 }, { 3, U, 1 }, { 4, U, 0 }, { 5, S, 0 }); /* no late colour */
    PRESSES(0, "S L2!", { 0, S, 1 }, { 3, L2, 1 }, { 6, L2, 0 }, { 9, S, 0 });
    PRESSES(0, "", { 0, R, 1 }, { 3, L2, 1 }, { 6, R, 0 }, { 19, L2, 0 });
    /* Select */
    PRESSES(0, "Select! Select+W", { 0, SEL, 1 }, { 9, SEL, 0 }, { 20, SEL, 1 }, { 21, W, 1 }, { 22, W, 0 }, { 23, SEL, 0 });
    PRESSES(0, "Select+R2", { 0, SEL, 1 }, { 2, R2, 1 }, { 3, R2, 0 }, { 4, SEL, 0 });
    PRESSES(0, "", { 0, SEL, 1 }, { 2, U, 1 }, { 3, U, 0 }, { 4, SEL, 0 }); /* a direction with it: nothing */
    PRESSES(0, "R2 R2", { 0, R2, 1 }, { 30, R2, 0 }, { 31, R2, 1 }, { 32, R2, 0 });
    /* the detail view */
    PRESSES(1, "Up", { 0, U, 1 }, { 40, U, 0 });
    PRESSES(1, "S S+Up S+Up", { 0, S, 1 }, { 1, U, 1 }, { 2, U, 0 }, { 30, U, 1 }, { 31, U, 0 }, { 32, S, 0 });
    PRESSES(1, "W W+Down E N", { 0, W, 1 }, { 1, D, 1 }, { 2, D, 0 }, { 3, W, 0 }, { 4, E, 1 }, { 5, E, 0 }, { 6, N, 1 }, { 7, N, 0 });
    PRESSES(1, "L2! L2+R2 Select!", { 0, L2, 1 }, { 4, L2, 0 }, { 10, L2, 1 }, { 11, U, 1 }, { 12, U, 0 }, { 13, R2, 1 },
            { 14, R2, 0 }, { 15, L2, 0 }, { 20, SEL, 1 }, { 22, SEL, 0 });

    /* a button this knows nothing of spoils the tap; the preview knows what a release will do */
    chord_keys k;
    chord_press p;
    chord_keys_init(&k);
    chord_keys_feed(&k, 0, SEL, 1, 5, &p);
    CHECK(chord_keys_modifier(&k) == SEL);
    chord_keys_other(&k);
    CHECK(!chord_keys_feed(&k, 0, SEL, 0, 6, &p) && chord_keys_modifier(&k) == -1);
    chord_keys_feed(&k, 0, L, 1, 10, &p);
    CHECK(chord_keys_direction(&k) == L && chord_keys_moves(&k, 25) && !chord_keys_moves(&k, 26));
    CHECK(!chord_keys_feed(&k, 0, L, 1, 11, &p)); /* twice down is once */
    chord_keys_init(&k);
    CHECK(!chord_keys_feed(&k, 0, L, 0, 12, &p) && chord_keys_direction(&k) == -1);
}

int main(void)
{
    test_banks();
    test_loops();
    test_parts();
    test_cursor();
    test_undo();
    test_load();
    test_detail();
    test_lengths();
    test_double();
    test_voicing();
    test_sounding();
    test_marks();
    test_form_grows();
    test_form_marks();
    test_form_by_hand();
    test_part();
    test_part_copy();
    test_presses();
    printf("test_chord_edit: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
