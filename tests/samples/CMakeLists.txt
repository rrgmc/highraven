# Invented sessions, for pictures, measurements and trying the UI by hand.
highraven_add_library(highraven_test_samples SampleSessions.cpp SampleSessions.h)
target_include_directories(highraven_test_samples PUBLIC ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(highraven_test_samples PUBLIC highraven_protocol Qt6::Core)

# Not a test: fills the collector of a scratch data folder. See the first lines of seed.cpp.
highraven_add_program(highraven_seed
    SOURCES seed.cpp
    LIBRARIES highraven_test_samples highraven_platform_core highraven_secure)
set_target_properties(highraven_seed PROPERTIES EXCLUDE_FROM_ALL TRUE)
