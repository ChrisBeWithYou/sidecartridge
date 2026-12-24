/* The band through the whole engine: every comp pattern, bass figure and drum groove, every
 * style and tier. Checks that each one sounds, repeats exactly from loop to loop, renders
 * the same twice, steals no more voices than stated and drops nothing; then the dispatch
 * rules (pushes across the seam, slash bass, altered fifths, pinned top, swing, lean). */
#include "test_util.h"
#include "sc_internal.h"

#include "band_feel.h"
#include "band_tables.h"

#define RATE 48000u
#define CAP 4096
#define BAR SC_TICKS_PER_BAR_44

static sc_note g_n[CAP];

/* A seat alone in the band, chords and bass optional. */
static void solo(sc_song *s, uint8_t role, int pattern, uint8_t cap)
{
    sc_song_demo(s);
    s->swing_pct = 60;
    s->swing_grid = 8;
    for (int p = 0; p < SC_MAX_SEATS; ++p)
        s->seats[p].enabled = 0;
    int i = 0;
    while (s->seats[i].role != role)
        ++i;
    sc_seat *st = &s->seats[i];
    st->enabled = 1;
    st->muted = 0;
    st->level = role == SC_SEAT_BASS ? 0.55f : role == SC_SEAT_DRUMS ? 0.35f : 0.16f;
    st->feel.pattern = (uint8_t)pattern;
    st->voice_cap = cap;
    if (role == SC_SEAT_DRUMS)
        st->feel.loose_ms = 8;
    sc_song_compile(s);
}

static int seat_of(const sc_song *s, uint8_t role) { return sc_song_find_seat(s, role); }

typedef struct outcome { float peak, env; int stolen; } outcome;

/* Three loops: sounds, loop 2 equals loop 3, a second engine agrees, nothing dropped. */
static outcome play(const sc_song *s, const char *what)
{
    static const uint32_t blocks[2] = { 256u, 331u };
    const size_t L = (size_t)sc_song_loop_frames(s, RATE);
    outcome o = { 0.0f, 0.0f, 0 };
    float *b[2];
    for (int pass = 0; pass < 2; ++pass) {
        test_engine t = te_make(RATE, 512u);
        te_post_song(&t, s);
        te_post(&t, SC_CMD_PLAY);
        b[pass] = (float *)malloc(sizeof(float) * 2u * 3u * L);
        if (!b[pass]) exit(2);
        for (size_t done = 0; done < 3 * L;) {
            uint32_t n = blocks[pass];
            if (n > 3 * L - done) n = (uint32_t)(3 * L - done);
            sc_engine_render(t.e, b[pass] + 2 * done, n);
            done += n;
            if (t.e->lim_env > o.env) o.env = t.e->lim_env;
        }
        sc_stats st;
        sc_engine_stats(t.e, &st);
        CHECK_MSG(st.commands_dropped == 0, "%s", what);
        CHECK_MSG(t.e->queue.dropped == 0, "%s: %u events dropped", what,
                  (unsigned)t.e->queue.dropped);
        o.stolen = st.voices_stolen;
        te_free(&t);
    }
    o.peak = buf_peak(b[0], 6 * L);
    CHECK_MSG(buf_finite(b[0], 6 * L) && o.peak > 0.01f, "%s is silent", what);
    CHECK_MSG(!memcmp(b[0], b[1], sizeof(float) * 6 * L), "%s: two engines differ", what);
    size_t first = 0;
    while (first < 2 * L && b[0][2 * L + first] == b[0][4 * L + first])
        ++first;
    CHECK_MSG(first == 2 * L, "%s: loop 3 differs from loop 2 at frame %u of %u", what,
              (unsigned)(first / 2), (unsigned)L);
    free(b[0]);
    free(b[1]);
    return o;
}

/* Every pattern on its own. Patterns whose notes ring to the end of the chord may take the
 * seat's own oldest voice once the cap is full; nothing else ever steals. */
static void test_every_pattern(void)
{
    sc_song s;
    int ringing = 0;
    for (int k = 0; k < SC_BAND_COMP_COUNT; ++k) {
        const sc_band_comp_pattern *p = &sc_band_comp_patterns[k];
        if (p->flags & SC_BAND_PAT_DROP)
            continue;
        bool rings = false;
        for (int i = 0; i < p->steps * (1 + p->variants); ++i) {
            uint8_t st = sc_band_comp_steps[p->offset + i];
            rings = rings || (st && sc_band_step_artic(st) == SC_BAND_A_RING);
        }
        solo(&s, SC_SEAT_CHORDS, k + 1, 8);
        s.seats[seat_of(&s, SC_SEAT_CHORDS)].richness = (uint8_t)(k % SC_RICHNESS_LEVELS);
        outcome o = play(&s, p->id);
        /* at most one steal per voice of the cap and hit: far below one per 16th and voice */
        CHECK_MSG(o.stolen <= (rings ? 12 * 16 * 4 : 0), "%s stole %d", p->id, o.stolen);
        if (o.stolen) {
            printf("  %s: %d voices taken over in 12 bars\n", p->id, o.stolen);
            ++ringing;
        }
    }
    printf("%d comp patterns reach the voice cap\n", ringing);
    for (int k = 0; k < SC_BAND_BASS_COUNT; ++k) {
        solo(&s, SC_SEAT_BASS, k + 1, 2);
        CHECK_MSG(play(&s, sc_band_bass_figures[k].id).stolen == 0, "%s steals",
                  sc_band_bass_figures[k].id);
    }
    for (int k = 0; k < SC_BAND_DRUM_COUNT; ++k) {
        solo(&s, SC_SEAT_DRUMS, k + 1, 8);
        CHECK_MSG(play(&s, sc_band_drum_grooves[k].id).stolen == 0, "%s steals",
                  sc_band_drum_grooves[k].id);
    }
}

static void test_every_style(void)
{
    static const char *const tiers[] = { "sparse", "groove", "full" };
    CHECK(sc_style_count() == SC_BAND_STYLE_COUNT);
    printf("peak per style, whole band with drums (limiter works above 0.950):\n");
    for (int k = 0; k < sc_style_count(); ++k) {
        printf("  %-14s", sc_style_id(k));
        for (int tier = 0; tier < 3; ++tier) {
            sc_song s;
            char what[64];
            sc_song_demo(&s);
            CHECK(sc_song_apply_style(&s, k, 0, tier, false));
            s.seats[SC_SEAT_ARP].enabled = 0;
            snprintf(what, sizeof what, "%s %s", sc_style_id(k), tiers[tier]);
            outcome o = play(&s, what);
            CHECK_MSG(o.env <= 0.95f, "%s: the limiter works, level %.3f", what, (double)o.env);
            printf("  %s %.3f", tiers[tier], (double)o.peak);
        }
        printf("\n");
    }
}

static void test_style_api(void)
{
    sc_song s, before;
    sc_song_demo(&s);
    before = s;
    CHECK(!sc_song_apply_style(&s, -1, 0, 0, true) &&
          !sc_song_apply_style(&s, SC_BAND_STYLE_COUNT, 0, 0, true) &&
          !sc_song_apply_progression(&s, SC_BAND_PROG_COUNT));
    CHECK(!memcmp(&s, &before, sizeof s));
    CHECK(sc_style_id(-1) == NULL && sc_style_label(SC_BAND_STYLE_COUNT) == NULL &&
          sc_progression_id(sc_progression_count()) == NULL);

    CHECK(sc_song_apply_style(&s, SC_BAND_STYLE_jazz, 0, 1, false));
    int c = seat_of(&s, SC_SEAT_CHORDS), b = seat_of(&s, SC_SEAT_BASS);
    int d = seat_of(&s, SC_SEAT_DRUMS);
    CHECK(s.seats[c].feel.pattern == SC_BAND_COMP_charleston + 1 &&
          s.seats[b].feel.pattern == SC_BAND_BASS_walking + 1);
    CHECK(d >= 0 && s.seats[d].feel.pattern == SC_BAND_DRUM_jazz_swing + 1 &&
          !s.seats[d].print && !s.seats[d].muted && s.seats[d].level == 0.35f);
    CHECK(seat_of(&s, SC_SEAT_SECTION) < 0);
    CHECK(s.swing_pct == 60 && s.swing_grid == 8 && s.key_root == before.key_root);
    CHECK(s.seats[c].feel.timing_ms == 10 && s.seats[d].feel.timing_ms == 12);
    CHECK(s.seats[c].voice_cap == 8 && s.seats[b].voice_cap == 2 && s.seats[d].voice_cap == 8);
    /* a feel and tiers the style does not have fall back */
    CHECK(sc_song_apply_style(&s, SC_BAND_STYLE_jazz, SC_BAND_FEEL_dance, 2, true));
    CHECK(s.seats[c].feel.pattern == SC_BAND_COMP_charleston + 1 && s.seats[c].feel.busy == 84);
    CHECK(s.key_root == sc_band_styles[SC_BAND_STYLE_jazz].default_key);
    CHECK(sc_song_apply_style(&s, SC_BAND_STYLE_pop, SC_BAND_FEEL_dance, 0, false));
    CHECK(s.seats[d].feel.pattern == SC_BAND_DRUM_four_on_floor + 1);
    /* section and drums come and go with the recipe; a muted seat stays muted */
    s.seats[b].muted = 1;
    CHECK(sc_song_apply_style(&s, SC_BAND_STYLE_synthwave, 0, 1, false));
    int sec = seat_of(&s, SC_SEAT_SECTION);
    CHECK(sec >= 0 && !s.seats[sec].muted && s.seats[sec].level > 0.0f && s.seats[b].muted);
    CHECK(sc_song_apply_style(&s, SC_BAND_STYLE_tango, 0, 1, false));
    CHECK(seat_of(&s, SC_SEAT_SECTION) < 0 && seat_of(&s, SC_SEAT_DRUMS) < 0);
    /* no style is left with a comp that has no notes */
    for (int k = 0; k < sc_style_count(); ++k)
        for (int tier = 0; tier < 3; ++tier) {
            CHECK(sc_song_apply_style(&s, k, 0, tier, false));
            CHECK(s.seats[c].feel.pattern != SC_BAND_COMP_banjo_roll + 1);
        }
    /* the one lean value the drums seat keeps is right for every groove of a leaning style */
    for (int k = 0; k < SC_BAND_LEAN_COUNT; ++k) {
        const sc_band_lean *l = &sc_band_leans[k];
        for (int r = 0; r < SC_BAND_RECIPE_COUNT; ++r) {
            if (sc_band_recipes[r].style != l->style || sc_band_recipes[r].drums == SC_BAND_NONE)
                continue;
            const sc_band_drum_groove *g = &sc_band_drum_grooves[sc_band_recipes[r].drums];
            bool snare = false, stick = false;
            for (int i = 0; i < g->lane_count; ++i) {
                snare = snare || sc_band_drum_lanes[g->lane_offset + i].voice == SC_BAND_DV_SNARE;
                stick = stick || sc_band_drum_lanes[g->lane_offset + i].voice == SC_BAND_DV_XSTICK;
            }
            CHECK(!(snare && stick) || l->snare_us == l->xstick_us);
        }
    }

    for (int p = 0; p < sc_progression_count(); ++p) {
        CHECK(sc_song_apply_progression(&s, p));
        CHECK(s.chord_count == sc_band_progressions[p].count &&
              s.key_mode == sc_band_progressions[p].mode &&
              s.frames_sig == sc__song_frames_sig(&s));
    }
}

/* ---- Dispatch rules, on the notes ---------------------------------------------- */

static int loop_notes(const sc_song *s, int seat, sc_band_plan *plan, sc_note *out)
{
    int n = 0;
    sc_band_plan_build(plan, s);
    for (int64_t t = 0; t < plan->tl.total_ticks; t += SC_TICKS_PER_16)
        n += sc_band_seat_notes(plan, s, seat, t, t + SC_TICKS_PER_16, RATE, out + n, CAP - n);
    CHECK(n < CAP);
    return n;
}

static const sc_note *first_in(const sc_note *n, int count, int64_t from, int64_t to)
{
    for (int i = 0; i < count; ++i)
        if (n[i].tick >= from && n[i].tick < to)
            return &n[i];
    return NULL;
}

static void slot(sc_chord *c, uint8_t degree, int triad, int seventh, uint8_t bass_iv)
{
    sc_slot f;
    memset(&f, 0, sizeof f);
    f.degree = degree;
    f.triad_explicit = triad >= 0;
    f.triad = (uint8_t)(triad >= 0 ? triad : 0);
    f.seventh = (uint8_t)seventh;
    f.bass_iv = bass_iv;
    sc_slot_pack(c->h, &f);
}

static sc_band_plan g_plan;

static void test_bass_rules(void)
{
    sc_song s;
    solo(&s, SC_SEAT_BASS, SC_BAND_BASS_root_pump + 1, 2);
    s.swing_pct = 50;
    int b = seat_of(&s, SC_SEAT_BASS);
    slot(&s.chords[0], 0, -1, 0, 4);                 /* over its third: a chord tone */
    slot(&s.chords[1], 0, -1, 0, 2);                 /* over a note outside the chord */
    s.chords[1].push = SC_PUSH_8TH;
    sc_song_compile(&s);
    int n = loop_notes(&s, b, &g_plan, g_n), strikes = 0;
    for (int i = 0; i < n; ++i) {
        int pc = g_n[i].pitch % 12;
        if (g_n[i].tick < BAR - 480)
            CHECK(pc == (g_n[i].tick == 0 ? 4 : 0));
        else if (g_n[i].tick < 2 * BAR)
            CHECK_MSG(pc == 2, "tick %d pitch %d", (int)g_n[i].tick, g_n[i].pitch);
        strikes += g_n[i].tick >= BAR - 480 && g_n[i].tick < BAR;
        CHECK(g_n[i].pitch >= 28 && g_n[i].pitch <= 50);
    }
    CHECK(strikes == 1);

    /* a slash bass on a first chord that is pushed across the seam */
    s.chords[0].push = SC_PUSH_8TH;
    sc_song_compile(&s);
    n = loop_notes(&s, b, &g_plan, g_n);
    CHECK(first_in(g_n, n, 0, 240) == NULL && g_n[0].pitch % 12 == 0);
    CHECK(g_n[n - 1].tick == 4 * BAR - 480 && g_n[n - 1].pitch % 12 == 4);

    /* a figure's fifth follows the chord: diminished and augmented */
    solo(&s, SC_SEAT_BASS, SC_BAND_BASS_two_feel + 1, 2);
    slot(&s.chords[0], 0, SC_TRIAD_DIM, 0, 0);
    slot(&s.chords[1], 0, SC_TRIAD_AUG, 0, 0);
    slot(&s.chords[2], 0, SC_TRIAD_MAJ, 0, 0);
    sc_song_compile(&s);
    n = loop_notes(&s, b, &g_plan, g_n);
    static const int want[3] = { 6, 8, 7 };
    for (int i = 0; i < 3; ++i) {
        const sc_note *f = first_in(g_n, n, i * BAR + 1920, i * BAR + 2160);
        CHECK(f && f->pitch % 12 == want[i]);
    }

    /* capacity: two lines, further bass seats share the first */
    for (int p = 4; p < 7; ++p) {
        s.seats[p] = s.seats[b];
        s.seats[p].feel.pattern = (uint8_t)(p + 1);
        s.seats[p].take_seed += (uint32_t)p;
    }
    sc_band_plan_build(&g_plan, &s);
    CHECK(g_plan.bass_count == 2 && g_plan.seat[b].index == 0 && g_plan.seat[4].index == 1 &&
          g_plan.seat[5].index == 0 && g_plan.seat[6].index == 0);
}

/* Pinned tops, richness and the never-rules on sus chords, for every template. */
static void test_chord_rules(void)
{
    sc_song s;
    for (int voicing = 0; voicing <= SC_BAND_VT_COUNT + 2; ++voicing)
        for (int bass = 0; bass < 2; ++bass)
            for (int rich = 0; rich < SC_RICHNESS_LEVELS; ++rich)
                for (int pin = -1; pin < 4; ++pin)
                    for (int oct = 3; oct <= 6; ++oct) {
                        solo(&s, SC_SEAT_CHORDS, SC_BAND_COMP_vamp_half + 1, 8);
                        int c = seat_of(&s, SC_SEAT_CHORDS);
                        s.seats[c].richness = (uint8_t)rich;
                        s.seats[c].feel.voicing = (uint8_t)voicing;
                        s.seats[SC_SEAT_BASS].enabled = (uint8_t)bass;
                        s.chord_count = 7;
                        for (int i = 0; i < 7; ++i) {
                            s.chords[i] = s.chords[0];
                            slot(&s.chords[i], (uint8_t)i, i == 1 ? SC_TRIAD_SUS4 : -1,
                                 i % 3 == 2 ? SC_SEV_B7 : 0, i == 5 ? 7 : 0);
                            s.chords[i].top_tone = (int8_t)pin;
                            s.chords[i].top_octave = (int8_t)oct;
                        }
                        sc_song_compile(&s);
                        sc_band_plan_build(&g_plan, &s);
                        for (int i = 0; i < 7; ++i) {
                            const sc_harmony_frame *f = &s.frames[i];
                            const sc_band_voicing *v = &g_plan.seat[c].voicing[i];
                            unsigned ok = f->stated_mask | f->add_mask[rich] | 1u;
                            CHECK(v->count >= 2 && v->count <= SC_MAX_CHORD_NOTES);
                            bool root = false;
                            for (int k = 0; k < v->count; ++k) {
                                int iv = (v->midi[k] + 12 - f->root_pc) % 12;
                                CHECK_MSG(ok & (1u << iv), "voicing %d richness %d: interval %d",
                                          voicing, rich, iv);
                                CHECK(k == 0 || v->midi[k] > v->midi[k - 1]);
                                root = root || iv == 0;
                            }
                            if (i == 5 && voicing == 0)
                                CHECK(root); /* over a slash bass the chords keep the root */
                            if (pin < 0 || pin >= f->tone_count)
                                continue;
                            int top = v->midi[v->count - 1];
                            CHECK_MSG(top % 12 == (f->root_pc + f->tone_iv[pin]) % 12,
                                      "voicing %d chord %d pin %d: top %d", voicing, i, pin, top);
                            if (oct >= 4 && oct <= 5)
                                CHECK(top / 12 - 1 == oct);
                        }
                    }
}

static void test_feel_rules(void)
{
    sc_song s;
    solo(&s, SC_SEAT_CHORDS, SC_BAND_COMP_reggae_skank + 1, 8); /* the four off-beat 8ths */
    int c = seat_of(&s, SC_SEAT_CHORDS);
    s.swing_pct = 67;
    s.swing_grid = 8;
    s.seats[c].feel.timing_ms = 10;
    s.seats[c].feel.length_pct = 100;
    int n = loop_notes(&s, c, &g_plan, g_n);
    CHECK(n > 0);
    for (int i = 0; i < n; ++i)
        CHECK(g_n[i].tick % 960 == 643 && g_n[i].offset_frames == 480 && g_n[i].seat == c);
    /* a pattern flagged as even stays put */
    s.seats[c].feel.pattern = SC_BAND_COMP_synth_arp_16 + 1;
    n = loop_notes(&s, c, &g_plan, g_n);
    for (int i = 0; i < n; ++i)
        CHECK(g_n[i].tick % 240 == 0);
    /* rushing never moves the first beat of the loop */
    s.seats[c].feel.timing_ms = -10;
    s.seats[c].feel.pattern = SC_BAND_COMP_vamp_half + 1;
    n = loop_notes(&s, c, &g_plan, g_n);
    for (int i = 0; i < n; ++i)
        CHECK(g_n[i].offset_frames == (g_n[i].tick == 0 ? 0 : -480));
    /* the tier scales velocity; full scale is the strong accent of the placeholder */
    s.seats[c].feel.busy = 50;
    n = loop_notes(&s, c, &g_plan, g_n);
    CHECK(n > 0 && g_n[0].velocity == 56000);
    s.seats[c].feel.busy = 10;
    loop_notes(&s, c, &g_plan, g_n);
    CHECK(g_n[0].velocity >= 47598 && g_n[0].velocity <= 47600);

    /* swing leaves triplet grooves alone and moves the others */
    static const struct { uint8_t groove; bool moves; } dr[] = {
        { SC_BAND_DRUM_jazz_swing, false }, { SC_BAND_DRUM_straight_8th_rock, true } };
    for (int k = 0; k < 2; ++k) {
        solo(&s, SC_SEAT_DRUMS, dr[k].groove + 1, 8);
        s.swing_pct = 60;
        s.swing_grid = 8;
        bool off_grid = false;
        n = loop_notes(&s, seat_of(&s, SC_SEAT_DRUMS), &g_plan, g_n);
        for (int i = 0; i < n; ++i)
            off_grid = off_grid || g_n[i].tick % 80 != 0;
        CHECK(n > 0 && off_grid == dr[k].moves);
    }

    /* out-of-range patterns fall back to the placeholder; other roles always use it */
    solo(&s, SC_SEAT_CHORDS, SC_BAND_COMP_COUNT + 1, 0);
    s.seats[SC_SEAT_BASS].enabled = 1;
    s.seats[SC_SEAT_BASS].feel.pattern = 255;
    s.seats[SC_SEAT_ARP].enabled = 1;
    s.seats[SC_SEAT_ARP].feel.pattern = 3;
    sc_band_plan_build(&g_plan, &s);
    for (int p = 0; p < SC_MAX_SEATS; ++p)
        CHECK(g_plan.seat[p].play == SC_BAND_PLAY_PLACEHOLDER);
}

/* The pad: one held chord per window, clear of the comp, with and without a chords seat. */
static void test_pad(void)
{
    for (int with = 0; with < 3; ++with) {
        sc_song s;
        solo(&s, SC_SEAT_SECTION, 1, 4);
        int p = seat_of(&s, SC_SEAT_SECTION);
        s.seats[SC_SEAT_CHORDS].enabled = with > 0;
        s.seats[SC_SEAT_CHORDS].feel.pattern = with == 2 ? SC_BAND_COMP_pop_push + 1 : 0;
        s.chords[2].push = SC_PUSH_8TH;
        sc_song_compile(&s);
        s.seats[p].feel.length_pct = 100;
        s.swing_pct = 50;
        int n = loop_notes(&s, p, &g_plan, g_n);
        static const int32_t start[4] = { 0, BAR, 2 * BAR - 480, 3 * BAR };
        for (int i = 0; i < 4; ++i) {
            const sc_note *f = first_in(g_n, n, start[i], start[i] + 1);
            CHECK(f && f->length_ticks == (i < 3 ? start[i + 1] : 4 * BAR) - start[i]);
        }
        play(&s, "pad");
    }
}

/* A chord change on a seat near its cap: the fading voices of the old chord must not be
 * taken over, or the oscillator phase they pass on makes every pass a little different. */
static void test_cap_and_loops(void)
{
    for (int cap = 1; cap <= 4; ++cap)
        for (int chords = 2; chords <= 5; ++chords) {
            sc_song s;
            char what[48];
            solo(&s, SC_SEAT_SECTION, 1, (uint8_t)cap);
            s.tempo_bpm = 217.3f;
            s.chord_count = (uint8_t)chords;
            for (int i = 0; i < chords; ++i) {
                s.chords[i] = s.chords[0];
                slot(&s.chords[i], (uint8_t)(i * 3 % 7), -1, SC_SEV_B7, 0);
                s.chords[i].length_16ths = 3;
            }
            sc_song_compile(&s);
            s.seats[seat_of(&s, SC_SEAT_SECTION)].feel.length_pct = 100;
            snprintf(what, sizeof what, "pad, cap %d, %d chords", cap, chords);
            outcome o = play(&s, what);
            CHECK_MSG(cap < 3 || o.stolen == 0, "%s stole %d", what, o.stolen);
        }
}

/* A push on chord 0 sounds at the end of the loop: not on the first pass, and nothing is
 * struck again on the downbeat. */
static void test_seam_push(void)
{
    static const uint8_t roles[3] = { SC_SEAT_CHORDS, SC_SEAT_BASS, SC_SEAT_SECTION };
    static const int pats[3] = { SC_BAND_COMP_vamp_half + 1, SC_BAND_BASS_two_feel + 1, 1 };
    for (int k = 0; k < 3; ++k) {
        sc_song s;
        solo(&s, roles[k], pats[k], 8);
        int p = seat_of(&s, roles[k]);
        s.tempo_bpm = 120.0f; /* a tick is 25 frames */
        s.swing_pct = 50;
        s.seats[p].patch.character = SC_CHAR_CLEAN;
        s.chords[0].push = SC_PUSH_8TH;
        sc_song_compile(&s);
        int n = loop_notes(&s, p, &g_plan, g_n);
        CHECK(first_in(g_n, n, 0, 240) == NULL);
        CHECK(first_in(g_n, n, 4 * BAR - 480, 4 * BAR - 479) != NULL);

        test_engine t = te_make(RATE, 256u);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        size_t L = (size_t)sc_song_loop_frames(&s, RATE), seam = L - 480 * 25;
        float *b = te_render(&t, 3 * L, 256);
        CHECK(buf_peak(b, 2 * 1000) == 0.0f);                  /* first pass: nothing yet */
        CHECK(buf_peak(b + 2 * (seam + 2000), 2 * 1000) > 0.0f);
        CHECK(buf_peak(b + 2 * (L + 200), 2 * 1000) > 0.0f);   /* held across the seam */
        CHECK(!memcmp(b + 2 * L, b + 4 * L, sizeof(float) * 2 * L));
        free(b);
        te_free(&t);
    }
    /* nothing sounds: silence, and the engine keeps running */
    sc_song s;
    sc_song_demo(&s);
    sc_song_apply_style(&s, SC_BAND_STYLE_funk, 0, 1, false);
    for (int i = 0; i < s.chord_count; ++i)
        s.chords[i].length_16ths = 0;
    sc_song_compile(&s);
    test_engine t = te_make(RATE, 256u);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    float *b = te_render(&t, 3 * RATE, 256);
    CHECK(buf_peak(b, 6 * RATE) == 0.0f);
    free(b);
    te_free(&t);
}

int main(void)
{
    test_style_api();
    test_bass_rules();
    test_chord_rules();
    test_feel_rules();
    test_pad();
    test_seam_push();
    test_cap_and_loops();
    test_every_pattern();
    test_every_style();
    return test_finish("test_band_play");
}
