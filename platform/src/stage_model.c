/* The Stage's state and geometry. See stage_model.h. No SDL. */
#include "stage_model.h"
#include "motion.h"

#include <math.h>
#include <string.h>

#define LONG_AGO (-1e9)
#define HIT_FLOOR 0.02
#define CHORD_MS 30.0 /* notes of one seat this close together are one chord */

/* Chord change: the old petals fold first, the new ones follow one after another. */
#define OPEN_DELAY   60.0
#define OPEN_STAGGER 30.0

/* ---- Players ------------------------------------------------------------------- */

player_kind stage_player_for_role(uint8_t role)
{
    switch (role) {
    case SC_SEAT_BASS:    return PLAYER_BASS;
    case SC_SEAT_ARP:     return PLAYER_ARP;
    case SC_SEAT_LEAD:    return PLAYER_LEAD;
    case SC_SEAT_SECTION: return PLAYER_PAD;
    case SC_SEAT_DRUMS:   return PLAYER_DRUMS;
    default:              return PLAYER_KEYS;
    }
}

/* Seats of the demo song by role: chords 0, bass 1, arp 2, lead 3, section 4, spare
 * section 5, spare lead 6, drums 7. */
static const uint8_t chair_seat[STAGE_MAX_CHAIRS] = { 0, 1, 7, 3, 4, 2, 5, 6 };

int stage_chair_seat(int chair)
{
    return chair >= 0 && chair < STAGE_MAX_CHAIRS ? chair_seat[chair] : 0;
}

int stage_seat_chair(int seat)
{
    for (int i = 0; i < STAGE_MAX_CHAIRS; ++i)
        if (chair_seat[i] == seat)
            return i;
    return -1;
}

int stage_seat_players(const sc_song *song, stage_chair out[STAGE_MAX_CHAIRS])
{
    int last = 0;
    memset(out, 0, sizeof(stage_chair) * STAGE_MAX_CHAIRS);
    for (int i = 0; i < STAGE_MAX_CHAIRS; ++i) {
        out[i].seat = chair_seat[i];
        const sc_seat *s = song ? &song->seats[chair_seat[i]] : NULL;
        if (!s || !s->enabled)
            continue;
        out[i].state = (uint8_t)(s->muted ? CHAIR_MUTED : CHAIR_PLAYING);
        out[i].kind = (uint8_t)stage_player_for_role(s->role);
        last = i + 1;
    }
    return last <= 4 ? 4 : last <= 6 ? 6 : 8;
}

void stage_mute_players(stage_chair chairs[STAGE_MAX_CHAIRS], uint32_t seats)
{
    for (int i = 0; i < STAGE_MAX_CHAIRS; ++i)
        if (chairs[i].state == CHAIR_PLAYING && ((seats >> chairs[i].seat) & 1u))
            chairs[i].state = CHAIR_MUTED;
}

/* ---- Layout -------------------------------------------------------------------- */

void stage_layout_compute(stage_layout *l, int w, int h, int chairs)
{
    memset(l, 0, sizeof *l);
    int tall = w >= 720 && h >= 720;
    l->cx = (float)(w / 2);
    l->cy = (float)(h / 2 - 32);
    l->scale = tall ? 1.5f : 1.0f;
    l->chairs = chairs <= 4 ? 4 : chairs <= 6 ? 6 : 8;
    if (l->chairs == 4) {
        l->pitch = 144; l->rest = 64; l->hit = 84;
    } else if (l->chairs == 6) {
        l->pitch = 96; l->rest = 56; l->hit = 72;
    } else {
        l->pitch = w >= 720 ? 80 : 72; l->rest = 44; l->hit = 56;
    }
    if (tall) {
        l->rest += 16;
        l->hit += 16;
    }
    l->feet_y = h - 40;
    l->number_y = h - 32;
    l->left = 32;
    l->right = w - 32;
    for (int i = 0; i < STAGE_MAX_CHAIRS; ++i)
        l->chair_x[i] = w / 2 + ((2 * i - (l->chairs - 1)) * l->pitch) / 2;
}

static int between(int a, int b, double u)
{
    double v = motion_lerp((double)a, (double)b, u);
    return (int)(v < 0.0 ? v - 0.5 : v + 0.5);
}

void stage_layout_blend(stage_layout *l, int w, int h, int from, int to, double u)
{
    stage_layout_compute(l, w, h, to);
    if (from == to || u >= 1.0)
        return;
    stage_layout a;
    stage_layout_compute(&a, w, h, from);
    l->pitch = between(a.pitch, l->pitch, u);
    l->rest = between(a.rest, l->rest, u);
    l->hit = between(a.hit, l->hit, u);
    for (int i = 0; i < STAGE_MAX_CHAIRS; ++i)
        l->chair_x[i] = between(a.chair_x[i], l->chair_x[i], u);
    if (a.chairs > l->chairs) /* those leaving are drawn until the row has closed */
        l->chairs = a.chairs;
}

/* ---- The chord flower ---------------------------------------------------------- */

void stage_flower_spec(const sc_song *song, int i, int density, flower_spec *out)
{
    memset(out, 0, sizeof *out);
    out->root = -1;
    out->density = density < 0 ? 0 : density > 2 ? 2 : density;
    if (!song || i < 0 || i >= SC_MAX_CHORDS || i >= (int)song->chord_count)
        return;
    const sc_harmony_frame *f = &song->frames[i];
    int n = f->tone_count > SC_MAX_CHORD_NOTES ? SC_MAX_CHORD_NOTES : f->tone_count;
    for (int k = 0; k < n; ++k) {
        out->pc[k] = (uint8_t)((f->root_pc + f->tone_iv[k]) % 12);
        if (f->tone_iv[k] == 0 && out->root < 0)
            out->root = k;
    }
    out->petals = n;

    int seat = sc_song_find_seat(song, SC_SEAT_CHORDS);
    int rich = seat >= 0 ? sc_seat_richness(song, seat) : 0;
    unsigned add = f->add_mask[rich];
    for (int iv = 0; iv < 12 && out->added < n; ++iv)
        if ((add >> iv) & 1u)
            out->add_pc[out->added++] = (uint8_t)((f->root_pc + iv) % 12);

    if (f->flags & SC_HF_BORROWED) {
        out->hue = HUE_BORROWED;
    } else {
        switch (sc_slot_degree(song->chords[i].h)) {
        case 0: case 2: case 5: out->hue = HUE_HOME; break;
        case 1: case 3:         out->hue = HUE_AWAY; break;
        default:                out->hue = HUE_TENSE; break;
        }
    }
}

double stage_petal_open(int i, double t)
{
    return ease_out(motion_progress(t, OPEN_DELAY + OPEN_STAGGER * i, T_M));
}

double stage_petal_fold(double t)
{
    return 1.0 - ease_in(motion_progress(t, 0.0, T_S));
}

double stage_open_length(int petals)
{
    return OPEN_DELAY + OPEN_STAGGER * (petals > 0 ? petals - 1 : 0) + T_M;
}

/* ---- Where the song is --------------------------------------------------------- */

void stage_position_at(const sc_song *song, double tick, stage_position *out)
{
    out->chord = out->next = -1;
    out->since = out->to_next = out->at = out->loop = 0.0;
    if (!song)
        return;
    /* The slots that sound: not one without a length, nor one that begins after the end of the longest
     * loop. The engine cuts there too (sc__chord_windows). */
    const int count = song->chord_count > SC_MAX_CHORDS ? SC_MAX_CHORDS : (int)song->chord_count;
    const int32_t most = SC_MAX_LOOP_BARS * 4 * SC_PPQ;
    int32_t start[SC_MAX_CHORDS], length[SC_MAX_CHORDS], total = 0;
    int slot[SC_MAX_CHORDS], n = 0;
    for (int i = 0; i < count && total < most; ++i) {
        int32_t l = (int32_t)song->chords[i].length_16ths * SC_TICKS_PER_16;
        if (l > most - total)
            l = most - total;
        if (l <= 0)
            continue;
        slot[n] = i;
        start[n] = total;
        length[n++] = l;
        total += l;
    }
    if (!n)
        return;
    for (int i = 0; i < n; ++i) {
        /* the longest push that leaves the chord before it at least a 16th */
        int32_t push = sc_push_ticks(song->chords[slot[i]].push);
        while (push > length[(i + n - 1) % n] - SC_TICKS_PER_16)
            push = push > SC_TICKS_PER_16 ? push / 2 : 0;
        start[i] -= push;
    }
    if (tick < 0.0)
        tick = 0.0;
    tick -= (double)total * (double)(int64_t)(tick / (double)total);
    out->at = tick;
    out->loop = (double)total;
    if (tick >= (double)total + start[0]) /* the first chord, pushed over the loop seam */
        tick -= (double)total;
    int cur = 0;
    for (int i = 0; i < n; ++i)
        if (tick >= (double)start[i])
            cur = i;
    out->chord = slot[cur];
    out->next = slot[(cur + 1) % n];
    out->since = tick - (double)start[cur];
    out->to_next = (cur + 1 < n ? (double)start[cur + 1] : (double)(total + start[0])) - tick;
}

void stage_form_at(const sc_song *song, double tick, stage_form *out)
{
    sc_section s[SC_MAX_SECTIONS];
    memset(out, 0, sizeof *out);
    out->next = -1;
    out->count = song ? sc_song_sections(song, s, NULL) : 0;
    if (!out->count)
        return;
    const double loop = (s[out->count - 1].bar + s[out->count - 1].bars) * (double)SC_TICKS_PER_BAR_44;
    tick = tick > 0.0 ? fmod(tick, loop) : 0.0;
    const int bar = (int)(tick / SC_TICKS_PER_BAR_44);
    for (int i = 0; i < out->count; ++i) {
        out->letter[i] = (char)('A' + s[i].letter - 1);
        if (bar >= s[i].bar)
            out->now = i;
    }
    if (bar == s[out->now].bar + s[out->now].bars - 1)
        out->next = (out->now + 1) % out->count;
    out->beat = fmod(tick, (double)SC_PPQ) / SC_PPQ;
}

void stage_split_symbol(const char *sym, char root[SC_SYMBOL_MAX], char rest[SC_SYMBOL_MAX],
                        char bass[SC_SYMBOL_MAX])
{
    int r = 0, q = 0, b = 0;
    if (sym && *sym) {
        root[r++] = *sym++;
        if (*sym == '#' || *sym == 'b')
            root[r++] = *sym++;
    }
    while (sym && *sym && r + q + b < SC_SYMBOL_MAX - 1) {
        /* a slash followed by a note name is the bass; "6/9" is not */
        if (b || (*sym == '/' && sym[1] >= 'A' && sym[1] <= 'G'))
            bass[b++] = *sym++;
        else
            rest[q++] = *sym++;
    }
    root[r] = rest[q] = bass[b] = '\0';
}

/* ---- Hits ---------------------------------------------------------------------- */

void stage_init(stage_model *m)
{
    memset(m, 0, sizeof *m);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        m->t_seat[i] = m->t_walk[i] = LONG_AGO;
    for (int i = 0; i < 12; ++i)
        m->t_pc[i] = LONG_AGO;
    for (int i = 0; i < STAGE_COPIES; ++i)
        m->copy[i].t = LONG_AGO;
    m->t_bass = m->t_beat = m->t_bar = m->t_change = m->t_skin = m->t_fill = LONG_AGO;
    m->chord = -1;
    m->cur.root = m->old.root = -1;
}

void stage_event(stage_model *m, const sc_ui_event *ev, const sc_song *song, double at)
{
    switch (ev->type) {
    case SC_UI_NOTE_ON: {
        if (ev->seat >= SC_MAX_SEATS || !song)
            break;
        const sc_seat *s = &song->seats[ev->seat];
        if (!s->enabled || s->muted)
            break; /* a muted player's notes are generated but not heard */
        player_kind kind = stage_player_for_role(s->role);
        m->t_seat[ev->seat] = at;
        m->v_seat[ev->seat] = (float)ev->velocity / 65535.0f;
        if (kind == PLAYER_DRUMS) {
            m->hits++;
            if (m->fill)
                m->t_fill_hit[m->fill_hits++ % STAGE_SHED] = at;
        }
        if (kind == PLAYER_BASS)
            m->t_bass = at;
        else if (kind != PLAYER_DRUMS)
            m->t_pc[ev->pitch % 12] = at;
        /* One copy per note, but the notes of one chord throw a single copy: the last, so
         * the top voice, decides its height. */
        stage_copy *c = NULL;
        for (int i = 0; i < STAGE_COPIES; ++i)
            if (m->copy[i].used && m->copy[i].seat == ev->seat && at - m->copy[i].t < CHORD_MS)
                c = &m->copy[i];
        if (!c) {
            c = &m->copy[m->copy_next];
            m->copy_next = (m->copy_next + 1) % STAGE_COPIES;
            c->pitch = 0;
            c->t = at;
        }
        if (ev->pitch > c->pitch)
            c->pitch = ev->pitch;
        c->seat = ev->seat;
        c->used = 1;
        break;
    }
    case SC_UI_FILL:
        if (ev->flags & SC_UI_FLAG_REFUSED)
            break;
        if (ev->pitch && !m->fill)
            m->fill_hits = 0;
        m->fill = ev->pitch != 0;
        m->t_fill = at;
        break;
    case SC_UI_TRANSPORT:
        if (m->fill && !ev->pitch) {
            m->fill = 0;
            m->t_fill = at;
        }
        break;
    case SC_UI_BEAT:
        m->t_beat = at;
        m->beats++;
        if (ev->beat == 0)
            m->t_bar = at;
        break;
    default:
        break;
    }
}

void stage_show_chord(stage_model *m, int chord, const flower_spec *spec, double at)
{
    if (m->chord == chord && memcmp(&m->cur, spec, sizeof *spec) == 0)
        return;
    m->old = m->cur;
    if (m->chord < 0)
        m->old.petals = 0;
    m->cur = *spec;
    m->chord = chord;
    m->t_change = at;
}

void stage_walk_on(stage_model *m, uint32_t seats, double at)
{
    int k = 0;
    for (int i = 0; i < STAGE_MAX_CHAIRS; ++i)
        if ((seats >> chair_seat[i]) & 1u)
            m->t_walk[chair_seat[i]] = at + STAGE_WALK_STAGGER * k++;
}

double stage_walk(const stage_model *m, int seat, double now)
{
    return ease_in(motion_progress(now, m->t_walk[seat], T_M));
}

void stage_reskin(stage_model *m, double at)
{
    m->old = m->cur;
    m->t_change = m->t_skin = at;
}

double stage_hit(double now, double t0, double beat_ms)
{
    double d = ease_decay(now - t0, beat_ms);
    return d < HIT_FLOOR ? 0.0 : d;
}

float stage_player_size(const stage_layout *l, double u)
{
    return (float)motion_lerp((double)l->rest, (double)l->hit, ease_clamp(u));
}

float stage_player_hop(double u)
{
    return STAGE_HOP * (float)ease_clamp(u);
}

double stage_pitch_height(uint8_t pitch)
{
    return ease_clamp(((double)pitch - 36.0) / 60.0); /* five octaves from the low C */
}

double stage_fill_star(const stage_model *m, double now)
{
    return m->fill ? ease_out(motion_progress(now, m->t_fill, T_S))
                   : 1.0 - ease_in(motion_progress(now, m->t_fill, T_M));
}

double stage_burst(double t)
{
    if (t < 0.0 || t >= STAGE_COPY_MS)
        return 0.0;
    double u = t / STAGE_COPY_MS;
    return 24.0 * 4.0 * u * (1.0 - u);
}

/* ---- Levels -------------------------------------------------------------------- */

void stage_levels_at(const stage_model *m, const sc_song *song, uint32_t muted, double now,
                     double beat_ms, stage_levels *out)
{
    memset(out, 0, sizeof *out);
    for (int i = 0; song && i < SC_MAX_SEATS; ++i) {
        const sc_seat *s = &song->seats[i];
        if (!s->enabled || s->muted || ((muted >> i) & 1u))
            continue;
        const float v = m->v_seat[i] * (float)stage_hit(now, m->t_seat[i], beat_ms);
        float *part = s->role == SC_SEAT_BASS ? &out->bass
                      : s->role == SC_SEAT_DRUMS ? &out->drums : &out->loudest;
        if (v > *part)
            *part = v;
        if (s->role == SC_SEAT_CHORDS && v > out->chords)
            out->chords = v;
    }
}

void stage_levels_follow(stage_levels *l, const stage_levels *want, double dt)
{
    const float u = dt > 0.0 ? (float)(1.0 - motion_exp(-dt / STAGE_LEVEL_MS)) : 0.0f;
    l->chords += (want->chords - l->chords) * u;
    l->bass += (want->bass - l->bass) * u;
    l->drums += (want->drums - l->drums) * u;
    l->loudest += (want->loudest - l->loudest) * u;
}
