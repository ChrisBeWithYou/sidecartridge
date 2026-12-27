/* The form of a loop: which marks make one, what the sections are, that a song with its marks is heard as
 * the same song without them, and that a held chord keeps them. */
#include "sc_internal.h"
#include "test_util.h"

static void loop_of(sc_song *s, int count, int length)
{
    sc_song_demo(s);
    memset(s->chords, 0, sizeof s->chords);
    s->chord_count = (uint8_t)count;
    for (int i = 0; i < count; ++i) {
        const sc_slot f = { (uint8_t)(i * 3 % 7), 0, 0, 1, 0, 0, 0, 0 };
        sc_slot_pack(s->chords[i].h, &f);
        s->chords[i].top_tone = -1;
        s->chords[i].top_octave = 4;
        s->chords[i].length_16ths = (uint16_t)length;
    }
}

/* "AABA" at these chords. */
static void mark(sc_song *s, const char *letters, const int *at)
{
    for (int i = 0; letters[i]; ++i)
        s->chords[at[i]].section = (uint8_t)(letters[i] - 'A' + 1);
}

static sc_form_why why_of(const sc_song *s)
{
    sc_form_why why;
    sc_section out[SC_MAX_SECTIONS];
    memset(out, 0xA5, sizeof out);
    const int n = sc_song_sections(s, out, &why);
    CHECK((n > 0) == (why == SC_FORM_OK) && sc_song_sections(s, NULL, NULL) == n);
    CHECK(n || out[0].letter == 0xA5); /* nothing is written when there is none */
    return why;
}

static void test_rules(void)
{
    static sc_song s;
    sc_section x[SC_MAX_SECTIONS];
    sc_form_why why;
    loop_of(&s, 32, 16);
    CHECK(why_of(&s) == SC_FORM_NONE);
    mark(&s, "AABA", (const int[]){ 0, 8, 16, 24 });
    CHECK(sc_song_sections(&s, x, &why) == 4 && why == SC_FORM_OK);
    for (int i = 0; i < 4; ++i)
        CHECK(x[i].letter == (i == 2 ? 2 : 1) && x[i].chord == 8 * i && x[i].chords == 8 && x[i].bar == 8 * i && x[i].bars == 8);
    CHECK(x[0].statement == 1 && x[1].statement == 2 && x[2].statement == 1 && x[3].statement == 3);
    CHECK(!x[0].varied && x[1].varied && !x[2].varied && x[3].varied);
    for (int i = 0; i < 8; ++i)
        memcpy(s.chords[8 + i].h, s.chords[i].h, 4);
    CHECK(sc_song_sections(&s, x, NULL) == 4 && !x[1].varied && x[3].varied);
    s.chords[9].push = SC_PUSH_8TH;
    CHECK(sc_song_sections(&s, x, NULL) == 4 && x[1].varied);
    s.chords[9].push = SC_PUSH_NONE;
    s.chords[8].push = SC_PUSH_QUARTER; /* the section stays on its bar line */
    CHECK(sc_song_sections(&s, x, NULL) == 4 && x[1].bar == 8 && x[1].varied);
    s.chords[8].push = SC_PUSH_NONE;
    s.chords[8].length_16ths = 8;
    s.chords[9].length_16ths = 24;
    CHECK(sc_song_sections(&s, x, NULL) == 4 && x[1].varied);
    s.chords[9].length_16ths = 16;
    CHECK(why_of(&s) == SC_FORM_OFF_BAR);
    s.chords[8].length_16ths = 16;
    s.chords[31].length_16ths = 8;
    CHECK(why_of(&s) == SC_FORM_LOOP);
    s.chords[31].length_16ths = 32;
    CHECK(why_of(&s) == SC_FORM_LOOP); /* 33 bars */
    s.chords[31].length_16ths = 16;
    s.chords[24].section = 4;
    CHECK(why_of(&s) == SC_FORM_LETTER);
    s.chords[24].section = 0;
    s.chords[31].section = 2;
    CHECK(why_of(&s) == SC_FORM_SHORT);
    s.chords[31].section = 0;
    s.chords[0].section = 0;
    CHECK(why_of(&s) == SC_FORM_FIRST);

    loop_of(&s, 32, 16);
    s.chords[0].section = 1;
    CHECK(why_of(&s) == SC_FORM_COUNT);
    for (int i = 0; i < 8; ++i)
        s.chords[4 * i].section = (uint8_t)(1 + i % 3);
    CHECK(sc_song_sections(&s, x, NULL) == 8 && x[7].bar == 28 && x[7].statement == 3 && x[7].letter == 2);
    s.chords[2].section = 1;
    CHECK(why_of(&s) == SC_FORM_COUNT);

    s.chord_count = 0;
    CHECK(why_of(&s) == SC_FORM_NONE);
    s.chord_count = 200; /* the engine reads 32 of them */
    s.chords[2].section = 0;
    CHECK(sc_song_sections(&s, NULL, NULL) == 8);
    s.chord_count = 32;
    s.chords[4].length_16ths = 0;
    s.chords[5].length_16ths = 32;
    CHECK(sc_song_sections(&s, x, NULL) == 8 && x[1].bar == 4 && x[1].bars == 4);
    s.chords[4].length_16ths = 0xFFFF;
    CHECK(why_of(&s) != SC_FORM_OK);
}

static uint64_t heard(test_engine *t, const sc_song *s, bool hold)
{
    enum { BLOCK = 256 };
    float b[2 * BLOCK];
    uint64_t h = 1469598103934665603ull;
    const sc_config cfg = { 32000, BLOCK };
    t->e = sc_engine_init(t->mem, sc_engine_size(&cfg), &cfg);
    te_post_song(t, s);
    te_post(t, SC_CMD_PLAY);
    for (int k = 0; k < 32000 * 8 / BLOCK; ++k) {
        if (hold && (k == 60 || k == 500)) {
            sc_cmd c;
            memset(&c, 0, sizeof c);
            c.type = k == 60 ? SC_CMD_HOLD_CHORD : SC_CMD_RELEASE_CHORD;
            c.u.hold.h[0] = 3;
            CHECK(sc_engine_post(t->e, &c));
        }
        sc_engine_render(t->e, b, BLOCK);
        for (int i = 0; i < 2 * BLOCK; ++i) {
            uint32_t bits;
            memcpy(&bits, &b[i], sizeof bits);
            h = (h ^ bits) * 1099511628211ull;
        }
    }
    return h;
}

/* Until a player reads the marks nobody may hear them. */
static void test_same_sound(test_engine *t)
{
    static sc_song a, b;
    int songs = 0;
    FOR_PLAYED_STYLES(style, 0) {
        loop_of(&a, 8, 16);
        a.tempo_bpm = 240.0f; /* all eight bars in the time there is */
        sc_song_apply_style(&a, style, -1, SC_TIER_GROOVE, false);
        sc_song_set_engine(&a, (uint8_t)(style % SC_ENGINE_COUNT));
        sc_song_compile(&a);
        b = a;
        mark(&b, "ABA", (const int[]){ 0, 2, 4 });
        CHECK(a.frames_sig == sc__song_frames_sig(&b));
        CHECK_MSG(heard(t, &a, songs % 4 == 0) == heard(t, &b, songs % 4 == 0), "%s hears its form", sc_style_id(style));
        ++songs;
    }
    printf("sections: %d styles sound the same with a form\n", songs);
}

/* A held chord is a chord a bar; its sections start where the loop's do. */
static void test_hold(void)
{
    static sc_song s;
    static sc_hold h;
    sc_section x[SC_MAX_SECTIONS], y[SC_MAX_SECTIONS];
    const sc_held_chord c = { { 4, 0, 0, 0 }, 0, 0 };
    loop_of(&s, 8, 32);
    mark(&s, "ABAC", (const int[]){ 0, 2, 4, 7 });
    sc_song_compile(&s);
    sc__hold_plan(&h, 0, &s, &c);
    const int n = sc_song_sections(&s, x, NULL);
    CHECK(n == 4 && sc_song_sections(&h.song[0], y, NULL) == n);
    for (int i = 0; i < n; ++i)
        CHECK(x[i].letter == y[i].letter && x[i].bar == y[i].bar && x[i].bars == y[i].bars && y[i].chord == y[i].bar);
    memset(s.chords, 0, sizeof s.chords[0]); /* no length: the loop is shorter and the marks no form */
    s.chords[7].length_16ths = 24;
    sc__hold_plan(&h, 1, &s, &c);
    CHECK(sc_song_sections(&h.song[1], NULL, NULL) == 0);
    for (int i = 0; i < h.song[1].chord_count; ++i)
        CHECK(!h.song[1].chords[i].section);
}

int main(void)
{
    test_engine t = te_make(32000, 256);
    test_rules();
    test_hold();
    test_same_sound(&t);
    te_free(&t);
    return test_finish("test_sections");
}
