/* Interface screens: Stage, graphics demo, BLOOM, bindings, audio clock, timing log and
 * screenshots. See ui.h. */
#include "ui.h"
#include "motion.h"
#include "overlay.h"
#include "stage.h"
#include "theme.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define DESIGN_W 640
#define DESIGN_H 480
#define LOG_EVERY_US 5000000u
#define BUDGET_MS 14.0   /* a frame over this for 30 frames in a row degrades effects */

/* ---- Bindings: the single source of behaviour and footer hints ----------------- */

enum {
    ACT_PASS = 0, ACT_NONE, ACT_SCREEN, ACT_SWAP_PREV, ACT_SWAP_NEXT, ACT_THEME,
    ACT_CART,                         /* the cartridge comes up, or whatever is up goes away */
    ACT_BACK, ACT_CHAIRS, ACT_CRATE, ACT_TAKE_SLEEVE,
    ACT_ENGINE_PREV, ACT_ENGINE_NEXT, ACT_DENSITY,
    ACT_CHAIR_PREV, ACT_CHAIR_NEXT, ACT_WHO_PREV, ACT_WHO_NEXT,
    ACT_STYLE_PREV, ACT_STYLE_NEXT,
    ACT_MUTE
};

/* Where a binding holds: the screens, then the pages over the Stage. */
enum { CTX_CART = SCREEN_COUNT, CTX_CHAIRS, CTX_CRATE };
#define SCR_HUD   (1u << SCREEN_HUD)
#define SCR_DEMO  (1u << SCREEN_DEMO)
#define SCR_BLOOM (1u << SCREEN_BLOOM)
#define SCR_UI    (SCR_DEMO | SCR_BLOOM)
#define SCR_STAGE (1u << SCREEN_STAGE)
#define SCR_CART   (1u << CTX_CART)
#define SCR_CHAIRS (1u << CTX_CHAIRS)
#define SCR_CRATE  (1u << CTX_CRATE)
#define SCR_PAGES (SCR_CART | SCR_CHAIRS | SCR_CRATE)
#define SCR_LIVE  (SCR_STAGE | SCR_PAGES)
#define SCR_ALL   (SCR_HUD | SCR_UI | SCR_LIVE)

#define TAP(b) (0x40 | (b)) /* the button's tap, see press.h */

typedef struct ui_binding {
    uint8_t     where;
    int8_t      hold;    /* Select or a shoulder it is pressed with, -1 = none */
    uint8_t     button;
    uint8_t     action;  /* ACT_PASS leaves the event to main.c */
    const char *keys;    /* footer hint; NULL = covered by the entry before */
    const char *label;
    const char *band_label; /* label while a band style plays; NULL = the same */
} ui_binding;

/* First match wins. Select is a tap of its own: it acts on release, and only when nothing
 * else was pressed while it was held, so Select + Start (new take) never changes the
 * screen. */
static const ui_binding bindings[] = {
    { SCR_DEMO, BTN_SELECT, BTN_UP,     ACT_THEME,     "Select+Up", "theme", NULL },
    { SCR_DEMO, BTN_SELECT, BTN_DOWN,   ACT_THEME,     NULL, NULL, NULL },
    { SCR_UI,   -1,         BTN_L1,     ACT_SWAP_PREV, "L1 R1", "swap", NULL },
    { SCR_UI,   -1,         BTN_R1,     ACT_SWAP_NEXT, NULL, NULL, NULL },

    /* the same on the Stage and on every page over it */
    { SCR_LIVE, BTN_L1, BTN_UP,    ACT_MUTE, NULL, NULL, NULL },
    { SCR_LIVE, BTN_L1, BTN_DOWN,  ACT_MUTE, NULL, NULL, NULL },
    { SCR_LIVE, BTN_L1, BTN_LEFT,  ACT_MUTE, NULL, NULL, NULL },
    { SCR_LIVE, BTN_L1, BTN_RIGHT, ACT_MUTE, NULL, NULL, NULL },
    { SCR_LIVE, BTN_L1, BTN_NORTH, ACT_MUTE, NULL, NULL, NULL },
    { SCR_LIVE, BTN_L1, BTN_EAST,  ACT_MUTE, NULL, NULL, NULL },
    { SCR_LIVE, BTN_L1, BTN_SOUTH, ACT_MUTE, NULL, NULL, NULL },
    { SCR_LIVE, BTN_L1, BTN_WEST,  ACT_MUTE, NULL, NULL, NULL },
    { SCR_LIVE, BTN_L1, BTN_START, ACT_PASS, NULL, NULL, NULL },
    { SCR_LIVE, BTN_SELECT, BTN_START, ACT_PASS, NULL, NULL, NULL }, /* new take */

    { SCR_CART, -1, BTN_LEFT,  ACT_ENGINE_PREV, "Left Right", "swap", NULL },
    { SCR_CART, -1, BTN_RIGHT, ACT_ENGINE_NEXT, NULL, NULL, NULL },
    { SCR_CART, -1, BTN_UP,    ACT_DENSITY,     "Up", "density", NULL },
    { SCR_CART, -1, BTN_DOWN,  ACT_CHAIRS,      "Down", "players", NULL },
    { SCR_CART, -1, BTN_SOUTH, ACT_CHAIRS,      NULL, NULL, NULL },

    { SCR_CHAIRS, -1, BTN_LEFT,  ACT_CHAIR_PREV, "Left Right", "chair", NULL },
    { SCR_CHAIRS, -1, BTN_RIGHT, ACT_CHAIR_NEXT, NULL, NULL, NULL },
    { SCR_CHAIRS, -1, BTN_UP,    ACT_WHO_NEXT,   "Up Down", "who", NULL },
    { SCR_CHAIRS, -1, BTN_DOWN,  ACT_WHO_PREV,   NULL, NULL, NULL },
    { SCR_CHAIRS, -1, BTN_SOUTH, ACT_CRATE,      "South", "styles", NULL },

    { SCR_CRATE, -1, BTN_LEFT,  ACT_STYLE_PREV,  "Left Right", "flip", NULL },
    { SCR_CRATE, -1, BTN_RIGHT, ACT_STYLE_NEXT,  NULL, NULL, NULL },
    { SCR_CRATE, -1, BTN_SOUTH, ACT_TAKE_SLEEVE, "South", "on stage", NULL },

    { SCR_PAGES, -1, BTN_EAST,    ACT_BACK, "East", "back", NULL },
    { SCR_STAGE, -1, TAP(BTN_L1), ACT_CART, "L1", "band", NULL },
    { SCR_PAGES, -1, TAP(BTN_L1), ACT_CART, "L1", "close", NULL },

    { SCR_ALL,  -1,         BTN_SELECT, ACT_SCREEN,    NULL, NULL, NULL },
    { SCR_UI,   -1,         BTN_START, ACT_PASS,       "Start", "play", NULL },
    { SCR_LIVE, -1,         BTN_START, ACT_PASS,       "Start", "play", NULL },
    { SCR_UI | SCR_STAGE, -1, BTN_UP,   ACT_PASS,      "Up Down", "tempo", NULL },
    { SCR_UI | SCR_STAGE, -1, BTN_DOWN, ACT_PASS,      NULL, NULL, NULL },
    { SCR_UI | SCR_STAGE, -1, BTN_LEFT, ACT_PASS,      "Left Right", "tone", "density" },
    { SCR_UI | SCR_STAGE, -1, BTN_RIGHT, ACT_PASS,     NULL, NULL, NULL },
    { SCR_UI | SCR_STAGE, -1, BTN_SOUTH, ACT_PASS,     "Faces", "notes", NULL },
    { SCR_STAGE, -1,        BTN_NORTH, ACT_PASS,       NULL, NULL, NULL },
    { SCR_STAGE, -1,        BTN_EAST,  ACT_PASS,       NULL, NULL, NULL },
    { SCR_STAGE, -1,        BTN_WEST,  ACT_PASS,       NULL, NULL, NULL },
};
#define NBIND ((int)(sizeof bindings / sizeof bindings[0]))

static int context(const ui_state *u)
{
    if (u->screen != SCREEN_STAGE || u->pick.page == PAGE_NONE)
        return u->screen;
    return CTX_CART + u->pick.page - PAGE_CART;
}

static const char *const screen_names[SCREEN_COUNT] = { "HUD", "DEMO", "BLOOM", "STAGE" };

static double now_ms(const ui_state *u)
{
    return (double)(clock_us() - u->t0_us) / 1000.0;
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
    u->dark = o->dark;
    u->swap_t0 = -1.0;
    u->family = u->from_family = FAMILY_CHIP;
    u->frame_budget_ms = 1000.0 / (refresh_hz > 0 ? refresh_hz : 60);
    memcpy(u->shots_dir, o->gfx_shots, sizeof u->shots_dir);
    if (gfx_init(&u->g, ren) != 0)
        return -1;
    if (cart_build(&u->art, &u->g) != 0)
        return -1;
    if (gfx_upload(&u->g) != 0)
        return -1;
    bloom_init(&u->bl, u->family);
    stage_init(&u->stage);
    u->motion = o->motion;
    press_init(&u->press, o->tap_ms);
    picker_init(&u->pick);
    u->heard.style_i = -1;
    u->engine_dir = u->style_dir = 1;
    u->ok = 1;
    printf("ui: start screen %s, theme %s; Select tap switches HUD and STAGE\n",
           screen_names[u->screen], u->dark ? "dark" : "light");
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

static void timing_print(const char *what, int screen, const ui_timing *t)
{
    if (!t->frames)
        return;
    printf("gfx: %s %s: %u frames, draw avg %.2f ms worst %.2f ms, frame gap avg %.2f ms "
           "worst %.2f ms, draw calls avg %.1f max %u, quads avg %.0f max %u, tris avg %.0f "
           "max %u\n",
           what, screen_names[screen], t->frames, t->draw_sum / t->frames, t->draw_max,
           t->gap_sum / t->frames, t->gap_max, (double)t->calls_sum / t->frames, t->calls_max,
           (double)t->quads_sum / t->frames, t->quads_max, (double)t->tris_sum / t->frames,
           t->tris_max);
}

void ui_destroy(ui_state *u)
{
    for (int s = 1; s < SCREEN_COUNT; ++s)
        timing_print("run total", s, &u->tot[s]);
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

static void request(ui_state *u, int type, int dir, int seat, uint32_t seats)
{
    if (u->req_count == UI_REQUESTS)
        return;
    picker_request *r = &u->req[(u->req_head + u->req_count++) % UI_REQUESTS];
    r->type = (uint8_t)type;
    r->dir = (int8_t)dir;
    r->seat = (uint8_t)seat;
    r->seats = seats;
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

static void show_page(ui_state *u, int page)
{
    double t = now_ms(u);
    int left = u->pick.page;
    picker_goto(&u->pick, page, t);
    if (left != PAGE_CRATE || page == PAGE_CRATE || !u->heard.serial)
        return;
    /* The players left while the crate was open. They walk on one by one: now, or, when a
     * sleeve was just picked, on the bar line that brings the new band. */
    int waiting = u->heard_playing && u->heard.style_i != u->pick.crate.to;
    stage_walk_on(&u->stage, waiting ? 0xFFu : seats_on(&u->heard.song), waiting ? 1e12 : t + T_S);
}

static void do_action(ui_state *u, int action, int button)
{
    double t = now_ms(u);
    int seat = stage_chair_seat(u->pick.chair);
    switch (action) {
    case ACT_SCREEN:
        /* The cartridge demo is on hold and BLOOM has made way for the Stage: Select skips
         * both, --screen still opens them. */
        if (u->pick.page != PAGE_NONE)
            show_page(u, PAGE_NONE);
        u->screen = u->screen == SCREEN_HUD ? SCREEN_STAGE : SCREEN_HUD;
        printf("ui: screen %s\n", screen_names[u->screen]);
        break;
    case ACT_SWAP_PREV: start_swap(u, -1); break;
    case ACT_SWAP_NEXT: start_swap(u, +1); break;
    case ACT_THEME:
        u->dark = !u->dark;
        break;
    case ACT_CART:   show_page(u, u->pick.page == PAGE_NONE ? PAGE_CART : PAGE_NONE); break;
    case ACT_CHAIRS: show_page(u, PAGE_CHAIRS); break;
    case ACT_CRATE:
        show_page(u, PAGE_CRATE);
        if (u->heard.style_i < 0 && u->pick.crate.to < 0) /* no style yet: the first sleeve */
            request(u, REQ_STYLE, 1, 0, 0);
        break;
    case ACT_TAKE_SLEEVE: show_page(u, PAGE_NONE); break;
    case ACT_BACK:        show_page(u, u->pick.page - 1); break;
    case ACT_ENGINE_PREV:
    case ACT_ENGINE_NEXT:
        u->engine_dir = action == ACT_ENGINE_NEXT ? 1 : -1;
        request(u, REQ_ENGINE, u->engine_dir, 0, 0);
        break;
    case ACT_DENSITY: request(u, REQ_DENSITY, 1, 0, 0); break;
    case ACT_CHAIR_PREV:
    case ACT_CHAIR_NEXT:
        picker_move_chair(&u->pick, action == ACT_CHAIR_NEXT ? 1 : -1);
        label_slide_reset(&u->pick.who, 0);
        break;
    case ACT_WHO_PREV:
    case ACT_WHO_NEXT: {
        int dir = action == ACT_WHO_NEXT ? 1 : -1;
        request(u, REQ_PLAYER, dir, seat, 0);
        label_slide_go(&u->pick.who, 0, dir, t);
        u->pick.who.len = T_S; /* every move of the wheel is short */
        break;
    }
    case ACT_STYLE_PREV:
    case ACT_STYLE_NEXT:
        u->style_dir = action == ACT_STYLE_NEXT ? 1 : -1;
        request(u, REQ_STYLE, u->style_dir, 0, 0);
        break;
    case ACT_MUTE:
        if (picker_mute_seat(button) >= 0)
            u->pick.mutes ^= 1u << picker_mute_seat(button);
        break;
    default:
        break;
    }
}

static const ui_binding *find_binding(const ui_state *u, int button, int with)
{
    int ctx = context(u), live = (int)((SCR_LIVE >> ctx) & 1u);
    for (int i = 0; i < NBIND; ++i) {
        const ui_binding *b = &bindings[i];
        if (!((b->where >> ctx) & 1u) || b->button != button)
            continue;
        if (b->hold == with || (!live && b->hold < 0))
            return b;
    }
    return NULL;
}

int ui_button(ui_state *u, const input_event *e, uint32_t held)
{
    if (!u->ok)
        return 0;
    press p[2];
    int n = press_feed(&u->press, e->button, e->down, e->t_us, p);
    if (!n)
        return 0;
    int live = u->screen == SCREEN_STAGE;
    int layer = live && p[0].layer != PRESS_NO_LAYER ? p[0].layer : -1;
    if (e->button == BTN_SELECT) {
        /* Select acts on release, and main.c still sees it for the exit chord. */
        if (e->down)
            u->select_armed = layer < 0;
        else if (u->select_armed)
            do_action(u, ACT_SCREEN, BTN_SELECT);
        if (!e->down)
            u->select_armed = 0;
        return 0;
    }
    int select = (int)((held >> BTN_SELECT) & 1u);
    if (e->down && select)
        u->select_armed = 0;

    if (!e->down) {
        /* a release goes where its press went */
        int used = (int)((u->taken >> e->button) & 1u);
        u->taken &= ~(1u << e->button);
        if (e->button == BTN_L1 && u->pick.mutes) { /* what was gathered lands together */
            request(u, REQ_MUTES, 0, 0, u->pick.mutes);
            u->pick.mutes = 0;
        }
        if (n == 2 && live) {
            const ui_binding *t = find_binding(u, TAP(e->button), -1);
            if (t)
                do_action(u, t->action, e->button);
        }
        return used;
    }

    const ui_binding *b = find_binding(u, e->button, layer >= 0 ? layer : select ? BTN_SELECT : -1);
    int use;
    if (b) {
        use = b->action != ACT_PASS;
        if (use)
            do_action(u, b->action, e->button);
    } else { /* unbound on the Stage does nothing, but Select's combinations are main.c's */
        use = live && !(select && layer < 0 && u->pick.page == PAGE_NONE);
    }
    if (use)
        u->taken |= 1u << e->button;
    return use;
}

/* ---- Audio clock and heard events ---------------------------------------------- */

void ui_song_posted(ui_state *u, const sc_song *song, uint32_t serial, int style, int density)
{
    ui_posted *p = &u->posted[serial % UI_POSTED];
    p->serial = serial;
    p->song = *song;
    p->style_i = style;
    p->density = density;
    size_t n = 0;
    for (const char *id = sc_style_id(style); id && *id && n + 1 < sizeof p->style; ++id) {
        char c = *id;
        p->style[n++] = c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c == '_' || c == '-' ? ' ' : c;
    }
    p->style[n] = '\0';
}

/* The posted song with this serial is what is heard since `at`: whatever is new about the
 * band shows on that bar line, not when it was picked. */
static void song_heard(ui_state *u, uint32_t serial, double at)
{
    const ui_posted *p = &u->posted[serial % UI_POSTED];
    if (!serial || p->serial != serial)
        return;
    int first = !u->heard.serial, was = stage_song_engine(&u->heard.song);
    uint32_t walk = first ? 0u : u->heard.style_i != p->style_i ? 0xFFu : 0u;
    for (int i = 0; i < SC_MAX_SEATS && !first; ++i) {
        const sc_seat *a = &u->heard.song.seats[i], *b = &p->song.seats[i];
        if (b->enabled && (!a->enabled || a->role != b->role))
            walk |= 1u << i;
    }
    u->heard = *p;
    if (walk)
        stage_walk_on(&u->stage, walk & seats_on(&p->song), at);
    if (!first && was != stage_song_engine(&p->song))
        stage_reskin(&u->stage, at);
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
        }
        bloom_event(&u->bl, e, tnow);
        stage_event(&u->stage, e, u->heard.serial ? &u->heard.song : NULL, at);
        u->pend_head = (u->pend_head + 1) % UI_PENDING;
        u->pend_count--;
    }
    /* The song event itself was lost (ring full): catch up once nothing is waiting. */
    if (u->pend_count == 0 && u->heard.serial != st->song_serial)
        song_heard(u, st->song_serial, tnow);
}

/* ---- Footer -------------------------------------------------------------------- */

/* One centred row without a rule: the Stage has no editing area to
 * close off. */
static void draw_hints(ui_state *u, int ctx, const theme *th, int cx, int y)
{
    gfx *g = &u->g;
    int width = 0, pen = 0;
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < NBIND; ++i) {
            const ui_binding *b = &bindings[i];
            if (!b->keys || !((b->where >> ctx) & 1u))
                continue;
            const char *label = b->band_label && u->heard.style[0] ? b->band_label : b->label;
            if (!pass) {
                width += font_measure(FONT_UI_M, b->keys) + 5 + font_measure(FONT_UI_S, label) + 16;
            } else {
                pen += gfx_text(g, FONT_UI_M, pen, y, th->ink, b->keys) + 5;
                pen += gfx_text(g, FONT_UI_S, pen, y, th->sec, label) + 16;
            }
        }
        pen = cx - (width - 16) / 2;
    }
}

static void draw_footer(ui_state *u, int screen, const theme *th, int x, int y, int right)
{
    gfx *g = &u->g;
    gfx_rect(g, x, y - 16, right - x, 1, th->rule);
    int pen = x, y_top = y;
    for (int i = 0; i < NBIND; ++i) {
        const ui_binding *b = &bindings[i];
        if (!b->keys || !((b->where >> screen) & 1u))
            continue;
        int w = font_measure(FONT_UI_M, b->keys) + 6 + font_measure(FONT_UI_S, b->label);
        if (pen + w > right) { /* the hint bar has two rows */
            if (y >= y_top + 16)
                break;
            pen = x;
            y += 16;
        }
        pen += gfx_text(g, FONT_UI_M, pen, y, th->ink, b->keys) + 6;
        pen += gfx_text(g, FONT_UI_S, pen, y, th->sec, b->label) + 18;
    }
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

    draw_footer(u, SCREEN_DEMO, th, ox + 16, oy + 448, ox + 624);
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

/* Seats that are, or once L1 is let go will be, muted; and seats that differ from what is
 * heard, whose numbers blink until the bar line. */
static void pending_seats(const ui_state *u, const sc_song *edit, const sc_song *heard,
                          uint32_t *muted, uint32_t *waiting)
{
    *muted = *waiting = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        const sc_seat *a = &edit->seats[i], *b = &heard->seats[i];
        int m = a->muted != 0;
        if (a->enabled && ((u->pick.mutes >> i) & 1u))
            m = !m;
        if (a->enabled && m)
            *muted |= 1u << i;
        if (a->enabled != b->enabled || (a->enabled && (a->role != b->role || m != (b->muted != 0))))
            *waiting |= 1u << i;
    }
}

static void draw_stage(ui_state *u, const layout *l, const ui_band *band, const stage_pose *pose)
{
    const sc_song *edit = band->song, *song = u->heard.serial ? &u->heard.song : edit;
    if (!song)
        return;
    double tnow = now_ms(u);
    char cur[SC_SYMBOL_MAX] = "", nxt[SC_SYMBOL_MAX] = "";
    stage_view v;
    memset(&v, 0, sizeof v);
    v.w = l->out_w;
    v.h = l->out_h;
    v.song = song;
    v.playing = u->heard_playing && !pose->stopped;
    v.beat_ms = motion_beat_ms(song->tempo_bpm);
    v.style = u->heard.serial ? u->heard.style : "";
    v.density = u->heard.serial ? u->heard.density : 1;
    v.selected = pose->selected;
    v.motion = pose->motion;
    v.degrade = u->degrade;
    v.mute_hint = press_layer_open(&u->press, BTN_L1, u->now_us);
    pending_seats(u, edit, song, &v.want_muted, &v.waiting);

    double per_ms = ticks_per_ms(song), tick = pose->stopped ? 0.0 : heard_tick(u, song);
    stage_position_at(song, tick, &v.pos);
    v.next_ms = v.pos.to_next / per_ms;
    stage_model rest, *model = &u->stage;
    if (pose->stopped) { /* as it looks once everything has settled */
        stage_init(&rest);
        model = &rest;
    }
    if (v.pos.chord >= 0) {
        flower_spec f;
        double since = v.pos.since / per_ms;
        stage_flower_spec(song, v.pos.chord, v.density, &f);
        /* The change is dated back to when it was heard; one found late starts now. */
        stage_show_chord(model, v.pos.chord, &f,
                         pose->stopped ? tnow - 1000.0
                         : u->heard_playing && since < T_S ? tnow - since : tnow);
        sc_chord_symbol(&song->chords[v.pos.chord], song->key_root, song->key_mode,
                        SC_SYMBOL_FULL, cur, NULL);
        sc_chord_symbol(&song->chords[v.pos.next], song->key_root, song->key_mode,
                        SC_SYMBOL_GRID, nxt, NULL);
    }
    v.chord = cur;
    v.next = nxt;

    /* the page over it */
    const int page = u->pick.page;
    overlay_view o;
    memset(&o, 0, sizeof o);
    o.w = v.w;
    o.h = v.h;
    o.now = tnow;
    o.motion = v.motion;
    o.playing = v.playing;
    double bar = tick / (double)SC_TICKS_PER_BAR_44;
    o.step = 16.0 * (bar - floor(bar));
    o.want = edit;
    o.heard = song;
    o.style = band->style;
    o.style_heard = u->heard.serial ? u->heard.style_i : band->style;
    o.density = band->density;
    o.density_heard = v.density;

    /* the chair row shows all eight; otherwise as few as hold the band */
    stage_chair chairs[STAGE_MAX_CHAIRS];
    int count = page == PAGE_CHAIRS ? STAGE_MAX_CHAIRS : stage_seat_players(song, chairs);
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
    if (page == PAGE_CHAIRS)
        v.selected = u->pick.chair;

    overlay_frame f;
    overlay_under(&u->pick, &o, &f);
    v.flower_dx = f.flower_dx;
    v.flower_scale = f.flower_scale;
    if (page == PAGE_CRATE) {
        v.show = 0;
        stage_draw(model, &u->g, &v, tnow);
        overlay_draw_back(&u->g, &u->pick, &o);
    }
    v.show = f.show;
    stage_draw(model, &u->g, &v, tnow);
    overlay_draw(&u->g, &u->pick, &o);

    if (v.mute_hint && !(f.show & STAGE_SHOW_PLAYERS)) { /* the players look over the page */
        stage_layout sl;
        stage_layout_compute(&sl, v.w, v.h, v.chairs);
        gfx_rect(&u->g, 0, sl.feet_y - sl.hit - 24, v.w, v.h, SC_RGB(0x08090C));
        stage_draw_players(model, &u->g, &v, tnow);
    } else if (!v.playing || page != PAGE_NONE) {
        draw_hints(u, page == PAGE_NONE ? SCREEN_STAGE : context(u), &theme_dark, l->out_w / 2,
                   l->out_h - 16);
    }
}

static void draw_screen(ui_state *u, int screen, const layout *l, const ui_band *band, int dark,
                        double swap_override_ms)
{
    const sc_song *song = band->song;
    if (screen == SCREEN_DEMO)
        draw_demo(u, l, song, dark, swap_override_ms);
    else if (screen == SCREEN_BLOOM)
        draw_bloom(u, l, song);
    else if (screen == SCREEN_STAGE) {
        const stage_pose live = { 0, -1, u->motion };
        draw_stage(u, l, band, &live);
    }
}

/* ---- Screenshots --------------------------------------------------------------- */

static void shot(ui_state *u, const layout *l, const char *name)
{
    char path[APP_PATH_MAX + 64];
    snprintf(path, sizeof path, "%s/%s", u->shots_dir, name);
    gfx_flush(&u->g);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, l->out_w, l->out_h, 32,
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
        snprintf(name, sizeof name, "stage-%dx%d-%dch-%s.bmp", l->out_w, l->out_h,
                 stage_seat_players(song, chairs), S[i].name);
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
}

/* The labels follow the band's own state, so a change made anywhere slides them. */
static void pages_service(ui_state *u, const ui_band *band)
{
    double t = now_ms(u);
    int engine = stage_song_engine(band->song), hidden = u->screen != SCREEN_STAGE;
    if (engine != u->pick.cart.to) {
        if (hidden || u->pick.page != PAGE_CART)
            label_slide_reset(&u->pick.cart, engine);
        else
            label_slide_go(&u->pick.cart, engine, u->engine_dir, t);
    }
    if (band->style != u->pick.crate.to) {
        if (hidden || u->pick.page != PAGE_CRATE || u->pick.crate.to < 0)
            label_slide_reset(&u->pick.crate, band->style);
        else
            label_slide_go(&u->pick.crate, band->style, u->style_dir, t);
    }
    if (!hidden && u->pick.page == PAGE_CRATE) { /* flipping through on a held direction */
        int b = press_repeat(&u->press, (1u << BTN_LEFT) | (1u << BTN_RIGHT), u->now_us);
        if (b >= 0)
            do_action(u, b == BTN_RIGHT ? ACT_STYLE_NEXT : ACT_STYLE_PREV, b);
    }
}

int ui_frame(ui_state *u, const layout *l, const ui_band *band, const sc_stats *st, int audio_ok)
{
    if (!u->ok)
        return 0;
    uint64_t t_start = clock_us();
    double tnow = now_ms(u);
    u->now_us = t_start;
    if (audio_ok)
        events_pump(u, st, tnow);
    pages_service(u, band);
    if (!u->log_us)
        u->log_us = t_start;

    gfx_begin(&u->g);
    shots_service(u, l, band);
    if (u->screen == SCREEN_HUD || l->too_small) {
        gfx_end(&u->g);
        u->last_frame_us = 0;
        return 0;
    }
    draw_screen(u, u->screen, l, band, u->dark, -1.0);
    gfx_end(&u->g);

    uint64_t t_end = clock_us();
    double draw = (double)(t_end - t_start) / 1000.0;
    double gap = u->last_frame_us ? (double)(t_start - u->last_frame_us) / 1000.0 : 0.0;
    u->last_frame_us = t_start;
    timing_add(&u->tm[u->screen], draw, gap, &u->g.last);
    timing_add(&u->tot[u->screen], draw, gap, &u->g.last);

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
            timing_print("last 5 s", s, &u->tm[s]);
            memset(&u->tm[s], 0, sizeof u->tm[s]);
        }
        u->log_us = t_end;
    }
    return 1;
}
