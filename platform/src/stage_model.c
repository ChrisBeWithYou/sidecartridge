/* The Stage's state and geometry. See stage_model.h. No SDL. */
#include "stage_model.h"
#include "motion.h"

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

int stage_seat_players(const sc_song *song, stage_chair out[STAGE_MAX_CHAIRS])
{
    int n = 0;
    memset(out, 0, sizeof(stage_chair) * STAGE_MAX_CHAIRS);
    for (int i = 0; song && i < SC_MAX_SEATS; ++i) {
        const sc_seat *s = &song->seats[i];
        if (!s->enabled)
            continue;
        out[n].state = (uint8_t)(s->muted ? CHAIR_MUTED : CHAIR_PLAYING);
        out[n].seat = (uint8_t)i;
        out[n].kind = (uint8_t)stage_player_for_role(s->role);
        ++n;
    }
    return n <= 4 ? 4 : n <= 6 ? 6 : 8;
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
    for (int i = 0; i < l->chairs; ++i)
        l->chair_x[i] = w / 2 + ((2 * i - (l->chairs - 1)) * l->pitch) / 2;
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
    out->since = out->to_next = 0.0;
    if (!song)
        return;
    int n = song->chord_count > SC_MAX_CHORDS ? SC_MAX_CHORDS : (int)song->chord_count;
    int32_t start[SC_MAX_CHORDS], total = 0;
    for (int i = 0; i < n; ++i) {
        start[i] = total;
        total += (int32_t)song->chords[i].length_16ths * SC_TICKS_PER_16;
    }
    if (n <= 0 || total <= 0)
        return;
    for (int i = 0; i < n; ++i) {
        /* the longest push that leaves the chord before it at least a 16th */
        int32_t before = (int32_t)song->chords[(i + n - 1) % n].length_16ths * SC_TICKS_PER_16;
        int32_t push = sc_push_ticks(song->chords[i].push);
        while (push > before - SC_TICKS_PER_16)
            push = push > SC_TICKS_PER_16 ? push / 2 : 0;
        start[i] -= push;
    }
    if (tick < 0.0)
        tick = 0.0;
    tick -= (double)total * (double)(int64_t)(tick / (double)total);
    if (tick >= (double)total + start[0]) /* the first chord, pushed over the loop seam */
        tick -= (double)total;
    int cur = 0;
    for (int i = 0; i < n; ++i)
        if (tick >= (double)start[i])
            cur = i;
    out->chord = cur;
    out->next = (cur + 1) % n;
    out->since = tick - (double)start[cur];
    out->to_next = (cur + 1 < n ? (double)start[cur + 1] : (double)(total + start[0])) - tick;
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
        m->t_seat[i] = LONG_AGO;
    for (int i = 0; i < 12; ++i)
        m->t_pc[i] = LONG_AGO;
    for (int i = 0; i < STAGE_COPIES; ++i)
        m->copy[i].t = LONG_AGO;
    m->t_bass = m->t_beat = m->t_bar = m->t_change = LONG_AGO;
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

double stage_burst(double t)
{
    if (t < 0.0 || t >= STAGE_COPY_MS)
        return 0.0;
    double u = t / STAGE_COPY_MS;
    return 24.0 * 4.0 * u * (1.0 - u);
}
