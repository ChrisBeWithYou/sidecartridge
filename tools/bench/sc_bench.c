/* The kitchen-sink benchmark. See sc_bench.h. */
#include "sc_bench.h"
#include "sc_internal.h" /* the probe, and nothing else of it */

#include <stdlib.h>
#include <string.h>

#define BENCH_TEMPO   180.0f
#define BENCH_TIER    2      /* full */
/* Loud enough that the limiter holds the side back all the time. The middle gets no hotter from here on: the
 * tape at its most bends it down to about the ceiling, whatever comes in. */
#define BENCH_LEVEL   1.0f
#define HELD_NOTES    24     /* live notes held on top of the band */

/* A chord is pressed so late that it only just lands at once: the most notes to make over again. */
#define PRESS_LATE_MS 80u  /* under a quarter of a beat at BENCH_TEMPO */

static const char *const k_names[SC_BENCH_VARIANTS] = { "8-bit", "16-bit FM", "wavetable", "6581",
                                                      "4-bit wave", "sampler", "disc", "2-op FM", "cart", "mixed", "8-bit hw", "FM hw",
                                                      "6581 hw", "4-bit hw", "2-op hw", "8-bit +ch", "FM +ch",
                                                      "wave +ch", "6581 +ch", "4-bit +ch", "smplr +ch",
                                                      "disc +ch", "2-op +ch", "cart +ch", "mixed +ch" };

const char *sc_bench_name(sc_bench_variant v)
{
    return (unsigned)v < SC_BENCH_VARIANTS ? k_names[v] : NULL;
}

_Static_assert(SC_PART_COUNT == SC_BENCH_PARTS, "a part of the probe has no place in sc_bench_block");

const char *sc_bench_part_name(int part)
{
    static const char *const names[SC_BENCH_PARTS] = {
        [SC_PART_COMMANDS] = "commands", [SC_PART_PLAN] = "plan", [SC_PART_NOTES] = "notes",
        [SC_PART_EVENTS] = "events", [SC_PART_STARTS] = "starts", [SC_PART_VOICES] = "voices",
        [SC_PART_CHARACTER] = "character", [SC_PART_TONE] = "tone", [SC_PART_ENSEMBLE] = "ensemble",
        [SC_PART_SHAPE] = "shape", [SC_PART_ECHO] = "echo", [SC_PART_MIX] = "mix", [SC_PART_ROOM] = "room",
        [SC_PART_MEDIUM] = "tape+vinyl", [SC_PART_MASTER] = "master", [SC_PART_STATS] = "stats"
    };
    return part >= 0 && part < SC_BENCH_PARTS ? names[part] : NULL;
}

/* Who sits where: the usual six and a second chords and section player. */
static const uint8_t k_roles[SC_MAX_SEATS] = {
    SC_SEAT_CHORDS, SC_SEAT_BASS, SC_SEAT_ARP, SC_SEAT_LEAD,
    SC_SEAT_SECTION, SC_SEAT_DRUMS, SC_SEAT_CHORDS, SC_SEAT_SECTION
};

/* The most expensive sounds of each engine by seat (sc_patch.voice, 0 = the role's own), found by
 * trying every sound on every seat. When a costlier one comes in, seat it here. A sampled kit is on the
 * 8-bit engine, whose one-bit way is the dearest of them; on the others it is cheaper than their own. */
static const uint8_t k_sounds[SC_ENGINE_COUNT][SC_MAX_SEATS] = {
    [SC_ENGINE_CHIP] = { SC_VOICE_FLUTE, SC_VOICE_KICK_BASS, SC_VOICE_TIN_BUZZ, SC_VOICE_WHISTLE,
                         SC_VOICE_FLUTE, SC_VOICE_KIT + SC_KIT_REAL, SC_VOICE_WHISTLE,
                         1 + SC_SEAT_BASS },
    [SC_ENGINE_FM]   = { SC_VOICE_STRINGS, 0, SC_VOICE_SUB, SC_VOICE_WHISTLE,
                         0, 0, SC_VOICE_SYNTH_BASS, SC_VOICE_STRINGS },
    [SC_ENGINE_WAVE] = { SC_VOICE_WIDE_STACK, SC_VOICE_STRINGS, 1 + SC_SEAT_CHORDS, 1 + SC_SEAT_CHORDS,
                         SC_VOICE_STRINGS, 0, SC_VOICE_STRINGS, 1 + SC_SEAT_CHORDS },
    [SC_ENGINE_SID]  = { SC_VOICE_HIT_BASS, SC_VOICE_PWM_PAD, SC_VOICE_PWM_PAD, SC_VOICE_SQUEEZE,
                         SC_VOICE_PWM_PAD, SC_VOICE_KIT + SC_KIT_MACHINE, SC_VOICE_HIT_BASS, SC_VOICE_SWEEP_LEAD },
    [SC_ENGINE_QUAD] = { 1 + SC_SEAT_SECTION, SC_VOICE_CHOIR, SC_VOICE_TUNED_STATIC, SC_VOICE_PAD,
                         SC_VOICE_STAIR_BASS, 0, SC_VOICE_TUNED_STATIC, SC_VOICE_VOX_LEAD },
    [SC_ENGINE_SAMPLER] = { SC_VOICE_FIDDLE, SC_VOICE_FIDDLE, SC_VOICE_WHISTLE, SC_VOICE_WHISTLE,
                            SC_VOICE_CHOIR, 0, SC_VOICE_WHISTLE, SC_VOICE_CHOIR },
    [SC_ENGINE_DISC] = { SC_VOICE_SWEEP_PAD, SC_VOICE_CHOIR, SC_VOICE_WHISTLE, SC_VOICE_WHISTLE,
                         SC_VOICE_CHOIR, 0, SC_VOICE_WHISTLE, SC_VOICE_CHOIR },
    [SC_ENGINE_OPL] = { SC_VOICE_STRINGS, SC_VOICE_GROWL_BASS, SC_VOICE_ORGAN, SC_VOICE_PIPE_ORGAN,
                        SC_VOICE_STRINGS, 0, SC_VOICE_ORGAN, SC_VOICE_PIPE_ORGAN },
    [SC_ENGINE_CART] = { SC_VOICE_SWEEP_PAD, SC_VOICE_PAD, SC_VOICE_OCTAVE, SC_VOICE_PIPE_ORGAN,
                         SC_VOICE_PAD, 0, SC_VOICE_GLASS_KEYS, SC_VOICE_SWEEP_PAD }
};

/* Not here: the effect sounds (sc_fx_id), since no seat of a song can hold one. The riser and the fall cost
 * a little more per voice than what is seated above on the 8-bit and the FM engine. */

/* The style and feel whose chords have the most notes per bar at the full tier, counted over all of them: the
 * chords are what the benchmark takes from it, the other parts are set below. */
#define BENCH_STYLE "disco"
#define BENCH_FEEL  "slow"
/* A drummer with a clap and a percussionist who fill every 16th, with rolls on most of them
 * (tools/bandgen/samples.json). */
#define BENCH_GROOVE "sample_crowd_roll"
/* A bass that glides into every 16th, from the same file. */
#define BENCH_BASS   "sample_glide_crowd"

/* The chords pattern that strikes the whole chord most often: what the second part plays. */
#define BENCH_SECOND "disco_scratch_16"

static uint8_t busy_comp(void)
{
    int k = 1;
    const char *id;
    while ((id = sc_pattern_id(SC_SEAT_CHORDS, (uint8_t)k)) != NULL && strcmp(id, BENCH_SECOND))
        ++k;
    return id ? (uint8_t)k : 1;
}

/* The engine of a variant that has one for everybody. */
static int engine_of(sc_bench_variant v)
{
    switch (v) {
    case SC_BENCH_CHIP_HW: return SC_ENGINE_CHIP;
    case SC_BENCH_FM_HW:   return SC_ENGINE_FM;
    case SC_BENCH_SID_HW:  return SC_ENGINE_SID;
    case SC_BENCH_QUAD_HW: return SC_ENGINE_QUAD;
    case SC_BENCH_OPL_HW:  return SC_ENGINE_OPL;
    default:               return (int)v;
    }
}

static int busy_style(int *feel)
{
    int style = 0;
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(sc_style_id(i), BENCH_STYLE))
            style = i;
    *feel = 0;
    for (int f = 0; f < sc_style_feel_count(style); ++f)
        if (!strcmp(sc_style_feel_id(style, f), BENCH_FEEL))
            *feel = f;
    return style;
}

/* The part whose chords one voice runs through (sc_arp.h). A step costs a voice a new pitch, up to 120 times a
 * second; the live notes fill the pool, so the voices this part saves are not missed. */
static uint8_t arp_part(void)
{
    for (int k = 1; k < 255; ++k) {
        const char *id = sc_pattern_id(SC_SEAT_CHORDS, (uint8_t)k);
        if (id && !strcmp(id, "arp_chord"))
            return (uint8_t)k;
    }
    return 0;
}

void sc_bench_song(sc_song *song, sc_bench_variant v)
{
    int feel;
    const int style = busy_style(&feel);
    v = (sc_bench_variant)(v % SC_BENCH_HOLD);
    sc_song_demo(song);
    sc_song_apply_style(song, style, feel, BENCH_TIER, false);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat *st = &song->seats[i];
        if (!sc_song_seat_player(song, i, k_roles[i], style, BENCH_TIER))
            sc_seat_default(st, k_roles[i]);
        if (st->role == SC_SEAT_ARP) /* a second chords part instead of an arp */
            st->feel.pattern = busy_comp();
        if (st->role == SC_SEAT_SECTION) /* holds a note through the whole loop too */
            st->feel.pattern = 2;
        if (st->role != SC_SEAT_DRUMS) { /* late, in every bar by another amount */
            st->feel.drag_lo_ms = 0;
            st->feel.drag_hi_ms = 60;
        }
        st->enabled = 1;
        st->muted = 0;
        st->print = 1;
        st->voice_cap = 0;
        st->richness = 4;
        if (st->level < BENCH_LEVEL)
            st->level = BENCH_LEVEL;
        st->patch.engine = (uint8_t)(v == SC_BENCH_MIXED ? i % SC_ENGINE_COUNT : engine_of(v));
        const char *part = st->role == SC_SEAT_DRUMS ? BENCH_GROOVE : st->role == SC_SEAT_BASS ? BENCH_BASS : NULL;
        for (int k = 1; k < 255 && part; ++k) {
            const char *id = sc_pattern_id(st->role, (uint8_t)k);
            if (id && !strcmp(id, part))
                st->feel.pattern = (uint8_t)k;
        }
        (void)sc_seat_set_voice(st, k_sounds[st->patch.engine][i]);
        st->feel.arp_rate = SC_ARP_RATE_MAX;
        if (i == 6) /* the second chords player */
            st->feel.pattern = arp_part();
        /* Every effect, on every seat, as far up as it goes. Add new ones here. */
        st->echo = 100;
        st->patch.ensemble = 100;
        st->tone = 100;
        st->sweep = 1; /* moving: the settings are worked out all the time */
        st->room = 100;
        st->pan = (int8_t)(i % 2 ? 50 : -50);
        st->spread = 100;
        st->pump = 100;
        st->swell_from = 60;
        st->swell_beats = 1; /* a new span to work out on every beat */
        st->swell_curve = SC_SWELL_LATE;
    }
    song->width = 100;
    song->tape = song->vinyl = 100;
    /* Hardware mode takes out the room, the ensemble, the filter, the spread and all repeats but one, and
     * puts a converter in every voice and a board behind every seat. So far that is the cheaper way on every
     * chip; it has variants of its own so that this is seen and not assumed. */
    song->hardware = v >= SC_BENCH_CHIP_HW;
    song->own_fills = 1; /* the groove's have as many hits as a fill may */
    song->tempo_bpm = BENCH_TEMPO;
    /* The longest loop with as many chords as a song holds: the same ones over and over, a bar each. */
    for (int i = song->chord_count; i < SC_MAX_CHORDS; ++i)
        song->chords[i] = song->chords[i % song->chord_count];
    for (int i = 0; i < SC_MAX_CHORDS; ++i)
        song->chords[i].length_16ths = 16;
    song->chord_count = SC_MAX_CHORDS;
    sc_song_compile(song);
}

static int cmp_double(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y ? 1 : 0;
}

static void post_note(sc_engine *e, int k, bool on)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = on ? SC_CMD_NOTE_ON : SC_CMD_NOTE_OFF;
    c.u.live.seat = (uint8_t)(k % SC_MAX_SEATS == 5 ? 3 : k % SC_MAX_SEATS); /* not the kit */
    c.u.live.pitch = (uint8_t)(40 + (k * 5) % 48);
    c.u.live.velocity = on ? 50000u : 0u;
    sc_engine_post(e, &c);
}

/* Another chord of the key every time, stated in full: four tones and two tensions. */
static void post_chord(sc_engine *e, const sc_song *song, uint32_t k, uint64_t pressed)
{
    sc_slot f;
    sc_cmd c;
    memset(&f, 0, sizeof f);
    memset(&c, 0, sizeof c);
    f.degree = (uint8_t)(k * 3u % 7u);
    f.seventh_auto = 1;
    f.tensions = SC_TEN_9 | SC_TEN_13;
    c.type = SC_CMD_HOLD_CHORD;
    sc_slot_pack(c.u.hold.h, &f);
    c.u.hold.key_root = song->key_root;
    c.u.hold.key_mode = song->key_mode;
    c.u.hold.late_ms = SC_LATE_MS;
    c.u.hold.pressed = (int64_t)pressed;
    sc_engine_post(e, &c);
}

static uint32_t play(const sc_bench_case *k, uint32_t rate, uint32_t block, double seconds, void *mem,
                     size_t mem_size, float *scratch, double *times, uint8_t *pressed, sc_bench_block *blocks,
                     bool split, size_t times_cap, double (*now_us)(void), double (*own_us)(void),
                     sc_bench_result *out)
{
    static sc_song song; /* large; one thread at a time */
    sc_config cfg;
    cfg.sample_rate = rate;
    cfg.max_block = block;
    if (!k || (unsigned)k->v >= SC_BENCH_VARIANTS || k->bars < 1 || k->bars > SC_MAX_CHORDS || k->seats < 1 ||
        k->seats > SC_MAX_SEATS || !mem || !scratch || !times || !now_us || !out || block == 0 ||
        mem_size < sc_engine_size(&cfg))
        return 0;
    const uint32_t warm = rate / block; /* one second */
    const uint32_t total = warm + (uint32_t)(seconds * (double)rate / (double)block);
    if ((size_t)(total - warm) > times_cap)
        return 0;
    sc_engine *e = sc_engine_init(mem, mem_size, &cfg);
    if (!e)
        return 0;

    sc_bench_song(&song, k->v);
    for (int i = k->seats; i < SC_MAX_SEATS; ++i)
        song.seats[i].enabled = 0;
    song.chord_count = (uint8_t)k->bars;
    sc_song_set_take(&song, k->take);
    sc_song_compile(&song);
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_SONG;
    c.u.song = &song;
    sc_engine_post(e, &c);
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_PLAY;
    sc_engine_post(e, &c);

    memset(out, 0, sizeof *out);
    out->name = k_names[k->v];
    out->rate = rate;
    out->block = block;
    out->budget_us = 1.0e6 * (double)block / (double)rate;
    out->engine_bytes = sc_engine_size(&cfg);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        out->seats = (uint8_t)(out->seats + (song.seats[i].enabled ? 1 : 0));

    const double beat = 60.0 * (double)rate / (double)BENCH_TEMPO;
    const uint64_t late = (uint64_t)rate * PRESS_LATE_MS / 1000u;
    uint32_t n = 0, chords = 0;
    int held = 0;
    sc_probe probe;
    memset(&probe, 0, sizeof probe);
    probe.now_us = now_us;
    if (split)
        e->probe = &probe;
    for (uint32_t b = 0; b < total; ++b) {
        /* A few live notes per block, so the command queue never fills; then every half second
         * one is let go and struck again, which keeps releases and stealing in the picture. */
        for (int i = 0; i < 4 && held < HELD_NOTES; ++i)
            post_note(e, held++, true);
        const bool strike = held == HELD_NOTES && b % (warm / 2 + 1) == 0;
        if (strike) {
            const int i = (int)(b / (warm / 2 + 1)) % HELD_NOTES;
            post_note(e, i, false);
            post_note(e, i, true);
        }
        const uint64_t at = (uint64_t)(beat * chords) + late;
        const bool press = k->v >= SC_BENCH_HOLD && (uint64_t)b * block >= at;
        if (press)
            post_chord(e, &song, chords++, at);
        const uint64_t order = e->pool.order;
        const uint32_t stolen = e->pool.stolen, serial = e->song_serial;
        const double own = own_us ? own_us() : 0.0;
        if (split) {
            memset(probe.us, 0, sizeof probe.us);
            probe.spans = probe.starts = probe.voice_spans = 0;
            probe.last = now_us();
        }
        const double t0 = now_us();
        sc_engine_render(e, scratch, block);
        const double us = now_us() - t0, had = own_us ? own_us() - own : 0.0;

        sc_stats st;
        sc_engine_stats(e, &st);
        if (b < warm)
            continue;
        if (pressed)
            pressed[n] = press ? 1u : 0u;
        if (blocks) {
            sc_bench_block *l = &blocks[n];
            l->own_us = (float)had;
            for (int i = 0; i < SC_BENCH_PARTS; ++i)
                l->us[i] = (float)probe.us[i];
            l->bar = st.bar;
            l->beat = st.beat;
            l->tick = st.tick_in_beat;
            l->starts = (uint16_t)probe.starts;
            l->stolen = (uint16_t)(e->pool.stolen - stolen);
            l->ends = (uint16_t)(e->pool.order - order - probe.starts); /* starts and ends count there */
            l->spans = (uint16_t)probe.spans;
            l->voice_spans = (uint16_t)probe.voice_spans;
            l->pressed = press;
            l->struck = strike;
            l->songs = (uint8_t)(e->song_serial - serial);
        }
        times[n++] = us;
        if (st.voices_active > out->voices_max) out->voices_max = st.voices_active;
        out->voices_stolen = st.voices_stolen;
        for (int ch = 0; ch < SC_CHANNELS; ++ch)
            if (st.peak[ch] > out->peak) out->peak = st.peak[ch];
    }
    out->blocks = n;
    return n;
}

uint32_t sc_bench_play(const sc_bench_case *k, uint32_t rate, uint32_t block, double seconds,
                       void *mem, size_t mem_size, float *scratch, double *times, uint8_t *pressed,
                       size_t times_cap, double (*now_us)(void), sc_bench_result *out)
{
    return play(k, rate, block, seconds, mem, mem_size, scratch, times, pressed, NULL, false,
                times_cap, now_us, NULL, out);
}

uint32_t sc_bench_look(const sc_bench_case *k, uint32_t rate, uint32_t block, double seconds, void *mem,
                       size_t mem_size, float *scratch, double *times, sc_bench_block *blocks,
                       bool split, size_t times_cap, double (*now_us)(void), double (*own_us)(void),
                       sc_bench_result *out)
{
    return play(k, rate, block, seconds, mem, mem_size, scratch, times, NULL, blocks, split && blocks,
                times_cap, now_us, own_us, out);
}

bool sc_bench_run(sc_bench_variant v, uint32_t rate, uint32_t block, double seconds,
                  void *mem, size_t mem_size, float *scratch, double *times, size_t times_cap,
                  double (*now_us)(void), sc_bench_result *out)
{
    const sc_bench_case k = { v, SC_MAX_CHORDS, SC_MAX_SEATS, 0 };
    const uint32_t n = sc_bench_play(&k, rate, block, seconds, mem, mem_size, scratch, times, NULL,
                                     times_cap, now_us, out);
    if (n == 0)
        return false;
    double sum = 0.0;
    for (uint32_t i = 0; i < n; ++i) {
        sum += times[i];
        if (times[i] > out->worst_us) out->worst_us = times[i];
        if (times[i] > out->budget_us) out->over++;
        if (times[i] > out->budget_us * 0.5) out->over_half++;
    }
    out->avg_us = sum / (double)n;
    qsort(times, n, sizeof times[0], cmp_double);
    out->p99_us = times[(size_t)((double)(n - 1) * 0.99)];
    return true;
}
