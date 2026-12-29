/* Prints into a callback (file prints, sessions, one-shots) and their file names. Runs on the
 * caller's thread with an engine of its own; the audio path is the live print's. */
#include "sc_internal.h"
#include "sc_arp.h"
#include "sc_chord_model.h"
#include "sc_fx.h"

#include <math.h>
#include <string.h>

#define BLOCK        256u
#define WARM_MS      4000   /* a wrapped start runs whole loops for at least this long */
#define SHOT_FADE_MS 10
#define NOTE_VELOCITY 52000u /* of single notes: what the application plays a melody at */
#define DRUM_SLICE_S 2u
#define SHOT_PEAK    0.6f   /* loudest sample of a one-shot set */
#define SHOT_CEILING 0.94f /* no channel past this, just under the limiter's */
#define SHOT_TRIAL   0.25f  /* seat level while measuring: far below the limiter */
#define SHOT_FAINT   0.0001f /* -80 dBFS: a sound by itself ends after its last sample above this, */
#define SHOT_REST_MS 20      /* and this much more */

/* Puts the engine at rest, whatever it was doing, and loads the song. */
static void load(sc_engine *e, const sc_song *song)
{
    sc_cmd c;
    while (sc_cmd_ring_pop(&e->cmds, &c)) {
    }
    e->pending = NULL;
    e->marker_pending = 0;
    sc__print_leave(e, SC_PRINT_OFF);
    sc__live_clear(e);
    e->playing = 0;
    e->gen.running = 0;
    sc__engine_cut(e);
    sc_gen_adopt_now(e, song);
    sc__engine_snap_gains(e);
}

void sc_song_set_take(sc_song *song, uint32_t take)
{
    if (!song)
        return;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        song->seats[i].take_seed ^= take * 0x9e3779b9u;
}

/* False in *go once the sink has had enough. */
static uint64_t print_one(sc_engine *e, const sc_song *song, const sc_print *p,
                          sc_print_sink sink, void *user, bool *go)
{
    float buf[2 * BLOCK];
    sc_print_plan plan;
    if (!sc_print_plan_make(song, p, e->sample_rate, &plan)) {
        *go = false;
        return 0;
    }
    int64_t preroll = 0, delivered = 0, warm = (int64_t)e->sample_rate * WARM_MS / 1000;
    int64_t rings = sc__room_span(song, 0xFFu, e->sample_rate);
    sc_echo_cfg echo;
    if (sc__echo_config(song, 0xFFu, e->sample_rate, &echo) && sc__echo_span(&echo) > rings)
        rings = sc__echo_span(&echo);
    warm += rings;
    if (p->start != SC_PRINT_START_CLEAN)
        while (preroll < warm)
            preroll += (int64_t)plan.loop_frames;

    load(e, song);
    sc__print_request(e, p, preroll);
    for (int64_t left = preroll; left > 0; left -= BLOCK)
        sc_engine_render(e, buf, left < (int64_t)BLOCK ? (uint32_t)left : BLOCK);

    while (*go) {
        uint32_t n = BLOCK;
        if (e->print.end - e->cursor > 0 && e->print.end - e->cursor < (int64_t)n)
            n = (uint32_t)(e->print.end - e->cursor); /* the tail is counted from there */
        sc_engine_render(e, buf, n);
        delivered += n;
        *go = sink(user, buf, n);
        if (!sc__printing(e))
            break;
    }
    sc__print_leave(e, SC_PRINT_OFF); /* if it was cancelled */
    return (uint64_t)delivered;
}

uint64_t sc_print_render(sc_engine *e, const sc_song *song, const sc_print *p, sc_print_sink sink,
                         void *user)
{
    return sc_print_session(e, song, p, 0, 1, sink, user);
}

uint64_t sc_print_session(sc_engine *e, const sc_song *song, const sc_print *p,
                          uint32_t first_take, uint32_t takes, sc_print_sink sink, void *user)
{
    if (!e || e->magic != SC_ENGINE_MAGIC || !song || !p || !sink)
        return 0;
    uint64_t n = 0;
    bool go = true;
    for (uint32_t k = 0; k < takes && go; ++k) {
        sc_song s = *song;
        sc_song_set_take(&s, first_take + k);
        n += print_one(e, &s, p, sink, user, &go);
    }
    return n;
}

/* ---- One-shots -------------------------------------------------------------------- */

#define DRUM_SLICES 16
static const struct { uint8_t id; uint16_t velocity; } k_drum_shot[DRUM_SLICES] = {
    { SC_BAND_DV_KICK, 51117 },     { SC_BAND_DV_SNARE, 51117 },
    { SC_BAND_DV_XSTICK, 51117 },   { SC_BAND_DV_HH_CLOSED, 51117 },
    { SC_BAND_DV_HH_OPEN, 51117 },  { SC_BAND_DV_HH_PEDAL, 51117 },
    { SC_BAND_DV_RIDE, 51117 },     { SC_BAND_DV_CRASH, 51117 },
    { SC_BAND_DV_TOM_LOW, 51117 },  { SC_BAND_DV_TOM_MID, 51117 },
    { SC_BAND_DV_TOM_HI, 51117 },   { SC_BAND_DV_TOM_FLOOR, 51117 },
    { SC_BAND_DV_KICK, 32767 },     { SC_BAND_DV_SNARE, 62258 },
    { SC_BAND_DV_SNARE, 20971 },    { SC_BAND_DV_HH_CLOSED, 32767 }
};
/* A set by itself, so that the sixteen above stay the sixteen pads they were. */
#define PERC_SLICES 8
static const uint8_t k_perc_shot[PERC_SLICES] = {
    SC_BAND_DV_CLAP, SC_BAND_DV_SHAKER, SC_BAND_DV_TAMBOURINE, SC_BAND_DV_COWBELL,
    SC_BAND_DV_CLAVE, SC_BAND_DV_CONGA_HI, SC_BAND_DV_CONGA_LOW, SC_BAND_DV_CONGA_SLAP
};
static bool kit_shots(uint8_t kind) { return kind == SC_SHOTS_DRUMS || kind == SC_SHOTS_PERC; }

/* The slots whose chords sound different, in song order, and the voicing of each. slot may be NULL. */
static int chord_shots(const sc_band_plan *plan, const sc_song *song, int seat,
                       sc_band_voicing out[SC_MAX_CHORDS], uint8_t slot[SC_MAX_CHORDS])
{
    int n = 0;
    for (int i = 0; i < sc__song_chord_count(song); ++i) {
        sc_band_voicing v;
        memset(&v, 0, sizeof v);
        if (plan->seat[seat].play == SC_BAND_PLAY_COMP) {
            sc_band_seat_voicing(plan, seat, i, &v);
        } else if (song->chords[i].length_16ths > 0) {
            v.count = plan->placeholder.voice_count[i];
            memcpy(v.midi, plan->placeholder.voicing[i], sizeof v.midi);
        }
        bool fresh = v.count > 0;
        for (int k = 0; k < n && fresh; ++k)
            fresh = out[k].count != v.count || memcmp(out[k].midi, v.midi, v.count) != 0;
        if (fresh && slot)
            slot[n] = (uint8_t)i;
        if (fresh)
            out[n++] = v;
    }
    return n;
}

_Static_assert(SC_MAX_CHORDS <= 32, "every different chord needs a slice");
static int chord_bank(int chords) { return chords > 16 ? 32 : chords > 8 ? 16 : chords > 4 ? 8 : 4; }

static bool single_notes(uint8_t kind) { return kind == SC_SHOTS_LEAD_NOTES || kind == SC_SHOTS_CHORD_NOTES; }

/* The lowest note of this pitch class that a print of single notes starts on. */
static int note_low(int pc) { return SC_SHOTS_NOTE_LOW + sc__mod12(pc - SC_SHOTS_NOTE_LOW); }

/* The low tonic is a note to come to rest on. The other way to sixteen, the tonic an octave above the
 * top one, would be a shrill note (91 to 102) after a leap. */
#define LEAD_NOTES 16
static void lead_notes(const sc_song *s, uint8_t pitch[LEAD_NOTES])
{
    const uint8_t *scale = sc__scale[s->key_mode < SC_MODE_COUNT ? s->key_mode : SC_MODE_MAJOR];
    const int tonic = note_low(s->key_root);
    pitch[0] = (uint8_t)(tonic - 12);
    for (int i = 0; i < LEAD_NOTES - 1; ++i)
        pitch[1 + i] = (uint8_t)(tonic + 12 * (i / 7) + scale[i % 7]);
}

/* Eight, so that two chords fill sixteen pads. */
#define CHORD_NOTES 8
typedef struct note_set { uint8_t slot, pitch[CHORD_NOTES]; } note_set;

static void chord_notes(const sc_harmony_frame *f, uint8_t pitch[CHORD_NOTES])
{
    const unsigned stated = f->stated_mask & 0xFFFu;
    unsigned added = (unsigned)(f->avail_mask | f->add_mask[SC_RICHNESS_LEVELS - 1]) & f->lead_mask & ~stated;
    const int root = note_low(f->root_pc);
    int n = 0;
    for (int iv = 0; iv < 12; ++iv)
        n += (int)(2u * ((stated >> iv) & 1u) + ((added >> iv) & 1u));
    if (n < CHORD_NOTES)
        added = f->lead_mask & ~stated;
    n = 0;
    for (int part = 0; part < 4; ++part) /* the last is for the root alone, over a thin chord in a dark scale */
        for (int iv = 0; iv < 12 && n < CHORD_NOTES; ++iv)
            if (((part == 1 ? added : stated) >> iv) & 1u)
                pitch[n++] = (uint8_t)(root + iv + (part > 1 ? 12 * (part - 1) : 0));
    while (n < CHORD_NOTES) /* no chord is a single tone, but nothing here depends on it */
        pitch[n++] = (uint8_t)root;
}

/* The chords that differ in their notes, in song order. The song is compiled. */
static int note_sets(const sc_song *s, note_set out[SC_MAX_CHORDS])
{
    int n = 0;
    for (int i = 0; i < sc__song_chord_count(s); ++i) {
        if (s->chords[i].length_16ths == 0)
            continue;
        bool fresh = true;
        out[n].slot = (uint8_t)i;
        chord_notes(&s->frames[i], out[n].pitch);
        for (int k = 0; k < n && fresh; ++k)
            fresh = memcmp(out[k].pitch, out[n].pitch, CHORD_NOTES) != 0;
        n += fresh;
    }
    return n;
}

int sc_shots_notes(const sc_song *song, uint8_t kind, uint32_t file, uint8_t pitch[SC_SHOTS_NOTES_MAX],
                   int *slot)
{
    if (!song || !pitch || !single_notes(kind))
        return 0;
    if (slot)
        *slot = -1;
    if (kind == SC_SHOTS_LEAD_NOTES) {
        if (file == 0)
            lead_notes(song, pitch);
        return file == 0 ? LEAD_NOTES : 0;
    }
    note_set set[SC_MAX_CHORDS];
    sc_song s = *song;
    if (s.frames_sig != sc__song_frames_sig(&s))
        sc_song_compile(&s);
    if (file >= (uint32_t)note_sets(&s, set))
        return 0;
    memcpy(pitch, set[file].pitch, CHORD_NOTES);
    if (slot)
        *slot = set[file].slot;
    return CHORD_NOTES;
}

/* ---- Effect sounds: a set of them, or one by its id */

static bool effects(uint8_t kind) { return kind == SC_SHOTS_EFFECTS || kind == SC_SHOTS_TIMED || SC_VOICE_IS_FX(kind); }
static bool in_bars(uint8_t kind) { return !kit_shots(kind) && kind != SC_SHOTS_EFFECTS &&
                                           (!SC_VOICE_IS_FX(kind) || SC_FX_TIMED(kind)); }
static uint32_t effect_slices(uint8_t kind) { return kind == SC_SHOTS_EFFECTS ? 8u : kind == SC_SHOTS_TIMED ? 4u : 1u; }

/* The effect in slice k; 0: it is silent, or the engine does not have it. */
static uint8_t effect_in(uint8_t kind, uint8_t engine, uint32_t k)
{
    static const uint8_t brief[6] = { 0, 1, 2, 3, 6, 7 }; /* of the eight */
    if (SC_VOICE_IS_FX(kind))
        return sc_fx_name(engine, kind) ? kind : 0u;
    if (kind == SC_SHOTS_TIMED)
        return k < 2u ? sc__fx_of(engine, 4 + (int)k) : 0u;
    return k < 6u ? sc__fx_of(engine, brief[k]) : 0u;
}

/* The notes a sparkle runs through, going up: the stated tones of the first chord from its root, and the root
 * again. The song is compiled. */
#define SPARKLE_LOW   72
#define SPARKLE_NOTES 24 /* one every two frames of 60 Hz */
static int sparkle_notes(const sc_song *s, uint8_t pitch[13])
{
    const uint8_t *scale = sc__scale[s->key_mode < SC_MODE_COUNT ? s->key_mode : SC_MODE_MAJOR];
    unsigned mask = 1u | (1u << scale[2]) | (1u << scale[4]);
    int root = s->key_root, n = 0;
    for (int i = 0; i < sc__song_chord_count(s); ++i)
        if (s->chords[i].length_16ths > 0) {
            mask = s->frames[i].stated_mask & 0xFFFu;
            root = s->frames[i].root_pc;
            break;
        }
    root = SPARKLE_LOW + sc__mod12(root - SPARKLE_LOW);
    for (int iv = 0; iv < 12; ++iv)
        if ((mask >> iv) & 1u)
            pitch[n++] = (uint8_t)(root + iv);
    pitch[n++] = (uint8_t)(root + 12);
    return n;
}

/* A seat to play the kit or the single notes on: the song's drums seat or the melody's, or a default one
 * with the band's engine on the last free chair. The last of all gives way only when every one is taken,
 * which happens to the kit and the effects: the single notes then have a seat of the song. An effect is nobody's part: with no lead in the band it does not take the chords' seat,
 * whose place and ensemble it would get. */
static int own_seat(sc_song *s, uint8_t kind)
{
    const uint8_t role = kit_shots(kind) ? SC_SEAT_DRUMS : SC_SEAT_LEAD;
    int seat = role == SC_SEAT_LEAD ? sc_song_melody_seat(s) : -1;
    if (effects(kind) && seat >= 0 && s->seats[seat].role != role)
        seat = -1;
    for (int i = 0; i < SC_MAX_SEATS && seat < 0; ++i)
        if (s->seats[i].role == role)
            seat = i;
    if (seat < 0) {
        const uint8_t engine = s->seats[0].patch.engine;
        for (seat = SC_MAX_SEATS - 1; seat > 0 && s->seats[seat].enabled; --seat)
            ;
        if (s->seats[seat].enabled)
            seat = SC_MAX_SEATS - 1;
        sc_seat_default(&s->seats[seat], role);
        s->seats[seat].patch.engine = engine;
    }
    return seat;
}

/* The song its one-shots are made from, and the seat that plays them; -1 = nobody. What is
 * on is printed: tone, ensemble, width, echo, room, tape and record. Only a sweep, a pump and a swell stand
 * still, the last two at full level (sc_shape.c): each is a
 * matter of bars, and a pad is hit at any time. It stays where the loop starts, which is the seat's
 * plain tone. */
static int shots_song(const sc_song *song, uint8_t kind, sc_song *s)
{
    *s = *song;
    const int seat = kind == SC_SHOTS_CHORDS ? sc_song_find_seat(s, SC_SEAT_CHORDS)
                                             : own_seat(s, kind);
    if (seat < 0)
        return -1;
    s->seats[seat].enabled = 1;
    if (kind != SC_SHOTS_CHORDS) /* the voicings of the chords depend on who is muted */
        s->seats[seat].muted = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s->seats[i].sweep = 0;
    if (effects(kind)) { /* neutral, however the lead is set; and the blips of a sparkle may overlap */
        s->seats[seat].voice_cap = 0;
        s->seats[seat].patch.macros[SC_MACRO_TONE] = 0.3f;
        s->seats[seat].patch.macros[SC_MACRO_SHAPE] = 0.25f;
        s->seats[seat].patch.macros[SC_MACRO_MOTION] = s->seats[seat].patch.macros[SC_MACRO_SPACE] = 0.0f;
    }
    return seat;
}

/* How long the effects go on after the seat's last sound, 0 = none does. Echo and room are sent what
 * the ensemble makes, so they come after it. All end for good, so this is not where they get faint but where nothing is left. */
static int64_t shots_tail(const sc_song *made, int seat, uint32_t rate)
{
    sc_song s = *made;
    sc_echo_cfg echo;
    const uint8_t mask = (uint8_t)(1u << seat);
    s.seats[seat].muted = 0;
    s.seats[seat].level = SHOT_TRIAL;
    int64_t tail = s.seats[seat].role == SC_SEAT_DRUMS ? sc__room_kit_span(&s, rate)
                                                       : sc__room_span(&s, mask, rate);
    if (sc__echo_config(&s, mask, rate, &echo) && sc__echo_span(&echo) > tail)
        tail = sc__echo_span(&echo);
    if (!sc__hardware(&s, seat) && sc__ens_voicing(&s.seats[seat]))
        tail += (int64_t)rate * SC_ENS_REACH_US / 1000000 + 1;
    return tail;
}

bool sc_shots_plan_make(const sc_song *song, uint8_t kind, uint32_t sample_rate,
                        sc_shots_plan *out)
{
    if (!song || !out || sample_rate == 0 || (kind >= SC_SHOTS_COUNT && !SC_VOICE_IS_FX(kind)))
        return false;
    memset(out, 0, sizeof *out);
    out->files = 1;
    sc_song made;
    const int player = shots_song(song, kind, &made);
    const int64_t tail = player < 0 ? 0 : shots_tail(&made, player, sample_rate);
    if (effects(kind)) {
        out->slices = effect_slices(kind);
        for (uint32_t k = 0; k < out->slices; ++k)
            out->hits += effect_in(kind, made.seats[player].patch.engine, k) != 0;
        if (out->hits == 0)
            out->slices = 0;
    }
    if (!in_bars(kind)) {
        if (kind == SC_SHOTS_DRUMS)
            out->slices = out->hits = DRUM_SLICES;
        else if (kind == SC_SHOTS_PERC)
            out->slices = out->hits = PERC_SLICES;
        out->hit_frames = (uint64_t)sample_rate * DRUM_SLICE_S;
        out->slice_frames = out->hit_frames + (uint64_t)tail;
    } else {
        const int seat = sc_song_find_seat(song, SC_SEAT_CHORDS);
        sc_band_plan plan;
        sc_band_voicing v[SC_MAX_CHORDS];
        note_set set[SC_MAX_CHORDS];
        sc_song s = *song;
        if (s.frames_sig != sc__song_frames_sig(&s))
            sc_song_compile(&s);
        int n = 0;
        if (effects(kind)) {
            /* counted above */
        } else if (kind == SC_SHOTS_LEAD_NOTES) {
            out->slices = out->hits = LEAD_NOTES;
        } else if (kind == SC_SHOTS_CHORD_NOTES) {
            const uint32_t files = (uint32_t)note_sets(&s, set);
            out->slices = out->hits = files * CHORD_NOTES;
            out->files = files ? files : 1u;
        } else if (seat >= 0) {
            sc_band_plan_build(&plan, &s);
            n = chord_shots(&plan, &s, seat, v, NULL);
        }
        if (n > 0) {
            const int bank = chord_bank(n);
            out->slices = (uint32_t)(bank < 16 ? 2 * bank : bank);
            out->hits = (uint32_t)(bank < 16 ? 2 * n : n);
        }
        const int64_t bar = sc__tick_frames(&s, sample_rate, SC_TICKS_PER_BAR);
        int64_t ticks = SC_TICKS_PER_BAR; /* and whole beats on top, enough for the tail */
        while (sc__tick_frames(&s, sample_rate, ticks) < bar + tail)
            ticks += SC_PPQ;
        out->hit_frames = (uint64_t)bar;
        out->slice_frames = (uint64_t)sc__tick_frames(&s, sample_rate, ticks);
    }
    out->frames = out->slices * out->slice_frames;
    return true;
}

static void push_shot_at(sc_engine *e, int64_t after, int seat, uint8_t pitch, uint16_t velocity, int64_t length,
                         int8_t place)
{
    sc_event ev;
    memset(&ev, 0, sizeof ev);
    ev.type = SC_EV_NOTE;
    ev.frame = e->cursor + after;
    ev.off_frame = length > 0 ? ev.frame + length : INT64_MAX;
    ev.seat = (uint8_t)seat;
    ev.pitch = pitch;
    ev.velocity = velocity;
    ev.place = place;
    (void)sc_queue_push(&e->queue, &ev);
}

static void push_shot(sc_engine *e, int seat, uint8_t pitch, uint16_t velocity, int64_t length, int8_t place)
{
    push_shot_at(e, 0, seat, pitch, velocity, length, place);
}

/* A chord of a seat that plays its chords on one voice. */
static void push_arp(sc_engine *e, int seat, const sc_band_voicing *v, uint8_t rate, uint16_t velocity,
                     int64_t length)
{
    sc_event ev;
    memset(&ev, 0, sizeof ev);
    const int low = sc__arp_fold(&ev.arp, v->midi, v->count, rate);
    if (low < 0)
        return;
    ev.type = SC_EV_NOTE;
    ev.frame = e->cursor;
    ev.off_frame = ev.frame + length;
    ev.seat = (uint8_t)seat;
    ev.pitch = (uint8_t)low;
    ev.velocity = velocity;
    (void)sc_queue_push(&e->queue, &ev);
}

/* An effect from the first frame of its slice. The sparkle is its patch 24 times, round and round the
 * chord while it fades: fast enough to be heard as a shimmer. */
static void push_effect(sc_engine *e, int seat, uint8_t id, int64_t bar)
{
    const sc_song *s = &e->songs[e->play_slot];
    if (id != SC_FX_SPARKLE) {
        push_shot(e, seat, sc__fx_pitch(id, s->key_root), NOTE_VELOCITY, SC_FX_TIMED(id) ? bar : 0, 0);
        return;
    }
    uint8_t pitch[13];
    const int n = sparkle_notes(s, pitch);
    for (int k = 0; k < SPARKLE_NOTES; ++k)
        push_shot_at(e, (2 * k * (int64_t)e->sample_rate + 30) / 60, seat, pitch[k % n],
                     (uint16_t)(NOTE_VELOCITY - (uint32_t)k * (NOTE_VELOCITY - 6000u) / (SPARKLE_NOTES - 1u)), 0, 0);
}

/* How much of the side may stay when a set is made `gain` times as loud: its mono sum goes up to `peak`,
 * its louder channel to `loud`. No sample passes the ceiling then, since
 * |m| + k|s| = (1 - k)|m| + k(|m| + |s|). */
static float room_for(float peak, float loud, float gain)
{
    return loud * gain > SHOT_CEILING ? (SHOT_CEILING / gain - peak) / (loud - peak) : 1.0f;
}

/* A set of one-shots being made: what is in which slice, and how the set is levelled. */
typedef struct shot_set {
    uint8_t  kind;
    int      seat, chords;
    uint32_t slices, bank;
    int64_t  slice, hit;
    float    width;                       /* how much of the side the hits keep */
    sc_band_voicing chord[SC_MAX_CHORDS]; /* chord hits */
    note_set set[SC_MAX_CHORDS];          /* chord notes */
    uint8_t  scale[LEAD_NOTES];           /* lead notes, or the one asked for */
} shot_set;

/* The note in slice k of a set of single notes, else 0. */
static uint8_t shot_note(const shot_set *t, uint32_t k)
{
    return t->kind == SC_SHOTS_LEAD_NOTES ? t->scale[k]
           : t->kind == SC_SHOTS_CHORD_NOTES ? t->set[k / CHORD_NOTES].pitch[k % CHORD_NOTES] : 0;
}

static uint8_t shot_effect(const sc_engine *e, const shot_set *t, uint32_t k)
{
    return effects(t->kind) ? effect_in(t->kind, e->songs[e->play_slot].seats[t->seat].patch.engine, k) : 0u;
}

/* False for a spare slice, which is silent. */
static bool shot_sounds(const sc_engine *e, const shot_set *t, uint32_t k)
{
    return effects(t->kind) ? shot_effect(e, t, k) != 0
                            : t->kind != SC_SHOTS_CHORDS || k % t->bank < (uint32_t)t->chords;
}

/* Everything at rest, and slice k begins with the next frame. */
static void shot_strike(sc_engine *e, const shot_set *t, uint32_t k)
{
    const uint8_t effect = shot_effect(e, t, k), note = shot_note(t, k);
    sc__engine_cut(e);
    e->slice.from = e->cursor;
    e->slice.len = (int32_t)t->slice;
    e->slice.number = k;
    e->slice.turning = shot_sounds(e, t, k);
    e->slice.keep = t->width;
    e->slice.effect = effect;
    sc__engine_snap_gains(e);
    if (effects(t->kind)) {
        if (effect)
            push_effect(e, t->seat, effect, t->hit);
    } else if (t->kind == SC_SHOTS_DRUMS) {
        push_shot(e, t->seat, k_drum_shot[k].id, k_drum_shot[k].velocity, 0, 0); /* a drum knows its place */
    } else if (t->kind == SC_SHOTS_PERC) {
        push_shot(e, t->seat, k_perc_shot[k], k_drum_shot[0].velocity, 0, 0);
    } else if (note) {
        push_shot(e, t->seat, note, NOTE_VELOCITY, t->hit / 2, 0);
    } else if (k % t->bank < (uint32_t)t->chords) {
        const sc_song *s = &e->songs[e->play_slot];
        const sc_band_voicing *v = &t->chord[k % t->bank];
        if (sc__seat_arps(s, t->seat)) {
            push_arp(e, t->seat, v, s->seats[t->seat].feel.arp_rate, 56000u,
                     k < t->bank ? t->hit * 3 / 4 : t->hit / 8);
            return;
        }
        for (int i = 0; i < v->count; ++i) /* held three beats of the bar, or an 8th */
            push_shot(e, t->seat, v->midi[i], 56000u, k < t->bank ? t->hit * 3 / 4 : t->hit / 8,
                      sc__chord_place((uint8_t)i, (uint8_t)v->count));
    }
}

static void shots_over(sc_engine *e)
{
    memset(&e->slice, 0, sizeof e->slice);
    sc__engine_cut(e);
}

/* How long the sound of slice k is by itself. Tape and vinyl are off meanwhile: their noise has no end. */
static int64_t shot_length(sc_engine *e, const shot_set *t, uint32_t k)
{
    sc_song *const play = &e->songs[e->play_slot];
    const uint8_t tape = play->tape, vinyl = play->vinyl;
    const int64_t least = effects(t->kind) && SC_FX_TIMED(shot_effect(e, t, k)) ? t->hit : 0;
    int64_t last = 0;
    float buf[2 * BLOCK];
    play->tape = play->vinyl = 0;
    shot_strike(e, t, k);
    for (int64_t at = 0; at < t->slice;) {
        const uint32_t n = t->slice - at < (int64_t)BLOCK ? (uint32_t)(t->slice - at) : BLOCK;
        sc_engine_render(e, buf, n);
        for (uint32_t i = 0; i < 2u * n; ++i)
            if (fabsf(buf[i]) > SHOT_FAINT)
                last = at + (int64_t)(i / 2u) + 1;
        at += n;
    }
    play->tape = tape;
    play->vinyl = vinyl;
    if (least && t->slice == t->hit) /* a bar, and nothing rings on */
        return least;
    last += (int64_t)e->sample_rate * SHOT_REST_MS / 1000;
    last = last > least ? last : least;
    return last < t->slice ? last : t->slice;
}

/* Both kinds of file: slices in a row, or with `begin` every sound by itself. note: of the lead notes this
 * one alone; 0 = all of them. */
static uint64_t shots_run(sc_engine *e, const sc_song *song, uint8_t kind, uint8_t note, sc_shot_begin begin,
                          sc_print_sink sink, void *user)
{
    sc_shots_plan plan;
    shot_set t;
    if (!e || e->magic != SC_ENGINE_MAGIC || !sink ||
        !sc_shots_plan_make(song, kind, e->sample_rate, &plan) || plan.slices == 0)
        return 0;

    sc_song s;
    memset(&t, 0, sizeof t);
    t.kind = kind;
    t.seat = shots_song(song, kind, &s);
    load(e, &s);
    if (kind == SC_SHOTS_CHORDS) { /* after the plan: the voicings are the band's */
        e->songs[e->play_slot].seats[t.seat].muted = 0;
        e->songs[e->play_slot].seats[t.seat].voice_cap = 0;
        t.chords = chord_shots(&e->gen.plan, &e->songs[e->play_slot], t.seat, t.chord, NULL);
    }
    uint32_t met[4] = { 0, 0, 0, 0 }; /* a bit per note measured */
    if (kind == SC_SHOTS_CHORD_NOTES)
        (void)note_sets(&e->songs[e->play_slot], t.set);
    else if (kind == SC_SHOTS_LEAD_NOTES)
        lead_notes(&e->songs[e->play_slot], t.scale);
    if (kind == SC_SHOTS_LEAD_NOTES && note) {
        t.scale[0] = note;
        plan.slices = plan.hits = 1;
    }
    t.slices = plan.slices;
    t.bank = (uint32_t)chord_bank(t.chords);
    t.slice = (int64_t)plan.slice_frames;
    t.hit = (int64_t)plan.hit_frames;
    t.width = 1.0f;
    const int64_t slice = t.slice;
    float *const level = &e->songs[e->play_slot].seats[t.seat].level;
    uint64_t delivered = 0;
    uint32_t number = 0;
    float peak = 0.0f, loud = 0.0f, trim = 1.0f, keep = 1.0f, buf[2 * BLOCK];

    /* Tape and vinyl are off while the hits are measured, so that they are recorded as loud as they
     * always were. A pass with them on then finds what is left of the peak, and the last one brings it
     * back up. The middle sets the gain, so a wide print is the mono one with a side added. Where that
     * would push a channel past the ceiling, the whole set is made narrower (room_for), so the limiter
     * has nothing to do: first by the width the hits are mixed with, then for what tape and vinyl did.
     * Not in hardware mode: a chord wired to one speaker is all side, and would be drawn back to the
     * centre where the band never had it. There the set is made quieter instead, by just what the louder
     * channel needs, and nothing is narrowed. That holds for both gains: a limiter that narrows the hits on
     * their way to tape and vinyl cannot be undone by the last one. */
    const bool wired = sc__hardware(&s, t.seat);
    sc_song *const play = &e->songs[e->play_slot];
    const uint8_t tape = play->tape, vinyl = play->vinyl;
    const uint32_t rounds = tape || vinyl ? 3u : 2u;
    play->tape = play->vinyl = 0;

    *level = SHOT_TRIAL;
    for (uint32_t pass = 0; pass < rounds * plan.slices; ++pass) {
        const bool measuring = pass < (rounds - 1u) * plan.slices;
        const uint32_t k = pass % plan.slices;
        if (wired && pass > 0 && k == 0)
            peak = fmaxf(peak, loud * (SHOT_PEAK / SHOT_CEILING)); /* the gain puts `loud` at the ceiling */
        if (pass == plan.slices) {
            if (peak > 0.0f) {
                *level = SHOT_TRIAL * SHOT_PEAK / peak;
                t.width = wired ? 1.0f : room_for(peak, loud, SHOT_PEAK / peak);
            }
            play->tape = tape;
            play->vinyl = vinyl;
            peak = loud = 0.0f;
        } else if (pass == 2u * plan.slices && peak > 0.0f) {
            trim = SHOT_PEAK / peak;
            keep = wired ? 1.0f : room_for(peak, loud, trim);
        }
        const uint8_t one = shot_note(&t, k);
        if (pass < plan.slices && one) { /* without tape and record a note is the same in every slice */
            if ((met[one / 32] >> (one % 32)) & 1u)
                continue;
            met[one / 32] |= 1u << (one % 32);
        }
        if (begin && !shot_sounds(e, &t, k))
            continue;
        int64_t end = slice, fade = (int64_t)e->sample_rate * SHOT_FADE_MS / 1000;
        if (begin && !measuring) {
            end = shot_length(e, &t, k);
            if (!sink(user, buf, 0) || !begin(user, number++, plan.hits)) {
                shots_over(e);
                return delivered;
            }
            /* A riser is loudest at its very end, where it comes to rest by itself. */
            if (end == t.hit && end == slice && SC_FX_TIMED(shot_effect(e, &t, k)) && !tape && !vinyl)
                fade = (int64_t)e->sample_rate / 1000;
        }
        shot_strike(e, &t, k);
        for (int64_t at = 0; at < end;) {
            const uint32_t n = end - at < (int64_t)BLOCK ? (uint32_t)(end - at) : BLOCK;
            sc_engine_render(e, buf, n);
            for (uint32_t i = 0; i < n; ++i) {
                const int64_t left = end - 1 - at - (int64_t)i;
                const float l = buf[2 * i], r = buf[2 * i + 1];
                const float m = l == r ? l : 0.5f * (l + r), side = l == r ? 0.0f : 0.5f * (l - r);
                if (measuring) {
                    peak = fmaxf(peak, fabsf(m));
                    loud = fmaxf(loud, fmaxf(fabsf(l), fabsf(r)));
                }
                if (keep < 1.0f) {
                    buf[2 * i] = m + keep * side;
                    buf[2 * i + 1] = m - keep * side;
                }
                if (trim != 1.0f) {
                    buf[2 * i] *= trim;
                    buf[2 * i + 1] *= trim;
                }
                if (left < fade) {
                    buf[2 * i] *= (float)left / (float)fade;
                    buf[2 * i + 1] *= (float)left / (float)fade;
                }
            }
            at += n;
            if (measuring && at < end)
                continue;
            if (!measuring)
                delivered += n;
            if (!sink(user, buf, measuring ? 0 : n)) {
                shots_over(e);
                return delivered;
            }
        }
    }
    shots_over(e);
    return delivered;
}

uint64_t sc_shots_render(sc_engine *e, const sc_song *song, uint8_t kind, sc_print_sink sink,
                         void *user)
{
    return shots_run(e, song, kind, 0, NULL, sink, user);
}

uint64_t sc_shots_render_apart(sc_engine *e, const sc_song *song, uint8_t kind, uint8_t note,
                               sc_shot_begin begin, sc_print_sink sink, void *user)
{
    return begin && note < 128u ? shots_run(e, song, kind, note, begin, sink, user) : 0;
}

/* ---- File names -------------------------------------------------------------------- */

typedef struct text { char s[96]; int n; } text;

static void put(text *t, const char *s)
{
    while (*s && t->n < (int)sizeof t->s - 1)
        t->s[t->n++] = *s++;
    t->s[t->n] = '\0';
}

static void put_num(text *t, uint32_t v)
{
    char d[11];
    int i = 10;
    d[i] = '\0';
    do {
        d[--i] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v);
    put(t, d + i);
}

/* Letters and digits in lower case, anything else a '-'. */
static void put_word(text *t, const char *s, int max)
{
    for (int i = 0; s[i] && i < max; ++i) {
        const char c = s[i];
        const bool upper = c >= 'A' && c <= 'Z';
        const bool plain = upper || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        const char one[2] = { upper ? (char)(c - 'A' + 'a') : plain ? c : '-', '\0' };
        put(t, one);
    }
}

/* A chord symbol as sc.h says it is written in names. */
static void chord_word(text *t, const char *s)
{
    static const char *const flat[7] = { "Bb", "C", "Db", "Eb", "F", "Gb", "Ab" }; /* A# to G# */
    t->n = 0;
    t->s[0] = '\0';
    for (int i = 0; s[i]; ++i) {
        const char c = s[i];
        const bool root = c >= 'A' && c <= 'G';
        const bool plain = root || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        const char one[2] = { plain ? c : c == '#' ? 's' : '-', '\0' };
        if (root && s[i + 1] == '#')
            put(t, flat[s[i++] - 'A']);
        else if (plain || c == '#' || (c != ')' && t->n > 0 && t->s[t->n - 1] != '-'))
            put(t, one);
    }
    while (t->n > 0 && t->s[t->n - 1] == '-')
        t->s[--t->n] = '\0';
}

static const char *const root[12] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };

static void name_fields(text *t, const sc_print_name *n, const text *chord, bool compact)
{
    static const char *const mode[SC_MODE_COUNT] = { "maj", "min", "dor", "mix", "phr",
                                                     "lyd", "har", "mel", "loc" };
    const float bpm = n->tempo_bpm > 0.0f && n->tempo_bpm < 999.0f ? n->tempo_bpm : 0.0f;
    t->n = 0;
    put(t, "_");
    put_num(t, (uint32_t)(bpm + 0.5f));
    put(t, "_");
    put(t, root[n->key_root % 12]);
    put(t, mode[n->key_mode < SC_MODE_COUNT ? n->key_mode : SC_MODE_MAJOR]);
    if (n->bars) {
        put(t, "_");
        put_num(t, n->bars % 1000u);
        put(t, compact ? "b" : "bar");
    }
    if (n->slices) {
        put(t, "_");
        put_num(t, n->slices % 1000u);
        put(t, "sl");
    }
    if (n->hand)
        put(t, "_hand");
    if (n->seat) {
        put(t, "_");
        put_word(t, n->seat, 7);
    }
    if (chord->n) {
        put(t, n->place % 100u < 10u ? "_0" : "_");
        put_num(t, n->place % 100u);
        put(t, "-");
        put(t, chord->s);
    }
    if (n->take >= 0) {
        put(t, compact ? "_t" : "_take");
        put_num(t, (uint32_t)n->take % 1000u);
    }
}

int sc_print_name_make(char out[SC_PRINT_NAME_MAX], const sc_print_name *n)
{
    text t, chord = { { 0 }, 0 }, all = { { 0 }, 0 };
    const char *style = n->style && n->style[0] ? n->style : "loop";
    if (n->chord)
        chord_word(&chord, n->chord);
    name_fields(&t, n, &chord, false);
    if ((int)strlen(style) + t.n > SC_PRINT_NAME_LEN)
        name_fields(&t, n, &chord, true);
    const int over = t.n + 3 - SC_PRINT_NAME_LEN;
    if (chord.n && over > 0) {
        chord.n = chord.n - over > 1 ? chord.n - over : 1;
        chord.s[chord.n] = '\0';
        name_fields(&t, n, &chord, true);
    }
    put_word(&all, style, SC_PRINT_NAME_LEN - t.n);
    put(&all, t.s);
    if (all.n > SC_PRINT_NAME_LEN) /* an unusually long seat word */
        all.s[all.n = SC_PRINT_NAME_LEN] = '\0';
    memcpy(out, all.s, (size_t)all.n + 1u);
    return all.n;
}

void sc_print_seat_name(char out[8], const sc_song *song, int seat)
{
    static const char *const name[SC_SEAT_ROLE_COUNT] = { "chrd", "bass", "arp",
                                                          "lead", "sect", "drum" };
    text t = { { 0 }, 0 };
    if (seat >= 0 && seat < SC_MAX_SEATS && song->seats[seat].role < SC_SEAT_ROLE_COUNT) {
        uint32_t nth = 1;
        for (int i = 0; i < seat; ++i)
            nth += song->seats[i].enabled && song->seats[i].role == song->seats[seat].role;
        put(&t, name[song->seats[seat].role]);
        if (nth > 1)
            put_num(&t, nth);
    }
    memcpy(out, t.s, (size_t)t.n + 1u);
}

/* How many different chords the chord hits have, and the symbol of the one in slice k. The stabs come after the
 * held ones, in the same order. */
static uint32_t hit_symbol(const sc_song *song, uint32_t k, char sym[SC_SYMBOL_MAX])
{
    sc_band_plan plan;
    sc_band_voicing v[SC_MAX_CHORDS];
    uint8_t slot[SC_MAX_CHORDS];
    sc_song s = *song;
    const int seat = sc_song_find_seat(&s, SC_SEAT_CHORDS);
    if (seat < 0)
        return 0;
    if (s.frames_sig != sc__song_frames_sig(&s))
        sc_song_compile(&s);
    sc_band_plan_build(&plan, &s);
    const uint32_t n = (uint32_t)chord_shots(&plan, &s, seat, v, slot);
    if (n)
        sc_chord_symbol(&s.chords[slot[k % n]], s.key_root, s.key_mode, SC_SYMBOL_FULL, sym, NULL);
    return n;
}

int sc_shots_word(const sc_song *song, uint8_t kind, uint32_t number, uint8_t note, char *out, size_t cap)
{
    static const char *const drum[DRUM_SLICES] = {
        "kick", "snare", "stick", "hat-closed", "hat-open", "hat-pedal", "ride", "crash", "tom-low", "tom-mid",
        "tom-high", "tom-floor", "kick-soft", "snare-hard", "snare-ghost", "hat-soft"
    };
    static const char *const perc[PERC_SLICES] = {
        "clap", "shaker", "tambourine", "cowbell", "clave", "conga-high", "conga-low", "conga-slap"
    };
    sc_shots_plan plan;
    text t = { { 0 }, 0 };
    const char *end = "";
    if (cap)
        out[0] = '\0';
    if (cap < 8 || !sc_shots_plan_make(song, kind, 44100u, &plan) || number >= plan.hits)
        return 0;
    if (kind == SC_SHOTS_DRUMS) {
        put(&t, drum[number]);
    } else if (kind == SC_SHOTS_PERC) {
        put(&t, perc[number]);
    } else if (kind == SC_SHOTS_CHORDS) {
        char sym[SC_SYMBOL_MAX];
        const uint32_t chords = hit_symbol(song, number, sym);
        if (!chords)
            return 0;
        chord_word(&t, sym);
        end = number >= chords ? "-stab" : "";
    } else if (single_notes(kind)) {
        uint8_t pitch[SC_SHOTS_NOTES_MAX];
        const uint32_t each = kind == SC_SHOTS_LEAD_NOTES ? LEAD_NOTES : CHORD_NOTES;
        if (!sc_shots_notes(song, kind, number / each, pitch, NULL))
            return 0;
        const uint8_t p = note ? note : pitch[number % each];
        put(&t, root[p % 12]);
        if (p < 12)
            put(&t, "-1");
        else
            put_num(&t, p / 12u - 1u); /* 60 is C4 */
    } else {
        sc_song s;
        const int seat = shots_song(song, kind, &s);
        const uint8_t engine = s.seats[seat].patch.engine;
        uint32_t k = 0, left = number;
        while (!effect_in(kind, engine, k) || left-- > 0)
            ++k;
        put_word(&t, sc_fx_name(engine, effect_in(kind, engine, k)), 16);
    }
    const int room = (int)cap - 1 - (int)strlen(end);
    if (t.n > room)
        t.s[t.n = room] = '\0';
    while (t.n > 0 && t.s[t.n - 1] == '-')
        t.s[--t.n] = '\0';
    put(&t, end);
    memcpy(out, t.s, (size_t)t.n + 1u);
    return t.n;
}
