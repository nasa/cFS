include_directories(${PROJECT_SOURCE_DIR}/fsw/src)

# (19.2) We test one source file at a time. blackbox_filter.c is a good first
# one: it holds the rules (what to record, when to save) and almost nothing
# else, so its tests need very little set-up.
add_cfe_coverage_test(blackbox filter
    "coveragetest/coveragetest_blackbox_filter.c"
    "${PROJECT_SOURCE_DIR}/fsw/src/blackbox_filter.c"
)
add_cfe_coverage_dependency(blackbox filter blackbox_lib)
