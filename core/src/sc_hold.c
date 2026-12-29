/* The held chord: the band plays another chord for as long as the player holds it.
 *
 * A held chord is a song of its own: a copy of the one heard, with that chord in every bar and the bar
 * lines where the loop has them. It is compiled and planned like any song, so every player finds his
 * notes exactly as for a written chord: frame, voicing, bass figure, feel and take are the same code
 * (sc_song_compile, sc_band_plan_build). That is done here, on the audio thread, when a chord is pressed
 * and once more if a new song comes in while it is held: bounded, integer, no allocation. With one chord
 * all through most bars are the same, so only those that differ are worked out and the rest are copied
 * (the _same functions); the plan is complete at once, and nothing is left over for later blocks. There
 * is room for two, the chord heard and the one that waits.
 *
 * The loop never stops running underneath. The generator makes its notes as always and those of the held
 * song in the same steps, all into one queue. Which are heard is decided when they fall due, as for mutes,
 * by the frame a note is written at (sc_event.grid): every frame of the grid belongs to the loop (id 0) or
 * to one chord. Only chords, section, bass and arp follow; the drummer and the melody do not.
 *
 * A change lands on a beat. One that is asked for a little late counts as played on the beat and lands at
 * once: what the old chord has struck since then is taken back quickly. Chords, section and bass always
 * strike at a landing, also where their part has nothing; the arp goes on with its figure. Let go, a
 * chord lasts to the end of its bar.
 *
 * With nothing held none of this runs. */
#include "sc_internal.h"

#include <string.h>

#define TAKE_BACK_MS   10  /* what was struck since the beat a late chord counts for */
#define BASS_MS        10  /* and what was held from before: the bass must be out of the way */
#define LET_GO_MS      60  /* chords and sections cross over */
#define ON_THE_WAY_MS  60  /* a press reaches the engine at most this long after it: settling fingers and
                              one audio block. Later than the window and this, it takes the next beat */
#define NO_CHANGE      SC_NEVER

static int64_t ms(const sc_engine *e, int64_t n) { return n * (int64_t)e->sample_rate / 1000; }

/* Whether a seat plays the chords at all. */
static bool follows(uint8_t role)
{
    return role == SC_SEAT_CHORDS || role == SC_SEAT_SECTION || role == SC_SEAT_BASS || role == SC_SEAT_ARP;
}

static bool strikes(uint8_t role) { return follows(role) && role != SC_SEAT_ARP; }

static bool running(const sc_engine *e)
{
    return e->playing && e->has_song && e->gen.running &&
           (!sc__printing(e) || (e->print.phase == SC_PRINT_LOOP && !e->print.fading));
}

/* ---- The song a chord makes ------------------------------------------------------------------- */

void sc__hold_plan(sc_hold *h, int buf, const sc_song *base, const sc_held_chord *c)
{
    sc_song *s = &h->song[buf];
    *s = *base;
    /* The slot counts from the key it was named in: the same notes stay if the song changes its key. */
    s->key_root = c->key_root;
    s->key_mode = c->key_mode;
    int64_t left = sc__song_total_ticks(base);
    int n = 0;
    sc_section part[SC_MAX_SECTIONS]; /* the form stays that of the loop */
    const int parts = sc_song_sections(base, part, NULL);
    for (; left > 0 && n < SC_MAX_CHORDS; ++n, left -= SC_TICKS_PER_BAR) {
        sc_chord *k = &s->chords[n];
        memset(k, 0, sizeof *k);
        memcpy(k->h, c->h, sizeof k->h);
        k->top_tone = -1;
        k->length_16ths = (uint16_t)((left < SC_TICKS_PER_BAR ? left : SC_TICKS_PER_BAR) / SC_TICKS_PER_16);
    }
    for (int i = 0; i < parts; ++i) /* a chord a bar: a section's first bar is its first chord */
        s->chords[part[i].bar].section = part[i].letter;
    s->chord_count = (uint8_t)n;
    if (h->plain) {
        sc_song_compile(s);
        sc_band_plan_build(&h->plan[buf], s);
    } else {
        sc__song_compile_same(s);
        sc_band_plan_build_same(&h->plan[buf], s);
    }
}

static uint8_t new_id(sc_hold *h)
{
    h->ids = (uint8_t)(h->ids == 255u ? 1u : h->ids + 1u);
    return h->ids;
}

/* ---- Notes ------------------------------------------------------------------------------------------ */

/* Everything of the change that waits: its chord's notes, or what was added for the loop's return. */
static void purge(sc_engine *e, uint8_t id)
{
    uint32_t keep = 0;
    for (uint32_t i = 0; i < e->queue.count; ++i) {
        const sc_event *ev = &e->queue.ev[i];
        if (ev->type != SC_EV_NOTE || ev->layer != id || (id == 0 && !ev->added))
            e->queue.ev[keep++] = *ev;
    }
    e->queue.count = keep;
}

/* The strikes of a landing, where the players' own parts have none. */
static void add_strikes(sc_engine *e, int64_t base, int64_t tick)
{
    sc_hold *h = &e->hold;
    const uint8_t id = h->next.id;
    const sc_song *s = id ? &h->song[h->next.buf] : &e->songs[e->gen.slot];
    const sc_band_plan *plan = id ? &h->plan[h->next.buf] : &e->gen.plan;
    for (uint8_t p = 0; p < SC_MAX_SEATS; ++p) {
        const sc_seat *st = &s->seats[p];
        bool there = !st->enabled || !strikes(st->role);
        for (uint32_t i = 0; i < e->queue.count && !there; ++i) {
            sc_event *ev = &e->queue.ev[i];
            if (ev->type != SC_EV_NOTE || ev->layer != id || ev->seat != p || ev->grid != h->at)
                continue;
            there = true;
            if (id && st->role == SC_SEAT_BASS && !sc_band_bass_is_pedal(plan, p)) /* where the figure is at its fifth, the change is heard first */
                ev->pitch = (uint8_t)sc_band_bass_root(s->frames[0].bass_pc, 0);
        }
        if (there)
            continue;
        sc_note note[SC_MAX_CHORD_NOTES];
        const int n = sc_band_strike(plan, s, p, tick, e->sample_rate, note, SC_MAX_CHORD_NOTES);
        sc__gen_push(e, s, base, tick, p, note, n, id, true);
    }
}

/* Makes the notes of the steps written in [from, to) that the generator has gone past already. */
static void catch_up(sc_engine *e, const sc_hold_part *part, int64_t from, int64_t to, bool land)
{
    const sc_gen *g = &e->gen;
    const int64_t gone = g->loop_origin + sc__tick_frames(&e->songs[g->slot], e->sample_rate, g->tick);
    if (gone < to)
        to = gone;
    if (from >= to)
        return;
    const sc_spot at = sc__spot_at(e, from);
    int64_t base = at.base, tick = at.tick / SC_STEP_TICKS * SC_STEP_TICKS;
    for (bool first = true;; first = false) {
        if (tick >= at.total) {
            base += sc__tick_frames(at.song, e->sample_rate, at.total);
            tick = 0;
        }
        if (base + sc__tick_frames(at.song, e->sample_rate, tick) >= to)
            break;
        if (part->id)
            sc__gen_held_step(e, &e->hold.song[part->buf], &e->hold.plan[part->buf], base, tick, part->id);
        if (first && land)
            add_strikes(e, base, tick);
        tick += SC_STEP_TICKS;
    }
}

void sc__hold_step(sc_engine *e)
{
    const sc_hold *h = &e->hold;
    const sc_gen *g = &e->gen;
    const int64_t grid = g->loop_origin + sc__tick_frames(&e->songs[g->slot], e->sample_rate, g->tick);
    const sc_hold_part *part = grid >= h->at ? &h->next : &h->now;
    if (part->id)
        sc__gen_held_step(e, &h->song[part->buf], &h->plan[part->buf], g->loop_origin, g->tick, part->id);
    if (grid == h->at)
        add_strikes(e, g->loop_origin, g->tick);
}

/* ---- Changes ---------------------------------------------------------------------------------------- */

/* The bar line where a song the generator has taken comes in, or SC_NEVER. */
static int64_t song_line(const sc_engine *e)
{
    for (uint32_t i = 0; i < e->queue.count; ++i)
        if (e->queue.ev[i].type == SC_EV_MARKER)
            return e->queue.ev[i].frame;
    return SC_NEVER;
}

/* From frame `at` of the grid on: `chord`, or the loop again (NULL). Replaces a change that waits. */
static void change_at(sc_engine *e, const sc_held_chord *chord, int64_t at)
{
    sc_hold *h = &e->hold;
    if (h->at != NO_CHANGE) {
        const int64_t was = h->at;
        purge(e, h->next.id);
        h->at = NO_CHANGE;
        catch_up(e, &h->now, was, at, false);
    }
    h->next.id = 0;
    h->again = 0;
    if (chord) {
        h->next.buf = (uint8_t)(h->now.id ? h->now.buf ^ 1u : 0u);
        h->next.id = new_id(h);
        h->next.chord = *chord;
        sc__book(e->probe, SC_PART_COMMANDS);
        sc__hold_plan(h, h->next.buf, &e->songs[at >= song_line(e) ? e->gen.slot : e->play_slot], chord);
        sc__book(e->probe, SC_PART_PLAN);
    }
    h->at = at;
    catch_up(e, &h->next, at, SC_NEVER, true);
    sc__book(e->probe, SC_PART_NOTES);
    if (at <= e->cursor)
        sc__hold_due(e, e->cursor);
}

/* The bar line after `frame`, the end of a loop that stops short of one included. */
static int64_t next_bar(const sc_engine *e, int64_t frame)
{
    const sc_spot p = sc__spot_at(e, frame);
    const int64_t line = (p.tick / SC_TICKS_PER_BAR + 1) * SC_TICKS_PER_BAR;
    return sc__spot_frame(e, &p, line < p.total ? line : p.total);
}

/* A song comes in at `line` while a chord is held: the chord again, with the new players. */
static void hold_over(sc_engine *e, int64_t line)
{
    sc_hold *h = &e->hold;
    if (h->at != NO_CHANGE && h->next.id == 0)
        return; /* the loop comes back there anyway */
    const bool again = h->at == NO_CHANGE || h->again;
    const sc_hold_part *part = h->at != NO_CHANGE ? &h->next : &h->now;
    if (part->id) {
        const sc_held_chord c = part->chord;
        change_at(e, &c, line);
        h->again = again;
    }
}

void sc__hold_song(sc_engine *e, int64_t line)
{
    hold_over(e, line);
}

/* Takes the seats' old notes away. */
static void let_go(sc_engine *e, int64_t pos)
{
    const sc_hold *h = &e->hold;
    const sc_song *s = &e->songs[e->play_slot];
    for (int i = 0; i < SC_MAX_VOICES; ++i) {
        sc_voice *v = &e->pool.voices[i];
        if (!v->active || v->live || v->layer == h->now.id || !strikes(s->seats[v->seat].role))
            continue;
        if (!v->released)
            sc__ui_chord(e, SC_UI_NOTE_OFF, v->seat, v->pitch, &v->arp, 0, pos, 0);
        const int64_t fade = v->grid >= h->from ? TAKE_BACK_MS
                             : s->seats[v->seat].role == SC_SEAT_BASS ? BASS_MS : LET_GO_MS;
        sc_voice_fade(&e->pool, v, (uint32_t)ms(e, fade));
    }
}

void sc__hold_due(sc_engine *e, int64_t pos)
{
    sc_hold *h = &e->hold;
    if (h->at > pos)
        return;
    h->now = h->next;
    h->from = h->at;
    h->at = NO_CHANGE;
    h->next.id = 0;
    h->again = 0;
    let_go(e, pos);
    sc__ui_live(e, SC_UI_CHORD, 0, h->now.id != 0, pos, 0);
    const int64_t line = song_line(e);
    if (h->now.id && !h->down)
        change_at(e, NULL, next_bar(e, h->from > pos ? h->from : pos));
    else if (line != SC_NEVER && line > pos) /* landed late, with a new song in the queue already */
        hold_over(e, line);
}

bool sc__hold_drops(const sc_engine *e, const sc_event *ev)
{
    const sc_hold *h = &e->hold;
    if (!ev->layer && !follows(e->songs[e->play_slot].seats[ev->seat].role))
        return false;
    return ev->layer != (ev->grid >= h->at ? h->next.id : h->now.id);
}

/* ---- Commands ----------------------------------------------------------------------------------------- */

/* The beat a chord first touched at `pressed` belongs to. */
static int64_t beat_for(const sc_engine *e, int64_t pressed, uint32_t late_ms)
{
    if (pressed > e->cursor)
        pressed = e->cursor;
    const sc_spot p = sc__spot_at(e, pressed);
    const int64_t beat = p.tick / SC_PPQ * SC_PPQ, after = beat + SC_PPQ < p.total ? beat + SC_PPQ : p.total;
    const int64_t here = sc__spot_frame(e, &p, beat), next = sc__spot_frame(e, &p, after);
    int64_t window = ms(e, late_ms);
    if (window > (next - here) / 4)
        window = (next - here) / 4;
    const int64_t at = pressed - here <= window ? here : next;
    if (e->cursor - at <= window + ms(e, ON_THE_WAY_MS))
        return at;
    const sc_spot now = sc__spot_at(e, e->cursor);
    return sc__spot_frame(e, &now, sc__spot_line(e, &now, SC_PPQ));
}

void sc__hold_command(sc_engine *e, const sc_cmd *c)
{
    sc_hold *h = &e->hold;
    if (c->type == SC_CMD_HOLD_CHORD) {
        memcpy(h->held.h, c->u.hold.h, sizeof h->held.h);
        h->held.key_root = (uint8_t)(c->u.hold.key_root % 12u);
        h->held.key_mode = c->u.hold.key_mode;
        h->down = 1;
        if (!running(e))
            return; /* it waits for the band, or for the downbeat of a print */
        const int64_t pressed = c->u.hold.pressed ? c->u.hold.pressed : e->cursor;
        sc__played_chord(e, c, pressed < e->cursor ? e->cursor - pressed : 0);
        change_at(e, &h->held, beat_for(e, pressed, c->u.hold.late_ms));
        return;
    }
    if (!h->down)
        return;
    h->down = 0;
    if (!running(e))
        return;
    sc__played_chord(e, c, 0);
    if (h->at != NO_CHANGE) {
        if (h->again) /* heard already: over where the new song comes in */
            change_at(e, NULL, h->at);
        return; /* a short stab: it lands, and then lasts for its bar */
    }
    if (h->now.id) {
        const sc_spot now = sc__spot_at(e, e->cursor);
        int64_t line = sc__spot_frame(e, &now, sc__spot_line(e, &now, SC_TICKS_PER_BAR));
        if (line <= h->from)
            line = next_bar(e, h->from);
        change_at(e, NULL, line);
    }
}

void sc__hold_start(sc_engine *e, int64_t pos)
{
    sc_hold *h = &e->hold;
    sc__hold_stop(e);
    if (h->down)
        change_at(e, &h->held, pos);
}

void sc__hold_stop(sc_engine *e)
{
    sc_hold *h = &e->hold;
    if (h->now.id)
        sc__ui_live(e, SC_UI_CHORD, 0, false, e->cursor, 0);
    h->now.id = h->next.id = 0;
    h->at = NO_CHANGE;
}

void sc__hold_clear(sc_engine *e)
{
    e->hold.now.id = e->hold.next.id = e->hold.down = 0;
    e->hold.at = NO_CHANGE;
}

void sc__hold_stats(const sc_engine *e, sc_stats *s)
{
    const sc_hold *h = &e->hold;
    const bool waits = h->at != NO_CHANGE;
    s->chord_down = h->down;
    s->chord_heard = h->now.id != 0;
    s->chord_waits = (uint8_t)(!waits ? SC_CHORD_WAITS_NOT : h->next.id ? SC_CHORD_WAITS : SC_CHORD_WAITS_LOOP);
    s->chord_at = waits ? (uint64_t)h->at : 0u;
    if (h->now.id)
        s->chord_now = h->now.chord;
    if (waits && h->next.id)
        s->chord_next = h->next.chord;
    else if (!waits && !h->now.id && h->down)
        s->chord_next = h->held;
}
