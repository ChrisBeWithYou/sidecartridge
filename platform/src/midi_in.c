#include "midi_in.h"

#include "app.h"

#include <string.h>

/* ---- The queue ------------------------------------------------------------------- */

void midi_in_emit(midi_in *m, midi_event *e)
{
    if (m->act)
        m->act(m->user, e);
    if (e->kind == MIDI_ARRIVED || e->kind == MIDI_GONE)
        SDL_AtomicAdd(&m->connected, e->kind == MIDI_ARRIVED ? 1 : -1);
    const unsigned head = (unsigned)SDL_AtomicGet(&m->head);
    if (head - (unsigned)SDL_AtomicGet(&m->tail) >= MIDI_QUEUE) {
        SDL_AtomicSet(&m->lost, 1);
        return;
    }
    m->queue[head & (MIDI_QUEUE - 1u)] = *e;
    SDL_AtomicSet(&m->head, (int)(head + 1u));
}

int midi_in_take(midi_in *m, midi_event *e)
{
    const unsigned tail = (unsigned)SDL_AtomicGet(&m->tail);
    if (tail != (unsigned)SDL_AtomicGet(&m->head)) {
        *e = m->queue[tail & (MIDI_QUEUE - 1u)];
        SDL_AtomicSet(&m->tail, (int)(tail + 1u));
        return 1;
    }
    if (SDL_AtomicSet(&m->lost, 0))
        printf("midi: some events are missing in this log; they were played\n");
    return 0;
}

/* ---- The thread -------------------------------------------------------------------- */

static int SDLCALL work(void *user)
{
    midi_in *m = user;
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH); /* below the sound; where that is refused it goes on as it is */
    midi_sys_run(m);
    SDL_AtomicSet(&m->over, 1);
    return 0;
}

void midi_in_start(midi_in *m, int audio_too)
{
    if (!midi_sys_present()) {
        printf("midi: keyboards are not supported on this system\n");
        return;
    }
    m->ports.audio_too = audio_too;
    printf("midi: listening for keyboards; devices that also play sound are %s\n",
           audio_too ? "listened to as well" : "ignored");
    m->thread = SDL_CreateThread(work, "midi", m);
    if (!m->thread)
        printf("midi: no thread (%s), no keyboards\n", SDL_GetError());
}

int midi_in_stop(midi_in *m)
{
    if (!m->thread)
        return 1;
    SDL_AtomicSet(&m->quit, 1);
    midi_sys_wake();
    for (int i = 0; i < 100 && !SDL_AtomicGet(&m->over); ++i)
        SDL_Delay(10);
    const int over = SDL_AtomicGet(&m->over);
    if (over) {
        SDL_WaitThread(m->thread, NULL);
    } else { /* a driver that hangs must not keep the app from closing */
        printf("midi: a device does not answer, left behind\n");
        SDL_DetachThread(m->thread);
    }
    m->thread = NULL;
    return over;
}

int midi_in_quitting(midi_in *m)
{
    return SDL_AtomicGet(&m->quit) != 0;
}

/* Does what is due, and says when the next is: that or until_us, 0 = never. */
static uint64_t next_due(midi_in *m, uint64_t until_us)
{
    const uint64_t due = m->tick ? m->tick(m->user, clock_us()) : 0u;
    return due && (!until_us || due < until_us) ? due : until_us;
}

int midi_in_wait_ms(midi_in *m, uint64_t until_us)
{
    until_us = next_due(m, until_us);
    const uint64_t now = clock_us();
    return !until_us ? -1 : until_us > now ? (int)((until_us - now + 999u) / 1000u) : 0;
}

void midi_in_message(midi_in *m, int slot, uint64_t t_us, uint8_t status, uint8_t a, uint8_t b)
{
    midi_event e;
    memset(&e, 0, sizeof e);
    e.t_us = t_us;
    e.keyboard = m->ports.port[slot].keyboard;
    if (e.keyboard && midi_message(status, a, b, &e))
        midi_in_emit(m, &e);
}

static void tell(midi_in *m, int kind, uint16_t keyboard)
{
    midi_event e;
    memset(&e, 0, sizeof e);
    e.t_us = clock_us();
    e.kind = (uint8_t)kind;
    e.keyboard = keyboard;
    midi_in_emit(m, &e);
}

int midi_in_found(midi_in *m, const midi_found *f, int n)
{
    midi_port_change c[2 * MIDI_PORTS_MAX];
    const int count = midi_ports_look(&m->ports, f, n, c);
    for (int i = 0; i < count; ++i) {
        const int slot = c[i].slot;
        const midi_found *is = &m->ports.port[slot].is;
        const char *why;
        switch (c[i].todo) {
        case PORT_TO_CLOSE:
            midi_sys_close(slot);
            tell(m, MIDI_GONE, c[i].keyboard);
            printf("midi: keyboard %u %s: %s\n", (unsigned)c[i].keyboard, c[i].gone ? "is gone" : "is let go of",
                   m->name[slot]);
            break;
        case PORT_LEFT_ALONE:
            printf("midi: ignored, it also plays sound: %s (midi_audio_devices = 1 or --midi-audio-devices "
                   "listens to it)\n", is->name);
            tell(m, MIDI_IGNORED, 0);
            break;
        default:
            why = midi_sys_open(slot, is);
            if (why) {
                midi_ports_refused(&m->ports, slot);
                if (!c[i].again)
                    printf("midi: cannot listen to %s (%s), trying again every few seconds\n", is->name, why);
                break;
            }
            midi_ports_opened(&m->ports, slot);
            SDL_strlcpy(m->name[slot], is->name, sizeof m->name[slot]);
            printf("midi: keyboard %u: %s%s\n", (unsigned)m->ports.port[slot].keyboard, is->name,
                   is->audio ? " (it also plays sound)" : "");
            tell(m, MIDI_ARRIVED, m->ports.port[slot].keyboard);
            break;
        }
    }
    return midi_ports_any_refused(&m->ports);
}

/* ---- Scripts --------------------------------------------------------------------------- */

#define PLAY_LOOK_MS 20 /* the main thread can give this one something to do: look at least so often */

static void play_line(midi_in *m, midi_parser *p, uint64_t t_us, const uint8_t *bytes, int n)
{
    midi_event e;
    memset(&e, 0, sizeof e);
    e.t_us = t_us;
    if (!m->ports.port[0].keyboard) {
        if (!n)
            return;
        midi_ports_opened(&m->ports, 0);
        memset(p, 0, sizeof *p);
        e.kind = MIDI_ARRIVED;
        e.keyboard = m->ports.port[0].keyboard;
        midi_in_emit(m, &e);
        printf("midi: keyboard %u: from the script\n", (unsigned)e.keyboard);
    }
    e.keyboard = m->ports.port[0].keyboard;
    if (!n) {
        e.kind = MIDI_GONE;
        midi_in_emit(m, &e);
        m->ports.port[0].keyboard = 0;
        printf("midi: keyboard %u is gone: from the script\n", (unsigned)e.keyboard);
    }
    for (int i = 0; i < n; ++i)
        if (midi_parse(p, bytes[i], &e))
            midi_in_emit(m, &e);
}

/* Does what is due and waits a little, at most until until_us (0 = for the next that is due). Where the clock
 * goes by the sound, that goes no further than the next thing to do here, nor far before the next look. */
static void play_wait(midi_in *m, uint64_t until_us)
{
    const uint64_t now = clock_us(), look = now + 1000u * PLAY_LOOK_MS;
    const uint64_t due = next_due(m, until_us), next = due > now && due < look ? due : look;
    clock_hold_at(CLOCK_MIDI, next);
    const uint64_t ms = due && due <= now ? 0u : (next - now) / 1000u;
    SDL_Delay(ms > 1u ? (Uint32)ms - 1u : 0u); /* the last ms awake */
}

/* The bytes of a script's line and its time, or -1: not a line of a keyboard. */
static int read_line(const char *line, double *ms, uint8_t bytes[MIDI_LINE_BYTES])
{
    char what[512];
    const int n = sscanf(line, " %lf %511[^\r\n]", ms, what) == 2 ? midi_line(what, bytes) : -1;
    return *ms >= 0.0 && *ms <= 1.0e9 ? n : -1; /* not a number is out as well */
}

int midi_in_scripted(const char *path)
{
    char line[600];
    uint8_t bytes[MIDI_LINE_BYTES];
    double ms = 0.0;
    int found = 0;
    FILE *f = fopen(path, "r");
    while (f && !found && fgets(line, sizeof line, f))
        found = read_line(line, &ms, bytes) >= 0;
    if (f)
        fclose(f);
    return found;
}

static int SDLCALL play(void *user)
{
    midi_in *m = user;
    midi_parser p;
    char line[600];
    uint8_t bytes[MIDI_LINE_BYTES];
    double ms = 0.0;
    FILE *f = fopen(m->script, "r");
    SDL_SetThreadPriority(SDL_THREAD_PRIORITY_HIGH);
    memset(&p, 0, sizeof p);
    while (f && !midi_in_quitting(m) && fgets(line, sizeof line, f)) {
        const int n = read_line(line, &ms, bytes);
        if (n < 0)
            continue;
        const uint64_t at = m->script_us + (uint64_t)(1000.0 * ms);
        while (!midi_in_quitting(m) && clock_us() < at)
            play_wait(m, at);
        play_line(m, &p, at, bytes, n);
    }
    while (!midi_in_quitting(m))
        play_wait(m, 0);
    clock_let_go(CLOCK_MIDI);
    if (f)
        fclose(f);
    SDL_AtomicSet(&m->over, 1);
    return 0;
}

void midi_in_play(midi_in *m, const char *path, uint64_t start_us)
{
    SDL_strlcpy(m->script, path, sizeof m->script);
    m->script_us = start_us;
    clock_hold_at(CLOCK_MIDI, start_us);
    m->thread = SDL_CreateThread(play, "midi", m);
    if (!m->thread)
        clock_let_go(CLOCK_MIDI);
}
