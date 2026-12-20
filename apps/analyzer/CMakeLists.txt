project(ANALYZER_APP C)

# (D1.1) The same recipe as Black Box: one add_cfe_app line. The Rust part
# joins in later, and this file is where it will happen.
add_cfe_app(analyzer fsw/src/analyzer_app.c)

# (D1.2) Whenever a CMakeLists.txt or a file list changes, run
#   make native_std.prep
# before the next make. Without it the build keeps using the list it made last
# time, and a new file is "missing" even though you can see it.

target_include_directories(analyzer PUBLIC fsw/inc)

# (D1.3) We will read Black Box's records, so we depend on its library.
add_cfe_app_dependency(analyzer blackbox_lib)
