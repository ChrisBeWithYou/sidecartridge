/* 16-bit sampler engine: short recordings, packed small, played at the pitch of the note.
 *
 *   blocks -> 4-point interpolation -> shelf -> envelope -> level
 *
 * The chip this is modelled on (the S-DSP family) had a few dozen kilobytes for every sound of a
 * piece. So a sound was a second of a recording at most, its end repeated, stored as 4-bit steps
 * and played a few keys up and down from where it was recorded. That is the sound: a real attack, a
 * loop that stands still, and a soft top.
 *
 *  - Samples: core/src/samples/, in a format of our own (tools/samplegen/FORMAT.md). A voice unpacks a
 *    block of 16 when it gets there. A loop comes out the same on every pass, by a rule of the format.
 *  - Interpolation: a bell over four samples, exactly as the format page has it. It takes the top off,
 *    and more so for a low note. A note far above its recording folds its highest partials back, as it
 *    did; the zones lie close enough together for it to stay a colour.
 *  - What dies away dies in the recording up to the loop, and from there on by the envelope, at the rate
 *    the recording was dying (sc_smp_zone.decay_cb_s) and faster for a key above it.
 *  - The envelope has 2048 levels and moves once a tick, in a straight line between two.
 *  - Drums are recordings too: a kit is a table of zones. The hand percussion is one set for all kits, faster
 *    or slower.
 *
 * Liberties. There was no filter: the shelf here is what Tone and a soft stroke move, and at the home value
 * and full strength it does nothing, to the bit. The echo of that chip is the band's own (sc_echo.c), voiced
 * for it. Up to 32 voices, where it had eight. No hardware mode: that is for chips without places and
 * echo of their own (sc_hardware.c).
 *
 * Position is a whole number of samples and 16 bits of fraction, counted from note on; modulation moves
 * on a tick of SMP_TICK frames from note on. Every note starts from the same state; one that takes
 * over a sounding voice fades that out.
 *
 * Macros, each neutral at the home value (Tone 0.3, Shape 0.25, Motion and Space 0):
 *   Tone    darker below, brighter above; on drums the speed of the tape, and pitch goes with it
 *   Shape   long to short: how fast it dies away, and what is held starts to die as well
 *   Motion  vibrato, after a moment; on drums a hit that starts higher and falls
 *   Space   how long a note rings on after it was let go
 */
#include "sc_sampler.h"
#include "sc_internal.h"
#include "sc_chip.h" /* SC__CHAR_SAMPLER */
#include "sc_fx.h"
#include "sc_glide.h"
#include "sc_perc.h"
#include "samples/sc_smp_bank.h"
#include "band_tables.h" /* sc_band_drum_voice: the ids a drums seat receives */

#include <string.h>

#define SMP_TICK    64          /* frames between two looks at pitch and level */
#define ONE         65536u      /* one sample of the recording */
#define STEP_MAX    (16u * ONE) /* bounds the work: at most one block a frame */
#define DECLICK_S   0.002f
#define LEVELS      2047.0f
#define DB          0.16609640f /* log2(10) / 20: decibels to octaves of level */
#define VIB_HZ      5.4f
#define VIB_WAIT_S  0.25f
#define RELEASE_MAX_MS 900.0f /* well inside the shortest loop, or that would not repeat */
#define SILENT_DB   66.0f       /* a release has fallen this far after its time */

_Static_assert((-1 >> 1) == -1, "the interpolation rounds down, also below zero");

/* ---- Patches ----------------------------------------------------------------------- */

typedef struct smp_patch {
    uint8_t ins;                /* 1 + sc_smp_instrument_id; 0: the engine does not have this instrument */
    int8_t  semis;              /* plays this far from the note */
    float   gain;
    float   attack_ms;
    float   dies;               /* dB a second from the start on, on top of what the recording does */
    float   release_ms;         /* to silence */
    float   soft;               /* 0..1: how much duller a soft note is */
    float   vib, vib_motion;    /* semitones at Motion 0; added at 1 */
    float   slide_semi, slide_ms; /* pitch at the start, falling to the note */
    uint8_t high, high_from;    /* a bigger or smaller one of the family takes over: from this key up, */
    uint8_t low, low_to;        /* and up to this one; 0: none */
} smp_patch;

#define INS(name) (1 + SC_SMP_I_##name)

static const smp_patch k_patch[SC_SEAT_DRUMS] = {
    [SC_SEAT_CHORDS]  = { INS(GRAND_PIANO), 0, 1.897f, 0.0f, 0.0f, 220.0f, 0.6f, 0.0f, 0.12f, 0.0f, 0.0f, 0, 0, 0, 0 },
    [SC_SEAT_BASS]    = { INS(FINGER_BASS), 0, 1.686f, 0.0f, 0.0f, 90.0f, 0.5f, 0.0f, 0.20f, 0.0f, 0.0f, 0, 0, 0, 0 },
    [SC_SEAT_ARP]     = { INS(KALIMBA), 0, 1.750f, 0.0f, 0.0f, 420.0f, 0.4f, 0.0f, 0.20f, 0.0f, 0.0f, 0, 0, 0, 0 },
    [SC_SEAT_LEAD]    = { INS(OBOE), 0, 1.231f, 12.0f, 0.0f, 110.0f, 0.5f, 0.0f, 0.35f, 0.0f, 0.0f, 0, 0, 0, 0 },
    [SC_SEAT_SECTION] = { INS(STRINGS), 0, 1.242f, 70.0f, 0.0f, 380.0f, 0.4f, 0.0f, 0.18f, 0.0f, 0.0f, 0, 0, 0, 0 }
};

/* ---- Kits -------------------------------------------------------------------------- */

typedef struct smp_hit {
    uint16_t zone;              /* sc_smp_zone_id */
    float    semis;
    float    level;             /* peak of a full hit */
    float    dies;              /* dB a second on top */
} smp_hit;

#define Z(name) SC_SMP_Z_##name

enum { KIT_OWN = 0, KIT_ROWS = 1 + SC_KIT_COUNT };
#define KIT_ROW(kit) (1 + (kit))

static const smp_hit k_kit[KIT_ROWS][SC_BAND_DV_COUNT] = {
    [KIT_OWN] = { /* a drummer in a dry room */
        [SC_BAND_DV_KICK]      = { Z(DRY_KIT_KICK), 0.0f, 1.15f, 0.0f },
        [SC_BAND_DV_SNARE]     = { Z(DRY_KIT_SNARE), 0.0f, 1.24f, 0.0f },
        [SC_BAND_DV_XSTICK]    = { Z(DRY_KIT_XSTICK), 0.0f, 0.59f, 0.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(DRY_KIT_HH_CLOSED), 0.0f, 1.35f, 0.0f },
        [SC_BAND_DV_HH_OPEN]   = { Z(DRY_KIT_HH_OPEN), 0.0f, 2.21f, 0.0f },
        [SC_BAND_DV_HH_PEDAL]  = { Z(DRY_KIT_HH_PEDAL), 0.0f, 0.31f, 0.0f },
        [SC_BAND_DV_RIDE]      = { Z(DRY_KIT_RIDE), 0.0f, 1.55f, 0.0f },
        [SC_BAND_DV_CRASH]     = { Z(DRY_KIT_CRASH), 0.0f, 0.69f, 0.0f },
        [SC_BAND_DV_TOM_LOW]   = { Z(DRY_KIT_TOM_LOW), 0.0f, 1.05f, 0.0f },
        [SC_BAND_DV_TOM_MID]   = { Z(DRY_KIT_TOM_HI), -3.0f, 1.06f, 0.0f },
        [SC_BAND_DV_TOM_HI]    = { Z(DRY_KIT_TOM_HI), 0.0f, 1.07f, 0.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(DRY_KIT_TOM_LOW), -4.0f, 1.03f, 0.0f } },
    [KIT_ROW(SC_KIT_TIGHT)] = { /* the same one, tuned up and damped */
        [SC_BAND_DV_KICK]      = { Z(DRY_KIT_KICK), 2.0f, 1.17f, 50.0f },
        [SC_BAND_DV_SNARE]     = { Z(DRY_KIT_SNARE), 3.0f, 1.21f, 70.0f },
        [SC_BAND_DV_XSTICK]    = { Z(DRY_KIT_XSTICK), 2.0f, 0.66f, 40.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(DRY_KIT_HH_CLOSED), 1.0f, 1.69f, 120.0f },
        [SC_BAND_DV_HH_OPEN]   = { Z(DRY_KIT_HH_OPEN), 1.0f, 2.88f, 40.0f },
        [SC_BAND_DV_HH_PEDAL]  = { Z(DRY_KIT_HH_PEDAL), 1.0f, 0.41f, 90.0f },
        [SC_BAND_DV_RIDE]      = { Z(DRY_KIT_RIDE), 1.0f, 2.00f, 20.0f },
        [SC_BAND_DV_CRASH]     = { Z(DRY_KIT_CRASH), 1.0f, 0.85f, 20.0f },
        [SC_BAND_DV_TOM_LOW]   = { Z(DRY_KIT_TOM_LOW), 2.0f, 1.16f, 45.0f },
        [SC_BAND_DV_TOM_MID]   = { Z(DRY_KIT_TOM_HI), -1.0f, 1.17f, 45.0f },
        [SC_BAND_DV_TOM_HI]    = { Z(DRY_KIT_TOM_HI), 2.0f, 1.16f, 45.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(DRY_KIT_TOM_LOW), -2.0f, 1.19f, 45.0f } },
    [KIT_ROW(SC_KIT_MACHINE)] = {
        [SC_BAND_DV_KICK]      = { Z(DANCE_KIT_KICK), 0.0f, 0.69f, 0.0f },
        [SC_BAND_DV_SNARE]     = { Z(DANCE_KIT_SNARE), 0.0f, 1.00f, 0.0f },
        [SC_BAND_DV_XSTICK]    = { Z(DANCE_KIT_XSTICK), 0.0f, 0.41f, 0.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(DANCE_KIT_HH_CLOSED), 0.0f, 0.80f, 0.0f },
        [SC_BAND_DV_HH_OPEN]   = { Z(DANCE_KIT_HH_OPEN), 0.0f, 0.93f, 0.0f },
        [SC_BAND_DV_HH_PEDAL]  = { Z(DANCE_KIT_HH_PEDAL), 0.0f, 0.48f, 0.0f },
        [SC_BAND_DV_RIDE]      = { Z(DANCE_KIT_RIDE), 0.0f, 0.42f, 0.0f },
        [SC_BAND_DV_CRASH]     = { Z(DANCE_KIT_CRASH), 0.0f, 1.15f, 0.0f },
        [SC_BAND_DV_TOM_LOW]   = { Z(DANCE_KIT_TOM_LOW), 0.0f, 0.80f, 0.0f },
        [SC_BAND_DV_TOM_MID]   = { Z(DANCE_KIT_TOM_MID), 0.0f, 0.78f, 0.0f },
        [SC_BAND_DV_TOM_HI]    = { Z(DANCE_KIT_TOM_HI), 0.0f, 0.79f, 0.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(DANCE_KIT_TOM_FLOOR), 0.0f, 0.81f, 0.0f } },
    [KIT_ROW(SC_KIT_BRUSH)] = {
        [SC_BAND_DV_KICK]      = { Z(BRUSH_KIT_KICK), 0.0f, 0.85f, 0.0f },
        [SC_BAND_DV_SNARE]     = { Z(BRUSH_KIT_SNARE), 0.0f, 0.60f, 0.0f },
        [SC_BAND_DV_XSTICK]    = { Z(BRUSH_KIT_XSTICK), 0.0f, 0.33f, 0.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(BRUSH_KIT_HH_CLOSED), 0.0f, 0.49f, 0.0f },
        [SC_BAND_DV_HH_OPEN]   = { Z(BRUSH_KIT_HH_OPEN), 0.0f, 0.69f, 0.0f },
        [SC_BAND_DV_HH_PEDAL]  = { Z(BRUSH_KIT_HH_PEDAL), 0.0f, 0.29f, 0.0f },
        [SC_BAND_DV_RIDE]      = { Z(BRUSH_KIT_RIDE), 0.0f, 0.59f, 0.0f },
        [SC_BAND_DV_CRASH]     = { Z(BRUSH_KIT_CRASH), 0.0f, 1.53f, 0.0f },
        [SC_BAND_DV_TOM_LOW]   = { Z(BRUSH_KIT_TOM_LOW), 0.0f, 1.37f, 0.0f },
        [SC_BAND_DV_TOM_MID]   = { Z(BRUSH_KIT_TOM_HI), -3.0f, 1.39f, 0.0f },
        [SC_BAND_DV_TOM_HI]    = { Z(BRUSH_KIT_TOM_HI), 0.0f, 1.39f, 0.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(BRUSH_KIT_TOM_LOW), -4.0f, 1.37f, 0.0f } },
    [KIT_ROW(SC_KIT_HAND)] = { /* a wooden box to sit on, and what lies around it */
        [SC_BAND_DV_KICK]      = { Z(LATIN_PERC_CAJON_LOW), -2.0f, 1.26f, 0.0f },
        [SC_BAND_DV_SNARE]     = { Z(LATIN_PERC_CAJON_SLAP), 0.0f, 0.89f, 0.0f },
        [SC_BAND_DV_XSTICK]    = { Z(LATIN_PERC_WOODBLOCK), 0.0f, 0.33f, 0.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(HAND_PERC_SHAKER), 0.0f, 1.19f, 0.0f },
        [SC_BAND_DV_HH_OPEN]   = { Z(LATIN_PERC_CABASA), 0.0f, 1.71f, 0.0f },
        [SC_BAND_DV_HH_PEDAL]  = { Z(LATIN_PERC_TRIANGLE_MUTE), 0.0f, 0.40f, 0.0f },
        [SC_BAND_DV_RIDE]      = { Z(LATIN_PERC_TRIANGLE_OPEN), 0.0f, 0.46f, 0.0f },
        [SC_BAND_DV_CRASH]     = { Z(HAND_PERC_TAMBOURINE), -2.0f, 1.19f, 0.0f },
        [SC_BAND_DV_TOM_LOW]   = { Z(HAND_PERC_CONGA_LOW), 0.0f, 1.21f, 0.0f },
        [SC_BAND_DV_TOM_MID]   = { Z(HAND_PERC_CONGA_OPEN), 0.0f, 1.06f, 0.0f },
        [SC_BAND_DV_TOM_HI]    = { Z(HAND_PERC_BONGO_HI), 0.0f, 1.23f, 0.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(LATIN_PERC_FRAME_DRUM), 0.0f, 1.12f, 0.0f } },
    [KIT_ROW(SC_KIT_REAL)] = { /* a drummer in a room that is heard */
        [SC_BAND_DV_KICK]      = { Z(ROOM_KIT_KICK), 0.0f, 1.23f, 0.0f },
        [SC_BAND_DV_SNARE]     = { Z(ROOM_KIT_SNARE), 0.0f, 1.13f, 0.0f },
        [SC_BAND_DV_XSTICK]    = { Z(ROOM_KIT_XSTICK), 0.0f, 0.45f, 0.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(ROOM_KIT_HH_CLOSED), 0.0f, 0.55f, 0.0f },
        [SC_BAND_DV_HH_OPEN]   = { Z(ROOM_KIT_HH_OPEN), 0.0f, 0.63f, 0.0f },
        [SC_BAND_DV_HH_PEDAL]  = { Z(ROOM_KIT_HH_PEDAL), 0.0f, 0.22f, 0.0f },
        [SC_BAND_DV_RIDE]      = { Z(ROOM_KIT_RIDE), 0.0f, 0.66f, 0.0f },
        [SC_BAND_DV_CRASH]     = { Z(ROOM_KIT_CRASH), 0.0f, 0.71f, 0.0f },
        [SC_BAND_DV_TOM_LOW]   = { Z(ROOM_KIT_TOM_LOW), 0.0f, 1.14f, 0.0f },
        [SC_BAND_DV_TOM_MID]   = { Z(ROOM_KIT_TOM_HI), -3.0f, 1.07f, 0.0f },
        [SC_BAND_DV_TOM_HI]    = { Z(ROOM_KIT_TOM_HI), 0.0f, 1.06f, 0.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(ROOM_KIT_TOM_LOW), -4.0f, 1.13f, 0.0f } }
};

/* The clap and the hand percussion: one set, which each kit plays at a speed of its own. */
static const float k_perc_semis[KIT_ROWS] = {
    [KIT_ROW(SC_KIT_TIGHT)] = 1.5f, [KIT_ROW(SC_KIT_MACHINE)] = 0.7f, [KIT_ROW(SC_KIT_BRUSH)] = -1.2f,
    [KIT_ROW(SC_KIT_HAND)] = -0.6f, [KIT_ROW(SC_KIT_REAL)] = -0.3f
};
/* And as loud as it should be beside the snare of that kit (test_perc). */
static const float k_perc_level[KIT_ROWS][SC_PERC_VOICES] = {
    [KIT_OWN] = { 1.63f, 1.19f, 0.95f, 1.06f, 1.18f, 0.97f, 1.44f, 1.09f },
    [KIT_ROW(SC_KIT_TIGHT)] = { 1.40f, 1.01f, 0.82f, 0.91f, 0.99f, 0.81f, 1.25f, 0.93f },
    [KIT_ROW(SC_KIT_MACHINE)] = { 1.43f, 1.04f, 0.83f, 0.92f, 1.01f, 0.84f, 1.26f, 0.95f },
    [KIT_ROW(SC_KIT_BRUSH)] = { 0.90f, 0.67f, 0.53f, 0.59f, 0.66f, 0.55f, 0.79f, 0.62f },
    [KIT_ROW(SC_KIT_HAND)] = { 1.56f, 1.15f, 0.92f, 1.02f, 1.13f, 0.94f, 1.38f, 1.06f },
    [KIT_ROW(SC_KIT_REAL)] = { 1.63f, 1.19f, 0.95f, 1.06f, 1.18f, 0.97f, 1.44f, 1.09f }
};
static const smp_hit k_perc[SC_PERC_VOICES] = {
    [SC_BAND_DV_CLAP - SC_BAND_DV_COUNT]       = { Z(HAND_PERC_CLAP), 0.0f, 1.44f, 0.0f },
    [SC_BAND_DV_SHAKER - SC_BAND_DV_COUNT]     = { Z(HAND_PERC_SHAKER), 0.0f, 0.78f, 0.0f },
    [SC_BAND_DV_COWBELL - SC_BAND_DV_COUNT]    = { Z(HAND_PERC_COWBELL), 0.0f, 0.50f, 0.0f },
    [SC_BAND_DV_CONGA_HI - SC_BAND_DV_COUNT]   = { Z(HAND_PERC_CONGA_OPEN), 0.0f, 0.50f, 0.0f },
    [SC_BAND_DV_CONGA_LOW - SC_BAND_DV_COUNT]  = { Z(HAND_PERC_CONGA_LOW), 0.0f, 0.62f, 0.0f },
    [SC_BAND_DV_CONGA_SLAP - SC_BAND_DV_COUNT] = { Z(HAND_PERC_CONGA_SLAP), 0.0f, 0.51f, 0.0f },
    [SC_BAND_DV_CLAVE - SC_BAND_DV_COUNT]      = { Z(HAND_PERC_CLAVES), 0.0f, 0.75f, 0.0f },
    [SC_BAND_DV_TAMBOURINE - SC_BAND_DV_COUNT] = { Z(HAND_PERC_TAMBOURINE), 0.0f, 0.39f, 0.0f }
};
static const smp_hit k_unknown = { Z(DRY_KIT_HH_CLOSED), 0.0f, 0.14f, 0.0f };

#include "sc_sampler_bank.h"

/* An effect sound: a note that ignores note off. In a timed one `ride` moves pitch, shelf and level. */
typedef struct smp_fx {
    uint16_t   zone;            /* a drum to play as a note, 0: p.ins (zone 0 is no drum) */
    smp_patch  p;
    sc_fx_ride ride;
} smp_fx;

#include "sc_fx_sampler.h"

/* ---- Voice ------------------------------------------------------------------------- */

typedef struct smp_voice {
    const sc_smp_zone *z;
    const smp_patch   *p;       /* of a note */
    uint32_t sr;
    /* reading */
    uint32_t block;             /* the next one to unpack */
    uint32_t frac, inc;         /* how far past w[1], and per frame, in 65536ths of a sample */
    int32_t  h1, h2;            /* the unpacker's last two samples */
    int32_t  w[4];              /* the samples around the position: one behind it and two ahead */
    int16_t  out[SC_SMP_BLOCK_SAMPLES]; /* the block that is being read */
    uint8_t  at;                /* in it */
    uint8_t  over;              /* samples of nothing read past the end of a one-shot */
    uint8_t  looped;            /* the loop has been entered */
    /* playing */
    uint8_t  pitch, key;        /* asked for; the note it stands on (sc_arp) */
    uint8_t  left;              /* frames left in this tick */
    uint8_t  released, landing, ended;
    uint8_t  fx;                /* the id of an effect sound, else 0 */
    uint8_t  drum;              /* 1 + sc_band_drum_voice of a hit, else 0 */
    uint8_t  hot;           /* its peaks are rounded off */
    double   base;              /* step at the nominal pitch, in samples */
    float    amp, amp_step;     /* ramping over the tick */
    float    level;             /* gain, zone and stroke */
    float    env;               /* 1 at the start, dying */
    float    dies, release_ms;  /* of the patch or the hit */
    float    dying, falling, ending; /* factor per tick: before the loop, in it, and once let go */
    float    slide, sway;       /* semitones away from the note: sliding, and the vibrato */
    union {
        float    slide_mul;
        uint32_t span;          /* a timed effect, which has no slide: frames in all */
    };
    float    lp, lp_c;          /* one-pole low-pass */
    float    shelf, shelf_step; /* how much of what is above it stays; ramping over the tick */
    float    stroke;            /* and what a soft stroke leaves of that */
    float    rise;              /* 0..1: the attack */
    float    macros[SC_MACROS];
    uint32_t age;               /* ticks since note on */
    float    last_out;          /* last sample this voice added to the mix */
    float    declick, declick_step;
} smp_voice;

_Static_assert(sizeof(smp_voice) <= SC_VOICE_STATE_MAX, "voice state too large");

/* ---- Unpacking (tools/samplegen/FORMAT.md, sections 3 to 5) ---------------------------- */

static void unpack(smp_voice *v)
{
    static const int32_t filters[4][2] = { { 0, 0 }, { 60, 0 }, { 122, -60 }, { 115, -52 } };
    const uint8_t *b = v->z->data + (size_t)v->block * SC_SMP_BLOCK_BYTES;
    const int32_t scale = (int32_t)1 << (b[0] >> 4);
    const int32_t fa = filters[(b[0] >> 2) & 3][0], fb = filters[(b[0] >> 2) & 3][1];
    int32_t h1 = v->h1, h2 = v->h2;
    for (int i = 0; i < SC_SMP_BLOCK_SAMPLES; ++i) {
        int32_t n = (i & 1) ? (b[1 + i / 2] & 15) : (b[1 + i / 2] >> 4);
        n = (n ^ 8) - 8; /* 8 to 15 are below zero */
        int32_t s = ((fa * h1 + fb * h2) >> 6) + n * scale;
        s = s > 32767 ? 32767 : s < -32768 ? -32768 : s;
        v->out[i] = (int16_t)s;
        h2 = h1;
        h1 = s;
    }
    v->h1 = h1;
    v->h2 = h2;
    v->at = 0;
    if (++v->block == v->z->blocks && v->z->loop_block != SC_SMP_NO_LOOP)
        v->block = v->z->loop_block; /* its first block does not look back */
}

static int32_t next_sample(smp_voice *v)
{
    if (v->at == SC_SMP_BLOCK_SAMPLES) {
        if (v->block == v->z->blocks) { /* past the end of a one-shot */
            v->over = (uint8_t)(v->over < 4 ? v->over + 1 : 4);
            return 0;
        }
        if (v->block == v->z->loop_block)
            v->looped = 1;
        unpack(v);
    }
    return v->out[v->at++];
}

static void open_zone(smp_voice *v, const sc_smp_zone *z)
{
    v->z = z;
    v->at = SC_SMP_BLOCK_SAMPLES;
    for (int i = 1; i < 4; ++i)
        v->w[i] = next_sample(v);
}

/* ---- Note setup -------------------------------------------------------------------- */

static float unit(float m) { return m > 0.0f ? (m < 1.0f ? m : 1.0f) : 0.0f; } /* a NaN reads as 0 */

/* Straight lines through (0, a), (mid, b), (1, c). */
static float macro_line(float m, float mid, float a, float b, float c)
{
    return m < mid ? a + (b - a) * (m / mid) : b + (c - b) * ((m - mid) / (1.0f - mid));
}

static float fall_per_tick(const smp_voice *v, float db_per_s)
{
    return sc__fx_exp2(-db_per_s * DB * (float)SMP_TICK / (float)v->sr);
}

static double semis_up(float semis) { return (double)sc__fx_exp2(semis * (1.0f / 12.0f)); }

static double key_ratio(int semis) /* exact enough to stay in tune with every other engine */
{
    static const double semitone[12] = {
        1.0, 1.0594630943592953, 1.122462048309373, 1.189207115002721,
        1.2599210498948732, 1.3348398541700344, 1.4142135623730951, 1.4983070768766815,
        1.5874010519681994, 1.681792830507429, 1.7817974362806785, 1.8877486253633868
    };
    int octave = 0;
    while (semis < 0) { semis += 12; --octave; }
    while (semis > 11) { semis -= 12; ++octave; }
    double r = semitone[semis];
    for (; octave > 0; --octave) r *= 2.0;
    for (; octave < 0; ++octave) r *= 0.5;
    return r;
}

static const sc_smp_zone *zone_for(const smp_patch *p, int key)
{
    const uint8_t ins = p->high && key >= p->high_from ? p->high : p->low && key <= p->low_to ? p->low : p->ins;
    const sc_smp_instrument *in = &sc_smp_instruments[ins - 1];
    const sc_smp_zone *z = &sc_smp_zones[in->first_zone];
    int k = 0;
    while (k + 1 < in->zone_count && key > z[k].key_hi)
        ++k;
    return z + k;
}

static const smp_patch *patch_for(uint8_t voice)
{
    if (voice < SC_SEAT_DRUMS)
        return &k_patch[voice];
    if (SC_VOICE_IS_INSTRUMENT(voice) && k_bank[SC_VOICE_INDEX(voice)].ins)
        return &k_bank[SC_VOICE_INDEX(voice)];
    return &k_patch[SC_SEAT_CHORDS];
}

static int kit_row(uint8_t voice)
{
    if (!SC_VOICE_IS_KIT(voice))
        return KIT_OWN;
    const int row = KIT_ROW(voice - SC_VOICE_KIT);
    return k_kit[row][SC_BAND_DV_KICK].level > 0.0f ? row : KIT_OWN;
}

static const smp_hit *hit_for(uint8_t voice, uint8_t drum)
{
    if (SC_IS_PERC_VOICE(drum))
        return &k_perc[drum - SC_BAND_DV_COUNT];
    return drum < SC_BAND_DV_COUNT ? &k_kit[kit_row(voice)][drum] : &k_unknown;
}

static void smp_voice_init(void *vs, uint32_t sample_rate)
{
    smp_voice *v = (smp_voice *)vs;
    memset(v, 0, sizeof *v);
    v->p = &k_patch[SC_SEAT_CHORDS];
    v->z = &sc_smp_zones[0];
    v->sr = sample_rate;
    v->ended = 1;
}

/* What Tone leaves of the top. A hit has none of it: there Tone is the speed. */
static float shelf_for(const smp_voice *v)
{
    return v->drum ? 1.0f : v->stroke * macro_line(v->macros[SC_MACRO_TONE], 0.3f, 0.08f, 1.0f, 2.8f);
}

/* Shape and Space, in factors per tick. Pure: running it again changes nothing in a sounding note. */
static void apply_shape(smp_voice *v)
{
    float dies = v->dies;
    const float shape = v->macros[SC_MACRO_SHAPE];
    const bool held = v->z->loop_block != SC_SMP_NO_LOOP && v->z->decay_cb_s == 0;
    const float speed = (float)(v->base * (double)v->sr * 65536.0 / (double)v->z->rate_q16);
    const float cut = shape > 0.25f ? (shape - 0.25f) * (1.0f / 0.75f) : 0.0f;
    dies += cut * cut * (held ? 70.0f : 90.0f);
    v->dying = fall_per_tick(v, dies);
    v->falling = fall_per_tick(v, dies + 0.1f * (float)v->z->decay_cb_s * speed *
                                             macro_line(shape, 0.25f, 0.4f, 1.0f, 2.5f));
    const float ms = v->release_ms * macro_line(shape, 0.25f, 1.5f, 1.0f, 0.5f) *
                     (1.0f + 5.0f * v->macros[SC_MACRO_SPACE]);
    v->ending = fall_per_tick(v, SILENT_DB * 1000.0f / (ms < 4.0f ? 4.0f : ms < RELEASE_MAX_MS ? ms : RELEASE_MAX_MS));
}

static void start_hit(smp_voice *v, uint8_t voice, uint8_t drum, uint16_t velocity)
{
    const smp_hit *h = hit_for(voice, drum);
    const float vel = (float)velocity * (1.0f / 65535.0f), tone = v->macros[SC_MACRO_TONE];
    v->drum = (uint8_t)(1u + drum);
    /* The velocity curve of the other kits, so accents and ghosts sit the same. */
    v->level = h->level * (1.0f / 0.89f) * (0.25f * vel + 0.75f * vel * vel);
    const int row = kit_row(voice);
    const bool perc = SC_IS_PERC_VOICE(drum);
    if (perc)
        v->level *= k_perc_level[row][drum - SC_BAND_DV_COUNT];
    v->hot = drum == SC_BAND_DV_CLAP; /* nearly all peak: recorded hot, or it is not heard */
    open_zone(v, &sc_smp_zones[h->zone]);
    v->base = (double)v->z->rate_q16 / 65536.0 / (double)v->sr * semis_up(h->semis + (perc ? k_perc_semis[row] : 0.0f)) *
              (double)macro_line(tone, 0.3f, 0.75f, 1.0f, 1.4f);
    v->slide = 12.0f * v->macros[SC_MACRO_MOTION];
    v->slide_mul = 1.0f - (float)SMP_TICK / (0.03f * (float)v->sr);
    v->shelf = 1.0f;
    v->rise = 1.0f;
    v->dies = h->dies;
    v->release_ms = 40.0f;
    apply_shape(v);
}

static void smp_note_on(void *vs, uint8_t role, uint8_t pitch, uint16_t velocity,
                        const float macros[SC_MACROS])
{
    smp_voice *v = (smp_voice *)vs;
    const float tail = v->last_out; /* what a taken-over voice was playing */
    smp_voice_init(v, v->sr);
    v->declick = tail;
    v->declick_step = (tail < 0.0f ? -tail : tail) / (DECLICK_S * (float)v->sr);
    v->last_out = tail;
    v->ended = 0;
    v->pitch = v->key = pitch;
    v->env = 1.0f;
    for (int i = 0; i < SC_MACROS; ++i)
        v->macros[i] = unit(macros[i]);
    if (role == SC_SEAT_DRUMS || SC_VOICE_IS_KIT(role)) {
        start_hit(v, role, pitch, velocity);
        return;
    }
    v->fx = SC_VOICE_IS_FX(role) ? role : 0u;
    const smp_fx *fx = v->fx ? &k_fx[role - SC_VOICE_FX] : NULL;
    const smp_patch *p = v->p = fx ? &fx->p : patch_for(role);
    const float vel = (float)velocity * (1.0f / 65535.0f);
    const int key = pitch + p->semis;
    open_zone(v, fx && fx->zone ? &sc_smp_zones[fx->zone] : zone_for(p, key));
    v->level = p->gain * (0.35f * vel + 0.65f * vel * vel) *
               sc__fx_exp2(0.1f * (float)v->z->level_cb * DB);
    v->base = (double)v->z->rate_q16 / 65536.0 / (double)v->sr * key_ratio(key - v->z->root_key);
    const float corner = 700.0f + 2.0f * 8.1758f * (float)key_ratio(key < 0 ? 0 : key);
    v->lp_c = 1.0f - sc__fx_exp2(-9.0647203f * (corner < 6000.0f ? corner : 6000.0f) / (float)v->sr);
    v->rise = p->attack_ms > 0.0f ? 0.0f : 1.0f;
    v->slide = p->slide_semi;
    v->slide_mul = p->slide_ms > 0.0f ?
        1.0f - 1.0f / (1.0f + p->slide_ms * 0.001f * (float)v->sr / (float)SMP_TICK) : 0.0f;
    if (SC_FX_TIMED(role))
        v->span = 2u * v->sr;
    v->stroke = 1.0f - p->soft * (1.0f - vel);
    v->shelf = shelf_for(v);
    v->dies = p->dies;
    v->release_ms = p->release_ms;
    apply_shape(v);
}

static void smp_note_off(void *vs)
{
    smp_voice *v = (smp_voice *)vs;
    if (v->fx || (v->drum && v->drum != 1 + SC_BAND_DV_HH_OPEN))
        return;
    v->released = 1;
}

static void smp_set_macro(void *vs, uint8_t macro, float value)
{
    smp_voice *v = (smp_voice *)vs;
    if (macro >= SC_MACROS || v->drum) /* a drum hit keeps the macros it started with */
        return;
    v->macros[macro] = unit(value);
    apply_shape(v); /* the shelf goes to its new place over the next tick */
}

static void smp_set_span(void *vs, uint32_t frames)
{
    smp_voice *v = (smp_voice *)vs;
    if (SC_FX_TIMED(v->fx))
        v->span = frames;
}

static void smp_set_glide(void *vs, float semis, uint32_t frames)
{
    smp_voice *v = (smp_voice *)vs;
    if (v->drum || v->fx)
        return;
    v->slide = semis;
    v->slide_mul = sc__glide_rate(semis, (float)frames * (1.0f / (float)SMP_TICK));
}

/* The step of the reading, `semis` from the note. */
static uint32_t bent(const smp_voice *v, float semis)
{
    const double step = (semis == 0.0f ? v->base : v->base * semis_up(semis)) * (double)ONE + 0.5;
    return step < (double)STEP_MAX ? (uint32_t)step : STEP_MAX;
}

/* Another note of the chord on the same recording: it reads on, only faster. */
static void smp_set_arp(void *vs, int8_t semi)
{
    smp_voice *v = (smp_voice *)vs;
    if (v->drum || v->fx)
        return;
    int key = v->pitch + semi;
    while (key > 127)
        key -= 12;
    v->key = (uint8_t)(key < 0 ? 0 : key);
    v->base = (double)v->z->rate_q16 / 65536.0 / (double)v->sr *
              key_ratio(v->key + v->p->semis - v->z->root_key);
    v->inc = bent(v, v->slide + v->sway);
}

/* ---- Rendering ----------------------------------------------------------------------- */

static float vibrato(const smp_voice *v)
{
    const float depth = v->p->vib + v->p->vib_motion * v->macros[SC_MACRO_MOTION];
    const uint64_t frame = (uint64_t)v->age * SMP_TICK;
    const float in = (float)frame / (float)v->sr - VIB_WAIT_S;
    if (depth <= 0.0f || in <= 0.0f)
        return 0.0f;
    const uint32_t turn = v->sr * 10u;
    const float t = (float)(uint32_t)(frame * (uint32_t)(VIB_HZ * 10.0f + 0.5f) % turn) * 2.0f / (float)turn - 1.0f;
    const float wave = 4.0f * t * (1.0f - (t < 0.0f ? -t : t)); /* close to a sine */
    return depth * wave * (in < 0.25f ? 4.0f * in : 1.0f);
}

/* Pitch and level at the end of the coming tick. */
static void smp_tick(smp_voice *v)
{
    if (v->lp < 1.0e-12f && v->lp > -1.0e-12f)
        v->lp = 0.0f; /* what is left after the end of a sample */
    float to, shelf = shelf_for(v);
    if (SC_FX_TIMED(v->fx)) { /* on zero at the last tick that ends within the span */
        sc_fx_now now;
        sc__fx_at(&k_fx[v->fx - SC_VOICE_FX].ride, (v->age + 1u) * SMP_TICK,
                  v->span > SMP_TICK ? v->span - SMP_TICK : 0u, v->sr, &now);
        v->inc = bent(v, now.semi);
        shelf = sc__fx_exp2(now.open);
        to = v->level * now.level * now.land;
        v->landing = now.land <= 0.0f;
    } else {
        if (v->age > 0) {
            v->slide = v->slide_mul < 0.0f ? sc__glide_next(v->slide, v->slide_mul) : v->slide * v->slide_mul;
            if (v->slide < 0.005f && v->slide > -0.005f)
                v->slide = 0.0f;
        }
        v->sway = v->drum ? 0.0f : vibrato(v);
        v->inc = bent(v, v->slide + v->sway);
        if (v->rise < 1.0f && !v->released) { /* let go on the way up, it stays where it is */
            v->rise += (float)SMP_TICK / (v->p->attack_ms * 0.001f * (float)v->sr);
            if (v->rise > 1.0f)
                v->rise = 1.0f;
        }
        v->env *= v->looped ? v->falling : v->dying;
        if (v->released)
            v->env *= v->ending;
        const float env = (float)(int32_t)(v->env * v->rise * LEVELS + 0.5f);
        const bool rising = v->rise < 1.0f && !v->released;
        v->landing = (env <= 0.0f && !rising) || v->over >= 4;
        to = v->landing ? 0.0f : v->level * env * (1.0f / LEVELS);
        if (v->age == 0 && v->rise >= 1.0f)
            v->amp = to; /* a recording has a start of its own */
    }
    v->amp_step = (to - v->amp) * (1.0f / (float)SMP_TICK);
    v->shelf_step = v->age == 0 ? 0.0f : (shelf - v->shelf) * (1.0f / (float)SMP_TICK);
    if (v->age == 0)
        v->shelf = shelf;
    v->age++;
}

/* Slope 1 at 0, flat at +-1 from +-1.5 on. */
static float bend(float x)
{
    if (x > 1.5f) return 1.0f;
    if (x < -1.5f) return -1.0f;
    return x - x * x * x * (4.0f / 27.0f);
}

#define HOT_TOP 0.95f

/* Inside one tick. */
static void smp_run(smp_voice *v, float *buf, uint32_t n)
{
    const int16_t *k = sc_smp_kernel;
    const bool open = v->shelf == 1.0f && v->shelf_step == 0.0f, hot = v->hot != 0;
    const uint32_t inc = v->inc;
    uint32_t frac = v->frac;
    float amp = v->amp, shelf = v->shelf, lp = v->lp, y = 0.0f;
    const float amp_step = v->amp_step, shelf_step = v->shelf_step, c = v->lp_c;
    int32_t *w = v->w;
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t ph = frac >> 8;
        const int32_t s = (k[256 + ph] * w[0] + k[ph] * w[1] + k[256 - ph] * w[2] + k[512 - ph] * w[3]) >>
                          SC_SMP_KERNEL_SHIFT;
        const float x = (float)s * (1.0f / 32768.0f);
        lp += c * (x - lp);
        shelf += shelf_step;
        amp += amp_step;
        y = (open ? x : lp + shelf * (x - lp)) * amp;
        if (hot)
            y = HOT_TOP * bend(y * (1.0f / HOT_TOP));
        buf[i] += y;
        for (frac += inc; frac >= ONE; frac -= ONE) {
            w[0] = w[1];
            w[1] = w[2];
            w[2] = w[3];
            w[3] = next_sample(v);
        }
    }
    v->frac = frac;
    v->amp = amp;
    v->shelf = shelf;
    v->lp = lp;
    v->last_out = y;
}

static bool smp_render(void *vs, float *buf, uint32_t frames)
{
    smp_voice *v = (smp_voice *)vs;
    float *const start = buf;
    uint32_t left = frames;
    if (v->ended)
        v->last_out = 0.0f;
    while (left > 0 && !v->ended) {
        if (v->left == 0) {
            if (v->landing) { /* the last ramp has reached zero */
                v->ended = 1;
                v->last_out = 0.0f;
                break;
            }
            smp_tick(v);
            v->left = SMP_TICK;
        }
        const uint32_t n = left < v->left ? left : v->left;
        smp_run(v, buf, n);
        v->left = (uint8_t)(v->left - n);
        if (v->left == 0 && v->shelf_step != 0.0f)
            v->shelf = shelf_for(v); /* where the ramp was going, without its rounding */
        buf += n;
        left -= n;
    }
    if (v->declick != 0.0f) { /* fade out what a taken-over voice was playing */
        float d = v->declick;
        const float step = v->declick_step;
        for (uint32_t i = 0; i < frames && d != 0.0f; ++i) {
            d = d > step ? d - step : d < -step ? d + step : 0.0f;
            start[i] += d;
        }
        v->declick = d;
        v->last_out += d;
    }
    return !v->ended || v->declick != 0.0f;
}

const sc_engine_api sc_sampler_engine = {
    "sampler",
    sizeof(smp_voice),
    1,
    SC__CHAR_SAMPLER,
    smp_voice_init,
    smp_note_on,
    smp_note_off,
    smp_set_macro,
    smp_render,
    NULL, /* set_hardware */
    smp_set_span,
    smp_set_glide,
    smp_set_arp
};

/* The bank is read from the program's own file when it is first asked for, and that must not happen in the
 * audio thread. One byte a page is enough. */
void sc__sampler_touch(void)
{
    static volatile uint8_t sink;
    uint8_t sum = 0;
    for (int i = 0; i < SC_SMP_ZONE_COUNT; ++i) {
        const size_t bytes = (size_t)sc_smp_zones[i].blocks * SC_SMP_BLOCK_BYTES;
        for (size_t at = 0; at < bytes; at += 4096)
            sum = (uint8_t)(sum + sc_smp_zones[i].data[at]);
        sum = (uint8_t)(sum + sc_smp_zones[i].data[bytes - 1]);
    }
    sink = sum;
    (void)sink;
}

/* ---- Native character: the way out ----------------------------------------------------
 *
 * The sum of the voices bends a little before it would clip, evenly, then loses what a converter running at
 * 32 kHz could not carry, and what lies below hearing. */
#define TOP_HZ    13000.0f
#define LOW_HZ    18.0f
#define HEADROOM  1.5f

typedef struct smp_char {
    float pole, low;
    float x1, y1, lp;
} smp_char;

_Static_assert(sizeof(smp_char) <= SC_CHAR_STATE_MAX, "character state too large");

static void smp_char_init(void *cs, uint32_t sample_rate)
{
    smp_char *c = (smp_char *)cs;
    memset(c, 0, sizeof *c);
    c->pole = 1.0f - 6.2831853f * LOW_HZ / (float)sample_rate;
    c->low = 1.0f - sc__fx_exp2(-9.0647203f * TOP_HZ / (float)sample_rate);
}

static void smp_char_process(void *cs, float *buf, uint32_t frames)
{
    smp_char *c = (smp_char *)cs;
    const float pole = c->pole, low = c->low;
    float x1 = c->x1, y1 = c->y1, lp = c->lp;
    for (uint32_t i = 0; i < frames; ++i) {
        const float x = bend(buf[i] * (1.0f / HEADROOM)) * HEADROOM;
        y1 = x - x1 + pole * y1;
        x1 = x;
        lp += low * (y1 - lp);
        buf[i] = lp;
    }
    c->x1 = x1;
    c->y1 = y1;
    c->lp = lp;
}

const sc_character_api sc_sampler_character = {
    "sampler native",
    sizeof(smp_char),
    smp_char_init,
    smp_char_process,
    NULL /* set_hardware */
};
