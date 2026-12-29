/* Effect sounds of the 16-bit sampler, by hand. Included by sc_sampler.c.
 * p: ins, semis, gain, attack ms, dies dB/s, release ms, soft, vib, vib_motion, slide semitones, slide ms */
static const smp_fx k_fx[SC_FX_ROWS] = {
    /* a plucked key falling three octaves onto the note; a third of a second */
    FX(ZAP) = { .p = { INS(CLAV), 0, 0.50f, 0.0f, 150.0f, 40.0f, 0.0f, 0.0f, 0.0f, 36.0f, 22.0f, 0, 0, 0, 0 } },
    /* an organ flicked up two octaves; a fifth of a second */
    FX(CHIRP) = { .p = { INS(DRAWBAR_ORGAN), 0, 0.60f, 0.0f, 200.0f, 40.0f, 0.0f, 0.0f, 0.0f, -24.0f, 16.0f, 0, 0, 0, 0 } },
    /* a block of wood an octave up */
    FX(TICK) = { .zone = Z(LATIN_PERC_WOODBLOCK), .p = { 0, 12, 0.60f, 0.0f, 120.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0 } },
    /* a cymbal on a tape at two fifths of its speed, running slower still */
    FX(BURST) = { .zone = Z(ROOM_KIT_CRASH), .p = { 0, 11, 1.00f, 0.0f, 48.0f, 40.0f, 0.0f, 0.0f, 0.0f, 14.0f, 90.0f, 0, 0, 0, 0 } },
    /* a pad from two octaves below, dull, to the note, bright; one bar */
    FX(RISER) = { .p = { INS(WARM_PAD), 0, 0.80f, 0.0f, 0.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0 },
        .ride = { -24.0f, 0.0f, -4.0f, 1.0f, 0.03f, 1 } },
    /* voices from an octave above down to the note, closing; one bar */
    FX(FALL) = { .p = { INS(CHOIR), 0, 0.52f, 0.0f, 0.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0 },
        .ride = { 12.0f, 0.0f, 1.0f, -4.0f, 0.03f, 0 } },
    /* the whole orchestra on one chord, and somebody stops the tape */
    FX(BRAKE) = { .p = { INS(ORCH_HIT), -30, 1.00f, 0.0f, 40.0f, 40.0f, 0.0f, 0.0f, 0.0f, 30.0f, 420.0f, 0, 0, 0, 0 } },
    /* a kettledrum far below where it was tuned */
    FX(RUMBLE) = { .p = { INS(TIMPANI), -12, 0.66f, 0.0f, 46.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0, 0, 0, 0 } }
};
