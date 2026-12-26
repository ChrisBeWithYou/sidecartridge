/* The species of each style, one row by its id. See flower_look.h. A style that is not here has the flower
 * of soul. */
#include "flower_look.h"

#include <string.h>

/* The rows change some of FLOWER_SOUL's values on purpose. */
#if defined(__clang__)
#pragma clang diagnostic ignored "-Winitializer-overrides"
#elif defined(__GNUC__)
#pragma GCC diagnostic ignored "-Woverride-init"
#endif

static const struct { const char *style; flower_look look; } rows[] = {
    /* a thistle of steel: narrow blades with needles, dark thorns behind, nothing moves but what is struck */
    { "metal", { FLOWER_SOUL,
        .outline = PETAL_BLADE, .tip = TIP_SPUR, .mark = MARK_SPINE, .length = 1.10f, .width = 0.60f, .rough = 0.2f,
        .added = ADDED_BEHIND, .empty = EMPTY_NONE, .sepals = 2, .centre = CENTRE_STAR, .centre_r = 24.0f,
        .note = NOTE_SNAP, .hold = 0.5f, .swell = 0.04f, .pulse = PULSE_BACKBEAT, .turn = 0.0f, .turn_how = TURN_TICK,
        .open = OPEN_ALL, .fold = FOLD_SHATTER, .fill = FILL_STRAIN, .rest = REST_STILL,
        .place = PLACE_VOID, .far = SIGHT_PEAKS, .far_n = 7, .near = SIGHT_PEAKS, .near_n = 4, .weather = WEATHER_SPARKS,
        .night = 0xFF121014u, .accent_a = 0xFF4A505Au, .accent_b = 0xFFE8501Eu } },
    /* a water lily: broad round petals over the water line, rocking late and wide */
    { "reggae", { FLOWER_SOUL,
        .outline = PETAL_ROUND, .length = 0.90f, .width = 1.25f, .arc = 200,
        .added = ADDED_INSIDE, .empty = EMPTY_TIPS, .sepals = 1, .centre_r = 26.0f,
        .note = NOTE_SWAY, .hold = 1.7f, .swell = 0.09f, .pulse = PULSE_HALF, .turn = 3.0f, .turn_how = TURN_ROCK,
        .open = OPEN_RISE, .fold = FOLD_SHUT, .fill = FILL_FLUTTER,
        .place = PLACE_WATER, .far = SIGHT_SUN, .far_n = 1, .night_lifted = 1,
        .night = 0xFF0A2A30u, .accent_a = 0xFF1F6E5Au, .accent_b = 0xFFE8A060u } },
    /* a hanging lily: long points and bone stamens under a hooked stem, in a hall of arches */
    { "classical", { FLOWER_SOUL,
        .outline = PETAL_LANCE, .length = 1.15f, .width = 0.80f, .arc = -170,
        .added = ADDED_STAMEN, .empty = EMPTY_NONE, .sepals = 1, .centre_r = 18.0f, .stem = STEM_STRAIGHT, .leaves = 2,
        .note = NOTE_BLOOM, .hold = 1.5f, .swell = 0.03f, .pulse = PULSE_BAR, .turn = 2.0f, .turn_how = TURN_ROCK,
        .open = OPEN_PAIRS, .rest = REST_NOD,
        .place = PLACE_HALL, .far = SIGHT_ARCHES, .far_n = 5,
        .night = 0xFF15141Fu, .accent_a = 0xFF5A5470u, .accent_b = 0xFF6E9A5Cu } },
    /* a mirrored dahlia: square petals with bars, a full circle of gold behind, never standing still */
    { "disco", { FLOWER_SOUL,
        .outline = PETAL_PADDLE, .mark = MARK_BANDS, .width = 0.90f,
        .empty = EMPTY_TIPS, .sepals = 1, .centre = CENTRE_RINGED, .centre_r = 24.0f,
        .note = NOTE_BLOOM, .hold = 0.8f, .swell = 0.12f, .turn = 12.0f, .turn_how = TURN_GLIDE,
        .open = OPEN_SPIN, .fill = FILL_WHIRL,
        .place = PLACE_HALL, .far = SIGHT_BEAMS, .far_n = 5, .near = SIGHT_TILES, .near_n = 16, .night_lifted = 1,
        .night = 0xFF180E28u, .accent_a = 0xFFC08A2Cu, .accent_b = 0xFFD860B0u } },
    /* a ragged ray daisy: every petal a pair of thin ribbons, on a bent stem in a field */
    { "bluegrass", { FLOWER_SOUL,
        .outline = PETAL_STRAP, .tip = TIP_SPLIT, .length = 1.05f, .width = 0.70f, .rough = 0.7f,
        .added = ADDED_STAMEN, .empty = EMPTY_NONE, .sepals = 1, .centre = CENTRE_CONE, .centre_r = 24.0f,
        .stem = STEM_BENT, .leaves = 1,
        .note = NOTE_SHIVER, .hold = 0.7f, .swell = 0.05f, .pulse = PULSE_OFFBEAT, .turn = 5.0f, .turn_how = TURN_ROCK,
        .fold = FOLD_FALL, .fill = FILL_SHED, .rest = REST_NOD,
        .place = PLACE_FIELD, .far = SIGHT_PEAKS, .far_n = 5, .near = SIGHT_POSTS, .near_n = 6,
        .night = 0xFF0F1F24u, .accent_a = 0xFF4E6E34u, .accent_b = 0xFF8C6A3Au } },
};

int flower_has_look(int style)
{
    return flower_look_of(style) != &flower_soul;
}

const flower_look *flower_look_of(int style)
{
    const char *id = style < 0 ? NULL : sc_style_id(style);
    for (size_t i = 0; id && i < sizeof rows / sizeof rows[0]; ++i)
        if (!strcmp(rows[i].style, id))
            return &rows[i].look;
    return &flower_soul;
}
