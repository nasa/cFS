project(BLACKBOX_APP C)

# (2.1) We started with one .c file, and (8.1) the commands got their own.
# Every .c file of the app has to be listed here. A file that is not listed
# is never compiled, and the first sign is a linker error about a function
# that "does not exist" although you can see it.
add_cfe_app(blackbox fsw/src/blackbox_app.c fsw/src/blackbox_cmds.c fsw/src/blackbox_filter.c fsw/src/blackbox_save.c)

target_include_directories(blackbox PUBLIC fsw/inc)

# (2.2) We will call into our own library, so tell the build that the app
# depends on it. Without this line the app may be built before the library.
add_cfe_app_dependency(blackbox blackbox_lib)

# (11.1) Turns fsw/tables/blackbox_tbl.c into blackbox_config.tbl and installs it with the app.
add_cfe_tables(blackbox fsw/tables/blackbox_tbl.c fsw/tables/blackbox_tbl_errors.c)

# (19.1) Unit tests for the app live in unit-test/, switched on the same way.
if (ENABLE_UNIT_TESTS)
  add_subdirectory(unit-test)
endif (ENABLE_UNIT_TESTS)
