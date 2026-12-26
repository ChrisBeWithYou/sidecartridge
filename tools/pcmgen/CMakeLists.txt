# One drum hit of an engine as numbers: the source of the sampled kits' own hits (gen_pcm.py).
add_executable(sc_hit hit.c)
target_link_libraries(sc_hit PRIVATE sc_core sc_core_internal sc_warnings)
