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
};

const theme theme_dark = {
    "dark",
    SC_RGB(0x16161A), SC_RGB(0xECE8DF), SC_RGB(0x9C988F),
    SC_ALPHA(0xECE8DF, 66), /* text at 26% */
    SC_RGB(0x27272F), SC_RGB(0xF7F3EA),
    SC_RGB(0x56B4E9), SC_RGB(0xE69F00), SC_RGB(0x009E73),
    { SC_RGB(0xE8C340), SC_RGB(0xC8467E), SC_RGB(0x7A5CD6), SC_RGB(0x9A958C) },
    SC_RGB(0x0B0B0D), SC_RGB(0xFFFFFF), SC_RGB(0x1A1A1F),
};

const uint32_t stage_ground[BAND_COUNT] = {
    SC_RGB(0x16161A), SC_RGB(0x1A1714), SC_RGB(0x12141C), SC_RGB(0x171320),
    SC_RGB(0x14181A), SC_RGB(0x101418), SC_RGB(0x181512),
};

const char *const band_names[BAND_COUNT] = {
    "CLEAN", "TAPE", "8-BIT", "16-FM", "16-SMP", "DISC", "CART",
};
