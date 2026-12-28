/* Effect sounds of the wavetable engine, by hand. Included by sc_wave.c. A row is a patch as in k_patch. */
#define FX_HOME .tone_mid = 0.3f, .shape_mid = 0.25f, .release_ms = 20.0f, .slide_ms = 1.0f

static const wave_fx k_fx[SC_FX_ROWS] = {
    /* one saw falling three octaves onto the note, a filter snapping shut over it; 220 ms */
    FX(ZAP) = { .p = { .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f } }, .level = 2.7f,
        .attack_ms = 0.5f, .decay_ms = 36.0f, .cut = 0.0f, .damp = 0.7f, .env_oct = 4.0f, .env_ms = 70.0f,
        .tone_mid = 0.3f, .shape_mid = 0.25f, .release_ms = 20.0f, .slide_semi = 36.0f, .slide_ms = 26.0f } },
    /* a glass wave up two octaves to the note; 160 ms */
    FX(CHIRP) = { .p = { .osc = { { ROW_GLASS, 1, 1.0f, 0.0f, 2.0f, 2.0f, 2.0f } }, .level = 3.7f,
        .attack_ms = 1.0f, .decay_ms = 30.0f, .cut = 3.5f, .damp = 1.4f, .env_ms = 50.0f,
        .tone_mid = 0.3f, .shape_mid = 0.25f, .release_ms = 20.0f, .slide_semi = -24.0f, .slide_ms = 22.0f } },
    /* a narrow band of noise and nothing else; 40 ms */
    FX(TICK) = { .p = { .noise = 1.0f, .level = 2.6f, .attack_ms = 0.0f, .decay_ms = 6.5f, .filt = FILT_BAND,
        .cut = 2.5f, .damp = 0.5f, .env_ms = 5.0f, FX_HOME } },
    /* noise behind a low-pass closing five octaves, a clean sine falling two octaves to 55 Hz; 1.2 s */
    FX(BURST) = { .p = { .noise = 0.75f, .sub = 2.4f, .level = 1.0f, .attack_ms = 0.0f, .decay_ms = 180.0f,
        .cut = -1.0f, .damp = 1.0f, .env_oct = 5.0f, .env_ms = 300.0f, .slide_semi = 24.0f, .slide_ms = 60.0f,
        .tone_mid = 0.3f, .shape_mid = 0.25f, .release_ms = 20.0f } },
    /* five saws, a sine that holds them together and noise, up an octave to the note while the filter opens
     * six and a half; one bar */
    FX(RISER) = { .ride = { -12.0f, 0.0f, -3.0f, 3.5f, 0.03f, 1 },
        .p = { .osc = { { ROW_CLASSIC, 5, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f } }, .detune = 24.0f, .sub = 0.8f, .noise = 0.22f, .level = 1.9f,
        .attack_ms = 0.0f, .decay_ms = 100.0f, .sustain = 1.0f, .damp = 0.7f, .env_ms = 50.0f, .scatter = 1, FX_HOME } },
    /* the same down an octave and closing; one bar */
    FX(FALL) = { .ride = { 12.0f, 0.0f, 3.0f, -3.0f, 0.03f, 0 },
        .p = { .osc = { { ROW_CLASSIC, 5, 1.0f, 0.0f, 1.0f, 1.0f, 1.0f } }, .detune = 24.0f, .sub = 0.8f, .noise = 0.22f, .level = 1.5f,
        .attack_ms = 0.0f, .decay_ms = 100.0f, .sustain = 1.0f, .damp = 0.7f, .env_ms = 50.0f, .scatter = 1, FX_HOME } },
    /* a long table travelled from end to end once, faint, behind a band of noise that swells up and
     * past; 1.0 s. At Motion 0 a voice goes 0.4 of `scan`: 37.5 is all fifteen steps */
    FX(WHOOSH) = { .p = { .osc = { { ROW_SWEEP, 1, 0.80f, 0.0f, 15.0f, 15.0f, 15.0f } }, .noise = 1.0f, .level = 2.2f,
        .attack_ms = 300.0f, .decay_ms = 100.0f, .filt = FILT_BAND, .cut = -0.5f, .damp = 0.6f,
        .env_oct = 3.5f, .env_attack_ms = 420.0f, .env_ms = 200.0f, .scan = -37.5f, .scan_ms = 900.0f, FX_HOME } },
    /* the clean sine alone, two octaves down onto a note you feel; 1.4 s */
    FX(DROP) = { .p = { .sub = 1.0f, .level = 4.2f, .attack_ms = 1.0f, .decay_ms = 190.0f, .damp = 1.0f, .env_ms = 50.0f,
        .slide_semi = 24.0f, .slide_ms = 160.0f, .tone_mid = 0.3f, .shape_mid = 0.25f, .release_ms = 20.0f } }
};
#undef FX_HOME
