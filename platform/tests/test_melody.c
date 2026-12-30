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

/* ---- Frozen: the key's scale in a row ---- */

/* The notes from Down to East, spelled in the key. */
static const char *scale_names(int root, int mode, const char *tonic)
{
    static char out[64];
    melody_map m;
    size_t n = 0;
    melody_map_scale(root, mode, 0, &m);
    for (int i = 0; i < MELODY_SLOTS; ++i) {
        char one[4];
        melody_scale_name(root, mode, tonic, m.pitch[i], one);
        n += (size_t)snprintf(out + n, sizeof out - n, "%s%s", i ? " " : "", one);
    }
    return out;
}

static void test_scale(void)
{
    static const struct { int root, mode; const char *tonic, *want; } keys[] = {
        { 0, SC_MODE_MAJOR, "C", "C D E F G A B C" },
        { 6, SC_MODE_MAJOR, "F#", "F# G# A# B C# D# E# F#" },
        { 9, SC_MODE_MINOR, "A", "A B C D E F G A" },
        { 3, SC_MODE_MINOR, "Eb", "Eb F Gb Ab Bb Cb Db Eb" },
        { 2, SC_MODE_DORIAN, "D", "D E F G A B C D" },
        { 7, SC_MODE_MIXOLYDIAN, "G", "G A B C D E F G" },
        { 4, SC_MODE_PHRYGIAN, "E", "E F G A B C D E" },
        { 10, SC_MODE_LYDIAN, "Bb", "Bb C D E F G A Bb" },
        { 9, SC_MODE_HARMONIC_MINOR, "A", "A B C D E F G# A" },
        { 0, SC_MODE_MELODIC_MINOR, "C", "C D Eb F G A B C" },
        { 11, SC_MODE_LOCRIAN, "B", "B C D E F G A B" }
    };
    unsigned modes = 0;
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; ++i) {
        const char *got = scale_names(keys[i].root, keys[i].mode, keys[i].tonic);
        ++checks;
        if (strcmp(got, keys[i].want) != 0) {
            ++failures;
            printf("%s:%d: wanted \"%s\", got \"%s\"\n", __FILE__, __LINE__, keys[i].want, got);
        }
        modes |= 1u << keys[i].mode;
    }
    CHECK(modes == (1u << SC_MODE_COUNT) - 1u);

    /* in C the D-pad has C D E F, Down first, and the faces G A B C, South first */
    static const int button[MELODY_SLOTS] = { BTN_DOWN, BTN_LEFT, BTN_UP, BTN_RIGHT, BTN_SOUTH, BTN_WEST, BTN_NORTH, BTN_EAST };
    static const int pitch[MELODY_SLOTS] = { 72, 74, 76, 77, 79, 81, 83, 84 };
    melody_map m[5];
    melody_map_scale(0, SC_MODE_MAJOR, 0, &m[0]);
    for (int i = 0; i < MELODY_SLOTS; ++i)
        CHECK(m[0].pitch[melody_slot(button[i])] == pitch[i]);

    for (int mode = 0; mode < SC_MODE_COUNT; ++mode)
        for (int key = 0; key < 12; ++key) {
            for (int o = -2; o <= 2; ++o)
                melody_map_scale(key, mode, o, &m[o + 2]);
            CHECK(!memcmp(&m[0], &m[1], sizeof m[0]) && !memcmp(&m[4], &m[3], sizeof m[0])); /* clamped */
            unsigned in = 0;
            for (int i = 0; i < MELODY_SLOTS; ++i) {
                const int p = m[2].pitch[i];
                CHECK(m[1].pitch[i] == p - 12 && m[3].pitch[i] == p + 12 && m[3].pitch[i] < 116);
                CHECK(!i || p > m[2].pitch[i - 1]);
                in |= 1u << (p % 12);
            }
            CHECK(m[2].pitch[0] % 12 == key && m[2].pitch[0] >= 67 && m[2].pitch[0] <= 78);
            CHECK(m[2].pitch[7] == m[2].pitch[0] + 12);

            /* it is the scale the chords come from: the key's own triad on every step has its tones there.
             * (With a seventh the fifth step of some modes borrows a leading note from outside.) */
            sc_song s;
            sc_song_demo(&s);
            s.key_root = (uint8_t)key;
            s.key_mode = (uint8_t)mode;
            s.chord_count = 7;
            for (int d = 0; d < 7; ++d) {
                sc_slot f;
                memset(&f, 0, sizeof f);
                f.degree = (uint8_t)d;
                s.chords[d] = s.chords[0];
                sc_slot_pack(s.chords[d].h, &f);
            }
            sc_song_compile(&s);
            for (int d = 0; d < 7; ++d) {
                melody_map now, chord_map;
                melody_map_now(&s, &s.frames[d], 1, 0, &now);
                CHECK(!memcmp(&now, &m[2], sizeof now)); /* whatever chord sounds */
                melody_map_now(&s, &s.frames[d], 0, 0, &now);
                melody_map_make(&s.frames[d], 0, &chord_map);
                CHECK(!memcmp(&now, &chord_map, sizeof now)); /* and as it always was otherwise */
                CHECK(s.frames[d].tone_count >= 3);
                unsigned tones = 0, lit = 0;
                for (int i = 0; i < s.frames[d].tone_count; ++i)
                    tones |= 1u << ((s.frames[d].root_pc + s.frames[d].tone_iv[i]) % 12);
                CHECK(!(tones & ~in));
                const unsigned slots = melody_chord_tones(&s.frames[d], &m[2]);
                for (int i = 0; i < MELODY_SLOTS; ++i) {
                    const unsigned on = (slots >> i) & 1u, pc = m[2].pitch[i] % 12;
                    CHECK(on == ((tones >> pc) & 1u)); /* each button: the first and the last are the same note */
                    lit |= on << pc;
                }
                CHECK(lit == tones);
            }
        }
    /* a mode there is not is major, as it is for the chords */
    melody_map_scale(5, SC_MODE_COUNT, 0, &m[0]);
    melody_map_scale(5, SC_MODE_MAJOR, 0, &m[1]);
    CHECK(!memcmp(&m[0], &m[1], sizeof m[0]));
}

/* A note held while the layout or the key changes ends as it began. */
static void test_switch_while_held(void)
{
    sc_song s;
    melody_hold h;
    melody_note end;
    melody_map m;
    memset(&h, 0, sizeof h);
    sc_song_demo(&s);
    s.key_root = 0;
    s.key_mode = SC_MODE_MAJOR;
    sc_song_compile(&s);
    const sc_harmony_frame g = chord(7, "aehk", "acefhjk", 0x695);
    melody_map_now(&s, &g, 0, 0, &m);
    const uint8_t was = m.pitch[MELODY_STEPS]; /* South: the root, G */
    CHECK(was % 12 == 7 && !melody_press(&h, MELODY_STEPS, 3, was, &end));
    melody_map_now(&s, &g, 1, 0, &m);
    CHECK(!melody_press(&h, 0, 3, m.pitch[0], &end) && m.pitch[0] == 72); /* Down is C now, beside it */
    s.key_root = 2;
    sc_song_compile(&s);
    melody_map_now(&s, &g, 1, 0, &m);
    CHECK(m.pitch[0] == 74);
    CHECK(melody_release(&h, MELODY_STEPS, &end) && end.pitch == was);
    CHECK(melody_press(&h, 0, 3, m.pitch[0], &end) && end.pitch == 72); /* pressed again without its release */
    melody_map_now(&s, &g, 0, 0, &m);
    CHECK(melody_release(&h, 0, &end) && end.pitch == 74);

    /* the same note from a button of each layout: it goes on until both are up */
    s.key_root = 0;
    sc_song_compile(&s);
    melody_map_now(&s, &g, 0, 0, &m);
    int k = 0;
    while (k < MELODY_SLOTS && m.pitch[k] != 76)
        ++k;
    melody_map_now(&s, &g, 1, 0, &m);
    CHECK(k < MELODY_SLOTS && k != 2 && m.pitch[2] == 76);
    CHECK(!melody_press(&h, k, 3, 76, &end) && !melody_press(&h, 2, 3, m.pitch[2], &end));
    CHECK(!melody_release(&h, k, &end) && melody_release(&h, 2, &end) && end.pitch == 76);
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
    test_scale();
    test_switch_while_held();
    test_hold();
    printf("test_melody: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
