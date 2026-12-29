/* Performance moves: seat mutes and drum fills that act on what is heard.
 *
 * The generator runs ahead of the sound and knows nothing of them. Its notes stay in the queue
 * and are judged when they fall due, so a mute needs no queue surgery and the notes of a seat
 * that comes back are still there. A fill is a second, small list of notes that plays beside
 * the queue while the groove's own are dropped, but for the limbs the fill leaves alone. Without a
 * live command nothing is dropped and nothing is added.
 *
 * A note is judged by the frame it is written at (sc_event.grid), so one played early belongs
 * to the beat it anticipates.
 */
#include "sc_internal.h"
#include "band_feel.h"
#include "band_tables.h"

#include <string.h>

#define CHOKE_MS       5  /* drums: a hand on the cymbal */
#define FADE_MS        10 /* bass, arp, lead: short enough to be on time, no click */
#define LET_GO_MS      60 /* chords, sections: the engine's own release, cut short */

static bool bit(unsigned mask, int seat) { return ((mask >> seat) & 1u) != 0; }

static uint8_t with_bit(unsigned mask, int seat, bool on)
{
    return (uint8_t)(on ? mask | (1u << seat) : mask & ~(1u << seat));
}

static bool running(const sc_engine *e)
{
    return e->playing && e->has_song && !sc__printing(e);
}

/* ---- Position ---------------------------------------------------------------- */

/* The song heard from frame `pos` on. One whose bar line is this very frame counts already. */
sc_spot sc__spot_at(const sc_engine *e, int64_t pos)
{
    sc_spot p;
    uint8_t slot = e->play_slot;
    int64_t origin = e->play_origin;
    for (uint32_t i = 0; i < e->queue.count && e->queue.ev[i].frame <= pos; ++i)
        if (e->queue.ev[i].type == SC_EV_MARKER) {
            slot = e->queue.ev[i].slot;
            origin = e->queue.ev[i].origin;
        }
    p.song = &e->songs[slot];
    p.total = sc__song_total_ticks(p.song);
    const int64_t loop = sc__tick_frames(p.song, e->sample_rate, p.total);
    p.rel = ((pos - origin) % loop + loop) % loop;
    p.base = pos - p.rel;
    p.tick = sc__tick_at(p.song, e->sample_rate, p.rel);
    return p;
}

int64_t sc__spot_frame(const sc_engine *e, const sc_spot *p, int64_t tick)
{
    return p->base + sc__tick_frames(p->song, e->sample_rate, tick);
}

/* First multiple of `every` ticks at or after the place, at most the loop end. */
int64_t sc__spot_line(const sc_engine *e, const sc_spot *p, int64_t every)
{
    int64_t t = p->tick / every * every;
    if (sc__tick_frames(p->song, e->sample_rate, t) < p->rel)
        t += every;
    return t < p->total ? t : p->total;
}

/* ---- Fills --------------------------------------------------------------------- */

static bool fill_playing(const sc_live *l) { return l->count > 0; }

static void end_fill(sc_engine *e, int64_t pos)
{
    sc_live *l = &e->live;
    if (fill_playing(l) && l->shown)
        sc__ui_live(e, SC_UI_FILL, l->seat, false, pos, 0);
    l->count = l->next = 0;
    l->shown = 0;
}

static void cancel_fills(sc_engine *e, int64_t pos)
{
    end_fill(e, pos);
    e->live.armed = SC_NEVER;
}

static void refuse_fill(sc_engine *e, int64_t pos)
{
    e->live.refused++;
    sc__ui_live(e, SC_UI_FILL, 0, false, pos, SC_UI_FLAG_REFUSED);
}

/* The drummer heard in this song, or -1. */
static int drummer_seat(const sc_live *l, const sc_song *s)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (s->seats[i].role == SC_SEAT_DRUMS && s->seats[i].enabled && !s->seats[i].muted &&
            !bit(l->muted, i))
            return i;
    return -1;
}

static void add_hit(sc_live *l, const sc_event *ev)
{
    if (l->count >= SC_LIVE_FILL_CAP)
        return;
    int i = l->count++;
    for (; i > 0 && l->ev[i - 1].frame > ev->frame; --i)
        l->ev[i] = l->ev[i - 1];
    l->ev[i] = *ev;
}

/* Works out the fill heard from `pos` on. */
static void start_fill(sc_engine *e, int64_t pos, uint8_t length, uint8_t energy)
{
    sc_live *l = &e->live;
    const sc_spot p = sc__spot_at(e, pos);
    const int seat = drummer_seat(l, p.song);
    if (seat < 0) {
        refuse_fill(e, pos);
        return;
    }
    const int64_t bar = p.tick / SC_TICKS_PER_BAR * SC_TICKS_PER_BAR;
    int64_t line = bar + SC_TICKS_PER_BAR;
    if (line > p.total)
        line = p.total;
    if (length == SC_FILL_ONE_BAR && (fill_playing(l) || p.tick - bar >= SC_STEP_TICKS)) {
        l->seat = (uint8_t)seat;
        l->armed = sc__spot_frame(e, &p, line);
        l->armed_energy = energy;
        return;
    }

    int64_t end = line;
    if (length == SC_FILL_TO_BEAT) {
        end = (p.tick / SC_PPQ + 1) * SC_PPQ;
        if (end > line)
            end = line;
    }
    int64_t first = bar;
    while (first < end &&
           sc__tick_frames(p.song, e->sample_rate, sc_band_live_tick(p.song, seat, first)) < p.rel)
        first += SC_STEP_TICKS;
    /* Swing delays a tick by at most a 16th; what is still too early is left out below. */
    int64_t from = p.tick - SC_STEP_TICKS;
    if (from < bar)
        from = bar;

    sc_note note[SC_LIVE_FILL_CAP];
    const int n = sc_band_live_fill(p.song, seat, from, first, end, end == line, energy,
                                    e->sample_rate, note, SC_LIVE_FILL_CAP);
    cancel_fills(e, pos);
    l->seat = (uint8_t)seat;
    l->start = pos;
    l->end = sc__spot_frame(e, &p, end);
    l->land_mask = 0;
    const sc_band_press press = sc_band_live_press(p.song, seat, first, end, energy);
    l->keeps = press.keeps;
    for (int i = 0; i < n; ++i) {
        const sc_note *nt = &note[i];
        sc_event ev;
        memset(&ev, 0, sizeof ev);
        ev.type = SC_EV_NOTE;
        ev.grid = sc__spot_frame(e, &p, nt->tick);
        if (ev.grid < pos || (pos == l->landed && ev.grid == pos && (l->landed_mask >> nt->pitch & 1u)))
            continue; /* gone by, or the fill before this one has just played it */
        ev.frame = ev.grid + nt->offset_frames;
        if (nt->tick == end) {
            ev.frame = ev.grid;
            l->land_mask = (uint16_t)(l->land_mask | 1u << nt->pitch);
        } else if (ev.frame >= l->end) {
            ev.frame = l->end - 1;
        }
        if (ev.frame < pos && sc_band_is_flam(nt->roll))
            continue; /* the hit it leads to is still to come */
        if (ev.frame < pos)
            ev.frame = pos;
        ev.off_frame = sc__spot_frame(e, &p, nt->tick + nt->length_ticks);
        if (ev.off_frame <= ev.frame)
            ev.off_frame = ev.frame + 1;
        ev.seat = nt->seat;
        ev.pitch = nt->pitch;
        ev.velocity = nt->velocity;
        add_hit(l, &ev);
    }
    if (press.own && fill_playing(l) && l->ev[0].frame >= l->end) { /* a silence: say so now, not when it is over */
        l->shown = 1;
        sc__ui_live(e, SC_UI_FILL, l->seat, true, pos, 0);
    }
}

/* ---- Notes that wait ----------------------------------------------------------------- */

static int64_t line_ticks(uint8_t quantize)
{
    return quantize == SC_QUANT_16TH ? SC_STEP_TICKS : quantize == SC_QUANT_BEAT ? SC_PPQ : SC_TICKS_PER_BAR;
}

bool sc__live_hold(sc_engine *e, uint8_t seat, uint8_t pitch, const sc_cmd *c)
{
    sc_live *l = &e->live;
    const uint8_t q = c->u.live.quantize;
    const bool preroll = e->print.phase == SC_PRINT_PREROLL;
    if (e->print.phase == SC_PRINT_TAIL || e->print.phase == SC_PRINT_DONE)
        return true; /* the last bar is over: nothing new begins while a sampler may still run */
    if (!preroll && (q == SC_QUANT_NOW || q > SC_QUANT_BAR || !e->playing || !e->has_song))
        return false;
    sc__live_unhold(e, seat, pitch);
    if (l->notes == SC_LIVE_NOTES)
        return true;
    int64_t at = SC_NEVER; /* until sc__live_strike() */
    if (!preroll) {
        const sc_spot p = sc__spot_at(e, e->cursor);
        at = sc__spot_frame(e, &p, sc__spot_line(e, &p, line_ticks(q)));
    }
    l->note[l->notes].at = at;
    l->note[l->notes].velocity = c->u.live.velocity;
    l->note[l->notes].seat = seat;
    l->note[l->notes].pitch = pitch;
    l->note[l->notes].length_16ths = c->u.live.length_16ths;
    l->notes++;
    return true;
}

void sc__live_unhold(sc_engine *e, uint8_t seat, uint8_t pitch)
{
    sc_live *l = &e->live;
    int keep = 0;
    for (int i = 0; i < l->notes; ++i)
        if (seat != SC_MAX_SEATS && (l->note[i].seat != seat || l->note[i].pitch != pitch))
            l->note[keep++] = l->note[i];
    l->notes = keep;
}

void sc__live_strike(sc_engine *e, int64_t pos)
{
    for (int i = 0; i < e->live.notes; ++i) {
        e->live.note[i].at = pos;
        sc__played_struck(e, e->live.note[i].seat, e->live.note[i].pitch, e->live.note[i].velocity,
                          e->live.note[i].length_16ths);
    }
}

static void play_held(sc_engine *e, int64_t pos)
{
    sc_live *l = &e->live;
    int keep = 0;
    for (int i = 0; i < l->notes; ++i) {
        if (l->note[i].at > pos)
            l->note[keep++] = l->note[i];
        else
            sc__engine_live_note(e, l->note[i].seat, l->note[i].pitch, l->note[i].velocity,
                                 l->note[i].length_16ths, pos);
    }
    l->notes = keep;
}

/* ---- Mutes ---------------------------------------------------------------------- */

static uint32_t mute_ms(uint8_t role)
{
    switch (role) {
    case SC_SEAT_DRUMS:   return CHOKE_MS;
    case SC_SEAT_CHORDS:
    case SC_SEAT_SECTION: return LET_GO_MS;
    default:              return FADE_MS;
    }
}

static void silence_seat(sc_engine *e, int seat, int64_t pos)
{
    const uint8_t role = e->has_song ? e->songs[e->play_slot].seats[seat].role
                                     : sc__default_role((uint8_t)seat);
    const uint32_t frames = mute_ms(role) * e->sample_rate / 1000u;
    for (int i = 0; i < SC_MAX_VOICES; ++i) {
        sc_voice *v = &e->pool.voices[i];
        if (!v->active || v->live || v->seat != seat)
            continue;
        if (!v->released)
            sc__ui_chord(e, SC_UI_NOTE_OFF, v->seat, v->pitch, &v->arp, 0, pos, 0);
        sc_voice_fade(&e->pool, v, frames);
    }
}

/* A change takes effect. Notes written before `from` stay out of a seat that comes back. */
static void set_mute(sc_engine *e, int seat, bool on, int64_t pos, int64_t from)
{
    sc_live *l = &e->live;
    l->at[seat] = SC_NEVER;
    if (bit(l->muted, seat) == on)
        return;
    l->muted = with_bit(l->muted, seat, on);
    l->from[seat] = from;
    if (on && !sc__printing(e)) {
        silence_seat(e, seat, pos);
        if (e->has_song && e->songs[e->play_slot].seats[seat].role == SC_SEAT_DRUMS &&
            drummer_seat(l, &e->songs[e->play_slot]) < 0)
            cancel_fills(e, pos);
        else if (fill_playing(l) && l->seat == seat)
            end_fill(e, pos);
    }
    sc__ui_live(e, SC_UI_MUTE, (uint8_t)seat, on, pos, 0);
}

static bool seat_out(const sc_engine *e, int seat, int64_t grid)
{
    const sc_live *l = &e->live;
    if (grid >= l->at[seat])
        return bit(l->want, seat);
    return bit(l->muted, seat) || grid < l->from[seat];
}

/* ---- Engine side ------------------------------------------------------------------ */

void sc__live_clear(sc_engine *e)
{
    sc_live *l = &e->live;
    memset(l, 0, sizeof *l);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        l->at[i] = SC_NEVER;
        l->from[i] = INT64_MIN;
    }
    l->armed = SC_NEVER;
    l->landed = INT64_MIN;
    sc__hold_clear(e);
}

void sc__live_command(sc_engine *e, const sc_cmd *c)
{
    sc_live *l = &e->live;
    const int64_t pos = e->cursor;
    if (c->type == SC_CMD_SEAT_MUTE) {
        const int seat = c->u.mute.seat;
        const uint8_t q = c->u.mute.quantize;
        if (seat >= SC_MAX_SEATS)
            return;
        if (q == SC_QUANT_NOW || q > SC_QUANT_BAR || !running(e)) {
            set_mute(e, seat, c->u.mute.on != 0, pos, INT64_MIN);
            return;
        }
        const sc_spot p = sc__spot_at(e, pos);
        l->want = with_bit(l->want, seat, c->u.mute.on != 0);
        l->at[seat] = bit(l->want, seat) == bit(l->muted, seat)
                          ? SC_NEVER /* takes back a change that was waiting */
                          : sc__spot_frame(e, &p, sc__spot_line(e, &p, line_ticks(q)));
    } else if (c->type == SC_CMD_FILL) {
        l->armed = SC_NEVER;
        if (running(e))
            start_fill(e, pos, c->u.fill.length, c->u.fill.energy);
        else
            refuse_fill(e, pos);
    } else {
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            set_mute(e, i, false, pos, INT64_MIN);
        cancel_fills(e, pos);
    }
}

void sc__live_settle(sc_engine *e)
{
    sc_live *l = &e->live;
    cancel_fills(e, e->cursor);
    l->notes = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (l->at[i] != SC_NEVER)
            set_mute(e, i, bit(l->want, i), e->cursor, INT64_MIN);
}

int64_t sc__live_next(const sc_engine *e)
{
    const sc_live *l = &e->live;
    int64_t next = l->armed;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (l->at[i] < next)
            next = l->at[i];
    if (l->next < l->count && l->ev[l->next].frame < next)
        next = l->ev[l->next].frame;
    for (int i = 0; i < l->notes; ++i)
        if (l->note[i].at < next)
            next = l->note[i].at;
    return next;
}

static void play_fill(sc_engine *e, int64_t pos);

void sc__live_due(sc_engine *e, int64_t pos)
{
    sc_live *l = &e->live;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (l->at[i] <= pos)
            set_mute(e, i, bit(l->want, i), pos, l->at[i]);
    if (l->armed <= pos) {
        play_fill(e, pos); /* the landing of the fill before it; notes that wait come after the queue */
        l->armed = SC_NEVER;
        start_fill(e, pos, SC_FILL_ONE_BAR, l->armed_energy);
    }
}

static void play_fill(sc_engine *e, int64_t pos)
{
    sc_live *l = &e->live;
    while (l->next < l->count && l->ev[l->next].frame <= pos) {
        const sc_event *ev = &l->ev[l->next++];
        if (!l->shown) {
            l->shown = 1;
            sc__ui_live(e, SC_UI_FILL, l->seat, true, ev->frame, 0);
        }
        const sc_seat *st = &e->songs[e->play_slot].seats[ev->seat]; /* may be new at the end */
        if (st->enabled && st->role == SC_SEAT_DRUMS && !seat_out(e, ev->seat, ev->grid))
            sc__engine_play_note(e, ev);
    }
    if (l->count > 0 && l->next == l->count) { /* the last hit is the landing */
        l->landed = l->end;
        l->landed_mask = l->land_mask;
        end_fill(e, pos);
    }
}

void sc__live_play(sc_engine *e, int64_t pos)
{
    play_fill(e, pos);
    if (e->live.notes > 0)
        play_held(e, pos);
}

/* Whether the fill that waits for its bar leaves this note alone: one played ahead of that bar line. The
 * song heard from there on is known, since a note of it is in the queue. */
static bool kept_by_armed(const sc_engine *e, const sc_event *ev)
{
    const sc_live *l = &e->live;
    const sc_spot p = sc__spot_at(e, l->armed);
    const int64_t bar = p.tick / SC_TICKS_PER_BAR * SC_TICKS_PER_BAR, line = bar + SC_TICKS_PER_BAR;
    if (drummer_seat(l, p.song) != l->seat)
        return false;
    return sc_band_live_press(p.song, l->seat, bar, line < p.total ? line : p.total, l->armed_energy).keeps >>
               ev->pitch & 1u;
}

bool sc__live_drops(const sc_engine *e, const sc_event *ev)
{
    const sc_live *l = &e->live;
    if (sc__printing(e) && !e->print.fading)
        return bit(e->print.joined, ev->seat); /* its player was left out and stays out */
    if (seat_out(e, ev->seat, ev->grid))
        return true;
    if (ev->seat != l->seat || SC_BAND_IS_PERC(ev->pitch)) /* a fill is the drummer's alone */
        return false;
    if (ev->grid == l->landed && (l->landed_mask >> ev->pitch & 1u))
        return true;
    if (fill_playing(l) && ev->grid >= l->start) {
        if (ev->grid < l->end)
            return !(l->keeps >> ev->pitch & 1u);
        if (ev->grid == l->end && (l->land_mask >> ev->pitch & 1u))
            return true;
    }
    return ev->grid >= l->armed && !kept_by_armed(e, ev);
}

void sc__live_stats(const sc_engine *e, sc_stats *s)
{
    const sc_live *l = &e->live;
    s->live_mutes = l->muted;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (l->at[i] != SC_NEVER)
            s->live_waiting = with_bit(s->live_waiting, i, true);
    s->live_fill = (uint8_t)(fill_playing(l)        ? SC_FILL_PLAYING
                             : l->armed != SC_NEVER ? SC_FILL_WAITING : SC_FILL_NONE);
    s->fills_refused = l->refused;
}
