/* Engine lifecycle: init into caller memory, clean failure on bad input. */
#include "test_util.h"

int main(void)
{
    sc_config cfg = { 48000u, 256u };
    size_t need = sc_engine_size(&cfg);
    CHECK(need > 0);

    unsigned char *mem = (unsigned char *)malloc(need + 16);
    CHECK(mem != NULL);

    /* too small, by one byte and by a lot */
    CHECK(sc_engine_init(mem, need - 1, &cfg) == NULL);
    CHECK(sc_engine_init(mem, 16, &cfg) == NULL);
    CHECK(sc_engine_init(mem, 0, &cfg) == NULL);
    CHECK(sc_engine_init(NULL, need, &cfg) == NULL);

    /* invalid configs */
    sc_config bad_rate = { 0u, 256u };
    sc_config bad_block = { 48000u, 0u };
    CHECK(sc_engine_size(&bad_rate) == 0);
    CHECK(sc_engine_size(NULL) == 0);
    CHECK(sc_engine_init(mem, need, &bad_rate) == NULL);
    CHECK(sc_engine_init(mem, need, &bad_block) == NULL);
    CHECK(sc_engine_init(mem, need, NULL) == NULL);

    /* exact size works, also from a misaligned address */
    CHECK(sc_engine_init(mem, need, &cfg) != NULL);
    sc_engine *e = sc_engine_init(mem + 3, need, &cfg);
    CHECK(e != NULL);

    /* 32 kHz is allowed */
    sc_config c32 = { 32000u, 1024u };
    CHECK(sc_engine_size(&c32) > 0);

    /* null-safe entry points */
    sc_engine_render(NULL, NULL, 64);
    CHECK(!sc_engine_post(NULL, NULL));
    sc_stats st;
    sc_engine_stats(NULL, &st);
    CHECK(st.frames_rendered == 0);

    CHECK(sc_version() != NULL && sc_version()[0] != '\0');
    printf("engine size at 48 kHz: %zu bytes\n", need);

    free(mem);
    return test_finish("test_init");
}
