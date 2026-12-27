/* Chord windows in ticks. See band_timeline.h for the rules. */
#include "band_timeline.h"

#include "../sc_internal.h"

#include <string.h>

void sc_band_timeline_build(sc_band_timeline *tl, const sc_song *song)
{
    int64_t start[SC_MAX_CHORDS], len[SC_MAX_CHORDS];
    int chords = sc__chord_windows(song, start, len);
    memset(tl, 0, sizeof *tl);
    tl->total_ticks = (int32_t)sc__song_total_ticks(song);

    int n = 0;
    int64_t slot_start = 0;
    for (int i = 0; i < chords; ++i) {
        int64_t slot_end = slot_start + (int64_t)song->chords[i].length_16ths * SC_TICKS_PER_16;
        if (slot_end > tl->total_ticks)
            slot_end = tl->total_ticks;
        if (len[i] <= 0)
            continue; /* no length, or past the loop limit: does not sound */
        sc_band_window *w = &tl->win[n++];
        w->slot = (uint8_t)i;
        w->slot_start = (int32_t)slot_start;
        w->slot_end = (int32_t)slot_end;
        w->start = (int32_t)start[i];
        w->end = (int32_t)(start[i] + len[i]);
        if (w->start < w->slot_start)
            w->flags |= SC_BAND_WIN_PUSHED;
        slot_start = slot_end;
    }
    tl->count = n;

    sc_band_window *first = &tl->win[0];
    if (first->start > 0) { /* pushed across the loop seam: split at the seam */
        sc_band_window *tail = &tl->win[n];
        *tail = *first;
        tail->slot_start += tl->total_ticks;
        tail->slot_end += tl->total_ticks;
        tail->end = tl->total_ticks;
        tail->flags = SC_BAND_WIN_PUSHED | SC_BAND_WIN_WRAPPED;
        first->start = 0;
        first->end -= tl->total_ticks;
        first->flags = SC_BAND_WIN_CONTINUES;
        tl->count = n + 1;
    }
}

int sc_band_window_at(const sc_band_timeline *tl, int64_t tick)
{
    if (tl->same)
        return tick >= 0 && tick < tl->total_ticks ? (int)(tick / SC_TICKS_PER_BAR) : -1;
    for (int i = 0; i < tl->count; ++i)
        if (tick >= tl->win[i].start && tick < tl->win[i].end)
            return i;
    return -1;
}
