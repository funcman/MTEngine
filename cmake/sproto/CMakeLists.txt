# Wrapper for 3rd/sproto, which ships no upstream CMake support.
enable_language(C)

add_library(sproto STATIC "${PROJECT_SOURCE_DIR}/3rd/sproto/sproto.c")

target_include_directories(sproto PUBLIC "${PROJECT_SOURCE_DIR}/3rd/sproto")
