/* sc_render: renders the demo song, or a band playing in a style, offline to a stereo WAV
 * file, and makes every kind of print.
 *
 *   sc_render [--bars N | --loops N | --kit] [--style ID] [--tier T] [--prog ID] [--bpm N]
 *             [--engine chip|fm] [--comp N] [--richness N] [--drums] [--rate 48000|44100|32000] [-o out.wav]
 *   sc_render --live "mute:bass@2.3.1,unmute:bass@4.1.1,fill@3.4.1" ...
 *   sc_render --print loop|live|stems|chop|session|drum-shots|chord-shots [--out-dir DIR] ...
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
            "       sc_render --print KIND [print options] [the options above]\n"
            "       sc_render --list\n"
            "  --live LIST performance moves, comma separated, each MOVE@bar.beat.16th counted from\n"
            "              1.1.1 through all loops. MOVE is mute:SEAT, unmute:SEAT, fill or reset.\n"
            "              SEAT: chords bass arp lead section drums, or a seat index 0 to 7.\n"
            "              Options: mute:SEAT:16th, :beat or :bar wait for the next such line;\n"
            "              fill:bar (default), fill:beat or fill:onebar, then :0 to :2 for energy\n"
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
            "  -o PATH     output file (default: sc_demo.wav)\n"
            "print kinds (named files, 44100 Hz and 24 bits unless told otherwise):\n"
            "  loop        the loop, bar-exact, from the downbeat (--loops N, default 1)\n"
            "  live        what a live print puts on the audio output, pre-roll included\n"
            "  stems       one file per seat; they add up to the loop print\n"
            "  chop        the loop in N equal regions, opening on a struck chord\n"
            "  session     several takes in one file, each looping by itself\n"
            "  drum-shots  16 drum hits in equal slices\n"
            "  chord-shots the song's chords, held and as stabs, in equal slices\n"
            "print options:\n"
            "  --out-dir D    folder for the named files (default: the current one)\n"
            "  --bits B       16 or 24\n"
            "  --regions N    chop regions, 1 to 64 (default 16)\n"
            "  --takes N      takes in a session, 1 to 16 (default 8)\n"
            "  --clean        open from silence instead of the loop's own ring-over\n"
            "  --ring         let the last notes ring after the end instead of cutting there\n"
            "  --keep-tempo   exact tempo, even if bars then differ by a frame\n"
            "  --count-in     live: four clicks before the silence\n"
            "  --preroll-ms N, --preroll-bars N   live: the longer one counts (1000, 1)\n");
}

static void put_u16(unsigned char *p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
static void put_u32(unsigned char *p, unsigned long v)
{
    p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16); p[3] = (unsigned char)(v >> 24);
}

static int write_header(FILE *f, unsigned rate, unsigned bits, unsigned long frames)
{
    unsigned char h[44];
    const unsigned frame_bytes = bits / 8u * 2u;
    unsigned long data = frames * frame_bytes;
    memcpy(h, "RIFF", 4); put_u32(h + 4, 36ul + data);
    memcpy(h + 8, "WAVEfmt ", 8); put_u32(h + 16, 16);
    put_u16(h + 20, 1); put_u16(h + 22, 2);
    put_u32(h + 24, rate); put_u32(h + 28, (unsigned long)rate * frame_bytes);
    put_u16(h + 32, frame_bytes); put_u16(h + 34, bits);
    memcpy(h + 36, "data", 4); put_u32(h + 40, data);
    return fwrite(h, 1, sizeof h, f) == sizeof h ? 0 : -1;
}

/* A WAV file being written. The header is written last, when the length is known. */
typedef struct wav {
    FILE         *f;
    unsigned      rate, bits;
    unsigned long frames;
    float         peak;
    int           failed;
} wav;

static int wav_open(wav *w, const char *path, unsigned rate, unsigned bits)
{
    memset(w, 0, sizeof *w);
    w->rate = rate;
    w->bits = bits;
    w->f = fopen(path, "wb");
    if (!w->f) {
        fprintf(stderr, "sc_render: cannot open %s\n", path);
        return -1;
    }
    w->failed = write_header(w->f, rate, bits, 0) != 0;
    return 0;
}

/* An sc_print_sink. */
static bool wav_put(void *user, const float *x, uint32_t frames)
{
    wav *w = user;
    unsigned char b[2u * BLOCK * 3u];
    size_t n = 0;
    for (uint32_t i = 0; i < 2u * frames; ++i) {
        float v = x[i];
        if (fabsf(v) > w->peak) w->peak = fabsf(v);
        if (v > 1.0f) v = 1.0f;
        if (v < -1.0f) v = -1.0f;
        if (w->bits == 16) {
            const long q = lrintf(v * 32767.0f);
            put_u16(b + n, (unsigned)q & 0xffffu);
            n += 2;
        } else {
            const unsigned long q = (unsigned long)lrint((double)v * 8388607.0);
            put_u16(b + n, (unsigned)(q & 0xfffful));
            b[n + 2] = (unsigned char)(q >> 16);
            n += 3;
        }
    }
    w->failed = w->failed || fwrite(b, 1, n, w->f) != n;
    w->frames += frames;
    return !w->failed;
}

static int wav_close(wav *w, const char *path)
{
    w->failed = w->failed || fseek(w->f, 0, SEEK_SET) != 0 ||
                write_header(w->f, w->rate, w->bits, w->frames) != 0;
    if (fclose(w->f) != 0 || w->failed) {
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

/* ---- Performance moves ------------------------------------------------------------ */

#define LIVE_MAX 64

typedef struct live_move { uint64_t frame; sc_cmd cmd; } live_move;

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
    static const char *const kinds[] = { "mute", "unmute", "fill", "reset" };
    static const char *const seats[SC_SEAT_ROLE_COUNT] = { "chords", "bass", "arp", "lead",
                                                           "section", "drums" };
    static const char *const quants[] = { "now", "16th", "beat", "bar" };
    static const char *const lengths[] = { "bar", "beat", "onebar" };
    char f[16];
    char c = field(s, ":@,", f);
    const int kind = pick(f, kinds, 4);
    memset(m, 0, sizeof *m);
    if (kind < 0)
        return false;
    if (kind < 2) {
        if (c != ':')
            return false;
        c = field(s, ":@,", f);
        const int role = pick(f, seats, SC_SEAT_ROLE_COUNT);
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

typedef enum {
    PRINT_NONE = -1, PRINT_LOOP, PRINT_LIVE, PRINT_STEMS, PRINT_CHOP, PRINT_SESSION,
    PRINT_DRUM_SHOTS, PRINT_CHORD_SHOTS, PRINT_KINDS
} print_kind;

static const char *print_id(int k)
{
    static const char *const id[PRINT_KINDS] = { "loop", "live", "stems", "chop", "session",
                                                 "drum-shots", "chord-shots" };
    return id[k];
}

typedef struct print_job {
    print_kind  kind;
    sc_print    p;
    long        takes, take;
    unsigned    rate, bits;
    const char *style;    /* id, or NULL */
    const char *path;     /* NULL: a made-up name in dir */
    const char *dir;
} print_job;

static int run_print(const print_job *j, const sc_song *song)
{
    const sc_config cfg = { j->rate, BLOCK };
    const size_t need = sc_engine_size(&cfg);
    void *mem = malloc(need);
    sc_engine *e = mem ? sc_engine_init(mem, need, &cfg) : NULL;
    sc_print_plan plan;
    if (!e || !sc_print_plan_make(song, &j->p, j->rate, &plan)) {
        fprintf(stderr, "sc_render: engine init failed\n");
        free(mem);
        return 1;
    }
    sc_song take = *song;
    sc_song_set_take(&take, (uint32_t)j->take);

    sc_print_name name;
    memset(&name, 0, sizeof name);
    name.style = j->style;
    name.tempo_bpm = song->tempo_bpm;
    name.key_root = song->key_root;
    name.key_mode = song->key_mode;
    name.bars = plan.loop_16ths % 16u == 0 ? plan.loop_16ths / 16u : 0;
    name.take = j->take > 0 ? (int32_t)j->take : -1;
    if (j->kind == PRINT_CHOP)
        name.slices = j->p.regions;
    if (j->kind == PRINT_SESSION) {
        name.slices = (uint32_t)j->takes;
        name.seat = "takes"; /* not to be taken for a chop print with as many regions */
        name.take = -1;
    }
    sc_shots_plan shots;
    const uint8_t shot = j->kind == PRINT_DRUM_SHOTS ? SC_SHOTS_DRUMS : SC_SHOTS_CHORDS;
    if (j->kind == PRINT_DRUM_SHOTS || j->kind == PRINT_CHORD_SHOTS) {
        (void)sc_shots_plan_make(song, shot, j->rate, &shots);
        name.slices = shots.slices;
        name.bars = 0;
        name.take = -1;
        name.seat = shot == SC_SHOTS_DRUMS ? "drum" : "chrd";
        printf("%u slices of %llu frames, %u hits\n", (unsigned)shots.slices,
               (unsigned long long)shots.slice_frames, (unsigned)shots.hits);
    } else {
        printf("tempo %.5f, loop %llu frames%s", (double)plan.tempo_bpm,
               (unsigned long long)plan.loop_frames, plan.tempo_exact ? ", beat-exact" : "");
        if (plan.region_frames)
            printf(", %u regions of %llu frames%s%s", (unsigned)j->p.regions,
                   (unsigned long long)plan.region_frames, plan.regions_equal ? "" : " (uneven)",
                   plan.regions_on_beat ? "" : ", not on beats");
        if (j->kind == PRINT_LIVE)
            printf(", downbeat at %llu", (unsigned long long)plan.preroll_frames);
        printf("\n");
    }

    int status = 0;
    for (int seat = 0; seat < SC_MAX_SEATS && status == 0; ++seat) {
        sc_print p = j->p;
        char label[8], base[SC_PRINT_NAME_MAX], made[1024];
        if (j->kind == PRINT_STEMS) {
            if (!((plan.seats >> seat) & 1u))
                continue;
            p.stem = (uint8_t)(1u << seat);
            sc_print_seat_name(label, song, seat);
            name.seat = label;
        } else if (seat > 0) {
            break;
        }
        const char *path = j->path;
        if (!path) {
            sc_print_name_make(base, &name);
            snprintf(made, sizeof made, "%s/%s%s.wav", j->dir, base,
                     j->kind == PRINT_LIVE ? "-live" : "");
            path = made;
        }
        wav w;
        if (wav_open(&w, path, j->rate, j->bits) != 0) {
            status = 1;
            break;
        }
        switch (j->kind) {
        case PRINT_LIVE: {
            float buf[2u * BLOCK];
            sc_cmd c;
            memset(&c, 0, sizeof c);
            c.type = SC_CMD_SONG;
            c.u.song = &take;
            sc_engine_post(e, &c);
            memset(&c, 0, sizeof c);
            c.type = SC_CMD_PRINT;
            c.u.print = p;
            sc_engine_post(e, &c);
            /* up to half a second of the silence after it, as a recording would have */
            uint64_t total = plan.preroll_frames + plan.frames + j->rate / 2u, done = 0;
            sc_stats st;
            memset(&st, 0, sizeof st);
            while (done < total || st.prints_done == 0) {
                const uint32_t n = done < total && total - done < BLOCK ? (uint32_t)(total - done)
                                                                        : BLOCK;
                sc_engine_render(e, buf, n);
                sc_engine_stats(e, &st);
                if (!wav_put(&w, buf, n))
                    break;
                done += n;
            }
            break;
        }
        case PRINT_SESSION:
            sc_print_session(e, song, &p, (uint32_t)j->take, (uint32_t)j->takes, wav_put, &w);
            break;
        case PRINT_DRUM_SHOTS:
        case PRINT_CHORD_SHOTS:
            sc_shots_render(e, song, shot, wav_put, &w);
            break;
        default:
            sc_print_render(e, &take, &p, wav_put, &w);
            break;
        }
        if (wav_close(&w, path) != 0)
            status = 1;
    }
    free(mem);
    return status;
}

int main(int argc, char **argv)
{
    long bars = 0, loops = 0, richness = -1, comp = -1, session = 0, take = 0;
    int kit_only = 0, drums = 0, style = -1, prog = -1, tier = -1, engine = SC_ENGINE_CHIP;
    double bpm = 0.0;
    unsigned rate = 0;
    const char *path = NULL, *live_list = NULL;
    print_job job = { PRINT_NONE, { 0 }, 8, 0, 0, 0, NULL, NULL, "." };
    long regions = 16;
    sc_print_default(&job.p);

    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--bars") && i + 1 < argc) {
            bars = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--loops") && i + 1 < argc) {
            loops = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--session") && i + 1 < argc) {
            session = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--take") && i + 1 < argc) {
            take = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--print") && i + 1 < argc) {
            job.kind = (print_kind)find_id(argv[++i], PRINT_KINDS, print_id);
            if (job.kind == PRINT_NONE) return 2;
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
            job.p.start = SC_PRINT_START_CLEAN;
        } else if (!strcmp(argv[i], "--ring")) {
            job.p.end = SC_PRINT_END_RING;
        } else if (!strcmp(argv[i], "--keep-tempo")) {
            job.p.keep_tempo = 1;
        } else if (!strcmp(argv[i], "--count-in")) {
            job.p.count_in = 1;
        } else if (!strcmp(argv[i], "--preroll-ms") && i + 1 < argc) {
            job.p.preroll_ms = (uint16_t)strtoul(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--preroll-bars") && i + 1 < argc) {
            job.p.preroll_bars = (uint8_t)strtoul(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--live") && i + 1 < argc) {
            live_list = argv[++i];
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
    if (rate == 0) /* a print goes to a sampler, and those run at 44.1 kHz */
        rate = job.kind == PRINT_NONE ? 48000u : 44100u;
    if (job.bits == 0)
        job.bits = job.kind == PRINT_NONE ? 16u : 24u;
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
    if (job.kind != PRINT_NONE &&
        (bars > 0 || session > 0 || kit_only || loops > SC_PRINT_MAX_LOOPS || job.takes < 1 ||
         job.takes > SESSION_MAX || regions < 1 || regions > SC_PRINT_MAX_REGIONS ||
         (path && job.kind == PRINT_STEMS))) {
        fprintf(stderr, "sc_render: --print takes --loops 1..%d, --takes 1..%d, --regions 1..%d; "
                        "stems go to --out-dir\n",
                SC_PRINT_MAX_LOOPS, SESSION_MAX, SC_PRINT_MAX_REGIONS);
        return 2;
    }
    if (live_list && (job.kind != PRINT_NONE || session > 0 || kit_only)) {
        fprintf(stderr, "sc_render: a print never has performance moves in it: no --live there\n");
        return 2;
    }
    if (bars == 0 && loops == 0 && session == 0 && job.kind == PRINT_NONE)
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
    if (session > 0) { /* the older way to ask for a session print */
        job.kind = PRINT_SESSION;
        job.takes = session;
        if (!path)
            path = "sc_demo.wav";
    }
    if (job.kind != PRINT_NONE) {
        if (loops > 0)
            job.p.loops = (uint16_t)loops;
        if (job.kind == PRINT_CHOP) {
            job.p.regions = (uint8_t)regions;
            job.p.start = SC_PRINT_START_CLEAN;
        }
        job.take = take;
        job.rate = rate;
        job.style = style >= 0 ? sc_style_id(style) : NULL;
        job.path = path;
        return run_print(&job, &demo);
    }
    if (!path)
        path = "sc_demo.wav";
    sc_song_for_print(&song, &demo); /* seats without the print flag stay out */
    sc_song_set_take(&song, (uint32_t)take);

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
    if (!kit_only) {
        memset(&c, 0, sizeof c);
        c.type = SC_CMD_PLAY;
        sc_engine_post(e, &c);
    }

    wav w;
    if (wav_open(&w, path, rate, job.bits) != 0)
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
        sc_engine_render(e, buf, n);
        if (!wav_put(&w, buf, n))
            break;
        left -= n;
    }
    if (wav_close(&w, path) != 0)
        return 1;

    free(buf);
    free(mem);
    return 0;
}
