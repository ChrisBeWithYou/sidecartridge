/* Engine lifecycle, command handling, render loop, mix, limiter and stats. */
#include "sc_internal.h"
#include "sc_sampler.h"
#include "sc_arp.h"
#include "sc_chip.h"
#include "sc_fpu.h"

#include <math.h>
#include <string.h>

#define ENGINE_ALIGN   64u
#define LIMIT_CEILING  0.95f   /* the limiter never lets a sample past this */
#define LIMIT_RELEASE_S 0.08f
#define SIDE_RELEASE_S 0.03f   /* the width comes back sooner than the level: see master() */
#define GAIN_GLIDE_S   0.01f
#define LIVE_GAIN      0.25f   /* seat gain for live notes before any song */

static bool config_ok(const sc_config *cfg)
{
    return cfg && cfg->sample_rate >= 8000u && cfg->sample_rate <= 192000u &&
           cfg->max_block >= 1u && cfg->max_block <= 65536u;
}

size_t sc_engine_size(const sc_config *cfg)
{
    if (!config_ok(cfg))
        return 0;
    /* sizeof(sc_engine) is a multiple of its alignment, so the floats behind it are aligned */
    return sizeof(sc_engine) + ENGINE_ALIGN +
           (sc__echo_floats(cfg->sample_rate) + sc__ens_floats(cfg->sample_rate) +
            sc__room_floats(cfg->sample_rate) + sc__tape_floats(cfg->sample_rate)) * sizeof(float);
}

sc_engine *sc_engine_init(void *mem, size_t size, const sc_config *cfg)
{
    if (!mem || !config_ok(cfg) || size < sc_engine_size(cfg))
        return NULL;
    uintptr_t p = ((uintptr_t)mem + (ENGINE_ALIGN - 1u)) & ~(uintptr_t)(ENGINE_ALIGN - 1u);
    sc_engine *e = (sc_engine *)p;
    memset(e, 0, sizeof *e);
    sc__sampler_touch();

    e->magic = SC_ENGINE_MAGIC;
    e->sample_rate = cfg->sample_rate;
    e->max_block = cfg->max_block;
    e->lookahead = ((int64_t)cfg->sample_rate * SC_LOOKAHEAD_MS + 999) / 1000;
    e->lim_env = 0.0f;
    e->lim_release = 1.0f - 1.0f / (LIMIT_RELEASE_S * (float)cfg->sample_rate);
    e->side_release = 1.0f - 1.0f / (SIDE_RELEASE_S * (float)cfg->sample_rate);
    e->gain_step = 1.0f / (GAIN_GLIDE_S * (float)cfg->sample_rate);

    sc_cmd_ring_init(&e->cmds);
    sc_stats_box_init(&e->stats_box);
    sc_voice_pool_init(&e->pool, cfg->sample_rate);
    sc_queue_clear(&e->queue);
    float *lines = (float *)(void *)(e + 1);
    sc__echo_init(&e->echo, lines, cfg->sample_rate, e->gain_step);
    sc__side_init(&e->side[0], cfg->sample_rate);
    sc__side_init(&e->side[1], cfg->sample_rate);
    lines += sc__echo_floats(cfg->sample_rate);
    sc__ens_init(&e->ens, lines, cfg->sample_rate);
    lines += sc__ens_floats(cfg->sample_rate);
    sc__room_init(&e->room, lines, cfg->sample_rate);
    lines += sc__room_floats(cfg->sample_rate);
    sc__noise_make(e->noise);
    sc__tape_init(&e->tape, lines, e->noise, cfg->sample_rate);
    sc__vinyl_init(&e->vinyl, e->noise, cfg->sample_rate);
    sc__tone_init(&e->tone, cfg->sample_rate);
    sc__shape_init(&e->shape, cfg->sample_rate);
    e->print.mix_mask = 0xFFu;
    atomic_init(&e->played.count, 0u);
    e->print.base_slot = 0xFFu;
    sc__live_clear(e);

    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat_mix *m = &e->mix[i];
        m->gain = 0.0f;
        m->character = 0xFFu; /* forces initialisation on first use */
        m->capi = NULL;
    }
    return e;
}

bool sc_engine_post(sc_engine *e, const sc_cmd *cmd)
{
    if (!e || !cmd)
        return false;
    return sc_cmd_ring_push(&e->cmds, cmd);
}

void sc__engine_debug_offset(sc_engine *e, uint8_t seat, int32_t offset_frames)
{
    if (e && seat < SC_MAX_SEATS)
        e->debug_offset[seat] = offset_frames;
}

/* ---- Seat state ------------------------------------------------------------ */

static const sc_patch *seat_patch(sc_engine *e, uint8_t seat, sc_patch *fallback)
{
    if (e->has_song)
        return &e->songs[e->play_slot].seats[seat].patch;
    sc__default_patch(fallback, sc__default_role(seat));
    return fallback;
}

/* The role whose voice the seat plays, for note_on. */
static uint8_t voice_role(const sc_engine *e, uint8_t seat)
{
    if (e->slice.effect)
        return e->slice.effect;
    return e->has_song ? sc_seat_voice(&e->songs[e->play_slot].seats[seat])
                       : sc__default_role(seat);
}

/* A drum has a place of its own, any other note the one it has in its chord. */
static int8_t note_place(const sc_engine *e, uint8_t seat, uint8_t pitch, int8_t in_chord)
{
    const uint8_t role = e->has_song ? e->songs[e->play_slot].seats[seat].role
                                     : sc__default_role(seat);
    return role == SC_SEAT_DRUMS ? sc__drum_place(pitch) : in_chord;
}

static bool seat_hardware(const sc_engine *e, uint8_t seat)
{
    return e->has_song && sc__hardware(&e->songs[e->play_slot], seat);
}

static uint8_t seat_cap(const sc_engine *e, uint8_t seat)
{
    return e->has_song ? e->songs[e->play_slot].seats[seat].voice_cap : 0u;
}

static uint8_t resolve_character(const sc_patch *patch)
{
    uint8_t c = patch->character;
    if (c == SC_CHAR_NATIVE) {
        const sc_engine_api *api = sc_engine_api_get(patch->engine);
        c = api ? api->native_character : (uint8_t)SC_CHAR_CLEAN;
    }
    if (c == SC_CHAR_NATIVE || !sc_character_api_get(c))
        c = SC_CHAR_CLEAN;
    return c;
}

static void sync_seats(sc_engine *e)
{
    for (uint8_t p = 0; p < SC_MAX_SEATS; ++p) {
        sc_patch tmp;
        uint8_t c = resolve_character(seat_patch(e, p, &tmp));
        sc_seat_mix *m = &e->mix[p];
        if (c != m->character) {
            m->character = c;
            m->capi = sc_character_api_get(c);
            memset(&m->cstate, 0, sizeof m->cstate);
            m->capi->init(m->cstate.bytes, e->sample_rate);
            m->side_on = 0;
            m->at_rest = 0;
            m->hardware = 0; /* as init() leaves it */
        }
        const bool on = seat_hardware(e, p);
        if (on != (m->hardware != 0)) {
            m->hardware = on ? 1u : 0u;
            m->at_rest = 0;
            if (m->capi->set_hardware) {
                m->capi->set_hardware(m->cstate.bytes, on);
                if (m->side_on)
                    m->capi->set_hardware(m->sstate.bytes, on);
            }
        }
    }
}

/* After a song becomes audible, push its macros to the voices still sounding. */
static void push_macros(sc_engine *e)
{
    for (int i = 0; i < SC_MAX_VOICES; ++i) {
        sc_voice *v = &e->pool.voices[i];
        if (!v->active || v->seat >= SC_MAX_SEATS)
            continue;
        const sc_patch *patch = &e->songs[e->play_slot].seats[v->seat].patch;
        if (patch->engine != v->engine)
            continue;
        for (uint8_t k = 0; k < SC_MACROS; ++k)
            v->api->set_macro(v->state.bytes, k, patch->macros[k]);
    }
}

static void release_voices(sc_engine *e, bool sequenced, bool live)
{
    for (int i = 0; i < SC_MAX_VOICES; ++i) {
        sc_voice *v = &e->pool.voices[i];
        if (!v->active)
            continue;
        if ((v->live && live) || (!v->live && sequenced))
            sc_voice_release(&e->pool, v);
    }
}

static float seat_target_gain(const sc_engine *e, int p);
static float seat_target_send(const sc_engine *e, int p);
static float seat_target_room(const sc_engine *e, int p);
static float target_width(const sc_engine *e);

/* The repeats of hardware mode follow the song's width, those in the lines and those still to be sent. */
static void refit_repeats(sc_engine *e)
{
    const float by = e->has_song ? sc__echo_refit(&e->echo, &e->songs[e->play_slot]) : 1.0f;
    for (int p = 0; by != 1.0f && p < SC_MAX_SEATS; ++p)
        e->mix[p].answer *= by;
}

/* A seat that holds no voice takes its new gain at once: nothing is sounding, so
 * nothing can click. Called when a song is adopted while stopped, so the first loop
 * after PLAY is not shaped by a glide from the previous gain. */
static void snap_idle_gains(sc_engine *e)
{
    uint8_t busy[SC_MAX_SEATS] = { 0 };
    bool any = false;
    for (int i = 0; i < SC_MAX_VOICES; ++i) {
        const sc_voice *v = &e->pool.voices[i];
        if (v->active && v->seat < SC_MAX_SEATS)
            busy[v->seat] = 1;
        any = any || v->active;
    }
    refit_repeats(e);
    if (!any && !sc__echo_ringing(&e->echo) && !sc__room_ringing(&e->room)) {
        e->width = target_width(e);
        sc__medium_idle(&e->tape.m);
        sc__medium_idle(&e->vinyl.m);
    }
    for (int p = 0; p < SC_MAX_SEATS; ++p)
        if (!busy[p]) {
            e->mix[p].gain = seat_target_gain(e, p);
            e->mix[p].send = seat_target_send(e, p);
            e->mix[p].room = seat_target_room(e, p);
            if (e->has_song) {
                sc_place at;
                sc__seat_place(&e->songs[e->play_slot], p, &at);
                e->mix[p].pan = at.pan;
                e->mix[p].spread = at.spread;
                e->mix[p].hard = at.hard;
                e->mix[p].answer = at.answer;
            }
            sc__ens_idle(&e->ens, p);
            sc__tone_idle(&e->tone, p);
        }
}

void sc__engine_snap_gains(sc_engine *e)
{
    snap_idle_gains(e);
}

void sc__engine_release(sc_engine *e)
{
    release_voices(e, true, true);
}

void sc__engine_cut(sc_engine *e)
{
    for (int i = 0; i < SC_MAX_VOICES; ++i) {
        e->pool.voices[i].active = 0;
        e->pool.voices[i].off_frame = INT64_MAX;
    }
    for (int p = 0; p < SC_MAX_SEATS; ++p)
        e->mix[p].character = 0xFFu; /* initialised again before its next use */
    e->lim_env = e->lim_narrow = 0.0f;
    sc__side_clear(&e->side[0]);
    sc__side_clear(&e->side[1]);
    sc__echo_clear(&e->echo);
    sc__ens_clear(&e->ens);
    sc__room_clear(&e->room);
    sc__tone_clear(&e->tone);
    sc__shape_clear(&e->shape);
    sc__tape_clear(&e->tape);
    sc__vinyl_clear(&e->vinyl);
    sc_queue_clear(&e->queue);
}

/* The song the generator has taken ahead of its bar line, if any, is the song now: that line does not
 * come any more. */
static void settle_taken(sc_engine *e)
{
    if (!e->marker_pending)
        return;
    e->play_slot = e->gen.slot;
    e->marker_pending = 0;
    e->song_serial++;
    sc__ui_song(e, e->cursor);
    push_macros(e);
}

void sc__engine_settle_songs(sc_engine *e)
{
    settle_taken(e);
    if (e->pending) {
        sc_gen_adopt_now(e, e->pending);
        e->pending = NULL;
        push_macros(e);
        snap_idle_gains(e);
    }
}

/* ---- Commands -------------------------------------------------------------- */

static void handle_command(sc_engine *e, const sc_cmd *c)
{
    if (c->type == SC_CMD_NOTE_ON || c->type == SC_CMD_NOTE_OFF || c->type == SC_CMD_ALL_NOTES_OFF)
        sc__played_command(e, c);

    switch (c->type) {
    case SC_CMD_PLAY:
        if (!e->has_song)
            break;
        sc__live_settle(e);
        sc__print_leave(e, SC_PRINT_OFF);
        release_voices(e, true, false);
        settle_taken(e); /* one that still waits comes in with the first bar (sc_gen_run) */
        sc_gen_start(e, e->cursor);
        e->playing = 1;
        sc__ui_note(e, SC_UI_TRANSPORT, 0, 1, 0, e->cursor, 0);
        sc__hold_start(e, e->cursor);
        break;

    case SC_CMD_STOP:
        sc__live_settle(e);
        sc__hold_stop(e);
        e->playing = 0;
        e->gen.running = 0;
        sc__ui_note(e, SC_UI_TRANSPORT, 0, 0, 0, e->cursor, 0);
        sc_queue_clear(&e->queue);
        sc__print_leave(e, SC_PRINT_OFF);
        release_voices(e, true, false);
        sc__engine_settle_songs(e);
        break;

    case SC_CMD_PRINT:
        if (e->has_song) {
            sc__live_settle(e);
            sc__print_request(e, &c->u.print, -1);
        }
        break;

    case SC_CMD_SEAT_MUTE:
    case SC_CMD_FILL:
    case SC_CMD_LIVE_RESET:
        sc__live_command(e, c);
        if (c->type == SC_CMD_LIVE_RESET)
            sc__hold_command(e, c); /* lets go of the chord as well */
        break;

    case SC_CMD_HOLD_CHORD:
    case SC_CMD_RELEASE_CHORD:
        sc__hold_command(e, c);
        break;

    case SC_CMD_SONG:
        if (!c->u.song)
            break;
        if (!e->has_song || (!e->playing && !sc__printing(e))) {
            sc_gen_adopt_now(e, c->u.song);
            e->pending = NULL;
            push_macros(e);
            snap_idle_gains(e);
        } else {
            /* replaces any song still waiting; if that one was to start from the top, so is this */
            e->pending_top = c->from_top || (e->pending && e->pending_top);
            e->pending = c->u.song;
        }
        break;

    case SC_CMD_NOTE_ON: {
        uint8_t seat = c->u.live.seat < SC_MAX_SEATS ? c->u.live.seat : 0;
        uint8_t pitch = c->u.live.pitch > 127 ? 127 : c->u.live.pitch;
        if (c->u.live.velocity == 0) { /* velocity zero means note off */
            sc__live_unhold(e, seat, pitch);
            for (int i = 0; i < SC_MAX_VOICES; ++i) {
                sc_voice *v = &e->pool.voices[i];
                if (v->active && v->live && !v->released && v->seat == seat &&
                    v->pitch == pitch)
                    sc_voice_release(&e->pool, v);
            }
            break;
        }
        if (!sc__live_hold(e, seat, pitch, c))
            sc__engine_live_note(e, seat, pitch, c->u.live.velocity, c->u.live.length_16ths, e->cursor);
        break;
    }

    case SC_CMD_NOTE_OFF: {
        uint8_t seat = c->u.live.seat < SC_MAX_SEATS ? c->u.live.seat : 0;
        sc__live_unhold(e, seat, c->u.live.pitch);
        sc__ui_note(e, SC_UI_NOTE_OFF, seat, c->u.live.pitch, 0, e->cursor, SC_UI_FLAG_LIVE);
        for (int i = 0; i < SC_MAX_VOICES; ++i) {
            sc_voice *v = &e->pool.voices[i];
            if (v->active && v->live && !v->released && v->seat == seat &&
                v->pitch == c->u.live.pitch)
                sc_voice_release(&e->pool, v);
        }
        break;
    }

    case SC_CMD_ALL_NOTES_OFF:
        sc__live_unhold(e, SC_MAX_SEATS, 0);
        release_voices(e, !sc__printing(e), true); /* the band's part of a print is the take */
        break;

    default:
        break;
    }
}

void sc__engine_live_note(sc_engine *e, uint8_t seat, uint8_t pitch, uint16_t velocity,
                          uint8_t length_16ths, int64_t frame)
{
    sc_patch tmp;
    const sc_patch *patch = seat_patch(e, seat, &tmp);
    int64_t off = INT64_MAX;
    sc__print_join(e, seat);
    sc__book(e->probe, SC_PART_COMMANDS);
    if (length_16ths && e->has_song)
        off = frame + sc__tick_frames(&e->songs[e->play_slot], e->sample_rate,
                                      (int64_t)length_16ths * SC_TICKS_PER_16);
    sc_voice *v = sc_voice_start(&e->pool, patch, seat, voice_role(e, seat), seat_cap(e, seat), pitch,
                                 velocity, off, true, note_place(e, seat, pitch, 0));
    sc_voice_set_hardware(v, seat_hardware(e, seat));
    sc_voice_set_span(v, voice_role(e, seat), off == INT64_MAX ? 0 : off - frame);
    v->room = sc__drum_room(pitch);
    sc__ui_note(e, SC_UI_NOTE_ON, seat, pitch, velocity, frame, SC_UI_FLAG_LIVE);
    if (e->probe)
        e->probe->starts++;
    sc__book(e->probe, SC_PART_STARTS);
}

/* ---- Rendering ------------------------------------------------------------- */

/* The chord a seat holds on one voice gives way to its next one, however late the players let go: it has
 * one channel for them. */
static void end_arps(sc_engine *e, uint8_t seat, int64_t frame)
{
    for (int i = 0; i < SC_MAX_VOICES; ++i) {
        sc_voice *v = &e->pool.voices[i];
        if (!v->active || v->released || v->seat != seat || !v->arp.count)
            continue;
        sc__ui_chord(e, SC_UI_NOTE_OFF, seat, v->pitch, &v->arp, 0, frame, 0);
        sc_voice_release(&e->pool, v);
    }
}

void sc__engine_play_note(sc_engine *e, const sc_event *ev)
{
    sc__book(e->probe, SC_PART_EVENTS);
    if (ev->arp.count)
        end_arps(e, ev->seat, ev->frame);
    const sc_patch *patch = &e->songs[e->play_slot].seats[ev->seat].patch;
    if (ev->takes_over)
        sc_voice_hand_over(&e->pool, ev->seat);
    sc_voice *v = sc_voice_start(&e->pool, patch, ev->seat, voice_role(e, ev->seat),
                                 seat_cap(e, ev->seat), ev->pitch, ev->velocity, ev->off_frame, false,
                                 note_place(e, ev->seat, ev->pitch, ev->place));
    sc_voice_set_hardware(v, seat_hardware(e, ev->seat));
    sc_voice_set_arp(v, &ev->arp);
    sc_voice_set_span(v, voice_role(e, ev->seat), ev->off_frame == INT64_MAX ? 0 : ev->off_frame - ev->frame);
    sc_voice_set_glide(v, ev->glide_semis, ev->glide_frames);
    v->room = sc__drum_room(ev->pitch);
    v->grid = ev->grid;
    v->layer = ev->layer;
    sc__ui_chord(e, SC_UI_NOTE_ON, ev->seat, ev->pitch, &ev->arp, ev->velocity, ev->frame, 0);
    if (e->probe)
        e->probe->starts++;
    sc__book(e->probe, SC_PART_STARTS);
}

static void fire_event(sc_engine *e, const sc_event *ev)
{
    if (ev->type == SC_EV_MARKER) {
        e->play_slot = ev->slot;
        e->play_origin = ev->origin;
        e->marker_pending = 0;
        e->song_serial++;
        sc__ui_song(e, ev->frame);
        push_macros(e);
        for (int i = 0; ev->let_go && i < SC_MAX_VOICES; ++i) {
            sc_voice *v = &e->pool.voices[i];
            if (v->active && !v->released && !v->live && (ev->let_go >> v->seat & 1u) && v->off_frame > ev->frame)
                v->off_frame = ev->frame;
        }
        return;
    }
    if (ev->seat < SC_MAX_SEATS && !((ev->layer || sc__holding(e)) && sc__hold_drops(e, ev)) &&
        !sc__live_drops(e, ev))
        sc__engine_play_note(e, ev);
}

/* Adds the voice to the side as far as it stands off the centre, on its way there if it was
 * taken from another note. */
static void place_voice(sc_voice *v, const float *x, float *side, uint32_t len)
{
    uint32_t i = 0;
    for (; i < len && v->move_left > 0; ++i) {
        side[i] -= x[i] * v->place; /* the side is what the left has more of */
        v->place += v->move_step;
        if (--v->move_left == 0)
            v->place = v->place_to;
    }
    for (; i < len; ++i)
        side[i] -= x[i] * v->place;
}

/* Adds a voice to its seat, `side` too unless it is NULL, and to what the drums send to the room
 * unless `kit` is. False once it has reached silence. */
static bool render_voice(sc_engine *e, sc_voice *v, float *buf, float *side, float *kit, uint32_t len)
{
    if (!side && v->move_left) { /* nobody hears it move */
        v->place = v->place_to;
        v->move_left = 0;
    }
    const bool placed = side && (v->place != 0.0f || v->move_left);
    if (!placed && !v->fade_len && !kit && !v->arp.lifted)
        return sc_voice_render(v, e->sample_rate, buf, len);
    float *x = e->fade_buf;
    memset(x, 0, len * sizeof(float));
    bool more = sc_voice_render(v, e->sample_rate, x, len);
    uint32_t n = len;
    if (v->arp.lifted)
        for (uint32_t i = 0; i < len; ++i)
            x[i] *= SC_ARP_LIFT;
    if (v->fade_len) {
        n = len < v->fade_left ? len : v->fade_left;
        const float step = 1.0f / (float)v->fade_len;
        for (uint32_t i = 0; i < n; ++i)
            x[i] *= (float)(v->fade_left - i) * step;
        v->fade_left -= n;
        more = more && v->fade_left > 0;
    }
    for (uint32_t i = 0; i < n; ++i)
        buf[i] += x[i];
    /* What the drums' room is sent: each piece by its own share, taken before the seat's character.
     * The tone is applied to it, the character is not: that would need a second character state for
     * a differently weighted signal, and the room's own low-pass covers most of the difference. */
    if (kit)
        for (uint32_t i = 0; i < n; ++i)
            kit[i] += x[i] * v->room;
    if (placed)
        place_voice(v, x, side, n);
    return more;
}

static float seat_target_gain(const sc_engine *e, int p)
{
    if (!e->has_song)
        return LIVE_GAIN;
    const sc_seat *seat = &e->songs[e->play_slot].seats[p];
    if (seat->muted || !seat->enabled)
        return 0.0f;
    float g = seat->level;
    if (!(g >= 0.0f)) g = 0.0f;
    if (g > 4.0f) g = 4.0f;
    return g;
}

static float seat_target_send(const sc_engine *e, int p)
{
    return e->has_song ? sc__seat_echo(&e->songs[e->play_slot], p) : 0.0f;
}

static float seat_target_room(const sc_engine *e, int p)
{
    return e->has_song ? sc__seat_room(&e->songs[e->play_slot], p) : 0.0f;
}

static float target_width(const sc_engine *e)
{
    if (!e->has_song)
        return 0.0f;
    const uint8_t w = e->songs[e->play_slot].width;
    const float width = w >= 100u ? 1.0f : (float)w / 100.0f;
    return e->slice.len ? width * e->slice.keep : width;
}

/* One frame of a glide. */
static float glide(float v, float target, float step)
{
    if (v < target) { v += step; return v > target ? target : v; }
    v -= step;
    return v < target ? target : v;
}

/* `len` frames of it at once. */
static float glide_on(float v, float target, float step, uint32_t len)
{
    for (uint32_t i = 0; i < len && v != target; ++i)
        v = glide(v, target, step);
    return v;
}

static int64_t loop_frames(const sc_engine *e, const sc_song *song)
{
    return sc__tick_frames(song, e->sample_rate, sc__song_total_ticks(song));
}

/* Where a loop starts: at every slice of a one-shot print, so that a hit is always the same. */
static int64_t loop_origin(const sc_engine *e)
{
    return e->slice.len ? e->slice.from : e->play_origin;
}

/* The filter and dirt of every seat that is mixed: behind its character. */
static void colour(sc_engine *e, int64_t at, uint32_t len, const uint8_t mixed[SC_MAX_SEATS],
                   const uint8_t sided[SC_MAX_SEATS], int kit)
{
    if (!e->has_song)
        return;
    const sc_song *song = &e->songs[e->play_slot];
    int64_t loop = 0; /* worked out once it is needed */
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        /* A filter that is on goes on in silence when its seat leaves the mix: the last voice ends with a
         * span, and where the filter stood when the seat comes back must not depend on that. */
        if (!mixed[p] && !e->tone.seat[p].on)
            continue;
        if (!loop && (song->seats[p].tone || song->tone > 0))
            loop = loop_frames(e, song);
        sc_tone_want want;
        sc__tone_want(song, p, loop, loop_origin(e), &want);
        float *const lane[SC_TONE_LANES] = { e->part_buf[p], sided[p] ? e->side_buf[p] : NULL,
                                             p == kit ? e->kit_buf : NULL };
        sc__tone_process(&e->tone, p, &want, at, lane, len);
    }
}

/* The ensemble of every seat in the print, or of all: between its colour and its level. */
static void thicken(sc_engine *e, int64_t at, uint32_t len, const uint8_t sided[SC_MAX_SEATS])
{
    if (!e->has_song)
        return;
    const sc_song *song = &e->songs[e->play_slot];
    int64_t loop = 0; /* worked out once it is needed */
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        if (!((e->print.mix_mask >> p) & 1u))
            continue;
        if (!loop && song->seats[p].patch.ensemble)
            loop = loop_frames(e, song);
        sc_ens_want want;
        if (sc__hardware(song, p))
            sc__ens_none(&want);
        else
            sc__ens_want(&song->seats[p], loop, loop_origin(e), &want);
        sc__ens_process(&e->ens, p, &want, e->sample_rate, at, e->part_buf[p],
                        sided[p] ? e->side_buf[p] : NULL, len);
    }
}

/* Pump and swell: the last thing before a seat's level. A one-shot stands still. */
static void ride(sc_engine *e, int64_t at, uint32_t len, const uint8_t mixed[SC_MAX_SEATS],
                 const uint8_t sided[SC_MAX_SEATS])
{
    if (!e->has_song)
        return;
    const sc_song *song = &e->songs[e->play_slot];
    float gain[SC_CHUNK];
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        sc_shape_want want;
        sc__shape_want(song, p, e->gen.running && !e->slice.len, &want);
        if (want.runs) {
            sc__shape_song(&e->shape, song, e->song_serial, e->play_slot);
            want.serial = e->song_serial;
            want.slot = e->play_slot;
            want.anchor = (int32_t)(((e->play_origin % e->shape.loop) + e->shape.loop) % e->shape.loop);
            if (song->seats[p].role != SC_SEAT_LEAD)
                want.held = e->hold.now.id;
        }
        if (!sc__shape_gain(&e->shape, song, p, &want, e->part_buf[p], at, gain, len) || !mixed[p])
            continue;
        for (uint32_t i = 0; i < len; ++i)
            e->part_buf[p][i] *= gain[i];
        for (uint32_t i = 0; sided[p] && i < len; ++i)
            e->side_buf[p][i] *= gain[i];
    }
}

/* From the mix to the output: gain, width, limiter, peaks. `wide`: side_out holds something.
 *
 * SC_OUTPUT_GAIN comes in here, behind everything that makes sound and ahead of the limiter. Earlier, it
 * would drive tape and record harder than they are tuned for and leave their noise, which has a level of its
 * own, 6 dB lower against the band; echo and room would have to be raised as well. Later, nothing would hold
 * the peaks. The middle, the side (a seat wired to one speaker is in it) and the stem all get it, so what
 * they are to each other stays. One-shots do without: they are levelled by their own rule
 * (sc_print_file.c) to what the output holds already.
 *
 * The limiter has two steps. The first is the mono one: instant attack, smooth release, set by
 * the middle and applied to the middle and the side alike, so to both channels. Only if a channel
 * would still go past the ceiling the side gives way, again to both channels alike: a mix driven
 * too hot gets narrower, it never leans over, and its mono sum stays what it was. A drum at the ceiling
 * leaves the side no room at all, so the band is mono for that moment; the width then comes back at a rate
 * of its own, faster than the level, or it would shut and open for a quarter of a second at every kick. */
static void master(sc_engine *e, float *out, uint32_t len, bool wide, bool solo, float peak[SC_CHANNELS])
{
    const float ceiling = LIMIT_CEILING, drive = e->slice.len ? 1.0f : SC_OUTPUT_GAIN;
    const float rel = e->lim_release, side_rel = e->side_release, step = e->gain_step;
    const float width_to = target_width(e);
    float env = e->lim_env, narrow = e->lim_narrow, width = e->width;
    float pl = peak[0], pr = peak[1];

    for (uint32_t i = 0; i < len; ++i) {
        float m = e->mid_out[0][i] * drive, stem = solo ? e->mid_out[1][i] * drive : 0.0f;
        float gain = 1.0f;
        float a = fabsf(m);
        env *= rel;
        if (a > env)
            env = a;
        if (env > ceiling) {
            gain = ceiling / env;
            stem *= gain; /* the mix's limiter, so that stems add up to it */
            m *= gain;
            if (m > ceiling) m = ceiling;   /* rounding guard */
            if (m < -ceiling) m = -ceiling;
        }
        if (!wide) {
            if (solo)
                m = stem;
            const float am = fabsf(m);
            if (am > pl) pl = am;
            if (am > pr) pr = am;
            out[2 * i] = m;
            out[2 * i + 1] = m;
            continue;
        }

        if (width != width_to)
            width = glide(width, width_to, step);
        gain *= width * drive;
        const float s = e->side_out[0][i] * gain;
        const float room = ceiling - fabsf(m), as = fabsf(s);
        narrow *= side_rel;
        if (as > room && 1.0f - room / as > narrow)
            narrow = 1.0f - room / as;
        const float keep = 1.0f - narrow;
        float l = m + s * keep, r = m - s * keep;
        if (l > ceiling) l = ceiling;
        if (l < -ceiling) l = -ceiling;
        if (r > ceiling) r = ceiling;
        if (r < -ceiling) r = -ceiling;
        if (solo) {
            const float t = e->side_out[1][i] * gain * keep;
            l = stem + t;
            r = stem - t;
        }
        if (fabsf(l) > pl) pl = fabsf(l);
        if (fabsf(r) > pr) pr = fabsf(r);
        out[2 * i] = l;
        out[2 * i + 1] = r;
    }
    e->lim_env = env;
    e->lim_narrow = wide ? narrow : 0.0f;
    e->width = width;
    peak[0] = pl;
    peak[1] = pr;
}

/* Adds the return of the room to the mix. */
static void reflect(sc_engine *e, uint32_t len, bool fed, bool wide, int kit)
{
    const uint8_t solo = e->print.solo;
    if (!e->has_song)
        return;
    sc__room_sync(&e->room, &e->songs[e->play_slot], e->sample_rate, solo != 0);
    const sc_room_job job = { len, fed, solo != 0, kit >= 0 && ((solo >> kit) & 1u), wide,
                              kit >= 0 ? e->part_buf[kit] : NULL };
    if (!sc__room_process(&e->room, &job))
        return;
    for (int k = 0; k < (solo ? 2 : 1); ++k) {
        for (uint32_t i = 0; i < len; ++i)
            e->mid_out[k][i] += e->room.wet[k][i] * SC_MIX_CENTRE;
        for (uint32_t i = 0; wide && i < len; ++i)
            e->side_out[k][i] += e->room.side[k][i] * SC_MIX_CENTRE;
    }
}

/* The whole mix through tape and record, in this order: behind the low cut of the side. */
static void play_back(sc_engine *e, int64_t at, uint32_t len, bool wide)
{
    if (!e->has_song)
        return;
    const sc_song *song = &e->songs[e->play_slot];
    if (!song->tape && !song->vinyl && !e->tape.m.on && !e->vinyl.m.on) {
        e->tape.m.rest = e->vinyl.m.rest = 0; /* something may sound now */
        return;
    }
    const uint8_t solo = e->print.solo;
    /* the band's first seat keeps the noise, unless only a played one is heard */
    int noisy = solo ? sc__medium_noise_seat(song, (uint8_t)(e->print.mix_mask & ~e->print.joined)) : -1;
    if (solo && noisy < 0)
        noisy = sc__medium_noise_seat(song, e->print.mix_mask);
    const int64_t loop = e->slice.len ? e->slice.len : loop_frames(e, song);
    sc_medium_job job;
    memset(&job, 0, sizeof job);
    job.lane[SC_LANE_MID] = e->mid_out[0];
    job.lane[SC_LANE_SIDE] = wide ? e->side_out[0] : NULL;
    job.lane[SC_LANE_STEM] = solo ? e->mid_out[1] : NULL;
    job.lane[SC_LANE_STEM_SIDE] = solo && wide ? e->side_out[1] : NULL;
    job.at = at;
    job.len = len;
    job.loop = (int32_t)loop;
    job.anchor = (int32_t)(((loop_origin(e) % loop) + loop) % loop);
    job.seed = sc__medium_seed(song) + e->slice.number * 0x9E3779B9u; /* number: 0 but in one-shots */
    job.engine = sc__medium_engine(song);
    job.turning = e->slice.len ? e->slice.turning : e->gen.running;
    job.stem_noise = noisy >= 0 && ((solo >> noisy) & 1u);
    job.amount = (float)(song->tape < 100u ? song->tape : 100u) / 100.0f;
    sc__tape_process(&e->tape, &job);
    job.amount = (float)(song->vinyl < 100u ? song->vinyl : 100u) / 100.0f;
    sc__vinyl_process(&e->vinyl, &job);
}

/* The character of a seat that is out of the mix, over silence. True if that left its state as it was: from
 * there on it can stand still, and when it stops makes no difference. */
static bool settle(const sc_character_api *capi, uint8_t *state, float *buf, uint32_t len)
{
    uint8_t was[SC_CHAR_STATE_MAX];
    memcpy(was, state, capi->state_size);
    capi->process(state, buf, len);
    return memcmp(was, state, capi->state_size) == 0;
}

/* `pos`: absolute frame of the first one. */
static void render_span(sc_engine *e, float *out, uint32_t len, int64_t pos, float peak[SC_CHANNELS])
{
    sync_seats(e);
    refit_repeats(e);

    /* Which seats have a side of their own. In a mono mix there is none and nothing below that
     * has to do with it runs. */
    const bool wide = e->width != 0.0f || target_width(e) != 0.0f;
    sc_place to[SC_MAX_SEATS];
    memset(to, 0, sizeof to);
    uint8_t sounding[SC_MAX_SEATS], sided[SC_MAX_SEATS];
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        sc_seat_mix *m = &e->mix[p];
        memset(e->part_buf[p], 0, len * sizeof(float));
        sounding[p] = 0;
        if (e->has_song)
            sc__seat_place(&e->songs[e->play_slot], p, &to[p]);
        if (!wide) {
            m->pan = to[p].pan;
            m->spread = to[p].spread;
            m->hard = to[p].hard;
        }
        sided[p] = (uint8_t)(wide && (m->spread != 0.0f || to[p].spread != 0.0f));
        if (sided[p])
            memset(e->side_buf[p], 0, len * sizeof(float));
        else
            m->side_on = 0;
    }

    /* The drums' own way into the room. It stays open while their room still rings, also when they send
     * nothing any more: they hold its return back as they play, and when that ends must not depend on
     * where a span does. */
    int kit = e->has_song ? sc_song_find_seat(&e->songs[e->play_slot], SC_SEAT_DRUMS) : -1;
    if (kit >= 0 && (!((e->print.mix_mask >> kit) & 1u) ||
                     (e->mix[kit].room == 0.0f && seat_target_room(e, kit) == 0.0f &&
                      e->room.kit.carry == 0)))
        kit = -1;
    if (kit >= 0)
        memset(e->kit_buf, 0, len * sizeof(float));

    /* Voices are summed in the order they started, not by slot. Which slot a note gets
     * depends on what is still fading, so in slot order the rounding of the sum could
     * differ between two passes of the same loop. */
    uint8_t order[SC_MAX_VOICES];
    int active = 0;
    for (int i = 0; i < SC_MAX_VOICES; ++i) {
        if (!e->pool.voices[i].active)
            continue;
        const uint64_t at = e->pool.voices[i].start_order;
        int k = active++;
        for (; k > 0 && e->pool.voices[order[k - 1]].start_order > at; --k)
            order[k] = order[k - 1];
        order[k] = (uint8_t)i;
    }
    if (e->probe) {
        e->probe->spans++;
        e->probe->voice_spans += (uint32_t)active;
    }
    for (int k = 0; k < active; ++k) {
        sc_voice *v = &e->pool.voices[order[k]];
        sounding[v->seat] = 1;
        if (!render_voice(e, v, e->part_buf[v->seat],
                          sided[v->seat] ? e->side_buf[v->seat] : NULL,
                          v->seat == kit ? e->kit_buf : NULL, len)) {
            v->active = 0;
            v->off_frame = INT64_MAX;
        }
    }
    sc__book(e->probe, SC_PART_VOICES);

    /* A seat with no voice, no gain and no gain target contributes nothing. Its last voice ends with a
     * span, and what its character still holds when the seat comes back must not depend on that: so it
     * goes on in silence until nothing in it moves, a second or two, and is then not run at all, which
     * keeps eight seats cheap when few are in use. */
    float target[SC_MAX_SEATS];
    uint8_t mixed[SC_MAX_SEATS];
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        target[p] = seat_target_gain(e, p);
        mixed[p] = (uint8_t)((sounding[p] || target[p] != 0.0f || e->mix[p].gain != 0.0f) &&
                             ((e->print.mix_mask >> p) & 1u));
        sc_seat_mix *m = &e->mix[p];
        if (!mixed[p]) {
            if (!m->at_rest && ((e->print.mix_mask >> p) & 1u)) {
                m->at_rest = settle(m->capi, m->cstate.bytes, e->part_buf[p], len);
                if (sided[p] && m->side_on && !settle(m->capi, m->sstate.bytes, e->side_buf[p], len))
                    m->at_rest = 0;
            }
            continue;
        }
        m->at_rest = 0;
        m->capi->process(m->cstate.bytes, e->part_buf[p], len);
        if (sided[p]) {
            if (!m->side_on) {
                memset(&m->sstate, 0, sizeof m->sstate);
                m->capi->init(m->sstate.bytes, e->sample_rate);
                if (m->hardware && m->capi->set_hardware)
                    m->capi->set_hardware(m->sstate.bytes, true);
                m->side_on = 1;
            }
            m->capi->process(m->sstate.bytes, e->side_buf[p], len);
        }
    }
    sc__book(e->probe, SC_PART_CHARACTER);
    colour(e, pos, len, mixed, sided, kit);
    sc__book(e->probe, SC_PART_TONE);
    thicken(e, pos, len, sided);
    sc__book(e->probe, SC_PART_ENSEMBLE);
    ride(e, pos, len, mixed, sided);
    sc__book(e->probe, SC_PART_SHAPE);

    const float step = e->gain_step;

    /* The room: which seats go into it. The drums have a way of their own. */
    float room_to[SC_MAX_SEATS];
    uint8_t roomy[SC_MAX_SEATS];
    bool room_fed = false;
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        room_to[p] = seat_target_room(e, p);
        roomy[p] = (uint8_t)(mixed[p] && (e->mix[p].room != 0.0f || room_to[p] != 0.0f));
        room_fed = room_fed || (roomy[p] && p != kit);
        if (!roomy[p])
            e->mix[p].room = glide_on(e->mix[p].room, room_to[p], step, len);
    }
    if (kit >= 0 && !roomy[kit]) {
        if (mixed[kit] && e->room.kit.carry > 0)
            memset(e->room.kit_in, 0, len * sizeof(float));
        else
            kit = -1;
    }

    /* The echo: which seats go into it, and the repeats due in this span. A seat out of the
     * mix still glides to its new send, so that nothing depends on how spans are cut. */
    const uint8_t solo = e->print.solo;
    float send_to[SC_MAX_SEATS];
    uint8_t sends[SC_MAX_SEATS];
    bool fed = false, hard = false; /* hard: somebody is wired to one side */
    for (int p = 0; p < SC_MAX_SEATS; ++p) {
        sc_seat_mix *m = &e->mix[p];
        send_to[p] = seat_target_send(e, p);
        sends[p] = (uint8_t)(mixed[p] && (m->send != 0.0f || send_to[p] != 0.0f));
        fed = fed || sends[p];
        if (!mixed[p]) {
            m->send = glide_on(m->send, send_to[p], step, len);
            m->pan = glide_on(m->pan, to[p].pan, step, len);
            m->spread = glide_on(m->spread, to[p].spread, step, len);
            m->hard = glide_on(m->hard, to[p].hard, step, len);
            m->answer = glide_on(m->answer, to[p].answer, step, len);
        }
        hard = hard || (wide && mixed[p] && (m->hard != 0.0f || to[p].hard != 0.0f));
    }
    if (e->has_song)
        sc__echo_sync(&e->echo, &e->songs[e->play_slot], e->sample_rate, solo != 0);
    const bool wet = sc__echo_read(&e->echo, len, solo != 0, wide);
    const bool hard_in = fed && sc__echo_hard(&e->echo), hard_wet = wet && e->echo.hard_out;
    hard = hard || hard_wet;
    sc__book(e->probe, SC_PART_ECHO);

    for (uint32_t i = 0; i < len; ++i) {
        float m = 0.0f, stem = 0.0f, in = 0.0f, in_stem = 0.0f, side = 0.0f, side_stem = 0.0f;
        float to_room = 0.0f, to_room_stem = 0.0f;
        float wired = 0.0f, wired_stem = 0.0f, answer = 0.0f, answer_stem = 0.0f; /* sides, both */
        for (int p = 0; p < SC_MAX_SEATS; ++p) {
            if (!mixed[p])
                continue;
            float g = e->mix[p].gain;
            if (g != target[p]) {
                if (g < target[p]) { g += step; if (g > target[p]) g = target[p]; }
                else               { g -= step; if (g < target[p]) g = target[p]; }
                e->mix[p].gain = g;
            }
            const float x = e->part_buf[p][i] * g;
            m += x;
            const bool heard = solo && ((solo >> p) & 1u);
            if (heard)
                stem += x;
            if (e->mix[p].answer != to[p].answer)
                e->mix[p].answer = glide(e->mix[p].answer, to[p].answer, step);
            if (sends[p]) {
                float s = e->mix[p].send;
                if (s != send_to[p])
                    e->mix[p].send = s = glide(s, send_to[p], step);
                in += x * s;
                if (heard)
                    in_stem += x * s;
                if (hard_in) {
                    answer -= x * s * e->mix[p].answer;
                    if (heard)
                        answer_stem -= x * s * e->mix[p].answer;
                }
            }
            if (roomy[p]) {
                float s = e->mix[p].room;
                if (s != room_to[p])
                    e->mix[p].room = s = glide(s, room_to[p], step);
                if (p == kit) {
                    const float k = e->kit_buf[i] * g * s;
                    e->room.kit_in[i] = fabsf(k) <= 1.0e6f ? k : 0.0f;
                } else {
                    to_room += x * s;
                    if (heard)
                        to_room_stem += x * s;
                }
            }
            if (wide) {
                sc_seat_mix *mx = &e->mix[p];
                if (mx->pan != to[p].pan)
                    mx->pan = glide(mx->pan, to[p].pan, step);
                float y = -x * mx->pan;
                if (sided[p]) { /* a seat that stands aside has less room to spread */
                    if (mx->spread != to[p].spread)
                        mx->spread = glide(mx->spread, to[p].spread, step);
                    y += e->side_buf[p][i] * g * mx->spread * (1.0f - fabsf(mx->pan));
                }
                side += y;
                if (heard)
                    side_stem += y;
                if (hard) {
                    if (mx->hard != to[p].hard)
                        mx->hard = glide(mx->hard, to[p].hard, step);
                    wired -= x * mx->hard;
                    if (heard)
                        wired_stem -= x * mx->hard;
                }
            }
        }
        if (fed) {
            const bool sane = fabsf(in) <= 1.0e6f && fabsf(in_stem) <= 1.0e6f;
            e->echo.in[0][i] = sane ? in : 0.0f;
            e->echo.in[1][i] = sane ? in_stem : 0.0f;
            if (hard_in) {
                const bool placed = sane && fabsf(answer) <= 1.0e6f && fabsf(answer_stem) <= 1.0e6f;
                e->echo.in_side[0][i] = placed ? answer : 0.0f;
                e->echo.in_side[1][i] = placed ? answer_stem : 0.0f;
            }
        }
        if (room_fed) {
            const bool sane = fabsf(to_room) <= 1.0e6f && fabsf(to_room_stem) <= 1.0e6f;
            e->room.in[0][i] = sane ? to_room : 0.0f;
            e->room.in[1][i] = sane ? to_room_stem : 0.0f;
        }
        if (wet) {
            m += e->echo.wet[0][i];
            if (solo)
                stem += e->echo.wet[1][i];
            if (wide) {
                side += e->echo.side[0][i];
                if (solo)
                    side_stem += e->echo.side[1][i];
            }
            if (hard_wet) {
                wired += e->echo.hard[0][i];
                if (solo)
                    wired_stem += e->echo.hard[1][i];
            }
        }
        m *= SC_MIX_CENTRE;
        stem *= SC_MIX_CENTRE;
        if (!(fabsf(m) <= 1.0e6f)) /* NaN or runaway: drop the sample */
            m = stem = side = side_stem = wired = wired_stem = 0.0f;
        e->mid_out[0][i] = m;
        e->mid_out[1][i] = stem;
        if (wide) {
            const bool sane = fabsf(side) <= 1.0e6f && fabsf(side_stem) <= 1.0e6f;
            e->side_out[0][i] = sane ? side * SC_MIX_CENTRE : 0.0f;
            e->side_out[1][i] = sane ? side_stem * SC_MIX_CENTRE : 0.0f;
        }
        if (hard) {
            const bool sane = fabsf(wired) <= 1.0e6f && fabsf(wired_stem) <= 1.0e6f;
            e->hard_out[0][i] = sane ? wired * SC_MIX_CENTRE : 0.0f;
            e->hard_out[1][i] = sane ? wired_stem * SC_MIX_CENTRE : 0.0f;
        }
    }
    sc__book(e->probe, SC_PART_MIX);
    sc__echo_write(&e->echo, len, fed, solo != 0);
    sc__book(e->probe, SC_PART_ECHO);
    reflect(e, len, room_fed, wide, kit);
    sc__book(e->probe, SC_PART_ROOM);

    for (int k = 0; k < 2; ++k) { /* the lows of the side go, whatever they came from */
        if (wide && (k == 0 || solo))
            sc__side_process(&e->side[k], e->side_out[k], len);
        else
            sc__side_clear(&e->side[k]);
        for (uint32_t i = 0; hard && i < len; ++i) /* but one speaker alone is one speaker, down to the lows */
            e->side_out[k][i] += e->hard_out[k][i];
    }
    sc__book(e->probe, SC_PART_MASTER);
    play_back(e, pos, len, wide);
    sc__book(e->probe, SC_PART_MEDIUM);
    master(e, out, len, wide, solo != 0, peak);
    sc__book(e->probe, SC_PART_MASTER);
}

static void process_chunk(sc_engine *e, float *out, uint32_t n, float peak[SC_CHANNELS])
{
    const int64_t start = e->cursor;
    const int64_t end = start + (int64_t)n;

    if (e->gen.running)
        sc_gen_run(e, end + e->lookahead);
    sc__book(e->probe, SC_PART_NOTES);

    int64_t pos = start;
    while (pos < end) {
        /* Note offs first, then note ons, both due at or before pos. Where a song starts from the
         * top the band's notes all end, but not what a player holds. */
        const bool restart = sc_queue_restarts(&e->queue, pos);
        for (int i = 0; i < SC_MAX_VOICES; ++i) {
            sc_voice *v = &e->pool.voices[i];
            if (v->active && (v->off_frame <= pos || (restart && !v->live && !v->released))) {
                sc__ui_chord(e, SC_UI_NOTE_OFF, v->seat, v->pitch, &v->arp, 0,
                             v->off_frame < pos ? v->off_frame : pos, v->live ? SC_UI_FLAG_LIVE : 0);
                sc_voice_release(&e->pool, v);
            }
        }
        sc__hold_due(e, pos);
        sc__live_due(e, pos);
        while (e->queue.count > 0 && e->queue.ev[0].frame <= pos) {
            sc_event ev = e->queue.ev[0];
            sc_queue_pop(&e->queue);
            fire_event(e, &ev);
        }
        sc__live_play(e, pos);

        int64_t next = sc__live_next(e);
        if (e->hold.at < next)
            next = e->hold.at;
        if (end < next)
            next = end;
        const int64_t echo = sc__echo_next(&e->echo);
        const int64_t room = sc__room_next(&e->room);
        if (echo < next - pos)
            next = pos + echo;
        if (room < next - pos)
            next = pos + room;
        if (e->queue.count > 0 && e->queue.ev[0].frame < next)
            next = e->queue.ev[0].frame;
        for (int i = 0; i < SC_MAX_VOICES; ++i) {
            const sc_voice *v = &e->pool.voices[i];
            if (v->active && v->off_frame < next)
                next = v->off_frame;
        }
        sc__book(e->probe, SC_PART_EVENTS);
        if (next > pos) /* a song that has just come in may end held notes right here: once more, from the top */
            render_span(e, out + 2 * (pos - start), (uint32_t)(next - pos), pos, peak);
        pos = next;
    }
    e->cursor = end;
}

static void publish_stats(sc_engine *e, const float block_peak[SC_CHANNELS])
{
    sc_stats *s = sc_stats_box_back(&e->stats_box);
    memset(s, 0, sizeof *s);
    s->frames_rendered = (uint64_t)e->cursor;
    s->song_serial = e->song_serial;
    s->playing = e->playing;
    sc__print_stats(e, s);
    sc__live_stats(e, s);
    sc__hold_stats(e, s);

    if (e->playing && e->has_song) {
        const sc_song *song = &e->songs[e->play_slot];
        int64_t loop = (int64_t)sc_song_loop_frames(song, e->sample_rate);
        int64_t rel = e->cursor - e->play_origin;
        if (loop > 0)
            rel = ((rel % loop) + loop) % loop;
        const int64_t tick = sc__tick_at(song, e->sample_rate, rel);
        s->bar = (uint32_t)(tick / SC_TICKS_PER_BAR);
        s->beat = (uint32_t)((tick % SC_TICKS_PER_BAR) / SC_PPQ);
        s->tick_in_beat = (uint32_t)(tick % SC_PPQ);
        /* On the very line where a song starts from the top this is a beat nobody hears: the next
         * block tells the new one. */
        if (!sc_queue_restarts(&e->queue, e->cursor))
            sc__ui_beat(e, s->bar, s->beat,
                        e->cursor - rel + sc__tick_frames(song, e->sample_rate, tick - s->tick_in_beat));
    }

    s->voices_active = (uint16_t)sc_voice_count_active(&e->pool);
    s->voices_stolen = (uint16_t)e->pool.stolen;
    s->commands_dropped =
        (uint16_t)atomic_load_explicit(&e->cmds.dropped, memory_order_relaxed);

    /* Peaks accumulate until the reader has taken a snapshot. */
    unsigned reads = atomic_load_explicit(&e->stats_box.reads, memory_order_acquire);
    if (reads != e->stats_reader_seen) {
        e->stats_reader_seen = reads;
        e->peak_acc[0] = e->peak_acc[1] = 0.0f;
    }
    for (int ch = 0; ch < SC_CHANNELS; ++ch) {
        if (block_peak[ch] > e->peak_acc[ch])
            e->peak_acc[ch] = block_peak[ch];
        s->peak[ch] = e->peak_acc[ch];
    }

    sc_stats_box_publish(&e->stats_box);
}

/* Whether a command is for a later frame. One stamped too far ahead is a fault and counts as due. */
static bool is_early(const sc_engine *e, const sc_cmd *c)
{
    return c->frame > (uint64_t)e->cursor &&
           c->frame - (uint64_t)e->cursor <= (uint64_t)e->sample_rate * SC_CMD_AHEAD_MS / 1000u;
}

/* Everything due at the cursor, in the order it was posted. */
static void take_commands(sc_engine *e)
{
    const sc_cmd *head;
    while ((head = sc_cmd_ring_peek(&e->cmds)) != NULL && !is_early(e, head)) {
        sc_cmd c;
        (void)sc_cmd_ring_pop(&e->cmds, &c);
        if (c.frame && sc__printing(e))
            (void)sc__print_step(e); /* on the downbeat or the end itself: whatever the block size */
        handle_command(e, &c);
    }
    sc__book(e->probe, SC_PART_COMMANDS);
}

void sc_engine_render(sc_engine *e, float *out, uint32_t frames)
{
    if (!e || !out || e->magic != SC_ENGINE_MAGIC)
        return;
    sc_fpu_state fpu = sc_fpu_enter();

    take_commands(e);

    float peak[SC_CHANNELS] = { 0.0f };
    uint32_t done = 0;
    while (done < frames) {
        uint32_t n = frames - done;
        if (n > SC_CHUNK)
            n = SC_CHUNK;
        if (done)
            take_commands(e);
        const sc_cmd *head = sc_cmd_ring_peek(&e->cmds);
        if (head && is_early(e, head) && head->frame - (uint64_t)e->cursor < n)
            n = (uint32_t)(head->frame - (uint64_t)e->cursor); /* notes start on their own frame */
        if (!sc__printing(e)) {
            process_chunk(e, out + 2u * done, n, peak);
        } else { /* a chunk never crosses a point where the print changes */
            const int64_t at = e->cursor, next = sc__print_step(e);
            if (next - at < (int64_t)n)
                n = (uint32_t)(next - at);
            float unheard[SC_CHANNELS] = { 0.0f };
            process_chunk(e, out + 2u * done, n, unheard);
            sc__print_shape(e, out + 2u * done, n, at, peak);
        }
        done += n;
    }
    if (sc__printing(e))
        (void)sc__print_step(e); /* so the stats show an end reached with this block */

    publish_stats(e, peak);
    sc__book(e->probe, SC_PART_STATS);
    sc_fpu_leave(fpu);
}

void sc_engine_stats(sc_engine *e, sc_stats *out)
{
    if (!out)
        return;
    if (!e) {
        memset(out, 0, sizeof *out);
        return;
    }
    if (!sc_stats_box_read(&e->stats_box, out)) {
        out->peak[0] = 0.0f; /* nothing rendered since the last call */
        out->peak[1] = 0.0f;
    }
}
