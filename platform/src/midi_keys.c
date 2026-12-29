#include "midi_keys.h"

#include <string.h>

static midi_hand *hand_of(midi_keys *k, uint16_t keyboard, int make)
{
    midi_hand *room = NULL;
    for (int i = 0; i < MIDI_KEYBOARDS; ++i) {
        if (k->hand[i].keyboard == keyboard)
            return &k->hand[i];
        if (!k->hand[i].keyboard && !room)
            room = &k->hand[i];
    }
    if (!make || !room)
        return NULL;
    memset(room, 0, sizeof *room);
    room->keyboard = keyboard;
    return room;
}

uint64_t midi_keys_down(const midi_keys *k)
{
    uint64_t m = 0;
    for (int i = 0; i < MIDI_KEYBOARDS; ++i)
        m |= k->hand[i].down;
    return m;
}

int midi_keys_sounds(const midi_keys *k, uint8_t seat, uint8_t pitch)
{
    for (int i = 0; i < MIDI_MELODY; ++i)
        if (k->voice[i].on && k->voice[i].seat == seat && k->voice[i].pitch == pitch)
            return 1;
    return 0;
}

/* Ends a voice. The note goes on if another key holds the same one. */
static int voice_end(midi_keys *k, midi_voice *v, midi_note *out)
{
    v->on = 0;
    if (midi_keys_sounds(k, v->seat, v->pitch))
        return 0;
    out->on = 0;
    out->seat = v->seat;
    out->pitch = v->pitch;
    out->velocity = 0;
    return 1;
}

static int melody_on(midi_keys *k, const midi_event *e, uint8_t seat, int octave, midi_note *out)
{
    const int pitch = e->note + 12 * octave;
    midi_voice *v = NULL;
    int n = 0;
    if (pitch < 0 || pitch > 127)
        return 0;
    for (int i = 0; i < MIDI_MELODY; ++i) { /* its own from before, a free one, or the oldest */
        midi_voice *x = &k->voice[i];
        if (x->on && x->keyboard == e->keyboard && x->key == e->note) {
            v = x;
            break;
        }
        if (!v || (v->on && (!x->on || x->order < v->order)))
            v = x;
    }
    if (v->on)
        n = voice_end(k, v, out);
    v->on = 1;
    v->kept = 0;
    v->keyboard = e->keyboard;
    v->key = e->note;
    v->seat = seat;
    v->pitch = (uint8_t)pitch;
    v->order = ++k->order;
    out[n].on = 1;
    out[n].seat = seat;
    out[n].pitch = (uint8_t)pitch;
    /* A soft key is still heard over the band; a firm one is as loud as a button. */
    out[n].velocity = (uint16_t)(65535.0f * (0.25f + 0.75f * (float)e->velocity / 127.0f));
    return n + 1;
}

static int melody_off(midi_keys *k, const midi_event *e, int pedal, midi_note *out)
{
    for (int i = 0; i < MIDI_MELODY; ++i) {
        midi_voice *v = &k->voice[i];
        if (!v->on || v->kept || v->keyboard != e->keyboard || v->key != e->note)
            continue;
        if (!pedal)
            return voice_end(k, v, out);
        v->kept = 1;
        return 0;
    }
    return 0;
}

/* Everything of one keyboard, or only what its pedal kept. */
static int let_go(midi_keys *k, midi_hand *h, int only_kept, midi_note *out)
{
    int n = 0;
    for (int i = 0; i < MIDI_MELODY; ++i) {
        midi_voice *v = &k->voice[i];
        if (v->on && v->keyboard == h->keyboard && (v->kept || !only_kept))
            n += voice_end(k, v, &out[n]);
    }
    h->pedal = 0;
    h->kept = 0;
    if (!only_kept) { /* unlike a finger that lifts, this also takes back a chord that is still arriving */
        h->struck = 0;
        h->down = 0;
        if (!midi_keys_peek(k))
            k->waiting = 0;
    }
    return n;
}

int midi_keys_event(midi_keys *k, const midi_event *e, uint8_t seat, int octave,
                    midi_note out[MIDI_NOTES_MAX])
{
    const int low = e->note < MIDI_SPLIT;
    int n = 0;
    if (e->kind == MIDI_LET_GO && !e->keyboard) {
        for (int i = 0; i < MIDI_KEYBOARDS; ++i)
            if (k->hand[i].keyboard)
                n += let_go(k, &k->hand[i], 0, &out[n]);
        return n;
    }
    midi_hand *h = hand_of(k, e->keyboard, e->kind == MIDI_ON || e->kind == MIDI_PEDAL);
    if (!h || !e->keyboard)
        return 0;
    switch (e->kind) {
    case MIDI_ON: {
        if (!low)
            return melody_on(k, e, seat, octave, out);
        const uint64_t bit = (uint64_t)1 << e->note;
        if (!k->waiting) {
            for (int i = 0; i < MIDI_KEYBOARDS; ++i)
                k->hand[i].struck = 0;
            k->first_us = e->t_us;
        }
        h->struck |= bit;
        k->newest_us = e->t_us;
        k->waiting = 1;
        h->down |= bit;
        return 0;
    }
    case MIDI_OFF:
        if (!low)
            return melody_off(k, e, h->pedal, out);
        if (h->pedal)
            h->kept |= h->down & ((uint64_t)1 << e->note);
        h->down &= ~((uint64_t)1 << e->note);
        return 0;
    case MIDI_PEDAL:
        if (!e->velocity)
            return let_go(k, h, 1, out);
        h->pedal = 1;
        return 0;
    case MIDI_LET_GO:
        return let_go(k, h, 0, out);
    case MIDI_GONE:
        n = let_go(k, h, 0, out);
        h->keyboard = 0;
        return n;
    default:
        return 0;
    }
}

uint64_t midi_keys_peek(const midi_keys *k)
{
    uint64_t m = midi_keys_down(k);
    for (int i = 0; i < MIDI_KEYBOARDS && k->waiting; ++i)
        m |= k->hand[i].struck;
    return m;
}

uint64_t midi_keys_settles(const midi_keys *k)
{
    const uint64_t m = midi_keys_peek(k);
    return k->newest_us + (m & (m - 1u) ? MIDI_WAIT_US : MIDI_WAIT1_US);
}

midi_chord_news midi_keys_chord(midi_keys *k, uint64_t now_us, uint64_t *keys)
{
    if (k->waiting) {
        const uint64_t m = midi_keys_peek(k);
        if (now_us < midi_keys_settles(k))
            return MIDI_CHORD_SAME;
        k->waiting = 0;
        k->alive = 1;
        *keys = m;
        return MIDI_CHORD_READ;
    }
    uint64_t held = midi_keys_down(k);
    for (int i = 0; i < MIDI_KEYBOARDS; ++i)
        held |= k->hand[i].kept;
    if (!k->alive || held)
        return MIDI_CHORD_SAME;
    k->alive = 0;
    return MIDI_CHORD_OVER;
}
