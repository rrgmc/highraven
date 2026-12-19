# Three apps in one folder, "High Raven", each with a Qt of its own, so that any of them can be left
# out. The hook and the commands are inside the app that they belong to, where
# src/platform/core/Programs_mac.cpp and the hook look for them. The disk image holds that folder
# and a link to Applications.

set(HIGHRAVEN_CODESIGN_IDENTITY "-" CACHE STRING "Identity that signs the installed apps; - is ad hoc")

# highraven_install_app(<app's name> <its program> [<other programs>...])
function(highraven_install_app name program)
    set(app "High Raven/${name}.app")
    install(DIRECTORY "$<TARGET_BUNDLE_DIR:${program}>/" DESTINATION "${app}"
        USE_SOURCE_PERMISSIONS)
    set(others)
    foreach(other IN LISTS ARGN)
        install(PROGRAMS "$<TARGET_FILE:${other}>" DESTINATION "${app}/Contents/MacOS")
        # The hook has no Qt.
        if(NOT other STREQUAL "highraven-hook")
            string(APPEND others " \"-executable=\${app}/Contents/MacOS/${other}\"")
        endif()
    endforeach()
    install(FILES LICENSE DESTINATION "${app}/Contents/Resources")
    install(DIRECTORY licenses DESTINATION "${app}/Contents/Resources")
    install(CODE "
        set(app \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${app}\")
        # macdeployqt says on stderr which libraries of other databases it cannot find. Those
        # plugins go, and so does the one that shows PDF files as images.
        execute_process(
            COMMAND \"${HIGHRAVEN_QT_DIR}/bin/macdeployqt\" \"\${app}\" -verbose=0 ${others}
            ERROR_QUIET COMMAND_ERROR_IS_FATAL ANY)
        file(GLOB unused \"\${app}/Contents/PlugIns/sqldrivers/*.dylib\")
        list(FILTER unused EXCLUDE REGEX \"libqsqlite\\\\.dylib\$\")
        list(APPEND unused \"\${app}/Contents/PlugIns/imageformats/libqpdf.dylib\"
            \"\${app}/Contents/PlugIns/tls/libqopensslbackend.dylib\"
            \"\${app}/Contents/Frameworks/QtPdf.framework\")
        file(REMOVE_RECURSE \${unused})
        execute_process(
            COMMAND sh \"${PROJECT_SOURCE_DIR}/packaging/macos/sign.sh\" \"\${app}\"
                \"${HIGHRAVEN_CODESIGN_IDENTITY}\"
            COMMAND_ERROR_IS_FATAL ANY)
    ")
endfunction()

highraven_install_app("High Raven" highraven)
highraven_install_app("High Raven Reporter" highraven-reporter-tray
    highraven-reporter highraven-hook)
highraven_install_app("High Raven Collector" highraven-collector-tray highraven-collector)

set(CPACK_GENERATOR DragNDrop)
set(CPACK_PACKAGE_FILE_NAME highraven-${PROJECT_VERSION}-macos)
set(CPACK_DMG_VOLUME_NAME "High Raven ${PROJECT_VERSION}")
include(CPack)
