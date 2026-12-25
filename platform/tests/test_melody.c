/* The melody layer: which notes the eight buttons play over every kind of chord. Plain C, no
 * SDL. */
#include "melody.h"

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

static void names(const sc_harmony_frame *f, const char *symbol, int octave, char *out, size_t cap)
{
    melody_map m;
    size_t n = 0;
    melody_map_make(f, octave, &m);
    for (int i = 0; i < MELODY_SLOTS; ++i) {
        char one[4];
        melody_note_name(f, symbol, m.pitch[i], one);
        n += (size_t)snprintf(out + n, cap - n, "%s%s", i ? " " : "", one);
    }
}

#define NAMES(want, frame, symbol)                                                \
    do {                                                                          \
        char got_[64];                                                            \
        names(frame, symbol, 0, got_, sizeof got_);                               \
        ++checks;                                                                 \
        if (strcmp(got_, want) != 0) {                                            \
            ++failures;                                                           \
            printf("%s:%d: wanted \"%s\", got \"%s\"\n", __FILE__, __LINE__, want, got_); \
        }                                                                         \
    } while (0)

/* What holds over any chord at all. */
static void legal(const sc_harmony_frame *f)
{
    melody_map m[3];
    for (int o = -1; o <= 1; ++o)
        melody_map_make(f, o, &m[o + 1]);
    unsigned tones = 0, face = 0;
    for (int i = 0; i < f->tone_count; ++i)
        tones |= 1u << (f->tone_iv[i] % 12);
    const int root = m[1].pitch[MELODY_STEPS];
    CHECK(root % 12 == f->root_pc && root >= 67 && root <= 78); /* South is always the root */
    for (int i = 0; i < MELODY_SLOTS; ++i) {
        const int p = m[1].pitch[i], iv = (p - root + 24) % 12;
        /* an octave is an octave, and nothing leaves the range a melody is heard in */
        CHECK(m[0].pitch[i] == p - 12 && m[2].pitch[i] == p + 12);
        CHECK(p >= root && p < root + 24 && m[2].pitch[i] < 116);
        if (i % MELODY_STEPS)
            CHECK(p > m[1].pitch[i - 1]); /* rising from left to right */
        if (i >= MELODY_STEPS) {
            CHECK((tones >> iv) & 1u);
            face |= 1u << iv;
        }
    }
    for (int i = 0; i < MELODY_STEPS; ++i) {
        const unsigned bit = 1u << ((m[1].pitch[i] - root) % 12);
        CHECK((f->lead_mask | face) & bit); /* never a note to be avoided */
        for (int k = MELODY_STEPS; k < MELODY_SLOTS; ++k) /* nor one a face has already */
            CHECK(m[1].pitch[i] != m[1].pitch[k]);
    }
}

static void test_every_chord(void)
{
    sc_song s;
    for (int prog = 0; prog < sc_progression_count(); ++prog)
        for (int key = 0; key < 12; ++key) {
            sc_song_demo(&s);
            sc_song_apply_progression(&s, prog);
            s.key_root = (uint8_t)key;
            sc_song_compile(&s);
            for (int i = 0; i < s.chord_count; ++i)
                legal(&s.frames[i]);
        }
    for (int mode = 0; mode < SC_MODE_COUNT; ++mode)
        for (int key = 0; key < 12; ++key) {
            sc_song_demo(&s);
            s.key_mode = (uint8_t)mode;
            s.key_root = (uint8_t)key;
            sc_song_compile(&s);
            for (int i = 0; i < s.chord_count; ++i)
                legal(&s.frames[i]);
        }
}

static sc_harmony_frame chord(int root, const char *tones, const char *scale, unsigned lead)
{
    sc_harmony_frame f;
    memset(&f, 0, sizeof f);
    f.root_pc = (uint8_t)root;
    for (; tones[f.tone_count]; ++f.tone_count)
        f.tone_iv[f.tone_count] = (uint8_t)(tones[f.tone_count] - 'a');
    for (int i = 0; i < 7; ++i)
        f.scale_iv[i] = (uint8_t)(scale[i] - 'a');
    f.lead_mask = (uint16_t)lead;
    return f;
}

static void test_names(void)
{
    /* intervals as letters: a = 0, c = 2 ... */
    const char *minor = "acdfhik", *major = "acefhjl", *mixo = "acefhjk";
    sc_harmony_frame f;
    /* F minor seventh: the third is Ab; its sixth is to be avoided and is on no button */
    f = chord(5, "adhk", minor, 0x4AD);
    NAMES("G Bb G Bb F Ab C Eb", &f, "Fm7");
    /* C major: a chord of three goes on with the root above it; the fourth is avoided */
    f = chord(0, "aeh", major, 0xA95);
    NAMES("D A B D C E G C", &f, "C");
    /* G seventh */
    f = chord(7, "aehk", mixo, 0x695);
    NAMES("A E A E G B D F", &f, "G7");
    /* the same key written with sharps and with flats */
    f = chord(6, "aeh", major, 0xAB5);
    NAMES("G# B D# E# F# A# C# F#", &f, "F#");
    NAMES("Ab Cb Eb F Gb Bb Db Gb", &f, "Gb");
}

static void test_hold(void)
{
    melody_hold h;
    melody_note end;
    memset(&h, 0, sizeof h);
    /* legato: the new note starts beside the old one, which ends with its own button */
    CHECK(!melody_press(&h, 4, 3, 72, &end));
    CHECK(!melody_press(&h, 0, 3, 74, &end));
    CHECK(melody_release(&h, 4, &end) && end.pitch == 72 && end.seat == 3);
    CHECK(melody_release(&h, 0, &end) && end.pitch == 74);
    CHECK(!melody_release(&h, 0, &end)); /* once */

    /* the note that ends is the one that was started, though the chord has moved on */
    CHECK(!melody_press(&h, 5, 3, 76, &end));
    CHECK(melody_press(&h, 5, 2, 77, &end) && end.pitch == 76 && end.seat == 3);
    CHECK(melody_release(&h, 5, &end) && end.pitch == 77 && end.seat == 2);

    /* two buttons on one note: it sounds until both are up */
    CHECK(!melody_press(&h, 7, 3, 84, &end));
    CHECK(!melody_press(&h, 4, 3, 84, &end));
    CHECK(!melody_release(&h, 7, &end));
    CHECK(melody_release(&h, 4, &end) && end.pitch == 84);

    for (int b = 0; b < BTN_COUNT; ++b)
        CHECK(melody_slot(b) < 0 || melody_button(melody_slot(b)) == b);
    CHECK(melody_slot(BTN_L1) == -1 && melody_slot(BTN_SOUTH) == MELODY_STEPS);
    CHECK(!melody_press(&h, -1, 0, 0, &end) && !melody_release(&h, MELODY_SLOTS, &end));
}

int main(void)
{
    test_every_chord();
    test_names();
    test_hold();
    printf("test_melody: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
