/* The progression being written. See chord_edit.h. No SDL. */
#include "chord_edit.h"

#include <stdio.h>
#include <string.h>

enum { PART_SUS = 1, PART_POWER = 2, PART_NINTH = 4, PART_LEAD = 8 };
enum { MERGE_NONE = 0, MERGE_LOAD, MERGE_STYLE, MERGE_FLIP, MERGE_KEY, MERGE_MODE, MERGE_HALF, MERGE_FORM, MERGE_CELL = 0x100 };

/* ---- What a slot sounds like --------------------------------------------------------------- */

static sc_harmony_frame frame_of(chord_key key, const sc_slot *f)
{
    sc_harmony_frame h;
    const sc_chord c = chord_make(f);
    sc_harmony_compile_one(key.root, key.mode, &c, NULL, &h);
    return h;
}

static int same_sound(chord_key key, const sc_slot *a, const sc_slot *b)
{
    const sc_harmony_frame x = frame_of(key, a), y = frame_of(key, b);
    return x.root_pc == y.root_pc && x.bass_pc == y.bass_pc && x.stated_mask == y.stated_mask;
}

/* Semitones from the tonic to the root of a degree with an accidental. */
static int root_above_tonic(int mode, int degree, int accidental)
{
    sc_slot f;
    memset(&f, 0, sizeof f);
    f.degree = (uint8_t)degree;
    f.accidental = (uint8_t)accidental;
    return frame_of((chord_key){ 0, (uint8_t)mode }, &f).root_pc;
}

/* The triad and the seventh a slot comes to, whatever the key had to add. */
static void resolve(chord_key key, const sc_slot *f, uint8_t *triad, uint8_t *seventh)
{
    sc_slot plain = *f;
    int third = 4, fifth = 7;
    plain.tensions = 0;
    plain.bass_iv = 0;
    const sc_harmony_frame h = frame_of(key, &plain);
    *seventh = SC_SEV_NONE;
    for (int i = 0; i < h.tone_count; ++i) {
        const int iv = h.tone_iv[i];
        switch (h.tone_role[i]) {
        case SC_ROLE_THIRD:     third = iv; break;
        case SC_ROLE_FIFTH:
        case SC_ROLE_ALT_FIFTH: fifth = iv; break;
        case SC_ROLE_SEVENTH:
            *seventh = iv == 11 ? SC_SEV_MAJ7 : iv == 9 ? SC_SEV_DIM7 : SC_SEV_B7;
            break;
        case SC_ROLE_SIXTH:     *seventh = SC_SEV_SIX; break;
        default: break;
        }
    }
    if (f->triad_explicit)
        *triad = f->triad;
    else if (third == 3)
        *triad = fifth == 6 ? SC_TRIAD_DIM : SC_TRIAD_MIN;
    else
        *triad = fifth == 8 ? SC_TRIAD_AUG : SC_TRIAD_MAJ;
    if (*triad == SC_TRIAD_DIM && *seventh == SC_SEV_SIX)
        *seventh = SC_SEV_DIM7;
}

/* ---- Chords on buttons ----------------------------------------------------------------------- */

int chord_colour_of(int button)
{
    switch (button) {
    case BTN_UP:    return COLOUR_SEVENTH;
    case BTN_DOWN:  return COLOUR_SUS;
    case BTN_LEFT:  return COLOUR_NINTH;
    case BTN_RIGHT: return COLOUR_LEAD;
    default:        return COLOUR_NONE;
    }
}

int chord_parallel_mode(int mode)
{
    switch (mode) {
    case SC_MODE_MINOR:
    case SC_MODE_DORIAN:
    case SC_MODE_PHRYGIAN: return SC_MODE_MAJOR;
    default:               return SC_MODE_MINOR;
    }
}

/* The eighth slot: the borrowed chord that is wanted most in each mode. */
static void eighth(int mode, sc_slot *f)
{
    static const struct { uint8_t degree, accidental, triad_explicit, triad; } k[SC_MODE_COUNT] = {
        [SC_MODE_MAJOR]          = { 6, SC_ACC_FLAT, 0, 0 },
        [SC_MODE_MINOR]          = { 1, SC_ACC_FLAT, 0, 0 },
        [SC_MODE_DORIAN]         = { 1, SC_ACC_FLAT, 0, 0 },
        [SC_MODE_MIXOLYDIAN]     = { 3, SC_ACC_NATURAL, 1, SC_TRIAD_MIN },
        [SC_MODE_PHRYGIAN]       = { 4, SC_ACC_NATURAL, 1, SC_TRIAD_MAJ },
        [SC_MODE_LYDIAN]         = { 6, SC_ACC_FLAT, 0, 0 },
        [SC_MODE_HARMONIC_MINOR] = { 1, SC_ACC_FLAT, 0, 0 },
        [SC_MODE_MELODIC_MINOR]  = { 6, SC_ACC_FLAT, 0, 0 },
        [SC_MODE_LOCRIAN]        = { 6, SC_ACC_NATURAL, 1, SC_TRIAD_MAJ }
    };
    mode = mode >= 0 && mode < SC_MODE_COUNT ? mode : 0;
    f->degree = k[mode].degree;
    f->accidental = k[mode].accidental;
    f->triad_explicit = k[mode].triad_explicit;
    f->triad = k[mode].triad;
}

static void colour_on(sc_slot *f, int colour)
{
    switch (colour) {
    case COLOUR_SEVENTH:
        f->seventh_auto = 1;
        f->seventh = SC_SEV_NONE;
        break;
    case COLOUR_SUS:
        f->triad_explicit = 1;
        f->triad = SC_TRIAD_SUS4;
        break;
    case COLOUR_NINTH:
        if (!f->seventh_auto && f->seventh == SC_SEV_NONE)
            f->seventh_auto = 1;
        f->tensions |= SC_TEN_9;
        break;
    case COLOUR_LEAD:
        f->triad = f->triad_explicit && f->triad == SC_TRIAD_SUS4 ? SC_TRIAD_SUS4 : SC_TRIAD_MAJ;
        f->triad_explicit = 1;
        f->seventh_auto = 0;
        f->seventh = SC_SEV_B7;
        break;
    default:
        break;
    }
}

int chord_on_face(chord_key key, int bank, int button, int borrowed, int colour, sc_slot *out)
{
    static const int8_t degree[2][4] = { { 5, 4, 0, 3 }, { -1, 2, 1, 6 } }; /* N E S W */
    if (button < BTN_NORTH || button > BTN_WEST)
        return 0;
    memset(out, 0, sizeof *out);
    const int d = degree[bank != 0][button - BTN_NORTH];
    if (d < 0) {
        if (borrowed)
            return 0;
        eighth(key.mode, out);
    } else {
        out->degree = (uint8_t)d;
        if (borrowed) {
            uint8_t h[4];
            sc_slot_pack(h, out);
            if (!sc_slot_borrow(h, key.mode))
                return 0;
            sc_slot_unpack(h, out);
        }
    }
    colour_on(out, colour);
    return 1;
}

sc_chord chord_make(const sc_slot *f)
{
    sc_chord c;
    memset(&c, 0, sizeof c);
    sc_slot_pack(c.h, f);
    c.top_tone = -1;
    c.top_octave = 4;
    c.length_16ths = 16;
    return c;
}

void chord_name(chord_key key, const sc_slot *f, int limit, char out[SC_SYMBOL_MAX])
{
    const sc_chord c = chord_make(f);
    sc_chord_symbol(&c, key.root, key.mode, limit, out, NULL);
}

void chord_key_name(chord_key key, char out[SC_SYMBOL_MAX])
{
    sc_slot f;
    memset(&f, 0, sizeof f);
    f.triad_explicit = 1; /* a major chord's name is its root alone */
    f.triad = SC_TRIAD_MAJ;
    chord_name(key, &f, SC_SYMBOL_FULL, out);
}

const char *chord_mode_name(int mode)
{
    static const char *const name[SC_MODE_COUNT] = {
        "MAJOR", "MINOR", "DORIAN", "MIXOLYDIAN", "PHRYGIAN", "LYDIAN", "HARM. MINOR", "MEL. MINOR",
        "LOCRIAN"
    };
    return name[mode >= 0 && mode < SC_MODE_COUNT ? mode : 0];
}

void chord_target_name(chord_key key, const sc_slot *f, char out[SC_SYMBOL_MAX])
{
    const int above = root_above_tonic(key.mode, f->degree, f->accidental) + 5;
    sc_slot to;
    memset(&to, 0, sizeof to);
    sc_slot_set_root(&to, key.root, key.mode, key.root + above, SC_TRIAD_MAJ);
    if (to.accidental != SC_ACC_NATURAL) {
        to.triad_explicit = 1;
        to.triad = SC_TRIAD_MAJ;
    }
    chord_name(key, &to, SC_SYMBOL_GRID, out);
}

int chord_voicing(const sc_harmony_frame *f, int richness, uint8_t out[CHORD_VOICES])
{
    if (richness < 0) richness = 0;
    if (richness >= SC_RICHNESS_LEVELS) richness = SC_RICHNESS_LEVELS - 1;
    const int root = f->root_pc >= 7 ? 48 + f->root_pc : 60 + f->root_pc; /* G below middle C, up to F# */
    int n = 0;
    if (f->bass_iv) /* a slash bass sits under the root */
        out[n++] = (uint8_t)(root + f->bass_iv - 12);
    for (int i = 0; i < f->tone_count && n < CHORD_VOICES; ++i)
        out[n++] = (uint8_t)(root + f->tone_iv[i] + (f->tone_role[i] == SC_ROLE_TENSION ? 12 : 0));
    const unsigned add = f->add_mask[richness] & ~(unsigned)f->stated_mask;
    for (int iv = 1; iv < 12 && n < CHORD_VOICES; ++iv)
        if ((add >> iv) & 1u)
            out[n++] = (uint8_t)(root + iv + (iv < 9 ? 12 : 0)); /* a ninth, not a second */
    return n;
}

/* ---- The progression --------------------------------------------------------------------------- */

chord_key chord_edit_key(const chord_edit *e)
{
    return (chord_key){ e->now.key_root, e->now.key_mode };
}

int chord_edit_slot(const chord_edit *e)
{
    return e->cursor < e->now.count ? e->cursor : -1;
}

int chord_edit_target(const chord_edit *e)
{
    return e->advance ? e->cursor + 1 : e->cursor;
}

/* ---- Lengths ---------------------------------------------------------------------------------- */

static int added_up(const sc_chord *chords, int count)
{
    int n = 0;
    for (int i = 0; i < count; ++i)
        n += chords[i].length_16ths;
    return n;
}

int chord_loop_16ths(const sc_chord *chords, int count)
{
    const int n = added_up(chords, count);
    return n > CHORD_LOOP_MAX ? CHORD_LOOP_MAX : n || !count ? n : 16;
}

int chord_edit_bars16(const chord_edit *e)
{
    return chord_loop_16ths(e->now.chord, e->now.count);
}

/* Whether the loop can get this much longer. One that is too long already, from a file, may still get
 * shorter. */
static int fits(const chord_edit *e, int more)
{
    return more <= 0 || added_up(e->now.chord, e->now.count) + more <= CHORD_LOOP_MAX;
}

static int next_length(const chord_edit *e)
{
    const int n = e->now.count ? e->now.chord[e->now.count - 1].length_16ths : 0;
    return n ? n : 16;
}

chord_result chord_edit_room(const chord_edit *e)
{
    const int to = chord_edit_target(e);
    return to >= CHORD_SLOTS ? CHORD_FULL : to >= e->now.count && !fits(e, next_length(e)) ? CHORD_LONG : CHORD_DONE;
}

int chord_edit_odd(const chord_edit *e)
{
    for (int i = 0; i < e->now.count; ++i)
        if (e->now.chord[i].length_16ths & 1)
            return i;
    return -1;
}

static void fraction(int sixteenths, char *out, size_t cap)
{
    int under = 16;
    while (sixteenths && sixteenths % 2 == 0 && under > 1)
        sixteenths /= 2, under /= 2;
    snprintf(out, cap, "%d/%d", sixteenths, under);
}

void bars_text(int sixteenths, char *out, size_t cap)
{
    const int bars = sixteenths / 16, rest = sixteenths % 16;
    char more[16] = "";
    if (rest % 4)
        fraction(rest, more, sizeof more);
    else if (rest)
        snprintf(more, sizeof more, "%d %s", rest / 4, rest == 4 ? "beat" : "beats");
    if (bars || !rest)
        snprintf(out, cap, "%d %s%s%s", bars, bars == 1 ? "bar" : "bars", rest ? " " : "", more);
    else
        snprintf(out, cap, "%s", more);
}

void length_text(int sixteenths, char *out, size_t cap)
{
    if (sixteenths == 8)
        snprintf(out, cap, "1/2 bar");
    else if (sixteenths % 16 == 0 || sixteenths == 4)
        bars_text(sixteenths, out, cap);
    else if (sixteenths % 4 == 0 && sixteenths < 400)
        snprintf(out, cap, "%d beats", sixteenths / 4);
    else if (sixteenths % 4 == 0) { /* a hundred beats and more, from a file: "25 1/4" bars, to fit the column */
        char part[8];
        fraction(sixteenths % 16, part, sizeof part);
        snprintf(out, cap, "%d %s", sixteenths / 16, part);
    } else
        fraction(sixteenths, out, cap);
}

void length_mark(int sixteenths, char *out, size_t cap)
{
    if (sixteenths == 16 || sixteenths == 0)
        snprintf(out, cap, "%s", sixteenths ? "" : "0");
    else if (sixteenths % 16 == 0)
        snprintf(out, cap, "x%d", sixteenths / 16);
    else
        fraction(sixteenths, out, cap);
}

void text_caps(char *s)
{
    for (; *s; ++s)
        if (*s >= 'a' && *s <= 'z')
            *s = (char)(*s - 'a' + 'A');
}

void form_letters(const sc_chord *chords, int count, char out[SC_MAX_SECTIONS + 1])
{
    sc_section s[SC_MAX_SECTIONS];
    const int n = sc_chord_sections(chords, count, s, NULL);
    for (int i = 0; i < n; ++i)
        out[i] = (char)('A' + s[i].letter - 1);
    out[n] = '\0';
}

void form_text(const sc_chord *chords, int count, int narrow, char *out, size_t cap)
{
    char form[SC_MAX_SECTIONS + 1], bars[32];
    const int n = chord_loop_16ths(chords, count);
    form_letters(chords, count, form);
    bars_text(n, bars, sizeof bars);
    if (form[0] && narrow) /* a form is whole bars */
        snprintf(out, cap, "%s %d", form, n / 16);
    else
        snprintf(out, cap, "%s%s%s", form, form[0] ? " " : "", bars);
}

/* Everything but the mark of a section, which changes nothing about the chord that sounds. */
static int same_chord(const sc_chord *a, const sc_chord *b)
{
    sc_chord c = *b;
    c.section = a->section;
    return !memcmp(a, &c, sizeof c);
}

int chord_edit_sounding(const chord_edit *e, const sc_song *heard, int slot)
{
    const sc_chord *a = heard->chords, *b = e->now.chord;
    const int n = heard->chord_count, m = e->now.count, least = n < m ? n : m;
    int head = 0, tail = 0; /* chords both have at the start, and at the end */
    if (slot < 0 || slot >= n)
        return -1;
    while (head < least && same_chord(&a[head], &b[head]))
        ++head;
    while (tail < least - head && same_chord(&a[n - 1 - tail], &b[m - 1 - tail]))
        ++tail;
    if (slot < head)
        return slot;
    if (slot >= n - tail)
        return slot + m - n;
    if (n == m && (head + tail == n - 1 || same_chord(&a[slot], &b[slot])))
        return slot; /* one chord was changed where it is: its slot is the one being played */
    return -1;
}

/* ---- Where chords come from ------------------------------------------------------------------- */

static void take_source(chord_song *s, int source)
{
    sc_song song;
    if (source == CHORD_SOURCE_EMPTY) { /* key and mode are what one starts from */
        memset(s->chord, 0, sizeof s->chord);
        memset(s->was, 0, sizeof s->was);
        s->count = 0;
        s->source = CHORD_SOURCE_EMPTY;
        return;
    }
    memset(&song, 0, sizeof song);
    sc_song_demo(&song);
    if (source >= 0 && (sc_song_apply_progression(&song, source) || sc_song_apply_style_prog(&song, source, false)))
        s->source = (int16_t)source;
    else
        s->source = CHORD_SOURCE_DEMO;
    memset(s->was, 0, sizeof s->was);
    memcpy(s->chord, song.chords, sizeof s->chord);
    s->count = song.chord_count > CHORD_SLOTS ? CHORD_SLOTS : song.chord_count;
    s->key_mode = song.key_mode;
}

void chord_edit_init(chord_edit *e)
{
    sc_song song;
    memset(e, 0, sizeof *e);
    memset(&song, 0, sizeof song);
    sc_song_demo(&song);
    e->now.key_root = song.key_root;
    take_source(&e->now, CHORD_SOURCE_DEMO);
}

void chord_edit_open(chord_edit *e, const sc_song *song, int source)
{
    memset(e, 0, sizeof *e);
    e->now.count = song->chord_count > CHORD_SLOTS ? CHORD_SLOTS : song->chord_count;
    memcpy(e->now.chord, song->chords, e->now.count * sizeof e->now.chord[0]);
    e->now.key_root = song->key_root;
    e->now.key_mode = song->key_mode;
    e->now.source = (int16_t)(source >= 0 ? source : e->now.count ? CHORD_SOURCE_DEMO : CHORD_SOURCE_EMPTY);
}

void chord_edit_apply(const chord_edit *e, sc_song *song)
{
    memset(song->chords, 0, sizeof song->chords);
    memcpy(song->chords, e->now.chord, sizeof e->now.chord);
    song->chord_count = e->now.count;
    song->key_root = e->now.key_root;
    song->key_mode = e->now.key_mode;
}

/* ---- Undo ---------------------------------------------------------------------------------------- */

static chord_step *step_at(chord_edit *e, int i)
{
    return &e->step[(e->head + i) % CHORD_HISTORY];
}

/* Call before a change at `slot`. The same `merge` twice in a row makes one step. Moving the cursor ends
 * that, but not for what styles bring, for flipping or for forms: there is nothing to tell apart until something
 * is changed, and that makes a step of its own. */
static int by_itself(int merge) { return merge == MERGE_STYLE || merge == MERGE_FLIP || merge == MERGE_FORM; }

static void step_begin(chord_edit *e, int slot, int merge)
{
    if (merge != MERGE_NONE && e->undos && !e->redos &&
        (merge == e->merge || (by_itself(merge) && step_at(e, e->undos - 1)->by == merge))) {
        e->merge = merge;
        return;
    }
    e->redos = 0;
    if (e->undos == CHORD_HISTORY) { /* the oldest one goes */
        e->head = (e->head + 1) % CHORD_HISTORY;
        e->undos--;
    }
    chord_step *s = step_at(e, e->undos++);
    s->song = e->now;
    s->slot = (int8_t)slot;
    s->whole = merge == MERGE_LOAD || merge == MERGE_STYLE || merge == MERGE_FLIP;
    s->by = (uint8_t)(s->whole || by_itself(merge) ? merge : MERGE_NONE);
    s->feel_style = -1;
    s->feel_from = s->feel_to = 0;
    s->tempo_from = s->tempo_to = 0.0f;
    e->merge = merge;
}

/* Call after it: remembers the arrow, and forgets a step that came back to where it began. */
static void step_end(chord_edit *e)
{
    chord_step *s = step_at(e, e->undos - 1);
    s->advance = (uint8_t)e->advance;
    if (e->merge != MERGE_NONE && !memcmp(&s->song, &e->now, sizeof e->now)) {
        e->undos--;
        e->merge = MERGE_NONE;
    }
    e->last_written = 0;
}

/* After undo, redo and delete the cursor may be past the end. */
static void cursor_keep(chord_edit *e)
{
    if (e->cursor > e->now.count)
        e->cursor = e->now.count;
    if (e->cursor > CHORD_SLOTS - 1)
        e->cursor = CHORD_SLOTS - 1;
    if (e->cursor < 0)
        e->cursor = 0;
    if (e->cursor >= e->now.count)
        e->advance = 0;
    if (e->detail && !e->on_key && e->cursor >= e->now.count) { /* the view shows filled slots only */
        if (e->now.count)
            e->cursor = e->now.count - 1;
        else
            e->on_key = 1, e->column = 0;
    }
}

static void step_swap(chord_edit *e, chord_step *s, int redo)
{
    const chord_song was = e->now;
    e->now = s->song;
    s->song = was;
    if (s->slot >= 0) {
        e->cursor = s->slot;
        e->on_key = 0;
    } else {
        e->cursor = redo ? 0 : e->cursor;
    }
    e->advance = redo && s->advance;
    e->merge = MERGE_NONE;
    e->last_written = 0;
    cursor_keep(e);
    if (e->on_key && e->column >= CHORD_KEY_COLS)
        e->column = 0;
}

int chord_undo(chord_edit *e)
{
    if (!e->undos)
        return 0;
    e->undos--;
    e->redos++;
    step_swap(e, step_at(e, e->undos), 0);
    return 1;
}

int chord_redo(chord_edit *e)
{
    if (!e->redos)
        return 0;
    e->redos--;
    e->undos++;
    step_swap(e, step_at(e, e->undos - 1), 1);
    return 1;
}

int chord_step_whole(const chord_edit *e, int redo)
{
    if (redo ? !e->redos : !e->undos)
        return 0;
    return e->step[(e->head + e->undos - (redo ? 0 : 1)) % CHORD_HISTORY].whole;
}

void chord_step_feel_mark(chord_edit *e, int style, int from, int to)
{
    if (!e->undos || e->merge == MERGE_NONE) /* the pick came back to where it began: there is no step */
        return;
    chord_step *s = step_at(e, e->undos - 1);
    if (s->feel_style != style || s->feel_to != from) { /* the first of a run, or changed by hand within it */
        s->feel_style = (int8_t)style;
        s->feel_from = (uint8_t)from;
        s->tempo_from = s->tempo_to = 0.0f; /* and so for the tempo */
    }
    s->feel_to = (uint8_t)to;
}

void chord_step_tempo_mark(chord_edit *e, float from, float to)
{
    if (!e->undos || e->merge == MERGE_NONE)
        return;
    chord_step *s = step_at(e, e->undos - 1);
    if (s->tempo_to < from || s->tempo_to > from) /* the first of a run, or changed by hand within it */
        s->tempo_from = from;
    s->tempo_to = to;
}

chord_step *chord_step_next(chord_edit *e, int redo)
{
    if (redo ? !e->redos : !e->undos)
        return NULL;
    return step_at(e, e->undos - (redo ? 0 : 1));
}

int chord_step_feel(const chord_edit *e, int redo, int style, int feel)
{
    if (style < 0 || (redo ? !e->redos : !e->undos))
        return feel;
    const chord_step *s = &e->step[(e->head + e->undos - (redo ? 0 : 1)) % CHORD_HISTORY];
    if (s->feel_style != style || feel != (redo ? s->feel_from : s->feel_to))
        return feel;
    return redo ? s->feel_to : s->feel_from;
}

/* ---- Placing ---------------------------------------------------------------------------------------- */

static void remember(uint8_t h[4], chord_memory *m, int part, const sc_slot *f)
{
    sc_slot_pack(h, f);
    m->has |= (uint8_t)part;
}

/* Writes the coloured chord; what it was without the colour is where the steps lead back to. */
static void write_slot(chord_edit *e, int slot, const sc_slot *bare, const sc_slot *f)
{
    chord_memory *m = &e->now.was[slot];
    sc_slot_pack(e->now.chord[slot].h, f);
    memset(m, 0, sizeof *m);
    remember(m->sus, m, PART_SUS, bare);
    remember(m->ninth, m, PART_NINTH, bare);
    remember(m->lead, m, PART_LEAD, bare);
}

chord_result chord_place(chord_edit *e, int button, int bank, int borrowed, int colour, sc_chord *heard)
{
    sc_slot bare, f;
    const int to = chord_edit_target(e);
    e->last_written = 0;
    if (!chord_on_face(chord_edit_key(e), bank, button, borrowed, COLOUR_NONE, &bare))
        return CHORD_NOTHING;
    f = bare;
    colour_on(&f, colour);
    *heard = chord_make(&f);
    e->last_button = button;
    e->last_bank = bank;
    const chord_result room = chord_edit_room(e);
    if (room != CHORD_DONE) {
        e->merge = MERGE_NONE;
        return room;
    }
    step_begin(e, to, MERGE_NONE);
    if (to >= e->now.count) {
        heard->length_16ths = (uint16_t)next_length(e);
        e->now.chord[to] = *heard;
        e->now.count = (uint8_t)(to + 1);
    }
    write_slot(e, to, &bare, &f);
    e->cursor = to;
    e->advance = 1;
    step_end(e);
    e->last_written = 1;
    return CHORD_DONE;
}

chord_result chord_recolour(chord_edit *e, int colour, sc_chord *heard)
{
    sc_slot bare, f;
    if (!chord_on_face(chord_edit_key(e), e->last_bank, e->last_button, 0, COLOUR_NONE, &bare))
        return CHORD_NOTHING;
    f = bare;
    colour_on(&f, colour);
    *heard = chord_make(&f);
    if (!e->last_written) /* for the reason it was not placed */
        return chord_edit_room(e) == CHORD_LONG ? CHORD_LONG : CHORD_FULL;
    write_slot(e, e->cursor, &bare, &f);
    return CHORD_DONE;
}

void chord_move(chord_edit *e, int button)
{
    const int last = e->now.count < CHORD_SLOTS ? e->now.count : CHORD_SLOTS - 1;
    int to = e->cursor;
    switch (button) {
    case BTN_LEFT:  to -= 1; break;
    case BTN_RIGHT: to += 1; break;
    case BTN_UP:    to -= CHORD_ROW; break;
    case BTN_DOWN: /* the next row, as far along as it is filled */
        to += CHORD_ROW;
        if (to > last && last / CHORD_ROW > e->cursor / CHORD_ROW)
            to = last;
        break;
    default: return;
    }
    if (to >= 0 && to <= last)
        e->cursor = to;
    e->advance = 0; /* also at the edge: the next chord replaces this one */
    e->merge = MERGE_NONE;
    e->last_written = 0;
}

/* ---- One part at a time -------------------------------------------------------------------------------- */

static void take_triad(sc_slot *f, const uint8_t h[4])
{
    f->triad_explicit = sc_slot_triad_explicit(h);
    f->triad = sc_slot_triad(h);
}

static void take_seventh(sc_slot *f, const uint8_t h[4])
{
    f->seventh_auto = sc_slot_seventh_auto(h);
    f->seventh = sc_slot_seventh(h);
}

static int has_seventh(const sc_slot *f)
{
    return f->seventh_auto || f->seventh != SC_SEV_NONE;
}

static void part_next(chord_key key, sc_slot *f, chord_memory *m, int colour)
{
    const int triad = f->triad_explicit ? f->triad : -1;
    switch (colour) {
    case COLOUR_SEVENTH:
        if (f->seventh_auto) {
            f->seventh_auto = 0;
            f->seventh = SC_SEV_SIX;
        } else {
            f->seventh_auto = f->seventh == SC_SEV_NONE;
            f->seventh = SC_SEV_NONE;
        }
        break;

    case COLOUR_SUS:
        if (triad == SC_TRIAD_SUS4) {
            f->triad = SC_TRIAD_SUS2;
        } else if (triad == SC_TRIAD_SUS2) {
            remember(m->power, m, PART_POWER, f);
            f->triad = SC_TRIAD_POWER; /* which has nothing but its fifth */
            f->seventh_auto = 0;
            f->seventh = SC_SEV_NONE;
            f->tensions = 0;
        } else if (triad == SC_TRIAD_POWER) {
            if (m->has & PART_POWER) {
                take_seventh(f, m->power);
                f->tensions = sc_slot_tensions(m->power);
            }
            f->triad_explicit = 0;
            f->triad = 0;
            if (m->has & PART_SUS)
                take_triad(f, m->sus);
            m->has &= (uint8_t)~PART_POWER;
        } else {
            remember(m->sus, m, PART_SUS, f);
            f->triad_explicit = 1;
            f->triad = SC_TRIAD_SUS4;
        }
        break;

    case COLOUR_NINTH:
        if (!(f->tensions & SC_TEN_9)) {
            remember(m->ninth, m, PART_NINTH, f);
            colour_on(f, COLOUR_NINTH);
        } else if (has_seventh(f)) {
            f->seventh_auto = 0;
            f->seventh = SC_SEV_NONE;
        } else {
            f->tensions &= (uint8_t)~SC_TEN_9;
            if (m->has & PART_NINTH)
                take_seventh(f, m->ninth);
        }
        break;

    case COLOUR_LEAD: {
        const int dominant = !f->seventh_auto && f->seventh == SC_SEV_B7 &&
                             (triad == SC_TRIAD_MAJ || triad == SC_TRIAD_SUS4);
        const int here = root_above_tonic(key.mode, f->degree, f->accidental);
        if (!dominant) {
            remember(m->lead, m, PART_LEAD, f);
            colour_on(f, COLOUR_LEAD);
            break;
        }
        if (m->has & PART_LEAD) {
            const int from = root_above_tonic(key.mode, sc_slot_degree(m->lead), sc_slot_accidental(m->lead));
            if ((from + 6) % 12 == here) { /* it is the substitute already: back to the start */
                f->degree = sc_slot_degree(m->lead);
                f->accidental = sc_slot_accidental(m->lead);
                take_triad(f, m->lead);
                take_seventh(f, m->lead);
                break;
            }
        } else {
            remember(m->lead, m, PART_LEAD, f); /* it came as a dominant */
        }
        sc_slot_set_root(f, key.root, key.mode, key.root + here + 6, triad);
        break;
    }
    default:
        break;
    }
}

/* The next choice that sounds different. 0 = there is none. */
static int part_step(const chord_edit *e, int colour, sc_slot *f, chord_memory *m)
{
    const int slot = chord_edit_slot(e);
    if (slot < 0 || colour <= COLOUR_NONE || colour >= COLOUR_COUNT)
        return 0;
    const chord_key key = chord_edit_key(e);
    sc_slot was;
    sc_slot_unpack(e->now.chord[slot].h, &was);
    if (colour != COLOUR_SUS && was.triad_explicit && was.triad == SC_TRIAD_POWER)
        return 0; /* step Down first, to leave the power chord */
    *f = was;
    *m = e->now.was[slot];
    for (int i = 0; i < 4; ++i) {
        part_next(key, f, m, colour);
        if (!same_sound(key, &was, f))
            return 1;
    }
    return 0;
}

int chord_part_offer(const chord_edit *e, int colour, sc_slot *out)
{
    chord_memory m;
    return part_step(e, colour, out, &m);
}

chord_result chord_part(chord_edit *e, int colour)
{
    sc_slot f;
    chord_memory m;
    e->last_written = 0;
    if (chord_edit_slot(e) < 0)
        return CHORD_NO_SLOT;
    if (!part_step(e, colour, &f, &m))
        return CHORD_NOTHING;
    step_begin(e, e->cursor, MERGE_NONE);
    sc_slot_pack(e->now.chord[e->cursor].h, &f);
    e->now.was[e->cursor] = m;
    step_end(e);
    return CHORD_DONE;
}

/* ---- Sections --------------------------------------------------------------------------------------------- */

/* The first chord's mark alone says nothing. */
static void lone_mark_off(chord_song *s)
{
    for (int i = 1; i < s->count; ++i)
        if (s->chord[i].section)
            return;
    s->chord[0].section = 0;
}

/* The forms one can step to, and how long their parts are to each other: bars of `unit` times `size`. */
static const struct { char name[5]; uint8_t size[4], unit[3]; } k_forms[] = {
    { "AABA", { 1, 1, 1, 1 }, { 8, 4 } },  { "ABAB", { 1, 1, 1, 1 }, { 8, 4 } }, { "AAB", { 1, 1, 1 }, { 4, 8 } },
    { "AB", { 1, 1 }, { 4, 8, 16 } },      { "ABAC", { 1, 1, 1, 1 }, { 8, 4 } }, { "AABB", { 1, 1, 1, 1 }, { 4, 8 } },
    { "ABC", { 1, 1, 2 }, { 4, 8 } }
};
enum { FORMS = (int)(sizeof k_forms / sizeof k_forms[0]) };

typedef struct piece { int from, count, letter; } piece; /* chords, and the mark on the first; 0 = goes on */

static chord_result put_together(const chord_song *base, const piece *p, int n, chord_song *out)
{
    int chords = 0, length = 0;
    for (int i = 0; i < n; ++i) {
        chords += p[i].count;
        length += added_up(&base->chord[p[i].from], p[i].count);
    }
    if (length > CHORD_LOOP_MAX)
        return CHORD_LONG;
    if (chords > CHORD_SLOTS)
        return CHORD_MANY;
    *out = *base;
    memset(out->chord, 0, sizeof out->chord);
    memset(out->was, 0, sizeof out->was);
    out->count = (uint8_t)chords;
    for (int i = 0, at = 0; i < n; at += p[i++].count) {
        memcpy(&out->chord[at], &base->chord[p[i].from], (size_t)p[i].count * sizeof out->chord[0]);
        memcpy(&out->was[at], &base->was[p[i].from], (size_t)p[i].count * sizeof out->was[0]);
        for (int k = 0; k < p[i].count; ++k)
            out->chord[at + k].section = 0;
        out->chord[at].section = (uint8_t)p[i].letter;
    }
    return CHORD_DONE;
}

static void marks_off(chord_song *s)
{
    for (int i = 0; i < s->count; ++i)
        s->chord[i].section = 0;
}

/* The marks of a form on the loop as it is, if it has one of the lengths and chords start where parts do. */
static int marked_in_place(const chord_song *base, int form, chord_song *out)
{
    const int total = added_up(base->chord, base->count);
    for (int u = 0; u < 3 && k_forms[form].unit[u]; ++u) {
        int slot = 0, at = 0, from = 0, i = 0;
        *out = *base;
        marks_off(out);
        for (; k_forms[form].name[i]; ++i) {
            while (slot < base->count && at < from)
                at += base->chord[slot++].length_16ths;
            if (slot >= base->count || at != from)
                break;
            out->chord[slot].section = (uint8_t)(k_forms[form].name[i] - 'A' + 1);
            from += 16 * k_forms[form].unit[u] * k_forms[form].size[i];
        }
        if (!k_forms[form].name[i] && from == total)
            return 1;
    }
    return 0;
}

/* A form out of the chords from before the run. A loop without one is A, and B and C begin as copies of it;
 * with one, each letter is its first statement, and one that is missing begins as A. */
static chord_result form_make(const chord_song *base, int form, chord_song *out)
{
    sc_section s[SC_MAX_SECTIONS];
    char have[SC_MAX_SECTIONS + 1];
    piece p[2 * SC_MAX_SECTIONS];
    const char *name = k_forms[form].name;
    const int parts = sc_chord_sections(base->chord, base->count, s, NULL), total = added_up(base->chord, base->count);
    int n = 0;
    form_letters(base->chord, base->count, have);
    if (!strcmp(name, have)) {
        *out = *base;
        return CHORD_DONE;
    }
    if (total % 16)
        return CHORD_NOT_BARS;
    if (!parts && total < 16 * SC_SECTION_MIN_BARS)
        return CHORD_SHORT;
    for (int i = 0; name[i]; ++i) {
        const int letter = name[i] - 'A' + 1;
        piece one = { 0, base->count, letter };
        int found = 0;
        for (int want = letter, k; parts && !found && want; want = want == 1 ? 0 : 1) /* its own, or A */
            for (k = 0; k < parts && !found; ++k)
                if (s[k].letter == want) {
                    one = (piece){ s[k].chord, s[k].chords, letter };
                    found = want;
                }
        if (parts && !found)
            one = (piece){ s[0].chord, s[0].chords, letter };
        p[n++] = one;
        for (int again = 1; again < k_forms[form].size[i] && found != letter; ++again) {
            one.letter = 0; /* made of another part, it is as long as the form has it */
            p[n++] = one;
        }
    }
    const chord_result r = put_together(base, p, n, out);
    return r != CHORD_DONE && !parts && marked_in_place(base, form, out) ? CHORD_DONE : r;
}

/* The next form that can be made. Steps in a run all start from the chords before it, so NONE, which is the one
 * between the last and the first, leads back to a loop that had none. dir 0: NONE. */
static chord_result form_step(chord_edit *e, int dir)
{
    if (!e->now.count)
        return CHORD_NO_SLOT;
    const chord_step *top = e->undos && !e->redos ? step_at(e, e->undos - 1) : NULL;
    const chord_song base = top && top->by == MERGE_FORM ? top->song : e->now;
    char had[SC_MAX_SECTIONS + 1], has[SC_MAX_SECTIONS + 1];
    chord_result why = CHORD_NOTHING;
    int own = 1, at = 0; /* one marked by hand has a place of its own among them, after the last */
    form_letters(base.chord, base.count, had);
    form_letters(e->now.chord, e->now.count, has);
    for (int i = 0; i < FORMS; ++i) {
        own = own && strcmp(had, k_forms[i].name) != 0;
        if (!strcmp(has, k_forms[i].name))
            at = i + 1;
    }
    own = own && had[0];
    if (own && !at && has[0])
        at = FORMS + 1;
    const int places = FORMS + 1 + own;
    for (int k = 1; k <= places; ++k) {
        const int to = dir ? ((at + dir * k) % places + places) % places : 0;
        chord_song s = base;
        chord_result r = CHORD_DONE;
        if (to == 0)
            marks_off(&s);
        else if (to <= FORMS)
            r = form_make(&base, to - 1, &s);
        if (r != CHORD_DONE) {
            if (why == CHORD_NOTHING || to == 4) /* AB takes the least: what stops it is the reason */
                why = r;
            continue;
        }
        if (!memcmp(&s, &e->now, sizeof s))
            continue;
        if (dir && !to && !had[0] && !has[0]) /* only marks that are no form would go: that is not a step to one */
            continue;
        step_begin(e, -1, MERGE_FORM);
        e->now = s;
        e->advance = 0;
        step_end(e);
        cursor_keep(e);
        return CHORD_DONE;
    }
    return why;
}

/* Whether a part starts at this chord, and which: nothing, A, B, C. The first chord has a letter while another
 * has one. */
static chord_result part_set(chord_edit *e, int slot, int dir, int merge)
{
    chord_song s = e->now;
    const int run = merge == e->merge && e->undos && !e->redos, mark = s.chord[slot].section;
    int marks = 0, to = 0;
    for (int i = 0; i < s.count; ++i)
        marks += i != slot && s.chord[i].section;
    if (added_up(s.chord, slot) % 16) { /* one that is left from before can go */
        if (!mark)
            return CHORD_OFF_BAR;
    } else if (dir) {
        to = (mark + dir + SC_SECTION_LETTERS + 1) % (SC_SECTION_LETTERS + 1);
    }
    if (!slot && marks && !to)
        to = dir > 0 ? 1 : dir < 0 ? SC_SECTION_LETTERS : mark;
    if (to && slot && !s.chord[0].section) {
        s.chord[0].section = 1;
        ++marks;
    }
    if (to && marks >= SC_MAX_SECTIONS)
        return CHORD_PARTS;
    s.chord[slot].section = (uint8_t)to;
    if (slot && !to && marks == 1) /* only the first chord's is left: as it was before the second came */
        s.chord[0].section = run ? step_at(e, e->undos - 1)->song.chord[0].section : 0;
    if (!memcmp(&s, &e->now, sizeof s))
        return CHORD_NOTHING;
    step_begin(e, slot, merge);
    e->now = s;
    step_end(e);
    return CHORD_DONE;
}

/* The part a slot is in, or -1. */
static int part_at(const sc_section *s, int n, int slot)
{
    for (int i = 0; i < n; ++i)
        if (slot >= s[i].chord && slot < s[i].chord + s[i].chords)
            return i;
    return -1;
}

int chord_part_letter(const chord_edit *e)
{
    sc_section s[SC_MAX_SECTIONS];
    const int n = sc_chord_sections(e->now.chord, e->now.count, s, NULL);
    const int here = e->on_key ? -1 : part_at(s, n, chord_edit_slot(e));
    for (int i = 0; here >= 0 && i < n; ++i)
        if (i != here && s[i].letter == s[here].letter)
            return s[here].letter;
    return 0;
}

chord_result chord_part_copy(chord_edit *e)
{
    sc_section s[SC_MAX_SECTIONS];
    piece p[SC_MAX_SECTIONS];
    chord_song made;
    const int slot = e->on_key ? -1 : chord_edit_slot(e);
    if (slot < 0)
        return CHORD_NO_SLOT;
    const int n = sc_chord_sections(e->now.chord, e->now.count, s, NULL), here = part_at(s, n, slot);
    if (here < 0)
        return CHORD_NO_FORM;
    if (!chord_part_letter(e))
        return CHORD_ONLY;
    int cursor = slot;
    for (int i = 0; i < n; ++i) {
        const sc_section *from = &s[s[i].letter == s[here].letter ? here : i];
        p[i] = (piece){ from->chord, from->chords, s[i].letter };
        if (i < here)
            cursor += p[i].count - s[i].chords;
    }
    const chord_result r = put_together(&e->now, p, n, &made);
    if (r != CHORD_DONE)
        return r;
    if (made.count == e->now.count && !memcmp(made.chord, e->now.chord, sizeof made.chord))
        return CHORD_ALIKE;
    step_begin(e, slot, MERGE_NONE);
    e->now = made;
    e->cursor = cursor;
    e->advance = 0;
    step_end(e);
    return CHORD_DONE;
}

void chord_form_fault(const chord_edit *e, char *out, size_t cap)
{
    sc_form_why why;
    const chord_song *s = &e->now;
    int marks = 0, off = 0, at = 0;
    (void)sc_chord_sections(s->chord, s->count, NULL, &why);
    for (int i = 0; i < s->count; at += s->chord[i++].length_16ths) {
        marks += s->chord[i].section != 0;
        if (s->chord[i].section && at % 16 && !off)
            off = s->chord[i].section;
    }
    out[0] = '\0';
    if (why == SC_FORM_OFF_BAR)
        snprintf(out, cap, "PART %c MUST START ON A BAR LINE", 'A' + off - 1);
    else if (why == SC_FORM_SHORT)
        snprintf(out, cap, "PARTS NEED 2 BARS OR MORE");
    else if (why == SC_FORM_LOOP)
        snprintf(out, cap, "%s", at % 16 ? "A FORM NEEDS WHOLE BARS" : "32 BARS IS THE MOST");
    else if (why == SC_FORM_COUNT && marks > 1)
        snprintf(out, cap, "%d PARTS IS THE MOST", SC_MAX_SECTIONS);
}

/* ---- Whole slots ------------------------------------------------------------------------------------------ */

chord_result chord_delete(chord_edit *e)
{
    const int slot = e->detail && e->on_key ? -1 : chord_edit_slot(e);
    if (slot < 0)
        return CHORD_NO_SLOT;
    step_begin(e, slot, MERGE_NONE);
    chord_song *s = &e->now;
    const size_t rest = (size_t)(s->count - 1 - slot);
    const uint8_t mark = s->chord[slot].section;
    if (mark && rest && !s->chord[slot + 1].section) /* the section starts at the chord after it now */
        s->chord[slot + 1].section = mark;
    memmove(&s->chord[slot], &s->chord[slot + 1], rest * sizeof s->chord[0]);
    memmove(&s->was[slot], &s->was[slot + 1], rest * sizeof s->was[0]);
    s->count--;
    memset(&s->chord[s->count], 0, sizeof s->chord[0]);
    memset(&s->was[s->count], 0, sizeof s->was[0]);
    if (mark)
        lone_mark_off(s);
    e->advance = 0;
    step_end(e);
    cursor_keep(e);
    return CHORD_DONE;
}

void chord_lock(chord_edit *e)
{
    e->bank = !e->bank;
    e->last_written = 0;
}

void chord_song_of(chord_song *s, int source)
{
    memset(s, 0, sizeof *s);
    take_source(s, source);
}

int chord_edit_as_loaded(const chord_edit *e)
{
    chord_song s;
    chord_song_of(&s, e->now.source);
    if (s.count && s.key_mode != e->now.key_mode) /* the same degrees, other chords */
        return 0;
    return s.count == e->now.count && !memcmp(s.chord, e->now.chord, s.count * sizeof s.chord[0]);
}

int chord_source_find(const char *id)
{
    for (int i = 0; i < sc_progression_count(); ++i)
        if (!strcmp(id, sc_progression_id(i)))
            return i;
    return sc_style_prog_find(id); /* -1 as well when there is none */
}

const char *chord_source_name(int source)
{
    sc_style_prog p;
    const char *id = source < 0 ? NULL : sc_style_prog_info(source, &p) ? p.id : sc_progression_id(source);
    return source == CHORD_SOURCE_EMPTY ? "empty" : id ? id : "starter";
}

void chord_source_text(chord_key key, int source, char *out, size_t cap)
{
    chord_song s;
    memset(&s, 0, sizeof s);
    s.key_mode = key.mode;
    take_source(&s, source);
    chord_symbols((chord_key){ key.root, s.key_mode }, s.chord, s.count, out, cap);
}

int chord_source_16ths(int source)
{
    chord_song s;
    memset(&s, 0, sizeof s);
    take_source(&s, source);
    return chord_loop_16ths(s.chord, s.count);
}

int chord_source_mode(int source)
{
    chord_song s;
    memset(&s, 0, sizeof s);
    take_source(&s, source);
    return s.key_mode;
}

void chord_symbols(chord_key key, const sc_chord *chords, int count, char *out, size_t cap)
{
    size_t n = 0;
    out[0] = '\0';
    for (int i = 0; i < count; ++i) {
        char sym[SC_SYMBOL_MAX];
        sc_chord_symbol(&chords[i], key.root, key.mode, SC_SYMBOL_GRID, sym, NULL);
        if (n + strlen(sym) + 2 > cap)
            break;
        n += (size_t)snprintf(out + n, cap - n, "%s%s", i ? " " : "", sym);
    }
}

static void load(chord_edit *e, int source, int key_root, int merge)
{
    step_begin(e, -1, merge);
    take_source(&e->now, source);
    e->now.key_root = (uint8_t)key_root;
    e->cursor = 0;
    e->advance = 0;
    step_end(e);
    cursor_keep(e);
}

void chord_load(chord_edit *e, int source) { load(e, source, e->now.key_root, MERGE_LOAD); }

void chord_load_with_style(chord_edit *e, int source, int key_root) { load(e, source, key_root, MERGE_STYLE); }

void chord_flip_load(chord_edit *e, int source) { load(e, source, e->now.key_root, MERGE_FLIP); }

void chord_flip_own(chord_edit *e, const chord_song *own)
{
    const uint8_t root = e->now.key_root;
    step_begin(e, -1, MERGE_FLIP);
    e->now = *own;
    e->now.key_root = root;
    e->cursor = 0;
    e->advance = 0;
    step_end(e);
    cursor_keep(e);
}

int chord_flipped(const chord_edit *e)
{
    return e->undos && e->step[(e->head + e->undos - 1) % CHORD_HISTORY].by == MERGE_FLIP;
}

int chord_flip_back(chord_edit *e) { return chord_flipped(e) && chord_undo(e); }

void chord_take(chord_edit *e, const sc_chord *chords, int count, int mode)
{
    count = count < 0 ? 0 : count > CHORD_SLOTS ? CHORD_SLOTS : count;
    step_begin(e, -1, MERGE_LOAD);
    memset(e->now.chord, 0, sizeof e->now.chord);
    memset(e->now.was, 0, sizeof e->now.was);
    memcpy(e->now.chord, chords, (size_t)count * sizeof chords[0]);
    e->now.count = (uint8_t)count;
    e->now.key_mode = (uint8_t)mode;
    e->now.source = (int16_t)(count ? CHORD_SOURCE_DEMO : CHORD_SOURCE_EMPTY);
    e->cursor = 0;
    e->advance = 0;
    step_end(e);
    cursor_keep(e);
}

/* ---- The detail view ---------------------------------------------------------------------------------------- */

static const uint8_t k_triads[] = { SC_TRIAD_MAJ, SC_TRIAD_MIN, SC_TRIAD_DIM, SC_TRIAD_AUG,
                                    SC_TRIAD_SUS2, SC_TRIAD_SUS4, SC_TRIAD_POWER };
static const uint8_t k_sevenths[] = { SC_SEV_NONE, SC_SEV_B7, SC_SEV_MAJ7, SC_SEV_SIX, SC_SEV_DIM7 };
static const struct { uint8_t bits; const char *name; } k_tensions[] = {
    { 0, "-" }, { SC_TEN_9, "9" }, { SC_TEN_B9, "b9" }, { SC_TEN_S9, "#9" }, { SC_TEN_11, "11" },
    { SC_TEN_S11, "#11" }, { SC_TEN_13, "13" }, { SC_TEN_B13, "b13" }, { SC_TEN_9 | SC_TEN_13, "9 13" }
};
#define LEN(a) ((int)(sizeof(a) / sizeof(a)[0]))

static int wrap(int v, int n) { return ((v % n) + n) % n; }

void chord_detail_toggle(chord_edit *e)
{
    e->detail = !e->detail;
    e->merge = MERGE_NONE;
    e->last_written = 0;
    e->on_key = e->detail && chord_edit_slot(e) < 0; /* nothing to look into: the key, then */
    e->column = 0;
}

void chord_detail_key(chord_edit *e)
{
    if (e->on_key && !e->now.count)
        return;
    e->on_key = !e->on_key;
    e->column = 0;
    e->merge = MERGE_NONE;
    if (!e->on_key)
        cursor_keep(e);
}

void chord_detail_move(chord_edit *e, int button)
{
    const int columns = e->on_key ? CHORD_KEY_COLS : COL_COUNT;
    e->merge = MERGE_NONE;
    if (button == BTN_LEFT || button == BTN_RIGHT) {
        e->column = wrap(e->column + (button == BTN_RIGHT ? 1 : -1), columns);
        return;
    }
    if (!e->now.count || (button != BTN_UP && button != BTN_DOWN))
        return;
    /* the key line, then the slots, round at both ends */
    const int row = wrap((e->on_key ? 0 : e->cursor + 1) + (button == BTN_DOWN ? 1 : -1), e->now.count + 1);
    if (!e->on_key && row && row - 1 == e->cursor)
        return;
    if ((row == 0) != e->on_key)
        e->column = 0;
    e->on_key = row == 0;
    if (row) {
        if (row - 1 != e->cursor)
            e->advance = 0;
        e->cursor = row - 1;
    }
}

/* The whole loop twice as long or half: exactly, or not at all. Pushes stay as they are, the engine
 * plays one that does not fit shorter, so the other way gives back what there was. */
static chord_result bars_change(chord_edit *e, int dir)
{
    const int n = added_up(e->now.chord, e->now.count);
    if (!e->now.count)
        return CHORD_NO_SLOT;
    if (dir > 0 && !fits(e, n))
        return CHORD_LONG;
    if (dir < 0 && chord_edit_odd(e) >= 0)
        return CHORD_ODD;
    if (!n)
        return CHORD_NOTHING;
    step_begin(e, -1, MERGE_NONE); /* a press, a step */
    for (int i = 0; i < e->now.count; ++i) {
        uint16_t *l = &e->now.chord[i].length_16ths;
        *l = (uint16_t)(dir > 0 ? *l * 2 : *l / 2);
    }
    step_end(e);
    return CHORD_DONE;
}

static chord_result key_change(chord_edit *e, int dir)
{
    if (e->column == KEY_BARS)
        return bars_change(e, dir);
    if (e->column == KEY_FORM)
        return form_step(e, dir);
    step_begin(e, -1, e->column ? MERGE_MODE : MERGE_KEY);
    if (e->column)
        e->now.key_mode = (uint8_t)wrap(e->now.key_mode + dir, SC_MODE_COUNT);
    else
        e->now.key_root = (uint8_t)wrap(e->now.key_root + dir, 12);
    step_end(e);
    return CHORD_DONE;
}

/* dir 0 puts the cell back to what it is by itself. */
static int cell_change(sc_chord *c, int column, int dir)
{
    sc_slot f;
    int i = 0;
    sc_slot_unpack(c->h, &f);
    const int power = f.triad_explicit && f.triad == SC_TRIAD_POWER;
    switch (column) {
    case COL_ROOT: /* degree by degree; half steps have a button of their own */
        f.degree = (uint8_t)wrap(f.degree + dir, 7);
        f.accidental = SC_ACC_NATURAL;
        break;
    case COL_TRIAD: /* place 0 is the key's own */
        for (int k = 0; f.triad_explicit && k < LEN(k_triads); ++k)
            if (k_triads[k] == f.triad) i = k + 1;
        i = dir ? wrap(i + dir, LEN(k_triads) + 1) : 0;
        f.triad_explicit = i > 0;
        f.triad = i > 0 ? k_triads[i - 1] : 0;
        if (f.triad_explicit && f.triad == SC_TRIAD_POWER) {
            f.seventh_auto = 0;
            f.seventh = SC_SEV_NONE;
            f.tensions = 0;
        }
        break;
    case COL_SEVENTH: /* none, the key's own, then the rest by name */
        if (power) return 0;
        for (int k = 1; k < LEN(k_sevenths); ++k)
            if (k_sevenths[k] == f.seventh) i = k + 1;
        if (f.seventh_auto) i = 1;
        i = dir ? wrap(i + dir, LEN(k_sevenths) + 1) : 1;
        f.seventh_auto = i == 1;
        f.seventh = i > 1 ? k_sevenths[i - 1] : SC_SEV_NONE;
        break;
    case COL_TENSION:
        if (power) return 0;
        for (int k = 0; k < LEN(k_tensions); ++k)
            if (k_tensions[k].bits == (f.tensions & ~SC_TEN_OMIT5)) i = k;
        i = dir ? wrap(i + dir, LEN(k_tensions)) : 0;
        f.tensions = (uint8_t)((f.tensions & SC_TEN_OMIT5) | k_tensions[i].bits);
        break;
    case COL_FIFTH:
        if (power) return 0;
        f.tensions = dir ? (uint8_t)(f.tensions ^ SC_TEN_OMIT5) : (uint8_t)(f.tensions & ~SC_TEN_OMIT5);
        break;
    case COL_BASS:
        f.bass_iv = dir ? (uint8_t)wrap(f.bass_iv + dir, 12) : 0;
        break;
    default:
        return 0;
    }
    sc_slot_pack(c->h, &f);
    return 1;
}

/* The next length: a 16th, an 8th, a beat, half a bar, a bar, 2, 4, 8, 16 and 32, and the ends are
 * ends. `home` is what the chord had before the steps began: an odd length is one more stop. */
static int length_next(int now, int home, int dir)
{
    int best = now;
    if (!dir)
        return 16;
    for (int k = 0; k <= 10; ++k) {
        const int n = k < 10 ? 1 << k : home;
        if ((n - now) * dir > 0 && (best == now || (best - n) * dir > 0))
            best = n;
    }
    return best;
}

static chord_result cell_set(chord_edit *e, int dir)
{
    const int slot = chord_edit_slot(e);
    if (slot < 0)
        return CHORD_NO_SLOT;
    sc_chord c = e->now.chord[slot];
    const int merge = MERGE_CELL + slot * COL_COUNT + e->column;
    if (e->column == COL_PART)
        return part_set(e, slot, dir, merge);
    if (e->column == COL_LENGTH) {
        const int on = merge == e->merge && e->undos && !e->redos;
        const sc_chord *home = on ? &step_at(e, e->undos - 1)->song.chord[slot] : &c;
        c.length_16ths = (uint16_t)length_next(c.length_16ths, home->length_16ths, dir);
        if (!fits(e, c.length_16ths - e->now.chord[slot].length_16ths))
            return CHORD_LONG;
    } else if (!cell_change(&c, e->column, dir)) {
        return CHORD_NOTHING;
    }
    if (!memcmp(&c, &e->now.chord[slot], sizeof c))
        return CHORD_NOTHING;
    step_begin(e, slot, merge);
    const chord_step *s = step_at(e, e->undos - 1);
    const int back = !memcmp(&c, &s->song.chord[slot], sizeof c);
    e->now.chord[slot] = c;
    if (back) /* so that the step is seen to have changed nothing */
        e->now.was[slot] = s->song.was[slot];
    else
        memset(&e->now.was[slot], 0, sizeof e->now.was[slot]); /* the rounds on the grid start here */
    step_end(e);
    return CHORD_DONE;
}

chord_result chord_detail_change(chord_edit *e, int dir)
{
    dir = dir < 0 ? -1 : 1;
    return e->on_key ? key_change(e, dir) : cell_set(e, dir);
}

chord_result chord_detail_reset(chord_edit *e)
{
    return !e->on_key ? cell_set(e, 0) : e->column == KEY_FORM ? form_step(e, 0) : CHORD_NOTHING;
}

chord_result chord_detail_half(chord_edit *e, int dir)
{
    const chord_key key = chord_edit_key(e);
    const int slot = chord_edit_slot(e);
    sc_slot f;
    uint8_t triad, seventh;
    if (e->on_key || slot < 0)
        return CHORD_NO_SLOT;
    step_begin(e, slot, MERGE_HALF + 0x1000 * (slot + 1));
    sc_slot_unpack(e->now.chord[slot].h, &f);
    resolve(key, &f, &triad, &seventh); /* the same chord there, whatever the key would say */
    const int above = root_above_tonic(key.mode, f.degree, f.accidental);
    f.triad_explicit = 1;
    f.triad = triad;
    f.seventh_auto = 0;
    f.seventh = seventh;
    sc_slot_set_root(&f, key.root, key.mode, key.root + above + (dir < 0 ? -1 : 1), triad);
    sc_slot_pack(e->now.chord[slot].h, &f);
    memset(&e->now.was[slot], 0, sizeof e->now.was[slot]);
    step_end(e);
    return CHORD_DONE;
}

chord_result chord_detail_copy(chord_edit *e)
{
    const int slot = e->on_key ? -1 : chord_edit_slot(e);
    chord_song *s = &e->now;
    if (slot < 0)
        return CHORD_NO_SLOT;
    if (s->count >= CHORD_SLOTS)
        return CHORD_FULL;
    if (!fits(e, s->chord[slot].length_16ths))
        return CHORD_LONG;
    step_begin(e, slot + 1, MERGE_NONE);
    const size_t rest = (size_t)(s->count - slot);
    memmove(&s->chord[slot + 1], &s->chord[slot], rest * sizeof s->chord[0]);
    memmove(&s->was[slot + 1], &s->was[slot], rest * sizeof s->was[0]);
    s->count++;
    s->chord[slot + 1].section = 0; /* it goes on */
    e->cursor = slot + 1;
    e->advance = 1;
    step_end(e);
    return CHORD_DONE;
}

const char *chord_column_name(int row, int column)
{
    static const char *const name[COL_COUNT] = { "ROOT", "TRIAD", "7TH", "ADD", "5TH", "BASS", "LEN", "PART" };
    static const char *const line[CHORD_KEY_COLS] = { "KEY", "MODE", "BARS", "FORM" };
    if (row < 0)
        return column >= 0 && column < CHORD_KEY_COLS ? line[column] : "";
    return column >= 0 && column < COL_COUNT ? name[column] : "";
}

void chord_detail_text(const chord_edit *e, int row, int column, char *out, size_t cap)
{
    static const char *const triads[SC_TRIAD_COUNT] = { "major", "minor", "dim", "aug", "sus2", "sus4",
                                                        "power" };
    static const char *const sevenths[SC_SEV_COUNT] = { "-", "7", "maj7", "6", "dim7" };
    const chord_key key = chord_edit_key(e);
    char name[SC_SYMBOL_MAX];
    const char *text = "";
    sc_slot f;
    if (row < 0 && column == KEY_BARS) { /* "4", or "4 1/2" */
        const int n = chord_edit_bars16(e);
        char more[16] = "";
        if (n % 16)
            fraction(n % 16, more, sizeof more);
        if (n / 16 || !n)
            snprintf(out, cap, "%d%s%s", n / 16, more[0] ? " " : "", more);
        else
            snprintf(out, cap, "%s", more);
        return;
    }
    if (row < 0 && column == KEY_FORM) {
        char form[SC_MAX_SECTIONS + 1];
        form_letters(e->now.chord, e->now.count, form);
        snprintf(out, cap, "%s", form[0] ? form : "NONE");
        return;
    }
    if (row < 0) {
        chord_key_name(key, name);
        snprintf(out, cap, "%s", column ? chord_mode_name(key.mode) : name);
        return;
    }
    if (row >= e->now.count) {
        snprintf(out, cap, "%s", "");
        return;
    }
    const sc_chord *c = &e->now.chord[row];
    sc_slot_unpack(c->h, &f);
    switch (column) {
    case COL_ROOT: {
        sc_slot root = f;
        root.triad_explicit = 1;
        root.triad = SC_TRIAD_MAJ;
        root.seventh_auto = root.seventh = root.tensions = root.bass_iv = 0;
        chord_name(key, &root, SC_SYMBOL_FULL, name);
        text = name;
        break;
    }
    case COL_TRIAD:   text = f.triad_explicit && f.triad < SC_TRIAD_COUNT ? triads[f.triad] : "auto"; break;
    case COL_SEVENTH: text = f.seventh_auto ? "auto" : f.seventh < SC_SEV_COUNT ? sevenths[f.seventh] : "-"; break;
    case COL_TENSION:
        text = "more";
        for (int k = 0; k < LEN(k_tensions); ++k)
            if (k_tensions[k].bits == (f.tensions & ~SC_TEN_OMIT5)) text = k_tensions[k].name;
        break;
    case COL_FIFTH:   text = f.tensions & SC_TEN_OMIT5 ? "no" : "yes"; break;
    case COL_BASS: {
        const char *slash;
        sc_slot low = f;
        low.tensions = 0; /* the shortest name that still says the bass */
        chord_name(key, &low, SC_SYMBOL_FULL, name);
        slash = strrchr(name, '/');
        text = f.bass_iv && slash ? slash + 1 : "root";
        break;
    }
    case COL_LENGTH:
        length_text(c->length_16ths, name, sizeof name);
        text = name;
        break;
    case COL_PART:
        snprintf(name, sizeof name, "%c", c->section && c->section <= SC_SECTION_LETTERS ? 'A' + c->section - 1 : '-');
        text = name;
        break;
    default:
        break;
    }
    snprintf(out, cap, "%s", text);
}
