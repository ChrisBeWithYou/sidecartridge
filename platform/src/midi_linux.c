/* MIDI keyboards on Linux: the kernel's ALSA sequencer, with plain system calls and no library.
 *
 * Not /dev/snd/midiC*D*: such a device can be open only once, and the firmware's sound server may have
 * it. Through the sequencer everybody hears the same keyboard. The kernel also cuts the bytes into
 * messages, and it reports ports that come and go. */
#define _GNU_SOURCE /* O_CLOEXEC, pipe2 */
#include "midi_in.h"

#include "app.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sound/asequencer.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#define SEQ "/dev/snd/seq"
#define LOOK_AGAIN_US 500000u  /* after a change: the rest of the device may follow */
#define RETRY_US      5000000u

static struct {
    int fd, client, port;
    struct snd_seq_addr from[MIDI_PORTS_MAX]; /* whom each slot hears; client 0 = nobody */
} g = { -1, 0, 0, { { 0, 0 } } };
static int g_wake[2] = { -1, -1 };
static SDL_atomic_t g_ready; /* the pipe is there */

int midi_sys_present(void) { return 1; }

void midi_sys_wake(void)
{
    if (SDL_AtomicGet(&g_ready) && write(g_wake[1], "q", 1) < 0) {
        /* full: it is awake already */
    }
}

static int connect_from(const struct snd_seq_addr *from, unsigned long how)
{
    struct snd_seq_port_subscribe s;
    memset(&s, 0, sizeof s);
    s.sender = *from;
    s.dest.client = (unsigned char)g.client;
    s.dest.port = (unsigned char)g.port;
    return ioctl(g.fd, how, &s);
}

const char *midi_sys_open(int slot, const midi_found *f)
{
    struct snd_seq_addr from;
    from.client = (unsigned char)f->a;
    from.port = (unsigned char)f->b;
    if (connect_from(&from, SNDRV_SEQ_IOCTL_SUBSCRIBE_PORT) != 0)
        return errno == EBUSY ? "in use by another program" : strerror(errno);
    g.from[slot] = from;
    return NULL;
}

void midi_sys_close(int slot)
{
    if (g.from[slot].client)
        connect_from(&g.from[slot], SNDRV_SEQ_IOCTL_UNSUBSCRIBE_PORT); /* fails when it is gone: fine */
    memset(&g.from[slot], 0, sizeof g.from[slot]);
}

static void only(struct snd_seq_client_info *c, int type)
{
    c->event_filter[type >> 3] = (unsigned char)(c->event_filter[type >> 3] | 1u << (type & 7));
}

/* Returns NULL, or why the sequencer cannot be used. */
static const char *seq_open(void)
{
    struct snd_seq_client_info c;
    struct snd_seq_port_info p;
    struct snd_seq_addr announce = { SNDRV_SEQ_CLIENT_SYSTEM, SNDRV_SEQ_PORT_SYSTEM_ANNOUNCE };
    g.fd = open(SEQ, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (g.fd < 0)
        return strerror(errno);
    if (ioctl(g.fd, SNDRV_SEQ_IOCTL_CLIENT_ID, &g.client) != 0)
        return strerror(errno);
    memset(&c, 0, sizeof c);
    c.client = g.client;
    if (ioctl(g.fd, SNDRV_SEQ_IOCTL_GET_CLIENT_INFO, &c) != 0)
        return strerror(errno);
    SDL_strlcpy(c.name, "sidecartridge", sizeof c.name);
    /* Clock and sensing would wake the thread for nothing. */
    c.filter |= SNDRV_SEQ_FILTER_USE_EVENT;
    only(&c, SNDRV_SEQ_EVENT_NOTEON);
    only(&c, SNDRV_SEQ_EVENT_NOTEOFF);
    only(&c, SNDRV_SEQ_EVENT_CONTROLLER);
    only(&c, SNDRV_SEQ_EVENT_CLIENT_START);
    only(&c, SNDRV_SEQ_EVENT_CLIENT_EXIT);
    only(&c, SNDRV_SEQ_EVENT_PORT_START);
    only(&c, SNDRV_SEQ_EVENT_PORT_EXIT);
    if (ioctl(g.fd, SNDRV_SEQ_IOCTL_SET_CLIENT_INFO, &c) != 0)
        return strerror(errno);
    memset(&p, 0, sizeof p);
    p.addr.client = (unsigned char)g.client;
    SDL_strlcpy(p.name, "keys", sizeof p.name);
    p.capability = SNDRV_SEQ_PORT_CAP_WRITE | SNDRV_SEQ_PORT_CAP_SUBS_WRITE;
    p.type = SNDRV_SEQ_PORT_TYPE_MIDI_GENERIC | SNDRV_SEQ_PORT_TYPE_APPLICATION;
    if (ioctl(g.fd, SNDRV_SEQ_IOCTL_CREATE_PORT, &p) != 0)
        return strerror(errno);
    g.port = p.addr.port;
    /* Before the first look, so that nothing falls between the two. */
    return connect_from(&announce, SNDRV_SEQ_IOCTL_SUBSCRIBE_PORT) != 0 ? strerror(errno) : NULL;
}

static int card_plays(int card)
{
    char path[64];
    for (int d = 0; d < 8 && card >= 0; ++d) {
        snprintf(path, sizeof path, "/proc/asound/card%d/pcm%dp", card, d);
        if (access(path, F_OK) == 0)
            return 1;
    }
    return 0;
}

static int look(midi_in *m)
{
    midi_found f[MIDI_PORTS_MAX];
    int n = 0;
    struct snd_seq_client_info c;
    memset(&c, 0, sizeof c);
    c.client = -1;
    while (ioctl(g.fd, SNDRV_SEQ_IOCTL_QUERY_NEXT_CLIENT, &c) == 0) {
        struct snd_seq_port_info p;
        const unsigned want = SNDRV_SEQ_PORT_CAP_READ | SNDRV_SEQ_PORT_CAP_SUBS_READ;
        memset(&p, 0, sizeof p);
        p.addr.client = (unsigned char)c.client;
        p.addr.port = 255; /* the one after it is the first */
        while (n < MIDI_PORTS_MAX && ioctl(g.fd, SNDRV_SEQ_IOCTL_QUERY_NEXT_PORT, &p) == 0) {
            /* Hardware only: the kernel's own loop-back port and other programs are not keyboards. */
            if ((p.capability & want) != want || !(p.type & SNDRV_SEQ_PORT_TYPE_HARDWARE))
                continue;
            memset(&f[n], 0, sizeof f[n]);
            snprintf(f[n].key, sizeof f[n].key, "%d:%d %.63s", c.client, p.addr.port, p.name);
            SDL_strlcpy(f[n].name, p.name, sizeof f[n].name);
            f[n].audio = card_plays(c.card);
            f[n].a = c.client;
            f[n].b = p.addr.port;
            ++n;
        }
    }
    return midi_in_found(m, f, n);
}

static int slot_of(const struct snd_seq_addr *from)
{
    for (int i = 0; i < MIDI_PORTS_MAX; ++i)
        if (g.from[i].client && g.from[i].client == from->client && g.from[i].port == from->port)
            return i;
    return -1;
}

/* A port that goes away is let go of at once: its number may be given out again before the next look. */
static void port_gone(midi_in *m, const struct snd_seq_addr *who)
{
    midi_found left[MIDI_PORTS_MAX];
    int n = 0;
    for (int i = 0; i < MIDI_PORTS_MAX; ++i) {
        const midi_port *p = &m->ports.port[i];
        if (p->state != PORT_FREE && (p->is.a != who->client || p->is.b != who->port))
            left[n++] = p->is;
    }
    midi_in_found(m, left, n);
}

/* Returns 1 when ports have changed, -1 when the sequencer cannot be read any more. */
static int seq_read(midi_in *m)
{
    struct snd_seq_event e[32];
    int changed = 0;
    for (;;) {
        const ssize_t got = read(g.fd, e, sizeof e);
        const uint64_t now = clock_us();
        if (got < 0 && errno == EINTR)
            continue;
        if (got < 0 && errno == ENOSPC) { /* some were lost */
            midi_event all;
            memset(&all, 0, sizeof all);
            all.t_us = now;
            all.kind = MIDI_LET_GO;
            midi_in_emit(m, &all);
            continue;
        }
        if (got <= 0)
            return got < 0 && errno != EAGAIN ? -1 : changed;
        for (size_t i = 0; i < (size_t)got / sizeof e[0]; ++i) {
            const int slot = slot_of(&e[i].source);
            switch (e[i].type) {
            case SNDRV_SEQ_EVENT_NOTEON:
            case SNDRV_SEQ_EVENT_NOTEOFF:
                if (slot >= 0)
                    midi_in_message(m, slot, now, (uint8_t)((e[i].type == SNDRV_SEQ_EVENT_NOTEON ? 0x90 : 0x80) |
                                                            (e[i].data.note.channel & 15)),
                                    e[i].data.note.note, e[i].data.note.velocity);
                break;
            case SNDRV_SEQ_EVENT_CONTROLLER:
                if (slot >= 0 && e[i].data.control.param < 128)
                    midi_in_message(m, slot, now, (uint8_t)(0xB0 | (e[i].data.control.channel & 15)),
                                    (uint8_t)e[i].data.control.param, (uint8_t)(e[i].data.control.value & 127));
                break;
            case SNDRV_SEQ_EVENT_PORT_EXIT:
                port_gone(m, &e[i].data.addr);
                changed = 1;
                break;
            case SNDRV_SEQ_EVENT_PORT_START:
            case SNDRV_SEQ_EVENT_CLIENT_START:
            case SNDRV_SEQ_EVENT_CLIENT_EXIT:
                changed = 1;
                break;
            default:
                break;
            }
        }
    }
}

static void seq_close(midi_in *m)
{
    midi_in_found(m, NULL, 0);
    if (g.fd >= 0)
        close(g.fd);
    g.fd = -1;
}

void midi_sys_run(midi_in *m)
{
    int said = 0;
    uint64_t next = 0; /* when to look, or to try again; 0 = nothing planned */
    if (pipe2(g_wake, O_CLOEXEC | O_NONBLOCK) != 0) {
        printf("midi: no pipe (%s), no keyboards\n", strerror(errno));
        return;
    }
    SDL_AtomicSet(&g_ready, 1);
    while (!midi_in_quitting(m)) {
        if (g.fd < 0) {
            const char *why = seq_open();
            if (why) {
                if (!said)
                    printf("midi: %s: %s, trying again every few seconds\n", SEQ, why);
                said = 1;
                if (g.fd >= 0)
                    close(g.fd);
                g.fd = -1;
                next = clock_us() + RETRY_US;
            } else {
                printf("midi: the sequencer is open, client %d\n", g.client);
                said = 0;
                next = look(m) ? clock_us() + RETRY_US : 0;
            }
        }
        const uint64_t now = clock_us();
        struct pollfd w[2] = { { g_wake[0], POLLIN, 0 }, { g.fd, POLLIN, 0 } }; /* a closed one is left out */
        poll(w, 2, !next ? -1 : next > now ? (int)((next - now) / 1000u) + 1 : 0);
        if (g.fd < 0)
            continue;
        if (w[1].revents) {
            const int r = seq_read(m);
            if (r < 0 || (w[1].revents & (POLLERR | POLLNVAL))) {
                printf("midi: the sequencer stopped, starting over\n");
                seq_close(m);
                continue;
            }
            if (r) {
                look(m);
                next = clock_us() + LOOK_AGAIN_US;
            }
        } else if (next && clock_us() >= next) {
            next = look(m) ? clock_us() + RETRY_US : 0;
        }
    }
    seq_close(m);
}
