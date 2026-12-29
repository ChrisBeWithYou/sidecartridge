/* The tempo moves with the feel only where it must: the rule over every feel of every style, the feel button,
 * progressions that bring their feel, and the way back. No SDL. */
#include "feel_tempo.h"
#include "follow.h"
#include "test_util.h"

static band_state b;
static chord_edit e;
static feel_tempo t;
static float tempo;

static int is(float want) { return !(tempo < want) && !(tempo > want); }

static int style_of(const char *id)
{
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(sc_style_id(i), id))
            return i;
    return -1;
}

static int feel_of(int style, const char *id)
{
    for (int i = 0; i < sc_style_feel_count(style); ++i)
        if (!strcmp(sc_style_feel_name(style, i, false), id))
            return i;
    return -1;
}

/* The nth progression of a style that is written for a feel first. */
static int prog_in(int style, int feel, int nth)
{
    sc_style_prog p;
    for (int i = 0; i < sc_style_prog_count(style); ++i)
        if (sc_style_prog_info(sc_style_prog_at(style, i), &p) && p.feels[0] == feel && nth-- == 0)
            return sc_style_prog_at(style, i);
    return -1;
}

static float start_of(int style, int feel)
{
    int bpm[3] = { 0, 0, 0 };
    CHECK(sc_style_feel_tempo(style, feel, false, bpm));
    return (float)bpm[1];
}

static void begin(int style, int feel, float at)
{
    band_init(&b, SC_ENGINE_FM);
    band_restyle(&b, style);
    band_set_feel(&b, feel);
    chord_edit_init(&e);
    chord_load_with_style(&e, prog_in(style, feel, 0), 0);
    e.undos = 0;
    feel_tempo_settled(&t);
    tempo = at;
}

static void heard(void) { feel_tempo_settled(&t); }
static void by_hand(float to) { tempo = to; feel_tempo_settled(&t); }
static int west(void) { return feel_tempo_next(&t, &b, &tempo); }
static void flip(int prog)
{
    CHECK(prog >= 0);
    chord_flip_load(&e, prog);
    feel_tempo_chords(&t, &b, &e, &tempo);
}
static void undo(void)
{
    feel_tempo_undo(&t, &b, &e, 0, &tempo);
    CHECK(chord_undo(&e));
}
static void redo(void)
{
    feel_tempo_undo(&t, &b, &e, 1, &tempo);
    CHECK(chord_redo(&e));
}

static void test_rule(void)
{
    static const int slow[3] = { 50, 62, 76 };
    static const struct { float at, to; } c[] = {
        { 60.0f, 60.0f }, { 50.0f, 50.0f }, { 76.0f, 76.0f }, { 49.0f, 62.0f }, { 49.9f, 62.0f },
        { 77.0f, 62.0f }, { 76.1f, 62.0f }, { 240.0f, 62.0f }, { 40.0f, 62.0f }
    };
    for (size_t i = 0; i < sizeof c / sizeof c[0]; ++i) {
        tempo = feel_tempo_for(slow, c[i].at);
        CHECK_MSG(is(c[i].to), "%.1f becomes %.1f", (double)c[i].at, (double)tempo);
    }
}

/* West round every style from every tempo the Stage can set: it moves where the feel does not reach, and to
 * a place that the feel does. */
static void test_every_feel(void)
{
    int moved = 0, stayed = 0, one_range = 0, feels = 0;
    for (int style = 0; style < sc_style_count(); ++style)
        for (int feel = 0; feel < sc_style_feel_count(style); ++feel, ++feels)
            for (int next = 0; next < 2; ++next) {
                int bpm[3] = { 0, 0, 0 };
                CHECK_MSG(sc_style_feel_tempo(style, feel, next != 0, bpm) && 40 <= bpm[0] && bpm[0] < bpm[2] &&
                              bpm[2] <= 240 && bpm[0] <= bpm[1] && bpm[1] <= bpm[2],
                          "%s, feel %d: %d, %d to %d", sc_style_id(style), feel, bpm[1], bpm[0], bpm[2]);
            }
    printf("%d styles, %d feels with a tempo of their own\n", sc_style_count(), feels);
    for (int style = 0; style < sc_style_count(); ++style)
        for (int next = 0; next < 2; ++next)
            for (int at = 40; at <= 240; ++at) {
                begin(style, 0, (float)at);
                b.drums_next = next;
                for (int i = 0; i < sc_style_feel_count(style); ++i, heard()) {
                    int old[3], bpm[3];
                    const float was = tempo;
                    CHECK(sc_style_feel_tempo(style, b.feel, next != 0, old));
                    if (!west()) {
                        CHECK(is(was));
                        break;
                    }
                    CHECK(sc_style_feel_tempo(style, b.feel, next != 0, bpm));
                    const int in = was >= (float)bpm[0] && was <= (float)bpm[2];
                    CHECK_MSG(is(in ? was : (float)bpm[1]), "%s, feel %d, from %.0f: %.0f", sc_style_id(style), b.feel,
                              (double)was, (double)tempo);
                    CHECK(tempo >= 40.0f && tempo <= 240.0f && tempo >= (float)bpm[0] && tempo <= (float)bpm[2]);
                    in ? ++stayed : ++moved;
                    if (was >= (float)old[0] && was <= (float)old[2] && old[0] == bpm[0] && old[2] == bpm[2]) {
                        CHECK(is(was)); /* two feels of one range: never */
                        ++one_range;
                    }
                }
            }
    printf("moved %d times, stayed %d, %d between feels of one range\n", moved, stayed, one_range);
    CHECK(moved > 0 && stayed > 0 && one_range > 0);

    /* one range for all of them: nothing moves, however often */
    static const int all[3] = { 90, 100, 120 };
    tempo = 117.0f;
    for (int i = 0; i < 5; ++i)
        tempo = feel_tempo_for(all, tempo);
    CHECK(is(117.0f));

    begin(style_of("blues"), 0, 112.0f); /* and without a style there is no feel */
    b.style = -1;
    CHECK(!west() && is(112.0f));
}

/* A feel that was passed within a bar is not heard, and the tempo that plays is judged again. */
static void test_passing(void)
{
    const int blues = style_of("blues"), slow = feel_of(blues, "Slow 12/8");
    const float start = start_of(blues, slow);
    begin(blues, slow - 1, 112.0f);
    CHECK(west() && b.feel == slow && is(start));
    CHECK(west() && is(112.0f)); /* the rhumba reaches there */

    begin(blues, slow - 1, 112.0f); /* heard in between, it is the tempo that plays */
    CHECK(west() && is(start));
    heard();
    CHECK(west() && is(start_of(blues, slow + 1)));

    begin(blues, slow - 1, 112.0f); /* set by hand in between, that is the one */
    CHECK(west() && is(start));
    by_hand(start + 5.0f);
    CHECK(west() && is(start_of(blues, slow + 1)));
}

static void test_chords(void)
{
    const int blues = style_of("blues"), slow = feel_of(blues, "Slow 12/8");
    const float start = start_of(blues, slow);
    sc_style_prog p;
    int other = 0;

    begin(blues, 0, 112.0f);
    flip(prog_in(blues, slow, 0));
    CHECK(b.feel == slow && is(start));
    heard();
    undo();
    CHECK(b.feel == 0 && is(112.0f));
    heard();
    redo();
    CHECK(b.feel == slow && is(start));
    undo();
    CHECK(b.feel == 0 && is(112.0f));

    /* the feel's start, also where the progression was written at another tempo */
    for (int i = 0; i < sc_style_prog_count(blues); ++i)
        if (sc_style_prog_info(sc_style_prog_at(blues, i), &p) && p.feels[0] == slow) {
            begin(blues, 0, 112.0f);
            flip(sc_style_prog_at(blues, i));
            CHECK(is(start));
            other += (float)p.tempo_bpm < start || (float)p.tempo_bpm > start;
        }
    printf("%d slow blues progressions have a tempo of their own\n", other);

    begin(blues, 0, 100.0f); /* a feel that reaches there: nothing moves, there or back */
    flip(prog_in(blues, feel_of(blues, "Rhumba"), 0));
    CHECK(b.feel != 0 && is(100.0f));
    undo();
    CHECK(b.feel == 0 && is(100.0f));

    begin(blues, 0, 200.0f); /* the same feel: no change, no move, however far out */
    flip(prog_in(blues, 0, 1));
    CHECK(b.feel == 0 && is(200.0f));

    begin(blues, 0, 40.0f); /* general chords, and those of another style */
    chord_flip_load(&e, 0);
    feel_tempo_chords(&t, &b, &e, &tempo);
    CHECK(b.feel == 0 && is(40.0f));
    flip(prog_in(style_of("house"), 1, 0));
    CHECK(b.feel == 0 && is(40.0f));
}

/* A run of flips is one step back, to where it began. */
static void test_run(void)
{
    const int blues = style_of("blues"), slow = feel_of(blues, "Slow 12/8");
    const float start = start_of(blues, slow);
    begin(blues, 0, 112.0f);
    flip(prog_in(blues, slow, 0));
    heard();
    flip(prog_in(blues, 0, 1)); /* the slow tempo played, so this feel begins at its own */
    CHECK(b.feel == 0 && is(start_of(blues, 0)));
    heard();
    CHECK(e.undos == 1);
    undo();
    CHECK(b.feel == 0 && is(112.0f));

    begin(blues, 0, 112.0f); /* the same within a bar */
    flip(prog_in(blues, slow, 0));
    flip(prog_in(blues, 0, 1));
    CHECK(b.feel == 0 && is(112.0f));
    undo();
    CHECK(is(112.0f));

    begin(blues, 0, 112.0f); /* West in between: back to that feel and what it played at */
    flip(prog_in(blues, slow, 0));
    heard();
    CHECK(west());
    const int feel = b.feel;
    const float then = tempo;
    heard();
    flip(prog_in(blues, slow, 0) == e.now.source ? prog_in(blues, slow, 1) : prog_in(blues, slow, 0));
    CHECK(b.feel == slow && is(start));
    undo();
    CHECK(b.feel == feel && is(then));
}

static void test_by_hand(void)
{
    const int blues = style_of("blues"), slow = feel_of(blues, "Slow 12/8");
    const float start = start_of(blues, slow);

    begin(blues, 0, 112.0f); /* the tempo set by hand outlives the way back, and the way there again */
    flip(prog_in(blues, slow, 0));
    heard();
    by_hand(70.0f);
    undo();
    CHECK(b.feel == 0 && is(70.0f));
    redo();
    CHECK(b.feel == slow && is(70.0f));
    undo();
    CHECK(b.feel == 0 && is(70.0f));

    begin(blues, 0, 112.0f); /* set after the way back: a redo brings the feel in by the rule */
    flip(prog_in(blues, slow, 0));
    heard();
    undo();
    heard();
    by_hand(90.0f);
    redo();
    CHECK(b.feel == slow && is(start));
    heard();
    undo();
    CHECK(b.feel == 0 && is(90.0f));

    begin(blues, 0, 112.0f); /* the feel changed by hand stays, and the tempo with it */
    flip(prog_in(blues, slow, 0));
    heard();
    CHECK(west());
    heard();
    const int feel = b.feel;
    const float then = tempo;
    undo();
    CHECK(b.feel == feel && is(then));

    begin(blues, 0, 112.0f); /* chords that are written move nothing back */
    CHECK(west());
    heard();
    sc_chord c;
    CHECK(chord_place(&e, BTN_SOUTH, 0, 0, 0, &c) == CHORD_DONE);
    undo();
    CHECK(b.feel == slow && is(start));
}

/* The feel button leaves the song as much the app's as it was: another style still brings its chords. */
static void test_follow(void)
{
    const int blues = style_of("blues"), soul = style_of("soul");
    follow f;
    begin(blues, 0, 0.0f);
    follow_start(&f, blues, 0, 0, &e, &tempo);
    CHECK(west());
    follow_tempo(&f, tempo);
    follow_look(&f, &e, tempo);
    CHECK(f.on && follow_style(&f, soul, 0, 0, &e, &tempo));

    CHECK(west());
    follow_tempo(&f, tempo);
    by_hand(tempo + 5.0f);
    follow_look(&f, &e, tempo);
    CHECK(!f.on && !follow_style(&f, blues, 0, 0, &e, &tempo));
}

static void test_steps(void)
{
    float bpm = 104.0f;
    for (int i = 0; i < 14; ++i)
        bpm = tempo_by_hand(bpm, -1);
    CHECK(!tempo_differs(bpm, 90.0f) && tempo_differs(bpm, 90.5f));
    CHECK(!tempo_differs(tempo_by_hand(104.5f, 1), 106.0f)); /* shown as 105 */
    CHECK(!tempo_differs(tempo_by_hand(104.5f, -1), 104.0f));
    CHECK(!tempo_differs(tempo_by_hand(104.4f, 1), 105.0f) && !tempo_differs(tempo_by_hand(104.4f, -1), 103.0f));
    CHECK(!tempo_differs(tempo_by_hand(239.0f, 5), 240.0f) && !tempo_differs(tempo_by_hand(41.0f, -5), 40.0f));
}

int main(void)
{
    test_steps();
    test_rule();
    test_every_feel();
    test_passing();
    test_chords();
    test_run();
    test_by_hand();
    test_follow();
    return test_finish("test_feel_tempo");
}
