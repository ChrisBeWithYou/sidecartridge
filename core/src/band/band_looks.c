/* A feel's own sounds and effect amounts. See band_looks.h. */
#include "band_looks.h"

#include "band_new_styles.h"

static const sc_band_look k_looks[] = {
    SC_NEW_STYLES_FEEL_LOOKS
    { .style = SC_BAND_NONE } /* the end */
};

const sc_band_look *sc_band_look_of(int style, int feel)
{
    for (const sc_band_look *l = k_looks; l->style != SC_BAND_NONE; ++l)
        if (l->style == style && l->feel == feel)
            return l;
    return NULL;
}

static void set(uint8_t *to, uint8_t v)
{
    if (v != SC_BAND_AS_STYLE)
        *to = v;
}

void sc_band_look_effects(sc_song *song, int style)
{
    const sc_band_look *l = sc_band_look_of(style, song->feel);
    if (!l)
        return;
    /* where a role is in the lists; -1: it has no such amount */
    static const int8_t at[SC_SEAT_ROLE_COUNT][4] = { /* echo, ensemble, tone, room */
        [SC_SEAT_CHORDS]  = {  0,  1,  0,  0 },
        [SC_SEAT_BASS]    = { -1, -1, -1, -1 },
        [SC_SEAT_ARP]     = {  2, -1,  2,  2 },
        [SC_SEAT_LEAD]    = {  3, -1, -1,  3 },
        [SC_SEAT_SECTION] = {  1,  0,  1,  1 },
        [SC_SEAT_DRUMS]   = { -1, -1, -1,  4 }
    };
    for (int i = 0; i < SC_MAX_SEATS; ++i) {
        sc_seat *st = &song->seats[i];
        if (st->role >= SC_SEAT_ROLE_COUNT)
            continue;
        const int8_t *a = at[st->role];
        if (a[0] >= 0) set(&st->echo, l->echo[a[0]]);
        if (a[1] >= 0) set(&st->patch.ensemble, l->ensemble[a[1]]);
        if (a[3] >= 0) set(&st->room, l->room[a[3]]);
        if (a[2] >= 0) {
            set(&st->tone, l->tone[a[2]]);
            set(&st->sweep, l->tone[3]);
            if (!st->tone)
                st->sweep = 0;
        }
    }
    set(&song->width, l->width);
}

uint8_t sc_band_look_sound(int style, int feel, uint8_t engine, uint8_t role, uint8_t voice)
{
    const sc_band_look *l = sc_band_look_of(style, feel);
    const uint8_t own = l && engine < SC_ENGINE_COUNT && role < SC_SEAT_ROLE_COUNT ? l->sound[engine][role] : 0;
    return own == 0 ? voice : own == SC_BAND_ROLE_VOICE ? 0 : own;
}
