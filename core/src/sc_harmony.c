/* Harmony bus, milestone 1 placeholder: close voicings with nearest movement,
 * root and fifth bass, straight-8th arp one octave above the chord voicing.
 * Chord tones come from the compiled harmony frames (stated tones only). */
#include "sc_harmony.h"

#include <string.h>

#define VOICE_LO   55
#define VOICE_HI   72
#define VOICE_MID  63
#define VOICE_SLACK 7    /* a pinned top note may push the voicing this far out */
#define OUT_PENALTY 1000L
#define BASS_LO    28
#define BASS_HI    43
#define BAR_TICKS  (SC_PPQ * 4)
#define HALF_TICKS (SC_PPQ * 2)
#define ARP_TICKS  (SC_PPQ / 2)
#define MAX_CAND   64

typedef struct cand {
    uint8_t n[SC_MAX_CHORD_NOTES];
} cand;

static int iabs(int v) { return v < 0 ? -v : v; }

/* All close-position voicings of the chord inside the range widened by
 * VOICE_SLACK; voicings leaving [VOICE_LO, VOICE_HI] are penalised when chosen. */
static int build_candidates(const sc_harmony_frame *f, cand *out, int *count_out)
{
    int n = f->tone_count > SC_MAX_CHORD_NOTES ? SC_MAX_CHORD_NOTES : f->tone_count;
    int root = f->root_pc % 12;

    /* Sort the intervals ascending so a rotation gives a close stack. */
    uint8_t s[SC_MAX_CHORD_NOTES];
    memcpy(s, f->tone_iv, sizeof s);
    for (int i = 1; i < n; ++i)
        for (int j = i; j > 0 && s[j - 1] > s[j]; --j) {
            uint8_t t = s[j]; s[j] = s[j - 1]; s[j - 1] = t;
        }

    int count = 0;
    for (int r = 0; r < n; ++r) {
        int bottom_pc = (root + s[r]) % 12;
        for (int b = VOICE_LO - VOICE_SLACK; b <= VOICE_HI; ++b) {
            if (b % 12 != bottom_pc)
                continue;
            cand cd;
            int prev = b;
            cd.n[0] = (uint8_t)b;
            for (int k = 1; k < n; ++k) {
                int pc = (root + s[(r + k) % n]) % 12;
                int p = prev + 1;
                while (p % 12 != pc)
                    ++p;
                cd.n[k] = (uint8_t)p;
                prev = p;
            }
            if (prev <= VOICE_HI + VOICE_SLACK && count < MAX_CAND)
                out[count++] = cd;
        }
    }
    *count_out = n;
    return count;
}

static int move_cost(const uint8_t *a, int na, const uint8_t *b, int nb)
{
    int cost = 0;
    if (na == nb) {
        for (int i = 0; i < na; ++i)
            cost += iabs((int)a[i] - (int)b[i]);
        return cost;
    }
    for (int i = 0; i < nb; ++i) {
        int best = 127;
        for (int j = 0; j < na; ++j)
            if (iabs((int)a[j] - (int)b[i]) < best)
                best = iabs((int)a[j] - (int)b[i]);
        cost += best;
    }
    for (int j = 0; j < na; ++j) {
        int best = 127;
        for (int i = 0; i < nb; ++i)
            if (iabs((int)a[j] - (int)b[i]) < best)
                best = iabs((int)a[j] - (int)b[i]);
        cost += best;
    }
    return cost;
}

static void voice_chord(const sc_chord *c, const sc_harmony_frame *f, const uint8_t *prev,
                        int prev_n, uint8_t *out, uint8_t *out_n)
{
    cand cands[MAX_CAND];
    int n = 0;
    int count = build_candidates(f, cands, &n);

    /* Pinned top note: keep only candidates with that pitch class on top, and
     * prefer the requested octave when one of them reaches it. */
    bool pin_pc = false, pin_oct = false;
    int top_pc = 0, top_note = -1;
    if (c->top_tone >= 0 && c->top_tone < n) {
        top_pc = (f->root_pc + f->tone_iv[(int)c->top_tone]) % 12;
        for (int i = 0; i < count; ++i)
            if (cands[i].n[n - 1] % 12 == top_pc)
                pin_pc = true;
        top_note = (c->top_octave + 1) * 12 + top_pc;
        for (int i = 0; i < count && pin_pc; ++i)
            if (cands[i].n[n - 1] == top_note)
                pin_oct = true;
    }

    int best = -1;
    long best_cost = 0;
    for (int i = 0; i < count; ++i) {
        const uint8_t *v = cands[i].n;
        if (pin_pc && v[n - 1] % 12 != top_pc)
            continue;
        if (pin_oct && v[n - 1] != top_note)
            continue;
        int sum = 0;
        for (int k = 0; k < n; ++k)
            sum += v[k];
        long cost = iabs(sum - VOICE_MID * n);
        if (v[0] < VOICE_LO)
            cost += OUT_PENALTY * (VOICE_LO - v[0]);
        if (v[n - 1] > VOICE_HI)
            cost += OUT_PENALTY * (v[n - 1] - VOICE_HI);
        if (prev_n > 0)
            cost += 4L * n * move_cost(prev, prev_n, v, n);
        if (best < 0 || cost < best_cost) {
            best = i;
            best_cost = cost;
        }
    }

    if (best < 0) { /* cannot happen for the defined qualities; stay safe */
        out[0] = (uint8_t)(60 + f->root_pc % 12);
        *out_n = 1;
        return;
    }
    memcpy(out, cands[best].n, (size_t)n);
    *out_n = (uint8_t)n;
}

static void plan_build(sc_harmony_plan *plan, const sc_song *song, bool same)
{
    memset(plan, 0, sizeof *plan);
    int count = song->chord_count > SC_MAX_CHORDS ? SC_MAX_CHORDS : song->chord_count;
    const uint8_t *prev = NULL;
    int prev_n = 0;
    for (int i = 0; i < count; ++i) {
        const sc_chord *c = &song->chords[i];
        const sc_harmony_frame *f = &song->frames[i];
        if (same && i >= 2 && plan->voice_count[i - 1] == plan->voice_count[i - 2] &&
            !memcmp(plan->voicing[i - 1], plan->voicing[i - 2], sizeof plan->voicing[0])) {
            /* the voicing before is all that could make a difference */
            memcpy(plan->voicing[i], plan->voicing[i - 1], sizeof plan->voicing[0]);
            plan->voice_count[i] = plan->voice_count[i - 1];
            plan->bass_root[i] = plan->bass_root[i - 1];
            plan->bass_fifth[i] = plan->bass_fifth[i - 1];
            continue;
        }
        voice_chord(c, f, prev, prev_n, plan->voicing[i], &plan->voice_count[i]);
        prev = plan->voicing[i];
        prev_n = plan->voice_count[i];

        /* Bass rules come later; for now root and the chord's fifth (perfect or
         * altered), or a perfect fifth when the chord has none. */
        int root = BASS_LO + ((f->root_pc % 12) - (BASS_LO % 12) + 12) % 12;
        int fifth_iv = 7;
        for (int k = 0; k < f->tone_count && k < SC_MAX_CHORD_NOTES; ++k)
            if (f->tone_role[k] == SC_ROLE_FIFTH || f->tone_role[k] == SC_ROLE_ALT_FIFTH)
                fifth_iv = f->tone_iv[k];
        int fifth = root + fifth_iv;
        if (fifth > BASS_HI)
            fifth -= 12;
        plan->bass_root[i] = (uint8_t)root;
        plan->bass_fifth[i] = (uint8_t)fifth;
    }
}

void sc_harmony_plan_build(sc_harmony_plan *plan, const sc_song *song) { plan_build(plan, song, false); }
void sc_harmony_plan_build_same(sc_harmony_plan *plan, const sc_song *song) { plan_build(plan, song, true); }

static uint8_t accent_at(int64_t tick)
{
    if (tick % BAR_TICKS == 0) return 2;
    if (tick % SC_PPQ == 0)    return 1;
    return 0;
}

static int64_t ceil_div(int64_t a, int64_t b) /* b > 0 */
{
    return a >= 0 ? (a + b - 1) / b : -((-a) / b);
}

static void fill(sc_note *nt, int64_t tick, int64_t len, uint8_t pitch, uint8_t role,
                 uint8_t vi, uint8_t vc)
{
    memset(nt, 0, sizeof *nt);
    nt->tick = tick;
    nt->offset_frames = 0;
    nt->length_ticks = (int32_t)len;
    nt->velocity = 0;
    nt->pitch = pitch;
    (void)role;
    nt->seat = 0; /* the sequencer sets the seat */
    nt->voice_index = vi;
    nt->voice_count = vc;
    nt->accent = accent_at(tick);
    nt->flags = tick == 0 ? SC_NOTE_ANCHOR : 0;
}

int sc_harmony_notes(const sc_harmony_plan *plan, const sc_song *song, int idx,
                     int64_t chord_start, int64_t chord_len, uint8_t role,
                     int64_t from, int64_t to, sc_note *out, int max)
{
    (void)song;
    if (idx < 0 || idx >= SC_MAX_CHORDS || chord_len <= 0)
        return 0;
    int64_t end = chord_start + chord_len;
    if (from < chord_start) from = chord_start;
    if (to > end) to = end;
    if (from >= to)
        return 0;

    int count = 0;
    int vn = plan->voice_count[idx];

    switch (role) {
    case SC_SEAT_CHORDS: {
        int64_t k = ceil_div(from - chord_start, BAR_TICKS);
        for (int64_t t = chord_start + k * BAR_TICKS; t < to; t += BAR_TICKS) {
            int64_t len = end - t < BAR_TICKS ? end - t : BAR_TICKS;
            for (int v = 0; v < vn && count < max; ++v)
                fill(&out[count++], t, len, plan->voicing[idx][v], role,
                     (uint8_t)v, (uint8_t)vn);
        }
        break;
    }
    case SC_SEAT_BASS: {
        int64_t k = ceil_div(from - chord_start, HALF_TICKS);
        for (int64_t t = chord_start + k * HALF_TICKS; t < to && count < max;
             t += HALF_TICKS) {
            int64_t len = end - t < HALF_TICKS ? end - t : HALF_TICKS;
            bool on_one = ((t - chord_start) % BAR_TICKS) == 0;
            fill(&out[count++], t, len,
                 on_one ? plan->bass_root[idx] : plan->bass_fifth[idx], role, 0, 1);
        }
        break;
    }
    case SC_SEAT_ARP: {
        if (vn <= 0)
            break;
        int64_t k = ceil_div(from - chord_start, ARP_TICKS);
        for (int64_t t = chord_start + k * ARP_TICKS; t < to && count < max;
             t += ARP_TICKS, ++k) {
            int64_t len = end - t < ARP_TICKS ? end - t : ARP_TICKS;
            int v = (int)(k % vn);
            fill(&out[count++], t, len, (uint8_t)(plan->voicing[idx][v] + 12), role,
                 (uint8_t)v, (uint8_t)vn);
        }
        break;
    }
    default:
        break; /* lead, section and drums have no generated notes yet */
    }
    return count;
}
