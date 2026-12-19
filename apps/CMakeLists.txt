# The six programs: one main each, over the libraries in src/.
add_subdirectory(highraven)
add_subdirectory(highraven-reporter-tray)
add_subdirectory(highraven-reporter)
add_subdirectory(highraven-collector-tray)
add_subdirectory(highraven-collector)
add_subdirectory(highraven-hook)

# Qt beside the programs, so that they start from the build folder without it on the PATH.
if(WIN32)
    set(programs highraven highraven-reporter-tray highraven-reporter
        highraven-collector-tray highraven-collector)
    set(files ${programs})
    list(TRANSFORM files REPLACE "(.+)" "$<TARGET_FILE:\\1>")
    set(stamp ${CMAKE_BINARY_DIR}/qt-runtime-$<CONFIG>.stamp)
    add_custom_command(OUTPUT ${stamp}
        COMMAND $<TARGET_FILE:Qt6::windeployqt> $<IF:$<CONFIG:Debug>,--debug,--release>
                --verbose 0 --no-translations --no-compiler-runtime --no-system-d3d-compiler
                --no-system-dxc-compiler --no-opengl-sw ${files}
        COMMAND ${CMAKE_COMMAND} -E touch ${stamp}
        DEPENDS ${programs}
        COMMENT "Copying the Qt runtime beside the programs"
        VERBATIM)
    add_custom_target(highraven_qt_runtime ALL DEPENDS ${stamp})
endif()
