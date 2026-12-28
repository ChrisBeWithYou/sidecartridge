# sidecartridge application: SDL2 platform layer.
#
# SDL2 comes from one of three places:
#   - SC_FETCH_SDL2=ON: downloaded at a pinned release and linked statically
#     (the default way to build on Windows).
#   - an installed SDL2 that provides a CMake package (desktop Linux, macOS).
#   - pkg-config (older Linux packages, and the aarch64 cross build, where the
#     binary links dynamically against the firmware's own libSDL2-2.0.so.0).

set(SC_SDL2_VERSION 2.32.10)
set(SC_SDL2_SHA256 5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165)

if(SC_FETCH_SDL2)
  include(FetchContent)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST OFF CACHE BOOL "" FORCE)
  set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
  set(SDL2_DISABLE_UNINSTALL ON CACHE BOOL "" FORCE)
  FetchContent_Declare(sdl2
    URL https://github.com/libsdl-org/SDL/releases/download/release-${SC_SDL2_VERSION}/SDL2-${SC_SDL2_VERSION}.tar.gz
    URL_HASH SHA256=${SC_SDL2_SHA256}
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(sdl2)
  set(SC_SDL2_LIBS SDL2::SDL2-static)
  message(STATUS "sidecartridge: SDL2 ${SC_SDL2_VERSION} fetched, linked statically")
else()
  find_package(SDL2 CONFIG QUIET)
  if(TARGET SDL2::SDL2)
    set(SC_SDL2_LIBS SDL2::SDL2)
    message(STATUS "sidecartridge: SDL2 ${SDL2_VERSION} from its CMake package (SDL2::SDL2)")
  else()
    find_package(PkgConfig QUIET)
    if(PKG_CONFIG_FOUND)
      pkg_check_modules(SC_SDL2 IMPORTED_TARGET sdl2)
    endif()
    if(TARGET PkgConfig::SC_SDL2)
      set(SC_SDL2_LIBS PkgConfig::SC_SDL2)
      message(STATUS "sidecartridge: SDL2 ${SC_SDL2_VERSION} from pkg-config")
    elseif(SDL2_LIBRARIES AND SDL2_INCLUDE_DIRS)
      add_library(sc_sdl2 INTERFACE)
      target_include_directories(sc_sdl2 INTERFACE ${SDL2_INCLUDE_DIRS})
      string(STRIP "${SDL2_LIBRARIES}" _sc_sdl2_libs)
      target_link_libraries(sc_sdl2 INTERFACE ${_sc_sdl2_libs})
      set(SC_SDL2_LIBS sc_sdl2)
      message(STATUS "sidecartridge: SDL2 from sdl2-config.cmake variables")
    else()
      message(FATAL_ERROR
        "SDL2 not found. Install the SDL2 development package, or configure with "
        "-DSC_FETCH_SDL2=ON to download and build it, or -DSC_BUILD_APP=OFF to skip the app.")
    endif()
  endif()
endif()

add_executable(sidecartridge
  src/main.c
  src/options.c
  src/util.c
  src/layout.c
  src/audio.c
  src/route.c
  src/route_watch.c
  src/volume.c
  src/input.c
  src/hud.c
  src/gfx.c
  src/atlas.c
  src/font.c
  src/font_data.c
  src/motion.c
  src/theme.c
  src/cart.c
  src/bloom.c
  src/block_shape.c
  src/material.c
  src/material_ramp.c
  src/material_glow.c
  src/material_cell.c
  src/cell_shape.c
  src/glow_shape.c
  src/material_cut.c
  src/cut_shape.c
  src/material_facet.c
  src/facet_shape.c
  src/material_cycle.c
  src/cycle_shape.c
  src/material_mist.c
  src/mist_shape.c
  src/material_tone.c
  src/place.c
  src/place_shape.c
  src/place_rooftops.c
  src/place_clouds.c
  src/place_islands.c
  src/place_falls.c
  src/place_aqueduct.c
  src/place_city.c
  src/place_dock.c
  src/place_ridge.c
  src/frame_guard.c
  src/stage_model.c
  src/picture_shape.c
  src/stage_pictures.c
  src/stage.c
  src/stage_flower.c
  src/flower_look.c
  src/flower_table.c
  src/flower_world.c
  src/offline_band.c
  src/stage_stills.c
  src/press.c
  src/bindings.c
  src/keys.c
  src/keys_shape.c
  src/picker.c
  src/chip_order.c
  src/style_order.c
  src/chord_list.c
  src/fx_shape.c
  src/fx_art.c
  src/melody.c
  src/chord_edit.c
  src/chord_flip.c
  src/chord_keys.c
  src/chords_shape.c
  src/chords_view.c
  src/band_state.c
  src/feel_tempo.c
  src/follow.c
  src/from_top.c
  src/song_session.c
  src/song_job.c
  src/song_worker.c
  src/song_sheet.c
  src/song_view.c
  src/print_page.c
  src/print_view.c
  src/printer.c
  src/tryout.c
  src/hear_fx.c
  src/overlay.c
  src/title_shape.c
  src/title_loops.c
  src/title.c
  src/ui.c
  src/midi_event.c
  src/midi_keys.c
  src/midi_ports.c
  src/midi_in.c
  src/chord_hand.c
  src/desk.c)

# MIDI keyboards: one reader per system, and none where there is no reader yet.
if(WIN32)
  target_sources(sidecartridge PRIVATE src/midi_win.c)
  target_link_libraries(sidecartridge PRIVATE winmm cfgmgr32)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_sources(sidecartridge PRIVATE src/midi_linux.c)
else()
  target_sources(sidecartridge PRIVATE src/midi_none.c)
endif()

target_compile_definitions(sidecartridge PRIVATE SC_APP_VERSION="${PROJECT_VERSION}")
target_link_libraries(sidecartridge PRIVATE sc_print_file sc_song_file sc_style_notes sc_bench sc_core ${SC_SDL2_LIBS} sc_warnings)
if(NOT WIN32)
  target_link_libraries(sidecartridge PRIVATE m)
endif()

install(TARGETS sidecartridge RUNTIME DESTINATION bin)

# Layout rule test: plain C, no SDL.
if(SC_BUILD_TESTS)
  enable_testing()
  add_executable(test_layout tests/test_layout.c src/layout.c)
  target_include_directories(test_layout PRIVATE src)
  target_link_libraries(test_layout PRIVATE sc_warnings)
  add_test(NAME test_layout COMMAND test_layout)

  # Pure parts of the drawing layer: eases, swap timeline, atlas packing, text
  # measurement. No SDL.
  add_executable(test_gfx_pure tests/test_gfx_pure.c src/motion.c src/atlas.c src/font.c
    src/font_data.c)
  target_include_directories(test_gfx_pure PRIVATE src)
  target_link_libraries(test_gfx_pure PRIVATE sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_gfx_pure PRIVATE m)
  endif()
  add_test(NAME test_gfx_pure COMMAND test_gfx_pure)

  # Pure parts of the Stage: chairs, layout, petals, song position, hits, and the block
  # material's geometry. No SDL.
  add_executable(test_stage tests/test_stage.c src/stage_model.c src/block_shape.c src/motion.c)
  target_include_directories(test_stage PRIVATE src)
  target_link_libraries(test_stage PRIVATE sc_core sc_core_internal sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_stage PRIVATE m)
  endif()
  add_test(NAME test_stage COMMAND test_stage)

  # The chord flower of every style: its table, geometry, motion, and the world behind it. No SDL.
  add_executable(test_flower tests/test_flower.c src/flower_look.c src/flower_table.c src/flower_world.c
    src/stage_model.c src/motion.c)
  target_include_directories(test_flower PRIVATE src)
  target_link_libraries(test_flower PRIVATE sc_core sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_flower PRIVATE m)
  endif()
  add_test(NAME test_flower COMMAND test_flower)

  # The glow material's geometry. No SDL.
  add_executable(test_glow tests/test_glow.c src/glow_shape.c)
  target_include_directories(test_glow PRIVATE src)
  target_link_libraries(test_glow PRIVATE sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_glow PRIVATE m)
  endif()
  add_test(NAME test_glow COMMAND test_glow)

  # The cut material's geometry. No SDL.
  add_executable(test_cut tests/test_cut.c src/cut_shape.c)
  target_include_directories(test_cut PRIVATE src)
  target_link_libraries(test_cut PRIVATE sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_cut PRIVATE m)
  endif()
  add_test(NAME test_cut COMMAND test_cut)

  add_executable(test_facet tests/test_facet.c src/facet_shape.c)
  target_include_directories(test_facet PRIVATE src)
  target_link_libraries(test_facet PRIVATE sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_facet PRIVATE m)
  endif()
  add_test(NAME test_facet COMMAND test_facet)

  add_executable(test_cycle tests/test_cycle.c src/cycle_shape.c)
  target_include_directories(test_cycle PRIVATE src)
  target_link_libraries(test_cycle PRIVATE sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_cycle PRIVATE m)
  endif()
  add_test(NAME test_cycle COMMAND test_cycle)

  add_executable(test_mist tests/test_mist.c src/mist_shape.c)
  target_include_directories(test_mist PRIVATE src)
  target_link_libraries(test_mist PRIVATE sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_mist PRIVATE m)
  endif()
  add_test(NAME test_mist COMMAND test_mist)

  add_executable(test_frame_guard tests/test_frame_guard.c src/frame_guard.c)
  target_include_directories(test_frame_guard PRIVATE src)
  target_link_libraries(test_frame_guard PRIVATE sc_warnings)
  add_test(NAME test_frame_guard COMMAND test_frame_guard)

  add_executable(test_picture tests/test_picture.c src/picture_shape.c src/stage_model.c src/motion.c)
  target_include_directories(test_picture PRIVATE src)
  target_link_libraries(test_picture PRIVATE sc_core sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_picture PRIVATE m)
  endif()
  add_test(NAME test_picture COMMAND test_picture)

  # The places behind the flower. No SDL.
  add_executable(test_place tests/test_place.c src/place_shape.c)
  target_include_directories(test_place PRIVATE src)
  target_link_libraries(test_place PRIVATE sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_place PRIVATE m)
  endif()
  add_test(NAME test_place COMMAND test_place)

  # The cell material's pieces, light and palette. No SDL.
  add_executable(test_cell tests/test_cell.c src/cell_shape.c)
  target_include_directories(test_cell PRIVATE src)
  target_link_libraries(test_cell PRIVATE sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_cell PRIVATE m)
  endif()
  add_test(NAME test_cell COMMAND test_cell)

  # The effects' pictures: places, steps, small ones. No SDL.
  add_executable(test_fx tests/test_fx.c src/fx_shape.c)
  target_include_directories(test_fx PRIVATE src)
  target_link_libraries(test_fx PRIVATE sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_fx PRIVATE m)
  endif()
  add_test(NAME test_fx COMMAND test_fx)

  # The start screen: places, letters, timeline, what a press does. No SDL.
  add_executable(test_title tests/test_title.c src/title_shape.c src/chip_order.c src/stage_model.c src/motion.c)
  target_include_directories(test_title PRIVATE src)
  target_link_libraries(test_title PRIVATE sc_core sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_title PRIVATE m)
  endif()
  add_test(NAME test_title COMMAND test_title)

  # What the start screen's cartridges play: the draw, the turns on the downbeat, and what START takes over. No SDL.
  add_executable(test_title_loops tests/test_title_loops.c src/title_loops.c src/title_shape.c src/follow.c
    src/band_state.c src/chord_edit.c src/picker.c src/chip_order.c src/stage_model.c src/motion.c src/font.c
    src/font_data.c)
  target_include_directories(test_title_loops PRIVATE src)
  target_link_libraries(test_title_loops PRIVATE sc_song_file sc_core sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_title_loops PRIVATE m)
  endif()
  add_test(NAME test_title_loops COMMAND test_title_loops)
  if(NOT CMAKE_CROSSCOMPILING) # the same in the whole app, with no screen and no sound
    add_test(NAME title_loops COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:sidecartridge>
      -DDIR=${CMAKE_CURRENT_BINARY_DIR}/title_loops -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/title_loops.cmake)
    set_tests_properties(title_loops PROPERTIES TIMEOUT 150)
  endif()

  # The press grammar (tap or hold), the band picker's state, the binding table behind the
  # hints and the help page, and which sound output is put back at exit. No SDL.
  add_executable(test_picker tests/test_picker.c src/press.c src/picker.c src/chip_order.c src/style_order.c src/bindings.c src/keys_shape.c
    src/route.c src/stage_model.c src/motion.c src/font.c src/font_data.c)
  target_include_directories(test_picker PRIVATE src)
  target_link_libraries(test_picker PRIVATE sc_core sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_picker PRIVATE m)
  endif()
  add_test(NAME test_picker COMMAND test_picker)

  # The volume: the sound server's answers, when the readout shows and what it says. No SDL.
  add_executable(test_volume tests/test_volume.c src/volume.c src/font.c src/font_data.c)
  target_include_directories(test_volume PRIVATE src)
  target_link_libraries(test_volume PRIVATE sc_core sc_warnings)
  add_test(NAME test_volume COMMAND test_volume)
  # The thread that asks for it, with a made-up sound server that changes, restarts and hangs.
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    add_executable(test_route_watch tests/test_route_watch.c src/route_watch.c src/route.c src/volume.c)
    target_include_directories(test_route_watch PRIVATE src)
    target_link_libraries(test_route_watch PRIVATE ${SC_SDL2_LIBS} sc_warnings)
    add_test(NAME test_route_watch COMMAND test_route_watch)
    set_tests_properties(test_route_watch PROPERTIES TIMEOUT 60)
  endif()

  # Which notes the melody buttons play. No SDL.
  add_executable(test_melody tests/test_melody.c src/melody.c)
  target_include_directories(test_melody PRIVATE src)
  target_link_libraries(test_melody PRIVATE sc_core sc_warnings)
  add_test(NAME test_melody COMMAND test_melody)

  # MIDI keyboards: messages, what the keys mean, and which ports are listened to. No SDL.
  add_executable(test_midi tests/test_midi.c src/midi_event.c src/midi_keys.c src/midi_ports.c)
  target_include_directories(test_midi PRIVATE src)
  target_link_libraries(test_midi PRIVATE sc_warnings)
  add_test(NAME test_midi COMMAND test_midi)

  # When a chord held on the low keys is read, and what replaces what. No SDL.
  add_executable(test_chord_hand tests/test_chord_hand.c src/chord_hand.c src/midi_keys.c)
  target_include_directories(test_chord_hand PRIVATE src)
  target_link_libraries(test_chord_hand PRIVATE sc_core sc_warnings)
  add_test(NAME test_chord_hand COMMAND test_chord_hand)
  if(NOT CMAKE_CROSSCOMPILING) # the whole app, with no screen, no sound and a scripted keyboard
    add_test(NAME midi_script COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:sidecartridge>
      -DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/midi_pages.txt -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/midi_script.cmake)
    set_tests_properties(midi_script PROPERTIES TIMEOUT 60)
    add_test(NAME midi_chords COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:sidecartridge>
      -DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/midi_chords.txt -DDIR=${CMAKE_CURRENT_BINARY_DIR}/midi_chords
      -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/midi_chords.cmake)
    set_tests_properties(midi_chords PROPERTIES TIMEOUT 150)
    add_test(NAME freeze_keys COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:sidecartridge>
      -DSCRIPT=${CMAKE_CURRENT_SOURCE_DIR}/tests/freeze_keys_pages.txt -DDIR=${CMAKE_CURRENT_BINARY_DIR}/freeze_keys
      -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/freeze_keys.cmake)
    set_tests_properties(freeze_keys PROPERTIES TIMEOUT 60)
  endif()

  # Writing a progression: the model with its undo, and what a press means there. No SDL.
  add_executable(test_chord_edit tests/test_chord_edit.c src/chord_edit.c src/chord_keys.c)
  target_include_directories(test_chord_edit PRIVATE src)
  target_link_libraries(test_chord_edit PRIVATE sc_core sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_chord_edit PRIVATE m)
  endif()
  add_test(NAME test_chord_edit COMMAND test_chord_edit)

  # Flipping through chords: the stops and their order, what is kept, the way back, and that the open row
  # has room for every progression. No SDL.
  add_executable(test_chord_flip tests/test_chord_flip.c src/chord_flip.c src/band_state.c src/chord_edit.c src/chord_list.c src/from_top.c src/picker.c src/chip_order.c src/stage_model.c src/motion.c
    src/follow.c src/font.c src/font_data.c)
  target_include_directories(test_chord_flip PRIVATE src)
  target_link_libraries(test_chord_flip PRIVATE sc_song_file sc_style_notes sc_core sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_chord_flip PRIVATE m)
  endif()
  add_test(NAME test_chord_flip COMMAND test_chord_flip)

  # Whether the song goes along with the style after START, and what makes it the player's. No SDL.
  add_executable(test_follow tests/test_follow.c src/follow.c src/chord_edit.c src/band_state.c src/picker.c
    src/chip_order.c src/stage_model.c src/motion.c src/font.c src/font_data.c)
  target_include_directories(test_follow PRIVATE src)
  target_link_libraries(test_follow PRIVATE sc_song_file sc_core sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_follow PRIVATE m)
  endif()
  add_test(NAME test_follow COMMAND test_follow)

  # The band of a feel with a second chords part, and of one that starts without the drummer, on the style
  # that only the tests have (tests/parts_tables.h). No SDL.
  add_executable(test_band_parts tests/test_band_parts.c src/band_state.c src/chord_edit.c src/picker.c
    src/chip_order.c src/stage_model.c src/motion.c src/font.c src/font_data.c ../tools/song/song_text.c)
  target_include_directories(test_band_parts PRIVATE src ${PROJECT_SOURCE_DIR}/tests
    ${PROJECT_SOURCE_DIR}/tools/song)
  target_link_libraries(test_band_parts PRIVATE sc_core_parts sc_warnings)
  add_test(NAME test_band_parts COMMAND test_band_parts)

  # The feel button and PUMP over every feel of every style, saved and opened too. No SDL.
  add_executable(test_feels tests/test_feels.c src/band_state.c src/chord_edit.c src/picker.c src/chip_order.c
    src/stage_model.c src/motion.c src/font.c src/font_data.c)
  target_include_directories(test_feels PRIVATE src ${PROJECT_SOURCE_DIR}/tests)
  target_link_libraries(test_feels PRIVATE sc_song_file sc_core sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_feels PRIVATE m)
  endif()
  add_test(NAME test_feels COMMAND test_feels)

  # When the tempo moves with the feel, and what brings it back. No SDL.
  add_executable(test_feel_tempo tests/test_feel_tempo.c src/feel_tempo.c src/follow.c src/band_state.c
    src/chord_edit.c src/picker.c src/chip_order.c src/stage_model.c src/motion.c src/font.c src/font_data.c)
  target_include_directories(test_feel_tempo PRIVATE src ${PROJECT_SOURCE_DIR}/tests)
  target_link_libraries(test_feel_tempo PRIVATE sc_song_file sc_core sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_feel_tempo PRIVATE m)
  endif()
  add_test(NAME test_feel_tempo COMMAND test_feel_tempo)

  # Which changes make the band start the loop from its first chord. No SDL.
  add_executable(test_from_top_flag tests/test_from_top_flag.c src/from_top.c src/follow.c src/chord_edit.c)
  target_include_directories(test_from_top_flag PRIVATE src)
  target_link_libraries(test_from_top_flag PRIVATE sc_core sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_from_top_flag PRIVATE m)
  endif()
  add_test(NAME test_from_top_flag COMMAND test_from_top_flag)

  # Where things are on its screen, and that every text fits. No SDL.
  add_executable(test_chords_shape tests/test_chords_shape.c src/chords_shape.c src/chord_edit.c src/chord_list.c
    src/font.c src/font_data.c)
  target_include_directories(test_chords_shape PRIVATE src)
  target_link_libraries(test_chords_shape PRIVATE sc_song_file sc_style_notes sc_core sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_chords_shape PRIVATE m)
  endif()
  add_test(NAME test_chords_shape COMMAND test_chords_shape)

  # The Print page: rows, summary, progress, and files compared with those of sc_render, with
  # sounds picked as on the band page. That one is run as a program, so not when it was built for another machine. No SDL.
  add_executable(test_print_page tests/test_print_page.c src/print_page.c src/tryout.c src/picker.c src/chip_order.c
    src/stage_model.c src/motion.c src/chord_edit.c src/font.c src/font_data.c)
  target_include_directories(test_print_page PRIVATE src)
  target_link_libraries(test_print_page PRIVATE sc_print_file sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_print_page PRIVATE m)
  endif()
  if(TARGET sc_render AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME test_print_page COMMAND test_print_page $<TARGET_FILE:sc_render>)
    add_dependencies(test_print_page sc_render)
  else()
    add_test(NAME test_print_page COMMAND test_print_page)
  endif()

  # The worker behind file prints. It has SDL's threads, so it is not run when built for another machine.
  add_executable(test_printer tests/test_printer.c src/printer.c src/print_page.c src/font.c src/font_data.c)
  target_include_directories(test_printer PRIVATE src)
  target_compile_definitions(test_printer PRIVATE SDL_MAIN_HANDLED)
  target_link_libraries(test_printer PRIVATE sc_print_file sc_core ${SC_SDL2_LIBS} sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_printer PRIVATE m)
  endif()
  if(NOT CMAKE_CROSSCOMPILING)
    add_test(NAME test_printer COMMAND test_printer)
  endif()

  # Songs: when and where one is saved, the sheets, the band behind a song, and real files: saved,
  # opened and printed, by this code and by sc_render (not when that was built for another machine; the test
  # then also renders less, because it runs under an emulator). No SDL.
  add_executable(test_songs tests/test_songs.c src/song_session.c src/song_job.c src/song_sheet.c src/chord_list.c
    src/band_state.c src/chord_edit.c src/picker.c src/chip_order.c src/stage_model.c src/motion.c
    src/print_page.c src/tryout.c src/font.c src/font_data.c)
  target_include_directories(test_songs PRIVATE src)
  target_link_libraries(test_songs PRIVATE sc_song_file sc_print_file sc_warnings)
  if(NOT WIN32)
    target_link_libraries(test_songs PRIVATE m)
  endif()
  if(TARGET sc_render AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME test_songs COMMAND test_songs $<TARGET_FILE:sc_render>)
    add_dependencies(test_songs sc_render)
  elseif(NOT CMAKE_CROSSCOMPILING)
    add_test(NAME test_songs COMMAND test_songs all)
  else()
    add_test(NAME test_songs COMMAND test_songs)
  endif()
endif()
