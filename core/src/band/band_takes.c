/* Takes: the moves of every pattern and how a take picks them. See band_takes.h. */
#include "band_takes.h"

#include "../sc_internal.h"
#include "band_new_styles.h"
#include "band_pick.h"

#include <string.h>

#define BAR ((int32_t)SC_TICKS_PER_BAR)
#define PHRASE 4 /* bars */

/* Hash streams, apart from those in sc_rng.h, band_drums.c and band_comp.c. */
enum { STREAM_BAR = 0x60, STREAM_EXTRA, STREAM_MOVE, STREAM_END, STREAM_SIDE,
       STREAM_REPICK, STREAM_DRUM_TURN };
#define BASS_SEAT 0xFFu /* bass seats with one figure and seed share a line: no seat in it */

/* ---- Moves ---------------------------------------------------------------------- */

typedef struct edit { uint8_t at, what, arg; } edit;
typedef struct move {
    uint8_t id;    /* pattern, figure, groove or fill */
    uint8_t where; /* ANY bar, the END of a phrase, a FILL bar */
    uint8_t n;
    edit e[3];
} move;
enum { ANY = 0, END, FILL };

/* Comp: `at` is the step in the bar, `what` the new step byte (0: left out). First letter
 * the target (chord, shell, power fifth, pedal, top note), then the articulation (stab,
 * chug, sustain, ring, chuck), a: accent. */
enum {
    Cs = 0x01, Cc = 0x11, Cu = 0x21, Ck = 0x41, CsA = 0x81, CkA = 0xC1,
    Ss = 0x02, Su = 0x22, Sr = 0x32, SsA = 0x82, Fs = 0x03, Fc = 0x13, FsA = 0x83,
    Ps = 0x04, Pc = 0x14, Ts = 0x05, Tr = 0x35, Tk = 0x45
};
#define C(id) SC_BAND_COMP_##id
static const move k_comp[] = {
    { C(vamp_half), ANY, 1, { { 2, 0, 0 } } },
    { C(vamp_half), ANY, 1, { { 3, Cs, 0 } } },
    { C(vamp_half), ANY, 1, { { 3, Ts, 0 } } },
    { C(vamp_half), END, 1, { { 3, Cu, 0 } } },
    { C(vamp_half), END, 2, { { 2, 0, 0 }, { 3, Cu, 0 } } },
    { C(four_comp), ANY, 1, { { 1, 0, 0 } } },
    { C(four_comp), ANY, 1, { { 3, 0, 0 } } },
    { C(four_comp), ANY, 1, { { 1, Ts, 0 } } },
    { C(four_comp), END, 2, { { 2, 0, 0 }, { 3, Ts, 0 } } },
    { C(rock_chug), ANY, 1, { { 3, 0, 0 } } },
    { C(rock_chug), ANY, 1, { { 7, 0, 0 } } },
    { C(rock_chug), ANY, 1, { { 5, Cc, 0 } } },
    { C(rock_chug), ANY, 1, { { 1, 0, 0 } } },
    { C(rock_chug), END, 2, { { 6, 0, 0 }, { 7, CsA, 0 } } },
    { C(rock_chug), END, 2, { { 5, Cc, 0 }, { 7, CsA, 0 } } },
    { C(pop_push), ANY, 1, { { 7, Cs, 0 } } },
    { C(pop_push), ANY, 1, { { 5, Cs, 0 } } },
    { C(pop_push), ANY, 1, { { 6, 0, 0 } } },
    { C(pop_push), ANY, 1, { { 2, Ts, 0 } } },
    { C(pop_push), END, 2, { { 6, 0, 0 }, { 7, CsA, 0 } } },
    { C(pop_push), END, 1, { { 7, CsA, 0 } } },
    { C(boogie_stab), ANY, 1, { { 5, 0, 0 } } },
    { C(boogie_stab), ANY, 1, { { 1, 0, 0 } } },
    { C(boogie_stab), ANY, 1, { { 6, Ss, 0 } } },
    { C(boogie_stab), ANY, 1, { { 2, Ss, 0 } } },
    { C(boogie_stab), END, 2, { { 5, 0, 0 }, { 6, SsA, 0 } } },
    { C(metal_chug_8), ANY, 1, { { 5, 0, 0 } } },
    { C(metal_chug_8), ANY, 1, { { 3, 0, 0 } } },
    { C(metal_chug_8), ANY, 1, { { 7, 0, 0 } } },
    { C(metal_chug_8), ANY, 2, { { 1, 0, 0 }, { 2, FsA, 0 } } },
    { C(metal_chug_8), END, 3, { { 5, 0, 0 }, { 6, FsA, 0 }, { 7, 0, 0 } } },
    { C(metal_pedal_16), ANY, 2, { { 3, 0, 0 }, { 6, 0, 0 } } },
    { C(metal_pedal_16), ANY, 2, { { 5, 0, 0 }, { 13, 0, 0 } } },
    { C(metal_pedal_16), ANY, 3, { { 6, 0, 0 }, { 7, 0, 0 }, { 11, 0, 0 } } },
    { C(metal_pedal_16), ANY, 2, { { 12, FsA, 0 }, { 13, 0, 0 } } },
    { C(metal_pedal_16), END, 3, { { 11, 0, 0 }, { 13, 0, 0 }, { 14, FsA, 0 } } },
    { C(metal_gallop), ANY, 1, { { 5, Fc, 0 } } },
    { C(metal_gallop), ANY, 2, { { 9, Fc, 0 }, { 11, 0, 0 } } },
    { C(metal_gallop), ANY, 1, { { 6, 0, 0 } } },
    { C(metal_gallop), ANY, 1, { { 13, Fc, 0 } } },
    { C(metal_gallop), END, 2, { { 14, FsA, 0 }, { 15, 0, 0 } } },
    { C(funk_chank_16), ANY, 1, { { 6, Ck, 0 } } },
    { C(funk_chank_16), ANY, 1, { { 9, 0, 0 } } },
    { C(funk_chank_16), ANY, 1, { { 15, Ck, 0 } } },
    { C(funk_chank_16), ANY, 1, { { 12, Ck, 0 } } },
    { C(funk_chank_16), ANY, 1, { { 3, Ck, 0 } } },
    { C(funk_chank_16), ANY, 1, { { 7, 0, 0 } } },
    { C(funk_chank_16), ANY, 2, { { 12, Cs, 0 }, { 13, 0, 0 } } },
    { C(funk_chank_16), END, 1, { { 15, CsA, 0 } } },
    { C(funk_chank_16), END, 2, { { 14, 0, 0 }, { 15, CsA, 0 } } },
    { C(country_chuck), ANY, 1, { { 5, 0, 0 } } },
    { C(country_chuck), ANY, 1, { { 13, 0, 0 } } },
    { C(country_chuck), ANY, 1, { { 14, Ck, 0 } } },
    { C(country_chuck), ANY, 1, { { 8, Tk, 0 } } },
    { C(country_chuck), ANY, 1, { { 6, Ck, 0 } } },
    { C(country_chuck), END, 2, { { 14, Ck, 0 }, { 15, Tk, 0 } } },
    { C(reggae_skank), ANY, 1, { { 3, Tk, 0 } } },
    { C(reggae_skank), ANY, 1, { { 7, Tk, 0 } } },
    { C(reggae_skank), ANY, 1, { { 6, Ck, 0 } } },
    { C(reggae_skank), ANY, 1, { { 3, 0, 0 } } },
    { C(reggae_skank), END, 1, { { 7, 0, 0 } } },
    { C(reggae_skank), END, 1, { { 6, Tk, 0 } } },
    { C(disco_scratch_16), ANY, 2, { { 2, 0, 0 }, { 3, 0, 0 } } },
    { C(disco_scratch_16), ANY, 2, { { 8, 0, 0 }, { 9, 0, 0 } } },
    { C(disco_scratch_16), ANY, 2, { { 7, 0, 0 }, { 11, 0, 0 } } },
    { C(disco_scratch_16), ANY, 2, { { 13, 0, 0 }, { 15, 0, 0 } } },
    { C(disco_scratch_16), ANY, 2, { { 5, 0, 0 }, { 10, Tk, 0 } } },
    { C(disco_scratch_16), END, 3, { { 12, CsA, 0 }, { 13, 0, 0 }, { 15, 0, 0 } } },
    { C(bossa_comp), ANY, 1, { { 5, 0, 0 } } },
    { C(bossa_comp), ANY, 1, { { 3, 0, 0 } } },
    { C(bossa_comp), ANY, 1, { { 6, Cs, 0 } } },
    { C(bossa_comp), ANY, 2, { { 1, 0, 0 }, { 2, Cs, 0 } } },
    { C(bossa_comp), ANY, 1, { { 7, 0, 0 } } },
    { C(bossa_comp), END, 2, { { 6, Cs, 0 }, { 7, 0, 0 } } },
    { C(soul_stab_16), ANY, 1, { { 7, Cs, 0 } } },
    { C(soul_stab_16), ANY, 1, { { 14, 0, 0 } } },
    { C(soul_stab_16), ANY, 1, { { 10, Cs, 0 } } },
    { C(soul_stab_16), ANY, 2, { { 14, 0, 0 }, { 15, Cs, 0 } } },
    { C(soul_stab_16), ANY, 1, { { 6, Ts, 0 } } },
    { C(soul_stab_16), END, 1, { { 15, Ts, 0 } } },
    { C(soul_stab_16), END, 1, { { 10, Ts, 0 } } },
    { C(afrobeat_interlock), ANY, 1, { { 2, Ck, 0 } } },
    { C(afrobeat_interlock), ANY, 1, { { 6, 0, 0 } } },
    { C(afrobeat_interlock), ANY, 1, { { 8, 0, 0 } } },
    { C(afrobeat_interlock), ANY, 1, { { 13, 0, 0 } } },
    { C(afrobeat_interlock), ANY, 2, { { 9, 0, 0 }, { 10, Ts, 0 } } },
    { C(afrobeat_interlock), ANY, 1, { { 12, Ck, 0 } } },
    { C(afrobeat_interlock), END, 1, { { 15, Ck, 0 } } },
    { C(bajo_chop), ANY, 1, { { 1, Tk, 0 } } },
    { C(bajo_chop), ANY, 1, { { 3, Tk, 0 } } },
    { C(bajo_chop), ANY, 1, { { 2, Tk, 0 } } },
    { C(bajo_chop), END, 1, { { 2, Ck, 0 } } },
    { C(marcato4), ANY, 1, { { 14, Cs, 0 } } },
    { C(marcato4), ANY, 1, { { 15, Ck, 0 } } },
    { C(marcato4), ANY, 1, { { 10, Ts, 0 } } },
    { C(marcato4), ANY, 1, { { 6, Ts, 0 } } },
    { C(marcato4), END, 3, { { 4, 0, 0 }, { 6, CsA, 0 }, { 8, 0, 0 } } }, /* 3-3-2 */
    { C(marcato4), END, 2, { { 14, Ck, 0 }, { 15, Ck, 0 } } },
    { C(boom_chuck), ANY, 1, { { 2, Ts, 0 } } },
    { C(boom_chuck), ANY, 1, { { 1, Tk, 0 } } },
    { C(boom_chuck), ANY, 1, { { 3, Tk, 0 } } },
    { C(boom_chuck), END, 1, { { 2, Ck, 0 } } },
    { C(sock_rhythm), ANY, 1, { { 1, Ts, 0 } } },
    { C(sock_rhythm), ANY, 1, { { 3, Ts, 0 } } },
    { C(sock_rhythm), ANY, 1, { { 3, 0, 0 } } },
    { C(sock_rhythm), END, 1, { { 1, 0, 0 } } },
    { C(tenor_banjo_chop), ANY, 1, { { 1, Ck, 0 } } },
    { C(tenor_banjo_chop), ANY, 1, { { 3, Ck, 0 } } },
    { C(citypop_maj9_16), ANY, 1, { { 2, 0, 0 } } },
    { C(citypop_maj9_16), ANY, 1, { { 15, Cs, 0 } } },
    { C(citypop_maj9_16), ANY, 1, { { 7, 0, 0 } } },
    { C(citypop_maj9_16), ANY, 1, { { 3, Ts, 0 } } },
    { C(citypop_maj9_16), ANY, 2, { { 10, Ts, 0 }, { 11, 0, 0 } } },
    { C(citypop_maj9_16), END, 1, { { 14, Cs, 0 } } },
    { C(citypop_maj9_16), END, 1, { { 15, Ts, 0 } } },
    { C(synth_stab), ANY, 1, { { 7, Cs, 0 } } },
    { C(synth_stab), ANY, 1, { { 4, Cs, 0 } } },
    { C(synth_stab), ANY, 2, { { 2, 0, 0 }, { 3, CsA, 0 } } },
    { C(rhumba_boogie), ANY, 1, { { 3, Fs, 0 } } },
    { C(rhumba_boogie), ANY, 1, { { 12, Ts, 0 } } },
    { C(rhumba_boogie), ANY, 1, { { 10, Ts, 0 } } },
    { C(rhumba_boogie), ANY, 1, { { 11, Cs, 0 } } },
    { C(rhumba_boogie), END, 1, { { 12, Cs, 0 } } },
    { C(classical_arp), ANY, 2, { { 2, Sr, 0 }, { 3, Tr, 0 } } },
    { C(classical_arp), ANY, 2, { { 6, Sr, 0 }, { 7, Tr, 0 } } },
    { C(classical_arp), ANY, 1, { { 3, Tr, 0 } } },
    { C(classical_arp), ANY, 1, { { 5, Tr, 0 } } },
    { C(classical_arp), END, 1, { { 7, 0, 0 } } },
    { C(classical_arp), END, 2, { { 5, 0, 0 }, { 7, 0, 0 } } },
    { C(rasgueado_tangos), ANY, 1, { { 13, Cs, 0 } } },
    { C(rasgueado_tangos), ANY, 1, { { 7, Cs, 0 } } },
    { C(rasgueado_tangos), ANY, 1, { { 3, Tk, 0 } } },
    { C(rasgueado_tangos), ANY, 1, { { 14, 0, 0 } } },
    { C(rasgueado_tangos), ANY, 1, { { 11, Tk, 0 } } },
    { C(rasgueado_tangos), END, 2, { { 13, Cs, 0 }, { 15, Cs, 0 } } },
    { C(alternating_thumb_pick), ANY, 1, { { 1, 0, 0 } } },
    { C(alternating_thumb_pick), ANY, 1, { { 3, 0, 0 } } },
    { C(alternating_thumb_pick), ANY, 1, { { 6, 0, 0 } } },
    { C(alternating_thumb_pick), ANY, 1, { { 2, Sr, 0 } } }, /* a pinch */
    { C(alternating_thumb_pick), ANY, 1, { { 5, 0, 0 } } },
    { C(alternating_thumb_pick), END, 2, { { 5, Sr, 0 }, { 7, 0, 0 } } },
    { C(la_pompe), ANY, 1, { { 1, 0, 0 } } },
    { C(la_pompe), ANY, 1, { { 9, 0, 0 } } },
    { C(la_pompe), ANY, 1, { { 7, Tk, 0 } } },
    { C(la_pompe), ANY, 1, { { 15, Ck, 0 } } },
    { C(la_pompe), ANY, 1, { { 13, 0, 0 } } },
    { C(la_pompe), END, 2, { { 14, Ck, 0 }, { 15, Ck, 0 } } },
    { C(stride_oompah), ANY, 1, { { 2, Ps, 0 } } },
    { C(stride_oompah), ANY, 1, { { 1, Ts, 0 } } },
    { C(stride_oompah), ANY, 1, { { 3, Ts, 0 } } },
    { C(stride_oompah), END, 1, { { 2, Cs, 0 } } },
    { C(drone_wash), ANY, 1, { { 1, 0, 0 } } },
    { C(drone_wash), ANY, 1, { { 3, 0, 0 } } },
    { C(drone_wash), ANY, 1, { { 3, Tr, 0 } } },
    { C(drone_wash), ANY, 1, { { 1, Tr, 0 } } },
    { C(drone_wash), END, 1, { { 2, 0, 0 } } },
    { C(emo_twinkle), ANY, 1, { { 3, 0, 0 } } },
    { C(emo_twinkle), ANY, 1, { { 5, Tr, 0 } } },
    { C(emo_twinkle), ANY, 2, { { 9, Sr, 0 }, { 10, Tr, 0 } } },
    { C(emo_twinkle), ANY, 1, { { 13, Tr, 0 } } },
    { C(emo_twinkle), ANY, 1, { { 11, 0, 0 } } },
    { C(emo_twinkle), END, 2, { { 13, 0, 0 }, { 15, 0, 0 } } },
    { C(punk_down8), ANY, 1, { { 3, 0, 0 } } },
    { C(punk_down8), ANY, 1, { { 5, 0, 0 } } },
    { C(punk_down8), ANY, 1, { { 7, 0, 0 } } },
    { C(punk_down8), END, 2, { { 5, 0, 0 }, { 7, 0, 0 } } },
    SC_NEW_STYLES_COMP_MOVES /* generated, like the two below */
};
#undef C

/* Bass: `at` is the 16th in the bar, `what` semitones above the root (fitted to the chord
 * like the figure's own), GONE, or APPR: a scale step next to the coming root, moved to the
 * last 8th the chord has. `arg` is the tier: 0 ghost, 1 normal, 2 accent. */
enum { APPR = 0x40, GONE };
#define B(id) SC_BAND_BASS_##id
static const move k_bass[] = {
    { B(sustained_root), ANY, 1, { { 8, 7, 1 } } },
    { B(sustained_root), ANY, 1, { { 12, 7, 1 } } },
    { B(sustained_root), ANY, 1, { { 8, 12, 1 } } },
    { B(sustained_root), ANY, 1, { { 12, APPR, 1 } } },
    { B(sustained_root), END, 1, { { 14, APPR, 1 } } },
    { B(two_feel), ANY, 1, { { 12, APPR, 1 } } },
    { B(two_feel), ANY, 1, { { 8, 12, 1 } } },
    { B(two_feel), ANY, 1, { { 8, 4, 1 } } },
    { B(two_feel), ANY, 1, { { 14, APPR, 0 } } },
    { B(two_feel), ANY, 1, { { 6, 0, 0 } } },
    { B(two_feel), END, 2, { { 12, 4, 1 }, { 14, APPR, 1 } } },
    { B(two_feel_walk), ANY, 1, { { 8, 4, 1 } } },
    { B(two_feel_walk), ANY, 1, { { 14, APPR, 1 } } },
    { B(two_feel_walk), ANY, 1, { { 12, GONE, 0 } } },
    { B(two_feel_walk), ANY, 1, { { 6, 0, 0 } } },
    { B(two_feel_walk), ANY, 1, { { 8, 12, 1 } } },
    { B(two_feel_walk), END, 2, { { 12, 4, 1 }, { 14, APPR, 1 } } },
    { B(root_pump), ANY, 1, { { 14, APPR, 1 } } },
    { B(root_pump), ANY, 1, { { 6, 12, 1 } } },
    { B(root_pump), ANY, 1, { { 10, 7, 1 } } },
    { B(root_pump), ANY, 1, { { 2, GONE, 0 } } },
    { B(root_pump), ANY, 1, { { 12, 7, 1 } } },
    { B(root_pump), END, 2, { { 12, 7, 1 }, { 14, APPR, 1 } } },
    { B(root_pump), END, 2, { { 12, 4, 1 }, { 14, APPR, 1 } } },
    { B(root_gallop), ANY, 2, { { 14, 7, 1 }, { 15, 7, 1 } } },
    { B(root_gallop), ANY, 1, { { 6, GONE, 0 } } },
    { B(root_gallop), ANY, 2, { { 6, 12, 1 }, { 7, 12, 1 } } },
    { B(root_gallop), ANY, 1, { { 11, GONE, 0 } } },
    { B(root_gallop), END, 3, { { 12, 7, 2 }, { 14, APPR, 1 }, { 15, GONE, 0 } } },
    { B(bass_ostinato), ANY, 1, { { 12, APPR, 1 } } },
    { B(bass_ostinato), ANY, 1, { { 4, 4, 1 } } },
    { B(bass_ostinato), ANY, 1, { { 14, 9, 0 } } },
    { B(bass_ostinato), ANY, 1, { { 12, 12, 1 } } },
    { B(bass_ostinato), END, 2, { { 8, 7, 1 }, { 12, APPR, 1 } } },
    { B(funk_pocket_16), ANY, 1, { { 14, 12, 1 } } },
    { B(funk_pocket_16), ANY, 1, { { 6, GONE, 0 } } },
    { B(funk_pocket_16), ANY, 2, { { 2, 0, 0 }, { 3, GONE, 0 } } },
    { B(funk_pocket_16), ANY, 2, { { 11, GONE, 0 }, { 12, 7, 1 } } },
    { B(funk_pocket_16), ANY, 1, { { 13, 10, 0 } } },
    { B(funk_pocket_16), ANY, 1, { { 7, 12, 1 } } },
    { B(funk_pocket_16), END, 2, { { 12, 10, 1 }, { 14, APPR, 1 } } },
    { B(reggae_riddim), ANY, 1, { { 12, 0, 1 } } },
    { B(reggae_riddim), ANY, 1, { { 4, GONE, 0 } } },
    { B(reggae_riddim), ANY, 1, { { 10, GONE, 0 } } },
    { B(reggae_riddim), ANY, 1, { { 6, 7, 1 } } },
    { B(reggae_riddim), ANY, 1, { { 12, 7, 1 } } },
    { B(reggae_riddim), END, 1, { { 14, APPR, 1 } } },
    { B(octave_jump_bass), ANY, 1, { { 14, APPR, 1 } } },
    { B(octave_jump_bass), ANY, 1, { { 10, 7, 1 } } },
    { B(octave_jump_bass), ANY, 1, { { 6, 7, 1 } } },
    { B(octave_jump_bass), ANY, 1, { { 7, 12, 0 } } },
    { B(octave_jump_bass), ANY, 1, { { 4, 7, 1 } } },
    { B(octave_jump_bass), END, 2, { { 12, 7, 1 }, { 14, APPR, 1 } } },
    { B(bossa_bass), ANY, 1, { { 14, 12, 1 } } },
    { B(bossa_bass), ANY, 1, { { 6, 12, 1 } } },
    { B(bossa_bass), ANY, 1, { { 14, APPR, 1 } } },
    { B(bossa_bass), ANY, 1, { { 12, 0, 0 } } },
    { B(bossa_bass), ANY, 1, { { 8, 7, 1 } } },
    { B(bossa_bass), END, 2, { { 12, 7, 1 }, { 14, APPR, 1 } } },
    { B(afro_ostinato), ANY, 1, { { 14, APPR, 1 } } },
    { B(afro_ostinato), ANY, 1, { { 10, GONE, 0 } } },
    { B(afro_ostinato), ANY, 1, { { 12, 7, 1 } } },
    { B(afro_ostinato), ANY, 1, { { 4, GONE, 0 } } },
    { B(afro_ostinato), ANY, 1, { { 2, 12, 1 } } },
    { B(afro_ostinato), END, 2, { { 12, GONE, 0 }, { 14, 10, 1 } } },
    { B(oompah_polka), ANY, 1, { { 12, APPR, 1 } } },
    { B(oompah_polka), ANY, 1, { { 14, APPR, 1 } } },
    { B(oompah_polka), ANY, 1, { { 8, 4, 2 } } },
    { B(oompah_polka), ANY, 1, { { 8, 12, 2 } } },
    { B(oompah_polka), END, 2, { { 12, 4, 1 }, { 14, APPR, 1 } } },
    { B(oompah_walk), ANY, 1, { { 12, APPR, 1 } } },
    { B(oompah_walk), ANY, 1, { { 4, 4, 1 } } },
    { B(oompah_walk), ANY, 1, { { 14, APPR, 1 } } },
    { B(oompah_walk), ANY, 1, { { 12, GONE, 0 } } },
    { B(oompah_walk), ANY, 1, { { 12, 9, 1 } } },
    { B(oompah_walk), END, 2, { { 12, 4, 1 }, { 14, APPR, 1 } } },
    { B(habanera_332), ANY, 1, { { 11, 7, 1 } } },
    { B(habanera_332), ANY, 1, { { 14, APPR, 2 } } },
    { B(habanera_332), ANY, 1, { { 3, 0, 1 } } },
    { B(habanera_332), ANY, 1, { { 8, GONE, 0 } } },
    { B(habanera_332), ANY, 1, { { 14, 12, 2 } } },
    { B(habanera_332), END, 2, { { 11, GONE, 0 }, { 12, 7, 1 } } },
    { B(tresillo_nola), ANY, 1, { { 6, 7, 1 } } },
    { B(tresillo_nola), ANY, 1, { { 14, APPR, 1 } } },
    { B(tresillo_nola), ANY, 1, { { 12, 7, 1 } } },
    { B(tresillo_nola), ANY, 1, { { 3, 0, 1 } } },
    { B(tresillo_nola), ANY, 1, { { 6, 12, 1 } } },
    { B(tresillo_nola), END, 2, { { 12, 9, 1 }, { 14, APPR, 1 } } },
    SC_NEW_STYLES_BASS_MOVES
};
#undef B

/* Drums: `at` in 48ths of a bar, `what` the hit (0: left out) and above it its roll, `arg` the voice. The backbeat
 * and a clave stay; an END move is a pickup inside the groove. */
#define S(k) ((k) * 3) /* 16ths */
#define T(k) ((k) * 4) /* triplet 8ths */
#define KI SC_BAND_DV_KICK
#define SN SC_BAND_DV_SNARE
#define XS SC_BAND_DV_XSTICK
#define HH SC_BAND_DV_HH_CLOSED
#define OH SC_BAND_DV_HH_OPEN
#define RI SC_BAND_DV_RIDE
#define TH SC_BAND_DV_TOM_HI
#define TM SC_BAND_DV_TOM_MID
#define HA SC_BAND_HIT_ACCENT
#define HN SC_BAND_HIT_NORMAL
#define HG SC_BAND_HIT_GHOST
#define OPEN(at) { at, 0, HH }, { at, HN, OH }
#define G(id) SC_BAND_DRUM_##id
static const move k_drums[] = {
    { G(straight_8th_rock), ANY, 1, { { S(10), HN, KI } } },
    { G(straight_8th_rock), ANY, 1, { { S(6), HN, KI } } },
    { G(straight_8th_rock), ANY, 1, { { S(7), HG, SN } } },
    { G(straight_8th_rock), ANY, 2, { { S(7), HG, SN }, { S(9), HG, SN } } },
    { G(straight_8th_rock), ANY, 2, { OPEN(S(14)) } },
    { G(straight_8th_rock), ANY, 1, { { S(14), HN, KI } } },
    { G(straight_8th_rock), END, 3, { OPEN(S(14)), { S(14), HN, KI } } },
    { G(straight_8th_rock), END, 2, { { S(14), HG, SN }, { S(15), HN, SN } } },
    { G(four_on_floor), ANY, 1, { { S(7), HG, SN } } },
    { G(four_on_floor), ANY, 1, { { S(15), HG, SN } } },
    { G(four_on_floor), ANY, 2, { { S(14), 0, OH }, { S(14), HN, HH } } },
    { G(four_on_floor), ANY, 2, { { S(6), 0, OH }, { S(6), HN, HH } } },
    { G(four_on_floor), ANY, 2, { { S(3), HG, HH }, { S(11), HG, HH } } },
    { G(four_on_floor), END, 2, { { S(14), HN, KI }, { S(15), HN, SN } } },
    { G(half_time), ANY, 1, { { S(6), HN, KI } } },
    { G(half_time), ANY, 1, { { S(14), HN, KI } } },
    { G(half_time), ANY, 2, { OPEN(S(6)) } },
    { G(half_time), ANY, 2, { OPEN(S(14)) } },
    { G(half_time), ANY, 2, { { S(11), HG, SN }, { S(14), HG, SN } } },
    { G(half_time), END, 2, { { S(14), HG, SN }, { S(15), HN, SN } } },
    { G(shuffle_blues), ANY, 1, { { T(5), HG, SN } } },
    { G(shuffle_blues), ANY, 2, { { T(2), HG, SN }, { T(8), HG, SN } } },
    { G(shuffle_blues), ANY, 1, { { T(5), HN, KI } } },
    { G(shuffle_blues), ANY, 1, { { T(11), HN, KI } } },
    { G(shuffle_blues), ANY, 2, { OPEN(T(11)) } },
    { G(shuffle_blues), END, 2, { { T(8), HG, SN }, { T(11), HN, SN } } },
    { G(jazz_swing), ANY, 1, { { T(2), HG, RI } } },
    { G(jazz_swing), ANY, 1, { { T(5), 0, RI } } },
    { G(jazz_swing), ANY, 1, { { T(11), 0, RI } } },
    { G(jazz_swing), ANY, 1, { { T(8), HG, KI } } },
    { G(jazz_swing), END, 2, { { T(8), HG, SN }, { T(11), HG, KI } } },
    { G(ws_shuffle), ANY, 1, { { T(5), HG, SN } } },
    { G(ws_shuffle), ANY, 1, { { T(2), HN, RI } } },
    { G(ws_shuffle), ANY, 1, { { T(11), HN, KI } } },
    { G(ws_shuffle), ANY, 1, { { T(5), 0, RI } } },
    { G(ws_shuffle), END, 2, { { T(8), HG, SN }, { T(11), HG, SN } } },
    { G(ws_two_beat), ANY, 1, { { T(5), HN, RI } } },
    { G(ws_two_beat), ANY, 1, { { T(11), HN, RI } } },
    { G(ws_two_beat), ANY, 1, { { T(5), HG, SN } } },
    { G(ws_two_beat), ANY, 1, { { T(11), HG, KI } } },
    { G(ws_two_beat), END, 2, { { T(8), HG, SN }, { T(11), HG, SN } } },
    { G(reggae_one_drop), ANY, 2, { OPEN(S(14)) } },
    { G(reggae_one_drop), ANY, 2, { OPEN(S(6)) } },
    { G(reggae_one_drop), ANY, 1, { { S(14), HG, XS } } },
    { G(reggae_one_drop), ANY, 2, { { S(3), HG, HH }, { S(11), HG, HH } } },
    { G(reggae_one_drop), ANY, 1, { { S(3), HG, XS } } },
    { G(reggae_one_drop), ANY, 1, { { 0, 0, HH } } },
    { G(reggae_one_drop), END, 2, { { S(13), HG, XS }, { S(14), HN, XS } } },
    { G(funk_16th), ANY, 2, { { S(2), HN, KI }, { S(3), 0, KI } } },
    { G(funk_16th), ANY, 1, { { S(10), HN, KI } } },
    { G(funk_16th), ANY, 1, { { S(8), 0, KI } } },
    { G(funk_16th), ANY, 1, { { S(14), HN, KI } } },
    { G(funk_16th), ANY, 2, { OPEN(S(14)) } },
    { G(funk_16th), ANY, 2, { OPEN(S(6)) } },
    { G(funk_16th), ANY, 2, { { S(9), 0, SN }, { S(10), HG, SN } } },
    { G(funk_16th), ANY, 1, { { S(1), HG, SN } } },
    { G(funk_16th), ANY, 2, { { S(5), 0, HH }, { S(13), 0, HH } } },
    { G(funk_16th), END, 2, { { S(14), HN, SN }, { S(15), HN, SN } } },
    { G(metal_double_kick), ANY, 2, { { S(5), 0, KI }, { S(7), 0, KI } } },
    { G(metal_double_kick), ANY, 2, { { S(13), 0, KI }, { S(15), 0, KI } } },
    { G(metal_double_kick), ANY, 2, { { S(9), 0, KI }, { S(11), 0, KI } } },
    { G(metal_double_kick), ANY, 2, { OPEN(S(14)) } },
    { G(metal_double_kick), END, 2, { { S(14), HN, SN }, { S(15), HN, SN } } },
    { G(metal_drive), ANY, 1, { { S(1), HN, KI } } },
    { G(metal_drive), ANY, 1, { { S(9), HN, KI } } },
    { G(metal_drive), ANY, 1, { { S(7), 0, KI } } },
    { G(metal_drive), ANY, 1, { { S(10), 0, KI } } },
    { G(metal_drive), ANY, 2, { OPEN(S(14)) } },
    { G(metal_drive), END, 2, { { S(14), HN, SN }, { S(15), HN, SN } } },
    { G(train_beat), ANY, 1, { { S(7), HG, SN } } },
    { G(train_beat), ANY, 1, { { S(3), HG, SN } } },
    { G(train_beat), ANY, 1, { { S(6), 0, SN } } },
    { G(train_beat), ANY, 1, { { S(14), HN, KI } } },
    { G(train_beat), ANY, 1, { { S(10), 0, SN } } },
    { G(train_beat), END, 2, { { S(14), HN, SN }, { S(15), HN, SN } } },
    { G(country_backbeat), ANY, 1, { { S(10), HN, KI } } },
    { G(country_backbeat), ANY, 1, { { S(6), HN, KI } } },
    { G(country_backbeat), ANY, 1, { { S(14), HG, XS } } },
    { G(country_backbeat), ANY, 1, { { S(6), 0, HH } } },
    { G(country_backbeat), ANY, 2, { OPEN(S(14)) } },
    { G(country_backbeat), END, 2, { { S(14), HN, KI }, { S(14), HG, XS } } },
    { G(gospel_pocket), ANY, 1, { { S(15), HN, KI } } },
    { G(gospel_pocket), ANY, 1, { { S(5), 0, KI } } },
    { G(gospel_pocket), ANY, 2, { { S(3), HG, SN }, { S(11), HG, SN } } },
    { G(gospel_pocket), ANY, 2, { OPEN(S(14)) } },
    { G(gospel_pocket), ANY, 2, { OPEN(S(6)) } },
    { G(gospel_pocket), ANY, 2, { { S(7), 0, HH }, { S(11), 0, HH } } },
    { G(gospel_pocket), END, 2, { { S(14), HN, SN }, { S(15), HN, SN } } },
    { G(bossa), ANY, 2, { OPEN(S(14)) } },
    { G(bossa), ANY, 2, { { S(3), HG, HH }, { S(11), HG, HH } } },
    { G(bossa), ANY, 2, { { S(7), HG, HH }, { S(15), HG, HH } } },
    { G(bossa), ANY, 1, { { S(10), 0, HH } } },
    { G(bossa), ANY, 1, { { S(4), HG, KI } } },
    { G(bossa), END, 2, { { S(13), HG, HH }, { S(15), HG, HH } } },
    { G(second_line), ANY, 1, { { S(3), HG, SN } } },
    { G(second_line), ANY, 1, { { S(11), HG, SN } } },
    { G(second_line), ANY, 2, { { S(7), HG, SN }, { S(13), HG, SN } } },
    { G(second_line), ANY, 1, { { S(4), HN, KI } } },
    { G(second_line), ANY, 1, { { S(14), HN, OH } } },
    { G(second_line), END, 2, { { S(13), HN, SN }, { S(15), HN, SN } } },
    { G(soul_backbeat), ANY, 1, { { S(10), HN, KI } } },
    { G(soul_backbeat), ANY, 1, { { S(7), HN, KI } } },
    { G(soul_backbeat), ANY, 2, { { S(7), HG, SN }, { S(9), HG, SN } } },
    { G(soul_backbeat), ANY, 1, { { S(15), HG, SN } } },
    { G(soul_backbeat), ANY, 1, { { S(6), 0, HH } } },
    { G(soul_backbeat), END, 2, { { S(14), HN, KI }, { S(15), HN, SN } } },
    { G(soul_12_8), ANY, 1, { { T(5), HN, KI } } },
    { G(soul_12_8), ANY, 1, { { T(11), HN, KI } } },
    { G(soul_12_8), ANY, 1, { { T(8), HG, SN } } },
    { G(soul_12_8), ANY, 2, { { T(5), HG, SN }, { T(7), HG, SN } } },
    { G(soul_12_8), ANY, 1, { { T(10), 0, RI } } },
    { G(soul_12_8), END, 2, { { T(10), HG, SN }, { T(11), HN, SN } } },
    { G(afrobeat), ANY, 2, { OPEN(S(14)) } },
    { G(afrobeat), ANY, 2, { OPEN(S(6)) } },
    { G(afrobeat), ANY, 2, { { S(5), 0, HH }, { S(9), 0, HH } } },
    { G(afrobeat), ANY, 2, { { S(5), HG, SN }, { S(10), HG, SN } } },
    { G(afrobeat), ANY, 1, { { S(10), HN, KI } } },
    { G(afrobeat), ANY, 2, { { S(13), 0, HH }, { S(15), 0, HH } } },
    { G(afrobeat), END, 2, { { S(12), HN, SN }, { S(15), HN, SN } } },
    { G(funk_on_top), ANY, 2, { { S(2), HN, KI }, { S(3), 0, KI } } },
    { G(funk_on_top), ANY, 1, { { S(10), HN, KI } } },
    { G(funk_on_top), ANY, 1, { { S(8), 0, KI } } },
    { G(funk_on_top), ANY, 1, { { S(14), HN, KI } } },
    { G(funk_on_top), ANY, 2, { OPEN(S(14)) } },
    { G(funk_on_top), ANY, 2, { OPEN(S(6)) } },
    { G(funk_on_top), ANY, 2, { { S(9), 0, SN }, { S(10), HG, SN } } },
    { G(funk_on_top), ANY, 1, { { S(1), HG, SN } } },
    { G(funk_on_top), ANY, 2, { { S(5), 0, HH }, { S(13), 0, HH } } },
    { G(funk_on_top), END, 2, { { S(14), HN, SN }, { S(15), HN, SN } } },
    { G(soul_ballad_12_8), ANY, 1, { { T(5), HN, KI } } },
    { G(soul_ballad_12_8), ANY, 1, { { T(11), HN, KI } } },
    { G(soul_ballad_12_8), ANY, 1, { { T(8), HG, SN } } },
    { G(soul_ballad_12_8), ANY, 2, { { T(5), HG, SN }, { T(7), HG, SN } } },
    { G(soul_ballad_12_8), ANY, 1, { { T(10), 0, RI } } },
    { G(soul_ballad_12_8), END, 2, { { T(10), HG, SN }, { T(11), HN, SN } } },
    { SC_BAND_FILL_ROCK_TOM, FILL, 2, { { S(2), 0, SN }, { S(3), HG, SN } } },
    { SC_BAND_FILL_ROCK_TOM, FILL, 1, { { S(13), HN, TM } } },
    { SC_BAND_FILL_ROCK_TOM, FILL, 2, { { S(6), 0, SN }, { S(6), HN, TH } } },
    { SC_BAND_FILL_ROCK_TOM, FILL, 2, { { S(10), 0, TH }, { S(11), HN, TH } } },
    { SC_BAND_FILL_FUNK_SNARE, FILL, 2, { { S(6), 0, SN }, { S(12), HN, KI } } },
    { SC_BAND_FILL_FUNK_SNARE, FILL, 2, { { S(14), 0, SN }, { S(14), HA, TM } } },
    { SC_BAND_FILL_FUNK_SNARE, FILL, 2, { { S(11), 0, SN }, { S(13), 0, SN } } },
    { SC_BAND_FILL_JAZZ_TOM, FILL, 2, { { T(8), 0, SN }, { T(7), HN, SN } } },
    { SC_BAND_FILL_JAZZ_TOM, FILL, 2, { { T(9), 0, TM }, { T(9), HN, TH } } },
    { SC_BAND_FILL_JAZZ_TOM, FILL, 1, { { T(4), HG, SN } } },
    SC_NEW_STYLES_DRUM_MOVES
};
#undef G
#undef S
#undef T

/* ---- Picking ----------------------------------------------------------------------- */

#define MOVES_MAX 12 /* of one pattern */

static bool chance(uint32_t h, int pct) { return ((uint64_t)h * 100u >> 32) < (uint64_t)pct; }

/* One of every pair. */
static bool one_of_two(uint32_t seed, uint8_t seat, int bar, int bars)
{
    int pair = bar / 2 * 2;
    int one = pair + 1 < bars ? pair + (int)(sc_note_hash(seed, seat, pair, 0, STREAM_BAR) >> 31)
                              : pair;
    return bar == one;
}

static bool overlaps(const move *a, const move *b)
{
    for (int i = 0; i < a->n; ++i)
        for (int k = 0; k < b->n; ++k)
            if (a->e[i].at == b->e[k].at && a->e[i].arg == b->e[k].arg)
                return true;
    return false;
}

/* A drummer in a density tier other than the groove one. */
typedef struct drum_tier { const sc_band_drum_groove *g; int tier; } drum_tier;

/* A move is written against the groove tier. In another one it brings in no voice the tier leaves
 * out (a hat while the hand is on the ride), no ghost note of the hands for a drummer who plays few
 * notes, and no third kick in a row. */
static bool fits_tier(const drum_tier *t, int bar, const edit *e)
{
    if (e->what == SC_BAND_HIT_REST)
        return true;
    if (t->tier == SC_BAND_TIER_SPARSE && sc_band_drum_step_hit(e->what) == SC_BAND_HIT_GHOST &&
        e->arg != SC_BAND_DV_KICK)
        return false;
    const uint8_t limb = e->arg == OH ? HH : e->arg;
    if (!sc_band_drum_voice_plays(t->g, t->tier, limb) &&
        sc_band_drum_voice_plays(t->g, SC_BAND_TIER_GROOVE, limb))
        return false;
    if (e->arg == SC_BAND_DV_KICK && e->at % 3 == 0) {
        const int all = 48 * t->g->bars, at = bar % t->g->bars * 48 + e->at;
        bool k[5]; /* the 16ths around it */
        for (int i = 0; i < 5; ++i)
            k[i] = i != 2 && sc_band_drum_voice_hit(t->g, t->tier, SC_BAND_DV_KICK,
                                                    (at + 3 * (i - 2) + all) % all) != 0;
        return !(k[0] && k[1]) && !(k[1] && k[3]) && !(k[3] && k[4]);
    }
    return true;
}

/* True if the move changes what the tier plays in every bar of the groove. */
static bool changes_tier(const drum_tier *t, const move *m)
{
    for (int bar = 0; bar < t->g->bars; ++bar) {
        bool here = false;
        for (int k = 0; k < m->n; ++k)
            here = here || (fits_tier(t, bar, &m->e[k]) &&
                            sc_band_drum_voice_stroke(t->g, t->tier, m->e[k].arg,
                                                      bar * 48 + m->e[k].at) != m->e[k].what);
        if (!here)
            return false;
    }
    return true;
}

/* The rows of one pattern: from *tab on, as many as come back. The chords and bass tables are in order of
 * pattern (sc_band_moves_in_order), and a press looks here several times for every part. */
static int rows_of(const move **tab, int count, uint8_t id)
{
    const move *at = *tab, *const end = at + count;
    while (count > 0) {
        const int half = count / 2;
        if (at[half].id < id) {
            at += half + 1;
            count -= half + 1;
        } else {
            count = half;
        }
    }
    int n = 0;
    while (at + n < end && at[n].id == id)
        ++n;
    *tab = at;
    return n;
}

static bool in_order(const move *tab, int count)
{
    for (int i = 1; i < count; ++i)
        if (tab[i].id < tab[i - 1].id)
            return false;
    return true;
}

bool sc_band_moves_in_order(void)
{
    return in_order(k_comp, (int)(sizeof k_comp / sizeof k_comp[0])) &&
           in_order(k_bass, (int)(sizeof k_bass / sizeof k_bass[0]));
}

/* A move of pattern `id` whose edits all lie before `limit`; `not` and moves that touch the
 * same hits are left out. At the end of a phrase one of its END moves three times in four.
 * `bar` is what the draw is for: bars that pass the same number get the same move. */
static const move *pick(const move *tab, int count, uint8_t id, int where, int limit,
                        uint32_t seed, uint8_t seat, int bar, uint8_t stream, const move *not,
                        const drum_tier *tier)
{
    const move *fit[MOVES_MAX];
    const bool bass = tab == k_bass;
    if (tab != k_drums) /* grooves and fills are mixed there */
        count = rows_of(&tab, count, id);
    for (int pass = 0; pass < 2; ++pass) {
        int want = pass ? ANY : where, n = 0;
        if (want == END && !chance(sc_note_hash(seed, seat, bar, 0, STREAM_END), 75))
            continue;
        for (int i = 0; i < count && n < MOVES_MAX; ++i) {
            const move *m = &tab[i];
            if (m->id != id || m->where != want || (not && (m == not || overlaps(m, not))))
                continue;
            bool ok = true;
            for (int k = 0; k < m->n; ++k)
                ok = ok && (m->e[k].at < limit || (bass && m->e[k].what == APPR));
            if (ok && (!tier || changes_tier(tier, m)))
                fit[n++] = m;
        }
        if (n)
            return fit[(uint64_t)sc_note_hash(seed, seat, bar, 0, stream) * (uint32_t)n >> 32];
        if (want != END)
            break;
    }
    return NULL;
}

static int loop_bars(int32_t ticks)
{
    int bars = (int)((ticks + BAR - 1) / BAR);
    return bars > SC_MAX_LOOP_BARS ? SC_MAX_LOOP_BARS : bars;
}

sc_band_form_part sc_band_form(int bar, int bars)
{
    if (bars < 2)
        return SC_BAND_FORM_A;
    if (bar == bars - 1 || (bar % PHRASE == PHRASE - 1 && bars - 1 - bar >= 2))
        return SC_BAND_FORM_TURN;
    return bar % PHRASE == 1 ? SC_BAND_FORM_ANSWER : SC_BAND_FORM_A;
}

int sc_band_form_like(int bar, int bars)
{
    const sc_band_form_part part = sc_band_form(bar, bars);
    int first = 0;
    while (first < bar && sc_band_form(first, bars) != part)
        ++first;
    return first;
}

/* The home take plays A as written. A pattern with few hits also does in half of the others. */
static bool bar_has_move(uint32_t seed, uint8_t seat, sc_band_form_part part, bool busy)
{
    return part != SC_BAND_FORM_A ||
           (!sc_band_is_home_take(seed) &&
            (busy || chance(sc_note_hash(seed, seat, 0, 0, STREAM_EXTRA), 50)));
}

/* ---- Chords ------------------------------------------------------------------------- */

void sc_band_take_variants(uint8_t pattern, uint32_t seed, uint8_t seat, int32_t total_ticks,
                           uint8_t out[SC_MAX_LOOP_BARS])
{
    int n = pattern < SC_BAND_COMP_COUNT ? sc_band_comp_patterns[pattern].variants : 0;
    if (n < 3 || sc_band_is_home_take(seed)) {
        sc_band_comp_variants(pattern, seed, seat, total_ticks, out);
        return;
    }
    /* The home take's picks with the answer, the turnaround or both picked again: bars of one
     * letter play the first one's variant, so only that one counts. */
    const int bars = loop_bars(total_ticks);
    const uint32_t which = 1u + (uint32_t)((uint64_t)sc_note_hash(seed, seat, 0, 0, STREAM_BAR) *
                                           3u >> 32);
    sc_band_comp_variants(pattern, SC_BAND_HOME_SEED + seat, seat, total_ticks, out);
    for (int bar = 0; bar < bars; ++bar) {
        const sc_band_form_part part = sc_band_form(bar, bars);
        const uint32_t bit = part == SC_BAND_FORM_ANSWER ? 1u : 2u;
        if (sc_band_form_like(bar, bars) != bar ||
            (bars > 2 && (part == SC_BAND_FORM_A || !(which & bit))) ||
            (bars == 2 && part == SC_BAND_FORM_A))
            continue;
        int left = out[(bar + bars - 1) % bars], right = out[(bar + 1) % bars], was = out[bar];
        int k = (int)((uint64_t)sc_note_hash(seed, seat, part, 0, STREAM_REPICK) *
                      (uint32_t)n >> 32);
        /* with three values the bar may come out like one of its neighbours */
        while (k == was || (n > 3 && bars > 1 && (k == left || k == right)))
            k = (k + 1) % n;
        out[bar] = (uint8_t)k;
    }
}

void sc_band_take_comp(sc_band_comp_edits *out, uint8_t pattern, uint32_t seed, uint8_t seat,
                       const sc_band_timeline *tl)
{
    memset(out, 0, sizeof *out);
    if (pattern >= SC_BAND_COMP_COUNT)
        return;
    const sc_band_comp_pattern *p = &sc_band_comp_patterns[pattern];
    const int bars = loop_bars(tl->total_ticks), dur = SC_PPQ / p->div;
    int hits = 0;
    for (int i = 0; i < p->steps; ++i)
        hits += sc_band_comp_steps[p->offset + i] != 0;

    /* The grid restarts on every chord: the steps the longest one in the bar has room for. */
    int room[SC_MAX_LOOP_BARS] = { 0 };
    for (int i = 0; i < tl->count; ++i) {
        const sc_band_window *w = &tl->win[i];
        if (w->flags & SC_BAND_WIN_WRAPPED)
            continue;
        for (int32_t at = w->slot_start; at < w->end; at = (at / BAR + 1) * BAR) {
            int32_t bar = at / BAR, end = (bar + 1) * BAR < w->end ? (bar + 1) * BAR : w->end;
            int steps = (end - at + dur - 1) / dur;
            if (bar < SC_MAX_LOOP_BARS && steps > room[bar])
                room[bar] = steps;
        }
    }
    for (int bar = 0; bar < bars; ++bar) {
        const sc_band_form_part part = sc_band_form(bar, bars);
        if (!bar_has_move(seed, seat, part, hits >= 6 * p->bars))
            continue;
        int like = 0;
        while (tl->same && like < bar && (sc_band_form(like, bars) != part || room[like] != room[bar]))
            ++like;
        if (tl->same && like < bar) {
            memcpy(out->bar[bar], out->bar[like], sizeof out->bar[bar]);
            continue;
        }
        const int count = (int)(sizeof k_comp / sizeof k_comp[0]);
        const move *own = part == SC_BAND_FORM_ANSWER /* the answer is not what A does */
                              ? pick(k_comp, count, pattern, ANY, room[bar], seed, seat,
                                     SC_BAND_FORM_A, STREAM_MOVE, NULL, NULL) : NULL;
        const move *m = pick(k_comp, count, pattern, part == SC_BAND_FORM_TURN ? END : ANY,
                             room[bar], seed, seat, part, STREAM_MOVE, own, NULL);
        for (int k = 0; m && k < m->n; ++k) {
            out->bar[bar][k].at = (uint8_t)(m->e[k].at + 1);
            out->bar[bar][k].step = m->e[k].what;
        }
    }
}

_Static_assert(SC_MAX_CHORDS <= 32, "a mask of chords has 32 bits");

uint32_t sc_band_take_turns(uint32_t seed, uint8_t seat, int slots)
{
    uint32_t mask = 0;
    if (!sc_band_is_home_take(seed))
        for (int i = 0; i < slots && i < SC_MAX_CHORDS; ++i)
            if (one_of_two(seed ^ 0x7u, seat, i, slots))
                mask |= 1u << i;
    return mask;
}

bool sc_band_turn_voicing(sc_band_voicing *v, int keep, int lo, int hi, uint32_t first)
{
    const int n = v->count, top = n - 1;
    if (n > SC_MAX_CHORD_NOTES || n - keep < 2)
        return false;
    int span = v->midi[top] - v->midi[keep];
    if (span < 16)
        span = 16;
    for (uint32_t t = 0; t < 3; ++t) {
        const uint32_t kind = (first % 3 + t) % 3;
        const int from = kind == 0 ? top : kind == 1 ? keep : top - 1;
        if (kind == 2 && n - keep < 3)
            continue;
        int m = v->midi[from] + (kind == 1 ? 12 : -12);
        sc_band_voicing r = { 0, { 0 } };
        for (int i = 0; i < n; ++i) /* the others, still in order */
            if (i != from)
                r.midi[r.count++] = v->midi[i];
        int at = r.count++;
        for (; at > 0 && r.midi[at - 1] > m; --at)
            r.midi[at] = r.midi[at - 1];
        if (m < lo || m > hi || at < keep)
            continue;
        r.midi[at] = (uint8_t)m;
        bool ok = r.midi[top] - r.midi[keep] <= span;
        for (int i = 1; i < n; ++i) {
            int gap = r.midi[i] - r.midi[i - 1];
            ok = ok && gap > 0 && (gap >= 3 || r.midi[i] >= 55);
        }
        if (ok) {
            *v = r;
            return true;
        }
    }
    return false;
}

/* ---- Bass --------------------------------------------------------------------------- */

/* A scale step beside the coming chord's bass note, as the bass player would lead into it.
 * It obeys the rules a passing note has under this chord (no third over sus, no perfect fifth
 * over an altered one); without a step that does, the chord's fifth. */
static int approach(const sc_harmony_frame *f, const sc_harmony_frame *next, uint32_t roll)
{
    static const int8_t step[2][4] = { { -2, -1, 2, 1 }, { 1, 2, -1, -2 } };
    int root = sc_band_bass_root(f->root_pc, 0), land = sc_band_bass_root(next->bass_pc, 0);
    uint16_t ok = f->stated_mask;
    for (int k = 0; k < 7; ++k)
        ok = (uint16_t)(ok | 1u << f->scale_iv[k]);
    if (f->flags & SC_HF_NO_THIRD)      ok = (uint16_t)(ok & ~(1u << 3 | 1u << 4));
    if (f->flags & SC_HF_FIFTH_ALTERED) ok = (uint16_t)(ok & ~(1u << 7));
    if (f->family == SC_FAM_MINMAJ)     ok = (uint16_t)(ok & ~(1u << 11));
    if (f->family == SC_FAM_POWER)      ok = 1u | 1u << 7;
    for (int i = 0; i < 4; ++i) {
        int m = land + step[roll >> 31][i], iv = (m - root + 24) % 12;
        if (m >= sc_band_bass_range.floor && (ok >> iv & 1u))
            return m;
    }
    return root + 7; /* fitted to the chord with the rest of the line */
}

/* Puts a note at `tick`, replaces the one there, or removes it (pitch < 0). The note before a
 * new one ends there, also one tied over the loop end into the first bar. */
static void set_note(sc_band_bass_plan *p, int32_t tick, int32_t end, int32_t total, int pitch,
                     uint8_t tier, uint8_t pedal)
{
    int i = 0;
    while (i < p->count && p->note[i].tick < tick)
        ++i;
    const bool there = i < p->count && p->note[i].tick == tick;
    size_t tail = (size_t)(p->count - i) * sizeof p->note[0];
    if (pitch < 0) {
        if (there) {
            memmove(&p->note[i], &p->note[i + 1], tail - sizeof p->note[0]);
            p->count--;
        }
        return;
    }
    if (!there) {
        if (p->count >= SC_BAND_BASS_MAX_NOTES)
            return;
        memmove(&p->note[i + 1], &p->note[i], tail);
        p->count++;
        sc_band_bass_note *b = &p->note[i > 0 ? i - 1 : p->count - 1];
        int32_t from = i > 0 ? b->tick : b->tick - total;
        if (p->count > 1 && from + b->length > tick)
            b->length = tick - from;
        int32_t next = i + 1 < p->count && p->note[i + 1].tick < end ? p->note[i + 1].tick : end;
        int32_t most = tick % (SC_PPQ / 2) ? SC_PPQ * 9 / 40 : SC_PPQ * 9 / 20;
        p->note[i].slide = 0; /* a note put in does not slide, one played otherwise does as it did */
        p->note[i].slide_len = 0;
        p->note[i].tick = tick;
        p->note[i].length = next - tick < most ? next - tick : most;
        p->note[i].hold = 0;
        p->note[i].joins = 0;
    }
    p->note[i].pitch = (uint8_t)pitch;
    p->note[i].tier = tier;
    p->note[i].hold = (uint8_t)((p->note[i].hold & SC_BAND_B_TIE) | pedal);
}

static bool joins(int from, int to)
{
    int leap = from > to ? from - to : to - from;
    return leap > 0 && (leap <= 9 || leap == 12);
}

/* The rhythm of a walking line has no draws in it, so both lines have the same notes in the
 * same places. A stretch is swapped where the lines agree on the pitch class they land on at
 * both ends, so every approach still leads somewhere, and where neither join leaps. */
void sc_band_take_walk(sc_band_bass_plan *plan, const sc_band_bass_plan *again,
                       const sc_band_timeline *tl, const sc_harmony_frame *frames, uint32_t seed)
{
    sc_band_bass_seg seg[SC_BAND_BASS_MAX_SEGS];
    const int segs = sc_band_bass_segments(tl, frames, seg), n = plan->count;
    if (n != again->count || n == 0)
        return;
    int first[SC_BAND_BASS_MAX_SEGS]; /* note index; segment 0 may strike at the loop end */
    for (int i = 0, k = 0; i < segs; ++i) {
        while (i > 0 && k < n && plan->note[k].tick < seg[i].start)
            ++k;
        first[i] = i == 0 && seg[0].start < 0 ? -1 : k;
    }
    /* From a drawn place once round the loop, at most a third of it, never two in a row. */
    const int start = (int)((uint64_t)sc_note_hash(seed, BASS_SEAT, 0, 0, STREAM_REPICK) *
                            (uint32_t)segs >> 32);
    int left = segs / 3 > 1 ? segs / 3 : 1;
    for (int c = 0; c < segs && left > 0; ++c) {
        const int i = (start + c) % segs;
        for (int len = 1; len <= 4 && len <= left && c + len <= segs; ++len) {
            const int j = i + len;
            const int a = first[i], z = j < segs ? first[j] : first[j - segs] + n;
            const sc_band_bass_note *h = plan->note, *w = again->note;
            const int from = (a + n) % n, next = (z + n) % n;
            /* notes a..z-1 change, z is the next landing; an octave away will do */
            int shift = 0, lo = 127, hi = 0;
            bool differs = false, smooth = true, ok = false;
            for (int k = a; k < z; ++k) {
                int m = w[(k + n) % n].pitch;
                differs = differs || h[(k + n) % n].pitch % 12 != m % 12;
                lo = m < lo ? m : lo;
                hi = m > hi ? m : hi;
                smooth = smooth && (k == a || joins(w[(k - 1 + n) % n].pitch, m));
            }
            if (!differs || !smooth || h[from].pitch % 12 != w[from].pitch % 12 ||
                h[next].pitch % 12 != w[next].pitch % 12)
                continue;
            for (int t = 0; t < 3 && !ok; ++t) {
                shift = t == 0 ? 0 : t == 1 ? -12 : 12;
                ok = lo + shift >= sc_band_bass_range.floor && (t < 2 || hi + shift <= 43) &&
                     joins(h[(a - 1 + n) % n].pitch, w[from].pitch + shift) &&
                     joins(w[(z - 1 + n) % n].pitch + shift, h[next].pitch);
            }
            if (!ok)
                continue;
            for (int k = a; k < z; ++k)
                plan->note[(k + n) % n].pitch = (uint8_t)(w[(k + n) % n].pitch + shift);
            left -= len;
            c += len;
            break;
        }
    }
}

/* A figure as its moves see it. */
typedef struct bass_part {
    uint8_t  figure, pedal; /* a move in a pedal counts from its note */
    bool     holds, busy;
    uint32_t seed;
    int      bars;          /* of the loop */
} bass_part;

static bass_part part_of(uint8_t figure, uint32_t seed, int32_t total_ticks)
{
    const sc_band_bass_figure *fig = &sc_band_bass_figures[figure];
    bass_part p = { figure, 0, false, false, seed, loop_bars(total_ticks) };
    int hits = 0;
    for (int i = 0; i < fig->steps; ++i) {
        uint8_t fl = sc_band_bass_steps[fig->offset + i].flags;
        if (fl && !hits)
            p.pedal = fl & SC_BAND_B_PEDAL;
        hits += fl != 0;
        p.holds = p.holds || (i == 0 && (fl & SC_BAND_B_HOLD));
    }
    p.busy = hits >= 6 * fig->bars;
    return p;
}

/* The move of segment i of the line. */
static void move_bass(sc_band_bass_plan *plan, const sc_band_timeline *tl, const sc_harmony_frame *frames,
                      const bass_part *p, const sc_band_bass_seg *seg, int segs, int i)
{
    const sc_band_bass_seg *s = &seg[i];
    const uint32_t seed = p->seed;
    const int bar = s->grid / BAR;
    const sc_band_form_part part = sc_band_form(bar, p->bars);
    /* the end of a phrase is the last chord of its bar, any other move is in the first */
    const bool here = part == SC_BAND_FORM_TURN
                          ? i == segs - 1 || seg[i + 1].grid / BAR != bar
                          : i == 0 || seg[i - 1].grid / BAR != bar;
    if (!here || !bar_has_move(seed, BASS_SEAT, part, p->busy))
        return;
    const int count = (int)(sizeof k_bass / sizeof k_bass[0]);
    const int room = (s->end - s->grid + SC_TICKS_PER_16 - 1) / SC_TICKS_PER_16;
    const move *own = part == SC_BAND_FORM_ANSWER
                          ? pick(k_bass, count, p->figure, ANY, room, seed, BASS_SEAT,
                                 SC_BAND_FORM_A, STREAM_MOVE, NULL, NULL) : NULL;
    const move *m = pick(k_bass, count, p->figure, part == SC_BAND_FORM_TURN ? END : ANY, room,
                         seed, BASS_SEAT, part, STREAM_MOVE, own, NULL);
    const sc_harmony_frame *f = &frames[tl->win[sc_band_window_at(tl, s->grid)].slot];
    const sc_harmony_frame *nx =
        &frames[tl->win[sc_band_window_at(tl, seg[(i + 1) % segs].grid)].slot];
    for (int k = 0; m && k < m->n; ++k) {
        const edit *e = &m->e[k];
        int32_t tick = s->grid + e->at * SC_TICKS_PER_16;
        int pitch = sc_band_bass_root(f->root_pc, 0) + e->what;
        if (e->what == APPR) {
            while (tick >= s->end)
                tick -= SC_PPQ / 2;
            pitch = approach(f, nx, sc_note_hash(seed, BASS_SEAT, part, 0, STREAM_SIDE));
        }
        if (tick <= s->grid)
            continue; /* the first note of a chord stays */
        set_note(plan, tick, s->end, tl->total_ticks, e->what == GONE ? -1 : pitch, e->arg,
                 e->what == APPR ? 0 : p->pedal);
        /* a held figure keeps holding */
        for (int j = 0; p->holds && j < plan->count; ++j)
            if (plan->note[j].tick == tick)
                plan->note[j].length = s->end - tick;
    }
}

void sc_band_take_bass(sc_band_bass_plan *plan, const sc_band_timeline *tl,
                       const sc_harmony_frame *frames, uint8_t figure, uint32_t seed)
{
    if (figure >= SC_BAND_BASS_COUNT ||
        sc_band_bass_figures[figure].generator != SC_BAND_GEN_PATTERN)
        return;
    sc_band_bass_seg seg[SC_BAND_BASS_MAX_SEGS];
    const int segs = sc_band_bass_segments(tl, frames, seg);
    const bass_part p = part_of(figure, seed, tl->total_ticks);
    for (int i = 0; i < segs; ++i)
        move_bass(plan, tl, frames, &p, seg, segs, i);
}

void sc_band_take_bass_same(sc_band_bass_plan *plan, const sc_band_timeline *tl,
                            const sc_harmony_frame *frames, uint8_t figure, uint32_t seed,
                            uint8_t like[SC_MAX_LOOP_BARS])
{
    const sc_band_bass_figure *fig = &sc_band_bass_figures[figure];
    sc_band_bass_seg seg[SC_BAND_BASS_MAX_SEGS]; /* a bar each */
    int start[SC_MAX_LOOP_BARS + 1];
    const int segs = sc_band_bass_segments(tl, frames, seg);
    const bass_part p = part_of(figure, seed, tl->total_ticks);
    plan->count = 0;
    for (int i = 0; i < segs && i < SC_MAX_LOOP_BARS; ++i) {
        const int32_t ticks = seg[i].end - seg[i].grid;
        int j = 0;
        while (j < i && ((i - j) % fig->bars || seg[j].end - seg[j].grid != ticks ||
                         sc_band_form(j, p.bars) != sc_band_form(i, p.bars)))
            ++j;
        like[i] = (uint8_t)j;
        start[i] = plan->count;
        if (j == i) { /* moves stay inside their bar, so it makes no odds that the next one is not there yet */
            plan->count += sc_band_bass_pattern(figure, &seg[i],
                                                sc__pattern_bar(seg[i].grid, fig->bars) * (fig->div * 4),
                                                plan->note + plan->count, SC_BAND_BASS_MAX_NOTES - plan->count);
            move_bass(plan, tl, frames, &p, seg, segs, i);
            continue;
        }
        for (int k = start[j]; k < start[j + 1] && plan->count < SC_BAND_BASS_MAX_NOTES; ++k) {
            sc_band_bass_note *b = &plan->note[plan->count++];
            *b = plan->note[k];
            b->tick += (i - j) * BAR;
        }
    }
}

/* ---- Drums --------------------------------------------------------------------------- */

/* The groove itself has this voice on the first beat of the loop. */
static bool on_the_one(const sc_band_drum_groove *g, int tier, uint8_t voice)
{
    for (int i = g->lane_offset; i < g->lane_offset + g->lane_count; ++i)
        if (sc_band_drum_lanes[i].voice == voice &&
            sc_band_drum_lane_hit(i, 0, tier) != SC_BAND_HIT_REST)
            return true;
    return false;
}

typedef struct edit_list { sc_band_drum_edit *e; int n; } edit_list;

static void add(edit_list *l, uint8_t at, uint8_t hit, uint8_t voice)
{
    if (l->n < SC_BAND_DRUM_EDITS)
        l->e[l->n++] = (sc_band_drum_edit){ (uint8_t)(at + 1), voice, hit };
}

void sc_band_take_drums(sc_band_drum_edits *out, const sc_band_drummer *d)
{
    memset(out, 0, sizeof *out);
    if (d->groove >= SC_BAND_DRUM_COUNT)
        return;
    const sc_band_drum_groove *g = &sc_band_drum_grooves[d->groove];
    const int bars = loop_bars((int32_t)d->loop_ticks);
    const int count = (int)(sizeof k_drums / sizeof k_drums[0]);
    const bool home = sc_band_is_home_take(d->seed), full = d->loop_ticks % BAR == 0;
    const int tier = sc_band_drummer_tier(d);
    int hits = 0;
    for (int i = g->lane_offset; i < g->lane_offset + g->lane_count; ++i)
        for (int k = 0; k < sc_band_drum_lanes[i].steps; ++k)
            hits += sc_band_drum_lane_hit(i, k, tier) != SC_BAND_HIT_REST;
    const bool busy = hits >= 10 * g->bars;
    const drum_tier in = { g, tier };
    const drum_tier *other = tier != SC_BAND_TIER_GROOVE &&
                             (sc_band_drum_infos[d->groove].flags & SC_BAND_INFO_TIERED) ? &in : NULL;
    const bool own = sc_band_drums_own(d);
    const bool turns = own ? sc_band_drums_own_pick(d, 0, true) != 0 : sc_band_drums_turns(d->groove);
    out->phrased = 1;
    for (int bar = 0; bar < bars; ++bar) {
        const sc_band_form_part part = sc_band_form(bar, bars);
        const move *m[2] = { NULL, NULL };
        edit_list list = { out->bar[bar], 0 };
        out->like[bar] = (uint8_t)sc_band_form_like(bar, bars);
        /* A short loop comes round without a crash: an open hat on the one says it. An own turn says
         * itself what it lands on. */
        if (bar == 0 && bars > 2 && bars < SC_BAND_DRUM_FILL_EVERY && full && turns && !own &&
            on_the_one(g, tier, HH)) {
            add(&list, 0, 0, HH);
            add(&list, 0, HN, OH);
        }
        if (sc_band_drums_is_fill(d, bar)) {
            if (own) /* and no moves in its bar: the style wrote the end of it */
                out->turn[bar] = sc_band_drums_own_pick(d, bar, false);
            else if (!home)
                m[0] = pick(k_drums, count, g->fill, FILL, 48, d->seed, d->seat, bar, STREAM_MOVE,
                            NULL, NULL);
        } else if (part == SC_BAND_FORM_TURN) {
            if (bars > 2 && (full || bar < bars - 1) && turns)
                out->turn[bar] = own ? sc_band_drums_own_pick(d, bar, true)
                                     : (uint8_t)(1u + (sc_note_hash(d->seed, d->seat, 0, 0, STREAM_DRUM_TURN) >> 16) %
                                                          SC_BAND_DRUM_TURNS);
            else
                m[0] = pick(k_drums, count, d->groove, END, 48, d->seed, d->seat, part,
                            STREAM_MOVE, NULL, other);
        } else {
            const move *often = home ? NULL : pick(k_drums, count, d->groove, ANY, 48, d->seed,
                                                   d->seat, SC_BAND_FORM_A, STREAM_MOVE, NULL,
                                                   other);
            if (part == SC_BAND_FORM_ANSWER)
                m[0] = pick(k_drums, count, d->groove, ANY, 48, d->seed, d->seat, part,
                            STREAM_MOVE, often, other);
            if (part == SC_BAND_FORM_A || busy)
                m[1] = often;
        }
        for (int j = 0; j < 2; ++j)
            for (int k = 0; m[j] && k < m[j]->n; ++k)
                if (!other || fits_tier(other, bar, &m[j]->e[k]))
                    add(&list, m[j]->e[k].at, m[j]->e[k].what, m[j]->e[k].arg);
    }
}
