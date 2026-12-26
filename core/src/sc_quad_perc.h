/* 4-bit wave engine: clap and hand percussion, for its own kit and the four of the bank. Part of
 * sc_quad.c; the fields are those of k_kit. There is no filter, so a clap is a clock of the noise register
 * and the strokes of sc_perc.c. The chip has one tone and one noise for a hit: the cowbell is a pulse
 * with the short register, which has a pitch of its own, on top. */

/* What a table entry is worth against the kit's snare; measured, see tests/test_perc.c. */
static const float k_perc_level[SC_PERC_KITS][SC_PERC_VOICES] = {
    { 1.35f, 0.888f, 0.850f, 0.573f, 0.635f, 1.16f, 0.895f, 1.00f },
    { 1.70f, 1.17f, 1.01f, 0.680f, 0.729f, 1.41f, 1.08f, 1.19f },
    { 0.999f, 0.808f, 0.526f, 0.466f, 0.501f, 1.16f, 0.782f, 0.890f },
    { 1.00f, 0.301f, 0.433f, 0.292f, 0.314f, 0.743f, 0.439f, 0.503f },
    { 1.22f, 0.588f, 0.833f, 0.551f, 0.613f, 0.969f, 0.799f, 0.947f }
};

#define P(voice) [SC_BAND_DV_##voice - SC_BAND_DV_COUNT]

static const quad_drum k_perc[SC_PERC_KITS][SC_PERC_VOICES] = {
    { /* own: three people, a small bell, skins with a little finger noise */
        P(CLAP) = { HISS(43691.0f, LONG, 0.36f, 180.0f, 0, 3), THEN(32768.0f, LONG, 25.0f) },
        P(SHAKER) = { HISS(262144.0f, LONG, 0.34f, 45.0f, 0, 2) },
        P(COWBELL) = { BLIP(D25, 563.0f, 0.0f, 5.0f, 0.24f, 210.0f, 1),
            HISS(131072.0f, SHORT, 0.14f, 126.0f, 0, 2) },
        P(CONGA_HI) = { THUD(SINE, 262.0f, 4.0f, 12.0f, 0.46f, 190.0f, 2),
            HISS(13107.0f, LONG, 0.14f, 12.0f, 0, 1) },
        P(CONGA_LOW) = { THUD(SINE, 175.0f, 4.0f, 12.0f, 0.46f, 240.0f, 2),
            HISS(13107.0f, LONG, 0.12f, 12.0f, 0, 1) },
        P(CONGA_SLAP) = { THUD(SINE, 392.0f, 6.0f, 8.0f, 0.24f, 55.0f, 0),
            HISS(32768.0f, LONG, 0.24f, 55.0f, 0, 2) },
        P(CLAVE) = { BLIP(D50, 2400.0f, 0.0f, 5.0f, 0.26f, 60.0f, 1) },
        P(TAMBOURINE) = { HISS(262144.0f, SHORT, 0.30f, 170.0f, 0, 2), THEN(262144.0f, LONG, 40.0f) } },
    { /* tight: the same people close to the wall, everything damped */
        P(CLAP) = { HISS(52429.0f, LONG, 0.36f, 85.0f, 0, 2) },
        P(SHAKER) = { HISS(262144.0f, LONG, 0.34f, 28.0f, 0, 2) },
        P(COWBELL) = { BLIP(D25, 610.0f, 0.0f, 5.0f, 0.24f, 95.0f, 1),
            HISS(131072.0f, SHORT, 0.14f, 57.0f, 0, 2) },
        P(CONGA_HI) = { THUD(SINE, 294.0f, 4.0f, 12.0f, 0.46f, 115.0f, 2),
            HISS(13107.0f, LONG, 0.14f, 12.0f, 0, 1) },
        P(CONGA_LOW) = { THUD(SINE, 196.0f, 4.0f, 12.0f, 0.46f, 140.0f, 2),
            HISS(13107.0f, LONG, 0.12f, 12.0f, 0, 1) },
        P(CONGA_SLAP) = { THUD(SINE, 440.0f, 6.0f, 8.0f, 0.24f, 36.0f, 0),
            HISS(32768.0f, LONG, 0.24f, 36.0f, 0, 2) },
        P(CLAVE) = { BLIP(D50, 2650.0f, 0.0f, 5.0f, 0.26f, 38.0f, 1) },
        P(TAMBOURINE) = { HISS(262144.0f, SHORT, 0.30f, 90.0f, 0, 2), THEN(262144.0f, LONG, 20.0f) } },
    { /* machine: even bursts and pure tones, no skin and no fingers */
        P(CLAP) = { HISS(43691.0f, LONG, 0.36f, 270.0f, 0, 3) },
        P(SHAKER) = { HISS(262144.0f, LONG, 0.34f, 30.0f, 0, 2) },
        P(COWBELL) = { BLIP(D50, 540.0f, 0.0f, 5.0f, 0.24f, 300.0f, 1),
            HISS(65536.0f, SHORT, 0.18f, 180.0f, 0, 2) },
        P(CONGA_HI) = { THUD(SINE, 330.0f, 0.8f, 12.0f, 0.46f, 165.0f, 2) },
        P(CONGA_LOW) = { THUD(SINE, 208.0f, 0.8f, 12.0f, 0.46f, 205.0f, 2) },
        P(CONGA_SLAP) = { THUD(SINE, 415.0f, 6.0f, 8.0f, 0.24f, 45.0f, 0),
            HISS(65536.0f, SHORT, 0.12f, 45.0f, 0, 2) },
        P(CLAVE) = { BLIP(D50, 2500.0f, 0.0f, 5.0f, 0.26f, 36.0f, 1) },
        P(TAMBOURINE) = { HISS(262144.0f, SHORT, 0.30f, 90.0f, 0, 2) } },
    { /* brush: stand-ins; a brush laid down for the clap, everything else with the finger tips */
        P(CLAP) = { HISS(131072.0f, LONG, 0.36f, 120.0f, 0, 2) },
        P(SHAKER) = { HISS(131072.0f, LONG, 0.34f, 55.0f, 0, 2) },
        P(COWBELL) = { BLIP(D50, 587.0f, 0.0f, 5.0f, 0.24f, 75.0f, 1),
            HISS(131072.0f, SHORT, 0.03f, 45.0f, 0, 2) },
        P(CONGA_HI) = { THUD(SINE, 247.0f, 2.0f, 12.0f, 0.46f, 150.0f, 2),
            HISS(13107.0f, LONG, 0.05f, 12.0f, 0, 1) },
        P(CONGA_LOW) = { THUD(SINE, 165.0f, 2.0f, 12.0f, 0.46f, 190.0f, 2),
            HISS(13107.0f, LONG, 0.05f, 12.0f, 0, 1) },
        P(CONGA_SLAP) = { THUD(SINE, 349.0f, 6.0f, 8.0f, 0.24f, 45.0f, 0),
            HISS(26214.0f, LONG, 0.12f, 45.0f, 0, 2) },
        P(CLAVE) = { BLIP(D50, 1980.0f, 0.0f, 5.0f, 0.26f, 55.0f, 1) },
        P(TAMBOURINE) = { HISS(262144.0f, SHORT, 0.30f, 150.0f, 0, 2), THEN(262144.0f, LONG, 70.0f) } },
    { /* hand: the players in front, skins ring longer */
        P(CLAP) = { HISS(32768.0f, LONG, 0.36f, 200.0f, 0, 3), THEN(26214.0f, LONG, 25.0f) },
        P(SHAKER) = { HISS(131072.0f, LONG, 0.34f, 60.0f, 0, 2) },
        P(COWBELL) = { BLIP(D25, 523.0f, 0.0f, 5.0f, 0.24f, 230.0f, 1),
            HISS(131072.0f, SHORT, 0.12f, 138.0f, 0, 2) },
        P(CONGA_HI) = { THUD(SINE, 247.0f, 5.0f, 12.0f, 0.46f, 250.0f, 2),
            HISS(13107.0f, LONG, 0.16f, 12.0f, 0, 1) },
        P(CONGA_LOW) = { THUD(SINE, 165.0f, 5.0f, 12.0f, 0.46f, 310.0f, 2),
            HISS(13107.0f, LONG, 0.14f, 12.0f, 0, 1) },
        P(CONGA_SLAP) = { THUD(SINE, 370.0f, 6.0f, 8.0f, 0.24f, 75.0f, 0),
            HISS(26214.0f, LONG, 0.24f, 75.0f, 0, 2) },
        P(CLAVE) = { BLIP(D50, 2100.0f, 0.0f, 5.0f, 0.26f, 80.0f, 1) },
        P(TAMBOURINE) = { HISS(262144.0f, SHORT, 0.30f, 220.0f, 0, 2), THEN(262144.0f, LONG, 55.0f) } }
};
#undef P
