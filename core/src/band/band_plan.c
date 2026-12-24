/* The band plan and its per-step reader. See band_plan.h. */
#include "band_plan.h"

#include "../sc_internal.h"
#include "band_feel.h"
#include "band_theory.h"

#include <string.h>

#define PIN_LO 60 /* a pinned top note is folded into this range */
#define PIN_HI 88
#define ANCHOR_CENTER 55 /* at the top of the form a voicing this far off its register */
#define ANCHOR_DRIFT  5  /* centre starts afresh */
#define PAD_VEL_PCT 78
#define MIN_HIT_S   0.06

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

    for (int i = 0; i < plan->tl.count; ++i) {
        const sc_band_window *w = &plan->tl.win[i];
        if (w->flags & SC_BAND_WIN_WRAPPED)
            continue;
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
    }
}

static void build_voicings(sc_band_plan *plan, const sc_song *song, int seat)
{
    sc_band_voicing lead = { 0, { 0 } };
    lead_pass(plan, song, seat, &lead);
    /* The loop goes round: lead the first chord from the last one, unless the line has
     * drifted away from its register, in which case the top of the form starts afresh. */
    if (lead.count >= 2 && iabs(lead.midi[1] - ANCHOR_CENTER) <= ANCHOR_DRIFT)
        lead_pass(plan, song, seat, &lead);
}

/* Chord notes the pad has to stay clear of: what the first chords seat plays. */
static bool chords_voicing(const sc_band_plan *plan, int chords_seat, int slot,
                           sc_band_voicing *out)
{
    if (chords_seat < 0)
        return false;
    if (plan->seat[chords_seat].play == SC_BAND_PLAY_COMP) {
        *out = plan->seat[chords_seat].voicing[slot];
    } else {
        memset(out, 0, sizeof *out);
        out->count = plan->placeholder.voice_count[slot];
        memcpy(out->midi, plan->placeholder.voicing[slot], sizeof out->midi);
    }
    return out->count > 0;
}

static void build_pad(sc_band_plan *plan, const sc_song *song, int seat)
{
    int chords_seat = sc_song_find_seat(song, SC_SEAT_CHORDS);
    int richness = sc_seat_richness(song, seat);
    for (int i = 0; i < plan->tl.count; ++i) {
        const sc_band_window *w = &plan->tl.win[i];
        if (w->flags & SC_BAND_WIN_WRAPPED)
            continue;
        const sc_harmony_frame *f = &song->frames[w->slot];
        uint8_t iv[SC_BAND_MAX_TONES];
        uint16_t allowed;
        int n = chord_tones(f, richness, iv, &allowed);
        sc_band_voicing comp, pad;
        bool has_comp = chords_voicing(plan, chords_seat, w->slot, &comp);
        sc_band_voice_pad(f->root_pc, iv, n, has_comp ? &comp : NULL, &pad);
        if (pad.count == 0) { /* the comp has them all: its voices above the lowest */
            if (!has_comp)
                sc_band_voice_chord(f->root_pc, iv, n,
                                    &sc_band_templates[SC_BAND_VT_SPREAD_LIFT], &comp);
            for (int k = comp.count > 1 ? 1 : 0; k < comp.count; ++k)
                insert(&pad, comp.midi[k]);
        }
        int top = pinned_note(&song->chords[w->slot], f);
        if (top >= 0) { /* a pinned top stays the highest note of the band's chord */
            sc_band_voicing r = { 0, { 0 } };
            for (int k = pad.count - 1; k >= 0; --k)
                insert(&r, pad.midi[k] < top ? pad.midi[k] : below(top, pad.midi[k] % 12));
            pad = r;
        }
        plan->seat[seat].voicing[w->slot] = pad;
    }
}

/* ---- Bass --------------------------------------------------------------------------- */

/* Fits a line to what the chords state: a slash bass is played on the first strike of its
 * chord (on every strike when it is no chord tone, spec B6), and a figure's perfect fifth
 * becomes the chord's own where that is altered. The walking line needs no such fix: it
 * picks from the chord tones, and its approach notes belong to the next chord. */
static void fit_bass(sc_band_plan *plan, const sc_song *song, sc_band_bass_plan *line,
                     uint8_t figure)
{
    bool struck[SC_MAX_CHORDS] = { false };
    const sc_band_timeline *tl = &plan->tl;
    bool walking = sc_band_bass_figures[figure].generator == SC_BAND_GEN_WALKING;
    bool wrapped = tl->count > 0 && (tl->win[tl->count - 1].flags & SC_BAND_WIN_WRAPPED);
    /* A first chord pushed across the seam strikes at the end of the loop. */
    int first = 0;
    while (wrapped && first < line->count && line->note[first].tick < tl->win[tl->count - 1].start)
        ++first;
    for (int k = 0; k < line->count; ++k) {
        sc_band_bass_note *b = &line->note[(first + k) % line->count];
        int i = sc_band_window_at(tl, b->tick);
        if (i < 0)
            continue;
        const sc_harmony_frame *f = &song->frames[tl->win[i].slot];
        bool strike = !struck[tl->win[i].slot];
        struck[tl->win[i].slot] = true;
        if (f->bass_iv != 0 && (strike || (f->flags & SC_HF_BASS_NONCHORD)))
            b->pitch = (uint8_t)sc_band_bass_nearest(f->bass_pc, b->pitch);
        else if (!walking && mod12(b->pitch - f->root_pc) == 7)
            b->pitch = (uint8_t)(b->pitch + own_fifth(f) - 7);
    }
}

static uint8_t bass_line(sc_band_plan *plan, const sc_song *song, uint8_t figure, uint32_t seed)
{
    for (uint8_t i = 0; i < plan->bass_count; ++i)
        if (plan->bass_figure[i] == figure && plan->bass_seed[i] == seed)
            return i;
    if (plan->bass_count >= SC_BAND_MAX_BASS_PLANS)
        return 0;
    uint8_t i = plan->bass_count++;
    plan->bass_figure[i] = figure;
    plan->bass_seed[i] = seed;
    sc_band_bass_plan_build(&plan->bass[i], &plan->tl, song->frames, figure, seed);
    fit_bass(plan, song, &plan->bass[i], figure);
    return i;
}

/* ---- Build ---------------------------------------------------------------------------- */

static void build_drummer(sc_band_drummer *d, const sc_seat *st, int seat, int32_t loop_ticks)
{
    d->loop_ticks = loop_ticks;
    d->seed = st->take_seed;
    d->snare_us = d->xstick_us = (int16_t)(st->feel.timing_ms * 1000 > INT16_MAX ? INT16_MAX
                                             : st->feel.timing_ms * 1000 < INT16_MIN ? INT16_MIN
                                             : st->feel.timing_ms * 1000);
    d->groove = (uint8_t)(st->feel.pattern - 1);
    d->seat = (uint8_t)seat;
    d->human_pct = (uint8_t)(st->feel.loose_ms >= 8 ? 100 : st->feel.loose_ms * 100 / 8);
    d->flags = SC_BAND_DRUMS_CRASH_WRAP; /* the loop is circular */
}

void sc_band_plan_build(sc_band_plan *plan, const sc_song *song)
{
    memset(plan, 0, sizeof *plan);
    sc_harmony_plan_build(&plan->placeholder, song);
    sc_band_timeline_build(&plan->tl, song);
    plan->lift = sc_song_bass_playing(song) ? 1u : 0u;
    plan->swing = sc_band_swing_from_pct(song->swing_pct);
    plan->min_length = (int32_t)(MIN_HIT_S * sc__song_bpm(song) / 60.0 * SC_PPQ + 0.5);

    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        const sc_seat *st = &song->seats[p];
        sc_band_seat_plan *sp = &plan->seat[p];
        int entry = st->feel.pattern - 1;
        if (!st->enabled || entry < 0)
            continue;
        sp->vel_pct = sc_band_tier_vel_pct[st->feel.busy < 34 ? SC_BAND_TIER_SPARSE
                                           : st->feel.busy < 67 ? SC_BAND_TIER_GROOVE
                                                                : SC_BAND_TIER_FULL];
        if (st->role == SC_SEAT_CHORDS && entry < SC_BAND_COMP_COUNT) {
            sp->play = SC_BAND_PLAY_COMP;
            sp->index = (uint8_t)entry;
            sp->keys = st->feel.voicing == VOICING_KEYS;
            sc_band_comp_variants(sp->index, st->take_seed, (uint8_t)p, plan->tl.total_ticks,
                                  sp->variant);
            build_voicings(plan, song, p);
        } else if (st->role == SC_SEAT_BASS && entry < SC_BAND_BASS_COUNT) {
            sp->play = SC_BAND_PLAY_BASS;
            sp->index = bass_line(plan, song, (uint8_t)entry, st->take_seed);
        } else if (st->role == SC_SEAT_DRUMS && entry < SC_BAND_DRUM_COUNT) {
            sp->play = SC_BAND_PLAY_DRUMS;
            build_drummer(&sp->drummer, st, p, plan->tl.total_ticks);
        } else if (st->role == SC_SEAT_SECTION) {
            sp->play = SC_BAND_PLAY_PAD;
        }
    }
    for (int p = 0; p < SC_MAX_SEATS; ++p) /* pads sit above the chords, so they come last */
        if (plan->seat[p].play == SC_BAND_PLAY_PAD)
            build_pad(plan, song, p);
}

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

/* The notes of one comp hit. */
static void hit_notes(const sc_band_plan *plan, const sc_band_seat_plan *sp,
                      const sc_harmony_frame *f, int richness, const sc_band_comp_hit *h,
                      sc_band_voicing *out)
{
    const sc_band_voicing *v = &sp->voicing[h->slot];
    uint8_t target = h->target;
    /* Patterns written for a strummed instrument keep their rhythm; their low power-chord
     * strums play the seat's voicing. */
    if ((sc_band_comp_patterns[sp->index].flags & SC_BAND_PAT_RETARGET) &&
        target == SC_BAND_T_ROOT5 && (h->artic == SC_BAND_A_STAB || h->artic == SC_BAND_A_CHUG))
        target = SC_BAND_T_CHORD;
    if (target == SC_BAND_T_CHORD || (target == SC_BAND_T_SHELL && sp->keys)) {
        *out = *v;
        return;
    }
    uint8_t iv[SC_BAND_MAX_TONES];
    uint16_t allowed;
    int n = chord_tones(f, richness, iv, &allowed);
    sc_band_comp_target(target, v, f->root_pc, iv, n, plan->lift != 0, out);
    if (target == SC_BAND_T_SHELL) /* a shell always brings a ninth, stated or not */
        filter(out, f->root_pc, (uint16_t)(allowed | 1u), -1, 2);
    if (target == SC_BAND_T_ROOT5 && out->count == 2)
        out->midi[1] = (uint8_t)(out->midi[0] + own_fifth(f));
}

static int comp_notes(const sc_band_plan *plan, const sc_song *song, int seat, int64_t from,
                      int64_t to, sc_note *out, int max)
{
    const sc_band_seat_plan *sp = &plan->seat[seat];
    sc_band_comp_hit hit[SC_BAND_COMP_MAX_PER_STEP];
    int hits = sc_band_comp_hits(&plan->tl, sp->index, sp->variant, plan->min_length, from, to,
                                 hit, SC_BAND_COMP_MAX_PER_STEP);
    int richness = sc_seat_richness(song, seat), n = 0;
    bool retarget = (sc_band_comp_patterns[sp->index].flags & SC_BAND_PAT_RETARGET) != 0;
    for (int i = 0; i < hits; ++i) {
        const sc_band_comp_hit *h = &hit[i];
        sc_band_voicing v;
        hit_notes(plan, sp, &song->frames[h->slot], richness, h, &v);
        int pct = h->vel_pct;
        uint8_t accent = h->accent;
        if (retarget && h->artic == SC_BAND_A_CHUCK) { /* a muted strum: a soft short stab */
            pct = sc_band_vel_tier_pct[accent == 2 ? 1 : 0];
            accent = accent == 2 ? 1 : 0;
        }
        n = put_chord(&v, h->tick, h->length, velocity(pct, sp->vel_pct), accent, out, n, max);
    }
    return n;
}

static int pad_notes(const sc_band_plan *plan, int seat, int64_t from, int64_t to, sc_note *out,
                     int max)
{
    const sc_band_seat_plan *sp = &plan->seat[seat];
    const sc_band_timeline *tl = &plan->tl;
    int n = 0;
    for (int i = 0; i < tl->count; ++i) {
        const sc_band_window *w = &tl->win[i];
        if (w->start < from || w->start >= to || (w->flags & SC_BAND_WIN_CONTINUES))
            continue;
        int32_t end = w->flags & SC_BAND_WIN_WRAPPED ? tl->total_ticks + tl->win[0].end : w->end;
        n = put_chord(&sp->voicing[w->slot], w->start, end - w->start,
                      velocity(PAD_VEL_PCT, sp->vel_pct), 1, out, n, max);
    }
    return n;
}

/* Swings starts and ends. An end at or past the loop end belongs to the next pass and is
 * warped on that pass's grid: a loop may end in the middle of a swung pair, and a held
 * chord must still end exactly where the next pass begins. */
static void swing_notes(const sc_band_plan *plan, const sc_song *song, sc_note *notes, int n)
{
    const int64_t total = plan->tl.total_ticks;
    for (int i = 0; i < n; ++i) {
        sc_note *nt = &notes[i];
        int64_t end = nt->tick + nt->length_ticks, base = end >= total ? total : 0;
        end = base + sc_band_swing_tick(end - base, plan->swing, song->swing_grid);
        nt->tick = sc_band_swing_tick(nt->tick, plan->swing, song->swing_grid);
        nt->length_ticks = end > nt->tick ? (int32_t)(end - nt->tick) : 1;
    }
}

int sc_band_seat_notes(const sc_band_plan *plan, const sc_song *song, int seat, int64_t from,
                       int64_t to, uint32_t sample_rate, sc_note *out, int max)
{
    const sc_band_seat_plan *sp = &plan->seat[seat];
    const sc_seat *st = &song->seats[seat];
    bool swings = true;
    int n = 0;

    switch (sp->play) {
    case SC_BAND_PLAY_DRUMS:
        /* The drummer has its own timing and velocity variation: no feel on top. */
        n = sc_band_drums_notes(&sp->drummer, from, to, out, max);
        sc_band_drums_apply_timing(&sp->drummer, out, n, sample_rate);
        for (int i = 0; i < n; ++i) {
            uint32_t v = (uint32_t)out[i].velocity * sp->vel_pct / 100u;
            out[i].velocity = (uint16_t)(v > 65535u ? 65535u : v);
        }
        if (sc_band_drums_swings(sp->drummer.groove))
            swing_notes(plan, song, out, n);
        return n;
    case SC_BAND_PLAY_COMP:
        n = comp_notes(plan, song, seat, from, to, out, max);
        swings = !(sc_band_comp_patterns[sp->index].flags & SC_BAND_PAT_NO_SWING);
        break;
    case SC_BAND_PLAY_BASS:
        n = sc_band_bass_plan_notes(&plan->bass[sp->index], from, to, out, max);
        for (int i = 0; i < n; ++i)
            out[i].velocity = velocity(sc_band_vel_tier_pct[out[i].accent], sp->vel_pct);
        break;
    case SC_BAND_PLAY_PAD:
        n = pad_notes(plan, seat, from, to, out, max);
        break;
    default:
        return 0;
    }

    if (swings)
        swing_notes(plan, song, out, n);
    for (int i = 0; i < n; ++i)
        out[i].seat = (uint8_t)seat;
    sc_feel_apply(&st->feel, out, n, st->take_seed, sample_rate);
    int32_t lean = sc_band_lean_frames(st->feel.timing_ms, sample_rate);
    for (int i = 0; i < n; ++i) {
        out[i].offset_frames += lean;
        if (out[i].offset_frames < 0 && (out[i].flags & SC_NOTE_ANCHOR))
            out[i].offset_frames = 0; /* anchors are never moved early */
    }
    return n;
}
