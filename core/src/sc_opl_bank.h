/* Bank patches and extra kits of the two-operator engine. Included by sc_opl.c. */
static const opl_patch k_bank[SC_VOICE_BANK_COUNT] = {
    /* Card piano: a hard hammer and a half wave for the string. */
    [SC_VOICE_INDEX(SC_VOICE_PIANO)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.06f, 0.0f }, 2.4f, 1.0f, 0.45f, 0.6f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.24f, 0.7f, 0.5f, 380.0f, 0.3f, 0.0f, 60.0f },
        { W_HALF, 1.0f, -1.5f, -4.0f, 0.651f, 0.0f, 0.8f, 340.0f, 0.42f, 0.9f, 34.0f },
        { W_SINE, 5.0f, 0.0f, 0.0f, 0.12f, 0.8f, 0.5f, 40.0f, 0.08f, 0.0f, 60.0f },
        { W_SINE, 1.0f, 1.5f, 5.0f, 0.4231f, 0.0f, 0.8f, 260.0f, 0.4f, 0.8f, 34.0f } } },
    /* Bark piano: a reed that barks when hit hard; Motion is its tremolo. */
    [SC_VOICE_INDEX(SC_VOICE_REED_EP)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.1f, 0.0f }, 2.4f, 1.0f, 0.2f, 0.5f, 0.0f, 0.0f, 0.5f, 0.0f, 1.0f, {
        { W_HALF, 1.0f, 0.0f, 0.0f, 0.26f, 0.9f, 1.0f, 240.0f, 0.4f, 0.0f, 60.0f },
        { W_SINE, 1.0f, -1.5f, -4.0f, 0.597f, 0.0f, 1.2f, 320.0f, 0.66f, 1.1f, 24.0f },
        { W_SINE, 3.0f, 0.0f, 0.0f, 0.1f, 0.9f, 1.0f, 110.0f, 0.2f, 0.0f, 60.0f },
        { W_HALF, 1.0f, 1.5f, 5.0f, 0.2442f, 0.0f, 1.2f, 280.0f, 0.55f, 1.0f, 24.0f } } },
    /* Clav: a quarter wave struck hard and damped at once. */
    [SC_VOICE_INDEX(SC_VOICE_CLAV)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.16f, 0.0f }, 2.4f, 1.0f, 0.3f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.34f, 0.6f, 0.5f, 170.0f, 0.4f, 0.0f, 10.0f },
        { W_QUARTER, 0.5f, -1.0f, -3.0f, 1.2094f, 0.0f, 0.5f, 220.0f, 0.42f, 0.5f, 9.0f },
        { W_SINE, 4.0f, 0.0f, 0.0f, 0.2f, 0.7f, 0.5f, 50.0f, 0.15f, 0.0f, 10.0f },
        { W_SINE, 1.0f, 1.0f, 4.0f, 0.7256f, 0.0f, 0.5f, 170.0f, 0.35f, 0.4f, 9.0f } } },
    /* Quill keys: plucked and thin, hardly cares how hard you play. */
    [SC_VOICE_INDEX(SC_VOICE_HARPSI)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.1f, 0.06f }, 2.4f, 1.0f, 0.4f, 0.9f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 3.0f, 0.0f, 0.0f, 0.22f, 0.15f, 0.5f, 420.0f, 0.45f, 0.0f, 60.0f },
        { W_HUMPS, 1.0f, -1.0f, -3.0f, 1.0998f, 0.0f, 0.5f, 400.0f, 0.48f, 0.7f, 28.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.2f, 0.15f, 0.5f, 280.0f, 0.4f, 0.0f, 60.0f },
        { W_QUARTER, 1.0f, 1.5f, 4.0f, 0.6721f, 0.0f, 0.5f, 280.0f, 0.42f, 0.6f, 28.0f } } },
    /* Card organ: four drawbars, each an operator of its own; Motion turns the rotor. */
    [SC_VOICE_INDEX(SC_VOICE_ORGAN)] = {
        { PAIR_ADD, PAIR_ADD }, 0, 60, { 0.0f, 0.0f }, 1.0f, 1.0f, 0.0f, 0.5f, 0.0f, 0.2f, 0.32f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, -0.5f, -5.0f, 0.3243f, 0.0f, 2.0f, 100.0f, 1.0f, 0.0f, 14.0f },
        { W_HALF, 1.0f, 0.5f, 5.0f, 0.248f, 0.0f, 2.0f, 100.0f, 1.0f, 0.0f, 14.0f },
        { W_SINE, 2.0f, 0.4f, 4.0f, 0.1908f, 0.0f, 2.0f, 100.0f, 1.0f, 0.0f, 14.0f },
        { W_SINE, 3.0f, 0.0f, 3.0f, 0.1622f, 0.0f, 2.0f, 100.0f, 1.0f, 0.0f, 14.0f } } },
    /* Click organ: two drawbars and a third harmonic that pings. */
    [SC_VOICE_INDEX(SC_VOICE_PERC_ORGAN)] = {
        { PAIR_ADD, PAIR_ADD }, 0, 60, { 0.0f, 0.0f }, 1.0f, 1.0f, 0.0f, 0.5f, 0.0f, 0.18f, 0.3f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, -0.5f, -5.0f, 0.3724f, 0.0f, 2.0f, 100.0f, 1.0f, 0.0f, 14.0f },
        { W_HALF, 1.0f, 0.5f, 5.0f, 0.1862f, 0.0f, 2.0f, 100.0f, 1.0f, 0.0f, 14.0f },
        { W_SINE, 3.0f, 0.0f, 0.0f, 0.3166f, 0.0f, 0.8f, 100.0f, 0.02f, 0.0f, 14.0f },
        { W_SINE, 2.0f, 0.4f, 4.0f, 0.149f, 0.0f, 2.0f, 100.0f, 1.0f, 0.0f, 14.0f } } },
    /* Squeezebox: two half waves that never quite agree. */
    [SC_VOICE_INDEX(SC_VOICE_SQUEEZE)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.1f, 0.08f }, 2.4f, 0.92f, 0.0f, 0.7f, 0.0f, 0.1f, 0.15f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.2f, 0.3f, 16.0f, 300.0f, 0.85f, 0.0f, 40.0f },
        { W_HALF, 1.0f, -7.0f, -5.0f, 0.5688f, 0.0f, 18.0f, 300.0f, 0.92f, 0.0f, 34.0f },
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.14f, 0.3f, 16.0f, 300.0f, 0.85f, 0.0f, 40.0f },
        { W_HALF, 1.0f, 7.0f, 5.0f, 0.5688f, 0.0f, 22.0f, 300.0f, 0.92f, 0.0f, 34.0f } } },
    /* Vibes: a soft mallet on metal; Motion opens the fans. */
    [SC_VOICE_INDEX(SC_VOICE_VIBES)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.0f, 0.0f }, 2.4f, 1.0f, 0.4f, 0.5f, 0.0f, 0.0f, 0.6f, 0.0f, 1.0f, {
        { W_SINE, 4.0f, 0.0f, 0.0f, 0.06f, 0.8f, 0.5f, 60.0f, 0.1f, 0.0f, 90.0f },
        { W_SINE, 1.0f, -1.0f, -3.0f, 0.4859f, 0.0f, 1.2f, 700.0f, 0.6f, 1.3f, 70.0f },
        { W_SINE, 3.0f, 0.0f, 0.0f, 0.05f, 0.8f, 0.5f, 30.0f, 0.0f, 0.0f, 90.0f },
        { W_SINE, 4.0f, 1.0f, 3.0f, 0.1401f, 0.0f, 0.8f, 220.0f, 0.12f, 0.8f, 60.0f } } },
    /* Marimba: a wooden bar with a short knock. */
    [SC_VOICE_INDEX(SC_VOICE_MARIMBA)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.0f, 0.0f }, 2.4f, 1.0f, 0.5f, 0.7f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 4.0f, 0.0f, 0.0f, 0.14f, 0.8f, 0.5f, 24.0f, 0.0f, 0.0f, 50.0f },
        { W_SINE, 1.0f, 0.0f, -3.0f, 0.8197f, 0.0f, 0.8f, 150.0f, 0.2f, 0.28f, 60.0f },
        { W_SINE, 3.0f, 0.0f, 0.0f, 0.14f, 0.8f, 0.5f, 12.0f, 0.0f, 0.0f, 50.0f },
        { W_SINE, 4.0f, 0.0f, 3.0f, 0.2459f, 0.0f, 0.5f, 34.0f, 0.0f, 0.2f, 40.0f } } },
    /* Card bells: small bells: a clash that clears to a pure tone. */
    [SC_VOICE_INDEX(SC_VOICE_BELLS)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.0f, 0.0f }, 2.4f, 1.0f, 0.4f, 0.7f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 3.5f, 0.0f, 0.0f, 0.26f, 0.6f, 0.5f, 240.0f, 0.12f, 0.0f, 150.0f },
        { W_SINE, 1.0f, -1.0f, -4.0f, 0.5143f, 0.0f, 0.5f, 480.0f, 0.42f, 1.1f, 85.0f },
        { W_SINE, 5.5f, 0.0f, 0.0f, 0.14f, 0.7f, 0.5f, 110.0f, 0.05f, 0.0f, 150.0f },
        { W_SINE, 4.0f, 1.0f, 4.0f, 0.1677f, 0.0f, 0.5f, 220.0f, 0.18f, 0.8f, 75.0f } } },
    /* Nylon gtr: a finger on a soft string. */
    [SC_VOICE_INDEX(SC_VOICE_NYLON)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.04f, 0.0f }, 2.4f, 1.0f, 0.4f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 3.0f, 0.0f, 0.0f, 0.14f, 0.7f, 0.5f, 55.0f, 0.08f, 0.0f, 60.0f },
        { W_SINE, 1.0f, -1.0f, -4.0f, 0.5692f, 0.0f, 1.0f, 280.0f, 0.4f, 0.6f, 44.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.16f, 0.5f, 0.5f, 220.0f, 0.3f, 0.0f, 60.0f },
        { W_HALF, 1.0f, 1.5f, 4.0f, 0.2981f, 0.0f, 1.0f, 240.0f, 0.36f, 0.6f, 44.0f } } },
    /* Steel gtr: a pick on wound strings. */
    [SC_VOICE_INDEX(SC_VOICE_STEEL)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.12f, 0.06f }, 2.4f, 1.0f, 0.4f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 3.0f, 0.0f, 0.0f, 0.2f, 0.7f, 0.5f, 130.0f, 0.22f, 0.0f, 60.0f },
        { W_HALF, 1.0f, -1.5f, -4.0f, 0.5893f, 0.0f, 0.6f, 320.0f, 0.43f, 0.8f, 40.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.28f, 0.5f, 0.5f, 240.0f, 0.38f, 0.0f, 60.0f },
        { W_SINE, 1.0f, 1.5f, 4.0f, 0.491f, 0.0f, 0.6f, 280.0f, 0.4f, 0.8f, 40.0f } } },
    /* Muted gtr: the palm on the strings: a tick and a thud. */
    [SC_VOICE_INDEX(SC_VOICE_MUTED)] = {
        { PAIR_FM, PAIR_NONE }, 0, 60, { 0.12f, 0.0f }, 2.4f, 1.0f, 0.3f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.34f, 0.7f, 0.5f, 32.0f, 0.06f, 0.0f, 12.0f },
        { W_HALF, 1.0f, 0.0f, 0.0f, 2.0354f, 0.0f, 0.5f, 50.0f, 0.15f, 0.16f, 12.0f }, NO_OP, NO_OP } },
    /* Twang gtr: a bridge pickup with a metal edge; Motion wobbles. */
    [SC_VOICE_INDEX(SC_VOICE_TWANG)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.14f, 0.0f }, 2.4f, 1.0f, 0.3f, 0.6f, 0.0f, 0.18f, 0.5f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.34f, 0.6f, 0.5f, 220.0f, 0.4f, 0.0f, 60.0f },
        { W_HALF, 1.0f, -2.0f, -4.0f, 0.5706f, 0.0f, 0.6f, 400.0f, 0.48f, 1.0f, 34.0f },
        { W_SINE, 4.0f, 0.0f, 0.0f, 0.18f, 0.7f, 0.5f, 90.0f, 0.2f, 0.0f, 60.0f },
        { W_SINE, 1.0f, 2.0f, 4.0f, 0.4438f, 0.0f, 0.6f, 340.0f, 0.42f, 0.9f, 34.0f } } },
    /* Buzz gtr: feedback for an amplifier: dense and hardly falling. */
    [SC_VOICE_INDEX(SC_VOICE_DRIVE)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.26f, 0.2f }, 1.7f, 0.95f, 0.1f, 0.8f, 0.0f, 0.2f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.5f, 0.2f, 1.0f, 500.0f, 0.85f, 0.0f, 25.0f },
        { W_HALF, 1.0f, -3.0f, -5.0f, 0.8419f, 0.0f, 1.0f, 400.0f, 0.86f, 1.6f, 22.0f },
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.34f, 0.2f, 1.0f, 500.0f, 0.8f, 0.0f, 25.0f },
        { W_SINE, 0.5f, 3.0f, 5.0f, 0.5318f, 0.0f, 1.0f, 400.0f, 0.84f, 1.6f, 22.0f } } },
    /* Banjo: a hard pick and a thin head, gone quickly. */
    [SC_VOICE_INDEX(SC_VOICE_BANJO)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.14f, 0.0f }, 2.4f, 1.0f, 0.5f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 4.0f, 0.0f, 0.0f, 0.24f, 0.5f, 0.5f, 80.0f, 0.15f, 0.0f, 25.0f },
        { W_HALF, 1.0f, -1.0f, -3.0f, 1.0076f, 0.0f, 0.5f, 110.0f, 0.26f, 0.32f, 22.0f },
        { W_SINE, 3.0f, 0.0f, 0.0f, 0.24f, 0.5f, 0.5f, 50.0f, 0.1f, 0.0f, 25.0f },
        { W_SINE, 2.0f, 1.0f, 3.0f, 0.6364f, 0.0f, 0.5f, 76.0f, 0.18f, 0.26f, 22.0f } } },
    /* Harp: a round pluck that rings on. */
    [SC_VOICE_INDEX(SC_VOICE_HARP)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.0f, 0.0f }, 2.4f, 1.0f, 0.45f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.12f, 0.6f, 0.5f, 100.0f, 0.12f, 0.0f, 150.0f },
        { W_SINE, 1.0f, -1.0f, -4.0f, 0.4952f, 0.0f, 1.0f, 480.0f, 0.43f, 1.1f, 90.0f },
        { W_SINE, 5.0f, 0.0f, 0.0f, 0.07f, 0.7f, 0.5f, 30.0f, 0.0f, 0.0f, 150.0f },
        { W_HALF, 2.0f, 1.0f, 4.0f, 0.1341f, 0.0f, 0.8f, 240.0f, 0.22f, 0.8f, 80.0f } } },
    /* Silk zither: a sharp plectrum; the pitch settles from above. */
    [SC_VOICE_INDEX(SC_VOICE_KOTO)] = {
        { PAIR_FM, PAIR_FM }, 0xF, 60, { 0.1f, 0.0f }, 2.4f, 1.0f, 0.45f, 0.5f, 0.0f, 0.3f, 0.0f, 0.03f, 28.0f, {
        { W_SINE, 3.0f, 0.0f, 0.0f, 0.28f, 0.6f, 0.5f, 120.0f, 0.12f, 0.0f, 60.0f },
        { W_HUMPS, 1.0f, -1.0f, -3.0f, 0.6505f, 0.0f, 0.5f, 250.0f, 0.34f, 0.7f, 70.0f },
        { W_SINE, 5.0f, 0.0f, 0.0f, 0.2f, 0.7f, 0.5f, 45.0f, 0.08f, 0.0f, 60.0f },
        { W_SINE, 1.0f, 2.0f, 4.0f, 0.4027f, 0.0f, 0.5f, 160.0f, 0.28f, 0.6f, 70.0f } } },
    /* Card hit: one bright chord, shut before the next 16th. */
    [SC_VOICE_INDEX(SC_VOICE_STAB)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.22f, 0.14f }, 2.4f, 1.0f, 0.1f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.46f, 0.5f, 0.5f, 80.0f, 0.22f, 0.0f, 14.0f },
        { W_HALF, 1.0f, -4.0f, -5.0f, 0.6804f, 0.0f, 0.6f, 130.0f, 0.34f, 0.35f, 14.0f },
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.34f, 0.5f, 0.5f, 70.0f, 0.2f, 0.0f, 14.0f },
        { W_SINE, 1.0f, 4.0f, 5.0f, 0.5508f, 0.0f, 0.6f, 120.0f, 0.32f, 0.35f, 14.0f } } },
    /* String card: a bright string machine out of four operators. */
    [SC_VOICE_INDEX(SC_VOICE_STRINGS)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.18f, 0.18f }, 2.4f, 0.9f, 0.0f, 0.7f, 0.0f, 0.2f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.32f, 0.3f, 60.0f, 900.0f, 0.85f, 0.0f, 110.0f },
        { W_SINE, 1.0f, -7.0f, -6.0f, 0.3844f, 0.0f, 40.0f, 900.0f, 0.92f, 2.3f, 85.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.32f, 0.3f, 80.0f, 900.0f, 0.85f, 0.0f, 110.0f },
        { W_HALF, 1.0f, 7.0f, 6.0f, 0.3203f, 0.0f, 52.0f, 900.0f, 0.92f, 2.3f, 85.0f } } },
    /* Slow card: opens over a second and hardly moves. */
    [SC_VOICE_INDEX(SC_VOICE_PAD)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.06f, 0.06f }, 2.4f, 1.0f, 0.0f, 0.6f, 0.0f, 0.12f, 0.25f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.2f, 0.2f, 900.0f, 900.0f, 0.8f, 0.0f, 220.0f },
        { W_HALF, 1.0f, -4.0f, -7.0f, 0.2675f, 0.0f, 170.0f, 900.0f, 0.95f, 0.0f, 180.0f },
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.13f, 0.2f, 1200.0f, 900.0f, 0.8f, 0.0f, 220.0f },
        { W_SINE, 1.0f, 4.0f, 7.0f, 0.2675f, 0.0f, 210.0f, 900.0f, 0.95f, 0.0f, 180.0f } } },
    /* Ooh card: a mouth nearly closed: two humps that beat. */
    [SC_VOICE_INDEX(SC_VOICE_CHOIR)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.0f, 0.0f }, 2.0f, 1.0f, 0.0f, 0.7f, 0.05f, 0.2f, 0.15f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.1f, 0.2f, 120.0f, 900.0f, 0.9f, 0.0f, 130.0f },
        { W_HUMPS, 0.5f, -6.0f, -6.0f, 0.1663f, 0.0f, 80.0f, 900.0f, 0.95f, 0.0f, 110.0f },
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.07f, 0.2f, 160.0f, 900.0f, 0.9f, 0.0f, 130.0f },
        { W_SINE, 1.0f, 6.0f, 6.0f, 0.2943f, 0.0f, 95.0f, 900.0f, 0.95f, 0.0f, 110.0f } } },
    /* Card brass: horns: the edge arrives just after the note. */
    [SC_VOICE_INDEX(SC_VOICE_BRASS)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.14f, 0.12f }, 2.4f, 0.85f, 0.1f, 0.7f, 0.0f, 0.2f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.44f, 0.6f, 34.0f, 240.0f, 0.58f, 0.0f, 40.0f },
        { W_SINE, 1.0f, -4.0f, -5.0f, 0.4076f, 0.0f, 11.0f, 300.0f, 0.85f, 3.0f, 30.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.36f, 0.6f, 44.0f, 240.0f, 0.58f, 0.0f, 40.0f },
        { W_HALF, 1.0f, 4.0f, 5.0f, 0.3433f, 0.0f, 15.0f, 300.0f, 0.85f, 3.0f, 30.0f } } },
    /* Solo trumpet: one bright horn with a late vibrato. */
    [SC_VOICE_INDEX(SC_VOICE_TRUMPET)] = {
        { PAIR_FM, PAIR_NONE }, 0, 67, { 0.18f, 0.0f }, 2.4f, 1.0f, 0.0f, 0.5f, 0.1f, 0.4f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.42f, 0.5f, 28.0f, 300.0f, 0.75f, 0.0f, 35.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.7752f, 0.0f, 9.0f, 300.0f, 0.88f, 3.0f, 30.0f }, NO_OP, NO_OP } },
    /* Reed solo: a buzzing reed somewhere near a tenor. */
    [SC_VOICE_INDEX(SC_VOICE_SAX)] = {
        { PAIR_FM, PAIR_NONE }, 0, 62, { 0.2f, 0.0f }, 2.4f, 1.0f, 0.0f, 0.6f, 0.1f, 0.4f, 0.0f, 0.0f, 1.0f, {
        { W_HALF, 1.0f, 0.0f, 0.0f, 0.36f, 0.5f, 16.0f, 260.0f, 0.75f, 0.0f, 35.0f },
        { W_HALF, 1.0f, 0.0f, 0.0f, 1.1465f, 0.0f, 12.0f, 300.0f, 0.88f, 3.0f, 32.0f }, NO_OP, NO_OP } },
    /* Flute: nearly pure, a breath at the front. */
    [SC_VOICE_INDEX(SC_VOICE_FLUTE)] = {
        { PAIR_FM, PAIR_FM }, 0, 72, { 0.0f, 0.0f }, 2.4f, 1.0f, 0.0f, 0.5f, 0.1f, 0.35f, 0.2f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.06f, 0.5f, 30.0f, 200.0f, 0.8f, 0.0f, 45.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.5283f, 0.0f, 30.0f, 300.0f, 0.92f, 0.0f, 44.0f },
        { W_SINE, 5.3f, 0.0f, 0.0f, 0.24f, 0.5f, 2.0f, 40.0f, 0.03f, 0.0f, 45.0f },
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.0672f, 0.0f, 20.0f, 150.0f, 0.55f, 0.0f, 40.0f } } },
    /* Clarinet: hollow: odd harmonics only. */
    [SC_VOICE_INDEX(SC_VOICE_CLARINET)] = {
        { PAIR_FM, PAIR_NONE }, 0, 64, { 0.0f, 0.0f }, 2.4f, 1.0f, 0.0f, 0.5f, 0.03f, 0.35f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.24f, 0.5f, 28.0f, 300.0f, 0.85f, 0.0f, 40.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.4096f, 0.0f, 18.0f, 300.0f, 0.95f, 0.0f, 34.0f }, NO_OP, NO_OP } },
    /* Fiddle: one edgy string, always a little vibrato. */
    [SC_VOICE_INDEX(SC_VOICE_FIDDLE)] = {
        { PAIR_FM, PAIR_NONE }, 0, 69, { 0.24f, 0.0f }, 2.4f, 1.0f, 0.0f, 0.6f, 0.13f, 0.35f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.4f, 0.4f, 34.0f, 400.0f, 0.85f, 0.0f, 45.0f },
        { W_HALF, 1.0f, 0.0f, 0.0f, 1.2243f, 0.0f, 32.0f, 400.0f, 0.92f, 4.0f, 40.0f }, NO_OP, NO_OP } },
    /* Finger bass: a warm string with some growl in it. */
    [SC_VOICE_INDEX(SC_VOICE_FINGER)] = {
        { PAIR_FM, PAIR_NONE }, 0xF, 36, { 0.1f, 0.0f }, 2.4f, 1.0f, 0.2f, 0.4f, 0.0f, 0.1f, 0.0f, 0.1f, 6.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.24f, 0.7f, 0.5f, 200.0f, 0.42f, 0.0f, 25.0f },
        { W_HALF, 1.0f, 0.0f, 0.0f, 1.5852f, 0.0f, 1.5f, 260.0f, 0.64f, 1.1f, 18.0f }, NO_OP, NO_OP } },
    /* Pick bass: a click and then a wire. */
    [SC_VOICE_INDEX(SC_VOICE_PICK)] = {
        { PAIR_FM, PAIR_FM }, 0xF, 36, { 0.16f, 0.0f }, 2.4f, 1.0f, 0.2f, 0.4f, 0.0f, 0.1f, 0.0f, 0.1f, 4.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.34f, 0.5f, 0.5f, 300.0f, 0.5f, 0.0f, 25.0f },
        { W_HALF, 1.0f, 0.0f, 0.0f, 1.5033f, 0.0f, 0.7f, 300.0f, 0.68f, 1.3f, 16.0f },
        { W_SINE, 5.0f, 0.0f, 0.0f, 0.26f, 0.7f, 0.5f, 14.0f, 0.0f, 0.0f, 25.0f },
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.3644f, 0.0f, 0.5f, 70.0f, 0.15f, 0.8f, 16.0f } } },
    /* Slap bass: thumb and pop, scooped in the middle. */
    [SC_VOICE_INDEX(SC_VOICE_SLAP)] = {
        { PAIR_FM, PAIR_FM }, 0xF, 36, { 0.08f, 0.0f }, 2.4f, 1.0f, 0.2f, 0.4f, 0.0f, 0.1f, 0.0f, 0.15f, 5.0f, {
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.34f, 0.8f, 0.5f, 110.0f, 0.3f, 0.0f, 20.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.7317f, 0.0f, 0.5f, 170.0f, 0.55f, 0.8f, 14.0f },
        { W_SINE, 7.0f, 0.0f, 0.0f, 0.26f, 0.8f, 0.5f, 14.0f, 0.0f, 0.0f, 20.0f },
        { W_QUARTER, 1.0f, 0.0f, 0.0f, 0.2032f, 0.0f, 0.5f, 60.0f, 0.1f, 0.5f, 14.0f } } },
    /* Upright: a big box: a thump, and it falls away. */
    [SC_VOICE_INDEX(SC_VOICE_UPRIGHT)] = {
        { PAIR_FM, PAIR_NONE }, 0xF, 36, { 0.03f, 0.0f }, 2.4f, 1.0f, 0.2f, 0.4f, 0.0f, 0.1f, 0.0f, 0.16f, 11.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.2f, 0.6f, 0.5f, 90.0f, 0.25f, 0.0f, 40.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.9339f, 0.0f, 2.0f, 230.0f, 0.48f, 0.55f, 30.0f }, NO_OP, NO_OP } },
    /* Sub bass: almost a sine, with an edge for small speakers. */
    [SC_VOICE_INDEX(SC_VOICE_SUB)] = {
        { PAIR_FM, PAIR_NONE }, 0, 36, { 0.0f, 0.0f }, 2.4f, 1.0f, 0.2f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.09f, 0.4f, 1.0f, 140.0f, 0.55f, 0.0f, 25.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.6735f, 0.0f, 3.0f, 200.0f, 0.92f, 4.0f, 20.0f }, NO_OP, NO_OP } },
    /* Rubber bass: opens and shuts on every note. */
    [SC_VOICE_INDEX(SC_VOICE_SYNTH_BASS)] = {
        { PAIR_FM, PAIR_NONE }, 0, 36, { 0.3f, 0.0f }, 2.4f, 1.0f, 0.2f, 0.45f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.48f, 0.5f, 1.5f, 110.0f, 0.18f, 0.0f, 18.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.8976f, 0.0f, 1.0f, 260.0f, 0.75f, 2.0f, 15.0f }, NO_OP, NO_OP } },
    /* Hollow lead: a square drawn with one operator, rounded by none. */
    [SC_VOICE_INDEX(SC_VOICE_SQUARE)] = {
        { PAIR_FM, PAIR_NONE }, 0, 67, { 0.0f, 0.0f }, 2.4f, 1.0f, 0.0f, 0.5f, 0.1f, 0.45f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.05f, 0.3f, 2.0f, 300.0f, 0.85f, 0.0f, 35.0f },
        { W_SQUARE, 1.0f, 0.0f, 0.0f, 0.3933f, 0.0f, 3.0f, 300.0f, 0.9f, 3.0f, 28.0f }, NO_OP, NO_OP } },
    /* Saw lead: a sine that feeds on itself until it is a saw. */
    [SC_VOICE_INDEX(SC_VOICE_SAW)] = {
        { PAIR_FM, PAIR_NONE }, 0, 67, { 0.18f, 0.0f }, 2.4f, 0.9f, 0.0f, 0.6f, 0.08f, 0.45f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.42f, 0.3f, 2.0f, 400.0f, 0.85f, 0.0f, 35.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.7433f, 0.0f, 3.0f, 300.0f, 0.9f, 3.0f, 28.0f }, NO_OP, NO_OP } },
    /* Whistle: a sine that sings. */
    [SC_VOICE_INDEX(SC_VOICE_WHISTLE)] = {
        { PAIR_FM, PAIR_NONE }, 0, 79, { 0.0f, 0.0f }, 2.4f, 1.0f, 0.0f, 0.5f, 0.18f, 0.4f, 0.15f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.03f, 0.5f, 20.0f, 200.0f, 0.7f, 0.0f, 40.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.5106f, 0.0f, 18.0f, 300.0f, 0.95f, 0.0f, 36.0f }, NO_OP, NO_OP } },
    /* Octaves: a pluck and its octave, side by side. */
    [SC_VOICE_INDEX(SC_VOICE_OCTAVE)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.08f, 0.0f }, 2.4f, 1.0f, 0.3f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.26f, 0.5f, 0.5f, 90.0f, 0.18f, 0.0f, 24.0f },
        { W_HALF, 1.0f, -1.0f, -4.0f, 0.9259f, 0.0f, 0.5f, 150.0f, 0.3f, 0.45f, 22.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.22f, 0.5f, 0.5f, 80.0f, 0.15f, 0.0f, 24.0f },
        { W_SINE, 2.0f, 1.0f, 4.0f, 0.6944f, 0.0f, 0.5f, 130.0f, 0.28f, 0.42f, 22.0f } } },
    /* Glass bow: a thin pad an octave of it above the note. */
    [SC_VOICE_INDEX(SC_VOICE_THIN_STRINGS)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.14f, 0.12f }, 2.4f, 1.0f, 0.0f, 0.5f, 0.0f, 0.2f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.36f, 0.2f, 80.0f, 1800.0f, 0.75f, 0.0f, 150.0f },
        { W_SINE, 1.0f, -2.0f, -6.0f, 0.2915f, 0.0f, 60.0f, 1800.0f, 0.85f, 4.0f, 90.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.34f, 0.2f, 110.0f, 1800.0f, 0.75f, 0.0f, 150.0f },
        { W_TWICE, 1.0f, 1.5f, 6.0f, 0.3332f, 0.0f, 80.0f, 1800.0f, 0.85f, 4.0f, 90.0f } } },
    /* Grit bass: a growl that stays: feedback under a half wave. */
    [SC_VOICE_INDEX(SC_VOICE_GRIT_BASS)] = {
        { PAIR_FM, PAIR_NONE }, 0, 36, { 0.36f, 0.0f }, 1.5f, 1.0f, 0.2f, 0.2f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.8f, 0.3f, 0.5f, 400.0f, 0.55f, 0.0f, 20.0f },
        { W_HALF, 1.0f, 0.0f, 0.0f, 1.8603f, 0.0f, 0.8f, 700.0f, 0.72f, 3.0f, 14.0f }, NO_OP, NO_OP } },
    /* Log drum: a hollow log: the knock and a short round note. */
    [SC_VOICE_INDEX(SC_VOICE_LOG_MALLET)] = {
        { PAIR_FM, PAIR_FM }, 0xF, 60, { 0.1f, 0.0f }, 2.4f, 1.0f, 0.25f, 0.3f, 0.0f, 0.1f, 0.0f, 0.06f, 6.0f, {
        { W_SINE, 5.0f, 0.0f, 0.0f, 0.4f, 0.5f, 0.5f, 14.0f, 0.0f, 0.0f, 50.0f },
        { W_SINE, 1.0f, 0.0f, -3.0f, 0.6826f, 0.0f, 0.5f, 190.0f, 0.05f, 0.3f, 50.0f },
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.1f, 0.5f, 0.5f, 30.0f, 0.0f, 0.0f, 40.0f },
        { W_TWICE, 1.0f, 0.0f, 3.0f, 0.182f, 0.0f, 0.5f, 60.0f, 0.0f, 0.0f, 40.0f } } },
    /* Two cards: both pairs wide open and a little apart. */
    [SC_VOICE_INDEX(SC_VOICE_POLY_SYNTH)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.18f, 0.16f }, 2.4f, 1.0f, 0.05f, 0.6f, 0.0f, 0.15f, 0.2f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.38f, 0.4f, 6.0f, 500.0f, 0.55f, 0.0f, 60.0f },
        { W_SINE, 1.0f, -6.0f, -6.0f, 0.4308f, 0.0f, 5.0f, 600.0f, 0.82f, 2.4f, 50.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.34f, 0.4f, 8.0f, 500.0f, 0.5f, 0.0f, 60.0f },
        { W_SINE, 1.0f, 6.0f, 6.0f, 0.4308f, 0.0f, 6.0f, 600.0f, 0.82f, 2.4f, 50.0f } } },
    /* Spike bass: a spike of a wave with a second one just beside it. */
    [SC_VOICE_INDEX(SC_VOICE_GROWL_BASS)] = {
        { PAIR_FM, PAIR_FM }, 0, 36, { 0.0f, 0.0f }, 2.0f, 1.0f, 0.2f, 0.4f, 0.0f, 0.15f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 0.5f, 0.0f, 0.0f, 0.22f, 0.4f, 0.5f, 260.0f, 0.35f, 0.0f, 20.0f },
        { W_SPIKE, 1.0f, -5.0f, -5.0f, 1.1486f, 0.0f, 0.8f, 400.0f, 0.75f, 2.0f, 15.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.12f, 0.4f, 0.5f, 200.0f, 0.3f, 0.0f, 20.0f },
        { W_HALF, 1.0f, 5.0f, 5.0f, 0.9571f, 0.0f, 0.8f, 400.0f, 0.72f, 2.0f, 15.0f } } },
    /* Snap bass: the thumb: wide open and shut again at once. */
    [SC_VOICE_INDEX(SC_VOICE_SNAP_BASS)] = {
        { PAIR_FM, PAIR_NONE }, 0xF, 36, { 0.16f, 0.0f }, 1.7f, 1.0f, 0.2f, 0.2f, 0.0f, 0.1f, 0.0f, 0.1f, 4.0f, {
        { W_SINE, 3.0f, 0.0f, 0.0f, 0.62f, 0.35f, 0.5f, 42.0f, 0.14f, 1.5f, 20.0f },
        { W_HALF, 1.0f, 0.0f, 0.0f, 1.4692f, 0.0f, 0.5f, 300.0f, 0.42f, 1.5f, 12.0f }, NO_OP, NO_OP } },
    /* Bounce bass: elastic: wide open, then a round tone. */
    [SC_VOICE_INDEX(SC_VOICE_BOUNCE_BASS)] = {
        { PAIR_FM, PAIR_NONE }, 0, 36, { 0.24f, 0.0f }, 1.7f, 1.0f, 0.2f, 0.2f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 0.5f, 0.0f, 0.0f, 0.9f, 0.35f, 0.5f, 90.0f, 0.06f, 2.0f, 18.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.8149f, 0.0f, 1.0f, 600.0f, 0.6f, 3.0f, 14.0f }, NO_OP, NO_OP } },
    /* Chime keys: a soft key with a glass edge that rings. */
    [SC_VOICE_INDEX(SC_VOICE_GLASS_KEYS)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.03f, 0.0f }, 2.4f, 1.0f, 0.25f, 0.4f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.16f, 0.6f, 0.5f, 500.0f, 0.25f, 0.0f, 60.0f },
        { W_SINE, 1.0f, -2.0f, -5.0f, 0.3979f, 0.0f, 1.0f, 520.0f, 0.5f, 1.2f, 34.0f },
        { W_SINE, 9.0f, 0.0f, 0.0f, 0.2f, 0.6f, 0.5f, 110.0f, 0.08f, 0.0f, 60.0f },
        { W_SINE, 1.0f, 2.0f, 6.0f, 0.3031f, 0.0f, 0.8f, 420.0f, 0.45f, 1.1f, 34.0f } } },
    /* Bite brass: two horns with teeth that stay out. */
    [SC_VOICE_INDEX(SC_VOICE_BITE_BRASS)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.24f, 0.2f }, 1.8f, 0.8f, 0.1f, 0.4f, 0.0f, 0.2f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.62f, 0.4f, 22.0f, 500.0f, 0.75f, 0.0f, 40.0f },
        { W_SINE, 1.0f, -3.0f, -5.0f, 0.4162f, 0.0f, 9.0f, 900.0f, 0.8f, 4.0f, 28.0f },
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.46f, 0.4f, 32.0f, 500.0f, 0.7f, 0.0f, 40.0f },
        { W_SINE, 1.0f, 3.0f, 5.0f, 0.4162f, 0.0f, 13.0f, 900.0f, 0.8f, 4.0f, 28.0f } } },
    /* Iron bell: a bent bell that rings and beats. */
    [SC_VOICE_INDEX(SC_VOICE_METAL_BELL)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.05f, 0.0f }, 2.4f, 1.0f, 0.3f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 3.5f, 0.0f, 0.0f, 0.42f, 0.4f, 0.5f, 420.0f, 0.15f, 1.2f, 220.0f },
        { W_SINE, 1.0f, -2.0f, -4.0f, 0.5006f, 0.0f, 0.5f, 340.0f, 0.35f, 0.9f, 110.0f },
        { W_HALF, 1.41f, 0.0f, 0.0f, 0.3f, 0.4f, 0.5f, 260.0f, 0.1f, 0.9f, 220.0f },
        { W_SINE, 2.0f, 2.0f, 4.0f, 0.273f, 0.0f, 0.5f, 300.0f, 0.3f, 0.9f, 100.0f } } },
    /* Scream lead: pushed past its limit. */
    [SC_VOICE_INDEX(SC_VOICE_SCREAM_LEAD)] = {
        { PAIR_FM, PAIR_NONE }, 0, 67, { 0.38f, 0.0f }, 1.4f, 1.0f, 0.0f, 0.3f, 0.1f, 0.45f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.9f, 0.3f, 1.0f, 1800.0f, 0.71f, 0.0f, 26.0f },
        { W_HALF, 1.0f, 0.0f, 0.0f, 1.019f, 0.0f, 2.0f, 3000.0f, 0.8f, 5.0f, 24.0f }, NO_OP, NO_OP } },
    /* Pipe box: odd pipes only, and a breath of air in front. */
    [SC_VOICE_INDEX(SC_VOICE_HOLLOW_ORGAN)] = {
        { PAIR_FM, PAIR_ADD }, 0, 60, { 0.1f, 0.0f }, 1.6f, 1.0f, 0.0f, 0.5f, 0.0f, 0.14f, 0.2f, 0.0f, 1.0f, {
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.16f, 0.3f, 1.0f, 900.0f, 0.9f, 0.0f, 20.0f },
        { W_SINE, 1.0f, -0.8f, -4.0f, 0.3418f, 0.0f, 5.0f, 900.0f, 1.0f, 0.0f, 22.0f },
        { W_SINE, 3.0f, 0.8f, 4.0f, 0.1628f, 0.0f, 4.0f, 900.0f, 1.0f, 0.0f, 20.0f },
        { W_SINE, 5.0f, 0.0f, 0.0f, 0.0814f, 0.0f, 3.0f, 900.0f, 1.0f, 0.0f, 18.0f } } },
    /* Wire pluck: a wire pulled hard: the edge sweeps down as it rings. */
    [SC_VOICE_INDEX(SC_VOICE_TWANG_PLUCK)] = {
        { PAIR_FM, PAIR_NONE }, 0, 60, { 0.1f, 0.0f }, 2.4f, 1.0f, 0.3f, 0.4f, 0.0f, 0.18f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.85f, 0.35f, 0.5f, 130.0f, 0.12f, 1.0f, 28.0f },
        { W_HALF, 1.0f, 0.0f, 0.0f, 1.3761f, 0.0f, 0.5f, 223.0f, 0.35f, 0.6f, 28.0f }, NO_OP, NO_OP } },
    /* Tin can: a struck can with something loose in it. */
    [SC_VOICE_INDEX(SC_VOICE_TIN_BUZZ)] = {
        { PAIR_FM, PAIR_FM }, 0, 60, { 0.3f, 0.0f }, 2.4f, 1.0f, 0.35f, 0.6f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { W_ABS, 2.7f, 0.0f, 0.0f, 0.4f, 0.4f, 0.5f, 120.0f, 0.1f, 0.6f, 60.0f },
        { W_SINE, 1.0f, -1.0f, -3.0f, 0.6375f, 0.0f, 0.5f, 180.0f, 0.25f, 0.5f, 50.0f },
        { W_SINE, 7.1f, 0.0f, 0.0f, 0.24f, 0.5f, 0.5f, 40.0f, 0.02f, 0.0f, 60.0f },
        { W_SQUARE, 2.0f, 1.0f, 3.0f, 0.1449f, 0.0f, 0.5f, 60.0f, 0.08f, 0.4f, 40.0f } } },
    /* Chord arp: a whole chord out of one hollow voice. */
    [SC_VOICE_INDEX(SC_VOICE_ARP_CHORD)] = {
        { PAIR_FM, PAIR_NONE }, 0, 60, { 0.06f, 0.0f }, 2.0f, 1.0f, 0.0f, 0.3f, 0.0f, 0.2f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.24f, 0.4f, 1.0f, 260.0f, 0.7f, 0.0f, 22.0f },
        { W_HALF, 1.0f, 0.0f, 0.0f, 0.9003f, 0.0f, 2.0f, 600.0f, 0.85f, 2.5f, 22.0f }, NO_OP, NO_OP } },
    /* Chapel: tall pipes with an octave on top, slow to speak. */
    [SC_VOICE_INDEX(SC_VOICE_PIPE_ORGAN)] = {
        { PAIR_FM, PAIR_ADD }, 0, 60, { 0.05f, 0.0f }, 1.8f, 1.0f, 0.0f, 0.5f, 0.0f, 0.05f, 0.0f, 0.0f, 1.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.12f, 0.2f, 14.0f, 900.0f, 0.9f, 0.0f, 90.0f },
        { W_HALF, 1.0f, -1.5f, -4.0f, 0.4567f, 0.0f, 14.0f, 900.0f, 1.0f, 0.0f, 75.0f },
        { W_SINE, 2.0f, 1.5f, 4.0f, 0.314f, 0.0f, 16.0f, 900.0f, 1.0f, 0.0f, 75.0f },
        { W_SINE, 4.0f, 0.0f, 3.0f, 0.1998f, 0.0f, 18.0f, 900.0f, 1.0f, 0.0f, 75.0f } } },
    /* Mouth harp: one reed, nasal, with a late shake. */
    [SC_VOICE_INDEX(SC_VOICE_HARMONICA)] = {
        { PAIR_FM, PAIR_NONE }, 0, 67, { 0.14f, 0.0f }, 2.4f, 0.95f, 0.0f, 0.6f, 0.04f, 0.4f, 0.3f, 0.0f, 1.0f, {
        { W_HALF, 2.0f, 0.0f, 0.0f, 0.2f, 0.4f, 18.0f, 260.0f, 0.8f, 0.0f, 34.0f },
        { W_HALF, 1.0f, 0.0f, 0.0f, 0.8962f, 0.0f, 12.0f, 300.0f, 0.92f, 4.0f, 30.0f }, NO_OP, NO_OP } },
    /* Steel pan: a dented drum that sings an octave up as it opens. */
    [SC_VOICE_INDEX(SC_VOICE_STEEL_PAN)] = {
        { PAIR_FM, PAIR_FM }, 0xF, 60, { 0.0f, 0.0f }, 2.4f, 1.0f, 0.3f, 0.6f, 0.0f, 0.1f, 0.0f, 0.02f, 20.0f, {
        { W_SINE, 1.0f, 0.0f, 0.0f, 0.22f, 0.6f, 4.0f, 160.0f, 0.3f, 0.0f, 90.0f },
        { W_SINE, 1.0f, -1.5f, -4.0f, 0.5376f, 0.0f, 1.5f, 260.0f, 0.28f, 0.7f, 80.0f },
        { W_SINE, 2.0f, 0.0f, 0.0f, 0.14f, 0.6f, 8.0f, 120.0f, 0.1f, 0.0f, 90.0f },
        { W_SINE, 2.0f, 1.5f, 4.0f, 0.2932f, 0.0f, 3.0f, 200.0f, 0.2f, 0.6f, 70.0f } } }
};

static const opl_patch k_kits[SC_KIT_BANKED][SC_BAND_DV_COUNT] = {
    [SC_KIT_TIGHT] = {
        [SC_BAND_DV_KICK] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 3.0f, 13.0f), {
            HIT(W_SINE, 2600.0f, 0.6f, 4.0f), HIT(W_SINE, 1900.0f, 0.1718f, 4.0f),
            HIT(W_SINE, 56.0f, 0.16f, 20.0f), HIT(W_SINE, 56.0f, 0.9965f, 52.0f) } },
        [SC_BAND_DV_SNARE] = { KIT(PAIR_SNARE, PAIR_FM, 0xC, 1.4f, 0.0f, 0.6f, 9.0f), {
            HIT(W_SINE, 240.0f, 0.0f, 1.0f), HIT(W_SINE, 240.0f, 0.3922f, 26.0f),
            HIT(W_SINE, 395.0f, 0.18f, 16.0f), HIT(W_SINE, 222.0f, 0.7381f, 24.0f) } },
        [SC_BAND_DV_XSTICK] = { KIT(PAIR_FM, PAIR_FM, 0xC, 1.2f, 0.0f, 0.4f, 4.0f), {
            HIT(W_SINE, 5200.0f, 0.6f, 2.48f), HIT(W_HALF, 4300.0f, 0.1626f, 1.86f),
            HIT(W_SINE, 2417.0f, 0.22f, 4.34f), HIT(W_SINE, 860.0f, 0.5692f, 5.58f) } },
        [SC_BAND_DV_HH_CLOSED] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1480.0f, 0.0f, 1.0f), HIT(W_SINE, 1130.0f, 0.3409f, 8.68f),
            HIT(W_SINE, 5347.0f, 0.6f, 24.8f), HIT(W_SINE, 8713.0f, 0.3501f, 5.58f) } },
        [SC_BAND_DV_HH_OPEN] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1480.0f, 0.0f, 1.0f), HIT(W_SINE, 1130.0f, 0.3696f, 52.7f),
            HIT(W_SINE, 5347.0f, 0.6f, 186.0f), HIT(W_SINE, 8713.0f, 0.3786f, 40.3f) } },
        [SC_BAND_DV_HH_PEDAL] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1060.0f, 0.0f, 1.0f), HIT(W_SINE, 820.0f, 0.2406f, 6.2f),
            HIT(W_SINE, 3923.0f, 0.5f, 18.6f), HIT(W_SINE, 6100.0f, 0.1961f, 4.34f) } },
        [SC_BAND_DV_RIDE] = { KIT(PAIR_CYM, PAIR_FM, 0x0, 1.4f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 1910.0f, 0.0f, 1.0f), HIT(W_SINE, 1370.0f, 0.2474f, 27.9f),
            HIT(W_SINE, 3571.0f, 0.45f, 124.0f), HIT(W_SINE, 7919.0f, 0.3481f, 58.9f) } },
        [SC_BAND_DV_CRASH] = { KIT(PAIR_CYM, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1630.0f, 0.0f, 1.0f), HIT(W_SINE, 1190.0f, 0.5154f, 95.0f),
            HIT(W_SINE, 4211.0f, 0.7f, 250.0f), HIT(W_SINE, 9239.0f, 0.405f, 75.0f) } },
        [SC_BAND_DV_TOM_LOW] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.9f, 38.0f), {
            HIT(W_SINE, 1500.0f, 0.6f, 4.96f), HIT(W_SINE, 1100.0f, 0.1139f, 4.34f),
            HIT(W_SINE, 123.0f, 0.13f, 27.9f), HIT(W_SINE, 82.0f, 1.0144f, 54.188f) } },
        [SC_BAND_DV_TOM_MID] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.9f, 34.0f), {
            HIT(W_SINE, 1700.0f, 0.6f, 4.96f), HIT(W_SINE, 1300.0f, 0.1127f, 4.34f),
            HIT(W_SINE, 174.0f, 0.13f, 24.8f), HIT(W_SINE, 116.0f, 1.004f, 47.926f) } },
        [SC_BAND_DV_TOM_HI] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.9f, 30.0f), {
            HIT(W_SINE, 1900.0f, 0.6f, 4.96f), HIT(W_SINE, 1500.0f, 0.1127f, 4.34f),
            HIT(W_SINE, 246.0f, 0.13f, 21.7f), HIT(W_SINE, 164.0f, 1.004f, 42.222f) } },
        [SC_BAND_DV_TOM_FLOOR] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.9f, 42.0f), {
            HIT(W_SINE, 1300.0f, 0.6f, 4.96f), HIT(W_SINE, 950.0f, 0.1123f, 4.34f),
            HIT(W_SINE, 93.0f, 0.13f, 31.0f), HIT(W_SINE, 62.0f, 1.0311f, 62.744f) } }
    },
    [SC_KIT_MACHINE] = {
        [SC_BAND_DV_KICK] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.2f, 0.0f, 2.2f, 24.0f), {
            HIT(W_SINE, 900.0f, 0.3f, 4.0f), HIT(W_SINE, 700.0f, 0.0352f, 4.0f),
            HIT(W_SINE, 46.0f, 0.05f, 60.0f), HIT(W_SINE, 46.0f, 0.6799f, 190.0f) } },
        [SC_BAND_DV_SNARE] = { KIT(PAIR_SNARE, PAIR_FM, 0xC, 1.5f, 0.0f, 0.35f, 14.0f), {
            HIT(W_SINE, 240.0f, 0.0f, 1.0f), HIT(W_SINE, 240.0f, 0.2405f, 60.0f),
            HIT(W_SINE, 330.0f, 0.05f, 30.0f), HIT(W_SINE, 178.0f, 0.6465f, 55.0f) } },
        [SC_BAND_DV_XSTICK] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.1f, 0.0f, 0.15f, 4.0f), {
            HIT(W_SINE, 3400.0f, 0.3f, 6.0f), HIT(W_HALF, 2470.0f, 0.3001f, 12.0f),
            HIT(W_SINE, 1667.0f, 0.1f, 8.0f), HIT(W_SINE, 1667.0f, 0.3751f, 11.0f) } },
        [SC_BAND_DV_HH_CLOSED] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.0f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1480.0f, 0.0f, 1.0f), HIT(W_SINE, 1130.0f, 0.1963f, 18.0f),
            HIT(W_SINE, 4100.0f, 0.9f, 40.0f), HIT(W_SINE, 8020.0f, 0.2771f, 14.0f) } },
        [SC_BAND_DV_HH_OPEN] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.0f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1480.0f, 0.0f, 1.0f), HIT(W_SINE, 1130.0f, 0.2197f, 110.0f),
            HIT(W_SINE, 4100.0f, 0.9f, 400.0f), HIT(W_SINE, 8020.0f, 0.3006f, 90.0f) } },
        [SC_BAND_DV_HH_PEDAL] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.0f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1060.0f, 0.0f, 1.0f), HIT(W_SINE, 820.0f, 0.1487f, 12.0f),
            HIT(W_SINE, 3600.0f, 0.8f, 40.0f), HIT(W_SINE, 6900.0f, 0.1831f, 9.0f) } },
        [SC_BAND_DV_RIDE] = { KIT(PAIR_FM, PAIR_FM, 0x0, 0.1f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 845.0f, 0.22f, 60.0f), HIT(W_SQUARE, 540.0f, 0.1825f, 70.0f),
            HIT(W_SINE, 1230.0f, 0.2f, 40.0f), HIT(W_SQUARE, 800.0f, 0.1825f, 60.0f) } },
        [SC_BAND_DV_CRASH] = { KIT(PAIR_CYM, PAIR_FM, 0x0, 1.2f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1630.0f, 0.0f, 1.0f), HIT(W_SINE, 1190.0f, 0.3767f, 230.0f),
            HIT(W_SINE, 4211.0f, 0.9f, 600.0f), HIT(W_SINE, 6239.0f, 0.3917f, 190.0f) } },
        [SC_BAND_DV_TOM_LOW] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.3f, 0.0f, 0.7f, 45.0f), {
            HIT(W_SINE, 700.0f, 0.2f, 6.0f), HIT(W_SINE, 600.0f, 0.0415f, 6.0f),
            HIT(W_SINE, 92.0f, 0.04f, 60.0f), HIT(W_SINE, 92.0f, 0.8299f, 120.0f) } },
        [SC_BAND_DV_TOM_MID] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.3f, 0.0f, 0.7f, 45.0f), {
            HIT(W_SINE, 700.0f, 0.2f, 6.0f), HIT(W_SINE, 600.0f, 0.0419f, 6.0f),
            HIT(W_SINE, 128.0f, 0.04f, 60.0f), HIT(W_SINE, 128.0f, 0.8375f, 105.0f) } },
        [SC_BAND_DV_TOM_HI] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.3f, 0.0f, 0.7f, 45.0f), {
            HIT(W_SINE, 700.0f, 0.2f, 6.0f), HIT(W_SINE, 600.0f, 0.0423f, 6.0f),
            HIT(W_SINE, 178.0f, 0.04f, 60.0f), HIT(W_SINE, 178.0f, 0.8453f, 90.0f) } },
        [SC_BAND_DV_TOM_FLOOR] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.3f, 0.0f, 0.7f, 45.0f), {
            HIT(W_SINE, 700.0f, 0.2f, 6.0f), HIT(W_SINE, 600.0f, 0.0416f, 6.0f),
            HIT(W_SINE, 70.0f, 0.04f, 60.0f), HIT(W_SINE, 70.0f, 0.8318f, 140.0f) } }
    },
    [SC_KIT_BRUSH] = {
        [SC_BAND_DV_KICK] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.5f, 0.0f, 1.6f, 22.0f), {
            HIT(W_SINE, 700.0f, 0.4f, 6.0f), HIT(W_SINE, 500.0f, 0.0364f, 6.0f),
            HIT(W_SINE, 54.0f, 0.08f, 30.0f), HIT(W_SINE, 54.0f, 0.8015f, 70.0f) } },
        [SC_BAND_DV_SNARE] = { KIT(PAIR_SNARE, PAIR_FM, 0x0, 1.6f, 0.0f, 0.2f, 10.0f), {
            HIT(W_SINE, 240.0f, 0.0f, 1.0f), HIT(W_SINE, 240.0f, 0.3482f, 70.0f),
            HIT(W_SINE, 2900.0f, 1.1f, 150.0f), HIT(W_SINE, 1900.0f, 0.2247f, 40.0f) } },
        [SC_BAND_DV_XSTICK] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.8f, 0.0f, 0.2f, 4.0f), {
            HIT(W_SINE, 3000.0f, 0.4f, 4.0f), HIT(W_HALF, 2500.0f, 0.0963f, 4.0f),
            HIT(W_SINE, 1300.0f, 0.15f, 6.0f), HIT(W_SINE, 560.0f, 0.3466f, 12.0f) } },
        [SC_BAND_DV_HH_CLOSED] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1480.0f, 0.0f, 1.0f), HIT(W_SINE, 1130.0f, 0.2519f, 22.0f),
            HIT(W_SINE, 4700.0f, 0.6f, 40.0f), HIT(W_SINE, 7600.0f, 0.168f, 12.0f) } },
        [SC_BAND_DV_HH_OPEN] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1480.0f, 0.0f, 1.0f), HIT(W_SINE, 1130.0f, 0.3175f, 72.25f),
            HIT(W_SINE, 5347.0f, 0.6f, 255.0f), HIT(W_SINE, 8713.0f, 0.3253f, 55.25f) } },
        [SC_BAND_DV_HH_PEDAL] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1060.0f, 0.0f, 1.0f), HIT(W_SINE, 820.0f, 0.2103f, 8.5f),
            HIT(W_SINE, 3923.0f, 0.5f, 25.5f), HIT(W_SINE, 6100.0f, 0.1714f, 5.95f) } },
        [SC_BAND_DV_RIDE] = { KIT(PAIR_CYM, PAIR_FM, 0x0, 1.2f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 1910.0f, 0.0f, 1.0f), HIT(W_SINE, 1370.0f, 0.125f, 60.0f),
            HIT(W_SINE, 2871.0f, 0.4f, 260.0f), HIT(W_SINE, 6119.0f, 0.2273f, 150.0f) } },
        [SC_BAND_DV_CRASH] = { KIT(PAIR_CYM, PAIR_FM, 0x0, 1.5f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1630.0f, 0.0f, 1.0f), HIT(W_SINE, 1190.0f, 0.4991f, 161.5f),
            HIT(W_SINE, 4211.0f, 0.7f, 425.0f), HIT(W_SINE, 9239.0f, 0.3921f, 127.5f) } },
        [SC_BAND_DV_TOM_LOW] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.9f, 38.0f), {
            HIT(W_SINE, 1500.0f, 0.6f, 6.8f), HIT(W_SINE, 1100.0f, 0.1131f, 5.95f),
            HIT(W_SINE, 123.0f, 0.13f, 38.25f), HIT(W_SINE, 82.0f, 1.0075f, 74.29f) } },
        [SC_BAND_DV_TOM_MID] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.9f, 34.0f), {
            HIT(W_SINE, 1700.0f, 0.6f, 6.8f), HIT(W_SINE, 1300.0f, 0.1124f, 5.95f),
            HIT(W_SINE, 174.0f, 0.13f, 34.0f), HIT(W_SINE, 116.0f, 1.0017f, 65.705f) } },
        [SC_BAND_DV_TOM_HI] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.9f, 30.0f), {
            HIT(W_SINE, 1900.0f, 0.6f, 6.8f), HIT(W_SINE, 1500.0f, 0.1127f, 5.95f),
            HIT(W_SINE, 246.0f, 0.13f, 29.75f), HIT(W_SINE, 164.0f, 1.004f, 57.885f) } },
        [SC_BAND_DV_TOM_FLOOR] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.9f, 0.0f, 0.9f, 42.0f), {
            HIT(W_SINE, 1300.0f, 0.6f, 6.8f), HIT(W_SINE, 950.0f, 0.1131f, 5.95f),
            HIT(W_SINE, 93.0f, 0.13f, 42.5f), HIT(W_SINE, 62.0f, 1.0383f, 86.02f) } }
    },
    [SC_KIT_HAND] = {
        [SC_BAND_DV_KICK] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.5f, 0.0f, 0.8f, 14.0f), {
            HIT(W_SINE, 1200.0f, 0.4f, 4.0f), HIT(W_SINE, 420.0f, 0.0987f, 5.0f),
            HIT(W_SINE, 98.0f, 0.12f, 30.0f), HIT(W_SINE, 65.0f, 1.0368f, 70.0f) } },
        [SC_BAND_DV_SNARE] = { KIT(PAIR_FM, PAIR_FM, 0xC, 1.2f, 0.0f, 0.5f, 6.0f), {
            HIT(W_SINE, 3300.0f, 1.0f, 20.0f), HIT(W_SINE, 2500.0f, 0.4318f, 12.0f),
            HIT(W_SINE, 640.0f, 0.3f, 12.0f), HIT(W_SINE, 330.0f, 0.7437f, 26.0f) } },
        [SC_BAND_DV_XSTICK] = { KIT(PAIR_FM, PAIR_FM, 0x0, 0.0f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 6200.0f, 0.05f, 3.0f), HIT(W_HALF, 2500.0f, 0.3816f, 14.0f),
            HIT(W_SINE, 6200.0f, 0.05f, 3.0f), HIT(W_SINE, 2520.0f, 0.229f, 10.0f) } },
        [SC_BAND_DV_HH_CLOSED] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.6f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1480.0f, 0.0f, 1.0f), HIT(W_SINE, 1130.0f, 0.1888f, 20.0f),
            HIT(W_SINE, 7300.0f, 1.2f, 60.0f), HIT(W_SINE, 8300.0f, 0.277f, 16.0f) } },
        [SC_BAND_DV_HH_OPEN] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.6f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1480.0f, 0.0f, 1.0f), HIT(W_SINE, 1130.0f, 0.2806f, 60.0f),
            HIT(W_SINE, 7300.0f, 1.2f, 200.0f), HIT(W_SINE, 8300.0f, 0.4209f, 50.0f) } },
        [SC_BAND_DV_HH_PEDAL] = { KIT(PAIR_HAT, PAIR_FM, 0x0, 1.6f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1060.0f, 0.0f, 1.0f), HIT(W_SINE, 820.0f, 0.1282f, 14.0f),
            HIT(W_SINE, 6300.0f, 1.1f, 60.0f), HIT(W_SINE, 7000.0f, 0.1865f, 12.0f) } },
        [SC_BAND_DV_RIDE] = { KIT(PAIR_FM, PAIR_FM, 0x0, 0.1f, 0.0f, 0.0f, 1.0f), {
            HIT(W_SINE, 1175.0f, 0.25f, 50.0f), HIT(W_SQUARE, 735.0f, 0.2104f, 60.0f),
            HIT(W_SINE, 1720.0f, 0.25f, 35.0f), HIT(W_SQUARE, 1100.0f, 0.178f, 50.0f) } },
        [SC_BAND_DV_CRASH] = { KIT(PAIR_CYM, PAIR_FM, 0x0, 1.3f, 1.3f, 0.0f, 1.0f), {
            HIT(W_SINE, 1630.0f, 0.0f, 1.0f), HIT(W_SINE, 1190.0f, 0.2775f, 160.0f),
            HIT(W_SINE, 6211.0f, 0.8f, 500.0f), HIT(W_SINE, 7439.0f, 0.4317f, 140.0f) } },
        [SC_BAND_DV_TOM_LOW] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.6f, 0.0f, 0.22f, 12.0f), {
            HIT(W_SINE, 1700.0f, 0.4f, 4.0f), HIT(W_SINE, 1100.0f, 0.1229f, 5.0f),
            HIT(W_SINE, 285.0f, 0.1f, 18.0f), HIT(W_SINE, 190.0f, 1.004f, 62.0f) } },
        [SC_BAND_DV_TOM_MID] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.6f, 0.0f, 0.22f, 12.0f), {
            HIT(W_SINE, 1700.0f, 0.4f, 4.0f), HIT(W_SINE, 1100.0f, 0.1211f, 5.0f),
            HIT(W_SINE, 375.0f, 0.1f, 18.0f), HIT(W_SINE, 250.0f, 0.9891f, 55.0f) } },
        [SC_BAND_DV_TOM_HI] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.6f, 0.0f, 0.22f, 12.0f), {
            HIT(W_SINE, 1700.0f, 0.4f, 4.0f), HIT(W_SINE, 1100.0f, 0.1215f, 5.0f),
            HIT(W_SINE, 495.0f, 0.1f, 18.0f), HIT(W_SINE, 330.0f, 0.9925f, 46.0f) } },
        [SC_BAND_DV_TOM_FLOOR] = { KIT(PAIR_FM, PAIR_FM, 0xC, 0.6f, 0.0f, 0.22f, 12.0f), {
            HIT(W_SINE, 1700.0f, 0.4f, 4.0f), HIT(W_SINE, 1100.0f, 0.1229f, 5.0f),
            HIT(W_SINE, 225.0f, 0.1f, 18.0f), HIT(W_SINE, 150.0f, 1.004f, 78.0f) } }
    }
};
