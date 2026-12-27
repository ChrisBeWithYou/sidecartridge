/* One player at a time (sc_song_seat_player) and the rhythm picture (sc_style_rhythm). */
#include "test_util.h"

/* A chair filled by hand holds what the style's own lineup has there. */
static void test_same_as_style(void)
{
    for (int style = 0; style < sc_style_count(); ++style)
        for (int tier = 0; tier < 3; ++tier) {
            sc_song want, got;
            sc_song_demo(&want);
            CHECK(sc_song_apply_style(&want, style, 0, tier, false));
            got = want;
            for (int i = 0; i < SC_MAX_SEATS; ++i) {
                uint8_t role = want.seats[i].role;
                if (!want.seats[i].enabled || role == SC_SEAT_ARP || role == SC_SEAT_LEAD)
                    continue;
                got.seats[i].enabled = 0;
                got.seats[i].level = 0.0f;
                got.seats[i].feel.pattern = 0;
                CHECK(sc_song_seat_player(&got, i, role, style, tier));
                CHECK_MSG(!memcmp(&got.seats[i], &want.seats[i], sizeof got.seats[i]),
                          "%s tier %d seat %d", sc_style_id(style), tier, i);
            }
        }
}

/* Every role can sit anywhere in every style and has something to play. */
static void test_any_role_anywhere(void)
{
    for (int style = 0; style < sc_style_count(); ++style)
        for (uint8_t role = 0; role < SC_SEAT_ROLE_COUNT; ++role)
            for (int seat = 0; seat < SC_MAX_SEATS; seat += 3) {
                sc_song s, before;
                sc_song_demo(&s);
                sc_song_apply_style(&s, style, 0, 1, false);
                s.seats[seat].patch.engine = SC_ENGINE_COUNT - 1;
                s.seats[seat].take_seed = 77u;
                s.seats[seat].muted = 1;
                before = s;
                CHECK(sc_song_seat_player(&s, seat, role, style, 1));
                const sc_seat *t = &s.seats[seat];
                CHECK(t->enabled && !t->muted && t->role == role && t->level > 0.0f);
                CHECK(t->patch.engine == SC_ENGINE_COUNT - 1 && t->take_seed == 77u);
                CHECK(t->print == (role != SC_SEAT_DRUMS));
                const bool plays = role == SC_SEAT_ARP ? sc_style_second_part(style, 0, 1) > 0 : role != SC_SEAT_LEAD;
                CHECK((t->feel.pattern > 0) == plays);
                s.seats[seat] = before.seats[seat];
                CHECK(!memcmp(&s, &before, sizeof s)); /* nothing else moved */
            }

    /* a second keys player sits under the first */
    sc_song s;
    sc_song_demo(&s);
    sc_song_apply_style(&s, 0, 0, 1, false);
    CHECK(sc_song_seat_player(&s, 6, SC_SEAT_CHORDS, 0, 1));
    CHECK(s.seats[6].level < s.seats[SC_SEAT_CHORDS].level);

    sc_song before = s;
    CHECK(!sc_song_seat_player(&s, 8, SC_SEAT_BASS, 0, 1));
    CHECK(!sc_song_seat_player(&s, -1, SC_SEAT_BASS, 0, 1));
    CHECK(!sc_song_seat_player(&s, 0, SC_SEAT_ROLE_COUNT, 0, 1));
    CHECK(!sc_song_seat_player(&s, 0, SC_SEAT_BASS, sc_style_count(), 1));
    CHECK(!sc_song_seat_player(NULL, 0, SC_SEAT_BASS, 0, 1));
    CHECK(!memcmp(&s, &before, sizeof s));
}

/* A guest is heard: a drummer in a style without one, a pad in a style without one. */
static void test_guests_sound(void)
{
    static const uint8_t roles[3] = { SC_SEAT_DRUMS, SC_SEAT_SECTION, SC_SEAT_ARP };
    for (int k = 0; k < 3; ++k) {
        int style = 0;
        while (strcmp(sc_style_id(style), "folk") != 0)
            ++style;
        sc_song s;
        sc_song_demo(&s);
        sc_song_apply_style(&s, style, 0, 1, false);
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            s.seats[i].enabled = 0;
        CHECK(sc_song_seat_player(&s, 5, roles[k], style, 1));
        sc_song_compile(&s);
        test_engine t = te_make(48000u, 512u);
        te_post_song(&t, &s);
        te_post(&t, SC_CMD_PLAY);
        const size_t n = 512u * 400u;
        float *buf = (float *)malloc(sizeof(float) * 2u * n);
        if (!buf) exit(2);
        for (size_t done = 0; done < n; done += 512u)
            sc_engine_render(t.e, buf + 2u * done, 512u);
        CHECK_MSG(buf_peak(buf, 2u * n) > 0.005f, "role %d", roles[k]);
        free(buf);
        te_free(&t);
    }
}

static int row_sum(const sc_rhythm *r, int row)
{
    int n = 0;
    for (int i = 0; i < SC_RHYTHM_STEPS; ++i)
        n += r->hit[row][i];
    return n;
}

static int style_named(const char *id)
{
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(sc_style_id(i), id))
            return i;
    return -1;
}

static void test_rhythm(void)
{
    sc_rhythm r, q;
    for (int style = 0; style < sc_style_count(); ++style)
        for (int tier = 0; tier < 3; ++tier) {
            int bad = 0;
            CHECK(sc_style_rhythm(style, tier, &r));
            for (int k = 0; k < SC_RHYTHM_ROWS; ++k)
                for (int i = 0; i < SC_RHYTHM_STEPS; ++i)
                    bad += r.hit[k][i] > 3;
            CHECK(!bad);
            /* salsa has no kick at all in its sparse step: clave, bell and open drums alone */
            CHECK_MSG(row_sum(&r, SC_RHYTHM_LOW) > 0 || (tier == 0 && style == style_named("salsa")),
                      "%s has no low row", sc_style_id(style));
            /* a train beat is all snare, so either upper row will do */
            CHECK_MSG(row_sum(&r, SC_RHYTHM_MID) + row_sum(&r, SC_RHYTHM_HIGH) > 0,
                      "%s has no upper row", sc_style_id(style));
        }

    /* rock: kick on one, snare on two and four, eighth hats */
    CHECK(sc_style_rhythm(style_named("rock"), 1, &r));
    CHECK(r.hit[SC_RHYTHM_LOW][0] && r.hit[SC_RHYTHM_MID][4] == 3 && r.hit[SC_RHYTHM_MID][12] == 3);
    CHECK(!r.hit[SC_RHYTHM_MID][0] && r.hit[SC_RHYTHM_HIGH][2] && !r.hit[SC_RHYTHM_HIGH][1]);
    /* reggae: one drop, nothing low on the first beat */
    CHECK(sc_style_rhythm(style_named("reggae"), 1, &q));
    CHECK(!q.hit[SC_RHYTHM_LOW][0] && q.hit[SC_RHYTHM_LOW][8]);
    CHECK(memcmp(&r, &q, sizeof r) != 0);

    CHECK(!sc_style_rhythm(-1, 1, &r) && row_sum(&r, SC_RHYTHM_LOW) == 0);
    CHECK(!sc_style_rhythm(sc_style_count(), 1, &r));
    CHECK(!sc_style_rhythm(0, 1, NULL));

    /* every feel has a picture; the first one's is the style's, and another groove looks different */
    for (int style = 0; style < sc_style_count(); ++style)
        for (int tier = 0; tier < 3; ++tier) {
            const int feels = sc_style_feel_count(style);
            for (int feel = 0; feel < feels; ++feel)
                for (int next = 0; next < 2; ++next) {
                    CHECK(sc_style_feel_rhythm(style, feel, next != 0, tier, &q));
                    CHECK_MSG(row_sum(&q, SC_RHYTHM_LOW) + row_sum(&q, SC_RHYTHM_MID) + row_sum(&q, SC_RHYTHM_HIGH) > 0,
                              "%s, feel %d is empty", sc_style_id(style), feel);
                }
            CHECK(sc_style_rhythm(style, tier, &r) && sc_style_feel_rhythm(style, 0, false, tier, &q) && !memcmp(&r, &q, sizeof r));
            CHECK(!sc_style_feel_rhythm(style, feels, false, tier, &q) && !sc_style_feel_rhythm(style, -1, false, tier, &q));
        }
    CHECK(sc_style_feel_rhythm(style_named("reggae"), 0, false, 1, &r) && sc_style_feel_rhythm(style_named("reggae"), 2, false, 1, &q));
    CHECK(memcmp(&r, &q, sizeof r) != 0); /* steppers: the kick on every beat */
}

int main(void)
{
    test_same_as_style();
    test_any_role_anywhere();
    test_guests_sound();
    test_rhythm();
    return test_finish("test_band_chairs");
}
