/* The band through the whole engine: every comp pattern, bass figure and drum groove, every
 * style and tier. Checks that each one sounds, repeats exactly from loop to loop, renders
 * the same twice, steals no more voices than stated and drops nothing; then the dispatch
 * rules (pushes across the seam, slash bass, altered fifths, pinned top, swing, lean). */
#include "test_util.h"
#include "pedal_rule.h"
#include "sc_internal.h"

#include "band_feel.h"
#include "band_plan.h"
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
    printf("peak per style, whole band with drums, ahead of the output gain:\n");
    FOR_PLAYED_STYLES(k, 2) {
        printf("  %-14s", sc_style_id(k));
        for (int tier = 0; tier < 3; ++tier) {
            sc_song s;
            char what[64];
            sc_song_demo(&s);
            CHECK(sc_song_apply_style(&s, k, 0, tier, false));
            s.seats[SC_SEAT_ARP].enabled = s.seats[SC_SEAT_ARP].feel.pattern > 0;
            snprintf(what, sizeof what, "%s %s", sc_style_id(k), tiers[tier]);
            outcome o = play(&s, what);
            const float level = o.env / SC_OUTPUT_GAIN;
            CHECK_MSG(o.peak <= 0.95f, "%s goes past the ceiling, %.3f", what, (double)o.peak);
            CHECK_MSG(level < 0.7079f, "%s peaks at %.3f, above -3 dBFS", what, (double)level);
            printf("  %s %.3f", tiers[tier], (double)level);
        }
        printf("\n");
    }
}

/* RMS of one seat over two loops, the others silent. The bass is turned down rather than
 * muted, because the chords voice differently without one. */
static float solo_rms(const sc_song *band, int seat)
{
    sc_song s = *band;
    for (int p = 0; p < SC_MAX_SEATS; ++p)
        if (p != seat)
            s.seats[p].level = s.seats[p].role == SC_SEAT_BASS ? 1e-9f : 0.0f;
    const size_t n = 2 * (size_t)sc_song_loop_frames(&s, RATE);
    test_engine t = te_make(RATE, 512u);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    float *b = te_render(&t, n, 512);
    double sum = 0.0;
    for (size_t i = 0; i < n; ++i) { /* of the mono mix: one channel alone has the seat's place in it */
        const double m = 0.5 * ((double)b[2 * i] + (double)b[2 * i + 1]);
        sum += m * m;
    }
    free(b);
    te_free(&t);
    return (float)sqrt(sum / (double)n);
}

/* The loudness tables behind the starting levels. Bass 3 dB over the chords and section
 * 5.7 dB under them, with room for what a progression, a tier and the form of the loop change. */
static void test_balance(void)
{
    FOR_PLAYED_STYLES(k, 3) {
        sc_song s;
        sc_song_demo(&s);
        CHECK(sc_song_apply_style(&s, k, 0, 1, false));
        s.seats[SC_SEAT_ARP].enabled = s.seats[SC_SEAT_ARP].feel.pattern > 0;
        float chords = solo_rms(&s, seat_of(&s, SC_SEAT_CHORDS));
        float bass = solo_rms(&s, seat_of(&s, SC_SEAT_BASS)) / chords;
        CHECK_MSG(bass > 1.20f && bass < 1.65f, "%s: bass at %.2f of the chords", sc_style_id(k),
                  (double)bass);
        int sec = seat_of(&s, SC_SEAT_SECTION);
        if (sec >= 0) {
            /* its level is set for a pad that stands still: a pump or a swell of its own goes under it.
             * One with a drone has a note more and holds, and on the plain voices here it is the louder part. */
            const bool drone = s.seats[sec].feel.pattern > 1;
            s.seats[sec].pump = 0;
            s.seats[sec].swell_from = s.seats[sec].swell_to = 0;
            float r = solo_rms(&s, sec) / chords;
            CHECK_MSG(r > 0.45f && r < (drone ? 1.45f : 0.70f), "%s: section at %.2f of the chords",
                      sc_style_id(k), (double)r);
        }
    }
    /* levels and Shape follow the style, whatever the seats had */
    sc_song s;
    sc_song_demo(&s);
    CHECK(sc_song_apply_style(&s, SC_BAND_STYLE_reggae, 0, 1, false));
    CHECK(s.seats[SC_SEAT_CHORDS].patch.macros[SC_MACRO_SHAPE] == 0.8f);
    float stabs = s.seats[SC_SEAT_CHORDS].level;
    CHECK(sc_song_apply_style(&s, SC_BAND_STYLE_pop, 0, 0, false));
    CHECK(s.seats[SC_SEAT_CHORDS].patch.macros[SC_MACRO_SHAPE] == 0.25f);
    CHECK(s.seats[SC_SEAT_CHORDS].level < stabs);
}

/* A second part gets its level from the same table as the chords (band_players.c). This is what that
 * rests on: up where he plays, with fewer notes and the arp's own voice, a pattern has about the same
 * share of the chords' loudness whichever it is, and SECOND_SOUND makes up for it. */
static void test_second_level(void)
{
    double sum = 0.0, lo = 9.0, hi = 0.0;
    int n = 0;
    for (int k = 0; k < sc_style_count(); ++k) {
        sc_song s;
        sc_song_demo(&s);
        CHECK(sc_song_apply_style(&s, k, 0, 1, false));
        const int c = seat_of(&s, SC_SEAT_CHORDS);
        sc_seat *a = &s.seats[SC_SEAT_ARP];
        if (sc_band_comp_patterns[s.seats[c].feel.pattern - 1].flags & SC_BAND_PAT_RETARGET)
            continue;
        s.seats[c].pump = s.seats[c].swell_from = s.seats[c].swell_to = 0; /* the arp has neither here */
        a->pump = a->swell_from = a->swell_to = 0;
        a->enabled = 1;
        a->muted = 0;
        a->feel = s.seats[c].feel;
        a->level = s.seats[c].level;
        a->patch.macros[SC_MACRO_SHAPE] = s.seats[c].patch.macros[SC_MACRO_SHAPE];
        const double r = (double)solo_rms(&s, SC_SEAT_ARP) / (double)solo_rms(&s, c);
        CHECK_MSG(r * 1.3 > 0.8 && r * 1.3 < 1.25, "%s: a second part at %.2f of the chords", sc_style_id(k), r);
        sum += r; ++n;
        lo = r < lo ? r : lo;
        hi = r > hi ? r : hi;
    }
    printf("a second part on the chords' pattern and level: %.2f of them, %.2f to %.2f\n", sum / n, lo, hi);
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
    CHECK(s.swing_pct == 67 && s.swing_grid == 8 && s.key_root == before.key_root);
    CHECK(s.seats[c].feel.timing_ms == 10 && s.seats[d].feel.timing_ms == 12);
    CHECK(s.seats[c].voice_cap == 8 && s.seats[b].voice_cap == 2 && s.seats[d].voice_cap == 8);
    /* a feel and tiers the style does not have fall back */
    CHECK(sc_song_apply_style(&s, SC_BAND_STYLE_jazz, 9, 2, true));
    CHECK(s.seats[c].feel.pattern == SC_BAND_COMP_charleston + 1 && s.seats[c].feel.busy == 84);
    CHECK(s.key_root == sc_band_styles[SC_BAND_STYLE_jazz].default_key);
    CHECK(sc_song_apply_style(&s, SC_BAND_STYLE_pop, 1, 0, false));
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
            if (sc_band_recipes[r].style != l->style || sc_band_recipes[r].drums == SC_BAND_NONE ||
                sc_band_recipes[r].feel != SC_BAND_FEEL_default)
                continue;
            const sc_band_drum_groove *g = &sc_band_drum_grooves[sc_band_recipes[r].drums];
            bool snare = false, stick = false;
            for (int i = g->lane_offset; i < g->lane_offset + g->lane_count; ++i) {
                if (!sc_band_drum_lane_plays(i, SC_BAND_TIER_GROOVE))
                    continue;
                snare = snare || sc_band_drum_lanes[i].voice == SC_BAND_DV_SNARE;
                stick = stick || sc_band_drum_lanes[i].voice == SC_BAND_DV_XSTICK;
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

/* Default fullness per style, found by id so a reordered or grown style table shows up. */
static void test_style_richness(void)
{
    static const char *const bare[] = { "rock", "metal", "djent", "punk", "surf", "classical",
                                        "bluegrass", "norteno", "ragtime", "folk", "tango" };
    static const char *const full[] = { "jazz", "manouche_jazz", "western_swing", "latin",
                                        "funk", "soul", "gospel", "city-pop" };
    int found = 0;
    for (int k = 0; k <= SC_BAND_STYLE_synthwave; ++k) { /* the later ones say theirs in one generated line */
        int want = 1;
        for (size_t i = 0; i < sizeof bare / sizeof bare[0]; ++i)
            if (!strcmp(sc_style_id(k), bare[i])) { want = 0; ++found; }
        for (size_t i = 0; i < sizeof full / sizeof full[0]; ++i)
            if (!strcmp(sc_style_id(k), full[i])) { want = 2; ++found; }
        for (int tier = 0; tier < 3; ++tier) {
            sc_song s;
            sc_song_demo(&s);
            for (int p = 0; p < SC_MAX_SEATS; ++p)
                s.seats[p].richness = 4; /* whatever was there gives way */
            s.seats[SC_SEAT_ARP].richness = SC_RICHNESS_FOLLOW;
            CHECK(sc_song_apply_style(&s, k, 0, tier, false));
            for (int p = 0; p < SC_MAX_SEATS; ++p)
                CHECK_MSG(sc_seat_richness(&s, p) == want, "%s seat %d: richness %d, want %d",
                          sc_style_id(k), p, sc_seat_richness(&s, p), want);
            CHECK(s.seats[SC_SEAT_ARP].richness == SC_RICHNESS_FOLLOW);
            /* a level set afterwards wins */
            s.seats[SC_SEAT_CHORDS].richness = 3;
            sc_song_compile(&s);
            CHECK(sc_seat_richness(&s, SC_SEAT_CHORDS) == 3);
        }
    }
    CHECK(found == (int)(sizeof bare / sizeof bare[0] + sizeof full / sizeof full[0]));
}

/* The default is heard: on plain triads a pop band adds a ninth, a soul band a seventh and
 * a rock band nothing. */
static void test_richness_sounds(void)
{
    static const struct { int style; uint16_t added; } T[] = {
        { SC_BAND_STYLE_rock, 0 }, { SC_BAND_STYLE_pop, 1u << 2 }, { SC_BAND_STYLE_soul, 1u << 11 }
    };
    for (size_t k = 0; k < sizeof T / sizeof T[0]; ++k) {
        sc_song s;
        sc_song_demo(&s);
        for (int i = 0; i < s.chord_count; ++i) {
            memset(s.chords[i].h, 0, sizeof s.chords[i].h); /* C in C major */
            s.chords[i].push = SC_PUSH_NONE;
            s.chords[i].top_tone = -1;
        }
        s.key_root = 0;
        s.key_mode = SC_MODE_MAJOR;
        CHECK(sc_song_apply_style(&s, T[k].style, 0, 1, false));
        sc_song_compile(&s);
        int n = loop_notes(&s, seat_of(&s, SC_SEAT_CHORDS), &g_plan, g_n);
        uint16_t heard = 0;
        for (int i = 0; i < n; ++i)
            heard = (uint16_t)(heard | 1u << (g_n[i].pitch % 12));
        heard = (uint16_t)(heard & ~((1u << 0) | (1u << 4) | (1u << 7)));
        CHECK_MSG(n > 0 && heard == T[k].added, "%s adds %03X, want %03X",
                  sc_style_id(T[k].style), heard, T[k].added);
    }
}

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
    static const uint8_t triad[3] = { SC_TRIAD_DIM, SC_TRIAD_AUG, SC_TRIAD_MAJ };
    static const int want[3] = { 6, 8, 7 };
    for (int i = 0; i < 3; ++i) { /* in the first bar, which is as written */
        slot(&s.chords[0], 0, triad[i], 0, 0);
        sc_song_compile(&s);
        n = loop_notes(&s, b, &g_plan, g_n);
        const sc_note *f = first_in(g_n, n, 1920, 2160);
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

/* ---- Bass notes against the chord --------------------------------------------------- */

static bool in_scale(const sc_harmony_frame *f, int iv)
{
    for (int k = 0; k < 7; ++k)
        if (f->scale_iv[k] == iv)
            return true;
    return (f->stated_mask >> iv) & 1;
}

static bool is_strong(const sc_band_timeline *tl, int32_t tick)
{
    return tick % (2 * SC_PPQ) == 0 || tick == tl->win[sc_band_window_at(tl, tick)].start;
}

/* One interval on one chord. */
static void test_fit_interval(void)
{
    static const struct { uint8_t degree; int triad, seventh, iv, weak, strong; } c[] = {
        /* I in a major key: the figure's minor third and flat seventh become its own */
        { 0, SC_TRIAD_MAJ, 0, 3, 4, 4 }, { 0, SC_TRIAD_MAJ, 0, 10, 11, 11 },
        { 0, SC_TRIAD_MAJ, 0, 9, 9, 9 }, { 0, SC_TRIAD_MAJ, 0, 5, 5, 4 }, /* avoid note */
        { 0, SC_TRIAD_MAJ, 0, 2, 2, 2 }, { 0, SC_TRIAD_MAJ, 0, 12, 12, 12 },
        { 0, SC_TRIAD_MAJ, 0, 0, 0, 0 },
        /* V7 and ii7: nothing to do */
        { 4, SC_TRIAD_MAJ, SC_SEV_B7, 4, 4, 4 }, { 4, SC_TRIAD_MAJ, SC_SEV_B7, 9, 9, 9 },
        { 4, SC_TRIAD_MAJ, SC_SEV_B7, 10, 10, 10 }, { 1, SC_TRIAD_MIN, SC_SEV_B7, 3, 3, 3 },
        { 1, SC_TRIAD_MIN, SC_SEV_B7, 9, 9, 9 }, { 1, SC_TRIAD_MIN, SC_SEV_B7, 10, 10, 10 },
        /* iii: flat sixth, which is an avoid note */
        { 2, SC_TRIAD_MIN, 0, 9, 8, 7 }, { 2, SC_TRIAD_MIN, 0, 4, 3, 3 },
        { 2, SC_TRIAD_MIN, 0, 2, 3, 3 },
        /* IV is lydian: the fourth goes to the third, not to the tritone */
        { 3, SC_TRIAD_MAJ, 0, 5, 4, 4 },
        /* vii: flat fifth */
        { 6, SC_TRIAD_DIM, SC_SEV_B7, 7, 6, 6 }, { 6, SC_TRIAD_DIM, SC_SEV_B7, 9, 8, 8 },
        /* no third: the sus fourth, or the fifth */
        { 4, SC_TRIAD_SUS4, 0, 3, 5, 5 }, { 0, SC_TRIAD_SUS2, 0, 3, 7, 7 },
        /* power chords: root, fifth, octave */
        { 0, SC_TRIAD_POWER, 0, 3, 7, 7 }, { 0, SC_TRIAD_POWER, 0, 9, 7, 7 },
        { 0, SC_TRIAD_POWER, 0, 10, 12, 12 }, { 0, SC_TRIAD_POWER, 0, 2, 0, 0 },
        { 0, SC_TRIAD_AUG, 0, 7, 8, 8 }, { 0, SC_TRIAD_AUG, 0, 3, 4, 4 },
        { 0, SC_TRIAD_MIN, SC_SEV_MAJ7, 10, 11, 11 }, { 6, SC_TRIAD_DIM, SC_SEV_DIM7, 10, 9, 9 },
        { 0, SC_TRIAD_MAJ, SC_SEV_SIX, 8, 9, 9 },
    };
    for (size_t i = 0; i < sizeof c / sizeof c[0]; ++i) {
        sc_chord ch;
        sc_harmony_frame f;
        memset(&ch, 0, sizeof ch);
        slot(&ch, c[i].degree, c[i].triad, c[i].seventh, 0);
        ch.top_tone = -1;
        sc_harmony_compile_one(0, SC_MODE_MAJOR, &ch, NULL, &f);
        int w = sc_band_fit_interval(&f, c[i].iv, false), s = sc_band_fit_interval(&f, c[i].iv, true);
        CHECK_MSG(w == c[i].weak && s == c[i].strong,
                  "degree %d triad %d seventh %d: %d becomes %d weak, %d strong", c[i].degree,
                  c[i].triad, c[i].seventh, c[i].iv, w, s);
    }
    /* an altered fifth left out of the chord: the root, never the perfect fifth */
    sc_chord ch;
    sc_harmony_frame f;
    memset(&ch, 0, sizeof ch);
    slot(&ch, 6, SC_TRIAD_DIM, 0, 0);
    ch.h[2] |= SC_TEN_OMIT5;
    ch.top_tone = -1;
    sc_harmony_compile_one(0, SC_MODE_MAJOR, &ch, NULL, &f);
    CHECK(sc_band_fit_interval(&f, 7, false) == 0);
}

/* Every figure over every progression in every key. In the bars a figure plays as written
 * (sc_band_form) and in a generated line the rhythm stays the generator's; the notes of the fixed figures stay in the chord scale and come through unchanged where they
 * already fit; nothing is under the floor, and a line passes the top of the register only
 * where an octave down would go under the floor. */
static void test_bass_notes(void)
{
    static sc_band_bass_plan raw;
    long walk = 0, walk_high = 0;
    for (int g = 0; g < SC_BAND_BASS_COUNT; ++g) {
        const int gen = sc_band_bass_figures[g].generator;
        bool ties = false;
        for (int i = 0; i < sc_band_bass_figures[g].steps; ++i)
            ties |= (sc_band_bass_steps[sc_band_bass_figures[g].offset + i].flags & SC_BAND_B_TIE) != 0;
        long out = 0, moved_fitting = 0, rhythm = 0, range = 0, wide = 0;
        for (int p = 0; p < SC_BAND_PROG_COUNT; ++p)
            for (int key = 0; key < 12; ++key) {
                sc_song s;
                solo(&s, SC_SEAT_BASS, g + 1, 2);
                s.key_root = (uint8_t)key;
                sc_song_apply_progression(&s, p);
                int b = seat_of(&s, SC_SEAT_BASS);
                sc_band_plan_build(&g_plan, &s);
                const sc_band_bass_plan *line = &g_plan.bass[g_plan.seat[b].index];
                sc_band_bass_plan_build(&raw, &g_plan.tl, s.frames, (uint8_t)g,
                                        s.seats[b].take_seed);
                const int bars = (int)(g_plan.tl.total_ticks / BAR);
                #define PLAIN(tick) (gen != SC_BAND_GEN_PATTERN || \
                                     sc_band_form((int)((tick) / BAR), bars) == SC_BAND_FORM_A)
                int raw_plain = 0, plain = 0;
                for (int i = 0; i < raw.count; ++i) {
                    const sc_band_bass_note *on = sounding(line, raw.note[i].tick);
                    if (ties && on && on->tick < raw.note[i].tick && (on->hold & raw.note[i].hold & SC_BAND_B_TIE))
                        continue; /* not struck again: the note before rings on */
                    raw_plain += PLAIN(raw.note[i].tick);
                }
                for (int i = 0, j = 0; i < line->count; ++i) {
                    const sc_band_bass_note *n = &line->note[i];
                    while (j < raw.count && raw.note[j].tick < n->tick)
                        ++j;
                    if (!PLAIN(n->tick)) { /* a move: only the rules for its notes */
                        const sc_harmony_frame *mf =
                            &s.frames[g_plan.tl.win[sc_band_window_at(&g_plan.tl, n->tick)].slot];
                        out += (n->hold & SC_BAND_B_PEDAL) ? !pedal_rule(&s, mf, n, false)
                                                           : !in_scale(mf, (n->pitch + 120 - mf->root_pc) % 12);
                        range += n->pitch < 28 || n->pitch > 51;
                        continue;
                    }
                    ++plain;
                    if (j >= raw.count) {
                        ++rhythm;
                        continue;
                    }
                    const sc_band_bass_note *r = &raw.note[j];
                    const sc_harmony_frame *f =
                        &s.frames[g_plan.tl.win[sc_band_window_at(&g_plan.tl, n->tick)].slot];
                    int iv = (n->pitch + 120 - f->root_pc) % 12;
                    int was = (r->pitch + 120 - f->root_pc) % 12;
                    const bool held = ((n->joins & 2) || (n->hold & SC_BAND_B_TIE)) &&
                                      n->length > r->length; /* up to a glide, or tied on */
                    rhythm += n->tick != r->tick || (n->length != r->length && !held) || n->tier != r->tier;
                    range += n->pitch < 28 || n->pitch > 51;
                    if (gen == SC_BAND_GEN_WALKING) {
                        int prev = line->note[(i + line->count - 1) % line->count].pitch;
                        int raw_prev = raw.note[(j + raw.count - 1) % raw.count].pitch;
                        wide += abs(n->pitch - prev) > 12 && abs(r->pitch - raw_prev) <= 12;
                        ++walk;
                        walk_high += n->pitch > 43;
                    }
                    if (gen != SC_BAND_GEN_PATTERN)
                        continue;
                    if (n->hold & SC_BAND_B_PEDAL) {
                        out += !pedal_rule(&s, f, n, true);
                        continue;
                    }
                    out += !in_scale(f, iv);
                    if ((f->stated_mask >> was) & 1) /* these chords state no tensions */
                        moved_fitting += n->pitch != r->pitch;
                }
                #undef PLAIN
                rhythm += plain != raw_plain;
            }
        CHECK_MSG(!out && !moved_fitting && !rhythm && !range && !wide,
                  "%s: %ld out of scale, %ld moved, %ld rhythm, %ld range, %ld leaps",
                  sc_band_bass_figures[g].id, out, moved_fitting, rhythm, range, wide);
    }
    printf("walking bass above 43: %ld of %ld notes\n", walk_high, walk);
    CHECK(walk_high * 50 < walk);
}

/* B4 to B7 and V4 on the chords the progressions do not have. */
static void test_bass_chord_types(void)
{
    static const int8_t type[][2] = {
        { SC_TRIAD_POWER, 0 }, { SC_TRIAD_AUG, 0 }, { SC_TRIAD_AUG, SC_SEV_MAJ7 },
        { SC_TRIAD_MIN, SC_SEV_MAJ7 }, { SC_TRIAD_DIM, 0 }, { SC_TRIAD_DIM, SC_SEV_B7 },
        { SC_TRIAD_DIM, SC_SEV_DIM7 }, { SC_TRIAD_SUS4, SC_SEV_B7 }, { SC_TRIAD_SUS2, 0 } };
    static const uint16_t lengths[4] = { 16, 8, 24, 16 };
    for (int g = 0; g < SC_BAND_BASS_COUNT; ++g)
        for (size_t k = 0; k < sizeof type / sizeof type[0]; ++k)
            for (int run = 0; run < 24; ++run) {
                sc_song s;
                const bool gen = sc_band_bass_figures[g].generator != SC_BAND_GEN_PATTERN;
                solo(&s, SC_SEAT_BASS, g + 1, 2);
                s.key_root = (uint8_t)(run % 12);
                int b = seat_of(&s, SC_SEAT_BASS);
                s.seats[b].take_seed += (uint32_t)run;
                for (int i = 0; i < 4; ++i) {
                    slot(&s.chords[i], (uint8_t)((run + i * 3) % 7), type[k][0], type[k][1], 0);
                    s.chords[i].length_16ths = lengths[i];
                }
                s.chords[2].push = run & 1 ? SC_PUSH_8TH : SC_PUSH_NONE;
                sc_song_compile(&s);
                sc_band_plan_build(&g_plan, &s);
                const sc_band_timeline *tl = &g_plan.tl;
                const sc_band_bass_plan *line = &g_plan.bass[g_plan.seat[b].index];
                for (int i = 0; i < line->count; ++i) {
                    const sc_band_bass_note *n = &line->note[i];
                    const sc_band_bass_note *nx = &line->note[(i + 1) % line->count];
                    int w = sc_band_window_at(tl, n->tick), nw = sc_band_window_at(tl, nx->tick);
                    const sc_harmony_frame *f = &s.frames[tl->win[w].slot];
                    int iv = (n->pitch + 120 - f->root_pc) % 12;
                    bool strong = is_strong(tl, n->tick), ok = n->pitch >= 28 && n->pitch <= 51;
                    /* the walking line's neighbour notes and the approaches are its own */
                    bool own = gen && (g == SC_BAND_BASS_walking || nw != w ||
                                       nx->tick / BAR != n->tick / BAR);
                    if (f->flags & SC_HF_FIFTH_ALTERED)
                        ok = ok && iv != 7;
                    if (f->family == SC_FAM_POWER && !own)
                        ok = ok && (iv == 0 || iv == 7);
                    if ((f->flags & SC_HF_NO_THIRD) && !own)
                        ok = ok && iv != 3 && iv != 4;
                    if (f->family == SC_FAM_AUG && strong && gen)
                        ok = ok && iv == 0;
                    if (f->family == SC_FAM_MINMAJ && iv == 11)
                        ok = ok && !strong && (nx->pitch % 12 == f->root_pc ||
                                               nx->pitch % 12 == s.frames[tl->win[nw].slot].root_pc);
                    if (n->hold & SC_BAND_B_PEDAL)
                        ok = n->pitch >= 28 && n->pitch <= 51 && pedal_rule(&s, f, n, false);
                    CHECK_MSG(ok, "%s, triad %d seventh %d, run %d: interval %d at tick %d",
                              sc_band_bass_figures[g].id, type[k][0], type[k][1], run, iv,
                              (int)n->tick);
                }
            }
}

/* The pad stays between E3 and C6 in every key. Under a pinned top it may go lower. */
static void test_pad_register(void)
{
    for (int with = 0; with < 2; ++with)
        for (int p = 0; p < SC_BAND_PROG_COUNT; ++p)
            for (int key = 0; key < 12; ++key)
                for (int rich = 0; rich < SC_RICHNESS_LEVELS; ++rich)
                    for (int pin = -1; pin < 1; ++pin) {
                        sc_song s;
                        solo(&s, SC_SEAT_SECTION, 1, 4);
                        int q = seat_of(&s, SC_SEAT_SECTION);
                        s.seats[SC_SEAT_CHORDS].enabled = (uint8_t)with;
                        s.seats[SC_SEAT_CHORDS].feel.pattern = SC_BAND_COMP_vamp_half + 1;
                        s.seats[SC_SEAT_CHORDS].richness = s.seats[q].richness = (uint8_t)rich;
                        s.key_root = (uint8_t)key;
                        sc_song_apply_progression(&s, p);
                        for (int i = 0; i < s.chord_count; ++i)
                            s.chords[i].top_tone = (int8_t)pin;
                        sc_song_compile(&s);
                        sc_band_plan_build(&g_plan, &s);
                        for (int i = 0; i < s.chord_count; ++i) {
                            const sc_band_voicing *v = &g_plan.seat[q].voicing[i];
                            int top = v->count ? v->midi[v->count - 1] : 0;
                            bool ok = v->count > 0 && top <= 84 && (pin >= 0 || v->midi[0] >= 52);
                            if (with && pin >= 0) {
                                const sc_band_voicing *c = &g_plan.seat[SC_SEAT_CHORDS].voicing[i];
                                ok = ok && top < c->midi[c->count - 1];
                            }
                            CHECK_MSG(ok, "%s key %d richness %d pin %d chord %d: pad %d..%d",
                                      sc_progression_id(p), key, rich, pin, i, v->midi[0], top);
                        }
                    }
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
        CHECK(g_n[i].tick % 960 == 640 && g_n[i].offset_frames == 480 && g_n[i].seat == c);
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

    /* out-of-range patterns fall back to the placeholder; the lead always uses it */
    solo(&s, SC_SEAT_CHORDS, SC_BAND_COMP_COUNT + 1, 0);
    s.seats[SC_SEAT_BASS].enabled = 1;
    s.seats[SC_SEAT_BASS].feel.pattern = 255;
    s.seats[SC_SEAT_ARP].enabled = 1;
    s.seats[SC_SEAT_ARP].feel.pattern = 255;
    s.seats[SC_SEAT_LEAD].enabled = 1;
    s.seats[SC_SEAT_LEAD].feel.pattern = 3;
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
    test_style_richness();
    test_richness_sounds();
    test_bass_rules();
    test_fit_interval();
    test_bass_notes();
    test_bass_chord_types();
    test_pad_register();
    test_chord_rules();
    test_feel_rules();
    test_pad();
    test_seam_push();
    test_cap_and_loops();
    test_every_pattern();
    test_every_style();
    test_balance();
    test_second_level();
    return test_finish("test_band_play");
}
