highraven_add_test(tst_protocolversion
    SOURCES tst_protocolversion.cpp
    LIBRARIES highraven_protocol)
highraven_add_test(tst_event
    SOURCES tst_event.cpp
    LIBRARIES highraven_protocol)
highraven_add_test(tst_pilllook
    SOURCES tst_pilllook.cpp
    LIBRARIES highraven_protocol)
highraven_add_test(tst_session
    SOURCES tst_session.cpp
    LIBRARIES highraven_protocol)
highraven_add_test(tst_text
    SOURCES tst_text.cpp
    LIBRARIES highraven_protocol)
highraven_add_test(tst_sessionstatus
    SOURCES tst_sessionstatus.cpp
    LIBRARIES highraven_protocol)
highraven_add_test(tst_protocolcases
    SOURCES tst_protocolcases.cpp
    LIBRARIES highraven_protocol highraven_shared_cases)
highraven_add_test(tst_usage
    SOURCES tst_usage.cpp
    LIBRARIES highraven_protocol)
