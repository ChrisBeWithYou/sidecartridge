/* The list of chords to take over. See chord_list.h. No SDL. */
#include "chord_list.h"

#include <stdio.h>
#include <string.h>

/* Every built-in progression is here once. Where the id is no name it has one; roman numerals stay. */
static const struct { const char *id, *title; uint8_t group; } named[] = {
    { "starter",                    NULL,                         GROUP_FOUR }, /* the ready band's */
    { "I-V-vi-IV",                  NULL,                         GROUP_FOUR },
    { "vi-IV-I-V",                  NULL,                         GROUP_FOUR },
    { "I-vi-IV-V",                  NULL,                         GROUP_FOUR },
    { "I-vi-ii-V",                  NULL,                         GROUP_FOUR },
    { "I-IV-vi-V",                  NULL,                         GROUP_FOUR },
    { "I-ii-IV-V",                  NULL,                         GROUP_FOUR },
    { "I-iii-IV-V",                 NULL,                         GROUP_FOUR },
    { "I-IV-I-V",                   NULL,                         GROUP_FOUR },
    { "12_bar_blues",               "12-bar blues",               GROUP_BLUES },
    { "quick_change_blues",         "quick-change blues",         GROUP_BLUES },
    { "jazz_blues",                 "jazz blues",                 GROUP_BLUES },
    { "ws_swing_blues",             "western swing blues",        GROUP_BLUES },
    { "blues_turnaround",           "blues turnaround",           GROUP_BLUES },
    { "ii-V-I",                     NULL,                         GROUP_JAZZ },
    { "vi-ii-V-I",                  NULL,                         GROUP_JAZZ },
    { "minor_ii_V_i",               "minor ii-V-i",               GROUP_JAZZ },
    { "I_vi_ii_V_cycle",            "I-VI7-ii-V twice",           GROUP_JAZZ },
    { "tritone_sub_ii_V_I",         "ii-V-I, tritone sub",        GROUP_JAZZ },
    { "backdoor_ii_V",              "backdoor ii-V",              GROUP_JAZZ },
    { "chromatic_major_turnaround", "chromatic turnaround",       GROUP_JAZZ },
    { "dominant_cycle_bridge",      "bridge of dominants",        GROUP_JAZZ },
    { "circle_diatonic",            "circle of fifths",           GROUP_JAZZ },
    { "i-iv",                       NULL,                         GROUP_MINOR },
    { "i-v-VI",                     NULL,                         GROUP_MINOR },
    { "i-VI-III-VII",               NULL,                         GROUP_MINOR },
    { "i-VII-VI-VII",               NULL,                         GROUP_MINOR },
    { "andalusian",                 "andalusian cadence",         GROUP_MINOR },
    { "metal_i_bVI_bVII",           "metal i-bVI-bVII",           GROUP_MINOR },
    { "metal_i_bVII_bVI_V",         "metal i-bVII-bVI-V",         GROUP_MINOR },
    { "metal_pedal_chromatic",      "metal, chromatic steps",     GROUP_MINOR },
    { "metal_death_tritone",        "metal, tritone",             GROUP_MINOR },
    { "static_i",                   "one chord",                  GROUP_MODAL },
    { "dorian_vamp",                "dorian vamp",                GROUP_MODAL },
    { "i_VII_modal_vamp",           "i-VII vamp",                 GROUP_MODAL },
    { "mixolydian_vamp",            "mixolydian vamp",            GROUP_MODAL },
    { "mixolydian_rock",            "mixolydian rock",            GROUP_MODAL },
    { "lydian_vamp",                "lydian vamp",                GROUP_MODAL },
    { "phrygian_vamp",              "phrygian vamp",              GROUP_MODAL },
    { "I-IV",                       NULL,                         GROUP_OTHER },
    { "I-IV-V",                     NULL,                         GROUP_OTHER },
    { "I-II7-V",                    NULL,                         GROUP_OTHER },
    { "canon_descent",              "canon descent",              GROUP_OTHER },
    { "modal_mixture",              "borrowed chords",            GROUP_OTHER },
    { "soul_turnaround",            "soul turnaround",            GROUP_OTHER },
    { "ragtime_circle",             "ragtime circle",             GROUP_OTHER },
    { "ws_sixth_turnaround",        "swing turnaround",           GROUP_OTHER },
    { "diatonic",                   "the chords of the key",      GROUP_SCALE },
    { "diatonic_7ths",              "the key in sevenths",        GROUP_SCALE },
};
#define NAMED ((int)(sizeof named / sizeof named[0]))

static int entry(int source)
{
    const char *id = chord_source_name(source);
    for (int i = 0; i < NAMED; ++i)
        if (!strcmp(named[i].id, id))
            return i;
    return -1;
}

const char *chord_source_title(int source)
{
    sc_style_prog p;
    if (sc_style_prog_info(source, &p))
        return p.name;
    const int i = entry(source);
    return i >= 0 && named[i].title ? named[i].title : chord_source_name(source);
}

int chord_source_group(int source)
{
    if (source >= SC_STYLE_PROG_FIRST)
        return GROUP_STYLE;
    const int i = entry(source);
    return source == CHORD_SOURCE_EMPTY ? GROUP_EMPTY : i >= 0 ? named[i].group : GROUP_OTHER;
}

int chord_names_faults(void)
{
    int faults = 0;
    for (int i = 0; i < NAMED; ++i) {
        int uses = 0;
        for (int source = CHORD_SOURCE_DEMO; source < sc_progression_count(); ++source)
            uses += entry(source) == i; /* a second entry for one id is never found */
        faults += uses != 1;
    }
    return faults;
}

const chord_look *chord_source_look(chord_key key, int source)
{
    enum { KEPT = 32 };
    static chord_look kept[KEPT];
    static int have, at;
    for (int i = 0; i < have; ++i)
        if (kept[i].source == source && kept[i].key.root == key.root && kept[i].key.mode == key.mode)
            return &kept[i];
    chord_look *o = &kept[at];
    at = (at + 1) % KEPT;
    have += have < KEPT;
    o->source = source;
    o->key = key;
    chord_song s;
    chord_song_of(&s, source);
    o->sixteenths = chord_loop_16ths(s.chord, s.count);
    form_text(s.chord, s.count, 1, o->length, sizeof o->length);
    chord_source_text(key, source, o->chords, sizeof o->chords);
    return o;
}

int chord_source_home(int source, char key[32], char tempo[16])
{
    sc_style_prog p;
    char root[SC_SYMBOL_MAX];
    key[0] = tempo[0] = '\0';
    if (!sc_style_prog_info(source, &p))
        return 0;
    chord_key_name((chord_key){ p.key_root, p.key_mode }, root);
    snprintf(key, 32, "%.8s %s", root, chord_mode_name(p.key_mode));
    snprintf(tempo, 16, "%u BPM", (unsigned)p.tempo_bpm);
    return 1;
}

const char *chord_group_name(int group, int style)
{
    static const char *const name[GROUP_COUNT] = { "", "YOUR SONGS", "", "FOUR-CHORD LOOPS", "BLUES", "JAZZ", "MINOR",
                                                   "MODAL AND ONE CHORD", "OTHERS", "THE SCALE" };
    if (group == GROUP_STYLE)
        return sc_style_label(style) ? sc_style_label(style) : "";
    return group >= 0 && group < GROUP_COUNT ? name[group] : "";
}

int chord_lines(const song_session *s, int style, chord_line out[CHORD_LINES_MAX])
{
    int n = 0;
    out[n++] = (chord_line){ GROUP_EMPTY, CHORD_SOURCE_EMPTY, -1 };
    for (int i = 0; s->on && i < s->count; ++i)
        if (!s->list[i].bad && s->list[i].chords && strcmp(s->list[i].file, s->file) != 0)
            out[n++] = (chord_line){ GROUP_YOURS, CHORD_SOURCE_DEMO, (int16_t)i };
    for (int i = 0; i < sc_style_prog_count(style) && n < CHORD_LINES_MAX; ++i)
        out[n++] = (chord_line){ GROUP_STYLE, (int16_t)sc_style_prog_at(style, i), -1 };
    for (int i = 0; i < NAMED; ++i) /* the table has them in their groups and in a good order */
        for (int source = CHORD_SOURCE_DEMO; source < sc_progression_count() && n < CHORD_LINES_MAX; ++source)
            if (!strcmp(chord_source_name(source), named[i].id))
                out[n++] = (chord_line){ named[i].group, (int16_t)source, -1 };
    for (int source = 0; source < sc_progression_count() && n < CHORD_LINES_MAX; ++source)
        if (entry(source) < 0)
            out[n++] = (chord_line){ GROUP_OTHER, (int16_t)source, -1 };
    return n;
}

int chord_lines_at(const chord_line *l, int count, const chord_edit *e)
{
    /* the demo's number stands for the player's own chords too */
    if (e->now.source < 0 && !chord_edit_as_loaded(e))
        return 0;
    for (int i = 0; i < count; ++i)
        if (l[i].song < 0 && l[i].source == e->now.source)
            return i;
    return 0;
}

static int group_start(const chord_line *l, int at)
{
    while (at > 0 && l[at - 1].group == l[at].group)
        --at;
    return at;
}

void chord_lines_move(const chord_line *l, int count, int *at, int button)
{
    int a = *at;
    if (count <= 0) {
        *at = 0;
        return;
    }
    a = a < 0 ? 0 : a >= count ? count - 1 : a;
    switch (button) {
    case BTN_UP:   a = a > 0 ? a - 1 : count - 1; break;
    case BTN_DOWN: a = a + 1 < count ? a + 1 : 0; break;
    case BTN_LEFT: {
        const int first = group_start(l, a);
        a = a > first || first == 0 ? first : group_start(l, first - 1);
        break;
    }
    case BTN_RIGHT: {
        int next = a;
        while (next < count && l[next].group == l[a].group)
            ++next;
        a = next < count ? next : a;
        break;
    }
    default: break;
    }
    *at = a;
}

int chord_lines_row(const chord_line *l, int count, int at)
{
    int row = at;
    for (int i = 0; i < count && i <= at; ++i)
        row += l[i].group != GROUP_EMPTY && (i == 0 || l[i].group != l[i - 1].group);
    return row;
}
