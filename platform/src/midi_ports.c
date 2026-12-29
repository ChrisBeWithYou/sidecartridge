#include "midi_ports.h"

#include <string.h>

static int add(midi_port_change *out, int n, int todo, int slot, const midi_port *p, int gone)
{
    out[n].todo = (uint8_t)todo;
    out[n].slot = (uint8_t)slot;
    out[n].again = p->state == PORT_REFUSED;
    out[n].gone = (uint8_t)gone;
    out[n].keyboard = p->keyboard;
    return n + 1;
}

int midi_ports_look(midi_ports *p, const midi_found *found, int count, midi_port_change out[2 * MIDI_PORTS_MAX])
{
    int n = 0, where[MIDI_PORTS_MAX];
    if (count > MIDI_PORTS_MAX)
        count = MIDI_PORTS_MAX;
    for (int i = 0; i < MIDI_PORTS_MAX; ++i)
        p->port[i].seen = 0;
    for (int f = 0; f < count; ++f) {
        where[f] = -1;
        for (int i = 0; i < MIDI_PORTS_MAX && where[f] < 0; ++i)
            if (p->port[i].state != PORT_FREE && !strcmp(p->port[i].is.key, found[f].key))
                where[f] = i;
        if (where[f] >= 0)
            p->port[where[f]].seen = 1;
    }
    for (int i = 0; i < MIDI_PORTS_MAX; ++i) {
        midi_port *x = &p->port[i];
        if (x->state == PORT_FREE || x->seen)
            continue;
        if (x->state == PORT_OPEN)
            n = add(out, n, PORT_TO_CLOSE, i, x, 1);
        x->state = PORT_FREE;
        x->keyboard = 0;
    }
    for (int f = 0; f < count; ++f) {
        int i = where[f];
        for (int k = 0; k < MIDI_PORTS_MAX && i < 0; ++k)
            if (p->port[k].state == PORT_FREE)
                i = k;
        if (i < 0)
            break; /* not reached: there are as many places as can be found at once */
        midi_port *x = &p->port[i];
        const int leave = found[f].audio && !p->audio_too;
        x->is = found[f]; /* its numbers can change while it stays the same port */
        if (leave && x->state != PORT_IGNORED) {
            if (x->state == PORT_OPEN) /* its sound output came after its keys */
                n = add(out, n, PORT_TO_CLOSE, i, x, 0);
            x->state = PORT_IGNORED;
            x->keyboard = 0;
            n = add(out, n, PORT_LEFT_ALONE, i, x, 0);
        } else if (!leave && x->state != PORT_OPEN) {
            n = add(out, n, PORT_TO_OPEN, i, x, 0);
            if (x->state != PORT_REFUSED)
                x->state = PORT_IGNORED; /* until it is said how it went */
        }
    }
    return n;
}

void midi_ports_opened(midi_ports *p, int slot)
{
    p->port[slot].state = PORT_OPEN;
    if (!++p->last_id)
        ++p->last_id; /* 0 means every keyboard */
    p->port[slot].keyboard = p->last_id;
}

void midi_ports_refused(midi_ports *p, int slot)
{
    p->port[slot].state = PORT_REFUSED;
}

int midi_ports_any_refused(const midi_ports *p)
{
    for (int i = 0; i < MIDI_PORTS_MAX; ++i)
        if (p->port[i].state == PORT_REFUSED)
            return 1;
    return 0;
}
