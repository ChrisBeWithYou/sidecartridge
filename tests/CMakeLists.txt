# Plain C test executables, registered with CTest. No framework.

# Emulated tests take ten times as long, and there are more styles all the time: those that play each one
# in full take every fourth there. The desktop builds play them all.
if(CMAKE_CROSSCOMPILING)
  add_compile_definitions(TEST_STYLE_STEP=4)
endif()

set(SC_TESTS
  test_init
  test_silence
  test_demo
  test_determinism
  test_loop
  test_many_chords
  test_live
  test_ring
  test_chords
  test_chord_model
  test_chord_find
  test_seats
  test_sections
  test_band_tables
  test_band_timeline
  test_band_feel
  test_band_bare
  test_feel_looks
  test_band_bass
  test_band_voicing
  test_band_drums
  test_band_density
  test_band_feels
  test_band_comp
  test_band_play
  test_band_push
  test_band_takes
  test_band_touch
  test_band_dynamics
  test_band_chairs
  test_seam
  test_shape
  test_swap
  test_chip
  test_chip_drums
  test_fm
  test_fm_signature
  test_wave
  test_sid
  test_quad
  test_sampler
  test_disc
  test_opl
  test_cart
  test_perc
  test_percussion
  test_own_fills
  test_glide
  test_throughput
  test_events
  test_print
  test_single_notes
  test_voice
  test_arp
  test_bank
  test_effects
  test_shots_apart
  test_echo
  test_ensemble
  test_stereo
  test_tone
  test_room
  test_tape
  test_vinyl
  test_output
)

foreach(t IN LISTS SC_TESTS)
  add_executable(${t} ${t}.c)
  target_link_libraries(${t} PRIVATE sc_core sc_core_internal sc_warnings)
  if(NOT MSVC)
    target_link_libraries(${t} PRIVATE m)
  endif()
  add_test(NAME ${t} COMMAND ${t})
endforeach()

# What a style can ask of the band, before one does: these tests change the band's tables, which are
# compiled into them for that and take the place of the ones in the library.
set_source_files_properties(${PROJECT_SOURCE_DIR}/core/src/band_tables.c PROPERTIES COMPILE_DEFINITIONS
  "sc_band_drum_rolls=written_drum_rolls;sc_band_comp_patterns=written_comp_patterns")
foreach(t test_band_rolls test_band_blocks)
  add_executable(${t} ${t}.c open_tables.c ${PROJECT_SOURCE_DIR}/core/src/band_tables.c)
  target_link_libraries(${t} PRIVATE sc_core sc_core_internal sc_warnings)
  if(NOT MSVC)
    target_link_libraries(${t} PRIVATE m)
  endif()
  add_test(NAME ${t} COMMAND ${t})
endforeach()

# What a feel can bring beside its patterns, tried on a style that only the tests have: the same core
# around tables with that style in them (parts_tables.h).
get_target_property(parts_sources sc_core SOURCES)
list(REMOVE_ITEM parts_sources src/band_tables.c)
list(TRANSFORM parts_sources PREPEND ${PROJECT_SOURCE_DIR}/core/)
add_library(sc_core_parts STATIC ${parts_sources} parts_tables.c)
target_include_directories(sc_core_parts PUBLIC ${PROJECT_SOURCE_DIR}/core/include
  ${PROJECT_SOURCE_DIR}/core/src ${PROJECT_SOURCE_DIR}/core/src/band)
set_target_properties(sc_core_parts PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_link_libraries(sc_core_parts PRIVATE sc_warnings)
if(MSVC)
  target_compile_options(sc_core_parts PUBLIC /experimental:c11atomics PRIVATE /fp:precise)
else()
  target_compile_options(sc_core_parts PRIVATE -ffp-contract=off -fno-fast-math)
  target_link_libraries(sc_core_parts PUBLIC m)
endif()
foreach(t test_second_part test_held_notes test_drag test_chord_lengths)
  add_executable(${t} ${t}.c)
  target_link_libraries(${t} PRIVATE sc_core_parts sc_warnings)
  add_test(NAME ${t} COMMAND ${t})
endforeach()

# Songs as files. With sc_render to try it as a program, so not when that was built for another
# machine; the test then also renders less, because it runs under an emulator.
add_executable(test_song_file test_song_file.c)
target_link_libraries(test_song_file PRIVATE sc_song_file sc_core sc_core_internal sc_warnings)
target_compile_definitions(test_song_file PRIVATE
  SONG_EXAMPLE="${PROJECT_SOURCE_DIR}/docs/design/song-example.song")
if(TARGET sc_render AND NOT CMAKE_CROSSCOMPILING)
  add_test(NAME test_song_file COMMAND test_song_file $<TARGET_FILE:sc_render>)
  add_dependencies(test_song_file sc_render)
else()
  add_test(NAME test_song_file COMMAND test_song_file)
endif()

# The files of played notes that sc_render takes.
add_executable(test_note_script test_note_script.c ${PROJECT_SOURCE_DIR}/tools/render/note_script.c)
target_include_directories(test_note_script PRIVATE ${PROJECT_SOURCE_DIR}/tools/render)
target_link_libraries(test_note_script PRIVATE sc_song_file sc_core sc_warnings)
add_test(NAME test_note_script COMMAND test_note_script)

# The progressions of the styles, through song files too. Under an emulator it renders every fourth style.
add_executable(test_style_progs test_style_progs.c)
target_link_libraries(test_style_progs PRIVATE sc_song_file sc_style_notes sc_core sc_core_internal sc_warnings)
if(CMAKE_CROSSCOMPILING)
  add_test(NAME test_style_progs COMMAND test_style_progs)
else()
  add_test(NAME test_style_progs COMMAND test_style_progs all)
endif()

# A song that starts from its top. Under an emulator it tries a sample of the engines and styles.
add_executable(test_from_top test_from_top.c)
target_link_libraries(test_from_top PRIVATE sc_core sc_core_internal sc_warnings)
if(NOT MSVC)
  target_link_libraries(test_from_top PRIVATE m)
endif()
if(CMAKE_CROSSCOMPILING)
  add_test(NAME test_from_top COMMAND test_from_top)
else()
  add_test(NAME test_from_top COMMAND test_from_top all)
endif()

# The sampled drums. Under an emulator the whole loops are fewer and shorter; the hits are all there.
add_executable(test_pcm test_pcm.c)
target_link_libraries(test_pcm PRIVATE sc_core sc_core_internal sc_warnings)
if(NOT MSVC)
  target_link_libraries(test_pcm PRIVATE m)
endif()
if(CMAKE_CROSSCOMPILING)
  add_test(NAME test_pcm COMMAND test_pcm)
else()
  add_test(NAME test_pcm COMMAND test_pcm all)
endif()

# Hardware mode, the same way.
add_executable(test_hardware test_hardware.c)
target_link_libraries(test_hardware PRIVATE sc_core sc_core_internal sc_warnings)
if(NOT MSVC)
  target_link_libraries(test_hardware PRIVATE m)
endif()
if(CMAKE_CROSSCOMPILING)
  add_test(NAME test_hardware COMMAND test_hardware)
else()
  add_test(NAME test_hardware COMMAND test_hardware all)
endif()

# The plain drummer. Under an emulator one style is heard; the notes are checked in all of them.
add_executable(test_plain_drummer test_plain_drummer.c)
target_link_libraries(test_plain_drummer PRIVATE sc_core sc_core_internal sc_warnings)
if(NOT MSVC)
  target_link_libraries(test_plain_drummer PRIVATE m)
endif()
if(CMAKE_CROSSCOMPILING)
  add_test(NAME test_plain_drummer COMMAND test_plain_drummer)
else()
  add_test(NAME test_plain_drummer COMMAND test_plain_drummer all)
endif()

# Notes played during a live print. Under an emulator a sample of the engines and styles.
add_executable(test_print_live test_print_live.c)
target_link_libraries(test_print_live PRIVATE sc_core sc_core_internal sc_warnings)
if(NOT MSVC)
  target_link_libraries(test_print_live PRIVATE m)
endif()
if(CMAKE_CROSSCOMPILING)
  add_test(NAME test_print_live COMMAND test_print_live)
else()
  add_test(NAME test_print_live COMMAND test_print_live all)
endif()

# Held chords and stamped commands. Under an emulator a sample of the engines and styles.
add_executable(test_hold test_hold.c)
target_link_libraries(test_hold PRIVATE sc_core sc_core_internal sc_warnings)
if(NOT MSVC)
  target_link_libraries(test_hold PRIVATE m)
endif()
if(CMAKE_CROSSCOMPILING)
  add_test(NAME test_hold COMMAND test_hold)
else()
  add_test(NAME test_hold COMMAND test_hold all)
endif()

# Every feel of every style, one after the other while the band plays. Under an emulator every fourth style.
add_executable(test_feel_walk test_feel_walk.c)
target_link_libraries(test_feel_walk PRIVATE sc_core sc_core_internal sc_warnings)
if(NOT MSVC)
  target_link_libraries(test_feel_walk PRIVATE m)
endif()
if(CMAKE_CROSSCOMPILING)
  add_test(NAME test_feel_walk COMMAND test_feel_walk)
else()
  add_test(NAME test_feel_walk COMMAND test_feel_walk all)
endif()

# The benchmark looking into a block: nothing it plays may change by that.
add_executable(test_probe test_probe.c ${PROJECT_SOURCE_DIR}/tools/bench/sc_bench.c)
target_include_directories(test_probe PRIVATE ${PROJECT_SOURCE_DIR}/tools/bench)
target_link_libraries(test_probe PRIVATE sc_core sc_core_internal sc_warnings)
if(NOT MSVC)
  target_link_libraries(test_probe PRIVATE m)
endif()
add_test(NAME test_probe COMMAND test_probe)

# What a held chord is planned by, against the plan any song gets, on the benchmark's band: with the band's
# tables, with the test style (parts_tables.h) and with chords in blocks (open_tables.h).
set(bench_dir ${PROJECT_SOURCE_DIR}/tools/bench)
add_executable(test_hold_plan test_hold_plan.c ${bench_dir}/sc_bench.c)
target_link_libraries(test_hold_plan PRIVATE sc_core sc_core_internal sc_warnings)
add_executable(test_hold_parts test_hold_plan.c ${bench_dir}/sc_bench.c)
target_compile_definitions(test_hold_parts PRIVATE HOLD_PARTS)
target_link_libraries(test_hold_parts PRIVATE sc_core_parts sc_warnings)
add_executable(test_hold_blocks test_hold_plan.c ${bench_dir}/sc_bench.c open_tables.c
  ${PROJECT_SOURCE_DIR}/core/src/band_tables.c)
target_compile_definitions(test_hold_blocks PRIVATE HOLD_BLOCKS)
target_link_libraries(test_hold_blocks PRIVATE sc_core sc_core_internal sc_warnings)
foreach(t test_hold_plan test_hold_parts test_hold_blocks)
  target_include_directories(${t} PRIVATE ${bench_dir})
  if(NOT MSVC)
    target_link_libraries(${t} PRIVATE m)
  endif()
  if(CMAKE_CROSSCOMPILING)
    add_test(NAME ${t} COMMAND ${t})
  else()
    add_test(NAME ${t} COMMAND ${t} all)
  endif()
endforeach()

set_tests_properties(test_throughput PROPERTIES LABELS informational)

# --list marks the feel a style starts with under --drums-next where that is not feel 0.
if(TARGET sc_render)
  add_test(NAME test_render_list COMMAND sc_render --list)
  set_tests_properties(test_render_list PROPERTIES PASS_REGULAR_EXPRESSION "3[*] Walk")
  # and both tempo ranges where a feel's newer parts have another
  add_test(NAME test_render_list_tempo COMMAND sc_render --list)
  set_tests_properties(test_render_list_tempo PROPERTIES
                       PASS_REGULAR_EXPRESSION "Bluegrass [^\n]*120-160 [(][+] 104-160[)]")
endif()

# The handheld's launch script with a made-up launcher, app and processor folder. It is a script for the
# build machine's own shell, so it runs in a cross build too.
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux")
  find_program(SC_BASH bash)
  if(SC_BASH)
    add_test(NAME test_launch_script COMMAND ${SC_BASH} ${CMAKE_CURRENT_SOURCE_DIR}/test_launch_script.sh)
  endif()
endif()

# What the program behind the drum samples is asked for has to be there: nothing is cut down to a byte first.
if(TARGET sc_hit)
  add_test(NAME test_hit_plain COMMAND sc_hit 1 0 0 60000 4)
  set(wrong_engine 256 0 0 60000 4)
  set(wrong_text kick 0 0 60000 4)
  set(wrong_kit 1 63 0 60000 4)
  set(wrong_drum 1 0 256 60000 4)
  set(wrong_velocity 1 0 0 65536 4)
  set(wrong_tail 1 0 0 60000x 4)
  set(wrong_sign 1 0 0 -1 4)
  set(wrong_frames 1 0 0 60000 0)
  foreach(w engine text kit drum velocity tail sign frames)
    add_test(NAME test_hit_wrong_${w} COMMAND ${CMAKE_COMMAND} "-DSAYS=sc_hit: [A-Z]+ is "
      -P ${CMAKE_CURRENT_SOURCE_DIR}/expect_refusal.cmake -- ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:sc_hit> ${wrong_${w}})
  endforeach()
endif()

# The bundled samples: data, tables, manifest, licence texts and credits, checked by a
# script that needs the Python standard library alone (3.11 or later), reads only the
# checkout and uses neither the cache of originals nor the network. Left out when no
# such Python is found, and in a cross build: there the tests run under an emulator and
# must not depend on an interpreter of the build machine.
if(NOT CMAKE_CROSSCOMPILING)
  find_package(Python3 3.11 COMPONENTS Interpreter QUIET)
  if(Python3_Interpreter_FOUND)
    add_test(NAME samples_verify
      COMMAND ${Python3_EXECUTABLE} -I -B ${PROJECT_SOURCE_DIR}/tools/samplegen/verify.py --no-cache)
    if(TARGET sc_hit) # the drum samples, made again from what they are made of
      add_test(NAME pcm_tables
        COMMAND ${Python3_EXECUTABLE} -I -B ${PROJECT_SOURCE_DIR}/tools/pcmgen/gen_pcm.py --check --hit $<TARGET_FILE:sc_hit>)
    endif()
    if(TARGET sc_prog_read) # the generator of the styles' progressions, on made-up files
      add_test(NAME test_gen_style_progs
        COMMAND ${Python3_EXECUTABLE} -I -B ${CMAKE_CURRENT_SOURCE_DIR}/test_gen_style_progs.py $<TARGET_FILE:sc_prog_read>)
    endif()
  else()
    find_package(Python3 3.9 COMPONENTS Interpreter QUIET)
  endif()
  # The checks of the table generator, on made-up data. Any Python 3.9 or later will do.
  if(Python3_Interpreter_FOUND)
    add_test(NAME test_drum_feels
      COMMAND ${Python3_EXECUTABLE} -B ${PROJECT_SOURCE_DIR}/tools/bandgen/test_drum_feels.py)
  endif()
endif()
