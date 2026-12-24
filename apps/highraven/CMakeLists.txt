highraven_add_program(highraven GUI
    DESCRIPTION "High Raven"
    SOURCES main.cpp
    LIBRARIES highraven_ui)

if(HIGHRAVEN_WEB)
    target_link_libraries(highraven PRIVATE highraven_web)
    target_compile_definitions(highraven PRIVATE HIGHRAVEN_WEB)
endif()
