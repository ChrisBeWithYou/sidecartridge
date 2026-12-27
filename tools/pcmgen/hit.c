/* Prints one drum hit of an engine, a value a line, as whole numbers of 1 / 2^23: straight from the
 * voice, with no character, effect or mix behind it. gen_pcm.py makes samples of it.
 *
 *   sc_hit ENGINE KIT DRUM VELOCITY FRAMES     (48000 Hz; KIT: 0 the engine's own, or an id)
 *
 * With KIT 68 and up it plays the finished samples, for measuring. */
#include "sc_internal.h"
#include "band_tables.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A whole decimal number from 0 to `most` and nothing else, or -1 with a word about it. */
static long number(const char *name, const char *text, long most)
{
    char *end = NULL;
    errno = 0;
    const long n = strtol(text, &end, 10);
    if (text[0] < '0' || text[0] > '9' || *end != '\0' || errno != 0 || n > most) {
        fprintf(stderr, "sc_hit: %s is a whole number from 0 to %ld, not '%s'\n", name, most, text);
        return -1;
    }
    return n;
}

int main(int argc, char **argv)
{
    static const char *const names[5] = { "ENGINE", "KIT", "DRUM", "VELOCITY", "FRAMES" };
    static const long most[5] = { SC_ENGINE_COUNT - 1, SC_VOICE_KIT + SC_KIT_COUNT - 1, SC_BAND_DV_COUNT - 1,
                                  65535, 480000 };
    long arg[5];
    if (argc != 6) {
        fprintf(stderr, "usage: sc_hit ENGINE KIT DRUM VELOCITY FRAMES\n");
        return 2;
    }
    for (int i = 0; i < 5; ++i)
        if ((arg[i] = number(names[i], argv[i + 1], most[i])) < 0)
            return 2;
    const long kit = arg[1], frames = arg[4];
    if (kit != 0 && !SC_VOICE_IS_KIT(kit)) {
        fprintf(stderr, "sc_hit: KIT is 0 or a kit from %d up, not %ld\n", SC_VOICE_KIT, kit);
        return 2;
    }
    if (frames < 1) {
        fprintf(stderr, "sc_hit: FRAMES is at least 1\n");
        return 2;
    }
    const sc_engine_api *api = sc_engine_api_get((uint8_t)arg[0]);
    if (!api)
        return 2;
    union { double d; void *p; uint8_t b[SC_VOICE_STATE_MAX]; } v;
    const float macros[SC_MACROS] = { 0.3f, 0.25f, 0.0f, 0.0f };
    float *x = calloc((size_t)frames, sizeof(float));
    if (!x)
        return 1;
    memset(&v, 0, sizeof v);
    api->voice_init(v.b, 48000u);
    api->note_on(v.b, (uint8_t)(kit ? kit : SC_SEAT_DRUMS), (uint8_t)arg[2], (uint16_t)arg[3], macros);
    (void)api->render(v.b, x, (uint32_t)frames);
    for (long i = 0; i < frames; ++i)
        printf("%ld\n", (long)(x[i] * 8388608.0f));
    free(x);
    return 0;
}
