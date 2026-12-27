/* Effect sounds of the two-operator engine, by hand. Included by sc_opl.c.
 * A row is a patch as in k_patch, or one in Hz as in the kit (`hit`). */
#define FX_OP(wave, ratio, level, attack, decay, sustain) { wave, ratio, 0.0f, 0.0f, level, 0.0f, attack, decay, sustain, 0.0f, 10.0f }
#define FX_PATCH(way0, way1, mask, ref, fb0, fb1, sweep, sweep_ms) \
    { way0, way1 }, mask, ref, { fb0, fb1 }, 1.0f, 1.0f, 0.0f, 0.3f, 0.0f, 0.0f, 0.0f, sweep, sweep_ms
static const opl_fx k_fx[SC_FX_ROWS] = {
    /* a square falling three octaves onto the note; 220 ms */
    FX(ZAP) = { .p = { FX_PATCH(PAIR_FM, PAIR_NONE, 0xF, 60, 0.10f, 0.0f, 7.0f, 20.0f), {
        FX_OP(W_SINE, 1.0f, 0.60f, 0.0f, 40.0f, 0.02f), FX_OP(W_HALF, 1.0f, 0.94f, 0.5f, 44.0f, 0.0f), NO_OP, NO_OP } } },
    /* two thin pairs scooped up from two octaves below; 160 ms */
    FX(CHIRP) = { .p = { FX_PATCH(PAIR_FM, PAIR_FM, 0xF, 72, 0.0f, 0.0f, -0.75f, 24.0f), {
        FX_OP(W_SINE, 2.0f, 0.20f, 0.0f, 60.0f, 0.2f), FX_OP(W_SINE, 1.0f, 0.42f, 1.0f, 30.0f, 0.0f),
        FX_OP(W_SINE, 4.0f, 0.16f, 0.0f, 40.0f, 0.1f), FX_OP(W_HALF, 2.0f, 0.26f, 1.0f, 26.0f, 0.0f) } } },
    /* 6200 Hz bending 3700 Hz, and a knock of the chip's own noise; 40 ms */
    FX(TICK) = { .hit = 1, .p = { KIT(PAIR_FM, PAIR_CYM, 0x0, 0.5f, 0.0f, 0.0f, 1.0f), {
        HIT(W_SINE, 6200.0f, 0.60f, 20.0f), HIT(W_SINE, 3700.0f, 0.66f, 6.5f),
        HIT(W_SINE, 2300.0f, 0.0f, 1.0f), HIT(W_SINE, 1700.0f, 0.24f, 4.0f) } } },
    /* the noise of the snare for as long as it lasts, over a 62 Hz body falling two octaves; 1.2 s */
    FX(BURST) = { .hit = 1, .p = { KIT(PAIR_SNARE, PAIR_FM, 0xC, 0.0f, 0.0f, 3.0f, 70.0f), {
        HIT(W_SINE, 170.0f, 0.0f, 1.0f), HIT(W_SINE, 170.0f, 0.42f, 165.0f),
        HIT(W_SINE, 62.0f, 0.30f, 60.0f), HIT(W_SINE, 62.0f, 0.62f, 90.0f) } } },
    /* two pairs climbing two octaves to the note while their depth opens up, into growling feedback; one bar */
    FX(RISER) = { .ride = { -24.0f, 0.0f, -2.0f, 0.8f, 0.03f, 1 },
        .p = { FX_PATCH(PAIR_FM, PAIR_FM, 0, 48, 0.24f, 0.20f, 0.0f, 1.0f), {
        FX_OP(W_SINE, 1.0f, 0.40f, 0.0f, 100.0f, 1.0f), FX_OP(W_HALF, 1.0f, 0.56f, 1.0f, 100.0f, 1.0f),
        FX_OP(W_SINE, 2.0f, 0.26f, 0.0f, 100.0f, 1.0f), FX_OP(W_SINE, 1.005f, 0.56f, 1.0f, 100.0f, 1.0f) } } },
    /* the same from an octave above down to the note, closing; one bar */
    FX(FALL) = { .ride = { 12.0f, 0.0f, 0.4f, -3.0f, 0.03f, 0 },
        .p = { FX_PATCH(PAIR_FM, PAIR_FM, 0, 48, 0.24f, 0.20f, 0.0f, 1.0f), {
        FX_OP(W_SINE, 1.0f, 0.40f, 0.0f, 100.0f, 1.0f), FX_OP(W_HALF, 1.0f, 0.40f, 1.0f, 100.0f, 1.0f),
        FX_OP(W_SINE, 2.0f, 0.26f, 0.0f, 100.0f, 1.0f), FX_OP(W_SINE, 1.005f, 0.40f, 1.0f, 100.0f, 1.0f) } } },
    /* a spike and a square falling four octaves, slowly enough to follow; 500 ms */
    FX(LASER) = { .p = { FX_PATCH(PAIR_FM, PAIR_FM, 0xF, 60, 0.0f, 0.0f, 15.0f, 60.0f), {
        FX_OP(W_SINE, 0.5f, 0.12f, 0.0f, 200.0f, 0.0f), FX_OP(W_SPIKE, 1.0f, 0.52f, 1.0f, 90.0f, 0.0f),
        FX_OP(W_SINE, 2.0f, 0.10f, 0.0f, 100.0f, 0.0f), FX_OP(W_SQUARE, 0.5f, 0.24f, 1.0f, 70.0f, 0.0f) } } },
    /* a low note whose feedback tips over into a roar and comes back; 0.9 s */
    FX(GROWL) = { .p = { FX_PATCH(PAIR_FM, PAIR_FM, 0xF, 28, 0.55f, 0.0f, 0.5f, 120.0f), {
        FX_OP(W_SINE, 1.0f, 0.95f, 90.0f, 260.0f, 0.0f), FX_OP(W_HALF, 1.0f, 0.62f, 2.0f, 150.0f, 0.0f),
        FX_OP(W_SINE, 0.5f, 0.40f, 60.0f, 300.0f, 0.0f), FX_OP(W_SINE, 1.0f, 0.40f, 2.0f, 130.0f, 0.0f) } } }
};
#undef FX_OP
#undef FX_PATCH
