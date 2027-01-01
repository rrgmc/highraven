# cmake -DFOLDER=<folder> -DSOURCE=<src> -DALLOWED=<regex of folders in src> -P this
# Fails when a file in the folder includes a header of High Raven from another folder of src, which
# every library can: they all have src as their include folder.
cmake_minimum_required(VERSION 3.25)

file(GLOB_RECURSE files RELATIVE "${FOLDER}" "${FOLDER}/*")
list(FILTER files EXCLUDE REGEX "(^|/)(CMakeLists\\.txt|\\.DS_Store)$")
if(NOT files)
    message(FATAL_ERROR "No files found in ${FOLDER}")
endif()

set(found)
set(count 0)
foreach(file IN LISTS files)
    file(READ "${FOLDER}/${file}" text)
    string(REGEX MATCHALL "\n[ \t]*#[ \t]*(include|import)[ \t]*[\"<][^\">\n]+" includes "\n${text}")
    foreach(include IN LISTS includes)
        math(EXPR count "${count} + 1")
        string(REGEX REPLACE "^.*([\"<])(.+)$" "\\1" mark "${include}")
        string(REGEX REPLACE "^.*[\"<](.+)$" "\\1" header "${include}")
        if(header MATCHES "^(${ALLOWED})/" AND NOT header MATCHES "(^|/)\\.\\.(/|$)")
            continue()
        endif()
        # A file of the same folder, as the example has them.
        if(mark STREQUAL "\"" AND NOT header MATCHES "/" AND EXISTS "${FOLDER}/${header}")
            continue()
        endif()
        # In angle brackets are those of Qt and the system too. The generated ones are in highraven/.
        if(mark STREQUAL "\"" OR header MATCHES "^highraven/" OR EXISTS "${SOURCE}/${header}")
            list(APPEND found "${file} includes ${header}")
        endif()
    endforeach()
endforeach()
if(count EQUAL 0)
    message(FATAL_ERROR "No includes found in ${FOLDER}: the check cannot read its files.")
endif()

list(LENGTH files number)
message(STATUS "${FOLDER}: ${count} includes in ${number} files")
if(found)
    list(JOIN found "\n  " found)
    message(FATAL_ERROR "Forbidden:\n  ${found}")
endif()
