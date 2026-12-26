/* Effect amounts: what styles start with, what the song's TONE and SPACE do to it, and what a
 * seat gets in the end. Tables to tune by ear are all here.
 *
 * A song amount is an offset from the seats' own settings: 0 leaves them exactly as they are,
 * -100 takes the effect away, and 100 brings every seat up to k_full. A seat that is already past
 * that stays where it is. So "more" also works in a style that starts dry, and a song from before
 * these fields existed, where they are 0, does not change.
 *
 * In hardware mode a seat on an old chip has no filter and no room (sc_hardware.c), and the homes count
 * only what can be heard: SPACE is then the echo alone, and TONE has nothing to do. */
#include "sc_amounts.h"
#include "sc_internal.h"
#include "band_new_styles.h"
#include "band_tables.h"

#include <string.h>

/* ---- Tables --------------------------------------------------------------------------- */

typedef struct amounts { uint8_t tone, echo, room; } amounts;

/* The most a song amount asks for, by role. Bass is only filtered; drums never echo. */
static const amounts k_full[SC_SEAT_ROLE_COUNT] = {
    [SC_SEAT_CHORDS]  = { 100, 50,  70 },
    [SC_SEAT_BASS]    = {  70,  0,   0 },
    [SC_SEAT_ARP]     = { 100, 60,  70 },
    [SC_SEAT_LEAD]    = {  80, 60,  75 },
    [SC_SEAT_SECTION] = { 100, 40, 100 },
    [SC_SEAT_DRUMS]   = {  50,  0,  70 }
};

/* The filter a style starts with. Only where its sound is made of it. `sweep`: bars per opening
 * and closing, for the seats listed (sc_seat.sweep). */
typedef struct style_tone { uint8_t chords, section, arp, sweep; } style_tone;
static const style_tone k_style_tone[SC_BAND_STYLE_COUNT] = {
    [SC_BAND_STYLE_synthwave] = { 0, 45, 45, 4 }, /* pads and arps opening over the loop */
    [SC_BAND_STYLE_shoegaze]  = { 30, 0,  0, 0 }, /* a wall, not a jangle */
    SC_NEW_STYLES_TONE
};

/* The room a style starts with, little: a missing style is dry. Styles that live from tight
 * stabs, and those with an echo as their space, have none. */
typedef struct style_room { uint8_t chords, section, arp, lead, drums; } style_room;
static const style_room k_style_room[SC_BAND_STYLE_COUNT] = {
    [SC_BAND_STYLE_jazz]          = { 20, 30, 20, 25, 20 },
    [SC_BAND_STYLE_manouche_jazz] = { 15, 20, 15, 20, 15 },
    [SC_BAND_STYLE_gospel]        = { 25, 40, 20, 25, 25 },
    [SC_BAND_STYLE_soul]          = { 10, 25, 15, 20, 15 },
    [SC_BAND_STYLE_classical]     = { 30, 40, 30, 35,  0 },
    [SC_BAND_STYLE_tango]         = { 15, 25, 15, 20,  0 },
    [SC_BAND_STYLE_surf]          = { 25, 20, 25, 30, 20 },
    [SC_BAND_STYLE_shoegaze]      = { 35, 50, 35, 40, 30 },
    [SC_BAND_STYLE_synthwave]     = { 15, 40, 20, 25, 30 },
    [SC_BAND_STYLE_city_pop]      = { 10, 35, 15, 25, 20 },
    SC_NEW_STYLES_ROOM
};

/* The most PUMP asks for, by role. What a player plays by hand, and the kick itself, are not pushed. */
static const uint8_t k_full_pump[SC_SEAT_ROLE_COUNT] = {
    [SC_SEAT_CHORDS] = 75, [SC_SEAT_BASS] = 60, [SC_SEAT_ARP] = 70, [SC_SEAT_SECTION] = 85
};

/* Pump and swell of a style: a row for one of its feels, or for all that have none (SC_BAND_NONE).
 * A missing style has neither. */
typedef struct style_shape {
    uint8_t style, feel;
    uint8_t pump[5];              /* chords, section, bass, arp, lead */
    uint8_t release, four;
    uint8_t swell[2][5];          /* chords, section: from, to, beats, turn, curve as in sc_seat */
} style_shape;
static const style_shape k_style_shape[] = {
    SC_NEW_STYLES_SHAPE
    { SC_BAND_NONE, SC_BAND_NONE, { 0 }, 0, 0, { { 0 } } }
};

/* The room each kit has in its own sound: the role's kit, then the extra ones. It is taken off
 * what the drums send, so a kit recorded in a room is not put into another. All built-in kits are
 * dry: the tails they have are those of the drums. */
static const uint8_t k_kit_space[SC_ENGINE_COUNT][1 + SC_KIT_COUNT] = {
    [SC_ENGINE_CHIP] = { 0 }, [SC_ENGINE_FM] = { 0 }, [SC_ENGINE_WAVE] = { 0 }
};

/* ---- Amounts ---------------------------------------------------------------------------- */

static const amounts *full(const sc_seat *st)
{
    return &k_full[st->role < SC_SEAT_ROLE_COUNT ? st->role : SC_SEAT_CHORDS];
}

/* `own` and `most` in 0..100, `song` in -100..100. */
static float scaled(int own, int most, int song)
{
    if (own > 100)
        own = 100;
    if (song < -100) song = -100;
    if (song > 100)  song = 100;
    if (song < 0)
        return (float)(own * (100 + song)) / 10000.0f;
    if (song > 0 && most > own)
        return (float)(own * 100 + (most - own) * song) / 10000.0f;
    return own == 100 ? 1.0f : (float)own / 100.0f;
}

float sc__seat_tone(const sc_song *song, int seat)
{
    const sc_seat *st = &song->seats[seat];
    if (sc__hardware(song, seat))
        return 0.0f;
    return scaled(st->tone, full(st)->tone, song->tone);
}

float sc__seat_echo(const sc_song *song, int seat)
{
    const sc_seat *st = &song->seats[seat];
    return scaled(st->echo, full(st)->echo, song->space);
}

float sc__seat_room(const sc_song *song, int seat)
{
    const sc_seat *st = &song->seats[seat];
    if (sc__hardware(song, seat))
        return 0.0f;
    const float asked = scaled(st->room, full(st)->room, song->space);
    if (st->role != SC_SEAT_DRUMS || asked == 0.0f)
        return asked;
    if (seat != sc_song_find_seat(song, SC_SEAT_DRUMS))
        return 0.0f; /* there is one drum room (sc_room.c) */
    const uint8_t has = sc__kit_space(st->patch.engine, sc_seat_voice(st));
    return has ? (float)sc__kit_send((int)(asked * 100.0f + 0.5f), has) / 100.0f : asked;
}

float sc__seat_pump(const sc_song *song, int seat)
{
    const sc_seat *st = &song->seats[seat];
    if (st->role == SC_SEAT_DRUMS)
        return 0.0f;
    return scaled(st->pump, k_full_pump[st->role < SC_SEAT_ROLE_COUNT ? st->role : SC_SEAT_CHORDS], song->pump);
}

int sc__kit_send(int asked, int has)
{
    return asked > has ? asked - has : 0;
}

uint8_t sc__kit_space(uint8_t engine, uint8_t voice)
{
    const int k = voice >= SC_VOICE_KIT && voice < SC_VOICE_KIT + SC_KIT_COUNT
                      ? 1 + voice - SC_VOICE_KIT : 0;
    return engine < SC_ENGINE_COUNT ? k_kit_space[engine][k] : 0;
}

/* ---- The song's amounts, as a screen shows them -------------------------------------------- */

static int share(int own, int most)
{
    const int s = most > 0 ? (100 * own + most / 2) / most : 0;
    return s > 100 ? 100 : s;
}

uint8_t sc_song_space_home(const sc_song *song)
{
    int most = 0;
    for (int i = 0; song && i < SC_MAX_SEATS; ++i) {
        const sc_seat *st = &song->seats[i];
        const int echo = share(st->echo, full(st)->echo), room = sc__hardware(song, i) ? 0 : share(st->room, full(st)->room);
        most = echo > most ? echo : most;
        most = room > most ? room : most;
    }
    return (uint8_t)most;
}

uint8_t sc_song_tone_home(const sc_song *song)
{
    int most = 0;
    for (int i = 0; song && i < SC_MAX_SEATS; ++i) {
        const int tone = sc__hardware(song, i) ? 0 : share(song->seats[i].tone, full(&song->seats[i])->tone);
        most = tone > most ? tone : most;
    }
    return (uint8_t)most;
}

uint8_t sc_song_pump_home(const sc_song *song)
{
    int most = 0;
    for (int i = 0; song && i < SC_MAX_SEATS; ++i) {
        const sc_seat *st = &song->seats[i];
        const int pump = st->role < SC_SEAT_ROLE_COUNT ? share(st->pump, k_full_pump[st->role]) : 0;
        most = pump > most ? pump : most;
    }
    return (uint8_t)most;
}

static int8_t offset(int home, int amount)
{
    if (amount > 100)
        amount = 100;
    if (amount == home)
        return 0;
    if (amount < home)
        return (int8_t)(amount == 0 ? -100 : -((home - amount) * 100 + home / 2) / home);
    const int up = ((amount - home) * 100 + (100 - home) / 2) / (100 - home);
    return (int8_t)up;
}

void sc_song_set_space(sc_song *song, uint8_t amount)
{
    if (song)
        song->space = offset(sc_song_space_home(song), amount);
}

void sc_song_set_tone(sc_song *song, uint8_t amount)
{
    if (song)
        song->tone = offset(sc_song_tone_home(song), amount);
}

void sc_song_set_pump(sc_song *song, uint8_t amount)
{
    if (song)
        song->pump = offset(sc_song_pump_home(song), amount);
}

void sc__style_shape(sc_song *song, int style, int feel, bool drummer)
{
    static const int8_t of_role[SC_SEAT_ROLE_COUNT] = {
        [SC_SEAT_CHORDS] = 0, [SC_SEAT_SECTION] = 1, [SC_SEAT_BASS] = 2, [SC_SEAT_ARP] = 3, [SC_SEAT_LEAD] = 4,
        [SC_SEAT_DRUMS] = -1
    };
    const int rows = (int)(sizeof k_style_shape / sizeof k_style_shape[0]);
    const style_shape *s = &k_style_shape[rows - 1]; /* nothing */
    for (int i = 0; i < rows - 1; ++i)
        if (k_style_shape[i].style == style &&
            (k_style_shape[i].feel == feel || (k_style_shape[i].feel == SC_BAND_NONE && s->style != style)))
            s = &k_style_shape[i];
    song->pump = 0;
    song->pump_release = s->release;
    song->pump_four = (uint8_t)(s->style == style && (s->four || !drummer));
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        static const uint8_t none[5] = { 0 };
        sc_seat *st = &song->seats[i];
        const int k = st->role < SC_SEAT_ROLE_COUNT ? of_role[st->role] : -1;
        const uint8_t *w = k == 0 || k == 1 ? s->swell[k] : none;
        st->pump = k >= 0 ? s->pump[k] : 0;
        st->swell_from = w[0];
        st->swell_to = w[1];
        st->swell_beats = w[2];
        st->swell_turn = w[3];
        st->swell_curve = w[4];
    }
}

void sc__style_effects(sc_song *song, int style)
{
    const style_tone *t = &k_style_tone[style];
    const style_room *r = &k_style_room[style];
    song->tone = song->space = 0;
    song->tape = song->vinyl = 0; /* no style is a recording of itself */
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat *st = &song->seats[i];
        st->tone = st->sweep = st->room = 0;
        switch (st->role) {
        case SC_SEAT_CHORDS:  st->tone = t->chords;  st->room = r->chords;  break;
        case SC_SEAT_SECTION: st->tone = t->section; st->room = r->section; break;
        case SC_SEAT_ARP:     st->tone = t->arp;     st->room = r->arp;     break;
        case SC_SEAT_LEAD:    st->room = r->lead;    break;
        case SC_SEAT_DRUMS:   st->room = r->drums;   break;
        default:              break;
        }
        if (st->tone)
            st->sweep = t->sweep;
    }
}

/* ---- Arithmetic ------------------------------------------------------------------------------ */

float sc__exp2(float x)
{
    if (x < -100.0f) x = -100.0f;
    if (x > 100.0f)  x = 100.0f;
    const int n = (int)(x + 128.0f) - 128; /* floor */
    const float t = (x - (float)n) * 0.69314718f;
    const float y = 1.0f + t * (1.0f + t * (0.5f + t * (1.0f / 6.0f + t * (1.0f / 24.0f +
                    t * (1.0f / 120.0f)))));
    const uint32_t bits = (uint32_t)(n + 127) << 23;
    float scale;
    memcpy(&scale, &bits, sizeof scale);
    return y * scale;
}

float sc__tan(float x)
{
    const float x2 = x * x;
    return x * (945.0f - x2 * (105.0f - x2)) / (945.0f - x2 * (420.0f - 15.0f * x2));
}
