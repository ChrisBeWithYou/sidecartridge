/* Bank patches and extra kits of the FM engine. Included by sc_fm.c after k_kit. */
static const fm_patch k_bank[SC_VOICE_BANK_COUNT] = {
    /* FM piano: hammer knock over two strings that thin out as they ring. */
    [SC_VOICE_INDEX(SC_VOICE_PIANO)] = {
        ALG_PAIRS, 0, 60, 0.05f, 0.3f, 1.45f, 0.45f, 0.6f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.24f, 0.7f, 0.5f, 420.0f, 0.3f, 0.0f, 60.0f },
        { 1.0f, 0.0f, -5.0f, 0.5173f, 0.0f, 1.0f, 380.0f, 0.45f, 0.9f, 35.0f },
        { 5.0f, 0.0f, 0.0f, 0.11f, 0.8f, 0.5f, 45.0f, 0.1f, 0.0f, 60.0f },
        { 1.0f, 2.0f, 6.0f, 0.3202f, 0.0f, 1.0f, 260.0f, 0.4f, 0.8f, 35.0f } } },
    /* Reed piano: hollow reed that barks when hit hard; Motion is its tremolo. */
    [SC_VOICE_INDEX(SC_VOICE_REED_EP)] = {
        ALG_PAIRS, 0, 60, 0.06f, 0.3f, 1.1f, 0.2f, 0.5f, 0.0f, 0.0f, 0.5f, 0.0f, 1.0f, {
        { 2.0f, 0.0f, 0.0f, 0.15f, 0.9f, 1.0f, 260.0f, 0.45f, 0.0f, 60.0f },
        { 1.0f, 0.0f, -4.0f, 0.4048f, 0.0f, 1.5f, 320.0f, 0.7f, 1.1f, 24.0f },
        { 3.0f, 0.0f, 0.0f, 0.1f, 0.9f, 1.0f, 120.0f, 0.25f, 0.0f, 60.0f },
        { 1.0f, 2.0f, 5.0f, 0.1799f, 0.0f, 1.5f, 300.0f, 0.6f, 1.0f, 24.0f } } },
    /* Clav: struck string, thin and percussive, damped at once. */
    [SC_VOICE_INDEX(SC_VOICE_CLAV)] = {
        ALG_PAIRS, 0, 60, 0.16f, 0.3f, 1.35f, 0.3f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 2.0f, 0.0f, 0.0f, 0.34f, 0.6f, 0.5f, 190.0f, 0.45f, 0.0f, 10.0f },
        { 1.0f, 0.0f, -4.0f, 0.4664f, 0.0f, 0.5f, 240.0f, 0.45f, 0.5f, 9.0f },
        { 5.0f, 0.0f, 0.0f, 0.18f, 0.7f, 0.5f, 60.0f, 0.25f, 0.0f, 10.0f },
        { 1.0f, 1.0f, 4.0f, 0.2887f, 0.0f, 0.5f, 180.0f, 0.35f, 0.4f, 9.0f } } },
    /* Harpsichord: plucked, bright, hardly cares how hard you play. */
    [SC_VOICE_INDEX(SC_VOICE_HARPSI)] = {
        ALG_PAIRS, 0, 60, 0.12f, 0.3f, 1.0f, 0.4f, 0.9f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.29f, 0.15f, 0.5f, 500.0f, 0.55f, 0.0f, 60.0f },
        { 1.0f, 0.0f, -3.0f, 0.5845f, 0.0f, 0.5f, 420.0f, 0.5f, 0.7f, 30.0f },
        { 3.0f, 0.0f, 0.0f, 0.2f, 0.15f, 0.5f, 300.0f, 0.45f, 0.0f, 60.0f },
        { 2.0f, 1.5f, 4.0f, 0.3384f, 0.0f, 0.5f, 300.0f, 0.45f, 0.6f, 30.0f } } },
    /* Drawbars: three drawbars, a touch of growl; Motion turns the rotor. */
    [SC_VOICE_INDEX(SC_VOICE_ORGAN)] = {
        ALG_FAN, 0, 60, 0.0f, 0.3f, 1.05f, 0.0f, 0.5f, 0.0f, 0.22f, 0.35f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.035f, 0.5f, 1.0f, 100.0f, 1.0f, 0.0f, 20.0f },
        { 1.0f, -0.5f, -6.0f, 0.3807f, 0.0f, 3.0f, 100.0f, 1.0f, 0.0f, 14.0f },
        { 2.0f, 0.5f, 5.0f, 0.2474f, 0.0f, 3.0f, 100.0f, 1.0f, 0.0f, 14.0f },
        { 3.0f, 0.0f, 3.0f, 0.1903f, 0.0f, 3.0f, 100.0f, 1.0f, 0.0f, 14.0f } } },
    /* Perc organ: two drawbars and a third harmonic that pings. */
    [SC_VOICE_INDEX(SC_VOICE_PERC_ORGAN)] = {
        ALG_FAN, 0, 60, 0.0f, 0.3f, 1.05f, 0.0f, 0.5f, 0.0f, 0.18f, 0.3f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.02f, 0.5f, 1.0f, 100.0f, 1.0f, 0.0f, 20.0f },
        { 1.0f, -0.5f, -5.0f, 0.3997f, 0.0f, 2.0f, 100.0f, 1.0f, 0.0f, 14.0f },
        { 2.0f, 0.5f, 5.0f, 0.1713f, 0.0f, 2.0f, 100.0f, 1.0f, 0.0f, 14.0f },
        { 3.0f, 0.0f, 0.0f, 0.3997f, 0.0f, 1.0f, 110.0f, 0.0f, 0.0f, 14.0f } } },
    /* Squeezebox: two reeds a little apart and one an octave up. */
    [SC_VOICE_INDEX(SC_VOICE_SQUEEZE)] = {
        ALG_FAN, 0, 60, 0.14f, 0.3f, 0.88f, 0.0f, 0.7f, 0.0f, 0.1f, 0.15f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.27f, 0.3f, 18.0f, 300.0f, 0.85f, 0.0f, 40.0f },
        { 1.0f, -7.0f, -5.0f, 0.3252f, 0.0f, 20.0f, 300.0f, 0.9f, 0.0f, 35.0f },
        { 1.0f, 7.0f, 5.0f, 0.3252f, 0.0f, 24.0f, 300.0f, 0.9f, 0.0f, 35.0f },
        { 2.0f, 1.0f, 3.0f, 0.1734f, 0.0f, 28.0f, 300.0f, 0.9f, 0.0f, 35.0f } } },
    /* Vibes: soft mallet on metal bars; Motion opens the fans. */
    [SC_VOICE_INDEX(SC_VOICE_VIBES)] = {
        ALG_PAIRS, 0, 60, 0.0f, 0.3f, 1.1f, 0.4f, 0.5f, 0.0f, 0.0f, 0.6f, 0.0f, 1.0f, {
        { 4.0f, 0.0f, 0.0f, 0.05f, 0.8f, 0.5f, 60.0f, 0.1f, 0.0f, 90.0f },
        { 1.0f, 0.0f, -3.0f, 0.464f, 0.0f, 1.5f, 700.0f, 0.6f, 1.3f, 70.0f },
        { 3.0f, 0.0f, 0.0f, 0.05f, 0.8f, 0.5f, 30.0f, 0.0f, 0.0f, 90.0f },
        { 4.0f, 0.0f, 3.0f, 0.1517f, 0.0f, 1.0f, 220.0f, 0.12f, 0.8f, 60.0f } } },
    /* Marimba: round wooden bar with a short knock. */
    [SC_VOICE_INDEX(SC_VOICE_MARIMBA)] = {
        ALG_PAIRS, 0, 60, 0.0f, 0.3f, 1.1f, 0.5f, 0.7f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 4.0f, 0.0f, 0.0f, 0.12f, 0.8f, 0.5f, 28.0f, 0.0f, 0.0f, 50.0f },
        { 1.0f, 0.0f, -3.0f, 0.8519f, 0.0f, 1.0f, 150.0f, 0.22f, 0.28f, 60.0f },
        { 3.0f, 0.0f, 0.0f, 0.12f, 0.8f, 0.5f, 14.0f, 0.0f, 0.0f, 50.0f },
        { 4.0f, 0.0f, 3.0f, 0.2748f, 0.0f, 0.5f, 36.0f, 0.0f, 0.2f, 40.0f } } },
    /* FM bells: small bells, inharmonic strike that clears to a pure tone. */
    [SC_VOICE_INDEX(SC_VOICE_BELLS)] = {
        ALG_PAIRS, 0, 60, 0.0f, 0.3f, 1.1f, 0.4f, 0.7f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 3.5f, 0.0f, 0.0f, 0.24f, 0.6f, 0.5f, 260.0f, 0.12f, 0.0f, 150.0f },
        { 1.0f, 0.0f, -4.0f, 0.4884f, 0.0f, 0.5f, 500.0f, 0.45f, 1.1f, 85.0f },
        { 3.5f, 0.0f, 0.0f, 0.16f, 0.7f, 0.5f, 120.0f, 0.08f, 0.0f, 150.0f },
        { 4.0f, 0.0f, 4.0f, 0.1699f, 0.0f, 0.5f, 240.0f, 0.2f, 0.8f, 75.0f } } },
    /* Nylon gtr: soft finger-picked string. */
    [SC_VOICE_INDEX(SC_VOICE_NYLON)] = {
        ALG_PAIRS, 0, 60, 0.04f, 0.3f, 1.1f, 0.4f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 3.0f, 0.0f, 0.0f, 0.14f, 0.7f, 0.5f, 60.0f, 0.1f, 0.0f, 60.0f },
        { 1.0f, 0.0f, -4.0f, 0.5296f, 0.0f, 1.5f, 300.0f, 0.42f, 0.6f, 45.0f },
        { 1.0f, 0.0f, 0.0f, 0.14f, 0.5f, 0.5f, 240.0f, 0.35f, 0.0f, 60.0f },
        { 1.0f, 1.5f, 4.0f, 0.3129f, 0.0f, 1.0f, 260.0f, 0.4f, 0.6f, 45.0f } } },
    /* Steel gtr: picked wound strings, brighter and longer. */
    [SC_VOICE_INDEX(SC_VOICE_STEEL)] = {
        ALG_PAIRS, 0, 60, 0.12f, 0.3f, 1.1f, 0.4f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 3.0f, 0.0f, 0.0f, 0.2f, 0.7f, 0.5f, 150.0f, 0.25f, 0.0f, 60.0f },
        { 1.0f, -1.5f, -4.0f, 0.46f, 0.0f, 0.8f, 340.0f, 0.45f, 0.8f, 40.0f },
        { 1.0f, 0.0f, 0.0f, 0.26f, 0.5f, 0.5f, 260.0f, 0.4f, 0.0f, 60.0f },
        { 1.0f, 1.5f, 4.0f, 0.3874f, 0.0f, 0.8f, 300.0f, 0.42f, 0.8f, 40.0f } } },
    /* Muted gtr: palm on the strings: a tick and a short thud of pitch. */
    [SC_VOICE_INDEX(SC_VOICE_MUTED)] = {
        ALG_PAIRS, 0, 60, 0.1f, 0.3f, 1.1f, 0.3f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 2.0f, 0.0f, 0.0f, 0.24f, 0.7f, 0.5f, 38.0f, 0.1f, 0.0f, 12.0f },
        { 1.0f, 0.0f, -3.0f, 0.6926f, 0.0f, 0.5f, 52.0f, 0.16f, 0.16f, 12.0f },
        { 5.0f, 0.0f, 0.0f, 0.16f, 0.8f, 0.5f, 14.0f, 0.0f, 0.0f, 12.0f },
        { 1.0f, 2.0f, 3.0f, 0.4155f, 0.0f, 0.5f, 40.0f, 0.12f, 0.14f, 12.0f } } },
    /* Twang gtr: bridge pickup, metallic edge, wobble on Motion. */
    [SC_VOICE_INDEX(SC_VOICE_TWANG)] = {
        ALG_PAIRS, 0, 60, 0.12f, 0.3f, 1.4f, 0.3f, 0.7f, 0.0f, 0.18f, 0.55f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.28f, 0.6f, 0.5f, 240.0f, 0.45f, 0.0f, 60.0f },
        { 1.0f, -2.0f, -4.0f, 0.4234f, 0.0f, 0.7f, 420.0f, 0.5f, 1.0f, 35.0f },
        { 4.0f, 0.0f, 0.0f, 0.17f, 0.7f, 0.5f, 110.0f, 0.25f, 0.0f, 60.0f },
        { 1.0f, 2.0f, 4.0f, 0.3343f, 0.0f, 0.7f, 360.0f, 0.45f, 0.9f, 35.0f } } },
    /* Drive gtr: pushed amplifier: dense harmonics, hardly falling. */
    [SC_VOICE_INDEX(SC_VOICE_DRIVE)] = {
        ALG_JOIN, 0, 60, 0.13f, 0.3f, 1.1f, 0.1f, 1.0f, 0.0f, 0.2f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.36f, 0.2f, 1.0f, 500.0f, 0.85f, 0.0f, 25.0f },
        { 1.0f, 0.0f, 4.0f, 0.14f, 0.2f, 1.0f, 300.0f, 0.7f, 0.0f, 25.0f },
        { 2.0f, 0.0f, -4.0f, 0.26f, 0.3f, 1.0f, 400.0f, 0.75f, 0.0f, 25.0f },
        { 1.0f, 0.0f, 0.0f, 0.624f, 0.0f, 1.2f, 400.0f, 0.85f, 1.6f, 22.0f } } },
    /* Banjo: hard pick, thin head, gone quickly. */
    [SC_VOICE_INDEX(SC_VOICE_BANJO)] = {
        ALG_PAIRS, 0, 60, 0.12f, 0.3f, 1.1f, 0.5f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 4.0f, 0.0f, 0.0f, 0.24f, 0.5f, 0.5f, 90.0f, 0.18f, 0.0f, 25.0f },
        { 1.0f, -1.0f, -3.0f, 0.7325f, 0.0f, 0.5f, 120.0f, 0.28f, 0.32f, 22.0f },
        { 3.0f, 0.0f, 0.0f, 0.24f, 0.5f, 0.5f, 60.0f, 0.15f, 0.0f, 25.0f },
        { 2.0f, 1.0f, 3.0f, 0.5012f, 0.0f, 0.5f, 80.0f, 0.2f, 0.26f, 22.0f } } },
    /* Harp: round pluck that rings on after the note. */
    [SC_VOICE_INDEX(SC_VOICE_HARP)] = {
        ALG_PAIRS, 0, 60, 0.0f, 0.3f, 1.1f, 0.45f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 2.0f, 0.0f, 0.0f, 0.11f, 0.6f, 0.5f, 110.0f, 0.15f, 0.0f, 150.0f },
        { 1.0f, 0.0f, -4.0f, 0.4497f, 0.0f, 1.2f, 500.0f, 0.45f, 1.1f, 90.0f },
        { 5.0f, 0.0f, 0.0f, 0.06f, 0.7f, 0.5f, 35.0f, 0.0f, 0.0f, 150.0f },
        { 2.0f, 1.0f, 4.0f, 0.1619f, 0.0f, 1.0f, 260.0f, 0.25f, 0.8f, 80.0f } } },
    /* Silk zither: sharp plectrum, pitch settles from above. */
    [SC_VOICE_INDEX(SC_VOICE_KOTO)] = {
        ALG_PAIRS, 0xF, 60, 0.1f, 0.3f, 1.1f, 0.45f, 0.5f, 0.0f, 0.3f, 0.0f, 0.03f, 28.0f, {
        { 3.0f, 0.0f, 0.0f, 0.26f, 0.6f, 0.5f, 130.0f, 0.15f, 0.0f, 60.0f },
        { 1.0f, 0.0f, -3.0f, 0.4212f, 0.0f, 0.5f, 260.0f, 0.35f, 0.7f, 70.0f },
        { 5.0f, 0.0f, 0.0f, 0.2f, 0.7f, 0.5f, 50.0f, 0.1f, 0.0f, 60.0f },
        { 1.0f, 2.0f, 4.0f, 0.2489f, 0.0f, 0.5f, 160.0f, 0.3f, 0.6f, 70.0f } } },
    /* FM stab: one bright chord hit, shut again before the next 16th. */
    [SC_VOICE_INDEX(SC_VOICE_STAB)] = {
        ALG_JOIN, 0, 60, 0.18f, 0.3f, 1.0f, 0.1f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.36f, 0.5f, 0.5f, 90.0f, 0.3f, 0.0f, 14.0f },
        { 3.0f, 0.0f, 5.0f, 0.16f, 0.5f, 0.5f, 60.0f, 0.2f, 0.0f, 14.0f },
        { 2.0f, 0.0f, -5.0f, 0.22f, 0.5f, 0.5f, 80.0f, 0.25f, 0.0f, 14.0f },
        { 1.0f, 0.0f, 0.0f, 1.2976f, 0.0f, 0.8f, 130.0f, 0.35f, 0.35f, 14.0f } } },
    /* String band: the bright string machine: more bow than the soft one. */
    [SC_VOICE_INDEX(SC_VOICE_STRINGS)] = {
        ALG_FAN, 0, 60, 0.14f, 0.3f, 0.9f, 0.0f, 0.7f, 0.0f, 0.2f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.29f, 0.3f, 60.0f, 900.0f, 0.85f, 0.0f, 110.0f },
        { 1.0f, -8.0f, -6.0f, 0.2829f, 0.0f, 38.0f, 900.0f, 0.92f, 2.3f, 85.0f },
        { 1.0f, 8.0f, 6.0f, 0.2829f, 0.0f, 46.0f, 900.0f, 0.92f, 2.3f, 85.0f },
        { 2.0f, 3.0f, 4.0f, 0.1516f, 0.0f, 55.0f, 900.0f, 0.92f, 2.3f, 85.0f } } },
    /* Slow pad: opens over a second and hardly moves. */
    [SC_VOICE_INDEX(SC_VOICE_PAD)] = {
        ALG_PAIRS, 0, 60, 0.08f, 0.3f, 1.0f, 0.0f, 0.6f, 0.0f, 0.12f, 0.25f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.18f, 0.2f, 900.0f, 900.0f, 0.8f, 0.0f, 220.0f },
        { 1.0f, -4.0f, -7.0f, 0.2113f, 0.0f, 170.0f, 900.0f, 0.95f, 0.0f, 180.0f },
        { 2.0f, 0.0f, 0.0f, 0.13f, 0.2f, 1200.0f, 900.0f, 0.8f, 0.0f, 220.0f },
        { 1.0f, 4.0f, 7.0f, 0.2113f, 0.0f, 210.0f, 900.0f, 0.95f, 0.0f, 180.0f } } },
    /* Brass: horn section: brightness arrives just after the note. */
    [SC_VOICE_INDEX(SC_VOICE_BRASS)] = {
        ALG_PAIRS, 0, 60, 0.12f, 0.3f, 0.8f, 0.1f, 0.7f, 0.0f, 0.2f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.42f, 0.6f, 38.0f, 260.0f, 0.6f, 0.0f, 40.0f },
        { 1.0f, -4.0f, -5.0f, 0.3438f, 0.0f, 12.0f, 300.0f, 0.85f, 3.0f, 32.0f },
        { 1.0f, 0.0f, 0.0f, 0.36f, 0.6f, 48.0f, 260.0f, 0.6f, 0.0f, 40.0f },
        { 1.0f, 4.0f, 5.0f, 0.3257f, 0.0f, 16.0f, 300.0f, 0.85f, 3.0f, 32.0f } } },
    /* Solo trumpet: one bright horn with a late vibrato. */
    [SC_VOICE_INDEX(SC_VOICE_TRUMPET)] = {
        ALG_JOIN, 0, 67, 0.16f, 0.3f, 1.0f, 0.0f, 0.5f, 0.1f, 0.4f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.38f, 0.5f, 30.0f, 300.0f, 0.75f, 0.0f, 35.0f },
        { 1.0f, 0.0f, 0.0f, 0.05f, 0.5f, 20.0f, 200.0f, 0.6f, 0.0f, 35.0f },
        { 3.0f, 0.0f, 0.0f, 0.09f, 0.6f, 45.0f, 300.0f, 0.7f, 0.0f, 35.0f },
        { 1.0f, 0.0f, 0.0f, 0.748f, 0.0f, 10.0f, 300.0f, 0.88f, 3.0f, 32.0f } } },
    /* Reed solo: breathy, buzzy reed, somewhere near a tenor. */
    [SC_VOICE_INDEX(SC_VOICE_SAX)] = {
        ALG_JOIN, 0, 62, 0.15f, 0.3f, 1.0f, 0.0f, 0.6f, 0.1f, 0.4f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.3f, 0.5f, 18.0f, 260.0f, 0.75f, 0.0f, 35.0f },
        { 2.0f, 0.0f, 0.0f, 0.1f, 0.6f, 12.0f, 200.0f, 0.6f, 0.0f, 35.0f },
        { 3.0f, 0.0f, 0.0f, 0.13f, 0.6f, 25.0f, 250.0f, 0.65f, 0.0f, 35.0f },
        { 1.0f, 0.0f, 0.0f, 0.5694f, 0.0f, 14.0f, 300.0f, 0.88f, 3.0f, 34.0f } } },
    /* Flute: nearly pure, a breath at the front. */
    [SC_VOICE_INDEX(SC_VOICE_FLUTE)] = {
        ALG_PAIRS, 0, 72, 0.0f, 0.3f, 1.0f, 0.0f, 0.5f, 0.1f, 0.35f, 0.2f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.055f, 0.5f, 30.0f, 200.0f, 0.8f, 0.0f, 45.0f },
        { 1.0f, 0.0f, 0.0f, 0.5271f, 0.0f, 32.0f, 300.0f, 0.92f, 0.0f, 45.0f },
        { 5.3f, 0.0f, 0.0f, 0.2f, 0.5f, 2.0f, 45.0f, 0.05f, 0.0f, 45.0f },
        { 2.0f, 0.0f, 0.0f, 0.0719f, 0.0f, 22.0f, 160.0f, 0.6f, 0.0f, 40.0f } } },
    /* Clarinet: hollow, odd harmonics only. */
    [SC_VOICE_INDEX(SC_VOICE_CLARINET)] = {
        ALG_PAIRS, 0, 64, 0.0f, 0.3f, 1.0f, 0.0f, 0.5f, 0.03f, 0.35f, 0.0f, 0.0f, 1.0f, {
        { 2.0f, 0.0f, 0.0f, 0.2f, 0.5f, 30.0f, 300.0f, 0.85f, 0.0f, 40.0f },
        { 1.0f, 0.0f, 0.0f, 0.3251f, 0.0f, 20.0f, 300.0f, 0.95f, 0.0f, 36.0f },
        { 4.0f, 0.0f, 0.0f, 0.12f, 0.5f, 40.0f, 300.0f, 0.8f, 0.0f, 40.0f },
        { 1.0f, 0.0f, 0.0f, 0.117f, 0.0f, 24.0f, 300.0f, 0.95f, 0.0f, 36.0f } } },
    /* Fiddle: one bowed string, edgy, always a little vibrato. */
    [SC_VOICE_INDEX(SC_VOICE_FIDDLE)] = {
        ALG_JOIN, 0, 69, 0.15f, 0.3f, 1.0f, 0.0f, 0.6f, 0.13f, 0.35f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.3f, 0.4f, 35.0f, 400.0f, 0.85f, 0.0f, 45.0f },
        { 1.0f, 0.0f, 0.0f, 0.06f, 0.4f, 20.0f, 300.0f, 0.8f, 0.0f, 45.0f },
        { 4.0f, 0.0f, 0.0f, 0.08f, 0.5f, 50.0f, 300.0f, 0.8f, 0.0f, 45.0f },
        { 1.0f, 0.0f, 0.0f, 0.6403f, 0.0f, 34.0f, 400.0f, 0.92f, 4.0f, 42.0f } } },
    /* Finger bass: warm string, soft front, some growl when dug into. */
    [SC_VOICE_INDEX(SC_VOICE_FINGER)] = {
        ALG_JOIN, 0xF, 36, 0.08f, 0.3f, 1.4f, 0.2f, 0.4f, 0.0f, 0.1f, 0.0f, 0.1f, 6.0f, {
        { 1.0f, 0.0f, 0.0f, 0.17f, 0.7f, 0.5f, 220.0f, 0.45f, 0.0f, 25.0f },
        { 3.0f, 0.0f, 0.0f, 0.08f, 0.7f, 0.5f, 30.0f, 0.0f, 0.0f, 25.0f },
        { 2.0f, 0.0f, 0.0f, 0.09f, 0.7f, 0.5f, 45.0f, 0.1f, 0.0f, 25.0f },
        { 1.0f, 0.0f, 0.0f, 0.7191f, 0.0f, 2.0f, 260.0f, 0.65f, 1.1f, 18.0f } } },
    /* Pick bass: a click, then a wiry string. */
    [SC_VOICE_INDEX(SC_VOICE_PICK)] = {
        ALG_JOIN, 0xF, 36, 0.16f, 0.3f, 1.3f, 0.2f, 0.4f, 0.0f, 0.1f, 0.0f, 0.1f, 4.0f, {
        { 1.0f, 0.0f, 0.0f, 0.25f, 0.5f, 0.5f, 320.0f, 0.55f, 0.0f, 25.0f },
        { 5.0f, 0.0f, 0.0f, 0.22f, 0.7f, 0.5f, 14.0f, 0.0f, 0.0f, 25.0f },
        { 3.0f, 0.0f, 0.0f, 0.13f, 0.6f, 0.5f, 60.0f, 0.2f, 0.0f, 25.0f },
        { 1.0f, 0.0f, 0.0f, 0.7258f, 0.0f, 0.8f, 300.0f, 0.7f, 1.3f, 16.0f } } },
    /* Slap bass: thumb and pop: hard metallic front, scooped body. */
    [SC_VOICE_INDEX(SC_VOICE_SLAP)] = {
        ALG_JOIN, 0xF, 36, 0.05f, 0.3f, 1.0f, 0.2f, 0.4f, 0.0f, 0.1f, 0.0f, 0.15f, 5.0f, {
        { 2.0f, 0.0f, 0.0f, 0.26f, 0.8f, 0.5f, 130.0f, 0.35f, 0.0f, 20.0f },
        { 7.0f, 0.0f, 0.0f, 0.22f, 0.8f, 0.5f, 16.0f, 0.0f, 0.0f, 20.0f },
        { 3.0f, 0.0f, 0.0f, 0.22f, 0.8f, 0.5f, 40.0f, 0.12f, 0.0f, 20.0f },
        { 1.0f, 0.0f, 0.0f, 0.6499f, 0.0f, 0.5f, 170.0f, 0.55f, 0.8f, 14.0f } } },
    /* Upright: plucked big box: thump, then it falls away. */
    [SC_VOICE_INDEX(SC_VOICE_UPRIGHT)] = {
        ALG_JOIN, 0xF, 36, 0.03f, 0.3f, 1.1f, 0.2f, 0.4f, 0.0f, 0.1f, 0.0f, 0.16f, 11.0f, {
        { 1.0f, 0.0f, 0.0f, 0.14f, 0.6f, 0.5f, 120.0f, 0.35f, 0.0f, 40.0f },
        { 3.0f, 0.0f, 0.0f, 0.08f, 0.7f, 0.5f, 12.0f, 0.0f, 0.0f, 30.0f },
        { 2.0f, 0.0f, 0.0f, 0.1f, 0.6f, 0.5f, 26.0f, 0.05f, 0.0f, 30.0f },
        { 1.0f, 0.0f, 0.0f, 0.8009f, 0.0f, 2.5f, 240.0f, 0.5f, 0.55f, 30.0f } } },
    /* Sub bass: almost a sine, with just enough edge for small speakers. */
    [SC_VOICE_INDEX(SC_VOICE_SUB)] = {
        ALG_STACK, 0, 36, 0.0f, 0.3f, 1.0f, 0.2f, 0.5f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.02f, 0.3f, 1.0f, 100.0f, 0.5f, 0.0f, 25.0f },
        { 1.0f, 0.0f, 0.0f, 0.02f, 0.3f, 1.0f, 100.0f, 0.5f, 0.0f, 25.0f },
        { 1.0f, 0.0f, 0.0f, 0.07f, 0.4f, 1.0f, 140.0f, 0.55f, 0.0f, 25.0f },
        { 1.0f, 0.0f, 0.0f, 0.63f, 0.0f, 3.0f, 200.0f, 0.92f, 4.0f, 20.0f } } },
    /* Rubber bass: the filter-like bounce: opens and shuts on every note. */
    [SC_VOICE_INDEX(SC_VOICE_SYNTH_BASS)] = {
        ALG_STACK, 0, 36, 0.3f, 0.3f, 1.05f, 0.2f, 0.45f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.12f, 0.5f, 0.5f, 120.0f, 0.25f, 0.0f, 18.0f },
        { 1.0f, 0.0f, 0.0f, 0.12f, 0.5f, 0.5f, 130.0f, 0.25f, 0.0f, 18.0f },
        { 1.0f, 0.0f, 0.0f, 0.36f, 0.5f, 2.0f, 130.0f, 0.22f, 0.0f, 18.0f },
        { 1.0f, 0.0f, 0.0f, 0.8401f, 0.0f, 1.0f, 260.0f, 0.75f, 2.0f, 15.0f } } },
    /* Hollow lead: square-like lead, round and steady. */
    [SC_VOICE_INDEX(SC_VOICE_SQUARE)] = {
        ALG_JOIN, 0, 67, 0.0f, 0.3f, 1.4f, 0.0f, 0.5f, 0.1f, 0.45f, 0.0f, 0.0f, 1.0f, {
        { 2.0f, 0.0f, 0.0f, 0.28f, 0.3f, 2.0f, 300.0f, 0.85f, 0.0f, 35.0f },
        { 2.0f, 0.0f, 0.0f, 0.05f, 0.4f, 2.0f, 200.0f, 0.6f, 0.0f, 35.0f },
        { 4.0f, 0.0f, 0.0f, 0.1f, 0.4f, 2.0f, 250.0f, 0.7f, 0.0f, 35.0f },
        { 1.0f, 0.0f, 0.0f, 0.4362f, 0.0f, 3.0f, 300.0f, 0.9f, 3.0f, 28.0f } } },
    /* Saw lead: every harmonic, cuts through a band. */
    [SC_VOICE_INDEX(SC_VOICE_SAW)] = {
        ALG_JOIN, 0, 67, 0.15f, 0.3f, 0.9f, 0.0f, 0.6f, 0.08f, 0.45f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.36f, 0.3f, 2.0f, 400.0f, 0.85f, 0.0f, 35.0f },
        { 1.0f, 0.0f, 0.0f, 0.1f, 0.4f, 2.0f, 200.0f, 0.7f, 0.0f, 35.0f },
        { 2.0f, 0.0f, 0.0f, 0.14f, 0.4f, 2.0f, 300.0f, 0.75f, 0.0f, 35.0f },
        { 1.0f, 0.0f, 0.0f, 0.7357f, 0.0f, 3.0f, 300.0f, 0.9f, 3.0f, 28.0f } } },
    /* Whistle: a sine that sings. */
    [SC_VOICE_INDEX(SC_VOICE_WHISTLE)] = {
        ALG_STACK, 0, 79, 0.0f, 0.3f, 1.0f, 0.0f, 0.5f, 0.18f, 0.4f, 0.15f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.01f, 0.3f, 10.0f, 200.0f, 0.8f, 0.0f, 40.0f },
        { 1.0f, 0.0f, 0.0f, 0.01f, 0.3f, 10.0f, 200.0f, 0.8f, 0.0f, 40.0f },
        { 1.0f, 0.0f, 0.0f, 0.03f, 0.5f, 20.0f, 200.0f, 0.7f, 0.0f, 40.0f },
        { 1.0f, 0.0f, 0.0f, 0.52f, 0.0f, 18.0f, 300.0f, 0.95f, 0.0f, 36.0f } } },
    /* Thin strings: a thin bright pad an octave of it above the note, turning slowly. */
    [SC_VOICE_INDEX(SC_VOICE_THIN_STRINGS)] = {
        ALG_PAIRS, 0, 60, 0.15f, 0.3f, 1.0f, 0.0f, 0.1f, 0.0f, 0.2f, 0.0f, 0.0f, 1.0f, {
        { 2.0f, 1.0f, 0.0f, 0.4f, 0.2f, 80.0f, 1800.0f, 0.75f, 0.0f, 150.0f },
        { 1.0f, -2.0f, -6.0f, 0.3429f, 0.0f, 60.0f, 1800.0f, 0.85f, 4.0f, 90.0f },
        { 1.0f, -1.0f, 0.0f, 0.38f, 0.2f, 110.0f, 1800.0f, 0.75f, 0.0f, 150.0f },
        { 2.0f, 1.5f, 6.0f, 0.4001f, 0.0f, 80.0f, 1800.0f, 0.85f, 4.0f, 90.0f } } },
    /* Twin square: two square waves that beat slowly, solid from the first moment. */
    [SC_VOICE_INDEX(SC_VOICE_TWIN_SQUARE)] = {
        ALG_PAIRS, 0, 67, 0.0f, 0.3f, 1.25f, 0.0f, 0.1f, 0.1f, 0.45f, 0.0f, 0.0f, 1.0f, {
        { 2.0f, 0.0f, 0.0f, 0.34f, 0.2f, 0.5f, 1800.0f, 0.8f, 0.0f, 30.0f },
        { 1.0f, -3.0f, -5.0f, 0.3621f, 0.0f, 1.5f, 1800.0f, 0.88f, 5.0f, 24.0f },
        { 2.0f, 0.0f, 0.0f, 0.3f, 0.2f, 0.5f, 1800.0f, 0.8f, 0.0f, 30.0f },
        { 1.0f, 3.0f, 5.0f, 0.3621f, 0.0f, 1.5f, 1800.0f, 0.88f, 5.0f, 24.0f } } },
    /* Grit bass: a growl that stays: strong feedback under a second, higher edge. */
    [SC_VOICE_INDEX(SC_VOICE_GRIT_BASS)] = {
        ALG_SIDE, 0, 36, 0.3f, 0.3f, 1.0f, 0.2f, 0.2f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.7f, 0.3f, 0.5f, 400.0f, 0.5f, 0.0f, 20.0f },
        { 1.0f, 0.0f, 0.0f, 0.4f, 0.3f, 0.5f, 300.0f, 0.45f, 0.0f, 20.0f },
        { 3.0f, 0.0f, 0.0f, 0.22f, 0.4f, 0.5f, 120.0f, 0.35f, 0.0f, 20.0f },
        { 1.0f, 0.0f, 0.0f, 0.8305f, 0.0f, 1.0f, 700.0f, 0.7f, 3.0f, 14.0f } } },
    /* Log mallet: hollow log: a knock, an overtone, a short round note. */
    [SC_VOICE_INDEX(SC_VOICE_LOG_MALLET)] = {
        ALG_SOLO, 0xF, 60, 0.12f, 0.3f, 1.0f, 0.25f, 0.1f, 0.0f, 0.1f, 0.0f, 0.06f, 6.0f, {
        { 5.0f, 0.0f, 0.0f, 0.5f, 0.5f, 0.5f, 16.0f, 0.0f, 0.0f, 50.0f },
        { 1.0f, 0.0f, -3.0f, 0.6632f, 0.0f, 0.5f, 190.0f, 0.05f, 0.3f, 50.0f },
        { 4.0f, 0.0f, 3.0f, 0.2211f, 0.0f, 0.5f, 34.0f, 0.0f, 0.0f, 40.0f },
        { 2.0f, 0.0f, 0.0f, 0.1547f, 0.0f, 0.5f, 70.0f, 0.0f, 0.0f, 40.0f } } },
    /* Snap bass: thumb and pop: three modulators shut one after another, a knee, then body. */
    [SC_VOICE_INDEX(SC_VOICE_SNAP_BASS)] = {
        ALG_JOIN, 0xF, 36, 0.15f, 0.3f, 1.0f, 0.2f, 0.15f, 0.0f, 0.1f, 0.0f, 0.1f, 4.0f, {
        { 1.0f, 0.0f, 0.0f, 0.59f, 0.35f, 0.5f, 83.0f, 0.35f, 2.4f, 20.0f },
        { 7.0f, 0.0f, 0.0f, 0.35f, 0.4f, 0.5f, 14.0f, 0.0f, 0.0f, 20.0f },
        { 3.0f, 0.0f, 0.0f, 0.42f, 0.4f, 0.5f, 42.0f, 0.09f, 1.2f, 20.0f },
        { 1.0f, 0.0f, 0.0f, 0.9264f, 0.0f, 0.5f, 300.0f, 0.4f, 1.5f, 12.0f } } },
    /* Bounce bass: elastic: every note opens wide and snaps shut on a round tone. */
    [SC_VOICE_INDEX(SC_VOICE_BOUNCE_BASS)] = {
        ALG_MERGE, 0, 36, 0.25f, 0.3f, 1.0f, 0.2f, 0.2f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.5f, 0.3f, 0.5f, 111.0f, 0.35f, 0.0f, 18.0f },
        { 1.0f, 4.0f, 0.0f, 0.18f, 0.3f, 0.5f, 111.0f, 0.35f, 0.0f, 18.0f },
        { 1.0f, 0.0f, 0.0f, 0.9f, 0.35f, 0.5f, 120.0f, 0.06f, 2.5f, 18.0f },
        { 1.0f, 0.0f, 0.0f, 0.675f, 0.0f, 1.0f, 600.0f, 0.6f, 3.0f, 14.0f } } },
    /* Glass keys: clear keys: a glass edge that rings, and a body that opens when dug into. */
    [SC_VOICE_INDEX(SC_VOICE_GLASS_KEYS)] = {
        ALG_PAIRS, 0, 60, 0.03f, 0.3f, 1.25f, 0.2f, 0.2f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.24f, 0.6f, 0.5f, 600.0f, 0.25f, 2.4f, 60.0f },
        { 1.0f, -2.5f, -5.0f, 0.4117f, 0.0f, 1.0f, 650.0f, 0.5f, 1.2f, 30.0f },
        { 14.0f, 0.0f, 0.0f, 0.26f, 0.6f, 0.5f, 90.0f, 0.08f, 0.9f, 60.0f },
        { 1.0f, 2.5f, 6.0f, 0.3499f, 0.0f, 1.0f, 450.0f, 0.5f, 1.2f, 30.0f } } },
    /* Bite brass: two horns with teeth: the edge arrives after the note and stays, high up too. */
    [SC_VOICE_INDEX(SC_VOICE_BITE_BRASS)] = {
        ALG_PAIRS, 0, 60, 0.16f, 0.3f, 0.75f, 0.1f, 0.15f, 0.0f, 0.2f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.55f, 0.35f, 25.0f, 500.0f, 0.75f, 0.0f, 40.0f },
        { 1.0f, -3.0f, -5.0f, 0.4632f, 0.0f, 10.0f, 900.0f, 0.8f, 4.0f, 28.0f },
        { 1.0f, 0.0f, 0.0f, 0.42f, 0.35f, 36.0f, 500.0f, 0.7f, 0.0f, 40.0f },
        { 1.0f, 3.0f, 5.0f, 0.4632f, 0.0f, 14.0f, 900.0f, 0.8f, 4.0f, 28.0f } } },
    /* Metal bell: struck metal: two clashing partials that ring and beat. */
    [SC_VOICE_INDEX(SC_VOICE_METAL_BELL)] = {
        ALG_PAIRS, 0, 60, 0.05f, 0.3f, 1.0f, 0.3f, 0.15f, 0.0f, 0.1f, 0.0f, 0.0f, 1.0f, {
        { 3.5f, 0.0f, 0.0f, 0.45f, 0.4f, 0.5f, 445.0f, 0.18f, 1.2f, 220.0f },
        { 1.0f, -2.0f, -4.0f, 0.4495f, 0.0f, 0.5f, 330.0f, 0.35f, 0.9f, 110.0f },
        { 4.5f, 0.0f, 0.0f, 0.32f, 0.4f, 0.5f, 223.0f, 0.13f, 0.9f, 220.0f },
        { 1.0f, 2.0f, 4.0f, 0.3323f, 0.0f, 0.5f, 445.0f, 0.35f, 0.9f, 110.0f } } },
    /* Scream lead: pushed past its limit: feedback that growls on the pitch. */
    [SC_VOICE_INDEX(SC_VOICE_SCREAM_LEAD)] = {
        ALG_JOIN, 0, 67, 0.32f, 0.3f, 1.0f, 0.0f, 0.15f, 0.1f, 0.45f, 0.0f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.84f, 0.3f, 1.0f, 1800.0f, 0.71f, 0.0f, 26.0f },
        { 3.0f, 0.0f, 0.0f, 0.25f, 0.3f, 1.0f, 900.0f, 0.5f, 0.0f, 26.0f },
        { 1.0f, 0.0f, 0.0f, 0.5f, 0.3f, 1.0f, 900.0f, 0.5f, 0.0f, 26.0f },
        { 1.0f, 0.0f, 0.0f, 0.5561f, 0.0f, 2.0f, 3000.0f, 0.8f, 5.0f, 24.0f } } },
    /* Tone organ: four pipes added up, odd ones first, and a click of air. */
    [SC_VOICE_INDEX(SC_VOICE_HOLLOW_ORGAN)] = {
        ALG_ALL, 0, 60, 0.12f, 0.3f, 1.0f, 0.0f, 0.1f, 0.0f, 0.15f, 0.25f, 0.0f, 1.0f, {
        { 1.0f, 0.0f, 0.0f, 0.3893f, 0.0f, 2.0f, 900.0f, 1.0f, 0.0f, 14.0f },
        { 3.0f, -1.0f, -4.0f, 0.2163f, 0.0f, 2.0f, 900.0f, 1.0f, 0.0f, 14.0f },
        { 5.0f, 1.0f, 4.0f, 0.1298f, 0.0f, 1.5f, 900.0f, 1.0f, 0.0f, 14.0f },
        { 8.0f, 0.0f, 0.0f, 0.1514f, 0.0f, 0.5f, 14.0f, 0.15f, 0.0f, 14.0f } } },
    /* Twang pluck: a wire pulled hard: the edge sweeps down as it rings. */
    [SC_VOICE_INDEX(SC_VOICE_TWANG_PLUCK)] = {
        ALG_PAIRS, 0, 60, 0.12f, 0.3f, 1.0f, 0.3f, 0.2f, 0.0f, 0.18f, 0.0f, 0.0f, 1.0f, {
        { 3.0f, 0.0f, 0.0f, 0.55f, 0.4f, 0.5f, 60.0f, 0.12f, 0.6f, 28.0f },
        { 1.0f, -3.0f, -4.0f, 0.5096f, 0.0f, 0.5f, 223.0f, 0.35f, 0.6f, 28.0f },
        { 1.0f, 0.0f, 0.0f, 0.8f, 0.35f, 0.5f, 150.0f, 0.12f, 1.0f, 28.0f },
        { 1.0f, 3.0f, 4.0f, 0.4126f, 0.0f, 0.5f, 223.0f, 0.35f, 0.6f, 28.0f } } },
    /* Chord arp: a whole chord out of one hollow voice, steady enough to flicker evenly. */
    [SC_VOICE_INDEX(SC_VOICE_ARP_CHORD)] = {
        ALG_PAIRS, 0, 60, 0.08f, 0.3f, 1.5f, 0.0f, 0.3f, 0.0f, 0.2f, 0.0f, 0.0f, 1.0f, {
        { 2.0f, 0.0f, 0.0f, 0.24f, 0.4f, 1.0f, 260.0f, 0.7f, 0.0f, 22.0f },
        { 1.0f, 0.0f, 0.0f, 0.3334f, 0.0f, 2.0f, 600.0f, 0.85f, 2.5f, 22.0f },
        { 1.0f, 0.0f, 0.0f, 0.16f, 0.4f, 1.0f, 200.0f, 0.6f, 0.0f, 22.0f },
        { 1.0f, 2.0f, 5.0f, 0.1818f, 0.0f, 2.0f, 600.0f, 0.8f, 2.5f, 22.0f } } }
};

/* What makes a signature sound of a patch (fm_more). */
static const fm_more k_more[SC_VOICE_BANK_COUNT] = {
    [SC_VOICE_INDEX(SC_VOICE_THIN_STRINGS)] = { 1.8f, 1.0f, 0.28f },
    [SC_VOICE_INDEX(SC_VOICE_TWIN_SQUARE)] = { 1.7f, 1.0f, 0.28f },
    [SC_VOICE_INDEX(SC_VOICE_GRIT_BASS)] = { 1.5f, 1.0f, 0.4f },
    [SC_VOICE_INDEX(SC_VOICE_LOG_MALLET)] = { 2.0f, 1.0f, 0.28f },
    [SC_VOICE_INDEX(SC_VOICE_SNAP_BASS)] = { 1.7f, 1.0f, 0.28f },
    [SC_VOICE_INDEX(SC_VOICE_BOUNCE_BASS)] = { 1.7f, 1.0f, 0.4f },
    [SC_VOICE_INDEX(SC_VOICE_GLASS_KEYS)] = { 2.2f, 1.0f, 0.28f },
    [SC_VOICE_INDEX(SC_VOICE_BITE_BRASS)] = { 1.7f, 0.8f, 0.28f },
    [SC_VOICE_INDEX(SC_VOICE_METAL_BELL)] = { 1.8f, 1.0f, 0.28f },
    [SC_VOICE_INDEX(SC_VOICE_SCREAM_LEAD)] = { 1.2f, 1.5f, 0.35f },
    [SC_VOICE_INDEX(SC_VOICE_HOLLOW_ORGAN)] = { 2.2f, 1.0f, 0.28f },
    [SC_VOICE_INDEX(SC_VOICE_TWANG_PLUCK)] = { 1.7f, 1.0f, 0.28f }
};

static const fm_patch k_kits[SC_KIT_BANKED][SC_BAND_DV_COUNT] = {
    [SC_KIT_TIGHT] = {
        [SC_BAND_DV_KICK] = { KIT(0xC, 0.9f, 3.0f, 13.0f), {
            N_OP(2600.0f, 0.6f, 4.0f), N_OP(1900.0f, 0.1704f, 4.0f),
            N_OP(56.0f, 0.16f, 20.0f), N_OP(56.0f, 0.9885f, 52.0f) } },
        [SC_BAND_DV_SNARE] = { KIT(0xC, 1.4f, 0.6f, 9.0f), {
            N_OP(4300.0f, 1.2f, 60.0f), N_OP(3700.0f, 0.5214f, 26.0f),
            N_OP(395.0f, 0.18f, 16.0f), N_OP(222.0f, 0.6083f, 24.0f) } },
        [SC_BAND_DV_XSTICK] = { KIT(0xC, 1.2f, 0.4f, 4.0f), {
            N_OP(5200.0f, 0.6f, 2.48f), N_OP(4300.0f, 0.1493f, 1.86f),
            N_OP(2417.0f, 0.22f, 4.34f), N_OP(860.0f, 0.5227f, 5.58f) } },
        [SC_BAND_DV_HH_CLOSED] = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(7300.0f, 0.7f, 24.8f), N_OP(11300.0f, 0.461f, 8.68f),
            N_OP(5347.0f, 0.6f, 24.8f), N_OP(8713.0f, 0.2367f, 5.58f) } },
        [SC_BAND_DV_HH_OPEN] = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(7300.0f, 0.7f, 310.0f), N_OP(11300.0f, 0.5132f, 52.7f),
            N_OP(5347.0f, 0.6f, 186.0f), N_OP(8713.0f, 0.2629f, 40.3f) } },
        [SC_BAND_DV_HH_PEDAL] = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(5100.0f, 0.6f, 24.8f), N_OP(7600.0f, 0.3364f, 6.2f),
            N_OP(3923.0f, 0.5f, 18.6f), N_OP(6100.0f, 0.1371f, 4.34f) } },
        [SC_BAND_DV_RIDE] = { KIT(0x0, 1.4f, 0.0f, 1.0f), {
            N_OP(6900.0f, 0.6f, 37.2f), N_OP(10900.0f, 0.349f, 27.9f),
            N_OP(3571.0f, 0.45f, 124.0f), N_OP(7919.0f, 0.2456f, 58.9f) } },
        [SC_BAND_DV_CRASH] = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(5900.0f, 1.1f, 450.0f), N_OP(7100.0f, 0.6298f, 95.0f),
            N_OP(4211.0f, 0.7f, 250.0f), N_OP(9239.0f, 0.2474f, 75.0f) } },
        [SC_BAND_DV_TOM_LOW] = { KIT(0xC, 0.9f, 0.9f, 38.0f), {
            N_OP(1500.0f, 0.6f, 4.96f), N_OP(1100.0f, 0.1141f, 4.34f),
            N_OP(123.0f, 0.13f, 27.9f), N_OP(82.0f, 1.0168f, 54.188f) } },
        [SC_BAND_DV_TOM_MID] = { KIT(0xC, 0.9f, 0.9f, 34.0f), {
            N_OP(1700.0f, 0.6f, 4.96f), N_OP(1300.0f, 0.1128f, 4.34f),
            N_OP(174.0f, 0.13f, 24.8f), N_OP(116.0f, 1.0051f, 47.926f) } },
        [SC_BAND_DV_TOM_HI] = { KIT(0xC, 0.9f, 0.9f, 30.0f), {
            N_OP(1900.0f, 0.6f, 4.96f), N_OP(1500.0f, 0.1126f, 4.34f),
            N_OP(246.0f, 0.13f, 21.7f), N_OP(164.0f, 1.0028f, 42.222f) } },
        [SC_BAND_DV_TOM_FLOOR] = { KIT(0xC, 0.9f, 0.9f, 42.0f), {
            N_OP(1300.0f, 0.6f, 4.96f), N_OP(950.0f, 0.1118f, 4.34f),
            N_OP(93.0f, 0.13f, 31.0f), N_OP(62.0f, 1.0264f, 62.744f) } }
    },
    [SC_KIT_MACHINE] = {
        [SC_BAND_DV_KICK] = { KIT(0xC, 0.2f, 2.2f, 24.0f), {
            N_OP(900.0f, 0.3f, 4.0f), N_OP(700.0f, 0.0362f, 4.0f),
            N_OP(46.0f, 0.05f, 60.0f), N_OP(46.0f, 0.6998f, 190.0f) } },
        [SC_BAND_DV_SNARE] = { KIT(0xC, 1.5f, 0.35f, 14.0f), {
            N_OP(5300.0f, 1.3f, 120.0f), N_OP(4700.0f, 0.3739f, 60.0f),
            N_OP(330.0f, 0.05f, 30.0f), N_OP(178.0f, 0.6232f, 55.0f) } },
        [SC_BAND_DV_XSTICK] = { KIT(0xC, 0.1f, 0.15f, 4.0f), {
            N_OP(3400.0f, 0.3f, 6.0f), N_OP(2470.0f, 0.2439f, 12.0f),
            N_OP(1667.0f, 0.1f, 8.0f), N_OP(1667.0f, 0.3049f, 11.0f) } },
        [SC_BAND_DV_HH_CLOSED] = { KIT(0x0, 1.0f, 0.0f, 1.0f), {
            N_OP(6150.0f, 0.9f, 40.0f), N_OP(9900.0f, 0.3006f, 18.0f),
            N_OP(4100.0f, 0.9f, 40.0f), N_OP(8020.0f, 0.2122f, 14.0f) } },
        [SC_BAND_DV_HH_OPEN] = { KIT(0x0, 1.0f, 0.0f, 1.0f), {
            N_OP(6150.0f, 0.9f, 500.0f), N_OP(9900.0f, 0.3379f, 110.0f),
            N_OP(4100.0f, 0.9f, 400.0f), N_OP(8020.0f, 0.2312f, 90.0f) } },
        [SC_BAND_DV_HH_PEDAL] = { KIT(0x0, 1.0f, 0.0f, 1.0f), {
            N_OP(5200.0f, 0.8f, 40.0f), N_OP(8400.0f, 0.2328f, 12.0f),
            N_OP(3600.0f, 0.8f, 40.0f), N_OP(6900.0f, 0.1433f, 9.0f) } },
        [SC_BAND_DV_RIDE] = { KIT(0x0, 0.1f, 0.0f, 1.0f), {
            N_OP(845.0f, 0.22f, 60.0f), N_OP(540.0f, 0.23f, 70.0f),
            N_OP(1230.0f, 0.2f, 40.0f), N_OP(800.0f, 0.23f, 60.0f) } },
        [SC_BAND_DV_CRASH] = { KIT(0x0, 1.2f, 0.0f, 1.0f), {
            N_OP(5900.0f, 1.2f, 900.0f), N_OP(8300.0f, 0.492f, 230.0f),
            N_OP(4211.0f, 0.9f, 600.0f), N_OP(6239.0f, 0.2558f, 190.0f) } },
        [SC_BAND_DV_TOM_LOW] = { KIT(0xC, 0.3f, 0.7f, 45.0f), {
            N_OP(700.0f, 0.2f, 6.0f), N_OP(600.0f, 0.0422f, 6.0f),
            N_OP(92.0f, 0.04f, 60.0f), N_OP(92.0f, 0.8433f, 120.0f) } },
        [SC_BAND_DV_TOM_MID] = { KIT(0xC, 0.3f, 0.7f, 45.0f), {
            N_OP(700.0f, 0.2f, 6.0f), N_OP(600.0f, 0.0424f, 6.0f),
            N_OP(128.0f, 0.04f, 60.0f), N_OP(128.0f, 0.8472f, 105.0f) } },
        [SC_BAND_DV_TOM_HI] = { KIT(0xC, 0.3f, 0.7f, 45.0f), {
            N_OP(700.0f, 0.2f, 6.0f), N_OP(600.0f, 0.043f, 6.0f),
            N_OP(178.0f, 0.04f, 60.0f), N_OP(178.0f, 0.859f, 90.0f) } },
        [SC_BAND_DV_TOM_FLOOR] = { KIT(0xC, 0.3f, 0.7f, 45.0f), {
            N_OP(700.0f, 0.2f, 6.0f), N_OP(600.0f, 0.0432f, 6.0f),
            N_OP(70.0f, 0.04f, 60.0f), N_OP(70.0f, 0.864f, 140.0f) } }
    },
    [SC_KIT_BRUSH] = {
        [SC_BAND_DV_KICK] = { KIT(0xC, 0.5f, 1.6f, 22.0f), {
            N_OP(700.0f, 0.4f, 6.0f), N_OP(500.0f, 0.0374f, 6.0f),
            N_OP(54.0f, 0.08f, 30.0f), N_OP(54.0f, 0.823f, 70.0f) } },
        [SC_BAND_DV_SNARE] = { KIT(0x0, 1.6f, 0.2f, 10.0f), {
            N_OP(2600.0f, 1.4f, 200.0f), N_OP(3300.0f, 0.394f, 70.0f),
            N_OP(2900.0f, 1.1f, 150.0f), N_OP(1900.0f, 0.1576f, 40.0f) } },
        [SC_BAND_DV_XSTICK] = { KIT(0xC, 0.8f, 0.2f, 4.0f), {
            N_OP(3000.0f, 0.4f, 4.0f), N_OP(2500.0f, 0.0896f, 4.0f),
            N_OP(1300.0f, 0.15f, 6.0f), N_OP(560.0f, 0.3227f, 12.0f) } },
        [SC_BAND_DV_HH_CLOSED] = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(6500.0f, 0.8f, 40.0f), N_OP(9800.0f, 0.3172f, 22.0f),
            N_OP(4700.0f, 0.6f, 40.0f), N_OP(7600.0f, 0.1057f, 12.0f) } },
        [SC_BAND_DV_HH_OPEN] = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(7300.0f, 0.7f, 425.0f), N_OP(11300.0f, 0.4403f, 72.25f),
            N_OP(5347.0f, 0.6f, 255.0f), N_OP(8713.0f, 0.2255f, 55.25f) } },
        [SC_BAND_DV_HH_PEDAL] = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(5100.0f, 0.6f, 34.0f), N_OP(7600.0f, 0.2792f, 8.5f),
            N_OP(3923.0f, 0.5f, 25.5f), N_OP(6100.0f, 0.1137f, 5.95f) } },
        [SC_BAND_DV_RIDE] = { KIT(0x0, 1.2f, 0.0f, 1.0f), {
            N_OP(5200.0f, 0.4f, 60.0f), N_OP(8700.0f, 0.191f, 60.0f),
            N_OP(2871.0f, 0.4f, 260.0f), N_OP(6119.0f, 0.1736f, 150.0f) } },
        [SC_BAND_DV_CRASH] = { KIT(0x0, 1.5f, 0.0f, 1.0f), {
            N_OP(5900.0f, 1.1f, 765.0f), N_OP(7100.0f, 0.6154f, 161.5f),
            N_OP(4211.0f, 0.7f, 425.0f), N_OP(9239.0f, 0.2418f, 127.5f) } },
        [SC_BAND_DV_TOM_LOW] = { KIT(0xC, 0.9f, 0.9f, 38.0f), {
            N_OP(1500.0f, 0.6f, 6.8f), N_OP(1100.0f, 0.1141f, 5.95f),
            N_OP(123.0f, 0.13f, 38.25f), N_OP(82.0f, 1.0168f, 74.29f) } },
        [SC_BAND_DV_TOM_MID] = { KIT(0xC, 0.9f, 0.9f, 34.0f), {
            N_OP(1700.0f, 0.6f, 6.8f), N_OP(1300.0f, 0.1124f, 5.95f),
            N_OP(174.0f, 0.13f, 34.0f), N_OP(116.0f, 1.0017f, 65.705f) } },
        [SC_BAND_DV_TOM_HI] = { KIT(0xC, 0.9f, 0.9f, 30.0f), {
            N_OP(1900.0f, 0.6f, 6.8f), N_OP(1500.0f, 0.1124f, 5.95f),
            N_OP(246.0f, 0.13f, 29.75f), N_OP(164.0f, 1.0017f, 57.885f) } },
        [SC_BAND_DV_TOM_FLOOR] = { KIT(0xC, 0.9f, 0.9f, 42.0f), {
            N_OP(1300.0f, 0.6f, 6.8f), N_OP(950.0f, 0.1132f, 5.95f),
            N_OP(93.0f, 0.13f, 42.5f), N_OP(62.0f, 1.0395f, 86.02f) } }
    },
    [SC_KIT_HAND] = {
        [SC_BAND_DV_KICK] = { KIT(0xC, 0.5f, 0.8f, 14.0f), {
            N_OP(1200.0f, 0.4f, 4.0f), N_OP(420.0f, 0.099f, 5.0f),
            N_OP(98.0f, 0.12f, 30.0f), N_OP(65.0f, 1.0392f, 70.0f) } },
        [SC_BAND_DV_SNARE] = { KIT(0xC, 1.2f, 0.5f, 6.0f), {
            N_OP(3300.0f, 1.0f, 20.0f), N_OP(2500.0f, 0.4239f, 12.0f),
            N_OP(640.0f, 0.3f, 12.0f), N_OP(330.0f, 0.7301f, 26.0f) } },
        [SC_BAND_DV_XSTICK] = { KIT(0x0, 0.0f, 0.0f, 1.0f), {
            N_OP(6200.0f, 0.05f, 3.0f), N_OP(2500.0f, 0.249f, 14.0f),
            N_OP(6200.0f, 0.05f, 3.0f), N_OP(2520.0f, 0.1494f, 10.0f) } },
        [SC_BAND_DV_HH_CLOSED] = { KIT(0x0, 1.6f, 0.0f, 1.0f), {
            N_OP(8100.0f, 1.4f, 60.0f), N_OP(9700.0f, 0.2822f, 20.0f),
            N_OP(7300.0f, 1.2f, 60.0f), N_OP(8300.0f, 0.207f, 16.0f) } },
        [SC_BAND_DV_HH_OPEN] = { KIT(0x0, 1.6f, 0.0f, 1.0f), {
            N_OP(8100.0f, 1.4f, 200.0f), N_OP(9700.0f, 0.4387f, 60.0f),
            N_OP(7300.0f, 1.2f, 200.0f), N_OP(8300.0f, 0.329f, 50.0f) } },
        [SC_BAND_DV_HH_PEDAL] = { KIT(0x0, 1.6f, 0.0f, 1.0f), {
            N_OP(7100.0f, 1.3f, 60.0f), N_OP(8300.0f, 0.1977f, 14.0f),
            N_OP(6300.0f, 1.1f, 60.0f), N_OP(7000.0f, 0.1438f, 12.0f) } },
        [SC_BAND_DV_RIDE] = { KIT(0x0, 0.1f, 0.0f, 1.0f), {
            N_OP(1175.0f, 0.25f, 50.0f), N_OP(735.0f, 0.2673f, 60.0f),
            N_OP(1720.0f, 0.25f, 35.0f), N_OP(1100.0f, 0.2262f, 50.0f) } },
        [SC_BAND_DV_CRASH] = { KIT(0x0, 1.3f, 0.0f, 1.0f), {
            N_OP(7900.0f, 0.9f, 900.0f), N_OP(9300.0f, 0.4201f, 160.0f),
            N_OP(6211.0f, 0.8f, 500.0f), N_OP(7439.0f, 0.3267f, 140.0f) } },
        [SC_BAND_DV_TOM_LOW] = { KIT(0xC, 0.6f, 0.22f, 12.0f), {
            N_OP(1700.0f, 0.4f, 4.0f), N_OP(1100.0f, 0.1236f, 5.0f),
            N_OP(285.0f, 0.1f, 18.0f), N_OP(190.0f, 1.0098f, 62.0f) } },
        [SC_BAND_DV_TOM_MID] = { KIT(0xC, 0.6f, 0.22f, 12.0f), {
            N_OP(1700.0f, 0.4f, 4.0f), N_OP(1100.0f, 0.1219f, 5.0f),
            N_OP(375.0f, 0.1f, 18.0f), N_OP(250.0f, 0.9959f, 55.0f) } },
        [SC_BAND_DV_TOM_HI] = { KIT(0xC, 0.6f, 0.22f, 12.0f), {
            N_OP(1700.0f, 0.4f, 4.0f), N_OP(1100.0f, 0.121f, 5.0f),
            N_OP(495.0f, 0.1f, 18.0f), N_OP(330.0f, 0.9879f, 46.0f) } },
        [SC_BAND_DV_TOM_FLOOR] = { KIT(0xC, 0.6f, 0.22f, 12.0f), {
            N_OP(1700.0f, 0.4f, 4.0f), N_OP(1100.0f, 0.1229f, 5.0f),
            N_OP(225.0f, 0.1f, 18.0f), N_OP(150.0f, 1.004f, 78.0f) } }
    }
};
