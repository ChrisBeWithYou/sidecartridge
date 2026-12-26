#include "chord_hand.h"

#include <string.h>

/* When the window closes of the beat that keys first pressed at `first` count for; 0 = there is no beat. */
static uint64_t closes(const hand_beat *b, uint64_t first)
{
    if (!b->playing || b->long_us < 1.0)
        return 0;
    double window = 1000.0 * SC_LATE_MS;
    if (window > b->long_us / 4.0)
        window = b->long_us / 4.0;
    const double n = ((double)first - window - b->at_us) / b->long_us;
    double beat = (double)(int64_t)n;
    if (beat < n)
        beat += 1.0; /* the first beat with first <= beat + window */
    const double at = b->at_us + beat * b->long_us + window + HAND_GRACE_US;
    return at > 0.0 ? (uint64_t)at : 0u;
}

static hand_news consider(chord_hand *h, const midi_keys *k, uint64_t keys, uint8_t root, uint8_t mode, int closing)
{
    uint8_t note[MIDI_SPLIT];
    int n = 0, names = 0;
    unsigned pcs = 0;
    sc_found_chord f;
    for (int i = 0; i < MIDI_SPLIT; ++i)
        if ((keys >> i) & 1u)
            note[n++] = (uint8_t)i, pcs |= 1u << i % 12;
    for (; pcs; pcs &= pcs - 1u)
        ++names;
    sc_chord_find(root, mode, note, n, 1, &f);
    if (closing && f.status != SC_FIND_CHORD) {
        h->missed = 1;
        return HAND_SAME; /* they are still arriving */
    }
    if (h->held && h->status == SC_FIND_CHORD && names < 3 && (midi_keys_down(k) & h->keys))
        return HAND_SAME; /* readable or not */
    h->lost = f.status == SC_FIND_NONE;
    if (h->lost)
        return HAND_LOST;
    h->keys = keys;
    h->status = f.status;
    if (h->held && !memcmp(h->now.h, f.h, sizeof f.h) && h->now.key_root == root && h->now.key_mode == mode)
        return HAND_SAME;
    memcpy(h->now.h, f.h, sizeof f.h);
    h->now.key_root = root;
    h->now.key_mode = mode;
    h->held = 1;
    return HAND_HOLD;
}

hand_news chord_hand_step(chord_hand *h, midi_keys *k, uint8_t key_root, uint8_t key_mode, const hand_beat *b,
                          uint64_t now_us, uint64_t *pressed_us)
{
    uint64_t keys = 0;
    if (k->waiting && h->wait_from != k->first_us) {
        h->wait_from = k->first_us;
        h->closed = h->missed = 0;
    }
    const int was_closed = h->closed, was_missed = h->missed;
    switch (midi_keys_chord(k, now_us, &keys)) {
    case MIDI_CHORD_READ:
        *pressed_us = was_missed ? 0u : was_closed ? k->newest_us : k->first_us;
        h->wait_from = 0;
        return consider(h, k, keys, key_root, key_mode, 0);
    case MIDI_CHORD_OVER:
        h->lost = 0;
        if (!h->held)
            return HAND_SAME;
        h->held = 0;
        return HAND_RELEASE;
    default:
        break;
    }
    const uint64_t end = k->waiting && !h->closed ? closes(b, k->first_us) : 0;
    if (!end || now_us < end)
        return HAND_SAME;
    h->closed = 1;
    *pressed_us = k->first_us;
    return consider(h, k, midi_keys_peek(k), key_root, key_mode, 1);
}

uint64_t chord_hand_due(const chord_hand *h, const midi_keys *k, const hand_beat *b)
{
    if (!k->waiting)
        return 0;
    const uint64_t settled = midi_keys_settles(k);
    const int closed = h->closed && h->wait_from == k->first_us;
    const uint64_t end = closed ? 0 : closes(b, k->first_us);
    return end && end < settled ? end : settled;
}
