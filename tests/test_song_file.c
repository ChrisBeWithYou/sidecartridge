/* Songs as files: nothing is lost on the way, the audio is the same to the last bit, anything at all
 * may be in a file, and a file that is there is never damaged.
 *
 *   test_song_file [PATH_OF_SC_RENDER]   with it (native builds) it renders more and tries the program */
#include "song_file.h"
#include "sc_rng.h"
#include "test_util.h"

#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#define drop_dir(p) _rmdir(p)
#else
#include <sys/stat.h>
#include <unistd.h>
#define make_dir(p) mkdir(p, 0777)
#define drop_dir(p) rmdir(p)
#endif

#define RATE 32000u
static char g_text[SONG_TEXT_MAX], g_again[SONG_TEXT_MAX];
static song_report g_rep;

static uint32_t rnd(uint32_t seed, uint32_t n) { return sc_note_hash(seed, 0, n, 0, 77); }

/* Everything but the padding. */
static bool same_song(const sc_song *a, const sc_song *b)
{
    bool same = memcmp(a, b, offsetof(sc_song, swing_ease) + 1) == 0 && a->seed == b->seed &&
                memcmp(a->chords, b->chords, sizeof a->chords) == 0 && a->frames_sig == b->frames_sig &&
                memcmp(a->frames, b->frames, sizeof a->frames) == 0;
    const size_t from = offsetof(sc_seat, level), to = offsetof(sc_seat, spread) + 1;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        const sc_seat *x = &a->seats[i], *y = &b->seats[i];
        same = same && memcmp(&x->patch, &y->patch, sizeof x->patch) == 0 &&
               memcmp(&x->feel, &y->feel, sizeof x->feel) == 0 &&
               memcmp((const char *)x + from, (const char *)y + from, to - from) == 0;
    }
    return same;
}

/* A hash of the first `frames` of a song, drums and all; 0 if a sample is not a number. */
static uint64_t sound_of(test_engine *t, const sc_song *song, uint32_t frames)
{
    float b[2 * 256];
    uint64_t h = 1469598103934665603ull;
    const sc_config cfg = { RATE, 256 };
    t->e = sc_engine_init(t->mem, sc_engine_size(&cfg), &cfg);
    te_post_song(t, song);
    te_post(t, SC_CMD_PLAY);
    for (uint32_t done = 0; done < frames; done += 256) {
        sc_engine_render(t->e, b, 256);
        if (!buf_finite(b, 512))
            return 0;
        for (int i = 0; i < 512; ++i) {
            uint32_t bits;
            memcpy(&bits, &b[i], sizeof bits);
            h = (h ^ bits) * 1099511628211ull;
        }
    }
    return h;
}

static bool reads(song_doc *d, const char *text) { return song_read(d, text, strlen(text), &g_rep); }

/* Writes and reads a song that must come back exactly as it was. */
static song_doc round_trip(const song_doc *d, const char *what)
{
    static song_doc back;
    memset(&back, 0xA5, sizeof back);
    const size_t n = song_write(d, g_text, sizeof g_text);
    CHECK_MSG(n > 0 && n < SONG_TEXT_MAX / 2, "%s: %d bytes", what, (int)n);
    CHECK_MSG(song_read(&back, g_text, n, &g_rep), "%s: line %d: %s", what, g_rep.error.line, g_rep.error.text);
    CHECK_MSG(g_rep.warnings == 0, "%s: line %d: %s", what, g_rep.warning[0].line, g_rep.warning[0].text);
    CHECK_MSG(same_song(&d->song, &back.song), "%s: the song is not the same", what);
    CHECK_MSG(song_write(&back, g_again, sizeof g_again) == n && !strcmp(g_text, g_again),
              "%s: saved again it is another file", what);
    return back;
}

/* ---- Nothing is lost -------------------------------------------------------------------- */

static void style_doc(song_doc *d, int style, int engine, int feel, int tier)
{
    song_doc_init(d);
    sc_song_demo(&d->song);
    d->song.drums_next = (uint8_t)(style & 1);
    sc_song_apply_progression(&d->song, style % sc_progression_count());
    sc_song_apply_style(&d->song, style, feel, tier, true);
    sc_song_set_engine(&d->song, (uint8_t)engine);
    sc_song_apply_style_sounds(&d->song, style);
    d->band.style = (int16_t)style;
    d->band.engine = (uint8_t)engine;
    d->band.tier = (uint8_t)tier;
}

static void test_styles(test_engine *t, bool native)
{
    const uint32_t frames = native ? RATE * 2u : RATE / 8u;
    int count = 0, heard = 0;
    for (int style = 0; style < sc_style_count(); ++style)
        for (int engine = 0; engine < SC_ENGINE_COUNT; ++engine, ++count) {
            song_doc d;
            style_doc(&d, style, engine, -1, SC_TIER_GROOVE);
            const song_doc back = round_trip(&d, sc_style_id(style));
            const uint64_t a = sound_of(t, &d.song, frames), b = sound_of(t, &back.song, frames);
            CHECK_MSG(a != 0 && a == b, "%s on %s sounds different", sc_style_id(style), song_engine_ids[engine]);
            heard += a == b;
            CHECK(back.band.style == style && back.band.engine == engine);
        }
    for (int style = 0; style < sc_style_count(); ++style) /* every feel and density, without the sound */
        for (int feel = 0; feel < sc_style_feel_count(style); ++feel)
            for (int tier = 0; tier < SC_TIER_COUNT; ++tier) {
                song_doc d;
                style_doc(&d, style, feel % SC_ENGINE_COUNT, feel, tier);
                sc_song_set_take(&d.song, (uint32_t)(feel + tier));
                d.band.take = (uint32_t)(feel + tier);
                const song_doc back = round_trip(&d, sc_style_id(style));
                CHECK(back.band.tier == tier && back.band.take == (uint32_t)(feel + tier));
            }
    printf("styles: %d combinations, %d sound the same over %.2f s\n", count, heard, (double)frames / RATE);
}

static void test_every_field(test_engine *t)
{
    static song_doc d;
    song_doc_init(&d);
    snprintf(d.name, sizeof d.name, "R\xC3\xAAve #2 = [caf\xC3\xA9]");
    sc_song *s = &d.song;
    s->tempo_bpm = 93.7f;
    s->swing_pct = 67;
    s->swing_grid = 8;
    s->key_root = 10;
    s->key_mode = SC_MODE_LYDIAN;
    s->width = 61;
    s->tape = 33;
    s->vinyl = 67;
    s->feel = 1;
    s->tone = -35;
    s->space = 45;
    s->drums_next = 1;
    s->swing_ease = 1;
    s->seed = 0xFEDCBA9876543210ull;
    s->chord_count = 1;
    const sc_slot f = { 5, SC_ACC_FLAT, 1, 0, SC_TRIAD_SUS4, SC_SEV_MAJ7, 0xFF, 7 };
    sc_slot_pack(s->chords[0].h, &f);
    s->chords[0].push = SC_PUSH_8TH;
    s->chords[0].top_tone = 2;
    s->chords[0].top_octave = 5;
    s->chords[0].length_16ths = 23;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat *st = &s->seats[i];
        st->role = (uint8_t)((st->role + 1) % SC_SEAT_ROLE_COUNT);
        st->enabled = 1;
        st->print = !st->print;
        st->muted = 1;
        st->level = 0.1f + 0.0123f * (float)i;
        st->take_seed = 0x89ABCDEFu + (uint32_t)i;
        st->richness = i & 1 ? SC_RICHNESS_FOLLOW : 3;
        st->player = 7;
        st->voice_cap = 5;
        st->echo = 21;
        st->tone = 22;
        st->sweep = 4;
        st->room = 23;
        st->pan = -24;
        st->spread = 25;
        st->patch.engine = (uint8_t)(1 + i % (SC_ENGINE_COUNT - 1));
        st->patch.character = SC_CHAR_CLEAN;
        st->patch.ensemble = 26;
        st->patch.voice = st->role == SC_SEAT_DRUMS ? SC_VOICE_KIT + SC_KIT_BRUSH : SC_VOICE_ECHO_PULSE;
        for (int m = 0; m < SC_MACROS; ++m)
            st->patch.macros[m] = 1.0f / (float)(3 + m + i);
        const sc_feel feel = { 2, -3, 6, 9, SC_STRUM_ALTERNATE, 4, 71, 33, 88, 5, i & 1 ? SC_BUSY_BARE : 82, 1, -2, 3 };
        st->feel = feel;
        song_chair *c = &d.band.chair[i];
        c->seated = (int8_t)(i == 0 ? SONG_SEATED_NOBODY : i % SC_SEAT_ROLE_COUNT);
        c->pick_role = SC_SEAT_LEAD;
        c->pick_style = (int16_t)(i - 1);
        c->pick_voice = i & 1 ? SC_VOICE_SAX : SONG_AS_STYLE;
        c->pick_engine = i & 1 ? SONG_AS_STYLE : SC_ENGINE_WAVE;
    }
    sc_song_compile(s);
    d.band.style = 3;
    while (sc_style_feel_count(d.band.style) < 2)
        ++d.band.style;
    d.band.progression = 5;
    d.band.tier = SC_TIER_BARE;
    d.band.engine = SC_ENGINE_SID;
    d.band.richness = 2;
    d.band.drummer = 0;
    d.band.muted = 0x86;
    d.band.take = 12;
    d.band.chords_tone = 0.35f;
    d.band.set_tone = 17;
    d.band.set_space = 0;
    const song_doc back = round_trip(&d, "every field");
    CHECK(!strcmp(back.name, d.name));
    CHECK(sound_of(t, s, RATE / 2) == sound_of(t, &back.song, RATE / 2));
    const song_band *a = &d.band, *b = &back.band;
    CHECK(a->style == b->style && a->progression == b->progression && a->tier == b->tier && a->engine == b->engine &&
          a->richness == b->richness && a->drummer == b->drummer && a->muted == b->muted && a->take == b->take &&
          a->chords_tone == b->chords_tone && a->set_tone == b->set_tone && a->set_space == b->set_space &&
          !memcmp(a->chair, b->chair, sizeof a->chair));

    CHECK(strstr(g_text, "\nmuted-seats = 2,3,8\n") != NULL);

    /* and the test itself: no setting was left as an empty song has it */
    song_doc empty;
    song_doc_init(&empty);
    CHECK(song_write(&empty, g_again, sizeof g_again) > 0);
    const char *x = g_text, *y = strstr(g_again, "key = ");
    int lines = 0;
    for (; *x; x = strchr(x, '\n') + 1) {
        if (!strncmp(x, "chord", 5) || !strchr(" abcdefghijklmnopqrstuvwxyz", *x) || !strncmp(x, "name", 4) ||
            !strncmp(x, "sidecartridge", 13) || !strncmp(x, "end", 3))
            continue;
        while (*y == '\n' || *y == '[')
            y = strchr(y, '\n') + 1;
        CHECK_MSG(strcspn(x, "\n") != strcspn(y, "\n") || strncmp(x, y, strcspn(x, "\n")), "still the default: %.40s", x);
        y = strchr(y, '\n') + 1;
        ++lines;
    }
    printf("every field: %d settings, none at its default\n", lines);
}

static void test_chords(void)
{
    for (int p = 0; p < sc_progression_count(); ++p) {
        song_doc d;
        song_doc_init(&d);
        sc_song_apply_progression(&d.song, p);
        d.band.progression = (int16_t)p;
        CHECK(round_trip(&d, sc_progression_id(p)).band.progression == p);
    }
    printf("progressions: %d\n", sc_progression_count());
    CHECK(sc_progression_count() >= 48);

    /* every chord a slot can hold but for the tensions, which take turns, in every mode */
    song_doc d;
    song_doc_init(&d);
    int chords = 0;
    for (int k = 0; k < 7 * 3 * 8 * 6 * 12; ++k) {
        sc_slot f;
        sc_chord *c = &d.song.chords[d.song.chord_count++];
        const int triad = k / 21 % 8, seventh = k / 168 % 6;
        f.degree = (uint8_t)(k % 7);
        f.accidental = (uint8_t)(k / 7 % 3);
        f.triad_explicit = triad < SC_TRIAD_COUNT;
        f.triad = (uint8_t)(f.triad_explicit ? triad : 0);
        f.seventh_auto = seventh == SC_SEV_COUNT;
        f.seventh = (uint8_t)(f.seventh_auto ? 0 : seventh);
        f.bass_iv = (uint8_t)(k / 1008);
        f.tensions = (uint8_t)rnd(1, (uint32_t)k);
        sc_slot_pack(c->h, &f);
        c->push = (uint8_t)(k % SC_PUSH_COUNT);
        c->top_tone = (int8_t)(k % 7 - 1);
        c->top_octave = (int8_t)(k % 11 - 1);
        c->length_16ths = (uint16_t)(k % 513);
        ++chords;
        if (d.song.chord_count == SC_MAX_CHORDS) {
            d.song.key_mode = (uint8_t)(k / SC_MAX_CHORDS % SC_MODE_COUNT);
            d.song.key_root = (uint8_t)(k / SC_MAX_CHORDS % 12);
            sc_song_compile(&d.song);
            (void)round_trip(&d, "all chords");
            d.song.chord_count = 0;
        }
    }
    printf("chords: %d kinds\n", chords);
}

/* The longest file there can be: as many chords as a song holds, every part of them stated, on eight
 * seats, with the longest numbers. */
static void test_full(test_engine *t)
{
    static song_doc d;
    style_doc(&d, 7, SC_ENGINE_SID, 0, SC_TIER_FULL);
    memset(d.name, 'n', sizeof d.name - 1);
    d.name[sizeof d.name - 1] = 0;
    d.song.tempo_bpm = 123.456789f;
    d.song.seed = ~(uint64_t)0;
    d.song.chord_count = SC_MAX_CHORDS;
    for (int i = 0; i < SC_MAX_CHORDS; ++i) {
        const sc_slot f = { (uint8_t)(i % 7), SC_ACC_FLAT, 1, 0, SC_TRIAD_POWER, SC_SEV_MAJ7, 0xFF, (uint8_t)(1 + i % 2 * 2) };
        sc_chord *c = &d.song.chords[i];
        sc_slot_pack(c->h, &f);
        c->push = SC_PUSH_QUARTER;
        c->top_tone = (int8_t)(i % 6);
        c->top_octave = -1;
        c->length_16ths = (uint16_t)(i == 31 ? 512 : 16);
    }
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        d.song.seats[i].level = 0.123456789f;
        d.song.seats[i].feel.timing_ms = d.song.seats[i].feel.ghost_ms = d.song.seats[i].feel.hat_ms = -128;
        d.song.seats[i].pan = -100;
        for (int m = 0; m < SC_MACROS; ++m)
            d.song.seats[i].patch.macros[m] = 1.23456789e-5f * (float)(m + 1);
        d.band.chair[i].pick_role = SC_SEAT_SECTION;
        d.band.chair[i].pick_style = 7;
        d.band.chair[i].pick_voice = SC_VOICE_SAX;
        d.band.chair[i].pick_engine = SC_ENGINE_WAVE;
    }
    d.band.muted = 0xFF;
    d.band.take = 999999999;
    d.kept.count = SC_MAX_CHORDS;
    d.kept.key_mode = SC_MODE_HARMONIC_MINOR;
    d.kept.other_style = (int16_t)sc_style_prog_at(0, 0);
    memset(d.kept.song, 'k', sizeof d.kept.song - 1);
    memcpy(d.kept.chord, d.song.chords, sizeof d.kept.chord);
    sc_song_compile(&d.song);
    const song_doc back = round_trip(&d, "a full song");
    CHECK(back.song.chord_count == SC_MAX_CHORDS && back.song.chords[31].length_16ths == 512);
    CHECK(sound_of(t, &d.song, RATE / 2) == sound_of(t, &back.song, RATE / 2));
    size_t line = 0;
    for (const char *p = g_text; *p; p = strchr(p, '\n') + 1)
        if (strcspn(p, "\n") > line)
            line = strcspn(p, "\n");
    printf("a full song: %d bytes, longest line %d\n", (int)strlen(g_text), (int)line);
    CHECK(strlen(g_text) < SONG_TEXT_MAX / 2 && line < SONG_LINE_MAX);
}

/* The chords one can go back to: as they are, and nothing where there are none. */
static void test_kept(void)
{
    static song_doc d, back;
    song_doc_init(&d);
    d.song.key_root = 2;
    sc_song_compile(&d.song);
    round_trip(&d, "nothing kept");
    CHECK(!strstr(g_text, "kept"));
    d.kept.count = 2;
    d.kept.key_mode = SC_MODE_DORIAN;
    d.kept.other_style = (int16_t)sc_style_prog_at(1, 0);
    snprintf(d.kept.song, sizeof d.kept.song, "One # two");
    const sc_slot f = { 1, SC_ACC_NATURAL, 1, 0, SC_TRIAD_MIN, SC_SEV_B7, 0, 0 };
    for (int i = 0; i < 2; ++i) {
        sc_slot_pack(d.kept.chord[i].h, &f);
        d.kept.chord[i].top_tone = -1;
        d.kept.chord[i].top_octave = 4;
        d.kept.chord[i].length_16ths = (uint16_t)(8 + 8 * i);
    }
    back = round_trip(&d, "kept chords");
    CHECK(back.kept.count == 2 && back.kept.key_mode == SC_MODE_DORIAN && back.kept.progression == -1);
    CHECK(back.kept.other_style == d.kept.other_style && !strcmp(back.kept.song, "One # two"));
    CHECK(!memcmp(back.kept.chord, d.kept.chord, sizeof d.kept.chord) && back.song.chord_count == 0);
    d.kept.count = 0;
    d.kept.progression = 5;
    back = round_trip(&d, "a kept progression");
    CHECK(back.kept.progression == 5 && !back.kept.count && strstr(g_text, "\nprogression = none\n"));

#define KEPT(lines) "sidecartridge song 1.0\ntempo = 100\nkey = C minor\n[chords]\n[kept-chords]\n" lines "end\n"
    CHECK(reads(&back, KEPT("chord = 1\n")) && !g_rep.warnings && back.kept.count == 1 && back.kept.key_mode == SC_MODE_MINOR);
    CHECK(reads(&back, KEPT("progression = I-V-vi-IV\nchord = 1\n")) && back.kept.progression == -1 && back.kept.count == 1);
    CHECK(reads(&back, KEPT("later = 1\nmode = blue\nother-style = gone\n")) && g_rep.warnings == 3 && back.kept.other_style == -1);
    CHECK(!reads(&back, KEPT("mode = major\nmode = major\n")) && !reads(&back, KEPT("chord = 9\n")));
#undef KEPT
}

/* Numbers as somebody would write them, and still the same numbers. */
static void test_numbers(void)
{
    static const struct { float v; const char *text; } tempo[] = {
        { 100.0f, "100" }, { 200.0f, "200" }, { 400.0f, "400" }, { 20.0f, "20" }, { 90.0f, "90" }, { 112.5f, "112.5" },
        { 112.0f, "112" }, { 123.4f, "123.4" }, { 99.99999f, "99.99999" }, { 100.00001f, "100.00001" }
    }, level[] = { { 0.0f, "0" }, { 1.0f, "1" }, { 4.0f, "4" }, { 0.5f, "0.5" }, { 0.19f, "0.19" }, { 0.001f, "0.001" } };
    song_doc d, back;
    char want[48];
    song_doc_init(&d);
    for (size_t i = 0; i < sizeof tempo / sizeof tempo[0]; ++i) {
        d.song.tempo_bpm = tempo[i].v;
        back = round_trip(&d, tempo[i].text);
        snprintf(want, sizeof want, "\ntempo = %s\n", tempo[i].text);
        CHECK_MSG(back.song.tempo_bpm == tempo[i].v && strstr(g_text, want), "not written as %s", tempo[i].text);
    }
    for (size_t i = 0; i < sizeof level / sizeof level[0]; ++i) {
        d.song.seats[0].level = level[i].v;
        (void)round_trip(&d, level[i].text);
        snprintf(want, sizeof want, "\nlevel = %s\n", level[i].text);
        CHECK_MSG(strstr(g_text, want) != NULL, "not written as %s", level[i].text);
    }
    for (int k = 0; k < 4000; ++k) { /* no tempo has an exponent */
        const uint32_t r = rnd(31, (uint32_t)k);
        d.song.tempo_bpm = k < 381 ? (float)(20 + k) : 20.0f + (float)(r % 380000u) / 1000.0f;
        CHECK(song_write(&d, g_text, sizeof g_text) && reads(&back, g_text) && back.song.tempo_bpm == d.song.tempo_bpm);
        const char *p = strstr(g_text, "\ntempo = ") + 9;
        CHECK_MSG(strcspn(p, "e") > strcspn(p, "\n"), "%.20s", p);
    }
}

/* As somebody would type it. */
static void test_by_hand(void)
{
    static const char *const text =
        "sidecartridge song 1.0\n# mine\nkey = Bb dorian\ntempo = 84.5\n\n[chords]\n"
        "chord = 1 seventh=key length=8\nchord=b2 triad=maj seventh=maj7 bass=3   # borrowed, on its third\n"
        "chord = 5 triad=sus4 seventh=b7 tensions=9,13 push=8th\n\tchord = #4 triad=dim seventh=dim7 top=2 length=4\nend";
    static const char *const symbols[3] = { "Bbm7", "Cbmaj7/Eb", "F13sus4" };
    song_doc d;
    CHECK_MSG(reads(&d, text), "line %d: %s", g_rep.error.line, g_rep.error.text);
    CHECK(g_rep.warnings == 0 && d.song.key_root == 10 && d.song.key_mode == SC_MODE_DORIAN &&
          d.song.tempo_bpm == 84.5f && d.song.chord_count == 4);
    CHECK(d.song.chords[0].length_16ths == 8 && d.song.chords[1].length_16ths == 16);
    sc_slot f;
    sc_slot_unpack(d.song.chords[1].h, &f);
    CHECK(f.degree == 1 && f.accidental == SC_ACC_FLAT && f.triad_explicit && f.bass_iv == 4 && f.seventh == SC_SEV_MAJ7);
    sc_slot_unpack(d.song.chords[2].h, &f);
    CHECK(f.tensions == (SC_TEN_9 | SC_TEN_13) && d.song.chords[2].push == SC_PUSH_8TH);
    CHECK(d.song.chords[3].top_tone == 1 && d.song.chords[3].top_octave == 4 && d.song.frames[0].tone_count == 4);
    for (int i = 0; i < 3; ++i) {
        char s[SC_SYMBOL_MAX];
        sc_chord_symbol(&d.song.chords[i], d.song.key_root, d.song.key_mode, SC_SYMBOL_FULL, s, NULL);
        CHECK_MSG(!strcmp(s, symbols[i]), "%s", s);
    }
    (void)round_trip(&d, "by hand");
}

/* ---- Versions and unknown things ----------------------------------------------------------- */

#define HEAD   "sidecartridge song 1.0\ntempo = 100\nkey = C major\n"
#define CHORDS "[chords]\nchord = 1\n"

static void test_versions(void)
{
    song_doc d;
    CHECK(!reads(&d, "sidecartridge song 2.0\nanything\n") && g_rep.newer && g_rep.error.line == 1);
    CHECK(strstr(g_rep.error.text, "newer") != NULL);
    CHECK(!reads(&d, "sidecartridge song 0.9\n") && !g_rep.newer);
    CHECK(!reads(&d, "sidecartridge song\n") && !reads(&d, "sidecartridge song 1\n") && !reads(&d, "sidecartridge"));
    CHECK(!reads(&d, "") && !reads(&d, "\n" HEAD CHORDS "end\n"));

    /* a later 1.x: what is new in it is left out, with a word about each */
    CHECK(reads(&d, "sidecartridge song 1.7\ntempo = 100\nkey = C hyperlydian\nmood = blue\nstyle = zydeco-2090\n"
                    "feel = odd\n[chords]\nchord = 1 voiced=wide\nchord-loop = 3\n[stage]\nlights = on\n[seat 1]\n"
                    "role = chords\nengine = nine\nvoice = 200\npattern = not_yet\non = yes\n[seat 2]\nrole = kazoo\n"
                    "on = yes\npattern = 3\n[seat 8]\nrole = drums\npattern = not_yet\nend\n"));
    CHECK_MSG(g_rep.warnings == 13, "%d warnings", g_rep.warnings);
    CHECK(d.song.key_mode == SC_MODE_MAJOR && d.band.style == -1 && d.song.feel == 0 && d.song.chord_count == 1);
    CHECK(d.song.seats[0].patch.engine == SC_ENGINE_CHIP && d.song.seats[0].patch.voice == 0 &&
          d.song.seats[0].enabled && d.song.seats[0].feel.pattern > 0);
    CHECK(!d.song.seats[1].enabled && d.song.seats[7].feel.pattern > 0);

    /* an earlier file without the newest settings plays as songs did before there were any */
    CHECK(reads(&d, HEAD CHORDS "end\n") && g_rep.warnings == 0);
    CHECK(d.song.drums_next == 0 && d.song.swing_ease == 0 && d.song.width == 0 && d.song.tone == 0 &&
          d.song.tape == 0 && d.song.vinyl == 0 && d.band.muted == 0 && d.song.swing_pct == 50 &&
          d.song.seats[0].room == 0 && !d.song.seats[0].enabled);
}

/* ---- Files that are wrong --------------------------------------------------------------------- */

static void refused(const char *text, int line)
{
    song_doc d, before;
    memset(&d, 0x5A, sizeof d);
    before = d;
    CHECK_MSG(!reads(&d, text), "taken: %.60s", text);
    CHECK_MSG(g_rep.error.line == line && g_rep.error.text[0], "line %d for %d: %s (%.60s)", g_rep.error.line, line,
              g_rep.error.text, text);
    CHECK(!memcmp(&d, &before, sizeof d));
}

static void test_wrong(void)
{
    static const char *const lines[] = {
        "swing = 49", "swing = 76", "swing = 99999999999999999999999", "swing = -", "swing =", "swing = 5x", "swing",
        "swing-grid = 12", "width = 101", "width = -1", "tone = -101", "seed = 5", "seed = 0x", "seed = 0x12345678901234567",
        "seed = 0xg", "swing-ease = 1", "tempo = 90", "key = C major", "[chords", "[seat 0]", "[seat 9]", "[seat]", "]", "=",
        "[band]\nset-tone = 101", "[band]\ntake = 1000000000", "[band]\nrichness = 5", "[band]\nset-tone = 1\nset-tone = 1",
        "[band]\nmuted-seats = 0", "[band]\nmuted-seats = 9", "[band]\nmuted-seats =", "[band]\nmuted-seats = 2,",
        "[band]\nmuted-seats = ,2", "[band]\nmuted-seats = 2,2", "[band]\nmuted-seats = 2 3",
        "[band]\nmuted-seats = none,2", "[band]\nmuted-seats = -1", "[band]\nmuted-seats = yes",
        "[band]\nmuted-seats = 99999999999999999999", "[band]\nmuted-seats = 1\nmuted-seats = 1",
        "[seat 1]\nlevel = 4.01", "[seat 1]\nlevel = nan", "[seat 1]\nlevel = inf", "[seat 1]\nlevel = 1e999",
        "[seat 1]\nlevel = 0x1", "[seat 1]\nlevel = 1.0.0", "[seat 1]\nmacro-tone = -0.1", "[seat 1]\nvoice = 256",
        "[seat 1]\nbusy = 101", "[seat 1]\npan = 128", "[seat 1]\ntiming = -129", "[seat 1]\nsweep = 33",
        "[seat 1]\n[seat 1]", "[seat 1]\npicked = role=lead", "[seat 1]\npicked = role=lead role=lead style=none",
        "[seat 1]\ntake-seed = 0x123456789", "[chords]\nchord = 8", "[chords]\nchord = 0", "[chords]\nchord =",
        "[chords]\nchord = bb2", "[chords]\nchord = 1 triad=big", "[chords]\nchord = 1 triad=maj triad=maj",
        "[chords]\nchord = 1 tensions=", "[chords]\nchord = 1 tensions=9,9", "[chords]\nchord = 1 tensions=9,",
        "[chords]\nchord = 1 length=513", "[chords]\nchord = 1 length=-1", "[chords]\nchord = 1 top=7",
        "[chords]\nchord = 1 top-octave=10", "[chords]\nchord = 1 bass=8", "[chords]\nchord = 1 push=32nd",
        "[chords]\nchord = 1 loud", "end\ntempo = 100", "bell\a = 1", "nul\x7f = 1"
    };
    for (size_t i = 0; i < sizeof lines / sizeof lines[0]; ++i) {
        char text[256];
        int line = 4;
        for (const char *p = lines[i]; *p; ++p)
            line += *p == '\n';
        snprintf(text, sizeof text, HEAD "%s\n", lines[i]);
        refused(text, line);
    }
    refused("sidecartridge song 1.0\ntempo = 19.9\n", 2);
    refused("sidecartridge song 1.0\ntempo = 400.1\n", 2);
    refused("sidecartridge song 1.0\nkey = H major\n", 2);
    refused("sidecartridge song 1.0\nkey = Cbb major\n", 2);
    refused("sidecartridge song 1.0\nkey = C\n", 2);
    refused("sidecartridge song 1.0\nkey = C major\n" CHORDS "end\n", 0); /* no tempo */
    refused("sidecartridge song 1.0\ntempo = 100\n" CHORDS "end\n", 0);
    refused(HEAD "end\n", 0);
    refused("RIFF\x01\x02\x03", 1);

    song_doc d;
    song_doc_init(&d);
    size_t n = 0;
    n += (size_t)snprintf(g_text, sizeof g_text, HEAD "[chords]\n");
    for (int i = 0; i < SC_MAX_CHORDS + 1; ++i)
        n += (size_t)snprintf(g_text + n, sizeof g_text - n, "chord = 1\n");
    refused(g_text, 4 + SC_MAX_CHORDS + 1);
    memset(g_text + 66, 'x', 4000); /* a line without an end */
    g_text[4066] = 0;
    memcpy(g_text, HEAD, strlen(HEAD));
    memset(g_text + strlen(HEAD), 'x', 66);
    refused(g_text, 4);

    /* cut off anywhere, a file is refused; only the last line feed may be missing */
    style_doc(&d, 0, SC_ENGINE_FM, 0, SC_TIER_GROOVE);
    n = song_write(&d, g_text, sizeof g_text);
    int taken = 0;
    for (size_t k = 0; k < n; ++k) {
        char *cut = malloc(k ? k : 1); /* exactly as long as it says, for tools that watch the edges */
        if (!cut) exit(2);
        memcpy(cut, g_text, k);
        taken += song_read(&d, cut, k, &g_rep);
        free(cut);
    }
    CHECK_MSG(taken == 1, "%d", taken);
    CHECK(song_read(&d, g_text, n, NULL));

    /* the other system's line ends, and what some editors put in front */
    song_doc back;
    size_t m = (size_t)snprintf(g_again, sizeof g_again, "\xEF\xBB\xBF");
    for (size_t i = 0; i < n; ++i) {
        if (g_text[i] == '\n')
            g_again[m++] = '\r';
        g_again[m++] = g_text[i];
    }
    CHECK_MSG(song_read(&back, g_again, m, &g_rep) && g_rep.warnings == 0, "%s", g_rep.error.text);
    CHECK(same_song(&d.song, &back.song));

    /* no room: nothing is written, and nothing past the end */
    memset(g_again, 0x77, 200);
    CHECK(song_write(&d, g_again, 100) == 0 && g_again[0] == 0 && g_again[100] == 0x77);
    CHECK(song_write(&d, g_again, n) == 0 && song_write(&d, g_again, n + 1) == n);

    /* every set of muted seats, and as somebody would type one */
    song_doc_init(&d);
    for (int mask = 0; mask < 256; ++mask) {
        d.band.muted = (uint8_t)mask;
        CHECK(song_write(&d, g_text, sizeof g_text) && reads(&back, g_text) && back.band.muted == mask &&
              g_rep.warnings == 0);
    }
    CHECK(reads(&back, HEAD "[band]\nmuted-seats = 8, 2 # the drummer and the bass\n" CHORDS "end\n") &&
          back.band.muted == 0x82 && !back.song.seats[1].muted);

    /* names */
    song_doc_init(&d);
    memset(d.name, 'n', sizeof d.name); /* no end */
    CHECK(song_write(&d, g_text, sizeof g_text) && reads(&back, g_text) && strlen(back.name) == SONG_NAME_MAX - 1);
    snprintf(d.name, sizeof d.name, " two\nlines \xFF ");
    CHECK(song_write(&d, g_text, sizeof g_text) && reads(&back, g_text) && !strcmp(back.name, "two lines ?"));
    CHECK(reads(&back, "sidecartridge song 1.0\nname = # 1 = end\ntempo = 100\nkey = C major\n[chords]\nend\n") &&
          !strcmp(back.name, "# 1 = end") && g_rep.warnings == 0 && back.song.chord_count == 0);
}

/* ---- Noise --------------------------------------------------------------------------------------- */

/* A song of random bytes where the engine allows any byte, and what is written for it. */
static void test_random_songs(test_engine *t, int count, int heard)
{
    for (int k = 0; k < count; ++k) {
        song_doc d, back;
        unsigned char *b = (unsigned char *)&d;
        for (size_t i = 0; i < sizeof d; ++i)
            b[i] = (unsigned char)(rnd((uint32_t)k + 5000u, (uint32_t)i / 4u) >> (8 * (i % 4)));
        CHECK(song_write(&d, g_text, sizeof g_text) > 0); /* total nonsense is written as something */
        CHECK_MSG(reads(&back, g_text), "song %d, line %d: %s", k, g_rep.error.line, g_rep.error.text);
        CHECK(song_write(&back, g_again, sizeof g_again) > 0 && !strcmp(g_text, g_again));
        CHECK_MSG(g_rep.warnings == 0, "%s", g_rep.warning[0].text);
        if (k >= heard)
            continue;
        /* with ids that exist and a sane tempo the engine must hear no difference */
        sc_song *s = &d.song;
        s->tempo_bpm = 60.0f + (float)(k * 7 % 120);
        s->key_mode = (uint8_t)(s->key_mode % SC_MODE_COUNT);
        s->key_root = (uint8_t)(s->key_root % 12);
        s->chord_count = (uint8_t)(1 + s->chord_count % 48);
        for (int i = 0; i < SC_MAX_SEATS; ++i) {
            sc_seat *st = &s->seats[i];
            st->role = (uint8_t)(st->role % SC_SEAT_ROLE_COUNT);
            st->patch.engine = (uint8_t)(st->patch.engine % SC_ENGINE_COUNT);
            st->patch.character = (uint8_t)(st->patch.character % SC_CHAR_COUNT);
            st->feel.strum_dir = (uint8_t)(st->feel.strum_dir % 3);
            st->feel.voicing = (uint8_t)(st->feel.voicing % 7); /* above 6 it is almost 0, not quite */
            st->enabled = 1;
            st->muted = (uint8_t)(i % 5 == 4);
            st->level = i & 1 ? 0.3f : 6.0f;
            for (int m = 0; m < SC_MACROS; ++m)
                st->patch.macros[m] = (float)(rnd((uint32_t)k, (uint32_t)(i * 4 + m)) % 1400u) / 1000.0f - 0.2f;
        }
        for (int i = 0; i < SC_MAX_CHORDS; ++i)
            s->chords[i].length_16ths = (uint16_t)(s->chords[i].length_16ths % (i & 1 ? 9 : 700));
        sc_song_compile(s);
        CHECK(song_write(&d, g_text, sizeof g_text) > 0 && reads(&back, g_text));
        const uint64_t a = sound_of(t, s, RATE), c = sound_of(t, &back.song, RATE);
        CHECK_MSG(a != 0 && a == c, "random song %d sounds different", k);
    }
}

/* Valid files, damaged. Whatever is still taken must be a song that can be saved and played. */
static void test_fuzz(test_engine *t, int cases)
{
    static const char spice[] = "0123456789-+.=#[]xb \n\r\t,e";
    static char base[4][SONG_TEXT_MAX];
    size_t len[4];
    int taken = 0, warned = 0;
    for (int i = 0; i < 4; ++i) {
        song_doc d;
        style_doc(&d, 7 * i, i, 0, i);
        d.kept.count = (uint8_t)(3 * (i & 1)); /* some with chords to go back to */
        d.kept.other_style = (int16_t)sc_style_prog_at(i, 0);
        memcpy(d.kept.chord, d.song.chords, sizeof d.kept.chord);
        len[i] = song_write(&d, base[i], SONG_TEXT_MAX);
    }
    for (int k = 0; k < cases; ++k) {
        const uint32_t seed = (uint32_t)k;
        size_t n = len[k % 4];
        char *text = malloc(n + 600);
        if (!text) exit(2);
        memcpy(text, base[k % 4], n);
        const int edits = 1 + (int)(rnd(seed, 0) % 4u);
        for (int e = 0; e < edits; ++e) {
            const uint32_t how = rnd(seed, 1u + 4u * (uint32_t)e), val = rnd(seed, 2u + 4u * (uint32_t)e);
            const size_t at = rnd(seed, 3u + 4u * (uint32_t)e) % n;
            size_t run = 1 + rnd(seed, 4u + 4u * (uint32_t)e) % 60u;
            if (at + run > n) run = n - at;
            switch (how % 6u) {
            case 0: text[at] = (char)val; break;
            case 1: text[at] = spice[val % (sizeof spice - 1)]; break;
            case 2: /* a piece is gone */
                memmove(text + at, text + at + run, n - at - run);
                n -= run;
                break;
            case 3: /* a piece is there twice */
                memmove(text + at + run, text + at, n - at);
                n += run;
                break;
            case 4: /* a piece of another file */
                memcpy(text + at, base[(k + 1) % 4] + val % (len[(k + 1) % 4] - run), run);
                break;
            default: /* more digits */
                for (size_t i = at; i < at + run; ++i)
                    if (text[i] >= '0' && text[i] <= '9') text[i] = '9';
                break;
            }
            if (n < 2) break;
        }
        char *exact = malloc(n ? n : 1);
        if (!exact) exit(2);
        memcpy(exact, text, n);
        free(text);
        song_doc d, back;
        const bool ok = song_read(&d, exact, n, &g_rep);
        free(exact);
        CHECK(ok || g_rep.error.text[0]);
        if (!ok)
            continue;
        ++taken;
        warned += g_rep.warnings > 0;
        CHECK_MSG(song_write(&d, g_text, sizeof g_text) > 0 && reads(&back, g_text) && same_song(&d.song, &back.song),
                  "case %d", k);
        if (taken % 64 == 0)
            CHECK_MSG(sound_of(t, &d.song, RATE / 8) != 0, "case %d", k);
    }
    printf("fuzz: %d cases, %d still songs, %d of them with warnings\n", cases, taken, warned);
    CHECK(taken > cases / 20 && taken < cases);
    for (int k = 0; k < cases / 4; ++k) { /* no song at all */
        unsigned char noise[300];
        const size_t n = rnd(9, (uint32_t)k) % sizeof noise;
        for (size_t i = 0; i < n; ++i)
            noise[i] = (unsigned char)rnd((uint32_t)k + 90000u, (uint32_t)i);
        song_doc d;
        CHECK(!song_read(&d, (const char *)noise, n, &g_rep));
    }
}

/* ---- Files --------------------------------------------------------------------------------------- */

#define DIR_NAME "test_song_file_dir"

static size_t file_text(const char *path, char *out)
{
    FILE *f = fopen(path, "rb");
    const size_t n = f ? fread(out, 1, SONG_TEXT_MAX - 1, f) : 0;
    if (f) fclose(f);
    out[n] = 0;
    return n;
}

static void put_text(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (!f) exit(2);
    fputs(text, f);
    fclose(f);
}

static void empty_dir(void)
{
    static const char *const left[] = { "a.song", "a.song.tmp", "B.SONG", "c.txt", "big.song", "rainy-day.song",
                                        "rainy-day-2.song", "song.song", "x.wav", "y.wav" };
    char path[128];
    for (size_t i = 0; i < sizeof left / sizeof left[0]; ++i) {
        snprintf(path, sizeof path, DIR_NAME "/%s", left[i]);
        remove(path);
    }
    drop_dir(DIR_NAME "/folder.song");
    drop_dir(DIR_NAME);
}

static void test_files(void)
{
    song_doc d, e, back;
    char path[128];
    song_entry list[8];
    const char *const a = DIR_NAME "/a.song";
    empty_dir();
    style_doc(&d, 1, SC_ENGINE_SID, 0, SC_TIER_FULL);
    style_doc(&e, 2, SC_ENGINE_WAVE, 0, SC_TIER_FULL);
    snprintf(d.name, sizeof d.name, "Rainy day!");
    CHECK(song_save(a, &d, false) == SONG_CANNOT_OPEN); /* no folder yet */
    CHECK(song_list(DIR_NAME, list, 8) == 0);
    CHECK(song_save_new(DIR_NAME, &d, path, sizeof path) == SONG_OK && !strcmp(path, DIR_NAME "/rainy-day.song"));
    CHECK(song_save_new(DIR_NAME, &d, path, sizeof path) == SONG_OK && !strcmp(path, DIR_NAME "/rainy-day-2.song"));
    CHECK(song_save_new(DIR_NAME, &d, path, 12) == SONG_CANNOT_OPEN);

    CHECK(song_save(a, &d, false) == SONG_OK);
    CHECK(song_save(a, &e, false) == SONG_EXISTS);
    CHECK(song_load(a, &back, &g_rep) == SONG_OK && same_song(&back.song, &d.song));
    /* a second program is in the middle of saving the same song, and writes on after we are done */
    FILE *other = fopen(DIR_NAME "/a.song.tmp", "wb");
    CHECK(other != NULL);
    if (other) { fputs("half a ", other); fflush(other); }
    CHECK(song_save(a, &e, true) == SONG_OK);
    if (other) { fputs("song", other); fclose(other); }
    CHECK(song_load(a, &back, NULL) == SONG_OK && same_song(&back.song, &e.song));
    CHECK(file_text(DIR_NAME "/a.song.tmp", g_text) == 11 && !strcmp(g_text, "half a song"));
    CHECK(file_text(a, g_text) == song_write(&e, g_again, sizeof g_again) && !strcmp(g_text, g_again));

    CHECK(make_dir(DIR_NAME "/folder.song") == 0);
    CHECK(song_save(DIR_NAME "/folder.song", &d, false) == SONG_EXISTS);
    CHECK(song_save(DIR_NAME "/folder.song", &d, true) == SONG_FAILED);
    CHECK(song_load(DIR_NAME "/folder.song", &back, &g_rep) == SONG_CANNOT_OPEN);
    CHECK(song_load(DIR_NAME "/none.song", &back, &g_rep) == SONG_CANNOT_OPEN);
    put_text(DIR_NAME "/c.txt", "not a song");
    CHECK(song_load(DIR_NAME "/c.txt", &back, &g_rep) == SONG_BAD && g_rep.error.line == 1);
    memset(g_text, ' ', SONG_TEXT_MAX - 1);
    g_text[SONG_TEXT_MAX - 1] = 0;
    put_text(DIR_NAME "/big.song", g_text);
    FILE *f = fopen(DIR_NAME "/big.song", "ab");
    if (f) { fputs(g_text, f); fclose(f); }
    CHECK(song_load(DIR_NAME "/big.song", &back, &g_rep) == SONG_BAD && strstr(g_rep.error.text, "big"));

    put_text(DIR_NAME "/B.SONG", "");
    const int n = song_list(DIR_NAME, list, 8); /* without folder.song, which is a folder */
    CHECK_MSG(n == 5, "%d", n);
    CHECK(!strcmp(list[0].file, "a.song") && !strcmp(list[1].file, "B.SONG") && !strcmp(list[2].file, "big.song"));
    CHECK(!strcmp(list[n - 1].file, "rainy-day.song") && !strcmp(list[n - 2].file, "rainy-day-2.song"));
    CHECK(song_list(DIR_NAME, list, 2) == 2 && !strcmp(list[0].file, "a.song") && !strcmp(list[1].file, "B.SONG"));
    empty_dir();
    CHECK(make_dir(DIR_NAME) == 0); /* it could be removed, so no save left anything else in it */
    drop_dir(DIR_NAME);

    static const char *const names[][2] = {
        { "", "song.song" }, { "Don't Stop", "dont-stop.song" }, { "../../etc", "etc.song" }, { "C:\\x", "c-x.song" },
        { "CON", "song-con.song" }, { "com1", "song-com1.song" }, { "\xE9\x9B\xA8", "song.song" },
        { "a name that goes on for longer than any screen", "a-name-that-goes-on-for-longer-t.song" }
    };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; ++i) {
        char out[SONG_FILE_MAX];
        song_file_name(out, names[i][0], 1);
        CHECK_MSG(!strcmp(out, names[i][1]), "%s", out);
    }
}

/* The example of the spec is a song, and saving it gives the same file. */
static void test_example(void)
{
    song_doc d;
    const size_t n = file_text(SONG_EXAMPLE, g_text);
    CHECK(n > 0);
    CHECK_MSG(song_load(SONG_EXAMPLE, &d, &g_rep) == SONG_OK, "line %d: %s", g_rep.error.line, g_rep.error.text);
    CHECK_MSG(g_rep.warnings == 0, "line %d: %s", g_rep.warning[0].line, g_rep.warning[0].text);
    CHECK(song_write(&d, g_again, sizeof g_again) == n && !strcmp(g_text, g_again));
}

/* ---- The program ---------------------------------------------------------------------------------- */

static int run(const char *program, const char *args)
{
    char cmd[1024];
#ifdef _WIN32
    snprintf(cmd, sizeof cmd, "\"\"%s\" %s > NUL 2>&1\"", program, args);
#else
    snprintf(cmd, sizeof cmd, "\"%s\" %s > /dev/null 2>&1", program, args);
#endif
    fflush(stdout);
    return system(cmd);
}

static bool same_files(const char *a, const char *b)
{
    FILE *f = fopen(a, "rb"), *g = fopen(b, "rb");
    bool same = f && g;
    long n = 0;
    for (int c = 0; same && c != EOF; ++n) {
        c = fgetc(f);
        same = c == fgetc(g);
    }
    if (f) fclose(f);
    if (g) fclose(g);
    return same && n > 1000;
}

static void test_program(const char *program)
{
    static const char *const how[] = {
        "", "--style soul --drums --sounds --engine sid --take 3",
        "--style funk --feel 1 --drums-next --drums --engine fm --echo 0.4 --ensemble 0.5 --richness 4 --bpm 91.3",
        "--style jazz --tier full --engine wave --voice lead=mono-saw --tone 0.4 --sweep 2 --room 0.6 --song-tone 0.7",
        "--engine quad --width 0.8 --space 0.9 --comp 5"
    };
    const char *const song = DIR_NAME "/a.song", *const x = DIR_NAME "/x.wav", *const y = DIR_NAME "/y.wav";
    char args[512];
    empty_dir();
    make_dir(DIR_NAME);
    for (size_t i = 0; i < sizeof how / sizeof how[0]; ++i) {
        snprintf(args, sizeof args, "%s --loops 1 -o %s", how[i], x);
        CHECK_MSG(run(program, args) == 0, "%s", args);
        snprintf(args, sizeof args, "%s --save-song %s --replace", how[i], song);
        CHECK_MSG(run(program, args) == 0, "%s", args);
        snprintf(args, sizeof args, "--song %s --loops 1 -o %s", song, y);
        CHECK_MSG(run(program, args) == 0, "%s", args);
        CHECK_MSG(same_files(x, y), "%s", how[i]);
    }
    snprintf(args, sizeof args, "--save-song %s", song);
    CHECK(run(program, args) != 0); /* there is one */
    /* an option over the file is the option in the first place */
    CHECK(run(program, "--style soul --save-song " DIR_NAME "/a.song --replace") == 0);
    CHECK(run(program, "--song " DIR_NAME "/a.song --engine fm --bpm 77 --take 2 --drums --print loop -o " DIR_NAME "/y.wav") == 0);
    CHECK(run(program, "--style soul --engine fm --bpm 77 --take 2 --drums --print loop -o " DIR_NAME "/x.wav") == 0);
    CHECK(same_files(x, y));
    CHECK(run(program, "--song " DIR_NAME "/a.song --style funk") != 0);
    CHECK(run(program, "--song " DIR_NAME "/none.song") != 0);

    /* muted when it was saved: silent from the first frame, in a render as in a print */
    song_doc d;
    CHECK(song_load(song, &d, NULL) == SONG_OK);
    CHECK(run(program, "--song " DIR_NAME "/a.song --drums --loops 1 -o " DIR_NAME "/x.wav") == 0);
    d.band.muted = 1u << SC_SEAT_BASS | 1u << 7;
    CHECK(song_save(song, &d, true) == SONG_OK);
    CHECK(run(program, "--song " DIR_NAME "/a.song --drums --loops 1 -o " DIR_NAME "/y.wav") == 0);
    CHECK(!same_files(x, y));
    CHECK(run(program, "--song " DIR_NAME "/a.song --drums --loops 1 -o " DIR_NAME "/y.wav "
                       "--live unmute:bass@1.1.1,unmute:drums@1.1.1") == 0);
    CHECK(same_files(x, y));
    CHECK(run(program, "--song " DIR_NAME "/a.song --drums --loops 1 -o " DIR_NAME "/x.wav") == 0);
    CHECK(run(program, "--style soul --drums --loops 1 -o " DIR_NAME "/y.wav "
                       "--live mute:bass@1.1.1,mute:drums@1.1.1") == 0);
    CHECK(same_files(x, y));
    CHECK(run(program, "--song " DIR_NAME "/a.song --drums --print loop -o " DIR_NAME "/x.wav") == 0);
    d.band.muted = 0;
    d.song.seats[SC_SEAT_BASS].print = d.song.seats[7].print = 0;
    CHECK(song_save(song, &d, true) == SONG_OK);
    CHECK(run(program, "--song " DIR_NAME "/a.song --print loop -o " DIR_NAME "/y.wav") == 0);
    CHECK(same_files(x, y));

    /* --comp is for the chords wherever they sit, and for nobody when there are none */
    const sc_seat chords = d.song.seats[0], bass = d.song.seats[1];
    d.song.seats[0] = bass;
    d.song.seats[1] = chords;
    CHECK(chords.role == SC_SEAT_CHORDS && chords.feel.pattern != 5 && bass.feel.pattern != 5);
    CHECK(song_save(song, &d, true) == SONG_OK);
    CHECK(run(program, "--song " DIR_NAME "/a.song --comp 5 --save-song " DIR_NAME "/B.SONG --replace") == 0);
    CHECK(song_load(DIR_NAME "/B.SONG", &d, NULL) == SONG_OK);
    CHECK(d.song.seats[0].feel.pattern == bass.feel.pattern && d.song.seats[1].feel.pattern == 5);
    d.song.seats[1].enabled = 0;
    CHECK(song_save(song, &d, true) == SONG_OK);
    CHECK(run(program, "--song " DIR_NAME "/a.song --comp 6 --save-song " DIR_NAME "/B.SONG --replace") == 0);
    CHECK(song_load(DIR_NAME "/B.SONG", &d, NULL) == SONG_OK && d.song.seats[0].feel.pattern == bass.feel.pattern);
    empty_dir();
}

/* --style-prog keeps the progression's tempo where the feel that is played allows it and takes the feel's
 * own where not, in its style's band and in another's. --bpm goes before both. */
static void test_program_tempo(const char *program)
{
    static const struct { const char *style, *id; int feel; bool next; } how[] = {
        { "jazz", "jazz_turnaround_home_then_iii", -1, false },  { "jazz", "jazz_turnaround_home_then_iii", 2, false },
        { "blues", "jazz_turnaround_home_then_iii", -1, false }, { "blues", "jazz_turnaround_home_then_iii", 0, false },
        { "blues", "jazz_turnaround_home_then_iii", 1, false },  { "blues", "jazz_turnaround_home_then_iii", 1, true },
        { "blues", "jazz_turnaround_home_then_iii", 2, false },  { "blues", "jazz_backdoor_home", -1, false },
        { "blues", "jazz_backdoor_home", 1, false },             { "metal", "jazz_backdoor_home", 0, true }
    };
    int kept[2] = { 0, 0 }, moved[2] = { 0, 0 };
    char args[512];
    song_doc d;
    empty_dir();
    make_dir(DIR_NAME);
    for (size_t i = 0; i < sizeof how / sizeof how[0]; ++i) {
        const int prog = sc_style_prog_find(how[i].id);
        int style = 0, bpm[3];
        sc_style_prog p;
        while (style < sc_style_count() && strcmp(sc_style_id(style), how[i].style))
            ++style;
        CHECK(sc_style_prog_info(prog, &p));
        const bool other = style != p.style;
        const int feel = how[i].feel >= 0 ? how[i].feel : other ? sc_style_default_feel(style, how[i].next) : p.feels[0];
        CHECK(sc_style_feel_tempo(style, feel, how[i].next, bpm));
        const bool suits = p.tempo_bpm >= bpm[0] && p.tempo_bpm <= bpm[2];
        ++(suits ? kept : moved)[other];
        for (int given = 0; given < 2; ++given) {
            char pick[32] = "";
            if (how[i].feel >= 0)
                snprintf(pick, sizeof pick, " --feel %d", how[i].feel);
            snprintf(args, sizeof args, "--style %s --style-prog %s%s%s%s --save-song %s --replace", how[i].style, how[i].id,
                     pick, how[i].next ? " --drums-next" : "", given ? " --bpm 91" : "", DIR_NAME "/a.song");
            CHECK_MSG(run(program, args) == 0, "%s", args);
            CHECK(song_load(DIR_NAME "/a.song", &d, NULL) == SONG_OK);
            CHECK_MSG(d.song.tempo_bpm == (float)(given ? 91 : suits ? p.tempo_bpm : bpm[1]), "%s: %.1f BPM", args,
                      (double)d.song.tempo_bpm);
            CHECK_MSG(d.song.feel == feel && d.band.style == style && d.song.chord_count == p.chord_count &&
                          d.song.key_root == p.key_root && d.song.key_mode == p.key_mode, "%s", args);
        }
    }
    CHECK(kept[0] && moved[0] && kept[1] && moved[1]);
    empty_dir();
}

int main(int argc, char **argv)
{
    const bool native = argc > 1;
    test_engine t = te_make(RATE, 256);
    test_styles(&t, native);
    test_every_field(&t);
    test_chords();
    test_full(&t);
    test_kept();
    test_numbers();
    test_by_hand();
    test_versions();
    test_wrong();
    test_random_songs(&t, native ? 2000 : 300, native ? 60 : 6);
    test_fuzz(&t, native ? 6000 : 3000);
    test_files();
    test_example();
    if (native) {
        test_program(argv[1]);
        test_program_tempo(argv[1]);
    }
    te_free(&t);
    return test_finish("test_song_file");
}
