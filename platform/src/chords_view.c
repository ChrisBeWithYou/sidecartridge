/* The Chords screen. See chords_view.h. Everything sits on cells of 16 pixels: a larger screen
 * gets taller rows and wider slots, never larger pixels. */
#include "chords_view.h"
#include "bindings.h"
#include "chords_shape.h"
#include "keys.h"
#include "material.h"
#include "song_view.h"
#include "stage_model.h"
#include "theme.h"

#include <stdio.h>
#include <string.h>

#define CELL 16
#define BIT(b) (1u << (b))
#define FAINT SC_RGB(0x6C6973) /* buttons that change nothing now */

/* ---- Symbols -------------------------------------------------------------------------------- */

static int face_has(int face, const char *s)
{
    for (; *s; ++s)
        if (!font_glyph_get(face, *s))
            return 0;
    return 1;
}

/* A chord symbol centred in max_w: large, or with a large root alone, or small. */
static void symbol_center(gfx *g, int cx, int cy, int max_w, uint32_t c, const char *s)
{
    char root[SC_SYMBOL_MAX], rest[SC_SYMBOL_MAX], bass[SC_SYMBOL_MAX], tail[2 * SC_SYMBOL_MAX];
    if (font_measure(FONT_UI_L, s) <= max_w) {
        gfx_text_center(g, FONT_UI_L, cx, cy - 17, c, s);
        return;
    }
    stage_split_symbol(s, root, rest, bass);
    snprintf(tail, sizeof tail, "%s%s", rest, bass);
    const int a = font_measure(FONT_UI_L, root), b = font_measure(FONT_UI_M, tail);
    if (a + b + 1 > max_w) {
        gfx_text_center(g, FONT_UI_M, cx, cy - 8, c, s);
        return;
    }
    const int x = cx - (a + b + 1) / 2;
    gfx_text(g, FONT_UI_L, x, cy - 17, c, root);
    gfx_text(g, FONT_UI_M, x + a + 1, cy - 3, c, tail);
}

/* The face a line of a slot is set in: the small one when it must be, -1 when even that is too wide. */
static int line_face(const char *s, int max_w)
{
    return font_measure(FONT_UI_M, s) <= max_w ? FONT_UI_M : font_measure(FONT_UI_S, s) <= max_w ? FONT_UI_S : -1;
}

static const char *slot_symbol(const chords_view *v, int slot, int limit, char out[SC_SYMBOL_MAX])
{
    sc_chord_symbol(&v->edit->now.chord[slot], v->edit->now.key_root, v->edit->now.key_mode, limit, out, NULL);
    return out;
}

/* ---- Head and slots ------------------------------------------------------------------------------ */

static void head(gfx *g, const chords_view *v, const chords_places *p)
{
    const theme *th = &theme_dark;
    const int y = p->head_h / 2 - 17;
    char key[SC_SYMBOL_MAX], line[80], bars[32], form[SC_MAX_SECTIONS + 1];
    chord_key_name(chord_edit_key(v->edit), key);
    if (v->edit->detail)
        snprintf(line, sizeof line, "CHORD DETAIL"); /* the key has a line of its own there */
    else
        snprintf(line, sizeof line, "%s %s", key, chord_mode_name(v->edit->now.key_mode));
    gfx_text(g, FONT_UI_L, 12, y, th->ink, line);
    bars_text(chord_edit_bars16(v->edit), bars, sizeof bars);
    text_caps(bars);
    form_letters(v->edit->now.chord, v->edit->now.count, form);
    char left[sizeof form + sizeof bars + 4];
    snprintf(left, sizeof left, "%s%s%s", form, form[0] ? "   " : "", bars);
    const int room = v->w - 12 - 24 - 12 - font_measure(FONT_UI_L, line) - font_measure(FONT_UI_M, left) - 12;
    const int bpm = (int)(v->song->tempo_bpm + 0.5f), top = p->head_h / 2 - 8;
    snprintf(line, sizeof line, "%d BPM%s", bpm, v->tempo_waits ? " FROM THE NEXT BAR" : "");
    if (font_measure(FONT_UI_M, line) > room)
        snprintf(line, sizeof line, "%d BPM", bpm);
    gfx_text_right(g, FONT_UI_M, v->w - 12, top, v->tempo_waits ? th->focus : th->ink, line);
    gfx_text_right(g, FONT_UI_M, v->w - 12 - font_measure(FONT_UI_M, line) - 12, top, th->ink, left);
}

static uint32_t slot_colour(const chords_view *v, int slot)
{
    flower_spec f;
    if (slot >= v->song->chord_count)
        return theme_dark.sec;
    stage_flower_spec(v->song, slot, 1, &f);
    return flower_colour[f.hue];
}

/* A bar in the chip's own material: the chord's colour, by how far it is from home. */
static void bar(gfx *g, const chords_view *v, int x, int y, int w, int h, uint32_t colour, double hit)
{
    const float q[8] = { (float)x, (float)y, (float)(x + w), (float)y, (float)(x + w), (float)(y + h),
                         (float)x, (float)(y + h) };
    const material *m = material_of(v->engine);
    mat_shape s;
    memset(&s, 0, sizeof s);
    s.pts = q;
    s.n = 4;
    s.colour = colour;
    s.ground = m->ground;
    s.hit = hit;
    s.phase = 1.0;
    m->fill(g, &s);
}

/* The letter of a section in the corner of its first slot, "A'" when it is not as the first A; lit while the
 * section sounds. Marks that make no form are faint: they are kept, but the band has no form to play. */
static void letter(gfx *g, const chords_view *v, int slot, const chords_box *b)
{
    const chord_edit *e = v->edit;
    const int mark = e->now.chord[slot].section;
    sc_section s[SC_MAX_SECTIONS];
    char text[4];
    if (!mark)
        return;
    const int n = sc_chord_sections(e->now.chord, e->now.count, s, NULL);
    int at = 0;
    while (at < n && s[at].chord != slot)
        ++at;
    snprintf(text, sizeof text, "%c%s", mark > SC_SECTION_LETTERS ? '?' : 'A' + mark - 1, at < n && s[at].varied ? "'" : "");
    const int lit = at < n && v->sounding >= slot && v->sounding < slot + s[at].chords;
    const int w = font_measure(FONT_UI_S, text), arrow = slot == e->cursor && e->advance;
    const int x = b->x + b->w - 7 - w - (arrow ? 14 : 0);
    if (lit)
        gfx_rect(g, x - 3, b->y + 11, w + 6, 15, slot_colour(v, v->sounding));
    gfx_text(g, FONT_UI_S, x, b->y + 12, lit ? theme_dark.label_ink : n ? theme_dark.ink : FAINT, text);
}

static void slots(gfx *g, const chords_view *v, const chords_places *p)
{
    const theme *th = &theme_dark;
    const chord_edit *e = v->edit;
    const int target = chord_edit_target(e);
    for (int i = 0; i < CHORD_SLOTS; ++i) {
        chords_box box;
        if (!chords_slot_box(p, e->now.count, e->cursor, i, &box))
            continue;
        const int x = box.x, y = box.y, w = box.w, h = box.h, cx = x + w / 2;
        const int here = i == e->cursor, heard = i == v->sounding && i < e->now.count;
        if (i < e->now.count) {
            char s[SC_SYMBOL_MAX], mark[16], root[SC_SYMBOL_MAX], rest[SC_SYMBOL_MAX], bass[SC_SYMBOL_MAX];
            const uint32_t c = slot_colour(v, i);
            gfx_rect(g, x, y, w, h, heard ? material_mix(SC_RGB(0x27272F), c, 0.28 + 0.22 * v->pulse) : th->tint);
            bar(g, v, x, y, w, heard ? 14 : 8, c, heard ? v->pulse : 0.0);
            stage_split_symbol(slot_symbol(v, i, SC_SYMBOL_FULL, s), root, rest, bass);
            if (line_face(rest, w - 6) < 0 || line_face(bass, w - 6) < 0)
                stage_split_symbol(slot_symbol(v, i, SC_SYMBOL_GRID, s), root, rest, bass);
            const int rest_face = line_face(rest, w - 6) == FONT_UI_M ? FONT_UI_M : FONT_UI_S;
            const int lines = 1 + (rest[0] != 0) + (bass[0] != 0);
            length_mark(e->now.chord[i].length_16ths, mark, sizeof mark);
            int ty = y + 12 + (h - 12 - 30 - 16 * (lines - 1)) / 2 - (lines == 3 ? 4 : 0);
            if (mark[0] && lines == 2) /* a little lower, clear of the mark */
                ty += 5;
            gfx_text_center(g, FONT_UI_L, cx, ty, th->ink, root);
            ty += 31;
            if (rest[0]) {
                gfx_text_center(g, rest_face, cx, ty + (rest_face == FONT_UI_S ? 2 : 0), th->ink, rest);
                ty += 16;
            }
            if (bass[0])
                gfx_text_center(g, FONT_UI_M, cx, ty, th->ink, bass);
            gfx_text(g, FONT_UI_S, x + 5, y + 12, th->ink, mark);
            letter(g, v, i, &box);
        } else {
            gfx_rect_outline(g, x, y, w, h, 1, i == e->now.count ? th->sec : th->rule);
        }
        if (here)
            gfx_rect_outline(g, x - 1, y - 1, w + 2, h + 2, 4, th->focus);
        else if (e->advance && i == target) { /* where the next chord goes */
            for (int k = 0; k < 4; ++k) {
                const int px = k & 1 ? x + w - 16 : x, py = k & 2 ? y + h - 3 : y;
                gfx_rect(g, px, py, 16, 3, th->focus);
                gfx_rect(g, k & 1 ? x + w - 3 : x, k & 2 ? y + h - 16 : y, 3, 16, th->focus);
            }
        }
        if (here && e->advance) { /* the arrow, over the edge to the next one */
            const float ax = (float)(x + w - 6), ay = (float)(y + 21);
            gfx_rect(g, x + w - 15, y + 19, 10, 5, th->focus);
            gfx_tri(g, ax, ay - 8.0f, ax + 12.0f, ay + 0.5f, ax, ay + 9.0f, th->focus);
        }
    }
}

/* Which half of the song the slots are from, once there are two; the one that sounds beats. */
static void tabs(gfx *g, const chords_view *v, const chords_places *p)
{
    const theme *th = &theme_dark;
    const chord_edit *e = v->edit;
    chords_box b;
    for (int page = 0; chords_tab_box(p, e->now.count, page, &b); ++page) {
        const int here = page == chords_page(e->cursor), heard = v->sounding >= 0 && page == chords_page(v->sounding);
        gfx_rect(g, b.x, b.y, b.w, b.h, here ? th->focus : th->tint);
        if (heard)
            gfx_rect(g, b.x, b.y + b.h - 3, b.w, 3, material_mix(th->sec, here ? th->label_ink : th->ink, v->pulse));
        gfx_text_center(g, FONT_UI_S, b.x + b.w / 2, b.y + (b.h - 3 - font_faces[FONT_UI_S].line) / 2 + 1,
                        here ? th->label_ink : th->ink, chords_tab_text(page));
    }
}

/* ---- The chord under the cursor --------------------------------------------------------------------- */

/* What the progression is called, over the slot's number: between the chord and the edge, or the tabs. */
static void title(gfx *g, const chords_view *v, const chords_places *p, int from, int right, int y)
{
    chords_box tab;
    if (!v->title)
        return;
    if (!v->edit->detail && chords_tab_box(p, v->edit->now.count, 0, &tab))
        right = tab.x - 12;
    const int face = font_measure(FONT_UI_M, v->title) <= right - from ? FONT_UI_M : FONT_UI_S;
    const int wide = font_measure(face, v->title), room = right - from;
    if (room >= 60)
        text_cut(g, face, right - (wide < room ? wide : room), face == FONT_UI_M ? y : y + 2, room, theme_dark.ink, v->title);
}

static void big_chord(gfx *g, const chords_view *v, const chords_places *p, int x, int y, int w, int h)
{
    const theme *th = &theme_dark;
    const chord_edit *e = v->edit;
    const int slot = chord_edit_slot(e), seat = sc_song_find_seat(v->song, SC_SEAT_CHORDS);
    char s[SC_SYMBOL_MAX], more[SC_SYMBOL_MAX], line[64];
    snprintf(line, sizeof line, slot < 0 ? "SLOT %d: EMPTY" : "SLOT %d OF %d", e->cursor + 1, e->now.count);
    gfx_text_right(g, FONT_UI_M, x + w, y + h / 2 - 18, th->sec, line);
    if (slot < 0) {
        gfx_text(g, FONT_UI_L, x, y + h / 2 - 17, th->sec, "press a chord");
        title(g, v, p, x + font_measure(FONT_UI_L, "press a chord") + 12, x + w, y + h / 2 - 39);
        return;
    }
    slot_symbol(v, slot, SC_SYMBOL_FULL, s);
    const int right = font_measure(FONT_UI_M, "SOUNDS AS XXXXXXXXX");
    const int face = face_has(FONT_XL, s) && font_measure(FONT_XL, s) <= w - right ? FONT_XL : FONT_UI_L;
    gfx_text(g, face, x, y + h / 2 - (face == FONT_XL ? CHORDS_NAME_UP : 17), slot_colour(v, slot), s);
    title(g, v, p, x + font_measure(face, s) + 12, x + w, y + h / 2 - 39);
    if (seat < 0 || slot >= v->song->chord_count)
        return;
    const uint16_t add = v->song->frames[slot].add_mask[sc_seat_richness(v->song, seat)];
    sc_chord_sounds_as(&e->now.chord[slot], e->now.key_root, e->now.key_mode, add, SC_SYMBOL_GRID, more, NULL);
    if (strcmp(more, slot_symbol(v, slot, SC_SYMBOL_GRID, s)) != 0) {
        snprintf(line, sizeof line, "SOUNDS AS %s", more);
        gfx_text_right(g, FONT_UI_M, x + w, y + h / 2 + 4, th->ink, line);
    }
}

/* ---- What the thumbs can do ----------------------------------------------------------------------------- */

static const int8_t k_at[8][2] = { { 1, 0 }, { 1, 2 }, { 0, 1 }, { 2, 1 },   /* up, down, left, right */
                                   { 1, 0 }, { 2, 1 }, { 1, 2 }, { 0, 1 } }; /* north, east, south, west */

static void tile(gfx *g, const chords_places *p, int button, int x, int half, const char *text, int word, int lit, int dim,
                 uint32_t edge)
{
    const theme *th = &theme_dark;
    const int w = half / 3, tx = x + k_at[button][0] * w + 2, ty = p->tile_y + k_at[button][1] * p->tile_h + 1;
    gfx_rect(g, tx, ty, w - 4, p->tile_h - 3, lit ? th->focus : dim ? SC_ALPHA(0x27272F, 110) : th->tint);
    if (!dim)
        gfx_rect(g, tx, ty + p->tile_h - 6, w - 4, 3, lit ? th->focus : edge);
    const uint32_t ink = lit ? th->label_ink : dim ? FAINT : th->ink;
    if (word)
        gfx_text_center(g, FONT_UI_L, tx + w / 2 - 2, ty + p->tile_h / 2 - 19, ink, text);
    else
        symbol_center(g, tx + w / 2 - 2, ty + p->tile_h / 2 - 2, w - 10, ink, text);
}

static const char *colour_word(int colour)
{
    static const char *const word[COLOUR_COUNT] = { "", "7TH", "SUS", "9TH", "DOM" };
    return word[colour];
}

static void thumbs(gfx *g, const chords_view *v, const chords_places *p)
{
    static const char *const with[COLOUR_COUNT] = { "", "WITH ITS SEVENTH", "SUSPENDED", "WITH A NINTH",
                                                    "AS A DOMINANT" };
    const theme *th = &theme_dark;
    const chord_edit *e = v->edit;
    const chord_key key = chord_edit_key(e);
    const int half = v->w / 2 - 12, left = 8, right = v->w - 8 - half;
    const int part = v->modifier == BTN_L2, borrow = v->modifier == BTN_SELECT;
    const int bank = part ? !e->bank : e->bank;
    const int colour = v->modifier < 0 ? chord_colour_of(v->direction) : COLOUR_NONE;
    const uint32_t accent = material_of(v->engine)->accent;
    char line[80], text[SC_SYMBOL_MAX];

    /* left: a direction colours the next chord, or with L2 changes the one under the cursor */
    snprintf(line, sizeof line, "%s", part ? "CHANGE THIS CHORD" : borrow ? "" : "HOLD: COLOUR");
    gfx_text_center(g, FONT_UI_M, left + half / 2, p->label_y, th->sec, line);
    for (int b = BTN_UP; b <= BTN_RIGHT; ++b) {
        const int c = chord_colour_of(b);
        sc_slot f;
        int dim = borrow;
        snprintf(text, sizeof text, "%s", colour_word(c));
        if (part) {
            dim = !chord_part_offer(e, c, &f);
            if (!dim)
                chord_name(key, &f, SC_SYMBOL_GRID, text);
        }
        tile(g, p, b, left, half, text, !part || dim, colour == c, dim, th->sec);
    }
    keys_draw_center(g, v->direction >= 0 ? BIT(v->direction) : 0xFu << BTN_UP, left + half / 2,
                     p->tile_y + p->tile_h + p->tile_h / 2, 30, th->sec, th->rule);

    /* right: the chord each face button puts in now */
    if (borrow) {
        char from[SC_SYMBOL_MAX];
        chord_key_name((chord_key){ key.root, (uint8_t)chord_parallel_mode(key.mode) }, from);
        snprintf(line, sizeof line, "BORROWED FROM %s %s", from, chord_mode_name(chord_parallel_mode(key.mode)));
    } else if (colour) {
        snprintf(line, sizeof line, "%s", with[colour]);
    } else {
        snprintf(line, sizeof line, "BANK %s%s", bank ? "B" : "A", part ? " FOR ONE CHORD" : "");
    }
    gfx_text_center(g, FONT_UI_M, right + half / 2, p->label_y, colour || borrow ? th->focus : th->sec, line);
    for (int b = BTN_NORTH; b <= BTN_WEST; ++b) {
        sc_slot f;
        const int any = chord_on_face(key, bank, b, borrow, colour, &f);
        if (!any) /* it is the same chord there, or there is none */
            chord_on_face(key, bank, b, 0, COLOUR_NONE, &f);
        chord_name(key, &f, SC_SYMBOL_GRID, text);
        tile(g, p, b, right, half, text, 0, 0, !any, accent);
    }
    symbol_center(g, right + half / 2, p->tile_y + p->tile_h + p->tile_h / 2, 40, th->sec, bank ? "B" : "A");

    /* below: what comes of it */
    line[0] = '\0';
    if (part) {
        snprintf(line, sizeof line, "%s", chord_edit_slot(e) < 0 ? "nothing to edit here" : "with R2: delete this chord");
    } else if (borrow) {
        snprintf(line, sizeof line, "with R2: redo     let go: detail");
    } else if (colour == COLOUR_LEAD) {
        static const int order[4] = { BTN_SOUTH, BTN_WEST, BTN_EAST, BTN_NORTH };
        size_t n = (size_t)snprintf(line, sizeof line, "leads to");
        for (int i = 0; i < 4; ++i) {
            sc_slot f;
            chord_on_face(key, bank, order[i], 0, colour, &f);
            chord_target_name(key, &f, text);
            n += (size_t)snprintf(line + n, sizeof line - n, "   %s", text);
        }
    } else if (colour) {
        snprintf(line, sizeof line, "%s", v->moves ? "let go: the cursor moves" : "let go: nothing happens");
    } else if (chord_edit_room(e) != CHORD_DONE) {
        snprintf(line, sizeof line, "%s: move the cursor to replace",
                 chord_edit_room(e) == CHORD_LONG ? "32 bars is the most" : "the loop is full");
    } else {
        const int to = chord_edit_target(e);
        snprintf(line, sizeof line, to < e->now.count ? "the next chord replaces slot %d" : "the next chord goes in slot %d", to + 1);
    }
    gfx_text_center(g, FONT_UI_M, v->w / 2, p->line_y + 4, th->ink, line);
}

/* ---- The detail view ------------------------------------------------------------------------------------------ */

static void cell(gfx *g, int x, int y, int w, int h, const char *text, int on, int face)
{
    const theme *th = &theme_dark;
    if (on)
        gfx_rect(g, x + 1, y + 1, w - 2, h - 2, th->focus);
    gfx_text_center(g, face, x + w / 2, y + (h - font_faces[face].line) / 2, on ? th->label_ink : th->ink, text);
}

static void detail(gfx *g, const chords_view *v, const chords_places *p)
{
    const theme *th = &theme_dark;
    const chord_edit *e = v->edit;
    const int row_h = v->h >= 700 ? 28 : 24, x0 = 8;
    int cells_x;
    const int cw = chords_cell_w(p, &cells_x), big = 5 * CELL;
    const int titles = p->head_h + 40, top = titles + 20, bottom = v->h - HINT_BAR_H - big;
    char text[32];

    /* the key line in place of the head's own words */
    gfx_rect(g, x0, p->head_h + 2, v->w - 2 * x0, 34, e->on_key ? SC_RGB(0x27272F) : SC_ALPHA(0x27272F, 120));
    for (int c = 0; c < CHORD_KEY_COLS; ++c) {
        chords_box b;
        int x;
        chords_key_field(p, c, &x, &b);
        chord_detail_text(e, -1, c, text, sizeof text);
        gfx_text(g, FONT_UI_M, x, p->head_h + 11, th->sec, chord_column_name(-1, c));
        cell(g, b.x, b.y, b.w, b.h, text, e->on_key && e->column == c, chords_face(text, b.w - 2));
    }

    for (int c = 0; c < COL_COUNT; ++c)
        gfx_text_center(g, FONT_UI_M, cells_x + c * cw + cw / 2, titles + 2,
                        !e->on_key && c == e->column ? th->focus : th->sec, chord_column_name(0, c));
    const int fit = (bottom - top) / row_h;
    int first = e->cursor - fit / 2;
    if (first > e->now.count - fit) first = e->now.count - fit;
    if (first < 0) first = 0;
    for (int i = first; i < e->now.count && i < first + fit; ++i) {
        const int y = top + (i - first) * row_h, on = !e->on_key && i == e->cursor;
        char s[SC_SYMBOL_MAX];
        gfx_rect(g, x0, y, v->w - 2 * x0, row_h - 2, on ? SC_RGB(0x34343E) : i == v->sounding ? SC_RGB(0x27272F)
                                                                                 : SC_ALPHA(0x27272F, 90));
        bar(g, v, x0, y, 8, row_h - 2, slot_colour(v, i), i == v->sounding ? v->pulse : 0.0);
        snprintf(text, sizeof text, "%d", i + 1);
        gfx_text_right(g, FONT_UI_M, x0 + 32, y + row_h / 2 - 9, th->sec, text);
        gfx_text(g, FONT_UI_M, x0 + 42, y + row_h / 2 - 9, th->ink, slot_symbol(v, i, SC_SYMBOL_GRID, s));
        for (int c = 0; c < COL_COUNT; ++c) {
            chord_detail_text(e, i, c, text, sizeof text);
            cell(g, cells_x + c * cw, y - 1, cw, row_h, text, on && c == e->column,
                 font_measure(FONT_UI_M, text) <= cw - 1 ? FONT_UI_M : FONT_UI_S);
        }
    }
    big_chord(g, v, p, 16, bottom, v->w - 32, big);
}

void chords_draw(gfx *g, const chords_view *v)
{
    chords_places p;
    chords_places_make(&p, v->w, v->h);
    gfx_clear(g, material_of(v->engine)->ground);
    head(g, v, &p);
    if (v->edit->detail) {
        detail(g, v, &p);
        return;
    }
    slots(g, v, &p);
    big_chord(g, v, &p, 16, p.big_y, v->w - 32, p.big_h);
    tabs(g, v, &p);
    thumbs(g, v, &p);
}
