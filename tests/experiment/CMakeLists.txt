add_executable(test-experiment
    TestExperiment.cpp
)
target_link_libraries(test-experiment PRIVATE QDS::Core Qt5::Test)
qds_configure_test_target(test-experiment)
add_test(NAME experiment-core COMMAND test-experiment)
