/* What goes along with the style after START: the chords, the key and the tempo that are still the
 * app's, and nothing the player has touched. Plain C, no SDL. */
#include "band_state.h"
#include "follow.h"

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

static follow f;
static chord_edit e;
static float tempo;
static int soul, other, third; /* styles */

static void start(void)
{
    chord_edit_init(&e);
    tempo = 0.0f;
    follow_start(&f, soul, 0, 0, &e, &tempo);
}

static void press(void) { follow_look(&f, &e, tempo); } /* as after every button */
static unsigned style(int to) { return follow_style(&f, to, 0, 0, &e, &tempo); }

static int opens(int of) { return e.now.source == sc_style_prog_opening(of, 0) && chord_edit_as_loaded(&e); }
static int key_of(int of)
{
    sc_style_prog p;
    return sc_style_prog_info(sc_style_prog_opening(of, 0), &p) && e.now.key_root == p.key_root;
}
static int tempo_of(int of) { return (int)tempo == sc_style_prog_tempo(sc_style_prog_opening(of, 0), 0, false); }

static void detail_key(int column, int dir)
{
    e.detail = e.on_key = 1;
    e.column = column;
    CHECK(chord_detail_change(&e, dir) == CHORD_DONE);
    e.detail = e.on_key = 0;
}

static int same_chords(const chord_song *a, const chord_song *b)
{
    return a->count == b->count && a->key_root == b->key_root && a->key_mode == b->key_mode && a->source == b->source &&
           !memcmp(a->chord, b->chord, sizeof a->chord);
}

/* After what `touch` does, the chords and the key stay through every style, and what is left goes along. */
static void expect_mine(unsigned left)
{
    press();
    const chord_song was = e.now;
    const float t = tempo;
    CHECK(f.app == left);
    for (int i = 0; i < sc_style_count(); ++i) {
        CHECK(style(i) == left && same_chords(&was, &e.now));
        CHECK(left & FOLLOW_TEMPO ? tempo_of(i) : tempo == t);
        press();
        CHECK(f.app == left);
    }
}

static void test_untouched(void)
{
    start();
    CHECK(f.app == FOLLOW_ALL && opens(soul) && key_of(soul) && tempo_of(soul) && !e.undos && !e.redos);
    press(); /* START, a mute, the melody: nothing of this */
    CHECK(f.app == FOLLOW_ALL);
    for (int i = 0; i < sc_style_count(); ++i) {
        CHECK(style(i) == FOLLOW_ALL && opens(i) && key_of(i) && tempo_of(i));
        press();
        CHECK(f.app == FOLLOW_ALL && e.undos <= 1); /* all of them one step */
    }
    for (int i = 0; i < sc_style_count(); ++i) /* in every feel: one that suits it, at a tempo it can be played at */
        for (int feel = 0; feel < sc_style_feel_count(i); ++feel) {
            int bpm[3];
            CHECK(follow_style(&f, i, feel, 0, &e, &tempo) == FOLLOW_ALL && e.now.source == sc_style_prog_opening(i, feel));
            CHECK(sc_style_feel_tempo(i, feel, false, bpm) && tempo >= (float)bpm[0] && tempo <= (float)bpm[2]);
        }
    CHECK(style(-1) == 0 && style(soul) == FOLLOW_ALL && opens(soul)); /* no style brings nothing, and takes nothing */
}

static void test_touched(void)
{
    sc_chord heard;

    /* a chord added, changed, taken out; its length; the whole loop's; the mode; other chords */
    start();
    CHECK(chord_place(&e, BTN_SOUTH, 0, 0, COLOUR_NONE, &heard) == CHORD_DONE);
    expect_mine(FOLLOW_TEMPO);
    start();
    e.cursor = 0;
    CHECK(chord_part(&e, COLOUR_SUS) == CHORD_DONE);
    expect_mine(FOLLOW_TEMPO);
    start();
    CHECK(chord_delete(&e) == CHORD_DONE);
    expect_mine(FOLLOW_TEMPO);
    start();
    e.detail = 1;
    e.column = COL_LENGTH;
    CHECK(chord_detail_change(&e, -1) == CHORD_DONE);
    e.detail = 0;
    expect_mine(FOLLOW_TEMPO);
    start();
    detail_key(KEY_BARS, 1);
    expect_mine(FOLLOW_TEMPO);
    start();
    detail_key(KEY_MODE, 1);
    expect_mine(FOLLOW_TEMPO);

    /* picked from the list: one of any kind, and the very one that is there */
    static const int kinds[] = { 0, CHORD_SOURCE_DEMO, CHORD_SOURCE_EMPTY };
    for (int k = 0; k < 4; ++k) {
        start();
        chord_load(&e, k < 3 ? kinds[k] : e.now.source);
        follow_picked(&f);
        CHECK(key_of(soul)); /* the key and the tempo of the song stay */
        CHECK(tempo_of(soul));
        expect_mine(FOLLOW_TEMPO);
    }

    /* only the tempo: the chords and the key still come */
    start();
    tempo = 133.0f;
    press();
    CHECK(f.app == (FOLLOW_CHORDS | FOLLOW_KEY) && style(other) == f.app && opens(other) && key_of(other) && tempo == 133.0f);
    /* changed back to what it was: it stays the player's */
    start();
    const float was = tempo;
    tempo += 5.0f;
    press();
    tempo = was;
    press();
    CHECK(!(f.app & FOLLOW_TEMPO) && style(other) && tempo == was);

    /* only the key: the chords come, in the player's */
    start();
    detail_key(KEY_ROOT, 1);
    press();
    const int root = e.now.key_root;
    CHECK(f.app == (FOLLOW_CHORDS | FOLLOW_TEMPO));
    CHECK(style(other) == f.app && opens(other) && e.now.key_root == root && tempo_of(other));
    CHECK(style(third) == f.app && opens(third) && e.now.key_root == root);

    /* one after the other: nothing is left */
    tempo += 5.0f;
    press();
    chord_delete(&e);
    expect_mine(0);
}

static void test_undo(void)
{
    /* taking an edit back does not give the chords back */
    start();
    chord_delete(&e);
    press();
    CHECK(chord_undo(&e) && opens(soul));
    expect_mine(FOLLOW_TEMPO);
    start();
    detail_key(KEY_ROOT, 1);
    press();
    CHECK(chord_undo(&e) && key_of(soul));
    press();
    CHECK(f.app == (FOLLOW_CHORDS | FOLLOW_TEMPO));

    /* what styles brought can be taken back in one step, and then it is the player's */
    start();
    style(other);
    press();
    style(third);
    press();
    CHECK(e.undos == 1 && chord_undo(&e) && opens(soul) && key_of(soul));
    expect_mine(FOLLOW_TEMPO);

    /* a pick after a style is a step of its own */
    start();
    style(other);
    press();
    chord_load(&e, 2);
    follow_picked(&f);
    CHECK(e.undos == 2 && chord_undo(&e) && opens(other) && key_of(other));
    expect_mine(FOLLOW_TEMPO);
}

static void test_other_songs(void)
{
    static song_doc d;
    static sc_song song;
    band_state b;
    uint32_t muted;

    start(); /* saved: untouched, and all of it the player's */
    follow_mine(&f);
    expect_mine(0);

    start(); /* CONTINUE and LOAD, also of a song that has nothing but what START gave */
    band_init(&b, 0);
    band_restyle(&b, soul);
    memset(&song, 0, sizeof song);
    song.tempo_bpm = tempo;
    band_build(&b, &e, 0, &song);
    band_to_doc(&b, &e, &song, 0, "Porch", &d);
    band_from_doc(&d, &b, &e, &song, &muted);
    tempo = song.tempo_bpm;
    follow_mine(&f);
    CHECK(opens(soul) && key_of(soul) && tempo_of(soul));
    expect_mine(0);

    chord_edit_init(&e); /* NEW */
    chord_load(&e, CHORD_SOURCE_EMPTY);
    follow_mine(&f);
    expect_mine(0);
    start(); /* and START again begins again */
    CHECK(f.app == FOLLOW_ALL && style(other) == FOLLOW_ALL && opens(other));
}

int main(void)
{
    for (int i = 0; i < sc_style_count(); ++i) {
        if (!strcmp(sc_style_id(i), "soul"))
            soul = i;
        if (!strcmp(sc_style_id(i), "jazz"))
            other = i;
        if (!strcmp(sc_style_id(i), "surf"))
            third = i;
    }
    CHECK(soul != other && other != third && soul != third);
    test_untouched();
    test_touched();
    test_undo();
    test_other_songs();
    printf("test_follow: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
