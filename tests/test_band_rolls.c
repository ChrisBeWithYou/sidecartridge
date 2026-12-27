/* Rolls: one written hit split into even ones. Timing to the tick and the frame, ramps, spans, takes,
 * loops, block sizes, prints, and what a roll does to the other drums. */
#include "test_util.h"
#include "open_tables.h"

#include "band_tables.h"
#include "sc_internal.h"

#define RATE 48000u
#define UP   (SC_BAND_RAMP_UP << 3)
#define DOWN (SC_BAND_RAMP_DOWN << 3)
#define MAX_NOTES 2048

static int drums_seat(const sc_song *s) { return sc_song_find_seat(s, SC_SEAT_DRUMS); }

/* A plain rock groove; every test puts its rolls on that. */
static void rock(sc_song *s, uint8_t engine, int swing)
{
    int style = 0;
    sc_song_demo(s);
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(sc_style_id(i), "rock"))
            style = i;
    sc_song_apply_style(s, style, 0, 1, true);
    const int d = drums_seat(s);
    s->seats[d].feel.pattern = SC_BAND_DRUM_straight_8th_rock + 1;
    s->swing_pct = (uint8_t)swing;
    s->swing_grid = 16;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s->seats[i].patch.engine = engine;
    s->tempo_bpm = 140.0f;
    sc_song_compile(s);
}

/* First step in the pool of a voice's lane, and its steps a beat. */
static int lane_of(uint8_t voice, int *div)
{
    const sc_band_drum_groove *g = &sc_band_drum_grooves[SC_BAND_DRUM_straight_8th_rock];
    for (int i = g->lane_offset; i < g->lane_offset + g->lane_count; ++i)
        if (sc_band_drum_lanes[i].voice == voice && sc_band_drum_lane_plays(i, SC_BAND_TIER_GROOVE)) {
            *div = sc_band_drum_lanes[i].div;
            return sc_band_drum_lanes[i].offset;
        }
    CHECK(!"the groove has this voice");
    *div = 4;
    return 0;
}

static int all_notes(const sc_band_plan *plan, const sc_song *s, int seat, int step, sc_note *out)
{
    int n = 0;
    for (int64_t t = 0; t < plan->tl.total_ticks; t += step) {
        CHECK(n + 24 <= MAX_NOTES);
        n += sc_band_seat_notes(plan, s, seat, t, t + step, RATE, out + n, 24);
    }
    return n;
}

static int cmp_note(const void *a, const void *b)
{
    const sc_note *x = a, *y = b;
    if (x->tick != y->tick) return x->tick < y->tick ? -1 : 1;
    return (int)x->pitch - (int)y->pitch;
}

static sc_note g_a[MAX_NOTES], g_b[MAX_NOTES];
static sc_band_plan g_plan, g_plan2;

static void test_hits(void)
{
    static const uint8_t kinds[] = { SC_BAND_ROLL_2, SC_BAND_ROLL_3, SC_BAND_ROLL_4, SC_BAND_ROLL_6,
                                     SC_BAND_ROLL_3_OVER_2, SC_BAND_ROLL_6_OVER_2 };
    static const uint8_t hits[] = { 2, 3, 4, 6, 3, 6 };
    static sc_song s;
    int div;
    const int hat = lane_of(SC_BAND_DV_HH_CLOSED, &div), grid = SC_PPQ / div, k = div; /* beat 2 */
    for (int swing = 50; swing <= 62; swing += 12)
        for (size_t i = 0; i < sizeof kinds; ++i)
            for (int ramp = 0; ramp < 3; ++ramp) {
                if (grid * sc_band_roll_steps(kinds[i]) >= SC_PPQ)
                    continue; /* two 8ths: the next hat is inside, which the generator refuses */
                open_tables_reset();
                rock(&s, SC_ENGINE_FM, swing);
                const int seat = drums_seat(&s);
                sc_band_plan_build(&g_plan, &s);
                const int before = all_notes(&g_plan, &s, seat, 240, g_a);
                open_roll(hat + k, (uint8_t)(kinds[i] | ramp << 3));
                sc_band_plan_build(&g_plan, &s);
                const int after = all_notes(&g_plan, &s, seat, 240, g_b);
                int rolls = 0;
                for (int n = 0; n < after; ++n) {
                    if (g_b[n].roll || n + 1 >= after || !(g_b[n + 1].roll))
                        continue;
                    ++rolls;
                    const sc_note *h = &g_b[n];
                    const int64_t end = sc_band_live_tick(&s, seat, h->tick / SC_PPQ * SC_PPQ + grid * sc_band_roll_steps(kinds[i]));
                    const int32_t apart = (int32_t)((end - h->tick) / hits[i]);
                    for (int m = 0; m < hits[i]; ++m) {
                        CHECK(h[m].pitch == SC_BAND_DV_HH_CLOSED && h[m].tick == h->tick + m * apart);
                        CHECK(h[m].offset_frames == h->offset_frames && h[m].length_ticks == apart);
                        CHECK((m == 0) == (h[m].roll == 0));
                        if (m && ramp == SC_BAND_RAMP_FLAT) CHECK(h[m].velocity == h[m - 1].velocity);
                        if (m && ramp == SC_BAND_RAMP_UP)   CHECK(h[m].velocity > h[m - 1].velocity);
                        if (m && ramp == SC_BAND_RAMP_DOWN) CHECK(h[m].velocity < h[m - 1].velocity);
                    }
                    /* the loud end is the hit as it was written, the offset too */
                    const sc_note *loud = ramp == SC_BAND_RAMP_UP ? &h[hits[i] - 1] : h;
                    bool found = false;
                    for (int m = 0; m < before; ++m)
                        found = found || (g_a[m].tick == h->tick && g_a[m].pitch == h->pitch &&
                                          g_a[m].velocity == loud->velocity && g_a[m].offset_frames == h->offset_frames);
                    CHECK(found);
                    if (swing == 50)
                        CHECK(h->tick % grid == 0 && apart * hits[i] == grid * sc_band_roll_steps(kinds[i]));
                }
                CHECK(rolls > 0 && after == before + rolls * (hits[i] - 1));

                /* however the loop is cut up, and however often it is worked out */
                sc_band_plan_build(&g_plan2, &s);
                const int again = all_notes(&g_plan2, &s, seat, 80, g_a);
                CHECK(again == after);
                qsort(g_a, (size_t)again, sizeof g_a[0], cmp_note);
                qsort(g_b, (size_t)after, sizeof g_b[0], cmp_note);
                for (int n = 0; n < after && again == after; ++n)
                    CHECK(g_a[n].tick == g_b[n].tick && g_a[n].pitch == g_b[n].pitch &&
                          g_a[n].velocity == g_b[n].velocity && g_a[n].offset_frames == g_b[n].offset_frames);
            }
}

/* A take adds a roll to a hit, and takes one away. */
static void test_edits(void)
{
    sc_band_drummer d;
    static sc_band_drum_edits e;
    sc_note n[24];
    int div;
    open_tables_reset();
    const int hat = lane_of(SC_BAND_DV_HH_CLOSED, &div);
    memset(&d, 0, sizeof d);
    memset(&e, 0, sizeof e);
    d.loop_ticks = 4 * SC_TICKS_PER_BAR;
    d.groove = SC_BAND_DRUM_straight_8th_rock;
    e.bar[1][0] = (sc_band_drum_edit){ 12 + 1, SC_BAND_DV_HH_CLOSED,
                                       SC_BAND_HIT_NORMAL | (SC_BAND_ROLL_4 | UP) << 3 };
    int c = sc_band_drums_notes_edited(&d, &e, SC_TICKS_PER_BAR + SC_PPQ, SC_TICKS_PER_BAR + SC_PPQ + 240, n, 24);
    const int plain = sc_band_drums_notes(&d, SC_TICKS_PER_BAR + SC_PPQ, SC_TICKS_PER_BAR + SC_PPQ + 240, g_a, 24);
    CHECK(c == plain);
    CHECK(sc_band_drums_unroll(n, c, RATE, 24) == plain + 3);
    for (int k = 2; k < 8; ++k) { /* little room: strokes stay, hits inside a roll go */
        c = sc_band_drums_notes_edited(&d, &e, SC_TICKS_PER_BAR + SC_PPQ, SC_TICKS_PER_BAR + SC_PPQ + 240, n, 24);
        const int got = sc_band_drums_unroll(n, c, RATE, k);
        CHECK(got == (k < c ? c : k < c + 3 ? k : c + 3) || k < c);
        int hats = 0, others = 0;
        for (int i = 0; i < got; ++i) {
            hats += n[i].pitch == SC_BAND_DV_HH_CLOSED;
            others += n[i].pitch != SC_BAND_DV_HH_CLOSED;
        }
        CHECK(k < c || (hats >= 1 && others == plain - 1));
    }
    open_roll(hat + div, SC_BAND_ROLL_6);
    e.bar[1][0].hit = SC_BAND_HIT_NORMAL;
    c = sc_band_drums_notes_edited(&d, &e, SC_TICKS_PER_BAR + SC_PPQ, SC_TICKS_PER_BAR + SC_PPQ + 240, n, 24);
    CHECK(sc_band_drums_unroll(n, c, RATE, 24) == plain);
    c = sc_band_drums_notes_edited(&d, &e, SC_PPQ, SC_PPQ + 240, n, 24);
    CHECK(sc_band_drums_unroll(n, c, RATE, 24) == plain + 5);
}

static float *play(const sc_song *s, uint32_t block, size_t frames, uint32_t *stolen)
{
    test_engine t = te_make(RATE, 1024);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    float *b = te_render(&t, frames, block);
    if (stolen)
        *stolen = t.e->pool.stolen;
    te_free(&t);
    return b;
}

/* A roll of six on the hat, the snare and the kick at once, on every engine. */
static void test_sound(void)
{
    static sc_song s;
    int div;
    for (int eng = 0; eng < SC_ENGINE_COUNT; ++eng) {
        open_tables_reset();
        rock(&s, (uint8_t)eng, 50);
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            s.seats[i].echo = s.seats[i].room = 0;
        const size_t loop = sc_song_loop_frames(&s, RATE);
        uint32_t none, some;
        float *plain = play(&s, 256, loop * 3, &none);
        const int hat = lane_of(SC_BAND_DV_HH_CLOSED, &div);
        open_roll(hat + div, SC_BAND_ROLL_6 | UP);
        open_roll(hat + 3 * div, SC_BAND_ROLL_4 | DOWN);
        const int kick = lane_of(SC_BAND_DV_KICK, &div);
        open_roll(kick, SC_BAND_ROLL_3);
        float *a = play(&s, 256, loop * 3, &some), *b = play(&s, 64, loop * 3, NULL), *c = play(&s, 333, loop * 3, NULL);
        CHECK(memcmp(a, plain, loop * 8) != 0);
        CHECK(!memcmp(a, b, loop * 3 * 8) && !memcmp(a, c, loop * 3 * 8));
        CHECK_MSG(!memcmp(a + 2 * loop, a + 4 * loop, loop * 8), "engine %d: loop 2 and 3", eng);
        CHECK_MSG(some == none, "engine %d: %u voices stolen, %u without rolls", eng, some, none);
        free(plain); free(a); free(b); free(c);
    }
}

/* While the hat rolls on beat 2 the snare struck with it goes on, and only one hat is held at a time. */
static void test_snare_stays(void)
{
    static sc_song s;
    int div;
    for (int eng = 0; eng < SC_ENGINE_COUNT; ++eng) {
        open_tables_reset();
        rock(&s, (uint8_t)eng, 50);
        const int seat = drums_seat(&s), hat = lane_of(SC_BAND_DV_HH_CLOSED, &div);
        s.seats[seat].feel.loose_ms = 0;
        s.seats[seat].feel.timing_ms = 0;
        open_roll(hat + div, SC_BAND_ROLL_6);
        test_engine t = te_make(RATE, 256);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        const int64_t beat = sc__tick_frames(&s, RATE, SC_PPQ), last = sc__tick_frames(&s, RATE, SC_PPQ + 200) + 40;
        float out[128];
        int64_t snare_off = 0;
        for (int64_t at = 0; at < last; at += 64) {
            sc_engine_render(t.e, out, 64);
            int hats = 0, snares = 0;
            for (int i = 0; i < SC_MAX_VOICES; ++i) {
                const sc_voice *v = &t.e->pool.voices[i];
                hats += v->active && !v->released && v->seat == seat && v->pitch == SC_BAND_DV_HH_CLOSED;
                if (v->active && !v->released && v->seat == seat && v->pitch == SC_BAND_DV_SNARE) {
                    ++snares;
                    snare_off = v->off_frame;
                }
            }
            CHECK(hats <= 1);
            if (at > beat + 64)
                CHECK_MSG(snares == 1, "engine %d: frame %d", eng, (int)at);
        }
        CHECK(snare_off > last);
        te_free(&t);
    }
}

/* In the queue: to the frame, one offset for the whole roll, also on a region line of a chop-ready print. */
static void test_frames(void)
{
    static sc_song s;
    int div;
    for (int anchored = 0; anchored < 2; ++anchored) {
        open_tables_reset();
        rock(&s, SC_ENGINE_FM, 50);
        const int seat = drums_seat(&s), hat = lane_of(SC_BAND_DV_HH_CLOSED, &div);
        open_roll(hat + div, SC_BAND_ROLL_6);
        s.seats[seat].feel.hat_ms = -6;
        test_engine t = te_make(RATE, 256);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        t.e->print.anchor_ticks = 0;
        float out[2];
        sc_engine_render(t.e, out, 1);
        sc_queue_clear(&t.e->queue);
        t.e->print.anchor_ticks = anchored ? SC_PPQ : 0;
        sc_note n[24];
        const int c = sc_band_seat_notes(&t.e->gen.plan, &s, seat, SC_PPQ, SC_PPQ + 240, RATE, n, 24);
        sc__gen_push(t.e, &s, 0, SC_PPQ, (uint8_t)seat, n, c, 0, false);
        int64_t off = 0;
        int hats = 0;
        for (uint32_t i = 0; i < t.e->queue.count; ++i) {
            const sc_event *ev = &t.e->queue.ev[i];
            if (ev->pitch != SC_BAND_DV_HH_CLOSED)
                continue;
            if (hats == 0)
                off = ev->frame - ev->grid;
            CHECK(ev->grid == sc__tick_frames(&s, RATE, SC_PPQ + SC_PPQ / div / 6 * hats) && ev->frame - ev->grid == off);
            ++hats;
        }
        CHECK(hats == 6 && (anchored ? off == 0 : off < 0));
        te_free(&t);
    }
}

/* The drummer rolls while a percussionist plays every 16th beside him: the groove of the benchmark, in every
 * density, over takes and through fills. A step has at most as many strokes as the engine takes, the seat never
 * holds more voices than it may, and the loop is the same at any block size and every time round. */
static void test_with_percussion(void)
{
    static sc_song s;
    int most = 0, crowded = 0, both = 0;
    open_tables_reset();
    for (int tier = 0; tier < 3; ++tier)
        for (uint32_t take = 0; take < 12; ++take) {
            rock(&s, SC_ENGINE_FM, 50);
            const int seat = drums_seat(&s);
            s.seats[seat].feel.pattern = SC_BAND_DRUM_sample_crowd_roll + 1;
            s.seats[seat].feel.busy = (uint8_t)(tier * 50);
            s.seats[seat].take_seed = take * 77u;
            sc_band_plan_build(&g_plan, &s);
            for (int64_t t = 0; t < g_plan.tl.total_ticks; t += SC_TICKS_PER_16) {
                sc_note n[SC_MAX_CHORD_NOTES * 4];
                const int max = (int)(sizeof n / sizeof n[0]);
                const int count = sc_band_seat_notes(&g_plan, &s, seat, t, t + SC_TICKS_PER_16, RATE, n, max);
                int strokes = 0, perc = 0, rolls = 0;
                for (int i = 0; i < count; ++i) {
                    strokes += !n[i].roll;
                    perc += !n[i].roll && SC_BAND_IS_PERC(n[i].pitch);
                    rolls += n[i].roll != 0;
                }
                CHECK_MSG(strokes <= SC_BAND_DRUM_MAX_PER_STEP && perc <= 3, "tier %d take %u: %d strokes, %d of percussion",
                          tier, (unsigned)take, strokes, perc);
                most = strokes > most ? strokes : most;
                crowded = count > crowded ? count : crowded;
                both += perc && rolls;
            }
        }
    CHECK(most >= 6 && crowded > 16 && both > 0);
    printf("  rolls and percussion: at most %d strokes and %d hits in a 16th\n", most, crowded);

    for (int eng = 0; eng < SC_ENGINE_COUNT; ++eng) {
        rock(&s, (uint8_t)eng, 50);
        const int seat = drums_seat(&s);
        s.seats[seat].feel.pattern = SC_BAND_DRUM_sample_crowd_roll + 1;
        s.seats[seat].feel.busy = 100;
        s.seats[seat].voice_cap = 8;
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            s.seats[i].echo = s.seats[i].room = 0;
        const size_t loop = sc_song_loop_frames(&s, RATE);
        float *a = play(&s, 256, loop * 3, NULL), *b = play(&s, 64, loop * 3, NULL), *c = play(&s, 333, loop * 3, NULL);
        CHECK_MSG(!memcmp(a, b, loop * 3 * 8) && !memcmp(a, c, loop * 3 * 8), "engine %d: another block size", eng);
        CHECK_MSG(!memcmp(a + 2 * loop, a + 4 * loop, loop * 8), "engine %d: loop 2 and 3", eng);
        free(a); free(b); free(c);

        test_engine t = te_make(RATE, 256);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        float out[128];
        int most_held = 0, most_ringing = 0;
        for (size_t at = 0; at < loop; at += 64) {
            int held = 0, ringing = 0, hats = 0, shakers = 0;
            sc_engine_render(t.e, out, 64);
            for (int i = 0; i < SC_MAX_VOICES; ++i) {
                const sc_voice *v = &t.e->pool.voices[i];
                if (!v->active || v->seat != seat)
                    continue;
                ++ringing; /* the cap is for those that are held: what was struck again fades out beside them */
                held += !v->released;
                hats += !v->released && v->pitch == SC_BAND_DV_HH_CLOSED;
                shakers += !v->released && v->pitch == SC_BAND_DV_SHAKER;
            }
            CHECK_MSG(held <= 8 && hats <= 1 && shakers <= 1, "engine %d: %d voices, %d hats, %d shakers", eng, held, hats, shakers);
            most_held = held > most_held ? held : most_held;
            most_ringing = ringing > most_ringing ? ringing : most_ringing;
        }
        printf("  engine %d: at most %d held, %d with those that fade, %u stolen\n", eng, most_held, most_ringing,
               (unsigned)t.e->pool.stolen);
        CHECK(most_held >= 5); /* a full pool takes the voice that has faded longest: loops stay the same, see above */
        te_free(&t);
    }
}

int main(void)
{
    open_tables_reset();
    test_hits();
    test_edits();
    test_frames();
    test_snare_stays();
    test_sound();
    test_with_percussion();
    return test_finish("test_band_rolls");
}
