/* Seats: enable and print flags, role lookup, the bass-playing helper, richness
 * follow, per-seat voice cap and same-pitch re-strike, stateless per-note randomness
 * (three loops render identically), push windows with wrap, the loop-length clamp and
 * the two-bar pattern phase. */
#include "test_util.h"
#include "sc_internal.h"

/* Chords and bass only, short notes on the clean character so every loop ends in
 * exact silence, and loose_ms switched on so per-note randomness is exercised. */
static void make_loose_song(sc_song *s, uint8_t loose)
{
    sc_song_demo(s);
    for (int p = 0; p < SC_MAX_SEATS; ++p)
        s->seats[p].enabled = 0;
    static const uint8_t on[2] = { SC_SEAT_CHORDS, SC_SEAT_BASS };
    for (int k = 0; k < 2; ++k) {
        sc_seat *st = &s->seats[on[k]];
        st->enabled = 1;
        st->muted = 0;
        st->level = 0.3f;
        st->patch.character = SC_CHAR_CLEAN;
        st->feel.length_pct = 25;
        st->feel.loose_ms = loose;
    }
    sc_song_compile(s);
}

static float *render_loops(const sc_song *s, int loops, size_t *loop_frames)
{
    test_engine t = te_make(48000u, 256u);
    te_post_song(&t, s);
    /* Let the mixer's 10 ms gain glide from silence finish before playing, so the
     * first loop is not shaped by the song-load fade-in. */
    free(te_render(&t, 1024, 256));
    te_post(&t, SC_CMD_PLAY);
    size_t L = (size_t)sc_song_loop_frames(s, 48000u);
    float *b = te_render(&t, L * (size_t)loops, 256);
    te_free(&t);
    *loop_frames = L;
    return b;
}

static void test_three_loops(void)
{
    sc_song s;
    make_loose_song(&s, 6);
    size_t L;
    float *b = render_loops(&s, 3, &L);
    CHECK(buf_peak(b, 2 * L) > 0.01f);
    /* the tail of a loop is exact silence, so nothing carries across the seam */
    bool tail_silent = true;
    for (size_t i = L - 4800; i < L; ++i)
        if (b[2 * i] != 0.0f) tail_silent = false;
    CHECK(tail_silent);
    CHECK_MSG(!memcmp(b, b + 2 * L, sizeof(float) * 2 * L), "loop 2 differs from loop 1");
    CHECK_MSG(!memcmp(b, b + 4 * L, sizeof(float) * 2 * L), "loop 3 differs from loop 1");

    /* loose_ms really moves notes: the same song without it renders differently */
    sc_song tight;
    make_loose_song(&tight, 0);
    size_t L2;
    float *c = render_loops(&tight, 1, &L2);
    CHECK(L2 == L);
    CHECK(memcmp(b, c, sizeof(float) * 2 * L) != 0);
    /* and a second render of the loose song is identical (reproducible) */
    float *d = render_loops(&s, 1, &L2);
    CHECK(!memcmp(b, d, sizeof(float) * 2 * L));
    /* a different take seed gives a different take */
    sc_song other = s;
    other.seats[SC_SEAT_BASS].take_seed ^= 0x1234u;
    float *e = render_loops(&other, 1, &L2);
    CHECK(memcmp(b, e, sizeof(float) * 2 * L) != 0);
    free(b); free(c); free(d); free(e);
}

static void test_hash(void)
{
    /* Stateless: the value depends only on its inputs, in any call order. */
    uint32_t a = sc_note_hash(7u, 2, 3840, 1, SC_STREAM_TIMING);
    (void)sc_note_hash(9u, 1, 0, 0, SC_STREAM_TIMING);
    CHECK(sc_note_hash(7u, 2, 3840, 1, SC_STREAM_TIMING) == a);
    /* every input matters */
    CHECK(sc_note_hash(8u, 2, 3840, 1, SC_STREAM_TIMING) != a);
    CHECK(sc_note_hash(7u, 3, 3840, 1, SC_STREAM_TIMING) != a);
    CHECK(sc_note_hash(7u, 2, 3841, 1, SC_STREAM_TIMING) != a);
    CHECK(sc_note_hash(7u, 2, 3840, 2, SC_STREAM_TIMING) != a);
    CHECK(sc_note_hash(7u, 2, 3840, 1, SC_STREAM_VELOCITY) != a);
    /* spread stays in range and reaches both ends */
    int lo = 0, hi = 0;
    for (int i = 0; i < 20000; ++i) {
        int32_t v = sc_hash_spread(sc_note_hash(1u, 0, i, 0, 1), 5u);
        CHECK(v >= -5 && v <= 5);
        if (v == -5) ++lo;
        if (v == 5) ++hi;
    }
    CHECK(lo > 1000 && hi > 1000);
    /* feel: anchors never move early */
    sc_feel f;
    memset(&f, 0, sizeof f);
    f.loose_ms = 20;
    f.length_pct = 100;
    for (uint32_t seed = 0; seed < 200; ++seed) {
        sc_note n;
        memset(&n, 0, sizeof n);
        n.tick = 0;
        n.flags = SC_NOTE_ANCHOR;
        n.length_ticks = 240;
        sc_feel_apply(&f, &n, 1, seed, 48000u);
        CHECK(n.offset_frames >= 0 && n.offset_frames <= 960);
    }
}

static void test_flags_and_helpers(void)
{
    sc_song s;
    sc_song_demo(&s);
    CHECK(s.seats[SC_SEAT_CHORDS].role == SC_SEAT_CHORDS);
    CHECK(s.seats[SC_SEAT_BASS].role == SC_SEAT_BASS);
    for (int p = 4; p < SC_MAX_SEATS; ++p)
        CHECK(!s.seats[p].enabled);
    CHECK(sc_song_find_seat(&s, SC_SEAT_BASS) == SC_SEAT_BASS);
    CHECK(sc_song_find_seat(&s, SC_SEAT_DRUMS) == -1);
    CHECK(sc_song_bass_playing(&s));
    s.seats[SC_SEAT_BASS].muted = 1;
    CHECK(!sc_song_bass_playing(&s));
    s.seats[SC_SEAT_BASS].muted = 0;
    s.seats[SC_SEAT_BASS].enabled = 0;
    CHECK(!sc_song_bass_playing(&s));
    CHECK(sc_song_find_seat(&s, SC_SEAT_BASS) == -1);

    /* defaults: drums are out of prints, everything else in */
    for (int r = 0; r < SC_SEAT_ROLE_COUNT; ++r) {
        sc_seat st;
        sc_seat_default(&st, (uint8_t)r);
        CHECK(st.role == r && st.enabled == 1 && st.voice_cap == 0 && st.player == 0xFF);
        CHECK(st.print == (r != SC_SEAT_DRUMS));
    }
    sc_song_demo(&s);
    sc_seat_default(&s.seats[7], SC_SEAT_DRUMS);
    sc_song pr;
    sc_song_for_print(&pr, &s);
    CHECK(s.seats[7].enabled && !pr.seats[7].enabled);
    CHECK(pr.seats[SC_SEAT_CHORDS].enabled);

    /* a disabled seat is silent; the others are untouched */
    sc_song a, b;
    sc_song_demo(&a);
    b = a;
    b.seats[SC_SEAT_ARP].enabled = 0;
    size_t L;
    float *ra = render_loops(&a, 1, &L), *rb = render_loops(&b, 1, &L);
    CHECK(memcmp(ra, rb, sizeof(float) * 2 * L) != 0);
    b.seats[SC_SEAT_ARP].enabled = 1;
    b.seats[SC_SEAT_ARP].muted = 1;
    float *rc = render_loops(&b, 1, &L);
    b.seats[SC_SEAT_ARP].muted = 0;
    b.seats[SC_SEAT_ARP].enabled = 0;
    float *rd = render_loops(&b, 1, &L);
    CHECK(!memcmp(rc, rd, sizeof(float) * 2 * L)); /* muted == disabled, audibly */
    free(ra); free(rb); free(rc); free(rd);

    /* an added enabled seat with a role plays (a second chords seat doubles it) */
    sc_song_demo(&a);
    a.seats[4] = a.seats[SC_SEAT_CHORDS];
    a.seats[4].enabled = 1;
    float *re = render_loops(&a, 1, &L);
    sc_song_demo(&b);
    float *rf = render_loops(&b, 1, &L);
    CHECK(buf_peak(re, 2 * L) > buf_peak(rf, 2 * L));
    free(re); free(rf);
}

static void test_voice_rules(void)
{
    sc_voice_pool pool;
    sc_voice_pool_init(&pool, 48000u);
    sc_patch patch;
    sc__default_patch(&patch, SC_SEAT_CHORDS);

    /* re-strike: the held note on the same seat and pitch is released first */
    sc_voice *v1 = sc_voice_start(&pool, &patch, 2, SC_SEAT_ARP, 0, 60, 40000, INT64_MAX, false);
    sc_voice *v2 = sc_voice_start(&pool, &patch, 2, SC_SEAT_ARP, 0, 60, 40000, INT64_MAX, false);
    CHECK(v1 != v2 && v1->released && !v2->released);
    /* another seat on the same pitch is left alone */
    sc_voice *v3 = sc_voice_start(&pool, &patch, 3, SC_SEAT_LEAD, 0, 60, 40000, INT64_MAX, false);
    CHECK(!v2->released && !v3->released);

    /* voice cap: a seat never holds more than its cap */
    sc_voice_pool_init(&pool, 48000u);
    for (int k = 0; k < 6; ++k)
        (void)sc_voice_start(&pool, &patch, 1, SC_SEAT_BASS, 2, (uint8_t)(40 + k), 40000,
                             INT64_MAX, false);
    int held = 0;
    for (int i = 0; i < SC_MAX_VOICES; ++i)
        held += pool.voices[i].active && pool.voices[i].seat == 1;
    CHECK_MSG(held == 2, "seat holds %d voices with cap 2", held);
    /* the newest two pitches survive */
    int newest = 0;
    for (int i = 0; i < SC_MAX_VOICES; ++i)
        if (pool.voices[i].active && pool.voices[i].seat == 1 && pool.voices[i].pitch >= 44)
            ++newest;
    CHECK(newest == 2);
    /* no cap: a 6-note chord keeps 6 voices */
    sc_voice_pool_init(&pool, 48000u);
    for (int k = 0; k < 6; ++k)
        (void)sc_voice_start(&pool, &patch, 0, SC_SEAT_CHORDS, 0, (uint8_t)(60 + k), 40000,
                             INT64_MAX, false);
    CHECK(sc_voice_count_active(&pool) == 6);
}

static void test_timeline(void)
{
    sc_song s;
    sc_song_demo(&s); /* four one-bar chords: 15360 ticks */
    int64_t st[SC_MAX_CHORDS], len[SC_MAX_CHORDS];
    CHECK(sc__chord_windows(&s, st, len) == 4);
    for (int i = 0; i < 4; ++i)
        CHECK(st[i] == i * 3840 && len[i] == 3840);

    CHECK(sc_push_ticks(SC_PUSH_NONE) == 0 && sc_push_ticks(SC_PUSH_16TH) == 240 &&
          sc_push_ticks(SC_PUSH_8TH) == 480 && sc_push_ticks(SC_PUSH_QUARTER) == 960);
    s.chords[2].push = SC_PUSH_QUARTER;
    s.chords[0].push = SC_PUSH_8TH; /* wraps: takes the tail of the last chord */
    sc__chord_windows(&s, st, len);
    CHECK(st[0] == 15360 - 480 && len[0] == 3840 + 480);
    CHECK(st[1] == 3840 && len[1] == 3840 - 960);
    CHECK(st[2] == 7680 - 960 && len[2] == 3840 + 960);
    CHECK(st[3] == 11520 && len[3] == 3840 - 480);
    int64_t sum = 0;
    for (int i = 0; i < 4; ++i) sum += len[i];
    CHECK(sum == 15360);
    /* a push cannot reach past the previous slot */
    s.chords[1].length_16ths = 2;
    s.chords[2].push = SC_PUSH_QUARTER;
    sc__chord_windows(&s, st, len);
    CHECK(st[2] == 3840 + 480 - 240);
    /* one chord: the window is the whole loop */
    s.chord_count = 1;
    s.chords[0].length_16ths = 16;
    s.chords[0].push = SC_PUSH_16TH;
    sc__chord_windows(&s, st, len);
    CHECK(st[0] == 3840 - 240 && len[0] == 3840); /* starts in its own tail */

    /* A push steps down to the longest note value that leaves the previous slot a 16th. */
    static const struct { uint16_t prev16; int64_t push[4]; } P[] = {
        { 16, { 0, 240, 480, 960 } }, { 5, { 0, 240, 480, 960 } }, { 4, { 0, 240, 480, 480 } },
        { 3, { 0, 240, 480, 480 } },  { 2, { 0, 240, 240, 240 } }, { 1, { 0, 0, 0, 0 } },
    };
    for (size_t k = 0; k < sizeof P / sizeof P[0]; ++k)
        for (int pu = 0; pu < 4; ++pu) {
            sc_song_demo(&s);
            s.chord_count = 2;
            s.chords[0].length_16ths = P[k].prev16;
            s.chords[1].push = (uint8_t)pu;
            sc__chord_windows(&s, st, len);
            int64_t own = P[k].prev16 * 240;
            CHECK_MSG(st[1] == own - P[k].push[pu] && len[0] == own - P[k].push[pu] &&
                      len[0] + len[1] == own + 3840, "prev %d push %d: start %ld",
                      P[k].prev16, pu, (long)st[1]);
        }

    /* Slots past the loop end do not sound: 64 bars stated, 32 played. */
    sc_song_demo(&s);
    s.chord_count = SC_MAX_CHORDS;
    for (int i = 0; i < SC_MAX_CHORDS; ++i) {
        s.chords[i] = s.chords[0];
        s.chords[i].length_16ths = 64;
    }
    CHECK(sc__chord_windows(&s, st, len) == SC_MAX_CHORDS);
    sum = 0;
    for (int i = 0; i < SC_MAX_CHORDS; ++i) {
        CHECK_MSG(len[i] == (i < 8 ? 15360 : 0), "slot %d len %ld", i, (long)len[i]);
        if (i < 8) CHECK(st[i] == i * 15360);
        sum += len[i];
    }
    CHECK(sum == 122880);
    /* the first slot's push takes the tail of the last sounding slot, not of slot 15 */
    s.chords[0].push = SC_PUSH_QUARTER;
    sc__chord_windows(&s, st, len);
    CHECK(st[0] == 122880 - 960 && len[0] == 15360 + 960 && len[7] == 15360 - 960);
    CHECK(len[15] == 0);
    /* the last sounding slot is cut at the loop end, and its cut length limits a push */
    s.chord_count = 3;
    s.chords[0].length_16ths = 510;
    sc__chord_windows(&s, st, len);
    CHECK(len[1] == 2 * 240 - 240 && len[2] == 0);
    CHECK(st[0] == 122880 - 240 && len[0] == 510 * 240 + 240);

    /* Empty slots are skipped: "previous" and "next" are sounding slots. */
    sc_song_demo(&s);
    s.chord_count = 3;
    s.chords[1].length_16ths = 0;
    s.chords[1].push = SC_PUSH_QUARTER;
    CHECK(sc__chord_windows(&s, st, len) == 3);
    CHECK(st[0] == 0 && len[0] == 3840 && len[1] == 0 && st[2] == 3840 && len[2] == 3840);
    s.chords[2].push = SC_PUSH_QUARTER;
    sc__chord_windows(&s, st, len);
    CHECK(len[0] == 3840 - 960 && len[1] == 0 && st[2] == 3840 - 960 && len[2] == 3840 + 960);
    /* one sounding slot among empty ones takes the whole loop, from its own tail */
    s.chords[0].length_16ths = 0;
    sc__chord_windows(&s, st, len);
    CHECK(len[0] == 0 && len[1] == 0 && st[2] == 3840 - 960 && len[2] == 3840);
    /* nothing sounds */
    s.chords[2].length_16ths = 0;
    CHECK(sc__chord_windows(&s, st, len) == 3);
    CHECK(len[0] == 0 && len[1] == 0 && len[2] == 0);

    /* loop clamp */
    sc_song_demo(&s);
    s.chord_count = SC_MAX_CHORDS;
    for (int i = 0; i < SC_MAX_CHORDS; ++i)
        s.chords[i].length_16ths = 64; /* 4 bars each: 64 bars total */
    CHECK(sc__song_total_ticks(&s) == (int64_t)SC_MAX_LOOP_BARS * 3840);

    /* two-bar pattern phase follows the loop bar */
    CHECK(sc__pattern_bar(0, 2) == 0 && sc__pattern_bar(3840, 2) == 1 &&
          sc__pattern_bar(7680 + 100, 2) == 0 && sc__pattern_bar(5000, 1) == 0);
}

int main(void)
{
    test_three_loops();
    test_hash();
    test_flags_and_helpers();
    test_voice_rules();
    test_timeline();
    return test_finish("test_seats");
}
