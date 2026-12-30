#include "midi_event.h"

#include <string.h>

int midi_message(uint8_t status, uint8_t a, uint8_t b, midi_event *out)
{
    const uint8_t what = status & 0xF0u;
    out->kind = MIDI_NOTHING;
    out->note = a & 0x7Fu;
    out->velocity = b & 0x7Fu;
    if ((status & 0x0Fu) == 9u) /* channel 10 */
        return 0;
    if (what == 0x90u && out->velocity) {
        out->kind = MIDI_ON;
    } else if (what == 0x90u || what == 0x80u) {
        out->kind = MIDI_OFF;
        out->velocity = 0;
    } else if (what == 0xB0u && a == 64u) {
        out->kind = MIDI_PEDAL;
        out->note = 0;
        out->velocity = b >= 64u;
    } else if (what == 0xB0u && (a == 120u || a == 123u)) {
        out->kind = MIDI_LET_GO;
        out->note = out->velocity = 0;
    }
    return out->kind != MIDI_NOTHING;
}

int midi_parse(midi_parser *p, uint8_t byte, midi_event *out)
{
    if (byte >= 0xF8u) /* clock, sensing: anywhere, and nothing changes */
        return 0;
    if (byte >= 0x80u) {
        /* System messages end the running status; their data is skipped, having none. */
        p->status = byte < 0xF0u ? byte : 0u;
        p->have = 0;
        return 0;
    }
    if (!p->status)
        return 0;
    const uint8_t what = p->status & 0xF0u;
    if (what == 0xC0u || what == 0xD0u) /* one byte each, and nothing to us */
        return 0;
    if (!p->have) {
        p->first = byte;
        p->have = 1;
        return 0;
    }
    p->have = 0;
    return midi_message(p->status, p->first, byte, out);
}

static int hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

int midi_line(const char *s, uint8_t bytes[MIDI_LINE_BYTES])
{
    int n = 0;
    s += strspn(s, " \t");
    if (!strncmp(s, "gone", 4)) {
        s += 4 + strspn(s + 4, " \t\r\n");
        return !*s || *s == '#' ? 0 : -1;
    }
    while (*s && *s != '#') {
        const int hi = hex(s[0]), lo = hi < 0 ? -1 : hex(s[1]);
        if (lo < 0 || n == MIDI_LINE_BYTES)
            return -1;
        bytes[n++] = (uint8_t)(hi * 16 + lo);
        s += 2;
        const size_t gap = strspn(s, " \t\r\n");
        if (*s && !gap)
            return -1;
        s += gap;
    }
    return n && bytes[0] >= 0x80u ? n : -1;
}
