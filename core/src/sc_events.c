/* Audio-to-interface event ring and the engine's emit helpers. */
#include "sc_internal.h"
#include "sc/sc_events.h"

#include <stdatomic.h>
#include <string.h>

#define RING_ALIGN 64u

struct sc_ui_ring {
    atomic_uint head;    /* written by the producer */
    SC_CACHE_PAD(pad0);
    atomic_uint tail;    /* written by the consumer */
    SC_CACHE_PAD(pad1);
    atomic_uint dropped; /* written by the producer */
    SC_CACHE_PAD(pad2);
    sc_ui_event slots[SC_UI_RING_CAP];
};

size_t sc_ui_ring_size(void)
{
    return sizeof(sc_ui_ring) + RING_ALIGN;
}

sc_ui_ring *sc_ui_ring_init(void *mem, size_t size)
{
    if (!mem || size < sc_ui_ring_size())
        return NULL;
    uintptr_t p = ((uintptr_t)mem + (RING_ALIGN - 1u)) & ~(uintptr_t)(RING_ALIGN - 1u);
    sc_ui_ring *r = (sc_ui_ring *)p;
    memset(r->slots, 0, sizeof r->slots);
    atomic_init(&r->head, 0u);
    atomic_init(&r->tail, 0u);
    atomic_init(&r->dropped, 0u);
    return r;
}

bool sc_ui_ring_push(sc_ui_ring *r, const sc_ui_event *ev)
{
    unsigned head = atomic_load_explicit(&r->head, memory_order_relaxed);
    unsigned tail = atomic_load_explicit(&r->tail, memory_order_acquire);
    if (head - tail >= SC_UI_RING_CAP) {
        unsigned d = atomic_load_explicit(&r->dropped, memory_order_relaxed);
        atomic_store_explicit(&r->dropped, d + 1u, memory_order_relaxed);
        return false;
    }
    r->slots[head & (SC_UI_RING_CAP - 1u)] = *ev;
    atomic_store_explicit(&r->head, head + 1u, memory_order_release);
    return true;
}

bool sc_ui_ring_pop(sc_ui_ring *r, sc_ui_event *ev)
{
    unsigned tail = atomic_load_explicit(&r->tail, memory_order_relaxed);
    unsigned head = atomic_load_explicit(&r->head, memory_order_acquire);
    if (head == tail)
        return false;
    *ev = r->slots[tail & (SC_UI_RING_CAP - 1u)];
    atomic_store_explicit(&r->tail, tail + 1u, memory_order_release);
    return true;
}

uint32_t sc_ui_ring_dropped(sc_ui_ring *r)
{
    return r ? (uint32_t)atomic_load_explicit(&r->dropped, memory_order_relaxed) : 0u;
}

void sc_engine_set_ui_ring(sc_engine *e, sc_ui_ring *r)
{
    if (!e)
        return;
    e->ui_ring = r;
    e->ui_beat_key = 0;
}

/* ---- Emit helpers called from sc_engine.c (audio thread) ------------------ */

void sc__ui_note(sc_engine *e, uint8_t type, uint8_t seat, uint8_t pitch, uint16_t velocity,
                 int64_t frame, uint8_t flags)
{
    if (!e->ui_ring)
        return;
    /* What a print keeps silent is not shown either. */
    if (type != SC_UI_TRANSPORT &&
        (e->print.phase == SC_PRINT_PREROLL || !((e->print.mix_mask >> seat) & 1u)))
        return;
    sc_ui_event ev;
    memset(&ev, 0, sizeof ev);
    ev.frame = frame;
    ev.type = type;
    ev.seat = seat;
    ev.pitch = pitch;
    ev.velocity = velocity;
    ev.flags = flags;
    if (type == SC_UI_TRANSPORT)
        e->ui_beat_key = 0; /* the next beat is reported, even if it repeats */
    (void)sc_ui_ring_push(e->ui_ring, &ev);
}

void sc__ui_chord(sc_engine *e, uint8_t type, uint8_t seat, uint8_t pitch, const sc_arp *arp,
                  uint16_t velocity, int64_t frame, uint8_t flags)
{
    if (!arp->count)
        sc__ui_note(e, type, seat, pitch, velocity, frame, flags);
    for (int i = 0; i < arp->count && i < SC_ARP_NOTES; ++i)
        sc__ui_note(e, type, seat, (uint8_t)(pitch + arp->semi[i]), velocity, frame, flags);
}

void sc__ui_live(sc_engine *e, uint8_t type, uint8_t seat, bool on, int64_t frame, uint8_t flags)
{
    if (!e->ui_ring)
        return;
    sc_ui_event ev;
    memset(&ev, 0, sizeof ev);
    ev.frame = frame;
    ev.type = type;
    ev.seat = seat;
    ev.pitch = on ? 1u : 0u;
    ev.flags = flags;
    (void)sc_ui_ring_push(e->ui_ring, &ev);
}

void sc__ui_beat(sc_engine *e, uint32_t bar, uint32_t beat, int64_t frame)
{
    if (!e->ui_ring)
        return;
    int64_t key = (int64_t)bar * 64 + (int64_t)beat + 1;
    if (key == e->ui_beat_key)
        return;
    e->ui_beat_key = key;
    sc_ui_event ev;
    memset(&ev, 0, sizeof ev);
    ev.frame = frame;
    ev.type = SC_UI_BEAT;
    ev.bar = (uint16_t)bar;
    ev.beat = (uint8_t)beat;
    (void)sc_ui_ring_push(e->ui_ring, &ev);
}

void sc__ui_song(sc_engine *e, int64_t frame)
{
    if (!e->ui_ring)
        return;
    sc_ui_event ev;
    memset(&ev, 0, sizeof ev);
    ev.frame = frame;
    ev.type = SC_UI_SONG;
    ev.serial = e->song_serial;
    (void)sc_ui_ring_push(e->ui_ring, &ev);
}
