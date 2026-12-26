/* 6581-style engine: clap and hand percussion, for its own kit and the four of the bank. Part of
 * sc_sid.c; the fields are those of k_kit. A clap is noise through the resonant band, struck again as
 * sc_perc.c says; the cowbell is two pulses, one of them through the filter; the jingles are a ring
 * step, as in the cymbals. */

/* What a table entry is worth against the kit's snare; measured, see tests/test_perc.c. */
static const float k_perc_level[SC_PERC_KITS][SC_PERC_VOICES] = {
    { 2.38f, 0.560f, 0.577f, 0.610f, 0.644f, 1.28f, 0.860f, 0.490f },
    { 2.18f, 0.568f, 0.502f, 0.504f, 0.522f, 1.12f, 0.771f, 0.398f },
    { 1.96f, 0.703f, 0.430f, 0.528f, 0.562f, 1.31f, 0.853f, 0.448f },
    { 1.39f, 0.331f, 0.318f, 0.327f, 0.345f, 0.791f, 0.436f, 0.292f },
    { 1.95f, 0.551f, 0.493f, 0.488f, 0.530f, 0.934f, 0.649f, 0.421f }
};

#define P(voice) [SC_BAND_DV_##voice - SC_BAND_DV_COUNT]

static const sid_drum k_perc[SC_PERC_KITS][SC_PERC_VOICES] = {
    { /* own: three people, a small bell, skins with a little finger noise */
        P(CLAP) = { .noise = { { OSC_NOISE, 0.0f, 1500.0f } }, HISS(0.75f, 240.0f), FILTER(BAND, 0.3f, 7, 0.5f, 15.0f) },
        P(SHAKER) = { .noise = { { OSC_NOISE, 0.0f, 3000.0f } }, HISS(0.50f, 75.0f), FILTER(HIGH, 2.6f, 5, 0.0f, 8.0f) },
        P(COWBELL) = { .body = { { OSC_PULSE, 0.0f, 563.0f } }, BODY(0.24f, 330.0f, 0.0f, 5.0f),
            .noise = { { OSC_PULSE, 0.0f, 846.8f } }, HISS(0.50f, 297.0f), FILTER(BAND, 0.4f, 9, 0.6f, 20.0f) },
        P(CONGA_HI) = { .body = { { OSC_TRI, 0.0f, 262.0f } }, BODY(0.90f, 250.0f, 4.0f, 12.0f),
            .noise = { { OSC_NOISE, 0.0f, 1100.0f } }, HISS(0.35f, 24.0f), FILTER(LOW, 1.4f, 4, 0.0f, 8.0f) },
        P(CONGA_LOW) = { .body = { { OSC_TRI, 0.0f, 175.0f } }, BODY(0.90f, 320.0f, 4.0f, 12.0f),
            .noise = { { OSC_NOISE, 0.0f, 1100.0f } }, HISS(0.30f, 24.0f), FILTER(LOW, 1.4f, 4, 0.0f, 8.0f) },
        P(CONGA_SLAP) = { .body = { { OSC_TRI, 0.0f, 392.0f } }, BODY(0.50f, 75.0f, 6.0f, 8.0f),
            .noise = { { OSC_NOISE, 0.0f, 2000.0f } }, HISS(0.70f, 90.0f), FILTER(BAND, 1.1f, 8, 0.5f, 8.0f) },
        P(CLAVE) = { .body = { { OSC_TRI, 0.0f, 2400.0f } }, BODY(0.60f, 75.0f, 0.0f, 5.0f), FILTER(BAND, 1.0f, 4, 0.0f, 8.0f) },
        P(TAMBOURINE) = { .noise = { { OSC_NOISE, 6.0f, 3000.0f }, { OSC_RING, 0.0f, 6100.0f } }, HISS(0.60f, 240.0f),
            .lead_hz = 2777.0f, FILTER(HIGH, 2.8f, 5, 0.0f, 8.0f) } },
    { /* tight: the same people close to the wall, everything damped */
        P(CLAP) = { .noise = { { OSC_NOISE, 0.0f, 1800.0f } }, HISS(0.75f, 120.0f), FILTER(BAND, 0.5f, 7, 0.5f, 15.0f) },
        P(SHAKER) = { .noise = { { OSC_NOISE, 0.0f, 3000.0f } }, HISS(0.50f, 45.0f), FILTER(HIGH, 2.8f, 5, 0.0f, 8.0f) },
        P(COWBELL) = { .body = { { OSC_PULSE, 0.0f, 610.0f } }, BODY(0.24f, 150.0f, 0.0f, 5.0f),
            .noise = { { OSC_PULSE, 0.0f, 917.4f } }, HISS(0.50f, 135.0f), FILTER(BAND, 0.4f, 9, 0.6f, 20.0f) },
        P(CONGA_HI) = { .body = { { OSC_TRI, 0.0f, 294.0f } }, BODY(0.90f, 150.0f, 4.0f, 12.0f),
            .noise = { { OSC_NOISE, 0.0f, 1100.0f } }, HISS(0.35f, 24.0f), FILTER(LOW, 1.4f, 4, 0.0f, 8.0f) },
        P(CONGA_LOW) = { .body = { { OSC_TRI, 0.0f, 196.0f } }, BODY(0.90f, 190.0f, 4.0f, 12.0f),
            .noise = { { OSC_NOISE, 0.0f, 1100.0f } }, HISS(0.30f, 24.0f), FILTER(LOW, 1.4f, 4, 0.0f, 8.0f) },
        P(CONGA_SLAP) = { .body = { { OSC_TRI, 0.0f, 440.0f } }, BODY(0.50f, 48.0f, 6.0f, 8.0f),
            .noise = { { OSC_NOISE, 0.0f, 2000.0f } }, HISS(0.70f, 57.6f), FILTER(BAND, 1.1f, 8, 0.5f, 8.0f) },
        P(CLAVE) = { .body = { { OSC_TRI, 0.0f, 2650.0f } }, BODY(0.60f, 48.0f, 0.0f, 5.0f), FILTER(BAND, 1.0f, 4, 0.0f, 8.0f) },
        P(TAMBOURINE) = { .noise = { { OSC_NOISE, 6.0f, 3000.0f }, { OSC_RING, 0.0f, 6400.0f } }, HISS(0.60f, 120.0f),
            .lead_hz = 2900.0f, FILTER(HIGH, 2.8f, 5, 0.0f, 8.0f) } },
    { /* machine: even bursts and pure tones, no skin and no fingers */
        P(CLAP) = { .noise = { { OSC_NOISE, 0.0f, 1600.0f } }, HISS(0.75f, 360.0f), FILTER(BAND, 0.4f, 9, 0.5f, 15.0f) },
        P(SHAKER) = { .noise = { { OSC_NOISE, 0.0f, 3000.0f } }, HISS(0.50f, 50.0f), FILTER(HIGH, 3.0f, 5, 0.0f, 8.0f) },
        P(COWBELL) = { .body = { { OSC_PULSE, 0.0f, 540.0f } }, BODY(0.30f, 430.0f, 0.0f, 5.0f),
            .noise = { { OSC_PULSE, 0.0f, 812.2f } }, HISS(0.50f, 387.0f), FILTER(BAND, 0.5f, 9, 0.6f, 20.0f) },
        P(CONGA_HI) = { .body = { { OSC_TRI, 0.0f, 330.0f } }, BODY(0.90f, 220.0f, 0.8f, 12.0f),
            .noise = { { OSC_NOISE, 0.0f, 1100.0f } }, HISS(0.00f, 24.0f), FILTER(LOW, 1.4f, 4, 0.0f, 8.0f) },
        P(CONGA_LOW) = { .body = { { OSC_TRI, 0.0f, 208.0f } }, BODY(0.90f, 280.0f, 0.8f, 12.0f),
            .noise = { { OSC_NOISE, 0.0f, 1100.0f } }, HISS(0.00f, 24.0f), FILTER(LOW, 1.4f, 4, 0.0f, 8.0f) },
        P(CONGA_SLAP) = { .body = { { OSC_TRI, 0.0f, 415.0f } }, BODY(0.50f, 62.0f, 6.0f, 8.0f),
            .noise = { { OSC_NOISE, 0.0f, 2000.0f } }, HISS(0.40f, 74.4f), FILTER(BAND, 1.1f, 8, 0.5f, 8.0f) },
        P(CLAVE) = { .body = { { OSC_TRI, 0.0f, 2500.0f } }, BODY(0.60f, 55.0f, 0.0f, 5.0f), FILTER(BAND, 1.0f, 4, 0.0f, 8.0f) },
        P(TAMBOURINE) = { .noise = { { OSC_NOISE, 6.0f, 3000.0f }, { OSC_RING, 0.0f, 6800.0f } }, HISS(0.60f, 120.0f),
            .lead_hz = 3100.0f, FILTER(HIGH, 2.8f, 5, 0.0f, 8.0f) } },
    { /* brush: stand-ins; a brush laid down for the clap, everything else with the finger tips */
        P(CLAP) = { .noise = { { OSC_NOISE, 0.0f, 2300.0f } }, HISS(0.75f, 150.0f), FILTER(BAND, 1.1f, 3, 0.5f, 15.0f) },
        P(SHAKER) = { .noise = { { OSC_NOISE, 0.0f, 2300.0f } }, HISS(0.50f, 85.0f), FILTER(HIGH, 2.1f, 5, 0.0f, 8.0f) },
        P(COWBELL) = { .body = { { OSC_PULSE, 0.0f, 587.0f } }, BODY(0.30f, 120.0f, 0.0f, 5.0f),
            .noise = { { OSC_PULSE, 0.0f, 882.8f } }, HISS(0.50f, 108.0f), FILTER(BAND, 0.0f, 9, 0.6f, 20.0f) },
        P(CONGA_HI) = { .body = { { OSC_TRI, 0.0f, 247.0f } }, BODY(0.90f, 200.0f, 2.0f, 12.0f),
            .noise = { { OSC_NOISE, 0.0f, 1100.0f } }, HISS(0.10f, 24.0f), FILTER(LOW, 1.4f, 4, 0.0f, 8.0f) },
        P(CONGA_LOW) = { .body = { { OSC_TRI, 0.0f, 165.0f } }, BODY(0.90f, 260.0f, 2.0f, 12.0f),
            .noise = { { OSC_NOISE, 0.0f, 1100.0f } }, HISS(0.10f, 24.0f), FILTER(LOW, 1.4f, 4, 0.0f, 8.0f) },
        P(CONGA_SLAP) = { .body = { { OSC_TRI, 0.0f, 349.0f } }, BODY(0.50f, 62.0f, 6.0f, 8.0f),
            .noise = { { OSC_NOISE, 0.0f, 2000.0f } }, HISS(0.35f, 74.4f), FILTER(BAND, 0.8f, 8, 0.5f, 8.0f) },
        P(CLAVE) = { .body = { { OSC_TRI, 0.0f, 1980.0f } }, BODY(0.60f, 80.0f, 0.0f, 5.0f), FILTER(BAND, 1.0f, 4, 0.0f, 8.0f) },
        P(TAMBOURINE) = { .noise = { { OSC_NOISE, 6.0f, 3000.0f }, { OSC_RING, 0.0f, 5700.0f } }, HISS(0.60f, 210.0f),
            .lead_hz = 2500.0f, FILTER(HIGH, 2.8f, 5, 0.0f, 8.0f) } },
    { /* hand: the players in front, skins ring longer */
        P(CLAP) = { .noise = { { OSC_NOISE, 0.0f, 1300.0f } }, HISS(0.75f, 280.0f), FILTER(BAND, 0.2f, 7, 0.5f, 15.0f) },
        P(SHAKER) = { .noise = { { OSC_NOISE, 0.0f, 2600.0f } }, HISS(0.50f, 95.0f), FILTER(HIGH, 2.3f, 5, 0.0f, 8.0f) },
        P(COWBELL) = { .body = { { OSC_PULSE, 0.0f, 523.0f } }, BODY(0.24f, 370.0f, 0.0f, 5.0f),
            .noise = { { OSC_PULSE, 0.0f, 786.6f } }, HISS(0.50f, 333.0f), FILTER(BAND, 0.4f, 9, 0.6f, 20.0f) },
        P(CONGA_HI) = { .body = { { OSC_TRI, 0.0f, 247.0f } }, BODY(0.90f, 340.0f, 5.0f, 12.0f),
            .noise = { { OSC_NOISE, 0.0f, 1100.0f } }, HISS(0.45f, 24.0f), FILTER(LOW, 1.4f, 4, 0.0f, 8.0f) },
        P(CONGA_LOW) = { .body = { { OSC_TRI, 0.0f, 165.0f } }, BODY(0.90f, 430.0f, 5.0f, 12.0f),
            .noise = { { OSC_NOISE, 0.0f, 1100.0f } }, HISS(0.40f, 24.0f), FILTER(LOW, 1.4f, 4, 0.0f, 8.0f) },
        P(CONGA_SLAP) = { .body = { { OSC_TRI, 0.0f, 370.0f } }, BODY(0.50f, 105.0f, 6.0f, 8.0f),
            .noise = { { OSC_NOISE, 0.0f, 2000.0f } }, HISS(0.70f, 126.0f), FILTER(BAND, 1.0f, 8, 0.5f, 8.0f) },
        P(CLAVE) = { .body = { { OSC_TRI, 0.0f, 2100.0f } }, BODY(0.60f, 100.0f, 0.0f, 5.0f), FILTER(BAND, 1.0f, 4, 0.0f, 8.0f) },
        P(TAMBOURINE) = { .noise = { { OSC_NOISE, 6.0f, 3000.0f }, { OSC_RING, 0.0f, 5900.0f } }, HISS(0.60f, 300.0f),
            .lead_hz = 2650.0f, FILTER(HIGH, 2.8f, 5, 0.0f, 8.0f) } }
};
#undef P
