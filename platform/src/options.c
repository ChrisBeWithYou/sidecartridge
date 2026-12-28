/* Options: defaults, then the config file, then the command line. */
#include "app.h"
#include "press.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define DEFAULT_CONFIG "sidecartridge.cfg"

static void usage(FILE *f)
{
    fprintf(f,
        "usage: sidecartridge [options]\n"
        "\n"
        "Audio\n"
        "  --list-audio             list audio drivers and output devices, then exit\n"
        "  --audio-device D         output device by name, part of a name, or index\n"
        "  --audio-driver NAME      SDL audio driver (default: SDL's choice)\n"
        "  --rate R                 sample rate, 48000 (default), 44100 or 32000\n"
        "  --buffer N               requested buffer in frames (default 256)\n"
        "Display\n"
        "  --size WxH               window size on the desktop (default 640x480)\n"
        "  --cell N                 force the cell size in pixels (8..64, multiple of 8), and\n"
        "                           do not enlarge the picture on big screens\n"
        "  --edge-margin N          keep the picture N percent inside the screen on each side,\n"
        "                           for a TV that cuts off the edges (0..10, default 0)\n"
        "  --fullscreen             fill the screen (used on handhelds)\n"
        "  --windowed               use a window even if the config says fullscreen\n"
        "Input\n"
        "  --face-swap              swap South/East and West/North face buttons\n"
        "  --no-face-swap\n"
        "  --tap-ms N               a shoulder button let go within N ms is a tap, longer is\n"
        "                           a hold (80..600, default 250)\n"
        "  --engine ID              start with this chip: chip, fm, wave, sid, quad, sampler, disc, opl or cart\n"
        "  --style ID               start with this band style (see the HUD's style line)\n"
        "                           (chip, style or progression given here: not with the last song)\n"
        "  --fast-input             read buttons every millisecond instead of once per\n"
        "                           frame (turns vsync off; may tear on some screens)\n"
        "  --keyboard, --no-keyboard  accept keyboard input and Escape to quit (default on)\n"
        "  --log-input FILE         log every button event with a microsecond timestamp, and what\n"
        "                           a MIDI keyboard sends in the lines that start with midi:\n");
    fprintf(f, /* in parts: the language promises no longer strings */
        "MIDI keyboards (plugged in at any time; middle C and up is the melody)\n"
        "  --midi, --no-midi        listen for them or not (default: yes, except in tests)\n"
        "  --midi-audio-devices     also play notes from devices that carry sound as well, such as\n"
        "                           a hardware sampler with its pads. Default: those are ignored\n"
        "  --no-midi-audio-devices\n");
    fprintf(f,
        "Testing\n"
        "  --self-test              open audio and video, play the demo for a few\n"
        "                           seconds, print statistics and exit (0 = pass)\n"
        "  --self-test-quiet        the same test with the output muted: everything is\n"
        "                           rendered and measured, the device gets silence\n"
        "  --self-test-seconds S    length of the self test (default 2)\n"
        "  --screenshot FILE.bmp    with --self-test: save the last frame\n"
        "  --gfx-shots DIR          quiet self-test that saves the graphics demo, the swap\n"
        "                           and Stage screenshots into DIR\n"
        "  --progression ID         start with this chord progression (default: the demo), a general one\n"
        "                           or one of a style's: that brings its style, key and tempo along\n"
        "  --lineup 4|6|8           fill the band to this many players\n"
        "  --script FILE            a muted self-test that replays buttons and takes\n"
        "                           screenshots. Each line is a time in ms and one of:\n"
        "                           Up+ (press), Up- (release), Up (tap), shot PATH.bmp,\n"
        "                           size WxH (resize the window), reset (rebuild the textures),\n"
        "                           90 3C 64 (bytes in hex from a MIDI keyboard), gone (it is\n"
        "                           unplugged), volume 62 (or: 40 62, muted, unmuted, output 40) as if\n"
        "                           the system had said so; the first one is how it was before\n"
        "Screens\n"
        "  --screen NAME            start screen: title (default), stage, chords, hud, demo or\n"
        "                           bloom. hud is the test readout, and the default of self-tests\n"
        "                           and scripts\n"
        "  --debug, --no-debug      a Select tap switches between the Stage and the test readout;\n"
        "                           the app opens on the readout (default off)\n"
        "  --title-sound, --no-title-sound  the cartridges of the start screen play (default on)\n"
        "  --title-seed N           what they play, 0 up: the same number gives the same loops.\n"
        "                           Default: other ones every time, except in tests\n"
        "  --gfx-demo, --bloom      the same as --screen demo, --screen bloom\n"
        "  --motion full|calm|off   how much the Stage moves (default full)\n"
        "  --picture flower|gate|ledges  how the Stage shows the chord (default flower)\n"
        "  --volume-readout, --no-volume-readout  show the volume for a moment when it changes, where\n"
        "                           the system's sound server tells it (default on)\n"
        "  --theme light|dark       colours of the demo screen (default light)\n"
        "Other\n"
        "  --prints-dir DIR         where file prints go (default: prints/ beside the program)\n"
        "  --songs-dir DIR          where songs are kept (default: songs/ beside the program). Tests\n"
        "                           and scripts read and write none unless this is given\n"
        "  --bench                  time the heaviest band the engine can play (all seats, all\n"
        "                           effects, full voice pool), print the result and exit\n"
        "  --bench-detail BAND      what is in the slowest blocks of one of its bands (such as\n"
        "                           \"wave +ch\", or all), and exit. Six times as long per band\n"
        "  --stills DIR             save the Stage of every style that has a flower of its own, on every\n"
        "                           chip, as pictures in this folder and exit (--size, --style)\n"
        "  --still-frames N         and N more of each as a run, 40 ms apart\n"
        "  --stage-cost             time drawing them and exit (--size, --style)\n"
        "  --capture-prints         also keep every live print as a WAV file: what was sent to\n"
        "                           the sound output, silence included\n"
        "  --captures-dir DIR       where those go (default: captures/ beside the program)\n"
        "  --config FILE            read settings from FILE (default: conf/" DEFAULT_CONFIG
        ", then ./" DEFAULT_CONFIG ")\n"
        "  --version, -h, --help\n");
    fprintf(f,
        "\n"
        "Config file keys (key = value, # starts a comment): audio_device, audio_driver,\n"
        "sample_rate, buffer, size, cell, edge_margin, fullscreen, face_swap, tap_ms, fast_input, engine, style, keyboard, log_input,\n"
        "midi, midi_audio_devices,\n"
        "screen, debug, title_sound, title_seed, theme, motion, picture, volume_readout, capture_prints,\n"
        "bench, full_speed (read by the handheld's launch script, not by the app).\n");
}

static void copy_str(char *dst, size_t cap, const char *src)
{
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static int parse_size(const char *s, int *w, int *h)
{
    char *end = NULL;
    long a = strtol(s, &end, 10);
    if (!end || (*end != 'x' && *end != 'X')) return -1;
    long b = strtol(end + 1, &end, 10);
    if (!end || *end != '\0' || a < 160 || b < 120 || a > 8192 || b > 8192) return -1;
    *w = (int)a;
    *h = (int)b;
    return 0;
}

static int parse_bool(const char *s, int *out)
{
    if (!strcmp(s, "1") || !strcmp(s, "yes") || !strcmp(s, "true") || !strcmp(s, "on")) {
        *out = 1; return 0;
    }
    if (!strcmp(s, "0") || !strcmp(s, "no") || !strcmp(s, "false") || !strcmp(s, "off")) {
        *out = 0; return 0;
    }
    return -1;
}

static int parse_int(const char *s, long lo, long hi, int *out)
{
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (!end || *end != '\0' || v < lo || v > hi) return -1;
    *out = (int)v;
    return 0;
}

static int check_cell(int c)
{
    return c == 0 || (c >= 8 && c <= 64 && c % 8 == 0) ? 0 : -1;
}

/* Applies one key/value pair. Shared by the config file and the command line. */
static int apply(app_options *o, const char *key, const char *val)
{
    if (!strcmp(key, "audio_device")) { copy_str(o->audio_device, sizeof o->audio_device, val); return 0; }
    if (!strcmp(key, "audio_driver")) { copy_str(o->audio_driver, sizeof o->audio_driver, val); return 0; }
    if (!strcmp(key, "log_input"))    { copy_str(o->log_input, sizeof o->log_input, val); return 0; }
    if (!strcmp(key, "sample_rate")) {
        int r;
        if (parse_int(val, 0, 1000000, &r) || (r != 48000 && r != 44100 && r != 32000)) return -1;
        o->sample_rate = r;
        return 0;
    }
    if (!strcmp(key, "buffer"))     return parse_int(val, 16, 8192, &o->buffer_frames);
    if (!strcmp(key, "size"))       return parse_size(val, &o->win_w, &o->win_h);
    if (!strcmp(key, "cell")) {
        int c;
        if (parse_int(val, 0, 64, &c) || check_cell(c)) return -1;
        o->cell = c;
        return 0;
    }
    if (!strcmp(key, "edge_margin")) return parse_int(val, 0, EDGE_MARGIN_MAX, &o->edge_margin);
    if (!strcmp(key, "fullscreen")) return parse_bool(val, &o->fullscreen);
    if (!strcmp(key, "face_swap"))  return parse_bool(val, &o->face_swap);
    if (!strcmp(key, "tap_ms"))
        return parse_int(val, PRESS_TAP_MIN_MS, PRESS_TAP_MAX_MS, &o->tap_ms);
    if (!strcmp(key, "fast_input")) return parse_bool(val, &o->fast_input);
    if (!strcmp(key, "capture_prints")) return parse_bool(val, &o->capture_prints);
    if (!strcmp(key, "volume_readout")) return parse_bool(val, &o->volume_readout);
    if (!strcmp(key, "bench"))      return parse_bool(val, &o->bench);
    if (!strcmp(key, "full_speed")) { /* for the handheld's launch script: only checked here */
        int unused;
        return parse_bool(val, &unused);
    }
    if (!strcmp(key, "style")) { snprintf(o->style, sizeof o->style, "%s", val); return 0; }
    if (!strcmp(key, "keyboard"))   return parse_bool(val, &o->keyboard);
    if (!strcmp(key, "midi"))       return parse_bool(val, &o->midi);
    if (!strcmp(key, "midi_audio_devices")) return parse_bool(val, &o->midi_audio_devices);
    if (!strcmp(key, "screen")) {
        static const char *const names[] = { "hud", "demo", "bloom", "stage", "chords" };
        for (int i = 0; i < (int)(sizeof names / sizeof names[0]); ++i)
            if (!strcmp(val, names[i])) { o->start_screen = i; return 0; }
        if (!strcmp(val, "title")) { o->start_screen = START_TITLE; return 0; }
        return -1;
    }
    if (!strcmp(key, "debug"))       return parse_bool(val, &o->debug);
    if (!strcmp(key, "title_sound")) return parse_bool(val, &o->title_sound);
    if (!strcmp(key, "title_seed"))  return parse_int(val, 0, 1000000000, &o->title_seed);
    if (!strcmp(key, "engine")) {
        static const char *const names[] = { "chip", "fm", "wave", "sid", "quad", "sampler", "disc", "opl", "cart" }; /* as in sc_render */
        for (int i = 0; i < (int)(sizeof names / sizeof names[0]); ++i)
            if (!strcmp(val, names[i])) { o->engine = i; return 0; }
        return -1;
    }
    if (!strcmp(key, "theme")) {
        if (!strcmp(val, "light")) { o->dark = 0; return 0; }
        if (!strcmp(val, "dark"))  { o->dark = 1; return 0; }
        return -1;
    }
    if (!strcmp(key, "picture")) {
        static const char *const names[] = { "flower", "gate", "ledges" };
        for (int i = 0; i < 3; ++i)
            if (!strcmp(val, names[i])) { o->picture = i; return 0; }
        return -1;
    }
    if (!strcmp(key, "motion")) {
        static const char *const names[] = { "off", "calm", "full" };
        for (int i = 0; i < 3; ++i)
            if (!strcmp(val, names[i])) { o->motion = i; return 0; }
        return -1;
    }
    return -2; /* unknown key */
}

static char *trim(char *s)
{
    while (*s && isspace((unsigned char)*s)) ++s;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) --e;
    *e = '\0';
    return s;
}

static void load_config(app_options *o, const char *path, int must_exist)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        if (must_exist)
            fprintf(stderr, "config: cannot open %s, using defaults\n", path);
        return;
    }
    printf("config: reading %s\n", path);
    char line[1024];
    int lineno = 0;
    while (fgets(line, sizeof line, f)) {
        ++lineno;
        char *hash = strchr(line, '#');
        if (hash) *hash = '\0';
        char *s = trim(line);
        if (!*s) continue;
        char *eq = strchr(s, '=');
        if (!eq) {
            fprintf(stderr, "config: %s:%d: expected key = value\n", path, lineno);
            continue;
        }
        *eq = '\0';
        char *key = trim(s), *val = trim(eq + 1);
        int r = apply(o, key, val);
        if (r == -2)
            fprintf(stderr, "config: %s:%d: unknown key '%s' ignored\n", path, lineno, key);
        else if (r != 0)
            fprintf(stderr, "config: %s:%d: bad value '%s' for %s ignored\n", path, lineno, val, key);
    }
    fclose(f);
}

/* What was left open about the screens. The app opens on the title, and nothing leads from there
 * to the test readout. With the debug setting it opens on the readout; so do self-tests and
 * scripts, and for them Select goes there as well unless they ask for the title. */
static void settle_screens(app_options *o)
{
    const int said_no = o->debug == 0; /* by name: left open it is below zero */
    if (o->start_screen == START_UNSET)
        o->start_screen = o->debug > 0 || o->self_test ? 0 : START_TITLE;
    if (o->debug < 0)
        o->debug = o->self_test && o->start_screen != START_TITLE;
    if (o->start_screen == 0) {
        if (said_no) /* the readout is the debug screen: say that the two do not go together */
            fprintf(stderr, "sidecartridge: the test readout needs the debug setting, so it stays on\n");
        o->debug = 1;
    }
}

int options_parse(app_options *o, int argc, char **argv)
{
    memset(o, 0, sizeof *o);
    o->start_screen = START_UNSET;
    o->debug = -1;
    o->title_sound = 1;
    o->volume_readout = 1;
    o->title_seed = -1;
    o->sample_rate = 48000;
    o->buffer_frames = 256;
    o->win_w = 640;
    o->win_h = 480;
    o->keyboard = 1;
    o->midi = -1;
    o->self_test_seconds = 2.0;
    o->motion = 2;
    o->tap_ms = PRESS_TAP_MS;

    /* The config file comes first so the command line can override it. */
    int explicit_config = 0;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--config") && i + 1 < argc) {
            copy_str(o->config_path, sizeof o->config_path, argv[i + 1]);
            explicit_config = 1;
        }
    }
    if (!explicit_config) {
        /* conf/ first: the PortMaster convention for user settings in the port folder. */
        FILE *probe = fopen("conf/" DEFAULT_CONFIG, "r");
        copy_str(o->config_path, sizeof o->config_path,
                 probe ? "conf/" DEFAULT_CONFIG : DEFAULT_CONFIG);
        if (probe) fclose(probe);
    }
    load_config(o, o->config_path, explicit_config);

    for (int i = 1; i < argc; ++i) {
        const char *a = argv[i];
        const char *next = i + 1 < argc ? argv[i + 1] : NULL;
        int bad = 0;
        if (!strcmp(a, "-h") || !strcmp(a, "--help")) {
            usage(stdout);
            return 1;
        } else if (!strcmp(a, "--version")) {
            return 1; /* main prints the version banner */
        } else if (!strcmp(a, "--config") && next) {
            ++i;
        } else if (!strcmp(a, "--list-audio")) {
            o->list_audio = 1;
        } else if (!strcmp(a, "--audio-device") && next) {
            bad = apply(o, "audio_device", argv[++i]);
        } else if (!strcmp(a, "--audio-driver") && next) {
            bad = apply(o, "audio_driver", argv[++i]);
        } else if (!strcmp(a, "--rate") && next) {
            bad = apply(o, "sample_rate", argv[++i]);
        } else if (!strcmp(a, "--buffer") && next) {
            bad = apply(o, "buffer", argv[++i]);
        } else if (!strcmp(a, "--size") && next) {
            bad = apply(o, "size", argv[++i]);
        } else if (!strcmp(a, "--cell") && next) {
            bad = apply(o, "cell", argv[++i]);
        } else if (!strcmp(a, "--edge-margin") && next) {
            bad = apply(o, "edge_margin", argv[++i]);
        } else if (!strcmp(a, "--fullscreen")) {
            o->fullscreen = 1;
        } else if (!strcmp(a, "--windowed")) {
            o->fullscreen = 0;
        } else if (!strcmp(a, "--face-swap")) {
            o->face_swap = 1;
        } else if (!strcmp(a, "--no-face-swap")) {
            o->face_swap = 0;
        } else if (!strcmp(a, "--fast-input")) {
            o->fast_input = 1;
        } else if (!strcmp(a, "--keyboard")) {
            o->keyboard = 1;
        } else if (!strcmp(a, "--no-keyboard")) {
            o->keyboard = 0;
        } else if (!strcmp(a, "--midi")) {
            o->midi = 1;
        } else if (!strcmp(a, "--no-midi")) {
            o->midi = 0;
        } else if (!strcmp(a, "--midi-audio-devices")) {
            o->midi_audio_devices = 1;
        } else if (!strcmp(a, "--no-midi-audio-devices")) {
            o->midi_audio_devices = 0;
        } else if (!strcmp(a, "--log-input") && next) {
            bad = apply(o, "log_input", argv[++i]);
        } else if (!strcmp(a, "--self-test")) {
            o->self_test = 1;
        } else if (!strcmp(a, "--self-test-quiet")) {
            o->self_test = 1;
            o->quiet = 1;
        } else if (!strcmp(a, "--self-test-seconds") && next) {
            double s = strtod(argv[++i], NULL);
            if (s > 0.2 && s < 600.0) o->self_test_seconds = s; else bad = 1;
        } else if (!strcmp(a, "--screenshot") && next) {
            copy_str(o->screenshot, sizeof o->screenshot, argv[++i]);
        } else if (!strcmp(a, "--gfx-shots") && next) {
            copy_str(o->gfx_shots, sizeof o->gfx_shots, argv[++i]);
            o->self_test = 1;
            o->quiet = 1;
            if (o->self_test_seconds < 9.5) o->self_test_seconds = 9.5;
        } else if (!strcmp(a, "--script") && next) {
            copy_str(o->script, sizeof o->script, argv[++i]);
            o->self_test = 1;
            o->quiet = 1;
        } else if (!strcmp(a, "--prints-dir") && next) {
            copy_str(o->prints_dir, sizeof o->prints_dir, argv[++i]);
        } else if (!strcmp(a, "--songs-dir") && next) {
            copy_str(o->songs_dir, sizeof o->songs_dir, argv[++i]);
        } else if (!strcmp(a, "--bench")) {
            o->bench = 1;
        } else if (!strcmp(a, "--bench-detail") && next) {
            copy_str(o->bench_detail, sizeof o->bench_detail, argv[++i]);
        } else if (!strcmp(a, "--stills") && next) {
            copy_str(o->stills, sizeof o->stills, argv[++i]);
        } else if (!strcmp(a, "--still-frames") && next) {
            bad = parse_int(argv[++i], 0, 999, &o->still_frames);
        } else if (!strcmp(a, "--stage-cost")) {
            o->stage_cost = 1;
        } else if (!strcmp(a, "--capture-prints")) {
            o->capture_prints = 1;
        } else if (!strcmp(a, "--captures-dir") && next) {
            copy_str(o->captures_dir, sizeof o->captures_dir, argv[++i]);
        } else if (!strcmp(a, "--tap-ms") && next) {
            bad = apply(o, "tap_ms", argv[++i]);
        } else if (!strcmp(a, "--screen") && next) {
            bad = apply(o, "screen", argv[++i]);
        } else if (!strcmp(a, "--debug")) {
            o->debug = 1;
        } else if (!strcmp(a, "--no-debug")) {
            o->debug = 0;
        } else if (!strcmp(a, "--title-sound")) {
            o->title_sound = 1;
        } else if (!strcmp(a, "--no-title-sound")) {
            o->title_sound = 0;
        } else if (!strcmp(a, "--volume-readout")) {
            o->volume_readout = 1;
        } else if (!strcmp(a, "--no-volume-readout")) {
            o->volume_readout = 0;
        } else if (!strcmp(a, "--title-seed") && next) {
            bad = apply(o, "title_seed", argv[++i]);
        } else if (!strcmp(a, "--engine") && next) {
            bad = apply(o, "engine", argv[++i]);
            o->fresh = 1;
        } else if (!strcmp(a, "--style") && next) {
            bad = apply(o, "style", argv[++i]);
            o->fresh = 1;
        } else if (!strcmp(a, "--picture") && next) {
            bad = apply(o, "picture", argv[++i]);
        } else if (!strcmp(a, "--motion") && next) {
            bad = apply(o, "motion", argv[++i]);
        } else if (!strcmp(a, "--progression") && next) {
            copy_str(o->progression, sizeof o->progression, argv[++i]);
            o->fresh = 1;
        } else if (!strcmp(a, "--lineup") && next) {
            o->fresh = 1;
            bad = parse_int(argv[++i], 4, 8, &o->lineup) || o->lineup % 2;
        } else if (!strcmp(a, "--gfx-demo")) {
            o->start_screen = 1;
        } else if (!strcmp(a, "--bloom")) {
            o->start_screen = 2;
        } else if (!strcmp(a, "--theme") && next) {
            bad = apply(o, "theme", argv[++i]);
        } else {
            fprintf(stderr, "sidecartridge: unknown or incomplete option '%s'\n\n", a);
            usage(stderr);
            return 2;
        }
        if (bad) {
            fprintf(stderr, "sidecartridge: bad value for %s\n", a);
            return 2;
        }
    }
    settle_screens(o);
    if (o->midi < 0)
        o->midi = !o->self_test;
    if (o->title_seed < 0 && o->self_test)
        o->title_seed = 1;
    return 0;
}

void options_print(const app_options *o, FILE *f)
{
    fprintf(f, "options: rate %d, buffer %d, size %dx%d, cell %s%d, edge_margin %d, %s, face_swap %d, "
               "keyboard %d, audio_device '%s', audio_driver '%s'\n",
            o->sample_rate, o->buffer_frames, o->win_w, o->win_h,
            o->cell ? "" : "auto/", o->cell, o->edge_margin, o->fullscreen ? "fullscreen" : "windowed",
            o->face_swap, o->keyboard, o->audio_device, o->audio_driver);
}
