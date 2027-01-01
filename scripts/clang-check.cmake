# task clang-check: compiles with clang-cl what changed since origin/master, and every file that
# includes it, to find on Windows what else only CI's Linux and macOS jobs report. No link, no test.
#
#   cmake [-DALL=ON] [-DBASE=origin/master] [-DJOBS=6] -P scripts/clang-check.cmake
#
# CLANG_CL in the environment names the compiler when it is not in its usual place.
cmake_minimum_required(VERSION 3.25)

cmake_path(GET CMAKE_CURRENT_LIST_DIR PARENT_PATH root)
set(build ${root}/build/windows-clang)
if(NOT BASE)
    set(BASE origin/master)
endif()
if(NOT JOBS)
    set(JOBS 6)
endif()

function(git result)
    execute_process(COMMAND git ${ARGN} WORKING_DIRECTORY ${root}
        OUTPUT_VARIABLE output OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    string(REPLACE "\n" ";" output "${output}")
    set(${result} ${output} PARENT_SCOPE)
endfunction()

# --- the tools
if(NOT CMAKE_HOST_WIN32)
    message(FATAL_ERROR "This is for Windows: the usual build has these warnings on the others.")
endif()
set(clang $ENV{CLANG_CL})
if(NOT clang)
    find_program(clang_cl clang-cl PATHS "$ENV{ProgramFiles}/LLVM/bin" NO_CACHE)
    set(clang ${clang_cl})
endif()
if(NOT EXISTS "${clang}")
    message(FATAL_ERROR "clang-cl was not found. Install LLVM (winget install LLVM.LLVM), or set "
        "CLANG_CL to the program.")
endif()
find_program(ninja ninja NO_CACHE)
if(NOT ninja)
    message(FATAL_ERROR "ninja was not found. Install it (winget install Ninja-build.Ninja).")
endif()
cmake_path(GET clang PARENT_PATH llvm)

# --- what changed
git(base merge-base ${BASE} HEAD)
git(changed diff --name-only --diff-filter=d ${base})
git(untracked ls-files --others --exclude-standard)
list(APPEND changed ${untracked})
set(affected ${changed})
list(FILTER affected INCLUDE REGEX "^(src|apps|tests|examples)/.*\\.(h|cpp)$")
list(FILTER changed INCLUDE REGEX "^cmake/|^CMakePresets\\.json$|^scripts/clang-check")
if(changed AND NOT ALL)
    message(STATUS "The build's settings changed too. To check every file: task clang-check -- -DALL=ON")
endif()
if(NOT ALL AND NOT affected)
    message(STATUS "No C++ file changed since ${BASE}.")
    return()
endif()

if(NOT ALL)
    # Who includes whom. An include counts for every file of that name in any folder, so this can take
    # a file too many, never one too few.
    git(files ls-files --cached --others --exclude-standard -- src/*.h src/*.cpp apps/*.h apps/*.cpp
        tests/*.h tests/*.cpp examples/*.h examples/*.cpp)
    foreach(file IN LISTS files)
        if(NOT EXISTS ${root}/${file})
            continue()
        endif()
        file(STRINGS ${root}/${file} lines REGEX "^[ \t]*#[ \t]*include[ \t]*[\"<][^\">]*\\.h[\">]")
        foreach(line IN LISTS lines)
            string(REGEX REPLACE "^[^\"<]*[\"<]([^\">]*)[\">].*$" "\\1" name "${line}")
            cmake_path(GET name FILENAME name)
            list(APPEND users_${name} ${file})
        endforeach()
    endforeach()
    set(pending ${affected})
    while(pending)
        list(POP_FRONT pending file)
        if(NOT file MATCHES "\\.h$")
            continue()
        endif()
        cmake_path(GET file FILENAME name)
        foreach(user IN LISTS users_${name})
            if(NOT user IN_LIST affected)
                list(APPEND affected ${user})
                list(APPEND pending ${user})
            endif()
        endforeach()
    endwhile()
endif()

# --- the build folder. Its settings are here and not a preset: CI builds every system when the presets
# change.
execute_process(COMMAND ${CMAKE_COMMAND} --preset windows-ninja -B ${build} -G Ninja --log-level=WARNING --no-warn-unused-cli
        -DCMAKE_BUILD_TYPE=Release
        -DCMAKE_CXX_FLAGS_RELEASE=/Od
        -DCMAKE_PROJECT_INCLUDE=${root}/scripts/clang-check-project.cmake
        -DHIGHRAVEN_PRECOMPILE=OFF
        -DHIGHRAVEN_IMPORTS_TOOL=unused
        -DCMAKE_MAKE_PROGRAM=${ninja}
        -DCMAKE_C_COMPILER=${clang}
        -DCMAKE_CXX_COMPILER=${clang}
        -DCMAKE_RC_COMPILER=${llvm}/llvm-rc.exe
        -DCMAKE_MT=${llvm}/llvm-mt.exe
    WORKING_DIRECTORY ${root} OUTPUT_QUIET COMMAND_ERROR_IS_FATAL ANY)

# The affected headers that moc makes something of, by which it is compiled on its own.
set(moc_headers)
foreach(file IN LISTS affected)
    if(file MATCHES "\\.h$")
        file(STRINGS ${root}/${file} macros REGEX "Q_(OBJECT|GADGET|NAMESPACE)" LIMIT_COUNT 1)
        if(macros)
            list(APPEND moc_headers ${file})
        endif()
    endif()
endforeach()

# --- the object files of those sources: <folder>/CMakeFiles/<target>.dir/<source>.obj
execute_process(COMMAND ${ninja} -C ${build} -t targets all
    OUTPUT_VARIABLE targets COMMAND_ERROR_IS_FATAL ANY)
string(REGEX MATCHALL "[^\n]+\\.cpp\\.obj: CXX_COMPILER" targets "${targets}")
set(objects)
foreach(target IN LISTS targets)
    string(REGEX REPLACE ": CXX_COMPILER$" "" object "${target}")
    string(REPLACE "\\" "/" object "${object}")
    if(NOT object MATCHES "^((src|apps|tests|examples)/.*)/CMakeFiles/[^/]+\\.dir/(.*)\\.obj$")
        continue() # another project's
    endif()
    set(folder ${CMAKE_MATCH_1})
    string(REPLACE "__/" "../" source "${folder}/${CMAKE_MATCH_3}")
    cmake_path(NORMAL_PATH source)
    if(ALL OR source IN_LIST affected)
        list(APPEND objects ${object})
    elseif(source MATCHES "/mocs_compilation\\.cpp$")
        foreach(file IN LISTS moc_headers)
            if(file MATCHES "^${folder}/")
                list(APPEND objects ${object})
                break()
            endif()
        endforeach()
    endif()
endforeach()
list(LENGTH objects count)
message(STATUS "Compiling ${count} source file(s) with clang-cl, ${JOBS} at once")
if(count EQUAL 0)
    return()
endif()

# CMake lets the steps of moc wait for the libraries that a target links, which moc does not need, and
# Ninja would first build them all: so a copy of its file without them. The object files are named
# in it, as they are too many for a command line.
file(READ ${build}/build.ninja rules)
set(waits "\nbuild [^\n]*_autogen[^\n]*: (phony|CUSTOM_COMMAND) [^\n]*\\.lib[^\n]*(\n  [^\n]*)*")
string(REGEX MATCHALL "${waits}" edges "${rules}")
string(REGEX REPLACE "${waits}" "" rules "${rules}")
foreach(edge IN LISTS edges)
    string(REGEX REPLACE " [^ \n]+\\.lib" "" edge "${edge}")
    string(APPEND rules "${edge}\n")
endforeach()
list(JOIN objects " $\n  " objects)
file(WRITE ${build}/check.ninja "${rules}\nbuild clang_check: phony $\n  ${objects}\n")
if(DRY_RUN)
    return()
endif()
execute_process(COMMAND ${ninja} -C ${build} -f check.ninja -k 0 -j ${JOBS} clang_check
    RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "clang-cl found errors: see above.")
endif()
message(STATUS "clang-cl found nothing.")
