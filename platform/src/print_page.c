/* The Print page's state and arithmetic. See print_page.h. No SDL. */
#include "print_page.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#define path_exists(p) (_access(p, 0) == 0)
#else
#include <unistd.h>
#define path_exists(p) (access(p, F_OK) == 0)
#endif

static const uint8_t loop_list[] = { 1, 2, 4, 8 };
static const uint8_t slice_list[] = { 4, 8, 16, 32 };
static const uint8_t take_list[] = { 2, 4, 8, 16 };
#define LIST 4

/* ---- Choices --------------------------------------------------------------------------- */

void print_page_init(print_page *p)
{
    memset(p, 0, sizeof *p);
    p->t_open = p->t_row = p->t_nudge = -1e9;
    p->loops = 1;  /* two loops: the second one shows whether it goes round */
    p->slices = 2;
    p->takes = 2;
    p->apart = 1u << WHAT_DRUM_SHOTS | 1u << WHAT_PERC_SHOTS | 1u << WHAT_EFFECTS; /* a kit wants a pad per sound, a scale one file */
    p->drums = 1;  /* a print is what is heard: the drummer is in unless he is muted or switched out */
}

void print_page_toggle(print_page *p, double now)
{
    p->open = !p->open;
    p->t_open = now;
    p->t_row = p->t_nudge = -1e9;
}

int print_page_notes(const print_page *p)
{
    return p->what == WHAT_LEAD_NOTES || p->what == WHAT_CHORD_NOTES;
}

static int drum_sounds(const print_page *p) { return p->what == WHAT_DRUM_SHOTS || p->what == WHAT_PERC_SHOTS; }

int print_page_shots(const print_page *p)
{
    return drum_sounds(p) || p->what == WHAT_CHORD_SHOTS || print_page_effects(p) || print_page_notes(p);
}

int print_page_apart(const print_page *p)
{
    return print_page_shots(p) && p->what != WHAT_CHORD_NOTES && ((p->apart >> p->what) & 1u);
}

int print_page_effects(const print_page *p)
{
    return p->what == WHAT_EFFECTS;
}

int print_page_to_file(const print_page *p)
{
    return p->to_file || p->what == WHAT_SESSION || print_page_shots(p);
}

int print_row_applies(const print_page *p, int row)
{
    switch (row) {
    case PROW_WHAT:     return 1;
    case PROW_AMOUNT:   return p->what != WHAT_CHORD_NOTES;
    case PROW_DRUMS:    return !print_page_shots(p);
    case PROW_COUNT_IN: return !print_page_to_file(p);
    default:            return p->what == WHAT_LOOP || p->what == WHAT_CHOPS;
    }
}

void print_page_move(print_page *p, int dir, double now)
{
    do {
        p->row = (p->row + (dir < 0 ? PROW_COUNT - 1 : 1)) % PROW_COUNT;
    } while (!print_row_applies(p, p->row));
    p->t_row = now;
    p->t_nudge = -1e9;
}

void print_page_change(print_page *p, int dir, double now)
{
    dir = dir < 0 ? -1 : 1;
    p->nudge = dir;
    p->t_nudge = now;
    int *list = p->what == WHAT_CHOPS ? &p->slices : p->what == WHAT_SESSION ? &p->takes : &p->loops;
    switch (p->row) {
    case PROW_WHAT:     p->what = (p->what + WHAT_COUNT + dir) % WHAT_COUNT; break;
    case PROW_AMOUNT:
        if (print_page_shots(p))
            p->apart ^= 1u << p->what;
        else
            *list = (*list + LIST + dir) % LIST;
        break;
    case PROW_DRUMS:    p->drums = !p->drums; break;
    case PROW_COUNT_IN: p->count_in = !p->count_in; break;
    default:            p->to_file = !p->to_file; break;
    }
}

static int amount(const print_page *p)
{
    return p->what == WHAT_CHOPS ? slice_list[p->slices] : p->what == WHAT_SESSION ? take_list[p->takes]
                                                                                   : loop_list[p->loops];
}

const char *print_row_name(const print_page *p, int row)
{
    switch (row) {
    case PROW_WHAT:     return "WHAT";
    case PROW_AMOUNT:   return print_page_shots(p) ? "AS" : p->what == WHAT_CHOPS ? "SLICES"
                               : p->what == WHAT_SESSION ? "TAKES" : "LOOPS";
    case PROW_DRUMS:    return "DRUMS";
    case PROW_COUNT_IN: return "COUNT-IN";
    default:            return "TO";
    }
}

void print_row_value(const print_page *p, int row, char *out, size_t cap)
{
    static const char *const what[WHAT_COUNT] = { "LOOP", "CHOPS", "SESSION", "DRUM HITS", "PERCUSSION",
                                                  "CHORD HITS", "EFFECT HITS", "LEAD NOTES", "CHORD NOTES" };
    if (!print_row_applies(p, row) && row != PROW_TO) {
        snprintf(out, cap, "-");
        return;
    }
    switch (row) {
    case PROW_WHAT:     snprintf(out, cap, "%s", what[p->what]); break;
    case PROW_AMOUNT:
        if (print_page_shots(p))
            snprintf(out, cap, "%s", print_page_apart(p) ? "SEPARATE" : "ONE FILE");
        else
            snprintf(out, cap, "%d", amount(p));
        break;
    case PROW_DRUMS:    snprintf(out, cap, "%s", p->drums ? "IN" : "OUT"); break;
    case PROW_COUNT_IN: snprintf(out, cap, "%s", p->count_in ? "ON" : "OFF"); break;
    default:            snprintf(out, cap, "%s", print_page_to_file(p) ? "FILE" : "LIVE"); break;
    }
}

const char *print_row_note(const print_page *p, int row)
{
    static const char *const what[WHAT_COUNT] = { "bar-exact, ready to loop", "one loop in equal slices",
                                                  "one take after another", "one of each drum", "clap and congas",
                                                  "up to 8 also stabs", "six short, two long",
                                                  "scale on 16 pads", "8 per chord" };
    switch (row) {
    case PROW_WHAT:     return what[p->what];
    case PROW_AMOUNT:   return p->what == WHAT_CHORD_NOTES ? "one file per chord"
                               : print_page_apart(p) ? "a file per sound"
                               : print_page_effects(p) ? "slices, in two files" : print_page_shots(p) ? "equal slices"
                               : p->what == WHAT_CHOPS ? "one per pad" : p->what == WHAT_SESSION ? "same chords, new notes" : "times around";
    case PROW_DRUMS:    return print_page_shots(p) ? "not for one-shots" : p->drums ? "the drummer is printed"
                                                                       : "the drummer stays home";
    case PROW_COUNT_IN: return print_page_to_file(p) ? "only for a live print"
                               : p->count_in ? "four clicks, then silence" : "silence, then the one";
    default:            return !print_page_to_file(p) ? "out loud, for your sampler"
                               : p->what == WHAT_LOOP || p->what == WHAT_CHOPS ? "a WAV on the card"
                                                                             : "always a WAV file";
    }
}

/* ---- What will come out ------------------------------------------------------------------ */

void print_page_song(const sc_song *edit, uint32_t muted, sc_song *out)
{
    *out = *edit;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if ((muted >> i) & 1u)
            out->seats[i].print = 0;
}

static int drummer_muted(const sc_song *s, uint32_t muted)
{
    int here = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (s->seats[i].role == SC_SEAT_DRUMS && s->seats[i].enabled) {
            if (!((muted >> i) & 1u))
                return 0;
            here = 1;
        }
    return here;
}

void print_page_job(const print_page *p, const sc_song *song, uint32_t muted, const char *style,
                    print_job *out)
{
    static const uint8_t kind[WHAT_COUNT] = { PRINT_LOOP, PRINT_CHOP, PRINT_SESSION, PRINT_DRUM_SHOTS, PRINT_PERC_SHOTS,
                                              PRINT_CHORD_SHOTS, PRINT_EFFECTS, PRINT_LEAD_NOTES, PRINT_CHORD_NOTES };
    memset(out, 0, sizeof *out);
    out->kind = (print_kind)kind[p->what];
    out->style = style;
    out->apart = (uint8_t)print_page_apart(p);
    out->takes = p->what == WHAT_SESSION ? take_list[p->takes] : 1u;
    if (p->what == WHAT_CHOPS)
        sc_print_chops(&out->p, slice_list[p->slices]);
    else
        sc_print_default(&out->p);
    if (p->what == WHAT_LOOP)
        out->p.loops = loop_list[p->loops];
    /* asking for the drums overrides the seat's flag, so a muted drummer needs a no here */
    out->p.drums = p->drums && !drummer_muted(song, muted) ? SC_PRINT_DRUMS_ON : SC_PRINT_DRUMS_OFF;
    out->p.count_in = (uint8_t)p->count_in;
    out->p.preroll_bars = PRINT_PREROLL_BARS;
}

void print_page_summary(const print_page *p, const sc_song *edit, uint32_t muted, const char *style,
                        uint32_t rate, print_summary *out)
{
    static sc_song s; /* large; one thread asks */
    print_job j;
    sc_print_plan plan;
    sc_shots_plan sp;
    uint8_t kind = 0;
    memset(&sp, 0, sizeof sp);
    if (print_page_to_file(p))
        rate = PRINT_FILE_RATE;
    memset(out, 0, sizeof *out);
    print_page_song(edit, muted, &s);
    print_page_job(p, &s, muted, style, &j);
    out->tempo = out->fitted = edit->tempo_bpm;
    out->loops = out->files = 1;
    out->ok = 1;
    out->why = "";
    char name[SC_PRINT_NAME_MAX];
    print_job_name(name, &j, &s, rate, NULL);
    snprintf(out->name, sizeof out->name, "%s", name);

    uint32_t heard = 0;
    if (print_job_shots(j.kind, &kind)) {
        if (print_job_shots_plan(&j, &s, rate, &sp)) {
            out->files = (int)print_job_files(&j, &s, rate);
            out->loops = (int)(sp.slices / sp.files);
            out->seconds = (double)print_job_frames(&j, &s, rate) / (double)rate;
        }
        if (print_page_apart(p)) {
            print_folders f;
            print_folders_name(&f, &j, &s, rate, 1);
            out->folders = f.n;
            out->loops = 1;
            out->seconds = 0.0;
            if (f.n)
                snprintf(out->name, sizeof out->name, "%s", f.name[0]);
        } else if (print_page_effects(p)) {
            sc_shots_plan second;
            j.file = 1;
            if (print_job_shots_plan(&j, &s, rate, &second))
                out->more_loops = (int)second.slices;
        }
        if (sp.slices == 0) {
            out->ok = 0;
            out->why = "Nobody plays chords";
        }
        int seat = kind == SC_SHOTS_DRUMS || kind == SC_SHOTS_PERC ? sc_song_find_seat(&s, SC_SEAT_DRUMS)
                   : kind == SC_SHOTS_CHORDS ? sc_song_find_seat(&s, SC_SEAT_CHORDS) : sc_song_melody_seat(&s);
        if (print_page_effects(p) && seat >= 0 && s.seats[seat].role != SC_SEAT_LEAD)
            seat = -1; /* they never take the chords' seat */
        if (seat >= 0)
            heard = 1u << seat;
    } else if (sc_print_plan_make(&s, &j.p, rate, &plan)) {
        const double d = (double)plan.tempo_bpm - (double)edit->tempo_bpm;
        out->fitted = plan.tempo_bpm;
        out->moved = d > 0.00005 || d < -0.00005;
        out->bars = (double)plan.loop_16ths / 16.0;
        out->loops = (int)(p->what == WHAT_SESSION ? j.takes : plan.loops);
        out->seconds = (double)print_job_frames(&j, &s, rate) / (double)rate;
        heard = plan.seats;
    }
    int some = 0;
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        const sc_seat *seat = &edit->seats[i];
        const int out_live = seat->muted || ((muted >> i) & 1u);
        some |= ((heard >> i) & 1u) && seat->role != SC_SEAT_LEAD;
        out->seat[i] = (uint8_t)(!seat->enabled ? OUT_EMPTY
                                 : print_page_shots(p) ? ((heard >> i) & 1u ? IN_PRINT : OUT_NOT_USED)
                                 : seat->role == SC_SEAT_LEAD ? OUT_LEAD
                                 : out_live ? OUT_MUTED
                                 : (heard >> i) & 1u ? IN_PRINT
                                 : seat->role == SC_SEAT_DRUMS ? OUT_DRUMS : OUT_NOT_USED);
    }
    if (!print_page_shots(p) && !some) {
        out->ok = 0;
        out->why = "Everybody is left out";
    }
    if (!edit->chord_count && !drum_sounds(p) && p->what != WHAT_LEAD_NOTES && !print_page_effects(p)) {
        out->ok = 0;
        out->why = "No chords yet";
    }
}

/* ---- A live print under way ----------------------------------------------------------------- */

void print_live_at(const sc_print_plan *plan, int count_in, uint64_t downbeat, uint64_t end,
                   double heard, live_print *out)
{
    memset(out, 0, sizeof *out);
    const double rate = (double)plan->sample_rate, loop = (double)plan->loop_frames;
    const double beats = (double)plan->loop_16ths / 4.0, beat = beats > 0.0 ? loop / beats : rate;
    out->loops = (int)plan->loops;
    out->bars = (int)((plan->loop_16ths + 15u) / 16u);
    out->bar = out->loop = 1;
    out->seconds_left = (double)plan->frames / rate;
    out->since_downbeat = -1e9;
    if (!downbeat)
        return;

    const double rel = heard - (double)downbeat;
    out->since_downbeat = 1000.0 * rel / rate;
    if (rel < 0.0) {
        /* one tick of slack, so that a beat's own frame already counts as passed */
        out->beats_to_go = (int)floor((-rel - 1.0) / beat) + 1;
        const int bars = (int)floor((double)plan->preroll_frames / (4.0 * beat) + 0.5);
        /* the clicks fill the first bar of it */
        const int clicks = count_in && (double)out->beats_to_go > 4.0 * (double)(bars - 1) + 0.5;
        out->phase = clicks ? LIVE_CLICKS : LIVE_ARM;
        return;
    }
    if (heard >= (double)end) {
        out->phase = LIVE_DONE;
        out->bar = out->bars;
        out->loop = out->loops;
        out->done = 1.0;
        out->seconds_left = 0.0;
        return;
    }
    out->phase = LIVE_PLAYING;
    out->loop = (int)floor(rel / loop) + 1;
    out->bar = (int)floor((rel - loop * (double)(out->loop - 1)) / (4.0 * beat)) + 1;
    out->done = rel / (double)plan->frames;
    out->seconds_left = ((double)end - heard) / rate;
}

uint32_t print_live_cut(sc_engine *e, const sc_print_plan *plan, sc_stats *st)
{
    sc_engine_stats(e, st);
    if (st->print_phase != SC_PRINT_LOOP || !plan->loop_frames)
        return 0;
    return (uint32_t)((st->frames_rendered - st->print_downbeat) * plan->loop_16ths / plan->loop_frames / 16u * 16u);
}

print_press print_page_press(int saving, int take, int waiting)
{
    if (saving)
        return take ? PRINT_PRESS_NOTHING : PRINT_PRESS_STOP;
    return waiting ? PRINT_PRESS_NOTHING : PRINT_PRESS_START;
}

/* ---- Files ------------------------------------------------------------------------------------- */

const char *save_text(save_result r)
{
    switch (r) {
    case SAVE_OK:            return "SAVED";
    case SAVE_STOPPED:       return "STOPPED, NOTHING SAVED";
    case SAVE_NO_FOLDER:     return "NO FOLDER: CANNOT MAKE prints";
    case SAVE_CANNOT_CREATE: return "CANNOT CREATE THE FILE";
    case SAVE_CANNOT_WRITE:  return "CANNOT WRITE: IS THE CARD FULL?";
    case SAVE_NO_MEMORY:     return "NOT ENOUGH MEMORY";
    default:                 return "NOTHING TO PRINT";
    }
}

void save_job_set(save_job *s, const print_page *p, const sc_song *edit, uint32_t muted,
                  const char *style, const char *dir)
{
    memset(s, 0, sizeof *s);
    s->rate = PRINT_FILE_RATE;
    print_page_song(edit, muted, &s->song);
    snprintf(s->style, sizeof s->style, "%s", style ? style : "");
    snprintf(s->dir, sizeof s->dir, "%s", dir);
    print_page_job(p, &s->song, muted, style ? s->style : NULL, &s->job);
}

/* Whether a chord that was held was heard before the end: it lands on its beat, or on the next one. */
static int hand_lands(const sc_print_plan *plan, const sc_played *k, int n, int64_t end)
{
    const double beat = (double)plan->loop_frames * 4.0 / (double)(plan->loop_16ths ? plan->loop_16ths : 1u);
    double late = 0.001 * SC_LATE_MS * (double)plan->sample_rate;
    if (late > beat / 4.0)
        late = beat / 4.0;
    for (int i = 0; i < n; ++i) {
        if (k[i].type != SC_CMD_HOLD_CHORD)
            continue;
        const double pressed = (double)(k[i].at < 0 ? 0 : k[i].at - k[i].before);
        const double at = beat * floor(pressed / beat);
        if ((pressed - at <= late ? at : at + beat) < (double)end)
            return 1;
    }
    return 0;
}

int save_job_live(save_job *s, const print_job *job, const sc_song *song, uint32_t rate, int n,
                  const char *style, const char *dir)
{
    const int64_t end = (int64_t)print_job_frames(job, song, rate);
    while (n > 0 && s->played[n - 1].at >= end)
        --n;
    s->live = s->files = 1;
    s->folders = 0;
    s->rate = rate;
    s->played_n = n;
    s->progress = NULL;
    s->user = NULL;
    s->result = SAVE_OK;
    s->no_note = 0;
    s->name[0] = s->line[0] = '\0';
    sc_print_plan plan;
    const int hand = n > 0 && sc_print_plan_make(song, &job->p, rate, &plan) && hand_lands(&plan, s->played, n, end);
    if (n <= 0 || (!sc_played_seats(s->played, n) && !hand))
        return 0;
    s->song = *song;
    s->job = *job;
    snprintf(s->style, sizeof s->style, "%s", style ? style : "");
    snprintf(s->dir, sizeof s->dir, "%s", dir);
    s->job.style = style ? s->style : NULL;
    memset(&s->hand, 0, sizeof s->hand);
    s->job.hand = hand;
    return 1;
}

typedef struct save_sink {
    wav_file  w;
    save_job *s;
    uint64_t  total, done;   /* frames, the files before this one included */
    uint64_t  limit;         /* the file ends here; 0 = with the print */
    int       counter;       /* in the names, 1 = none */
    int       begun;         /* files */
    print_folders folders;   /* n 0: none. Else how far it is counts in files: their lengths are not known */
    int       bad, stopped;
    sc_engine *e;            /* of a live print: asked which chord the band plays; else NULL */
    double    beat;          /* frames */
    int       hand;          /* one that is held */
    sc_held_chord chord;
} save_sink;

/* Whatever changed in the block just made is written down with its beat. */
static void hand_note(save_sink *k)
{
    sc_stats st;
    sc_engine_stats(k->e, &st);
    if (st.chord_heard == k->hand && (!k->hand || !memcmp(&st.chord_now, &k->chord, sizeof k->chord)))
        return;
    k->hand = st.chord_heard;
    k->chord = st.chord_now;
    print_hand_add(&k->s->hand, k->hand ? &k->chord : NULL, (uint32_t)((double)(k->w.frames - 1u) / k->beat));
}

/* The name of one of the files, and the way to it. */
static void save_path(const save_job *s, int file, int counter, char name[SC_PRINT_NAME_MAX + 16], char *path,
                      size_t cap)
{
    char base[SC_PRINT_NAME_MAX];
    print_job j = s->job;
    j.file = (uint32_t)file;
    print_job_name(base, &j, &s->song, s->rate, NULL);
    if (counter == 1)
        snprintf(name, SC_PRINT_NAME_MAX + 16, "%s.wav", base);
    else
        snprintf(name, SC_PRINT_NAME_MAX + 16, "%s-%d.wav", base, counter);
    snprintf(path, cap, "%s/%s", s->dir, name);
}

/* The way to a sound in its folder. */
static void sound_path(const save_job *s, const print_folders *f, int file, char *path, size_t cap)
{
    char name[SC_PRINT_NAME_MAX];
    print_job j = s->job;
    j.file = (uint32_t)file;
    print_job_name(name, &j, &s->song, s->rate, NULL);
    snprintf(path, cap, "%s/%s/%s.wav", s->dir, f->name[(uint32_t)file / PRINT_FOLDER_FILES], name);
}

/* A file begins; the first of those with a counter is open already. */
static bool save_begin(void *user, uint32_t file, uint32_t of)
{
    save_sink *k = user;
    char name[SC_PRINT_NAME_MAX + 16], path[PRINT_PATH_MAX];
    (void)of;
    if (!k->folders.n && file == 0)
        return true;
    k->bad = k->bad || (k->w.f && wav_close(&k->w) != 0);
    if (k->folders.n)
        sound_path(k->s, &k->folders, (int)file, path, sizeof path);
    else
        save_path(k->s, (int)file, k->counter, name, path, sizeof path);
    k->bad = k->bad || wav_open(&k->w, path, k->s->rate, PRINT_FILE_BITS, 1) != WAV_OK;
    if (k->bad)
        return false;
    k->begun = (int)file + 1;
    return true;
}

static bool save_put(void *user, const float *x, uint32_t frames)
{
    save_sink *k = user;
    if (k->limit && frames > k->limit - k->w.frames)
        frames = (uint32_t)(k->limit - k->w.frames);
    if (frames && !wav_put(&k->w, x, frames))
        return false;
    if (k->e && frames)
        hand_note(k);
    k->done += frames;
    const double told = k->folders.n ? (double)(k->begun > 0 ? k->begun - 1 : 0) / (double)k->folders.files
                        : k->total ? (double)k->done / (double)k->total : 0.0;
    if (k->s->progress && (k->total || k->folders.n) && !k->s->progress(k->s->user, told))
        k->stopped = 1;
    return !k->stopped && !(k->limit && k->w.frames >= k->limit);
}

/* Whether a file after the first has this counter already, one that cannot be read included. */
static int save_taken(const save_job *s, int counter)
{
    char name[SC_PRINT_NAME_MAX + 16], path[PRINT_PATH_MAX];
    for (int i = 1; i < s->files; ++i) {
        save_path(s, i, counter, name, path, sizeof path);
        if (path_exists(path))
            return 1;
    }
    return 0;
}

static save_result save_open(save_job *s, save_sink *k)
{
    char path[PRINT_PATH_MAX];
    if (print_make_dir(s->dir) < 0)
        return SAVE_NO_FOLDER;
    for (int n = 1; n < 1000; ++n) {
        if (save_taken(s, n))
            continue;
        save_path(s, 0, n, s->name, path, sizeof path);
        const wav_result r = wav_open(&k->w, path, s->rate, PRINT_FILE_BITS, 1);
        k->counter = n;
        k->begun = 1;
        if (r == WAV_OK)
            return SAVE_OK;
        if (r == WAV_CANNOT_OPEN)
            return SAVE_CANNOT_CREATE;
    }
    return SAVE_CANNOT_CREATE;
}

/* The two files of a live print: a pair of names that are both free, with the same counter. */
static save_result live_open(save_job *s, save_sink *mix, save_sink *line, const char *seat,
                             char *path, char *line_path)
{
    char base[SC_PRINT_NAME_MAX], stem[SC_PRINT_NAME_MAX];
    if (print_make_dir(s->dir) < 0)
        return SAVE_NO_FOLDER;
    print_job_name(base, &s->job, &s->song, s->rate, NULL);
    print_job_name(stem, &s->job, &s->song, s->rate, seat);
    for (int n = 1; n < 1000; ++n) {
        char count[8] = "";
        if (n > 1)
            snprintf(count, sizeof count, "-%d", n);
        snprintf(s->name, sizeof s->name, "%s%s.wav", base, count);
        snprintf(path, PRINT_PATH_MAX, "%s/%s", s->dir, s->name);
        wav_result r = wav_open(&mix->w, path, s->rate, PRINT_FILE_BITS, 1);
        if (r == WAV_CANNOT_OPEN)
            return SAVE_CANNOT_CREATE;
        if (r == WAV_EXISTS)
            continue;
        if (!line)
            return SAVE_OK;
        snprintf(s->line, sizeof s->line, "%s%s.wav", stem, count);
        snprintf(line_path, PRINT_PATH_MAX, "%s/%s", s->dir, s->line);
        r = wav_open(&line->w, line_path, s->rate, PRINT_FILE_BITS, 1);
        if (r == WAV_OK)
            return SAVE_OK;
        (void)wav_close(&mix->w);
        (void)remove(path);
        if (r == WAV_CANNOT_OPEN)
            return SAVE_CANNOT_CREATE;
    }
    return SAVE_CANNOT_CREATE;
}

static save_result live_run(save_job *s, sc_engine *e)
{
    char path[2][PRINT_PATH_MAX], text[PRINT_NOTE_MAX], seat[8] = "";
    save_sink k[2];
    const uint8_t stem = sc_played_line(&s->song, &s->job.p, s->played, s->played_n);
    const int files = stem ? 2 : 1;
    const uint64_t each = print_job_frames(&s->job, &s->song, s->rate);
    int first = 0;
    while (stem && !((stem >> first) & 1u))
        ++first;
    if (stem)
        sc_print_seat_name(seat, &s->song, first);
    memset(k, 0, sizeof k);
    sc_print_plan plan;
    if (s->job.hand && sc_print_plan_make(&s->song, &s->job.p, s->rate, &plan)) {
        k[0].e = e;
        k[0].beat = (double)plan.loop_frames * 4.0 / (double)plan.loop_16ths;
    }
    save_result r = live_open(s, &k[0], files > 1 ? &k[1] : NULL, seat, path[0], path[1]);
    if (r != SAVE_OK)
        return r;
    for (int i = 0; i < files; ++i) {
        sc_print p = s->job.p;
        p.stem = i ? stem : 0;
        k[i].s = s;
        k[i].done = (uint64_t)i * each;
        k[i].total = (uint64_t)files * each;
        k[i].limit = s->job.cut_16ths ? each : 0;
        if (r == SAVE_OK)
            (void)sc_print_replay(e, &s->song, &p, s->played, s->played_n, save_put, &k[i]);
        const uint64_t got = k[i].w.frames;
        const int bad = wav_close(&k[i].w) != 0;
        if (r == SAVE_OK)
            r = k[i].stopped ? SAVE_STOPPED : bad || got < each ? SAVE_CANNOT_WRITE : SAVE_OK;
    }
    for (int i = 0; i < files; ++i) {
        if (r != SAVE_OK) { /* both or none */
            (void)remove(path[i]);
            continue;
        }
        s->job.by_hand = s->hand.s;
        print_job_note(text, sizeof text, &s->job, &s->song, s->rate, i ? seat : NULL, i ? s->line : s->name);
        s->no_note |= !print_note_add(s->dir, text, true);
    }
    return r;
}

/* A file per sound: a folder that was not there before, and all of it or nothing. */
static save_result save_apart(save_job *s, sc_engine *e, save_sink *k)
{
    char path[PRINT_PATH_MAX], text[PRINT_NOTE_MAX], folder[PRINT_FOLDER_MAX + 1];
    if (print_make_dir(s->dir) < 0)
        return SAVE_NO_FOLDER;
    if (!print_folders_make(&k->folders, s->dir, &s->job, &s->song, s->rate))
        return SAVE_CANNOT_CREATE;
    s->folders = k->folders.n;
    snprintf(s->name, sizeof s->name, "%s/", k->folders.name[0]);
    (void)print_job_render(&s->job, e, &s->song, s->rate, save_begin, save_put, k);
    const int bad = (k->w.f && wav_close(&k->w) != 0) || k->bad;
    const save_result r = k->stopped ? SAVE_STOPPED : bad || k->begun < s->files ? SAVE_CANNOT_WRITE : SAVE_OK;
    for (int i = 0; i < k->begun && r != SAVE_OK; ++i) {
        sound_path(s, &k->folders, i, path, sizeof path);
        (void)remove(path);
    }
    if (r != SAVE_OK)
        print_folders_remove(&k->folders, s->dir);
    for (int i = 0; i < k->folders.n && r == SAVE_OK; ++i) {
        print_job j = s->job;
        j.file = (uint32_t)i * PRINT_FOLDER_FILES;
        snprintf(folder, sizeof folder, "%s/", k->folders.name[i]);
        print_job_note(text, sizeof text, &j, &s->song, s->rate, NULL, folder);
        s->no_note |= !print_note_add(s->dir, text, true);
    }
    return r;
}

save_result save_job_run(save_job *s)
{
    const sc_config cfg = { s->rate, WAV_BLOCK };
    const size_t need = sc_engine_size(&cfg);
    char path[PRINT_PATH_MAX], name[SC_PRINT_NAME_MAX + 16];
    save_sink k;
    memset(&k, 0, sizeof k);
    k.s = s;
    k.total = print_job_frames(&s->job, &s->song, s->rate);
    s->files = s->live ? 1 : (int)print_job_files(&s->job, &s->song, s->rate);
    if (!k.total)
        return s->result = SAVE_EMPTY;
    void *mem = malloc(need);
    sc_engine *e = mem ? sc_engine_init(mem, need, &cfg) : NULL;
    if (!e) {
        free(mem);
        return s->result = SAVE_NO_MEMORY;
    }
    if (s->live) {
        s->result = live_run(s, e);
        free(mem);
        return s->result;
    }
    if (s->job.apart)
        s->result = save_apart(s, e, &k);
    else
        s->result = save_open(s, &k);
    if (s->result == SAVE_OK && !s->job.apart) {
        /* the first calls of a wrapped or a one-shot print only warm up: nothing to report */
        const uint64_t got = print_job_render(&s->job, e, &s->song, s->rate, save_begin, save_put, &k);
        const int bad = wav_close(&k.w) != 0 || k.bad;
        s->result = k.stopped ? SAVE_STOPPED : bad || got < k.total ? SAVE_CANNOT_WRITE : SAVE_OK;
        for (int i = 0; i < k.begun; ++i) {
            char line[PRINT_NOTE_MAX];
            print_job j = s->job;
            j.file = (uint32_t)i;
            save_path(s, i, k.counter, name, path, sizeof path);
            if (s->result != SAVE_OK) {
                (void)remove(path);
                continue;
            }
            print_job_note(line, sizeof line, &j, &s->song, s->rate, NULL, name);
            s->no_note |= !print_note_add(s->dir, line, true);
        }
    }
    free(mem);
    return s->result;
}

/* ---- Silence --------------------------------------------------------------------- */

void hush_begin(sc_cmd *c)
{
    memset(c, 0, sizeof *c);
    c->type = SC_CMD_PRINT;
    c->u.print.loops = 1;
    c->u.print.preroll_ms = 60000; /* never reached */
    c->u.print.start = SC_PRINT_START_CLEAN;
}

int hush_done(const sc_stats *st)
{
    return st->print_phase == SC_PRINT_PREROLL && st->print_end != 0; /* 0 while it fades */
}
