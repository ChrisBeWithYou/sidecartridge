/* Engine-agnostic voice allocator: fixed pool, oldest-released-then-oldest stealing. */
#include "sc_internal.h"

#include <string.h>

void sc_voice_pool_init(sc_voice_pool *p, uint32_t sample_rate)
{
    memset(p, 0, sizeof *p);
    p->sample_rate = sample_rate;
    for (int i = 0; i < SC_MAX_VOICES; ++i)
        p->voices[i].off_frame = INT64_MAX;
}

static sc_voice *pick(sc_voice_pool *p)
{
    sc_voice *best = NULL;
    for (int i = 0; i < SC_MAX_VOICES; ++i)
        if (!p->voices[i].active)
            return &p->voices[i];

    /* Steal: the voice released longest ago, else the one started longest ago. */
    for (int i = 0; i < SC_MAX_VOICES; ++i) {
        sc_voice *v = &p->voices[i];
        if (v->released && (!best || v->release_order < best->release_order))
            best = v;
    }
    if (!best) {
        for (int i = 0; i < SC_MAX_VOICES; ++i) {
            sc_voice *v = &p->voices[i];
            if (!best || v->start_order < best->start_order)
                best = v;
        }
    }
    p->stolen++;
    return best;
}

sc_voice *sc_voice_start(sc_voice_pool *p, const sc_patch *patch, uint8_t part,
                         uint8_t pitch, uint16_t velocity, int64_t off_frame, bool live)
{
    const sc_engine_api *api = sc_engine_api_get(patch->engine);
    if (!api)
        api = sc_engine_api_get(SC_ENGINE_CHIP);
    sc_voice *v = pick(p);

    /* A stolen voice of the same engine keeps its state so the engine can glide
     * its level instead of jumping; anything else starts from a clean state. */
    if (!v->active || v->api != api) {
        memset(&v->state, 0, sizeof v->state);
        api->voice_init(v->state.bytes, p->sample_rate);
    }
    v->api = api;
    v->engine = patch->engine < SC_ENGINE_COUNT ? patch->engine : (uint8_t)SC_ENGINE_CHIP;
    v->part = part;
    v->pitch = pitch;
    v->live = live ? 1u : 0u;
    v->active = 1;
    v->released = 0;
    v->off_frame = off_frame;
    v->start_order = ++p->order;
    v->release_order = 0;
    api->note_on(v->state.bytes, part, pitch, velocity, patch->macros);
    return v;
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

int sc_voice_count_active(const sc_voice_pool *p)
{
    int n = 0;
    for (int i = 0; i < SC_MAX_VOICES; ++i)
        n += p->voices[i].active;
    return n;
}
