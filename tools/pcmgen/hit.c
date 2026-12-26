/* Prints one drum hit of an engine, a value a line, as whole numbers of 1 / 2^23: straight from the
 * voice, with no character, effect or mix behind it. gen_pcm.py makes samples of it.
 *
 *   sc_hit ENGINE KIT DRUM VELOCITY FRAMES     (48000 Hz; KIT: 0 the engine's own, or an id)
 *
 * With KIT 68 and up it plays the finished samples, for measuring. */
#include "sc_internal.h"
#include "band_tables.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc != 6) {
        fprintf(stderr, "usage: sc_hit ENGINE KIT DRUM VELOCITY FRAMES\n");
        return 2;
    }
    const sc_engine_api *api = sc_engine_api_get((uint8_t)atoi(argv[1]));
    const int kit = atoi(argv[2]);
    const long frames = atol(argv[5]);
    if (!api || frames < 1 || frames > 480000 || (kit != 0 && !SC_VOICE_IS_KIT(kit)))
        return 2;
    union { double d; void *p; uint8_t b[SC_VOICE_STATE_MAX]; } v;
    const float macros[SC_MACROS] = { 0.3f, 0.25f, 0.0f, 0.0f };
    float *x = calloc((size_t)frames, sizeof(float));
    if (!x)
        return 1;
    memset(&v, 0, sizeof v);
    api->voice_init(v.b, 48000u);
    api->note_on(v.b, (uint8_t)(kit ? kit : SC_SEAT_DRUMS), (uint8_t)atoi(argv[3]),
                 (uint16_t)atoi(argv[4]), macros);
    (void)api->render(v.b, x, (uint32_t)frames);
    for (long i = 0; i < frames; ++i)
        printf("%ld\n", (long)(x[i] * 8388608.0f));
    free(x);
    return 0;
}
