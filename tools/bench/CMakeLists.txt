# The kitchen-sink benchmark, for the application's --bench and for tools.
add_library(sc_bench STATIC sc_bench.c sc_bench_detail.c)
target_include_directories(sc_bench PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sc_bench PUBLIC sc_core PRIVATE sc_core_internal sc_warnings)

add_executable(bench_hold bench_hold.c)
target_link_libraries(bench_hold PRIVATE sc_bench sc_warnings)
