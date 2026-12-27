/* Song helpers: demo song, exact loop timing, version. */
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
    if (total > (int64_t)SC_MAX_LOOP_BARS * SC_TICKS_PER_BAR)
        total = (int64_t)SC_MAX_LOOP_BARS * SC_TICKS_PER_BAR;
    return total > 0 ? total : (int64_t)SC_PPQ * 4;
}

int64_t sc__tick_at(const sc_song *s, uint32_t sr, int64_t rel)
{
    int64_t tick = (int64_t)(((double)rel * (sc__song_bpm(s) * (double)SC_PPQ)) /
                             (60.0 * (double)sr));
    while (tick > 0 && sc__tick_frames(s, sr, tick) > rel)
        --tick;
    while (sc__tick_frames(s, sr, tick + 1) <= rel)
        ++tick;
    return tick;
}

int sc__chord_windows(const sc_song *s, int64_t start[SC_MAX_CHORDS],
                      int64_t len[SC_MAX_CHORDS])
{
    int n = sc__song_chord_count(s);
    if (n == 0)
        return 0;
    int64_t total = sc__song_total_ticks(s);
    int64_t t = 0, prev_len = 0;
    int first = -1, prev = -1;
    /* Nominal slots, cut at the loop end. A slot sounds if it has a length and starts
     * before the loop end; the others keep a window of length 0. */
    for (int i = 0; i < n; ++i) {
        int64_t l = (int64_t)s->chords[i].length_16ths * SC_TICKS_PER_16;
        if (l > total - t) l = total - t;
        start[i] = t % total;
        len[i] = l;
        t += l;
        if (l > 0) {
            if (first < 0) first = i;
            prev_len = l; /* ends as the last sounding slot: the one before the first */
        }
    }
    if (first < 0)
        return n;
    /* Pushes: the longest note value no longer than the stated push that leaves the
     * previous sounding slot at least one 16th. */
    for (int i = first; i < n; ++i) {
        if (len[i] == 0)
            continue;
        int64_t push = sc_push_ticks(s->chords[i].push);
        while (push > prev_len - SC_TICKS_PER_16)
            push = push > SC_TICKS_PER_16 ? push / 2 : 0;
        prev_len = len[i];
        start[i] = (start[i] - push + total) % total;
    }
    /* Each window ends where the next sounding one starts. */
    for (int i = first; i < n; ++i) {
        if (len[i] == 0)
            continue;
        if (prev >= 0)
            len[prev] = (start[i] - start[prev] + total) % total;
        prev = i;
    }
    len[prev] = (start[first] - start[prev] + total) % total;
    if (len[prev] == 0) /* a single sounding slot takes the whole loop */
        len[prev] = total;
    return n;
}

/* Chords, lengths and pushes of two runs of chords. */
static bool same_part(const sc_chord *a, const sc_section *x, const sc_section *y)
{
    if (x->chords != y->chords)
        return false;
    for (int i = 0; i < x->chords; ++i) {
        const sc_chord *p = &a[x->chord + i], *q = &a[y->chord + i];
        if (memcmp(p->h, q->h, sizeof p->h) != 0 || p->push != q->push || p->length_16ths != q->length_16ths)
            return false;
    }
    return true;
}

int sc_chord_sections(const sc_chord *chords, int count, sc_section out[SC_MAX_SECTIONS], sc_form_why *why)
{
    sc_section s[SC_MAX_SECTIONS];
    sc_form_why w = SC_FORM_OK;
    int n = 0, at = 0;
    count = count < 0 ? 0 : count > SC_MAX_CHORDS ? SC_MAX_CHORDS : count;
    for (int i = 0; i < count; ++i) {
        const int letter = chords[i].section;
        if (letter) {
            const sc_form_why bad = letter > SC_SECTION_LETTERS ? SC_FORM_LETTER : !n && i ? SC_FORM_FIRST
                                  : at % 16 ? SC_FORM_OFF_BAR : SC_FORM_OK;
            if (w == SC_FORM_OK)
                w = bad;
            if (n < SC_MAX_SECTIONS) {
                memset(&s[n], 0, sizeof s[n]);
                s[n].letter = (uint8_t)letter;
                s[n].chord = (uint8_t)i;
                s[n].bar = (uint8_t)(at / 16 > SC_MAX_LOOP_BARS ? SC_MAX_LOOP_BARS : at / 16);
            }
            ++n;
        }
        at += chords[i].length_16ths;
    }
    if (!n)
        w = SC_FORM_NONE;
    else if (w == SC_FORM_OK && (n < 2 || n > SC_MAX_SECTIONS))
        w = SC_FORM_COUNT;
    else if (w == SC_FORM_OK && (at % 16 || at > SC_MAX_LOOP_BARS * 16))
        w = SC_FORM_LOOP;
    for (int k = 0; k < n && w == SC_FORM_OK; ++k) {
        const int last = k + 1 == n;
        s[k].chords = (uint8_t)((last ? count : s[k + 1].chord) - s[k].chord);
        s[k].bars = (uint8_t)((last ? at / 16 : s[k + 1].bar) - s[k].bar);
        if (s[k].bars < SC_SECTION_MIN_BARS)
            w = SC_FORM_SHORT;
        int first = -1;
        s[k].statement = 1;
        for (int j = k - 1; j >= 0; --j)
            if (s[j].letter == s[k].letter) {
                ++s[k].statement;
                first = j;
            }
        s[k].varied = first >= 0 && !same_part(chords, &s[first], &s[k]);
    }
    if (why)
        *why = w;
    if (w != SC_FORM_OK)
        return 0;
    if (out)
        memcpy(out, s, (size_t)n * sizeof s[0]);
    return n;
}

int sc_song_sections(const sc_song *song, sc_section out[SC_MAX_SECTIONS], sc_form_why *why)
{
    return sc_chord_sections(song->chords, song->chord_count, out, why);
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

const char *sc_version(void)
{
    return SC_VERSION_STRING;
}

void sc__default_patch(sc_patch *p, uint8_t role)
{
    memset(p, 0, sizeof *p);
    p->engine = SC_ENGINE_CHIP;
    p->character = SC_CHAR_NATIVE;
    p->macros[SC_MACRO_TONE] = role == SC_SEAT_ARP ? 0.1f : 0.3f;
    p->macros[SC_MACRO_SHAPE] = role == SC_SEAT_ARP ? 0.55f : 0.25f;
    p->macros[SC_MACRO_MOTION] = (role == SC_SEAT_CHORDS || role == SC_SEAT_SECTION) ? 0.3f
                                                                                    : 0.0f;
    p->macros[SC_MACRO_SPACE] = 0.0f;
}

uint8_t sc__default_role(uint8_t seat)
{
    static const uint8_t ROLE[SC_MAX_SEATS] = {
        SC_SEAT_CHORDS, SC_SEAT_BASS, SC_SEAT_ARP, SC_SEAT_LEAD,
        SC_SEAT_SECTION, SC_SEAT_SECTION, SC_SEAT_LEAD, SC_SEAT_DRUMS
    };
    return seat < SC_MAX_SEATS ? ROLE[seat] : (uint8_t)SC_SEAT_CHORDS;
}

void sc_seat_default(sc_seat *seat, uint8_t role)
{
    memset(seat, 0, sizeof *seat);
    if (role >= SC_SEAT_ROLE_COUNT)
        role = SC_SEAT_CHORDS;
    sc__default_patch(&seat->patch, role);
    seat->role = role;
    seat->enabled = 1;
    seat->print = role != SC_SEAT_DRUMS;
    seat->level = 0.0f;
    seat->take_seed = 0x5eed0000u + role;
    seat->player = 0xFFu;
}

void sc_song_set_engine(sc_song *song, uint8_t engine)
{
    if (!song || engine >= SC_ENGINE_COUNT)
        return;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        song->seats[i].patch.engine = engine;
}

const char *sc_engine_label(uint8_t engine)
{
    static const char *const label[SC_ENGINE_COUNT] = {
        [SC_ENGINE_CHIP] = "8-BIT",
        [SC_ENGINE_FM] = "16-BIT FM",
        [SC_ENGINE_WAVE] = "WAVETABLE",
        [SC_ENGINE_SID] = "6581 SYNTH",
        [SC_ENGINE_QUAD] = "4-BIT WAVE",
        [SC_ENGINE_SAMPLER] = "16-BIT SAMPLER",
        [SC_ENGINE_DISC] = "32-BIT DISC",
        [SC_ENGINE_OPL]  = "2-OP FM",
        [SC_ENGINE_CART] = "64-BIT CART"
    };
    return engine < SC_ENGINE_COUNT ? label[engine] : NULL;
}

uint8_t sc_seat_voice_role(const sc_seat *seat)
{
    const uint8_t role = seat->role < SC_SEAT_ROLE_COUNT ? seat->role : (uint8_t)SC_SEAT_CHORDS;
    const uint8_t v = seat->patch.voice;
    if (role != SC_SEAT_DRUMS && SC_VOICE_IS_INSTRUMENT(v))
        return sc__voice_home(seat->patch.engine, v);
    if (role == SC_SEAT_DRUMS || v == 0 || v > SC_SEAT_ROLE_COUNT || v - 1 == SC_SEAT_DRUMS)
        return role;
    return (uint8_t)(v - 1);
}

bool sc_seat_set_voice(sc_seat *seat, uint8_t voice)
{
    if (seat && (voice >= SC_VOICE_BANK || (seat->role == SC_SEAT_DRUMS && voice == 0)))
        return sc__seat_set_bank(seat, voice);
    if (!seat || seat->role == SC_SEAT_DRUMS || voice > SC_SEAT_ROLE_COUNT ||
        voice == SC_SEAT_DRUMS + 1)
        return false;
    sc_patch home;
    seat->patch.voice = voice;
    const uint8_t role = sc_seat_voice_role(seat);
    sc__default_patch(&home, role);
    if (role == SC_SEAT_LEAD)
        home.macros[SC_MACRO_TONE] = 0.5f; /* the square, clear of the chords' narrow pulse */
    if (role == SC_SEAT_SECTION)
        home.macros[SC_MACRO_SHAPE] = 0.1f; /* falls off slowly, to lie under the rest */
    memcpy(seat->patch.macros, home.macros, sizeof home.macros);
    return true;
}

const char *sc_voice_label(uint8_t engine, uint8_t role)
{
    static const char *const label[SC_ENGINE_COUNT][SC_SEAT_ROLE_COUNT] = {
        [SC_ENGINE_CHIP] = { "PULSE CHORDS", "TRI BASS", "THIN PLUCK", "SQUARE LEAD", "PULSE PAD",
                             "NOISE KIT" },
        [SC_ENGINE_FM] = { "TINE PIANO", "ROUND BASS", "GLASS PLUCK", "FM LEAD", "SOFT STRINGS",
                           "FM KIT" },
        [SC_ENGINE_WAVE] = { "SUPERSAW", "GROWL BASS", "PLUCK", "SOLO LEAD", "GLASS PAD",
                             "PUNCH KIT" },
        [SC_ENGINE_SID] = { "PULSE KEYS", "FILTER BASS", "SNAP PLUCK", "PULSE LEAD", "PWM STRINGS",
                            "SNAP KIT" },
        [SC_ENGINE_QUAD] = { "STEP KEYS", "BITE BASS", "NEEDLE PLUCK", "QUARTER LEAD", "HOLLOW PAD",
                             "REGISTER KIT" },
        [SC_ENGINE_SAMPLER] = { "GRAND PIANO", "FINGER BASS", "KALIMBA", "OBOE", "STRINGS",
                                "STUDIO KIT" },
        [SC_ENGINE_DISC] = { "TINE+PIANO", "BIG BASS", "HARP+VIBES", "FLUTE+CHOIR", "STRINGS+PAD",
                             "HALL KIT" },
        [SC_ENGINE_OPL] = { "WIRE PIANO", "BUZZ BASS", "TIN PLUCK", "NASAL LEAD", "TWIN SAWS",
                            "CARD KIT" },
        [SC_ENGINE_CART] = { "DIM PIANO", "SOFT BASS", "WOOD PLUCK", "CLAY FLUTE", "FOG STRINGS",
                             "CAVE KIT" }
    };
    return engine < SC_ENGINE_COUNT && role < SC_SEAT_ROLE_COUNT ? label[engine][role] : NULL;
}

int sc_song_find_seat(const sc_song *s, uint8_t role)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (s->seats[i].enabled && s->seats[i].role == role)
            return i;
    return -1;
}

int sc_song_melody_seat(const sc_song *s)
{
    const sc_seat *own = &s->seats[SC_SEAT_LEAD];
    int seat = own->enabled && own->role == SC_SEAT_LEAD ? (int)SC_SEAT_LEAD : sc_song_find_seat(s, SC_SEAT_LEAD);
    if (seat >= 0)
        return seat;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (!s->seats[i].enabled)
            return -1;
    seat = sc_song_find_seat(s, SC_SEAT_CHORDS);
    return seat >= 0 ? seat : (int)SC_SEAT_LEAD;
}

bool sc_song_bass_playing(const sc_song *s)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        const sc_seat *st = &s->seats[i];
        if (st->enabled && !st->muted && st->role == SC_SEAT_BASS && st->level > 0.0f)
            return true;
    }
    return false;
}

int sc_seat_richness(const sc_song *s, int seat)
{
    if (seat < 0 || seat >= SC_MAX_SEATS)
        return 0;
    int r = s->seats[seat].richness;
    if (r == SC_RICHNESS_FOLLOW) {
        int c = sc_song_find_seat(s, SC_SEAT_CHORDS);
        r = c >= 0 ? s->seats[c].richness : 0;
    }
    if (r >= SC_RICHNESS_LEVELS)
        r = 0;
    return r;
}

void sc_song_for_print(sc_song *dst, const sc_song *src)
{
    if (dst != src)
        *dst = *src;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (!dst->seats[i].print)
            dst->seats[i].enabled = 0;
}

/* The demo in the slot format: bytes from the migration of the old four-chord demo
 * (spec 12), so it sounds exactly as before. */
static void demo_chord(sc_chord *c, uint8_t b0, uint8_t b1, uint8_t b2, uint8_t b3)
{
    memset(c, 0, sizeof *c);
    c->h[0] = b0;
    c->h[1] = b1;
    c->h[2] = b2;
    c->h[3] = b3;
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
    song->key_mode = SC_MODE_MAJOR;
    song->seed = 0x5eedu;
    song->chord_count = 4;
    demo_chord(&song->chords[0], 0x05, 0x00, 0x00, 0x00); /* vi */
    demo_chord(&song->chords[1], 0x03, 0x00, 0x01, 0x00); /* IV add9 */
    demo_chord(&song->chords[2], 0x00, 0x00, 0x00, 0x00); /* I */
    demo_chord(&song->chords[3], 0x44, 0x00, 0x00, 0x00); /* V7 */

    /* Seats 0..3 are the old fixed parts (chords, bass, arp, lead) with their old
     * sounds; the platform layer and the tests index the demo's seats by these role
     * values. Seats 4..7 are present but disabled. */
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        sc_seat *seat = &song->seats[p];
        sc_seat_default(seat, sc__default_role((uint8_t)p));
        seat->take_seed = 0x5eed0000u + (uint32_t)p;
        seat->muted = 1;
        seat->enabled = p < 4;
    }
    song->seats[SC_SEAT_CHORDS].level = 0.16f;
    song->seats[SC_SEAT_CHORDS].muted = 0;
    demo_feel(&song->seats[SC_SEAT_CHORDS].feel, 95);

    song->seats[SC_SEAT_BASS].level = 0.55f;
    song->seats[SC_SEAT_BASS].muted = 0;
    song->seats[SC_SEAT_BASS].patch.macros[SC_MACRO_SHAPE] = 0.1f;
    demo_feel(&song->seats[SC_SEAT_BASS].feel, 85);

    song->seats[SC_SEAT_ARP].level = 0.14f;
    song->seats[SC_SEAT_ARP].muted = 0;
    song->seats[SC_SEAT_ARP].patch.macros[SC_MACRO_MOTION] = 0.2f;
    demo_feel(&song->seats[SC_SEAT_ARP].feel, 60);

    demo_feel(&song->seats[SC_SEAT_LEAD].feel, 100);
    /* Richness 0 on every seat for now: the demo keeps its sound (spec 9.4). */

    sc_song_compile(song);
}
