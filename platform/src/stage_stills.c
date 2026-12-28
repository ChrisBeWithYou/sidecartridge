/* See stage_stills.h. */
#include "stage_stills.h"
#include "app.h"
#include "bindings.h"
#include "keys.h"
#include "material.h"
#include "fx_art.h"
#include "motion.h"
#include "offline_band.h"
#include "flower_look.h"
#include "stage.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STYLES 64 /* room for more than there are */
#define STEP   16.0 /* ms: as often as a screen would look */

static const char *const chip_id[SC_ENGINE_COUNT] = { "chip", "fm", "wave", "sid", "quad", "sampler", "disc", "opl", "cart" };

static gfx g; /* large */
static offline_band band;
static int picture_kind; /* PICTURE_* */

/* The styles asked for, by number. */
static int styles_of(const char *which, int out[STYLES])
{
    int n = 0;
    for (int i = 0; i < sc_style_count() && n < STYLES; ++i) {
        const char *id = sc_style_id(i), *at = which;
        const size_t len = strlen(id);
        int wanted = !which[0] && (flower_has_look(i) || !strcmp(id, "soul"));
        while (!wanted && (at = strstr(at, id)) != NULL) {
            wanted = (at == which || at[-1] == ',') && (at[len] == ',' || at[len] == '\0');
            at += len;
        }
        if (wanted)
            out[n++] = i;
    }
    return n;
}

static int art_make(SDL_Renderer *ren)
{
    return !ren || gfx_init(&g, ren) != 0 || material_build(&g) != 0 || fx_art_build(&g) != 0 || gfx_upload(&g) != 0;
}

static void picture(int w, int h)
{
    stage_view v;
    offline_band_view(&band, w, h, &v);
    v.picture = picture_kind;
    gfx_begin(&g);
    stage_draw(&band.model, &g, &v, band.ms);
    hint_bar_draw(&g, w, h, CTX_STAGE, 1, 1);
    gfx_end(&g);
    SDL_RenderFlush(g.ren);
}

static int save(SDL_Surface *s, const char *dir, int style, int chip, const char *moment)
{
    char path[APP_PATH_MAX + 80];
    snprintf(path, sizeof path, "%s/%s-%s-%s.bmp", dir, sc_style_id(style), chip_id[chip], moment);
    if (SDL_SaveBMP(s, path) == 0)
        return 0;
    fprintf(stderr, "stills: %s: %s\n", path, SDL_GetError());
    return 1;
}

/* On to the next moment the chord player strikes while the flower is open. */
static void to_a_hit(void)
{
    const double end = band.ms + 8000.0;
    const int seat = sc_song_find_seat(&band.song, SC_SEAT_CHORDS);
    do {
        offline_band_to(&band, band.ms + STEP, STEP);
    } while (band.ms < end && (band.ms - band.model.t_seat[seat < 0 ? 0 : seat] > STEP || band.ms - band.model.t_change < 450.0));
    offline_band_to(&band, band.ms + STEP, STEP);
}

int stage_stills(const char *dir, const char *which, int w, int h, int frames)
{
    int style[STYLES], bad = 0;
    const int n = styles_of(which, style);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!s || art_make(SDL_CreateSoftwareRenderer(s))) {
        fprintf(stderr, "stills: no picture: %s\n", SDL_GetError());
        return 1;
    }
    for (int i = 0; i < n; ++i)
        for (int e = 0; e < SC_ENGINE_COUNT; ++e) {
            if (offline_band_open(&band, style[i], e, 0) != 0)
                return 1;
            const double beat = motion_beat_ms((double)band.song.tempo_bpm);
            offline_band_to(&band, 4.0 * beat, STEP);
            to_a_hit();
            picture(w, h);
            bad += save(s, dir, style[i], e, "2-hit");
            offline_band_to(&band, offline_band_after_change(&band, 130.0), STEP);
            picture(w, h);
            bad += save(s, dir, style[i], e, "3-change");
            for (int f = 0; f < frames; ++f) {
                char name[16];
                offline_band_to(&band, band.ms + 40.0, STEP);
                picture(w, h);
                snprintf(name, sizeof name, "f%03d", f);
                bad += save(s, dir, style[i], e, name);
            }
            offline_band_mute(&band, 1u << SC_SEAT_CHORDS | 1u << SC_SEAT_BASS);
            offline_band_to(&band, band.ms + 2.6 * beat, STEP);
            picture(w, h);
            bad += save(s, dir, style[i], e, "4-muted");
            offline_band_mute(&band, 0xFFu);
            offline_band_to(&band, offline_band_after_change(&band, 700.0), STEP);
            band.muted = 0; /* everybody is there again and nobody plays: how it stands */
            picture(w, h);
            bad += save(s, dir, style[i], e, "1-rest");
            offline_band_close(&band);
            /* once more with all the notes the players may add, and into a fill */
            if (offline_band_open(&band, style[i], e, 0) != 0)
                return 1;
            offline_band_rich(&band, 4);
            offline_band_to(&band, 6.0 * beat, STEP);
            to_a_hit();
            picture(w, h);
            bad += save(s, dir, style[i], e, "5-added");
            for (picture_kind = PICTURE_GATE; picture_kind < PICTURES; ++picture_kind) {
                picture(w, h);
                bad += save(s, dir, style[i], e, picture_kind == PICTURE_GATE ? "7-gate" : "8-ledges");
            }
            picture_kind = PICTURE_FLOWER;
            offline_band_fill(&band);
            for (double end = band.ms + 8000.0; band.ms < end && band.model.fill_hits < 5u;)
                offline_band_to(&band, band.ms + STEP, STEP);
            picture(w, h);
            bad += save(s, dir, style[i], e, "6-fill");
            offline_band_close(&band);
        }
    printf("stills: %d styles on %d chips, %dx%d, %d could not be written\n", n, SC_ENGINE_COUNT, w, h, bad);
    return bad != 0;
}

/* ---- Cost ------------------------------------------------------------------------ */

static int later(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

int stage_cost(const char *which, int w, int h, int as)
{
    enum { FRAMES = 400 };
    static double ms[FRAMES], base[SC_ENGINE_COUNT];
    int style[STYLES + 1];
    const int n = styles_of(which, style + 1) + 1;
    picture_kind = as;
    SDL_Window *win = SDL_CreateWindow("cost", 0, 0, w, h, SDL_WINDOW_HIDDEN);
    SDL_Renderer *ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED) : NULL;
    SDL_Texture *to = ren ? SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, w, h) : NULL;
    if (!to || art_make(ren)) {
        fprintf(stderr, "cost: no graphics card: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetRenderTarget(ren, to);
    printf("cost: %dx%d; ms to draw a frame and have the card finish it: middle, 99 of 100; triangles; draw calls\n", w, h);
    for (int e = 0; e < SC_ENGINE_COUNT; ++e)
        for (int i = 0; i < n; ++i) {
            const int s = i ? style[i] : -1; /* first the plain flower, on the plain demo's band */
            uint32_t tris = 0, calls = 0, px;
            const SDL_Rect dot = { 0, 0, 1, 1 };
            if (offline_band_open(&band, s < 0 ? 0 : s, e, 8) != 0)
                return 1;
            for (int f = -20; f < FRAMES; ++f) {
                offline_band_to(&band, band.ms + STEP, STEP);
                const uint64_t t = clock_us();
                picture(w, h);
                SDL_RenderReadPixels(ren, &dot, SDL_PIXELFORMAT_ARGB8888, &px, 4); /* waits for the card */
                if (f < 0)
                    continue;
                ms[f] = (double)(clock_us() - t) / 1000.0;
                if (g.last.tris + 2u * g.last.quads > tris) tris = g.last.tris + 2u * g.last.quads;
                if (g.last.draw_calls > calls) calls = g.last.draw_calls;
            }
            qsort(ms, FRAMES, sizeof ms[0], later);
            if (!i)
                base[e] = ms[FRAMES / 2];
            printf("cost: %-5s %-14s %6.3f %6.3f  %5u  %2u  x%.2f%s\n", chip_id[e], s < 0 ? "(plain)" : sc_style_id(s),
                   ms[FRAMES / 2], ms[FRAMES * 99 / 100], tris, calls, ms[FRAMES / 2] / base[e],
                   ms[FRAMES / 2] > 1.5 * base[e] ? "  OVER" : "");
            offline_band_close(&band);
        }
    return 0;
}
