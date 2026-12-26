/* sidecartridge core: lock-free structures with one producer at a time and one consumer.
 *
 * sc_cmd_ring: fixed-capacity command queue, control thread to audio thread.
 * sc_stats_box: triple buffer for the stats snapshot, audio thread to control thread.
 * Both are wait-free on each side and never block.
 */
#ifndef SC_RING_H
#define SC_RING_H

#include <stdatomic.h>
#include "sc/sc.h"

#define SC_CMD_RING_CAP 256u /* power of two */

#define SC_CACHE_PAD(n) char n[64 - sizeof(atomic_uint)]

/* Indices sit on separate cache lines so producer and consumer do not contend. */
typedef struct sc_cmd_ring {
    atomic_uint head;    /* written by the producer */
    SC_CACHE_PAD(pad0);
    atomic_uint tail;    /* written by the consumer */
    SC_CACHE_PAD(pad1);
    atomic_uint dropped; /* producer-side count of rejected posts */
    SC_CACHE_PAD(pad2);
    sc_cmd slots[SC_CMD_RING_CAP];
} sc_cmd_ring;

void sc_cmd_ring_init(sc_cmd_ring *r);
bool sc_cmd_ring_push(sc_cmd_ring *r, const sc_cmd *c);  /* producer */
bool sc_cmd_ring_pop(sc_cmd_ring *r, sc_cmd *c);         /* consumer */
/* Consumer: the next one, still in the ring, or NULL. */
const sc_cmd *sc_cmd_ring_peek(sc_cmd_ring *r);

/* Triple buffer. The writer fills its back buffer and swaps it with the middle one;
 * the reader swaps the middle one with its front buffer when fresh data is flagged. */
#define SC_BOX_FRESH 4u

typedef struct sc_stats_box {
    sc_stats buf[3];
    atomic_uint middle;   /* index | SC_BOX_FRESH */
    SC_CACHE_PAD(pad0);
    atomic_uint reads;    /* incremented by the reader on fresh reads */
    SC_CACHE_PAD(pad1);
    unsigned back;                     /* writer only */
    unsigned front;                    /* reader only */
} sc_stats_box;

void sc_stats_box_init(sc_stats_box *b);
sc_stats *sc_stats_box_back(sc_stats_box *b);           /* writer */
void sc_stats_box_publish(sc_stats_box *b);             /* writer */
/* Reader. Returns true if the snapshot is new since the last read. */
bool sc_stats_box_read(sc_stats_box *b, sc_stats *out);

#endif /* SC_RING_H */
