/* After START chords, key and tempo go along with the style, until the player touches any of it: then all
 * of it stays. Plain C, no SDL. */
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
static int style(int to) { return follow_style(&f, to, 0, 0, &e, &tempo); }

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

/* The song is the player's: every style leaves chords, key and tempo alone, and so does the way back. */
static void expect_mine(void)
{
    press();
    const chord_song was = e.now;
    const float t = tempo;
    const int undos = e.undos;
    CHECK(!f.on);
    for (int i = 0; i < sc_style_count(); ++i) {
        CHECK(!style(i) && same_chords(&was, &e.now) && !(tempo < t) && !(tempo > t) && e.undos == undos);
        press();
        CHECK(!f.on);
    }
}

static void test_untouched(void)
{
    start();
    CHECK(f.on && opens(soul) && key_of(soul) && tempo_of(soul) && !e.undos && !e.redos);
    for (int i = 0; i < sc_style_count(); ++i) {
        CHECK(style(i) && opens(i) && key_of(i) && tempo_of(i));
        press();
        CHECK(f.on && e.undos <= 1); /* all of them one step */
    }
    for (int i = 0; i < sc_style_count(); ++i) /* in every feel: one that suits it, at a tempo it can be played at */
        for (int feel = 0; feel < sc_style_feel_count(i); ++feel) {
            int bpm[3];
            CHECK(follow_style(&f, i, feel, 0, &e, &tempo) && e.now.source == sc_style_prog_opening(i, feel));
            CHECK(sc_style_feel_tempo(i, feel, false, bpm) && tempo >= (float)bpm[0] && tempo <= (float)bpm[2]);
            press();
            CHECK(f.on);
        }
    CHECK(!style(-1) && f.on && style(soul) && opens(soul)); /* no style brings nothing, and takes nothing */
}

/* What is the band's and not the song's: the song is built anew for each, and is still the app's. */
static void test_band_only(void)
{
    static sc_song song;
    band_state b;
    start();
    band_init(&b, 0);
    band_restyle(&b, soul);
    song.tempo_bpm = tempo;
    for (int k = 0; k < 9; ++k) {
        switch (k) {
        case 1: b.engine = SC_ENGINE_FM; break;
        case 2: b.tier = SC_TIER_FULL; break;
        case 3: b.take = 7; break;
        case 4: b.rich = 3; break;
        case 5: b.drums = 0; break;
        case 6: b.chair_role[4] = SC_SEAT_LEAD; break;
        case 7: b.fx_pick[FX_SPACE] = 5; break;
        case 8: sound_pick_change(&b.sounds[0], &song.seats[0], b.engine, b.style, song.feel, REQ_SOUND); break;
        default: break; /* a mute, a fill, the melody: not even this */
        }
        band_build(&b, &e, 0, &song);
        tempo = song.tempo_bpm;
        press();
        CHECK(f.on && opens(soul) && tempo_of(soul));
    }
    /* looking around is no change: the cursor, the bank, the detail view, nothing to take back */
    chord_move(&e, BTN_RIGHT);
    chord_lock(&e);
    chord_detail_toggle(&e);
    chord_detail_key(&e);
    chord_detail_move(&e, BTN_RIGHT);
    chord_detail_toggle(&e);
    CHECK(!chord_undo(&e) && !chord_redo(&e));
    press();
    CHECK(f.on && style(other) && opens(other) && key_of(other) && tempo_of(other));
}

static void touch(int what)
{
    static const int picks[] = { 0, CHORD_SOURCE_DEMO, CHORD_SOURCE_EMPTY };
    sc_chord heard;
    e.cursor = 0;
    switch (what) {
    case 0: CHECK(chord_place(&e, BTN_SOUTH, 0, 0, COLOUR_NONE, &heard) == CHORD_DONE); break;
    case 1: CHECK(chord_part(&e, COLOUR_SUS) == CHORD_DONE); break;
    case 2: CHECK(chord_delete(&e) == CHORD_DONE); break;
    case 3: CHECK(chord_detail_copy(&e) == CHORD_DONE); break;
    case 4:
        e.detail = 1;
        e.column = COL_LENGTH;
        CHECK(chord_detail_change(&e, -1) == CHORD_DONE);
        e.detail = 0;
        break;
    case 5: detail_key(KEY_BARS, 1); break;
    case 6: detail_key(KEY_MODE, 1); break;
    case 7: detail_key(KEY_ROOT, 1); break;
    case 8: tempo += 5.0f; break;
    case 9: tempo -= 5.0f; break;
    default: /* picked: general ones, and the very one that is there */
        chord_load(&e, what < 13 ? picks[what - 10] : e.now.source);
        follow_mine(&f);
        break;
    }
}
#define TOUCHES 14

static void test_touched(void)
{
    for (int what = 0; what < TOUCHES; ++what)
        for (int styled = 0; styled < 2; ++styled) { /* at once, and after another style */
            start();
            if (styled)
                CHECK(style(other));
            press();
            CHECK(f.on);
            const float t = tempo;
            const chord_song was = e.now;
            touch(what);
            if (what < 8 || what > 9) /* another chord or key keeps the tempo that was heard */
                CHECK(!(tempo < t) && !(tempo > t));
            else /* and another tempo the chords */
                CHECK(same_chords(&was, &e.now));
            if (what > 9)
                CHECK(e.now.key_root == was.key_root);
            expect_mine();
        }
}

static void test_undo(void)
{
    /* nothing that is taken back gives the song back to the app */
    for (int what = 0; what < TOUCHES; ++what) {
        start();
        const float t = tempo;
        touch(what);
        press();
        if (what == 8 || what == 9)
            tempo = t;
        else if (what != 13)
            CHECK(chord_undo(&e));
        CHECK(opens(soul) && key_of(soul) && tempo_of(soul));
        expect_mine();
    }

    /* what styles brought is taken back in one step: the chords and the key from before, at the tempo that
     * plays; then the song is the player's, and doing it again changes nothing about that */
    start();
    style(other);
    press();
    style(third);
    press();
    CHECK(f.on && e.undos == 1 && chord_undo(&e) && opens(soul) && key_of(soul) && tempo_of(third));
    expect_mine();
    CHECK(chord_redo(&e) && opens(third) && key_of(third) && tempo_of(third));
    expect_mine();

    /* it stays one step when one looks around in between: cursor, detail view, key line */
    for (int look = 0; look < 5; ++look) {
        start();
        style(other);
        press();
        switch (look) {
        case 0: chord_move(&e, BTN_RIGHT); break;
        case 1: chord_detail_toggle(&e); break;
        case 2: chord_detail_toggle(&e), chord_detail_key(&e); break;
        case 3: chord_detail_toggle(&e), chord_detail_move(&e, BTN_RIGHT); break;
        default: chord_lock(&e); break;
        }
        press();
        CHECK(style(third) && f.on && e.undos == 1);
        CHECK(chord_undo(&e) && opens(soul) && key_of(soul) && tempo_of(third));
        expect_mine();
    }

    /* round to the style one began with, there is nothing to undo */
    start();
    style(other);
    chord_move(&e, BTN_RIGHT);
    press();
    CHECK(style(soul) && e.undos == 0);

    /* only what styles bring: two picks with a move between them are two steps, and so are a style and
     * what comes before it */
    start();
    chord_load(&e, 2);
    chord_move(&e, BTN_RIGHT);
    chord_load(&e, 3);
    CHECK(e.undos == 2);
    start();
    chord_load(&e, 2);
    chord_load_with_style(&e, 3, 0);
    CHECK(e.undos == 2);
    chord_undo(&e);
    chord_load_with_style(&e, 4, 0); /* what was taken back is not gone on with */
    CHECK(e.undos == 2 && e.redos == 0 && chord_undo(&e) && e.now.source == 2);

    /* a pick after a style is a step of its own */
    start();
    style(other);
    press();
    chord_load(&e, 2);
    follow_mine(&f);
    CHECK(e.undos == 2 && chord_undo(&e) && opens(other) && key_of(other) && tempo_of(other));
    expect_mine();
}

static void test_other_songs(void)
{
    static song_doc d;
    static sc_song song;
    band_state b;
    uint32_t muted;

    start(); /* SAVE and COPY: untouched, and the player's */
    follow_mine(&f);
    CHECK(opens(soul));
    expect_mine();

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
    expect_mine();

    chord_edit_init(&e); /* NEW */
    chord_load(&e, CHORD_SOURCE_EMPTY);
    follow_mine(&f);
    expect_mine();
    start(); /* and START again begins again */
    CHECK(f.on && style(other) && opens(other) && key_of(other) && tempo_of(other));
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
    test_band_only();
    test_touched();
    test_undo();
    test_other_songs();
    printf("test_follow: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
