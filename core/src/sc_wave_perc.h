/* Wavetable engine: clap and hand percussion, for its own kit and the four of the bank. Part of
 * sc_wave.c; the fields are those of k_kit. Claps and shakers are noise through the filter, struck again
 * as sc_perc.c says, congas and claves the sine beside the filter, the cowbell two of the squares the
 * cymbals are made of. */
#define BELLS(lvl)   .osc = { { ROW_CLASSIC, 2, lvl, 0.0f, 2.0f, 2.0f, 2.0f }, \
                              { 0, 0, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } }

/* What a table entry is worth against the kit's snare; measured, see tests/test_perc.c. */
static const float k_perc_level[SC_PERC_KITS][SC_PERC_VOICES] = {
    { 4.09f, 0.457f, 2.00f, 0.472f, 0.504f, 1.15f, 0.828f, 0.665f },
    { 4.05f, 0.463f, 1.91f, 0.410f, 0.425f, 1.04f, 0.778f, 0.598f },
    { 3.21f, 0.587f, 1.69f, 0.440f, 0.460f, 1.15f, 0.884f, 1.20f },
    { 2.12f, 0.235f, 1.25f, 0.285f, 0.297f, 0.731f, 0.449f, 0.679f },
    { 3.29f, 0.347f, 1.65f, 0.371f, 0.397f, 0.826f, 0.595f, 0.556f }
};

#define P(voice) [SC_BAND_DV_##voice - SC_BAND_DV_COUNT]

static const wave_patch k_perc[SC_PERC_KITS][SC_PERC_VOICES] = {
    { /* own: three people, a small bell, skins with a little finger noise */
        P(CLAP) = { HISS(0.95f, 22.0f, FILT_BAND, 0.3f, 0.7f), .sustain = 0.25f, .fade_s = 0.060f },
        P(SHAKER) = { HISS(0.60f, 12.0f, FILT_HIGH, 2.6f, 1.0f) },
        P(COWBELL) = { BELLS(1.40f), .hz = 587.0f, HISS(0.00f, 45.0f, FILT_BAND, 0.9f, 0.8f),
            .sustain = 0.45f, .fade_s = 0.076f },
        P(CONGA_HI) = { BODY(262.0f, 1.00f, 48.0f, 3.0f, 11.0f), HISS(0.40f, 5.0f, FILT_LOW, 1.8f, 1.0f) },
        P(CONGA_LOW) = { BODY(175.0f, 1.00f, 62.0f, 3.0f, 11.0f), HISS(0.35f, 5.0f, FILT_LOW, 1.8f, 1.0f) },
        P(CONGA_SLAP) = { BODY(392.0f, 0.55f, 14.0f, 6.0f, 7.0f), HISS(0.90f, 14.0f, FILT_BAND, 1.3f, 0.6f) },
        P(CLAVE) = { BODY(2400.0f, 0.60f, 13.0f, 0.0f, 1.0f), HISS(0.10f, 3.0f, FILT_BAND, 1.6f, 0.6f) },
        P(TAMBOURINE) = { METAL(1.20f), .hz = 2350.0f, HISS(0.35f, 30.0f, FILT_HIGH, 2.9f, 0.9f),
            .sustain = 0.30f, .fade_s = 0.090f } },
    { /* tight: the same people close to the wall, everything damped */
        P(CLAP) = { HISS(0.95f, 13.0f, FILT_BAND, 0.6f, 0.7f), .sustain = 0.15f, .fade_s = 0.030f },
        P(SHAKER) = { HISS(0.60f, 7.0f, FILT_HIGH, 2.8f, 1.0f) },
        P(COWBELL) = { BELLS(1.40f), .hz = 640.0f, HISS(0.00f, 20.0f, FILT_BAND, 0.9f, 0.8f),
            .sustain = 0.45f, .fade_s = 0.034f },
        P(CONGA_HI) = { BODY(294.0f, 1.00f, 28.0f, 3.0f, 11.0f), HISS(0.40f, 5.0f, FILT_LOW, 1.8f, 1.0f) },
        P(CONGA_LOW) = { BODY(196.0f, 1.00f, 36.0f, 3.0f, 11.0f), HISS(0.35f, 5.0f, FILT_LOW, 1.8f, 1.0f) },
        P(CONGA_SLAP) = { BODY(440.0f, 0.55f, 9.0f, 6.0f, 7.0f), HISS(0.90f, 9.0f, FILT_BAND, 1.3f, 0.6f) },
        P(CLAVE) = { BODY(2650.0f, 0.60f, 8.0f, 0.0f, 1.0f), HISS(0.10f, 3.0f, FILT_BAND, 1.6f, 0.6f) },
        P(TAMBOURINE) = { METAL(1.20f), .hz = 2500.0f, HISS(0.35f, 16.0f, FILT_HIGH, 2.9f, 0.9f),
            .sustain = 0.30f, .fade_s = 0.048f } },
    { /* machine: even bursts and pure tones, no skin and no fingers */
        P(CLAP) = { HISS(0.95f, 20.0f, FILT_BAND, 0.5f, 0.7f), .sustain = 0.40f, .fade_s = 0.064f },
        P(SHAKER) = { HISS(0.60f, 8.0f, FILT_HIGH, 3.0f, 1.0f) },
        P(COWBELL) = { BELLS(1.40f), .hz = 560.0f, HISS(0.00f, 60.0f, FILT_BAND, 0.9f, 0.8f),
            .sustain = 0.45f, .fade_s = 0.101f },
        P(CONGA_HI) = { BODY(330.0f, 1.00f, 42.0f, 0.8f, 11.0f), HISS(0.00f, 5.0f, FILT_LOW, 1.8f, 1.0f) },
        P(CONGA_LOW) = { BODY(208.0f, 1.00f, 54.0f, 0.8f, 11.0f), HISS(0.00f, 5.0f, FILT_LOW, 1.8f, 1.0f) },
        P(CONGA_SLAP) = { BODY(415.0f, 0.55f, 12.0f, 6.0f, 7.0f), HISS(0.50f, 12.0f, FILT_BAND, 1.3f, 0.6f) },
        P(CLAVE) = { BODY(2500.0f, 0.60f, 9.0f, 0.0f, 1.0f), HISS(0.10f, 3.0f, FILT_BAND, 1.6f, 0.6f) },
        P(TAMBOURINE) = { METAL(1.20f), .hz = 2700.0f, HISS(0.10f, 18.0f, FILT_HIGH, 2.9f, 0.9f),
            .sustain = 0.30f, .fade_s = 0.054f } },
    { /* brush: stand-ins; a brush laid down for the clap, everything else with the finger tips */
        P(CLAP) = { HISS(0.95f, 26.0f, FILT_BAND, 1.2f, 0.7f), .sustain = 0.10f, .fade_s = 0.050f },
        P(SHAKER) = { HISS(0.60f, 15.0f, FILT_HIGH, 2.0f, 1.0f) },
        P(COWBELL) = { BELLS(1.40f), .hz = 587.0f, HISS(0.00f, 18.0f, FILT_BAND, 0.3f, 0.8f),
            .sustain = 0.45f, .fade_s = 0.030f },
        P(CONGA_HI) = { BODY(247.0f, 1.00f, 38.0f, 2.0f, 11.0f), HISS(0.10f, 5.0f, FILT_LOW, 1.8f, 1.0f) },
        P(CONGA_LOW) = { BODY(165.0f, 1.00f, 50.0f, 2.0f, 11.0f), HISS(0.10f, 5.0f, FILT_LOW, 1.8f, 1.0f) },
        P(CONGA_SLAP) = { BODY(349.0f, 0.55f, 12.0f, 6.0f, 7.0f), HISS(0.40f, 12.0f, FILT_BAND, 0.9f, 0.6f) },
        P(CLAVE) = { BODY(1980.0f, 0.60f, 14.0f, 0.0f, 1.0f), HISS(0.10f, 3.0f, FILT_BAND, 1.6f, 0.6f) },
        P(TAMBOURINE) = { METAL(1.20f), .hz = 2100.0f, HISS(0.15f, 28.0f, FILT_HIGH, 2.9f, 0.9f),
            .sustain = 0.30f, .fade_s = 0.084f } },
    { /* hand: the players in front, skins ring longer */
        P(CLAP) = { HISS(0.95f, 25.0f, FILT_BAND, 0.2f, 0.7f), .sustain = 0.30f, .fade_s = 0.070f },
        P(SHAKER) = { HISS(0.60f, 16.0f, FILT_HIGH, 2.3f, 1.0f) },
        P(COWBELL) = { BELLS(1.40f), .hz = 540.0f, HISS(0.00f, 50.0f, FILT_BAND, 0.8f, 0.8f),
            .sustain = 0.45f, .fade_s = 0.084f },
        P(CONGA_HI) = { BODY(247.0f, 1.00f, 66.0f, 4.0f, 11.0f), HISS(0.50f, 5.0f, FILT_LOW, 1.8f, 1.0f) },
        P(CONGA_LOW) = { BODY(165.0f, 1.00f, 84.0f, 4.0f, 11.0f), HISS(0.45f, 5.0f, FILT_LOW, 1.8f, 1.0f) },
        P(CONGA_SLAP) = { BODY(370.0f, 0.55f, 20.0f, 6.0f, 7.0f), HISS(0.90f, 20.0f, FILT_BAND, 1.1f, 0.6f) },
        P(CLAVE) = { BODY(2100.0f, 0.60f, 18.0f, 0.0f, 1.0f), HISS(0.10f, 3.0f, FILT_BAND, 1.6f, 0.6f) },
        P(TAMBOURINE) = { METAL(1.20f), .hz = 2200.0f, HISS(0.35f, 38.0f, FILT_HIGH, 2.9f, 0.9f),
            .sustain = 0.30f, .fade_s = 0.114f } }
};
#undef P
