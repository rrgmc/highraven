# Every program in one folder, with Qt and the compiler's runtime beside them, and the setup, made
# with NSIS from packaging/windows/setup.nsi.in.

set(programs highraven highraven-reporter-tray highraven-reporter
    highraven-collector-tray highraven-collector highraven-hook)
install(TARGETS ${programs} RUNTIME DESTINATION .)
install(FILES LICENSE DESTINATION .)
install(DIRECTORY licenses DESTINATION .)

# The hook has no Qt. Not needed are the plugins for other databases, OpenSSL (Windows' own TLS is
# used), PDF files as images, and touch tables. windeployqt 6.10.3 has an option that leaves plugins
# out, says that it does, and brings them all the same.
set(files ${programs})
list(REMOVE_ITEM files highraven-hook)
list(TRANSFORM files REPLACE "(.+)" "\"\${folder}/\\1.exe\"")
list(JOIN files " " files)
install(CODE "
    set(folder \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}\")
    execute_process(
        COMMAND \"${HIGHRAVEN_QT_DIR}/bin/windeployqt.exe\" --release --verbose 0 --no-translations
            --no-compiler-runtime --no-system-d3d-compiler --no-system-dxc-compiler --no-opengl-sw
            ${files}
        COMMAND_ERROR_IS_FATAL ANY)
    file(GLOB unused \"\${folder}/sqldrivers/*.dll\")
    list(FILTER unused EXCLUDE REGEX \"/qsqlite\\\\.dll\$\")
    file(REMOVE_RECURSE \${unused} \"\${folder}/generic\" \"\${folder}/Qt6Pdf.dll\"
        \"\${folder}/imageformats/qpdf.dll\" \"\${folder}/tls/qopensslbackend.dll\")
")

# For computers without the Visual C++ Redistributable.
set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
include(InstallRequiredSystemLibraries)

set(CPACK_GENERATOR NSIS)
set(CPACK_PACKAGE_FILE_NAME highraven-${PROJECT_VERSION}-windows-x64)
set(CPACK_PACKAGE_INSTALL_DIRECTORY HighRaven)
# CPack writes its setup from NSIS.template.in, and takes the one of this path first.
configure_file(packaging/windows/setup.nsi.in ${CMAKE_BINARY_DIR}/cpack/NSIS.template.in COPYONLY)
set(CPACK_MODULE_PATH ${CMAKE_BINARY_DIR}/cpack)
set(CPACK_PRE_BUILD_SCRIPTS ${PROJECT_SOURCE_DIR}/packaging/windows/ListFiles.cmake)
set(CPACK_HIGHRAVEN_ICON ${PROJECT_SOURCE_DIR}/resources/highraven.ico)
include(CPack)
