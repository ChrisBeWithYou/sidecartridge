/* What is played live: notes, seat mutes and fills. Everything posted sounds in the next block,
 * or lands on the exact frame of the musical point it names; the rest of the band is not
 * touched, and prints know nothing of it. */
#include "test_util.h"
#include "sc_internal.h"
#include "sc/sc_events.h"

#define RATE 48000u

/* Live notes sound in the block they are posted before; note off ends them. */
static void check_notes(void)
{
    test_engine t = te_make(48000u, 256u);
    float *pre = te_render(&t, 256, 256);
    CHECK(buf_peak(pre, 512) == 0.0f);
    free(pre);

    CHECK(te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_CHORDS, 69, 60000));
    float *b = te_render(&t, 256, 256);
    size_t first = (size_t)-1;
    for (size_t i = 0; i < 256; ++i)
        if (b[2 * i] != 0.0f) { first = i; break; }
    CHECK_MSG(first == 0, "first sound at frame %zu, expected 0", first);
    CHECK(buf_peak(b, 512) > 0.01f);
    /* the attack ramps: no jump to full level on the first sample */
    CHECK_MSG(fabsf(b[0]) < 0.01f, "first sample %f", (double)b[0]);
    free(b);

    sc_stats st;
    sc_engine_stats(t.e, &st);
    CHECK(st.voices_active == 1);
    CHECK(st.playing == 0);

    /* note off: the release ramp ends in exact silence within 50 ms */
    CHECK(te_post_note(&t, SC_CMD_NOTE_OFF, SC_SEAT_CHORDS, 69, 0));
    float *r = te_render(&t, 4800, 256);
    /* the DC blocker leaves a decaying tail; check it is small and decaying */
    float tail = buf_peak(r + 2 * 2400, 2 * 2400);
    CHECK_MSG(tail < 1e-3f, "tail after release %f", (double)tail);
    free(r);
    sc_engine_stats(t.e, &st);
    CHECK(st.voices_active == 0);

    /* velocity zero behaves as note off; bass part sounds too */
    CHECK(te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_BASS, 36, 50000));
    float *c = te_render(&t, 256, 256);
    CHECK(buf_peak(c, 512) > 0.01f);
    free(c);
    CHECK(te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_BASS, 36, 0));
    free(te_render(&t, 4800, 256));
    sc_engine_stats(t.e, &st);
    CHECK(st.voices_active == 0);

    /* voice stealing: more notes than voices */
    for (int i = 0; i < SC_MAX_VOICES + 8; ++i)
        te_post_note(&t, SC_CMD_NOTE_ON, SC_SEAT_ARP, (uint8_t)(40 + i), 40000);
    float *d = te_render(&t, 256, 256);
    CHECK(buf_finite(d, 512));
    CHECK(buf_peak(d, 512) < 1.0f);
    free(d);
    sc_engine_stats(t.e, &st);
    CHECK_MSG(st.voices_stolen == 8, "stolen %u", st.voices_stolen);
    CHECK(st.voices_active == SC_MAX_VOICES);
    CHECK(te_post(&t, SC_CMD_ALL_NOTES_OFF));
    free(te_render(&t, 9600, 256));
    sc_engine_stats(t.e, &st);
    CHECK(st.voices_active == 0);

    te_free(&t);
}

/* ---- A run: a song, commands at given frames, the sound and the events ------------------- */

#define MAX_MOVES  32
#define MAX_EVENTS 8192

typedef struct move { int64_t at; sc_cmd cmd; } move;

typedef struct run {
    float *x;
    size_t frames;
    int    n;
    sc_ui_event ev[MAX_EVENTS];
    sc_stats st;
} run;

static move mute_at(int64_t at, int seat, int on, int quantize)
{
    move m;
    memset(&m, 0, sizeof m);
    m.at = at;
    m.cmd.type = SC_CMD_SEAT_MUTE;
    m.cmd.u.mute.seat = (uint8_t)seat;
    m.cmd.u.mute.on = (uint8_t)on;
    m.cmd.u.mute.quantize = (uint8_t)quantize;
    return m;
}

static move fill_at(int64_t at, int length, int energy)
{
    move m;
    memset(&m, 0, sizeof m);
    m.at = at;
    m.cmd.type = SC_CMD_FILL;
    m.cmd.u.fill.length = (uint8_t)length;
    m.cmd.u.fill.energy = (uint8_t)energy;
    return m;
}

static move post_at(int64_t at, uint8_t type)
{
    move m;
    memset(&m, 0, sizeof m);
    m.at = at;
    m.cmd.type = type;
    return m;
}

static move song_at(int64_t at, const sc_song *s)
{
    move m = post_at(at, SC_CMD_SONG);
    m.cmd.u.song = s;
    return m;
}

static int g_offset_seat = -1; /* seat whose notes are all played this much off the grid */
static int32_t g_offset;

/* Plays the song from frame 0. A block ends early where a move is due, as a press falls
 * between two blocks. */
static run *play(const sc_song *s, const move *m, int moves, size_t frames, uint32_t block)
{
    test_engine t = te_make(RATE, 1024u);
    run *r = calloc(1, sizeof *r);
    void *mem = malloc(sc_ui_ring_size());
    if (!r || !mem) exit(2);
    sc_ui_ring *ring = sc_ui_ring_init(mem, sc_ui_ring_size());
    r->x = malloc(sizeof(float) * 2 * frames);
    if (!r->x) exit(2);
    r->frames = frames;
    sc_engine_set_ui_ring(t.e, ring);
    if (g_offset_seat >= 0)
        sc__engine_debug_offset(t.e, (uint8_t)g_offset_seat, g_offset);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    int next = 0;
    for (size_t at = 0; at < frames;) {
        size_t n = frames - at < block ? frames - at : block;
        for (; next < moves && (size_t)m[next].at <= at; ++next)
            CHECK(sc_engine_post(t.e, &m[next].cmd));
        if (next < moves && (size_t)m[next].at - at < n)
            n = (size_t)m[next].at - at;
        sc_engine_render(t.e, r->x + 2 * at, (uint32_t)n);
        at += n;
        while (r->n < MAX_EVENTS && sc_ui_ring_pop(ring, &r->ev[r->n]))
            r->n++;
    }
    CHECK(sc_ui_ring_dropped(ring) == 0 && r->n < MAX_EVENTS);
    sc_engine_stats(t.e, &r->st);
    free(mem);
    te_free(&t);
    return r;
}

static void drop(run *r)
{
    free(r->x);
    free(r);
}

static size_t first_diff(const float *a, const float *b, size_t from, size_t to)
{
    for (size_t i = 2 * from; i < 2 * to; ++i)
        if (a[i] != b[i]) return i / 2;
    return (size_t)-1;
}

static size_t last_diff(const float *a, const float *b, size_t from, size_t to)
{
    for (size_t i = 2 * to; i > 2 * from; --i)
        if (a[i - 1] != b[i - 1]) return (i - 1) / 2;
    return from;
}

/* The n-th event of this type and seat (-1: any), or NULL. */
static const sc_ui_event *find_event(const run *r, int type, int seat, int n)
{
    for (int i = 0; i < r->n; ++i)
        if (r->ev[i].type == type && (seat < 0 || r->ev[i].seat == seat) && n-- == 0)
            return &r->ev[i];
    return NULL;
}

static int count_ons(const run *r, int seat, int64_t from, int64_t to)
{
    int n = 0;
    for (int i = 0; i < r->n; ++i)
        n += r->ev[i].type == SC_UI_NOTE_ON && r->ev[i].seat == seat && r->ev[i].frame >= from &&
             r->ev[i].frame < to;
    return n;
}

/* True if both runs start the same notes in [from, to). `seat` -1: every seat; `but` leaves one
 * out; at frame `land` the drums of `pitches` are not compared. */
static bool same_ons(const run *a, const run *b, int seat, int but, int64_t from, int64_t to,
                     int64_t land, unsigned pitches)
{
    int i = 0, k = 0;
    for (;;) {
        const sc_ui_event *e[2] = { NULL, NULL };
        const run *r[2] = { a, b };
        int *at[2] = { &i, &k };
        for (int s = 0; s < 2; ++s)
            for (; *at[s] < r[s]->n && !e[s]; ++*at[s]) {
                const sc_ui_event *v = &r[s]->ev[*at[s]];
                if (v->type != SC_UI_NOTE_ON || v->frame < from || v->frame >= to ||
                    v->seat == but || (seat >= 0 && v->seat != seat))
                    continue;
                /* the groove may play its own up to 10 ms around the line */
                if (land >= 0 && v->frame > land - 480 && v->frame < land + 480 && v->pitch < 32 &&
                    ((pitches >> v->pitch) & 1u))
                    continue;
                e[s] = v;
            }
        if (!e[0] || !e[1])
            return e[0] == e[1];
        if (e[0]->frame != e[1]->frame || e[0]->seat != e[1]->seat ||
            e[0]->pitch != e[1]->pitch || e[0]->velocity != e[1]->velocity)
            return false;
    }
}

static int style_id(const char *id)
{
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(id, sc_style_id(i))) return i;
    return -1;
}

static int g_drums = -1;

/* A band with a drummer, in the demo's four bars. */
static void band(sc_song *s, const char *style, uint8_t engine)
{
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, style_id(style), 0, 1, false));
    s->seats[SC_SEAT_ARP].enabled = 0;
    sc_song_set_engine(s, engine);
    g_drums = sc_song_find_seat(s, SC_SEAT_DRUMS);
    CHECK(g_drums >= 0);
}

static size_t loop_of(const sc_song *s) { return (size_t)sc_song_loop_frames(s, RATE); }

/* Frame of a 16th counted from the start, over any number of loops. */
static int64_t frame_of(const sc_song *s, int64_t sixteenth)
{
    const int64_t loop = sc__song_total_ticks(s) / SC_TICKS_PER_16;
    return sixteenth / loop * (int64_t)loop_of(s) +
           sc__tick_frames(s, RATE, sixteenth % loop * SC_TICKS_PER_16);
}

/* ---- Mutes --------------------------------------------------------------------------- */

/* The seat is gone within its fade, without a click, and the others do not notice: from then
 * on the render is the one in which that seat has no level. */
static void check_mute_now(uint8_t engine)
{
    sc_song s;
    band(&s, "soul", engine);
    sc_seat_default(&s.seats[4], SC_SEAT_SECTION);
    s.seats[4].feel.pattern = 1;
    s.seats[4].level = 0.2f;
    s.seats[4].patch.engine = engine;
    const size_t frames = loop_of(&s) * 2;
    const int seats[] = { SC_SEAT_CHORDS, SC_SEAT_BASS, 4, g_drums };
    const int fade_ms[] = { 60, 10, 60, 5 };
    run *whole = play(&s, NULL, 0, frames, 256);
    for (int k = 0; k < 4; ++k) {
        const int seat = seats[k];
        int64_t at = 0; /* 20 ms into one of its notes */
        for (int i = 0; i < whole->n && at == 0; ++i)
            if (whole->ev[i].type == SC_UI_NOTE_ON && whole->ev[i].seat == seat &&
                whole->ev[i].frame > frame_of(&s, 17))
                at = whole->ev[i].frame + 960;
        const move m = mute_at(at, seat, 1, SC_QUANT_NOW);
        run *r = play(&s, &m, 1, frames, 256);
        sc_song q = s;
        q.seats[seat].level = 1.2e-38f; /* flushed to zero; at 0 the chords would revoice */
        run *without = play(&q, NULL, 0, frames, 256);

        const size_t start = first_diff(r->x, whole->x, 0, frames);
        CHECK_MSG(start != (size_t)-1 && start >= (size_t)at, "seat %d starts at %zu", seat, start);
        const size_t end = (size_t)at + (size_t)fade_ms[k] * RATE / 1000u;
        float left = 0.0f, jump = 0.0f, usual = 0.0f;
        for (size_t i = end; i < frames; ++i)
            left = fmaxf(left, fabsf(r->x[2 * i] - without->x[2 * i]));
        for (size_t i = 1; i < end; ++i) {
            const float d = fabsf((r->x[2 * i] - without->x[2 * i]) -
                                  (r->x[2 * i - 2] - without->x[2 * i - 2]));
            if (i < (size_t)at) usual = fmaxf(usual, d);
            else jump = fmaxf(jump, d);
        }
        const size_t settled = last_diff(r->x, without->x, (size_t)at, frames);
        printf("  engine %u seat %d: left after %d ms %.6f, same samples after %.0f ms, "
               "step %.4f (playing %.4f)\n", engine, seat, fade_ms[k], (double)left,
               1000.0 * (double)(settled - (size_t)at) / RATE, (double)jump, (double)usual);
        CHECK_MSG(left < 0.01f, "seat %d: %.5f left", seat, (double)left);
        CHECK_MSG(settled < (size_t)at + RATE, "seat %d settles at %zu", seat, settled);
        CHECK_MSG(jump <= usual, "seat %d clicks: %.4f, usual %.4f", seat, (double)jump, (double)usual);
        CHECK(same_ons(r, whole, -1, seat, 0, (int64_t)frames, -1, 0));
        CHECK(count_ons(r, seat, at, (int64_t)frames) == 0 && count_ons(whole, seat, at, (int64_t)frames) > 0);
        CHECK(r->st.live_mutes == 1u << seat && r->st.live_waiting == 0);
        const sc_ui_event *ev = find_event(r, SC_UI_MUTE, -1, 0);
        CHECK(ev && ev->frame == at && ev->seat == seat && ev->pitch == 1);
        CHECK(!find_event(r, SC_UI_MUTE, -1, 1));
        CHECK(start < (size_t)at + 48u); /* heard in the first millisecond */
        drop(r);
        drop(without);
    }
    drop(whole);
}

/* Unmuting anywhere brings back exactly the notes from there on, those the generator had
 * queued before the press included. */
static void check_unmute(void)
{
    sc_song s;
    band(&s, "funk", SC_ENGINE_CHIP);
    const size_t loop = loop_of(&s), frames = loop * 3;
    run *whole = play(&s, NULL, 0, frames, 256);
    const int seat = SC_SEAT_BASS;
    const int64_t off = frame_of(&s, 9) + 77;
    int tried = 0;
    for (int i = 0; i < whole->n && tried < 8; ++i) {
        const sc_ui_event *n = &whole->ev[i];
        if (n->type != SC_UI_NOTE_ON || n->seat != seat || n->frame < off + 9600)
            continue;
        /* just before, 60 ms before (already queued), on it, and just after it */
        const int64_t early[] = { 1, 2880, 0, -1 };
        const int64_t back = n->frame - early[tried++ % 4];
        const move m[2] = { mute_at(off, seat, 1, SC_QUANT_NOW), mute_at(back, seat, 0, SC_QUANT_NOW) };
        run *r = play(&s, m, 2, frames, 256);
        CHECK(count_ons(r, seat, off, back) == 0);
        CHECK(same_ons(r, whole, -1, -1, 0, off, -1, 0));
        CHECK(same_ons(r, whole, -1, -1, back, (int64_t)frames, -1, 0));
        CHECK(r->st.live_mutes == 0);
        const size_t d = first_diff(r->x, whole->x, loop * 2, frames);
        CHECK_MSG(d == (size_t)-1, "last pass differs at %zu", d);
        drop(r);
    }
    CHECK(tried == 8);
    drop(whole);
}

/* Mutes at a musical point land on its frame, and a note counts by where it is written. */
static void check_quantized(void)
{
    sc_song s;
    band(&s, "rock", SC_ENGINE_CHIP);
    s.tempo_bpm = 97.3f; /* no whole number of frames */
    s.seats[SC_SEAT_BASS].feel.loose_ms = 0; /* its notes on their exact frames, g_offset apart */
    const size_t frames = loop_of(&s) * 2;
    const int seat = SC_SEAT_BASS, every[] = { 1, 1, 4, 16 };
    const int64_t steps[] = { 3, 14, 31, 63 }; /* the last lands on the loop point */
    for (int early = 0; early < 2; ++early) {
        g_offset_seat = early ? seat : -1;
        g_offset = -960; /* 20 ms ahead of the beat */
        run *whole = play(&s, NULL, 0, frames, 256);
        for (int q = SC_QUANT_16TH; q <= SC_QUANT_BAR; ++q)
            for (int k = 0; k < 4; ++k) {
                const int64_t press = frame_of(&s, steps[k]) + 1 + 321 * k;
                const int64_t line = frame_of(&s, (steps[k] / every[q] + 1) * every[q]);
                const int64_t back = frame_of(&s, 80);
                const move m[2] = { mute_at(press, seat, 1, q),
                                    mute_at(back - 1500, seat, 0, SC_QUANT_BAR) };
                run *r = play(&s, m, 2, frames, 333);
                const sc_ui_event *e0 = find_event(r, SC_UI_MUTE, seat, 0);
                const sc_ui_event *e1 = find_event(r, SC_UI_MUTE, seat, 1);
                CHECK_MSG(e0 && e0->frame == line, "quantize %d step %d: %lld, not %lld", q,
                          (int)steps[k], e0 ? (long long)e0->frame : -1, (long long)line);
                CHECK(e1 && e1->frame == back && e1->pitch == 0);
                const int64_t lead = early ? 960 : 0;
                CHECK(count_ons(r, seat, line - lead, back - lead) == 0);
                CHECK(count_ons(whole, seat, back - lead, back - lead + 1) == 1);
                CHECK(same_ons(r, whole, seat, -1, 0, line - lead, -1, 0));
                CHECK(same_ons(r, whole, seat, -1, back - lead, (int64_t)frames, -1, 0));
                CHECK(same_ons(r, whole, -1, seat, 0, (int64_t)frames, -1, 0));
                drop(r);
            }
        drop(whole);
    }
    g_offset_seat = -1;

    /* On the line itself, now; the opposite command takes a waiting one back; the newest
     * command counts; an unknown seat is ignored. */
    const int64_t bar = frame_of(&s, 16);
    const move a[] = { mute_at(bar, 0, 1, SC_QUANT_BAR), mute_at(bar, 200, 1, SC_QUANT_NOW),
                       mute_at(bar + 100, 1, 1, SC_QUANT_BAR), mute_at(bar + 200, 1, 0, SC_QUANT_BAR),
                       mute_at(bar + 300, 3, 1, SC_QUANT_BAR), mute_at(bar + 400, 3, 1, SC_QUANT_BEAT) };
    run *r = play(&s, a, 6, frames, 64);
    const sc_ui_event *e = find_event(r, SC_UI_MUTE, 0, 0);
    CHECK(e && e->frame == bar);
    CHECK(!find_event(r, SC_UI_MUTE, 1, 0));
    e = find_event(r, SC_UI_MUTE, 3, 0);
    CHECK(e && e->frame == frame_of(&s, 20) && !find_event(r, SC_UI_MUTE, 3, 1));
    CHECK(r->st.live_mutes == ((1u << 0) | (1u << 3)) && r->st.live_waiting == 0);
    drop(r);
    r = play(&s, a, 3, (size_t)bar + 200, 64);
    CHECK(r->st.live_waiting == 1u << 1 && r->st.live_mutes == 1u);
    drop(r);
}

/* Mutes outlive snapshots, stop and play; a reset clears everything. */
static void check_state(void)
{
    sc_song s, other;
    band(&s, "soul", SC_ENGINE_CHIP);
    other = s;
    other.tempo_bpm = 90.0f;
    other.seats[SC_SEAT_BASS].take_seed ^= 77u;
    const size_t loop = loop_of(&s), frames = loop * 3;
    const int64_t bar2 = frame_of(&s, 32);
    const move m[] = { mute_at(1000, SC_SEAT_BASS, 1, SC_QUANT_NOW), song_at(bar2 - 9000, &other),
                       mute_at((int64_t)loop * 2, SC_SEAT_CHORDS, 1, SC_QUANT_BAR),
                       post_at((int64_t)loop * 2 + 5000, SC_CMD_LIVE_RESET) };
    run *r = play(&s, m, 2, frames, 256);
    CHECK(r->st.song_serial == 2 && r->st.live_mutes == 1u << SC_SEAT_BASS);
    CHECK(count_ons(r, SC_SEAT_BASS, 1000, (int64_t)frames) == 0);
    CHECK(count_ons(r, SC_SEAT_CHORDS, bar2, (int64_t)frames) > 0);
    drop(r);
    r = play(&s, m, 4, frames, 256);
    CHECK(r->st.live_mutes == 0 && r->st.live_waiting == 0);
    CHECK(count_ons(r, SC_SEAT_BASS, (int64_t)loop * 2 + 5000, (int64_t)frames) > 0);
    const sc_ui_event *e = find_event(r, SC_UI_MUTE, SC_SEAT_BASS, 1);
    CHECK(e && e->pitch == 0 && e->frame == (int64_t)loop * 2 + 5000);
    drop(r);

    /* Stopped, a change waiting for its bar takes effect at once; it holds on the next play. */
    const move p[] = { mute_at(1000, SC_SEAT_BASS, 1, SC_QUANT_BAR), post_at(2000, SC_CMD_STOP),
                       mute_at(3000, SC_SEAT_CHORDS, 1, SC_QUANT_BAR), post_at(9000, SC_CMD_PLAY) };
    r = play(&s, p, 4, loop, 256);
    e = find_event(r, SC_UI_MUTE, SC_SEAT_BASS, 0);
    CHECK(e && e->frame == 2000);
    e = find_event(r, SC_UI_MUTE, SC_SEAT_CHORDS, 0);
    CHECK(e && e->frame == 3000);
    CHECK(count_ons(r, SC_SEAT_BASS, 9000, (int64_t)loop) == 0);
    CHECK(count_ons(r, SC_SEAT_CHORDS, 9000, (int64_t)loop) == 0);
    CHECK(count_ons(r, g_drums, 9000, (int64_t)loop) > 0);
    drop(r);

    /* Notes played by hand sound on a muted seat. */
    move on = post_at(2000, SC_CMD_NOTE_ON);
    on.cmd.u.live.seat = SC_SEAT_BASS;
    on.cmd.u.live.pitch = 40;
    on.cmd.u.live.velocity = 50000;
    const move h[] = { mute_at(1000, SC_SEAT_BASS, 1, SC_QUANT_NOW), on };
    run *with = play(&s, h, 2, 9600, 256);
    r = play(&s, h, 1, 9600, 256);
    CHECK(first_diff(with->x, r->x, 0, 9600) - 2000u < 4u);
    drop(with);
    drop(r);
}

/* ---- Prints ---------------------------------------------------------------------------- */

typedef struct sink_buf { float *x; size_t n, cap; } sink_buf;

static bool collect(void *user, const float *x, uint32_t n)
{
    sink_buf *b = user;
    if (b->n + n > b->cap)
        return false;
    memcpy(b->x + 2 * b->n, x, sizeof(float) * 2 * n);
    b->n += n;
    return true;
}

static void check_prints(void)
{
    sc_song s;
    band(&s, "soul", SC_ENGINE_FM);
    s.seats[g_drums].print = 1;
    sc_print p;
    sc_print_default(&p);
    sc_print_plan plan;
    CHECK(sc_print_plan_make(&s, &p, RATE, &plan));
    const size_t frames = loop_of(&s) * 4;
    move print = post_at(50000, SC_CMD_PRINT);
    print.cmd.u.print = p;
    const int64_t again = 50000 + 240 + (int64_t)(plan.preroll_frames + plan.frames) + 4800;

    run *plain = play(&s, &print, 1, frames, 256);
    const move m[] = { mute_at(1000, SC_SEAT_BASS, 1, SC_QUANT_NOW), mute_at(2000, g_drums, 1, SC_QUANT_NOW),
                       mute_at(49000, SC_SEAT_CHORDS, 1, SC_QUANT_BAR), print,
                       mute_at(200000, SC_SEAT_CHORDS, 0, SC_QUANT_BAR), fill_at(210000, 0, 2),
                       mute_at(220000, SC_SEAT_CHORDS, 1, SC_QUANT_NOW), post_at(again, SC_CMD_PLAY) };
    run *r = play(&s, m, 8, frames, 256);
    CHECK(plain->st.prints_done == 1 && r->st.prints_done == 1);
    const int64_t d0 = (int64_t)plain->st.print_downbeat;
    const sc_ui_event *roll = find_event(r, SC_UI_TRANSPORT, -1, 2); /* play, stop, downbeat */
    CHECK(d0 > 0 && roll && roll->pitch == 1);
    const int64_t d1 = roll ? roll->frame : 0;
    CHECK(memcmp(plain->x + 2 * d0, r->x + 2 * d1, sizeof(float) * 2 * (size_t)plan.frames) == 0);
    CHECK(buf_peak(r->x + 2 * d1, 2 * (size_t)plan.frames) > 0.05f);
    /* Afterwards the mutes are still there; the fill was refused. */
    const unsigned out = 1u << SC_SEAT_BASS | 1u << SC_SEAT_CHORDS | 1u << g_drums;
    CHECK(r->st.live_mutes == out && r->st.fills_refused == 1);
    CHECK(count_ons(r, SC_SEAT_BASS, again, (int64_t)frames) == 0);
    CHECK(count_ons(plain, SC_SEAT_BASS, d0, d0 + (int64_t)plan.frames) > 0);
    CHECK(r->st.playing && r->st.voices_active == 0);

    /* The file print, on an engine that has had mutes, gives the same samples. */
    test_engine t = te_make(RATE, 256u);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    CHECK(sc_engine_post(t.e, &m[0].cmd));
    free(te_render(&t, 9000, 256));
    sink_buf b = { malloc(sizeof(float) * 2 * (size_t)(plan.frames + 1024)), 0,
                   (size_t)plan.frames + 1024 };
    sc_print_render(t.e, &s, &p, collect, &b);
    CHECK(b.n >= plan.frames && memcmp(b.x, plain->x + 2 * d0, sizeof(float) * 2 * (size_t)plan.frames) == 0);
    free(b.x);
    te_free(&t);
    drop(plain);
    drop(r);
}

/* ---- Fills ------------------------------------------------------------------------------- */

/* One press: the groove up to it, hits of the fill, the landing on its exact frame, and from
 * there the groove as if nothing had been. */
static void check_fill(const sc_song *s, const run *plain, int64_t press, int length, int energy,
                       const char *what)
{
    const size_t frames = plain->frames;
    const move m = fill_at(press, length, energy);
    run *r = play(s, &m, 1, frames, 256);
    const int64_t loop_16 = sc__song_total_ticks(s) / SC_TICKS_PER_16;
    int64_t step = 0; /* the last 16th at or before the press */
    while (frame_of(s, step + 1) <= press)
        ++step;
    const int64_t pass = step / loop_16 * loop_16, in = step - pass;
    int64_t line = in / 16 * 16 + 16;
    if (line > loop_16) line = loop_16;
    if (length == SC_FILL_ONE_BAR && in % 16 > 0) { /* the bar after */
        line = line == loop_16 ? loop_16 + (loop_16 < 16 ? loop_16 : 16)
             : line + 16 > loop_16 ? loop_16 : line + 16;
    } else if (length == SC_FILL_TO_BEAT && in / 4 * 4 + 4 < line) {
        line = in / 4 * 4 + 4;
    }
    const int64_t end = frame_of(s, pass + line);
    const bool bar_line = line % 16 == 0 || line >= loop_16;

    const sc_ui_event *on = find_event(r, SC_UI_FILL, -1, 0), *off = find_event(r, SC_UI_FILL, -1, 1);
    CHECK_MSG(on && on->pitch == 1 && on->frame >= press && on->frame <= end && on->seat == g_drums,
              "%s press %lld length %d", what, (long long)press, length);
    CHECK_MSG(off && off->pitch == 0 && off->frame == end, "%s press %lld length %d: lands at %lld, not %lld",
              what, (long long)press, length, off ? (long long)off->frame : -1, (long long)end);
    CHECK(!find_event(r, SC_UI_FILL, -1, 2));
    const unsigned kick = 1u << SC_BAND_DV_KICK, crash = 1u << SC_BAND_DV_CRASH;
    const unsigned land = energy == 2 ? kick | crash : energy == 1 && bar_line ? crash : kick;
    unsigned hit = 0;
    for (int i = 0; i < r->n; ++i)
        if (r->ev[i].type == SC_UI_NOTE_ON && r->ev[i].seat == g_drums && r->ev[i].frame == end)
            hit |= 1u << r->ev[i].pitch;
    CHECK_MSG((hit & land) == land, "%s press %lld: lands on %x, not %x", what, (long long)press, hit, land);

    const int64_t start = length == SC_FILL_ONE_BAR && in % 16 > 0
                              ? frame_of(s, in / 16 * 16 + 16 < loop_16 ? pass + in / 16 * 16 + 16
                                                                        : pass + loop_16) : press;
    CHECK(same_ons(r, plain, -1, g_drums, 0, (int64_t)frames, -1, 0));
    CHECK(same_ons(r, plain, g_drums, -1, 0, start - 480, -1, 0));
    CHECK_MSG(same_ons(r, plain, g_drums, -1, end + 480, (int64_t)frames, -1, 0),
              "%s press %lld: the groove after it changed", what, (long long)press);
    CHECK(same_ons(r, plain, g_drums, -1, end - 1, (int64_t)frames, end, 0xffffffffu));
    if (in % 16 < 15 && length == SC_FILL_TO_BAR) { /* a press on time gets more than a landing */
        CHECK_MSG(count_ons(r, g_drums, press, end) > 0, "%s press %lld: empty", what, (long long)press);
        /* and the hand is on the drums to the end: something in the last 16th or triplet */
        CHECK(count_ons(r, g_drums, frame_of(s, pass + line) - (end - frame_of(s, pass + line - 2)), end) > 0);
    }
    CHECK(r->st.live_fill == SC_FILL_NONE && r->st.fills_refused == 0);
    drop(r);
}

static void check_fills(void)
{
    static const char *const style[] = { "soul", "jazz", "reggae", "latin", "funk", "blues" };
    for (int k = 0; k < 6; ++k) {
        sc_song s;
        band(&s, style[k], k & 1 ? SC_ENGINE_FM : SC_ENGINE_CHIP);
        const size_t frames = loop_of(&s) + loop_of(&s) / 2;
        run *plain = play(&s, NULL, 0, frames, 256);
        for (int step = 0; step < 16; ++step)
            check_fill(&s, plain, frame_of(&s, 16 + step) + (step % 3) * 1700, step % 5 ? 0 : 1 + step % 2,
                       step % 3, style[k]);
        check_fill(&s, plain, frame_of(&s, 61) + 9, SC_FILL_TO_BAR, 1, style[k]); /* over the seam */
        drop(plain);
    }
    /* One bar, and a loop that ends in the middle of one. */
    for (int k = 0; k < 2; ++k) {
        sc_song s;
        band(&s, "rock", SC_ENGINE_CHIP);
        s.chord_count = (uint8_t)(k + 1);
        s.chords[1].length_16ths = 8;
        sc_song_compile(&s);
        const size_t frames = loop_of(&s) * 5;
        run *plain = play(&s, NULL, 0, frames, 256);
        for (int step = 1; step < 40; step += 3)
            for (int length = 0; length < 3; ++length)
                check_fill(&s, plain, frame_of(&s, step) + 50, length, 1, k ? "bar and a half" : "one bar");
        drop(plain);
    }
}

/* Same place in the loop, same fill; other places and takes differ. After a fill has rung out
 * the samples are those of the loop without it. */
static void check_fill_choice(void)
{
    sc_song s;
    band(&s, "soul", SC_ENGINE_CHIP);
    const size_t loop = loop_of(&s);
    const int64_t at = frame_of(&s, 52) + 10;
    const move m[2] = { fill_at(at, 0, 1), fill_at(at + (int64_t)loop, 0, 1) };
    run *r = play(&s, m, 2, loop * 5, 256), *plain = play(&s, NULL, 0, loop * 5, 256);
    int i = 0, k = 0, same = 1, n = 0;
    for (; i < r->n && r->ev[i].frame < at; ++i) {}
    for (; k < r->n && r->ev[k].frame < at + (int64_t)loop; ++k) {}
    for (; i < r->n && r->ev[i].frame < (int64_t)loop; ++i) {
        if (r->ev[i].type != SC_UI_NOTE_ON || r->ev[i].seat != g_drums) continue;
        while (k < r->n && (r->ev[k].type != SC_UI_NOTE_ON || r->ev[k].seat != g_drums)) ++k;
        same &= k < r->n && r->ev[k].frame == r->ev[i].frame + (int64_t)loop &&
                r->ev[k].pitch == r->ev[i].pitch && r->ev[k].velocity == r->ev[i].velocity;
        ++k;
        ++n;
    }
    CHECK(same && n >= 5);
    CHECK(first_diff(r->x, plain->x, 0, loop) >= (size_t)at);
    const size_t d = first_diff(r->x, plain->x, loop * 4, loop * 5);
    CHECK_MSG(d == (size_t)-1, "last pass differs at %zu", d);
    drop(r);
    drop(plain);

    sc_band_drummer dr;
    memset(&dr, 0, sizeof dr);
    dr.loop_ticks = 4 * SC_TICKS_PER_BAR;
    unsigned seen = 0;
    for (uint8_t g = 0; g < SC_BAND_DRUM_COUNT; ++g)
        for (uint32_t seed = 0; seed < 8; ++seed)
            for (int beats = 1; beats <= 4; beats *= 2)
                for (int energy = 0; energy < 3; ++energy) {
                    sc_note out[SC_LIVE_FILL_CAP];
                    dr.groove = g;
                    dr.seed = seed;
                    const int64_t end = 2 * SC_TICKS_PER_BAR, first = end - beats * SC_PPQ;
                    const int c = sc_band_drums_live_fill(&dr, first, first, end, energy, out,
                                                          SC_LIVE_FILL_CAP);
                    CHECK(c >= 2 && c <= SC_LIVE_FILL_CAP - 2);
                    CHECK(c > 0 && out[c - 1].tick >= end - 320);
                    for (int q = 0; q < c; ++q) {
                        CHECK(out[q].tick >= first && out[q].tick < end);
                        seen |= 1u << out[q].pitch;
                    }
                }
    CHECK(seen & (1u << SC_BAND_DV_TOM_FLOOR));
}

/* No drummer: nothing happens, and it is said. A muted drummer ends the fill. */
static void check_fill_refused(void)
{
    sc_song s, off;
    band(&s, "soul", SC_ENGINE_CHIP);
    const size_t frames = loop_of(&s);
    const move f = fill_at(30000, SC_FILL_TO_BAR, 1);
    for (int k = 0; k < 2; ++k) {
        off = s;
        if (k) off.seats[g_drums].muted = 1;
        else   off.seats[g_drums].enabled = 0;
        run *r = play(&off, &f, 1, frames, 256), *plain = play(&off, NULL, 0, frames, 256);
        CHECK(r->st.fills_refused == 1 && first_diff(r->x, plain->x, 0, frames) == (size_t)-1);
        const sc_ui_event *e = find_event(r, SC_UI_FILL, -1, 0);
        CHECK(e && e->frame == 30000 && (e->flags & SC_UI_FLAG_REFUSED));
        drop(r);
        drop(plain);
    }
    const int64_t bar = frame_of(&s, 16);
    const move m[] = { mute_at(1000, g_drums, 1, SC_QUANT_NOW), f, mute_at(bar + 10, g_drums, 0, SC_QUANT_NOW),
                       fill_at(bar + 9000, SC_FILL_TO_BAR, 1), mute_at(bar + 40000, g_drums, 1, SC_QUANT_NOW) };
    run *r = play(&s, m, 5, frames, 256);
    CHECK(r->st.fills_refused == 1 && r->st.live_fill == SC_FILL_NONE);
    CHECK(count_ons(r, g_drums, bar + 40000, (int64_t)frames) == 0);
    const sc_ui_event *e = find_event(r, SC_UI_FILL, g_drums, 1);
    CHECK(e && e->pitch == 0 && e->frame == bar + 40000);
    drop(r);

    /* A whole bar of fill that starts with a new song, at its tempo; then the drums go. */
    sc_song other = s;
    other.tempo_bpm = 140.0f;
    const move n[] = { song_at(bar - 9000, &other), fill_at(bar - 8000, SC_FILL_ONE_BAR, 2) };
    r = play(&s, n, 2, frames, 256);
    const int64_t end = bar + sc__tick_frames(&other, RATE, 2 * SC_TICKS_PER_BAR) -
                        sc__tick_frames(&other, RATE, SC_TICKS_PER_BAR);
    const sc_ui_event *a = find_event(r, SC_UI_FILL, g_drums, 0), *z = find_event(r, SC_UI_FILL, g_drums, 1);
    CHECK_MSG(a && z, "events %d", r->n);
    CHECK(a && z && a->frame >= bar && a->frame < bar + 480 && /* the first hit, with its feel */
          z->frame >= end - 1 && z->frame <= end + 1);
    drop(r);
}

/* ---- Exactness ----------------------------------------------------------------------------- */

static void check_exact(void)
{
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        sc_song s, other;
        band(&s, "funk", engine);
        other = s;
        other.tempo_bpm = 101.0f;
        const size_t frames = loop_of(&s) * 2;
        const move m[] = {
            mute_at(12345, SC_SEAT_BASS, 1, SC_QUANT_NOW), fill_at(40001, SC_FILL_TO_BAR, 2),
            mute_at(60000, SC_SEAT_CHORDS, 1, SC_QUANT_BEAT), mute_at(100003, SC_SEAT_BASS, 0, SC_QUANT_16TH),
            fill_at(130000, SC_FILL_TO_BEAT, 0), mute_at(140000, SC_SEAT_CHORDS, 0, SC_QUANT_BAR),
            fill_at(150000, SC_FILL_TO_BAR, 1), fill_at(170000, SC_FILL_ONE_BAR, 1),
            mute_at(300000, g_drums, 1, SC_QUANT_NOW), song_at(310000, &other),
            mute_at(420007, g_drums, 0, SC_QUANT_BEAT), post_at(600000, SC_CMD_LIVE_RESET)
        };
        const int n = (int)(sizeof m / sizeof m[0]);
        run *a = play(&s, m, n, frames, 256);
        const uint32_t block[] = { 256, 64, 333, 1 };
        for (int k = 0; k < 4; ++k) {
            run *b = play(&s, m, n, k == 3 ? 180000 : frames, block[k]);
            const size_t d = first_diff(a->x, b->x, 0, b->frames);
            CHECK_MSG(d == (size_t)-1, "engine %u block %u differs at %zu", engine, block[k], d);
            CHECK(k == 3 || (a->n == b->n && same_ons(a, b, -1, -1, 0, (int64_t)frames, -1, 0)));
            drop(b);
        }
        CHECK(buf_finite(a->x, 2 * frames));
        drop(a);
    }
}

/* The delay from post to sound inside the engine: a command posted right after a block began is
 * taken up by the next one, on its first frame. */
static void check_latency(void)
{
    sc_song s;
    band(&s, "funk", SC_ENGINE_CHIP);
    const uint32_t block[] = { 64, 256, 333, 1024 };
    for (int k = 0; k < 4; ++k) {
        const size_t frames = 60000;
        run *whole = play(&s, NULL, 0, frames, block[k]);
        size_t worst = 0;
        for (size_t at = 20 * block[k] + 6000 / block[k] * block[k]; at < 40000; at += 7 * block[k]) {
            const move m = mute_at((int64_t)at, SC_SEAT_CHORDS, 1, SC_QUANT_NOW);
            run *r = play(&s, &m, 1, frames, block[k]);
            const sc_ui_event *e = find_event(r, SC_UI_MUTE, -1, 0);
            CHECK(e && e->frame == (int64_t)at);
            /* posted one frame into the block before: that block, then this frame */
            const size_t wait = e ? (size_t)e->frame - (at - block[k]) : 0;
            if (wait > worst) worst = wait;
            CHECK(first_diff(r->x, whole->x, 0, frames) >= at);
            drop(r);
        }
        printf("  block %u: from post to effect at most %zu frames (%.2f ms)\n", block[k], worst,
               1000.0 * (double)worst / RATE);
        CHECK(worst <= block[k]);
        drop(whole);
    }
}

/* Notes that wait for the beat: on its exact frame, whatever the block, for as long as asked. */
static move note_at(int64_t at, uint8_t type, int pitch, int quantize, int length)
{
    move m = post_at(at, type);
    m.cmd.u.live.seat = SC_SEAT_CHORDS;
    m.cmd.u.live.pitch = (uint8_t)pitch;
    m.cmd.u.live.velocity = type == SC_CMD_NOTE_ON ? 50000 : 0;
    m.cmd.u.live.quantize = (uint8_t)quantize;
    m.cmd.u.live.length_16ths = (uint8_t)length;
    return m;
}

static int live_events(const run *r, int type, const sc_ui_event **last)
{
    int n = 0;
    for (int i = 0; i < r->n; ++i)
        if (r->ev[i].type == type && (r->ev[i].flags & SC_UI_FLAG_LIVE)) {
            *last = &r->ev[i];
            ++n;
        }
    return n;
}

static void check_waiting_notes(void)
{
    sc_song s;
    band(&s, "soul", SC_ENGINE_CHIP);
    s.seats[SC_SEAT_CHORDS].patch.macros[SC_MACRO_SHAPE] = 0.0f; /* notes that last */
    const size_t frames = loop_of(&s);
    const int64_t beat = frame_of(&s, 8), bar = frame_of(&s, 16), next = frame_of(&s, 12);
    const sc_ui_event *e = NULL;
    run *plain = play(&s, NULL, 0, frames, 256);
    static const struct { int quantize; int step; } q[] = { { SC_QUANT_16TH, 6 }, { SC_QUANT_BEAT, 8 },
                                                            { SC_QUANT_BAR, 16 } };
    for (int i = 0; i < 3; ++i) { /* asked a moment after the fifth 16th */
        const int64_t at = frame_of(&s, 5) + 7, due = frame_of(&s, q[i].step);
        const move m = note_at(at, SC_CMD_NOTE_ON, 90, q[i].quantize, 4);
        run *a = play(&s, &m, 1, frames, 256), *b = play(&s, &m, 1, frames, 61);
        CHECK(live_events(a, SC_UI_NOTE_ON, &e) == 1 && e->frame == due && e->pitch == 90);
        CHECK(live_events(a, SC_UI_NOTE_OFF, &e) == 1 &&
              llabs(e->frame - frame_of(&s, q[i].step + 4)) <= 1);
        CHECK(first_diff(a->x, plain->x, 0, frames) >= (size_t)due);
        CHECK(first_diff(a->x, plain->x, 0, frames) < (size_t)due + 200);
        CHECK(first_diff(a->x, b->x, 0, frames) == (size_t)-1);
        CHECK(same_ons(a, plain, SC_SEAT_BASS, -1, 0, (int64_t)frames, -1, 0));
        drop(a);
        drop(b);
    }

    /* on the line itself, that one; now is still now */
    const move on = note_at(beat, SC_CMD_NOTE_ON, 90, SC_QUANT_BEAT, 4);
    run *r = play(&s, &on, 1, frames, 256);
    CHECK(live_events(r, SC_UI_NOTE_ON, &e) == 1 && e->frame == beat);
    drop(r);
    const move now = note_at(beat + 5, SC_CMD_NOTE_ON, 90, SC_QUANT_NOW, 0);
    r = play(&s, &now, 1, frames, 256);
    CHECK(live_events(r, SC_UI_NOTE_ON, &e) == 1 && e->frame == beat + 5 &&
          live_events(r, SC_UI_NOTE_OFF, &e) == 0);
    drop(r);

    /* taken back, asked for twice, and gone with the stop, the start and the print */
    sc_cmd print;
    memset(&print, 0, sizeof print);
    print.type = SC_CMD_PRINT;
    print.u.print.loops = 1;
    move ends[5] = { note_at(beat + 50, SC_CMD_NOTE_OFF, 90, 0, 0), post_at(beat + 50, SC_CMD_ALL_NOTES_OFF),
                     post_at(beat + 50, SC_CMD_STOP), post_at(beat + 50, SC_CMD_PLAY), { beat + 50, print } };
    for (int i = 0; i < 5; ++i) {
        const move m[2] = { note_at(beat + 5, SC_CMD_NOTE_ON, 90, SC_QUANT_BEAT, 4), ends[i] };
        r = play(&s, m, 2, frames, 256);
        CHECK(live_events(r, SC_UI_NOTE_ON, &e) == 0);
        run *without = play(&s, m + 1, 1, frames, 256); /* and nothing of it is heard, or printed */
        CHECK(first_diff(r->x, without->x, 0, frames) == (size_t)-1);
        drop(r);
        drop(without);
    }
    const move twice[2] = { note_at(beat + 5, SC_CMD_NOTE_ON, 90, SC_QUANT_BEAT, 4),
                            note_at(beat + 9, SC_CMD_NOTE_ON, 90, SC_QUANT_BEAT, 4) };
    r = play(&s, twice, 2, frames, 256);
    CHECK(live_events(r, SC_UI_NOTE_ON, &e) == 1 && e->frame == next);
    drop(r);

    /* more than can wait: the first ones are kept; and a new song on the same line changes nothing */
    move many[SC_LIVE_NOTES + 5];
    sc_song other = s;
    other.tempo_bpm = 140.0f;
    many[0] = song_at(bar - 9000, &other);
    for (int i = 0; i < SC_LIVE_NOTES + 4; ++i)
        many[i + 1] = note_at(bar - 3000, SC_CMD_NOTE_ON, 60 + i, SC_QUANT_BEAT, 1);
    r = play(&s, many, 9, frames, 256);
    CHECK(live_events(r, SC_UI_NOTE_ON, &e) == 8 && e->frame == bar);
    drop(r);
    test_engine t = te_make(RATE, 256u);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    free(te_render(&t, 512, 256));
    for (int i = 0; i < SC_LIVE_NOTES + 4; ++i)
        CHECK(sc_engine_post(t.e, &many[i + 1].cmd));
    free(te_render(&t, 256, 256));
    CHECK(t.e->live.notes == SC_LIVE_NOTES);
    te_free(&t);
    drop(plain);

    /* stopped: at once, and it still ends by itself */
    t = te_make(RATE, 256u);
    te_post_song(&t, &s);
    free(te_render(&t, 256, 256));
    const move m = note_at(0, SC_CMD_NOTE_ON, 72, SC_QUANT_BEAT, 4);
    CHECK(sc_engine_post(t.e, &m.cmd));
    free(te_render(&t, 256, 256));
    sc_stats st;
    sc_engine_stats(t.e, &st);
    CHECK(st.voices_active == 1);
    free(te_render(&t, 3 * RATE, 256));
    sc_engine_stats(t.e, &st);
    CHECK(st.voices_active == 0);
    te_free(&t);
}

/* A fill that begins on the line a note waits for: the band's own notes of that frame, the
 * landing of the fill before it and the first hit of the new one all come before the note. */
static void check_waiting_after_fill(void)
{
    sc_song s;
    band(&s, "soul", SC_ENGINE_CHIP);
    const int64_t line = (int64_t)loop_of(&s); /* the band is on the grid there */
    const size_t frames = (size_t)frame_of(&s, 72);
    const move alone = note_at(line - 3000, SC_CMD_NOTE_ON, 90, SC_QUANT_BAR, 4);
    const move m[3] = { fill_at(line - 40000, SC_FILL_TO_BAR, 1), fill_at(line - 9000, SC_FILL_ONE_BAR, 1), alone };
    static const uint32_t block[] = { 256, 61, 1024, 1 };
    run *first = NULL;
    for (int with = 0; with < 3; ++with) /* no fill, one that begins there, one that also lands there */
        for (int k = 0; k < 4; ++k) {
            run *r = play(&s, with == 0 ? &alone : with == 1 ? m + 1 : m, with + 1, frames, block[k]);
            int band_notes = 0, after = 0, live = 0;
            for (int i = 0; i < r->n; ++i) {
                const sc_ui_event *e = &r->ev[i];
                if (e->type != SC_UI_NOTE_ON)
                    continue;
                if (e->flags & SC_UI_FLAG_LIVE) {
                    CHECK_MSG(e->frame == line, "block %u: at %lld, not %lld", block[k], (long long)e->frame,
                              (long long)line);
                    ++live;
                } else if (e->frame == line) {
                    ++band_notes;
                    after += live;
                }
            }
            CHECK_MSG(live == 1 && band_notes > 0 && after == 0,
                      "fills %d block %u: %d live, %d of %d band notes after it", with, block[k], live, after,
                      band_notes);
            if (k == 0)
                first = r;
            else {
                CHECK(first_diff(r->x, first->x, 0, frames) == (size_t)-1);
                drop(r);
            }
            if (k == 3)
                drop(first);
        }
}

int main(void)
{
    check_notes();
    check_waiting_notes();
    check_waiting_after_fill();
    check_mute_now(SC_ENGINE_CHIP);
    check_mute_now(SC_ENGINE_FM);
    check_unmute();
    check_quantized();
    check_state();
    check_prints();
    check_fills();
    check_fill_choice();
    check_fill_refused();
    check_exact();
    check_latency();
    return test_finish("test_live");
}
