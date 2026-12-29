/* The order of the styles; see style_order.h. */
#include "style_order.h"

#include "sc/sc.h"

#include <stdio.h>
#include <string.h>

/* The first of a family is where a jump lands, so it is the one the family is known by. The last of one
 * and the first of the next are chosen to go together as well. */
static const struct { const char *id; uint8_t family; } table[] = {
    { "soul", STYLES_SOUL }, /* the first of all: the ready band where no loop was drawn */
    { "gospel", STYLES_SOUL },
    { "funk", STYLES_SOUL },
    { "city-pop", STYLES_SOUL },
    { "pop", STYLES_SOUL },

    { "hiphop", STYLES_HIPHOP },
    { "trap", STYLES_HIPHOP },
    { "rnb", STYLES_HIPHOP },

    { "disco", STYLES_DANCE },
    { "boogie", STYLES_DANCE },
    { "house", STYLES_DANCE },
    { "uk_garage", STYLES_DANCE },
    { "jungle", STYLES_DANCE },
    { "electro", STYLES_DANCE },
    { "techno", STYLES_DANCE },
    { "trance", STYLES_DANCE },

    { "synthwave", STYLES_SCREEN },
    { "chiptune", STYLES_SCREEN },
    { "film_score", STYLES_SCREEN },
    { "classical", STYLES_SCREEN },
    { "ambient", STYLES_SCREEN },

    { "rock", STYLES_ROCK },
    { "prog", STYLES_ROCK },
    { "metal", STYLES_ROCK },
    { "djent", STYLES_ROCK },
    { "shoegaze", STYLES_ROCK },
    { "emo", STYLES_ROCK },
    { "surf", STYLES_ROCK },
    { "punk", STYLES_ROCK },

    { "blues", STYLES_ROOTS },
    { "folk", STYLES_ROOTS },
    { "bluegrass", STYLES_ROOTS },
    { "country", STYLES_ROOTS },
    { "western_swing", STYLES_ROOTS },

    { "jazz", STYLES_JAZZ },
    { "manouche_jazz", STYLES_JAZZ },
    { "ragtime", STYLES_JAZZ },
    { "new_orleans", STYLES_JAZZ },

    { "latin", STYLES_LATIN },
    { "salsa", STYLES_LATIN },
    { "tango", STYLES_LATIN },
    { "flamenco", STYLES_LATIN },
    { "norteno", STYLES_LATIN },
    { "cumbia", STYLES_LATIN },
    { "reggaeton", STYLES_LATIN },

    { "afrobeat", STYLES_AFRO },
    { "afropop", STYLES_AFRO },
    { "amapiano", STYLES_AFRO },
    { "reggae", STYLES_AFRO },
};
#define LINES ((int)(sizeof table / sizeof table[0]))

const char *style_order_line(int i)
{
    return i >= 0 && i < LINES ? table[i].id : NULL;
}

static void put(style_order *o, int style, int family)
{
    o->style[o->count] = style;
    o->family[o->count++] = (uint8_t)family;
}

void style_order_make(style_order *o, int count, const char *(*id_of)(int style))
{
    uint8_t placed[STYLE_ORDER_MAX] = { 0 };
    if (count > STYLE_ORDER_MAX)
        count = STYLE_ORDER_MAX;
    memset(o, 0, sizeof *o);
    for (int i = 0; i < LINES; ++i)
        for (int s = 0; s < count; ++s)
            if (!placed[s] && !strcmp(table[i].id, id_of(s))) {
                put(o, s, table[i].family);
                placed[s] = 1;
                break;
            }
    for (int s = 0; s < count; ++s)
        if (!placed[s])
            put(o, s, STYLES_MORE);
}

int style_order_place(const style_order *o, int style)
{
    for (int i = 0; i < o->count; ++i)
        if (o->style[i] == style)
            return i;
    return -1;
}

/* Where the family of the style at `at` begins. */
static int family_start(const style_order *o, int at)
{
    while (at > 0 && o->family[at - 1] == o->family[at])
        --at;
    return at;
}

int style_order_jump(const style_order *o, int style, int dir)
{
    int at = style_order_place(o, style);
    if (!o->count)
        return -1;
    if (dir < 0) {
        at = at < 0 ? 0 : family_start(o, at); /* the one before it is the last of its family */
        return o->style[family_start(o, at > 0 ? at - 1 : o->count - 1)];
    }
    if (at < 0)
        return o->style[0];
    const int family = o->family[at];
    while (at < o->count && o->family[at] == family)
        ++at;
    return o->style[at < o->count ? at : 0];
}

/* ---- The core's -------------------------------------------------------------------- */

static const style_order *all(void)
{
    static style_order o;
    if (!o.count)
        style_order_make(&o, sc_style_count(), sc_style_id);
    return &o;
}

int style_at(int place)
{
    const style_order *o = all();
    return o->style[(place % o->count + o->count) % o->count];
}

int style_place(int style)
{
    return style_order_place(all(), style);
}

int style_step(int style, int dir)
{
    const int at = style_place(style);
    return dir < 0 ? style_at(at < 0 ? -1 : at - 1) : style_at(at + 1);
}

int style_jump(int style, int dir)
{
    return style_order_jump(all(), style, dir);
}

const char *style_family_name(int family)
{
    static const char *const name[STYLES_FAMILIES] = {
        "SOUL", "HIP-HOP", "DANCE", "SCREEN", "ROCK", "ROOTS", "JAZZ", "LATIN", "AFRO", "MORE"
    };
    return family >= 0 && family < STYLES_FAMILIES ? name[family] : "";
}

void style_family_text(int style, char *out, size_t cap)
{
    const style_order *o = all();
    const int at = style_place(style);
    int first, end = at;
    out[0] = '\0';
    if (at < 0)
        return;
    first = family_start(o, at);
    while (end < o->count && o->family[end] == o->family[at])
        ++end;
    snprintf(out, cap, "%s %d OF %d", style_family_name(o->family[at]), at - first + 1, end - first);
}
