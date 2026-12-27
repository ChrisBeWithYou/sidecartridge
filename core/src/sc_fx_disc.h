/* Effect sounds of the 32-bit disc era engine, by hand. Included by sc_disc.c.
 * p: gain, layer a, layer b (ins, semis, gain, cents, attack ms), dies dB/s, release ms, soft, drift,
 * vib, vib_motion, slide semitones, slide ms */
static const layers_fx k_fx[SC_FX_ROWS] = {
    /* a plucked key and a zither falling three octaves onto the note; a third of a second */
    FX(ZAP) = { .p = { 0.68f, { INS(CLAV), 0, 1.0f, 0.0f, 0.0f }, { INS(ZITHER), 12, 0.5f, 6.0f, 0.0f },
        150.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 36.0f, 22.0f } },
    /* a flute and a bell flicked up two octaves; a fifth of a second */
    FX(CHIRP) = { .p = { 1.00f, { INS(DRAWBAR_ORGAN), 0, 1.0f, 0.0f, 0.0f }, { INS(GLOCKENSPIEL), 0, 0.6f, 0.0f, 0.0f },
        190.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, -24.0f, 16.0f } },
    /* a block of wood with a bell on it */
    FX(TICK) = { .zone = Z(LATIN_PERC_WOODBLOCK), .p = { 0.74f, { 0, 12, 1.0f, 0.0f, 0.0f }, { INS(GLOCKENSPIEL), 24, 0.35f, 0.0f, 0.0f },
        120.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f } },
    /* a cymbal slowed down over a kettledrum */
    FX(BURST) = { .zone = Z(ROOM_KIT_CRASH), .p = { 1.08f, { 0, 11, 1.0f, 0.0f, 0.0f }, { INS(TIMPANI), 0, 0.5f, 0.0f, 0.0f },
        46.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 14.0f, 90.0f } },
    /* pad and choir from two octaves below, dull, to the note, bright; one bar */
    FX(RISER) = { .p = { 1.01f, { INS(WARM_PAD), 0, 1.0f, 0.0f, 0.0f }, { INS(WARM_PAD), 12, 0.3f, 0.0f, 0.0f },
        0.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, .ride = { -24.0f, 0.0f, -4.0f, 1.0f, 0.03f, 1 } },
    /* voices and strings from an octave above down to the note, closing; one bar */
    FX(FALL) = { .p = { 0.77f, { INS(CHOIR), 0, 1.0f, 0.0f, 0.0f }, { INS(STRINGS), 0, 0.5f, 5.0f, 0.0f },
        0.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }, .ride = { 12.0f, 0.0f, 1.0f, -4.0f, 0.03f, 0 } },
    /* bells breaking on a hard floor: two of them, a poor semitone apart, falling a little */
    FX(SHATTER) = { .p = { 0.77f, { INS(GLOCKENSPIEL), 12, 1.0f, 0.0f, 0.0f }, { INS(TUBULAR_BELLS), 13, 0.7f, 30.0f, 0.0f },
        60.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 5.0f, 60.0f } },
    /* a kettledrum and a long kick far below where they were tuned */
    FX(BOOM) = { .p = { 0.57f, { INS(TIMPANI), 0, 1.0f, 0.0f, 0.0f }, { INS(KICK_BASS), 0, 0.8f, 0.0f, 0.0f },
        44.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 12.0f, 70.0f } }
};
