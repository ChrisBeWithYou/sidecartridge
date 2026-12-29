/* See cycle_shape.h. */
#include "cycle_shape.h"

#include <math.h>

static int around(int i, int n)
{
    const int r = i % n;
    return r < 0 ? r + n : r;
}

int cycle_plasma(int cx, int cy, int across)
{
    const float x = (float)cx / (float)(across > 0 ? across : 1), y = (float)cy / (float)(across > 0 ? across : 1);
    const float dx = x - 0.62f, dy = y - 0.05f;
    const float v = sinf(7.0f * x + 1.0f) + sinf(9.0f * y + 4.0f * x) + sinf(13.0f * sqrtf(dx * dx + 1.6f * dy * dy));
    return around((int)floorf((v + 3.0f) * (1.0f / 6.0f) * 2.0f * (float)CYCLE_COLOURS), CYCLE_COLOURS);
}

float cycle_tone(int i, int on, int colours)
{
    const int k = around(i - on, colours), top = colours / 2;
    return (float)(k <= top ? k : colours - k) / (float)(top > 0 ? top : 1);
}

void cycle_inset(const float *pts, int n, float cx, float cy, int b, float *out)
{
    const float u = 1.0f - (float)b / (float)CYCLE_BANDS;
    for (int i = 0; i < n; ++i) {
        out[2 * i] = cx + (pts[2 * i] - cx) * u;
        out[2 * i + 1] = cy + (pts[2 * i + 1] - cy) * u;
    }
}

float cycle_row(int k, int rows)
{
    const float u = rows > 0 ? (float)k / (float)rows : 0.0f;
    return u <= 0.0f ? 0.0f : u >= 1.0f ? 1.0f : u * (0.25f + 0.75f * u);
}
