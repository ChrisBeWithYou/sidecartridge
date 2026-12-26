/* FM engine: clap and hand percussion, for its own kit and the four of the bank. Part of sc_fm.c; the
 * fields are those of k_kit. Bells and claves are pairs at short high ratios, congas a nearly pure
 * operator that falls a little, and what is noise comes from the operator that feeds back; the strokes
 * of a clap or a shaker are in sc_perc.c. */

/* What a table entry is worth against the kit's snare; measured, see tests/test_perc.c. */
static const float k_perc_level[SC_PERC_KITS][SC_PERC_VOICES] = {
    { 1.13f, 0.626f, 0.620f, 0.549f, 0.587f, 1.19f, 0.978f, 0.568f },
    { 1.12f, 0.663f, 0.598f, 0.499f, 0.513f, 1.13f, 0.954f, 0.567f },
    { 0.909f, 0.796f, 0.520f, 0.517f, 0.543f, 1.38f, 1.05f, 0.635f },
    { 0.670f, 0.319f, 0.440f, 0.321f, 0.335f, 0.899f, 0.514f, 0.317f },
    { 0.871f, 0.446f, 0.477f, 0.402f, 0.438f, 0.809f, 0.663f, 0.413f }
};

#define P(voice) [SC_BAND_DV_##voice - SC_BAND_DV_COUNT]

static const fm_patch k_perc[SC_PERC_KITS][SC_PERC_VOICES] = {
    { /* own: three people, a small bell, skins with a little finger noise */
        P(CLAP) = { KIT(0x0, 1.4f, 0.0f, 1.0f), {
            N_OP(2662.5f, 1.30f, 90.0f), N_OP(1250.0f, 0.62f, 32.0f),
            N_OP(1637.5f, 0.80f, 32.0f), N_OP(2125.0f, 0.22f, 16.0f) } },
        P(SHAKER) = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(7280.0f, 1.00f, 50.0f), N_OP(9100.0f, 0.36f, 11.0f),
            N_OP(5347.0f, 0.70f, 40.0f), N_OP(11284.0f, 0.14f, 8.8f) } },
        P(COWBELL) = { KIT(0x0, 0.1f, 0.0f, 1.0f), {
            N_OP(844.5f, 0.35f, 48.0f), N_OP(563.0f, 0.42f, 60.0f),
            N_OP(2116.9f, 0.19f, 24.0f), N_OP(844.5f, 0.30f, 48.0f) } },
        P(CONGA_HI) = { KIT(0xC, 0.9f, 0.2f, 12.0f), {
            N_OP(1700.0f, 0.50f, 6.0f), N_OP(1250.0f, 0.12f, 5.0f),
            N_OP(395.6f, 0.13f, 24.0f), N_OP(262.0f, 0.95f, 48.0f) } },
        P(CONGA_LOW) = { KIT(0xC, 0.9f, 0.2f, 12.0f), {
            N_OP(1700.0f, 0.50f, 6.0f), N_OP(1250.0f, 0.10f, 5.0f),
            N_OP(264.2f, 0.13f, 31.0f), N_OP(175.0f, 0.95f, 62.0f) } },
        P(CONGA_SLAP) = { KIT(0xC, 1.3f, 0.4f, 7.0f), {
            N_OP(3300.0f, 1.10f, 30.0f), N_OP(2150.0f, 0.42f, 14.0f),
            N_OP(591.9f, 0.30f, 10.0f), N_OP(392.0f, 0.45f, 14.0f) } },
        P(CLAVE) = { KIT(0x0, 0.0f, 0.0f, 1.0f), {
            N_OP(4104.0f, 0.10f, 4.0f), N_OP(2400.0f, 0.55f, 13.0f),
            N_OP(5760.0f, 0.10f, 3.0f), N_OP(4872.0f, 0.07f, 5.2f) } },
        P(TAMBOURINE) = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(7931.0f, 0.80f, 67.5f), N_OP(10300.0f, 0.34f, 27.0f),
            N_OP(5347.0f, 0.70f, 90.0f), N_OP(8713.8f, 0.24f, 45.0f) } } },
    { /* tight: the same people close to the wall, everything damped */
        P(CLAP) = { KIT(0x0, 1.4f, 0.0f, 1.0f), {
            N_OP(3195.0f, 1.30f, 90.0f), N_OP(1500.0f, 0.62f, 16.0f),
            N_OP(1965.0f, 0.80f, 16.0f), N_OP(2550.0f, 0.22f, 8.0f) } },
        P(SHAKER) = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(7680.0f, 1.00f, 50.0f), N_OP(9600.0f, 0.36f, 7.0f),
            N_OP(5347.0f, 0.70f, 40.0f), N_OP(11904.0f, 0.14f, 5.6f) } },
        P(COWBELL) = { KIT(0x0, 0.1f, 0.0f, 1.0f), {
            N_OP(915.0f, 0.35f, 22.4f), N_OP(610.0f, 0.42f, 28.0f),
            N_OP(2293.6f, 0.19f, 11.2f), N_OP(915.0f, 0.30f, 22.4f) } },
        P(CONGA_HI) = { KIT(0xC, 0.9f, 0.2f, 12.0f), {
            N_OP(1700.0f, 0.50f, 6.0f), N_OP(1250.0f, 0.12f, 5.0f),
            N_OP(443.9f, 0.13f, 14.0f), N_OP(294.0f, 0.95f, 28.0f) } },
        P(CONGA_LOW) = { KIT(0xC, 0.9f, 0.2f, 12.0f), {
            N_OP(1700.0f, 0.50f, 6.0f), N_OP(1250.0f, 0.10f, 5.0f),
            N_OP(296.0f, 0.13f, 18.0f), N_OP(196.0f, 0.95f, 36.0f) } },
        P(CONGA_SLAP) = { KIT(0xC, 1.3f, 0.4f, 7.0f), {
            N_OP(3300.0f, 1.10f, 30.0f), N_OP(2150.0f, 0.42f, 9.0f),
            N_OP(664.4f, 0.30f, 10.0f), N_OP(440.0f, 0.45f, 9.0f) } },
        P(CLAVE) = { KIT(0x0, 0.0f, 0.0f, 1.0f), {
            N_OP(4531.5f, 0.10f, 4.0f), N_OP(2650.0f, 0.55f, 8.0f),
            N_OP(6360.0f, 0.10f, 3.0f), N_OP(5379.5f, 0.07f, 3.2f) } },
        P(TAMBOURINE) = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(7931.0f, 0.80f, 33.0f), N_OP(10300.0f, 0.34f, 13.2f),
            N_OP(5347.0f, 0.70f, 44.0f), N_OP(8713.8f, 0.24f, 22.0f) } } },
    { /* machine: even bursts and pure tones, no skin and no fingers */
        P(CLAP) = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(2875.5f, 1.30f, 90.0f), N_OP(1350.0f, 0.62f, 55.0f),
            N_OP(1768.5f, 0.80f, 55.0f), N_OP(2295.0f, 0.22f, 27.5f) } },
        P(SHAKER) = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(8400.0f, 1.00f, 50.0f), N_OP(10500.0f, 0.36f, 8.0f),
            N_OP(5347.0f, 0.70f, 40.0f), N_OP(13020.0f, 0.14f, 6.4f) } },
        P(COWBELL) = { KIT(0x0, 0.1f, 0.0f, 1.0f), {
            N_OP(810.0f, 0.50f, 72.0f), N_OP(540.0f, 0.42f, 90.0f),
            N_OP(2030.4f, 0.28f, 36.0f), N_OP(810.0f, 0.30f, 72.0f) } },
        P(CONGA_HI) = { KIT(0xC, 0.9f, 0.1f, 12.0f), {
            N_OP(1700.0f, 0.50f, 6.0f), N_OP(1250.0f, 0.00f, 5.0f),
            N_OP(498.3f, 0.13f, 21.0f), N_OP(330.0f, 0.95f, 42.0f) } },
        P(CONGA_LOW) = { KIT(0xC, 0.9f, 0.1f, 12.0f), {
            N_OP(1700.0f, 0.50f, 6.0f), N_OP(1250.0f, 0.00f, 5.0f),
            N_OP(314.1f, 0.13f, 27.0f), N_OP(208.0f, 0.95f, 54.0f) } },
        P(CONGA_SLAP) = { KIT(0xC, 1.3f, 0.4f, 7.0f), {
            N_OP(3300.0f, 1.10f, 30.0f), N_OP(2150.0f, 0.25f, 12.0f),
            N_OP(626.6f, 0.30f, 10.0f), N_OP(415.0f, 0.45f, 12.0f) } },
        P(CLAVE) = { KIT(0x0, 0.0f, 0.0f, 1.0f), {
            N_OP(4275.0f, 0.02f, 4.0f), N_OP(2500.0f, 0.55f, 9.0f),
            N_OP(6000.0f, 0.02f, 3.0f), N_OP(5075.0f, 0.07f, 3.6f) } },
        P(TAMBOURINE) = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(8393.0f, 0.80f, 36.0f), N_OP(10900.0f, 0.34f, 14.4f),
            N_OP(5347.0f, 0.70f, 48.0f), N_OP(9221.4f, 0.24f, 24.0f) } } },
    { /* brush: stand-ins; a brush laid down for the clap, everything else with the finger tips */
        P(CLAP) = { KIT(0x0, 1.4f, 0.0f, 1.0f), {
            N_OP(4473.0f, 1.30f, 90.0f), N_OP(2100.0f, 0.62f, 26.0f),
            N_OP(2751.0f, 0.80f, 26.0f), N_OP(3570.0f, 0.22f, 13.0f) } },
        P(SHAKER) = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(6080.0f, 1.00f, 50.0f), N_OP(7600.0f, 0.36f, 14.0f),
            N_OP(5347.0f, 0.70f, 40.0f), N_OP(9424.0f, 0.14f, 11.2f) } },
        P(COWBELL) = { KIT(0x0, 0.1f, 0.0f, 1.0f), {
            N_OP(880.5f, 0.08f, 20.8f), N_OP(587.0f, 0.42f, 26.0f),
            N_OP(2207.1f, 0.04f, 10.4f), N_OP(880.5f, 0.30f, 20.8f) } },
        P(CONGA_HI) = { KIT(0xC, 0.9f, 0.1f, 12.0f), {
            N_OP(1700.0f, 0.50f, 6.0f), N_OP(1250.0f, 0.03f, 5.0f),
            N_OP(373.0f, 0.13f, 19.0f), N_OP(247.0f, 0.95f, 38.0f) } },
        P(CONGA_LOW) = { KIT(0xC, 0.9f, 0.1f, 12.0f), {
            N_OP(1700.0f, 0.50f, 6.0f), N_OP(1250.0f, 0.03f, 5.0f),
            N_OP(249.2f, 0.13f, 25.0f), N_OP(165.0f, 0.95f, 50.0f) } },
        P(CONGA_SLAP) = { KIT(0xC, 1.3f, 0.4f, 7.0f), {
            N_OP(3300.0f, 1.10f, 30.0f), N_OP(2150.0f, 0.22f, 12.0f),
            N_OP(527.0f, 0.30f, 10.0f), N_OP(349.0f, 0.45f, 12.0f) } },
        P(CLAVE) = { KIT(0x0, 0.0f, 0.0f, 1.0f), {
            N_OP(3385.8f, 0.04f, 4.0f), N_OP(1980.0f, 0.55f, 14.0f),
            N_OP(4752.0f, 0.04f, 3.0f), N_OP(4019.4f, 0.07f, 5.6f) } },
        P(TAMBOURINE) = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(7161.0f, 0.80f, 60.0f), N_OP(9300.0f, 0.34f, 24.0f),
            N_OP(5347.0f, 0.70f, 80.0f), N_OP(7867.8f, 0.24f, 40.0f) } } },
    { /* hand: the players in front, skins ring longer */
        P(CLAP) = { KIT(0x0, 1.4f, 0.0f, 1.0f), {
            N_OP(2343.0f, 1.30f, 90.0f), N_OP(1100.0f, 0.62f, 38.0f),
            N_OP(1441.0f, 0.80f, 38.0f), N_OP(1870.0f, 0.22f, 19.0f) } },
        P(SHAKER) = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(6640.0f, 1.00f, 50.0f), N_OP(8300.0f, 0.36f, 15.0f),
            N_OP(5347.0f, 0.70f, 40.0f), N_OP(10292.0f, 0.14f, 12.0f) } },
        P(COWBELL) = { KIT(0x0, 0.1f, 0.0f, 1.0f), {
            N_OP(784.5f, 0.35f, 54.4f), N_OP(523.0f, 0.42f, 68.0f),
            N_OP(1966.5f, 0.19f, 27.2f), N_OP(784.5f, 0.30f, 54.4f) } },
        P(CONGA_HI) = { KIT(0xC, 0.9f, 0.3f, 12.0f), {
            N_OP(1700.0f, 0.50f, 6.0f), N_OP(1250.0f, 0.15f, 5.0f),
            N_OP(373.0f, 0.13f, 33.0f), N_OP(247.0f, 0.95f, 66.0f) } },
        P(CONGA_LOW) = { KIT(0xC, 0.9f, 0.3f, 12.0f), {
            N_OP(1700.0f, 0.50f, 6.0f), N_OP(1250.0f, 0.13f, 5.0f),
            N_OP(249.2f, 0.13f, 42.0f), N_OP(165.0f, 0.95f, 84.0f) } },
        P(CONGA_SLAP) = { KIT(0xC, 1.3f, 0.4f, 7.0f), {
            N_OP(3300.0f, 1.10f, 30.0f), N_OP(2150.0f, 0.42f, 20.0f),
            N_OP(558.7f, 0.30f, 10.0f), N_OP(370.0f, 0.45f, 20.0f) } },
        P(CLAVE) = { KIT(0x0, 0.0f, 0.0f, 1.0f), {
            N_OP(3591.0f, 0.10f, 4.0f), N_OP(2100.0f, 0.55f, 18.0f),
            N_OP(5040.0f, 0.10f, 3.0f), N_OP(4263.0f, 0.07f, 7.2f) } },
        P(TAMBOURINE) = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(7469.0f, 0.80f, 87.0f), N_OP(9700.0f, 0.34f, 34.8f),
            N_OP(5347.0f, 0.70f, 116.0f), N_OP(8206.2f, 0.24f, 58.0f) } } }
};
#undef P
