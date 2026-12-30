# Songs as files: text and back, and safe saving, for the application and for sc_render.
add_library(sc_song_file STATIC song_text.c song_disk.c)
target_include_directories(sc_song_file PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sc_song_file PUBLIC sc_core PRIVATE sc_warnings)
