# The headless programs, each in a component of its own with the Qt that it needs:
#   cmake --install build/linux --config Release --component reporter --prefix <folder>
# packaging/linux/package.sh makes the archive of Reporter. The apps with a window, and a package for
# the collector, come later (docs/milestones.md, M9).

# Libraries that are left to the system: glibc and the compiler's, which must not be older than
# those of the system's other libraries, and those whose security updates should count at once.
# docs/install.md says how to install them. One in this list is not looked into either.
set(HIGHRAVEN_SYSTEM_LIBRARIES
    "^(ld-linux|lib(c|m|dl|rt|pthread|resolv|stdc\\+\\+|gcc_s|z|zstd|ssl|crypto|gssapi_krb5|dbus-1)\\.so)")

# highraven_install_headless(<component> PROGRAMS <Qt programs>... [PLUGINS <Qt plugins>...])
# The programs at the top, what they load in lib/, and the plugins in plugins/, where Qt looks for
# them from its own place in lib/.
function(highraven_install_headless component)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "PROGRAMS;PLUGINS")
    set(files)
    foreach(program IN LISTS arg_PROGRAMS)
        # The old kind of rpath: unlike the new one it also counts for what the libraries of others
        # load, which have none themselves.
        target_link_options(${program} PRIVATE LINKER:--disable-new-dtags)
        set_target_properties(${program} PROPERTIES INSTALL_RPATH "$ORIGIN/lib")
        install(TARGETS ${program} RUNTIME DESTINATION . COMPONENT ${component})
        string(APPEND files " \"$<TARGET_FILE:${program}>\"")
    endforeach()
    set(plugins)
    foreach(plugin IN LISTS arg_PLUGINS)
        set(file "${HIGHRAVEN_QT_DIR}/plugins/${plugin}")
        get_filename_component(folder "${plugin}" DIRECTORY)
        install(FILES "${file}" DESTINATION "plugins/${folder}" COMPONENT ${component})
        string(APPEND plugins " \"${file}\"")
    endforeach()
    install(CODE "
        file(GET_RUNTIME_DEPENDENCIES EXECUTABLES ${files} MODULES ${plugins}
            RESOLVED_DEPENDENCIES_VAR libraries
            PRE_EXCLUDE_REGEXES [[${HIGHRAVEN_SYSTEM_LIBRARIES}]])
        foreach(library IN LISTS libraries)
            # Under the name that it is asked for, without the links that lead to it.
            get_filename_component(name \"\${library}\" NAME)
            file(REAL_PATH \"\${library}\" library)
            file(INSTALL DESTINATION \"\${CMAKE_INSTALL_PREFIX}/lib\" TYPE PROGRAM
                RENAME \"\${name}\" FILES \"\${library}\")
        endforeach()
    " COMPONENT ${component})
    install(FILES LICENSE DESTINATION . COMPONENT ${component})
    install(DIRECTORY licenses DESTINATION . COMPONENT ${component})
endfunction()

highraven_install_headless(reporter
    PROGRAMS highraven-reporter
    PLUGINS tls/libqopensslbackend.so)
set_target_properties(highraven-hook PROPERTIES INSTALL_RPATH "") # it loads only the system's
install(TARGETS highraven-hook RUNTIME DESTINATION . COMPONENT reporter)

# For packaging/linux/check-archive.sh, which lets Reporter send to it.
highraven_install_headless(collector
    PROGRAMS highraven-collector
    PLUGINS tls/libqopensslbackend.so sqldrivers/libqsqlite.so)
