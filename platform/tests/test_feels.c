/* The feel button against everything a feel can bring, over every feel of every style, with the band as the
 * application has it: who sits where, the sounds picked by hand, the drummer who waits, PUMP as the style has
 * it or as the player set it, and all of that saved and opened again. No SDL. */
#include "band_state.h"
#include "test_util.h"

static band_state g_b;
static chord_edit g_e;
static sc_song g_s;

static int style_of(const char *id)
{
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(sc_style_id(i), id))
            return i;
    return -1;
}

static void begin(int style, int engine)
{
    band_init(&g_b, engine);
    band_restyle(&g_b, style);
    chord_edit_init(&g_e);
    chord_load_with_style(&g_e, sc_style_prog_at(style, 0), 0);
    memset(&g_s, 0, sizeof g_s);
    band_build(&g_b, &g_e, 0, &g_s);
}

/* West on the STYLE row. */
static void west(band_state *b, sc_song *s)
{
    (void)band_next_feel(b);
    band_build(b, &g_e, 0, s);
}

/* The band saved and opened again. */
static void reopen(const band_state *b, const sc_song *s, band_state *b2, sc_song *s2)
{
    static song_doc d, d2;
    static char text[SONG_TEXT_MAX];
    static chord_edit e2;
    song_report r;
    uint32_t muted;
    band_to_doc(b, &g_e, s, 0, "Walk", &d);
    const size_t n = song_write(&d, text, sizeof text);
    CHECK(n > 0 && song_read(&d2, text, n, &r) && !r.warnings);
    band_from_doc(&d2, b2, &e2, s2, &muted);
}

/* What the core alone makes of a style and feel, on this chip. */
static void core_song(sc_song *s, int style, int feel, int tier, int engine)
{
    sc_song_demo(s);
    CHECK(sc_song_apply_style(s, style, feel, tier, false));
    sc_song_set_engine(s, (uint8_t)engine);
    CHECK(sc_song_apply_style_sounds(s, style));
}

/* Round all feels: the chairs, the sounds and the drummer are those of the feel, and what was picked by hand
 * is there in all of them. */
static void test_walk(void)
{
    static sc_song own;
    int parts = 0, waits = 0, picks = 0;
    for (int style = 0; style < sc_style_count(); ++style)
        for (int tier = SC_TIER_SPARSE; tier <= SC_TIER_FULL; ++tier) {
            const int engine = (style + tier) % SC_ENGINE_COUNT, feels = sc_style_feel_count(style);
            const char *id = sc_style_id(style);
            begin(style, engine);
            g_b.tier = tier;
            band_build(&g_b, &g_e, 0, &g_s);
            for (int i = 0; i <= feels; ++i, west(&g_b, &g_s)) {
                const int feel = i % feels;
                CHECK(g_b.feel == feel && g_s.feel == feel);
                core_song(&own, style, feel, tier, engine);
                const bool second = sc_style_second_part(style, feel, tier) > 0, wait = sc_style_feel_drummer_waits(style, feel);
                CHECK_MSG((g_s.seats[SC_SEAT_ARP].enabled != 0) == second, "%s, feel %d, tier %d: second part", id, feel, tier);
                CHECK_MSG((g_b.drums == DRUMMER_OUT) == wait, "%s, feel %d: the drummer", id, feel);
                parts += second;
                waits += wait;
                for (int p = 0; p < SC_MAX_SEATS; ++p) {
                    const sc_seat *a = &g_s.seats[p], *b = &own.seats[p];
                    if (p == SC_SEAT_LEAD || p == SC_SEAT_ARP)
                        continue; /* the lead is the player's */
                    CHECK_MSG(a->enabled == (b->enabled && !(wait && b->role == SC_SEAT_DRUMS)), "%s, feel %d: chair %d", id, feel, p);
                    if (a->enabled)
                        CHECK_MSG(sc_seat_voice(a) == sc_seat_voice(b) && a->feel.pattern == b->feel.pattern &&
                                      a->level == b->level && a->pump == b->pump && a->swell_from == b->swell_from,
                                  "%s, feel %d: chair %d plays something else", id, feel, p);
                }
            }

            /* everybody gets another sound, each in the first feel he plays in; then round twice more */
            int mine[SC_MAX_SEATS];
            for (int p = 0; p < SC_MAX_SEATS; ++p)
                mine[p] = -1;
            for (int i = 0; i < 3 * feels; ++i, west(&g_b, &g_s)) {
                bool changed = false;
                for (int p = 0; p < SC_MAX_SEATS; ++p)
                    if (g_s.seats[p].enabled && mine[p] < 0) {
                        CHECK(sound_pick_change(&g_b.sounds[p], &g_s.seats[p], engine, style, g_s.feel, REQ_SOUND));
                        mine[p] = 0;
                        changed = true;
                    }
                if (changed) {
                    band_build(&g_b, &g_e, 0, &g_s);
                    for (int p = 0; p < SC_MAX_SEATS; ++p)
                        if (g_s.seats[p].enabled && mine[p] == 0)
                            mine[p] = 1 + sc_seat_voice(&g_s.seats[p]);
                }
                for (int p = 0; p < SC_MAX_SEATS; ++p)
                    if (g_s.seats[p].enabled) {
                        CHECK_MSG(mine[p] == 1 + sc_seat_voice(&g_s.seats[p]), "%s, feel %d: chair %d lost its sound", id, g_s.feel, p);
                        ++picks;
                    }
            }
        }
    printf("second part in %d, drummer waits in %d, %d picked sounds looked at\n", parts, waits, picks);
    CHECK(parts > 0 && waits > 0);
}

/* PUMP: as the style has it in every feel; set by hand it stays through them all, West on it gives it back. */
static void check_pump(const band_state *b, const sc_song *s, const char *id)
{
    static sc_song own;
    core_song(&own, b->style, b->feel, b->tier, b->engine);
    const int home = sc_song_pump_home(&own), pick = b->fx_pick[FX_PUMP];
    CHECK_MSG(fx_home(s, FX_PUMP) == home, "%s, feel %d: the style's PUMP is %d, not %d", id, b->feel, home, fx_home(s, FX_PUMP));
    CHECK_MSG(s->pump_four == own.pump_four && s->pump_release == own.pump_release, "%s, feel %d: its shape", id, b->feel);
    if (pick == FX_FOLLOW)
        CHECK_MSG(s->pump == 0 && fx_now(s, FX_PUMP) == home, "%s, feel %d: PUMP goes along", id, b->feel);
    else
        CHECK_MSG(fx_step_of(fx_now(s, FX_PUMP)) == pick, "%s, feel %d: PUMP is set to %d and stands at %d", id, b->feel,
                  pick, fx_now(s, FX_PUMP));
}

static void test_pump(void)
{
    static sc_song back;
    band_state b2;
    int homes = 0;
    for (int style = 0; style < sc_style_count(); ++style) {
        const char *id = sc_style_id(style);
        for (int set = -1; set <= FX_STEPS; ++set) { /* -1: nobody touches it */
            begin(style, style % SC_ENGINE_COUNT);
            if (set >= 0)
                g_b.fx_pick[FX_PUMP] = (uint8_t)set;
            band_build(&g_b, &g_e, 0, &g_s);
            for (int i = 0; i <= sc_style_feel_count(style); ++i, west(&g_b, &g_s)) {
                check_pump(&g_b, &g_s, id);
                homes += set < 0 && fx_home(&g_s, FX_PUMP) > 0;
                reopen(&g_b, &g_s, &b2, &back); /* saved here and opened, it goes on the same way */
                CHECK(b2.fx_pick[FX_PUMP] == g_b.fx_pick[FX_PUMP] && back.pump == g_s.pump);
                check_pump(&b2, &back, id);
                west(&b2, &back);
                check_pump(&b2, &back, id);
            }
            if (set >= 0) {
                CHECK(fx_change(g_b.fx_pick, FX_PUMP, 0, fx_home(&g_s, FX_PUMP)) && g_b.fx_pick[FX_PUMP] == FX_FOLLOW);
                band_build(&g_b, &g_e, 0, &g_s);
                check_pump(&g_b, &g_s, id);
            }
        }
    }
    CHECK(homes > 0);

    /* house pumps by itself, each feel in its own way: one step up from there is from the style's amount */
    const int house = style_of("house");
    int other = 0, first;
    begin(house, SC_ENGINE_WAVE);
    first = fx_now(&g_s, FX_PUMP);
    CHECK(first > 0 && fx_change(g_b.fx_pick, FX_PUMP, 1, first) && g_b.fx_pick[FX_PUMP] == fx_step_of(first) + 1);
    CHECK(fx_change(g_b.fx_pick, FX_PUMP, 0, first));
    for (int i = 1; i < sc_style_feel_count(house); ++i) {
        west(&g_b, &g_s);
        other += fx_now(&g_s, FX_PUMP) != first;
    }
    CHECK(other > 0);
}

/* A song saved in a feel that starts without the drummer is opened without him, and he comes in with the next
 * feel that has him, as he would have without the file. */
static void test_drummer_back(void)
{
    static sc_song back;
    band_state b2;
    int met = 0;
    for (int style = 0; style < sc_style_count(); ++style) {
        begin(style, SC_ENGINE_FM);
        for (int i = 0; i < sc_style_feel_count(style); ++i, west(&g_b, &g_s)) {
            if (!sc_style_feel_drummer_waits(style, g_b.feel))
                continue;
            reopen(&g_b, &g_s, &b2, &back);
            CHECK(b2.drums == DRUMMER_OUT && sc_song_find_seat(&back, SC_SEAT_DRUMS) < 0);
            band_state b1 = g_b;
            for (int k = 0; k < sc_style_feel_count(style); ++k) {
                (void)band_next_feel(&b1);
                (void)band_next_feel(&b2);
                CHECK_MSG(b1.drums == b2.drums, "%s: opened in feel %d, the drummer of feel %d is not the same",
                          sc_style_id(style), g_b.feel, b2.feel);
            }
            band_restyle(&b2, style_of("pop"));
            CHECK(b2.drums == DRUMMER_FULL);
            ++met;
        }
    }
    CHECK(met > 0);

    /* out by hand where he does not wait, he stays out */
    begin(style_of("pop"), SC_ENGINE_FM);
    g_b.drums = DRUMMER_OUT;
    band_build(&g_b, &g_e, 0, &g_s);
    reopen(&g_b, &g_s, &b2, &back);
    band_restyle(&b2, style_of("house"));
    CHECK(b2.drums == DRUMMER_OUT);
}

int main(void)
{
    test_walk();
    test_pump();
    test_drummer_back();
    return test_finish("test_feels");
}
