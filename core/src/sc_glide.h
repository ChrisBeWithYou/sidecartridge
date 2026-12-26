/* sidecartridge core: the glide of a note, for the engines (internal). See set_glide in sc_engine_api.h.
 *
 * A glide is a straight line in semitones that ends exactly on the note. The engines have a slide of their
 * own already, which falls to the note by a factor per tick; a glide takes its place, and the number that
 * is the factor there is the step per tick here, below zero to tell them apart. So it needs no state. */
#ifndef SC_GLIDE_H
#define SC_GLIDE_H

/* What to keep as the factor. `ticks`: how many the glide lasts, at least one is used. */
static inline float sc__glide_rate(float semis, float ticks)
{
    return (semis < 0.0f ? semis : -semis) / (ticks < 1.0f ? 1.0f : ticks);
}

/* The slide one tick on. */
static inline float sc__glide_next(float slide, float rate)
{
    const float left = (slide < 0.0f ? -slide : slide) + rate;
    if (left <= -0.5f * rate)
        return 0.0f;
    return slide < 0.0f ? -left : left;
}

#endif /* SC_GLIDE_H */
