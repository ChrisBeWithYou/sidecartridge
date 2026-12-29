/* The kits of the 64-bit cart era engine. Included by sc_cart.c. Of a hit: the recording, what lies under it
 * (0: nothing), semitones, level, the lower one's level beside it, dB a second on top. */
static const layers_hit k_kit[KIT_ROWS][SC_BAND_DV_COUNT] = {
    [KIT_OWN] = { /* a drummer at the far end of a room */
        [SC_BAND_DV_KICK] = { Z(ROOM_KIT_KICK), 0, -2.0f, 1.74f, 0.00f, 36.0f },
        [SC_BAND_DV_SNARE] = { Z(ROOM_KIT_SNARE), 0, -2.0f, 1.67f, 0.00f, 94.4f },
        [SC_BAND_DV_XSTICK] = { Z(ROOM_KIT_XSTICK), 0, -2.0f, 0.66f, 0.00f, 170.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(ROOM_KIT_HH_CLOSED), 0, -2.0f, 1.44f, 0.00f, 226.7f },
        [SC_BAND_DV_HH_OPEN] = { Z(ROOM_KIT_HH_OPEN), 0, -2.0f, 1.25f, 0.00f, 48.6f },
        [SC_BAND_DV_HH_PEDAL] = { Z(ROOM_KIT_HH_PEDAL), 0, -2.0f, 0.96f, 0.00f, 188.9f },
        [SC_BAND_DV_RIDE] = { Z(ROOM_KIT_RIDE), 0, -2.0f, 1.08f, 0.00f, 28.3f },
        [SC_BAND_DV_CRASH] = { Z(ROOM_KIT_CRASH), 0, -2.0f, 1.56f, 0.00f, 21.2f },
        [SC_BAND_DV_TOM_LOW] = { Z(ROOM_KIT_TOM_LOW), 0, -2.0f, 1.68f, 0.00f, 61.8f },
        [SC_BAND_DV_TOM_MID] = { Z(ROOM_KIT_TOM_HI), 0, -5.0f, 1.67f, 0.00f, 68.0f },
        [SC_BAND_DV_TOM_HI] = { Z(ROOM_KIT_TOM_HI), 0, -2.0f, 1.70f, 0.00f, 75.6f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(ROOM_KIT_TOM_LOW), 0, -6.0f, 1.72f, 0.00f, 52.3f }
    },
    [KIT_ROW(SC_KIT_TIGHT)] = { /* dry and damped */
        [SC_BAND_DV_KICK] = { Z(DRY_KIT_KICK), 0, 0.5f, 1.07f, 0.00f, 50.0f },
        [SC_BAND_DV_SNARE] = { Z(DRY_KIT_SNARE), 0, 1.5f, 1.10f, 0.00f, 70.0f },
        [SC_BAND_DV_XSTICK] = { Z(DRY_KIT_XSTICK), 0, 0.5f, 0.68f, 0.00f, 40.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(DRY_KIT_HH_CLOSED), 0, -0.5f, 1.92f, 0.00f, 120.0f },
        [SC_BAND_DV_HH_OPEN] = { Z(DRY_KIT_HH_OPEN), 0, -0.5f, 1.29f, 0.00f, 18.0f },
        [SC_BAND_DV_HH_PEDAL] = { Z(DRY_KIT_HH_PEDAL), 0, -0.5f, 0.41f, 0.00f, 90.0f },
        [SC_BAND_DV_RIDE] = { Z(DRY_KIT_RIDE), 0, -0.5f, 1.49f, 0.00f, 6.0f },
        [SC_BAND_DV_CRASH] = { Z(DRY_KIT_CRASH), 0, -0.5f, 0.92f, 0.00f, 34.0f },
        [SC_BAND_DV_TOM_LOW] = { Z(DRY_KIT_TOM_LOW), 0, 0.5f, 1.14f, 0.00f, 45.0f },
        [SC_BAND_DV_TOM_MID] = { Z(DRY_KIT_TOM_HI), 0, -2.5f, 1.15f, 0.00f, 45.0f },
        [SC_BAND_DV_TOM_HI] = { Z(DRY_KIT_TOM_HI), 0, 0.5f, 1.14f, 0.00f, 45.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(DRY_KIT_TOM_LOW), 0, -3.5f, 1.16f, 0.00f, 45.0f }
    },
    [KIT_ROW(SC_KIT_MACHINE)] = { /* the machine, slowed down */
        [SC_BAND_DV_KICK] = { Z(DANCE_KIT_KICK), 0, -1.0f, 0.69f, 0.00f, 0.0f },
        [SC_BAND_DV_SNARE] = { Z(DANCE_KIT_SNARE), 0, -1.0f, 0.96f, 0.00f, 0.0f },
        [SC_BAND_DV_XSTICK] = { Z(DANCE_KIT_XSTICK), 0, -1.0f, 0.44f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(DANCE_KIT_HH_CLOSED), 0, -1.0f, 0.89f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_OPEN] = { Z(DANCE_KIT_HH_OPEN), 0, -1.0f, 1.00f, 0.00f, 14.0f },
        [SC_BAND_DV_HH_PEDAL] = { Z(DANCE_KIT_HH_PEDAL), 0, -1.0f, 0.50f, 0.00f, 0.0f },
        [SC_BAND_DV_RIDE] = { Z(DANCE_KIT_RIDE), 0, -1.0f, 0.44f, 0.00f, 14.0f },
        [SC_BAND_DV_CRASH] = { Z(DANCE_KIT_CRASH), 0, -1.0f, 1.18f, 0.00f, 14.0f },
        [SC_BAND_DV_TOM_LOW] = { Z(DANCE_KIT_TOM_LOW), 0, -1.0f, 0.80f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_MID] = { Z(DANCE_KIT_TOM_MID), 0, -1.0f, 0.81f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_HI] = { Z(DANCE_KIT_TOM_HI), 0, -1.0f, 0.79f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(DANCE_KIT_TOM_FLOOR), 0, -1.0f, 0.84f, 0.00f, 0.0f }
    },
    [KIT_ROW(SC_KIT_BRUSH)] = { /* brushes */
        [SC_BAND_DV_KICK] = { Z(BRUSH_KIT_KICK), 0, -1.0f, 0.84f, 0.00f, 0.0f },
        [SC_BAND_DV_SNARE] = { Z(BRUSH_KIT_SNARE), 0, -1.0f, 0.59f, 0.00f, 0.0f },
        [SC_BAND_DV_XSTICK] = { Z(BRUSH_KIT_XSTICK), 0, -1.0f, 0.33f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(BRUSH_KIT_HH_CLOSED), 0, -1.0f, 0.49f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_OPEN] = { Z(BRUSH_KIT_HH_OPEN), 0, -1.0f, 0.75f, 0.00f, 14.0f },
        [SC_BAND_DV_HH_PEDAL] = { Z(BRUSH_KIT_HH_PEDAL), 0, -1.0f, 0.30f, 0.00f, 0.0f },
        [SC_BAND_DV_RIDE] = { Z(BRUSH_KIT_RIDE), 0, -1.0f, 0.66f, 0.00f, 4.0f },
        [SC_BAND_DV_CRASH] = { Z(BRUSH_KIT_CRASH), 0, -1.0f, 1.39f, 0.00f, 4.0f },
        [SC_BAND_DV_TOM_LOW] = { Z(BRUSH_KIT_TOM_LOW), 0, -1.0f, 1.31f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_MID] = { Z(BRUSH_KIT_TOM_HI), 0, -4.0f, 1.28f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_HI] = { Z(BRUSH_KIT_TOM_HI), 0, -1.0f, 1.32f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(BRUSH_KIT_TOM_LOW), 0, -5.0f, 1.26f, 0.00f, 0.0f }
    },
    [KIT_ROW(SC_KIT_HAND)] = { /* a wooden box and what lies around it */
        [SC_BAND_DV_KICK] = { Z(LATIN_PERC_CAJON_LOW), 0, -3.5f, 1.25f, 0.00f, 0.0f },
        [SC_BAND_DV_SNARE] = { Z(LATIN_PERC_CAJON_SLAP), 0, -1.5f, 0.87f, 0.00f, 0.0f },
        [SC_BAND_DV_XSTICK] = { Z(LATIN_PERC_WOODBLOCK), 0, -1.5f, 0.35f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(HAND_PERC_SHAKER), 0, -1.5f, 1.21f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_OPEN] = { Z(LATIN_PERC_CABASA), 0, -1.5f, 2.16f, 0.00f, 14.0f },
        [SC_BAND_DV_HH_PEDAL] = { Z(LATIN_PERC_TRIANGLE_MUTE), 0, -1.5f, 0.41f, 0.00f, 0.0f },
        [SC_BAND_DV_RIDE] = { Z(LATIN_PERC_TRIANGLE_OPEN), 0, -1.5f, 0.60f, 0.00f, 14.0f },
        [SC_BAND_DV_CRASH] = { Z(HAND_PERC_TAMBOURINE), 0, -3.5f, 1.28f, 0.00f, 14.0f },
        [SC_BAND_DV_TOM_LOW] = { Z(HAND_PERC_CONGA_LOW), 0, -1.5f, 1.18f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_MID] = { Z(HAND_PERC_CONGA_OPEN), 0, -1.5f, 1.01f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_HI] = { Z(HAND_PERC_BONGO_HI), 0, -1.5f, 1.21f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(LATIN_PERC_FRAME_DRUM), 0, -1.5f, 1.06f, 0.00f, 0.0f }
    },
    [KIT_ROW(SC_KIT_REAL)] = { /* the drummer, nearer */
        [SC_BAND_DV_KICK] = { Z(ROOM_KIT_KICK), 0, -1.0f, 1.23f, 0.00f, 0.0f },
        [SC_BAND_DV_SNARE] = { Z(ROOM_KIT_SNARE), 0, -1.0f, 1.10f, 0.00f, 0.0f },
        [SC_BAND_DV_XSTICK] = { Z(ROOM_KIT_XSTICK), 0, -1.0f, 0.45f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_CLOSED] = { Z(ROOM_KIT_HH_CLOSED), 0, -1.0f, 0.58f, 0.00f, 0.0f },
        [SC_BAND_DV_HH_OPEN] = { Z(ROOM_KIT_HH_OPEN), 0, -1.0f, 0.74f, 0.00f, 14.0f },
        [SC_BAND_DV_HH_PEDAL] = { Z(ROOM_KIT_HH_PEDAL), 0, -1.0f, 0.21f, 0.00f, 0.0f },
        [SC_BAND_DV_RIDE] = { Z(ROOM_KIT_RIDE), 0, -1.0f, 0.80f, 0.00f, 14.0f },
        [SC_BAND_DV_CRASH] = { Z(ROOM_KIT_CRASH), 0, -1.0f, 1.07f, 0.00f, 14.0f },
        [SC_BAND_DV_TOM_LOW] = { Z(ROOM_KIT_TOM_LOW), 0, -1.0f, 1.13f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_MID] = { Z(ROOM_KIT_TOM_HI), 0, -4.0f, 1.05f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_HI] = { Z(ROOM_KIT_TOM_HI), 0, -1.0f, 1.03f, 0.00f, 0.0f },
        [SC_BAND_DV_TOM_FLOOR] = { Z(ROOM_KIT_TOM_LOW), 0, -5.0f, 1.12f, 0.00f, 0.0f }
    }
};
/* The clap and the hand percussion: one set, which each kit plays at a speed of its own. */
static const float k_perc_semis[KIT_ROWS] = {
    [KIT_ROW(SC_KIT_TIGHT)] = 1.5f, [KIT_ROW(SC_KIT_MACHINE)] = 0.7f, [KIT_ROW(SC_KIT_BRUSH)] = -1.2f,
    [KIT_ROW(SC_KIT_HAND)] = -0.6f, [KIT_ROW(SC_KIT_REAL)] = -0.3f
};
/* And as loud as it should be beside the snare of that kit (test_perc). */
static const float k_perc_level[KIT_ROWS][SC_PERC_VOICES] = {
    [KIT_OWN] = { 1.86f, 1.03f, 1.12f, 1.26f, 1.39f, 1.14f, 1.67f, 1.22f },
    [KIT_ROW(SC_KIT_TIGHT)] = { 1.33f, 0.76f, 0.77f, 0.85f, 0.93f, 0.76f, 1.15f, 0.88f },
    [KIT_ROW(SC_KIT_MACHINE)] = { 1.43f, 0.82f, 0.81f, 0.91f, 0.99f, 0.82f, 1.21f, 0.91f },
    [KIT_ROW(SC_KIT_BRUSH)] = { 0.89f, 0.54f, 0.53f, 0.60f, 0.66f, 0.55f, 0.78f, 0.59f },
    [KIT_ROW(SC_KIT_HAND)] = { 1.59f, 0.90f, 0.90f, 1.01f, 1.12f, 0.93f, 1.33f, 1.00f },
    [KIT_ROW(SC_KIT_REAL)] = { 1.99f, 1.10f, 1.15f, 1.26f, 1.41f, 1.15f, 1.92f, 1.32f }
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
