/* The fast chip arpeggio: from a chord to one note. See sc_arp.h. */
#include "sc_arp.h"

#include "band/band_comp.h"

#include <string.h>

#define NOTES_MAX 16 /* of a chord, before any are left out */

/* The inner note to leave out next. */
static int spare(const uint8_t *m, int n)
{
    for (int i = 1; i < n - 1; ++i)
        for (int k = 0; k < n; ++k)
            if (k != i && m[k] % 12 == m[i] % 12)
                return i;
    for (int i = 1; i < n - 1; ++i)
        for (int k = 0; k < n; ++k)
            if ((m[k] + 7) % 12 == m[i] % 12)
                return i;
    return 1;
}

int sc__arp_fold(sc_arp *arp, const uint8_t *midi, int n, uint8_t rate)
{
    uint8_t m[NOTES_MAX];
    int count = 0;
    memset(arp, 0, sizeof *arp);
    for (int i = 0; i < n && count < NOTES_MAX; ++i) {
        int at = count;
        bool there = false;
        for (int k = 0; k < count; ++k)
            there = there || m[k] == midi[i];
        if (there || midi[i] > 127)
            continue;
        for (; at > 0 && m[at - 1] > midi[i]; --at)
            m[at] = m[at - 1];
        m[at] = midi[i];
        ++count;
    }
    if (count == 0)
        return -1;
    while (count > SC_ARP_NOTES) {
        const int gone = spare(m, count--);
        memmove(&m[gone], &m[gone + 1], (size_t)(count - gone));
    }
    if (count == 2 && m[0] + 12 <= 127) {
        const uint8_t octave = (uint8_t)(m[0] + 12);
        if (m[1] < octave) {
            m[2] = octave;
            count = 3;
        } else if (m[1] > octave) {
            m[2] = m[1];
            m[1] = octave;
            count = 3;
        }
    }
    if (count > 1) {
        arp->rate = rate;
        arp->count = (uint8_t)count;
        for (int i = 0; i < count; ++i)
            arp->semi[i] = (int8_t)(m[i] - m[0]);
    }
    return m[0];
}

int sc__arp_merge(sc_note *notes, int n, uint8_t rate)
{
    int out = 0;
    for (int i = 0, end; i < n; i = end) {
        end = i + 1;
        while (end < n && notes[i].voice_count > 1 && notes[end].voice_count > 1 &&
               notes[end].tick == notes[i].tick && end - i < NOTES_MAX)
            ++end;
        sc_note one = notes[i];
        if (end - i > 1) {
            uint8_t midi[NOTES_MAX];
            for (int k = i; k < end; ++k) {
                const sc_note *nt = &notes[k];
                midi[k - i] = nt->pitch;
                if (nt->velocity > one.velocity)           one.velocity = nt->velocity;
                if (nt->length_ticks > one.length_ticks)   one.length_ticks = nt->length_ticks;
                if (nt->offset_frames < one.offset_frames) one.offset_frames = nt->offset_frames;
            }
            one.pitch = (uint8_t)sc__arp_fold(&one.arp, midi, end - i, rate);
            one.arp.lifted = one.arp.count > 0;
            one.voice_index = 0;
            one.voice_count = 1;
        }
        notes[out++] = one;
    }
    return out;
}

uint32_t sc__arp_hz(uint8_t rate, uint8_t engine)
{
    if (rate == 0)
        return engine == SC_ENGINE_SID ? 50u : 60u;
    return rate < SC_ARP_RATE_MIN ? SC_ARP_RATE_MIN : rate > SC_ARP_RATE_MAX ? SC_ARP_RATE_MAX : rate;
}

bool sc__seat_arps(const sc_song *s, int seat)
{
    const sc_seat *st = &s->seats[seat];
    if (st->role == SC_SEAT_DRUMS)
        return false;
    return sc_seat_voice(st) == SC_VOICE_ARP_CHORD ||
           ((st->role == SC_SEAT_CHORDS || st->role == SC_SEAT_ARP) && st->feel.pattern > 0 && sc_band_comp_arps(st->feel.pattern - 1));
}
