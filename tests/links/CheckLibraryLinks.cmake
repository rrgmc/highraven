# cmake -DLIBRARY=<name> "-DLINKS=<names, separated by spaces>" -DALLOWED=<regex> -P this
# Fails when the library links something that is not allowed.
cmake_minimum_required(VERSION 3.25)

separate_arguments(links UNIX_COMMAND "${LINKS}")
if(NOT "Qt6::Widgets" IN_LIST links)
    message(FATAL_ERROR "The libraries of ${LIBRARY} could not be read: ${LINKS}")
endif()

message(STATUS "${LIBRARY} links ${LINKS}")
list(FILTER links EXCLUDE REGEX "^(${ALLOWED})$")
if(links)
    list(TRANSFORM links PREPEND "${LIBRARY} links ")
    list(JOIN links "\n  " links)
    message(FATAL_ERROR "Forbidden:\n  ${links}")
endif()
