/* The melody layer's notes. See melody.h. No SDL. */
#include "melody.h"

#include <string.h>

#define ROOT_LOW 67 /* the root lies here or in the eleven notes above: over the band's chords */

static const uint8_t slot_button[MELODY_SLOTS] = {
    BTN_DOWN, BTN_LEFT, BTN_UP, BTN_RIGHT, BTN_SOUTH, BTN_WEST, BTN_NORTH, BTN_EAST
};

int melody_button(int slot)
{
    return slot >= 0 && slot < MELODY_SLOTS ? slot_button[slot] : -1;
}

int melody_slot(int button)
{
    for (int i = 0; i < MELODY_SLOTS; ++i)
        if (slot_button[i] == button)
            return i;
    return -1;
}

void melody_map_make(const sc_harmony_frame *f, int octave, melody_map *out)
{
    int root = ROOT_LOW + (f->root_pc + 12 - ROOT_LOW % 12) % 12;
    root += 12 * (octave < 0 ? -1 : octave > 0 ? 1 : 0);

    /* The faces: the chord's own tones, its first four where it has more: root, third, fifth, seventh. A
     * chord of three or fewer goes on an octave higher. */
    int face[MELODY_STEPS], n = 0, count = f->tone_count > SC_MAX_CHORD_NOTES ? SC_MAX_CHORD_NOTES
                                                                              : f->tone_count;
    for (int i = 0; i < MELODY_STEPS; ++i)
        face[i] = 0;
    for (int i = 0; i < count && n < MELODY_STEPS; ++i) {
        const int iv = f->tone_iv[i] % 12;
        int k = n, seen = 0;
        for (int j = 0; j < n; ++j)
            seen |= face[j] == iv;
        if (seen)
            continue;
        for (; k > 0 && face[k - 1] > iv; --k)
            face[k] = face[k - 1];
        face[k] = iv;
        ++n;
    }
    if (n == 0)
        n = 1;
    unsigned faces = 0;
    for (int i = 0; i < MELODY_STEPS; ++i) {
        if (i >= n)
            face[i] = face[i - n] + 12;
        faces |= 1u << (face[i] % 12);
        out->pitch[MELODY_STEPS + i] = (uint8_t)(root + face[i]);
    }

    /* the steps: scale notes that are neither on a face nor to be avoided, from the root up */
    const unsigned scale = f->lead_mask & 0xFFFu;
    unsigned free_notes = scale & ~faces, on_face = 0;
    /* Where the chord leaves fewer than two of them, its own tones an octave up fill in; the
     * same note at two octaves would be a poor use of four buttons. */
    if (!(free_notes & (free_notes - 1u))) {
        free_notes |= faces;
        for (int i = 0; i < MELODY_STEPS; ++i)
            on_face |= 1u << face[i];
    }
    int iv = 0;
    for (int i = 0; i < MELODY_STEPS; ++iv)
        if (((free_notes >> (iv % 12)) & 1u) && !((on_face >> iv) & 1u))
            out->pitch[i++] = (uint8_t)(root + iv);
}

void melody_note_name(const sc_harmony_frame *f, const char *symbol, int pitch, char out[4])
{
    static const uint8_t letter_pc[7] = { 9, 11, 0, 2, 4, 5, 7 }; /* A to G */
    static const char *const plain[12] = { "C", "C#", "D", "Eb", "E", "F",
                                           "F#", "G", "Ab", "A", "Bb", "B" };
    const int pc = pitch % 12, iv = (pc + 12 - f->root_pc % 12) % 12;
    out[0] = plain[pc][0];
    out[1] = plain[pc][1];
    out[2] = out[3] = '\0';
    if (!symbol || symbol[0] < 'A' || symbol[0] > 'G')
        return;
    for (int k = 0; k < 7; ++k) {
        if (f->scale_iv[k] != iv)
            continue;
        const int letter = (symbol[0] - 'A' + k) % 7;
        const int off = (pc + 12 - letter_pc[letter]) % 12;
        if (off != 0 && off != 1 && off != 11)
            return; /* a double accidental: the plain name reads better */
        out[0] = (char)('A' + letter);
        out[1] = off == 1 ? '#' : off == 11 ? 'b' : '\0';
        return;
    }
}

int melody_release(melody_hold *h, int slot, melody_note *end)
{
    if (slot < 0 || slot >= MELODY_SLOTS || !h->on[slot])
        return 0;
    h->on[slot] = 0;
    end->seat = h->seat[slot];
    end->pitch = h->pitch[slot];
    for (int i = 0; i < MELODY_SLOTS; ++i)
        if (h->on[i] && h->seat[i] == end->seat && h->pitch[i] == end->pitch)
            return 0;
    return 1;
}

int melody_press(melody_hold *h, int slot, uint8_t seat, uint8_t pitch, melody_note *end)
{
    if (slot < 0 || slot >= MELODY_SLOTS)
        return 0;
    const int ended = melody_release(h, slot, end);
    h->on[slot] = 1;
    h->seat[slot] = seat;
    h->pitch[slot] = pitch;
    return ended;
}
