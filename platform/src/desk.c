#include "desk.h"

#include <string.h>

void desk_init(desk *d, melody_hold *buttons)
{
    d->buttons = buttons;
    d->lock = SDL_CreateMutex();
    if (!d->lock)
        printf("midi: no lock (%s), keyboards stay off\n", SDL_GetError());
}

void desk_close(desk *d)
{
    SDL_DestroyMutex(d->lock);
    d->lock = NULL;
}

void desk_lock(desk *d) { if (d->lock) SDL_LockMutex(d->lock); }
void desk_unlock(desk *d) { if (d->lock) SDL_UnlockMutex(d->lock); }

int desk_post(desk *d, const sc_cmd *c)
{
    int ok = 1;
    desk_lock(d);
    if (d->audio && !late_post(&d->late, d->audio->engine, c)) {
        ++d->failures;
        ok = 0;
    }
    desk_unlock(d);
    return ok;
}

uint32_t desk_failures(desk *d)
{
    desk_lock(d);
    const uint32_t n = d->failures;
    desk_unlock(d);
    return n;
}

static void flush(desk *d)
{
    if (d->audio)
        late_flush(&d->late, d->audio->engine);
}

static desk_line *add_line(desk *d)
{
    if (d->lines == DESK_LINES) { /* nobody reads them: the oldest goes */
        d->first = (d->first + 1) % DESK_LINES;
        --d->lines;
    }
    desk_line *l = &d->line[(d->first + d->lines++) % DESK_LINES];
    memset(l, 0, sizeof *l);
    l->posted_us = clock_us();
    return l;
}

void desk_note(desk *d, int on, uint8_t seat, uint8_t pitch, uint16_t velocity, uint64_t t_us)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = on ? SC_CMD_NOTE_ON : SC_CMD_NOTE_OFF;
    c.u.live.seat = seat;
    c.u.live.pitch = pitch;
    c.u.live.velocity = on ? velocity : 0;
    desk_lock(d);
    if (d->audio)
        c.frame = audio_note_frame(d->audio, t_us);
    desk_post(d, &c);
    desk_line *l = add_line(d);
    l->kind = DESK_NOTE;
    l->on = on != 0;
    l->seat = seat;
    l->pitch = pitch;
    l->velocity = c.u.live.velocity;
    l->t_us = t_us;
    l->frame = c.frame;
    desk_unlock(d);
}

static int button_sounds(const desk *d, uint8_t seat, uint8_t pitch)
{
    for (int i = 0; i < MELODY_SLOTS; ++i)
        if (d->buttons->on[i] && d->buttons->seat[i] == seat && d->buttons->pitch[i] == pitch)
            return 1;
    for (int i = 0; i < DESK_FACES; ++i)
        if (d->face[i].on && d->face[i].seat == seat && d->face[i].pitch == pitch)
            return 1;
    return 0;
}

int desk_holds(const desk *d, uint8_t seat, uint8_t pitch)
{
    return button_sounds(d, seat, pitch) || midi_keys_sounds(&d->keys, seat, pitch);
}

void desk_face_off(desk *d, int i, uint64_t t_us)
{
    desk_lock(d);
    desk_face_note *f = &d->face[i];
    if (f->on) {
        f->on = 0;
        if (!desk_holds(d, f->seat, f->pitch))
            desk_note(d, 0, f->seat, f->pitch, 0, t_us);
    }
    desk_unlock(d);
}

void desk_face_on(desk *d, int i, uint8_t seat, uint8_t pitch, uint16_t velocity, uint64_t t_us)
{
    desk_lock(d);
    desk_face_off(d, i, t_us);
    d->face[i].on = 1;
    d->face[i].seat = seat;
    d->face[i].pitch = pitch;
    desk_note(d, 1, seat, pitch, velocity, t_us);
    desk_unlock(d);
}

static void chord_check(desk *d, uint64_t now_us)
{
    uint64_t pressed = 0;
    hand_news news;
    while ((news = chord_hand_step(&d->hand, &d->keys, d->scene.key_root, d->scene.key_mode, &d->scene.beat, now_us,
                                   &pressed)) != HAND_SAME) {
        sc_cmd c;
        memset(&c, 0, sizeof c);
        if (news == HAND_HOLD) {
            c.type = SC_CMD_HOLD_CHORD;
            memcpy(c.u.hold.h, d->hand.now.h, sizeof c.u.hold.h);
            c.u.hold.key_root = d->hand.now.key_root;
            c.u.hold.key_mode = d->hand.now.key_mode;
            c.u.hold.late_ms = SC_LATE_MS;
            if (pressed && d->audio)
                c.u.hold.pressed = audio_frame_at(d->audio, pressed);
            desk_post(d, &c);
        } else if (news == HAND_RELEASE) {
            c.type = SC_CMD_RELEASE_CHORD;
            desk_post(d, &c);
        }
        ++d->hand_serial;
        desk_line *l = add_line(d);
        l->kind = (uint8_t)(news == HAND_HOLD ? DESK_HOLD : news == HAND_RELEASE ? DESK_RELEASE : DESK_LOST);
        l->t_us = pressed;
        l->chord = d->hand.now;
        l->keys = news == HAND_LOST ? midi_keys_peek(&d->keys) : d->hand.keys;
    }
}

void desk_event(void *desk_, const midi_event *e)
{
    desk *d = desk_;
    midi_note n[MIDI_NOTES_MAX];
    desk_lock(d);
    chord_check(d, e->t_us); /* what was due before it */
    if (!(d->scene.deaf && e->kind == MIDI_ON)) {
        const int count = midi_keys_event(&d->keys, e, d->scene.lead, d->scene.octave, n);
        for (int i = 0; i < count; ++i)
            if (n[i].on || !button_sounds(d, n[i].seat, n[i].pitch))
                desk_note(d, n[i].on, n[i].seat, n[i].pitch, n[i].velocity, e->t_us);
        chord_check(d, e->t_us);
    }
    desk_unlock(d);
}

uint64_t desk_tick(void *desk_, uint64_t now_us)
{
    desk *d = desk_;
    desk_lock(d);
    flush(d);
    chord_check(d, now_us);
    const uint64_t due = chord_hand_due(&d->hand, &d->keys, &d->scene.beat);
    desk_unlock(d);
    return due;
}

void desk_let_go(desk *d)
{
    midi_event e;
    memset(&e, 0, sizeof e);
    e.t_us = clock_us();
    e.kind = MIDI_LET_GO;
    desk_event(d, &e);
}

void desk_set_scene(desk *d, const desk_scene *s)
{
    desk_lock(d);
    d->scene = *s;
    flush(d);
    desk_unlock(d);
}

int desk_take_line(desk *d, desk_line *out)
{
    int got = 0;
    desk_lock(d);
    if (d->lines) {
        *out = d->line[d->first];
        d->first = (d->first + 1) % DESK_LINES;
        --d->lines;
        got = 1;
    }
    desk_unlock(d);
    return got;
}
