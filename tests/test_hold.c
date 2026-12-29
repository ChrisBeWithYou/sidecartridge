/* The held chord and stamped commands: where a chord lands and leaves, that the band plays it like a
 * written one, that the block size does not matter, and that prints and replays have what was heard. */
#include "test_util.h"
#include "sc_internal.h"
#include "sc/sc_events.h"

#define RATE 44100u /* at 90 BPM 29400 frames a beat */
#define BEAT 29400
#define BAR  (4 * BEAT)
#define MS(n) ((int64_t)(n) * RATE / 1000)
#define LEAD SC_SEAT_LEAD
#define EVENTS 6000

static int g_all;

static void band(sc_song *s, const char *style, uint8_t engine)
{
    sc_song_demo(s);
    int id = 0;
    while (id < sc_style_count() && strcmp(style, sc_style_id(id))) ++id;
    CHECK(sc_song_apply_style(s, id, 0, 1, false));
    sc_song_set_engine(s, engine);
    CHECK(sc_song_apply_style_sounds(s, id));
    s->tempo_bpm = 90.0f;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (s->seats[i].role == SC_SEAT_DRUMS) s->seats[i].print = 1;
    sc_seat_default(&s->seats[LEAD], SC_SEAT_LEAD);
    s->seats[LEAD].patch.engine = engine;
    s->seats[LEAD].level = 0.3f;
    sc_song_compile(s);
}

/* ---- Commands ----------------------------------------------------------------------------------- */

static sc_chord chord(int degree, int seventh)
{
    sc_slot f;
    sc_chord c;
    memset(&f, 0, sizeof f);
    memset(&c, 0, sizeof c);
    f.degree = (uint8_t)degree;
    if (seventh)
        f.seventh_auto = 1;
    sc_slot_pack(c.h, &f);
    c.top_tone = -1;
    c.top_octave = 4;
    c.length_16ths = 16;
    return c;
}

/* `at` = when it is posted for, `pressed` when the key went down (0 = the same). */
static sc_cmd hold(const sc_song *s, int64_t at, int64_t pressed, int degree, int late_ms)
{
    const sc_chord k = chord(degree, 1);
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_HOLD_CHORD;
    c.frame = (uint64_t)at;
    c.u.hold.pressed = pressed;
    memcpy(c.u.hold.h, k.h, 4);
    c.u.hold.key_root = s->key_root;
    c.u.hold.key_mode = s->key_mode;
    c.u.hold.late_ms = (uint8_t)late_ms;
    return c;
}

static sc_cmd let_go(int64_t at)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_RELEASE_CHORD;
    c.frame = (uint64_t)at;
    return c;
}

static sc_cmd tone(int64_t at, int on, int pitch)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = on ? SC_CMD_NOTE_ON : SC_CMD_NOTE_OFF;
    c.frame = (uint64_t)at;
    c.u.live.seat = LEAD;
    c.u.live.pitch = (uint8_t)pitch;
    c.u.live.velocity = on ? 50000 : 0;
    return c;
}

static sc_cmd of_song(int64_t at, const sc_song *s)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_SONG;
    c.frame = (uint64_t)at;
    c.u.song = s;
    return c;
}

static sc_cmd simple(int64_t at, uint8_t type)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = type;
    c.frame = (uint64_t)at;
    return c;
}

/* ---- Running ------------------------------------------------------------------------------------- */

typedef struct run_log { float *x; sc_ui_event ev[EVENTS]; int count; sc_stats st; } run_log;

/* `block` 0: a different size every time. Commands go in with the block their frame is in, up to 50 ms
 * ahead of it. */
static run_log *play(const sc_song *s, const sc_cmd *m, int n, int64_t frames, uint32_t block)
{
    run_log *r = calloc(1, sizeof *r);
    void *ring_mem = malloc(sc_ui_ring_size());
    if (!r || !ring_mem) exit(2);
    r->x = malloc(sizeof(float) * 2 * (size_t)frames);
    if (!r->x) exit(2);
    sc_ui_ring *ring = sc_ui_ring_init(ring_mem, sc_ui_ring_size());
    test_engine t = te_make(RATE, 1024u);
    sc_engine_set_ui_ring(t.e, ring);
    te_post_song(&t, s);
    int next = 0;
    while (next < n && m[next].frame == 0) /* before the band starts */
        CHECK(sc_engine_post(t.e, &m[next++]));
    te_post(&t, SC_CMD_PLAY);
    uint32_t dice = 7;
    for (int64_t at = 0; at < frames;) {
        dice = dice * 1103515245u + 12345u;
        uint32_t len = block ? block : 1u + (dice >> 16) % 1000u;
        if (len > frames - at) len = (uint32_t)(frames - at);
        const int64_t ahead = block ? 0 : (int64_t)((dice >> 8) % MS(50));
        while (next < n && (int64_t)m[next].frame < at + (int64_t)len + ahead)
            CHECK(sc_engine_post(t.e, &m[next++]));
        sc_engine_render(t.e, r->x + 2 * at, len);
        at += len;
        sc_ui_event ev;
        while (sc_ui_ring_pop(ring, &ev))
            if (r->count < EVENTS) r->ev[r->count++] = ev;
    }
    CHECK(sc_ui_ring_dropped(ring) == 0 && r->count < EVENTS);
    sc_engine_stats(t.e, &r->st);
    te_free(&t);
    free(ring_mem);
    return r;
}

static void drop(run_log *r) { free(r->x); free(r); }

static int64_t first_diff(const float *a, const float *b, int64_t frames)
{
    for (int64_t i = 0; i < 2 * frames; ++i)
        if (a[i] != b[i]) return i / 2;
    return -1;
}

/* Frame of the k-th landing (on = 1) or return (0), -1 if there is none. */
static int64_t change(const run_log *r, int on, int k)
{
    for (int i = 0; i < r->count; ++i)
        if (r->ev[i].type == SC_UI_CHORD && r->ev[i].pitch == on && k-- == 0)
            return (int64_t)r->ev[i].frame;
    return -1;
}

static bool fits(const sc_song *s, int degree, int pitch)
{
    const sc_chord k = chord(degree, 1);
    sc_harmony_frame f;
    sc_harmony_compile_one(s->key_root, s->key_mode, &k, NULL, &f);
    const int iv = (pitch + 12 - f.root_pc) % 12;
    return ((f.stated_mask | f.avail_mask) >> iv) & 1u;
}

/* ---- Where it lands ------------------------------------------------------------------------------- */

static void check_landing(void)
{
    static const struct { int late, delay, window; int64_t want; } k[] = {
        { 0, 0, 90, 0 },     { 0, 0, 0, 0 },     { 20, 0, 90, -1 },   { 60, 50, 90, -1 },
        { 90, 0, 90, -1 },   { 90, 50, 90, -1 }, { 92, 0, 90, BEAT }, { 120, 25, 90, BEAT },
        { 20, 0, 0, BEAT },  { 300, 0, 90, BEAT }, { 600, 50, 90, BEAT },
        { 80, 200, 90, BEAT }, /* told far too late: not in the middle of the beat */
        { 200, 0, 255, BEAT }  /* a quarter of a beat is the most: 166 ms */
    };
    sc_song s;
    band(&s, "soul", SC_ENGINE_CHIP);
    for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) {
        const int64_t pressed = BEAT * 5 + MS(k[i].late), at = pressed + MS(k[i].delay);
        const sc_cmd c = hold(&s, at, pressed, 3, k[i].window);
        run_log *r = play(&s, &c, 1, BEAT * 8, 256);
        const int64_t want = k[i].want < 0 ? at : BEAT * 5 + k[i].want;
        CHECK_MSG(change(r, 1, 0) == want, "case %d: lands at %lld, not %lld", (int)i,
                  (long long)change(r, 1, 0), (long long)want);
        CHECK(r->st.chord_heard == 1 && r->st.chord_down == 1 && r->st.chord_waits == SC_CHORD_WAITS_NOT);
        CHECK(!memcmp(r->st.chord_now.h, c.u.hold.h, 4));
        int bass = 0, comp = 0;
        for (int j = 0; j < r->count; ++j) {
            const sc_ui_event *ev = &r->ev[j];
            if (ev->type != SC_UI_NOTE_ON || ev->seat >= SC_MAX_SEATS)
                continue;
            const int role = s.seats[ev->seat].role;
            if ((int64_t)ev->frame < want || role == SC_SEAT_DRUMS || role == SC_SEAT_LEAD)
                continue;
            if ((int64_t)ev->frame <= want + MS(40)) {
                bass += role == SC_SEAT_BASS;
                comp += role == SC_SEAT_CHORDS;
            }
            if (role == SC_SEAT_CHORDS)
                CHECK_MSG(fits(&s, 3, ev->pitch), "case %d: chord note %d", (int)i, ev->pitch);
        }
        CHECK_MSG(bass >= 1 && comp >= 3, "case %d: %d bass and %d chord notes struck", (int)i, bass, comp);
        drop(r);
    }
}

static void check_release(void)
{
    sc_song s;
    band(&s, "soul", SC_ENGINE_CHIP);
    const int64_t loop = (int64_t)sc_song_loop_frames(&s, RATE);
    static const struct { int64_t on, off, want_on, want_off; } k[] = {
        { BEAT + 5, BEAT * 2 + 9, BEAT + 5, BAR },          /* mid-bar: to the bar line */
        { BEAT * 2 + MS(200), BEAT * 2 + MS(260), BEAT * 3, BAR }, /* a stab, gone before it lands */
        { BEAT * 2 + MS(30), BEAT * 2 + MS(60), BEAT * 2 + MS(30), BAR }, /* let go in the window */
        { BEAT * 3 + MS(200), BEAT * 3 + MS(300), BAR, 2 * BAR }, /* lands on the bar line */
        { BEAT, BAR, BEAT, BAR },                           /* let go on the line itself */
        { BEAT, BAR + 1, BEAT, 2 * BAR },
    };
    for (int pass = 0; pass < 2; ++pass)
        for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) {
            const int64_t to = pass ? loop - BAR : 0; /* and in the loop's last bar, over its end */
            const sc_cmd c[2] = { hold(&s, to + k[i].on, 0, 4, 90), let_go(to + k[i].off) };
            run_log *r = play(&s, c, 2, to + 3 * BAR, 333);
            CHECK_MSG(change(r, 1, 0) == to + k[i].want_on && change(r, 0, 0) == to + k[i].want_off,
                      "pass %d case %d: %lld to %lld", pass, (int)i, (long long)change(r, 1, 0) - to,
                      (long long)change(r, 0, 0) - to);
            CHECK(r->st.chord_heard == 0 && r->st.chord_down == 0);
            drop(r);
        }
    /* Another chord before the loop is back: it follows, and the return is forgotten. */
    const sc_cmd c[4] = { hold(&s, BEAT, 0, 4, 90), let_go(BEAT * 2), hold(&s, BEAT * 2 + 9000, 0, 3, 90),
                          let_go(BAR + BEAT) };
    run_log *r = play(&s, c, 4, 3 * BAR, 256);
    CHECK(change(r, 1, 0) == BEAT && change(r, 1, 1) == BEAT * 3 && change(r, 0, 0) == 2 * BAR &&
          change(r, 0, 1) < 0);
    drop(r);
}

/* ---- Like a written chord --------------------------------------------------------------------------- */

static void check_written(const char *style, uint8_t engine)
{
    sc_song s, w;
    band(&s, style, engine);
    if (!g_all)
        s.chord_count = 2;
    sc_song_compile(&s);
    const int64_t loop = (int64_t)sc_song_loop_frames(&s, RATE);
    w = s;
    w.chord_count = (uint8_t)(loop / BAR);
    for (int i = 0; i < w.chord_count; ++i)
        w.chords[i] = chord(4, 1);
    sc_song_compile(&w);
    CHECK((int64_t)sc_song_loop_frames(&w, RATE) == loop);
    const sc_cmd c[2] = { hold(&s, 1, 0, 4, 90), let_go(3 * loop - 5) };
    run_log *a = play(&s, c, 2, 5 * loop, 256), *b = play(&w, NULL, 0, 3 * loop, 256),
            *p = play(&s, NULL, 0, 5 * loop, 256);
    /* From the second pass on the strikes of the landing have died away. */
    int64_t d = first_diff(a->x + 2 * loop, b->x + 2 * loop, loop);
    CHECK_MSG(d < 0, "%s engine %u: a held chord is not the written one from %lld", style, engine, (long long)d);
    CHECK(first_diff(a->x, p->x, loop) >= 0);
    d = first_diff(a->x + 8 * loop, p->x + 8 * loop, loop);
    CHECK_MSG(d < 0, "%s engine %u: the loop is not back exactly, from %lld", style, engine, (long long)d);
    drop(a);
    drop(b);
    drop(p);
}

/* ---- Block sizes ------------------------------------------------------------------------------------- */

#define MIX 17
static int mixture(sc_cmd m[MIX], const sc_song *s, const sc_song *other)
{
    const int64_t loop = (int64_t)sc_song_loop_frames(s, RATE);
    const sc_cmd k[MIX] = {
        tone(3001, 1, 72),
        hold(s, BEAT + 1801, BEAT + 700, 3, 90),
        tone(BEAT + 9000, 0, 72),
        tone(BEAT + 9000, 1, 76),
        hold(s, BEAT * 2 + 13001, 0, 5, 90),
        hold(s, BEAT * 2 + 14001, 0, 1, 90),
        let_go(BEAT * 3 + 777),
        hold(s, BAR + 40 * 44 + 3, BAR + 3, 4, 90),
        of_song(BAR + 2 * BEAT, other),
        tone(2 * BAR - 100, 0, 76),
        let_go(2 * BAR + BEAT * 3 - 7),
        hold(s, 3 * BAR - 1500, 0, 2, 0),
        of_song(3 * BAR + 9, s),
        let_go(3 * BAR + 10),
        hold(s, loop - 1000, 0, 3, 90),
        simple(loop + BEAT, SC_CMD_STOP),
        simple(loop + BEAT + 6000, SC_CMD_PLAY),
    };
    memcpy(m, k, sizeof k);
    return MIX;
}

static void check_blocks(const char *style, uint8_t engine)
{
    sc_song s, other;
    band(&s, style, engine);
    other = s;
    sc_song_set_take(&other, 3);
    other.key_root = (uint8_t)((other.key_root + 2) % 12);
    sc_song_compile(&other);
    sc_cmd m[MIX];
    const int n = mixture(m, &s, &other);
    const int64_t frames = (int64_t)sc_song_loop_frames(&s, RATE) + 2 * BAR;
    run_log *want = play(&s, m, n, frames, 256);
    CHECK(change(want, 1, 0) >= 0);
    CHECK(want->st.chord_heard == 1); /* still held after stop and play */
    static const uint32_t blocks[] = { 1024u, 64u, 0u };
    for (int i = g_all ? 0 : 2; i < 3; ++i) {
        run_log *r = play(&s, m, n, frames, blocks[i]);
        const int64_t d = first_diff(want->x, r->x, frames);
        CHECK_MSG(d < 0, "%s engine %u: block %u differs from %lld (beat %.3f)", style, engine, blocks[i],
                  (long long)d, (double)d / BEAT);
        drop(r);
    }
    drop(want);
}

/* ---- The rest of the band ------------------------------------------------------------------------------ */

static void check_others(void)
{
    sc_song s, other;
    band(&s, "soul", SC_ENGINE_FM);
    const sc_cmd c[2] = { hold(&s, BEAT + 900, 0, 3, 90), let_go(BAR + 5) };
    run_log *a = play(&s, c, 2, 3 * BAR, 256), *b = play(&s, NULL, 0, 3 * BAR, 256);
    int i = 0, j = 0, hits = 0;
    for (;; ++i, ++j) { /* the drummer goes on as if nothing were held */
        while (i < a->count && (a->ev[i].type != SC_UI_NOTE_ON || s.seats[a->ev[i].seat].role != SC_SEAT_DRUMS)) ++i;
        while (j < b->count && (b->ev[j].type != SC_UI_NOTE_ON || s.seats[b->ev[j].seat].role != SC_SEAT_DRUMS)) ++j;
        if (i >= a->count || j >= b->count)
            break;
        CHECK(a->ev[i].frame == b->ev[j].frame && a->ev[i].pitch == b->ev[j].pitch);
        ++hits;
    }
    CHECK(i >= a->count && j >= b->count && hits > 10);
    drop(a);
    drop(b);

    /* A player who is muted stays silent on a held chord. */
    sc_cmd mute[3];
    memset(mute, 0, sizeof mute);
    mute[0].type = SC_CMD_SEAT_MUTE;
    mute[0].frame = 1;
    mute[0].u.mute.seat = SC_SEAT_BASS;
    mute[0].u.mute.on = 1;
    mute[1] = c[0];
    a = play(&s, mute, 2, 3 * BAR, 256);
    CHECK(change(a, 1, 0) == BEAT + 900);
    for (i = 0; i < a->count; ++i)
        CHECK(a->ev[i].type != SC_UI_NOTE_ON || a->ev[i].seat != SC_SEAT_BASS || a->ev[i].frame < 2);
    drop(a);

    /* A song in another key: the same chord goes on, and the loop's own returns in the new key. */
    other = s;
    other.key_root = (uint8_t)((s.key_root + 1) % 12);
    sc_song_compile(&other);
    const sc_cmd k[3] = { c[0], of_song(BEAT * 2, &other), let_go(2 * BAR + 5) };
    a = play(&s, k, 3, 5 * BAR, 256);
    CHECK(change(a, 0, 0) == 3 * BAR && a->st.song_serial == 2);
    int seen = 0;
    for (i = 0; i < a->count; ++i) {
        const sc_ui_event *ev = &a->ev[i];
        if (ev->type == SC_UI_NOTE_ON && s.seats[ev->seat].role == SC_SEAT_CHORDS &&
            (int64_t)ev->frame > BAR && (int64_t)ev->frame < 3 * BAR - MS(40)) {
            CHECK_MSG(fits(&s, 3, ev->pitch), "note %d at beat %.2f", ev->pitch, (double)ev->frame / BEAT);
            ++seen;
        }
    }
    CHECK(seen > 3);
    drop(a);

    /* Let go just before that song comes in, when it is in the queue already: over at that bar line. A stab
     * that has not been heard yet still gets its bar. */
    static const struct { int64_t on, off, want_off; } g[] = {
        { BEAT, BAR - MS(20), BAR }, { BEAT, BAR - 1, BAR }, { BAR - MS(70), BAR - MS(20), 2 * BAR },
    };
    for (i = 0; i < 3; ++i) {
        const sc_cmd q[3] = { of_song(BEAT / 2, &other), hold(&s, g[i].on, 0, 3, 20), let_go(g[i].off) };
        a = play(&s, q, 3, 4 * BAR, 256);
        CHECK_MSG(change(a, 0, 0) == g[i].want_off, "case %d: let go at beat %.3f", i, (double)change(a, 0, 0) / BEAT);
        CHECK(a->st.song_serial == 2 && !a->st.chord_heard);
        drop(a);
    }
}

/* A stamped note sounds on its frame; one from the past or far ahead sounds at once. */
static void check_stamps(void)
{
    sc_song s;
    band(&s, "soul", SC_ENGINE_CHIP);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (i != LEAD) s.seats[i].enabled = 0;
    sc_song_compile(&s);
    static const struct { int64_t frame, want; } k[] = { { 5000, 5000 }, { 4097, 4097 }, { 4096, 4096 },
                                                         { 100, 4096 }, { 4096 + 44100, 4096 } };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) {
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, &s);
        free(te_render(&t, 4096, 512));
        const sc_cmd c = tone(k[i].frame, 1, 72);
        CHECK(sc_engine_post(t.e, &c));
        float *x = te_render(&t, 2048, 512);
        int64_t at = 0;
        while (at < 2048 && x[2 * at] == 0.0f && x[2 * at + 1] == 0.0f) ++at;
        CHECK_MSG(at + 4096 == k[i].want, "stamp %lld sounds at %lld", (long long)k[i].frame, (long long)at + 4096);
        free(x);
        te_free(&t);
    }
}

/* ---- Every 16th of a bar ------------------------------------------------------------------------------ */

/* At a change no key is struck twice, the bass strikes once and the others a chord. A note may lean ahead of its beat as in any other bar, so the change begins a bit early;
 * landing late it cannot, and what the loop struck on the beat before it is not part of it. */
static void check_change(const sc_song *s, const run_log *r, int64_t at, bool late, const char *what)
{
    static int64_t since[SC_MAX_SEATS][128]; /* 0 = up; frame + 1 */
    memset(since, 0, sizeof since);
    int doubled = 0, struck[SC_MAX_SEATS] = { 0 };
    const int64_t from = late ? at : at - MS(45), to = at + MS(45);
    for (int i = 0; i < r->count && (int64_t)r->ev[i].frame <= to; ++i) {
        const sc_ui_event *ev = &r->ev[i];
        if ((ev->type != SC_UI_NOTE_ON && ev->type != SC_UI_NOTE_OFF) || ev->seat >= SC_MAX_SEATS)
            continue;
        const int role = s->seats[ev->seat].role, k = ev->pitch & 127;
        if (role != SC_SEAT_CHORDS && role != SC_SEAT_SECTION && role != SC_SEAT_BASS)
            continue;
        if (ev->type == SC_UI_NOTE_OFF) {
            since[ev->seat][k] = 0;
            continue;
        }
        if ((int64_t)ev->frame >= from) {
            ++struck[ev->seat];
            doubled += since[ev->seat][k] > from;
        }
        since[ev->seat][k] = (int64_t)ev->frame + 1;
    }
    CHECK_MSG(doubled == 0, "%s: %d keys struck twice", what, doubled);
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        const int role = s->seats[p].role;
        if (s->seats[p].enabled && role == SC_SEAT_BASS)
            CHECK_MSG(struck[p] == 1, "%s: the bass strikes %d times", what, struck[p]);
        else if (s->seats[p].enabled && (role == SC_SEAT_CHORDS || role == SC_SEAT_SECTION))
            CHECK_MSG(struck[p] >= 2 && struck[p] <= SC_MAX_CHORD_NOTES, "%s: seat %d strikes %d notes", what, p,
                      struck[p]);
    }
}

/* No voice of the old chord sounds on once the change is over (looked at from inside:
 * a sound that dies away by itself has no note off in the events). */
static void check_voices(const sc_song *s, const sc_cmd *c, int n, int64_t at, const char *what)
{
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    int next = 0;
    int64_t pos = 0;
    const int64_t to = at + MS(80);
    float x[2 * 256];
    while (pos < to) {
        const uint32_t len = to - pos < 256 ? (uint32_t)(to - pos) : 256u;
        while (next < n && (int64_t)c[next].frame < pos + len)
            CHECK(sc_engine_post(t.e, &c[next++]));
        sc_engine_render(t.e, x, len);
        pos += len;
    }
    const sc_hold *h = &t.e->hold;
    const uint8_t now = h->now.id;
    int old = 0, twice = 0;
    for (int i = 0; i < SC_MAX_VOICES; ++i) {
        const sc_voice *v = &t.e->pool.voices[i];
        const int role = s->seats[v->seat].role;
        if (!v->active || v->released || (role != SC_SEAT_CHORDS && role != SC_SEAT_SECTION && role != SC_SEAT_BASS))
            continue;
        old += v->layer != now && !(h->at != SC_NEVER && v->layer == h->next.id);
        for (int j = i + 1; j < SC_MAX_VOICES; ++j) {
            const sc_voice *w = &t.e->pool.voices[j];
            twice += w->active && !w->released && w->seat == v->seat && w->pitch == v->pitch;
        }
    }
    CHECK_MSG(old == 0, "%s: %d voices of the old chord are held", what, old);
    CHECK_MSG(twice == 0, "%s: %d voices are held twice", what, twice);
    te_free(&t);
}

/* Pressed on every 16th of the second bar, a little early, on it and a little late; let go two beats on. */
static void check_sixteenths(const char *style, uint8_t engine)
{
    sc_song s;
    band(&s, style, engine);
    s.chord_count = 2;
    int id = 0;
    while (id < sc_style_count() && strcmp(style, sc_style_id(id))) ++id;
    CHECK(sc_song_seat_player(&s, SC_SEAT_SECTION, SC_SEAT_SECTION, id, 2)); /* every kind of seat plays */
    s.seats[SC_SEAT_SECTION].enabled = s.seats[SC_SEAT_ARP].enabled = 1;
    sc_song_compile(&s);
    static const int off_ms[3] = { 0, -20, 30 };
    char what[80];
    for (int k = 0; k < 16; ++k)
        for (int o = 0; o < (g_all ? 3 : 1); ++o) {
            const int64_t at = BAR + (int64_t)k * BEAT / 4 + MS(off_ms[o]);
            const int64_t beat = at / BEAT * BEAT, land = at - beat <= MS(SC_LATE_MS) ? at : beat + BEAT;
            const int64_t up = at + 2 * BEAT; /* later than the landing */
            const int64_t back = (up + BAR - 1) / BAR * BAR;
            const sc_cmd c[3] = { hold(&s, at, 0, 3, SC_LATE_MS), let_go(up), simple(back + BAR / 2, SC_CMD_STOP) };
            run_log *r = play(&s, c, 3, back + BAR / 2 + 2 * BEAT, 256);
            snprintf(what, sizeof what, "%s engine %u, 16th %d %+d ms", style, engine, k + 1, off_ms[o]);
            CHECK_MSG(change(r, 1, 0) == land && change(r, 1, 1) < 0, "%s: lands at %lld, not %lld", what,
                      (long long)change(r, 1, 0), (long long)land);
            CHECK_MSG(change(r, 0, 0) == back && change(r, 0, 1) < 0, "%s: back at %lld, not %lld", what,
                      (long long)change(r, 0, 0), (long long)back);
            check_change(&s, r, land, land == at, what);
            check_change(&s, r, back, false, what);
            check_voices(&s, c, 1, land, what);
            check_voices(&s, c, 2, back, what);
            drop(r);
        }
}

/* ---- Prints ------------------------------------------------------------------------------------------ */

typedef struct sink { float *x; int64_t n, cap; } sink;
static bool take_in(void *user, const float *x, uint32_t frames)
{
    sink *k = user;
    if (k->n + frames > k->cap) return false;
    memcpy(k->x + 2 * k->n, x, sizeof(float) * 2u * frames);
    k->n += frames;
    return true;
}

static void check_print(const char *style, uint8_t engine)
{
    sc_song s;
    sc_print p;
    sc_print_plan q;
    band(&s, style, engine);
    sc_print_default(&p);
    p.start = SC_PRINT_START_CLEAN;
    p.loops = 1;
    CHECK(sc_print_plan_make(&s, &p, RATE, &q));
    const int64_t pre = (int64_t)q.preroll_frames, len = (int64_t)q.frames;
    /* From the downbeat; the first is held from before it. */
    const sc_cmd line[] = { hold(&s, 0, 0, 3, 90), tone(9001, 1, 74), tone(30000, 0, 74),
                            hold(&s, BAR + 2205 + 11, BAR + 11, 4, 90), let_go(BAR + 3 * BEAT + 500),
                            hold(&s, 3 * BAR + 9000, 0, 1, 90) };
    enum { N = sizeof line / sizeof line[0] };
    sc_cmd m[N + 2], h[N];
    m[0] = hold(&s, 5000, 0, 5, 90); /* a chord that is let go again in the count-in */
    m[1] = let_go(9000);
    for (int i = 0; i < N; ++i) {
        h[i] = line[i];
        m[i + 2] = line[i];
        m[i + 2].frame += (uint64_t)pre;
        if (line[i].u.hold.pressed && line[i].type == SC_CMD_HOLD_CHORD)
            m[i + 2].u.hold.pressed += pre;
    }
    h[0].frame = 0;
    m[2].frame = (uint64_t)(pre - 7000);

    run_log *want = play(&s, h, N, len, 256);
    float *whole = NULL;
    static sc_played got[2][64];
    int count[2] = { 0, 0 };
    for (int b = 0; b < 2; ++b) {
        test_engine t = te_make(RATE, 1024u);
        te_post_song(&t, &s);
        sc_cmd c = simple(0, SC_CMD_PRINT);
        c.u.print = p;
        CHECK(sc_engine_post(t.e, &c));
        const int64_t total = pre + len + 8192;
        float *x = malloc(sizeof(float) * 2 * (size_t)total);
        if (!x) exit(2);
        int next = 0;
        for (int64_t at = 0; at < total;) {
            uint32_t n = b ? 777u : 256u;
            if (n > total - at) n = (uint32_t)(total - at);
            while (next < N + 2 && (int64_t)m[next].frame < at + n)
                CHECK(sc_engine_post(t.e, &m[next++]));
            sc_engine_render(t.e, x + 2 * at, n);
            at += n;
        }
        const int64_t d = first_diff(x + 2 * pre, want->x, len);
        CHECK_MSG(d < 0, "%s engine %u: the print differs from playback at %lld (beat %.3f)", style, engine,
                  (long long)d, (double)d / BEAT);
        CHECK(buf_peak(x, (size_t)(2 * pre)) == 0.0f && buf_peak(x + 2 * (pre + len), 2 * 8192) == 0.0f);
        count[b] = sc_engine_played(t.e, got[b], 64);
        CHECK(sc_played_chords(got[b], count[b]) == 3);
        CHECK(sc_played_seats(got[b], count[b]) == 1u << LEAD);
        te_free(&t);
        if (b) free(x); else whole = x;
    }
    CHECK(count[0] == count[1] && !memcmp(got[0], got[1], sizeof got[0]));

    /* The replay is the print, and its stems add up to it. */
    sink k = { malloc(sizeof(float) * 2 * (size_t)(len + 8192)), 0, len + 8192 };
    if (!k.x) exit(2);
    test_engine t = te_make(RATE, 512u);
    for (int pass = 0; pass < 2; ++pass) { /* twice with one engine: nothing is held over */
        k.n = 0;
        CHECK(sc_print_replay(t.e, &s, &p, got[0], count[0], take_in, &k) == (uint64_t)len);
        const int64_t d = first_diff(k.x, whole + 2 * pre, len);
        CHECK_MSG(d < 0, "%s engine %u: the replay differs at %lld", style, engine, (long long)d);
    }
    if (g_all) {
        double *sum = calloc((size_t)(2 * len), sizeof *sum);
        if (!sum) exit(2);
        for (int seat = 0; seat < SC_MAX_SEATS; ++seat) {
            if (!((q.seats | 1u << LEAD) >> seat & 1u)) continue;
            sc_print one = p;
            one.stem = (uint8_t)(1u << seat);
            k.n = 0;
            CHECK(sc_print_replay(t.e, &s, &one, got[0], count[0], take_in, &k) == (uint64_t)len);
            for (int64_t i = 0; i < 2 * len; ++i) sum[i] += k.x[i];
        }
        double worst = 0.0;
        for (int64_t i = 0; i < 2 * len; ++i)
            worst = fmax(worst, fabs(sum[i] - whole[2 * pre + i]));
        CHECK_MSG(worst < 2e-5, "%s engine %u: stems are off by %g", style, engine, worst);
        free(sum);
    }
    te_free(&t);
    free(k.x);
    free(whole);
    drop(want);
}

int main(int argc, char **argv)
{
    (void)argv;
    g_all = argc > 1;
    check_stamps();
    check_landing();
    check_release();
    check_others();
    static const char *const styles[] = { "soul", "jazz", "funk", "latin", "disco" };
    for (int i = 0; i < 5; ++i) {
        if (!g_all && i > 1) break;
        const uint8_t engine = (uint8_t)i; /* chip, fm, wave, 6581, quad */
        check_written(styles[i], engine);
        check_sixteenths(styles[i], engine);
        check_blocks(styles[i], engine);
        check_print(styles[i], engine);
    }
    return test_finish("test_hold");
}
