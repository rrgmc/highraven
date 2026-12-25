# What the tests of src/secure share: the choice of TLS, and a look into the system's key stores.
highraven_add_library(highraven_secure_test_support KeyStores.h
    TestServer.cpp TestServer.h TestTls.cpp TestTls.h)
target_include_directories(highraven_secure_test_support PUBLIC ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(highraven_secure_test_support PUBLIC highraven_secure Qt6::HttpServer
    Qt6::Test)
if(WIN32)
    target_sources(highraven_secure_test_support PRIVATE KeyStores_windows.cpp)
    target_link_libraries(highraven_secure_test_support PRIVATE Advapi32 Crypt32 Ncrypt)
else()
    target_sources(highraven_secure_test_support PRIVATE KeyStores_other.cpp)
endif()

# A test that uses TLS. It takes the system's own, as our programs do. On Windows it runs a second
# time with OpenSSL, and is skipped there when no OpenSSL is on the PATH.
function(add_tls_test test)
    highraven_add_test(${test} LABELS slow
        SOURCES ${test}.cpp
        LIBRARIES highraven_secure_test_support ${ARGN})
    if(WIN32)
        add_test(NAME ${test}_openssl COMMAND ${test} -o -,tap)
        highraven_test_environment(${test}_openssl)
        set_property(TEST ${test}_openssl APPEND PROPERTY ENVIRONMENT "HIGHRAVEN_TEST_TLS=openssl")
        set_tests_properties(${test}_openssl PROPERTIES SKIP_RETURN_CODE 77 LABELS "slow")
    endif()
endfunction()

add_tls_test(tst_collectoridentity)
# The test of our own calls to OpenSSL, so no leak in there is left out (tools/linux/lsan.supp).
set_property(TEST tst_collectoridentity APPEND PROPERTY ENVIRONMENT "LSAN_OPTIONS=")
add_tls_test(tst_pinnedclient)
add_tls_test(tst_machinepairer)

foreach(test tst_pairing tst_tokens)
    highraven_add_test(${test} SOURCES ${test}.cpp LIBRARIES highraven_secure)
endforeach()
# With the cases that the apps run too.
highraven_add_test(tst_pairinglinkcases SOURCES tst_pairinglinkcases.cpp LIBRARIES highraven_secure)
target_compile_definitions(tst_pairinglinkcases PRIVATE
    HIGHRAVEN_CASES="${PROJECT_SOURCE_DIR}/tests/cases")
highraven_add_test(tst_pairingcases
    SOURCES tst_pairingcases.cpp
    LIBRARIES highraven_secure highraven_shared_cases)
if(WIN32) # only there does a program that has a file open keep others out
    highraven_add_test(tst_privatestore SOURCES tst_privatestore_windows.cpp LIBRARIES highraven_secure)
endif()
