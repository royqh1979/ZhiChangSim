add_executable(test-document
    TestDocumentEditor.cpp
)
target_link_libraries(test-document PRIVATE QDS::Document Qt5::Test)
qds_configure_test_target(test-document)
add_test(NAME document-editor COMMAND test-document)
