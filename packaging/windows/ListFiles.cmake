# Run by CPack once the files are gathered: writes files.nsh, with which the uninstaller takes away
# exactly what the setup brought. Never a whole folder, which may have the user's files in it.

cmake_minimum_required(VERSION 3.25)

file(GLOB_RECURSE files LIST_DIRECTORIES false
    RELATIVE ${CPACK_TEMPORARY_DIRECTORY} ${CPACK_TEMPORARY_DIRECTORY}/*)
if(NOT "highraven-hook.exe" IN_LIST files)
    message(FATAL_ERROR "The files to pack are not in ${CPACK_TEMPORARY_DIRECTORY}")
endif()

set(text "; Written by packaging/windows/ListFiles.cmake.\n")
string(APPEND text "; The hook is not here: an upgrade never takes it away.\n!macro DeleteFiles\n")
set(folders)
set(bytes 0)
foreach(file IN LISTS files)
    file(SIZE ${CPACK_TEMPORARY_DIRECTORY}/${file} size)
    math(EXPR bytes "${bytes} + ${size}")
    get_filename_component(folder ${file} DIRECTORY)
    while(NOT folder STREQUAL "")
        list(APPEND folders ${folder})
        get_filename_component(folder ${folder} DIRECTORY)
    endwhile()
    if(NOT file STREQUAL "highraven-hook.exe")
        file(TO_NATIVE_PATH ${file} native)
        string(APPEND text "  Delete \"$INSTDIR\\${native}\"\n")
    endif()
endforeach()
list(REMOVE_DUPLICATES folders)
list(SORT folders ORDER DESCENDING) # the inner ones first
foreach(folder IN LISTS folders)
    file(TO_NATIVE_PATH ${folder} native)
    string(APPEND text "  RMDir \"$INSTDIR\\${native}\"\n")
endforeach()
math(EXPR kilobytes "${bytes} / 1024")
string(APPEND text "!macroend\n!define SIZE_KB ${kilobytes}\n")
file(WRITE ${CPACK_TOPLEVEL_DIRECTORY}/files.nsh "${text}")
