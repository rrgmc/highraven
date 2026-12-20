# Precompiled headers: most of the time of a clean build goes to parsing the same Qt headers again in
# every file. The targets that see the same modules of this list share one HighRavenPrecompiled.h,
# which includes headers of these modules only. Each takes 300 MB of the build folder, so do not add a
# module lightly. Qt's headers ask which of them are there: QTEST_MAIN makes a QApplication only
# with Widgets. So targets that differ in them must never share.
# A target without Qt, such as the hook, gets none.
set(highraven_precompiled_modules Core Gui Network Test Widgets)

# Which of these modules a target sees, through everything that it links.
function(highraven_qt_modules target result)
    set(seen)
    get_target_property(pending ${target} LINK_LIBRARIES)
    while(pending)
        list(POP_FRONT pending library)
        # A library behind LINK_ONLY is no target by that name. Its headers are not seen.
        if(library IN_LIST seen OR NOT TARGET "${library}")
            continue()
        endif()
        list(APPEND seen ${library})
        get_target_property(libraries ${library} INTERFACE_LINK_LIBRARIES)
        if(libraries)
            list(APPEND pending ${libraries})
        endif()
    endwhile()
    set(modules)
    foreach(module IN LISTS highraven_precompiled_modules)
        if("Qt6::${module}" IN_LIST seen)
            list(APPEND modules ${module})
        endif()
    endforeach()
    set(${result} ${modules} PARENT_SCOPE)
endfunction()

# Every target of a folder and of the folders in it.
function(highraven_targets_below folder result)
    get_property(targets DIRECTORY ${folder} PROPERTY BUILDSYSTEM_TARGETS)
    get_property(folders DIRECTORY ${folder} PROPERTY SUBDIRECTORIES)
    foreach(below IN LISTS folders)
        highraven_targets_below(${below} more)
        list(APPEND targets ${more})
    endforeach()
    set(${result} ${targets} PARENT_SCOPE)
endfunction()

# With ccache, writes the checksum of a precompiled header beside it. ccache then reads that for each
# file that uses the header, instead of its 300 MB (CCACHE_PCH_EXTSUM, scripts/ci-ccache.ps1).
function(highraven_precompiled_checksum name)
    set(header ${CMAKE_CURRENT_BINARY_DIR}/CMakeFiles/${name}.dir/$<CONFIG>/cmake_pch.cxx.pch)
    add_custom_command(OUTPUT ${header}.sum
        COMMAND ${CMAKE_COMMAND} -E sha256sum ${header} > ${header}.sum
        DEPENDS $<TARGET_OBJECTS:${name}>
        VERBATIM)
    add_custom_target(${name}_sum DEPENDS ${header}.sum)
endfunction()

# Without its settings ccache stores no file that uses a precompiled header, and says so only in its
# statistics. In its depend mode it learns the headers of a file from what the compiler prints: if that
# is in another language, it sees no headers and serves old objects after one has changed. Before
# 4.14.4 it can also serve old objects after a macro of a precompiled header has changed.
function(highraven_check_ccache)
    execute_process(COMMAND ${CMAKE_CXX_COMPILER_LAUNCHER} --version OUTPUT_VARIABLE output)
    if(NOT output MATCHES "ccache version ([0-9.]+)" OR CMAKE_MATCH_1 VERSION_LESS 4.14.4)
        message(FATAL_ERROR "Precompiled headers need ccache 4.14.4 or newer, which "
            "scripts/ci-ccache.ps1 installs in CI. ${CMAKE_CXX_COMPILER_LAUNCHER} is "
            "\"${CMAKE_MATCH_1}\". Or configure with -DHIGHRAVEN_PRECOMPILE=OFF.")
    endif()
    foreach(setting CCACHE_PCH_EXTSUM CCACHE_DEPEND)
        if(NOT "$ENV{${setting}}" STREQUAL "true")
            message(FATAL_ERROR "ccache needs the settings of scripts/ci-ccache.ps1 for precompiled "
                "headers, and ${setting} is not set. Or configure with -DHIGHRAVEN_PRECOMPILE=OFF.")
        endif()
    endforeach()
    string(STRIP "${CMAKE_CXX_CL_SHOWINCLUDES_PREFIX}" prefix)
    if(NOT prefix STREQUAL "Note: including file:")
        message(FATAL_ERROR "ccache's depend mode needs the compiler's messages in English "
            "(VSLANG=1033). It prints \"${prefix}\" before the name of a header.")
    endif()
endfunction()

# highraven_precompile_headers()
# Called once, when every target exists.
function(highraven_precompile_headers)
    set(stub ${CMAKE_BINARY_DIR}/generated/precompiled.cpp)
    file(CONFIGURE OUTPUT ${stub} CONTENT "// Nothing: a target needs a source.\n")
    set(ccache OFF)
    if(MSVC AND CMAKE_GENERATOR MATCHES "Ninja" AND CMAKE_CXX_COMPILER_LAUNCHER MATCHES "ccache")
        set(ccache ON)
        highraven_check_ccache()
    endif()

    highraven_targets_below(${PROJECT_SOURCE_DIR} targets)
    foreach(target IN LISTS targets)
        get_target_property(type ${target} TYPE)
        if(NOT type MATCHES "^(STATIC_LIBRARY|EXECUTABLE)$")
            continue()
        endif()
        highraven_qt_modules(${target} modules)
        if(NOT modules)
            continue()
        endif()

        string(REPLACE ";" "_" name "highraven_precompiled_${modules}")
        string(TOLOWER "${name}" name)
        if(NOT TARGET ${name})
            add_library(${name} OBJECT ${stub})
            set_target_properties(${name} PROPERTIES
                AUTOMOC OFF
                QT_SKIP_DEFAULT_TESTCASE_DIRS ON) # as highraven_add_test does
            list(TRANSFORM modules PREPEND "Qt6::")
            target_link_libraries(${name} PRIVATE ${modules})
            highraven_compile_options(${name})
            target_precompile_headers(${name} PRIVATE
                ${PROJECT_SOURCE_DIR}/cmake/HighRavenPrecompiled.h)
            if(ccache)
                highraven_precompiled_checksum(${name})
            endif()
        endif()
        target_precompile_headers(${target} REUSE_FROM ${name})
        if(ccache)
            add_dependencies(${target} ${name}_sum)
        endif()

        # Only Windows compiles these, so no other system would find an include that they forget.
        get_target_property(sources ${target} SOURCES)
        get_target_property(folder ${target} SOURCE_DIR)
        list(FILTER sources INCLUDE REGEX "_windows\\.cpp$")
        foreach(source IN LISTS sources)
            cmake_path(ABSOLUTE_PATH source BASE_DIRECTORY ${folder})
            set_source_files_properties(${source} TARGET_DIRECTORY ${target}
                PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
        endforeach()
    endforeach()
endfunction()
