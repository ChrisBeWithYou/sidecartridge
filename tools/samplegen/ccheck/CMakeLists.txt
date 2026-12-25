# Standalone check that the generated sample bank compiles as C11 and decodes to the
# same samples as the Python reference. Not part of the main build.
#
#   cmake -S tools/samplegen/ccheck -B build/samplegen-ccheck
#   cmake --build build/samplegen-ccheck --config Release
#   <the sc_smp_ccheck program> > build/samplegen-ccheck/ccheck.txt
#   python tools/samplegen/verify.py --ccheck build/samplegen-ccheck/ccheck.txt
cmake_minimum_required(VERSION 3.16)
project(sc_smp_ccheck C)

set(SAMPLES_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../../core/src/samples)
file(GLOB SAMPLE_SOURCES ${SAMPLES_DIR}/sc_smp_*.c)

add_executable(sc_smp_ccheck ccheck.c ${SAMPLE_SOURCES})
target_include_directories(sc_smp_ccheck PRIVATE ${SAMPLES_DIR})
set_target_properties(sc_smp_ccheck PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
if(MSVC)
  target_compile_options(sc_smp_ccheck PRIVATE /W4 /WX)
else()
  target_compile_options(sc_smp_ccheck PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Werror)
endif()
