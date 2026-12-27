/* A held chord is planned the short way: bars that come to the same are copied (sc_band_plan_build_same).
 * Here the long way is the measure, the one every song takes (sc_hold.plain). The two plans are the same to
 * the note for every pattern, figure and length of loop, and so is every sample, whatever is pressed, let
 * go or posted in between and in whatever blocks. So they are for every style in every feel.
 *
 * Built three times (CMakeLists.txt): with the band's tables, with the test style that has tied basses,
 * pedals and octaves (HOLD_PARTS, parts_tables.h), and with every chords pattern played in blocks
 * (HOLD_BLOCKS, open_tables.h). */
#include "test_util.h"
#include "sc_bench.h"
#include "sc_internal.h"
#include <math.h>
#ifdef HOLD_PARTS
#include "parts_tables.h"
#endif
#ifdef HOLD_BLOCKS
#include "open_tables.h"
#endif

#define RATE 48000u

static int g_all;

static uint32_t g_dice;
static uint32_t dice(uint32_t n) /* 0..n-1 */
{
    g_dice = g_dice * 1664525u + 1013904223u;
    return (uint32_t)((uint64_t)(g_dice ^ g_dice >> 15) * n >> 32);
}

/* sc_feel.pattern of the k-th chords pattern and bass figure there is; 0 is the placeholder. */
#ifdef HOLD_PARTS
#define COMPS (COMP_END - COMP_HOLD + 1)
#define FIGURES (BASS_END - BASS_TIE + 1)
static uint8_t comp_no(uint32_t k) { return (uint8_t)(k ? COMP_HOLD + k : 0); }
static uint8_t figure_no(uint32_t k) { return (uint8_t)(k ? BASS_TIE + k : 0); }
#else
#define COMPS (SC_BAND_COMP_COUNT + 1)
#define FIGURES (SC_BAND_BASS_COUNT + 1)
static uint8_t comp_no(uint32_t k) { return (uint8_t)k; }
static uint8_t figure_no(uint32_t k) { return (uint8_t)k; }
#endif

/* ---- Songs and chords ------------------------------------------------------------------------------- */

static sc_held_chord any_chord(void)
{
    sc_slot f;
    sc_held_chord c;
    memset(&f, 0, sizeof f);
    memset(&c, 0, sizeof c);
    f.degree = (uint8_t)dice(7);
    f.accidental = (uint8_t)(dice(6) ? 0 : dice(3));
    f.triad_explicit = dice(3) == 0;
    f.triad = (uint8_t)dice(SC_TRIAD_COUNT);
    f.seventh_auto = dice(2) == 0;
    f.seventh = (uint8_t)dice(SC_SEV_COUNT);
    f.tensions = (uint8_t)(dice(2) ? 0 : 1u << dice(8) | 1u << dice(8));
    f.bass_iv = (uint8_t)(dice(4) ? 0 : dice(12));
    sc_slot_pack(c.h, &f);
    c.key_root = (uint8_t)dice(12);
    c.key_mode = (uint8_t)dice(SC_MODE_COUNT);
    return c;
}

/* A loop of `sixteenths` in chords of all lengths, some of them pushed. */
static void any_chords(sc_song *s, int sixteenths)
{
    s->chord_count = 0;
    while (sixteenths > 0) {
        sc_chord *k = &s->chords[s->chord_count];
        const int slots = SC_MAX_CHORDS - s->chord_count, least = (sixteenths + slots - 1) / slots;
        int len = dice(3) ? 16 : 1 + (int)dice(40);
        len = len < least ? least : len > sixteenths ? sixteenths : len;
        memset(k, 0, sizeof *k);
        memcpy(k->h, any_chord().h, sizeof k->h);
        k->top_tone = (int8_t)(dice(4) ? -1 : 0);
        k->top_octave = 4;
        k->push = (uint8_t)(dice(3) ? SC_PUSH_NONE : dice(4));
        k->length_16ths = (uint16_t)len;
        s->chord_count++;
        sixteenths -= len;
    }
    sc_song_compile(s);
}

static int bass_seat(const sc_song *s)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (s->seats[i].role == SC_SEAT_BASS)
            return i;
    return 0;
}

/* ---- Plans ------------------------------------------------------------------------------------------ */

static bool same_line(const sc_band_bass_plan *a, const sc_band_bass_plan *b)
{
    bool same = a->count == b->count;
    for (int i = 0; i < a->count && same; ++i) { /* not by bytes: there is padding */
        const sc_band_bass_note *x = &a->note[i], *y = &b->note[i];
        same = x->tick == y->tick && x->length == y->length && x->pitch == y->pitch && x->tier == y->tier &&
               x->hold == y->hold && x->slide == y->slide && x->slide_len == y->slide_len && x->joins == y->joins;
    }
    return same;
}

/* Somebody plays the placeholder, or the pads keep clear of it: else the short way leaves it out. */
static bool reads_placeholder(const sc_song *s, const sc_band_plan *a)
{
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        const uint8_t role = s->seats[p].role;
        if (a->seat[p].play == SC_BAND_PLAY_PLACEHOLDER &&
            (p == sc_song_find_seat(s, SC_SEAT_CHORDS) ||
             (s->seats[p].enabled && (role == SC_SEAT_CHORDS || role == SC_SEAT_BASS || role == SC_SEAT_ARP))))
            return true;
    }
    return false;
}

static long g_placeholders;

/* NULL, or what differs. */
static const char *plan_diff(const sc_song *s, const sc_band_plan *a, const sc_band_plan *b)
{
    if (reads_placeholder(s, a)) {
        ++g_placeholders;
        if (memcmp(&a->placeholder, &b->placeholder, sizeof a->placeholder)) return "placeholder";
    }
    if (a->tl.count != b->tl.count || a->tl.total_ticks != b->tl.total_ticks) return "timeline";
    for (int i = 0; i < a->tl.count; ++i) {
        const sc_band_window *x = &a->tl.win[i], *y = &b->tl.win[i];
        if (x->start != y->start || x->end != y->end || x->slot_start != y->slot_start ||
            x->slot_end != y->slot_end || x->slot != y->slot || x->flags != y->flags)
            return "window";
    }
    if (a->bass_count != b->bass_count || memcmp(a->bass_seed, b->bass_seed, sizeof a->bass_seed) ||
        memcmp(a->bass_figure, b->bass_figure, sizeof a->bass_figure) ||
        memcmp(a->bass_bare, b->bass_bare, sizeof a->bass_bare) || a->lift != b->lift ||
        a->min_length != b->min_length || a->swing != b->swing)
        return "head";
    for (int i = 0; i < a->bass_count; ++i)
        if (!same_line(&a->bass[i], &b->bass[i])) return "bass line";
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        const sc_band_seat_plan *x = &a->seat[p], *y = &b->seat[p];
        if (s->seats[p].role == SC_SEAT_DRUMS || s->seats[p].role == SC_SEAT_LEAD)
            continue; /* they do not follow the chord */
        if (x->play != y->play || x->index != y->index || x->keys != y->keys || x->vel_pct != y->vel_pct ||
            x->varied != y->varied || x->second != y->second || x->shift != y->shift || x->drone != y->drone ||
            x->turned != y->turned || x->arps != y->arps)
            return "seat";
        if (memcmp(x->variant, y->variant, sizeof x->variant)) return "variants";
        for (int i = 0; i < SC_MAX_CHORDS; ++i)
            if (x->voicing[i].count != y->voicing[i].count ||
                memcmp(x->voicing[i].midi, y->voicing[i].midi, x->voicing[i].count))
                return "voicings";
        if (memcmp(&x->take, &y->take, sizeof x->take)) return "moves";
        if (memcmp(&x->touch, &y->touch, sizeof x->touch)) return "touch";
    }
    return NULL;
}

static sc_hold g_long, g_short;
static long g_plans, g_landed; /* what has been compared */

static void compare(const sc_song *s, const char *what, int k)
{
    const sc_held_chord c = any_chord();
    g_long.plain = 1;
    sc__hold_plan(&g_long, 0, s, &c);
    sc__hold_plan(&g_short, 0, s, &c);
    CHECK(g_short.plan[0].tl.same && !g_long.plan[0].tl.same);
    CHECK_MSG(!memcmp(g_long.song[0].frames, g_short.song[0].frames, sizeof g_long.song[0].frames) &&
                  g_long.song[0].frames_sig == g_short.song[0].frames_sig, "%s %d: frames", what, k);
    const char *d = plan_diff(s, &g_long.plan[0], &g_short.plan[0]);
    CHECK_MSG(d == NULL, "%s %d, %d 16ths, chord %02x %02x %02x %02x: %s", what, k,
              (int)(sc__song_total_ticks(s) / SC_TICKS_PER_16), c.h[0], c.h[1], c.h[2], c.h[3], d ? d : "");
    ++g_plans;
}

/* Everything a plan reads and a style may not have. */
static void any_band(sc_song *s)
{
    static const uint8_t busy[] = { 20, 50, 80, 50, SC_BUSY_BARE };
    const uint8_t all = busy[dice(5)];
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat *st = &s->seats[i];
        st->feel.busy = dice(4) ? all : busy[dice(5)];
        st->richness = (uint8_t)dice(SC_RICHNESS_LEVELS);
        st->feel.voicing = (uint8_t)(dice(2) ? 0 : dice(8));
        st->patch.engine = (uint8_t)dice(SC_ENGINE_COUNT);
        if (dice(3) == 0)
            st->take_seed = g_dice;
        if (dice(12) == 0)
            st->enabled = !st->enabled;
    }
    any_chords(s, dice(4) ? 16 * (1 + (int)dice(SC_MAX_LOOP_BARS)) : 1 + (int)dice(16 * SC_MAX_LOOP_BARS));
}

static void check_plans(void)
{
    sc_song s;
    const int rounds = g_all ? 24 : 2;
    g_dice = 1;
#ifdef HOLD_PARTS
    for (int k = PARTS_STYLE; k <= PARTS_STYLE; ++k)
#else
    for (int k = 0; k < sc_style_count(); ++k)
#endif
        for (int f = 0; f < sc_style_feel_count(k); ++f)
            for (int r = 0; r < rounds; ++r) {
                sc_song_demo(&s);
                CHECK(sc_song_apply_style(&s, k, f, (int)dice(3), dice(2) == 0));
                sc_song_set_take(&s, dice(2) ? dice(1000) : 0);
                any_chords(&s, 16 * (1 + (int)dice(SC_MAX_LOOP_BARS)));
                compare(&s, sc_style_id(k), f);
                any_band(&s);
                compare(&s, sc_style_id(k), f);
            }
    for (int k = 0; k < COMPS || k < FIGURES; ++k)
        for (int r = 0; r < 4 * rounds; ++r) { /* each pattern in every seat that has it, each bass figure */
            sc_bench_song(&s, SC_BENCH_MIXED);
            any_band(&s);
            for (int i = 0; i < SC_MAX_SEATS; ++i) {
                sc_seat *st = &s.seats[i];
                if (st->role == SC_SEAT_BASS)
                    st->feel.pattern = figure_no((uint32_t)(k % FIGURES));
                if (st->role == SC_SEAT_CHORDS || st->role == SC_SEAT_ARP)
                    st->feel.pattern = comp_no(i == r % 3 * 3 ? (uint32_t)(k % COMPS) : dice(COMPS));
                if (st->role == SC_SEAT_SECTION)
                    st->feel.pattern = (uint8_t)dice(4);
            }
            compare(&s, "pattern", k);
        }
    for (int n = 1; n <= 16 * SC_MAX_LOOP_BARS; n += g_all ? 1 : 7) { /* every length of loop */
        sc_bench_song(&s, SC_BENCH_MIXED);
        sc_song_set_take(&s, (uint32_t)n % 5u);
        s.seats[bass_seat(&s)].feel.pattern = figure_no((uint32_t)n % FIGURES);
        any_chords(&s, n);
        compare(&s, "length", n);
    }
    CHECK(g_placeholders > 0 && g_placeholders < g_plans);
    printf("%ld plans compared, %ld with the placeholder\n", g_plans, g_placeholders);
}

/* ---- Sound ------------------------------------------------------------------------------------------ */

#define MOVES 400
typedef struct script { sc_cmd c[MOVES]; int n; } script;

static sc_cmd *add(script *k, int64_t at, uint8_t type)
{
    sc_cmd *c = &k->c[k->n < MOVES - 1 ? k->n++ : k->n];
    memset(c, 0, sizeof *c);
    c->type = type;
    c->frame = (uint64_t)at;
    return c;
}

/* Presses and releases from a frame to two bars apart, over one another, with the odd song on the way. */
static void any_script(script *k, const sc_song *s, const sc_song *other, int64_t frames)
{
    const int64_t beat = sc__tick_frames(s, RATE, SC_PPQ);
    bool own = true;
    k->n = 0;
    for (int64_t at = 1 + dice((uint32_t)beat); at < frames && k->n < MOVES - 2;) {
        const uint32_t what = dice(20);
        if (what < 12) {
            const sc_held_chord c = any_chord();
            sc_cmd *m = add(k, at, SC_CMD_HOLD_CHORD);
            memcpy(m->u.hold.h, c.h, sizeof c.h);
            m->u.hold.key_root = c.key_root;
            m->u.hold.key_mode = c.key_mode;
            m->u.hold.late_ms = (uint8_t)(dice(4) ? SC_LATE_MS : 0);
            m->u.hold.pressed = dice(2) ? at - (int64_t)dice((uint32_t)(at < 2000 ? at : 2000)) : 0;
        } else if (what < 18) {
            add(k, at, SC_CMD_RELEASE_CHORD);
        } else {
            add(k, at, SC_CMD_SONG)->u.song = own ? other : s;
            own = !own;
        }
        const uint32_t far = dice(6);
        at += 1 + (far == 0 ? dice(300) : far < 3 ? dice((uint32_t)beat / 2) : far < 5 ? dice((uint32_t)beat * 2)
                                                                                       : dice((uint32_t)beat * 8));
    }
}

/* `block` 0: a different size every time. */
static float *play(const sc_song *s, const script *k, int64_t frames, uint32_t block, bool plain,
                   const sc_print *print)
{
    float *x = malloc(sizeof(float) * 2 * (size_t)frames);
    if (!x) exit(2);
    test_engine t = te_make(RATE, 1024u);
    t.e->hold.plain = plain;
    te_post_song(&t, s);
    if (print) {
        sc_cmd c;
        memset(&c, 0, sizeof c);
        c.type = SC_CMD_PRINT;
        c.u.print = *print;
        CHECK(sc_engine_post(t.e, &c));
    } else {
        te_post(&t, SC_CMD_PLAY);
    }
    uint32_t roll = 7;
    int next = 0;
    for (int64_t at = 0; at < frames;) {
        roll = roll * 1103515245u + 12345u;
        uint32_t len = block ? block : 1u + (roll >> 16) % 1000u;
        if (len > frames - at) len = (uint32_t)(frames - at);
        while (next < k->n && (int64_t)k->c[next].frame < at + (int64_t)len)
            CHECK(sc_engine_post(t.e, &k->c[next++]));
        sc_engine_render(t.e, x + 2 * at, len);
        at += len;
    }
    g_landed += t.e->hold.ids;
    te_free(&t);
    return x;
}

/* `within` is 0, every sample the same, but for the one case check_feels names. */
static void compare_near(const float *a, const float *b, int64_t frames, const char *what, int engine, int bars,
                         uint32_t block, float within)
{
    int64_t i = 0;
    while (i < 2 * frames && fabsf(a[i] - b[i]) <= within) ++i;
    CHECK_MSG(i == 2 * frames, "%s, engine %d, %d 16ths, block %u: differs from frame %lld", what, engine, bars,
              block, (long long)i / 2);
}

static void compare_sound(const float *a, const float *b, int64_t frames, const char *what, int engine, int bars,
                          uint32_t block)
{
    compare_near(a, b, frames, what, engine, bars, block, 0.0f);
}

/* The benchmark's band has rolls, percussion, glides, a drone, a second part, the fast arpeggio, pump and
 * swell; every other time the bass plays another figure. What is dear and has nothing to do with notes is
 * left out. */
static void crowded(sc_song *s, int engine, int k)
{
    sc_bench_song(s, (sc_bench_variant)engine);
#ifdef HOLD_PARTS
    s->seats[bass_seat(s)].feel.pattern = figure_no(1u + (uint32_t)k % (FIGURES - 1u));
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (s->seats[i].role == SC_SEAT_CHORDS || s->seats[i].role == SC_SEAT_ARP)
            s->seats[i].feel.pattern = comp_no(1u + (uint32_t)(k + i) % (COMPS - 1u));
#else
    if (k % 2)
        s->seats[bass_seat(s)].feel.pattern = figure_no(1u + dice(FIGURES - 1u));
#endif
    s->tape = s->vinyl = 0;
    s->width = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        s->seats[i].room = s->seats[i].tone = s->seats[i].sweep = 0;
        s->seats[i].patch.ensemble = 0;
    }
}

static void check_sound(int engine)
{
    static const int length[] = { 16, 32, 3 * 16, 4 * 16, 7 * 16 + 5, 8 * 16, 16 * 16, 23 * 16, 32 * 16 };
    static const uint32_t blocks[] = { 64u, 1024u, 0u };
    static script k;
    sc_song s, other;
    char what[64];
    for (int i = 0; i < 9; ++i) {
        if (!g_all && i != engine && i != engine + 4)
            continue;
        g_dice = 77u * (uint32_t)engine + (uint32_t)i;
        crowded(&s, engine, i + engine);
#ifdef HOLD_PARTS
        const int style = PARTS_STYLE;
#else
        const int style = (int)dice((uint32_t)sc_style_count());
#endif
        if (i % 3 == 2) { /* or a band as the application has it */
            sc_song_demo(&s);
            CHECK(sc_song_apply_style(&s, style, 0, (int)dice(3), false));
            sc_song_set_engine(&s, (uint8_t)engine);
            CHECK(sc_song_apply_style_sounds(&s, style));
        }
        sc_song_set_take(&s, dice(2) ? dice(99) : 0);
        any_chords(&s, length[i]);
        other = s;
        sc_song_set_take(&other, 1 + dice(99));
        other.key_root = (uint8_t)((s.key_root + 5) % 12);
        any_chords(&other, length[(i + 4) % 9]);
        const int64_t bar = sc__tick_frames(&s, RATE, SC_TICKS_PER_BAR);
        const int64_t loop = (int64_t)sc_song_loop_frames(&s, RATE);
        const int64_t frames = (g_all ? loop : loop < 6 * bar ? loop : 6 * bar) + 4 * bar;
        any_script(&k, &s, &other, frames);
        float *a = play(&s, &k, frames, 256, true, NULL), *b = play(&s, &k, frames, 256, false, NULL);
        CHECK(buf_peak(a, (size_t)(2 * frames)) > 0.01f);
        compare_sound(a, b, frames, "the long way", engine, length[i], 256);
        free(b);
        for (int j = i % 3; j < 3; j += g_all ? 1 : 3) {
            b = play(&s, &k, frames, blocks[j], false, NULL);
            snprintf(what, sizeof what, "another block size (%d moves)", k.n);
            compare_sound(a, b, frames, what, engine, length[i], blocks[j]);
            free(b);
        }
        free(a);
        if (i != engine)
            continue;
        sc_print p; /* and a live print */
        sc_print_default(&p);
        p.loops = 2;
        a = play(&s, &k, frames, 256, true, &p);
        b = play(&s, &k, frames, 333, false, &p);
        compare_sound(a, b, frames, "a print the long way", engine, length[i], 333);
        free(a);
        free(b);
    }
}

#if !defined HOLD_PARTS && !defined HOLD_BLOCKS
/* Every style in every feel, as the application has it: its own chords, sounds, pump and swell. */
static void check_feels(void)
{
    static script k;
    static sc_song s, other;
    int heard = 0, no = 0;
    for (int style = 0; style < sc_style_count(); ++style)
        for (int feel = 0; feel < sc_style_feel_count(style); ++feel, ++no) {
            char what[64];
            const int engine = no % SC_ENGINE_COUNT;
            g_dice = 500u + (uint32_t)no;
            for (int tier = 0; tier < SC_TIER_COUNT; ++tier) { /* the plans at every density, over the whole loop */
                sc_song_demo(&s);
                CHECK(sc_song_apply_style_prog(&s, sc_style_prog_opening(style, feel), true));
                CHECK(sc_song_apply_style(&s, style, feel, tier, false));
                sc_song_set_engine(&s, (uint8_t)engine);
                CHECK(sc_song_apply_style_sounds(&s, style));
                sc_song_set_take(&s, dice(2) ? dice(99) : 0);
                sc_song_compile(&s);
                snprintf(what, sizeof what, "%s, tier %d, feel", sc_style_id(style), tier);
                for (int i = 0; i < (g_all ? 8 : 1); ++i)
                    compare(&s, what, feel);
                if (tier == SC_TIER_GROOVE)
                    other = s;
            }
            if (!g_all && no % 12)
                continue;
            s = other; /* and what is heard, with the next feel coming in now and then */
            sc_song_apply_style(&other, style, (feel + 1) % sc_style_feel_count(style), SC_TIER_GROOVE, false);
            CHECK(sc_song_apply_style_sounds(&other, style));
            const int64_t frames = 6 * sc__tick_frames(&s, RATE, SC_TICKS_PER_BAR);
            any_script(&k, &s, &other, frames);
            float *a = play(&s, &k, frames, 256, true, NULL), *b = play(&s, &k, frames, 0u, false, NULL);
            CHECK(buf_peak(a, (size_t)(2 * frames)) > 0.01f);
            snprintf(what, sizeof what, "%s, feel %d, the long way", sc_style_id(style), feel);
            /* Going from this feel, the player on the arp's chair leaves and comes back. The 8-bit character of a
             * seat stands still from the end of the span in which it leaves the mix, so what is left in its
             * output filter then depends on the block: under a millionth of full scale. */
            const bool leaves = style == SC_BAND_STYLE_electro && feel == 0 && engine == SC_ENGINE_CHIP;
            compare_near(a, b, frames, what, engine, (int)(sc__song_total_ticks(&s) / SC_TICKS_PER_16), 0u,
                         leaves ? 1.0e-6f : 0.0f);
            free(a);
            free(b);
            ++heard;
        }
    printf("%d feels planned, %d heard\n", no, heard);
}
#endif

int main(int argc, char **argv)
{
    (void)argv;
    g_all = argc > 1;
#ifdef HOLD_BLOCKS
    open_tables_reset();
    for (int k = 0; k < SC_BAND_COMP_COUNT; ++k)
        open_comp_flags(k, (unsigned char)(SC_BAND_PAT_PARALLEL | (k % 2 ? SC_BAND_PAT_CONSTANT : 0)));
#endif
    check_plans();
    for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine)
        check_sound(engine);
#if !defined HOLD_PARTS && !defined HOLD_BLOCKS
    check_feels();
#endif
    CHECK(g_landed > 100);
    return test_finish("test_hold_plan");
}
