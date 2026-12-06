add_executable(test-sensitivity
    TestSensitivity.cpp
)
target_link_libraries(test-sensitivity PRIVATE QDS::IO Qt5::Test)
target_compile_definitions(test-sensitivity PRIVATE
    QDS_WFINV_MDL_PATH="${CMAKE_SOURCE_DIR}/tests/data/wfinv-sensitive.mdl"
    QDS_TEACUP_MDL_PATH="${CMAKE_SOURCE_DIR}/3rdparty/test-models/samples/teacup/teacup.mdl"
)
qds_configure_test_target(test-sensitivity)
add_test(NAME sensitivity-core COMMAND test-sensitivity)
