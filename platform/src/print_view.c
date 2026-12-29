/* The Print page and a live print under way. See print_view.h. */
#include "print_view.h"
#include "app.h"
#include "chord_edit.h"
#include "keys.h"
#include "song_view.h"
#include "motion.h"
#include "stage.h"
#include "theme.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define EDGE  16
#define ROW_H 44
#define GAP   4
#define TAB_W 30
#define BIT(b) (1u << (b))
#define DARK  0x08090C

int print_page_visible(const print_page *p, const print_view *v)
{
    return p->open || (v->motion != MOTION_OFF && v->now - p->t_open < T_S);
}

/* ---- Rows --------------------------------------------------------------------------- */

static void arrow(gfx *g, int cx, int cy, int dir, uint32_t c)
{
    for (int i = 0; i < 5; ++i)
        gfx_rect(g, dir < 0 ? cx - 8 + 3 * i : cx + 5 - 3 * i, cy - 3 - 3 * i, 3, 6 + 6 * i, c);
}

static void row(gfx *g, const print_page *p, const print_view *v, int i, int x, int y, int w)
{
    const theme *th = &theme_dark;
    const int on = i == p->row, applies = print_row_applies(p, i), ty = y + ROW_H / 2 - 10;
    char value[24], loud[40];
    const char *note = i == PROW_TO && !print_page_to_file(p) ? volume_print_note(v->volume, loud, sizeof loud) : NULL;
    gfx_rect(g, x, y, w, ROW_H, SC_ALPHA(DARK, on ? 244 : 226));
    if (on) {
        for (int k = 0; k < 2; ++k) {
            const int dir = k ? 1 : -1, tx = k ? x + w - TAB_W : x;
            const int hot = p->nudge == dir && v->now - p->t_nudge < T_M;
            const double push = hot && v->motion != MOTION_OFF
                                    ? 5.0 * (1.0 - motion_progress(v->now, p->t_nudge, T_M)) : 0.0;
            gfx_rect(g, tx, y, TAB_W, ROW_H, hot ? th->flash : th->focus);
            arrow(g, tx + TAB_W / 2 + dir * (int)push, y + ROW_H / 2, dir, th->label_ink);
        }
        gfx_rect_outline(g, x, y, w, ROW_H, 3, th->focus);
    }
    print_row_value(p, i, value, sizeof value);
    gfx_text(g, FONT_UI_M, x + TAB_W + 14, ty, on ? th->focus : applies ? th->ink : th->sec,
             print_row_name(p, i));
    gfx_text(g, FONT_UI_L, x + 148, y + ROW_H / 2 - 19, applies ? th->ink : th->sec, value);
    const int turn_up = note && !volume_full(v->volume); /* a hint, so it stands out */
    gfx_text_right(g, FONT_UI_M, x + w - TAB_W - 14, ty, (applies && on) || turn_up ? th->ink : th->sec,
                   note ? note : print_row_note(p, i));
}

/* ---- What will come out ----------------------------------------------------------------- */

static void number(double v, char *out, size_t cap)
{
    const int whole = v - floor(v) < 0.005 || v - floor(v) > 0.995;
    snprintf(out, cap, whole ? "%.0f" : "%.2f", v);
}

static int players(gfx *g, const print_view *v, int x, int y, int w)
{
    static const char *const word[] = { "", "MUTED", "OUT", "YOU", "OUT", "" };
    int n = 0, k = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        n += v->sum->seat[i] != OUT_EMPTY;
    if (!n)
        return 0;
    const int pitch = w / n > 78 ? 78 : w / n;
    for (int c = 0; c < SC_MAX_SEATS; ++c) {
        const int seat = stage_chair_seat(c), how = v->sum->seat[seat];
        if (how == OUT_EMPTY)
            continue;
        const int cx = x + pitch / 2 + k++ * pitch;
        stage_draw_figure(g, (int)stage_player_for_role(v->song->seats[seat].role),
                          v->song->seats[seat].patch.engine, (float)cx, (float)(y + 36), 34.0f,
                          how != IN_PRINT, 0.0);
        if (how == IN_PRINT) { /* a tick */
            gfx_line(g, (float)cx - 7.0f, (float)y + 47.0f, (float)cx - 2.0f, (float)y + 52.0f, 3.0f,
                     theme_dark.focus);
            gfx_line(g, (float)cx - 2.0f, (float)y + 52.0f, (float)cx + 8.0f, (float)y + 42.0f, 3.0f,
                     theme_dark.focus);
        } else {
            gfx_text_center(g, FONT_UI_M, cx, y + 38, theme_dark.sec, word[how]);
        }
    }
    return n * pitch;
}

static void summary(gfx *g, const print_page *p, const print_view *v, int x, int y, int w, int h)
{
    const theme *th = &theme_dark;
    const print_summary *s = v->sum;
    const int left = x + 14, right = x + w - 14, one_shot = print_page_shots(p);
    char line[96], a[16], b[16];
    gfx_rect(g, x, y, w, h, SC_ALPHA(DARK, 226));
    int pen = left + gfx_text(g, FONT_UI_M, left, y + 8, th->focus, "YOU GET") + 14;

    /* how long, first of all */
    number(s->seconds, a, sizeof a);
    if (s->folders) { /* how long a sound is shows when it is made */
        snprintf(line, sizeof line, "%d %s, each as long as it sounds", s->files, s->files == 1 ? "file" : "files");
    } else if (s->more_loops) {
        snprintf(line, sizeof line, "2 files of %d and %d slices, %s s", s->loops, s->more_loops, a);
    } else if (s->files > 1) {
        snprintf(line, sizeof line, "%d files of %d slices, %s s", s->files, s->loops, a);
    } else if (one_shot) {
        snprintf(line, sizeof line, "%d slices, %s s", s->loops, a);
    } else {
        number(s->bars, b, sizeof b);
        if (p->what == WHAT_CHOPS)
            snprintf(line, sizeof line, "%s bars, %s s", b, a);
        else
            snprintf(line, sizeof line, "%s bars x %d %s, %s s", b, s->loops,
                     p->what == WHAT_SESSION ? "takes" : s->loops == 1 ? "loop" : "loops", a);
    }
    pen += gfx_text(g, FONT_UI_M, pen, y + 8, th->ink, line) + 24;
    const int name_w = font_measure(FONT_UI_M, v->chords); /* which chords: they may not be heard yet */
    text_cut(g, FONT_UI_M, right - name_w > pen ? right - name_w : pen, y + 8, right - pen, th->sec, v->chords);

    /* the band's own numbers, for the sampler's settings */
    number((double)s->tempo, a, sizeof a);
    char key[SC_SYMBOL_MAX];
    chord_key_name((chord_key){ v->song->key_root, v->song->key_mode }, key);
    snprintf(line, sizeof line, "%s%s%s BPM   %s %s", v->style, *v->style ? "   " : "", a,
             key, chord_mode_name(v->song->key_mode));
    pen = left + gfx_text(g, FONT_UI_M, left, y + 30, th->ink, line) + 12;
    if (s->moved && !one_shot) {
        snprintf(line, sizeof line, "exact: %.4f", (double)s->fitted);
        if (pen + font_measure(FONT_UI_M, line) <= right)
            gfx_text(g, FONT_UI_M, pen, y + 30, th->sec, line);
    }
    players(g, v, left, y + 54, w - 28);
    if (print_page_to_file(p)) {
        int n = snprintf(line, sizeof line, s->folders ? "in prints/%s/" : "prints/%s.wav", s->name);
        if (s->folders > 1)
            snprintf(line + n, sizeof line - (size_t)n, " and a second folder");
        else if (s->files > 1 && !s->folders)
            snprintf(line + n, sizeof line - (size_t)n, " and %d more", s->files - 1);
        gfx_text(g, FONT_UI_M, left, y + 116, th->sec, line);
    } else {
        int you = 0, left_out = 0;
        for (int i = 0; i < SC_MAX_SEATS; ++i) {
            you |= s->seat[i] == OUT_LEAD;
            left_out |= s->seat[i] != IN_PRINT && s->seat[i] != OUT_EMPTY;
        }
        gfx_text(g, FONT_UI_M, left, y + 116, th->sec,
                 you ? "Outline: not in it. YOU: the melody is yours to add."
                     : left_out ? "Outline: not in it." : "Everyone is in it.");
    }
}

/* ---- The one big button --------------------------------------------------------------------- */

static void action(gfx *g, const print_page *p, const print_view *v, int x, int y, int w, int h)
{
    const theme *th = &theme_dark;
    const print_status *st = v->st;
    const char *big, *small;
    char line[96];
    uint32_t plate = th->focus;
    int button = 1;
    small = NULL;
    if (st->saving) {
        big = st->keeping ? "YOUR TAKE" : "STOP";
        button = !st->keeping;
        snprintf(line, sizeof line, "SAVING %d%%", (int)(100.0 * st->saved));
        small = line;
    } else if (!v->sum->ok) {
        big = v->sum->why;
        plate = th->sec;
        button = 0;
    } else {
        big = print_page_to_file(p) ? v->sum->files > 1 ? "SAVE THE FILES" : "SAVE THE FILE"
                                    : "PRINT TO THE SAMPLER";
    }
    gfx_rect(g, x, y, w, h, plate);
    if (st->saving) { /* the plate fills up */
        gfx_rect(g, x + 3, y + 3, w - 6, h - 6, SC_ALPHA(DARK, 235));
        gfx_rect(g, x + 3, y + 3, (int)((double)(w - 6) * ease_clamp(st->saved)), h - 6,
                 SC_ALPHA(th->focus, 110));
    }
    const uint32_t ink = th->label_ink;
    int tw = font_measure(FONT_UI_L, big), kw = button ? 40 + 12 : 0;
    int tx = x + (w - tw - kw) / 2;
    if (st->saving) {
        gfx_text(g, FONT_UI_L, x + 24, y + h / 2 - 19, th->ink, small);
        tx = x + w - tw - kw - 24;
        if (button)
            gfx_rect(g, tx - 10, y + 3, tw + kw + 31, h - 6, th->focus);
    }
    if (button)
        keys_draw(g, BIT(BTN_SOUTH), tx, y + h / 2 - 20, 40, ink, SC_ALPHA(DARK, 90));
    gfx_text(g, FONT_UI_L, tx + kw, y + h / 2 - 19, st->saving && !button ? th->ink : ink, big);
}

void print_page_draw(gfx *g, const print_page *p, const print_view *v)
{
    const theme *th = &theme_dark;
    const int w = v->w - 2 * EDGE, bottom = v->h - 24;
    int y = 8;
    if (v->motion != MOTION_OFF) {
        const double t = v->now - p->t_open;
        y += p->open ? (int)(24.0 * (1.0 - ease_out(motion_progress(t, 0.0, T_M))))
                     : (int)((v->motion == MOTION_CALM ? 24.0 : (double)v->h) * ease_in(t / T_S));
    }
    gfx_rect(g, EDGE, y, w, bottom - 8, SC_ALPHA(DARK, 200)); /* one ground for all of it */
    const int dy = y - 8, act_h = 60, sum_h = 140;
    for (int i = 0; i < PROW_COUNT; ++i, y += ROW_H + GAP)
        row(g, p, v, i, EDGE, y, w);
    /* a tall screen leaves air between the parts; a low one has just enough */
    const int spare = bottom + dy - y - act_h - sum_h - 2 * GAP;
    const int air = spare > 0 ? spare / 3 : 0;
    y += air;
    const print_status *st = v->st;
    summary(g, p, v, EDGE, y, w, sum_h);
    if (st->result && !st->saving) { /* over the file name: how it went */
        const int good = st->how == SAVE_OK;
        char line[96];
        gfx_rect(g, EDGE, y + 112, w, 28, good ? th->ink : SC_RGB(0xFF7A66));
        if (good && st->folders)
            snprintf(line, sizeof line, "SAVED  %d %s in prints/%s%s", st->files, st->files == 1 ? "file" : "files",
                     st->name, st->folders > 1 ? " and one more" : "");
        else if (good && st->files > 1)
            snprintf(line, sizeof line, "SAVED  prints/%s and %d more", st->name, st->files - 1);
        else if (good)
            snprintf(line, sizeof line, "SAVED  prints/%s%s", st->name, st->line ? "  and your line alone" : "");
        else
            snprintf(line, sizeof line, "%s", save_text((save_result)st->how));
        gfx_text_center(g, FONT_UI_M, EDGE + w / 2, y + 117, th->label_ink, line);
    }
    if (st->hearing && !st->saving) { /* the same place: what is heard now */
        char line[96];
        gfx_rect(g, EDGE, y + 112, w, 28, th->focus);
        if (st->sound)
            snprintf(line, sizeof line, "YOU HEAR %d OF %d: %s", st->sound, st->sounds, st->word);
        else
            snprintf(line, sizeof line, "GETTING THE EFFECTS READY");
        for (char *c = line; *c; ++c)
            *c = (char)(*c >= 'a' && *c <= 'z' ? *c - 32 : *c);
        gfx_text_center(g, FONT_UI_M, EDGE + w / 2, y + 117, th->label_ink, line);
    }
    y += sum_h + GAP + air;
    action(g, p, v, EDGE, y, w, bottom + dy - y - air < act_h ? bottom + dy - y : act_h);
}

/* ---- A live print ---------------------------------------------------------------------------- */

static void big_center(gfx *g, int cx, int y, int max_w, uint32_t c, const char *s)
{
    const int face = font_measure(FONT_XL, s) <= max_w ? FONT_XL : FONT_UI_L;
    gfx_text_center(g, face, cx, y, c, s);
}

static void big_number(gfx *g, int cx, int y, int scale, uint32_t c, int n)
{
    char s[12];
    snprintf(s, sizeof s, "%d", n);
    gfx_pix(g, scale, cx - pix_measure(s, scale) / 2, y, c, s);
}

void print_live_draw(gfx *g, const print_view *v, const live_print *l)
{
    const theme *th = &theme_dark;
    const int cx = v->w / 2, cy = v->h / 2, w = v->w - 2 * EDGE;
    const int arming = l->phase == LIVE_WAIT || l->phase == LIVE_CLICKS || l->phase == LIVE_ARM;
    char line[64];
    uint32_t edge = arming ? th->focus : l->phase == LIVE_DONE ? th->ink : SC_RGB(0xFF5A4A);

    /* a frame round everything: yellow to arm, red while it runs, white when it is over */
    gfx_rect_outline(g, 0, 0, v->w, v->h, PRINT_LIVE_EDGE, edge);
    gfx_rect(g, EDGE, EDGE, w, v->h - 2 * EDGE, SC_ALPHA(DARK, 222));

    if (arming) {
        const int wait = l->phase == LIVE_CLICKS;
        big_center(g, cx, cy - 190, w, th->focus, wait ? "COUNT-IN" : "ARM YOUR");
        big_center(g, cx, cy - 124, w, th->focus, wait ? "DO NOT ARM YET" : "SAMPLER");
        if (l->beats_to_go > 0)
            big_number(g, cx, cy - 40, 18, th->ink, l->beats_to_go);
        if (!v->strip)
            gfx_text_center(g, FONT_UI_M, cx, cy + 100, th->ink,
                            wait ? "four clicks now, then silence: arm it in the silence"
                                 : "beats until it starts. It is silent until then.");
    } else if (l->phase == LIVE_PLAYING) {
        big_center(g, cx, cy - 190, w, edge, "PRINTING");
        snprintf(line, sizeof line, "BAR %d OF %d", l->bar, l->bars);
        big_center(g, cx, cy - 100, w, th->ink, line);
        snprintf(line, sizeof line, "LOOP %d OF %d", l->loop, l->loops);
        gfx_text_center(g, FONT_UI_L, cx, cy - 20, l->loops > 1 ? th->ink : th->sec, line);
        /* every bar of the print a box, the ones gone by filled */
        const int n = l->bars * l->loops, bx = EDGE + 20, bw = w - 40;
        for (int i = 0; i < n && n <= 64; ++i) {
            const int x0 = bx + bw * i / n, x1 = bx + bw * (i + 1) / n;
            const double fill = ease_clamp(l->done * (double)n - (double)i);
            const int box = x1 - x0 - (i % l->bars == l->bars - 1 ? 6 : 2);
            gfx_rect(g, x0, cy + 40, box, 36, SC_ALPHA(th->ink, 50));
            gfx_rect(g, x0, cy + 40, (int)((double)box * fill), 36, edge);
        }
        snprintf(line, sizeof line, "%d seconds to go", (int)(l->seconds_left + 0.999));
        if (!v->strip)
            gfx_text_center(g, FONT_UI_M, cx, cy + 100, th->ink, line);
    } else {
        big_center(g, cx, cy - 150, w, th->ink, "DONE");
        snprintf(line, sizeof line, "%d BARS PRINTED", l->bars * l->loops);
        gfx_text_center(g, FONT_UI_L, cx, cy - 60, th->ink, line);
        gfx_text_center(g, FONT_UI_M, cx, cy, th->ink, "Stop your sampler now.");
    }
    char bpm[16];
    number((double)v->st->plan.tempo_bpm, bpm, sizeof bpm);
    snprintf(line, sizeof line, "%s BPM", bpm);
    if (l->phase != LIVE_DONE && !v->strip)
        gfx_text_center(g, FONT_UI_L, cx, cy + 122, th->ink, line);
    gfx_text_center(g, FONT_UI_M, cx, cy + PRINT_LIVE_FOOT, th->focus,
                    l->phase == LIVE_DONE ? "press any button to go back" : "Start stops the print. Hold R1 to play a melody.");

    /* the downbeat, hard: the whole screen white, then gone */
    const double since = l->since_downbeat;
    if (since >= 0.0 && since < T_M && v->motion != MOTION_OFF)
        gfx_rect(g, 0, 0, v->w, v->h, SC_ALPHA(th->flash, (uint32_t)(255.0 * (1.0 - since / T_M))));
}
