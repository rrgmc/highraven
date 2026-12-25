# What the panels show, without a widget.
highraven_add_test(tst_rowmodel SOURCES tst_rowmodel.cpp LIBRARIES highraven_ui_data)
highraven_add_test(tst_noticemarks SOURCES tst_noticemarks.cpp LIBRARIES highraven_ui_data)
highraven_add_test(tst_sessionlayouts
    SOURCES tst_sessionlayouts.cpp
    LIBRARIES highraven_ui_data highraven_test_support)
highraven_add_test(tst_viewcases
    SOURCES tst_viewcases.cpp
    LIBRARIES highraven_ui_data highraven_shared_cases)
highraven_add_test(tst_lookcases
    SOURCES tst_lookcases.cpp
    LIBRARIES highraven_ui_data highraven_shared_cases)
foreach(test tst_attentiondata tst_sessionlist tst_collectordata tst_pairedchoice)
    highraven_add_test(${test}
        SOURCES ${test}.cpp Fakes.h
        LIBRARIES highraven_ui_data highraven_collector_core highraven_secure_test_support
            highraven_test_support)
endforeach()
# What the UI asks GitHub and GitLab itself.
highraven_add_test(tst_forgedesk
    SOURCES tst_forgedesk.cpp Fakes.h
    LIBRARIES highraven_ui_data highraven_collector_core highraven_fake_forges
        highraven_secure_test_support highraven_test_support)
