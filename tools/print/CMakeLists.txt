# WAV files and names of prints, for the application and for sc_render.
add_library(sc_print_file STATIC print_file.c)
target_include_directories(sc_print_file PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sc_print_file PUBLIC sc_core PRIVATE sc_warnings)
