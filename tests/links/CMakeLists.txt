# What the finished programs load, read from the programs themselves: the headless ones no Qt Gui or
# Widgets, the hook no Qt at all, and only the collector Qt HTTP Server. More tests see that the check
# does fail when it should. At the end, the libraries that know nothing of High Raven.

if(WIN32)
    # Beside the compiler, whatever the generator.
    cmake_path(GET CMAKE_CXX_COMPILER PARENT_PATH compiler_folder)
    find_program(HIGHRAVEN_IMPORTS_TOOL dumpbin HINTS ${compiler_folder} REQUIRED)
elseif(APPLE)
    find_program(HIGHRAVEN_IMPORTS_TOOL otool REQUIRED)
else()
    find_program(HIGHRAVEN_IMPORTS_TOOL readelf REQUIRED)
endif()

# Qt libraries that draw, or that bring Qt Gui with them.
set(gui "Gui|Widgets|OpenGL|OpenGLWidgets|Svg|SvgWidgets|PrintSupport|Quick|Qml")

# check_links(<test> <program> <forbidden Qt modules> [FILES <forbidden files>] [FAILS_ON <module>])
function(check_links test program forbidden)
    cmake_parse_arguments(PARSE_ARGV 3 arg "" "FILES;FAILS_ON" "")
    add_test(NAME ${test} COMMAND ${CMAKE_COMMAND}
        "-DPROGRAM=$<TARGET_FILE:${program}>"
        "-DFORBIDDEN=${forbidden}"
        "-DFORBIDDEN_FILES=${arg_FILES}"
        "-DTOOL=${HIGHRAVEN_IMPORTS_TOOL}"
        "-DQT_DIR=${HIGHRAVEN_QT_DIR}"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/CheckLinks.cmake)
    if(arg_FAILS_ON)
        set_tests_properties(${test} PROPERTIES
            PASS_REGULAR_EXPRESSION "${program}[^\n]* loads Qt ${arg_FAILS_ON}")
    endif()
endfunction()


check_links(links_collector highraven-collector "${gui}")
# The hook's C runtime is inside it on Windows.
check_links(links_hook highraven-hook ".+" FILES "^(vcruntime|msvcp|ucrtbase|api-ms-win-crt)")
# Qt HTTP Server is under the GPLv3 alone, and so is every program that links it, as built
# (docs/design.md, "The license").
check_links(links_ui_license highraven "HttpServer")
check_links(links_tray_license highraven-collector-tray "HttpServer")
check_links(links_check_finds_http highraven-collector "HttpServer" FAILS_ON HttpServer)
check_links(links_check_finds_gui highraven "${gui}" FAILS_ON Gui)
check_links(links_check_finds_any_qt highraven-collector ".+" FAILS_ON Core)

# The linker drops a library that nothing calls yet, so look at what CMake was told as well.
function(collect_links target result)
    set(seen ${${result}})
    if(NOT TARGET ${target} OR target IN_LIST seen)
        return()
    endif()
    list(APPEND seen ${target})
    foreach(property LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
        get_target_property(libraries ${target} ${property})
        foreach(library IN LISTS libraries)
            string(REGEX REPLACE "^\\$<LINK_ONLY:(.+)>$" "\\1" library "${library}")
            collect_links("${library}" seen)
        endforeach()
    endforeach()
    set(${result} ${seen} PARENT_SCOPE)
endfunction()

foreach(target highraven-collector)
    set(links)
    collect_links(${target} links)
    if(NOT "Qt6::Core" IN_LIST links)
        message(FATAL_ERROR "${target}: its libraries could not be read")
    endif()
    list(FILTER links INCLUDE REGEX
        "^(Qt6::(${gui})|highraven_(look|dashboard|platform_gui|dialogs|tray|ui))$")
    if(links)
        message(FATAL_ERROR "${target} must run with no display, but links ${links}")
    endif()
endforeach()

# The dashboards and the look are for any app, so they reach nothing else of High Raven
# (docs/milestones.md, "M28 The dashboard as a library"). These are tests, and no errors of CMake,
# so that a case that must fail can run too.

# What a library names as its links, by itself and through other libraries of High Raven. A name
# that is no target counts too. What a Qt module brings with it does not.
function(collect_named_links target result)
    set(seen ${${result}})
    foreach(property LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
        get_target_property(libraries ${target} ${property})
        if(NOT libraries)
            continue()
        endif()
        foreach(library IN LISTS libraries)
            string(REGEX REPLACE "^\\$<LINK_ONLY:(.+)>$" "\\1" library "${library}")
            # Qt gives each program its plugins for permissions, each behind a condition.
            if(library IN_LIST seen OR library MATCHES "^\\$<.*:Qt6::[A-Za-z_]+>$")
                continue()
            endif()
            list(APPEND seen "${library}")
            if(library MATCHES "^highraven_" AND TARGET ${library})
                collect_named_links(${library} seen)
            endif()
        endforeach()
    endforeach()
    set(${result} ${seen} PARENT_SCOPE)
endfunction()

# check_library(<test> <library> <regex of what it may link> [FAILS_ON <library>])
function(check_library test library allowed)
    cmake_parse_arguments(PARSE_ARGV 3 arg "" "FAILS_ON" "")
    set(links)
    collect_named_links(${library} links)
    list(JOIN links " " links)
    string(REPLACE "$<" "<" links "${links}") # only to be read, not evaluated
    add_test(NAME ${test} COMMAND ${CMAKE_COMMAND}
        "-DLIBRARY=${library}"
        "-DLINKS=${links}"
        "-DALLOWED=${allowed}"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/CheckLibraryLinks.cmake)
    if(arg_FAILS_ON)
        set_tests_properties(${test} PROPERTIES
            PASS_REGULAR_EXPRESSION "Forbidden:.*${library} links ${arg_FAILS_ON}")
    endif()
endfunction()

check_library(links_look highraven_look "Qt6::[A-Za-z]+")
check_library(links_dashboard highraven_dashboard "Qt6::[A-Za-z]+|highraven_look")
# The example takes only the library, which brings the look and Qt (examples/dashboard).
check_library(links_dashboard_example highraven_dashboard_example
    "Qt6::[A-Za-z]+|highraven_(look|dashboard|dashboard_example_parts)")
check_library(links_check_finds_library highraven_ui "Qt6::[A-Za-z]+|highraven_look"
    FAILS_ON highraven_protocol)

# check_includes(<test> <folder> <regex of folders in src> [FAILS_WITH <regex>])
function(check_includes test folder allowed)
    cmake_parse_arguments(PARSE_ARGV 3 arg "" "FAILS_WITH" "")
    add_test(NAME ${test} COMMAND ${CMAKE_COMMAND}
        "-DFOLDER=${folder}"
        "-DSOURCE=${PROJECT_SOURCE_DIR}/src"
        "-DALLOWED=${allowed}"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/CheckIncludes.cmake)
    if(arg_FAILS_WITH)
        set_tests_properties(${test} PROPERTIES PASS_REGULAR_EXPRESSION "${arg_FAILS_WITH}")
    endif()
endfunction()

check_includes(includes_look ${PROJECT_SOURCE_DIR}/src/look "look")
check_includes(includes_dashboard ${PROJECT_SOURCE_DIR}/src/dashboard "dashboard|look")
check_includes(includes_dashboard_example ${PROJECT_SOURCE_DIR}/examples/dashboard "dashboard|look")
# It has to find all of these in Wrong.h, and nothing before them.
set(wrong "Forbidden:[^A-Za-z]*")
foreach(header dashboard/../ui/UiSettings.h ui/MainWindow.h highraven/Version.h protocol/Session.h
        NotInThisFolder.h)
    string(REPLACE "." "\\." header "${header}")
    string(APPEND wrong "Wrong\\.h includes ${header}[^A-Za-z]*")
endforeach()
check_includes(includes_check_finds_wrong ${CMAKE_CURRENT_SOURCE_DIR}/wrong_includes
    "dashboard|look" FAILS_WITH "${wrong}")
check_includes(includes_check_finds_no_files ${CMAKE_CURRENT_SOURCE_DIR}/no_such_folder "look"
    FAILS_WITH "No files found in")
