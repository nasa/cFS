project(BLACKBOX_APP C)

# (2.1) One .c file for now. We will add more as the app grows.
add_cfe_app(blackbox fsw/src/blackbox_app.c)

target_include_directories(blackbox PUBLIC fsw/inc)

# (2.2) We will call into our own library, so tell the build that the app
# depends on it. Without this line the app may be built before the library.
add_cfe_app_dependency(blackbox blackbox_lib)
