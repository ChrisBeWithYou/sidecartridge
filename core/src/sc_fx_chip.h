/* Effect sounds of the 8-bit engine, by hand. Included by sc_chip.c.
 * A row is two drum layers, whose pitch may follow the note, or a program (prog.gain above 0). */
static const chip_fx k_fx[SC_FX_ROWS] = {
    /* a quarter pulse falling three octaves onto the note, a tick of fast noise in front; 220 ms */
    FX(ZAP) = { .tuned = 1, .layer = {
        { DRUM_PULSE, 2, 0.57f,     1.0f,  7.00f,  20.0f,  220.0f,  0.0f, 0.0f },
        { DRUM_NOISE, 1, 0.16f, 55930.0f,  0.00f,  10.0f,    8.0f,  0.0f, 0.3f } } },
    /* the same pulse from two octaves below up to the note; 160 ms */
    FX(CHIRP) = { .tuned = 1, .layer = {
        { DRUM_PULSE, 1, 0.76f,     1.0f, -0.75f,  26.0f,  160.0f, 60.0f, 0.0f },
        { DRUM_OFF,   1, 0.00f,     0.0f,  0.00f,   1.0f,    0.0f,  0.0f, 0.0f } } },
    /* the short noise register and a splinter of pulse; 40 ms */
    FX(TICK) = { .layer = {
        { DRUM_METAL, 2, 0.40f, 55930.0f,  0.00f,  10.0f,   40.0f,  0.0f, 0.6f },
        { DRUM_PULSE, 1, 0.30f,  2093.0f,  0.00f,  10.0f,   12.0f,  0.0f, 0.0f } } },
    /* noise stepping down the chip's own clocks from 56 kHz to 880 Hz, a falling triangle under it; 1.2 s */
    FX(BURST) = { .layer = {
        { DRUM_STEPPED, 2, 0.34f, 880.0f, 62.56f, 260.0f, 1200.0f, 40.0f, 0.0f },
        { DRUM_TRI,   2, 0.43f,    55.0f,  2.00f,  70.0f,  300.0f, 20.0f, 0.0f } } },
    /* noise climbing the clocks and a pulse climbing two octaves to the note, both louder and louder; one bar */
    FX(RISER) = { .tuned = 2, .ride = { -24.0f, 0.0f, -6.0f, 0.0f, 0.03f, 1 }, .layer = {
        { DRUM_STEPPED, 1, 0.26f, 55930.0f, 0.0f,  10.0f,    0.0f,  0.0f, 0.2f },
        { DRUM_PULSE, 1, 0.36f,     1.0f,  0.00f,  10.0f,    0.0f,  0.0f, 0.0f } } },
    /* the same two the other way, down to 440 Hz of noise and onto the note; one bar */
    FX(FALL) = { .tuned = 2, .ride = { 24.0f, 0.0f, 7.0f, 0.0f, 0.03f, 0 }, .layer = {
        { DRUM_STEPPED, 1, 0.30f,  440.0f,  0.0f,  10.0f,    0.0f,  0.0f, 0.2f },
        { DRUM_PULSE, 1, 0.36f,     1.0f,  0.00f,  10.0f,    0.0f,  0.0f, 0.0f } } },
    /* one blip, a frame of thin pulse and then a wider one; a print runs the song's chord round and
     * round in them, thirty a second and fading */
    FX(SPARKLE) = { .prog = { .wave = WAVE_PULSE, .duty = { 0, 1 }, .duties = 2, .duty_ticks = 1, .arps = 1,
        .arp_ticks = 1, .step_ms = 4.0f, .release_ms = 10.0f, .slide_ms = 1.0f, .gain = 0.27f } },
    /* the short noise register in tune, thrown between two pitches a fifth apart thirty times a second; 350 ms */
    FX(RATTLE) = { .prog = { .wave = WAVE_METAL, .duties = 1, .duty_ticks = 1, .arp = { 0, 7 }, .arps = 2,
        .arp_ticks = 2, .arp_loop = 1, .step_ms = 22.0f, .release_ms = 10.0f, .slide_ms = 1.0f, .gain = 0.80f } }
};
