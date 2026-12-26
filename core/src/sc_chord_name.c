/* Chord model: display naming. Chord symbols from the stated tones (spec 6.1-6.6),
 * the "sounds as" line, and Roman numerals (6.8). Control thread only; fixed
 * buffers, no allocation. Numerals use two UTF-8 glyphs: degree sign and o-slash.
 */
#include "sc_chord_model.h"

#include <string.h>

#define GLYPH_DIM  "\xC2\xB0" /* degree sign */
#define GLYPH_HDIM "\xC3\xB8" /* o with stroke */

static const uint8_t NAT_PC[7] = { 0, 2, 4, 5, 7, 9, 11 };
static const int8_t LETTER_FIFTHS[7] = { 0, 2, 4, -1, 1, 3, 5 };
static const char LETTER[7] = { 'C', 'D', 'E', 'F', 'G', 'A', 'B' };
/* Degree of the relative major's scale on which each mode's tonic sits. Harmonic
 * and melodic minor use the natural minor's signature (6.1). */
static const uint8_t MODE_DEGREE[SC_MODE_COUNT] = { 0, 5, 1, 4, 2, 3, 5, 5, 6 };
static const char *const FLAT_NAMES[12] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G",
                                            "Ab", "A", "Bb", "B" };
static const char *const SHARP_NAMES[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G",
                                             "G#", "A", "A#", "B" };
static const uint8_t BASS_STEP[12] = { 0, 1, 1, 2, 2, 3, 3, 4, 5, 5, 6, 6 };
static const char *const SUFFIX[SC_TRIAD_COUNT][SC_SEV_COUNT] = {
    { "",     "7",     "maj7",      "6",     "6" },
    { "m",    "m7",    "m(maj7)",   "m6",    "m6" },
    { "dim",  "m7b5",  "dim(maj7)", "dim7",  "dim7" },
    { "aug",  "7#5",   "maj7#5",    "aug6",  "aug6" },
    { "sus2", "7sus2", "maj7sus2",  "6sus2", "6sus2" },
    { "sus4", "7sus4", "maj7sus4",  "6sus4", "6sus4" },
    { "5",    "5",     "5",         "5",     "5" },
};
static const char *const ROMAN[7] = { "I", "II", "III", "IV", "V", "VI", "VII" };
static const char *const ROMAN_LO[7] = { "i", "ii", "iii", "iv", "v", "vi", "vii" };

/* ---- Small string helpers (bounded) ----------------------------------------- */

static void cat(char *dst, size_t cap, const char *src)
{
    size_t n = strlen(dst);
    while (*src && n + 1 < cap)
        dst[n++] = *src++;
    dst[n] = '\0';
}

static void copy(char *dst, size_t cap, const char *src)
{
    dst[0] = '\0';
    cat(dst, cap, src);
}

/* Replaces the first occurrence of `what` in `s` by `with`. */
static void replace_first(char *s, size_t cap, const char *what, const char *with)
{
    char *p = strstr(s, what);
    if (!p)
        return;
    char tail[64];
    copy(tail, sizeof tail, p + strlen(what));
    *p = '\0';
    cat(s, cap, with);
    cat(s, cap, tail);
}

/* ---- Spelling (6.1-6.3) ----------------------------------------------------- */

typedef struct key_spell {
    int  tonic_letter;
    bool sharp_key;
} key_spell;

static int acc_of(int pc, int letter)
{
    return ((pc - (int)NAT_PC[letter] + 18) % 12) - 6;
}

static void key_spelling(int key_root, int mode, key_spell *k)
{
    int md = MODE_DEGREE[mode];
    int rel = sc__mod12(key_root - (int)sc__scale[SC_MODE_MAJOR][md]);
    /* Spellings of the relative major, fewest accidentals first, sharp on a tie. */
    int best = -1, best_f = 0, flat = -1, flat_f = 0;
    for (int l = 0; l < 7; ++l) {
        int a = acc_of(rel, l);
        if (a < -1 || a > 1)
            continue;
        int f = LETTER_FIFTHS[l] + 7 * a;
        int af = f < 0 ? -f : f, ab = best_f < 0 ? -best_f : best_f;
        if (best < 0 || af < ab || (af == ab && f > best_f)) {
            best = l;
            best_f = f;
        }
        if (f < 0 && (flat < 0 || f > flat_f)) {
            flat = l;
            flat_f = f;
        }
    }
    int tl = (best + md) % 7;
    int ta = acc_of(key_root, tl);
    /* Extra tie rule: never spell the tonic itself E# or B#. */
    if (ta == 1 && (tl == 2 || tl == 6) && flat >= 0) {
        int ff = flat_f < 0 ? -flat_f : flat_f, bf = best_f < 0 ? -best_f : best_f;
        if (ff == bf) {
            best = flat;
            best_f = flat_f;
            tl = (best + md) % 7;
        }
    }
    k->tonic_letter = tl;
    k->sharp_key = best_f > 0;
}

static void spell_note(char *out, size_t cap, int pc, int letter, bool sharp_key)
{
    int a = acc_of(pc, letter);
    bool respell = a < -1 || a > 1 ||
                   (a == -1 && (letter == 0 || letter == 3) && sharp_key) ||
                   (a == 1 && (letter == 2 || letter == 6) && !sharp_key);
    if (respell) {
        copy(out, cap, sharp_key ? SHARP_NAMES[pc] : FLAT_NAMES[pc]);
        return;
    }
    char s[3] = { LETTER[letter], 0, 0 };
    if (a < 0) s[1] = 'b';
    if (a > 0) s[1] = '#';
    copy(out, cap, s);
}

/* ---- Which name a new root gets (5.1) --------------------------------------- */

static int degree_at(int mode, int above)
{
    for (int d = 0; d < 7; ++d)
        if (sc__scale[mode][d] == sc__mod12(above))
            return d;
    return -1;
}

/* Signs in the spelled triad, each tone on its own letter; a double one counts 2. */
static int triad_accidentals(int root_pc, int letter, int triad)
{
    const int third = acc_of((root_pc + sc__triad_third[triad]) % 12, (letter + 2) % 7);
    const int fifth = acc_of((root_pc + sc__triad_fifth[triad]) % 12, (letter + 4) % 7);
    const int root = acc_of(root_pc, letter);
    return (root < 0 ? -root : root) + (third < 0 ? -third : third) + (fifth < 0 ? -fifth : fifth);
}

void sc_slot_set_root(sc_slot *f, uint8_t key_root, uint8_t key_mode, int root_pc, int triad)
{
    const int mode = key_mode < SC_MODE_COUNT ? key_mode : SC_MODE_MAJOR;
    const int above = sc__mod12(root_pc - key_root % 12);
    const int natural = degree_at(mode, above);
    const int deg[2] = { degree_at(mode, above + 1), degree_at(mode, above - 1) }; /* flat, sharp */
    int pick = -1;
    if (natural >= 0) {
        f->degree = (uint8_t)natural;
        f->accidental = SC_ACC_NATURAL;
        return;
    }
    const bool any = triad != SC_TRIAD_MAJ && triad != SC_TRIAD_MIN && triad != SC_TRIAD_DIM &&
                     triad != SC_TRIAD_AUG; /* sus and power have no third to disagree */
    for (int i = 0; i < 2 && pick < 0; ++i) {
        const int src = deg[i] < 0 ? -1 : sc__source_mode(mode, deg[i], i == 0 ? -1 : 1);
        if (src >= 0 && (any || sc__stack_triad(src, deg[i]) == triad))
            pick = i;
    }
    if (pick < 0 && deg[0] >= 0 && deg[1] >= 0) {
        key_spell ks;
        const int t = any ? SC_TRIAD_MAJ : triad; /* what an auto triad is where no mode has the root */
        key_spelling(key_root % 12, mode, &ks);
        pick = triad_accidentals(sc__mod12(root_pc), (ks.tonic_letter + deg[1]) % 7, t) <
               triad_accidentals(sc__mod12(root_pc), (ks.tonic_letter + deg[0]) % 7, t);
    }
    if (pick < 0)
        pick = deg[0] < 0; /* a gap of three semitones: only one of them is there */
    f->degree = (uint8_t)deg[pick];
    f->accidental = (uint8_t)(pick ? SC_ACC_SHARP : SC_ACC_FLAT);
}

/* ---- Symbol pieces (6.4, 6.5) ----------------------------------------------- */

typedef struct name_in {
    int root_pc, root_letter, triad, seventh, tensions, bass_iv;
    bool sharp_key;
} name_in;

typedef struct sym_parts {
    char root[4];
    char suffix[40];   /* suffix with natural tensions */
    char bracket[24];  /* "(b9,#11)" or "" */
    bool no5;
    char bass[4];      /* bass note or "" */
} sym_parts;

static uint16_t chord_tone_mask(const name_in *n)
{
    uint16_t m = 1;
    if (n->triad != SC_TRIAD_POWER)
        m = (uint16_t)(m | 1u << sc__triad_third[n->triad]);
    if (!(n->tensions & SC_TEN_OMIT5))
        m = (uint16_t)(m | 1u << sc__triad_fifth[n->triad]);
    if (n->seventh != SC_SEV_NONE)
        m = (uint16_t)(m | 1u << sc__seventh_iv[n->seventh]);
    return m;
}

/* Tension bits that name something (bits equal to a chord tone are skipped). */
static int named_tensions(const name_in *n)
{
    uint16_t ct = chord_tone_mask(n);
    int out = 0;
    for (int b = 0; b < 7; ++b)
        if ((n->tensions & (1 << b)) && !(ct & (1u << sc__tension_iv[b])))
            out |= 1 << b;
    return out;
}

static void build_parts(const name_in *n, sym_parts *p)
{
    memset(p, 0, sizeof *p);
    spell_note(p->root, sizeof p->root, n->root_pc, n->root_letter, n->sharp_key);
    copy(p->suffix, sizeof p->suffix, SUFFIX[n->triad][n->seventh]);

    int ten = named_tensions(n);
    bool n9 = (ten & SC_TEN_9) != 0, n11 = (ten & SC_TEN_11) != 0, n13 = (ten & SC_TEN_13) != 0;
    if (n->seventh == SC_SEV_B7 || n->seventh == SC_SEV_MAJ7) {
        const char *hi = n13 ? "13" : n11 ? "11" : n9 ? "9" : NULL;
        if (hi && n->triad != SC_TRIAD_POWER)
            replace_first(p->suffix, sizeof p->suffix, "7", hi);
    } else if (n->seventh == SC_SEV_SIX) {
        if (n9)
            replace_first(p->suffix, sizeof p->suffix, "6", "6/9");
        if (n11)
            cat(p->suffix, sizeof p->suffix, "add11");
    } else {
        if (n9)  cat(p->suffix, sizeof p->suffix, "add9");
        if (n11) cat(p->suffix, sizeof p->suffix, "add11");
        if (n13) cat(p->suffix, sizeof p->suffix, "add13");
    }

    static const int other_bits[4] = { SC_TEN_B9, SC_TEN_S9, SC_TEN_S11, SC_TEN_B13 };
    static const char *const other_text[4] = { "b9", "#9", "#11", "b13" };
    int count = 0;
    for (int i = 0; i < 4; ++i) {
        if (!(ten & other_bits[i]))
            continue;
        cat(p->bracket, sizeof p->bracket, count ? "," : "(");
        cat(p->bracket, sizeof p->bracket, other_text[i]);
        ++count;
    }
    if (count)
        cat(p->bracket, sizeof p->bracket, ")");
    p->no5 = (n->tensions & SC_TEN_OMIT5) != 0;

    if (n->bass_iv != 0) {
        int step = BASS_STEP[n->bass_iv];
        if (n->bass_iv == 6 && n->triad == SC_TRIAD_DIM) step = 4;
        if (n->bass_iv == 8 && n->triad == SC_TRIAD_AUG) step = 4;
        if (n->bass_iv == 9 && n->seventh == SC_SEV_DIM7) step = 6;
        spell_note(p->bass, sizeof p->bass, (n->root_pc + n->bass_iv) % 12,
                   (n->root_letter + step) % 7, n->sharp_key);
    }
}

static int assemble(const sym_parts *p, bool bass_inline, char *out, size_t cap)
{
    out[0] = '\0';
    cat(out, cap, p->root);
    cat(out, cap, p->suffix);
    cat(out, cap, p->bracket);
    if (p->no5)
        cat(out, cap, "(no5)");
    if (bass_inline && p->bass[0]) {
        cat(out, cap, "/");
        cat(out, cap, p->bass);
    }
    return (int)strlen(out);
}

/* Shortening steps of 6.6. */
static int finish_symbol(sym_parts *p, int limit, char out[SC_SYMBOL_MAX],
                         char second[SC_SYMBOL_MAX])
{
    char buf[96];
    if (limit < 2) limit = 2;
    if (limit > SC_SYMBOL_FULL) limit = SC_SYMBOL_FULL;
    if (second) second[0] = '\0';
    bool bass_inline = true;
    int len = assemble(p, bass_inline, buf, sizeof buf);
    if (len > limit) { p->no5 = false; len = assemble(p, bass_inline, buf, sizeof buf); }
    if (len > limit && p->bracket[0]) {
        copy(p->bracket, sizeof p->bracket, "*"); /* not "+": that reads as aug */
        len = assemble(p, bass_inline, buf, sizeof buf);
    }
    if (len > limit && strstr(p->suffix, "sus4")) {
        replace_first(p->suffix, sizeof p->suffix, "sus4", "sus");
        len = assemble(p, bass_inline, buf, sizeof buf);
    }
    if (len > limit && p->bass[0] && second) {
        bass_inline = false;
        copy(second, SC_SYMBOL_MAX, "/");
        cat(second, SC_SYMBOL_MAX, p->bass);
        len = assemble(p, bass_inline, buf, sizeof buf);
    }
    if (len > limit) {
        buf[limit - 1] = '~';
        buf[limit] = '\0';
        len = limit;
    }
    copy(out, SC_SYMBOL_MAX, buf);
    return len;
}

static void name_from_resolved(const sc_resolved *r, name_in *n)
{
    key_spell ks;
    key_spelling(r->key_root, r->mode, &ks);
    n->root_pc = r->root_pc;
    n->root_letter = (ks.tonic_letter + r->degree) % 7;
    n->triad = r->triad;
    n->seventh = r->seventh;
    n->tensions = r->tensions;
    n->bass_iv = r->bass_iv;
    n->sharp_key = ks.sharp_key;
}

int sc_chord_symbol(const sc_chord *c, uint8_t key_root, uint8_t key_mode, int limit,
                    char out[SC_SYMBOL_MAX], char second_line[SC_SYMBOL_MAX])
{
    sc_resolved r;
    name_in n;
    sym_parts p;
    sc__chord_resolve(key_root, key_mode, c->h, &r);
    name_from_resolved(&r, &n);
    build_parts(&n, &p);
    return finish_symbol(&p, limit, out, second_line);
}

int sc_chord_sounds_as(const sc_chord *c, uint8_t key_root, uint8_t key_mode,
                       uint16_t add_mask, int limit, char out[SC_SYMBOL_MAX],
                       char second_line[SC_SYMBOL_MAX])
{
    sc_resolved r;
    name_in n;
    sym_parts p;
    sc__chord_resolve(key_root, key_mode, c->h, &r);
    name_from_resolved(&r, &n);
    /* Added sevenths become the seventh field; an added 13 on a chord without a
     * seventh is a sixth; every other addition is a tension bit. */
    if (n.triad != SC_TRIAD_POWER) {
        if ((add_mask & (1u << 11)) && n.seventh == SC_SEV_NONE) n.seventh = SC_SEV_MAJ7;
        if ((add_mask & (1u << 10)) && n.seventh == SC_SEV_NONE) n.seventh = SC_SEV_B7;
        if (add_mask & (1u << 9)) {
            if (n.seventh == SC_SEV_NONE) n.seventh = SC_SEV_SIX;
            else n.tensions |= SC_TEN_13;
        }
        if (n.seventh == SC_SEV_SIX && n.triad == SC_TRIAD_DIM) n.seventh = SC_SEV_DIM7;
        if (add_mask & (1u << 2)) n.tensions |= SC_TEN_9;
        if (add_mask & (1u << 1)) n.tensions |= SC_TEN_B9;
        if (add_mask & (1u << 3)) n.tensions |= SC_TEN_S9;
        if (add_mask & (1u << 5)) n.tensions |= SC_TEN_11;
        if (add_mask & (1u << 6)) n.tensions |= SC_TEN_S11;
        if (add_mask & (1u << 8)) n.tensions |= SC_TEN_B13;
    }
    build_parts(&n, &p);
    return finish_symbol(&p, limit, out, second_line);
}

/* ---- Roman numerals (6.8) --------------------------------------------------- */

static int wrap6(int v)
{
    return ((v % 12) + 12 + 6) % 12 - 6;
}

/* Writes the accidental prefix and the numeral of `rel` read on degree d. */
static void numeral_head(char *out, size_t cap, int rel, int d, bool lower)
{
    int acc = wrap6(rel - (int)sc__scale[SC_MODE_MAJOR][d]);
    if (acc > 1 || acc < -1) {
        d = acc < 0 ? (d + 6) % 7 : (d + 1) % 7;
        acc = wrap6(rel - (int)sc__scale[SC_MODE_MAJOR][d]);
    }
    if (acc < 0) cat(out, cap, "b");
    if (acc > 0) cat(out, cap, "#");
    cat(out, cap, lower ? ROMAN_LO[d] : ROMAN[d]);
}

static int raw_seventh(int mode, int d)
{
    int s = sc__stack_seventh_iv(mode, d);
    return s == 9 ? SC_SEV_DIM7 : s == 11 ? SC_SEV_MAJ7 : SC_SEV_B7;
}

/* Degree t whose diatonic triad is maj or min with this root, or -1. */
static int diatonic_target(const sc_resolved *r, int pc, bool allow_tonic)
{
    for (int t = allow_tonic ? 0 : 1; t < 7; ++t) {
        if (sc__mod12((int)r->key_root + (int)sc__scale[r->mode][t]) != pc)
            continue;
        int st = sc__stack_triad(r->mode, t);
        if (st == SC_TRIAD_MAJ || st == SC_TRIAD_MIN)
            return t;
    }
    return -1;
}

static void target_text(char *out, size_t cap, const sc_resolved *r, int t)
{
    cat(out, cap, "/");
    numeral_head(out, cap, sc__scale[r->mode][t], t,
                 sc__stack_triad(r->mode, t) == SC_TRIAD_MIN);
}

/* The numeral suffix: the symbol suffix with the 6.8 replacements, then the
 * bracket group and (no5). */
static void numeral_suffix(const name_in *n, char *out, size_t cap)
{
    sym_parts p;
    build_parts(n, &p);
    char s[48];
    copy(s, sizeof s, p.suffix);
    switch (n->triad) {
    case SC_TRIAD_MIN:
        if (s[0] == 'm') memmove(s, s + 1, strlen(s));
        break;
    case SC_TRIAD_DIM: {
        size_t len = strlen(s);
        if (n->seventh == SC_SEV_B7 && s[0] == 'm' && len >= 3 && !strcmp(s + len - 2, "b5")) {
            char mid[16];
            size_t m = len - 3 < sizeof mid - 1 ? len - 3 : sizeof mid - 1;
            memcpy(mid, s + 1, m);
            mid[m] = '\0';
            copy(s, sizeof s, GLYPH_HDIM);
            cat(s, sizeof s, mid);
        } else if (!strncmp(s, "dim", 3)) {
            char rest[48];
            copy(rest, sizeof rest, s + 3);
            copy(s, sizeof s, GLYPH_DIM);
            cat(s, sizeof s, rest);
        }
        break;
    }
    case SC_TRIAD_AUG:
        replace_first(s, sizeof s, "aug", "");
        replace_first(s, sizeof s, "#5", "");
        break;
    default:
        break;
    }
    copy(out, cap, s);
    cat(out, cap, p.bracket);
    if (p.no5)
        cat(out, cap, "(no5)");
}

int sc_chord_numeral(const sc_chord *c, const sc_chord *next, uint8_t key_root,
                     uint8_t key_mode, char out[SC_NUMERAL_MAX])
{
    sc_resolved r, rn;
    name_in n;
    sc__chord_resolve(key_root, key_mode, c->h, &r);
    sc__chord_resolve(key_root, key_mode, (next ? next : c)->h, &rn);
    name_from_resolved(&r, &n);

    int M = r.mode, d = r.degree, T = r.triad, V = r.seventh;
    int root = r.root_pc;
    int rel = sc__mod12(root - (int)r.key_root);
    bool lower = T == SC_TRIAD_MIN || T == SC_TRIAD_DIM;
    bool dom = T == SC_TRIAD_MAJ && V == SC_SEV_B7;
    char suf[48];
    numeral_suffix(&n, suf, sizeof suf);
    out[0] = '\0';

    /* 1. Diatonic. */
    bool diatonic = false;
    if (r.acc == 0) {
        if (!r.triad_explicit && r.seventh_auto)
            diatonic = true;
        else if (T == sc__stack_triad(M, d) &&
                 (V == SC_SEV_NONE || V == raw_seventh(M, d)))
            diatonic = true;
    }
    int t;
    if (diatonic) {
        goto plain;
    }
    /* 2. Secondary dominant. */
    t = diatonic_target(&r, (root + 5) % 12, false);
    if (t >= 0 && (dom || (T == SC_TRIAD_MAJ && V == SC_SEV_NONE &&
                           rn.root_pc == (root + 5) % 12))) {
        cat(out, SC_NUMERAL_MAX, "V");
        cat(out, SC_NUMERAL_MAX, suf);
        target_text(out, SC_NUMERAL_MAX, &r, t);
        goto slash;
    }
    /* 3. Borrowed from any of modes 0..5. */
    for (int x = 0; x < 6; ++x)
        for (int dd = 0; dd < 7; ++dd)
            if (sc__mod12((int)r.key_root + (int)sc__scale[x][dd]) == root &&
                sc__stack_triad(x, dd) == T &&
                (V == SC_SEV_NONE || V == raw_seventh(x, dd)))
                goto plain;
    /* 4. Tritone substitute. */
    if (dom) {
        t = diatonic_target(&r, (root + 11) % 12, true);
        if (t >= 0) {
            cat(out, SC_NUMERAL_MAX, "subV");
            cat(out, SC_NUMERAL_MAX, suf);
            if (t != 0)
                target_text(out, SC_NUMERAL_MAX, &r, t);
            goto slash;
        }
    }
    /* 5. Secondary leading tone. */
    if (T == SC_TRIAD_DIM) {
        t = diatonic_target(&r, (root + 1) % 12, false);
        if (t >= 0 && (V == SC_SEV_DIM7 || V == SC_SEV_B7 ||
                       (V == SC_SEV_NONE && rn.root_pc == (root + 1) % 12))) {
            cat(out, SC_NUMERAL_MAX, "vii");
            cat(out, SC_NUMERAL_MAX, suf);
            target_text(out, SC_NUMERAL_MAX, &r, t);
            goto slash;
        }
    }
plain:
    /* 6. Plain (also the result of rules 1 and 3). */
    numeral_head(out, SC_NUMERAL_MAX, rel, d, lower);
    if (T == SC_TRIAD_AUG)
        cat(out, SC_NUMERAL_MAX, "+");
    cat(out, SC_NUMERAL_MAX, suf);
slash:
    if (r.bass_iv != 0) {
        static const char *const FIG[12] = { "", "b2", "2", "b3", "3", "4", "#4", "5",
                                             "b6", "6", "b7", "7" };
        int iv = r.bass_iv;
        int third = T == SC_TRIAD_SUS2 || T == SC_TRIAD_SUS4 ? 0 : sc__triad_third[T];
        int fifth = sc__triad_fifth[T], sev = sc__seventh_iv[V];
        const char *fig = FIG[iv];
        /* The chord's own third, fifth and sixth or seventh take the plain figure. A bass
         * note that would share it gets an accidental against the chord's own tone. */
        if (iv == third)
            fig = "3";
        else if (iv == fifth)
            fig = "5";
        else if (iv == sev)
            fig = V == SC_SEV_SIX ? "6" : "7";
        else if (iv == 4 && third == 3)
            fig = "#3";
        else if (iv == 7)
            fig = fifth == 6 ? "#5" : "b5";
        else if (iv == 11 && (V == SC_SEV_B7 || V == SC_SEV_DIM7))
            fig = "#7";
        cat(out, SC_NUMERAL_MAX, "/");
        cat(out, SC_NUMERAL_MAX, fig);
    }
    return (int)strlen(out);
}
