highraven_add_test(tst_apppicture
    SOURCES tst_apppicture.cpp
    LIBRARIES highraven_platform_gui)
target_compile_definitions(tst_apppicture PRIVATE
    HIGHRAVEN_RESOURCES="${PROJECT_SOURCE_DIR}/resources")

highraven_add_test(tst_globalhotkey
    SOURCES tst_globalhotkey.cpp FakeHotkey.h
    LIBRARIES highraven_platform_gui)

highraven_add_test(tst_guiapplication
    SOURCES tst_guiapplication.cpp
    LIBRARIES highraven_platform_gui)
target_compile_definitions(tst_guiapplication PRIVATE
    HIGHRAVEN_DESKTOP_FILES="${PROJECT_SOURCE_DIR}/packaging/linux/desktop")

highraven_add_test(tst_noticepicture
    SOURCES tst_noticepicture.cpp
    LIBRARIES highraven_platform_gui)

highraven_add_test(tst_windowplacement
    SOURCES tst_windowplacement.cpp
    LIBRARIES highraven_platform_gui)
