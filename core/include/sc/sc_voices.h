/* Instrument and kit ids for sc_patch.voice, above the role voices. Included by sc.h. */
#ifndef SC_VOICES_H
#define SC_VOICES_H

#define SC_VOICE_BANK 16 /* first instrument id in sc_patch.voice */
#define SC_VOICE_KIT  64 /* first extra kit; only a drums seat plays them */
#define SC_VOICE_BANK2 80 /* the instruments go on here */
#define SC_VOICE_BANK3 112 /* and here, after a gap */

/* The instrument list: one id means the same kind of instrument on every engine. Append only:
 * the numbers are stored in songs. Ids below 16 are the role voices (0..6), 64 to 79 are kits,
 * and the list goes on at SC_VOICE_BANK2 and SC_VOICE_BANK3. */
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
    SC_VOICE_GAP, /* up to SC_VOICE_BANK3: no instruments yet */
    SC_VOICE_TRAVEL_PAD = SC_VOICE_BANK3,
    SC_VOICE_TALK_LEAD,
    SC_VOICE_SCAN_BASS,
    SC_VOICE_TOWER_BELL,
    SC_VOICE_GLASS_PLUCK,
    SC_VOICE_STEP_KEYS,
    SC_VOICE_BLOOM_KEYS,
    SC_VOICE_WIDE_STACK,
    SC_VOICE_BANK2_END
} sc_voice_id;
#define SC_VOICE_BANK_COUNT 65 /* both ranges */

#define SC_VOICE_IS_INSTRUMENT(id) (((id) >= SC_VOICE_BANK && (id) < SC_VOICE_BANK_END) || \
                                    ((id) >= SC_VOICE_BANK2 && (id) < SC_VOICE_BANK2_END && \
                                     !((id) >= SC_VOICE_GAP && (id) < SC_VOICE_BANK3)))
#define SC_VOICE_IS_KIT(id) ((id) >= SC_VOICE_KIT && (id) < SC_VOICE_KIT + SC_KIT_COUNT)
/* An instrument's place in a table of SC_VOICE_BANK_COUNT entries, and back. */
#define SC_VOICE_INDEX(id) ((id) < SC_VOICE_BANK2 ? (id) - SC_VOICE_BANK \
                            : (id) - ((id) < SC_VOICE_BANK3 ? 0 : SC_VOICE_BANK3 - SC_VOICE_GAP) - SC_VOICE_BANK2 + \
                              (SC_VOICE_BANK_END - SC_VOICE_BANK))
#define SC_VOICE_AT(index) ((index) < SC_VOICE_BANK_END - SC_VOICE_BANK ? (index) + SC_VOICE_BANK \
                            : (index) - (SC_VOICE_BANK_END - SC_VOICE_BANK) + \
                              SC_VOICE_BANK2 + \
                              ((index) < SC_VOICE_INDEX(SC_VOICE_BANK3) ? 0 : SC_VOICE_BANK3 - SC_VOICE_GAP))

typedef enum { SC_KIT_TIGHT, SC_KIT_MACHINE, SC_KIT_BRUSH, SC_KIT_HAND, SC_KIT_COUNT } sc_kit_id;

typedef enum { SC_FAMILY_KEYS = 0, SC_FAMILY_MALLET, SC_FAMILY_PLUCK, SC_FAMILY_STRINGS, SC_FAMILY_WIND,
               SC_FAMILY_BASS, SC_FAMILY_LEAD, SC_FAMILY_COUNT } sc_voice_family;

#endif
