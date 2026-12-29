/* Pure parts of the Stage: who sits where, the layout, petals from a chord, the position
 * in the song, hits, and the block material's geometry. Plain C, no SDL. */
#include "block_shape.h"
#include "motion.h"
#include "stage_model.h"
#include "sc_internal.h"

#include <math.h>
#include <stdio.h>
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

static int approx(double a, double b, double eps) { return fabs(a - b) <= eps; }

static void lineup(sc_song *s, const uint8_t *roles, int n)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat_default(&s->seats[i], i < n ? roles[i] : (uint8_t)SC_SEAT_CHORDS);
        s->seats[i].enabled = i < n;
    }
}

static void test_players(void)
{
    CHECK(stage_player_for_role(SC_SEAT_CHORDS) == PLAYER_KEYS);
    CHECK(stage_player_for_role(SC_SEAT_BASS) == PLAYER_BASS);
    CHECK(stage_player_for_role(SC_SEAT_ARP) == PLAYER_ARP);
    CHECK(stage_player_for_role(SC_SEAT_LEAD) == PLAYER_LEAD);
    CHECK(stage_player_for_role(SC_SEAT_SECTION) == PLAYER_PAD);
    CHECK(stage_player_for_role(SC_SEAT_DRUMS) == PLAYER_DRUMS);
    CHECK(stage_player_for_role(200) == PLAYER_KEYS);

    /* every chair has its own seat for good */
    int seen = 0;
    for (int i = 0; i < STAGE_MAX_CHAIRS; ++i) {
        seen |= 1 << stage_chair_seat(i);
        CHECK(stage_seat_chair(stage_chair_seat(i)) == i);
    }
    CHECK(seen == 0xFF && stage_seat_chair(8) == -1);

    /* fill the chairs from the left, with roles that have nothing to do with the seats */
    static const uint8_t roles[8] = { SC_SEAT_DRUMS, SC_SEAT_BASS, SC_SEAT_SECTION, SC_SEAT_CHORDS,
                                      SC_SEAT_LEAD, SC_SEAT_ARP, SC_SEAT_LEAD, SC_SEAT_SECTION };
    static const int chairs_for[9] = { 4, 4, 4, 4, 4, 6, 6, 8, 8 };
    sc_song s;
    stage_chair c[STAGE_MAX_CHAIRS];
    sc_song_demo(&s);
    lineup(&s, roles, 8);
    for (int n = 0; n <= 8; ++n) {
        for (int i = 0; i < 8; ++i)
            s.seats[stage_chair_seat(i)].enabled = i < n;
        CHECK(stage_seat_players(&s, c) == chairs_for[n]);
        int ok = 1;
        for (int i = 0; i < 8; ++i)
            ok &= c[i].seat == stage_chair_seat(i) &&
                  (i < n ? c[i].state == CHAIR_PLAYING &&
                               c[i].kind == stage_player_for_role(roles[c[i].seat])
                         : c[i].state == CHAIR_EMPTY);
        CHECK(ok);
    }

    /* an emptied chair leaves a gap and nobody moves; muted ones stay */
    lineup(&s, roles, 8);
    s.seats[stage_chair_seat(1)].enabled = s.seats[stage_chair_seat(4)].enabled = 0;
    s.seats[stage_chair_seat(6)].enabled = s.seats[stage_chair_seat(7)].enabled = 0;
    s.seats[stage_chair_seat(2)].muted = 1;
    CHECK(stage_seat_players(&s, c) == 6);
    CHECK(c[1].state == CHAIR_EMPTY && c[4].state == CHAIR_EMPTY && c[2].state == CHAIR_MUTED);
    CHECK(c[0].state == CHAIR_PLAYING && c[3].state == CHAIR_PLAYING && c[5].state == CHAIR_PLAYING);

    /* live mutes come on top of the song, and an empty chair stays empty */
    for (int i = 0; i < 8; ++i) {
        s.seats[i].enabled = i != 5;
        s.seats[i].muted = i == 2;
    }
    stage_seat_players(&s, c);
    stage_mute_players(c, (1u << 0) | (1u << 5));
    for (int i = 0; i < 8; ++i)
        CHECK(c[i].state == (c[i].seat == 5 ? CHAIR_EMPTY
                                  : c[i].seat == 0 || c[i].seat == 2 ? CHAIR_MUTED : CHAIR_PLAYING));

    /* a style's own band fills four chairs, or five when it has a section */
    for (int k = 0; k < sc_style_count(); ++k) {
        sc_song_demo(&s);
        sc_song_apply_style(&s, k, 0, 1, false);
        s.seats[SC_SEAT_ARP].enabled = 0;
        CHECK(stage_seat_players(&s, c) == (sc_song_find_seat(&s, SC_SEAT_SECTION) < 0 ? 4 : 6));
    }
}

static void test_glide_and_walk(void)
{
    stage_layout a, b, l;
    stage_layout_compute(&a, 640, 480, 4);
    stage_layout_compute(&b, 640, 480, 8);
    CHECK(a.chair_x[4] > 640); /* chairs not shown wait beyond the edge */
    stage_layout_blend(&l, 640, 480, 4, 8, 0.0);
    CHECK(l.pitch == a.pitch && l.hit == a.hit && !memcmp(l.chair_x, a.chair_x, sizeof l.chair_x));
    CHECK(l.chairs == 8);
    stage_layout_blend(&l, 640, 480, 4, 8, 1.0);
    CHECK(!memcmp(&l, &b, sizeof l));
    int order = 1;
    for (int k = 0; k <= 10; ++k) {
        stage_layout_blend(&l, 640, 480, 8, 6, 0.1 * k);
        for (int i = 1; i < 8; ++i)
            order &= l.chair_x[i] > l.chair_x[i - 1];
    }
    CHECK(order && l.chairs == 6);

    /* the walk-on: left to right, all landed within the ceiling for interface motion */
    stage_model m;
    stage_init(&m);
    CHECK(stage_walk(&m, 0, 0.0) == 1.0);
    stage_walk_on(&m, 0xFFu, 1000.0);
    CHECK(stage_walk(&m, stage_chair_seat(0), 1000.0) == 0.0);
    CHECK(stage_walk(&m, stage_chair_seat(0), 1100.0) > stage_walk(&m, stage_chair_seat(1), 1100.0));
    CHECK(stage_walk(&m, stage_chair_seat(7), 1000.0 + T_XL) == 1.0);
    stage_walk_on(&m, 1u << 3, 2000.0); /* one alone, at once */
    CHECK(stage_walk(&m, 3, 2160.0) == 1.0 && stage_walk(&m, 0, 2000.0) == 1.0);
}

static void test_layout(void)
{
    static const int sizes[3][2] = { { 640, 480 }, { 720, 480 }, { 720, 720 } };
    for (int z = 0; z < 3; ++z)
        for (int n = 4; n <= 8; n += 2) {
            stage_layout l;
            int w = sizes[z][0], h = sizes[z][1];
            stage_layout_compute(&l, w, h, n);
            CHECK(l.chairs == n && l.hit > l.rest);
            /* centred, evenly spaced, inside the screen, no overlap at rest */
            CHECK(l.chair_x[0] + l.chair_x[n - 1] == w);
            int even = 1;
            for (int i = 1; i < n; ++i)
                even &= l.chair_x[i] - l.chair_x[i - 1] == l.pitch;
            CHECK(even);
            CHECK(l.pitch > l.rest);
            CHECK(l.chair_x[0] - l.hit / 2 >= 16);
            CHECK(l.number_y + 16 <= h && l.feet_y < l.number_y);
            /* a player at rest stays clear of the flower's inner row */
            CHECK((float)(l.feet_y - l.rest) > l.cy + 112.0f * l.scale);
        }
    stage_layout l;
    stage_layout_compute(&l, 640, 480, 6);
    CHECK(l.cx == 320.0f && l.cy == 208.0f && l.scale == 1.0f);
    CHECK(l.feet_y == 440 && l.number_y == 448 && l.pitch == 96 && l.rest == 56 && l.hit == 72);
    stage_layout_compute(&l, 640, 480, 4);
    CHECK(l.pitch == 144 && l.rest == 64 && l.hit == 84);
    stage_layout_compute(&l, 640, 480, 8);
    CHECK(l.pitch == 72 && l.rest == 44 && l.hit == 56);
    stage_layout_compute(&l, 720, 480, 8);
    CHECK(l.cx == 360.0f && l.pitch == 80);
    stage_layout_compute(&l, 720, 720, 8);
    CHECK(l.cx == 360.0f && l.cy == 328.0f && l.scale == 1.5f && l.feet_y == 680 && l.rest == 60);
}

static void set_chord(sc_chord *c, int degree, int seventh_auto, int accidental)
{
    sc_slot f;
    memset(&f, 0, sizeof f);
    memset(c, 0, sizeof *c);
    f.degree = (uint8_t)degree;
    f.seventh_auto = (uint8_t)seventh_auto;
    f.accidental = (uint8_t)accidental;
    sc_slot_pack(c->h, &f);
    c->top_tone = -1;
    c->length_16ths = 16;
}

static void test_flower(void)
{
    sc_song s;
    flower_spec f;
    sc_song_demo(&s); /* C major */
    s.chord_count = 8;
    for (int d = 0; d < 7; ++d)
        set_chord(&s.chords[d], d, d == 4, 0);
    set_chord(&s.chords[7], 6, 0, SC_ACC_FLAT);
    sc_song_compile(&s);

    stage_flower_spec(&s, 0, 1, &f); /* C: three petals, C E G */
    CHECK(f.petals == 3 && f.added == 0 && f.root == 0 && f.density == 1);
    CHECK(f.pc[0] == 0 && f.pc[1] == 4 && f.pc[2] == 7);
    stage_flower_spec(&s, 4, 2, &f); /* G7: four */
    CHECK(f.petals == 4 && f.density == 2 && f.root >= 0 && f.pc[f.root] == 7);

    static const int hue[8] = { HUE_HOME, HUE_AWAY, HUE_HOME, HUE_AWAY, HUE_TENSE, HUE_HOME,
                                HUE_TENSE, HUE_BORROWED };
    for (int i = 0; i < 8; ++i) {
        stage_flower_spec(&s, i, 0, &f);
        CHECK(f.hue == hue[i]);
    }

    /* richness fills outer pairs, one per added tone, never more than there are pairs, and
     * never changes the inner row */
    for (int r = 0; r < SC_RICHNESS_LEVELS; ++r) {
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            s.seats[i].richness = (uint8_t)r;
        for (int i = 0; i < 8; ++i) {
            int bits = 0;
            for (int k = 0; k < 12; ++k)
                bits += (s.frames[i].add_mask[r] >> k) & 1;
            stage_flower_spec(&s, i, 1, &f);
            CHECK(f.petals == s.frames[i].tone_count);
            CHECK(f.added == (bits < f.petals ? bits : f.petals));
        }
    }
    stage_flower_spec(&s, 0, 1, &f);
    CHECK(f.added > 0); /* the lushest C major does add something */
    stage_flower_spec(&s, 8, 1, &f);
    CHECK(f.petals == 0 && f.root == -1);
    stage_flower_spec(NULL, 0, 1, &f);
    CHECK(f.petals == 0);
}

static void test_position(void)
{
    sc_song s;
    stage_position p;
    sc_song_demo(&s); /* four bars */
    const double bar = SC_TICKS_PER_BAR_44;
    stage_position_at(&s, 0.0, &p);
    CHECK(p.chord == 0 && p.next == 1 && p.to_next == bar && p.since == 0.0);
    stage_position_at(&s, bar - 1.0, &p);
    CHECK(p.chord == 0 && approx(p.to_next, 1.0, 1e-6));
    stage_position_at(&s, bar, &p);
    CHECK(p.chord == 1 && p.since == 0.0);
    stage_position_at(&s, 3.5 * bar, &p);
    CHECK(p.chord == 3 && p.next == 0 && approx(p.to_next, 0.5 * bar, 1e-6));
    stage_position_at(&s, 9.25 * bar, &p); /* wraps */
    CHECK(p.loop > 0.0 && p.at >= 0.0 && p.at < p.loop); /* and says where in the loop that is */
    CHECK(fabs(9.25 * bar - p.at - p.loop * floor(9.25 * bar / p.loop)) < 1e-6);
    CHECK(p.chord == 1 && approx(p.since, 0.25 * bar, 1e-6));

    /* pushes: a chord starts early, also over the loop seam */
    s.chords[1].push = SC_PUSH_8TH;
    s.chords[0].push = SC_PUSH_QUARTER;
    stage_position_at(&s, bar - 481.0, &p);
    CHECK(p.chord == 0 && approx(p.to_next, 1.0, 1e-6));
    stage_position_at(&s, bar - 480.0, &p);
    CHECK(p.chord == 1 && p.since == 0.0);
    stage_position_at(&s, 4.0 * bar - 960.0, &p);
    CHECK(p.chord == 0 && approx(p.since, 0.0, 1e-6) && approx(p.to_next, bar + 480.0, 1e-6));
    stage_position_at(&s, 0.0, &p);
    CHECK(p.chord == 0 && approx(p.since, 960.0, 1e-6));

    /* longer than a loop can be: what begins after its end is never heard, so it is never next */
    sc_song_demo(&s);
    s.chords[0].length_16ths = s.chords[1].length_16ths = 16 * 16;
    stage_position_at(&s, 20.0 * bar, &p);
    CHECK(p.chord == 1 && p.next == 0 && p.to_next == 12.0 * bar);
    s.chords[1].length_16ths = 20 * 16; /* and one that reaches over the end is cut there */
    stage_position_at(&s, 31.0 * bar, &p);
    CHECK(p.chord == 1 && p.next == 0 && p.to_next == bar);
    stage_position_at(&s, 33.0 * bar, &p);
    CHECK(p.chord == 0 && p.since == bar);
    s.chords[0].length_16ths = 40 * 16;
    stage_position_at(&s, 5.0 * bar, &p);
    CHECK(p.chord == 0 && p.next == 0 && p.to_next == 27.0 * bar);

    /* any song: the chord that the engine plays, for as long as it plays it */
    static const uint16_t length[] = { 0, 1, 2, 8, 16, 24, 64, 200, 512 };
    unsigned r = 1;
    int wrong = 0;
    for (int k = 0; k < 3000; ++k) {
        int64_t start[SC_MAX_CHORDS], len[SC_MAX_CHORDS];
        s.chord_count = (uint8_t)(1 + k % 7);
        for (int i = 0; i < s.chord_count; ++i) {
            r = r * 1103515245u + 12345u;
            s.chords[i].length_16ths = length[(r >> 16) % 9u];
            s.chords[i].push = (uint8_t)((r >> 24) % 4u);
        }
        const int64_t total = sc__song_total_ticks(&s);
        const int n = sc__chord_windows(&s, start, len);
        for (int i = 0; i < n; ++i) {
            if (len[i] <= 0)
                continue;
            const double mid = (double)((start[i] + len[i] / 2) % total);
            stage_position_at(&s, mid, &p);
            wrong += p.chord != i || p.since != (double)(len[i] / 2) || p.to_next != (double)(len[i] - len[i] / 2) ||
                     len[p.next] <= 0 || start[p.next] != (start[i] + len[i]) % total;
        }
    }
    CHECK(!wrong);

    sc_song_demo(&s);
    s.chord_count = 1;
    stage_position_at(&s, 100.0, &p);
    CHECK(p.chord == 0 && p.next == 0);
    s.chord_count = 0;
    stage_position_at(&s, 0.0, &p);
    CHECK(p.chord == -1 && p.next == -1);
}

static int split_is(const char *sym, const char *a, const char *b, const char *c)
{
    char root[SC_SYMBOL_MAX], rest[SC_SYMBOL_MAX], bass[SC_SYMBOL_MAX];
    stage_split_symbol(sym, root, rest, bass);
    return !strcmp(root, a) && !strcmp(rest, b) && !strcmp(bass, c);
}

static void test_symbols(void)
{
    CHECK(split_is("Abmaj7", "Ab", "maj7", ""));
    CHECK(split_is("F#m7b5/E", "F#", "m7b5", "/E"));
    CHECK(split_is("C6/9", "C", "6/9", ""));
    CHECK(split_is("G", "G", "", ""));
    CHECK(split_is("", "", "", ""));
}

static void test_hits(void)
{
    const double beat = 500.0;
    CHECK(stage_hit(1000.0, 1000.0, beat) == 1.0);
    CHECK(stage_hit(999.0, 1000.0, beat) == 0.0);
    CHECK(approx(stage_hit(1125.0, 1000.0, beat), ease_decay(125.0, beat), 1e-12));
    CHECK(stage_hit(2000.0, 1000.0, beat) == 0.0); /* settles completely */

    stage_layout l;
    stage_layout_compute(&l, 640, 480, 6);
    CHECK(stage_player_size(&l, 0.0) == 56.0f && stage_player_size(&l, 1.0) == 72.0f);
    CHECK(stage_player_hop(0.0) == 0.0f && stage_player_hop(1.0) == 12.0f);
    CHECK(stage_pitch_height(20) == 0.0 && stage_pitch_height(120) == 1.0);
    CHECK(stage_pitch_height(72) > stage_pitch_height(48));
    CHECK(stage_burst(0.0) == 0.0 && approx(stage_burst(125.0), 24.0, 1e-9) &&
          stage_burst(250.0) == 0.0);

    /* the change: old petals are gone at 100 ms, new ones wait 60 and follow 30 apart, and
     * even six of them respect the ceiling for interface motion */
    CHECK(stage_petal_fold(0.0) == 1.0 && stage_petal_fold(100.0) == 0.0);
    CHECK(stage_petal_open(0, 60.0) == 0.0 && stage_petal_open(0, 220.0) == 1.0);
    CHECK(stage_petal_open(1, 90.0) == 0.0 && stage_petal_open(1, 91.0) > 0.0);
    CHECK(stage_open_length(6) <= T_XL);
    CHECK(stage_petal_open(5, stage_open_length(6)) == 1.0);
}

static sc_ui_event note(int seat, int pitch)
{
    sc_ui_event e;
    memset(&e, 0, sizeof e);
    e.type = SC_UI_NOTE_ON;
    e.seat = (uint8_t)seat;
    e.pitch = (uint8_t)pitch;
    e.velocity = 65535;
    return e;
}

static void test_events(void)
{
    static const uint8_t roles[4] = { SC_SEAT_BASS, SC_SEAT_DRUMS, SC_SEAT_CHORDS, SC_SEAT_ARP };
    sc_song s;
    stage_model m;
    sc_ui_event e;
    sc_song_demo(&s);
    lineup(&s, roles, 4);
    stage_init(&m);

    e = note(0, 36); /* seat 0 is the bass here: the disc, no petal */
    stage_event(&m, &e, &s, 100.0);
    CHECK(m.t_bass == 100.0 && m.t_seat[0] == 100.0 && m.t_pc[0] < 0.0);
    e = note(1, 38); /* drums touch neither */
    stage_event(&m, &e, &s, 110.0);
    CHECK(m.t_seat[1] == 110.0 && m.t_bass == 100.0 && m.t_pc[2] < 0.0);

    int before = m.copy_next; /* a strummed chord throws one copy, at its top voice */
    e = note(2, 60);
    stage_event(&m, &e, &s, 200.0);
    e = note(0, 40); /* another seat in between */
    stage_event(&m, &e, &s, 202.0);
    e = note(2, 67);
    stage_event(&m, &e, &s, 205.0);
    e = note(2, 64);
    stage_event(&m, &e, &s, 210.0);
    CHECK(m.t_pc[0] == 200.0 && m.t_pc[7] == 205.0 && m.t_pc[4] == 210.0);
    CHECK(m.copy_next == before + 2);
    CHECK(m.copy[before].pitch == 67 && m.copy[before].t == 200.0);

    s.seats[3].muted = 1;
    e = note(3, 72);
    stage_event(&m, &e, &s, 300.0);
    CHECK(m.t_seat[3] < 0.0);
    e.seat = 99;
    stage_event(&m, &e, &s, 300.0); /* ignored */
    stage_event(&m, &e, NULL, 300.0);

    memset(&e, 0, sizeof e);
    e.type = SC_UI_BEAT;
    stage_event(&m, &e, &s, 400.0);
    e.beat = 1;
    stage_event(&m, &e, &s, 900.0);
    CHECK(m.t_bar == 400.0 && m.t_beat == 900.0 && m.beats == 2);

    /* showing the same chord again changes nothing; another one starts the change */
    flower_spec a, b;
    sc_song_demo(&s);
    stage_flower_spec(&s, 0, 1, &a);
    stage_flower_spec(&s, 1, 1, &b);
    stage_show_chord(&m, 0, &a, 1000.0);
    CHECK(m.t_change == 1000.0 && m.old.petals == 0);
    stage_show_chord(&m, 0, &a, 1500.0);
    CHECK(m.t_change == 1000.0);
    stage_show_chord(&m, 1, &b, 2000.0);
    CHECK(m.t_change == 2000.0 && m.old.petals == a.petals && m.cur.petals == b.petals);
    b.style = 3; /* the same chord as another style's flower: the old one goes as what it was */
    stage_show_chord(&m, 1, &b, 3000.0);
    CHECK(m.t_change == 3000.0 && m.old.style == 0 && m.cur.style == 3);

    /* the hits of a fill are counted from its start, and what comes after it does not count */
    static const uint8_t drums[1] = { SC_SEAT_DRUMS };
    lineup(&s, drums, 1);
    e = note(0, 1);
    stage_event(&m, &e, &s, 3100.0);
    CHECK(m.fill_hits == 0);
    for (int round = 0; round < 2; ++round) {
        memset(&e, 0, sizeof e);
        e.type = SC_UI_FILL;
        e.pitch = 1;
        stage_event(&m, &e, &s, 3200.0);
        e = note(0, 1);
        for (int i = 0; i < 3; ++i)
            stage_event(&m, &e, &s, 3300.0 + 100.0 * i);
        CHECK(m.fill_hits == 3 && m.t_fill_hit[2] == 3500.0);
        memset(&e, 0, sizeof e);
        e.type = SC_UI_FILL;
        stage_event(&m, &e, &s, 3600.0);
        e = note(0, 1);
        stage_event(&m, &e, &s, 3700.0);
        CHECK(m.fill_hits == 3);
    }
}

static void test_levels(void)
{
    static const uint8_t roles[4] = { SC_SEAT_BASS, SC_SEAT_DRUMS, SC_SEAT_CHORDS, SC_SEAT_LEAD };
    sc_song s;
    stage_model m;
    stage_levels l, at;
    sc_ui_event e;
    sc_song_demo(&s);
    lineup(&s, roles, 4);
    stage_init(&m);
    stage_levels_at(&m, &s, 0u, 0.0, 500.0, &l);
    CHECK(l.bass == 0.0f && l.drums == 0.0f && l.chords == 0.0f && l.loudest == 0.0f);
    stage_levels_at(&m, NULL, 0u, 0.0, 500.0, &l);
    CHECK(l.loudest == 0.0f);

    e = note(0, 36);
    stage_event(&m, &e, &s, 100.0);
    e = note(2, 60);
    e.velocity = 65535 / 4;
    stage_event(&m, &e, &s, 100.0);
    e = note(3, 72);
    e.velocity = 65535 / 2;
    stage_event(&m, &e, &s, 100.0);
    stage_levels_at(&m, &s, 0u, 100.0, 500.0, &l); /* by role, not by seat */
    CHECK(l.bass == 1.0f && l.drums == 0.0f);
    CHECK(approx((double)l.chords, 0.25, 1e-3) && approx((double)l.loudest, 0.5, 1e-3));
    stage_levels_at(&m, &s, 1u << 3, 100.0, 500.0, &l); /* the lead muted: the chords lead */
    CHECK(l.loudest == l.chords);
    stage_levels_at(&m, &s, 0u, 225.0, 500.0, &at);
    CHECK(at.bass < 1.0f && at.bass > 0.0f);

    memset(&at, 0, sizeof at); /* follows without passing, and arrives */
    stage_levels_follow(&at, &l, 0.0);
    CHECK(at.bass == 0.0f);
    stage_levels_follow(&at, &l, STAGE_LEVEL_MS);
    CHECK(at.bass > 0.6f && at.bass < 0.7f);
    stage_levels_follow(&at, &l, 1000.0);
    CHECK(approx((double)at.bass, 1.0, 1e-3) && approx((double)at.chords, (double)l.chords, 1e-3));
}

/* ---- Block geometry -------------------------------------------------------------- */

static long area(const block_rect *q, int n)
{
    long s = 0;
    for (int i = 0; i < n; ++i)
        s += (long)q[i].w * q[i].h;
    return s;
}

static int overlap(const block_rect *q, int n)
{
    for (int i = 0; i < n; ++i)
        for (int j = i + 1; j < n; ++j)
            if (q[i].x < q[j].x + q[j].w && q[j].x < q[i].x + q[i].w && q[i].y < q[j].y + q[j].h &&
                q[j].y < q[i].y + q[i].h)
                return 1;
    return 0;
}

static long rows_area(const block_rows *r)
{
    long s = 0;
    for (int i = 0; i < r->n; ++i)
        s += (long)(r->b[i] - r->a[i]) * r->cell;
    return s;
}

static void test_blocks(void)
{
    static block_rect q[BLOCK_MAX_RECTS];
    block_rows r;
    block_style st;
    memset(&st, 0, sizeof st);

    const float sq[8] = { 8, 8, 72, 8, 72, 72, 8, 72 };
    block_cover(sq, 4, 4, &r);
    CHECK(r.n == 16 && r.y0 == 8 && r.a[0] == 8 && r.b[15] == 72);
    st.tiers = 1;
    CHECK(block_fill(&r, &st, q, BLOCK_MAX_RECTS) == 1); /* flat square: one rectangle */
    CHECK(q[0].w == 64 && q[0].h == 64 && q[0].shade == SHADE_MID);
    st.tiers = 3;
    int n = block_fill(&r, &st, q, BLOCK_MAX_RECTS);
    CHECK(n < 80 && area(q, n) == 64 * 64 && !overlap(q, n));
    CHECK(q[0].shade == SHADE_LIGHT); /* lit along the top */
    st.step = 1;                      /* struck: nothing stays dark */
    n = block_fill(&r, &st, q, BLOCK_MAX_RECTS);
    int dark = 0;
    for (int i = 0; i < n; ++i)
        dark += q[i].shade == SHADE_DARK;
    CHECK(dark == 0);

    st.step = 0; /* the notch is as wide as asked and two cells deep */
    st.notch = 0.5f;
    n = block_fill(&r, &st, q, BLOCK_MAX_RECTS);
    CHECK(area(q, n) == 64 * 64 - 32 * 8 && !overlap(q, n));
    st.notch = 0.0f;

    n = block_edge(&r, q, BLOCK_MAX_RECTS);
    CHECK(area(q, n) == 64 * 64 - 56 * 56 && !overlap(q, n) && n <= 4);
    n = block_grow(&r, 4, q, BLOCK_MAX_RECTS);
    CHECK(area(q, n) == 72 * 72 && !overlap(q, n));

    /* a leaning petal-like shape: every fill covers the rows exactly */
    const float leaf[12] = { 10, 60, 30, 20, 70, 5, 82, 12, 60, 45, 20, 68 };
    block_cover(leaf, 6, 4, &r);
    CHECK(r.n > 10);
    st.axis = 1;
    st.bx = 10; st.by = 64; st.tx = 80; st.ty = 8;
    long lit = -1; /* the light core grows towards the tip and stays inside */
    for (int k = 0; k <= 2; ++k) {
        st.reach = 0.5f * (float)k;
        n = block_fill(&r, &st, q, BLOCK_MAX_RECTS);
        CHECK(area(q, n) == rows_area(&r) && !overlap(q, n));
        long now = 0;
        for (int i = 0; i < n; ++i)
            if (q[i].shade == SHADE_LIGHT)
                now += (long)q[i].w * q[i].h;
        CHECK(now > lit);
        lit = now;
    }
    n = block_edge(&r, q, BLOCK_MAX_RECTS);
    CHECK(area(q, n) < rows_area(&r) && !overlap(q, n));
    n = block_grow(&r, 4, q, BLOCK_MAX_RECTS);
    CHECK(area(q, n) > rows_area(&r) && !overlap(q, n));

    /* nothing to cover, and a list that is too short */
    const float dot[6] = { 1, 1, 1.2f, 1, 1, 1.2f };
    block_cover(dot, 3, 4, &r);
    CHECK(r.n == 0 && block_fill(&r, &st, q, 8) == 0 && block_grow(&r, 4, q, 8) == 0);
    block_cover(sq, 4, 4, &r);
    st.axis = 0;
    CHECK(block_fill(&r, &st, q, 5) <= 5);
}

/* The strip of letters: the bar that is heard, not the chord. */
static void test_form(void)
{
    static sc_song s;
    stage_form f;
    const double bar = SC_TICKS_PER_BAR_44;
    sc_song_demo(&s);
    s.chord_count = 8;
    for (int i = 0; i < 8; ++i) {
        s.chords[i] = s.chords[i % 4];
        s.chords[i].length_16ths = 16;
    }
    stage_form_at(&s, 3.0 * bar, &f);
    CHECK(f.count == 0);
    stage_form_at(NULL, 0.0, &f);
    CHECK(f.count == 0);
    s.chords[0].section = s.chords[6].section = 1;
    s.chords[2].section = 2;
    s.chords[2].push = SC_PUSH_QUARTER;
    for (int loop = 0; loop < 3; ++loop)
        for (int k = 0; k < 8 * 16; ++k) {
            const int b = k / 16;
            stage_form_at(&s, (loop * 8 + k / 16.0) * bar, &f);
            CHECK(f.count == 3 && f.letter[0] == 'A' && f.letter[1] == 'B' && f.letter[2] == 'A');
            CHECK(f.now == (b < 2 ? 0 : b < 6 ? 1 : 2));
            CHECK(f.next == (b == 1 ? 1 : b == 5 ? 2 : b == 7 ? 0 : -1));
            CHECK(approx(f.beat, (k % 4) / 4.0, 1e-9));
        }
    s.chords[6].section = 0;
    s.chords[7].section = 1; /* a part of one bar: no form, no strip */
    stage_form_at(&s, 0.0, &f);
    CHECK(f.count == 0);
}

int main(void)
{
    test_form();
    test_players();
    test_glide_and_walk();
    test_layout();
    test_flower();
    test_position();
    test_symbols();
    test_hits();
    test_events();
    test_levels();
    test_blocks();
    printf("test_stage: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
