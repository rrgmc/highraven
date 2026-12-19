highraven_add_test(tst_idletime
    SOURCES tst_idletime.cpp
    LIBRARIES highraven_platform_notify)
if(WIN32)
    highraven_add_test(tst_toastsetup
        SOURCES tst_toastsetup.cpp
        LIBRARIES highraven_platform_notify)
endif()
