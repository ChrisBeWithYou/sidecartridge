/* Band voicings: block, voice-led, keys, pad and comp step targets. */
#include "band_voicing.h"

#include "band_tables.h"
#include "band_theory.h"

#include <stddef.h>

#define BLOCK_LO 52 /* a block has its tonic in the octave from here up */
#define BLOCK_HI 84
#define LEAD_LO     50 /* band for the led upper voices */
#define LEAD_HI     76
#define LEAD_CENTER 55
#define LEAD_SPAN   14 /* widest upper structure one hand holds */
#define LEAD_VOICES 4
#define LEAD_REPAIRS 12

const sc_band_template sc_band_templates[SC_BAND_VT_COUNT] = {
    /* lo  hi gap ctr top  n dbl  lead */
    {  36, 48, 10, 55, 74, 4, 0, 36, 48 }, /* spread */
    {  48, 59, 10, 55, 74, 4, 0, 48, 55 }, /* spread, lifted */
    {  40, 52,  4, 50, 74, 4, 1,  0,  0 }, /* triad */
    {  43, 55,  4, 50, 74, 4, 1,  0,  0 }, /* triad, lifted */
    {  23, 40, 14, 55, 74, 4, 0, 23, 40 }, /* low */
};

/* Lexicographic order: on equal motion the first row wins. */
static const uint8_t k_perm[24][LEAD_VOICES] = {
    {0,1,2,3}, {0,1,3,2}, {0,2,1,3}, {0,2,3,1}, {0,3,1,2}, {0,3,2,1},
    {1,0,2,3}, {1,0,3,2}, {1,2,0,3}, {1,2,3,0}, {1,3,0,2}, {1,3,2,0},
    {2,0,1,3}, {2,0,3,1}, {2,1,0,3}, {2,1,3,0}, {2,3,0,1}, {2,3,1,0},
    {3,0,1,2}, {3,0,2,1}, {3,1,0,2}, {3,1,2,0}, {3,2,0,1}, {3,2,1,0},
};

static int mod12(int x)
{
    const int m = x % 12;
    return m < 0 ? m + 12 : m;
}

static int iabs(int x) { return x < 0 ? -x : x; }

int sc_band_pc_at_or_above(int pc, int floor) { return floor + mod12(pc - floor); }

static bool has_note(const int *a, int n, int m)
{
    for (int i = 0; i < n; ++i)
        if (a[i] == m) return true;
    return false;
}

static void sort_notes(int *a, int n)
{
    for (int i = 1; i < n; ++i) {
        const int x = a[i];
        int j = i;
        for (; j > 0 && a[j - 1] > x; --j) a[j] = a[j - 1];
        a[j] = x;
    }
}

/* Sorts `a` and stores it. Callers never hold more than SC_MAX_CHORD_NOTES notes. */
static void store(sc_band_voicing *out, int *a, int n)
{
    sort_notes(a, n);
    out->count = (uint8_t)n;
    for (int i = 0; i < SC_MAX_CHORD_NOTES; ++i)
        out->midi[i] = i < n ? (uint8_t)a[i] : 0;
}

/* Bit k set: the chord has a tone k semitones above the root. */
static unsigned interval_mask(const uint8_t *iv, int n)
{
    unsigned mask = 0;
    for (int i = 0; i < n; ++i) mask |= 1u << (iv[i] % 12);
    return mask;
}

/* Guide tones as intervals, -1 if absent. A minor 7th wins over a major one. */
static int third_of(unsigned mask)
{
    return (mask & (1u << 4)) ? 4 : (mask & (1u << 3)) ? 3 : -1;
}

static int seventh_of(unsigned mask)
{
    return (mask & (1u << 10)) ? 10 : (mask & (1u << 11)) ? 11 : -1;
}

/* Tones to voice: mandatory ones in stated order, then the rest by rank up to
 * `max_voices`. Both passes are stable. Returns the count. */
static int select_tones(const sc_band_tone *tone, int n, int max_voices,
                        sc_band_tone keep[SC_BAND_MAX_TONES])
{
    int count = 0;
    for (int i = 0; i < n; ++i)
        if (tone[i].rank <= SC_BAND_RANK_MANDATORY) keep[count++] = tone[i];
    for (int rank = SC_BAND_RANK_MANDATORY + 1; rank < 7; ++rank)
        for (int i = 0; i < n && count < max_voices; ++i)
            if (tone[i].rank == rank) keep[count++] = tone[i];
    return count;
}

void sc_band_voice_chord(int root_pc, const uint8_t *iv, int n,
                         const sc_band_template *t, sc_band_voicing *out)
{
    int max_voices = t->max_voices;
    if (max_voices < 1) max_voices = 1;
    if (max_voices > SC_MAX_CHORD_NOTES - 1) max_voices = SC_MAX_CHORD_NOTES - 1;

    sc_band_tone tone[SC_BAND_MAX_TONES], keep[SC_BAND_MAX_TONES], upper[SC_BAND_MAX_TONES];
    const int tones = sc_band_classify_tones(root_pc, iv, n, tone);
    const int kept = select_tones(tone, tones, max_voices, keep);

    /* Upper voices in stacking order (stable), colour tones last. */
    int uppers = 0;
    for (int i = 0; i < kept; ++i) {
        if (keep[i].kind == SC_BAND_TONE_ROOT) continue;
        const int order = sc_band_tone_order(keep[i].kind);
        int j = uppers++;
        for (; j > 0 && sc_band_tone_order(upper[j - 1].kind) > order; --j)
            upper[j] = upper[j - 1];
        upper[j] = keep[i];
    }

    int note[SC_MAX_CHORD_NOTES];
    int count = 0;
    int bass = sc_band_pc_at_or_above(root_pc, t->bass_lo);
    while (bass > t->bass_hi) bass -= 12;
    note[count++] = bass;

    /* The first upper voice sits near the centre but outside the bass gap; each next
     * one takes the lowest octave that leaves a gap, wider in the low register. */
    int cursor = bass + t->bass_gap;
    for (int i = 0; i < uppers && count < SC_MAX_CHORD_NOTES; ++i) {
        int m = sc_band_pc_at_or_above(upper[i].pc, cursor);
        if (i == 0) {
            const int near_center = sc_band_pc_at_or_above(upper[i].pc, t->center - 6);
            if (near_center > m) m = near_center;
        }
        if (m > t->upper_hi) m -= 12;
        if (!has_note(note, count, m)) note[count++] = m;
        cursor = m + (m < 67 ? 3 : 2);
    }

    if (t->double_root && count <= max_voices) {
        int top = note[0];
        for (int i = 1; i < count; ++i)
            if (note[i] > top) top = note[i];
        const int m = sc_band_pc_at_or_above(root_pc, top + 1);
        if (m <= t->upper_hi + 6) note[count++] = m;
    }
    store(out, note, count);
}

/* Octave of `pc` nearest `v`; six semitones either way goes up. */
static int nearest(int pc, int v)
{
    const int up = mod12(pc - v);
    return v + (up > 6 ? up - 12 : up);
}

void sc_band_voice_lead(int root_pc, const uint8_t *iv, int n, sc_band_template_id tid,
                        const sc_band_voicing *prev, sc_band_voicing *out)
{
    const sc_band_template *t = &sc_band_templates[tid];
    sc_band_voicing fresh;
    sc_band_voice_chord(root_pc, iv, n, t, &fresh);
    if (!prev || prev->count < 2 || fresh.count < 2 || t->lead_hi == 0) {
        *out = fresh;
        return;
    }

    /* The bass keeps the root, in the octave nearest the last bass. */
    int bass = -1;
    for (int m = sc_band_pc_at_or_above(root_pc, t->lead_lo); m <= t->lead_hi; m += 12)
        if (bass < 0 || iabs(m - prev->midi[0]) < iabs(bass - prev->midi[0])) bass = m;
    if (bass < 0) bass = fresh.midi[0]; /* the lifted window is under an octave wide */

    /* Same tones as the block voicing; only their placement changes. */
    int target[LEAD_VOICES];
    int targets = 0;
    for (int i = 1; i < fresh.count && targets < LEAD_VOICES; ++i) {
        const int pc = fresh.midi[i] % 12;
        if (!has_note(target, targets, pc)) target[targets++] = pc;
    }

    const int prev_uppers = prev->count - 1;
    const int pairs = targets < prev_uppers ? targets : prev_uppers;
    int best = 0, best_cost = -1;
    for (int p = 0; p < 24; ++p) {
        bool valid = true; /* rows that permute only the first `targets` entries */
        for (int v = 0; v < targets; ++v)
            if (k_perm[p][v] >= targets) valid = false;
        if (!valid) continue;
        int cost = 0;
        for (int v = 0; v < pairs; ++v) {
            const int from = prev->midi[v + 1];
            cost += iabs(nearest(target[k_perm[p][v]], from) - from);
        }
        if (best_cost < 0 || cost < best_cost) {
            best = p;
            best_cost = cost;
        }
    }

    /* Targets without a previous voice start near the centre. */
    int note[SC_MAX_CHORD_NOTES];
    int count = 0;
    for (int v = 0; v < targets; ++v) {
        const int pc = target[k_perm[best][v]];
        int m = v < pairs ? nearest(pc, prev->midi[v + 1])
                          : sc_band_pc_at_or_above(pc, LEAD_CENTER - 6);
        if (m < LEAD_LO) m = sc_band_pc_at_or_above(pc, LEAD_LO);
        while (m > LEAD_HI) m -= 12;
        if (!has_note(note, count, m)) note[count++] = m;
    }
    sort_notes(note, count);

    /* No interval under a minor 3rd with its upper note below 55: lift that note an
     * octave, or drop it if there is no room. */
    for (int i = 1, repairs = 0; i < count && repairs < LEAD_REPAIRS;) {
        if (note[i] - note[i - 1] >= 3 || note[i] >= 55) {
            ++i;
            continue;
        }
        if (note[i] + 12 <= LEAD_HI && !has_note(note, count, note[i] + 12)) {
            note[i] += 12;
        } else {
            for (int j = i + 1; j < count; ++j) note[j - 1] = note[j];
            --count;
        }
        sort_notes(note, count);
        i = 1;
        ++repairs;
    }

    if (count < 2 || note[count - 1] - note[0] > LEAD_SPAN) {
        *out = fresh;
        return;
    }
    note[count++] = bass;
    store(out, note, count);
}

void sc_band_voice_keys(int root_pc, const uint8_t *iv, int n, int bar,
                        sc_band_voicing *out)
{
    const unsigned mask = interval_mask(iv, n);
    const int third = third_of(mask), seventh = seventh_of(mask);
    if (third < 0 || seventh < 0) {
        sc_band_voice_chord(root_pc, iv, n, &sc_band_templates[SC_BAND_VT_SPREAD_LIFT], out);
        return;
    }
    const int fifth = (mask & (1u << 6)) ? 6 : (mask & (1u << 8)) ? 8 : 7;
    const int ninth = (mask & (1u << 1)) ? 1 : 2;
    const int form_a[4] = { third, fifth, seventh, ninth };
    const int form_b[4] = { seventh, ninth, third, fifth };
    const int *form = (bar & 1) ? form_b : form_a;

    int note[SC_MAX_CHORD_NOTES];
    int cursor = 50;
    for (int i = 0; i < 4; ++i) {
        note[i] = sc_band_pc_at_or_above(root_pc + form[i], cursor);
        cursor = note[i] + 2;
    }
    store(out, note, 4);
}

void sc_band_voice_block(int root_pc, int tonic_pc, const uint8_t *iv, int n, sc_band_voicing *out)
{
    int note[SC_MAX_CHORD_NOTES];
    int count = 0;
    int root = nearest(root_pc, sc_band_pc_at_or_above(tonic_pc, BLOCK_LO)), top = root;
    note[count++] = root;
    for (int i = 0; i < n && count < SC_MAX_CHORD_NOTES; ++i)
        if (!has_note(note, count, root + iv[i])) {
            note[count++] = root + iv[i];
            top = root + iv[i] > top ? root + iv[i] : top;
        }
    for (int i = 0; top > BLOCK_HI && i < count; ++i)
        note[i] -= 12;
    store(out, note, count);
}

void sc_band_voice_pad(int root_pc, const uint8_t *iv, int n, const sc_band_voicing *comp,
                       sc_band_voicing *out)
{
    const unsigned mask = interval_mask(iv, n);
    const int third = third_of(mask), seventh = seventh_of(mask);
    int deg[3];
    int degs = 0;
    if (third >= 0) deg[degs++] = third;
    if (seventh >= 0) deg[degs++] = seventh;
    if (mask & (1u << 2)) deg[degs++] = 2;
    else if (mask & (1u << 9)) deg[degs++] = 9;
    else if (mask & (1u << 7)) deg[degs++] = 7;
    if (degs == 0) deg[degs++] = 0;

    const int comp_count = comp ? comp->count : 0;
    int lo = comp_count ? comp->midi[comp_count - 1] + 1 : 65;
    if (lo < 62) lo = 62;
    if (lo > 76) lo = 76;

    int note[SC_MAX_CHORD_NOTES];
    int count = 0, cursor = lo;
    for (int i = 0; i < degs; ++i) {
        int m = sc_band_pc_at_or_above(root_pc + deg[i], cursor);
        if (m > lo + 22) m -= 12;
        bool taken = has_note(note, count, m);
        for (int j = 0; j < comp_count; ++j)
            if (comp->midi[j] == m) taken = true;
        if (!taken) note[count++] = m;
        cursor = m + 2;
    }
    store(out, note, count);
}

void sc_band_comp_target(uint8_t target, const sc_band_voicing *voicing, int root_pc,
                         const uint8_t *iv, int n, bool lift, sc_band_voicing *out)
{
    int note[SC_MAX_CHORD_NOTES];
    int count = 0;
    switch (target) {
    case SC_BAND_T_CHORD:
    case SC_BAND_T_ARP: /* the caller makes one note of it */
        *out = *voicing;
        return;
    case SC_BAND_T_TOP:
        if (voicing->count) note[count++] = voicing->midi[voicing->count - 1];
        break;
    case SC_BAND_T_PEDAL:
        note[count++] = sc_band_pc_at_or_above(root_pc, lift ? 52 : 40);
        break;
    case SC_BAND_T_ROOT5:
        note[0] = sc_band_pc_at_or_above(root_pc, 40);
        note[1] = note[0] + 7;
        count = 2;
        break;
    case SC_BAND_T_SHELL: {
        const unsigned mask = interval_mask(iv, n);
        const int third = third_of(mask), seventh = seventh_of(mask);
        if (third < 0 || seventh < 0) {
            *out = *voicing;
            return;
        }
        const int shell[3] = { third, seventh, 2 };
        int cursor = 58;
        for (; count < 3; ++count) {
            int m = sc_band_pc_at_or_above(root_pc + shell[count], cursor);
            if (m > 72) m -= 12;
            note[count] = m;
            cursor = m + 2;
        }
        break;
    }
    case SC_BAND_T_LOW: /* picking: one note of the chord as it is voiced */
        if (voicing->count) note[count++] = voicing->midi[0];
        break;
    case SC_BAND_T_MID:
        if (voicing->count) note[count++] = voicing->midi[voicing->count / 2];
        break;
    default:
        break;
    }
    store(out, note, count);
}
