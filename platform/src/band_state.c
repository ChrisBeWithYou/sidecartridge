/* The band as it was put together by hand. See band_state.h. No SDL. */
#include "band_state.h"

#include <stdio.h>
#include <string.h>

void band_init(band_state *b, int engine)
{
    memset(b, 0, sizeof *b);
    b->style = -1;
    b->engine = engine;
    b->tier = SC_TIER_GROOVE;
    b->drums = DRUMMER_FULL;
    b->own_fills = 1;
    b->rich = -1; /* the style's own fullness until changed */
    b->tone = -1.0f;
    memset(b->fx_pick, FX_FOLLOW, sizeof b->fx_pick);
    memset(b->chair_role, CHAIR_AS_STYLE, sizeof b->chair_role);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        b->sounds[i].role = b->sounds[i].voice = b->sounds[i].chip = PICK_NONE;
}

void band_restyle(band_state *b, int style)
{
    b->style = style;
    band_set_feel(b, 0);
    memset(b->chair_role, CHAIR_AS_STYLE, sizeof b->chair_role);
}

void band_set_feel(band_state *b, int feel)
{
    b->feel = feel;
    if (sc_style_feel_drummer_waits(b->style, feel)) {
        if (b->drums != DRUMMER_OUT) {
            b->drums_after = b->drums;
            b->drums = DRUMMER_OUT;
        }
    } else if (b->drums_after) {
        b->drums = b->drums_after;
        b->drums_after = 0;
    }
}

int band_next_feel(band_state *b)
{
    const int count = sc_style_feel_count(b->style);
    if (count < 2)
        return 0;
    band_set_feel(b, (b->feel + 1) % count);
    return 1;
}

/* Not for the feel there is: that would send a drummer out again who was asked for. */
static void feel_to(band_state *b, int feel)
{
    if (feel != b->feel)
        band_set_feel(b, feel);
}

void band_chords_feel(band_state *b, chord_edit *chords)
{
    sc_style_prog p;
    const int own = chord_edit_as_loaded(chords) && sc_style_prog_info(chords->now.source, &p) && p.style == b->style;
    const int to = own ? p.feels[0] : b->feel;
    chord_step_feel_mark(chords, b->style, b->feel, to);
    feel_to(b, to);
}

void band_undo_feel(band_state *b, const chord_edit *chords, int redo)
{
    feel_to(b, chord_step_feel(chords, redo, b->style, b->feel));
}

void band_next_drummer(band_state *b)
{
    const bool plain = sc_style_has_plain_drummer(b->style, b->feel);
    b->drums_after = 0;
    b->drums = b->drums == DRUMMER_OUT ? DRUMMER_FULL
             : b->drums == DRUMMER_FULL && plain ? DRUMMER_PLAIN : DRUMMER_OUT;
}

drummer_state band_drummer(const band_state *b)
{
    return b->drums == DRUMMER_PLAIN && !sc_style_has_plain_drummer(b->style, b->feel) ? DRUMMER_FULL
                                                                                       : (drummer_state)b->drums;
}

/* Testing (--lineup): fills the band to 4, 6 or 8 players, so the Stage can be looked at
 * with each number of chairs. The last of eight is muted. */
static void lineup_fill(sc_song *song, int n)
{
    static const uint8_t on[3] = { 0x8B, 0x9F, 0xFF }; /* a bit per seat of the demo song */
    if (n < 4) return;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat *s = &song->seats[i];
        s->enabled = (uint8_t)((on[(n - 4) / 2] >> i) & 1u);
        if (!s->enabled) continue;
        s->muted = i == 6;
        if (s->role == SC_SEAT_SECTION && !(s->level > 0.0f)) s->level = 0.05f;
        if (s->role == SC_SEAT_SECTION && !s->feel.pattern) s->feel.pattern = 1;
        if (s->role == SC_SEAT_DRUMS && !(s->level > 0.0f)) s->level = 0.3f;
    }
}

/* Seats whoever was picked by hand, then gives every player the cartridge, the style's sound for
 * the role, and last the sound and the chip picked by hand. The plain demo keeps the roles' own sounds. */
static void apply_picks(const band_state *b, sc_song *song)
{
    int style = b->style;
    for (int i = 0; style < 0 && i < sc_style_count(); ++i)
        if (!strcmp(sc_style_id(i), "pop"))
            style = i; /* the plain demo borrows its extra players from a plain style */
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat *s = &song->seats[i];
        if (b->chair_role[i] == CHAIR_NOBODY) {
            s->enabled = 0;
        } else if (b->chair_role[i] >= 0) {
            sc_song_seat_player(song, i, (uint8_t)b->chair_role[i], style, b->tier);
            if (b->rich >= 0)
                s->richness = (uint8_t)b->rich;
        }
    }
    sc_song_set_engine(song, (uint8_t)b->engine);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (song->seats[i].enabled)
            sound_pick_apply(&b->sounds[i], &song->seats[i], b->engine, b->style, song->feel);
    /* with no lead at all a print of his notes still has his sound, from the song's file too */
    for (int i = 0; i < SC_MAX_SEATS && sc_song_find_seat(song, SC_SEAT_LEAD) < 0; ++i)
        if (song->seats[i].role == SC_SEAT_LEAD)
            sound_pick_apply(&b->sounds[LIVE_PART], &song->seats[i], b->engine, b->style, song->feel);
}

void band_build(const band_state *b, const chord_edit *chords, int lineup, sc_song *song)
{
    const float tempo = song->tempo_bpm;
    sc_song_demo(song);
    if (tempo > 0.0f)
        song->tempo_bpm = tempo;
    if (b->tone >= 0.0f)
        song->seats[SC_SEAT_CHORDS].patch.macros[SC_MACRO_TONE] = b->tone;
    song->drums_next = (uint8_t)(b->drums_next != 0); /* read by what follows, like the feel */
    song->own_fills = (uint8_t)(b->own_fills != 0);
    chord_edit_apply(chords, song);
    sc_song_compile(song);
    if (b->style >= 0) {
        sc_song_apply_style(song, b->style, b->feel, b->tier, false);
        if (!song->seats[SC_SEAT_ARP].feel.pattern) /* no second part in this style */
            song->seats[SC_SEAT_ARP].enabled = 0;
    }
    song->tape = (uint8_t)b->tape;
    song->vinyl = (uint8_t)b->vinyl;
    song->hardware = (uint8_t)(b->hardware != 0); /* before the effects: it decides which there are */
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (b->rich >= 0 || b->style < 0) /* -1: the style's own level */
            song->seats[i].richness = (uint8_t)(b->rich < 0 ? 0 : b->rich);
        if (song->seats[i].role == SC_SEAT_DRUMS && !b->drums)
            song->seats[i].enabled = 0;
    }
    if (b->take > 0) /* same chords, a different performance */
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            song->seats[i].take_seed ^= (uint32_t)b->take * 0x9e3779b9u;
    /* Played notes get their own seat and sound so they can be told from the band. */
    song->seats[SC_SEAT_LEAD].enabled = 1;
    song->seats[SC_SEAT_LEAD].level = LIVE_LEVEL;
    song->seats[SC_SEAT_LEAD].muted = 0;
    song->seats[SC_SEAT_LEAD].patch.macros[SC_MACRO_TONE] = LIVE_TONE;
    lineup_fill(song, lineup);
    apply_picks(b, song);
    if (b->drums == DRUMMER_PLAIN)
        sc_song_plain_drummer(song, b->style); /* after the picks: they seat the full one */
    fx_apply(b->fx_pick, song); /* last: it goes by what all seats have of their own */
    sc_song_compile(song);
}

/* ---- Nobody in the lead's chair ------------------------------------------------------- */

void band_lead_make(const band_state *b, const sc_song *song, sc_seat *s)
{
    int chair = 0; /* the one the core would take */
    while (chair < SC_MAX_SEATS && (song->seats[chair].enabled || song->seats[chair].role != SC_SEAT_LEAD))
        ++chair;
    const uint8_t echo = chair < SC_MAX_SEATS ? song->seats[chair].echo : 0;
    const uint8_t room = chair < SC_MAX_SEATS ? song->seats[chair].room : 0;
    sc_seat_default(s, SC_SEAT_LEAD);
    s->level = LIVE_LEVEL;
    s->print = 0;
    s->echo = echo;
    s->room = room;
    s->patch.macros[SC_MACRO_TONE] = LIVE_TONE;
    sound_pick_apply(&b->sounds[LIVE_PART], s, b->engine, b->style, song->feel);
}

/* ---- Files ------------------------------------------------------------------------ */

static uint8_t amount(uint8_t pick)
{
    return pick == FX_FOLLOW ? (uint8_t)SONG_AS_STYLE : (uint8_t)fx_amount_of(pick);
}

static uint8_t step(uint8_t set)
{
    return set == SONG_AS_STYLE ? (uint8_t)FX_FOLLOW : (uint8_t)fx_step_of(set);
}

void band_to_doc(const band_state *b, const chord_edit *chords, const sc_song *song, uint32_t muted,
                 const char *name, song_doc *d)
{
    song_doc_init(d);
    snprintf(d->name, sizeof d->name, "%s", name);
    d->song = *song;
    song_band *o = &d->band;
    o->style = (int16_t)b->style;
    o->progression = (int16_t)(chords->now.source >= 0 ? chords->now.source : -1);
    o->tier = (uint8_t)b->tier;
    o->engine = (uint8_t)b->engine;
    o->richness = b->rich < 0 ? (uint8_t)SONG_AS_STYLE : (uint8_t)b->rich;
    o->drummer = (uint8_t)(b->drums != DRUMMER_OUT);
    o->plain_drummer = (uint8_t)(b->drums == DRUMMER_PLAIN);
    o->muted = (uint8_t)muted;
    o->take = (uint32_t)b->take;
    o->chords_tone = b->tone;
    o->melody_frozen = (uint8_t)(b->frozen != 0);
    o->set_tone = amount(b->fx_pick[FX_TONE]);
    o->set_space = amount(b->fx_pick[FX_SPACE]);
    o->set_pump = amount(b->fx_pick[FX_PUMP]);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        const sound_pick *p = &b->sounds[i];
        o->chair[i].seated = b->chair_role[i] == CHAIR_NOBODY ? (int8_t)SONG_SEATED_NOBODY
                           : b->chair_role[i] < 0 ? (int8_t)SONG_SEATED_STYLE : b->chair_role[i];
        if (p->role == PICK_NONE)
            continue;
        o->chair[i].pick_role = p->role;
        o->chair[i].pick_style = p->style;
        o->chair[i].pick_voice = p->voice == PICK_NONE ? (uint8_t)SONG_AS_STYLE : p->voice;
        o->chair[i].pick_engine = p->chip == PICK_NONE ? (uint8_t)SONG_AS_STYLE : p->chip;
    }
}

void band_from_doc(const song_doc *d, band_state *b, chord_edit *chords, sc_song *song, uint32_t *muted)
{
    const song_band *o = &d->band;
    band_init(b, o->engine);
    b->style = o->style;
    b->tier = o->tier > SC_TIER_FULL ? SC_TIER_SPARSE : o->tier; /* the page has no barer one */
    b->rich = o->richness == SONG_AS_STYLE ? -1 : o->richness;
    b->drums = !o->drummer ? DRUMMER_OUT : o->plain_drummer ? DRUMMER_PLAIN : DRUMMER_FULL;
    b->take = (int)o->take;
    b->feel = d->song.feel;
    b->drums_next = d->song.drums_next;
    b->own_fills = d->song.own_fills;
    b->tape = d->song.tape;
    b->vinyl = d->song.vinyl;
    b->hardware = d->song.hardware;
    b->tone = o->chords_tone;
    b->frozen = o->melody_frozen;
    b->fx_pick[FX_TONE] = step(o->set_tone);
    b->fx_pick[FX_SPACE] = step(o->set_space);
    b->fx_pick[FX_PUMP] = step(o->set_pump);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        const song_chair *c = &o->chair[i];
        b->chair_role[i] = c->seated == SONG_SEATED_NOBODY ? (int8_t)CHAIR_NOBODY
                         : c->seated < 0 ? (int8_t)CHAIR_AS_STYLE : c->seated;
        if (c->pick_role == SONG_AS_STYLE)
            continue;
        b->sounds[i].role = c->pick_role;
        b->sounds[i].style = (int8_t)c->pick_style;
        b->sounds[i].voice = c->pick_voice == SONG_AS_STYLE ? (uint8_t)PICK_NONE : c->pick_voice;
        b->sounds[i].chip = c->pick_engine == SONG_AS_STYLE ? (uint8_t)PICK_NONE : c->pick_engine;
    }
    if (b->drums == DRUMMER_OUT && sc_style_feel_drummer_waits(b->style, b->feel))
        b->drums_after = DRUMMER_FULL; /* the file does not say who sent him out: this feel starts that way */
    *song = d->song;
    sc_song_compile(song);
    chord_edit_open(chords, song, o->progression);
    *muted = o->muted;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (song->seats[i].enabled)
            return;
    band_build(b, chords, 0, song); /* who was sent away by hand stays away */
}
