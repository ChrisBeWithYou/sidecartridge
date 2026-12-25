# Only sc_prog_read is built: the generators here are run by hand, never by the build.
add_executable(sc_prog_read prog_read.c)
target_link_libraries(sc_prog_read PRIVATE sc_song_file sc_core sc_warnings)
