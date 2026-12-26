/* Bank patches and extra kits of the four-channel engine. Included by sc_quad.c after k_kit. */
static const quad_patch k_bank[SC_VOICE_BANK_COUNT] = {
    /* Needle clav: the narrowest pulse, cut short by the length counter. */
    [SC_VOICE_INDEX(SC_VOICE_CLAV)] = {
        .source = SRC_PULSE, .seq = { D12 }, .seqs = 1, .seq_frames = 3, .seq_loop = STAY,
        .step = 10, .sustain = 5, .tail = 12, .length = 130, .release = -5, .vib_motion = 0.3f,
        .gain = 0.6631f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Thin organ: a drawing of drawbars, held flat, with a click in front. */
    [SC_VOICE_INDEX(SC_VOICE_ORGAN)] = {
        .source = SRC_WAVE, .row = ROW_PIPE, .seq = { 5, 4 }, .seqs = 2, .seq_frames = 2,
        .seq_loop = STAY, .hit = 1, .hit_hz = 65536.0f, .sustain = 15, .release = -4,
        .vib_motion = 0.16f, .gain = 0.4646f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Glass bars: a ring above a sine, the ring gone in three frames. */
    [SC_VOICE_INDEX(SC_VOICE_VIBES)] = {
        .source = SRC_WAVE, .row = ROW_GLASS, .seq = { 4, 2, 1 }, .seqs = 3, .seq_frames = 4,
        .seq_loop = STAY, .soft = 1, .step = 15, .tail = 15, .release = 6, .vib_motion = 0.25f,
        .gain = 0.2475f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Toy chime: music box: two octaves in two frames, then glass. */
    [SC_VOICE_INDEX(SC_VOICE_BELLS)] = {
        .source = SRC_WAVE, .row = ROW_GLASS, .seq = { 5, 3, 3, 2, 1 }, .seqs = 5,
        .seq_frames = 3, .seq_loop = STAY, .soft = 1, .arp = { 24, 12, 0 }, .arps = 3, .step = 12,
        .tail = 12, .release = 5, .vib_motion = 0.2f, .gain = 0.2723f, .tone_mid = 0.3f,
        .shape_mid = 0.25f },
    /* Wave pluck: bright for one frame, then down the row to a sine. */
    [SC_VOICE_INDEX(SC_VOICE_NYLON)] = {
        .source = SRC_WAVE, .row = ROW_SAW, .seq = { 6, 4, 3, 2, 1 }, .seqs = 5, .seq_frames = 2,
        .seq_loop = STAY, .soft = 1, .step = 9, .sustain = 5, .tail = 17, .release = 2,
        .vib_motion = 0.3f, .gain = 0.416f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Clipped chip: a short chip of a chord, cut by the counter. */
    [SC_VOICE_INDEX(SC_VOICE_MUTED)] = {
        .source = SRC_PULSE, .seq = { D12, D25 }, .seqs = 2, .seq_frames = 1, .seq_loop = STAY,
        .step = 7, .length = 36, .release = -5, .vib_motion = 0.3f, .gain = 0.6809f,
        .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Bent wire: narrow blocks, settling from above in steps. */
    [SC_VOICE_INDEX(SC_VOICE_KOTO)] = {
        .source = SRC_WAVE, .row = ROW_NARROW, .seq = { 5, 3, 2, 1 }, .seqs = 4, .seq_frames = 3,
        .seq_loop = STAY, .soft = 1, .step = 10, .tail = 12, .release = 3, .vib_motion = 0.5f,
        .slide_semi = 1.4f, .slide_ms = 20.0f, .gain = 0.3266f, .tone_mid = 0.3f,
        .shape_mid = 0.25f },
    /* Block stab: a full square and gone in a 16th. */
    [SC_VOICE_INDEX(SC_VOICE_STAB)] = {
        .source = SRC_WAVE, .row = ROW_HOLLOW, .seq = { 6, 5, 4 }, .seqs = 3, .seq_frames = 2,
        .seq_loop = STAY, .soft = 1, .step = 4, .sustain = 11, .tail = 5, .length = 42,
        .release = -5, .vib_motion = 0.3f, .gain = 0.6289f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Glass pad: rises out of nothing, two glasses taking turns. */
    [SC_VOICE_INDEX(SC_VOICE_PAD)] = {
        .source = SRC_WAVE, .row = ROW_GLASS, .seq = { 0, 1, 2, 1 }, .seqs = 4, .seq_frames = 13,
        .climb = 62, .step = 60, .sustain = 15, .release = 10, .vib_motion = 0.2f,
        .gain = 0.2097f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Vowel choir: a mouth that opens and half closes again. */
    [SC_VOICE_INDEX(SC_VOICE_CHOIR)] = {
        .source = SRC_WAVE, .row = ROW_VOWEL, .seq = { 0, 1, 2, 3, 2, 1 }, .seqs = 6,
        .seq_frames = 8, .seq_loop = 1, .climb = 30, .step = 60, .sustain = 15, .release = 7,
        .vib = 0.07f, .vib_motion = 0.25f, .gain = 0.2273f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Step brass: the row climbed in four frames: a filter opening. */
    [SC_VOICE_INDEX(SC_VOICE_BRASS)] = {
        .source = SRC_WAVE, .row = ROW_SAW, .seq = { 1, 3, 4, 5, 4 }, .seqs = 5, .seq_frames = 2,
        .seq_loop = STAY, .climb = 7, .step = 30, .sustain = 12, .release = 2,
        .vib_motion = 0.25f, .slide_semi = -0.8f, .slide_ms = 14.0f, .gain = 0.2138f,
        .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Step flute: nearly a sine, with a breath of noise in front. */
    [SC_VOICE_INDEX(SC_VOICE_FLUTE)] = {
        .source = SRC_WAVE, .row = ROW_SAW, .seq = { 1, 0 }, .seqs = 2, .seq_frames = 4,
        .seq_loop = STAY, .hit = 2, .hit_hz = 43690.0f, .climb = 8, .sustain = 15, .release = 4,
        .vib = 0.12f, .vib_motion = 0.35f, .gain = 0.348f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Wave sub: the drawn sine: its steps are the edge a small speaker shows. */
    [SC_VOICE_INDEX(SC_VOICE_SUB)] = {
        .source = SRC_WAVE, .row = ROW_SAW, .seq = { 2, 1, 0 }, .seqs = 3, .seq_frames = 2,
        .seq_loop = STAY, .sustain = 15, .release = -2, .vib_motion = 0.3f, .gain = 0.4416f,
        .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Reed bass: drawn blocks that widen: a bite, then body. */
    [SC_VOICE_INDEX(SC_VOICE_SYNTH_BASS)] = {
        .source = SRC_WAVE, .row = ROW_NARROW, .seq = { 5, 3, 1, 0 }, .seqs = 4, .seq_frames = 2,
        .seq_loop = STAY, .soft = 1, .step = 14, .sustain = 11, .tail = 40, .release = -3,
        .vib_motion = 0.3f, .gain = 0.4705f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Hard square: one square, one level, late vibrato. */
    [SC_VOICE_INDEX(SC_VOICE_SQUARE)] = {
        .source = SRC_PULSE, .seq = { D50 }, .seqs = 1, .seq_frames = 3, .seq_loop = STAY,
        .step = 30, .sustain = 13, .release = 1, .vib = 0.1f, .vib_motion = 0.45f,
        .gain = 0.4005f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Octave dash: three octaves in turn, one a frame. */
    [SC_VOICE_INDEX(SC_VOICE_OCTAVE)] = {
        .source = SRC_PULSE, .seq = { D25 }, .seqs = 1, .seq_frames = 3, .seq_loop = STAY,
        .arp = { 0, 12, 24, 12 }, .arps = 4, .arp_loop = 1, .step = 8, .sustain = 6, .tail = 14,
        .release = 2, .vib_motion = 0.3f, .gain = 0.3768f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Talk box: a vowel on every note: ah from oh in five frames. */
    [SC_VOICE_INDEX(SC_VOICE_VOX_LEAD)] = {
        .source = SRC_WAVE, .row = ROW_VOWEL, .seq = { 1, 3, 4, 5, 4, 3 }, .seqs = 6,
        .seq_frames = 3, .seq_loop = STAY, .climb = 3, .step = 40, .sustain = 13, .release = 2,
        .vib = 0.12f, .vib_motion = 0.4f, .slide_semi = -0.6f, .slide_ms = 16.0f, .gain = 0.4213f,
        .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Wave snap: the whole row in seven frames: a snapping filter, drawn by hand. */
    [SC_VOICE_INDEX(SC_VOICE_SEQ_PLUCK)] = {
        .source = SRC_WAVE, .row = ROW_SAW, .seq = { 6, 5, 4, 3, 2, 1, 0 }, .seqs = 7,
        .seq_frames = 1, .seq_loop = STAY, .soft = 1, .step = 6, .sustain = 6, .tail = 8,
        .release = 2, .vib_motion = 0.3f, .gain = 0.3389f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Wave crawl: a held note that walks from organ to glass-like shine and back, wave by wave. */
    [SC_VOICE_INDEX(SC_VOICE_WAVE_CRAWL)] = {
        .source = SRC_WAVE, .row = ROW_PIPE, .seq = { 0, 1, 2, 3, 4, 5, 6, 5 }, .seqs = 8,
        .seq_frames = 6, .climb = 20, .step = 60, .sustain = 15, .release = 7, .vib_motion = 0.2f,
        .gain = 0.2257f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Scrap metal: a tick of the short register, then a wave drawn at random, in tune. */
    [SC_VOICE_INDEX(SC_VOICE_METAL_PLUCK)] = {
        .source = SRC_WAVE, .row = ROW_GLASS, .seq = { 6, 6, 5, 4, 2 }, .seqs = 5,
        .seq_frames = 3, .seq_loop = STAY, .soft = 1, .hit = 2, .hit_short = 1,
        .hit_hz = 131072.0f, .step = 8, .tail = 11, .release = 3, .vib_motion = 0.3f,
        .gain = 0.3452f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Zip bass: falls into its note in steps the ear can count, mouth wide open. */
    [SC_VOICE_INDEX(SC_VOICE_ZIP_BASS)] = {
        .source = SRC_WAVE, .row = ROW_VOWEL, .seq = { 6, 5, 4, 2, 1 }, .seqs = 5,
        .seq_frames = 2, .seq_loop = STAY, .soft = 1, .step = 12, .sustain = 11, .release = -3,
        .vib_motion = 0.3f, .slide_semi = 19.0f, .slide_ms = 13.0f, .gain = 0.4927f,
        .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Echo pulse: one voice playing its own echo: the note, then again and again, quieter. */
    [SC_VOICE_INDEX(SC_VOICE_ECHO_PULSE)] = {
        .source = SRC_PULSE, .seq = { D12, D50 }, .seqs = 2, .seq_frames = 2, .seq_loop = STAY,
        .step = 6, .release = 3, .repeat = 48, .vib_motion = 0.3f, .gain = 0.3794f,
        .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Stair bass: eight wide steps with teeth, held rough; drops to half in one go and loses a bit on the way. */
    [SC_VOICE_INDEX(SC_VOICE_STAIR_BASS)] = {
        .source = SRC_WAVE, .row = ROW_STAIR, .seq = { 6, 5, 5, 4 }, .seqs = 4, .seq_frames = 2,
        .seq_loop = STAY, .soft = 1, .step = 9, .sustain = 8, .release = -3, .vib_motion = 0.3f,
        .gain = 0.4815f, .tone_mid = 0.3f, .shape_mid = 0.25f, .raw = 60, .coarser = 1 },
    /* Morph lead: bites, drops back and tears its way up again, wave after wave, as long as it is held. */
    [SC_VOICE_INDEX(SC_VOICE_MORPH_LEAD)] = {
        .source = SRC_WAVE, .row = ROW_SYNC, .seq = { 6, 4, 2, 3, 4, 5, 6, 5 }, .seqs = 8,
        .seq_frames = 3, .seq_loop = 2, .soft = 1, .step = 40, .sustain = 13, .release = 2,
        .vib = 0.08f, .vib_motion = 0.4f, .gain = 0.4401f, .tone_mid = 0.3f, .shape_mid = 0.25f },
    /* Flip pluck: every duty the chip has, flipping all through the note, and a level that falls in five drops. */
    [SC_VOICE_INDEX(SC_VOICE_FLIP_PLUCK)] = {
        .source = SRC_PULSE, .seq = { D12, D50, D75, D12, D25, D50, D12, D75 }, .seqs = 8,
        .seq_frames = 2, .seq_loop = 1, .step = 13, .release = -3, .vib_motion = 0.3f,
        .gain = 0.4311f, .tone_mid = 0.3f, .shape_mid = 0.25f, .by = 3 },
    /* Tuned static: a spit of hiss, then the short register played as a note, one frame of it an octave up. */
    [SC_VOICE_INDEX(SC_VOICE_TUNED_STATIC)] = {
        .source = SRC_ROUND, .seq = { 0 }, .seqs = 1, .seq_frames = 3, .seq_loop = STAY,
        .arp = { 12, 0 }, .arps = 2, .hit = 1, .hit_hz = 131072.0f, .step = 9, .release = -3,
        .vib_motion = 0.3f, .gain = 0.4136f, .tone_mid = 0.3f, .shape_mid = 0.25f, .by = 2 },
    /* Chord arp: a whole chord out of one pulse channel, a note a frame. */
    [SC_VOICE_INDEX(SC_VOICE_ARP_CHORD)] = {
        .source = SRC_PULSE, .seq = { D25 }, .seqs = 1, .seq_frames = 3, .seq_loop = STAY,
        .step = 28, .sustain = 11, .tail = 70, .release = 2, .vib_motion = 0.3f, .gain = 0.6919f,
        .tone_mid = 0.3f, .shape_mid = 0.25f }
};

static const quad_drum k_kits[SC_KIT_BANKED][SC_BAND_DV_COUNT] = {
    [SC_KIT_TIGHT] = {
        [SC_BAND_DV_KICK] = { BLIP(D50, 58.0f, 26.0f, 9.0f, 0.6473f, 150.0f, 8),
            HISS(32768.0f, LONG, 0.2832f, 10.0f, 1, 1) },
        [SC_BAND_DV_SNARE] = { THUD(WAVE_OF(ROW_HOLLOW, 0), 226.0f, 9.0f, 6.0f, 0.3369f, 70.0f, 4),
            HISS(65536.0f, LONG, 0.4716f, 125.0f, 3, 2) },
        [SC_BAND_DV_XSTICK] = { BLIP(D25, 1480.0f, 3.0f, 3.0f, 0.2055f, 30.0f, 1),
            HISS(131072.0f, SHORT, 0.137f, 10.0f, 1, 1) },
        [SC_BAND_DV_HH_CLOSED] = { HISS(262144.0f, LONG, 0.4866f, 40.0f, 1, 2) },
        [SC_BAND_DV_HH_OPEN] = { HISS(262144.0f, LONG, 0.5816f, 300.0f, 3, 2) },
        [SC_BAND_DV_HH_PEDAL] = { HISS(174763.0f, LONG, 0.2188f, 34.0f, 1, 2) },
        [SC_BAND_DV_RIDE] = { HISS(262144.0f, LONG, 0.4377f, 330.0f, 1, 3),
            THEN(262144.0f, SHORT, 8.0f) },
        [SC_BAND_DV_CRASH] = { HISS(262144.0f, LONG, 0.5328f, 760.0f, 4, 3),
            THEN(174763.0f, LONG, 24.0f) },
        [SC_BAND_DV_TOM_LOW] = { BLIP(D50, 90.0f, 10.0f, 16.0f, 0.5579f, 200.0f, 6),
            HISS(13500.0f, LONG, 0.2092f, 14.0f, 1, 1) },
        [SC_BAND_DV_TOM_MID] = { BLIP(D50, 126.0f, 10.0f, 16.0f, 0.556f, 180.0f, 6),
            HISS(18900.0f, LONG, 0.2085f, 14.0f, 1, 1) },
        [SC_BAND_DV_TOM_HI] = { BLIP(D50, 176.0f, 10.0f, 16.0f, 0.5286f, 160.0f, 6),
            HISS(26400.0f, LONG, 0.1982f, 14.0f, 1, 1) },
        [SC_BAND_DV_TOM_FLOOR] = { BLIP(D50, 68.0f, 10.0f, 16.0f, 0.5903f, 230.0f, 6),
            HISS(10200.0f, LONG, 0.2214f, 14.0f, 1, 1) }
    },
    [SC_KIT_MACHINE] = {
        [SC_BAND_DV_KICK] = { THUD(SINE, 46.0f, 24.0f, 26.0f, 0.3904f, 520.0f, 22),
            HISS(8192.0f, LONG, 0.0781f, 8.0f, 1, 1) },
        [SC_BAND_DV_SNARE] = { BLIP(D25, 178.0f, 5.0f, 12.0f, 0.1643f, 110.0f, 6),
            HISS(43690.0f, LONG, 0.356f, 260.0f, 8, 2) },
        [SC_BAND_DV_XSTICK] = { BLIP(D50, 1667.0f, 0.0f, 1.0f, 0.15f, 36.0f, 3) },
        [SC_BAND_DV_HH_CLOSED] = { HISS(262144.0f, SHORT, 0.4515f, 52.0f, 1, 2) },
        [SC_BAND_DV_HH_OPEN] = { HISS(262144.0f, SHORT, 0.4766f, 440.0f, 6, 2) },
        [SC_BAND_DV_HH_PEDAL] = { HISS(174763.0f, SHORT, 0.2102f, 40.0f, 1, 2) },
        [SC_BAND_DV_RIDE] = { BLIP(D50, 540.0f, 0.0f, 1.0f, 0.1524f, 230.0f, 3),
            HISS(87381.0f, SHORT, 0.1334f, 150.0f, 2, 2) },
        [SC_BAND_DV_CRASH] = { HISS(262144.0f, SHORT, 0.4938f, 1300.0f, 10, 3),
            THEN(131072.0f, LONG, 30.0f) },
        [SC_BAND_DV_TOM_LOW] = { THUD(SINE, 92.0f, 9.0f, 46.0f, 0.3698f, 420.0f, 20) },
        [SC_BAND_DV_TOM_MID] = { THUD(SINE, 128.0f, 9.0f, 46.0f, 0.3656f, 380.0f, 20) },
        [SC_BAND_DV_TOM_HI] = { THUD(SINE, 178.0f, 9.0f, 46.0f, 0.3463f, 330.0f, 20) },
        [SC_BAND_DV_TOM_FLOOR] = { THUD(SINE, 70.0f, 9.0f, 46.0f, 0.3922f, 480.0f, 20) }
    },
    [SC_KIT_BRUSH] = {
        [SC_BAND_DV_KICK] = { THUD(SINE, 54.0f, 13.0f, 20.0f, 0.4227f, 240.0f, 8) },
        [SC_BAND_DV_SNARE] = { HISS(21845.0f, LONG, 0.2372f, 250.0f, 2, 2),
            THEN(32768.0f, LONG, 46.0f),
            .noise_attack = 11 },
        [SC_BAND_DV_XSTICK] = { THUD(WAVE_OF(ROW_HOLLOW, 0), 560.0f, 3.0f, 4.0f, 0.1403f, 46.0f, 1),
            HISS(16384.0f, LONG, 0.0842f, 14.0f, 1, 1) },
        [SC_BAND_DV_HH_CLOSED] = { HISS(87381.0f, LONG, 0.2251f, 62.0f, 1, 2),
            .noise_attack = 3 },
        [SC_BAND_DV_HH_OPEN] = { HISS(87381.0f, LONG, 0.3162f, 380.0f, 3, 2),
            .noise_attack = 4 },
        [SC_BAND_DV_HH_PEDAL] = { HISS(52429.0f, LONG, 0.1174f, 50.0f, 1, 2),
            .noise_attack = 3 },
        [SC_BAND_DV_RIDE] = { HISS(131072.0f, LONG, 0.2457f, 430.0f, 1, 3),
            THEN(87381.0f, LONG, 16.0f) },
        [SC_BAND_DV_CRASH] = { HISS(131072.0f, LONG, 0.4257f, 1100.0f, 4, 3),
            THEN(65536.0f, LONG, 60.0f),
            .noise_attack = 6 },
        [SC_BAND_DV_TOM_LOW] = { THUD(SINE, 80.0f, 9.0f, 30.0f, 0.4732f, 280.0f, 10),
            HISS(7200.0f, LONG, 0.0946f, 20.0f, 1, 1),
            .noise_attack = 2 },
        [SC_BAND_DV_TOM_MID] = { THUD(SINE, 112.0f, 9.0f, 30.0f, 0.4737f, 250.0f, 10),
            HISS(10080.0f, LONG, 0.0947f, 20.0f, 1, 1),
            .noise_attack = 2 },
        [SC_BAND_DV_TOM_HI] = { THUD(SINE, 158.0f, 9.0f, 30.0f, 0.4513f, 220.0f, 10),
            HISS(14220.0f, LONG, 0.0903f, 20.0f, 1, 1),
            .noise_attack = 2 },
        [SC_BAND_DV_TOM_FLOOR] = { THUD(SINE, 60.0f, 9.0f, 30.0f, 0.4995f, 330.0f, 10),
            HISS(5400.0f, LONG, 0.0999f, 20.0f, 1, 1),
            .noise_attack = 2 }
    },
    [SC_KIT_HAND] = {
        [SC_BAND_DV_KICK] = { THUD(SINE, 65.0f, 10.0f, 13.0f, 0.6067f, 220.0f, 8),
            HISS(5461.0f, LONG, 0.182f, 14.0f, 1, 1) },
        [SC_BAND_DV_SNARE] = { THUD(WAVE_OF(ROW_HOLLOW, 0), 330.0f, 7.0f, 6.0f, 0.3896f, 76.0f, 2),
            HISS(43690.0f, LONG, 0.3247f, 30.0f, 2, 1) },
        [SC_BAND_DV_XSTICK] = { BLIP(D50, 2500.0f, 0.0f, 1.0f, 0.1528f, 56.0f, 2) },
        [SC_BAND_DV_HH_CLOSED] = { HISS(262144.0f, LONG, 0.361f, 52.0f, 1, 2),
            .noise_attack = 5 },
        [SC_BAND_DV_HH_OPEN] = { HISS(262144.0f, LONG, 0.5807f, 220.0f, 4, 2),
            .noise_attack = 6 },
        [SC_BAND_DV_HH_PEDAL] = { HISS(174763.0f, LONG, 0.1685f, 40.0f, 1, 2),
            .noise_attack = 4 },
        [SC_BAND_DV_RIDE] = { BLIP(D50, 735.0f, 0.0f, 1.0f, 0.1858f, 170.0f, 2),
            HISS(104858.0f, SHORT, 0.1394f, 90.0f, 1, 2) },
        [SC_BAND_DV_CRASH] = { HISS(262144.0f, SHORT, 0.6739f, 760.0f, 6, 3),
            THEN(262144.0f, LONG, 10.0f) },
        [SC_BAND_DV_TOM_LOW] = { THUD(SINE, 190.0f, 5.0f, 11.0f, 0.6245f, 200.0f, 4),
            HISS(9362.0f, LONG, 0.1873f, 14.0f, 1, 1) },
        [SC_BAND_DV_TOM_MID] = { THUD(SINE, 250.0f, 5.0f, 11.0f, 0.6088f, 175.0f, 4),
            HISS(9362.0f, LONG, 0.1827f, 14.0f, 1, 1) },
        [SC_BAND_DV_TOM_HI] = { THUD(SINE, 330.0f, 5.0f, 11.0f, 0.5984f, 150.0f, 4),
            HISS(9362.0f, LONG, 0.1795f, 14.0f, 1, 1) },
        [SC_BAND_DV_TOM_FLOOR] = { THUD(SINE, 150.0f, 5.0f, 11.0f, 0.6397f, 240.0f, 4),
            HISS(9362.0f, LONG, 0.1919f, 14.0f, 1, 1) }
    }
};
