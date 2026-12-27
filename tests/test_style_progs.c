/* The progressions of the styles: every one can be played, is as long as it says, has an id of its own,
 * suits a feel, and comes back from a song file as it was; and the one a style opens with loops.
 *
 *   test_style_progs [all]   with it every style is rendered, else every fourth (under an emulator) */
#include "band_style_progs.h"
#include "song_file.h"
#include "style_prog_notes.h"
#include "test_util.h"

#include <limits.h>

#define RATE 32000u

static bool same_chords(const sc_song *a, const sc_song *b)
{
    return a->chord_count == b->chord_count && a->key_mode == b->key_mode &&
           !memcmp(a->chords, b->chords, sizeof a->chords) && a->frames_sig == b->frames_sig &&
           !memcmp(a->frames, b->frames, sizeof a->frames);
}

static void test_entry(int style, int prog)
{
    sc_style_prog p;
    sc_song s, kept;
    CHECK(sc_style_prog_info(prog, &p));
    sc_song_demo(&s);
    s.key_root = 1;
    s.tempo_bpm = 99.0f;
    kept = s;
    CHECK_MSG(sc_song_apply_style_prog(&s, prog, false), "%s", p.id);
    CHECK_MSG(s.key_root == 1 && s.tempo_bpm == 99.0f && s.key_mode == p.key_mode, "%s: key or tempo moved", p.id);
    CHECK_MSG(!memcmp(s.seats, kept.seats, sizeof s.seats), "%s: the band was touched", p.id);
    CHECK_MSG(sc_song_apply_style_prog(&s, prog, true), "%s", p.id);
    CHECK_MSG(s.key_root == p.key_root && s.tempo_bpm == (float)p.tempo_bpm, "%s: key and tempo", p.id);

    int length = 0;
    CHECK_MSG(p.chord_count >= 1 && p.chord_count <= SC_MAX_CHORDS && s.chord_count == p.chord_count, "%s: %d chords",
              p.id, p.chord_count);
    for (int i = 0; i < s.chord_count; ++i) {
        const sc_chord *c = &s.chords[i];
        length += c->length_16ths;
        CHECK_MSG(sc_slot_valid(c->h) && !(s.frames[i].flags & SC_HF_INVALID) && s.frames[i].tone_count > 0,
                  "%s: chord %d", p.id, i + 1);
        CHECK_MSG(c->length_16ths > 0 && c->push < SC_PUSH_COUNT && c->top_tone == -1 && c->top_octave == 4 &&
                      c->section <= SC_SECTION_LETTERS,
                  "%s: chord %d", p.id, i + 1);
    }
    sc_form_why why;
    (void)sc_song_sections(&s, NULL, &why);
    CHECK_MSG(why == SC_FORM_OK || why == SC_FORM_NONE, "%s: marks that are no form (%d)", p.id, (int)why);
    CHECK_MSG(p.bars >= 1 && p.bars <= SC_MAX_LOOP_BARS && length == p.bars * 16, "%s: %d 16ths, %d bars", p.id,
              length, p.bars);
    CHECK_MSG(sc_song_loop_frames(&s, 48000u) ==
                  (uint64_t)((double)length * SC_TICKS_PER_16 * 60.0 * 48000.0 / ((double)s.tempo_bpm * SC_PPQ) + 0.5),
              "%s: the engine plays another length", p.id);

    CHECK_MSG(p.style == style && p.key_root < 12 && p.key_mode < SC_MODE_COUNT, "%s", p.id);
    CHECK_MSG(strlen(p.id) <= 40 && !strncmp(p.id, sc_style_id(style), strlen(sc_style_id(style))), "%s", p.id);
    CHECK_MSG(p.name[0] && strlen(p.name) <= 24, "%s: %s", p.id, p.name);
    CHECK_MSG(sc_style_prog_find(p.id) == prog, "%s: not the only one", p.id);
    for (int i = 0; i < sc_progression_count(); ++i)
        CHECK_MSG(strcmp(p.id, sc_progression_id(i)), "%s is a general id too", p.id);
    int bpm[3] = { 0, 0, 0 };
    CHECK_MSG(p.feel_count >= 1 && p.feel_count <= SC_STYLE_PROG_FEELS, "%s", p.id);
    for (int i = 0; i < p.feel_count; ++i)
        CHECK_MSG(p.feels[i] < sc_style_feel_count(style), "%s: feel %d", p.id, p.feels[i]);
    CHECK(sc_style_feel_tempo(style, p.feels[0], false, bpm));
    CHECK_MSG(p.tempo_bpm >= bpm[0] && p.tempo_bpm <= bpm[2], "%s: %d BPM", p.id, p.tempo_bpm);
    const char *note = style_prog_note(prog);
    CHECK_MSG(note && note[0] && strlen(note) <= 160, "%s: its note", p.id);

    /* through a song file */
    static song_doc d, back;
    static char text[SONG_TEXT_MAX];
    song_report rep;
    song_doc_init(&d);
    CHECK(sc_song_apply_style_prog(&d.song, prog, true));
    d.band.style = (int16_t)style;
    d.band.progression = (int16_t)prog;
    const size_t n = song_write(&d, text, sizeof text);
    CHECK_MSG(n > 0 && song_read(&back, text, n, &rep) && rep.warnings == 0, "%s: line %d %s", p.id, rep.error.line,
              rep.error.text);
    CHECK_MSG(same_chords(&d.song, &back.song) && back.song.key_root == p.key_root &&
                  back.song.tempo_bpm == (float)p.tempo_bpm,
              "%s: other chords after saving", p.id);
    CHECK_MSG(back.band.progression == prog && strstr(text, p.id), "%s: the song forgot where its chords are from", p.id);
}

static void test_tables(void)
{
    int all = 0;
    for (int style = 0; style < sc_style_count(); ++style) {
        const int n = sc_style_prog_count(style);
        int starts = 0;
        CHECK_MSG(n > 0, "%s has none", sc_style_id(style));
        for (int i = 0; i < n; ++i, ++all) {
            sc_style_prog p;
            const int prog = sc_style_prog_at(style, i);
            CHECK(prog == SC_STYLE_PROG_FIRST + all);
            test_entry(style, prog);
            starts += sc_style_prog_info(prog, &p) && p.start;
        }
        CHECK_MSG(starts == 1, "%s has %d to start with", sc_style_id(style), starts);

        /* one for every feel, by the rule */
        for (int feel = -1; feel <= sc_style_feel_count(style); ++feel) {
            const int got = sc_style_prog_opening(style, feel);
            const bool known = feel >= 0 && feel < sc_style_feel_count(style);
            int start = -1, first = -1;
            bool start_lists = false;
            for (int i = n - 1; i >= 0; --i) {
                sc_style_prog p;
                CHECK(sc_style_prog_info(sc_style_prog_at(style, i), &p));
                bool has = false;
                for (int k = 0; k < p.feel_count; ++k)
                    has = has || p.feels[k] == feel;
                if (has) first = sc_style_prog_at(style, i);
                if (p.start) {
                    start = sc_style_prog_at(style, i);
                    start_lists = has;
                }
            }
            CHECK_MSG(got == (start_lists || first < 0 ? start : first), "%s feel %d", sc_style_id(style), feel);
            CHECK_MSG(!known || first >= 0, "%s feel %d: nothing suits it", sc_style_id(style), feel);
            for (int next = 0; known && next < 2; ++next) {
                int bpm[3];
                const int tempo = sc_style_prog_tempo(got, feel, next != 0);
                CHECK(sc_style_feel_tempo(style, feel, next != 0, bpm));
                CHECK_MSG(tempo >= bpm[0] && tempo <= bpm[2], "%s feel %d at %d BPM", sc_style_id(style), feel, tempo);
            }
        }
        for (int next = 0; next < 2; ++next) { /* what START plays is the start one */
            sc_style_prog p;
            CHECK_MSG(sc_style_prog_info(sc_style_prog_opening(style, sc_style_default_feel(style, next != 0)), &p) && p.start,
                      "%s", sc_style_id(style));
        }
    }
    CHECK(all == SC_BAND_SPROG_COUNT);
    CHECK(style_prog_notes_hash() == SC_BAND_SPROG_HASH);
    printf("%d progressions, %d chords; %u bytes of rows, %u of chords, %u of sets\n", all, SC_BAND_SPROG_CHORDS,
           (unsigned)sizeof sc_band_sprogs, (unsigned)sizeof sc_band_sprog_chords, (unsigned)sizeof sc_band_sprog_sets);
}

static void test_nothing_there(void)
{
    sc_song s, kept;
    sc_style_prog p;
    sc_song_demo(&s);
    kept = s;
    const int none[] = { INT_MIN, INT_MIN + SC_STYLE_PROG_FIRST, -2, -1, 0, sc_progression_count(),
                         SC_STYLE_PROG_FIRST - 1, SC_STYLE_PROG_FIRST + SC_BAND_SPROG_COUNT, INT_MAX };
    for (size_t i = 0; i < sizeof none / sizeof none[0]; ++i) {
        CHECK(!sc_song_apply_style_prog(&s, none[i], true) && !sc_style_prog_info(none[i], &p));
        CHECK(sc_style_prog_tempo(none[i], 0, false) == 0 && style_prog_note(none[i]) == NULL);
    }
    CHECK(!memcmp(&s, &kept, sizeof s));
    CHECK(!sc_song_apply_style_prog(NULL, SC_STYLE_PROG_FIRST, true));
    CHECK(sc_style_prog_count(-1) == 0 && sc_style_prog_count(sc_style_count()) == 0);
    CHECK(sc_style_prog_at(0, -1) == -1 && sc_style_prog_at(0, sc_style_prog_count(0)) == -1);
    CHECK(sc_style_prog_opening(-1, 0) == -1 && sc_style_prog_opening(sc_style_count(), 0) == -1);
    CHECK(sc_style_prog_find(NULL) == -1 && sc_style_prog_find("") == -1 && sc_style_prog_find("no_such_id") == -1);
    CHECK(!sc_song_apply_progression(&s, SC_STYLE_PROG_FIRST) && !sc_progression_id(SC_STYLE_PROG_FIRST));
}

/* The start one with its style's own band, drummer and sounds: something is heard in every loop, and
 * the second and third time round are the same to the last bit. */
static void test_start_loops(bool all)
{
    int styles = 0;
    double seconds = 0.0;
    for (int style = 0; style < sc_style_count(); style += all ? 1 : 4, ++styles) {
        sc_song s;
        const int feel = sc_style_default_feel(style, false), prog = sc_style_prog_opening(style, feel);
        sc_song_demo(&s);
        CHECK(sc_song_apply_style_prog(&s, prog, true));
        CHECK(sc_song_apply_style(&s, style, feel, SC_TIER_GROOVE, false));
        sc_song_set_engine(&s, (uint8_t)(style % SC_ENGINE_COUNT));
        sc_song_apply_style_sounds(&s, style);
        test_engine t = te_make(RATE, 256u);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        const size_t loop = (size_t)sc_song_loop_frames(&s, RATE);
        float *b = te_render(&t, 3 * loop, 256u);
        CHECK_MSG(buf_finite(b, 6 * loop), "%s", sc_style_id(style));
        for (int k = 0; k < 3; ++k)
            CHECK_MSG(buf_peak(b + 2 * loop * (size_t)k, 2 * loop) > 0.02f, "%s: loop %d is silent", sc_style_id(style), k + 1);
        size_t at = 0;
        while (at < 2 * loop && b[2 * loop + at] == b[4 * loop + at])
            ++at;
        CHECK_MSG(at == 2 * loop, "%s: the loops part at sample %u", sc_style_id(style), (unsigned)at);
        seconds += 3.0 * (double)loop / RATE;
        free(b);
        te_free(&t);
    }
    printf("start progressions rendered: %d of %d styles, %.0f s of music\n", styles, sc_style_count(), seconds);
}

int main(int argc, char **argv)
{
    test_tables();
    test_nothing_there();
    test_start_loops(argc > 1 && !strcmp(argv[1], "all"));
    return test_finish("test_style_progs");
}
