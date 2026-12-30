/* Chord model: every test vector of docs/design/chord-model.md section 11 (1-99), the
 * richness rows R1-R22, and the rules around them: slot bytes, reserved values,
 * canonical rules, the borrow action per mode, the diatonic tables, tonic
 * spelling, symbol length, frame layout, and the old engine's two wrong sevenths.
 */
#include "test_util.h"
#include "sc_internal.h"

#include <stddef.h>
#include <time.h>

#define DEG  "\xC2\xB0" /* degree sign */
#define HDIM "\xC3\xB8" /* o with stroke */

enum { MAJ = SC_MODE_MAJOR, MIN = SC_MODE_MINOR, DOR = SC_MODE_DORIAN,
       MIX = SC_MODE_MIXOLYDIAN, PHR = SC_MODE_PHRYGIAN, LYD = SC_MODE_LYDIAN,
       HMIN = SC_MODE_HARMONIC_MINOR, MMIN = SC_MODE_MELODIC_MINOR, LOC = SC_MODE_LOCRIAN };
enum { kC = 0, kD = 2, kEb = 3, kE = 4, kG = 7, kA = 9, kBb = 10, kB = 11 };

/* Vectors whose expected values disagree with the spec's own formulas. The test
 * implements the formulas; any vector listed here is reported, not failed. Keep
 * this list in step with the report to the harmony designer. */
static const int SPEC_VECTORS_DISAGREEING[] = { 0 }; /* none found */

static bool vector_disagrees(int id)
{
    for (size_t i = 0; i < sizeof SPEC_VECTORS_DISAGREEING / sizeof(int); ++i)
        if (SPEC_VECTORS_DISAGREEING[i] == id) return true;
    return false;
}

typedef struct vec {
    int id;
    uint8_t key, mode;
    uint8_t b[4];
    int root;
    int tones[SC_MAX_CHORD_NOTES];
    int ntones;
    int bass;               /* expected bass pc, -1 = root */
    const char *symbol;
    const char *numeral;
    bool invalid;
} vec;

#define T3(a, b, c) { a, b, c }, 3
#define T4(a, b, c, d) { a, b, c, d }, 4
#define T5(a, b, c, d, e) { a, b, c, d, e }, 5
#define T6(a, b, c, d, e, f) { a, b, c, d, e, f }, 6
#define T2(a, b) { a, b }, 2

static const vec VECTORS[] = {
    {  1, kC, MAJ, { 0x40, 0, 0, 0 },  0, T4(0, 4, 7, 11),  -1, "Cmaj7", "Imaj7", false },
    {  2, kC, MAJ, { 0x41, 0, 0, 0 },  2, T4(2, 5, 9, 0),   -1, "Dm7", "ii7", false },
    {  3, kC, MAJ, { 0x42, 0, 0, 0 },  4, T4(4, 7, 11, 2),  -1, "Em7", "iii7", false },
    {  4, kC, MAJ, { 0x43, 0, 0, 0 },  5, T4(5, 9, 0, 4),   -1, "Fmaj7", "IVmaj7", false },
    {  5, kC, MAJ, { 0x44, 0, 0, 0 },  7, T4(7, 11, 2, 5),  -1, "G7", "V7", false },
    {  6, kC, MAJ, { 0x45, 0, 0, 0 },  9, T4(9, 0, 4, 7),   -1, "Am7", "vi7", false },
    {  7, kC, MAJ, { 0x46, 0, 0, 0 }, 11, T4(11, 2, 5, 9),  -1, "Bm7b5", "vii" HDIM "7", false },
    {  8, kA, MIN, { 0x40, 0, 0, 0 },  9, T4(9, 0, 4, 7),   -1, "Am7", "i7", false },
    {  9, kA, MIN, { 0x41, 0, 0, 0 }, 11, T4(11, 2, 5, 9),  -1, "Bm7b5", "ii" HDIM "7", false },
    { 10, kA, MIN, { 0x42, 0, 0, 0 },  0, T4(0, 4, 7, 11),  -1, "Cmaj7", "bIIImaj7", false },
    { 11, kA, MIN, { 0x43, 0, 0, 0 },  2, T4(2, 5, 9, 0),   -1, "Dm7", "iv7", false },
    { 12, kA, MIN, { 0x44, 0, 0, 0 },  4, T4(4, 8, 11, 2),  -1, "E7", "V7", false },
    { 13, kA, MIN, { 0x45, 0, 0, 0 },  5, T4(5, 9, 0, 4),   -1, "Fmaj7", "bVImaj7", false },
    { 14, kA, MIN, { 0x46, 0, 0, 0 },  7, T4(7, 11, 2, 5),  -1, "G7", "bVII7", false },
    { 15, kA, MIN, { 0x04, 0, 0, 0 },  4, T3(4, 7, 11),     -1, "Em", "v", false },
    { 16, kA, MIN, { 0x00, 0, 0, 0 },  9, T3(9, 0, 4),      -1, "Am", "i", false },
    { 17, kC, MAJ, { 0x00, 0, 0, 0 },  0, T3(0, 4, 7),      -1, "C", "I", false },
    { 18, kC, MAJ, { 0x06, 0, 0, 0 }, 11, T3(11, 2, 5),     -1, "Bdim", "vii" DEG, false },
    { 19, kC, MAJ, { 0x21, 0x04, 0, 0 }, 2, T3(2, 4, 9),    -1, "Dsus2", "IIsus2", false },
    { 20, kC, MAJ, { 0x24, 0x05, 0, 0 }, 7, T3(7, 0, 2),    -1, "Gsus4", "Vsus4", false },
    { 21, kE, MIN, { 0x20, 0x06, 0, 0 }, 4, T2(4, 11),      -1, "E5", "I5", false },
    { 22, kA, MIN, { 0x36, 0x22, 0, 0 }, 8, T4(8, 11, 2, 5), -1, "G#dim7", "vii" DEG "7", false },
    { 23, kC, MAJ, { 0x64, 0x05, 0, 0 }, 7, T4(7, 0, 2, 5), -1, "G7sus4", "V7sus4", false },
    { 24, kC, MAJ, { 0x00, 0x18, 0, 0 }, 0, T4(0, 4, 7, 9), -1, "C6", "I6", false },
    { 25, kD, DOR, { 0x00, 0x18, 0, 0 }, 2, T4(2, 5, 9, 11), -1, "Dm6", "i6", false },
    { 26, kC, MAJ, { 0x40, 0, 0x01, 0 }, 0, T5(0, 4, 7, 11, 2), -1, "Cmaj9", "Imaj9", false },
    { 27, kC, MAJ, { 0x03, 0, 0x01, 0 }, 5, T4(5, 9, 0, 7), -1, "Fadd9", "IVadd9", false },
    { 28, kC, MAJ, { 0x44, 0, 0x01, 0 }, 7, T5(7, 11, 2, 5, 9), -1, "G9", "V9", false },
    { 29, kC, MAJ, { 0x00, 0x18, 0x01, 0 }, 0, T5(0, 4, 7, 9, 2), -1, "C6/9", "I6/9", false },
    { 30, kA, MIN, { 0x00, 0, 0x01, 0 }, 9, T4(9, 0, 4, 11), -1, "Amadd9", "iadd9", false },
    { 31, kC, MAJ, { 0x23, 0x01, 0, 0 }, 5, T3(5, 8, 0),    -1, "Fm", "iv", false },
    { 32, kC, MAJ, { 0x0D, 0, 0, 0 },  8, T3(8, 0, 3),      -1, "Ab", "bVI", false },
    { 33, kC, MAJ, { 0x0E, 0, 0, 0 }, 10, T3(10, 2, 5),     -1, "Bb", "bVII", false },
    { 34, kC, MAJ, { 0x0A, 0, 0, 0 },  3, T3(3, 7, 10),     -1, "Eb", "bIII", false },
    { 35, kC, MAJ, { 0x4E, 0, 0, 0 }, 10, T4(10, 2, 5, 8),  -1, "Bb7", "bVII7", false },
    { 36, kC, MAJ, { 0x4D, 0, 0, 0 },  8, T4(8, 0, 3, 7),   -1, "Abmaj7", "bVImaj7", false },
    { 37, kC, MAJ, { 0x09, 0, 0, 0 },  1, T3(1, 5, 8),      -1, "Db", "bII", false },
    { 38, kC, MAJ, { 0x13, 0, 0, 0 },  6, T3(6, 9, 0),      -1, "F#dim", "#iv" DEG, false },
    { 39, kC, MAJ, { 0x24, 0x01, 0, 0 }, 7, T3(7, 10, 2),   -1, "Gm", "v", false },
    { 40, kA, MIN, { 0x24, 0, 0, 0 },  4, T3(4, 8, 11),     -1, "E", "V", false },
    { 41, kA, MIN, { 0x23, 0, 0, 0 },  2, T3(2, 6, 9),      -1, "D", "IV", false },
    { 42, kA, MIN, { 0x20, 0, 0, 0 },  9, T3(9, 1, 4),      -1, "A", "I", false },
    { 43, kC, MAJ, { 0x21, 0x08, 0, 0 }, 2, T4(2, 6, 9, 0), -1, "D7", "V7/V", false },
    { 44, kC, MAJ, { 0x22, 0x08, 0, 0 }, 4, T4(4, 8, 11, 2), -1, "E7", "V7/vi", false },
    { 45, kC, MAJ, { 0x25, 0x08, 0, 0 }, 9, T4(9, 1, 4, 7), -1, "A7", "V7/ii", false },
    { 46, kC, MAJ, { 0x09, 0x08, 0, 0 }, 1, T4(1, 5, 8, 11), -1, "Db7", "subV7", false },
    { 47, kC, MAJ, { 0x00, 0x08, 0, 0 }, 0, T4(0, 4, 7, 10), -1, "C7", "V7/IV", false },
    { 48, kC, MAJ, { 0x00, 0, 0, 0x04 }, 0, T3(0, 4, 7),     4, "C/E", "I/3", false },
    { 49, kC, MAJ, { 0x04, 0, 0, 0x04 }, 7, T3(7, 11, 2),   11, "G/B", "V/3", false },
    { 50, kC, MAJ, { 0x00, 0, 0, 0x02 }, 0, T3(0, 4, 7),     2, "C/D", "I/2", false },
    { 51, kC, MAJ, { 0x45, 0, 0, 0x0A }, 9, T4(9, 0, 4, 7),  7, "Am7/G", "vi7/7", false },
    { 52, kEb, MAJ, { 0x0D, 0, 0, 0 }, 11, T3(11, 3, 6),    -1, "Cb", "bVI", false },
    { 53, kE, MAJ, { 0x23, 0x01, 0, 0 }, 9, T3(9, 0, 4),    -1, "Am", "iv", false },
    { 54, kBb, MAJ, { 0x21, 0x08, 0, 0 }, 0, T4(0, 4, 7, 10), -1, "C7", "V7/V", false },
    { 55, kG, MIX, { 0x06, 0, 0, 0 },  5, T3(5, 9, 0),      -1, "F", "bVII", false },
    { 56, kG, MIX, { 0x46, 0, 0, 0 },  5, T4(5, 9, 0, 4),   -1, "Fmaj7", "bVIImaj7", false },
    { 57, kG, MIX, { 0x40, 0, 0, 0 },  7, T4(7, 11, 2, 5),  -1, "G7", "I7", false },
    { 58, kD, DOR, { 0x43, 0, 0, 0 },  7, T4(7, 11, 2, 5),  -1, "G7", "IV7", false },
    { 59, kD, DOR, { 0x44, 0, 0, 0 },  9, T4(9, 1, 4, 7),   -1, "A7", "V7", false },
    { 60, kA, MIN, { 0x44, 0, 0x02, 0 }, 4, T5(4, 8, 11, 2, 5), -1, "E7(b9)", "V7(b9)", false },
    { 61, kC, MAJ, { 0x00, 0, 0x80, 0 }, 0, T2(0, 4),       -1, "C(no5)", "I(no5)", false },
    { 62, kC, MAJ, { 0x44, 0, 0x21, 0 }, 7, T6(7, 11, 2, 5, 9, 4), -1, "G13", "V13", false },
    { 63, kC, MAJ, { 0x03, 0, 0, 0 },  5, T3(5, 9, 0),      -1, "F", "IV", false },
    { 64, kC, MAJ, { 0x05, 0, 0, 0 },  9, T3(9, 0, 4),      -1, "Am", "vi", false },
    { 65, kC, MAJ, { 0x02, 0, 0, 0 },  4, T3(4, 7, 11),     -1, "Em", "iii", false },
    { 66, kD, DOR, { 0x00, 0, 0, 0 },  2, T3(2, 5, 9),      -1, "Dm", "i", false },
    { 67, kE, PHR, { 0x41, 0, 0, 0 },  5, T4(5, 9, 0, 4),   -1, "Fmaj7", "bIImaj7", false },
    { 68, kC, LYD, { 0x03, 0, 0, 0 },  6, T3(6, 9, 0),      -1, "F#dim", "#iv" DEG, false },
    { 69, kC, LYD, { 0x41, 0, 0, 0 },  2, T4(2, 6, 9, 0),   -1, "D7", "II7", false },
    { 70, kA, HMIN, { 0x40, 0, 0, 0 }, 9, T4(9, 0, 4, 8),   -1, "Am(maj7)", "i(maj7)", false },
    { 71, kA, HMIN, { 0x41, 0, 0, 0 }, 11, T4(11, 2, 5, 9), -1, "Bm7b5", "ii" HDIM "7", false },
    { 72, kA, HMIN, { 0x42, 0, 0, 0 }, 0, T4(0, 4, 8, 11),  -1, "Cmaj7#5", "bIII+maj7", false },
    { 73, kA, HMIN, { 0x43, 0, 0, 0 }, 2, T4(2, 5, 9, 0),   -1, "Dm7", "iv7", false },
    { 74, kA, HMIN, { 0x44, 0, 0, 0 }, 4, T4(4, 8, 11, 2),  -1, "E7", "V7", false },
    { 75, kA, HMIN, { 0x45, 0, 0, 0 }, 5, T4(5, 9, 0, 4),   -1, "Fmaj7", "bVImaj7", false },
    { 76, kA, HMIN, { 0x46, 0, 0, 0 }, 8, T4(8, 11, 2, 5),  -1, "G#dim7", "vii" DEG "7", false },
    { 77, kA, MMIN, { 0x40, 0, 0, 0 }, 9, T4(9, 0, 4, 8),   -1, "Am(maj7)", "i(maj7)", false },
    { 78, kA, MMIN, { 0x41, 0, 0, 0 }, 11, T4(11, 2, 6, 9), -1, "Bm7", "ii7", false },
    { 79, kA, MMIN, { 0x42, 0, 0, 0 }, 0, T4(0, 4, 8, 11),  -1, "Cmaj7#5", "bIII+maj7", false },
    { 80, kA, MMIN, { 0x43, 0, 0, 0 }, 2, T4(2, 6, 9, 0),   -1, "D7", "IV7", false },
    { 81, kA, MMIN, { 0x44, 0, 0, 0 }, 4, T4(4, 8, 11, 2),  -1, "E7", "V7", false },
    { 82, kA, MMIN, { 0x45, 0, 0, 0 }, 6, T4(6, 9, 0, 4),   -1, "F#m7b5", "vi" HDIM "7", false },
    { 83, kA, MMIN, { 0x46, 0, 0, 0 }, 8, T4(8, 11, 2, 6),  -1, "G#m7b5", "vii" HDIM "7", false },
    { 84, kB, LOC, { 0x40, 0, 0, 0 }, 11, T4(11, 2, 5, 9),  -1, "Bm7b5", "i" HDIM "7", false },
    { 85, kB, LOC, { 0x41, 0, 0, 0 },  0, T4(0, 4, 7, 11),  -1, "Cmaj7", "bIImaj7", false },
    { 86, kB, LOC, { 0x42, 0, 0, 0 },  2, T4(2, 5, 9, 0),   -1, "Dm7", "biii7", false },
    { 87, kB, LOC, { 0x43, 0, 0, 0 },  4, T4(4, 7, 11, 2),  -1, "Em7", "iv7", false },
    { 88, kB, LOC, { 0x44, 0, 0, 0 },  5, T4(5, 9, 0, 4),   -1, "Fmaj7", "bVmaj7", false },
    { 89, kB, LOC, { 0x45, 0, 0, 0 },  7, T4(7, 11, 2, 5),  -1, "G7", "bVI7", false },
    { 90, kB, LOC, { 0x46, 0, 0, 0 },  9, T4(9, 0, 4, 7),   -1, "Am7", "bvii7", false },
    { 91, kB, LOC, { 0x00, 0, 0, 0 }, 11, T3(11, 2, 5),     -1, "Bdim", "i" DEG, false },
    { 92, kA, HMIN, { 0x02, 0, 0, 0 }, 0, T3(0, 4, 8),      -1, "Caug", "bIII+", false },
    { 93, kA, HMIN, { 0x04, 0, 0, 0 }, 4, T3(4, 8, 11),     -1, "E", "V", false },
    { 94, kA, MMIN, { 0x00, 0, 0, 0 }, 9, T3(9, 0, 4),      -1, "Am", "i", false },
    { 95, kA, HMIN, { 0x20, 0, 0, 0 }, 9, T3(9, 1, 4),      -1, "A", "I", false },
    { 96, kA, MMIN, { 0x0D, 0, 0, 0 }, 5, T3(5, 9, 0),      -1, "F", "bVI", false },
    { 97, kB, LOC, { 0x20, 0x01, 0, 0 }, 11, T3(11, 2, 6),  -1, "Bm", "i", false },
    { 98, kB, LOC, { 0x14, 0, 0, 0 },  6, T3(6, 9, 1),      -1, "F#m", "v", false },
    { 99, kC, 9,   { 0x00, 0, 0, 0 },  0, T3(0, 4, 7),      -1, "C", "I", true },
};

/* Chords of richness rows R19-R22 that are not vectors of section 11. */
static const vec RICH_CHORDS[] = {
    { 119, kA, MIN, { 0x40, 0, 0x01, 0 }, 9, T5(9, 0, 4, 7, 11), -1, "Am9", "i9", false },
    { 120, kC, MAJ, { 0x00, 0, 0x01, 0 }, 0, T4(0, 4, 7, 2), -1, "Cadd9", "Iadd9", false },
    { 121, kC, MAJ, { 0x00, 0, 0x08, 0 }, 0, T4(0, 4, 7, 5), -1, "Cadd11", "Iadd11", false },
    { 122, kC, MAJ, { 0x44, 0, 0x20, 0 }, 7, T5(7, 11, 2, 5, 4), -1, "G13", "V13", false },
};

static sc_chord make_chord(const uint8_t b[4], int top_tone)
{
    sc_chord c;
    memset(&c, 0, sizeof c);
    memcpy(c.h, b, 4);
    c.top_tone = (int8_t)top_tone;
    c.top_octave = 4;
    c.length_16ths = 16;
    return c;
}

static const vec *find_vec(int id)
{
    for (size_t i = 0; i < sizeof VECTORS / sizeof VECTORS[0]; ++i)
        if (VECTORS[i].id == id) return &VECTORS[i];
    for (size_t i = 0; i < sizeof RICH_CHORDS / sizeof RICH_CHORDS[0]; ++i)
        if (RICH_CHORDS[i].id == id) return &RICH_CHORDS[i];
    return NULL;
}

static int vectors_run = 0, vectors_reported = 0;

static void test_vectors(void)
{
    for (size_t i = 0; i < sizeof VECTORS / sizeof VECTORS[0]; ++i) {
        const vec *v = &VECTORS[i];
        sc_chord c = make_chord(v->b, -1);
        sc_harmony_frame f;
        sc_harmony_compile_one(v->key, v->mode, &c, NULL, &f);
        char sym[SC_SYMBOL_MAX], num[SC_NUMERAL_MAX];
        sc_chord_symbol(&c, v->key, v->mode, SC_SYMBOL_FULL, sym, NULL);
        sc_chord_numeral(&c, NULL, v->key, v->mode, num);

        bool ok = f.root_pc == v->root && f.tone_count == v->ntones;
        for (int k = 0; ok && k < v->ntones; ++k)
            ok = (f.root_pc + f.tone_iv[k]) % 12 == v->tones[k];
        ok = ok && f.bass_pc == (v->bass < 0 ? v->root : v->bass);
        ok = ok && !strcmp(sym, v->symbol) && !strcmp(num, v->numeral);
        ok = ok && ((f.flags & SC_HF_INVALID) != 0) == v->invalid;
        ++vectors_run;
        if (vector_disagrees(v->id)) {
            ++vectors_reported;
            printf("vector %d listed as disagreeing with the formulas: got %s %s\n", v->id,
                   sym, num);
            continue;
        }
        CHECK_MSG(ok, "vector %d: root %u count %u bass %u symbol '%s' numeral '%s' flags %02x "
                  "(want root %d count %d symbol '%s' numeral '%s')", v->id, f.root_pc,
                  f.tone_count, f.bass_pc, sym, num, f.flags, v->root, v->ntones, v->symbol,
                  v->numeral);
        CHECK_MSG(sc_slot_valid(v->b), "vector %d bytes valid", v->id);
    }
}

/* ---- Richness rows ------------------------------------------------------- */

enum { S_ION, S_LYD, S_MIX, S_PHD, S_LDOM, S_AEO, S_PHR, S_LOC, S_DOR, S_HMIN, S_ION5, S_MELM };
static const uint8_t SCALES[][7] = {
    { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 4, 6, 7, 9, 11 }, { 0, 2, 4, 5, 7, 9, 10 },
    { 0, 1, 4, 5, 7, 8, 10 }, { 0, 2, 4, 6, 7, 9, 10 }, { 0, 2, 3, 5, 7, 8, 10 },
    { 0, 1, 3, 5, 7, 8, 10 }, { 0, 1, 3, 5, 6, 8, 10 }, { 0, 2, 3, 5, 7, 9, 10 },
    { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 4, 5, 8, 9, 11 }, { 0, 2, 3, 5, 7, 9, 11 },
};

typedef struct rich_row {
    int id, test, pin, next, scale;
    int pcs[SC_RICHNESS_LEVELS][4]; /* pitch classes, -1 terminated */
} rich_row;

#define E { -1 }
static const rich_row RICH[] = {
    {  1, 17, -1,  0, S_ION,  { E, { 2, -1 }, { 11, -1 }, { 2, 11, -1 }, { 2, 9, 11, -1 } } },
    {  2, 17,  0,  0, S_ION,  { E, { 9, -1 }, { 9, -1 }, { 2, 9, -1 }, { 2, 9, -1 } } },
    {  3, 63, -1,  0, S_LYD,  { E, { 7, -1 }, { 4, -1 }, { 7, 4, -1 }, { 7, 11, 4, -1 } } },
    {  4,  5, -1, 17, S_MIX,  { E, E, E, { 9, -1 }, { 9, 4, -1 } } },
    {  5, 12, -1, 16, S_PHD,  { E, E, E, { 5, -1 }, { 5, 0, -1 } } },
    {  6, 46, -1, 17, S_LDOM, { E, E, E, { 3, -1 }, { 3, 7, 10, -1 } } },
    {  7, 64, -1,  0, S_AEO,  { E, { 11, -1 }, { 7, -1 }, { 11, 7, -1 }, { 11, 2, 7, -1 } } },
    {  8, 65, -1,  0, S_PHR,  { E, { 9, -1 }, { 2, -1 }, { 9, 2, -1 }, { 9, 2, -1 } } },
    {  9, 18, -1,  0, S_LOC,  { E, E, { 9, -1 }, { 4, 9, -1 }, { 4, 7, 9, -1 } } },
    { 10, 20, -1, 17, S_MIX,  { E, { 9, -1 }, { 5, -1 }, { 9, 5, -1 }, { 9, 4, 5, -1 } } },
    { 11, 66, -1,  0, S_DOR,  { E, { 4, -1 }, { 0, -1 }, { 4, 0, -1 }, { 4, 7, 0, -1 } } },
    { 12, 27, -1,  0, S_LYD,  { E, E, { 4, -1 }, { 4, -1 }, { 11, 4, -1 } } },
    { 13, 70, -1,  0, S_HMIN, { E, E, E, { 11, -1 }, { 11, 2, -1 } } },
    { 14, 72, -1,  0, S_ION5, { E, E, E, { 2, -1 }, { 2, -1 } } },
    { 15, 92, -1,  0, S_ION5, { E, { 2, -1 }, { 11, -1 }, { 2, 11, -1 }, { 2, 11, -1 } } },
    { 16, 94, -1,  0, S_MELM, { E, { 11, -1 }, { 8, -1 }, { 11, 8, -1 }, { 11, 2, 8, -1 } } },
    { 17, 91, -1,  0, S_LOC,  { E, E, { 9, -1 }, { 4, 9, -1 }, { 4, 7, 9, -1 } } },
    { 18, 30, -1,  0, S_AEO,  { E, E, { 7, -1 }, { 7, -1 }, { 2, 7, -1 } } },
    { 19, 119, -1, 0, S_AEO,  { E, E, E, E, { 2, -1 } } },
    { 20, 120, 0,  0, S_ION,  { E, E, { 9, -1 }, { 9, -1 }, { 9, -1 } } },
    { 21, 121, -1, 0, S_ION,  { E, { 2, -1 }, { 11, -1 }, { 2, 11, -1 }, { 2, 11, -1 } } },
    { 22, 122, -1, 17, S_MIX, { E, { 9, -1 }, { 9, -1 }, { 9, -1 }, { 9, -1 } } },
};
#undef E

static void test_richness(void)
{
    for (size_t i = 0; i < sizeof RICH / sizeof RICH[0]; ++i) {
        const rich_row *row = &RICH[i];
        const vec *v = find_vec(row->test);
        sc_song s;
        sc_song_demo(&s);
        s.key_root = v->key;
        s.key_mode = v->mode;
        s.chord_count = 1;
        s.chords[0] = make_chord(v->b, row->pin);
        if (row->next) {
            const vec *nv = find_vec(row->next);
            CHECK(nv->key == v->key && nv->mode == v->mode);
            s.chords[1] = make_chord(nv->b, -1);
            s.chord_count = 2;
        }
        sc_song_compile(&s);
        const sc_harmony_frame *f = &s.frames[0];
        CHECK_MSG(!memcmp(f->scale_iv, SCALES[row->scale], 7), "R%d scale", row->id);
        for (int r = 0; r < SC_RICHNESS_LEVELS; ++r) {
            uint16_t want = 0;
            int prev_iv = -1;
            for (int k = 0; k < 4 && row->pcs[r][k] >= 0; ++k) {
                int iv = (row->pcs[r][k] - f->root_pc + 12) % 12;
                CHECK_MSG(iv > prev_iv, "R%d r%d listed out of interval order", row->id, r);
                prev_iv = iv;
                want = (uint16_t)(want | 1u << iv);
            }
            CHECK_MSG(f->add_mask[r] == want, "R%d r%d add_mask %03x want %03x", row->id, r,
                      f->add_mask[r], want);
        }
    }
    /* R12: stated rung 1 (V none, ninth stated). R5: resolve to a minor chord. */
    {
        sc_song s;
        sc_song_demo(&s);
        s.chord_count = 2;
        s.key_root = kA;
        s.key_mode = MIN;
        s.chords[0] = make_chord(find_vec(12)->b, -1);
        s.chords[1] = make_chord(find_vec(16)->b, -1);
        sc_song_compile(&s);
        CHECK(s.frames[0].resolve == SC_RES_FIFTH_TO_MINOR);
        CHECK(s.frames[0].stated_rung == 2);
        CHECK(s.frames[0].flags & SC_HF_HARMONIC_V);
        CHECK(s.frames[1].resolve == SC_RES_NONE);
    }
    {
        sc_chord c = make_chord(find_vec(27)->b, -1);
        sc_harmony_frame f;
        sc_harmony_compile_one(kC, MAJ, &c, NULL, &f);
        CHECK(f.stated_rung == 1);
        /* "Fadd9 at r2 sounds as Fmaj9" (9.2) */
        char sym[SC_SYMBOL_MAX];
        sc_chord_sounds_as(&c, kC, MAJ, f.add_mask[2], SC_SYMBOL_FULL, sym, NULL);
        CHECK_MSG(!strcmp(sym, "Fmaj9"), "sounds as '%s'", sym);
        sc_chord_sounds_as(&c, kC, MAJ, f.add_mask[0], SC_SYMBOL_FULL, sym, NULL);
        CHECK(!strcmp(sym, "Fadd9"));
    }
    /* Stated rung (9.2): a tension without a seventh is rung 1, an 11 or 13 class
     * tension on a seventh chord is 4, and a bit that repeats a chord tone is nothing. */
    {
        static const struct { uint8_t b[4]; int k; } K[] = {
            { { 0x00, 0x00, 0x08, 0 }, 1 }, { { 0x44, 0x00, 0x20, 0 }, 4 },
            { { 0x40, 0x00, 0x01, 0 }, 3 }, { { 0x00, 0x18, 0x20, 0 }, 2 },
            { { 0x00, 0x18, 0x21, 0 }, 3 }, { { 0x21, 0x04, 0x01, 0 }, 0 },
        };
        for (size_t i = 0; i < sizeof K / sizeof K[0]; ++i) {
            sc_chord c = make_chord(K[i].b, -1);
            sc_harmony_frame f;
            sc_harmony_compile_one(kC, MAJ, &c, NULL, &f);
            CHECK_MSG(f.stated_rung == K[i].k, "rung case %u: %u", (unsigned)i, f.stated_rung);
        }
    }
    /* Level 0 adds nothing, whatever is stated. */
    for (int m = 0; m < SC_MODE_COUNT; ++m)
        for (int d = 0; d < 14; ++d)
            for (int ten = 0; ten < 256; ++ten) {
                uint8_t b[4] = { (uint8_t)(d % 7 | (d >= 7 ? 0x40 : 0)), 0, (uint8_t)ten, 0 };
                sc_chord c = make_chord(b, -1);
                sc_harmony_frame f;
                sc_harmony_compile_one(kC, (uint8_t)m, &c, NULL, &f);
                CHECK(f.add_mask[0] == 0);
            }
    /* C major triad: F is the avoid note, lead mask is the scale minus F. */
    {
        sc_chord c = make_chord(find_vec(17)->b, -1);
        sc_harmony_frame f;
        sc_harmony_compile_one(kC, MAJ, &c, NULL, &f);
        CHECK(f.avoid_steps == 1u << 3);
        CHECK(f.avail_mask == ((1u << 2) | (1u << 9)));
        CHECK(f.lead_mask == ((1u << 0) | (1u << 2) | (1u << 4) | (1u << 7) | (1u << 9) |
                              (1u << 11)));
    }
    /* Seat richness: default 0; follow resolves to the first enabled chords seat. */
    {
        sc_song s;
        sc_song_demo(&s);
        for (int p = 0; p < SC_MAX_SEATS; ++p)
            CHECK(s.seats[p].richness == 0);
        s.seats[SC_SEAT_CHORDS].richness = 3;
        s.seats[SC_SEAT_ARP].richness = SC_RICHNESS_FOLLOW;
        CHECK(sc_seat_richness(&s, SC_SEAT_ARP) == 3);
        CHECK(sc_seat_richness(&s, SC_SEAT_BASS) == 0);
        /* a later chords seat is followed once the first one is disabled */
        sc_seat_default(&s.seats[5], SC_SEAT_CHORDS);
        s.seats[5].richness = 2;
        s.seats[SC_SEAT_CHORDS].enabled = 0;
        CHECK(sc_seat_richness(&s, SC_SEAT_ARP) == 2);
        s.seats[5].enabled = 0;
        CHECK(sc_seat_richness(&s, SC_SEAT_ARP) == 0);
    }
}

/* ---- Slash bass: numeral figure (6.8), spelling (6.3), chord-tone flag (7.2) -- */

static void test_slash_bass(void)
{
    static const struct { uint8_t key, mode, b[4]; const char *sym, *num; } F[] = {
        { kA, MIN,  { 0x00, 0, 0, 3 },     "Am/C",    "i/3" },
        { kA, MIN,  { 0x00, 0, 0, 4 },     "Am/C#",   "i/#3" },
        { kA, MIN,  { 0x00, 0, 0, 11 },    "Am/G#",   "i/7" },
        { kA, MIN,  { 0x40, 0, 0, 10 },    "Am7/G",   "i7/7" },
        { kA, MIN,  { 0x40, 0, 0, 11 },    "Am7/G#",  "i7/#7" },
        { kC, MAJ,  { 0x06, 0, 0, 6 },     "Bdim/F",  "vii" DEG "/5" },
        { kC, MAJ,  { 0x06, 0, 0, 7 },     "Bdim/F#", "vii" DEG "/#5" },
        { kA, HMIN, { 0x02, 0, 0, 7 },     "Caug/G",  "bIII+/b5" },
        { kC, MAJ,  { 0x24, 0x05, 0, 4 },  "Gsus4/B", "Vsus4/3" },
        { kC, MAJ,  { 0x00, 0, 0x80, 7 },  "C(no5)/G", "I(no5)/5" },
        { kE, HMIN, { 0x46, 0, 0, 9 },     "D#dim7/C", "vii" DEG "7/7" },
        { kC, HMIN, { 0x46, 0, 0, 9 },     "Bdim7/Ab", "vii" DEG "7/7" },
    };
    for (size_t i = 0; i < sizeof F / sizeof F[0]; ++i) {
        sc_chord c = make_chord(F[i].b, -1);
        char sym[SC_SYMBOL_MAX], num[SC_NUMERAL_MAX];
        sc_chord_symbol(&c, F[i].key, F[i].mode, SC_SYMBOL_FULL, sym, NULL);
        sc_chord_numeral(&c, NULL, F[i].key, F[i].mode, num);
        CHECK_MSG(!strcmp(sym, F[i].sym) && !strcmp(num, F[i].num),
                  "slash case %u: '%s' '%s' want '%s' '%s'", (unsigned)i, sym, num, F[i].sym,
                  F[i].num);
    }
    /* No two bass notes under one chord share a figure. */
    for (int t = 0; t < SC_TRIAD_COUNT; ++t)
        for (int v = 0; v < SC_SEV_COUNT; ++v) {
            char num[12][SC_NUMERAL_MAX];
            for (int bass = 0; bass < 12; ++bass) {
                uint8_t b[4] = { 0x20, (uint8_t)(t | v << 3), 0, (uint8_t)bass };
                sc_chord c = make_chord(b, -1);
                sc_chord_numeral(&c, NULL, kC, MAJ, num[bass]);
                for (int o = 0; o < bass; ++o)
                    CHECK_MSG(strcmp(num[o], num[bass]), "triad %d seventh %d: bass %d and %d "
                              "are both '%s'", t, v, o, bass, num[o]);
            }
        }
    static const struct { uint8_t b[4]; bool nonchord; } B[] = {
        { { 0x00, 0, 0x80, 7 }, false }, /* C(no5)/G */
        { { 0x44, 0, 0x29, 7 }, false }, /* G13 with 9 and 11: the limit drops the fifth */
        { { 0x06, 0, 0x00, 7 }, true },  /* Bdim/F# */
        { { 0x00, 0, 0x00, 2 }, true },  /* C/D */
        { { 0x00, 0, 0x01, 2 }, false }, /* Cadd9/D: a stated tension */
        { { 0x23, 0x03, 0x80, 8 }, false }, /* aug without its fifth, over that fifth */
        { { 0x23, 0x03, 0x00, 7 }, true },
    };
    for (size_t i = 0; i < sizeof B / sizeof B[0]; ++i) {
        sc_chord c = make_chord(B[i].b, -1);
        sc_harmony_frame f;
        sc_harmony_compile_one(kC, MAJ, &c, NULL, &f);
        CHECK_MSG(((f.flags & SC_HF_BASS_NONCHORD) != 0) == B[i].nonchord, "bass flag case %u",
                  (unsigned)i);
    }
}

/* ---- Tones the chord scale lacks (8.1 step 3) -------------------------------- */

static void test_scale_replacement(void)
{
    static const struct { uint8_t key, mode, b[4], scale[7]; } R[] = {
        { kA, HMIN, { 0x41, 0, 0x40, 0 }, { 0, 1, 3, 5, 6, 8, 10 } }, /* Bm7b5(b13) */
        { kA, HMIN, { 0x42, 0, 0x10, 0 }, { 0, 2, 4, 6, 8, 9, 11 } }, /* Cmaj7#5(#11) */
        { kA, HMIN, { 0x02, 0, 0x80, 7 }, { 0, 2, 4, 5, 7, 9, 11 } }, /* Caug(no5)/G */
        { kA, HMIN, { 0x02, 0, 0x00, 7 }, { 0, 2, 4, 5, 8, 9, 11 } }, /* Caug/G: unchanged */
        { kC, MAJ,  { 0x64, 3, 0x00, 0 }, { 0, 2, 4, 6, 8, 9, 10 } }, /* G7#5: fallback */
    };
    for (size_t i = 0; i < sizeof R / sizeof R[0]; ++i) {
        sc_chord c = make_chord(R[i].b, -1);
        sc_harmony_frame f;
        sc_harmony_compile_one(R[i].key, R[i].mode, &c, NULL, &f);
        CHECK_MSG(!memcmp(f.scale_iv, R[i].scale, 7), "scale case %u: %u %u %u %u %u %u %u",
                  (unsigned)i, f.scale_iv[0], f.scale_iv[1], f.scale_iv[2], f.scale_iv[3],
                  f.scale_iv[4], f.scale_iv[5], f.scale_iv[6]);
    }
}

/* ---- The two cases the old engine got wrong --------------------------------- */

static void test_old_engine_sevenths(void)
{
    /* Old engine: "7" on I gave C7 and on vii gave Bdim7. The model's diatonic
     * seventh gives Cmaj7 and Bm7b5; migrated old songs keep the old sound. */
    static const struct { uint8_t old_root, old_q; uint8_t auto_b0; const char *now;
                          const char *migrated; int mig_tones[4]; } C[] = {
        { 0, SC_Q_MAJOR, 0x40, "Cmaj7", "C7", { 0, 4, 7, 10 } },
        { 11, SC_Q_DIM, 0x46, "Bm7b5", "Bdim7", { 0, 3, 6, 9 } },
    };
    for (int i = 0; i < 2; ++i) {
        uint8_t b[4] = { C[i].auto_b0, 0, 0, 0 };
        sc_chord c = make_chord(b, -1);
        char sym[SC_SYMBOL_MAX];
        sc_chord_symbol(&c, kC, MAJ, SC_SYMBOL_FULL, sym, NULL);
        CHECK_MSG(!strcmp(sym, C[i].now), "auto seventh '%s'", sym);

        sc_chord m = make_chord(b, -1);
        sc_slot_from_legacy(m.h, kC, C[i].old_root, C[i].old_q, SC_EXT_7);
        sc_harmony_frame f;
        sc_harmony_compile_one(kC, MAJ, &m, NULL, &f);
        sc_chord_symbol(&m, kC, MAJ, SC_SYMBOL_FULL, sym, NULL);
        CHECK_MSG(!strcmp(sym, C[i].migrated), "migrated '%s'", sym);
        CHECK(f.tone_count == 4);
        for (int k = 0; k < 4; ++k)
            CHECK(f.tone_iv[k] == C[i].mig_tones[k]);
        CHECK(sc_slot_seventh_auto(m.h) == 0); /* the old sound is stored explicitly */
    }
}

/* ---- Slot bytes ---------------------------------------------------------- */

static void test_slot_bytes(void)
{
    sc_slot f, g;
    int combos = 0;
    for (int d = 0; d < 8; ++d)
        for (int a = 0; a < 4; ++a)
            for (int te = 0; te < 2; ++te)
                for (int sa = 0; sa < 2; ++sa)
                    for (int t = 0; t < 8; ++t)
                        for (int v = 0; v < 8; ++v)
                            for (int bass = 0; bass < 16; bass += 5) {
                                f.degree = (uint8_t)d; f.accidental = (uint8_t)a;
                                f.triad_explicit = (uint8_t)te; f.seventh_auto = (uint8_t)sa;
                                f.triad = (uint8_t)t; f.seventh = (uint8_t)v;
                                f.tensions = (uint8_t)(d * 37 + t);
                                f.bass_iv = (uint8_t)bass;
                                uint8_t h[4];
                                sc_slot_pack(h, &f);
                                sc_slot_unpack(h, &g);
                                CHECK(!memcmp(&f, &g, sizeof f));
                                CHECK((h[0] & 0x80) == 0 && (h[1] & 0xC0) == 0 &&
                                      (h[3] & 0xF0) == 0);
                                bool valid = d < 7 && a < 3 && t < 7 && v < 5 && bass < 12;
                                CHECK(sc_slot_valid(h) == valid);
                                ++combos;
                            }
    CHECK(combos > 0);
    /* The byte formulas of 3.1. */
    memset(&f, 0, sizeof f);
    uint8_t h[4];
    f.accidental = SC_ACC_FLAT;   sc_slot_pack(h, &f); CHECK(h[0] == 0x08);
    f.accidental = SC_ACC_SHARP;  sc_slot_pack(h, &f); CHECK(h[0] == 0x10);
    f.accidental = 0; f.triad_explicit = 1; sc_slot_pack(h, &f); CHECK(h[0] == 0x20);
    f.triad_explicit = 0; f.seventh_auto = 1; sc_slot_pack(h, &f); CHECK(h[0] == 0x40);
    memset(&f, 0, sizeof f);
    f.seventh = SC_SEV_B7;   sc_slot_pack(h, &f); CHECK(h[1] == 0x08);
    f.seventh = SC_SEV_MAJ7; sc_slot_pack(h, &f); CHECK(h[1] == 0x10);
    f.seventh = SC_SEV_SIX;  sc_slot_pack(h, &f); CHECK(h[1] == 0x18);
    f.seventh = SC_SEV_DIM7; sc_slot_pack(h, &f); CHECK(h[1] == 0x20);
    /* Out-of-range fields are masked, spare bits written 0. */
    memset(&f, 0xFF, sizeof f);
    sc_slot_pack(h, &f);
    CHECK(h[0] == 0x7F && h[1] == 0x3F && h[2] == 0xFF && h[3] == 0x0F);
    /* Spare bits are ignored on read. */
    uint8_t spare[4] = { 0x80, 0xC0, 0x00, 0xF0 };
    CHECK(sc_slot_valid(spare));
    sc_slot_unpack(spare, &g);
    CHECK(g.degree == 0 && g.triad == 0 && g.bass_iv == 0);
}

/* ---- Zeroed slot, reserved values, canonical rules ------------------------- */

static void test_zeroed_and_reserved(void)
{
    uint8_t z[4] = { 0, 0, 0, 0 };
    sc_chord c = make_chord(z, -1);
    for (int key = 0; key < 12; ++key)
        for (int m = 0; m < SC_MODE_COUNT; ++m) {
            sc_harmony_frame f;
            sc_harmony_compile_one((uint8_t)key, (uint8_t)m, &c, NULL, &f);
            /* the tonic triad of the key, no seventh, root in the bass */
            CHECK(f.root_pc == key && f.bass_pc == key && f.tone_count == 3);
            CHECK(!(f.flags & (SC_HF_INVALID | SC_HF_BORROWED)));
            int third = f.tone_iv[1], fifth = f.tone_iv[2];
            int want_third = m == MAJ || m == MIX || m == LYD ? 4 : 3;
            int want_fifth = m == LOC ? 6 : 7;
            CHECK_MSG(third == want_third && fifth == want_fifth, "key %d mode %d", key, m);
        }
    char sym[SC_SYMBOL_MAX];
    sc_chord_symbol(&c, kC, MAJ, SC_SYMBOL_FULL, sym, NULL); CHECK(!strcmp(sym, "C"));
    sc_chord_symbol(&c, kA, MIN, SC_SYMBOL_FULL, sym, NULL); CHECK(!strcmp(sym, "Am"));
    sc_chord_symbol(&c, kB, LOC, SC_SYMBOL_FULL, sym, NULL); CHECK(!strcmp(sym, "Bdim"));

    /* Reserved values compile as degree 0, natural, maj, none, 0 and set INVALID. */
    static const uint8_t bad[][4] = {
        { 0x07, 0x00, 0, 0 },  /* degree 7 */
        { 0x18, 0x00, 0, 0 },  /* accidental 3 */
        { 0x20, 0x07, 0, 0 },  /* explicit triad 7 */
        { 0x00, 0x28, 0, 0 },  /* seventh 5 */
        { 0x00, 0x38, 0, 0 },  /* seventh 7 */
        { 0x00, 0x00, 0, 12 }, /* bass 12 */
        { 0x00, 0x00, 0, 15 }, /* bass 15 */
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        sc_chord b = make_chord(bad[i], -1);
        sc_harmony_frame f;
        sc_harmony_compile_one(kC, MAJ, &b, NULL, &f);
        CHECK_MSG(f.flags & SC_HF_INVALID, "reserved case %u", (unsigned)i);
        CHECK(!sc_slot_valid(bad[i]));
        CHECK(f.root_pc == 0 && f.tone_count == 3 && f.tone_iv[1] == 4 && f.tone_iv[2] == 7);
        CHECK(f.bass_pc == 0);
    }
    /* Mode 9 and above: major plus INVALID. */
    for (int m = SC_MODE_COUNT; m < 256; m += 37) {
        sc_harmony_frame f;
        sc_harmony_compile_one(kD, (uint8_t)m, &c, NULL, &f);
        CHECK(f.flags & SC_HF_INVALID);
        CHECK(f.root_pc == kD && f.tone_iv[1] == 4);
    }

    /* Canonical rules: power ignores seventh and tensions; dim7 on maj = six; six on
     * dim = dim7. */
    {
        uint8_t p[4] = { 0x20, SC_TRIAD_POWER | SC_SEV_B7 << 3, 0xFF, 0 };
        sc_chord pc = make_chord(p, -1);
        sc_harmony_frame f;
        sc_harmony_compile_one(kC, MAJ, &pc, NULL, &f);
        CHECK(f.tone_count == 2 && f.tone_iv[1] == 7 && f.family == SC_FAM_POWER);
        CHECK(f.flags & SC_HF_NO_ADD);
        sc_chord_symbol(&pc, kC, MAJ, SC_SYMBOL_FULL, sym, NULL);
        CHECK(!strcmp(sym, "C5"));
        uint8_t m6[4] = { 0x20, SC_TRIAD_MAJ | SC_SEV_DIM7 << 3, 0, 0 };
        sc_chord mc = make_chord(m6, -1);
        sc_harmony_compile_one(kC, MAJ, &mc, NULL, &f);
        CHECK(f.tone_iv[3] == 9 && f.tone_role[3] == SC_ROLE_SIXTH && f.family == SC_FAM_MAJ);
        sc_chord_symbol(&mc, kC, MAJ, SC_SYMBOL_FULL, sym, NULL);
        CHECK(!strcmp(sym, "C6"));
        uint8_t d6[4] = { 0x26, SC_TRIAD_DIM | SC_SEV_SIX << 3, 0, 0 };
        sc_chord dc = make_chord(d6, -1);
        sc_harmony_compile_one(kC, MAJ, &dc, NULL, &f);
        CHECK(f.tone_role[3] == SC_ROLE_SEVENTH && f.family == SC_FAM_DIM7);
        sc_chord_symbol(&dc, kC, MAJ, SC_SYMBOL_FULL, sym, NULL);
        CHECK(!strcmp(sym, "Bdim7"));
    }
    /* Harmonic-V rule: minor and dorian only, needs an auto triad and auto seventh. */
    {
        static const struct { uint8_t mode; uint8_t b0, b1; const char *sym; } H[] = {
            { MIN, 0x44, 0x00, "E7" },  { MIN, 0x04, 0x00, "Em" },
            { MIN, 0x64, 0x01, "Em7" }, { DOR, 0x44, 0x00, "E7" },
            { PHR, 0x44, 0x00, "Em7b5" }, { MIX, 0x44, 0x00, "Em7" },
            { HMIN, 0x44, 0x00, "E7" }, { MMIN, 0x44, 0x00, "E7" },
        };
        for (size_t i = 0; i < sizeof H / sizeof H[0]; ++i) {
            uint8_t b[4] = { H[i].b0, H[i].b1, 0, 0 };
            sc_chord hc = make_chord(b, -1);
            sc_harmony_frame f;
            sc_harmony_compile_one(kA, H[i].mode, &hc, NULL, &f);
            sc_chord_symbol(&hc, kA, H[i].mode, SC_SYMBOL_FULL, sym, NULL);
            CHECK_MSG(!strcmp(sym, H[i].sym), "harmonic V case %u: '%s'", (unsigned)i, sym);
            bool hv = (H[i].mode == MIN || H[i].mode == DOR) && H[i].b0 == 0x44;
            CHECK(((f.flags & SC_HF_HARMONIC_V) != 0) == hv);
        }
    }
}

/* ---- Borrow per mode (5.2) ------------------------------------------------- */

static void test_borrow(void)
{
    /* byte0, byte1 per degree; 0xFFFF = "same". */
#define S 0xFFFF
    static const uint16_t B[SC_MODE_COUNT][7] = {
        { 0x2001, 0x2102, 0x0A00, 0x2301, 0x2401, 0x0D00, 0x0E00 }, /* major */
        { 0x2000, 0x2101, 0x1200, 0x2300, 0x2400, 0x1500, 0x1600 }, /* minor */
        { 0x2000, S,      0x1200, S,      0x2400, 0x2501, 0x1600 }, /* dorian */
        { 0x2001, 0x2102, 0x0A00, 0x2301, S,      0x0D00, S      }, /* mixolydian */
        { 0x2000, 0x1100, 0x1200, 0x2300, 0x2400, 0x1500, 0x1600 }, /* phrygian */
        { 0x2001, 0x2102, 0x0A00, 0x0B00, 0x2401, 0x0D00, 0x0E00 }, /* lydian */
        { S,      S,      0x2200, S,      0x2401, S,      0x0E00 }, /* harmonic minor */
        { S,      0x2102, 0x2200, 0x2301, 0x2401, 0x0D00, 0x0E00 }, /* melodic minor */
        { 0x2001, 0x1100, 0x2200, S,      0x1400, S,      0x2600 }, /* locrian */
    };
#undef S
    for (int m = 0; m < SC_MODE_COUNT; ++m)
        for (int d = 0; d < 7; ++d) {
            uint8_t h[4] = { (uint8_t)d, 0, 0, 0 };
            bool changed = sc_slot_borrow(h, (uint8_t)m);
            if (B[m][d] == 0xFFFF) {
                CHECK_MSG(!changed && h[0] == d && h[1] == 0, "mode %d deg %d same", m, d + 1);
                continue;
            }
            CHECK_MSG(changed && h[0] == (B[m][d] >> 8) && h[1] == (B[m][d] & 0xFF),
                      "mode %d deg %d got %02X %02X want %04X", m, d + 1, h[0], h[1], B[m][d]);
            /* the borrowed chord resolves in the parallel mode without INVALID */
            sc_chord c = make_chord(h, -1);
            sc_harmony_frame f;
            sc_harmony_compile_one(kC, (uint8_t)m, &c, NULL, &f);
            CHECK(!(f.flags & SC_HF_INVALID) && (f.flags & SC_HF_BORROWED));
            /* borrowing again restores the diatonic chord */
            CHECK(sc_slot_borrow(h, (uint8_t)m));
            CHECK_MSG(h[0] == d && h[1] == 0, "mode %d deg %d restore %02X %02X", m, d + 1,
                      h[0], h[1]);
        }
    /* Seventh bits, tensions and bass are kept. */
    uint8_t h[4] = { 0x45, 0x00, SC_TEN_9, 0x03 }; /* vi auto seventh, add9, bass 3 */
    CHECK(sc_slot_borrow(h, MAJ));
    CHECK(h[0] == (0x0D | 0x40) && h[2] == SC_TEN_9 && h[3] == 0x03);
}

/* i - bVII - bVI - V and i - bVI - bIII - bVII in A harmonic minor, from plain degrees and
 * the borrow action only, as the Chords screen enters them (4.7). */
static void test_harmonic_minor_loops(void)
{
    static const struct { uint8_t degree, borrow; const char *symbol, *numeral, *seventh; } C[] = {
        { 0, 0, "Am", "i", "Am(maj7)" }, { 6, 1, "G", "bVII", "G7" },
        { 5, 0, "F", "bVI", "Fmaj7" },   { 4, 0, "E", "V", "E7" },
        { 2, 1, "C", "bIII", "Cmaj7" },  { 4, 1, "Em", "v", "Em7" },
    };
    for (size_t i = 0; i < sizeof C / sizeof C[0]; ++i) {
        uint8_t h[4] = { C[i].degree, 0, 0, 0 };
        char sym[SC_SYMBOL_MAX], num[SC_NUMERAL_MAX];
        if (C[i].borrow)
            CHECK(sc_slot_borrow(h, HMIN));
        sc_chord c = make_chord(h, -1);
        sc_chord_symbol(&c, kA, HMIN, SC_SYMBOL_FULL, sym, NULL);
        sc_chord_numeral(&c, NULL, kA, HMIN, num);
        CHECK_MSG(!strcmp(sym, C[i].symbol) && !strcmp(num, C[i].numeral), "%s %s, want %s %s",
                  sym, num, C[i].symbol, C[i].numeral);
        c.h[0] |= 0x40; /* Up: the automatic seventh */
        sc_chord_symbol(&c, kA, HMIN, SC_SYMBOL_FULL, sym, NULL);
        CHECK_MSG(!strcmp(sym, C[i].seventh), "%s, want %s", sym, C[i].seventh);
    }
}

/* ---- Diatonic tables (4.6) and tonic spelling (6.1) --------------------------- */

static void test_diatonic_tables(void)
{
    static const char *const TRIAD[SC_MODE_COUNT][7] = {
        { "I", "ii", "iii", "IV", "V", "vi", "vii" DEG },
        { "i", "ii" DEG, "bIII", "iv", "v", "bVI", "bVII" },
        { "i", "ii", "bIII", "IV", "v", "vi" DEG, "bVII" },
        { "I", "ii", "iii" DEG, "IV", "v", "vi", "bVII" },
        { "i", "bII", "bIII", "iv", "v" DEG, "bVI", "bvii" },
        { "I", "II", "iii", "#iv" DEG, "V", "vi", "vii" },
        { "i", "ii" DEG, "bIII+", "iv", "V", "bVI", "vii" DEG },
        { "i", "ii", "bIII+", "IV", "V", "vi" DEG, "vii" DEG },
        { "i" DEG, "bII", "biii", "iv", "bV", "bVI", "bvii" },
    };
    static const char *const SEVENTH[SC_MODE_COUNT][7] = {
        { "Imaj7", "ii7", "iii7", "IVmaj7", "V7", "vi7", "vii" HDIM "7" },
        { "i7", "ii" HDIM "7", "bIIImaj7", "iv7", "V7", "bVImaj7", "bVII7" },
        { "i7", "ii7", "bIIImaj7", "IV7", "V7", "vi" HDIM "7", "bVIImaj7" },
        { "I7", "ii7", "iii" HDIM "7", "IVmaj7", "v7", "vi7", "bVIImaj7" },
        { "i7", "bIImaj7", "bIII7", "iv7", "v" HDIM "7", "bVImaj7", "bvii7" },
        { "Imaj7", "II7", "iii7", "#iv" HDIM "7", "Vmaj7", "vi7", "vii7" },
        { "i(maj7)", "ii" HDIM "7", "bIII+maj7", "iv7", "V7", "bVImaj7", "vii" DEG "7" },
        { "i(maj7)", "ii7", "bIII+maj7", "IV7", "V7", "vi" HDIM "7", "vii" HDIM "7" },
        { "i" HDIM "7", "bIImaj7", "biii7", "iv7", "bVmaj7", "bVI7", "bvii7" },
    };
    for (int key = 0; key < 12; ++key)
        for (int m = 0; m < SC_MODE_COUNT; ++m)
            for (int d = 0; d < 7; ++d) {
                char num[SC_NUMERAL_MAX];
                uint8_t b[4] = { (uint8_t)d, 0, 0, 0 };
                sc_chord c = make_chord(b, -1);
                sc_chord_numeral(&c, NULL, (uint8_t)key, (uint8_t)m, num);
                CHECK_MSG(!strcmp(num, TRIAD[m][d]), "key %d mode %d deg %d triad '%s'", key,
                          m, d + 1, num);
                c.h[0] = (uint8_t)(d | 0x40);
                sc_chord_numeral(&c, NULL, (uint8_t)key, (uint8_t)m, num);
                CHECK_MSG(!strcmp(num, SEVENTH[m][d]), "key %d mode %d deg %d seventh '%s'",
                          key, m, d + 1, num);
            }

    static const char *const TONIC[SC_MODE_COUNT][12] = {
        { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" },
        { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "Bb", "B" },
        { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B" },
        { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" },
        { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" },
        { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" },
        { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "Bb", "B" },
        { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "Bb", "B" },
        { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" },
    };
    uint8_t z[4] = { 0, 0, 0, 0 };
    sc_chord c = make_chord(z, -1);
    for (int m = 0; m < SC_MODE_COUNT; ++m)
        for (int pc = 0; pc < 12; ++pc) {
            char sym[SC_SYMBOL_MAX];
            sc_chord_symbol(&c, (uint8_t)pc, (uint8_t)m, SC_SYMBOL_FULL, sym, NULL);
            size_t n = strlen(TONIC[m][pc]);
            CHECK_MSG(!strncmp(sym, TONIC[m][pc], n) && sym[n] != 'b' && sym[n] != '#',
                      "tonic mode %d pc %d: '%s' want %s", m, pc, sym, TONIC[m][pc]);
        }
}

/* ---- Chord types (section 2) ----------------------------------------------- */

static void test_chord_types(void)
{
    static const char *const PLAIN[SC_CT_COUNT] = {
        "C", "Cm", "Cdim", "Csus2", "Csus4", "C5", "Cmaj7", "C7", "Cm7", "Cm7b5", "Cdim7",
        "C7sus4", "C6", "Cm6", "Caug", "Cm(maj7)", "C7#5", "Cmaj7#5", "Cmaj7(#11)" };
    static const char *const NINTH[SC_CT_COUNT] = {
        "Cadd9", "Cmadd9", NULL, NULL, "Csus4add9", NULL, "Cmaj9", "C9", "Cm9", "Cm9b5", NULL,
        "C9sus4", "C6/9", "Cm6/9", "Caugadd9", "Cm(maj9)", NULL, "Cmaj9#5", NULL };
    static const int IVS[SC_CT_COUNT][5] = {
        { 0, 4, 7, -1 }, { 0, 3, 7, -1 }, { 0, 3, 6, -1 }, { 0, 2, 7, -1 }, { 0, 5, 7, -1 },
        { 0, 7, -1 }, { 0, 4, 7, 11, -1 }, { 0, 4, 7, 10, -1 }, { 0, 3, 7, 10, -1 },
        { 0, 3, 6, 10, -1 }, { 0, 3, 6, 9, -1 }, { 0, 5, 7, 10, -1 }, { 0, 4, 7, 9, -1 },
        { 0, 3, 7, 9, -1 }, { 0, 4, 8, -1 }, { 0, 3, 7, 11, -1 }, { 0, 4, 8, 10, -1 },
        { 0, 4, 8, 11, -1 }, { 0, 4, 7, 11, 6 } };
    int v1 = 0;
    for (int t = 0; t < SC_CT_COUNT; ++t) {
        uint8_t triad, sev, ten;
        CHECK(sc_chord_type_fields(t, &triad, &sev, &ten));
        sc_slot f;
        memset(&f, 0, sizeof f);
        f.triad_explicit = 1;
        f.triad = triad;
        f.seventh = sev;
        f.tensions = ten;
        uint8_t h[4];
        sc_slot_pack(h, &f);
        sc_chord c = make_chord(h, -1);
        sc_harmony_frame fr;
        sc_harmony_compile_one(kC, MAJ, &c, NULL, &fr);
        char sym[SC_SYMBOL_MAX];
        sc_chord_symbol(&c, kC, MAJ, SC_SYMBOL_FULL, sym, NULL);
        CHECK_MSG(!strcmp(sym, PLAIN[t]), "type %d symbol '%s'", t + 1, sym);
        int n = 0;
        while (n < 5 && IVS[t][n] >= 0) ++n;
        CHECK_MSG(fr.tone_count == n, "type %d count %u", t + 1, fr.tone_count);
        for (int k = 0; k < n && k < fr.tone_count; ++k)
            CHECK(fr.tone_iv[k] == IVS[t][k]);
        CHECK(!(fr.flags & SC_HF_INVALID));
        CHECK(sc_chord_type_offers_ninth(t) == (NINTH[t] != NULL));
        if (sc_chord_type_in_v1(t)) ++v1;
        if (NINTH[t]) {
            f.tensions = (uint8_t)(ten | SC_TEN_9);
            sc_slot_pack(c.h, &f);
            sc_chord_symbol(&c, kC, MAJ, SC_SYMBOL_FULL, sym, NULL);
            CHECK_MSG(!strcmp(sym, NINTH[t]), "type %d ninth '%s'", t + 1, sym);
        }
    }
    CHECK(v1 == 17); /* types 1-16 and 18 */
    CHECK(!sc_chord_type_fields(SC_CT_COUNT, NULL, NULL, NULL));
    /* Aug and minor-major chords get richness ladders; power and dim7 are NO_ADD. */
    uint8_t aug[4] = { 0x20, SC_TRIAD_AUG, 0, 0 };
    sc_chord ac = make_chord(aug, -1);
    sc_harmony_frame fr;
    sc_harmony_compile_one(kC, MAJ, &ac, NULL, &fr);
    CHECK(fr.family == SC_FAM_AUG && !(fr.flags & SC_HF_NO_ADD));
    CHECK(fr.flags & SC_HF_FIFTH_ALTERED);
}

/* ---- Symbol length (6.6) --------------------------------------------------- */

static void test_symbol_length(void)
{
    long count = 0, shortened = 0;
    int longest_full = 0;
    char longest[SC_SYMBOL_MAX] = "";
    for (int t = 0; t < SC_CT_COUNT; ++t) {
        if (!sc_chord_type_in_v1(t))
            continue;
        uint8_t triad, sev, ten;
        sc_chord_type_fields(t, &triad, &sev, &ten);
        for (int nin = 0; nin < (sc_chord_type_offers_ninth(t) ? 2 : 1); ++nin)
            for (int omit = 0; omit < (triad == SC_TRIAD_POWER ? 1 : 2); ++omit)
                for (int bass = 0; bass < 12; ++bass)
                    for (int key = 0; key < 12; ++key)
                        for (int m = 0; m < SC_MODE_COUNT; ++m)
                            for (int d = 0; d < 7; ++d)
                                for (int acc = 0; acc < 3; ++acc) {
                                    sc_slot f;
                                    memset(&f, 0, sizeof f);
                                    f.degree = (uint8_t)d;
                                    f.accidental = (uint8_t)acc;
                                    f.triad_explicit = 1;
                                    f.triad = triad;
                                    f.seventh = sev;
                                    f.tensions = (uint8_t)(ten | (nin ? SC_TEN_9 : 0) |
                                                           (omit ? SC_TEN_OMIT5 : 0));
                                    f.bass_iv = (uint8_t)bass;
                                    sc_chord c;
                                    memset(&c, 0, sizeof c);
                                    sc_slot_pack(c.h, &f);
                                    char full[SC_SYMBOL_MAX], grid[SC_SYMBOL_MAX],
                                         second[SC_SYMBOL_MAX];
                                    int lf = sc_chord_symbol(&c, (uint8_t)key, (uint8_t)m,
                                                             SC_SYMBOL_FULL, full, second);
                                    int lg = sc_chord_symbol(&c, (uint8_t)key, (uint8_t)m,
                                                             SC_SYMBOL_GRID, grid, second);
                                    ++count;
                                    if (lf > SC_SYMBOL_FULL || strchr(full, '~') ||
                                        lg > SC_SYMBOL_GRID || strchr(grid, '~') ||
                                        (int)strlen(second) > SC_SYMBOL_GRID) {
                                        CHECK_MSG(false, "too long: '%s' / '%s' '%s'", full,
                                                  grid, second);
                                    }
                                    if (omit && !strstr(full, "(no5)")) ++shortened;
                                    if (lf > longest_full) {
                                        longest_full = lf;
                                        memcpy(longest, full, sizeof longest);
                                    }
                                }
    }
    printf("symbol length: %ld v1 symbols, none reach step 5; %ld full forms shortened; "
           "longest full form '%s' (%d)\n", count, shortened, longest, longest_full);
    /* A v1 symbol longer than the spec's stated longest one: shortened by step 1. */
    {
        uint8_t h[4];
        sc_slot f;
        memset(&f, 0, sizeof f);
        f.degree = 2; f.triad_explicit = 1; f.triad = SC_TRIAD_SUS4;
        f.tensions = SC_TEN_9 | SC_TEN_OMIT5; f.bass_iv = 7;
        sc_slot_pack(h, &f);
        sc_chord c = make_chord(h, -1);
        char full[SC_SYMBOL_MAX], second[SC_SYMBOL_MAX];
        sc_chord_symbol(&c, kE, MAJ, SC_SYMBOL_FULL, full, second);
        CHECK_MSG(!strcmp(full, "G#sus4add9/D#"), "'%s'", full);
        sc_chord_symbol(&c, kE, MAJ, SC_SYMBOL_GRID, full, second);
        CHECK_MSG(!strcmp(full, "G#susadd9") && !strcmp(second, "/D#"), "'%s' '%s'", full,
                  second);
    }
    /* A bracket group that does not fit becomes "*" (6.6 step 2). */
    {
        static const struct { uint8_t key, mode, b[4]; const char *full, *grid; } G[] = {
            { kC, MAJ, { 0x20, 0x10, 0x10, 0 }, "Cmaj7(#11)", "Cmaj7*" },
            { kA, MIN, { 0x44, 0x00, 0x42, 0 }, "E7(b9,b13)", "E7*" },
        };
        for (int i = 0; i < 2; ++i) {
            sc_chord c = make_chord(G[i].b, -1);
            char full[SC_SYMBOL_MAX], grid[SC_SYMBOL_MAX];
            sc_chord_symbol(&c, G[i].key, G[i].mode, SC_SYMBOL_FULL, full, NULL);
            sc_chord_symbol(&c, G[i].key, G[i].mode, SC_SYMBOL_GRID, grid, NULL);
            CHECK_MSG(!strcmp(full, G[i].full) && !strcmp(grid, G[i].grid), "'%s' '%s'", full,
                      grid);
        }
    }
    /* The spec's longest v1 symbol fits the full form unchanged. */
    {
        /* degree 0 sharp, explicit 7sus4, ninth, omit5, bass a fifth up */
        uint8_t h[4] = { 0x30, SC_TRIAD_SUS4 | SC_SEV_B7 << 3, SC_TEN_9 | SC_TEN_OMIT5, 7 };
        sc_chord c = make_chord(h, -1);
        char full[SC_SYMBOL_MAX];
        sc_chord_symbol(&c, kC, MAJ, SC_SYMBOL_FULL, full, NULL);
        CHECK_MSG(!strcmp(full, "C#9sus4(no5)/G#"), "'%s'", full);
    }
}

/* ---- Frame layout ---------------------------------------------------------- */

/* Checked at compile time; a layout change fails the build of this test. */
_Static_assert(sizeof(sc_harmony_frame) == 44, "frame size");
_Static_assert(sizeof(sc_chord) == 10, "chord size");
_Static_assert(offsetof(sc_harmony_frame, bass_pc) == 1, "bass_pc");
_Static_assert(offsetof(sc_harmony_frame, avoid_steps) == 7, "avoid_steps");
_Static_assert(offsetof(sc_harmony_frame, tone_iv) == 8, "tone_iv");
_Static_assert(offsetof(sc_harmony_frame, tone_role) == 14, "tone_role");
_Static_assert(offsetof(sc_harmony_frame, scale_iv) == 20, "scale_iv");
_Static_assert(offsetof(sc_harmony_frame, stated_rung) == 27, "stated_rung");
_Static_assert(offsetof(sc_harmony_frame, stated_mask) == 28, "stated_mask");
_Static_assert(offsetof(sc_harmony_frame, avail_mask) == 30, "avail_mask");
_Static_assert(offsetof(sc_harmony_frame, add_mask) == 32, "add_mask");
_Static_assert(offsetof(sc_harmony_frame, lead_mask) == 42, "lead_mask");
_Static_assert(offsetof(sc_chord, push) == 4, "push");
_Static_assert(offsetof(sc_chord, length_16ths) == 8, "length_16ths");

static void test_frame_layout(void)
{
    sc_harmony_frame frames[2];
    size_t stride = (size_t)((const char *)&frames[1] - (const char *)&frames[0]);
    CHECK(stride == 44); /* runtime echo of the static checks above */
}

/* ---- Demo migration, engine fallback, compile cost -------------------------- */

static void test_demo_and_engine(void)
{
    sc_song s;
    sc_song_demo(&s);
    static const struct { uint8_t root, q, ext; const char *sym; } OLD[4] = {
        { 9, SC_Q_MINOR, SC_EXT_NONE, "Am" }, { 5, SC_Q_MAJOR, SC_EXT_ADD9, "Fadd9" },
        { 0, SC_Q_MAJOR, SC_EXT_NONE, "C" },  { 7, SC_Q_MAJOR, SC_EXT_7, "G7" } };
    for (int i = 0; i < 4; ++i) {
        uint8_t h[4];
        sc_slot_from_legacy(h, s.key_root, OLD[i].root, OLD[i].q, OLD[i].ext);
        CHECK_MSG(!memcmp(h, s.chords[i].h, 4), "demo chord %d bytes", i);
        char sym[SC_SYMBOL_MAX];
        sc_chord_symbol(&s.chords[i], s.key_root, s.key_mode, SC_SYMBOL_FULL, sym, NULL);
        CHECK(!strcmp(sym, OLD[i].sym));
    }
    CHECK(s.frames_sig == sc__song_frames_sig(&s));

    /* A snapshot posted without compiling renders exactly like a compiled one. */
    sc_song stale = s;
    sc_slot_from_legacy(stale.chords[1].h, 0, 2, SC_Q_MINOR, SC_EXT_7);
    sc_song good = stale;
    sc_song_compile(&good);
    CHECK(stale.frames_sig != sc__song_frames_sig(&stale));
    size_t frames = (size_t)sc_song_loop_frames(&s, 48000u);
    float *out[2];
    const sc_song *which[2] = { &stale, &good };
    for (int k = 0; k < 2; ++k) {
        test_engine t = te_make(48000u, 512u);
        te_post_song(&t, which[k]);
        te_post(&t, SC_CMD_PLAY);
        out[k] = te_render(&t, frames, 512);
        te_free(&t);
    }
    CHECK(!memcmp(out[0], out[1], sizeof(float) * 2u * frames));
    free(out[0]);
    free(out[1]);

    /* Compile cost on the control thread (informational). */
    sc_song big;
    sc_song_demo(&big);
    big.chord_count = SC_MAX_CHORDS;
    for (int i = 0; i < SC_MAX_CHORDS; ++i)
        big.chords[i] = s.chords[i % 4];
    const int reps = 20000;
    clock_t c0 = clock();
    for (int r = 0; r < reps; ++r) {
        big.chords[0].h[2] = (uint8_t)(r & 1);
        sc_song_compile(&big);
    }
    double us = 1e6 * (double)(clock() - c0) / CLOCKS_PER_SEC / reps;
    printf("sc_song_compile: %.2f us per %d-slot song (%.3f us per slot)\n", us, SC_MAX_CHORDS, us / SC_MAX_CHORDS);
    sc_config cfg = { 48000u, 512u };
    printf("sizeof(sc_song) %u, sizeof(sc_harmony_frame) %u, engine size %u bytes\n",
           (unsigned)sizeof(sc_song), (unsigned)sizeof(sc_harmony_frame),
           (unsigned)sc_engine_size(&cfg));
}

int main(void)
{
    test_vectors();
    test_richness();
    test_slash_bass();
    test_scale_replacement();
    test_old_engine_sevenths();
    test_slot_bytes();
    test_zeroed_and_reserved();
    test_borrow();
    test_harmonic_minor_loops();
    test_diatonic_tables();
    test_chord_types();
    test_symbol_length();
    test_frame_layout();
    test_demo_and_engine();
    printf("vectors run %d, listed as disagreeing %d, richness rows %u\n", vectors_run,
           vectors_reported, (unsigned)(sizeof RICH / sizeof RICH[0]));
    return test_finish("test_chord_model");
}
