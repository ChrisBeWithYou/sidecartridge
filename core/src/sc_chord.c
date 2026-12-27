/* Chord model: slot decoding, diatonic resolution, the harmony frame (two-pass
 * compile with chord scales, avoid notes, available tensions and richness), the
 * borrow action and migration from the old chord format.
 *
 * Spec: docs/design/chord-model.md (section numbers below refer to it).
 * Runs on the control thread when a song snapshot is built: bounded loops over
 * fixed tables, no allocation, no locks, no I/O.
 */
#include "sc_chord_model.h"
#include "sc_internal.h"

#include <string.h>

/* ---- Tables ---------------------------------------------------------------- */

const uint8_t sc__scale[SC_MODE_COUNT][7] = {
    { 0, 2, 4, 5, 7, 9, 11 }, /* major */
    { 0, 2, 3, 5, 7, 8, 10 }, /* minor */
    { 0, 2, 3, 5, 7, 9, 10 }, /* dorian */
    { 0, 2, 4, 5, 7, 9, 10 }, /* mixolydian */
    { 0, 1, 3, 5, 7, 8, 10 }, /* phrygian */
    { 0, 2, 4, 6, 7, 9, 11 }, /* lydian */
    { 0, 2, 3, 5, 7, 8, 11 }, /* harmonic minor */
    { 0, 2, 3, 5, 7, 9, 11 }, /* melodic minor */
    { 0, 1, 3, 5, 6, 8, 10 }, /* locrian */
};

const uint8_t *sc_mode_scale(uint8_t key_mode)
{
    return sc__scale[key_mode < SC_MODE_COUNT ? key_mode : SC_MODE_MAJOR];
}

/* PARALLEL(M) (4.2), the mode the borrow action reads from. Harmonic minor reads natural
 * minor: its bVII and plain bIII are the chords minor loops need and the mode lacks. */
static const uint8_t PARALLEL[SC_MODE_COUNT] = {
    SC_MODE_MINOR, SC_MODE_MAJOR, SC_MODE_MAJOR, SC_MODE_MINOR, SC_MODE_MAJOR, SC_MODE_MINOR,
    SC_MODE_MINOR, SC_MODE_MINOR, SC_MODE_MINOR
};

const uint8_t sc__tension_iv[7] = { 2, 1, 3, 5, 6, 9, 8 };
const uint8_t sc__triad_third[SC_TRIAD_COUNT] = { 4, 3, 3, 4, 2, 5, 0 };
const uint8_t sc__triad_fifth[SC_TRIAD_COUNT] = { 7, 7, 6, 8, 7, 7, 7 };
const uint8_t sc__seventh_iv[SC_SEV_COUNT] = { 0, 10, 11, 9, 9 };

/* Chord scale templates (8.1). */
enum { SC_ION = 0, SC_DOR, SC_PHR, SC_LYD, SC_MIX, SC_AEO, SC_LOC, SC_PHD, SC_LDOM,
       SC_LOC2, SC_MELM, SC_DIMH, SC_LYDAUG,
       SC_HMIN, SC_LOC6, SC_ION5, SC_DOR4, SC_LYD2, SC_DORB2, SC_MIXB6, SC_ALT,
       SC_TEMPLATE_COUNT };
static const uint8_t TEMPLATE[SC_TEMPLATE_COUNT][7] = {
    { 0, 2, 4, 5, 7, 9, 11 }, /* ION */
    { 0, 2, 3, 5, 7, 9, 10 }, /* DOR */
    { 0, 1, 3, 5, 7, 8, 10 }, /* PHR */
    { 0, 2, 4, 6, 7, 9, 11 }, /* LYD */
    { 0, 2, 4, 5, 7, 9, 10 }, /* MIX */
    { 0, 2, 3, 5, 7, 8, 10 }, /* AEO */
    { 0, 1, 3, 5, 6, 8, 10 }, /* LOC */
    { 0, 1, 4, 5, 7, 8, 10 }, /* PHD */
    { 0, 2, 4, 6, 7, 9, 10 }, /* LDOM */
    { 0, 2, 3, 5, 6, 8, 10 }, /* LOC2 */
    { 0, 2, 3, 5, 7, 9, 11 }, /* MELM */
    { 0, 1, 3, 4, 6, 8, 9 },  /* DIMH */
    { 0, 2, 4, 6, 8, 9, 11 }, /* LYDAUG */
    { 0, 2, 3, 5, 7, 8, 11 }, /* HMIN */
    { 0, 1, 3, 5, 6, 9, 10 }, /* LOC6 */
    { 0, 2, 4, 5, 8, 9, 11 }, /* ION5 */
    { 0, 2, 3, 6, 7, 9, 10 }, /* DOR4 */
    { 0, 3, 4, 6, 7, 9, 11 }, /* LYD2 */
    { 0, 1, 3, 5, 7, 9, 10 }, /* DORB2 */
    { 0, 2, 4, 5, 7, 8, 10 }, /* MIXB6 */
    { 0, 1, 3, 4, 6, 8, 10 }, /* ALT */
};
/* Appended to every candidate list when the song is in harmonic or melodic minor. */
static const uint8_t EXTENSION_SET[] = {
    SC_HMIN, SC_MELM, SC_LOC6, SC_ION5, SC_DOR4, SC_LYD2, SC_DORB2, SC_MIXB6, SC_ALT,
    SC_PHD, SC_LDOM, SC_LOC2, SC_LYDAUG, SC_DIMH
};
#define MAX_CANDIDATES (5 + (int)sizeof EXTENSION_SET)

/* Chord types (section 2): triad, seventh, tension bits, in v1, ninth offered. */
static const uint8_t CHORD_TYPE[SC_CT_COUNT][5] = {
    { SC_TRIAD_MAJ,   SC_SEV_NONE, 0, 1, 1 },          /* major */
    { SC_TRIAD_MIN,   SC_SEV_NONE, 0, 1, 1 },          /* minor */
    { SC_TRIAD_DIM,   SC_SEV_NONE, 0, 1, 0 },          /* diminished */
    { SC_TRIAD_SUS2,  SC_SEV_NONE, 0, 1, 0 },          /* sus2 */
    { SC_TRIAD_SUS4,  SC_SEV_NONE, 0, 1, 1 },          /* sus4 */
    { SC_TRIAD_POWER, SC_SEV_NONE, 0, 1, 0 },          /* power */
    { SC_TRIAD_MAJ,   SC_SEV_MAJ7, 0, 1, 1 },          /* major 7th */
    { SC_TRIAD_MAJ,   SC_SEV_B7,   0, 1, 1 },          /* dominant 7th */
    { SC_TRIAD_MIN,   SC_SEV_B7,   0, 1, 1 },          /* minor 7th */
    { SC_TRIAD_DIM,   SC_SEV_B7,   0, 1, 1 },          /* half-diminished */
    { SC_TRIAD_DIM,   SC_SEV_DIM7, 0, 1, 0 },          /* diminished 7th */
    { SC_TRIAD_SUS4,  SC_SEV_B7,   0, 1, 1 },          /* 7sus4 */
    { SC_TRIAD_MAJ,   SC_SEV_SIX,  0, 1, 1 },          /* 6th */
    { SC_TRIAD_MIN,   SC_SEV_SIX,  0, 1, 1 },          /* minor 6th */
    { SC_TRIAD_AUG,   SC_SEV_NONE, 0, 1, 1 },          /* augmented */
    { SC_TRIAD_MIN,   SC_SEV_MAJ7, 0, 1, 1 },          /* minor-major 7th */
    { SC_TRIAD_AUG,   SC_SEV_B7,   0, 0, 0 },          /* augmented 7th */
    { SC_TRIAD_AUG,   SC_SEV_MAJ7, 0, 1, 1 },          /* augmented major 7th */
    { SC_TRIAD_MAJ,   SC_SEV_MAJ7, SC_TEN_S11, 0, 0 }, /* maj7#11 */
};

/* Modes 0..5 are the original six; some rules change only in modes 6..8. */
#define SC_MODES_BASE 6

/* ---- Slot bytes (3.1) ------------------------------------------------------- */

void sc_slot_pack(uint8_t h[4], const sc_slot *f)
{
    h[0] = (uint8_t)((f->degree & 7u) | (f->accidental & 3u) << 3 |
                     (f->triad_explicit & 1u) << 5 | (f->seventh_auto & 1u) << 6);
    h[1] = (uint8_t)((f->triad & 7u) | (f->seventh & 7u) << 3);
    h[2] = f->tensions;
    h[3] = (uint8_t)(f->bass_iv & 15u);
}

void sc_slot_unpack(const uint8_t h[4], sc_slot *f)
{
    f->degree = sc_slot_degree(h);
    f->accidental = sc_slot_accidental(h);
    f->triad_explicit = sc_slot_triad_explicit(h);
    f->seventh_auto = sc_slot_seventh_auto(h);
    f->triad = sc_slot_triad(h);
    f->seventh = sc_slot_seventh(h);
    f->tensions = sc_slot_tensions(h);
    f->bass_iv = sc_slot_bass_iv(h);
}

bool sc_slot_valid(const uint8_t h[4])
{
    return sc_slot_degree(h) < 7 && sc_slot_accidental(h) < 3 &&
           sc_slot_triad(h) < SC_TRIAD_COUNT && sc_slot_seventh(h) < SC_SEV_COUNT &&
           sc_slot_bass_iv(h) < 12;
}

bool sc_chord_type_fields(int type, uint8_t *triad, uint8_t *seventh, uint8_t *tensions)
{
    if (type < 0 || type >= SC_CT_COUNT)
        return false;
    if (triad) *triad = CHORD_TYPE[type][0];
    if (seventh) *seventh = CHORD_TYPE[type][1];
    if (tensions) *tensions = CHORD_TYPE[type][2];
    return true;
}

bool sc_chord_type_in_v1(int type)
{
    return type >= 0 && type < SC_CT_COUNT && CHORD_TYPE[type][3] != 0;
}

bool sc_chord_type_offers_ninth(int type)
{
    return type >= 0 && type < SC_CT_COUNT && CHORD_TYPE[type][4] != 0;
}

/* ---- Diatonic resolution (4) ------------------------------------------------ */

int sc__mod12(int v)
{
    v %= 12;
    return v < 0 ? v + 12 : v;
}

int sc__stack_triad(int mode, int d)
{
    const uint8_t *s = sc__scale[mode];
    int third = sc__mod12((int)s[(d + 2) % 7] - (int)s[d]);
    int fifth = sc__mod12((int)s[(d + 4) % 7] - (int)s[d]);
    if (third == 4 && fifth == 7) return SC_TRIAD_MAJ;
    if (third == 3 && fifth == 7) return SC_TRIAD_MIN;
    if (third == 3 && fifth == 6) return SC_TRIAD_DIM;
    if (third == 4 && fifth == 8) return SC_TRIAD_AUG;
    return SC_TRIAD_MAJ;
}

int sc__stack_seventh_iv(int mode, int d)
{
    const uint8_t *s = sc__scale[mode];
    return sc__mod12((int)s[(d + 6) % 7] - (int)s[d]);
}

int sc__source_mode(int mode, int d, int acc)
{
    if (acc == 0)
        return mode;
    int want = sc__mod12((int)sc__scale[mode][d] + acc);
    int par = PARALLEL[mode];
    if ((int)sc__scale[par][d] == want)
        return par;
    /* Modes 0..5 always; modes 6..8 only when the song itself is in one of them. */
    int last = mode >= SC_MODES_BASE ? SC_MODE_COUNT : SC_MODES_BASE;
    for (int m = 0; m < last; ++m) {
        if (m == mode || m == par)
            continue;
        if ((int)sc__scale[m][d] == want)
            return m;
    }
    return -1;
}

int sc__legalize_seventh(int triad, int stacked_iv)
{
    /* A stacked 9 (dim7) on an explicit non-dim triad counts as b7 (4.4 amendment). */
    int s = stacked_iv == 11 ? SC_SEV_MAJ7 : SC_SEV_B7;
    switch (triad) {
    case SC_TRIAD_MAJ:
    case SC_TRIAD_SUS2:
    case SC_TRIAD_AUG:
        return s;
    case SC_TRIAD_POWER:
        return SC_SEV_NONE;
    default: /* min, dim, sus4 */
        return SC_SEV_B7;
    }
}

/* Auto seventh from a source mode (4.4 step 2 with the amendment): an auto triad
 * takes the stacked seventh as is; an explicit triad legalizes it. */
static int auto_seventh(int src, int d, int triad, bool triad_explicit)
{
    int s = sc__stack_seventh_iv(src, d);
    if (triad_explicit || triad == SC_TRIAD_POWER)
        return sc__legalize_seventh(triad, s);
    return s == 9 ? SC_SEV_DIM7 : s == 11 ? SC_SEV_MAJ7 : SC_SEV_B7;
}

void sc__chord_resolve(uint8_t key_root, uint8_t key_mode, const uint8_t h[4],
                       sc_resolved *r)
{
    memset(r, 0, sizeof *r);
    sc_slot f;
    sc_slot_unpack(h, &f);
    int inv = 0;
    int mode = key_mode;
    if (mode >= SC_MODE_COUNT) { mode = SC_MODE_MAJOR; inv = 1; }
    if (f.degree > 6)                { f.degree = 0; inv = 1; }
    if (f.accidental > 2)            { f.accidental = 0; inv = 1; }
    if (f.triad >= SC_TRIAD_COUNT)   { f.triad = SC_TRIAD_MAJ; inv = 1; }
    if (f.seventh >= SC_SEV_COUNT)   { f.seventh = SC_SEV_NONE; inv = 1; }
    if (f.bass_iv > 11)              { f.bass_iv = 0; inv = 1; }

    int d = f.degree;
    int acc = f.accidental == SC_ACC_FLAT ? -1 : f.accidental == SC_ACC_SHARP ? 1 : 0;
    r->key_root = (uint8_t)(key_root % 12);
    r->mode = (uint8_t)mode;
    r->degree = (uint8_t)d;
    r->acc = (int8_t)acc;
    r->triad_explicit = f.triad_explicit;
    r->seventh_auto = f.seventh_auto;
    r->invalid = (uint8_t)inv;
    r->root_pc = (uint8_t)sc__mod12((int)r->key_root + (int)sc__scale[mode][d] + acc);
    int src = sc__source_mode(mode, d, acc);
    r->source = (int8_t)src;

    /* Harmonic-V rule (4.5): natural minor and dorian only. */
    int hv = (mode == SC_MODE_MINOR || mode == SC_MODE_DORIAN) && d == 4 && acc == 0 &&
             !f.triad_explicit && f.seventh_auto;
    r->harmonic_v = (uint8_t)hv;

    int t;
    if (f.triad_explicit) t = f.triad;
    else if (hv)          t = SC_TRIAD_MAJ;
    else if (src >= 0)    t = sc__stack_triad(src, d);
    else                  t = SC_TRIAD_MAJ;

    int v;
    if (!f.seventh_auto) v = f.seventh;
    else if (hv)         v = SC_SEV_B7;
    else if (src >= 0)   v = auto_seventh(src, d, t, f.triad_explicit != 0);
    else                 v = t == SC_TRIAD_POWER ? SC_SEV_NONE : SC_SEV_B7;

    int ten = f.tensions;
    /* Canonical rules (section 2). */
    if (t == SC_TRIAD_POWER) { v = SC_SEV_NONE; ten = 0; }
    if (v == SC_SEV_DIM7 && t != SC_TRIAD_DIM) v = SC_SEV_SIX;
    if (v == SC_SEV_SIX && t == SC_TRIAD_DIM)  v = SC_SEV_DIM7;

    r->triad = (uint8_t)t;
    r->seventh = (uint8_t)v;
    r->tensions = (uint8_t)ten;
    r->bass_iv = f.bass_iv;
    /* The harmonic V counts as diatonic (6.8 rule 1), so it is not marked borrowed. */
    r->borrowed = (uint8_t)(acc != 0 || (t != sc__stack_triad(mode, d) && !hv));
}

/* ---- Frame, pass 1: tones, roles, family (7.1, 7.2) ------------------------- */

static void frame_pass1(const sc_resolved *r, sc_harmony_frame *f)
{
    uint8_t iv[12], role[12];
    int n = 0;
    uint16_t present = 0;
#define ADD_TONE(i_, r_) do { iv[n] = (uint8_t)(i_); role[n] = (uint8_t)(r_); \
                              present = (uint16_t)(present | 1u << (i_)); ++n; } while (0)
    int t = r->triad;
    ADD_TONE(0, SC_ROLE_ROOT);
    if (t != SC_TRIAD_POWER)
        ADD_TONE(sc__triad_third[t],
                 (t == SC_TRIAD_SUS2 || t == SC_TRIAD_SUS4) ? SC_ROLE_SUS : SC_ROLE_THIRD);
    if (!(r->tensions & SC_TEN_OMIT5)) {
        int fifth = sc__triad_fifth[t];
        ADD_TONE(fifth, fifth == 7 ? SC_ROLE_FIFTH : SC_ROLE_ALT_FIFTH);
    }
    if (r->seventh != SC_SEV_NONE)
        ADD_TONE(sc__seventh_iv[r->seventh],
                 r->seventh == SC_SEV_SIX ? SC_ROLE_SIXTH : SC_ROLE_SEVENTH);
    for (int b = 0; b < 7; ++b) {
        if (!(r->tensions & (1u << b)))
            continue;
        int ti = sc__tension_iv[b];
        if (present & (1u << ti))
            continue;
        ADD_TONE(ti, SC_ROLE_TENSION);
    }
#undef ADD_TONE
    if (n > SC_MAX_CHORD_NOTES) { /* drop the perfect fifth first, then the last tensions */
        for (int i = 0; i < n; ++i) {
            if (role[i] == SC_ROLE_FIFTH) {
                memmove(&iv[i], &iv[i + 1], (size_t)(n - i - 1));
                memmove(&role[i], &role[i + 1], (size_t)(n - i - 1));
                --n;
                break;
            }
        }
        if (n > SC_MAX_CHORD_NOTES)
            n = SC_MAX_CHORD_NOTES;
    }
    f->root_pc = r->root_pc;
    f->tone_count = (uint8_t)n;
    f->stated_mask = 0;
    for (int i = 0; i < n; ++i) {
        f->tone_iv[i] = iv[i];
        f->tone_role[i] = role[i];
        f->stated_mask = (uint16_t)(f->stated_mask | (1u << iv[i]));
    }

    int v = r->seventh, fam;
    switch (t) {
    case SC_TRIAD_MAJ:  fam = v == SC_SEV_B7 ? SC_FAM_DOM : SC_FAM_MAJ; break;
    case SC_TRIAD_MIN:  fam = v == SC_SEV_MAJ7 ? SC_FAM_MINMAJ : SC_FAM_MIN; break;
    case SC_TRIAD_DIM:  fam = v == SC_SEV_DIM7 ? SC_FAM_DIM7 : SC_FAM_HDIM; break;
    case SC_TRIAD_AUG:  fam = SC_FAM_AUG; break;
    case SC_TRIAD_SUS2: fam = SC_FAM_SUS2; break;
    case SC_TRIAD_SUS4: fam = SC_FAM_SUS4; break;
    default:            fam = SC_FAM_POWER; break;
    }
    f->family = (uint8_t)fam;
}

/* ---- Frame, pass 2: chord scale, avoid, availability, richness (7.2, 8, 9) -- */

static bool has_minor_third(const sc_harmony_frame *f)
{
    for (int i = 0; i < f->tone_count; ++i)
        if (f->tone_role[i] == SC_ROLE_THIRD && f->tone_iv[i] == 3)
            return true;
    return false;
}

static int overlap(int tmpl, int root, uint16_t key_mask)
{
    int c = 0;
    for (int k = 0; k < 7; ++k)
        if (key_mask & (1u << ((root + TEMPLATE[tmpl][k]) % 12)))
            ++c;
    return c;
}

static uint16_t template_mask(int tmpl)
{
    uint16_t m = 0;
    for (int k = 0; k < 7; ++k)
        m = (uint16_t)(m | (1u << TEMPLATE[tmpl][k]));
    return m;
}

/* Steps 1 and 2 of 8.1: containment, then the largest overlap in list order. */
static int pick_scale(const uint8_t *cands, int n, uint16_t chord_mask, int root,
                      uint16_t key_mask)
{
    int best = -1, best_ov = -1;
    for (int i = 0; i < n; ++i) {
        if ((template_mask(cands[i]) & chord_mask) != chord_mask)
            continue;
        int ov = overlap(cands[i], root, key_mask);
        if (ov > best_ov) {
            best = cands[i];
            best_ov = ov;
        }
    }
    return best >= 0 ? best : cands[0];
}

/* Copies a base list and, in harmonic or melodic minor, appends the extension set. */
static int build_candidates(uint8_t *out, const uint8_t *base, int n, int mode)
{
    int c = 0;
    for (int i = 0; i < n; ++i)
        out[c++] = base[i];
    if (mode == SC_MODE_HARMONIC_MINOR || mode == SC_MODE_MELODIC_MINOR) {
        for (int i = 0; i < (int)sizeof EXTENSION_SET; ++i) {
            bool seen = false;
            for (int j = 0; j < c; ++j)
                if (out[j] == EXTENSION_SET[i]) seen = true;
            if (!seen)
                out[c++] = EXTENSION_SET[i];
        }
    }
    return c;
}

/* Step map of 8.1 step 3, -1 = not mapped. */
static int tension_step(int iv, int triad, bool dim7)
{
    bool major_third = triad == SC_TRIAD_MAJ || triad == SC_TRIAD_AUG;
    switch (iv) {
    case 1: case 2: return 1;
    case 3:  return major_third ? 1 : 2;
    case 4:  return 2;
    case 5:  return 3;
    case 6:  return triad == SC_TRIAD_DIM ? 4 : 3;
    case 7:  return 4;
    case 8:  return triad == SC_TRIAD_AUG ? 4 : 5;
    case 9:  return dim7 ? 6 : 5;
    case 10: case 11: return 6;
    default: return -1;
    }
}

/* Tension classes as interval masks (8.4 N4). */
#define CLASS_9  0x000Eu /* 1, 2, 3 */
#define CLASS_11 0x0060u /* 5, 6 */
#define CLASS_13 0x0300u /* 8, 9 */

/* Richness ladder items (9.1, 9.3). */
enum { IT_7 = 1, IT_9, IT_9P, IT_9S, IT_9C, IT_13C, IT_X, IT_11, IT_S11, IT_13, IT_B13 };
static const uint8_t LADDER[SC_FAM_COUNT][SC_RICHNESS_LEVELS][3] = {
    /* MAJ */    { {0}, { IT_9P }, { IT_7 }, { IT_7, IT_9 }, { IT_7, IT_9, IT_X } },
    /* MIN */    { {0}, { IT_9S }, { IT_7 }, { IT_7, IT_9S }, { IT_7, IT_9S, IT_11 } },
    /* DOM */    { {0}, {0}, {0}, { IT_9C }, { IT_9C, IT_13C, IT_S11 } },
    /* HDIM */   { {0}, {0}, { IT_7 }, { IT_7, IT_11 }, { IT_7, IT_11, IT_B13 } },
    /* DIM7 */   { {0}, {0}, {0}, {0}, {0} },
    /* SUS4 */   { {0}, { IT_9 }, { IT_7 }, { IT_7, IT_9 }, { IT_7, IT_9, IT_13 } },
    /* SUS2 */   { {0}, {0}, { IT_13 }, { IT_13 }, { IT_13, IT_11 } },
    /* POWER */  { {0}, {0}, {0}, {0}, {0} },
    /* AUG */    { {0}, { IT_9 }, { IT_7 }, { IT_7, IT_9 }, { IT_7, IT_9, IT_S11 } },
    /* MINMAJ */ { {0}, { IT_9S }, { IT_7 }, { IT_7, IT_9S }, { IT_7, IT_9S, IT_11 } },
};

typedef struct item_ctx {
    const sc_harmony_frame *f;
    uint16_t scale_mask;
    uint16_t tension_mask; /* stated tones with the TENSION role */
    int seventh;
    int top_iv;           /* interval of the pinned top tone, -1 = free */
} item_ctx;

static bool n3_ok(const item_ctx *c, int n)
{
    return c->top_iv < 0 || sc__mod12(c->top_iv - n) != 1;
}

static bool scale_n3(const item_ctx *c, int n)
{
    return (c->scale_mask & (1u << n)) && n3_ok(c, n);
}

static uint16_t avail_bit(const item_ctx *c, int n)
{
    return (uint16_t)(c->f->avail_mask & (1u << n));
}

static uint16_t first_avail(const item_ctx *c, int a, int b)
{
    uint16_t m = avail_bit(c, a);
    return m ? m : avail_bit(c, b);
}

static uint16_t resolve_item(const item_ctx *c, int item)
{
    int fam = c->f->family;
    switch (item) {
    case IT_7:
        if (c->seventh != SC_SEV_NONE)
            return 0;
        switch (fam) {
        case SC_FAM_MAJ:
            return scale_n3(c, 11) ? (uint16_t)(1u << 11) : avail_bit(c, 9);
        case SC_FAM_MIN:
            if (scale_n3(c, 10)) return 1u << 10;
            if (scale_n3(c, 11)) return 1u << 11;  /* HMIN and MELM lack b7 */
            return avail_bit(c, 9);
        case SC_FAM_AUG:
            return scale_n3(c, 11) ? (uint16_t)(1u << 11) : 0;
        case SC_FAM_HDIM:
        case SC_FAM_SUS4:
            return scale_n3(c, 10) ? (uint16_t)(1u << 10) : 0;
        default:
            return 0;
        }
    case IT_9:   return avail_bit(c, 2);
    /* A stated 9-class or 11-class tension fills its item: no "else" choice (9.3). */
    case IT_9P:
        return (c->tension_mask & CLASS_9) ? 0 : avail_bit(c, c->top_iv == 0 ? 9 : 2);
    case IT_9S:  return (c->tension_mask & CLASS_9) ? 0 : first_avail(c, 2, 5);
    case IT_9C:  return (c->tension_mask & CLASS_9) ? 0 : first_avail(c, 2, 1);
    case IT_13C: return first_avail(c, 9, 8);
    case IT_X:   return (c->tension_mask & CLASS_11) ? 0 : first_avail(c, 6, 9);
    case IT_11:  return avail_bit(c, 5);
    case IT_S11: return avail_bit(c, 6);
    case IT_13:  return avail_bit(c, 9);
    case IT_B13: return avail_bit(c, 8);
    default:     return 0;
    }
}

static void frame_pass2(sc_harmony_frame *f, const sc_resolved *r,
                        const sc_harmony_frame *next, int top_tone)
{
    int root = f->root_pc;
    int fam = f->family;
    int t = r->triad, v = r->seventh;
    uint16_t key_mask = 0;
    for (int k = 0; k < 7; ++k)
        key_mask = (uint16_t)(key_mask | 1u << ((r->key_root + sc__scale[r->mode][k]) % 12));

    uint16_t chord_mask = 0, tension_mask = 0;
    for (int i = 0; i < f->tone_count; ++i) {
        if (f->tone_role[i] == SC_ROLE_TENSION)
            tension_mask = (uint16_t)(tension_mask | 1u << f->tone_iv[i]);
        else
            chord_mask = (uint16_t)(chord_mask | 1u << f->tone_iv[i]);
    }

    /* 1. Resolution of dominants and 2. the chord scale (8.1, 8.2). */
    uint8_t cand[MAX_CANDIDATES];
    int nc;
    int tmpl;
    f->resolve = SC_RES_NONE;
    if (fam == SC_FAM_DOM) {
        int nroot = next->root_pc;
        if (nroot == (root + 5) % 12) {
            bool minor = has_minor_third(next);
            tmpl = minor ? SC_PHD : SC_MIX;
            f->resolve = (uint8_t)(minor ? SC_RES_FIFTH_TO_MINOR : SC_RES_FIFTH_TO_MAJOR);
        } else if (nroot == (root + 11) % 12) {
            tmpl = SC_LDOM;
            f->resolve = SC_RES_SEMITONE_DOWN;
        } else {
            static const uint8_t dom[] = { SC_MIX, SC_LDOM, SC_PHD };
            nc = build_candidates(cand, dom, 3, r->mode);
            tmpl = pick_scale(cand, nc, chord_mask, root, key_mask);
            f->resolve = SC_RES_OTHER;
        }
    } else {
        static const uint8_t maj_triad[] = { SC_ION, SC_LYD, SC_MIX, SC_PHD };
        static const uint8_t maj7[] = { SC_ION, SC_LYD };
        static const uint8_t min_triad[] = { SC_DOR, SC_AEO, SC_PHR };
        static const uint8_t min6[] = { SC_DOR, SC_MELM };
        static const uint8_t hdim[] = { SC_LOC, SC_LOC2 };
        static const uint8_t dim7[] = { SC_DIMH };
        static const uint8_t sus4[] = { SC_MIX, SC_ION, SC_DOR, SC_AEO, SC_PHR };
        static const uint8_t sus2[] = { SC_ION, SC_MIX, SC_DOR, SC_AEO, SC_LYD };
        static const uint8_t power[] = { SC_ION, SC_MIX, SC_DOR, SC_AEO, SC_PHR };
        static const uint8_t aug[] = { SC_LYDAUG };
        static const uint8_t minmaj[] = { SC_MELM, SC_HMIN };
        const uint8_t *c;
        int n;
        bool new_minor = r->mode == SC_MODE_HARMONIC_MINOR || r->mode == SC_MODE_MELODIC_MINOR;
        switch (fam) {
        case SC_FAM_MAJ:
            if (v == SC_SEV_MAJ7) { c = maj7; n = 2; } else { c = maj_triad; n = 4; }
            break;
        case SC_FAM_MIN:
            if (v == SC_SEV_SIX) { c = min6; n = 2; } else { c = min_triad; n = 3; }
            break;
        case SC_FAM_HDIM:   c = hdim; n = 2; break;
        case SC_FAM_DIM7:   c = dim7; n = 1; break;
        case SC_FAM_SUS4:   c = sus4; n = 5; break;
        case SC_FAM_SUS2:   c = sus2; n = 5; break;
        case SC_FAM_AUG:    c = aug; n = 1; break;
        case SC_FAM_MINMAJ: c = minmaj; n = new_minor ? 2 : 1; break;
        default:            c = power; n = 5; break;
        }
        nc = build_candidates(cand, c, n, r->mode);
        tmpl = pick_scale(cand, nc, chord_mask, root, key_mask);
    }
    for (int k = 0; k < 7; ++k)
        f->scale_iv[k] = TEMPLATE[tmpl][k];

    /* Step 3 of 8.1: tones the scale lacks replace their step. Chord tones first (they
     * are only missing after the fallback in step 1), then tensions, then the bass. */
    {
        bool is_dim7 = fam == SC_FAM_DIM7;
        uint8_t want[SC_MAX_CHORD_NOTES + 1];
        int nw = 0;
        for (int i = 0; i < f->tone_count; ++i)
            if (f->tone_role[i] != SC_ROLE_TENSION)
                want[nw++] = f->tone_iv[i];
        for (int i = 0; i < f->tone_count; ++i)
            if (f->tone_role[i] == SC_ROLE_TENSION)
                want[nw++] = f->tone_iv[i];
        if (r->bass_iv != 0 && !(f->stated_mask & (1u << r->bass_iv)))
            want[nw++] = r->bass_iv;
        for (int i = 0; i < nw; ++i) {
            uint16_t sm = 0;
            for (int k = 0; k < 7; ++k)
                sm = (uint16_t)(sm | 1u << f->scale_iv[k]);
            if (sm & (1u << want[i]))
                continue;
            int step = tension_step(want[i], t, is_dim7);
            if (step < 1)
                continue;
            if (f->stated_mask & (1u << f->scale_iv[step]))
                continue;
            f->scale_iv[step] = want[i];
        }
    }

    /* 3. Avoid steps (8.3). */
    bool sus = fam == SC_FAM_SUS4 || fam == SC_FAM_SUS2;
    f->avoid_steps = 0;
    uint16_t scale_mask = 0, avoid_mask = 0;
    for (int k = 0; k < 7; ++k) {
        int iv = f->scale_iv[k];
        scale_mask = (uint16_t)(scale_mask | 1u << iv);
        if (k == 0 || (f->stated_mask & (1u << iv)))
            continue;
        bool avoid;
        if (fam == SC_FAM_DOM && (iv == 1 || iv == 8))
            avoid = false;
        else if (sus && (iv == 3 || iv == 4))
            avoid = true;
        else
            avoid = (chord_mask & (1u << sc__mod12(iv - 1))) != 0;
        if (avoid) {
            f->avoid_steps = (uint8_t)(f->avoid_steps | 1u << k);
            avoid_mask = (uint16_t)(avoid_mask | 1u << iv);
        }
    }

    /* 4. Available tensions (8.4). */
    bool no_add = fam == SC_FAM_POWER || fam == SC_FAM_DIM7;
    int top_iv = (top_tone >= 0 && top_tone < f->tone_count) ? f->tone_iv[top_tone] : -1;
    f->avail_mask = 0;
    if (!no_add) {
        static const uint8_t cands[] = { 1, 2, 3, 5, 6, 8, 9 };
        for (int i = 0; i < 7; ++i) {
            int n = cands[i];
            uint16_t bit = (uint16_t)(1u << n);
            if (!(scale_mask & bit) || (avoid_mask & bit) || (f->stated_mask & bit))
                continue;
            if (n == 5 && (f->stated_mask & (1u << 4)))                   /* N1 */
                continue;
            if ((n == 1 || n == 3) && fam != SC_FAM_DOM)                  /* N2 */
                continue;
            if (top_iv >= 0 && sc__mod12(top_iv - n) == 1)                /* N3 */
                continue;
            uint16_t cls = n <= 3 ? CLASS_9 : n <= 6 ? CLASS_11 : CLASS_13; /* N4 */
            if (tension_mask & cls)
                continue;
            f->avail_mask = (uint16_t)(f->avail_mask | bit);
        }
    }

    /* 5. Stated rung and add masks (9.2). Only tones with the TENSION role count, so a
     * bit that repeats a chord tone does not. Level 0 never adds anything. */
    int k;
    if (v != SC_SEV_NONE && (tension_mask & (CLASS_11 | CLASS_13)))
        k = 4;
    else
        k = (v != SC_SEV_NONE ? 2 : 0) + (tension_mask ? 1 : 0);
    f->stated_rung = (uint8_t)k;
    item_ctx ic;
    ic.f = f;
    ic.scale_mask = scale_mask;
    ic.tension_mask = tension_mask;
    ic.seventh = v;
    ic.top_iv = top_iv;
    f->add_mask[0] = 0;
    for (int rr = 1; rr < SC_RICHNESS_LEVELS; ++rr) {
        int e = rr > k ? rr : k;
        uint16_t m = 0;
        for (int i = 0; i < 3; ++i)
            if (LADDER[fam][e][i])
                m = (uint16_t)(m | resolve_item(&ic, LADDER[fam][e][i]));
        f->add_mask[rr] = (uint16_t)(m & ~f->stated_mask);
    }

    /* 6. Bass. */
    f->bass_iv = r->bass_iv;
    f->bass_pc = (uint8_t)((root + r->bass_iv) % 12);

    /* 7. Flags and the lead mask. */
    unsigned fl = 0;
    if (r->tensions & SC_TEN_OMIT5) fl |= SC_HF_OMIT5;
    if (t == SC_TRIAD_SUS2 || t == SC_TRIAD_SUS4 || t == SC_TRIAD_POWER) fl |= SC_HF_NO_THIRD;
    if (t == SC_TRIAD_DIM || t == SC_TRIAD_AUG) fl |= SC_HF_FIFTH_ALTERED;
    /* The triad's own fifth is a chord tone even when it is off the tone list (7.2). */
    if (!(f->stated_mask & (1u << r->bass_iv)) && r->bass_iv != sc__triad_fifth[t])
        fl |= SC_HF_BASS_NONCHORD;
    if (no_add) fl |= SC_HF_NO_ADD;
    if (r->harmonic_v) fl |= SC_HF_HARMONIC_V;
    if (r->borrowed) fl |= SC_HF_BORROWED;
    if (r->invalid) fl |= SC_HF_INVALID;
    f->flags = (uint8_t)fl;
    f->lead_mask = (uint16_t)((scale_mask & ~avoid_mask) | f->stated_mask);
}

/* ---- Compile ---------------------------------------------------------------- */

void sc_harmony_compile_one(uint8_t key_root, uint8_t key_mode, const sc_chord *c,
                            const sc_chord *next, sc_harmony_frame *out)
{
    sc_resolved r, rn;
    sc_harmony_frame nf;
    memset(out, 0, sizeof *out);
    sc__chord_resolve(key_root, key_mode, c->h, &r);
    frame_pass1(&r, out);
    if (next) {
        memset(&nf, 0, sizeof nf);
        sc__chord_resolve(key_root, key_mode, next->h, &rn);
        frame_pass1(&rn, &nf);
    } else {
        nf = *out;
    }
    frame_pass2(out, &r, &nf, c->top_tone);
}

uint32_t sc__song_frames_sig(const sc_song *s)
{
    /* FNV-1a over everything the frames depend on. */
    uint32_t hsh = 2166136261u;
#define MIX(b_) (hsh = (hsh ^ (uint32_t)(uint8_t)(b_)) * 16777619u)
    MIX(s->key_root);
    MIX(s->key_mode);
    MIX(s->chord_count);
    int n = sc__song_chord_count(s);
    for (int i = 0; i < n; ++i) {
        const sc_chord *c = &s->chords[i];
        MIX(c->h[0]); MIX(c->h[1]); MIX(c->h[2]); MIX(c->h[3]);
        MIX(c->top_tone);
    }
#undef MIX
    return hsh;
}

void sc_song_compile(sc_song *s)
{
    sc_resolved res[SC_MAX_CHORDS];
    int n = sc__song_chord_count(s);
    memset(s->frames, 0, sizeof s->frames);
    for (int i = 0; i < n; ++i) {
        sc__chord_resolve(s->key_root, s->key_mode, s->chords[i].h, &res[i]);
        frame_pass1(&res[i], &s->frames[i]);
    }
    for (int i = 0; i < n; ++i)
        frame_pass2(&s->frames[i], &res[i], &s->frames[(i + 1) % n], s->chords[i].top_tone);
    s->frames_sig = sc__song_frames_sig(s);
}

void sc__song_compile_same(sc_song *s)
{
    const int n = sc__song_chord_count(s);
    memset(s->frames, 0, sizeof s->frames);
    if (n > 0)
        sc_harmony_compile_one(s->key_root, s->key_mode, &s->chords[0], NULL, &s->frames[0]);
    for (int i = 1; i < n; ++i)
        memcpy(&s->frames[i], &s->frames[0], sizeof s->frames[0]);
    s->frames_sig = sc__song_frames_sig(s);
}

/* ---- Borrow action (5.2) ---------------------------------------------------- */

bool sc_slot_borrow(uint8_t h[4], uint8_t key_mode)
{
    int mode = key_mode < SC_MODE_COUNT ? key_mode : SC_MODE_MAJOR;
    int par = PARALLEL[mode];
    sc_slot f;
    sc_slot_unpack(h, &f);
    int d = f.degree > 6 ? 0 : f.degree;
    int acc = sc__mod12((int)sc__scale[par][d] - (int)sc__scale[mode][d]);
    int res_acc, res_tex, res_triad;
    if (acc == 0) {
        int pt = sc__stack_triad(par, d);
        if (pt == sc__stack_triad(mode, d))
            return false; /* "same" */
        res_acc = SC_ACC_NATURAL; res_tex = 1; res_triad = pt;
    } else {
        res_acc = acc == 1 ? SC_ACC_SHARP : SC_ACC_FLAT; /* 11 = -1 */
        res_tex = 0; res_triad = 0;
    }
    if (f.degree == d && f.accidental == res_acc && f.triad_explicit == res_tex &&
        (!res_tex || f.triad == res_triad)) {
        f.accidental = SC_ACC_NATURAL; /* already borrowed: restore the diatonic chord */
        f.triad_explicit = 0;
        f.triad = 0;
    } else {
        f.degree = (uint8_t)d;
        f.accidental = (uint8_t)res_acc;
        f.triad_explicit = (uint8_t)res_tex;
        f.triad = (uint8_t)res_triad;
    }
    sc_slot_pack(h, &f);
    return true;
}

/* ---- Migration (12) --------------------------------------------------------- */

void sc_slot_from_legacy(uint8_t h[4], uint8_t key_root, uint8_t root, uint8_t quality,
                         uint8_t extension)
{
    static const uint8_t REL_DEG[12] = { 0, 1, 1, 2, 2, 3, 3, 4, 5, 5, 6, 6 };
    static const uint8_t REL_ACC[12] = { 0, SC_ACC_FLAT, 0, SC_ACC_FLAT, 0, 0, SC_ACC_SHARP,
                                         0, SC_ACC_FLAT, 0, SC_ACC_FLAT, 0 };
    static const uint8_t Q_TRIAD[4] = { SC_TRIAD_MAJ, SC_TRIAD_MIN, SC_TRIAD_SUS4,
                                        SC_TRIAD_DIM };
    int rel = sc__mod12((int)root - (int)key_root);
    sc_slot f;
    memset(&f, 0, sizeof f);
    f.degree = REL_DEG[rel];
    f.accidental = REL_ACC[rel];
    int t = Q_TRIAD[quality < 4 ? quality : 0];

    int acc = f.accidental == SC_ACC_FLAT ? -1 : f.accidental == SC_ACC_SHARP ? 1 : 0;
    int src = sc__source_mode(SC_MODE_MAJOR, f.degree, acc);
    int auto_t = src >= 0 ? sc__stack_triad(src, f.degree) : SC_TRIAD_MAJ;
    if (t != auto_t) {
        f.triad_explicit = 1;
        f.triad = (uint8_t)t;
    }
    if (extension == SC_EXT_ADD9)
        f.tensions = SC_TEN_9;
    if (extension == SC_EXT_7) {
        int l = t == SC_TRIAD_DIM ? SC_SEV_DIM7 : SC_SEV_B7;
        int auto_v = src >= 0 ? auto_seventh(src, f.degree, t, f.triad_explicit != 0)
                              : (t == SC_TRIAD_POWER ? SC_SEV_NONE : SC_SEV_B7);
        if (auto_v == l)
            f.seventh_auto = 1;
        else
            f.seventh = (uint8_t)l;
    }
    sc_slot_pack(h, &f);
}
