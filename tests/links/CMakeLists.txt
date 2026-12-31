# What the finished programs load, read from the programs themselves: the headless ones no Qt Gui or
# Widgets, the hook no Qt at all, and only the collector Qt HTTP Server. More tests see that the check
# does fail when it should.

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
    list(FILTER links INCLUDE REGEX "^(Qt6::(${gui})|highraven_look|highraven_platform_gui|highraven_dialogs|highraven_tray|highraven_ui)$")
    if(links)
        message(FATAL_ERROR "${target} must run with no display, but links ${links}")
    endif()
endforeach()
