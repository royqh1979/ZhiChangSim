add_executable(test-diagram-render
    TestDiagramRenderer.cpp
)
target_link_libraries(test-diagram-render PRIVATE QDS::DiagramRender QDS::IO Qt5::Test)
qds_configure_test_target(test-diagram-render)
add_test(NAME diagram-renderer COMMAND test-diagram-render)
