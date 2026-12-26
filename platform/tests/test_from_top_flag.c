/* Which changes make the next song start from its first chord, and for how long. Plain C, no SDL. */
#include "follow.h"
#include "from_top.h"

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

static from_top t;
static chord_edit e;

static int post(void) /* as the app does before a bar line; returns what the command says */
{
    const int on = t.on;
    from_top_posted(&t, &e);
    return on;
}

static void begin(void)
{
    memset(&t, 0, sizeof t);
    chord_edit_init(&e);
    post();
}

static void pick(int source)
{
    chord_load(&e, source);
    from_top_new(&t);
}

static void write_chord(int slot)
{
    sc_chord heard;
    e.cursor = slot;
    e.advance = 0;
    CHECK(chord_place(&e, BTN_NORTH, 1, 0, COLOUR_NINTH, &heard) == CHORD_DONE);
}

static void back(int redo, int writing)
{
    const int whole = chord_step_whole(&e, redo);
    CHECK(redo ? chord_redo(&e) : chord_undo(&e));
    from_top_back(&t, &e, whole, writing);
}

static void test_post(void)
{
    begin();
    CHECK(!post());
    pick(3);
    CHECK(post());
    CHECK(!post()); /* the next one stands on its own */
    pick(3);        /* the one that is there is a pick too */
    CHECK(post());
    pick(CHORD_SOURCE_EMPTY);
    CHECK(post());
}

static void test_writing(void)
{
    begin();
    write_chord(0);
    CHECK(!post());
    CHECK(chord_part(&e, COLOUR_SEVENTH) == CHORD_DONE);
    CHECK(!post());
    CHECK(chord_delete(&e) == CHORD_DONE);
    CHECK(!post());
    e.detail = e.on_key = 1;
    for (e.column = KEY_ROOT; e.column < CHORD_KEY_COLS; ++e.column) {
        CHECK(chord_detail_change(&e, 1) == CHORD_DONE);
        CHECK(!post());
    }
}

/* Several changes in one bar are one song. */
static void test_batch(void)
{
    begin();
    pick(3);
    write_chord(1);
    CHECK(post()); /* written into right after it was picked: still from the top */
    write_chord(2);
    CHECK(!post());
    write_chord(1);
    pick(4);
    CHECK(post());
    pick(5);
    write_chord(0);
    back(0, 1); /* only the chord */
    CHECK(post());
}

static void test_back(void)
{
    begin();
    pick(3);
    post();
    back(0, 0); /* in the list */
    CHECK(post());
    back(1, 0);
    CHECK(post());
    back(0, 1); /* on the Chords screen */
    CHECK(!post());
    back(1, 1);
    CHECK(!post());

    write_chord(1); /* a single chord, also when it is taken back in the list */
    post();
    back(0, 0);
    CHECK(!post());
    back(1, 0);
    CHECK(!post());

    pick(4); /* taken back before it was heard: nothing is new */
    back(0, 0);
    CHECK(!post());
    pick(4);
    back(0, 1);
    CHECK(!post());
}

static void test_steps(void)
{
    begin();
    CHECK(!chord_step_whole(&e, 0) && !chord_step_whole(&e, 1));
    chord_load_with_style(&e, 4, 5);
    CHECK(chord_step_whole(&e, 0) && !chord_step_whole(&e, 1));
    write_chord(0);
    CHECK(!chord_step_whole(&e, 0));
    chord_undo(&e);
    CHECK(chord_step_whole(&e, 0) && !chord_step_whole(&e, 1));
    chord_undo(&e);
    CHECK(!chord_step_whole(&e, 0) && chord_step_whole(&e, 1));
    chord_take(&e, e.now.chord, 2, 0);
    CHECK(chord_step_whole(&e, 0));
}

/* A style asks for it when it brought its chords, not when the song is the player's. */
static void test_style(void)
{
    follow f;
    float tempo = 0.0f;
    begin();
    follow_start(&f, 0, 0, 0, &e, &tempo);
    post();
    if (follow_style(&f, 1, 0, 0, &e, &tempo))
        from_top_new(&t);
    CHECK(post());
    write_chord(0);
    follow_look(&f, &e, tempo);
    if (follow_style(&f, 2, 0, 0, &e, &tempo))
        from_top_new(&t);
    CHECK(!post());
}

int main(void)
{
    test_post();
    test_writing();
    test_batch();
    test_back();
    test_steps();
    test_style();
    printf("%d checks, %d failures\n", checks, failures);
    return failures != 0;
}
