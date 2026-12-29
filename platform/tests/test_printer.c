/* The worker that saves a live print, and what the Print page is told of it: a result belongs to the
 * last print and is there only once its worker is done. */
#include "printer.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define rmdir _rmdir
#else
#include <unistd.h>
#endif

#define DIR_OUT "test_printer_files"

static int checks, failures;

#define CHECK(c)                                                                  \
    do {                                                                          \
        ++checks;                                                                 \
        if (!(c)) {                                                               \
            ++failures;                                                           \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);          \
        }                                                                         \
    } while (0)

int main(void)
{
    static const sc_played k[] = { { 0, SC_CMD_NOTE_ON, SC_SEAT_LEAD, 72, 0, 0, 50000, { 0 }, 0 },
                                   { 9000, SC_CMD_NOTE_OFF, SC_SEAT_LEAD, 72, 0, 0, 0, { 0 }, 0 } };
    static sc_song s;
    static printer w;
    print_page p;
    print_job job;
    char path[PRINT_PATH_MAX];

    sc_song_demo(&s);
    sc_seat_default(&s.seats[SC_SEAT_LEAD], SC_SEAT_LEAD);
    s.seats[SC_SEAT_LEAD].print = 0; /* the melody's player, as the app adds him */
    sc_song_compile(&s);
    print_page_init(&p);
    print_page_job(&p, &s, 0, NULL, &job);

    /* somebody played: saved, and said once the worker has been waited for */
    memcpy(w.job.played, k, sizeof k);
    CHECK(printer_start_live(&w, &job, &s, 48000u, 2, NULL, DIR_OUT) == 1);
    CHECK(w.running && !w.has_result);
    int polls = 0;
    while (!printer_poll(&w) && ++polls < 60000) {
        CHECK(w.running && !w.has_result);
        SDL_Delay(1);
    }
    CHECK(!w.running && w.has_result && w.job.result == SAVE_OK);
    CHECK(w.job.live && w.job.name[0] && w.job.line[0]);
    snprintf(path, sizeof path, "%s/%s", w.job.dir, w.job.name);
    CHECK(remove(path) == 0);
    snprintf(path, sizeof path, "%s/%s", w.job.dir, w.job.line);
    CHECK(remove(path) == 0);

    /* the next one, and nobody played: no worker, and the last one's result is not shown again */
    CHECK(printer_start_live(&w, &job, &s, 48000u, 0, NULL, DIR_OUT) == 0);
    CHECK(!w.running && !w.has_result && !printer_poll(&w));

    (void)remove(DIR_OUT "/" PRINT_NOTES);
    (void)rmdir(DIR_OUT);
    printf("test_printer: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
