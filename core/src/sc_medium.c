/* What tape and record have in common: when they are in the signal, how their settings move, and the
 * noise they make. What they do to the sound is in sc_tape.c and sc_vinyl.c.
 *
 * Place. On the whole mix, behind everything else and ahead of the limiter, which stays the last
 * word on peaks: first the tape, then the record, the way music got onto one. So the record's
 * crackle does not waver with the tape and is not rounded off by it.
 *
 *   mix -> side low cut -> TAPE -> VINYL -> width, limiter
 *
 * Middle and side. Both get the same treatment at the same moment. Where something is not linear
 * only the middle decides, and noise has one source for the middle and another for the side
 * (sc_stereo.h), so the mono sum of a wide mix is the mono mix here too. A stem gets what the whole
 * mix gets, sample by sample, so stems still add up. Noise belongs to nobody, so one stem carries
 * it: that of the first seat heard.
 *
 * Time. Everything that moves is read off the position in the loop, in whole turns per loop or by
 * hash. Settings are worked out at the ends of cells of SC_MEDIUM_CELL frames, counted from the
 * start of the loop, so neither a pass nor a block size makes a difference.
 *
 * Changes. New settings are reached in a straight line over RAMP cells. When the medium holds nothing
 * and nothing sounds they apply at once, so a print and the first pass after PLAY are not shaped by
 * what was before.
 *
 * Noise is there from the first frame the band plays and falls away when it stops. In the
 * pre-roll of a print it runs if the band does, unheard, so a print begins inside it. Which noise it
 * is depends on the take: ticks, surface and hiss are drawn anew. How the record turns and the tape
 * wavers does not, since a print counts on where they are at the downbeat.
 *
 * One-shots. A slice is a loop of its own that is played once: it starts on the hit, so the tape has
 * its shortest delay there and no tick is cut in two by the start of a slice. Each draws its own
 * noise, or every pad would crackle alike (sc_print_file.c).
 *
 * Forgetting. The filters are recursive, and like those of sc_tone.c they lose the pass before long
 * before a loop is over. After `hold` frames of silence with no noise they are set to true zero. */
#include "sc_medium.h"
#include "sc_internal.h"
#include "band/band_takes.h"

#include <string.h>

#define RAMP       16      /* cells: about 20 ms */
#define HOLD_MS    250
#define NOISE_MS   250.0f

void sc__medium_init(sc_medium *m, uint32_t rate)
{
    memset(m, 0, sizeof *m);
    m->hold = (int32_t)(rate * HOLD_MS / 1000u);
    m->noise_fall = 1000.0f / (NOISE_MS * (float)rate);
    m->amount = -1.0f;
    m->rest = 1;
}

void sc__medium_clear(sc_medium *m, const sc_medium_ops *ops, void *fx)
{
    ops->rest(fx);
    m->on = 0;
    m->rest = 1;
    m->noise = m->noise_to = 0.0f;
}

void sc__medium_idle(sc_medium *m)
{
    if (!m->on)
        m->rest = 1;
}

/* At rest: takes the settings as they are wanted. */
static void settle(sc_medium *m, const sc_medium_ops *ops, void *fx, const sc_medium_job *job)
{
    if (m->amount != job->amount || m->engine != job->engine) {
        m->amount = job->amount;
        m->engine = job->engine;
        ops->make(fx, m->amount, m->engine, m->goal);
    }
    memcpy(m->to, m->goal, sizeof m->to);
    m->ramp = m->len = 0;
    m->wet_to = 1.0f;
}

static void begin(sc_medium *m, const sc_medium_ops *ops, void *fx, const sc_medium_job *job,
                  int64_t at, bool fresh)
{
    int64_t p = (at - m->anchor) % m->loop;
    if (p < 0)
        p += m->loop;
    const int32_t pos = (int32_t)p, grid = pos - pos % SC_MEDIUM_CELL;
    const int32_t end = grid + SC_MEDIUM_CELL < m->loop ? grid + SC_MEDIUM_CELL : m->loop;
    m->pos = fresh ? grid : pos;
    m->at = pos - m->pos;
    m->len = end - m->pos;

    memcpy(m->from, m->to, sizeof m->from);
    if (m->ramp > 0) {
        const float part = 1.0f / (float)m->ramp;
        for (int k = 0; k < SC_MEDIUM_SET; ++k)
            m->to[k] += (m->goal[k] - m->to[k]) * part;
        if (--m->ramp == 0)
            memcpy(m->to, m->goal, sizeof m->to);
    }
    m->wet = m->wet_to;
    if (job->amount > 0.0f) {
        m->wet_to = m->wet + 1.0f / RAMP < 1.0f ? m->wet + 1.0f / RAMP : 1.0f;
    } else if (m->ramp == 0 && ops->home(fx)) {
        m->wet_to = m->wet > 1.0f / RAMP ? m->wet - 1.0f / RAMP : 0.0f;
    }
    m->noise = m->noise_to;
    if (!job->turning && m->noise > 0.0f) {
        const float left = m->noise - m->noise_fall * (float)m->len;
        m->noise_to = left > 0.0f ? left : 0.0f;
    }
    ops->cell(fx, m, job->seed, fresh);
}

/* The last of n frames that is not zero on every lane, -1 = none. */
static int32_t last_sound(float *const lane[SC_MEDIUM_LANES], int32_t n)
{
    int32_t last = -1;
    for (int l = 0; l < SC_MEDIUM_LANES; ++l)
        for (int32_t i = n; lane[l] && i > last + 1; --i)
            if (lane[l][i - 1] != 0.0f)
                last = i - 1;
    return last;
}

/* n frames of the cell. While the settings move they do so every four frames. */
static void run(sc_medium *m, const sc_medium_ops *ops, void *fx, const sc_medium_job *job,
                float *const lane[SC_MEDIUM_LANES], int32_t n)
{
    const bool moving = memcmp(m->from, m->to, sizeof m->from) != 0;
    if (!moving && m->wet == 1.0f && m->wet_to == 1.0f) {
        ops->run(fx, m, m->to, m->at, job, lane, n);
        return;
    }
    const float over = 1.0f / (float)m->len;
    for (int32_t done = 0; done < n;) {
        const int32_t at = m->at + done, step = at & ~3;
        const int32_t k = step + 4 - at < n - done ? step + 4 - at : n - done;
        const float x = (float)step * over, wet = m->wet + (m->wet_to - m->wet) * x;
        float set[SC_MEDIUM_SET], dry[SC_MEDIUM_LANES][4];
        float *part[SC_MEDIUM_LANES];
        for (int i = 0; i < SC_MEDIUM_SET; ++i)
            set[i] = m->from[i] + (m->to[i] - m->from[i]) * x;
        for (int l = 0; l < SC_MEDIUM_LANES; ++l) {
            part[l] = lane[l] ? lane[l] + done : NULL;
            if (part[l])
                memcpy(dry[l], part[l], (size_t)k * sizeof(float));
        }
        ops->run(fx, m, set, at, job, part, k);
        for (int l = 0; l < SC_MEDIUM_LANES; ++l)
            for (int32_t i = 0; part[l] && i < k; ++i)
                part[l][i] = dry[l][i] + (part[l][i] - dry[l][i]) * wet;
        done += k;
    }
}

void sc__medium_process(sc_medium *m, const sc_medium_ops *ops, void *fx, const sc_medium_job *job)
{
    const bool want = job->amount > 0.0f;
    if (m->rest) {
        m->on = want;
        if (want)
            settle(m, ops, fx, job);
    } else if (!m->on && want) { /* into a sound: from settings that do nothing */
        ops->rest(fx);
        ops->make(fx, 0.0f, job->engine, m->to);
        m->on = 1;
        m->amount = -1.0f;
        m->ramp = m->len = m->quiet = 0;
        m->wet_to = m->noise = m->noise_to = 0.0f;
    }
    if (!m->on) {
        m->rest = 0; /* until somebody says that nothing sounds */
        return;
    }
    if (job->amount != m->amount || (want && job->engine != m->engine)) {
        m->amount = job->amount;
        if (want)
            m->engine = job->engine;
        ops->make(fx, m->amount, m->engine, m->goal);
        m->ramp = RAMP;
    }
    if (job->loop != m->loop || job->anchor != m->anchor) {
        if (m->len) { /* go on from where it is */
            const float x = (float)m->at / (float)m->len;
            for (int k = 0; k < SC_MEDIUM_SET; ++k)
                m->to[k] = m->from[k] + (m->to[k] - m->from[k]) * x;
            m->wet_to = m->wet + (m->wet_to - m->wet) * x;
            m->noise_to = m->noise + (m->noise_to - m->noise) * x;
            ops->cut(fx, x);
            m->len = 0;
        }
        if (job->loop != m->loop)
            ops->loop(fx, job->loop);
        m->loop = job->loop;
        m->anchor = job->anchor;
    }
    if (job->turning)
        m->noise = m->noise_to = 1.0f;

    float *lane[SC_MEDIUM_LANES];
    memcpy(lane, job->lane, sizeof lane);
    int64_t at = job->at;
    int32_t left = (int32_t)job->len;
    while (left > 0) {
        const bool fresh = m->rest != 0;
        if (fresh) {
            if (m->noise == 0.0f && last_sound(lane, left) < 0)
                return; /* nothing in, nothing held: nothing out */
            m->rest = 0;
            m->quiet = 0;
        }
        if (m->len == 0)
            begin(m, ops, fx, job, at, fresh);
        const int32_t n = m->len - m->at < left ? m->len - m->at : left;
        const int32_t last = last_sound(lane, n);
        m->quiet = last < 0 ? (m->quiet < m->hold ? m->quiet + n : m->quiet) : n - 1 - last;
        run(m, ops, fx, job, lane, n);
        m->at += n;
        at += n;
        left -= n;
        for (int l = 0; l < SC_MEDIUM_LANES; ++l)
            if (lane[l])
                lane[l] += n;
        if (m->at < m->len)
            continue;
        m->at = m->len = 0;
        const bool empty = m->quiet >= m->hold && m->noise_to == 0.0f;
        if (!want && (empty || m->wet_to == 0.0f)) {
            m->on = 0;
            m->rest = 0;
            return;
        }
        if (empty) {
            ops->rest(fx);
            m->rest = 1;
            settle(m, ops, fx, job);
        }
    }
}

uint8_t sc__medium_engine(const sc_song *song)
{
    int seat = sc_song_find_seat(song, SC_SEAT_CHORDS);
    for (int i = 0; i < SC_MAX_SEATS && seat < 0; ++i)
        if (song->seats[i].enabled && song->seats[i].role != SC_SEAT_DRUMS)
            seat = i;
    if (seat < 0)
        seat = sc_song_find_seat(song, SC_SEAT_DRUMS);
    const uint8_t engine = song->seats[seat < 0 ? 0 : seat].patch.engine;
    return engine < SC_ENGINE_COUNT ? engine : (uint8_t)SC_ENGINE_CHIP;
}

/* A new take changes every seat's take seed alike (sc_song_set_take), so one seat tells which it is.
 * The low byte is the seat's own and stays out: who sits there does not change the record. Take 0
 * gives the song's plain seed. */
uint32_t sc__medium_seed(const sc_song *song)
{
    const uint32_t take = (song->seats[0].take_seed ^ SC_BAND_HOME_SEED) >> 8;
    return (uint32_t)song->seed ^ take;
}

int sc__medium_noise_seat(const sc_song *song, uint8_t seats)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        const sc_seat *st = &song->seats[i];
        if (((seats >> i) & 1u) && st->enabled && !st->muted && st->level > 0.0f)
            return i;
    }
    return -1;
}

/* ---- Arithmetic ------------------------------------------------------------------------------ */

void sc__noise_make(float table[SC_NOISE_LEN])
{
    for (uint32_t i = 0; i < SC_NOISE_LEN; ++i) {
        const uint32_t h = (uint32_t)(sc_mix64(0x9E3779B97F4A7C15ULL * (i + 1u)) >> 40); /* 24 bits */
        table[i] = (float)h / 8388608.0f - 1.0f;
    }
}

float sc__rise_turn(float x)
{
    const float a = 3.14159265f * (x < 0.5f ? x : 1.0f - x), a2 = a * a; /* 0 .. pi/2 */
    const float s = a * (1.0f - a2 * (1.0f / 6.0f - a2 * (1.0f / 120.0f - a2 * (1.0f / 5040.0f -
                    a2 * (1.0f / 362880.0f)))));
    return s * s;
}

int32_t sc__turns(float hz, int32_t loop, float rate, int32_t least)
{
    const int32_t n = (int32_t)((double)hz * (double)loop / (double)rate + 0.5);
    return n > least ? n : least;
}

void sc__medium_lowpass(float hz, float rate, float damp, float c[3])
{
    const float top = 0.42f * rate;
    const float g = sc__tan(3.14159265f * (hz < top ? hz : top) / rate);
    c[0] = 1.0f / (1.0f + g * (g + damp));
    c[1] = g * c[0];
    c[2] = g * c[1];
}
