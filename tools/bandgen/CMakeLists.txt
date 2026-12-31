# Only sc_prog_read is built: the generators here are run by hand, never by the build.
add_executable(sc_prog_read prog_read.c)
target_link_libraries(sc_prog_read PRIVATE sc_song_file sc_core sc_core_internal sc_warnings)

# The starting level of a new pattern is worked out from what this measures.
add_executable(sc_loudness loudness.c)
target_link_libraries(sc_loudness PRIVATE sc_core sc_core_internal sc_warnings)
if(NOT MSVC)
  target_link_libraries(sc_loudness PRIVATE m)
endif()
