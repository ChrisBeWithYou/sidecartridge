/* sc_render: renders the demo song offline to a 16-bit stereo WAV file.
 *
 *   sc_render [--bars N | --loops N] [--rate 48000|44100|32000] [-o out.wav]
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
            "usage: sc_render [--bars N | --loops N] [--rate 48000|44100|32000] [-o out.wav]\n"
            "  --bars N    render N bars of 4/4 (default: 2 loops of the demo)\n"
            "  --loops N   render N complete loops\n"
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

int main(int argc, char **argv)
{
    long bars = 0, loops = 0;
    unsigned rate = 48000u;
    const char *path = "sc_demo.wav";

    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--bars") && i + 1 < argc) {
            bars = strtol(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--loops") && i + 1 < argc) {
            loops = strtol(argv[++i], NULL, 10);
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
    if (bars < 0 || loops < 0 || (bars > 0 && loops > 0)) {
        fprintf(stderr, "sc_render: give either --bars or --loops\n");
        return 2;
    }
    if (bars == 0 && loops == 0)
        loops = 2;

    sc_song demo, song;
    sc_song_demo(&demo);
    sc_song_for_print(&song, &demo); /* seats without the print flag stay out */

    uint64_t frames;
    if (loops > 0) {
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
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_PLAY;
    sc_engine_post(e, &c);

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

    float peak = 0.0f;
    uint64_t left = frames;
    while (left > 0) {
        uint32_t n = left > BLOCK ? BLOCK : (uint32_t)left;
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
