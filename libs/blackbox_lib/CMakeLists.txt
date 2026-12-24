project(BLACKBOX_LIB C)

# (1.1) A cFS library is built exactly like an app, which is why the command
# is called add_cfe_app. The only difference is how we start it later.
add_cfe_app(blackbox_lib fsw/src/blackbox_lib.c)

# (1.2) Anything in public_inc is what other apps may include. Keep this
# folder small, it is the promise we make to everyone who uses the library.
target_include_directories(blackbox_lib PUBLIC fsw/public_inc)

# (18.1) Same pattern as every cFS module: when unit tests are switched on,
# build the tests that live next to the code.
if (ENABLE_UNIT_TESTS)
  add_subdirectory(ut-stubs)
  add_subdirectory(unit-test)
endif (ENABLE_UNIT_TESTS)
