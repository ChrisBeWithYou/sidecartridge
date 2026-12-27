/* Through every feel of every style while the band plays: what a feel sets up leaves nothing behind in the
 * next one, and songs that come in while drones, tied notes, pump and swell are sounding, with chords held
 * over them, make the same sound in blocks of any size, leave no note hanging and end in silence.
 *
 * With an argument every style is walked; without one (under an emulator) every fourth. A number after it asks
 * for that many rounds, each with other chips, takes and times: `test_feel_walk all 20` for a long soak. */
#include "test_util.h"
#include "band_tables.h"
#include "sc_internal.h"

#define RATE  48000u
#define BARS  4      /* longest loop here */
#define SONGS 12     /* most in one walk */

static int g_step, g_round;

static uint32_t g_dice;
static uint32_t dice(uint32_t n) /* 0..n-1 */
{
    g_dice = g_dice * 1664525u + 1013904223u;
    return (uint32_t)((uint64_t)(g_dice ^ g_dice >> 15) * n >> 32);
}

/* ---- Setting up ------------------------------------------------------------------------------------- */

/* What of the newer things the styles use, so that this test is known to have met them. */
static struct { int second, drone, waits, pump, swell, drag, block, tied, arp; } g_met;

static void meet(const sc_song *s, int style, int feel)
{
    static sc_band_plan plan;
    sc_band_plan_build(&plan, s);
    g_met.second += s->seats[SC_SEAT_ARP].enabled && s->seats[SC_SEAT_ARP].feel.pattern;
    g_met.waits += sc_style_feel_drummer_waits(style, feel);
    g_met.pump += sc_song_pump_home(s) > 0;
    int swell = 0, drag = 0, drone = 0, block = 0, tied = 0, arp = 0;
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        const sc_seat *st = &s->seats[p];
        if (!st->enabled)
            continue;
        swell |= st->swell_from || st->swell_to;
        drag |= st->feel.drag_hi_ms > 0;
        drone |= plan.seat[p].play == SC_BAND_PLAY_PAD && plan.seat[p].drone;
        tied |= st->role == SC_SEAT_BASS && sc_band_holds(&plan, p);
        block |= plan.seat[p].play == SC_BAND_PLAY_COMP &&
                 (sc_band_comp_patterns[plan.seat[p].index].flags & SC_BAND_PAT_PARALLEL);
        arp |= plan.seat[p].arps || sc_seat_voice(st) == SC_VOICE_ARP_CHORD;
    }
    g_met.swell += swell;
    g_met.drag += drag;
    g_met.drone += drone;
    g_met.tied += tied;
    g_met.block += block;
    g_met.arp += arp;
}

/* The band before its style: the demo's own arp has gone, as in the application. */
static void bare_demo(sc_song *s)
{
    sc_song_demo(s);
    s->seats[SC_SEAT_ARP].enabled = 0;
}

/* One song taken through the feels has in each what a new song would have. */
static void check_setup(void)
{
    static sc_song walked, fresh;
    for (int k = 0; k < sc_style_count(); ++k)
        for (int tier = 0; tier < SC_TIER_COUNT; ++tier) {
            bare_demo(&walked);
            for (int i = 0; i <= sc_style_feel_count(k); ++i) {
                const int feel = i % sc_style_feel_count(k);
                bare_demo(&fresh);
                CHECK(sc_song_apply_style(&walked, k, feel, tier, false) && sc_song_apply_style_sounds(&walked, k));
                CHECK(sc_song_apply_style(&fresh, k, feel, tier, false) && sc_song_apply_style_sounds(&fresh, k));
                CHECK_MSG(walked.pump == fresh.pump && walked.pump_four == fresh.pump_four &&
                              walked.pump_release == fresh.pump_release && walked.feel == feel,
                          "%s, feel %d: pump", sc_style_id(k), feel);
                for (int p = 0; p < SC_MAX_SEATS; ++p) {
                    const sc_seat *a = &walked.seats[p], *b = &fresh.seats[p];
                    CHECK_MSG(a->enabled == b->enabled, "%s, feel %d, tier %d: chair %d", sc_style_id(k), feel, tier, p);
                    if (!b->enabled)
                        continue;
                    CHECK_MSG(a->feel.pattern == b->feel.pattern && a->pump == b->pump && a->swell_from == b->swell_from &&
                                  a->swell_to == b->swell_to && a->swell_beats == b->swell_beats &&
                                  a->swell_turn == b->swell_turn && a->swell_curve == b->swell_curve &&
                                  a->feel.drag_lo_ms == b->feel.drag_lo_ms && a->feel.drag_hi_ms == b->feel.drag_hi_ms &&
                                  a->voice_cap == b->voice_cap && a->level == b->level &&
                                  sc_seat_voice(a) == sc_seat_voice(b),
                              "%s, feel %d, tier %d: seat %d keeps something of the feel before", sc_style_id(k), feel, tier, p);
                }
                const bool second = tier != SC_TIER_BARE && sc_style_second_part(k, feel, tier) > 0;
                if (tier != SC_TIER_BARE)
                    CHECK_MSG((fresh.seats[SC_SEAT_ARP].enabled != 0) == second,
                              "%s, feel %d, tier %d: the second part's chair", sc_style_id(k), feel, tier);
                if (tier == SC_TIER_GROOVE && i < sc_style_feel_count(k)) {
                    sc_song_compile(&fresh);
                    meet(&fresh, k, feel);
                }
            }
        }
    printf("feels with a second part %d, drone %d, tied bass %d, pump %d, swell %d, drag %d, block chords %d, "
           "fast arpeggio %d; %d start without the drummer\n", g_met.second, g_met.drone, g_met.tied, g_met.pump,
           g_met.swell, g_met.drag, g_met.block, g_met.arp, g_met.waits);
    CHECK(g_met.second && g_met.drone && g_met.tied && g_met.pump && g_met.swell && g_met.drag && g_met.block &&
          g_met.arp && g_met.waits);
}

/* ---- Playing ---------------------------------------------------------------------------------------- */

typedef struct walk {
    sc_song song[SONGS];
    int     songs;
    sc_cmd  c[4 * SONGS];
    int     n;
    int64_t stop, longest; /* the frame of STOP; the longest loop */
} walk;

static void put(walk *w, int64_t at, uint8_t type, const sc_song *song, bool from_top)
{
    sc_cmd *c = &w->c[w->n++];
    memset(c, 0, sizeof *c);
    c->type = type;
    c->frame = (uint64_t)at;
    if (song) {
        c->u.song = song;
        c->from_top = from_top;
    }
}

static void add_song(walk *w, int style, int feel, int engine)
{
    if (w->songs >= SONGS)
        return;
    sc_song *s = &w->song[w->songs++];
    bare_demo(s);
    CHECK(sc_song_apply_style_prog(s, sc_style_prog_opening(style, feel), true));
    int left = 16 * BARS, n = 0;
    while (n < s->chord_count && left >= s->chords[n].length_16ths)
        left -= s->chords[n++].length_16ths;
    while (n > 1 && left % 16) /* whole bars, so that the bar lines are known here */
        left += s->chords[--n].length_16ths;
    s->chord_count = (uint8_t)(n ? n : 1);
    if (n < 1 || left % 16)
        s->chords[0].length_16ths = 16;
    CHECK(sc_song_apply_style(s, style, feel, (int)dice(3), false));
    sc_song_set_engine(s, (uint8_t)engine);
    CHECK(sc_song_apply_style_sounds(s, style));
    sc_song_set_take(s, dice(3));
    if (dice(3) == 0) /* PUMP by hand, over what the style has */
        sc_song_set_pump(s, (uint8_t)(dice(3) * 50u));
    sc_song_compile(s);
}

/* A song is taken at the first bar line the generator has not come to, and that runs ahead of the sound by the
 * look-ahead, in steps that depend on the block. So one is not sent in the moment that decides which line it is.
 * Returns when to send it, `at` or a little later, and the line where it comes in. */
static int64_t send_at(int64_t at, int64_t line, int64_t bar, int64_t *in)
{
    const int64_t ahead = (int64_t)RATE * SC_LOOKAHEAD_MS / 1000;
    while (line <= at + ahead)
        line += bar;
    if (line - at - ahead < 1100) {
        at = line - ahead + 300;
        line += bar;
    }
    *in = line;
    return at;
}

/* All feels of a style, the first one again and the next style, each on another chip, a bar or two apart, with
 * a chord held across every other change. */
static void write_walk(walk *w, int style)
{
    memset(w, 0, sizeof *w);
    g_dice = 1000u + (uint32_t)style + 7919u * (uint32_t)g_round;
    const int feels = sc_style_feel_count(style);
    for (int i = 0; i <= feels; ++i)
        add_song(w, style, i % feels, (style + i + g_round) % SC_ENGINE_COUNT);
    add_song(w, (style + 1) % sc_style_count(), 0, (style + 2 * g_round) % SC_ENGINE_COUNT);
    int64_t at = 0, line = 0, was = 0; /* where the last song came in, and its bar */
    for (int i = 0; i < w->songs; ++i) {
        const sc_song *s = &w->song[i];
        const int64_t bar = sc__tick_frames(s, RATE, SC_TICKS_PER_BAR);
        const int64_t loop = (int64_t)sc_song_loop_frames(s, RATE);
        w->longest = loop > w->longest ? loop : w->longest;
        if (i) {
            at = send_at(at, line, was, &line);
            put(w, at, SC_CMD_SONG, s, dice(4) == 0);
        }
        was = bar;
        if (i % 2) { /* pressed while this one waits or has just come in, let go under the next */
            put(w, at + 1 + dice((uint32_t)(line + bar - at)), SC_CMD_HOLD_CHORD, NULL, false);
            sc_cmd *c = &w->c[w->n - 1];
            sc_slot f;
            memset(&f, 0, sizeof f);
            f.degree = (uint8_t)dice(7);
            f.seventh_auto = 1;
            sc_slot_pack(c->u.hold.h, &f);
            c->u.hold.key_root = s->key_root;
            c->u.hold.key_mode = s->key_mode;
            c->u.hold.late_ms = SC_LATE_MS;
        }
        at = line + bar + 1 + dice((uint32_t)bar); /* it is in by then, and has played a bar at least */
        if (i % 2)
            put(w, at + 1 + dice((uint32_t)bar), SC_CMD_RELEASE_CHORD, NULL, false);
    }
    at += 2 * sc__tick_frames(&w->song[w->songs - 1], RATE, SC_TICKS_PER_BAR);
    w->stop = at;
    put(w, at, SC_CMD_STOP, NULL, false);
    for (int i = 1; i < w->n; ++i) /* commands are taken in the order they come */
        for (int k = i; k > 0 && w->c[k - 1].frame > w->c[k].frame; --k) {
            const sc_cmd c = w->c[k];
            w->c[k] = w->c[k - 1];
            w->c[k - 1] = c;
        }
}

#define RING_OUT (12 * (int64_t)RATE)

/* `block` 0: a different size every time. */
static float *play(const walk *w, int64_t frames, uint32_t block, const char *what)
{
    float *x = malloc(sizeof(float) * 2 * (size_t)frames);
    if (!x) exit(2);
    test_engine t = te_make(RATE, 1024u);
    te_post_song(&t, &w->song[0]);
    te_post(&t, SC_CMD_PLAY);
    uint32_t roll = 7;
    int next = 0, hanging = 0;
    for (int64_t at = 0; at < frames;) {
        roll = roll * 1103515245u + 12345u;
        uint32_t len = block ? block : 1u + (roll >> 16) % 1000u;
        if (len > frames - at) len = (uint32_t)(frames - at);
        while (next < w->n && (int64_t)w->c[next].frame < at + (int64_t)len)
            CHECK(sc_engine_post(t.e, &w->c[next++]));
        sc_engine_render(t.e, x + 2 * at, len);
        at += len;
        for (int i = 0; i < SC_MAX_VOICES; ++i) {
            const sc_voice *v = &t.e->pool.voices[i];
            if (v->active && !v->released && (v->off_frame < at || v->off_frame > at + w->longest + RATE))
                ++hanging;
        }
    }
    sc_stats st;
    sc_engine_stats(t.e, &st);
    CHECK_MSG(hanging == 0, "%s, block %u: notes without an end", what, block);
    CHECK_MSG(st.song_serial == (uint32_t)w->songs, "%s, block %u: %u of %d songs came in", what, block,
              (unsigned)st.song_serial, w->songs);
    CHECK_MSG(st.voices_active == 0, "%s, block %u: %d voices after the end", what, block, st.voices_active);
    CHECK_MSG(t.e->queue.dropped == 0 && st.commands_dropped == 0, "%s, block %u: something was lost", what, block);
    te_free(&t);
    return x;
}

static void check_walk(int style)
{
    static const uint32_t blocks[] = { 1024u, 0u, 64u };
    static walk w;
    const char *what = sc_style_id(style);
    write_walk(&w, style);
    const int64_t frames = w.stop + RING_OUT;
    float *a = play(&w, frames, 256u, what);
    CHECK_MSG(buf_finite(a, (size_t)(2 * frames)), "%s", what);
    const float peak = buf_peak(a, (size_t)(2 * w.stop)), rest = buf_peak(a + 2 * (frames - RATE), 2 * RATE);
    CHECK_MSG(peak > 0.02f && peak <= 1.0f, "%s: peak %.3f", what, (double)peak);
    CHECK_MSG(rest < 1.0e-4f, "%s: %.6f is left at the end", what, (double)rest);
    for (int j = 0; j < 3; ++j) {
        if (j == 2 && style % 4) /* small blocks take longest */
            continue;
        float *b = play(&w, frames, blocks[j], what);
        int64_t i = 0;
        while (i < 2 * frames && a[i] == b[i]) ++i;
        CHECK_MSG(i == 2 * frames, "%s, round %d, block %u: differs from frame %lld", what, g_round, blocks[j], (long long)i / 2);
        free(b);
    }
    free(a);
}

int main(int argc, char **argv)
{
    g_step = argc > 1 ? 1 : 4;
    check_setup();
    int walked = 0;
    const int rounds = argc > 2 ? atoi(argv[2]) : 1;
    for (g_round = 0; g_round < rounds; ++g_round)
        for (int k = 2 % g_step; k < sc_style_count(); k += g_step, ++walked)
            check_walk(k);
    printf("%d walks\n", walked);
    return test_finish("test_feel_walk");
}
