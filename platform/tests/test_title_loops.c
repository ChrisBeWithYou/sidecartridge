/* What the start screen's cartridges play: the table, the draw, the turns on the downbeat, a step by hand,
 * and the song START takes over. Plain C, no SDL. */
#include "title_loops.h"
#include "title_shape.h"
#include "chip_order.h"
#include "app.h"
#include "motion.h"
#include "stage_model.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        ++checks;                                                                 \
        if (!(c)) {                                                               \
            ++failures;                                                           \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);          \
        }                                                                         \
    } while (0)

/* Styles that are written but may not be in this build: their lines are passed over until they are. */
static int to_come(const char *style)
{
    static const char *const id[] = { "jungle", "uk_garage", "techno", "electro", "trance" };
    for (size_t i = 0; i < sizeof id / sizeof id[0]; ++i)
        if (!strcmp(style, id[i]))
            return 1;
    return 0;
}

static int in_build(const char *style)
{
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(style, sc_style_id(i)))
            return 1;
    return 0;
}

static void test_table(void)
{
    int n, soul = 0, per[SC_ENGINE_COUNT] = { 0 }, skipped = 0;
    const title_line *t = title_lines(&n);
    for (int i = 0; i < n; ++i) {
        title_loop l;
        sc_style_prog p;
        int bpm[3], suits = 0;
        CHECK(t[i].engine < SC_ENGINE_COUNT);
        soul += !strcmp(t[i].style, "soul");
        if (to_come(t[i].style) && !in_build(t[i].style)) {
            printf("not in this build yet, passed over: %s\n", t[i].style);
            CHECK(!title_line_find(&t[i], &l));
            ++skipped;
            continue;
        }
        const int ok = title_line_find(&t[i], &l);
        CHECK(ok);
        if (!ok) {
            printf("  the line of %s, feel %d, %s\n", t[i].style, t[i].feel, t[i].prog);
            continue;
        }
        CHECK(!strcmp(sc_style_id(l.style), t[i].style) && l.feel == t[i].feel);
        CHECK(sc_style_prog_info(l.prog, &p) && p.style == l.style && !strcmp(p.id, t[i].prog));
        for (int k = 0; k < p.feel_count; ++k)
            suits |= p.feels[k] == l.feel;
        CHECK(suits);
        CHECK(sc_style_feel_tempo(l.style, l.feel, false, bpm) && l.tempo >= (float)bpm[0] && l.tempo <= (float)bpm[2]);
        CHECK(!sc_style_feel_drummer_waits(l.style, l.feel));
        ++per[t[i].engine];
    }
    CHECK(soul == 1);
    for (int e = 0; e < SC_ENGINE_COUNT; ++e)
        CHECK(per[e] >= 4 && per[e] <= 6);
    printf("table: %d lines, %d passed over\n", n, skipped);
}

static int own_line(int engine, const title_loop *l)
{
    int n;
    const title_line *t = title_lines(&n);
    for (int i = 0; i < n; ++i) {
        title_loop k;
        if (t[i].engine == engine && title_line_find(&t[i], &k) && k.style == l->style && k.feel == l->feel &&
            k.prog == l->prog && !(k.tempo < l->tempo) && !(k.tempo > l->tempo))
            return i;
    }
    return -1;
}

static void test_draw(void)
{
    int n;
    const title_line *t = title_lines(&n);
    uint8_t seen[64] = { 0 };
    for (uint32_t seed = 0; seed < 2000; ++seed) {
        title_loop a[SC_ENGINE_COUNT], b[SC_ENGINE_COUNT];
        memset(a, 0, sizeof a);
        memset(b, 0xFF, sizeof b);
        title_loops_draw(t, n, seed, a);
        title_loops_draw(t, n, seed, b);
        CHECK(!memcmp(a, b, sizeof a)); /* nothing left over from before counts */
        for (int e = 0; e < SC_ENGINE_COUNT; ++e) {
            const int line = own_line(e, &a[e]);
            CHECK(line >= 0);
            if (line >= 0)
                seen[line] = 1;
            for (int k = 0; k < e; ++k)
                CHECK(a[k].style != a[e].style);
        }
    }
    for (int i = 0; i < n; ++i) { /* every line has its turn */
        title_loop l;
        CHECK(seen[i] == title_line_find(&t[i], &l));
    }

    /* what a build does not have is passed over; a chip with nothing gets the ready band */
    static const title_line some[] = {
        { SC_ENGINE_CHIP, "no_such_style", 0, "punk_three_chord_shove", 170 },
        { SC_ENGINE_CHIP, "punk", 0, "punk_three_chord_shove", 170 },
        { SC_ENGINE_CHIP, "punk", 9, "punk_three_chord_shove", 170 },   /* no such feel */
        { SC_ENGINE_CHIP, "punk", 0, "no_such_progression", 170 },
        { SC_ENGINE_CHIP, "punk", 0, "soul_minor_walk_down", 170 },     /* another style's */
        { SC_ENGINE_FM, "no_such_style", 0, "no_such_progression", 100 },
        { SC_ENGINE_SID, "punk", 0, "punk_three_chord_shove", 0 },      /* the same style, but nothing else; its own tempo */
    };
    for (uint32_t seed = 0; seed < 50; ++seed) {
        title_loop l[SC_ENGINE_COUNT];
        title_loops_draw(some, 7, seed, l);
        CHECK(!strcmp(sc_style_id(l[SC_ENGINE_CHIP].style), "punk") && (int)l[SC_ENGINE_CHIP].tempo == 170);
        CHECK(!strcmp(sc_style_id(l[SC_ENGINE_SID].style), "punk") && (int)l[SC_ENGINE_SID].tempo == 176);
        CHECK(!strcmp(sc_style_id(l[SC_ENGINE_FM].style), "soul") && l[SC_ENGINE_FM].prog == sc_style_prog_opening(l[SC_ENGINE_FM].style, 0));
        CHECK((int)l[SC_ENGINE_FM].tempo == 104);
    }
}

static title_state plugged(int motion, int first)
{
    title_state s;
    title_init(&s, 1, motion);
    title_chips(&s, first, first);
    s.music = 1;
    CHECK(title_seat(&s) < 0.0);
    title_tick(&s, 1000.0);
    return s;
}

static int near_to(double a, double b) { return fabs(a - b) < 1e-6; }

/* Four bars each, whatever the tempo, and the next one sits on the downbeat. */
static void test_turns(void)
{
    static const double bpm[] = { 60.0, 78.0, 104.0, 132.5, 176.0, 240.0 };
    title_layout l;
    title_layout_compute(&l, 640, 480);
    for (int m = MOTION_OFF; m <= MOTION_FULL; ++m)
        for (int b = 0; b < 6; ++b) {
            const double bar = 4.0 * motion_beat_ms((float)bpm[b]);
            title_state s = plugged(m, SC_ENGINE_CHIP);
            double at = title_seat(&s);
            int chip = SC_ENGINE_CHIP;
            CHECK(near_to(at, m == MOTION_FULL ? 1282.0 : 1000.0));
            CHECK(title_chip(&s, at + 1e6) == chip && title_wants(&s, at + 1e6) == chip); /* nothing goes on before it is heard */
            for (int k = 0; k < 11; ++k) {
                const double next = at + 4.0 * bar;
                title_pose q;
                title_heard(&s, chip, at, bar);
                CHECK(s.chip == chip && !s.stopped && title_wants(&s, at) == chip && title_wants(&s, next - 181.0) == chip);
                CHECK(title_wants(&s, next - 179.0) == chip_step(chip, 1));
                title_pose_at(&s, &l, next - 230.0, &q);
                CHECK(q.chip == chip || q.chip < 0);
                CHECK(q.plate.y == l.plate.y);
                title_pose_at(&s, &l, next - 100.0, &q); /* the next one falls into its place */
                CHECK(q.chip == (m == MOTION_FULL ? chip_step(chip, 1) : chip) && (m == MOTION_FULL) == (q.plate.y < l.plate.y));
                title_pose_at(&s, &l, next + 0.01, &q);
                CHECK(q.chip == chip_step(chip, 1) && q.plate.y == l.plate.y);
                chip = chip_step(chip, 1);
                /* heard a little early or late, as the clock of the interface has it */
                at = next + (k % 3 - 1) * 4.0;
            }
            title_heard(&s, chip, at, bar);
            const title_state was = s;
            title_pose p, q; /* the cartridge does not move when its band begins */
            title_pose_at(&was, &l, at + 300.0, &p);
            title_pose_at(&s, &l, at + 300.0, &q);
            CHECK(!memcmp(&p.plate, &q.plate, sizeof p.plate) && q.contacts == TITLE_CONTACTS);
            /* the band is stopped, for the list of songs: it stays, and goes on from the next first beat */
            title_silent(&s, at + 500.0);
            CHECK(title_chip(&s, at + 1e6) == chip && title_wants(&s, at + 1e6) == chip);
            title_heard(&s, chip, at + 9000.0, bar);
            CHECK(title_wants(&s, at + 9000.0 + 4.0 * bar - 100.0) == chip_step(chip, 1));
        }
}

static void test_by_hand(void)
{
    for (int m = MOTION_OFF; m <= MOTION_FULL; ++m) {
        const double bar = 2000.0, swap = m == MOTION_FULL ? TITLE_SWAP_MS : 0.0;
        for (double t = 1500.0; t < 1282.0 + 4.0 * bar + 400.0; t += 37.0) { /* also while one turns by itself */
            uint32_t held = 0;
            title_state s = plugged(m, SC_ENGINE_FM);
            title_heard(&s, SC_ENGINE_FM, 1282.0, bar);
            const int shown = title_chip(&s, t);
            CHECK(title_button(&s, BTN_R1, 1, t, &held) == TITLE_ATE && title_button(&s, BTN_R1, 0, t + 40.0, &held) == TITLE_ATE);
            const int chip = chip_step(shown, 1);
            CHECK(s.stopped && title_wants(&s, t) == chip && title_seat(&s) <= t + swap + 1e-6);
            title_heard(&s, chip, title_seat(&s), bar);
            title_heard(&s, chip_step(SC_ENGINE_FM, 1), t + 1.0, bar); /* one that was on its way is heard after all */
            CHECK(title_wants(&s, t + 1e6) == chip && title_chip(&s, t + 1e6) == chip); /* it stays for good */
            CHECK(title_button(&s, BTN_L1, 1, t + 5000.0, &held) == TITLE_ATE && title_wants(&s, t + 5000.0) == shown);
        }
        /* START means the band the engine has: the old one until the next has gone there, then the next */
        for (double t = -300.0; t < 300.0; t += 7.0) {
            uint32_t held = 0;
            title_state s = plugged(m, SC_ENGINE_FM);
            title_heard(&s, SC_ENGINE_FM, 1282.0, bar);
            const double now = 1282.0 + 4.0 * bar + t;
            const int has = title_wants(&s, now);
            CHECK(title_button(&s, BTN_START, 1, now, &held) == TITLE_BEGIN && s.chip == has && title_chip(&s, now + 1e6) == has);
            CHECK(has == (t < -TITLE_TURN_MS ? SC_ENGINE_FM : chip_step(SC_ENGINE_FM, 1)));
        }
    }
}

/* The band of a loop is what START hands on: the song the engine has, and the app's own until touched. */
static void test_taken(void)
{
    static title_band t, again, taken;
    static sc_song built;
    int n;
    const title_line *line = title_lines(&n);
    for (int i = 0; i < n; ++i) {
        title_loop l;
        sc_style_prog p;
        if (!title_line_find(&line[i], &l))
            continue;
        const int e = line[i].engine;
        title_band_make(&l, e, 0, &t);
        title_band_make(&l, e, 0, &again);
        CHECK(!memcmp(&t.song, &again.song, sizeof t.song));
        taken = t;
        CHECK(sc_style_prog_info(l.prog, &p));
        CHECK(taken.band.style == l.style && taken.band.feel == l.feel && taken.band.engine == e && taken.band.hardware == 1);
        CHECK(taken.band.drums == DRUMMER_FULL && taken.band.take == 0 && taken.band.tier == SC_TIER_GROOVE && !taken.band.drums_next);
        CHECK(taken.chords.now.source == l.prog && taken.chords.now.key_root == p.key_root && !taken.chords.undos);
        CHECK(taken.song.feel == l.feel && taken.song.hardware == 1 && taken.song.chord_count == p.chord_count);
        CHECK(!(taken.song.tempo_bpm < l.tempo) && !(taken.song.tempo_bpm > l.tempo));
        for (int s = 0; s < SC_MAX_SEATS; ++s)
            CHECK(!taken.song.seats[s].enabled || taken.song.seats[s].patch.engine == e);
        /* built once more on the Stage, as after any change there, it is the same song */
        built.tempo_bpm = taken.song.tempo_bpm;
        band_build(&taken.band, &taken.chords, 0, &built);
        CHECK(!memcmp(&built, &taken.song, sizeof built));
        /* untouched, another style brings its own chords and tempo */
        float tempo = taken.song.tempo_bpm;
        const int other = (l.style + 1) % sc_style_count();
        follow_look(&taken.follow, &taken.chords, tempo);
        CHECK(taken.follow.on && follow_style(&taken.follow, other, 0, 0, &taken.chords, &tempo));
        CHECK(taken.chords.now.source == sc_style_prog_opening(other, 0) && (int)tempo == sc_style_prog_tempo(taken.chords.now.source, 0, false));
        /* the tempo changed by hand: it is the player's */
        taken = t;
        tempo = taken.song.tempo_bpm + 5.0f;
        follow_look(&taken.follow, &taken.chords, tempo);
        CHECK(!taken.follow.on && !follow_style(&taken.follow, other, 0, 0, &taken.chords, &tempo));
    }
}

#define RATE  48000
#define BLOCK 256

static sc_engine *engine_new(void **mem)
{
    sc_config cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.sample_rate = RATE;
    cfg.max_block = BLOCK;
    const size_t need = sc_engine_size(&cfg);
    *mem = malloc(need);
    return *mem ? sc_engine_init(*mem, need, &cfg) : NULL;
}

static void send(sc_engine *e, int type, const sc_song *song, uint64_t frame)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = (uint8_t)type;
    c.frame = frame;
    if (song) {
        c.u.song = song;
        c.from_top = 1;
    }
    CHECK(sc_engine_post(e, &c));
}

/* A step by hand as the app does it: the next band and SC_CMD_PLAY for the frame its cartridge sits on, in
 * the middle of a beat. Nothing of the old one stays, and the new one plays as if it had been alone. */
static void test_switch(void)
{
    static title_band old, next;
    static float x[2 * BLOCK], y[2 * BLOCK];
    const uint64_t at = BLOCK * 600 + 77;
    int n;
    const title_line *line = title_lines(&n);
    int from = 0;
    for (int i = 1; i < n; ++i) {
        title_loop l, k;
        void *ma, *mb;
        if (!title_line_find(&line[i], &l) || line[i].engine == line[from].engine)
            continue;
        CHECK(title_line_find(&line[from], &k));
        title_band_make(&k, line[from].engine, 0, &old);
        title_band_make(&l, line[i].engine, 0, &next);
        sc_engine *a = engine_new(&ma), *b = engine_new(&mb);
        CHECK(a && b);
        if (!a || !b)
            return;
        send(a, SC_CMD_SONG, &old.song, 0);
        send(a, SC_CMD_PLAY, NULL, 0);
        float usual = 0.0f, there = 0.0f, last = 0.0f;
        int same = 0, apart = 0;
        for (uint64_t f = 0; f < at + RATE * 16u; f += BLOCK) {
            if (f == at - 77 - BLOCK * 10) { /* 55 ms ahead */
                send(a, SC_CMD_SONG, &next.song, at);
                send(a, SC_CMD_PLAY, NULL, at);
            }
            if (f == 0) {
                send(b, SC_CMD_SONG, &next.song, 0);
            } else if (f == at - 77 - BLOCK * 10) {
                send(b, SC_CMD_PLAY, NULL, at);
            }
            sc_engine_render(a, x, BLOCK);
            sc_engine_render(b, y, BLOCK);
            for (int s = 0; s < BLOCK; ++s) {
                const float d = fabsf(x[2 * s] - last);
                last = x[2 * s];
                if (f + (uint64_t)s + 2 >= at && f + (uint64_t)s < at + 2)
                    there = d > there ? d : there; /* the seam itself */
                else if (d > usual)
                    usual = d;
            }
            if (f > at + RATE * 12u) {
                ++same;
                apart += memcmp(x, y, sizeof x) != 0;
            }
        }
        CHECK(there <= usual && same > 0 && apart == 0);
        if (there > usual || apart)
            printf("  %s to %s: step %.4f, usual %.4f, %d of %d blocks differ\n", line[from].style, line[i].style, (double)there,
                   (double)usual, apart, same);
        free(ma);
        free(mb);
        from = i;
    }
}

int main(void)
{
    test_table();
    test_draw();
    test_turns();
    test_by_hand();
    test_taken();
    test_switch();
    printf("test_title_loops: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
