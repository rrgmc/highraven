#What the panels show, without a widget.
highraven_add_test(tst_rowmodel SOURCES tst_rowmodel.cpp LIBRARIES highraven_ui_data)
    highraven_add_test(tst_sessionlist SOURCES tst_sessionlist.cpp Fakes.h LIBRARIES
                           highraven_ui_data highraven_collector_core)
        highraven_add_test(tst_collectordata SOURCES tst_collectordata.cpp Fakes.h LIBRARIES
                               highraven_ui_data highraven_collector_core)
