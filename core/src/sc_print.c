/* Prints: working one out in frames, and running it on the audio thread.
 *
 * The engine renders a print with the same generator, voices and mix as playback. This file
 * only decides where it starts, what is let out and where it is cut. The song is copied to
 * the spare slot for the print, because a print may move its tempo by a few millionths and
 * drop the push of its first chord; the song as it was comes back afterwards.
 *
 * Everything that must be equal on every pass is put to rest once, before the pre-roll. With
 * a wrapped start the generator then runs through the pre-roll on the same grid, ending on
 * the downbeat, so the state there is the state at any other loop point. The echo is part of
 * it: its lines are emptied in sc__engine_cut() and filled by that same unheard run, which is
 * why a wrapped start with echo runs for two bars at least. One bar is the longest the echo
 * looks back, the other lets the notes that sounded then begin inside the run. The ensemble
 * looks back milliseconds and reads its sway off the loop, whose start is the same modulo the
 * loop in the pre-roll and after it. The room is like the echo, but shorter: a bar,
 * a second for that bar's notes to fade, and as long as the room rings. The seats' filters
 * forget within milliseconds and read their sweep off the loop, and so do tape and vinyl.
 *
 * Live notes (SC_CMD_NOTE_ON) are in the print as they are heard. The pre-roll is silent, so one
 * struck in it waits with those of sc_live.c and starts on the downbeat, after the band's notes there,
 * if it is still held then. From the downbeat on they are plain live notes. At the end they are cut
 * or let go with everything else, and none begins in the tail. A seat the print leaves out, because
 * its player is muted, comes in with the first note played on it: its instrument is heard, its
 * player still is not. Until then not a sample differs from a print nobody plays in.
 *
 * A chord held at the downbeat (sc_hold.c) lands there; one pressed later lands on its beat, as ever. */
#include "sc_internal.h"

#include <string.h>

#define FADE_MS        5     /* what was playing is faded out this fast */
#define TAIL_QUIET_MS  100   /* a tail is over this long after its last voice or repeat */
#define TAIL_STEP      256   /* voices are looked at on this grid, whatever the block size */
#define RELEASE_MS     1000  /* what a let-go note may still give to the room */
#define CLICK_MS       30
#define CLICK_LEVEL    (0.2f * SC_OUTPUT_GAIN) /* it goes with the band */
#define NO_CLICK       INT64_MIN
#define NO_SLOT        0xFFu

static int64_t ms_frames(uint32_t rate, int64_t ms)
{
    return (int64_t)rate * ms / 1000;
}

/* ---- Working it out (pure) --------------------------------------------------- */

void sc_print_default(sc_print *p)
{
    memset(p, 0, sizeof *p);
    p->loops = 1;
    p->preroll_ms = 1000;
    p->preroll_bars = 1;
}

void sc_print_chops(sc_print *p, uint8_t regions)
{
    sc_print_default(p);
    p->regions = regions;
    p->start = SC_PRINT_START_CLEAN;
}

static int clamp_int(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static int64_t gcd(int64_t a, int64_t b)
{
    while (b) {
        int64_t t = a % b;
        a = b;
        b = t;
    }
    return a;
}

static int print_regions(const sc_print *p)
{
    return clamp_int(p->regions, 0, SC_PRINT_MAX_REGIONS);
}

/* Moves the tempo so that one loop is a multiple of its beats and of the regions, in frames.
 * Tempo is a float, so past about eight million frames a loop the exact one may not exist;
 * sc_print_plan reports what was reached. */
static void fit_tempo(sc_song *song, int regions, uint32_t rate)
{
    const int64_t ticks = sc__song_total_ticks(song);
    const int64_t beats = ticks % SC_PPQ == 0 ? ticks / SC_PPQ : 1;
    const int64_t parts = regions > 0 ? beats / gcd(beats, regions) * regions : beats;
    const double bpm = sc__song_bpm(song);
    const double frames = (double)ticks * 60.0 * (double)rate / (bpm * (double)SC_PPQ);
    int64_t each = (int64_t)(frames / (double)parts + 0.5);
    if (each < 1)
        each = 1;
    if ((double)(each * parts) == frames)
        return; /* fits as it is: the very same samples as playback */
    for (int i = 0; i < 3; ++i, ++each) { /* a step slower if it left the tempo range */
        const float t = (float)((double)ticks * 60.0 * (double)rate /
                                ((double)(each * parts) * (double)SC_PPQ));
        if (t >= 20.0f && t <= 400.0f) {
            song->tempo_bpm = t;
            return;
        }
        if (t < 20.0f)
            each -= 2;
    }
}

/* The song as it is printed. */
static void prepare_song(sc_song *song, const sc_print *p, uint32_t rate)
{
    const int regions = print_regions(p);
    if (!p->keep_tempo)
        fit_tempo(song, regions, rate);
    if (regions > 0) /* chop-ready: the first sounding chord is struck on the downbeat */
        for (int i = 0; i < sc__song_chord_count(song); ++i)
            if (song->chords[i].length_16ths > 0) {
                song->chords[i].push = SC_PUSH_NONE;
                break;
            }
}

/* Seats that reach the mix. */
static uint8_t print_seats(const sc_song *song, const sc_print *p)
{
    unsigned mask = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        const sc_seat *st = &song->seats[i];
        bool in = st->print != 0;
        if (st->role == SC_SEAT_DRUMS && p->drums != SC_PRINT_DRUMS_FOLLOW)
            in = p->drums == SC_PRINT_DRUMS_ON;
        if (in && st->enabled)
            mask |= 1u << i;
    }
    return (uint8_t)mask;
}

/* Whole bars of silence between the count-in and the downbeat. */
static int64_t gap_bars(const sc_song *song, uint32_t rate)
{
    int64_t n = 1;
    while (sc__tick_frames(song, rate, n * SC_TICKS_PER_BAR) < ms_frames(rate, SC_PRINT_GAP_MS))
        ++n; /* at most 2: a bar is never shorter than 600 ms */
    return n;
}

static int64_t preroll_frames(const sc_song *song, const sc_print *p, uint32_t rate)
{
    int64_t n = sc__tick_frames(song, rate, (int64_t)p->preroll_bars * SC_TICKS_PER_BAR);
    const int64_t ms = ms_frames(rate, p->preroll_ms);
    if (ms > n)
        n = ms;
    sc_echo_cfg echo;
    if (n > 0 && p->start != SC_PRINT_START_CLEAN &&
        sc__echo_config(song, print_seats(song, p), rate, &echo)) {
        const int64_t warm = sc__tick_frames(song, rate, 2 * SC_TICKS_PER_BAR);
        if (warm > n)
            n = warm;
    }
    if (n > 0 && p->start != SC_PRINT_START_CLEAN) {
        const int64_t span = sc__room_span(song, print_seats(song, p), rate);
        const int64_t warm = span ? sc__tick_frames(song, rate, SC_TICKS_PER_BAR) +
                                        ms_frames(rate, RELEASE_MS) + span : 0;
        if (warm > n)
            n = warm;
    }
    if (p->count_in) {
        const int64_t count =
            sc__tick_frames(song, rate, (1 + gap_bars(song, rate)) * SC_TICKS_PER_BAR);
        if (count > n)
            n = count;
    }
    return n;
}

bool sc_print_plan_make(const sc_song *song, const sc_print *p, uint32_t rate, sc_print_plan *out)
{
    if (!song || !p || !out || rate == 0)
        return false;
    sc_song s = *song;
    prepare_song(&s, p, rate);
    memset(out, 0, sizeof *out);

    const int regions = print_regions(p);
    const int64_t ticks = sc__song_total_ticks(&s), loop = sc__tick_frames(&s, rate, ticks);
    out->sample_rate = rate;
    out->tempo_bpm = (float)sc__song_bpm(&s);
    out->loops = (uint32_t)clamp_int(p->loops, 1, SC_PRINT_MAX_LOOPS);
    out->loop_16ths = (uint32_t)(ticks / SC_TICKS_PER_16);
    out->preroll_frames = (uint64_t)preroll_frames(&s, p, rate);
    out->loop_frames = (uint64_t)loop;
    out->frames = (uint64_t)loop * out->loops;
    out->tail_max = p->end == SC_PRINT_END_RING
                        ? (uint64_t)ms_frames(rate, SC_PRINT_TAIL_MAX_MS) : 0u;

    const int64_t beats = ticks / SC_PPQ;
    out->tempo_exact = ticks % SC_PPQ == 0 && loop % beats == 0;
    for (int64_t k = 1; k < beats && out->tempo_exact; ++k)
        out->tempo_exact = sc__tick_frames(&s, rate, k * SC_PPQ) == loop / beats * k;
    if (regions > 0) {
        out->region_frames = (uint64_t)(loop / regions);
        out->regions_equal = loop % regions == 0;
        out->regions_on_beat = ticks % ((int64_t)regions * SC_PPQ) == 0;
        for (int k = 1; k < regions && out->regions_equal && ticks % regions == 0; ++k)
            out->regions_equal = sc__tick_frames(&s, rate, ticks / regions * k) ==
                                 loop / regions * k;
        out->tempo_exact = out->tempo_exact && out->regions_equal;
    }
    unsigned heard = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (((print_seats(&s, p) >> i) & 1u) && !s.seats[i].muted && s.seats[i].level > 0.0f)
            heard |= 1u << i;
    out->seats = (uint8_t)heard;
    return true;
}

/* ---- Running it (audio thread) ------------------------------------------------- */

static bool still_sounds(const sc_engine *e)
{
    return sc_voice_count_active(&e->pool) > 0 || sc__echo_ringing(&e->echo) ||
           sc__ens_ringing(&e->ens) || sc__room_ringing(&e->room) ||
           sc__tape_ringing(&e->tape) || sc__vinyl_ringing(&e->vinyl);
}

static void begin(sc_engine *e)
{
    sc_print_state *ps = &e->print;
    const bool was_playing = e->playing != 0;
    const uint32_t rate = e->sample_rate;

    sc__engine_cut(e);
    e->playing = 0;
    e->gen.running = 0;
    if (ps->base_slot != NO_SLOT)
        e->play_slot = e->gen.slot = ps->base_slot;
    sc__engine_settle_songs(e);

    ps->base_slot = e->play_slot;
    e->play_slot ^= 1u;
    sc_song *s = &e->songs[e->play_slot];
    *s = e->songs[ps->base_slot];
    prepare_song(s, &ps->p, rate);

    const int64_t ticks = sc__song_total_ticks(s);
    const int regions = print_regions(&ps->p);
    const int64_t preroll = ps->file_preroll >= 0 ? ps->file_preroll
                                                  : preroll_frames(s, &ps->p, rate);
    ps->fading = 0;
    sc__hold_stop(e); /* a chord still held comes back on the downbeat */
    sc__played_clear(e);
    ps->mix_mask = print_seats(s, &ps->p);
    ps->joined = 0;
    ps->solo = ps->p.stem;
    ps->anchor_ticks = regions > 0 && ticks % regions == 0 ? ticks / regions : 0;
    ps->loop_frames = sc__tick_frames(s, rate, ticks);
    ps->start = e->cursor;
    ps->downbeat = ps->start + preroll;
    ps->end = ps->downbeat +
              ps->loop_frames * clamp_int(ps->p.loops, 1, SC_PRINT_MAX_LOOPS);
    for (int i = 0; i < 4; ++i) {
        const int64_t before = gap_bars(s, rate) * SC_TICKS_PER_BAR + (4 - i) * SC_PPQ;
        ps->click[i] = ps->p.count_in && ps->file_preroll < 0
                           ? ps->downbeat + sc__tick_frames(s, rate, -before) : NO_CLICK;
    }
    sc__engine_snap_gains(e);
    ps->phase = SC_PRINT_PREROLL;
    if (was_playing)
        sc__ui_note(e, SC_UI_TRANSPORT, 0, 0, 0, e->cursor, 0);

    if (ps->p.start != SC_PRINT_START_CLEAN && preroll > 0) {
        /* The generator starts on the first 16th inside the pre-roll, on the grid that puts a
         * loop point on the downbeat. */
        const int64_t passes = (preroll + ps->loop_frames - 1) / ps->loop_frames;
        sc_gen_start(e, ps->downbeat - passes * ps->loop_frames);
        while (e->gen.tick < e->gen.total_ticks &&
               e->gen.loop_origin + sc__tick_frames(s, rate, e->gen.tick) < ps->start)
            e->gen.tick += SC_STEP_TICKS;
    }
}

void sc__print_request(sc_engine *e, const sc_print *p, int64_t file_preroll)
{
    sc_print_state *ps = &e->print;
    const bool silent = ps->phase == SC_PRINT_PREROLL ||
                        !still_sounds(e);
    if (!sc__printing(e))
        ps->base_slot = NO_SLOT;
    ps->p = *p;
    ps->file_preroll = file_preroll;
    if (silent) {
        begin(e);
        return;
    }
    ps->phase = SC_PRINT_PREROLL;
    ps->fading = 1;
    ps->fade_end = e->cursor + ms_frames(e->sample_rate, FADE_MS);
    ps->start = ps->downbeat = ps->end = 0;
}

void sc__print_join(sc_engine *e, uint8_t seat)
{
    sc_print_state *ps = &e->print;
    const uint8_t bit = (uint8_t)(1u << seat);
    if (!sc__printing(e) || (ps->mix_mask & bit))
        return;
    for (int i = 0; i < SC_MAX_VOICES; ++i) { /* unheard until now, so nothing can click */
        sc_voice *v = &e->pool.voices[i];
        if (v->active && v->seat == seat) {
            v->active = 0;
            v->off_frame = INT64_MAX;
        }
    }
    ps->mix_mask |= bit;
    ps->joined |= bit;
}

void sc__print_leave(sc_engine *e, uint8_t phase)
{
    sc_print_state *ps = &e->print;
    if (sc__printing(e)) {
        sc__engine_cut(e);
        sc__hold_stop(e);
        e->playing = 0;
        e->gen.running = 0;
        if (ps->base_slot != NO_SLOT) /* none yet while the old sound fades */
            e->play_slot = e->gen.slot = ps->base_slot;
        ps->base_slot = NO_SLOT;
        ps->fading = 0;
        ps->mix_mask = 0xFFu;
        ps->joined = 0;
        sc__live_unhold(e, SC_MAX_SEATS, 0);
        ps->solo = 0;
        ps->anchor_ticks = 0;
        ps->phase = phase;
        sc__engine_settle_songs(e);
        sc__engine_snap_gains(e);
    }
    ps->phase = phase;
}

static void finish(sc_engine *e)
{
    e->print.done++;
    sc__print_leave(e, SC_PRINT_DONE);
}

int64_t sc__print_step(sc_engine *e)
{
    sc_print_state *ps = &e->print;
    for (;;) {
        if (ps->fading) {
            if (e->cursor < ps->fade_end)
                return ps->fade_end;
            begin(e);
        }
        switch (ps->phase) {
        case SC_PRINT_PREROLL:
            if (e->cursor < ps->downbeat)
                return ps->downbeat;
            if (!e->gen.running)
                sc_gen_start(e, ps->downbeat);
            e->play_origin = ps->downbeat;
            e->playing = 1;
            ps->phase = SC_PRINT_LOOP;
            sc__live_strike(e, ps->downbeat);
            if (e->hold.down)
                sc__played_held(e, &e->hold.held);
            sc__hold_start(e, ps->downbeat);
            sc__ui_note(e, SC_UI_TRANSPORT, 0, 1, 0, e->cursor, 0);
            break;
        case SC_PRINT_LOOP:
            if (e->cursor < ps->end)
                return ps->end;
            sc__ui_note(e, SC_UI_TRANSPORT, 0, 0, 0, e->cursor, 0);
            if (ps->p.end != SC_PRINT_END_RING) {
                finish(e);
                break;
            }
            sc__hold_stop(e);
            e->playing = 0;
            e->gen.running = 0;
            sc_queue_clear(&e->queue);
            sc__live_unhold(e, SC_MAX_SEATS, 0);
            sc__engine_release(e);
            ps->phase = SC_PRINT_TAIL;
            ps->quiet = 0;
            ps->tail_check = e->cursor + TAIL_STEP;
            break;
        case SC_PRINT_TAIL:
            if (e->cursor < ps->tail_check)
                return ps->tail_check;
            ps->quiet = still_sounds(e) ? 0 : ps->quiet + TAIL_STEP;
            ps->tail_check += TAIL_STEP;
            if (ps->quiet >= ms_frames(e->sample_rate, TAIL_QUIET_MS) ||
                ps->tail_check - ps->end > ms_frames(e->sample_rate, SC_PRINT_TAIL_MAX_MS))
                finish(e);
            break;
        default:
            return INT64_MAX;
        }
    }
}

/* One count-in click: a short falling square wave, higher on the one. */
static void add_click(float *out, uint32_t n, int64_t at, int64_t start, uint32_t rate, int hz)
{
    const int64_t len = ms_frames(rate, CLICK_MS);
    int64_t from = start > at ? start : at;
    int64_t to = start + len < at + (int64_t)n ? start + len : at + (int64_t)n;
    for (int64_t t = from; t < to; ++t) {
        const int64_t k = t - start;
        const float fall = 1.0f - (float)k / (float)len;
        const float x = (k * 2 * hz / (int64_t)rate) & 1 ? -CLICK_LEVEL * fall : CLICK_LEVEL * fall;
        out[2 * (t - at)] = x;
        out[2 * (t - at) + 1] = x;
    }
}

void sc__print_shape(const sc_engine *e, float *out, uint32_t n, int64_t at,
                     float peak[SC_CHANNELS])
{
    const sc_print_state *ps = &e->print;
    if (ps->fading) {
        const float step = 1.0f / (float)ms_frames(e->sample_rate, FADE_MS);
        for (uint32_t i = 0; i < n; ++i) {
            const float g = (float)(ps->fade_end - at - (int64_t)i) * step;
            out[2 * i] *= g;
            out[2 * i + 1] *= g;
        }
    } else if (ps->phase == SC_PRINT_PREROLL) {
        memset(out, 0, sizeof(float) * 2u * n);
        for (int i = 0; i < 4; ++i)
            if (ps->click[i] != NO_CLICK)
                add_click(out, n, at, ps->click[i], e->sample_rate, i == 0 ? 1500 : 1000);
    }
    for (uint32_t i = 0; i < SC_CHANNELS * n; ++i) {
        const float a = out[i] < 0.0f ? -out[i] : out[i];
        if (a > peak[i % SC_CHANNELS])
            peak[i % SC_CHANNELS] = a;
    }
}

void sc__print_stats(const sc_engine *e, sc_stats *s)
{
    const sc_print_state *ps = &e->print;
    s->print_phase = ps->phase;
    s->prints_done = ps->done;
    if (ps->phase == SC_PRINT_OFF || ps->fading)
        return;
    s->print_loops = (uint16_t)clamp_int(ps->p.loops, 1, SC_PRINT_MAX_LOOPS);
    s->print_downbeat = (uint64_t)ps->downbeat;
    s->print_end = (uint64_t)ps->end;
    if (ps->phase == SC_PRINT_PREROLL || ps->phase == SC_PRINT_LOOP)
        s->print_frames_to_go = (uint64_t)(ps->end - e->cursor);
    if (ps->phase == SC_PRINT_LOOP)
        s->print_loop = (uint16_t)((e->cursor - ps->downbeat) / ps->loop_frames);
    else if (ps->phase != SC_PRINT_PREROLL)
        s->print_loop = (uint16_t)(s->print_loops - 1);
    if (ps->phase == SC_PRINT_PREROLL) {
        const sc_song *song = &e->songs[e->play_slot];
        const int64_t left = ps->downbeat - e->cursor;
        int beats = 0;
        while (beats < 255 && sc__tick_frames(song, e->sample_rate, (int64_t)beats * SC_PPQ) < left)
            ++beats;
        s->print_beats_to_go = (uint8_t)beats;
    }
}
