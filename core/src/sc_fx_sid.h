/* Effect sounds of the 6581-style engine, by hand. Included by sc_sid.c.
 * A row is a patch as in k_patch, or a hit as in the kit (`d`, with `hit`). */
#define FX_HOME .tone_mid = 0.3f, .shape_mid = 0.25f, .release_ms = 20.0f, .pw = 0.5f

static const sid_fx k_fx[SC_FX_ROWS] = {
    /* saw and square falling three octaves onto the note, a ringing low-pass snapping shut with them; 220 ms */
    FX(ZAP) = { .p = { .osc = { O(SAW, 0.9f, 0.0f, 0.0f), O(PULSE, 0.8f, 0.0f, 0.0f) },
        .level = 0.57f, .attack_ms = 0.0f, .decay_ms = 240.0f, .cut = -0.6f, .res = 13, .mode = LOW, .drive = 1.0f,
        .env_oct = 4.0f, .env_ms = 55.0f, .slide_semi = 36.0f, .slide_ms = 26.0f, FX_HOME } },
    /* triangle and square up two octaves to the note; 160 ms */
    FX(CHIRP) = { .p = { .osc = { O(TRI, 1.0f, 0.0f, 0.0f), O(PULSE, 0.5f, 0.0f, 0.0f) },
        .level = 0.86f, .attack_ms = 1.0f, .decay_ms = 170.0f, .cut = 1.6f, .res = 6, .mode = LOW, .drive = 0.8f,
        .env_ms = 50.0f, .slide_semi = -24.0f, .slide_ms = 22.0f, FX_HOME } },
    /* a high-passed breath of noise after 5 ms of square; 40 ms */
    FX(TICK) = { .hit = 1, .d = { .body = { { OSC_PULSE, 5.0f, 1650.0f } }, BODY(0.60f, 14.0f, 0.0f, 5.0f),
        .noise = { { OSC_NOISE, 0.0f, 3000.0f } }, HISS(1.50f, 42.0f), FILTER(HIGH, 2.2f, 8, 0.0f, 8.0f) } },
    /* noise behind a low-pass that closes five octaves with a ring to it, a triangle falling two octaves; 1.2 s */
    FX(BURST) = { .hit = 1, .d = { .body = { { OSC_TRI, 0.0f, 50.0f } }, BODY(0.85f, 420.0f, 24.0f, 60.0f),
        .noise = { { OSC_NOISE, 0.0f, 2600.0f } }, HISS(0.90f, 1200.0f), FILTER(LOW, -1.5f, 7, 5.0f, 260.0f) } },
    /* noise and a saw through a ringing band that opens six octaves, two octaves up to the note; one bar */
    FX(RISER) = { .ride = { -24.0f, 0.0f, -3.0f, 3.0f, 0.03f, 1 },
        .p = { .osc = { O(SAW, 0.9f, 0.0f, 0.0f), O(NOISE, 0.8f, 36.0f, 0.0f) }, .level = 0.62f,
        .attack_ms = 0.0f, .decay_ms = 1000.0f, .sustain = 15, .res = 11, .mode = LOW | BAND, .drive = 1.0f, .env_ms = 50.0f,
        FX_HOME } },
    /* the same closing again, from an octave above onto the note; one bar */
    FX(FALL) = { .ride = { 12.0f, 0.0f, 3.0f, -3.0f, 0.03f, 0 },
        .p = { .osc = { O(SAW, 0.9f, 0.0f, 0.0f), O(NOISE, 0.8f, 36.0f, 0.0f) }, .level = 0.62f,
        .attack_ms = 0.0f, .decay_ms = 1000.0f, .sustain = 15, .res = 11, .mode = LOW | BAND, .drive = 1.0f, .env_ms = 50.0f,
        FX_HOME } },
    /* a saw torn back to its start by a silent oscillator on the note while it falls from two and a
     * half octaves above; 500 ms */
    FX(TEAR) = { .p = { .osc = { O(TRI, 0.0f, 0.0f, 0.0f), O(SYNC_SAW, 1.1f, 0.0f, 0.0f) },
        .level = 0.76f, .attack_ms = 0.0f, .decay_ms = 520.0f, .cut = 2.2f, .res = 5, .mode = LOW, .drive = 1.4f,
        .env_oct = 0.8f, .env_ms = 160.0f, .sync_semi = 30.0f, FX_HOME } },
    /* a triangle turned over by a silent one 8.6 semitones up, heard through a closing band; 1.0 s */
    FX(RING) = { .p = { .osc = { O(TRI, 0.0f, 8.6f, 0.0f), O(RING, 1.2f, 0.0f, 0.0f) },
        .level = 0.73f, .attack_ms = 0.0f, .decay_ms = 1050.0f, .cut = 0.4f, .res = 12, .mode = LOW | BAND, .drive = 1.0f,
        .env_oct = 2.5f, .env_ms = 180.0f, FX_HOME } }
};
#undef FX_HOME
