/* The progressions of the styles (band_style_progs.h) applied to a song. Control thread only. */
#include "band_style_progs.h"

#include <string.h>

_Static_assert(SC_STYLE_PROG_FIRST >= SC_BAND_PROG_COUNT, "the numbers of the two lists meet");
_Static_assert(SC_STYLE_PROG_FIRST + SC_BAND_SPROG_COUNT <= INT16_MAX, "songs hold a number in 16 bits");

static const sc_band_sprog *row_of(int prog)
{
    return prog >= SC_STYLE_PROG_FIRST && prog < SC_STYLE_PROG_FIRST + SC_BAND_SPROG_COUNT
         ? &sc_band_sprogs[prog - SC_STYLE_PROG_FIRST] : NULL;
}

static bool lists(const sc_band_sprog *p, int feel)
{
    for (int i = 0; i < p->feel_count; ++i)
        if (p->feels[i] == feel)
            return true;
    return false;
}

int sc_style_prog_count(int style)
{
    return style >= 0 && style < SC_BAND_STYLE_COUNT ? sc_band_sprog_sets[style].count : 0;
}

int sc_style_prog_at(int style, int index)
{
    return index >= 0 && index < sc_style_prog_count(style)
         ? SC_STYLE_PROG_FIRST + sc_band_sprog_sets[style].first + index : -1;
}

int sc_style_prog_find(const char *id)
{
    for (int i = 0; id && i < SC_BAND_SPROG_COUNT; ++i)
        if (!strcmp(id, sc_band_sprogs[i].id))
            return SC_STYLE_PROG_FIRST + i;
    return -1;
}

bool sc_style_prog_info(int prog, sc_style_prog *out)
{
    const sc_band_sprog *p = row_of(prog);
    if (!p || !out)
        return false;
    memset(out, 0, sizeof *out);
    out->id = p->id;
    out->name = p->name;
    out->style = p->style;
    out->tempo_bpm = p->tempo_bpm;
    out->key_root = p->key_root;
    out->key_mode = p->key_mode;
    out->bars = p->bars;
    out->chord_count = p->chord_count;
    out->feel_count = p->feel_count;
    memcpy(out->feels, p->feels, sizeof out->feels);
    out->start = p->start != 0;
    return true;
}

int sc_style_prog_opening(int style, int feel)
{
    int start = -1, first = -1;
    for (int i = 0; i < sc_style_prog_count(style); ++i) {
        const int prog = sc_style_prog_at(style, i);
        const sc_band_sprog *p = row_of(prog);
        if (p->start)
            start = prog;
        if (first < 0 && lists(p, feel))
            first = prog;
    }
    return first < 0 || (start >= 0 && lists(row_of(start), feel)) ? start : first;
}

int sc_style_prog_tempo(int prog, int feel, bool next)
{
    const sc_band_sprog *p = row_of(prog);
    int bpm[3];
    if (!p)
        return 0;
    return !sc_style_feel_tempo(p->style, feel, next, bpm) || (p->tempo_bpm >= bpm[0] && p->tempo_bpm <= bpm[2])
         ? p->tempo_bpm : bpm[1];
}

bool sc_song_apply_style_prog(sc_song *song, int prog, bool key_and_tempo)
{
    const sc_band_sprog *p = row_of(prog);
    if (!song || !p)
        return false;
    memset(song->chords, 0, sizeof song->chords);
    memcpy(song->chords, &sc_band_sprog_chords[p->chord_offset], p->chord_count * sizeof song->chords[0]);
    song->chord_count = p->chord_count;
    song->key_mode = p->key_mode;
    if (key_and_tempo) {
        song->key_root = p->key_root;
        song->tempo_bpm = (float)p->tempo_bpm;
    }
    sc_song_compile(song);
    return true;
}
