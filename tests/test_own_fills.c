/* Fills a style wrote for its grooves (sc_song.own_fills): which one is played, that a press hears the end
 * of it up to the bar line, what plays on beside it, and that without them everything is as it was. */
#include "band_plan.h"
#include "sc/sc_events.h"
#include "sc_internal.h"
#include "test_util.h"

#define RATE   48000u
#define BAR    SC_TICKS_PER_BAR
#define CAP    512
#define SAMPLE "sample_crowd_roll" /* fills at the limits, on triplets and beside limbs that play on */

static int g_drums;

static int groove(const char *id)
{
    int g = 0;
    while (g < SC_BAND_DRUM_COUNT && strcmp(sc_band_drum_grooves[g].id, id))
        ++g;
    CHECK_MSG(g < SC_BAND_DRUM_COUNT, "no groove %s", id);
    return g;
}

/* `bars` bars of one chord (eight at a time, as long as one can be) with the usual bass and this groove. */
static void song_of(sc_song *s, int g, int bars, int tier, uint32_t take)
{
    sc_song_demo(s);
    s->chord_count = 0;
    for (int left = bars; left > 0; left -= 8, ++s->chord_count) {
        s->chords[s->chord_count] = s->chords[0];
        s->chords[s->chord_count].length_16ths = (uint8_t)((left > 8 ? 8 : left) * 16);
    }
    sc_song_apply_style(s, 0, 0, tier, false);
    g_drums = sc_song_find_seat(s, SC_SEAT_DRUMS);
    s->seats[g_drums].enabled = 1;
    s->seats[g_drums].feel.pattern = (uint8_t)(g + 1);
    s->tempo_bpm = 120.0f;
    s->swing_pct = 50;
    s->own_fills = 1;
    sc_song_set_take(s, take);
    sc_song_compile(s);
}

static const sc_band_fill_def *fill_of(int g, int k)
{
    return &sc_band_fill_defs[sc_band_fill_ids[sc_band_groove_fills[g].offset + k]];
}

static int notes_of(const sc_band_seat_plan *sp, int64_t from, int64_t to, sc_note out[CAP])
{
    return sc_band_drums_notes_edited(&sp->drummer, &sp->take.drums, from, to, out, CAP);
}

/* The hits of a fill as written, rolls split, `at` the loop tick it starts on. */
static int written(const sc_band_fill_def *f, int64_t at, sc_note out[CAP])
{
    int n = 0;
    for (int i = 0; i < f->lane_count; ++i) {
        const sc_band_drum_lane *l = &sc_band_fill_lanes[f->lane_offset + i];
        for (int k = 0; k < l->steps; ++k) {
            const uint8_t s = sc_band_fill_steps[l->offset + k];
            const int hits = sc_band_roll_hits((uint8_t)(s >> 3)), step = SC_PPQ / l->div;
            const int apart = sc_band_is_flam((uint8_t)(s >> 3)) ? 0 : step * sc_band_roll_steps((uint8_t)(s >> 3)) / hits;
            for (int h = 0; (s & 7u) && h < hits; ++h) {
                out[n].tick = at + k * step + h * apart;
                out[n++].pitch = l->voice;
            }
        }
    }
    return n;
}

static bool has(const sc_note *n, int count, int64_t tick, int voice)
{
    for (int i = 0; i < count; ++i)
        if (n[i].tick == tick && n[i].pitch == voice)
            return true;
    return false;
}

/* ---- Which one ------------------------------------------------------------------------- */

static void check_pick(void)
{
    static sc_band_plan plan, again;
    static sc_song s;
    const int g = groove("trap_half");
    CHECK(sc_band_drum_grooves[g].bars == 2 && sc_band_groove_fills[g].count == 4);
    song_of(&s, g, 16, SC_TIER_GROOVE, 0);
    s.seed = 0x5C5C5C5Cu; /* not the home take, whatever that is */
    sc_band_plan_build(&plan, &s);
    for (int tier = SC_TIER_SPARSE; tier <= SC_TIER_FULL; ++tier) {
        song_of(&s, g, 16, tier, 0);
        sc_band_plan_build(&plan, &s);
        const sc_band_seat_plan *sp = &plan.seat[g_drums];
        CHECK(sc_band_is_home_take(sp->drummer.seed));
        for (int bar = 0; bar < 16; ++bar) { /* the first of the list, then the next; every phrase the first turn */
            const int want = tier == SC_TIER_SPARSE ? 0 : bar == 7 ? 1 : bar == 15 ? 2 : bar % 4 == 3 ? 2 : 0;
            CHECK_MSG(sp->take.drums.turn[bar] == want, "tier %d bar %d: fill %d, not %d", tier, bar,
                      sp->take.drums.turn[bar], want);
        }
    }

    unsigned turns = 0, autos = 0;
    for (uint32_t take = 1; take < 60; ++take) {
        song_of(&s, g, 32, SC_TIER_FULL, take);
        sc_band_plan_build(&plan, &s);
        sc_band_plan_build(&again, &s);
        const uint8_t *t = plan.seat[g_drums].take.drums.turn;
        CHECK(!memcmp(&plan.seat[g_drums].take.drums, &again.seat[g_drums].take.drums, sizeof plan.seat[0].take.drums));
        for (int bar = 0; bar < 32; ++bar) {
            if (bar % 4 != 3) {
                CHECK(t[bar] == 0);
                continue;
            }
            const sc_band_fill_def *f = fill_of(g, t[bar] - 1);
            CHECK(t[bar] > 0 && f->use & (bar % 8 == 7 ? SC_BAND_FILL_AUTO : SC_BAND_FILL_TURN));
            if (bar % 8 == 3) {
                CHECK(t[bar] == t[3]); /* a take keeps to one turn */
                turns |= 1u << t[bar];
            } else {
                CHECK(bar == 7 || t[bar] != t[bar - 8]);
                autos |= 1u << t[bar];
            }
        }
        for (int64_t at = 0; at < 32 * BAR; at += BAR) { /* and the plan is not needed to know the automatic one */
            static sc_note a[CAP], b[CAP];
            sc_band_drum_edits e;
            memset(&e, 0, sizeof e);
            memcpy(e.turn, t, sizeof e.turn);
            if (at / BAR % 8 != 7)
                continue;
            const int n = sc_band_drums_notes(&plan.seat[g_drums].drummer, at, at + BAR, a, CAP);
            CHECK(n == sc_band_drums_notes_edited(&plan.seat[g_drums].drummer, &e, at, at + BAR, b, CAP) &&
                  !memcmp(a, b, (size_t)n * sizeof a[0]));
        }
    }
    CHECK(turns == (1u << 2 | 1u << 3) && autos == (1u << 1 | 1u << 2));
}

/* ---- What is heard of them in the loop ------------------------------------------------------ */

static void check_in_the_loop(void)
{
    static sc_band_plan plan, usual;
    static sc_song s;
    static sc_note n[CAP], u[CAP], w[CAP];
    const int trap = groove("trap_half"), sample = groove(SAMPLE);
    int with = 0;
    for (int g = 0; g < SC_BAND_DRUM_COUNT; with += sc_band_groove_fills[g].count > 0, ++g)
        for (int tier = SC_TIER_SPARSE; tier <= SC_TIER_FULL && sc_band_groove_fills[g].count; ++tier)
            for (uint32_t take = 0; take < 6; ++take) {
                song_of(&s, g, 16, tier, take);
                sc_band_plan_build(&plan, &s);
                const sc_band_seat_plan *sp = &plan.seat[g_drums];
                sc_band_drum_edits without = sp->take.drums;
                memset(without.turn, 0, sizeof without.turn);
                for (int bar = 0; bar < 16; ++bar) {
                    const int64_t at = bar * (int64_t)BAR;
                    const int k = notes_of(sp, at, at + BAR, n);
                    if (sp->take.drums.turn[bar] == 0) {
                        for (int i = 0; i < k; ++i)
                            CHECK(!(n[i].flags & SC_NOTE_FILL));
                        continue;
                    }
                    const sc_band_fill_def *f = fill_of(g, sp->take.drums.turn[bar] - 1);
                    const int64_t start = at + BAR - f->beats * SC_PPQ;
                    const int m = sc_band_drums_notes_edited(&sp->drummer, &without, at, at + BAR, u, CAP);
                    int before = 0, was = 0, own = 0, hits = 0;
                    for (int i = 0; i < k; ++i) {
                        before += n[i].tick < start;
                        if (n[i].tick < start)
                            CHECK(has(u, m, n[i].tick, n[i].pitch));
                        else if (n[i].flags & SC_NOTE_FILL)
                            own++, hits += sc_band_roll_hits(n[i].roll);
                        else
                            CHECK(SC_BAND_IS_PERC(n[i].pitch) || f->keeps >> n[i].pitch & 1u);
                    }
                    for (int i = 0; i < m; ++i)
                        was += u[i].tick < start;
                    CHECK_MSG(before == was, "%s bar %d: %d hits before the fill, not %d",
                              sc_band_drum_grooves[g].id, bar, before, was);
                    CHECK(hits == written(f, start, w) && (own > 0) == (f->lane_count > 0));
                }
            }

    CHECK(with > 20);

    /* The hole: nothing at all from the drums in the last beat, and everything as ever in the beat before. */
    song_of(&s, trap, 4, SC_TIER_FULL, 0);
    sc_band_plan_build(&plan, &s);
    CHECK(notes_of(&plan.seat[g_drums], 3 * BAR + 3 * SC_PPQ, 4 * BAR, n) == 0);
    CHECK(notes_of(&plan.seat[g_drums], 3 * BAR + 2 * SC_PPQ, 3 * BAR + 3 * SC_PPQ, n) > 0);
    /* A roll of three over two steps, in time and getting louder. */
    song_of(&s, trap, 8, SC_TIER_FULL, 0);
    sc_band_plan_build(&plan, &s);
    int c = notes_of(&plan.seat[g_drums], 7 * BAR + 2 * SC_PPQ + 480, 7 * BAR + 2 * SC_PPQ + 560, n);
    c = sc_band_drums_unroll(n, c, RATE, CAP);
    CHECK(c == 3 && n[1].tick - n[0].tick == 160 && n[2].tick - n[1].tick == 160 &&
          n[0].velocity < n[1].velocity && n[1].velocity < n[2].velocity);
    /* Which one says whether it lands on a crash; the first of these does not. */
    c = notes_of(&plan.seat[g_drums], 0, 80, n);
    CHECK(!has(n, c, 0, SC_BAND_DV_CRASH));
    song_of(&s, sample, 4, SC_TIER_FULL, 0);
    sc_band_plan_build(&plan, &s);
    c = notes_of(&plan.seat[g_drums], 0, 80, n);
    CHECK(has(n, c, 0, SC_BAND_DV_CRASH));

    /* Without the switch a groove of two bars does not fill, and one without fills never knows of it. */
    song_of(&s, trap, 16, SC_TIER_FULL, 3);
    s.own_fills = 0;
    sc_song_compile(&s);
    sc_band_plan_build(&plan, &s);
    for (int bar = 0; bar < 16; ++bar)
        CHECK(plan.seat[g_drums].take.drums.turn[bar] == 0 && !sc_band_drums_is_fill(&plan.seat[g_drums].drummer, bar));
    int others = 0;
    for (int g = 0; g < SC_BAND_DRUM_COUNT; ++g)
        for (uint32_t take = 0; take < 3 && !sc_band_groove_fills[g].count; ++take, ++others) {
            song_of(&s, g, 8, SC_TIER_FULL, take);
            sc_band_plan_build(&plan, &s);
            s.own_fills = 0;
            sc_band_plan_build(&usual, &s);
            const int k = notes_of(&plan.seat[g_drums], 0, 8 * BAR, n);
            CHECK(k == notes_of(&usual.seat[g_drums], 0, 8 * BAR, u) && !memcmp(n, u, (size_t)k * sizeof n[0]));
        }
    CHECK(others > 300);

    /* The plain drummer has them for the button only. */
    const int plain = groove("trap_plain");
    song_of(&s, plain, 16, SC_TIER_FULL, 2);
    sc_band_plan_build(&plan, &s);
    for (int bar = 0; bar < 16; ++bar)
        CHECK(plan.seat[g_drums].take.drums.turn[bar] == 0 && !sc_band_drums_is_fill(&plan.seat[g_drums].drummer, bar));
    CHECK(sc_band_live_press(&s, g_drums, 0, BAR, 1).own);
}

/* ---- On demand --------------------------------------------------------------------------------- */

/* Every place on the grid of 16ths and of triplets, every length: exactly the written hits of one fill of
 * the groove from there to the line, however many. */
static void check_cut(void)
{
    static sc_song s;
    static sc_note n[SC_LIVE_FILL_CAP], w[CAP];
    int most = 0, silent = 0;
    for (int g = 0; g < SC_BAND_DRUM_COUNT; ++g) {
        if (!sc_band_groove_fills[g].count)
            continue;
        for (int energy = 0; energy < 3; ++energy)
            for (int step = SC_TICKS_PER_16; step >= 80; step -= 160)
                for (int64_t from = 0; from < BAR; from += step == 80 ? 320 : step)
                    for (int beat_only = 0; beat_only < 2; ++beat_only) {
                        song_of(&s, g, 4, SC_TIER_FULL, 0);
                        const int64_t at = BAR + from;
                        const int64_t end = beat_only ? (at / SC_PPQ + 1) * SC_PPQ : 2 * BAR;
                        const int c = sc_band_live_fill(&s, g_drums, at, at, end, end % BAR == 0, energy, RATE, n,
                                                        SC_LIVE_FILL_CAP);
                        const int beats = end - at <= SC_PPQ ? 1 : end - at <= 2 * SC_PPQ ? 2 : 4;
                        CHECK(c > 0 && n[c - 1].tick == end && sc_band_live_press(&s, g_drums, at, end, energy).own);
                        bool found = false;
                        for (int k = 0; k < sc_band_groove_fills[g].count && !found; ++k) {
                            const sc_band_fill_def *f = fill_of(g, k);
                            if (!(f->use & SC_BAND_FILL_PRESS) || f->beats < beats)
                                continue;
                            const int all = written(f, end - f->beats * SC_PPQ, w);
                            bool same = true;
                            int want = 0, got = 0;
                            for (int i = 0; i < all; ++i)
                                if (w[i].tick >= at) {
                                    want++;
                                    same = same && has(n, c, w[i].tick, w[i].pitch);
                                }
                            for (int i = 0; i < c; ++i) { /* full: a kick may be added on a beat */
                                const bool added = energy == 2 && n[i].pitch == SC_BAND_DV_KICK &&
                                                   !has(w, all, n[i].tick, SC_BAND_DV_KICK);
                                got += n[i].tick >= at && n[i].tick < end && !added;
                                same = same && (!added || n[i].tick % SC_PPQ == 0); /* else it is another fill's */
                            }
                            found = same && want == got;
                            if (found && got > most)
                                most = got;
                            silent += found && got == 0;
                        }
                        CHECK_MSG(found, "%s: energy %d from %lld to %lld: no fill of the groove ends like it",
                                  sc_band_drum_grooves[g].id, energy, (long long)from, (long long)(end - BAR));
                    }
    }
    CHECK_MSG(most == SC_BAND_FILL_HITS_MAX, "the longest has %d hits", most); /* over 24 notes at once */
    CHECK(silent > 0);
}

/* Loudness and swing of a pressed fill. */
static void check_played(void)
{
    static sc_song s;
    static sc_note n[SC_LIVE_FILL_CAP], soft[SC_LIVE_FILL_CAP];
    const int g = groove("jungle_break");
    song_of(&s, g, 4, SC_TIER_FULL, 0);
    s.swing_pct = 60;
    s.swing_grid = 16;
    const int c = sc_band_live_fill(&s, g_drums, BAR, BAR, 2 * BAR, true, 1, RATE, n, SC_LIVE_FILL_CAP);
    const int k = sc_band_live_fill(&s, g_drums, BAR, BAR, 2 * BAR, true, 0, RATE, soft, SC_LIVE_FILL_CAP);
    CHECK(c > 10 && k > 10 && soft[0].velocity < n[0].velocity);
    int64_t last = 0;
    for (int i = 0; i < c - 1; ++i) {
        CHECK(n[i].tick < 2 * BAR && n[i].tick + n[i].length_ticks <= 2 * BAR + SC_PPQ);
        if (n[i].pitch == SC_BAND_DV_SNARE && n[i].tick > last)
            last = n[i].tick;
    }
    /* the pair on the last 16th: that one starts late, and its second half fills what is left */
    const int64_t late = sc_band_live_tick(&s, g_drums, 2 * BAR - 240);
    CHECK(late > 2 * BAR - 240 && last == late + (2 * BAR - late) / 2);
}

/* ---- In the engine -------------------------------------------------------------------------------- */

#define EVENTS 16384
typedef struct heard { sc_ui_event ev[EVENTS]; int n; float *x; } heard;

static heard *play(const sc_song *s, int64_t press, int length, int energy, size_t frames, uint32_t block)
{
    test_engine t = te_make(RATE, 1024u);
    heard *h = calloc(1, sizeof *h);
    void *mem = malloc(sc_ui_ring_size());
    if (!h || !mem || !(h->x = malloc(sizeof(float) * 2 * frames)))
        exit(2);
    sc_ui_ring *ring = sc_ui_ring_init(mem, sc_ui_ring_size());
    sc_engine_set_ui_ring(t.e, ring);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    for (size_t at = 0; at < frames;) {
        size_t n = frames - at < block ? frames - at : block;
        if (press == (int64_t)at) {
            sc_cmd c;
            memset(&c, 0, sizeof c);
            c.type = SC_CMD_FILL;
            c.u.fill.length = (uint8_t)length;
            c.u.fill.energy = (uint8_t)energy;
            CHECK(sc_engine_post(t.e, &c));
        } else if (press > (int64_t)at && press - (int64_t)at < (int64_t)n) {
            n = (size_t)press - at;
        }
        sc_engine_render(t.e, h->x + 2 * at, (uint32_t)n);
        at += n;
        while (h->n < EVENTS && sc_ui_ring_pop(ring, &h->ev[h->n]))
            h->n++;
    }
    CHECK(h->n < EVENTS && sc_ui_ring_dropped(ring) == 0);
    free(mem);
    te_free(&t);
    return h;
}

static void drop(heard *h)
{
    free(h->x);
    free(h);
}

/* The next note of the drums (or of the others) from frame `from` on that is of `voices`. */
static const sc_ui_event *next_on(const heard *h, int *i, bool drums, int64_t from, int64_t to, uint32_t voices)
{
    for (; *i < h->n; ++*i) {
        const sc_ui_event *e = &h->ev[*i];
        if (e->type == SC_UI_NOTE_ON && (e->seat == g_drums) == drums && e->frame >= from && e->frame < to &&
            (!drums || voices >> e->pitch & 1u))
            return &h->ev[(*i)++];
    }
    return NULL;
}

static bool same_part(const heard *a, const heard *b, bool drums, int64_t from, int64_t to, uint32_t voices)
{
    int i = 0, k = 0;
    for (;;) {
        const sc_ui_event *x = next_on(a, &i, drums, from, to, voices), *y = next_on(b, &k, drums, from, to, voices);
        if (!x || !y)
            return !x && !y;
        if (x->frame != y->frame || x->pitch != y->pitch || x->velocity != y->velocity)
            return false;
    }
}

static int64_t frame_of(const sc_song *s, int64_t tick) { return sc__tick_frames(s, RATE, tick); }

static void check_engine(void)
{
    static const char *const ids[] = { "trap_half", "jungle_break", SAMPLE, "trap_plain" };
    static sc_song s;
    uint32_t perc = 0;
    int silent = 0, kept = 0;
    for (int v = 0; v < SC_BAND_DV_ALL; ++v)
        perc |= SC_BAND_IS_PERC(v) ? 1u << v : 0u;
    for (int q = 0; q < 4; ++q) {
        song_of(&s, groove(ids[q]), 4, SC_TIER_FULL, (uint32_t)q);
        const size_t loop = (size_t)frame_of(&s, 4 * BAR), frames = loop * 2;
        heard *plain = play(&s, -1, 0, 0, frames, 256);
        for (int step = 0; step < 32; ++step) { /* on every 16th of the second bar, and between two */
            const int length = step % 7 == 3 ? SC_FILL_TO_BEAT : step % 7 == 6 ? SC_FILL_ONE_BAR : SC_FILL_TO_BAR;
            const int64_t tick = BAR + step / 2 * SC_TICKS_PER_16, press = frame_of(&s, tick) + (step & 1 ? 2903 : 0);
            const int energy = step % 3;
            heard *h = play(&s, press, length, energy, frames, 256), *other = play(&s, press, length, energy, frames, 333);
            CHECK(!memcmp(h->x, other->x, sizeof(float) * 2 * frames)); /* no block size matters */
            drop(other);
            const bool whole = length == SC_FILL_ONE_BAR && tick > BAR;
            const int64_t begin = whole ? frame_of(&s, 2 * BAR) : press;
            const int64_t end = frame_of(&s, whole ? 3 * BAR : length == SC_FILL_TO_BEAT ? (tick / SC_PPQ + 1) * SC_PPQ
                                                                                      : 2 * BAR);
            const int64_t feel = 960; /* 20 ms: how far from the grid a groove may be */
            CHECK(same_part(h, plain, false, 0, (int64_t)frames, 0));
            CHECK_MSG(same_part(h, plain, true, 0, begin - feel, ~0u), "%s step %d: changed before", ids[q], step);
            CHECK_MSG(same_part(h, plain, true, end + feel, (int64_t)frames, ~0u), "%s step %d: changed after",
                      ids[q], step);
            CHECK_MSG(same_part(h, plain, true, 0, (int64_t)frames, perc), "%s step %d: percussion", ids[q], step);
            int i = 0, on = 0;
            while (next_on(h, &i, true, end, end + 1, ~0u))
                on++;
            CHECK_MSG(on > 0, "%s step %d: nothing lands on the line", ids[q], step);

            const int64_t first = whole ? 2 * BAR : tick + (step & 1 ? SC_TICKS_PER_16 : 0);
            const int64_t line = whole ? 3 * BAR : length == SC_FILL_TO_BEAT ? (tick / SC_PPQ + 1) * SC_PPQ : 2 * BAR;
            const sc_band_press p = sc_band_live_press(&s, g_drums, first, line, energy);
            CHECK(p.own);
            if (first < line) { /* what it leaves alone goes on, early strokes and all */
                kept += p.keeps != 0;
                CHECK_MSG(same_part(h, plain, true, 0, end - feel, p.keeps), "%s step %d: %x does not play on",
                          ids[q], step, p.keeps);
            }
            i = 0;
            const sc_ui_event *e = NULL;
            for (int k = 0; k < h->n && !e; ++k)
                if (h->ev[k].type == SC_UI_FILL)
                    e = &h->ev[k];
            CHECK(e != NULL);
            sc_note n[SC_LIVE_FILL_CAP]; /* a silence is said at the press */
            const int c = sc_band_live_fill(&s, g_drums, first, first, line, true, energy, RATE, n, SC_LIVE_FILL_CAP);
            if (e && c > 0 && n[0].tick >= line && first < line) {
                silent++;
                CHECK(e->frame == begin);
            }
            drop(h);
        }
        /* The loop repeats to the sample, fills and all, once it has come round. */
        heard *h = play(&s, -1, 0, 0, loop * 3, 512);
        CHECK(buf_finite(h->x, 6 * loop));
        CHECK(same_part(h, plain, true, 0, (int64_t)frames, ~0u));
        drop(h);
        drop(plain);
    }
    CHECK_MSG(silent > 0 && kept > 0, "%d silent, %d beside limbs that play on", silent, kept);
}

/* A flam: the hit stays where and as loud as it is, a softer one comes 25 ms before it, whatever the tempo.
 * It is not on the loop's first tick, not before the line of a chop's region and not on a press that is
 * too late for it. */
static void check_flam(void)
{
    static sc_band_plan plan;
    static sc_song s;
    static sc_note n[CAP];
    const int g = groove("house_four"), before = (int)sc_band_flam_frames(RATE);
    CHECK(before == 1200 && sc_band_flam_frames(44100u) == 1102);
    const int64_t at = 3 * BAR + 15 * SC_TICKS_PER_16;
    for (int bpm = 60; bpm <= 180; bpm += 60)
        for (int swing = 50; swing <= 62; swing += 12) {
            song_of(&s, g, 4, SC_TIER_GROOVE, 0);
            s.tempo_bpm = (float)bpm;
            s.swing_pct = (uint8_t)swing;
            s.swing_grid = 16;
            sc_song_compile(&s);
            sc_band_plan_build(&plan, &s);
            const int c = sc_band_seat_notes(&plan, &s, g_drums, at, at + SC_TICKS_PER_16, RATE, n, CAP);
            int claps = 0;
            for (int i = 0; i < c; ++i)
                claps += n[i].pitch == SC_BAND_DV_CLAP;
            CHECK(claps == 2);
            for (int i = 0; i + 1 < c; ++i)
                if (sc_band_is_flam(n[i + 1].roll)) {
                    CHECK(n[i].roll == 0 && n[i].pitch == SC_BAND_DV_CLAP && n[i + 1].pitch == SC_BAND_DV_CLAP);
                    CHECK(n[i].tick == n[i + 1].tick && n[i].tick == sc_band_live_tick(&s, g_drums, at));
                    CHECK(n[i].offset_frames - n[i + 1].offset_frames == before && 2 * n[i + 1].velocity < n[i].velocity);
                }
        }

    memset(n, 0, sizeof n);
    n[0].roll = SC_BAND_ROLL_FLAM;
    n[0].velocity = 50000;
    CHECK(sc_band_drums_unroll(n, 1, RATE, CAP) == 1 && n[0].roll == 0 && n[0].velocity == 50000);
    n[0].roll = SC_BAND_ROLL_FLAM;
    n[0].tick = SC_PPQ;
    n[1] = n[2] = n[0];
    CHECK(sc_band_drums_unroll(n, 3, RATE, 4) == 4 && n[0].roll == 0 && sc_band_is_flam(n[1].roll) && n[2].roll == 0 &&
          n[3].roll == 0); /* little room: the soft strokes go, never a hit */

    /* In the engine, on every engine: heard that much earlier, the same in every pass and block size. */
    for (int e = 0; e < 5; ++e) {
        static const uint8_t engines[] = { SC_ENGINE_CHIP, SC_ENGINE_FM, SC_ENGINE_WAVE, SC_ENGINE_SID, SC_ENGINE_QUAD };
        song_of(&s, g, 4, SC_TIER_GROOVE, 0);
        sc_song_set_engine(&s, engines[e]);
        sc_song_compile(&s);
        const size_t loop = (size_t)frame_of(&s, 4 * BAR);
        heard *h = play(&s, -1, 0, 0, 2 * loop, 256), *other = play(&s, -1, 0, 0, 2 * loop, 77);
        CHECK(!memcmp(h->x, other->x, sizeof(float) * 4 * loop));
        for (int pass = 0; pass < 2; ++pass) {
            const int64_t near = (int64_t)loop * pass + frame_of(&s, at);
            int64_t hit[4] = { 0 };
            int k = 0;
            for (int i = 0; i < h->n && k < 4; ++i)
                if (h->ev[i].type == SC_UI_NOTE_ON && h->ev[i].seat == g_drums && h->ev[i].pitch == SC_BAND_DV_CLAP &&
                    h->ev[i].frame > near - 2400 && h->ev[i].frame < near + 2400)
                    hit[k++] = h->ev[i].frame;
            CHECK_MSG(k == 2 && hit[1] - hit[0] == before, "engine %d pass %d: %d claps, %lld apart", e, pass, k,
                      (long long)(hit[1] - hit[0]));
        }
        drop(other);
        drop(h);

        /* Pressed between the soft stroke and the hit: the hit alone. */
        const int64_t late = frame_of(&s, BAR + 15 * SC_TICKS_PER_16) - 400;
        h = play(&s, late, SC_FILL_TO_BAR, 1, loop, 256);
        const sc_band_press p = sc_band_live_press(&s, g_drums, BAR + 15 * SC_TICKS_PER_16, 2 * BAR, 1);
        int claps = 0;
        for (int i = 0; i < h->n; ++i)
            claps += h->ev[i].type == SC_UI_NOTE_ON && h->ev[i].seat == g_drums && h->ev[i].pitch == SC_BAND_DV_CLAP &&
                     h->ev[i].frame >= late && h->ev[i].frame < late + 2400;
        CHECK(p.own && claps <= 1);
        drop(h);
    }
}

int main(void)
{
    check_pick();
    check_in_the_loop();
    check_cut();
    check_played();
    check_engine();
    check_flam();
    return test_finish("test_own_fills");
}
