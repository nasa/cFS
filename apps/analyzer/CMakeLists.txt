project(ANALYZER_APP C)

# (D1.1) The same recipe as Black Box: one add_cfe_app line. The Rust part
# joins in later, and this file is where it will happen.
add_cfe_app(analyzer fsw/src/analyzer_app.c fsw/src/analyzer_cmds.c fsw/src/analyzer_rules.c fsw/src/analyzer_watch.c)

# (D1.2) Whenever a CMakeLists.txt or a file list changes, run
#   make native_std.prep
# before the next make. Without it the build keeps using the list it made last
# time, and a new file is "missing" even though you can see it.

# (D10.1) We read Black Box's housekeeping packet, so we need its message
# definitions. Reaching into a neighbour's folder is fine inside one mission,
# and a library would be the tidier place for them if there were more users.
target_include_directories(analyzer PUBLIC fsw/inc ${CMAKE_CURRENT_SOURCE_DIR}/../blackbox/fsw/inc)

# (D2.1) cargo builds the Rust part into a static library. CMake does not know
# Rust, so we run cargo ourselves and then link the result like any other
# library. The target is always out of date on purpose: cargo decides what
# needs rebuilding, and doing nothing is fast. "cargo" must be on the PATH of
# the shell you run make from, or this step fails with "cargo: not found".
# --locked refuses to change Cargo.lock, so everybody builds the same versions.
# The library is built for this computer. A real flight build for another
# processor would add --target and a matching C compiler, which is beyond us.
set(ANALYZER_RUST_DIR ${CMAKE_CURRENT_SOURCE_DIR}/rust)
set(ANALYZER_RUST_OUT ${CMAKE_CURRENT_BINARY_DIR}/cargo)
set(ANALYZER_RUST_LIB ${ANALYZER_RUST_OUT}/release/libanalyzer_core.a)

add_custom_target(analyzer_rust
    COMMAND cargo build --release --locked
            --manifest-path ${ANALYZER_RUST_DIR}/Cargo.toml
            --target-dir ${ANALYZER_RUST_OUT}
            -p analyzer_core
    BYPRODUCTS ${ANALYZER_RUST_LIB}
    COMMENT "cargo build analyzer_core"
    VERBATIM)

add_dependencies(analyzer analyzer_rust)
target_link_libraries(analyzer ${ANALYZER_RUST_LIB})

# (D9.1) Turns the two fsw/tables files into analyzer_rules.tbl and
# analyzer_strict.tbl, installed next to the app.
add_cfe_tables(analyzer fsw/tables/analyzer_tbl.c fsw/tables/analyzer_tbl_strict.c)

# (D1.3) We will read Black Box's records, so we depend on its library.
add_cfe_app_dependency(analyzer blackbox_lib)
