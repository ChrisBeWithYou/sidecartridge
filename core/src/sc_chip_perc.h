/* 8-bit engine: clap and hand percussion, for its own kit and the four of the bank. Part of sc_chip.c;
 * the fields are those of k_kit. Everything is one of the generator's own sources: claps and shakers are
 * its noise with the volume written again (sc_perc.c), bells and claves two or one of its pulses at a
 * quarter duty, congas its triangle falling a little. */

/* What a table entry is worth against the kit's snare; measured, see tests/test_perc.c. */
static const float k_perc_level[SC_PERC_KITS][SC_PERC_VOICES] = {
    { 1.38f, 0.614f, 1.32f, 0.724f, 0.715f, 1.03f, 1.24f, 0.642f },
    { 1.61f, 0.795f, 1.55f, 0.799f, 0.799f, 1.28f, 1.45f, 0.776f },
    { 1.24f, 0.594f, 0.884f, 0.594f, 0.609f, 0.768f, 0.999f, 0.589f },
    { 1.05f, 0.481f, 0.526f, 0.539f, 0.520f, 0.938f, 1.08f, 0.547f },
    { 1.23f, 0.574f, 1.16f, 0.587f, 0.607f, 0.870f, 1.03f, 0.561f }
};

#define NO_LAYER { DRUM_OFF, 1, 0.0f, 0.0f, 0.00f, 1.0f, 0.0f, 0.0f, 0.0f }

/* clap, shaker, cowbell, conga high, low and slap, clave, tambourine */
static const drum_layer_def k_perc[SC_PERC_KITS][SC_PERC_VOICES][DRUM_LAYERS] = {
    { /* own: three people, a small bell, skins with a little finger noise */
        { { DRUM_NOISE, 3, 0.36f, 13983.0f, 0.00f, 20.0f, 170.0f, 0.0f, 0.60f },
          { DRUM_NOISE, 2, 0.26f,  7046.0f, 0.00f, 20.0f,  70.0f, 0.0f, 0.45f } },
        { { DRUM_NOISE, 2, 0.22f, 55930.0f, 0.00f, 15.0f,  45.0f, 0.0f, 0.70f }, NO_LAYER },
        { { DRUM_PULSE, 3, 0.24f,   587.0f, 0.00f, 10.0f, 240.0f, 4.0f, 0.0f },
          { DRUM_PULSE, 3, 0.20f,   871.0f, 0.00f, 10.0f, 190.0f, 4.0f, 0.0f } },
        { { DRUM_TRI,   2, 0.60f,   262.0f, 0.22f, 12.0f, 200.0f, 6.0f, 0.0f },
          { DRUM_NOISE, 1, 0.12f, 11186.0f, 0.00f, 10.0f,  10.0f, 0.0f, 0.4f } },
        { { DRUM_TRI,   2, 0.66f,   175.0f, 0.22f, 14.0f, 250.0f, 8.0f, 0.0f },
          { DRUM_NOISE, 1, 0.10f,  8860.0f, 0.00f, 10.0f,  10.0f, 0.0f, 0.3f } },
        { { DRUM_TRI,   2, 0.34f,   392.0f, 0.40f,  8.0f,  60.0f, 0.0f, 0.0f },
          { DRUM_NOISE, 2, 0.34f, 18643.0f, 0.00f, 10.0f,  55.0f, 0.0f, 0.55f } },
        { { DRUM_PULSE, 2, 0.40f,  2350.0f, 0.00f,  4.0f,  70.0f, 4.0f, 0.0f }, NO_LAYER },
        { { DRUM_METAL, 2, 0.20f, 55930.0f, 0.00f, 15.0f, 170.0f, 0.0f, 0.75f },
          { DRUM_NOISE, 2, 0.14f, 55930.0f, 0.00f, 15.0f,  80.0f, 0.0f, 0.75f } } },
    { /* tight: the same people close to the wall, everything damped */
        { { DRUM_NOISE, 2, 0.38f, 18643.0f, 0.00f, 20.0f,  80.0f, 0.0f, 0.60f },
          { DRUM_NOISE, 2, 0.24f,  8860.0f, 0.00f, 20.0f,  40.0f, 0.0f, 0.45f } },
        { { DRUM_NOISE, 2, 0.22f, 55930.0f, 0.00f, 15.0f,  28.0f, 0.0f, 0.75f }, NO_LAYER },
        { { DRUM_PULSE, 3, 0.24f,   622.0f, 0.00f, 10.0f, 110.0f, 4.0f, 0.0f },
          { DRUM_PULSE, 3, 0.20f,   923.0f, 0.00f, 10.0f,  80.0f, 4.0f, 0.0f } },
        { { DRUM_TRI,   2, 0.60f,   294.0f, 0.25f, 10.0f, 120.0f, 4.0f, 0.0f },
          { DRUM_NOISE, 1, 0.12f, 13983.0f, 0.00f, 10.0f,  10.0f, 0.0f, 0.4f } },
        { { DRUM_TRI,   2, 0.66f,   196.0f, 0.25f, 12.0f, 150.0f, 4.0f, 0.0f },
          { DRUM_NOISE, 1, 0.10f,  8860.0f, 0.00f, 10.0f,  10.0f, 0.0f, 0.3f } },
        { { DRUM_TRI,   2, 0.30f,   440.0f, 0.40f,  6.0f,  40.0f, 0.0f, 0.0f },
          { DRUM_NOISE, 2, 0.34f, 27965.0f, 0.00f, 10.0f,  35.0f, 0.0f, 0.60f } },
        { { DRUM_PULSE, 2, 0.40f,  2637.0f, 0.00f,  4.0f,  45.0f, 4.0f, 0.0f }, NO_LAYER },
        { { DRUM_METAL, 2, 0.20f, 55930.0f, 0.00f, 15.0f,  90.0f, 0.0f, 0.80f },
          { DRUM_NOISE, 2, 0.14f, 55930.0f, 0.00f, 15.0f,  40.0f, 0.0f, 0.80f } } },
    { /* machine: even bursts and pure tones, no skin and no fingers */
        { { DRUM_NOISE, 3, 0.40f, 13983.0f, 0.00f, 20.0f, 260.0f, 0.0f, 0.65f }, NO_LAYER },
        { { DRUM_NOISE, 1, 0.20f, 55930.0f, 0.00f, 15.0f,  30.0f, 0.0f, 0.80f }, NO_LAYER },
        { { DRUM_PULSE, 3, 0.26f,   554.0f, 0.00f, 10.0f, 320.0f, 8.0f, 0.0f },
          { DRUM_PULSE, 3, 0.24f,   830.0f, 0.00f, 10.0f, 320.0f, 8.0f, 0.0f } },
        { { DRUM_TRI,   2, 0.62f,   330.0f, 0.05f, 10.0f, 170.0f, 8.0f, 0.0f }, NO_LAYER },
        { { DRUM_TRI,   2, 0.66f,   208.0f, 0.05f, 10.0f, 210.0f, 8.0f, 0.0f }, NO_LAYER },
        { { DRUM_TRI,   1, 0.50f,   415.0f, 0.05f, 10.0f,  50.0f, 0.0f, 0.0f },
          { DRUM_METAL, 1, 0.14f, 27965.0f, 0.00f, 10.0f,  20.0f, 0.0f, 0.50f } },
        { { DRUM_PULSE, 1, 0.40f,  2489.0f, 0.00f,  4.0f,  36.0f, 8.0f, 0.0f }, NO_LAYER },
        { { DRUM_METAL, 1, 0.22f, 55930.0f, 0.00f, 15.0f,  90.0f, 0.0f, 0.80f }, NO_LAYER } },
    { /* brush: stand-ins; a brush laid down for the clap, everything else played with the finger tips */
        { { DRUM_NOISE, 2, 0.28f, 27965.0f, 0.00f, 20.0f, 130.0f, 0.0f, 0.45f }, NO_LAYER },
        { { DRUM_NOISE, 2, 0.18f, 27965.0f, 0.00f, 15.0f,  55.0f, 0.0f, 0.65f }, NO_LAYER },
        { { DRUM_TRI,   3, 0.40f,   587.0f, 0.00f, 10.0f, 110.0f, 0.0f, 0.0f },
          { DRUM_PULSE, 3, 0.08f,   871.0f, 0.00f, 10.0f,  60.0f, 0.0f, 0.0f } },
        { { DRUM_TRI,   2, 0.52f,   247.0f, 0.15f, 12.0f, 160.0f, 0.0f, 0.0f }, NO_LAYER },
        { { DRUM_TRI,   2, 0.58f,   165.0f, 0.15f, 14.0f, 200.0f, 0.0f, 0.0f }, NO_LAYER },
        { { DRUM_TRI,   2, 0.30f,   349.0f, 0.30f,  8.0f,  50.0f, 0.0f, 0.0f },
          { DRUM_NOISE, 2, 0.20f, 13983.0f, 0.00f, 10.0f,  40.0f, 0.0f, 0.45f } },
        { { DRUM_PULSE, 3, 0.36f,  1976.0f, 0.00f,  4.0f,  60.0f, 0.0f, 0.0f }, NO_LAYER },
        { { DRUM_METAL, 3, 0.18f, 55930.0f, 0.00f, 15.0f, 150.0f, 0.0f, 0.75f }, NO_LAYER } },
    { /* hand: the players in front, skins ring longer */
        { { DRUM_NOISE, 3, 0.36f, 11186.0f, 0.00f, 20.0f, 190.0f, 0.0f, 0.60f },
          { DRUM_NOISE, 2, 0.30f,  7046.0f, 0.00f, 20.0f,  90.0f, 0.0f, 0.45f } },
        { { DRUM_NOISE, 2, 0.22f, 27965.0f, 0.00f, 15.0f,  60.0f, 0.0f, 0.70f }, NO_LAYER },
        { { DRUM_PULSE, 3, 0.24f,   523.0f, 0.00f, 10.0f, 270.0f, 4.0f, 0.0f },
          { DRUM_PULSE, 3, 0.18f,   784.0f, 0.00f, 10.0f, 180.0f, 4.0f, 0.0f } },
        { { DRUM_TRI,   2, 0.62f,   247.0f, 0.28f, 14.0f, 270.0f, 8.0f, 0.0f },
          { DRUM_NOISE, 1, 0.14f,  8860.0f, 0.00f, 10.0f,  12.0f, 0.0f, 0.4f } },
        { { DRUM_TRI,   2, 0.68f,   165.0f, 0.28f, 16.0f, 330.0f, 10.0f, 0.0f },
          { DRUM_NOISE, 1, 0.12f,  7046.0f, 0.00f, 10.0f,  12.0f, 0.0f, 0.3f } },
        { { DRUM_TRI,   2, 0.38f,   370.0f, 0.45f,  8.0f,  80.0f, 0.0f, 0.0f },
          { DRUM_NOISE, 2, 0.34f, 13983.0f, 0.00f, 10.0f,  70.0f, 0.0f, 0.55f } },
        { { DRUM_PULSE, 2, 0.40f,  2093.0f, 0.00f,  4.0f,  90.0f, 4.0f, 0.0f }, NO_LAYER },
        { { DRUM_METAL, 2, 0.20f, 55930.0f, 0.00f, 15.0f, 220.0f, 0.0f, 0.70f },
          { DRUM_NOISE, 2, 0.14f, 27965.0f, 0.00f, 15.0f, 100.0f, 0.0f, 0.75f } } }
};
#undef NO_LAYER
