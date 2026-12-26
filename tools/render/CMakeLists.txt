add_executable(sc_render sc_render.c note_script.c)
target_link_libraries(sc_render PRIVATE sc_print_file sc_song_file sc_style_notes sc_core sc_warnings)
