/* Decodes every zone of the generated sample bank the way tools/samplegen/FORMAT.md
 * describes, with a decoder written from that text alone, and compares the result
 * with the expected values in sc_smp_check.h: a hash of the decoded samples and a
 * hash of a short interpolated render. Prints one line per zone (its index, the
 * number of samples and both hashes) and returns 0 when every zone matches.
 * tools/samplegen/verify.py --ccheck FILE compares the printed lines with the
 * Python reference as well. Standard C only. */
#include <stdint.h>
#include <stdio.h>

#include "sc_smp_bank.h"
#include "sc_smp_check.h"

#define RENDER_FRAMES SC_SMP_CHECK_FRAMES
#define RENDER_STEP_Q16 SC_SMP_CHECK_STEP_Q16

static const int32_t filters[4][2] = { { 0, 0 }, { 60, 0 }, { 122, -60 }, { 115, -52 } };

static int32_t clamp16(int32_t v)
{
    return v < -32768 ? -32768 : v > 32767 ? 32767 : v;
}

/* floor(v / 2^bits), written without shifting a negative number */
static int32_t floor_shift(int32_t v, int bits)
{
    int32_t d = (int32_t)1 << bits;
    return v >= 0 ? v / d : -((d - 1 - v) / d);
}

static uint64_t fnv_add(uint64_t h, int32_t sample)
{
    uint32_t v = (uint32_t)sample & 0xFFFFu;
    h = (h ^ (v & 0xFFu)) * 0x100000001B3ull;
    h = (h ^ (v >> 8)) * 0x100000001B3ull;
    return h;
}

/* One block from history h[0] (the sample before) and h[1]; writes 16 samples. */
static void decode_block(const uint8_t *block, int32_t h[2], int16_t out[16])
{
    int shift = block[0] >> 4;
    const int32_t *f = filters[(block[0] >> 2) & 3];
    for (int i = 0; i < 16; i++) {
        int32_t nib = (i & 1) ? (block[1 + i / 2] & 15) : (block[1 + i / 2] >> 4);
        if (nib >= 8) nib -= 16;
        int32_t s = clamp16(floor_shift(f[0] * h[0] + f[1] * h[1], 6) + nib * ((int32_t)1 << shift));
        out[i] = (int16_t)s;
        h[1] = h[0];
        h[0] = s;
    }
}

static int16_t pcm[1 << 17];

static int32_t tap(const sc_smp_zone *z, int64_t i, int64_t n)
{
    if (i < 0) return 0;
    if (i < n) return pcm[i];
    if (z->loop_block == SC_SMP_NO_LOOP) return 0;
    int64_t ls = (int64_t)z->loop_block * 16;
    return pcm[ls + (i - ls) % (n - ls)];
}

int main(void)
{
    uint32_t total = 0;
    int wrong = 0;
    for (int zi = 0; zi < SC_SMP_ZONE_COUNT; zi++) {
        const sc_smp_zone *z = &sc_smp_zones[zi];
        int64_t n = (int64_t)z->blocks * 16;
        int32_t h[2] = { 0, 0 };
        uint64_t hd = 0xCBF29CE484222325ull, hr = 0xCBF29CE484222325ull;
        if (n > (int64_t)(sizeof pcm / sizeof pcm[0])) {
            printf("zone %d is too long for this check\n", zi);
            return 1;
        }
        for (uint32_t b = 0; b < z->blocks; b++) {
            const uint8_t *block = z->data + (size_t)b * SC_SMP_BLOCK_BYTES;
            int last = b + 1 == z->blocks;
            decode_block(block, h, pcm + (size_t)b * 16);
            if (((block[0] & 1) != 0) != last ||
                (last && ((block[0] & 2) != 0) != (z->loop_block != SC_SMP_NO_LOOP))) {
                printf("zone %d: flags of block %u are wrong\n", zi, (unsigned)b);
                return 1;
            }
        }
        for (int64_t i = 0; i < n; i++) hd = fnv_add(hd, pcm[i]);
        for (int f = 0; f < RENDER_FRAMES; f++) {
            int64_t pos = (int64_t)f * RENDER_STEP_Q16;
            int64_t i = pos >> 16;
            int ph = (int)((pos >> 8) & 255);
            int32_t acc = sc_smp_kernel[256 + ph] * tap(z, i - 1, n) + sc_smp_kernel[ph] * tap(z, i, n)
                        + sc_smp_kernel[256 - ph] * tap(z, i + 1, n) + sc_smp_kernel[512 - ph] * tap(z, i + 2, n);
            hr = fnv_add(hr, clamp16(floor_shift(acc, SC_SMP_KERNEL_SHIFT)));
        }
        total += z->blocks * SC_SMP_BLOCK_BYTES;
        if (hd != sc_smp_check_decoded[zi] || hr != sc_smp_check_render[zi]) wrong++;
        printf("%d %lld %016llx %016llx\n", zi, (long long)n, (unsigned long long)hd, (unsigned long long)hr);
    }
    printf("total %u %u %d\n", (unsigned)total, (unsigned)SC_SMP_DATA_BYTES, (int)SC_SMP_INSTRUMENT_COUNT);
    if (wrong != 0) printf("%d zones differ from sc_smp_check.h\n", wrong);

    /* Credits: an instrument whose credit is required points at a line that is there;
     * any other instrument (no credit, or one by courtesy) points at none. */
    int credited = 0, bad_credit = 0;
    for (int ii = 0; ii < SC_SMP_INSTRUMENT_COUNT; ii++) {
        const sc_smp_instrument *in = &sc_smp_instruments[ii];
        if (in->credit != SC_SMP_CREDIT_REQUIRED) {
            if (in->credit_index != SC_SMP_NO_CREDIT) bad_credit++;
            continue;
        }
        credited++;
        if (in->credit_index >= SC_SMP_CREDIT_COUNT || sc_smp_credits[in->credit_index][0] == '\0') bad_credit++;
    }
    unsigned long credit_chars = 0;
    for (int ci = 0; ci < SC_SMP_CREDIT_COUNT; ci++) {
        const char *s = sc_smp_credits[ci];
        while (*s++ != '\0') credit_chars++;
    }
    printf("credits %d %d %lu %d\n", (int)SC_SMP_CREDIT_COUNT, credited, credit_chars, bad_credit);
    return total == SC_SMP_DATA_BYTES && wrong == 0 && bad_credit == 0 ? 0 : 1;
}
