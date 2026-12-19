# Makes the .ico and .icns files in resources/ again, after a change of the drawings in
# src/platform/gui/AppPicture.cpp: cmake --build --preset <preset> --target highraven_icons
highraven_add_program(highraven_make_icons
    SOURCES make_icons.cpp
    LIBRARIES highraven_platform_gui)
set_target_properties(highraven_make_icons PROPERTIES EXCLUDE_FROM_ALL TRUE)
set(environment)
if(WIN32)
    set(environment ${CMAKE_COMMAND} -E env
        --modify "PATH=path_list_prepend:${HIGHRAVEN_QT_DIR}/bin" --)
endif()
add_custom_target(highraven_icons
    COMMAND ${environment} $<TARGET_FILE:highraven_make_icons> ${PROJECT_SOURCE_DIR}/resources
    VERBATIM)
