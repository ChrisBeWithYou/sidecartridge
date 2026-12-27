/* Sequencer: event queue and the look-ahead generator.
 *
 * Time is a sample counter. The loop's grid is anchored at loop_origin (an
 * absolute frame); every grid position is loop_origin + sc__tick_frames(tick),
 * computed in double precision and rounded once, so a loop is always exactly
 * sc_song_loop_frames() long. The generator works one 16th step at a time and
 * runs at least SC_LOOKAHEAD_MS ahead of the audio, so notes with a negative
 * offset can still be placed; an early note at the loop seam lands at the end of
 * the previous iteration because it is measured from the next loop_origin.
 */
#include "sc_internal.h"
#include "sc_arp.h"

#include <string.h>

void sc_queue_clear(sc_event_queue *q)
{
    q->count = 0;
}

bool sc_queue_push(sc_event_queue *q, const sc_event *ev)
{
    if (q->count >= SC_EVENT_CAP) {
        q->dropped++;
        return false;
    }
    uint32_t i = q->count;
    while (i > 0 && (q->ev[i - 1].frame > ev->frame ||
                     (q->ev[i - 1].frame == ev->frame && q->ev[i - 1].order > ev->order)))
        --i;
    if (i < q->count)
        memmove(&q->ev[i + 1], &q->ev[i], (size_t)(q->count - i) * sizeof(sc_event));
    q->ev[i] = *ev;
    q->count++;
    return true;
}

void sc_queue_pop(sc_event_queue *q)
{
    if (q->count == 0)
        return;
    q->count--;
    if (q->count > 0)
        memmove(&q->ev[0], &q->ev[1], (size_t)q->count * sizeof(sc_event));
}

void sc_queue_cut(sc_event_queue *q, int64_t frame)
{
    uint32_t keep = 0;
    for (uint32_t i = 0; i < q->count; ++i)
        if (q->ev[i].type != SC_EV_NOTE || q->ev[i].frame < frame)
            q->ev[keep++] = q->ev[i];
    q->count = keep;
}

bool sc_queue_restarts(const sc_event_queue *q, int64_t pos)
{
    for (uint32_t i = 0; i < q->count && q->ev[i].frame <= pos; ++i)
        if (q->ev[i].type == SC_EV_MARKER && q->ev[i].from_top)
            return true;
    return false;
}

/* Rebuilds the generator's tables for the song in its slot. */
static void gen_load(sc_engine *e)
{
    sc_gen *g = &e->gen;
    const sc_song *s = &e->songs[g->slot];
    g->chord_count = sc__song_chord_count(s);
    int64_t t = 0;
    for (int i = 0; i < g->chord_count; ++i) {
        g->chord_start[i] = t;
        t += (int64_t)s->chords[i].length_16ths * SC_TICKS_PER_16;
    }
    g->chord_start[g->chord_count] = t;
    g->total_ticks = sc__song_total_ticks(s);
    /* Frames are compiled on the control thread. A snapshot posted without
     * sc_song_compile() is compiled here on the engine's own copy: bounded work,
     * no allocation, so stale frames never sound. */
    if (s->frames_sig != sc__song_frames_sig(s))
        sc_song_compile(&e->songs[g->slot]);
    sc_band_plan_build(&g->plan, s);
    sc__book(e->probe, SC_PART_PLAN);
    /* Randomness is stateless (sc_rng.h): there is no generator to seed here. */
}

void sc_gen_adopt_now(sc_engine *e, const sc_song *s)
{
    e->songs[0] = *s;
    e->play_slot = 0;
    e->gen.slot = 0;
    e->has_song = 1;
    e->marker_pending = 0;
    gen_load(e);
    e->song_serial++;
    sc__ui_song(e, e->cursor);
}

void sc_gen_start(sc_engine *e, int64_t origin)
{
    sc_gen *g = &e->gen;
    g->slot = e->play_slot;
    gen_load(e);
    g->loop_origin = origin;
    g->first = INT64_MIN;
    g->tick = 0;
    g->running = 1;
    e->play_origin = origin;
    e->marker_pending = 0;
    sc_queue_clear(&e->queue);
}

/* What seats that hold notes for long have sounding where a new song comes in: a tied bass, a pad with
 * its drone. The old song's would ring on to its end, and the new one's would not be heard before its
 * loop starts over, so where they differ the old ones end at the line and the new ones are struck. */
#define HELD_MAX (SC_MAX_CHORD_NOTES + 1)
typedef struct held_over {
    struct { sc_note note[HELD_MAX]; int n; bool holds; } seat[SC_MAX_SEATS];
} held_over;

static void take_held(const sc_engine *e, held_over *h, int64_t tick)
{
    const sc_song *s = &e->songs[e->gen.slot];
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        h->seat[p].holds = s->seats[p].enabled && sc_band_holds(&e->gen.plan, p);
        h->seat[p].n = s->seats[p].enabled
                           ? sc_band_held_over(&e->gen.plan, s, p, tick, h->seat[p].note, HELD_MAX) : 0;
    }
}

static uint8_t held_changes(const sc_engine *e, const held_over *was)
{
    const sc_song *old = &e->songs[e->gen.slot ^ 1u];
    const sc_song *s = &e->songs[e->gen.slot];
    held_over now;
    uint8_t mask = 0;
    take_held(e, &now, e->gen.tick);
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        if (!now.seat[p].holds && !was->seat[p].holds)
            continue;
        const int n = now.seat[p].n;
        bool same = n == was->seat[p].n && s->tempo_bpm == old->tempo_bpm && s->seats[p].role == old->seats[p].role &&
                    !memcmp(&s->seats[p].patch, &old->seats[p].patch, sizeof s->seats[p].patch);
        for (int i = 0; i < n && same; ++i)
            same = now.seat[p].note[i].pitch == was->seat[p].note[i].pitch &&
                   now.seat[p].note[i].length_ticks == was->seat[p].note[i].length_ticks;
        if (!same)
            mask |= (uint8_t)(1u << p);
    }
    return mask;
}

/* The generator has come to a bar line and a song waits. Up to the line the old song is in the queue
 * already, past it there is nothing yet but a late note or two. From the top: those go, the loop
 * begins on the line, and the marker ends what the old song still holds (process_chunk). */
static void adopt_at_bar(sc_engine *e, int64_t bar_frame)
{
    sc_gen *g = &e->gen;
    const bool from_top = e->pending_top != 0;
    uint8_t slot = (uint8_t)(g->slot ^ 1u);
    e->songs[slot] = *e->pending;
    e->pending = NULL; /* the posted pointer is no longer read */

    int64_t old_tick = g->tick;
    held_over was;
    take_held(e, &was, old_tick);
    g->slot = slot;
    gen_load(e);
    const sc_song *s = &e->songs[slot];
    g->tick = !from_top && old_tick < g->total_ticks ? old_tick : 0;
    g->loop_origin = bar_frame - sc__tick_frames(s, e->sample_rate, g->tick);

    sc_event m;
    memset(&m, 0, sizeof m);
    m.type = SC_EV_MARKER;
    m.frame = bar_frame;
    m.origin = g->loop_origin;
    m.slot = slot;
    m.from_top = from_top;
    m.order = bar_frame * 16;
    if (from_top) {
        g->first = bar_frame;
        sc_queue_cut(&e->queue, bar_frame);
    }
    if (!from_top)
        m.let_go = held_changes(e, &was);
    if (sc_queue_push(&e->queue, &m)) {
        e->marker_pending = 1;
    } else {
        /* Queue full: make the song audible now rather than lose track of it. */
        e->play_slot = slot;
        e->play_origin = g->loop_origin;
        e->song_serial++;
        sc__ui_song(e, e->cursor);
    }
    for (uint8_t p = 0; p < SC_MAX_SEATS; ++p)
        if (m.let_go >> p & 1u) {
            sc_note note[HELD_MAX];
            const int n = s->seats[p].enabled ? sc_band_held_over(&g->plan, s, p, g->tick, note, HELD_MAX) : 0;
            sc__gen_push(e, s, g->loop_origin, g->tick, p, note, n, 0, false);
        }
    if (sc__holding(e))
        sc__hold_song(e, bar_frame);
}

static int find_chord(const sc_gen *g, int64_t tick)
{
    for (int i = 0; i < g->chord_count; ++i)
        if (tick >= g->chord_start[i] && tick < g->chord_start[i + 1])
            return i;
    return -1;
}

void sc__gen_push(sc_engine *e, const sc_song *s, int64_t origin, int64_t tick, uint8_t p,
                  const sc_note *notes, int n, uint8_t layer, bool added)
{
    const int64_t step = origin + sc__tick_frames(s, e->sample_rate, tick);
    int64_t off = 0, main_off = 0;
    int32_t written = 0;
    sc_note one[SC_MAX_CHORD_NOTES * 4];
    if (sc_seat_voice(&s->seats[p]) == SC_VOICE_ARP_CHORD && n <= (int)(sizeof one / sizeof one[0])) {
        memcpy(one, notes, (size_t)n * sizeof *notes); /* the instrument that plays any chord on one voice */
        n = sc__arp_merge(one, n, s->seats[p].feel.arp_rate);
        notes = one;
    }
    for (int i = 0; i < n; ++i) {
        const sc_note *nt = &notes[i];
        const bool rolls_on = nt->roll != 0; /* where the first hit of it went */
        const bool region = e->print.anchor_ticks > 0 && nt->tick % e->print.anchor_ticks == 0;
        if (!rolls_on) {
            off = (int64_t)nt->offset_frames + e->debug_offset[p];
            if (off < 0 && region)
                off = 0; /* on a region line of a chop-ready print */
            main_off = off;
            written = nt->offset_frames;
        } else if (sc_band_is_flam(nt->roll)) {
            if (region)
                continue; /* it would sound at the end of the region before */
            off = main_off + nt->offset_frames - written;
        }
        if (off < -e->lookahead) off = -e->lookahead;
        if (off > e->lookahead)  off = e->lookahead;

        sc_event ev;
        memset(&ev, 0, sizeof ev);
        ev.type = SC_EV_NOTE;
        ev.grid = origin + sc__tick_frames(s, e->sample_rate, nt->tick);
        ev.frame = ev.grid + off;
        if (ev.frame < e->gen.first)
            ev.frame = e->gen.first;
        if (layer || added) { /* made late: only what the change itself strikes is still played */
            if (ev.grid < e->cursor && ev.grid != e->hold.at)
                continue;
            if (ev.frame < e->cursor)
                ev.frame = e->cursor;
        }
        ev.off_frame = origin + sc__tick_frames(s, e->sample_rate, nt->tick + nt->length_ticks) + off;
        if (ev.off_frame <= ev.frame)
            ev.off_frame = ev.frame + 1;
        ev.seat = p;
        ev.pitch = nt->pitch;
        ev.velocity = nt->velocity;
        ev.place = sc__chord_place(nt->voice_index, nt->voice_count);
        ev.layer = layer;
        ev.added = added;
        ev.glide_semis = nt->glide_semis;
        ev.glide_frames = (int32_t)(sc__tick_frames(s, e->sample_rate, nt->tick + nt->glide_ticks) -
                                    sc__tick_frames(s, e->sample_rate, nt->tick));
        ev.takes_over = (nt->flags & SC_NOTE_LEGATO) != 0;
        ev.order = step * 16 + 1 + p;
        ev.arp = nt->arp;
        (void)sc_queue_push(&e->queue, &ev);
    }
}

/* One seat's notes of the step at `tick`; chord `idx` spans [cstart, cstart + clen). */
static void emit_seat(sc_engine *e, const sc_song *s, const sc_band_plan *plan, int64_t origin,
                      int64_t tick, uint8_t p, int idx, int64_t cstart, int64_t clen, uint8_t layer)
{
    const sc_seat *seat = &s->seats[p];
    sc_note notes[SC_MAX_CHORD_NOTES * 4];
    const int max = (int)(sizeof notes / sizeof notes[0]);
    int n;
    if (plan->seat[p].play == SC_BAND_PLAY_PLACEHOLDER) {
        n = sc_harmony_notes(&plan->placeholder, s, idx, cstart, clen, seat->role, tick,
                             tick + SC_STEP_TICKS, notes, max);
        for (int i = 0; i < n; ++i)
            notes[i].seat = p;
        sc_feel_apply(&seat->feel, notes, n, seat->take_seed, e->sample_rate);
    } else {
        n = sc_band_seat_notes(plan, s, p, tick, tick + SC_STEP_TICKS, e->sample_rate, notes, max);
    }
    sc__gen_push(e, s, origin, tick, p, notes, n, layer, false);
}

static void emit_step(sc_engine *e)
{
    sc_gen *g = &e->gen;
    const sc_song *s = &e->songs[g->slot];
    int idx = find_chord(g, g->tick);
    if (idx < 0)
        return;
    int64_t cstart = g->chord_start[idx];
    int64_t clen = g->chord_start[idx + 1] - cstart;
    for (uint8_t p = 0; p < SC_MAX_SEATS; ++p)
        if (s->seats[p].enabled)
            emit_seat(e, s, &g->plan, g->loop_origin, g->tick, p, idx, cstart, clen, 0);
}

void sc__gen_held_step(sc_engine *e, const sc_song *s, const sc_band_plan *plan, int64_t origin,
                       int64_t tick, uint8_t layer)
{
    const int bar = (int)(tick / SC_TICKS_PER_BAR); /* a chord a bar */
    for (uint8_t p = 0; p < SC_MAX_SEATS; ++p)
        if (s->seats[p].enabled && s->seats[p].role != SC_SEAT_DRUMS && s->seats[p].role != SC_SEAT_LEAD)
            emit_seat(e, s, plan, origin, tick, p, bar, (int64_t)bar * SC_TICKS_PER_BAR,
                      (int64_t)s->chords[bar].length_16ths * SC_TICKS_PER_16, layer);
}

void sc_gen_run(sc_engine *e, int64_t horizon)
{
    sc_gen *g = &e->gen;
    while (g->running) {
        const sc_song *s = &e->songs[g->slot];
        if (g->tick >= g->total_ticks) {
            g->loop_origin += sc__tick_frames(s, e->sample_rate, g->total_ticks);
            g->tick = 0;
        }
        int64_t frame = g->loop_origin + sc__tick_frames(s, e->sample_rate, g->tick);
        if (frame >= horizon)
            break;
        if (g->tick % SC_TICKS_PER_BAR == 0 && e->pending && !e->marker_pending &&
            !sc__printing(e)) {
            adopt_at_bar(e, frame);
            continue; /* re-evaluate the step against the new song */
        }
        emit_step(e);
        if (sc__holding(e))
            sc__hold_step(e);
        g->tick += SC_STEP_TICKS;
    }
}
