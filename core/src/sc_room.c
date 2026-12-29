/* SPACE, the room: one short room the band shares, voiced by the chip, and one for the drums.
 *
 * Seats send to it like they do to the echo (sc_seat.room), after their level. The return goes
 * back into the mix ahead of the limiter.
 *
 *   16-bit FM  a short bright plate, about a third of a second
 *   wavetable  a larger, darker, diffuse room, about two thirds
 *   8-bit      no room: the chip never had one. The trick of its time is a note played again on a
 *              spare channel a few video frames later, quieter. That is what this does, twice, 50
 *              and 100 ms on. It is honest: a repeat, with nothing smeared.
 *
 * No feedback, so no endless tail. A room is usually a loop of delays and never quite forgets, and
 * then no pass of a song's loop equals the one before. This one is a chain:
 *
 *   sent -> low cut, low-pass -> scatter -> [line 1] -low-pass-> [line 2] -low-pass-> [line 3]
 *                                              taps                 taps                 taps  -> return
 *
 * The scatter is three stages of four short delays, mixed so that all their power is kept:
 * one click goes in and 64 come out over some 20 or 50 ms. The taps then lay copies of that burst
 * over each other, each quieter than the one before, and each line darker. After `span` frames
 * nothing is left of a note, down to the last bit, as in the echo: loops repeat, a file print
 * equals a live one, and a wrapped print opens with the tail of its own end.
 *
 * Width. The side has taps of its own at other moments, so left and right hear different
 * reflections. The middle never hears those: in mono the room is the middle's taps alone, and
 * the two do not have to match (sc_stereo.h). Lows do not go in at all.
 *
 * The drums. Each piece sends its own share (k_piece): kick and low toms next to nothing, snare
 * most. They have a room of their own, the same one with half the tail, for one reason: its return
 * steps back while the drums sound, so a hit stays clean and the room blooms after it. The key
 * is the drum seat itself, before its level, and what it ducks is only what the drums sent.
 * The band's room never moves with the drums, so a print without the drummer has the same room
 * on everybody else, and a stem of the drums has the same ducking as the mix.
 *
 * Changes. Another chip takes the second bank while the first rings out, as in the echo. The drums'
 * room is faded in that case. */
#include "sc_room.h"
#include "sc_internal.h"
#include "band_tables.h"

#include <math.h>
#include <string.h>

#define CHANGE_FADE_MS 10
#define AUDIBLE        1.0e-5f
#define KIT_SIZE       0.5f    /* of the drums' tail against the band's */
#define KIT_LEVEL      1.6f    /* no kick in it, and it is held back while it is played */
#define DUCK_KEY       4.0f    /* a drum at 1 / this holds the return all the way down */
#define DUCK_DEPTH     0.65f   /* -9 dB */
#define DUCK_FALL_MS   60.0f   /* the key's time constant */
#define DUCK_MOVE_MS   2.0f

_Static_assert(SC_ROOM_BLOCK == SC_CHUNK, "one span of the engine per call");

typedef struct voicing {
    float   level;                    /* of the return, for a seat that sends everything */
    float   front_hz, dark_hz;        /* low-pass going in; and once more into each later line */
    float   first_ms;                 /* what the room keeps clear of the attack */
    float   segment_ms;
    float   fall_s;                   /* to -60 dB */
    float   scatter_ms[SC_ROOM_STAGES]; /* longest delay of each stage */
} voicing;

/* An engine without a line here has no room either, only the note again. */
static const voicing k_voicing[SC_ENGINE_COUNT] = {
    [SC_ENGINE_CHIP] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, { 0.0f, 0.0f, 0.0f } },
    [SC_ENGINE_FM]   = { 0.55f, 12000.0f, 9000.0f, 5.0f, 90.0f, 0.60f, { 2.9f, 6.7f, 14.3f } },
    [SC_ENGINE_WAVE] = { 0.50f, 7500.0f, 5000.0f, 13.0f, 190.0f, 1.25f, { 5.3f, 12.7f, 29.9f } },
    [SC_ENGINE_SID]  = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, { 0.0f, 0.0f, 0.0f } }, /* no room: the note again */
    [SC_ENGINE_QUAD] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, { 0.0f, 0.0f, 0.0f } },
    /* small and dark: as much of a hall as an echo of a few milliseconds could be */
    [SC_ENGINE_SAMPLER] = { 0.55f, 6500.0f, 4000.0f, 9.0f, 120.0f, 0.90f, { 4.1f, 9.7f, 21.1f } },
    /* a hall, as long as the shortest loop leaves time for */
    [SC_ENGINE_DISC] = { 0.55f, 9000.0f, 5500.0f, 20.0f, 250.0f, 1.80f, { 7.1f, 17.3f, 39.7f } },
    [SC_ENGINE_OPL]  = { 0.55f, 10000.0f, 7000.0f, 6.0f, 95.0f, 0.65f, { 3.1f, 7.3f, 15.1f } },
    /* what the recordings lost, the room makes up for: warm, and close behind the note */
    [SC_ENGINE_CART] = { 0.62f, 5200.0f, 3200.0f, 11.0f, 180.0f, 1.20f, { 5.9f, 13.1f, 28.7f } }
};

/* 8-bit: when the note comes again, how loud, and from where. */
static const struct { float ms, gain, place; } k_again[2] = { { 50.0f, 0.40f, -0.7f },
                                                              { 100.0f, 0.18f, 0.7f } };

static const float k_way[SC_ROOM_WAYS] = { 1.0f, 0.791f, 0.613f, 0.447f };

/* Taps: where in its line, 0..1, and which way up. Uneven, or it would ring. */
static const float k_mid[SC_ROOM_SEGMENTS][SC_ROOM_TAPS] = {
    { 0.00f, 0.19f, -0.41f, 0.58f, -0.83f }, { 0.05f, -0.22f, 0.46f, 0.64f, -0.87f },
    { -0.02f, 0.27f, 0.43f, -0.69f, 0.91f }
};
static const float k_side[SC_ROOM_SEGMENTS][SC_ROOM_TAPS] = {
    { 0.09f, -0.30f, -0.49f, 0.71f, 0.93f }, { -0.13f, 0.34f, -0.53f, 0.75f, 0.95f },
    { 0.11f, -0.36f, 0.57f, 0.78f, -0.97f }
};

/* What each drum sends. A drum that is not listed sends half. */
#define PIECE(n) ((n) + 1) /* so that 0 is not listed */
static const uint8_t k_piece[SC_BAND_DV_ALL] = {
    [SC_BAND_DV_KICK] = PIECE(4),       [SC_BAND_DV_SNARE] = PIECE(100),
    [SC_BAND_DV_XSTICK] = PIECE(85),    [SC_BAND_DV_HH_CLOSED] = PIECE(22),
    [SC_BAND_DV_HH_OPEN] = PIECE(28),   [SC_BAND_DV_HH_PEDAL] = PIECE(15),
    [SC_BAND_DV_RIDE] = PIECE(28),      [SC_BAND_DV_CRASH] = PIECE(35),
    [SC_BAND_DV_TOM_LOW] = PIECE(10),   [SC_BAND_DV_TOM_MID] = PIECE(30),
    [SC_BAND_DV_TOM_HI] = PIECE(45),    [SC_BAND_DV_TOM_FLOOR] = PIECE(6),
    [SC_BAND_DV_CLAP] = PIECE(100),     [SC_BAND_DV_SHAKER] = PIECE(20),
    [SC_BAND_DV_COWBELL] = PIECE(35),   [SC_BAND_DV_CONGA_HI] = PIECE(45),
    [SC_BAND_DV_CONGA_LOW] = PIECE(30), [SC_BAND_DV_CONGA_SLAP] = PIECE(60),
    [SC_BAND_DV_CLAVE] = PIECE(70),     [SC_BAND_DV_TAMBOURINE] = PIECE(30)
};

float sc__drum_room(uint8_t drum)
{
    const uint8_t k = drum < SC_BAND_DV_ALL ? k_piece[drum] : 0;
    return k ? (float)(k - 1) / 100.0f : 0.5f;
}

/* ---- Working it out -------------------------------------------------------------------- */

static int32_t ms_frames(float ms, uint32_t rate)
{
    return (int32_t)(ms * (float)rate / 1000.0f + 0.5f);
}

/* Takes a line of `delay` frames out of the ring. What a line holds sits right behind where it
 * is written, so lines need no more than their delay, one block and a filter's reach. */
static void line_place(sc_room_bank *b, sc_room_line *l, int32_t delay)
{
    b->size += delay + 2 * SC_ECHO_MAX_HALF + SC_ROOM_BLOCK;
    l->at = b->size - SC_ROOM_BLOCK;
    l->delay = delay;
}

static void tap_place(sc_room_tap *t, float place, float start_ms, float length_ms, float before_ms,
                      float fall_s, uint32_t rate)
{
    const float in_line = start_ms + fabsf(place) * length_ms;
    t->back = ms_frames(in_line, rate);
    t->gain = sc__exp2(-0.00996578f * (before_ms + in_line) / fall_s); /* 60 dB is a factor of 2^9.97 */
    if (place < 0.0f)
        t->gain = -t->gain;
}

static void even_out(sc_room_tap tap[SC_ROOM_SEGMENTS][SC_ROOM_TAPS], float level)
{
    float power = 0.0f;
    for (int s = 0; s < SC_ROOM_SEGMENTS; ++s)
        for (int k = 0; k < SC_ROOM_TAPS; ++k)
            power += tap[s][k].gain * tap[s][k].gain;
    const float g = level / sqrtf(power);
    for (int s = 0; s < SC_ROOM_SEGMENTS; ++s)
        for (int k = 0; k < SC_ROOM_TAPS; ++k)
            tap[s][k].gain *= g;
}

static void bank_clear(sc_room_bank *b)
{
    b->pos = b->age = b->carry = b->ring = 0;
    b->fade_len = b->fade_left = 0;
    sc__side_clear(&b->low);
}

static void bank_setup(sc_room_bank *b, uint8_t engine, bool kit, uint32_t rate)
{
    const voicing *v = &k_voicing[engine];
    const float size = kit ? KIT_SIZE : 1.0f;
    float *mem = b->ring_mem;
    memset(b, 0, sizeof *b);
    b->ring_mem = mem;
    b->engine = engine;
    sc__side_init(&b->low, rate);

    if (v->segment_ms == 0.0f) {
        b->taps = 2;
        for (int k = 0; k < 2; ++k) {
            sc_room_tap *m = &b->mid[0][k], *s = &b->side[0][k];
            m->back = s->back = ms_frames(k_again[k].ms, rate);
            m->gain = k_again[k].gain;
            s->gain = -k_again[k].place * m->gain; /* the side is what the left has more of */
        }
        line_place(b, &b->in, b->mid[0][1].back);
        b->span = b->low.len + b->in.delay + 1;
        return;
    }

    b->stages = SC_ROOM_STAGES;
    b->taps = SC_ROOM_TAPS;
    b->front.half = sc__echo_lowpass(b->front.tap, v->front_hz, rate);
    b->dark.half = sc__echo_lowpass(b->dark.tap, v->dark_hz, rate);
    line_place(b, &b->in, 0);
    b->span = b->low.len + 2 * b->front.half + 1;
    for (int s = 0; s < SC_ROOM_STAGES; ++s) {
        for (int k = 0; k < SC_ROOM_WAYS; ++k)
            line_place(b, &b->scatter[s][k], ms_frames(v->scatter_ms[s] * k_way[(k + s) % SC_ROOM_WAYS], rate));
        b->span += ms_frames(v->scatter_ms[s], rate);
    }
    const float length = v->segment_ms * size, first = v->first_ms * size, fall = v->fall_s * size;
    for (int s = 0; s < SC_ROOM_SEGMENTS; ++s) {
        const float start = s ? 0.0f : first, before = s ? first + (float)s * length : 0.0f;
        for (int k = 0; k < SC_ROOM_TAPS; ++k) {
            tap_place(&b->mid[s][k], k_mid[s][k], start, length, before, fall, rate);
            tap_place(&b->side[s][k], k_side[s][k], start, length, before, fall, rate);
        }
        line_place(b, &b->late[s], ms_frames(start + length, rate));
        b->span += b->late[s].delay + 2 * b->dark.half;
    }
    even_out(b->mid, 2.0f * v->level); /* one way of four carries a quarter of the power */
    even_out(b->side, 2.0f * v->level);
}

/* Frames the largest voicing takes. */
static int32_t bank_frames(bool kit, uint32_t rate)
{
    int32_t most = 0;
    for (int e = 0; e < SC_ENGINE_COUNT; ++e) {
        sc_room_bank b;
        b.ring_mem = NULL;
        bank_setup(&b, (uint8_t)e, kit, rate);
        most = b.size > most ? b.size : most;
    }
    return most;
}

size_t sc__room_floats(uint32_t rate)
{
    return (size_t)2 * (size_t)bank_frames(false, rate) + (size_t)bank_frames(true, rate);
}

void sc__room_init(sc_room *r, float *mem, uint32_t rate)
{
    const size_t one = (size_t)bank_frames(false, rate);
    memset(r, 0, sizeof *r);
    r->bank[0].ring_mem = mem;
    r->bank[1].ring_mem = mem + one;
    r->kit.ring_mem = mem + 2 * one;
    r->duck_fall = 1.0f - 1000.0f / (DUCK_FALL_MS * (float)rate);
    r->duck_step = 1000.0f / (DUCK_MOVE_MS * (float)rate);
}

void sc__room_clear(sc_room *r)
{
    bank_clear(&r->bank[0]);
    bank_clear(&r->bank[1]);
    bank_clear(&r->kit);
    r->duck_env = r->duck = 0.0f;
}

/* ---- Who sends, and which room --------------------------------------------------------------- */

static bool sends(const sc_song *song, int seat)
{
    const sc_seat *st = &song->seats[seat];
    return st->enabled && !st->muted && st->level > 0.0f && sc__seat_room(song, seat) > 0.0f;
}

/* The chip whose room it is, as for the echo; -1 when nobody in `seats` sends. Without a chords
 * seat it is the first sender that is not the drums, so that the band's room is the same with the
 * drummer in or out; the drums choose only when nobody else sends. */
static int room_engine(const sc_song *song, uint8_t seats)
{
    int first = -1, drums = -1;
    bool heard = false;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (!sends(song, i))
            continue;
        if (song->seats[i].role == SC_SEAT_DRUMS)
            drums = drums < 0 ? i : drums;
        else if (first < 0)
            first = i;
        heard = heard || ((seats >> i) & 1u) != 0;
    }
    if (!heard)
        return -1;
    const int chords = sc_song_find_seat(song, SC_SEAT_CHORDS);
    const uint8_t engine = song->seats[chords >= 0 ? chords : first >= 0 ? first : drums].patch.engine;
    return engine < SC_ENGINE_COUNT ? engine : SC_ENGINE_CHIP;
}

static int64_t span_of(int engine, bool kit, uint32_t rate)
{
    if (engine < 0)
        return 0;
    sc_room_bank b;
    b.ring_mem = NULL;
    bank_setup(&b, (uint8_t)engine, kit, rate);
    return b.span;
}

int64_t sc__room_span(const sc_song *song, uint8_t seats, uint32_t rate)
{
    return span_of(room_engine(song, seats), false, rate);
}

int64_t sc__room_kit_span(const sc_song *song, uint32_t rate)
{
    const int seat = sc_song_find_seat(song, SC_SEAT_DRUMS);
    return seat < 0 ? 0 : span_of(room_engine(song, (uint8_t)(1u << seat)), true, rate);
}

static bool set_to(const sc_room_bank *b, int engine)
{
    return b->size > 0 && b->engine == engine;
}

void sc__room_sync(sc_room *r, const sc_song *song, uint32_t rate, bool stem)
{
    const int want = room_engine(song, 0xFFu);
    if (want < 0)
        return; /* what is in it rings out */
    const int32_t fade = (int32_t)(rate * CHANGE_FADE_MS / 1000u);
    sc_room_bank *b = &r->bank[r->cur], *other = &r->bank[r->cur ^ 1u];
    if (!set_to(b, want) && other->fade_len == 0) {
        if (b->ring == 0) {
            bank_setup(b, (uint8_t)want, false, rate);
        } else if (other->ring == 0) {
            bank_setup(other, (uint8_t)want, false, rate);
            r->cur ^= 1u;
        } else if (set_to(other, want)) {
            r->cur ^= 1u;
        } else {
            other->fade_len = other->fade_left = fade;
        }
    }
    if (stem && !set_to(&r->bank[r->cur ^ 1u], r->bank[r->cur].engine))
        bank_setup(&r->bank[r->cur ^ 1u], (uint8_t)want, false, rate);
    if (!set_to(&r->kit, want) && r->kit.fade_len == 0) {
        if (r->kit.ring == 0)
            bank_setup(&r->kit, (uint8_t)want, true, rate);
        else
            r->kit.fade_len = r->kit.fade_left = fade;
    }
}

int64_t sc__room_next(const sc_room *r)
{
    const sc_room_bank *other = &r->bank[r->cur ^ 1u];
    const int64_t a = other->fade_len ? other->fade_left : INT64_MAX;
    const int64_t b = r->kit.fade_len ? r->kit.fade_left : INT64_MAX;
    return a < b ? a : b;
}

bool sc__room_ringing(const sc_room *r)
{
    return r->bank[0].ring > 0 || r->bank[1].ring > 0 || r->kit.ring > 0;
}

/* ---- Lines --------------------------------------------------------------------------------------- */

static void put(const sc_room_bank *b, const sc_room_line *l, const float *x, int32_t n)
{
    int32_t at = b->pos + l->at;
    if (at >= b->size)
        at -= b->size;
    const int32_t run = b->size - at < n ? b->size - at : n;
    memcpy(b->ring_mem + at, x, (size_t)run * sizeof(float));
    if (run < n)
        memcpy(b->ring_mem, x + run, (size_t)(n - run) * sizeof(float));
}

/* Finds n frames of a line, the first written `back` frames before the block it is in now (which
 * has been put already): `skip` of them are from before it was emptied, then two runs. */
typedef struct span2 { int32_t skip, run; const float *x; } span2;

static span2 find(const sc_room_bank *b, const sc_room_line *l, int32_t back, int32_t n)
{
    span2 s;
    s.skip = back > b->age ? back - b->age : 0;
    if (s.skip > n)
        s.skip = n;
    int32_t at = b->pos + l->at - back + s.skip;
    if (at >= b->size)
        at -= b->size;
    if (at < 0)
        at += b->size;
    s.x = b->ring_mem + at;
    s.run = b->size - at < n - s.skip ? b->size - at : n - s.skip;
    return s;
}

static void get(const sc_room_bank *b, const sc_room_line *l, int32_t back, float *out, int32_t n)
{
    const span2 s = find(b, l, back, n);
    for (int32_t i = 0; i < s.skip; ++i)
        out[i] = 0.0f;
    memcpy(out + s.skip, s.x, (size_t)s.run * sizeof(float));
    const int32_t done = s.skip + s.run;
    if (done < n)
        memcpy(out + done, b->ring_mem, (size_t)(n - done) * sizeof(float));
}

static void add(const sc_room_bank *b, const sc_room_line *l, const sc_room_tap *t, float *out, int32_t n)
{
    const span2 s = find(b, l, t->back, n);
    const float g = t->gain;
    for (int32_t i = 0; i < s.run; ++i)
        out[s.skip + i] += g * s.x[i];
    const int32_t done = s.skip + s.run;
    for (int32_t i = done; i < n; ++i)
        out[i] += g * b->ring_mem[i - done];
}

/* A line low-passed, `back` frames ago and as late again as the filter looks ahead. */
static void get_soft(const sc_room_bank *b, const sc_room_line *l, int32_t back, const sc_room_lp *lp,
                     float *window, float *out, int32_t n)
{
    const int32_t half = lp->half;
    get(b, l, back + 2 * half, window, n + 2 * half);
    const float *x = window + half;
    for (int32_t i = 0; i < n; ++i)
        out[i] = lp->tap[0] * x[i];
    for (int32_t j = 1; j <= half; ++j) {
        const float t = lp->tap[j];
        const float *lo = x - j, *hi = x + j;
        for (int32_t i = 0; i < n; ++i)
            out[i] += t * (lo[i] + hi[i]);
    }
}

/* One stage of the scatter: four delays, then each way becomes a sum and difference of all. */
static void scatter(const sc_room_bank *b, const sc_room_line line[SC_ROOM_WAYS],
                    float way[SC_ROOM_WAYS][SC_ROOM_BLOCK], int32_t n)
{
    for (int k = 0; k < SC_ROOM_WAYS; ++k) {
        put(b, &line[k], way[k], n);
        get(b, &line[k], line[k].delay, way[k], n);
    }
    for (int32_t i = 0; i < n; ++i) {
        const float p = way[0][i] + way[1][i], q = way[0][i] - way[1][i];
        const float s = way[2][i] + way[3][i], d = way[2][i] - way[3][i];
        way[0][i] = 0.5f * (p + s);
        way[1][i] = 0.5f * (q + d);
        way[2][i] = 0.5f * (p - s);
        way[3][i] = 0.5f * (q - d);
    }
}

/* Runs a bank for n frames and adds its return to `wet`, and to `side` unless it is NULL. `x` is
 * what was sent, NULL = nothing; it is used up. */
static void bank_run(sc_room *r, sc_room_bank *b, float *x, float *wet, float *side, int32_t n)
{
    static const float k_zero[SC_ROOM_BLOCK] = { 0.0f };
    int32_t some = -1, loud = -1; /* last frames that are not zero, and that can be heard */
    for (int32_t i = 0; x && i < n; ++i) {
        if (x[i] != 0.0f)
            some = i;
        if (fabsf(x[i]) > AUDIBLE)
            loud = i;
    }
    if (b->size == 0 || (some < 0 && b->carry == 0))
        return;
    if (b->carry == 0)
        b->pos = b->age = 0; /* empty: start over */

    const sc_room_line *from = &b->in;
    float *way0 = r->way[0];
    if (x)
        memcpy(way0, x, (size_t)n * sizeof(float));
    else
        memcpy(way0, k_zero, (size_t)n * sizeof(float));
    sc__side_process(&b->low, way0, (uint32_t)n);
    put(b, &b->in, way0, n);
    if (b->stages) {
        get_soft(b, &b->in, 0, &b->front, r->window, way0, n);
        for (int32_t i = 0; i < n; ++i)
            r->way[1][i] = r->way[2][i] = r->way[3][i] = way0[i] *= 0.5f;
        for (int s = 0; s < b->stages; ++s)
            scatter(b, b->scatter[s], r->way, n);
        for (int s = 0; s < SC_ROOM_SEGMENTS; ++s) {
            put(b, &b->late[s], way0, n);
            if (s + 1 < SC_ROOM_SEGMENTS)
                get_soft(b, &b->late[s], b->late[s].delay, &b->dark, r->window, way0, n);
        }
        from = b->late;
    }
    for (int s = 0; s < (b->stages ? SC_ROOM_SEGMENTS : 1); ++s)
        for (int k = 0; k < b->taps; ++k) {
            add(b, &from[s], &b->mid[s][k], wet, n);
            if (side)
                add(b, &from[s], &b->side[s][k], side, n);
        }

    b->pos = b->pos + n < b->size ? b->pos + n : b->pos + n - b->size;
    b->age = b->age + n < b->size ? b->age + n : b->size;
    b->carry = some >= 0 ? b->span - (n - 1 - some) : b->carry > n ? b->carry - n : 0;
    b->ring = loud >= 0 ? b->span - (n - 1 - loud) : b->ring > n ? b->ring - n : 0;
}

static void fade(sc_room_bank *b, float *x, int32_t n)
{
    const float step = 1.0f / (float)b->fade_len;
    for (int32_t i = 0; i < n; ++i)
        x[i] *= (float)(b->fade_left - i) * step;
}

static void fade_on(sc_room_bank *b, int32_t n)
{
    if (b->fade_len && (b->fade_left -= n) <= 0)
        bank_clear(b);
}

static void kit_run(sc_room *r, const sc_room_job *job, int32_t n)
{
    float wet[SC_ROOM_BLOCK] = { 0.0f }, side[SC_ROOM_BLOCK] = { 0.0f };
    bank_run(r, &r->kit, job->kit ? r->kit_in : NULL, wet, job->wide ? side : NULL, n);
    for (int32_t i = 0; i < n; ++i) {
        const float key = job->kit ? fabsf(job->kit[i]) : 0.0f;
        r->duck_env *= r->duck_fall;
        if (key > r->duck_env)
            r->duck_env = key;
        const float to = r->duck_env * DUCK_KEY < 1.0f ? r->duck_env * DUCK_KEY : 1.0f;
        const float d = to - r->duck;
        r->duck = d > r->duck_step ? r->duck + r->duck_step : d < -r->duck_step ? r->duck - r->duck_step : to;
        const float g = 1.0f - DUCK_DEPTH * r->duck;
        wet[i] *= KIT_LEVEL * g;
        side[i] *= KIT_LEVEL * g;
    }
    if (r->kit.fade_len) {
        fade(&r->kit, wet, n);
        fade(&r->kit, side, n);
    }
    for (int k = 0; k < (job->stem && job->kit_stem ? 2 : 1); ++k)
        for (int32_t i = 0; i < n; ++i) {
            r->wet[k][i] += wet[i];
            if (job->wide)
                r->side[k][i] += side[i];
        }
    fade_on(&r->kit, n);
}

bool sc__room_process(sc_room *r, const sc_room_job *job)
{
    const int32_t n = (int32_t)job->len;
    sc_room_bank *b = &r->bank[r->cur], *other = &r->bank[r->cur ^ 1u];
    if (!job->kit && r->kit.carry == 0)
        r->duck_env = r->duck = 0.0f;
    if (!job->fed && !job->kit && b->carry == 0 && other->carry == 0 && r->kit.carry == 0) {
        fade_on(other, n);
        fade_on(&r->kit, n);
        return false;
    }
    for (int k = 0; k < (job->stem ? 2 : 1); ++k) {
        memset(r->wet[k], 0, job->len * sizeof(float));
        if (job->wide)
            memset(r->side[k], 0, job->len * sizeof(float));
    }
    float *wet = r->wet[job->stem ? 1 : 0], *side = job->wide ? r->side[job->stem ? 1 : 0] : NULL;
    bank_run(r, other, job->stem && job->fed ? r->in[1] : NULL, wet, side, n);
    if (other->fade_len) {
        fade(other, wet, n);
        if (side)
            fade(other, side, n);
        fade_on(other, n);
    }
    bank_run(r, b, job->fed ? r->in[0] : NULL, r->wet[0], job->wide ? r->side[0] : NULL, n);
    if (job->kit || r->kit.carry > 0)
        kit_run(r, job, n);
    else
        fade_on(&r->kit, n);
    return true;
}
