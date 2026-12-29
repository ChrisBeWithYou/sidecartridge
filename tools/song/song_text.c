/* A song as text and back: see song_file.h, and docs/design/song-file.md for the format. No files,
 * no allocation. Everything read is a span of the caller's text, checked before it is used. */
#include "song_file.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A field was added to one of these: give it a row in a table below and in the spec (or say there why
 * it is left out), then correct the size. A byte that lands in padding does not change it, so do not
 * rely on this alone. */
_Static_assert(sizeof(sc_feel) == 17, "sc_feel changed: see the comment above");
_Static_assert(sizeof(sc_patch) == 20, "sc_patch changed: see the comment above");
_Static_assert(sizeof(sc_seat) == 68, "sc_seat changed: see the comment above");
_Static_assert(sizeof(sc_chord) == 10, "sc_chord changed: see the comment above");
_Static_assert(offsetof(sc_song, chords) == 32, "sc_song changed: see the comment above");

const char *const song_engine_ids[SC_ENGINE_COUNT] = {
    [SC_ENGINE_CHIP] = "chip",
    [SC_ENGINE_FM] = "fm",
    [SC_ENGINE_WAVE] = "wave",
    [SC_ENGINE_SID] = "sid",
    [SC_ENGINE_QUAD] = "quad",
    [SC_ENGINE_SAMPLER] = "sampler",
    [SC_ENGINE_DISC] = "disc",
    [SC_ENGINE_OPL]  = "opl",
    [SC_ENGINE_CART] = "cart"
};
const char *const song_role_ids[SC_SEAT_ROLE_COUNT] = { "chords", "bass", "arp", "lead", "section",
                                                        "drums" };

static const char *const k_character[SC_CHAR_COUNT] = { "native", "clean" };
static const char *const k_strum[] = { "up", "down", "alternate" };
static const char *const k_curve[] = { "even", "late", "early" };
static const char *const k_push[SC_PUSH_COUNT] = { "none", "16th", "8th", "quarter" };
const char *const song_mode_ids[SC_MODE_COUNT] = {
    "major", "minor", "dorian", "mixolydian", "phrygian", "lydian", "harmonic-minor", "melodic-minor",
    "locrian"
};
static const char *const k_pitch[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
static const char *const k_triad[] = { "maj", "min", "dim", "aug", "sus2", "sus4", "power", "key" };
static const char *const k_seventh[] = { "none", "b7", "maj7", "6", "dim7", "key" };
static const char *const k_tension[8] = { "9", "b9", "#9", "11", "#11", "13", "b13", "no5" };
static const char *const k_interval[12] = { "root", "b2", "2", "b3", "3", "4", "b5", "5", "b6", "6",
                                            "b7", "7" };
#define TRIAD_KEY SC_TRIAD_COUNT
#define SEV_KEY   SC_SEV_COUNT
#define PLAIN     "plain" /* pattern 0 */
#define COUNT(a)  ((int)(sizeof(a) / sizeof(a)[0]))

/* ---- The plain fields: one table for both directions --------------------------------- */

typedef enum { K_U8, K_I8, K_YESNO, K_GRID, K_WORD, K_COUNT, K_FLOAT, K_HEX32, K_HEX64 } kind;

typedef struct field {
    const char *key;
    kind        kind;
    size_t      at;
    int         lo, hi;
    int         over;              /* what the engine takes a number above hi for; K_WORD: what an unknown
                                      word becomes */
    const char *word;              /* one more value, which has a name */
    int         value;
    const char *const *words;      /* K_WORD: lo..hi */
} field;

#define SONG(k, t, m, lo, hi)  { k, t, offsetof(sc_song, m), lo, hi, hi, NULL, 0, NULL }
#define SEAT(k, t, m, lo, hi)  { k, t, offsetof(sc_seat, m), lo, hi, hi, NULL, 0, NULL }
#define BAND(k, t, m, lo, hi)  { k, t, offsetof(song_band, m), lo, hi, hi, NULL, 0, NULL }

static const field k_song[] = {
    SONG("tempo", K_FLOAT, tempo_bpm, 20, 400),
    SONG("swing", K_U8, swing_pct, 50, 75),
    SONG("swing-grid", K_GRID, swing_grid, 0, 0),
    SONG("swing-ease", K_YESNO, swing_ease, 0, 1),
    SONG("newer-parts", K_YESNO, drums_next, 0, 1),
    SONG("style-fills", K_YESNO, own_fills, 0, 1),
    SONG("tone", K_I8, tone, -100, 100),
    SONG("space", K_I8, space, -100, 100),
    SONG("pump", K_I8, pump, -100, 100),
    SONG("pump-release", K_U8, pump_release, 0, 255),
    SONG("pump-every-beat", K_YESNO, pump_four, 0, 1),
    SONG("width", K_U8, width, 0, 100),
    SONG("tape", K_U8, tape, 0, 100),
    SONG("vinyl", K_U8, vinyl, 0, 100),
    SONG("hardware", K_YESNO, hardware, 0, 1),
    SONG("seed", K_HEX64, seed, 0, 0)
};

static const field k_band[] = {
    { "engine", K_WORD, offsetof(song_band, engine), 0, SC_ENGINE_COUNT - 1, SC_ENGINE_CHIP, NULL, 0,
      song_engine_ids },
    { "richness", K_U8, offsetof(song_band, richness), 0, SC_RICHNESS_LEVELS - 1, 0, "style",
      SONG_AS_STYLE, NULL },
    BAND("drummer", K_YESNO, drummer, 0, 1),
    BAND("plain-drummer", K_YESNO, plain_drummer, 0, 1),
    BAND("take", K_COUNT, take, 0, 999999999),
    { "chords-tone", K_FLOAT, offsetof(song_band, chords_tone), 0, 1, 1, "style", -1, NULL },
    { "set-tone", K_U8, offsetof(song_band, set_tone), 0, 100, 100, "style", SONG_AS_STYLE, NULL },
    { "set-space", K_U8, offsetof(song_band, set_space), 0, 100, 100, "style", SONG_AS_STYLE, NULL },
    { "set-pump", K_U8, offsetof(song_band, set_pump), 0, 100, 100, "style", SONG_AS_STYLE, NULL },
    BAND("melody-frozen", K_YESNO, melody_frozen, 0, 1)
};

static const field k_seat[] = {
    SEAT("on", K_YESNO, enabled, 0, 1),
    SEAT("print", K_YESNO, print, 0, 1),
    SEAT("mixer-mute", K_YESNO, muted, 0, 1),
    SEAT("level", K_FLOAT, level, 0, 4),
    { "engine", K_WORD, offsetof(sc_seat, patch.engine), 0, SC_ENGINE_COUNT - 1, SC_ENGINE_CHIP, NULL, 0,
      song_engine_ids },
    { "character", K_WORD, offsetof(sc_seat, patch.character), 0, SC_CHAR_COUNT - 1, SC_CHAR_NATIVE, NULL, 0,
      k_character },
    SEAT("macro-tone", K_FLOAT, patch.macros[SC_MACRO_TONE], 0, 1),
    SEAT("macro-shape", K_FLOAT, patch.macros[SC_MACRO_SHAPE], 0, 1),
    SEAT("macro-motion", K_FLOAT, patch.macros[SC_MACRO_MOTION], 0, 1),
    SEAT("macro-space", K_FLOAT, patch.macros[SC_MACRO_SPACE], 0, 1),
    { "richness", K_U8, offsetof(sc_seat, richness), 0, SC_RICHNESS_LEVELS - 1, 0, "follow",
      SC_RICHNESS_FOLLOW, NULL },
    { "busy", K_U8, offsetof(sc_seat, feel.busy), 0, 100, 100, "bare", SC_BUSY_BARE, NULL },
    { "voicing", K_U8, offsetof(sc_seat, feel.voicing), 0, 6, 0, NULL, 0, NULL },
    SEAT("length", K_U8, feel.length_pct, 0, 120),
    SEAT("timing", K_I8, feel.timing_ms, -128, 127),
    SEAT("ghost-timing", K_I8, feel.ghost_ms, -128, 127),
    SEAT("hat-timing", K_I8, feel.hat_ms, -128, 127),
    SEAT("drag-least", K_U8, feel.drag_lo_ms, 0, 60),
    SEAT("drag-most", K_U8, feel.drag_hi_ms, 0, 60),
    SEAT("loose", K_U8, feel.loose_ms, 0, 255),
    SEAT("strum", K_U8, feel.strum_ms, 0, 255),
    { "arp-rate", K_U8, offsetof(sc_seat, feel.arp_rate), SC_ARP_RATE_MIN, SC_ARP_RATE_MAX, SC_ARP_RATE_MAX, "chip", 0, NULL },
    { "strum-direction", K_WORD, offsetof(sc_seat, feel.strum_dir), 0, COUNT(k_strum) - 1, SC_STRUM_UP, NULL, 0,
      k_strum },
    SEAT("accent-depth", K_U8, feel.accent_depth, 0, 100),
    SEAT("accent-shape", K_U8, feel.accent_shape, 0, 255),
    SEAT("balance", K_U8, feel.balance, 0, 100),
    SEAT("anticipate", K_YESNO, feel.anticipate, 0, 1),
    SEAT("ensemble", K_U8, patch.ensemble, 0, 100),
    SEAT("echo", K_U8, echo, 0, 100),
    SEAT("room", K_U8, room, 0, 100),
    SEAT("tone", K_U8, tone, 0, 100),
    SEAT("sweep", K_U8, sweep, 0, SC_MAX_LOOP_BARS),
    SEAT("pump", K_U8, pump, 0, 100),
    SEAT("swell-from", K_U8, swell_from, 0, 100),
    SEAT("swell-to", K_U8, swell_to, 0, 100),
    SEAT("swell-beats", K_U8, swell_beats, 0, 255),
    SEAT("swell-turn", K_U8, swell_turn, 0, 99),
    { "swell-curve", K_WORD, offsetof(sc_seat, swell_curve), 0, COUNT(k_curve) - 1, SC_SWELL_EVEN, NULL, 0, k_curve },
    SEAT("pan", K_I8, pan, -100, 100),
    SEAT("spread", K_U8, spread, 0, 100),
    SEAT("voice-cap", K_U8, voice_cap, 0, SC_MAX_VOICES),
    { "player", K_U8, offsetof(sc_seat, player), 0, 254, 254, "edited", 0xFF, NULL },
    SEAT("take-seed", K_HEX32, take_seed, 0, 0)
};

/* Keys with rules of their own. */
enum { X_FORM, X_CHORDS_COUNT }; /* beside the `chord` lines, here and in [kept-chords] */
static const char *const k_chords_extra[X_CHORDS_COUNT] = { "form" }; /* sc_chord.section */
enum { X_NAME, X_KEY, X_STYLE, X_FEEL, X_SONG_COUNT };
static const char *const k_song_extra[X_SONG_COUNT] = { "name", "key", "style", "feel" };
enum { X_DENSITY, X_PROGRESSION, X_MUTED, X_BAND_COUNT };
static const char *const k_band_extra[X_BAND_COUNT] = { "density", "progression", "muted-seats" };
enum { X_KEPT_MODE, X_KEPT_PROGRESSION, X_KEPT_STYLE, X_KEPT_SONG, X_KEPT_FORM, X_KEPT_COUNT };
static const char *const k_kept_extra[X_KEPT_COUNT] = { "mode", "progression", "other-style", "song",
                                                       "form" };
enum { X_ROLE, X_VOICE, X_PATTERN, X_SEATED, X_PICKED, X_SEAT_COUNT };
static const char *const k_seat_extra[X_SEAT_COUNT] = { "role", "voice", "pattern", "seated", "picked" };

/* ---- Shared rules ---------------------------------------------------------------------- */

void song_doc_init(song_doc *d)
{
    sc_song usual;
    sc_song_demo(&usual); /* for the roles of the usual lineup */
    memset(d, 0, sizeof *d);
    d->song.tempo_bpm = 100.0f;
    d->song.swing_pct = 50;
    d->song.swing_grid = 16;
    d->song.seed = usual.seed;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat_default(&d->song.seats[i], usual.seats[i].role);
        d->song.seats[i].take_seed = usual.seats[i].take_seed;
        d->song.seats[i].enabled = 0;
        d->band.chair[i].seated = SONG_SEATED_STYLE;
        d->band.chair[i].pick_role = d->band.chair[i].pick_voice = d->band.chair[i].pick_engine = SONG_AS_STYLE;
        d->band.chair[i].pick_style = -1;
    }
    d->band.style = d->band.progression = -1;
    d->kept.progression = d->kept.other_style = -1;
    d->band.tier = SC_TIER_GROOVE;
    d->band.richness = d->band.set_tone = d->band.set_space = d->band.set_pump = SONG_AS_STYLE;
    d->band.drummer = 1;
    d->band.chords_tone = -1.0f;
    sc_song_compile(&d->song);
}

/* Bytes of the UTF-8 character at p, 0 if it is not one. */
static size_t utf8_len(const unsigned char *p, size_t n)
{
    const size_t len = p[0] < 0x80 ? 1 : p[0] >= 0xC2 && p[0] < 0xE0 ? 2 : p[0] >= 0xE0 && p[0] < 0xF0 ? 3
                     : p[0] >= 0xF0 && p[0] < 0xF5 ? 4 : 0;
    if (len == 0 || len > n)
        return 0;
    for (size_t i = 1; i < len; ++i)
        if ((p[i] & 0xC0) != 0x80)
            return 0;
    if ((p[0] == 0xE0 && p[1] < 0xA0) || (p[0] == 0xED && p[1] > 0x9F) || (p[0] == 0xF0 && p[1] < 0x90) ||
        (p[0] == 0xF4 && p[1] > 0x8F))
        return 0;
    return len;
}

/* One line of whole characters without blanks around it. True if nothing had to change. */
static bool clean_name(char out[SONG_NAME_MAX], const char *p, size_t n)
{
    size_t k = 0;
    bool same = true;
    for (size_t i = 0; i < n;) {
        const unsigned char *c = (const unsigned char *)p + i;
        size_t len = utf8_len(c, n - i);
        char odd = 0; /* stands in for what no screen can show */
        if (len == 0 || c[0] < 0x20 || c[0] == 0x7F) {
            odd = c[0] < 0x20 ? ' ' : '?';
            same = false;
            len = 1;
        }
        const char *from = odd ? &odd : p + i;
        i += len;
        if (k == 0 && *from == ' ')
            continue;
        if (k + len >= SONG_NAME_MAX) {
            same = false;
            break;
        }
        memcpy(out + k, from, len);
        k += len;
    }
    while (k > 0 && out[k - 1] == ' ')
        --k;
    memset(out + k, 0, SONG_NAME_MAX - k);
    return same;
}

static bool voice_known(int v)
{
    return v <= SC_SEAT_ROLE_COUNT || SC_VOICE_IS_INSTRUMENT(v) || SC_VOICE_IS_KIT(v);
}

/* ---- Numbers with a point ---------------------------------------------------------------- */

/* The C library reads and writes them to the last bit, but with the decimal point of the caller's locale,
 * which is the caller's business. In a file it is always '.', so it is exchanged on the way. */

static bool in_number(char c) { return (c >= '0' && c <= '9') || c == '-' || c == '+' || c == 'e'; }

/* What the library wrote, for the file. */
static void to_file(char *s)
{
    char *to = s;
    while (*s) {
        if (in_number(*s)) {
            *to++ = *s++;
        } else { /* the only other thing in it */
            *to++ = '.';
            while (*s && !in_number(*s)) ++s;
        }
    }
    *to = 0;
}

/* `n` characters of a file for the library. False if they do not fit or cannot be a number: no
 * hexadecimal, no "nan", no "inf". */
static bool from_file(const char *p, size_t n, char *out, size_t cap)
{
    char point[16]; /* "0,0" */
    const int len = snprintf(point, sizeof point, "%.1f", 0.0) - 2;
    size_t k = 0;
    if (len < 1 || (size_t)len + 2 >= sizeof point)
        return false;
    for (size_t i = 0; i < n; ++i) {
        const bool is_point = p[i] == '.';
        const size_t more = is_point ? (size_t)len : 1u;
        if ((!is_point && !in_number(p[i])) || k + more >= cap)
            return false;
        memcpy(out + k, is_point ? point + 1 : p + i, more);
        k += more;
    }
    out[k] = 0;
    return k > 0;
}

/* ---- Writing --------------------------------------------------------------------------- */

typedef struct writer { char *out; size_t cap, n; bool full; } writer;

static void put(writer *w, const char *fmt, ...)
{
    va_list ap;
    if (w->full)
        return;
    va_start(ap, fmt);
    const int k = vsnprintf(w->out + w->n, w->cap - w->n, fmt, ap);
    va_end(ap);
    if (k < 0 || (size_t)k >= w->cap - w->n)
        w->full = true;
    else
        w->n += (size_t)k;
}

/* With as few digits as bring the same number back, but never fewer than stand before the point:
 * those would come out as "1e+02". */
static void put_float(writer *w, float v)
{
    char s[32];
    int digits = 1;
    for (float ten = 10.0f; v >= ten && digits < 9; ten *= 10.0f)
        ++digits;
    for (; digits <= 9; ++digits) {
        snprintf(s, sizeof s, "%.*g", digits, (double)v);
        if (strtof(s, NULL) == v)
            break;
    }
    to_file(s);
    put(w, "%s", s);
}

static int get_int(const field *f, const unsigned char *at)
{
    return f->kind == K_I8 ? (int)*(const int8_t *)at : (int)*at;
}

static void put_field(writer *w, const field *f, const void *base)
{
    const unsigned char *at = (const unsigned char *)base + f->at;
    put(w, "%s = ", f->key);
    if (f->kind == K_HEX32 || f->kind == K_COUNT) {
        uint32_t v;
        memcpy(&v, at, sizeof v);
        if (f->kind == K_COUNT && v > (uint32_t)f->hi)
            v = (uint32_t)f->hi;
        put(w, f->kind == K_HEX32 ? "0x%08lx" : "%lu", (unsigned long)v);
    } else if (f->kind == K_HEX64) {
        uint64_t v;
        memcpy(&v, at, sizeof v);
        put(w, "0x%llx", (unsigned long long)v);
    } else if (f->kind == K_FLOAT) {
        float v;
        memcpy(&v, at, sizeof v);
        if (f->word && v < 0.0f) {
            put(w, "%s", f->word);
        } else {
            if (!(v >= (float)f->lo)) v = (float)f->lo; /* not a number either */
            if (v > (float)f->hi) v = (float)f->hi;
            put_float(w, v);
        }
    } else {
        int v = get_int(f, at);
        if (f->kind == K_YESNO)
            put(w, "%s", v ? "yes" : "no");
        else if (f->kind == K_GRID)
            put(w, "%d", v == 8 ? 8 : 16);
        else if (f->word && v == f->value)
            put(w, "%s", f->word);
        else {
            v = v < f->lo ? f->lo : v > f->hi ? f->over : v;
            if (f->kind == K_WORD)
                put(w, "%s", f->words[v]);
            else
                put(w, "%d", v);
        }
    }
    put(w, "\n");
}

static void put_fields(writer *w, const field *f, int count, const void *base)
{
    for (int i = 0; i < count; ++i)
        put_field(w, &f[i], base);
}

static void put_chord(writer *w, uint8_t root, uint8_t mode, const sc_chord *c)
{
    static const char *const accidental[3] = { "", "b", "#" };
    char symbol[SC_SYMBOL_MAX];
    sc_slot f;
    sc_slot_unpack(c->h, &f);
    if (f.degree > 6) f.degree = 0; /* as the engine reads them */
    if (f.accidental > SC_ACC_SHARP) f.accidental = SC_ACC_NATURAL;
    if (f.triad >= SC_TRIAD_COUNT) f.triad = SC_TRIAD_MAJ;
    if (f.seventh >= SC_SEV_COUNT) f.seventh = SC_SEV_NONE;
    if (f.bass_iv > 11) f.bass_iv = 0;
    put(w, "chord = %s%d triad=%s seventh=%s", accidental[f.accidental], f.degree + 1,
        k_triad[f.triad_explicit ? f.triad : TRIAD_KEY], k_seventh[f.seventh_auto ? SEV_KEY : f.seventh]);
    if (f.tensions) {
        const char *sep = " tensions=";
        for (int b = 0; b < 8; ++b)
            if (f.tensions & (1u << b)) {
                put(w, "%s%s", sep, k_tension[b]);
                sep = ",";
            }
    }
    if (f.bass_iv)
        put(w, " bass=%s", k_interval[f.bass_iv]);
    const int longest = SC_MAX_LOOP_BARS * 16;
    put(w, " length=%d", c->length_16ths > longest ? longest : c->length_16ths);
    if (c->push > SC_PUSH_NONE && c->push < SC_PUSH_COUNT)
        put(w, " push=%s", k_push[c->push]);
    const int octave = c->top_octave < -1 ? -1 : c->top_octave > 9 ? 9 : c->top_octave;
    if (c->top_tone >= 0 && c->top_tone < SC_MAX_CHORD_NOTES)
        put(w, " top=%d", c->top_tone + 1);
    if (octave != 4)
        put(w, " top-octave=%d", octave);
    sc_chord_symbol(c, root, mode, SC_SYMBOL_FULL, symbol, NULL);
    put(w, " # %s\n", symbol);
}

/* "form = A8 A8 B8 A8". Marks that are no form are not kept. */
static void put_form(writer *w, const sc_chord *chords, int count)
{
    sc_section s[SC_MAX_SECTIONS];
    const int n = sc_chord_sections(chords, count, s, NULL);
    for (int i = 0; i < n; ++i)
        put(w, "%s%c%d%s", i ? " " : "form = ", 'A' + s[i].letter - 1, s[i].bars, i + 1 == n ? "\n" : "");
}

/* "2,8" */
static void put_seats(writer *w, uint8_t mask)
{
    const char *sep = "";
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (mask & (1u << i)) {
            put(w, "%s%d", sep, i + 1);
            sep = ",";
        }
    put(w, "%s\n", mask ? "" : "none");
}

/* "STRING BAND" as "string-band". */
static void put_slug(writer *w, const char *name)
{
    for (; name && *name; ++name)
        put(w, "%c", *name == ' ' ? '-' : *name >= 'A' && *name <= 'Z' ? *name + 32 : *name);
}

static const char *style_word(int style)
{
    const char *id = sc_style_id(style);
    return id ? id : "none";
}

/* Of either list; NULL for the player's own. */
static const char *progression_word(int prog)
{
    sc_style_prog p;
    return sc_style_prog_info(prog, &p) ? p.id : sc_progression_id(prog);
}

static void put_seat(writer *w, const song_doc *d, int i)
{
    const sc_seat *st = &d->song.seats[i];
    const song_chair *c = &d->band.chair[i];
    const uint8_t role = st->role < SC_SEAT_ROLE_COUNT ? st->role : (uint8_t)SC_SEAT_CHORDS;
    const uint8_t v = voice_known(st->patch.voice) ? st->patch.voice : 0;
    const uint8_t engine = st->patch.engine < SC_ENGINE_COUNT ? st->patch.engine : (uint8_t)SC_ENGINE_CHIP;
    const char *name = v == 0 ? "own" : v < SC_VOICE_BANK ? sc_voice_label(engine, (uint8_t)(v - 1))
                                                          : sc_voice_name(engine, v);
    const char *pattern = sc_pattern_id(role, st->feel.pattern);
    put(w, "\n[seat %d]\nrole = %s\nvoice = %d%s", i + 1, song_role_ids[role], v, name ? " # " : "");
    put_slug(w, name);
    if (st->feel.pattern == 0)
        put(w, "\npattern = " PLAIN "\n");
    else if (pattern)
        put(w, "\npattern = %s\n", pattern);
    else
        put(w, "\npattern = %d\n", st->feel.pattern);
    put_fields(w, k_seat, COUNT(k_seat), st);
    put(w, "seated = %s\n", c->seated == SONG_SEATED_NOBODY ? "nobody"
                            : c->seated >= 0 && c->seated < SC_SEAT_ROLE_COUNT ? song_role_ids[c->seated] : "style");
    if (c->pick_role >= SC_SEAT_ROLE_COUNT) {
        put(w, "picked = none\n");
        return;
    }
    put(w, "picked = role=%s style=%s", song_role_ids[c->pick_role], style_word(c->pick_style));
    if (c->pick_voice != SONG_AS_STYLE && voice_known(c->pick_voice))
        put(w, " voice=%d", c->pick_voice);
    if (c->pick_engine < SC_ENGINE_COUNT)
        put(w, " engine=%s", song_engine_ids[c->pick_engine]);
    put(w, "\n");
}

/* Only when there is something in it. */
static void put_kept(writer *w, const song_doc *d)
{
    const song_kept *k = &d->kept;
    const char *prog = k->count ? NULL : progression_word(k->progression), *other = progression_word(k->other_style);
    const char *end = memchr(k->song, 0, sizeof k->song);
    char name[SONG_NAME_MAX];
    (void)clean_name(name, k->song, end ? (size_t)(end - k->song) : sizeof k->song);
    if (!k->count && !prog && !other && !name[0])
        return;
    put(w, "\n[kept-chords]\n");
    if (other)
        put(w, "other-style = %s\n", other);
    if (name[0])
        put(w, "song = %s\n", name);
    if (prog)
        put(w, "progression = %s\n", prog);
    const uint8_t mode = k->key_mode < SC_MODE_COUNT ? k->key_mode : (uint8_t)SC_MODE_MAJOR;
    if (k->count)
        put(w, "mode = %s\n", song_mode_ids[mode]);
    for (int i = 0; i < k->count && i < SC_MAX_CHORDS; ++i)
        put_chord(w, d->song.key_root, mode, &k->chord[i]);
    put_form(w, k->chord, k->count);
}

size_t song_write(const song_doc *d, char *out, size_t cap)
{
    writer w = { out, cap, 0, false };
    const sc_song *s = &d->song;
    char name[SONG_NAME_MAX];
    const char *end = memchr(d->name, 0, sizeof d->name);
    if (!out || cap == 0)
        return 0;
    (void)clean_name(name, d->name, end ? (size_t)(end - d->name) : sizeof d->name);
    const char *feel = sc_style_feel_id(d->band.style, s->feel);
    const char *prog = progression_word(d->band.progression), *tier = sc_tier_id(d->band.tier);

    put(&w, "sidecartridge song %d.%d\nname =%s%s\n", SONG_FORMAT_MAJOR, SONG_FORMAT_MINOR, name[0] ? " " : "",
        name);
    put(&w, "key = %s %s\nstyle = %s\n", k_pitch[s->key_root % 12],
        song_mode_ids[s->key_mode < SC_MODE_COUNT ? s->key_mode : SC_MODE_MAJOR], style_word(d->band.style));
    if (feel)
        put(&w, "feel = %s\n", feel);
    else
        put(&w, "feel = %d\n", s->feel);
    put_fields(&w, k_song, COUNT(k_song), s);

    put(&w, "\n[chords]\n");
    for (int i = 0; i < s->chord_count && i < SC_MAX_CHORDS; ++i)
        put_chord(&w, s->key_root, s->key_mode, &s->chords[i]);
    put_form(&w, s->chords, s->chord_count);

    put(&w, "\n[band]\ndensity = %s\nprogression = %s\n", tier ? tier : sc_tier_id(SC_TIER_GROOVE),
        prog ? prog : "none");
    put(&w, "muted-seats = ");
    put_seats(&w, d->band.muted);
    put_fields(&w, k_band, COUNT(k_band), &d->band);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        put_seat(&w, d, i);
    put_kept(&w, d);
    put(&w, "\nend\n");
    if (w.full) {
        out[0] = 0;
        return 0;
    }
    return w.n;
}

/* ---- Reading --------------------------------------------------------------------------- */

typedef struct span { const char *p; size_t n; } span;
typedef struct later { span text; int line; } later; /* understood once the whole file is read */

enum { IN_SONG = 0, IN_CHORDS, IN_BAND, IN_KEPT, IN_SEAT, IN_UNKNOWN = IN_SEAT + SC_MAX_SEATS, SECTIONS };

typedef struct reader {
    song_doc     doc;
    song_report *rep;
    int          line;
    int          section;
    bool         ended;
    bool         seen_section[SECTIONS];
    bool         seen[SECTIONS][COUNT(k_seat) + X_SEAT_COUNT]; /* the seats have most keys */
    later        feel, form, kept_form, pattern[SC_MAX_SEATS], lost_role[SC_MAX_SEATS];
} reader;

static bool is(span s, const char *word)
{
    return strlen(word) == s.n && memcmp(s.p, word, s.n) == 0;
}

static int find(span s, const char *const *words, int count)
{
    for (int i = 0; i < count; ++i)
        if (is(s, words[i]))
            return i;
    return -1;
}

/* A piece of the file for a message, in characters any screen has. */
static const char *shown(span s, char out[28])
{
    size_t n = s.n < 24 ? s.n : 24;
    for (size_t i = 0; i < n; ++i)
        out[i] = s.p[i] > 0x20 && s.p[i] < 0x7F ? s.p[i] : s.p[i] == ' ' ? ' ' : '?';
    if (s.n > n) {
        memcpy(out + n, "..", 2);
        n += 2;
    }
    out[n] = 0;
    return out;
}

static bool fail(reader *r, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    r->rep->error.line = r->line;
    vsnprintf(r->rep->error.text, sizeof r->rep->error.text, fmt, ap);
    va_end(ap);
    return false;
}

static void warn(reader *r, int line, const char *fmt, ...)
{
    if (r->rep->warnings < SONG_WARNINGS_MAX) {
        song_note *n = &r->rep->warning[r->rep->warnings];
        va_list ap;
        va_start(ap, fmt);
        n->line = line;
        vsnprintf(n->text, sizeof n->text, fmt, ap);
        va_end(ap);
    }
    ++r->rep->warnings; /* bounded by the lines of a file */
}

static bool is_blank(char c) { return c == ' ' || c == '\t'; }

static span trim(span s)
{
    while (s.n && is_blank(s.p[0])) { ++s.p; --s.n; }
    while (s.n && is_blank(s.p[s.n - 1])) --s.n;
    return s;
}

/* The next word of a value, empty at its end. */
static span word(span *s)
{
    span w;
    *s = trim(*s);
    w.p = s->p;
    w.n = 0;
    while (w.n < s->n && !is_blank(s->p[w.n])) ++w.n;
    s->p += w.n;
    s->n -= w.n;
    return w;
}

/* Up to `at` and what follows it. False if it is not there. */
static bool split(span s, char at, span *left, span *right)
{
    const char *p = s.n ? memchr(s.p, at, s.n) : NULL;
    if (!p)
        return false;
    left->p = s.p;
    left->n = (size_t)(p - s.p);
    right->p = p + 1;
    right->n = s.n - left->n - 1;
    return true;
}

static bool whole(span s, long lo, long hi, long *out)
{
    size_t i = s.n && s.p[0] == '-' ? 1 : 0;
    long v = 0;
    if (i == s.n || s.n - i > 9)
        return false;
    for (size_t k = i; k < s.n; ++k) {
        if (s.p[k] < '0' || s.p[k] > '9')
            return false;
        v = v * 10 + (s.p[k] - '0');
    }
    *out = i ? -v : v;
    return *out >= lo && *out <= hi;
}

static bool hex(span s, size_t digits, uint64_t *out)
{
    *out = 0;
    if (s.n < 3 || s.n > 2 + digits || s.p[0] != '0' || s.p[1] != 'x')
        return false;
    for (size_t k = 2; k < s.n; ++k) {
        const char c = s.p[k];
        const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                    : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (v < 0)
            return false;
        *out = *out << 4 | (uint64_t)v;
    }
    return true;
}

static bool real(span s, int lo, int hi, float *out)
{
    char b[64], *end;
    if (s.n >= 32 || !from_file(s.p, s.n, b, sizeof b))
        return false;
    *out = strtof(b, &end);
    return *end == 0 && end != b && *out >= (float)lo && *out <= (float)hi;
}

static bool read_field(reader *r, const field *f, void *base, span v)
{
    unsigned char *at = (unsigned char *)base + f->at;
    char s[28];
    long n = 0;
    if (f->word && is(v, f->word)) {
        const float x = (float)f->value;
        if (f->kind == K_FLOAT)
            memcpy(at, &x, sizeof x);
        else
            *at = (uint8_t)f->value;
        return true;
    }
    switch (f->kind) {
    case K_YESNO:
        if (!is(v, "yes") && !is(v, "no"))
            return fail(r, "%s must be yes or no", f->key);
        *at = is(v, "yes");
        return true;
    case K_GRID:
        if (!is(v, "8") && !is(v, "16"))
            return fail(r, "%s must be 8 or 16", f->key);
        *at = is(v, "8") ? 8 : 16;
        return true;
    case K_WORD:
        n = find(v, f->words, f->hi + 1);
        if (n < 0)
            warn(r, r->line, "unknown %s '%s', using %s", f->key, shown(v, s), f->words[f->over]);
        *at = (uint8_t)(n < 0 ? f->over : n);
        return true;
    case K_HEX32:
    case K_HEX64: {
        uint64_t x;
        if (!hex(v, f->kind == K_HEX32 ? 8 : 16, &x))
            return fail(r, "%s must be 0x and up to %d digits", f->key, f->kind == K_HEX32 ? 8 : 16);
        const uint32_t half = (uint32_t)x;
        if (f->kind == K_HEX32)
            memcpy(at, &half, sizeof half);
        else
            memcpy(at, &x, sizeof x);
        return true;
    }
    case K_FLOAT: {
        float x;
        if (!real(v, f->lo, f->hi, &x))
            break;
        memcpy(at, &x, sizeof x);
        return true;
    }
    default:
        if (!whole(v, f->lo, f->hi, &n))
            break;
        if (f->kind == K_COUNT) {
            const uint32_t x = (uint32_t)n;
            memcpy(at, &x, sizeof x);
        } else {
            *at = (uint8_t)n; /* an int8_t keeps its bits */
        }
        return true;
    }
    return fail(r, "%s must be %d to %d%s%s", f->key, f->lo, f->hi, f->word ? " or " : "", f->word ? f->word : "");
}

static bool read_key(reader *r, span v)
{
    static const int8_t natural[7] = { 9, 11, 0, 2, 4, 5, 7 }; /* A to G */
    const span note = word(&v), mode = word(&v);
    char s[28];
    int pc = note.n >= 1 && note.p[0] >= 'A' && note.p[0] <= 'G' ? natural[note.p[0] - 'A'] : -1;
    if (pc >= 0 && note.n == 2 && (note.p[1] == 'b' || note.p[1] == '#'))
        pc = (pc + (note.p[1] == '#' ? 1 : 11)) % 12;
    else if (note.n != 1)
        pc = -1;
    if (pc < 0 || mode.n == 0 || trim(v).n)
        return fail(r, "key must be a note and a mode, like Eb minor");
    int m = find(mode, song_mode_ids, SC_MODE_COUNT);
    if (m < 0) {
        warn(r, r->line, "unknown mode '%s', using major", shown(mode, s));
        m = SC_MODE_MAJOR;
    }
    r->doc.song.key_root = (uint8_t)pc;
    r->doc.song.key_mode = (uint8_t)m;
    return true;
}

/* "none" or an id of a table; one this build does not know counts as none. */
static int16_t read_id(reader *r, const char *what, span v, int count, const char *(*id_of)(int))
{
    char s[28];
    for (int i = 0; i < count; ++i)
        if (is(v, id_of(i)))
            return (int16_t)i;
    if (!is(v, "none"))
        warn(r, r->line, "unknown %s '%s'", what, shown(v, s));
    return -1;
}

static int16_t read_progression(reader *r, span v)
{
    char id[SONG_LINE_MAX + 1];
    memcpy(id, v.p, v.n); /* never longer than a line */
    id[v.n] = 0;
    const int prog = sc_style_prog_find(id);
    return prog >= 0 ? (int16_t)prog : read_id(r, "progression", v, sc_progression_count(), sc_progression_id);
}

static bool read_tensions(reader *r, span v, uint8_t *bits)
{
    char s[28];
    span one, rest = v;
    bool more = true;
    while (more) {
        const span all = rest;
        more = split(all, ',', &one, &rest);
        if (!more)
            one = all;
        const int b = find(one, k_tension, 8);
        if (b < 0)
            return fail(r, "unknown tension '%s'", shown(one, s));
        if (*bits & (1u << b))
            return fail(r, "tension %s twice", k_tension[b]);
        *bits = (uint8_t)(*bits | 1u << b);
    }
    return true;
}

static bool read_seats(reader *r, span v, uint8_t *mask)
{
    span one, rest = v;
    long n = 0;
    if (is(v, "none"))
        return true;
    for (bool more = true; more;) {
        const span all = rest;
        more = split(all, ',', &one, &rest);
        if (!whole(trim(more ? one : all), 1, SC_MAX_SEATS, &n))
            return fail(r, "muted-seats must be none, or numbers from 1 to %d like 2,8", SC_MAX_SEATS);
        if (*mask & (1u << (n - 1)))
            return fail(r, "seat %ld is in muted-seats twice", n);
        *mask = (uint8_t)(*mask | 1u << (n - 1));
    }
    return true;
}

static bool read_chord(reader *r, span v, sc_chord *chords, uint8_t *count)
{
    enum { A_TRIAD, A_SEVENTH, A_TENSIONS, A_BASS, A_LENGTH, A_PUSH, A_TOP, A_OCTAVE, A_COUNT };
    static const char *const attr[A_COUNT] = { "triad", "seventh", "tensions", "bass", "length", "push", "top",
                                               "top-octave" };
    char s[28];
    bool seen[A_COUNT] = { false };
    sc_chord c;
    sc_slot f;
    long n = 0;
    if (*count >= SC_MAX_CHORDS)
        return fail(r, "more than %d chords", SC_MAX_CHORDS);
    memset(&c, 0, sizeof c);
    memset(&f, 0, sizeof f);
    c.top_tone = -1;
    c.top_octave = 4;
    c.length_16ths = 16;

    span degree = word(&v);
    if (degree.n == 2 && (degree.p[0] == 'b' || degree.p[0] == '#')) {
        f.accidental = degree.p[0] == 'b' ? SC_ACC_FLAT : SC_ACC_SHARP;
        ++degree.p;
        --degree.n;
    }
    if (degree.n != 1 || !whole(degree, 1, 7, &n))
        return fail(r, "a chord starts with its degree, 1 to 7, b or # before it");
    f.degree = (uint8_t)(n - 1);

    for (span t = word(&v); t.n; t = word(&v)) {
        span key, val;
        if (!split(t, '=', &key, &val))
            return fail(r, "'%s' is not part of a chord", shown(t, s));
        const int a = find(key, attr, A_COUNT);
        if (a < 0) {
            warn(r, r->line, "unknown chord part '%s' skipped", shown(key, s));
            continue;
        }
        if (seen[a])
            return fail(r, "%s twice in one chord", attr[a]);
        seen[a] = true;
        int k = 0;
        switch (a) {
        case A_TRIAD:
            k = find(val, k_triad, COUNT(k_triad));
            f.triad_explicit = k != TRIAD_KEY;
            f.triad = (uint8_t)(k == TRIAD_KEY ? 0 : k);
            break;
        case A_SEVENTH:
            k = find(val, k_seventh, COUNT(k_seventh));
            f.seventh_auto = k == SEV_KEY;
            f.seventh = (uint8_t)(k == SEV_KEY ? 0 : k);
            break;
        case A_TENSIONS:
            if (!read_tensions(r, val, &f.tensions))
                return false;
            break;
        case A_BASS:
            k = find(val, k_interval, 12);
            f.bass_iv = (uint8_t)k;
            break;
        case A_LENGTH:
            if (!whole(val, 0, SC_MAX_LOOP_BARS * 16, &n))
                return fail(r, "a chord's length must be 0 to %d", SC_MAX_LOOP_BARS * 16);
            c.length_16ths = (uint16_t)n;
            break;
        case A_PUSH:
            k = find(val, k_push, SC_PUSH_COUNT);
            c.push = (uint8_t)k;
            break;
        case A_TOP:
            if (!whole(val, 1, SC_MAX_CHORD_NOTES, &n))
                return fail(r, "top must be 1 to %d", SC_MAX_CHORD_NOTES);
            c.top_tone = (int8_t)(n - 1);
            break;
        default:
            if (!whole(val, -1, 9, &n))
                return fail(r, "top-octave must be -1 to 9");
            c.top_octave = (int8_t)n;
            break;
        }
        if (k < 0)
            return fail(r, "unknown %s '%s' in a chord", attr[a], shown(val, s));
    }
    sc_slot_pack(c.h, &f);
    chords[(*count)++] = c;
    return true;
}

bool song_chord_read(const char *text, sc_chord *out, song_note *why)
{
    song_report rep;
    reader r;
    uint8_t count = 0;
    memset(&rep, 0, sizeof rep);
    memset(&r, 0, sizeof r);
    r.rep = &rep;
    const span v = { text, strlen(text) };
    const bool ok = read_chord(&r, v, out, &count) && rep.warnings == 0;
    *why = rep.warnings ? rep.warning[0] : rep.error;
    return ok;
}

/* The marks of a form line, once all its chords are there. It must fit them exactly, or there is no form. */
static void take_form(reader *r, const later *form, sc_chord *chords, int count)
{
    span v = form->text;
    char s[28];
    int sections = 0, bar = 0, next = 0, at = 0;
    bool fits = true;
    if (!form->line)
        return;
    for (span one = word(&v); one.n && fits; one = word(&v)) {
        const span number = { one.p + 1, one.n - 1 };
        long bars = 0;
        fits = one.p[0] >= 'A' && one.p[0] < 'A' + SC_SECTION_LETTERS && whole(number, 1, SC_MAX_LOOP_BARS, &bars);
        while (next < count && at < bar * 16)
            at += chords[next++].length_16ths;
        while (next > 0 && next < count && chords[next].length_16ths == 0)
            ++next; /* one that lasts for nothing starts no section */
        fits = fits && next < count && at == bar * 16;
        if (fits)
            chords[next].section = (uint8_t)(one.p[0] - 'A' + 1);
        bar += (int)bars;
        ++sections;
    }
    while (next < count)
        at += chords[next++].length_16ths;
    if (fits && at == bar * 16 && sc_chord_sections(chords, count, NULL, NULL) == sections && sections)
        return;
    for (int i = 0; i < count; ++i)
        chords[i].section = 0;
    warn(r, form->line, "the form '%s' does not fit the chords and is left out", shown(form->text, s));
}

static bool read_kept(reader *r, span key, span v)
{
    song_kept *k = &r->doc.kept;
    char s[28];
    if (is(key, "chord"))
        return read_chord(r, v, k->chord, &k->count);
    const int which = find(key, k_kept_extra, X_KEPT_COUNT);
    if (which < 0) {
        warn(r, r->line, "unknown setting '%s' skipped", shown(key, s));
        return true;
    }
    if (r->seen[IN_KEPT][which])
        return fail(r, "%s is there twice", k_kept_extra[which]);
    r->seen[IN_KEPT][which] = true;
    if (which == X_KEPT_MODE) {
        const int m = find(v, song_mode_ids, SC_MODE_COUNT);
        if (m < 0)
            warn(r, r->line, "unknown mode '%s', using major", shown(v, s));
        k->key_mode = (uint8_t)(m < 0 ? SC_MODE_MAJOR : m);
    } else if (which == X_KEPT_FORM) {
        r->kept_form.text = v;
        r->kept_form.line = r->line;
    } else if (which == X_KEPT_SONG) {
        if (!clean_name(k->song, v.p, v.n))
            warn(r, r->line, "the name was too long or had characters that cannot be shown");
    } else {
        *(which == X_KEPT_STYLE ? &k->other_style : &k->progression) = read_progression(r, v);
    }
    return true;
}

static bool read_picked(reader *r, song_chair *c, span v)
{
    enum { P_ROLE, P_STYLE, P_VOICE, P_ENGINE, P_COUNT };
    static const char *const part[P_COUNT] = { "role", "style", "voice", "engine" };
    song_chair p = *c;
    bool seen[P_COUNT] = { false }, lost = false;
    char s[28];
    if (is(v, "none"))
        return true;
    p.pick_voice = p.pick_engine = SONG_AS_STYLE;
    for (span t = word(&v); t.n; t = word(&v)) {
        span key, val;
        const int a = split(t, '=', &key, &val) ? find(key, part, P_COUNT) : -1;
        long n = 0;
        int k;
        if (a < 0 || seen[a])
            return fail(r, "'%s' does not belong in picked", shown(t, s));
        seen[a] = true;
        switch (a) {
        case P_ROLE:
            k = find(val, song_role_ids, SC_SEAT_ROLE_COUNT);
            lost = lost || k < 0;
            p.pick_role = (uint8_t)k;
            break;
        case P_STYLE:
            p.pick_style = read_id(r, "style", val, sc_style_count(), sc_style_id);
            lost = lost || (p.pick_style < 0 && !is(val, "none"));
            break;
        case P_VOICE:
            if (!whole(val, 0, 254, &n))
                return fail(r, "voice must be 0 to 254");
            lost = lost || !voice_known((int)n);
            p.pick_voice = (uint8_t)n;
            break;
        default:
            k = find(val, song_engine_ids, SC_ENGINE_COUNT);
            lost = lost || k < 0;
            p.pick_engine = (uint8_t)k;
            break;
        }
    }
    if (!seen[P_ROLE] || !seen[P_STYLE])
        return fail(r, "picked needs a role and a style");
    if (lost)
        warn(r, r->line, "a sound picked by hand is not known here and was left out");
    else
        *c = p;
    return true;
}

static bool read_extra(reader *r, int which, span v)
{
    char s[28];
    long n = 0;
    song_band *b = &r->doc.band;
    if (r->section == IN_SONG) {
        switch (which) {
        case X_NAME:
            if (!clean_name(r->doc.name, v.p, v.n))
                warn(r, r->line, "the name was too long or had characters that cannot be shown");
            return true;
        case X_KEY:
            return read_key(r, v);
        case X_STYLE:
            b->style = read_id(r, "style", v, sc_style_count(), sc_style_id);
            return true;
        default:
            r->feel.text = v;
            r->feel.line = r->line;
            return true;
        }
    }
    if (r->section == IN_BAND) {
        if (which == X_PROGRESSION) {
            b->progression = read_progression(r, v);
            return true;
        }
        if (which == X_MUTED)
            return read_seats(r, v, &b->muted);
        for (int t = 0; t < SC_TIER_COUNT; ++t)
            if (is(v, sc_tier_id(t))) {
                b->tier = (uint8_t)t;
                return true;
            }
        warn(r, r->line, "unknown density '%s', using %s", shown(v, s), sc_tier_id(b->tier));
        return true;
    }
    const int seat = r->section - IN_SEAT;
    sc_seat *st = &r->doc.song.seats[seat];
    switch (which) {
    case X_ROLE: {
        const int role = find(v, song_role_ids, SC_SEAT_ROLE_COUNT);
        if (role >= 0) {
            st->role = (uint8_t)role;
        } else {
            r->lost_role[seat].text = v;
            r->lost_role[seat].line = r->line;
        }
        return true;
    }
    case X_VOICE:
        if (!whole(v, 0, 255, &n))
            return fail(r, "voice must be 0 to 255");
        if (!voice_known((int)n)) {
            warn(r, r->line, "unknown instrument %ld, seat %d plays its role's own sound", n, seat + 1);
            n = 0;
        }
        st->patch.voice = (uint8_t)n;
        return true;
    case X_PATTERN:
        r->pattern[seat].text = v;
        r->pattern[seat].line = r->line;
        return true;
    case X_SEATED: {
        const int role = find(v, song_role_ids, SC_SEAT_ROLE_COUNT);
        if (role < 0 && !is(v, "style") && !is(v, "nobody"))
            warn(r, r->line, "unknown role '%s', leaving the chair to the style", shown(v, s));
        b->chair[seat].seated = (int8_t)(role >= 0 ? role : is(v, "nobody") ? SONG_SEATED_NOBODY : SONG_SEATED_STYLE);
        return true;
    }
    default:
        return read_picked(r, &b->chair[seat], v);
    }
}

static bool read_section(reader *r, span s)
{
    char b[28];
    span name = { s.p + 1, s.n - 2 }, what = name;
    long n = 0;
    if (s.n < 2 || s.p[s.n - 1] != ']')
        return fail(r, "a section must end with ]");
    const span first = word(&what), number = trim(what);
    int to = IN_UNKNOWN;
    if (is(name, "chords"))
        to = IN_CHORDS;
    else if (is(name, "band"))
        to = IN_BAND;
    else if (is(name, "kept-chords"))
        to = IN_KEPT;
    else if (is(first, "seat")) {
        if (!whole(number, 1, SC_MAX_SEATS, &n))
            return fail(r, "seats are numbered 1 to %d", SC_MAX_SEATS);
        to = IN_SEAT + (int)n - 1;
    }
    if (to == IN_UNKNOWN)
        warn(r, r->line, "unknown section '%s' skipped", shown(name, b));
    else if (r->seen_section[to])
        return fail(r, "section '%s' is there twice", shown(name, b));
    r->seen_section[to] = true;
    r->section = to;
    return true;
}

static bool read_line(reader *r, span s)
{
    char b[28];
    span key, val;
    if (s.n == 0 || s.p[0] == '#')
        return true;
    if (r->ended)
        return fail(r, "there is more after the end");
    /* a # between blanks begins a comment, but not in the name; "#4" is a chord */
    const char *const name_key = r->section == IN_SONG ? "name" : r->section == IN_KEPT ? "song" : NULL;
    const bool is_name = name_key && split(s, '=', &key, &val) && is(trim(key), name_key);
    for (size_t i = 1; i < s.n && !is_name; ++i)
        if (s.p[i] == '#' && is_blank(s.p[i - 1]) && (i + 1 == s.n || is_blank(s.p[i + 1])))
            s.n = i;
    s = trim(s);
    if (is(s, "end")) {
        r->ended = true;
        return true;
    }
    if (s.p[0] == '[')
        return read_section(r, s);
    if (r->section == IN_UNKNOWN)
        return true;
    if (!split(s, '=', &key, &val) || trim(key).n == 0)
        return fail(r, "'%s' is not a setting", shown(s, b));
    key = trim(key);
    val = trim(val);

    if (r->section == IN_CHORDS) {
        if (is(key, "chord"))
            return read_chord(r, val, r->doc.song.chords, &r->doc.song.chord_count);
        const int which = find(key, k_chords_extra, X_CHORDS_COUNT);
        if (which >= 0) {
            if (r->seen[IN_CHORDS][which])
                return fail(r, "%s is there twice", k_chords_extra[which]);
            r->seen[IN_CHORDS][which] = true;
            r->form.text = val;
            r->form.line = r->line;
            return true;
        }
        warn(r, r->line, "unknown setting '%s' skipped", shown(key, b));
        return true;
    }
    if (r->section == IN_KEPT)
        return read_kept(r, key, val);
    const field *f = r->section == IN_SONG ? k_song : r->section == IN_BAND ? k_band : k_seat;
    const int count = r->section == IN_SONG ? COUNT(k_song) : r->section == IN_BAND ? COUNT(k_band) : COUNT(k_seat);
    const char *const *extra = r->section == IN_SONG ? k_song_extra
                             : r->section == IN_BAND ? k_band_extra : k_seat_extra;
    const int extras = r->section == IN_SONG ? (int)X_SONG_COUNT : r->section == IN_BAND ? (int)X_BAND_COUNT
                                                                                         : (int)X_SEAT_COUNT;
    int at = find(key, extra, extras);
    for (int i = 0; i < count && at < 0; ++i)
        if (is(key, f[i].key))
            at = extras + i;
    if (at < 0) {
        warn(r, r->line, "unknown setting '%s' skipped", shown(key, b));
        return true;
    }
    if (r->seen[r->section][at])
        return fail(r, "%s is there twice", shown(key, b));
    r->seen[r->section][at] = true;
    if (at < extras)
        return read_extra(r, at, val);
    void *base = r->section == IN_SONG ? (void *)&r->doc.song : r->section == IN_BAND ? (void *)&r->doc.band
                                       : (void *)&r->doc.song.seats[r->section - IN_SEAT];
    return read_field(r, &f[at - extras], base, val);
}

/* "sidecartridge song 1.2" */
static bool read_version(reader *r, span s)
{
    span major, minor;
    long a = 0, b = 0;
    const bool title = is(word(&s), "sidecartridge") && is(word(&s), "song");
    if (!title)
        return fail(r, "this is not a song file");
    if (!split(trim(s), '.', &major, &minor) || !whole(major, 1, 999999999, &a) || !whole(minor, 0, 999999999, &b))
        return fail(r, "the format version cannot be read");
    if (a > SONG_FORMAT_MAJOR) {
        r->rep->newer = true;
        return fail(r, "made by a newer version of sidecartridge (format %ld); update to open it", a);
    }
    if (a == SONG_FORMAT_MAJOR && b > SONG_FORMAT_MINOR)
        warn(r, r->line, "made by a newer version; what this one does not know is left out");
    return true;
}

/* The pattern a style gives a seat, for one that is not known here. */
static uint8_t style_pattern(const song_doc *d, int seat)
{
    sc_song s = d->song;
    int style = d->band.style;
    for (int i = 0; style < 0 && i < sc_style_count(); ++i)
        if (!strcmp(sc_style_id(i), "pop"))
            style = i; /* a plain one */
    return sc_song_seat_player(&s, seat, s.seats[seat].role, style, d->band.tier) ? s.seats[seat].feel.pattern : 0;
}

/* What could not be understood before everything was read. */
static bool finish(reader *r)
{
    sc_song *song = &r->doc.song;
    char s[28];
    long n = 0;
    if (!r->ended)
        return fail(r, "the file is cut short: its last line is not 'end'");
    r->line = 0;
    if (!r->seen[IN_SONG][X_KEY] || !r->seen[IN_SONG][X_SONG_COUNT] || !r->seen_section[IN_CHORDS])
        return fail(r, "the %s missing", !r->seen[IN_SONG][X_KEY] ? "key is"
                                         : !r->seen_section[IN_CHORDS] ? "chords are" : "tempo is");
    take_form(r, &r->form, song->chords, song->chord_count);
    take_form(r, &r->kept_form, r->doc.kept.chord, r->doc.kept.count);
    if (r->doc.kept.count) { /* the chords are what counts */
        r->doc.kept.progression = -1;
        if (!r->seen[IN_KEPT][X_KEPT_MODE])
            r->doc.kept.key_mode = song->key_mode;
    }
    if (r->feel.line) {
        const int count = sc_style_feel_count(r->doc.band.style);
        int k = 0;
        while (k < count && !is(r->feel.text, sc_style_feel_id(r->doc.band.style, k)))
            ++k;
        if (k < count)
            song->feel = (uint8_t)k;
        else if (whole(r->feel.text, 0, 255, &n))
            song->feel = (uint8_t)n;
        else
            warn(r, r->feel.line, "unknown feel '%s', using the style's first", shown(r->feel.text, s));
    }
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat *st = &song->seats[i];
        const later *p = &r->pattern[i], *lost = &r->lost_role[i];
        if (lost->line) {
            warn(r, lost->line, "unknown role '%s', nobody sits on seat %d", shown(lost->text, s), i + 1);
            st->enabled = 0;
            continue;
        }
        if (!p->line || is(p->text, PLAIN))
            continue;
        int k = 1;
        const char *id = sc_pattern_id(st->role, (uint8_t)k);
        while (id && !is(p->text, id))
            id = ++k < 256 ? sc_pattern_id(st->role, (uint8_t)k) : NULL;
        if (id) {
            st->feel.pattern = (uint8_t)k;
        } else if (whole(p->text, 0, 255, &n)) {
            st->feel.pattern = (uint8_t)n;
        } else {
            st->feel.pattern = style_pattern(&r->doc, i);
            warn(r, p->line, "unknown pattern '%s', seat %d plays another", shown(p->text, s), i + 1);
        }
    }
    sc_song_compile(song);
    return true;
}

bool song_read(song_doc *d, const char *text, size_t len, song_report *report)
{
    song_report own;
    reader r;
    memset(&r, 0, sizeof r);
    r.rep = report ? report : &own;
    memset(r.rep, 0, sizeof *r.rep);
    song_doc_init(&r.doc);
    if (len > SONG_TEXT_MAX)
        return fail(&r, "too big for a song file");
    if (len >= 3 && !memcmp(text, "\xEF\xBB\xBF", 3)) { /* some editors put this in front */
        text += 3;
        len -= 3;
    }
    for (size_t at = 0; at < len;) {
        const char *nl = memchr(text + at, '\n', len - at);
        span s = { text + at, nl ? (size_t)(nl - text) - at : len - at };
        at += s.n + 1;
        ++r.line;
        if (s.n && s.p[s.n - 1] == '\r')
            --s.n;
        if (s.n > SONG_LINE_MAX)
            return fail(&r, "the line is too long");
        for (size_t i = 0; i < s.n; ++i)
            if (((unsigned char)s.p[i] < 0x20 && s.p[i] != '\t') || s.p[i] == 0x7F)
                return fail(&r, r.line == 1 ? "this is not a song file" : "there is something in it that is not text");
        if (!(r.line == 1 ? read_version(&r, s) : read_line(&r, trim(s))))
            return false;
    }
    if (r.line == 0)
        return fail(&r, "the file is empty");
    if (!finish(&r))
        return false;
    *d = r.doc;
    return true;
}
