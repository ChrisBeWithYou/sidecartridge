/* Bank patches and extra kits of the wavetable engine. Included by sc_wave.c after k_kit. */
static const wave_patch k_bank[SC_VOICE_BANK_COUNT] = {
    /* Tine piano: sine body, a bell tine an octave up that the filter closes over. */
    [SC_VOICE_INDEX(SC_VOICE_TINE)] = {
        .osc = { { ROW_GLASS, 2, 1.0f, 0.0f, 0.0f, 0.2f, 1.2f },
                 { ROW_GLASS, 1, 0.24f, 12.0f, 2.0f, 3.0f, 3.0f } },
        .detune = 2.5f, .detune_motion = 5.0f, .level = 1.3143f, .sub = 0.3f, .attack_ms = 1.5f,
        .decay_ms = 380.0f, .sustain = 0.45f, .fade_s = 1.3f, .release_ms = 35.0f, .cut = 0.1f,
        .cut_key = 0.5f, .cut_vel = 1.6f, .damp = 1.4f, .env_oct = 2.4f, .env_ms = 110.0f,
        .env_pos = 0.5f, .lfo_hz = 4.8f, .lfo_cut = 0.6f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Reed piano: hollow, barks when hit; Motion breathes through the filter. */
    [SC_VOICE_INDEX(SC_VOICE_REED_EP)] = {
        .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 1.6f, 2.25f, 3.4f } },
        .level = 1.7445f, .sub = 0.35f, .attack_ms = 1.5f, .decay_ms = 320.0f, .sustain = 0.55f,
        .fade_s = 1.3f, .release_ms = 24.0f, .cut = 0.1f, .cut_key = 0.5f, .cut_vel = 2.0f,
        .damp = 1.2f, .env_oct = 1.3f, .env_ms = 160.0f, .lfo_hz = 5.2f, .lfo_cut = 1.0f,
        .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Clav: narrow pulse through a ringing filter, damped at once. */
    [SC_VOICE_INDEX(SC_VOICE_CLAV)] = {
        .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 2.4f, 3.6f, 4.0f } },
        .level = 1.9239f, .sub = 0.1f, .attack_ms = 0.5f, .decay_ms = 200.0f, .sustain = 0.4f,
        .fade_s = 0.6f, .release_ms = 9.0f, .cut = 1.2f, .cut_key = 0.5f, .cut_vel = 1.4f,
        .damp = 0.62f, .env_oct = 1.7f, .env_ms = 80.0f, .lfo_hz = 2.0f, .lfo_cut = 1.2f,
        .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Drawbars: drawbar mix from the wave table, key click, rotor on Motion. */
    [SC_VOICE_INDEX(SC_VOICE_ORGAN)] = {
        .osc = { { ROW_GLASS, 1, 1.0f, 0.0f, 0.0f, 1.0f, 2.0f },
                 { ROW_GLASS, 1, 0.35f, 12.0f, 0.0f, 0.3f, 1.2f } },
        .detune = 2.0f, .detune_motion = 7.0f, .level = 1.5289f, .sub = 0.2f, .attack_ms = 2.0f,
        .decay_ms = 100.0f, .sustain = 1.0f, .release_ms = 14.0f, .cut = 2.4f, .cut_key = 0.3f,
        .cut_vel = 0.5f, .damp = 1.6f, .env_oct = 1.2f, .env_ms = 25.0f, .env_pos = 0.35f,
        .lfo_hz = 6.2f, .lfo_cut = 0.4f, .vib_motion = 0.2f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Squeezebox: two reeds beating, one an octave up. */
    [SC_VOICE_INDEX(SC_VOICE_SQUEEZE)] = {
        .osc = { { ROW_CLASSIC, 2, 1.0f, 0.0f, 2.3f, 3.0f, 3.8f },
                 { ROW_CLASSIC, 1, 0.28f, 12.0f, 1.0f, 2.0f, 3.0f } },
        .detune = 8.0f, .detune_motion = 8.0f, .level = 1.4924f, .sub = 0.1f, .attack_ms = 20.0f,
        .decay_ms = 300.0f, .sustain = 0.92f, .release_ms = 32.0f, .cut = 1.5f, .cut_key = 0.4f,
        .cut_vel = 0.8f, .damp = 1.3f, .lfo_hz = 5.5f, .lfo_cut = 0.3f, .tone_mid = 0.3f,
        .shape_mid = 0.25f },
    /* Crystal bell: bell partials that thin to glass. */
    [SC_VOICE_INDEX(SC_VOICE_BELLS)] = {
        .osc = { { ROW_GLASS, 1, 1.0f, 0.0f, 1.6f, 2.5f, 3.0f },
                 { ROW_GLASS, 1, 0.3f, 12.0f, 1.0f, 2.0f, 3.0f } },
        .detune = 3.0f, .detune_motion = 9.0f, .level = 1.478f, .sub = 0.35f, .attack_ms = 1.0f,
        .decay_ms = 420.0f, .sustain = 0.4f, .fade_s = 1.1f, .release_ms = 80.0f, .cut = 1.2f,
        .cut_key = 0.5f, .cut_vel = 1.4f, .damp = 1.5f, .env_oct = 1.8f, .env_ms = 300.0f,
        .lfo_hz = 0.7f, .lfo_cut = 0.5f, .lfo_pos = 0.4f, .tone_mid = 0.3f, .shape_mid = 0.25f,
        .scatter = 1 },
    /* Soft pluck: rounded string, filter shut within a beat. */
    [SC_VOICE_INDEX(SC_VOICE_NYLON)] = {
        .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 0.1f, 0.6f, 1.6f } },
        .detune_motion = 6.0f, .level = 1.8965f, .sub = 0.3f, .attack_ms = 1.2f,
        .decay_ms = 260.0f, .sustain = 0.4f, .fade_s = 0.7f, .release_ms = 40.0f, .cut_key = 0.5f,
        .cut_vel = 1.6f, .damp = 1.3f, .env_oct = 2.2f, .env_ms = 70.0f, .lfo_hz = 5.0f,
        .lfo_cut = 0.4f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Muted pluck: palm mute: tick, a little pitch, gone. */
    [SC_VOICE_INDEX(SC_VOICE_MUTED)] = {
        .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 0.6f, 1.2f, 3.0f } },
        .detune_motion = 6.0f, .level = 3.3518f, .sub = 0.2f, .attack_ms = 0.5f,
        .decay_ms = 48.0f, .sustain = 0.18f, .fade_s = 0.16f, .release_ms = 11.0f, .cut = -0.1f,
        .cut_key = 0.5f, .cut_vel = 1.6f, .damp = 0.9f, .env_oct = 2.6f, .env_ms = 26.0f,
        .lfo_hz = 3.0f, .lfo_cut = 0.8f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Rave stab: stacked saws, one hit, shut before the next 16th. */
    [SC_VOICE_INDEX(SC_VOICE_STAB)] = {
        .osc = { { ROW_CLASSIC, 3, 1.0f, 0.0f, 0.6f, 1.2f, 3.0f },
                 { ROW_CLASSIC, 1, 0.4f, 12.0f, 0.6f, 1.0f, 2.0f } },
        .detune = 9.0f, .detune_motion = 16.0f, .level = 1.9016f, .sub = 0.2f, .attack_ms = 1.0f,
        .decay_ms = 120.0f, .sustain = 0.35f, .fade_s = 0.45f, .release_ms = 16.0f, .cut = 0.7f,
        .cut_key = 0.4f, .cut_vel = 1.2f, .damp = 0.85f, .env_oct = 2.2f, .env_ms = 85.0f,
        .lfo_hz = 1.0f, .lfo_cut = 0.8f, .tone_mid = 0.3f, .shape_mid = 0.25f, .scatter = 1 },
    /* String band: wide string machine, quick enough to play chords on. */
    [SC_VOICE_INDEX(SC_VOICE_STRINGS)] = {
        .osc = { { ROW_CLASSIC, 4, 1.0f, 0.0f, 0.5f, 1.0f, 2.6f },
                 { ROW_CLASSIC, 2, 0.35f, 12.0f, 0.5f, 1.0f, 2.0f } },
        .detune = 11.0f, .detune_motion = 12.0f, .level = 1.1964f, .sub = 0.1f,
        .attack_ms = 45.0f, .decay_ms = 900.0f, .sustain = 0.92f, .fade_s = 20.0f,
        .release_ms = 90.0f, .cut = 1.9f, .cut_key = 0.4f, .cut_vel = 0.6f, .damp = 1.6f,
        .lfo_hz = 0.7f, .lfo_cut = 0.5f, .vib_motion = 0.12f, .tone_mid = 0.3f,
        .shape_mid = 0.25f, .scatter = 1 },
    /* Slow pad: opens over a second, warm at the bottom. */
    [SC_VOICE_INDEX(SC_VOICE_PAD)] = {
        .osc = { { ROW_CLASSIC, 3, 1.0f, 0.0f, 0.2f, 0.9f, 2.4f },
                 { ROW_GLASS, 2, 0.4f, 12.0f, 0.0f, 1.0f, 3.0f } },
        .detune = 8.0f, .detune_motion = 14.0f, .level = 0.8638f, .sub = 0.5f,
        .attack_ms = 200.0f, .decay_ms = 900.0f, .sustain = 0.95f, .release_ms = 200.0f,
        .cut = 0.2f, .cut_key = 0.4f, .cut_vel = 0.6f, .damp = 1.4f, .env_oct = 1.4f,
        .env_attack_ms = 1100.0f, .env_ms = 2500.0f, .lfo_hz = 0.25f, .lfo_cut = 1.1f,
        .lfo_pos = 0.4f, .tone_mid = 0.3f, .shape_mid = 0.25f, .scatter = 1 },
    /* Vowel choir: ooh to aah on Shape; the vowel follows the pitch, so keep it mid-range. */
    [SC_VOICE_INDEX(SC_VOICE_CHOIR)] = {
        .osc = { { ROW_GROWL, 3, 1.0f, 0.0f, 2.0f, 2.5f, 3.6f },
                 { ROW_GLASS, 1, 0.2f, 0.0f, 0.0f, 0.0f, 1.0f } },
        .detune = 9.0f, .detune_motion = 9.0f, .level = 1.4203f, .sub = 0.25f, .attack_ms = 80.0f,
        .decay_ms = 900.0f, .sustain = 0.95f, .release_ms = 120.0f, .cut = 1.3f, .cut_key = 0.2f,
        .cut_vel = 0.6f, .damp = 1.5f, .lfo_hz = 5.1f, .lfo_delay_s = 0.3f, .lfo_pos = 0.25f,
        .vib = 0.06f, .vib_motion = 0.25f, .tone_mid = 0.3f, .shape_mid = 0.25f, .scatter = 1 },
    /* Synth brass: saws that scoop in and open just after the note. */
    [SC_VOICE_INDEX(SC_VOICE_BRASS)] = {
        .osc = { { ROW_CLASSIC, 3, 1.0f, 0.0f, 0.5f, 1.0f, 2.4f } },
        .detune = 6.0f, .detune_motion = 8.0f, .level = 1.348f, .sub = 0.15f, .attack_ms = 8.0f,
        .decay_ms = 300.0f, .sustain = 0.82f, .fade_s = 8.0f, .release_ms = 30.0f, .cut = 0.4f,
        .cut_key = 0.4f, .cut_vel = 1.6f, .damp = 1.25f, .env_oct = 1.7f, .env_attack_ms = 40.0f,
        .env_ms = 320.0f, .lfo_hz = 5.4f, .lfo_delay_s = 0.25f, .lfo_cut = 0.4f,
        .vib_motion = 0.2f, .slide_semi = -0.7f, .slide_ms = 22.0f, .tone_mid = 0.3f,
        .shape_mid = 0.25f, .scatter = 1 },
    /* Solo horn: one saw, scooped, late vibrato. */
    [SC_VOICE_INDEX(SC_VOICE_TRUMPET)] = {
        .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 0.6f, 1.1f, 2.6f } },
        .detune_motion = 5.0f, .level = 1.7186f, .sub = 0.2f, .attack_ms = 8.0f,
        .decay_ms = 300.0f, .sustain = 0.86f, .fade_s = 12.0f, .release_ms = 32.0f, .cut = 0.8f,
        .cut_key = 0.5f, .cut_vel = 1.4f, .damp = 1.1f, .env_oct = 1.0f, .env_attack_ms = 28.0f,
        .env_ms = 350.0f, .lfo_hz = 5.4f, .lfo_delay_s = 0.25f, .lfo_cut = 0.3f, .vib = 0.1f,
        .vib_motion = 0.4f, .slide_semi = -0.6f, .slide_ms = 18.0f, .glide_ms = 16.0f,
        .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Breath flute: stepped triangle under a little air. */
    [SC_VOICE_INDEX(SC_VOICE_FLUTE)] = {
        .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 0.0f, 0.08f, 0.6f } },
        .detune_motion = 4.0f, .level = 1.3511f, .sub = 0.4f, .noise = 0.05f, .attack_ms = 30.0f,
        .decay_ms = 300.0f, .sustain = 0.92f, .release_ms = 45.0f, .cut = 0.8f, .cut_key = 0.6f,
        .cut_vel = 1.2f, .damp = 1.2f, .env_oct = 0.6f, .env_ms = 60.0f, .lfo_hz = 5.2f,
        .lfo_delay_s = 0.25f, .lfo_cut = 0.5f, .vib = 0.1f, .vib_motion = 0.35f,
        .glide_ms = 14.0f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Hollow reed: square wave behind a soft filter. */
    [SC_VOICE_INDEX(SC_VOICE_CLARINET)] = {
        .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 1.8f, 2.0f, 2.7f } },
        .detune_motion = 4.0f, .level = 1.3279f, .sub = 0.45f, .attack_ms = 18.0f,
        .decay_ms = 300.0f, .sustain = 0.94f, .release_ms = 36.0f, .cut = 0.5f, .cut_key = 0.5f,
        .cut_vel = 1.4f, .damp = 1.2f, .env_oct = 0.5f, .env_attack_ms = 25.0f, .env_ms = 300.0f,
        .lfo_hz = 5.0f, .lfo_delay_s = 0.3f, .lfo_cut = 0.3f, .vib = 0.03f, .vib_motion = 0.35f,
        .glide_ms = 14.0f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Bowed solo: saw with a vowel behind it for the body of the box. */
    [SC_VOICE_INDEX(SC_VOICE_FIDDLE)] = {
        .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 0.5f, 1.0f, 2.6f },
                 { ROW_GROWL, 1, 0.4f, 0.0f, 2.0f, 3.0f, 4.0f } },
        .detune = 4.0f, .detune_motion = 6.0f, .level = 1.7294f, .sub = 0.1f, .attack_ms = 34.0f,
        .decay_ms = 400.0f, .sustain = 0.92f, .fade_s = 15.0f, .release_ms = 42.0f, .cut = 1.4f,
        .cut_key = 0.4f, .cut_vel = 1.2f, .damp = 1.2f, .lfo_hz = 5.8f, .lfo_delay_s = 0.18f,
        .lfo_cut = 0.3f, .vib = 0.14f, .vib_motion = 0.35f, .slide_semi = -0.4f,
        .slide_ms = 25.0f, .glide_ms = 30.0f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Round bass: soft-fronted string bass over a clean sine. */
    [SC_VOICE_INDEX(SC_VOICE_FINGER)] = {
        .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 0.0f, 0.7f, 1.6f } },
        .detune_motion = 4.0f, .level = 1.6216f, .sub = 0.7f, .attack_ms = 2.0f,
        .decay_ms = 260.0f, .sustain = 0.62f, .fade_s = 2.0f, .release_ms = 18.0f, .cut = -1.0f,
        .cut_key = 0.5f, .cut_vel = 1.6f, .damp = 1.1f, .env_oct = 2.0f, .env_ms = 70.0f,
        .lfo_hz = 5.0f, .lfo_cut = 0.6f, .slide_semi = 2.0f, .slide_ms = 5.0f, .glide_ms = 16.0f,
        .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Pick bass: click and wire, holds up under guitars. */
    [SC_VOICE_INDEX(SC_VOICE_PICK)] = {
        .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 0.5f, 1.1f, 3.2f } },
        .detune_motion = 5.0f, .level = 1.7516f, .sub = 0.5f, .attack_ms = 0.8f,
        .decay_ms = 300.0f, .sustain = 0.7f, .fade_s = 2.5f, .release_ms = 15.0f, .cut = -0.1f,
        .cut_key = 0.5f, .cut_vel = 1.5f, .damp = 1.0f, .env_oct = 2.4f, .env_ms = 38.0f,
        .lfo_hz = 5.0f, .lfo_cut = 0.8f, .slide_semi = 2.0f, .slide_ms = 4.0f, .tone_mid = 0.3f,
        .shape_mid = 0.25f },
    /* Sub bass: a sine with a little triangle so small speakers show it. */
    [SC_VOICE_INDEX(SC_VOICE_SUB)] = {
        .osc = { { ROW_CLASSIC, 1, 0.35f, 0.0f, 0.0f, 0.1f, 1.2f } },
        .detune_motion = 4.0f, .level = 1.7046f, .sub = 1.0f, .attack_ms = 3.0f,
        .decay_ms = 200.0f, .sustain = 0.92f, .fade_s = 6.0f, .release_ms = 20.0f, .cut = -0.2f,
        .cut_key = 0.5f, .cut_vel = 1.2f, .damp = 1.4f, .lfo_hz = 5.0f, .lfo_cut = 0.6f,
        .glide_ms = 22.0f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Rubber bass: square and saw, the filter bounces on every note. */
    [SC_VOICE_INDEX(SC_VOICE_SYNTH_BASS)] = {
        .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 1.0f, 2.1f, 3.4f },
                 { ROW_CLASSIC, 1, 0.5f, 0.0f, 1.0f, 1.0f, 2.0f } },
        .detune = 5.0f, .detune_motion = 8.0f, .level = 1.3257f, .sub = 0.45f, .attack_ms = 1.0f,
        .decay_ms = 240.0f, .sustain = 0.72f, .fade_s = 4.0f, .release_ms = 15.0f, .cut = -1.0f,
        .cut_key = 0.5f, .cut_vel = 1.4f, .damp = 0.85f, .env_oct = 2.7f, .env_ms = 110.0f,
        .lfo_hz = 5.0f, .lfo_cut = 0.9f, .glide_ms = 18.0f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Acid bass: one saw and a filter close to whistling; slides when notes overlap. */
    [SC_VOICE_INDEX(SC_VOICE_ACID)] = {
        .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 0.8f, 1.0f, 2.2f } },
        .level = 1.9617f, .sub = 0.12f, .attack_ms = 1.0f, .decay_ms = 500.0f, .sustain = 0.7f,
        .fade_s = 3.0f, .release_ms = 14.0f, .cut = -1.0f, .cut_key = 0.3f, .cut_vel = 2.2f,
        .damp = 0.26f, .env_oct = 2.6f, .env_ms = 130.0f, .lfo_hz = 3.0f, .lfo_cut = 1.2f,
        .glide_ms = 40.0f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Square lead: plain square, steady, late vibrato. */
    [SC_VOICE_INDEX(SC_VOICE_SQUARE)] = {
        .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 1.8f, 2.0f, 3.4f } },
        .detune_motion = 6.0f, .level = 1.7688f, .sub = 0.1f, .attack_ms = 3.0f,
        .decay_ms = 300.0f, .sustain = 0.9f, .fade_s = 15.0f, .release_ms = 28.0f, .cut = 1.7f,
        .cut_key = 0.5f, .cut_vel = 1.2f, .damp = 1.2f, .env_oct = 0.7f, .env_ms = 200.0f,
        .lfo_hz = 5.6f, .lfo_delay_s = 0.22f, .lfo_cut = 0.3f, .vib = 0.1f, .vib_motion = 0.45f,
        .glide_ms = 14.0f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Mono saw: two saws, resonant, in front of the band. */
    [SC_VOICE_INDEX(SC_VOICE_SAW)] = {
        .osc = { { ROW_CLASSIC, 2, 1.0f, 0.0f, 0.6f, 1.0f, 2.6f } },
        .detune = 5.0f, .detune_motion = 12.0f, .level = 1.7914f, .sub = 0.2f, .attack_ms = 2.0f,
        .decay_ms = 300.0f, .sustain = 0.88f, .fade_s = 15.0f, .release_ms = 28.0f, .cut = 1.4f,
        .cut_key = 0.5f, .cut_vel = 1.4f, .damp = 0.75f, .env_oct = 1.2f, .env_ms = 260.0f,
        .lfo_hz = 5.6f, .lfo_delay_s = 0.22f, .lfo_cut = 0.4f, .vib = 0.08f, .vib_motion = 0.45f,
        .glide_ms = 22.0f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Whistle: a sine that slides up to its notes. */
    [SC_VOICE_INDEX(SC_VOICE_WHISTLE)] = {
        .osc = { { ROW_GLASS, 1, 1.0f, 0.0f, 0.0f, 0.04f, 0.8f } },
        .level = 1.81f, .noise = 0.018f, .attack_ms = 16.0f, .decay_ms = 300.0f, .sustain = 0.95f,
        .release_ms = 36.0f, .cut = 0.6f, .cut_key = 0.8f, .cut_vel = 1.4f, .damp = 1.0f,
        .lfo_hz = 5.4f, .lfo_delay_s = 0.18f, .lfo_cut = 0.4f, .vib = 0.18f, .vib_motion = 0.4f,
        .slide_semi = -1.2f, .slide_ms = 30.0f, .glide_ms = 42.0f, .tone_mid = 0.3f,
        .shape_mid = 0.25f },
    /* Glide lead: slow portamento between held notes, square over saw. */
    [SC_VOICE_INDEX(SC_VOICE_GLIDE)] = {
        .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 1.2f, 2.0f, 3.4f },
                 { ROW_CLASSIC, 1, 0.6f, 0.0f, 1.0f, 1.0f, 2.4f } },
        .detune = 5.0f, .detune_motion = 9.0f, .level = 1.3533f, .sub = 0.25f, .attack_ms = 4.0f,
        .decay_ms = 300.0f, .sustain = 0.92f, .fade_s = 15.0f, .release_ms = 50.0f, .cut = 1.0f,
        .cut_key = 0.5f, .cut_vel = 1.2f, .damp = 0.9f, .env_oct = 0.8f, .env_attack_ms = 20.0f,
        .env_ms = 400.0f, .lfo_hz = 5.0f, .lfo_delay_s = 0.3f, .lfo_cut = 0.4f, .vib = 0.08f,
        .vib_motion = 0.4f, .glide_ms = 85.0f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Seq pluck: one saw, the filter rings and is shut before the next step. */
    [SC_VOICE_INDEX(SC_VOICE_SEQ_PLUCK)] = {
        .osc = { { ROW_CLASSIC, 1, 1.0f, 0.0f, 0.6f, 1.0f, 2.6f },
                 { ROW_CLASSIC, 1, 0.35f, 12.0f, 1.0f, 2.0f, 3.0f } },
        .detune = 4.0f, .detune_motion = 8.0f, .level = 2.0188f, .sub = 0.15f, .attack_ms = 1.0f,
        .decay_ms = 110.0f, .sustain = 0.25f, .fade_s = 0.5f, .release_ms = 40.0f, .cut = -0.1f,
        .cut_key = 0.5f, .cut_vel = 1.5f, .damp = 0.36f, .env_oct = 3.0f, .env_ms = 70.0f,
        .lfo_hz = 0.5f, .lfo_cut = 1.2f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Poly synth: two saws a little apart, half brass, half keys. */
    [SC_VOICE_INDEX(SC_VOICE_POLY_SYNTH)] = {
        .osc = { { ROW_CLASSIC, 2, 1.0f, 0.0f, 0.6f, 1.1f, 2.8f },
                 { ROW_CLASSIC, 1, 0.3f, -12.0f, 1.0f, 2.0f, 2.0f } },
        .detune = 6.0f, .detune_motion = 9.0f, .level = 1.8844f, .sub = 0.1f, .attack_ms = 3.0f,
        .decay_ms = 420.0f, .sustain = 0.6f, .fade_s = 5.0f, .release_ms = 45.0f, .cut = 0.7f,
        .cut_key = 0.4f, .cut_vel = 1.6f, .damp = 1.0f, .env_oct = 1.7f, .env_ms = 380.0f,
        .lfo_hz = 0.5f, .lfo_cut = 0.6f, .tone_mid = 0.3f, .shape_mid = 0.25f, .scatter = 1 },
    /* Sweep pad: saws behind a ringing filter that takes two seconds to open and close. */
    [SC_VOICE_INDEX(SC_VOICE_SWEEP_PAD)] = {
        .osc = { { ROW_CLASSIC, 4, 1.0f, 0.0f, 0.5f, 1.0f, 2.6f } },
        .detune = 9.0f, .detune_motion = 12.0f, .level = 0.9515f, .sub = 0.35f,
        .attack_ms = 140.0f, .decay_ms = 900.0f, .sustain = 0.95f, .release_ms = 180.0f,
        .cut = -0.4f, .cut_key = 0.4f, .cut_vel = 0.6f, .damp = 0.5f, .env_oct = 2.8f,
        .env_attack_ms = 1300.0f, .env_ms = 1500.0f, .lfo_hz = 0.2f, .lfo_cut = 0.9f,
        .tone_mid = 0.3f, .shape_mid = 0.25f, .scatter = 1 },
    /* Travel pad: a ringing edge climbs sixteen waves and comes down again. */
    [SC_VOICE_INDEX(SC_VOICE_TRAVEL_PAD)] = {
        .osc = { { ROW_SWEEP, 3, 1.0f, 0.0f, 0.0f, 1.5f, 7.0f },
                 { ROW_CLASSIC, 2, 0.22f, 0.0f, 0.5f, 1.0f, 1.0f } },
        .detune = 6.0f, .detune_motion = 8.0f, .level = 0.9897f, .sub = 0.3f, .attack_ms = 90.0f,
        .decay_ms = 900.0f, .sustain = 0.95f, .release_ms = 170.0f, .cut = 1.9f, .cut_key = 0.3f,
        .cut_vel = 1.4f, .damp = 1.5f, .lfo_hz = 0.3f, .lfo_cut = 0.5f, .tone_mid = 0.3f,
        .shape_mid = 0.25f, .scan = 11.5f, .scan_ms = 2400.0f, .scan_way = SCAN_SWING,
        .scatter = 1 },
    /* Talk lead: every note opens from oo through ah to ee; Motion makes it chew. */
    [SC_VOICE_INDEX(SC_VOICE_TALK_LEAD)] = {
        .osc = { { ROW_MOUTH, 1, 1.0f, 0.0f, 2.5f, 5.0f, 7.0f },
                 { ROW_MOUTH, 1, 0.5f, 0.0f, 2.5f, 5.0f, 7.0f } },
        .detune = 6.0f, .detune_motion = 8.0f, .level = 1.7478f, .sub = 0.12f, .attack_ms = 6.0f,
        .decay_ms = 400.0f, .sustain = 0.88f, .fade_s = 15.0f, .release_ms = 40.0f, .cut = 1.7f,
        .cut_key = 0.4f, .cut_vel = 1.4f, .damp = 1.1f, .lfo_hz = 5.2f, .lfo_delay_s = 0.3f,
        .lfo_pos = 1.2f, .vib = 0.09f, .vib_motion = 0.3f, .slide_semi = -0.7f, .slide_ms = 20.0f,
        .glide_ms = 32.0f, .tone_mid = 0.3f, .shape_mid = 0.25f, .scan = -5.0f, .scan_ms = 420.0f },
    /* Scan bass: hits at the torn end of the table, lands on a round note. */
    [SC_VOICE_INDEX(SC_VOICE_SCAN_BASS)] = {
        .osc = { { ROW_SYNC, 1, 1.0f, 0.0f, 0.0f, 0.8f, 5.0f } },
        .detune_motion = 4.0f, .level = 1.8728f, .sub = 0.6f, .attack_ms = 0.5f,
        .decay_ms = 240.0f, .sustain = 0.7f, .fade_s = 3.0f, .release_ms = 16.0f, .cut = 1.5f,
        .cut_key = 0.4f, .cut_vel = 1.4f, .damp = 0.9f, .env_oct = 1.4f, .env_ms = 90.0f,
        .lfo_hz = 4.5f, .lfo_delay_s = 0.1f, .lfo_cut = 0.8f, .slide_semi = 10.0f,
        .slide_ms = 4.0f, .glide_ms = 18.0f, .tone_mid = 0.3f, .shape_mid = 0.25f, .scan = 9.5f,
        .scan_ms = 300.0f },
    /* Tower bell: a crowd of partials, minor third and all, thins out to the hum. */
    [SC_VOICE_INDEX(SC_VOICE_TOWER_BELL)] = {
        .osc = { { ROW_CHIME, 2, 1.0f, CHIME_SEMI, 5.0f, 4.6f, 2.0f } },
        .detune = 1.6f, .detune_motion = 4.0f, .level = 1.5223f, .attack_ms = 0.8f,
        .decay_ms = 700.0f, .sustain = 0.42f, .fade_s = 1.5f, .release_ms = 170.0f, .cut = 2.2f,
        .cut_key = 0.3f, .cut_vel = 2.0f, .damp = 1.6f, .lfo_hz = 0.6f, .lfo_cut = 0.4f,
        .tone_mid = 0.3f, .shape_mid = 0.25f, .scan = -4.6f, .scan_ms = 2200.0f },
    /* Glass pluck: partials far apart, tumbling down to the bare note. */
    [SC_VOICE_INDEX(SC_VOICE_GLASS_PLUCK)] = {
        .osc = { { ROW_PRISM, 1, 1.0f, 0.0f, 0.0f, 0.4f, 3.0f },
                 { ROW_PRISM, 1, 0.28f, 12.0f, 0.0f, 0.0f, 2.0f } },
        .detune = 4.0f, .detune_motion = 8.0f, .level = 2.1014f, .sub = 0.2f, .attack_ms = 0.8f,
        .decay_ms = 240.0f, .sustain = 0.35f, .fade_s = 0.7f, .release_ms = 75.0f, .cut = 2.8f,
        .cut_key = 0.4f, .cut_vel = 1.4f, .damp = 1.5f, .env_oct = 0.8f, .env_ms = 120.0f,
        .lfo_hz = 0.8f, .lfo_cut = 0.6f, .tone_mid = 0.3f, .shape_mid = 0.25f, .scan = 6.4f,
        .scan_ms = 420.0f },
    /* Step keys: a held chord jumps from wave to wave, eight steps a round. */
    [SC_VOICE_INDEX(SC_VOICE_STEP_KEYS)] = {
        .osc = { { ROW_PRISM, 2, 1.0f, 0.0f, 0.0f, 0.0f, 2.5f },
                 { ROW_CLASSIC, 1, 0.18f, -12.0f, 0.0f, 1.0f, 2.0f } },
        .detune = 4.0f, .detune_motion = 9.0f, .level = 1.6924f, .sub = 0.15f, .attack_ms = 2.0f,
        .decay_ms = 600.0f, .sustain = 0.7f, .fade_s = 5.0f, .release_ms = 60.0f, .cut = 2.5f,
        .cut_key = 0.4f, .cut_vel = 1.8f, .damp = 1.3f, .lfo_hz = 0.4f, .lfo_cut = 0.6f,
        .tone_mid = 0.3f, .shape_mid = 0.25f, .scan = 7.0f, .scan_ms = 125.0f,
        .scan_way = SCAN_STEPS, .scatter = 1 },
    /* Bloom keys: struck hollow, the light comes on while the note is held. */
    [SC_VOICE_INDEX(SC_VOICE_BLOOM_KEYS)] = {
        .osc = { { ROW_BLOOM, 2, 1.0f, 0.0f, 3.0f, 4.4f, 5.0f } },
        .detune = 3.5f, .detune_motion = 6.0f, .level = 1.4791f, .sub = 0.3f, .attack_ms = 2.0f,
        .decay_ms = 700.0f, .sustain = 0.6f, .fade_s = 4.0f, .release_ms = 45.0f, .cut = 1.4f,
        .cut_key = 0.4f, .cut_vel = 2.2f, .damp = 1.3f, .lfo_hz = 0.5f, .lfo_cut = 0.6f,
        .tone_mid = 0.3f, .shape_mid = 0.25f, .scan = -4.4f, .scan_ms = 1300.0f, .scatter = 1 },
    /* Wide stack: five torn saws side by side, falling through the table together. */
    [SC_VOICE_INDEX(SC_VOICE_WIDE_STACK)] = {
        .osc = { { ROW_SYNC, 5, 1.0f, 0.0f, 0.0f, 1.0f, 6.0f },
                 { ROW_CLASSIC, 1, 0.25f, 12.0f, 1.0f, 1.0f, 2.0f } },
        .detune = 11.0f, .detune_motion = 14.0f, .level = 1.5258f, .sub = 0.3f, .attack_ms = 2.0f,
        .decay_ms = 450.0f, .sustain = 0.75f, .fade_s = 6.0f, .release_ms = 60.0f, .cut = 2.4f,
        .cut_key = 0.3f, .cut_vel = 1.2f, .damp = 1.2f, .env_oct = 0.8f, .env_ms = 300.0f,
        .lfo_hz = 0.5f, .lfo_cut = 0.5f, .tone_mid = 0.3f, .shape_mid = 0.25f, .scan = 9.0f,
        .scan_ms = 900.0f, .scatter = 1 }
};

static const wave_patch k_kits[SC_KIT_BANKED][SC_BAND_DV_COUNT] = {
    [SC_KIT_TIGHT] = {
        [SC_BAND_DV_KICK] = { BODY(54.0f, 0.9247f, 56.0f, 26.0f, 9.0f),
            HISS(0.5548f, 3.5f, FILT_LOW, 2.6f, 1.0f) },
        [SC_BAND_DV_SNARE] = { BODY(225.0f, 0.5822f, 24.0f, 9.0f, 5.0f),
            HISS(0.4991f, 22.0f, FILT_HIGH, 0.8f, 1.0f),
            .sustain = 0.25f, .fade_s = 0.05f },
        [SC_BAND_DV_XSTICK] = { BODY(1150.0f, 0.5373f, 4.34f, 5.0f, 2.0f),
            HISS(1.1514f, 3.72f, FILT_BAND, 1.5f, 0.6f) },
        [SC_BAND_DV_HH_CLOSED] = { METAL(1.1636f),
            .hz = 1430.0f,
            HISS(0.6197f, 8.06f, FILT_HIGH, 2.7f, 0.9f) },
        [SC_BAND_DV_HH_OPEN] = { METAL(1.2945f),
            .hz = 1430.0f,
            HISS(0.698f, 49.6f, FILT_HIGH, 2.7f, 0.9f) },
        [SC_BAND_DV_HH_PEDAL] = { METAL(0.7588f),
            .hz = 1180.0f,
            HISS(0.4047f, 5.58f, FILT_HIGH, 2.3f, 1.1f) },
        [SC_BAND_DV_RIDE] = { METAL(2.6651f),
            .hz = 1720.0f,
            HISS(0.2792f, 12.4f, FILT_HIGH, 2.3f, 1.0f),
            .sustain = 0.45f, .fade_s = 0.0806f },
        [SC_BAND_DV_CRASH] = { METAL(0.7279f),
            .hz = 1290.0f,
            HISS(0.8644f, 37.2f, FILT_HIGH, 2.1f, 1.2f),
            .sustain = 0.55f, .fade_s = 0.1302f },
        [SC_BAND_DV_TOM_LOW] = { BODY(82.0f, 1.058f, 55.8f, 11.0f, 26.0f),
            HISS(0.4761f, 4.34f, FILT_LOW, 1.2f, 1.2f) },
        [SC_BAND_DV_TOM_MID] = { BODY(116.0f, 1.0268f, 49.6f, 11.0f, 23.0f),
            HISS(0.4621f, 4.34f, FILT_LOW, 1.4f, 1.2f) },
        [SC_BAND_DV_TOM_HI] = { BODY(164.0f, 1.0423f, 43.4f, 11.0f, 20.0f),
            HISS(0.469f, 4.34f, FILT_LOW, 1.6f, 1.2f) },
        [SC_BAND_DV_TOM_FLOOR] = { BODY(62.0f, 1.0593f, 64.48f, 11.0f, 30.0f),
            HISS(0.4767f, 4.34f, FILT_LOW, 1.0f, 1.2f) }
    },
    [SC_KIT_MACHINE] = {
        [SC_BAND_DV_KICK] = { BODY(46.0f, 0.6361f, 210.0f, 16.0f, 22.0f),
            HISS(0.159f, 2.5f, FILT_LOW, 1.2f, 1.2f) },
        [SC_BAND_DV_SNARE] = { BODY(180.0f, 0.5256f, 60.0f, 5.0f, 10.0f),
            HISS(0.4818f, 45.0f, FILT_HIGH, 1.2f, 1.1f),
            .sustain = 0.4f, .fade_s = 0.1f },
        [SC_BAND_DV_XSTICK] = { BODY(1667.0f, 0.3949f, 10.0f, 2.0f, 2.0f),
            HISS(0.3949f, 4.0f, FILT_BAND, 1.4f, 0.4f) },
        [SC_BAND_DV_HH_CLOSED] = { METAL(2.8848f),
            .hz = 1010.0f,
            HISS(0.3245f, 16.0f, FILT_HIGH, 2.9f, 0.8f) },
        [SC_BAND_DV_HH_OPEN] = { METAL(2.9782f),
            .hz = 1010.0f,
            HISS(0.3504f, 110.0f, FILT_HIGH, 2.9f, 0.8f) },
        [SC_BAND_DV_HH_PEDAL] = { METAL(2.0076f),
            .hz = 900.0f,
            HISS(0.2008f, 11.0f, FILT_HIGH, 2.7f, 0.9f) },
        [SC_BAND_DV_RIDE] = { METAL(1.6265f),
            .hz = 540.0f,
            HISS(0.0018f, 45.0f, FILT_BAND, 0.1f, 0.8f),
            .sustain = 0.4f, .fade_s = 0.11f },
        [SC_BAND_DV_CRASH] = { METAL(1.8864f),
            .hz = 820.0f,
            HISS(0.8084f, 90.0f, FILT_HIGH, 2.2f, 1.2f),
            .sustain = 0.55f, .fade_s = 0.26f },
        [SC_BAND_DV_TOM_LOW] = { BODY(92.0f, 0.8308f, 130.0f, 8.0f, 40.0f),
            HISS(0.1246f, 5.0f, FILT_LOW, 0.8f, 1.2f) },
        [SC_BAND_DV_TOM_MID] = { BODY(128.0f, 0.8337f, 115.0f, 8.0f, 40.0f),
            HISS(0.1251f, 5.0f, FILT_LOW, 0.8f, 1.2f) },
        [SC_BAND_DV_TOM_HI] = { BODY(178.0f, 0.8356f, 100.0f, 8.0f, 40.0f),
            HISS(0.1253f, 5.0f, FILT_LOW, 0.8f, 1.2f) },
        [SC_BAND_DV_TOM_FLOOR] = { BODY(70.0f, 0.8346f, 150.0f, 8.0f, 40.0f),
            HISS(0.1252f, 5.0f, FILT_LOW, 0.8f, 1.2f) }
    },
    [SC_KIT_BRUSH] = {
        [SC_BAND_DV_KICK] = { BODY(54.0f, 0.7525f, 75.0f, 14.0f, 18.0f),
            HISS(0.1881f, 6.0f, FILT_LOW, 0.4f, 1.4f) },
        [SC_BAND_DV_SNARE] = { BODY(200.0f, 0.1766f, 30.0f, 4.0f, 8.0f),
            HISS(1.0596f, 45.0f, FILT_BAND, 1.7f, 1.5f),
            .sustain = 0.45f, .fade_s = 0.1f },
        [SC_BAND_DV_XSTICK] = { BODY(560.0f, 0.3006f, 13.0f, 3.0f, 3.0f),
            HISS(0.451f, 6.0f, FILT_BAND, 0.8f, 0.8f) },
        [SC_BAND_DV_HH_CLOSED] = { METAL(0.33f),
            .hz = 1290.0f,
            HISS(0.4125f, 22.0f, FILT_HIGH, 2.4f, 1.3f) },
        [SC_BAND_DV_HH_OPEN] = { METAL(1.1069f),
            .hz = 1430.0f,
            HISS(0.5968f, 68.0f, FILT_HIGH, 2.7f, 0.9f) },
        [SC_BAND_DV_HH_PEDAL] = { METAL(0.6496f),
            .hz = 1180.0f,
            HISS(0.3465f, 7.65f, FILT_HIGH, 2.3f, 1.1f) },
        [SC_BAND_DV_RIDE] = { METAL(1.3792f),
            .hz = 1430.0f,
            HISS(0.2586f, 30.0f, FILT_HIGH, 2.0f, 1.2f),
            .sustain = 0.5f, .fade_s = 0.17f },
        [SC_BAND_DV_CRASH] = { METAL(0.7188f),
            .hz = 1290.0f,
            HISS(0.8535f, 51.0f, FILT_HIGH, 2.1f, 1.2f),
            .sustain = 0.55f, .fade_s = 0.1785f },
        [SC_BAND_DV_TOM_LOW] = { BODY(82.0f, 1.0423f, 76.5f, 11.0f, 26.0f),
            HISS(0.469f, 5.95f, FILT_LOW, 1.2f, 1.2f) },
        [SC_BAND_DV_TOM_MID] = { BODY(116.0f, 1.0151f, 68.0f, 11.0f, 23.0f),
            HISS(0.4568f, 5.95f, FILT_LOW, 1.4f, 1.2f) },
        [SC_BAND_DV_TOM_HI] = { BODY(164.0f, 1.028f, 59.5f, 11.0f, 20.0f),
            HISS(0.4626f, 5.95f, FILT_LOW, 1.6f, 1.2f) },
        [SC_BAND_DV_TOM_FLOOR] = { BODY(62.0f, 1.0399f, 88.4f, 11.0f, 30.0f),
            HISS(0.468f, 5.95f, FILT_LOW, 1.0f, 1.2f) }
    },
    [SC_KIT_HAND] = {
        [SC_BAND_DV_KICK] = { BODY(65.0f, 1.0852f, 72.0f, 9.0f, 12.0f),
            HISS(0.5426f, 5.0f, FILT_BAND, -0.6f, 1.0f) },
        [SC_BAND_DV_SNARE] = { BODY(330.0f, 0.7373f, 26.0f, 6.0f, 5.0f),
            HISS(1.106f, 12.0f, FILT_BAND, 1.3f, 0.9f) },
        [SC_BAND_DV_XSTICK] = { BODY(2500.0f, 0.3319f, 14.0f, 0.0f, 1.0f),
            HISS(0.0332f, 3.0f, FILT_BAND, 1.3f, 0.5f) },
        [SC_BAND_DV_HH_CLOSED] = { HISS(0.4043f, 24.0f, FILT_HIGH, 2.6f, 1.3f) },
        [SC_BAND_DV_HH_OPEN] = { HISS(0.6385f, 75.0f, FILT_HIGH, 2.6f, 1.3f) },
        [SC_BAND_DV_HH_PEDAL] = { HISS(0.2532f, 17.0f, FILT_HIGH, 2.3f, 1.3f) },
        [SC_BAND_DV_RIDE] = { METAL(1.9476f),
            .hz = 735.0f,
            HISS(0.0019f, 38.0f, FILT_BAND, 0.5f, 0.8f),
            .sustain = 0.3f, .fade_s = 0.08f },
        [SC_BAND_DV_CRASH] = { METAL(1.4831f),
            .hz = 2100.0f,
            HISS(0.7416f, 70.0f, FILT_HIGH, 2.8f, 0.9f),
            .sustain = 0.5f, .fade_s = 0.19f },
        [SC_BAND_DV_TOM_LOW] = { BODY(190.0f, 0.9528f, 66.0f, 4.0f, 10.0f),
            HISS(0.5717f, 6.0f, FILT_BAND, 0.7f, 0.9f) },
        [SC_BAND_DV_TOM_MID] = { BODY(250.0f, 0.9817f, 58.0f, 4.0f, 10.0f),
            HISS(0.589f, 6.0f, FILT_BAND, 0.7f, 0.9f) },
        [SC_BAND_DV_TOM_HI] = { BODY(330.0f, 1.0268f, 50.0f, 4.0f, 10.0f),
            HISS(0.6161f, 6.0f, FILT_BAND, 0.7f, 0.9f) },
        [SC_BAND_DV_TOM_FLOOR] = { BODY(150.0f, 1.0069f, 82.0f, 4.0f, 10.0f),
            HISS(0.6042f, 6.0f, FILT_BAND, 0.7f, 0.9f) }
    }
};
