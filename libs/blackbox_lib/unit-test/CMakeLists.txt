include_directories(${PROJECT_SOURCE_DIR}/fsw/src)

# (18.2) The test program is the test file plus the very source file it tests,
# compiled together. cFS replaces every call the library makes to OSAL or cFE
# with a stub, so nothing real runs and we decide what each call returns.
add_cfe_coverage_test(blackbox_lib ALL
    "coveragetest/coveragetest_blackbox_lib.c"
    "${BLACKBOX_LIB_SOURCE_DIR}/fsw/src/blackbox_lib.c"
)
