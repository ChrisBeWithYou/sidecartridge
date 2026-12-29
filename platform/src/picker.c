/* The band picker's state. See picker.h. No SDL. */
#include "picker.h"
#include "font.h"
#include "chip_order.h"
#include "motion.h"
#include "stage_model.h"

#include <stdio.h>
#include <string.h>

void label_slide_reset(label_slide *s, int at)
{
    s->from = s->to = at;
    s->dir = 1;
    s->t0 = -1e9;
    s->len = T_L;
}

void label_slide_go(label_slide *s, int to, int dir, double now)
{
    int moving = now - s->t0 < s->len;
    s->from = s->to;
    s->to = to;
    s->dir = dir < 0 ? -1 : 1;
    s->t0 = now;
    s->len = moving ? T_S : T_L;
}

int label_slide_at(const label_slide *s, double now, double span, double *old_dx, double *new_dx)
{
    double u = motion_progress(now, s->t0, s->len);
    if (u >= 1.0) {
        *old_dx = *new_dx = 0.0;
        return 0;
    }
    u = ease_out(u);
    *old_dx = -(double)s->dir * span * u;
    *new_dx = (double)s->dir * span * (1.0 - u);
    return 1;
}

slide_room slide_room_make(int from, int next)
{
    const slide_room r = { from, next - SLIDE_GAP };
    return r;
}

int slide_shown(slide_room r, int x, int wide, int dx, int *x0, int *x1)
{
    *x0 = x + dx < r.from ? r.from : x + dx;
    *x1 = x + dx + wide > r.to ? r.to : x + dx + wide;
    return *x1 > *x0;
}

slide_room player_who_room(int w)
{
    return slide_room_make(PLAYER_VALUE_X - SLIDE_GAP, w - PLAYER_NEXT_W);
}

slide_room player_sound_room(int w, int sounds)
{
    return slide_room_make(PLAYER_VALUE_X - SLIDE_GAP, w - 10 - 8 * sounds);
}

void place_text(int at, int count, char *out, size_t cap)
{
    if (at < 0)
        out[0] = '\0';
    else
        snprintf(out, cap, "%d OF %d", at + 1, count);
}

void picker_init(picker *p)
{
    memset(p, 0, sizeof *p);
    p->row = p->from = ROW_CHIP;
    p->t_open = p->t_row = p->t_nudge = -1e9;
    label_slide_reset(&p->cart, 0);
    label_slide_reset(&p->crate, 0);
    label_slide_reset(&p->chords, 0);
    label_slide_reset(&p->who, 0);
    label_slide_reset(&p->sound, 0);
    label_slide_reset(&p->amount, 0);
    p->t_amount = p->t_end = -1e9;
}

void picker_toggle(picker *p, double now)
{
    p->open = !p->open;
    p->t_open = now;
    p->from = p->row;
    p->t_row = p->t_nudge = -1e9;
}

void picker_move_row(picker *p, int dir, double now)
{
    p->from = p->row;
    p->row = (p->row + (dir < 0 ? ROW_COUNT - 1 : 1)) % ROW_COUNT;
    p->t_row = now;
    p->t_nudge = -1e9;
}

static void ask(picker_request *out, int type, int dir, int seat)
{
    memset(out, 0, sizeof *out);
    out->type = (uint8_t)type;
    out->dir = (int8_t)(dir < 0 ? -1 : 1);
    out->seat = (uint8_t)seat;
}

int picker_change(picker *p, int dir, double now, picker_request *out)
{
    static const uint8_t type[ROW_COUNT] = { REQ_NONE, REQ_ENGINE, REQ_STYLE, REQ_CHORDS, REQ_NONE, REQ_NONE };
    dir = dir < 0 ? -1 : 1;
    p->nudge = dir;
    p->t_nudge = now;
    if (p->row == ROW_SONG) {
        p->act = (p->act + SONG_ACTS + dir) % SONG_ACTS;
        return 0;
    }
    if (p->row == ROW_PLAYERS) {
        p->chair = (p->chair + SC_MAX_SEATS + dir) % SC_MAX_SEATS;
        label_slide_reset(&p->who, 0);
        label_slide_reset(&p->sound, 0);
        return 0;
    }
    if (p->row == ROW_EFFECTS) {
        p->fx = (p->fx + FX_STOPS + dir) % FX_STOPS;
        label_slide_reset(&p->amount, 0);
        p->t_amount = p->t_end = -1e9;
        return 0;
    }
    if (p->row == ROW_CHORDS) {
        label_slide_go(&p->chords, 0, dir, now);
        p->chords.len = T_S;
    }
    ask(out, type[p->row], dir, 0);
    return 1;
}

int picker_jump(picker *p, int dir, double now, picker_request *out)
{
    if (p->row != ROW_STYLE)
        return 0;
    ask(out, REQ_STYLE_FAMILY, dir, 0);
    p->nudge = out->dir;
    p->t_nudge = now;
    return 1;
}

int picker_busy(picker *p, int dir, picker_request *out)
{
    if (p->row != ROW_STYLE)
        return 0;
    ask(out, REQ_DENSITY, dir, 0);
    return 1;
}

int picker_feel(const picker *p, picker_request *out)
{
    if (p->row != ROW_STYLE)
        return 0;
    ask(out, REQ_FEEL, 1, 0);
    return 1;
}

int picker_sit(picker *p, int dir, double now, picker_request *out)
{
    if (p->row != ROW_PLAYERS)
        return 0;
    ask(out, REQ_PLAYER, dir, stage_chair_seat(p->chair));
    label_slide_go(&p->who, 0, dir, now);
    p->who.len = T_S; /* every move of the wheel is short */
    label_slide_reset(&p->sound, 0);
    return 1;
}

int picker_sound(picker *p, int type, double now, picker_request *out)
{
    const int dir = type == REQ_STYLE_SOUND || type == REQ_FAMILY_PREV ? -1 : 1;
    if (p->row != ROW_PLAYERS)
        return 0;
    ask(out, type, dir, stage_chair_seat(p->chair));
    label_slide_go(&p->sound, 0, dir, now);
    p->sound.len = T_S;
    return 1;
}

int picker_effect(picker *p, int dir, double now, picker_request *out)
{
    if (p->row != ROW_EFFECTS)
        return 0;
    ask(out, REQ_FX, dir, p->fx);
    out->dir = (int8_t)(dir > 0 ? 1 : dir < 0 ? -1 : 0); /* here none is an answer too */
    label_slide_go(&p->amount, 0, dir, now);
    p->amount.len = T_S;
    p->t_amount = now;
    p->fx_dir = out->dir;
    p->t_end = -1e9;
    return 1;
}

void picker_effect_refused(picker *p)
{
    p->t_end = p->t_amount;
    p->t_amount = -1e9;
    label_slide_reset(&p->amount, 0);
}

/* ---- The song --------------------------------------------------------------------- */

const char *song_act_name(int act)
{
    static const char *const name[SONG_ACTS] = { "OPEN", "SAVE", "COPY", "NEW", "NAME", "TITLE" };
    return name[act < 0 || act >= SONG_ACTS ? 0 : act];
}

const char *song_act_about(int act)
{
    static const char *const about[SONG_ACTS] = {
        "another song you have saved", "into this song's file, now", "go on in a copy, keep this one",
        "a blank song, to write chords in", "give this song another name",
        "stop here, back to the start screen"
    };
    return about[act < 0 || act >= SONG_ACTS ? 0 : act];
}

void song_act_place(int act, int w, int *x, int *wide)
{
    int words = 0, before = 0;
    for (int i = 0; i < SONG_ACTS; ++i) {
        const int n = font_measure(FONT_UI_M, song_act_name(i));
        words += n;
        before += i < act ? n : 0;
    }
    const int air = (w - words) / SONG_ACTS;
    *x = (w - words - air * SONG_ACTS) / 2 + before + act * air;
    *wide = font_measure(FONT_UI_M, song_act_name(act)) + air;
}

/* ---- Layout --------------------------------------------------------------------- */

#define EDGE    16  /* to the sides of the screen */
#define TOP     8
#define GAP     4
#define BAR     24  /* the hint bar and a gap */
#define TALL    720 /* from here on the players stand below the rows */
#define ROOM    140 /* for them, numbers and hint bar included */
#define STRIP   36  /* a line of the large face and no more: six rows, and the tall one needs 248 */

int picker_shows_players(int h)
{
    return h >= TALL;
}

void picker_layout(const picker *p, int w, int h, double now, int still, picker_box out[ROW_COUNT])
{
    int bottom = h - (picker_shows_players(h) ? ROOM : BAR);
    int strip = picker_shows_players(h) ? STRIP + 8 : STRIP;
    int spare = bottom - TOP - (ROW_COUNT - 1) * GAP - ROW_COUNT * strip; /* the tall row's */
    double u = still ? 1.0 : ease_out(motion_progress(now, p->t_row, T_M));
    int grown = p->row == p->from ? spare : (int)((double)spare * u);
    int y = TOP;
    for (int i = 0; i < ROW_COUNT; ++i) {
        out[i].x = EDGE;
        out[i].w = w - 2 * EDGE;
        out[i].y = y;
        out[i].h = strip + (i == p->row ? grown : i == p->from ? spare - grown : 0);
        y += out[i].h + GAP;
    }
}

/* ---- Seats, roles and mutes ------------------------------------------------------ */

/* By seat: chords, bass, arp, lead, section, spare, spare, drums (sc_song_demo). */
static const uint8_t mute_button[SC_MAX_SEATS] = {
    BTN_UP, BTN_DOWN, BTN_WEST, BTN_SOUTH, BTN_RIGHT, BTN_NORTH, BTN_EAST, BTN_LEFT
};

int picker_mute_button(int seat)
{
    return seat >= 0 && seat < SC_MAX_SEATS ? mute_button[seat] : -1;
}

int picker_mute_seat(int button)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (mute_button[i] == button)
            return i;
    return -1;
}

void mutes_send(uint32_t *left, uint32_t want, int (*send)(void *to, int seat, int on), void *to)
{
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (((*left >> i) & 1u) && send(to, i, (int)((want >> i) & 1u)))
            *left &= ~(1u << i);
}

int picker_home_role(int seat)
{
    static const uint8_t home[SC_MAX_SEATS] = {
        SC_SEAT_CHORDS, SC_SEAT_BASS, SC_SEAT_ARP, SC_SEAT_LEAD,
        SC_SEAT_SECTION, SC_SEAT_SECTION, SC_SEAT_LEAD, SC_SEAT_DRUMS
    };
    return seat >= 0 && seat < SC_MAX_SEATS ? home[seat] : SC_SEAT_CHORDS;
}

int picker_next_role(int now, int suggested, int dir)
{
    int8_t list[SC_SEAT_ROLE_COUNT + 1];
    int n = 0, at = 0;
    list[n++] = -1;
    if (suggested >= 0 && suggested < SC_SEAT_ROLE_COUNT)
        list[n++] = (int8_t)suggested;
    for (int r = 0; r < SC_SEAT_ROLE_COUNT; ++r)
        if (r != suggested)
            list[n++] = (int8_t)r;
    for (int i = 0; i < n; ++i)
        if (list[i] == now)
            at = i;
    return list[(at + (dir < 0 ? n - 1 : 1)) % n];
}

/* ---- Sounds ---------------------------------------------------------------------- */

/* Gives a seat the sound its role has in a feel of a style. The core does that for a whole song, so the
 * seat borrows one. */
static void style_sound(sc_seat *seat, int style, int feel)
{
    static sc_song s; /* large; one thread asks */
    s.seats[0] = *seat;
    s.feel = (uint8_t)feel;
    if (sc_song_apply_style_sounds(&s, style))
        *seat = s.seats[0];
}

/* Puts the sounds of one family on the shelf, `first` before the others when it is one of them. */
static void add_family(shelf *s, int engine, int family, int first)
{
    const int from = s->count;
    if (first >= 0)
        s->voice[s->count++] = (uint8_t)first;
    for (int id = 0; id < 256; ++id) /* unknown ones have no family */
        if (id != first && sc_voice_family_of((uint8_t)id) == family && sc_voice_name((uint8_t)engine, (uint8_t)id))
            s->voice[s->count++] = (uint8_t)id;
    if (s->count > from) {
        s->family[s->families] = (int8_t)family;
        s->start[s->families++] = (uint8_t)from;
        s->start[s->families] = (uint8_t)s->count;
    }
}

void shelf_make(shelf *s, int engine, int role, int style, int feel)
{
    sc_seat seat;
    memset(s, 0, sizeof *s);
    sc_seat_default(&seat, (uint8_t)role);
    seat.patch.engine = (uint8_t)engine;
    style_sound(&seat, style, feel);
    const int first = sc_seat_voice(&seat), own = sc_voice_family_of((uint8_t)first);
    if (role == SC_SEAT_DRUMS) {
        s->voice[s->count++] = (uint8_t)first;
        if (first != SC_SEAT_DRUMS)
            s->voice[s->count++] = SC_SEAT_DRUMS;
        for (int id = SC_VOICE_KIT; id < SC_VOICE_KIT + SC_KIT_COUNT; ++id)
            if (id != first && sc_voice_name((uint8_t)engine, (uint8_t)id)) /* not every chip plays samples */
                s->voice[s->count++] = (uint8_t)id;
        s->family[0] = SHELF_KITS;
        s->start[1] = (uint8_t)s->count;
        s->families = 1;
        return;
    }
    add_family(s, engine, own, first);
    for (int f = 0; f < SC_FAMILY_COUNT; ++f)
        if (f != own)
            add_family(s, engine, f, -1);
}

int shelf_find(const shelf *s, int voice)
{
    for (int i = 0; i < s->count; ++i)
        if (s->voice[i] == voice)
            return i;
    return 0;
}

int shelf_family(const shelf *s, int at)
{
    int f = 0;
    while (f + 1 < s->families && at >= s->start[f + 1])
        ++f;
    return f;
}

int shelf_next(const shelf *s, int at)
{
    const int f = shelf_family(s, at);
    return at + 1 < s->start[f + 1] ? at + 1 : s->start[f];
}

int shelf_step_family(const shelf *s, int at, int dir)
{
    return s->start[(shelf_family(s, at) + (dir < 0 ? s->families - 1 : 1)) % s->families];
}

const char *shelf_family_name(int family)
{
    static const char *const name[SC_FAMILY_COUNT] = {
        [SC_FAMILY_KEYS] = "KEYS", [SC_FAMILY_MALLET] = "MALLETS", [SC_FAMILY_PLUCK] = "PLUCKED",
        [SC_FAMILY_STRINGS] = "STRINGS", [SC_FAMILY_WIND] = "WINDS", [SC_FAMILY_BASS] = "BASSES",
        [SC_FAMILY_LEAD] = "LEADS"
    };
    return family >= 0 && family < SC_FAMILY_COUNT ? name[family] : "KITS";
}

static int holds(const sound_pick *p, const sc_seat *seat, int style)
{
    return p->role == seat->role && p->style == style;
}

/* The next chip, with the instrument the player has; back on the band's, only a sound picked by
 * hand is left. */
static void change_chip(sound_pick *p, const sc_seat *seat, int engine, int style, int feel)
{
    const int next = chip_step(seat->patch.engine, 1);
    if (!holds(p, seat, style)) {
        p->role = seat->role;
        p->style = (int8_t)style;
        p->voice = PICK_NONE;
    }
    p->chip = (uint8_t)(next == engine ? PICK_NONE : next);
    if (p->chip == PICK_NONE && p->voice != PICK_NONE) { /* on the way it may have become the style's */
        const sound_pick none = { PICK_NONE, 0, PICK_NONE, PICK_NONE };
        sc_seat own, now = *seat;
        sc_seat_default(&own, seat->role); /* without a style nothing would take the pick off a copy */
        sound_pick_apply(&none, &own, engine, style, feel);
        sound_pick_apply(p, &now, engine, style, feel);
        if (sc_seat_voice(&own) == sc_seat_voice(&now))
            p->voice = PICK_NONE;
    }
    if (p->chip == PICK_NONE && p->voice == PICK_NONE)
        p->role = PICK_NONE;
}

int sound_pick_change(sound_pick *p, const sc_seat *seat, int engine, int style, int feel, int type)
{
    shelf s;
    const int picked = holds(p, seat, style), stray = seat->patch.engine != engine;
    if (type == REQ_STYLE_SOUND) {
        p->role = PICK_NONE;
        return picked;
    }
    if (type == REQ_CHIP) {
        change_chip(p, seat, engine, style, feel);
        return 1;
    }
    shelf_make(&s, seat->patch.engine, seat->role, style, feel);
    const int now = shelf_find(&s, sc_seat_voice(seat));
    const int at = type == REQ_SOUND ? shelf_next(&s, now) : shelf_step_family(&s, now, type == REQ_FAMILY_PREV ? -1 : 1);
    const int voice = s.voice[at];
    if (type != REQ_SOUND && s.families < 2)
        return 0;
    if (at == 0 && !stray) { /* the style's own: from here on it follows the style again */
        p->role = PICK_NONE;
        return picked;
    }
    p->role = seat->role;
    p->style = (int8_t)style;
    /* a role's voice is stored one up, and the plain kit is a drummer's 0 */
    p->voice = (uint8_t)(voice == SC_SEAT_DRUMS ? 0 : voice < SC_SEAT_DRUMS ? voice + 1 : voice);
    p->chip = stray ? seat->patch.engine : (uint8_t)PICK_NONE;
    return 1;
}

void sound_pick_apply(const sound_pick *p, sc_seat *seat, int engine, int style, int feel)
{
    seat->patch.engine = (uint8_t)engine;
    style_sound(seat, style, feel);
    if (!holds(p, seat, style))
        return;
    const float shape = seat->patch.macros[SC_MACRO_SHAPE];
    const uint8_t voice = p->voice != PICK_NONE ? p->voice : seat->patch.voice;
    if (p->chip != PICK_NONE)
        seat->patch.engine = p->chip;
    /* an instrument is set up again where it lands, which may be on its stand-in; a role's own
     * voice is the same thing on every chip */
    if (p->voice != PICK_NONE || voice >= SC_VOICE_BANK)
        (void)sc_seat_set_voice(seat, voice);
    if (style >= 0 && seat->role == SC_SEAT_CHORDS)
        seat->patch.macros[SC_MACRO_SHAPE] = shape; /* it belongs to the style's pattern */
}

void sound_picks_join(sound_pick *p, int count)
{
    for (int i = 0; i < count; ++i) {
        p[i].chip = PICK_NONE;
        if (p[i].voice == PICK_NONE) /* nothing else was picked */
            p[i].role = PICK_NONE;
    }
}

/* ---- Effects ---------------------------------------------------------------------- */

int fx_step_of(int amount)
{
    const int step = (FX_STEPS * amount + 50) / 100;
    return amount <= 0 ? 0 : step < 1 ? 1 : step > FX_STEPS ? FX_STEPS : step;
}

int fx_amount_of(int step)
{
    return step <= 0 ? 0 : step >= FX_STEPS ? 100 : (100 * step + FX_STEPS / 2) / FX_STEPS;
}

const char *fx_word(int step)
{
    static const char *const word[FX_STEPS + 1] = { "OFF", "HINT", "LIGHT", "HALF", "RICH", "HEAVY", "MAX" };
    return word[step < 0 ? 0 : step > FX_STEPS ? FX_STEPS : step];
}

int fx_home(const sc_song *song, int which)
{
    return which == FX_SPACE ? sc_song_space_home(song) : which == FX_TONE ? sc_song_tone_home(song) : sc_song_pump_home(song);
}

int fx_value(const sc_song *song, int which)
{
    return which == FX_SPACE ? song->space : which == FX_TONE ? song->tone : song->pump;
}

int fx_now(const sc_song *song, int which)
{
    const int home = fx_home(song, which), by = fx_value(song, which);
    return by < 0 ? (home * (100 + by) + 50) / 100 : home + ((100 - home) * by + 50) / 100;
}

int fx_change(uint8_t pick[FX_COUNT], int which, int dir, int home)
{
    const uint8_t was = pick[which];
    if (dir == 0) {
        pick[which] = FX_FOLLOW;
        return was != FX_FOLLOW;
    }
    const int now = was == FX_FOLLOW ? fx_step_of(home) : was, next = now + (dir < 0 ? -1 : 1);
    if (next < 0 || next > FX_STEPS)
        return 0;
    pick[which] = (uint8_t)next;
    return 1;
}

int hard_who(const sc_song *song, int melody)
{
    int all = melody != FX_NO_MELODY, old = all && sc_engine_has_hardware((uint8_t)melody);
    for (int i = 0; i < SC_MAX_SEATS; ++i)
        if (song->seats[i].enabled) {
            ++all;
            old += sc_engine_has_hardware(song->seats[i].patch.engine);
        }
    return !old ? HARD_NONE : old < all ? HARD_SOME : HARD_ALL;
}

int hard_all(const sc_song *song, int melody)
{
    return song->hardware && hard_who(song, melody) == HARD_ALL;
}

int hard_change(int *hardware, int who, int dir)
{
    const int next = dir > 0;
    if (dir == 0 || who == HARD_NONE || (*hardware != 0) == next)
        return 0;
    *hardware = next;
    return 1;
}

int fx_heard(const sc_song *song, int melody, int which)
{
    if (which == FX_HARD)
        return hard_who(song, melody) != HARD_NONE;
    return which != FX_TONE || !hard_all(song, melody);
}

const char *fx_name(int which)
{
    static const char *const name[FX_STOPS] = { "SPACE", "TONE", "PUMP", FX_HARD_NAME };
    return which >= 0 && which < FX_STOPS ? name[which] : "";
}

/* Where the dips of PUMP are (sc_shape.c): on the kicks the drummer's part has, whether he is in the band or
 * not; on every beat when the style wants that or there is no such part. */
static int pump_on_beats(const sc_song *song)
{
    int seat = sc_song_find_seat(song, SC_SEAT_DRUMS);
    for (int i = 0; seat < 0 && i < SC_MAX_SEATS; ++i)
        if (song->seats[i].role == SC_SEAT_DRUMS)
            seat = i;
    return song->pump_four || seat < 0 || !song->seats[seat].feel.pattern;
}

const char *fx_about(const sc_song *song, int melody, int which)
{
    const int who = hard_who(song, melody), mode = song->hardware ? who : HARD_NONE;
    if (which == FX_SPACE)
        return mode == HARD_ALL ? "one echo, no room" : mode == HARD_SOME ? "echo, and a room for some" : "echo and a room";
    if (which == FX_TONE)
        return mode == HARD_ALL ? "not heard with " FX_HARD_NAME " on"
                                : mode == HARD_SOME ? "filter and drive for some" : "filter and drive";
    if (which == FX_PUMP)
        return pump_on_beats(song) ? "dips on every beat, drums in or out" : "dips with the kick, drums in or out";
    if (who == HARD_NONE)
        return song->hardware ? "ON again with an old chip" : "OFF with an old chip too";
    return who == HARD_SOME ? "for those on an old chip" : "as the old chips sounded";
}

const char *fx_state(const sc_song *song, int melody, int which, int set, int style)
{
    if (which == FX_HARD)
        return hard_who(song, melody) == HARD_NONE ? "nobody here plays an old chip"
                                           : song->hardware ? "no room or filter, wide left and right" : "room and filter, the style's places";
    if (!fx_heard(song, melody, which))
        return "waits until " FX_HARD_NAME " is off";
    return set ? "stays as you set it" : style < 0 ? "nobody has set it" : "goes along with the style";
}

int fx_waits(const sc_song *want, int melody, const sc_song *heard, int melody_heard, int which)
{
    if (which == FX_HARD ? !want->hardware != !heard->hardware : fx_now(want, which) != fx_now(heard, which))
        return which != FX_HARD || fx_heard(want, melody, which) || fx_heard(heard, melody_heard, which);
    return strcmp(fx_about(want, melody, which), fx_about(heard, melody_heard, which)) != 0;
}

void fx_apply(const uint8_t pick[FX_COUNT], sc_song *song)
{
    if (pick[FX_SPACE] != FX_FOLLOW)
        sc_song_set_space(song, (uint8_t)fx_amount_of(pick[FX_SPACE]));
    if (pick[FX_TONE] != FX_FOLLOW)
        sc_song_set_tone(song, (uint8_t)fx_amount_of(pick[FX_TONE]));
    if (pick[FX_PUMP] != FX_FOLLOW)
        sc_song_set_pump(song, (uint8_t)fx_amount_of(pick[FX_PUMP]));
}

int picker_fill_more(int *asked, double held_ms, double since_bar_ms, double to_bar_ms)
{
    const int near = to_bar_ms <= FILL_EARLY_MS;
    /* later than its first 16th, the engine would take the bar after this one */
    const int late = since_bar_ms <= 0.05 * (since_bar_ms + to_bar_ms) && held_ms > since_bar_ms;
    if (held_ms < FILL_HOLD_MS)
        return 0;
    if (!near && !late) {
        *asked = 0;
        return 0;
    }
    if (*asked)
        return 0;
    *asked = 1;
    return 1;
}

int picker_post_window(double ms_to_bar)
{
    return ms_to_bar <= PICKER_POST_EARLY_MS && ms_to_bar >= PICKER_POST_LATE_MS;
}
