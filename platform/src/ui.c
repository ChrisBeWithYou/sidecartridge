/* Interface screens: Stage, graphics demo, BLOOM, bindings, audio clock, timing log and
 * screenshots. See ui.h. */
#include "ui.h"
#include "chords_shape.h"
#include "chords_view.h"
#include "feel_tempo.h"
#include "fx_art.h"
#include "keys.h"
#include "material.h"
#include "motion.h"
#include "overlay.h"
#include "song_view.h"
#include "stage.h"
#include "theme.h"
#include "title.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define DESIGN_W 640
#define DESIGN_H 480
#define LOG_EVERY_US 5000000u
#define NOTE_MS 1600.0
#define TIP_MS  9000.0 /* about four bars */
#define BUDGET_MS 14.0   /* a frame over this for 30 frames in a row degrades effects */

typedef char screens_are_contexts[SCREEN_STAGE + 0 == CTX_STAGE + 0 ? 1 : -1];
typedef char print_is_a_context[CTX_PRINT == CTX_EFFECTS + 1 ? 1 : -1];
typedef char sheets_are_contexts[CTX_NAME - CTX_SONGS == SHEET_NAME - SHEET_SONGS ? 1 : -1];
typedef char rows_are_contexts[CTX_EFFECTS - CTX_SONG == ROW_EFFECTS + 0 ? 1 : -1];

/* The two screens the band plays on: the pages, the mutes, the melody and prints work on both. */
static int with_band(int screen)
{
    return screen == SCREEN_STAGE || screen == SCREEN_CHORDS;
}

/* The Chords screen itself is in front, not a page over it. */
static int writing(const ui_state *u)
{
    return u->screen == SCREEN_CHORDS && !u->pick.open && !u->print.open && !u->sheet.kind;
}

/* Which part of the binding table holds now. */
static int context(const ui_state *u)
{
    if (u->printing)
        return CTX_PRINTING;
    if (u->sheet.kind)
        return CTX_SONGS + u->sheet.kind - SHEET_SONGS;
    if (ui_title(u))
        return CTX_TITLE;
    if (!with_band(u->screen))
        return u->screen;
    if (u->print.open)
        return print_page_effects(&u->print) ? CTX_PRINT_FX : CTX_PRINT;
    if (u->pick.open && u->pick.row == ROW_STYLE)
        return sc_style_feel_count(u->pick.crate.to) > 1 ? CTX_STYLE : CTX_STYLE_ONE;
    if (u->pick.open)
        return u->pick.row == ROW_EFFECTS && u->pick.fx == FX_HARD ? CTX_SWITCH : CTX_SONG + u->pick.row;
    return u->screen == SCREEN_STAGE ? CTX_STAGE : u->chords->detail ? CTX_DETAIL : CTX_CHORDS;
}

static const char *const screen_names[SCREEN_COUNT] = { "HUD", "DEMO", "BLOOM", "STAGE", "CHORDS" };

static double now_ms(const ui_state *u)
{
    return (double)(clock_us() - u->t0_us) / 1000.0;
}

int ui_title(const ui_state *u)
{
    return u->title.phase == TITLE_SHOWN;
}

double ui_now(const ui_state *u)
{
    return now_ms(u);
}

uint64_t ui_frame_heard_at(const ui_state *u, double ms)
{
    const double f = u->clock_off + ms / 1000.0 * (double)u->sample_rate - u->latency_frames;
    return u->clock_valid && f > 0.0 ? (uint64_t)f : 0;
}

/* ---- Chords: names and position, from the song through the public API ---------- */

static int chord_count(const sc_song *s)
{
    return s->chord_count > SC_MAX_CHORDS ? SC_MAX_CHORDS : (int)s->chord_count;
}

static int chord_index_at(const sc_song *s, int bar, int beat)
{
    int n = chord_count(s);
    if (n <= 0)
        return -1;
    long total = 0;
    for (int i = 0; i < n; ++i)
        total += s->chords[i].length_16ths;
    if (total <= 0)
        return 0;
    long pos = ((long)bar * 16 + (long)beat * 4) % total;
    long acc = 0;
    for (int i = 0; i < n; ++i) {
        acc += s->chords[i].length_16ths;
        if (pos < acc)
            return i;
    }
    return n - 1;
}

static void chord_label(const sc_song *s, const sc_chord *c, char *out, size_t cap)
{
    char sym[SC_SYMBOL_MAX];
    sc_chord_symbol(c, s->key_root, s->key_mode, SC_SYMBOL_GRID, sym, NULL);
    snprintf(out, cap, "%s", sym);
}

/* ---- Init ---------------------------------------------------------------------- */

int ui_init(ui_state *u, SDL_Renderer *ren, const app_options *o, int refresh_hz)
{
    memset(u, 0, sizeof *u);
    u->t0_us = clock_us();
    u->screen = o->start_screen >= 0 && o->start_screen < SCREEN_COUNT ? o->start_screen : 0;
    title_init(&u->title, o->start_screen == START_TITLE, o->motion);
    if (o->start_screen == START_TITLE)
        u->screen = SCREEN_STAGE; /* it lies under the title */
    bindings_debug(o->debug);
    u->dark = o->dark;
    u->swap_t0 = -1.0;
    u->family = u->from_family = FAMILY_CHIP;
    u->frame_budget_ms = 1000.0 / (refresh_hz > 0 ? refresh_hz : 60);
    memcpy(u->shots_dir, o->gfx_shots, sizeof u->shots_dir);
    if (gfx_init(&u->g, ren) != 0)
        return -1;
    if (cart_build(&u->art, &u->g) != 0)
        return -1;
    if (material_build(&u->g) != 0 || fx_art_build(&u->g) != 0 || title_build(&u->g) != 0)
        return -1;
    if (gfx_upload(&u->g) != 0)
        return -1;
    bloom_init(&u->bl, u->family);
    stage_init(&u->stage);
    u->motion = o->motion;
    press_init(&u->press, o->tap_ms);
    chord_keys_init(&u->keys);
    picker_init(&u->pick);
    print_page_init(&u->print);
    volume_init(&u->volume);
    u->volume_on = o->volume_readout;
    u->t_note = -1e9;
    u->log_notes = o->log_input[0] || o->script[0];
    u->heard.style_i = -1;
    u->engine_dir = u->style_dir = 1;
    u->ok = 1;
    printf("ui: start screen %s, theme %s%s\n", u->title.phase ? "TITLE" : screen_names[u->screen],
           u->dark ? "dark" : "light", o->debug ? "; Select tap switches HUD and STAGE" : "");
    return 0;
}

void ui_reset(ui_state *u)
{
    if (u->ok)
        gfx_upload(&u->g);
}

void ui_attach(ui_state *u, sc_engine *e, int sample_rate, int buffer_frames)
{
    size_t need = sc_ui_ring_size();
    if (!u->ring_mem)
        u->ring_mem = malloc(need);
    u->ring = u->ring_mem ? sc_ui_ring_init(u->ring_mem, need) : NULL;
    sc_engine_set_ui_ring(e, u->ring);
    u->sample_rate = sample_rate > 0 ? sample_rate : 48000;
    u->buffer_frames = buffer_frames;
    /* One buffer being played plus one rendered ahead: an estimate, not a measurement. */
    u->latency_frames = 2.0 * buffer_frames;
    printf("ui: event ring attached (%u entries), visual delay %.1f ms\n", SC_UI_RING_CAP,
           1000.0 * u->latency_frames / u->sample_rate);
}

static void timing_print(const char *what, const char *screen, const ui_timing *t)
{
    if (!t->frames)
        return;
    printf("gfx: %s %s: %u frames, draw avg %.2f ms worst %.2f ms, frame gap avg %.2f ms "
           "worst %.2f ms, draw calls avg %.1f max %u, quads avg %.0f max %u, tris avg %.0f "
           "max %u, all triangles max %u\n",
           what, screen, t->frames, t->draw_sum / t->frames, t->draw_max,
           t->gap_sum / t->frames, t->gap_max, (double)t->calls_sum / t->frames, t->calls_max,
           (double)t->quads_sum / t->frames, t->quads_max, (double)t->tris_sum / t->frames,
           t->tris_max, t->all_max);
}

void ui_destroy(ui_state *u)
{
    for (int s = 1; s < SCREEN_COUNT; ++s)
        timing_print("run total", screen_names[s], &u->tot[s]);
    timing_print("run total", "TITLE", &u->title_tm);
    if (u->pend_dropped)
        printf("ui: %u heard events dropped (pending queue full)\n", u->pend_dropped);
    if (u->ring && sc_ui_ring_dropped(u->ring))
        printf("ui: %u events dropped by the audio thread (ring full)\n",
               sc_ui_ring_dropped(u->ring));
    gfx_destroy(&u->g);
    free(u->ring_mem);
    u->ring_mem = NULL;
    u->ring = NULL;
    u->ok = 0;
}

/* ---- Buttons ------------------------------------------------------------------- */

static void start_swap(ui_state *u, int dir)
{
    double t = now_ms(u);
    int quick = u->swap_t0 >= 0.0 && t - u->swap_t0 < swap_length(u->swap_quick);
    u->from_family = u->family;
    u->family = (u->family + (dir > 0 ? 1 : FAMILY_COUNT - 1)) % FAMILY_COUNT;
    u->swap_dir = dir;
    u->swap_quick = quick;
    u->swap_t0 = t;
    bloom_set_family(&u->bl, u->family, t);
}

static void request(ui_state *u, const picker_request *r)
{
    if (u->req_count < UI_REQUESTS)
        u->req[(u->req_head + u->req_count++) % UI_REQUESTS] = *r;
}

int ui_take_request(ui_state *u, picker_request *out)
{
    if (!u->req_count)
        return 0;
    *out = u->req[u->req_head];
    u->req_head = (u->req_head + 1) % UI_REQUESTS;
    u->req_count--;
    return 1;
}

static uint32_t seats_on(const sc_song *s)
{
    uint32_t on = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        on |= (uint32_t)(s->seats[i].enabled != 0) << i;
    return on;
}

static void toggle_picker(ui_state *u)
{
    double t = now_ms(u);
    picker_toggle(&u->pick, t);
    if (!u->pick.open && u->walk_later && u->heard.serial) /* they walk on one by one */
        stage_walk_on(&u->stage, seats_on(&u->heard.song), t + T_S);
    u->walk_later = 0;
}

void ui_say(ui_state *u, const char *text)
{
    snprintf(u->note, sizeof u->note, "%s", text);
    u->t_note = now_ms(u);
    u->note_ms = NOTE_MS;
    u->tip = 0;
}

void ui_tip(ui_state *u, const char *text)
{
    ui_say(u, text);
    u->note_ms = TIP_MS;
    u->tip = 1;
}

void ui_volume(ui_state *u, const volume_level *v, int output)
{
    volume_heard(&u->volume, v, output, now_ms(u));
}

/* One page at a time: opening one closes the other. */
static void toggle_print(ui_state *u)
{
    if (u->pick.open)
        toggle_picker(u);
    print_page_toggle(&u->print, now_ms(u));
}

static void change_row(ui_state *u, int dir)
{
    double t = now_ms(u);
    picker_request r;
    if (u->print.open) {
        print_page_change(&u->print, dir, t);
    } else if (picker_change(&u->pick, dir, t, &r)) {
        if (r.type == REQ_ENGINE) u->engine_dir = r.dir;
        if (r.type == REQ_STYLE) u->style_dir = r.dir;
        request(u, &r);
    }
}

void ui_sheet(ui_state *u, int kind)
{
    song_sheet *s = &u->sheet;
    if (kind == SHEET_SONGS) {
        s->song = 0;
        for (int i = 0; i < u->songs->count; ++i)
            if (!strcmp(u->songs->list[i].file, u->songs->file))
                s->song = i;
    }
    if (kind == SHEET_CHORDS) {
        chord_line l[CHORD_LINES_MAX];
        const int n = chord_lines(u->songs, *u->style, l);
        s->chords = chord_lines_at(l, n, u->chords);
    }
    sheet_open(s, kind, now_ms(u));
}

chord_line ui_chord_line(const ui_state *u)
{
    chord_line l[CHORD_LINES_MAX];
    const int n = chord_lines(u->songs, *u->style, l);
    return l[u->sheet.chords < n ? u->sheet.chords : n - 1];
}

void ui_mark(const ui_state *u, sheet_mark *m)
{
    const song_session *s = u->songs;
    const chord_line l = ui_chord_line(u);
    memset(m, 0, sizeof *m);
    if (u->sheet.song < s->count)
        snprintf(m->song, sizeof m->song, "%s", s->list[u->sheet.song].file);
    if (l.song >= 0)
        snprintf(m->chords, sizeof m->chords, "%s", s->list[l.song].file);
    m->source = l.source;
}

void ui_find(ui_state *u, const sheet_mark *m)
{
    const song_session *s = u->songs;
    chord_line l[CHORD_LINES_MAX];
    const int n = chord_lines(s, *u->style, l);
    for (int i = 0; i < s->count; ++i)
        if (!strcmp(s->list[i].file, m->song))
            u->sheet.song = i;
    for (int i = 0; i < n; ++i)
        if (l[i].song >= 0 ? !strcmp(s->list[l[i].song].file, m->chords) : !m->chords[0] && l[i].source == m->source)
            u->sheet.chords = i;
    if (u->sheet.chords >= n)
        u->sheet.chords = n - 1;
}

/* A direction on the open sheet. */
static void sheet_go(ui_state *u, int button)
{
    song_sheet *s = &u->sheet;
    if (s->kind == SHEET_NAME) {
        sheet_name_key(s, button);
    } else if (s->kind == SHEET_CHORDS) {
        chord_line l[CHORD_LINES_MAX];
        const int n = chord_lines(u->songs, *u->style, l);
        chord_lines_move(l, n, &s->chords, button);
    } else {
        sheet_move(&s->song, button, u->songs->count, song_sheet_rows(s->kind, u->out_h));
    }
}

/* The buttons chord_keys.h looks after. */
#define WRITE_KEYS (0xFFu << BTN_UP | 1u << BTN_L2 | 1u << BTN_R2 | 1u << BTN_SELECT)

/* The Chords screen comes to the front or goes: what is still held has done its work. */
static void keys_spend(ui_state *u)
{
    chord_keys_init(&u->keys);
    u->keys.held = u->keys.used = u->press.held & WRITE_KEYS;
}

void ui_show(ui_state *u, int screen)
{
    u->sheet.kind = SHEET_NONE;
    u->help = 0;
    if (u->pick.open)
        toggle_picker(u);
    if (u->print.open)
        toggle_print(u);
    if (u->screen == screen)
        return;
    u->screen = screen;
    keys_spend(u);
    printf("ui: screen %s\n", screen_names[u->screen]);
}

void ui_home(ui_state *u)
{
    ui_show(u, SCREEN_STAGE); /* it lies under the title */
    picker_init(&u->pick);
    u->print.t_open = -1e9; /* it is not seen closing */
    u->help = u->walk_later = u->req_count = 0;
    u->note[0] = '\0';
    u->t_note = -1e9;
    stage_init(&u->stage);
    title_init(&u->title, 1, u->motion);
    printf("ui: screen TITLE\n");
}

/* Carries out the interface's own actions; the others are handed back for main.c. */
static int do_action(ui_state *u, int action)
{
    double t = now_ms(u);
    picker_request r;
    int what;
    switch (action) {
    case ACT_SCREEN:
        /* The cartridge demo is on hold and BLOOM has made way for the Stage: Select skips
         * both, --screen still opens them and ACT_STAGE leaves them. */
        if (u->pick.open)
            toggle_picker(u);
        if (u->print.open)
            toggle_print(u);
        u->screen = u->screen == SCREEN_HUD ? SCREEN_STAGE : SCREEN_HUD;
        printf("ui: screen %s\n", screen_names[u->screen]);
        break;
    case ACT_STAGE:
        u->screen = SCREEN_STAGE;
        printf("ui: screen %s\n", screen_names[u->screen]);
        break;
    case ACT_WRITE:
        if (u->pick.open) { /* from the band page always to the chords, whatever it lies over */
            toggle_picker(u);
            u->screen = SCREEN_CHORDS;
        } else {
            u->screen = u->screen == SCREEN_CHORDS ? SCREEN_STAGE : SCREEN_CHORDS;
        }
        keys_spend(u);
        printf("ui: screen %s\n", screen_names[u->screen]);
        break;
    case ACT_HELP:      u->help = 1; break;
    case ACT_SWAP_PREV: start_swap(u, -1); break;
    case ACT_SWAP_NEXT: start_swap(u, +1); break;
    case ACT_THEME:     u->dark = !u->dark; break;
    case ACT_PICKER:
        if (u->print.open)
            toggle_print(u);
        toggle_picker(u);
        keys_spend(u);
        break;
    case ACT_PRINT:
        toggle_print(u);
        keys_spend(u);
        break;
    case ACT_ROW_PREV:
    case ACT_ROW_NEXT:
        if (u->print.open)
            print_page_move(&u->print, action == ACT_ROW_NEXT ? 1 : -1, t);
        else
            picker_move_row(&u->pick, action == ACT_ROW_NEXT ? 1 : -1, t);
        break;
    case ACT_PREV:      change_row(u, -1); break;
    case ACT_NEXT:      change_row(u, 1); break;
    case ACT_SIT_PREV:
    case ACT_SIT_NEXT:
        if (picker_sit(&u->pick, action == ACT_SIT_NEXT ? 1 : -1, t, &r))
            request(u, &r);
        break;
    case ACT_SOUND:
    case ACT_FAMILY_PREV:
    case ACT_FAMILY_NEXT:
    case ACT_CHIP:
    case ACT_STYLE_SOUND:
        what = action == ACT_SOUND ? REQ_SOUND : action == ACT_FAMILY_NEXT ? REQ_FAMILY
             : action == ACT_FAMILY_PREV ? REQ_FAMILY_PREV : action == ACT_CHIP ? REQ_CHIP : REQ_STYLE_SOUND;
        if (picker_sound(&u->pick, what, t, &r))
            request(u, &r);
        break;
    case ACT_GO_UP:     sheet_go(u, BTN_UP); break;
    case ACT_GO_DOWN:   sheet_go(u, BTN_DOWN); break;
    case ACT_GO_LEFT:   sheet_go(u, BTN_LEFT); break;
    case ACT_GO_RIGHT:  sheet_go(u, BTN_RIGHT); break;
    case ACT_ERASE:     sheet_go(u, BTN_WEST); break;
    case ACT_ASK_DELETE:
        if (u->songs->count)
            u->sheet.kind = SHEET_DELETE;
        break;
    case ACT_SHEET_BACK: sheet_back(&u->sheet); break;
    case ACT_BUSIER:
    case ACT_CALMER:
        if (picker_busy(&u->pick, action == ACT_BUSIER ? 1 : -1, &r))
            request(u, &r);
        break;
    case ACT_FEEL:
        if (picker_feel(&u->pick, &r))
            request(u, &r);
        break;
    case ACT_STYLES_PREV:
    case ACT_STYLES_NEXT:
        if (picker_jump(&u->pick, action == ACT_STYLES_NEXT ? 1 : -1, t, &r)) {
            u->style_dir = r.dir;
            request(u, &r);
        }
        break;
    case ACT_FX_LESS:
    case ACT_FX_MORE:
    case ACT_FX_STYLE:
        if (picker_effect(&u->pick, action == ACT_FX_MORE ? 1 : action == ACT_FX_LESS ? -1 : 0, t, &r))
            request(u, &r);
        break;
    default:
        return action >= ACT_FOR_MAIN ? action : ACT_NONE;
    }
    return ACT_NONE;
}

static const ui_binding *find_binding(const ui_state *u, int key, int with)
{
    const ui_binding *b = binding_find(context(u), key, with);
    /* away from the Stage a held Select does not take a button's own meaning from it */
    return b || with_band(u->screen) ? b : binding_find(context(u), key, -1);
}

/* Looks up what a press on the Chords screen came to. main.c reads u->gesture for the rest. */
static int gesture_action(ui_state *u)
{
    const int with = u->gesture.hold;
    const int face = KEY_BUTTON(u->gesture.key) >= BTN_NORTH && KEY_BUTTON(u->gesture.key) <= BTN_WEST;
    const ui_binding *b = binding_find(context(u), u->gesture.key,
                                       face && with >= BTN_UP && with <= BTN_RIGHT ? HOLD_DPAD : with);
    return b ? do_action(u, b->action) : ACT_NONE;
}

static int button_down(ui_state *u, int button, int layer, int select, uint64_t t_us)
{
    if (u->tip) {
        u->tip = 0;
        u->note[0] = '\0';
        u->t_note = -1e9;
    }
    if (u->printing) { /* what the table has for it and no more: a tap means nothing afterwards */
        u->eaten |= 1u << button;
        u->select_armed = 0;
        return do_action(u, binding_printing(button, layer >= 0 ? layer : select ? BTN_SELECT : -1, u->print_over));
    }
    if (u->help) {
        /* Any button closes the page and does nothing else, except a Select combination
         * when Select has been held since it opened: the page has just shown them. */
        u->help = 0;
        if (!select || button == BTN_SELECT) {
            u->eaten |= 1u << button;
            return ACT_NONE;
        }
    }
    const uint32_t poll = (uint32_t)(t_us / CHORD_POLL_US);
    if (button == BTN_SELECT) {
        u->select_armed = layer < 0;
        if (writing(u) && layer < 0)
            chord_keys_feed(&u->keys, u->chords->detail, button, 1, poll, &u->gesture);
        /* on its own it waits for what comes next; inside a shoulder's hold it is a button like any other */
        const ui_binding *in = layer >= 0 ? find_binding(u, button, layer) : NULL;
        return in ? do_action(u, in->action) : ACT_NONE;
    }
    if (select)
        u->select_armed = 0;
    if (writing(u) && layer < 0) {
        if ((WRITE_KEYS >> button) & 1u)
            return chord_keys_feed(&u->keys, u->chords->detail, button, 1, poll, &u->gesture)
                       ? gesture_action(u) : ACT_NONE;
        chord_keys_other(&u->keys);
    }
    const ui_binding *b = find_binding(u, button, layer >= 0 ? layer : select ? BTN_SELECT : -1);
    return b ? do_action(u, b->action) : ACT_NONE;
}

static int button_up(ui_state *u, int button, int tap, uint64_t t_us)
{
    /* always told, so that nothing seems held for ever */
    const int said = ((WRITE_KEYS >> button) & 1u) &&
                     chord_keys_feed(&u->keys, u->chords->detail, button, 0, (uint32_t)(t_us / CHORD_POLL_US),
                                     &u->gesture);
    int eaten = (int)((u->eaten >> button) & 1u);
    u->eaten &= ~(1u << button);
    if (button == BTN_SELECT) { /* a tap of its own: only when nothing else was pressed */
        tap = u->select_armed;
        u->select_armed = 0;
    }
    if (eaten || u->help || u->printing)
        return ACT_NONE;
    if (writing(u) && ((WRITE_KEYS >> button) & 1u))
        return said ? gesture_action(u) : ACT_NONE;
    if (!tap)
        return ACT_NONE;
    const ui_binding *b = binding_find(context(u), KEY_TAP | button, -1);
    return b ? do_action(u, b->action) : ACT_NONE;
}

int ui_button(ui_state *u, const input_event *e, uint32_t held)
{
    press p[2];
    /* a press over a sheet is the sheet's; the release of one the start screen had is not */
    const title_press t = e->down && u->sheet.kind ? TITLE_PASS
        : title_button(&u->title, e->button, e->down, (double)(e->t_us - u->t0_us) / 1000.0, &held);
    if (t != TITLE_PASS)
        return t >= TITLE_BEGIN ? binding_find(CTX_TITLE, KEY_ANY, -1)->action : ACT_NONE;
    int n = u->ok ? press_feed(&u->press, e->button, e->down, e->t_us, p) : 0;
    if (!n)
        return ACT_NONE;
    if (!e->down)
        return button_up(u, e->button, n == 2, e->t_us);
    int layer = with_band(u->screen) && !u->sheet.kind && p[0].layer != PRESS_NO_LAYER ? p[0].layer : -1;
    return button_down(u, e->button, layer, (int)((held >> BTN_SELECT) & 1u), e->t_us);
}

int ui_tempo_run(ui_state *u, uint64_t now_us)
{
    int button = -1;
    const int n = u->ok ? press_run(&u->press, 1u << BTN_UP | 1u << BTN_DOWN, now_us, &button) : 0;
    if (!n || u->help || ((u->eaten >> button) & 1u) || ((u->press.held >> BTN_SELECT) & 1u))
        return 0;
    const ui_binding *b = binding_find(context(u), button, -1);
    return !b ? 0 : b->action == ACT_TEMPO_UP ? n : b->action == ACT_TEMPO_DOWN ? -n : 0;
}

/* ---- Audio clock and heard events ---------------------------------------------- */

/* As the STYLE row has it; empty without a style. */
static void style_label(int style, char *out, size_t cap)
{
    if (style < 0)
        *out = '\0';
    else
        style_name(style, out, cap);
}

void ui_song_posted(ui_state *u, const sc_song *song, uint32_t serial, int style, int density,
                    int engine, int melody_chip)
{
    ui_posted *p = &u->posted[serial % UI_POSTED];
    p->serial = serial;
    p->song = *song;
    p->style_i = style;
    p->density = density;
    p->engine = engine;
    p->melody = melody_chip;
    style_label(style, p->style, sizeof p->style);
}

void ui_cartridge(ui_state *u, const sc_song *song, int style, int density, int engine)
{
    ui_posted *p = &u->cart;
    u->cart_on = song != NULL;
    if (!song)
        return;
    p->serial = UINT32_MAX;
    p->song = *song;
    p->style_i = style;
    p->density = density;
    p->engine = engine;
    style_label(style, p->style, sizeof p->style);
}

/* The posted song with this serial is what is heard since `at`: whatever is new about the
 * band shows on that bar line, not when it was picked. */
static void song_heard(ui_state *u, uint32_t serial, double at)
{
    const ui_posted *p = &u->posted[serial % UI_POSTED];
    if (!serial || p->serial != serial)
        return;
    int first = !u->heard.serial, was = u->heard.engine;
    const char *sound = NULL; /* a player who stayed has another one */
    uint32_t walk = first ? 0u : u->heard.style_i != p->style_i ? 0xFFu : 0u;
    for (int i = 0; i < SC_MAX_SEATS && !first; ++i) {
        const sc_seat *a = &u->heard.song.seats[i], *b = &p->song.seats[i];
        if (b->enabled && (!a->enabled || a->role != b->role))
            walk |= 1u << i;
        else if (b->enabled && (sc_seat_voice(a) != sc_seat_voice(b) || a->patch.engine != b->patch.engine))
            sound = sc_voice_name(b->patch.engine, sc_seat_voice(b));
    }
    if (sound && !u->pick.open && u->title.phase == TITLE_GONE && u->heard.style_i == p->style_i && was == p->engine)
        ui_say(u, sound); /* the figures show the chip, so the Stage says the name */
    u->heard = *p;
    if (walk && u->pick.open && !picker_shows_players(u->out_h))
        u->walk_later = 1;
    else if (walk)
        stage_walk_on(&u->stage, walk & seats_on(&p->song), at);
    if (!first && was != p->engine && u->title.phase == TITLE_GONE) /* a cartridge brings its own wave */
        stage_reskin(&u->stage, at);
    if (u->cart_on && serial == u->cart.serial && u->title.phase == TITLE_SHOWN) {
        const double turn = u->title.turn_at;
        const double late = at - (turn >= 0.0 && !u->title.stopped ? turn : title_seat(&u->title));
        if (u->motion == MOTION_FULL && late < 500.0) /* else it sat before, or nothing moves */
            printf("title: %s is heard %.1f ms after its cartridge sits\n", p->style, late);
        else
            printf("title: %s is heard\n", p->style);
    }
    if (u->cart_on && serial == u->cart.serial)
        title_heard(&u->title, p->engine, at, 4.0 * motion_beat_ms(p->song.tempo_bpm));
}

static void hand_chord(const sc_held_chord *h, sc_chord *c, sc_harmony_frame *f)
{
    memset(c, 0, sizeof *c);
    memcpy(c->h, h->h, sizeof c->h);
    c->top_tone = -1;
    c->length_16ths = 16;
    sc_harmony_compile_one(h->key_root, h->key_mode, c, NULL, f);
}

/* A held chord has landed, or the loop's own are back. */
static void hand_heard(ui_state *u, const sc_stats *st, int on, double at)
{
    sc_chord c;
    u->hand_heard = on != 0;
    u->hand_at = at;
    ++u->hand_count;
    if (!on)
        return;
    u->hand = st->chord_now;
    hand_chord(&u->hand, &c, &u->hand_frame);
    u->hand_log = u->log_notes;
}

/* After the events: that of a chord comes just before that of the beat it lands on. */
static void hand_print(ui_state *u)
{
    char name[SC_SYMBOL_MAX];
    sc_chord c;
    sc_harmony_frame f;
    if (!u->hand_log)
        return;
    u->hand_log = 0;
    hand_chord(&u->hand, &c, &f);
    sc_chord_symbol(&c, u->hand.key_root, u->hand.key_mode, SC_SYMBOL_FULL, name, NULL);
    printf("play: chord %s is heard at bar %d beat %d\n", name, u->heard_bar + 1, u->heard_beat + 1);
}

static void events_pump(ui_state *u, const sc_stats *st, double tnow)
{
    if (!u->ring)
        return;
    sc_ui_event ev;
    while (sc_ui_ring_pop(u->ring, &ev)) {
        if (u->pend_count == UI_PENDING) { /* behind: drop the oldest */
            u->pend_head = (u->pend_head + 1) % UI_PENDING;
            u->pend_count--;
            u->pend_dropped++;
        }
        u->pending[(u->pend_head + u->pend_count) % UI_PENDING] = ev;
        u->pend_count++;
    }

    /* The audio clock: frames_rendered is published at the end of each callback and
     * seen here up to a frame late, so the least-late observation is kept. It decays
     * slowly so a stall or a device change cannot hold it ahead for long. */
    double rate = (double)u->sample_rate, ts = tnow / 1000.0;
    if (st->frames_rendered != u->last_frames) {
        double off = (double)st->frames_rendered - ts * rate;
        if (!u->clock_valid || off > u->clock_off)
            u->clock_off = off;
        u->clock_valid = 1;
        u->last_frames = st->frames_rendered;
    } else if (u->clock_valid) {
        u->clock_off -= rate * 0.0002;
    }
    if (!u->clock_valid)
        return;
    double heard = u->clock_off + ts * rate - u->latency_frames;
    if (heard > (double)st->frames_rendered)
        heard = (double)st->frames_rendered;
    u->heard_frame = heard;

    while (u->pend_count > 0) {
        sc_ui_event *e = &u->pending[u->pend_head];
        if ((double)e->frame > heard)
            break;
        double at = tnow - (heard - (double)e->frame) * 1000.0 / rate;
        if (e->type == SC_UI_BEAT) {
            u->heard_bar = e->bar;
            u->heard_beat = e->beat;
            u->beat_frame = (double)e->frame;
            u->beat_tick = (double)(e->bar * 4 + e->beat) * SC_PPQ;
        } else if (e->type == SC_UI_TRANSPORT) {
            u->heard_playing = e->pitch != 0;
            if (u->heard_playing) { u->heard_bar = 0; u->heard_beat = 0; }
            u->beat_frame = (double)e->frame;
            u->beat_tick = 0.0;
        } else if (e->type == SC_UI_SONG) {
            song_heard(u, e->serial, at);
        } else if (e->type == SC_UI_MUTE && e->seat < SC_MAX_SEATS) {
            u->heard_mutes &= ~(1u << e->seat);
            if (e->pitch)
                u->heard_mutes |= 1u << e->seat;
        } else if (e->type == SC_UI_CHORD) {
            hand_heard(u, st, e->pitch != 0, at);
        } else if (e->type == SC_UI_NOTE_ON && (e->flags & SC_UI_FLAG_LIVE) && u->log_notes) {
            printf("play: note %u sounded at frame %lld\n", (unsigned)e->pitch, (long long)e->frame);
        } else if (e->type == SC_UI_FILL && (e->flags & SC_UI_FLAG_REFUSED)) {
            ui_say(u, u->heard_playing ? "NO DRUMMER TO PLAY A FILL" : "FILL: PRESS START FIRST");
        }
        bloom_event(&u->bl, e, tnow);
        stage_event(&u->stage, e, u->heard.serial ? &u->heard.song : NULL, at);
        title_event(&u->title, e, at);
        u->pend_head = (u->pend_head + 1) % UI_PENDING;
        u->pend_count--;
    }
    /* The song event itself was lost (ring full): catch up once nothing is waiting. */
    if (u->pend_count == 0 && u->heard.serial != st->song_serial)
        song_heard(u, st->song_serial, tnow);
    if (u->pend_count == 0) {
        u->heard_mutes = st->live_mutes;
        if (u->hand_heard != st->chord_heard ||
            (st->chord_heard && memcmp(&u->hand, &st->chord_now, sizeof u->hand)))
            hand_heard(u, st, st->chord_heard, tnow);
    }
    hand_print(u);
    u->chord_waits = st->chord_waits;
    u->chord_next = st->chord_next;
    u->chord_at = st->chord_at;
}

/* ---- Demo screen --------------------------------------------------------------- */

static const float badge_macros[FAMILY_COUNT][4] = {
    { 0.30f, 0.25f, 0.30f, 0.00f },
    { 0.70f, 0.45f, 0.20f, 0.55f },
    { 0.50f, 0.80f, 0.60f, 0.30f },
    { 0.20f, 0.35f, 0.90f, 0.75f },
};

static void macros_for(const ui_state *u, const sc_song *song, int family, float out[4])
{
    for (int i = 0; i < 4; ++i) {
        out[i] = badge_macros[family][i];
        if (family == u->family && song)
            out[i] = song->seats[SC_SEAT_CHORDS].patch.macros[i];
    }
}

static void look_lit(cart_look *lk, const float macros[4], uint32_t pip)
{
    memset(lk, 0, sizeof *lk);
    lk->light = 1.0;
    lk->pip = PIP_LIT;
    lk->pip_color = pip;
    lk->band = -1;
    for (int i = 0; i < 4; ++i)
        lk->teeth[i] = macros[i];
}

/* Type specimens. full: with the XL face and a tag over each sample. */
static void draw_specimens(gfx *g, const theme *th, int x, int y, int full)
{
    int tag = full ? 14 : 0;
    if (full) {
        gfx_text(g, FONT_UI_S, x, y, th->sec, "XL 64 bold, chord set");
        gfx_text(g, FONT_XL, x, y + 12, th->ink, "C#m7");
        y += 80;
        gfx_text(g, FONT_UI_S, x, y, th->sec, "UI-L 32 bold");
    } else {
        gfx_text(g, FONT_UI_S, x, y, th->sec, th->name);
        y += 14;
    }
    gfx_text(g, FONT_UI_L, x, y + tag, th->ink, "NEXT G7");
    y += 34 + tag;
    if (full) gfx_text(g, FONT_UI_S, x, y, th->sec, "UI-M 16 bold");
    gfx_text(g, FONT_UI_M, x, y + tag, th->ink, "PULSE 8-BIT 112");
    y += 18 + tag;
    if (full) gfx_text(g, FONT_UI_S, x, y, th->sec, "UI-S 12");
    gfx_text(g, FONT_UI_S, x, y + tag, th->sec, "labels and hints 0123456789");
    y += 18 + tag;
    if (full) gfx_text(g, FONT_UI_S, x, y, th->sec, "PIX 2x, labels only");
    gfx_pix(g, 2, x, y + tag + 2, th->ink, "PULSE 8-BIT");
}

/* swap_override_ms >= 0 draws the swap PULSE -> FM4 frozen at that time (screenshots). */
static void draw_demo(ui_state *u, const layout *l, const sc_song *song, int dark,
                      double swap_override_ms)
{
    gfx *g = &u->g;
    const theme *th = dark ? &theme_dark : &theme_light;
    const theme *other = dark ? &theme_light : &theme_dark;
    int ox = (l->out_w - DESIGN_W) / 2, oy = (l->out_h - DESIGN_H) / 2;
    char buf[96];

    gfx_clear(g, th->bg);

    /* status row */
    gfx_text(g, FONT_UI_M, ox + 16, oy + 8, th->ink, "GRAPHICS DEMO");
    snprintf(buf, sizeof buf, "%s theme, %s", th->name, gfx_path_name(g));
    gfx_text_right(g, FONT_UI_S, ox + 624, oy + 8, th->sec, buf);
    gfx_rect(g, ox + 16, oy + 32, DESIGN_W - 32, 1, th->rule);

    /* hero socket and the swap */
    int fam = u->family, from = u->from_family, dir = u->swap_dir, quick = u->swap_quick;
    double t = u->swap_t0 >= 0.0 ? now_ms(u) - u->swap_t0 : -1.0;
    if (swap_override_ms >= 0.0) {
        from = FAMILY_CHIP;
        fam = FAMILY_FM;
        dir = 1;
        quick = 0;
        t = swap_override_ms;
    }
    if (t >= swap_length(quick))
        t = -1.0;
    swap_pose pose;
    swap_eval(dir, quick, 144.0, t, &pose);
    int sx = ox + 32, sy = oy + 48, sw = 144, sh = 176;
    int sdy = (int)pose.socket_dy;
    gfx_rect(g, sx, sy + sdy, sw, sh, th->tint);
    SDL_Rect clip = { sx, sy - 32, sw, sh + 32 };
    gfx_clip(g, &clip);
    float mac[4];
    cart_look lk;
    if (t < 0.0) {
        macros_for(u, song, fam, mac);
        look_lit(&lk, mac, th->ink);
        cart_draw(g, &u->art, th, fam, CART_HERO, sx + 8, sy + 8, &lk);
    } else {
        if (pose.old_visible) {
            macros_for(u, song, from, mac);
            look_lit(&lk, mac, th->ink);
            lk.light = 0.0;
            lk.pip = PIP_ABSENT;
            cart_draw(g, &u->art, th, from, CART_HERO, sx + 8 + (int)pose.old_dx,
                      sy + 8 + (int)pose.old_dy, &lk);
        }
        if (pose.new_visible) {
            macros_for(u, song, fam, mac);
            look_lit(&lk, mac, th->ink);
            lk.light = pose.light;
            lk.flash = pose.flash;
            lk.pip = pose.phase >= SWAP_LIGHT ? PIP_LIT : PIP_ABSENT;
            if (pose.teeth >= 0.0)
                for (int i = 0; i < 4; ++i)
                    lk.teeth[i] = (float)motion_lerp(1.0, mac[i], pose.teeth);
            cart_draw(g, &u->art, th, fam, CART_HERO, sx + 8 + (int)pose.new_dx,
                      sy + 8 + (int)pose.new_dy, &lk);
        }
    }
    gfx_clip(g, NULL);

    /* engine info and macro strips */
    int ix = ox + 192;
    gfx_text(g, FONT_UI_L, ix, oy + 44, th->ink, cart_defs[fam].name);
    gfx_text(g, FONT_UI_M, ix, oy + 80, th->sec, band_names[cart_defs[fam].band]);
    static const char *const fam_names[FAMILY_COUNT] = { "chip family", "FM family",
                                                         "analog family", "sample family" };
    gfx_text(g, FONT_UI_S, ix, oy + 98, th->sec, fam_names[fam]);
    static const char *const mac_names[4] = { "TONE", "SHAPE", "MOTION", "SPACE" };
    macros_for(u, song, fam, mac);
    for (int i = 0; i < 4; ++i) {
        int y = oy + 128 + i * 24;
        gfx_text(g, FONT_UI_S, ix, y, th->sec, mac_names[i]);
        gfx_rect(g, ix + 56, y + 4, 112, 8, th->tint);
        gfx_rect(g, ix + 56, y + 4, (int)(112.0f * mac[i] + 0.5f), 8, th->ink);
        snprintf(buf, sizeof buf, "%d", (int)(mac[i] * 100.0f + 0.5f));
        gfx_text_right(g, FONT_UI_M, ix + 200, y, th->ink, buf);
    }
    if (t >= 0.0) {
        static const char *const ph[] = { "idle", "eject", "slide", "seat", "thunk",
                                          "flash", "light", "done" };
        snprintf(buf, sizeof buf, "swap %s %.0f ms%s", ph[pose.phase], t, quick ? " quick" : "");
        gfx_text(g, FONT_UI_S, ix, oy + 228, th->sec, buf);
    }

    /* badge row in sockets, the chords part's cartridge lifted and lit */
    for (int f = 0; f < FAMILY_COUNT; ++f) {
        int bx = ox + 32 + f * 88, by = oy + 240;
        int cur = f == u->family;
        gfx_rect(g, bx, by, 80, 96, th->tint);
        macros_for(u, song, f, mac);
        look_lit(&lk, mac, th->ink);
        lk.pip = cur ? PIP_LIT : PIP_HOLLOW;
        if (!cur) lk.pip_color = th->sec;
        cart_draw(g, &u->art, th, f, CART_BADGE, bx + 8, by + 8 - (cur ? 4 : 0), &lk);
        if (cur)
            gfx_rect_outline(g, bx, by, 80, 96, 2, th->ink);
        cart_draw(g, &u->art, th, f, CART_GLYPH, bx, by + 100, &lk);
        gfx_text(g, FONT_UI_M, bx + 20, by + 100, th->ink, cart_defs[f].name);
        gfx_text(g, FONT_UI_S, bx + 20, by + 116, th->sec, band_names[cart_defs[f].band]);
    }

    /* the seven character bands */
    for (int b = 0; b < BAND_COUNT; ++b) {
        int bx = ox + 32 + b * 54, by = oy + 384;
        cart_draw_band(g, &u->art, th, b, FAMILY_FM, 1, bx, by, 52, 0, 1);
        gfx_text(g, FONT_UI_S, bx, by + 12, th->sec, band_names[b]);
    }

    /* type specimens in this theme, then in the other theme */
    draw_specimens(g, th, ox + 416, oy + 40, 1);
    int px = ox + 408, py = oy + 284, pw = 216, ph_ = 132;
    gfx_rect(g, px, py, pw, ph_, other->bg);
    draw_specimens(g, other, px + 8, py + 4, 0);

}

/* ---- BLOOM screen -------------------------------------------------------------- */

static void draw_bloom(ui_state *u, const layout *l, const sc_song *song)
{
    char cur[24] = "", nxt[24] = "";
    bloom_view v;
    memset(&v, 0, sizeof v);
    v.x0 = 0;
    v.y0 = 0;
    v.w = l->out_w;
    v.h = l->out_h;
    v.band = cart_defs[u->family].band;
    v.degrade = u->degrade;
    v.beat_ms = 500.0;
    v.playing = u->heard_playing;
    if (song) {
        v.beat_ms = motion_beat_ms(song->tempo_bpm);
        v.tempo = (int)(song->tempo_bpm + 0.5f);
        for (int p = 0; p < 4; ++p)
            v.muted[p] = song->seats[p].muted || !song->seats[p].enabled;
        u->bl.key_root = song->key_root % 12;
        int i = chord_index_at(song, u->heard_playing ? u->heard_bar : 0,
                               u->heard_playing ? u->heard_beat : 0);
        if (i >= 0) {
            chord_label(song, &song->chords[i], cur, sizeof cur);
            chord_label(song, &song->chords[(i + 1) % chord_count(song)], nxt, sizeof nxt);
        }
    }
    v.chord = cur;
    v.next = nxt;
    bloom_draw(&u->bl, &u->g, &u->art, &v, now_ms(u));
}

/* ---- Stage screen -------------------------------------------------------------- */

typedef struct stage_pose { /* what a screenshot changes; the live screen uses the first */
    int stopped, selected, motion;
} stage_pose;

static double ticks_per_ms(const sc_song *song)
{
    return (double)SC_PPQ / motion_beat_ms(song->tempo_bpm);
}

/* Where the heard song is, in ticks from the start of its loop. */
static double heard_tick(const ui_state *u, const sc_song *song)
{
    if (!u->heard_playing)
        return 0.0; /* Start plays from the top, so that is the chord to show */
    double ms = (u->heard_frame - u->beat_frame) * 1000.0 / (double)u->sample_rate;
    return u->beat_tick + ms * ticks_per_ms(song);
}

const sc_song *ui_heard_song(const ui_state *u, const sc_song *fallback)
{
    return u->heard.serial ? &u->heard.song : fallback;
}

const sc_harmony_frame *ui_heard_frame(const ui_state *u, const sc_song *fallback)
{
    if (u->hand_heard || u->hand_alone)
        return &u->hand_frame;
    const sc_song *song = ui_heard_song(u, fallback);
    stage_position pos;
    stage_position_at(song, heard_tick(u, song), &pos);
    return &song->frames[pos.chord < 0 ? 0 : pos.chord];
}

int ui_octave(const ui_state *u)
{
    if (u->press.first != BTN_R1)
        return 0;
    return (int)((u->press.held >> BTN_L1) & 1u) - (int)((u->press.held >> BTN_L2) & 1u);
}

/* Seats that are muted, or asked to be; and seats that differ from what is heard, whose
 * numbers blink until they are the same. */
static void pending_seats(const ui_state *u, const ui_band *band, const sc_song *heard,
                          uint32_t *muted, uint32_t *waiting)
{
    *muted = *waiting = 0;
    /* another chip for one player; when the whole band swaps its own, nobody blinks for that */
    const int same_chip = !u->heard.serial || band->engine == u->heard.engine;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        const sc_seat *a = &band->song->seats[i], *b = &heard->seats[i];
        const uint32_t want = (band->muted >> i) & 1u;
        if (a->enabled && (want || a->muted))
            *muted |= 1u << i;
        if (a->enabled != b->enabled ||
            (a->enabled && (a->role != b->role || sc_seat_voice(a) != sc_seat_voice(b) ||
                            (same_chip && a->patch.engine != b->patch.engine) ||
                            want != ((u->heard_mutes >> i) & 1u))))
            *waiting |= 1u << i;
    }
}

/* The strip that says which button plays what, over the lower part of the flower. */
static void draw_melody(ui_state *u, const ui_band *band, const stage_view *v, int y)
{
    const sc_harmony_frame *f = &v->song->frames[v->pos.chord < 0 ? 0 : v->pos.chord];
    const chord_key key = { v->song->key_root, v->song->key_mode };
    melody_map map;
    char names[MELODY_SLOTS][4], tonic[SC_SYMBOL_MAX], scale[SC_SYMBOL_MAX + 16], about[SC_SYMBOL_MAX + 32];
    melody_map_now(v->song, f, band->frozen, ui_octave(u), &map);
    chord_key_name(key, tonic);
    for (int i = 0; i < MELODY_SLOTS; ++i) {
        if (band->frozen)
            melody_scale_name(key.root, key.mode, tonic, map.pitch[i], names[i]);
        else
            melody_note_name(f, v->chord, map.pitch[i], names[i]);
    }
    snprintf(scale, sizeof scale, "%s %s", tonic, chord_mode_name(key.mode));
    if (band->frozen)
        snprintf(about, sizeof about, "SCALE OF %s", scale);
    else
        snprintf(about, sizeof about, "NOTES OF %s", v->chord);
    /* the frozen notes do not move with the chord, so its colour does: on those that are in it */
    const unsigned tones = band->frozen ? melody_chord_tones(f, &map) : 0xFu << MELODY_STEPS;
    melody_strip_draw(&u->g, v->w / 2, y, (const char (*)[4])names, band->melody, tones,
                      flower_colour[u->stage.cur.hue], band->lead_sound, band->lead_hidden,
                      ui_octave(u), band->frozen, about, band->frozen ? scale : v->chord);
}

/* What the band page, the Stage and the Print page say of the chords. Worked out when they have changed. */
static const flip_words *chords_words(const chord_flip *f, const chord_edit *e, int style)
{
    static chord_song seen;
    static chord_flip seen_flip; /* it knows the names of songs */
    static int seen_style = -2;
    static flip_words words;
    if (seen_style != style || memcmp(&seen, &e->now, sizeof seen) != 0 || memcmp(&seen_flip, f, sizeof seen_flip) != 0) {
        seen = e->now;
        seen_flip = *f;
        seen_style = style;
        flip_words_make(&words, f, e, style);
    }
    return &words;
}

/* The Print page, or a live print under way, over the Stage. */
static void draw_print(ui_state *u, const layout *l, const ui_band *band, const stage_view *sv,
                       double step)
{
    print_view v;
    memset(&v, 0, sizeof v);
    v.w = l->out_w;
    v.h = l->out_h;
    v.now = now_ms(u);
    v.motion = sv->motion;
    v.playing = sv->playing;
    v.step = step;
    v.beat_ms = sv->beat_ms;
    v.song = band->print_song;
    v.sum = &u->sum;
    v.st = band->print;
    char style[24];
    style_label(band->style, style, sizeof style);
    v.style = style;
    v.chords = chords_words(u->flip, u->chords, band->style)->name;
    v.volume = &u->volume.now;
    if (u->printing) {
        live_print at;
        v.strip = !u->print_over && press_layer_open(&u->press, BTN_R1, u->now_us);
        print_live_at(&v.st->plan, v.st->count_in, v.st->downbeat, v.st->end, u->heard_frame, &at);
        print_live_draw(&u->g, &v, &at);
        if (sv->keys) { /* over the frame's corner: a keyboard plays along, and which chord it holds */
            stage_draw_keys(&u->g, 40, 40, sv->keys);
            if (sv->by_hand || sv->hand_next)
                gfx_text(&u->g, FONT_UI_L, 40, 58, sv->by_hand ? theme_dark.ink : theme_dark.focus,
                         sv->by_hand ? sv->chord : sv->next);
        }
        return;
    }
    if (!print_page_visible(&u->print, &v))
        return;
    print_page_summary(&u->print, band->print_song, band->muted, sc_style_id(band->style),
                       (uint32_t)u->sample_rate, &u->sum);
    print_page_draw(&u->g, &u->print, &v);
}

/* The tempo that was asked for is not the one that is heard yet: it comes at the bar line. */
static int tempo_waits(const ui_state *u, const ui_band *band)
{
    return u->heard_playing && u->heard.serial && u->title.phase == TITLE_GONE &&
           tempo_differs(band->song->tempo_bpm, u->heard.song.tempo_bpm);
}

/* The name of the progression the chords are, NULL when they are nobody's but the player's. Worked out when
 * they have changed. */
static const char *chords_title(const chord_edit *e)
{
    static chord_song seen;
    static const char *name;
    if (memcmp(&seen, &e->now, sizeof seen) != 0) {
        seen = e->now;
        name = e->now.source >= 0 && chord_edit_as_loaded(e) ? chord_source_title(e->now.source) : NULL;
    }
    return name;
}

static void draw_chords(ui_state *u, const ui_band *band, const stage_view *sv, double tick, int sounding)
{
    chords_view v;
    memset(&v, 0, sizeof v);
    v.w = sv->w;
    v.h = sv->h;
    v.edit = u->chords;
    v.song = band->song;
    v.engine = sv->engine;
    v.playing = sv->playing;
    v.sounding = sounding;
    const double beat = tick / (double)SC_PPQ;
    v.pulse = !sv->playing || sv->motion == MOTION_OFF ? 0.0 : ease_decay((beat - floor(beat)) * sv->beat_ms, sv->beat_ms);
    v.direction = u->help ? -1 : chord_keys_direction(&u->keys);
    v.moves = chord_keys_moves(&u->keys, (uint32_t)(u->now_us / CHORD_POLL_US));
    v.modifier = u->help ? -1 : chord_keys_modifier(&u->keys);
    v.title = chords_title(u->chords);
    v.tempo_waits = tempo_waits(u, band);
    chords_draw(&u->g, &v);
}

/* The start screen shows a cartridge whose band is not heard yet: its song is what is in the window. */
static int cart_waits(const ui_state *u, const layout *l, double now)
{
    title_layout tl;
    title_pose q;
    if (u->title.phase == TITLE_GONE || !u->cart_on || (u->heard.serial && u->heard.serial >= u->cart.serial))
        return 0;
    title_layout_compute(&tl, l->out_w, l->out_h);
    title_pose_at(&u->title, &tl, now, &q);
    return (q.chip >= 0 ? q.chip : u->title.home) == u->cart.engine;
}

/* What the Stage shows under the title, and the cartridge's own part of the picture. waits: as above. */
static void title_under(ui_state *u, stage_view *v, double now, int waits, title_layout *tl, title_pose *q, int *look)
{
    int looks[TITLE_LOOKS];
    stage_layout sl;
    u->title.looks = title_looks(u->title.home, looks);
    if (title_tick(&u->title, now)) /* the window opens: the band walks on behind it */
        stage_walk_on(&u->stage, seats_on(v->song), u->title.t_go);
    title_layout_compute(tl, v->w, v->h);
    title_pose_at(&u->title, tl, now, q);
    *look = v->engine = q->chip >= 0 ? q->chip : looks[q->look];
    if (u->title.t_go < 0.0 || now < u->title.t_go)
        v->show = STAGE_SHOW_FLOWER | STAGE_SHOW_WAVES;
    if (!q->flower)
        v->show &= ~STAGE_SHOW_FLOWER;
    const double seat = title_seat(&u->title), opens = seat > u->title.flower_at ? seat : u->title.flower_at;
    if (waits || !v->playing || u->stage.t_change < u->title.flower_at) { /* then it opens anew for every chord */
        u->stage.old.petals = 0;
        u->stage.t_change = waits && !u->title.early ? opens : u->title.flower_at;
    }
    if (q->wave_at >= 0.0)
        u->stage.t_skin = q->wave_at;
    if (q->grow < 1.0f) {
        stage_layout_compute(&sl, v->w, v->h, v->chairs);
        v->flower_cx = sl.cx;
        v->flower_cy = sl.cy;
        v->flower_scale = sl.scale * q->grow;
    }
}

static int note_shows(const ui_state *u, double now) { return now - u->t_note < u->note_ms; }

static void loop_chord(const sc_song *song, int slot, int limit, sc_chord *c, sc_harmony_frame *f, char name[SC_SYMBOL_MAX])
{
    *c = song->chords[slot];
    *f = song->frames[slot];
    sc_chord_symbol(c, song->key_root, song->key_mode, limit, name, NULL);
}

static void hand_named(const sc_held_chord *h, int limit, sc_chord *c, sc_harmony_frame *f, char name[SC_SYMBOL_MAX])
{
    hand_chord(h, c, f);
    sc_chord_symbol(c, h->key_root, h->key_mode, limit, name, NULL);
}

/* While a chord is held, or on its way, the Stage shows a song of two chords: the one that is heard and the
 * one that comes. When none is on its way, that is the loop's, passing unheard underneath. */
static void hand_view(ui_state *u, const sc_song *song, double tick, double per_ms, int lost, stage_view *v,
                      char cur[SC_SYMBOL_MAX], char nxt[SC_SYMBOL_MAX])
{
    const double wait_ms = ((double)u->chord_at - u->heard_frame) * 1000.0 / (double)u->sample_rate;
    const int waits = u->chord_at && wait_ms > 0.0 ? u->chord_waits : SC_CHORD_WAITS_NOT;
    const int by_hand = u->hand_heard || u->hand_alone;
    if ((v->pos.chord < 0 && !by_hand) || (!v->playing && !u->hand_alone))
        return;
    if (lost) /* the keys make no chord: the band stays where it is */
        snprintf(nxt, SC_SYMBOL_MAX, "?");
    if (!by_hand && waits != SC_CHORD_WAITS)
        return;
    sc_song *s = &u->hand_song;
    *s = *song;
    s->chord_count = 2;
    if (by_hand)
        hand_named(&u->hand, SC_SYMBOL_FULL, &s->chords[0], &s->frames[0], cur);
    else
        loop_chord(song, v->pos.chord, SC_SYMBOL_FULL, &s->chords[0], &s->frames[0], cur);
    if (waits == SC_CHORD_WAITS) {
        hand_named(&u->chord_next, SC_SYMBOL_GRID, &s->chords[1], &s->frames[1], nxt);
        v->hand_next = 1;
    } else {
        stage_position then = v->pos;
        if (waits == SC_CHORD_WAITS_LOOP)
            stage_position_at(song, tick + (wait_ms + 1.0) * per_ms, &then);
        else
            v->next_word = "LOOP";
        if (then.chord >= 0)
            loop_chord(song, then.chord, SC_SYMBOL_GRID, &s->chords[1], &s->frames[1], nxt);
        else
            s->chord_count = 1; /* an empty song: nothing comes after it */
    }
    if (lost) {
        snprintf(nxt, SC_SYMBOL_MAX, "?");
        v->next_word = "NEXT";
    }
    v->song = s;
    v->by_hand = by_hand;
    if (by_hand)
        v->pos.since = (now_ms(u) - u->hand_at) * per_ms;
    v->pos.chord = 0;
    v->pos.next = s->chord_count > 1 ? 1 : -1;
    v->next_ms = waits ? wait_ms : 1e9;
}

static void draw_stage(ui_state *u, const layout *l, const ui_band *band, const stage_pose *pose)
{
    double tnow = now_ms(u);
    const int waits = cart_waits(u, l, tnow);
    const ui_posted *heard = waits ? &u->cart : u->heard.serial ? &u->heard : NULL;
    const sc_song *edit = band->song, *song = heard ? &heard->song : edit;
    if (!song)
        return;
    char cur[SC_SYMBOL_MAX] = "", nxt[SC_SYMBOL_MAX] = "";
    stage_view v;
    memset(&v, 0, sizeof v);
    v.w = l->out_w;
    v.h = l->out_h;
    v.song = song;
    v.engine = heard ? heard->engine : band->engine;
    v.muted = u->heard_mutes;
    v.playing = u->heard_playing && !pose->stopped && !waits;
    v.beat_ms = motion_beat_ms(song->tempo_bpm);
    v.style = heard ? heard->style : "";
    v.tempo = u->title.phase == TITLE_GONE ? edit->tempo_bpm : song->tempo_bpm; /* under the title, the cartridge's */
    v.tempo_waits = v.playing && tempo_waits(u, band);
    v.density = heard ? heard->density : 1;
    v.selected = pose->selected;
    v.motion = pose->motion;
    v.degrade = u->degrade;
    v.mute_hint = !u->sheet.kind && press_layer_open(&u->press, BTN_L1, u->now_us);
    const int melody = !u->print_over && !u->sheet.kind && (u->printing || !u->print.open) && press_layer_open(&u->press, BTN_R1, u->now_us);
    v.lead_seat = melody && !band->lead_hidden ? band->lead : -1;
    pending_seats(u, band, song, &v.want_muted, &v.waiting);

    double per_ms = ticks_per_ms(song), tick = pose->stopped || waits ? 0.0 : heard_tick(u, song);
    stage_position_at(song, tick, &v.pos);
    stage_form_at(song, tick, &v.form);
    v.next_ms = v.pos.to_next / per_ms;
    const int sounding = v.playing ? chord_edit_sounding(u->chords, song, v.pos.chord) : -1;
    int shown = v.pos.chord; /* what the flower opens anew for */
    v.keys = band->keys;
    if (!pose->stopped) {
        stage_levels want;
        stage_levels_at(&u->stage, song, u->heard_mutes, tnow, v.beat_ms, &want);
        stage_levels_follow(&u->level, &want, tnow - u->t_level);
        u->t_level = tnow;
        v.level = u->level;
    }
    stage_model rest, *model = &u->stage;
    if (pose->stopped) { /* as it looks once everything has settled */
        stage_init(&rest);
        model = &rest;
    }
    if (v.pos.chord >= 0) {
        sc_chord_symbol(&song->chords[v.pos.chord], song->key_root, song->key_mode,
                        SC_SYMBOL_FULL, cur, NULL);
        sc_chord_symbol(&song->chords[v.pos.next], song->key_root, song->key_mode,
                        SC_SYMBOL_GRID, nxt, NULL);
    }
    hand_view(u, song, tick, per_ms, band->hand_lost, &v, cur, nxt);
    if (v.pos.chord >= 0) {
        if (v.by_hand)
            shown = SC_MAX_CHORDS + u->hand_count;
        flower_spec f;
        double since = v.pos.since / per_ms;
        stage_flower_spec(v.song, v.pos.chord, v.density, &f);
        f.style = 1 + (heard ? heard->style_i : band->style);
        /* The change is dated back to when it was heard; one found late starts now. */
        stage_show_chord(model, shown, &f,
                         pose->stopped ? tnow - 1000.0
                         : u->heard_playing && since < T_S ? tnow - since : tnow);
    }
    v.chord = cur;
    v.next = nxt;

    /* the picker over it */
    const picker *pk = &u->pick;
    overlay_view o;
    memset(&o, 0, sizeof o);
    o.w = v.w;
    o.h = v.h;
    o.now = tnow;
    o.motion = v.motion;
    o.degrade = v.degrade;
    o.playing = v.playing;
    double bar = tick / (double)SC_TICKS_PER_BAR_44;
    o.step = 16.0 * (bar - floor(bar));
    o.beat_ms = v.beat_ms;
    o.model = model;
    o.want = edit;
    o.engine = band->engine;
    o.engine_heard = v.engine;
    o.muted = band->muted;
    o.heard = song;
    o.melody = band->melody_chip;
    o.melody_heard = u->heard.serial ? u->heard.melody : band->melody_chip;
    o.style = band->style;
    o.style_heard = heard ? heard->style_i : band->style;
    o.density = band->density;
    o.density_heard = v.density;
    o.fx_set = band->fx_set;
    o.songs = u->songs;
    o.chords = u->chords;
    o.words = chords_words(u->flip, u->chords, band->style);
    o.chords_wait = v.playing && flip_waits(song, edit);
    o.sounding = sounding;
    o.following = *u->following;

    /* the players row shows all eight chairs; otherwise as few as hold the band */
    stage_chair chairs[STAGE_MAX_CHAIRS];
    int all = pk->open && pk->row == ROW_PLAYERS;
    int count = all ? STAGE_MAX_CHAIRS : stage_seat_players(song, chairs);
    if (!u->chairs_to)
        u->chairs_from = u->chairs_to = count;
    if (count != u->chairs_to) {
        u->chairs_from = u->chairs_to;
        u->chairs_to = count;
        u->t_chairs = tnow;
    }
    v.chairs_from = u->chairs_from;
    v.chairs = u->chairs_to;
    v.chairs_u = ease_out(motion_progress(tnow, u->t_chairs, T_M));
    if (all)
        v.selected = pk->chair;

    int below = picker_shows_players(v.h);
    v.show = STAGE_SHOW_ALL;
    if (pk->open)
        v.show = below ? STAGE_SHOW_PLAYERS : 0;
    if (u->print.open)
        v.show = STAGE_SHOW_FLOWER;
    if (u->printing) /* the words belong to the print now, the band dances on behind it */
        v.show = STAGE_SHOW_FLOWER | STAGE_SHOW_PLAYERS | STAGE_SHOW_WAVES;
    title_layout tl;
    title_pose tq = { 0 };
    const int title = u->title.phase != TITLE_GONE;
    int look = 0;
    const int chords = writing(u) && !u->printing && !pose->stopped;
    if (title)
        title_under(u, &v, tnow, waits, &tl, &tq, &look);
    if (chords)
        draw_chords(u, band, &v, tick, sounding);
    else
        stage_draw(model, &u->g, &v, tnow);
    if (title)
        title_draw(&u->g, &tl, &tq, look, sc_engine_label((uint8_t)(tq.chip >= 0 ? tq.chip : u->title.home)),
                   u->cart_on ? v.style : "", u->title.slow || u->degrade);
    if (!chords && overlay_visible(pk, &o)) {
        overlay_window win;
        overlay_draw_back(&u->g, pk, &o);
        if (overlay_flower(pk, &o, &win)) {
            v.show = STAGE_SHOW_FLOWER | STAGE_KEEP;
            v.flower_cx = win.cx;
            v.flower_cy = win.cy;
            v.flower_scale = win.scale;
            v.plain = pk->row == ROW_STYLE; /* the record there has the same flower for every style */
            if (win.clipped)
                gfx_clip(&u->g, &win.clip);
            stage_draw(model, &u->g, &v, tnow);
            if (win.clipped)
                gfx_clip(&u->g, NULL);
        }
        overlay_draw(&u->g, pk, &o);
    }
    if (v.mute_hint) {
        stage_layout sl;
        stage_layout_compute(&sl, v.w, v.h, v.chairs);
        int top = sl.feet_y - sl.hit - 24;
        if (chords || (pk->open && !below)) { /* the players look over the rows */
            gfx_rect(&u->g, 0, 0, v.w, top - 24, SC_ALPHA(0x08090C, 150));
            gfx_rect(&u->g, 0, top - 24, v.w, v.h, SC_RGB(0x08090C));
            stage_draw_players(model, &u->g, &v, tnow);
        }
        note_draw(&u->g, v.w / 2, pk->open && below ? top - 36 : top - 24, /* over the row's own words */
                  "MUTE: press the button under a player");
    } else if (o.chords_wait && edit->chord_count && !chords && !pk->open && !u->print.open && !u->printing && !title && !u->sheet.kind) {
        stage_layout sl; /* other chords come at the bar line */
        char line[64];
        stage_layout_compute(&sl, v.w, v.h, v.chairs);
        const int bpm = (int)(edit->tempo_bpm + 0.5f), n = snprintf(line, sizeof line, "NEXT: %.40s", o.words->name);
        if (bpm != (int)(u->heard.song.tempo_bpm + 0.5f)) /* it comes with them */
            snprintf(line + n, sizeof line - (size_t)n, ", TEMPO %d", bpm);
        note_draw(&u->g, v.w / 2, sl.feet_y - sl.hit - 36, line);
    } else if (note_shows(u, tnow) && !u->printing && !ui_title(u) && !u->sheet.kind && !pk->open) {
        /* the band page's rows fill the screen: there the hint bar makes room for it */
        stage_layout sl;
        stage_layout_compute(&sl, v.w, v.h, v.chairs);
        note_draw(&u->g, v.w / 2, chords || u->print.open ? v.h - HINT_BAR_H - 28 : sl.feet_y - sl.hit - 36,
                  u->note);
    }
    if (melody && !u->printing) {
        stage_layout sl;
        stage_layout_compute(&sl, v.w, v.h, v.chairs);
        draw_melody(u, band, &v, chords || pk->open ? v.h - HINT_BAR_H - MELODY_STRIP_H - 4 : sl.feet_y - sl.hit - 32 - MELODY_STRIP_H);
    }
    if (!chords)
        draw_print(u, l, band, &v, o.step);
    if (melody && u->printing) /* over the print's screen, clear of its last line */
        draw_melody(u, band, &v, v.h / 2 + PRINT_LIVE_FOOT - MELODY_STRIP_H - 2);
}

/* What the start screen points at, in a few words; first anything there is to say. */
static const char *title_about(const ui_state *u, char *out, size_t cap)
{
    const song_session *s = u->songs;
    char key[SC_SYMBOL_MAX];
    if (u->note[0])
        return u->note;
    switch (u->title.choice) {
    case TITLE_START: return "go on with this band";
    case TITLE_NEW:   return "a blank song, for your own chords";
    case TITLE_EXIT:  return "close the app";
    case TITLE_LOAD:
        if (!s->listed)
            return "your saved songs";
        snprintf(out, cap, "%d saved %s", s->count, s->count == 1 ? "song" : "songs");
        return out;
    default:
        chord_key_name(chord_edit_key(u->chords), key);
        snprintf(out, cap, "%.40s:  %s %s", s->name, key, chord_mode_name(u->chords->now.key_mode));
        return out;
    }
}

static void draw_sheet(ui_state *u, const layout *l)
{
    song_view v;
    chord_line lines[CHORD_LINES_MAX];
    if (u->sheet.song >= u->songs->count) /* the last one was deleted */
        u->sheet.song = u->songs->count ? u->songs->count - 1 : 0;
    memset(&v, 0, sizeof v);
    v.w = l->out_w;
    v.h = l->out_h;
    v.now = now_ms(u);
    v.motion = u->motion;
    v.songs = u->songs;
    v.folder = u->songs_dir;
    v.lines = lines;
    v.style = *u->style;
    v.line_count = chord_lines(u->songs, v.style, lines);
    v.key = chord_edit_key(u->chords);
    v.source = chord_edit_as_loaded(u->chords) ? u->chords->now.source : CHORD_SOURCE_EMPTY - 1;
    song_sheet_draw(&u->g, &u->sheet, &v);
    if (note_shows(u, v.now))
        note_draw(&u->g, v.w / 2, v.h - HINT_BAR_H - 34, u->note);
}

static void draw_screen(ui_state *u, int screen, const layout *l, const ui_band *band, int dark,
                        double swap_override_ms)
{
    const sc_song *song = band->song;
    if (screen == SCREEN_HUD) /* only for its help page */
        gfx_clear(&u->g, theme_dark.bg);
    if (screen == SCREEN_DEMO)
        draw_demo(u, l, song, dark, swap_override_ms);
    else if (screen == SCREEN_BLOOM)
        draw_bloom(u, l, song);
    else if (with_band(screen)) {
        const stage_pose live = { 0, -1, u->motion };
        draw_stage(u, l, band, &live);
    }
    if (with_band(screen) && u->sheet.kind)
        draw_sheet(u, l);
    int ctx = with_band(screen) ? context(u) : screen;
    if (u->help)
        help_draw(&u->g, l->out_w, l->out_h, ctx);
    else if (ctx == CTX_TITLE) {
        char about[96];
        title_layout tl;
        title_pose tq;
        title_layout_compute(&tl, l->out_w, l->out_h);
        title_pose_at(&u->title, &tl, now_ms(u), &tq);
        title_draw_menu(&u->g, &u->title, &tl, &tq, title_about(u, about, sizeof about));
        u->t_note = u->note[0] ? now_ms(u) : -1e9; /* it is said again on the Stage */
    } else if (with_band(screen) && !u->sheet.kind && ((u->printing && (u->print_over || !press_layer_open(&u->press, BTN_R1, u->now_us))) ||
                                                                 press_layer_open(&u->press, BTN_L1, u->now_us)))
        return; /* the screen itself says what to press */
    else if (with_band(screen) && (u->printing || !u->print.open) && !u->sheet.kind && press_layer_open(&u->press, BTN_R1, u->now_us))
        hint_layer_draw(&u->g, l->out_w, l->out_h, ctx, BTN_R1, u->heard_playing,
                        (band->style >= 0) | (band->frozen ? 2 : 0));
    else if (ctx == CTX_DETAIL && chord_keys_modifier(&u->keys) == BTN_SELECT)
        hint_layer_draw(&u->g, l->out_w, l->out_h, ctx, BTN_SELECT, u->heard_playing,
                        (band->style >= 0) | BAND_PART(chord_part_letter(u->chords)));
    else if (with_band(screen) && (u->pick.open || (u->print.open && !u->printing)) && !u->sheet.kind && note_shows(u, now_ms(u)))
        note_bar_draw(&u->g, l->out_w, l->out_h, u->note);
    else
        hint_bar_draw(&u->g, l->out_w, l->out_h, ctx, u->heard_playing,
                      (band->style >= 0) | (band->print->hearing ? 4 : 0));
}

/* The volume, for a moment after it has changed, over whatever is there: at the left edge, in the same place
 * on every screen (volume.h). */
static void draw_volume(ui_state *u, const layout *l)
{
    const theme *th = &theme_dark;
    const volume_level *v = &u->volume.last;
    if (!u->volume_on || !volume_shows(&u->volume, now_ms(u)))
        return;
    volume_meter m;
    volume_meter_place(&m, l->cell, l->origin_x, l->origin_y);
    if (writing(u) && !u->printing && !u->chords->detail && !u->help) { /* there it would hide the chord's name */
        chords_places p;
        chords_places_make(&p, l->out_w, l->out_h);
        volume_meter_to(&m, chords_volume_y(&p, m.h));
    }
    const int full = volume_full(v), fill = volume_bar(v, m.bar_h);
    const uint32_t c = v->high > 100 && !v->muted ? SC_RGB(0xFF7A66) : full ? th->focus : th->ink;
    char word[16], value[16];
    volume_words(v, word, value);
    gfx_rect(&u->g, m.x, m.y, m.w, m.h, SC_RGB(0x08090C));
    if (value[0]) { /* the sign is a size smaller, on the same line */
        const font_face *big = &font_faces[m.number_face], *small = &font_faces[m.sign_face];
        const int base = m.number_cy + big->cap / 2;
        int x = m.number_cx - (font_measure(m.number_face, value) + font_measure(m.sign_face, "%")) / 2;
        x += gfx_text(&u->g, m.number_face, x, base - big->baseline, c, value);
        gfx_text(&u->g, m.sign_face, x, base - small->baseline, c, "%");
    }
    gfx_rect(&u->g, m.bar_x, m.bar_y, m.bar_w, m.bar_h, SC_ALPHA(th->ink, 50));
    gfx_rect(&u->g, m.bar_x, m.bar_y + m.bar_h - fill, m.bar_w, fill, c);
    const font_face *f = &font_faces[m.word_face];
    int y = m.word_y + (m.word_h - (int)strlen(word) * m.pitch + m.pitch + f->cap) / 2 - f->baseline;
    for (const char *s = word; *s; ++s, y += m.pitch) {
        const char letter[2] = { *s, '\0' };
        gfx_text_center(&u->g, m.word_face, m.word_cx, y, full || v->muted ? c : th->sec, letter);
    }
}

/* ---- Screenshots --------------------------------------------------------------- */

static void shot(ui_state *u, const layout *l, const char *name)
{
    char path[APP_PATH_MAX + 64];
    snprintf(path, sizeof path, "%s/%s", u->shots_dir, name);
    gfx_flush(&u->g);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, l->out_w * l->scale, l->out_h * l->scale, 32,
                                                    SDL_PIXELFORMAT_ARGB8888);
    if (!s)
        return;
    int rc = SDL_RenderReadPixels(u->g.ren, NULL, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch);
    if (rc == 0)
        rc = SDL_SaveBMP(s, path);
    SDL_FreeSurface(s);
    if (rc == 0)
        printf("ui: screenshot %s\n", path);
    else
        fprintf(stderr, "ui: screenshot %s failed: %s\n", path, SDL_GetError());
}

/* Stage screenshots: moments of the music, each taken once. */
static void stage_shots(ui_state *u, const layout *l, const ui_band *band)
{
    static const struct { const char *name; int bar; double from_ms, to_ms; stage_pose pose; } S[] = {
        /* bar, then a window in ms after the bar line; negative = before the next one */
        { "bar-hit",      1, 0.0, 30.0,        { 0, -1, MOTION_FULL } },
        { "change-fold",  2, 40.0, 75.0,       { 0, -1, MOTION_FULL } },
        { "change-open",  2, 130.0, 165.0,     { 0, -1, MOTION_FULL } },
        { "mid-beat",     1, 1150.0, 1200.0,   { 0, -1, MOTION_FULL } },
        { "second-beat",  2, 560.0, 600.0,     { 0, -1, MOTION_FULL } },
        { "bud-flying",   2, -90.0, -50.0,     { 0, -1, MOTION_FULL } },
        { "chord-b",      3, 1000.0, 1100.0,   { 0, -1, MOTION_FULL } },
        { "selected",     3, 1300.0, 1400.0,   { 0, 1, MOTION_FULL } },
        { "calm",         3, 1500.0, 1550.0,   { 0, -1, MOTION_CALM } },
        { "motion-off",   3, 1560.0, 1700.0,   { 0, -1, MOTION_OFF } },
        { "stopped",      3, 1700.0, 2000.0,   { 1, -1, MOTION_FULL } },
    };
    if (!u->heard.serial || !u->heard_playing)
        return;
    const sc_song *song = &u->heard.song;
    double bar_ms = 4.0 * motion_beat_ms(song->tempo_bpm);
    double at = heard_tick(u, song) / ticks_per_ms(song);
    for (int i = 0; i < (int)(sizeof S / sizeof S[0]); ++i) {
        double base = bar_ms * (S[i].bar + (S[i].from_ms < 0.0 ? 1 : 0));
        if (((u->stage_shots >> i) & 1u) || at < base + S[i].from_ms || at > base + S[i].to_ms)
            continue;
        char name[96];
        stage_chair chairs[STAGE_MAX_CHAIRS];
        /* Named by the size of the file, as shot() saves it, and by the scale when there is one:
         * a picture of half the size drawn twice as large fills the same file as a whole one. */
        char times[16] = "";
        if (l->scale > 1)
            snprintf(times, sizeof times, "-%dx", l->scale);
        snprintf(name, sizeof name, "stage-%dx%d%s-%dch-%s.bmp", l->out_w * l->scale, l->out_h * l->scale,
                 times, stage_seat_players(song, chairs), S[i].name);
        draw_stage(u, l, band, &S[i].pose);
        shot(u, l, name);
        u->stage_shots |= 1u << i;
        return;
    }
}

static void shots_service(ui_state *u, const layout *l, const ui_band *song)
{
    if (!u->shots_dir[0] || l->too_small)
        return;
    double t = now_ms(u);
    stage_shots(u, l, song);
    if (u->shot_step == 0 && t >= 600.0) {
        draw_screen(u, SCREEN_DEMO, l, song, 0, -1.0);
        shot(u, l, "demo-light.bmp");
        draw_screen(u, SCREEN_DEMO, l, song, 1, -1.0);
        shot(u, l, "demo-dark.bmp");
        draw_screen(u, SCREEN_DEMO, l, song, 0, 60.0);
        shot(u, l, "swap-1-eject-60ms.bmp");
        draw_screen(u, SCREEN_DEMO, l, song, 0, 150.0);
        shot(u, l, "swap-2-slide-150ms.bmp");
        draw_screen(u, SCREEN_DEMO, l, song, 0, 340.0);
        shot(u, l, "swap-3-light-340ms.bmp");
        draw_screen(u, SCREEN_DEMO, l, song, 1, 314.0);
        shot(u, l, "swap-extra-flash-314ms-dark.bmp");
        u->shot_step = 1;
    } else if (u->shot_step == 1 && u->heard_playing && u->heard_bar == 1 && u->heard_beat >= 2) {
        draw_screen(u, SCREEN_BLOOM, l, song, 1, -1.0);
        shot(u, l, "bloom-chord-a.bmp");
        u->shot_step = 2;
    } else if (u->shot_step == 2 && u->heard_playing && u->heard_bar == 3 && u->heard_beat >= 2) {
        draw_screen(u, SCREEN_BLOOM, l, song, 1, -1.0);
        shot(u, l, "bloom-chord-b.bmp");
        u->shot_step = 3;
    }
}

/* ---- Frame --------------------------------------------------------------------- */

static void timing_add(ui_timing *t, double draw, double gap, const gfx_stats *s)
{
    t->frames++;
    t->draw_sum += draw;
    if (draw > t->draw_max) t->draw_max = draw;
    t->gap_sum += gap;
    if (gap > t->gap_max) t->gap_max = gap;
    t->calls_sum += s->draw_calls;
    t->quads_sum += s->quads;
    t->tris_sum += s->tris;
    if (s->draw_calls > t->calls_max) t->calls_max = s->draw_calls;
    if (s->quads > t->quads_max) t->quads_max = s->quads;
    if (s->tris > t->tris_max) t->tris_max = s->tris;
    if (s->tris + 2 * s->quads > t->all_max) t->all_max = s->tris + 2 * s->quads;
}

/* The labels follow the band's own state, so a change made anywhere slides them. */
static void picker_service(ui_state *u, const ui_band *band)
{
    double t = now_ms(u);
    int engine = band->engine, hidden = !with_band(u->screen);
    int shown = !hidden && u->pick.open;
    if (engine != u->pick.cart.to) {
        if (!shown || u->pick.row != ROW_CHIP)
            label_slide_reset(&u->pick.cart, engine);
        else
            label_slide_go(&u->pick.cart, engine, u->engine_dir, t);
    }
    if (band->style != u->pick.crate.to) {
        if (!shown || u->pick.row != ROW_STYLE)
            label_slide_reset(&u->pick.crate, band->style);
        else
            label_slide_go(&u->pick.crate, band->style, u->style_dir, t);
    }
    if (shown && !u->help && !u->sheet.kind && (u->pick.row == ROW_STYLE || u->pick.row == ROW_CHORDS)) { /* flipping through on a held direction */
        int b = press_repeat(&u->press, (1u << BTN_LEFT) | (1u << BTN_RIGHT), u->now_us);
        if (b >= 0 && !(u->eaten & (1u << b))) /* not the press that closed the help page */
            do_action(u, b == BTN_RIGHT ? ACT_NEXT : ACT_PREV);
    }
    if (shown && !u->help && !u->sheet.kind && u->pick.row == ROW_PLAYERS && /* and through the sounds */
        !((u->press.held >> BTN_SELECT) & 1u) && /* with Select it was the way back */
        press_repeat(&u->press, 1u << BTN_WEST, u->now_us) == BTN_WEST && !(u->eaten & (1u << BTN_WEST)))
        do_action(u, ACT_SOUND);
    if (u->sheet.kind && with_band(u->screen) && !u->help) { /* down a list, through the letters */
        const int b = press_repeat(&u->press, 1u << BTN_UP | 1u << BTN_DOWN | 1u << BTN_LEFT | 1u << BTN_RIGHT, u->now_us);
        const ui_binding *go = b >= 0 && !(u->eaten & (1u << b)) ? binding_find(context(u), b, -1) : NULL;
        if (go)
            do_action(u, go->action);
    }
    if (press_long(&u->press, BTN_L2, u->now_us) && !hidden && !u->help && !u->printing &&
        !(u->eaten & (1u << BTN_L2))) {
        const ui_binding *b = binding_find(context(u), KEY_LONG | BTN_L2, -1);
        if (b)
            do_action(u, b->action);
    }
    if (press_long(&u->press, BTN_SELECT, u->now_us) && u->select_armed) {
        const ui_binding *b = binding_find(context(u), KEY_LONG | BTN_SELECT, -1);
        u->select_armed = 0;
        if (b)
            do_action(u, b->action);
    }
}

int ui_frame(ui_state *u, const layout *l, const ui_band *band, const sc_stats *st, int audio_ok)
{
    if (!u->ok)
        return 0;
    uint64_t t_start = clock_us();
    double tnow = now_ms(u);
    u->now_us = t_start;
    const int alone = band->hand_alone && !u->hand_heard;
    if (alone && (!u->hand_alone || memcmp(&u->hand, &band->hand, sizeof u->hand))) {
        sc_chord c;
        u->hand = band->hand;
        hand_chord(&u->hand, &c, &u->hand_frame);
        u->hand_at = tnow;
        ++u->hand_count;
    }
    u->hand_alone = alone;
    u->out_h = l->out_h;
    u->printing = band->print->live && with_band(u->screen);
    if (audio_ok)
        events_pump(u, st, tnow);
    u->print_over = u->printing && band->print->end && u->heard_frame >= (double)band->print->end;
    picker_service(u, band);
    if (!u->log_us)
        u->log_us = t_start;

    gfx_begin(&u->g);
    shots_service(u, l, band);
    if ((u->screen == SCREEN_HUD && !u->help) || l->too_small) {
        gfx_end(&u->g);
        u->last_frame_us = 0;
        return 0;
    }
    const int title = u->title.phase != TITLE_GONE && u->screen == SCREEN_STAGE;
    draw_screen(u, u->screen, l, band, u->dark, -1.0);
    draw_volume(u, l);
    gfx_end(&u->g);

    uint64_t t_end = clock_us();
    double draw = (double)(t_end - t_start) / 1000.0;
    double gap = u->last_frame_us ? (double)(t_start - u->last_frame_us) / 1000.0 : 0.0;
    u->last_frame_us = t_start;
    if (title) {
        timing_add(&u->title_tm, draw, gap, &u->g.last);
        title_cost(&u->title, draw, BUDGET_MS);
    } else {
        timing_add(&u->tm[u->screen], draw, gap, &u->g.last);
        timing_add(&u->tot[u->screen], draw, gap, &u->g.last);
    }

    if (draw > BUDGET_MS) {
        if (++u->over_budget_run >= 30 && !u->degrade) {
            u->degrade = 1;
            printf("gfx: over the %.0f ms budget for 30 frames, effects reduced\n", BUDGET_MS);
        }
    } else {
        u->over_budget_run = 0;
    }
    if (t_end - u->log_us >= LOG_EVERY_US) {
        for (int s = 1; s < SCREEN_COUNT; ++s) {
            timing_print("last 5 s", screen_names[s], &u->tm[s]);
            memset(&u->tm[s], 0, sizeof u->tm[s]);
        }
        u->log_us = t_end;
    }
    return 1;
}
