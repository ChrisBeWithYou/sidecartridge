/* Hearing the effect hits: rendering and playing. See tryout.h. No SDL. */
#include "tryout.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FADE_MS 10u
#define REST_MS 250u /* between two sounds */

int tryout_set(tryout *t, const print_page *p, const sc_song *edit, uint32_t muted, const char *style,
               uint32_t rate)
{
    static sc_song song; /* large; only the main thread comes here */
    print_job job;
    print_page_song(edit, muted, &song);
    print_page_job(p, &song, muted, style, &job);
    job.apart = 1; /* sliced or not, the sounds are the same */
    if (t->rate == rate && !memcmp(&t->song, &song, sizeof song) && !memcmp(&t->job, &job, sizeof job))
        return 0;
    t->song = song;
    memcpy(&t->job, &job, sizeof job);
    t->rate = rate;
    return 1;
}

typedef struct tape_sink {
    tryout  *t;
    int    (*ready)(void *user, int count);
    void    *user;
    int      begun;
    uint64_t end;
} tape_sink;

static bool tape_begin(void *user, uint32_t file, uint32_t of)
{
    tape_sink *k = user;
    if (file >= (uint32_t)TRYOUT_MAX || of > (uint32_t)TRYOUT_MAX)
        return false;
    k->begun = (int)file + 1;
    k->t->from[file] = k->end;
    k->t->len[file] = 0;
    return k->ready(k->user, (int)file) != 0; /* those before it are complete */
}

static bool tape_put(void *user, const float *x, uint32_t frames)
{
    tape_sink *k = user;
    if (!frames) /* still measuring */
        return k->ready(k->user, k->begun) != 0;
    if (!k->begun || k->end + frames > k->t->room)
        return false;
    memcpy(k->t->pcm + 2u * k->end, x, 2u * sizeof *x * frames);
    k->end += frames;
    k->t->len[k->begun - 1] += frames;
    return true;
}

int tryout_make(tryout *t, int (*ready)(void *user, int count), void *user)
{
    const sc_config cfg = { t->rate, 1024u };
    const uint64_t room = print_job_frames(&t->job, &t->song, t->rate);
    const size_t bytes = sc_engine_size(&cfg);
    tape_sink k = { t, ready, user, 0, 0 };
    t->n = (int)print_job_files(&t->job, &t->song, t->rate);
    if (t->n < 1 || t->n > TRYOUT_MAX || !room)
        return 0;
    if (room > t->room) {
        free(t->pcm);
        t->pcm = malloc((size_t)room * 2u * sizeof *t->pcm);
        t->room = t->pcm ? room : 0;
    }
    void *mem = malloc(bytes);
    sc_engine *e = mem && t->pcm ? sc_engine_init(mem, bytes, &cfg) : NULL;
    int ok = 0;
    if (e) {
        for (int i = 0; i < t->n; ++i) { /* "03-tick_90_Cmin": what is between the number and the tempo */
            char name[SC_PRINT_NAME_MAX];
            t->job.file = (uint32_t)i;
            print_job_name(name, &t->job, &t->song, t->rate, NULL);
            snprintf(t->word[i], sizeof t->word[i], "%.*s", (int)strcspn(name + 3, "_"), name + 3);
        }
        t->job.file = 0;
        print_job_render(&t->job, e, &t->song, t->rate, tape_begin, tape_put, &k);
        ok = k.begun == t->n && t->len[t->n - 1] > 0 && ready(user, t->n);
    }
    free(mem);
    return ok;
}

void tryout_free(tryout *t)
{
    free(t->pcm);
    memset(t, 0, sizeof *t);
}

static float toward(float v, float to, float step)
{
    return v < to ? (v + step < to ? v + step : to) : v - step > to ? v - step : to;
}

int tryout_rests(const tryout_play *p)
{
    return p->down <= 0.0f && p->at == 0;
}

void tryout_mix(tryout_play *p, const tryout *t, int on, int ready, float *out, uint32_t frames, uint32_t rate)
{
    const float step = 1000.0f / (float)(FADE_MS * rate);
    if (!on && tryout_rests(p)) {
        memset(p, 0, sizeof *p); /* from the first one the next time */
        return;
    }
    for (uint32_t i = 0; i < frames; ++i, out += 2) {
        const int want = on && ready > 0 && p->sound < t->n;
        float l = 0.0f, r = 0.0f;
        if (p->down >= 1.0f && (want || p->at)) { /* the band has gone */
            p->gone = want ? 0.0f : toward(p->gone, 1.0f, step);
            if (p->rest) {
                --p->rest;
            } else if (p->sound < ready) {
                const float *x = t->pcm + 2u * (t->from[p->sound] + p->at);
                l = x[0] * (1.0f - p->gone);
                r = x[1] * (1.0f - p->gone);
                if (++p->at >= t->len[p->sound]) {
                    p->at = 0;
                    p->rest = rate * REST_MS / 1000u;
                    ++p->sound;
                }
            }
            if (p->gone >= 1.0f)
                p->at = 0;
        } else {
            p->down = toward(p->down, want ? 1.0f : 0.0f, step);
            l = out[0] * (1.0f - p->down);
            r = out[1] * (1.0f - p->down);
        }
        out[0] = l;
        out[1] = r;
    }
}
