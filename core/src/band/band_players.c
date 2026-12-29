/* Styles and progressions: the band tables applied to a song. Control thread only. */
#include "band_looks.h"
#include "../sc_internal.h"
#include "band_bare.h"
#include "band_comp.h"
#include "band_drums.h"
#include "band_new_styles.h"
#include "band_tables.h"

#include <string.h>

/* ---- Starting levels --------------------------------------------------------
 *
 * Patterns differ by 19 dB in how much of the bar they fill, so one level per role cannot
 * balance a band. The tables hold the measured loudness of every pattern: RMS at level 1,
 * per mille of full scale, averaged over six progressions, 84 and 124 BPM and richness 0
 * and 1, at the swing of the styles that use it, with the Shape set below and the default
 * chip sounds. The chords get a common loudness, short stabs as much of it as their peaks
 * allow, and the bass and the section are set against what the chords reach.
 * test_band_play renders every style and fails when a pattern, a sound or a level drifts
 * away from this. tools/bandgen/loudness.c measures a new pattern. This table and those of the fullness, the
 * effects and the width end with what the later styles bring (band_new_styles.h, generated). */
#define CHORDS_RMS      0.0325f /* target */
#define CHORDS_MAX      0.19f   /* level cap: three or four stabbed pulses peak high */
#define BASS_OVER       1.41f   /* bass RMS over chords RMS: +3 dB */
#define SECTION_OVER    0.50f   /* section: -6 dB; with dynamics the chords come to a little less than their table */
#define SECTION_LOUD    139
#define LEVEL_DRUMS     0.35f

static const uint16_t k_comp_loud[] = { /* sc_band_comp_id order */
    310, 141, 147, 187, 171, 123, 139,  83, 140, 131, /* vamp_half .. metal_chug_stab */
    146,  76, 113, 140, 234, 106, 153,  91, 133, 300, /* funk_chank_16 .. banjo_roll */
     68, 141,  46, 229, 398, 108, 182, 384, 213, 320, /* boom_chuck .. alternating_thumb */
    186, 131, 355, 375, 188,                          /* la_pompe .. punk_down8 */
    200, 148, 113, 200, 115, 318, 107, 106,  76,      /* triplet_8s .. country_strum */
    378, 232, 123, 160, 125, 112, 272, 105, 143,      /* triplet_8s_held .. chop_two_three */
    123, 128, 140, 107, 137, 138, 130, 163, 134,      /* tango_332 .. street_keys */
    159, 219, 231, 217, 163, 143, 224, 222, 229,      /* rumba_strum .. bossa_chop */
    185, 121,  86, 105, 130, 119, 253, 367, 348,      /* waltz_pump .. rock_riff */
    312, 379, 312, 358,  86, 266, 145, 106, 131,      /* rock_half_riff .. grass_chop */
    143, 101, 118, 189, 229, 349,  86, 113, 274,      /* grass_strum .. broken_chord */
    207, 334, 365, 336, 263, 356, 331, 383, 246,      /* prelude_16 .. emo_hook */
    360,  95,  57,                                    /* emo_cross7 .. post_scratch */
    SC_NEW_STYLES_COMP_LOUD
};
static const uint16_t k_bass_loud[] = { /* sc_band_bass_id order */
    167, 136, 133, 187, 168, 179, 177, 149,  96,      /* sustained_root .. funk_pocket_16 */
    146, 188, 133, 140, 153, 143, 125, 102,           /* reggae_riddim .. tresillo_nola */
    120, 179, 178, 174, 167, 199, 167, 197, 124,      /* pocket_low .. riff_half */
    129, 110, 135, 188, 158, 175, 169, 187, 176,      /* djent_cell7_bass .. cha_bass */
    149, 149, 102, 111, 128, 128, 192, 171, 167,      /* afro_low .. buleria_bass */
    117, 121, 160, 154, 191, 129, 142, 188, 148,      /* waltz_bass .. boogie_low */
    188, 163, 180, 193, 130, 142, 148,  97, 153,      /* octave_walk .. city_pops */
    180, 177, 179, 181, 185, 155, 189,                /* chorale_bass .. post_riff */
    SC_NEW_STYLES_BASS_LOUD
};
_Static_assert(sizeof k_comp_loud / sizeof k_comp_loud[0] == SC_BAND_COMP_COUNT, "one per comp");
_Static_assert(sizeof k_bass_loud / sizeof k_bass_loud[0] == SC_BAND_BASS_COUNT, "one per figure");

/* Measured loudness of a comp pattern at a style's richness. At level 2 a plain triad gains
 * its seventh, and a shell hit then plays third and seventh only, two notes where it
 * had three: a pattern made of such hits loses 11 %. Level 3 brings the third note back. */
static float comp_loud(uint8_t comp, uint8_t richness)
{
    const sc_band_comp_pattern *p = &sc_band_comp_patterns[comp];
    int hits = 0, shells = 0;
    for (int i = 0; i < p->steps * (1 + p->variants); ++i) {
        uint8_t target = sc_band_step_target(sc_band_comp_steps[p->offset + i]);
        hits += target != SC_BAND_T_REST;
        shells += target == SC_BAND_T_SHELL;
    }
    float loud = (float)k_comp_loud[comp];
    return richness == 2 && hits > 0 ? loud * (1.0f - 0.11f * (float)shells / (float)hits) : loud;
}

/* The bare band: a chord held for its bar, and its root under it. */
#define HELD_LOUD      215.0f
#define HELD_BASS_LOUD 170
#define HELD_SHAPE     0.25f

static float chords_loud(uint8_t comp, bool bare, uint8_t richness)
{
    /* one voice instead of three or four, and it is held for its bar anyway */
    return bare && !sc_band_comp_arps(comp) ? HELD_LOUD : comp_loud(comp, richness);
}

static float chords_level(float loud)
{
    float level = CHORDS_RMS * 1000.0f / loud;
    return level < CHORDS_MAX ? level : CHORDS_MAX;
}

/* Level that puts a seat of loudness `loud` at `over` times the RMS of the chords. */
static float level_against(float chords_loud, float over, uint16_t loud)
{
    return over * chords_level(chords_loud) * chords_loud / (float)loud;
}

/* Shape for the chords seat. At the default a pulse steps down once in 145 ms, so a stab
 * of 60 to 110 ms is a flat gate. When every hit of a pattern is short they decay like a
 * plucked chord (a step in 14 ms, silent after 210); when most are, but some are held,
 * a step takes 55 ms, which gives the stabs an edge and leaves the held ones 0.8 s. */
static float chords_shape(uint8_t comp)
{
    const sc_band_comp_pattern *p = &sc_band_comp_patterns[comp];
    int hits = 0, shorts = 0, halves = 0; /* half short: a step or two, ended by the player */
    for (int i = 0; i < p->steps * (1 + p->variants); ++i) {
        uint8_t step = sc_band_comp_steps[p->offset + i], artic = sc_band_step_artic(step);
        if (sc_band_step_target(step) == SC_BAND_T_REST)
            continue;
        ++hits;
        shorts += artic == SC_BAND_A_STAB || artic == SC_BAND_A_CHUG || artic == SC_BAND_A_CHUCK;
        halves += artic == SC_BAND_A_CUT || artic == SC_BAND_A_LONG;
    }
    return hits > 0 && shorts == hits ? 0.8f : hits > 0 && 2 * (shorts + halves) >= hits ? 0.55f : 0.25f;
}

/* At the least Shape a sound is held for as long as it can be. */
#define HOLDS_SHAPE 0.0f

static bool bass_ties(uint8_t figure)
{
    const sc_band_bass_figure *f = &sc_band_bass_figures[figure];
    for (int i = 0; i < f->steps; ++i)
        if (sc_band_bass_steps[f->offset + i].flags & SC_BAND_B_TIE)
            return true;
    return false;
}

bool sc__pattern_has_shape(const sc_seat *st)
{
    const uint8_t p = st->feel.pattern;
    return st->role == SC_SEAT_CHORDS || (st->role == SC_SEAT_ARP && p) ||
           (st->role == SC_SEAT_SECTION && (p == 2 || p == 3)) ||
           (st->role == SC_SEAT_BASS && p && p <= SC_BAND_BASS_COUNT && bass_ties((uint8_t)(p - 1)));
}

/* ---- Default fullness ---------------------------------------------------------
 *
 * Richness (spec 9.4) each style starts with. Tune it here. Every style must be listed: one
 * that is missing reads 0, and test_band_play fails on it.
 *   0  bare: power chords and open fifths, where a colour tone blurs the riff; and the styles of
 *      plain triads (classical, bluegrass, norteno, ragtime, folk, tango), where an added ninth
 *      takes the root's place in the chord and turns the idiom towards jazz. Their colours are
 *      sevenths and suspensions, which the chords have to state.
 *   1  a little fuller: plain triads get a ninth (or what fits the degree)
 *   2  sevenths: jazz family, soul, R&B, gospel, city pop, bossa
 * Blues and New Orleans stay at 1: at 2 their plain I and IV would get a major seventh,
 * and the idiom wants a dominant one, which the chords have to state. */
static const uint8_t k_style_richness[] = {
    [SC_BAND_STYLE_rock] = 0,          [SC_BAND_STYLE_metal] = 0,
    [SC_BAND_STYLE_djent] = 0,         [SC_BAND_STYLE_punk] = 0,
    [SC_BAND_STYLE_surf] = 0,
    [SC_BAND_STYLE_classical] = 0,     [SC_BAND_STYLE_bluegrass] = 0,
    [SC_BAND_STYLE_norteno] = 0,       [SC_BAND_STYLE_ragtime] = 0,
    [SC_BAND_STYLE_folk] = 0,          [SC_BAND_STYLE_tango] = 0,

    [SC_BAND_STYLE_blues] = 1,         [SC_BAND_STYLE_pop] = 1,
    [SC_BAND_STYLE_country] = 1,       [SC_BAND_STYLE_reggae] = 1,
    [SC_BAND_STYLE_disco] = 1,         [SC_BAND_STYLE_afrobeat] = 1,
    [SC_BAND_STYLE_new_orleans] = 1,   [SC_BAND_STYLE_flamenco] = 1,
    [SC_BAND_STYLE_shoegaze] = 1,      [SC_BAND_STYLE_emo] = 1,
    [SC_BAND_STYLE_prog] = 1,          [SC_BAND_STYLE_synthwave] = 1,

    [SC_BAND_STYLE_jazz] = 2,          [SC_BAND_STYLE_manouche_jazz] = 2,
    [SC_BAND_STYLE_western_swing] = 2, [SC_BAND_STYLE_latin] = 2,
    [SC_BAND_STYLE_funk] = 2,          [SC_BAND_STYLE_soul] = 2,
    [SC_BAND_STYLE_gospel] = 2,        [SC_BAND_STYLE_city_pop] = 2,
    SC_NEW_STYLES_RICHNESS
};
_Static_assert(sizeof k_style_richness == SC_BAND_STYLE_COUNT, "one per style");

/* ---- Default echo -------------------------------------------------------------
 *
 * What each role sends to the shared echo (sc_seat.echo, 0..100). Tune it here; a style that
 * is missing is dry. Only styles whose records are known for it have any, and little: 30 is a
 * first repeat about 16 dB under the note. Bass and drums always stay dry, and patterns that
 * live from tight stabs on 16ths (funk, disco) or from an acoustic room (jazz, folk) do too. */
typedef struct echo_sends { uint8_t chords, section, arp, lead; } echo_sends;
static const echo_sends k_style_echo[SC_BAND_STYLE_COUNT] = {
    [SC_BAND_STYLE_reggae]    = { 45,  0, 35, 45 }, /* the off-beat chop, thrown back */
    [SC_BAND_STYLE_shoegaze]  = { 35, 20, 40, 45 },
    [SC_BAND_STYLE_synthwave] = { 20, 10, 40, 40 },
    [SC_BAND_STYLE_surf]      = { 20,  0, 25, 35 },
    [SC_BAND_STYLE_emo]       = { 15, 10, 30, 35 },
    [SC_BAND_STYLE_prog]      = { 10, 10, 30, 35 },
    [SC_BAND_STYLE_city_pop]  = { 10, 10, 25, 30 },
    SC_NEW_STYLES_ECHO
};

static uint8_t style_echo(int style, uint8_t role)
{
    const echo_sends *s = &k_style_echo[style];
    switch (role) {
    case SC_SEAT_CHORDS:  return s->chords;
    case SC_SEAT_SECTION: return s->section;
    case SC_SEAT_ARP:     return s->arp;
    case SC_SEAT_LEAD:    return s->lead;
    default:              return 0;
    }
}

/* ---- Default ensemble -----------------------------------------------------------
 *
 * How much of the ensemble the section and the chords get (sc_patch.ensemble, 0..100). Tune it
 * here; a style that is missing has none. The chords' value is heard on the FM engine only,
 * where it is a chorus on the keys. Everything else stays plain, bass and drums always. */
typedef struct ensemble_use { uint8_t section, chords; } ensemble_use;
static const ensemble_use k_style_ensemble[SC_BAND_STYLE_COUNT] = {
    [SC_BAND_STYLE_synthwave] = { 60, 45 },
    [SC_BAND_STYLE_shoegaze]  = { 60, 45 },
    [SC_BAND_STYLE_disco]     = { 55,  0 }, /* strings over tight stabs */
    [SC_BAND_STYLE_city_pop]  = { 50, 40 },
    [SC_BAND_STYLE_soul]      = { 45, 30 },
    [SC_BAND_STYLE_classical] = { 45,  0 },
    [SC_BAND_STYLE_pop]       = { 40,  0 },
    SC_NEW_STYLES_ENSEMBLE
};

static uint8_t style_ensemble(int style, uint8_t role)
{
    return role == SC_SEAT_SECTION ? k_style_ensemble[style].section
         : role == SC_SEAT_CHORDS ? k_style_ensemble[style].chords : 0;
}

int sc_style_count(void)       { return SC_BAND_STYLE_COUNT; }
int sc_progression_count(void) { return SC_BAND_PROG_COUNT; }

const char *sc_style_id(int style)
{
    return style >= 0 && style < SC_BAND_STYLE_COUNT ? sc_band_styles[style].id : NULL;
}

const char *sc_style_label(int style)
{
    return style >= 0 && style < SC_BAND_STYLE_COUNT ? sc_band_styles[style].label : NULL;
}

const char *sc_progression_id(int prog)
{
    return prog >= 0 && prog < SC_BAND_PROG_COUNT ? sc_band_progressions[prog].id : NULL;
}

/* ---- Tiers ----------------------------------------------------------------------- */

static const uint8_t k_tier_order[SC_TIER_COUNT] = { SC_TIER_BARE, SC_TIER_SPARSE, SC_TIER_GROOVE,
                                                     SC_TIER_FULL };

int sc_tier_at(int place)
{
    return k_tier_order[place < 0 ? 0 : place >= SC_TIER_COUNT ? SC_TIER_COUNT - 1 : place];
}

int sc_tier_place(int tier)
{
    for (int i = 0; i < SC_TIER_COUNT; ++i)
        if (k_tier_order[i] == tier)
            return i;
    return tier < 0 ? 1 : SC_TIER_COUNT - 1; /* as a tier out of range is played */
}

const char *sc_tier_id(int tier)
{
    static const char *const id[SC_TIER_COUNT] = { "sparse", "groove", "full", "bare" };
    return tier >= 0 && tier < SC_TIER_COUNT ? id[tier] : NULL;
}

/* The tier a band is set up from, and whether it is then made bare. */
static int base_tier(int tier, bool *bare)
{
    *bare = tier == SC_TIER_BARE;
    return *bare || tier < 0 ? SC_BAND_TIER_SPARSE
         : tier >= SC_BAND_TIER_COUNT ? SC_BAND_TIER_COUNT - 1 : tier;
}

/* Recipe of this style and feel with the nearest tier (the sparser one on a tie). */
static const sc_band_recipe *find_recipe(int style, int feel, int tier)
{
    const sc_band_recipe *best = NULL;
    int best_d = 0;
    for (int i = 0; i < SC_BAND_RECIPE_COUNT; ++i) {
        const sc_band_recipe *r = &sc_band_recipes[i];
        if (r->style != style || r->feel != feel)
            continue;
        int d = 2 * (r->tier > tier ? r->tier - tier : tier - r->tier) + (r->tier > tier);
        if (!best || d < best_d) {
            best = r;
            best_d = d;
        }
    }
    return best;
}

/* ---- Feels ---------------------------------------------------------------------- */

/* A style's own number for a feel is its place among the style's rows: 0 is the default, and a
 * later feel comes after the ones that are there. NULL for one it does not have. */
static const sc_band_style_feel *feel_row(int style, int number)
{
    for (int i = 0; number >= 0 && i < SC_BAND_STYLE_FEEL_COUNT; ++i)
        if (sc_band_style_feels[i].style == style && number-- == 0)
            return &sc_band_style_feels[i];
    return NULL;
}

static const sc_band_feel_parts *feel_parts(int style, int number)
{
    const sc_band_style_feel *f = feel_row(style, number);
    return f ? &sc_band_style_feel_parts[f - sc_band_style_feels] : NULL;
}

bool sc_style_feel_drummer_waits(int style, int feel)
{
    const sc_band_feel_parts *p = feel_parts(style, feel);
    return p && p->drummer_out;
}

int sc_style_second_part(int style, int feel, int tier)
{
    const sc_band_feel_parts *p = feel_parts(style, feel);
    return p && tier >= 0 && tier < SC_BAND_TIER_COUNT && p->second[tier] != SC_BAND_NONE ? p->second[tier] + 1 : 0;
}

const char *sc_pattern_id(uint8_t role, uint8_t pattern)
{
    const int k = pattern - 1;
    if (k < 0)
        return NULL;
    return (role == SC_SEAT_CHORDS || role == SC_SEAT_ARP) && k < SC_BAND_COMP_COUNT ? sc_band_comp_patterns[k].id
         : role == SC_SEAT_BASS && k < SC_BAND_BASS_COUNT ? sc_band_bass_figures[k].id
         : role == SC_SEAT_DRUMS && k < SC_BAND_DRUM_COUNT ? sc_band_drum_grooves[k].id : NULL;
}

int sc_style_feel_count(int style)
{
    int n = 0;
    while (feel_row(style, n))
        ++n;
    return n;
}

const char *sc_style_feel_id(int style, int feel)
{
    const sc_band_style_feel *f = feel_row(style, feel);
    return f ? sc_band_feel_names[f->feel] : NULL;
}

/* What the feel becomes with sc_song.drums_next, NULL if that changes nothing. */
static const sc_band_feel_next *next_of(const sc_band_style_feel *f, bool on)
{
    return on && f && f->next != SC_BAND_NONE ? &sc_band_feel_nexts[f->next] : NULL;
}

const char *sc_style_feel_name(int style, int feel, bool next)
{
    const sc_band_style_feel *f = feel_row(style, feel);
    const sc_band_feel_next *n = next_of(f, next);
    return n ? n->name : f ? f->name : NULL;
}

bool sc_style_feel_tempo(int style, int feel, bool next, int bpm[3])
{
    const sc_band_style_feel *f = feel_row(style, feel);
    const sc_band_feel_next *n = next_of(f, next);
    for (int i = 0; f && i < 3; ++i)
        bpm[i] = n ? n->bpm[i] : f->bpm[i];
    return f != NULL;
}

bool sc_style_feel_has_next(int style, int feel)
{
    return next_of(feel_row(style, feel), true) != NULL;
}

int sc_style_default_feel(int style, bool next)
{
    return style >= 0 && style < SC_BAND_STYLE_COUNT ? sc_band_style_default[style][next] : 0;
}

/* The parts of a feel at a tier, with the newer ones if `n` has some. */
static bool find_parts(const sc_band_style_feel *f, int tier, const sc_band_feel_next *n,
                       sc_band_recipe *out)
{
    const sc_band_recipe *r = f ? find_recipe(f->style, f->feel, tier) : NULL;
    if (!r)
        return false;
    *out = *r;
    if (n && n->drums != SC_BAND_NONE && r->drums != SC_BAND_NONE)
        out->drums = n->drums;
    if (n && n->comp[tier] != SC_BAND_NONE)
        out->comp = n->comp[tier];
    if (n && n->bass[tier] != SC_BAND_NONE)
        out->bass = n->bass[tier];
    return true;
}

/* ---- Touch ------------------------------------------------------------------------
 *
 * How loose each role plays, peaks in milliseconds before the engine's share (band_touch.h). */
#define LOOSE_CHORDS  4
#define LOOSE_BASS    4
#define LOOSE_SECTION 3
#define LOOSE_DRUMS   8  /* a live player */
#define STRUM_KEYS    8
#define STRUM_STRINGS 16 /* a pattern written for a strummed instrument */
#define BASS_LEAN_MS  2  /* most: the bass is what a sampler's kick has to meet */

/* A feel may say how loose its seats are; SC_BAND_NONE keeps what every style has. */
static uint8_t ms_or(uint8_t given, uint8_t usual) { return given == SC_BAND_NONE ? usual : given; }

static void chords_touch(sc_feel *f, uint8_t comp)
{
    const bool strings = (sc_band_comp_patterns[comp].flags & SC_BAND_PAT_RETARGET) != 0;
    f->loose_ms = LOOSE_CHORDS;
    f->strum_ms = strings ? STRUM_STRINGS : STRUM_KEYS;
    f->strum_dir = strings ? SC_STRUM_ALTERNATE : SC_STRUM_DOWN; /* down: the low note first */
}

/* ---- Dynamics ---------------------------------------------------------------------
 *
 * How hard the pitched seats play where (band_dynamics.h), by style. Tune it here. Every style must be
 * listed: one that is missing plays flat, and test_band_dynamics fails on it. */
typedef struct manner_of { uint8_t shape, depth, balance; } manner_of; /* sc_feel.accent_shape and on */
#define STEADY   { SC_ACCENT_STEADY, 100, 45 }
#define HARD     { SC_ACCENT_STEADY, 80, 20 } /* loud guitars: a wall, little under its top */
#define POCKET   { SC_ACCENT_POCKET, 100, 60 }
#define SWINGING { SC_ACCENT_SWING, 100, 65 }
#define OFFBEAT  { SC_ACCENT_OFFBEAT, 100, 45 }
#define CLAVE    { SC_ACCENT_CLAVE, 100, 55 }
#define SINGING  { SC_ACCENT_SINGING, 100, 75 }
#define MACHINE  { SC_ACCENT_MACHINE, 80, 20 }
static const manner_of k_style_manner[SC_BAND_STYLE_COUNT] = {
    [SC_BAND_STYLE_blues] = SWINGING,      [SC_BAND_STYLE_rock] = STEADY,
    [SC_BAND_STYLE_metal] = HARD,          [SC_BAND_STYLE_djent] = HARD,
    [SC_BAND_STYLE_jazz] = SWINGING,       [SC_BAND_STYLE_funk] = POCKET,
    [SC_BAND_STYLE_pop] = STEADY,          [SC_BAND_STYLE_country] = STEADY,
    [SC_BAND_STYLE_gospel] = POCKET,       [SC_BAND_STYLE_reggae] = OFFBEAT,
    [SC_BAND_STYLE_disco] = OFFBEAT,       [SC_BAND_STYLE_latin] = CLAVE,
    [SC_BAND_STYLE_soul] = POCKET,         [SC_BAND_STYLE_afrobeat] = POCKET,
    [SC_BAND_STYLE_norteno] = OFFBEAT,     [SC_BAND_STYLE_tango] = CLAVE,
    [SC_BAND_STYLE_bluegrass] = { SC_ACCENT_OFFBEAT, 65, 10 }, /* its chop is short: level strings */
    [SC_BAND_STYLE_city_pop] = POCKET,
    [SC_BAND_STYLE_new_orleans] = POCKET,  [SC_BAND_STYLE_classical] = SINGING,
    [SC_BAND_STYLE_flamenco] = CLAVE,      [SC_BAND_STYLE_folk] = SINGING,
    [SC_BAND_STYLE_manouche_jazz] = SWINGING, [SC_BAND_STYLE_ragtime] = SWINGING,
    [SC_BAND_STYLE_surf] = STEADY,         [SC_BAND_STYLE_shoegaze] = HARD,
    [SC_BAND_STYLE_emo] = STEADY,          [SC_BAND_STYLE_punk] = HARD,
    [SC_BAND_STYLE_prog] = STEADY,         [SC_BAND_STYLE_western_swing] = { SC_ACCENT_SWING, 80, 25 },
    [SC_BAND_STYLE_synthwave] = MACHINE,   [SC_BAND_STYLE_house] = OFFBEAT,
    [SC_BAND_STYLE_hiphop] = POCKET,       [SC_BAND_STYLE_trap] = MACHINE,
    [SC_BAND_STYLE_rnb] = POCKET,          [SC_BAND_STYLE_chiptune] = MACHINE,
    [SC_BAND_STYLE_film_score] = SINGING,  [SC_BAND_STYLE_ambient] = { SC_ACCENT_SINGING, 80, 60 },
    [SC_BAND_STYLE_boogie] = POCKET,       [SC_BAND_STYLE_uk_garage] = OFFBEAT,
    [SC_BAND_STYLE_jungle] = MACHINE,      [SC_BAND_STYLE_electro] = MACHINE,
    [SC_BAND_STYLE_techno] = MACHINE,      [SC_BAND_STYLE_trance] = MACHINE,
    [SC_BAND_STYLE_afropop] = POCKET,      [SC_BAND_STYLE_amapiano] = POCKET,
    [SC_BAND_STYLE_reggaeton] = MACHINE,   [SC_BAND_STYLE_cumbia] = CLAVE,
    [SC_BAND_STYLE_salsa] = CLAVE,
};

static void style_manner(sc_seat *st, int style)
{
    if (st->role == SC_SEAT_DRUMS || st->role == SC_SEAT_LEAD)
        return;
    const manner_of *m = &k_style_manner[style];
    st->feel.accent_shape = m->shape;
    st->feel.accent_depth = m->depth;
    st->feel.balance = st->role == SC_SEAT_SECTION ? (uint8_t)(m->balance * 2 / 3) : m->balance; /* a blend */
}

static uint8_t guest_groove(const sc_band_style *st);

/* The ride of a groove on triplets sits at two thirds, so the band goes there with it. */
static uint8_t swing_pct_of(const sc_band_style *st, const sc_band_recipe *r)
{
    const uint8_t groove = r->drums != SC_BAND_NONE ? r->drums : guest_groove(st);
    return sc_band_drums_swings(groove) ? (uint8_t)((sc_band_swing_permille[st->swing] + 5) / 10)
                                        : 67;
}

/* First seat with this role, enabled ones first. NULL if the lineup has none. */
static sc_seat *seat_for(sc_song *song, uint8_t role)
{
    int i = sc_song_find_seat(song, role);
    for (int k = 0; i < 0 && k < SC_MAX_SEATS; ++k)
        if (song->seats[k].role == role)
            i = k;
    return i < 0 ? NULL : &song->seats[i];
}

/* Switches a seat on at a level. One that was off comes back unmuted; one that was on keeps
 * its mute. */
static void switch_on(sc_seat *st, float level)
{
    if (!st->enabled) {
        st->enabled = 1;
        st->muted = 0;
    }
    st->level = level;
}

/* On one pattern at one level the second part has 0.77 of the RMS of the chords: fewer notes, a thinner
 * voice. This evens them out (test_band_play measures it). */
#define SECOND_SOUND 1.3f

static const uint8_t k_no_drag[2] = { 0, 0 };
static void set_drag(sc_feel *f, const uint8_t ms[2])
{
    f->drag_lo_ms = ms[0];
    f->drag_hi_ms = ms[1];
}

/* The second chords part, on the arp's seat. The chords' own touch, a loudness against theirs, and at
 * most as many voices as it has notes, and one that is still ringing. */
#define SECOND_CAP (3 + 1)
static void seat_second(sc_seat *st, const sc_seat *chords, uint8_t comp, float level,
                        const sc_band_feel_parts *parts, uint8_t busy)
{
    switch_on(st, level < CHORDS_MAX ? level : CHORDS_MAX);
    st->patch.macros[SC_MACRO_SHAPE] = chords_shape(comp);
    st->feel.pattern = (uint8_t)(comp + 1);
    st->feel.timing_ms = chords->feel.timing_ms;
    chords_touch(&st->feel, comp);
    st->feel.loose_ms = chords->feel.loose_ms;
    st->feel.length_pct = chords->feel.length_pct;
    st->feel.busy = busy;
    set_drag(&st->feel, parts->chords_drag);
    st->voice_cap = SECOND_CAP;
}

static int8_t ms_from_us(int us) { return (int8_t)(us / 1000); }

/* The drummer's lean lives in the seat's timing_ms. A style leans its snare and its cross
 * stick separately, but no groove uses both with different values: take the one it plays. */
static int backbeat_us(uint8_t groove, int tier, const sc_band_lean *lean)
{
    const sc_band_drum_groove *g = &sc_band_drum_grooves[groove];
    for (int i = 0; i < g->lane_count; ++i)
        if (sc_band_drum_lanes[g->lane_offset + i].voice == SC_BAND_DV_SNARE &&
            sc_band_drum_lane_plays(g->lane_offset + i, tier))
            return lean->snare_us;
    return lean->xstick_us;
}

/* A groove for brushes is played softer while the kit has none, unless the feel says how loud. */
#define BRUSH_PCT 80
static int kit_pct(const sc_band_style_feel *f, uint8_t groove)
{
    return f->kit_pct == 100 && (sc_band_drum_infos[groove].flags & SC_BAND_INFO_BRUSH) ? BRUSH_PCT
                                                                                      : f->kit_pct;
}

/* Up to this style a default feel takes its lean and swing from tables of their own. */
#define LAST_WITH_LEAN_TABLE SC_BAND_STYLE_synthwave

bool sc_song_apply_style(sc_song *song, int style, int feel, int tier, bool use_default_key)
{
    static const uint8_t k_busy[SC_BAND_TIER_COUNT] = { 17, 50, 84 };
    if (!song || style < 0 || style >= SC_BAND_STYLE_COUNT)
        return false;
    bool bare;
    tier = base_tier(tier, &bare);
    const uint8_t busy = bare ? SC_BUSY_BARE : k_busy[tier];
    if (feel < 0)
        feel = sc_style_default_feel(style, song->drums_next != 0);
    if (feel >= sc_style_feel_count(style))
        feel = 0;
    const sc_band_style_feel *row = feel_row(style, feel);
    const sc_band_feel_next *next = next_of(row, song->drums_next != 0);
    sc_band_recipe parts;
    if (!find_parts(row, tier, next, &parts))
        return false;
    const sc_band_recipe *r = &parts;
    const sc_band_feel_parts *more = feel_parts(style, feel);
    song->feel = (uint8_t)feel;

    const sc_band_style *st = &sc_band_styles[style];
    sc_band_lean lean = { 0, 0, 0, 0, 0 };
    for (int i = 0; i < SC_BAND_LEAN_COUNT; ++i)
        if (sc_band_leans[i].style == style)
            lean = sc_band_leans[i];
    /* The default feel of the first styles leans and swings as it always has; the others say how. */
    const bool own = feel > 0 || next || style > LAST_WITH_LEAN_TABLE;
    const int8_t *leans = next ? next->lean_ms : row->lean_ms;
    const uint8_t *loose = next ? next->loose_ms : row->loose_ms;
    if (own) {
        lean.comp_us = (int16_t)(leans[0] * 1000);
        lean.bass_us = (int16_t)(leans[1] * 1000);
        lean.snare_us = lean.xstick_us = (int16_t)(leans[2] * 1000);
    }

    /* A pattern that only works on the instrument it was written for gives way to the
     * recipe's second comp lane, when it has one. */
    uint8_t comp = r->comp;
    if ((sc_band_comp_patterns[comp].flags & SC_BAND_PAT_DROP) && r->lane_comp != SC_BAND_NONE)
        comp = r->lane_comp;
    float loud = chords_loud(comp, bare, k_style_richness[style]);
    sc_seat *seat = seat_for(song, SC_SEAT_CHORDS);
    if (seat) {
        switch_on(seat, chords_level(loud));
        seat->patch.macros[SC_MACRO_SHAPE] = bare ? HELD_SHAPE : chords_shape(comp);
        seat->feel.pattern = (uint8_t)(comp + 1);
        seat->feel.timing_ms = ms_from_us(lean.comp_us);
        chords_touch(&seat->feel, comp);
        seat->feel.loose_ms = ms_or(loose[0], LOOSE_CHORDS);
        seat->feel.strum_ms = ms_or(next ? next->strum_ms : row->strum_ms, seat->feel.strum_ms);
        seat->feel.busy = busy;
        set_drag(&seat->feel, more->chords_drag);
        seat->voice_cap = 8;
    }
    const sc_seat *chords = seat;
    seat = seat_for(song, SC_SEAT_ARP);
    if (seat && chords && more->second[tier] != SC_BAND_NONE) {
        const uint8_t second = more->second[tier];
        seat_second(seat, chords, second,
                    level_against(comp_loud(comp, k_style_richness[style]), (float)more->second_pct / 100.0f,
                                  k_comp_loud[second]) * SECOND_SOUND, more, busy);
    } else if (seat && seat->feel.pattern) { /* one that played along with another style */
        seat->feel.pattern = 0;
        set_drag(&seat->feel, k_no_drag);
        seat->enabled = 0;
    }
    seat = seat_for(song, SC_SEAT_BASS);
    if (seat && (r->ensemble & SC_BAND_ENS_BASS)) {
        switch_on(seat, level_against(loud, BASS_OVER, bare ? HELD_BASS_LOUD : k_bass_loud[r->bass]));
        seat->feel.pattern = (uint8_t)(r->bass + 1);
        seat->feel.timing_ms = ms_from_us(lean.bass_us);
        if (seat->feel.timing_ms < -BASS_LEAN_MS) seat->feel.timing_ms = -BASS_LEAN_MS;
        if (seat->feel.timing_ms > BASS_LEAN_MS)  seat->feel.timing_ms = BASS_LEAN_MS;
        seat->feel.loose_ms = ms_or(loose[1], LOOSE_BASS);
        set_drag(&seat->feel, more->bass_drag);
        if (sc__pattern_has_shape(seat))
            seat->patch.macros[SC_MACRO_SHAPE] = HOLDS_SHAPE;
        seat->feel.busy = busy;
        seat->voice_cap = 2;
    } else if (seat) {
        seat->enabled = 0;
    }
    seat = seat_for(song, SC_SEAT_SECTION);
    if (seat && (r->ensemble & SC_BAND_ENS_PAD)) {
        switch_on(seat, level_against(loud, SECTION_OVER, SECTION_LOUD));
        seat->feel.pattern = (uint8_t)(1 + more->drone);
        seat->feel.timing_ms = 0;
        seat->feel.loose_ms = ms_or(loose[2], LOOSE_SECTION);
        seat->feel.busy = busy;
        seat->voice_cap = more->drone ? 5 : 4;
        if (more->drone)
            seat->patch.macros[SC_MACRO_SHAPE] = HOLDS_SHAPE;
    } else if (seat) {
        seat->enabled = 0;
    }
    seat = seat_for(song, SC_SEAT_DRUMS);
    if (seat && r->drums != SC_BAND_NONE) {
        switch_on(seat, LEVEL_DRUMS * (float)kit_pct(row, r->drums) / 100.0f);
        seat->print = 0;
        seat->feel.pattern = (uint8_t)(r->drums + 1);
        seat->feel.ghost_ms = own ? leans[3] : 0;
        seat->feel.hat_ms = own ? leans[4] : 0;
        seat->feel.timing_ms = ms_from_us(backbeat_us(r->drums, tier, &lean));
        seat->feel.loose_ms = ms_or(loose[3], LOOSE_DRUMS);
        seat->feel.accent_depth = 100;
        seat->feel.busy = busy;
        seat->voice_cap = 8;
    } else if (seat) {
        seat->enabled = 0;
    }

    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (song->seats[i].richness != SC_RICHNESS_FOLLOW)
            song->seats[i].richness = k_style_richness[style];
        style_manner(&song->seats[i], style);
        song->seats[i].echo = style_echo(style, song->seats[i].role);
        song->seats[i].feel.arp_rate = row->arp_hz; /* its part or its instrument may ask for it */
        song->seats[i].patch.ensemble = style_ensemble(style, song->seats[i].role);
    }

    sc__style_effects(song, style); /* filter and room: sc_amounts.c */
    sc__style_shape(song, style, feel, r->drums != SC_BAND_NONE);
    sc_song_set_stage(song);        /* sc_stereo.c, like the width */
    song->width = sc__style_width(style);
    sc_band_look_effects(song, style); /* what this feel has of its own: band_looks.h */

    song->swing_pct = next ? next->swing_pct : own ? row->swing_pct : swing_pct_of(st, r);
    song->swing_grid = next ? next->swing_grid : own ? row->swing_grid : 8;
    song->swing_ease = next ? next->ease : 0;
    if (use_default_key) {
        song->key_root = st->default_key;
        sc_song_compile(song);
    }
    return true;
}

/* The feel's own, or else the style's; SC_BAND_NONE. */
static uint8_t plain_groove(int style, int feel)
{
    if (style < 0 || style >= SC_BAND_STYLE_COUNT)
        return SC_BAND_NONE;
    const sc_band_look *l = sc_band_look_of(style, feel);
    return l && l->plain != SC_BAND_AS_STYLE ? l->plain : sc_band_style_plain[style];
}

bool sc_style_has_plain_drummer(int style, int feel)
{
    return plain_groove(style, feel) != SC_BAND_NONE;
}

/* The groove has one bar, no fills and no turns, and no take has moves for it. What is left to take
 * away is what a player adds: lean, drift and strokes that differ. */
bool sc_song_plain_drummer(sc_song *song, int style)
{
    if (!song || !sc_style_has_plain_drummer(style, song->feel))
        return false;
    bool found = false;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat *seat = &song->seats[i];
        if (seat->role != SC_SEAT_DRUMS || !seat->feel.pattern)
            continue;
        seat->feel.pattern = (uint8_t)(plain_groove(style, song->feel) + 1);
        seat->feel.timing_ms = seat->feel.ghost_ms = seat->feel.hat_ms = 0;
        seat->feel.loose_ms = 0;
        found = true;
    }
    return found;
}

bool sc_song_apply_progression(sc_song *song, int prog)
{
    if (!song || prog < 0 || prog >= SC_BAND_PROG_COUNT)
        return false;
    const sc_band_progression *p = &sc_band_progressions[prog];
    int n = p->count > SC_MAX_CHORDS ? SC_MAX_CHORDS : p->count;
    memset(song->chords, 0, sizeof song->chords);
    for (int i = 0; i < n; ++i) {
        sc_chord *c = &song->chords[i];
        memcpy(c->h, sc_band_prog_slots[p->offset + i], sizeof c->h);
        c->top_tone = -1;
        c->top_octave = 4;
        c->length_16ths = 16;
    }
    song->chord_count = (uint8_t)n;
    song->key_mode = p->mode;
    sc_song_compile(song);
    return true;
}

/* ---- One chair at a time --------------------------------------------------------- */

#define SECOND_KEYS 0.7f  /* a second chords seat, on the level of the first */
#define LEVEL_ARP   0.14f
#define LEVEL_LEAD  0.30f /* silent until somebody plays it */

/* The groove a style that has no drummer of its own gets when one is asked for. */
static uint8_t guest_groove(const sc_band_style *st)
{
    return st->swing == SC_BAND_SWING_SWING ? (uint8_t)SC_BAND_DRUM_jazz_swing
         : st->swing == SC_BAND_SWING_SHUFFLE ? (uint8_t)SC_BAND_DRUM_shuffle_blues
         : (uint8_t)SC_BAND_DRUM_straight_8th_rock;
}

bool sc_song_seat_player(sc_song *song, int seat, uint8_t role, int style, int tier)
{
    if (!song || seat < 0 || seat >= SC_MAX_SEATS || role >= SC_SEAT_ROLE_COUNT || style < 0 ||
        style >= SC_BAND_STYLE_COUNT)
        return false;
    bool bare;
    const int asked = tier;
    tier = base_tier(tier, &bare);

    /* Let the style set up a demo band of its own and take the player from there, so a chair
     * filled by hand plays exactly what the style's own lineup would. */
    sc_song band;
    sc_song_demo(&band);
    band.drums_next = song->drums_next;
    if (!sc_song_apply_style(&band, style, song->feel, asked, false))
        return false;
    sc_band_recipe parts;
    const sc_band_style_feel *row = feel_row(style, band.feel);
    const sc_band_recipe *r = find_parts(row, tier, next_of(row, band.drums_next != 0), &parts) ? &parts : NULL;
    const uint8_t busy = band.seats[SC_SEAT_CHORDS].feel.busy;
    float loud = 0.0f;
    if (r) {
        uint8_t comp = band.seats[SC_SEAT_CHORDS].feel.pattern;
        loud = comp ? chords_loud((uint8_t)(comp - 1), bare, k_style_richness[style]) : bare ? HELD_LOUD : 0.0f;
    }
    sc_seat *from = NULL;
    for (int i = 0; i < SC_MAX_SEATS && !from; ++i)
        if (band.seats[i].role == role)
            from = &band.seats[i];
    if (!from || !r)
        return false;

    switch (role) {
    case SC_SEAT_CHORDS:
        for (int i = 0; i < SC_MAX_SEATS; ++i) {
            const sc_seat *o = &song->seats[i];
            if (i != seat && o->enabled && o->role == SC_SEAT_CHORDS) {
                if (r->lane_comp != SC_BAND_NONE) {
                    from->feel.pattern = (uint8_t)(r->lane_comp + 1);
                    chords_touch(&from->feel, r->lane_comp);
                }
                from->level *= SECOND_KEYS;
                from->pan = SC_SECOND_KEYS_PAN;
                break;
            }
        }
        break;
    case SC_SEAT_BASS:
        break; /* every recipe has one */
    case SC_SEAT_SECTION:
        if (!from->enabled) {
            from->level = level_against(loud, SECTION_OVER, SECTION_LOUD);
            const uint8_t drone = feel_parts(style, band.feel)->drone;
            from->feel.pattern = (uint8_t)(1 + drone);
            from->feel.loose_ms = LOOSE_SECTION;
            from->voice_cap = drone ? 5 : 4;
            if (drone)
                from->patch.macros[SC_MACRO_SHAPE] = HOLDS_SHAPE;
        }
        break;
    case SC_SEAT_DRUMS:
        if (!from->enabled) {
            from->level = LEVEL_DRUMS;
            from->print = 0;
            uint8_t guest = guest_groove(&sc_band_styles[style]);
            if (band.feel > 0) /* a feel says itself whether it is on triplets */
                guest = band.swing_pct != 67 ? (uint8_t)SC_BAND_DRUM_straight_8th_rock
                      : sc_band_drums_swings(guest) ? (uint8_t)SC_BAND_DRUM_shuffle_blues : guest;
            from->feel.pattern = (uint8_t)(guest + 1);
            from->feel.loose_ms = LOOSE_DRUMS;
            from->feel.accent_depth = 100;
            from->voice_cap = 8;
        }
        break;
    case SC_SEAT_ARP: {
        /* the style's second part; where he sits out at this density, what he plays in the groove */
        const int groove = sc_style_second_part(style, band.feel, SC_BAND_TIER_GROOVE);
        if (!from->feel.pattern && groove) {
            const sc_band_feel_parts *more = feel_parts(style, band.feel);
            seat_second(from, seat_for(&band, SC_SEAT_CHORDS), (uint8_t)(groove - 1),
                        level_against(loud, (float)more->second_pct / 100.0f, k_comp_loud[groove - 1]) * SECOND_SOUND,
                        more, busy);
        } else if (!from->feel.pattern) {
            from->level = LEVEL_ARP;
        }
        break;
    }
    default:
        from->level = LEVEL_LEAD;
        break;
    }
    from->feel.busy = busy;
    from->enabled = 1;
    from->muted = 0;

    sc_seat *to = &song->seats[seat];
    from->take_seed = to->take_seed; /* the take belongs to the chair, the sound to the band */
    from->patch.engine = to->patch.engine;
    from->patch.character = to->patch.character;
    *to = *from;
    return true;
}

/* ---- A style's rhythm, for pictures ------------------------------------------------ */

bool sc_style_rhythm(int style, int tier, sc_rhythm *out)
{
    return sc_style_feel_rhythm(style, 0, false, tier, out);
}

bool sc_style_feel_rhythm(int style, int feel, bool next, int tier, sc_rhythm *out)
{
    static const uint8_t of_hit[SC_BAND_HIT_COUNT] = { 0, 3, 2, 1, 1 };
    if (!out)
        return false;
    bool bare;
    tier = base_tier(tier, &bare);
    memset(out, 0, sizeof *out);
    sc_band_recipe parts;
    const sc_band_style_feel *of = feel_row(style, feel);
    const sc_band_recipe *r = find_parts(of, tier, next_of(of, next), &parts) ? &parts : NULL;
    if (!r)
        return false;

    if (bare) {
        out->hit[SC_RHYTHM_LOW][0] = out->hit[SC_RHYTHM_MID][0] = 2; /* the chord and its root */
        sc_band_bare_drums kit;
        sc_band_drummer d;
        memset(&d, 0, sizeof d);
        d.groove = r->drums;
        d.density = 1 + SC_BAND_TIER_SPARSE;
        sc_band_bare_drums_build(&kit, &d);
        for (int k = 0; k < 48 && kit.bars; ++k) {
            const int at = (k + 1) / 3 % SC_RHYTHM_STEPS;
            if (kit.kick[0] >> k & 1)
                out->hit[SC_RHYTHM_LOW][at] = 2;
            if (kit.time[0] >> k & 1)
                out->hit[SC_RHYTHM_HIGH][at] = 2;
        }
        return true;
    }
    if (r->drums != SC_BAND_NONE) {
        const sc_band_drum_groove *g = &sc_band_drum_grooves[r->drums];
        for (int i = 0; i < g->lane_count; ++i) {
            const sc_band_drum_lane *l = &sc_band_drum_lanes[g->lane_offset + i];
            int row = l->voice == SC_BAND_DV_KICK ? SC_RHYTHM_LOW
                    : l->voice == SC_BAND_DV_SNARE || l->voice == SC_BAND_DV_XSTICK || l->voice == SC_BAND_DV_CLAP
                        ? SC_RHYTHM_MID : SC_RHYTHM_HIGH;
            int bar = l->div * 4; /* the first bar stands for the groove */
            for (int k = 0; k < bar && k < l->steps; ++k) {
                uint8_t v = of_hit[sc_band_drum_lane_hit(g->lane_offset + i, k, tier)];
                int at = (k * SC_RHYTHM_STEPS + bar / 2) / bar % SC_RHYTHM_STEPS;
                if (v > out->hit[row][at])
                    out->hit[row][at] = v;
            }
        }
        return true;
    }

    /* no drummer: the bass figure below, the chords' strong hits in the middle, all of
     * their hits on top */
    const sc_band_bass_figure *b = &sc_band_bass_figures[r->bass];
    for (int k = 0; k < b->div * 4 && k < b->steps; ++k) {
        uint8_t f = sc_band_bass_steps[b->offset + k].flags;
        if (f & SC_BAND_B_ON)
            out->hit[SC_RHYTHM_LOW][k * 4 / b->div] =
                f & SC_BAND_B_ACCENT ? 3 : f & SC_BAND_B_GHOST ? 1 : 2;
    }
    if (b->steps == 0) /* a walking line is worked out per song: quarters */
        for (int k = 0; k < SC_RHYTHM_STEPS; k += 4)
            out->hit[SC_RHYTHM_LOW][k] = 2;
    const sc_band_comp_pattern *c = &sc_band_comp_patterns[r->comp];
    for (int k = 0; k < c->div * 4 && k < c->steps; ++k) {
        uint8_t s = sc_band_comp_steps[c->offset + k];
        if (sc_band_step_target(s) == SC_BAND_T_REST)
            continue;
        int at = k * 4 / c->div;
        out->hit[SC_RHYTHM_HIGH][at] = sc_band_step_accent(s) ? 3 : 2;
        if (sc_band_step_accent(s))
            out->hit[SC_RHYTHM_MID][at] = 2;
    }
    return true;
}
