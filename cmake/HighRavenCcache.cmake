# On macOS, compiles through ccache when it is installed (brew install ccache), so that a new build
# folder or worktree takes what another one has compiled already. The container of `task linux` and CI
# name their own in the environment, which wins. -DHIGHRAVEN_CCACHE=OFF does without.

option(HIGHRAVEN_CCACHE "Compile through ccache on macOS, when it is installed" ON)
if(NOT APPLE OR NOT HIGHRAVEN_CCACHE OR CMAKE_CXX_COMPILER_LAUNCHER)
    return()
endif()

find_program(HIGHRAVEN_CCACHE_PROGRAM ccache)
if(NOT HIGHRAVEN_CCACHE_PROGRAM)
    return()
endif()
execute_process(COMMAND ${HIGHRAVEN_CCACHE_PROGRAM} --version OUTPUT_VARIABLE highraven_ccache_version)
if(NOT highraven_ccache_version MATCHES "ccache version ([0-9.]+)" OR CMAKE_MATCH_1 VERSION_LESS 4.8)
    message(STATUS "ccache is not used: it has to be 4.8 or newer")
    return()
endif()

# With the base folder, paths in it count from the build folder on, so they are the same in every
# worktree. Builds with debug information still have a cache for each: they name their folder.
set(highraven_launcher ${HIGHRAVEN_CCACHE_PROGRAM} base_dir=${CMAKE_SOURCE_DIR})
set(CMAKE_CXX_COMPILER_LAUNCHER ${highraven_launcher})
set(CMAKE_OBJCXX_COMPILER_LAUNCHER ${highraven_launcher})
message(STATUS "Compiling through ccache ${CMAKE_MATCH_1}")
