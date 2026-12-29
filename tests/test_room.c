/* SPACE, the room: dry stays dry, the tail ends and is in the wrap of a print, passes and prints are
 * equal, mono is the middle alone, and the drums duck nobody's return but their own. */
#include "test_util.h"
#include "band_tables.h"
#include "sc_internal.h"

/* Most checks run at the lowest rate the app uses, for the time they take emulated; loops, tails
 * and settings are checked at others too. */
#define RATE 32000u

/* ---- Helpers ------------------------------------------------------------------------ */

static float *play(const sc_song *s, uint32_t rate, size_t frames, uint32_t block)
{
    test_engine t = te_make(rate, 1024u);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    float *b = te_render(&t, frames, block);
    te_free(&t);
    return b;
}

static bool same(const float *a, const float *b, size_t frames)
{
    return memcmp(a, b, 2 * frames * sizeof(float)) == 0;
}

static void set_room(sc_song *s, uint8_t room)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s->seats[i].room = room;
}

/* Two bars of a full band, dry but for the room. */
static void band(sc_song *s, int style, uint8_t engine, uint8_t room)
{
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, style, 0, 1, false));
    (void)sc_song_seat_player(s, 4, SC_SEAT_SECTION, style, 1);
    s->chord_count = 2;
    s->tempo_bpm = 160.0f; /* whole frames at the test rate, so prints keep it */
    sc_song_set_engine(s, engine);
    CHECK(sc_song_apply_style_sounds(s, style));
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        s->seats[i].echo = s->seats[i].tone = s->seats[i].patch.ensemble = 0;
        s->seats[i].print = 1;
    }
    set_room(s, room);
    sc_song_compile(s);
}

static size_t loop_of(const sc_song *s, uint32_t rate) { return (size_t)sc_song_loop_frames(s, rate); }

typedef struct sheet { float *x; size_t n, cap; } sheet;

static bool take_in(void *user, const float *x, uint32_t frames)
{
    sheet *s = user;
    if (s->n + frames > s->cap)
        return false;
    memcpy(s->x + 2 * s->n, x, (size_t)frames * 2 * sizeof(float));
    s->n += frames;
    return true;
}

static sheet sheet_make(size_t frames)
{
    sheet s = { malloc(frames * 2 * sizeof(float)), 0, frames };
    if (!s.x)
        exit(2);
    return s;
}

static sheet file_print(const sc_song *s, const sc_print *p, uint32_t rate)
{
    sc_print_plan plan;
    CHECK(sc_print_plan_make(s, p, rate, &plan));
    sheet out = sheet_make((size_t)(plan.frames + plan.tail_max) + 512u);
    test_engine t = te_make(rate, 256u);
    CHECK(sc_print_render(t.e, s, p, take_in, &out) >= plan.frames);
    te_free(&t);
    return out;
}

/* ---- Dry, amounts ---------------------------------------------------------------------- */

static void check_dry(uint8_t engine)
{
    sc_song s, off;
    band(&s, SC_BAND_STYLE_funk, engine, 0);
    const size_t n = RATE;
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    float *dry = te_render(&t, n, 512);
    CHECK(t.e->room.bank[0].size == 0 && t.e->room.bank[1].size == 0 && t.e->room.kit.size == 0);
    te_free(&t);
    off = s; /* song amount all the way down; and a seat nobody hears */
    set_room(&off, 90);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        off.seats[i].echo = 70;
    off.space = -100;
    float *b = play(&off, RATE, n, 512);
    CHECK(same(dry, b, n));
    free(b);
    off = s;
    off.seats[SC_SEAT_LEAD].room = 100;
    b = play(&off, RATE, n, 512);
    CHECK(same(dry, b, n));
    free(b);
    free(dry);
}

static void check_amounts(void)
{
    /* what a kit has in it comes off what it sends, and never turns into less than nothing */
    CHECK(sc__kit_send(60, 0) == 60 && sc__kit_send(60, 25) == 35 && sc__kit_send(60, 60) == 0 &&
          sc__kit_send(20, 60) == 0 && sc__kit_send(0, 0) == 0);
    for (uint8_t e = 0; e < SC_ENGINE_COUNT; ++e) /* the built-in kits are dry */
        for (int k = 0; k <= SC_KIT_COUNT; ++k)
            CHECK(sc__kit_space(e, (uint8_t)(k ? SC_VOICE_KIT + k - 1 : SC_SEAT_DRUMS)) == 0);
    CHECK(sc__drum_room(SC_BAND_DV_SNARE) == 1.0f && sc__drum_room(SC_BAND_DV_KICK) < 0.06f &&
          sc__drum_room(SC_BAND_DV_TOM_FLOOR) < 0.12f && sc__drum_room(SC_BAND_DV_TOM_LOW) < 0.12f &&
          sc__drum_room(SC_BAND_DV_HH_CLOSED) < 0.3f && sc__drum_room(SC_BAND_DV_HH_CLOSED) > 0.1f);

    sc_song s;
    int roomy = 0;
    for (int k = 0; k < sc_style_count(); ++k) {
        sc_song_demo(&s);
        s.space = 50;
        CHECK(sc_song_apply_style(&s, k, 0, 1, false));
        CHECK(s.space == 0);
        const uint8_t home = sc_song_space_home(&s);
        for (int i = 0; i < SC_MAX_SEATS; ++i) {
            CHECK(s.seats[i].room <= 100 && (s.seats[i].role != SC_SEAT_BASS || s.seats[i].room == 0));
            roomy += s.seats[i].room > 0;
        }
        sc_song_set_space(&s, home);
        CHECK(s.space == 0);
        for (int a = 0; a <= 100; a += 20) {
            sc_song_set_space(&s, (uint8_t)a);
            for (int i = 0; i < SC_MAX_SEATS; ++i) {
                const float echo = sc__seat_echo(&s, i), room = sc__seat_room(&s, i);
                const uint8_t role = s.seats[i].role;
                CHECK(echo <= 1.0f && room <= 1.0f && (a > 0 || (echo == 0.0f && room == 0.0f)));
                CHECK(role != SC_SEAT_BASS || (echo == 0.0f && room == 0.0f));
                CHECK(a < 100 || role == SC_SEAT_BASS || role == SC_SEAT_DRUMS || (echo > 0.3f && room > 0.5f));
            }
        }
    }
    CHECK(roomy > 0);
}

/* ---- The room by itself ------------------------------------------------------------------- */

typedef struct probe { float *mid, *side; } probe;

/* A click into one of the rooms; `key` frames of drums playing keep the kit's return down. */
static probe click(const sc_song *s, uint32_t rate, size_t n, uint32_t block, bool kit, size_t key, bool wide)
{
    sc_room *r = malloc(sizeof *r);
    const size_t floats = sc__room_floats(rate);
    float *mem = malloc(floats * sizeof(float)), drums[SC_ROOM_BLOCK];
    probe p = { calloc(n, sizeof(float)), calloc(n, sizeof(float)) };
    if (!r || !mem || !p.mid || !p.side)
        exit(2);
    memset(mem, 0x4b, floats * sizeof(float)); /* it must not rely on zeros */
    sc__room_init(r, mem, rate);
    for (size_t at = 0; at < n;) {
        const uint32_t len = n - at < block ? (uint32_t)(n - at) : block;
        for (uint32_t i = 0; i < len; ++i) {
            r->in[0][i] = r->kit_in[i] = at + i == 5 ? 1.0f : 0.0f;
            drums[i] = at + i < key ? 0.5f : 0.0f;
        }
        const sc_room_job job = { len, !kit, false, false, wide, kit ? drums : NULL };
        sc__room_sync(r, s, rate, false);
        if (sc__room_process(r, &job)) {
            memcpy(p.mid + at, r->wet[0], len * sizeof(float));
            if (wide)
                memcpy(p.side + at, r->side[0], len * sizeof(float));
        }
        at += len;
    }
    CHECK(!sc__room_ringing(r));
    free(mem);
    free(r);
    return p;
}

static double power(const float *x, size_t from, size_t to)
{
    double e = 0.0;
    for (size_t i = from; i < to; ++i)
        e += (double)x[i] * (double)x[i];
    return e;
}

static void check_tail(uint8_t engine, uint32_t rate)
{
    sc_song s;
    sc_song_demo(&s);
    sc_song_set_engine(&s, engine);
    s.seats[SC_SEAT_CHORDS].room = 100;
    const size_t span = (size_t)sc__room_span(&s, 0xFFu, rate), n = span + 2000;
    CHECK(sc__room_span(&s, 1u << SC_SEAT_BASS, rate) == 0);
    probe a = click(&s, rate, n, 256, false, 0, true), b = click(&s, rate, n, 61, false, 0, true);
    probe mono = click(&s, rate, n, 256, false, 0, false);
    CHECK(memcmp(a.mid, b.mid, n * sizeof(float)) == 0 && memcmp(a.side, b.side, n * sizeof(float)) == 0);
    CHECK(memcmp(a.mid, mono.mid, n * sizeof(float)) == 0);
    CHECK(power(a.mid, 5 + span, n) == 0.0 && power(a.side, 5 + span, n) == 0.0);
    CHECK(power(a.mid, 0, 5 + rate / 250) == 0.0); /* clear of the attack */
    const double e = power(a.mid, 0, n), end = power(a.mid, 5 + span * 3 / 4, n), o = power(a.side, 0, n);
    double both = 0.0;
    for (size_t i = 0; i < n; ++i)
        both += (double)a.mid[i] * (double)a.side[i];
    printf("room %u at %u Hz: %.2f s, %.1f dB of what is sent, the last quarter %.1f dB of that, side %.1f dB, "
           "alike %.2f\n", engine, rate, (double)span / rate, 10.0 * log10(e), 10.0 * log10(end / e + 1e-12),
           10.0 * log10(o / e), both / sqrt(e * o));
    const bool repeat = span < rate / 8u; /* no room, the note again: the 8-bit way */
    CHECK(repeat == (engine != SC_ENGINE_FM && engine != SC_ENGINE_WAVE && engine != SC_ENGINE_SAMPLER && engine != SC_ENGINE_DISC &&
                     engine != SC_ENGINE_OPL && engine != SC_ENGINE_CART));
    CHECK((double)span < 0.85 * rate && o < 1.2 * e && o > 0.2 * e);
    CHECK(rate > 48000u || (e > 0.05 && e < 0.4)); /* above, much of a click is past what a room keeps */
    CHECK(repeat || (end < 0.03 * e && fabs(both) < 0.2 * sqrt(e * o)));

    /* the drums: a shorter tail, down while they sound, up again after */
    s.seats[SC_SEAT_DRUMS].muted = 1;
    const int seat = 7;
    s.seats[seat].enabled = 1;
    s.seats[seat].muted = 0;
    s.seats[seat].level = 1.0f;
    s.seats[seat].room = 100;
    probe free_ = click(&s, rate, n, 256, true, 0, true), held = click(&s, rate, n, 256, true, n, true);
    probe cut = click(&s, rate, n, 61, true, n, true);
    CHECK(memcmp(held.mid, cut.mid, n * sizeof(float)) == 0);
    const double by = 10.0 * log10(power(held.mid, 0, n) / power(free_.mid, 0, n));
    CHECK_MSG(by < -6.0 && by > -14.0, "room %u: ducked by %.1f dB", engine, by);
    CHECK(repeat || power(free_.mid, 5 + span * 3 / 4, n) == 0.0);
    probe *all[] = { &a, &b, &mono, &free_, &held, &cut };
    for (int i = 0; i < 6; ++i) {
        free(all[i]->mid);
        free(all[i]->side);
    }
}

/* ---- Who is ducked ---------------------------------------------------------------------------- */

/* The band's return is the same samples with the drummer playing, silent, or left out of the
 * print; and the drums' stem is what the drums add to the mix. */
static void check_duck(uint8_t engine)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_rock, engine, 100);
    s.width = 0;
    const int drums = sc_song_find_seat(&s, SC_SEAT_DRUMS);
    CHECK(drums >= 0);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].level *= 0.5f; /* clear of the limiter, which may move everybody */
    sc_print p;
    sc_print_default(&p);
    p.stem = (uint8_t)(0xFFu & ~(1u << drums));
    p.drums = SC_PRINT_DRUMS_ON;
    sheet with = file_print(&s, &p, RATE);
    p.stem = 0;
    p.drums = SC_PRINT_DRUMS_OFF;
    sheet without = file_print(&s, &p, RATE);
    CHECK_MSG(with.n == without.n && same(with.x, without.x, with.n), "engine %u: the drums move the band's room", engine);
    p.drums = SC_PRINT_DRUMS_ON;
    sheet mix = file_print(&s, &p, RATE);
    p.stem = (uint8_t)(1u << drums);
    sheet kit = file_print(&s, &p, RATE);
    sc_song dry = s;
    dry.seats[drums].room = 0;
    sheet kit_dry = file_print(&dry, &p, RATE);
    float off = 0.0f;
    for (size_t i = 0; i < 2 * mix.n; ++i)
        off = fmaxf(off, fabsf(mix.x[i] - with.x[i] - kit.x[i]));
    CHECK_MSG(off < 1.0e-6f, "engine %u: drums and band miss the mix by %g", engine, (double)off);
    CHECK(!same(kit.x, kit_dry.x, kit.n));
    free(with.x);
    free(without.x);
    free(mix.x);
    free(kit.x);
    free(kit_dry.x);
}

/* ---- Loops, prints, mono -------------------------------------------------------------------------- */

static void check_loop(uint8_t engine, uint32_t rate)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_gospel, engine, 100);
    s.width = 100;
    s.tempo_bpm = 173.3f;
    s.chords[1].length_16ths = 13;
    sc_song_compile(&s);
    const size_t L = loop_of(&s, rate);
    float *a = play(&s, rate, 3 * L, 256), *b = play(&s, rate, 2 * L, 61);
    CHECK_MSG(same(a, b, 2 * L), "engine %u: depends on the block size", engine);
    CHECK_MSG(same(a + 2 * L, a + 4 * L, L), "engine %u at %u Hz: the passes differ", engine, rate);
    CHECK(!same(a, a + 2 * L, L) && buf_finite(a, 6 * L));
    free(a);
    free(b);

    s.width = 0; /* the mono sum */
    a = play(&s, rate, L, 512);
    s.width = 100;
    b = play(&s, rate, L, 512);
    float off = 0.0f, side = 0.0f;
    for (size_t i = 0; i < L; ++i) {
        off = fmaxf(off, fabsf(0.5f * (b[2 * i] + b[2 * i + 1]) - a[2 * i]));
        side = fmaxf(side, fabsf(b[2 * i] - b[2 * i + 1]));
    }
    CHECK_MSG(off < 1.0e-6f && side > 0.01f, "engine %u: the mono sum is off by %g", engine, (double)off);
    free(a);
    free(b);
}

/* One-shots have the room if it is on, in slices that hold all of it: each hit alone, equal lengths,
 * a silent end. With SPACE all the way down they are the dry ones, byte for byte. */
static void check_shot_tails(const sc_song *on, const sc_song *dry, uint8_t kind)
{
    const uint32_t rate = 32000u;
    sc_shots_plan p, q;
    sc_song down = *on;
    down.space = -100;
    CHECK(sc_shots_plan_make(on, kind, rate, &p));
    CHECK(sc_shots_plan_make(dry, kind, rate, &q));
    CHECK(p.slices == q.slices && p.hits == q.hits && p.hit_frames == q.hit_frames && q.slice_frames == q.hit_frames);
    CHECK(p.slice_frames > q.slice_frames && p.frames == p.slices * p.slice_frames);
    sheet a = sheet_make((size_t)p.frames), b = sheet_make((size_t)q.frames), c = sheet_make((size_t)q.frames);
    test_engine t = te_make(rate, 256u);
    CHECK(sc_shots_render(t.e, on, kind, take_in, &a) == p.frames);
    CHECK(sc_shots_render(t.e, dry, kind, take_in, &b) == q.frames);
    CHECK(sc_shots_render(t.e, &down, kind, take_in, &c) == q.frames);
    CHECK(same(b.x, c.x, b.n));
    te_free(&t);
    const size_t R = (size_t)p.slice_frames, D = (size_t)q.slice_frames, end = rate / 50u;
    size_t wet = 0;
    float left = 0.0f;
    for (size_t k = 0; k < p.slices; ++k) {
        const float *x = a.x + 2 * R * k, *y = b.x + 2 * D * k;
        if (buf_peak(y, 2 * D) == 0.0f) {
            CHECK(buf_peak(x, 2 * R) == 0.0f); /* nothing of the slice before */
            continue;
        }
        wet += !same(x, y, D);
        left = fmaxf(left, buf_peak(x + 2 * (R - end), 2 * end));
    }
    printf("one-shots %u: slices of %zu frames, dry %zu; the loudest end %.1f dB\n", kind, R, D,
           20.0 * log10((double)left / 0.6 + 1.0e-9));
    CHECK(wet > p.hits / 2 && left < 0.0006f && fabsf(buf_peak_mono(a.x, a.n) - 0.6f) < 0.02f);
    free(a.x);
    free(b.x);
    free(c.x);
}

static void check_prints(uint8_t engine)
{
    sc_song s;
    sc_print p;
    sc_print_plan plan;
    band(&s, SC_BAND_STYLE_shoegaze, engine, 80);
    sc_print_default(&p);
    p.loops = 2;
    CHECK(sc_print_plan_make(&s, &p, RATE, &plan));
    const size_t L = (size_t)plan.loop_frames, pre = (size_t)plan.preroll_frames;
    CHECK(pre >= L / 2 + (size_t)sc__room_span(&s, 0xFFu, RATE)); /* a bar and the tail, at least */
    sheet file = file_print(&s, &p, RATE);
    CHECK(file.n == 2 * L && same(file.x, file.x + 2 * L, L)); /* it opens with its own tail */
    float *heard = play(&s, RATE, 2 * L, 512);
    CHECK_MSG(same(heard + 2 * L, file.x, L), "engine %u: the file is not what was heard", engine);
    CHECK(!same(heard, file.x, L));
    free(heard);

    test_engine t = te_make(RATE, 512u);
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_PRINT;
    c.u.print = p;
    te_post_song(&t, &s);
    CHECK(sc_engine_post(t.e, &c));
    float *live = te_render(&t, pre + 2 * L + 2400, 333);
    CHECK_MSG(same(live + 2 * pre, file.x, 2 * L), "engine %u: live and file print differ", engine);
    CHECK(buf_peak(live + 2 * (pre + 2 * L), 4800) == 0.0f && buf_peak(live, 2 * pre) == 0.0f);
    free(live);
    te_free(&t);
    free(file.x);

    /* ringing out: the room is still in it after the last note, and then it is over */
    p.loops = 1;
    p.end = SC_PRINT_END_RING;
    sheet ring = file_print(&s, &p, RATE);
    CHECK(ring.n > L && ring.n < L + 8 * RATE && buf_peak(ring.x + 2 * (ring.n - 1000), 2000) < 1.0e-4f);
    free(ring.x);

    sc_song dry = s;
    set_room(&dry, 0);
    for (uint8_t kind = 0; kind < SC_SHOTS_COUNT; ++kind)
        check_shot_tails(&s, &dry, kind);
}

/* ---- Changes ------------------------------------------------------------------------------------------ */

/* Another chip at every bar line, faster than the rooms ring out: no block size matters, and after a
 * stop it ends in true zeros. */
static void check_changes(void)
{
    static sc_song s[4];
    static const uint32_t blocks[2] = { 256, 77 };
    for (int k = 0; k < 4; ++k) {
        band(&s[k], SC_BAND_STYLE_rock, (uint8_t)((k + 1) % SC_ENGINE_COUNT), 100);
        s[k].tempo_bpm = 300.0f;
    }
    float *out[2];
    const size_t bar = loop_of(&s[0], RATE) / 2, n = 4 * bar + 4 * RATE;
    for (int run = 0; run < 2; ++run) {
        out[run] = malloc(2 * n * sizeof(float));
        if (!out[run])
            exit(2);
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s[0]);
        te_post(&t, SC_CMD_PLAY);
        size_t at = 0;
        for (int k = 1; k <= 4; ++k) {
            const size_t to = k < 4 ? (size_t)k * bar - 6000 : 4 * bar;
            float *x = te_render(&t, to - at, blocks[run]);
            memcpy(out[run] + 2 * at, x, 2 * (to - at) * sizeof(float));
            free(x);
            at = to;
            if (k < 4)
                te_post_song(&t, &s[k]);
        }
        te_post(&t, SC_CMD_STOP);
        float *x = te_render(&t, n - at, blocks[run]);
        memcpy(out[run] + 2 * at, x, 2 * (n - at) * sizeof(float));
        free(x);
        CHECK(!sc__room_ringing(&t.e->room));
        te_free(&t);
    }
    CHECK(same(out[0], out[1], n) && buf_finite(out[0], 2 * n));
    CHECK(buf_peak(out[0] + 2 * (n - 4800), 9600) < 1.0e-6f);
    free(out[0]);
    free(out[1]);
}

/* Without a chords seat the band's room is still not the drummer's to choose: it is the same one
 * with him in, muted or out, also when his seat comes first. */
static void check_drums_do_not_choose(void)
{
    sc_song s;
    sc_song_demo(&s);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].enabled = 0;
    sc_seat *drums = &s.seats[0], *lead = &s.seats[SC_SEAT_LEAD];
    drums->role = SC_SEAT_DRUMS; /* the demo has no drummer: the first seat becomes one */
    lead->role = SC_SEAT_LEAD;
    drums->enabled = lead->enabled = 1;
    drums->muted = lead->muted = 0;
    drums->level = lead->level = 0.5f;
    drums->room = lead->room = 100;
    drums->patch.engine = SC_ENGINE_CHIP;
    lead->patch.engine = SC_ENGINE_WAVE;
    CHECK(sc_song_find_seat(&s, SC_SEAT_CHORDS) < 0 && drums->role == SC_SEAT_DRUMS);
    const int64_t in = sc__room_span(&s, 0xFFu, RATE);
    drums->muted = 1;
    const int64_t muted = sc__room_span(&s, 0xFFu, RATE);
    drums->muted = 0;
    drums->enabled = 0;
    const int64_t out = sc__room_span(&s, 0xFFu, RATE);
    drums->enabled = 1;
    lead->patch.engine = SC_ENGINE_CHIP;
    const int64_t other = sc__room_span(&s, 0xFFu, RATE);
    CHECK_MSG(in > 0 && in == muted && in == out && in != other,
              "the room with the drummer in, muted, out: %lld %lld %lld; the drummer's own %lld",
              (long long)in, (long long)muted, (long long)out, (long long)other);
    lead->room = 0; /* alone, the drums do choose */
    CHECK(sc__room_span(&s, 0xFFu, RATE) == other);
}

/* The drums' room taken away while the band plays: its tail goes on stepping back for the drums until it
 * is over, and not only to the end of the span in which the last was sent. */
static void check_drums_leave(void)
{
    static const uint32_t blocks[] = { 256u, 1u, 77u, 512u };
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        sc_song a, b;
        sc_song_demo(&a);
        CHECK(sc_song_apply_style(&a, 5, 0, SC_TIER_FULL, false));
        sc_song_set_engine(&a, engine);
        const int kit = sc_song_find_seat(&a, SC_SEAT_DRUMS);
        CHECK(kit >= 0);
        if (kit < 0)
            return;
        a.seats[kit].room = 70;
        a.tempo_bpm = 127.3f;
        b = a;
        b.seats[kit].room = 0;
        const size_t at = 20000u, n = 32000u * 4u;
        float *first = NULL;
        for (int k = 0; k < 4; ++k) {
            test_engine t = te_make(32000u, 512u);
            te_post_song(&t, &a);
            te_post(&t, SC_CMD_PLAY);
            free(te_render(&t, at, blocks[k]));
            te_post_song(&t, &b);
            float *x = te_render(&t, n, blocks[k]);
            te_free(&t);
            if (first)
                CHECK_MSG(memcmp(first, x, n * 2u * sizeof(float)) == 0, "engine %u, block %u", engine, blocks[k]);
            else
                first = x;
            if (first != x)
                free(x);
        }
        free(first);
    }
}

int main(void)
{
    const sc_config cfg = { RATE, 512u };
    static const uint32_t rate[3] = { 48000u, 44100u, 32000u };
    printf("engine %zu bytes, lines of the rooms %zu\n", sc_engine_size(&cfg), sc__room_floats(RATE) * sizeof(float));
    check_amounts();
    check_changes();
    check_drums_do_not_choose();
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        check_dry(engine);
        check_tail(engine, RATE);
        check_tail(engine, engine ? 192000u : 8000u);
        check_duck(engine);
        check_loop(engine, rate[engine % 3]);
        check_prints(engine);
    }
    check_drums_leave();
    return test_finish("test_room");
}
