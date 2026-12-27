/* The volume of the sound output: answers of the sound server as they really look, the readout's time and
 * words, its bar, the Print page's note, and a script's lines. */
#include "font.h"
#include "stage_model.h" /* where the form stands */
#include "volume.h"

#include <stdio.h>
#include <string.h>

static int failures, checks;
#define CHECK(c) \
    do { \
        ++checks; \
        if (!(c)) { \
            ++failures; \
            printf("%s:%d: %s\n", __FILE__, __LINE__, #c); \
        } \
    } while (0)

static int is(const char *answer, int low, int high, int muted)
{
    volume_level v;
    return volume_read(answer, &v) && v.known && v.low == low && v.high == high && v.muted == muted;
}

static int nothing(const char *answer)
{
    volume_level v;
    return !volume_read(answer, &v) && !v.known && !v.high && !v.muted;
}

static void test_read(void)
{
    CHECK(is("alsa_output.card0.stereo-fallback\n"
             "Volume: front-left: 40632 /  62% / -12.46 dB,   front-right: 40632 /  62% / -12.46 dB\n"
             "        balance 0.00\n"
             "Mute: no\n", 62, 62, 0));
    CHECK(is("out\nVolume: front-left: 26214 /  40% / -23.88 dB,   front-right: 65536 / 100% / 0.00 dB\n"
             "        balance 0.60\nMute: no\n", 40, 100, 0));
    CHECK(is("out\nVolume: front-left: 85197 / 130% / 6.84 dB,   front-right: 85197 / 130% / 6.84 dB\n"
             "        balance 0.00\nMute: no\n", 130, 130, 0));
    CHECK(is("out\nVolume: mono: 65536 / 100% / 0.00 dB\n        balance 0.00\nMute: yes\n", 100, 100, 1));
    CHECK(is("out\nVolume: front-left: 0 /   0% / -inf dB,   front-right: 0 /   0% / -inf dB\n"
             "        balance 0.00\nMute: no\n", 0, 0, 0));
    /* without the last question's answer, or its last line break */
    CHECK(is("out\nVolume: mono: 65536 / 100% / 0.00 dB\n        balance 0.00\n", 100, 100, 0));
    CHECK(is("out\nVolume: mono: 6554 / 10% / -60.00 dB\nMute: yes", 10, 10, 1));
    /* a decimal comma, a space before the sign, and one that does not break */
    CHECK(is("out\nVolume: avant-gauche: 40632 / 62 % / -12,46 dB,   avant-droit: 40632 / 62 % / -12,46 dB\n"
             "        balance 0,00\n", 62, 62, 0));
    CHECK(is("out\nVolume: mono: 65470 / 99,9\xC2\xA0% / -0,01 dB\n        balance 0,00\n", 99, 99, 0));
    /* a percent sign in the output's name is no volume, and digits in it neither */
    CHECK(is("out.50%.usb\nVolume: mono: 6554 / 10% / -60.00 dB\n", 10, 10, 0));
    CHECK(nothing(NULL));
    CHECK(nothing(""));
    CHECK(nothing("\n"));
    CHECK(nothing("out.50%.usb"));
    CHECK(nothing("out\nConnection failure: Connection refused\n"));
    CHECK(nothing("out\nVolume: % / dB\nMute: yes\n"));
    CHECK(is("out\nVolume: mono: 1 / 99999999999999% / 0.00 dB\n", 999, 999, 0));
}

static void test_news(void)
{
    CHECK(volume_news("Event 'change' on sink #45"));
    CHECK(volume_news("Event 'remove' on sink #45"));
    CHECK(volume_news("Event 'change' on server #-1"));
    CHECK(!volume_news("Event 'change' on sink-input #45"));
    CHECK(!volume_news("Event 'new' on client #71"));
    CHECK(!volume_news("Event 'change' on source #46"));
    CHECK(!volume_news(""));
}

static volume_level level(int low, int high, int muted)
{
    const volume_level v = { 1, low, high, muted };
    return v;
}

static void test_readout(void)
{
    volume_readout r;
    volume_level v = level(50, 50, 0);
    const volume_level silent = { 0, 0, 0, 0 };
    volume_init(&r);
    CHECK(!volume_shows(&r, 0.0));
    CHECK(!volume_heard(&r, &silent, 0, 10.0));
    CHECK(!volume_heard(&r, &v, 1, 20.0) && !volume_shows(&r, 20.0)); /* how it was */
    CHECK(!volume_heard(&r, &v, 1, 30.0));
    v = level(55, 55, 0);
    CHECK(volume_heard(&r, &v, 1, 1000.0) && volume_shows(&r, 1000.0));
    v = level(60, 60, 0);
    CHECK(volume_heard(&r, &v, 1, 2000.0)); /* held on: counted from the last change */
    CHECK(!volume_heard(&r, &v, 1, 2400.0));
    CHECK(volume_shows(&r, 1999.0 + VOLUME_SHOW_MS));
    CHECK(!volume_shows(&r, 2000.0 + VOLUME_SHOW_MS));
    v = level(60, 60, 1);
    CHECK(volume_heard(&r, &v, 1, 5000.0));
    v = level(60, 60, 0);
    CHECK(volume_heard(&r, &v, 1, 6000.0));
    CHECK(volume_heard(&r, &v, 2, 9000.0) && volume_shows(&r, 9000.0)); /* another output, as loud: once */
    CHECK(!volume_heard(&r, &v, 2, 9100.0) && !volume_shows(&r, 9000.0 + VOLUME_SHOW_MS));
    /* the sound server goes and comes back */
    CHECK(!volume_heard(&r, &silent, 2, 12000.0) && !r.now.known && !volume_shows(&r, 12000.0));
    CHECK(!volume_heard(&r, &v, 2, 13000.0) && r.now.known);
}

static int says(volume_level v, const char *word, const char *value)
{
    char w[16], n[16];
    volume_words(&v, w, n);
    return !strcmp(w, word) && !strcmp(n, value) && strlen(w) <= VOLUME_WORD_MOST;
}

/* The meter at every cell size, with the words and numbers it has to hold. */
static void test_meter(void)
{
    static const int cells[] = { 16, 24, 32 };
    static const char *const words[] = { "VOLUME", "MAXIMUM", "BOOSTED", "MUTED" };
    for (int i = 0; i < 3; ++i) {
        const int c = cells[i];
        volume_meter m, off;
        volume_meter_place(&m, c, 0, 0);
        volume_meter_place(&off, c, 11, 5);
        CHECK(off.x == m.x + 11 && off.y == m.y + 5 && off.bar_x == m.bar_x + 11 && off.word_y == m.word_y + 5);
        CHECK(m.w == 3 * c && m.h == 11 * c / 2);
        CHECK(m.bar_x > m.x && m.bar_y > m.y && m.bar_y + m.bar_h < m.y + m.h);
        CHECK(m.number_cy + font_faces[m.number_face].cap / 2 < m.bar_y);
        CHECK(m.number_cy - font_faces[m.number_face].cap / 2 > m.y);
        CHECK(font_measure(m.number_face, "999") + font_measure(m.sign_face, "%") <= m.w);
        CHECK(font_faces[m.word_face].cap < m.pitch && VOLUME_WORD_MOST * m.pitch <= m.word_h);
        for (int k = 0; k < 4; ++k)
            for (const char *s = words[k]; *s; ++s) {
                const int wide = font_measure_n(m.word_face, s, 1);
                CHECK(m.word_cx - wide / 2 > m.bar_x + m.bar_w && m.word_cx + (wide + 1) / 2 <= m.x + m.w);
            }
    }
    /* 640x480: under the tempo, the form and the line under that, over the melody strip (232),
     * left of the cartridge (64), and clear of the frame round a live print (10) */
    volume_meter m;
    volume_meter_place(&m, 16, 0, 0);
    CHECK(m.x >= 10 && m.x + m.w <= 64 && m.y >= STAGE_FORM_Y + STAGE_FORM_H - 1 + font_faces[FONT_UI_S].baseline && m.y + m.h <= 232);
    const volume_meter was = m;
    volume_meter_to(&m, 40);
    CHECK(m.y == 40 && m.x == was.x && m.bar_y - m.y == was.bar_y - was.y && m.word_y - m.y == was.word_y - was.y &&
          m.number_cy - m.y == was.number_cy - was.y);
}

static int note(volume_level v, const char *want)
{
    char s[40];
    const char *got = volume_print_note(&v, s, sizeof s);
    if (!got || strcmp(got, want))
        printf("note: %s\n", got ? got : "(none)");
    return got && !strcmp(got, want) && font_measure(FONT_UI_M, got) <= 320; /* beside LIVE */
}

static void test_words(void)
{
    CHECK(says(level(62, 62, 0), "VOLUME", "62"));
    CHECK(says(level(99, 99, 0), "VOLUME", "99"));
    CHECK(says(level(100, 100, 0), "MAXIMUM", "100"));
    CHECK(says(level(40, 100, 0), "VOLUME", "100")); /* one side is not */
    CHECK(says(level(130, 130, 0), "BOOSTED", "130"));
    CHECK(says(level(100, 100, 1), "MUTED", ""));
    CHECK(note(level(62, 62, 0), "volume 62%: louder at 100%"));
    CHECK(note(level(100, 100, 0), "out loud, volume 100%"));
    CHECK(note(level(130, 130, 0), "out loud, volume 130%"));
    CHECK(note(level(40, 100, 0), "one side only at 40% volume"));
    CHECK(note(level(62, 62, 1), "muted: turn the volume up"));
    CHECK(note(level(0, 0, 0), "silent: turn the volume up"));
    const volume_level silent = { 0, 0, 0, 0 };
    char s[40];
    CHECK(volume_print_note(&silent, s, sizeof s) == NULL);
}

static void test_bar(void)
{
    volume_level v = level(0, 0, 0);
    int was = 0;
    CHECK(volume_bar(&v, 192) == 0);
    for (int i = 1; i < 100; ++i) {
        v = level(i, i, 0);
        const int n = volume_bar(&v, 192);
        CHECK(n >= 1 && n >= was && n < 192);
        was = n;
    }
    v = level(100, 100, 0);
    CHECK(volume_bar(&v, 192) == 192 && volume_full(&v));
    v = level(130, 130, 0);
    CHECK(volume_bar(&v, 192) == 192 && volume_full(&v));
    v = level(100, 100, 1);
    CHECK(volume_bar(&v, 192) == 0 && !volume_full(&v));
    v = level(40, 100, 0);
    CHECK(!volume_full(&v));
}

static void test_script(void)
{
    volume_level v = { 0, 0, 0, 0 };
    int output = 0;
    CHECK(volume_script("volume 62", &v, &output) && v.known && v.low == 62 && v.high == 62 && output == 0);
    CHECK(volume_script("volume muted", &v, &output) && v.muted && v.high == 62);
    CHECK(volume_script("volume unmuted", &v, &output) && !v.muted && v.high == 62);
    CHECK(volume_script("volume 90 40", &v, &output) && v.low == 40 && v.high == 90);
    CHECK(volume_script("volume output 40", &v, &output) && v.high == 40 && output == 1);
    CHECK(!volume_script("volume", &v, &output));
    CHECK(!volume_script("volume loud", &v, &output));
    CHECK(!volume_script("volume -3", &v, &output));
    CHECK(!volume_script("Up", &v, &output));
    CHECK(v.high == 40 && output == 1);
}

int main(void)
{
    test_read();
    test_news();
    test_readout();
    test_words();
    test_bar();
    test_meter();
    test_script();
    printf("test_volume: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
