/* Chord recognition: the notes held on a keyboard, with the song's key, to one chord slot.
 *
 * Pure and bounded: at most 12 roots with 2 readings each, no state, no allocation. The order the
 * notes come in does not matter. An interval ("iv") is in semitones above a candidate root, a
 * mask of them has bit i for interval i; masks named pcs hold pitch classes, bit 0 = C.
 *
 * How it decides:
 *  1. One note is the key's own chord on it, two notes have a fixed table.
 *  2. From three on every held note is tried as the root. What is held is stated, what is not held is
 *     filled from the key, and everything unusual costs points. The cheapest reading wins; ties go
 *     down a fixed list that always ends in one answer.
 *  3. Only a low note clearly apart from the rest (an open hand) can be a bass. In a closed hand
 *     an inversion is just the chord.
 *  4. A dominant whose root is left to the bass is found only if nothing held explains the notes.
 *  5. From REJECT points on the answer is "none": the band keeps the chord it has.
 *
 * The slot is written as docs/design/chord-model.md has it (sections 4 and 5).
 */
#include "sc_chord_model.h"

#include <string.h>

#define MAX_PCS       6  /* a slot names no more, and the frame keeps no more */
#define CLUSTER_SPAN  4  /* three or more pitch classes within this many semitones */
#define OPEN_SPAN    12  /* an open hand is at least this wide, */
#define OPEN_GAP      5  /* with its lowest note at least this far under the next */
#define INVERSION_COST 3
#define SLASH_COST     4
#define ROOTLESS_FROM  5 /* a missing root is looked for from this cost on */
#define ROOTLESS_MAX   5 /* pitch classes held */
#define REJECT         6

#define BIT(i) (1u << (i))

/* What the root is to the lowest note, in the order ties prefer them. */
enum { AS_ROOT = 0, AS_INVERSION, AS_SLASH };

typedef struct key_info {
    int      root, mode;
    unsigned pcs;
} key_info;

typedef struct hand {
    unsigned pcs;
    int      pc_count, keys;      /* keys: different notes */
    int      low;                 /* lowest note */
    bool     open, doubled;       /* doubled: the lowest pitch class sounds higher up as well */
    uint8_t  first[12];           /* lowest note of each held pitch class */
} hand;

typedef struct reading {
    int      root, triad, seventh, bass_iv, cost, kind;
    unsigned tensions;            /* SC_TEN_* */
    bool     third_held, fifth_held;
} reading;

static int count_bits(unsigned m)
{
    int n = 0;
    for (; m; m &= m - 1u)
        ++n;
    return n;
}

static bool in_key(const key_info *k, int root, int iv)
{
    return (k->pcs & BIT((root + iv) % 12)) != 0;
}

/* Scale degree of a pitch class, -1 = not in the key. */
static int degree_of(const key_info *k, int pc)
{
    for (int d = 0; d < 7; ++d)
        if ((k->root + sc__scale[k->mode][d]) % 12 == pc)
            return d;
    return -1;
}

static bool has_minor_triad(const key_info *k, int pc)
{
    const int d = degree_of(k, pc);
    return d >= 0 && sc__triad_third[sc__stack_triad(k->mode, d)] == 3;
}

/* A set of pitch classes as intervals above `root`. */
static unsigned above(unsigned pcs, int root)
{
    return ((pcs >> root) | (pcs << (12 - root))) & 0xFFFu;
}

/* ---- What is not held comes from the key -------------------------------------------------- */

static int third_by_key(const key_info *k, int root, unsigned held)
{
    const bool minor = in_key(k, root, 3), major = in_key(k, root, 4);
    if (held & BIT(11))
        return SC_TRIAD_MAJ;
    if (minor && major)
        return has_minor_triad(k, root) ? SC_TRIAD_MIN : SC_TRIAD_MAJ;
    return minor ? SC_TRIAD_MIN : SC_TRIAD_MAJ;
}

/* A fifth outside the key is left out, so that nobody plays a strange note that was not held. */
static void fifth_by_key(const key_info *k, reading *r)
{
    if (in_key(k, r->root, 7))
        return;
    if (r->triad == SC_TRIAD_MIN && in_key(k, r->root, 6))
        r->triad = SC_TRIAD_DIM;
    else
        r->tensions |= SC_TEN_OMIT5;
}

/* ---- One set of notes on one root ----------------------------------------------------------- */

static int tension_cost(const reading *r, int iv)
{
    const bool major = r->triad == SC_TRIAD_MAJ || r->triad == SC_TRIAD_AUG;
    const bool b7 = r->seventh == SC_SEV_B7, dominant = major && b7;
    const bool sus7 = r->triad == SC_TRIAD_SUS4 && b7;
    if (r->seventh == SC_SEV_DIM7)
        return 5;
    switch (iv) {
    case 2:  return r->seventh == SC_SEV_SIX ? 0 : 1;
    case 1:  return dominant ? 1 : sus7 ? 3 : 5;
    case 3:  return dominant ? 1 : 5;
    case 5:
        if (major)
            return r->seventh == SC_SEV_NONE ? 3 : 4;
        return r->seventh == SC_SEV_NONE ? 2 : 1;
    case 6:  return major && (b7 || r->seventh == SC_SEV_MAJ7) ? 1 : 4;
    case 9:  return r->triad == SC_TRIAD_DIM ? 5 : 1;
    default: return dominant || sus7 ? 1 : 5; /* 8 */
    }
}

/* `held`: intervals above r->root, bit 0 set. Fills in everything but kind and bass. */
static void parse(const key_info *k, unsigned held, reading *r)
{
    unsigned used = 1u;
    r->tensions = 0;
    r->cost = 0;

    r->third_held = (held & (BIT(3) | BIT(4))) != 0;
    if (held & BIT(4)) {
        r->triad = SC_TRIAD_MAJ;
        used |= BIT(4);
    } else if (held & BIT(3)) {
        r->triad = SC_TRIAD_MIN;
        used |= BIT(3);
    } else if (held & (BIT(5) | BIT(2))) {
        r->triad = held & BIT(5) ? SC_TRIAD_SUS4 : SC_TRIAD_SUS2;
        used |= held & BIT(5) ? BIT(5) : BIT(2);
        r->cost += 1;
    } else {
        r->triad = third_by_key(k, r->root, held);
        r->cost += 2;
    }
    const bool sus = r->triad == SC_TRIAD_SUS2 || r->triad == SC_TRIAD_SUS4;
    const bool third_filled = !r->third_held && !sus;

    r->fifth_held = true;
    if (held & BIT(7)) {
        used |= BIT(7);
    } else if ((held & BIT(6)) && r->triad == SC_TRIAD_MIN) {
        r->triad = SC_TRIAD_DIM;
        used |= BIT(6);
        r->cost += third_filled && !(held & BIT(10)) ? 5 : 0;
    } else if ((held & BIT(8)) && r->triad == SC_TRIAD_MAJ) {
        r->triad = SC_TRIAD_AUG;
        used |= BIT(8);
        r->cost += 1;
    } else if (held & BIT(6)) {
        r->tensions |= SC_TEN_S11 | SC_TEN_OMIT5;
        used |= BIT(6);
        r->fifth_held = false;
        r->cost += r->triad == SC_TRIAD_MAJ && (held & BIT(10)) ? 2 : 5;
    } else {
        fifth_by_key(k, r);
        r->fifth_held = false;
        const bool sixth = (held & BIT(9)) && !(held & (BIT(10) | BIT(11))) &&
                           r->triad != SC_TRIAD_DIM;
        r->cost += sixth || (sus && !(held & BIT(10))) || third_filled ? 3 : 1;
    }

    r->seventh = SC_SEV_NONE;
    if ((held & BIT(10)) && (held & BIT(11))) {
        const bool major7 = in_key(k, r->root, 11) && !in_key(k, r->root, 10);
        r->seventh = major7 ? SC_SEV_MAJ7 : SC_SEV_B7;
        used |= BIT(10) | BIT(11); /* one of them is dropped */
        r->cost += 5;
    } else if (held & BIT(10)) {
        r->seventh = SC_SEV_B7;
        used |= BIT(10);
    } else if (held & BIT(11)) {
        static const uint8_t cost[SC_TRIAD_COUNT] = { 0, 1, 5, 0, 2, 4, 0 };
        r->seventh = SC_SEV_MAJ7;
        used |= BIT(11);
        r->cost += cost[r->triad];
    } else if (held & BIT(9)) {
        used |= BIT(9);
        if (r->triad == SC_TRIAD_DIM) {
            r->seventh = SC_SEV_DIM7;
        } else {
            r->seventh = SC_SEV_SIX;
            r->cost += r->triad == SC_TRIAD_MAJ || r->triad == SC_TRIAD_MIN ? 1 : 4;
        }
    }

    for (int b = 0; b < 7; ++b) {
        const int iv = sc__tension_iv[b];
        if (held & ~used & BIT(iv)) {
            r->tensions |= BIT(b);
            r->cost += tension_cost(r, iv);
        }
    }
}

/* Pitch classes a reading names, without the bass. */
static unsigned stated_pcs(const reading *r)
{
    unsigned ivs = 1u;
    if (r->triad != SC_TRIAD_POWER)
        ivs |= BIT(sc__triad_third[r->triad]);
    if (!(r->tensions & SC_TEN_OMIT5))
        ivs |= BIT(sc__triad_fifth[r->triad]);
    if (r->seventh != SC_SEV_NONE)
        ivs |= BIT(sc__seventh_iv[r->seventh]);
    for (int b = 0; b < 7; ++b)
        if (r->tensions & BIT(b))
            ivs |= BIT(sc__tension_iv[b]);
    return above(ivs, (12 - r->root) % 12);
}

/* ---- The choice (three pitch classes and more) ------------------------------------------------ */

static bool tonic_leading_dim7(const key_info *k, const hand *h, const reading *r)
{
    return !h->open && r->seventh == SC_SEV_DIM7 && r->root == (k->root + 11) % 12;
}

static bool is_key_triad(const key_info *k, const reading *r)
{
    const int d = degree_of(k, r->root);
    return d >= 0 && sc__stack_triad(k->mode, d) == r->triad;
}

/* True if a goes before b. No two readings of a hand are equal in all of these. */
static bool better(const key_info *k, const hand *h, const reading *a, const reading *b)
{
    int d = a->cost - b->cost;
    if (d == 0) d = (int)tonic_leading_dim7(k, h, b) - (int)tonic_leading_dim7(k, h, a);
    if (d == 0) d = a->kind - b->kind; /* the lowest note as the root, inversion, slash */
    if (d == 0) d = (int)in_key(k, b->root, 0) - (int)in_key(k, a->root, 0);
    if (d == 0) d = (int)is_key_triad(k, b) - (int)is_key_triad(k, a);
    if (d == 0) d = count_bits(stated_pcs(a) & ~h->pcs) - count_bits(stated_pcs(b) & ~h->pcs);
    if (d == 0) d = (int)h->first[a->root] - (int)h->first[b->root];
    return d < 0;
}

static void best_held_root(const key_info *k, const hand *h, reading *best)
{
    const int low_pc = h->low % 12;
    bool any = false;
#define OFFER(r_) do { if (!any || better(k, h, &(r_), best)) { *best = (r_); any = true; } } while (0)
    for (int root = 0; root < 12; ++root) {
        if (!(h->pcs & BIT(root)))
            continue;
        reading r;
        memset(&r, 0, sizeof r);
        r.root = root;
        parse(k, above(h->pcs, root), &r);
        const int iv = sc__mod12(low_pc - root);
        if (iv == 0 || !h->open) {
            r.kind = iv == 0 ? AS_ROOT : AS_INVERSION;
            OFFER(r);
            continue;
        }
        const bool chord_tone = iv == sc__triad_third[r.triad] ||
                                (iv == sc__triad_fifth[r.triad] && !(r.tensions & SC_TEN_OMIT5)) ||
                                (r.seventh != SC_SEV_NONE && iv == sc__seventh_iv[r.seventh]);
        if (chord_tone || h->doubled) {
            r.kind = AS_INVERSION;
            r.bass_iv = iv;
            r.cost += INVERSION_COST;
            OFFER(r);
        }
        if (h->doubled || h->pc_count < 4)
            continue;
        parse(k, above(h->pcs & ~BIT(low_pc), root), &r);
        if (r.third_held && r.fifth_held) {
            r.kind = AS_SLASH;
            r.bass_iv = iv;
            r.cost += SLASH_COST;
            OFFER(r);
        }
    }
#undef OFFER
}

/* A dominant without its root: the bass supplies it. Never for notes that are a chord themselves. */
static bool rootless_dominant(const key_info *k, const hand *h, reading *out)
{
    int best = -1, best_rank = 0;
    if (h->pc_count > ROOTLESS_MAX || (h->pcs & BIT(k->root)))
        return false;
    for (int up = 1; up < 12; ++up) { /* a tie stays with the smaller distance above the tonic */
        const int root = (k->root + up) % 12;
        const unsigned ivs = above(h->pcs, root);
        if (!in_key(k, root, 0) || (ivs & (BIT(0) | BIT(5) | BIT(11))) || !(ivs & BIT(4)) ||
            !(ivs & BIT(10)) || !(ivs & (BIT(1) | BIT(2) | BIT(3) | BIT(8) | BIT(9))))
            continue;
        const int rank = up == 7 ? -1 : count_bits(ivs & (BIT(1) | BIT(3) | BIT(6) | BIT(8)));
        if (best < 0 || rank < best_rank) {
            best = root;
            best_rank = rank;
        }
    }
    if (best < 0)
        return false;
    memset(out, 0, sizeof *out);
    out->root = best;
    parse(k, above(h->pcs, best) | 1u, out);
    return true;
}

/* ---- Spelling ----------------------------------------------------------------------------------- */

/* Writes the root as degree `d` with an accidental, if a related mode has a chord there. `triad`: only
 * if it is that one, -1 = any. */
static bool from_related_mode(const key_info *k, int d, int accidental, int triad, sc_slot *s)
{
    const int src = d < 0 ? -1 : sc__source_mode(k->mode, d, accidental == SC_ACC_FLAT ? -1 : 1);
    if (src < 0 || (triad >= 0 && sc__stack_triad(src, d) != triad))
        return false;
    s->degree = (uint8_t)d;
    s->accidental = (uint8_t)accidental;
    return true;
}

/* As chord-model.md 5.1 has it: the simpler name. */
static void simpler_name(const key_info *k, int root, int triad, sc_slot *s)
{
    int best = 99;
    for (int d = 0; d < 7; ++d) {
        const int off = sc__mod12(root - k->root - (int)sc__scale[k->mode][d]);
        if (off != 1 && off != 11)
            continue;
        /* a tie goes to the flat, for a diminished chord to the sharp */
        const int cost = 2 * sc__root_accidentals(k->root, k->mode, d, root) +
                         ((off == 11) == (triad == SC_TRIAD_DIM));
        if (cost < best) {
            best = cost;
            s->degree = (uint8_t)d;
            s->accidental = (uint8_t)(off == 1 ? SC_ACC_SHARP : SC_ACC_FLAT);
        }
    }
}

/* Degree and accidental of a root. Outside the key, the chord of a related mode is written as in that
 * mode, so a borrowed chord gets the borrow action's bytes and a whole chord the name its root alone
 * has. `triad` -1: one note, whose triad comes from there too. */
static void spell_root(const key_info *k, int root, int triad, sc_slot *s)
{
    const int d = degree_of(k, root);
    const int over = degree_of(k, (root + 1) % 12), under = degree_of(k, (root + 11) % 12);
    s->accidental = SC_ACC_NATURAL;
    if (d >= 0) {
        s->degree = (uint8_t)d;
        return;
    }
    if (triad == SC_TRIAD_SUS2 || triad == SC_TRIAD_SUS4 || triad == SC_TRIAD_POWER)
        triad = -1; /* no third disagrees with the one there */
    if (from_related_mode(k, over, SC_ACC_FLAT, triad, s) ||
        from_related_mode(k, under, SC_ACC_SHARP, triad, s))
        return;
    simpler_name(k, root, triad < 0 ? SC_TRIAD_MAJ : triad, s); /* the auto triad there is major */
}

/* ---- One and two pitch classes ------------------------------------------------------------------ */

static bool two_notes(const key_info *k, const hand *h, reading *r)
{
    const int low = h->low % 12;
    int x = 1;
    while (!(h->pcs & BIT((low + x) % 12)))
        ++x;
    const int other = (low + x) % 12;
    memset(r, 0, sizeof *r);
    r->root = low;
    switch (x) {
    case 1:
    case 2:
        return false;
    case 3:
        r->triad = SC_TRIAD_MIN;
        break;
    case 4:
        break;
    case 5:
        r->root = other;
        r->triad = SC_TRIAD_POWER;
        return true;
    case 6:
        r->triad = SC_TRIAD_DIM;
        if (!in_key(k, low, 3) && in_key(k, other, 3))
            r->root = other;
        return true;
    case 7:
        r->triad = SC_TRIAD_POWER;
        return true;
    case 8:
        r->root = other;
        break;
    case 9:
        r->root = other;
        r->triad = SC_TRIAD_MIN;
        break;
    case 10:
        r->triad = third_by_key(k, low, BIT(10));
        r->seventh = SC_SEV_B7;
        break;
    default:
        r->seventh = SC_SEV_MAJ7;
        break;
    }
    fifth_by_key(k, r);
    return true;
}

/* ---- The slot ------------------------------------------------------------------------------------- */

/* The plainest bytes that resolve to the reading: what the key gives by itself is not spelled out. */
static void write_slot(const key_info *k, const reading *r, uint8_t h[4])
{
    sc_slot s;
    memset(&s, 0, sizeof s);
    spell_root(k, r->root, r->triad, &s);
    s.tensions = (uint8_t)r->tensions;
    s.bass_iv = (uint8_t)r->bass_iv;
    for (int form = r->seventh != SC_SEV_NONE ? 0 : 1; form < 3; ++form) {
        sc_resolved got;
        s.seventh_auto = form == 0;
        s.seventh = (uint8_t)(form == 0 ? SC_SEV_NONE : r->seventh);
        s.triad_explicit = form == 2;
        s.triad = (uint8_t)(form == 2 ? r->triad : 0);
        sc_slot_pack(h, &s);
        sc__chord_resolve((uint8_t)k->root, (uint8_t)k->mode, h, &got);
        if (got.triad == r->triad && got.seventh == r->seventh)
            return;
    }
}

static void read_hand(const uint8_t *notes, int count, hand *h)
{
    bool down[128] = { false };
    int next = -1, high = 0;
    memset(h, 0, sizeof *h);
    h->low = -1;
    for (int i = 0; notes && i < count; ++i)
        if (notes[i] < 128)
            down[notes[i]] = true;
    for (int n = 0; n < 128; ++n) {
        if (!down[n])
            continue;
        const int pc = n % 12;
        if (h->low < 0)
            h->low = n;
        else if (next < 0)
            next = n;
        high = n;
        h->keys++;
        if (!(h->pcs & BIT(pc)))
            h->first[pc] = (uint8_t)n;
        else if (pc == h->low % 12)
            h->doubled = true;
        h->pcs |= BIT(pc);
    }
    h->pc_count = count_bits(h->pcs);
    if (h->pc_count >= 3) {
        h->open = high - h->low >= OPEN_SPAN && next - h->low >= OPEN_GAP;
        if (high - h->low <= CLUSTER_SPAN)
            h->pc_count = MAX_PCS + 1; /* as unreadable as too many */
    }
}

sc_find_status sc_chord_find(uint8_t key_root, uint8_t key_mode, const uint8_t *notes, int count,
                             int min_keys, sc_found_chord *out)
{
    key_info k = { key_root % 12, key_mode < SC_MODE_COUNT ? key_mode : SC_MODE_MAJOR, 0 };
    hand h;
    reading r;
    int cost = 0;
    memset(out, 0, sizeof *out); /* SC_FIND_NONE */
    memset(&r, 0, sizeof r);
    for (int d = 0; d < 7; ++d)
        k.pcs |= BIT((k.root + sc__scale[k.mode][d]) % 12);
    read_hand(notes, count, &h);
    if (h.pc_count == 0 || h.pc_count > MAX_PCS || h.keys < min_keys)
        return SC_FIND_NONE;

    if (h.pc_count == 1) {
        sc_slot s;
        sc_resolved got;
        memset(&s, 0, sizeof s);
        spell_root(&k, h.low % 12, -1, &s); /* the triad is auto */
        sc_slot_pack(out->h, &s);
        sc__chord_resolve((uint8_t)k.root, (uint8_t)k.mode, out->h, &got);
        r.root = got.root_pc;
        r.triad = got.triad;
        out->status = SC_FIND_ONE;
    } else if (h.pc_count == 2) {
        if (!two_notes(&k, &h, &r))
            return SC_FIND_NONE;
        write_slot(&k, &r, out->h);
        out->status = SC_FIND_TWO;
    } else {
        reading supplied;
        best_held_root(&k, &h, &r);
        cost = r.cost;
        out->cost = (uint8_t)cost;
        if (cost >= ROOTLESS_FROM && rootless_dominant(&k, &h, &supplied)) {
            r = supplied;
            out->rootless = 1;
        } else if (cost >= REJECT) {
            return SC_FIND_NONE;
        }
        write_slot(&k, &r, out->h);
        out->status = SC_FIND_CHORD;
    }
    const unsigned stated = stated_pcs(&r);
    out->root_pc = (uint8_t)r.root;
    out->filled = (uint16_t)(stated & ~h.pcs);
    out->dropped = (uint16_t)(h.pcs & ~(stated | BIT((r.root + r.bass_iv) % 12)));
    return (sc_find_status)out->status;
}
