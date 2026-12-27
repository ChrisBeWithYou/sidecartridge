/* The CHORDS row's stops (chord_flip.h): their order, what is the player's own and is never lost, the way
 * back, and the room the chords have on the open row. */
#include "band_state.h"
#include "chord_flip.h"
#include "chord_list.h"
#include "follow.h"
#include "font.h"
#include "from_top.h"
#include "picker.h"
#include "style_prog_notes.h"

#include <stdio.h>
#include <ctype.h>
#include <string.h>

static int checks, failures;
#define CHECK(x) do { ++checks; if (!(x)) { ++failures; printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)

static chord_flip f;
static chord_edit e;

static int style_of(const char *id)
{
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(sc_style_id(i), id))
            return i;
    return -1;
}

/* As main.c does it after every change. */
static int go(int style, int dir)
{
    const int did = flip_go(&f, &e, style, dir);
    flip_look(&f, &e, style);
    return did;
}

static void on_style(int style, int k)
{
    chord_edit_init(&e);
    flip_new(&f);
    chord_load_with_style(&e, sc_style_prog_at(style, k), 0);
    e.undos = e.redos = 0;
    flip_look(&f, &e, style);
}

/* Four chords nobody else has. */
static void write_own(void)
{
    static const int face[4] = { BTN_SOUTH, BTN_EAST, BTN_EAST, BTN_NORTH };
    sc_chord heard;
    chord_load(&e, CHORD_SOURCE_EMPTY);
    for (int i = 0; i < 4; ++i)
        CHECK(chord_place(&e, face[i], i & 1, 0, COLOUR_NONE, &heard) == CHORD_DONE);
}

static int same(const chord_song *a, const chord_song *b)
{
    return a->count == b->count && a->key_mode == b->key_mode && !memcmp(a->chord, b->chord, sizeof a->chord);
}

/* Every style's own, each once and in order, both ways round, never the empty one, and in one key. */
static void test_round(void)
{
    char text[32], want[32];
    for (int style = 0; style < sc_style_count(); ++style) {
        const int n = sc_style_prog_count(style);
        on_style(style, 0);
        e.now.key_root = 9;
        CHECK(!f.has_own && flip_stops(&f, style) == n && flip_place(&f, &e, style) == 0);
        for (int i = 1; i <= n; ++i) {
            CHECK(go(style, 1) == (n > 1) && e.now.source == sc_style_prog_at(style, i % n) && e.now.count && e.now.key_root == 9);
            CHECK(flip_place(&f, &e, style) == i % n && flip_in_style(&e, style) == i % n && !f.has_own);
            flip_count(&e, style, text, sizeof text);
            snprintf(want, sizeof want, "%d OF %d", i % n + 1, n);
            CHECK(!strcmp(text, want) && !strcmp(flip_name(&f, &e), chord_source_title(e.now.source)));
        }
        for (int i = n - 1; i >= 0; --i)
            CHECK(go(style, -1) == (n > 1) && flip_place(&f, &e, style) == i);
    }
}

/* What is the player's is the first stop, comes back whole from both sides, and one press undoes a run. */
static void test_own(void)
{
    const int soul = style_of("soul"), n = sc_style_prog_count(soul);
    char text[32];
    on_style(soul, 0);
    write_own();
    flip_look(&f, &e, soul);
    const chord_song own = e.now;
    CHECK(f.has_own && flip_stops(&f, soul) == n + 1 && flip_place(&f, &e, soul) == 0 && flip_in_style(&e, soul) < 0);
    flip_count(&e, soul, text, sizeof text);
    CHECK(!strcmp(flip_name(&f, &e), "YOUR OWN") && strstr(text, " MORE"));
    CHECK(!chord_flipped(&e) && !chord_flip_back(&e));
    const int undos = e.undos;
    for (int run = 1; run <= n; ++run) { /* however far, also with the cursor moved in between */
        for (int i = 0; i < run; ++i) {
            CHECK(go(soul, 1) && flip_place(&f, &e, soul) == i + 1 && f.has_own && same(&f.own, &own));
            chord_move(&e, BTN_RIGHT);
        }
        CHECK(e.undos == undos + 1 && chord_flipped(&e) && chord_step_whole(&e, 0));
        CHECK(chord_flip_back(&e) && !memcmp(&e.now, &own, sizeof own) && e.undos == undos && !chord_flip_back(&e));
        flip_look(&f, &e, soul);
        for (int i = 0; i < run; ++i)
            go(soul, 1);
        for (int i = 0; i < run; ++i)
            go(soul, -1);
        CHECK(same(&e.now, &own) && e.undos == undos); /* there and back is nothing to undo */
    }
    CHECK(go(soul, -1) && flip_place(&f, &e, soul) == n && go(soul, 1) && same(&e.now, &own)); /* round the end */

    /* another key while on another stop: they come back in it, with their own mode */
    go(soul, 1);
    e.now.key_root = 5;
    go(soul, -1);
    CHECK(same(&e.now, &own) && e.now.key_root == 5);
    flip_look(&f, &e, soul);

    /* a change on one of the style's makes that the player's own; the undo still has the others */
    go(soul, 1);
    const int source = e.now.source;
    CHECK(chord_delete(&e) == CHORD_DONE && !chord_flipped(&e));
    flip_look(&f, &e, soul);
    CHECK(flip_place(&f, &e, soul) == 0 && !same(&f.own, &own) && !strcmp(flip_name(&f, &e), "YOUR OWN"));
    const chord_song mine = e.now;
    CHECK(go(soul, 1) && e.now.source == sc_style_prog_at(soul, 0) && go(soul, -1) && same(&e.now, &mine));
    CHECK(chord_undo(&e) && e.now.source == source && chord_edit_as_loaded(&e));
    flip_look(&f, &e, soul);
    CHECK(flip_in_style(&e, soul) == 0 && chord_flip_back(&e) && same(&e.now, &own)); /* on to before the flip */

    /* picked from the list: a general one is the player's own, one of the style's leaves it alone */
    flip_look(&f, &e, soul);
    chord_load(&e, sc_style_prog_at(soul, 2));
    flip_look(&f, &e, soul);
    CHECK(same(&f.own, &own) && flip_place(&f, &e, soul) == 3 && !chord_flipped(&e));
    chord_load(&e, chord_source_find("I-V-vi-IV"));
    flip_look(&f, &e, soul);
    CHECK(flip_place(&f, &e, soul) == 0 && f.own.source == e.now.source && !strcmp(flip_name(&f, &e), "I-V-vi-IV"));
}

/* Another style: chords that are not its own stay, before its own, and so does what the player wrote. */
static void test_guest(void)
{
    const int soul = style_of("soul"), funk = style_of("funk"), n = sc_style_prog_count(funk);
    on_style(soul, 1);
    flip_look(&f, &e, funk);
    const int was = e.now.source;
    CHECK(flip_stops(&f, funk) == n + 1 && flip_place(&f, &e, funk) == 0 && !f.has_own);
    CHECK(!strcmp(flip_name(&f, &e), chord_source_title(was)));
    CHECK(go(funk, 1) && e.now.source == sc_style_prog_at(funk, 0) && go(funk, -1) && e.now.source == was);
    CHECK(go(funk, -1) && flip_place(&f, &e, funk) == n && go(funk, 1) && e.now.source == was);
    flip_look(&f, &e, soul); /* at home again it is one of the set */
    CHECK(flip_stops(&f, soul) == sc_style_prog_count(soul) && flip_place(&f, &e, soul) == 1);

    on_style(soul, 0);
    write_own();
    flip_look(&f, &e, soul);
    const chord_song own = e.now;
    go(soul, 1);
    const int first = e.now.source;
    flip_look(&f, &e, funk);
    CHECK(flip_stops(&f, funk) == n + 2 && flip_place(&f, &e, funk) == 1);
    CHECK(go(funk, 1) && e.now.source == sc_style_prog_at(funk, 0));
    CHECK(go(funk, -1) && e.now.source == first && go(funk, -1) && same(&e.now, &own) && go(funk, 1) && e.now.source == first);

    /* while the song follows the style there is nothing but the style's own */
    follow fo;
    float tempo = 100.0f;
    chord_edit_init(&e);
    flip_new(&f);
    follow_start(&fo, soul, 0, 0, &e, &tempo);
    flip_look(&f, &e, soul);
    CHECK(follow_style(&fo, funk, 0, 0, &e, &tempo));
    flip_look(&f, &e, funk);
    CHECK(fo.on && flip_stops(&f, funk) == n && flip_in_style(&e, funk) >= 0);
    go(funk, 1); /* a flip is a pick */
    follow_look(&fo, &e, tempo);
    CHECK(!fo.on);
}

/* A song without chords, and one without a style. */
static void test_nothing(void)
{
    const int soul = style_of("soul"), n = sc_style_prog_count(soul);
    char text[32];
    for (int dir = -1; dir <= 1; dir += 2) {
        chord_edit_init(&e);
        flip_new(&f);
        chord_load(&e, CHORD_SOURCE_EMPTY);
        flip_look(&f, &e, -1);
        CHECK(!flip_stops(&f, -1) && !go(-1, dir) && !e.now.count && !strcmp(flip_name(&f, &e), "NO CHORDS YET"));
        flip_count(&e, -1, text, sizeof text);
        CHECK(!text[0]);
        flip_look(&f, &e, soul);
        CHECK(flip_place(&f, &e, soul) == -1 && flip_stops(&f, soul) == n);
        flip_count(&e, soul, text, sizeof text);
        CHECK(strstr(text, " TO PICK"));
        CHECK(go(soul, dir) && flip_place(&f, &e, soul) == (dir > 0 ? 0 : n - 1));
        for (int i = 0; i < n; ++i)
            CHECK(go(soul, dir) && e.now.count); /* the empty one is not among them */
        CHECK(chord_flip_back(&e) && !e.now.count);
    }
    chord_edit_init(&e);
    flip_new(&f);
    write_own();
    flip_look(&f, &e, -1);
    CHECK(flip_stops(&f, -1) == 1 && flip_place(&f, &e, -1) == 0 && !go(-1, 1) && !go(-1, -1));
}

/* A run back at what the engine has asks for nothing; anything else starts from the top. */
static void test_heard(void)
{
    const int soul = style_of("soul");
    static sc_song heard, want;
    from_top t;
    memset(&t, 0, sizeof t);
    on_style(soul, 0);
    sc_song_demo(&heard);
    chord_edit_apply(&e, &heard);
    from_top_posted(&t, &e);
    want = heard;
    CHECK(!flip_waits(&heard, &want));
    go(soul, 1);
    from_top_new(&t);
    chord_edit_apply(&e, &want);
    CHECK(flip_waits(&heard, &want));
    CHECK(chord_flip_back(&e));
    from_top_back(&t, &e, 1, 0);
    chord_edit_apply(&e, &want);
    CHECK(!t.on && !flip_waits(&heard, &want));
    want.key_root = 7; /* the same chords */
    CHECK(!flip_waits(&heard, &want));
}

/* Saves what there is and opens it again, as main.c does: the words of the file stay for a look. */
static char saved[SONG_TEXT_MAX];
static void again(int style)
{
    static song_doc d, d2;
    static sc_song song;
    song_report r;
    band_state b;
    uint32_t muted;
    band_init(&b, 0);
    band_restyle(&b, style);
    memset(&song, 0, sizeof song);
    song.tempo_bpm = 100.0f;
    band_build(&b, &e, 0, &song);
    band_to_doc(&b, &e, &song, 0, "Porch", &d);
    flip_to_doc(&f, &e, style, &d);
    const size_t n = song_write(&d, saved, sizeof saved);
    CHECK(n > 0 && song_read(&d2, saved, n, &r) && !r.warnings);
    memset(&f, 0x5A, sizeof f); /* nothing is left of before */
    memset(&e, 0x5A, sizeof e);
    band_from_doc(&d2, &b, &e, &song, &muted);
    flip_from_doc(&f, &e, &d2);
    flip_look(&f, &e, b.style);
    CHECK(b.style == style);
}

static void test_kept(void)
{
    const int soul = style_of("soul"), funk = style_of("funk"), n = sc_style_prog_count(soul);
    on_style(soul, 0); /* nothing of the player's: nothing is kept, and no chord of a style ever is */
    again(soul);
    CHECK(!strstr(saved, "[kept-chords]") && !f.has_own && flip_place(&f, &e, soul) == 0 && flip_stops(&f, soul) == n);

    write_own();
    flip_look(&f, &e, soul);
    const chord_song own = e.now;
    again(soul); /* they are what plays */
    CHECK(!strstr(saved, "[kept-chords]") && same(&e.now, &own) && flip_place(&f, &e, soul) == 0 && flip_stops(&f, soul) == n + 1);
    for (int i = 0; i < n; ++i) { /* on every other stop they are kept, however often it is saved */
        CHECK(go(soul, 1));
        again(soul);
        again(soul);
        CHECK(strstr(saved, "[kept-chords]\nmode = "));
        CHECK(flip_in_style(&e, soul) == i && flip_place(&f, &e, soul) == i + 1 && f.has_own && same(&f.own, &own));
        chord_song s; /* and the style's are what they always were */
        chord_song_of(&s, sc_style_prog_at(soul, i));
        CHECK(same(&s, &e.now) && !strcmp(flip_name(&f, &e), chord_source_title(e.now.source)));
    }
    CHECK(go(soul, 1) && same(&e.now, &own) && !strcmp(flip_name(&f, &e), "YOUR OWN"));

    /* those of another style, too, and in their own mode under another key */
    go(soul, 1);
    e.now.key_root = 7;
    const int left = e.now.source;
    flip_look(&f, &e, funk);
    go(funk, 1);
    again(funk);
    CHECK(strstr(saved, "other-style = ") && f.guest == left && flip_place(&f, &e, funk) == 2);
    CHECK(go(funk, -1) && e.now.source == left && go(funk, -1) && same(&e.now, &own) && e.now.key_root == 7);

    /* and saved on the player's own, the other style's is still there */
    again(funk);
    CHECK(flip_place(&f, &e, funk) == 0 && same(&e.now, &own) && f.guest == left);
    CHECK(flip_stops(&f, funk) == sc_style_prog_count(funk) + 2);
    CHECK(go(funk, 1) && e.now.source == left && go(funk, -1) && same(&e.now, &own));
    e.now.count = 3; /* chords that are written now begin anew, as ever */
    flip_look(&f, &e, funk);
    CHECK(f.guest == -1 && f.has_own && flip_stops(&f, funk) == sc_style_prog_count(funk) + 1);

    /* a general progression is the player's stop, and is kept only as which one it is */
    on_style(soul, 0);
    chord_load(&e, chord_source_find("I-V-vi-IV"));
    flip_look(&f, &e, soul);
    go(soul, 1);
    again(soul);
    CHECK(strstr(saved, "[kept-chords]\nprogression = I-V-vi-IV\n\nend") && go(soul, -1) && !strcmp(flip_name(&f, &e), "I-V-vi-IV"));
}

/* Chords of another song have its name while they are those, and nothing else gets it. */
static void test_taken(void)
{
    const int soul = style_of("soul");
    const char *name = "Harbour #2 # lights";
    on_style(soul, 0);
    write_own();
    const chord_song theirs = e.now;
    chord_load(&e, sc_style_prog_at(soul, 0));
    chord_take(&e, theirs.chord, theirs.count, theirs.key_mode);
    flip_taken(&f, &e, name);
    flip_look(&f, &e, soul);
    CHECK(flip_place(&f, &e, soul) == 0 && !strcmp(flip_name(&f, &e), name));
    again(soul); /* playing */
    CHECK(!strcmp(flip_name(&f, &e), name) && strstr(saved, "[kept-chords]\nsong = Harbour #2 # lights\n\nend"));
    CHECK(go(soul, 1) && !strcmp(flip_name(&f, &e), chord_source_title(e.now.source)));
    again(soul); /* and on another stop */
    CHECK(!strcmp(flip_name(&f, &e), chord_source_title(e.now.source)));
    CHECK(go(soul, -1) && !strcmp(flip_name(&f, &e), name));
    e.now.key_root = 4;
    CHECK(!strcmp(flip_name(&f, &e), name));
    CHECK(chord_delete(&e) == CHORD_DONE);
    flip_look(&f, &e, soul);
    CHECK(!strcmp(flip_name(&f, &e), "YOUR OWN"));
    go(soul, 1);
    again(soul);
    CHECK(!strstr(saved, "song = Harb"));
    CHECK(go(soul, -1) && !strcmp(flip_name(&f, &e), "YOUR OWN"));

    on_style(soul, 0); /* undone to them again */
    chord_take(&e, theirs.chord, theirs.count, theirs.key_mode);
    flip_taken(&f, &e, name);
    flip_look(&f, &e, soul);
    CHECK(chord_delete(&e) == CHORD_DONE);
    flip_look(&f, &e, soul);
    CHECK(chord_undo(&e) && !strcmp(flip_name(&f, &e), name));

    /* a song that is the style's opening to the note does not give the style's own its name */
    chord_song s;
    chord_song_of(&s, sc_style_prog_at(soul, 0));
    chord_take(&e, s.chord, s.count, s.key_mode);
    flip_taken(&f, &e, name);
    flip_look(&f, &e, soul);
    CHECK(!strcmp(flip_name(&f, &e), name) && go(soul, 1));
    CHECK(e.now.source == sc_style_prog_at(soul, 0) && !strcmp(flip_name(&f, &e), chord_source_title(e.now.source)));
    chord_take(&e, theirs.chord, 0, 0); /* a song without chords */
    flip_taken(&f, &e, name);
    flip_look(&f, &e, soul);
    CHECK(!strcmp(flip_name(&f, &e), "NO CHORDS YET"));
}

static int feel_named(int style, const char *id)
{
    for (int i = 0; i < sc_style_feel_count(style); ++i)
        if (!strcmp(sc_style_feel_id(style, i), id))
            return i;
    return -1;
}

/* A press on the CHORDS row or in the list, with the band, as main.c does it. */
static void flip_band(band_state *b, int dir)
{
    CHECK(flip_go(&f, &e, b->style, dir));
    band_chords_feel(b, &e);
    flip_look(&f, &e, b->style);
}
static void pick_band(band_state *b, int source)
{
    chord_load(&e, source);
    band_chords_feel(b, &e);
    flip_look(&f, &e, b->style);
}
static int back_band(band_state *b)
{
    if (chord_flipped(&e))
        band_undo_feel(b, &e, 0);
    const int did = chord_flip_back(&e);
    flip_look(&f, &e, b->style);
    return did;
}

static int written_for(int source)
{
    sc_style_prog p;
    return sc_style_prog_info(source, &p) ? p.feels[0] : -1;
}

/* A progression brings the feel it was written for; nothing else on the row changes the feel. */
static void test_feel(void)
{
    const int blues = style_of("blues"), funk = style_of("funk"), n = sc_style_prog_count(blues);
    band_state b;
    int changed = 0;
    for (int style = 0; style < sc_style_count(); ++style) { /* round every style, both ways */
        band_init(&b, 0);
        band_restyle(&b, style);
        on_style(style, 0);
        for (int dir = -1; dir <= 1; dir += 2)
            for (int i = 0; i < sc_style_prog_count(style); ++i) {
                const int was = b.feel;
                flip_band(&b, dir);
                CHECK(b.feel == written_for(e.now.source) && b.feel < sc_style_feel_count(style));
                changed += b.feel != was;
            }
    }
    CHECK(changed > 0);

    /* the control: round, and back where it began; a style with one feel, or none, stays put */
    for (int style = 0; style < sc_style_count(); ++style) {
        const int count = sc_style_feel_count(style);
        band_init(&b, 0);
        band_restyle(&b, style);
        for (int i = 1; i <= count; ++i)
            CHECK(band_next_feel(&b) == (count > 1) && b.feel == i % count);
    }
    band_init(&b, 0);
    CHECK(!band_next_feel(&b) && b.feel == 0 && b.style == -1);

    /* the player's own chords leave the feel as it is: written, a general one, those of another style, and
     * ones that began as a progression of the style and were changed */
    const int jump = feel_named(blues, "jump");
    CHECK(jump > 0);
    band_init(&b, 0);
    band_restyle(&b, blues);
    on_style(blues, 0);
    write_own();
    flip_look(&f, &e, blues);
    const chord_song own = e.now;
    b.feel = jump;
    flip_band(&b, 1);
    CHECK(b.feel == written_for(e.now.source) && b.feel != jump);
    int feel = b.feel;
    flip_band(&b, -1); /* on to the own ones: the feel stays */
    CHECK(same(&e.now, &own) && b.feel == feel);
    band_set_feel(&b, jump);
    pick_band(&b, chord_source_find("I-V-vi-IV"));
    CHECK(b.feel == jump);
    pick_band(&b, sc_style_prog_at(funk, 1));
    CHECK(b.feel == jump);
    on_style(blues, 0);
    CHECK(chord_delete(&e) == CHORD_DONE);
    flip_look(&f, &e, blues);
    flip_band(&b, 1);
    band_set_feel(&b, jump);
    flip_band(&b, -1);
    CHECK(!strcmp(flip_name(&f, &e), "YOUR OWN") && e.now.source == sc_style_prog_at(blues, 0) && b.feel == jump);

    /* one press takes a run of flips back with the feel from before it, however far it went */
    for (int run = 1; run < n; ++run) {
        on_style(blues, 0);
        write_own();
        flip_look(&f, &e, blues);
        b.feel = jump;
        for (int i = 0; i < run; ++i)
            flip_band(&b, 1);
        feel = b.feel;
        CHECK(feel == written_for(e.now.source) && back_band(&b) && b.feel == jump && !back_band(&b) && b.feel == jump);
        band_undo_feel(&b, &e, 1); /* and doing it again brings it again */
        CHECK(chord_redo(&e) && b.feel == feel);
    }
    /* a feel set by hand after the flip is the player's: the way back leaves it */
    on_style(blues, 0);
    b.feel = 0;
    write_own();
    flip_look(&f, &e, blues);
    for (int i = 0; i < 2; ++i)
        flip_band(&b, 1);
    CHECK(b.feel != 0 && b.feel != jump);
    band_set_feel(&b, jump);
    CHECK(back_band(&b) && b.feel == jump);
    /* undoing something else has nothing to do with it */
    sc_chord heard;
    CHECK(chord_place(&e, BTN_SOUTH, 0, 0, COLOUR_NONE, &heard) == CHORD_DONE);
    band_undo_feel(&b, &e, 0);
    CHECK(b.feel == jump && chord_undo(&e));
    /* nor has a feel of another style with the same number */
    b.feel = 0;
    flip_band(&b, 1);
    flip_band(&b, 1);
    feel = b.feel;
    band_restyle(&b, funk);
    b.feel = feel;
    CHECK(back_band(&b) && b.feel == feel);

    /* picked from the list it is the same, and undo is the same */
    band_restyle(&b, blues);
    on_style(blues, 0);
    for (int i = 1; i < n; ++i) {
        b.feel = jump;
        pick_band(&b, sc_style_prog_at(blues, i));
        CHECK(b.feel == written_for(e.now.source));
        band_undo_feel(&b, &e, 0);
        CHECK(chord_undo(&e) && b.feel == jump);
    }
}

/* What was set by hand is there in every feel, and a feel reached by the control is saved, also with chords
 * of one's own. */
static void test_feel_kept(void)
{
    static sc_song now, back;
    static song_doc d, d2;
    static char text[SONG_TEXT_MAX];
    song_report r;
    band_state b, b2;
    chord_edit e2;
    uint32_t muted;
    const int house = style_of("house");
    band_init(&b, SC_ENGINE_FM);
    band_restyle(&b, house);
    on_style(house, 0);
    memset(&now, 0, sizeof now);
    now.tempo_bpm = 124.0f;
    band_build(&b, &e, 0, &now);
    CHECK(sound_pick_change(&b.sounds[0], &now.seats[0], b.engine, b.style, now.feel, REQ_FAMILY));
    band_build(&b, &e, 0, &now);
    const int mine = sc_seat_voice(&now.seats[0]), keys = b.sounds[0].voice;
    b.fx_pick[FX_SPACE] = 2;
    for (int i = 0; i < sc_style_prog_count(house); ++i) { /* by a progression */
        flip_band(&b, 1);
        band_build(&b, &e, 0, &now);
        CHECK(now.feel == b.feel && sc_seat_voice(&now.seats[0]) == mine && fx_step_of(fx_now(&now, FX_SPACE)) == 2);
    }
    write_own();
    flip_look(&f, &e, house);
    const chord_song own = e.now;
    for (int i = 0; i < sc_style_feel_count(house); ++i) { /* and by the control */
        CHECK(band_next_feel(&b));
        band_build(&b, &e, 0, &now);
        CHECK(now.feel == b.feel && sc_seat_voice(&now.seats[0]) == mine && b.sounds[0].voice == keys);
        CHECK(fx_step_of(fx_now(&now, FX_SPACE)) == 2 && now.tempo_bpm == 124.0f);
        CHECK(now.chord_count == own.count && !memcmp(now.chords, own.chord, own.count * sizeof own.chord[0]));
        band_to_doc(&b, &e, &now, 0, "Porch", &d);
        flip_to_doc(&f, &e, house, &d);
        const size_t n = song_write(&d, text, sizeof text);
        CHECK(n > 0 && song_read(&d2, text, n, &r) && !r.warnings);
        band_from_doc(&d2, &b2, &e2, &back, &muted);
        CHECK(b2.feel == b.feel && back.feel == b.feel && same(&e2.now, &own));
        CHECK(!memcmp(back.seats, now.seats, sizeof now.seats));
        band_build(&b2, &e2, 0, &back); /* the first press after it was opened */
        CHECK(back.feel == b.feel && !memcmp(back.seats, now.seats, sizeof now.seats));
    }
}

/* Every progression in every key on the open row, by the row's own measures: all of them, readable, the
 * sentence whole, and the names beside what stands at the right. */
static void test_room(void)
{
    static const int size[][2] = { { 640, 480 }, { 720, 480 }, { 720, 720 } };
    static flip_spots s;
    int large = 0, all = 0, tight = 0, over = 0;
    for (size_t z = 0; z < sizeof size / sizeof size[0]; ++z) {
        picker p;
        picker_box box[ROW_COUNT];
        picker_init(&p);
        p.row = p.from = ROW_CHORDS;
        picker_layout(&p, size[z][0], size[z][1], 1000.0, 1, box);
        const int w = box[ROW_CHORDS].w - 100, h = box[ROW_CHORDS].h - 6; /* inside() in overlay.c */
        for (int style = 0; style < sc_style_count(); ++style)
            for (int i = 0; i < sc_style_prog_count(style); ++i) {
                const char *note = style_prog_note(sc_style_prog_at(style, i));
                int notes = 0;
                for (; *note; ++notes)
                    for (note += font_line(FONT_UI_M, note, w); *note == ' '; ++note) {}
                CHECK(notes <= FLIP_NOTE_LINES);
                on_style(style, i);
                CHECK(font_measure(FONT_UI_M, flip_name(&f, &e)) + 14 + font_measure(FONT_UI_M, "FROM THE NEXT BAR") <= w);
                /* as a guest it says which style it is from: whole beside its bars, and never into the notice */
                char from[40] = "from ";
                const char *id = sc_style_label(style); /* as style_name() in overlay.c */
                size_t c = 5;
                for (; *id && *id != '/' && c < sizeof from - 1; ++id)
                    from[c++] = (char)toupper((unsigned char)*id);
                while (from[c - 1] == ' ')
                    --c;
                from[c] = '\0';
                const int name = font_measure(FONT_UI_M, flip_name(&f, &e)), label = font_measure(FONT_UI_M, from);
                for (int waits = 0; waits < 2; ++waits) {
                    const int side = font_measure(FONT_UI_M, waits ? "FROM THE NEXT BAR" : "32 bars");
                    const int room = flip_from_room(w, name, side), drawn = label < room ? label : room;
                    CHECK(!drawn || name + drawn + side + 2 * FLIP_FROM_GAP <= w);
                    /* while it slides, too: the end of the slide each way, half of it, and where it stands */
                    const slide_room line = flip_name_room(w, side);
                    for (int dx = -SLIDE_SPAN; dx <= SLIDE_SPAN; dx += SLIDE_SPAN / 2) {
                        const int x[2] = { 0, name + FLIP_FROM_GAP }, wide[2] = { name, drawn };
                        for (int k = 0; k < 2; ++k) {
                            int x0, x1;
                            if (!slide_shown(line, x[k], wide[k], dx, &x0, &x1))
                                continue;
                            CHECK(x0 >= 0 && x1 + SLIDE_GAP <= w - side);
                            CHECK(dx || (x0 == x[k] && x1 == x[k] + wide[k])); /* nothing is cut at rest */
                            over += x[k] + dx + wide[k] > w - side;
                        }
                    }
                    if (!waits && drawn != label)
                        printf("%d wide: %s %s: %d of %d\n", size[z][0], flip_name(&f, &e), from, drawn, label);
                    CHECK(waits || drawn == label);
                    tight += drawn < label;
                }
                for (int root = 0; root < 12; ++root) {
                    e.now.key_root = (uint8_t)root;
                    const int fits = flip_spots_make(&s, &e, w, flip_chords_h(h, notes));
                    if (!fits || s.face == FONT_UI_S)
                        printf("%d wide: %s in %d: %d chords, %s\n", size[z][0], flip_name(&f, &e), root, s.count, fits ? "small" : "cut");
                    CHECK(fits && s.face != FONT_UI_S);
                    large += s.face == FONT_UI_L;
                    ++all;
                    for (int k = 1; k < s.count; ++k)
                        CHECK(s.y[k] > s.y[k - 1] || s.x[k] >= s.x[k - 1] + font_measure(s.face, s.name[k - 1]) + 9);
                }
            }
    }
    printf("%d of %d in the large face\n", large, all);
    CHECK(2 * large > all && tight > 0 && over > 0); /* there are some that need the cut, at rest and sliding */
}

int main(void)
{
    test_round();
    test_own();
    test_guest();
    test_nothing();
    test_heard();
    test_kept();
    test_taken();
    test_feel();
    test_feel_kept();
    test_room();
    printf("test_chord_flip: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
