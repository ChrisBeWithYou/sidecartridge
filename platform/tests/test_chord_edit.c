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
    static char text[16 * SC_SYMBOL_MAX];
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
    SAME("Cm7 Cm7 Cm7 Dbm7", loop());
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
    CHECK(!memcmp(&was, &ed.now, sizeof was) && ed.undos == undos && ed.cursor == 15);
    chord_move(&ed, BTN_RIGHT);
    CHECK(ed.cursor == 15 && put(N, 0) == CHORD_DONE && ed.now.count == 16);
    chord_move(&ed, BTN_UP);
    CHECK(ed.cursor == 7);
    chord_move(&ed, BTN_DOWN);
    CHECK(ed.cursor == 15);
    chord_move(&ed, BTN_UP), chord_move(&ed, BTN_UP);
    CHECK(ed.cursor == 7);
    chord_delete(&ed), chord_delete(&ed), chord_delete(&ed), chord_delete(&ed), chord_delete(&ed);
    CHECK(ed.now.count == 11 && ed.cursor == 7);
    chord_move(&ed, BTN_DOWN); /* the other row is shorter: to its end */
    CHECK(ed.cursor == 11);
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
    chord_detail_move(&ed, BTN_LEFT);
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
    test_voicing();
    test_sounding();
    test_presses();
    printf("test_chord_edit: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
