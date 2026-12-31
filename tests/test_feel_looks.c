/* What single feels change of their style's sounds and effect amounts (band_looks.h): only what they say,
 * only where they say it; heard, exact from loop to loop; and amounts set by hand come before them. */
#include "band_looks.h"
#include "band_tables.h"
#include "test_util.h"

#include <stdlib.h>
#include <string.h>

#define RATE 48000u
#define BPM  120.0f
#define LOOP 192000u /* two bars */

static void band(sc_song *s, int style, int feel, int engine)
{
    sc_song_demo(s);
    for (int i = 0; i < s->chord_count; ++i)
        s->chords[i].length_16ths = 0;
    s->chord_count = 1;
    s->chords[0].length_16ths = 32;
    CHECK(sc_song_apply_style(s, style, feel, SC_TIER_GROOVE, false));
    s->seats[SC_SEAT_ARP].enabled = 0;
    s->tempo_bpm = BPM;
    sc_song_set_engine(s, (uint8_t)engine);
    CHECK(sc_song_apply_style_sounds(s, style));
    sc_song_compile(s);
}

static uint8_t want(uint8_t own, uint8_t style) { return own == SC_BAND_AS_STYLE ? style : own; }

/* The style as it is without any look: a feel that has none; -1 when all have one. */
static int plain_feel(int style)
{
    for (int f = 0; f < sc_style_feel_count(style); ++f)
        if (!sc_band_look_of(style, f))
            return f;
    return -1;
}

static void test_tables(void)
{
    static const uint8_t place[SC_SEAT_ROLE_COUNT] = { [SC_SEAT_CHORDS] = 0, [SC_SEAT_SECTION] = 1, [SC_SEAT_ARP] = 2,
                                                       [SC_SEAT_LEAD] = 3, [SC_SEAT_DRUMS] = 4 };
    static sc_song s, was;
    int looks = 0, sounds = 0;
    for (int style = 0; style < sc_style_count(); ++style) {
        const int plain = plain_feel(style);
        for (int feel = 0; feel < sc_style_feel_count(style); ++feel)
            for (int e = 0; e < SC_ENGINE_COUNT; ++e) {
                const sc_band_look *l = sc_band_look_of(style, feel);
                looks += l && e == 0;
                CHECK_MSG(!l || style > SC_BAND_STYLE_synthwave || feel == 4,
                          "%s feel %d: the feels the first styles had stay as they were", sc_style_id(style), feel);
                band(&s, style, feel, e);
                band(&was, style, plain < 0 ? 0 : plain, e); /* where all have one, each says all its amounts */
                CHECK(s.width == (l ? want(l->width, was.width) : was.width));
                for (int i = 0; i < SC_MAX_SEATS; ++i) {
                    const sc_seat *a = &s.seats[i], *b = &was.seats[i];
                    const uint8_t r = a->role, k = place[r];
                    const bool bass = r == SC_SEAT_BASS, drums = r == SC_SEAT_DRUMS, chords = r == SC_SEAT_CHORDS;
                    CHECK(a->echo == (l && !bass && !drums ? want(l->echo[k], b->echo) : b->echo));
                    CHECK(a->room == (l && !bass ? want(l->room[k], b->room) : b->room));
                    CHECK(a->tone == (l && k < 3 && !bass ? want(l->tone[k], b->tone) : b->tone));
                    CHECK(a->tone || !a->sweep);
                    CHECK(a->patch.ensemble == (l && (chords || r == SC_SEAT_SECTION)
                              ? want(l->ensemble[chords], b->patch.ensemble) : b->patch.ensemble));
                    const uint8_t own = l ? l->sound[e][r] : 0;
                    sounds += own != 0;
                    CHECK((plain < 0 && own == 0) || a->patch.voice == (own == 0 ? b->patch.voice : own == SC_BAND_ROLE_VOICE ? 0 : own));
                }
            }
    }
    CHECK(!sc_style_has_plain_drummer(SC_BAND_STYLE_blues, 0) && sc_style_has_plain_drummer(SC_BAND_STYLE_blues, 4)); /* one of the feel's own */
    CHECK(looks >= 20 && sounds > 40);
    for (int style = 0; style < sc_style_count(); ++style) /* no stand-ins: the engine has what a feel names */
        for (int feel = 0; feel < sc_style_feel_count(style); ++feel)
            for (int e = 0; e < SC_ENGINE_COUNT; ++e)
                for (int r = 0; r < SC_SEAT_ROLE_COUNT; ++r) {
                    const uint8_t v = sc_band_look_sound(style, feel, (uint8_t)e, (uint8_t)r, 0);
                    CHECK_MSG(v == 0 || sc_voice_name((uint8_t)e, v), "%s feel %d engine %d role %d: no voice %d",
                              sc_style_id(style), feel, e, r, v);
                }
    CHECK(sc_band_look_sound(0, 0, 200, 0, 7) == 7 && sc_band_look_of(-1, 0) == NULL);
}

/* An amount set by hand is what it was set to in every feel. */
static void test_hand(void)
{
    static sc_song s;
    for (int style = SC_BAND_STYLE_house; style < sc_style_count(); ++style)
        for (int feel = 0; feel < sc_style_feel_count(style); ++feel)
            for (int amount = 0; amount <= 100; amount += 50) {
                band(&s, style, feel, SC_ENGINE_FM);
                const int home = sc_song_space_home(&s), tone = sc_song_tone_home(&s);
                sc_song_set_space(&s, (uint8_t)amount);
                sc_song_set_tone(&s, (uint8_t)amount);
                const int now = s.space < 0 ? home * (100 + s.space) / 100 : home + (100 - home) * s.space / 100;
                const int dark = s.tone < 0 ? tone * (100 + s.tone) / 100 : tone + (100 - tone) * s.tone / 100;
                CHECK_MSG(abs(now - amount) <= 1 || (home == 100 && amount == 100), "%s feel %d: space %d for %d",
                          sc_style_id(style), feel, now, amount);
                CHECK_MSG(abs(dark - amount) <= 1, "%s feel %d: tone %d for %d", sc_style_id(style), feel, dark, amount);
            }
}

static float *play(const sc_song *s, uint32_t loops)
{
    test_engine t = te_make(RATE, 480u);
    te_post_song(&t, s);
    te_post(&t, SC_CMD_PLAY);
    float *out = te_render(&t, (size_t)LOOP * loops, 480u);
    te_free(&t);
    return out;
}

/* Heard, and once it has gone round every loop is the one before it. */
static void test_render(void)
{
    static const int8_t which[][2] = { { SC_BAND_STYLE_ambient, 1 }, { SC_BAND_STYLE_rnb, 1 },
                                       { SC_BAND_STYLE_film_score, 2 }, { SC_BAND_STYLE_reggae, 4 } };
    static sc_song s, was;
    for (size_t k = 0; k < sizeof which / sizeof which[0]; ++k)
        for (int e = 0; e < SC_ENGINE_COUNT; ++e) {
            const int style = which[k][0], feel = which[k][1];
            band(&s, style, feel, e);
            was = s; /* the same notes with the amounts and sounds of another feel */
            static sc_song other;
            band(&other, style, 0, e);
            for (int i = 0; i < SC_MAX_SEATS; ++i) {
                was.seats[i].echo = other.seats[i].echo;
                was.seats[i].room = other.seats[i].room;
                was.seats[i].tone = other.seats[i].tone;
                was.seats[i].sweep = other.seats[i].sweep;
                was.seats[i].patch = other.seats[i].patch;
            }
            float *a = play(&s, 6), *b = play(&was, 1);
            CHECK_MSG(!memcmp(a + 2 * 4 * LOOP, a + 2 * 5 * LOOP, sizeof(float) * 2 * LOOP),
                      "%s feel %d engine %d: the loop does not repeat", sc_style_id(style), feel, e);
            CHECK_MSG(memcmp(a, b, sizeof(float) * 2 * LOOP), "%s feel %d engine %d: not heard", sc_style_id(style), feel, e);
            free(a);
            free(b);
        }
}

int main(void)
{
    test_tables();
    test_hand();
    test_render();
    return test_finish("test_feel_looks");
}
