# Three folders, each of them an archive of its own that packaging/linux/make-archives.sh makes:
# Reporter for a computer without a display, the collector for one, and all the apps. Each runs from
# any place and holds the Qt it needs. docs/platforms.md, "What a Linux program brings along", says
# which of the system's libraries come with it and which do not.

# highraven_install_folder(<folder> PROGRAMS <programs>... PLUGINS <Qt plugins>...
#                          BRINGS <the system's libraries to copy, without lib and .so>...)
function(highraven_install_folder folder)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "PROGRAMS;PLUGINS;BRINGS")
    install(TARGETS ${arg_PROGRAMS} RUNTIME DESTINATION ${folder})
    install(FILES LICENSE DESTINATION ${folder})
    install(DIRECTORY licenses DESTINATION ${folder})
    list(TRANSFORM arg_PROGRAMS REPLACE "(.+)" "$<TARGET_FILE:\\1>" OUTPUT_VARIABLE files)
    list(JOIN arg_BRINGS "|" brings)
    install(CODE "
        set(qt \"${HIGHRAVEN_QT_DIR}\")
        set(folder \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${folder}\")
        set(programs \"${files}\")
        set(plugin_names \"${arg_PLUGINS}\")
        set(brings [[/lib(${brings})\\.so[.0-9]*$]])
    ")
    install(SCRIPT ${PROJECT_SOURCE_DIR}/packaging/linux/CopyLibraries.cmake)
endfunction()

set_target_properties(highraven highraven-reporter-tray highraven-reporter
    highraven-collector-tray highraven-collector PROPERTIES INSTALL_RPATH "\$ORIGIN/lib")

highraven_install_folder(highraven-reporter
    PROGRAMS highraven-reporter highraven-hook
    PLUGINS tls/qopensslbackend
    BRINGS glib-2.0 gthread-2.0 pcre brotlicommon brotlidec)

highraven_install_folder(highraven-collector
    PROGRAMS highraven-collector
    PLUGINS sqldrivers/qsqlite tls/qopensslbackend
    BRINGS glib-2.0 gthread-2.0 pcre brotlicommon brotlidec)
install(FILES packaging/linux/highraven-collector.service DESTINATION highraven-collector)

# Not GLib, which the desktop's own libraries share with Qt. The plugin for TIFF images is left out:
# it needs a libtiff that newer systems no longer have.
highraven_install_folder(highraven
    PROGRAMS highraven highraven-reporter-tray highraven-reporter
        highraven-collector-tray highraven-collector highraven-hook
    PLUGINS iconengines/qsvgicon
        imageformats/qgif imageformats/qico imageformats/qjpeg imageformats/qsvg imageformats/qwebp
        platforminputcontexts/composeplatforminputcontextplugin
        platforminputcontexts/ibusplatforminputcontextplugin
        platforms/qoffscreen platforms/qwayland platforms/qxcb
        platformthemes/qgtk3 platformthemes/qxdgdesktopportal
        sqldrivers/qsqlite tls/qopensslbackend
        wayland-decoration-client/bradient wayland-shell-integration/xdg-shell
    BRINGS brotlicommon brotlidec
        xcb-cursor xcb-icccm xcb-image xcb-keysyms xcb-render-util xcb-util)
install(PROGRAMS packaging/linux/install-desktop.sh DESTINATION highraven)
install(DIRECTORY packaging/linux/desktop/ DESTINATION highraven/share/applications)

# The icons of the .desktop files. Built only when asked for, by make-archives.sh.
set(icons ${CMAKE_BINARY_DIR}/linux-icons)
add_custom_target(highraven_linux_icons
    COMMAND ${CMAKE_COMMAND} -E make_directory ${icons}
    COMMAND highraven_make_icons --png ${icons}
    VERBATIM)
install(DIRECTORY ${icons}/ DESTINATION highraven/share/icons)
