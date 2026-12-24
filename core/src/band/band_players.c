/* Styles and progressions: the band tables applied to a song. Control thread only. */
#include "../sc_internal.h"
#include "band_tables.h"

#include <string.h>

/* Mix levels for a seat that a style switches on and that has none yet. */
#define LEVEL_CHORDS  0.16f
#define LEVEL_BASS    0.55f
#define LEVEL_SECTION 0.10f
#define LEVEL_DRUMS   0.35f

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

/* First seat with this role, enabled ones first. NULL if the lineup has none. */
static sc_seat *seat_for(sc_song *song, uint8_t role)
{
    int i = sc_song_find_seat(song, role);
    for (int k = 0; i < 0 && k < SC_MAX_SEATS; ++k)
        if (song->seats[k].role == role)
            i = k;
    return i < 0 ? NULL : &song->seats[i];
}

/* Switches a seat on. One that was off comes back unmuted and with a level; one that was
 * on keeps its mute and its level. */
static void switch_on(sc_seat *st, float level)
{
    if (!st->enabled) {
        st->enabled = 1;
        st->muted = 0;
        if (!(st->level > 0.0f))
            st->level = level;
    }
}

static int8_t ms_from_us(int us) { return (int8_t)(us / 1000); }

/* The drummer's lean lives in the seat's timing_ms. A style leans its snare and its cross
 * stick separately, but no groove uses both with different values: take the one it plays. */
static int backbeat_us(uint8_t groove, const sc_band_lean *lean)
{
    const sc_band_drum_groove *g = &sc_band_drum_grooves[groove];
    for (int i = 0; i < g->lane_count; ++i)
        if (sc_band_drum_lanes[g->lane_offset + i].voice == SC_BAND_DV_SNARE)
            return lean->snare_us;
    return lean->xstick_us;
}

bool sc_song_apply_style(sc_song *song, int style, int feel, int tier, bool use_default_key)
{
    static const uint8_t busy[SC_BAND_TIER_COUNT] = { 17, 50, 84 };
    if (!song || style < 0 || style >= SC_BAND_STYLE_COUNT)
        return false;
    if (tier < 0) tier = 0;
    if (tier >= SC_BAND_TIER_COUNT) tier = SC_BAND_TIER_COUNT - 1;
    const sc_band_recipe *r = find_recipe(style, feel, tier);
    if (!r)
        r = find_recipe(style, SC_BAND_FEEL_default, tier);
    if (!r)
        return false;

    const sc_band_style *st = &sc_band_styles[style];
    sc_band_lean lean = { 0, 0, 0, 0, 0 };
    for (int i = 0; i < SC_BAND_LEAN_COUNT; ++i)
        if (sc_band_leans[i].style == style)
            lean = sc_band_leans[i];

    sc_seat *seat = seat_for(song, SC_SEAT_CHORDS);
    if (seat) {
        /* A pattern that only works on the instrument it was written for gives way to the
         * recipe's second comp lane, when it has one. */
        uint8_t comp = r->comp;
        if ((sc_band_comp_patterns[comp].flags & SC_BAND_PAT_DROP) &&
            r->lane_comp != SC_BAND_NONE)
            comp = r->lane_comp;
        switch_on(seat, LEVEL_CHORDS);
        seat->feel.pattern = (uint8_t)(comp + 1);
        seat->feel.timing_ms = ms_from_us(lean.comp_us);
        seat->feel.busy = busy[tier];
        seat->voice_cap = 8;
    }
    seat = seat_for(song, SC_SEAT_BASS);
    if (seat && (r->ensemble & SC_BAND_ENS_BASS)) {
        switch_on(seat, LEVEL_BASS);
        seat->feel.pattern = (uint8_t)(r->bass + 1);
        seat->feel.timing_ms = ms_from_us(lean.bass_us);
        seat->feel.busy = busy[tier];
        seat->voice_cap = 2;
    } else if (seat) {
        seat->enabled = 0;
    }
    seat = seat_for(song, SC_SEAT_SECTION);
    if (seat && (r->ensemble & SC_BAND_ENS_PAD)) {
        switch_on(seat, LEVEL_SECTION);
        seat->feel.pattern = 1;
        seat->feel.timing_ms = 0;
        seat->feel.busy = busy[tier];
        seat->voice_cap = 4;
    } else if (seat) {
        seat->enabled = 0;
    }
    seat = seat_for(song, SC_SEAT_DRUMS);
    if (seat && r->drums != SC_BAND_NONE) {
        switch_on(seat, LEVEL_DRUMS);
        seat->print = 0;
        seat->feel.pattern = (uint8_t)(r->drums + 1);
        seat->feel.timing_ms = ms_from_us(backbeat_us(r->drums, &lean));
        seat->feel.loose_ms = 8; /* a live player */
        seat->feel.busy = busy[tier];
        seat->voice_cap = 8;
    } else if (seat) {
        seat->enabled = 0;
    }

    song->swing_pct = (uint8_t)((sc_band_swing_permille[st->swing] + 5) / 10);
    song->swing_grid = 8; /* the tables swing the 8ths */
    if (use_default_key) {
        song->key_root = st->default_key;
        sc_song_compile(song);
    }
    return true;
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
