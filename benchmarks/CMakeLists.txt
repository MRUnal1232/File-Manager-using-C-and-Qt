add_executable(qfm_bench qfm_bench.cpp)
target_link_libraries(qfm_bench PRIVATE fmcore)
if(WIN32)
    target_link_libraries(qfm_bench PRIVATE psapi)
endif()

# A tiny run as a smoke test, so CI notices if the benchmark itself breaks.
# Real measurements: run qfm_bench by hand on a Release build (see docs/benchmarks.md).
if(QFM_BUILD_TESTS)
    add_test(NAME qfm_bench_smoke COMMAND qfm_bench --files 2000 --copy-mb 8 --small-files 100)
endif()
