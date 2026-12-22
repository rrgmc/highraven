# Read by the build of scripts/clang-check.cmake, whose files are compiled and never linked or run.
# A test waits here for the programs that it starts, and to compile the test Ninja would first build
# all of them.
function(add_dependencies)
endfunction()
