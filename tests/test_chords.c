/* Chord tones for every quality and extension, and the placeholder voicings. */
#include "test_util.h"
#include "sc_internal.h"

static void expect(uint8_t q, uint8_t ext, const uint8_t *want, int n)
{
    sc_chord c;
    memset(&c, 0, sizeof c);
    c.root = 2;
    c.quality = q;
    c.extension = ext;
    c.top_tone = -1;
    uint8_t got[SC_MAX_CHORD_NOTES];
    int k = sc_chord_tones(&c, got);
    CHECK_MSG(k == n, "q%u e%u count %d want %d", q, ext, k, n);
    for (int i = 0; i < n && i < k; ++i)
        CHECK_MSG(got[i] == want[i], "q%u e%u tone %d = %u want %u", q, ext, i, got[i], want[i]);
}

int main(void)
{
    static const uint8_t maj[] = { 0, 4, 7 }, maj7[] = { 0, 4, 7, 10 }, maj9[] = { 0, 4, 7, 2 };
    static const uint8_t min[] = { 0, 3, 7 }, min7[] = { 0, 3, 7, 10 }, min9[] = { 0, 3, 7, 2 };
    static const uint8_t sus[] = { 0, 5, 7 }, sus7[] = { 0, 5, 7, 10 }, sus9[] = { 0, 5, 7, 2 };
    static const uint8_t dim[] = { 0, 3, 6 }, dim7[] = { 0, 3, 6, 9 }, dim9[] = { 0, 3, 6, 2 };
    expect(SC_Q_MAJOR, SC_EXT_NONE, maj, 3);
    expect(SC_Q_MAJOR, SC_EXT_7, maj7, 4);
    expect(SC_Q_MAJOR, SC_EXT_ADD9, maj9, 4);
    expect(SC_Q_MINOR, SC_EXT_NONE, min, 3);
    expect(SC_Q_MINOR, SC_EXT_7, min7, 4);
    expect(SC_Q_MINOR, SC_EXT_ADD9, min9, 4);
    expect(SC_Q_SUS4, SC_EXT_NONE, sus, 3);
    expect(SC_Q_SUS4, SC_EXT_7, sus7, 4);
    expect(SC_Q_SUS4, SC_EXT_ADD9, sus9, 4);
    expect(SC_Q_DIM, SC_EXT_NONE, dim, 3);
    expect(SC_Q_DIM, SC_EXT_7, dim7, 4);
    expect(SC_Q_DIM, SC_EXT_ADD9, dim9, 4);

    /* Voicings: every root, quality and extension stays in range, holds the right
     * pitch classes, and the bass stays in range. */
    sc_song s;
    sc_song_demo(&s);
    s.chord_count = SC_MAX_CHORDS;
    int movement_total = 0, pairs = 0;
    for (int root = 0; root < 12; ++root) {
        for (int i = 0; i < SC_MAX_CHORDS; ++i) {
            sc_chord *c = &s.chords[i];
            c->root = (uint8_t)((root + i * 5) % 12);
            c->quality = (uint8_t)(i % 4);
            c->extension = (uint8_t)((i / 4) % 3);
            c->top_tone = -1;
            c->length_16ths = 16;
        }
        sc_harmony_plan plan;
        sc_harmony_plan_build(&plan, &s);
        for (int i = 0; i < SC_MAX_CHORDS; ++i) {
            uint8_t tones[SC_MAX_CHORD_NOTES];
            int n = sc_chord_tones(&s.chords[i], tones);
            CHECK(plan.voice_count[i] == n);
            for (int v = 0; v < plan.voice_count[i]; ++v) {
                int p = plan.voicing[i][v];
                CHECK_MSG(p >= 55 && p <= 72, "voicing note %d out of range", p);
                if (v > 0) CHECK(p > plan.voicing[i][v - 1]);
                bool member = false;
                for (int k = 0; k < n; ++k)
                    if ((s.chords[i].root + tones[k]) % 12 == p % 12) member = true;
                CHECK(member);
            }
            CHECK(plan.bass_root[i] >= 28 && plan.bass_root[i] <= 43);
            CHECK(plan.bass_root[i] % 12 == s.chords[i].root);
            CHECK(plan.bass_fifth[i] >= 28 && plan.bass_fifth[i] <= 43);
            if (i > 0 && plan.voice_count[i] == plan.voice_count[i - 1]) {
                for (int v = 0; v < plan.voice_count[i]; ++v) {
                    int d = plan.voicing[i][v] - plan.voicing[i - 1][v];
                    movement_total += d < 0 ? -d : d;
                }
                ++pairs;
            }
        }
    }
    double avg = pairs ? (double)movement_total / pairs : 0.0;
    printf("average total voice movement between chords: %.2f semitones\n", avg);
    CHECK(avg < 12.0); /* nearest movement keeps voice leading tight */

    /* top_tone: pin the fifth, then the root, on top */
    sc_song_demo(&s);
    for (int tt = 0; tt < 3; ++tt) {
        for (int i = 0; i < 4; ++i)
            s.chords[i].top_tone = (int8_t)tt;
        sc_harmony_plan plan;
        sc_harmony_plan_build(&plan, &s);
        for (int i = 0; i < 4; ++i) {
            uint8_t tones[SC_MAX_CHORD_NOTES];
            sc_chord_tones(&s.chords[i], tones);
            int top = plan.voicing[i][plan.voice_count[i] - 1];
            CHECK_MSG(top % 12 == (s.chords[i].root + tones[tt]) % 12,
                      "chord %d top_tone %d: top %d", i, tt, top);
        }
    }
    /* top_octave picks the octave when it fits */
    s.chords[0].top_tone = 0;       /* A minor, root on top */
    s.chords[0].top_octave = 4;     /* A4 = 69 */
    {
        sc_harmony_plan plan;
        sc_harmony_plan_build(&plan, &s);
        CHECK(plan.voicing[0][plan.voice_count[0] - 1] == 69);
    }

    return test_finish("test_chords");
}
