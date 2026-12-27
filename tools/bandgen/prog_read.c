/* sc_prog_read: what the engine makes of chord lines, for gen_style_progs.py.
 *
 *   sc_prog_read --facts     the styles, their feels (tempo ranges, which parts are in triplets), the general ids
 *   sc_prog_read FILE        reads many small song files out of one; "@@ ID" stands before each
 *
 * A chord line has one reader, the song library's. The generator asks it here instead of having a
 * second one in Python that could come to read a line differently. Plain text out, one fact a line. */
#include "band_tables.h"
#include "sc/sc.h"
#include "song_file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Which parts of a feel are written in triplets: 1 its chords, 2 its bass, 4 its drums; in any tier,
 * the newer parts too. */
static int triplets(int style, int feel)
{
    int found = 0;
    for (int k = 0; k < 2 * SC_BAND_TIER_COUNT; ++k) {
        sc_song s;
        sc_song_demo(&s);
        s.drums_next = k >= SC_BAND_TIER_COUNT;
        (void)sc_song_apply_style(&s, style, feel, k % SC_BAND_TIER_COUNT, false);
        for (int i = 0; i < SC_MAX_SEATS; ++i) {
            const sc_seat *t = &s.seats[i];
            const int p = t->feel.pattern - 1;
            if (!t->enabled || p < 0)
                continue;
            if (t->role == SC_SEAT_CHORDS && sc_band_comp_patterns[p].div == 3)
                found |= 1;
            else if (t->role == SC_SEAT_BASS && sc_band_bass_figures[p].div == 3)
                found |= 2;
            else if (t->role == SC_SEAT_DRUMS && sc_band_drum_grooves[p].div == 3)
                found |= 4;
        }
    }
    return found;
}

static void facts(void)
{
    for (int i = 0; i < sc_progression_count(); ++i)
        printf("general %s\n", sc_progression_id(i));
    for (int i = 0; i < sc_style_count(); ++i) {
        printf("style %s %d %d\n", sc_style_id(i), sc_style_default_feel(i, false), sc_style_default_feel(i, true));
        for (int k = 0; k < sc_style_feel_count(i); ++k) {
            int now[3] = { 0, 0, 0 }, next[3] = { 0, 0, 0 };
            (void)sc_style_feel_tempo(i, k, false, now);
            (void)sc_style_feel_tempo(i, k, true, next);
            printf("feel %d %d %d %d %d %d\n", k, now[0], now[2], next[0], next[2], triplets(i, k));
        }
    }
}

/* error LINE TEXT | warning LINE TEXT | song ROOT MODE TEMPO |
 * chord H0 H1 H2 H3 PUSH TOP OCTAVE LENGTH VALID ROOT BASS STATED FLAGS SYMBOL |
 * section CHORD LETTER BARS, both numbers from 0 and 1 up, for each section of the form */
static void read_one(const char *text, size_t len)
{
    static song_doc d;
    song_report rep;
    const bool ok = song_read(&d, text, len, &rep);
    for (int i = 0; i < rep.warnings && i < SONG_WARNINGS_MAX; ++i)
        printf("warning %d %s\n", rep.warning[i].line, rep.warning[i].text);
    if (!ok) {
        printf("error %d %s\n", rep.error.line, rep.error.text);
        return;
    }
    const sc_song *s = &d.song;
    printf("song %d %d %g\n", s->key_root, s->key_mode, (double)s->tempo_bpm);
    for (int i = 0; i < s->chord_count; ++i) {
        const sc_chord *c = &s->chords[i];
        const sc_harmony_frame *f = &s->frames[i];
        char symbol[SC_SYMBOL_MAX];
        sc_chord_symbol(c, s->key_root, s->key_mode, SC_SYMBOL_FULL, symbol, NULL);
        printf("chord %u %u %u %u %u %d %d %u %d %u %u %u %u %s\n", c->h[0], c->h[1], c->h[2], c->h[3], c->push,
               c->top_tone, c->top_octave, c->length_16ths, sc_slot_valid(c->h), f->root_pc, f->bass_pc,
               f->stated_mask, f->flags, symbol);
    }
    sc_section part[SC_MAX_SECTIONS];
    const int parts = sc_song_sections(s, part, NULL);
    for (int i = 0; i < parts; ++i)
        printf("section %u %u %u\n", part[i].chord, part[i].letter, part[i].bars);
}

static int read_all(const char *path)
{
    FILE *f = fopen(path, "rb");
    long size = 0;
    if (f && fseek(f, 0, SEEK_END) == 0)
        size = ftell(f);
    char *text = f && size > 0 && fseek(f, 0, SEEK_SET) == 0 ? malloc((size_t)size + 1u) : NULL;
    if (!text || fread(text, 1, (size_t)size, f) != (size_t)size) {
        fprintf(stderr, "sc_prog_read: cannot read %s\n", path);
        free(text);
        if (f) fclose(f);
        return 1;
    }
    fclose(f);
    text[size] = 0;
    for (char *at = strncmp(text, "@@ ", 3) ? NULL : text; at;) {
        char *body = strchr(at, '\n');
        if (!body)
            break;
        *body++ = 0;
        char *next = strstr(body, "\n@@ ");
        printf("%s\n", at);
        read_one(body, next ? (size_t)(next + 1 - body) : strlen(body));
        at = next ? next + 1 : NULL;
    }
    free(text);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: sc_prog_read --facts | FILE\n");
        return 2;
    }
    if (strcmp(argv[1], "--facts"))
        return read_all(argv[1]);
    facts();
    return 0;
}
