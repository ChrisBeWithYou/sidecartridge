/* The band's one shared echo: tempo-synced repeats, each darker than the one before.
 *
 * Every seat sends as much of itself as sc_seat.echo says, or what the song's SPACE makes of it
 * (sc_amounts.c), after its level, so a seat that is
 * muted stops feeding it and what it played before rings out. The repeats go back into the
 * mix ahead of the limiter. In a wide mix they come from alternating sides: each one stands
 * where the voicing puts it and is not moved again on its way to the next. In mono they are all
 * there and as loud as ever (sc_stereo.h).
 *
 * There is no feedback loop. Each repeat has a line of its own and is the low-passed one
 * before it, a delay later:
 *
 *   sent -> [line 0] -delay, low-pass-> repeat 1 -> [line 1] -delay, low-pass-> repeat 2 ...
 *
 * It sounds the same as a loop, and it forgets: after repeats * delay nothing is left of a
 * note, down to the last bit. That is what makes a pass of the loop equal to the one before
 * it, a file print equal to a live one, and an echo that always ends. The low-pass is a short
 * symmetric FIR, which forgets too and leaves every repeat exactly on its frame.
 *
 * Voicing. The band has one echo, so one engine voices it: that of the first enabled chords
 * seat, since the progression comes first and the other seats usually share its engine; with
 * no chords seat, that of the first enabled seat that sends anything.
 *
 * Time. The delay is a dotted 8th, or one beat when the song is swung (a dotted 8th would fall
 * beside swung 8ths; a beat always lands on the groove). It is worked out from ticks like
 * every other time. All repeats together last a bar at most, and SC_ECHO_SPAN_S at most: a slow
 * song takes half the division, and half again if need be.
 *
 * Hardware mode (sc_hardware.c). When the engine that voices the echo is an old chip, the echo is what
 * such a chip could do about it: a second channel that plays the line again, late and quieter. One
 * repeat, at the same delay as ever; not filtered, since a channel does not get duller by being late;
 * and wired to the other side of whoever played it, for a seat in the centre to the right. It is the
 * first repeat of the chain above with an open filter. The line of the second repeat is free then, and
 * carries what was sent once more, each seat times its place, so seats on both sides can share it.
 * How much is sent stays with sc_seat.echo and SPACE; k_again says how loud that comes back.
 *
 * Changes. A song that arrives with another tempo, engine or mode takes the second bank of lines,
 * empty, while the first plays out its repeats as they were. If that one is still busy with an
 * earlier change it is faded first and the change waits those few milliseconds.
 * Another width keeps the lines. The places of hardware mode are written for the width of the song
 * (sc__hardware_full), so those that still wait are rewritten once for the new one: a pass over one delay
 * per bank, two seconds at the very most. What is read goes from the old fit to the new as the seats do.
 */
#include "sc_echo.h"
#include "sc_internal.h"

#include <math.h>
#include <string.h>

#define SWUNG_PCT     54       /* from here on the off-beats are clearly late */
#define CHANGE_FADE_MS 10
#define AUDIBLE       1.0e-5f  /* -100 dB: below this a line counts as silent */

_Static_assert(SC_ECHO_BLOCK == SC_CHUNK, "one span of the engine per call");

typedef struct voicing {
    uint8_t repeats;   /* at most SC_ECHO_MAX_REPEATS */
    float   level;     /* first repeat of a seat that sends everything */
    float   feedback;
    float   cutoff_hz; /* -3 dB after one repeat; after n of them about 1/sqrt(n) of it */
    float   place[SC_ECHO_MAX_REPEATS]; /* of each repeat at full width, -1 left .. 1 right */
} voicing;

static const voicing k_voicing[SC_ENGINE_COUNT] = {
    [SC_ENGINE_CHIP] = { 3, 0.50f, 0.50f, 9000.0f, /* a note played again, quieter: few, plain */
                         { 0.7f, -0.7f, 0.7f } },                 /* there and back */
    [SC_ENGINE_FM]   = { 5, 0.55f, 0.55f, 3500.0f, /* sinks into the dark */
                         { 0.3f, -0.45f, 0.6f, -0.75f, 0.9f } },  /* and drifts apart */
    [SC_ENGINE_WAVE] = { 5, 0.55f, 0.62f, 7000.0f, /* clear and long */
                         { 0.9f, -0.9f, 0.8f, -0.8f, 0.7f } },    /* wide from the first */
    [SC_ENGINE_SID]  = { 4, 0.52f, 0.55f, 5000.0f, /* a note played again, a shade darker */
                         { 0.5f, -0.6f, 0.7f, -0.8f } },          /* a little further each time */
    [SC_ENGINE_QUAD] = { 3, 0.45f, 0.45f, 11000.0f, /* the note again, quieter, and nothing else */
                         { -0.6f, 0.6f, -0.6f } },                /* one side, then the other */
    [SC_ENGINE_SAMPLER] = { 5, 0.55f, 0.66f, 4200.0f, /* its own echo: it feeds back a lot and gets duller each time */
                         { 0.4f, -0.4f, 0.5f, -0.5f, 0.6f } },
    [SC_ENGINE_DISC] = { 4, 0.45f, 0.58f, 8000.0f, /* clear, and lower than most: the hall is there as well */
                         { 0.8f, -0.8f, 0.6f, -0.6f } },
    [SC_ENGINE_OPL]  = { 4, 0.52f, 0.52f, 5000.0f, /* between the note again and the dark of the other FM */
                         { 0.4f, -0.5f, 0.6f, -0.7f } },
    [SC_ENGINE_CART] = { 4, 0.46f, 0.56f, 3400.0f, /* dull, as if from behind a hill */
                         { 0.7f, -0.6f, 0.5f, -0.4f } }
};

/* The one repeat of hardware mode. Styles send 20 to 45, which puts it 9 to 16 dB under the note, and
 * it stays under it when a seat sends everything. No cutoff: not filtered. An engine without the mode
 * (sc_engine_has_hardware) has no line here. */
static const voicing k_again[SC_ENGINE_COUNT] = {
    [SC_ENGINE_CHIP] = { 1, 0.75f, 0.0f, 0.0f, { 0.0f } },
    [SC_ENGINE_FM]   = { 1, 0.75f, 0.0f, 0.0f, { 0.0f } },
    [SC_ENGINE_SID]  = { 1, 0.75f, 0.0f, 0.0f, { 0.0f } },
    [SC_ENGINE_QUAD] = { 1, 0.75f, 0.0f, 0.0f, { 0.0f } },
    [SC_ENGINE_OPL]  = { 1, 0.75f, 0.0f, 0.0f, { 0.0f } }
};

/* ---- Working it out ------------------------------------------------------------ */

static uint32_t line_memory(uint32_t rate) /* one bank */
{
    return SC_ECHO_SPAN_S * rate +
           SC_ECHO_MAX_REPEATS * (uint32_t)(SC_ECHO_MAX_HALF + SC_ECHO_BLOCK);
}

size_t sc__echo_floats(uint32_t rate)
{
    return (size_t)2 * line_memory(rate);
}

void sc__echo_init(sc_echo *ec, float *mem, uint32_t rate, float step)
{
    memset(ec, 0, sizeof *ec);
    ec->full = ec->bank[0].fit = ec->bank[1].fit = 1.0f;
    ec->step = step;
    ec->bank[0].mem = mem;
    ec->bank[1].mem = mem + line_memory(rate);
}

static bool sends(const sc_song *song, int seat)
{
    const sc_seat *st = &song->seats[seat];
    return st->enabled && !st->muted && st->level > 0.0f && sc__seat_echo(song, seat) > 0.0f;
}

/* The low-pass: a bump (1 - (j / w)^2)^2, close to a Gaussian. Plain arithmetic only, so every
 * platform gets the same taps. */
int32_t sc__echo_lowpass(float tap[SC_ECHO_MAX_HALF + 1], float cutoff_hz, uint32_t rate)
{
    double w = 0.3506 * (double)rate / (double)cutoff_hz, sum = 0.0, t[SC_ECHO_MAX_HALF + 1] = { 0.0 };
    if (w < 1.2)
        w = 1.2; /* low rates: always a little darker */
    int half = 0;
    for (int j = 0; j <= SC_ECHO_MAX_HALF && (double)j < w; ++j) {
        const double x = (double)j / w, y = 1.0 - x * x;
        t[j] = y * y;
        sum += j ? 2.0 * t[j] : t[j];
        half = j;
    }
    for (int j = 0; j <= half; ++j)
        tap[j] = (float)(t[j] / sum);
    return half;
}

bool sc__echo_config(const sc_song *song, uint8_t seats, uint32_t rate, sc_echo_cfg *out)
{
    int first = -1;
    bool heard = false;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (!sends(song, i))
            continue;
        if (first < 0)
            first = i;
        heard = heard || ((seats >> i) & 1u) != 0;
    }
    if (!heard)
        return false;
    const int chords = sc_song_find_seat(song, SC_SEAT_CHORDS);
    uint8_t engine = song->seats[chords >= 0 ? chords : first].patch.engine;
    const bool hard = sc__hardware_engine(song, engine);
    if (engine >= SC_ENGINE_COUNT)
        engine = SC_ENGINE_CHIP;
    const voicing *v = hard ? &k_again[engine] : &k_voicing[engine];

    int64_t ticks = song->swing_pct >= SWUNG_PCT ? SC_PPQ : 3 * SC_TICKS_PER_16;
    int repeats = (int)(SC_TICKS_PER_BAR / ticks);
    if (repeats > v->repeats)
        repeats = v->repeats;
    const int lines = hard ? 2 : repeats;
    while (sc__tick_frames(song, rate, ticks) * lines > (int64_t)SC_ECHO_SPAN_S * rate)
        ticks /= 2;

    memset(out, 0, sizeof *out);
    out->delay = (int32_t)sc__tick_frames(song, rate, ticks);
    out->repeats = (uint8_t)repeats;
    out->engine = engine;
    out->hard = hard ? 1u : 0u;
    out->level = v->level;
    out->feedback = v->feedback;
    return true;
}

int64_t sc__echo_span(const sc_echo_cfg *c)
{
    return (int64_t)c->repeats * (c->delay + SC_ECHO_MAX_HALF);
}

/* ---- Lines ----------------------------------------------------------------------- */

static void bank_clear(sc_echo_bank *b)
{
    b->pos = b->age = b->carry = b->ring = 0;
    b->fade_len = b->fade_left = 0;
    b->fit = 1.0f;
}

static void bank_setup(sc_echo_bank *b, const sc_echo_cfg *want, uint32_t rate)
{
    bank_clear(b);
    b->cfg = *want;
    if (want->hard)
        b->cfg.tap[0] = 1.0f; /* and half stays 0: every sample as it was */
    else
        b->cfg.half = (uint8_t)sc__echo_lowpass(b->cfg.tap, k_voicing[want->engine].cutoff_hz, rate);
    b->len = want->delay + SC_ECHO_MAX_HALF + SC_ECHO_BLOCK;
}

static bool same(const sc_echo_cfg *a, const sc_echo_cfg *b)
{
    return a->delay == b->delay && a->repeats == b->repeats && a->engine == b->engine &&
           a->hard == b->hard;
}

void sc__echo_clear(sc_echo *ec)
{
    bank_clear(&ec->bank[0]);
    bank_clear(&ec->bank[1]);
}

float sc__echo_refit(sc_echo *ec, const sc_song *song)
{
    const float full = sc__hardware_full(song), by = full / ec->full;
    if (full == ec->full)
        return 1.0f;
    for (int k = 0; k < 2; ++k) {
        sc_echo_bank *b = &ec->bank[k];
        if (!b->cfg.hard || b->carry == 0)
            continue;
        float *const line = b->mem + (size_t)b->len;
        const int32_t n = b->age < b->cfg.delay ? b->age : b->cfg.delay; /* older ones have been read */
        const int32_t from = b->pos - n;
        for (int32_t i = from < 0 ? 0 : from; i < b->pos; ++i)
            line[i] *= by;
        for (int32_t i = from + b->len; i < b->len; ++i)
            line[i] *= by;
        b->fit /= by;
    }
    ec->full = full;
    return by;
}

void sc__echo_sync(sc_echo *ec, const sc_song *song, uint32_t rate, bool stem)
{
    sc_echo_cfg want;
    if (!sc__echo_config(song, 0xFFu, rate, &want))
        return; /* nothing sent from now on: what is in the lines rings out */
    sc_echo_bank *b = &ec->bank[ec->cur], *other = &ec->bank[ec->cur ^ 1u];
    if (!same(&b->cfg, &want) && other->fade_len == 0) { /* else: wait until it has faded */
        if (b->ring == 0) {
            bank_setup(b, &want, rate);
        } else if (other->ring == 0) {
            bank_setup(other, &want, rate);
            ec->cur ^= 1u;
        } else if (same(&other->cfg, &want)) {
            ec->cur ^= 1u; /* changed back before its repeats were over */
        } else {
            other->fade_len = other->fade_left = (int32_t)(rate * CHANGE_FADE_MS / 1000u);
        }
    }
    /* Prints start from empty lines and keep their song, so the other bank is free. */
    if (stem && !same(&ec->bank[ec->cur ^ 1u].cfg, &ec->bank[ec->cur].cfg))
        bank_setup(&ec->bank[ec->cur ^ 1u], &want, rate);
}

int64_t sc__echo_next(const sc_echo *ec)
{
    const sc_echo_bank *other = &ec->bank[ec->cur ^ 1u];
    return other->fade_len ? other->fade_left : INT64_MAX;
}

bool sc__echo_ringing(const sc_echo *ec)
{
    return ec->bank[0].ring > 0 || ec->bank[1].ring > 0;
}

/* Copies n frames of a line, beginning `back` frames before the next one to be written. */
static void line_get(const sc_echo_bank *b, const float *line, int32_t back, float *out, int32_t n)
{
    int32_t i = 0;
    for (; i < n && back - i > b->age; ++i)
        out[i] = 0.0f; /* from before the lines were emptied */
    if (i == n)
        return;
    int32_t at = b->pos - back + i;
    if (at < 0)
        at += b->len;
    const int32_t left = n - i, run = b->len - at < left ? b->len - at : left;
    memcpy(out + i, line + at, (size_t)run * sizeof(float));
    if (run < left)
        memcpy(out + i + run, line, (size_t)(left - run) * sizeof(float));
}

static void line_put(const sc_echo_bank *b, float *line, const float *x, int32_t n)
{
    const int32_t run = b->len - b->pos < n ? b->len - b->pos : n;
    memcpy(line + b->pos, x, (size_t)run * sizeof(float));
    if (run < n)
        memcpy(line, x + run, (size_t)(n - run) * sizeof(float));
}

static float fit_next(float fit, float step)
{
    if (fit < 1.0f)
        return fit + step < 1.0f ? fit + step : 1.0f;
    return fit - step > 1.0f ? fit - step : 1.0f;
}

/* The same for the repeat of hardware mode; its place goes to `hard` unless that is NULL. */
static void hard_read(const sc_echo_bank *b, float *window, float *wet, float *hard, int32_t n, float step)
{
    const float gain = b->cfg.level;
    line_get(b, b->mem, b->cfg.delay, window, n);
    for (int32_t i = 0; i < n; ++i)
        wet[i] += gain * window[i];
    if (!hard)
        return;
    line_get(b, b->mem + (size_t)b->len, b->cfg.delay, window, n);
    float fit = b->fit;
    for (int32_t i = 0; i < n && fit != 1.0f; ++i) {
        fit = fit_next(fit, step);
        window[i] *= fit;
    }
    for (int32_t i = 0; i < n; ++i)
        hard[i] += gain * window[i];
}

/* Adds the repeats of the next n frames to `wet`, and what they add to the side to `side` unless
 * it is NULL. The delay is longer than any span, so they
 * depend only on what has been written already. */
static void bank_read(sc_echo_bank *b, float *window, float *wet, float *side, int32_t n)
{
    const sc_echo_cfg *c = &b->cfg;
    const int32_t half = c->half;
    float r[SC_ECHO_BLOCK];
    for (int k = 1; k <= c->repeats; ++k) {
        line_get(b, b->mem + (size_t)(k - 1) * (size_t)b->len, c->delay + half, window,
                 n + 2 * half);
        const float *x = window + half;
        const float gain = k == 1 ? c->level : c->feedback;
        for (int32_t i = 0; i < n; ++i)
            r[i] = c->tap[0] * x[i];
        for (int32_t j = 1; j <= half; ++j) {
            const float t = c->tap[j];
            const float *lo = x - j, *hi = x + j;
            for (int32_t i = 0; i < n; ++i)
                r[i] += t * (lo[i] + hi[i]);
        }
        for (int32_t i = 0; i < n; ++i) {
            r[i] *= gain;
            wet[i] += r[i];
        }
        if (side) {
            const float place = k_voicing[c->engine].place[k - 1];
            for (int32_t i = 0; i < n; ++i)
                side[i] -= place * r[i]; /* the side is what the left has more of */
        }
        if (k < c->repeats)
            line_put(b, b->mem + (size_t)k * (size_t)b->len, r, n);
    }
}

bool sc__echo_read(sc_echo *ec, uint32_t len, bool stem, bool wide)
{
    sc_echo_bank *b = &ec->bank[ec->cur], *other = &ec->bank[ec->cur ^ 1u];
    const int32_t n = (int32_t)len;
    if (b->carry == 0 && other->carry == 0)
        return false;
    ec->hard_out = wide && ((b->carry > 0 && b->cfg.hard) || (other->carry > 0 && other->cfg.hard));
    for (int k = 0; k < (stem ? 2 : 1); ++k) {
        memset(ec->wet[k], 0, len * sizeof(float));
        if (wide)
            memset(ec->side[k], 0, len * sizeof(float));
        if (ec->hard_out)
            memset(ec->hard[k], 0, len * sizeof(float));
    }
    if (other->carry > 0) {
        float *wet = ec->wet[stem ? 1 : 0], *side = wide ? ec->side[stem ? 1 : 0] : NULL;
        float *hard = ec->hard_out ? ec->hard[stem ? 1 : 0] : NULL;
        if (other->cfg.hard)
            hard_read(other, ec->window, wet, hard, n, ec->step / ec->full);
        else
            bank_read(other, ec->window, wet, side, n);
        if (other->fade_len) {
            const float step = 1.0f / (float)other->fade_len;
            for (int32_t i = 0; i < n; ++i)
                wet[i] *= (float)(other->fade_left - i) * step;
            for (int32_t i = 0; side && i < n; ++i)
                side[i] *= (float)(other->fade_left - i) * step;
            for (int32_t i = 0; hard && i < n; ++i)
                hard[i] *= (float)(other->fade_left - i) * step;
        }
    }
    if (b->carry > 0 && b->cfg.hard)
        hard_read(b, ec->window, ec->wet[0], ec->hard_out ? ec->hard[0] : NULL, n, ec->step / ec->full);
    else if (b->carry > 0)
        bank_read(b, ec->window, ec->wet[0], wide ? ec->side[0] : NULL, n);
    return true;
}

/* `x`: what was sent in this span, NULL = nothing; `placed`: the same for the side, for a hard bank. */
static void bank_write(sc_echo_bank *b, const float *x, const float *placed, int32_t n)
{
    static const float k_zero[SC_ECHO_BLOCK] = { 0.0f };
    int32_t some = -1, loud = -1; /* last frames that are not zero, and that can be heard */
    for (int32_t i = 0; x && i < n; ++i) {
        if (x[i] != 0.0f || (b->cfg.hard && placed[i] != 0.0f))
            some = i;
        if (fabsf(x[i]) > AUDIBLE || (b->cfg.hard && fabsf(placed[i]) > AUDIBLE))
            loud = i;
    }
    if (b->carry == 0) {
        if (some < 0)
            return;
        b->pos = b->age = 0; /* empty lines: start them over */
        for (int k = 1; k < b->cfg.repeats; ++k)
            memset(b->mem + (size_t)k * (size_t)b->len, 0, (size_t)n * sizeof(float));
    }
    line_put(b, b->mem, x ? x : k_zero, n);
    if (b->cfg.hard)
        line_put(b, b->mem + (size_t)b->len, x ? placed : k_zero, n);
    b->pos = b->pos + n < b->len ? b->pos + n : b->pos + n - b->len;
    b->age = b->age + n < b->len ? b->age + n : b->len;

    const int32_t span = (int32_t)sc__echo_span(&b->cfg) + 1;
    b->carry = some >= 0 ? span - (n - 1 - some) : b->carry > n ? b->carry - n : 0;
    b->ring = loud >= 0 ? span - (n - 1 - loud) : b->ring > n ? b->ring - n : 0;
}

void sc__echo_write(sc_echo *ec, uint32_t len, bool fed, bool stem)
{
    sc_echo_bank *b = &ec->bank[ec->cur], *other = &ec->bank[ec->cur ^ 1u];
    if (b->len > 0)
        bank_write(b, fed ? ec->in[0] : NULL, ec->in_side[0], (int32_t)len);
    if (other->len > 0)
        bank_write(other, fed && stem ? ec->in[1] : NULL, ec->in_side[1], (int32_t)len);
    for (int k = 0; k < 2; ++k) /* heard or not, so that it never depends on where a span ends */
        for (uint32_t i = 0; i < len && ec->bank[k].fit != 1.0f; ++i)
            ec->bank[k].fit = fit_next(ec->bank[k].fit, ec->step / ec->full);
    if (other->fade_len) {
        other->fade_left -= (int32_t)len;
        if (other->fade_left <= 0)
            bank_clear(other);
    }
}
