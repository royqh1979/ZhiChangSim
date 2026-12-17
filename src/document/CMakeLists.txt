find_package(Qt5 5.12 REQUIRED COMPONENTS Core)

add_library(qds-document STATIC
    DocumentEditor.cpp
    DocumentEditor.h
    ProjectionAdditionPlan.cpp
    ProjectionAdditionPlan.h
)
add_library(QDS::Document ALIAS qds-document)

target_compile_features(qds-document PUBLIC cxx_std_17)
target_include_directories(qds-document PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(qds-document
    PUBLIC
        QDS::Core
        QDS::IO
        Qt5::Core
)
