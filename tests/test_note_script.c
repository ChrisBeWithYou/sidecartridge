/* The files of played notes for sc_render --notes: comments, chords with a sharp, long lines, times. */
#include "test_util.h"
#include "note_script.h"

static note_script n;
static char why[160];

static bool reads(const char *text)
{
    FILE *f = tmpfile();
    if (!f) exit(2);
    fputs(text, f);
    rewind(f);
    why[0] = 0;
    const bool ok = note_script_read(&n, f, why);
    fclose(f);
    return ok;
}

int main(void)
{
    char text[1200], tail[600];
    CHECK(reads("# a tune\n\n  # more\n100 90 3C 64 # on\n200 80 3C 00\t#\r\n300 90 40 64") && n.count == 3);
    CHECK(n.cmd[0].type == SC_CMD_NOTE_ON && n.cmd[1].type == SC_CMD_NOTE_OFF && n.ms[2] == 300.0);
    CHECK(reads("0 hold 5 seventh=b7\n10 release\n") && n.count == 2 && n.cmd[0].type == SC_CMD_HOLD_CHORD);
    CHECK_MSG(reads("0 hold #4 triad=maj\n") && n.count == 1, "%s", why);
    CHECK_MSG(reads("0 hold 1 tensions=#11 # bright\n") && n.count == 1, "%s", why);
    CHECK(!reads("0 hold 5 seventh=dom7\n"));

    /* a comment longer than the buffer is no second event, and a line that long is not cut in two */
    memset(tail, '7', sizeof tail - 1);
    tail[sizeof tail - 1] = 0;
    snprintf(text, sizeof text, "0 90 3C 64 # 5 90 3E 64 %s\n9 80 3C 00\n", tail);
    CHECK_MSG(reads(text) && n.count == 2 && n.ms[1] == 9.0, "%s", why);
    snprintf(text, sizeof text, "1 90 3C 64\n2 90 3C %s\n", tail);
    CHECK(!reads(text) && !strncmp(why, "line 2:", 7));

    static const char *const bad[] = { "nan 90 3C 64\n", "inf 90 3C 64\n", "-inf 90 3C 64\n", "1e100 90 3C 64\n",
                                       "5 90 3C 64\n4 80 3C 00\n", "x\n" };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i)
        CHECK_MSG(!reads(bad[i]) && why[0], "%s", bad[i]);
    return test_finish("test_note_script");
}
