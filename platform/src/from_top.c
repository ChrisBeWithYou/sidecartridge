/* Which songs start from their first chord. See from_top.h. No SDL. */
#include "from_top.h"

#include <string.h>

void from_top_new(from_top *t) { t->on = 1; }

void from_top_back(from_top *t, const chord_edit *e, int whole, int writing)
{
    const chord_song *a = &t->last, *b = &e->now;
    if (t->posted && a->count == b->count && a->key_root == b->key_root && a->key_mode == b->key_mode &&
        !memcmp(a->chord, b->chord, sizeof a->chord))
        t->on = 0;
    else if (whole && !writing)
        t->on = 1;
}

void from_top_posted(from_top *t, const chord_edit *e)
{
    t->on = 0;
    t->posted = 1;
    t->last = e->now;
}
