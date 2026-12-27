foreach(test tst_apppaths tst_autostart tst_instancelock tst_logfile
        tst_privatefiles tst_servicecontrol tst_servicestates tst_signinpath tst_startoptions
        tst_systemload)
    highraven_add_test(${test}
        SOURCES ${test}.cpp
        LIBRARIES highraven_platform_core)
endforeach()
foreach(test tst_childprocess tst_processwatch)
    highraven_add_test(${test} LABELS slow
        SOURCES ${test}.cpp
        LIBRARIES highraven_platform_core)
endforeach()
set_tests_properties(tst_childprocess PROPERTIES COST 50)
highraven_add_test(tst_ecapplog
    SOURCES tst_ecapplog.cpp
    LIBRARIES highraven_platform_core Qt6::Network)
if(WIN32)
    highraven_add_test(tst_accesslist
        SOURCES tst_accesslist.cpp
        LIBRARIES highraven_platform_core Advapi32)
    highraven_add_test(tst_administrator
        SOURCES tst_administrator.cpp
        LIBRARIES highraven_platform_core)
else()
    highraven_add_test(tst_filelinks
        SOURCES tst_filelinks_posix.cpp
        LIBRARIES highraven_secure)
endif()
