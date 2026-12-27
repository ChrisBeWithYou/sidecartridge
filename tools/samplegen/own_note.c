/* One note of one of our own engines as raw 32-bit floats, straight from the voice: no character,
 * no effect, no mix. own.py makes samples for the sampler engine with it.
 *   sc_own_note ENGINE VOICE PITCH VELOCITY HOLD_FRAMES FRAMES OUT.f32       (48000 Hz) */
#include "sc_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc != 8) return 2;
    const sc_engine_api *api = sc_engine_api_get((uint8_t)atoi(argv[1]));
    const long hold = atol(argv[5]), frames = atol(argv[6]);
    if (!api || frames < 1 || frames > 960000) return 2;
    union { double d; void *p; uint8_t b[SC_VOICE_STATE_MAX]; } v;
    const float macros[SC_MACROS] = { 0.3f, 0.25f, 0.0f, 0.0f };
    float *x = calloc((size_t)frames, sizeof(float));
    if (!x) return 1;
    memset(&v, 0, sizeof v);
    api->voice_init(v.b, 48000u);
    api->note_on(v.b, (uint8_t)atoi(argv[2]), (uint8_t)atoi(argv[3]), (uint16_t)atoi(argv[4]), macros);
    int off = 0;
    for (long i = 0; i < frames; i += 32) {
        if (!off && i >= hold) { api->note_off(v.b); off = 1; }
        if (!api->render(v.b, x + i, (uint32_t)(frames - i < 32 ? frames - i : 32))) break;
    }
    FILE *f = fopen(argv[7], "wb");
    if (!f || fwrite(x, sizeof(float), (size_t)frames, f) != (size_t)frames) return 1;
    fclose(f);
    free(x);
    return 0;
}
