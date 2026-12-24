/* Interface screens: graphics demo, BLOOM, bindings, audio clock, timing log and
 * screenshots. See ui.h. */
#include "ui.h"
#include "motion.h"
#include "theme.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define DESIGN_W 640
#define DESIGN_H 480
#define LOG_EVERY_US 5000000u
#define BUDGET_MS 14.0   /* a frame over this for 30 frames in a row degrades effects */

/* ---- Bindings: the single source of behaviour and footer hints ----------------- */

enum { ACT_PASS = 0, ACT_SCREEN, ACT_SWAP_PREV, ACT_SWAP_NEXT, ACT_THEME };

#define SCR_HUD   (1u << SCREEN_HUD)
#define SCR_DEMO  (1u << SCREEN_DEMO)
#define SCR_BLOOM (1u << SCREEN_BLOOM)
#define SCR_UI    (SCR_DEMO | SCR_BLOOM)
#define SCR_ALL   (SCR_HUD | SCR_UI)

typedef struct ui_binding {
    uint8_t     screens;
    int8_t      hold;    /* button that must be held, -1 = none required */
    uint8_t     button;
    uint8_t     action;  /* ACT_PASS leaves the event to main.c */
    const char *keys;    /* footer hint; NULL = covered by the entry before */
    const char *label;
} ui_binding;

/* First match wins, so entries with a held modifier come first. Select is a tap:
 * it acts on release, and only when nothing else was pressed while it was held,
 * so Select + Start (exit) never changes the screen. */
static const ui_binding bindings[] = {
    { SCR_DEMO, BTN_SELECT, BTN_UP,     ACT_THEME,     "Select+Up", "theme" },
    { SCR_DEMO, BTN_SELECT, BTN_DOWN,   ACT_THEME,     NULL, NULL },
    { SCR_UI,   -1,         BTN_L1,     ACT_SWAP_PREV, "L1 R1", "swap" },
    { SCR_UI,   -1,         BTN_R1,     ACT_SWAP_NEXT, NULL, NULL },
    { SCR_ALL,  -1,         BTN_SELECT, ACT_SCREEN,    "Select", "screen" },
    { SCR_UI,   -1,         BTN_START,  ACT_PASS,      "Start", "play" },
    { SCR_UI,   -1,         BTN_UP,     ACT_PASS,      "Up Down", "tempo" },
    { SCR_UI,   -1,         BTN_DOWN,   ACT_PASS,      NULL, NULL },
    { SCR_UI,   -1,         BTN_LEFT,   ACT_PASS,      "Left Right", "tone" },
    { SCR_UI,   -1,         BTN_RIGHT,  ACT_PASS,      NULL, NULL },
    { SCR_UI,   -1,         BTN_SOUTH,  ACT_PASS,      "Faces", "notes" },
};
#define NBIND ((int)(sizeof bindings / sizeof bindings[0]))

static const char *const screen_names[SCREEN_COUNT] = { "HUD", "DEMO", "BLOOM" };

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

static void chord_label(const sc_chord *c, char *out, size_t cap)
{
    static const char *const roots[12] = { "C", "C#", "D", "Eb", "E", "F",
                                           "F#", "G", "Ab", "A", "Bb", "B" };
    uint8_t t[SC_MAX_CHORD_NOTES];
    int n = sc_chord_tones(c, t);
    unsigned m = 0;
    for (int i = 0; i < n; ++i)
        m |= 1u << (t[i] % 12u);
#define HAS(k) ((m >> (k)) & 1u)
    const char *q = "", *ext = "";
    if (HAS(3) && HAS(6)) {
        q = HAS(10) ? "m7b5" : HAS(9) ? "dim7" : "dim";
    } else {
        if (HAS(4) && HAS(8)) q = "aug";
        else if (HAS(3)) q = "m";
        else if (!HAS(4) && HAS(5)) q = "sus4";
        else if (!HAS(4) && HAS(2)) q = "sus2";
        if (HAS(11)) ext = "maj7";
        else if (HAS(10)) ext = "7";
        else if (HAS(9)) ext = "6";
        if (HAS(2) && (HAS(3) || HAS(4))) ext = *ext ? ext : "add9";
    }
#undef HAS
    if (!strcmp(q, "sus4") && *ext)
        snprintf(out, cap, "%s%ssus4", roots[c->root % 12u], ext);
    else
        snprintf(out, cap, "%s%s%s", roots[c->root % 12u], q, ext);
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
    u->ok = 1;
    printf("ui: start screen %s, theme %s; Select tap cycles HUD, DEMO, BLOOM\n",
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

static void do_action(ui_state *u, int action)
{
    switch (action) {
    case ACT_SCREEN:
        u->screen = (u->screen + 1) % SCREEN_COUNT;
        printf("ui: screen %s\n", screen_names[u->screen]);
        break;
    case ACT_SWAP_PREV: start_swap(u, -1); break;
    case ACT_SWAP_NEXT: start_swap(u, +1); break;
    case ACT_THEME:
        u->dark = !u->dark;
        break;
    default:
        break;
    }
}

int ui_button(ui_state *u, const input_event *e, uint32_t held)
{
    if (!u->ok)
        return 0;
    if (e->button == BTN_SELECT) {
        /* Select acts on release, and main.c still sees it for the exit chord. */
        if (e->down)
            u->select_armed = 1;
        else if (u->select_armed)
            do_action(u, ACT_SCREEN);
        if (!e->down)
            u->select_armed = 0;
        return 0;
    }
    if (e->down && ((held >> BTN_SELECT) & 1u))
        u->select_armed = 0;
    for (int i = 0; i < NBIND; ++i) {
        const ui_binding *b = &bindings[i];
        if (!((b->screens >> u->screen) & 1u) || b->button != e->button)
            continue;
        if (b->hold >= 0 && !((held >> b->hold) & 1u))
            continue;
        if (b->action == ACT_PASS)
            return 0;
        if (e->down)
            do_action(u, b->action);
        return 1;
    }
    return 0;
}

/* ---- Audio clock and heard events ---------------------------------------------- */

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

    while (u->pend_count > 0) {
        sc_ui_event *e = &u->pending[u->pend_head];
        if ((double)e->frame > heard)
            break;
        if (e->type == SC_UI_BEAT) {
            u->heard_bar = e->bar;
            u->heard_beat = e->beat;
        } else if (e->type == SC_UI_TRANSPORT) {
            u->heard_playing = e->pitch != 0;
            if (u->heard_playing) { u->heard_bar = 0; u->heard_beat = 0; }
        }
        bloom_event(&u->bl, e, tnow);
        u->pend_head = (u->pend_head + 1) % UI_PENDING;
        u->pend_count--;
    }
}

/* ---- Footer -------------------------------------------------------------------- */

static void draw_footer(ui_state *u, int screen, const theme *th, int x, int y, int right)
{
    gfx *g = &u->g;
    gfx_rect(g, x, y - 16, right - x, 1, th->rule);
    int pen = x, y_top = y;
    for (int i = 0; i < NBIND; ++i) {
        const ui_binding *b = &bindings[i];
        if (!b->keys || !((b->screens >> screen) & 1u))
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
            out[i] = song->parts[SC_PART_CHORDS].patch.macros[i];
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
            v.muted[p] = song->parts[p].muted;
        u->bl.key_root = song->key_root % 12;
        int i = chord_index_at(song, u->heard_playing ? u->heard_bar : 0,
                               u->heard_playing ? u->heard_beat : 0);
        if (i >= 0) {
            chord_label(&song->chords[i], cur, sizeof cur);
            chord_label(&song->chords[(i + 1) % chord_count(song)], nxt, sizeof nxt);
        }
    }
    v.chord = cur;
    v.next = nxt;
    bloom_draw(&u->bl, &u->g, &u->art, &v, now_ms(u));
}

static void draw_screen(ui_state *u, int screen, const layout *l, const sc_song *song, int dark,
                        double swap_override_ms)
{
    if (screen == SCREEN_DEMO)
        draw_demo(u, l, song, dark, swap_override_ms);
    else if (screen == SCREEN_BLOOM)
        draw_bloom(u, l, song);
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

static void shots_service(ui_state *u, const layout *l, const sc_song *song)
{
    if (!u->shots_dir[0] || l->too_small)
        return;
    double t = now_ms(u);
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

int ui_frame(ui_state *u, const layout *l, const sc_song *song, const sc_stats *st, int audio_ok)
{
    if (!u->ok)
        return 0;
    uint64_t t_start = clock_us();
    double tnow = now_ms(u);
    if (audio_ok)
        events_pump(u, st, tnow);
    if (!u->log_us)
        u->log_us = t_start;

    gfx_begin(&u->g);
    shots_service(u, l, song);
    if (u->screen == SCREEN_HUD || l->too_small) {
        gfx_end(&u->g);
        u->last_frame_us = 0;
        return 0;
    }
    draw_screen(u, u->screen, l, song, u->dark, -1.0);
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
