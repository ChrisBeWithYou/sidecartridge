/* Instrument and kit ids for sc_patch.voice, above the role voices. Included by sc.h. */
#ifndef SC_VOICES_H
#define SC_VOICES_H

#define SC_VOICE_BANK 16 /* first instrument id in sc_patch.voice */
#define SC_VOICE_KIT  64 /* first extra kit; only a drums seat plays them */
#define SC_VOICE_BANK2 80 /* the instruments go on here */
#define SC_VOICE_BANK3 160 /* and here */
#define SC_KIT_BANKED 4   /* kits in the tables of every engine */

/* The instrument list: one id means the same kind of instrument on every engine. Append only:
 * the numbers are stored in songs. Ids below 16 are the role voices (0..6), 64 to 79 are kits,
 * and the list goes on at SC_VOICE_BANK2 and SC_VOICE_BANK3. New instruments go at the end of that. */
typedef enum {
    SC_VOICE_PIANO = SC_VOICE_BANK,
    SC_VOICE_TINE,
    SC_VOICE_REED_EP,
    SC_VOICE_CLAV,
    SC_VOICE_HARPSI,
    SC_VOICE_ORGAN,
    SC_VOICE_PERC_ORGAN,
    SC_VOICE_SQUEEZE,
    SC_VOICE_VIBES,
    SC_VOICE_MARIMBA,
    SC_VOICE_BELLS,
    SC_VOICE_NYLON,
    SC_VOICE_STEEL,
    SC_VOICE_MUTED,
    SC_VOICE_TWANG,
    SC_VOICE_DRIVE,
    SC_VOICE_BANJO,
    SC_VOICE_HARP,
    SC_VOICE_KOTO,
    SC_VOICE_STAB,
    SC_VOICE_STRINGS,
    SC_VOICE_PAD,
    SC_VOICE_CHOIR,
    SC_VOICE_BRASS,
    SC_VOICE_TRUMPET,
    SC_VOICE_SAX,
    SC_VOICE_FLUTE,
    SC_VOICE_CLARINET,
    SC_VOICE_FIDDLE,
    SC_VOICE_FINGER,
    SC_VOICE_PICK,
    SC_VOICE_SLAP,
    SC_VOICE_UPRIGHT,
    SC_VOICE_SUB,
    SC_VOICE_SYNTH_BASS,
    SC_VOICE_ACID,
    SC_VOICE_SQUARE,
    SC_VOICE_SAW,
    SC_VOICE_WHISTLE,
    SC_VOICE_GLIDE,
    SC_VOICE_OCTAVE,
    SC_VOICE_THIN_STRINGS,
    SC_VOICE_TWIN_SQUARE,
    SC_VOICE_GRIT_BASS,
    SC_VOICE_LOG_MALLET,
    SC_VOICE_BANK_END,
    SC_VOICE_SYNC_LEAD = SC_VOICE_BANK2,
    SC_VOICE_PWM_LEAD,
    SC_VOICE_VOX_LEAD,
    SC_VOICE_FILTER_ARP,
    SC_VOICE_RING_BELL,
    SC_VOICE_SEQ_PLUCK,
    SC_VOICE_POLY_SYNTH,
    SC_VOICE_PWM_PAD,
    SC_VOICE_SWEEP_PAD,
    SC_VOICE_GROWL_BASS,
    SC_VOICE_PWM_BASS,
    SC_VOICE_THUMP_BASS,
    SC_VOICE_WAVE_CRAWL,
    SC_VOICE_METAL_PLUCK,
    SC_VOICE_ZIP_BASS,
    SC_VOICE_ECHO_PULSE,
    SC_VOICE_SNAP_BASS,
    SC_VOICE_BOUNCE_BASS,
    SC_VOICE_GLASS_KEYS,
    SC_VOICE_BITE_BRASS,
    SC_VOICE_METAL_BELL,
    SC_VOICE_SCREAM_LEAD,
    SC_VOICE_HOLLOW_ORGAN,
    SC_VOICE_TWANG_PLUCK,
    SC_VOICE_FLIP_LEAD,
    SC_VOICE_HARD_PLUCK,
    SC_VOICE_KICK_BASS,
    SC_VOICE_TIN_BUZZ,
    SC_VOICE_CHORD_BUZZ,
    SC_VOICE_ECHO_LEAD,
    SC_VOICE_TRILL_LEAD,
    SC_VOICE_DIVE_STAB,
    SC_VOICE_TRAVEL_PAD,
    SC_VOICE_TALK_LEAD,
    SC_VOICE_SCAN_BASS,
    SC_VOICE_TOWER_BELL,
    SC_VOICE_GLASS_PLUCK,
    SC_VOICE_STEP_KEYS,
    SC_VOICE_BLOOM_KEYS,
    SC_VOICE_WIDE_STACK,
    SC_VOICE_HIT_BASS,
    SC_VOICE_FIFTH_ARP,
    SC_VOICE_SWEEP_LEAD,
    SC_VOICE_RING_LEAD,
    SC_VOICE_STAIR_BASS,
    SC_VOICE_MORPH_LEAD,
    SC_VOICE_FLIP_PLUCK,
    SC_VOICE_TUNED_STATIC,
    SC_VOICE_BANK2_END,
    SC_VOICE_ARP_CHORD = SC_VOICE_BANK3,
    SC_VOICE_GRAND,
    SC_VOICE_SOFT_PIANO,
    SC_VOICE_HONKY_PIANO,
    SC_VOICE_PIPE_ORGAN,
    SC_VOICE_HARMONICA,
    SC_VOICE_LOW_STRINGS,
    SC_VOICE_SHORT_STRINGS,
    SC_VOICE_PIZZICATO,
    SC_VOICE_CELLO,
    SC_VOICE_TROMBONE,
    SC_VOICE_HORN,
    SC_VOICE_TUBA,
    SC_VOICE_SAX_SECTION,
    SC_VOICE_OBOE,
    SC_VOICE_BALAFON,
    SC_VOICE_KALIMBA,
    SC_VOICE_STEEL_PAN,
    SC_VOICE_TIMPANI,
    SC_VOICE_BANK3_END
} sc_voice_id;
#define SC_VOICE_BANK_COUNT 112 /* all three ranges */

#define SC_VOICE_IS_INSTRUMENT(id) (((id) >= SC_VOICE_BANK && (id) < SC_VOICE_BANK_END) || \
                                    ((id) >= SC_VOICE_BANK2 && (id) < SC_VOICE_BANK2_END) || \
                                    ((id) >= SC_VOICE_BANK3 && (id) < SC_VOICE_BANK3_END))
#define SC_VOICE_IS_KIT(id) ((id) >= SC_VOICE_KIT && (id) < SC_VOICE_KIT + SC_KIT_COUNT)
/* An instrument's place in a table of SC_VOICE_BANK_COUNT entries, and back. */
#define SC_VOICE_INDEX(id) ((id) < SC_VOICE_BANK2 ? (id) - SC_VOICE_BANK \
                            : (id) < SC_VOICE_BANK3 ? (id) - SC_VOICE_BANK2 + SC_VOICE_BANK_1ST \
                            : (id) - SC_VOICE_BANK3 + SC_VOICE_BANK_2ND)
#define SC_VOICE_AT(index) ((index) < SC_VOICE_BANK_1ST ? (index) + SC_VOICE_BANK \
                            : (index) < SC_VOICE_BANK_2ND ? (index) - SC_VOICE_BANK_1ST + SC_VOICE_BANK2 \
                            : (index) - SC_VOICE_BANK_2ND + SC_VOICE_BANK3)
#define SC_VOICE_BANK_1ST (SC_VOICE_BANK_END - SC_VOICE_BANK) /* instruments before the second range, */
#define SC_VOICE_BANK_2ND (SC_VOICE_BANK2_END - SC_VOICE_BANK2 + SC_VOICE_BANK_1ST) /* and the third */

/* The first ones are in every engine's tables. The others are samples, with one of the first behind
 * them for the drums that have none; sc_voice_name() is NULL where an engine plays another kit instead. */
typedef enum { SC_KIT_TIGHT, SC_KIT_MACHINE, SC_KIT_BRUSH, SC_KIT_HAND,
               SC_KIT_SAMPLED = SC_KIT_BANKED, SC_KIT_REAL, SC_KIT_COUNT } sc_kit_id;

typedef enum { SC_FAMILY_KEYS = 0, SC_FAMILY_MALLET, SC_FAMILY_PLUCK, SC_FAMILY_STRINGS, SC_FAMILY_WIND,
               SC_FAMILY_BASS, SC_FAMILY_LEAD, SC_FAMILY_COUNT } sc_voice_family;

/* Effect sounds, for one-shot prints only: 128 to 151 are given out, 152 to 159 are spare, and the
 * instruments go on at 160. The first six are on every engine, the others on the one named. They are no
 * instruments: sc_seat_set_voice() and song files refuse them, sc_voice_name() does not know them and
 * nothing offers them for a seat. See sc_fx_name(). */
#define SC_VOICE_FX 128
typedef enum {
    SC_FX_ZAP = SC_VOICE_FX,
    SC_FX_CHIRP,
    SC_FX_TICK,
    SC_FX_BURST,
    SC_FX_RISER, /* one bar */
    SC_FX_FALL, /* one bar */
    SC_FX_SPARKLE, /* 8-bit */
    SC_FX_RATTLE, /* 8-bit */
    SC_FX_CLANG, /* FM */
    SC_FX_DIVE, /* FM */
    SC_FX_TEAR, /* 6581 */
    SC_FX_RING, /* 6581 */
    SC_FX_STUTTER, /* 4-bit wave */
    SC_FX_CRUNCH, /* 4-bit wave */
    SC_FX_WHOOSH, /* wavetable */
    SC_FX_DROP, /* wavetable */
    SC_FX_BRAKE, /* 16-bit sampler */
    SC_FX_RUMBLE, /* 16-bit sampler */
    SC_FX_SHATTER, /* 32-bit disc */
    SC_FX_BOOM, /* 32-bit disc */
    SC_FX_LASER, /* two-operator FM */
    SC_FX_GROWL, /* two-operator FM */
    SC_FX_WARP, /* 64-bit cart */
    SC_FX_THUD, /* 64-bit cart */
    SC_VOICE_FX_END
} sc_fx_id;
#define SC_VOICE_IS_FX(id) ((id) >= SC_VOICE_FX && (id) < SC_VOICE_FX_END)

#endif
