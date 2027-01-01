# Invented forges on loopback, also for the collector's tests.
highraven_add_library(highraven_fake_forges
    FakeGitHub.cpp FakeGitHub.h
    FakeGitLab.cpp FakeGitLab.h
    FakeServer.cpp FakeServer.h)
target_include_directories(highraven_fake_forges PUBLIC ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(highraven_fake_forges PUBLIC highraven_protocol Qt6::Core Qt6::Network)

foreach(test tst_forgeconfig tst_checksummary tst_githubclient tst_gitlabclient tst_forgecalls
        tst_hostguard tst_runtimes)
    highraven_add_test(${test}
        SOURCES ${test}.cpp
        LIBRARIES highraven_forge highraven_fake_forges)
endforeach()
