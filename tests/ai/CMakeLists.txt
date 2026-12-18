add_executable(test-ai
    TestAi.cpp
)
target_link_libraries(test-ai PRIVATE QDS::AI Qt5::Test)
target_compile_definitions(test-ai PRIVATE
    QDS_AI_EXECUTABLE="$<TARGET_FILE:zhichangsim-ai>"
    QDS_EXAMPLES_DIR="${CMAKE_SOURCE_DIR}/examples"
    QDS_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
qds_configure_test_target(test-ai)
add_dependencies(test-ai zhichangsim-ai)
add_test(NAME ai-editing COMMAND test-ai)
