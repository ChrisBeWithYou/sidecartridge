/* Engine-agnostic voice allocator: fixed pool, oldest-released-then-oldest stealing,
 * per-seat voice cap and same-pitch re-strike. */
#include "sc_internal.h"
#include "sc_arp.h"
#include "sc_fx.h"

#include <string.h>

#define MOVE_MS 5 /* a taken voice moves to its new place this fast */
#define HAND_OVER_MS 8 /* long enough for a bass note not to click */

void sc_voice_pool_init(sc_voice_pool *p, uint32_t sample_rate)
{
    memset(p, 0, sizeof *p);
    p->sample_rate = sample_rate;
    for (int i = 0; i < SC_MAX_VOICES; ++i)
        p->voices[i].off_frame = INT64_MAX;
}

/* Voice to steal when the pool is full: the one released longest ago, else the one
 * started longest ago. */
static sc_voice *oldest(sc_voice_pool *p)
{
    sc_voice *best = NULL;
    for (int i = 0; i < SC_MAX_VOICES; ++i) {
        sc_voice *v = &p->voices[i];
        if (v->active && v->released && (!best || v->release_order < best->release_order))
            best = v;
    }
    if (best)
        return best;
    for (int i = 0; i < SC_MAX_VOICES; ++i) {
        sc_voice *v = &p->voices[i];
        if (v->active && (!best || v->start_order < best->start_order))
            best = v;
    }
    return best;
}

/* The seat's own voice held longest. */
static sc_voice *oldest_held(sc_voice_pool *p, int seat)
{
    sc_voice *best = NULL;
    for (int i = 0; i < SC_MAX_VOICES; ++i) {
        sc_voice *v = &p->voices[i];
        if (v->active && !v->released && v->seat == seat &&
            (!best || v->start_order < best->start_order))
            best = v;
    }
    return best;
}

/* The cap counts voices still held. A released voice is only fading out: taking it would
 * hand its oscillator phase to the new note, and a chain of such takeovers from chord to
 * chord would make every loop pass differ a little from the last. */
static sc_voice *pick(sc_voice_pool *p, uint8_t seat, uint8_t voice_cap)
{
    if (voice_cap > 0) {
        int held = 0;
        for (int i = 0; i < SC_MAX_VOICES; ++i)
            held += p->voices[i].active && !p->voices[i].released && p->voices[i].seat == seat;
        if (held >= voice_cap) {
            sc_voice *v = oldest_held(p, seat);
            if (v) {
                p->stolen++;
                return v;
            }
        }
    }
    for (int i = 0; i < SC_MAX_VOICES; ++i)
        if (!p->voices[i].active)
            return &p->voices[i];

    /* Steal: the voice released longest ago, else the one started longest ago. */
    p->stolen++;
    return oldest(p);
}

sc_voice *sc_voice_start(sc_voice_pool *p, const sc_patch *patch, uint8_t seat, uint8_t role,
                         uint8_t voice_cap, uint8_t pitch, uint16_t velocity,
                         int64_t off_frame, bool live, int8_t place)
{
    const sc_engine_api *api = sc_engine_api_get(patch->engine);
    if (!api)
        api = sc_engine_api_get(SC_ENGINE_CHIP);

    /* Same-pitch re-strike: end the held note before the new one starts. A held chord on one voice is not
     * at the pitch it is filed under, so a note beside it leaves it alone. */
    for (int i = 0; i < SC_MAX_VOICES; ++i) {
        sc_voice *h = &p->voices[i];
        if (h->active && !h->released && h->seat == seat && h->pitch == pitch &&
            h->live == (live ? 1u : 0u) && !h->arp.count)
            sc_voice_release(p, h);
    }

    sc_voice *v = pick(p, seat, voice_cap);

    /* A stolen voice of the same engine keeps its state so the engine can glide
     * its level instead of jumping; anything else starts from a clean state. A fading
     * voice is not at the level its state says, so it does too. */
    if (!v->active || v->api != api || v->fade_len) {
        memset(&v->state, 0, sizeof v->state);
        api->voice_init(v->state.bytes, p->sample_rate);
        v->place = (float)place / SC_PLACE_FULL;
        v->move_left = 0;
    } else { /* what is left of the old note is heard where it was */
        v->move_left = p->sample_rate * MOVE_MS / 1000u;
        v->move_step = ((float)place / SC_PLACE_FULL - v->place) / (float)v->move_left;
    }
    v->place_to = (float)place / SC_PLACE_FULL;
    v->api = api;
    v->engine = patch->engine < SC_ENGINE_COUNT ? patch->engine : (uint8_t)SC_ENGINE_CHIP;
    v->seat = seat;
    v->pitch = pitch;
    v->live = live ? 1u : 0u;
    v->active = 1;
    v->released = 0;
    v->off_frame = off_frame;
    v->start_order = ++p->order;
    v->release_order = 0;
    v->fade_len = v->fade_left = 0;
    memset(&v->arp, 0, sizeof v->arp);
    api->note_on(v->state.bytes, role, pitch, velocity, patch->macros);
    return v;
}

void sc_voice_set_hardware(sc_voice *v, bool on)
{
    v->hardware = on ? 1u : 0u;
    if (v->api->set_hardware)
        v->api->set_hardware(v->state.bytes, on);
}

void sc_voice_set_span(sc_voice *v, uint8_t role, int64_t frames)
{
    if (SC_FX_TIMED(role) && frames > 0 && frames < INT32_MAX && v->api->set_span)
        v->api->set_span(v->state.bytes, (uint32_t)frames);
}

void sc_voice_set_glide(sc_voice *v, int semis, int64_t frames)
{
    if (semis != 0 && frames > 0 && frames < INT32_MAX && v->api->set_glide)
        v->api->set_glide(v->state.bytes, (float)semis, (uint32_t)frames);
}

void sc_voice_hand_over(sc_voice_pool *p, uint8_t seat)
{
    for (int i = 0; i < SC_MAX_VOICES; ++i)
        if (p->voices[i].active && p->voices[i].seat == seat && !p->voices[i].live)
            sc_voice_fade(p, &p->voices[i], p->sample_rate * HAND_OVER_MS / 1000u);
}

void sc_voice_set_arp(sc_voice *v, const sc_arp *arp)
{
    if (!arp->count || !v->api->set_arp)
        return;
    v->arp = *arp;
    if (v->arp.count > SC_ARP_NOTES)
        v->arp.count = SC_ARP_NOTES;
    v->arp_hz = sc__arp_hz(arp->rate, v->engine);
    v->arp_step = v->arp_age = 0;
    v->api->set_arp(v->state.bytes, v->arp.semi[0]);
}

bool sc_voice_render(sc_voice *v, uint32_t sample_rate, float *buf, uint32_t frames)
{
    if (!v->arp.count)
        return v->api->render(v->state.bytes, buf, frames);
    bool more = true;
    while (frames > 0 && more) {
        const int64_t next = (v->arp_step + 1) * (int64_t)sample_rate / v->arp_hz;
        uint32_t n = frames;
        if (next - v->arp_age < (int64_t)n)
            n = (uint32_t)(next - v->arp_age);
        more = v->api->render(v->state.bytes, buf, n);
        v->arp_age += n;
        if (v->arp_age == next) {
            ++v->arp_step;
            v->api->set_arp(v->state.bytes, v->arp.semi[v->arp_step % v->arp.count]);
        }
        buf += n;
        frames -= n;
    }
    return more;
}

void sc_voice_release(sc_voice_pool *p, sc_voice *v)
{
    if (!v->active || v->released)
        return;
    v->released = 1;
    v->off_frame = INT64_MAX;
    v->release_order = ++p->order;
    v->api->note_off(v->state.bytes);
}

void sc_voice_fade(sc_voice_pool *p, sc_voice *v, uint32_t frames)
{
    if (!v->active)
        return;
    sc_voice_release(p, v);
    if (v->fade_len == 0)
        v->fade_len = v->fade_left = frames > 0 ? frames : 1u;
}

int sc_voice_count_active(const sc_voice_pool *p)
{
    int n = 0;
    for (int i = 0; i < SC_MAX_VOICES; ++i)
        n += p->voices[i].active;
    return n;
}
