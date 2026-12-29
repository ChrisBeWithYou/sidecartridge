/* The own kit of the two-operator engine, and claps and hand percussion for all of its kits. Included by
 * sc_opl.c. A pair in Hz: what bends, what is heard; or a way to play the noise. */
static const opl_patch k_kit[KIT_COUNT] = {
    [SC_BAND_DV_KICK] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 3.6f, 19.0f), {
        HIT(W_SINE, 2300.0f, 0.6f, 5.0f), HIT(W_SINE, 1700.0f, 0.1362f, 4.0f),
        HIT(W_SINE, 50.0f, 0.16f, 25.0f), HIT(W_SINE, 50.0f, 1.1284f, 76.0f) } },
    [SC_BAND_DV_SNARE] = { KIT(PAIR_SNARE, PAIR_FM, 0xC, 1.4f, 0.0f, 0.8f, 12.0f), {
        HIT(W_SINE, 240.0f, 0.0f, 1.0f), HIT(W_SINE, 240.0f, 0.4067f, 42.0f),
        HIT(W_SINE, 331.0f, 0.18f, 20.0f), HIT(W_SINE, 185.0f, 0.7918f, 32.0f) } },
    [SC_BAND_DV_XSTICK] = { KIT(PAIR_FM, PAIR_FM, 0xC, 1.2f, 0.0f, 0.4f, 4.0f), {
        HIT(W_SINE, 5200.0f, 0.6f, 4.0f), HIT(W_HALF, 4300.0f, 0.1264f, 3.0f),
        HIT(W_SINE, 2417.0f, 0.22f, 7.0f), HIT(W_SINE, 860.0f, 0.4423f, 9.0f) } },
    [SC_BAND_DV_HH_CLOSED] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
        HIT(W_SINE, 1480.0f, 0.0f, 1.0f), HIT(W_SINE, 1130.0f, 0.2758f, 14.0f),
        HIT(W_SINE, 5347.0f, 0.6f, 40.0f), HIT(W_SINE, 8713.0f, 0.2833f, 9.0f) } },
    [SC_BAND_DV_HH_OPEN] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
        HIT(W_SINE, 1480.0f, 0.0f, 1.0f), HIT(W_SINE, 1130.0f, 0.2946f, 85.0f),
        HIT(W_SINE, 5347.0f, 0.6f, 300.0f), HIT(W_SINE, 8713.0f, 0.3018f, 65.0f) } },
    [SC_BAND_DV_HH_PEDAL] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
        HIT(W_SINE, 1060.0f, 0.0f, 1.0f), HIT(W_SINE, 820.0f, 0.1963f, 10.0f),
        HIT(W_SINE, 3923.0f, 0.5f, 30.0f), HIT(W_SINE, 6100.0f, 0.1599f, 7.0f) } },
    [SC_BAND_DV_RIDE] = { KIT(PAIR_CYM, PAIR_FM, 0x0, 1.4f, 0.0f, 0.0f, 1.0f), {
        HIT(W_SINE, 1910.0f, 0.0f, 1.0f), HIT(W_SINE, 1370.0f, 0.194f, 45.0f),
        HIT(W_SINE, 3571.0f, 0.45f, 200.0f), HIT(W_SINE, 7919.0f, 0.2731f, 95.0f) } },
    [SC_BAND_DV_CRASH] = { KIT(PAIR_CYM, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
        HIT(W_SINE, 1630.0f, 0.0f, 1.0f), HIT(W_SINE, 1190.0f, 0.4594f, 190.0f),
        HIT(W_SINE, 4211.0f, 0.7f, 500.0f), HIT(W_SINE, 9239.0f, 0.3609f, 150.0f) } },
    [SC_BAND_DV_TOM_LOW] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.9f, 38.0f), {
        HIT(W_SINE, 1500.0f, 0.6f, 8.0f), HIT(W_SINE, 1100.0f, 0.1085f, 7.0f),
        HIT(W_SINE, 123.0f, 0.13f, 45.0f), HIT(W_SINE, 82.0f, 0.9666f, 87.4f) } },
    [SC_BAND_DV_TOM_MID] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.9f, 34.0f), {
        HIT(W_SINE, 1700.0f, 0.6f, 8.0f), HIT(W_SINE, 1300.0f, 0.1087f, 7.0f),
        HIT(W_SINE, 174.0f, 0.13f, 40.0f), HIT(W_SINE, 116.0f, 0.9688f, 77.3f) } },
    [SC_BAND_DV_TOM_HI] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.9f, 30.0f), {
        HIT(W_SINE, 1900.0f, 0.6f, 8.0f), HIT(W_SINE, 1500.0f, 0.1084f, 7.0f),
        HIT(W_SINE, 246.0f, 0.13f, 35.0f), HIT(W_SINE, 164.0f, 0.9654f, 68.1f) } },
    [SC_BAND_DV_TOM_FLOOR] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.9f, 42.0f), {
        HIT(W_SINE, 1300.0f, 0.6f, 8.0f), HIT(W_SINE, 950.0f, 0.106f, 7.0f),
        HIT(W_SINE, 93.0f, 0.13f, 50.0f), HIT(W_SINE, 62.0f, 0.9735f, 101.2f) } },
    [KIT_UNKNOWN] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
        HIT(W_SINE, 1480.0f, 0.0f, 1.0f), HIT(W_SINE, 1130.0f, 0.185f, 14.0f),
        HIT(W_SINE, 5347.0f, 0.6f, 40.0f), HIT(W_SINE, 8713.0f, 0.19f, 9.0f) } }
};

/* What a table entry is worth against the kit's snare; measured, see tests/test_perc.c. */
static const float k_perc_level[SC_PERC_KITS][SC_PERC_VOICES] = {
    { 1.0723f, 1.0083f, 0.3937f, 0.5277f, 0.5632f, 1.4259f, 0.9498f, 0.7352f },
    { 1.1452f, 1.1938f, 0.4143f, 0.5116f, 0.5252f, 1.495f, 0.9946f, 0.7522f },
    { 0.8395f, 1.3195f, 0.3469f, 0.4901f, 0.514f, 1.4732f, 1.008f, 0.7619f },
    { 0.6424f, 0.5209f, 0.3172f, 0.307f, 0.3198f, 0.8983f, 0.4966f, 0.412f },
    { 0.8589f, 0.7722f, 0.3185f, 0.4069f, 0.4434f, 0.9843f, 0.6766f, 0.5729f }
};

#define P(voice) [SC_BAND_DV_##voice - SC_BAND_DV_COUNT]

static const opl_patch k_perc[SC_PERC_KITS][SC_PERC_VOICES] = {
    { /* own */
        P(CLAP) = { KIT(PAIR_FM, PAIR_SNARE, 0x0, 1.4f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 2662.5f, 1.3f, 90.0f), HIT(W_SINE, 1250.0f, 0.62f, 32.0f),
            HIT(W_SINE, 1250.0f, 0.0f, 1.0f), HIT(W_SINE, 1250.0f, 0.1922f, 32.0f) } },
        P(SHAKER) = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 2110.0f, 0.0f, 1.0f), HIT(W_SINE, 1730.0f, 0.18f, 11.0f),
            HIT(W_SINE, 5347.0f, 0.7f, 40.0f), HIT(W_SINE, 11284.0f, 0.14f, 8.8f) } },
        P(COWBELL) = { KIT(PAIR_FM, PAIR_FM, 0x0, 0.1f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 844.5f, 0.35f, 48.0f), HIT(W_SQUARE, 563.0f, 0.42f, 60.0f),
            HIT(W_SINE, 2116.9f, 0.19f, 24.0f), HIT(W_SQUARE, 844.5f, 0.3f, 48.0f) } },
        P(CONGA_HI) = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.2f, 12.0f), {
            HIT(W_SINE, 1700.0f, 0.5f, 6.0f), HIT(W_SINE, 1250.0f, 0.12f, 5.0f),
            HIT(W_SINE, 395.6f, 0.13f, 24.0f), HIT(W_SINE, 262.0f, 0.95f, 48.0f) } },
        P(CONGA_LOW) = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.2f, 12.0f), {
            HIT(W_SINE, 1700.0f, 0.5f, 6.0f), HIT(W_SINE, 1250.0f, 0.1f, 5.0f),
            HIT(W_SINE, 264.2f, 0.13f, 31.0f), HIT(W_SINE, 175.0f, 0.95f, 62.0f) } },
        P(CONGA_SLAP) = { KIT(PAIR_FM, PAIR_FM, 0xC, 1.3f, 0.0f, 0.4f, 7.0f), {
            HIT(W_SINE, 3300.0f, 1.1f, 30.0f), HIT(W_HALF, 2150.0f, 0.42f, 14.0f),
            HIT(W_SINE, 591.9f, 0.3f, 10.0f), HIT(W_SINE, 392.0f, 0.45f, 14.0f) } },
        P(CLAVE) = { KIT(PAIR_FM, PAIR_FM, 0x0, 0.0f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 4104.0f, 0.1f, 4.0f), HIT(W_SINE, 2400.0f, 0.55f, 13.0f),
            HIT(W_SINE, 5760.0f, 0.1f, 3.0f), HIT(W_SINE, 4872.0f, 0.07f, 5.2f) } },
        P(TAMBOURINE) = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 2630.0f, 0.0f, 1.0f), HIT(W_SINE, 1870.0f, 0.17f, 27.0f),
            HIT(W_SINE, 5347.0f, 0.7f, 90.0f), HIT(W_SINE, 8713.8f, 0.24f, 45.0f) } }
    },
    { /* tight */
        P(CLAP) = { KIT(PAIR_FM, PAIR_SNARE, 0x0, 1.4f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 3195.0f, 1.3f, 90.0f), HIT(W_SINE, 1500.0f, 0.62f, 16.0f),
            HIT(W_SINE, 1250.0f, 0.0f, 1.0f), HIT(W_SINE, 1250.0f, 0.1922f, 16.0f) } },
        P(SHAKER) = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 2110.0f, 0.0f, 1.0f), HIT(W_SINE, 1730.0f, 0.18f, 7.0f),
            HIT(W_SINE, 5347.0f, 0.7f, 40.0f), HIT(W_SINE, 11904.0f, 0.14f, 5.6f) } },
        P(COWBELL) = { KIT(PAIR_FM, PAIR_FM, 0x0, 0.1f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 915.0f, 0.35f, 22.4f), HIT(W_SQUARE, 610.0f, 0.42f, 28.0f),
            HIT(W_SINE, 2293.6f, 0.19f, 11.2f), HIT(W_SQUARE, 915.0f, 0.3f, 22.4f) } },
        P(CONGA_HI) = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.2f, 12.0f), {
            HIT(W_SINE, 1700.0f, 0.5f, 6.0f), HIT(W_SINE, 1250.0f, 0.12f, 5.0f),
            HIT(W_SINE, 443.9f, 0.13f, 14.0f), HIT(W_SINE, 294.0f, 0.95f, 28.0f) } },
        P(CONGA_LOW) = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.2f, 12.0f), {
            HIT(W_SINE, 1700.0f, 0.5f, 6.0f), HIT(W_SINE, 1250.0f, 0.1f, 5.0f),
            HIT(W_SINE, 296.0f, 0.13f, 18.0f), HIT(W_SINE, 196.0f, 0.95f, 36.0f) } },
        P(CONGA_SLAP) = { KIT(PAIR_FM, PAIR_FM, 0xC, 1.3f, 0.0f, 0.4f, 7.0f), {
            HIT(W_SINE, 3300.0f, 1.1f, 30.0f), HIT(W_HALF, 2150.0f, 0.42f, 9.0f),
            HIT(W_SINE, 664.4f, 0.3f, 10.0f), HIT(W_SINE, 440.0f, 0.45f, 9.0f) } },
        P(CLAVE) = { KIT(PAIR_FM, PAIR_FM, 0x0, 0.0f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 4531.5f, 0.1f, 4.0f), HIT(W_SINE, 2650.0f, 0.55f, 8.0f),
            HIT(W_SINE, 6360.0f, 0.1f, 3.0f), HIT(W_SINE, 5379.5f, 0.07f, 3.2f) } },
        P(TAMBOURINE) = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 2630.0f, 0.0f, 1.0f), HIT(W_SINE, 1870.0f, 0.17f, 13.2f),
            HIT(W_SINE, 5347.0f, 0.7f, 44.0f), HIT(W_SINE, 8713.8f, 0.24f, 22.0f) } }
    },
    { /* machine */
        P(CLAP) = { KIT(PAIR_FM, PAIR_SNARE, 0x0, 1.5f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 2875.5f, 1.3f, 90.0f), HIT(W_SINE, 1350.0f, 0.62f, 55.0f),
            HIT(W_SINE, 1250.0f, 0.0f, 1.0f), HIT(W_SINE, 1250.0f, 0.1922f, 55.0f) } },
        P(SHAKER) = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 2110.0f, 0.0f, 1.0f), HIT(W_SINE, 1730.0f, 0.18f, 8.0f),
            HIT(W_SINE, 5347.0f, 0.7f, 40.0f), HIT(W_SINE, 13020.0f, 0.14f, 6.4f) } },
        P(COWBELL) = { KIT(PAIR_FM, PAIR_FM, 0x0, 0.1f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 810.0f, 0.5f, 72.0f), HIT(W_SQUARE, 540.0f, 0.42f, 90.0f),
            HIT(W_SINE, 2030.4f, 0.28f, 36.0f), HIT(W_SQUARE, 810.0f, 0.3f, 72.0f) } },
        P(CONGA_HI) = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.1f, 12.0f), {
            HIT(W_SINE, 1700.0f, 0.5f, 6.0f), HIT(W_SINE, 1250.0f, 0.0f, 5.0f),
            HIT(W_SINE, 498.3f, 0.13f, 21.0f), HIT(W_SINE, 330.0f, 0.95f, 42.0f) } },
        P(CONGA_LOW) = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.1f, 12.0f), {
            HIT(W_SINE, 1700.0f, 0.5f, 6.0f), HIT(W_SINE, 1250.0f, 0.0f, 5.0f),
            HIT(W_SINE, 314.1f, 0.13f, 27.0f), HIT(W_SINE, 208.0f, 0.95f, 54.0f) } },
        P(CONGA_SLAP) = { KIT(PAIR_FM, PAIR_FM, 0xC, 1.3f, 0.0f, 0.4f, 7.0f), {
            HIT(W_SINE, 3300.0f, 1.1f, 30.0f), HIT(W_HALF, 2150.0f, 0.25f, 12.0f),
            HIT(W_SINE, 626.6f, 0.3f, 10.0f), HIT(W_SINE, 415.0f, 0.45f, 12.0f) } },
        P(CLAVE) = { KIT(PAIR_FM, PAIR_FM, 0x0, 0.0f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 4275.0f, 0.02f, 4.0f), HIT(W_SINE, 2500.0f, 0.55f, 9.0f),
            HIT(W_SINE, 6000.0f, 0.02f, 3.0f), HIT(W_SINE, 5075.0f, 0.07f, 3.6f) } },
        P(TAMBOURINE) = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 2630.0f, 0.0f, 1.0f), HIT(W_SINE, 1870.0f, 0.17f, 14.4f),
            HIT(W_SINE, 5347.0f, 0.7f, 48.0f), HIT(W_SINE, 9221.4f, 0.24f, 24.0f) } }
    },
    { /* brush */
        P(CLAP) = { KIT(PAIR_FM, PAIR_SNARE, 0x0, 1.4f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 4473.0f, 1.3f, 90.0f), HIT(W_SINE, 2100.0f, 0.62f, 26.0f),
            HIT(W_SINE, 1250.0f, 0.0f, 1.0f), HIT(W_SINE, 1250.0f, 0.1922f, 26.0f) } },
        P(SHAKER) = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 2110.0f, 0.0f, 1.0f), HIT(W_SINE, 1730.0f, 0.18f, 14.0f),
            HIT(W_SINE, 5347.0f, 0.7f, 40.0f), HIT(W_SINE, 9424.0f, 0.14f, 11.2f) } },
        P(COWBELL) = { KIT(PAIR_FM, PAIR_FM, 0x0, 0.1f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 880.5f, 0.08f, 20.8f), HIT(W_SQUARE, 587.0f, 0.42f, 26.0f),
            HIT(W_SINE, 2207.1f, 0.04f, 10.4f), HIT(W_SQUARE, 880.5f, 0.3f, 20.8f) } },
        P(CONGA_HI) = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.1f, 12.0f), {
            HIT(W_SINE, 1700.0f, 0.5f, 6.0f), HIT(W_SINE, 1250.0f, 0.03f, 5.0f),
            HIT(W_SINE, 373.0f, 0.13f, 19.0f), HIT(W_SINE, 247.0f, 0.95f, 38.0f) } },
        P(CONGA_LOW) = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.1f, 12.0f), {
            HIT(W_SINE, 1700.0f, 0.5f, 6.0f), HIT(W_SINE, 1250.0f, 0.03f, 5.0f),
            HIT(W_SINE, 249.2f, 0.13f, 25.0f), HIT(W_SINE, 165.0f, 0.95f, 50.0f) } },
        P(CONGA_SLAP) = { KIT(PAIR_FM, PAIR_FM, 0xC, 1.3f, 0.0f, 0.4f, 7.0f), {
            HIT(W_SINE, 3300.0f, 1.1f, 30.0f), HIT(W_HALF, 2150.0f, 0.22f, 12.0f),
            HIT(W_SINE, 527.0f, 0.3f, 10.0f), HIT(W_SINE, 349.0f, 0.45f, 12.0f) } },
        P(CLAVE) = { KIT(PAIR_FM, PAIR_FM, 0x0, 0.0f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 3385.8f, 0.04f, 4.0f), HIT(W_SINE, 1980.0f, 0.55f, 14.0f),
            HIT(W_SINE, 4752.0f, 0.04f, 3.0f), HIT(W_SINE, 4019.4f, 0.07f, 5.6f) } },
        P(TAMBOURINE) = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 2630.0f, 0.0f, 1.0f), HIT(W_SINE, 1870.0f, 0.17f, 24.0f),
            HIT(W_SINE, 5347.0f, 0.7f, 80.0f), HIT(W_SINE, 7867.8f, 0.24f, 40.0f) } }
    },
    { /* hand */
        P(CLAP) = { KIT(PAIR_FM, PAIR_SNARE, 0x0, 1.4f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 2343.0f, 1.3f, 90.0f), HIT(W_SINE, 1100.0f, 0.62f, 38.0f),
            HIT(W_SINE, 1250.0f, 0.0f, 1.0f), HIT(W_SINE, 1250.0f, 0.1922f, 38.0f) } },
        P(SHAKER) = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 2110.0f, 0.0f, 1.0f), HIT(W_SINE, 1730.0f, 0.18f, 15.0f),
            HIT(W_SINE, 5347.0f, 0.7f, 40.0f), HIT(W_SINE, 10292.0f, 0.14f, 12.0f) } },
        P(COWBELL) = { KIT(PAIR_FM, PAIR_FM, 0x0, 0.1f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 784.5f, 0.35f, 54.4f), HIT(W_SQUARE, 523.0f, 0.42f, 68.0f),
            HIT(W_SINE, 1966.5f, 0.19f, 27.2f), HIT(W_SQUARE, 784.5f, 0.3f, 54.4f) } },
        P(CONGA_HI) = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.3f, 12.0f), {
            HIT(W_SINE, 1700.0f, 0.5f, 6.0f), HIT(W_SINE, 1250.0f, 0.15f, 5.0f),
            HIT(W_SINE, 373.0f, 0.13f, 33.0f), HIT(W_SINE, 247.0f, 0.95f, 66.0f) } },
        P(CONGA_LOW) = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.3f, 12.0f), {
            HIT(W_SINE, 1700.0f, 0.5f, 6.0f), HIT(W_SINE, 1250.0f, 0.13f, 5.0f),
            HIT(W_SINE, 249.2f, 0.13f, 42.0f), HIT(W_SINE, 165.0f, 0.95f, 84.0f) } },
        P(CONGA_SLAP) = { KIT(PAIR_FM, PAIR_FM, 0xC, 1.3f, 0.0f, 0.4f, 7.0f), {
            HIT(W_SINE, 3300.0f, 1.1f, 30.0f), HIT(W_HALF, 2150.0f, 0.42f, 20.0f),
            HIT(W_SINE, 558.7f, 0.3f, 10.0f), HIT(W_SINE, 370.0f, 0.45f, 20.0f) } },
        P(CLAVE) = { KIT(PAIR_FM, PAIR_FM, 0x0, 0.0f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 3591.0f, 0.1f, 4.0f), HIT(W_SINE, 2100.0f, 0.55f, 18.0f),
            HIT(W_SINE, 5040.0f, 0.1f, 3.0f), HIT(W_SINE, 4263.0f, 0.07f, 7.2f) } },
        P(TAMBOURINE) = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 2630.0f, 0.0f, 1.0f), HIT(W_SINE, 1870.0f, 0.17f, 34.8f),
            HIT(W_SINE, 5347.0f, 0.7f, 116.0f), HIT(W_SINE, 8206.2f, 0.24f, 58.0f) } }
    }
};

#undef P
