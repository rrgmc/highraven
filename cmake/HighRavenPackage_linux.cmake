# Three components, each with the Qt that it needs: `reporter` and `collector` for a computer without
# a display, and `desktop` with every program:
#   cmake --install build/linux --config Release --component reporter --prefix <folder>
# packaging/linux/package.sh makes an archive of each.

# Libraries that are left to the system: glibc and the compiler's, which must not be older than
# those of the system's other libraries, and those whose security updates should count at once.
# docs/install.md says how to install them. One in this list is not looked into either.
set(HIGHRAVEN_SYSTEM_LIBRARIES
    "^(ld-linux|lib(c|m|dl|rt|pthread|resolv|stdc\\+\\+|gcc_s|z|zstd|ssl|crypto|gssapi_krb5|dbus-1)\\.so)")

# What else a desktop has, and the programs on it share with GTK and the drivers. The small xcb-util
# libraries are not among them, as many desktops lack libxcb-cursor, without which Qt shows nothing.
set(HIGHRAVEN_DESKTOP_LIBRARIES
    "^lib(glib|gobject|gthread|gio|pango|atk|gtk|gdk|cairo|harfbuzz|wayland-|X11|xkbcommon|fontconfig|freetype|GL|EGL|OpenGL)"
    "^libxcb(-(glx|randr|render|shape|shm|sync|xfixes|xinput|xkb))?\\.so")

# highraven_install_archive(<component> PROGRAMS <Qt programs>... [PLUGINS <Qt plugins>...]
#                           [SYSTEM <more libraries that are left to the system>...])
# The programs at the top, what they load in lib/, and the plugins in plugins/, where Qt looks for
# them from its own place in lib/.
function(highraven_install_archive component)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "PROGRAMS;PLUGINS;SYSTEM")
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
    list(TRANSFORM arg_SYSTEM REPLACE "(.+)" " [[\\1]]" OUTPUT_VARIABLE system)
    list(JOIN system "" system)
    install(CODE "
        file(GET_RUNTIME_DEPENDENCIES EXECUTABLES ${files} MODULES ${plugins}
            RESOLVED_DEPENDENCIES_VAR libraries
            PRE_EXCLUDE_REGEXES [[${HIGHRAVEN_SYSTEM_LIBRARIES}]]${system})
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

highraven_install_archive(reporter
    PROGRAMS highraven-reporter
    PLUGINS tls/libqopensslbackend.so)

highraven_install_archive(collector
    PROGRAMS highraven-collector
    PLUGINS tls/libqopensslbackend.so sqldrivers/libqsqlite.so)
install(FILES packaging/linux/highraven-collector.service DESTINATION . COMPONENT collector)

# Without the plugin for TIFF images: it needs a libtiff that newer systems no longer have.
highraven_install_archive(desktop
    PROGRAMS highraven highraven-reporter-tray highraven-reporter
        highraven-collector-tray highraven-collector
    PLUGINS iconengines/libqsvgicon.so
        imageformats/libqgif.so imageformats/libqico.so imageformats/libqjpeg.so
        imageformats/libqsvg.so imageformats/libqwebp.so
        platforminputcontexts/libcomposeplatforminputcontextplugin.so
        platforminputcontexts/libibusplatforminputcontextplugin.so
        platforms/libqoffscreen.so platforms/libqwayland.so platforms/libqxcb.so
        platformthemes/libqgtk3.so platformthemes/libqxdgdesktopportal.so
        sqldrivers/libqsqlite.so tls/libqopensslbackend.so
        wayland-decoration-client/libbradient.so wayland-shell-integration/libxdg-shell.so
    SYSTEM ${HIGHRAVEN_DESKTOP_LIBRARIES})
install(PROGRAMS packaging/linux/install-desktop.sh DESTINATION . COMPONENT desktop)
install(DIRECTORY packaging/linux/desktop/ DESTINATION share/applications COMPONENT desktop)

# The icons of the .desktop files. Built only when asked for, by package.sh.
set(icons ${CMAKE_BINARY_DIR}/linux-icons)
add_custom_target(highraven_linux_icons
    COMMAND ${CMAKE_COMMAND} -E make_directory ${icons}
    COMMAND highraven_make_icons --png ${icons}
    VERBATIM)
install(DIRECTORY ${icons}/ DESTINATION share/icons COMPONENT desktop)

set_target_properties(highraven-hook PROPERTIES INSTALL_RPATH "") # it loads only the system's
foreach(component reporter desktop)
    install(TARGETS highraven-hook RUNTIME DESTINATION . COMPONENT ${component})
endforeach()
