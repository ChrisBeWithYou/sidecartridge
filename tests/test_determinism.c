/* Same seed and commands give bit-identical output, whatever the block size. */
#include "test_util.h"

static float *render_demo(uint8_t engine, uint32_t block, size_t frames, uint64_t seed)
{
    test_engine t = te_make(48000u, 1024u);
    sc_song s;
    sc_song_demo(&s);
    s.seed = seed;
    sc_song_set_engine(&s, engine);
    te_post_song(&t, &s);
    te_post(&t, SC_CMD_PLAY);
    float *b = te_render(&t, frames, block);
    te_free(&t);
    return b;
}

int main(void)
{
    sc_song s;
    sc_song_demo(&s);
    size_t frames = (size_t)sc_song_loop_frames(&s, 48000u) + 12345;
    size_t bytes = frames * 2 * sizeof(float);

    for (uint8_t engine = 0; engine < SC_ENGINE_COUNT; ++engine) {
        float *a = render_demo(engine, 256, frames, 42);
        float *b = render_demo(engine, 256, frames, 42);
        CHECK_MSG(memcmp(a, b, bytes) == 0, "engine %u: same seed differs", engine);

        const uint32_t blocks[] = { 64, 1024, 1, 37, 1000 };
        for (size_t i = 0; i < sizeof blocks / sizeof blocks[0]; ++i) {
            float *c = render_demo(engine, blocks[i], frames, 42);
            size_t first = (size_t)-1;
            for (size_t k = 0; k < frames * 2; ++k)
                if (a[k] != c[k]) { first = k; break; }
            CHECK_MSG(first == (size_t)-1,
                      "engine %u: block %u differs from block 256 at sample %zu", engine,
                      blocks[i], first);
            free(c);
        }
        free(a);
        free(b);
    }
    return test_finish("test_determinism");
}
