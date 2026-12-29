/* The Print page: its rows, what it promises, who is left out, the progress of a live print, and
 * files: named, never replaced, and the same bytes as sc_render makes. Plain C, no SDL.
 *
 * usage: test_print_page [path to sc_render]   (without it the byte comparison is left out) */
#include "chord_edit.h"
#include "font.h"
#include "picker.h"
#include "print_page.h"
#include "tryout.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        ++checks;                                                                 \
        if (!(c)) {                                                               \
            ++failures;                                                           \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);          \
        }                                                                         \
    } while (0)

#ifdef _WIN32
#include <direct.h>
#define make_dir(p) (void)_mkdir(p)
#define rmdir _rmdir
#else
#include <sys/stat.h>
#include <unistd.h>
#define make_dir(p) (void)mkdir(p, 0777)
#endif

#define DIR_OUT "print_page_out"
#define DIR_OTHER DIR_OUT "/render"
#define BIT(i) (1u << (i))
#define DRUMMER 7 /* the demo's seat for drums; the others sit in the order of the roles */

/* A style's band as sc_render sets it up, with the drummer for hire. */
static void band(sc_song *s, const char *style, int engine)
{
    sc_song_demo(s);
    for (int i = 0; i < sc_style_count(); ++i)
        if (!strcmp(sc_style_id(i), style))
            sc_song_apply_style(s, i, 0, 1, false);
    s->seats[SC_SEAT_ARP].enabled = 0;
    sc_song_set_engine(s, (uint8_t)engine);
    sc_song_compile(s);
}

/* ---- Rows ------------------------------------------------------------------------- */

static void test_rows(void)
{
    print_page p;
    char v[24];
    print_page_init(&p);
    CHECK(!p.open && p.row == PROW_WHAT && p.what == WHAT_LOOP && !p.to_file && p.drums);
    print_page_toggle(&p, 5.0);
    CHECK(p.open && p.t_open == 5.0);

    for (int w = 0; w < WHAT_COUNT; ++w) {
        for (int file = 0; file < 2; ++file) {
            print_page_init(&p);
            for (int i = 0; i < w; ++i)
                print_page_change(&p, 1, 0.0);
            CHECK(p.what == w);
            p.to_file = file;
            const int shots = w >= WHAT_DRUM_SHOTS, always = w >= WHAT_SESSION;
            CHECK(print_page_to_file(&p) == (file || always));
            CHECK(print_row_applies(&p, PROW_WHAT));
            CHECK(print_page_shots(&p) == shots && print_page_notes(&p) == (w >= WHAT_LEAD_NOTES));
            CHECK(print_row_applies(&p, PROW_AMOUNT) == (w != WHAT_CHORD_NOTES));
            CHECK(print_page_effects(&p) == (w == WHAT_EFFECTS));
            CHECK(print_row_applies(&p, PROW_DRUMS) == !shots);
            CHECK(print_row_applies(&p, PROW_COUNT_IN) == !(file || always));
            CHECK(print_row_applies(&p, PROW_TO) == !always);
            /* down visits what applies, once each, and up is the way back */
            unsigned seen = 0, want = 0;
            for (int r = 0; r < PROW_COUNT; ++r)
                want |= print_row_applies(&p, r) ? BIT(r) : 0u;
            do {
                const int was = p.row;
                seen |= BIT(was);
                print_page_move(&p, 1, 1.0);
                CHECK(print_row_applies(&p, p.row));
                print_page_move(&p, -1, 1.0);
                CHECK(p.row == was);
                print_page_move(&p, 1, 1.0);
            } while (p.row != PROW_WHAT);
            CHECK(seen == want);
            for (int r = 0; r < PROW_COUNT; ++r) {
                print_row_value(&p, r, v, sizeof v);
                CHECK(v[0] && print_row_name(&p, r)[0] && print_row_note(&p, r)[0]);
                /* side by side in a row of the page at 640 pixels, as print_view.c draws them */
                CHECK(148 + font_measure(FONT_UI_L, v) + 8 + font_measure(FONT_UI_M, print_row_note(&p, r)) + 44 <= 608);
            }
        }
    }

    /* the amount keeps its own place for each kind of print */
    print_page_init(&p);
    p.row = PROW_AMOUNT;
    CHECK(!strcmp(print_row_name(&p, PROW_AMOUNT), "LOOPS"));
    print_page_change(&p, 1, 0.0);
    print_row_value(&p, PROW_AMOUNT, v, sizeof v);
    CHECK(!strcmp(v, "4"));
    p.what = WHAT_CHOPS;
    CHECK(!strcmp(print_row_name(&p, PROW_AMOUNT), "SLICES"));
    print_row_value(&p, PROW_AMOUNT, v, sizeof v);
    CHECK(!strcmp(v, "16"));
    print_page_change(&p, 1, 0.0);
    print_page_change(&p, 1, 0.0); /* round the end */
    print_row_value(&p, PROW_AMOUNT, v, sizeof v);
    CHECK(!strcmp(v, "4"));
    p.what = WHAT_SESSION;
    CHECK(!strcmp(print_row_name(&p, PROW_AMOUNT), "TAKES"));
    p.what = WHAT_LOOP;
    print_row_value(&p, PROW_AMOUNT, v, sizeof v);
    CHECK(!strcmp(v, "4"));

    /* one-shots have AS there: hits start with a file each, notes in one, and each kind keeps its choice */
    for (int turn = 0; turn < 3; ++turn)
        for (p.what = WHAT_DRUM_SHOTS; p.what < WHAT_COUNT; ++p.what) {
            const int starts = p.what == WHAT_DRUM_SHOTS || p.what == WHAT_PERC_SHOTS || p.what == WHAT_EFFECTS;
            const int apart = p.what != WHAT_CHORD_NOTES && (starts != (turn == 1));
            CHECK(!strcmp(print_row_name(&p, PROW_AMOUNT), "AS") && print_page_apart(&p) == apart);
            print_row_value(&p, PROW_AMOUNT, v, sizeof v);
            CHECK(!strcmp(v, p.what == WHAT_CHORD_NOTES ? "-" : apart ? "SEPARATE" : "ONE FILE"));
            CHECK(148 + font_measure(FONT_UI_L, v) + 8 + font_measure(FONT_UI_M, print_row_note(&p, PROW_AMOUNT)) + 44 <= 608);
            if (p.what != WHAT_CHORD_NOTES) /* there the row cannot be reached */
                print_page_change(&p, turn ? -1 : 1, 0.0);
        }
}

/* ---- What it promises ----------------------------------------------------------------- */

static void test_summary(void)
{
    static sc_song s;
    print_page p;
    print_summary m;
    band(&s, "soul", SC_ENGINE_CHIP);
    s.tempo_bpm = 90.0f;
    print_page_init(&p);
    p.drums = 0; /* switched out on the page */
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(m.ok && m.bars == 4.0 && m.loops == 2 && !m.moved);
    CHECK(m.seconds > 21.33 && m.seconds < 21.34);
    CHECK(m.seat[SC_SEAT_CHORDS] == IN_PRINT && m.seat[SC_SEAT_BASS] == IN_PRINT);
    CHECK(m.seat[SC_SEAT_LEAD] == OUT_LEAD && m.seat[DRUMMER] == OUT_DRUMS);
    CHECK(m.seat[SC_SEAT_ARP] == OUT_EMPTY);
    p.drums = 1;
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(m.seat[DRUMMER] == IN_PRINT);

    /* a player muted now is left out, the drummer too although drums are asked for */
    print_page_summary(&p, &s, BIT(SC_SEAT_BASS) | BIT(DRUMMER), "soul", 48000, &m);
    CHECK(m.ok && m.seat[SC_SEAT_BASS] == OUT_MUTED && m.seat[DRUMMER] == OUT_MUTED);
    CHECK(m.seat[SC_SEAT_CHORDS] == IN_PRINT);
    CHECK(s.seats[SC_SEAT_BASS].print); /* the band itself is not touched */
    print_page_summary(&p, &s, 0xFFu, "soul", 48000, &m);
    CHECK(!m.ok && m.why[0]);
    for (p.what = WHAT_DRUM_SHOTS; p.what < WHAT_COUNT; ++p.what) { /* one-shots are made all the same */
        print_page_summary(&p, &s, 0xFFu, "soul", 48000, &m);
        CHECK(m.ok && m.seat[p.what == WHAT_DRUM_SHOTS || p.what == WHAT_PERC_SHOTS ? DRUMMER : p.what == WHAT_CHORD_SHOTS ? SC_SEAT_CHORDS
                             : SC_SEAT_LEAD] == IN_PRINT);
    }

    /* a tempo at which 32 slices are not whole frames moves, and says so */
    p.what = WHAT_CHOPS;
    p.to_file = 1;
    s.tempo_bpm = 93.0f;
    p.slices = 3;
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    sc_print_plan plan;
    print_job j;
    print_page_job(&p, &s, 0, "soul", &j);
    CHECK(j.kind == PRINT_CHOP && j.p.regions == 32 && j.p.start == SC_PRINT_START_CLEAN);
    CHECK(sc_print_plan_make(&s, &j.p, PRINT_FILE_RATE, &plan));
    CHECK(m.moved == (plan.tempo_bpm != 93.0f));
    CHECK(m.fitted == plan.tempo_bpm && m.tempo == 93.0f && plan.regions_equal);
    CHECK(!strcmp(m.name, "soul_93_Cmaj_4bar_32sl"));
    p.what = WHAT_LOOP; /* the bars of the file, not of one time around */
    static const char *const loops[4] = { "soul_93_Cmaj_4bar", "soul_93_Cmaj_8bar", "soul_93_Cmaj_16bar", "soul_93_Cmaj_32bar" };
    for (p.loops = 0; p.loops < 4; ++p.loops) {
        print_page_summary(&p, &s, 0, "soul", 48000, &m);
        CHECK(!strcmp(m.name, loops[p.loops]));
    }
    p.loops = 1;

    p.what = WHAT_SESSION;
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(m.ok && m.loops == 8 && m.seconds > 8.0 * 10.0 && strstr(m.name, "_32bar_8sl_takes"));
    p.what = WHAT_DRUM_SHOTS;
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(m.ok && m.files == 16 && m.folders == 1 && m.seconds == 0.0 && !strcmp(m.name, "soul_93_Cmaj_drum"));
    p.what = WHAT_EFFECTS;
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(m.ok && m.files == 8 && m.folders == 1 && !strcmp(m.name, "soul_93_Cmaj_fx") && m.seat[SC_SEAT_LEAD] == IN_PRINT);
    p.apart = 0;
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(m.ok && m.files == 2 && !m.folders && m.loops == 8 && m.more_loops == 4 && m.seconds > 26.0);
    CHECK(!strcmp(m.name, "soul_93_Cmaj_8sl_fx"));
    p.what = WHAT_DRUM_SHOTS;
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(m.ok && !m.more_loops && m.loops == 16 && m.seconds > 32.0 && m.seat[DRUMMER] == IN_PRINT); /* with its room */
    const uint8_t space = sc_song_space_home(&s);
    sc_song_set_space(&s, 0);
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(m.ok && m.loops == 16 && m.seconds == 32.0);
    sc_song_set_space(&s, space);
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(m.seat[SC_SEAT_CHORDS] == OUT_NOT_USED);
    p.what = WHAT_CHORD_SHOTS;
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(m.ok && m.loops == 8 && m.files == 1 && m.seat[SC_SEAT_CHORDS] == IN_PRINT);
    s.seats[SC_SEAT_CHORDS].enabled = 0;
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(!m.ok);

    /* single notes need no chords player: sixteen of the key, eight in a file for each of four chords */
    sc_song_set_space(&s, 0);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        s.seats[i].patch.ensemble = 0;
    p.what = WHAT_LEAD_NOTES;
    const double bar = 4.0 * 60.0 / 93.0;
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(m.ok && m.files == 1 && m.loops == 16 && m.seconds > 15.99 * bar && m.seconds < 16.01 * bar);
    CHECK(m.seat[SC_SEAT_LEAD] == IN_PRINT && m.seat[SC_SEAT_BASS] == OUT_NOT_USED && !strcmp(m.name, "soul_93_Cmaj_16sl_lead"));
    p.what = WHAT_CHORD_NOTES;
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(m.ok && m.files == 4 && m.loops == 8 && m.seconds > 31.99 * bar && m.seconds < 32.01 * bar);
    CHECK(m.seat[SC_SEAT_LEAD] == IN_PRINT && !strcmp(m.name, "soul_93_Cmaj_8sl_01-Am"));
    sc_song two = s; /* a second lead on an earlier chair: the melody and its notes stay with the lead's own */
    two.seats[SC_SEAT_BASS].role = SC_SEAT_LEAD;
    print_page_summary(&p, &two, 0, "soul", 48000, &m);
    CHECK(m.seat[SC_SEAT_LEAD] == IN_PRINT && m.seat[SC_SEAT_BASS] == OUT_NOT_USED);
    for (int i = 0; i < SC_MAX_SEATS; ++i) { /* no lead and no chair for one: the chords' player has it */
        two.seats[i].enabled = 1;
        if (two.seats[i].role == SC_SEAT_LEAD)
            two.seats[i].role = SC_SEAT_SECTION;
    }
    print_page_summary(&p, &two, 0, "soul", 48000, &m);
    CHECK(m.seat[SC_SEAT_CHORDS] == IN_PRINT && m.seat[SC_SEAT_LEAD] == OUT_NOT_USED);
    s.chord_count = 0; /* then there is a key, but nothing to fit */
    sc_song_compile(&s);
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(!m.ok && !strcmp(m.why, "No chords yet"));
    p.what = WHAT_LEAD_NOTES;
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(m.ok && m.loops == 16);
    p.what = WHAT_EFFECTS;
    print_page_summary(&p, &s, 0, "soul", 48000, &m);
    CHECK(m.ok && m.files == 2);
}

/* ---- A live print ------------------------------------------------------------------------- */

static void test_live(void)
{
    static sc_song s;
    print_page p;
    print_job j;
    sc_print_plan plan;
    live_print l;
    band(&s, "soul", SC_ENGINE_CHIP);
    s.tempo_bpm = 120.0f; /* a beat is 24000 frames, a bar 96000 */
    print_page_init(&p);
    p.count_in = 1;
    print_page_job(&p, &s, 0, NULL, &j);
    CHECK(sc_print_plan_make(&s, &j.p, 48000, &plan));
    CHECK(plan.preroll_frames % 96000u == 0 && plan.preroll_frames >= 2u * 96000u);
    const double down = 1000000.0, beat = 24000.0;
    const uint64_t d = 1000000u, end = d + plan.frames;
    const int beats = (int)(plan.preroll_frames / 24000u);

    print_live_at(&plan, 1, 0, 0, 5.0, &l);
    CHECK(l.phase == LIVE_WAIT);
    for (int b = beats; b > 0; --b) { /* the number changes on the beat */
        print_live_at(&plan, 1, d, end, down - b * beat + 10.0, &l);
        CHECK(l.beats_to_go == b);
        CHECK(l.phase == (b > beats - 4 ? LIVE_CLICKS : LIVE_ARM)); /* clicks for one bar only */
        print_live_at(&plan, 0, d, end, down - b * beat + 10.0, &l);
        CHECK(l.phase == LIVE_ARM); /* without them it is silent throughout */
    }
    print_live_at(&plan, 0, d, end, down, &l);
    CHECK(l.phase == LIVE_PLAYING && l.bar == 1 && l.loop == 1 && l.since_downbeat == 0.0);
    CHECK(l.bars == 4 && l.loops == 2 && l.done == 0.0);
    print_live_at(&plan, 0, d, end, down + 3.0 * 4.0 * beat + 1.0, &l);
    CHECK(l.bar == 4 && l.loop == 1);
    print_live_at(&plan, 0, d, end, down + 4.0 * 4.0 * beat + 1.0, &l);
    CHECK(l.bar == 1 && l.loop == 2 && l.done > 0.5 && l.done < 0.51);
    print_live_at(&plan, 0, d, end, (double)end - 1.0, &l);
    CHECK(l.phase == LIVE_PLAYING && l.bar == 4 && l.loop == 2);
    print_live_at(&plan, 0, d, end, (double)end, &l);
    CHECK(l.phase == LIVE_DONE && l.done == 1.0);
}

/* South: a file can be stopped, a take somebody played cannot, neither before nor while it is saved. */
static void test_press(void)
{
    CHECK(print_page_press(0, 0, 0) == PRINT_PRESS_START);
    CHECK(print_page_press(0, 1, 0) == PRINT_PRESS_START); /* saved: the next one */
    CHECK(print_page_press(1, 0, 0) == PRINT_PRESS_STOP);
    CHECK(print_page_press(1, 1, 0) == PRINT_PRESS_NOTHING);
    CHECK(print_page_press(0, 0, 1) == PRINT_PRESS_NOTHING && print_page_press(0, 1, 1) == PRINT_PRESS_NOTHING);
}

/* Stopped just after a bar line, with the stats still those of just before it: the bar counts. */
static void test_live_cut(void)
{
    static sc_song s;
    static float x[2 * 512];
    const sc_config cfg = { 48000u, 512u };
    const size_t need = sc_engine_size(&cfg);
    void *mem = malloc(need);
    sc_engine *e = mem ? sc_engine_init(mem, need, &cfg) : NULL;
    print_page p;
    print_job j;
    sc_print_plan plan;
    sc_stats st;
    sc_cmd c;
    CHECK(e != NULL);
    if (!e)
        return;
    band(&s, "soul", SC_ENGINE_CHIP);
    s.tempo_bpm = 120.0f; /* a bar is 96000 frames */
    sc_song_compile(&s);
    print_page_init(&p);
    print_page_job(&p, &s, 0, NULL, &j);
    CHECK(sc_print_plan_make(&s, &j.p, 48000u, &plan) && plan.loop_frames == 4u * 96000u);
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_SONG;
    c.u.song = &s;
    CHECK(sc_engine_post(e, &c));
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_PRINT;
    c.u.print = j.p;
    CHECK(sc_engine_post(e, &c));
    sc_engine_render(e, x, 512);
    CHECK(print_live_cut(e, &plan, &st) == 0 && st.print_phase == SC_PRINT_PREROLL);
    uint64_t at = st.frames_rendered;
    for (unsigned bar = 1; bar <= 5; ++bar) { /* the fifth is in the second loop */
        const uint64_t line = st.print_downbeat + bar * 96000u;
        while (at < line - 1) {
            const uint32_t n = line - 1 - at < 512u ? (uint32_t)(line - 1 - at) : 512u;
            sc_engine_render(e, x, n);
            at += n;
        }
        CHECK(print_live_cut(e, &plan, &st) == 16u * (bar - 1));
        sc_engine_render(e, x, 1);
        ++at;
        CHECK(st.frames_rendered == line - 1); /* as the app has it until it draws again */
        CHECK(print_live_cut(e, &plan, &st) == 16u * bar && st.frames_rendered == line);
    }
    memset(&c, 0, sizeof c);
    c.type = SC_CMD_STOP;
    CHECK(sc_engine_post(e, &c));
    sc_engine_render(e, x, 512);
    CHECK(print_live_cut(e, &plan, &st) == 0);
    free(mem);
}

/* ---- Files ------------------------------------------------------------------------------------ */

static long size_of(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fclose(f);
    return n;
}

static int same_file(const char *a, const char *b)
{
    static unsigned char x[65536], y[65536];
    FILE *f = fopen(a, "rb"), *g = fopen(b, "rb");
    int same = f && g;
    while (same) {
        const size_t n = fread(x, 1, sizeof x, f), m = fread(y, 1, sizeof y, g);
        same = n == m && !memcmp(x, y, n);
        if (n < sizeof x)
            break;
    }
    if (f) fclose(f);
    if (g) fclose(g);
    return same;
}

static void path_of(const save_job *s, char *out, size_t cap)
{
    snprintf(out, cap, "%s/%s", s->dir, s->name);
}

static int stop_at_half(void *user, double done)
{
    *(double *)user = done;
    return done < 0.5;
}

#define LIVE_DIR "test_print_live_files"
/* A live print somebody played in: the print and the line alone, one pair of names, as long as each
 * other, a line each in the notes; none of it if nobody played, neither if it was stopped. */
/* Chords held by hand in a live print: saved also without a melody, named and noted by bar and beat. */
static void test_hand_files(void)
{
    static sc_song s;
    static save_job j;
    static sc_played k[3];
    static print_hand h;
    print_page p;
    print_job job;
    sc_found_chord f;
    sc_held_chord held;
    char path[PRINT_PATH_MAX], text[PRINT_NOTE_MAX] = "";
    const uint8_t keys[3] = { 41, 45, 48 };
    band(&s, "soul", SC_ENGINE_CHIP);
    sc_song_compile(&s);
    print_page_init(&p);
    print_page_job(&p, &s, 0, NULL, &job);
    sc_print_plan plan;
    CHECK(sc_print_plan_make(&s, &job.p, 48000u, &plan));
    const double beat = (double)plan.loop_frames * 4.0 / (double)plan.loop_16ths;
    CHECK(sc_chord_find(s.key_root, s.key_mode, keys, 3, 1, &f) == SC_FIND_CHORD);
    memset(k, 0, sizeof k);
    k[0].type = SC_CMD_HOLD_CHORD;
    k[0].at = (int64_t)(5.5 * beat); /* lands on the third beat of bar 2 */
    memcpy(k[0].h, f.h, sizeof f.h);
    k[0].seat = s.key_root;
    k[0].pitch = s.key_mode;
    k[0].length_16ths = SC_LATE_MS;
    k[1].type = SC_CMD_RELEASE_CHORD;
    k[1].at = (int64_t)(6.5 * beat);
    memcpy(j.played, k, sizeof k);
    CHECK(save_job_live(&j, &job, &s, 48000u, 2, "soul", LIVE_DIR));
    CHECK(save_job_run(&j) == SAVE_OK && !j.no_note);
    printf("by hand: %s, %s\n", j.name, j.hand.s);
    CHECK(strstr(j.name, "bar_hand.wav") && !j.line[0]);
    CHECK(strstr(j.hand.s, " 2.3, loop 3.1") && j.hand.n == 2);
    FILE *in = fopen(LIVE_DIR "/" PRINT_NOTES, "r");
    CHECK(in && fgets(text, sizeof text, in) && strstr(text, "_hand.wav | by hand: ") && strstr(text, " | written: "));
    if (in)
        fclose(in);
    snprintf(path, sizeof path, "%s/%s", j.dir, j.name);
    (void)remove(path);
    (void)remove(LIVE_DIR "/" PRINT_NOTES);
    rmdir(LIVE_DIR);
    /* stopped before it lands: nothing to save */
    job.cut_16ths = 16;
    memcpy(j.played, k, sizeof k);
    j.played[0].at = (int64_t)(3.5 * beat);
    CHECK(!save_job_live(&j, &job, &s, 48000u, 1, "soul", LIVE_DIR));
    memcpy(held.h, f.h, sizeof f.h);
    held.key_root = s.key_root;
    held.key_mode = s.key_mode;
    for (int i = 0; i < 20; ++i)
        print_hand_add(&h, i % 2 ? NULL : &held, (uint32_t)i);
    CHECK(h.n == 20 && strstr(h.s, "loop 4.4 and 4 more") && !strstr(h.s, "and 3"));
}

static void test_live_files(void)
{
    static sc_song s;
    static save_job j;
    static const sc_played k[] = { { -1, SC_CMD_NOTE_ON, SC_SEAT_LEAD, 72, 0, 0, 50000, { 0 }, 0 },
                                   { 9000, SC_CMD_NOTE_OFF, SC_SEAT_LEAD, 72, 0, 0, 0, { 0 }, 0 } };
    print_page p;
    print_job job;
    char mix[2][PRINT_PATH_MAX], line[2][PRINT_PATH_MAX];
    band(&s, "soul", SC_ENGINE_CHIP);
    sc_seat_default(&s.seats[SC_SEAT_LEAD], SC_SEAT_LEAD);
    s.seats[SC_SEAT_LEAD].level = 0.3f;
    s.seats[SC_SEAT_LEAD].print = 0;
    sc_song_compile(&s);
    print_page_init(&p);
    print_page_job(&p, &s, 0, NULL, &job);
    CHECK(!save_job_live(&j, &job, &s, 48000u, 0, "soul", LIVE_DIR));
    CHECK(!save_job_live(&j, &job, &s, 48000u, -1, "soul", LIVE_DIR));
    for (int i = 0; i < 2; ++i) {
        memcpy(j.played, k, sizeof k);
        j.files = 3; /* left over from a print of chord notes */
        CHECK(save_job_live(&j, &job, &s, 48000u, 2, "soul", LIVE_DIR) && j.files == 1);
        CHECK(save_job_run(&j) == SAVE_OK && !j.no_note && j.files == 1);
        printf("live files: %s and %s\n", j.name, j.line);
        CHECK(strstr(j.line, "lead") && !strstr(j.name, "lead"));
        CHECK((strstr(j.name, "-2.wav") != NULL) == (i == 1) && (strstr(j.line, "-2.wav") != NULL) == (i == 1));
        snprintf(mix[i], sizeof mix[i], "%s/%s", j.dir, j.name);
        snprintf(line[i], sizeof line[i], "%s/%s", j.dir, j.line);
        CHECK(size_of(mix[i]) == (long)(44 + 6 * print_job_frames(&job, &s, 48000u)));
        CHECK(size_of(line[i]) == size_of(mix[i]));
    }
    CHECK(same_file(mix[0], mix[1]) && same_file(line[0], line[1]) && !same_file(mix[0], line[0]));
    /* One that was stopped after two bars is as long as those, and begins like the whole one. */
    print_job cut = job;
    cut.cut_16ths = 32;
    j.played[1].at = 96000 * 4; /* let go after the stop */
    j.played_n = 2;
    CHECK(save_job_live(&j, &cut, &s, 48000u, 2, "soul", LIVE_DIR) && j.played_n == 1);
    CHECK(save_job_run(&j) == SAVE_OK && strstr(j.name, "2bar") && strstr(j.line, "2bar_lead"));
    char part[2][PRINT_PATH_MAX];
    snprintf(part[0], sizeof part[0], "%s/%s", j.dir, j.name);
    snprintf(part[1], sizeof part[1], "%s/%s", j.dir, j.line);
    CHECK(print_job_frames(&cut, &s, 48000u) == print_job_frames(&job, &s, 48000u) / 4);
    for (int i = 0; i < 2; ++i) {
        CHECK(size_of(part[i]) == (long)(44 + 6 * print_job_frames(&cut, &s, 48000u)));
        (void)remove(part[i]);
    }
    memcpy(j.played, k, sizeof k);
    j.played[0].at = 96000 * 4; /* nothing was played before the stop */
    CHECK(!save_job_live(&j, &cut, &s, 48000u, 1, "soul", LIVE_DIR));
    memcpy(j.played, k, sizeof k);
    double seen = 0.0;
    save_job_live(&j, &job, &s, 48000u, 2, "soul", LIVE_DIR);
    j.progress = stop_at_half;
    j.user = &seen;
    CHECK(save_job_run(&j) == SAVE_STOPPED);
    char path[PRINT_PATH_MAX];
    snprintf(path, sizeof path, "%s/%s", j.dir, j.name);
    CHECK(size_of(path) == -1);
    snprintf(path, sizeof path, "%s/%s", j.dir, j.line);
    CHECK(size_of(path) == -1);
    for (int i = 0; i < 2; ++i) {
        (void)remove(mix[i]);
        (void)remove(line[i]);
    }
    (void)remove(LIVE_DIR "/" PRINT_NOTES);
    rmdir(LIVE_DIR);
}

/* Chord hits: how many slices the page promises for so many different chords. */
static void test_many_hits(void)
{
    static sc_song s;
    static const struct { int chords, slices; } k[] = { { 4, 8 }, { 8, 16 }, { 9, 16 }, { 16, 16 }, { 17, 32 }, { 24, 32 }, { 32, 32 } };
    print_page p;
    print_summary m;
    print_page_init(&p);
    p.what = WHAT_CHORD_SHOTS;
    for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) {
        band(&s, "soul", SC_ENGINE_CHIP);
        s.chord_count = (uint8_t)k[i].chords;
        for (int c = 0; c < k[i].chords; ++c) { /* twelve roots, major, minor, then with a seventh */
            static const uint8_t degree[12] = { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 }, flat[12] = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 };
            sc_slot f;
            memset(&f, 0, sizeof f);
            f.degree = degree[c % 12];
            f.accidental = flat[c % 12] ? SC_ACC_FLAT : SC_ACC_NATURAL;
            f.triad_explicit = 1;
            f.triad = c / 12 == 1 ? SC_TRIAD_MIN : SC_TRIAD_MAJ;
            f.seventh = c / 12 == 2 ? SC_SEV_B7 : SC_SEV_NONE;
            s.chords[c] = chord_make(&f);
        }
        sc_song_compile(&s);
        print_page_summary(&p, &s, 0, "soul", 48000, &m);
        CHECK(m.ok && m.loops == k[i].slices);
        p.apart = ~0u; /* no more than 16 files in a folder */
        print_page_summary(&p, &s, 0, "soul", 48000, &m);
        CHECK(m.ok && m.files == (k[i].chords <= 8 ? 2 * k[i].chords : k[i].chords) && m.folders == (m.files > 16 ? 2 : 1));
        CHECK(!strcmp(m.name, m.folders == 2 ? "soul_112_Cmaj_chrd_1-16" : "soul_112_Cmaj_chrd"));
        p.apart = 0;
        print_page_summary(&p, &s, 0, "soul", 48000, &m);
        CHECK(strstr(m.name, k[i].slices == 32 ? "_32sl_" : k[i].slices == 16 ? "_16sl_" : "_8sl_"));
    }
}

/* The text of a file, "" when there is none. */
static const char *text_of(const char *path)
{
    static char text[4096];
    FILE *f = fopen(path, "rb");
    const size_t n = f ? fread(text, 1, sizeof text - 1, f) : 0;
    text[n] = '\0';
    if (f)
        fclose(f);
    return text;
}

#define NOTES DIR_OUT "/" PRINT_NOTES

/* The line about a print, and how it gets into the notes. */
static void test_notes(void)
{
    static sc_song s;
    print_page p;
    print_job j;
    char line[PRINT_NOTE_MAX], small[20];
    band(&s, "soul", SC_ENGINE_CHIP);
    print_page_init(&p);
    static const struct { int what; const char *end; } k[] = {
        { WHAT_LOOP, " | 8 bars | 2 loops" }, { WHAT_CHOPS, " | 4 bars | 1 loop | 16 slices" },
        { WHAT_SESSION, " | 32 bars | 8 takes" }, { WHAT_DRUM_SHOTS, " | 16 slices, drum hits" },
        { WHAT_PERC_SHOTS, " | 8 slices, percussion hits" },
        { WHAT_CHORD_SHOTS, " slices, chord hits" }, { WHAT_LEAD_NOTES, " | 16 slices, lead notes" },
        { WHAT_CHORD_NOTES, " | 8 slices, notes for Fadd9, chord 2" }, { WHAT_EFFECTS, " | 4 slices, riser and fall" },
    };
    p.apart = 0;
    for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) {
        p.what = k[i].what;
        print_page_job(&p, &s, 0, "soul", &j);
        j.file = 1; /* only looked at where there are several */
        const size_t n = print_job_note(line, sizeof line, &j, &s, PRINT_FILE_RATE, NULL, "a.wav");
        CHECK(n == strlen(line) && !strncmp(line, "a.wav | Am Fadd9 C G7 | C major | 112 BPM | ", 44));
        CHECK(n > strlen(k[i].end) && !strcmp(line + n - strlen(k[i].end), k[i].end));
    }
    p.what = WHAT_LOOP;
    print_page_job(&p, &s, 0, "soul", &j);
    s.key_root = 6;
    s.key_mode = SC_MODE_DORIAN;
    s.chords[0].length_16ths = 8;
    j.take = 3;
    print_job_note(line, sizeof line, &j, &s, PRINT_FILE_RATE, "bass", "b.wav");
    CHECK(strstr(line, " dorian | ") && strstr(line, " | 7 bars | 2 loops | take 3 | only bass"));
    CHECK(print_job_note(small, sizeof small, &j, &s, PRINT_FILE_RATE, NULL, "a-long-name.wav") < sizeof small);
    s.chord_count = 0;
    print_job_note(line, sizeof line, &j, &s, PRINT_FILE_RATE, NULL, "c.wav");
    CHECK(!strncmp(line, "c.wav | no chords | ", 20));

    /* the folder is there by now */
    remove(NOTES);
    CHECK(print_note_add(DIR_OUT, "nobody asked", false) && !text_of(NOTES)[0]);
    CHECK(print_note_add(DIR_OUT, "one", true) && print_note_add(DIR_OUT, "two", false));
    CHECK(!strcmp(text_of(NOTES), "one\ntwo\n"));
    FILE *f = fopen(NOTES, "ab"); /* the power went while a line was written */
    if (f) {
        fputs("thr", f);
        fclose(f);
    }
    CHECK(print_note_add(DIR_OUT, "four", true) && !strcmp(text_of(NOTES), "one\ntwo\nthr\nfour\n"));
    CHECK(!print_note_add(DIR_OUT "/no/where", "five", true));
    remove(NOTES);
    make_dir(NOTES); /* there is something, and it cannot be read: that is not "no notes" */
    CHECK(!print_note_add(DIR_OUT, "six", false) && !print_note_add(DIR_OUT, "seven", true));
    rmdir(NOTES);
}

static void test_files(void)
{
    remove(NOTES);
    static sc_song s;
    static save_job a, b;
    print_page p;
    char pa[PRINT_PATH_MAX], pb[PRINT_PATH_MAX];
    band(&s, "soul", SC_ENGINE_CHIP);
    print_page_init(&p);
    p.loops = 0;
    p.to_file = 1;

    save_job_set(&a, &p, &s, 0, "soul", DIR_OUT);
    CHECK(save_job_run(&a) == SAVE_OK); /* makes the folder too */
    path_of(&a, pa, sizeof pa);
    const long size = size_of(pa);
    CHECK(size == 44 + 6 * (long)print_job_frames(&a.job, &a.song, PRINT_FILE_RATE));
    save_job_set(&b, &p, &s, 0, "soul", DIR_OUT); /* the same again goes beside it */
    CHECK(save_job_run(&b) == SAVE_OK && strcmp(a.name, b.name) != 0);
    path_of(&b, pb, sizeof pb);
    CHECK(strstr(b.name, "-2.wav") && size_of(pa) == size && same_file(pa, pb));
    remove(pb);

    /* a player left out is not in the file */
    save_job_set(&b, &p, &s, BIT(SC_SEAT_BASS), "soul", DIR_OUT);
    CHECK(save_job_run(&b) == SAVE_OK);
    path_of(&b, pb, sizeof pb);
    CHECK(size_of(pb) == size && !same_file(pa, pb));
    remove(pb);
    remove(pa);

    /* a line for each of the three, with the name each got */
    const char *notes = text_of(NOTES);
    int lines = 0;
    for (const char *c = notes; *c; ++c)
        lines += *c == '\n';
    CHECK(lines == 3 && !a.no_note && !strncmp(notes, a.name, strlen(a.name)) && strstr(notes, "-2.wav | Am Fadd9 C G7 | C major"));
    const size_t had = strlen(notes);

    /* stopped: nothing is left behind */
    double seen = 0.0;
    save_job_set(&b, &p, &s, 0, "soul", DIR_OUT);
    b.progress = stop_at_half;
    b.user = &seen;
    CHECK(save_job_run(&b) == SAVE_STOPPED && seen >= 0.5 && seen < 0.6);
    CHECK(strlen(text_of(NOTES)) == had); /* no file, no line */
    path_of(&b, pb, sizeof pb);
    CHECK(size_of(pb) == -1);

    /* no folder to be had: its parent is not there */
    save_job_set(&b, &p, &s, 0, "soul", DIR_OUT "/no/where");
    CHECK(save_job_run(&b) == SAVE_NO_FOLDER);
    for (int r = SAVE_OK; r <= SAVE_EMPTY; ++r)
        CHECK(save_text((save_result)r)[0]);
}

static int there(const char *name)
{
    char path[PRINT_PATH_MAX];
    snprintf(path, sizeof path, "%s/%s", DIR_OUT, name);
    return size_of(path) >= 0;
}

static void gone(const char *name)
{
    char path[PRINT_PATH_MAX];
    snprintf(path, sizeof path, "%s/%s", DIR_OUT, name);
    remove(path);
}

/* Something under this name that cannot be opened: a folder, or a file without permissions. */
static void block(const char *path)
{
#ifdef _WIN32
    make_dir(path);
#else
    FILE *f = fopen(path, "wb");
    if (f)
        fclose(f);
    CHECK(f && chmod(path, 0) == 0);
#endif
}

/* A file per chord: all of them or none, one counter for the set, a line for each; and the same as
 * sc_render makes. */
static void test_note_files(const char *render)
{
    static const char *const first[4] = { "soul_112_Cmaj_8sl_01-Am.wav", "soul_112_Cmaj_8sl_02-Fadd9.wav",
                                          "soul_112_Cmaj_8sl_03-C.wav", "soul_112_Cmaj_8sl_04-G7.wav" };
    static const char *const second[4] = { "soul_112_Cmaj_8sl_01-Am-2.wav", "soul_112_Cmaj_8sl_02-Fadd9-2.wav",
                                           "soul_112_Cmaj_8sl_03-C-2.wav", "soul_112_Cmaj_8sl_04-G7-2.wav" };
    static sc_song s;
    static save_job a;
    char pa[PRINT_PATH_MAX], pb[PRINT_PATH_MAX], cmd[1024];
    print_page p;
    band(&s, "soul", SC_ENGINE_FM);
    print_page_init(&p);
    p.what = WHAT_CHORD_NOTES;
    remove(NOTES);
    for (int i = 0; i < 4; ++i) {
        gone(first[i]);
        gone(second[i]);
    }

    save_job_set(&a, &p, &s, 0, "soul", DIR_OUT);
    CHECK(save_job_run(&a) == SAVE_OK && a.files == 4 && !strcmp(a.name, first[0]) && !a.no_note);
    const uint64_t each = print_job_frames(&a.job, &a.song, PRINT_FILE_RATE) / 4u;
    for (int i = 0; i < 4; ++i) {
        snprintf(pa, sizeof pa, "%s/%s", DIR_OUT, first[i]);
        CHECK(size_of(pa) == 44 + 6 * (long)each && strstr(text_of(NOTES), first[i]));
    }
    CHECK(strstr(text_of(NOTES), "notes for Am, chord 1\n") && strstr(text_of(NOTES), "notes for G7, chord 4\n"));

    if (render) {
        make_dir(DIR_OTHER);
        snprintf(cmd, sizeof cmd, "\"%s\" --style soul --engine fm --print chord-notes --out-dir %s", render, DIR_OTHER);
        CHECK(system(cmd) == 0);
        for (int i = 0; i < 4; ++i) {
            snprintf(pa, sizeof pa, "%s/%s", DIR_OUT, first[i]);
            snprintf(pb, sizeof pb, "%s/%s", DIR_OTHER, first[i]);
            CHECK(same_file(pa, pb));
            remove(pb);
        }

        /* the third file cannot be written: the first two go again, and nothing is written about them */
        FILE *f = fopen(DIR_OTHER "/" PRINT_NOTES, "wb");
        if (f)
            fclose(f);
        snprintf(pb, sizeof pb, "%s/%s", DIR_OTHER, first[2]);
        make_dir(pb);
        CHECK(system(cmd) != 0);
        for (int i = 0; i < 4; ++i) {
            snprintf(pa, sizeof pa, "%s/%s", DIR_OTHER, first[i]);
            CHECK(i == 2 || size_of(pa) == -1);
            remove(pa);
        }
        CHECK(size_of(DIR_OTHER "/" PRINT_NOTES) == 0);
        rmdir(pb);
        remove(DIR_OTHER "/" PRINT_NOTES);
    }

    /* one name of the four is taken: the whole set gets the next counter */
    gone(first[0]);
    gone(first[1]);
    gone(first[3]);
    save_job_set(&a, &p, &s, 0, "soul", DIR_OUT);
    CHECK(save_job_run(&a) == SAVE_OK && !strcmp(a.name, second[0]));
    for (int i = 0; i < 4; ++i) {
        CHECK(there(second[i]) && there(first[i]) == (i == 2));
        gone(second[i]);
    }
    gone(first[2]);

    /* taken by something that cannot be read: taken all the same */
    snprintf(pa, sizeof pa, "%s/%s", DIR_OUT, first[2]);
    block(pa);
    save_job_set(&a, &p, &s, 0, "soul", DIR_OUT);
    CHECK(save_job_run(&a) == SAVE_OK && !strcmp(a.name, second[0]));
    for (int i = 0; i < 4; ++i) {
        CHECK(there(second[i]));
        gone(second[i]);
    }
    remove(pa);
    rmdir(pa);

    /* stopped in the third file: none is left, and nothing is written about them */
    const size_t had = strlen(text_of(NOTES));
    double seen = 0.0;
    save_job_set(&a, &p, &s, 0, "soul", DIR_OUT);
    a.progress = stop_at_half;
    a.user = &seen;
    CHECK(save_job_run(&a) == SAVE_STOPPED && seen >= 0.5 && seen < 0.6);
    for (int i = 0; i < 4; ++i)
        CHECK(!there(first[i]) && !there(second[i]));
    CHECK(strlen(text_of(NOTES)) == had);
    remove(NOTES);
}

/* The path sc_render is given is the one it writes to, however long. Windows opens none that is longer
 * than 260 characters, and other systems have limits too, so there may be nothing to see. */
static void test_long_path(const char *render)
{
#ifdef _WIN32
    (void)render;
#else
    static char path[1400], cmd[2400];
    size_t n = (size_t)snprintf(path, sizeof path, "%s", DIR_OUT);
    while (n < 1200u)
        n += (size_t)snprintf(path + n, sizeof path - n, "/.");
    n += (size_t)snprintf(path + n, sizeof path - n, "/long.wav");
    const long most = pathconf(DIR_OUT, _PC_PATH_MAX); /* with the 0 at the end; -1 = no limit */
    if (most >= 0 && n >= (size_t)most)
        return;
    snprintf(cmd, sizeof cmd, "\"%s\" --style soul --print drum-shots -o %s", render, path);
    CHECK(system(cmd) == 0 && there("long.wav"));
    gone("long.wav");
#endif
}

/* What the page saves and what sc_render prints, byte for byte, under the same name and with the same
 * line in the notes. */
static void test_same_as_render(const char *render)
{
    static const struct { int what, drums, engine; const char *args; } k[] = {
        { WHAT_LOOP, 0, SC_ENGINE_CHIP, "--print loop --loops 2" },
        { WHAT_LOOP, 1, SC_ENGINE_FM, "--print loop --loops 2 --drums --engine fm" },
        { WHAT_CHOPS, 0, SC_ENGINE_FM, "--print chop --regions 16 --engine fm" },
        { WHAT_SESSION, 0, SC_ENGINE_CHIP, "--print session --takes 2" },
        { WHAT_DRUM_SHOTS, 0, SC_ENGINE_CHIP, "--print drum-shots" },
        { WHAT_CHORD_SHOTS, 0, SC_ENGINE_FM, "--print chord-shots --engine fm" },
        { WHAT_CHORD_SHOTS, 1, SC_ENGINE_WAVE, "--print chord-shots --engine wave --space 1" }, /* 1: SPACE up */
        { WHAT_DRUM_SHOTS, 1, SC_ENGINE_FM, "--print drum-shots --engine fm --space 1" },
        { WHAT_PERC_SHOTS, 0, SC_ENGINE_SID, "--print perc-shots --engine sid" },
        { WHAT_LEAD_NOTES, 0, SC_ENGINE_SID, "--print lead-notes --engine sid" },
        { WHAT_LEAD_NOTES, 1, SC_ENGINE_QUAD, "--print lead-notes --engine quad --space 1" },
        { WHAT_EFFECTS, 0, SC_ENGINE_SID, "--print effect-shots --engine sid" }, /* two files */
        { WHAT_EFFECTS, 1, SC_ENGINE_WAVE, "--print effect-shots --engine wave --space 1" },
    };
    static sc_song s;
    static save_job a;
    remove(NOTES);
    for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) {
        print_page p;
        char pa[PRINT_PATH_MAX], cmd[1024];
        band(&s, "soul", k[i].engine);
        print_page_init(&p);
        p.what = k[i].what;
        p.drums = k[i].drums;
        p.takes = 0;
        p.to_file = 1;
        p.apart = 0;
        if (k[i].what >= WHAT_DRUM_SHOTS) { /* what the page says of it */
            print_summary up, down;
            sc_song_set_space(&s, 0);
            print_page_summary(&p, &s, 0, "soul", 48000u, &down);
            sc_song_set_space(&s, k[i].drums ? 100 : sc_song_space_home(&s));
            print_page_summary(&p, &s, 0, "soul", 48000u, &up);
            CHECK(up.loops == down.loops && (!k[i].drums || up.seconds > down.seconds));
            save_job_set(&a, &p, &s, 0, "soul", DIR_OUT);
            CHECK(up.seconds == (double)print_job_frames(&a.job, &a.song, PRINT_FILE_RATE) / (double)PRINT_FILE_RATE);
        }
        save_job_set(&a, &p, &s, 0, "soul", DIR_OUT);
        CHECK(save_job_run(&a) == SAVE_OK);
        path_of(&a, pa, sizeof pa);
        char pb[PRINT_PATH_MAX], note[PRINT_NOTE_MAX];
        snprintf(note, sizeof note, "%s", text_of(NOTES));
        remove(NOTES);
        make_dir(DIR_OTHER);
        FILE *f = fopen(DIR_OTHER "/" PRINT_NOTES, "wb"); /* there are notes, so it adds to them */
        if (f)
            fclose(f);
        snprintf(cmd, sizeof cmd, "\"%s\" --style soul %s --out-dir %s", render, k[i].args, DIR_OTHER);
        CHECK(system(cmd) == 0);
        snprintf(pb, sizeof pb, "%s/%s", DIR_OTHER, a.name);
        CHECK(same_file(pa, pb));
        CHECK(note[0] && !strcmp(note, text_of(DIR_OTHER "/" PRINT_NOTES)));
        remove(pa);
        remove(pb);
        CHECK(a.files == (k[i].what == WHAT_EFFECTS ? 2 : 1));
        if (a.files == 2) {
            char name[SC_PRINT_NAME_MAX];
            a.job.file = 1;
            print_job_name(name, &a.job, &a.song, PRINT_FILE_RATE, NULL);
            snprintf(pa, sizeof pa, "%s/%s.wav", DIR_OUT, name);
            snprintf(pb, sizeof pb, "%s/%s.wav", DIR_OTHER, name);
            CHECK(!strcmp(name, "soul_112_Cmaj_4sl_rise") && same_file(pa, pb));
            remove(pa);
            remove(pb);
        }
        remove(DIR_OTHER "/" PRINT_NOTES);
    }
}

/* A file per sound: a folder of its own, never one that is there, the same files as sc_render makes and the
 * same line in the notes; stopped, there is neither file nor folder. The effects are what the page plays. */
static int never(void *user, double done)
{
    *(double *)user = done;
    return done < 0.5;
}

static int count_sounds(void *user, int n)
{
    int *most = user;
    CHECK(n >= *most && n <= *most + 1); /* one after another */
    *most = n;
    return 1;
}

static int no_more(void *user, int n)
{
    (void)user;
    return n < 2;
}

static void test_apart(const char *render)
{
    static const struct { int what, engine, all, files; const char *folder, *first, *args; } k[] = {
        { WHAT_DRUM_SHOTS, SC_ENGINE_CHIP, 0, 16, "soul_112_Cmaj_drum", "01-kick_112_Cmaj", "--print drum-shots" },
        { WHAT_PERC_SHOTS, SC_ENGINE_CHIP, 0, 8, "soul_112_Cmaj_perc", "01-clap_112_Cmaj", "--print perc-shots" },
        { WHAT_CHORD_SHOTS, SC_ENGINE_FM, 0, 8, "soul_112_Cmaj_chrd", "01-Am_112_Cmaj", "--print chord-shots --engine fm" },
        { WHAT_LEAD_NOTES, SC_ENGINE_SID, 0, 16, "soul_112_Cmaj_lead", "01-C3_112_Cmaj", "--print lead-notes --engine sid" },
        { WHAT_EFFECTS, SC_ENGINE_CHIP, 0, 8, "soul_112_Cmaj_fx", "01-zap_112_Cmaj", "--print effect-shots" },
        { WHAT_EFFECTS, SC_ENGINE_FM, 1, 8, "soul_112_Cmaj_fx", "01-zap_112_Cmaj",
          "--print effect-shots --engine fm --vinyl 50 --song-tone 1 --space 1 --width 1" },
        { WHAT_EFFECTS, SC_ENGINE_WAVE, 0, 8, "soul_112_Cmaj_fx", "01-zap_112_Cmaj", "--print effect-shots --engine wave" },
        { WHAT_EFFECTS, SC_ENGINE_SID, 0, 8, "soul_112_Cmaj_fx", "01-zap_112_Cmaj", "--print effect-shots --engine sid" },
        { WHAT_EFFECTS, SC_ENGINE_QUAD, 0, 8, "soul_112_Cmaj_fx", "01-zap_112_Cmaj", "--print effect-shots --engine quad" },
    };
    static sc_song s;
    static save_job a;
    static tryout t;
    char pa[PRINT_PATH_MAX], pb[PRINT_PATH_MAX], name[SC_PRINT_NAME_MAX], want[64];
    for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) {
        print_page p;
        band(&s, "soul", k[i].engine);
        if (k[i].all) {
            s.vinyl = 50;
            s.width = 100;
            sc_song_set_tone(&s, 100);
            sc_song_set_space(&s, 100);
        }
        print_page_init(&p);
        p.what = k[i].what;
        p.apart = 1u << p.what;
        remove(NOTES);
        for (int turn = 0; turn < 2; ++turn) { /* the same again goes into another folder */
            save_job_set(&a, &p, &s, 0, "soul", DIR_OUT);
            CHECK(save_job_run(&a) == SAVE_OK && a.files == k[i].files && a.folders == 1 && !a.no_note);
            snprintf(want, sizeof want, "%s%s/", k[i].folder, turn ? "-2" : "");
            CHECK(!strcmp(a.name, want));
        }
        CHECK(strstr(text_of(NOTES), k[i].folder) && strstr(text_of(NOTES), "-2/ | Am Fadd9 C G7 | C major | 112 BPM | "));
        snprintf(want, sizeof want, "%d files, ", k[i].files);
        CHECK(strstr(text_of(NOTES), want));
        CHECK(!strstr(text_of(NOTES), ", sparkle on Am\n") == !(k[i].what == WHAT_EFFECTS && k[i].engine == SC_ENGINE_CHIP));
        char note[PRINT_NOTE_MAX];
        snprintf(note, sizeof note, "%.*s", (int)strcspn(text_of(NOTES), "\n") + 1, text_of(NOTES));
        if (render) {
            char cmd[1024];
            make_dir(DIR_OTHER);
            FILE *f = fopen(DIR_OTHER "/" PRINT_NOTES, "wb");
            if (f)
                fclose(f);
            snprintf(cmd, sizeof cmd, "\"%s\" --style soul %s --separate --out-dir %s", render, k[i].args, DIR_OTHER);
            CHECK(system(cmd) == 0 && !strcmp(note, text_of(DIR_OTHER "/" PRINT_NOTES)));
            remove(DIR_OTHER "/" PRINT_NOTES);
        }
        const int fx = k[i].what == WHAT_EFFECTS;
        if (fx) { /* what the page plays, at the rate of the files */
            int most = 0;
            CHECK(tryout_set(&t, &p, &s, 0, "soul", PRINT_FILE_RATE) && tryout_make(&t, count_sounds, &most) && most == 8);
            CHECK(!tryout_set(&t, &p, &s, 0, "soul", PRINT_FILE_RATE)); /* the same: it need not be made again */
            p.apart = 0;
            CHECK(!tryout_set(&t, &p, &s, 0, "soul", PRINT_FILE_RATE)); /* the sounds do not depend on that */
            CHECK(!strcmp(t.word[0], "zap") && !strcmp(t.word[7], "fall"));
            p.apart = 1u << p.what;
        }
        for (int n = 0; n < k[i].files; ++n) {
            a.job.file = (uint32_t)n;
            print_job_name(name, &a.job, &a.song, PRINT_FILE_RATE, NULL);
            CHECK(strlen(name) <= PRINT_SOUND_LEN && (n || !strcmp(name, k[i].first)));
            snprintf(pa, sizeof pa, "%s/%s/%s.wav", DIR_OUT, k[i].folder, name);
            snprintf(pb, sizeof pb, "%s/%s-2/%s.wav", DIR_OUT, k[i].folder, name);
            CHECK(size_of(pa) > 44 && same_file(pa, pb));
            remove(pb);
            if (fx) {
                static wav_file w;
                remove(DIR_OUT "/heard.wav");
                CHECK(size_of(pa) == 44 + 6 * (long)t.len[n]);
                CHECK(wav_open(&w, DIR_OUT "/heard.wav", PRINT_FILE_RATE, PRINT_FILE_BITS, 1) == WAV_OK);
                for (uint32_t at = 0; at < t.len[n]; at += 256u)
                    CHECK(wav_put(&w, t.pcm + 2u * (t.from[n] + at), t.len[n] - at < 256u ? t.len[n] - at : 256u));
                CHECK(wav_close(&w) == 0);
                CHECK(same_file(pa, DIR_OUT "/heard.wav"));
                remove(DIR_OUT "/heard.wav");
            }
            if (render) {
                snprintf(pb, sizeof pb, "%s/%s/%s.wav", DIR_OTHER, k[i].folder, name);
                CHECK(same_file(pa, pb));
                remove(pb);
            }
            remove(pa);
        }
        snprintf(pa, sizeof pa, "%s/%s", DIR_OUT, k[i].folder);
        CHECK(rmdir(pa) == 0); /* there was nothing else in it */
        snprintf(pa, sizeof pa, "%s/%s-2", DIR_OUT, k[i].folder);
        CHECK(rmdir(pa) == 0);
        snprintf(pa, sizeof pa, "%s/%s", DIR_OTHER, k[i].folder);
        CHECK(!render || rmdir(pa) == 0);

        const size_t had = strlen(text_of(NOTES));
        double seen = 0.0;
        save_job_set(&a, &p, &s, 0, "soul", DIR_OUT);
        a.progress = never;
        a.user = &seen;
        CHECK(save_job_run(&a) == SAVE_STOPPED && seen >= 0.5 && seen < 0.7);
        snprintf(pa, sizeof pa, "%s/%s", DIR_OUT, k[i].folder);
        make_dir(pa);
        CHECK(rmdir(pa) == 0 && strlen(text_of(NOTES)) == had); /* it was empty, or not there */
    }
    remove(NOTES);

    /* more than 16 chords: two folders, a line for each */
    print_page p;
    static sc_song many;
    print_page_init(&p);
    p.what = WHAT_CHORD_SHOTS;
    p.apart = 1u << p.what;
    band(&many, "soul", SC_ENGINE_CHIP);
    many.chord_count = 18;
    for (int c = 0; c < 18; ++c) {
        static const uint8_t degree[12] = { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 }, flat[12] = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 };
        sc_slot f;
        memset(&f, 0, sizeof f);
        f.degree = degree[c % 12];
        f.accidental = flat[c % 12] ? SC_ACC_FLAT : SC_ACC_NATURAL;
        f.triad_explicit = 1;
        f.triad = c / 12 ? SC_TRIAD_MIN : SC_TRIAD_MAJ;
        many.chords[c] = chord_make(&f);
    }
    sc_song_compile(&many);
    save_job_set(&a, &p, &many, 0, "soul", DIR_OUT);
    CHECK(save_job_run(&a) == SAVE_OK && a.files == 18 && a.folders == 2 && !strcmp(a.name, "soul_112_Cmaj_chrd_1-16/"));
    CHECK(strstr(text_of(NOTES), "_1-16/ | ") && strstr(text_of(NOTES), "| 16 files, chord hits\n"));
    CHECK(strstr(text_of(NOTES), "_17-18/ | ") && strstr(text_of(NOTES), "| 2 files, chord hits\n"));
    for (int n = 0; n < 18; ++n) {
        a.job.file = (uint32_t)n;
        print_job_name(name, &a.job, &a.song, PRINT_FILE_RATE, NULL);
        snprintf(pa, sizeof pa, "%s/soul_112_Cmaj_chrd_%s/%s.wav", DIR_OUT, n < 16 ? "1-16" : "17-18", name);
        CHECK(size_of(pa) > 44);
        remove(pa);
    }
    CHECK(rmdir(DIR_OUT "/soul_112_Cmaj_chrd_1-16") == 0 && rmdir(DIR_OUT "/soul_112_Cmaj_chrd_17-18") == 0);
    remove(NOTES);

    /* stopped while they are being made */
    band(&s, "soul", SC_ENGINE_CHIP);
    p.what = WHAT_EFFECTS;
    CHECK(tryout_set(&t, &p, &s, 0, "soul", 48000u) && !tryout_make(&t, no_more, NULL));
    tryout_free(&t);
}

/* Playing them: the band goes and comes without a jump and untouched, every sound is whole, with silence
 * between them; the size of a block does not matter. */
#define PLAY_RATE 48000
static void test_tryout_mix(void)
{
    enum { ALL = 60000 };
    static float pcm[2 * 5000], out[2][2 * ALL];
    static tryout t;
    t.n = 2;
    t.pcm = pcm;
    t.len[0] = 2000;
    t.from[1] = 2000;
    t.len[1] = 3000;
    for (int i = 0; i < 2 * 5000; ++i)
        pcm[i] = i < 4000 ? 0.25f : -0.5f;
    for (int turn = 0; turn < 2; ++turn) {
        tryout_play p;
        memset(&p, 0, sizeof p);
        for (int i = 0; i < 2 * ALL; ++i)
            out[turn][i] = 0.75f;
        for (int at = 0; at < ALL;) {
            const int n = turn ? 100 : 500;
            /* asked for from frame 1000, the first ready at 2000, the second not before 20000 */
            tryout_mix(&p, &t, at >= 1000, at < 2000 ? 0 : at < 20000 ? 1 : 2, out[turn] + 2 * at, (uint32_t)n, PLAY_RATE);
            at += n;
        }
        CHECK(p.sound == 2 && tryout_rests(&p));
        tryout_mix(&p, &t, 0, 2, out[turn], 0, PLAY_RATE);
        CHECK(p.sound == 0);
    }
    CHECK(!memcmp(out[0], out[1], sizeof out[0]));
    const float *x = out[0];
    int first = 0, second = 0, back = 0;
    for (int i = 0; i < ALL; ++i) {
        const float v = x[2 * i];
        CHECK(v == x[2 * i + 1]);
        first += v == 0.25f && i > 2400;
        second += v == -0.5f;
        CHECK(i >= 2000 || v == 0.75f); /* the band stays until there is something to hear */
        CHECK(i < 2600 || i > 3000 || v == 0.25f);
        back += i > 30000 && v == 0.75f;
    }
    CHECK(first >= 1999 && first <= 2001 && second == 3000 && back > 20000 && x[2 * ALL - 1] == 0.75f);

    /* let go in the middle of a sound: it fades, then the band comes back */
    tryout_play p;
    memset(&p, 0, sizeof p);
    float was = 0.75f;
    for (int i = 0; i < 6000; ++i) {
        float f[2] = { 0.75f, 0.75f };
        tryout_mix(&p, &t, i < 1000, 2, f, 1, PLAY_RATE);
        CHECK((f[0] > was ? f[0] - was : was - f[0]) < 0.01f || i == 480 || i == 481); /* the sound's own start */
        was = f[0];
    }
    CHECK(was == 0.75f && tryout_rests(&p) && p.sound == 0);
}

/* One-shots are those of the take: the noise on its drums and how it voices its chords, as the app has
 * them (the take is in its seats) and as the renderer makes them when it is told the take. */
static void test_shots_of_take(const char *render)
{
    static const struct { int what, vinyl, all; const char *args; } k[] = {
        { WHAT_DRUM_SHOTS, 100, 0, "--print drum-shots --vinyl 100" },
        { WHAT_CHORD_SHOTS, 0, 0, "--print chord-shots" },
        { WHAT_CHORD_SHOTS, 50, 1, "--print chord-shots --vinyl 50 --song-tone 1 --ensemble 1 --width 1 --space 1" },
        { WHAT_DRUM_SHOTS, 50, 1, "--print drum-shots --vinyl 50 --song-tone 1 --ensemble 1 --width 1 --space 1" },
    };
    static sc_song s;
    static save_job a;
    for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) {
        print_page p;
        print_summary m;
        char pa[PRINT_PATH_MAX], cmd[1024];
        band(&s, "soul", SC_ENGINE_FM);
        s.vinyl = (uint8_t)k[i].vinyl;
        if (k[i].all) {
            for (int seat = 0; seat < SC_MAX_SEATS; ++seat)
                if (s.seats[seat].role == SC_SEAT_CHORDS || s.seats[seat].role == SC_SEAT_SECTION)
                    s.seats[seat].patch.ensemble = 100;
            s.width = 100;
            sc_song_set_tone(&s, 100);
            sc_song_set_space(&s, 100);
        }
        sc_song_set_take(&s, 3);
        sc_song_compile(&s);
        print_page_init(&p);
        p.what = k[i].what;
        p.apart = 0;
        print_page_summary(&p, &s, 0, "soul", 48000u, &m);
        save_job_set(&a, &p, &s, 0, "soul", DIR_OUT);
        CHECK(save_job_run(&a) == SAVE_OK);
        CHECK(m.seconds == (double)print_job_frames(&a.job, &a.song, PRINT_FILE_RATE) / (double)PRINT_FILE_RATE);
        path_of(&a, pa, sizeof pa);
        CHECK(size_of(pa) > (long)(m.seconds * PRINT_FILE_RATE) * 4); /* always two channels, of two bytes or more */
        for (int take = 3; take >= 0; take -= 3) {
            snprintf(cmd, sizeof cmd, "\"%s\" --style soul --engine fm %s --take %d -o %s/other.wav", render,
                     k[i].args, take, DIR_OUT);
            CHECK(system(cmd) == 0);
            CHECK(same_file(pa, DIR_OUT "/other.wav") == (take == 3));
            remove(DIR_OUT "/other.wav");
        }
        remove(pa);
    }
}

/* A progression written with the buttons prints as the built-in one with the same chords does, and
 * an empty loop is not printed. */
static void test_written_chords(const char *render)
{
    static const int face[4] = { BTN_SOUTH, BTN_EAST, BTN_NORTH, BTN_WEST };
    static sc_song s;
    static save_job a;
    static chord_edit e;
    print_page p;
    print_summary sum;
    char pa[PRINT_PATH_MAX], cmd[1024];
    sc_chord heard;

    band(&s, "soul", SC_ENGINE_CHIP);
    chord_edit_init(&e);
    while (e.now.count)
        chord_delete(&e);
    chord_edit_apply(&e, &s);
    sc_song_compile(&s);
    print_page_init(&p);
    print_page_summary(&p, &s, 0, "soul", 48000, &sum);
    CHECK(!sum.ok && sum.why && !strcmp(sum.why, "No chords yet"));

    for (int i = 0; i < 4; ++i)
        CHECK(chord_place(&e, face[i], 0, 0, COLOUR_NONE, &heard) == CHORD_DONE);
    chord_edit_apply(&e, &s);
    sc_song_compile(&s);
    p.what = WHAT_LOOP;
    p.drums = 0;
    p.to_file = 1;
    print_page_summary(&p, &s, 0, "soul", 48000, &sum);
    CHECK(sum.ok);
    save_job_set(&a, &p, &s, 0, "soul", DIR_OUT);
    CHECK(save_job_run(&a) == SAVE_OK);
    path_of(&a, pa, sizeof pa);
    if (render) {
        snprintf(cmd, sizeof cmd, "\"%s\" --style soul --prog I-V-vi-IV --print loop --loops 2 -o %s/other.wav", render,
                 DIR_OUT);
        CHECK(system(cmd) == 0);
        CHECK(same_file(pa, DIR_OUT "/other.wav"));
        remove(DIR_OUT "/other.wav");
    }
    remove(pa);
}

/* The style's sounds and those picked on the band page are in the file: the same bytes as the
 * renderer makes when it is told the same sounds. */
static void test_sounds_printed(const char *render)
{
    static sc_song s;
    static save_job a;
    char pa[PRINT_PATH_MAX], cmd[1024];
    sound_pick pick[SC_MAX_SEATS];
    print_page p;
    int soul = 0;
    while (strcmp(sc_style_id(soul), "soul"))
        ++soul;
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        pick[i].role = PICK_NONE;
    const sound_pick bass = { SC_SEAT_BASS, (int8_t)soul, SC_VOICE_SLAP, PICK_NONE };
    const sound_pick kit = { SC_SEAT_DRUMS, (int8_t)soul, SC_VOICE_KIT + SC_KIT_HAND, PICK_NONE };
    for (int picked = 0; picked < 2; ++picked) {
        if (picked) {
            pick[SC_SEAT_BASS] = bass;
            pick[DRUMMER] = kit;
        }
        band(&s, "soul", SC_ENGINE_FM);
        for (int i = 0; i < SC_MAX_SEATS; ++i)
            sound_pick_apply(&pick[i], &s.seats[i], SC_ENGINE_FM, soul, 0);
        sc_song_compile(&s);
        print_page_init(&p);
        p.to_file = 1;
        save_job_set(&a, &p, &s, 0, "soul", DIR_OUT);
        CHECK(save_job_run(&a) == SAVE_OK);
        path_of(&a, pa, sizeof pa);
        snprintf(cmd, sizeof cmd, "\"%s\" --style soul --print loop --loops 2 --drums --engine fm --sounds %s "
                 "-o %s/other.wav", render, picked ? "--voice bass=slap-bass --voice drums=hand-kit" : "", DIR_OUT);
        CHECK(system(cmd) == 0);
        CHECK(same_file(pa, DIR_OUT "/other.wav"));
        remove(pa);
        remove(DIR_OUT "/other.wav");
    }
}

static uint32_t sum_of(const char *path)
{
    uint32_t sum = 2166136261u;
    FILE *f = fopen(path, "rb");
    for (int c; f && (c = fgetc(f)) != EOF;)
        sum = (sum ^ (uint32_t)c) * 16777619u;
    if (f) fclose(f);
    return sum;
}

/* A player on another chip than the band is in the file on that chip, and in a live print. */
static void test_stray_printed(void)
{
    static sc_song s, live;
    static save_job a;
    char pa[PRINT_PATH_MAX];
    uint32_t sum[SC_ENGINE_COUNT];
    print_page p;
    int soul = 0;
    while (strcmp(sc_style_id(soul), "soul"))
        ++soul;
    for (int e = 0; e < SC_ENGINE_COUNT; ++e) {
        const sound_pick bass = { SC_SEAT_BASS, (int8_t)soul, PICK_NONE,
                                  e == SC_ENGINE_FM ? (uint8_t)PICK_NONE : (uint8_t)e };
        band(&s, "soul", SC_ENGINE_FM);
        sound_pick_apply(&bass, &s.seats[SC_SEAT_BASS], SC_ENGINE_FM, soul, 0);
        sc_song_compile(&s);
        print_page_init(&p);
        p.to_file = 1;
        p.loops = 0;
        save_job_set(&a, &p, &s, 0, "soul", DIR_OUT);
        print_page_song(&s, 0, &live);
        for (int i = 0; i < SC_MAX_SEATS; ++i) {
            const int want = i == SC_SEAT_BASS ? e : SC_ENGINE_FM;
            CHECK(a.song.seats[i].patch.engine == want && live.seats[i].patch.engine == want);
        }
        CHECK(save_job_run(&a) == SAVE_OK);
        path_of(&a, pa, sizeof pa);
        sum[e] = sum_of(pa);
        remove(pa);
        for (int k = 0; k < e; ++k)
            CHECK(sum[k] != sum[e]);
    }
}

/* The way back to the start screen: silence within 5 ms however much rings, without a click, and the
 * next song starts as it does in an engine that has never played. Ten times over. */
#define HUSH_RATE  48000
#define HUSH_BLOCK 128
static void run(sc_engine *e, float *x, int blocks)
{
    for (int i = 0; i < blocks; ++i)
        sc_engine_render(e, x + 2 * HUSH_BLOCK * i, HUSH_BLOCK);
}

static void order(sc_engine *e, int type, const sc_song *song)
{
    sc_cmd c;
    memset(&c, 0, sizeof c);
    c.type = (uint8_t)type;
    if (song)
        c.u.song = song;
    CHECK(sc_engine_post(e, &c));
}

static void test_hush(void)
{
    enum { SOUND = 750, QUIET = 40, FIRST = 200 };
    static sc_song s[2];
    static float x[2 * HUSH_BLOCK * SOUND], first[2 * HUSH_BLOCK * FIRST];
    const sc_config cfg = { HUSH_RATE, HUSH_BLOCK };
    void *mem = malloc(sc_engine_size(&cfg));
    sc_engine *e = NULL;
    sc_stats st;
    sc_cmd c;
    for (int i = 0; i < 2; ++i) {
        band(&s[i], "soul", SC_ENGINE_FM);
        s[i].space = 100;
        s[i].tape = s[i].vinyl = 60;
        sc_song_compile(&s[i]);
    }
    if (mem)
        e = sc_engine_init(mem, sc_engine_size(&cfg), &cfg);
    CHECK(e != NULL);
    if (!e)
        return;
    for (int round = 0; round < 10; ++round) {
        order(e, SC_CMD_SONG, &s[round & 1]);
        order(e, SC_CMD_PLAY, NULL);
        run(e, x, SOUND);
        if (!round)
            memcpy(first, x, sizeof first);
        CHECK(!memcmp(first, x, sizeof first)); /* from its start, to the bit */
        float loud = 0.0f, step_max = 0.0f;
        for (int i = 2 * HUSH_BLOCK * (SOUND - 100); i < 2 * HUSH_BLOCK * SOUND; ++i) {
            const float d = x[i] > x[i - 2] ? x[i] - x[i - 2] : x[i - 2] - x[i];
            loud = x[i] > loud ? x[i] : loud;
            step_max = d > step_max ? d : step_max;
        }
        const float last[2] = { x[2 * HUSH_BLOCK * SOUND - 2], x[2 * HUSH_BLOCK * SOUND - 1] };
        CHECK(loud > 0.05f);
        order(e, SC_CMD_LIVE_RESET, NULL);
        if (round & 2) /* stopped, with the echo and the room still ringing */
            order(e, SC_CMD_STOP, NULL);
        hush_begin(&c);
        CHECK(sc_engine_post(e, &c));
        int blocks = 0;
        do {
            run(e, x + 2 * HUSH_BLOCK * blocks, 1);
            sc_engine_stats(e, &st);
        } while (!hush_done(&st) && ++blocks < QUIET);
        CHECK(blocks < QUIET && blocks <= 2); /* 5 ms are 240 frames */
        order(e, SC_CMD_STOP, NULL);
        run(e, x + 2 * HUSH_BLOCK * (blocks + 1), QUIET);
        const int end = 2 * 240, all = 2 * HUSH_BLOCK * (blocks + 1 + QUIET);
        for (int i = 0; i < all; ++i) {
            const float was = i < 2 ? last[i] : x[i - 2], d = x[i] > was ? x[i] - was : was - x[i];
            if (d > 1.25f * step_max || (i >= end + 2 && x[i] != 0.0f)) {
                CHECK(!"a click, or something still sounds");
                break;
            }
        }
        sc_engine_stats(e, &st);
        CHECK(!st.playing && st.print_phase == SC_PRINT_OFF && !st.voices_active && !st.prints_done);
        CHECK(st.song_serial == (uint32_t)round + 1u); /* every song was taken once, so the last but one is free */
    }
    free(mem);
}

/* SPACE, TONE and PUMP as the band page sets them are in the song a print gets, and the file is the one
 * sc_render makes when it is told the same amounts. */
static void test_effects_printed(const char *render)
{
    static sc_song s, live;
    static save_job a;
    char pa[PRINT_PATH_MAX], cmd[1024];
    uint32_t dry = 0;
    for (int k = 0; k < 4; ++k) {
        static const uint8_t picks[4][FX_COUNT] = {
            { FX_FOLLOW, FX_FOLLOW, FX_FOLLOW }, { 5, 2, 3 }, { 0, 6, FX_FOLLOW }, { FX_FOLLOW, FX_FOLLOW, 6 }
        };
        static const char *const option[FX_COUNT] = { "space", "song-tone", "pump" };
        print_page p;
        band(&s, "synthwave", SC_ENGINE_FM);
        fx_apply(picks[k], &s);
        sc_song_compile(&s);
        print_page_init(&p);
        p.to_file = 1;
        p.loops = 0;
        save_job_set(&a, &p, &s, 0, "synthwave", DIR_OUT);
        print_page_song(&s, 0, &live);
        CHECK(a.song.space == s.space && a.song.tone == s.tone && live.space == s.space && live.tone == s.tone);
        CHECK(a.song.pump == s.pump && live.pump == s.pump);
        for (int e = 0; e < FX_COUNT; ++e)
            CHECK((fx_value(&s, e) != 0) == (picks[k][e] != FX_FOLLOW));
        CHECK(save_job_run(&a) == SAVE_OK);
        path_of(&a, pa, sizeof pa);
        if (k == 0)
            dry = sum_of(pa);
        else
            CHECK(sum_of(pa) != dry);
        int n = snprintf(cmd, sizeof cmd, "\"%s\" --style synthwave --print loop --loops 1 --drums --engine fm -o %s/other.wav",
                         render, DIR_OUT);
        for (int e = 0; e < FX_COUNT; ++e)
            if (picks[k][e] != FX_FOLLOW)
                n += snprintf(cmd + n, sizeof cmd - (size_t)n, " --%s %.2f", option[e], fx_amount_of(picks[k][e]) / 100.0);
        CHECK(system(cmd) == 0);
        CHECK(same_file(pa, DIR_OUT "/other.wav"));
        remove(pa);
        remove(DIR_OUT "/other.wav");
    }
}

int main(int argc, char **argv)
{
    test_rows();
    test_summary();
    test_live();
    test_press();
    test_live_cut();
    test_hush();
    test_files();
    test_notes();
    test_many_hits();
    test_note_files(argc > 1 ? argv[1] : NULL);
    test_apart(argc > 1 ? argv[1] : NULL);
    test_tryout_mix();
    test_live_files();
    test_hand_files();
    test_stray_printed();
    test_written_chords(argc > 1 ? argv[1] : NULL);
    if (argc > 1) {
        test_long_path(argv[1]);
        test_same_as_render(argv[1]);
        test_shots_of_take(argv[1]);
        test_sounds_printed(argv[1]);
        test_effects_printed(argv[1]);
    }
    printf("test_print_page: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
