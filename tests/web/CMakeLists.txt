# With Chromium's processes, against a small web server of the test's own.
highraven_add_test(tst_sessionpages COST 20 PROCESSORS 4 LABELS slow
    SOURCES tst_sessionpages.cpp ../ui/RealPanels.h ../ui/UrlSink.h ../support/FakeChoice.h
    LIBRARIES highraven_web highraven_secure)

highraven_add_test(tst_engineidentity COST 10 PROCESSORS 4 LABELS slow
    SOURCES tst_engineidentity.cpp
    LIBRARIES highraven_web)

highraven_add_test(tst_downloadmark
    SOURCES tst_downloadmark.cpp
    LIBRARIES highraven_web)

if(APPLE)
    highraven_add_test(tst_accessibilityguard
        SOURCES tst_accessibilityguard_mac.mm
        LIBRARIES highraven_web)
endif()
