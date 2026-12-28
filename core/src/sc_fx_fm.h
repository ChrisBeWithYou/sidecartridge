/* Effect sounds of the FM engine, by hand. Included by sc_fm.c.
 * A row is a patch as in k_patch, or one in Hz as in the kit (`hit`), with or without the envelopes and
 * feedback of the signature sounds (`more`). */
static const fm_fx k_fx[SC_FX_ROWS] = {
    /* four operators in a row falling three octaves onto the note, bright only at the start; 220 ms */
    FX(ZAP) = { .p = { ALG_STACK, 0xF, 60, 0.10f, 0.3f, 1.0f, 0.0f, 0.3f, 0.0f, 0.0f, 0.0f, 7.0f, 20.0f, {
        { 1.0f, 0.0f, 0.0f, 0.20f, 0.0f, 0.0f,  40.0f, 0.0f, 0.0f, 10.0f },
        { 1.0f, 0.0f, 0.0f, 0.25f, 0.0f, 0.0f,  40.0f, 0.0f, 0.0f, 10.0f },
        { 2.0f, 0.0f, 0.0f, 0.35f, 0.0f, 0.0f,  40.0f, 0.1f, 0.0f, 10.0f },
        { 1.0f, 0.0f, 0.0f, 0.62f, 0.0f, 0.5f,  36.0f, 0.0f, 0.0f, 10.0f } } } },
    /* two glassy pairs scooped up from two octaves below; 160 ms */
    FX(CHIRP) = { .p = { ALG_PAIRS, 0xF, 72, 0.0f, 0.3f, 1.0f, 0.0f, 0.3f, 0.0f, 0.0f, 0.0f, -0.75f, 24.0f, {
        { 2.0f, 0.0f, 0.0f, 0.22f, 0.0f, 0.0f,  60.0f, 0.2f, 0.0f, 10.0f },
        { 1.0f, 0.0f, 0.0f, 0.42f, 0.0f, 1.0f,  30.0f, 0.0f, 0.0f, 10.0f },
        { 4.0f, 0.0f, 0.0f, 0.18f, 0.0f, 0.0f,  40.0f, 0.1f, 0.0f, 10.0f },
        { 2.0f, 0.0f, 0.0f, 0.26f, 0.0f, 1.0f,  26.0f, 0.0f, 0.0f, 10.0f } } } },
    /* 6200 Hz bending 3700 Hz, and a duller pair of the kind that is gone sooner; 40 ms */
    FX(TICK) = { .hit = 1, .p = { KIT(0x0, 0.5f, 0.0f, 1.0f), {
        N_OP(6200.0f, 0.60f, 20.0f), N_OP(3700.0f, 0.68f, 6.5f),
        N_OP(9100.0f, 0.40f, 10.0f), N_OP(5900.0f, 0.29f, 3.5f) } } },
    /* full feedback spreads one pair into noise for as long as it lasts, the other is a 62 Hz body falling two
     * octaves; 1.2 s */
    FX(BURST) = { .hit = 1, .p = { KIT(0xC, 1.4f, 3.0f, 70.0f), {
        N_OP(1300.0f, 1.60f, 1200.0f), N_OP(900.0f, 0.50f, 165.0f),
        N_OP(  62.0f, 0.30f,  60.0f), N_OP( 62.0f, 0.62f,  90.0f) } } },
    /* the row of four climbing two octaves to the note while the modulation opens from a quarter of its
     * depth to half as much again, into growling feedback; one bar */
    FX(RISER) = { .ride = { -24.0f, 0.0f, -2.0f, 0.6f, 0.03f, 1 },
        .p = { ALG_STACK, 0, 48, 0.24f, 0.3f, 1.0f, 0.0f, 0.2f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.20f, 0.0f, 0.0f, 100.0f, 1.0f, 0.0f, 10.0f },
        { 2.0f, 3.0f, 0.0f, 0.13f, 0.0f, 0.0f, 100.0f, 1.0f, 0.0f, 10.0f },
        { 1.0f, 0.0f, 0.0f, 0.30f, 0.0f, 0.0f, 100.0f, 1.0f, 0.0f, 10.0f },
        { 1.0f, 0.0f, 0.0f, 0.62f, 0.0f, 1.0f, 100.0f, 1.0f, 0.0f, 10.0f } } } },
    /* the same patch from an octave above down to the note, closing; one bar */
    FX(FALL) = { .ride = { 12.0f, 0.0f, 0.3f, -3.0f, 0.03f, 0 },
        .p = { ALG_STACK, 0, 48, 0.24f, 0.3f, 1.0f, 0.0f, 0.2f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.20f, 0.0f, 0.0f, 100.0f, 1.0f, 0.0f, 10.0f },
        { 2.0f, 3.0f, 0.0f, 0.13f, 0.0f, 0.0f, 100.0f, 1.0f, 0.0f, 10.0f },
        { 1.0f, 0.0f, 0.0f, 0.30f, 0.0f, 0.0f, 100.0f, 1.0f, 0.0f, 10.0f },
        { 1.0f, 0.0f, 0.0f, 0.62f, 0.0f, 1.0f, 100.0f, 1.0f, 0.0f, 10.0f } } } },
    /* two pairs at ratios no string has, struck: the partials fit no scale; 1.2 s */
    FX(CLANG) = { .p = { ALG_PAIRS, 0, 60, 0.08f, 0.3f, 1.0f, 0.0f, 0.3f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, {
        { 3.51f, 0.0f, 0.0f, 0.40f, 0.0f, 0.0f, 200.0f, 0.15f, 0.0f, 10.0f },
        { 1.00f, 0.0f, 0.0f, 0.38f, 0.0f, 0.5f, 180.0f, 0.0f,  0.0f, 10.0f },
        { 5.19f, 0.0f, 0.0f, 0.34f, 0.0f, 0.0f, 140.0f, 0.10f, 0.0f, 10.0f },
        { 2.76f, 0.0f, 0.0f, 0.30f, 0.0f, 0.5f, 130.0f, 0.0f,  0.0f, 10.0f } } } },
    /* a bass falling two octaves onto the note, its first operator feeding on itself until it growls; 0.9 s */
    FX(DIVE) = { .more = { 2.0f, 1.0f, 0.38f },
        .p = { ALG_STACK, 0xF, 28, 0.38f, 0.3f, 1.0f, 0.0f, 0.2f, 0.0f, 0.0f, 0.0f, 3.0f, 120.0f, {
        { 1.0f, 0.0f, 0.0f, 0.30f, 0.0f, 0.0f, 600.0f, 0.0f, 0.0f, 10.0f },
        { 1.0f, 2.0f, 0.0f, 0.22f, 0.0f, 0.0f, 500.0f, 0.0f, 0.0f, 10.0f },
        { 2.0f, 0.0f, 0.0f, 0.32f, 0.0f, 0.0f, 400.0f, 0.0f, 0.0f, 10.0f },
        { 1.0f, 0.0f, 0.0f, 0.62f, 0.0f, 1.0f, 140.0f, 0.0f, 0.0f, 10.0f } } } }
};
