/* sc_loudness: how loud the chords patterns and bass figures of styles are, for the tables of starting
 * levels (band_players.c, or "loud" in a new style's file).
 *
 *     sc_loudness STYLE...    every pattern those styles play, a second keys player's too
 *     sc_loudness             of all styles
 *
 * One line each: comp or bass, the id, the number for the table. It is the RMS of the pattern alone at
 * level 1, per mille of full scale: averaged over six progressions, 84 and 124 BPM and richness 0 and
 * 1 (0 alone for a style that voices only what is written), played as hard as in the groove tier, with
 * the default chip sounds, the Shape and the swing the style gives it, the pump and the swell of its
 * seat, and no effects. SC_OUTPUT_GAIN is taken off again: the tables are about the mix ahead of it. */
#include "sc_internal.h"
#include "band_tables.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RATE  48000u
#define BLOCK 512u
#define QUIET 0.05f /* far under the limiter; the engine is linear there */

static const char *const k_prog[6] = { "I-V-vi-IV", "ii-V-I", "12_bar_blues", "i-VI-III-VII", "i-iv", "I-IV-V" };

static double loudness(const sc_song *song, void *mem, size_t size)
{
    static float out[2 * BLOCK];
    const sc_config cfg = { RATE, BLOCK };
    sc_engine *e = sc_engine_init(mem, size, &cfg);
    if (!e)
        return 0.0;
    sc_cmd cmd;
    memset(&cmd, 0, sizeof cmd);
    cmd.type = SC_CMD_SONG;
    cmd.u.song = song;
    sc_engine_post(e, &cmd);
    memset(&cmd, 0, sizeof cmd);
    cmd.type = SC_CMD_PLAY;
    sc_engine_post(e, &cmd);
    double sum = 0.0;
    uint64_t left = 2 * sc_song_loop_frames(song, RATE);
    const uint64_t all = left;
    while (left) {
        const uint32_t n = left < BLOCK ? (uint32_t)left : BLOCK;
        sc_engine_render(e, out, n);
        for (uint32_t i = 0; i < n; ++i) {
            const double m = 0.5 * ((double)out[2 * i] + (double)out[2 * i + 1]);
            sum += m * m;
        }
        left -= n;
    }
    return sqrt(sum / (double)all) / (double)(QUIET * SC_OUTPUT_GAIN) * 1000.0;
}

/* second: the pattern of the second part, but as the chords would play it, since its level comes from the
 * same table (SECOND_SOUND in band_players.c has the rest). */
static double measure(int style, int feel, int tier, uint8_t role, int pat, bool second, void *mem, size_t size)
{
    double sum = 0.0;
    int n = 0;
    for (int p = 0; p < 6; ++p)
        for (int fast = 0; fast < 2; ++fast)
            for (int rich = 0; rich < 2; ++rich) {
                static sc_song s;
                sc_song_demo(&s);
                int prog = 0;
                while (prog < sc_progression_count() && strcmp(sc_progression_id(prog), k_prog[p]))
                    ++prog;
                sc_song_apply_progression(&s, prog);
                sc_song_apply_style(&s, style, feel, tier, false);
                const bool plain = s.seats[sc_song_find_seat(&s, SC_SEAT_CHORDS)].richness == 0;
                if (rich && plain)
                    continue;
                s.tempo_bpm = fast ? 124.0f : 84.0f;
                s.width = 0;
                const int seat = sc_song_find_seat(&s, role);
                if (second) {
                    s.seats[seat].feel = s.seats[SC_SEAT_ARP].feel;
                    s.seats[seat].patch.macros[SC_MACRO_SHAPE] = s.seats[SC_SEAT_ARP].patch.macros[SC_MACRO_SHAPE];
                    s.seats[seat].pump = s.seats[SC_SEAT_ARP].pump; /* the chords' own do not reach him */
                    s.seats[seat].swell_from = s.seats[seat].swell_to = 0;
                    s.seats[SC_SEAT_ARP].enabled = 0;
                }
                s.seats[seat].feel.pattern = (uint8_t)(pat + 1);
                for (int i = 0; i < SC_MAX_SEATS; ++i) {
                    sc_seat *st = &s.seats[i];
                    st->level = i == seat ? QUIET : st->role == SC_SEAT_BASS ? 1e-9f : 0.0f;
                    st->echo = st->tone = st->sweep = st->room = st->patch.ensemble = 0;
                    st->richness = (uint8_t)rich;
                    st->feel.busy = 50; /* as hard as the groove tier plays, whichever tier has it */
                }
                sc_song_compile(&s);
                sum += loudness(&s, mem, size);
                ++n;
            }
    return sum / n;
}

int main(int argc, char **argv)
{
    static bool done[2][256];
    const sc_config cfg = { RATE, BLOCK };
    const size_t size = sc_engine_size(&cfg);
    void *mem = malloc(size);
    if (!mem)
        return 1;
    for (int a = 1; a < argc; ++a) {
        int k = 0;
        while (k < sc_style_count() && strcmp(sc_style_id(k), argv[a]))
            ++k;
        if (k == sc_style_count()) {
            fprintf(stderr, "sc_loudness: no style %s\n", argv[a]);
            return 2;
        }
    }
    for (int style = 0; style < sc_style_count(); ++style) {
        bool wanted = argc == 1;
        for (int a = 1; a < argc; ++a)
            wanted = wanted || !strcmp(sc_style_id(style), argv[a]);
        for (int feel = 0; wanted && feel < sc_style_feel_count(style); ++feel)
            for (int tier = 0; tier < 4; ++tier) /* the last: what a second keys player has who is seated by hand */
                for (int part = 0; part < 3; ++part) { /* chords, bass, second chords part */
                    const int bass = part == 1;
                    sc_song s;
                    sc_song_demo(&s);
                    sc_song_apply_style(&s, style, feel, tier % 3, false);
                    if (tier == 3)
                        (void)sc_song_seat_player(&s, SC_SEAT_ARP, SC_SEAT_CHORDS, style, SC_TIER_GROOVE);
                    const uint8_t role = bass ? SC_SEAT_BASS : SC_SEAT_CHORDS;
                    const int seat = tier == 3 && part == 0 ? SC_SEAT_ARP : sc_song_find_seat(&s, role);
                    const int pat = part == 2 ? sc_style_second_part(style, feel, tier % 3) - 1
                                              : seat < 0 ? -1 : s.seats[seat].feel.pattern - 1;
                    if (pat < 0 || done[bass][pat])
                        continue;
                    done[bass][pat] = true;
                    printf("%s %s %.0f\n", bass ? "bass" : "comp",
                           bass ? sc_band_bass_figures[pat].id : sc_band_comp_patterns[pat].id,
                           measure(style, feel, tier == 3 ? SC_TIER_GROOVE : tier, role, pat, part == 2, mem, size));
                    fflush(stdout);
                }
    }
    free(mem);
    return 0;
}
