/* The band plan and its per-step reader. See band_plan.h. */
#include "band_plan.h"

#include "../sc_arp.h"
#include "../sc_internal.h"
#include "band_feel.h"
#include "band_theory.h"
#include "sc_chord_model.h"

#include <stddef.h>
#include <string.h>

#define PIN_LO 60 /* a pinned top note is folded into this range */
#define PIN_HI 88
#define ANCHOR_CENTER 55 /* at the top of the form a voicing this far off its register */
#define ANCHOR_DRIFT  5  /* centre starts afresh */
#define PAD_VEL_PCT 78
#define SECTION_HI  84 /* a pad above this drops by octaves */
#define PAD_LO      52 /* a pad voice turned over stays above this */
#define BASS_HI     43 /* top of the bass register in the spec (section 10) */
#define BASS_LEAP   9  /* widest leap a fold may leave in a walking line */
#define MIN_HIT_S   0.06
#define SECOND_LO   60 /* the second part: where it plays when nobody has the chords */
#define SECOND_HI   86 /* its top, before an octave of its own */
#define SECOND_FLOOR 48 /* and its lowest place under the chords, clear of the bass */
#define SECOND_GAP  2  /* semitones between it and the first part */
#define SECOND_MAX  3  /* notes */
#define SECOND_MADE 8  /* of its voicings remembered */
#define DRONE_LO    40 /* the octave of a drone */

enum { STREAM_TURN_KIND = 0x70 };

static int iabs(int v) { return v < 0 ? -v : v; }
static int mod12(int v) { return ((v % 12) + 12) % 12; }

/* ---- Chord tones --------------------------------------------------------------- */

/* Intervals a seat may voice at this richness: the stated tones in frame order, then the
 * engine's additions. An added b13 takes the place of the perfect fifth (spec V3). */
static int chord_tones(const sc_harmony_frame *f, int richness, uint8_t iv[SC_BAND_MAX_TONES],
                       uint16_t *allowed)
{
    uint16_t add = f->add_mask[richness];
    int n = 0;
    *allowed = 0;
    for (int i = 0; i < f->tone_count && i < SC_MAX_CHORD_NOTES; ++i)
        if (!(f->tone_iv[i] == 7 && (add & (1u << 8))))
            iv[n++] = f->tone_iv[i];
    for (int k = 0; k < 12 && n < SC_BAND_MAX_TONES; ++k)
        if (add & (1u << k))
            iv[n++] = (uint8_t)k;
    for (int i = 0; i < n; ++i)
        *allowed = (uint16_t)(*allowed | (1u << iv[i]));
    return n;
}

/* The chord's altered fifth, or 7. */
static int own_fifth(const sc_harmony_frame *f)
{
    if (f->flags & SC_HF_FIFTH_ALTERED)
        for (int i = 0; i < f->tone_count && i < SC_MAX_CHORD_NOTES; ++i)
            if (f->tone_role[i] == SC_ROLE_ALT_FIFTH)
                return f->tone_iv[i];
    return 7;
}

/* ---- Voicings -------------------------------------------------------------------- */

static bool same_voicing(const sc_band_voicing *a, const sc_band_voicing *b)
{
    return a->count == b->count && !memcmp(a->midi, b->midi, a->count);
}

static bool insert(sc_band_voicing *v, int note)
{
    int i = v->count;
    for (int k = 0; k < v->count; ++k)
        if (v->midi[k] == note)
            return false;
    if (v->count >= SC_MAX_CHORD_NOTES || note < 0 || note > 127)
        return false;
    for (; i > 0 && v->midi[i - 1] > note; --i)
        v->midi[i] = v->midi[i - 1];
    v->midi[i] = (uint8_t)note;
    v->count++;
    return true;
}

/* Keeps the notes whose interval above `root` is in `mask`, plus the note `keep`. Nothing
 * changes if fewer than `least` would be left. */
static void filter(sc_band_voicing *v, int root, uint16_t mask, int keep, int least)
{
    sc_band_voicing r = { 0, { 0 } };
    for (int i = 0; i < v->count; ++i)
        if (v->midi[i] == keep || (mask & (1u << mod12(v->midi[i] - root))))
            r.midi[r.count++] = v->midi[i];
    if (r.count >= least)
        *v = r;
}

/* Highest note of class `pc` under `top`, never a semitone under it. */
static int below(int top, int pc)
{
    int m = top - 1 - mod12(top - 1 - pc);
    return m == top - 1 ? m - 12 : m;
}

/* The pinned top note of a chord slot, or -1. The octave asked for is kept when it lies in
 * a playable range, else the nearest one inside it is used. */
static int pinned_note(const sc_chord *c, const sc_harmony_frame *f)
{
    if (c->top_tone < 0 || c->top_tone >= f->tone_count || c->top_tone >= SC_MAX_CHORD_NOTES)
        return -1;
    int m = (c->top_octave + 1) * 12 + (f->root_pc + f->tone_iv[(int)c->top_tone]) % 12;
    if (m < PIN_LO) m += 12 * ((PIN_LO - m + 11) / 12);
    if (m > PIN_HI) m -= 12 * ((m - PIN_HI + 11) / 12);
    return m;
}

/* Re-stacks a voicing under a pinned top note: the other voices take the closest place
 * below it. A root in the bass stays where it is if it is still the lowest note; if not it
 * moves down, or joins the stack when a bass seat owns the low register. */
static void pin_top(sc_band_voicing *v, int top, bool rooted, bool lift)
{
    sc_band_voicing r = { 0, { 0 } };
    insert(&r, top);
    for (int i = v->count - 1; i >= (rooted ? 1 : 0); --i)
        if (v->midi[i] % 12 != top % 12)
            insert(&r, below(top, v->midi[i] % 12));
    if (rooted && v->count) {
        int bass = v->midi[0];
        if (bass >= r.midi[0] && lift) {
            if (bass % 12 != top % 12)
                insert(&r, below(top, bass % 12));
        } else {
            while (bass >= r.midi[0])
                bass -= 12;
            insert(&r, bass);
        }
    }
    *v = r;
}

/* sc_feel.voicing: 0 = default, 1.. = a template, then the keys voicing. */
#define VOICING_KEYS (SC_BAND_VT_COUNT + 1)

/* What a block is made of: the chord as it is stated in close position, its tensions and what the player
 * adds an octave higher. */
static int block_tones(const sc_harmony_frame *f, int richness, uint8_t iv[SC_BAND_MAX_TONES])
{
    uint16_t allowed;
    const int n = chord_tones(f, richness, iv, &allowed);
    for (int i = 0; i < n; ++i) {
        bool close = iv[i] >= 10 && !(f->stated_mask & (1u << iv[i])); /* an added seventh */
        for (int k = 0; k < f->tone_count && k < SC_MAX_CHORD_NOTES; ++k)
            close = close || (f->tone_iv[k] == iv[i] && f->tone_role[k] != SC_ROLE_TENSION);
        if (!close)
            iv[i] = (uint8_t)(iv[i] + 12);
    }
    return n;
}

/* The pattern's shape moves in parallel. A voicing the user picked for the seat comes first. */
static bool in_blocks(const sc_song *song, int seat)
{
    const sc_feel *feel = &song->seats[seat].feel;
    return (feel->voicing == 0 || feel->voicing > VOICING_KEYS) && feel->pattern >= 1 &&
           feel->pattern <= SC_BAND_COMP_COUNT &&
           (sc_band_comp_patterns[feel->pattern - 1].flags & SC_BAND_PAT_PARALLEL);
}

/* Every chord by itself: nothing leads, so nothing depends on where the loop came from. With
 * SC_BAND_PAT_CONSTANT all of them have the quality of the first. */
static void build_blocks(sc_band_plan *plan, const sc_song *song, int seat)
{
    const bool constant = sc_band_comp_patterns[song->seats[seat].feel.pattern - 1].flags & SC_BAND_PAT_CONSTANT;
    const int richness = sc_seat_richness(song, seat);
    for (int i = 0; i < plan->tl.count; ++i) {
        const sc_band_window *w = &plan->tl.win[i];
        const sc_harmony_frame *f = &song->frames[w->slot];
        sc_band_voicing *v = &plan->seat[seat].voicing[w->slot];
        if (plan->tl.same && i > 0) {
            *v = plan->seat[seat].voicing[0];
            continue;
        }
        uint8_t iv[SC_BAND_MAX_TONES];
        const int n = block_tones(constant ? &song->frames[0] : f, richness, iv);
        sc_band_voice_block(f->root_pc, song->key_root % 12, iv, n, v);
        const int top = constant ? -1 : pinned_note(&song->chords[w->slot], f);
        if (top >= 0) /* one the user pinned is worth more than the shape */
            pin_top(v, top, true, plan->lift != 0);
    }
}

/* With one chord all through, what a bar came to from the voicing before it. One for the even bars and one
 * for the odd: the keys voicing has two forms. */
typedef struct led_bar { bool known; sc_band_voicing from, lead, out; } led_bar;

/* One pass over the chords in loop order. `lead` is the voicing before the first chord
 * (count 0: none) and comes back as the last one. */
static void lead_pass(sc_band_plan *plan, const sc_song *song, int seat, sc_band_voicing *lead)
{
    sc_band_seat_plan *sp = &plan->seat[seat];
    int choice = song->seats[seat].feel.voicing;
    if (choice > VOICING_KEYS)
        choice = 0;
    sc_band_template_id tid = choice == 0 || choice == VOICING_KEYS
                                  ? (plan->lift ? SC_BAND_VT_SPREAD_LIFT : SC_BAND_VT_SPREAD)
                                  : (sc_band_template_id)(choice - 1);
    bool keys = choice == VOICING_KEYS, lift = plan->lift != 0;
    int richness = sc_seat_richness(song, seat);
    led_bar led[2] = { { .known = false } };

    for (int i = 0; i < plan->tl.count; ++i) {
        const sc_band_window *w = &plan->tl.win[i];
        if (w->flags & SC_BAND_WIN_WRAPPED)
            continue;
        led_bar *const seen = &led[w->slot & 1u];
        if (plan->tl.same && seen->known && same_voicing(&seen->from, lead)) {
            *lead = seen->lead;
            sp->voicing[w->slot] = seen->out;
            continue;
        }
        seen->from = *lead;
        const sc_harmony_frame *f = &song->frames[w->slot];
        uint8_t iv[SC_BAND_MAX_TONES];
        uint16_t allowed;
        int n = chord_tones(f, richness, iv, &allowed);
        sc_band_voicing v;
        if (keys)
            sc_band_voice_keys(f->root_pc, iv, n, w->slot_start / SC_TICKS_PER_BAR, &v);
        else
            sc_band_voice_lead(f->root_pc, iv, n, tid, lead->count ? lead : NULL, &v);
        if (keys) /* that shape always has a ninth, stated or not */
            filter(&v, f->root_pc, allowed, -1, 2);
        int top = pinned_note(&song->chords[w->slot], f);
        if (top >= 0)
            pin_top(&v, top, !keys, lift);
        *lead = v;

        /* With the bass on the root the chords leave it out while three notes remain
         * (spec 9.5). Under a slash bass, and in a power chord, they keep it. A template
         * the user picked is played as it is. */
        if (choice == 0 && lift && f->bass_iv == 0 && f->family != SC_FAM_POWER)
            filter(&v, f->root_pc, 0xFFEu, top, 3);
        sp->voicing[w->slot] = v;
        seen->known = true;
        seen->lead = *lead;
        seen->out = v;
    }
}

static void build_voicings(sc_band_plan *plan, const sc_song *song, int seat)
{
    sc_band_voicing lead = { 0, { 0 } };
    if (in_blocks(song, seat)) {
        build_blocks(plan, song, seat);
        return;
    }
    lead_pass(plan, song, seat, &lead);
    /* The loop goes round: lead the first chord from the last one, unless the line has
     * drifted away from its register, in which case the top of the form starts afresh. */
    if (lead.count >= 2 && iabs(lead.midi[1] - ANCHOR_CENTER) <= ANCHOR_DRIFT)
        lead_pass(plan, song, seat, &lead);
}

/* ---- Registers -------------------------------------------------------------------- */

/* Highest note an octave shift may bring a hit to. Over it the pulses of the old chips are thin and
 * their pitch steps are wide. */
static int engine_top(uint8_t engine)
{
    return engine == SC_ENGINE_CHIP || engine == SC_ENGINE_QUAD ? 91 : engine == SC_ENGINE_FM ? 98 : 96;
}

static void hit_notes(const sc_band_plan *plan, const sc_band_seat_plan *sp, const sc_harmony_frame *f,
                      int richness, uint8_t target, uint8_t artic, int slot, sc_band_voicing *out);

/* The step bytes of a comp seat without their accents, each once: what its hits can be. */
static int kinds_of_hit(const sc_band_seat_plan *sp, uint8_t kind[128])
{
    const sc_band_comp_pattern *p = &sc_band_comp_patterns[sp->index];
    bool seen[128] = { false };
    int n = 0;
    for (int i = 0; i < p->steps * (1 + p->variants); ++i)
        seen[sc_band_comp_steps[p->offset + i] & 0x7Fu] = true;
    for (int bar = 0; bar < SC_MAX_LOOP_BARS; ++bar)
        for (int i = 0; i < SC_BAND_COMP_EDITS; ++i)
            if (sp->take.comp.bar[bar][i].at)
                seen[sp->take.comp.bar[bar][i].step & 0x7Fu] = true;
    for (int k = 0; k < 128; ++k)
        if (seen[k] && sc_band_step_target((uint8_t)k) != SC_BAND_T_REST)
            kind[n++] = (uint8_t)k;
    return n;
}

typedef struct span { int lo, hi; } span; /* lo > hi: nothing */

static void widen(span *s, const sc_band_voicing *v)
{
    for (int i = 0; i < v->count; ++i) {
        s->lo = v->midi[i] < s->lo ? v->midi[i] : s->lo;
        s->hi = v->midi[i] > s->hi ? v->midi[i] : s->hi;
    }
}

static span comp_span(const sc_band_plan *plan, const sc_song *song, int seat, int slot,
                      const uint8_t *kind, int kinds)
{
    span s = { 127, 0 };
    const sc_band_seat_plan *sp = &plan->seat[seat];
    for (int k = 0; k < kinds; ++k) {
        sc_band_voicing v;
        hit_notes(plan, sp, &song->frames[slot], sc_seat_richness(song, seat),
                  sc_band_step_target(kind[k]), sc_band_step_artic(kind[k]), slot, &v);
        widen(&s, &v);
    }
    return s;
}

/* With one chord all through: the first slot in which the hits of a comp seat have the notes they have in
 * this one. The voicing and whether shells are turned over are all that differs from bar to bar. */
static int slot_like(const sc_band_plan *plan, int seat, int slot)
{
    const sc_band_seat_plan *sp = &plan->seat[seat];
    int i = plan->tl.same ? 0 : slot;
    while (i < slot && (!same_voicing(&sp->voicing[i], &sp->voicing[slot]) ||
                        ((sp->turned >> i ^ sp->turned >> slot) & 1u)))
        ++i;
    return i;
}

/* The octaves a pattern asks for, one amount for the whole loop so that a line keeps its shape, and
 * fewer where the engine ends or the bass begins. */
static void build_shift(sc_band_plan *plan, const sc_song *song, int seat)
{
    sc_band_seat_plan *sp = &plan->seat[seat];
    int want = 12 * sc_band_comp_patterns[sp->index].octave;
    if (want == 0)
        return;
    uint8_t kind[128];
    const int kinds = kinds_of_hit(sp, kind);
    span all = { 127, 0 };
    for (int i = 0; i < plan->tl.count; ++i) {
        const int slot = plan->tl.win[i].slot;
        if (slot_like(plan, seat, slot) != slot)
            continue; /* in it already */
        const span s = comp_span(plan, song, seat, slot, kind, kinds);
        all.lo = s.lo < all.lo ? s.lo : all.lo;
        all.hi = s.hi > all.hi ? s.hi : all.hi;
    }
    const int top = engine_top(song->seats[seat].patch.engine), floor = plan->lift ? BASS_HI + 1 : 28;
    while (want > 0 && all.hi + want > top)
        want -= 12;
    while (want < 0 && (sp->second || all.lo + want < floor))
        want += 12;
    sp->shift = (int8_t)want;
}

void sc_band_seat_voicing(const sc_band_plan *plan, int seat, int slot, sc_band_voicing *out)
{
    *out = plan->seat[seat].voicing[slot];
    for (int i = 0; i < out->count; ++i)
        out->midi[i] = (uint8_t)(out->midi[i] + plan->seat[seat].shift);
}

/* Chord notes the pad has to stay clear of: what the first chords seat plays. */
static bool chords_voicing(const sc_band_plan *plan, int chords_seat, int slot,
                           sc_band_voicing *out)
{
    if (chords_seat < 0)
        return false;
    const uint8_t play = plan->seat[chords_seat].play;
    if (play == SC_BAND_PLAY_COMP || play == SC_BAND_PLAY_HOLD) {
        sc_band_seat_voicing(plan, chords_seat, slot, out);
    } else {
        memset(out, 0, sizeof *out);
        out->count = plan->placeholder.voice_count[slot];
        memcpy(out->midi, plan->placeholder.voicing[slot], sizeof out->midi);
    }
    return out->count > 0;
}

#define PAD_MADE 4 /* pads remembered, with one chord all through */

static void build_pad(sc_band_plan *plan, const sc_song *song, int seat)
{
    struct { sc_band_voicing comp, pad; } made[PAD_MADE];
    int mades = 0;
    int chords_seat = sc_song_find_seat(song, SC_SEAT_CHORDS);
    int richness = sc_seat_richness(song, seat);
    for (int i = 0; i < plan->tl.count; ++i) {
        const sc_band_window *w = &plan->tl.win[i];
        if (w->flags & SC_BAND_WIN_WRAPPED)
            continue;
        const sc_harmony_frame *f = &song->frames[w->slot];
        sc_band_voicing comp, pad;
        bool has_comp = chords_voicing(plan, chords_seat, w->slot, &comp);
        if (!has_comp)
            comp.count = 0;
        const sc_band_voicing clear_of = comp;
        int k_made = 0;
        while (k_made < mades && !same_voicing(&made[k_made].comp, &comp))
            ++k_made;
        if (k_made < mades) { /* the chords are all that could make a difference */
            plan->seat[seat].voicing[w->slot] = made[k_made].pad;
            continue;
        }
        uint8_t iv[SC_BAND_MAX_TONES];
        uint16_t allowed;
        int n = chord_tones(f, richness, iv, &allowed);
        sc_band_voice_pad(f->root_pc, iv, n, has_comp ? &comp : NULL, &pad);
        if (pad.count == 0) { /* the comp has them all: its voices above the lowest */
            if (!has_comp)
                sc_band_voice_chord(f->root_pc, iv, n,
                                    &sc_band_templates[SC_BAND_VT_SPREAD_LIFT], &comp);
            for (int k = comp.count > 1 ? 1 : 0; k < comp.count; ++k)
                insert(&pad, comp.midi[k]);
        }
        /* The shape stays, the register comes down: high pulse waves are harsh. */
        while (pad.count && pad.midi[pad.count - 1] > SECTION_HI)
            for (int k = 0; k < pad.count; ++k)
                pad.midi[k] = (uint8_t)(pad.midi[k] - 12);
        int top = pinned_note(&song->chords[w->slot], f);
        if (top >= 0) { /* a pinned top stays the highest note of the band's chord */
            sc_band_voicing r = { 0, { 0 } };
            for (int k = pad.count - 1; k >= 0; --k)
                insert(&r, pad.midi[k] < top ? pad.midi[k] : below(top, pad.midi[k] % 12));
            pad = r;
        }
        plan->seat[seat].voicing[w->slot] = pad;
        if (plan->tl.same && mades < PAD_MADE) {
            made[mades].comp = clear_of;
            made[mades++].pad = pad;
        }
    }
}

/* Another take turns some voicings over: comp voices stay in the band the chords are led in, a
 * pad between the chords and its top. A pinned top, a template the user picked and the root
 * under the chord stay. */
static void turn_voicings(sc_band_plan *plan, const sc_song *song, int seat)
{
    sc_band_seat_plan *sp = &plan->seat[seat];
    const uint32_t seed = song->seats[seat].take_seed;
    const int slots = sc__song_chord_count(song);
    const bool pad = sp->play == SC_BAND_PLAY_PAD;
    if (!pad && (song->seats[seat].feel.voicing != 0 || in_blocks(song, seat)))
        return;
    const uint32_t turns = sc_band_take_turns(seed, (uint8_t)seat, slots);
    for (int i = 0; i < slots; ++i) {
        const sc_harmony_frame *f = &song->frames[i];
        sc_band_voicing *v = &sp->voicing[i], comp;
        if (!(turns & (1u << i)) || v->count == 0 || pinned_note(&song->chords[i], f) >= 0)
            continue;
        int lo = 50, hi = 76, keep = v->midi[0] % 12 == f->root_pc;
        if (pad) {
            keep = 0;
            lo = PAD_LO;
            hi = SECTION_HI;
            if (chords_voicing(plan, sc_song_find_seat(song, SC_SEAT_CHORDS), i, &comp) &&
                comp.midi[comp.count - 1] >= lo)
                lo = comp.midi[comp.count - 1] + 1;
        }
        sc_band_turn_voicing(v, keep, lo, hi,
                             sc_note_hash(seed, (uint8_t)seat, i, 0, STREAM_TURN_KIND));
    }
    sp->turned = pad ? 0 : turns;
}

/* ---- The second part ------------------------------------------------------------------ */

/* Up to three tones, by what they tell: with more, the root and then the fifth stay with the others. */
static int second_tones(const uint8_t *iv, int n, uint8_t out[SC_BAND_MAX_TONES])
{
    int k = 0;
    for (int i = 0; i < n; ++i)
        if (!(n > SECOND_MAX && iv[i] == 0) && !(n > SECOND_MAX + 1 && iv[i] == 7))
            out[k++] = iv[i];
    k = k < SECOND_MAX ? k : SECOND_MAX;
    for (int i = 1; i < k; ++i) /* low to high */
        for (int j = i; j > 0 && out[j - 1] > out[j]; --j) {
            const uint8_t t = out[j];
            out[j] = out[j - 1];
            out[j - 1] = t;
        }
    return k;
}

/* The tones in close position from tone `from` up, the first at or above `floor`; those over `ceil` are
 * left out. */
static void stack(int root, const uint8_t *iv, int n, int from, int floor, int ceil, sc_band_voicing *v)
{
    v->count = 0;
    for (int k = 0; k < n; ++k) {
        floor = sc_band_pc_at_or_above(root + iv[(from + k) % n], floor);
        if (floor > ceil)
            return;
        v->midi[v->count++] = (uint8_t)floor++;
    }
}

/* Keeps out of the first part's way by rule: on every chord all of its notes are above everything the
 * first part plays on it, or, where that leaves no room under SECOND_HI, all below. Where neither has
 * room it rests. Inside that it moves as little as it can from chord to chord, the loop end included.
 * The first part never looks here, so it is the same with and without it. */
static void build_second(sc_band_plan *plan, const sc_song *song, int seat)
{
    const int first = sc_song_find_seat(song, SC_SEAT_CHORDS), richness = sc_seat_richness(song, seat);
    const bool comp = first >= 0 && plan->seat[first].play == SC_BAND_PLAY_COMP;
    uint8_t kind[128];
    const int kinds = comp ? kinds_of_hit(&plan->seat[first], kind) : 0;
    int last = -1;
    span spans[SC_MAX_CHORDS]; /* of the first part, by slot */
    struct { span s; int last; sc_band_voicing best; } made[SECOND_MADE]; /* with one chord all through */
    int mades = 0;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < plan->tl.count; ++i) {
            const sc_band_window *w = &plan->tl.win[i];
            if (w->flags & SC_BAND_WIN_WRAPPED)
                continue;
            span s = { 127, 0 };
            sc_band_voicing v, best = { 0, { 0 } };
            if (comp) {
                const int like = slot_like(plan, first, w->slot);
                if (pass == 0 && like == w->slot)
                    spans[like] = comp_span(plan, song, first, like, kind, kinds);
                s = spans[like];
            } else if (first >= 0 && chords_voicing(plan, first, w->slot, &v))
                widen(&s, &v);
            int k_made = 0;
            while (k_made < mades && (made[k_made].last != last || made[k_made].s.lo != s.lo ||
                                      made[k_made].s.hi != s.hi))
                ++k_made;
            if (k_made < mades) {
                best = made[k_made].best;
                last = best.count ? best.midi[0] : last;
                plan->seat[seat].voicing[w->slot] = best;
                continue;
            }
            const sc_harmony_frame *f = &song->frames[w->slot];
            uint8_t all[SC_BAND_MAX_TONES], iv[SC_BAND_MAX_TONES];
            uint16_t allowed;
            const int n = second_tones(all, chord_tones(f, richness, all, &allowed), iv);
            const bool alone = s.lo > s.hi;
            const int over = alone ? SECOND_LO : s.hi + SECOND_GAP, under = s.lo - SECOND_GAP;
            int cost = 0;
            for (int k = 0; k < n; ++k) {
                stack(f->root_pc, iv, n, k, over, SECOND_HI, &v);
                const int c = v.count == 0 ? 0 : 1000 * (SECOND_MAX - v.count) +
                                                 (last < 0 ? v.midi[0] : iabs(v.midi[0] - last));
                if (v.count && (!best.count || c < cost)) {
                    best = v;
                    cost = c;
                }
            }
            for (int low = under; !alone && !best.count && low >= SECOND_FLOOR; --low)
                for (int k = 0; k < n; ++k) { /* the fullest shape, as high as it goes */
                    stack(f->root_pc, iv, n, k, low, under, &v);
                    if (v.count > best.count)
                        best = v;
                    if (best.count == n)
                        low = 0;
                }
            if (plan->tl.same && mades < SECOND_MADE) {
                made[mades].s = s;
                made[mades].last = last;
                made[mades++].best = best;
            }
            if (best.count)
                last = best.midi[0];
            plan->seat[seat].voicing[w->slot] = best;
        }
}

/* ---- Bass --------------------------------------------------------------------------- */

static bool pedal_figure(uint8_t figure)
{
    const sc_band_bass_figure *f = &sc_band_bass_figures[figure];
    for (int i = 0; i < f->steps; ++i)
        if (sc_band_bass_steps[f->offset + i].flags)
            return (sc_band_bass_steps[f->offset + i].flags & SC_BAND_B_PEDAL) != 0;
    return false;
}

/* A figure of tied notes alone: one note a chord or fewer, so there is nothing to thin out. */
static bool drone_figure(uint8_t figure)
{
    const sc_band_bass_figure *f = &sc_band_bass_figures[figure];
    for (int i = 0; i < f->steps; ++i) {
        const uint8_t fl = sc_band_bass_steps[f->offset + i].flags;
        if (fl && !(fl & SC_BAND_B_TIE))
            return false;
    }
    return f->steps > 0;
}

/* The tonic of the key or its fifth, as the mode has it. */
static int key_note(const sc_song *song, bool fifth)
{
    const uint8_t mode = song->key_mode < SC_MODE_COUNT ? song->key_mode : (uint8_t)SC_MODE_MAJOR;
    return (song->key_root + (fifth ? sc__scale[mode][4] : 0)) % 12;
}

static int tone_with_role(const sc_harmony_frame *f, uint8_t role)
{
    for (int i = 0; i < f->tone_count && i < SC_MAX_CHORD_NOTES; ++i)
        if (f->tone_role[i] == role)
            return f->tone_iv[i];
    return -1;
}

/* The fifth a bass may play: the chord's own, or the root when an altered fifth was left
 * out of the chord (spec B4: never the perfect one there). */
static int bass_fifth(const sc_harmony_frame *f)
{
    int alt = tone_with_role(f, SC_ROLE_ALT_FIFTH);
    return !(f->flags & SC_HF_FIFTH_ALTERED) ? 7 : alt >= 0 ? alt : 0;
}

/* Nearest interval to `iv` in `mask`; a tie goes to one that is also in `prefer`, else
 * down. `iv` itself if the mask is empty. */
static int nearest_in(uint16_t mask, uint16_t prefer, int iv)
{
    for (int d = 0; d < 12; ++d) {
        int lo = iv - d, hi = iv + d;
        bool has_lo = lo >= 0 && (mask & (1u << lo)), has_hi = hi < 12 && (mask & (1u << hi));
        if (has_lo && has_hi)
            return !(prefer & (1u << lo)) && (prefer & (1u << hi)) ? hi : lo;
        if (has_lo || has_hi)
            return has_lo ? lo : hi;
    }
    return iv;
}

int sc_band_fit_interval(const sc_harmony_frame *f, int iv, bool strong)
{
    if (iv <= 0 || iv >= 12)
        return iv;
    if (f->family == SC_FAM_POWER) /* root, fifth and octave only (B5) */
        return iv < 3 ? 0 : iv < 10 ? 7 : 12;

    uint16_t scale = 1u, chord = 1u;
    for (int k = 0; k < 7; ++k)
        scale = (uint16_t)(scale | (1u << f->scale_iv[k]));
    for (int i = 0; i < f->tone_count && i < SC_MAX_CHORD_NOTES; ++i)
        if (f->tone_role[i] != SC_ROLE_TENSION)
            chord = (uint16_t)(chord | (1u << f->tone_iv[i]));
    if (chord & (1u << iv)) /* fits as written */
        return iv;
    int fifth = bass_fifth(f), r;

    switch (iv) {
    case 3:
    case 4:
        r = tone_with_role(f, SC_ROLE_THIRD);
        if (r < 0) /* no third: the sus tone B3 allows (interval 5), else the fifth */
            r = tone_with_role(f, SC_ROLE_SUS) == 5 ? 5 : fifth;
        break;
    case 7:
        return fifth;
    case 8:
    case 9:
        r = tone_with_role(f, SC_ROLE_SIXTH);
        if (r < 0) r = f->scale_iv[5];
        break;
    case 10:
    case 11:
        r = tone_with_role(f, SC_ROLE_SEVENTH);
        if (r < 0) r = f->scale_iv[6];
        break;
    default: { /* passing notes: to the chord scale, without what V4 and B4 forbid */
        uint16_t mask = (uint16_t)(scale | f->stated_mask);
        if (f->flags & SC_HF_NO_THIRD)
            mask = (uint16_t)(mask & ~(1u << 3 | 1u << 4));
        if (f->flags & SC_HF_FIFTH_ALTERED)
            mask = (uint16_t)(mask & ~(1u << 7));
        r = nearest_in(mask, chord, iv);
        break;
    }
    }
    if (strong)
        for (int k = 1; k < 7; ++k)
            if (f->scale_iv[k] == r && (f->avoid_steps & (1u << k)))
                return nearest_in(chord, chord, r);
    return r;
}

/* What B4 and B7 ask of a generated line, which picks its own notes. Returns the interval
 * to play in place of `iv`. */
static int fit_generated(const sc_harmony_frame *f, int iv, bool strong)
{
    if (f->flags & SC_HF_FIFTH_ALTERED) {
        if (strong && (iv == 7 || iv == tone_with_role(f, SC_ROLE_ALT_FIFTH)))
            return 0;
        if (iv == 7)
            return bass_fifth(f);
    }
    return strong && f->family == SC_FAM_AUG ? 0 : iv;
}

/* The major seventh of a minor-major chord is a passing note into a root, on a weak
 * position (B7). Anywhere else the root takes its place. */
static void fit_minmaj(const sc_band_timeline *tl, const sc_song *song, sc_band_bass_plan *line,
                       int k, const sc_harmony_frame *f, bool strong)
{
    sc_band_bass_note *b = &line->note[k];
    const sc_band_bass_note *next = &line->note[(k + 1) % line->count];
    int w = sc_band_window_at(tl, next->tick);
    if (f->family != SC_FAM_MINMAJ || mod12(b->pitch - f->root_pc) != 11 || w < 0)
        return;
    int pc = next->pitch % 12;
    if (strong || (pc != f->root_pc && pc != song->frames[tl->win[w].slot].root_pc))
        b->pitch++;
}

/* Best place to cut a line between notes from..to (each paired with the one before it, or
 * after it for dir +1) so that the side holding the note drops an octave: the cut that
 * leaves the smallest leap. -1 if every cut leaves a repeat or too wide a leap. */
static int fold_cut(const sc_band_bass_plan *line, int from, int to, int dir)
{
    int best = -1, best_leap = BASS_LEAP + 1, n = line->count;
    for (int k = from; k <= to; ++k) {
        int leap = iabs(line->note[k % n].pitch - 12 - line->note[(k + dir + n) % n].pitch);
        if (leap > 0 && leap < best_leap) {
            best = k;
            best_leap = leap;
        }
    }
    return best;
}

/* Brings the stretches of a walking line that pass the top of the register down an octave.
 * A stretch moves as a whole, stays above the floor, and is cut only where the line can
 * leap, so its shape and its chromatic approaches survive. */
static void fold_walk(sc_band_bass_plan *line)
{
    const int n = line->count, low = sc_band_bass_range.floor + 12;
    int base = 0;
    while (base < n && line->note[base].pitch >= low)
        ++base;
    if (base == n) { /* the whole loop fits an octave down */
        int hi = 0;
        for (int k = 0; k < n; ++k)
            hi = line->note[k].pitch > hi ? line->note[k].pitch : hi;
        for (int k = 0; hi > BASS_HI && k < n; ++k)
            line->note[k].pitch = (uint8_t)(line->note[k].pitch - 12);
        return;
    }
    /* From a note that must stay, once round the loop. */
    for (int k = base + 1; k < base + n;) {
        if (line->note[k % n].pitch < low) {
            ++k;
            continue;
        }
        int start = k, first = -1, last = -1;
        for (; k < base + n && line->note[k % n].pitch >= low; ++k)
            if (line->note[k % n].pitch > BASS_HI) {
                if (first < 0) first = k;
                last = k;
            }
        if (first < 0)
            continue;
        int a = fold_cut(line, start, first, -1), z = fold_cut(line, last, k - 1, 1);
        for (int i = a; a >= 0 && z >= 0 && i <= z; ++i)
            line->note[i % n].pitch = (uint8_t)(line->note[i % n].pitch - 12);
    }
}

/* Fits a line to its chords. A slash bass is played on the first strike of its chord, on
 * every strike when it is no chord tone (B6). The figures are tables of semitones written
 * for one chord quality: each step is read as a chord role and played as this chord has
 * it. Notes a generator picked already follow the chord and only get what B4 and B7 ask;
 * the counter-line's fixed intervals are fitted like a figure's, but not its approach.
 * `like`: as sc_band_take_bass_same() left it, or NULL. A figure's note is fitted by its own bar alone, so
 * those of a bar like an earlier one are copied. */
static void fit_bass(sc_band_plan *plan, const sc_song *song, sc_band_bass_plan *line,
                     uint8_t figure, const uint8_t *like)
{
    int start[SC_MAX_LOOP_BARS] = { 0 }, bar = -1;
    bool struck[SC_MAX_CHORDS] = { false };
    const sc_band_timeline *tl = &plan->tl;
    const uint8_t gen = sc_band_bass_figures[figure].generator;
    const bool wrapped = tl->count > 0 && (tl->win[tl->count - 1].flags & SC_BAND_WIN_WRAPPED);
    /* A first chord pushed across the seam strikes at the end of the loop. */
    int first = 0;
    while (wrapped && first < line->count && line->note[first].tick < tl->win[tl->count - 1].start)
        ++first;
    for (int k = 0; k < line->count; ++k) {
        int at = (first + k) % line->count;
        sc_band_bass_note *b = &line->note[at];
        if (like) {
            for (const int here = b->tick / SC_TICKS_PER_BAR; bar < here;)
                start[++bar] = k;
            if (like[bar] != bar) { /* the whole bar at once; `first` is 0 here */
                const int32_t end = (bar + 1) * SC_TICKS_PER_BAR;
                const sc_band_bass_note *from = &line->note[start[like[bar]]];
                for (; k < line->count && line->note[k].tick < end; ++k)
                    line->note[k].pitch = (from++)->pitch;
                --k;
                continue;
            }
        }
        const sc_band_bass_note *next = &line->note[(at + 1) % line->count];
        int i = sc_band_window_at(tl, b->tick);
        if (i < 0)
            continue;
        const sc_harmony_frame *f = &song->frames[tl->win[i].slot];
        bool strike = !struck[tl->win[i].slot];
        bool strong = strike || b->tick % (2 * SC_PPQ) == 0; /* and beats 1 and 3 */
        struck[tl->win[i].slot] = true;

        int root = sc_band_bass_root(f->root_pc, 0); /* where every figure puts its root */
        int iv = b->pitch - root;
        if (b->hold & SC_BAND_B_PEDAL) { /* the bass a chord states is the stronger word */
            const int pc = f->bass_iv ? f->bass_pc : key_note(song, (b->hold & SC_BAND_B_FIFTH) != 0);
            b->pitch = (uint8_t)(sc_band_bass_root(pc, 0) + (iv >= 0 && iv <= 12 ? iv : 0));
            continue;
        }
        if (f->bass_iv != 0 && (strike || (f->flags & SC_HF_BASS_NONCHORD))) {
            if (gen == SC_BAND_GEN_PATTERN) { /* a pedal keeps the figure's octave jumps */
                b->pitch = (uint8_t)(sc_band_bass_root(f->bass_pc, 0) + (iv == 12 ? 12 : 0));
            } else {
                int m = sc_band_bass_nearest(f->bass_pc, b->pitch);
                b->pitch = (uint8_t)(m > BASS_HI ? m - 12 : m);
            }
            continue;
        }
        bool approach = gen != SC_BAND_GEN_PATTERN && !strike &&
                        (sc_band_window_at(tl, next->tick) != i ||
                         next->tick / SC_TICKS_PER_BAR != b->tick / SC_TICKS_PER_BAR);
        if (gen != SC_BAND_GEN_WALKING && !approach && iv >= 0 && iv <= 12) {
            iv = sc_band_fit_interval(f, iv, strong);
            b->pitch = (uint8_t)(root + iv);
        }
        if (gen != SC_BAND_GEN_PATTERN) {
            int pc_iv = mod12(b->pitch - f->root_pc), fit = fit_generated(f, pc_iv, strong);
            if (fit != pc_iv)
                b->pitch = (uint8_t)sc_band_bass_nearest((f->root_pc + fit) % 12, b->pitch);
        }
    }
    const bool passes = !tl->same || song->frames[0].family == SC_FAM_MINMAJ;
    for (int k = 0; passes && k < line->count; ++k) { /* reads the next note, so all must be fitted */
        const sc_band_bass_note *b = &line->note[k];
        int i = sc_band_window_at(tl, b->tick);
        if (i < 0)
            continue;
        const sc_harmony_frame *f = &song->frames[tl->win[i].slot];
        if (f->bass_iv == 0 && !(b->hold & SC_BAND_B_PEDAL))
            fit_minmaj(tl, song, line, k, f,
                       b->tick % (2 * SC_PPQ) == 0 || b->tick == tl->win[i].start);
    }
    if (gen == SC_BAND_GEN_WALKING)
        fold_walk(line);
}

static void build_drummer(sc_band_drummer *d, const sc_song *song, int seat, int32_t loop_ticks)
{
    const sc_seat *st = &song->seats[seat];
    d->loop_ticks = loop_ticks;
    d->seed = st->take_seed;
    d->groove = (uint8_t)(st->feel.pattern - 1);
    d->seat = (uint8_t)seat;
    d->human_pct = (uint8_t)(st->feel.loose_ms >= 8 ? 100 : st->feel.loose_ms * 100 / 8);
    d->flags = SC_BAND_DRUMS_CRASH_WRAP; /* the loop is circular */
    if (song->own_fills)
        d->flags |= SC_BAND_DRUMS_OWN_FILLS;
    d->density = (uint8_t)(1 + sc_band_tier_of_busy(st->feel.busy));
}

static uint8_t bass_line(sc_band_plan *plan, const sc_song *song, uint8_t figure, uint32_t seed,
                         bool bare)
{
    if (bare) /* takes leave the bare line alone */
        seed = SC_BAND_HOME_SEED + SC_SEAT_BASS;
    for (uint8_t i = 0; i < plan->bass_count; ++i)
        if (plan->bass_figure[i] == figure && plan->bass_seed[i] == seed &&
            plan->bass_bare[i] == bare)
            return i;
    if (plan->bass_count >= SC_BAND_MAX_BASS_PLANS)
        return 0;
    uint8_t i = plan->bass_count++;
    plan->bass_figure[i] = figure;
    plan->bass_seed[i] = seed;
    plan->bass_bare[i] = bare;
    const bool walk_again = sc_band_bass_figures[figure].generator == SC_BAND_GEN_WALKING &&
                            !sc_band_is_home_take(seed);
    if (plan->tl.same && sc_band_bass_figures[figure].generator == SC_BAND_GEN_PATTERN) {
        uint8_t like[SC_MAX_LOOP_BARS];
        sc_band_take_bass_same(&plan->bass[i], &plan->tl, song->frames, figure, seed, like);
        fit_bass(plan, song, &plan->bass[i], figure, like);
    } else {
        sc_band_bass_plan_build(&plan->bass[i], &plan->tl, song->frames, figure,
                                walk_again ? SC_BAND_HOME_SEED + SC_SEAT_BASS : seed);
        sc_band_take_bass(&plan->bass[i], &plan->tl, song->frames, figure, seed);
        fit_bass(plan, song, &plan->bass[i], figure, NULL);
    }
    if (walk_again) {
        sc_band_bass_plan again; /* 6 KB of stack */
        sc_band_bass_plan_build(&again, &plan->tl, song->frames, figure, seed);
        fit_bass(plan, song, &again, figure, NULL);
        sc_band_take_walk(&plan->bass[i], &again, &plan->tl, song->frames, seed);
    }
    sc_band_bass_tie(&plan->bass[i], &plan->tl);
    if (bare && !drone_figure(figure)) {
        const int seat = sc_song_find_seat(song, SC_SEAT_DRUMS);
        sc_band_bare_drums kit;
        sc_band_drummer d;
        memset(&d, 0, sizeof d);
        d.groove = SC_BAND_NONE;
        if (seat >= 0 && song->seats[seat].enabled && song->seats[seat].feel.pattern > 0)
            build_drummer(&d, song, seat, plan->tl.total_ticks);
        sc_band_bare_drums_build(&kit, &d);
        sc_band_bare_bass(&plan->bass[i], &plan->tl, song->frames, &kit);
    }
    sc_band_bass_join(&plan->bass[i], plan->tl.total_ticks);
    return i;
}

static void drop_note(sc_band_voicing *v, int note)
{
    int n = 0;
    for (int i = 0; i < v->count; ++i)
        if (v->midi[i] != note)
            v->midi[n++] = v->midi[i];
    v->count = (uint8_t)n;
}

/* ---- Build ---------------------------------------------------------------------------- */

/* A drummer who leaves strokes out or adds some is loud or soft enough by that. */
static const uint8_t k_tiered_vel_pct[SC_BAND_TIER_COUNT] = { 94, 100, 104 };
#define BARE_LESS 4 /* percent under the sparse tier */

static uint8_t tier_vel_pct(const sc_seat *st)
{
    const int tier = sc_band_tier_of_busy(st->feel.busy), groove = st->feel.pattern - 1;
    const bool tiered = st->role == SC_SEAT_DRUMS && groove >= 0 && groove < SC_BAND_DRUM_COUNT &&
                        (sc_band_drum_infos[groove].flags & SC_BAND_INFO_TIERED);
    const int pct = tiered ? k_tiered_vel_pct[tier] : sc_band_tier_vel_pct[tier];
    return (uint8_t)(st->feel.busy == SC_BUSY_BARE ? pct - BARE_LESS : pct);
}

static bool eases(const sc_song *song)
{
    return song->swing_ease && song->swing_pct == 67 && song->swing_grid == 8;
}

static int song_swing(const sc_song *song)
{
    return eases(song) ? sc_band_swing_eased(sc__song_bpm(song))
                       : sc_band_swing_from_pct(song->swing_pct);
}

/* Where a tick of this song is played. `triplets`: it was written on them, so it is there already
 * unless the swing evens out. */
static int64_t played_tick(const sc_song *song, int swing, bool triplets, int64_t tick)
{
    return !triplets ? sc_band_swing_tick(tick, swing, song->swing_grid)
         : eases(song) ? sc_band_triplet_tick(tick, swing) : tick;
}

/* Somebody in a held chord's plan plays the placeholder, or the pads look there for the chords. */
static bool wants_placeholder(const sc_band_plan *plan, const sc_song *song, int keys)
{
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        const uint8_t role = song->seats[p].role;
        if (plan->seat[p].play == SC_BAND_PLAY_PLACEHOLDER &&
            (p == keys || (song->seats[p].enabled && role != SC_SEAT_DRUMS && role != SC_SEAT_LEAD)))
            return true;
    }
    return false;
}

static void plan_build(sc_band_plan *plan, const sc_song *song, bool same)
{
    memset(plan, 0, offsetof(sc_band_plan, bass));
    memset(plan->bass_seed, 0, sizeof *plan - offsetof(sc_band_plan, bass_seed));
    if (!same)
        sc_harmony_plan_build(&plan->placeholder, song);
    sc_band_timeline_build(&plan->tl, song);
    plan->tl.same = same;
    plan->lift = sc_song_bass_playing(song) ? 1u : 0u;
    plan->swing = song_swing(song);
    plan->min_length = (int32_t)(MIN_HIT_S * sc__song_bpm(song) / 60.0 * SC_PPQ + 0.5);

    const int keys = sc_song_find_seat(song, SC_SEAT_CHORDS); /* the first chords seat */
    const bool bare_band = keys >= 0 && song->seats[keys].enabled &&
                           song->seats[keys].feel.busy == SC_BUSY_BARE;
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        const sc_seat *st = &song->seats[p];
        sc_band_seat_plan *sp = &plan->seat[p];
        int entry = st->feel.pattern - 1;
        const bool bare = st->feel.busy == SC_BUSY_BARE;
        if (same && (st->role == SC_SEAT_DRUMS || st->role == SC_SEAT_LEAD))
            continue;
        if (bare_band && p != keys && (st->role == SC_SEAT_CHORDS || st->role == SC_SEAT_ARP)) {
            sp->play = SC_BAND_PLAY_REST;
            continue;
        }
        if (!st->enabled || entry < 0)
            continue;
        sp->varied = !sc_band_is_home_take(st->take_seed);
        sp->vel_pct = tier_vel_pct(st);
        sc_band_touch_build(&sp->touch, song, p);
        if (st->role != SC_SEAT_DRUMS)
            sc_band_dynamics_build(&sp->dynamics, song, &plan->tl, p);
        if ((st->role == SC_SEAT_CHORDS || st->role == SC_SEAT_ARP) && entry < SC_BAND_COMP_COUNT) {
            sp->play = SC_BAND_PLAY_COMP;
            sp->index = (uint8_t)entry;
            sp->second = st->role == SC_SEAT_ARP;
            sp->keys = !sp->second && (st->feel.voicing == VOICING_KEYS || in_blocks(song, p));
            sp->arps = sc_band_comp_arps(sp->index);
            if (bare && sp->second) {
                sp->play = SC_BAND_PLAY_REST;
                continue;
            }
            if (bare) {
                sp->play = SC_BAND_PLAY_HOLD;
                sc_band_dynamics_held(&sp->dynamics);
                build_voicings(plan, song, p);
                continue;
            }
            sc_band_take_variants(sp->index, st->take_seed, (uint8_t)p, plan->tl.total_ticks,
                                  sp->variant);
            const int bars = (plan->tl.total_ticks + SC_TICKS_PER_BAR - 1) / SC_TICKS_PER_BAR;
            for (int bar = 0; bar < bars && bar < SC_MAX_LOOP_BARS; ++bar)
                sp->variant[bar] = sp->variant[sc_band_form_like(bar, bars)];
            sc_band_take_comp(&sp->take.comp, sp->index, st->take_seed, (uint8_t)p, &plan->tl);
            sc_band_dynamics_comp(&sp->dynamics, sp->index, sp->vel_pct);
            if (sp->second)
                continue; /* its notes wait for the first part's */
            build_voicings(plan, song, p);
            /* a pattern with variants changes enough from bar to bar already, and a picked line is a tune:
             * turning its chords over would change all of it, so it has its moves alone */
            if (sp->varied && !sc_band_comp_patterns[sp->index].variants &&
                !(sc_band_comp_patterns[sp->index].flags & SC_BAND_PAT_LINE))
                turn_voicings(plan, song, p);
            build_shift(plan, song, p);
        } else if (st->role == SC_SEAT_BASS && entry < SC_BAND_BASS_COUNT) {
            sp->play = SC_BAND_PLAY_BASS;
            sp->index = bass_line(plan, song, (uint8_t)entry, st->take_seed, bare);
            if (bare)
                sc_band_dynamics_line(&sp->dynamics, &plan->bass[sp->index], sp->vel_pct);
            else
                sc_band_dynamics_bass(&sp->dynamics, (uint8_t)entry, sp->vel_pct);
        } else if (st->role == SC_SEAT_DRUMS && entry < SC_BAND_DRUM_COUNT) {
            sp->play = SC_BAND_PLAY_DRUMS;
            build_drummer(&sp->drummer, song, p, plan->tl.total_ticks);
            if (bare) {
                sp->play = SC_BAND_PLAY_BARE_DRUMS;
                sc_band_bare_drums_build(&sp->take.bare, &sp->drummer);
                continue;
            }
            sc_band_take_drums(&sp->take.drums, &sp->drummer);
        } else if (st->role == SC_SEAT_SECTION) {
            sp->play = SC_BAND_PLAY_PAD;
            sc_band_dynamics_held(&sp->dynamics);
            if (entry == 1 || entry == 2)
                sp->drone = (uint8_t)sc_band_pc_at_or_above(key_note(song, entry == 2), DRONE_LO);
        }
    }
    if (same && wants_placeholder(plan, song, keys))
        sc_harmony_plan_build_same(&plan->placeholder, song);
    for (int p = 0; p < SC_MAX_SEATS; ++p)
        if (plan->seat[p].play == SC_BAND_PLAY_COMP && plan->seat[p].second) {
            build_second(plan, song, p);
            build_shift(plan, song, p);
        }
    for (int p = 0; p < SC_MAX_SEATS; ++p) /* pads sit above the chords, so they come last */
        if (plan->seat[p].play == SC_BAND_PLAY_PAD) {
            build_pad(plan, song, p);
            if (plan->seat[p].varied && song->seats[p].feel.busy != SC_BUSY_BARE)
                turn_voicings(plan, song, p);
            for (int i = 0; plan->seat[p].drone && i < SC_MAX_CHORDS; ++i) /* one voice for one pitch */
                drop_note(&plan->seat[p].voicing[i], plan->seat[p].drone);
        }
}

void sc_band_plan_build(sc_band_plan *plan, const sc_song *song) { plan_build(plan, song, false); }
void sc_band_plan_build_same(sc_band_plan *plan, const sc_song *song) { plan_build(plan, song, true); }

/* ---- Per step ---------------------------------------------------------------------------- */

static uint16_t velocity(int pct, int scale_pct)
{
    int v = pct * scale_pct;
    if (v > 10000) v = 10000;
    return (uint16_t)((uint32_t)v * 65535u / 10000u);
}

static int put_chord(const sc_band_voicing *v, int32_t tick, int32_t length, uint16_t vel,
                     uint8_t accent, sc_note *out, int n, int max)
{
    for (int i = 0; i < v->count && n < max; ++i, ++n) {
        sc_note *nt = &out[n];
        memset(nt, 0, sizeof *nt);
        nt->tick = tick;
        nt->length_ticks = length;
        nt->velocity = vel;
        nt->pitch = v->midi[i];
        nt->voice_index = (uint8_t)i;
        nt->voice_count = v->count;
        nt->accent = accent;
        nt->flags = (uint8_t)((tick == 0 ? SC_NOTE_ANCHOR : 0) | (accent == 0 ? SC_NOTE_GHOST : 0));
    }
    return n;
}

static void full_length(sc_note *notes, int n)
{
    for (int i = 0; i < n; ++i)
        notes[i].flags |= SC_NOTE_FULL;
}

/* The whole chord on one voice. */
static int put_arp(const sc_band_voicing *v, uint8_t rate, int32_t tick, int32_t length, uint16_t vel,
                   uint8_t accent, sc_note *out, int n, int max)
{
    sc_arp arp;
    const int low = sc__arp_fold(&arp, v->midi, v->count, rate);
    if (low < 0 || n >= max)
        return n;
    const sc_band_voicing one = { 1, { (uint8_t)low } };
    n = put_chord(&one, tick, length, vel, accent, out, n, max);
    out[n - 1].arp = arp;
    return n;
}

/* A chord without a third or a seventh plays its whole voicing for a shell. */
static bool chord_has_shell(const uint8_t *iv, int n)
{
    bool third = false, seventh = false;
    for (int i = 0; i < n; ++i) {
        third = third || iv[i] == 3 || iv[i] == 4;
        seventh = seventh || iv[i] == 10 || iv[i] == 11;
    }
    return third && seventh;
}

/* The notes of one comp hit, before its octave. */
static void target_notes(const sc_band_plan *plan, const sc_band_seat_plan *sp,
                         const sc_harmony_frame *f, int richness, uint8_t target, uint8_t artic,
                         int slot, sc_band_voicing *out)
{
    const sc_band_voicing *v = &sp->voicing[slot];
    const int n_v = v->count;
    if (sp->second && (target == SC_BAND_T_SHELL || target == SC_BAND_T_ROOT5))
        target = SC_BAND_T_CHORD; /* those have places of their own, in the first part's way */
    if (sp->second && target == SC_BAND_T_PEDAL)
        target = SC_BAND_T_LOW;
    if (target == SC_BAND_T_LOW2 || target == SC_BAND_T_PAIR) {
        out->count = 0;
        if (n_v == 0)
            return;
        if (target == SC_BAND_T_LOW2) {
            insert(out, v->midi[n_v > 1 ? 1 : 0]);
            return;
        }
        int k = n_v - 2;
        while (k > 0 && v->midi[n_v - 1] - v->midi[k] < 3)
            --k;
        insert(out, v->midi[n_v - 1]);
        if (k >= 0)
            insert(out, v->midi[k]);
        return;
    }
    /* Patterns written for a strummed instrument keep their rhythm; their low power-chord
     * strums play the seat's voicing. */
    if ((sc_band_comp_patterns[sp->index].flags & SC_BAND_PAT_RETARGET) &&
        target == SC_BAND_T_ROOT5 && (artic == SC_BAND_A_STAB || artic == SC_BAND_A_CHUG))
        target = SC_BAND_T_CHORD;
    if (target == SC_BAND_T_CHORD || target == SC_BAND_T_ARP || (target == SC_BAND_T_SHELL && sp->keys)) {
        *out = *v;
        return;
    }
    uint8_t iv[SC_BAND_MAX_TONES];
    uint16_t allowed;
    int n = chord_tones(f, richness, iv, &allowed);
    sc_band_comp_target(target, v, f->root_pc, iv, n, plan->lift != 0, out);
    if (target == SC_BAND_T_SHELL) /* a shell always brings a ninth, stated or not */
        filter(out, f->root_pc, (uint16_t)(allowed | 1u), -1, 2);
    if (target == SC_BAND_T_SHELL && (sp->turned & (1u << slot)) && chord_has_shell(iv, n))
        sc_band_turn_voicing(out, 0, 52, 76, 0);
    if (target == SC_BAND_T_ROOT5 && out->count == 2)
        out->midi[1] = (uint8_t)(out->midi[0] + own_fifth(f));
}

static void hit_notes(const sc_band_plan *plan, const sc_band_seat_plan *sp, const sc_harmony_frame *f,
                      int richness, uint8_t target, uint8_t artic, int slot, sc_band_voicing *out)
{
    target_notes(plan, sp, f, richness, target, artic, slot, out);
    for (int i = 0; sp->shift && i < out->count; ++i)
        out->midi[i] = (uint8_t)(out->midi[i] + sp->shift);
}

static int comp_notes(const sc_band_plan *plan, const sc_song *song, int seat, int64_t from,
                      int64_t to, sc_note *out, int max)
{
    const sc_band_seat_plan *sp = &plan->seat[seat];
    sc_band_comp_hit hit[SC_BAND_COMP_MAX_PER_STEP];
    int hits = sc_band_comp_hits_edited(&plan->tl, sp->index, sp->variant,
                                        &sp->take.comp, plan->min_length,
                                        from, to, hit, SC_BAND_COMP_MAX_PER_STEP);
    int richness = sc_seat_richness(song, seat), n = 0;
    bool retarget = (sc_band_comp_patterns[sp->index].flags & SC_BAND_PAT_RETARGET) != 0;
    for (int i = 0; i < hits; ++i) {
        const sc_band_comp_hit *h = &hit[i];
        sc_band_voicing v;
        hit_notes(plan, sp, &song->frames[h->slot], richness, h->target, h->artic, h->slot, &v);
        int pct = h->vel_pct;
        uint8_t accent = h->accent;
        if (retarget && h->artic == SC_BAND_A_CHUCK) { /* a muted strum: a soft short stab */
            pct = sc_band_vel_tier_pct[accent == 2 ? 1 : 0];
            accent = accent == 2 ? 1 : 0;
        }
        const int first = n;
        const uint16_t vel = velocity(pct, sp->vel_pct);
        n = h->target == SC_BAND_T_ARP
                ? put_arp(&v, song->seats[seat].feel.arp_rate, h->tick, h->length, vel, accent, out, n, max)
                : put_chord(&v, h->tick, h->length, vel, accent, out, n, max);
        if (h->artic == SC_BAND_A_CUT || h->artic == SC_BAND_A_LONG)
            full_length(out + first, n - first);
    }
    return n;
}

/* The drone of a pad from `tick` to the loop end: struck once a loop, at its start. */
static int put_drone(const sc_band_plan *plan, const sc_band_seat_plan *sp, int32_t tick, sc_note *out,
                     int n, int max)
{
    const sc_band_voicing v = { 1, { sp->drone } };
    const int first = n;
    n = put_chord(&v, tick, plan->tl.total_ticks - tick, velocity(PAD_VEL_PCT, sp->vel_pct), 1, out, n, max);
    full_length(out + first, n - first);
    return n;
}

static int pad_notes(const sc_band_plan *plan, const sc_song *song, int seat, int64_t from, int64_t to, sc_note *out,
                     int max)
{
    const sc_band_seat_plan *sp = &plan->seat[seat];
    const sc_band_timeline *tl = &plan->tl;
    int n = 0;
    if (sp->drone && from <= 0 && to > 0)
        n = put_drone(plan, sp, 0, out, n, max);
    for (int i = 0; i < tl->count; ++i) {
        const sc_band_window *w = &tl->win[i];
        if (w->start < from || w->start >= to || (w->flags & SC_BAND_WIN_CONTINUES))
            continue;
        int32_t end = w->flags & SC_BAND_WIN_WRAPPED ? tl->total_ticks + tl->win[0].end : w->end;
        const uint16_t vel = velocity(PAD_VEL_PCT, sp->vel_pct);
        n = sp->arps ? put_arp(&sp->voicing[w->slot], song->seats[seat].feel.arp_rate, w->start,
                               end - w->start, vel, 1, out, n, max)
                     : put_chord(&sp->voicing[w->slot], w->start, end - w->start, vel, 1, out, n, max);
    }
    return n;
}

/* A chord may start at a place no triplet part has written: a push puts it straight 8ths or 16ths
 * ahead of its beat, the lengths of the chords before it anywhere on the 16ths. The bass and the
 * chords swing that place as a held chord does, so they land there together. A start on a beat stays
 * where it is either way. */
static bool chord_start(const sc_band_timeline *tl, int64_t tick)
{
    for (int i = 0; tl && i < tl->count; ++i)
        if (tl->win[i].start == tick)
            return true;
    return false;
}

/* Swings starts and ends. An end at or past the loop end belongs to the next pass and is
 * warped on that pass's grid: a loop may end in the middle of a swung pair, and a held
 * chord must still end exactly where the next pass begins. `chords`: the chord starts the part
 * follows, NULL for the drums, which play through them. */
static void swing_notes(const sc_band_plan *plan, const sc_song *song, bool triplets,
                        const sc_band_timeline *chords, sc_note *notes, int n)
{
    const int64_t total = plan->tl.total_ticks;
    for (int i = 0; i < n; ++i) {
        sc_note *nt = &notes[i];
        int64_t end = nt->tick + nt->length_ticks, base = end >= total ? total : 0;
        const bool on_end = triplets && !chord_start(chords, end - base);
        const bool on_start = triplets && !chord_start(chords, nt->tick);
        end = base + played_tick(song, plan->swing, on_end, end - base);
        const int64_t start = played_tick(song, plan->swing, on_start, nt->tick);
        if (triplets && !on_start && on_end) { /* a short note keeps its length, clear of what follows */
            const int64_t next = sc_band_on_triplet((int32_t)nt->tick) + SC_PPQ / 3;
            const int64_t third = played_tick(song, plan->swing, true, next);
            const int w = sc_band_window_at(chords, nt->tick);
            const int64_t stop = w < 0 ? third : played_tick(song, plan->swing, false, chords->win[w].end);
            int64_t least = start + nt->length_ticks;
            least = least < third ? least : third;
            least = least < stop ? least : stop;
            if (end < least)
                end = least;
        }
        nt->tick = start;
        nt->length_ticks = end > nt->tick ? (int32_t)(end - nt->tick) : 1;
    }
}

static void scale_velocity(sc_note *notes, int n, uint8_t pct)
{
    for (int i = 0; i < n; ++i) {
        uint32_t v = (uint32_t)notes[i].velocity * pct / 100u;
        notes[i].velocity = (uint16_t)(v > 65535u ? 65535u : v);
    }
}

/* Velocities of a pitched seat, from what is written to what is played. Ticks as written. */
static void play_velocities(const sc_band_plan *plan, int seat, sc_note *notes, int n)
{
    const sc_band_dynamics *d = &plan->seat[seat].dynamics;
    if (sc_band_dynamics_on(d))
        sc_band_dynamics_apply(d, &plan->tl, notes, n);
}

static void finish_feel(const sc_band_plan *plan, const sc_song *song, int seat, sc_note *notes, int n)
{
    const sc_feel *feel = &song->seats[seat].feel;
    if (sc_band_dynamics_on(&plan->seat[seat].dynamics))
        sc_feel_lengths(feel, notes, n);
    else
        sc_feel_dynamics(feel, notes, n);
}

int sc_band_seat_notes(const sc_band_plan *plan, const sc_song *song, int seat, int64_t from,
                       int64_t to, uint32_t sample_rate, sc_note *out, int max)
{
    const sc_band_seat_plan *sp = &plan->seat[seat];
    bool swings = true, triplets = false;
    int n = 0;

    switch (sp->play) {
    case SC_BAND_PLAY_DRUMS:
        /* The drummer has its own timing and velocity variation: no feel on top. */
        n = sc_band_drums_notes_edited(&sp->drummer, &sp->take.drums, from, to, out, max);
        sc_band_touch_accents(&sp->touch, out, n);
        sc_band_touch_drums(&sp->touch, &sp->drummer, &sp->take.drums, false, out, n, sample_rate);
        scale_velocity(out, n, sp->vel_pct);
        swing_notes(plan, song, !sc_band_drums_swings(sp->drummer.groove), NULL, out, n);
        return sc_band_drums_unroll(out, n, sample_rate, max);
    case SC_BAND_PLAY_BARE_DRUMS:
        n = sc_band_bare_drums_notes(&sp->take.bare, &sp->drummer, from, to, out, max);
        sc_band_touch_accents(&sp->touch, out, n);
        sc_band_touch_drums(&sp->touch, &sp->drummer, NULL, false, out, n, sample_rate);
        scale_velocity(out, n, sp->vel_pct);
        swing_notes(plan, song, !sc_band_drums_swings(sp->drummer.groove), NULL, out, n);
        return n;
    case SC_BAND_PLAY_COMP:
        n = comp_notes(plan, song, seat, from, to, out, max);
        swings = !(sc_band_comp_patterns[sp->index].flags & SC_BAND_PAT_NO_SWING);
        triplets = sc_band_comp_patterns[sp->index].div == 3;
        break;
    case SC_BAND_PLAY_BASS:
        n = sc_band_bass_plan_notes(&plan->bass[sp->index], from, to, out, max);
        for (int i = 0; i < n; ++i)
            out[i].velocity = velocity(sc_band_vel_tier_pct[out[i].accent], sp->vel_pct);
        /* written on triplets: where a swung band meets already */
        triplets = sc_band_bass_figures[plan->bass_figure[sp->index]].div == 3;
        break;
    case SC_BAND_PLAY_PAD:
    case SC_BAND_PLAY_HOLD:
        n = pad_notes(plan, song, seat, from, to, out, max);
        break;
    default:
        return 0;
    }

    play_velocities(plan, seat, out, n);
    sc_band_touch_notes(&sp->touch, out, n, sample_rate); /* reads ticks as written */
    if (swings || triplets)
        swing_notes(plan, song, triplets, &plan->tl, out, n);
    for (int i = 0; i < n; ++i)
        out[i].seat = (uint8_t)seat;
    finish_feel(plan, song, seat, out, n);
    return n;
}

bool sc_band_bass_is_pedal(const sc_band_plan *plan, int seat)
{
    const sc_band_seat_plan *sp = &plan->seat[seat];
    return sp->play == SC_BAND_PLAY_BASS && pedal_figure(plan->bass_figure[sp->index]);
}

bool sc_band_holds(const sc_band_plan *plan, int seat)
{
    const sc_band_seat_plan *sp = &plan->seat[seat];
    if (sp->play != SC_BAND_PLAY_BASS)
        return sp->play == SC_BAND_PLAY_PAD && sp->drone;
    const sc_band_bass_figure *f = &sc_band_bass_figures[plan->bass_figure[sp->index]];
    for (int i = 0; i < f->steps; ++i)
        if (sc_band_bass_steps[f->offset + i].flags & SC_BAND_B_TIE)
            return true;
    return false;
}

/* The note of a line that was struck before `tick` and sounds at it, or NULL. */
static const sc_band_bass_note *ringing(const sc_band_bass_plan *line, int64_t tick)
{
    for (int i = 0; i < line->count && line->note[i].tick < tick; ++i)
        if (line->note[i].tick + line->note[i].length > tick)
            return &line->note[i];
    return NULL;
}

int sc_band_held_over(const sc_band_plan *plan, const sc_song *song, int seat, int64_t tick,
                      sc_note *out, int max)
{
    const sc_band_seat_plan *sp = &plan->seat[seat];
    const int64_t total = plan->tl.total_ticks;
    int n = 0;
    if (tick <= 0 || tick >= total)
        return 0;
    if (sp->play == SC_BAND_PLAY_BASS) {
        const sc_band_bass_note *b = ringing(&plan->bass[sp->index], tick);
        if (b) {
            const int64_t end = b->tick + b->length < total ? b->tick + b->length : total;
            const sc_band_voicing v = { 1, { b->pitch } };
            n = put_chord(&v, (int32_t)tick, (int32_t)(end - tick),
                          velocity(sc_band_vel_tier_pct[b->tier], sp->vel_pct), b->tier, out, n, max);
            if (b->hold & SC_BAND_B_TIE)
                full_length(out, n);
        }
    } else if (sp->play == SC_BAND_PLAY_PAD) {
        const int w = sc_band_window_at(&plan->tl, tick);
        if (sp->drone)
            n = put_drone(plan, sp, (int32_t)tick, out, n, max);
        if (w >= 0 && plan->tl.win[w].start < tick)
            n = put_chord(&sp->voicing[plan->tl.win[w].slot], (int32_t)tick,
                          (int32_t)(plan->tl.win[w].end - tick), velocity(PAD_VEL_PCT, sp->vel_pct), 1,
                          out, n, max);
    }
    for (int i = 0; i < n; ++i)
        out[i].seat = (uint8_t)seat;
    play_velocities(plan, seat, out, n);
    finish_feel(plan, song, seat, out, n);
    return n;
}

/* Where the seat plays by itself again after `tick`, at most `end`. */
static int64_t next_note(const sc_band_plan *plan, const sc_song *song, int seat, int64_t tick,
                         int64_t end, uint32_t sample_rate)
{
    sc_note note[SC_MAX_CHORD_NOTES * 4];
    for (int64_t t = tick + SC_STEP_TICKS; t < end; t += SC_STEP_TICKS)
        if (sc_band_seat_notes(plan, song, seat, t, t + SC_STEP_TICKS, sample_rate, note,
                               SC_MAX_CHORD_NOTES * 4) > 0)
            return note[0].tick < end ? note[0].tick : end;
    return end;
}

int sc_band_strike(const sc_band_plan *plan, const sc_song *song, int seat, int64_t tick,
                   uint32_t sample_rate, sc_note *out, int max)
{
    const sc_band_seat_plan *sp = &plan->seat[seat];
    const sc_seat *st = &song->seats[seat];
    const int w = sc_band_window_at(&plan->tl, tick);
    if (w < 0 || sp->play == SC_BAND_PLAY_REST)
        return 0;
    const int slot = plan->tl.win[w].slot;
    int64_t end = plan->tl.win[w].end;
    bool tied = false;
    sc_band_voicing v = { 0, { 0 } };
    const bool own = sp->play == SC_BAND_PLAY_PLACEHOLDER;
    if (st->role == SC_SEAT_BASS) {
        v.count = 1;
        v.midi[0] = (uint8_t)(own ? plan->placeholder.bass_root[slot]
                                  : sc_band_bass_root(song->frames[slot].bass_pc, 0));
        const sc_band_bass_note *held = !own && sc_band_holds(plan, seat)
                                            ? ringing(&plan->bass[sp->index], tick) : NULL;
        if (held) { /* it has been struck long ago and is due for longer than this chord */
            v.midi[0] = held->pitch;
            tied = (held->hold & SC_BAND_B_TIE) != 0;
            end = held->tick + held->length < plan->tl.total_ticks ? held->tick + held->length
                                                                  : plan->tl.total_ticks;
        } else if (sc_band_bass_is_pedal(plan, seat) && !song->frames[slot].bass_iv) {
            const uint8_t figure = plan->bass_figure[sp->index];
            bool fifth = false;
            for (int i = sc_band_bass_figures[figure].steps - 1; i >= 0; --i) {
                const uint8_t fl = sc_band_bass_steps[sc_band_bass_figures[figure].offset + i].flags;
                fifth = fl ? (fl & SC_BAND_B_FIFTH) != 0 : fifth; /* as its first note */
            }
            v.midi[0] = (uint8_t)sc_band_bass_root(key_note(song, fifth), 0);
        }
    } else if (own && st->role == SC_SEAT_CHORDS) {
        v.count = plan->placeholder.voice_count[slot];
        memcpy(v.midi, plan->placeholder.voicing[slot], sizeof v.midi);
    } else if (!own) {
        sc_band_seat_voicing(plan, seat, slot, &v);
    }
    if (own) { /* it plays by halves and bars, counted from its chord */
        const int64_t every = st->role == SC_SEAT_BASS ? 2 * SC_PPQ : SC_TICKS_PER_BAR;
        const int64_t start = plan->tl.win[w].slot_start, line = start + ((tick - start) / every + 1) * every;
        end = line < end ? line : end;
        const int n = put_chord(&v, (int32_t)tick, (int32_t)(end - tick), 0, 1, out, 0, max);
        for (int i = 0; i < n; ++i)
            out[i].seat = (uint8_t)seat;
        sc_feel_apply(&st->feel, out, n, st->take_seed, sample_rate);
        return n;
    }
    end = next_note(plan, song, seat, tick, end, sample_rate);
    const int pct = st->role == SC_SEAT_SECTION ? PAD_VEL_PCT : sc_band_vel_tier_pct[1];
    const uint16_t vel = velocity(pct, sp->vel_pct);
    int n = sp->arps ? put_arp(&v, st->feel.arp_rate, (int32_t)tick, (int32_t)(end - tick), vel, 1, out, 0, max)
                           : put_chord(&v, (int32_t)tick, (int32_t)(end - tick), vel, 1, out, 0, max);
    if (tied)
        full_length(out, n);
    if (sp->play == SC_BAND_PLAY_PAD && sp->drone)
        n = put_drone(plan, sp, (int32_t)tick, out, n, max);
    play_velocities(plan, seat, out, n);
    sc_band_touch_notes(&sp->touch, out, n, sample_rate);
    for (int i = 0; i < n; ++i)
        out[i].seat = (uint8_t)seat;
    finish_feel(plan, song, seat, out, n);
    return n;
}

/* ---- Fills on demand ------------------------------------------------------------------- */

int64_t sc_band_song_tick(const sc_song *song, int64_t tick)
{
    return played_tick(song, song_swing(song), false, tick);
}

int64_t sc_band_live_tick(const sc_song *song, int seat, int64_t tick)
{
    const int groove = song->seats[seat].feel.pattern - 1;
    return played_tick(song, song_swing(song), !sc_band_drums_swings(groove), tick);
}

int sc_band_live_fill(const sc_song *song, int seat, int64_t from, int64_t first, int64_t end,
                      bool bar_line, int energy, uint32_t sample_rate, sc_note *out, int max)
{
    sc_band_drummer d;
    sc_band_touch touch;
    memset(&d, 0, sizeof d);
    if (max < 2)
        return 0;
    const int64_t total = sc__song_total_ticks(song);
    build_drummer(&d, song, seat, (int32_t)total);
    int n = sc_band_drums_live_fill(&d, from, first, end, energy, out, max - 2);
    sc_band_touch_build(&touch, song, seat);
    sc_band_touch_drums(&touch, &d, NULL, true, out, n, sample_rate);
    bool rolls = false;
    for (int i = 0; i < n; ++i) {
        const int64_t stop = out[i].tick + out[i].length_ticks;
        out[i].tick = sc_band_live_tick(song, seat, out[i].tick);
        if (!out[i].roll)
            continue;
        rolls = true; /* its hits share the time from where it starts to where it ends as played */
        out[i].length_ticks = (int32_t)((stop < total ? sc_band_live_tick(song, seat, stop) : total) - out[i].tick);
    }
    if (rolls) { /* only an own fill has some, and it has room for all its hits */
        sc_note written[SC_BAND_FILL_HITS_MAX + 4]; /* a kick on every beat may be added */
        const int count = n < (int)(sizeof written / sizeof written[0]) ? n : (int)(sizeof written / sizeof written[0]);
        memcpy(written, out, (size_t)count * sizeof written[0]);
        n = 0;
        for (int i = 0; i < count && n < max - 2; ++i) {
            out[n] = written[i];
            n += sc_band_drums_unroll(out + n, 1, sample_rate, max - 2 - n);
        }
    }
    n += sc_band_drums_landing(&d, end, bar_line, energy, out + n);
    scale_velocity(out, n, tier_vel_pct(&song->seats[seat]));
    return n;
}

sc_band_press sc_band_live_press(const sc_song *song, int seat, int64_t first, int64_t end, int energy)
{
    sc_band_drummer d;
    memset(&d, 0, sizeof d);
    build_drummer(&d, song, seat, (int32_t)sc__song_total_ticks(song));
    return sc_band_drums_press(&d, first, end, energy);
}
