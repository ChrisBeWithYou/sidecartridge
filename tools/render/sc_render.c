/* sc_render: renders the demo song, or a band playing in a style, offline to a 16-bit
 * stereo WAV file.
 *
 *   sc_render [--bars N | --loops N | --kit] [--style ID] [--tier T] [--prog ID] [--bpm N]
 *             [--engine chip|fm] [--comp N] [--richness N] [--drums] [--rate 48000|44100|32000] [-o out.wav]
 *   sc_render --list
 *
 * Uses only the public engine API, exactly as the application does, so a print
 * made here matches live playback sample for sample.
 */
#include "sc/sc.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BLOCK 512u

static void usage(void)
{
    fprintf(stderr,
            "usage: sc_render [--bars N | --loops N | --session N | --kit] [--style ID] [--tier T] [--prog ID]\n"
            "                 [--engine chip|fm] [--bpm N] [--comp N] [--richness N] [--drums] [--rate R]\n"
            "                 [-o out.wav]\n"
            "       sc_render --list\n"
            "  --bars N    render N bars of 4/4 (default: 2 loops of the demo)\n"
            "  --loops N   render N complete loops\n"
            "  --session N render N passes of the loop, each a different take (1 to 16)\n"
            "  --take N    start from take N instead of take 0\n"
            "  --kit       render the drum kit instead: every hit, then a short pattern\n"
            "  --style ID  let a band play in this style (the demo's arp sits out)\n"
            "  --tier T    sparse, groove (default) or full; needs --style\n"
            "  --prog ID   use this progression instead of the demo's chords\n"
            "  --engine E  sound engine for every seat: chip (default) or fm\n"
            "  --bpm N     tempo, 20 to 400\n"
            "  --comp N    chords pattern number (sc_feel.pattern) in place of the style's\n"
            "  --richness N  0 plain .. 4 lush, for the whole band (default: the style's own)\n"
            "  --drums     include the drummer (left out by default, as in a print)\n"
            "  --list      print the engine, style and progression ids\n"
            "  --rate R    sample rate, 48000 (default), 44100 or 32000\n"
            "  -o PATH     output file (default: sc_demo.wav)\n");
}

static void put_u16(unsigned char *p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
static void put_u32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
}

static int write_header(FILE *f, unsigned rate, unsigned long frames)
{
    unsigned char h[44];
    unsigned long data = frames * 4ul;
    memcpy(h, "RIFF", 4); put_u32(h + 4, 36ul + data);
    memcpy(h + 8, "WAVEfmt ", 8); put_u32(h + 16, 16);
    put_u16(h + 20, 1); put_u16(h + 22, 2);
    put_u32(h + 24, rate); put_u32(h + 28, (unsigned long)rate * 4ul);
    put_u16(h + 32, 4); put_u16(h + 34, 16);
    memcpy(h + 36, "data", 4); put_u32(h + 40, data);
    return fwrite(h, 1, sizeof h, f) == sizeof h ? 0 : -1;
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

/* Take 0 is the song as built; take k > 0 gives every seat a different seed. */
static void retake(sc_song *song, uint32_t k)
{
    if (k == 0)
        return;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        song->seats[i].take_seed ^= k * 0x9e3779b9u;
}

static const char *const k_engine_id[SC_ENGINE_COUNT] = {
    [SC_ENGINE_CHIP] = "chip",
    [SC_ENGINE_FM] = "fm"
};

static const char *engine_id(int engine) { return k_engine_id[engine]; }

static void list_ids(void)
{
    printf("engines:\n");
    for (int i = 0; i < SC_ENGINE_COUNT; ++i)
        printf("  %-16s %s\n", engine_id(i), sc_engine_label((uint8_t)i));
    printf("styles:\n");
    for (int i = 0; i < sc_style_count(); ++i)
        printf("  %-16s %s\n", sc_style_id(i), sc_style_label(i));
    printf("progressions:\n");
    for (int i = 0; i < sc_progression_count(); ++i)
        printf("  %s\n", sc_progression_id(i));
}

int main(int argc, char **argv)
{
    long bars = 0, loops = 0, richness = -1, comp = -1, session = 0, take = 0;
    int kit_only = 0, drums = 0, style = -1, prog = -1, tier = -1, engine = SC_ENGINE_CHIP;
    double bpm = 0.0;
    unsigned rate = 48000u;
    const char *path = "sc_demo.wav";

    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--bars") && i + 1 < argc) {
            bars = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--loops") && i + 1 < argc) {
            loops = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--session") && i + 1 < argc) {
            session = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--take") && i + 1 < argc) {
            take = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--kit")) {
            kit_only = 1;
        } else if (!strcmp(argv[i], "--drums")) {
            drums = 1;
        } else if (!strcmp(argv[i], "--list")) {
            list_ids();
            return 0;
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
            tier = !strcmp(t, "sparse") ? 0 : !strcmp(t, "groove") ? 1 : !strcmp(t, "full") ? 2 : -1;
            if (tier < 0) {
                fprintf(stderr, "sc_render: tier must be sparse, groove or full\n");
                return 2;
            }
        } else if (!strcmp(argv[i], "--bpm") && i + 1 < argc) {
            bpm = strtod(argv[++i], NULL);
            if (!(bpm >= 20.0 && bpm <= 400.0)) {
                fprintf(stderr, "sc_render: tempo must be 20 to 400\n");
                return 2;
            }
        } else if (!strcmp(argv[i], "--comp") && i + 1 < argc) {
            comp = strtol(argv[++i], NULL, 10);
            if (comp < 0 || comp > 255) {
                fprintf(stderr, "sc_render: pattern must be 0 to 255\n");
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
    if (rate != 48000u && rate != 44100u && rate != 32000u) {
        fprintf(stderr, "sc_render: rate must be 48000, 44100 or 32000\n");
        return 2;
    }
    if (bars < 0 || loops < 0 || (bars > 0 && loops > 0) ||
        (kit_only && (bars > 0 || loops > 0))) {
        fprintf(stderr, "sc_render: give only one of --bars, --loops and --kit\n");
        return 2;
    }
    if (style < 0 && (tier >= 0 || drums)) {
        fprintf(stderr, "sc_render: --tier and --drums need --style\n");
        return 2;
    }
    if (session < 0 || session > SESSION_MAX || take < 0 ||
        (session > 0 && (bars > 0 || loops > 0 || kit_only))) {
        fprintf(stderr, "sc_render: --session takes 1..%d and replaces --bars, --loops and --kit\n",
                SESSION_MAX);
        return 2;
    }
    if (session > 0)
        loops = session;
    if (bars == 0 && loops == 0)
        loops = 2;

    sc_song demo, song;
    sc_song_demo(&demo);
    if (prog >= 0)
        sc_song_apply_progression(&demo, prog);
    if (style >= 0) {
        sc_song_apply_style(&demo, style, 0, tier < 0 ? 1 : tier, false);
        /* The arp has no band patterns yet: straight 8ths over a style only get in the way. */
        demo.seats[SC_SEAT_ARP].enabled = 0;
    }
    if (comp >= 0)
        demo.seats[SC_SEAT_CHORDS].feel.pattern = (uint8_t)comp;
    if (bpm > 0.0)
        demo.tempo_bpm = (float)bpm;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        if (richness >= 0 || style < 0) /* a style brings its own level */
            demo.seats[i].richness = (uint8_t)(richness < 0 ? 0 : richness);
        if (drums && demo.seats[i].role == SC_SEAT_DRUMS)
            demo.seats[i].print = 1;
    }
    sc_song_set_engine(&demo, (uint8_t)engine);
    sc_song_for_print(&song, &demo); /* seats without the print flag stay out */
    retake(&song, (uint32_t)take);

    /* A session: every pass of the loop is a different take of the same chords. Each
     * snapshot is posted during the last bar of the pass before it, so the engine
     * adopts it exactly at the loop point and tails ring across. */
    static sc_song passes[SESSION_MAX];
    for (long k = 1; k < session; ++k) {
        passes[k] = song;
        retake(&passes[k], (uint32_t)(take + k));
        sc_song_compile(&passes[k]);
    }

    uint64_t frames;
    static kit_event kit[KIT_MAX];
    int kit_count = 0, kit_next = 0;
    if (kit_only) {
        kit_song(&song);
        sc_song_set_engine(&song, (uint8_t)engine);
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
    short *pcm = malloc(sizeof(short) * 2u * BLOCK);
    if (!mem || !buf || !pcm) {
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
    if (!kit_only) {
        memset(&c, 0, sizeof c);
        c.type = SC_CMD_PLAY;
        sc_engine_post(e, &c);
    }

    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "sc_render: cannot open %s\n", path);
        return 1;
    }
    if (write_header(f, rate, (unsigned long)frames) != 0) {
        fprintf(stderr, "sc_render: write failed\n");
        fclose(f);
        return 1;
    }

    const uint64_t loop_frames = session > 0 ? sc_song_loop_frames(&song, rate) : 0;
    const uint64_t bar_frames =
        (uint64_t)(4.0 * 60.0 * (double)rate / (double)song.tempo_bpm);
    long next_pass = 1;

    float peak = 0.0f;
    uint64_t left = frames;
    while (left > 0) {
        uint32_t n = left > BLOCK ? BLOCK : (uint32_t)left;
        const uint64_t pos = frames - left;
        if (next_pass < session &&
            pos + bar_frames - bar_frames / 4u >= (uint64_t)next_pass * loop_frames) {
            memset(&c, 0, sizeof c);
            c.type = SC_CMD_SONG;
            c.u.song = &passes[next_pass++];
            sc_engine_post(e, &c);
        }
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
        sc_engine_render(e, buf, n);
        for (uint32_t i = 0; i < 2u * n; ++i) {
            float x = buf[i];
            float a = fabsf(x);
            if (a > peak) peak = a;
            if (x > 1.0f) x = 1.0f;
            if (x < -1.0f) x = -1.0f;
            long q = lrintf(x * 32767.0f);
            pcm[i] = (short)q;
        }
        if (fwrite(pcm, sizeof(short), 2u * n, f) != 2u * n) {
            fprintf(stderr, "sc_render: write failed\n");
            fclose(f);
            return 1;
        }
        left -= n;
    }
    fclose(f);

    double secs = (double)frames / (double)rate;
    double dbfs = peak > 0.0f ? 20.0 * log10((double)peak) : -INFINITY;
    printf("wrote %s: %llu frames, %.3f s, %u Hz, peak %.4f (%.2f dBFS)%s\n", path,
           (unsigned long long)frames, secs, rate, (double)peak, dbfs,
           peak == 0.0f ? ", SILENT" : "");

    free(pcm);
    free(buf);
    free(mem);
    return 0;
}
