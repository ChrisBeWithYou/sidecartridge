/* Invariants of the generated band tables (core/src/band_tables.c): counts match the
 * generator's summary, every grid step is inside its pool and holds a known value,
 * every reference points at an existing entry, every progression slot is valid and
 * compiles in its mode, and the total const size is reported. */
#include "test_util.h"
#include "band_tables.h"

#define N_OF(a) (sizeof(a) / sizeof((a)[0]))

/* The generator's summary for the committed tables (gen_band_tables.py output). */
#define EXPECT_COMP 245
#define EXPECT_COMP_POOL 4956
#define EXPECT_BASS 207
#define EXPECT_BASS_POOL 4644
#define EXPECT_SCALE 28
#define EXPECT_PROG 48
#define EXPECT_PROG_POOL 226
#define EXPECT_STYLE 49
#define EXPECT_RECIPE 539
#define EXPECT_FEEL 109
#define EXPECT_CELL 9
#define EXPECT_CELL_POOL 43
#define EXPECT_LEAN 7
#define EXPECT_VOICE_ORDER 13
#define EXPECT_DRUM 220
#define EXPECT_DRUM_LANES 1204
#define EXPECT_DRUM_OVERLAYS 4
#define EXPECT_DRUM_POOL 25004
#define EXPECT_STYLE_FEELS 197
#define EXPECT_FILL 60
#define EXPECT_FILL_LANES 135
#define EXPECT_FILL_POOL 1176
#define EXPECT_FILL_IDS 170
#define EXPECT_FEEL_NEXTS 32

static size_t g_string_bytes = 0;

static void check_str(const char *s)
{
    CHECK(s != NULL && s[0] != '\0');
    if (s)
        g_string_bytes += strlen(s) + 1;
}

/* Counts: the header's counts, the arrays' real sizes and the generator's summary
 * agree (compile-time, so a stale header or table fails the build of this test). */
_Static_assert(SC_BAND_COMP_COUNT == EXPECT_COMP, "SC_BAND_COMP_COUNT differs from the generator summary");
_Static_assert(N_OF(sc_band_comp_patterns) == EXPECT_COMP, "sc_band_comp_patterns size differs from the summary");
_Static_assert(SC_BAND_COMP_POOL == EXPECT_COMP_POOL, "SC_BAND_COMP_POOL differs from the generator summary");
_Static_assert(N_OF(sc_band_comp_steps) == EXPECT_COMP_POOL, "sc_band_comp_steps size differs from the summary");
_Static_assert(SC_BAND_BASS_COUNT == EXPECT_BASS, "SC_BAND_BASS_COUNT differs from the generator summary");
_Static_assert(N_OF(sc_band_bass_figures) == EXPECT_BASS, "sc_band_bass_figures size differs from the summary");
_Static_assert(SC_BAND_BASS_POOL == EXPECT_BASS_POOL, "SC_BAND_BASS_POOL differs from the generator summary");
_Static_assert(N_OF(sc_band_bass_steps) == EXPECT_BASS_POOL, "sc_band_bass_steps size differs from the summary");
_Static_assert(SC_BAND_SCALE_COUNT == EXPECT_SCALE, "SC_BAND_SCALE_COUNT differs from the generator summary");
_Static_assert(N_OF(sc_band_scales) == EXPECT_SCALE, "sc_band_scales size differs from the summary");
_Static_assert(SC_BAND_PROG_COUNT == EXPECT_PROG, "SC_BAND_PROG_COUNT differs from the generator summary");
_Static_assert(N_OF(sc_band_progressions) == EXPECT_PROG, "sc_band_progressions size differs from the summary");
_Static_assert(SC_BAND_PROG_POOL == EXPECT_PROG_POOL, "SC_BAND_PROG_POOL differs from the generator summary");
_Static_assert(N_OF(sc_band_prog_slots) == EXPECT_PROG_POOL, "sc_band_prog_slots size differs from the summary");
_Static_assert(SC_BAND_STYLE_COUNT == EXPECT_STYLE, "SC_BAND_STYLE_COUNT differs from the generator summary");
_Static_assert(N_OF(sc_band_styles) == EXPECT_STYLE, "sc_band_styles size differs from the summary");
_Static_assert(SC_BAND_RECIPE_COUNT == EXPECT_RECIPE, "SC_BAND_RECIPE_COUNT differs from the generator summary");
_Static_assert(N_OF(sc_band_recipes) == EXPECT_RECIPE, "sc_band_recipes size differs from the summary");
_Static_assert(SC_BAND_FEEL_COUNT == EXPECT_FEEL, "SC_BAND_FEEL_COUNT differs from the generator summary");
_Static_assert(N_OF(sc_band_feel_names) == EXPECT_FEEL, "sc_band_feel_names size differs from the summary");
_Static_assert(SC_BAND_CELL_COUNT == EXPECT_CELL, "SC_BAND_CELL_COUNT differs from the generator summary");
_Static_assert(N_OF(sc_band_cells) == EXPECT_CELL, "sc_band_cells size differs from the summary");
_Static_assert(SC_BAND_CELL_POOL == EXPECT_CELL_POOL, "SC_BAND_CELL_POOL differs from the generator summary");
_Static_assert(N_OF(sc_band_cell_ticks) == EXPECT_CELL_POOL, "sc_band_cell_ticks size differs from the summary");
_Static_assert(SC_BAND_LEAN_COUNT == EXPECT_LEAN, "SC_BAND_LEAN_COUNT differs from the generator summary");
_Static_assert(N_OF(sc_band_leans) == EXPECT_LEAN, "sc_band_leans size differs from the summary");
_Static_assert(SC_BAND_VOICE_ORDER_COUNT == EXPECT_VOICE_ORDER, "SC_BAND_VOICE_ORDER_COUNT differs from the generator summary");
_Static_assert(N_OF(sc_band_voice_order) == EXPECT_VOICE_ORDER, "sc_band_voice_order size differs from the summary");
_Static_assert(SC_BAND_DRUM_COUNT == EXPECT_DRUM, "SC_BAND_DRUM_COUNT differs from the generator summary");
_Static_assert(N_OF(sc_band_drum_grooves) == EXPECT_DRUM, "sc_band_drum_grooves size differs from the summary");
_Static_assert(N_OF(sc_band_drum_lanes) == EXPECT_DRUM_LANES, "sc_band_drum_lanes size differs from the summary");
_Static_assert(N_OF(sc_band_drum_overlays) == EXPECT_DRUM_OVERLAYS, "sc_band_drum_overlays size differs from the summary");
_Static_assert(N_OF(sc_band_drum_steps) == EXPECT_DRUM_POOL, "sc_band_drum_steps size differs from the summary");

_Static_assert(N_OF(sc_band_style_feels) == EXPECT_STYLE_FEELS, "sc_band_style_feels size differs from the summary");

static void test_comp(void)
{
    size_t covered = 0;
    int retarget = 0, drop = 0, variants = 0;
    for (int i = 0; i < SC_BAND_COMP_COUNT; ++i) {
        const sc_band_comp_pattern *p = &sc_band_comp_patterns[i];
        check_str(p->id);
        check_str(p->label);
        CHECK(p->div >= 1 && p->div <= 4);
        CHECK(p->bars == 1 || p->bars == 2);
        CHECK(p->steps == p->div * 4 * p->bars);
        size_t span = (size_t)p->steps * (1u + p->variants);
        CHECK_MSG((size_t)p->offset == covered, "comp %s: offset %u, expected %zu", p->id,
                  p->offset, covered);
        CHECK(p->offset + span <= SC_BAND_COMP_POOL);
        covered += span;
        CHECK(p->category <= SC_BAND_CAT_DROP);
        CHECK((p->flags & SC_BAND_PAT_RETARGET) || p->category == SC_BAND_CAT_KEYS);
        CHECK(((p->flags & SC_BAND_PAT_DROP) != 0) == (p->category == SC_BAND_CAT_DROP));
        CHECK((p->flags & ~(15u | SC_BAND_PAT_PARALLEL | SC_BAND_PAT_CONSTANT)) == 0);
        CHECK(!(p->flags & SC_BAND_PAT_CONSTANT) || (p->flags & SC_BAND_PAT_PARALLEL));
        retarget += (p->flags & SC_BAND_PAT_RETARGET) != 0;
        drop += p->category == SC_BAND_CAT_DROP;
        variants += p->variants;
        int hits = 0;
        for (size_t k = 0; k < span && p->offset + k < SC_BAND_COMP_POOL; ++k) {
            uint8_t s = sc_band_comp_steps[p->offset + k];
            uint8_t t = sc_band_step_target(s);
            if (t == SC_BAND_T_REST) {
                CHECK_MSG(s == 0, "comp %s step %zu: rest with bits 0x%02X", p->id, k, s);
                continue;
            }
            ++hits;
            CHECK(t <= SC_BAND_T_LAST || t == SC_BAND_T_ARP);
            CHECK(sc_band_step_artic(s) < SC_BAND_ARTIC_COUNT);
            /* no player reads a drone or a scale degree */
            if (t >= SC_BAND_T_DRONE && t < SC_BAND_T_COUNT)
                CHECK_MSG(p->category == SC_BAND_CAT_DROP, "comp %s: target %u", p->id, t);
        }
        CHECK_MSG(hits > 0, "comp %s has no hits", p->id);
    }
    CHECK(covered == SC_BAND_COMP_POOL);
    printf("comp patterns: %d, %d need retargeting (%d drop), %d variant grids\n",
           SC_BAND_COMP_COUNT, retarget, drop, variants);
}

static void test_bass(void)
{
    size_t covered = 0;
    int gens = 0;
    for (int i = 0; i < SC_BAND_BASS_COUNT; ++i) {
        const sc_band_bass_figure *f = &sc_band_bass_figures[i];
        check_str(f->id);
        check_str(f->label);
        CHECK((size_t)f->offset == covered);
        if (f->generator != SC_BAND_GEN_PATTERN) {
            CHECK(f->generator <= SC_BAND_GEN_COUNTERLINE);
            CHECK(f->steps == 0 && f->div == 0 && f->bars == 0);
            ++gens;
            continue;
        }
        CHECK(f->div >= 1 && f->div <= 4 && (f->bars == 1 || f->bars == 2));
        CHECK(f->steps == f->div * 4 * f->bars);
        CHECK(f->offset + f->steps <= SC_BAND_BASS_POOL);
        covered += f->steps;
        bool first_hit = false;
        for (int k = 0; k < f->steps && f->offset + k < SC_BAND_BASS_POOL; ++k) {
            const sc_band_bass_step *s = &sc_band_bass_steps[f->offset + k];
            CHECK((s->flags & ~127u) == 0);
            CHECK((s->flags & SC_BAND_B_PEDAL) != SC_BAND_B_PEDAL);
            if (!(s->flags & SC_BAND_B_ON)) {
                CHECK(s->flags == 0 && s->iv == 0);
                continue;
            }
            CHECK(s->iv >= 0 && s->iv <= 12);
            if (k == 0) first_hit = true;
        }
        CHECK_MSG(first_hit, "bass %s does not start on a hit", f->id);
    }
    CHECK(covered == SC_BAND_BASS_POOL);
    CHECK(gens == 2);
}

static void test_scales_and_progressions(void)
{
    for (int i = 0; i < SC_BAND_SCALE_COUNT; ++i) {
        const sc_band_scale *s = &sc_band_scales[i];
        check_str(s->id);
        CHECK(s->count >= 5 && s->count <= 8 && s->iv[0] == 0);
        for (int k = 1; k < s->count; ++k)
            CHECK(s->iv[k] > s->iv[k - 1] && s->iv[k] < 12);
    }

    int slots = 0, covered = 0;
    for (int i = 0; i < SC_BAND_PROG_COUNT; ++i) {
        const sc_band_progression *p = &sc_band_progressions[i];
        check_str(p->id);
        CHECK(p->offset == covered);
        CHECK(p->count >= 1 && p->count <= SC_MAX_CHORDS);
        CHECK(p->offset + p->count <= SC_BAND_PROG_POOL);
        CHECK(p->mode < SC_MODE_COUNT);
        covered += p->count;
        for (int k = 0; k < p->count && p->offset + k < SC_BAND_PROG_POOL; ++k) {
            const uint8_t *h = sc_band_prog_slots[p->offset + k];
            CHECK_MSG(sc_slot_valid(h), "progression %s chord %d", p->id, k);
            sc_chord c;
            memset(&c, 0, sizeof c);
            memcpy(c.h, h, 4);
            c.top_tone = -1;
            c.length_16ths = 16;
            sc_harmony_frame f;
            sc_harmony_compile_one(0, p->mode, &c, NULL, &f);
            CHECK_MSG(!(f.flags & SC_HF_INVALID), "progression %s chord %d invalid", p->id, k);
            ++slots;
        }
    }
    CHECK(covered == SC_BAND_PROG_POOL && slots == SC_BAND_PROG_POOL);
}

/* Root pitch class and family of chord k of a progression, compiled in C. */
static void prog_chord(int prog, int k, int *root, int *family)
{
    const sc_band_progression *p = &sc_band_progressions[prog];
    sc_chord c;
    memset(&c, 0, sizeof c);
    memcpy(c.h, sc_band_prog_slots[p->offset + k], 4);
    c.top_tone = -1;
    c.length_16ths = 16;
    sc_harmony_frame f;
    sc_harmony_compile_one(0, p->mode, &c, NULL, &f);
    *root = f.root_pc;
    *family = f.family;
}

static void test_progression_spots(void)
{
    static const struct { int prog, k, root, family; } SPOT[] = {
        { SC_BAND_PROG_diatonic_7ths, 4, 7, SC_FAM_DOM },       /* V7 */
        { SC_BAND_PROG_diatonic_7ths, 6, 11, SC_FAM_HDIM },     /* viiø7 */
        { SC_BAND_PROG_I_V_vi_IV, 2, 9, SC_FAM_MIN },           /* vi */
        { SC_BAND_PROG_jazz_blues, 0, 0, SC_FAM_DOM },          /* I7 */
        { SC_BAND_PROG_jazz_blues, 5, 6, SC_FAM_DIM7 },         /* #iv dim7 */
        { SC_BAND_PROG_jazz_blues, 7, 9, SC_FAM_DOM },          /* VI7 */
        { SC_BAND_PROG_minor_ii_V_i, 0, 2, SC_FAM_HDIM },       /* iiø7 in minor */
        { SC_BAND_PROG_minor_ii_V_i, 1, 7, SC_FAM_DOM },        /* V7 in minor */
        { SC_BAND_PROG_minor_ii_V_i, 2, 0, SC_FAM_MIN },        /* i7 */
        { SC_BAND_PROG_andalusian, 3, 7, SC_FAM_DOM },          /* harmonic V7 */
        { SC_BAND_PROG_andalusian, 1, 10, SC_FAM_MAJ },         /* VII */
        { SC_BAND_PROG_phrygian_vamp, 1, 1, SC_FAM_MAJ },       /* bII */
        { SC_BAND_PROG_mixolydian_rock, 1, 10, SC_FAM_MAJ },    /* bVII */
        { SC_BAND_PROG_metal_death_tritone, 3, 6, SC_FAM_MIN }, /* bv */
        { SC_BAND_PROG_tritone_sub_ii_V_I, 1, 1, SC_FAM_DOM },  /* bII7 */
        { SC_BAND_PROG_backdoor_ii_V, 0, 5, SC_FAM_MIN },       /* iv7 */
        { SC_BAND_PROG_backdoor_ii_V, 1, 10, SC_FAM_DOM },      /* bVII7 */
        { SC_BAND_PROG_ws_sixth_turnaround, 0, 0, SC_FAM_MAJ }, /* I6 */
        { SC_BAND_PROG_i_VI_III_VII, 1, 8, SC_FAM_MAJ },        /* VI in minor */
        { SC_BAND_PROG_lydian_vamp, 1, 2, SC_FAM_MAJ },         /* II in lydian */
        { SC_BAND_PROG_dorian_vamp, 1, 5, SC_FAM_MAJ },         /* IV in dorian */
    };
    for (size_t i = 0; i < N_OF(SPOT); ++i) {
        int root, fam;
        prog_chord(SPOT[i].prog, SPOT[i].k, &root, &fam);
        CHECK_MSG(root == SPOT[i].root && fam == SPOT[i].family,
                  "%s chord %d: root %d family %d, expected %d %d",
                  sc_band_progressions[SPOT[i].prog].id, SPOT[i].k, root, fam, SPOT[i].root,
                  SPOT[i].family);
    }
}

static void test_styles_and_recipes(void)
{
    for (int i = 0; i < SC_BAND_STYLE_COUNT; ++i) {
        const sc_band_style *s = &sc_band_styles[i];
        check_str(s->id);
        check_str(s->label);
        CHECK(s->default_key < 12);
        CHECK(s->chord_depth <= SC_BAND_DEPTH_NINTH && s->chord_override <= SC_BAND_OVR_DOM7);
        CHECK(s->guide_tones <= 1 && s->swing <= SC_BAND_SWING_SHUFFLE);
        CHECK(s->backing <= SC_BAND_BACK_BOOGIE && s->pad_role <= SC_BAND_PAD_SUSTAIN);
        CHECK(s->prog_count >= 1 && s->prog_offset + s->prog_count <= SC_BAND_STYLE_PROG_POOL);
        CHECK(s->scale_count >= 1 && s->scale_offset + s->scale_count <= SC_BAND_STYLE_SCALE_POOL);
        for (int k = 0; k < s->prog_count; ++k)
            CHECK(sc_band_style_progs[s->prog_offset + k] < SC_BAND_PROG_COUNT);
        for (int k = 0; k < s->scale_count; ++k)
            CHECK(sc_band_style_scales[s->scale_offset + k] < SC_BAND_SCALE_COUNT);
    }
    for (int f = 0; f < SC_BAND_FEEL_COUNT; ++f)
        check_str(sc_band_feel_names[f]);
    CHECK(strcmp(sc_band_feel_names[0], "default") == 0);

    bool style_has[SC_BAND_STYLE_COUNT] = { false };
    int unplayable = 0;
    for (int i = 0; i < SC_BAND_RECIPE_COUNT; ++i) {
        const sc_band_recipe *r = &sc_band_recipes[i];
        CHECK(r->style < SC_BAND_STYLE_COUNT && r->feel < SC_BAND_FEEL_COUNT);
        CHECK(r->tier < SC_BAND_TIER_COUNT);
        CHECK(r->comp < SC_BAND_COMP_COUNT && r->bass < SC_BAND_BASS_COUNT);
        CHECK((r->ensemble & ~15u) == 0);
        /* the drummer plays exactly where a groove is picked */
        CHECK(((r->ensemble & SC_BAND_ENS_DRUMS) != 0) == (r->drums != SC_BAND_NONE));
        if (r->drums != SC_BAND_NONE)
            CHECK(r->drums < SC_BAND_DRUM_COUNT);
        CHECK((r->lane_comp == SC_BAND_NONE) == (r->lane_kind == SC_BAND_NONE));
        if (r->lane_comp != SC_BAND_NONE)
            CHECK(r->lane_comp < SC_BAND_COMP_COUNT && r->lane_kind <= SC_BAND_LANE_STAB);
        if (r->style < SC_BAND_STYLE_COUNT)
            style_has[r->style] = true;
        if (r->comp < SC_BAND_COMP_COUNT &&
            (sc_band_comp_patterns[r->comp].flags & SC_BAND_PAT_RETARGET))
            ++unplayable;
        for (int j = 0; j < i; ++j) {
            const sc_band_recipe *q = &sc_band_recipes[j];
            CHECK(!(q->style == r->style && q->feel == r->feel && q->tier == r->tier));
        }
    }
    for (int s = 0; s < SC_BAND_STYLE_COUNT; ++s)
        CHECK_MSG(style_has[s], "style %s has no recipe", sc_band_styles[s].id);
    printf("recipes: %d, %d pick a comp that needs retargeting\n", SC_BAND_RECIPE_COUNT,
           unplayable);
}

/* Checks `count` lanes from `first`; each lane covers `bars` bars. Returns the number
 * of hits. `next_lane` and `next_step` track that lanes and steps are laid out in order
 * with no gaps. */
static int check_drum_lanes(const char *id, int first, int count, int bars, int *next_lane,
                            size_t *next_step)
{
    int hits = 0;
    CHECK_MSG(first == *next_lane, "drum %s: lane offset %d, expected %d", id, first, *next_lane);
    CHECK(first + count <= SC_BAND_DRUM_LANE_COUNT);
    for (int i = first; i < first + count && i < SC_BAND_DRUM_LANE_COUNT; ++i) {
        const sc_band_drum_lane *l = &sc_band_drum_lanes[i];
        CHECK(l->voice < SC_BAND_DV_ALL);
        CHECK(l->div >= 1 && l->div <= 4);
        CHECK(l->steps == l->div * 4 * bars);
        CHECK(l->vel_pct >= 1 && l->vel_pct <= 100);
        CHECK(sc_band_drum_lane_tiers[i] >= 1 && sc_band_drum_lane_tiers[i] <= 7);
        CHECK((size_t)l->offset == *next_step);
        CHECK((size_t)l->offset + l->steps <= SC_BAND_DRUM_POOL);
        for (int k = 0; k < l->steps && (size_t)l->offset + k < SC_BAND_DRUM_POOL; ++k) {
            const uint8_t s = sc_band_drum_steps[l->offset + k], h = sc_band_drum_step_hit(s);
            const uint8_t lock = sc_band_drum_step_lock(s);
            CHECK(h < SC_BAND_HIT_COUNT);
            CHECK(sc_band_drum_step_from(s) < SC_BAND_TIER_COUNT);
            CHECK(h != SC_BAND_HIT_REST || sc_band_drum_step_from(s) == 0);
            /* only a kick is tied to the bass, and only an optional one is a rest */
            CHECK(lock <= SC_BAND_LOCK_OPTIONAL && (lock == 0 || l->voice == SC_BAND_DV_KICK));
            CHECK(lock == 0 || (lock == SC_BAND_LOCK_OPTIONAL) == (h == SC_BAND_HIT_REST));
            hits += h != SC_BAND_HIT_REST;
        }
        *next_step += l->steps;
    }
    *next_lane = first + count;
    return hits;
}

static void test_drums(void)
{
    int next_lane = 0, next_overlay = 0, with_fill = 0;
    size_t next_step = 0;
    for (int i = 0; i < SC_BAND_DRUM_COUNT; ++i) {
        const sc_band_drum_groove *g = &sc_band_drum_grooves[i];
        check_str(g->id);
        CHECK(g->div >= 2 && g->div <= 4 && (g->bars == 1 || g->bars == 2));
        CHECK(g->fill < SC_BAND_FILL_COUNT && g->fill_every_bars <= 32);
        CHECK((g->flags & ~1u) == 0);
        /* a pre-swung groove is written in triplets */
        CHECK(((g->flags & SC_BAND_DRUM_PRE_SWUNG) != 0) == (g->div == 3));
        CHECK(g->lane_count >= 2 || sc_band_drum_infos[i].flags & SC_BAND_INFO_PLAIN); /* he may have a kick alone */
        int hits = check_drum_lanes(g->id, g->lane_offset, g->lane_count, g->bars, &next_lane,
                                    &next_step);
        CHECK_MSG(hits > 0, "drum groove %s has no hits", g->id);
        with_fill += g->fill != SC_BAND_FILL_NONE;
        if (g->overlay_count == 0)
            continue;
        CHECK(g->overlay_offset == next_overlay);
        CHECK(g->overlay_offset + g->overlay_count <= SC_BAND_DRUM_OVERLAY_COUNT);
        for (int k = 0; k < g->overlay_count; ++k) {
            const sc_band_drum_overlay *ov = &sc_band_drum_overlays[g->overlay_offset + k];
            check_drum_lanes(g->id, ov->lane_offset, ov->lane_count, 1, &next_lane, &next_step);
        }
        /* the first overlay is the empty one: a bar may carry no extra lane */
        CHECK(sc_band_drum_overlays[g->overlay_offset].lane_count == 0);
        next_overlay += g->overlay_count;
    }
    CHECK(next_lane == SC_BAND_DRUM_LANE_COUNT && next_step == SC_BAND_DRUM_POOL);
    CHECK(next_overlay == SC_BAND_DRUM_OVERLAY_COUNT);
    CHECK(sc_band_drum_hit_pct[SC_BAND_HIT_REST] == 0);
    CHECK(sc_band_drum_hit_pct[SC_BAND_HIT_ACCENT] > sc_band_drum_hit_pct[SC_BAND_HIT_NORMAL] &&
          sc_band_drum_hit_pct[SC_BAND_HIT_NORMAL] > sc_band_drum_hit_pct[SC_BAND_HIT_GHOST] &&
          sc_band_drum_hit_pct[SC_BAND_HIT_GHOST] > sc_band_drum_hit_pct[SC_BAND_HIT_FEATHER] &&
          sc_band_drum_hit_pct[SC_BAND_HIT_FEATHER] > 0);
    printf("drum grooves: %d (%d with a fill family), %d lanes\n", SC_BAND_DRUM_COUNT, with_fill,
           SC_BAND_DRUM_LANE_COUNT);
}

/* The feels: grouped by style, the default first, each with recipes for all it says, tempo
 * ranges in order, swing where a groove on triplets needs it. */
static void test_style_feels(void)
{
    int style = -1, number = 0, nexts = 0;
    for (int i = 0; i < SC_BAND_STYLE_FEEL_COUNT; ++i) {
        const sc_band_style_feel *f = &sc_band_style_feels[i];
        check_str(f->name);
        CHECK_MSG(strlen(f->name) <= 12, "%s is too long", f->name);
        CHECK(f->style == style || f->style == style + 1);
        number = f->style == style ? number + 1 : 0;
        style = f->style;
        CHECK(number < 5 && (number == 0) == (f->feel == SC_BAND_FEEL_default));
        CHECK_MSG(f->bpm[0] >= 40 && f->bpm[0] < f->bpm[1] && f->bpm[1] < f->bpm[2] &&
                      f->bpm[2] <= 240, "%s: tempo", f->name);
        CHECK(f->swing_pct >= 50 && f->swing_pct <= 67);
        CHECK(f->swing_grid == 8 || f->swing_grid == 16);
        CHECK(f->kit_pct >= 50 && f->kit_pct <= 100);
        CHECK(f->next == SC_BAND_NONE || f->next == nexts++); /* each used once, in order */
        int recipes = 0;
        for (int k = 0; k < SC_BAND_RECIPE_COUNT; ++k) {
            const sc_band_recipe *r = &sc_band_recipes[k];
            if (r->style != f->style || r->feel != f->feel)
                continue;
            ++recipes;
            if (r->drums != SC_BAND_NONE && sc_band_drum_grooves[r->drums].div == 3)
                CHECK_MSG(f->swing_pct == 67 && f->swing_grid == 8, "%s: swing", f->name);
        }
        CHECK(recipes >= 1);
        for (int k = i - number; k < i; ++k)
            CHECK(strcmp(f->name, sc_band_style_feels[k].name) != 0);
    }
    CHECK(style == SC_BAND_STYLE_COUNT - 1 && nexts == EXPECT_FEEL_NEXTS);
    for (int i = 0; i < EXPECT_FEEL_NEXTS; ++i) {
        const sc_band_feel_next *n = &sc_band_feel_nexts[i];
        check_str(n->name);
        CHECK(strlen(n->name) <= 12 && n->bpm[0] >= 40 && n->bpm[0] < n->bpm[1] &&
              n->bpm[1] < n->bpm[2] && n->bpm[2] <= 240);
        CHECK(n->swing_pct >= 50 && n->swing_pct <= 67 &&
              (n->swing_grid == 8 || n->swing_grid == 16));
        CHECK(n->drums == SC_BAND_NONE || n->drums < SC_BAND_DRUM_COUNT);
        CHECK(!n->ease || (n->swing_pct == 67 && n->swing_grid == 8));
        for (int t = 0; t < 3; ++t)
            CHECK((n->comp[t] == SC_BAND_NONE || n->comp[t] < SC_BAND_COMP_COUNT) &&
                  (n->bass[t] == SC_BAND_NONE || n->bass[t] < SC_BAND_BASS_COUNT));
    }
    for (int s = 0; s < SC_BAND_STYLE_COUNT; ++s)
        for (int k = 0; k < 2; ++k)
            CHECK(sc_band_style_default[s][k] < sc_style_feel_count(s));
    for (int i = 0; i < SC_BAND_BASS_COUNT; ++i) { /* a length never reaches the next note */
        const sc_band_bass_figure *b = &sc_band_bass_figures[i];
        for (int k = 0; k < b->steps; ++k) {
            const int tenths = sc_band_bass_lens[b->offset + k];
            int room = 1;
            while (room < b->steps && !sc_band_bass_steps[b->offset + (k + room) % b->steps].flags)
                ++room;
            CHECK_MSG(tenths == 0 || (sc_band_bass_steps[b->offset + k].flags &&
                                      tenths <= 10 * room), "%s step %d", b->id, k + 1);
        }
    }
    for (int g = 0; g < SC_BAND_DRUM_COUNT; ++g) {
        const sc_band_drum_info *d = &sc_band_drum_infos[g];
        for (int t = 0; t < 3; ++t)
            CHECK(d->fill_every[t] <= 32 && d->turn_beats[t] <= 2);
        const bool plain = d->flags & SC_BAND_INFO_PLAIN;
        if (plain) {
            const sc_band_drum_groove *b = &sc_band_drum_grooves[g];
            CHECK(b->bars == 1 && b->fill == SC_BAND_FILL_NONE && b->overlay_count == 0);
            CHECK(!d->fill_every[0] && !d->fill_every[1] && !d->fill_every[2]);
            CHECK(!d->turn_beats[0] && !d->turn_beats[1] && !d->turn_beats[2]);
        }
        CHECK(plain || !(d->flags & SC_BAND_INFO_TIERED) || (d->bank < SC_BAND_BANK_COUNT &&
                                                    d->moves < SC_BAND_MOVES_COUNT));
        CHECK(d->overlays_from < SC_BAND_TIER_COUNT);
    }
    for (int s = 0; s < SC_BAND_STYLE_COUNT; ++s) /* and nobody else plays one of those */
        CHECK(sc_band_style_plain[s] == SC_BAND_NONE ||
              (sc_band_style_plain[s] < SC_BAND_DRUM_COUNT &&
               (sc_band_drum_infos[sc_band_style_plain[s]].flags & SC_BAND_INFO_PLAIN)));
    for (int r = 0; r < SC_BAND_RECIPE_COUNT; ++r)
        CHECK(sc_band_recipes[r].drums == SC_BAND_NONE ||
              !(sc_band_drum_infos[sc_band_recipes[r].drums].flags & SC_BAND_INFO_PLAIN));
}

static void test_small_tables(void)
{
    for (int i = 0; i < SC_BAND_CELL_COUNT; ++i) {
        const sc_band_cell *c = &sc_band_cells[i];
        check_str(c->id);
        check_str(c->label);
        CHECK(c->count >= 1 && c->offset + c->count <= SC_BAND_CELL_POOL);
        uint32_t sum = 0;
        for (int k = 0; k < c->count; ++k) {
            uint16_t t = sc_band_cell_ticks[c->offset + k];
            CHECK(t > 0);
            sum += t;
        }
        CHECK_MSG(sum % SC_PPQ == 0, "cell %s sums to %u ticks", c->id, sum);
    }
    for (int i = 0; i < SC_BAND_LEAN_COUNT; ++i) {
        const sc_band_lean *l = &sc_band_leans[i];
        CHECK(l->style < SC_BAND_STYLE_COUNT);
        CHECK(l->comp_us >= -20000 && l->comp_us <= 20000);
        CHECK(l->bass_us >= -20000 && l->bass_us <= 20000);
        CHECK(l->snare_us >= 0 && l->snare_us <= 20000);
        CHECK(l->xstick_us >= 0 && l->xstick_us <= 20000);
        CHECK(l->comp_us != 0 || l->bass_us != 0 || l->snare_us != 0 || l->xstick_us != 0);
    }
    CHECK(sc_band_artic_len_pct[SC_BAND_A_STAB] == 45);
    CHECK(sc_band_artic_len_pct[SC_BAND_A_SUS] == SC_BAND_LEN_TO_NEXT);
    CHECK(sc_band_artic_len_pct[SC_BAND_A_RING] == SC_BAND_LEN_TO_END);
    CHECK(sc_band_vel_tier_pct[0] < sc_band_vel_tier_pct[1] &&
          sc_band_vel_tier_pct[1] < sc_band_vel_tier_pct[2] && sc_band_vel_tier_pct[2] == 100);
    CHECK(sc_band_swing_permille[0] == 500 && sc_band_swing_permille[2] <= 750);
    for (int i = 0; i < 3; ++i)
        CHECK(sc_band_energy_tier[i] < SC_BAND_TIER_COUNT);
    CHECK(sc_band_bass_range.floor < sc_band_bass_range.root_cap &&
          sc_band_bass_range.root_cap < sc_band_bass_range.ceil);
    for (int i = 0; i < SC_BAND_VOICE_ORDER_COUNT; ++i) {
        check_str(sc_band_voice_order[i].tone);
        CHECK(sc_band_voice_order[i].rank <= 5);
    }
}

static void report_size(void)
{
    size_t data = sizeof sc_band_comp_steps + sizeof sc_band_comp_patterns +
                  sizeof sc_band_bass_steps + sizeof sc_band_bass_figures +
                  sizeof sc_band_scales + sizeof sc_band_prog_slots +
                  sizeof sc_band_progressions + sizeof sc_band_style_progs +
                  sizeof sc_band_style_scales + sizeof sc_band_styles +
                  sizeof sc_band_feel_names + sizeof sc_band_recipes +
                  sizeof sc_band_cell_ticks + sizeof sc_band_cells + sizeof sc_band_leans +
                  sizeof sc_band_artic_len_pct + sizeof sc_band_vel_tier_pct +
                  sizeof sc_band_swing_permille + sizeof sc_band_energy_tier +
                  sizeof sc_band_tier_vel_pct + sizeof sc_band_bass_range +
                  sizeof sc_band_voice_order + sizeof sc_band_drum_steps +
                  sizeof sc_band_drum_lanes + sizeof sc_band_drum_overlays +
                  sizeof sc_band_drum_grooves + sizeof sc_band_drum_hit_pct +
                  sizeof sc_band_drum_lane_tiers + sizeof sc_band_drum_infos +
                  sizeof sc_band_style_feels + sizeof sc_band_feel_nexts +
                  sizeof sc_band_style_default + sizeof sc_band_bass_lens +
                  sizeof sc_band_fill_defs + sizeof sc_band_fill_lanes + sizeof sc_band_fill_steps +
                  sizeof sc_band_fill_ids + sizeof sc_band_groove_fills;
    printf("band tables const size: %zu bytes of tables + %zu bytes of strings = %zu bytes\n",
           data, g_string_bytes, data + g_string_bytes);
}

_Static_assert(SC_BAND_FILL_DEF_COUNT == EXPECT_FILL && SC_BAND_FILL_LANE_COUNT == EXPECT_FILL_LANES &&
               SC_BAND_FILL_POOL == EXPECT_FILL_POOL && SC_BAND_FILL_ID_COUNT == EXPECT_FILL_IDS,
               "the fills differ from the generator summary");

/* The fills written for grooves: laid out in order, hits and rolls known, the limits kept. */
static void test_own_fills(void)
{
    int lane = 0, step = 0, id = 0;
    for (int i = 0; i < SC_BAND_FILL_DEF_COUNT; ++i) {
        const sc_band_fill_def *f = &sc_band_fill_defs[i];
        int hits = 0;
        CHECK(f->beats == 1 || f->beats == 2 || f->beats == 4);
        CHECK(f->use >= 1 && f->use <= 7 && f->low <= 1 && f->crash <= 1 && !(f->keeps >> SC_BAND_DV_SHAKER));
        CHECK(!(f->use & SC_BAND_FILL_TURN) || f->beats == 1);
        CHECK(f->lane_offset == lane && lane + f->lane_count <= SC_BAND_FILL_LANE_COUNT);
        for (; lane < f->lane_offset + f->lane_count; ++lane) {
            const sc_band_drum_lane *l = &sc_band_fill_lanes[lane];
            CHECK(l->offset == step && l->steps == l->div * f->beats && (l->div == 3 || l->div == 4));
            CHECK(l->voice <= SC_BAND_DV_CLAP && l->vel_pct >= 1 && l->vel_pct <= 100);
            CHECK(!(f->keeps >> l->voice & 1u));
            for (int k = 0; k < l->steps; ++k, ++step) {
                const uint8_t s = sc_band_fill_steps[step], r = (uint8_t)(s >> 3);
                CHECK((s & 7u) < SC_BAND_HIT_COUNT && (r & 7u) < SC_BAND_ROLL_COUNT && ((s & 7u) || !r));
                CHECK(k + sc_band_roll_steps(r) <= l->steps);
                hits += (s & 7u) ? sc_band_roll_hits(r) : 0;
            }
        }
        CHECK(hits <= SC_BAND_FILL_HITS_MAX);
    }
    CHECK(lane == SC_BAND_FILL_LANE_COUNT && step == SC_BAND_FILL_POOL);
    for (int g = 0; g < SC_BAND_DRUM_COUNT; ++g) {
        const sc_band_groove_fill_list *l = &sc_band_groove_fills[g];
        const uint8_t *turn = sc_band_drum_infos[g].turn_beats, *every = sc_band_drum_infos[g].fill_every;
        unsigned use = 0, bar_long = 0;
        CHECK(l->count <= SC_BAND_GROOVE_FILLS_MAX && (l->count == 0 || l->offset == id));
        for (int k = 0; k < l->count; ++k, ++id) {
            CHECK(sc_band_fill_ids[id] < SC_BAND_FILL_DEF_COUNT);
            const sc_band_fill_def *f = &sc_band_fill_defs[sc_band_fill_ids[id]];
            use |= f->use;
            bar_long |= f->use & SC_BAND_FILL_PRESS && f->beats == 4;
        }
        for (int t = 0; t < 3 && l->count; ++t) {
            CHECK(turn[t] == 0 || (turn[t] == 1 && use & SC_BAND_FILL_TURN));
            CHECK(every[t] == 0 || (every[t] % sc_band_drum_grooves[g].bars == 0 && use & SC_BAND_FILL_AUTO));
        }
        CHECK(!(use & SC_BAND_FILL_PRESS) || bar_long); /* an early press needs one */
    }
    CHECK(id == SC_BAND_FILL_ID_COUNT);
    printf("own fills: %d, %d bytes\n", SC_BAND_FILL_DEF_COUNT,
           (int)(sizeof sc_band_fill_defs + sizeof sc_band_fill_lanes + sizeof sc_band_fill_steps +
                 sizeof sc_band_fill_ids + sizeof sc_band_groove_fills));
}

int main(void)
{
    test_comp();
    test_bass();
    test_scales_and_progressions();
    test_progression_spots();
    test_styles_and_recipes();
    test_drums();
    test_own_fills();
    test_style_feels();
    test_small_tables();
    report_size();
    return test_finish("test_band_tables");
}
