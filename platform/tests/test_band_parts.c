/* The second player and the waiting drummer as the app has them. */
#include "band_state.h"
#include "parts_tables.h"
#include "test_util.h"

static band_state g_b;
static chord_edit g_e;
static sc_song g_s;

static void build(void) { band_build(&g_b, &g_e, 0, &g_s); }

/* He sits on the arp's chair by himself; Nobody on that chair takes him out, and the arp brings him back. */
static void test_second(void)
{
    const sc_seat *arp = &g_s.seats[SC_SEAT_ARP];
    chord_edit_init(&g_e);
    band_init(&g_b, SC_ENGINE_FM);
    band_restyle(&g_b, PARTS_STYLE);
    build();
    CHECK(arp->enabled && arp->role == SC_SEAT_ARP && arp->feel.pattern == COMP_BELLS + 1);
    const sc_song with = g_s;
    g_b.chair_role[SC_SEAT_ARP] = CHAIR_NOBODY;
    build();
    CHECK(!arp->enabled);
    for (int i = 0; i < SC_MAX_SEATS; ++i) /* the others stay as they are */
        CHECK(i == SC_SEAT_ARP || !memcmp(&g_s.seats[i], &with.seats[i], sizeof with.seats[i]));
    g_b.chair_role[SC_SEAT_ARP] = SC_SEAT_ARP;
    build();
    CHECK(arp->enabled && arp->feel.pattern == COMP_BELLS + 1);
    g_b.chair_role[SC_SEAT_ARP] = CHAIR_AS_STYLE;

    g_b.tier = SC_TIER_SPARSE; /* he sits this one out */
    build();
    CHECK(!arp->enabled);
    g_b.tier = SC_TIER_GROOVE;
    band_set_feel(&g_b, FEEL_PLAIN);
    build();
    CHECK(!arp->enabled);
}

static void test_drummer(void)
{
    chord_edit_init(&g_e);
    band_init(&g_b, SC_ENGINE_FM);
    band_restyle(&g_b, PARTS_STYLE);
    CHECK(g_b.drums == DRUMMER_FULL);
    band_set_feel(&g_b, FEEL_DRONE);
    CHECK(g_b.drums == DRUMMER_OUT);
    build();
    CHECK(sc_song_find_seat(&g_s, SC_SEAT_DRUMS) < 0);
    band_set_feel(&g_b, FEEL_PLAIN); /* back with a feel that has him */
    CHECK(g_b.drums == DRUMMER_FULL);

    band_set_feel(&g_b, FEEL_DRONE); /* asked for he comes, all of him, and it is the player's choice then */
    band_next_drummer(&g_b);
    CHECK(g_b.drums == DRUMMER_FULL);
    build();
    CHECK(sc_song_find_seat(&g_s, SC_SEAT_DRUMS) >= 0);

    band_set_feel(&g_b, FEEL_PLAIN); /* out by hand he stays out */
    g_b.drums = DRUMMER_FULL;
    while (g_b.drums != DRUMMER_OUT)
        band_next_drummer(&g_b);
    band_set_feel(&g_b, FEEL_DRONE);
    band_set_feel(&g_b, FEEL_PLAIN);
    CHECK(g_b.drums == DRUMMER_OUT);

    g_b.drums = DRUMMER_PLAIN; /* the plain one comes back as the plain one, also over a change of style */
    band_set_feel(&g_b, FEEL_DRONE);
    CHECK(g_b.drums == DRUMMER_OUT);
    band_restyle(&g_b, PARTS_STYLE);
    CHECK(g_b.drums == DRUMMER_PLAIN);
}

int main(void)
{
    test_second();
    test_drummer();
    return test_finish("test_band_parts");
}
