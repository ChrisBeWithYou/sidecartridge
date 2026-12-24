# sidecartridge core engine library: C11, standard library and libm only.

add_library(sc_core STATIC
  src/sc_engine.c
  src/sc_ring.c
  src/sc_seq.c
  src/sc_harmony.c
  src/sc_feel.c
  src/sc_voice.c
  src/sc_chip.c
  src/sc_registry.c
  src/sc_song.c
  src/sc_events.c
)

target_include_directories(sc_core
  PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
  PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

set_target_properties(sc_core PROPERTIES
  C_STANDARD 11
  C_STANDARD_REQUIRED ON
  C_EXTENSIONS OFF
  POSITION_INDEPENDENT_CODE ON)

target_link_libraries(sc_core PRIVATE sc_warnings)

if(MSVC)
  # C11 <stdatomic.h> needs this switch on MSVC 17.5 and later.
  # /fp:precise does not contract a*b+c into FMA unless /fp:contract is given.
  target_compile_options(sc_core PRIVATE /experimental:c11atomics /fp:precise)
else()
  # Determinism: no fused multiply-add contraction, IEEE semantics.
  target_compile_options(sc_core PRIVATE -ffp-contract=off -fno-fast-math)
  target_link_libraries(sc_core PUBLIC m)
endif()

# Internal headers, exposed only to the in-tree tests.
add_library(sc_core_internal INTERFACE)
target_include_directories(sc_core_internal INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src)
if(MSVC)
  target_compile_options(sc_core_internal INTERFACE /experimental:c11atomics)
endif()
