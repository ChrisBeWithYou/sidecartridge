#include "sc_ring.h"

#include <string.h>

void sc_cmd_ring_init(sc_cmd_ring *r)
{
    atomic_init(&r->head, 0u);
    atomic_init(&r->tail, 0u);
    atomic_init(&r->dropped, 0u);
    memset(r->slots, 0, sizeof r->slots);
}

bool sc_cmd_ring_push(sc_cmd_ring *r, const sc_cmd *c)
{
    unsigned head = atomic_load_explicit(&r->head, memory_order_relaxed);
    unsigned tail = atomic_load_explicit(&r->tail, memory_order_acquire);
    if (head - tail >= SC_CMD_RING_CAP) {
        unsigned d = atomic_load_explicit(&r->dropped, memory_order_relaxed);
        atomic_store_explicit(&r->dropped, d + 1u, memory_order_relaxed);
        return false;
    }
    r->slots[head & (SC_CMD_RING_CAP - 1u)] = *c;
    atomic_store_explicit(&r->head, head + 1u, memory_order_release);
    return true;
}

bool sc_cmd_ring_pop(sc_cmd_ring *r, sc_cmd *c)
{
    unsigned tail = atomic_load_explicit(&r->tail, memory_order_relaxed);
    unsigned head = atomic_load_explicit(&r->head, memory_order_acquire);
    if (head == tail)
        return false;
    *c = r->slots[tail & (SC_CMD_RING_CAP - 1u)];
    atomic_store_explicit(&r->tail, tail + 1u, memory_order_release);
    return true;
}

const sc_cmd *sc_cmd_ring_peek(sc_cmd_ring *r)
{
    const unsigned tail = atomic_load_explicit(&r->tail, memory_order_relaxed);
    if (atomic_load_explicit(&r->head, memory_order_acquire) == tail)
        return NULL;
    return &r->slots[tail & (SC_CMD_RING_CAP - 1u)];
}

void sc_stats_box_init(sc_stats_box *b)
{
    memset(b->buf, 0, sizeof b->buf);
    b->back = 0u;
    atomic_init(&b->middle, 1u);
    b->front = 2u;
    atomic_init(&b->reads, 0u);
}

sc_stats *sc_stats_box_back(sc_stats_box *b)
{
    return &b->buf[b->back];
}

void sc_stats_box_publish(sc_stats_box *b)
{
    unsigned prev = atomic_exchange_explicit(&b->middle, b->back | SC_BOX_FRESH,
                                             memory_order_acq_rel);
    b->back = prev & 3u;
}

bool sc_stats_box_read(sc_stats_box *b, sc_stats *out)
{
    unsigned mid = atomic_load_explicit(&b->middle, memory_order_relaxed);
    bool fresh = (mid & SC_BOX_FRESH) != 0u;
    if (fresh) {
        unsigned prev = atomic_exchange_explicit(&b->middle, b->front, memory_order_acq_rel);
        b->front = prev & 3u;
        unsigned n = atomic_load_explicit(&b->reads, memory_order_relaxed);
        atomic_store_explicit(&b->reads, n + 1u, memory_order_release);
    }
    *out = b->buf[b->front];
    return fresh;
}
