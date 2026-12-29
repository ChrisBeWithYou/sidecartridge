/* PUMP and SWELL: a seat's level as a shape over the loop.
 *
 * PUMP. The seat dips where the kick is and comes back, as if the kick pushed it down. It does not listen
 * to the kick: it reads where the drummer's groove has one, so it is there with the drums muted, left out of
 * a print or not in the band at all, and somebody who puts a kick of his own on those beats finds
 * the room for it. What a take or a fill changes is not followed, and of a roll only its first hit.
 * SWELL. The seat grows from one level to another over each chord, or over a number of beats counted from
 * the start of the loop, and may come back within it.
 *
 * One mechanism with two sources. Both are a gain that depends on nothing but the place in the loop,
 * both have to be continuous over its end, and where both are on they multiply. What differs is only which
 * places count, the kicks or the chords.
 *
 * Place. The last thing before the seat's level: after the character, the tone and the ensemble. The tone's
 * drive depends on how loud it is fed, so a dip before it would change the dirt and be evened out by it. The
 * echo and the room are sent what comes out here, so their repeats have the shape too, and a stem has it.
 * It is one gain for the middle and the side: the seat keeps its width, and mono is the same dip.
 *
 * Shape. Worked out for every frame from its place alone: no state, so no pass and no block size differs.
 * The only thing remembered is the difference where one shape gives way to another (another song, a
 * chord held on the keyboard, a new amount): it fades out in a straight line. When the loop stops, the
 * level goes back to full in the same way, slower, under what still rings.
 *
 * The bottom of a dip is on the kick itself. The way down is before it, or the first milliseconds of a kick
 * would meet the full band. A swell that ends elsewhere than it began goes back in the last milliseconds of
 * its span, so the next chord is struck at the level it starts from. */
#include "sc_shape.h"
#include "sc_internal.h"

#include <math.h>
#include <string.h>

#define DOWN_MS     5    /* into a dip */
#define BACK_MS     30   /* from the end of a swell to its start; at most a quarter of it */
#define CHANGE_MS   20
#define STILL_MS    5    /* silent for so long, there is nothing for a change to be smooth for */
#define STILL       1.0e-6f
#define STOP_MS     250
#define RELEASE_PCT 75   /* of a beat, where the song does not say */
#define RELEASE_MIN_MS 20

void sc__shape_init(sc_shape_rack *r, uint32_t rate)
{
    memset(r, 0, sizeof *r);
    r->rate = rate;
    r->still = (int32_t)(rate * STILL_MS / 1000u);
    sc__shape_clear(r);
}

void sc__shape_clear(sc_shape_rack *r)
{
    r->built = 0;
    memset(r->seat, 0, sizeof r->seat);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        r->seat[i].quiet = r->still;
        r->seat[i].last = 1.0f;
    }
}

void sc__shape_want(const sc_song *song, int seat, bool runs, sc_shape_want *out)
{
    const sc_seat *st = &song->seats[seat];
    memset(out, 0, sizeof *out);
    if (st->role == SC_SEAT_DRUMS)
        return;
    out->depth = sc__seat_pump(song, seat);
    if (st->swell_from || st->swell_to) {
        out->from = st->swell_from < 100u ? st->swell_from : 100u;
        out->to = st->swell_to < 100u ? st->swell_to : 100u;
        out->beats = st->swell_beats;
        out->turn = st->swell_turn < 99u ? st->swell_turn : 99u;
        out->curve = st->swell_curve;
    }
    out->runs = runs && (out->depth > 0.0f || out->from || out->to);
}

/* ---- Places ------------------------------------------------------------------------------- */

static int32_t frame_of(const sc_shape_rack *r, const sc_song *song, int64_t tick)
{
    return (int32_t)sc__tick_frames(song, r->rate, tick);
}

/* The kicks of the groove as it is written for the drummer's density. He need not be in the band. */
static void find_kicks(sc_shape_rack *r, const sc_song *song, int64_t total)
{
    int seat = sc_song_find_seat(song, SC_SEAT_DRUMS);
    for (int i = 0; seat < 0 && i < SC_MAX_SEATS; ++i)
        if (song->seats[i].role == SC_SEAT_DRUMS)
            seat = i;
    const int groove = seat < 0 ? -1 : song->seats[seat].feel.pattern - 1;
    r->kicks = 0;
    if (song->pump_four || groove < 0 || groove >= SC_BAND_DRUM_COUNT) {
        for (int64_t t = 0; t < total && r->kicks < SC_SHAPE_KICKS; t += SC_PPQ)
            r->kick[r->kicks++] = frame_of(r, song, t);
        return;
    }
    const sc_band_drum_groove *g = &sc_band_drum_grooves[groove];
    const int tier = sc_band_tier_of_busy(song->seats[seat].feel.busy);
    for (int64_t bar = 0; bar * SC_TICKS_PER_BAR < total; ++bar)
        for (int slot = 0; slot < 48; ++slot) {
            const uint8_t hit = sc_band_drum_voice_hit(g, tier, SC_BAND_DV_KICK, (int)(bar % g->bars) * 48 + slot);
            if (hit != SC_BAND_HIT_NORMAL && hit != SC_BAND_HIT_ACCENT)
                continue; /* what is only felt moves nobody */
            const int64_t t = sc_band_live_tick(song, seat, bar * SC_TICKS_PER_BAR + slot * (SC_PPQ / 12));
            if (t < total && r->kicks < SC_SHAPE_KICKS)
                r->kick[r->kicks++] = frame_of(r, song, t);
        }
}

static void find_chords(sc_shape_rack *r, const sc_song *song)
{
    sc_band_timeline tl;
    sc_band_timeline_build(&tl, song);
    r->windows = tl.count;
    for (int i = 0; i < tl.count; ++i) {
        r->start[i] = frame_of(r, song, sc_band_song_tick(song, tl.win[i].start));
        r->end[i] = tl.win[i].end >= tl.total_ticks ? r->loop
                                                    : frame_of(r, song, sc_band_song_tick(song, tl.win[i].end));
    }
    const int last = tl.count - 1;
    if (last > 0 && (tl.win[last].flags & SC_BAND_WIN_WRAPPED)) { /* one chord over the end of the loop */
        r->start[0] = r->start[last] - r->loop;
        r->end[last] = r->loop + r->end[0];
    }
}

void sc__shape_song(sc_shape_rack *r, const sc_song *song, uint32_t serial, uint8_t slot)
{
    if (r->built && r->serial == serial && r->slot == slot)
        return;
    const int64_t total = sc__song_total_ticks(song);
    r->built = 1;
    r->serial = serial;
    r->slot = slot;
    r->loop = frame_of(r, song, total);
    const int32_t pct = song->pump_release ? song->pump_release : RELEASE_PCT;
    const int32_t least = (int32_t)(r->rate * RELEASE_MIN_MS / 1000u);
    r->release = frame_of(r, song, (int64_t)SC_PPQ * pct / 100);
    r->release = r->release > least ? r->release : least;
    for (r->bars = 0; r->bars < SC_MAX_LOOP_BARS && (int64_t)r->bars * SC_TICKS_PER_BAR < total; ++r->bars)
        r->bar[r->bars] = frame_of(r, song, (int64_t)r->bars * SC_TICKS_PER_BAR);
    r->bar[r->bars] = r->loop;
    find_kicks(r, song, total);
    find_chords(r, song);
}

/* ---- Shapes ----------------------------------------------------------------------------------- */

static float smooth(float x) { return x * x * (3.0f - 2.0f * x); }

/* Multiplies in the dips of `n` frames from `pos` on, as many of them as lie between two kicks. */
static int32_t dips(const sc_shape_rack *r, float depth, int32_t pos, float *gain, int32_t n)
{
    int32_t lo = 0, hi = r->kicks; /* the first kick after pos */
    while (lo < hi) {
        const int32_t mid = (lo + hi) / 2;
        if (r->kick[mid] <= pos) lo = mid + 1;
        else                     hi = mid;
    }
    const int32_t was = lo > 0 ? r->kick[lo - 1] : r->kick[r->kicks - 1] - r->loop;
    const int32_t next = lo < r->kicks ? r->kick[lo] : r->kick[0] + r->loop;
    const int32_t down = (int32_t)(r->rate * DOWN_MS / 1000u);
    const float per_release = 1.0f / (float)r->release, per_down = 1.0f / (float)down;
    if (n > next - pos)
        n = next - pos;
    for (int32_t i = 0; i < n; ++i) {
        const int32_t since = pos + i - was, left = next - pos - i;
        float c = since < r->release ? 1.0f - smooth((float)since * per_release) : 0.0f;
        if (left < down)
            c += (1.0f - c) * (float)(down - left) * per_down;
        gain[i] *= 1.0f - depth * c;
    }
    return n;
}

/* The span of the swell that `pos` lies in. */
static void span_at(const sc_shape_rack *r, const sc_song *song, const sc_shape_want *w, int32_t pos,
                    int32_t *from, int32_t *to)
{
    *from = 0;
    *to = r->loop;
    if (w->beats) {
        const int64_t each = (int64_t)w->beats * SC_PPQ, total = sc__song_total_ticks(song);
        const int64_t k = sc__tick_at(song, r->rate, pos) / each;
        *from = frame_of(r, song, k * each);
        if ((k + 1) * each < total)
            *to = frame_of(r, song, (k + 1) * each);
        return;
    }
    if (w->held) { /* the chord held is struck again in every bar */
        for (int i = 0; i < r->bars; ++i)
            if (pos >= r->bar[i] && pos < r->bar[i + 1]) {
                *from = r->bar[i];
                *to = r->bar[i + 1];
            }
        return;
    }
    for (int i = 0; i < r->windows; ++i)
        if (pos >= r->start[i] && pos < r->end[i]) {
            *from = r->start[i];
            *to = r->end[i];
            return;
        }
}

static float bent(float x, uint8_t curve)
{
    return curve == SC_SWELL_LATE ? x * x : curve == SC_SWELL_EARLY ? x * (2.0f - x) : x;
}

static int32_t swell(const sc_shape_rack *r, const sc_song *song, const sc_shape_want *w, int32_t pos,
                     float *gain, int32_t n)
{
    int32_t from, to;
    span_at(r, song, w, pos, &from, &to);
    const int32_t len = to - from;
    int32_t back = (int32_t)(r->rate * BACK_MS / 1000u);
    if (back > len / 4)
        back = len / 4;
    int32_t top = w->turn ? (int32_t)((int64_t)len * w->turn / 100) : len - back;
    top = top < 1 ? 1 : top > len - 1 && len > 1 ? len - 1 : top;
    const float a = 1.0f - (float)w->from / 100.0f, d = 1.0f - (float)w->to / 100.0f - a;
    const float per_up = 1.0f / (float)top, per_down = len > top ? 1.0f / (float)(len - top) : 0.0f;
    const uint8_t fall = w->turn ? w->curve : (uint8_t)SC_SWELL_EVEN;
    if (n > to - pos)
        n = to - pos;
    for (int32_t i = 0; i < n; ++i) {
        const int32_t at = pos + i - from;
        gain[i] *= a + d * (at < top ? bent((float)at * per_up, w->curve)
                                     : bent((float)(len - at) * per_down, fall));
    }
    return n;
}

/* The shape itself, `n` frames from `pos` in the loop on. */
static void work_out(const sc_shape_rack *r, const sc_song *song, const sc_shape_want *w, int32_t pos,
                     float *gain, int32_t n)
{
    for (int32_t i = 0; i < n; ++i)
        gain[i] = 1.0f;
    if (!w->runs || r->loop <= 0)
        return;
    while (n > 0) {
        const int32_t here = n < r->loop - pos ? n : r->loop - pos;
        for (int32_t k = 0; w->depth > 0.0f && r->kicks && k < here;)
            k += dips(r, w->depth, pos + k, gain + k, here - k);
        for (int32_t k = 0; (w->from || w->to) && k < here;)
            k += swell(r, song, w, pos + k, gain + k, here - k);
        gain += here;
        n -= here;
        pos = 0;
    }
}

/* Counted frame by frame and not by whether the seat has a voice: that ends with a span, and where spans end
 * depends on the block. */
static int32_t quiet_after(int32_t quiet, int32_t still, const float *in, uint32_t len)
{
    uint32_t n = 0;
    while (n < len && n < (uint32_t)still && fabsf(in[len - 1 - n]) < STILL)
        ++n;
    if (n < len)
        return (int32_t)n;
    return quiet + (int32_t)n < still ? quiet + (int32_t)n : still;
}

bool sc__shape_gain(sc_shape_rack *r, const sc_song *song, int seat, const sc_shape_want *w, const float *in,
                    int64_t at, float *gain, uint32_t len)
{
    sc_shape_state *s = &r->seat[seat];
    int32_t pos = 0;
    if (w->runs) {
        const int64_t p = (at - w->anchor) % r->loop;
        pos = (int32_t)(p < 0 ? p + r->loop : p);
    }
    if (memcmp(&s->is, w, sizeof *w) != 0) {
        s->miss = 0.0f;
        if (s->quiet < r->still) { /* against the frame before: the same shape in a new song misses nothing */
            float before;
            work_out(r, song, w, pos > 0 ? pos - 1 : r->loop - 1, &before, 1);
            s->miss = s->last - before;
            s->miss_at = at;
            s->miss_len = (int32_t)(r->rate * (w->runs ? CHANGE_MS : STOP_MS) / 1000u);
        }
        s->is = *w;
    }
    s->quiet = quiet_after(s->quiet, r->still, in, len);
    if (s->miss != 0.0f && at - s->miss_at >= s->miss_len)
        s->miss = 0.0f;
    if (!w->runs && s->miss == 0.0f) {
        s->last = 1.0f;
        return false;
    }
    work_out(r, song, w, pos, gain, (int32_t)len);
    if (s->miss != 0.0f) {
        const float per = 1.0f / (float)s->miss_len;
        const int64_t gone = at - s->miss_at;
        for (uint32_t i = 0; i < len && gone + i < s->miss_len; ++i)
            gain[i] += s->miss * (float)(s->miss_len - (int32_t)gone - (int32_t)i) * per;
    }
    s->last = gain[len - 1];
    return true;
}
