/* Song helpers: demo song, exact loop timing, chord tones, version. */
#include "sc_internal.h"

#include <string.h>

#define BPM_MIN 20.0
#define BPM_MAX 400.0

double sc__song_bpm(const sc_song *s)
{
    double bpm = (double)s->tempo_bpm;
    if (!(bpm >= BPM_MIN)) bpm = BPM_MIN; /* also catches NaN */
    if (bpm > BPM_MAX)     bpm = BPM_MAX;
    return bpm;
}

int sc__song_chord_count(const sc_song *s)
{
    return s->chord_count > SC_MAX_CHORDS ? SC_MAX_CHORDS : (int)s->chord_count;
}

int64_t sc__song_total_ticks(const sc_song *s)
{
    int64_t total = 0;
    int n = sc__song_chord_count(s);
    for (int i = 0; i < n; ++i)
        total += (int64_t)s->chords[i].length_16ths * SC_TICKS_PER_16;
    return total > 0 ? total : (int64_t)SC_PPQ * 4;
}

int64_t sc__tick_frames(const sc_song *s, uint32_t sr, int64_t tick)
{
    double frames_per_tick = (60.0 * (double)sr) / (sc__song_bpm(s) * (double)SC_PPQ);
    double f = (double)tick * frames_per_tick;
    double r = f >= 0.0 ? f + 0.5 : f - 0.5;
    return (int64_t)r; /* truncation after the half offset: round half away from 0 */
}

uint64_t sc_song_loop_frames(const sc_song *song, uint32_t sample_rate)
{
    if (!song || sample_rate == 0)
        return 0;
    return (uint64_t)sc__tick_frames(song, sample_rate, sc__song_total_ticks(song));
}

int sc_chord_tones(const sc_chord *c, uint8_t out[SC_MAX_CHORD_NOTES])
{
    int n = 0;
    out[n++] = 0;
    switch (c->quality) {
    case SC_Q_MINOR: out[n++] = 3; out[n++] = 7; break;
    case SC_Q_SUS4:  out[n++] = 5; out[n++] = 7; break;
    case SC_Q_DIM:   out[n++] = 3; out[n++] = 6; break;
    case SC_Q_MAJOR:
    default:         out[n++] = 4; out[n++] = 7; break;
    }
    switch (c->extension) {
    case SC_EXT_7:
        /* Chord-symbol convention: dominant 7 on major and sus4, minor 7 on minor,
         * diminished 7 on diminished. */
        out[n++] = c->quality == SC_Q_DIM ? 9 : 10;
        break;
    case SC_EXT_ADD9:
        out[n++] = 2;
        break;
    default:
        break;
    }
    return n;
}

const char *sc_version(void)
{
    return SC_VERSION_STRING;
}

void sc__default_patch(sc_patch *p, uint8_t part)
{
    memset(p, 0, sizeof *p);
    p->engine = SC_ENGINE_CHIP;
    p->character = SC_CHAR_NATIVE;
    p->macros[SC_MACRO_TONE] = part == SC_PART_ARP ? 0.1f : 0.3f;
    p->macros[SC_MACRO_SHAPE] = part == SC_PART_ARP ? 0.55f : 0.25f;
    p->macros[SC_MACRO_MOTION] = part == SC_PART_CHORDS ? 0.3f : 0.0f;
    p->macros[SC_MACRO_SPACE] = 0.0f;
}

static void demo_chord(sc_chord *c, uint8_t root, uint8_t q, uint8_t ext)
{
    memset(c, 0, sizeof *c);
    c->root = root;
    c->quality = q;
    c->extension = ext;
    c->push = SC_PUSH_NONE;
    c->top_tone = -1;
    c->top_octave = 4;
    c->length_16ths = 16;
}

static void demo_feel(sc_feel *f, uint8_t length_pct)
{
    memset(f, 0, sizeof *f);
    f->accent_depth = 50;
    f->balance = 50;
    f->length_pct = length_pct;
    f->busy = 50;
}

void sc_song_demo(sc_song *song)
{
    memset(song, 0, sizeof *song);
    song->tempo_bpm = 112.0f;
    song->swing_pct = 50;
    song->swing_grid = 16;
    song->key_root = 0;
    song->seed = 0x5eedu;
    song->chord_count = 4;
    demo_chord(&song->chords[0], 9, SC_Q_MINOR, SC_EXT_NONE); /* vi */
    demo_chord(&song->chords[1], 5, SC_Q_MAJOR, SC_EXT_ADD9); /* IV add9 */
    demo_chord(&song->chords[2], 0, SC_Q_MAJOR, SC_EXT_NONE); /* I */
    demo_chord(&song->chords[3], 7, SC_Q_MAJOR, SC_EXT_7);    /* V7 */

    for (int p = 0; p < SC_MAX_PARTS; ++p) {
        sc_part *part = &song->parts[p];
        sc__default_patch(&part->patch, (uint8_t)p);
        part->level = 0.0f;
        part->muted = 1;
    }
    song->parts[SC_PART_CHORDS].level = 0.16f;
    song->parts[SC_PART_CHORDS].muted = 0;
    demo_feel(&song->parts[SC_PART_CHORDS].feel, 95);

    song->parts[SC_PART_BASS].level = 0.55f;
    song->parts[SC_PART_BASS].muted = 0;
    song->parts[SC_PART_BASS].patch.macros[SC_MACRO_SHAPE] = 0.1f;
    demo_feel(&song->parts[SC_PART_BASS].feel, 85);

    song->parts[SC_PART_ARP].level = 0.14f;
    song->parts[SC_PART_ARP].muted = 0;
    song->parts[SC_PART_ARP].patch.macros[SC_MACRO_MOTION] = 0.2f;
    demo_feel(&song->parts[SC_PART_ARP].feel, 60);

    demo_feel(&song->parts[SC_PART_LEAD].feel, 100);
}
