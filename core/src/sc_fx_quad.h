/* Effect sounds of the 4-bit engine, by hand. Included by sc_quad.c.
 * A row is a patch as in k_patch, or a hit as in the kit (`d`, with `hit`). */
#define FX_ONE .seqs = 1, .seq_frames = 1, .seq_loop = STAY, .release = 1, HOME

static const quad_fx k_fx[SC_FX_ROWS] = {
    /* a drawn saw falling three octaves, its edges left raw, dropping 6 dB at a time; 220 ms */
    FX(ZAP) = { .p = { .source = SRC_WAVE, .row = ROW_SAW, .seq = { 6 }, .step = 4, .slide_semi = 36.0f, .slide_ms = 26.0f,
        .raw = 127, .gain = 0.50f, FX_ONE } },
    /* a quarter pulse up two octaves to the note; 160 ms */
    FX(CHIRP) = { .p = { .source = SRC_PULSE, .seq = { D25 }, .step = 3, .slide_semi = -24.0f, .slide_ms = 22.0f,
        .gain = 0.46f, FX_ONE } },
    /* 127 clocks of noise going round fast enough to be a metal splinter; 40 ms */
    FX(TICK) = { .hit = 1, .d = { HISS(131072.0f, SHORT, 0.90f, 36.0f, 1, 2) } },
    /* wide noise that drops to an eighth of its clock after 90 ms, a drawn sine falling two octaves; 1.2 s */
    FX(BURST) = { .hit = 1, .d = { THUD(SINE, 52.0f, 24.0f, 60.0f, 0.52f, 260.0f, 8),
        HISS(65536.0f, LONG, 0.50f, 1150.0f, 6, 2), THEN(8192.0f, LONG, 90.0f) } },
    /* along the row of torn saws from dull to bright, two octaves up to the note, the level in the
     * chip's three steps: a quarter, a half, all; one bar */
    FX(RISER) = { .ride = { -24.0f, 0.0f, 0.0f, 6.0f, 0.03f, 1 },
        .p = { .source = SRC_WAVE, .row = ROW_SYNC, .gain = 0.50f, FX_ONE } },
    /* the same row back, an octave down to the note, losing bits as it gets quieter; one bar */
    FX(FALL) = { .ride = { 12.0f, 0.0f, 6.0f, 0.0f, 0.03f, 0 },
        .p = { .source = SRC_WAVE, .row = ROW_SYNC, .coarser = 1, .gain = 0.50f, FX_ONE } },
    /* a mouth cut up: another wave of the row thirty times a second; 450 ms */
    FX(STUTTER) = { .p = { .source = SRC_WAVE, .row = ROW_VOWEL, .seq = { 0, 5, 1, 6 }, .seqs = 4, .seq_frames = 2,
        .seq_loop = 0, .step = 8, .release = 1, .gain = 0.46f, HOME } },
    /* a wave of few wide steps struck four times, 125 ms apart, each softer and with fewer bits; 500 ms */
    FX(CRUNCH) = { .p = { .source = SRC_WAVE, .row = ROW_STAIR, .seq = { 5 }, .step = 2, .repeat = 32,
        .raw = 127, .coarser = 1, .gain = 0.50f, FX_ONE } }
};
#undef FX_ONE
