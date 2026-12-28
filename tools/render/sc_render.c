/* sc_render: renders the demo song, or a band playing in a style, offline to a stereo WAV
 * file, and makes every kind of print.
 *
 *   sc_render [--bars N | --loops N | --kit] [--style ID] [--tier T] [--prog ID] [--bpm N]
 *             [--feel N] [--drums-next] [--style-fills] [--engine chip|fm|wave|sid|quad] [--comp N] [--richness N]
 *             [--drums | --plain-drums] [--echo N] [--ensemble N] [--width N] [--tone N] [--sweep BARS] [--room N] [--song-tone N] [--space N] [--pump N]
 *             [--tape N] [--vinyl N] [--hardware 0|1] [--sounds] [--voice SEAT=SOUND] [--rate 48000|44100|32000] [-o out.wav]
 *   sc_render --live "mute:bass@2.3.1,unmute:bass@4.1.1,fill@3.4.1" ...
 *   sc_render --print loop|live|stems|chop|session|drum-shots|perc-shots|chord-shots|lead-notes|chord-notes|effect-shots [--out-dir DIR] ...
 *   sc_render --print effect-shots --effect NAME [-o out.wav] ...
 *   sc_render --print drum-shots|chord-shots|lead-notes|effect-shots --separate [--out-dir DIR] ...
 *   sc_render --song FILE [the options above that change a song]
 *   sc_render --save-song FILE [--replace] ...
 *   sc_render --list
 *   sc_render --list-progs STYLE
 *   sc_render --style-prog ID [--style ID] ...
 *
 * Uses only the public engine API, exactly as the application does, so a print
 * made here matches live playback sample for sample.
 */
#include "print_file.h"
#include "note_script.h"
#include "sc/sc.h"
#include "song_file.h"
#include "style_prog_notes.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BLOCK WAV_BLOCK

static void usage(void)
{
    fprintf(stderr,
            "usage: sc_render [--bars N | --loops N | --session N | --kit] [--style ID] [--tier T] [--prog ID]\n"
            "                 [--engine chip|fm|wave|sid|quad] [--bpm N] [--comp N] [--richness N] [--drums | --plain-drums] [--echo N]\n"
            "                 [--ensemble N] [--width N] [--tone N] [--sweep BARS] [--room N] [--song-tone N]\n"
            "                 [--space N] [--tape N] [--vinyl N] [--sounds] [--voice SEAT=SOUND] [--rate R] [-o out.wav]\n"
            "                 [--feel N] [--drums-next] [--style-fills] [--hardware 0|1]\n"
            "       sc_render --print KIND [print options] [the options above]\n"
            "       sc_render --song FILE [options]\n"
            "       sc_render --save-song FILE [--replace] [the options above]\n"
            "       sc_render --list | --list-progs STYLE\n"
            "  --live LIST performance moves, comma separated, each MOVE@bar.beat.16th counted from\n"
            "              1.1.1 through all loops. MOVE is mute:SEAT, unmute:SEAT, fill or reset.\n"
            "              SEAT: chords bass arp lead section drums, or a seat index 0 to 7.\n"
            "              Options: mute:SEAT:16th, :beat or :bar wait for the next such line;\n"
            "              fill:bar (default), fill:beat or fill:onebar, then :0 to :2 for energy;\n"
            "              prog:ID brings other chords (either kind of progression, in the song's key) at the\n"
            "              next bar line, from their first bar; prog:ID:keep at the bar the loop has reached.\n"
            "              Positions go on counting in loops of the song it began with\n"
            "  --bars N    render N bars of 4/4 (default: 2 loops of the demo)\n"
            "  --loops N   render N complete loops\n"
            "  --session N render N passes of the loop, each a different take (1 to 16)\n"
            "  --take N    start from take N instead of take 0\n"
            "  --kit       render the drum kit instead: every hit, then a short pattern\n"
            "  --style ID  let a band play in this style (the demo's arp sits out)\n"
            "  --tier T    bare, sparse, groove (default) or full; needs --style\n"
            "  --feel N    another feel of the style for the whole band, 0 up; see --list. Without it feel\n"
            "              0; with --drums-next the feel marked * in --list, in the styles that have one.\n"
            "              From 1 on, and from 0 on with --drums-next, at that feel's tempo unless --bpm\n"
            "              says another\n"
            "  --drums-next  give a feel its newer grooves and parts where it has some (marked + in --list,\n"
            "              with the newer tempo range where it differs)\n"
            "  --style-fills  the drummer plays the fills written for his groove, where it has some, as in a\n"
            "              new song of the application; without it the general ones\n"
            "  --prog ID   use this progression instead of the demo's chords\n"
            "  --engine E  sound engine for every seat: chip (default), fm, wave, sid, quad, sampler, disc, opl or cart\n"
            "  --bpm N     tempo, 20 to 400\n"
            "  --comp N    chords pattern number (sc_feel.pattern) in place of the style's\n"
            "  --arp-rate N  10 to 120 notes a second for chords that one voice runs through (0: the chip's own)\n"
            "  --richness N  0 plain .. 4 lush, for the whole band (default: the style's own)\n"
            "  --echo N    0 to 1. 0 = dry; more = every chords, section, arp and lead seat sends this much\n"
            "              to the band's echo (default: what the style uses, see --list)\n"
            "  --ensemble N  0 to 1. 0 = none; more = the section gets this much of the ensemble, and so do\n"
            "              the chords on the fm engine, as a chorus (default: what the style uses)\n"
            "  --width N   0 to 1. 0 = mono, both channels the same; more = the band spreads out over the\n"
            "              stereo field. In mono it always sounds the same (default: what the style uses,\n"
            "              0 without a style)\n"
            "%s",
            /* in two parts: a compiler need not take more than 4095 characters in one */
            "  --tone N    0 to 1. 0 = as it is; more = every seat but the drums gets darker and dirtier in\n"
            "              the manner of its engine (default: what the style uses)\n"
            "  --sweep N   that filter opens and closes about once every N bars; 0 = it stands still\n"
            "  --room N    0 to 1. 0 = dry; more = every seat but the bass sends this much to the room of\n"
            "              the engine; of the drums mostly the snare (default: what the style uses)\n"
            "  --song-tone N, --space N  0 to 1. TONE and SPACE (echo and room) of the whole song on one\n"
            "              scale: 0 = none, 1 = all; --list says where a style stands (default: there)\n"
            "  --pump N    0 to 1. How far the band dips with the kicks of the drummer's groove, heard or not:\n"
            "              0 = not at all (default: what the style uses)\n"
            "  --tape N, --vinyl N  0 to 100, whole numbers. The whole band as if it came off a cassette or a\n"
            "              record, or first one and then the other; 0 = off, the default. The app's six\n"
            "              steps are 17 33 50 67 83 100. One-shots too; every take has noise of its own\n"
            "  --hardware N  1 = the old chips as they were heard: chords left, section and arp right, the\n"
            "              rest in the centre, one bright repeat for an echo, no ensemble, tone filter or\n"
            "              room, and each chip's own converter and output filter. Nothing on the wave\n"
            "              engine. 0 = off (default: what the song says, 0 without --song)\n"
            "  --sounds    give every seat the instrument the style asks for; needs --style\n"
            "  --voice SEAT=SOUND  one seat plays this instrument or kit (after --sounds; repeat for more).\n"
            "              SOUND is a number or a name from --list, 'own' for the role's own. The seat joins\n"
            "              the band if it sits out; with --kit only 'drums' counts\n"
            "  --drums     include the drummer (left out by default, as in a print)\n"
            "  --plain-drums  the style's plain drummer instead: one steady bar, no fills (styles marked so in --list)\n"
            "  --list      print the engine, instrument, style (with its effects) and progression ids\n"
            "  --rate R    sample rate, 48000 (default), 44100 or 32000\n"
            "  -o PATH     output file (default: sc_demo.wav)\n");
    fprintf(stderr,
            "progressions of a style:\n"
            "  --list-progs STYLE  print the style's own: id, name, key, tempo, bars, feels, chords and what\n"
            "              each is about; * is the one it starts with\n"
            "  --style-prog ID  play this one, in its key, with its style's band in the first feel it lists.\n"
            "              With another --style that band plays these chords, in its own first feel;\n"
            "              --feel picks another one either way. The tempo is the progression's where the\n"
            "              feel that is played allows it, else the feel's own; --bpm goes before both.\n"
            "              ID 'start' with --style is the one the style opens with in the feel. With\n"
            "              --song only the chords change\n");
    fprintf(stderr,
            "saved songs:\n"
            "  --song FILE  render this song instead of the demo. Options given with it change it, whatever\n"
            "              their order: --engine --bpm --prog --style-prog --comp --arp-rate --richness --echo --ensemble --width\n"
            "              --tone --sweep --room --song-tone --space --pump --hardware --voice --drums --take. Those that would\n"
            "              put another band in its place do not go with it: --style --tier --feel\n"
            "              --drums-next --style-fills --plain-drums --sounds --kit\n"
            "              Players who were muted when it was saved stay silent, also with --drums and in\n"
            "              prints, but for one-shots, which are made all the same; without --print,\n"
            "              --live \"unmute:SEAT@1.1.1\" lets one in. A player the song was saved with as\n"
            "              left out of prints is not in a render at all, and unmute does not bring that one in;\n"
            "              --drums brings the drummer back, and --voice SEAT=SOUND any seat, which\n"
            "              then plays that sound\n"
            "  --save-song FILE  write the song all other options describe. Nothing is rendered unless -o,\n"
            "              --print or --session is there too\n"
            "  --replace   let --save-song write over a file that is there\n");
    fprintf(stderr,
            "playing along:\n"
            "  --notes FILE  play these notes and hold these chords over the band. One event a line, a time in\n"
            "              ms first, counted from the first downbeat (also with --print live, the only print\n"
            "              kind it goes with):\n"
            "                1500 90 3C 64         MIDI bytes in hex, for the lead: keys from 3C (middle C) up\n"
            "                1000 hold 5 seventh=dom7   a chord as in a song file; then: 3000 release\n"
            "                3500 pedal down       or: pedal up; gone (unplugged); # is a comment\n"
            "  --late-ms N how long after a beat a chord still lands at once, 0 to 255 (default 90);\n"
            "              0 = it always waits for the next beat\n"
            "  --settle-ms N  time between a chord's first key and the moment it is known (default 0)\n"
            "print kinds (named files, 44100 Hz and 24 bits unless told otherwise):\n"
            "  loop        the loop, bar-exact, from the downbeat (--loops N, default 1)\n"
            "  live        what a live print puts on the audio output, pre-roll included\n"
            "  stems       one file per seat; they add up to the loop print\n"
            "  chop        the loop in N equal regions, opening on a struck chord\n"
            "  session     several takes in one file, each looping by itself\n"
            "  drum-shots  16 drum hits in equal slices of 2 s, longer by the tail if there is a room\n"
            "  perc-shots  the kit's hand percussion the same way, 8 hits: clap, shaker, tambourine, cowbell,\n"
            "              clave, high and low conga, conga slap\n"
            "  chord-shots the song's chords, held and as stabs, in equal slices of a bar, longer by whole\n"
            "              beats if there is echo, a room or ensemble (--space 0 --ensemble 0 for none).\n"
            "              Up to 4 chords make 8 slices, 5 to 8 make 16; 9 to 16 make 16 slices\n"
            "              and 17 to 32 make 32, all held, without the stabs\n"
            "  lead-notes  16 single notes of the lead in equal slices, going up, for 16 pads: the tonic, then\n"
            "              from the tonic above it two octaves of the song's scale\n"
            "  chord-notes a file per different chord with 8 single notes of the lead that fit it: the chord's\n"
            "              own, then what may be added, then its own again an octave up. With -o all in one\n"
            "              file. Both: held two beats, in slices as for chord-shots\n"
            "  effect-shots  the eight effect sounds of the lead's engine, in two files: six short ones in 8\n"
            "              slices of 2 s, and riser and fall in 4 slices of a bar; the slices left over are\n"
            "              silent. All in the key; slices grow by the tail as for the others\n"
            "  effect-bars  the second of those files alone\n"
            "              One-shots have every effect that is on; a sweep stands still in them\n"
            "  --effect NAME  with effect-shots: this one alone (names per engine in --list)\n"
            "  --separate  drum-shots, perc-shots, chord-shots, lead-notes, effect-shots and effect-bars: a file for every\n"
            "              sound, each as long as it sounds, in a new folder in --out-dir\n"
            "              (soul_90_Cmin_drum/01-kick_90_Cmin.wav); the set keeps its balance\n"
            "  --note N    with lead-notes --separate: this note alone, 12 to 108 (60 is C4)\n"
            "print options:\n"
            "  --out-dir D    folder for the named files (default: the current one). If it has a\n"
            "                 prints.txt, a line about each file is added there, as the application does\n"
            "  --bits B       16 or 24\n"
            "  --regions N    chop regions, 1 to 64 (default 16)\n"
            "  --takes N      takes in a session, 1 to 16 (default 8)\n"
            "  --clean        open from silence instead of the loop's own ring-over\n"
            "  --ring         let the last notes ring after the end instead of cutting there\n"
            "  --keep-tempo   exact tempo, even if bars then differ by a frame\n"
            "  --count-in     live: four clicks before the silence\n"
            "  --preroll-ms N, --preroll-bars N   live: the longer one counts (1000, 1)\n");
}

static int open_wav(wav_file *w, const char *path, unsigned rate, unsigned bits)
{
    if (wav_open(w, path, rate, bits, 0) == WAV_OK)
        return 0;
    fprintf(stderr, "sc_render: cannot open %s\n", path);
    return -1;
}

static int close_wav(wav_file *w, const char *path)
{
    if (wav_close(w) != 0) {
        fprintf(stderr, "sc_render: write failed: %s\n", path);
        return -1;
    }
    const double dbfs = w->peak > 0.0f ? 20.0 * log10((double)w->peak) : -INFINITY;
    printf("wrote %s: %lu frames, %.3f s, %u Hz, peak %.4f (%.2f dBFS)%s\n", path, w->frames,
           (double)w->frames / (double)w->rate, w->rate, (double)w->peak, dbfs,
           w->peak == 0.0f ? ", SILENT" : "");
    return 0;
}

/* ---- Drum kit audition: live notes on a drums seat, no sequencer -------------- */

#define KIT_SEAT  7u
#define KIT_IDS   12u    /* drum voice ids: kick .. crash, then low, mid, high, floor tom */
#define KIT_OPEN  4u
#define KIT_BPM   96.0
#define KIT_MAX   256

typedef struct kit_event { uint64_t frame; uint8_t type, id; uint16_t vel; } kit_event;

static int kit_add(kit_event *ev, int n, double at_s, unsigned rate, uint8_t type, unsigned id,
                   double vel)
{
    if (n < KIT_MAX) {
        ev[n].frame = (uint64_t)(at_s * rate + 0.5);
        ev[n].type = type;
        ev[n].id = (uint8_t)id;
        ev[n].vel = (uint16_t)(vel * 65535.0);
        ++n;
    }
    return n;
}

/* Each hit two seconds apart at normal velocity, then snare tiers (accent, normal,
 * ghost), then four bars of 16ths. Events are written in time order. */
static int kit_script(kit_event *ev, unsigned rate, uint64_t *frames)
{
    static const char *const rows[] = { /* id, then 16 steps: X accent, x normal, g ghost */
        "\x04..............x.", "\x03X.x.X.x.X.x.X...", "\x00X......x..x.....",
        "\x01....X..g.g..X..g"
    };
    int n = 0;
    double t = 0.1;
    for (unsigned id = 0; id < KIT_IDS; ++id, t += 2.0)
        n = kit_add(ev, n, t, rate, SC_CMD_NOTE_ON, id, 0.78);
    static const double tiers[3] = { 0.95, 0.78, 0.32 };
    for (int i = 0; i < 3; ++i, t += 0.6)
        n = kit_add(ev, n, t, rate, SC_CMD_NOTE_ON, 1u, tiers[i]);

    const double step = 60.0 / KIT_BPM / 4.0;
    for (int bar = 0; bar < 4; ++bar) {
        for (int s = 0; s < 16; ++s, t += step) {
            if (s == 0) /* the next closed hat closes the open one */
                n = kit_add(ev, n, t, rate, SC_CMD_NOTE_OFF, KIT_OPEN, 0.0);
            if (s == 0 && bar == 0)
                n = kit_add(ev, n, t, rate, SC_CMD_NOTE_ON, 7u, 0.78);
            if (bar == 3 && s >= 12) { /* tom fill */
                n = kit_add(ev, n, t, rate, SC_CMD_NOTE_ON, s < 13 ? 10u : s < 14 ? 9u : s < 15 ? 8u : 11u, 0.9);
                continue;
            }
            for (size_t r = 0; r < sizeof rows / sizeof rows[0]; ++r) {
                char c = rows[r][1 + s];
                if (c != '.')
                    n = kit_add(ev, n, t, rate, SC_CMD_NOTE_ON, (unsigned)rows[r][0],
                                c == 'X' ? 0.95 : c == 'x' ? 0.78 : 0.32);
            }
        }
    }
    *frames = (uint64_t)((t + 1.5) * rate);
    return n;
}

static void kit_song(sc_song *song)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        song->seats[i].enabled = 0;
    sc_seat_default(&song->seats[KIT_SEAT], SC_SEAT_DRUMS);
    song->seats[KIT_SEAT].level = 1.0f;
}

/* ---- Styles and progressions --------------------------------------------------- */

static int find_id(const char *id, int count, const char *(*id_of)(int))
{
    for (int i = 0; i < count; ++i)
        if (!strcmp(id, id_of(i)))
            return i;
    fprintf(stderr, "sc_render: unknown id '%s' (see --list)\n", id);
    return -1;
}

#define SESSION_MAX 16

static const char *engine_id(int engine) { return song_engine_ids[engine]; }

/* "STRING BAND" as "string-band"; empty when the engine does not have the id. */
static void voice_slug(uint8_t engine, int id, char *out, size_t cap)
{
    const char *name = sc_voice_name(engine, (uint8_t)id);
    size_t n = 0;
    for (; name && name[n] && n + 1 < cap; ++n)
        out[n] = name[n] == ' ' ? '-' : name[n] >= 'A' && name[n] <= 'Z' ? (char)(name[n] + 32) : name[n];
    out[n] = 0;
}

static void list_sounds(void)
{
    static const char *const family[SC_FAMILY_COUNT] = { "keys", "mallets", "plucked", "strings", "winds",
                                                         "bass", "leads" };
    for (int e = 0; e < SC_ENGINE_COUNT; ++e) {
        int count = 0;
        for (int i = 0; i < SC_VOICE_BANK_COUNT; ++i)
            count += sc_voice_name((uint8_t)e, (uint8_t)SC_VOICE_AT(i)) != NULL;
        printf("instruments on %s (%d):\n", engine_id(e), count);
        for (int f = 0; f <= SC_FAMILY_COUNT; ++f) { /* the kits last */
            printf("  %-8s", f < SC_FAMILY_COUNT ? family[f] : "drums");
            for (int id = SC_VOICE_BANK; id < 256; ++id) {
                char slug[32];
                const int of = sc_voice_family_of((uint8_t)id);
                voice_slug((uint8_t)e, id, slug, sizeof slug);
                if (slug[0] && (of < 0 ? SC_FAMILY_COUNT : of) == f)
                    printf(" %d=%s", id, slug);
            }
            printf("\n");
        }
    }
}

/* An effect sound by name, on any engine; 0: there is none. */
static uint8_t effect_id(const char *name)
{
    for (int id = SC_VOICE_FX; id < SC_VOICE_FX_END; ++id)
        for (int e = 0; e < SC_ENGINE_COUNT; ++e) {
            const char *n = sc_fx_name((uint8_t)e, (uint8_t)id);
            size_t k = 0;
            while (n && n[k] && name[k] == (char)(n[k] + 32))
                ++k;
            if (n && !n[k] && !name[k])
                return (uint8_t)id;
        }
    return 0;
}

static void list_effects(void)
{
    printf("effect sounds (--print effect-shots, --effect NAME):\n");
    for (int e = 0; e < SC_ENGINE_COUNT; ++e) {
        printf("  %-16s", engine_id(e));
        for (int id = SC_VOICE_FX; id < SC_VOICE_FX_END; ++id) {
            const char *n = sc_fx_name((uint8_t)e, (uint8_t)id);
            for (printf("%s", n ? " " : ""); n && *n; ++n)
                printf("%c", *n + 32);
        }
        printf("\n");
    }
}

static void list_stage(void)
{
    printf("places at width 1 (-1 left, 1 right; spread: how wide the seat itself is):\n");
    for (int r = 0; r < SC_SEAT_ROLE_COUNT; ++r) {
        sc_song s;
        sc_song_demo(&s);
        sc_seat_default(&s.seats[0], (uint8_t)r);
        sc_song_set_stage(&s);
        printf("  %-16s pan %.2f, spread %.2f\n", song_role_ids[r], s.seats[0].pan / 100.0,
               s.seats[0].spread / 100.0);
    }
}

/* The first seat of a role, playing or not. */
static int role_seat(const sc_song *s, uint8_t role)
{
    int i = 0;
    while (i < SC_MAX_SEATS - 1 && s->seats[i].role != role)
        ++i;
    return i;
}

static void list_ids(void)
{
    printf("engines:\n");
    for (int i = 0; i < SC_ENGINE_COUNT; ++i)
        printf("  %-16s %s\n", engine_id(i), sc_engine_label((uint8_t)i));
    list_sounds();
    list_effects();
    printf("tiers:");
    for (int i = 0; i < SC_TIER_COUNT; ++i)
        printf(" %s", sc_tier_id(sc_tier_at(i)));
    printf("\nstyles:\n");
    for (int i = 0; i < sc_style_count(); ++i) {
        sc_song s;
        sc_song_demo(&s);
        sc_song_apply_style(&s, i, 0, 1, false);
        printf("  %-16s %s", sc_style_id(i), sc_style_label(i));
        if (s.seats[SC_SEAT_LEAD].echo)
            printf(" (echo: chords %.2f, lead %.2f)", s.seats[SC_SEAT_CHORDS].echo / 100.0,
                   s.seats[SC_SEAT_LEAD].echo / 100.0);
        const sc_seat *section = &s.seats[SC_SEAT_SECTION], *chords = &s.seats[SC_SEAT_CHORDS];
        if (section->patch.ensemble || chords->patch.ensemble) /* most styles start without a section */
            printf(" (ensemble: section%s %.2f, fm chords %.2f)", section->enabled ? "" : " if seated",
                   section->patch.ensemble / 100.0, chords->patch.ensemble / 100.0);
        if (sc_song_tone_home(&s)) {
            printf(" (tone %.2f:", sc_song_tone_home(&s) / 100.0);
            for (int p = 0; p < SC_MAX_SEATS; ++p)
                if (s.seats[p].tone && role_seat(&s, s.seats[p].role) == p)
                    printf(" %s %.2f%s", song_role_ids[s.seats[p].role], s.seats[p].tone / 100.0,
                           s.seats[p].sweep ? " sweeping" : "");
            printf(")");
        }
        if (sc_song_space_home(&s)) {
            printf(" (space %.2f, room:", sc_song_space_home(&s) / 100.0);
            for (int p = 0; p < SC_MAX_SEATS; ++p)
                if (s.seats[p].room && role_seat(&s, s.seats[p].role) == p)
                    printf(" %s %.2f", song_role_ids[s.seats[p].role], s.seats[p].room / 100.0);
            printf(")");
        }
        printf(" (width %.2f; feels:", s.width / 100.0);
        for (int k = 0; k < sc_style_feel_count(i); ++k) {
            int bpm[3], newer[3];
            sc_style_feel_tempo(i, k, false, bpm);
            sc_style_feel_tempo(i, k, true, newer);
            printf("%s %d%s%s %s %d-%d", k ? "," : "", k, sc_style_feel_has_next(i, k) ? "+" : "",
                   k && k == sc_style_default_feel(i, true) ? "*" : "", /* where --drums-next starts */
                   sc_style_feel_name(i, k, false), bpm[0], bpm[2]);
            if (k && sc_style_has_plain_drummer(i, k) && !sc_style_has_plain_drummer(i, 0))
                printf(" (plain drummer)");
            if (newer[0] != bpm[0] || newer[2] != bpm[2])
                printf(" (+ %d-%d)", newer[0], newer[2]);
        }
        printf(")%s\n", sc_style_has_plain_drummer(i, 0) ? " (plain drummer)" : "");
    }
    list_stage();
    printf("progressions:\n");
    for (int i = 0; i < sc_progression_count(); ++i)
        printf("  %s\n", sc_progression_id(i));
}

static int list_progs(const char *id)
{
    const int style = find_id(id, sc_style_count(), sc_style_id);
    if (style < 0)
        return 2;
    printf("%s, %d progressions:\n", sc_style_label(style), sc_style_prog_count(style));
    for (int i = 0; i < sc_style_prog_count(style); ++i) {
        const int prog = sc_style_prog_at(style, i);
        sc_style_prog p;
        sc_song s;
        sc_song_demo(&s);
        if (!sc_style_prog_info(prog, &p) || !sc_song_apply_style_prog(&s, prog, true))
            return 1;
        const sc_chord home = { { 0, 0, 0, 0 }, 0, -1, 4, 0, 16 };
        char symbol[SC_SYMBOL_MAX];
        sc_chord_symbol(&home, p.key_root, SC_MODE_MAJOR, SC_SYMBOL_FULL, symbol, NULL);
        printf("%c %s\n    %s; %s %s, %d BPM, %d bar%s, feels", p.start ? '*' : ' ', p.id, p.name, symbol,
               song_mode_ids[p.key_mode], p.tempo_bpm, p.bars, p.bars == 1 ? "" : "s");
        for (int k = 0; k < p.feel_count; ++k)
            printf("%s %d %s", k ? "," : "", p.feels[k], sc_style_feel_name(style, p.feels[k], false));
        printf("\n   ");
        for (int k = 0; k < s.chord_count; ++k) {
            sc_chord_symbol(&s.chords[k], s.key_root, s.key_mode, SC_SYMBOL_FULL, symbol, NULL);
            printf(" %s%s", s.chords[k].push ? "<" : "", symbol);
            if (s.chords[k].length_16ths != 16)
                printf("(%d)", s.chords[k].length_16ths);
        }
        printf("\n    %s\n", style_prog_note(prog));
    }
    printf("chords last a bar, or as many 16ths as it says in brackets; < comes early\n");
    return 0;
}

/* ---- Sounds ---------------------------------------------------------------------- */

typedef struct seat_voice { int role, seat; const char *sound; } seat_voice; /* role or seat, -1 */

/* "lead=saw-lead", "4=36". */
static bool parse_voice(const char *arg, seat_voice *v)
{
    const char *eq = strchr(arg, '=');
    v->role = v->seat = -1;
    if (!eq || !eq[1])
        return false;
    v->sound = eq + 1;
    const size_t n = (size_t)(eq - arg);
    for (int r = 0; r < SC_SEAT_ROLE_COUNT; ++r)
        if (strlen(song_role_ids[r]) == n && !strncmp(arg, song_role_ids[r], n))
            v->role = r;
    if (n == 1 && arg[0] >= '0' && arg[0] < '0' + SC_MAX_SEATS)
        v->seat = arg[0] - '0';
    return v->role >= 0 || v->seat >= 0;
}

/* The sc_patch.voice value of a number, or of a name on this engine written "string-band". */
static int voice_id(uint8_t engine, const char *sound)
{
    char *end;
    if (!strcmp(sound, "own"))
        return 0;
    const long number = strtol(sound, &end, 10);
    if (*end == 0)
        return number >= 0 && number <= 255 ? (int)number : -1;
    for (int id = SC_VOICE_BANK; id < 256; ++id) {
        char slug[32];
        voice_slug(engine, id, slug, sizeof slug);
        if (slug[0] && !strcmp(sound, slug))
            return id;
    }
    return -1;
}

static bool set_voice(sc_song *song, int seat, const seat_voice *v, bool keep_shape)
{
    sc_seat *s = &song->seats[seat];
    const float shape = s->patch.macros[SC_MACRO_SHAPE];
    const int id = voice_id(s->patch.engine, v->sound);
    if (id < 0 || !sc_seat_set_voice(s, (uint8_t)id)) {
        fprintf(stderr, "sc_render: the %s seat cannot play '%s' on this engine (see --list)\n",
                song_role_ids[s->role], v->sound);
        return false;
    }
    if (keep_shape && s->role == SC_SEAT_CHORDS)
        s->patch.macros[SC_MACRO_SHAPE] = shape; /* the style's comp pattern asks for it */
    return true;
}

/* The seat with this role, one that plays before one that does not, or -1. */
static int player_seat(const sc_song *song, uint8_t role)
{
    int seat = sc_song_find_seat(song, role);
    for (int i = 0; i < SC_MAX_SEATS && seat < 0; ++i)
        if (song->seats[i].role == role)
            seat = i;
    return seat;
}

/* Finds the seat, or brings its player in, and gives it the sound. */
static bool seat_sound(sc_song *song, const seat_voice *v, int style, int tier)
{
    const int seat = v->seat >= 0 ? v->seat : player_seat(song, (uint8_t)v->role);
    if (seat < 0)
        return false;
    sc_seat *s = &song->seats[seat];
    if (!s->enabled && s->role == SC_SEAT_SECTION && style >= 0)
        (void)sc_song_seat_player(song, seat, s->role, style, tier);
    s->enabled = 1;
    s->print = 1;
    if (s->level <= 0.0f)
        s->level = 0.2f;
    return set_voice(song, seat, v, style >= 0);
}

/* ---- Performance moves ------------------------------------------------------------ */

#define LIVE_MAX 64

typedef struct live_move { uint64_t frame; sc_cmd cmd; } live_move;

/* "prog:ID" or "prog:ID:keep": the song with other chords, posted while it plays. */
static bool parse_new_chords(const char **s, const sc_song *song, live_move *m)
{
    static sc_song posted[LIVE_MAX]; /* the engine reads them when they are due */
    static int count;
    char id[64];
    const size_t n = strcspn(*s, ":@,"), skip = strncmp(*s + n, ":keep", 5) ? n : n + 5;
    if (n >= sizeof id || count == LIVE_MAX || (*s)[skip] != '@')
        return false;
    memcpy(id, *s, n);
    id[n] = 0;
    sc_song *next = &posted[count++];
    *next = *song;
    int prog = 0;
    while (prog < sc_progression_count() && strcmp(id, sc_progression_id(prog)))
        ++prog;
    if (!sc_song_apply_progression(next, prog) &&
        !sc_song_apply_style_prog(next, sc_style_prog_find(id), false))
        return false;
    m->cmd.type = SC_CMD_SONG;
    m->cmd.from_top = skip == n;
    m->cmd.u.song = next;
    *s += skip + 1;
    return true;
}

/* The next field of `*s` up to one of `stop`, copied to `out`; returns the character after it. */
static char field(const char **s, const char *stop, char out[16])
{
    size_t n = strcspn(*s, stop), k = n < 15 ? n : 15;
    memcpy(out, *s, k);
    out[k] = 0;
    *s += n;
    const char c = **s;
    if (c)
        ++*s;
    return c;
}

static int pick(const char *id, const char *const *ids, int count)
{
    for (int i = 0; i < count; ++i)
        if (!strcmp(id, ids[i]))
            return i;
    return -1;
}

/* One move of the list. Frames follow the engine's own formula: loops of whole frames, ticks
 * within a loop rounded once. */
static bool parse_move(const char **s, const sc_song *song, unsigned rate, live_move *m)
{
    static const char *const kinds[] = { "mute", "unmute", "fill", "reset", "prog" };
    static const char *const quants[] = { "now", "16th", "beat", "bar" };
    static const char *const lengths[] = { "bar", "beat", "onebar" };
    char f[16];
    char c = field(s, ":@,", f);
    const int kind = pick(f, kinds, 5);
    memset(m, 0, sizeof *m);
    if (kind < 0)
        return false;
    if (kind < 2) {
        if (c != ':')
            return false;
        c = field(s, ":@,", f);
        const int role = pick(f, song_role_ids, SC_SEAT_ROLE_COUNT);
        const int seat = role >= 0 ? sc_song_find_seat(song, (uint8_t)role)
                         : f[0] >= '0' && f[0] < '0' + SC_MAX_SEATS && !f[1] ? f[0] - '0' : -1;
        int q = 0;
        if (c == ':') {
            c = field(s, ":@,", f);
            q = pick(f, quants, 4);
        }
        if (seat < 0 || q < 0)
            return false;
        m->cmd.type = SC_CMD_SEAT_MUTE;
        m->cmd.u.mute.seat = (uint8_t)seat;
        m->cmd.u.mute.on = kind == 0;
        m->cmd.u.mute.quantize = (uint8_t)q;
    } else if (kind == 2) {
        int length = 0, energy = 1;
        if (c == ':') {
            c = field(s, ":@,", f);
            length = pick(f, lengths, 3);
        }
        if (c == ':') {
            c = field(s, ":@,", f);
            energy = f[0] >= '0' && f[0] < '0' + SC_FILL_ENERGIES && !f[1] ? f[0] - '0' : -1;
        }
        if (length < 0 || energy < 0)
            return false;
        m->cmd.type = SC_CMD_FILL;
        m->cmd.u.fill.length = (uint8_t)length;
        m->cmd.u.fill.energy = (uint8_t)energy;
    } else if (kind == 4) {
        if (c != ':' || !parse_new_chords(s, song, m))
            return false;
        c = '@';
    } else {
        m->cmd.type = SC_CMD_LIVE_RESET;
    }
    if (c != '@')
        return false;

    c = field(s, ",", f);
    unsigned bar = 0, beat = 0, step = 0;
    char extra;
    if (sscanf(f, "%u.%u.%u%c", &bar, &beat, &step, &extra) != 3 || bar < 1 || bar > 9999 ||
        beat < 1 || beat > 4 || step < 1 || step > 4)
        return false;
    sc_print p;
    sc_print_plan plan;
    sc_print_default(&p);
    p.keep_tempo = 1;
    if (!sc_print_plan_make(song, &p, rate, &plan))
        return false;
    const uint64_t at = (bar - 1u) * 16u + (beat - 1u) * 4u + step - 1u;
    const double ticks = (double)(at % plan.loop_16ths) * SC_TICKS_PER_16;
    m->frame = at / plan.loop_16ths * plan.loop_frames +
               (uint64_t)(ticks * (60.0 * (double)rate) / ((double)plan.tempo_bpm * SC_PPQ) + 0.5);
    return c == 0 || **s != 0;
}

/* Fills `out` in time order. Returns the count, or -1 for a list that cannot be read. */
static int parse_live(const char *list, const sc_song *song, unsigned rate, live_move out[LIVE_MAX])
{
    int n = 0;
    while (*list) {
        live_move m;
        const char *start = list;
        if (n == LIVE_MAX || !parse_move(&list, song, rate, &m)) {
            fprintf(stderr, "sc_render: cannot use this move (see --help): %s\n", start);
            return -1;
        }
        int i = n++;
        for (; i > 0 && out[i - 1].frame > m.frame; --i)
            out[i] = out[i - 1];
        out[i] = m;
    }
    return n;
}

/* ---- Prints --------------------------------------------------------------------- */

static const char *print_id(int k)
{
    static const char *const id[PRINT_KINDS] = { "loop", "live", "stems", "chop", "session",
                                                 "drum-shots", "chord-shots", "lead-notes", "chord-notes",
                                                 "effect-shots", "effect-bars", "perc-shots" };
    return id[k];
}

/* The seat played notes go to, as the app has it: the lead, or a free one that gets a lead who only plays
 * what is played for him. */
static uint8_t notes_seat(const sc_song *song)
{
    int i = sc_song_melody_seat(song);
    for (int k = SC_MAX_SEATS - 1; i < 0 && k >= 0; --k)
        if (!song->seats[k].enabled)
            i = k;
    return (uint8_t)(i < 0 ? SC_SEAT_CHORDS : i);
}

static void notes_player(sc_song *song, int engine)
{
    sc_seat *s = &song->seats[notes_seat(song)];
    if (!s->enabled) {
        sc_seat_default(s, SC_SEAT_LEAD);
        s->print = 0;
        if (engine >= 0)
            s->patch.engine = (uint8_t)engine;
    }
    if (s->level <= 0.0f)
        s->level = 0.3f; /* as in the app */
}

typedef struct render_job {
    int         on;       /* 0: no print asked for */
    print_job   job;
    long        takes, take;
    unsigned    rate, bits;
    const char *path;     /* NULL: a made-up name in dir */
    const char *dir;
    note_script *notes;   /* NULL: nobody plays */
    note_timing timing;
} render_job;

/* The files of a print, one after the other: a new one is begun when the last is full. */
typedef struct render_files {
    const render_job *r;
    const print_job  *job;
    const sc_song    *song;
    const char       *stem;
    uint32_t          file, of; /* the one that is open, or was last; and how many the print has */
    uint32_t          begun;
    print_folders     folders; /* n 0: none, the files are in dir itself */
    int               open, failed;
    const char       *path;       /* of the one being written: r->path, or made */
    char              made[1024];
    wav_file          w;
} render_files;

static int file_path(render_files *f, uint32_t file)
{
    const render_job *r = f->r;
    f->path = r->path;
    if (!r->path) {
        char base[SC_PRINT_NAME_MAX];
        print_job job = *f->job;
        job.file = file;
        print_job_name(base, &job, f->song, r->rate, f->stem);
        const char *const folder = f->folders.n ? f->folders.name[file / PRINT_FOLDER_FILES] : "";
        const int n = snprintf(f->made, sizeof f->made, "%s/%s%s%s%s.wav", r->dir, folder, *folder ? "/" : "", base,
                               job.kind == PRINT_LIVE ? "-live" : "");
        f->path = f->made;
        if (n < 0 || (size_t)n >= sizeof f->made) {
            fprintf(stderr, "sc_render: this folder's path is too long: %s\n", r->dir);
            return -1;
        }
    }
    return 0;
}

static int file_open(render_files *f)
{
    f->open = file_path(f, f->file) == 0 && open_wav(&f->w, f->path, f->r->rate, f->r->bits) == 0;
    f->begun += (uint32_t)f->open;
    return f->open ? 0 : -1;
}

static int file_close(render_files *f)
{
    const int open = f->open;
    f->open = 0;
    return open ? close_wav(&f->w, f->path) : 0;
}

/* Closes the last file. Then each gets its line in the notes, or each folder; or, when a print of several
 * files was not finished, all of them are removed: half a set is of no use, and the application keeps none
 * either. */
static int files_end(render_files *f)
{
    const render_job *r = f->r;
    const int bad = file_close(f) != 0 || f->failed;
    if (r->path || f->job->kind == PRINT_LIVE || (bad && f->of < 2u && !f->folders.n))
        return bad ? -1 : 0;
    for (uint32_t i = 0; i < f->begun && file_path(f, i) == 0; ++i) {
        char line[PRINT_NOTE_MAX], folder[PRINT_FOLDER_MAX + 1];
        print_job job = *f->job;
        if (bad) {
            (void)remove(f->path);
            continue;
        }
        if (f->folders.n && (i + 1u) % PRINT_FOLDER_FILES != 0 && i + 1u < f->begun)
            continue; /* a folder has one line, for its last file */
        job.file = i;
        if (f->folders.n)
            snprintf(folder, sizeof folder, "%s/", f->folders.name[i / PRINT_FOLDER_FILES]);
        print_job_note(line, sizeof line, &job, f->song, r->rate, f->stem,
                       f->folders.n ? folder : strrchr(f->path, '/') + 1);
        if (!print_note_add(r->dir, line, false)) /* where the application keeps notes, so do we */
            fprintf(stderr, "sc_render: no line written to %s/%s\n", r->dir, PRINT_NOTES);
    }
    if (bad && f->folders.n)
        print_folders_remove(&f->folders, r->dir);
    if (bad)
        fprintf(stderr, "sc_render: the set is not complete, so its files were removed\n");
    return bad ? -1 : 0;
}

static bool files_begin(void *files, uint32_t file, uint32_t of)
{
    render_files *f = files;
    f->failed = f->failed || file_close(f) != 0;
    f->file = file;
    f->of = of;
    f->failed = f->failed || file_open(f) != 0;
    return !f->failed;
}

static bool files_put(void *files, const float *x, uint32_t frames)
{
    render_files *f = files;
    return !frames || wav_put(&f->w, x, frames);
}

/* Posts what is due before frame `end`, stamped: the engine starts it on its own frame. */
static int post_notes(sc_engine *e, const note_script *notes, int next, uint64_t end)
{
    while (notes && next < notes->count && notes->cmd[next].frame < end && sc_engine_post(e, &notes->cmd[next]))
        ++next;
    return next;
}

/* A live print as it comes out of an audio device, and half a second of the silence after it, as
 * a recording would have. */
static void render_live(sc_engine *e, const print_job *j, const sc_song *song,
                        const sc_print_plan *plan, const note_script *notes, wav_file *w)
{
    int next = 0;
    float buf[2u * BLOCK];
    sc_cmd c;
    sc_stats st;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_SONG;
    c.u.song = song;
    sc_engine_post(e, &c);
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_PRINT;
    c.u.print = j->p;
    sc_engine_post(e, &c);
    const uint64_t total = plan->preroll_frames + plan->frames + w->rate / 2u;
    uint64_t done = 0;
    memset(&st, 0, sizeof st);
    while (done < total || st.prints_done == 0) {
        const uint32_t n = done < total && total - done < BLOCK ? (uint32_t)(total - done) : BLOCK;
        next = post_notes(e, notes, next, done + n);
        sc_engine_render(e, buf, n);
        sc_engine_stats(e, &st);
        if (!wav_put(w, buf, n))
            break;
        done += n;
    }
}

static int run_print(const render_job *r, const sc_song *song)
{
    const sc_config cfg = { r->rate, BLOCK };
    const size_t need = sc_engine_size(&cfg);
    void *mem = malloc(need);
    sc_engine *e = mem ? sc_engine_init(mem, need, &cfg) : NULL;
    print_job job = r->job;
    sc_print_plan plan;
    sc_shots_plan shots;
    uint8_t shot = 0;
    if (!e || !sc_print_plan_make(song, &job.p, r->rate, &plan)) {
        fprintf(stderr, "sc_render: engine init failed\n");
        free(mem);
        return 1;
    }
    job.takes = (uint32_t)r->takes;
    job.take = (uint32_t)r->take;
    if (job.apart) {
        printf("sounds: %u, a file each\n", (unsigned)print_job_files(&job, song, r->rate));
    } else if (print_job_shots(job.kind, &shot)) {
        for (uint32_t set = 0; set < (job.kind == PRINT_EFFECTS && !job.effect ? 2u : 1u); ++set) {
            job.file = set; /* the effects are two files, with slices of their own */
            (void)print_job_shots_plan(&job, song, r->rate, &shots);
            printf("%u slices of %llu frames, %u hits", (unsigned)shots.slices,
                   (unsigned long long)shots.slice_frames, (unsigned)shots.hits);
            if (shots.files > 1)
                printf(", %u slices for each of %u chords", (unsigned)(shots.slices / shots.files), (unsigned)shots.files);
            printf("\n");
        }
        job.file = 0;
    } else {
        printf("tempo %.5f, loop %llu frames%s", (double)plan.tempo_bpm,
               (unsigned long long)plan.loop_frames, plan.tempo_exact ? ", beat-exact" : "");
        if (plan.region_frames)
            printf(", %u regions of %llu frames%s%s", (unsigned)job.p.regions,
                   (unsigned long long)plan.region_frames, plan.regions_equal ? "" : " (uneven)",
                   plan.regions_on_beat ? "" : ", not on beats");
        if (job.kind == PRINT_LIVE)
            printf(", downbeat at %llu", (unsigned long long)plan.preroll_frames);
        printf("\n");
    }

    int status = 0;
    for (int seat = 0; seat < SC_MAX_SEATS && status == 0; ++seat) {
        char label[8];
        const char *stem = NULL;
        if (job.kind == PRINT_STEMS) {
            if (!((plan.seats >> seat) & 1u))
                continue;
            job.p.stem = (uint8_t)(1u << seat);
            sc_print_seat_name(label, song, seat);
            stem = label;
        } else if (seat > 0) {
            break;
        }
        render_files f;
        memset(&f, 0, sizeof f);
        f.r = r;
        f.job = &job;
        f.song = song;
        f.stem = stem;
        if (job.apart && !print_folders_make(&f.folders, r->dir, &job, song, r->rate)) {
            fprintf(stderr, "sc_render: %s\n", print_job_files(&job, song, r->rate) ? "cannot make a folder there" : "nothing to print");
            status = 1;
            break;
        }
        if (job.kind == PRINT_LIVE || r->path) { /* one file whatever the print is */
            if (file_open(&f) != 0) {
                status = 1;
                break;
            }
        }
        if (job.kind == PRINT_LIVE) {
            sc_song take = *song;
            sc_song_set_take(&take, job.take);
            if (r->notes) {
                note_timing t = r->timing;
                t.zero = (int64_t)plan.preroll_frames;
                note_script_time(r->notes, &t, &take, notes_seat(&take));
            }
            render_live(e, &job, &take, &plan, r->notes, &f.w);
        } else {
            print_job_render(&job, e, song, r->rate, r->path ? NULL : files_begin, files_put, &f);
        }
        if (!f.begun && !f.failed) /* nothing came: an empty file says so, as ever */
            f.failed = file_open(&f) != 0;
        if (files_end(&f) != 0)
            status = 1;
    }
    free(mem);
    return status;
}

/* 0 to 1, for an effect. */
static bool parse_share(const char *arg, const char *what, double *out)
{
    char *end;
    *out = strtod(arg, &end);
    if (end != arg && !*end && *out >= 0.0 && *out <= 1.0)
        return true;
    fprintf(stderr, "sc_render: %s must be 0 to 1\n", what);
    return false;
}

/* A whole number from 0 to `most`. */
static bool parse_whole(const char *arg, const char *what, long most, const char *unit, long *out)
{
    char *end;
    *out = strtol(arg, &end, 10);
    if (end != arg && !*end && *out >= 0 && *out <= most)
        return true;
    fprintf(stderr, "sc_render: %s must be 0 to %ld%s\n", what, most, unit);
    return false;
}

/* The song in a file, with what there is to say about it on the way. */
static bool load_song(const char *path, song_doc *doc)
{
    song_report rep;
    const song_result res = song_load(path, doc, &rep);
    if (res == SONG_CANNOT_OPEN) {
        fprintf(stderr, "sc_render: cannot read %s\n", path);
    } else if (res != SONG_OK) {
        fprintf(stderr, "sc_render: %s", path);
        if (rep.error.line)
            fprintf(stderr, ", line %d", rep.error.line);
        fprintf(stderr, ": %s\n", rep.error.text);
    }
    for (int i = 0; i < rep.warnings && i < SONG_WARNINGS_MAX; ++i)
        fprintf(stderr, "sc_render: %s, line %d: %s\n", path, rep.warning[i].line, rep.warning[i].text);
    if (rep.warnings > SONG_WARNINGS_MAX)
        fprintf(stderr, "sc_render: and %d more\n", rep.warnings - SONG_WARNINGS_MAX);
    return res == SONG_OK;
}

static bool save_song(const char *path, const song_doc *doc, bool replace)
{
    const song_result res = song_save(path, doc, replace);
    if (res == SONG_OK)
        printf("saved %s\n", path);
    else
        fprintf(stderr, "sc_render: %s %s\n", res == SONG_EXISTS ? "there is a file already (--replace writes over it):"
                                             : res == SONG_CANNOT_OPEN ? "cannot write" : "could not save", path);
    return res == SONG_OK;
}

static uint8_t percent(double share) { return (uint8_t)(share * 100.0 + 0.5); }

int main(int argc, char **argv)
{
    long bars = 0, loops = 0, richness = -1, comp = -1, arp_rate = -1, session = 0, take = 0, feel = -1, sweep = -1;
    long tape = -1, vinyl = -1, hardware = -1; /* -1: as the song has it */
    int kit_only = 0, drums = 0, plain = 0, next = 0, own_fills = 0, sounds = 0, voices = 0, style = -1, prog = -1, tier = -1, engine = -1;
    double bpm = 0.0, echo = -1.0, ensemble = -1.0, width = -1.0;
    double tone = -1.0, room = -1.0, song_tone = -1.0, space = -1.0, pump = -1.0;
    unsigned rate = 0;
    long late_ms = SC_LATE_MS, settle_ms = 0;
    const char *path = NULL, *live_list = NULL, *notes_path = NULL, *song_path = NULL, *save_path = NULL, *own_id = NULL;
    bool replace = false, take_given = false;
    seat_voice voice[SC_MAX_SEATS];
    render_job job;
    long regions = 16;
    memset(&job, 0, sizeof job);
    job.takes = 8;
    job.dir = ".";
    sc_print_default(&job.job.p);

    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--bars") && i + 1 < argc) {
            bars = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--loops") && i + 1 < argc) {
            loops = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--session") && i + 1 < argc) {
            session = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--take") && i + 1 < argc) {
            take = strtol(argv[++i], NULL, 10);
            take_given = true;
        } else if (!strcmp(argv[i], "--song") && i + 1 < argc) {
            song_path = argv[++i];
        } else if (!strcmp(argv[i], "--save-song") && i + 1 < argc) {
            save_path = argv[++i];
        } else if (!strcmp(argv[i], "--replace")) {
            replace = true;
        } else if (!strcmp(argv[i], "--print") && i + 1 < argc) {
            const int kind = find_id(argv[++i], PRINT_KINDS, print_id);
            if (kind < 0) return 2;
            job.on = 1;
            job.job.kind = (print_kind)kind;
        } else if (!strcmp(argv[i], "--effect") && i + 1 < argc) {
            job.job.effect = effect_id(argv[++i]);
            if (!job.job.effect) {
                fprintf(stderr, "sc_render: unknown effect '%s' (see --list)\n", argv[i]);
                return 2;
            }
        } else if (!strcmp(argv[i], "--separate")) {
            job.job.apart = 1;
        } else if (!strcmp(argv[i], "--note") && i + 1 < argc) {
            long note;
            if (!parse_whole(argv[++i], "note", 108, "", &note)) return 2;
            if (note < 12) {
                fprintf(stderr, "sc_render: note must be 12 to 108\n");
                return 2;
            }
            job.job.note = (uint8_t)note;
        } else if (!strcmp(argv[i], "--out-dir") && i + 1 < argc) {
            job.dir = argv[++i];
        } else if (!strcmp(argv[i], "--bits") && i + 1 < argc) {
            job.bits = (unsigned)strtoul(argv[++i], NULL, 10);
            if (job.bits != 16u && job.bits != 24u) {
                fprintf(stderr, "sc_render: bits must be 16 or 24\n");
                return 2;
            }
        } else if (!strcmp(argv[i], "--regions") && i + 1 < argc) {
            regions = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--takes") && i + 1 < argc) {
            job.takes = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--clean")) {
            job.job.p.start = SC_PRINT_START_CLEAN;
        } else if (!strcmp(argv[i], "--ring")) {
            job.job.p.end = SC_PRINT_END_RING;
        } else if (!strcmp(argv[i], "--keep-tempo")) {
            job.job.p.keep_tempo = 1;
        } else if (!strcmp(argv[i], "--count-in")) {
            job.job.p.count_in = 1;
        } else if (!strcmp(argv[i], "--preroll-ms") && i + 1 < argc) {
            job.job.p.preroll_ms = (uint16_t)strtoul(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--preroll-bars") && i + 1 < argc) {
            job.job.p.preroll_bars = (uint8_t)strtoul(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--live") && i + 1 < argc) {
            live_list = argv[++i];
        } else if (!strcmp(argv[i], "--notes") && i + 1 < argc) {
            notes_path = argv[++i];
        } else if (!strcmp(argv[i], "--late-ms") && i + 1 < argc) {
            if (!parse_whole(argv[++i], "--late-ms", 255, " ms", &late_ms))
                return 2;
        } else if (!strcmp(argv[i], "--settle-ms") && i + 1 < argc) {
            if (!parse_whole(argv[++i], "--settle-ms", 1000, " ms", &settle_ms))
                return 2;
        } else if (!strcmp(argv[i], "--kit")) {
            kit_only = 1;
        } else if (!strcmp(argv[i], "--drums")) {
            drums = 1;
        } else if (!strcmp(argv[i], "--plain-drums")) {
            drums = plain = 1;
        } else if (!strcmp(argv[i], "--sounds")) {
            sounds = 1;
        } else if (!strcmp(argv[i], "--voice") && i + 1 < argc) {
            if (voices == SC_MAX_SEATS || !parse_voice(argv[++i], &voice[voices++])) {
                fprintf(stderr, "sc_render: --voice takes SEAT=SOUND (see --help)\n");
                return 2;
            }
        } else if (!strcmp(argv[i], "--list")) {
            list_ids();
            return 0;
        } else if (!strcmp(argv[i], "--list-progs") && i + 1 < argc) {
            return list_progs(argv[++i]);
        } else if (!strcmp(argv[i], "--style-prog") && i + 1 < argc) {
            own_id = argv[++i];
        } else if (!strcmp(argv[i], "--style") && i + 1 < argc) {
            style = find_id(argv[++i], sc_style_count(), sc_style_id);
            if (style < 0) return 2;
        } else if (!strcmp(argv[i], "--prog") && i + 1 < argc) {
            prog = find_id(argv[++i], sc_progression_count(), sc_progression_id);
            if (prog < 0) return 2;
        } else if (!strcmp(argv[i], "--engine") && i + 1 < argc) {
            engine = find_id(argv[++i], SC_ENGINE_COUNT, engine_id);
            if (engine < 0) return 2;
        } else if (!strcmp(argv[i], "--tier") && i + 1 < argc) {
            const char *t = argv[++i];
            tier = SC_TIER_COUNT - 1;
            while (tier >= 0 && strcmp(t, sc_tier_id(tier)))
                --tier;
            if (tier < 0) {
                fprintf(stderr, "sc_render: tier must be bare, sparse, groove or full\n");
                return 2;
            }
        } else if (!strcmp(argv[i], "--drums-next")) {
            next = 1;
        } else if (!strcmp(argv[i], "--style-fills")) {
            own_fills = 1;
        } else if (!strcmp(argv[i], "--feel") && i + 1 < argc) {
            char *end;
            feel = strtol(argv[++i], &end, 10);
            if (end == argv[i] || *end || feel < 0) {
                fprintf(stderr, "sc_render: feel must be 0 or more\n");
                return 2;
            }
        } else if (!strcmp(argv[i], "--bpm") && i + 1 < argc) {
            bpm = strtod(argv[++i], NULL);
            if (!(bpm >= 20.0 && bpm <= 400.0)) {
                fprintf(stderr, "sc_render: tempo must be 20 to 400\n");
                return 2;
            }
        } else if (!strcmp(argv[i], "--echo") && i + 1 < argc) {
            if (!parse_share(argv[++i], "echo", &echo)) return 2;
        } else if (!strcmp(argv[i], "--ensemble") && i + 1 < argc) {
            if (!parse_share(argv[++i], "ensemble", &ensemble)) return 2;
        } else if (!strcmp(argv[i], "--width") && i + 1 < argc) {
            if (!parse_share(argv[++i], "width", &width)) return 2;
        } else if (!strcmp(argv[i], "--tone") && i + 1 < argc) {
            if (!parse_share(argv[++i], "tone", &tone)) return 2;
        } else if (!strcmp(argv[i], "--room") && i + 1 < argc) {
            if (!parse_share(argv[++i], "room", &room)) return 2;
        } else if (!strcmp(argv[i], "--song-tone") && i + 1 < argc) {
            if (!parse_share(argv[++i], "song-tone", &song_tone)) return 2;
        } else if (!strcmp(argv[i], "--space") && i + 1 < argc) {
            if (!parse_share(argv[++i], "space", &space)) return 2;
        } else if (!strcmp(argv[i], "--pump") && i + 1 < argc) {
            if (!parse_share(argv[++i], "pump", &pump)) return 2;
        } else if (!strcmp(argv[i], "--sweep") && i + 1 < argc) {
            if (!parse_whole(argv[++i], "sweep", SC_MAX_LOOP_BARS, " bars", &sweep)) return 2;
        } else if (!strcmp(argv[i], "--tape") && i + 1 < argc) {
            if (!parse_whole(argv[++i], "tape", 100, "", &tape)) return 2;
        } else if (!strcmp(argv[i], "--vinyl") && i + 1 < argc) {
            if (!parse_whole(argv[++i], "vinyl", 100, "", &vinyl)) return 2;
        } else if (!strcmp(argv[i], "--hardware") && i + 1 < argc) {
            if (!parse_whole(argv[++i], "hardware", 1, "", &hardware)) return 2;
        } else if (!strcmp(argv[i], "--comp") && i + 1 < argc) {
            comp = strtol(argv[++i], NULL, 10);
            if (comp < 0 || comp > 255) {
                fprintf(stderr, "sc_render: pattern must be 0 to 255\n");
                return 2;
            }
        } else if (!strcmp(argv[i], "--arp-rate") && i + 1 < argc) {
            arp_rate = strtol(argv[++i], NULL, 10);
            if (arp_rate && (arp_rate < SC_ARP_RATE_MIN || arp_rate > SC_ARP_RATE_MAX)) {
                fprintf(stderr, "sc_render: arp-rate must be 0, or %d to %d\n", SC_ARP_RATE_MIN, SC_ARP_RATE_MAX);
                return 2;
            }
        } else if (!strcmp(argv[i], "--richness") && i + 1 < argc) {
            richness = strtol(argv[++i], NULL, 10);
            if (richness < 0 || richness >= SC_RICHNESS_LEVELS) {
                fprintf(stderr, "sc_render: richness must be 0 to 4\n");
                return 2;
            }
        } else if (!strcmp(argv[i], "--rate") && i + 1 < argc) {
            rate = (unsigned)strtoul(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "-o") && i + 1 < argc) {
            path = argv[++i];
        } else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
            usage();
            return 0;
        } else {
            usage();
            return 2;
        }
    }
    if (rate == 0) /* a print goes to a sampler, and those run at 44.1 kHz */
        rate = job.on ? 44100u : 48000u;
    if (job.bits == 0)
        job.bits = job.on ? 24u : 16u;
    if (rate != 48000u && rate != 44100u && rate != 32000u) {
        fprintf(stderr, "sc_render: rate must be 48000, 44100 or 32000\n");
        return 2;
    }
    if (bars < 0 || loops < 0 || (bars > 0 && loops > 0) ||
        (kit_only && (bars > 0 || loops > 0))) {
        fprintf(stderr, "sc_render: give only one of --bars, --loops and --kit\n");
        return 2;
    }
    if (song_path && (style >= 0 || tier >= 0 || feel >= 0 || next || own_fills || sounds || kit_only)) {
        fprintf(stderr, "sc_render: --song brings its own band: no --style, --tier, --feel, --drums-next, "
                        "--style-fills, --sounds or --kit with it\n");
        return 2;
    }
    if (save_path && (kit_only || take > 999999999)) {
        fprintf(stderr, "sc_render: --save-song takes no --kit, and takes up to 999999999\n");
        return 2;
    }
    sc_style_prog own;
    memset(&own, 0, sizeof own);
    if (own_id) { /* a style's own progression brings the style along, and the feel it is best in */
        const bool start = !strcmp(own_id, "start");
        if (prog >= 0 || (start && style < 0)) {
            fprintf(stderr, "sc_render: --style-prog takes no --prog with it, and 'start' needs --style\n");
            return 2;
        }
        prog = start ? sc_style_prog_opening(style, feel >= 0 ? (int)feel : sc_style_default_feel(style, next != 0))
                     : sc_style_prog_find(own_id);
        if (!sc_style_prog_info(prog, &own)) {
            fprintf(stderr, "sc_render: no progression '%s' (see --list-progs STYLE)\n", own_id);
            return 2;
        }
        if (!song_path && style < 0)
            style = own.style;
        if (feel < 0 && !start && style == own.style)
            feel = own.feels[0];
    }
    if (style < 0 && !song_path && (tier >= 0 || feel >= 0 || drums || sounds || next || own_fills)) {
        fprintf(stderr, "sc_render: --tier, --feel, --drums, --drums-next, --style-fills and --sounds need --style\n");
        return 2;
    }
    if (plain && (song_path || !sc_style_has_plain_drummer(style, feel < 0 ? sc_style_default_feel(style, next) : feel))) {
        fprintf(stderr, "sc_render: --plain-drums needs a --style or a --feel with a plain drummer (see --list)\n");
        return 2;
    }
    if (feel >= sc_style_feel_count(style) && feel > 0) {
        fprintf(stderr, "sc_render: %s has %d feel%s, see --list\n", sc_style_id(style),
                sc_style_feel_count(style), sc_style_feel_count(style) == 1 ? "" : "s");
        return 2;
    }
    if (session < 0 || session > SESSION_MAX || take < 0 ||
        (session > 0 && (bars > 0 || loops > 0 || kit_only))) {
        fprintf(stderr, "sc_render: --session takes 1..%d and replaces --bars, --loops and --kit\n",
                SESSION_MAX);
        return 2;
    }
    if (job.on &&
        (bars > 0 || session > 0 || kit_only || loops > SC_PRINT_MAX_LOOPS || job.takes < 1 ||
         job.takes > SESSION_MAX || regions < 1 || regions > SC_PRINT_MAX_REGIONS ||
         (path && job.job.kind == PRINT_STEMS))) {
        fprintf(stderr, "sc_render: --print takes --loops 1..%d, --takes 1..%d, --regions 1..%d; "
                        "stems go to --out-dir\n",
                SC_PRINT_MAX_LOOPS, SESSION_MAX, SC_PRINT_MAX_REGIONS);
        return 2;
    }
    if (job.job.effect && (!job.on || job.job.kind != PRINT_EFFECTS)) {
        fprintf(stderr, "sc_render: --effect goes with --print effect-shots\n");
        return 2;
    }
    if (job.on && job.job.kind == PRINT_EFFECTS && !job.job.effect && path) {
        fprintf(stderr, "sc_render: effect-shots are two files: no -o without --effect, use --out-dir\n");
        return 2;
    }
    uint8_t shots_kind;
    if (job.job.apart && (!job.on || path || job.job.effect || !print_job_shots(job.job.kind, &shots_kind) ||
                          job.job.kind == PRINT_CHORD_NOTES)) {
        fprintf(stderr, "sc_render: --separate goes with --print drum-shots, chord-shots, lead-notes, effect-shots or "
                        "effect-bars, without -o and --effect\n");
        return 2;
    }
    if (job.job.note && (job.job.kind != PRINT_LEAD_NOTES || !job.job.apart)) {
        fprintf(stderr, "sc_render: --note goes with --print lead-notes --separate\n");
        return 2;
    }
    if (live_list && (job.on || session > 0 || kit_only)) {
        fprintf(stderr, "sc_render: a print never has performance moves in it: no --live there\n");
        return 2;
    }
    static note_script script;
    note_timing timing = { rate, (double)settle_ms, (uint8_t)late_ms, 0 };
    if (notes_path) {
        char why[160];
        if (session > 0 || kit_only || (job.on && job.job.kind != PRINT_LIVE)) {
            fprintf(stderr, "sc_render: nobody plays in a file print: --notes only goes with --print live\n");
            return 2;
        }
        FILE *f = fopen(notes_path, "r");
        if (!f) {
            fprintf(stderr, "sc_render: cannot read %s\n", notes_path);
            return 1;
        }
        const bool ok = note_script_read(&script, f, why);
        fclose(f);
        if (!ok) {
            fprintf(stderr, "sc_render: %s, %s\n", notes_path, why);
            return 2;
        }
        if (script.chord_keys)
            fprintf(stderr, "sc_render: %d chord keys left out, only hold lines are chords\n", script.chord_keys);
        job.notes = &script;
        job.timing = timing;
    }
    const bool only_save = save_path && !path && !job.on && session == 0;
    if (bars == 0 && loops == 0 && session == 0 && !job.on)
        loops = 2;

    sc_song demo, song;
    song_doc doc;
    song_doc_init(&doc);
    sc_song_demo(&demo);
    if (song_path) {
        if (!load_song(song_path, &doc))
            return 1;
        demo = doc.song;
        sc_song_set_take(&demo, doc.band.take); /* the same step takes it back to take 0 */
        if (!take_given)
            take = (long)doc.band.take;
    } else {
        doc.band.style = (int16_t)style;
        doc.band.tier = (uint8_t)(tier < 0 ? SC_TIER_GROOVE : tier);
        doc.band.plain_drummer = (uint8_t)plain;
        if (engine < 0)
            engine = SC_ENGINE_CHIP;
    }
    const int band_style = doc.band.style, band_tier = doc.band.tier; /* asked for, or the song's */
    if (own.id)
        sc_song_apply_style_prog(&demo, prog, !song_path);
    else if (prog >= 0)
        sc_song_apply_progression(&demo, prog);
    if (style >= 0) {
        int tempo[3];
        demo.drums_next = (uint8_t)next;
        demo.own_fills = (uint8_t)own_fills;
        sc_song_apply_style(&demo, style, (int)feel, tier < 0 ? 1 : tier, false);
        if (sc_style_feel_tempo(style, demo.feel, next != 0, tempo)) {
            /* a style's progression keeps its tempo where the feel allows it, whoever's band this is */
            const bool suits = own.tempo_bpm >= tempo[0] && own.tempo_bpm <= tempo[2];
            if (own.id ? !suits : demo.feel > 0 || next)
                demo.tempo_bpm = (float)tempo[1];
        }
        /* Without a second part of the style the arp has straight 8ths, which only get in the way. */
        if (!demo.seats[SC_SEAT_ARP].feel.pattern)
            demo.seats[SC_SEAT_ARP].enabled = 0;
        if (plain)
            sc_song_plain_drummer(&demo, style);
    }
    const int chords = player_seat(&demo, SC_SEAT_CHORDS); /* a song may have them in any seat */
    if (comp >= 0 && chords >= 0)
        demo.seats[chords].feel.pattern = (uint8_t)comp;
    if (bpm > 0.0)
        demo.tempo_bpm = (float)bpm;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (richness >= 0 || (style < 0 && !song_path)) /* a style brings its own level */
            demo.seats[i].richness = (uint8_t)(richness < 0 ? 0 : richness);
        if (echo >= 0.0 && demo.seats[i].role != SC_SEAT_BASS && demo.seats[i].role != SC_SEAT_DRUMS)
            demo.seats[i].echo = percent(echo);
        if (ensemble >= 0.0 && (demo.seats[i].role == SC_SEAT_SECTION || demo.seats[i].role == SC_SEAT_CHORDS))
            demo.seats[i].patch.ensemble = percent(ensemble);
        if (drums && demo.seats[i].role == SC_SEAT_DRUMS)
            demo.seats[i].print = 1;
    }
    if (width >= 0.0) {
        demo.width = percent(width);
        bool placed = style >= 0; /* a style has put everybody in place already, and so may a song */
        for (int i = 0; i < SC_MAX_SEATS && song_path; ++i)
            placed = placed || demo.seats[i].pan || demo.seats[i].spread;
        if (!placed && demo.width)
            sc_song_set_stage(&demo);
    }
    if (engine >= 0)
        sc_song_set_engine(&demo, (uint8_t)engine);
    if (sounds)
        sc_song_apply_style_sounds(&demo, style);
    for (int i = 0; i < voices && !kit_only; ++i)
        if (!seat_sound(&demo, &voice[i], band_style, band_tier))
            return 2;
    for (int i = 0; i < SC_MAX_SEATS; ++i) { /* after --voice, which may bring a player in */
        if (tone >= 0.0 && (tone == 0.0 || demo.seats[i].role != SC_SEAT_DRUMS))
            demo.seats[i].tone = percent(tone);
        if (sweep >= 0 && demo.seats[i].role != SC_SEAT_BASS)
            demo.seats[i].sweep = (uint8_t)sweep;
        if (room >= 0.0 && demo.seats[i].role != SC_SEAT_BASS)
            demo.seats[i].room = percent(room);
    }
    for (int i = 0; i < SC_MAX_SEATS && arp_rate >= 0; ++i)
        demo.seats[i].feel.arp_rate = (uint8_t)arp_rate;
    if (hardware >= 0) /* before the next two: it decides what there is to scale */
        demo.hardware = (uint8_t)hardware;
    if (song_tone >= 0.0)
        sc_song_set_tone(&demo, percent(song_tone));
    if (space >= 0.0)
        sc_song_set_space(&demo, percent(space));
    if (pump >= 0.0)
        sc_song_set_pump(&demo, percent(pump));
    if (tape >= 0)
        demo.tape = (uint8_t)tape;
    if (vinyl >= 0)
        demo.vinyl = (uint8_t)vinyl;
    if (save_path) {
        doc.song = demo;
        sc_song_set_take(&doc.song, (uint32_t)take);
        doc.band.take = (uint32_t)take;
        if (prog >= 0) doc.band.progression = (int16_t)prog;
        if (engine >= 0) doc.band.engine = (uint8_t)engine;
        if (richness >= 0) doc.band.richness = (uint8_t)richness;
        if (song_tone >= 0.0) doc.band.set_tone = percent(song_tone);
        if (space >= 0.0) doc.band.set_space = percent(space);
        if (pump >= 0.0) doc.band.set_pump = percent(pump);
        if (!save_song(save_path, &doc, replace))
            return 1;
        if (only_save)
            return 0;
    }
    const uint8_t muted = doc.band.muted; /* as the song was left; none without --song */
    if (session > 0) { /* the older way to ask for a session print */
        job.on = 1;
        job.job.kind = PRINT_SESSION;
        job.takes = session;
        if (!path)
            path = "sc_demo.wav";
    }
    if (job.on) {
        if (loops > 0)
            job.job.p.loops = (uint16_t)loops;
        if (job.job.kind == PRINT_CHOP) {
            job.job.p.regions = (uint8_t)regions;
            job.job.p.start = SC_PRINT_START_CLEAN;
        }
        for (int i = 0; i < SC_MAX_SEATS; ++i) /* as the application prints: they play on unheard, so */
            if ((muted >> i) & 1u)             /* the others keep the notes they had */
                demo.seats[i].print = 0;
        job.take = take;
        job.rate = rate;
        if (notes_path)
            notes_player(&demo, engine);
        job.job.style = sc_style_id(band_style);
        job.path = path;
        if (job.job.effect) {
            int lead = sc_song_melody_seat(&demo); /* the seat the print takes: the melody's if it is a lead, */
            if (lead >= 0 && demo.seats[lead].role != SC_SEAT_LEAD)
                lead = -1;
            for (int i = 0; i < SC_MAX_SEATS && lead < 0; ++i) /* or any lead, or one with the first seat's engine */
                if (demo.seats[i].role == SC_SEAT_LEAD)
                    lead = i;
            const uint8_t on = demo.seats[lead >= 0 ? lead : 0].patch.engine;
            if (!sc_fx_name(on, job.job.effect)) {
                fprintf(stderr, "sc_render: the %s engine has no such effect (see --list)\n", engine_id(on));
                return 2;
            }
        }
        return run_print(&job, &demo);
    }
    if (!path)
        path = "sc_demo.wav";
    sc_song_for_print(&song, &demo); /* seats without the print flag stay out */
    sc_song_set_take(&song, (uint32_t)take);

    if (notes_path) {
        notes_player(&song, engine);
        note_script_time(&script, &timing, &song, notes_seat(&song));
    }
    int script_next = 0;

    static live_move live[LIVE_MAX];
    int live_next = 0;
    const int live_count = live_list ? parse_live(live_list, &song, rate, live) : 0;
    if (live_count < 0)
        return 2;

    uint64_t frames;
    static kit_event kit[KIT_MAX];
    int kit_count = 0, kit_next = 0;
    if (kit_only) {
        kit_song(&song);
        if (song.width)
            sc_song_set_stage(&song);
        sc_song_set_engine(&song, (uint8_t)engine);
        song.tape = tape > 0 ? (uint8_t)tape : 0;
        song.vinyl = vinyl > 0 ? (uint8_t)vinyl : 0;
        song.seats[KIT_SEAT].tone = tone > 0.0 ? percent(tone) : 0;
        song.seats[KIT_SEAT].room = room > 0.0 ? percent(room) : 0;
        song.seats[KIT_SEAT].sweep = sweep > 0 ? (uint8_t)sweep : 0;
        if (sounds) /* the style's kit */
            song.seats[KIT_SEAT].patch.voice = demo.seats[SC_SEAT_DRUMS].patch.voice;
        for (int i = 0; i < voices; ++i)
            if ((voice[i].role == SC_SEAT_DRUMS || voice[i].seat == KIT_SEAT) &&
                !set_voice(&song, KIT_SEAT, &voice[i], false))
                return 2;
        kit_count = kit_script(kit, rate, &frames);
    } else if (loops > 0) {
        frames = sc_song_loop_frames(&song, rate) * (uint64_t)loops;
    } else {
        /* N bars of 4/4 by the engine's own formula: ticks to frames in double
         * precision, rounded once (half away from zero). */
        long b = bars > 4000 ? 4000 : bars;
        double frames_per_tick = (60.0 * (double)rate) / ((double)song.tempo_bpm * 960.0);
        double f = (double)(b * 4L * 960L) * frames_per_tick;
        frames = (uint64_t)(f + 0.5);
    }

    sc_config cfg = { rate, BLOCK };
    size_t need = sc_engine_size(&cfg);
    void *mem = malloc(need);
    float *buf = malloc(sizeof(float) * 2u * BLOCK);
    if (!mem || !buf) {
        fprintf(stderr, "sc_render: out of memory\n");
        return 1;
    }
    sc_engine *e = sc_engine_init(mem, need, &cfg);
    if (!e) {
        fprintf(stderr, "sc_render: engine init failed\n");
        return 1;
    }

    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_SONG;
    c.u.song = &song;
    sc_engine_post(e, &c);
    for (int i = 0; i < SC_MAX_SEATS; ++i) /* stopped, so they hold from the first frame */
        if ((muted >> i) & 1u) {
            memset(&c, 0, sizeof c);
            c.type = SC_CMD_SEAT_MUTE;
            c.u.mute.seat = (uint8_t)i;
            c.u.mute.on = 1;
            sc_engine_post(e, &c);
        }
    if (!kit_only) {
        memset(&c, 0, sizeof c);
        c.type = SC_CMD_PLAY;
        sc_engine_post(e, &c);
    }

    wav_file w;
    if (open_wav(&w, path, rate, job.bits) != 0)
        return 1;
    uint64_t left = frames;
    while (left > 0) {
        uint32_t n = left > BLOCK ? BLOCK : (uint32_t)left;
        const uint64_t pos = frames - left;
        for (; kit_next < kit_count && kit[kit_next].frame <= pos; ++kit_next) {
            memset(&c, 0, sizeof c);
            c.type = kit[kit_next].type;
            c.u.live.seat = KIT_SEAT;
            c.u.live.pitch = kit[kit_next].id;
            c.u.live.velocity = kit[kit_next].vel;
            sc_engine_post(e, &c);
        }
        if (kit_next < kit_count && kit[kit_next].frame - pos < n)
            n = (uint32_t)(kit[kit_next].frame - pos); /* notes start at a block edge */
        for (; live_next < live_count && live[live_next].frame <= pos; ++live_next)
            sc_engine_post(e, &live[live_next].cmd);
        if (live_next < live_count && live[live_next].frame - pos < n)
            n = (uint32_t)(live[live_next].frame - pos); /* and so do moves */
        script_next = post_notes(e, notes_path ? &script : NULL, script_next, pos + n);
        sc_engine_render(e, buf, n);
        if (!wav_put(&w, buf, n))
            break;
        left -= n;
    }
    if (close_wav(&w, path) != 0)
        return 1;

    free(buf);
    free(mem);
    return 0;
}
