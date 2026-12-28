/* See picture_shape.h. */
#include "picture_shape.h"

#include <math.h>

int picture_ahead(const sc_song *song, const stage_position *pos, double ticks, picture_chord *out, int max)
{
    int n = 0;
    if (pos->chord < 0 || pos->loop <= 0.0 || max < 1)
        return 0;
    out[n].slot = pos->chord;
    out[n].from = -pos->since;
    out[n++].to = pos->to_next;
    while (n < max && out[n - 1].to < ticks) {
        stage_position at;
        stage_position_at(song, pos->at + out[n - 1].to + 1.0, &at); /* a tick into it */
        if (at.chord < 0 || at.to_next <= 0.0)
            break;
        out[n].slot = at.chord;
        out[n].from = out[n - 1].to;
        out[n].to = out[n].from + 1.0 + at.to_next;
        ++n;
    }
    return n;
}

float gate_radius(double left)
{
    return left <= 0.0 ? GATE_R : (float)((double)GATE_R / (1.0 + 5.0 * left));
}

void gate_corner(int i, int n, float r, float *x, float *y)
{
    const float a = 6.2831853f * (n < 3 ? 0.25f + 0.5f * (float)(i + 1) : (float)i / (float)n);
    *x = r * sinf(a);
    *y = -r * cosf(a);
}

float ledge_y(int pc, int key)
{
    return LEDGE_LOW - LEDGE_STEP * (float)(((pc - key) % 12 + 12) % 12);
}

float ledge_x(double ticks, float bpm)
{
    const double bar = bpm > LEDGE_FAST ? 0.75 * (double)LEDGE_BAR : (double)LEDGE_BAR;
    return LEDGE_NOW + 2.0f * (float)floor(0.5 * bar * ticks / (4.0 * SC_PPQ) + 0.5);
}
