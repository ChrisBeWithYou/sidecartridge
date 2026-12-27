/* Effect sounds of the 64-bit cart era engine, by hand. Included by sc_cart.c.
 * p: gain, layer a, layer b (ins, semis, gain, cents, attack ms), dies dB/s, release ms, soft, drift,
 * vib, vib_motion, slide semitones, slide ms */
static const layers_fx k_fx[SC_FX_ROWS] = {
    /* a wooden bar falling three octaves onto the note; a third of a second */
    FX(ZAP) = { .p = { 1.10f, { INS(BALAFON), 0, 1.0f, 0.0f, 0.0f }, { INS(CLAV), 0, 0.5f, 0.0f, 0.0f },
        130.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 36.0f, 24.0f } },
    /* a clay flute flicked up an octave and a half */
    FX(CHIRP) = { .p = { 4.10f, { INS(RECORDER), 0, 1.0f, 0.0f, 0.0f }, NONE,
        180.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, -18.0f, 22.0f } },
    /* a block of wood */
    FX(TICK) = { .zone = Z(LATIN_PERC_WOODBLOCK), .p = { 1.00f, { 0, 5, 1.0f, 0.0f, 0.0f }, NONE,
        110.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } },
    /* a cymbal slowed down until it is a wave on a beach */
    FX(BURST) = { .zone = Z(ROOM_KIT_CRASH), .p = { 1.50f, { 0, 3, 1.0f, 0.0f, 0.0f }, { INS(TIMPANI), 0, 0.4f, 0.0f, 0.0f },
        42.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 12.0f, 90.0f } },
    /* voices from two octaves below, dull, to the note; one bar */
    FX(RISER) = { .p = { 1.10f, { INS(CHOIR), 0, 1.0f, 0.0f, 0.0f }, { INS(WARM_PAD), 0, 0.5f, 6.0f, 0.0f },
        0.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, .ride = { -24.0f, 0.0f, -4.5f, 1.4f, 0.03f, 1 } },
    /* strings from an octave above down to the note, closing; one bar */
    FX(FALL) = { .p = { 0.95f, { INS(STRINGS), 0, 1.0f, 0.0f, 0.0f }, NONE,
        0.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, .ride = { 12.0f, 0.0f, 1.0f, -4.0f, 0.03f, 0 } },
    /* a choir pulled up two octaves out of nowhere, like stepping through a picture; three quarters of a second */
    FX(WARP) = { .p = { 2.60f, { INS(CHOIR), 0, 1.0f, -6.0f, 40.0f }, { INS(VIBES), 12, 0.5f, 6.0f, 0.0f },
        50.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, -24.0f, 160.0f } },
    /* something heavy put down in a cave */
    FX(THUD) = { .zone = Z(ROOM_KIT_KICK), .p = { 1.20f, { 0, 26, 1.0f, 0.0f, 0.0f }, { INS(LOG_DRUM), 0, 0.7f, 0.0f, 0.0f },
        40.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 9.0f, 45.0f } }
};
