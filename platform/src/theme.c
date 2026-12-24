/* Theme token tables. */
#include "theme.h"

const theme theme_light = {
    "light",
    SC_RGB(0xF2EEE6), SC_RGB(0x1A1A1F), SC_RGB(0x5E5A54),
    SC_ALPHA(0x1A1A1F, 71), /* ink at 28% */
    SC_RGB(0xE2DACA), SC_RGB(0xF7F3EA),
    SC_RGB(0x0072B2), SC_RGB(0xD55E00), SC_RGB(0x00805C),
    { SC_RGB(0xE8C340), SC_RGB(0xC8467E), SC_RGB(0x7A5CD6), SC_RGB(0x9A958C) },
    SC_RGB(0x1A1A1F), SC_RGB(0xFFFFFF), SC_RGB(0x1A1A1F),
    SC_ALPHA(0x08090C, 209), SC_RGB(0xFFD166),
};

const theme theme_dark = {
    "dark",
    SC_RGB(0x16161A), SC_RGB(0xECE8DF), SC_RGB(0x9C988F),
    SC_ALPHA(0xECE8DF, 66), /* text at 26% */
    SC_RGB(0x27272F), SC_RGB(0xF7F3EA),
    SC_RGB(0x3FBFAE), SC_RGB(0x8CC8FF), SC_RGB(0xA66BFF),
    { SC_RGB(0xE8C340), SC_RGB(0xC8467E), SC_RGB(0x7A5CD6), SC_RGB(0x9A958C) },
    SC_RGB(0x0B0B0D), SC_RGB(0xFFFFFF), SC_RGB(0x1A1A1F),
    SC_ALPHA(0x08090C, 209), SC_RGB(0xFFD166),
};

const uint32_t stage_ground[BAND_COUNT] = {
    SC_RGB(0x16161A), SC_RGB(0x2A1A14), SC_RGB(0x0F1512), SC_RGB(0x141230),
    SC_RGB(0x1B1C1F), SC_RGB(0x101418), SC_RGB(0x181512),
};

const uint32_t player_colour[THEME_PLAYERS] = {
    SC_RGB(0xF4B43C), /* keys */
    SC_RGB(0xEF6F5E), /* pad */
    SC_RGB(0xFFC2CF), /* strings */
    SC_RGB(0xB8D94A), /* horns */
    SC_RGB(0x3FBFAE), /* bass */
    SC_RGB(0x8CC8FF), /* arp */
    SC_RGB(0xA66BFF), /* lead */
    SC_RGB(0xD7DBE0), /* drums */
};

const uint32_t flower_colour[THEME_HUES] = {
    SC_RGB(0xF4B43C), /* home */
    SC_RGB(0x8CC8FF), /* away */
    SC_RGB(0xEF6F5E), /* tense */
    SC_RGB(0xA66BFF), /* borrowed */
};

const char *const band_names[BAND_COUNT] = {
    "CLEAN", "TAPE", "8-BIT", "16-FM", "16-SMP", "DISC", "CART",
};
