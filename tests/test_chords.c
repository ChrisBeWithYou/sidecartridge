/* Old-format chords through the migration function keep their tones and frame
 * order, and the placeholder voicings built from the frames stay in range. */
#include "test_util.h"
#include "sc_internal.h"

static void frame_of_legacy(uint8_t root, uint8_t q, uint8_t ext, sc_harmony_frame *f)
{
    sc_chord c;
    memset(&c, 0, sizeof c);
    sc_slot_from_legacy(c.h, 0, root, q, ext); /* key C major */
    c.top_tone = -1;
    sc_harmony_compile_one(0, SC_MODE_MAJOR, &c, NULL, f);
}

static void expect(uint8_t q, uint8_t ext, const uint8_t *want, int n)
{
    /* Every root, not only D: migration must hold on every degree and accidental. */
    for (int root = 0; root < 12; ++root) {
        sc_harmony_frame f;
        frame_of_legacy((uint8_t)root, q, ext, &f);
        CHECK_MSG(f.root_pc == root, "root %d q%u e%u got root %u", root, q, ext, f.root_pc);
        CHECK_MSG(f.tone_count == n, "root %d q%u e%u count %u want %d", root, q, ext,
                  f.tone_count, n);
        for (int i = 0; i < n && i < f.tone_count; ++i)
            CHECK_MSG(f.tone_iv[i] == want[i], "root %d q%u e%u tone %d = %u want %u", root,
                      q, ext, i, f.tone_iv[i], want[i]);
        CHECK(!(f.flags & SC_HF_INVALID));
    }
}

static void set_legacy(sc_song *s, int i, uint8_t root, uint8_t q, uint8_t ext)
{
    sc_slot_from_legacy(s->chords[i].h, s->key_root, root, q, ext);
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
            set_legacy(&s, i, (uint8_t)((root + i * 5) % 12), (uint8_t)(i % 4),
                       (uint8_t)((i / 4) % 3));
            s.chords[i].top_tone = -1;
            s.chords[i].length_16ths = 16;
        }
        sc_song_compile(&s);
        sc_harmony_plan plan;
        sc_harmony_plan_build(&plan, &s);
        for (int i = 0; i < SC_MAX_CHORDS; ++i) {
            const sc_harmony_frame *f = &s.frames[i];
            int n = f->tone_count;
            CHECK(plan.voice_count[i] == n);
            for (int v = 0; v < plan.voice_count[i]; ++v) {
                int p = plan.voicing[i][v];
                CHECK_MSG(p >= 55 && p <= 72, "voicing note %d out of range", p);
                if (v > 0) CHECK(p > plan.voicing[i][v - 1]);
                bool member = false;
                for (int k = 0; k < n; ++k)
                    if ((f->root_pc + f->tone_iv[k]) % 12 == p % 12) member = true;
                CHECK(member);
            }
            CHECK(plan.bass_root[i] >= 28 && plan.bass_root[i] <= 43);
            CHECK(plan.bass_root[i] % 12 == f->root_pc);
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

    /* top_tone: pin the root, the third, then the fifth on top */
    sc_song_demo(&s);
    for (int tt = 0; tt < 3; ++tt) {
        for (int i = 0; i < 4; ++i)
            s.chords[i].top_tone = (int8_t)tt;
        sc_song_compile(&s);
        sc_harmony_plan plan;
        sc_harmony_plan_build(&plan, &s);
        for (int i = 0; i < 4; ++i) {
            const sc_harmony_frame *f = &s.frames[i];
            int top = plan.voicing[i][plan.voice_count[i] - 1];
            CHECK_MSG(top % 12 == (f->root_pc + f->tone_iv[tt]) % 12,
                      "chord %d top_tone %d: top %d", i, tt, top);
        }
    }
    /* top_octave picks the octave when it fits */
    s.chords[0].top_tone = 0;       /* A minor, root on top */
    s.chords[0].top_octave = 4;     /* A4 = 69 */
    {
        sc_song_compile(&s);
        sc_harmony_plan plan;
        sc_harmony_plan_build(&plan, &s);
        CHECK(plan.voicing[0][plan.voice_count[0] - 1] == 69);
    }

    return test_finish("test_chords");
}
