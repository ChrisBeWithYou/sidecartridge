/* The one-shot prints of single notes: the lead's scale on 16 slices, and eight notes that fit for each
 * chord. Which notes they are, what is really heard in each slice, whose sound it is, and names.
 *
 * Pitch is measured, not read back: over a stretch of the held note the normalised autocorrelation
 *   r(lag) = 2 sum x[i] x[i + lag] / sum (x[i]^2 + x[i + lag]^2)
 * is taken at every lag from 2.5 kHz down to 50 Hz, and the pitch is the first peak within 8 % of the
 * highest one, refined with a parabola. A note counts as right within a third of a semitone. */
#include "sc_internal.h"
#include "test_util.h"

static const uint8_t SCALE[SC_MODE_COUNT][7] = {
    { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 9, 10 },
    { 0, 2, 4, 5, 7, 9, 10 }, { 0, 1, 3, 5, 7, 8, 10 }, { 0, 2, 4, 6, 7, 9, 11 },
    { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 3, 5, 7, 9, 11 }, { 0, 1, 3, 5, 6, 8, 10 },
};

typedef struct sheet { float *x; size_t n, cap; int calls, stop_at; } sheet;

static bool take_in(void *user, const float *x, uint32_t frames)
{
    sheet *s = user;
    if (frames && s->n + frames <= s->cap) /* a call without frames may come before there is a sheet */
        memcpy(s->x + 2 * s->n, x, frames * 2 * sizeof(float));
    s->n += frames;
    return ++s->calls != s->stop_at;
}

static sheet print_of(test_engine *t, const sc_song *s, uint8_t kind, sc_shots_plan *q)
{
    sheet a = { NULL, 0, 0, 0, 0 };
    CHECK(sc_shots_plan_make(s, kind, t->rate, q));
    a.cap = (size_t)q->frames;
    a.x = malloc((a.cap ? a.cap : 1) * 2 * sizeof(float));
    if (!a.x)
        exit(2);
    CHECK(sc_shots_render(t->e, s, kind, take_in, &a) == q->frames && a.n == q->frames);
    return a;
}

static bool same(const sheet *a, const sheet *b)
{
    return a->n == b->n && !memcmp(a->x, b->x, a->n * 2 * sizeof(float));
}

static void band(sc_song *s, const char *style, uint8_t engine, uint8_t root, uint8_t mode)
{
    sc_song_demo(s);
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(sc_style_id(i), style))
            sc_song_apply_style(s, i, 0, 1, false);
    s->seats[SC_SEAT_ARP].enabled = 0;
    sc_song_set_engine(s, engine);
    s->tempo_bpm = 140.0f;
    s->key_root = root;
    s->key_mode = mode;
    sc_song_compile(s);
}

static void effects(sc_song *s, bool on)
{
    s->width = on ? 100 : 0;
    s->tape = s->vinyl = on ? 40 : 0;
    s->space = on ? 100 : -100;
    s->tone = on ? 40 : -100;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s->seats[i].patch.ensemble = on ? 80 : 0;
}

static sc_chord slot_of(uint8_t degree, int type, uint8_t accidental, uint8_t bass)
{
    sc_chord c;
    sc_slot f;
    memset(&c, 0, sizeof c);
    memset(&f, 0, sizeof f);
    f.degree = degree;
    f.accidental = accidental;
    f.bass_iv = bass;
    if (type < 0) { /* the key's own, with its seventh */
        f.seventh_auto = 1;
    } else {
        f.triad_explicit = 1;
        CHECK(sc_chord_type_fields(type, &f.triad, &f.seventh, &f.tensions));
    }
    sc_slot_pack(c.h, &f);
    c.top_tone = -1;
    c.length_16ths = 16;
    return c;
}

/* ---- Which notes ------------------------------------------------------------------------- */

static void check_scale(void)
{
    sc_song s;
    uint8_t p[SC_SHOTS_NOTES_MAX];
    sc_song_demo(&s);
    for (int mode = 0; mode < SC_MODE_COUNT; ++mode)
        for (int root = 0; root < 12; ++root) {
            int slot = 5;
            s.key_root = (uint8_t)root;
            s.key_mode = (uint8_t)mode;
            CHECK(sc_shots_notes(&s, SC_SHOTS_LEAD_NOTES, 0, p, &slot) == 16 && slot == -1);
            const int tonic = p[1];
            CHECK(tonic % 12 == root && tonic >= 55 && tonic < 67 && p[0] == tonic - 12);
            for (int i = 0; i < 15; ++i)
                CHECK(p[1 + i] == tonic + i / 7 * 12 + SCALE[mode][i % 7]);
        }
    CHECK(sc_shots_notes(&s, SC_SHOTS_LEAD_NOTES, 1, p, NULL) == 0);
    CHECK(sc_shots_notes(&s, SC_SHOTS_CHORDS, 0, p, NULL) == 0 && sc_shots_notes(&s, SC_SHOTS_DRUMS, 0, p, NULL) == 0);
}

/* One chord's eight against its frame. */
static void check_fit(const sc_harmony_frame *f, const uint8_t *p)
{
    unsigned avoid = 0, seen = 0, may = (unsigned)(f->avail_mask | f->add_mask[4]) & f->lead_mask & ~(unsigned)f->stated_mask;
    int enough = 2 * f->tone_count;
    int n = 0, root = 55;
    for (int iv = 0; iv < 12; ++iv)
        enough += (int)((may >> iv) & 1u);
    if (enough < 8) /* power chords, for one */
        may = f->lead_mask & ~(unsigned)f->stated_mask;
    for (int k = 0; k < 7; ++k)
        if ((f->avoid_steps >> k) & 1u)
            avoid |= 1u << f->scale_iv[k];
    while (root % 12 != f->root_pc)
        ++root;
    for (int iv = 0; iv < 12; ++iv) /* stated, from low to high */
        if ((f->stated_mask >> iv) & 1u)
            CHECK(p[n++] == root + iv);
    CHECK(n == f->tone_count);
    const int stated = n;
    for (; n < 8 && p[n] > p[n - 1 - (n == stated)] - 12 && !((f->stated_mask >> ((p[n] - root) % 12)) & 1u); ++n) {
        const int iv = p[n] - root;
        CHECK(iv > 0 && iv < 12 && (n == stated || p[n] > p[n - 1]));
        seen |= 1u << iv;
    }
    CHECK_MSG(may == seen, "may have %03x, has %03x", may, seen);
    for (int k = 0; k < 8; ++k) {
        const int iv = (p[k] - root) % 12;
        CHECK_MSG(!((avoid >> iv) & 1u), "note %d is one to avoid", p[k]);
        CHECK((f->lead_mask >> iv) & 1u);
        CHECK(p[k] >= root && p[k] <= root + 24);
        for (int j = 0; j < k; ++j)
            CHECK(p[j] != p[k]);
    }
    for (; n < 8; ++n) /* its own again, higher */
        CHECK(p[n] >= root + 12 && ((f->stated_mask >> ((p[n] - root) % 12)) & 1u) && (n == 7 || p[n] < root + 24));
}

/* Every chord type on every degree of every mode, plain and borrowed, before two different chords. */
static void check_fits(void)
{
    sc_song s;
    uint8_t p[SC_SHOTS_NOTES_MAX];
    int chords = 0, most = 0;
    sc_song_demo(&s);
    for (int mode = 0; mode < SC_MODE_COUNT; ++mode)
        for (int type = -1; type < SC_CT_COUNT; ++type)
            for (int d = 0; d < 7; ++d)
                for (int acc = 0; acc < 3; ++acc) {
                    s.key_root = (uint8_t)((mode * 5 + d) % 12);
                    s.key_mode = (uint8_t)mode;
                    s.chord_count = 2;
                    s.chords[0] = slot_of((uint8_t)d, type, (uint8_t)acc, (uint8_t)(d == 3 ? 5 : 0));
                    s.chords[1] = slot_of((uint8_t)((d + 3 + acc) % 7), -1, 0, 0);
                    sc_song_compile(&s);
                    int slot = -1;
                    CHECK(sc_shots_notes(&s, SC_SHOTS_CHORD_NOTES, 0, p, &slot) == 8 && slot == 0);
                    check_fit(&s.frames[0], p);
                    most = s.frames[0].tone_count > most ? s.frames[0].tone_count : most;
                    ++chords;
                }
    printf("%d chords, up to %d tones of their own\n", chords, most);

    /* tensions the user stated are the chord's own, even where they would be avoided otherwise */
    sc_slot f;
    memset(&f, 0, sizeof f);
    f.triad_explicit = 1;
    f.seventh = SC_SEV_MAJ7;
    f.tensions = SC_TEN_9 | SC_TEN_11;
    s.key_root = 0;
    s.key_mode = SC_MODE_MAJOR;
    s.chord_count = 1;
    sc_slot_pack(s.chords[0].h, &f);
    sc_song_compile(&s);
    CHECK(sc_shots_notes(&s, SC_SHOTS_CHORD_NOTES, 0, p, NULL) == 8);
    static const uint8_t cmaj11[6] = { 60, 62, 64, 65, 67, 71 };
    CHECK(!memcmp(p, cmaj11, sizeof cmaj11));

    /* the same chord twice is one file, also in another voicing; the order is that of the song */
    s.chord_count = 4;
    s.chords[0] = s.chords[2] = slot_of(5, SC_CT_MINOR, 0, 0);
    s.chords[1] = slot_of(0, SC_CT_MAJOR, 0, 0);
    s.chords[3] = slot_of(4, SC_CT_DOM7, 0, 0);
    sc_song_compile(&s);
    sc_shots_plan q;
    CHECK(sc_shots_plan_make(&s, SC_SHOTS_CHORD_NOTES, 44100u, &q) && q.files == 3 && q.slices == 24 && q.hits == 24);
    int slot[4] = { -1, -1, -1, -1 };
    for (uint32_t i = 0; i < 4; ++i)
        CHECK(sc_shots_notes(&s, SC_SHOTS_CHORD_NOTES, i, p, &slot[i]) == (i < 3 ? 8 : 0));
    CHECK(slot[0] == 0 && slot[1] == 1 && slot[2] == 3);

    s.chord_count = 0; /* no chords, but still a key */
    sc_song_compile(&s);
    CHECK(sc_shots_plan_make(&s, SC_SHOTS_CHORD_NOTES, 44100u, &q) && q.slices == 0 && q.frames == 0 && q.files == 1);
    CHECK(sc_shots_plan_make(&s, SC_SHOTS_LEAD_NOTES, 44100u, &q) && q.slices == 16 && q.files == 1);
}

/* ---- What is heard ------------------------------------------------------------------------ */

static float likeness(const float *x, int n, int lag)
{
    double both = 0.0, power = 0.0;
    for (int i = 0; i < n; ++i) {
        both += (double)x[i] * (double)x[i + lag];
        power += (double)x[i] * (double)x[i] + (double)x[i + lag] * (double)x[i + lag];
    }
    return power > 0.0 ? (float)(2.0 * both / power) : 0.0f;
}

/* MIDI note number of a slice, fractional, 0 when there is none. */
static float pitch_of(const float *slice, uint32_t rate)
{
    enum { LAGS = 1024, SPAN = 2048 };
    static float x[LAGS + SPAN + 1], r[LAGS + 1];
    const int lo = (int)(rate / 2500u), hi = (int)(rate / 50u), at = (int)(rate / 8u);
    float top = 0.0f;
    if (hi >= LAGS)
        return 0.0f;
    for (int i = 0; i < LAGS + SPAN + 1; ++i)
        x[i] = 0.5f * (slice[2 * (at + i)] + slice[2 * (at + i) + 1]);
    for (int lag = lo; lag <= hi; ++lag) {
        r[lag] = likeness(x, SPAN, lag);
        top = fmaxf(top, r[lag]);
    }
    for (int lag = lo + 1; lag < hi; ++lag)
        if (top > 0.3f && r[lag] >= 0.92f * top && r[lag] >= r[lag - 1] && r[lag] >= r[lag + 1]) {
            const float a = r[lag - 1], b = r[lag], c = r[lag + 1], bend = a - 2.0f * b + c;
            const float period = (float)lag + (bend < 0.0f ? 0.5f * (a - c) / bend : 0.0f);
            return 69.0f + 12.0f * log2f((float)rate / period / 440.0f);
        }
    return 0.0f;
}

static size_t first_sound(const float *x, size_t n)
{
    size_t i = 0;
    while (i < n && x[2 * i] == 0.0f && x[2 * i + 1] == 0.0f)
        ++i;
    return i;
}

static void check_heard(uint8_t engine, uint8_t kind, uint8_t root, uint8_t mode)
{
    const uint32_t rate = 32000u;
    sc_song s;
    sc_shots_plan q, wet;
    band(&s, "soul", engine, root, mode);
    effects(&s, false);
    test_engine t = te_make(rate, 256u);
    sheet a = print_of(&t, &s, kind, &q);
    const size_t R = (size_t)q.slice_frames, per = q.slices / q.files;
    float worst = 0.0f;
    CHECK(q.hits == q.slices && q.frames == q.slices * q.slice_frames && q.slice_frames == q.hit_frames);
    CHECK(q.hit_frames == (uint64_t)(4.0 * 60.0 * rate / 140.0 + 0.5));
    CHECK(per == (kind == SC_SHOTS_LEAD_NOTES ? 16u : 8u) && q.slices % q.files == 0);
    for (size_t k = 0; k < q.slices; ++k) {
        uint8_t p[SC_SHOTS_NOTES_MAX];
        const float *x = a.x + 2 * R * k;
        CHECK(sc_shots_notes(&s, kind, (uint32_t)(k / per), p, NULL) == (int)per);
        const float heard = pitch_of(x, rate);
        float off = fabsf(heard - (float)p[k % per]);
        if (engine == SC_ENGINE_WAVE && off > 11.0f) /* its lead has a sine an octave below */
            off = fabsf(off - 12.0f);
        CHECK_MSG(off < 0.33f, "engine %u kind %u slice %zu: %.2f, not %d", engine, kind, k + 1, (double)heard, p[k % per]);
        worst = fmaxf(worst, off);
        CHECK(first_sound(x, R) < rate / 200u && x[2 * R - 1] == 0.0f && x[2 * R - 2] == 0.0f);
        CHECK(buf_peak(x + 2 * (R * 3 / 8), R / 8) > 0.02f);             /* held for two beats */
        CHECK_MSG(buf_peak(x + 2 * (R - R / 20), 2 * (R / 20)) < 0.001f, "slice %zu still sounds", k + 1);
    }
    CHECK(fabsf(buf_peak_mono(a.x, a.n) - 0.6f) < 0.02f && buf_finite(a.x, 2 * a.n));

    /* the same again, in an engine that has been playing */
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    free(te_render(&t, 40001, 256));
    sc_shots_plan again;
    sheet b = print_of(&t, &s, kind, &again);
    CHECK(same(&a, &b));
    free(b.x);

    /* every effect that there is: as many slices, longer, each over by its end, and other samples */
    effects(&s, true);
    b = print_of(&t, &s, kind, &wet);
    CHECK(wet.slices == q.slices && wet.files == q.files && wet.slice_frames > q.slice_frames);
    CHECK(fabsf(buf_peak_mono(b.x, b.n) - 0.6f) < 0.02f && buf_peak(b.x, 2 * b.n) < 0.9401f);
    const size_t W = (size_t)wet.slice_frames;
    for (size_t k = 0; k < wet.slices; ++k)
        CHECK(memcmp(a.x + 2 * R * k, b.x + 2 * W * k, R * 2 * sizeof(float)) && b.x[2 * W * (k + 1) - 1] == 0.0f &&
              first_sound(b.x + 2 * W * k, W) < rate / 100u);
    sheet c = print_of(&t, &s, kind, &wet);
    CHECK(same(&b, &c));
    printf("engine %u kind %u: %u slices of %zu frames, %zu with effects; furthest off %.2f of a semitone\n", engine, kind,
           (unsigned)q.slices, R, W, (double)worst);
    free(a.x);
    free(b.x);
    free(c.x);
    te_free(&t);
}

/* ---- Whose sound ---------------------------------------------------------------------------- */

static void check_player(uint8_t kind)
{
    sc_song s, o;
    sc_shots_plan q;
    test_engine t = te_make(16000u, 256u);
    band(&s, "soul", SC_ENGINE_FM, 0, SC_MODE_MAJOR);
    effects(&s, false);
    s.seats[SC_SEAT_LEAD].muted = 0;
    sheet a = print_of(&t, &s, kind, &q);

    o = s; /* muted, left out of prints, switched off, or everybody muted */
    o.seats[SC_SEAT_LEAD].print = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        o.seats[i].muted = 1;
    sheet b = print_of(&t, &o, kind, &q);
    CHECK(same(&a, &b));
    free(b.x);
    o.seats[SC_SEAT_LEAD].enabled = 0;
    b = print_of(&t, &o, kind, &q);
    CHECK(same(&a, &b));
    free(b.x);

    o = s; /* the chords' player has no say, the take neither */
    CHECK(sc_seat_set_voice(&o.seats[SC_SEAT_CHORDS], 1 + SC_SEAT_BASS));
    o.seats[SC_SEAT_CHORDS].enabled = 0;
    sc_song_set_take(&o, 4);
    b = print_of(&t, &o, kind, &q);
    CHECK(same(&a, &b));
    free(b.x);

    CHECK(sc_seat_set_voice(&o.seats[SC_SEAT_LEAD], 1 + SC_SEAT_SECTION));
    b = print_of(&t, &o, kind, &q);
    CHECK(!same(&a, &b));
    free(b.x);

    o = s; /* of two leads the one on the lead's own chair plays, as the melody does in the band */
    o.seats[SC_SEAT_CHORDS].role = SC_SEAT_LEAD;
    CHECK(sc_seat_set_voice(&o.seats[SC_SEAT_CHORDS], 1 + SC_SEAT_BASS));
    b = print_of(&t, &o, kind, &q);
    CHECK(same(&a, &b));
    free(b.x);
    o.seats[SC_SEAT_LEAD].enabled = 0; /* and without that one, the other */
    b = print_of(&t, &o, kind, &q);
    CHECK(!same(&a, &b));
    free(b.x);

    o = s; /* every chair taken and no lead: the melody is played on the chords' sound */
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        o.seats[i].enabled = 1;
        if (o.seats[i].role == SC_SEAT_LEAD)
            sc_seat_default(&o.seats[i], SC_SEAT_SECTION);
    }
    b = print_of(&t, &o, kind, &q);
    CHECK(sc_seat_set_voice(&o.seats[SC_SEAT_CHORDS], 1 + SC_SEAT_BASS));
    sheet other = print_of(&t, &o, kind, &q);
    CHECK(!same(&b, &other));
    free(b.x);
    free(other.x);
    if (kind == SC_SHOTS_LEAD_NOTES) { /* an effect does not: it would get the chords' place and ensemble */
        o.hardware = 1;
        b = print_of(&t, &o, SC_SHOTS_EFFECTS, &q);
        o.seats[SC_SEAT_CHORDS].echo = o.seats[SC_SEAT_CHORDS].room = 0;
        o.seats[SC_SEAT_CHORDS].level *= 0.5f;
        other = print_of(&t, &o, SC_SHOTS_EFFECTS, &q);
        CHECK(b.n > 0 && same(&b, &other));
        bool middle = true;
        for (size_t i = 0; i < b.n; ++i)
            middle = middle && b.x[2 * i] == b.x[2 * i + 1];
        CHECK(middle);
        free(b.x);
        free(other.x);
    }

    o = s; /* nobody anywhere: the engine's own lead */
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (o.seats[i].role == SC_SEAT_LEAD)
            sc_seat_default(&o.seats[i], SC_SEAT_SECTION);
    b = print_of(&t, &o, kind, &q);
    CHECK(b.n == a.n && fabsf(buf_peak_mono(b.x, b.n) - 0.6f) < 0.02f);
    free(b.x);
    free(a.x);

    /* one chair free, and it is not the last: the lead takes that one, and the only chords seat, by whose
     * engine tape and record are voiced, stays where it is */
    effects(&o, true);
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        o.seats[i].role = i == SC_MAX_SEATS - 1 ? SC_SEAT_CHORDS : SC_SEAT_SECTION;
        o.seats[i].enabled = i != SC_SEAT_LEAD;
    }
    o.seats[SC_MAX_SEATS - 1].patch.engine = SC_ENGINE_CHIP;
    CHECK(sc_song_melody_seat(&o) == -1);
    a = print_of(&t, &o, kind, &q);
    sc_seat_default(&o.seats[SC_SEAT_LEAD], SC_SEAT_LEAD);
    o.seats[SC_SEAT_LEAD].patch.engine = o.seats[0].patch.engine;
    b = print_of(&t, &o, kind, &q);
    CHECK(same(&a, &b));
    free(b.x);
    free(a.x);

    /* given up while it is still measuring, nothing has come out; the engine is fit for the next one */
    sheet c = { NULL, 0, 0, 0, 3 };
    CHECK(sc_shots_render(t.e, &s, kind, take_in, &c) == 0 && c.n == 0 && c.calls == 3);
    a = print_of(&t, &s, kind, &q);
    b = print_of(&t, &s, kind, &q);
    CHECK(same(&a, &b));
    free(a.x);
    free(b.x);
    te_free(&t);
}

/* ---- Many chords, and names --------------------------------------------------------------------- */

static void name_of(char out[SC_PRINT_NAME_MAX], const char *style, const sc_song *s, int slot, int take)
{
    char sym[SC_SYMBOL_MAX];
    sc_print_name n;
    memset(&n, 0, sizeof n);
    sc_chord_symbol(&s->chords[slot], s->key_root, s->key_mode, SC_SYMBOL_FULL, sym, NULL);
    n.style = style;
    n.tempo_bpm = s->tempo_bpm;
    n.key_root = s->key_root;
    n.key_mode = s->key_mode;
    n.slices = 8;
    n.take = take;
    n.chord = sym;
    n.place = (uint32_t)slot + 1u;
    const int len = sc_print_name_make(out, &n);
    CHECK(len == (int)strlen(out));
}

static void check_many(void)
{
    sc_song s;
    sc_shots_plan q;
    char name[SC_MAX_CHORDS][SC_PRINT_NAME_MAX];
    band(&s, "soul", SC_ENGINE_CHIP, 1, SC_MODE_DORIAN);
    effects(&s, false);
    s.tempo_bpm = 240.0f;
    s.chord_count = SC_MAX_CHORDS;
    for (int i = 0; i < SC_MAX_CHORDS; ++i) {
        static const uint8_t type[5] = { SC_CT_MAJOR, SC_CT_MIN7, SC_CT_DOM7, SC_CT_SUS4, SC_CT_MIN_MAJ7 };
        s.chords[i] = slot_of((uint8_t)(i % 7), type[i / 7], 0, 0);
    }
    sc_song_compile(&s);
    test_engine t = te_make(16000u, 256u);
    sheet a = print_of(&t, &s, SC_SHOTS_CHORD_NOTES, &q);
    CHECK(q.files == 32 && q.slices == 256 && q.hits == 256);
    const size_t R = (size_t)q.slice_frames;
    for (size_t k = 0; k < q.slices; ++k)
        CHECK(buf_peak(a.x + 2 * R * k, 2 * R) > 0.1f && a.x[2 * R * (k + 1) - 1] == 0.0f);
    /* one gain for all: the same note is the same samples in every file */
    int twice = 0;
    for (uint32_t i = 0; i < q.slices; ++i)
        for (uint32_t j = 0; j < i; ++j) {
            uint8_t p[SC_SHOTS_NOTES_MAX], r[SC_SHOTS_NOTES_MAX];
            sc_shots_notes(&s, SC_SHOTS_CHORD_NOTES, i / 8, p, NULL);
            sc_shots_notes(&s, SC_SHOTS_CHORD_NOTES, j / 8, r, NULL);
            if (p[i % 8] == r[j % 8]) {
                ++twice;
                CHECK(!memcmp(a.x + 2 * R * i, a.x + 2 * R * j, R * 2 * sizeof(float)));
            }
        }
    CHECK(twice > 100);
    free(a.x);
    te_free(&t);

    for (int i = 0; i < SC_MAX_CHORDS; ++i)
        for (int take = -1; take < 1000; take += 500) {
            name_of(name[i], "western-swing", &s, i, take);
            CHECK_MSG(strlen(name[i]) <= SC_PRINT_NAME_LEN && !strncmp(name[i], "wes", 3), "%s", name[i]);
            for (const char *c = name[i]; *c; ++c)
                CHECK((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '_' ||
                      *c == '-');
            for (int k = 0; k < i && take < 0; ++k)
                CHECK(strcmp(name[i], name[k]) != 0);
        }
}

static void check_names(void)
{
    static const struct { const char *chord, *want; int take; } k[] = {
        { "Am", "soul_90_Cmin_8sl_03-Am", -1 },
        { "Fadd9", "soul_90_Cmin_8sl_03-Fadd9", -1 },
        { "C#m7", "soul_90_Cmin_8sl_03-Dbm7", -1 },
        { "E#7/B#", "soul_90_Cmin_8sl_03-F7-C", -1 },
        { "D/F#", "soul_90_Cmin_8sl_03-D-Gb", -1 },
        { "G7(b9,#11)", "soul_90_Cmin_8sl_03-G7-b9-s11", -1 },
        { "Cm(maj7)", "soul_90_Cmin_8sl_03-Cm-maj7", -1 },
        { "G7sus4", "soul_90_Cmin_8sl_03-G7sus4_t12", 12 },
        { "Bbmaj7sus4/Eb", "soul_90_Cmin_8sl_03-Bbmaj7su", -2 },
    };
    char out[SC_PRINT_NAME_MAX];
    for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) {
        sc_print_name n;
        memset(&n, 0, sizeof n);
        n.style = "soul";
        n.tempo_bpm = 90.0f;
        n.key_mode = SC_MODE_MINOR;
        n.slices = 8;
        n.take = k[i].take;
        n.chord = k[i].chord;
        n.place = 3;
        sc_print_name_make(out, &n);
        if (k[i].take == -2) /* the longest: whole, for less of the style */
            CHECK_MSG(!strcmp(out, "sou_90_Cmin_8sl_03-Bbmaj7sus4-Eb"), "%s", out);
        else
            CHECK_MSG(!strcmp(out, k[i].want), "%s", out);
    }
}

int main(void)
{
    check_scale();
    check_fits();
    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        check_heard(engine, SC_SHOTS_LEAD_NOTES, (uint8_t)(engine * 5 % 12), (uint8_t)(engine % SC_MODE_COUNT));
        check_heard(engine, SC_SHOTS_CHORD_NOTES, (uint8_t)(engine * 7 % 12), (uint8_t)(engine % 2));
    }
    check_player(SC_SHOTS_LEAD_NOTES);
    check_player(SC_SHOTS_CHORD_NOTES);
    check_many();
    check_names();
    return test_finish("test_single_notes");
}
