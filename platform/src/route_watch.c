/* The thread that talks to the sound server. See route_watch.h. */
#include "route_watch.h"

#include <stdio.h>
#include <string.h>

#define NAP_MS       100u  /* the longest it does not look whether something is asked of it */
#define APART_MS     50u   /* from one question to the next while a button is held */
#define SETTLE_MS    400u  /* a report that has just been started may have missed something */
#define SURE_MS      5000u /* with a report: now and then all the same */
#define BLIND_MS     500u  /* without one */
#define REPORT_MS    2000u /* until it is started again */
#define USB_MS       700u
#define SERVER_MS    3000u /* it did not answer at all */

static int due(Uint32 at) { return SDL_TICKS_PASSED(SDL_GetTicks(), at); }

static void tell(route_watch *w)
{
    SDL_LockMutex(w->lock);
    w->told = w->now;
    w->news = 1;
    SDL_UnlockMutex(w->lock);
}

/* One question for everything. */
static void look(route_watch *w)
{
    char answer[1024], name[ROUTE_NAME_MAX];
    volume_level v = { 0, 0, 0, 0 };
    const Uint64 t = SDL_GetPerformanceCounter();
    const int ok = route_look(answer, sizeof answer, name) == 0 && volume_read(answer, &v);
    const double ms = 1000.0 * (double)(SDL_GetPerformanceCounter() - t) / (double)SDL_GetPerformanceFrequency();
    route_state *n = &w->now;
    ++w->looks;
    w->look_sum += ms;
    if (ms > w->look_worst)
        w->look_worst = ms;
    const int moved = ok && strcmp(name, n->name) != 0;
    if (moved) {
        printf("route: output is now %s\n", name);
        memcpy(n->name, name, sizeof n->name);
        ++n->output;
    }
    if (!moved && !memcmp(&v, &n->volume, sizeof v))
        return;
    n->volume = v;
    if (v.known)
        printf("route: volume %d%%%s, asked in %.0f ms\n", v.high, v.muted ? " (muted)" : "", ms);
    else
        printf("route: the sound server does not say how loud it is\n");
    tell(w);
}

/* Moves to a USB output. Returns the tries that are left. */
static int usb_try(int tries)
{
    char names[ROUTE_MAX_OUTPUTS][ROUTE_NAME_MAX], cur[ROUTE_NAME_MAX] = "";
    const int cnt = route_list(names);
    if (route_hung() || (route_get_default(cur, sizeof cur) != 0 && route_hung()))
        return tries - 1;
    for (int k = 0; k < cnt; ++k) {
        if (!route_is_usb(names[k]))
            continue;
        if (strcmp(names[k], cur) != 0)
            printf("route: USB output %s found, making it the default (%s)\n", names[k],
                   route_set_default(names[k]) == 0 ? "ok" : "failed");
        else
            printf("route: USB output %s is already the default\n", names[k]);
        return 0;
    }
    return tries - 1;
}

static void step(const route_watch *w, int by)
{
    char names[ROUTE_MAX_OUTPUTS][ROUTE_NAME_MAX];
    const int cnt = route_list(names);
    int cur = 0;
    if (cnt <= 0)
        return;
    for (int k = 0; k < cnt; ++k)
        if (!strcmp(names[k], w->now.name))
            cur = k;
    const int to = ((cur + by) % cnt + cnt) % cnt;
    printf("route: manual step to %s (%s)\n", names[to], route_set_default(names[to]) == 0 ? "ok" : "failed");
}

/* Puts the default output back to what it was at the start, if that output still exists. */
static void go_home(const char *home)
{
    char names[ROUTE_MAX_OUTPUTS][ROUTE_NAME_MAX], cur[ROUTE_NAME_MAX] = "";
    if (route_get_default(cur, sizeof cur) != 0) {
        cur[0] = '\0';
        if (route_hung()) { /* every further question would take as long; the launch script asks again */
            printf("route: at exit: the sound server does not answer, left as it is\n");
            return;
        }
    }
    const int cnt = route_list(names);
    const char *now = *cur ? cur : "unknown";
    route_home_plan plan = route_plan_home(home, cur, names, cnt);
    /* The list can be empty or incomplete: it holds a fixed number of names, and listing
     * can fail. An output missing from it may still exist, so ask for it by name. */
    if (plan == ROUTE_HOME_GONE && route_exists(home))
        plan = ROUTE_HOME_SET;
    switch (plan) {
    case ROUTE_HOME_SET:
        printf("route: at exit: default output %s restored to %s\n",
               route_set_default(home) == 0 ? "was" : "could NOT be", home);
        break;
    case ROUTE_HOME_ALREADY:
        printf("route: at exit: default output is still %s, nothing to restore\n", home);
        break;
    case ROUTE_HOME_GONE:
        printf("route: at exit: %s is not there any more, the sound server keeps %s\n", home, now);
        break;
    default:
        printf("route: at exit: the output at the start was not known, left at %s\n", now);
        break;
    }
}

/* Waits for the sound server to answer for the first time. Returns 0 when the app ends before it does. */
static int greet(route_watch *w)
{
    for (int tries = 0; !SDL_AtomicGet(&w->quit); ++tries) {
        if (route_available()) {
            printf("route: sound-server routing available\n");
            return 1;
        }
        if (!tries)
            printf("route: the sound server does not answer yet\n");
        for (Uint32 at = SDL_GetTicks() + SERVER_MS; !due(at) && !SDL_AtomicGet(&w->quit);)
            SDL_Delay(NAP_MS);
    }
    return 0;
}

static int SDLCALL work(void *user)
{
    route_watch *w = user;
    route_report rep;
    int listening = 0, said = 0, tries = 0;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW); /* the sound comes first, also before the programs started here */
    if (!greet(w))
        return 0;
    if (route_get_default(w->home, sizeof w->home) != 0)
        w->home[0] = '\0';
    w->now.available = 1;
    tell(w);
    look(w);
    Uint32 report_at = SDL_GetTicks(), usb_at = report_at, look_at = report_at + BLIND_MS, looked = report_at;
    while (!SDL_AtomicGet(&w->quit)) {
        int news = 0;
        const int asked = SDL_AtomicSet(&w->usb, 0), by = SDL_AtomicSet(&w->step, 0);
        if (asked) {
            tries = asked;
            usb_at = SDL_GetTicks();
        }
        if (by) {
            step(w, by);
            tries = 0;
            news = 1;
        }
        if (tries > 0 && due(usb_at)) {
            tries = usb_try(tries);
            usb_at = SDL_GetTicks() + USB_MS;
            news |= tries == 0;
        }
        if (!listening && due(report_at)) {
            listening = route_report_open(&rep) == 0;
            report_at = SDL_GetTicks() + REPORT_MS;
            look_at = SDL_GetTicks() + (listening ? SETTLE_MS : BLIND_MS);
        }
        if (!listening) {
            if (!news)
                SDL_Delay(NAP_MS);
        } else {
            char line[160];
            int got = route_report_wait(&rep, line, sizeof line, news ? 0 : (int)NAP_MS);
            for (; got > 0; got = route_report_wait(&rep, line, sizeof line, 0)) /* all there is, for one question */
                news |= volume_news(line);
            if (got < 0) {
                route_report_close(&rep);
                listening = 0;
                report_at = SDL_GetTicks() + REPORT_MS;
                news = 1;
                if (!said++)
                    printf("route: the sound server's report ended, starting it again every %u s\n", REPORT_MS / 1000u);
            }
        }
        if ((news || due(look_at)) && !SDL_AtomicGet(&w->quit)) {
            const Uint32 since = SDL_GetTicks() - looked;
            if (since < APART_MS)
                SDL_Delay(APART_MS - since);
            looked = SDL_GetTicks();
            look(w);
            look_at = SDL_GetTicks() + (listening ? SURE_MS : BLIND_MS);
        }
    }
    if (listening)
        route_report_close(&rep);
    go_home(w->home);
    printf("route: asked the sound server %d times, %.1f ms on average, %.1f at worst\n", w->looks,
           w->look_sum / (double)w->looks, w->look_worst);
    return 0;
}

int route_watch_start(route_watch *w)
{
    memset(w, 0, sizeof *w);
    if (!route_installed())
        return 0;
    route_hurry(0);
    SDL_AtomicSet(&w->usb, 1);
    w->lock = SDL_CreateMutex();
    w->thread = w->lock ? SDL_CreateThread(work, "route", w) : NULL;
    if (w->thread)
        return 1;
    fprintf(stderr, "route: cannot start a worker: %s\n", SDL_GetError());
    SDL_DestroyMutex(w->lock);
    w->lock = NULL;
    return 0;
}

int route_watch_take(route_watch *w, route_state *out)
{
    if (!w->thread || SDL_TryLockMutex(w->lock) != 0)
        return 0; /* next frame */
    const int news = w->news;
    if (news)
        *out = w->told;
    w->news = 0;
    SDL_UnlockMutex(w->lock);
    return news;
}

void route_watch_usb(route_watch *w, int tries) { SDL_AtomicSet(&w->usb, tries); }

void route_watch_step(route_watch *w, int dir) { SDL_AtomicAdd(&w->step, dir > 0 ? 1 : -1); }

void route_watch_stop(route_watch *w)
{
    if (!w->thread)
        return;
    SDL_AtomicSet(&w->quit, 1);
    route_hurry(1);
    SDL_WaitThread(w->thread, NULL);
    SDL_DestroyMutex(w->lock);
    w->thread = NULL;
    w->lock = NULL;
}
