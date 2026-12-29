/* See offline_band.h. */
#include "offline_band.h"
#include "motion.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define RATE  48000
#define BLOCK 240 /* 5 ms */

static void post(offline_band *p, const sc_cmd *c)
{
    (void)sc_engine_post(p->engine, c);
}

static void band(offline_band *p, int style, int chip, int seats)
{
    sc_song *s = &p->song;
    sc_song_demo(s);
    if (style >= 0) {
        const int prog = sc_style_prog_opening(style, 0);
        (void)sc_song_apply_style_prog(s, prog, true);
        (void)sc_song_apply_style(s, style, 0, SC_TIER_GROOVE, false);
        if (!s->seats[SC_SEAT_ARP].feel.pattern)
            s->seats[SC_SEAT_ARP].enabled = 0;
        s->seats[SC_SEAT_LEAD].enabled = 1;
    }
    for (int i = 0; i < SC_MAX_SEATS && seats; ++i) {
        sc_seat *seat = &s->seats[i];
        seat->enabled = seats >= 8 || i < 5 || seat->role == SC_SEAT_DRUMS;
        if (!(seat->level > 0.0f)) seat->level = 0.05f;
        if (seat->role == SC_SEAT_SECTION && !seat->feel.pattern) seat->feel.pattern = 1;
    }
    sc_song_set_engine(s, (uint8_t)chip);
    if (style >= 0)
        (void)sc_song_apply_style_sounds(s, style);
    sc_song_compile(s);
}

int offline_band_open(offline_band *p, int style, int chip, int seats)
{
    const sc_config cfg = { RATE, BLOCK };
    sc_cmd c;
    memset(p, 0, sizeof *p);
    p->mem = malloc(sc_engine_size(&cfg));
    p->ring_mem = malloc(sc_ui_ring_size());
    p->engine = p->mem ? sc_engine_init(p->mem, sc_engine_size(&cfg), &cfg) : NULL;
    p->ring = p->ring_mem ? sc_ui_ring_init(p->ring_mem, sc_ui_ring_size()) : NULL;
    if (!p->engine || !p->ring) {
        offline_band_close(p);
        return -1;
    }
    sc_engine_set_ui_ring(p->engine, p->ring);
    band(p, style, chip, seats);
    p->chip = chip;
    p->style_i = style;
    p->lead = -1;
    stage_init(&p->model);
    const char *name = style < 0 ? "" : sc_style_id(style);
    for (int i = 0; name[i] && i + 1 < (int)sizeof p->style; ++i)
        p->style[i] = name[i] >= 'a' && name[i] <= 'z' ? (char)(name[i] - 'a' + 'A') : name[i] == '_' || name[i] == '-' ? ' ' : name[i];
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_SONG;
    c.u.song = &p->song;
    post(p, &c);
    c.type = SC_CMD_PLAY;
    post(p, &c);
    return 0;
}

void offline_band_close(offline_band *p)
{
    free(p->mem);
    free(p->ring_mem);
    p->mem = p->ring_mem = NULL;
    p->engine = NULL;
    p->ring = NULL;
}

static double tick_of(const offline_band *p)
{
    const double per_ms = (double)SC_PPQ / motion_beat_ms((double)p->song.tempo_bpm);
    return p->beat_tick + (p->ms * RATE / 1000.0 - p->beat_frame) * 1000.0 / RATE * per_ms;
}

/* The model at p->ms, whose audio has been rendered. */
static void hear(offline_band *p, double dt)
{
    sc_ui_event ev;
    stage_position pos;
    stage_levels want;
    const double beat_ms = motion_beat_ms((double)p->song.tempo_bpm);
    while (sc_ui_ring_pop(p->ring, &ev)) {
        if (ev.type == SC_UI_BEAT) {
            p->beat_frame = (double)ev.frame;
            p->beat_tick = (double)(ev.bar * 4 + ev.beat) * SC_PPQ;
        }
        stage_event(&p->model, &ev, &p->song, (double)ev.frame * 1000.0 / RATE);
    }
    stage_position_at(&p->song, tick_of(p), &pos);
    if (pos.chord >= 0) {
        flower_spec f;
        stage_flower_spec(&p->song, pos.chord, 1, &f);
        f.style = 1 + p->style_i;
        stage_show_chord(&p->model, pos.chord, &f, p->ms - pos.since * beat_ms / (double)SC_PPQ);
    }
    stage_levels_at(&p->model, &p->song, p->muted, p->ms, beat_ms, &want);
    stage_levels_follow(&p->level, &want, dt);
}

void offline_band_to(offline_band *p, double ms, double step)
{
    float out[2 * BLOCK];
    while (p->ms < ms) {
        const double to = p->ms + step < ms ? p->ms + step : ms, dt = to - p->ms;
        while (p->frames < to * RATE / 1000.0) {
            const double left = ceil(to * RATE / 1000.0 - p->frames); /* never past it: what comes later is not heard yet */
            const uint32_t n = left < BLOCK ? (uint32_t)left : BLOCK;
            sc_engine_render(p->engine, out, n);
            p->frames += n;
        }
        p->ms = to;
        hear(p, dt);
    }
}

void offline_band_mute(offline_band *p, uint32_t seats)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_SEAT_MUTE;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        c.u.mute.seat = (uint8_t)i;
        c.u.mute.on = (uint8_t)((seats >> i) & 1u);
        post(p, &c);
    }
    p->muted = seats;
}

void offline_band_rich(offline_band *p, int level)
{
    sc_cmd c;
    const int seat = sc_song_find_seat(&p->song, SC_SEAT_CHORDS);
    if (seat < 0)
        return;
    p->song.seats[seat].richness = (uint8_t)level;
    sc_song_compile(&p->song);
    memset(&c, 0, sizeof c); /* nothing has been rendered yet, so it is what the band begins with */
    c.type = SC_CMD_SONG;
    c.u.song = &p->song;
    post(p, &c);
}

void offline_band_fill(offline_band *p)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_FILL;
    c.u.fill.energy = 1;
    post(p, &c);
}

void offline_band_note(offline_band *p, int seat, int pitch, int on)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = (uint8_t)(on ? SC_CMD_NOTE_ON : SC_CMD_NOTE_OFF);
    c.u.live.seat = (uint8_t)seat;
    c.u.live.pitch = (uint8_t)pitch;
    c.u.live.velocity = 52000;
    post(p, &c);
    p->lead = seat;
}

void offline_band_view(offline_band *p, int w, int h, stage_view *v)
{
    memset(v, 0, sizeof *v);
    v->w = w;
    v->h = h;
    v->show = STAGE_SHOW_ALL;
    v->song = &p->song;
    v->engine = p->chip;
    v->muted = v->want_muted = p->muted;
    v->playing = 1;
    v->beat_ms = motion_beat_ms((double)p->song.tempo_bpm);
    v->tempo = p->song.tempo_bpm;
    stage_position_at(&p->song, tick_of(p), &v->pos);
    v->next_ms = v->pos.to_next * v->beat_ms / (double)SC_PPQ;
    p->chord[0] = p->next[0] = '\0';
    if (v->pos.chord >= 0) {
        sc_chord_symbol(&p->song.chords[v->pos.chord], p->song.key_root, p->song.key_mode, SC_SYMBOL_FULL, p->chord, NULL);
        sc_chord_symbol(&p->song.chords[v->pos.next], p->song.key_root, p->song.key_mode, SC_SYMBOL_GRID, p->next, NULL);
    }
    v->chord = p->chord;
    v->next = p->next;
    v->style = p->style;
    v->density = 1;
    v->chairs_u = 1.0;
    v->selected = -1;
    v->lead_seat = p->lead;
    v->level = p->level;
    v->motion = MOTION_FULL;
}

double offline_band_after_change(const offline_band *p, double at)
{
    const double beat_ms = motion_beat_ms((double)p->song.tempo_bpm), per_ms = (double)SC_PPQ / beat_ms;
    double t = p->ms;
    stage_position pos;
    stage_position_at(&p->song, tick_of(p), &pos);
    t += pos.to_next / per_ms;
    return t + at;
}
