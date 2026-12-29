/* Touch and form: where the band sits against the grid (tick 0, limits per limb and engine, habits,
 * drift, strum, swing shared by all), the pulse of the hats, the form of the loop with its short
 * turnarounds, fill energy and the feels of a style. */
#include "test_util.h"
#include "sc_internal.h"

#include "band_feel.h"
#include "band_plan.h"
#include "band_tables.h"

#define RATE 48000u
#define CAP  4096
#define BAR  ((int64_t)SC_TICKS_PER_BAR_44)
#define US(n) ((int)((int64_t)(n) * 1000000 / (int)RATE))
#define ROUND_US 21 /* one frame */

typedef struct notes { int n; sc_note v[CAP]; } notes;

static sc_band_plan g_plan;
static notes g_a, g_b;

static void collect(const sc_song *s, int seat, notes *out)
{
    out->n = 0;
    for (int64_t t = 0; t < g_plan.tl.total_ticks; t += SC_TICKS_PER_16)
        out->n += sc_band_seat_notes(&g_plan, s, seat, t, t + SC_TICKS_PER_16, RATE,
                                     out->v + out->n, CAP - out->n);
    CHECK(out->n > 0 && out->n < CAP);
}

/* A style with a drummer, a section and an engine everywhere, `bars` chords of a bar. */
static void band(sc_song *s, int style, int feel, int bars, uint8_t engine, uint32_t take)
{
    sc_song_demo(s);
    sc_chord four[4];
    memcpy(four, s->chords, sizeof four);
    for (int i = 0; i < bars && i < SC_MAX_CHORDS; ++i) {
        s->chords[i] = four[i % 4];
        s->chords[i].length_16ths = 16;
        s->chords[i].push = SC_PUSH_NONE;
    }
    s->chord_count = (uint8_t)bars;
    s->tempo_bpm = 100.0f;
    CHECK(sc_song_apply_style(s, style, feel, 1, false));
    CHECK(sc_song_seat_player(s, SC_SEAT_DRUMS, SC_SEAT_DRUMS, style, 1));
    CHECK(sc_song_seat_player(s, SC_SEAT_SECTION, SC_SEAT_SECTION, style, 1));
    sc_song_set_engine(s, engine);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s->seats[i].take_seed ^= take * 0x9e3779b9u;
    sc_song_compile(s);
    sc_band_plan_build(&g_plan, s);
}

/* Every style, every engine, takes and tempos: tick 0 is on the grid, nobody leaves the limits of
 * the limb, and the seats that do not strum are inside the engine's share of the variation. */
static void test_limits(void)
{
    static const float tempo[3] = { 60.0f, 100.0f, 180.0f };
    long moved = 0, seen[SC_BAND_LIMB_COUNT] = { 0 };
    for (int k = 0; k < sc_style_count(); ++k)
        for (int e = 0; e < SC_ENGINE_COUNT; ++e)
            for (uint32_t t = 0; t < 6; ++t) {
                sc_song s;
                band(&s, k, 0, t & 1 ? 8 : 4, (uint8_t)e, t);
                s.tempo_bpm = tempo[t % 3];
                sc_band_plan_build(&g_plan, &s);
                for (int seat = 0; seat < SC_MAX_SEATS; ++seat) {
                    if (g_plan.seat[seat].play == SC_BAND_PLAY_PLACEHOLDER)
                        continue;
                    const sc_seat *st = &s.seats[seat];
                    const int share = sc_band_touch_engine_pct((uint8_t)e);
                    /* 12 % of a 16th, drift and rest up to 1.3 times */
                    const int cap = (int)(1800000.0f / s.tempo_bpm);
                    const int loose = 1000 * st->feel.loose_ms; /* 4 ms in the first styles */
                    const int lean = abs(st->feel.timing_ms * 1000) < cap ? abs(st->feel.timing_ms * 1000) : cap;
                    collect(&s, seat, &g_a);
                    for (int i = 0; i < g_a.n; ++i) {
                        const sc_note *n = &g_a.v[i];
                        const int us = US(n->offset_frames);
                        if (n->tick == 0) {
                            CHECK_MSG(n->offset_frames == 0, "%s: seat %d is %d us off tick 0",
                                      sc_style_id(k), seat, us);
                            continue;
                        }
                        moved += us != 0;
                        int lo, hi, limb;
                        if (st->feel.drag_hi_ms) { /* late by its drag, never early and never near the next 16th */
                            const int far = (int)(6750000.0f / s.tempo_bpm);
                            limb = st->role == SC_SEAT_BASS ? SC_BAND_LIMB_BASS : SC_BAND_LIMB_CHORDS;
                            lo = st->feel.drag_lo_ms * 1000 - loose * 13 / 10;
                            hi = st->feel.drag_hi_ms * 1000 + loose * 13 / 10;
                            hi = hi < far ? hi : far;
                            hi = hi < 60000 ? hi : 60000;
                            lo = lo < 0 ? 0 : lo < hi ? lo : hi;
                            if (e != SC_ENGINE_CHIP && st->role != SC_SEAT_BASS)
                                hi += st->feel.strum_ms * 1000;
                        } else if (st->role == SC_SEAT_BASS) {
                            limb = SC_BAND_LIMB_BASS;
                            hi = n->tick % BAR == 0 ? 4000 : 8000;
                            lo = -hi;
                            CHECK(abs(us) <= lean + loose * share / 100 + ROUND_US);
                        } else if (st->role == SC_SEAT_CHORDS || st->role == SC_SEAT_ARP) { /* or the second part */
                            limb = SC_BAND_LIMB_CHORDS;
                            lo = -8000;
                            hi = 25000;
                            if (e == SC_ENGINE_CHIP) /* no strum */
                                CHECK(abs(us) <= lean + loose * share / 100 * 12 / 10 + ROUND_US);
                        } else if (st->role == SC_SEAT_SECTION) {
                            limb = SC_BAND_LIMB_SECTION;
                            lo = 0;
                            hi = 20000;
                        } else if (n->pitch == SC_BAND_DV_KICK || n->pitch == SC_BAND_DV_CRASH) {
                            limb = SC_BAND_LIMB_KICK;
                            hi = 1500 * share / 100;
                            lo = -hi;
                        } else if (n->pitch == SC_BAND_DV_SNARE || n->pitch == SC_BAND_DV_XSTICK ||
                                   n->pitch == SC_BAND_DV_CLAP) {
                            const bool ghost = n->accent == 0;
                            limb = ghost ? SC_BAND_LIMB_GHOST : SC_BAND_LIMB_BACKBEAT;
                            lo = ghost ? -12000 : -5000;
                            hi = ghost ? 12000 : 20000;
                            if (ghost) /* only a lean of its own, which the first styles have none of */
                                CHECK(abs(us) <= abs(st->feel.ghost_ms) * 1000 + 4000 * share / 100 * 12 / 10 + ROUND_US);
                        } else {
                            limb = SC_BAND_LIMB_CYMBAL;
                            hi = 3000 * share / 100 * 12 / 10;
                            lo = -hi;
                        }
                        ++seen[limb];
                        CHECK_MSG(us >= lo - ROUND_US && us <= hi + ROUND_US,
                                  "%s engine %d: seat %d voice %d tick %d is %d us off", sc_style_id(k),
                                  e, seat, n->pitch, (int)n->tick, us);
                    }
                }
            }
    CHECK(moved > 1000);
    CHECK(seen[SC_BAND_LIMB_KICK] && seen[SC_BAND_LIMB_BACKBEAT] && seen[SC_BAND_LIMB_GHOST] &&
          seen[SC_BAND_LIMB_CYMBAL] && seen[SC_BAND_LIMB_BASS] && seen[SC_BAND_LIMB_SECTION]);
}

/* A player's bars are alike: the same place in two bars differs less than two places do; the drift
 * is a slow line that closes over the loop end; another take has other habits. */
static void test_habit_and_drift(void)
{
    sc_song s;
    band(&s, SC_BAND_STYLE_funk, 0, 8, SC_ENGINE_FM, 3);
    const sc_band_touch *t = &g_plan.seat[SC_SEAT_DRUMS].touch;
    int most = 0;
    for (int64_t tick = 0; tick < t->total; tick += 80) {
        const int d = abs(sc_band_touch_drift(t, (tick + 80) % t->total) - sc_band_touch_drift(t, tick));
        CHECK(abs(sc_band_touch_drift(t, tick)) <= 1000);
        most = d > most ? d : most;
    }
    CHECK_MSG(most <= 2000 * 80 / 1920 + 2, "the drift jumps by %d", most);
    CHECK(sc_band_touch_drift(t, 0) == 0);

    /* neighbours go the same way: correlation over many takes */
    double ab = 0.0, aa = 0.0, bb = 0.0;
    for (uint32_t k = 1; k < 60; ++k) {
        band(&s, SC_BAND_STYLE_funk, 0, 8, SC_ENGINE_FM, k);
        for (int64_t tick = 0; tick < t->total - 480; tick += 480) {
            const double a = sc_band_touch_drift(t, tick), b = sc_band_touch_drift(t, tick + 480);
            ab += a * b; aa += a * a; bb += b * b;
        }
    }
    CHECK_MSG(ab > 0.5 * sqrt(aa * bb), "neighbouring drift correlates %.2f", ab / sqrt(aa * bb));

    long same = 0, other = 0, count = 0, differ = 0;
    for (uint32_t k = 1; k < 20; ++k) {
        band(&s, SC_BAND_STYLE_disco, 0, 8, SC_ENGINE_FM, k);
        collect(&s, SC_SEAT_DRUMS, &g_a);
        for (int i = 0; i < g_a.n; ++i)
            for (int j = i + 1; j < g_a.n; ++j) {
                const sc_note *a = &g_a.v[i], *b = &g_a.v[j];
                if (a->pitch != SC_BAND_DV_HH_OPEN || b->pitch != a->pitch)
                    continue;
                const int d = abs(a->offset_frames - b->offset_frames);
                if (b->tick - a->tick == 2 * BAR) { same += d; ++count; }
                if (b->tick - a->tick == 2 * BAR + SC_PPQ) { other += d; ++differ; }
            }
    }
    CHECK_MSG(count > 50 && differ > 50 && same * differ < other * count,
              "habits: %ld/%ld in the same place, %ld/%ld in the next", same, count, other, differ);

    band(&s, SC_BAND_STYLE_funk, 0, 4, SC_ENGINE_FM, 1);
    collect(&s, SC_SEAT_BASS, &g_a);
    band(&s, SC_BAND_STYLE_funk, 0, 4, SC_ENGINE_FM, 2);
    collect(&s, SC_SEAT_BASS, &g_b);
    CHECK(g_a.n != g_b.n || memcmp(g_a.v, g_b.v, (size_t)g_a.n * sizeof g_a.v[0]));
}

/* Chords roll: one note at the hand's place, the others after it, in order and soon over. A chip
 * strikes them together. */
static void test_strum(void)
{
    int rolled = 0;
    for (int k = 0; k < sc_style_count(); ++k)
        for (int e = 0; e < SC_ENGINE_COUNT; ++e) {
            sc_song s;
            band(&s, k, 0, 4, (uint8_t)e, 1);
            collect(&s, SC_SEAT_CHORDS, &g_a);
            const int strum = s.seats[SC_SEAT_CHORDS].feel.strum_ms;
            for (int i = 0; i < g_a.n; i += g_a.v[i].voice_count) {
                int lo = INT32_MAX, hi = INT32_MIN;
                const int voices = g_a.v[i].voice_count;
                for (int j = i; j < i + voices && j < g_a.n; ++j) {
                    lo = g_a.v[j].offset_frames < lo ? g_a.v[j].offset_frames : lo;
                    hi = g_a.v[j].offset_frames > hi ? g_a.v[j].offset_frames : hi;
                }
                if (e == SC_ENGINE_CHIP || g_a.v[i].tick == 0)
                    CHECK(lo == hi);
                CHECK(US(hi - lo) <= (strum > 16 ? strum : 16) * 1000 + ROUND_US);
                rolled += hi > lo;
            }
        }
    CHECK(rolled > 100);
}

/* One swing for the whole band: a drummer written on triplets puts the off-beat of everybody else
 * on the last triplet, and the ride of jazz meets the comp and the bass there. */
static void test_swing_agrees(void)
{
    int triplets = 0;
    CHECK(sc_band_swing_from_pct(67) == 667);
    for (int k = 0; k < sc_style_count(); ++k)
        for (int f = 0; f < sc_style_feel_count(k); ++f) {
            sc_song s;
            band(&s, k, f, 4, SC_ENGINE_FM, 0);
            const int groove = s.seats[SC_SEAT_DRUMS].feel.pattern - 1;
            if (!sc_band_drums_swings(groove)) {
                ++triplets;
                CHECK_MSG(s.swing_pct == 67 && s.swing_grid == 8, "%s feel %d swings %d",
                          sc_style_id(k), f, s.swing_pct);
                CHECK(sc_band_swing_tick(SC_PPQ / 2, g_plan.swing, 8) == 2 * SC_PPQ / 3);
            }
        }
    CHECK(triplets >= 4);

    sc_song s;
    int off[2] = { 0, 0 };
    band(&s, SC_BAND_STYLE_jazz, 0, 8, SC_ENGINE_FM, 1);
    for (int r = 0; r < 2; ++r) {
        collect(&s, r ? SC_SEAT_DRUMS : SC_SEAT_CHORDS, &g_a);
        for (int i = 0; i < g_a.n; ++i) {
            const int at = (int)(g_a.v[i].tick % SC_PPQ);
            CHECK_MSG(at == 0 || at == 640 || (r && at == 320), "jazz seat %d plays at %d", r, at);
            off[r] += at == 640;
        }
    }
    CHECK(off[0] > 0 && off[1] > 0);
}

/* The lean belongs to the backbeat: not to the ghosts, nor the fills; the one-drop's kick and stick
 * stay one stroke. */
static void test_lean(void)
{
    sc_song s;
    int back = 0, fill = 0, unison = 0;
    band(&s, SC_BAND_STYLE_country, 0, 8, SC_ENGINE_FM, 0);
    s.seats[SC_SEAT_DRUMS].feel.loose_ms = 0;
    sc_band_plan_build(&g_plan, &s);
    collect(&s, SC_SEAT_DRUMS, &g_a);
    for (int i = 0; i < g_a.n; ++i) {
        const sc_note *n = &g_a.v[i];
        const bool stick = n->pitch == SC_BAND_DV_SNARE || n->pitch == SC_BAND_DV_XSTICK;
        const bool in = sc_band_drums_in_fill(&g_plan.seat[SC_SEAT_DRUMS].drummer,
                                              &g_plan.seat[SC_SEAT_DRUMS].take.drums, n->tick);
        const bool lean = stick && !in && n->accent > 0 && n->tick % SC_PPQ == 0 && n->tick > 0;
        CHECK_MSG(n->offset_frames == (lean ? s.seats[SC_SEAT_DRUMS].feel.timing_ms * 48 : 0),
                  "voice %d tick %d: %d frames", n->pitch, (int)n->tick, (int)n->offset_frames);
        back += lean;
        fill += stick && in;
    }
    CHECK(back > 5 && fill > 0);

    for (uint32_t t = 0; t < 8; ++t) {
        band(&s, SC_BAND_STYLE_reggae, 0, 4, SC_ENGINE_FM, t);
        collect(&s, SC_SEAT_DRUMS, &g_a);
        for (int i = 0; i < g_a.n; ++i)
            for (int j = 0; j < g_a.n; ++j)
                if (g_a.v[i].tick == g_a.v[j].tick && g_a.v[i].pitch == SC_BAND_DV_KICK &&
                    g_a.v[j].pitch == SC_BAND_DV_XSTICK) {
                    ++unison;
                    CHECK(abs(US(g_a.v[i].offset_frames - g_a.v[j].offset_frames)) <=
                          SC_BAND_UNISON_US + ROUND_US);
                }
        CHECK(s.seats[SC_SEAT_BASS].feel.timing_ms == -2);
    }
    CHECK(unison >= 16);
}

/* Every groove with a closed hat or ride lane of one level gets a pulse from it. */
static void test_accents(void)
{
    for (int g = 0; g < SC_BAND_DRUM_COUNT; ++g) {
        sc_song s;
        band(&s, SC_BAND_STYLE_rock, 0, 1, SC_ENGINE_FM, 0);
        sc_seat *st = &s.seats[SC_SEAT_DRUMS];
        st->feel.pattern = (uint8_t)(g + 1);
        st->feel.loose_ms = 0;
        for (int depth = 0; depth < 2; ++depth) {
            st->feel.accent_depth = depth ? 100 : 0;
            sc_band_plan_build(&g_plan, &s);
            collect(&s, SC_SEAT_DRUMS, depth ? &g_b : &g_a);
        }
        CHECK(g_a.n == g_b.n);
        for (int voice = SC_BAND_DV_HH_CLOSED; voice <= SC_BAND_DV_RIDE; ++voice) {
            if (voice == SC_BAND_DV_HH_OPEN || voice == SC_BAND_DV_HH_PEDAL)
                continue;
            int lo = 65535, hi = 0, n = 0, place = -1;
            bool apart = g < SC_BAND_DRUM_house_four, loud = apart; /* a later one may have one stroke a beat, or only ghosts */
            for (int i = 0; i < g_b.n; ++i) {
                if (g_b.v[i].pitch != voice)
                    continue;
                CHECK(g_b.v[i].tick == g_a.v[i].tick && g_b.v[i].offset_frames == 0);
                lo = g_b.v[i].velocity < lo ? g_b.v[i].velocity : lo;
                hi = g_b.v[i].velocity > hi ? g_b.v[i].velocity : hi;
                apart = apart || (place >= 0 && place != g_b.v[i].tick % SC_PPQ);
                place = (int)(g_b.v[i].tick % SC_PPQ);
                loud = loud || g_b.v[i].accent != 0;
                ++n;
            }
            if (n > 0 && apart && loud && !(sc_band_drum_infos[g].flags & SC_BAND_INFO_PLAIN)) /* he is meant to be even */
                CHECK_MSG(lo * 100 <= hi * 93, "%s voice %d is flat: %d to %d",
                          sc_band_drum_grooves[g].id, voice, lo, hi);
        }
    }
    /* 16ths fall off less in a fast song */
    sc_song s;
    band(&s, SC_BAND_STYLE_funk, 0, 1, SC_ENGINE_FM, 0);
    CHECK(g_plan.seat[SC_SEAT_DRUMS].touch.accent_pct == 100);
    s.tempo_bpm = 200.0f;
    sc_band_plan_build(&g_plan, &s);
    CHECK(g_plan.seat[SC_SEAT_DRUMS].touch.accent_pct == 70);
}

/* The hits of a bar as (place, pitch), one word per bar. */
static uint32_t bar_print(const notes *v, int bar)
{
    uint32_t h = 0;
    for (int i = 0; i < v->n; ++i)
        if (v->v[i].tick / BAR == bar)
            h += sc_note_hash(1u, 0, v->v[i].tick % BAR, v->v[i].pitch, 1);
    return h;
}

static void test_form(void)
{
    static const char *const want[9] = { "", "A", "AT", "ABT", "ABAT", "ABAAT", "ABATAT", "ABATABT",
                                         "ABATABAT" };
    for (int bars = 1; bars <= 8; ++bars)
        for (int bar = 0; bar < bars; ++bar) {
            const sc_band_form_part p = sc_band_form(bar, bars);
            const char c = p == SC_BAND_FORM_A ? 'A' : p == SC_BAND_FORM_TURN ? 'T' : 'B';
            CHECK_MSG(c == want[bars][bar], "bar %d of %d is %c", bar + 1, bars, c);
        }

    /* the drummer in every one-bar groove without overlays: A twice alike, the answer and the
     * turnaround not, on every take; takes differ from each other. The grooves after these have
     * no moves of their own yet */
    for (int g = 0; g <= SC_BAND_DRUM_afrobeat; ++g) {
        const sc_band_drum_groove *gr = &sc_band_drum_grooves[g];
        uint32_t take[12];
        int distinct = 0;
        for (uint32_t t = 0; t < 12; ++t) {
            sc_song s;
            band(&s, SC_BAND_STYLE_rock, 0, 4, SC_ENGINE_FM, t);
            s.seats[SC_SEAT_DRUMS].feel.pattern = (uint8_t)(g + 1);
            sc_band_plan_build(&g_plan, &s);
            collect(&s, SC_SEAT_DRUMS, &g_a);
            uint32_t p[4];
            for (int bar = 0; bar < 4; ++bar)
                p[bar] = bar_print(&g_a, bar);
            if (gr->bars == 1) {
                /* the open hat on the one of a short loop is bar 1's only */
                if (!sc_band_drums_turns(g))
                    CHECK_MSG(p[0] == p[2], "%s take %u: A is not A", gr->id, (unsigned)t);
                CHECK_MSG(p[1] != p[2], "%s take %u: no answer", gr->id, (unsigned)t);
                CHECK_MSG(p[3] != p[2], "%s take %u: no turnaround", gr->id, (unsigned)t);
            }
            take[t] = p[1] * 3u + p[2] * 5u + p[3] * 7u;
            bool fresh = true;
            for (uint32_t k = 0; k < t; ++k)
                fresh = fresh && take[k] != take[t];
            distinct += fresh;
        }
        CHECK_MSG(distinct >= 7, "%s: %d takes of 12 are distinct", gr->id, distinct);
    }

    /* a pitched seat too: funk bass over one chord */
    for (uint32_t t = 0; t < 6; ++t) {
        sc_song s;
        band(&s, SC_BAND_STYLE_funk, 0, 8, SC_ENGINE_FM, t);
        for (int i = 1; i < 8; ++i)
            s.chords[i] = s.chords[0];
        sc_song_compile(&s);
        sc_band_plan_build(&g_plan, &s);
        collect(&s, SC_SEAT_BASS, &g_a);
        CHECK(bar_print(&g_a, 0) == bar_print(&g_a, 2) && bar_print(&g_a, 0) == bar_print(&g_a, 4));
        CHECK(bar_print(&g_a, 1) == bar_print(&g_a, 5) && bar_print(&g_a, 1) != bar_print(&g_a, 0));
        CHECK(bar_print(&g_a, 3) == bar_print(&g_a, 7) && bar_print(&g_a, 3) != bar_print(&g_a, 0));
    }
}

static int voices_in(const notes *v, int voice, int64_t from, int64_t to)
{
    int n = 0;
    for (int i = 0; i < v->n; ++i)
        n += v->v[i].pitch == voice && v->v[i].tick >= from && v->v[i].tick < to;
    return n;
}

/* Short loops turn round without a crash: two bars with a pickup, four with a fill of one beat and
 * an open hat on the one. The metal drive only crashes after a whole fill. */
static void test_turnarounds(void)
{
    for (int k = 0; k < sc_style_count(); ++k)
        for (uint32_t t = 0; t < 4; ++t)
            for (int bars = 1; bars <= 8; bars *= 2) {
                sc_song s;
                band(&s, k, 0, bars, SC_ENGINE_FM, t);
                const sc_band_seat_plan *sp = &g_plan.seat[SC_SEAT_DRUMS];
                const int groove = sp->drummer.groove;
                collect(&s, SC_SEAT_DRUMS, &g_a);
                CHECK(sp->drummer.groove < SC_BAND_DRUM_COUNT);
                if (bars < 8)
                    CHECK_MSG(voices_in(&g_a, SC_BAND_DV_CRASH, 0, bars * BAR) == 0,
                              "%s, %d bars: a crash", sc_style_id(k), bars);
                CHECK(bars != 2 || sp->take.drums.turn[1] == 0);
                if (bars == 4 && sc_band_drums_turns(groove)) {
                    CHECK(sp->take.drums.turn[3] != 0 && sp->take.drums.turn[0] == 0);
                    int hits = 0, loud = 0;
                    for (int i = 0; i < g_a.n; ++i)
                        if (g_a.v[i].tick >= 4 * BAR - SC_PPQ) {
                            ++hits;
                            loud += g_a.v[i].tick == 4 * BAR - SC_PPQ && g_a.v[i].accent > 0 &&
                                    g_a.v[i].pitch != SC_BAND_DV_KICK;
                        }
                    CHECK_MSG(hits >= 3 && loud > 0, "%s: %d hits", sc_style_id(k), hits);
                }
                if (bars == 4 && !sc_band_drums_turns(groove))
                    for (int bar = 0; bar < 4; ++bar)
                        CHECK(sp->take.drums.turn[bar] == 0);
            }
    sc_song s;
    band(&s, SC_BAND_STYLE_metal, 0, 8, SC_ENGINE_FM, 0);
    CHECK(s.seats[SC_SEAT_DRUMS].feel.pattern == SC_BAND_DRUM_metal_drive + 1);
    collect(&s, SC_SEAT_DRUMS, &g_a);
    CHECK(voices_in(&g_a, SC_BAND_DV_CRASH, 0, 1) == 1 &&
          voices_in(&g_a, SC_BAND_DV_CRASH, 1, 8 * BAR) == 0);
}

/* A fill on demand: louder and no thinner from energy to energy, on the grid like any fill. */
static void test_fill_energy(void)
{
    for (int k = 0; k < sc_style_count(); ++k) {
        sc_song s;
        sc_note n[3][64];
        int count[3];
        double mean[3];
        band(&s, k, 0, 4, SC_ENGINE_FM, 1);
        for (int e = 0; e < 3; ++e) {
            count[e] = sc_band_live_fill(&s, SC_SEAT_DRUMS, 2 * BAR, 2 * BAR, 3 * BAR, true, e, RATE,
                                         n[e], 64);
            mean[e] = 0.0;
            for (int i = 0; i < count[e]; ++i) {
                mean[e] += n[e][i].velocity / (double)count[e];
                CHECK(abs(US(n[e][i].offset_frames)) <= 4000); /* no lean in a fill */
            }
        }
        CHECK(count[0] > 0 && count[0] <= count[1] && count[1] <= count[2]);
        CHECK_MSG(mean[0] < mean[2] && mean[1] < mean[2] * 1.05, "%s: %.0f %.0f %.0f", sc_style_id(k),
                  mean[0], mean[1], mean[2]);
    }
}

static void test_feels(void)
{
    int more = 0;
    for (int k = 0; k < sc_style_count(); ++k) {
        const int feels = sc_style_feel_count(k);
        CHECK(feels >= 1 && !strcmp(sc_style_feel_id(k, 0), "default"));
        CHECK(!sc_style_feel_id(k, feels) && !sc_style_feel_id(k, -1));
        for (int f = 1; f < feels; ++f) {
            sc_song a, b, c;
            ++more;
            sc_song_demo(&a);
            b = a;
            CHECK(sc_song_apply_style(&a, k, 0, 1, false) && sc_song_apply_style(&b, k, f, 1, false));
            CHECK(a.feel == 0 && b.feel == f);
            int moved = 0;
            for (int i = 0; i < SC_MAX_SEATS; ++i)
                moved += a.seats[i].feel.pattern != b.seats[i].feel.pattern;
            CHECK_MSG(moved > 0, "%s: feel %d is the default", sc_style_id(k), f);
            /* a chair filled by hand follows the song's feel */
            c = b;
            CHECK(sc_song_seat_player(&c, SC_SEAT_CHORDS, SC_SEAT_CHORDS, k, 1));
            CHECK(c.seats[SC_SEAT_CHORDS].feel.pattern == b.seats[SC_SEAT_CHORDS].feel.pattern);
            CHECK(sc_song_seat_player(&c, SC_SEAT_BASS, SC_SEAT_BASS, k, 1));
            CHECK(c.seats[SC_SEAT_BASS].feel.pattern == b.seats[SC_SEAT_BASS].feel.pattern);
        }
        sc_song s;
        sc_song_demo(&s);
        CHECK(sc_song_apply_style(&s, k, feels, 1, false) && s.feel == 0);
    }
    CHECK(more >= 4);
    CHECK(sc_style_feel_count(-1) == 0 && sc_style_feel_count(sc_style_count()) == 0);

    sc_song s;
    sc_song_demo(&s);
    CHECK(sc_song_apply_style(&s, SC_BAND_STYLE_soul, 1, 1, false));
    CHECK(!strcmp(sc_style_feel_id(SC_BAND_STYLE_soul, 1), "ballad"));
    const int drums = sc_song_find_seat(&s, SC_SEAT_DRUMS);
    CHECK(drums >= 0 && s.seats[drums].feel.pattern == SC_BAND_DRUM_soul_ballad_12_8 + 1);
    CHECK(s.swing_pct == 67);
}

int main(void)
{
    test_limits();
    test_habit_and_drift();
    test_strum();
    test_swing_agrees();
    test_lean();
    test_accents();
    test_form();
    test_turnarounds();
    test_fill_energy();
    test_feels();
    return test_finish("test_band_touch");
}
