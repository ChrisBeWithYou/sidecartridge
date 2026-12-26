/* A live print again, from the notes that were played during it: the same engine code gets the same
 * commands at the same frames, so it gives the same samples. That is how the played line becomes a
 * stem of its own without a second mix on the audio thread. Runs on the caller's thread. */
#include "sc_internal.h"

#include <string.h>

#define BLOCK 256u

/* ---- The log (written on the audio thread) ----------------------------------------------- */

static void put(sc_engine *e, const sc_played *k)
{
    sc_print_log *l = &e->played;
    const unsigned n = atomic_load_explicit(&l->count, memory_order_relaxed);
    if (n > SC_PLAYED_MAX)
        return;
    if (n < SC_PLAYED_MAX)
        l->note[n] = *k;
    atomic_store_explicit(&l->count, n + 1u, memory_order_release); /* one past the end: too many */
}

void sc__played_clear(sc_engine *e)
{
    atomic_store_explicit(&e->played.count, 0u, memory_order_release);
}

void sc__played_command(sc_engine *e, const sc_cmd *c)
{
    sc_played k;
    if (e->print.phase != SC_PRINT_LOOP)
        return; /* in the pre-roll only what is struck on the downbeat counts */
    memset(&k, 0, sizeof k);
    k.at = e->cursor - e->print.downbeat;
    k.type = c->type;
    if (c->type != SC_CMD_ALL_NOTES_OFF) {
        k.seat = c->u.live.seat < SC_MAX_SEATS ? c->u.live.seat : 0;
        k.pitch = c->u.live.pitch;
        k.velocity = c->u.live.velocity;
        k.quantize = c->u.live.quantize;
        k.length_16ths = c->u.live.length_16ths;
    }
    put(e, &k);
}

void sc__played_struck(sc_engine *e, uint8_t seat, uint8_t pitch, uint16_t velocity, uint8_t length_16ths)
{
    sc_played k;
    memset(&k, 0, sizeof k);
    k.at = -1;
    k.type = SC_CMD_NOTE_ON;
    k.seat = seat;
    k.pitch = pitch;
    k.velocity = velocity;
    k.length_16ths = length_16ths;
    put(e, &k);
}

static void put_chord(sc_engine *e, uint8_t type, const uint8_t h[4], uint8_t root, uint8_t mode,
                      uint8_t late_ms, int64_t at, int64_t before)
{
    sc_played k;
    memset(&k, 0, sizeof k);
    k.at = at;
    k.type = type;
    k.seat = root;
    k.pitch = mode;
    k.length_16ths = late_ms;
    k.before = (int32_t)(before < INT32_MAX ? before : INT32_MAX);
    memcpy(k.h, h, sizeof k.h);
    put(e, &k);
}

void sc__played_chord(sc_engine *e, const sc_cmd *c, int64_t before)
{
    static const uint8_t none[4] = { 0 };
    if (e->print.phase != SC_PRINT_LOOP)
        return;
    const int64_t at = e->cursor - e->print.downbeat;
    if (c->type == SC_CMD_HOLD_CHORD)
        put_chord(e, c->type, c->u.hold.h, c->u.hold.key_root, c->u.hold.key_mode, c->u.hold.late_ms, at, before);
    else
        put_chord(e, SC_CMD_RELEASE_CHORD, none, 0, 0, 0, at, 0);
}

void sc__played_held(sc_engine *e, const sc_held_chord *c)
{
    put_chord(e, SC_CMD_HOLD_CHORD, c->h, c->key_root, c->key_mode, 0, -1, 0);
}

/* ---- Control thread --------------------------------------------------------------------------- */

int sc_engine_played(sc_engine *e, sc_played *out, int cap)
{
    if (!e || !out)
        return 0;
    const unsigned n = atomic_load_explicit(&e->played.count, memory_order_acquire);
    if (n > SC_PLAYED_MAX || (int)n > cap)
        return -1;
    memcpy(out, e->played.note, n * sizeof *out);
    return (int)n;
}

uint8_t sc_played_seats(const sc_played *k, int n)
{
    unsigned mask = 0;
    for (int i = 0; i < n; ++i)
        if (k[i].type == SC_CMD_NOTE_ON && k[i].velocity && k[i].seat < SC_MAX_SEATS)
            mask |= 1u << k[i].seat;
    return (uint8_t)mask;
}

int sc_played_chords(const sc_played *k, int n)
{
    int count = 0;
    for (int i = 0; i < n; ++i)
        count += k[i].type == SC_CMD_HOLD_CHORD;
    return count;
}

uint8_t sc_played_line(const sc_song *song, const sc_print *p, const sc_played *k, int n)
{
    sc_print_plan plan;
    const uint8_t seats = sc_played_seats(k, n);
    if (!seats || !sc_print_plan_make(song, p, 48000u, &plan))
        return 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (((seats & plan.seats) >> i & 1u) && song->seats[i].role != SC_SEAT_LEAD)
            return 0; /* its player is in the print as well */
    return seats;
}

static void post(sc_engine *e, const sc_cmd *c)
{
    if (!sc_engine_post(e, c)) { /* full: let the engine take what is there */
        float none[2];
        sc_engine_render(e, none, 0);
        (void)sc_cmd_ring_push(&e->cmds, c);
    }
}

static void post_played(sc_engine *e, const sc_played *k)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = k->type;
    if (k->type == SC_CMD_HOLD_CHORD) {
        memcpy(c.u.hold.h, k->h, sizeof c.u.hold.h);
        c.u.hold.key_root = k->seat;
        c.u.hold.key_mode = k->pitch;
        c.u.hold.late_ms = k->length_16ths;
        c.u.hold.pressed = k->before ? e->cursor - k->before : 0;
        post(e, &c);
        return;
    }
    c.u.live.seat = k->seat;
    c.u.live.pitch = k->pitch;
    c.u.live.velocity = k->velocity;
    c.u.live.quantize = k->quantize;
    c.u.live.length_16ths = k->length_16ths;
    post(e, &c);
}

uint64_t sc_print_replay(sc_engine *e, const sc_song *song, const sc_print *p, const sc_played *k, int n,
                         sc_print_sink sink, void *user)
{
    float buf[2 * BLOCK];
    sc_cmd c;
    if (!e || e->magic != SC_ENGINE_MAGIC || !song || !p || !sink || (n > 0 && !k))
        return 0;
    sc__hold_clear(e); /* from a print before this one */
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_STOP;
    post(e, &c);
    c.type = SC_CMD_SONG;
    c.u.song = song;
    post(e, &c);
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_PRINT;
    c.u.print = *p;
    post(e, &c);
    int i = 0;
    for (; i < n && k[i].at < 0; ++i) /* they wait for the downbeat */
        post_played(e, &k[i]);

    sc_engine_render(e, buf, 0); /* takes the commands */
    while (sc__printing(e) && (e->print.fading || e->print.phase == SC_PRINT_PREROLL)) {
        const int64_t left = (e->print.fading ? e->print.fade_end : e->print.downbeat) - e->cursor;
        sc_engine_render(e, buf, left < (int64_t)BLOCK ? (uint32_t)left : BLOCK);
    }
    const int64_t downbeat = e->print.downbeat, end = e->print.end;
    uint64_t delivered = 0;
    bool go = sc__printing(e);
    while (go) {
        for (; i < n && downbeat + k[i].at <= e->cursor; ++i)
            post_played(e, &k[i]);
        int64_t len = BLOCK;
        if (i < n && downbeat + k[i].at - e->cursor < len)
            len = downbeat + k[i].at - e->cursor;
        if (end > e->cursor && end - e->cursor < len)
            len = end - e->cursor; /* the tail is counted from there */
        sc_engine_render(e, buf, (uint32_t)len);
        delivered += (uint64_t)len;
        go = sink(user, buf, (uint32_t)len) && sc__printing(e);
    }
    sc__print_leave(e, SC_PRINT_OFF); /* if it was cancelled */
    return delivered;
}
