# The functions that make every library, program and test, so that all get the same options.

option(HIGHRAVEN_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
# Works with gcc too, but the container of `task linux` has ccache, which serves files best without
# them, and a build without them finds a file that forgets an include. Not tried on macOS.
option(HIGHRAVEN_PRECOMPILE "Compile with precompiled Qt and standard headers" ${WIN32})
set(HIGHRAVEN_SANITIZE "" CACHE STRING "Sanitizers for gcc and clang: address,undefined or thread")
set(HIGHRAVEN_TEST_TIME_SCALE "" CACHE STRING
    "A whole number that multiplies the time each test may take and its waits; empty: 5 with the \
thread sanitizer, else 1")

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include(CheckCXXCompilerFlag)
    check_cxx_compiler_flag(-fstack-clash-protection HIGHRAVEN_HAS_STACK_CLASH) # not every processor
endif()

# What makes a mistake with memory harder to use for an attack, where it is not the default. Qt's own
# libraries are built for the same. On macOS the rest is the default.
function(highraven_harden target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /guard:cf)
        target_link_options(${target} PRIVATE /guard:cf /CETCOMPAT)
        return()
    endif()
    target_compile_options(${target} PRIVATE -fstack-protector-strong)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
        return()
    endif()
    if(HIGHRAVEN_HAS_STACK_CLASH)
        target_compile_options(${target} PRIVATE -fstack-clash-protection)
    endif()
    target_link_options(${target} PRIVATE LINKER:-z,relro,-z,now)
    # It needs optimization, and hides calls from the sanitizers. Some distributions have it on by
    # themselves, and a second value would be a warning. One in the flags of who builds stays.
    if(NOT HIGHRAVEN_SANITIZE AND NOT CMAKE_CXX_FLAGS MATCHES "_FORTIFY_SOURCE")
        set(level 3)
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 12)
            set(level 2) # glibc warns of a higher one
        endif()
        target_compile_options(${target} PRIVATE
            "$<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:-U_FORTIFY_SOURCE;-D_FORTIFY_SOURCE=${level}>")
    endif()
endfunction()

# The sanitizers of HIGHRAVEN_SANITIZE, when there are any.
function(highraven_sanitize target)
    if(NOT HIGHRAVEN_SANITIZE)
        return()
    endif()
    target_compile_options(${target} PRIVATE
        -fsanitize=${HIGHRAVEN_SANITIZE} -fno-omit-frame-pointer -fno-sanitize-recover=all)
    # Functions and lines are all that the reports use. With the types and variables too, the
    # test programs fill the disk of a runner.
    target_compile_options(${target} PRIVATE -g1)
    target_link_options(${target} PRIVATE -fsanitize=${HIGHRAVEN_SANITIZE})
    # With this sanitizer gcc 14 takes an empty std::optional for one whose value is read, even
    # right after a check. The builds without it still have the warning.
    if(HIGHRAVEN_SANITIZE MATCHES "thread" AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(${target} PRIVATE -Wno-maybe-uninitialized)
    endif()
endfunction()

function(highraven_compile_options target)
    highraven_harden(${target})
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8 /permissive-)
        target_compile_definitions(${target} PRIVATE
            UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic $<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>)
    endif()
    if(HIGHRAVEN_WARNINGS_AS_ERRORS)
        set_target_properties(${target} PROPERTIES COMPILE_WARNING_AS_ERROR ON)
    endif()
    highraven_sanitize(${target})
endfunction()

# highraven_add_library(<target> <sources>...)
# A static library. Headers are included from src/: "platform/core/AppPaths.h".
function(highraven_add_library target)
    add_library(${target} STATIC ${ARGN})
    target_include_directories(${target} PUBLIC ${PROJECT_SOURCE_DIR}/src)
    highraven_compile_options(${target})
endfunction()

# highraven_windows_resources(<target> [ICON <file>] [DESCRIPTION <text>])
# On Windows, the program's icon and its version, whose description Windows shows in place of the
# file name: in the firewall's prompt and rules, the task manager and the file's properties.
function(highraven_windows_resources target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "ICON;DESCRIPTION" "")
    if(NOT WIN32 OR (NOT arg_ICON AND NOT arg_DESCRIPTION))
        return()
    endif()
    set(script ${CMAKE_CURRENT_BINARY_DIR}/${target}.rc)
    set(text "")
    if(arg_ICON)
        string(APPEND text "IDI_ICON1 ICON \"${arg_ICON}\"\n")
        set_source_files_properties(${script} PROPERTIES OBJECT_DEPENDS ${arg_ICON})
    endif()
    if(arg_DESCRIPTION)
        string(REPLACE "." "," numbers "${PROJECT_VERSION}.0")
        string(APPEND text "#include <winver.h>
VS_VERSION_INFO VERSIONINFO
FILEVERSION ${numbers}
PRODUCTVERSION ${numbers}
FILEOS VOS_NT_WINDOWS32
FILETYPE VFT_APP
BEGIN
    BLOCK \"StringFileInfo\"
    BEGIN
        BLOCK \"040904b0\"
        BEGIN
            VALUE \"CompanyName\", \"${HIGHRAVEN_VENDOR}\"
            VALUE \"FileDescription\", \"${arg_DESCRIPTION}\"
            VALUE \"FileVersion\", \"${PROJECT_VERSION}\"
            VALUE \"InternalName\", \"${target}\"
            VALUE \"LegalCopyright\", \"${HIGHRAVEN_VENDOR}\"
            VALUE \"OriginalFilename\", \"${target}.exe\"
            VALUE \"ProductName\", \"High Raven\"
            VALUE \"ProductVersion\", \"${PROJECT_VERSION}\"
        END
    END
    BLOCK \"VarFileInfo\"
    BEGIN
        VALUE \"Translation\", 0x409, 1200
    END
END
")
    endif()
    file(CONFIGURE OUTPUT ${script} CONTENT "${text}" @ONLY)
    target_sources(${target} PRIVATE ${script})
endfunction()

# highraven_add_program(<target> [GUI | BACKGROUND] [DESCRIPTION <text>] SOURCES <sources>...
#                       LIBRARIES <libraries>...)
# One of the Qt programs. GUI ones have no console on Windows and are a bundle on macOS; BACKGROUND
# ones are GUI ones without a Dock icon (the tray programs). The programs that are installed have a
# DESCRIPTION (highraven_windows_resources).
function(highraven_add_program target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "GUI;BACKGROUND" "DESCRIPTION" "SOURCES;LIBRARIES")
    set(icon "")
    qt_add_executable(${target} ${arg_SOURCES})
    target_link_libraries(${target} PRIVATE ${arg_LIBRARIES})
    highraven_compile_options(${target})
    if(arg_GUI OR arg_BACKGROUND)
        string(REPLACE "-" "." identifier "${target}")
        if(arg_BACKGROUND)
            set(HIGHRAVEN_BUNDLE_BACKGROUND true)
        else()
            set(HIGHRAVEN_BUNDLE_BACKGROUND false)
        endif()
        configure_file(${PROJECT_SOURCE_DIR}/cmake/Info.plist.in
            ${CMAKE_CURRENT_BINARY_DIR}/Info.plist.in @ONLY)
        set_target_properties(${target} PROPERTIES
            WIN32_EXECUTABLE ON
            MACOSX_BUNDLE ON
            MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_BINARY_DIR}/Info.plist.in
            MACOSX_BUNDLE_GUI_IDENTIFIER com.rangelreale.${identifier}
            MACOSX_BUNDLE_ICON_FILE ${target}.icns
            MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
            MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
        # The icon has the name of the program. The target `highraven_icons` makes it (tools/icons).
        if(WIN32)
            set(icon ${PROJECT_SOURCE_DIR}/resources/${target}.ico)
        elseif(APPLE)
            set(icon ${PROJECT_SOURCE_DIR}/resources/${target}.icns)
            target_sources(${target} PRIVATE ${icon})
            set_source_files_properties(${icon} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
        endif()
        # The linker signs the program alone, under its file name. Notifications need the bundle
        # signed as a whole, with its own identifier (docs/platforms.md, "Notifications").
        if(APPLE)
            add_custom_command(TARGET ${target} POST_BUILD
                COMMAND /usr/bin/codesign --force --sign - "$<TARGET_BUNDLE_DIR:${target}>"
                VERBATIM)
        endif()
    endif()
    highraven_windows_resources(${target} ICON "${icon}" DESCRIPTION "${arg_DESCRIPTION}")
endfunction()

# highraven_test_environment(<test> [<limit>])
# What a test needs to find Qt, show no window, and stay out of the user's own home folder and
# system settings. `limit` is ctest's for the whole test, in seconds before scaling: 120 if not given.
function(highraven_test_environment test)
    set(home ${CMAKE_BINARY_DIR}/test-home/${test})
    file(MAKE_DIRECTORY ${home})
    set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen"
        "QT_PLUGIN_PATH=${HIGHRAVEN_QT_DIR}/plugins"
        "HIGHRAVEN_NO_SYSTEM=1" # no notification, logon entry or registry, whatever a test does
        "HOME=${home}"
        "USERPROFILE=${home}")
    if(WIN32)
        set_property(TEST ${test} APPEND PROPERTY
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${HIGHRAVEN_QT_DIR}/bin")
        # Offscreen, Qt finds no font of Windows by itself. Each letter is then a wide box, and no
        # text has the room that it has for a user. Not the whole folder, which takes long to read.
        set(fonts ${CMAKE_BINARY_DIR}/test-fonts)
        file(TO_CMAKE_PATH "$ENV{SystemRoot}/Fonts" system_fonts)
        foreach(font segoeui segoeuib segoeuii consola)
            if(EXISTS ${system_fonts}/${font}.ttf AND NOT EXISTS ${fonts}/${font}.ttf)
                file(COPY ${system_fonts}/${font}.ttf DESTINATION ${fonts})
            endif()
        endforeach()
        set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT "QT_QPA_FONTDIR=${fonts}")
    endif()
    # ctest's limit for the whole test, which the test is told so that its waits end before it
    # (tests/support/TestLimits.h), and the scale of the limits of those waits.
    set(scale ${HIGHRAVEN_TEST_TIME_SCALE})
    if(NOT scale)
        # With the thread sanitizer every Qt program takes 2 s to start on macOS, and some tests
        # start dozens.
        if(HIGHRAVEN_SANITIZE MATCHES "thread")
            set(scale 5)
        else()
            set(scale 1)
        endif()
    endif()
    set(limit 120)
    if(ARGC GREATER 1)
        set(limit ${ARGV1})
    endif()
    math(EXPR limit "${limit} * ${scale}")
    set_tests_properties(${test} PROPERTIES TIMEOUT ${limit})
    set_property(TEST ${test} APPEND PROPERTY ENVIRONMENT
        "HIGHRAVEN_TEST_LIMIT=${limit}" "HIGHRAVEN_TEST_TIME_SCALE=${scale}")
endfunction()

# highraven_add_test(<test> [LIMIT <seconds>] [PACE <times>] [COST <seconds>] [PARTS <number>]
#                    [PROCESSORS <number>] [LABELS <label>...]
#                    SOURCES <sources>... LIBRARIES <libraries>...)
# A Qt Test program, run by ctest. LIMIT is ctest's limit for it (highraven_test_environment). PACE
# makes the pauses of our programs, which it cannot set, that many times shorter
# (platform/core/Pace.h). COST is about how long a slow one takes: a new build folder has no times
# yet, so ctest would start it among the last ones, and then wait for it alone. PARTS runs its
# functions as that many tests side by side, <test>_1 and so on (support/TestParts.h). PROCESSORS
# reserves that many slots in parallel ctest runs. Only for a test that is much faster alone: slots
# become free one at a time and go to other tests, so ctest starts it among the last ones, unless its
# COST puts it at the very start. LABELS tags the test for ctest -L (defaults to "fast").
function(highraven_add_test test)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "LIMIT;PACE;COST;PARTS;PROCESSORS"
        "LABELS;SOURCES;LIBRARIES")
    qt_add_executable(${test} ${arg_SOURCES})
    target_link_libraries(${test} PRIVATE ${arg_LIBRARIES} highraven_test_limits Qt6::Test)
    # For support/Wait.h, which every test that waits includes in place of <QTest>, and the limits
    # of its waits.
    target_include_directories(${test} PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    # Two macros with the folders of each test, which no two tests could share a precompiled header
    # with. Without them QFINDTESTDATA fails under ccache: give a test its folder in a macro of its own.
    set_target_properties(${test} PROPERTIES QT_SKIP_DEFAULT_TESTCASE_DIRS ON)
    highraven_compile_options(${test})
    # TAP: the plain logger prints nothing to a pipe on Windows.
    set(names ${test})
    if(arg_PARTS)
        set(names)
        foreach(part RANGE 1 ${arg_PARTS})
            list(APPEND names ${test}_${part})
        endforeach()
    endif()
    set(part 0)
    foreach(name IN LISTS names)
        math(EXPR part "${part} + 1")
        add_test(NAME ${name} COMMAND ${test} -o -,tap)
        highraven_test_environment(${name} ${arg_LIMIT})
        if(arg_PARTS)
            set_property(TEST ${name} APPEND PROPERTY
                ENVIRONMENT "HIGHRAVEN_TEST_PART=${part}/${arg_PARTS}")
        endif()
        if(arg_PACE)
            set_property(TEST ${name} APPEND PROPERTY ENVIRONMENT "HIGHRAVEN_TEST_PACE=${arg_PACE}")
        endif()
        if(arg_COST)
            set_tests_properties(${name} PROPERTIES COST ${arg_COST})
        endif()
        if(arg_PROCESSORS)
            set_tests_properties(${name} PROPERTIES PROCESSORS ${arg_PROCESSORS})
        endif()
        if(arg_LABELS)
            set_tests_properties(${name} PROPERTIES LABELS "${arg_LABELS}")
        else()
            set_tests_properties(${name} PROPERTIES LABELS "fast")
        endif()
    endforeach()
endfunction()
