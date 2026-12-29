/* The plain drummer: one bar in the style, the same in every bar, take and feel, to the sample; the band
 * around him unchanged; styles without one untouched. */
#include "band_drums.h"
#include "band_plan.h"
#include "test_util.h"

#include <string.h>

#define RATE 48000u
#define BPM  120.0f /* a bar is a whole number of frames */
#define BAR_FRAMES 96000u
#define CAP 1024
#define DRUMS 7 /* his chair in the demo song */

static void sixteen_bars(sc_song *s, int style, int feel, int tier, uint32_t take)
{
    sc_song_demo(s);
    for (int i = 0; i < s->chord_count; ++i)
        s->chords[i].length_16ths = 0;
    s->chord_count = 1;
    s->chords[0].length_16ths = 16 * 16;
    sc_song_apply_style(s, style, feel, tier, false);
    s->seats[SC_SEAT_ARP].enabled = 0;
    s->tempo_bpm = BPM;
    sc_song_set_take(s, take);
    sc_song_compile(s);
}

static int fills_of(const sc_band_seat_plan *sp)
{
    int n = 0;
    for (int64_t t = 0; t < 16 * (int64_t)SC_TICKS_PER_BAR_44; t += SC_TICKS_PER_BAR_44)
        n += sc_band_drums_is_fill(&sp->drummer, (int)(t / SC_TICKS_PER_BAR_44));
    return n;
}

/* True if no groove of the style is written with fills: then the plain drummer has none to leave out. */
static bool without_fills(int style)
{
    for (int feel = 0; feel < sc_style_feel_count(style); ++feel) {
        static sc_song s;
        sixteen_bars(&s, style, feel, SC_TIER_GROOVE, 0);
        const sc_band_drum_info *d = &sc_band_drum_infos[s.seats[DRUMS].feel.pattern - 1];
        if (d->fill_every[0] || d->fill_every[1] || d->fill_every[2])
            return false;
    }
    return true;
}

/* As written: every bar is the first one, whoever plays the take. */
static void test_notes(int style)
{
    static sc_band_plan plan;
    static sc_note first[CAP], n[CAP];
    int full_fills = 0;
    for (int feel = 0; feel < sc_style_feel_count(style); ++feel)
        for (int tier = 0; sc_style_has_plain_drummer(style, feel) && tier < SC_TIER_COUNT; ++tier) {
            int count = -1;
            for (uint32_t take = 0; take < 5; ++take) {
                static sc_song s, was;
                sixteen_bars(&s, style, feel, tier, take);
                CHECK(sc_song_find_seat(&s, SC_SEAT_DRUMS) == DRUMS);
                sc_band_plan_build(&plan, &s);
                full_fills += fills_of(&plan.seat[DRUMS]);
                was = s;
                CHECK(sc_song_plain_drummer(&s, style));
                for (int i = 0; i < SC_MAX_SEATS; ++i) /* the rest of the band stays as it was */
                    CHECK(i == DRUMS || !memcmp(&s.seats[i], &was.seats[i], sizeof s.seats[i]));
                CHECK(s.seats[DRUMS].level == was.seats[DRUMS].level);
                CHECK(s.swing_pct == was.swing_pct && s.feel == was.feel);
                sc_band_plan_build(&plan, &s);
                const sc_band_seat_plan *sp = &plan.seat[DRUMS];
                CHECK(tier == SC_TIER_BARE || sp->play == SC_BAND_PLAY_DRUMS);
                CHECK(fills_of(sp) == 0);
                if (tier == SC_TIER_BARE)
                    continue; /* thinned by its own rule: heard below */
                for (int bar = 0; bar < 16; ++bar) {
                    const int64_t from = bar * (int64_t)SC_TICKS_PER_BAR_44;
                    const int k = sc_band_drums_notes_edited(&sp->drummer, &sp->take.drums, from,
                                                             from + SC_TICKS_PER_BAR_44, n, CAP);
                    if (count < 0) {
                        count = k;
                        memcpy(first, n, sizeof first);
                    }
                    CHECK_MSG(k == count && k > 0, "%s feel %d tier %d bar %d: %d strokes, not %d",
                              sc_style_id(style), feel, tier, bar, k, count);
                    for (int i = 0; i < k && k == count; ++i)
                        CHECK(n[i].tick - from == first[i].tick && n[i].pitch == first[i].pitch &&
                              n[i].velocity == first[i].velocity && n[i].accent == first[i].accent);
                }
            }
        }
    /* techno has none on purpose, the others until they have fills of their own: the general ones do not suit them */
    const bool none = style == SC_BAND_STYLE_techno || style == SC_BAND_STYLE_amapiano ||
                      style == SC_BAND_STYLE_reggaeton || style == SC_BAND_STYLE_cumbia || style == SC_BAND_STYLE_salsa;
    CHECK_MSG(full_fills > 0 || (none && without_fills(style)),
              "%s: the full drummer has no fills either", sc_style_id(style));
}

/* As heard: past the tail of the start every bar has the samples of the one before, over the loop's end
 * too, and another take of him is the same. */
static void test_sound(int style)
{
    for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine)
        for (int tier = 0; tier < SC_TIER_COUNT; ++tier) {
            float *out[2];
            const size_t frames = 18u * BAR_FRAMES;
            for (uint32_t take = 0; take < 2; ++take) {
                static sc_song s;
                int feel = engine % sc_style_feel_count(style);
                while (!sc_style_has_plain_drummer(style, feel))
                    feel = (feel + 1) % sc_style_feel_count(style);
                sixteen_bars(&s, style, feel, tier, take);
                sc_song_plain_drummer(&s, style);
                sc_song_set_engine(&s, (uint8_t)engine);
                sc_song_apply_style_sounds(&s, style);
                for (int i = 0; i < SC_MAX_SEATS; ++i)
                    if (i != DRUMS)
                        s.seats[i].enabled = 0;
                sc_song_compile(&s);
                test_engine t = te_make(RATE, 512u);
                te_post_song(&t, &s);
                te_post(&t, SC_CMD_PLAY);
                out[take] = te_render(&t, frames, 512);
                te_free(&t);
            }
            const size_t bar = 2u * BAR_FRAMES;
            float peak = 0.0f;
            for (size_t i = 0; i < bar; ++i)
                peak = out[0][i] > peak ? out[0][i] : peak;
            CHECK(peak > 0.01f);
            for (size_t b = 3; b < 18; ++b)
                CHECK_MSG(!memcmp(out[0] + 2 * bar, out[0] + b * bar, bar * sizeof(float)),
                          "%s engine %d tier %d: bar %zu is another", sc_style_id(style), engine, tier, b);
            CHECK(!memcmp(out[0], out[1], frames * 2 * sizeof(float)));
            free(out[0]);
            free(out[1]);
        }
}

int main(int argc, char **argv)
{
    (void)argv;
    int with = 0;
    for (int style = -1; style <= sc_style_count(); ++style) {
        static sc_song s, was;
        bool any = false;
        for (int f = 0; f < sc_style_feel_count(style); ++f)
            any = any || sc_style_has_plain_drummer(style, f);
        if (any) {
            ++with;
            test_notes(style);
            if (argc > 1 || with == 1) /* one style is enough under an emulator */
                test_sound(style);
            continue;
        }
        sc_song_demo(&s);
        was = s;
        CHECK(!sc_song_plain_drummer(&s, style) && !memcmp(&s, &was, sizeof s));
    }
    CHECK(with > 0 && !sc_song_plain_drummer(NULL, 0));
    printf("%d styles with a plain drummer\n", with);
    return test_finish("test_plain_drummer");
}
