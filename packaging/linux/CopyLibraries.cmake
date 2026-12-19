# Run by `cmake --install`, once for each folder of cmake/HighRavenPackage_linux.cmake, which sets:
#   qt            the Qt that was built with
#   folder        the folder that has the programs
#   programs      the programs as they were built, which still find that Qt
#   plugin_names  the plugins of Qt that they need, such as tls/qopensslbackend
#   brings        a regular expression for the system's libraries that are copied too

set(plugins)
foreach(name IN LISTS plugin_names)
    cmake_path(GET name PARENT_PATH kind)
    cmake_path(GET name FILENAME name)
    file(INSTALL "${qt}/plugins/${kind}/lib${name}.so" DESTINATION "${folder}/plugins/${kind}"
        MESSAGE_NEVER)
    list(APPEND plugins "${qt}/plugins/${kind}/lib${name}.so")
endforeach()

file(GET_RUNTIME_DEPENDENCIES
    EXECUTABLES ${programs}
    LIBRARIES ${plugins}
    RESOLVED_DEPENDENCIES_VAR libraries
    UNRESOLVED_DEPENDENCIES_VAR missing)
if(missing)
    message(FATAL_ERROR "Not on this system, so not looked into: ${missing}")
endif()

find_program(patchelf patchelf REQUIRED)
find_program(rpm rpm REQUIRED)
file(MAKE_DIRECTORY "${folder}/lib")

# The licences of the package that has `file`, in a folder of its own. For a package that comes
# without any, the file in licenses/ here.
set(own_licences "${CMAKE_CURRENT_LIST_DIR}/licenses")
function(copy_licences file)
    execute_process(COMMAND "${rpm}" -qf --queryformat "%{NAME}" "${file}"
        OUTPUT_VARIABLE package COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${rpm}" -q --licensefiles "${package}"
        OUTPUT_VARIABLE licences COMMAND_ERROR_IS_FATAL ANY)
    string(REGEX MATCHALL "/[^\n]+" licences "${licences}")
    if(NOT licences AND EXISTS "${own_licences}/${package}.txt")
        set(licences "${own_licences}/${package}.txt")
    endif()
    if(NOT licences)
        message(FATAL_ERROR "${package} has no licence file")
    endif()
    file(INSTALL ${licences} DESTINATION "${folder}/licenses/${package}" MESSAGE_NEVER)
endfunction()

foreach(library IN LISTS libraries)
    cmake_path(IS_PREFIX qt "${library}" is_qt)
    if(NOT is_qt AND NOT library MATCHES "${brings}")
        continue()
    endif()
    # One file, under the name that the programs ask for, instead of the usual chain of links.
    cmake_path(GET library FILENAME name)
    file(REAL_PATH "${library}" file)
    file(COPY_FILE "${file}" "${folder}/lib/${name}")
    if(NOT is_qt)
        # Qt's own look beside themselves already.
        execute_process(COMMAND "${patchelf}" --set-rpath "\$ORIGIN" "${folder}/lib/${name}"
            COMMAND_ERROR_IS_FATAL ANY)
        copy_licences("${file}")
    endif()
endforeach()

# Qt comes with an ICU of its own, without its licence.
file(GLOB icu /usr/share/licenses/libicu/*)
if(NOT icu)
    message(FATAL_ERROR "The licence of ICU is not there: install libicu")
endif()
file(INSTALL ${icu} DESTINATION "${folder}/licenses/libicu" MESSAGE_NEVER)

file(WRITE "${folder}/qt.conf" "[Paths]\nPrefix = .\n")
