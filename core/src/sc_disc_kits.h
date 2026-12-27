/* The kits of the 32-bit disc era engine. Included by sc_disc.c. Of a hit: the recording, what lies under it
 * (0: nothing), semitones, level, the lower one's level beside it, dB a second on top. */
static const layers_hit k_kit[KIT_ROWS][SC_BAND_DV_COUNT] = {
    [KIT_OWN] = { /* a big drummer in a room, with a machine under the drums */
        [SC_BAND_DV_KICK] = { Z(ROOM_KIT_KICK), Z(DANCE_KIT_KICK), 0.0f, 0.92f, 0.55f, 0.0f },
        [SC_BAND_DV_SNARE] = { Z(ROOM_KIT_SNARE), Z(DANCE_KIT_SNARE), 0.0f, 0.91f, 0.40f, 0.0f },
        [SC_BAND_DV_XSTICK] = { Z(ROOM_KIT_XSTICK), 0, 0.0f, 0.45f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(ROOM_KIT_HH_CLOSED), 0, 0.0f, 0.55f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_OPEN] = { Z(ROOM_KIT_HH_OPEN), 0, 0.0f, 0.63f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_PEDAL] = { Z(ROOM_KIT_HH_PEDAL), 0, 0.0f, 0.22f, 0.00f, 0.0f },
        [SC_BAND_DV_RIDE] = { Z(ROOM_KIT_RIDE), 0, 0.0f, 0.66f, 0.00f, 0.0f },
        [SC_BAND_DV_CRASH] = { Z(ROOM_KIT_CRASH), 0, 0.0f, 0.71f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_LOW] = { Z(ROOM_KIT_TOM_LOW), Z(DANCE_KIT_TOM_LOW), 0.0f, 0.92f, 0.40f, 0.0f },
        [SC_BAND_DV_TOM_MID] = { Z(ROOM_KIT_TOM_HI), Z(DANCE_KIT_TOM_MID), -3.0f, 0.86f, 0.40f, 0.0f },
        [SC_BAND_DV_TOM_HI] = { Z(ROOM_KIT_TOM_HI), Z(DANCE_KIT_TOM_HI), 0.0f, 0.85f, 0.40f, 0.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(ROOM_KIT_TOM_LOW), Z(DANCE_KIT_TOM_FLOOR), -4.0f, 0.91f, 0.40f, 0.0f }
    },
    [KIT_ROW(SC_KIT_TIGHT)] = { /* dry and damped */
        [SC_BAND_DV_KICK] = { Z(DRY_KIT_KICK), Z(DANCE_KIT_KICK), 2.0f, 0.97f, 0.35f, 50.0f },
        [SC_BAND_DV_SNARE] = { Z(DRY_KIT_SNARE), Z(HAND_PERC_CLAP), 3.0f, 1.03f, 0.30f, 70.0f },
        [SC_BAND_DV_XSTICK] = { Z(DRY_KIT_XSTICK), 0, 2.0f, 0.66f, 0.00f, 40.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(DRY_KIT_HH_CLOSED), 0, 1.0f, 1.69f, 0.00f, 120.0f },
        [SC_BAND_DV_HH_OPEN] = { Z(DRY_KIT_HH_OPEN), 0, 1.0f, 2.88f, 0.00f, 40.0f },
        [SC_BAND_DV_HH_PEDAL] = { Z(DRY_KIT_HH_PEDAL), 0, 1.0f, 0.41f, 0.00f, 90.0f },
        [SC_BAND_DV_RIDE] = { Z(DRY_KIT_RIDE), 0, 1.0f, 2.00f, 0.00f, 20.0f },
        [SC_BAND_DV_CRASH] = { Z(DRY_KIT_CRASH), 0, 1.0f, 0.85f, 0.00f, 20.0f },
        [SC_BAND_DV_TOM_LOW] = { Z(DRY_KIT_TOM_LOW), 0, 2.0f, 1.16f, 0.00f, 45.0f },
        [SC_BAND_DV_TOM_MID] = { Z(DRY_KIT_TOM_HI), 0, -1.0f, 1.17f, 0.00f, 45.0f },
        [SC_BAND_DV_TOM_HI] = { Z(DRY_KIT_TOM_HI), 0, 2.0f, 1.16f, 0.00f, 45.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(DRY_KIT_TOM_LOW), 0, -2.0f, 1.19f, 0.00f, 45.0f }
    },
    [KIT_ROW(SC_KIT_MACHINE)] = { /* the machine in the same room */
        [SC_BAND_DV_KICK] = { Z(DANCE_KIT_KICK), Z(ROOM_KIT_KICK), 0.0f, 0.57f, 0.35f, 0.0f },
        [SC_BAND_DV_SNARE] = { Z(DANCE_KIT_SNARE), Z(ROOM_KIT_SNARE), 0.0f, 0.74f, 0.60f, 0.0f },
        [SC_BAND_DV_XSTICK] = { Z(DANCE_KIT_XSTICK), 0, 0.0f, 0.41f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(DANCE_KIT_HH_CLOSED), 0, 0.0f, 0.80f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_OPEN] = { Z(DANCE_KIT_HH_OPEN), 0, 0.0f, 0.93f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_PEDAL] = { Z(DANCE_KIT_HH_PEDAL), 0, 0.0f, 0.48f, 0.00f, 0.0f },
        [SC_BAND_DV_RIDE] = { Z(DANCE_KIT_RIDE), 0, 0.0f, 0.42f, 0.00f, 0.0f },
        [SC_BAND_DV_CRASH] = { Z(DANCE_KIT_CRASH), Z(ROOM_KIT_CRASH), 0.0f, 0.93f, 0.40f, 0.0f },
        [SC_BAND_DV_TOM_LOW] = { Z(DANCE_KIT_TOM_LOW), Z(ROOM_KIT_TOM_LOW), 0.0f, 0.66f, 0.35f, 0.0f },
        [SC_BAND_DV_TOM_MID] = { Z(DANCE_KIT_TOM_MID), 0, 0.0f, 0.78f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_HI] = { Z(DANCE_KIT_TOM_HI), Z(ROOM_KIT_TOM_HI), 0.0f, 0.65f, 0.35f, 0.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(DANCE_KIT_TOM_FLOOR), 0, 0.0f, 0.81f, 0.00f, 0.0f }
    },
    [KIT_ROW(SC_KIT_BRUSH)] = { /* brushes */
        [SC_BAND_DV_KICK] = { Z(BRUSH_KIT_KICK), Z(ROOM_KIT_KICK), 0.0f, 0.72f, 0.30f, 0.0f },
        [SC_BAND_DV_SNARE] = { Z(BRUSH_KIT_SNARE), 0, 0.0f, 0.60f, 0.00f, 0.0f },
        [SC_BAND_DV_XSTICK] = { Z(BRUSH_KIT_XSTICK), 0, 0.0f, 0.33f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(BRUSH_KIT_HH_CLOSED), 0, 0.0f, 0.49f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_OPEN] = { Z(BRUSH_KIT_HH_OPEN), 0, 0.0f, 0.69f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_PEDAL] = { Z(BRUSH_KIT_HH_PEDAL), 0, 0.0f, 0.29f, 0.00f, 0.0f },
        [SC_BAND_DV_RIDE] = { Z(BRUSH_KIT_RIDE), 0, 0.0f, 0.59f, 0.00f, 0.0f },
        [SC_BAND_DV_CRASH] = { Z(BRUSH_KIT_CRASH), 0, 0.0f, 1.53f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_LOW] = { Z(BRUSH_KIT_TOM_LOW), 0, 0.0f, 1.37f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_MID] = { Z(BRUSH_KIT_TOM_HI), 0, -3.0f, 1.39f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_HI] = { Z(BRUSH_KIT_TOM_HI), 0, 0.0f, 1.39f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(BRUSH_KIT_TOM_LOW), 0, -4.0f, 1.37f, 0.00f, 0.0f }
    },
    [KIT_ROW(SC_KIT_HAND)] = { /* a wooden box and what lies around it */
        [SC_BAND_DV_KICK] = { Z(LATIN_PERC_CAJON_LOW), Z(LATIN_PERC_FRAME_DRUM), -2.0f, 0.99f, 0.45f, 0.0f },
        [SC_BAND_DV_SNARE] = { Z(LATIN_PERC_CAJON_SLAP), Z(HAND_PERC_CONGA_SLAP), 0.0f, 0.74f, 0.35f, 0.0f },
        [SC_BAND_DV_XSTICK] = { Z(LATIN_PERC_WOODBLOCK), 0, 0.0f, 0.33f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(HAND_PERC_SHAKER), 0, 0.0f, 1.19f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_OPEN] = { Z(LATIN_PERC_CABASA), 0, 0.0f, 1.71f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_PEDAL] = { Z(LATIN_PERC_TRIANGLE_MUTE), 0, 0.0f, 0.40f, 0.00f, 0.0f },
        [SC_BAND_DV_RIDE] = { Z(LATIN_PERC_TRIANGLE_OPEN), 0, 0.0f, 0.46f, 0.00f, 0.0f },
        [SC_BAND_DV_CRASH] = { Z(HAND_PERC_TAMBOURINE), 0, -2.0f, 1.19f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_LOW] = { Z(HAND_PERC_CONGA_LOW), 0, 0.0f, 1.21f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_MID] = { Z(HAND_PERC_CONGA_OPEN), 0, 0.0f, 1.06f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_HI] = { Z(HAND_PERC_BONGO_HI), 0, 0.0f, 1.23f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(LATIN_PERC_FRAME_DRUM), 0, 0.0f, 1.12f, 0.00f, 0.0f }
    },
    [KIT_ROW(SC_KIT_REAL)] = { /* the drummer alone */
        [SC_BAND_DV_KICK] = { Z(ROOM_KIT_KICK), 0, 0.0f, 1.23f, 0.00f, 0.0f },
        [SC_BAND_DV_SNARE] = { Z(ROOM_KIT_SNARE), 0, 0.0f, 1.13f, 0.00f, 0.0f },
        [SC_BAND_DV_XSTICK] = { Z(ROOM_KIT_XSTICK), 0, 0.0f, 0.45f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(ROOM_KIT_HH_CLOSED), 0, 0.0f, 0.55f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_OPEN] = { Z(ROOM_KIT_HH_OPEN), 0, 0.0f, 0.63f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_PEDAL] = { Z(ROOM_KIT_HH_PEDAL), 0, 0.0f, 0.22f, 0.00f, 0.0f },
        [SC_BAND_DV_RIDE] = { Z(ROOM_KIT_RIDE), 0, 0.0f, 0.66f, 0.00f, 0.0f },
        [SC_BAND_DV_CRASH] = { Z(ROOM_KIT_CRASH), 0, 0.0f, 0.71f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_LOW] = { Z(ROOM_KIT_TOM_LOW), 0, 0.0f, 1.14f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_MID] = { Z(ROOM_KIT_TOM_HI), 0, -3.0f, 1.07f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_HI] = { Z(ROOM_KIT_TOM_HI), 0, 0.0f, 1.06f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(ROOM_KIT_TOM_LOW), 0, -4.0f, 1.13f, 0.00f, 0.0f }
    }
};
/* The clap and the hand percussion: one set, which each kit plays at a speed of its own. */
static const float k_perc_semis[KIT_ROWS] = {
    [KIT_ROW(SC_KIT_TIGHT)] = 1.5f, [KIT_ROW(SC_KIT_MACHINE)] = 0.7f, [KIT_ROW(SC_KIT_BRUSH)] = -1.2f,
    [KIT_ROW(SC_KIT_HAND)] = -0.6f, [KIT_ROW(SC_KIT_REAL)] = -0.3f
};
/* And as loud as it should be beside the snare of that kit (test_perc). */
static const float k_perc_level[KIT_ROWS][SC_PERC_VOICES] = {
    [KIT_OWN] = { 1.27f, 0.50f, 0.77f, 0.88f, 0.97f, 0.80f, 1.04f, 0.66f },
    [KIT_ROW(SC_KIT_TIGHT)] = { 1.13f, 0.45f, 0.70f, 0.79f, 0.86f, 0.70f, 0.95f, 0.59f },
    [KIT_ROW(SC_KIT_MACHINE)] = { 1.20f, 0.48f, 0.74f, 0.84f, 0.92f, 0.76f, 1.01f, 0.63f },
    [KIT_ROW(SC_KIT_BRUSH)] = { 0.81f, 0.34f, 0.53f, 0.60f, 0.67f, 0.55f, 0.70f, 0.45f },
    [KIT_ROW(SC_KIT_HAND)] = { 1.32f, 0.52f, 0.81f, 0.92f, 1.02f, 0.84f, 1.09f, 0.69f },
    [KIT_ROW(SC_KIT_REAL)] = { 1.63f, 0.64f, 0.95f, 1.06f, 1.18f, 0.97f, 1.44f, 0.84f }
};
static const layers_hit k_perc[SC_PERC_VOICES] = {
    [SC_BAND_DV_CLAP - SC_BAND_DV_COUNT]       = { Z(HAND_PERC_CLAP), 0, 0.0f, 1.44f, 0.0f, 0.0f },
    [SC_BAND_DV_SHAKER - SC_BAND_DV_COUNT]     = { Z(HAND_PERC_SHAKER), 0, 0.0f, 0.78f, 0.0f, 0.0f },
    [SC_BAND_DV_COWBELL - SC_BAND_DV_COUNT]    = { Z(HAND_PERC_COWBELL), 0, 0.0f, 0.50f, 0.0f, 0.0f },
    [SC_BAND_DV_CONGA_HI - SC_BAND_DV_COUNT]   = { Z(HAND_PERC_CONGA_OPEN), 0, 0.0f, 0.50f, 0.0f, 0.0f },
    [SC_BAND_DV_CONGA_LOW - SC_BAND_DV_COUNT]  = { Z(HAND_PERC_CONGA_LOW), 0, 0.0f, 0.62f, 0.0f, 0.0f },
    [SC_BAND_DV_CONGA_SLAP - SC_BAND_DV_COUNT] = { Z(HAND_PERC_CONGA_SLAP), 0, 0.0f, 0.51f, 0.0f, 0.0f },
    [SC_BAND_DV_CLAVE - SC_BAND_DV_COUNT]      = { Z(HAND_PERC_CLAVES), 0, 0.0f, 0.75f, 0.0f, 0.0f },
    [SC_BAND_DV_TAMBOURINE - SC_BAND_DV_COUNT] = { Z(HAND_PERC_TAMBOURINE), 0, 0.0f, 0.39f, 0.0f, 0.0f }
};
static const layers_hit k_unknown = { Z(DRY_KIT_HH_CLOSED), 0, 0.0f, 0.14f, 0.0f, 0.0f };
