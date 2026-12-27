# Plays one note of one engine into a file: own.py makes samples with it. See README.md.
add_executable(sc_own_note own_note.c)
target_link_libraries(sc_own_note PRIVATE sc_core sc_core_internal sc_warnings)
