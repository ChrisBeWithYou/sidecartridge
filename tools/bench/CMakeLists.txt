# The kitchen-sink benchmark, for the application's --bench and for tools.
add_library(sc_bench STATIC sc_bench.c)
target_include_directories(sc_bench PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sc_bench PUBLIC sc_core PRIVATE sc_warnings)
