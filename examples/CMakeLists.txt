add_executable(example-generator EXCLUDE_FROM_ALL
    ExampleGenerator.cpp
)
target_link_libraries(example-generator PRIVATE QDS::IO Qt5::Core)
target_compile_definitions(example-generator PRIVATE
    QDS_EXAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    QDS_TEACUP_MDL_PATH="${CMAKE_SOURCE_DIR}/3rdparty/test-models/samples/teacup/teacup.mdl"
    QDS_WFINV_MDL_PATH="${CMAKE_SOURCE_DIR}/tests/data/wfinv.mdl"
    QDS_ALLOC_P_MARKETP_MDL_PATH="${CMAKE_SOURCE_DIR}/tests/data/alloc-p-marketp.mdl"
    QDS_VECTOR_ORDER_MDL_PATH="${CMAKE_SOURCE_DIR}/tests/data/vector-order.mdl"
    QDS_INVERT_MATRIX_MDL_PATH="${CMAKE_SOURCE_DIR}/tests/data/invert-matrix.mdl"
)
